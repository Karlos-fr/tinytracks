#!/usr/bin/env python3
"""@file recipe_linux.py
@brief Lance une recette intégrale Linux, facultativement depuis un clone Git neuf.
"""

import argparse
import subprocess
import sys
from pathlib import Path


# URL publique officielle du dépôt, sans authentification embarquée.
REPOSITORY = 'https://github.com/Karlos-fr/tinytracks.git'


def command(arguments, root, dry_run):
    """Exécute une commande et propage immédiatement son erreur.
    @param arguments Commande sous forme de séquence sans shell.
    @param root Dossier de travail.
    @param dry_run Affiche seulement la commande si vrai.
    @return Aucun (None).
    """
    print('+', ' '.join(map(str, arguments)), flush=True)
    if not dry_run:
        subprocess.run(arguments, cwd=root, check=True)


def run(args):
    """Valide le code et l'application Linux dans un dossier de compilation neuf.
    @param args Arguments du lanceur.
    @return Aucun (None).
    """
    checkout = Path(__file__).resolve().parents[1]
    if args.clone_dir is not None:
        clone = args.clone_dir.resolve()
        if clone.exists():
            raise ValueError(f'Le dossier de clone doit être inexistant : {clone}')
        command(['git', 'clone', '--branch', 'main', '--single-branch', args.repository,
                 str(clone)], Path.cwd(), args.dry_run)
        checkout = clone
    build_dir = checkout / 'build' / 'phase1-linux'
    if build_dir.exists():
        raise ValueError(f'Une recette propre exige un dossier de build inexistant : {build_dir}')
    extra = []
    for key, path in (('TINYTRACKS_RAYLIB_PREBUILT_DIR', args.raylib_prebuilt),
                      ('FETCHCONTENT_SOURCE_DIR_TINYTRACKS_JSON', args.json_source),
                      ('FETCHCONTENT_SOURCE_DIR_TINYTRACKS_CATCH2', args.catch2_source)):
        if path is not None:
            absolute = path.resolve()
            if not args.dry_run and not absolute.is_dir():
                raise ValueError(f'Dépendance absente : {absolute}')
            extra.append(f'-D{key}={absolute}')
    if args.quality:
        extra.extend(('-DTINYTRACKS_FORMAT_CHECK=ON', '-DTINYTRACKS_CLANG_TIDY=ON'))
    command(['cmake', '-S', str(checkout), '-B', str(build_dir), '-G', 'Ninja',
             '-DCMAKE_BUILD_TYPE=Release', '-DCMAKE_EXPORT_COMPILE_COMMANDS=ON',
             '-DTINYTRACKS_BUILD_APP=ON',
             '-DTINYTRACKS_BUILD_TESTS=ON', '-DTINYTRACKS_LINUX_UI_TEST=ON',
             '-DTINYTRACKS_P008_ASSETS=ON', *extra], checkout, args.dry_run)
    command(['cmake', '--build', str(build_dir), '--parallel', str(args.jobs)],
            checkout, args.dry_run)
    command(['ctest', '--test-dir', str(build_dir), '--output-on-failure',
             '--parallel', str(min(args.jobs, 4))], checkout, args.dry_run)
    if not args.dry_run:
        for variant in ('pastel', 'twilight'):
            model = build_dir / 'assets' / 'models' / f'{variant}.glb'
            if not model.is_file() or model.stat().st_size < 1000:
                raise RuntimeError(f'Ressource GLB non distribuée : {model}')
        for model_name in ('straight', 'curve_r32', 'curve_r40', 'curve_r56', 'curve_r72', 'curve_r88',
                           'curve_r104', 'curve_r120', 'crossing_90', 'turnout_r40_left',
                           'turnout_r40_left_diverging', 'turnout_r40_left_animated',
                           'turnout_r40_right', 'turnout_r40_right_diverging',
                           'turnout_r40_right_animated'):
            model = build_dir / 'assets' / 'models' / f'{model_name}.glb'
            if not model.is_file() or model.stat().st_size < 1000:
                raise RuntimeError(f'Ressource ferroviaire non distribuée : {model}')
        print(f'PASS : build, CTest et onze modèles GLB Linux sous {build_dir}')


def main():
    """Analyse les arguments et retourne un code d'échec si la recette échoue.
    @param none Aucun paramètre.
    @return Code de sortie du processus.
    """
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--clone-dir', type=Path, help='Nouveau dossier où cloner la branche main')
    parser.add_argument('--repository', default=REPOSITORY, help='Dépôt à cloner (GitHub par défaut)')
    parser.add_argument('--raylib-prebuilt', type=Path)
    parser.add_argument('--json-source', type=Path)
    parser.add_argument('--catch2-source', type=Path)
    parser.add_argument('--quality', action='store_true',
                        help='Active clang-format et clang-tidy avec diagnostics bloquants')
    parser.add_argument('--jobs', type=int, default=4)
    parser.add_argument('--dry-run', action='store_true')
    args = parser.parse_args()
    if not sys.platform.startswith('linux'):
        parser.error('Cette recette est réservée à Linux.')
    if not 1 <= args.jobs <= 32:
        parser.error('--jobs doit être compris entre 1 et 32.')
    try:
        run(args)
    except (OSError, ValueError, RuntimeError, subprocess.CalledProcessError) as error:
        print(f'ECHEC de recette Linux : {error}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
