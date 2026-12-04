#!/usr/bin/env python3
"""@file turnout_catalog.py
@brief Écrit dans le catalogue les aiguillages de la famille N5 (simples de chaque rayon,
symétriques, courbes, triple et communications) : géométrie, ports, routes et emprises.

Les ports et les routes viennent de turnout_layout (tools/validate_rail_catalog.py), la même
définition que celle qu'utilisent le générateur des modèles et le lecteur C++ ; les aiguillages
R40 existants ne sont jamais réécrits.
"""
import argparse
import json
import math
from pathlib import Path

from shapely import LineString, Polygon, unary_union
from shapely.geometry import polygon as shapely_polygon

from catalog_source import validator

STUDS_PER_UNIT = 8
"""Nombre de studs par unité de monde (R40 = 40 studs = 5 unités)."""
LEAD = 0.3
"""Approche droite avant l'arc de la branche, comme l'aiguillage R40, en unités."""
TOE = 0.4
"""Pointe des lames, en unités depuis l'entrée."""
SIDE = ("left", "right")
"""Sens des variantes non symétriques."""
FOOTPRINT_TRIM = 0.01
"""Recul de l'emprise à chaque port, comme les autres pièces : deux pièces raccordées ne se
touchent pas."""
MAX_FOOTPRINT = 64
"""Nombre maximal de sommets d'une emprise (validateur et lecteur C++)."""


def steps_of(studs):
    """Retourne le nombre de pas de 11,25° d'une courbe du kit : 2 jusqu'à R56, 1 au-delà."""
    return 2 if studs <= 56 else 1


def simple_geometry(studs, hand, main):
    """Géométrie d'un aiguillage simple : approche, arc du rayon de la courbe, alignement final
    jusqu'au bout de la voie directe de longueur main (multiple de 2)."""
    radius = studs / STUDS_PER_UNIT
    steps = steps_of(studs)
    angle = steps * math.pi / 16
    tail = (main - LEAD - radius * math.sin(angle)) / math.cos(angle)
    return {"hand": hand, "radius": radius, "angle_steps": steps, "lead": LEAD, "tail": tail,
            "main_length": main, "toe": TOE, "heel": 1.6, "frog_half": 0.3}


def wye_geometry(studs):
    """Géométrie d'un aiguillage symétrique : deux branches qui tournent chacune d'un pas
    (11,25°, la moitié de la courbe) au rayon de la courbe, sorties à 4 unités de l'entrée."""
    radius = studs / STUDS_PER_UNIT
    angle = math.pi / 16
    tail = (4.0 - LEAD - radius * math.sin(angle)) / math.cos(angle)
    return {"kind": "wye", "radius": radius, "angle_steps": 1, "lead": LEAD, "tail": tail,
            "toe": TOE, "heel": 1.4, "frog_half": 0.3}


def curved_geometry(outer, hand):
    """Géométrie d'un aiguillage courbe : quart de cercle extérieur (outer studs) et voie
    intérieure du rayon voisin suivie d'un droit de 2 unités, concentriques à la sortie."""
    radius = outer / STUDS_PER_UNIT
    inner = radius - 2.0
    # Écart latéral des deux voies près du cœur ~ s² (1/inner - 1/radius) / 2 : plus l'écart des
    # courbures est faible, plus le croisement est rasant et plus le cœur doit être long.
    crossing = math.sqrt(2 * 0.625 * (1 / inner - 1 / radius))
    # Talon des lames là où les deux files voisines sont écartées d'au moins 0,06 unité.
    heel = max(1.6, math.ceil(math.sqrt(0.12 / (1 / inner - 1 / radius)) * 10) / 10)
    return {"kind": "curved", "hand": hand, "radius": radius, "inner_radius": inner,
            "angle_steps": 8, "toe": TOE, "heel": heel,
            "frog_half": round(max(0.3, 0.07 / crossing), 3)}


def three_way_geometry():
    """Géométrie de l'aiguillage triple R40 : branches gauche et droite de l'aiguillage R40
    autour d'une voie directe de 4 unités."""
    geometry = simple_geometry(40, "right", 4.0)
    del geometry["hand"]
    return {"kind": "three_way", **geometry, "heel": 1.4}


def crossover_geometry(hand):
    """Géométrie d'une communication R40 : deux aiguillages R40 dont les branches se rejoignent
    au milieu, voies parallèles à 2 unités d'entraxe sur 8 unités."""
    radius, steps, spacing, main = 5.0, 2, 2.0, 8.0
    angle = steps * math.pi / 16
    tail = (spacing / 2 - radius * (1 - math.cos(angle))) / math.sin(angle)
    lead = main / 2 - radius * math.sin(angle) - tail * math.cos(angle)
    return {"kind": "crossover", "hand": hand, "radius": radius, "angle_steps": steps,
            "lead": lead, "tail": tail, "main_length": main, "spacing": spacing, "toe": 0.7,
            "heel": 1.9, "frog_half": 0.3}


def specs(kinds):
    """Liste les aiguillages N5 à écrire, dans l'ordre stable du catalogue : (identifiant,
    géométrie, possède une troisième pose)."""
    result = []
    if "simple" in kinds:
        for studs, main in ((32, 4.0), (56, 6.0), (72, 8.0), (88, 8.0), (104, 8.0), (120, 8.0)):
            for hand in SIDE:
                result.append((f"rail.turnout_r{studs}_{hand}", simple_geometry(studs, hand, main)))
    if "wye" in kinds:
        for studs in (32, 40, 56):
            result.append((f"rail.turnout_wye_r{studs}", wye_geometry(studs)))
    if "curved" in kinds:
        for outer in (56, 72, 88, 104, 120):
            for hand in SIDE:
                result.append((f"rail.turnout_curved_r{outer}_r{outer - 16}_{hand}",
                               curved_geometry(outer, hand)))
    if "three_way" in kinds:
        result.append(("rail.turnout_three_way_r40", three_way_geometry()))
    if "crossover" in kinds:
        for hand in SIDE:
            result.append((f"rail.crossover_r40_{hand}", crossover_geometry(hand)))
    return result


def sample(segments, step=0.05):
    """Échantillonne l'axe d'une route en points (x, z), extrémités comprises."""
    walk = validator().walk
    points = [(0.0, 0.0)]
    x, z, angle = 0.0, 0.0, 0.0
    for segment in segments:
        count = max(1, math.ceil(validator().segment_length(segment) / step))
        for index in range(1, count + 1):
            if segment[0] == "line":
                part = ("line", segment[1] * index / count)
            else:
                part = ("arc", segment[1], segment[2] * index / count, segment[3])
            points.append(walk([part], x, z, angle)[:2])
        x, z, angle = walk([segment], x, z, angle)
    return points


def footprint(layout):
    """Emprise conservatrice : union des bandes de 1 unité de chaque route, raccourcies de
    FOOTPRINT_TRIM à chaque port, simplifiée jusqu'à MAX_FOOTPRINT sommets."""
    bands = []
    ports = {port[0]: port for port in layout["ports"]}
    for _, source, _, _, segments in layout["routes"]:
        start = ports[source]
        heading = (start[3] + 16) % 32
        points = [(start[1] + px * math.cos(heading * math.pi / 16) -
                   pz * math.sin(heading * math.pi / 16),
                   start[2] + px * math.sin(heading * math.pi / 16) +
                   pz * math.cos(heading * math.pi / 16)) for px, pz in sample(segments)]
        line = LineString(points)
        trimmed = LineString([line.interpolate(d) for d in
                              [FOOTPRINT_TRIM + (line.length - 2 * FOOTPRINT_TRIM) * k / 400
                               for k in range(401)]])
        bands.append(trimmed.buffer(0.5, cap_style="flat", join_style="round", quad_segs=8))
    shape = unary_union(bands)
    assert shape.geom_type == "Polygon" and not shape.interiors, "Emprise d'un seul tenant attendue"
    tolerance = 0.002
    simple = shape
    while len(simple.exterior.coords) - 1 > MAX_FOOTPRINT:
        simple = shape.simplify(tolerance, preserve_topology=True)
        tolerance *= 1.25
    simple = shapely_polygon.orient(simple, sign=-1.0)
    return [[round(x, 6), round(z, 6)] for x, z in list(simple.exterior.coords)[:-1]]


def entry(identifier, geometry):
    """Compose la définition de catalogue d'un aiguillage à partir de sa géométrie."""
    layout = validator().turnout_layout(geometry)
    stem = identifier.removeprefix("rail.")
    piece = {
        "id": identifier, "family": "turnout", "name_key": identifier, "pivot": [0, 0],
        "model": f"assets/models/{stem}.glb", "thumbnail": f"assets/thumbnails/{stem}.png",
        "geometry": geometry,
        "ports": [{"id": key, "point": [x, z], "heading": heading}
                  for key, x, z, heading in layout["ports"]],
        "routes": [{"id": key, "from": source, "to": target, "state": state}
                   for key, source, target, state, _ in layout["routes"]],
        "states": layout["states"], "initial_state": layout["initial"],
        "footprint": footprint(layout),
        "mobile_nodes": ["blade_direct", "blade_diverging", "lever", "throwbar"],
        "animated_model": f"assets/models/{stem}_animated.glb",
        "diverging_model": f"assets/models/{stem}_diverging.glb",
    }
    # Port d'entrée exactement à l'origine (le calcul flottant donne déjà 0).
    piece["ports"][0]["point"] = [0, 0]
    if layout["kind"] == "three_way":
        piece["diverging_model"] = f"assets/models/{stem}_left.glb"
        piece["diverging_right_model"] = f"assets/models/{stem}_right.glb"
    return piece


def main():
    """Ajoute ou remplace les aiguillages demandés à la fin du catalogue, puis le valide."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--catalog", type=Path,
                        default=Path(__file__).resolve().parents[3] / "assets/rail_catalog.json")
    parser.add_argument("--kinds", default="simple,wye,curved,three_way,crossover")
    args = parser.parse_args()
    data = json.loads(args.catalog.read_text(encoding="utf-8"))
    pieces = data["pieces"]
    for identifier, geometry in specs(set(args.kinds.split(","))):
        piece = entry(identifier, geometry)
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
