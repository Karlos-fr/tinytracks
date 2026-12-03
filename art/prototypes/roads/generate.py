#!/usr/bin/env python3
"""@file generate.py
@brief Produit les pièces de route (P8.A2) : droite, virages (90 degrés et rayons des courbes
ferroviaires R32 à R120), carrefour à feux, intersection en T avec stop, rond-point et passage à
niveau, avec leur marquage au sol et leurs panneaux.

Modèles originaux au style « jouet » : chaussée gris foncé, marquage blanc en relief léger,
trottoirs clairs aux angles, feux tricolores, panneau stop et panneaux « cédez le passage ».
Les lampes des feux, les feux clignotants et les lisses des barrières du passage à niveau ne
sont pas dans le GLB : le jeu les dessine et les anime. Leurs positions, comme les ports,
l'empreinte et la géométrie de chaque pièce, sont écrites dans `assets/rail_catalog.json`
(option `--catalog`), seule source lue par le jeu. Le passage à niveau reprend la voie du droit
ferroviaire `assets/models/straight.glb`, même définition géométrique que les rails.

Voies de circulation (P8.A3) : pour chaque pièce, le générateur écrit aussi les trajets des
voitures (`lanes`), polylignes au milieu de la voie de droite, de port à port, avec leur ligne
d'arrêt éventuelle (`gate`, distance depuis le départ) et sa règle (`control` : feu d'un axe,
stop, cédez-le-passage, passage à niveau).

Repère : 1 unité = 64 mm, Y vers le haut, sol du plateau à Y = 0. Comme pour les rails, le port
d'entrée est à l'origine, tourné vers +Z, et la route part vers -Z. Route à deux voies de
ROAD_WIDTH unités, circulation à droite.
"""
import argparse
import json
import math
from pathlib import Path

import numpy as np
import trimesh as tm

ROAD_WIDTH = 4.
"""Largeur de la chaussée, deux voies de 2 unités."""
HALF = ROAD_WIDTH / 2
"""Demi-largeur de la chaussée."""
ROAD_TOP = .06
"""Hauteur du dessus de la chaussée."""
MARK_TOP = ROAD_TOP + .008
"""Hauteur du dessus du marquage au sol."""
WALK_TOP = .14
"""Hauteur du dessus des trottoirs."""
LINE = .1
"""Largeur des lignes de marquage."""
EDGE = HALF - .2
"""Distance de l'axe au milieu des lignes de rive."""
STRAIGHT_LENGTH = 4.
"""Longueur de la droite."""
CURVE_RADIUS = 6.
"""Rayon de l'axe du virage à 90 degrés."""
CURVE_STEPS = 8
"""Angle du virage à 90 degrés en pas de 11,25 degrés."""
RAIL_CURVES = ((32, 4., 2), (40, 5., 2), (56, 7., 2), (72, 9., 1), (88, 11., 1), (104, 13., 1),
               (120, 15., 1))
"""Virages aux rayons des courbes ferroviaires TrixBrix : (studs, rayon de l'axe, pas de 11,25°)."""
CROSSING_LENGTH = 6.
"""Longueur de voie du passage à niveau (trois droits ferroviaires de 2)."""
CROSSING_ROAD = 6.
"""Longueur de route du passage à niveau, d'un port routier à l'autre."""
RAIL_TOP = .1
"""Dessus des rails du droit ferroviaire (defaults.rail_top du catalogue)."""
BARRIER_PIVOT = .75
"""Hauteur de l'axe des lisses des barrières."""
BARRIER_LENGTH = 2.1
"""Longueur des lisses : une demi-barrière couvre la voie entrante."""
POST_SETBACK = 1.4
"""Distance des poteaux de barrière à l'axe de la voie ferrée."""
CROSS_LENGTH = 8.
"""Côté du carrefour à feux et longueur de l'intersection en T."""
ROUND_LENGTH = 12.
"""Côté du rond-point."""
RING_RADIUS = 5.
"""Rayon extérieur de l'anneau du rond-point."""
ISLAND_RADIUS = 2.
"""Rayon de l'îlot central du rond-point."""
LAMP_SPACING = .15
"""Écart vertical entre deux lampes d'un feu."""
LAMP_TOP = 2.07
"""Hauteur du centre de la lampe rouge."""
TRIANGLE_BUDGET = 6000
"""Budget de triangles d'une pièce."""
FOOTPRINT_INSET = .01
"""Retrait des empreintes sur leurs bords, pour que deux pièces voisines ne se touchent pas."""

PALETTE = {
    'asphalt': ('#55585e', .0, .85),
    'marking': ('#f2f0e8', .0, .6),
    'sidewalk': ('#c9c3b6', .0, .8),
    'curb': ('#e3ded2', .0, .7),
    'grass': ('#6aa84f', .0, .8),
    'bush': ('#3f8a3a', .0, .7),
    'trunk': ('#7a4a2a', .0, .7),
    'pole': ('#3a3d42', .3, .5),
    'housing': ('#1f2124', .1, .5),
    'sign_red': ('#c8202a', .0, .45),
    'sign_white': ('#f5f5f5', .0, .45),
    'panel': ('#3b3d41', .0, .9),
}
"""Couleurs originales des routes : (couleur, métal, rugosité) par rôle."""


def material(role):
    """Retourne le matériau PBR du rôle indiqué."""
    color, metal, rough = PALETTE[role]
    rgba = [int(color[i:i + 2], 16) / 255 for i in (1, 3, 5)] + [1.]
    return tm.visual.material.PBRMaterial(name=role, baseColorFactor=rgba, metallicFactor=metal,
                                          roughnessFactor=rough)


def box(x0, x1, y0, y1, z0, z1):
    """Pavé aligné sur les axes entre deux coins, dans n'importe quel ordre."""
    lo = np.array([min(x0, x1), min(y0, y1), min(z0, z1)])
    hi = np.array([max(x0, x1), max(y0, y1), max(z0, z1)])
    return tm.creation.box(extents=hi - lo,
                           transform=tm.transformations.translation_matrix((lo + hi) / 2))


def oriented(vertices, faces, hints):
    """Maillage dont chaque triangle est retourné si sa normale s'oppose à son indice."""
    fixed = []
    for (a, b, c), hint in zip(faces, hints):
        normal = np.cross(np.subtract(vertices[b], vertices[a]),
                          np.subtract(vertices[c], vertices[a]))
        fixed.append((a, b, c) if np.dot(normal, hint) >= 0 else (a, c, b))
    return tm.Trimesh(vertices=vertices, faces=fixed, process=False)


def prism(outline, fan, y0, y1):
    """Prisme vertical d'un contour (X, Z) étoilé par rapport au point fan : dessus en éventail
    et flancs ; pas de dessous, la pièce est posée sur le plateau."""
    count = len(outline)
    vertices = [(x, y1, z) for x, z in outline] + [(x, y0, z) for x, z in outline]
    vertices.append((fan[0], y1, fan[1]))
    faces, hints = [], []
    for k in range(count):
        n = (k + 1) % count
        # Un sommet confondu avec le point d'éventail donnerait un triangle dégénéré.
        if min(math.dist(outline[k], fan), math.dist(outline[n], fan)) > 1e-9:
            faces.append((2 * count, k, n))
            hints.append((0., 1., 0.))
        mx = (outline[k][0] + outline[n][0]) / 2 - fan[0]
        mz = (outline[k][1] + outline[n][1]) / 2 - fan[1]
        for tri in ((k, n, n + count), (k, n + count, k + count)):
            faces.append(tri)
            hints.append((mx, 0., mz))
    return oriented(vertices, faces, hints)


def band(center, r0, r1, a0, a1, y0, y1, sections):
    """Secteur d'anneau horizontal autour de center (X, Z), angles en radians mesurés depuis
    +X vers +Z : dessus et quatre flancs."""
    cx, cz = center
    angles = np.linspace(a0, a1, sections + 1)
    rings = [[(cx + r * math.cos(a), cz + r * math.sin(a)) for a in angles] for r in (r0, r1)]
    vertices = []
    for ring in rings:
        vertices += [(x, y1, z) for x, z in ring]
    for ring in rings:
        vertices += [(x, y0, z) for x, z in ring]
    m = sections + 1
    top_in, top_out, low_in, low_out = 0, m, 2 * m, 3 * m
    faces, hints = [], []
    for k in range(sections):
        mid = (angles[k] + angles[k + 1]) / 2
        radial = (math.cos(mid), 0., math.sin(mid))
        quads = (((top_in, top_out), (0., 1., 0.)),
                 ((top_out, low_out), radial),
                 ((top_in, low_in), tuple(-v for v in radial)))
        for (a, b), hint in quads:
            faces += [(a + k, a + k + 1, b + k + 1), (a + k, b + k + 1, b + k)]
            hints += [hint, hint]
    for k, sign in ((0, -1.), (sections, 1.)):
        a = angles[k]
        tangent = (-math.sin(a) * sign, 0., math.cos(a) * sign)
        faces += [(top_in + k, top_out + k, low_out + k), (top_in + k, low_out + k, low_in + k)]
        hints += [tangent, tangent]
    return oriented(vertices, faces, hints)


def cylinder(x, z, radius, y0, y1, sections=10):
    """Cylindre vertical de centre (x, z) entre deux hauteurs."""
    mesh = tm.creation.cylinder(radius=radius, height=y1 - y0, sections=sections)
    mesh.apply_transform(tm.transformations.rotation_matrix(math.pi / 2, [1, 0, 0]))
    mesh.apply_translation([x, (y0 + y1) / 2, z])
    return mesh


def turned(mesh, quarter, pivot):
    """Copie d'un maillage tournée de quarter quarts de tour autour du point pivot (X, Z), dans
    le sens qui envoie +Z vers +X (sens de la circulation à droite conservé)."""
    copy = mesh.copy()
    # Rotation d'angle -90° × quarter autour de Y : +Z vers +X.
    matrix = tm.transformations.rotation_matrix(math.pi / 2 * quarter, [0, 1, 0])
    copy.apply_translation([-pivot[0], 0., -pivot[1]])
    copy.apply_transform(matrix)
    copy.apply_translation([pivot[0], 0., pivot[1]])
    return copy


def turn_point(point, quarter, pivot):
    """Tourne un point (X, Y, Z) comme turned."""
    x, y, z = point[0] - pivot[0], point[1], point[2] - pivot[1]
    for _ in range(quarter % 4):
        x, z = z, -x
    return [x + pivot[0], y, z + pivot[1]]


def mark(x0, x1, z0, z1):
    """Bande de marquage rectangulaire posée sur la chaussée."""
    return box(x0, x1, ROAD_TOP, MARK_TOP, z0, z1)


def dashes(z_start, z_end, period=2.):
    """Tirets de l'axe le long de -Z : longueur period / 2, centrés sur chaque demi-période, si
    bien que deux pièces raccordées prolongent le même rythme."""
    meshes = []
    z = z_start - period / 4
    while z - period / 4 > z_end - 1e-9:
        meshes.append(mark(-LINE / 2, LINE / 2, z, z - period / 2))
        z -= period
    return meshes


def traffic_light(x, z):
    """Feu tricolore dont la tête regarde vers +Z, au point (x, z) du trottoir. Retourne les
    maillages par rôle et la position des lampes rouge, orange et verte."""
    parts = {'pole': [cylinder(x, z, .045, WALK_TOP, LAMP_TOP - 2 * LAMP_SPACING - .1)],
             'housing': [box(x - .1, x + .1, LAMP_TOP - 2 * LAMP_SPACING - .11, LAMP_TOP + .11,
                             z - .07, z + .07)]}
    lamps = [[x, LAMP_TOP - k * LAMP_SPACING, z + .085] for k in range(3)]
    # Visières au-dessus de chaque lampe.
    parts['housing'] += [box(x - .08, x + .08, y + .065, y + .08, z + .07, z + .15)
                         for _, y, _ in lamps]
    return parts, lamps


def panel(outline, origin, right, up, normal, t0, t1):
    """Plaque d'épaisseur t1 - t0 : contour (u, v) convexe dans le plan (right, up) autour de
    origin, épaissie selon normal ; deux faces et les flancs."""
    origin, right, up, normal = (np.asarray(v, dtype=float) for v in (origin, right, up, normal))
    count = len(outline)
    vertices = [origin + u * right + v * up + t * normal
                for t in (t1, t0) for u, v in outline]
    cu = sum(u for u, _ in outline) / count
    cv = sum(v for _, v in outline) / count
    faces, hints = [], []
    for k in range(1, count - 1):
        faces += [(0, k, k + 1), (count, count + k, count + k + 1)]
        hints += [normal, -normal]
    for k in range(count):
        n = (k + 1) % count
        u = (outline[k][0] + outline[n][0]) / 2 - cu
        v = (outline[k][1] + outline[n][1]) / 2 - cv
        side = u * right + v * up
        faces += [(k, n, n + count), (k, n + count, k + count)]
        hints += [side, side]
    return oriented(vertices, faces, hints)


def stop_sign(x, z, height):
    """Panneau stop octogonal tourné vers +X (vers la circulation qui arrive par +X)."""
    parts = {'pole': [cylinder(x, z, .035, WALK_TOP, height)], 'sign_red': [], 'sign_white': []}
    # Vu depuis +X, la droite du lecteur est -Z.
    frame = ((x, height, z), (0, 0, -1), (0, 1, 0), (1, 0, 0))
    for role, radius, t0, t1 in (('sign_white', .27, .03, .055), ('sign_red', .24, .055, .07)):
        outline = [(radius * math.cos(math.pi / 8 + k * math.pi / 4),
                    radius * math.sin(math.pi / 8 + k * math.pi / 4)) for k in range(8)]
        parts[role].append(panel(outline, *frame, t0, t1))
    # Lettres STOP en bâtons, de gauche à droite pour le lecteur.
    h, w, s, gap = .11, .075, .022, .028
    strokes = {
        'S': ((0, w, h / 2 - s, h / 2), (0, w, -s / 2, s / 2), (0, w, -h / 2, -h / 2 + s),
              (0, s, 0, h / 2), (w - s, w, -h / 2, 0)),
        'T': ((0, w, h / 2 - s, h / 2), (w / 2 - s / 2, w / 2 + s / 2, -h / 2, h / 2)),
        'O': ((0, w, h / 2 - s, h / 2), (0, w, -h / 2, -h / 2 + s), (0, s, -h / 2, h / 2),
              (w - s, w, -h / 2, h / 2)),
        'P': ((0, w, h / 2 - s, h / 2), (0, w, -s / 2, s / 2), (0, s, -h / 2, h / 2),
              (w - s, w, 0, h / 2)),
    }
    start = -(4 * w + 3 * gap) / 2
    for index, letter in enumerate('STOP'):
        left = start + index * (w + gap)
        for u0, u1, v0, v1 in strokes[letter]:
            outline = [(left + u0, v0), (left + u1, v0), (left + u1, v1), (left + u0, v1)]
            parts['sign_white'].append(panel(outline, *frame, .07, .078))
    return parts


def yield_sign(x, z, height):
    """Panneau « cédez le passage », triangle pointe en bas tourné vers +Z."""
    parts = {'pole': [cylinder(x, z, .035, WALK_TOP, height)], 'sign_red': [], 'sign_white': []}
    # Vu depuis +Z, la droite du lecteur est +X.
    frame = ((x, height + .05, z), (1, 0, 0), (0, 1, 0), (0, 0, 1))
    for role, size, t0, t1 in (('sign_red', .3, .035, .055), ('sign_white', .18, .055, .065)):
        outline = [(size * math.cos(a), size * math.sin(a))
                   for a in (-math.pi / 2, math.pi / 6, math.pi * 5 / 6)]
        parts[role].append(panel(outline, *frame, t0, t1))
    return parts


def merge(target, parts):
    """Ajoute des maillages par rôle à un dictionnaire de rôles."""
    for role, meshes in parts.items():
        target.setdefault(role, []).extend(meshes)


def straight():
    """Droite de STRAIGHT_LENGTH : chaussée, lignes de rive et axe en tirets."""
    length = STRAIGHT_LENGTH
    parts = {'asphalt': [box(-HALF, HALF, 0, ROAD_TOP, 0, -length)],
             'marking': [mark(-EDGE - LINE / 2, -EDGE + LINE / 2, 0, -length),
                         mark(EDGE - LINE / 2, EDGE + LINE / 2, 0, -length)] + dashes(0, -length)}
    ports = [('entry', 0., 0., 16), ('exit', 0., -length, 0)]
    footprint = rectangle(-HALF, HALF, 0, -length)
    return parts, ports, footprint, {'shape': 'straight', 'length': length, 'width': ROAD_WIDTH}, {}


def curve(radius=CURVE_RADIUS, steps=CURVE_STEPS):
    """Virage vers +X d'axe de rayon radius et d'angle steps × 11,25 degrés."""
    r = radius
    center = (r, 0.)
    a0 = math.pi
    a1 = a0 + steps * math.pi / 16
    sections = max(4, 3 * steps)
    parts = {'asphalt': [band(center, r - HALF, r + HALF, a0, a1, 0, ROAD_TOP, sections)],
             'marking': [band(center, r - EDGE - LINE / 2, r - EDGE + LINE / 2, a0, a1, ROAD_TOP,
                              MARK_TOP, sections),
                         band(center, r + EDGE - LINE / 2, r + EDGE + LINE / 2, a0, a1, ROAD_TOP,
                              MARK_TOP, sections)]}
    # Tirets de même rythme que la droite (un tous les 2 unités d'axe, demi-écart aux bouts).
    count = max(1, round(r * (a1 - a0) / 2))
    span = (a1 - a0) / count
    for k in range(count):
        mid = a0 + span * (k + .5)
        parts['marking'].append(band(center, r - LINE / 2, r + LINE / 2, mid - span / 4,
                                     mid + span / 4, ROAD_TOP, MARK_TOP, 3))
    angle = steps * math.pi / 16
    ports = [('entry', 0., 0., 16), ('exit', r * (1 - math.cos(angle)), -r * math.sin(angle), steps)]
    # Empreinte : arc extérieur agrandi pour que ses cordes couvrent la chaussée, arc intérieur
    # sur ses cordes (plus près du centre), retirés de FOOTPRINT_INSET aux raccords.
    inset = FOOTPRINT_INSET / r
    angles = np.linspace(a0 + inset, a1 - inset, sections + 1)
    outer = (r + HALF - FOOTPRINT_INSET) / math.cos((a1 - a0) / sections / 2)
    inner = r - HALF + FOOTPRINT_INSET
    footprint = [[center[0] + outer * math.cos(a), center[1] + outer * math.sin(a)]
                 for a in angles]
    footprint += [[center[0] + inner * math.cos(a), center[1] + inner * math.sin(a)]
                  for a in reversed(angles)]
    geometry = {'shape': 'curve', 'radius': r, 'angle_steps': steps, 'width': ROAD_WIDTH}
    return parts, ports, footprint, geometry, {}


def rectangle(x0, x1, z0, z1):
    """Empreinte rectangulaire retirée de FOOTPRINT_INSET, sommets (X, Z)."""
    lo_x, hi_x = min(x0, x1) + FOOTPRINT_INSET, max(x0, x1) - FOOTPRINT_INSET
    lo_z, hi_z = min(z0, z1) + FOOTPRINT_INSET, max(z0, z1) - FOOTPRINT_INSET
    return [[lo_x, hi_z], [hi_x, hi_z], [hi_x, lo_z], [lo_x, lo_z]]


def cross():
    """Carrefour à feux de CROSS_LENGTH de côté : quatre bras avec ligne d'arrêt et passage
    piéton, quatre trottoirs d'angle et quatre feux, un par arrivée."""
    length = CROSS_LENGTH
    pivot = (0., -length / 2)
    arm = length / 2 - HALF
    parts = {'asphalt': [box(-HALF, HALF, 0, ROAD_TOP, 0, -length),
                         box(-length / 2, length / 2, 0, ROAD_TOP, pivot[1] - HALF,
                             pivot[1] + HALF)],
             'sidewalk': [], 'marking': []}
    heads = []
    for quarter in range(4):
        # Bras d'entrée (z de 0 à -arm), puis tourné autour du centre.
        local = {'sidewalk': [box(HALF, length / 2, 0, WALK_TOP, 0, -arm)],
                 'marking': [mark(-EDGE - LINE / 2, -EDGE + LINE / 2, 0, -arm),
                             mark(EDGE - LINE / 2, EDGE + LINE / 2, 0, -arm),
                             mark(-LINE / 2, LINE / 2, 0, -.75),
                             # Ligne d'arrêt sur la voie entrante (à droite, +X).
                             mark(0, EDGE - LINE / 2, -.8, -.95)]}
        # Passage piéton : bandes parallèles à la circulation, sur toute la largeur.
        for k in range(6):
            x = -1.5 + .6 * k
            local['marking'].append(mark(x - .15, x + .15, -1.05, -1.85))
        light, lamps = traffic_light(HALF + .45, -.85)
        merge(local, light)
        for role, meshes in local.items():
            parts.setdefault(role, []).extend(turned(m, quarter, pivot) for m in meshes)
        heads.append({'axis': quarter % 2,
                      'lamps': [turn_point(p, quarter, pivot) for p in lamps]})
    ports = [('entry', 0., 0., 16), ('exit', 0., -length, 0),
             ('west', -length / 2, -length / 2, 24), ('east', length / 2, -length / 2, 8)]
    footprint = rectangle(-length / 2, length / 2, 0, -length)
    geometry = {'shape': 'cross', 'length': length, 'width': ROAD_WIDTH}
    return parts, ports, footprint, geometry, {'traffic_lights': heads}


def tee():
    """Intersection en T : route principale de CROSS_LENGTH, branche vers +X avec ligne STOP et
    panneau stop pour la circulation qui en sort."""
    length = CROSS_LENGTH
    reach = length / 2
    mid = -length / 2
    parts = {'asphalt': [box(-HALF, HALF, 0, ROAD_TOP, 0, -length),
                         box(HALF, reach, 0, ROAD_TOP, mid + HALF, mid - HALF)],
             'sidewalk': [box(HALF, reach, 0, WALK_TOP, 0, mid + HALF),
                          box(HALF, reach, 0, WALK_TOP, mid - HALF, -length)],
             'marking': [mark(-EDGE - LINE / 2, -EDGE + LINE / 2, 0, -length),
                         mark(EDGE - LINE / 2, EDGE + LINE / 2, 0, mid + HALF),
                         mark(EDGE - LINE / 2, EDGE + LINE / 2, mid - HALF, -length),
                         mark(HALF + .2, reach, mid + EDGE - LINE / 2, mid + EDGE + LINE / 2),
                         mark(HALF + .2, reach, mid - EDGE - LINE / 2, mid - EDGE + LINE / 2),
                         mark(HALF + .55, reach, mid - LINE / 2, mid + LINE / 2),
                         # Ligne STOP sur la voie qui sort de la branche (à sa droite, -Z).
                         mark(HALF + .25, HALF + .45, mid - LINE / 2, mid - EDGE + LINE / 2)]
             + dashes(0, -length)}
    merge(parts, stop_sign(HALF + .4, mid - HALF - .4, 1.5))
    ports = [('entry', 0., 0., 16), ('exit', 0., -length, 0), ('east', reach, mid, 8)]
    footprint = rectangle(-HALF, reach, 0, -length)
    geometry = {'shape': 'tee', 'length': length, 'width': ROAD_WIDTH}
    return parts, ports, footprint, geometry, {}


def roundabout():
    """Rond-point de ROUND_LENGTH de côté : anneau autour d'un îlot planté, quatre bras avec
    ligne « cédez le passage » et panneau, trottoirs d'angle."""
    length = ROUND_LENGTH
    half = length / 2
    pivot = (0., -half)
    cx, cz = pivot
    circle = [(cx + RING_RADIUS * math.cos(2 * math.pi * k / 48),
               cz + RING_RADIUS * math.sin(2 * math.pi * k / 48)) for k in range(48)]
    parts = {'asphalt': [prism(circle, pivot, 0, ROAD_TOP)], 'sidewalk': [], 'marking': [],
             'curb': [cylinder(cx, cz, ISLAND_RADIUS, 0, .16, 32)],
             'grass': [cylinder(cx, cz, ISLAND_RADIUS - .15, 0, .175, 32)],
             'trunk': [cylinder(cx, cz, .08, .17, .6, 8)],
             'bush': [tm.convex.convex_hull([(cx + .55 * math.cos(a), .5, cz + .55 * math.sin(a))
                                             for a in np.linspace(0, 2 * math.pi, 9)[:-1]]
                                            + [(cx, 1.5, cz)])]}
    for angle in (.4, 2.5, 4.4):
        bush = tm.creation.icosphere(subdivisions=1, radius=.28)
        bush.apply_translation([cx + 1.2 * math.cos(angle), .3, cz + 1.2 * math.sin(angle)])
        parts['bush'].append(bush)
    # Ligne intérieure de l'anneau, au bord de l'îlot.
    parts['marking'].append(band(pivot, ISLAND_RADIUS + .15, ISLAND_RADIUS + .25, 0, 2 * math.pi,
                                 ROAD_TOP, MARK_TOP, 48))
    side = math.sqrt(RING_RADIUS ** 2 - HALF ** 2)
    edge_gap = math.asin((HALF + .15) / (RING_RADIUS - .2))
    for quarter in range(4):
        # Trottoir d'angle (+X, +Z autour du centre) : coin du carré moins le disque de l'anneau,
        # en éventail depuis le coin.
        a_from, a_to = math.atan2(HALF, side), math.atan2(side, HALF)
        arc = [(cx + RING_RADIUS * math.cos(a), cz + RING_RADIUS * math.sin(a))
               for a in np.linspace(a_from, a_to, 10)]
        corner = (cx + half, cz + half)
        outline = arc + [(cx + HALF, cz + half), corner, (cx + half, cz + HALF)]
        local = {'sidewalk': [prism(outline, corner, 0, WALK_TOP)],
                 'asphalt': [box(-HALF, HALF, 0, ROAD_TOP, 0, -(half - side) - .3)],
                 'marking': [
                     band(pivot, RING_RADIUS - .25, RING_RADIUS - .15, math.pi / 2 + edge_gap,
                          math.pi - edge_gap, ROAD_TOP, MARK_TOP, 10),
                     mark(-EDGE - LINE / 2, -EDGE + LINE / 2, 0, -(half - side) + .05),
                     mark(EDGE - LINE / 2, EDGE + LINE / 2, 0, -(half - side) + .05),
                     mark(-LINE / 2, LINE / 2, 0, -.6)]}
        # Ligne « cédez le passage » en tirets sur la voie entrante (à droite, +X).
        for x in (.1, .7, 1.3):
            local['marking'].append(mark(x, x + .4, -.75, -.9))
        merge(local, yield_sign(HALF + .4, -.45, 1.3))
        for role, meshes in local.items():
            parts.setdefault(role, []).extend(turned(m, quarter, pivot) for m in meshes)
    ports = [('entry', 0., 0., 16), ('exit', 0., -length, 0),
             ('west', -half, -half, 24), ('east', half, -half, 8)]
    footprint = rectangle(-half, half, 0, -length)
    geometry = {'shape': 'roundabout', 'length': length, 'width': ROAD_WIDTH,
                'ring_radius': RING_RADIUS, 'island_radius': ISLAND_RADIUS}
    return parts, ports, footprint, geometry, {}


def track(copies):
    """Voie du droit ferroviaire (`assets/models/straight.glb`), répétée copies fois vers -Z :
    maillages par matière du droit, matériaux d'origine conservés."""
    source = tm.load(Path(__file__).resolve().parents[3] / 'assets' / 'models' / 'straight.glb',
                     force='scene')
    meshes = {}
    for node in source.graph.nodes_geometry:
        transform, geometry = source.graph[node]
        for k in range(copies):
            mesh = source.geometry[geometry].copy()
            mesh.apply_transform(transform)
            mesh.apply_translation([0., 0., -2. * k])
            meshes.setdefault('track.' + geometry, []).append(mesh)
    return meshes


def crossing_post(x, z):
    """Poteau de barrière tourné vers -X (vers la circulation qui arrive par -X) : socle, mât,
    boîtier de la lisse, croix de Saint-André et deux feux rouges. Retourne les maillages par
    rôle et les centres des deux lampes."""
    parts = {'curb': [box(x - .15, x + .15, 0, .05, z - .15, z + .15)],
             'pole': [cylinder(x, z, .045, .05, 1.75)],
             'sign_red': [box(x - .09, x + .09, BARRIER_PIVOT - .13, BARRIER_PIVOT + .13,
                              z - .09, z + .09)],
             'housing': [box(x - .06, x - .02, 1.0, 1.24, z - .25, z + .25)],
             'sign_white': []}
    # Vu depuis -X, la droite du lecteur est +Z.
    frame = ((x - .05, 1.5, z), (0, 0, 1), (0, 1, 0), (-1, 0, 0))
    for angle in (math.pi / 4.4, -math.pi / 4.4):
        for role, half_long, half_wide, t0, t1 in (('sign_red', .34, .065, 0., .012),
                                                     ('sign_white', .31, .035, .012, .02)):
            c, s = math.cos(angle), math.sin(angle)
            outline = [(u * c - v * s, u * s + v * c)
                       for u, v in ((-half_long, -half_wide), (half_long, -half_wide),
                                    (half_long, half_wide), (-half_long, half_wide))]
            parts[role].append(panel(outline, *frame, t0, t1))
    lamps = [[x - .085, 1.12, z - .13], [x - .085, 1.12, z + .13]]
    return parts, lamps


def level_crossing():
    """Passage à niveau : trois droits ferroviaires le long de -Z, route qui les franchit le long
    de X au milieu, panneaux de caoutchouc entre les rails, ligne d'arrêt et demi-barrière à
    droite de chaque arrivée routière."""
    length, road = CROSSING_LENGTH, CROSSING_ROAD
    mid = -length / 2
    parts = track(round(length / 2))
    parts.update({'asphalt': [], 'marking': [], 'panel': []})
    for sign in (-1, 1):
        parts['asphalt'].append(box(sign * .5, sign * road / 2, 0, ROAD_TOP, mid - HALF, mid + HALF))
        x0, x1 = sign * .6, sign * road / 2
        parts['marking'] += [mark(x0, x1, mid + EDGE - LINE / 2, mid + EDGE + LINE / 2),
                             mark(x0, x1, mid - EDGE - LINE / 2, mid - EDGE + LINE / 2),
                             mark(sign * 1.2, x1, mid - LINE / 2, mid + LINE / 2)]
    # Lignes d'arrêt sur la voie entrante de chaque côté (à droite de la circulation).
    parts['marking'] += [mark(-2.1, -1.95, mid + LINE / 2, mid + EDGE - LINE / 2),
                         mark(1.95, 2.1, mid - EDGE + LINE / 2, mid - LINE / 2)]
    # Panneaux de caoutchouc au ras des rails : dehors et entre les ornières.
    for x0, x1 in ((-.5, -.37), (-.255, .255), (.37, .5)):
        parts['panel'].append(box(x0, x1, 0, RAIL_TOP - .005, mid - HALF, mid + HALF))
    pivot = (0., mid)
    west, west_lamps = crossing_post(-POST_SETBACK, mid + HALF + .45)
    merge(parts, west)
    east = {role: [turned(m, 2, pivot) for m in meshes] for role, meshes in west.items()}
    merge(parts, east)
    lamps = west_lamps + [turn_point(p, 2, pivot) for p in west_lamps]
    # Lisses : depuis le poteau, au-dessus de la voie entrante, vers -Z (cap 0) puis vers +Z.
    west_pivot = [-POST_SETBACK, BARRIER_PIVOT, mid + HALF + .45 - .1]
    barriers = [{'pivot': west_pivot, 'heading': 0, 'length': BARRIER_LENGTH},
                {'pivot': turn_point(west_pivot, 2, pivot), 'heading': 16,
                 'length': BARRIER_LENGTH}]
    ports = [('entry', 0., 0., 16), ('exit', 0., -length, 0),
             ('west', -road / 2, mid, 24), ('east', road / 2, mid, 8)]
    footprint = rectangle(-road / 2, road / 2, 0, -length)
    geometry = {'length': length, 'road_length': road, 'width': ROAD_WIDTH}
    extra = {'family': 'level_crossing',
             'routes': [{'id': 'main', 'from': 'entry', 'to': 'exit', 'state': 'always'}],
             'barriers': barriers, 'warning_lights': lamps}
    return parts, ports, footprint, geometry, extra


LANE_OFFSET = 1.
"""Distance de l'axe de la chaussée au milieu de la voie de droite."""
LANE_STEP = .25
"""Pas d'échantillonnage des trajets des voitures, en unités."""
RING_LANE = 3.5
"""Rayon du trajet des voitures sur l'anneau du rond-point."""
RING_JOIN = math.radians(25)
"""Écart angulaire entre l'axe d'un bras du rond-point et le point où le trajet rejoint ou
quitte l'anneau."""


def direction(heading):
    """Vecteur unitaire (X, Z) d'un cap en pas de 11,25 degrés (0 vers -Z, 8 vers +X)."""
    angle = heading * math.pi / 16
    return np.array([math.sin(angle), -math.cos(angle)])


def cross2(a, b):
    """Produit vectoriel plan (composante Y) de deux vecteurs (X, Z)."""
    return float(a[0] * b[1] - a[1] * b[0])


def check_lane(name, points):
    """Vérifie qu'un trajet est continu (pas au plus LANE_STEP) et sans cassure de plus de
    30 degrés entre deux segments."""
    points = [np.array(p) for p in points]
    steps = [b - a for a, b in zip(points, points[1:])]
    assert all(1e-6 < np.linalg.norm(s) <= LANE_STEP + 1e-6 for s in steps), f'{name} : pas'
    for a, b in zip(steps, steps[1:]):
        cosine = np.dot(a, b) / (np.linalg.norm(a) * np.linalg.norm(b))
        assert cosine > math.cos(math.radians(30)), f'{name} : cassure'


def right_of(d):
    """Vecteur à droite d'une direction de marche (X, Z)."""
    return np.array([-d[1], d[0]])


def lane_start(port):
    """Début de la voie de droite qui entre dans la pièce par un port (id, x, z, cap)."""
    _, x, z, heading = port
    inward = -direction(heading)
    return np.array([x, z]) + LANE_OFFSET * right_of(inward), inward


def lane_end(port):
    """Fin de la voie de droite qui sort de la pièce par un port."""
    _, x, z, heading = port
    outward = direction(heading)
    return np.array([x, z]) + LANE_OFFSET * right_of(outward), outward


def sample_line(a, b):
    """Points d'un segment, a compris, b exclu."""
    count = max(1, math.ceil(np.linalg.norm(b - a) / LANE_STEP))
    return [a + (b - a) * k / count for k in range(count)]


def sample_arc(center, start, end, sign):
    """Points d'un arc autour de center, de start (compris) à end (exclu), dans le sens sign
    (+1 sens trigonométrique X vers Z, -1 inverse), d'angle inférieur à un tour."""
    a0 = math.atan2(start[1] - center[1], start[0] - center[0])
    a1 = math.atan2(end[1] - center[1], end[0] - center[0])
    sweep = (a1 - a0) * sign % (2 * math.pi)
    radius = np.linalg.norm(start - center)
    count = max(1, math.ceil(radius * sweep / LANE_STEP))
    return [center + radius * np.array([math.cos(a0 + sign * sweep * k / count),
                                        math.sin(a0 + sign * sweep * k / count)])
            for k in range(count)]


def sample_bezier(p0, p1, p2, p3):
    """Points d'une cubique de Bézier, p0 compris, p3 exclu."""
    length = sum(np.linalg.norm(b - a) for a, b in ((p0, p1), (p1, p2), (p2, p3)))
    count = max(2, math.ceil(length / LANE_STEP))
    result = []
    for k in range(count):
        s = k / count
        result.append((1 - s) ** 3 * p0 + 3 * (1 - s) ** 2 * s * p1 + 3 * (1 - s) * s ** 2 * p2
                      + s ** 3 * p3)
    return result


def turn_lane(start, d_start, end, d_end, radius):
    """Trajet d'un départ à une arrivée : droite si les directions sont égales, sinon droite,
    quart de cercle de rayon radius tangent aux deux, puis droite."""
    if abs(cross2(d_start, d_end)) < 1e-9:
        return sample_line(start, end) + [end]
    # Coin : intersection de la demi-droite de départ et de celle qui arrive.
    k = cross2(end - start, d_end) / cross2(d_start, d_end)
    corner = start + k * d_start
    t1, t2 = corner - d_start * radius, corner + d_end * radius
    center = t1 + d_end * radius
    sign = 1. if cross2(d_start, d_end) > 0 else -1.
    return sample_line(start, t1) + sample_arc(center, t1, t2, sign) + sample_line(t2, end) + [end]


def lane(ports, source, target, points, gate=None, control='none', axis=None):
    """Entrée catalogue d'un trajet de voiture."""
    data = {'from': source, 'to': target, 'points': [[float(x), float(z)] for x, z in points],
            'control': control}
    if gate is not None:
        data['gate'] = gate
    if axis is not None:
        data['axis'] = axis
    return data


def straight_lanes(ports, geometry):
    """Voies d'une droite ou d'un virage : une par sens."""
    if geometry['shape'] == 'curve':
        r, steps = geometry['radius'], geometry['angle_steps']
        center = np.array([r, 0.])
        result = []
        for source, target in (('entry', 'exit'), ('exit', 'entry')):
            start, _ = lane_start(next(p for p in ports if p[0] == source))
            end, _ = lane_end(next(p for p in ports if p[0] == target))
            # Entrée vers sortie : virage à droite autour du centre (sens X vers -Z, horaire).
            sign = 1. if source == 'entry' else -1.
            result.append(lane(ports, source, target, sample_arc(center, start, end, sign) + [end]))
        return result
    result = []
    for source, target in (('entry', 'exit'), ('exit', 'entry')):
        start, d = lane_start(next(p for p in ports if p[0] == source))
        end, _ = lane_end(next(p for p in ports if p[0] == target))
        result.append(lane(ports, source, target, sample_line(start, end) + [end]))
    return result


def junction_lanes(ports, rules):
    """Voies d'un carrefour ou d'une intersection en T : rules donne pour chaque couple de ports
    le rayon du virage, la ligne d'arrêt (distance depuis le départ), la règle et l'axe."""
    by_id = {p[0]: p for p in ports}
    result = []
    for (source, target), (radius, gate, control, axis) in rules.items():
        start, d_start = lane_start(by_id[source])
        end, d_end = lane_end(by_id[target])
        result.append(lane(ports, source, target, turn_lane(start, d_start, end, d_end, radius),
                           gate, control, axis))
    return result


def cross_lanes(ports, geometry):
    """Carrefour à feux : de chaque arrivée, tout droit, à droite (rayon 1) et à gauche (rayon
    3), arrêt à la ligne d'effet du feu de son axe."""
    order = ['entry', 'east', 'exit', 'west']
    axis_of = {'entry': 0, 'exit': 0, 'east': 1, 'west': 1}
    rules = {}
    for index, source in enumerate(order):
        for turn, radius in ((1, 1.), (2, 0.), (3, 3.)):
            # Le port suivant dans l'ordre entry, east, exit, west est à droite de l'arrivée.
            target = order[(index + turn) % 4]
            rules[(source, target)] = (radius, .8, 'light', axis_of[source])
    return junction_lanes(ports, rules)


def tee_lanes(ports, geometry):
    """Intersection en T : la route principale (entry, exit) a la priorité, la branche est
    marque un stop à sa ligne STOP."""
    gate_main = (geometry['length'] - ROAD_WIDTH) / 2
    gate_stop = geometry['length'] / 2 - (HALF + .45)
    rules = {('entry', 'exit'): (0., gate_main, 'none', None),
             ('exit', 'entry'): (0., gate_main, 'none', None),
             ('entry', 'east'): (1., gate_main, 'none', None),
             ('exit', 'east'): (3., gate_main, 'none', None),
             ('east', 'entry'): (3., gate_stop, 'stop', None),
             ('east', 'exit'): (1., gate_stop, 'stop', None)}
    return junction_lanes(ports, rules)


def roundabout_lanes(ports, geometry):
    """Rond-point : de chaque entrée vers chacune des trois autres sorties, approche, raccord
    en Bézier, anneau parcouru dans le sens trigonométrique vu de dessus (îlot à gauche),
    raccord et sortie ; cédez-le-passage à la ligne d'entrée."""
    half = geometry['length'] / 2
    center = np.array([0., -half])
    by_id = {p[0]: p for p in ports}
    result = []
    for source in by_id:
        start, inward = lane_start(by_id[source])
        u_in = -inward
        theta_in = math.atan2(u_in[1], u_in[0]) - RING_JOIN
        approach = start + inward * (half - 5.)
        ring_in = center + RING_LANE * np.array([math.cos(theta_in), math.sin(theta_in)])
        tangent_in = np.array([math.sin(theta_in), -math.cos(theta_in)])
        for target in by_id:
            if target == source:
                continue
            end, outward = lane_end(by_id[target])
            theta_out = math.atan2(outward[1], outward[0]) + RING_JOIN
            ring_out = center + RING_LANE * np.array([math.cos(theta_out), math.sin(theta_out)])
            tangent_out = np.array([math.sin(theta_out), -math.cos(theta_out)])
            leave = end - outward * (half - 5.)
            points = (sample_line(start, approach)
                      + sample_bezier(approach, approach + inward * .8,
                                      ring_in - tangent_in * .8, ring_in)
                      + sample_arc(center, ring_in, ring_out, -1.)
                      + sample_bezier(ring_out, ring_out + tangent_out * .8,
                                      leave - outward * .8, leave)
                      + sample_line(leave, end) + [end])
            result.append(lane(ports, source, target, points, half - 5.15, 'yield'))
    return result


def crossing_lanes(ports, geometry):
    """Passage à niveau : la route dans les deux sens, arrêt à la ligne devant la barrière."""
    by_id = {p[0]: p for p in ports}
    result = []
    for source, target in (('west', 'east'), ('east', 'west')):
        start, _ = lane_start(by_id[source])
        end, _ = lane_end(by_id[target])
        result.append(lane(ports, source, target, sample_line(start, end) + [end], .9,
                           'crossing'))
    return result


LANES = {'straight': straight_lanes, 'curve': straight_lanes, 'cross': cross_lanes,
         'tee': tee_lanes, 'roundabout': roundabout_lanes, None: crossing_lanes}
"""Constructeur des voies de chaque forme ; None pour le passage à niveau."""


PIECES = ((('road.straight', 'road_straight', straight), ('road.curve', 'road_curve', curve))
          + tuple((f'road.curve_r{studs}', f'road_curve_r{studs}',
                   lambda r=radius, s=steps: curve(r, s)) for studs, radius, steps in RAIL_CURVES)
          + (('road.cross_lights', 'road_cross_lights', cross),
             ('road.tee_stop', 'road_tee_stop', tee),
             ('road.roundabout', 'road_roundabout', roundabout),
             ('rail.level_crossing', 'level_crossing', level_crossing)))
"""Pièces produites : identifiant catalogue, nom de fichier et constructeur."""


def scene_of(name, parts):
    """Assemble la scène d'une pièce, un nœud par matériau, en ombrage plat."""
    scene = tm.Scene()
    triangles = 0
    for role in list(PALETTE) + sorted(r for r in parts if r.startswith('track.')):
        meshes = parts.get(role)
        if not meshes:
            continue
        if role.startswith('track.'):
            # Voie ferrée reprise telle quelle : matériau et ombrage du droit d'origine.
            visual = meshes[0].visual.material
            mesh = tm.util.concatenate(meshes)
            mesh.visual = tm.visual.TextureVisuals(material=visual)
        else:
            mesh = tm.util.concatenate(meshes)
            mesh.visual = tm.visual.TextureVisuals(material=material(role))
            mesh.unmerge_vertices()
        triangles += len(mesh.faces)
        scene.add_geometry(mesh, node_name=f'{name}.{role}', geom_name=f'{name}.{role}')
    return scene, triangles


def inside(polygon, x, z):
    """Indique si un point (X, Z) est dans un polygone simple (règle pair-impair)."""
    result = False
    for k in range(len(polygon)):
        (x0, z0), (x1, z1) = polygon[k], polygon[k - 1]
        if (z0 > z) != (z1 > z) and x < x0 + (z - z0) * (x1 - x0) / (z1 - z0):
            result = not result
    return result


def rounded(value):
    """Arrondit récursivement les réels d'une valeur JSON à six décimales (sans -0.0)."""
    if isinstance(value, float):
        return round(value, 6) + 0.
    if isinstance(value, list):
        return [rounded(v) for v in value]
    if isinstance(value, dict):
        return {k: rounded(v) for k, v in value.items()}
    return value


def entry(piece_id, name, ports, footprint, geometry, extra):
    """Entrée catalogue d'une pièce de route ou d'un passage à niveau."""
    data = {'id': piece_id, 'family': extra.get('family', 'road'), 'name_key': piece_id,
            'pivot': [0, 0],
            'model': f'assets/models/{name}.glb', 'thumbnail': f'assets/thumbnails/{name}.png',
            'geometry': geometry,
            # Ports en pleine précision : les validateurs les comparent à 1e-8 près.
            'ports': [{'id': pid, 'point': [float(x) + 0., float(z) + 0.], 'heading': h}
                      for pid, x, z, h in ports],
            'routes': extra.get('routes', []), 'mobile_nodes': [],
            'footprint': [[round(x, 6) + 0., round(z, 6) + 0.] for x, z in footprint]}
    for field in ('traffic_lights', 'barriers', 'warning_lights', 'lanes'):
        if extra.get(field):
            data[field] = rounded(extra[field])
    return data


def update_catalog(path, entries):
    """Remplace ou ajoute les pièces de route à la fin du catalogue."""
    data = json.loads(path.read_text(encoding='utf-8'))
    ids = {e['id'] for e in entries}
    data['pieces'] = [p for p in data['pieces'] if p['id'] not in ids] + entries
    path.write_text(json.dumps(data, indent=4, ensure_ascii=False) + '\n', encoding='utf-8',
                    newline='\n')


def main():
    """Contrôle et exporte les pièces de route, puis met à jour le catalogue si demandé."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path, help='Dossier de sortie, par exemple assets/models')
    parser.add_argument('--catalog', type=Path,
                        help='Catalogue à mettre à jour (ports, empreintes, géométrie, feux)')
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    entries = []
    for piece_id, name, build in PIECES:
        parts, ports, footprint, geometry, extra = build()
        lamps = [lamp for head in extra.get('traffic_lights', []) for lamp in head['lamps']]
        lamps += extra.get('warning_lights', [])
        lamps += [barrier['pivot'] for barrier in extra.get('barriers', [])]
        scene, triangles = scene_of(name, parts)
        low, high = scene.bounds
        assert abs(low[1]) < 1e-9, f'{name} doit poser au sol'
        assert triangles < TRIANGLE_BUDGET, f'{name} : {triangles} triangles'
        # Le modèle reste dans son empreinte, au retrait près (doublé : aux bouts d'un virage
        # serré, le retrait angulaire mesuré sur l'axe recule moins le bord intérieur).
        margin = 2 * FOOTPRINT_INSET + 1e-6
        xs, zs = [p[0] for p in footprint], [p[1] for p in footprint]
        assert low[0] >= min(xs) - margin and high[0] <= max(xs) + margin, f'{name} hors empreinte'
        assert low[2] >= min(zs) - margin and high[2] <= max(zs) + margin, f'{name} hors empreinte'
        for x, _, z in lamps:
            assert inside(footprint, x, z), f'{name} : lampe ou lisse hors empreinte'
        extra = dict(extra, lanes=LANES[geometry.get('shape')](ports, geometry))
        for item in extra['lanes']:
            check_lane(f"{name} {item['from']} -> {item['to']}", item['points'])
            # Les extrémités sont sur les ports, au bord exact de la pièce.
            for x, z in item['points'][1:-1]:
                assert inside(footprint, x, z), f'{name} : voie hors empreinte'
        scene.export(args.output / f'{name}.glb', include_normals=True)
        print(f'{name} {triangles} triangles ; hauteur {high[1]:.3f} ; '
              f'{len(ports)} ports ; {len(lamps)} lampes et axes de lisse', flush=True)
        entries.append(entry(piece_id, name, ports, footprint, geometry, extra))
    if args.catalog:
        update_catalog(args.catalog, entries)


if __name__ == '__main__':
    main()
