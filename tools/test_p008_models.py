#!/usr/bin/env python3
"""@file test_p008_models.py
@brief Contrôle le format des deux prototypes GLB et leur copie distribuée.
"""

import argparse
import hashlib
import json
import struct
from pathlib import Path


# Maillages et matériaux attendus pour la scène P0.08 validée.
EXPECTED_MESHES = 200
EXPECTED_MATERIALS = 16


def inspect_model(path):
    """Lit les métadonnées GLB du prototype sans moteur graphique.
    @param path Fichier GLB généré par TinyTracks.
    @return Empreinte SHA-256 et objet glTF validé.
    """
    data = path.read_bytes()
    if len(data) < 20:
        raise ValueError(f'{path}: fichier trop court')
    magic, version, length, chunk_size, chunk_type = struct.unpack_from('<5I', data)
    if (magic, version, length, chunk_type) != (0x46546C67, 2, len(data), 0x4E4F534A):
        raise ValueError(f'{path}: en-tête GLB 2.0 invalide')
    if chunk_size > len(data) - 20:
        raise ValueError(f'{path}: segment JSON tronqué')
    model = json.loads(data[20:20 + chunk_size])
    if (len(model.get('meshes', [])) != EXPECTED_MESHES or
            len(model.get('materials', [])) != EXPECTED_MATERIALS):
        raise ValueError(f'{path}: géométrie ou matériaux incomplets')
    if any(model.get(key) for key in ('textures', 'images', 'skins', 'animations',
                                       'extensionsUsed', 'extensionsRequired')):
        raise ValueError(f'{path}: fonctionnalités non supportées par le chargeur')
    if not model.get('buffers') or any('uri' in value for value in model['buffers']):
        raise ValueError(f'{path}: référence externe non autorisée')
    emissive = sum(bool(material.get('emissiveFactor') and
                        any(channel > 0 for channel in material['emissiveFactor']))
                   for material in model['materials'])
    if emissive < 1:
        raise ValueError(f'{path}: matériaux émissifs absents')
    return hashlib.sha256(data).hexdigest(), model


def verify(source, distributed):
    """Compare deux modèles originaux aux ressources distribuées.
    @param source Répertoire du générateur de modèles.
    @param distributed Répertoire des modèles intégrés au jeu.
    @return Aucun (None) en cas de conformité.
    """
    fingerprints = []
    for variant in ('pastel', 'twilight'):
        digest, model = inspect_model(source / f'{variant}.glb')
        copied, _ = inspect_model(distributed / f'{variant}.glb')
        if digest != copied:
            raise ValueError(f'{variant}: fichier distribué différent de celui produit')
        fingerprints.append(digest)
        print(f'{variant}: {len(model["meshes"])} maillages, sha256={digest}')
    if len(set(fingerprints)) != 2:
        raise ValueError('Les deux palettes ont des fichiers identiques')
    print('PASS: deux GLB complets et copiés dans les ressources du jeu')


def main():
    """Lance la recette des fichiers à partir de la ligne de commande.
    @param none Aucun paramètre.
    @return Aucun (None).
    """
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('distributed', type=Path)
    args = parser.parse_args()
    verify(args.source, args.distributed)


if __name__ == '__main__':
    main()
