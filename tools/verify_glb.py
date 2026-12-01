#!/usr/bin/env python3
"""@file verify_glb.py
@brief Contrôle les modèles GLB V4 contre les restrictions du chargeur Raylib statique.
"""
import argparse
import json
import struct
import zipfile
from pathlib import Path


def inspect_glb(data):
    """Extrait et vérifie les métadonnées GLB attendues par RaylibModel."""
    if len(data) < 20 or len(data) > 32 * 1024 * 1024:
        raise ValueError("Taille GLB invalide")
    magic, version, total, json_size, chunk_type = struct.unpack_from("<5I", data)
    if (magic, version, total, chunk_type) != (0x46546c67, 2, len(data), 0x4e4f534a):
        raise ValueError("En-tête GLB invalide")
    if json_size > len(data) - 20:
        raise ValueError("Taille JSON invalide")
    obj = json.loads(data[20:20 + json_size])
    if not obj.get("meshes") or len(obj["meshes"]) > 4096:
        raise ValueError("Maillages absents")
    if len(obj.get("buffers", [])) != 1 or "uri" in obj["buffers"][0]:
        raise ValueError("Buffer externe")
    for key in ("textures", "images", "skins", "animations", "extensionsUsed", "extensionsRequired"):
        if obj.get(key):
            raise ValueError(f"Fonction non supportée par RaylibModel : {key}")
    return obj


def main():
    """Teste les GLB du prototype V4 depuis son archive de recette."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    args = parser.parse_args()
    expected = {
        "droits-et-courbes/straight_2.glb": 3,
        "droits-et-courbes/curve_r72_45.glb": 3,
        "R40/r40-direct.glb": 12,
        "R40/r40-devie.glb": 12,
        "R104/r104-direct.glb": 12,
        "R104/r104-devie.glb": 12,
    }
    with zipfile.ZipFile(args.archive) as archive:
        for path, count in expected.items():
            model = inspect_glb(archive.read(path))
            if len(model["meshes"]) != count:
                raise ValueError(f"{path} : nombre de maillages incorrect")
            print(f"PASS {path}: {count} maillages")
        for path in ("R40/r40-anime.glb", "R104/r104-anime.glb"):
            try:
                inspect_glb(archive.read(path))
            except ValueError as exc:
                if "animations" not in str(exc):
                    raise
                print(f"REJET ATTENDU {path}: {exc}")
            else:
                raise ValueError(f"{path} accepté malgré ses animations")
    print("6 GLB statiques compatibles ; 2 GLB animés refusés comme prévu")


if __name__ == "__main__":
    main()
