#!/usr/bin/env python3
"""@file check_toolchains.py
@brief Vérifie, avant toute compilation, la présence et la version des chaînes Linux, Web et
       Android (N7.0) et dit clairement ce qui manque.

Sous Windows, la chaîne Linux est cherchée dans le chroot Ubuntu 24.04 d'une distribution WSL2
(voir docs/BUILD.md) ; sous Linux, directement sur la machine. Le script ne télécharge ni
n'installe rien : il liste les manques et renvoie un code non nul s'il en trouve.
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path


# Versions attendues, identiques à celles de docs/BUILD.md et des fichiers de build.
EMSDK_VERSION = '7.0.0'
NDK_VERSION = '30.0.16248370'
ANDROID_CMAKE_VERSION = '4.1.2'
ANDROID_PLATFORM = 'android-37.0'
GRADLE_VERSION = '9.8.2'
GCC_MAJOR = 14
LLVM_MAJOR = 20


class Report:
    """Accumule les contrôles réussis et les manques d'une vérification."""

    def __init__(self):
        """Prépare un rapport vide.
        @param none Aucun paramètre.
        @return Aucun (constructeur).
        """
        self.missing = []

    def check(self, platform, label, ok, detail=''):
        """Consigne et affiche un contrôle.
        @param platform Plateforme concernée (linux, web, android).
        @param label Outil ou élément contrôlé.
        @param ok Vrai si l'élément est présent et à la bonne version.
        @param detail Version trouvée, chemin ou explication du manque.
        @return Aucun (None).
        """
        status = 'OK     ' if ok else 'MANQUE '
        print(f'[{platform:7}] {status} {label}' + (f' — {detail}' if detail else ''), flush=True)
        if not ok:
            self.missing.append(f'{platform} : {label}' + (f' ({detail})' if detail else ''))


def run(command, timeout=120):
    """Exécute une commande et retourne sa sortie, sans lever d'exception.
    @param command Commande sous forme de liste, sans shell.
    @param timeout Délai maximal en secondes.
    @return Couple (code de retour, sortie standard et d'erreur fusionnées) ; code -1 si la
            commande est introuvable ou dépasse le délai.
    """
    try:
        result = subprocess.run(command, capture_output=True, text=True, timeout=timeout,
                                encoding='utf-8', errors='replace')
        return result.returncode, (result.stdout or '') + (result.stderr or '')
    except (OSError, subprocess.TimeoutExpired) as error:
        return -1, str(error)


def first_version(text):
    """Extrait le premier numéro de version d'un texte.
    @param text Sortie d'un outil, par exemple « gcc (Ubuntu 14.2.0) 14.2.0 ».
    @return Version « majeur.mineur[.correctif] », ou chaîne vide.
    """
    match = re.search(r'(\d+\.\d+(?:\.\d+)?)', text)
    return match.group(1) if match else ''


def check_linux(report, prefix):
    """Vérifie la chaîne Linux : GCC, LLVM, Xvfb, Python et ses modules.
    @param report Rapport à compléter.
    @param prefix Préfixe de commande pour entrer dans l'environnement Linux (vide sous Linux).
    @return Aucun (None).
    """
    code, _ = run(prefix + ['true'], timeout=180)
    if code != 0:
        report.check('linux', 'environnement Linux', False,
                     'commande d\'entrée en échec : ' + ' '.join(prefix))
        return
    tools = [
        ('g++-14', [f'g++-{GCC_MAJOR}', '--version'], str(GCC_MAJOR) + '.'),
        ('clang++-20', [f'clang++-{LLVM_MAJOR}', '--version'], str(LLVM_MAJOR) + '.'),
        ('clang-format-20', [f'clang-format-{LLVM_MAJOR}', '--version'], str(LLVM_MAJOR) + '.'),
        ('clang-tidy-20', [f'clang-tidy-{LLVM_MAJOR}', '--version'], str(LLVM_MAJOR) + '.'),
        ('cmake', ['cmake', '--version'], ''),
        ('ninja', ['ninja', '--version'], ''),
        ('git', ['git', '--version'], ''),
        ('xvfb-run', ['sh', '-c', 'command -v xvfb-run && command -v Xvfb'], ''),
        ('node', ['node', '--version'], ''),
        ('python3', ['python3', '--version'], '3.'),
    ]
    for label, command, expected in tools:
        code, output = run(prefix + command)
        version = first_version(output) if label != 'xvfb-run' else output.strip().replace('\n', ', ')
        ok = code == 0 and (not expected or version.startswith(expected))
        report.check('linux', label, ok, version or output.strip()[:80])
    code, output = run(prefix + ['sh', '-c', 'echo | g++-14 -fsanitize=address,undefined -x c++ - '
                                              '-o /tmp/tinytracks_asan_probe -Wl,--defsym=main=0 '
                                              '2>&1; echo rc=$?'])
    report.check('linux', 'runtimes ASan/UBSan (GCC)', 'rc=0' in output,
                 '' if 'rc=0' in output else output.strip()[-120:])
    modules = 'tree_sitter, tree_sitter_cpp, numpy, scipy, trimesh, shapely, PIL, Xlib'
    code, output = run(prefix + ['python3', '-c',
                                 'import importlib, sys\n'
                                 'missing = []\n'
                                 f'for name in "{modules}".split(", "):\n'
                                 '    try:\n'
                                 '        importlib.import_module(name)\n'
                                 '    except Exception:\n'
                                 '        missing.append(name)\n'
                                 'print(" ".join(missing))\n'
                                 'sys.exit(1 if missing else 0)'])
    report.check('linux', 'modules Python (' + modules + ')', code == 0,
                 output.strip() and 'absents : ' + output.strip())
    code, output = run(prefix + ['sh', '-c', 'echo "#include <X11/Xlib.h>\n#include <GL/gl.h>" | '
                                              'g++-14 -fsyntax-only -x c++ - 2>&1; echo rc=$?'])
    report.check('linux', 'en-têtes X11/OpenGL (build Raylib)', 'rc=0' in output,
                 '' if 'rc=0' in output else output.strip()[-120:])


def check_web(report, emsdk):
    """Vérifie emsdk et sa version d'Emscripten.
    @param report Rapport à compléter.
    @param emsdk Dossier emsdk, ou None s'il est introuvable.
    @return Aucun (None).
    """
    if emsdk is None or not (emsdk / 'emsdk.py').is_file():
        report.check('web', 'emsdk', False, 'définir EMSDK ou passer --emsdk')
        return
    version_file = emsdk / 'upstream' / 'emscripten' / 'emscripten-version.txt'
    version = version_file.read_text(encoding='utf-8').strip().strip('"') \
        if version_file.is_file() else ''
    report.check('web', f'Emscripten {EMSDK_VERSION}', version == EMSDK_VERSION,
                 f'{version or "absent"} dans {emsdk}')
    # node.exe à la racine de sa version sous Windows, bin/node ailleurs.
    nodes = sorted([*(emsdk / 'node').glob('*/bin/node'), *(emsdk / 'node').glob('*/node.exe')]) \
        if (emsdk / 'node').is_dir() else []
    report.check('web', 'Node.js d\'emsdk', bool(nodes), str(nodes[-1]) if nodes else '')


def android_sdk_root(argument):
    """Détermine le dossier du SDK Android.
    @param argument Chemin passé en argument, ou None.
    @return Chemin du SDK, ou None s'il est introuvable.
    """
    candidates = [argument, os.environ.get('ANDROID_HOME'), os.environ.get('ANDROID_SDK_ROOT')]
    if sys.platform == 'win32' and os.environ.get('LOCALAPPDATA'):
        candidates.append(str(Path(os.environ['LOCALAPPDATA']) / 'Android' / 'Sdk'))
    candidates.append(str(Path.home() / 'Android' / 'Sdk'))
    for candidate in candidates:
        if candidate and Path(candidate).is_dir():
            return Path(candidate)
    return None


def check_android(report, sdk):
    """Vérifie JDK, Gradle, SDK, NDK, CMake Android, émulateur, image système et AVD.
    @param report Rapport à compléter.
    @param sdk Dossier du SDK Android, ou None.
    @return Aucun (None).
    """
    code, output = run(['java', '-version'])
    report.check('android', 'JDK (java)', code == 0, first_version(output))
    gradle = shutil.which('gradle')
    wrapper = sorted((Path.home() / '.gradle' / 'wrapper' / 'dists').glob(
        f'gradle-{GRADLE_VERSION}-bin/*/gradle-{GRADLE_VERSION}/bin'))
    report.check('android', f'Gradle {GRADLE_VERSION}', bool(gradle) or bool(wrapper),
                 gradle or (str(wrapper[-1]) + ' (ajouter au PATH)' if wrapper else 'introuvable'))
    if sdk is None:
        report.check('android', 'SDK Android', False, 'définir ANDROID_HOME')
        return
    report.check('android', 'SDK Android', True, str(sdk))
    exe = '.exe' if sys.platform == 'win32' else ''
    expected = [
        (f'NDK {NDK_VERSION}', sdk / 'ndk' / NDK_VERSION / 'source.properties'),
        (f'CMake {ANDROID_CMAKE_VERSION}', sdk / 'cmake' / ANDROID_CMAKE_VERSION / 'bin' / f'cmake{exe}'),
        (f'plateforme {ANDROID_PLATFORM}', sdk / 'platforms' / ANDROID_PLATFORM / 'android.jar'),
        ('platform-tools (adb)', sdk / 'platform-tools' / f'adb{exe}'),
        ('émulateur', sdk / 'emulator' / f'emulator{exe}'),
    ]
    for label, path in expected:
        report.check('android', label, path.is_file(), str(path))
    build_tools = sorted((sdk / 'build-tools').glob('*')) if (sdk / 'build-tools').is_dir() else []
    report.check('android', 'build-tools', bool(build_tools),
                 ', '.join(path.name for path in build_tools))
    images = sorted((sdk / 'system-images').glob('*/*/x86_64')) \
        if (sdk / 'system-images').is_dir() else []
    report.check('android', 'image système x86_64', bool(images),
                 ', '.join(str(path.relative_to(sdk)) for path in images))
    avd_home = Path(os.environ.get('ANDROID_AVD_HOME', Path.home() / '.android' / 'avd'))
    avds = sorted(avd_home.glob('*.ini')) if avd_home.is_dir() else []
    report.check('android', 'appareil virtuel (AVD)', bool(avds),
                 ', '.join(path.stem for path in avds) or str(avd_home))


def main():
    """Lance les vérifications demandées et résume les manques.
    @param none Aucun paramètre.
    @return Zéro si tout est présent, un sinon.
    """
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('platforms', nargs='*', choices=['linux', 'web', 'android'],
                        help='Plateformes à vérifier (toutes par défaut)')
    parser.add_argument('--wsl-distribution', default='Ubuntu-22.04',
                        help='Distribution WSL2 qui héberge le chroot Linux (Windows seulement)')
    parser.add_argument('--chroot', default='/srv/noble',
                        help='Chroot Ubuntu 24.04 dans la distribution WSL ; vide pour la '
                             'distribution elle-même')
    parser.add_argument('--emsdk', type=Path, default=None, help='Dossier emsdk')
    parser.add_argument('--android-sdk', default=None, help='Dossier du SDK Android')
    args = parser.parse_args()
    args.platforms = args.platforms or ['linux', 'web', 'android']
    report = Report()
    if 'linux' in args.platforms:
        if sys.platform.startswith('linux'):
            prefix = []
        else:
            prefix = ['wsl', '-d', args.wsl_distribution, '-u', 'root', '--']
            if args.chroot:
                # Le script monte /proc, /dev, le disque du dépôt et active le venv du chroot.
                script = Path(__file__).resolve().with_name('linux_chroot.sh')
                drive = script.drive.rstrip(':').lower()
                wsl_script = f'/mnt/{drive}' + script.as_posix()[len(script.drive):]
                prefix += ['sh', wsl_script, '--root', args.chroot]
        check_linux(report, prefix)
    if 'web' in args.platforms:
        emsdk = args.emsdk or (Path(os.environ['EMSDK']) if os.environ.get('EMSDK') else None)
        if emsdk is None and (Path.home() / 'emsdk').is_dir():
            emsdk = Path.home() / 'emsdk'
        check_web(report, emsdk)
    if 'android' in args.platforms:
        check_android(report, android_sdk_root(args.android_sdk))
    if report.missing:
        print('\nÀ installer avant de compiler :')
        for item in report.missing:
            print(f'  - {item}')
        return 1
    print('\nToutes les chaînes demandées sont présentes.')
    return 0


if __name__ == '__main__':
    sys.exit(main())
