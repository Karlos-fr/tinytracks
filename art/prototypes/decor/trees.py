#!/usr/bin/env python3
"""@file trees.py
@brief Produit les arbres posables (N4.1) : six essences et un buisson, trois variantes de forme
chacune, exportées en parties séparées pour que la saison change leur aspect sans nouveau modèle.

Modèles originaux au style « jouet » : troncs à facettes, houppiers en boules ou en cônes à
facettes. Chaque variante d'une essence est exportée en parties :

- `tree_<essence>_<variante>_wood.glb` : tronc, branches et rameaux (visibles l'hiver) ;
- `tree_<essence>_<variante>_leaves.glb` : feuillage, matières claires `leaf` et `leaf_shade`
  que le jeu teinte selon la saison et la graine de chaque arbre ;
- `tree_<essence>_<variante>_blossom.glb` et `..._fruit.glb` : fleurs et fruits (fruitier et
  buisson seulement) ;
- `tree_<essence>_<variante>_snow.glb` : neige posée sur les branches ou les étages du feuillage.

S'y ajoutent `tree_leaf_carpet.glb`, tapis de feuilles commun posé au pied des feuillus en
automne (clair, teinté par le jeu), un aperçu `decor_tree_<essence>.glb` par essence (variante a
aux couleurs de l'été, utilisé pour la vignette et le fantôme de pose) et `decor_tree_random.glb`,
petit bosquet de trois essences qui illustre la tuile « au hasard ».

Repère : 1 unité = 64 mm, Y vers le haut, sol du plateau à Y = 0, origine au pied du tronc. Les
formes sont tirées par des générateurs pseudo-aléatoires initialisés par des graines fixes
(`SHAPE_SEED`, essence et variante) : deux exécutions produisent les mêmes fichiers.
"""
import argparse
import json
import math
from pathlib import Path

import numpy as np
import trimesh as tm

from generate import footprint, frustum

SHAPE_SEED = 20261204
"""Graine de base des tirages de forme : chaque variante en dérive la sienne."""
SPECIES = ('oak', 'birch', 'poplar', 'fruit', 'fir', 'umbrella_pine', 'bush')
"""Essences, dans l'ordre du jeu (world::TreeSpecies) : chêne, bouleau, peuplier, fruitier,
sapin, pin parasol, buisson."""
VARIANTS = 'abc'
"""Lettres des trois variantes de forme de chaque essence."""
PARTS = ('wood', 'leaves', 'blossom', 'fruit', 'snow')
"""Parties exportées, dans l'ordre du jeu (world::TreePart) ; une partie vide n'est pas écrite."""
VARIANT_BUDGET = 2000
"""Budget de triangles d'une variante, toutes parties comprises : fleurs et fruits ne sont
pas dessinés en même temps, et la plupart des variantes restent sous 1 100 triangles."""
FOOTPRINTS = {'oak': .95, 'birch': .6, 'poplar': .55, 'fruit': .85, 'fir': .85,
              'umbrella_pine': .9, 'bush': .6, 'random': .85}
"""Rayon de l'octogone d'empreinte au sol de chaque essence (N4.2) : zone du tronc et du cœur du
houppier ; les houppiers voisins peuvent se chevaucher au-dessus du sol, mais aucun tronc ne se
pose sur une voie, une route ou un autre décor."""
HEIGHT_LIMIT = 6.
"""Hauteur maximale d'un arbre, sous la borne des décors du catalogue (8 unités)."""

PALETTE = {
    'bark_oak': ('#7a5234', .75),
    'bark_birch': ('#eee8dc', .6),
    'bark_mark': ('#3b3633', .7),
    'bark_poplar': ('#8b7356', .75),
    'bark_fruit': ('#6f4b33', .75),
    'bark_fir': ('#5c3b26', .8),
    'bark_pine': ('#a0603c', .75),
    'bark_bush': ('#6a4a30', .8),
    'leaf': ('#f0f0ec', .7),
    'leaf_shade': ('#d2d6cf', .7),
    'blossom_white': ('#fff7f2', .5),
    'blossom_pink': ('#f4a9c0', .5),
    'fruit_red': ('#cf2f2a', .35),
    'fruit_gold': ('#e9b234', .35),
    'berry': ('#a3203c', .35),
    'snow': ('#f5f8fc', .6),
}
"""Couleurs originales des arbres : (couleur, rugosité) par rôle, sans métal. Le feuillage et le
tapis sont clairs : le jeu les teinte par instance (saison et nuance propre à chaque arbre)."""
SUMMER = {'leaf': '#4f9a45', 'leaf_shade': '#3c7e39'}
"""Couleurs d'été du feuillage des aperçus (vignette et fantôme), qui ne sont pas teintés."""
BARK = {'oak': 'bark_oak', 'birch': 'bark_birch', 'poplar': 'bark_poplar',
        'fruit': 'bark_fruit', 'fir': 'bark_fir', 'umbrella_pine': 'bark_pine',
        'bush': 'bark_bush'}
"""Matière de l'écorce de chaque essence."""


def material(role, colors=None):
    """Retourne le matériau PBR du rôle, éventuellement recoloré (aperçus d'été)."""
    color, rough = PALETTE[role]
    if colors and role in colors:
        color = colors[role]
    rgba = [int(color[i:i + 2], 16) / 255 for i in (1, 3, 5)] + [1.]
    return tm.visual.material.PBRMaterial(name=role, baseColorFactor=rgba, metallicFactor=0.,
                                          roughnessFactor=rough)


def rng_for(species, variant):
    """Générateur pseudo-aléatoire propre à une variante, initialisé par une graine fixe."""
    return np.random.default_rng(SHAPE_SEED + 101 * SPECIES.index(species) +
                                 VARIANTS.index(variant))


def blob(center, radii, rng, jitter=.1, subdivisions=1):
    """Boule à facettes déformée : icosphère dont chaque sommet est éloigné ou rapproché du
    centre (sommets partagés : le maillage reste fermé), mise à l'échelle par axe."""
    mesh = tm.creation.icosphere(subdivisions=subdivisions, radius=1.)
    factors = 1. + jitter * rng.uniform(-1., 1., len(mesh.vertices))
    mesh.vertices = mesh.vertices * factors[:, None] * np.asarray(radii, dtype=float)
    mesh.apply_translation(center)
    return mesh


def limb(start, end, radius_start, radius_end, sections=6, flat_start=False):
    """Branche droite effilée de start à end : enveloppe convexe de deux anneaux ; avec
    flat_start, l'anneau de départ est horizontal (pied d'un tronc posé au sol)."""
    start = np.asarray(start, dtype=float)
    end = np.asarray(end, dtype=float)
    axis = end - start
    axis /= np.linalg.norm(axis)
    helper = np.array([0., 1., 0.]) if abs(axis[1]) < .9 else np.array([1., 0., 0.])
    u = np.cross(axis, helper)
    u /= np.linalg.norm(u)
    v = np.cross(axis, u)
    points = []
    for index, (center, radius) in enumerate(((start, radius_start), (end, radius_end))):
        ring_u, ring_v = (np.array([1., 0., 0.]), np.array([0., 0., 1.]))             if flat_start and index == 0 else (u, v)
        for k in range(sections):
            a = 2 * math.pi * k / sections
            points.append(center + radius * (math.cos(a) * ring_u + math.sin(a) * ring_v))
    return tm.convex.convex_hull(points)


def flower(center, size, rng):
    """Fleur : octaèdre aplati, tourné au hasard autour de Y."""
    mesh = tm.creation.icosphere(subdivisions=0, radius=1.)
    mesh.vertices = mesh.vertices * np.array([size, size * .45, size])
    mesh.apply_transform(tm.transformations.rotation_matrix(rng.uniform(0, math.pi), [0, 1, 0]))
    mesh.apply_translation(center)
    return mesh


def surface_points(blobs, count, rng, low, high, lift=1.02):
    """Tire des points sur la surface des boules du houppier, de direction verticale comprise
    entre low et high (cosinus), légèrement sortis de la surface."""
    points = []
    while len(points) < count:
        center, radii = blobs[rng.integers(len(blobs))]
        direction = rng.normal(size=3)
        direction /= np.linalg.norm(direction)
        if not low <= direction[1] <= high:
            continue
        points.append(np.asarray(center) + direction * np.asarray(radii) * lift)
    return points


def snow_on(start, end, radius):
    """Neige posée sur une branche : bourrelet aplati sur son dessus, du quart aux trois quarts."""
    start = np.asarray(start, dtype=float)
    end = np.asarray(end, dtype=float)
    a = start + .2 * (end - start) + [0., radius * .85, 0.]
    b = start + .85 * (end - start) + [0., radius * .75, 0.]
    return limb(a, b, radius * .75, radius * .5, 5)


class Tree:
    """Parties d'une variante en construction : listes de (rôle, maillage) par partie."""

    def __init__(self):
        """Prépare des parties vides."""
        self.parts = {part: [] for part in PARTS}
        self.crown = []

    def add(self, part, role, mesh):
        """Ajoute un maillage d'un rôle à une partie."""
        self.parts[part].append((role, mesh))

    def branch(self, bark, start, end, r0, r1, snow=True, sections=6):
        """Ajoute une branche à l'écorce, et sa neige posée si elle n'est pas verticale."""
        self.add('wood', bark, limb(start, end, r0, r1, sections))
        direction = np.asarray(end, dtype=float) - np.asarray(start, dtype=float)
        if snow and abs(direction[1]) < .99 * np.linalg.norm(direction):
            self.add('snow', 'snow', snow_on(start, end, r0))

    def crown_blob(self, center, radii, rng, role=None, jitter=.12, subdivisions=1):
        """Ajoute une boule de feuillage et la retient pour les fleurs et les fruits."""
        role = role or ('leaf' if len(self.crown) % 2 == 0 else 'leaf_shade')
        self.add('leaves', role, blob(center, radii, rng, jitter, subdivisions))
        self.crown.append((center, radii))

    def twigs(self, bark, start, end, rng, count=2, length=.35, radius=.03):
        """Ajoute des rameaux au bout d'une branche, vers l'extérieur et le haut."""
        end = np.asarray(end, dtype=float)
        outward = end - np.asarray(start, dtype=float)
        outward /= np.linalg.norm(outward)
        for _ in range(count):
            direction = outward + rng.normal(scale=.5, size=3) + [0., .45, 0.]
            direction /= np.linalg.norm(direction)
            self.add('wood', bark, limb(end, end + direction * length, radius, radius * .45, 4))


def deciduous(tree, rng, bark, trunk_top, lean, center_y, ring, ring_count, blob_r, top_count,
              flat=1., trunk_r=(.17, .12)):
    """Feuillu générique : tronc, couronne de boules autour d'un centre, branches et rameaux
    vers chaque boule (visibles l'hiver), neige posée sur les branches."""
    top = np.array([lean[0], trunk_top, lean[1]])
    tree.add('wood', bark, limb([0., 0., 0.], top + [0., .12, 0.], trunk_r[0], trunk_r[1], 7, True))
    tree.crown_blob([lean[0], center_y, lean[1]], (blob_r * 1.15, blob_r * 1.05 * flat,
                                                   blob_r * 1.15), rng)
    phase = rng.uniform(0, 2 * math.pi)
    for k in range(ring_count):
        a = phase + 2 * math.pi * k / ring_count + rng.uniform(-.25, .25)
        y = center_y + rng.uniform(-.22, .12) * flat
        center = np.array([lean[0] + ring * math.cos(a), y, lean[1] + ring * math.sin(a)])
        r = blob_r * rng.uniform(.8, 1.)
        tree.crown_blob(center, (r, r * flat, r), rng)
        end = top + .72 * (center - top)
        tree.branch(bark, top, end, trunk_r[1] * .6, trunk_r[1] * .3)
        tree.twigs(bark, top, end, rng, 3)
    for k in range(top_count):
        a = phase + math.pi / 3 + 2 * math.pi * k / max(top_count, 1)
        offset = .35 * ring if top_count > 1 else .1
        center = np.array([lean[0] + offset * math.cos(a), center_y + blob_r * .75 * flat,
                           lean[1] + offset * math.sin(a)])
        r = blob_r * rng.uniform(.7, .85)
        tree.crown_blob(center, (r, r * flat, r), rng)
        end = top + .7 * (center - top)
        tree.branch(bark, top, end, trunk_r[1] * .5, trunk_r[1] * .25)
        tree.twigs(bark, top, end, rng, 1)
    # Neige du creux de la fourche, au sommet du tronc.
    tree.add('snow', 'snow', blob(top + [0., trunk_r[1] * .9, 0.],
                                  (trunk_r[1] * 1.3, trunk_r[1] * .45, trunk_r[1] * 1.3), rng, .05,
                                  0))


def oak(variant, rng):
    """Chêne rond : tronc trapu, houppier ample en boules."""
    tree = Tree()
    shape = {'a': (1.3, 2.45, .72, 5, .72, 1, 1.), 'b': (1.15, 2.2, .85, 6, .66, 1, .85),
             'c': (1.55, 2.75, .6, 5, .68, 2, 1.05)}[variant]
    trunk_top, center_y, ring, count, blob_r, top_count, flat = shape
    lean = rng.uniform(-.06, .06, 2)
    deciduous(tree, rng, 'bark_oak', trunk_top, lean, center_y, ring, count, blob_r, top_count,
              flat)
    return tree


def birch(variant, rng):
    """Bouleau élancé : tronc blanc marqué de noir, petites boules allongées le long du haut."""
    tree = Tree()
    height = {'a': 3.6, 'b': 3.3, 'c': 3.9}[variant]
    count = {'a': 6, 'b': 5, 'c': 7}[variant]
    lean = np.array([rng.uniform(-.12, .12), height, rng.uniform(-.12, .12)])
    tree.add('wood', 'bark_birch', limb([0., 0., 0.], lean, .1, .05, 7, True))
    # Marques noires de l'écorce : plaquettes posées contre le tronc.
    for k in range(9):
        t = .08 + .075 * k
        y = t * height
        a = rng.uniform(0, 2 * math.pi)
        radius = .1 - .05 * t + .008
        mark = tm.creation.box(extents=[.012, .035, .07])
        mark.apply_transform(tm.transformations.rotation_matrix(-a, [0, 1, 0]))
        mark.apply_translation([lean[0] * t + radius * math.cos(a), y,
                                lean[2] * t + radius * math.sin(a)])
        tree.add('wood', 'bark_mark', mark)
    for k in range(count):
        t = .52 + .46 * k / (count - 1)
        side = (k * 2.4 + rng.uniform(-.3, .3))
        spread = .32 * (1.15 - t)
        base = lean * t
        center = base + [spread * math.cos(side) * 1.6, .1, spread * math.sin(side) * 1.6]
        r = .36 * (1.12 - .45 * (t - .52))
        tree.crown_blob(center, (r, r * 1.45, r), rng, jitter=.1)
        tree.branch('bark_birch', base - [0., .25, 0.], center, .035, .015, sections=4)
        tree.twigs('bark_birch', base - [0., .25, 0.], center, rng, 2, .3, .018)
    tree.crown_blob(lean + [0., .15, 0.], (.24, .38, .24), rng, jitter=.08)
    return tree


def poplar(variant, rng):
    """Peuplier en fuseau : tronc court, houppier en colonne effilée."""
    tree = Tree()
    height, slim = {'a': (4.4, .58), 'b': (3.9, .66), 'c': (4.8, .52)}[variant]
    tree.add('wood', 'bark_poplar', limb([0., 0., 0.], [0., height * .75, 0.], .12, .05, 7, True))
    center_y = height * .55
    tree.crown_blob([0., center_y, 0.], (slim, height * .4, slim), rng, jitter=.07,
                    subdivisions=2)
    for k, y in enumerate((center_y - height * .17, center_y + height * .12)):
        a = 2.1 * k + rng.uniform(0, 1)
        center = [slim * .35 * math.cos(a), y, slim * .35 * math.sin(a)]
        tree.crown_blob(center, (slim * .72, height * .17, slim * .72), rng, jitter=.08)
    # Branches dressées le long du fût, visibles l'hiver.
    for k in range(6):
        a = k * 2.3
        y0 = height * (.25 + .07 * k)
        start = [0., y0, 0.]
        end = [slim * .55 * math.cos(a), y0 + height * .28, slim * .55 * math.sin(a)]
        tree.branch('bark_poplar', start, end, .04, .015, sections=4)
    return tree


def fruit(variant, rng):
    """Arbre fruitier : tronc court, houppier rond un peu aplati ; fleurs blanches ou roses au
    printemps, pommes rouges ou dorées l'été."""
    tree = Tree()
    lean = rng.uniform(-.1, .1, 2)
    shape = {'a': (.85, 1.7, .52, 4, .5), 'b': (.95, 1.8, .58, 5, .46),
             'c': (.8, 1.62, .48, 4, .52)}[variant]
    trunk_top, center_y, ring, count, blob_r = shape
    deciduous(tree, rng, 'bark_fruit', trunk_top, lean, center_y, ring, count, blob_r, 1, .82,
              (.14, .1))
    pink = {'a': 0., 'b': 1., 'c': .5}[variant]
    for point in surface_points(tree.crown, 30, rng, -.15, 1.):
        role = 'blossom_pink' if rng.uniform() < pink else 'blossom_white'
        tree.add('blossom', role, flower(point, .075, rng))
    gold = {'a': 0., 'b': .15, 'c': .7}[variant]
    for point in surface_points(tree.crown, 16, rng, -.75, .3, 1.0):
        role = 'fruit_gold' if rng.uniform() < gold else 'fruit_red'
        apple = tm.creation.icosphere(subdivisions=0, radius=.085)
        apple.apply_translation(point)
        tree.add('fruit', role, apple)
    return tree


def fir(variant, rng):
    """Sapin : tronc et étages coniques ; neige posée sur le haut de chaque étage."""
    tree = Tree()
    tiers = {'a': ((.42, 1., 1.25), (1.08, .82, 1.1), (1.68, .62, .95), (2.26, .42, .9)),
             'b': ((.38, 1.08, 1.2), (1.05, .86, 1.05), (1.66, .6, .95)),
             'c': ((.45, .9, 1.15), (1.02, .76, 1.05), (1.55, .6, .95), (2.05, .46, .9),
                   (2.52, .3, .8))}[variant]
    top = tiers[-1][0] + tiers[-1][2]
    tree.add('wood', 'bark_fir', frustum(0., top * .7, .13, .07, 7))
    for index, (base, radius, height) in enumerate(tiers):
        role = 'leaf' if index % 2 == 0 else 'leaf_shade'
        phase = rng.uniform(0, math.pi)
        tree.add('leaves', role, frustum(base, base + height, radius, 0., 9, phase))
        tree.crown.append(([0., base + height * .4, 0.], (radius, height * .5, radius)))
        # Calotte de neige : couvre les six dixièmes hauts de l'étage, un peu au-dessus de sa
        # surface (rayon du cône à 40 % de sa hauteur, plus 0,05).
        cap = frustum(base + height * .4, base + height + .04, radius * .6 + .05, 0., 9, phase)
        tree.add('snow', 'snow', cap)
    return tree


def umbrella_pine(variant, rng):
    """Pin parasol : haut fût roux un peu tordu, branches en éventail, houppier plat et large."""
    tree = Tree()
    height, spread, count = {'a': (2.7, .78, 4), 'b': (2.4, .86, 5), 'c': (3.0, .7, 4)}[variant]
    bend = rng.uniform(.15, .3)
    a0 = rng.uniform(0, 2 * math.pi)
    knee = np.array([bend * .5 * math.cos(a0), height * .55, bend * .5 * math.sin(a0)])
    top = np.array([bend * math.cos(a0) * .6, height, bend * math.sin(a0) * .6])
    tree.add('wood', 'bark_pine', limb([0., 0., 0.], knee, .15, .12, 7, True))
    tree.add('wood', 'bark_pine', limb(knee, top, .12, .09, 7))
    canopy_y = height + .32
    tree.crown_blob(top + [0., .4, 0.], (.72, .3, .72), rng, jitter=.1)
    tree.add('snow', 'snow', blob(top + [0., .66, 0.], (.55, .1, .55), rng, .08))
    for k in range(count):
        a = a0 + 2 * math.pi * k / count + rng.uniform(-.3, .3)
        end = top + [spread * math.cos(a), .25, spread * math.sin(a)]
        tree.branch('bark_pine', top, end, .07, .035, snow=False)
        center = top + [spread * 1.15 * math.cos(a), canopy_y - height, spread * 1.15 * math.sin(a)]
        r = rng.uniform(.62, .72)
        tree.crown_blob(center, (r, r * .42, r), rng, jitter=.1)
        tree.add('snow', 'snow', blob(center + [0., r * .36, 0.], (r * .75, r * .12, r * .75),
                                      rng, .08))
    return tree


def bush(variant, rng):
    """Buisson : touffe basse de boules, petites fleurs au printemps, baies l'été."""
    tree = Tree()
    count, size = {'a': (4, .4), 'b': (5, .36), 'c': (3, .44)}[variant]
    for k in range(3):
        a = 2.1 * k
        end = [.25 * math.cos(a), .42, .25 * math.sin(a)]
        tree.add('wood', 'bark_bush', limb([0., 0., 0.], end, .05, .025, 4, True))
        tree.add('snow', 'snow', snow_on([0., 0., 0.], end, .05))
        tree.twigs('bark_bush', [0., 0., 0.], end, rng, 2, .2, .02)
    tree.crown_blob([0., size * 1.1, 0.], (size * 1.1, size * .95, size * 1.1), rng)
    phase = rng.uniform(0, 2 * math.pi)
    for k in range(count):
        a = phase + 2 * math.pi * k / count
        r = size * rng.uniform(.75, .9)
        tree.crown_blob([size * .75 * math.cos(a), r * 1.0, size * .75 * math.sin(a)],
                        (r, r * .85, r), rng)
    for point in surface_points(tree.crown, 18, rng, .1, 1.):
        role = 'blossom_pink' if variant == 'b' else 'blossom_white'
        tree.add('blossom', role, flower(point, .06, rng))
    for point in surface_points(tree.crown, 14, rng, -.4, .6, 1.0):
        berry = tm.creation.icosphere(subdivisions=0, radius=.055)
        berry.apply_translation(point)
        tree.add('fruit', 'berry', berry)
    return tree


BUILDERS = {'oak': oak, 'birch': birch, 'poplar': poplar, 'fruit': fruit, 'fir': fir,
            'umbrella_pine': umbrella_pine, 'bush': bush}
"""Fonction de construction de chaque essence."""


def scene_of(entries, colors=None, prefix='tree'):
    """Assemble une scène, un nœud par matériau ; renvoie la scène et son nombre de triangles."""
    by_role = {}
    for role, mesh in entries:
        by_role.setdefault(role, []).append(mesh)
    scene = tm.Scene()
    triangles = 0
    for role in sorted(by_role):
        mesh = tm.util.concatenate(by_role[role])
        mesh.visual = tm.visual.TextureVisuals(material=material(role, colors))
        # Style jouet : chaque face garde ses sommets et sa normale (ombrage plat).
        mesh.unmerge_vertices()
        triangles += len(mesh.faces)
        scene.add_geometry(mesh, node_name=f'{prefix}.{role}', geom_name=f'{prefix}.{role}')
    return scene, triangles


def leaf_carpet():
    """Tapis de feuilles commun : disque irrégulier très bas de rayon 1, puis feuilles éparses."""
    rng = np.random.default_rng(SHAPE_SEED - 1)
    entries = []
    ring = []
    for k in range(14):
        a = 2 * math.pi * k / 14
        r = rng.uniform(.82, 1.)
        ring.append((r * math.cos(a), r * math.sin(a)))
    points = [(x, 0., z) for x, z in ring] + [(x * .97, .022, z * .97) for x, z in ring]
    entries.append(('leaf', tm.convex.convex_hull(points)))
    for _ in range(12):
        a = rng.uniform(0, 2 * math.pi)
        r = rng.uniform(.9, 1.25)
        leaf = tm.creation.box(extents=[.16, .02, .09])
        leaf.apply_transform(tm.transformations.rotation_matrix(rng.uniform(0, math.pi),
                                                                [0, 1, 0]))
        leaf.apply_translation([r * math.cos(a), .012, r * math.sin(a)])
        entries.append(('leaf_shade', leaf))
    return scene_of(entries, prefix='carpet')


def export_trees(output):
    """Construit, contrôle et exporte toutes les variantes, les aperçus et le tapis ; renvoie le
    descriptif de chaque variante (triangles, hauteur, portée)."""
    report = {}
    previews = {}
    for species in SPECIES:
        for variant in VARIANTS:
            tree = BUILDERS[species](variant, rng_for(species, variant))
            total = 0
            everything = []
            for part in PARTS:
                entries = tree.parts[part]
                if not entries:
                    continue
                scene, triangles = scene_of(entries)
                total += triangles
                everything += entries
                scene.export(output / f'tree_{species}_{variant}_{part}.glb', include_normals=True)
            whole, _ = scene_of(everything)
            low, high = whole.bounds
            reach = max(math.hypot(x, z) for x, _, z in whole.to_geometry().vertices)
            assert abs(low[1]) < 1e-6, f'{species} {variant} : pied hors du sol ({low[1]})'
            assert high[1] < HEIGHT_LIMIT, f'{species} {variant} : trop haut'
            assert total < VARIANT_BUDGET, f'{species} {variant} : {total} triangles'
            assert tree.parts['wood'] and tree.parts['leaves'] and tree.parts['snow']
            report[f'{species}_{variant}'] = {'triangles': total, 'height': round(high[1], 3),
                                              'reach': round(reach, 3)}
            if variant == 'a':
                previews[species] = tree.parts['wood'] + tree.parts['leaves'] + \
                    tree.parts['fruit']
    for species, entries in previews.items():
        scene, _ = scene_of(entries, SUMMER, 'preview')
        scene.export(output / f'decor_tree_{species}.glb', include_normals=True)
    # Bosquet de la tuile « au hasard » : chêne, sapin et bouleau réduits, côte à côte.
    grove = []
    for species, (x, z), scale in (('oak', (-.55, .35), .55), ('fir', (.6, .1), .6),
                                   ('birch', (0., -.6), .5)):
        for role, mesh in previews[species]:
            copy = mesh.copy()
            copy.apply_scale(scale)
            copy.apply_translation([x, 0., z])
            grove.append((role, copy))
    scene, _ = scene_of(grove, SUMMER, 'preview')
    scene.export(output / 'decor_tree_random.glb', include_normals=True)
    carpet, triangles = leaf_carpet()
    carpet.export(output / 'tree_leaf_carpet.glb', include_normals=True)
    report['leaf_carpet'] = {'triangles': triangles}
    return report


def update_catalog(path, report):
    """Écrit dans le catalogue une pièce de décor par essence et la tuile « au hasard » (N4.2) :
    aperçu, hauteur de la plus haute variante et empreinte, après les décors existants."""
    data = json.loads(path.read_text(encoding='utf-8'))
    pieces = [p for p in data['pieces'] if not p['id'].startswith('decor.tree_')]
    for species in SPECIES + ('random',):
        heights = [values['height'] for name, values in report.items()
                   if name.startswith(species + '_') and 'height' in values]
        height = max(heights) if heights else max(v.get('height', 0.) for v in report.values())
        piece_id = f'decor.tree_{species}'
        pieces.append({'id': piece_id, 'family': 'decor', 'name_key': piece_id, 'pivot': [0, 0],
                       'model': f'assets/models/decor_tree_{species}.glb',
                       'thumbnail': f'assets/thumbnails/decor_tree_{species}.png',
                       'geometry': {'height': round(height * 1.25, 3)}, 'ports': [],
                       'routes': [], 'mobile_nodes': [],
                       'footprint': footprint(FOOTPRINTS[species])})
    data['pieces'] = pieces
    path.write_text(json.dumps(data, indent=4, ensure_ascii=False) + '\n', encoding='utf-8',
                    newline='\n')


def main():
    """Exporte les arbres dans le dossier demandé, affiche leur descriptif et met à jour le
    catalogue si demandé."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path, help='Dossier de sortie, par exemple assets/models')
    parser.add_argument('--catalog', type=Path,
                        help='Catalogue à mettre à jour (pièces de décor des essences)')
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    report = export_trees(args.output)
    for name, values in report.items():
        print(name, json.dumps(values), flush=True)
    if args.catalog:
        update_catalog(args.catalog, report)


if __name__ == '__main__':
    main()
