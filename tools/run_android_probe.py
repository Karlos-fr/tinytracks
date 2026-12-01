#!/usr/bin/env python3
"""@file run_android_probe.py
@brief Exécute une sonde C++ autonome sur une cible Android via ADB.
"""

import argparse
import subprocess
from pathlib import Path
from uuid import uuid4


def main():
    """Transfère une sonde, la lance puis retire sa copie distante.
    @param none Aucun paramètre.
    @return Code de sortie d'ADB ou de la sonde distante.
    """
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--adb", default="adb", help="Chemin de l'exécutable ADB.")
    parser.add_argument("--serial", help="Identifiant de la cible donné par adb devices.")
    parser.add_argument("binary", type=Path, help="Exécutable Android lié à tester.")
    args = parser.parse_args()
    if not args.binary.is_file():
        parser.error(f"Exécutable local introuvable : {args.binary}")

    adb = [args.adb]
    if args.serial:
        adb.extend(("-s", args.serial))
    remote = f"/data/local/tmp/tinytracks-cxx-{uuid4().hex}"
    # Le chemin est entièrement généré ici et ne contient aucun caractère spécial du shell.
    try:
        pushed = subprocess.run([*adb, "push", str(args.binary), remote], check=False)
        if pushed.returncode:
            return pushed.returncode
        result = subprocess.run([*adb, "shell", f"chmod 700 {remote} && {remote}"], check=False)
    finally:
        cleanup = subprocess.run([*adb, "shell", "rm", "-f", remote], check=False)
    return result.returncode or cleanup.returncode


if __name__ == "__main__":
    raise SystemExit(main())
