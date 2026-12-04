#!/usr/bin/env python3
"""@file turnout_kit.py
@brief Produit les variantes d'aiguillages N5 (symétrique, courbe, triple et communication) à
partir des routes décrites par turnout_layout, avec lames, tringle et levier animés.

Les ports et les routes viennent de turnout_layout (tools/validate_rail_catalog.py), la même
définition que le catalogue et le lecteur C++. Les aiguillages simples restent produits par
animate_turnout.py ; la communication assemble deux aiguillages simples de ce générateur.
"""
import argparse
import json
import math
from pathlib import Path

import numpy as np
import trimesh as tm
from shapely import LineString, Point, Polygon, unary_union

import animate_turnout as simple
import generate as rail_generator
from catalog_source import load_catalog, validator, verify_export_ports
from generate import Model, box, frame, half_station, sweep

MOBILE = simple.MOBILE
"""Nœuds mobiles exportés, communs à tous les aiguillages (blade_direct, blade_diverging,
throwbar, lever)."""
CUT = 0.07
"""Demi-vide d'une file de rail interrompue au croisement d'une autre (tête et ornière), en
unités."""
STAGGER = 0.3
"""Décalage des lames de la seconde voie intérieure d'un même côté (aiguillage triple), en
unités, pour que deux lames ne se superposent pas."""
SPLIT_MARGIN = 0.05
"""Jeu minimal entre les traverses de deux voies avant qu'elles aient leurs propres traverses."""
KINDS = ("wye", "curved", "three_way", "crossover")
"""Variantes N5 produites ici ; les pièces en réseau N6 (kind network) relèvent de network_kit."""
CLOSED, OPEN = 0.025, 0.052
"""Course latérale d'une lame à la pointe : appliquée fermée, puis ouverte en plus (comme
animate_turnout.blade)."""


def route_path(segments, start=(0.0, 0.0, 0.0)):
    """Construit la trajectoire s -> (x, z, cap) d'une suite de tronçons du validateur.

    Mêmes formules que walk (tools/validate_rail_catalog.py) et que generate.curve : cap horaire
    depuis -Z, sens +1 vers la droite. Retourne la fonction et la longueur développée.
    """
    walk = validator().walk
    length = validator().segment_length
    parts = []
    x, z, angle = start
    origin = 0.0
    for segment in segments:
        parts.append((origin, segment, x, z, angle))
        x, z, angle = walk([segment], x, z, angle)
        origin += length(segment)
    total = origin

    def path(s):
        s = min(max(s, 0.0), total)
        for begin, segment, px, pz, pa in reversed(parts):
            if s >= begin - 1e-12:
                local = s - begin
                break
        if segment[0] == "line":
            return px + local * math.sin(pa), pz - local * math.cos(pa), pa
        radius, turn = segment[1], segment[3]
        heading = pa + turn * local / radius
        cx = px + turn * radius * math.cos(pa)
        cz = pz + turn * radius * math.sin(pa)
        return cx - turn * radius * math.cos(heading), cz - turn * radius * math.sin(heading), heading

    return path, total


class Track:
    """Une route de l'aiguillage : trajectoire, longueur et état du levier qui l'ouvre."""

    def __init__(self, route, ports):
        key, source, _, state, segments = route
        start = ports[source]
        self.key, self.state = key, state
        self.path, self.length = route_path(segments, (start[1], start[2],
                                                       ((start[3] + 16) % 32) * math.pi / 16))


def lateral(spine, q, track):
    """Écart latéral signé (vers la droite) de la route au droit de la station q de l'épine,
    et paramètre de la route en ce point (recherche par dichotomie)."""
    sx, sz, st = spine(q)
    tangent = np.array([math.sin(st), -math.cos(st)])
    normal = np.array([math.cos(st), math.sin(st)])
    low, high = 0.0, track.length
    along = lambda s: float(np.dot(np.array(track.path(s)[:2]) - (sx, sz), tangent))
    if along(high) < 0:
        low = high
    else:
        for _ in range(60):
            middle = (low + high) / 2
            if along(middle) < 0:
                low = middle
            else:
                high = middle
    s = (low + high) / 2
    return float(np.dot(np.array(track.path(s)[:2]) - (sx, sz), normal)), s


def rectangle(path, s, depth, width=None):
    """Contour d'une traverse centrée sur la station s d'une trajectoire."""
    width = rail_generator.WIDTH if width is None else width
    x, z, t = path(s)
    n = np.array([math.cos(t), math.sin(t)])
    v = np.array([math.sin(t), -math.cos(t)])
    c = np.array([x, z])
    return Polygon([c + a * width / 2 * n + b * depth / 2 * v
                    for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))])


class Kit:
    """Assemble un aiguillage à plusieurs routes depuis sa description turnout_layout."""

    def __init__(self, piece, defaults):
        simple_defaults(defaults)
        self.piece = piece
        self.geometry = piece["geometry"]
        self.layout = validator().turnout_layout(self.geometry)
        # Les variantes à sens sont construites à droite puis reflétées pour le sens gauche.
        if self.geometry.get("hand") == "left":
            mirrored = dict(self.geometry, hand="right")
            self.layout = validator().turnout_layout(mirrored)
        self.ports = {port[0]: port for port in self.layout["ports"]}
        self.tracks = [Track(route, self.ports) for route in self.layout["routes"]]
        self.toe, self.heel = self.geometry["toe"], self.geometry["heel"]
        self.g = rail_generator.GAUGE / 2
        kind = self.layout["kind"]
        self.spine = self.tracks[0].path if kind == "curved" else rail_generator.straight
        self.spine_length = self.tracks[0].length if kind == "curved" else max(
            -port[2] for port in self.layout["ports"])
        self.rails = self.classify()
        self.crossings = self.find_crossings()

    def classify(self):
        """Repère les deux files extérieures continues et les files intérieures à lames."""
        probe = lambda track: track.path(min(2.0, track.length))[0]
        order = sorted(range(len(self.tracks)), key=lambda i: probe(self.tracks[i]))
        rails = []
        for side, offset in ((-1, -self.g), (1, self.g)):
            ranked = order if side < 0 else order[::-1]
            for rank, index in enumerate(ranked):
                rails.append({"track": index, "offset": offset, "stock": rank == 0,
                              "rank": rank})
        return rails

    def polyline(self, rail, start, end, step=0.01):
        """Échantillonne l'axe d'une file de rail entre deux stations."""
        track = self.tracks[rail["track"]]
        stations = np.linspace(start, end, max(2, math.ceil((end - start) / step) + 1))
        return stations, [frame(track.path, s, rail["offset"])[0][[0, 2]] for s in stations]

    def blade_range(self, rail):
        """Pointe et talon d'une lame, décalés pour la seconde file intérieure d'un côté."""
        shift = STAGGER * max(0, rail["rank"] - 1)
        return self.toe + shift, self.heel + shift

    def find_crossings(self):
        """Croisements entre files intérieures : la première route reste continue, l'autre est
        interrompue de CUT de part et d'autre de la file continue."""
        inner = [rail for rail in self.rails if not rail["stock"]]
        crossings = []
        for i, through in enumerate(inner):
            for cut in inner[i + 1:]:
                if through["track"] == cut["track"]:
                    continue
                _, a = self.polyline(through, self.blade_range(through)[1],
                                     self.tracks[through["track"]].length)
                stations, b = self.polyline(cut, self.blade_range(cut)[1],
                                            self.tracks[cut["track"]].length)
                line = LineString(a)
                hit = line.intersection(LineString(b))
                if hit.is_empty:
                    continue
                near = [s for s, p in zip(stations, b) if line.distance(Point(p)) < CUT]
                assert near, "croisement sans vide"
                point = hit if hit.geom_type == "Point" else hit.geoms[0]
                crossings.append({"through": through, "cut": cut, "gap": (min(near), max(near)),
                                  "point": (point.x, point.y)})
        return crossings

    def add_rails(self, model, state):
        """Files continues, lames posées selon l'état et files intérieures coupées aux cœurs."""
        for rail in self.rails:
            track = self.tracks[rail["track"]]
            if rail["stock"]:
                model.rail(track.path, 0, track.length, rail["offset"])
                continue
            toe, heel = self.blade_range(rail)
            opened = track.state != state
            extra = 0.05 * max(0, rail["rank"] - 1)
            model.add("blade", self.blade(track.path, rail["offset"], toe, heel, opened, extra),
                      MOBILE[0] if track.state == "straight" else MOBILE[1])
            cuts = sorted(c["gap"] for c in self.crossings if c["cut"] is rail)
            start = heel
            for low, high in cuts:
                model.rail(track.path, start, low, rail["offset"])
                start = high
            model.rail(track.path, start, track.length, rail["offset"])
        for crossing in self.crossings:
            parts = []
            for rail in (crossing["through"], crossing["cut"]):
                track = self.tracks[rail["track"]]
                _, points = self.polyline(rail, 0, track.length)
                parts.append(LineString(points))
            center = Point(crossing["point"])
            base = unary_union([part.buffer(0.066 / 2, cap_style=2) for part in parts])
            base = base.intersection(center.buffer(max(0.3, crossing["gap"][1] -
                                                       crossing["gap"][0])))
            model.add("chair", simple.extrude(base, .040, .073), "frog_base")

    def blade(self, path, offset, toe, heel, opened, extra):
        """Lame effilée le long d'une file, déplacée vers l'intérieur de sa voie à la pointe."""
        mesh = sweep(path, toe, heel, offset, True)
        rings = mesh.vertices.reshape(-1, len(rail_generator.PROFILE), 3)
        for i, s in enumerate(np.linspace(toe, heel, len(rings))):
            t = path(s)[2]
            u = (s - toe) / (heel - toe)
            travel = (CLOSED + ((OPEN + extra) if opened else 0.0)) * (1 - u) ** 2
            rings[i] += np.array([math.cos(t), 0, math.sin(t)]) * (-math.copysign(travel, offset))
        mesh.fix_normals()
        return mesh

    def add_sleepers(self, model):
        """Traverses communes perpendiculaires à l'épine tant que les voies se touchent, puis
        traverses propres à chaque route ; demi-traverses aux ports."""
        thickness = rail_generator.TIE_THICKNESS
        width = rail_generator.WIDTH
        count = max(1, round(self.spine_length / rail_generator.TIE_SPACING))
        placed, contacts = [], []
        split = {}
        for k in range(count + 1):
            q = self.spine_length * k / count
            offsets = [lateral(self.spine, q, track) for track in self.tracks]
            lats = sorted(o[0] for o in offsets)
            apart = all(b - a >= width + SPLIT_MARGIN for a, b in zip(lats, lats[1:]))
            if k > 0 and (apart or q > self.spine_length - 0.75):
                break
            part = "start" if k == 0 else "full"
            center, depth = half_station(q, thickness, part)
            x, z, t = self.spine(center)
            n = np.array([math.cos(t), math.sin(t)])
            v = np.array([math.sin(t), -math.cos(t)])
            c = np.array([x, z])
            low, high = lats[0] - width / 2, lats[-1] + width / 2
            poly = Polygon([c + a * n + b * depth / 2 * v
                            for a, b in ((low, -1), (high, -1), (high, 1), (low, 1))])
            model.add("tie", simple.extrude(poly, 0.0, .042))
            placed.append(poly)
            for track, (_, s) in zip(self.tracks, offsets):
                split[track.key] = s
                self.chairs(model, track.path, s, part, contacts)
        for track in self.tracks:
            begin = split[track.key]
            steps = max(1, round((track.length - begin) / rail_generator.TIE_SPACING))
            for j in range(1, steps + 1):
                s = begin + (track.length - begin) * j / steps
                part = "end" if j == steps else "full"
                center, depth = half_station(s, thickness, part)
                poly = rectangle(track.path, center, depth)
                full = poly.area
                poly = poly.difference(unary_union(placed).buffer(0.004))
                if poly.geom_type == "MultiPolygon":
                    poly = max(poly.geoms, key=lambda item: item.area)
                if poly.is_empty or (poly.area < 0.25 * full and part != "end"):
                    continue
                model.add("tie", simple.extrude(poly, 0.0, .042))
                placed.append(poly)
                self.chairs(model, track.path, s, part, contacts)

    def chairs(self, model, path, s, part, contacts):
        """Patins sous les deux files d'une route, sans doubler ceux d'une file voisine."""
        for offset in (-self.g, self.g):
            point = frame(path, s, offset)[0]
            if all(np.linalg.norm(point - other) > .075 for other in contacts):
                model.chair(path, s, offset, part)
                contacts.append(point)

    def add_mechanism(self, model, state):
        """Tringle, boîtier et levier, au même endroit que sur l'aiguillage simple."""
        states = self.layout["states"]
        progress = states.index(state) / (len(states) - 1)
        if self.layout["kind"] == "three_way":
            progress = {"diverging": 0.0, "straight": 0.5, "diverging_right": 1.0}[state]
        position = self.toe + .06
        model.add("chair", box((-.02 - .052 * progress, .046, -position), (.88, .022, .045), 0,
                               .005), "throwbar")
        model.add("chair", box((-.49, .035, -position), (.23, .070, .22), 0, .018),
                  "switch_case")
        lever = box((-.52, .087, -position), (.19, .035, .075), .28, .012)
        lever.apply_transform(tm.transformations.rotation_matrix(
            -.56 * progress, [0, 1, 0], point=[-.52, .087, -position]))
        model.add("lever", lever, "lever")

    def build(self, state):
        """Construit une pose de l'aiguillage pour l'état de levier donné."""
        model = Model()
        self.add_sleepers(model)
        self.add_rails(model, state)
        self.add_mechanism(model, state)
        return model.scene()

    def export_ports(self):
        """Ports des axes exportés, recalculés sur les trajectoires du générateur."""
        result = []
        for key, *_ in self.layout["ports"]:
            for track in self.tracks:
                route = next(r for r in self.layout["routes"] if r[0] == track.key)
                if route[1] == key:
                    x, z, t = track.path(0)
                    result.append({"position": [x, rail_generator.TOP, z],
                                   "tangent": [-math.sin(t), 0, math.cos(t)]})
                    break
                if route[2] == key:
                    x, z, t = track.path(track.length)
                    result.append({"position": [x, rail_generator.TOP, z],
                                   "tangent": [math.sin(t), 0, -math.cos(t)]})
                    break
        return result


def simple_defaults(defaults):
    """Applique la section de voie du catalogue aux générateurs partagés."""
    rail_generator.GAUGE = defaults["gauge"] / 1000
    rail_generator.WIDTH = defaults["sleeper_width"]
    rail_generator.TOP = defaults["rail_top"]
    rail_generator.TIE_THICKNESS = defaults["sleeper_thickness"]
    rail_generator.TIE_SPACING = defaults["sleeper_spacing"]


class Crossover:
    """Communication : aiguillage simple, sa copie tournée d'un demi-tour au milieu de la
    diagonale, et deux droits qui complètent les voies parallèles ; un seul levier."""

    def __init__(self, piece, defaults):
        self.piece = piece
        self.defaults = defaults
        geometry = piece["geometry"]
        self.layout = validator().turnout_layout(dict(geometry, hand="right"))
        self.half = geometry["main_length"] / 2
        self.spacing = geometry["spacing"]
        self.half_piece = {"id": piece["id"], "family": "turnout", "geometry": {
            "hand": "right", "radius": geometry["radius"], "angle_steps": geometry["angle_steps"],
            "lead": geometry["lead"], "tail": geometry["tail"], "main_length": self.half,
            "toe": geometry["toe"], "heel": geometry["heel"],
            "frog_half": geometry["frog_half"]}}

    def half_model(self, progress, lever):
        """Aiguillage simple droit de la communication, levier compris ou non."""
        simple.configure(self.half_piece, self.defaults)
        m = Model()
        simple.add_sleepers(m)
        m.rail(simple.straight, 0, simple.LENGTH, -simple.G)
        m.rail(simple.BRANCH, 0, simple.END, simple.G)
        simple.frog(m)
        for path, offset, node, amount in [(simple.straight, simple.G, MOBILE[0], progress),
                                           (simple.BRANCH, -simple.G, MOBILE[1], 1 - progress)]:
            closed = simple.blade(path, offset, False)
            opened = simple.blade(path, offset, True)
            closed.vertices = (1 - amount) * closed.vertices + amount * opened.vertices
            m.add("blade", closed, node)
        position = simple.TOE + .06
        m.add("chair", box((-.02 - .052 * progress, .046, -position), (.88, .022, .045), 0,
                           .005), "throwbar")
        m.add("chair", box((-.49, .035, -position), (.23, .070, .22), 0, .018), "switch_case")
        if lever:
            handle = box((-.52, .087, -position), (.19, .035, .075), .28, .012)
            handle.apply_transform(tm.transformations.rotation_matrix(
                -.56 * progress, [0, 1, 0], point=[-.52, .087, -position]))
            m.add("lever", handle, "lever")
        return m

    def sleeper_polygons(self):
        """Contours des traverses de l'aiguillage simple, coupées aux raccords."""
        simple.configure(self.half_piece, self.defaults)
        return [simple.clip_to_piece(poly, d, q, t)
                for poly, d, q, t, _ in simple.sleeper_layout()]

    def build(self, state):
        """Assemble la pose voie directe (deux aiguillages droits) ou déviée (diagonale)."""
        progress = 0.0 if state == "straight" else 1.0
        first = self.half_model(progress, True)
        second = self.half_model(progress, False)
        # Demi-tour autour du milieu de la diagonale : (x, z) -> (spacing - x, -2 half - z).
        turn = np.array([[-1, 0, 0, self.spacing], [0, 1, 0, 0], [0, 0, -1, -2 * self.half],
                         [0, 0, 0, 1.0]])
        for meshes in second.parts.values():
            for mesh in meshes:
                mesh.apply_transform(turn)
        for key, meshes in second.parts.items():
            first.parts.setdefault(key, []).extend(meshes)
        polygons = self.sleeper_polygons()
        polygons += [Polygon([(self.spacing - x, -2 * self.half - z)
                              for x, z in poly.exterior.coords]) for poly in polygons]
        taken = unary_union(polygons).buffer(0.004)
        g = rail_generator.GAUGE / 2
        for x0, z0 in ((0.0, -self.half), (self.spacing, 0.0)):
            path = lambda s, x0=x0, z0=z0: (x0, z0 - s, 0.0)
            first.rail(path, 0, self.half, -g)
            first.rail(path, 0, self.half, g)
            for s, part in rail_generator.tie_stations(self.half):
                center, depth = half_station(s, rail_generator.TIE_THICKNESS, part)
                poly = rectangle(path, center, depth).difference(taken)
                if poly.geom_type == "MultiPolygon":
                    poly = max(poly.geoms, key=lambda item: item.area)
                if poly.is_empty or poly.area < 1e-4:
                    continue
                first.add("tie", simple.extrude(poly, 0.0, .042))
                for offset in (-g, g):
                    first.chair(path, s, offset, part)
        return first.scene()

    def export_ports(self):
        """Ports des quatre extrémités des voies parallèles."""
        result = []
        for key, x, z, heading in self.layout["ports"]:
            angle = heading * math.pi / 16
            result.append({"position": [x, rail_generator.TOP, z],
                           "tangent": [math.sin(angle), 0, -math.cos(angle)]})
        return result


def mirror_scene(scene):
    """Symétrie de l'axe X d'une pose construite à droite (sens gauche)."""
    return simple.mirror(scene)


def export_piece(piece, defaults, out):
    """Exporte les poses, le GLB animé et la description d'une variante d'aiguillage."""
    simple_defaults(defaults)
    kind = piece["geometry"]["kind"]
    builder = Crossover(piece, defaults) if kind == "crossover" else Kit(piece, defaults)
    states = builder.layout["states"]
    with rail_generator.detail(rail_generator.LIGHT):
        poses = {state: builder.build(state) for state in states}
    left = piece["geometry"].get("hand") == "left"
    ports = builder.export_ports()
    if left:
        poses = {state: mirror_scene(scene) for state, scene in poses.items()}
        ports = [simple.mirror_port(item) for item in ports]
    verify_export_ports(piece, ports)
    straight = poses["straight"]
    for state, scene in poses.items():
        assert all(m.is_watertight and m.is_winding_consistent for m in scene.geometry.values())
        assert set(scene.geometry) == set(straight.geometry), "poses incohérentes"
        for name in scene.geometry:
            assert np.array_equal(scene.geometry[name].faces, straight.geometry[name].faces)
            if name not in MOBILE:
                assert np.max(np.abs(scene.geometry[name].vertices -
                                     straight.geometry[name].vertices)) < 1e-9
    triangles = sum(len(m.faces) for m in straight.geometry.values())
    files = {"straight": piece["model"], "diverging": piece["diverging_model"]}
    if "diverging_right_model" in piece:
        files["diverging_right"] = piece["diverging_right_model"]
    # Animation de la voie directe à la voie déviée : ces deux poses d'abord.
    order = ["straight", "diverging"] + [state for state in states
                                         if state not in ("straight", "diverging")]
    simple.export_light([poses[state] for state in order],
                        [out / Path(files[state]).name for state in order],
                        out / Path(piece["animated_model"]).name)
    desc = {"id": piece["id"], "kind": kind, "hand": piece["geometry"].get("hand"),
            "states": states, "mobile_nodes": list(MOBILE), "ports": ports,
            "triangles": triangles}
    stem = Path(piece["model"]).stem
    (out / f"{stem}.json").write_text(json.dumps(desc, indent=2) + "\n")
    print(stem, triangles, flush=True)


def main():
    """Exporte toutes les variantes du catalogue, ou celle désignée par --piece."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--piece", help="Identifiant de catalogue d'une seule variante")
    parser.add_argument("--catalog", type=Path,
                        default=Path(__file__).resolve().parents[3] / "assets/rail_catalog.json")
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    catalogue = load_catalog(args.catalog)
    pieces = [p for p in catalogue["pieces"] if p["family"] == "turnout" and
              p["geometry"].get("kind") in KINDS and args.piece in (None, p["id"])]
    assert pieces, "Aucune variante correspondante dans le catalogue"
    for piece in pieces:
        export_piece(piece, catalogue["defaults"], args.output)


if __name__ == "__main__":
    main()
