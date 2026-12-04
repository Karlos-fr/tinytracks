#!/usr/bin/env python3
"""@file test_linux_ui.py
@brief Recette graphique du socle TinyTracks sur un serveur X11 isolé.
"""

import argparse
import os
import subprocess
import time
from pathlib import Path

from PIL import Image, ImageChops
from Xlib import X, XK, display, protocol
from Xlib.ext import xtest


def require(condition, message):
    """Interrompt la recette si une propriété observable est fausse.
    @param condition Résultat du contrôle.
    @param message Diagnostic en cas d'échec.
    @return Aucun (None).
    """
    if not condition:
        raise RuntimeError(message)


# Repère écrit par le jeu à la fin du chargement (rendering/raylib_renderer.cpp).
LOADING_MARKER = 'TinyTracks: loading complete'
# Zone comparée entre deux captures : tout l'écran sauf la bande de l'horloge, qui avance
# avec le temps du jeu (l'ambiance est figée sur l'après-midi par TINYTRACKS_AMBIENCE).
STABLE = (0, 0, 960, 540)
# Écart de luminance toléré entre deux captures d'une scène immobile : llvmpipe fait scintiller
# légèrement quelques pixels (feux du matériel roulant), jusqu'à 16 niveaux mesurés.
PIXEL_TOLERANCE = 32
# Écart toléré dans le monde à l'ouverture de la barre : la grille de pose apparaît en mode
# édition (49 niveaux au plus mesurés), alors qu'un rail posé ou sélectionné dépasse 100.
GRID_TOLERANCE = 64
# Circuit de démonstration sans voitures (voir app/application.cpp, TINYTRACKS_DEMO_CIRCUIT).
STATIC_CIRCUIT = 'turnouts'
# Nombre maximal de comparaisons d'images pour attendre la fin du fondu.
SETTLE_ATTEMPTS = 60
# Attente maximale du chargement, en dixièmes de seconde (rendu logiciel llvmpipe).
LOADING_TIMEOUT_TENTHS = 1800


def changed(first, second, box=None, tolerance=None):
    """Compare deux captures en ignorant les variations faibles du rendu logiciel.
    @param first Première image RGB.
    @param second Seconde image RGB de même taille.
    @param box Zone (gauche, haut, droite, bas) comparée, ou None pour toute l'image.
    @param tolerance Écart de luminance ignoré, PIXEL_TOLERANCE si None.
    @return Boîte englobante des pixels qui diffèrent de plus de la tolérance, ou None.
    """
    difference = ImageChops.difference(first, second)
    if box is not None:
        difference = difference.crop(box)
    limit = PIXEL_TOLERANCE if tolerance is None else tolerance
    return difference.convert('L').point(lambda value: 255 if value > limit else 0).getbbox()


def run(executable, output, working_directory=None, reference=None, demo=False):
    """Pilote la fenêtre réelle par les événements natifs XTest.
    @param executable Chemin absolu du binaire à contrôler.
    @param output Dossier des captures et du journal.
    @param working_directory Dossier de travail optionnel du jeu.
    @param reference Capture de référence à comparer au lancement, si fournie.
    @param demo Vrai pour recetter le diorama distinct au lieu du plateau normal.
    @return Aucun (None).
    """
    output.mkdir(parents=True, exist_ok=True)
    # Circuit sans circulation routière : le monde reste immobile entre deux captures.
    env = dict(os.environ, TINYTRACKS_LOCALE='en-US', LIBGL_ALWAYS_SOFTWARE='1',
               TINYTRACKS_DEMO_CIRCUIT=STATIC_CIRCUIT, TINYTRACKS_AMBIENCE='afternoon')
    with (output / 'game.log').open('w', encoding='utf-8') as log:
        command = [str(executable)] + (['--demo'] if demo else [])
        process = subprocess.Popen(command, cwd=working_directory or executable.parent,
                                   env=env, stdout=log, stderr=subprocess.STDOUT)
        connection = None
        try:
            connection = display.Display()
            root = connection.screen().root
            window = None
            for _ in range(100):
                require(process.poll() is None, 'Arrêt prématuré du jeu')
                window = next((w for w in root.query_tree().children
                               if w.get_wm_name() == 'TinyTracks'), None)
                if window:
                    break
                time.sleep(.1)
            require(window is not None, 'Fenêtre TinyTracks absente')
            # Le chargement est étalé sur plusieurs images (N7.2) et dure sous rendu logiciel
            # bien plus qu'une seconde : attendre son repère dans le journal, puis le fondu.
            for _ in range(LOADING_TIMEOUT_TENTHS):
                require(process.poll() is None, 'Arrêt prématuré du jeu')
                if LOADING_MARKER in (output / 'game.log').read_text(encoding='utf-8',
                                                                      errors='replace'):
                    break
                time.sleep(.1)
            else:
                raise RuntimeError('Chargement non terminé dans le délai imparti')
            window.set_input_focus(X.RevertToParent, X.CurrentTime)
            connection.sync()
            time.sleep(2)

            def capture(name):
                """Capture la fenêtre affichée, sans substitution de rendu.
                @param name Nom de fichier sans extension.
                @return Image RGB de la fenêtre.
                """
                time.sleep(.6)
                size = window.get_geometry()
                raw = window.get_image(0, 0, size.width, size.height, X.ZPixmap, 0xffffffff)
                image = Image.frombytes('RGB', (size.width, size.height), raw.data, 'raw', 'BGRX')
                image.save(output / (name + '.png'))
                return image

            def move(x, y):
                """Déplace la souris dans le repère de la fenêtre.
                @param x Abscisse locale en pixels.
                @param y Ordonnée locale en pixels.
                @return Aucun (None).
                """
                point = root.translate_coords(window, x, y)
                xtest.fake_input(connection, X.MotionNotify, x=point.x, y=point.y)
                connection.sync()
                time.sleep(.12)

            def button(number, down):
                """Injecte un appui ou relâchement du bouton.
                @param number Numéro de bouton X11.
                @param down Vrai à l'appui, faux au relâchement.
                @return Aucun (None).
                """
                xtest.fake_input(connection, X.ButtonPress if down else X.ButtonRelease, number)
                connection.sync()
                time.sleep(.15)

            def click(x, y):
                """Clique sur un point de la fenêtre.
                @param x Abscisse locale en pixels.
                @param y Ordonnée locale en pixels.
                @return Aucun (None).
                """
                move(x, y)
                button(1, True)
                # Appui maintenu plusieurs images : sous llvmpipe, une image dure plus de 0,15 s.
                time.sleep(.35)
                button(1, False)

            def key(name):
                """Injecte une touche du clavier natif.
                @param name Nom X11 de la touche.
                @return Aucun (None).
                """
                code = connection.keysym_to_keycode(XK.string_to_keysym(name))
                require(code != 0, 'Touche X11 inconnue')
                xtest.fake_input(connection, X.KeyPress, code)
                connection.sync()
                time.sleep(.5)
                xtest.fake_input(connection, X.KeyRelease, code)
                connection.sync()
                time.sleep(.15)

            # Disposition à 960 × 600 depuis les groupes N5/N6 (voir ui/toolbar.hpp et
            # ui/theme.hpp) : la barre de plus de quinze tuiles est réduite en largeur à l'échelle
            # 0,71 environ ; bouton rond centré en (33, 33), tuiles espacées de 47 px à partir de
            # x = 78, Tourner en x = 594 et Supprimer en x = 640 ; la barre et les info-bulles
            # restent au-dessus de y = 140. Positions relevées sur la capture du jeu.
            toggle = (33, 33)
            pieces = [(78 + 47 * index, 33) for index in range(5)]
            rotate = (594, 33)
            delete = (640, 33)
            # Le monde s'arrête au-dessus de l'horloge (bas de l'écran), qui avance seule.
            world = STABLE[:1] + (140,) + STABLE[2:]
            # Le fondu de l'écran de chargement dure plusieurs images lentes : attendre deux
            # captures identiques à une seconde d'intervalle avant la première vérification.
            previous = capture('00-settling')
            for _ in range(SETTLE_ATTEMPTS):
                time.sleep(1)
                current = capture('00-settling')
                if changed(previous, current, STABLE) is None:
                    break
                previous = current
            else:
                raise RuntimeError('Image instable après le chargement')
            first = capture('01-closed')
            if reference is not None:
                with Image.open(reference) as expected:
                    require(first.size == expected.size and
                            changed(first, expected.convert('RGB')) is None,
                            'Image différente selon le répertoire de lancement : asset introuvable')
            require(first.size == (960, 600), 'Taille initiale inattendue')
            click(*toggle)
            move(700, 500)
            opened = capture('02-toolbar-open')
            require(changed(first, opened), 'Le bouton rond n’ouvre pas la barre')
            require(changed(first, opened, world, GRID_TOLERANCE) is None,
                    'Le clic sur le bouton rond modifie le monde')
            move(*pieces[1])
            tooltip = capture('02b-tooltip')
            require(changed(opened, tooltip, (100, 60, 300, 140)),
                    'Info-bulle absente au survol d’une tuile')
            move(660, 320)
            button(3, True)
            move(760, 320)
            button(3, False)
            orbit = capture('03-orbit')
            require(changed(tooltip, orbit, world),
                    'Orbite au clic droit inactive')
            click(*pieces[0])
            move(450, 500)
            preview = capture('04a-preview')
            require(changed(orbit, preview, world),
                    'Aperçu de rail absent')
            click(450, 500)
            placed = capture('04b-placed')
            require(changed(preview, placed), 'Pose de rail inactive')
            click(*rotate)
            move(520, 500)
            rotated = capture('04c-rotated-preview')
            require(changed(placed, rotated), 'Rotation de rail inactive')
            key('Escape')
            click(450, 500)
            click(*delete)
            move(700, 500)
            deleted = capture('04d-deleted')
            require(changed(placed, deleted, world),
                    'Sélection ou suppression de rail inactive')
            click(700, 300)
            selected = capture('05-selection')
            require(changed(deleted, selected), 'Sélection inactive')
            key('Escape')
            cleared = capture('06-cancel')
            require(changed(selected, cleared), 'Annulation clavier inactive')
            key('r')
            time.sleep(1.2)
            centered = capture('07-recenter')
            require(changed(cleared, centered), 'Recentrage clavier inactif')
            move(660, 320)
            button(2, True)
            move(750, 370)
            button(2, False)
            panned = capture('08-pan')
            require(changed(centered, panned, world),
                    'Déplacement caméra inactif')
            button(4, True)
            button(4, False)
            wheel = capture('09-wheel')
            require(changed(panned, wheel), 'Molette inactive')
            window.configure(width=640, height=400)
            connection.sync()
            small = capture('10-resize')
            require(small.size == (640, 400), 'Redimensionnement non appliqué')
            # À 400 px de haut, l'échelle de l'interface est bornée à 0,75 : bouton en (35, 35).
            click(35, 35)
            move(500, 300)
            require(changed(small, capture('11-folded-resize')),
                    'Bouton rond inactif après redimensionnement')
            wm_protocols = connection.intern_atom('WM_PROTOCOLS')
            wm_delete = connection.intern_atom('WM_DELETE_WINDOW')
            window.send_event(protocol.event.ClientMessage(window=window, client_type=wm_protocols,
                                                           data=(32, [wm_delete, 0, 0, 0, 0])))
            connection.sync()
            require(process.wait(timeout=5) == 0, 'Fermeture du jeu en erreur')
            print('PASS : barre d’outils, info-bulle, caméra souris, aperçu, rotation, pose, sélection, '
                  'suppression, resize, fermeture')
        finally:
            if process.poll() is None:
                process.terminate()
                process.wait(timeout=5)
            if connection is not None:
                connection.close()


def main():
    """Exécute la recette avec les chemins fournis par le développeur.
    @param none Aucun paramètre.
    @return Aucun (None).
    """
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--cwd', type=Path, help='Répertoire de travail distinct de l’exécutable')
    parser.add_argument('--reference', type=Path, help='Image à comparer au lancement')
    parser.add_argument('--demo', action='store_true', help='Recetter le diorama séparé')
    args = parser.parse_args()
    run(args.executable.resolve(), args.output.resolve(),
        args.cwd.resolve() if args.cwd else None,
        args.reference.resolve() if args.reference else None,
        args.demo)


if __name__ == '__main__':
    main()
