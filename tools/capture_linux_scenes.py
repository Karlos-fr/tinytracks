#!/usr/bin/env python3
"""@file capture_linux_scenes.py
@brief Capture les scènes de recette Linux (N7.1) sous un serveur X isolé : petite ville de jour,
       menu Options, pluie et nuit. Chaque scène lance le jeu avec ses propres réglages
       (settings.json écrit dans un XDG_DATA_HOME temporaire), attend le chargement, envoie
       éventuellement des touches par XTest puis enregistre la fenêtre en PNG.

Usage (sous xvfb-run, comme tools/test_linux_ui.py) :
    xvfb-run -a -s "-screen 0 1280x800x24" python3 tools/capture_linux_scenes.py \
        build/.../tinytracks build/n7/linux
"""

import argparse
import json
import os
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from PIL import ImageGrab
from Xlib import X, XK, display
from Xlib.ext import xtest


# Repère écrit par le jeu à la fin du chargement (rendering/raylib_renderer.cpp).
LOADING_MARKER = 'TinyTracks: loading complete'
# Durée laissée au fondu de l'écran de chargement sous rendu logiciel, en secondes.
FADE_SECONDS = 8.0

# Scènes : nom, réglages du joueur, variables d'environnement et touches envoyées avant la prise.
SCENES = [
    ('town_day', {'weather': 'clear', 'ambience': 'golden_afternoon'}, {}, []),
    ('options_menu', {'weather': 'clear', 'ambience': 'golden_afternoon'}, {}, ['Escape']),
    ('rain_day', {'weather': 'rain', 'ambience': 'golden_afternoon'}, {}, []),
    ('night', {'weather': 'clear', 'ambience': 'night'}, {}, []),
    ('rain_night', {'weather': 'rain', 'ambience': 'night'}, {}, []),
    ('snow_day', {'weather': 'snow', 'ambience': 'golden_afternoon', 'season': 'winter'}, {}, []),
]


def press(connection, name):
    """Envoie l'appui puis le relâchement d'une touche par XTest.
    @param connection Connexion X ouverte.
    @param name Nom X de la touche, par exemple « Escape ».
    @return Aucun (None).
    """
    code = connection.keysym_to_keycode(XK.string_to_keysym(name))
    xtest.fake_input(connection, X.KeyPress, code)
    connection.sync()
    time.sleep(0.1)
    xtest.fake_input(connection, X.KeyRelease, code)
    connection.sync()


def read_log(path):
    """Lit le journal du jeu en tolérant une lecture interrompue du disque monté (WSL).
    @param path Chemin du journal.
    @return Texte lu, vide si la lecture a échoué.
    """
    try:
        return path.read_text(encoding='utf-8', errors='replace')
    except OSError:
        return ''


def window_box(connection):
    """Donne le rectangle de la fenêtre du jeu à l'écran, quel que soit son placement.
    @param connection Connexion X ouverte.
    @return Rectangle (gauche, haut, droite, bas) en pixels de l'écran.
    """
    root = connection.screen().root
    for window in root.query_tree().children:
        if window.get_wm_name() == 'TinyTracks':
            size = window.get_geometry()
            origin = root.translate_coords(window, 0, 0)
            return (origin.x, origin.y, origin.x + size.width, origin.y + size.height)
    return (0, 0, 960, 600)


def capture(binary, output, name, settings, environment, keys, wait):
    """Lance le jeu pour une scène et enregistre sa capture.
    @param binary Exécutable du jeu.
    @param output Dossier des captures.
    @param name Nom de la scène (fichier name.png).
    @param settings Réglages du joueur écrits dans settings.json.
    @param environment Variables d'environnement supplémentaires.
    @param keys Touches envoyées après le chargement.
    @param wait Attente maximale du chargement, en secondes.
    @return Chemin de la capture, ou None si le jeu s'est arrêté ou n'a pas fini de charger.
    """
    with tempfile.TemporaryDirectory() as data:
        folder = Path(data) / 'TinyTracks'
        folder.mkdir()
        (folder / 'settings.json').write_text(
            json.dumps({'format_version': 1, 'language': 'fr', **settings}), encoding='utf-8')
        env = {**os.environ, 'XDG_DATA_HOME': data, 'LIBGL_ALWAYS_SOFTWARE': '1', **environment}
        log = (output / f'{name}.log').open('w', encoding='utf-8')
        process = subprocess.Popen([str(binary)], cwd=binary.parent, env=env, stdout=log,
                                   stderr=subprocess.STDOUT)
        try:
            # Fin du chargement signalée dans le journal, puis fondu de l'écran de chargement.
            deadline = time.monotonic() + wait
            while LOADING_MARKER not in read_log(output / f'{name}.log'):
                if process.poll() is not None or time.monotonic() > deadline:
                    return None
                time.sleep(0.5)
            time.sleep(FADE_SECONDS)
            connection = display.Display()
            for key in keys:
                press(connection, key)
                time.sleep(1.5)
            time.sleep(1.0)
            path = output / f'{name}.png'
            ImageGrab.grab(xdisplay=os.environ.get('DISPLAY')).crop(window_box(connection)).save(path)
            connection.close()
            return path
        finally:
            process.terminate()
            try:
                process.wait(timeout=10)
            except subprocess.TimeoutExpired:
                process.kill()
            log.close()


def main():
    """Capture toutes les scènes et résume le résultat.
    @param none Aucun paramètre.
    @return Zéro si chaque scène a produit sa capture, un sinon.
    """
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--wait', type=float, default=300.0,
                        help='Attente maximale du chargement (s)')
    parser.add_argument('--only', action='append', help='Nom de scène à capturer')
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    failed = []
    for name, settings, environment, keys in SCENES:
        if args.only and name not in args.only:
            continue
        path = capture(args.binary.resolve(), args.output, name, settings, environment, keys,
                       args.wait)
        print(f'{name}: {path or "ÉCHEC (jeu arrêté)"}', flush=True)
        if path is None:
            failed.append(name)
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
