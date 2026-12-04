#!/usr/bin/env python3
"""@file network_kit.py
@brief Produit les modèles des pièces de voie complexes N6 (aiguillages et croisements en réseau,
section de dételage) à partir des routes explicites du catalogue : files de rails, lames animées,
cœurs, traverses communes, tringles et levier, une pose GLB par état du levier.

Les routes viennent de network_layout (tools/validate_rail_catalog.py), la même définition que le
catalogue et le lecteur C++. Le générateur ne connaît aucune pièce en particulier : il repère où
deux files de rails se confondent puis se séparent (lames), où elles se coupent (cœurs) et où les
voies se touchent (traverses communes). Modèles allégés par rapport à N5 : arcs échantillonnés
tous les 3,75°, patins en simples pavés, sommets des traverses et patins partagés par face,
indices sur 16 bits, GLB animé réduit aux nœuds mobiles (le jeu ne le charge pas).
"""
import argparse
import json
import math
import struct
from pathlib import Path

import numpy as np
import shapely
import trimesh as tm
from shapely import LineString, Point, Polygon, unary_union

import animate_turnout as simple
import generate as rail_generator
from catalog_source import load_catalog, validator, verify_export_ports
from generate import Model, PROFILE, half_station
from turnout_kit import route_path, simple_defaults

MOBILE = simple.MOBILE
"""Nœuds mobiles exportés, communs à tous les aiguillages (blade_direct, blade_diverging,
throwbar, lever)."""
SAMPLE = 0.02
"""Pas d'échantillonnage des files de rails pour repérer recouvrements et croisements, en unités."""
COINCIDE = 0.004
"""Distance sous laquelle deux files de rails sont confondues, en unités."""
PARALLEL = 0.05
"""Sinus de l'angle maximal entre deux files confondues (au-delà, elles se croisent)."""
CUT = 0.07
"""Demi-vide d'une file interrompue au croisement d'une autre (tête et ornière), en unités."""
TOE_BACK = 0.1
"""Recul de la pointe d'une lame avant le point où sa file quitte la file voisine."""
HEEL_GAP = 0.10
"""Écart entre la lame et sa file voisine au talon, en unités."""
BLADE_MIN = 0.8
"""Longueur minimale d'une lame, en unités."""
BLADE_MAX = 3.0
"""Longueur maximale d'une lame (croisement très rasant), en unités."""
PROBE_GAP = 0.05
"""Écart à partir duquel une file qui se sépare est classée (lame ou file extérieure)."""
STAGGER = 0.3
"""Décalage des lames successives d'une même file extérieure, en unités."""
CLOSED, OPEN = 0.025, 0.052
"""Course latérale d'une lame à la pointe : appliquée fermée, puis ouverte en plus (comme N5)."""
ARC_STEP = math.radians(3.75)
"""Angle entre deux sections d'une file courbe : trois sections par pas de 11,25°."""
TAPER_STEP = 0.1
"""Longueur entre deux sections d'une lame effilée, en unités."""
SPLIT_MARGIN = 0.05
"""Jeu minimal entre les traverses de deux voies avant qu'elles aient leurs propres traverses."""
MERGE_ANGLE = math.radians(20)
"""Écart de cap maximal de deux voies qui partagent une traverse."""
CHAIR = (.105, .018, .077)
"""Dimensions d'un patin (en travers, hauteur, le long de la voie), comme generate.chair."""


def sweep(path, start, end, offset, taper=False, travel=None):
    """Extrude la section de rail entre deux stations d'une trajectoire.

    Une section tous les ARC_STEP de virage (une seule pour une droite) ; une lame (taper) a
    une section tous les TAPER_STEP et s'effile vers start, qui peut être après end (lame dont la
    pointe est en fin de file). travel(u), u = 0 à la pointe, déplace la section vers l'intérieur
    de sa voie.
    """
    turn = abs(path(end)[2] - path(start)[2])
    steps = max(1, math.ceil(turn / ARC_STEP),
                math.ceil(abs(end - start) / TAPER_STEP) if taper else 1)
    rings = []
    for i, s in enumerate(np.linspace(start, end, steps + 1)):
        point, t = rail_generator.frame(path, s, offset)
        normal = np.array([math.cos(t), 0.0, math.sin(t)])
        factor = min(1.0, .12 + 5 * i / steps) if taper else 1.0
        if travel is not None:
            point = point - normal * math.copysign(travel(i / steps), offset)
        rings.append([point + normal * u * factor + [0, y, 0] for u, y in PROFILE])
    count = len(PROFILE)
    faces = []
    for i in range(steps):
        for j in range(count):
            a = i * count + j
            b = i * count + (j + 1) % count
            faces.extend([[a, b, b + count], [a, b + count, a + count]])
    indices = {tuple(p): i for i, p in enumerate(PROFILE)}
    for tri in shapely.constrained_delaunay_triangles(Polygon(PROFILE)).geoms:
        a, b, c = [indices[tuple(p)] for p in list(tri.exterior.coords)[:3]]
        faces.extend([[a, b, c], [steps * count + c, steps * count + b, steps * count + a]])
    mesh = tm.Trimesh(vertices=np.array(rings).reshape(-1, 3), faces=faces, process=False)
    mesh.fix_normals()
    assert mesh.is_watertight and mesh.is_winding_consistent
    return mesh


def plain_box(center, size, angle):
    """Pavé sans chanfrein (8 sommets), tourné du cap angle autour de Y puis posé en center."""
    mesh = tm.creation.box(extents=size)
    mesh.apply_transform(tm.transformations.rotation_matrix(-angle, [0, 1, 0]))
    mesh.apply_translation(center)
    return mesh


class Track:
    """Voie distincte de la pièce : routes de même géométrie réunies, avec leurs états."""

    def __init__(self, route, ports):
        _, source, target, state, segments = route
        start = ports[source]
        self.source, self.target = source, target
        self.segments = segments
        self.states = {state}
        self.path, self.length = route_path(segments, (start[1], start[2],
                                                       ((start[3] + 16) % 32) * math.pi / 16))
        count = max(2, math.ceil(self.length / SAMPLE) + 1)
        self.stations = np.linspace(0.0, self.length, count)
        frames = [self.path(s) for s in self.stations]
        self.center = np.array([[x, z] for x, z, _ in frames])
        self.angles = np.array([t for _, _, t in frames])

    def lateral(self, point):
        """Écart latéral signé (vers la droite) d'un point à l'axe de la voie, et station."""
        index = int(np.argmin(np.sum((self.center - point) ** 2, axis=1)))
        t = self.angles[index]
        normal = np.array([math.cos(t), math.sin(t)])
        return float(np.dot(point - self.center[index], normal)), self.stations[index]


class File:
    """File de rails d'une voie (côté gauche ou droit), échantillonnée."""

    def __init__(self, index, track, offset):
        self.index, self.track, self.offset = index, track, offset
        t = track.angles
        self.points = track.center + offset * np.stack([np.cos(t), np.sin(t)], axis=1)
        self.line = LineString(self.points)
        self.coincide = {}
        self.nearest = {}

    def at(self, s):
        """Point (x, z) de la file à la station s de sa voie."""
        return rail_generator.frame(self.track.path, s, self.offset)[0][[0, 2]]


def runs(mask):
    """Intervalles [début, fin] d'indices consécutifs vrais d'un masque."""
    result = []
    start = None
    for i, value in enumerate(mask):
        if value and start is None:
            start = i
        if not value and start is not None:
            result.append((start, i - 1))
            start = None
    if start is not None:
        result.append((start, len(mask) - 1))
    return result


def subtract(intervals, low, high):
    """Retire [low, high] d'une liste d'intervalles de stations."""
    result = []
    for a, b in intervals:
        if high <= a or low >= b:
            result.append((a, b))
            continue
        if low > a:
            result.append((a, low))
        if high < b:
            result.append((high, b))
    return result


class Network:
    """Analyse les routes d'une pièce : files dessinées, lames, cœurs et traverses."""

    def __init__(self, piece, defaults):
        simple_defaults(defaults)
        self.piece = piece
        self.layout = validator().network_layout(piece)
        self.g = rail_generator.GAUGE / 2
        ports = {port[0]: port for port in self.layout["ports"]}
        self.tracks = []
        for route in self.layout["routes"]:
            known = next((t for t in self.tracks if (t.source, t.target, json.dumps(t.segments)) ==
                          (route[1], route[2], json.dumps(route[4]))), None)
            if known is None:
                self.tracks.append(Track(route, ports))
            else:
                known.states.add(route[3])
        self.files = [File(2 * i + k, track, offset) for i, track in enumerate(self.tracks)
                      for k, offset in enumerate((-self.g, self.g))]
        self.find_coincidences()
        self.classify()
        self.find_blades()
        self.find_crossings()

    def find_coincidences(self):
        """Repère, station par station, les files confondues (même ligne, même direction)."""
        for f in self.files:
            for h in self.files:
                if h is f:
                    continue
                distance = shapely.distance(h.line, shapely.points(f.points))
                close = distance < COINCIDE
                mask = np.zeros(len(f.points), dtype=bool)
                nearest = np.zeros(len(f.points), dtype=int)
                for i in np.nonzero(close)[0]:
                    j = int(np.argmin(np.sum((h.points - f.points[i]) ** 2, axis=1)))
                    nearest[i] = j
                    mask[i] = abs(math.sin(f.track.angles[i] - h.track.angles[j])) < PARALLEL
                if mask.any():
                    f.coincide[h.index] = mask
                    f.nearest[h.index] = nearest

    def separation(self, f, partners):
        """Distance de chaque échantillon de f à la plus proche de ses files partenaires."""
        lines = [self.files[h].line for h in partners]
        return np.min([shapely.distance(line, shapely.points(f.points)) for line in lines], axis=0)

    def classify(self):
        """Classe chaque extrémité de recouvrement : la file qui entre dans la voie d'une file
        partenaire est une lame, l'autre continue la file extérieure. Calcule ensuite les
        stations dessinées de chaque file (une seule file dessine un tronçon confondu)."""
        for f in self.files:
            covered = np.zeros(len(f.points), dtype=bool)
            for mask in f.coincide.values():
                covered |= mask
            f.covered = covered
            f.ends = []
            f.stock = np.ones(len(f.points), dtype=bool)
            for a, b in runs(covered):
                partners = [h for h, mask in f.coincide.items() if mask[a:b + 1].any()]
                blade = False
                for end, step in ((b, 1), (a, -1)):
                    if (step > 0 and end == len(f.points) - 1) or (step < 0 and end == 0):
                        continue
                    edge = [h for h in partners if f.coincide[h][end]]
                    gap = self.separation(f, edge)
                    probe = end
                    while 0 < probe < len(f.points) - 1 and gap[probe] < PROBE_GAP:
                        probe += step
                    point = f.points[probe]
                    inside = any(abs(self.files[h].track.lateral(point)[0]) < self.g - 0.01
                                 for h in edge)
                    if inside:
                        blade = True
                        f.ends.append((end, step, edge, []))
                f.stock[a:b + 1] = not blade
                self.inner_ends(f, a, b)
        for f in self.files:
            draw = np.ones(len(f.points), dtype=bool)
            for i in np.nonzero(f.covered)[0]:
                group = [f.index] + [h for h, mask in f.coincide.items() if mask[i]]
                candidates = [h for h in group if
                              (h == f.index and f.stock[i]) or
                              (h != f.index and self.files[h].stock[f.nearest[h][i]])]
                draw[i] = f.index == min(candidates or group)
            f.draw = [(f.track.stations[a], f.track.stations[b]) for a, b in runs(draw)]

    def inner_ends(self, f, a, b):
        """Lames intérieures à un recouvrement : f quitte une file partenaire tout en restant
        confondue avec d'autres (faisceau : voie de faisceau et diagonale communes qui quittent
        ensemble la voie directe). Seule la file d'indice le plus bas du groupe qui reste confondu
        porte la lame ; ce groupe la commande aussi (riders)."""
        for i in range(a, b + 1):
            for step in (1, -1):
                j = i + step
                if not a <= j <= b:
                    continue
                lost = [h for h, mask in f.coincide.items() if mask[i] and not mask[j]]
                if not lost:
                    continue
                riders = [h for h, mask in f.coincide.items() if mask[i] and h not in lost]
                if not riders or min(riders) < f.index:
                    continue
                gap = self.separation(f, lost)
                probe = i
                while 0 < probe < len(f.points) - 1 and gap[probe] < PROBE_GAP:
                    probe += step
                point = f.points[probe]
                if any(abs(self.files[h].track.lateral(point)[0]) < self.g - 0.01 for h in lost):
                    f.ends.append((i, step, lost, riders))

    def find_blades(self):
        """Pose une lame à chaque extrémité de recouvrement classée lame : pointe un peu avant la
        séparation, talon là où la file s'est écartée de HEEL_GAP de sa voisine."""
        self.blades = []
        for f in self.files:
            for end, step, edge, riders in f.ends:
                gap = self.separation(f, edge)
                stations = f.track.stations
                tip = stations[end] - step * TOE_BACK
                heel = end
                while 0 < heel < len(stations) - 1 and gap[heel] < HEEL_GAP:
                    heel += step
                length = min(BLADE_MAX, max(BLADE_MIN, abs(stations[heel] - tip)))
                tip = min(max(tip, 0.0), f.track.length)
                self.blades.append({"file": f, "tip": tip, "heel": tip + step * length,
                                    "step": step, "partners": edge,
                                    "riders": [self.files[k].track for k in riders],
                                    "point": f.at(tip)})
        # Lames qui partent du même point de la même file extérieure : décalées comme N5.
        for blade in self.blades:
            same = [other for other in self.blades if other["file"].offset == blade["file"].offset
                    and np.linalg.norm(other["point"] - blade["point"]) < 0.05]
            same.sort(key=lambda b: (abs(b["file"].track.lateral(b["point"])[0]), b["file"].index))
            rank = same.index(blade)
            if rank:
                blade["tip"] += blade["step"] * STAGGER * rank
                blade["heel"] += blade["step"] * STAGGER * rank
        for blade in self.blades:
            f = blade["file"]
            blade["heel"] = min(max(blade["heel"], 0.0), f.track.length)
            low, high = sorted((blade["tip"], blade["heel"]))
            f.draw = subtract(f.draw, low, high)

    def find_crossings(self):
        """Repère les croisements entre files dessinées : la file d'indice le plus grand est
        interrompue de CUT de part et d'autre de l'autre, une semelle de cœur les porte."""
        self.crossings = []
        for f in self.files:
            for h in self.files:
                if h.index <= f.index or h.track is f.track:
                    continue
                for a0, a1 in f.draw:
                    through = self.polyline(f, a0, a1)
                    for b0, b1 in list(h.draw):
                        cut = self.polyline(h, b0, b1)
                        if through is None or cut is None:
                            continue
                        hit = through.intersection(cut)
                        points = [hit] if hit.geom_type == "Point" else \
                            [g for g in getattr(hit, "geoms", []) if g.geom_type == "Point"]
                        for point in points:
                            # Deux files qui se touchent presque tangentiellement (fin d'un
                            # recouvrement) ne forment pas un cœur.
                            here = np.array([point.x, point.y])
                            i = int(np.argmin(np.sum((f.points - here) ** 2, axis=1)))
                            j = int(np.argmin(np.sum((h.points - here) ** 2, axis=1)))
                            if abs(math.sin(f.track.angles[i] - h.track.angles[j])) < 0.035:
                                continue
                            stations = np.linspace(b0, b1, max(2, math.ceil((b1 - b0) / 0.005)))
                            near = [s for s in stations
                                    if through.distance(Point(h.at(s))) < CUT]
                            if not near:
                                continue
                            h.draw = subtract(h.draw, min(near), max(near))
                            self.crossings.append({"through": (f, a0, a1), "cut": h,
                                                   "point": (point.x, point.y),
                                                   "gap": (min(near), max(near))})

    def polyline(self, f, start, end):
        """Polyligne d'une file entre deux stations, ou None si l'intervalle est vide."""
        if end - start < 1e-6:
            return None
        stations = np.linspace(start, end, max(2, math.ceil((end - start) / 0.01) + 1))
        return LineString([f.at(s) for s in stations])

    def static_meshes(self):
        """Traverses, patins, files fixes, semelles des cœurs et boîtier : maillages communs à
        toutes les poses, (rôle, nœud, maillage)."""
        meshes = []
        self.add_sleepers(meshes)
        for f in self.files:
            for start, end in f.draw:
                if end - start > 0.02:
                    meshes.append(("rail", None, sweep(f.track.path, start, end, f.offset)))
        for crossing in self.crossings:
            f, a0, a1 = crossing["through"]
            lines = [self.polyline(f, a0, a1), self.polyline(crossing["cut"], 0.0,
                                                             crossing["cut"].track.length)]
            center = Point(crossing["point"])
            base = unary_union([line.buffer(0.066 / 2, cap_style=2) for line in lines])
            base = base.intersection(center.buffer(max(0.3, crossing["gap"][1] -
                                                       crossing["gap"][0]), quad_segs=6))
            meshes.append(("chair", "frog_base", simple.extrude(base.simplify(0.002), .040, .073)))
        lever = self.layout["lever"]
        if lever is not None:
            meshes.append(("chair", "switch_case",
                           plain_box((lever[0], .035, lever[1]), (.23, .070, .22), 0.0)))
        return meshes

    def add_sleepers(self, meshes):
        """Traverses de chaque voie, élargies aux voies voisines presque parallèles dont la
        bande touche la leur, puis coupées par les traverses déjà posées ; patins sous chaque
        file portée, sans doublon."""
        width = rail_generator.WIDTH
        thickness = rail_generator.TIE_THICKNESS
        placed = []
        contacts = []
        for track in self.tracks:
            count = max(1, round(track.length / rail_generator.TIE_SPACING))
            for k in range(count + 1):
                s = track.length * k / count
                part = "start" if k == 0 else "end" if k == count else "full"
                center, depth = half_station(s, thickness, part)
                x, z, t = track.path(center)
                c = np.array([x, z])
                n = np.array([math.cos(t), math.sin(t)])
                v = np.array([math.sin(t), -math.cos(t)])
                low, high = -width / 2, width / 2
                carried = [(track, center, part)]
                for other in self.tracks:
                    if other is track:
                        continue
                    rel = other.center - c
                    along = rel @ v
                    lat = rel @ n
                    sign = np.sign(along)
                    for i in np.nonzero(sign[:-1] * sign[1:] <= 0)[0]:
                        w = along[i] / (along[i] - along[i + 1]) if along[i] != along[i + 1] else 0
                        offset = lat[i] + w * (lat[i + 1] - lat[i])
                        angle = other.angles[i]
                        if abs(math.sin(angle - t)) < math.sin(MERGE_ANGLE) and \
                                abs(offset) < width + SPLIT_MARGIN:
                            low = min(low, offset - width / 2)
                            high = max(high, offset + width / 2)
                            s_other = other.stations[i] + w * (other.stations[i + 1] -
                                                               other.stations[i])
                            carried.append((other, s_other, "full"))
                poly = Polygon([c + a * n + b * depth / 2 * v
                                for a, b in ((low, -1), (high, -1), (high, 1), (low, 1))])
                full = poly.area
                if placed:
                    poly = poly.difference(unary_union(placed).buffer(0.004))
                if poly.geom_type == "MultiPolygon":
                    poly = max(poly.geoms, key=lambda item: item.area)
                if poly.is_empty or poly.area < (0.25 * full if part == "full" else 1e-4):
                    continue
                poly, mesh = solid_tie(poly)
                if mesh is None:
                    continue
                meshes.append(("tie", None, mesh))
                placed.append(poly)
                cover = poly.buffer(0.01)
                for owner, station, piece in carried:
                    for offset in (-self.g, self.g):
                        point, angle = rail_generator.frame(owner.path, station, offset)
                        if not cover.covers(Point(point[0], point[2])):
                            continue
                        if any(np.linalg.norm(point - other) <= .075 for other in contacts):
                            continue
                        middle, length = half_station(station, CHAIR[2], piece) \
                            if owner is track else (station, CHAIR[2])
                        spot = rail_generator.frame(owner.path, middle, offset)[0]
                        meshes.append(("chair", None, plain_box((spot[0], .043, spot[2]),
                                                                (CHAIR[0], CHAIR[1], length),
                                                                angle)))
                        contacts.append(point)

    def selected(self, blade, state):
        """Indique si une lame est appliquée (route de sa voie commandée) dans un état."""
        track = blade["file"].track
        if state in track.states or any(state in other.states for other in blade["riders"]):
            return True
        partners = [self.files[h].track for h in blade["partners"]]
        if any(state in other.states for other in partners):
            return False
        # Aucune des voies n'est commandée : la voie directe, sinon la première, reste ouverte.
        group = [track] + partners
        default = next((t for t in group if "straight" in t.states),
                       min(group, key=self.tracks.index))
        return default is track

    def mobile_meshes(self, state):
        """Lames, tringles et levier d'une pose : mêmes faces pour tous les états."""
        meshes = []
        for blade in self.blades:
            f = blade["file"]
            opened = not self.selected(blade, state)
            span = blade["heel"] - blade["tip"]
            travel = lambda u: (CLOSED + (OPEN if opened else 0.0)) * (1 - u) ** 2
            node = MOBILE[0] if "straight" in f.track.states else MOBILE[1]
            meshes.append(("blade", node, sweep(f.track.path, blade["tip"], blade["tip"] + span,
                                                f.offset, True, travel)))
        # Une tringle par groupe de lames voisines, en travers de la voie de la première.
        groups = []
        for blade in self.blades:
            for group in groups:
                if np.linalg.norm(group[0]["point"] - blade["point"]) < 0.8:
                    group.append(blade)
                    break
            else:
                groups.append([blade])
        for group in groups:
            first = group[0]
            track = first["file"].track
            x, z, t = track.path(first["tip"])
            shift = 0.0 if self.selected(first, state) == (first["file"].offset > 0) else .052
            centre = np.array([x, 0.046, z]) + np.array([math.cos(t), 0, math.sin(t)]) * (
                shift - 0.026)
            meshes.append(("chair", "throwbar", plain_box(centre, (.88, .022, .045), t)))
        lever = self.layout["lever"]
        if lever is not None:
            states = self.piece["states"]
            progress = states.index(state) / (len(states) - 1)
            side = -1.0 if lever[0] < 0 else 1.0
            handle = plain_box((lever[0] + side * .03, .087, lever[1]), (.19, .035, .075), .28)
            handle.apply_transform(tm.transformations.rotation_matrix(
                side * .56 * progress, [0, 1, 0], point=[lever[0] + side * .03, .087, lever[1]]))
            meshes.append(("lever", "lever", handle))
        return meshes

    def export_ports(self):
        """Ports des axes exportés, recalculés sur les trajectoires du générateur."""
        result = []
        for key, *_ in self.layout["ports"]:
            for track in self.tracks:
                if track.source == key:
                    x, z, t = track.path(0)
                    result.append({"position": [x, rail_generator.TOP, z],
                                   "tangent": [-math.sin(t), 0, math.cos(t)]})
                    break
                if track.target == key:
                    x, z, t = track.path(track.length)
                    result.append({"position": [x, rail_generator.TOP, z],
                                   "tangent": [math.sin(t), 0, -math.cos(t)]})
                    break
        return result


def solid_tie(poly):
    """Extrude une traverse coupée en un solide étanche : le contour tel quel, sinon sans trous ni
    sommets presque confondus ; une découpe trop découpée est ouverte puis refermée de 3 millièmes. Retourne le
    contour retenu et son maillage, ou (contour, None) si aucun solide propre n'est possible."""
    cleaned = Polygon(poly.exterior).simplify(0.002)
    candidates = [poly, cleaned, cleaned.buffer(-0.003, join_style=2).buffer(0.003, join_style=2)
                  .simplify(0.002)]
    for candidate in candidates:
        if candidate.is_empty or candidate.geom_type != "Polygon" or candidate.area < 1e-4:
            continue
        try:
            return candidate, simple.extrude(candidate, 0.0, .042)
        except AssertionError:
            continue
    return poly, None


def uncoupler_meshes(length):
    """Marquage au sol d'une section de dételage (N6.9) : plaque orange entre les files et trois
    chevrons sombres, sous le niveau des patins des roues."""
    meshes = [("lever", "marking", plain_box((0, .046, -length / 2), (.46, .008, length * .6), 0))]
    for k in (-1, 0, 1):
        z = -length / 2 + k * length * .18
        for side in (-1, 1):
            bar = plain_box((side * .1, .051, z), (.22, .004, .05), side * math.radians(35))
            meshes.append(("chair", "marking_stripes", bar))
    return meshes


def scene_of(meshes):
    """Construit une scène GLB : un maillage par (rôle, nœud), matériaux du kit."""
    model = Model()
    for role, node, mesh in meshes:
        model.add(role, mesh.copy(), node)
    return model.scene()


def lighten(scene):
    """Ombre à plat les traverses et patins en partageant les sommets d'une même face plane."""
    for mesh in scene.geometry.values():
        if mesh.visual.material.name in (*rail_generator.FACETED_ROLES, "lever"):
            mesh.unmerge_vertices()
            normals = mesh.vertex_normals.copy()
            mesh.merge_vertices(merge_tex=True, merge_norm=False)
            assert len(mesh.vertex_normals) <= len(normals)
    return scene


def compact(raw):
    """Réécrit un GLB avec des indices sur 16 bits lorsque tous tiennent (moins de 65 536
    sommets par maillage) ; les autres données sont recopiées telles quelles."""
    size = struct.unpack_from("<I", raw, 12)[0]
    data = json.loads(raw[20:20 + size])
    binary = raw[28 + size:]
    indices = {primitive["indices"] for mesh in data["meshes"] for primitive in mesh["primitives"]
               if "indices" in primitive}
    views = {}
    for number, accessor in enumerate(data["accessors"]):
        view = data["bufferViews"][accessor["bufferView"]]
        start = view.get("byteOffset", 0) + accessor.get("byteOffset", 0)
        if number in indices and accessor["componentType"] == 5125:
            values = np.frombuffer(binary, dtype="<u4", count=accessor["count"], offset=start)
            if values.max() < 65536:
                accessor["componentType"] = 5123
                views[accessor["bufferView"]] = values.astype("<u2").tobytes()
    payload = bytearray()
    for number, view in enumerate(data["bufferViews"]):
        chunk = views.get(number)
        if chunk is None:
            start = view.get("byteOffset", 0)
            chunk = binary[start:start + view["byteLength"]]
        payload.extend(b"\0" * ((-len(payload)) % 4))
        view["byteOffset"] = len(payload)
        view["byteLength"] = len(chunk)
        payload.extend(chunk)
    payload.extend(b"\0" * ((-len(payload)) % 4))
    data["buffers"][0]["byteLength"] = len(payload)
    text = json.dumps(data, separators=(",", ":")).encode()
    text += b" " * ((-len(text)) % 4)
    return (struct.pack("<4sII", b"glTF", 2, 28 + len(text) + len(payload)) +
            struct.pack("<I4s", len(text), b"JSON") + text +
            struct.pack("<I4s", len(payload), b"BIN\0") + bytes(payload))


def write_scene(scene, path):
    """Exporte une scène allégée en GLB à indices 16 bits et affiche son poids et ses triangles,
    à comparer au budget de 200 à 400 Ko par pose d'une pièce à deux voies."""
    triangles = sum(len(m.faces) for m in scene.geometry.values())
    data = compact(lighten(scene).export(file_type="glb", include_normals=True))
    path.write_bytes(data)
    print(f"  {path.name} : {triangles} triangles, {len(data) / 1024:.1f} Ko", flush=True)


def export_piece(piece, defaults, out):
    """Exporte les poses (une par état du levier), le GLB animé réduit aux nœuds mobiles et la
    description d'une pièce en réseau, ou le modèle unique d'un croisement."""
    network = Network(piece, defaults)
    ports = network.export_ports()
    verify_export_ports(piece, ports)
    static = network.static_meshes()
    stem = Path(piece["model"]).stem
    states = piece.get("states") or ["always"]
    fields = validator().POSE_MODELS
    poses = {}
    for state in states:
        meshes = static + (network.mobile_meshes(state) if state != "always" else [])
        poses[state] = scene_of(meshes)
    reference = poses[states[0]]
    for state, scene in poses.items():
        assert all(m.is_watertight and m.is_winding_consistent for m in scene.geometry.values())
        assert set(scene.geometry) == set(reference.geometry), "poses incohérentes"
        for name in scene.geometry:
            assert np.array_equal(scene.geometry[name].faces, reference.geometry[name].faces)
            if name not in MOBILE:
                assert np.max(np.abs(scene.geometry[name].vertices -
                                     reference.geometry[name].vertices)) < 1e-9
    if piece["family"] == "turnout":
        mobile = {state: scene_of([m for m in network.mobile_meshes(state)])
                  for state in ("straight", "diverging")}
        simple.animate(mobile["straight"], mobile["diverging"],
                       out / Path(piece["animated_model"]).name)
    for state, scene in poses.items():
        field = fields.get(state, "model")
        write_scene(scene, out / Path(piece[field]).name)
    triangles = sum(len(m.faces) for m in reference.geometry.values())
    print(stem, triangles, "triangles,", len(network.blades), "lames,", len(network.crossings),
          "cœurs", flush=True)


def export_uncoupler(piece, defaults, out):
    """Exporte la section de dételage : droit du kit et marquage au sol."""
    simple_defaults(defaults)
    length = piece["geometry"]["length"]
    network = Network({**piece, "geometry": {"kind": "network", "paths": [[["line", length]]]}},
                      defaults)
    meshes = network.static_meshes() + uncoupler_meshes(length)
    write_scene(scene_of(meshes), out / Path(piece["model"]).name)
    print(Path(piece["model"]).stem, flush=True)


def main():
    """Exporte toutes les pièces en réseau du catalogue, ou celle désignée par --piece."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--piece", action="append", help="Identifiant d'une pièce à exporter")
    parser.add_argument("--catalog", type=Path,
                        default=Path(__file__).resolve().parents[3] / "assets/rail_catalog.json")
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    catalogue = load_catalog(args.catalog)
    chosen = [p for p in catalogue["pieces"] if args.piece is None or p["id"] in args.piece]
    pieces = [p for p in chosen if p["geometry"].get("kind") == "network"]
    uncouplers = [p for p in chosen if p["geometry"].get("uncoupler")]
    assert pieces or uncouplers, "Aucune pièce en réseau correspondante dans le catalogue"
    for piece in pieces:
        export_piece(piece, catalogue["defaults"], args.output)
    for piece in uncouplers:
        export_uncoupler(piece, catalogue["defaults"], args.output)


if __name__ == "__main__":
    main()
