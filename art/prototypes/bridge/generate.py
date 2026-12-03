#!/usr/bin/env python3
"""@file generate.py
@brief Produit l'habillage modulaire du pont (P6.F) : style bois et laiton (travées, extrémité, pile) ou treillis traversant gris (`--style tb`, panneaux courant, d'about, de sortie et seul).

Repère commun aux travées et à l'extrémité : celui du rail habillé (origine au port
d'entrée, sur l'axe de la voie, au dessous des traverses ; voie vers -Z ; X à droite ;
Y vers le haut). Les éléments de pile ont leur origine au bas de l'élément, sur l'axe
de la pile. La règle de composition `compose` donne, pour une hauteur de pile H en
plaques, la liste des éléments empilés et l'altitude de leur base.
"""
import argparse
import importlib.util
import math
import sys
from pathlib import Path

import numpy as np
import trimesh as tm

ROOT = Path(__file__).resolve().parents[3]
"""Racine du dépôt, pour lire le catalogue et les tracés partagés de p203."""

PLATE = .05
"""Hauteur d'une plaque en unités de jeu (3,2 mm)."""
STOREY_PLATES = 40
"""Étage standard en plaques (12,8 cm)."""
MAX_PLATES = 320
"""Hauteur maximale de pile vérifiée : huit étages."""

# --- Section du pont (unités ; u = décalage latéral signé depuis l'axe de la voie) ---
DECK_PLATES = 3
"""Épaisseur du tablier sous les traverses, en plaques : dessous des longerons à -0,15."""
DECK_HALF = .77
"""Demi-largeur du platelage (bois clair), passerelle visible entre traverses et poutres."""
DECK_THICKNESS = .06
"""Épaisseur du platelage, dessus à y = 0 (dessous des traverses)."""
STRINGER_U = .45
"""Décalage latéral de l'axe des deux longerons sous le platelage."""
STRINGER_HALF = .07
"""Demi-largeur des longerons."""
GIRDER_IN = .66
"""Face intérieure des poutres latérales : laisse passer le gabarit en courbe R40."""
GIRDER_OUT = .75
"""Face extérieure des poutres latérales."""
BOTTOM_CHORD = (-.03, .06)
"""Membrure basse (y bas, y haut), posée sur le bord du platelage."""
TOP_CHORD = (.31, .39)
"""Membrure haute (y bas, y haut) : garde-corps bas qui laisse voir le train."""
HANDRAIL = (.39, .405)
"""Main courante laiton sur la membrure haute (y bas, y haut)."""
HANDRAIL_IN = .675
"""Face intérieure de la main courante (plus étroite que la membrure)."""
HANDRAIL_OUT = .735
"""Face extérieure de la main courante."""
CHAMFER = .012
"""Chanfrein des membrures et longerons (arêtes cassées façon jouet en bois)."""
POST_DEPTH = .06
"""Épaisseur d'un montant le long de la voie ; coupé de moitié aux raccords."""
POST_IN = .67
"""Face intérieure des montants et diagonales (légèrement en retrait des membrures)."""
POST_OUT = .74
"""Face extérieure des montants et diagonales."""
DIAGONAL_DEPTH = .065
"""Épaisseur horizontale des diagonales, mesurée le long de la voie."""
PANELS = 4
"""Panneaux de treillis par travée : un montant toutes les 0,5 unité sur un droit."""
GUSSET_HALF = .07
"""Demi-longueur le long de la voie des goussets laiton aux nœuds."""
GUSSET_THICKNESS = .008
"""Épaisseur des goussets, collés à la face extérieure des poutres."""
BOLT_RADIUS = .013
"""Rayon circonscrit des têtes de boulons carrées (façon boulon de charpente)."""
BOLT_PROTRUSION = .01
"""Saillie des têtes de boulons hors des goussets."""
BOLT_STEP = .04
"""Distance des boulons au nœud, de part et d'autre, le long de la voie."""
CURVE_STEP_DEG = 4.5
"""Pas angulaire maximal des extrusions en courbe."""

# --- Extrémité ---
END_POST_DEPTH = .07
"""Épaisseur du montant d'about hors de la travée (complète le demi-montant)."""
END_POST_TOP = .45
"""Haut du montant d'about, sous son capuchon laiton."""
END_CAP = (.45, .475)
"""Capuchon laiton du montant d'about (y bas, y haut)."""
END_WING = .28
"""Longueur de l'aile d'about et du sommier, hors du pont, le long de la voie."""
SILL_HALF = .77
"""Demi-largeur du sommier d'about (égale au platelage)."""

# --- Pile ---
PIER_HALF_X = .72
"""Demi-largeur du fût de pile (perpendiculaire à la voie)."""
PIER_HALF_Z = .2
"""Demi-profondeur du fût de pile (le long de la voie)."""
CAP_HALF_X = .80
"""Demi-largeur du chapiteau, qui porte poutres, tablier et sommier."""
CAP_HALF_Z = .28
"""Demi-profondeur du chapiteau."""
FOOT_HALF_X = .84
"""Demi-largeur du pied : empreinte au sol en X."""
FOOT_HALF_Z = .32
"""Demi-profondeur du pied : empreinte au sol en Z."""
PIER_PLATES = {
    'bridge_pier_foot': 4, 'bridge_pier_storey': STOREY_PLATES, 'bridge_pier_element': 4,
    'bridge_pier_shim': 1, 'bridge_pier_cap': 4,
}
"""Hauteur de chaque élément de pile en plaques, clé = nom du GLB sans extension."""
MIN_PIER_PLATES = PIER_PLATES['bridge_pier_foot'] + PIER_PLATES['bridge_pier_cap']
"""Hauteur minimale d'une pile (pied et chapiteau jointifs)."""

SPAN_BUDGET = 1500
"""Budget indicatif de triangles par travée."""
PART_BUDGET = 600
"""Budget indicatif de triangles par extrémité ou élément de pile."""
VEHICLE_MARGIN = .05
"""Marge latérale minimale exigée entre le gabarit balayé des véhicules et les poutres."""

# Palette commune avec les supports P6.E : (couleur, métal, rugosité).
PALETTE = {
    'wood': ('#c9a27e', .0, .7), 'wood_dark': ('#a8784f', .0, .7),
    'brass': ('#d9a957', .8, .35), 'brass_dark': ('#a87a3e', .8, .45),
    'plastic_dark': ('#595d60', .0, .45), 'plastic_light': ('#a0a5a9', .0, .45),
    'plastic_hole': ('#383b3e', .0, .6),
}
"""Matières PBR partagées avec les supports, nommées comme dans les GLB (bois et laiton, puis plastique du style tb)."""

# --- Style tb : pont à treillis traversant gris (poutres plus hautes que le train) ---
STYLES = ('wood', 'tb')
"""Styles disponibles : `wood` (bois et laiton, `bridge_*`) et `tb` (treillis traversant gris, `bridge_tb_*`)."""
CURVE_PIECES = ('rail.curve_r40', 'rail.curve_r56', 'rail.curve_r72', 'rail.curve_r88', 'rail.curve_r104',
                'rail.curve_r120')
"""Courbes du catalogue habillées d'une travée, de la plus serrée à la plus large.

La R32 n'en a pas : le gabarit balayé des véhicules y laisse moins de VEHICLE_MARGIN
entre les poutres (0,004 unité en bois, 0,014 en treillis)."""
TB_MEMBER = .125
"""Largeur d'un profilé tb façon poutre Technic (1 stud) : membrures, montants, diagonales."""
TB_GIRDER_OUT = .785
"""Face extérieure des membrures tb (face intérieure à GIRDER_IN, comme le style bois)."""
TB_POST_IN = .67
"""Face intérieure des montants et diagonales tb (en retrait de 0,01 des membrures)."""
TB_POST_OUT = .775
"""Face extérieure des montants et diagonales tb."""
TB_BOTTOM_CHORD = (-.05, .075)
"""Membrure basse tb (y bas, y haut), au niveau du tablier, à côté des traverses."""
TB_TOP_CHORD = (2.07, 2.195)
"""Membrure haute tb (y bas, y haut) : dessous à 1,97 unité (126 mm) au-dessus du haut du rail."""
TB_TOP_STRUT = (2.07, 2.18)
"""Traverses hautes entre les membrures (y bas, y haut) : leur dessous fixe le gabarit vertical."""
TB_TOP_BRACE = (2.085, 2.165)
"""Croix de Saint-André du contreventement supérieur (y bas, y haut)."""
TB_BRACE_WIDTH = .08
"""Largeur des barres de la croix de Saint-André, perpendiculairement à la barre."""
TB_SINGLE_INSET = .5
"""Pont d'un seul rail : distance le long de la voie entre un port et la tête du montant incliné."""
TB_SHOE_LENGTH = .2
"""Longueur des appuis gris clair sous les pieds des montants inclinés, depuis le port d'about."""
TB_HOLE_PITCH = .125
"""Pas des pastilles qui suggèrent les trous des profilés (1 stud)."""
TB_HOLE_HALF = .022
"""Demi-côté d'une pastille de trou."""
TB_HOLE_PROTRUSION = .004
"""Saillie de la pointe d'une pastille hors de la face du profilé."""
TB_SPAN_BUDGET = 2500
"""Budget indicatif de triangles par panneau de treillis tb."""
TB_VERTICAL_MARGIN = .3
"""Marge verticale minimale exigée entre le haut des véhicules et le contreventement supérieur."""
RAIL_TOP = .1
"""Haut du rail dans le repère du rail habillé (dessus des champignons)."""
TB_PIER_BEVEL = .01
"""Chanfrein supérieur des assises de pile tb, qui dessine le joint de chaque assise."""

def load_p203():
    """Charge le générateur de rails p203 pour réutiliser ses tracés sans les copier.

    @return Module p203 (fonctions `straight`, `curve`, `frame`, `port`).
    """
    folder = ROOT / 'art/prototypes/p203'
    sys.path.insert(0, str(folder))
    spec = importlib.util.spec_from_file_location('tinytracks_p203_generate', folder / 'generate.py')
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


P203 = load_p203()
"""Générateur de rails partagé : la travée suit exactement le tracé du rail habillé."""


def color_rgba(color):
    """Convertit une couleur hexadécimale en RGBA normalisé."""
    return [int(color[i:i + 2], 16) / 255 for i in (1, 3, 5)] + [1.]


def basis(path, s):
    """Retourne le point d'axe, la normale latérale (+u) et la tangente (sens -Z au départ)."""
    p, t = P203.frame(path, s)
    return p, np.array([math.cos(t), 0., math.sin(t)]), np.array([math.sin(t), 0., -math.cos(t)])


def at(path, s, u, y):
    """Place un point de coordonnées (station s, décalage latéral u, hauteur y)."""
    p, n, _ = basis(path, s)
    return p + n * u + np.array([0., y, 0.])


def steps_for(path, s0, s1):
    """Nombre de segments d'une extrusion : un sur un droit, un par 4,5° en courbe."""
    turn = abs(P203.frame(path, s1)[1] - P203.frame(path, s0)[1])
    return max(1, math.ceil(turn / math.radians(CURVE_STEP_DEG) - 1e-9))


def chamfered(u0, u1, y0, y1, c=CHAMFER):
    """Retourne une section rectangulaire convexe (u, y) aux quatre arêtes chanfreinées."""
    c = min(c, (u1 - u0) * .3, (y1 - y0) * .3)
    return [(u0 + c, y0), (u1 - c, y0), (u1, y0 + c), (u1, y1 - c),
            (u1 - c, y1), (u0 + c, y1), (u0, y1 - c), (u0, y0 + c)]


def rect(u0, u1, y0, y1):
    """Retourne une section rectangulaire convexe (u, y) à arêtes vives."""
    return [(u0, y0), (u1, y0), (u1, y1), (u0, y1)]


def sweep(path, s0, s1, section):
    """Extrude une section convexe le long du tracé entre deux stations.

    Les faces d'extrémité sont planes et perpendiculaires à la tangente : aux ports,
    elles tombent exactement dans le plan du raccord, sans débord ni retrait.
    """
    steps = steps_for(path, s0, s1)
    rings = [[at(path, s, u, y) for u, y in section] for s in np.linspace(s0, s1, steps + 1)]
    count = len(section)
    faces = []
    for i in range(steps):
        for j in range(count):
            a = i * count + j
            b = i * count + (j + 1) % count
            faces.extend([[a, b, b + count], [a, b + count, a + count]])
    last = steps * count
    for j in range(1, count - 1):
        faces.extend([[0, j + 1, j], [last, last + j, last + j + 1]])
    mesh = tm.Trimesh(vertices=np.array(rings).reshape(-1, 3), faces=faces, process=False)
    mesh.fix_normals()
    assert mesh.is_watertight and mesh.is_winding_consistent and mesh.volume > 0
    return mesh


def hull(points):
    """Enveloppe convexe étanche d'un nuage de points."""
    mesh = tm.convex.convex_hull(np.array(points))
    assert mesh.is_watertight and mesh.volume > 0
    return mesh


def bolt(path, s, y, side, face):
    """Tête de boulon carrée d'axe latéral, posée sur la face extérieure `face`.

    `side` vaut ±1 (poutre droite ou gauche) ; la tête, bombée en tronc de pyramide,
    pénètre de 0,003 dans le gousset.
    """
    points = []
    for depth, scale in ((-.003, 1.), (BOLT_PROTRUSION, .75)):
        for k in range(4):
            angle = math.pi / 4 + k * math.pi / 2
            ds = scale * BOLT_RADIUS * math.cos(angle)
            dy = scale * BOLT_RADIUS * math.sin(angle)
            points.append(at(path, s + ds, side * (face + depth), y + dy))
    return hull(points)


class Parts:
    """Regroupe les maillages par matière et garde la trace des montants pour les contrôles."""

    def __init__(self):
        """Initialise un ensemble vide."""
        self.meshes = {}
        self.posts = []

    def add(self, role, mesh):
        """Ajoute un maillage étanche dans le groupe de sa matière."""
        assert role in PALETTE
        self.meshes.setdefault(role, []).append(mesh)

    def scene(self):
        """Assemble une scène GLB à un nœud par matière, triée pour un export reproductible."""
        scene = tm.Scene()
        for role in sorted(self.meshes):
            mesh = tm.util.concatenate(self.meshes[role])
            color, metal, rough = PALETTE[role]
            mesh.visual = tm.visual.TextureVisuals(material=tm.visual.material.PBRMaterial(
                name=role, baseColorFactor=color_rgba(color), metallicFactor=metal,
                roughnessFactor=rough))
            scene.add_geometry(mesh, node_name=role, geom_name=role)
        return scene


def side_section(side, u0, u1, y0, y1, chamfer=True):
    """Section d'une poutre du côté `side` (±1), décalages u0 < u1 comptés vers l'extérieur."""
    lo, hi = (u0, u1) if side > 0 else (-u1, -u0)
    return chamfered(lo, hi, y0, y1) if chamfer else rect(lo, hi, y0, y1)


def span(path, length):
    """Construit une travée habillant un rail de longueur développée `length`.

    Éléments continus (platelage, longerons, membrures, main courante) : extrudés
    exactement de la station 0 à `length`, coupés dans les plans des ports. Montants,
    goussets : répartis à chaque nœud (PANELS panneaux), ceux des deux ports n'en sont
    que la moitié intérieure ; deux travées raccordées forment un seul montant entier.
    Diagonales en V (Warren) : la première part du bas au port d'entrée, le motif est
    symétrique, donc deux travées raccordées forment un V continu au nœud commun.
    """
    m = Parts()
    deck_top = 0.
    m.add('wood', sweep(path, 0., length, rect(-DECK_HALF, DECK_HALF, deck_top - DECK_THICKNESS, deck_top)))
    bottom = -DECK_PLATES * PLATE
    for sign in (-1, 1):
        u = sign * STRINGER_U
        m.add('wood_dark', sweep(path, 0., length, rect(u - STRINGER_HALF, u + STRINGER_HALF,
                                                             bottom, deck_top - DECK_THICKNESS + .002)))
    pitch = length / PANELS
    nodes = [k * pitch for k in range(PANELS + 1)]
    for side in (-1, 1):
        m.add('wood', sweep(path, 0., length, side_section(side, GIRDER_IN, GIRDER_OUT, *BOTTOM_CHORD)))
        m.add('wood', sweep(path, 0., length, side_section(side, GIRDER_IN, GIRDER_OUT, *TOP_CHORD)))
        m.add('brass', sweep(path, 0., length, side_section(side, HANDRAIL_IN, HANDRAIL_OUT, *HANDRAIL, False)))
        for k, s in enumerate(nodes):
            s0 = max(0., s - POST_DEPTH / 2)
            s1 = min(length, s + POST_DEPTH / 2)
            post = sweep(path, s0, s1, side_section(side, POST_IN, POST_OUT,
                                                    BOTTOM_CHORD[1] - .01, TOP_CHORD[0] + .01, False))
            m.add('wood_dark', post)
            m.posts.append((side, s0, s1))
            for y0, y1 in ((BOTTOM_CHORD[0] + .01, BOTTOM_CHORD[1] + .035),
                           (TOP_CHORD[0] - .035, TOP_CHORD[1] - .01)):
                g0 = max(0., s - GUSSET_HALF)
                g1 = min(length, s + GUSSET_HALF)
                m.add('brass', sweep(path, g0, g1, side_section(
                    side, GIRDER_OUT - .002, GIRDER_OUT + GUSSET_THICKNESS, y0, y1, False)))
                for ds in (-BOLT_STEP, BOLT_STEP):
                    if 0. < s + ds < length:
                        m.add('brass_dark', bolt(path, s + ds, (y0 + y1) / 2, side,
                                                 GIRDER_OUT + GUSSET_THICKNESS))
        # Diagonales : panneau pair du bas vers le haut, panneau impair du haut vers le bas.
        lo = BOTTOM_CHORD[1] - .005
        hi = TOP_CHORD[0] + .005
        for k in range(PANELS):
            a, b = nodes[k], nodes[k + 1]
            ya, yb = (lo, hi) if k % 2 == 0 else (hi, lo)
            points = []
            for u in (POST_IN, POST_OUT):
                for s, y in ((a, ya), (a + DIAGONAL_DEPTH, ya), (b - DIAGONAL_DEPTH, yb), (b, yb)):
                    points.append(at(path, s, side * u, y))
            m.add('wood_dark', hull(points))
    return m


def bridge_end():
    """Construit l'extrémité, hors du pont, dans le repère du port d'entrée (pont vers -Z).

    Stations négatives (z > 0) : montant d'about qui complète le demi-montant de la
    travée, capuchon laiton, aile d'about inclinée et sommier sous la pièce voisine,
    dessus du sommier à y = 0 et dessous à -DECK_PLATES plaques comme le tablier.
    """
    path = P203.straight
    m = Parts()
    bottom = -DECK_PLATES * PLATE
    m.add('wood_dark', sweep(path, -END_WING, 0., chamfered(-SILL_HALF, SILL_HALF, bottom, 0.)))
    # Plaque laiton sur la face d'about du sommier.
    m.add('brass', sweep(path, -END_WING - .008, -END_WING + .002, rect(-.3, .3, bottom + .03, -.03)))
    for side in (-1, 1):
        m.add('wood', sweep(path, -END_POST_DEPTH, 0., side_section(
            side, GIRDER_IN - .005, GIRDER_OUT + .005, BOTTOM_CHORD[0], END_POST_TOP)))
        m.add('brass', sweep(path, -END_POST_DEPTH - .01, .0, side_section(
            side, GIRDER_IN - .015, GIRDER_OUT + .015, *END_CAP)))
        m.add('brass', sweep(path, -END_POST_DEPTH + .022, -.022, side_section(
            side, GIRDER_IN + .01, GIRDER_OUT - .01, END_CAP[1] - .002, END_CAP[1] + .02)))
        points = []
        for u in (POST_IN, POST_OUT):
            for s, y in ((-END_POST_DEPTH + .002, BOTTOM_CHORD[0]), (-END_POST_DEPTH + .002, TOP_CHORD[0]),
                         (-END_WING, BOTTOM_CHORD[0]), (-END_WING, BOTTOM_CHORD[1])):
                points.append(at(path, s, side * u, y))
        m.add('wood_dark', hull(points))
        for y in ((BOTTOM_CHORD[0] + BOTTOM_CHORD[1]) / 2, (TOP_CHORD[0] + TOP_CHORD[1]) / 2):
            m.add('brass_dark', bolt(path, -END_POST_DEPTH / 2, y, side, GIRDER_OUT + .005))
    return m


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
    mesh = hull(points)
    mesh.apply_translation(center)
    return mesh


def pier_element(name):
    """Construit un élément de pile, origine au bas de l'élément sur l'axe de la pile."""
    h = PIER_PLATES[name] * PLATE
    m = Parts()
    if name == 'bridge_pier_foot':
        m.add('wood_dark', block((0., .05, 0.), (FOOT_HALF_X, .05, FOOT_HALF_Z), .02))
        m.add('brass', block((0., .11, 0.), (PIER_HALF_X + .025, .01, PIER_HALF_Z + .025), .005))
        m.add('wood', block((0., (.1 + h) / 2, 0.), (PIER_HALF_X, (h - .1) / 2, PIER_HALF_Z), .006))
    elif name in ('bridge_pier_element', 'bridge_pier_shim'):
        m.add('wood', block((0., h / 2, 0.), (PIER_HALF_X, h / 2, PIER_HALF_Z), .006))
    elif name == 'bridge_pier_storey':
        # Dix assises de 4 plaques, identiques aux éléments : un fût mixte reste régulier.
        course = PIER_PLATES['bridge_pier_element'] * PLATE
        for k in range(STOREY_PLATES // PIER_PLATES['bridge_pier_element']):
            m.add('wood', block((0., (k + .5) * course, 0.), (PIER_HALF_X, course / 2, PIER_HALF_Z), .006))
        # Bandeau laiton en haut de chaque étage (dessus à 4 + 40k plaques depuis le sol).
        m.add('brass', block((0., h - .025, 0.), (PIER_HALF_X + .012, .015, PIER_HALF_Z + .012), .005))
    elif name == 'bridge_pier_cap':
        m.add('wood', block((0., .04, 0.), (PIER_HALF_X, .04, PIER_HALF_Z), .006))
        m.add('brass', block((0., .085, 0.), (PIER_HALF_X + .03, .015, PIER_HALF_Z + .03), .005))
        m.add('wood_dark', block((0., .15, 0.), (CAP_HALF_X, .05, CAP_HALF_Z), .02))
        for x in (-.55, 0., .55):
            for z in (-1, 1):
                m.add('brass_dark', block((x, .15, z * (CAP_HALF_Z + .004)), (.014, .014, .006), .003))
    else:
        raise ValueError(name)
    return m


class TrussBuilder:
    """Place les membres d'un panneau de treillis tb dans le repère du rail habillé.

    `flip` retourne la station (s -> length - s) : la variante `_exit` est ainsi la
    variante `_end` construite depuis l'autre port, sur le même tracé et dans la même
    pose que le rail (droit comme courbe).
    """

    def __init__(self, path, length, flip):
        """Initialise un panneau vide sur le tracé `path` de longueur développée `length`."""
        self.path = path
        self.length = length
        self.flip = flip
        self.parts = Parts()

    def s(self, station):
        """Station réelle d'une station exprimée depuis le port d'about."""
        return self.length - station if self.flip else station

    def at(self, station, u, y):
        """Point (station depuis le port d'about, décalage latéral u, hauteur y)."""
        return at(self.path, self.s(station), u, y)

    def sweep(self, role, s0, s1, section):
        """Extrude une section entre deux stations (dans l'ordre du tracé réel)."""
        a, b = sorted((self.s(s0), self.s(s1)))
        self.parts.add(role, sweep(self.path, a, b, section))

    def quad(self, role, side, bottom, top, u0=TB_POST_IN, u1=TB_POST_OUT):
        """Membre oblique du plan d'une poutre : arête basse et arête haute horizontales.

        `bottom` et `top` valent (station début, station fin, hauteur) ; les arêtes ont la
        même longueur, le membre est donc un parallélogramme de largeur constante. En
        courbe, il est découpé en tronçons de 4,5° au plus qui suivent l'arc : un membre
        rectiligne d'un bout à l'autre rentrerait vers la voie (flèche intérieure).
        """
        (b0, b1, yb), (t0, t1, yt) = bottom, top
        steps = steps_for(self.path, self.s(min(b0, t0)), self.s(max(b1, t1)))
        for k in range(steps):
            points = []
            for f in (k / steps, (k + 1) / steps):
                for s_low, s_high in ((b0, t0), (b1, t1)):
                    for u in (u0, u1):
                        points.append(self.at(s_low + (s_high - s_low) * f, side * u, yb + (yt - yb) * f))
            self.parts.add(role, hull(points))

    def pad(self, side, station, y, outer, half=None):
        """Pastille sombre en pyramide basse qui suggère un trou de profilé Technic.

        `outer` choisit la face extérieure (TB_POST_OUT ou face donnée) ; `half` vaut
        None pour une pastille entière, ou ±1 pour la demi-pastille d'un demi-montant
        de port, coupée dans le plan du port et tournée vers l'intérieur de la pièce.
        """
        face, direction = outer
        h = TB_HOLE_HALF
        lo, hi = (-h, h) if half is None else ((0., h) if half > 0 else (-h, 0.))
        points = [self.at(station + ds, side * (face - direction * .003), y + dy)
                  for ds in (lo, hi) for dy in (-h, h)]
        points.append(self.at(station, side * (face + direction * TB_HOLE_PROTRUSION), y))
        self.parts.add('plastic_hole', hull(points))

    def pads_along(self, side, start, end, face, spacing=TB_HOLE_PITCH, margin=.07):
        """Pastilles régulières sur l'axe d'un membre de (s, y) `start` à (s, y) `end`."""
        (s0, y0), (s1, y1) = start, end
        length = math.hypot(s1 - s0, y1 - y0)
        count = max(1, int((length - 2 * margin) / spacing) + 1)
        used = (count - 1) * spacing
        for k in range(count):
            t = (length - used) / 2 / length + k * spacing / length
            self.pad(side, s0 + (s1 - s0) * t, y0 + (y1 - y0) * t, face)


def chord_pads(builder, side, s0, s1, y, face):
    """Pastilles d'une membrure entre deux stations, au pas TB_HOLE_PITCH, jamais sur un port."""
    count = max(1, round((s1 - s0) / TB_HOLE_PITCH))
    pitch = (s1 - s0) / count
    for k in range(count):
        builder.pad(side, s0 + (k + .5) * pitch, y, face)


def truss_panel(path, length, entry, exit_):
    """Construit un panneau de pont à treillis traversant (style tb) habillant un rail.

    Repère du rail habillé (origine au port d'entrée, y = 0 au dessous des traverses).
    `entry` et `exit_` indiquent si le port d'entrée ou de sortie est un about du pont :
    - (False, False) : panneau courant `bridge_tb_span*`, rectangulaire, demi-montants
      aux deux ports, V de diagonales, membrure haute continue et croix de Saint-André ;
    - (True, False) : panneau d'about `*_end`, montant incliné depuis le port d'entrée,
      demi-montant au port de sortie ; (False, True) : `*_exit`, son symétrique ;
    - (True, True) : pont d'un seul rail `*_single`, deux montants inclinés.
    Les éléments continus (tablier, longerons, membrures) sont coupés dans les plans des
    ports ; les diagonales et montants inclinés restent à l'intérieur de la pièce.
    """
    if entry and exit_:
        return truss_single(path, length)
    b = TrussBuilder(path, length, exit_ and not entry)
    about = entry or exit_
    m = b.parts
    ph = TB_MEMBER / 2
    lo_y = TB_BOTTOM_CHORD[1] - .01
    hi_y = TB_TOP_CHORD[0] + .01
    mid = length / 2
    truss_deck(b, [] if about else [0.], [length])
    top_start = 0.
    for side in (-1, 1):
        b.sweep('plastic_dark', 0., length, side_section(side, GIRDER_IN, TB_GIRDER_OUT, *TB_BOTTOM_CHORD))
        chord_pads(b, side, 0., length, sum(TB_BOTTOM_CHORD) / 2, (TB_GIRDER_OUT, 1))
        ports = [length] if about else [0., length]
        for port in ports:
            # Demi-montant de port : deux pièces raccordées forment un montant entier.
            inward = 1 if port == 0. else -1
            s0, s1 = sorted((port, port + inward * ph))
            b.sweep('plastic_dark', s0, s1, side_section(side, TB_POST_IN, TB_POST_OUT, lo_y, hi_y, False))
            m.posts.append((side,) + tuple(sorted((b.s(s0), b.s(s1)))))
            for y in hole_heights(lo_y, hi_y):
                b.pad(side, port, y, (TB_POST_OUT, 1), inward)
        # Bras du V côté sortie : du nœud haut du port de sortie au nœud bas du milieu.
        wh = diagonal_run(mid - ph, TB_TOP_CHORD[0] - TB_BOTTOM_CHORD[1])
        b.quad('plastic_dark', side, (mid - wh / 2, mid + wh / 2, lo_y), (length - ph - wh, length - ph, hi_y))
        b.pads_along(side, (mid, lo_y), (length - ph - wh / 2, hi_y), (TB_POST_OUT, 1))
        if about:
            # Montant d'about incliné : pied au port d'entrée, tête au nœud haut de sortie.
            top_y = TB_TOP_CHORD[1]
            foot_y = TB_BOTTOM_CHORD[0]
            we = diagonal_run(length - ph, top_y - foot_y)
            b.quad('plastic_dark', side, (0., we, foot_y), (length - ph - we, length - ph, top_y))
            # Pastilles sur l'axe du montant, hors des membrures qu'il traverse.
            b.pads_along(side, (we / 2, foot_y), (length - ph - we / 2, top_y), (TB_POST_OUT, 1), margin=.2)
            top_start = length - ph - we
            # Suspente du milieu, du nœud bas jusque sous le montant incliné.
            slope = (top_y - foot_y) / (length - ph - we)
            meet = foot_y + (mid + ph - we) * slope
            b.sweep('plastic_dark', mid - ph, mid + ph, side_section(
                side, TB_POST_IN, TB_POST_OUT, lo_y, meet, False))
            for y in hole_heights(lo_y, meet - TB_MEMBER):
                b.pad(side, mid, y, (TB_POST_OUT, 1))
            # Appui gris clair sous le pied du montant incliné, sur le chapiteau de pile.
            b.sweep('plastic_light', 0., TB_SHOE_LENGTH, side_section(
                side, GIRDER_IN, TB_GIRDER_OUT, -DECK_PLATES * PLATE, TB_BOTTOM_CHORD[0] + .002, False))
        else:
            b.quad('plastic_dark', side, (mid - wh / 2, mid + wh / 2, lo_y), (ph, ph + wh, hi_y))
            b.pads_along(side, (mid, lo_y), (ph + wh / 2, hi_y), (TB_POST_OUT, 1))
        b.sweep('plastic_dark', top_start, length, side_section(side, GIRDER_IN, TB_GIRDER_OUT, *TB_TOP_CHORD))
        chord_pads(b, side, top_start, length, sum(TB_TOP_CHORD) / 2, (TB_GIRDER_OUT, 1))
    # Contreventement supérieur : traverse à chaque nœud haut, croix dans le panneau courant.
    for port in ([length] if about else [0., length]):
        s0, s1 = sorted((port, port + (ph if port == 0. else -ph)))
        b.sweep('plastic_dark', s0, s1, rect(-GIRDER_IN - .01, GIRDER_IN + .01, *TB_TOP_STRUT))
    if not about:
        top_cross(b, ph, length - ph)
    return m


def truss_single(path, length):
    """Pont d'un seul rail (`*_single`) : trapèze à deux montants inclinés.

    Membrure haute de TB_SINGLE_INSET à length - TB_SINGLE_INSET, montant vertical sous
    chaque bout, V de diagonales vers le nœud bas du milieu et croix de Saint-André.
    """
    b = TrussBuilder(path, length, False)
    m = b.parts
    ph = TB_MEMBER / 2
    lo_y = TB_BOTTOM_CHORD[1] - .01
    hi_y = TB_TOP_CHORD[0] + .01
    mid = length / 2
    a = TB_SINGLE_INSET
    truss_deck(b, [], [])
    top_y = TB_TOP_CHORD[1]
    foot_y = TB_BOTTOM_CHORD[0]
    we = diagonal_run(a, top_y - foot_y)
    for side in (-1, 1):
        b.sweep('plastic_dark', 0., length, side_section(side, GIRDER_IN, TB_GIRDER_OUT, *TB_BOTTOM_CHORD))
        chord_pads(b, side, 0., length, sum(TB_BOTTOM_CHORD) / 2, (TB_GIRDER_OUT, 1))
        b.sweep('plastic_dark', a - we / 2, length - a + we / 2,
                side_section(side, GIRDER_IN, TB_GIRDER_OUT, *TB_TOP_CHORD))
        chord_pads(b, side, a - we / 2, length - a + we / 2, sum(TB_TOP_CHORD) / 2, (TB_GIRDER_OUT, 1))
        wh = diagonal_run(mid - a, TB_TOP_CHORD[0] - TB_BOTTOM_CHORD[1])
        for node, inward in ((a, 1), (length - a, -1)):
            b.sweep('plastic_dark', node - ph, node + ph, side_section(side, TB_POST_IN, TB_POST_OUT, lo_y, hi_y, False))
            for y in hole_heights(lo_y, hi_y):
                b.pad(side, node, y, (TB_POST_OUT, 1))
            foot = 0. if inward > 0 else length
            b.quad('plastic_dark', side, tuple(sorted((foot, foot + inward * we))) + (foot_y,),
                   tuple(sorted((node + inward * we / 2, node - inward * we / 2))) + (top_y,))
            b.pads_along(side, (foot + inward * we / 2, foot_y), (node, top_y), (TB_POST_OUT, 1), margin=.2)
            b.quad('plastic_dark', side, (mid - wh / 2, mid + wh / 2, lo_y),
                   tuple(sorted((node + inward * ph, node + inward * (ph + wh)))) + (hi_y,))
            b.pads_along(side, (mid, lo_y), (node + inward * (ph + wh / 2), hi_y), (TB_POST_OUT, 1))
        for foot in (0., length):
            inward = 1 if foot == 0. else -1
            b.sweep('plastic_light', *sorted((foot, foot + inward * TB_SHOE_LENGTH)), side_section(
                side, GIRDER_IN, TB_GIRDER_OUT, -DECK_PLATES * PLATE, TB_BOTTOM_CHORD[0] + .002, False))
    for node in (a, length - a):
        b.sweep('plastic_dark', node - ph, node + ph, rect(-GIRDER_IN - .01, GIRDER_IN + .01, *TB_TOP_STRUT))
    top_cross(b, a + ph, length - a - ph)
    return m


def diagonal_run(span_length, rise):
    """Longueur horizontale d'un membre oblique de largeur TB_MEMBER (mesurée perpendiculairement).

    Pour une pente rise / span_length, l'arête horizontale vaut TB_MEMBER / sin(angle).
    """
    return TB_MEMBER * math.hypot(span_length, rise) / rise


def hole_heights(y0, y1):
    """Hauteurs des pastilles d'un montant vertical, au pas TB_HOLE_PITCH, centrées."""
    count = max(1, int((y1 - y0 - .1) / TB_HOLE_PITCH) + 1)
    first = (y0 + y1) / 2 - (count - 1) * TB_HOLE_PITCH / 2
    return [first + k * TB_HOLE_PITCH for k in range(count)]


def truss_deck(b, half_nodes_start, half_nodes_end):
    """Tablier tb : plaque de platelage, deux longerons et entretoises sous la voie.

    Les entretoises sont coupées de moitié aux ports de raccord (stations listées),
    entières au milieu du panneau ; aucune n'est posée sur un port d'about.
    """
    length = b.length
    bottom = -DECK_PLATES * PLATE
    b.sweep('plastic_dark', 0., length, rect(-GIRDER_IN - .04, GIRDER_IN + .04, -DECK_THICKNESS, 0.))
    for sign in (-1, 1):
        u = sign * STRINGER_U
        b.sweep('plastic_dark', 0., length, rect(u - STRINGER_HALF, u + STRINGER_HALF, bottom, -DECK_THICKNESS + .002))
    ph = TB_MEMBER / 2
    spans = [(port, port + ph) for port in half_nodes_start] + [(port - ph, port) for port in half_nodes_end]
    spans.append((length / 2 - ph, length / 2 + ph))
    for s0, s1 in spans:
        b.sweep('plastic_dark', s0, s1, rect(-TB_GIRDER_OUT + .01, TB_GIRDER_OUT - .01, bottom, -DECK_THICKNESS + .002))


def top_cross(b, s0, s1):
    """Croix de Saint-André entre les deux membrures hautes, de la station s0 à s1."""
    run = TB_BRACE_WIDTH * math.hypot(s1 - s0, 2 * GIRDER_IN) / (2 * GIRDER_IN)
    y0, y1 = TB_TOP_BRACE
    for sign in (-1, 1):
        points = []
        for y in (y0, y1):
            points += [b.at(s0, -sign * (GIRDER_IN + .01), y), b.at(s0 + run, -sign * (GIRDER_IN + .01), y),
                       b.at(s1 - run, sign * (GIRDER_IN + .01), y), b.at(s1, sign * (GIRDER_IN + .01), y)]
        b.parts.add('plastic_dark', hull(points))


def course_block(center, half, bevel):
    """Construit une assise de pile tb : pavé dont seule l'arête supérieure est chanfreinée.

    Le chanfrein éclairé dessine le joint avec l'assise suivante ; 20 triangles.
    """
    a, b, c = half
    points = []
    for sx in (-1, 1):
        for sz in (-1, 1):
            points += [(sx * a, -b, sz * c), (sx * a, b - bevel, sz * c), (sx * (a - bevel), b, sz * (c - bevel))]
    mesh = hull(points)
    mesh.apply_translation(center)
    return mesh


def pier_element_tb(name):
    """Construit un élément de pile du style tb : mêmes hauteurs, origine et empreinte que `pier_element`.

    Fût en assises de 4 plaques (une par élément, dix par étage), pied en plaques
    superposées, chapiteau élargi sur un bandeau gris clair.
    """
    h = PIER_PLATES[name] * PLATE
    m = Parts()
    course = PIER_PLATES['bridge_pier_element'] * PLATE
    if name == 'bridge_pier_foot':
        m.add('plastic_dark', block((0., .025, 0.), (FOOT_HALF_X, .025, FOOT_HALF_Z), .006))
        m.add('plastic_dark', block((0., .075, 0.), (FOOT_HALF_X - .05, .025, FOOT_HALF_Z - .05), .006))
        m.add('plastic_dark', course_block((0., (.1 + h) / 2, 0.), (PIER_HALF_X, (h - .1) / 2, PIER_HALF_Z), TB_PIER_BEVEL))
    elif name in ('bridge_pier_element', 'bridge_pier_shim'):
        m.add('plastic_dark', course_block((0., h / 2, 0.), (PIER_HALF_X, h / 2, PIER_HALF_Z), TB_PIER_BEVEL))
    elif name == 'bridge_pier_storey':
        for k in range(STOREY_PLATES // PIER_PLATES['bridge_pier_element']):
            m.add('plastic_dark', course_block((0., (k + .5) * course, 0.), (PIER_HALF_X, course / 2, PIER_HALF_Z),
                                               TB_PIER_BEVEL))
        # Bandeau gris clair en haut de chaque étage (dessus à 4 + 40k plaques depuis le sol).
        m.add('plastic_light', block((0., h - .025, 0.), (PIER_HALF_X + .012, .015, PIER_HALF_Z + .012), .004))
    elif name == 'bridge_pier_cap':
        m.add('plastic_dark', course_block((0., .04, 0.), (PIER_HALF_X, .04, PIER_HALF_Z), TB_PIER_BEVEL))
        m.add('plastic_light', block((0., .085, 0.), (PIER_HALF_X + .03, .015, PIER_HALF_Z + .03), .004))
        m.add('plastic_dark', block((0., .15, 0.), (CAP_HALF_X, .05, CAP_HALF_Z), .008))
    else:
        raise ValueError(name)
    return m


def output_name(name, style):
    """Retourne le nom du GLB d'un élément : `bridge_tb_*` pour le style tb, inchangé sinon."""
    return name.replace('bridge_', 'bridge_tb_', 1) if style == 'tb' else name


def compose(height):
    """Retourne la pile d'éléments d'une pile de `height` plaques.

    Règle déterministe, à reprendre à l'identique en C++ :
    - H < 8 : aucune pile possible (pont refusé à cette altitude) ;
    - H >= 8 : pied (4 plaques) à la base 0, puis R = H - 8 plaques de fût :
      R // 40 éléments d'étage, puis (R % 40) // 4 éléments de 4 plaques, puis
      R % 4 cales d'une plaque, empilés dans cet ordre, puis le chapiteau (4 plaques)
      à la base H - 4, dont le dessus est à H plaques.
    Retourne une liste de (nom, base en plaques) du bas vers le haut.
    """
    if height < MIN_PIER_PLATES:
        return []
    rest = height - MIN_PIER_PLATES
    counts = [('bridge_pier_storey', rest // STOREY_PLATES),
              ('bridge_pier_element', rest % STOREY_PLATES // PIER_PLATES['bridge_pier_element']),
              ('bridge_pier_shim', rest % PIER_PLATES['bridge_pier_element'])]
    stack = [('bridge_pier_foot', 0)]
    base = PIER_PLATES['bridge_pier_foot']
    for name, count in counts:
        for _ in range(count):
            stack.append((name, base))
            base += PIER_PLATES[name]
    stack.append(('bridge_pier_cap', base))
    return stack


def pier_height(rail_plates):
    """Hauteur de pile en plaques sous un raccord dont les traverses sont à `rail_plates`."""
    return rail_plates - DECK_PLATES


def verify_composition(maximum=MAX_PLATES):
    """Vérifie pour chaque hauteur que la pile est jointive et finit exactement à H.

    @return Nombre maximal d'éléments empilés sur l'intervalle vérifié.
    """
    for height in range(1, MIN_PIER_PLATES):
        assert compose(height) == []
    for height in range(MIN_PIER_PLATES, maximum + 1):
        stack = compose(height)
        base = 0
        for name, start in stack:
            assert start == base, f'H={height} : {name} non jointif'
            base += PIER_PLATES[name]
        assert base == height, f'H={height} : somme {base}'
        assert stack[0][0] == 'bridge_pier_foot' and stack[-1][0] == 'bridge_pier_cap'
        top = (stack[-1][1] + PIER_PLATES['bridge_pier_cap']) * PLATE
        assert abs(top - height * PLATE) < 1e-12
        assert sum(1 for name, _ in stack if name == 'bridge_pier_shim') <= 3
    return max(len(compose(h)) for h in range(MIN_PIER_PLATES, maximum + 1))


def triangles(scene):
    """Compte les triangles d'une scène."""
    return sum(len(g.faces) for g in scene.geometry.values())


def verify_watertight(scene, name):
    """Contrôle que chaque nœud de matière est un maillage étanche et orienté."""
    for mesh in scene.geometry.values():
        assert mesh.is_watertight and mesh.is_winding_consistent and mesh.volume > 0, name


def verify_span(model, scene, path, length, name, post_depth=POST_DEPTH, deck_role='wood'):
    """Contrôle tablier, ports, montants coupés de moitié et budget d'une travée.

    `post_depth` et `deck_role` (matière du platelage) dépendent du style.
    """
    verify_watertight(scene, name)
    vertices = np.concatenate([g.vertices for g in scene.geometry.values()])
    # Aucun débord au-delà des plans des ports (plan d'entrée z = 0, plan de sortie radial).
    _, _, t0 = basis(path, 0.)
    p1, _, t1 = basis(path, length)
    assert np.all(vertices @ t0 >= -1e-9), f'{name} : débord au port d entrée'
    assert np.all((vertices - p1) @ t1 <= 1e-9), f'{name} : débord au port de sortie'
    # Dessus du platelage exactement au dessous des traverses, dessous des longerons à -0,15.
    wood = scene.geometry[deck_role].vertices
    assert abs(wood[:, 1][np.abs(wood[:, 1]) < .02].max()) < 1e-12
    assert abs(vertices[:, 1].min() + DECK_PLATES * PLATE) < 1e-12
    # Montants : demi-montant à chaque port, entiers ailleurs.
    for side in (-1, 1):
        depths = sorted(round(s1 - s0, 9) for sd, s0, s1 in model.posts if sd == side)
        assert depths == [post_depth / 2] * 2 + [post_depth] * (PANELS - 1), depths
    count = triangles(scene)
    assert count < SPAN_BUDGET, f'{name} : {count} triangles'
    return count


def plane_section(scene, origin, normal, pose=None):
    """Retourne, par matière, les sommets situés dans un plan de raccord (tolérance 1e-7).

    `pose` (matrice 4x4 facultative) est appliquée aux sommets avant la sélection.
    """
    out = {}
    for role, mesh in scene.geometry.items():
        v = mesh.vertices if pose is None else tm.transformations.transform_points(mesh.vertices, pose)
        out[role] = v[np.abs((v - origin) @ normal) < 1e-7]
    return out


def same_points(a, b, tolerance=1e-7):
    """Vrai si deux nuages ont le même nombre de points et se recouvrent point à point."""
    if len(a) != len(b):
        return False
    if len(a) == 0:
        return True
    distance = np.linalg.norm(a[:, None, :] - b[None, :, :], axis=2)
    return bool(np.all(distance.min(axis=1) < tolerance) and np.all(distance.min(axis=0) < tolerance))


def port_pose(path, s):
    """Matrice 4x4 qui place le repère d'une pièce sur le port situé à la station s."""
    p, n, t = basis(path, s)
    matrix = np.eye(4)
    matrix[:3, 0] = n
    matrix[:3, 2] = -t
    matrix[:3, 3] = p
    return matrix


def verify_chain(first, first_path, first_length, second, name):
    """Vérifie qu'une travée posée au port de sortie de la première prolonge exactement sa section.

    Les faces de coupe des deux travées au raccord doivent coïncider, matière par matière,
    à 1e-7 unité près (arrondis de la pose).
    @return Nombre de sommets de la section commune.
    """
    p, _, t = basis(first_path, first_length)
    a = plane_section(first, p, t)
    b = plane_section(second, p, t, port_pose(first_path, first_length))
    assert a.keys() == b.keys()
    for role in a:
        assert same_points(a[role], b[role]), f'{name} : sections {role} différentes au raccord'
    total = sum(len(v) for v in a.values())
    assert total > 0
    return total


def verify_clearance(scene, models, radius):
    """Vérifie le gabarit balayé des véhicules à l'intérieur des poutres avec marge.

    Caisse approchée par sa boîte englobante (demi-largeur w, demi-longueur L) et ses
    centres de bogies à ±c sur l'axe ; en courbe de rayon R, le milieu de caisse rentre
    de c²/(2R) et les bouts sortent de (L² - c²)/(2R). Les bogies (demi-largeur b,
    demi-longueur l) restent centrés sur la voie et ne débordent que de l²/(2R).
    `radius` vaut 0 pour un droit.
    @return Distance des poutres à l'axe, gabarit maximal et marge (unités).
    """
    girders = np.concatenate([m.vertices[m.vertices[:, 1] > .1] for m in scene.geometry.values()])
    # Distance latérale minimale des poutres à l'axe, au-dessus du haut des rails.
    if radius:
        lateral = np.abs(np.hypot(girders[:, 0] - radius, girders[:, 2]) - radius)
    else:
        lateral = np.abs(girders[:, 0])
    clear = lateral.min()
    worst = 0.
    for _, body, half_length, centre, bogie, bogie_length in models:
        if radius:
            envelope = max(body + max(centre ** 2, half_length ** 2 - centre ** 2) / (2 * radius),
                           bogie + bogie_length ** 2 / (2 * radius))
        else:
            envelope = max(body, bogie)
        worst = max(worst, envelope)
    margin = clear - worst
    assert margin >= VEHICLE_MARGIN, f'marge {margin}'
    return clear, worst, margin


def vehicle_boxes(models_dir):
    """Lit les boîtes englobantes des caisses et du bogie commun.

    @return Liste de (nom, demi-largeur, demi-longueur, centre de bogie, demi-largeur
    du bogie, demi-longueur du bogie).
    """
    centres = {'loco_diesel': 1.15, 'wagon_container': 1.1, 'wagon_open': .95}
    bogie = np.abs(tm.load(models_dir / 'bogie.glb', force='scene').bounds).max(axis=0)
    out = []
    for name, centre in centres.items():
        half = np.abs(tm.load(models_dir / f'{name}.glb', force='scene').bounds).max(axis=0)
        out.append((name, half[0], half[2], centre, bogie[0], bogie[2]))
    return out


def export(scene, path):
    """Exporte avec normales plates (sommets propres à chaque face) et relit le fichier."""
    bounds = scene.bounds.copy()
    for mesh in scene.geometry.values():
        mesh.unmerge_vertices()
    scene.export(path, include_normals=True)
    reloaded = tm.load(path, force='scene')
    assert np.allclose(reloaded.bounds, bounds, atol=1e-6), f'{path.name} : relecture'


def verify_pier_envelopes(outputs):
    """Vérifie que chaque élément de pile tb tient dans la boîte englobante de son homologue bois.

    Les piles des deux styles se posent de la même façon : un élément tb n'occupe ainsi
    jamais plus de place que l'élément bois qu'il remplace (à 1e-9 près).
    """
    for name, scene in outputs:
        low, high = scene.bounds
        ref_low, ref_high = pier_element(name).scene().bounds
        assert np.all(low >= ref_low - 1e-9) and np.all(high <= ref_high + 1e-9), \
            f'{name} : {low}..{high} hors de {ref_low}..{ref_high}'
    print(f'enveloppes des piles tb incluses dans les enveloppes bois : {len(outputs)} éléments', flush=True)


TB_VARIANTS = {'': (False, False), '_end': (True, False), '_exit': (False, True), '_single': (True, True)}
"""Variantes de panneau tb : suffixe du GLB -> (port d'entrée about, port de sortie about)."""


def connecting_ports(suffix):
    """Ports (0 = entrée, 1 = sortie) d'une variante qui se raccordent à un autre panneau."""
    entry, exit_ = TB_VARIANTS[suffix]
    return [k for k, about in ((0, entry), (1, exit_)) if not about]


def verify_span_tb(model, scene, path, length, name, suffix):
    """Contrôle tablier, ports, demi-montants des ports de raccord et budget d'un panneau tb."""
    verify_watertight(scene, name)
    vertices = np.concatenate([g.vertices for g in scene.geometry.values()])
    _, _, t0 = basis(path, 0.)
    p1, _, t1 = basis(path, length)
    assert np.all(vertices @ t0 >= -1e-9), f'{name} : débord au port d entrée'
    assert np.all((vertices - p1) @ t1 <= 1e-9), f'{name} : débord au port de sortie'
    deck = scene.geometry['plastic_dark'].vertices
    assert abs(deck[:, 1][np.abs(deck[:, 1]) < .02].max()) < 1e-12, f'{name} : dessus du tablier'
    assert abs(vertices[:, 1].min() + DECK_PLATES * PLATE) < 1e-12, f'{name} : dessous du tablier'
    half = TB_MEMBER / 2
    for side in (-1, 1):
        posts = sorted((round(s0, 9), round(s1, 9)) for sd, s0, s1 in model.posts if sd == side)
        expected = sorted((round(s0, 9), round(s1, 9)) for k in connecting_ports(suffix)
                          for s0, s1 in [(0., half) if k == 0 else (length - half, length)])
        assert posts == expected, f'{name} : montants {posts}'
    count = triangles(scene)
    assert count < TB_SPAN_BUDGET, f'{name} : {count} triangles'
    return count


def join_pose(first_path, first_length, first_port, second_path, second_length, second_port):
    """Pose de la seconde pièce pour que son port `second_port` (0 ou 1) touche le port `first_port` de la première.

    Un port de sortie raccordé à un port d'entrée garde le sens de la voie ; deux ports de
    même nature (pièce retournée, par exemple une courbe posée à gauche) imposent un
    demi-tour de la seconde pièce autour de Y.
    """
    first = port_pose(first_path, first_length * first_port)
    second = port_pose(second_path, second_length * second_port)
    if first_port == second_port:
        first = first @ tm.transformations.rotation_matrix(math.pi, [0, 1, 0])
    return first @ np.linalg.inv(second)


def verify_chain_tb(pieces):
    """Vérifie toutes les paires de ports de raccord entre panneaux tb (droits et courbes, toutes variantes).

    Les faces de coupe des deux pièces doivent coïncider, matière par matière, à 1e-7 près.
    @return Nombre de raccords vérifiés.
    """
    checked = 0
    empty = np.zeros((0, 3))
    for name_a, (scene_a, path_a, length_a, suffix_a) in pieces.items():
        for port_a in connecting_ports(suffix_a):
            p, _, t = basis(path_a, length_a * port_a)
            section_a = plane_section(scene_a, p, t)
            for name_b, (scene_b, path_b, length_b, suffix_b) in pieces.items():
                for port_b in connecting_ports(suffix_b):
                    pose = join_pose(path_a, length_a, port_a, path_b, length_b, port_b)
                    section_b = plane_section(scene_b, p, t, pose)
                    # Une matière absente d'une pièce (appuis des variantes d'about) compte pour vide.
                    for role in sorted(section_a.keys() | section_b.keys()):
                        assert same_points(section_a.get(role, empty), section_b.get(role, empty)), \
                            f'{name_a}:{port_a} -> {name_b}:{port_b} : sections {role} différentes'
                    assert sum(len(v) for v in section_a.values()) > 0
                    checked += 1
    return checked


def sample_surface(scene, divisions=6):
    """Points déterministes sur toutes les faces (grille barycentrique), sommets compris.

    Sur une courbe, une barre rectiligne entre deux nœuds rentre vers l'axe entre ses
    extrémités : le contrôle du gabarit porte donc sur les faces et non sur les seuls sommets.
    """
    weights = [(i / divisions, j / divisions) for i in range(divisions + 1) for j in range(divisions + 1 - i)]
    weights = np.array([(a, b, 1. - a - b) for a, b in weights])
    out = []
    for mesh in scene.geometry.values():
        tri = mesh.vertices[mesh.faces]
        out.append(np.einsum('kw,fwc->fkc', weights, tri).reshape(-1, 3))
    return np.concatenate(out)


def verify_clearance_tb(scene, vehicles, top, radius, sweep_radius=None):
    """Vérifie le gabarit du treillis traversant en largeur et en hauteur.

    Largeur : sous le contreventement supérieur et au-dessus du haut du rail, aucun point
    du pont ne doit approcher l'axe à moins du gabarit balayé (même modèle que
    `verify_clearance`) plus VEHICLE_MARGIN. Hauteur : au-dessus de ce gabarit balayé,
    le premier point du pont doit dépasser le haut des véhicules `top` de TB_VERTICAL_MARGIN.
    `radius` est le rayon du tracé de la pièce (0 pour un droit) ; `sweep_radius`, s'il
    est donné, remplace le rayon du gabarit balayé (droit voisin d'une courbe).
    @return (poutres à l'axe, gabarit balayé, marge latérale, gabarit vertical au-dessus
    du haut du rail, marge au-dessus des véhicules).
    """
    points = sample_surface(scene)
    if radius:
        lateral = np.abs(np.hypot(points[:, 0] - radius, points[:, 2]) - radius)
    else:
        lateral = np.abs(points[:, 0])
    swept = radius if sweep_radius is None else sweep_radius
    worst = 0.
    for _, body, half_length, centre, bogie, bogie_length in vehicles:
        if swept:
            envelope = max(body + max(centre ** 2, half_length ** 2 - centre ** 2) / (2 * swept),
                           bogie + bogie_length ** 2 / (2 * swept))
        else:
            envelope = max(body, bogie)
        worst = max(worst, envelope)
    side = (points[:, 1] > RAIL_TOP) & (points[:, 1] < TB_TOP_STRUT[0] - 1e-9)
    clear = lateral[side].min()
    margin = clear - worst
    assert margin >= VEHICLE_MARGIN, f'marge latérale {margin}'
    above = (lateral < worst + VEHICLE_MARGIN) & (points[:, 1] > RAIL_TOP)
    overhead = points[above, 1].min()
    vertical = overhead - top
    assert vertical >= TB_VERTICAL_MARGIN, f'marge verticale {vertical}'
    return clear, worst, margin, overhead - RAIL_TOP, vertical


def vehicle_top(models_dir):
    """Haut du matériel roulant (caisses et bogie), en unités au-dessus du dessous des traverses."""
    names = ('loco_diesel', 'wagon_container', 'wagon_open', 'bogie')
    return max(tm.load(models_dir / f'{name}.glb', force='scene').bounds[1][1] for name in names)


def same_cloud(a, b):
    """Vrai si deux nuages de sommets sont identiques à 1e-6 près (comparaison après tri)."""
    if a.shape != b.shape:
        return False
    ordered = [v[np.lexsort(np.round(v, 6).T[::-1])] for v in (a, b)]
    return bool(np.allclose(ordered[0], ordered[1], atol=2e-6))


def verify_pier(scene, name):
    """Contrôle étanchéité, hauteur, empreinte et budget d'un élément de pile."""
    verify_watertight(scene, name)
    low, high = scene.bounds
    h = PIER_PLATES[name] * PLATE
    assert abs(low[1]) < 1e-12 and abs(high[1] - h) < 1e-12, f'{name} : {low[1]}..{high[1]}'
    assert np.all(np.abs(np.r_[low[[0, 2]], high[[0, 2]]]) <= [FOOT_HALF_X, FOOT_HALF_Z] * 2)
    count = triangles(scene)
    assert count < PART_BUDGET
    print(f'{name} {count} triangles', flush=True)


def main_tb(args, straight_length, curves):
    """Construit, contrôle et exporte le style tb : panneaux de treillis traversant et piles.

    @param curves Courbes habillées : (nom de travée, tracé, longueur développée, rayon).
    """
    vehicles = vehicle_boxes(args.vehicles)
    top = vehicle_top(args.vehicles)
    # Un droit voisin d'une courbe voit le gabarit balayé de la plus serrée.
    radius = min(curve[3] for curve in curves)
    outputs = []
    pieces = {}
    for kind, path, length, rad in [('bridge_span', P203.straight, straight_length, 0.)] + curves:
        for suffix, (entry, exit_) in TB_VARIANTS.items():
            name = kind + suffix
            model = truss_panel(path, length, entry, exit_)
            scene = model.scene()
            count = verify_span_tb(model, scene, path, length, name, suffix)
            clear, envelope, margin, gauge, vertical = verify_clearance_tb(scene, vehicles, top, rad)
            line = (f'{name} {count} triangles ; poutres à {clear:.3f}, gabarit {envelope:.3f}, '
                    f'marge {margin:.3f} ; gabarit vertical {gauge:.3f} au-dessus du rail, '
                    f'marge {vertical:.3f} au-dessus des véhicules (haut {top:.3f})')
            if not rad:
                # Un droit voisin d'une courbe voit aussi le gabarit balayé en courbe.
                _, curved, curved_margin, _, _ = verify_clearance_tb(scene, vehicles, top, 0., radius)
                line += f' ; gabarit de courbe {curved:.3f}, marge {curved_margin:.3f}'
            print(line, flush=True)
            pieces[name] = (scene, path, length, suffix)
            outputs.append((name, scene))
    # La variante de sortie d'un droit est la variante d'about tournée de 180° au port de sortie.
    turn = port_pose(P203.straight, straight_length) @ tm.transformations.rotation_matrix(math.pi, [0, 1, 0])
    end_scene, exit_scene = pieces['bridge_span_end'][0], pieces['bridge_span_exit'][0]
    for role in end_scene.geometry:
        moved = tm.transformations.transform_points(end_scene.geometry[role].vertices, turn)
        assert same_cloud(moved, exit_scene.geometry[role].vertices), f'_exit droit : {role}'
    checked = verify_chain_tb(pieces)
    print(f'raccords tb : {checked} paires de ports identiques (droits, courbes, about, retournements)', flush=True)
    piers = []
    for name in PIER_PLATES:
        scene = pier_element_tb(name).scene()
        verify_pier(scene, name)
        piers.append((name, scene))
    verify_pier_envelopes(piers)
    for name, scene in outputs + piers:
        export(scene, args.output / f'{output_name(name, args.style)}.glb')


def main():
    """Vérifie la composition des piles, construit, contrôle et exporte les GLB du pont."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path, help='Dossier de sortie, par exemple assets/models')
    parser.add_argument('--catalog', type=Path, default=ROOT / 'assets/rail_catalog.json')
    parser.add_argument('--vehicles', type=Path, default=ROOT / 'assets/models',
                        help='Dossier des GLB du matériel roulant pour le contrôle de gabarit')
    parser.add_argument('--style', choices=STYLES, default='wood',
                        help='wood : bois et laiton (bridge_*) ; tb : treillis traversant gris (bridge_tb_*)')
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    catalogue = P203.load_catalog(args.catalog)
    pieces = {p['id']: p for p in catalogue['pieces']}
    straight_length = pieces['rail.straight']['geometry']['length']
    # Courbes habillées, de la plus serrée à la plus large : (nom de travée, tracé, longueur, rayon).
    curves = []
    for piece_id in CURVE_PIECES:
        geometry = pieces[piece_id]['geometry']
        radius = geometry['radius']
        angle = math.radians(geometry['angle_steps'] * 11.25)
        path = lambda s, r=radius, a=angle: P203.curve(s, r, a)
        curves.append(('bridge_span_' + piece_id.split('.')[1], path, radius * angle, radius))
    # Mêmes ports que les rails habillés : la travée suit leur tracé.
    P203.verify_export_ports(pieces['rail.straight'],
                             [P203.port(P203.straight, 0, -1), P203.port(P203.straight, straight_length, 1)])
    for (_, path, length, _), piece_id in zip(curves, CURVE_PIECES):
        P203.verify_export_ports(pieces[piece_id], [P203.port(path, 0, -1), P203.port(path, length, 1)])

    worst = verify_composition()
    print(f'composition des piles {MIN_PIER_PLATES}..{MAX_PLATES} plaques : OK, '
          f'au plus {worst} éléments', flush=True)
    if args.style == 'tb':
        main_tb(args, straight_length, curves)
        return
    vehicles = vehicle_boxes(args.vehicles)

    straight_model = span(P203.straight, straight_length)
    straight_scene = straight_model.scene()
    count = verify_span(straight_model, straight_scene, P203.straight, straight_length, 'bridge_span')
    joint = verify_chain(straight_scene, P203.straight, straight_length, straight_scene, 'droit-droit')
    clear, envelope, margin = verify_clearance(straight_scene, vehicles, 0.)
    print(f'bridge_span {count} triangles ; raccord {joint} sommets identiques ; '
          f'poutres à {clear:.3f}, gabarit {envelope:.3f}, marge {margin:.3f}', flush=True)

    outputs = [('bridge_span', straight_scene)]
    curve_scenes = []
    for name, curve_path, curve_length, radius in curves:
        curve_model = span(curve_path, curve_length)
        curve_scene = curve_model.scene()
        count = verify_span(curve_model, curve_scene, curve_path, curve_length, name)
        joint = verify_chain(curve_scene, curve_path, curve_length, straight_scene, 'courbe-droit')
        joint += verify_chain(straight_scene, P203.straight, straight_length, curve_scene, 'droit-courbe')
        joint += verify_chain(curve_scene, curve_path, curve_length, curve_scene, 'courbe-courbe')
        for other_name, other_path, other_length, other_scene in curve_scenes:
            joint += verify_chain(curve_scene, curve_path, curve_length, other_scene,
                                  f'{name}-{other_name}')
            joint += verify_chain(other_scene, other_path, other_length, curve_scene,
                                  f'{other_name}-{name}')
        clear, envelope, margin = verify_clearance(curve_scene, vehicles, radius)
        print(f'{name} {count} triangles ; raccords {joint} sommets identiques ; '
              f'poutres à {clear:.3f}, gabarit en courbe {envelope:.3f}, marge {margin:.3f}', flush=True)
        curve_scenes.append((name, curve_path, curve_length, curve_scene))
        outputs.append((name, curve_scene))

    end_scene = bridge_end().scene()
    verify_watertight(end_scene, 'bridge_end')
    # L'extrémité reste hors du pont : z >= 0 (stations négatives) dans le repère du port.
    assert end_scene.bounds[0][2] >= -1e-9
    assert end_scene.bounds[0][1] >= -DECK_PLATES * PLATE - 1e-12
    count = triangles(end_scene)
    assert count < PART_BUDGET
    print(f'bridge_end {count} triangles', flush=True)

    outputs.append(('bridge_end', end_scene))
    for name in PIER_PLATES:
        scene = pier_element(name).scene()
        verify_pier(scene, name)
        outputs.append((name, scene))
    for name, scene in outputs:
        export(scene, args.output / f'{output_name(name, args.style)}.glb')


if __name__ == '__main__':
    main()
