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
    env = dict(os.environ, TINYTRACKS_LOCALE='en-US', LIBGL_ALWAYS_SOFTWARE='1')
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
            window.set_input_focus(X.RevertToParent, X.CurrentTime)
            connection.sync()
            time.sleep(1)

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
                time.sleep(.15)
                xtest.fake_input(connection, X.KeyRelease, code)
                connection.sync()
                time.sleep(.15)

            # Disposition P4.D à 960 × 600 (échelle 1, voir ui/toolbar.hpp) : bouton rond centré
            # en (47, 47) ; tuiles de 58 px espacées de 8 px à partir de x = 84, puis séparateur,
            # Tourner et Supprimer ; la barre et les info-bulles restent au-dessus de y = 140.
            toggle = (47, 47)
            pieces = [(84 + 66 * index + 29, 47) for index in range(5)]
            rotate = (453, 47)
            delete = (519, 47)
            world = (0, 140, 960, 600)
            first = capture('01-closed')
            if reference is not None:
                with Image.open(reference) as expected:
                    require(first.size == expected.size and
                            ImageChops.difference(first, expected.convert('RGB')).getbbox() is None,
                            'Image différente selon le répertoire de lancement : asset introuvable')
            require(first.size == (960, 600), 'Taille initiale inattendue')
            click(*toggle)
            move(700, 500)
            opened = capture('02-toolbar-open')
            difference = ImageChops.difference(first, opened)
            require(difference.getbbox(), 'Le bouton rond n’ouvre pas la barre')
            require(difference.crop(world).getbbox() is None,
                    'Le clic sur le bouton rond modifie le monde')
            move(*pieces[1])
            tooltip = capture('02b-tooltip')
            require(ImageChops.difference(opened, tooltip).crop((100, 85, 300, 140)).getbbox(),
                    'Info-bulle absente au survol d’une tuile')
            move(660, 320)
            button(3, True)
            move(760, 320)
            button(3, False)
            orbit = capture('03-orbit')
            require(ImageChops.difference(tooltip, orbit).crop(world).getbbox(),
                    'Orbite au clic droit inactive')
            click(*pieces[0])
            move(450, 500)
            preview = capture('04a-preview')
            require(ImageChops.difference(orbit, preview).crop(world).getbbox(),
                    'Aperçu de rail absent')
            click(450, 500)
            placed = capture('04b-placed')
            require(ImageChops.difference(preview, placed).getbbox(), 'Pose de rail inactive')
            click(*rotate)
            move(520, 500)
            rotated = capture('04c-rotated-preview')
            require(ImageChops.difference(placed, rotated).getbbox(), 'Rotation de rail inactive')
            key('Escape')
            click(450, 500)
            click(*delete)
            move(700, 500)
            deleted = capture('04d-deleted')
            require(ImageChops.difference(placed, deleted).crop(world).getbbox(),
                    'Sélection ou suppression de rail inactive')
            click(700, 300)
            selected = capture('05-selection')
            require(ImageChops.difference(deleted, selected).getbbox(), 'Sélection inactive')
            key('Escape')
            cleared = capture('06-cancel')
            require(ImageChops.difference(selected, cleared).getbbox(), 'Annulation clavier inactive')
            key('r')
            time.sleep(1.2)
            centered = capture('07-recenter')
            require(ImageChops.difference(cleared, centered).getbbox(), 'Recentrage clavier inactif')
            move(660, 320)
            button(2, True)
            move(750, 370)
            button(2, False)
            panned = capture('08-pan')
            require(ImageChops.difference(centered, panned).crop(world).getbbox(),
                    'Déplacement caméra inactif')
            button(4, True)
            button(4, False)
            wheel = capture('09-wheel')
            require(ImageChops.difference(panned, wheel).getbbox(), 'Molette inactive')
            window.configure(width=640, height=400)
            connection.sync()
            small = capture('10-resize')
            require(small.size == (640, 400), 'Redimensionnement non appliqué')
            # À 400 px de haut, l'échelle de l'interface est bornée à 0,75 : bouton en (35, 35).
            click(35, 35)
            move(500, 300)
            require(ImageChops.difference(small, capture('11-folded-resize')).getbbox(),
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
