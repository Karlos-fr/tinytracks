#!/usr/bin/env python3
"""@file network_catalog.py
@brief Écrit dans le catalogue les pièces de voie complexes N6 (traversées-jonctions,
communications double et géante, faisceau, virage compact, embranchements, croisements, entraxe
réduit, section de dételage) : routes explicites, ports, états, levier et emprises.

Chaque pièce est décrite par ses routes : une suite de tronçons (droites et arcs du kit) qui part
d'un port. Les ports d'arrivée sont calculés en parcourant les tronçons avec walk de
tools/validate_rail_catalog.py ; network_layout (même module) contrôle ensuite que chaque route
aboutit exactement sur son port. Cette description (geometry.paths) est la seule définition
géométrique : le générateur des modèles (network_kit.py) et le lecteur C++ la relisent. Les
pièces existantes (N5 et antérieures) ne sont jamais réécrites.
"""
import argparse
import json
import math
from pathlib import Path

from shapely import LineString, Polygon, unary_union
from shapely.geometry import polygon as shapely_polygon

from catalog_source import validator
from turnout_catalog import FOOTPRINT_TRIM, MAX_FOOTPRINT, sample

R40 = 5.0
"""Rayon de la courbe R40 du kit, en unités (40 studs)."""
R56 = 7.0
"""Rayon de la courbe R56 du kit, en unités."""
R72 = 9.0
"""Rayon de la courbe R72 du kit, en unités."""
STEP = math.pi / 16
"""Pas de cap du kit, 11,25 degrés, en radians."""
LEAD = 0.3
"""Approche droite avant l'arc d'une branche, comme les aiguillages N5, en unités."""
SPACING = 2.0
"""Entraxe des voies parallèles du kit (communications, faisceau, virages concentriques)."""
CLOSE_SPACING = 1.25
"""Entraxe réduit des aiguillages de gare (N6.8), en unités (10 studs) : traverses écartées de
0,25, caisses (0,9 de large) espacées de 0,35, au-delà des 0,72 de la détection des
chevauchements entre convois."""
LEVER_SIDE = 0.49
"""Distance latérale du boîtier de manœuvre à l'axe de la voie d'entrée (comme N5)."""
LEVER_SETBACK = 0.46
"""Distance du boîtier à l'entrée, le long de la voie (pointe des lames N5 + 0,06)."""
HANDS = (("left", -1), ("right", 1))
"""Sens des pièces non symétriques et signe du virage correspondant."""


def line(length):
    """Tronçon droit de longueur donnée, au format du catalogue."""
    return ["line", length]


def arc(radius, steps, turn):
    """Arc de rayon donné sur steps pas de 11,25°, turn = +1 vers la droite, -1 vers la gauche."""
    return ["arc", radius, steps, turn]


class Builder:
    """Assemble les ports et les routes d'une pièce en réseau, dans l'ordre du catalogue."""

    def __init__(self):
        self.ports = [("entry", 0.0, 0.0, 16)]
        self.routes = []

    def port(self, name, x, z, travel):
        """Déclare un port de départ : position et cap de déplacement en pas (cap sortant + 16)."""
        self.ports.append((name, x, z, (travel + 16) % 32))

    def route(self, key, source, segments, state, target):
        """Ajoute une route depuis un port connu ; son port d'arrivée est créé ou vérifié."""
        start = next(p for p in self.ports if p[0] == source)
        x, z, angle = validator().walk([tuple(s) for s in segments], start[1], start[2],
                                       ((start[3] + 16) % 32) * STEP)
        heading = round(angle / STEP) % 32
        assert abs(angle / STEP - round(angle / STEP)) < 1e-9, f"{key} : cap hors grille"
        known = next((p for p in self.ports if p[0] == target), None)
        if known is None:
            self.ports.append((target, x, z, heading))
        else:
            assert math.dist((x, z), known[1:3]) < 1e-8 and known[3] == heading, \
                f"{key} : la route manque le port {target}"
        self.routes.append((key, source, target, state, segments))
        return self


def slip(hand, double):
    """Traversée-jonction R40 (N6.1) : deux voies droites de 6 unités qui se croisent en leur
    milieu à 22,5°, et une (simple) ou deux (double) courbes R40 de 22,5° qui passent de l'une à
    l'autre ; levier à deux positions (voies directes, puis jonctions)."""
    sign = dict(HANDS)[hand]
    half = 3.0
    # Distance du croisement au point où la courbe de 22,5° quitte une voie : R tan(11,25°).
    tangent = R40 * math.tan(STEP)
    b = Builder()
    b.port("cross_entry", -sign * half * math.sin(2 * STEP), -half + half * math.cos(2 * STEP),
           2 * sign)
    b.route("main", "entry", [line(2 * half)], "straight", "exit")
    b.route("cross", "cross_entry", [line(2 * half)], "straight", "cross_exit")
    junction = [line(half - tangent), arc(R40, 2, sign), line(half - tangent)]
    b.route("slip", "entry", junction, "diverging", "cross_exit")
    if double:
        back = [line(half - tangent), arc(R40, 2, -sign), line(half - tangent)]
        b.route("slip_back", "cross_entry", back, "diverging", "exit")
    # Levier du côté opposé à la voie croisée, qui passe près de l'entrée.
    return b, (sign * LEVER_SIDE, -LEVER_SETBACK)


def diagonal(sign, spacing, length):
    """Diagonale d'une communication : approche, arc R40 de 22,5°, droite, arc inverse et
    approche, qui relie deux voies parallèles d'entraxe spacing sur length unités."""
    tail = (spacing / 2 - R40 * (1 - math.cos(2 * STEP))) / math.sin(2 * STEP)
    lead = length / 2 - R40 * math.sin(2 * STEP) - tail * math.cos(2 * STEP)
    assert lead > 0 and tail > 0
    return [line(lead), arc(R40, 2, sign), line(2 * tail), arc(R40, 2, -sign), line(lead)]


def scissors():
    """Communication double R40 (N6.2) : deux voies à 2 unités d'entraxe sur 8 unités reliées
    par deux diagonales en X qui se croisent au milieu ; levier à quatre positions, les quatre
    combinaisons des deux communications (voies directes, diagonale 1, diagonale 2, les deux)."""
    b = Builder()
    b.port("parallel_entry", SPACING, 0.0, 0)
    b.route("main", "entry", [line(8.0)], "straight", "straight")
    b.route("parallel", "parallel_entry", [line(8.0)], "straight", "parallel_exit")
    b.route("cross", "entry", diagonal(1, SPACING, 8.0), "diverging", "parallel_exit")
    b.route("cross_back", "parallel_entry", diagonal(-1, SPACING, 8.0), "diverging_right",
            "straight")
    b.route("cross_both", "entry", diagonal(1, SPACING, 8.0), "diverging_far", "parallel_exit")
    b.route("cross_back_both", "parallel_entry", diagonal(-1, SPACING, 8.0), "diverging_far",
            "straight")
    return b, (-LEVER_SIDE, -LEVER_SETBACK)


def giant(hand):
    """Communication géante R40 (N6.2) : trois voies parallèles à 2 unités d'entraxe sur 8 unités,
    une communication de la première à la deuxième et une de la deuxième à la troisième ; levier
    à quatre positions, les quatre combinaisons des deux communications."""
    sign = dict(HANDS)[hand]
    b = Builder()
    b.port("middle_entry", sign * SPACING, 0.0, 0)
    b.port("outer_entry", 2 * sign * SPACING, 0.0, 0)
    b.route("main", "entry", [line(8.0)], "straight", "straight")
    b.route("middle", "middle_entry", [line(8.0)], "straight", "middle_exit")
    b.route("outer", "outer_entry", [line(8.0)], "straight", "outer_exit")
    b.route("cross", "entry", diagonal(sign, SPACING, 8.0), "diverging", "middle_exit")
    b.route("cross_outer", "middle_entry", diagonal(sign, SPACING, 8.0), "diverging_right",
            "outer_exit")
    b.route("cross_both", "entry", diagonal(sign, SPACING, 8.0), "diverging_far", "middle_exit")
    b.route("cross_outer_both", "middle_entry", diagonal(sign, SPACING, 8.0), "diverging_far",
            "outer_exit")
    return b, (-sign * LEVER_SIDE, -LEVER_SETBACK)


YARD_LENGTH = 10.0
"""Longueur de la voie directe du faisceau, en unités (cinq droits)."""
YARD_DIAGONAL = SPACING / math.sin(2 * STEP)
"""Longueur de diagonale à 22,5° qui décale de SPACING les voies du faisceau (≈ 5,2263)."""


def yard(hand):
    """Faisceau de voies R40 (N6.3) : voie directe de 10 unités, première voie de faisceau à
    2 unités d'entraxe et diagonale de faisceau qui continue à 22,5° ; une courbe R40 au bout de
    la diagonale ouvre la troisième voie (x = 4), un aiguillage de faisceau intercalé en ouvre une
    quatrième. Levier à trois positions : voie directe, première voie, diagonale."""
    sign = dict(HANDS)[hand]
    shift = R40 * (1 - math.cos(2 * STEP))
    # Première voie : la diagonale commune puis une courbe inverse qui la rend parallèle à x = 2.
    first = (SPACING - 2 * shift) / math.sin(2 * STEP)
    tail_z = YARD_LENGTH - LEAD - 2 * R40 * math.sin(2 * STEP) - first * math.cos(2 * STEP)
    # Diagonale : prolongée jusqu'au point d'où une courbe R40 inverse rejoint x = 4.
    ladder = (2 * SPACING - 2 * shift) / math.sin(2 * STEP)
    b = Builder()
    b.route("main", "entry", [line(YARD_LENGTH)], "straight", "exit")
    b.route("track", "entry", [line(LEAD), arc(R40, 2, sign), line(first), arc(R40, 2, -sign),
                               line(tail_z)], "diverging", "track_exit")
    b.route("ladder", "entry", [line(LEAD), arc(R40, 2, sign), line(ladder)], "diverging_right",
            "ladder_exit")
    return b, (-sign * LEVER_SIDE, -LEVER_SETBACK)


def yard_turnout(hand):
    """Aiguillage de faisceau R40 (N6.3), posé sur la diagonale d'un faisceau du même sens : voie
    directe de YARD_DIAGONAL dans l'axe de la diagonale, branche qui tourne de 22,5° en sens
    inverse dès l'entrée (courbe R40 puis 2 unités) pour ouvrir une voie parallèle de plus."""
    sign = dict(HANDS)[hand]
    b = Builder()
    b.route("main", "entry", [line(YARD_DIAGONAL)], "straight", "straight")
    b.route("branch", "entry", [arc(R40, 2, -sign), line(SPACING)], "diverging", "diverging")
    return b, (sign * LEVER_SIDE, -LEVER_SETBACK)


COMPACT_RADII = (11.0, 9.0, 7.0, 5.0)
"""Rayons des quatre voies du virage compact (R88, R72, R56, R40), de l'extérieur vers
l'intérieur du départ ; chacune tourne d'un quart de cercle (8 pas)."""


def compact_curve(hand):
    """Virage compact à 90° (N6.4) : trois aiguillages successifs sur la voie d'entrée, tous les
    4 unités, détachent un quart de cercle R88, R72 puis R56 ; la voie qui continue tourne en R40.
    Chaque voie se termine par un droit qui amène sa sortie sur x = ±11 : quatre sorties
    parallèles à 2 unités d'entraxe (z = -11, -13, -15, -17). Levier à quatre positions :
    `straight` (R40, la voie qui traverse les trois aiguillages), puis R88, R72 et R56."""
    sign = dict(HANDS)[hand]
    outer = COMPACT_RADII[0]
    b = Builder()
    names = ("r88", "r72", "r56", "r40")
    states = ("diverging", "diverging_right", "diverging_far", "straight")
    order = (3, 0, 1, 2)
    for index in order:
        radius = COMPACT_RADII[index]
        lead = 4.0 * index
        segments = ([line(lead)] if lead else []) + [arc(radius, 8, sign)]
        if outer - radius:
            segments.append(line(outer - radius))
        b.route(names[index], "entry", segments, states[index], f"track_{names[index]}")
    return b, (-sign * LEVER_SIDE, -LEVER_SETBACK)


def tee(hand):
    """Embranchement en T (N6.5) : la voie d'entrée se partage en deux quarts de cercle de rayons
    différents, l'un à gauche, l'autre à droite, qui repartent à angle droit ; `left` met le R40
    à gauche et le R56 à droite, `right` l'inverse. Levier à deux positions : branche gauche
    (`straight`), branche droite (`diverging`)."""
    small_left = hand == "left"
    b = Builder()
    b.route("left", "entry", [line(LEAD), arc(R40 if small_left else R56, 8, -1)], "straight",
            "left")
    b.route("right", "entry", [line(LEAD), arc(R56 if small_left else R40, 8, 1)], "diverging",
            "right")
    return b, (-LEVER_SIDE, -LEVER_SETBACK)


DOUBLE_WYE_LENGTH = 8.0
"""Longueur du double Y, de l'entrée aux sorties, en unités."""
INNER_WYE_LEAD = 2.0
"""Approche du Y intérieur : il se sépare 2 unités après le Y extérieur et reste entre ses
branches (parti de l'entrée, il croiserait les branches extérieures)."""


def double_wye():
    """Double Y (N6.5) : deux fourches symétriques imbriquées sur la même entrée, un Y R56 de
    22,5° par côté à l'extérieur et, 2 unités plus loin, un Y R40 de 11,25° par côté entre ses
    branches ; quatre sorties à z = -8. Levier à quatre positions : intérieure gauche (`straight`), intérieure
    droite, extérieure gauche, extérieure droite."""
    b = Builder()
    for key, radius, steps, turn, state, lead in (
            ("inner_left", R40, 1, -1, "straight", INNER_WYE_LEAD),
            ("inner_right", R40, 1, 1, "diverging", INNER_WYE_LEAD),
            ("outer_left", R56, 2, -1, "diverging_right", LEAD),
            ("outer_right", R56, 2, 1, "diverging_far", LEAD)):
        angle = steps * STEP
        tail = (DOUBLE_WYE_LENGTH - lead - radius * math.sin(angle)) / math.cos(angle)
        b.route(key, "entry", [line(lead), arc(radius, steps, turn), line(tail)], state, key)
    return b, (-LEVER_SIDE, -LEVER_SETBACK)


def through(b, key, steps, length, center):
    """Ajoute à b une voie droite de length unités, au cap de steps pas (horaire depuis -Z),
    dont le milieu est center ; ses ports s'appellent <key>_entry et <key>_exit."""
    angle = steps * STEP
    x = center[0] - length / 2 * math.sin(angle)
    z = center[1] + length / 2 * math.cos(angle)
    b.port(f"{key}_entry", x, z, steps)
    b.route(key, f"{key}_entry", [line(length)], "always", f"{key}_exit")


def crossing(steps, length):
    """Croisement droit (N6.6) : voie d'entrée de length unités, croisée en son milieu par une
    seconde voie de même longueur tournée de steps pas ; deux routes permanentes."""
    b = Builder()
    b.route("main", "entry", [line(length)], "always", "exit")
    through(b, "cross", steps, length, (0.0, -length / 2))
    return b, None


def star_crossing():
    """Croisement en étoile (N6.6) : quatre voies droites de 4 unités qui se croisent en leur
    milieu, tous les 45° ; huit ports, quatre routes permanentes."""
    b = Builder()
    b.route("main", "entry", [line(4.0)], "always", "exit")
    for key, steps in (("diagonal", 4), ("cross", 8), ("anti_diagonal", 12)):
        through(b, key, steps, 4.0, (0.0, -2.0))
    return b, None


def bow(b, key, radius, steps, middle, heading):
    """Ajoute à b un arc de radius sur steps pas, tournant à droite, dont le milieu est middle
    avec la tangente au cap heading (en pas) ; ses ports s'appellent <key>_entry et <key>_exit."""
    half = steps // 2
    x, z, _ = validator().walk([tuple(arc(radius, half, 1))], 0.0, 0.0, (heading - half) * STEP)
    b.port(f"{key}_entry", middle[0] - x, middle[1] - z, heading - half)
    b.route(key, f"{key}_entry", [arc(radius, steps, 1)], "always", f"{key}_exit")


def curve_crossing(radius, length):
    """Croisement traversant (N6.7) : voie droite de length unités, coupée à angle droit en son
    milieu par le milieu d'un arc de radius sur 45° (4 pas) ; deux routes permanentes. La pièce
    est sa propre symétrique (un seul sens)."""
    b = Builder()
    b.route("main", "entry", [line(length)], "always", "exit")
    bow(b, "cross", radius, 4, (0.0, -length / 2), 8)
    return b, None


def arcs_crossing(radius):
    """Croisement de deux arcs (N6.7) : deux arcs de radius sur 45° (4 pas) qui se coupent à
    angle droit en leur milieu ; l'arc principal part de l'entrée, l'autre tourne de 90° autour
    du milieu commun. Deux routes permanentes, pièce sans sens."""
    b = Builder()
    b.route("main", "entry", [arc(radius, 4, 1)], "always", "exit")
    x, z, _ = validator().walk([tuple(arc(radius, 2, 1))], 0.0, 0.0, 0.0)
    bow(b, "cross", radius, 4, (x, z), 10)
    return b, None


CLOSE_LENGTH = 6.0
"""Longueur des pièces à entraxe réduit (N6.8), en unités : la branche rejoint son entraxe de
1,25 avant la sortie, la voie directe reste droite."""


def close_branch(sign):
    """Branche d'un aiguillage à entraxe réduit : approche, arc R40 de 22,5°, droite, arc
    inverse puis droite finale, qui sort parallèle à la voie directe à CLOSE_SPACING unités."""
    diagonal_length = (CLOSE_SPACING - 2 * R40 * (1 - math.cos(2 * STEP))) / math.sin(2 * STEP)
    rest = (CLOSE_LENGTH - LEAD - 2 * R40 * math.sin(2 * STEP)
            - diagonal_length * math.cos(2 * STEP))
    assert diagonal_length > 0 and rest > 0
    return [line(LEAD), arc(R40, 2, sign), line(diagonal_length), arc(R40, 2, -sign), line(rest)]


def close_turnout(hand):
    """Aiguillage à entraxe réduit (N6.8) : voie directe de CLOSE_LENGTH, branche qui sort
    parallèle à 1,25 unité (gare serrée) ; levier à deux positions."""
    sign = dict(HANDS)[hand]
    b = Builder()
    b.route("main", "entry", [line(CLOSE_LENGTH)], "straight", "straight")
    b.route("branch", "entry", close_branch(sign), "diverging", "diverging")
    return b, (-sign * LEVER_SIDE, -LEVER_SETBACK)


def close_three_way():
    """Aiguillage triple à entraxe réduit (N6.8) : voie directe et deux branches parallèles à
    ±1,25 unité ; levier à trois positions (directe, gauche, droite)."""
    b = Builder()
    b.route("main", "entry", [line(CLOSE_LENGTH)], "straight", "straight")
    b.route("left", "entry", close_branch(-1), "diverging", "left")
    b.route("right", "entry", close_branch(1), "diverging_right", "right")
    return b, (-LEVER_SIDE, -LEVER_SETBACK)


def close_crossover(hand):
    """Communication à entraxe réduit (N6.8) : deux voies parallèles à 1,25 unité sur
    CLOSE_LENGTH, reliées par une diagonale ; levier à deux positions."""
    sign = dict(HANDS)[hand]
    b = Builder()
    b.port("parallel_entry", sign * CLOSE_SPACING, 0.0, 0)
    b.route("main", "entry", [line(CLOSE_LENGTH)], "straight", "straight")
    b.route("parallel", "parallel_entry", [line(CLOSE_LENGTH)], "straight", "parallel_exit")
    b.route("cross", "entry", diagonal(sign, CLOSE_SPACING, CLOSE_LENGTH), "diverging",
            "parallel_exit")
    return b, (-sign * LEVER_SIDE, -LEVER_SETBACK)


def specs(groups):
    """Liste les pièces N6 à écrire, dans l'ordre stable du catalogue : (identifiant, famille,
    constructeur, levier)."""
    result = []
    if "slips" in groups:
        for double, name in ((True, "double"), (False, "single")):
            for hand, _ in HANDS:
                b, lever = slip(hand, double)
                result.append((f"rail.slip_{name}_r40_{hand}", "turnout", b, lever))
    if "crossovers" in groups:
        b, lever = scissors()
        result.append(("rail.crossover_double_r40", "turnout", b, lever))
        for hand, _ in HANDS:
            b, lever = giant(hand)
            result.append((f"rail.crossover_giant_r40_{hand}", "turnout", b, lever))
    if "yard" in groups:
        for hand, _ in HANDS:
            b, lever = yard(hand)
            result.append((f"rail.yard_r40_{hand}", "turnout", b, lever))
        for hand, _ in HANDS:
            b, lever = yard_turnout(hand)
            result.append((f"rail.yard_turnout_r40_{hand}", "turnout", b, lever))
    if "compact" in groups:
        for hand, _ in HANDS:
            b, lever = compact_curve(hand)
            result.append((f"rail.compact_curve_r40_r88_{hand}", "turnout", b, lever))
    if "forks" in groups:
        for hand, _ in HANDS:
            b, lever = tee(hand)
            result.append((f"rail.tee_r40_r56_{hand}", "turnout", b, lever))
        b, lever = double_wye()
        result.append(("rail.double_wye_r40_r56", "turnout", b, lever))
    if "crossings" in groups:
        for identifier, steps, length in (("rail.crossing_45", 4, 4.0),
                                          ("rail.crossing_22", 2, 6.0),
                                          ("rail.crossing_long_90", 8, 4.0)):
            b, lever = crossing(steps, length)
            result.append((identifier, "crossing", b, lever))
        b, lever = star_crossing()
        result.append(("rail.crossing_star", "crossing", b, lever))
    if "through" in groups:
        for name, radius, length in (("r40", R40, 4.0), ("r56", R56, 6.0)):
            b, lever = curve_crossing(radius, length)
            result.append((f"rail.crossing_curve_{name}", "crossing", b, lever))
        for name, radius in (("r40", R40), ("r56", R56)):
            b, lever = arcs_crossing(radius)
            result.append((f"rail.crossing_arcs_{name}", "crossing", b, lever))
    if "close" in groups:
        for hand, _ in HANDS:
            b, lever = close_turnout(hand)
            result.append((f"rail.close_turnout_r40_{hand}", "turnout", b, lever))
        b, lever = close_three_way()
        result.append(("rail.close_three_way_r40", "turnout", b, lever))
        for hand, _ in HANDS:
            b, lever = close_crossover(hand)
            result.append((f"rail.close_crossover_r40_{hand}", "turnout", b, lever))
    return result


def footprint(builder):
    """Emprise conservatrice : union des bandes de 1 unité de chaque route, raccourcies de
    FOOTPRINT_TRIM à chaque port, trous comblés (entre deux diagonales en X), simplifiée jusqu'à
    MAX_FOOTPRINT sommets."""
    bands = []
    ports = {port[0]: port for port in builder.ports}
    for _, source, _, _, segments in builder.routes:
        start = ports[source]
        heading = ((start[3] + 16) % 32) * STEP
        points = [(start[1] + px * math.cos(heading) - pz * math.sin(heading),
                   start[2] + px * math.sin(heading) + pz * math.cos(heading))
                  for px, pz in sample([tuple(s) for s in segments])]
        path = LineString(points)
        trimmed = LineString([path.interpolate(d) for d in
                              [FOOTPRINT_TRIM + (path.length - 2 * FOOTPRINT_TRIM) * k / 400
                               for k in range(401)]])
        bands.append(trimmed.buffer(0.5, cap_style="flat", join_style="round", quad_segs=8))
    shape = unary_union(bands)
    assert shape.geom_type == "Polygon", "Emprise d'un seul tenant attendue"
    shape = Polygon(shape.exterior)
    tolerance = 0.002
    simple = shape
    while len(simple.exterior.coords) - 1 > MAX_FOOTPRINT:
        simple = shape.simplify(tolerance, preserve_topology=True)
        tolerance *= 1.25
    simple = shapely_polygon.orient(simple, sign=-1.0)
    return [[round(x, 6), round(z, 6)] for x, z in list(simple.exterior.coords)[:-1]]


def entry(identifier, family, builder, lever):
    """Compose la définition de catalogue d'une pièce en réseau."""
    stem = identifier.removeprefix("rail.")
    geometry = {"kind": "network", "paths": [segments for *_, segments in builder.routes]}
    piece = {
        "id": identifier, "family": family, "name_key": identifier, "pivot": [0, 0],
        "model": f"assets/models/{stem}.glb", "thumbnail": f"assets/thumbnails/{stem}.png",
        "geometry": geometry,
        "ports": [{"id": key, "point": [x, z], "heading": heading}
                  for key, x, z, heading in builder.ports],
        "routes": [{"id": key, "from": source, "to": target, "state": state}
                   for key, source, target, state, _ in builder.routes],
    }
    piece["ports"][0]["point"] = [0, 0]
    if family == "turnout":
        geometry["lever"] = [round(lever[0], 6), round(lever[1], 6)]
        used = {state for *_, state, _ in builder.routes}
        states = [s for s in validator().NETWORK_STATES if s in used]
        piece["states"] = states
        piece["initial_state"] = "straight"
    piece["footprint"] = footprint(builder)
    if family == "turnout":
        piece["mobile_nodes"] = ["blade_direct", "blade_diverging", "lever", "throwbar"]
        piece["animated_model"] = f"assets/models/{stem}_animated.glb"
        for state in piece["states"][1:]:
            piece[validator().POSE_MODELS[state]] = f"assets/models/{stem}_{state}.glb"
    else:
        piece["mobile_nodes"] = []
    return piece


UNCOUPLER = {
    "id": "rail.uncoupler", "family": "straight", "name_key": "rail.uncoupler", "pivot": [0, 0],
    "model": "assets/models/uncoupler.glb", "thumbnail": "assets/thumbnails/uncoupler.png",
    "geometry": {"length": 2, "uncoupler": True},
    "ports": [{"id": "entry", "point": [0, 0], "heading": 16},
              {"id": "exit", "point": [0, -2], "heading": 0}],
    "routes": [{"id": "main", "from": "entry", "to": "exit", "state": "always"}],
    "footprint": [[0.5, -1.99], [-0.5, -1.99], [-0.5, -0.01], [0.5, -0.01]],
    "mobile_nodes": [],
}
"""Section de dételage (N6.9) : droit du kit de 2 unités marqué au sol ; les convois qui s'y
arrêtent sont dételés à chaque attelage situé au-dessus."""


def main():
    """Ajoute ou remplace les pièces demandées à la fin du catalogue, puis le valide."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--catalog", type=Path,
                        default=Path(__file__).resolve().parents[3] / "assets/rail_catalog.json")
    parser.add_argument("--groups", default="slips,crossovers")
    args = parser.parse_args()
    data = json.loads(args.catalog.read_text(encoding="utf-8"))
    pieces = data["pieces"]
    groups = set(args.groups.split(","))
    built = [entry(*spec) for spec in specs(groups)]
    if "uncoupler" in groups:
        built.append(UNCOUPLER)
    for piece in built:
        identifier = piece["id"]
        index = next((i for i, p in enumerate(pieces) if p["id"] == identifier), None)
        if index is None:
            pieces.append(piece)
        else:
            pieces[index] = piece
        print(identifier, len(piece["footprint"]), "sommets d'emprise")
    validator().validate(data)
    args.catalog.write_text(json.dumps(data, indent=4, ensure_ascii=False) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
