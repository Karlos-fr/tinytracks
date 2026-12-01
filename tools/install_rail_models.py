#!/usr/bin/env python3
"""@file install_rail_models.py
@brief Installe et contrôle les GLB V4 depuis l'archive de recette originale.
"""
import argparse
import hashlib
import json
import struct
import zipfile
from pathlib import Path

SOURCES = {
    "rail.straight_2": ("droits-et-courbes/straight_2.glb",),
    "rail.curve_r72_45": ("droits-et-courbes/curve_r72_45.glb",),
    "rail.turnout_r40_right": ("R40/r40-direct.glb", "R40/r40-devie.glb", "R40/r40-anime.glb"),
    "rail.turnout_r104_right": ("R104/r104-direct.glb", "R104/r104-devie.glb", "R104/r104-anime.glb"),
}


def metadata(data):
    """Lit le conteneur GLB v2 sans charger le moteur graphique."""
    if len(data) < 20 or len(data) > 32 * 1024 * 1024:
        raise ValueError("Taille GLB non admise")
    magic, version, total, size, kind = struct.unpack_from("<5I", data)
    if (magic, version, total, kind) != (0x46546c67, 2, len(data), 0x4e4f534a) or size > len(data)-20:
        raise ValueError("En-tête GLB invalide")
    document = json.loads(data[20:20+size])
    if not isinstance(document.get("meshes"), list) or not document["meshes"]:
        raise ValueError("Maillages absents")
    return document


def install(archive_path, catalog_path, output, dry_run=False):
    """Valide toutes les ressources avant de les installer atomiquement."""
    catalog = json.loads(Path(catalog_path).read_text(encoding="utf-8"))
    definitions = {piece["id"]: piece for piece in catalog["pieces"]}
    if set(definitions) != set(SOURCES):
        raise ValueError("Archive V4 incompatible avec ce catalogue")
    staged = {}
    with zipfile.ZipFile(archive_path) as archive:
        for name, members in SOURCES.items():
            piece = definitions[name]
            targets = [piece["model"]]
            if piece["family"] == "turnout":
                targets += [piece["diverging_model"], piece["animated_model"]]
            if len(members) != len(targets):
                raise ValueError("Contrat de poses incohérent")
            for index, (member, target) in enumerate(zip(members, targets)):
                if not target.startswith("assets/models/") or Path(target).name != target.split("/")[-1]:
                    raise ValueError("Chemin cible dangereux")
                data = archive.read(member)
                document = metadata(data)
                animated = bool(document.get("animations"))
                if animated != (index == 2):
                    raise ValueError(f"{member} : animation incohérente")
                if index != 2:
                    for key in ("textures", "images", "skins", "extensionsUsed", "extensionsRequired"):
                        if document.get(key):
                            raise ValueError(f"{member} : fonctionnalité non supportée {key}")
                staged[Path(target).name] = data
    output = Path(output)
    if not dry_run:
        output.mkdir(parents=True, exist_ok=True)
        for filename, data in staged.items():
            destination = output / filename
            temporary = destination.with_suffix(".tmp")
            temporary.write_bytes(data)
            temporary.replace(destination)
    for filename, data in staged.items():
        print(f"{filename}: {len(data)} octets, sha256={hashlib.sha256(data).hexdigest()}")
    print(f"PASS : {len(staged)} GLB vérifiés" + (" (sans installation)" if dry_run else " et installés"))


def main():
    """Exécute l'installation contrôlée depuis la ligne de commande."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("--catalog", type=Path, default=Path(__file__).resolve().parents[1]/"assets/rail_catalog.json")
    parser.add_argument("--output", type=Path, default=Path(__file__).resolve().parents[1]/"assets/models")
    parser.add_argument("--dry-run", action="store_true")
    args = parser.parse_args()
    install(args.archive, args.catalog, args.output, args.dry_run)


if __name__ == "__main__":
    main()
