#!/usr/bin/env python3
"""@file probe_cpp.py
@brief Mesure localement la disponibilité des fonctionnalités C++23 et C++26.
"""

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path


# Sondes indépendantes : aucune dépendance au moteur ni au GPU.
SOURCES = {
    "mode": r'''
#include <cstdio>
#if __cplusplus < 202100L
#error Mode C++23 requis
#endif
int main() { std::printf("%ld\n", static_cast<long>(__cplusplus)); return 0; }
''',
    "baseline": r'''
#include <array>
#include <cstddef>
#include <expected>
#include <span>
#include <ranges>
#include <utility>
#include <version>
int main() {
    constexpr std::array values{1, 2, 3};
    std::span<const int> view{values};
    std::expected<int, int> result{view[0] + view[2]};
    auto pairs = std::views::zip(values, values);
    return result.value() == 4 && std::ranges::distance(pairs) == 3 && std::to_underlying(std::byte{1}) == 1 ? 0 : 1;
}
''',
    "assert26": r'''
#include <string_view>
static_assert(true, std::string_view{"message"});
int main() { return 0; }
''',
    "pack26": r'''
/**
 * @brief Désigne le premier type du pack.
 * @tparam Ts Types du pack.
 */
template <class... Ts>
using First = Ts...[0];
int main() { return First<int, double>{0}; }
''',
}


def run(command, show_stderr=False):
    """Exécute une commande et affiche ses diagnostics.
    @param command Arguments du processus sans interpréteur de commandes.
    @param show_stderr Affiche aussi la sortie d'erreur lorsque la commande réussit.
    @return Vrai si le processus termine avec un code nul.
    """
    try:
        result = subprocess.run(command, capture_output=True, text=True, errors="replace", timeout=60)
    except (OSError, subprocess.TimeoutExpired) as error:
        print(error)
        return False
    if result.stdout.strip():
        print(result.stdout.strip())
    if (show_stderr or result.returncode) and result.stderr.strip():
        print(result.stderr.strip())
    return result.returncode == 0


def probe(args, directory, standard, name):
    """Compile puis, selon le mode, exécute une sonde indépendante.
    @param args Options de la chaîne de compilation.
    @param directory Répertoire temporaire des sondes.
    @param standard Option du standard C++.
    @param name Nom de la sonde.
    @return Vrai si toutes les étapes demandées réussissent.
    """
    source = directory / (name + ".cpp")
    header = f"/**\n * @file {source.name}\n * @brief Sonde temporaire du compilateur.\n */\n"
    doc = "/**\n * @brief Exécute la sonde.\n * @param none Aucun paramètre.\n * @return Zéro en cas de succès.\n */\n"
    source.write_text(header + SOURCES[name].lstrip().replace("int main()", doc + "int main()"), encoding="utf-8")
    suffix = ".obj" if args.style == "msvc" else ".o"
    output = directory / (name + (suffix if args.mode == "compile" else args.output_suffix))
    report_version = args.style == "msvc" and name == "mode" and standard == args.cxx23
    if args.style == "msvc":
        command = [args.compiler, "/nologo", standard, "/Zc:__cplusplus", "/permissive-", "/EHsc", *args.arg]
        # /Bv exige un fichier d'entrée pour afficher la version sans erreur D8003.
        if report_version:
            command.append("/Bv")
        if args.mode == "compile":
            command += ["/c", str(source), "/Fo" + str(output)]
        else:
            command += [str(source), "/Fe" + str(output), "/Fo" + str(directory / (name + ".obj"))]
    else:
        command = [args.compiler, standard, "-pedantic-errors", "-Wall", "-Wextra", *args.arg]
        if args.mode == "compile":
            command.append("-c")
        command += [str(source), "-o", str(output)]
    print(f"\n{standard} / {name} / {args.mode}", flush=True)
    success = run(command, show_stderr=report_version)
    if success and args.mode == "run":
        success = run([*args.runner, str(output)])
    print("PASS" if success else "FAIL", flush=True)
    return success


def main():
    """Exécute la matrice locale pour un compilateur.
    @param none Aucun paramètre.
    @return Zéro si le socle C++23 passe, un sinon.
    """
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--compiler", required=True)
    cli.add_argument("--style", choices=["gnu", "msvc"], default="gnu")
    cli.add_argument("--mode", choices=["compile", "link", "run"], default="run")
    cli.add_argument("--cxx23")
    cli.add_argument("--cxx26")
    cli.add_argument("--output-suffix", default=".exe" if sys.platform == "win32" else "")
    cli.add_argument("--arg", action="append", default=[])
    cli.add_argument("--runner", action="append", default=[])
    args = cli.parse_args()
    args.cxx23 = args.cxx23 or ("/std:c++23preview" if args.style == "msvc" else "-std=c++23")
    args.cxx26 = args.cxx26 or ("/std:c++latest" if args.style == "msvc" else "-std=c++2c")
    if args.style == "gnu":
        run([args.compiler, "--version"])
    with tempfile.TemporaryDirectory(prefix="tinytracks-cxx-") as temp:
        directory = Path(temp)
        baseline = [probe(args, directory, args.cxx23, name) for name in ("mode", "baseline")]
        experimental = [probe(args, directory, args.cxx26, name) for name in SOURCES]
    print(f"\nC++23 : {sum(baseline)}/{len(baseline)} ; C++26 expérimental : {sum(experimental)}/{len(experimental)} ; mode : {args.mode}")
    if args.mode != "run":
        print("Exécution sur la cible non vérifiée.")
    return 0 if all(baseline) else 1


if __name__ == "__main__":
    sys.exit(main())
