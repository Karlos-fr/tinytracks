#!/usr/bin/env python3
"""@file generate_benchmark.py
@brief Génère et vérifie une scène de charge déterministe pour P0.09.
"""

import argparse
import hashlib
import json
from pathlib import Path


SEED = 20261201
SIDE = 26
SPACING = 32
LOOPS = 10
DECORATIONS_PER_LOOP = 200
VEHICLES_PER_TRAIN = 5


def perimeter():
    """Construit un parcours fermé de cent cellules distinctes.
    @param none Aucun paramètre.
    @return Liste ordonnée des positions X/Z.
    """
    return (
        [(x, 0) for x in range(SIDE)]
        + [(SIDE - 1, z) for z in range(1, SIDE)]
        + [(x, SIDE - 1) for x in range(SIDE - 2, -1, -1)]
        + [(0, z) for z in range(SIDE - 2, 0, -1)]
    )


def generate():
    """Produit le scénario de référence en coordonnées de grille.
    @param none Aucun paramètre.
    @return Dictionnaire sérialisable du scénario de charge.
    """
    rails = []
    decorations = []
    trains = []
    route = perimeter()
    for loop in range(LOOPS):
        ox = (loop % 5) * SPACING
        oz = (loop // 5) * SPACING
        for index, (x, z) in enumerate(route):
            before = route[index - 1]
            after = route[(index + 1) % len(route)]
            ports = [[before[0] - x, before[1] - z], [after[0] - x, after[1] - z]]
            straight = ports[0][0] == -ports[1][0] and ports[0][1] == -ports[1][1]
            rails.append({
                "id": f"rail_{loop}_{index}",
                "cell": [ox + x, 0, oz + z],
                "kind": "straight" if straight else "curve",
                "ports_xz": ports,
                "loop": loop,
                "index": index,
            })
        for index in range(DECORATIONS_PER_LOOP):
            # Permutation bijective des 576 cellules intérieures.
            cell = (SEED + loop * 17 + index * 37) % ((SIDE - 2) ** 2)
            x, z = cell % (SIDE - 2) + 1, cell // (SIDE - 2) + 1
            kind = ("tree", "house", "lamp", "gift")[index % 4]
            decorations.append({
                "id": f"decor_{loop}_{index}",
                "cell": [ox + x, 0, oz + z],
                "kind": kind,
                "yaw_quarter_turns": (SEED + loop + index) % 4,
            })
        trains.append({
            "id": f"train_{loop}",
            "loop": loop,
            "head_index": 12,
            "vehicle_kinds": ["locomotive"] + ["wagon"] * (VEHICLES_PER_TRAIN - 1),
            "speed_cells_per_second": 2,
        })
    return {
        "fixture_version": 1,
        "seed": SEED,
        "coordinate_system": "grid_x_y_z",
        "rails": rails,
        "decorations": decorations,
        "trains": trains,
        "environment": {"hour": 21, "weather": "snow", "intensity": 0.5},
        "camera": {"target_cell": [76.5, 0, 28.5], "yaw_degrees": 35, "pitch_degrees": 65},
    }


def validate(scene):
    """Vérifie les quantités, occupations et raccords du scénario.
    @param scene Scénario de charge à vérifier.
    @return Aucun (void) ; lève ValueError en cas de non-conformité.
    """
    rails, decorations, trains = scene["rails"], scene["decorations"], scene["trains"]
    if (len(rails), len(decorations), len(trains)) != (1000, 2000, 10):
        raise ValueError("Quantités inattendues.")
    objects = rails + decorations
    if len({tuple(obj["cell"]) for obj in objects}) != len(objects):
        raise ValueError("Cellules occupées plusieurs fois.")
    if len({obj["id"] for obj in objects + trains}) != len(objects) + len(trains):
        raise ValueError("Identifiants dupliqués.")
    for loop in range(LOOPS):
        route = [rail for rail in rails if rail["loop"] == loop]
        if len(route) != 100 or sum(rail["kind"] == "curve" for rail in route) != 4:
            raise ValueError("Boucle incomplète.")
        for index, rail in enumerate(route):
            following = route[(index + 1) % len(route)]
            dx = following["cell"][0] - rail["cell"][0]
            dz = following["cell"][2] - rail["cell"][2]
            if abs(dx) + abs(dz) != 1 or [dx, dz] not in rail["ports_xz"] or [-dx, -dz] not in following["ports_xz"]:
                raise ValueError("Raccord non réciproque.")
    if {train["loop"] for train in trains} != set(range(LOOPS)):
        raise ValueError("Distribution des trains invalide.")
    for train in trains:
        if len(train["vehicle_kinds"]) != VEHICLES_PER_TRAIN or not 4 <= train["head_index"] < 100:
            raise ValueError("Composition ou position initiale invalide.")


def encode(scene):
    """Sérialise le scénario dans un format stable.
    @param scene Scénario de charge.
    @return Octets UTF-8 du JSON canonique.
    """
    return (json.dumps(scene, ensure_ascii=False, sort_keys=True, separators=(",", ":")) + "\n").encode("utf-8")


def main():
    """Génère le fichier et vérifie sa reproductibilité.
    @param none Aucun paramètre.
    @return Aucun (void).
    """
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    scene = generate()
    validate(scene)
    data = encode(scene)
    if data != encode(generate()):
        raise RuntimeError("Génération non reproductible.")
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(data)
    validate(json.loads(args.output.read_bytes()))
    print("1000 rails, 2000 décors, 10 trains, 50 véhicules ; validation OK.")
    print("SHA256:", hashlib.sha256(data).hexdigest())


if __name__ == "__main__":
    main()
