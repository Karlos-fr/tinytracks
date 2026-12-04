#!/usr/bin/env python3
"""@file recipe_web.py
@brief Recette du jeu WebAssembly (N7.2) dans Chromium piloté par Playwright : sert le dossier de
       build en local, mesure la taille téléchargée et le temps de chargement, capture l'écran de
       chargement puis le plateau, rejoue des entrées (souris, molette, clavier) et vérifie que les
       réglages et le circuit survivent à un rechargement de la page (IndexedDB réel).

Usage :
    python tools/recipe_web.py build/n7-web build/n7/web [--steps fichier.json]

Les paramètres d'URL TINYTRACKS_* sont transmis au jeu comme variables d'environnement de
développement (voir platforms/web/game_shell.html).
"""

import argparse
import json
import sys
import time
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from threading import Thread

from playwright.sync_api import sync_playwright


# Durée d'un appui synthétique (clic, touche), en secondes : plusieurs images à 5 à 10 i/s.
HOLD_SECONDS = 0.35


class QuietHandler(SimpleHTTPRequestHandler):
    """Sert les fichiers du build sans journaliser chaque requête."""

    def log_message(self, format, *args):
        """Ignore le journal d'accès.
        @param format Format du message.
        @param args Arguments du message.
        @return Aucun (None).
        """


def serve(directory):
    """Démarre un serveur HTTP local sur un port libre.
    @param directory Dossier à servir.
    @return Couple (serveur, port).
    """
    server = ThreadingHTTPServer(('127.0.0.1', 0), partial(QuietHandler, directory=str(directory)))
    Thread(target=server.serve_forever, daemon=True).start()
    return server, server.server_address[1]


def wait_loaded(page, timeout):
    """Attend la fin du chargement découpé, signalée par Module.tinytracksLoadedMs.
    @param page Page Playwright.
    @param timeout Délai maximal en secondes.
    @return Instant de fin du chargement en millisecondes depuis l'ouverture, ou None.
    """
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        value = page.evaluate('() => window.Module && Module.tinytracksLoadedMs')
        if value:
            return value
        time.sleep(0.25)
    return None


def run_steps(page, canvas, steps, output, prefix):
    """Rejoue une liste d'actions sur le canevas et capture les images demandées.
    @param page Page Playwright.
    @param canvas Localisateur du canevas.
    @param steps Actions : {"click": [x, y]}, {"right_drag": [x0, y0, x1, y1]},
           {"wheel": dy}, {"key": "Escape"}, {"wait": s}, {"shot": "nom"}.
    @param output Dossier des captures.
    @param prefix Préfixe des noms de capture.
    @return Liste des captures écrites.
    """
    box = canvas.bounding_box()
    shots = []

    def at(x, y):
        # Coordonnées données dans le repère 960 x 600 du canevas.
        return box['x'] + x * box['width'] / 960.0, box['y'] + y * box['height'] / 600.0

    for step in steps:
        if 'click' in step:
            # Appui maintenu le temps de plusieurs images : sous le rendu logiciel, une image
            # dure plus qu'un clic synthétique et l'appui serait perdu entre deux images.
            page.mouse.move(*at(*step['click']))
            page.mouse.down()
            time.sleep(HOLD_SECONDS)
            page.mouse.up()
        elif 'move' in step:
            page.mouse.move(*at(*step['move']))
        elif 'right_drag' in step:
            x0, y0, x1, y1 = step['right_drag']
            page.mouse.move(*at(x0, y0))
            page.mouse.down(button='right')
            page.mouse.move(*at(x1, y1), steps=10)
            page.mouse.up(button='right')
        elif 'wheel' in step:
            page.mouse.move(*at(480, 300))
            page.mouse.wheel(0, step['wheel'])
        elif 'key' in step:
            page.keyboard.press(step['key'], delay=HOLD_SECONDS * 1000.0)
        elif 'hold' in step:
            page.keyboard.down(step['hold'])
            time.sleep(step.get('seconds', 1.0))
            page.keyboard.up(step['hold'])
        elif 'wait' in step:
            time.sleep(step['wait'])
        elif 'shot' in step:
            path = output / f'{prefix}{step["shot"]}.png'
            canvas.screenshot(path=str(path))
            shots.append(path)
    return shots


def main():
    """Exécute la recette et écrit son rapport JSON.
    @param none Aucun paramètre.
    @return Zéro si le jeu s'est chargé sans erreur de console, un sinon.
    """
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--steps', type=Path, help='Actions JSON à rejouer après le chargement')
    parser.add_argument('--query', default='', help='Paramètres d\'URL, ex. TINYTRACKS_AMBIENCE=night')
    parser.add_argument('--prefix', default='')
    parser.add_argument('--reload-steps', type=Path,
                        help='Actions à rejouer après un rechargement (persistance IndexedDB)')
    parser.add_argument('--timeout', type=float, default=180.0)
    parser.add_argument('--headed', action='store_true')
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    sizes = {path.name: path.stat().st_size for path in sorted(args.build.glob('tinytracks.*'))}
    server, port = serve(args.build)
    report = {'sizes': sizes, 'total_bytes': sum(sizes.values())}
    errors = []
    try:
        with sync_playwright() as playwright:
            # Chrome installé localement (canal stable) : aucun navigateur téléchargé.
            browser = playwright.chromium.launch(
                channel='chrome', headless=not args.headed,
                args=['--use-angle=swiftshader', '--enable-unsafe-swiftshader',
                      '--ignore-gpu-blocklist'])
            context = browser.new_context(viewport={'width': 1000, 'height': 640})
            page = context.new_page()
            page.on('console', lambda message: errors.append(message.text)
                    if message.type == 'error' else None)
            page.on('pageerror', lambda error: errors.append(str(error)))
            url = f'http://127.0.0.1:{port}/tinytracks.html' + (f'?{args.query}' if args.query else '')
            started = time.monotonic()
            page.goto(url)
            canvas = page.locator('#canvas')
            time.sleep(1.5)
            canvas.screenshot(path=str(args.output / f'{args.prefix}loading_a.png'))
            time.sleep(1.0)
            canvas.screenshot(path=str(args.output / f'{args.prefix}loading_b.png'))
            loaded = wait_loaded(page, args.timeout)
            report['loaded_ms'] = loaded
            report['wall_seconds'] = round(time.monotonic() - started, 2)
            report['webgl2'] = page.evaluate(
                "() => !!document.createElement('canvas').getContext('webgl2')")
            if loaded is None:
                errors.append('chargement non terminé dans le délai')
            else:
                time.sleep(3.0)
                canvas.screenshot(path=str(args.output / f'{args.prefix}board.png'))
                if args.steps:
                    steps = json.loads(args.steps.read_text(encoding='utf-8'))
                    report['shots'] = [str(path) for path in
                                       run_steps(page, canvas, steps, args.output, args.prefix)]
                if args.reload_steps:
                    page.reload()
                    reloaded = wait_loaded(page, args.timeout)
                    report['reloaded_ms'] = reloaded
                    time.sleep(3.0)
                    steps = json.loads(args.reload_steps.read_text(encoding='utf-8'))
                    report['reload_shots'] = [str(path) for path in run_steps(
                        page, canvas, steps, args.output, args.prefix + 'reload_')]
            browser.close()
    finally:
        server.shutdown()
    report['console_errors'] = errors
    (args.output / f'{args.prefix}report.json').write_text(
        json.dumps(report, indent=4, ensure_ascii=False), encoding='utf-8')
    print(json.dumps(report, indent=4, ensure_ascii=False))
    return 0 if report.get('loaded_ms') and not errors else 1


if __name__ == '__main__':
    sys.exit(main())
