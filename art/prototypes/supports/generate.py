#!/usr/bin/env python3
"""@file generate.py
@brief Produit les éléments empilables des supports automatiques (P6.E), style bois et laiton ou briques grises (`--style tb`).

Chaque élément est un GLB dont l'origine est au milieu de l'axe de la voie, au bas de
l'élément ; X est perpendiculaire à la voie, la voie suit Z, Y monte. Les deux colonnes
(X = ±0,625) sont dans le même GLB. La règle de composition `compose` donne, pour une
hauteur H en plaques, la liste des éléments empilés et l'altitude de leur base.
"""
import argparse
import math
from pathlib import Path

import numpy as np
import trimesh as tm

PLATE = .05
"""Hauteur d'une plaque en unités de jeu (3,2 mm)."""
STOREY_PLATES = 40
"""Étage standard en plaques (12,8 cm)."""
MAX_PLATES = 320
"""Hauteur maximale vérifiée : huit étages."""
POST_X = .625
"""Demi-entraxe des colonnes : entraxe de 10 studs, soit 1,25 unité."""
POST_ACROSS = .18
"""Largeur sur plats de l'octogone des colonnes."""
FOOT_ACROSS = .30
"""Largeur sur plats de l'octogone du pied."""
RING_ACROSS = .22
"""Largeur sur plats des bagues de laiton."""
BEAM_HALF_X = .76
"""Demi-longueur de la traverse porteuse et des cales basses, perpendiculairement à la voie."""
BEAM_HALF_Z = .11
"""Demi-épaisseur de la traverse porteuse le long de la voie."""
BOLT_PROTRUSION = .01
"""Saillie des têtes de boulons hors des faces de la traverse."""
TRIANGLE_BUDGET = 600
"""Budget indicatif de triangles par élément."""

# Hauteurs nominales des éléments, en plaques.
ELEMENT_PLATES = {
    'support_foot': 2, 'support_column_storey': STOREY_PLATES, 'support_column': 4,
    'support_shim': 1, 'support_cap': 2, 'support_block': 1,
}
"""Hauteur de chaque élément en plaques, clé = nom du GLB sans extension."""
MIN_POST_PLATES = ELEMENT_PLATES['support_foot'] + ELEMENT_PLATES['support_cap']
"""Hauteur minimale d'un support à colonnes (pied et traverse porteuse jointifs)."""

# Palette commune avec le pont P6.F : (couleur, métal, rugosité).
PALETTE = {
    'wood': ('#c9a27e', .0, .7), 'wood_dark': ('#a8784f', .0, .7),
    'brass': ('#d9a957', .8, .35), 'brass_dark': ('#a87a3e', .8, .45),
    'plastic_dark': ('#595d60', .0, .45), 'plastic_light': ('#a0a5a9', .0, .45),
}
"""Matières PBR partagées avec le pont, nommées comme dans les GLB (bois et laiton, puis plastique du style tb)."""

STYLES = ('wood', 'tb')
"""Styles disponibles : `wood` (bois et laiton, fichiers `support_*`) et `tb` (briques grises, `support_tb_*`)."""
TB_COURSE_PLATES = 4
"""Hauteur d'une assise du style tb en plaques : un élément de colonne, dix par étage, une par cale d'une plaque."""
TB_POST_ACROSS = .18
"""Largeur sur plats du haut de chaque assise octogonale du style tb (comme le poteau bois)."""
TB_POST_BOTTOM = .168
"""Largeur sur plats du bas de chaque assise : le ressaut de 0,006 dessine le joint d'assise."""
TB_FOOT_HALF = .15
"""Demi-côté de la plaque carrée du pied tb : même empreinte englobante que le pied bois."""
TB_COLLAR_ACROSS = .21
"""Largeur sur plats des connecteurs gris clair entre colonnes et traverse tb."""


def compose(height):
    """Retourne la pile d'éléments d'un support de `height` plaques.

    Règle déterministe, à reprendre à l'identique en C++ :
    - H <= 0 : aucun élément ;
    - 1 <= H <= 3 : H cales basses `support_block` aux bases 0, 1, ..., H-1 ;
    - H >= 4 : pied (2 plaques) à la base 0, puis R = H - 4 plaques de colonne :
      R // 40 éléments d'étage, puis (R % 40) // 4 éléments de colonne, puis
      R % 4 cales d'une plaque, empilés dans cet ordre, puis la traverse porteuse
      (2 plaques) à la base H - 2, dont le dessus est à H plaques.
    Retourne une liste de (nom, base en plaques) du bas vers le haut.
    """
    if height <= 0:
        return []
    if height < MIN_POST_PLATES:
        return [('support_block', k) for k in range(height)]
    rest = height - MIN_POST_PLATES
    counts = [('support_column_storey', rest // STOREY_PLATES),
              ('support_column', rest % STOREY_PLATES // ELEMENT_PLATES['support_column']),
              ('support_shim', rest % ELEMENT_PLATES['support_column'])]
    stack = [('support_foot', 0)]
    base = ELEMENT_PLATES['support_foot']
    for name, count in counts:
        for _ in range(count):
            stack.append((name, base))
            base += ELEMENT_PLATES[name]
    stack.append(('support_cap', base))
    return stack


def verify_composition(maximum=MAX_PLATES):
    """Vérifie pour chaque hauteur que la pile est jointive et finit exactement à H."""
    for height in range(1, maximum + 1):
        stack = compose(height)
        base = 0
        for name, start in stack:
            assert start == base, f'H={height} : {name} non jointif'
            base += ELEMENT_PLATES[name]
        assert base == height, f'H={height} : somme {base}'
        assert stack[-1][0] in ('support_cap', 'support_block')
        assert abs((stack[-1][1] + ELEMENT_PLATES[stack[-1][0]]) * PLATE - height * PLATE) < 1e-12
    worst = max(len(compose(h)) for h in range(1, maximum + 1))
    return worst


def octagon(across, center=(0., 0.)):
    """Retourne les huit sommets (x, z) d'un octogone à plats sur les axes."""
    radius = across / 2 / math.cos(math.pi / 8)
    return [(center[0] + radius * math.cos(math.pi / 8 + k * math.pi / 4),
             center[1] + radius * math.sin(math.pi / 8 + k * math.pi / 4)) for k in range(8)]


def post(across, y0, y1, center, chamfer_bottom=0., chamfer_top=0.):
    """Construit un prisme octogonal vertical, éventuellement chanfreiné en bas et en haut."""
    rings = [(y0, chamfer_bottom), (y0 + chamfer_bottom, 0.), (y1 - chamfer_top, 0.), (y1, chamfer_top)]
    points = [(x, y, z) for y, inset in rings for x, z in octagon(across - 2 * inset, center)]
    return tm.convex.convex_hull(points)


def block(center, half, bevel):
    """Construit un parallélépipède aux arêtes chanfreinées de `bevel`."""
    a, b, c = half
    points = []
    for sx in (-1, 1):
        for sy in (-1, 1):
            for sz in (-1, 1):
                points += [(sx * a, sy * (b - bevel), sz * (c - bevel)),
                           (sx * (a - bevel), sy * b, sz * (c - bevel)),
                           (sx * (a - bevel), sy * (b - bevel), sz * c)]
    mesh = tm.convex.convex_hull(points)
    mesh.apply_translation(center)
    return mesh


def bolt(x, y, face_z, across=.046):
    """Construit une tête de boulon hexagonale sur une face Z de la traverse.

    La tête pénètre de 0,003 dans le bois et dépasse de BOLT_PROTRUSION ; son bord est
    chanfreiné. `face_z` est la coordonnée signée de la face porteuse.
    """
    sign = 1. if face_z > 0 else -1.
    radius = across / 2 / math.cos(math.pi / 6)
    points = []
    for depth, scale in ((-.003, 1.), (BOLT_PROTRUSION - .003, 1.), (BOLT_PROTRUSION, .7)):
        for k in range(6):
            angle = k * math.pi / 3
            points.append((x + scale * radius * math.cos(angle), y + scale * radius * math.sin(angle),
                           face_z + sign * depth))
    return tm.convex.convex_hull(points)


def element(name):
    """Construit les maillages d'un élément, regroupés par matière."""
    h = ELEMENT_PLATES[name] * PLATE
    parts = {}
    def add(role, mesh):
        parts.setdefault(role, []).append(mesh)
    for x in (-POST_X, POST_X):
        if name == 'support_foot':
            add('wood_dark', post(FOOT_ACROSS, 0., .06, (x, 0.), chamfer_top=.02))
            add('brass', post(RING_ACROSS, .055, h, (x, 0.), chamfer_top=.006))
        elif name in ('support_column', 'support_shim', 'support_column_storey'):
            add('wood', post(POST_ACROSS, 0., h, (x, 0.)))
            if name == 'support_column_storey':
                # Bague au niveau de chaque étage : base de l'élément à 2 + 40k plaques.
                ring = (STOREY_PLATES - ELEMENT_PLATES['support_foot']) * PLATE
                add('brass', post(RING_ACROSS - .01, ring - .015, ring + .015, (x, 0.)))
        elif name == 'support_cap':
            add('brass', post(RING_ACROSS, 0., .035, (x, 0.), chamfer_bottom=.006))
        elif name != 'support_block':
            raise ValueError(name)
    if name == 'support_cap':
        add('wood', block((0., .065, 0.), (BEAM_HALF_X, .035, BEAM_HALF_Z), .012))
        for x in (-POST_X, POST_X):
            for z in (-BEAM_HALF_Z, BEAM_HALF_Z):
                add('brass_dark', bolt(x, .065, z))
    elif name == 'support_block':
        add('wood', block((0., h / 2, 0.), (BEAM_HALF_X, h / 2, BEAM_HALF_Z), .008))
        for x in (-POST_X, POST_X):
            for z in (-BEAM_HALF_Z, BEAM_HALF_Z):
                add('brass_dark', bolt(x, h / 2, z, across=.032))
    return parts


def course(y0, y1, center):
    """Construit une assise octogonale tb : tronc évasé vers le haut, 28 triangles.

    Le bas, plus étroit (TB_POST_BOTTOM), laisse voir le dessus de l'assise inférieure :
    un ressaut éclairé marque chaque joint, quelle que soit la composition.
    """
    points = [(x, y0, z) for x, z in octagon(TB_POST_BOTTOM, center)]
    points += [(x, y1, z) for x, z in octagon(TB_POST_ACROSS, center)]
    return tm.convex.convex_hull(points)


def element_tb(name):
    """Construit les maillages d'un élément du style tb (briques grises), regroupés par matière.

    Mêmes hauteurs, origine et empreinte que `element` ; colonnes en assises octogonales
    de TB_COURSE_PLATES plaques, pied en plaque carrée, traverse type bras porteur posée
    sur deux connecteurs gris clair. Aucun tenon.
    """
    h = ELEMENT_PLATES[name] * PLATE
    parts = {}
    def add(role, mesh):
        parts.setdefault(role, []).append(mesh)
    for x in (-POST_X, POST_X):
        if name == 'support_foot':
            add('plastic_dark', block((x, PLATE / 2, 0.), (TB_FOOT_HALF, PLATE / 2, TB_FOOT_HALF), .006))
            add('plastic_dark', course(PLATE, h, (x, 0.)))
        elif name in ('support_column', 'support_shim', 'support_column_storey'):
            step = min(h, TB_COURSE_PLATES * PLATE)
            for k in range(round(h / step)):
                add('plastic_dark', course(k * step, (k + 1) * step, (x, 0.)))
        elif name == 'support_cap':
            add('plastic_light', post(TB_COLLAR_ACROSS, 0., PLATE, (x, 0.), chamfer_bottom=.006))
        elif name != 'support_block':
            raise ValueError(name)
    if name == 'support_cap':
        # Bras porteur gris foncé, dessus à 2 plaques ; ses chanfreins s'arrêtent avant les
        # bouchons, dont les faces supérieures ne sont donc jamais coplanaires avec la sienne.
        add('plastic_dark', block((0., .075, 0.), (BEAM_HALF_X - .035, .025, BEAM_HALF_Z), .006))
        for sign in (-1, 1):
            add('plastic_light', block((sign * (BEAM_HALF_X - .02), .075, 0.), (.02, .025, BEAM_HALF_Z + .004), .004))
    elif name == 'support_block':
        add('plastic_dark', block((0., h / 2, 0.), (BEAM_HALF_X, h / 2, BEAM_HALF_Z), .006))
    return parts


def output_name(name, style):
    """Retourne le nom du GLB d'un élément : `support_tb_*` pour le style tb, inchangé sinon."""
    return name.replace('support_', 'support_tb_', 1) if style == 'tb' else name


def color_rgba(color):
    """Convertit une couleur hexadécimale en RGBA normalisé."""
    return [int(color[i:i + 2], 16) / 255 for i in (1, 3, 5)] + [1.]


def scene_of(parts):
    """Assemble une scène GLB à un nœud par matière ; les maillages restent étanches."""
    scene = tm.Scene()
    for role in sorted(parts):
        mesh = tm.util.concatenate(parts[role])
        color, metal, rough = PALETTE[role]
        mesh.visual = tm.visual.TextureVisuals(material=tm.visual.material.PBRMaterial(
            name=role, baseColorFactor=color_rgba(color), metallicFactor=metal, roughnessFactor=rough))
        scene.add_geometry(mesh, node_name=role, geom_name=role)
    return scene


def footprint():
    """Retourne l'empreinte au sol commune (demi-largeur en X, demi-profondeur en Z)."""
    return POST_X + FOOT_ACROSS / 2, max(FOOT_ACROSS / 2, BEAM_HALF_Z + BOLT_PROTRUSION)


def verify_element(name, scene):
    """Contrôle étanchéité, hauteur nominale, empreinte et budget de triangles."""
    h = ELEMENT_PLATES[name] * PLATE
    half_x, half_z = footprint()
    for mesh in scene.geometry.values():
        assert mesh.is_watertight and mesh.is_winding_consistent and mesh.volume > 0, name
    low, high = scene.bounds
    assert abs(low[1]) < 1e-12 and abs(high[1] - h) < 1e-12, f'{name} : hauteur {low[1]}..{high[1]}'
    assert np.all(np.abs(low[[0, 2]]) <= [half_x + 1e-12, half_z + 1e-12])
    assert np.all(np.abs(high[[0, 2]]) <= [half_x + 1e-12, half_z + 1e-12])
    triangles = sum(len(m.faces) for m in scene.geometry.values())
    assert triangles < TRIANGLE_BUDGET, f'{name} : {triangles} triangles'
    return triangles


def main():
    """Vérifie la règle de composition puis exporte les éléments en GLB."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path, help='Dossier de sortie, par exemple assets/models')
    parser.add_argument('--style', choices=STYLES, default='wood',
                        help='wood : bois et laiton (support_*) ; tb : briques grises (support_tb_*)')
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    worst = verify_composition()
    print(f'composition 1..{MAX_PLATES} plaques : OK, au plus {worst} éléments', flush=True)
    for name in ELEMENT_PLATES:
        scene = scene_of(element_tb(name) if args.style == 'tb' else element(name))
        triangles = verify_element(name, scene)
        if args.style == 'tb':
            # Remplacement direct : jamais plus encombrant que l'élément bois homologue.
            low, high = scene.bounds
            ref_low, ref_high = scene_of(element(name)).bounds
            assert np.all(low >= ref_low - 1e-12) and np.all(high <= ref_high + 1e-12), \
                f'{name} : {low}..{high} hors de {ref_low}..{ref_high}'
        # Ombrage plat à arêtes vives : sommets propres à chaque face, comme `facet` de p203.
        for mesh in scene.geometry.values():
            mesh.unmerge_vertices()
        path = args.output / f'{output_name(name, args.style)}.glb'
        scene.export(path, include_normals=True)
        reloaded = tm.load(path, force='scene')
        assert np.allclose(reloaded.bounds, scene.bounds, atol=1e-6), f'{name} : relecture'
        print(output_name(name, args.style), triangles, 'triangles', flush=True)


if __name__ == '__main__':
    main()
