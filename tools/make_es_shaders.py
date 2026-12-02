"""
@file make_es_shaders.py
@brief Produit et vérifie les variantes GLSL ES 3.00 (WebGL2, Android) des shaders GLSL 330.

Les deux dialectes partagent le même corps (in/out, texture(), sampler2DShadow, tableaux
constants, boucles à sortie dynamique) ; seule l'en-tête change. Les sources de référence sont
dans assets/shaders/glsl330 : bloc documentaire, puis « #version 330 », puis le corps. La
variante ES place « #version 300 es » en première ligne (exigence pratique de WebGL), recopie le
bloc documentaire en signalant sa génération, puis ajoute les précisions explicites (obligatoires
en ES pour float dans un fragment shader et pour sampler2DShadow).

Usage :
    python tools/make_es_shaders.py            régénère assets/shaders/glsl300es
    python tools/make_es_shaders.py --check    échoue si une variante diffère ou si les deux
                                               dialectes ne déclarent pas les mêmes uniformes
"""

import argparse
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent / "assets" / "shaders"
SOURCE_DIR = ROOT / "glsl330"
TARGET_DIR = ROOT / "glsl300es"
SUFFIXES = (".vs", ".fs")
VERTEX_PRECISION = "precision highp float;\nprecision highp int;\n"
FRAGMENT_PRECISION = (
    "precision highp float;\n"
    "precision highp int;\n"
    "precision mediump sampler2D;\n"
    "precision highp sampler2DShadow;\n"
)
UNIFORM = re.compile(r"^\s*uniform\s+(?:(?:lowp|mediump|highp)\s+)?(\w+)\s+(\w+)\s*(\[\s*\d+\s*\])?\s*;",
                     re.MULTILINE)


def split_source(source: Path):
    """Sépare un shader 330 en bloc documentaire et corps.
    @param source Chemin du shader GLSL 330.
    @return Couple (bloc documentaire, corps après la ligne #version).
    """
    text = source.read_text(encoding="utf-8")
    match = re.match(r"\s*(/\*\*.*?\*/)\s*\n#version 330[ \t]*\n", text, re.DOTALL)
    if match is None:
        raise SystemExit(f"{source}: bloc /** @file */ puis #version 330 attendus en tête")
    block = match.group(1)
    if f"@file {source.name}" not in block or "@brief" not in block:
        raise SystemExit(f"{source}: @file {source.name} et @brief attendus dans l'en-tête")
    return block, text[match.end():]


def convert(source: Path) -> str:
    """Construit le texte de la variante GLSL ES 3.00.
    @param source Chemin du shader GLSL 330.
    @return Contenu complet de la variante ES.
    """
    block, body = split_source(source)
    note = (f" *\n * Variante GLSL ES 3.00 générée par tools/make_es_shaders.py depuis "
            f"glsl330/{source.name} :\n * ne pas modifier à la main.\n */")
    block = block[: -len("*/")].rstrip() + "\n" + note
    precision = VERTEX_PRECISION if source.suffix == ".vs" else FRAGMENT_PRECISION
    return "#version 300 es\n" + block + "\n" + precision + body


def uniforms(text: str):
    """Liste les uniformes déclarés (type, nom, taille de tableau).
    @param text Source GLSL.
    @return Ensemble des déclarations normalisées.
    """
    return {(kind, name, (size or "").replace(" ", "")) for kind, name, size in UNIFORM.findall(text)}


def main() -> int:
    """Régénère ou vérifie les variantes ES de tous les shaders.
    @return Code de sortie : 0 si tout est conforme.
    """
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[2])
    parser.add_argument("--check", action="store_true", help="vérifier sans écrire")
    args = parser.parse_args()
    sources = sorted(p for p in SOURCE_DIR.iterdir() if p.suffix in SUFFIXES)
    if not sources:
        print(f"aucun shader dans {SOURCE_DIR}", file=sys.stderr)
        return 1
    failures = []
    expected_names = {p.name for p in sources}
    present = {p.name for p in TARGET_DIR.iterdir() if p.suffix in SUFFIXES} if TARGET_DIR.is_dir() else set()
    for extra in sorted(present - expected_names):
        failures.append(f"{TARGET_DIR / extra}: variante sans source glsl330")
    for source in sources:
        target = TARGET_DIR / source.name
        generated = convert(source)
        if args.check:
            if not target.is_file():
                failures.append(f"{target}: variante absente")
                continue
            current = target.read_text(encoding="utf-8")
            if uniforms(current) != uniforms(source.read_text(encoding="utf-8")):
                failures.append(f"{target}: uniformes différents de glsl330/{source.name}")
            if current != generated:
                failures.append(f"{target}: diffère de la génération (relancer l'outil)")
        else:
            TARGET_DIR.mkdir(exist_ok=True)
            target.write_text(generated, encoding="utf-8", newline="\n")
            print(target)
    for failure in failures:
        print(failure, file=sys.stderr)
    if args.check and not failures:
        print(f"{len(sources)} shaders : variantes GLSL ES 3.00 conformes")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
