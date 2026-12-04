#!/usr/bin/env python3
"""@file test_rail_models.py
@brief Vérifie les GLB V4 générés et leur copie auprès de l'exécutable.
"""

import argparse
import hashlib
import json
import struct
from pathlib import Path


def inspect(path, animated):
    """Valide le conteneur et le sous-ensemble glTF utilisé par TinyTracks.
    @param path Fichier GLB généré par les sources artistiques.
    @param animated Vrai si deux clips de morphing sont attendus.
    @return Empreinte SHA-256 du fichier valide.
    """
    data = path.read_bytes()
    if len(data) < 20 or len(data) > 32 * 1024 * 1024:
        raise ValueError(f'{path}: taille invalide')
    magic, version, length, chunk_size, chunk_type = struct.unpack_from('<5I', data)
    if (magic, version, length, chunk_type) != (0x46546C67, 2, len(data), 0x4E4F534A):
        raise ValueError(f'{path}: en-tête GLB 2.0 invalide')
    if chunk_size > len(data) - 20:
        raise ValueError(f'{path}: segment JSON tronqué')
    model = json.loads(data[20:20 + chunk_size])
    if not model.get('meshes') or not model.get('materials') or not model.get('buffers'):
        raise ValueError(f'{path}: géométrie ou matériaux absents')
    if any('uri' in value for value in model['buffers']):
        raise ValueError(f'{path}: ressource externe interdite')
    animations = model.get('animations', [])
    if animated:
        # Deux clips (aller, retour) au moins ; les pièces à trois ou quatre positions en ont plus.
        if len(animations) < 2:
            raise ValueError(f'{path}: clips attendus absents')
    elif animations:
        raise ValueError(f'{path}: animation inattendue sur une pose statique')
    if any(model.get(key) for key in ('textures', 'images', 'skins',
                                      'extensionsUsed', 'extensionsRequired')):
        raise ValueError(f'{path}: fonctionnalité non supportée')
    return hashlib.sha256(data).hexdigest()


def verify(catalog_path, generated, distributed):
    """Compare chaque GLB ferroviaire du catalogue, régénéré, à la ressource distribuée.
    @param catalog_path Catalogue JSON partagé avec les générateurs et le jeu.
    @param generated Dossier des sorties fraîches des générateurs de art/prototypes/p203.
    @param distributed Dossier des assets copiés auprès du binaire (copie de assets/models).
    @return Aucun (None) en cas de conformité ; lève ValueError au premier écart.
    """
    catalog = json.loads(catalog_path.read_text(encoding='utf-8'))
    expected = {}
    for piece in catalog['pieces']:
        # Voies produites par generate.py, animate_turnout.py, turnout_kit.py et network_kit.py ;
        # routes, décor et passage à niveau ont leurs propres générateurs, hors de ce contrôle.
        if piece['family'] not in ('straight', 'curve', 'crossing', 'turnout'):
            continue
        for key in ('model', 'diverging_model', 'diverging_right_model', 'diverging_far_model'):
            if piece.get(key):
                expected[Path(piece[key]).name] = False
        if piece.get('animated_model'):
            expected[Path(piece['animated_model']).name] = True
    differences = []
    for filename, animated in sorted(expected.items()):
        source_hash = inspect(generated / filename, animated)
        copied_hash = inspect(distributed / filename, animated)
        if source_hash != copied_hash:
            differences.append(filename)
    if differences:
        raise ValueError('GLB versionnés différents de la génération fraîche : ' +
                         ', '.join(differences))
    print(f'PASS: {len(expected)} GLB ferroviaires régénérés identiques octet pour octet aux '
          'fichiers distribués')


def main():
    """Analyse les chemins de la recette et exécute les contrôles.
    @param none Aucun paramètre.
    @return Aucun (None).
    """
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('catalog', type=Path)
    parser.add_argument('generated', type=Path)
    parser.add_argument('distributed', type=Path)
    args = parser.parse_args()
    verify(args.catalog, args.generated, args.distributed)


if __name__ == '__main__':
    main()
