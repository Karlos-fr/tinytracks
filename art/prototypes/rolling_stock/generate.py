#!/usr/bin/env python3
"""@file generate.py
@brief Produit la locomotive et les wagons originaux du jeu, en GLB statiques à bogies séparés.

Modèles originaux au style « jouet en briques », dont l'allure générale et les couleurs
s'inspirent de trains de jouet en briques (locomotive diesel à nez court, wagon plat à
conteneur, tombereau haut) sans reprise de pièces, logos, numéros ni autocollants.
Proportions compatibles avec la voie LEGO : caisse de 6 studs de large, écartement de 5 studs.
Repère : 1 unité = 8 studs, Y vers le haut, sol du plateau à Y = 0, dessus du rail à Y = 0,1,
avant du véhicule vers -Z, origine au milieu des deux bogies.
"""
import argparse
import json
import math
from pathlib import Path

import numpy as np
import trimesh as tm

STUD = 1 / 8
"""Pas d'un stud en unités de jeu."""
RAIL_TOP = .1
"""Hauteur du dessus du rail, identique au catalogue de voie."""
GAUGE = .625
"""Écartement entre axes des rails (5 studs)."""
BODY_WIDTH = 6 * STUD
"""Largeur des caisses : 6 studs."""
WHEEL_RADIUS = .11
"""Rayon de roulement des roues."""
AXLE_SPACING = .42
"""Empattement d'un bogie à deux essieux."""
DECK_BOTTOM = .35
"""Dessous des châssis, au-dessus des roues."""
DECK_THICKNESS = .08
"""Épaisseur des châssis."""

PALETTE = {
    'body': ('#1f5aa6', .0, .45),
    'body_dark': ('#174a8a', .0, .45),
    'stripe': ('#f08a24', .0, .45),
    'black': ('#26292d', .05, .55),
    'hazard': ('#f5c400', .0, .45),
    'trim': ('#f5c400', .0, .45),
    'chassis': ('#3b4047', .1, .6),
    'window': ('#1c2a35', .0, .15),
    'metal': ('#8a9098', .6, .35),
    'wheel': ('#2e3236', .5, .45),
    'light': ('#fff3c4', .0, .3),
    'container': ('#c4281c', .0, .5),
    'container_dark': ('#93201a', .05, .5),
    'gondola': ('#14808a', .0, .5),
    'gondola_dark': ('#0d5f66', .05, .5),
}
"""Couleurs originales du matériel roulant : (couleur, métal, rugosité) par rôle."""
EMISSIVE = {'light': [1., .92, .7]}
"""Rôles lumineux et leur couleur émissive."""


def material(role):
    """Retourne le matériau PBR du rôle indiqué."""
    color, metal, rough = PALETTE[role]
    rgba = [int(color[i:i + 2], 16) / 255 for i in (1, 3, 5)] + [1.]
    return tm.visual.material.PBRMaterial(name=role, baseColorFactor=rgba, metallicFactor=metal,
                                          roughnessFactor=rough,
                                          emissiveFactor=EMISSIVE.get(role))


def block(center, size, bevel=.012, axis=None, angle=0.):
    """Construit un parallélépipède chanfreiné, éventuellement tourné autour d'un axe local."""
    a, b, c = np.array(size) / 2
    v = min(bevel, a * .45, b * .45, c * .45)
    points = []
    for y, inset in ((-b, v), (-b + v, 0), (b - v, 0), (b, v)):
        x, z = a - inset, c - inset
        d = min(v, x * .4, z * .4)
        points.extend((px, y, pz) for px, pz in ((-x + d, -z), (x - d, -z), (x, -z + d), (x, z - d),
                                                 (x - d, z), (-x + d, z), (-x, z - d), (-x, -z + d)))
    mesh = tm.convex.convex_hull(points)
    if axis is not None:
        mesh.apply_transform(tm.transformations.rotation_matrix(angle, axis))
    mesh.apply_translation(center)
    return mesh


def cylinder(center, radius, length, axis, sections=24):
    """Construit un cylindre fermé centré, orienté selon l'axe 'x', 'y' ou 'z'."""
    mesh = tm.creation.cylinder(radius=radius, height=length, sections=sections)
    if axis == 'x':
        mesh.apply_transform(tm.transformations.rotation_matrix(math.pi / 2, [0, 1, 0]))
    elif axis == 'y':
        mesh.apply_transform(tm.transformations.rotation_matrix(math.pi / 2, [1, 0, 0]))
    mesh.apply_translation(center)
    return mesh


class Vehicle:
    """Regroupe les maillages par matériau et par nœud nommé (caisse, bogies, charge)."""

    def __init__(self, name, length, bogies):
        """Prépare un véhicule de longueur hors attelages donnée et ses centres de bogies."""
        self.name = name
        self.length = length
        self.bogies = bogies
        self.parts = {}

    def add(self, role, mesh, node='body'):
        """Ajoute un maillage étanche au nœud indiqué."""
        assert mesh.is_watertight and mesh.is_winding_consistent, f'{self.name}: maillage ouvert'
        self.parts.setdefault((node, role), []).append(mesh)

    def scene(self, bogies=True, wheels=True):
        """Construit la scène GLB : un nœud par couple (nœud logique, matériau).

        Sans bogies, la scène ne contient que la caisse et sa charge ; sans roues, elle
        exclut les essieux montés. Le jeu dessine séparément le bogie commun, orienté selon
        la voie, et les essieux montés, qui tournent en roulant.
        """
        scene = tm.Scene()
        for (node, role), meshes in self.parts.items():
            if (not bogies and node.startswith(('bogie', 'wheels'))) or \
                    (not wheels and node.startswith('wheels')):
                continue
            mesh = tm.util.concatenate(meshes)
            mesh.visual = tm.visual.TextureVisuals(material=material(role))
            # Style brique : arêtes vives, chaque face garde ses propres sommets et sa normale.
            mesh.unmerge_vertices()
            scene.add_geometry(mesh, node_name=f'{node}.{role}', geom_name=f'{node}.{role}')
        return scene

    def describe(self):
        """Décrit les cotes utiles au placement sur la voie."""
        return {'id': self.name, 'length': self.length, 'bogie_centers': self.bogies,
                'coupler_offset': self.length / 2 + .07, 'width': BODY_WIDTH,
                'triangles': sum(len(m.faces) for ms in self.parts.values() for m in ms)}


WHEEL_WIDTH = .045
"""Largeur de la bande de roulement, centrée sur l'axe du rail."""
FLANGE = .016
"""Saillie radiale du boudin, côté intérieur de la voie."""
FRAME_X = GAUGE / 2 + WHEEL_WIDTH / 2 + .03
"""Position des longerons de bogie, à l'extérieur des roues."""


def wheelset(vehicle, center, node):
    """Ajoute un essieu monté (axe, deux roues à boudin, moyeux) centré sur son axe.

    Chaque face extérieure porte une barre radiale et un maneton décentré, pour que la
    rotation des roues soit visible quand le jeu les fait tourner autour de l'axe X.
    """
    x0, y0, z0 = center
    vehicle.add('metal', cylinder((x0, y0, z0), .018, 2 * FRAME_X, 'x', 12), node)
    for side in (-1, 1):
        outer = side * (GAUGE / 2 + WHEEL_WIDTH / 2)
        # Bande de roulement, boudin intérieur et moyeu extérieur.
        vehicle.add('wheel', cylinder((x0 + side * GAUGE / 2, y0, z0), WHEEL_RADIUS, WHEEL_WIDTH,
                                      'x', 28), node)
        vehicle.add('wheel', cylinder((x0 + side * (GAUGE / 2 - WHEEL_WIDTH / 2 - .005), y0, z0),
                                      WHEEL_RADIUS + FLANGE, .01, 'x', 28), node)
        vehicle.add('metal', cylinder((x0 + outer + side * .004, y0, z0), .045, .008, 'x', 16),
                    node)
        vehicle.add('metal', block((x0 + outer + side * .003, y0 + .045, z0), (.006, .07, .018),
                                   .002), node)
        vehicle.add('trim', cylinder((x0 + outer + side * .009, y0 + .065, z0), .012, .012, 'x',
                                     10), node)


def bogie(vehicle, z0, index):
    """Ajoute un bogie à deux essieux centré en z0, dans son propre nœud orientable.

    Les roues restent entièrement visibles : longerons à l'extérieur des roues, traverse
    centrale entre les essieux et pivot au contact du châssis. Le nœud pivote autour de
    l'axe vertical passant par (0, z0) pour suivre les courbes.
    """
    node = f'bogie_{index}'
    wheel_y = RAIL_TOP + WHEEL_RADIUS
    frame_len = AXLE_SPACING + .24
    for k, dz in enumerate((-AXLE_SPACING / 2, AXLE_SPACING / 2)):
        z = z0 + dz
        wheelset(vehicle, (0, wheel_y, z), f'wheels_{index}_{k}')
        for side in (-1, 1):
            # Boîte d'essieu et ressort sur le longeron.
            vehicle.add('black', block((side * (FRAME_X + .02), wheel_y, z), (.03, .08, .08), .008),
                        node)
            vehicle.add('metal', cylinder((side * (FRAME_X + .02), wheel_y + .075, z), .022, .07,
                                          'y', 12), node)
    for side in (-1, 1):
        x = side * FRAME_X
        vehicle.add('black', block((x, wheel_y + .01, z0), (.03, .07, frame_len), .008), node)
        vehicle.add('black', block((x, wheel_y + .07, z0), (.03, .05, frame_len - .12), .008),
                    node)
        vehicle.add('black', block((x + side * .012, wheel_y - .02, z0), (.02, .06, .12), .006),
                    node)
    # Traverse centrale entre les essieux, puis pivot jusqu'au châssis.
    bolster_top = wheel_y + .095
    vehicle.add('black', block((0, bolster_top - .025, z0), (2 * FRAME_X, .05, .12), .008), node)
    vehicle.add('metal', cylinder((0, (bolster_top + DECK_BOTTOM) / 2, z0), .06,
                                  DECK_BOTTOM - bolster_top, 'y'), node)


def underframe(vehicle, deck='chassis'):
    """Ajoute châssis, traverses de tête jaunes, tampons, attelages et bogies."""
    half = vehicle.length / 2
    deck_y = DECK_BOTTOM + DECK_THICKNESS / 2
    vehicle.add(deck, block((0, deck_y, 0), (BODY_WIDTH, DECK_THICKNESS, vehicle.length)))
    for side in (-1, 1):
        # La traverse de tête dépasse légèrement du châssis : pas de faces confondues.
        z = side * (half - .025)
        vehicle.add('trim', block((0, deck_y - .03, z), (BODY_WIDTH + .01, .1, .06)))
        for x in (-.24, .24):
            vehicle.add('black', cylinder((x, deck_y - .03, side * (half + .03)), .035, .07, 'z'))
        # Attelage stylisé au centre de la traverse de tête.
        vehicle.add('black', block((0, deck_y - .04, side * (half + .045)), (.12, .06, .1)))
    for index, z0 in enumerate(vehicle.bogies):
        bogie(vehicle, z0, index)


def railing(vehicle, x, y_bottom, y_top, z_start, z_end, bays):
    """Ajoute un garde-corps noir en treillis : lisse, montants et croisillons."""
    zs = np.linspace(z_start, z_end, bays + 1)
    height = y_top - y_bottom
    vehicle.add('black', block((x, y_top, (z_start + z_end) / 2), (.025, .025, z_end - z_start),
                               .005))
    for z in zs:
        vehicle.add('black', block((x, (y_bottom + y_top) / 2, z), (.025, height, .025), .005))
    for z0, z1 in zip(zs[:-1], zs[1:]):
        length = math.hypot(z1 - z0, height)
        tilt = math.atan2(height, z1 - z0)
        for sign in (-1, 1):
            vehicle.add('black', block((x, (y_bottom + y_top) / 2, (z0 + z1) / 2),
                                       (.02, .02, length - .03), .004, [1, 0, 0], sign * tilt))


def hazard_panel(vehicle, center, width, height, z_face, facing):
    """Ajoute un panneau jaune à chevrons noirs, symétriques, sur une face d'extrémité."""
    x0, y0 = center
    vehicle.add('hazard', block((x0, y0, z_face), (width, height, .02), .004))
    tilt = math.radians(35)
    length = height / math.cos(tilt) - .03
    for x in (-.17, -.06, .06, .17):
        if abs(x) + length * math.sin(tilt) / 2 > width / 2:
            continue
        vehicle.add('black', block((x0 + x, y0, z_face + facing * .012),
                                   (.045, length, .01), .002, [0, 0, 1],
                                   tilt if x < 0 else -tilt))


def locomotive():
    """Locomotive diesel de 28 studs : nez court à chevrons, cabine, long capot, treillis."""
    v = Vehicle('loco_diesel', 28 * STUD, [-1.15, 1.15])
    underframe(v, 'black')
    half = v.length / 2
    top = DECK_BOTTOM + DECK_THICKNESS
    # Nez court à l'avant (vers -Z), bas et à chevrons.
    nose_front, nose_back = -half + .1, -half + .62
    nose_w, nose_h = .56, .34
    v.add('body', block((0, top + nose_h / 2, (nose_front + nose_back) / 2),
                        (nose_w, nose_h, nose_back - nose_front)))
    v.add('black', block((0, top + nose_h + .015, (nose_front + nose_back) / 2),
                         (nose_w - .02, .03, nose_back - nose_front - .02), .008))
    hazard_panel(v, (0, top + nose_h / 2), nose_w - .06, nose_h - .08, nose_front - .01, -1)
    # Cabine.
    cab_front, cab_back = nose_back, nose_back + .62
    cab_mid = (cab_front + cab_back) / 2
    cab_h = .64
    v.add('body', block((0, top + cab_h / 2, cab_mid),
                        (BODY_WIDTH - .04, cab_h, cab_back - cab_front)))
    v.add('black', block((0, top + cab_h + .03, cab_mid),
                         (BODY_WIDTH + .02, .06, cab_back - cab_front + .06), .02))
    v.add('window', block((0, top + .49, cab_front - .004), (.5, .2, .02), .006))
    for side in (-1, 1):
        v.add('window', block((side * (BODY_WIDTH / 2 - .016), top + .47, cab_mid),
                              (.02, .2, .38), .006))
    # Long capot : bande orange et dessus noir à ventilateurs.
    hood_front, hood_back = cab_back, half - .1
    hood_mid = (hood_front + hood_back) / 2
    hood_w, hood_h = .58, .5
    hood_len = hood_back - hood_front
    v.add('body', block((0, top + hood_h / 2, hood_mid), (hood_w, hood_h, hood_len)))
    v.add('stripe', block((0, top + .3, hood_mid), (hood_w + .012, .07, hood_len + .012), .006))
    v.add('black', block((0, top + hood_h + .02, hood_mid), (hood_w + .02, .04, hood_len + .02),
                         .01))
    for z in (hood_back - .3, hood_back - .72, hood_back - 1.14):
        v.add('chassis', cylinder((0, top + hood_h + .055, z), .16, .03, 'y', 24))
        v.add('black', cylinder((0, top + hood_h + .075, z), .05, .02, 'y', 12))
    for y in np.linspace(top + .12, top + .4, 4):
        v.add('black', block((0, y, hood_back + .006), (.4, .025, .02), .004))
    # Garde-corps en treillis le long des passerelles.
    for side in (-1, 1):
        x = side * (BODY_WIDTH / 2 - .02)
        railing(v, x, top, top + .26, hood_front + .05, hood_back - .02, 5)
        railing(v, x, top, top + .26, nose_front + .02, nose_back - .02, 1)
    # Phares avant et arrière.
    for x in (-.2, .2):
        v.add('light', cylinder((x, top + .08, nose_front - .03), .035, .02, 'z', 16))
        v.add('light', cylinder((x, top + .08, hood_back + .04), .03, .02, 'z', 16))
    v.add('light', cylinder((0, top + cab_h - .06, cab_front - .01), .03, .02, 'z', 16))
    # Réservoir entre les bogies, assez court et étroit pour laisser voir les roues.
    v.add('black', block((0, DECK_BOTTOM - .06, 0), (.46, .12, .8), .02))
    # Portes de cabine, poignées et marchepieds.
    for side in (-1, 1):
        x = side * (BODY_WIDTH / 2 - .02 + .009)
        v.add('body_dark', block((x, top + .3, cab_back - .14), (.012, .5, .2), .004))
        v.add('metal', block((x + side * .008, top + .28, cab_back - .2), (.01, .06, .015), .003))
        v.add('black', block((side * (BODY_WIDTH / 2 - .03), DECK_BOTTOM - .05, cab_back - .14),
                             (.06, .1, .16), .006))
        # Joints des portes de visite du capot.
        for z in np.arange(hood_front + .35, hood_back - .1, .4):
            v.add('body_dark', block((side * (hood_w / 2 + .004), top + .2, z), (.01, .3, .015),
                                     .003))
    # Chasse-pierres et klaxon.
    v.add('black', block((0, DECK_BOTTOM - .07, -half - .07), (BODY_WIDTH - .1, .06, .05), .01))
    v.add('metal', cylinder((.12, top + cab_h + .09, cab_mid + .1), .018, .08, 'z', 12))
    return v


def container_wagon():
    """Wagon plat de 28 studs portant un conteneur rouge au toit à tenons (nœud séparé)."""
    v = Vehicle('wagon_container', 28 * STUD, [-1.1, 1.1])
    underframe(v)
    top = DECK_BOTTOM + DECK_THICKNESS
    length, width, height = 3.2, .74, .64
    center = (0, top + height / 2 + .01, 0)
    v.add('container', block(center, (width, height, length), .015), 'container')
    for side in (-1, 1):
        # Panneau central plus sombre et montants, sans emblème.
        v.add('container_dark', block((side * (width / 2 + .004), center[1], 0),
                                      (.012, height - .1, 1.0), .004), 'container')
        for z in (-1.0, -.55, .55, 1.0):
            v.add('container_dark', block((side * (width / 2 + .004), center[1], z),
                                          (.012, height - .1, .03), .003), 'container')
    roof_y = top + height + .01
    # Version simplifiée : toit gris foncé uni, sans tenons.
    v.add('chassis', block((0, roof_y + .02, 0), (width, .04, length), .008), 'container')
    for end in (-1, 1):
        v.add('trim', block((0, roof_y + .05, end * (length / 2 - .06)), (width - .1, .04, .1),
                            .008), 'container')
        v.add('container_dark', block((0, center[1], end * (length / 2 + .004)),
                                      (width - .08, height - .1, .012), .004), 'container')
    # Nervures verticales des côtés, hors panneau central, et barres de fermeture à l'arrière.
    for side in (-1, 1):
        for z in np.concatenate((np.arange(-1.5, -.55, .19), np.arange(.6, 1.55, .19))):
            v.add('container_dark', block((side * (width / 2 + .006), center[1], z),
                                          (.012, height - .14, .04), .004), 'container')
    for x in (-.22, -.08, .08, .22):
        v.add('metal', block((x, center[1], length / 2 + .016), (.014, height - .14, .014), .003),
              'container')
    return v


def open_wagon():
    """Wagon tombereau haut de 24 studs : ridelles à tenons extérieurs et châssis noir."""
    v = Vehicle('wagon_open', 24 * STUD, [-.95, .95])
    underframe(v, 'black')
    top = DECK_BOTTOM + DECK_THICKNESS
    wall_h, wall_t = .5, .04
    inner = v.length - .14
    y = top + wall_h / 2
    for side in (-1, 1):
        x_face = side * (BODY_WIDTH / 2 - wall_t / 2)
        v.add('gondola', block((x_face, y, 0), (wall_t, wall_h, inner)))
        v.add('gondola', block((0, y, side * (inner / 2 - wall_t / 2)),
                               (BODY_WIDTH - 2 * wall_t, wall_h, wall_t)))
        outer = side * BODY_WIDTH / 2
        # Panneaux séparés par des montants, bandes haute et basse, sans tenons.
        for z in np.linspace(-inner / 2 + .03, inner / 2 - .03, 9):
            v.add('gondola_dark', block((outer + side * .015, y, z), (.03, wall_h + .02, .05),
                                        .006))
        for band_y in (top + .04, top + wall_h - .05):
            v.add('gondola_dark', block((outer + side * .008, band_y, 0), (.016, .04, inner),
                                        .005))
        v.add('gondola_dark', block((x_face, top + wall_h + .015, 0),
                                    (wall_t + .02, .03, inner + .02), .006))
        # Pièces jaunes entre les bogies.
        v.add('trim', cylinder((side * .2, DECK_BOTTOM - .05, 0), .03, 1.1, 'z', 12))
    v.add('black', block((0, top + .01, 0), (BODY_WIDTH - 2 * wall_t, .02, inner - 2 * wall_t)))
    return v


def bogie_model():
    """Construit le bogie commun, centré sur son pivot (origine au sol, axe vertical en Z = 0)."""
    v = Vehicle('bogie', AXLE_SPACING + .24, [0.])
    bogie(v, 0., 0)
    return v


def main():
    """Exporte les caisses sans bogies, le bogie commun et un descriptif des cotes."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    manifest = []
    common = bogie_model()
    bounds = common.scene().bounds
    # La bande de roulement repose sur le rail ; seul le boudin descend plus bas.
    assert abs(bounds[0][1] - (RAIL_TOP - FLANGE)) < 1e-6, 'bogie : roues hors du rail'
    common.scene(wheels=False).export(args.output / 'bogie.glb', include_normals=True)
    # Essieu monté commun, origine sur son axe : le jeu le place à Y = RAIL_TOP + WHEEL_RADIUS
    # (0,21), à ±AXLE_SPACING / 2 (0,21) du centre de chaque bogie, le long de la voie.
    axle = Vehicle('wheelset', 2 * WHEEL_RADIUS, [])
    wheelset(axle, (0., 0., 0.), 'wheels')
    axle.scene().export(args.output / 'wheelset.glb', include_normals=True)
    for vehicle in (locomotive(), container_wagon(), open_wagon()):
        complete = vehicle.scene()
        assert complete.bounds[1][0] - complete.bounds[0][0] < GAUGE + .3, \
            f'{vehicle.name}: trop large'
        body = vehicle.scene(bogies=False)
        assert body.bounds[0][1] > RAIL_TOP + 2 * WHEEL_RADIUS - .1, \
            f'{vehicle.name}: caisse trop basse pour les bogies'
        body.export(args.output / f'{vehicle.name}.glb', include_normals=True)
        desc = vehicle.describe()
        desc['bounds'] = body.bounds.tolist()
        manifest.append(desc)
        print(vehicle.name, desc['triangles'], flush=True)
    (args.output / 'rolling_stock.json').write_text(json.dumps(manifest, indent=2) + '\n')


if __name__ == '__main__':
    main()
