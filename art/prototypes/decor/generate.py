#!/usr/bin/env python3
"""@file generate.py
@brief Produit les décors posables : le sapin de Noël (P8.A1) et les positions de ses ampoules,
le lampadaire (P8.B2) et la position de sa lanterne.

Modèle original au style « jouet en briques » : pot rouge cerclé d'or, tronc, quatre étages de
feuillage à facettes, étoile dorée lumineuse, fil de guirlande en spirale et boîtier de
guirlande au pied du sapin. Les ampoules ne sont pas dans le GLB : le jeu les dessine et les
colore à chaque image. Leurs positions, calculées ici sur la même spirale que le fil, sont
écrites dans `assets/rail_catalog.json` (option `--catalog`), seule source lue par le jeu.

Le lampadaire est un réverbère jouet vert sapin à lanterne vitrée ; la nuit, le jeu allume sa
lanterne et pose une flaque de lumière au sol. La position de la lumière (`night_lights`) est
écrite dans le catalogue.

Repère : 1 unité = 64 mm, Y vers le haut, sol du plateau à Y = 0, origine au centre du pot ou du
pied ; le boîtier de guirlande du sapin est du côté +X.
"""
import argparse
import json
import math
from pathlib import Path

import numpy as np
import trimesh as tm

PIECE_ID = 'decor.xmas_tree'
"""Identifiant catalogue du sapin."""
POT_BOTTOM_RADIUS = .40
"""Rayon du pot au sol."""
POT_TOP_RADIUS = .47
"""Rayon du pot à son bord."""
POT_HEIGHT = .36
"""Hauteur du pot."""
TRUNK_RADIUS = .11
"""Rayon du tronc."""
TIERS = ((.52, .96, .78), (.98, .80, .72), (1.40, .62, .66), (1.78, .44, .62))
"""Étages de feuillage : (base, rayon de base, hauteur), du bas vers le haut."""
STAR_CENTER = 2.48
"""Hauteur du centre de l'étoile."""
STAR_RADIUS = .22
"""Rayon des pointes de l'étoile."""
GARLAND_BOTTOM = .62
"""Hauteur du bas de la spirale de la guirlande."""
GARLAND_TOP = 2.18
"""Hauteur du haut de la spirale."""
GARLAND_TURNS = 3.25
"""Nombre de tours de la spirale."""
GARLAND_LIFT = .035
"""Décollement de la guirlande hors du feuillage."""
BULB_COUNT = 40
"""Nombre d'ampoules réparties régulièrement sur la spirale."""
WIRE_RADIUS = .012
"""Rayon du fil de guirlande."""
SWITCH_CENTER = (1.2, 0.)
"""Centre au sol du boîtier de guirlande (X, Z), cible du clic qui change d'effet."""
SWITCH_SIZE = (.20, .13, .16)
"""Dimensions du boîtier : largeur X, hauteur Y, profondeur Z."""
FOOTPRINT_RADIUS = 1.45
"""Rayon de l'octogone d'empreinte au sol : couvre le feuillage en surplomb et le boîtier."""
TRIANGLE_BUDGET = 3000
"""Budget de triangles du modèle."""

LAMP_ID = 'decor.street_lamp'
"""Identifiant catalogue du lampadaire."""
LAMP_POLE_TOP = 2.4
"""Hauteur du haut du mât, sous la lanterne."""
LAMP_GLASS = (2.44, 2.78)
"""Bas et haut de la vitre de la lanterne."""
LAMP_FOOTPRINT = .5
"""Rayon de l'octogone d'empreinte du lampadaire."""
LAMP_PALETTE = {
    'iron': ('#2f4a3a', .35, .45),
    'brass': ('#e0b341', .7, .35),
    'glass': ('#fff0c4', .0, .2),
}
"""Couleurs originales du lampadaire : (couleur, métal, rugosité) par rôle."""
LAMP_EMISSIVE = {'glass': [1., .86, .55]}
"""Rôles lumineux du lampadaire et leur couleur émissive."""

PALETTE = {
    'pot': ('#c4281c', .0, .5),
    'gold': ('#e0b341', .7, .35),
    'trunk': ('#7a4a2a', .0, .7),
    'leaf': ('#2f7d3a', .0, .6),
    'leaf_dark': ('#23632d', .0, .6),
    'star': ('#ffd75e', .2, .3),
    'wire': ('#1d3b22', .0, .5),
    'switch': ('#2b2f33', .05, .45),
    'button': ('#e8e3d8', .0, .4),
}
"""Couleurs originales du sapin : (couleur, métal, rugosité) par rôle."""
EMISSIVE = {'star': [1., .78, .25]}
"""Rôles lumineux et leur couleur émissive."""


def material(role):
    """Retourne le matériau PBR du rôle indiqué."""
    color, metal, rough = PALETTE[role]
    rgba = [int(color[i:i + 2], 16) / 255 for i in (1, 3, 5)] + [1.]
    return tm.visual.material.PBRMaterial(name=role, baseColorFactor=rgba, metallicFactor=metal,
                                          roughnessFactor=rough, emissiveFactor=EMISSIVE.get(role))


def frustum(bottom, top, radius_bottom, radius_top, sections, phase=0.):
    """Tronc de cône fermé à facettes, axe Y, de la hauteur bottom à top."""
    points = []
    for y, r in ((bottom, radius_bottom), (top, radius_top)):
        for k in range(sections):
            a = phase + 2 * math.pi * k / sections
            points.append((r * math.cos(a), y, r * math.sin(a)))
    if radius_top <= 0:
        points = points[:sections] + [(0., top, 0.)]
    return tm.convex.convex_hull(points)


def foliage_radius(y):
    """Rayon extérieur du feuillage à la hauteur y : le plus grand des étages qui la couvrent."""
    radius = 0.
    for base, r, h in TIERS:
        if base <= y <= base + h:
            radius = max(radius, r * (1 - (y - base) / h))
    return radius


def spiral(t):
    """Point de la spirale de guirlande pour t dans [0, 1], posé sur le feuillage."""
    y = GARLAND_BOTTOM + t * (GARLAND_TOP - GARLAND_BOTTOM)
    a = 2 * math.pi * GARLAND_TURNS * t
    r = foliage_radius(y) + GARLAND_LIFT
    return np.array([r * math.cos(a), y, r * math.sin(a)])


def bulbs():
    """Positions des ampoules, régulières le long de la spirale, du bas vers le haut."""
    return [spiral((k + .5) / BULB_COUNT) for k in range(BULB_COUNT)]


def tube(path, radius, sections=5):
    """Tube fermé d'un seul tenant le long d'une polyligne 3D : un anneau de sections sommets
    par point, orienté par la tangente et un repère transporté sans torsion, bouché aux bouts."""
    path = [np.asarray(p, dtype=float) for p in path]
    rings = []
    normal = None
    for index, point in enumerate(path):
        tangent = path[min(index + 1, len(path) - 1)] - path[max(index - 1, 0)]
        tangent /= np.linalg.norm(tangent)
        if normal is None:
            seed = np.array([0., 1., 0.]) if abs(tangent[1]) < .9 else np.array([1., 0., 0.])
            normal = np.cross(tangent, seed)
        # Transport parallèle : la normale précédente est projetée sur le plan de la tangente.
        normal = normal - np.dot(normal, tangent) * tangent
        normal /= np.linalg.norm(normal)
        binormal = np.cross(tangent, normal)
        rings.append([point + radius * (math.cos(a) * normal + math.sin(a) * binormal)
                      for a in (2 * math.pi * k / sections for k in range(sections))])
    vertices = [v for ring in rings for v in ring] + [path[0], path[-1]]
    faces = []
    for r in range(len(rings) - 1):
        for k in range(sections):
            a, b = r * sections + k, r * sections + (k + 1) % sections
            faces += [(a, b, b + sections), (a, b + sections, a + sections)]
    first, last = len(vertices) - 2, len(vertices) - 1
    tail = (len(rings) - 1) * sections
    for k in range(sections):
        faces.append((first, (k + 1) % sections, k))
        faces.append((last, tail + k, tail + (k + 1) % sections))
    mesh = tm.Trimesh(vertices=vertices, faces=faces, process=True)
    mesh.fix_normals()
    return [mesh]


def star():
    """Étoile à cinq branches extrudée, dressée en haut du sapin et tournée de 45 degrés."""
    outline = []
    for k in range(10):
        r = STAR_RADIUS if k % 2 == 0 else STAR_RADIUS * .45
        a = math.pi / 2 + k * math.pi / 5
        outline.append((r * math.cos(a), r * math.sin(a)))
    depth = .07
    # Contour étoilé dans le plan XY, extrudé selon Z : deux éventails depuis le centre (le
    # contour est étoilé par rapport au centre) et dix flancs.
    vertices = [(0., 0., depth / 2), (0., 0., -depth / 2)]
    vertices += [(x, y, depth / 2) for x, y in outline]
    vertices += [(x, y, -depth / 2) for x, y in outline]
    faces = []
    for k in range(10):
        a, b = 2 + k, 2 + (k + 1) % 10
        faces.append((0, a, b))
        faces.append((1, b + 10, a + 10))
        faces.append((a, a + 10, b + 10))
        faces.append((a, b + 10, b))
    mesh = tm.Trimesh(vertices=vertices, faces=faces, process=True)
    mesh.fix_normals()
    # Tournée de 45 degrés autour de Y : lisible depuis la caméra en diagonale.
    mesh.apply_transform(tm.transformations.rotation_matrix(math.pi / 4, [0, 1, 0]))
    mesh.apply_translation([0., STAR_CENTER, 0.])
    return mesh


def tree():
    """Construit la scène du sapin, un nœud par matériau."""
    parts = {role: [] for role in PALETTE}
    parts['pot'].append(frustum(0., POT_HEIGHT, POT_BOTTOM_RADIUS, POT_TOP_RADIUS, 8, math.pi / 8))
    parts['gold'].append(frustum(POT_HEIGHT - .06, POT_HEIGHT + .02, POT_TOP_RADIUS + .015,
                                 POT_TOP_RADIUS + .015, 8, math.pi / 8))
    parts['trunk'].append(frustum(POT_HEIGHT, TIERS[0][0] + .1, TRUNK_RADIUS, TRUNK_RADIUS, 8))
    for index, (base, radius, height) in enumerate(TIERS):
        role = 'leaf' if index % 2 == 0 else 'leaf_dark'
        parts[role].append(frustum(base, base + height, radius, 0., 12, index * math.pi / 12))
    parts['star'].append(star())
    # Fil : la spirale, puis une descente le long du tronc jusqu'au boîtier.
    samples = [spiral(t) for t in np.linspace(0., 1., 160)]
    start = samples[0]
    # Le câble part du boîtier, posé au sol hors du feuillage pour rester visible et cliquable,
    # longe le sol jusqu'au pot, remonte contre lui et rejoint le bas de la spirale.
    box_x = SWITCH_CENTER[0] - SWITCH_SIZE[0] / 2
    lead = [np.array([box_x + .02, .05, 0.]), np.array([POT_TOP_RADIUS + .05, .05, 0.]),
            np.array([POT_TOP_RADIUS + .05, POT_HEIGHT + .04, 0.]),
            np.array([start[0] * .7, start[1] - .05, start[2] * .7]), start]
    parts['wire'].extend(tube(lead + samples[1:], WIRE_RADIUS))
    sx, sz = SWITCH_CENTER
    w, h, d = SWITCH_SIZE
    parts['switch'].append(tm.creation.box(extents=[w, h, d],
                                           transform=tm.transformations.translation_matrix(
                                               [sx, h / 2, sz])))
    button = tm.creation.cylinder(radius=.045, height=.03, sections=12)
    button.apply_transform(tm.transformations.rotation_matrix(math.pi / 2, [1, 0, 0]))
    button.apply_translation([sx, h + .015, sz])
    parts['button'].append(button)
    scene = tm.Scene()
    triangles = 0
    for role, meshes in parts.items():
        if not meshes:
            continue
        mesh = tm.util.concatenate(meshes)
        mesh.visual = tm.visual.TextureVisuals(material=material(role))
        # Style brique : chaque face garde ses sommets et sa normale (ombrage plat).
        mesh.unmerge_vertices()
        triangles += len(mesh.faces)
        scene.add_geometry(mesh, node_name=f'tree.{role}', geom_name=f'tree.{role}')
    return scene, triangles


def footprint(radius=FOOTPRINT_RADIUS):
    """Octogone d'empreinte au sol, sommets (X, Z) dans le sens trigonométrique."""
    return [[round(radius * math.cos(math.pi / 8 + k * math.pi / 4), 6),
             round(radius * math.sin(math.pi / 8 + k * math.pi / 4), 6)]
            for k in range(8)]


def lamp_material(role):
    """Retourne le matériau PBR d'un rôle du lampadaire."""
    color, metal, rough = LAMP_PALETTE[role]
    rgba = [int(color[i:i + 2], 16) / 255 for i in (1, 3, 5)] + [1.]
    return tm.visual.material.PBRMaterial(name=role, baseColorFactor=rgba, metallicFactor=metal,
                                          roughnessFactor=rough,
                                          emissiveFactor=LAMP_EMISSIVE.get(role))


def lamp_light():
    """Centre de la lumière du lampadaire, au milieu de la vitre de la lanterne."""
    return [0., round((LAMP_GLASS[0] + LAMP_GLASS[1]) / 2, 6), 0.]


def street_lamp():
    """Construit la scène du lampadaire : pied octogonal, mât et bagues dorées, lanterne vitrée
    à toit pyramidal et fleuron."""
    parts = {role: [] for role in LAMP_PALETTE}
    parts['iron'].append(frustum(0., .2, .24, .16, 8, math.pi / 8))
    parts['iron'].append(frustum(.2, LAMP_POLE_TOP, .065, .055, 10))
    for y in (.24, 1.2, LAMP_POLE_TOP - .06):
        parts['brass'].append(frustum(y, y + .05, .09, .09, 10))
    low, high = LAMP_GLASS
    parts['iron'].append(tm.creation.box(extents=[.36, .05, .36],
                                         transform=tm.transformations.translation_matrix(
                                             [0., low - .02, 0.])))
    parts['glass'].append(tm.creation.box(extents=[.26, high - low, .26],
                                          transform=tm.transformations.translation_matrix(
                                              [0., (low + high) / 2, 0.])))
    # Montants d'angle de la lanterne.
    for sx in (-1, 1):
        for sz in (-1, 1):
            parts['iron'].append(tm.creation.box(
                extents=[.035, high - low, .035],
                transform=tm.transformations.translation_matrix(
                    [sx * .135, (low + high) / 2, sz * .135])))
    parts['iron'].append(frustum(high, high + .2, .27, 0., 4, math.pi / 4))
    finial = tm.creation.icosphere(subdivisions=1, radius=.05)
    finial.apply_translation([0., high + .22, 0.])
    parts['brass'].append(finial)
    scene = tm.Scene()
    triangles = 0
    for role, meshes in parts.items():
        mesh = tm.util.concatenate(meshes)
        mesh.visual = tm.visual.TextureVisuals(material=lamp_material(role))
        mesh.unmerge_vertices()
        triangles += len(mesh.faces)
        scene.add_geometry(mesh, node_name=f'lamp.{role}', geom_name=f'lamp.{role}')
    return scene, triangles


def update_catalog(path):
    """Écrit dans le catalogue l'empreinte, les ampoules et le boîtier du sapin."""
    data = json.loads(path.read_text(encoding='utf-8'))
    piece = next(p for p in data['pieces'] if p['id'] == PIECE_ID)
    piece['footprint'] = footprint()
    piece['lights'] = {
        'bulbs': [[round(float(v), 6) for v in point] for point in bulbs()],
        'switch': [SWITCH_CENTER[0], SWITCH_CENTER[1]],
    }
    piece['geometry'] = {'height': round(STAR_CENTER + STAR_RADIUS, 6)}
    lamp = {'id': LAMP_ID, 'family': 'decor', 'name_key': LAMP_ID, 'pivot': [0, 0],
            'model': 'assets/models/decor_street_lamp.glb',
            'thumbnail': 'assets/thumbnails/decor_street_lamp.png',
            'geometry': {'height': round(LAMP_GLASS[1] + .27, 6)}, 'ports': [], 'routes': [],
            'mobile_nodes': [], 'footprint': footprint(LAMP_FOOTPRINT),
            'night_lights': [lamp_light()]}
    data['pieces'] = [p for p in data['pieces'] if p['id'] != LAMP_ID] + [lamp]
    path.write_text(json.dumps(data, indent=4, ensure_ascii=False) + '\n', encoding='utf-8',
                    newline='\n')


def main():
    """Contrôle et exporte le sapin, puis met à jour le catalogue si demandé."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path, help='Dossier de sortie, par exemple assets/models')
    parser.add_argument('--catalog', type=Path,
                        help='Catalogue à mettre à jour (empreinte, ampoules, boîtier)')
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    scene, triangles = tree()
    low, high = scene.bounds
    assert abs(low[1]) < 1e-9, 'le sapin doit poser au sol'
    assert triangles < TRIANGLE_BUDGET, f'{triangles} triangles'
    reach = max(math.hypot(x, z) for x, _, z in scene.to_geometry().vertices)
    assert reach <= FOOTPRINT_RADIUS * math.cos(math.pi / 8), 'modèle hors de son empreinte'
    for point in bulbs():
        assert point[1] < STAR_CENTER - STAR_RADIUS and math.hypot(point[0], point[2]) < reach
    scene.export(args.output / 'decor_xmas_tree.glb', include_normals=True)
    print(f'decor_xmas_tree {triangles} triangles ; hauteur {high[1]:.3f} ; '
          f'portée {reach:.3f} ; {BULB_COUNT} ampoules', flush=True)
    lamp, lamp_triangles = street_lamp()
    low, high = lamp.bounds
    assert abs(low[1]) < 1e-9, 'le lampadaire doit poser au sol'
    assert lamp_triangles < TRIANGLE_BUDGET, f'{lamp_triangles} triangles'
    lamp_reach = max(math.hypot(x, z) for x, _, z in lamp.to_geometry().vertices)
    assert lamp_reach <= LAMP_FOOTPRINT * math.cos(math.pi / 8), 'lampadaire hors empreinte'
    lamp.export(args.output / 'decor_street_lamp.glb', include_normals=True)
    print(f'decor_street_lamp {lamp_triangles} triangles ; hauteur {high[1]:.3f} ; '
          f'portée {lamp_reach:.3f}', flush=True)
    if args.catalog:
        update_catalog(args.catalog)


if __name__ == '__main__':
    main()
