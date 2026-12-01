#!/usr/bin/env python3
"""@file generate_graphics_fixture.py
@brief Produit une scène GLB minimale pour la recette graphique P0.07.
"""

import argparse
import json
import struct
import zlib
from pathlib import Path


def png_chunk(kind, data):
    """Construit un bloc PNG avec son contrôle d'intégrité.
    @param kind Identifiant de bloc sur quatre octets.
    @param data Octets du contenu.
    @return Octets du bloc PNG.
    """
    return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))


def generate(path, emissive_texture):
    """Écrit un triangle GLB autonome avec un matériau émissif.
    @param path Fichier de destination.
    @param emissive_texture Ajoute une texture blanche au matériau émissif lorsqu'elle vaut vrai.
    @return Aucun (void).
    """
    positions = struct.pack('<9f', -1, -1, 0, 1, -1, 0, 0, 1, 0)
    normals = struct.pack('<9f', 0, 0, 1, 0, 0, 1, 0, 0, 1)
    binary = positions + normals
    scene = {
        'asset': {'version': '2.0', 'generator': 'TinyTracks P0.07'},
        'scene': 0, 'scenes': [{'nodes': [0]}], 'nodes': [{'mesh': 0}],
        'meshes': [{'primitives': [{'attributes': {'POSITION': 0, 'NORMAL': 1}, 'material': 0}]}],
        'materials': [{'pbrMetallicRoughness': {'baseColorFactor': [0, 1, 0, 1]}, 'emissiveFactor': [0, 0.5, 0]}],
        'buffers': [{'byteLength': len(binary)}],
        'bufferViews': [{'buffer': 0, 'byteOffset': offset, 'byteLength': 36, 'target': 34962} for offset in (0, 36)],
        'accessors': [
            {'bufferView': 0, 'componentType': 5126, 'count': 3, 'type': 'VEC3', 'min': [-1, -1, 0], 'max': [1, 1, 0]},
            {'bufferView': 1, 'componentType': 5126, 'count': 3, 'type': 'VEC3'},
        ],
    }
    if emissive_texture:
        # Un pixel blanc RVB préserve exactement le facteur émissif du matériau.
        image = b'\x89PNG\r\n\x1a\n'
        image += png_chunk(b'IHDR', struct.pack('>IIBBBBB', 1, 1, 8, 2, 0, 0, 0))
        image += png_chunk(b'IDAT', zlib.compress(b'\x00\xff\xff\xff'))
        image += png_chunk(b'IEND', b'')
        scene['bufferViews'].append({'buffer': 0, 'byteOffset': len(binary), 'byteLength': len(image)})
        scene['images'] = [{'bufferView': 2, 'mimeType': 'image/png'}]
        scene['textures'] = [{'source': 0}]
        scene['materials'][0]['emissiveTexture'] = {'index': 0}
        binary += image
        scene['buffers'][0]['byteLength'] = len(binary)
        binary += b'\x00' * (-len(binary) % 4)
    payload = json.dumps(scene, separators=(',', ':')).encode('utf-8')
    payload += b' ' * (-len(payload) % 4)
    chunks = struct.pack('<I4s', len(payload), b'JSON') + payload + struct.pack('<I4s', len(binary), b'BIN\x00') + binary
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(struct.pack('<4sII', b'glTF', 2, 12 + len(chunks)) + chunks)


def main():
    """Produit le fichier demandé.
    @param none Aucun paramètre.
    @return Aucun (void).
    """
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    parser.add_argument('--emissive-texture', action='store_true')
    args = parser.parse_args()
    generate(args.output, args.emissive_texture)


if __name__ == '__main__':
    main()
