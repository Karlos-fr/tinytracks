#!/usr/bin/env python3
"""@file build_local.py
@brief Prépare et exécute les recettes locales des quatre plateformes.
"""

import argparse
import shlex
import shutil
import subprocess
import sys
from pathlib import Path


# Racine résolue indépendamment du répertoire d'appel.
ROOT = Path(__file__).resolve().parents[1]


def commands(target, configuration, extra):
    """Construit les commandes et les chemins d'artefacts de la recette.
    @param target Cible windows, linux, android ou web.
    @param configuration Configuration Debug ou Release.
    @param extra Arguments supplémentaires de configuration CMake.
    @return Couple (commandes, motifs de fichiers attendus).
    """
    if target == 'android':
        if extra:
            raise ValueError('Les options CMake supplémentaires ne sont pas transmises à Gradle.')
        return ([['gradle', '-p', 'platforms/android', '-PgameBuild=true',
                  '-PgraphicsProbe=false', 'assemble' + configuration]],
                [f'platforms/android/build/outputs/apk/{configuration.lower()}/*.apk'])
    directory = f'build/recipe-{target}-{configuration.lower()}'
    configure = ['cmake', '-S', '.', '-B', directory, '-G', 'Ninja',
                 f'-DCMAKE_BUILD_TYPE={configuration}', '-DTINYTRACKS_BUILD_APP=ON',
                 '-DTINYTRACKS_SCENE_PROBE=OFF', '-DTINYTRACKS_GRAPHICS_PROBE=OFF',
                 '-DTINYTRACKS_BUILD_TESTS=' + ('OFF' if target == 'web' else 'ON'), *extra]
    if target == 'web':
        configure.insert(0, 'emcmake')
        artifacts = [f'{directory}/tinytracks.{extension}' for extension in ('html', 'js', 'wasm')]
        tests = ['ctest', '--test-dir', directory, '--output-on-failure', '-R', '^coding_rules_']
    else:
        artifacts = [f'{directory}/tinytracks' + ('.exe' if target == 'windows' else '')]
        tests = ['ctest', '--test-dir', directory, '--output-on-failure']
    return [configure, ['cmake', '--build', directory], tests], artifacts


def main():
    """Exécute une recette ou affiche ses commandes sans effet de bord.
    @param none Aucun paramètre.
    @return Zéro en cas de succès, un en cas d'échec.
    """
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('target', choices=['windows', 'linux', 'android', 'web'])
    parser.add_argument('--configuration', choices=['Debug', 'Release'], default='Debug')
    parser.add_argument('--cmake-arg', action='append', default=[])
    parser.add_argument('--dry-run', action='store_true')
    args = parser.parse_args()
    if not args.dry_run and ((args.target == 'windows' and sys.platform != 'win32') or
                             (args.target == 'linux' and not sys.platform.startswith('linux'))):
        parser.error('Exécuter la recette native sur le système correspondant.')
    try:
        recipe, artifacts = commands(args.target, args.configuration, args.cmake_arg)
        for command in recipe:
            print(shlex.join(command), flush=True)
            if not args.dry_run:
                # Sous Windows, gradle est un script .bat que subprocess ne résout pas seul.
                executable = shutil.which(command[0]) or command[0]
                subprocess.run([executable, *command[1:]], cwd=ROOT, check=True)
        for pattern in artifacts:
            if args.dry_run:
                print(f'Attendu : {pattern}')
                continue
            matches = [path for path in ROOT.glob(pattern) if path.is_file()]
            if not matches:
                raise RuntimeError(f'Artefact absent : {pattern}')
            for path in sorted(matches):
                print(f'Produit : {path.relative_to(ROOT)} ({path.stat().st_size} octets)')
    except (OSError, ValueError, RuntimeError, subprocess.CalledProcessError) as error:
        print(f'Recette interrompue : {error}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
