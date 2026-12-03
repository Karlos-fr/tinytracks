#!/usr/bin/env python3
"""@file validate_rail_catalog.py
@brief Contrôle strict du contrat JSON des rails et de leurs ports analytiques.
"""
import argparse
import json
import math
import re
from pathlib import Path

IDENT = re.compile(r"^(rail|decor|road)\.[a-z][a-z0-9_]*$")
MAX_BULBS = 128
"""Nombre maximal d'ampoules d'un décor lumineux."""
MAX_DECOR_HEIGHT = 8
"""Hauteur maximale d'un décor, en unités."""
MAX_NIGHT_LIGHTS = 8
"""Nombre maximal de lumières de nuit d'un décor (P8.B2)."""
ROAD_WIDTH = 4
"""Largeur des routes (P8.A2), en unités ; leurs ports ne se raccordent qu'entre routes."""
ROAD_SHAPES = {"straight": 2, "curve": 2, "cross": 4, "tee": 3, "roundabout": 4}
"""Formes de route et nombre de ports de chacune."""
MAX_LAMP_HEIGHT = 8
"""Hauteur maximale d'une lampe de feu tricolore ou d'un feu clignotant, en unités."""
MAX_WARNING_LIGHTS = 8
"""Nombre maximal de feux clignotants d'un passage à niveau."""
LANE_OFFSET = 1
"""Distance de l'axe de la chaussée au milieu de la voie de droite (P8.A3)."""
MAX_LANE_STEP = 0.3
"""Écart maximal entre deux points d'un trajet de voiture."""
MAX_LANE_POINTS = 1024
"""Nombre maximal de points d'un trajet de voiture."""
LANE_CONTROLS = ("none", "light", "stop", "yield", "crossing")
"""Règles d'une ligne d'arrêt de trajet."""
PATH = re.compile(r"^assets/(models|thumbnails)/[a-z0-9_\-]+\.(glb|png)$")
MOBILE = {"blade_direct", "blade_diverging", "throwbar", "lever"}
# Relief (P6.C) : altitudes en plaques de 0,05 unité, un étage de 40 plaques au plus par pièce,
# pente maximale de 25 % ; mêmes bornes que src/railway/altitude.hpp.
PLATE_HEIGHT = 0.05
MAX_PIECE_RISE_PLATES = 40
MAX_ROUTE_GRADE = 0.25


def reject_duplicates(pairs):
    """Refuse les clés JSON répétées au lieu de conserver silencieusement la dernière."""
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f"Clé JSON dupliquée : {key}")
        result[key] = value
    return result


def require(condition, message):
    """Signale une violation de contrat avec son contexte."""
    if not condition:
        raise ValueError(message)


def point(value, context):
    """Valide un point horizontal en unités de monde."""
    require(isinstance(value, list) and len(value) == 2 and
            all(type(v) in (float, int) and math.isfinite(v) and abs(v) <= 128 for v in value),
            f"{context} : point invalide")
    return value


def plates(container, key, context):
    """Lit un champ facultatif d'altitude relative en plaques : entier borné, zéro par défaut."""
    value = container.get(key, 0)
    require(type(value) is int and abs(value) <= MAX_PIECE_RISE_PLATES,
            f"{context} : {key} invalide")
    return value


def frog_position(radius, angle, lead, half_gauge):
    """Situe le croisement du rail intérieur de la branche avec le rail droit voisin.

    Le rail intérieur de la branche (rayon radius + half_gauge) coupe le rail droit
    (x = half_gauge) soit dans l'arc, soit, pour un écartement large, dans
    l'alignement droit qui suit l'arc.
    @return Abscisse curviligne du croisement sur l'axe de la branche et distance
    du croisement à l'entrée, mesurée le long de la voie directe.
    """
    cosine = (radius - half_gauge) / (radius + half_gauge)
    if math.acos(cosine) <= angle:
        cross_angle = math.acos(cosine)
        return lead + radius * cross_angle, lead + (radius + half_gauge) * math.sin(cross_angle)
    # Croisement dans l'alignement : x(axe) - half_gauge·cos(angle) = half_gauge.
    extra = (half_gauge * (1 + math.cos(angle)) - radius * (1 - math.cos(angle))) / math.sin(angle)
    return (lead + radius * angle + extra,
            lead + radius * math.sin(angle) + extra * math.cos(angle) + half_gauge * math.sin(angle))


def route_length(family, g, route):
    """Longueur horizontale d'une route, comme completeRoutes dans rail_catalog.hpp."""
    if family in ("straight", "crossing"):
        return g["length"]
    arc = g["radius"] * g["angle_steps"] * math.pi / 16
    if family == "curve":
        return arc
    if route["state"] == "straight":
        return g["main_length"]
    return g["lead"] + arc + g["tail"]


def validate(data):
    """Valide les définitions et recalcule les sorties depuis la géométrie."""
    require(type(data) is dict and data.get("schema_version") == 1, "Version de schéma inconnue")
    require(data.get("units") == {"distance": "world_unit", "angle": "heading_step_11_25deg",
                                 "gauge": "milli_world_unit"}, "Unités incohérentes")
    defaults = data.get("defaults")
    require(type(defaults) is dict and defaults.get("gauge") == 625, "Jauge absente")
    for key in ("sleeper_width", "sleeper_spacing", "sleeper_thickness", "rail_top"):
        require(type(defaults.get(key)) in (int, float) and 0 < defaults[key] < 2,
                f"Paramètre {key} invalide")
    materials = data.get("materials")
    require(type(materials) is list and len(set(materials)) == len(materials) and
            {"rail", "tie", "chair", "blade", "lever"} <= set(materials), "Matériaux invalides")
    pieces = data.get("pieces")
    require(type(pieces) is list and pieces, "Catalogue vide")
    seen = set()
    for piece in pieces:
        name = piece.get("id", "")
        require(type(name) is str and IDENT.fullmatch(name) and name not in seen, "ID absent ou dupliqué")
        seen.add(name)
        family = piece.get("family")
        require(family in ("straight", "curve", "turnout", "crossing", "decor", "road",
                           "level_crossing"),
                f"{name} : famille invalide")
        require(name.startswith("decor.") == (family == "decor") and
                name.startswith("road.") == (family == "road"), f"{name} : préfixe de famille")
        require(piece.get("name_key") == name, f"{name} : clé de traduction incohérente")
        require(point(piece.get("pivot"), name) == [0, 0], f"{name} : pivot non pris en charge")
        for field, ext in (("model", ".glb"), ("thumbnail", ".png")):
            path = piece.get(field, "")
            require(type(path) is str and PATH.fullmatch(path) and path.endswith(ext),
                    f"{name} : chemin {field} invalide")
        if family == "turnout":
            for field in ("animated_model", "diverging_model"):
                path = piece.get(field, "")
                require(type(path) is str and PATH.fullmatch(path) and path.endswith(".glb"),
                        f"{name} : chemin {field} invalide")
            require(len({piece["model"], piece["animated_model"], piece["diverging_model"]}) == 3,
                    f"{name} : modèles de poses confondus")
        else:
            require("animated_model" not in piece and "diverging_model" not in piece,
                    f"{name} : modèles mobiles inattendus")
        outline = piece.get("footprint")
        require(type(outline) is list and 3 <= len(outline) <= 64, f"{name} : empreinte invalide")
        for vertex in outline:
            point(vertex, name)
        if family == "decor":
            validate_decor(piece, name)
            continue
        require("lights" not in piece, f"{name} : lumières réservées aux décors")
        if family in ("road", "level_crossing"):
            validate_lanes(piece, name)
        else:
            require("lanes" not in piece, f"{name} : trajets réservés aux routes")
        if family == "road":
            validate_road(piece, name)
            continue
        require("traffic_lights" not in piece, f"{name} : feux réservés aux routes")
        if family == "level_crossing":
            validate_level_crossing(piece, name)
            continue
        require("barriers" not in piece and "warning_lights" not in piece,
                f"{name} : barrières réservées aux passages à niveau")
        ports = piece.get("ports")
        port_count = {"turnout": 3, "crossing": 4}.get(family, 2)
        require(type(ports) is list and len(ports) == port_count, f"{name} : nombre de ports")
        ids = {}
        for port in ports:
            key = port.get("id")
            require(type(key) is str and key not in ids, f"{name} : port dupliqué")
            point(port.get("point"), name)
            require(type(port.get("heading")) is int and 0 <= port["heading"] < 32,
                    f"{name} : tangente invalide")
            plates(port, "altitude_plates", name)
            ids[key] = port
        require("entry" in ids and ids["entry"]["point"] == [0, 0] and ids["entry"]["heading"] == 16
                and plates(ids["entry"], "altitude_plates", name) == 0,
                f"{name} : entrée non canonique")
        # Aiguillages et croisements restent à plat : leurs routes partagent la même voie.
        require(family not in ("turnout", "crossing") or
                all(plates(p, "altitude_plates", name) == 0 for p in ids.values()),
                f"{name} : aiguillage ou croisement en pente")
        g = piece.get("geometry")
        require(type(g) is dict, f"{name} : géométrie absente")
        if family == "straight":
            require(type(g.get("length")) in (float, int) and 0 < g["length"] <= 128,
                    f"{name} : longueur invalide")
            expected = (0, -g["length"], 0)
            require(set(ids) == {"entry", "exit"}, f"{name} : ports droits")
        elif family == "crossing":
            length = g.get("length")
            require(type(length) in (float, int) and 0 < length <= 128,
                    f"{name} : longueur de croisement invalide")
            require(set(ids) == {"entry", "exit", "west", "east"}, f"{name} : ports du croisement")
            # Croisement à 90° : deux voies droites de même longueur se coupant au milieu.
            for key, (x, z, heading) in (("west", (-length / 2, -length / 2, 24)),
                                         ("east", (length / 2, -length / 2, 8))):
                require(math.dist(ids[key]["point"], [x, z]) < 1e-8 and ids[key]["heading"] == heading,
                        f"{name} : port {key} incohérent")
            expected = (0, -length, 0)
        else:
            r = g.get("radius")
            steps = g.get("angle_steps")
            require(type(r) in (float, int) and 0 < r <= 64 and
                    type(steps) is int and 1 <= steps <= 8, f"{name} : rayon ou angle")
            angle = steps * math.pi / 16
            hand = g.get("hand", "right") if family == "turnout" else "right"
            require(hand in ("left", "right") and (family != "turnout" or "hand" in g),
                    f"{name} : sens d'aiguillage invalide")
            sign = 1 if hand == "right" else -1
            x = r * (1 - math.cos(angle))
            z = -r * math.sin(angle)
            if family == "turnout":
                lead, tail, length = (g.get(k) for k in ("lead", "tail", "main_length"))
                require(all(type(v) in (float, int) and v >= 0 for v in (lead, tail, length)),
                        f"{name} : paramètres d'aiguillage")
                x += tail * math.sin(angle)
                z -= lead + tail * math.cos(angle)
                require(length > 0 and length + 1e-8 >= -z, f"{name} : longueur directe trop courte")
                toe, heel, frog_half = (g.get(k) for k in ("toe", "heel", "frog_half"))
                require(all(type(v) in (float, int) and math.isfinite(v) and v > 0
                            for v in (toe, heel, frog_half)) and toe < heel,
                        f"{name} : paramètres des lames ou du cœur invalides")
                crossing, frog_z = frog_position(r, angle, lead, defaults["gauge"] / 2000)
                require(heel + frog_half < min(crossing, frog_z),
                        f"{name} : lames trop longues pour le cœur")
                require(frog_z + frog_half < length and crossing + frog_half < lead + r * angle + tail,
                        f"{name} : cœur hors de la pièce")
                direct = ids.get("straight")
                require(direct and direct["heading"] == 0 and
                        math.dist(direct["point"], [0, -length]) < 1e-8,
                        f"{name} : port direct incohérent")
                require(set(ids) == {"entry", "straight", "diverging"}, f"{name} : ports d'aiguillage")
            else:
                require(set(ids) == {"entry", "exit"}, f"{name} : ports courbes")
            expected = (sign * x, z, steps if sign > 0 else 32 - steps)
        exit_port = ids["diverging" if family == "turnout" else "exit"]
        require(math.dist(exit_port["point"], expected[:2]) < 1e-8 and
                exit_port["heading"] == expected[2], f"{name} : port divergent incohérent")
        states = piece.get("states", [])
        require(states == (["straight", "diverging"] if family == "turnout" else []),
                f"{name} : états invalides")
        require(piece.get("initial_state") == "straight" if family == "turnout" else
                "initial_state" not in piece, f"{name} : état initial")
        routes = piece.get("routes")
        require(type(routes) is list and len(routes) == (2 if family in ("turnout", "crossing") else 1),
                f"{name} : routes absentes")
        route_ids = set()
        for route in routes:
            require(route.get("id") not in route_ids and route.get("from") in ids and
                    route.get("to") in ids and route["from"] != route["to"] and
                    route.get("state") in (states if states else ["always"]),
                    f"{name} : route invalide")
            route_ids.add(route["id"])
            # Dénivelé de from vers to, égal à l'écart d'altitude des ports, pente bornée.
            rise = plates(route, "rise_plates", name)
            require(rise == plates(ids[route["to"]], "altitude_plates", name) -
                    plates(ids[route["from"]], "altitude_plates", name),
                    f"{name} : dénivelé incohérent avec les ports")
            require(abs(rise) * PLATE_HEIGHT <= MAX_ROUTE_GRADE * route_length(family, g, route) + 1e-12,
                    f"{name} : pente trop forte")
        require({r["state"] for r in routes} == (set(states) if states else {"always"}),
                f"{name} : états non couverts")
        if family == "crossing":
            require({(r["from"], r["to"]) for r in routes} == {("entry", "exit"), ("west", "east")},
                    f"{name} : routes du croisement")
        nodes = piece.get("mobile_nodes")
        require(nodes == (sorted(MOBILE) if family == "turnout" else []) or
                (family == "turnout" and set(nodes or []) == MOBILE and len(nodes) == 4),
                f"{name} : nœuds mobiles invalides")
    return len(pieces)


def validate_decor(piece, name):
    """Contrôle un décor : ni port ni route ni état, hauteur ; guirlande facultative (ampoules et
    boîtier) et lumières de nuit facultatives (P8.B2), dans la hauteur du décor."""
    for field in ("ports", "routes", "mobile_nodes"):
        require(piece.get(field) == [], f"{name} : {field} interdits pour un décor")
    require("states" not in piece and "initial_state" not in piece, f"{name} : états interdits")
    geometry = piece.get("geometry")
    require(type(geometry) is dict and set(geometry) == {"height"} and
            type(geometry["height"]) in (int, float) and
            0 < geometry["height"] <= MAX_DECOR_HEIGHT, f"{name} : hauteur de décor invalide")
    night = piece.get("night_lights")
    if night is not None:
        require(type(night) is list and 1 <= len(night) <= MAX_NIGHT_LIGHTS,
                f"{name} : lumières de nuit invalides")
        for light in night:
            require(type(light) is list and len(light) == 3 and
                    all(type(v) in (int, float) and math.isfinite(v) for v in light) and
                    abs(light[0]) <= 64 and abs(light[2]) <= 64 and
                    0 < light[1] <= geometry["height"], f"{name} : lumière de nuit hors du décor")
    lights = piece.get("lights")
    if lights is None:
        return
    require(type(lights) is dict and set(lights) == {"bulbs", "switch"}, f"{name} : lumières invalides")
    bulbs = lights["bulbs"]
    require(type(bulbs) is list and 1 <= len(bulbs) <= MAX_BULBS, f"{name} : ampoules invalides")
    for bulb in bulbs:
        require(type(bulb) is list and len(bulb) == 3 and
                all(type(v) in (int, float) and math.isfinite(v) for v in bulb) and
                abs(bulb[0]) <= 64 and abs(bulb[2]) <= 64 and 0 <= bulb[1] <= geometry["height"],
                f"{name} : ampoule hors du décor")
    point(lights["switch"], name)


def road_ports(geometry, name):
    """Ports attendus d'une route selon sa forme : (id, x, z, tangente) dans l'ordre stable."""
    shape = geometry.get("shape")
    require(shape in ROAD_SHAPES and geometry.get("width") == ROAD_WIDTH,
            f"{name} : forme ou largeur de route invalide")
    if shape == "curve":
        r, steps = geometry.get("radius"), geometry.get("angle_steps")
        require(type(r) in (int, float) and ROAD_WIDTH / 2 < r <= 64 and
                type(steps) is int and 1 <= steps <= 8, f"{name} : rayon ou angle de route")
        angle = steps * math.pi / 16
        return [("entry", 0, 0, 16), ("exit", r * (1 - math.cos(angle)), -r * math.sin(angle), steps)]
    length = geometry.get("length")
    require(type(length) in (int, float) and ROAD_WIDTH <= length <= 64,
            f"{name} : longueur de route invalide")
    ports = [("entry", 0, 0, 16), ("exit", 0, -length, 0)]
    if shape in ("cross", "roundabout"):
        ports.append(("west", -length / 2, -length / 2, 24))
    if shape in ("cross", "tee", "roundabout"):
        ports.append(("east", length / 2, -length / 2, 8))
    return ports


def validate_road(piece, name):
    """Contrôle une route : ports au sol de la forme déclarée, ni route ferroviaire ni état, feux
    tricolores réservés au carrefour (quatre têtes de trois lampes, deux axes alternés)."""
    for field in ("routes", "mobile_nodes"):
        require(piece.get(field) == [], f"{name} : {field} interdits pour une route")
    require("states" not in piece and "initial_state" not in piece, f"{name} : états interdits")
    geometry = piece.get("geometry")
    require(type(geometry) is dict, f"{name} : géométrie absente")
    expected = road_ports(geometry, name)
    ports = piece.get("ports")
    require(type(ports) is list and len(ports) == len(expected), f"{name} : nombre de ports")
    for port, (key, x, z, heading) in zip(ports, expected):
        require(port.get("id") == key and port.get("heading") == heading and
                "altitude_plates" not in port and math.dist(point(port.get("point"), name), [x, z]) < 1e-8,
                f"{name} : port {key} incohérent")
    heads = piece.get("traffic_lights")
    if geometry["shape"] != "cross":
        require(heads is None, f"{name} : feux réservés au carrefour")
        return
    require(type(heads) is list and len(heads) == 4 and
            sorted(h.get("axis") for h in heads) == [0, 0, 1, 1], f"{name} : feux invalides")
    for head in heads:
        lamps = head.get("lamps")
        require(set(head) == {"axis", "lamps"} and type(lamps) is list and len(lamps) == 3,
                f"{name} : tête de feu invalide")
        for lamp in lamps:
            require(type(lamp) is list and len(lamp) == 3 and
                    all(type(v) in (int, float) and math.isfinite(v) for v in lamp) and
                    abs(lamp[0]) <= 64 and abs(lamp[2]) <= 64 and 0 < lamp[1] <= MAX_LAMP_HEIGHT,
                    f"{name} : lampe invalide")
        # Rouge en haut, orange au milieu, vert en bas.
        require(lamps[0][1] > lamps[1][1] > lamps[2][1], f"{name} : ordre des lampes")


def validate_lanes(piece, name):
    """Contrôle les trajets des voitures (P8.A3) : de port à port, au milieu de la voie de
    droite à chaque bout, continus, ligne d'arrêt sur le trajet, feu d'un axe au carrefour."""
    ports = {p.get("id"): p for p in piece.get("ports", [])}
    lanes = piece.get("lanes")
    require(type(lanes) is list and lanes, f"{name} : trajets absents")
    shape = piece.get("geometry", {}).get("shape")
    for lane in lanes:
        require(type(lane) is dict and set(lane) <= {"from", "to", "points", "control", "gate", "axis"},
                f"{name} : trajet invalide")
        source, target = ports.get(lane.get("from")), ports.get(lane.get("to"))
        require(source is not None and target is not None and source is not target,
                f"{name} : ports du trajet")
        points = lane.get("points")
        require(type(points) is list and 2 <= len(points) <= MAX_LANE_POINTS,
                f"{name} : points du trajet")
        for vertex in points:
            point(vertex, name)
        length = 0.0
        for a, b in zip(points, points[1:]):
            step = math.dist(a, b)
            require(0 < step <= MAX_LANE_STEP, f"{name} : trajet discontinu")
            length += step

        def lane_point(port, inward):
            angle = port["heading"] * math.pi / 16
            d = (math.sin(angle), -math.cos(angle))
            if inward:
                d = (-d[0], -d[1])
            return [port["point"][0] - d[1] * LANE_OFFSET, port["point"][1] + d[0] * LANE_OFFSET]

        require(math.dist(points[0], lane_point(source, True)) < 1e-5 and
                math.dist(points[-1], lane_point(target, False)) < 1e-5,
                f"{name} : trajet hors de la voie de droite")
        control = lane.get("control")
        require(control in LANE_CONTROLS, f"{name} : règle de trajet inconnue")
        gate = lane.get("gate")
        # Seuls les trajets des droites et des virages n'ont pas de ligne d'arrêt.
        require((gate is None) == (shape in ("straight", "curve")),
                f"{name} : ligne d'arrêt incohérente")
        require(gate is None or (type(gate) in (int, float) and 0 < gate < length),
                f"{name} : ligne d'arrêt hors du trajet")
        require(("axis" in lane) == (control == "light") and
                (control != "light" or (lane["axis"] in (0, 1) and shape == "cross")),
                f"{name} : axe de feu invalide")


def lamp_point(value, name):
    """Valide un point 3D (X, Y, Z) au-dessus du sol, dans la portée d'une pièce."""
    require(type(value) is list and len(value) == 3 and
            all(type(v) in (int, float) and math.isfinite(v) for v in value) and
            abs(value[0]) <= 64 and abs(value[2]) <= 64 and 0 < value[1] <= MAX_LAMP_HEIGHT,
            f"{name} : point lumineux invalide")


def validate_level_crossing(piece, name):
    """Contrôle un passage à niveau (P8.A2) : voie droite entry → exit de length, route de
    road_length qui la croise au milieu (ports west et east, réservés aux routes), au sol, deux
    lisses de barrière et des feux clignotants."""
    g = piece.get("geometry")
    require(type(g) is dict and set(g) == {"length", "road_length", "width"} and
            g["width"] == ROAD_WIDTH, f"{name} : géométrie de passage à niveau")
    length, road = g["length"], g["road_length"]
    require(all(type(v) in (int, float) and ROAD_WIDTH <= v <= 64 for v in (length, road)),
            f"{name} : dimensions de passage à niveau")
    expected = [("entry", 0, 0, 16), ("exit", 0, -length, 0),
                ("west", -road / 2, -length / 2, 24), ("east", road / 2, -length / 2, 8)]
    ports = piece.get("ports")
    require(type(ports) is list and len(ports) == 4, f"{name} : nombre de ports")
    for port, (key, x, z, heading) in zip(ports, expected):
        require(port.get("id") == key and port.get("heading") == heading and
                "altitude_plates" not in port and math.dist(point(port.get("point"), name), [x, z]) < 1e-8,
                f"{name} : port {key} incohérent")
    require(piece.get("routes") == [{"id": "main", "from": "entry", "to": "exit", "state": "always"}],
            f"{name} : route de passage à niveau")
    require(piece.get("mobile_nodes") == [] and "states" not in piece and
            "initial_state" not in piece, f"{name} : états interdits")
    barriers = piece.get("barriers")
    require(type(barriers) is list and len(barriers) == 2, f"{name} : deux lisses attendues")
    for barrier in barriers:
        require(type(barrier) is dict and set(barrier) == {"pivot", "heading", "length"} and
                type(barrier["heading"]) is int and 0 <= barrier["heading"] < 32 and
                type(barrier["length"]) in (int, float) and 0 < barrier["length"] <= ROAD_WIDTH,
                f"{name} : lisse invalide")
        lamp_point(barrier["pivot"], name)
    lights = piece.get("warning_lights")
    require(type(lights) is list and 1 <= len(lights) <= MAX_WARNING_LIGHTS,
            f"{name} : feux clignotants invalides")
    for lamp in lights:
        lamp_point(lamp, name)


def main():
    """Exécute le contrôle et retourne un code non nul si une définition est invalide."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("catalog", type=Path)
    args = parser.parse_args()
    data = json.loads(args.catalog.read_text(encoding="utf-8"), object_pairs_hook=reject_duplicates,
                      parse_constant=lambda value: (_ for _ in ()).throw(ValueError(value)))
    print(f"Catalogue valide : {validate(data)} définitions")


if __name__ == "__main__":
    main()
