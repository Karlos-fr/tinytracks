#!/usr/bin/env python3
"""@file generate.py
@brief Produit les voitures jouets des routes (P8.A3) : citadine, break, camionnette et bus.

Modèles originaux au style « jouet » : carrosserie à arêtes chanfreinées, habitacle vitré,
grosses roues, phares et feux arrière. Chaque voiture est exportée en deux GLB : la carrosserie
(`car_<nom>_body.glb`, matière blanche que le jeu teinte de la couleur de la voiture) et les
détails (`car_<nom>_trim.glb` : vitres, roues, phares, feux, pare-chocs), jamais teintés.

Repère : 1 unité = 64 mm, Y vers le haut, roues posées à Y = 0, origine au centre de la voiture,
avant vers -Z (comme les locomotives). Les longueurs sont celles de simulation/traffic.hpp.
"""
import argparse
import math
from pathlib import Path

import numpy as np
import trimesh as tm

CARS = {
    'city': {'length': 1.30, 'width': .78, 'sill': .12, 'belt': .42, 'roof': .74,
             'cabin': (-.12, .46), 'wheel': .15, 'hood_slope': .12},
    'wagon': {'length': 1.60, 'width': .82, 'sill': .12, 'belt': .44, 'roof': .76,
              'cabin': (-.22, .74), 'wheel': .155, 'hood_slope': .12},
    'van': {'length': 1.70, 'width': .86, 'sill': .14, 'belt': .52, 'roof': .98,
            'cabin': (-.48, .82), 'wheel': .16, 'hood_slope': .16},
    'bus': {'length': 2.50, 'width': .92, 'sill': .16, 'belt': .52, 'roof': 1.08,
            'cabin': (-1.17, 1.17), 'wheel': .17, 'hood_slope': .0},
}
"""Proportions des voitures : longueur, largeur, bas de caisse, ceinture de caisse (bas des
vitres), toit, étendue de l'habitacle (Z avant, Z arrière), rayon des roues et pente du capot."""
TRIANGLE_BUDGET = 1500
"""Budget de triangles d'une voiture, carrosserie et détails compris."""

PALETTE = {
    'body': ('#ffffff', .1, .35),
    'glass': ('#2c3a4a', .2, .15),
    'tire': ('#1c1c1e', .0, .8),
    'hub': ('#c8ccd0', .6, .3),
    'headlight': ('#fff4c2', .0, .3),
    'taillight': ('#d8202a', .0, .35),
    'bumper': ('#3a3d42', .1, .6),
}
"""Couleurs originales : (couleur, métal, rugosité) par rôle. La carrosserie est blanche : le jeu
la multiplie par la couleur de chaque voiture."""
EMISSIVE = {'headlight': [.9, .85, .55], 'taillight': [.5, .05, .05]}
"""Rôles lumineux et leur couleur émissive."""


def material(role):
    """Retourne le matériau PBR du rôle indiqué."""
    color, metal, rough = PALETTE[role]
    rgba = [int(color[i:i + 2], 16) / 255 for i in (1, 3, 5)] + [1.]
    return tm.visual.material.PBRMaterial(name=role, baseColorFactor=rgba, metallicFactor=metal,
                                          roughnessFactor=rough, emissiveFactor=EMISSIVE.get(role))


def hull(points):
    """Enveloppe convexe d'un nuage de points (X, Y, Z)."""
    return tm.convex.convex_hull(np.array(points, dtype=float))


def chamfered(x, y0, y1, z0, z1, chamfer):
    """Pavé de demi-largeur x, de y0 à y1 et de z0 à z1, arêtes du dessus chanfreinées."""
    points = []
    for sx in (-1, 1):
        for z in (z0, z1):
            points.append((sx * x, y0, z))
        for z in (z0 + chamfer, z1 - chamfer):
            points.append((sx * x, y1, z))
        for z in (z0, z1):
            points.append((sx * (x - chamfer), y1, z if abs(z) < 1e-9 else z - np.sign(z) * chamfer))
    return hull(points)


def car(spec):
    """Construit la carrosserie et les détails d'une voiture, maillages par rôle."""
    half_l, half_w = spec['length'] / 2, spec['width'] / 2
    sill, belt, roof = spec['sill'], spec['belt'], spec['roof']
    front, rear = spec['cabin']
    body, trim = {'body': []}, {role: [] for role in PALETTE if role != 'body'}
    # Caisse : du bas de caisse à la ceinture, capot légèrement incliné vers l'avant.
    slope = spec['hood_slope']
    body['body'].append(hull([(sx * half_w, y, z)
                              for sx in (-1, 1)
                              for y, z in ((sill, -half_l), (sill, half_l), (belt - slope, -half_l),
                                           (belt, front), (belt, half_l - .04))]))
    # Habitacle vitré : pare-brise et lunette inclinés, un peu plus étroit que la caisse.
    rake = 0. if slope == 0. else .12
    glass_w = half_w - .05
    trim['glass'].append(hull([(sx * gw, y, z)
                               for sx in (-1, 1)
                               for gw, y, z in ((glass_w, belt - .01, front - .02),
                                                (glass_w, belt - .01, rear),
                                                (glass_w - .03, roof - .03, front + rake),
                                                (glass_w - .03, roof - .03, rear - rake * .6))]))
    # Toit de la couleur de la carrosserie.
    body['body'].append(hull([(sx * (glass_w - .01), y, z)
                              for sx in (-1, 1)
                              for y in (roof - .045, roof)
                              for z in (front + rake - .01, rear - rake * .6 + .01)]))
    if slope == 0.:
        # Bus : montants entre les vitres, de la couleur de la carrosserie.
        for z in np.linspace(front + .25, rear - .25, 5):
            body['body'].append(chamfered(half_w - .035, belt, roof - .04, z - .035, z + .035, 0.))
    # Roues : pneus, enjoliveurs ; deux essieux (trois pour le bus n'est pas nécessaire).
    radius = spec['wheel']
    for z in (-half_l + radius + .14, half_l - radius - .14):
        for sx in (-1, 1):
            tire = tm.creation.cylinder(radius=radius, height=.12, sections=12)
            tire.apply_transform(tm.transformations.rotation_matrix(math.pi / 2, [0, 1, 0]))
            tire.apply_translation([sx * (half_w - .05), radius, z])
            trim['tire'].append(tire)
            hub = tm.creation.cylinder(radius=radius * .5, height=.02, sections=8)
            hub.apply_transform(tm.transformations.rotation_matrix(math.pi / 2, [0, 1, 0]))
            hub.apply_translation([sx * (half_w + .02), radius, z])
            trim['hub'].append(hub)
    # Phares à l'avant (-Z), feux à l'arrière, pare-chocs sombres.
    light_y = (sill + belt) / 2 + .03
    for sx in (-1, 1):
        trim['headlight'].append(chamfered(.07, light_y - .04, light_y + .04,
                                           -half_l - .015, -half_l + .02, 0.))
        trim['headlight'][-1].apply_translation([sx * (half_w - .14), 0, 0])
        trim['taillight'].append(chamfered(.06, light_y - .035, light_y + .035,
                                           half_l - .02, half_l + .015, 0.))
        trim['taillight'][-1].apply_translation([sx * (half_w - .12), 0, 0])
    for z0, z1 in ((-half_l - .03, -half_l + .05), (half_l - .05, half_l + .03)):
        trim['bumper'].append(chamfered(half_w - .02, sill - .02, sill + .07, z0, z1, 0.))
    return body, trim


def scene_of(name, parts):
    """Assemble une scène, un nœud par matériau, en ombrage plat."""
    scene = tm.Scene()
    triangles = 0
    for role, meshes in parts.items():
        if not meshes:
            continue
        mesh = tm.util.concatenate(meshes)
        mesh.visual = tm.visual.TextureVisuals(material=material(role))
        mesh.unmerge_vertices()
        triangles += len(mesh.faces)
        scene.add_geometry(mesh, node_name=f'{name}.{role}', geom_name=f'{name}.{role}')
    return scene, triangles


def main():
    """Contrôle et exporte les voitures."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path, help='Dossier de sortie, par exemple assets/models')
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    for name, spec in CARS.items():
        body, trim = car(spec)
        body_scene, body_triangles = scene_of(f'car_{name}_body', body)
        trim_scene, trim_triangles = scene_of(f'car_{name}_trim', trim)
        low = np.minimum(body_scene.bounds[0], trim_scene.bounds[0])
        high = np.maximum(body_scene.bounds[1], trim_scene.bounds[1])
        assert abs(low[1]) < 1e-9, f'{name} doit poser au sol'
        assert body_triangles + trim_triangles < TRIANGLE_BUDGET, f'{name} : trop de triangles'
        # Encombrement : la longueur annoncée (pare-chocs compris, à 0,03 près) et la voie.
        assert abs((high[2] - low[2]) - spec['length']) < .07, f'{name} : longueur'
        assert high[0] - low[0] < 1.0, f'{name} : trop large pour sa voie'
        body_scene.export(args.output / f'car_{name}_body.glb', include_normals=True)
        trim_scene.export(args.output / f'car_{name}_trim.glb', include_normals=True)
        print(f'car_{name} {body_triangles + trim_triangles} triangles ; '
              f'{high[2] - low[2]:.3f} × {high[0] - low[0]:.3f} × {high[1]:.3f}', flush=True)


if __name__ == '__main__':
    main()
