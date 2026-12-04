#!/usr/bin/env python3
"""@file test_rail_catalog.py
@brief Vérifie les définitions du catalogue et ses principaux refus.
"""
import copy
import json
import math
import sys
from pathlib import Path

from validate_rail_catalog import validate

PIECES = 93
"""Nombre de définitions du catalogue livré (N6 compris)."""


def ramp(data, rise):
    """Transforme le droit en rampe montant de rise plaques, port et route cohérents."""
    data["pieces"][0]["ports"][1]["altitude_plates"] = rise
    data["pieces"][0]["routes"][0]["rise_plates"] = rise


def decor(data):
    """Retourne la définition du sapin de Noël dans un catalogue chargé."""
    return next(piece for piece in data["pieces"] if piece["id"] == "decor.xmas_tree")


def road(data, piece_id):
    """Retourne la définition d'une route dans un catalogue chargé."""
    return next(piece for piece in data["pieces"] if piece["id"] == piece_id)


def main():
    """Exécute les cas positifs et les mutations invalides sans dépendance tierce."""
    path = Path(__file__).resolve().parents[1] / "assets" / "rail_catalog.json"
    data = json.loads(path.read_text(encoding="utf-8"))
    assert validate(data) == PIECES
    for locale in ('fr', 'en'):
        messages=json.loads((path.parent/'i18n'/f'{locale}.json').read_text(encoding='utf-8'))
        assert all(piece['name_key'] in messages for piece in data['pieces']), f'Traductions {locale} incomplètes'
    cases = [
        lambda d: d["pieces"][1].update(id=d["pieces"][0]["id"]),
        lambda d: d["pieces"][1]["ports"][1]["point"].__setitem__(0, 0.0),
        lambda d: d["pieces"][2]["ports"][2].update(heading=3),
        lambda d: d["pieces"][3]["geometry"].update(main_length=0.1),
        lambda d: d["pieces"][2]["routes"][1].update(to="missing"),
        lambda d: d["pieces"][2]["mobile_nodes"].pop(),
        lambda d: d["pieces"][2].update(animated_model="../bad.glb"),
        lambda d: d["pieces"][2].update(model=d["pieces"][2]["animated_model"]),
        lambda d: d["pieces"][2]["geometry"].update(heel=10),
        lambda d: d["pieces"][0].update(model="../evil.glb"),
        lambda d: d["pieces"][0]["ports"][1].update(heading=32),
        lambda d: d["pieces"][0]["footprint"].append([float("nan"), 0]),
        lambda d: d.update(schema_version=99),
        lambda d: d["pieces"][2].update(initial_state="missing"),
        # Aiguillage gauche déclaré avec la sortie d'un aiguillage droit.
        lambda d: d["pieces"][2]["ports"][2].update(heading=2),
        lambda d: d["pieces"][3]["geometry"].pop("hand"),
        lambda d: d["pieces"][3]["geometry"].update(hand="left"),
        # Croisement : port latéral déplacé, route croisée détournée, port manquant.
        lambda d: d["pieces"][4]["ports"][2]["point"].__setitem__(1, -0.9),
        lambda d: d["pieces"][4]["routes"][1].update(to="exit"),
        lambda d: d["pieces"][4]["ports"].pop(),
        # Relief (P6.C) : dénivelé sans port cohérent, valeurs non entières ou hors bornes,
        # entrée surélevée, pente trop forte, aiguillage et croisement en pente.
        lambda d: d["pieces"][0]["routes"][0].update(rise_plates=4),
        lambda d: d["pieces"][0]["ports"][1].update(altitude_plates=4),
        lambda d: ramp(d, 4.5),
        lambda d: ramp(d, True),
        lambda d: ramp(d, "4"),
        lambda d: ramp(d, 41),
        lambda d: ramp(d, 11),
        lambda d: d["pieces"][0]["ports"][0].update(altitude_plates=1),
        lambda d: (d["pieces"][2]["ports"][1].update(altitude_plates=4),
                   d["pieces"][2]["routes"][0].update(rise_plates=4)),
        lambda d: (d["pieces"][4]["ports"][1].update(altitude_plates=1),
                   d["pieces"][4]["routes"][0].update(rise_plates=1)),
        # Rampe livrée (P6.D) : montée sans port cohérent, port haut sans dénivelé, pente trop forte.
        lambda d: d["pieces"][5]["routes"][0].update(rise_plates=3),
        lambda d: d["pieces"][5]["ports"][1].update(altitude_plates=0),
        lambda d: (d["pieces"][5]["ports"][1].update(altitude_plates=11),
                   d["pieces"][5]["routes"][0].update(rise_plates=11)),
        # Décor (P8.A1) : ni port ni route, lumières complètes et dans sa hauteur, préfixe exact.
        lambda d: decor(d)["ports"].append(copy.deepcopy(d["pieces"][0]["ports"][0])),
        lambda d: decor(d)["routes"].append({"id": "main", "from": "entry", "to": "exit",
                                             "state": "always"}),
        # Guirlande facultative (P8.B2) mais complète : boîtier exigé avec les ampoules.
        lambda d: decor(d)["lights"].pop("switch"),
        lambda d: decor(d)["lights"].update(bulbs=[]),
        lambda d: decor(d)["lights"]["bulbs"].append([0.0, 99.0, 0.0]),
        lambda d: decor(d)["lights"]["bulbs"].append([0.0, float("nan"), 0.0]),
        lambda d: decor(d)["geometry"].update(height=0),
        lambda d: decor(d).update(id="rail.xmas_tree", name_key="rail.xmas_tree"),
        lambda d: d["pieces"][0].update(lights=copy.deepcopy(decor(d)["lights"])),
        # Routes (P8.A2) : préfixe, forme, ports de la forme, au sol, sans route ferroviaire,
        # feux réservés au carrefour, complets et dans l'ordre rouge, orange, vert.
        lambda d: road(d, "road.straight").update(family="straight"),
        lambda d: road(d, "road.straight")["geometry"].update(shape="spiral"),
        lambda d: road(d, "road.straight")["geometry"].update(width=3),
        lambda d: road(d, "road.straight")["ports"][1]["point"].__setitem__(1, -3.0),
        lambda d: road(d, "road.curve")["ports"][1].update(heading=2),
        lambda d: road(d, "road.tee_stop")["ports"].pop(),
        lambda d: road(d, "road.roundabout")["ports"][2].update(id="north"),
        lambda d: road(d, "road.straight")["ports"][1].update(altitude_plates=4),
        lambda d: road(d, "road.straight")["routes"].append(
            copy.deepcopy(d["pieces"][0]["routes"][0])),
        lambda d: road(d, "road.cross_lights").pop("traffic_lights"),
        lambda d: road(d, "road.cross_lights")["traffic_lights"].pop(),
        lambda d: road(d, "road.cross_lights")["traffic_lights"][0].update(axis=1),
        lambda d: road(d, "road.cross_lights")["traffic_lights"][0]["lamps"].reverse(),
        lambda d: road(d, "road.cross_lights")["traffic_lights"][0]["lamps"][0].__setitem__(
            1, float("nan")),
        lambda d: road(d, "road.straight").update(
            traffic_lights=copy.deepcopy(road(d, "road.cross_lights")["traffic_lights"])),
        lambda d: d["pieces"][0].update(
            traffic_lights=copy.deepcopy(road(d, "road.cross_lights")["traffic_lights"])),
        # Virages aux rayons des rails : angle hors bornes, rayon plus petit que la demi-chaussée.
        lambda d: road(d, "road.curve_r32")["geometry"].update(angle_steps=9),
        lambda d: road(d, "road.curve_r32")["geometry"].update(radius=2),
        # Passage à niveau : ports, route, en pente, lisses et feux, réservés à sa famille.
        lambda d: road(d, "rail.level_crossing")["ports"][2]["point"].__setitem__(1, -2.0),
        lambda d: road(d, "rail.level_crossing")["ports"][1].update(altitude_plates=4),
        lambda d: road(d, "rail.level_crossing")["routes"][0].update(to="east"),
        lambda d: road(d, "rail.level_crossing")["barriers"].pop(),
        lambda d: road(d, "rail.level_crossing")["barriers"][0].update(heading=32),
        lambda d: road(d, "rail.level_crossing")["barriers"][0]["pivot"].__setitem__(1, -1.0),
        lambda d: road(d, "rail.level_crossing").update(warning_lights=[]),
        lambda d: road(d, "rail.level_crossing").update(id="road.level_crossing",
                                                         name_key="road.level_crossing"),
        lambda d: d["pieces"][0].update(
            barriers=copy.deepcopy(road(d, "rail.level_crossing")["barriers"])),
        # Trajets des voitures (P8.A3) : absents, port inconnu, départ hors de la voie de droite,
        # trou, règle inconnue, feu sans axe ou hors carrefour, ligne hors du trajet, sur un rail.
        lambda d: road(d, "road.straight").pop("lanes"),
        lambda d: road(d, "road.straight")["lanes"][0].update(to="west"),
        lambda d: road(d, "road.straight")["lanes"][0]["points"][0].__setitem__(0, -1.0),
        lambda d: road(d, "road.straight")["lanes"][0]["points"].pop(5),
        lambda d: road(d, "road.tee_stop")["lanes"][0].update(control="honk"),
        lambda d: road(d, "road.cross_lights")["lanes"][0].pop("axis"),
        lambda d: road(d, "road.tee_stop")["lanes"][0].update(control="light", axis=0),
        lambda d: road(d, "road.tee_stop")["lanes"][4].update(gate=99.0),
        lambda d: d["pieces"][0].update(lanes=copy.deepcopy(road(d, "road.straight")["lanes"])),
        # Lampadaire (P8.B2) : lumière de nuit dans la hauteur du décor, liste non vide.
        lambda d: road(d, "decor.street_lamp")["night_lights"][0].__setitem__(1, 9.0),
        lambda d: road(d, "decor.street_lamp").update(night_lights=[]),
        lambda d: road(d, "decor.street_lamp")["night_lights"][0].__setitem__(0, float("nan")),
    ]
    for index, mutate in enumerate(cases):
        sample = copy.deepcopy(data)
        mutate(sample)
        try:
            validate(sample)
        except ValueError:
            continue
        raise AssertionError(f"Mutation {index} acceptée à tort")
    # Une rampe à 10 % (4 plaques sur 2 unités), cohérente, est acceptée dans les deux sens.
    sample = copy.deepcopy(data)
    ramp(sample, 4)
    assert validate(sample) == PIECES
    descending = copy.deepcopy(data)
    ramp(descending, -4)
    assert validate(descending) == PIECES
    # Seule la rampe livrée rail.ramp a du dénivelé : droit de 2 unités qui monte de 4 plaques,
    # même tracé en plan, mêmes ports et même empreinte que rail.straight.
    ramp_piece = next(piece for piece in data["pieces"] if piece["id"] == "rail.ramp")
    straight = data["pieces"][0]
    assert ramp_piece["family"] == "straight" and ramp_piece["geometry"] == straight["geometry"]
    assert ramp_piece["footprint"] == straight["footprint"]
    assert [(p["id"], p["point"], p["heading"], p.get("altitude_plates", 0)) for p in ramp_piece["ports"]] ==         [("entry", [0, 0], 16, 0), ("exit", [0, -2], 0, 4)]
    assert [r.get("rise_plates", 0) for r in ramp_piece["routes"]] == [4]
    flat = [piece for piece in data["pieces"] if piece["id"] != "rail.ramp"]
    # Routes (P8.A2) : formes au sol de 4 unités de large, virages aux rayons et angles des
    # courbes ferroviaires, douze lampes au carrefour.
    roads = [piece for piece in data["pieces"] if piece["family"] == "road"]
    assert [piece["geometry"]["shape"] for piece in roads] == [
        "straight"] + ["curve"] * 8 + ["cross", "tee", "roundabout"]
    for studs in (32, 40, 56, 72, 88, 104, 120):
        rail_curve = road(data, f"rail.curve_r{studs}")["geometry"]
        road_curve = road(data, f"road.curve_r{studs}")["geometry"]
        assert road_curve["radius"] == rail_curve["radius"]
        assert road_curve["angle_steps"] == rail_curve["angle_steps"]
    assert sum(3 * len(piece.get("traffic_lights", [])) for piece in roads) == 12
    assert all(port.get("altitude_plates", 0) == 0 for piece in flat for port in piece["ports"])
    assert all(route.get("rise_plates", 0) == 0 for piece in flat for route in piece["routes"])
    # La courbe R56 suit la R40 avec un rayon de 7 unités (56 studs) : même angle de 22,5°,
    # 16 pièces par cercle, et voie parallèle à la R40 à 2 unités d'entraxe.
    r56 = next(piece for piece in data["pieces"] if piece["id"] == "rail.curve_r56")
    assert r56["family"] == "curve" and r56["geometry"] == {"radius": 7.0, "angle_steps": 2}
    exit_port = next(port for port in r56["ports"] if port["id"] == "exit")
    angle = math.radians(22.5)
    assert exit_port["heading"] == 2
    assert math.isclose(exit_port["point"][0], 7.0 * (1.0 - math.cos(angle)), abs_tol=1e-12)
    assert math.isclose(exit_port["point"][1], -7.0 * math.sin(angle), abs_tol=1e-12)
    # Autres courbes TrixBrix (P6.J) : R32 à 16 pièces par cercle, R72 à R120 à 32 pièces par
    # cercle (11,25°), toutes de rayon studs / 8 unités.
    for studs, steps in ((32, 2), (72, 1), (88, 1), (104, 1), (120, 1)):
        curve = next(piece for piece in data["pieces"] if piece["id"] == f"rail.curve_r{studs}")
        radius = studs / 8
        assert curve["family"] == "curve" and curve["geometry"] == {"radius": radius,
                                                                   "angle_steps": steps}
        out = next(port for port in curve["ports"] if port["id"] == "exit")
        turn = math.radians(11.25 * steps)
        assert out["heading"] == steps
        assert math.isclose(out["point"][0], radius * (1.0 - math.cos(turn)), abs_tol=1e-12)
        assert math.isclose(out["point"][1], -radius * math.sin(turn), abs_tol=1e-12)
    # Sapin de Noël (P8.A1) : décor sans port, ampoules dans sa hauteur, boîtier au sol.
    tree = decor(data)
    assert tree["family"] == "decor" and tree["ports"] == [] and tree["routes"] == []
    assert len(tree["lights"]["bulbs"]) == 40
    assert all(0 < bulb[1] < tree["geometry"]["height"] for bulb in tree["lights"]["bulbs"])
    # Arbres (N4.2) : six essences, le buisson et la tuile « au hasard », décors sans lumière.
    trees = [piece for piece in data["pieces"] if piece["id"].startswith("decor.tree_")]
    assert [piece["id"] for piece in trees] == [
        f"decor.tree_{name}" for name in ("oak", "birch", "poplar", "fruit", "fir",
                                          "umbrella_pine", "bush", "random")]
    assert all(piece["family"] == "decor" and "lights" not in piece and
               piece["model"] == f"assets/models/{piece['id'].replace('.', '_')}.glb"
               for piece in trees)
    # Aiguillages simples (N5.1) : gauche et droit pour chaque rayon de courbe, voie directe de
    # longueur paire, branche qui tourne du pas de la courbe de son rayon puis se prolonge droite.
    for studs in (32, 40, 56, 72, 88, 104, 120):
        curve = road(data, f"rail.curve_r{studs}")["geometry"]
        for hand, sign in (("left", -1), ("right", 1)):
            turnout = road(data, f"rail.turnout_r{studs}_{hand}")
            g = turnout["geometry"]
            assert g["radius"] == curve["radius"] and g["angle_steps"] == curve["angle_steps"]
            assert g["main_length"] % 2 == 0 and g["tail"] > 0
            out = turnout["ports"][2]
            assert out["heading"] == (sign * curve["angle_steps"]) % 32
            # Branche nettement séparée de la voie directe à son raccord (bandes de 1 unité).
            assert abs(out["point"][0]) > 1.1
    turnout_cases = [
        lambda d: road(d, "rail.turnout_r72_right")["geometry"].update(main_length=7.0),
        lambda d: road(d, "rail.turnout_r56_left")["ports"][2]["point"].__setitem__(0, -1.0),
        lambda d: road(d, "rail.turnout_r120_right")["geometry"].update(kind="spiral"),
        lambda d: road(d, "rail.turnout_r32_right")["routes"][1].update(state="left"),
        lambda d: road(d, "rail.turnout_r32_right").update(diverging_right_model="assets/models/x.glb"),
        # Variantes N5.2 à N5.5 : sens interdit au symétrique, état inconnu, troisième pose
        # absente du triple, rayon intérieur hors entraxe, diagonale qui manque la voie parallèle.
        lambda d: road(d, "rail.turnout_wye_r40")["geometry"].update(hand="left"),
        lambda d: road(d, "rail.turnout_wye_r32")["routes"][0].update(state="left"),
        lambda d: road(d, "rail.turnout_three_way_r40").pop("diverging_right_model"),
        lambda d: road(d, "rail.turnout_three_way_r40").update(states=["straight", "diverging", "diverging_right"]),
        lambda d: road(d, "rail.turnout_curved_r72_r56_left")["geometry"].update(inner_radius=8.0),
        lambda d: road(d, "rail.turnout_curved_r88_r72_right")["geometry"].update(angle_steps=4),
        lambda d: road(d, "rail.crossover_r40_right")["geometry"].update(spacing=2.5),
        lambda d: road(d, "rail.crossover_r40_left")["ports"][2]["point"].__setitem__(0, 2.0),
        # Pièces en réseau (N6) : tronçon qui manque son port, état inconnu ou hors ordre,
        # levier absent, pose manquante ou en trop, port sans route, champ inconnu.
        lambda d: road(d, "rail.slip_double_r40_left")["geometry"]["paths"][2][0].__setitem__(1, 2.0),
        lambda d: road(d, "rail.slip_double_r40_left")["routes"][2].update(state="left"),
        lambda d: road(d, "rail.slip_double_r40_left").update(states=["diverging", "straight"]),
        lambda d: road(d, "rail.slip_single_r40_right")["geometry"].pop("lever"),
        lambda d: road(d, "rail.slip_single_r40_right").pop("diverging_model"),
        lambda d: road(d, "rail.slip_single_r40_right").update(diverging_far_model="assets/models/x.glb"),
        lambda d: road(d, "rail.slip_single_r40_right")["ports"].append(
            {"id": "spare", "point": [4.0, -1.0], "heading": 8}),
        lambda d: road(d, "rail.slip_single_r40_right")["geometry"].update(radius=5.0),
        lambda d: road(d, "rail.slip_single_r40_left")["geometry"]["paths"][0].append(["arc", 5.0, 9, 1]),
        # Communications N6.2 : quatrième pose manquante, état d'une route d'une combinaison.
        lambda d: road(d, "rail.crossover_double_r40").pop("diverging_far_model"),
        lambda d: road(d, "rail.crossover_giant_r40_left")["routes"][5].update(state="always"),
        lambda d: road(d, "rail.crossover_giant_r40_right").update(diverging_far_model=road(d, "rail.crossover_giant_r40_right")["diverging_model"]),
        # Faisceau N6.3 : diagonale raccourcie, troisième pose absente.
        lambda d: road(d, "rail.yard_r40_left")["geometry"]["paths"][2][2].__setitem__(1, 8.0),
        lambda d: road(d, "rail.yard_r40_right").pop("diverging_right_model"),
        # Virage compact N6.4 : quart de cercle raccourci, droit final qui manque sa sortie.
        lambda d: road(d, "rail.compact_curve_r40_r88_left")["geometry"]["paths"][1][0].__setitem__(2, 7),
        lambda d: road(d, "rail.compact_curve_r40_r88_right")["geometry"]["paths"][0][2].__setitem__(1, 5.0),
        # Embranchements N6.5 : branche du T au mauvais rayon, sortie du double Y déplacée.
        lambda d: road(d, "rail.tee_r40_r56_left")["geometry"]["paths"][0][1].__setitem__(1, 7.0),
        lambda d: road(d, "rail.double_wye_r40_r56")["ports"][1]["point"].__setitem__(0, 1.0),
        # Croisements N6.6 : route commandée sans levier, branche raccourcie, port orphelin,
        # pose déviée sur un croisement.
        lambda d: road(d, "rail.crossing_45")["routes"][1].update(state="diverging"),
        lambda d: road(d, "rail.crossing_22")["geometry"]["paths"][1][0].__setitem__(1, 5.0),
        lambda d: road(d, "rail.crossing_star")["ports"].append(
            dict(road(d, "rail.crossing_star")["ports"][0], id="spare")),
        lambda d: road(d, "rail.crossing_long_90").update(diverging_model="assets/models/x.glb"),
        # Croisements traversants N6.7 : arc raccourci, rayon changé, route sans arc.
        lambda d: road(d, "rail.crossing_curve_r40")["geometry"]["paths"][1][0].__setitem__(2, 3),
        lambda d: road(d, "rail.crossing_arcs_r56")["geometry"]["paths"][0][0].__setitem__(1, 5.0),
        lambda d: road(d, "rail.crossing_arcs_r40")["geometry"]["paths"].__setitem__(1, [["line", 3.0]]),
        # Entraxe réduit N6.8 : branche qui manque sa sortie, voie parallèle décalée, état absent.
        lambda d: road(d, "rail.close_turnout_r40_left")["geometry"]["paths"][1][4].__setitem__(1, 0.9),
        lambda d: road(d, "rail.close_crossover_r40_right")["ports"][2]["point"].__setitem__(0, 2.0),
        lambda d: road(d, "rail.close_three_way_r40").update(states=["straight", "diverging"]),
        # Section de dételage N6.9 : drapeau non booléen, dételeur hors des droits.
        lambda d: road(d, "rail.uncoupler")["geometry"].update(uncoupler="yes"),
        lambda d: road(d, "rail.curve_r40")["geometry"].update(uncoupler=True),
    ]
    for index, mutate in enumerate(turnout_cases):
        sample = copy.deepcopy(data)
        mutate(sample)
        try:
            validate(sample)
        except ValueError:
            continue
        raise AssertionError(f"Mutation d'aiguillage {index} acceptée à tort")
    cases.extend(turnout_cases)
    print(f"Catalogue : {PIECES} définitions valides dont les aiguillages simples R32 à R120 et leurs variantes (symétriques, courbes, triple, communications), les pièces complexes N6, la rampe, sept courbes R32 à R120, le sapin, le lampadaire, huit arbres, douze routes et le passage à niveau, rampe de test acceptée, "
          f"{len(cases)} mutations rejetées")
    return 0


if __name__ == "__main__":
    sys.exit(main())
