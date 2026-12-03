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


# --- Locomotive à vapeur et tender (N2.1) -------------------------------------------------
#
# Modèle original : silhouette classique d'une petite locomotive à tender, sans reprendre de
# machine existante identifiable. Repère identique au reste du matériel : avant vers -Z, Y vers
# le haut, origine au sol (dessous des traverses), au milieu de la longueur hors tampons.
# Les cotes partagées avec le jeu sont reprises dans src/simulation/steam_layout.hpp.

STEAM_PALETTE = {
    'steam_green': ('#1d4a35', .0, .4),
    'steam_green_dark': ('#143627', .0, .45),
    'brass': ('#c9a03c', .7, .3),
    'cream': ('#efe2bf', .0, .5),
    'wheel_red': ('#b5262b', .0, .45),
    'tyre': ('#2b2e31', .5, .4),
    'rod': ('#a3a9b0', .75, .3),
    'smokebox': ('#303336', .1, .6),
    'coal': ('#1b1c1e', .0, .8),
    'fire': ('#d8642a', .0, .6),
}
"""Couleurs de la vapeur : (couleur, métal, rugosité) par rôle, ajoutées à PALETTE."""
PALETTE.update(STEAM_PALETTE)

STEAM_LENGTH = 24 * STUD
"""Longueur hors tampons de la locomotive à vapeur (3 unités)."""
TENDER_LENGTH = 16 * STUD
"""Longueur hors tampons du tender (2 unités)."""
DRIVER_RADIUS = .16
"""Rayon de roulement des trois roues motrices couplées."""
DRIVER_Z = (-.40, .02, .44)
"""Position des trois essieux moteurs le long du châssis (avant, milieu, arrière)."""
DRIVER_AXLE_Y = RAIL_TOP + DRIVER_RADIUS
"""Hauteur des essieux moteurs et de l'axe des cylindres."""
PONY_RADIUS = .09
"""Rayon des roues de l'essieu porteur avant."""
PONY_Z = -1.25
"""Position de l'essieu porteur avant."""
TENDER_AXLE_Z = .55
"""Demi-empattement des deux essieux du tender."""
CRANK_RADIUS = .07
"""Rayon de manivelle : distance de l'axe d'une roue motrice à son maneton."""
PIN_PHASE = {1: 0., -1: math.pi / 2}
"""Calage des manetons par côté (+1 droite, -1 gauche), en radians, roulis nul.

Convention de l'angle a : point (y, z) = (r cos a, -r sin a) autour de l'axe ; le roulis du jeu
fait croître a quand la locomotive avance (le haut de la roue part vers l'avant, -Z).
"""
RETURN_LEAD = math.pi / 2
"""Avance du maneton de contre-manivelle sur le maneton principal, en radians."""
RETURN_RADIUS = .05
"""Distance de l'axe de la roue du milieu au maneton de contre-manivelle."""
CYLINDER_Z = (-1.10, -.77)
"""Fond avant et fond arrière des cylindres."""
CYLINDER_RADIUS = .07
"""Rayon des cylindres."""
CONNECTING_ROD = .62
"""Longueur de la bielle motrice, entre maneton et crosse."""
COUPLING_ROD = DRIVER_Z[1] - DRIVER_Z[0]
"""Entraxe des manetons reliés par la bielle d'accouplement (de part et d'autre du milieu)."""
PISTON_ROD = .33
"""Longueur de la tige de piston, depuis l'axe de la crosse vers l'avant."""
ECCENTRIC_ROD = .45
"""Longueur de la barre d'excentrique, de la contre-manivelle au tiroir."""
VALVE_ROD = .47
"""Longueur de la tige de tiroir, vers l'avant depuis son articulation."""
VALVE_Y = .40
"""Hauteur de la tige de tiroir, au-dessus des cylindres."""
ROD_X = {'coupling': .355, 'connecting': .385, 'return': .405, 'eccentric': .42, 'valve': .385}
"""Plans latéraux (|x|) des pièces mobiles, de la roue vers l'extérieur."""
STEAM_BUDGETS = {'loco_steam': 9000, 'steam_tender': 4000, 'steam_driver_wheelset': 4000,
                 'steam_pony_wheelset': 3000, 'steam_tender_wheelset': 3000, 'rod': 600}
"""Budgets de triangles par modèle ; 'rod' vaut pour chaque pièce mobile."""
STEAM_SWEPT_LIMIT = .663 - .05
"""Demi-largeur balayée maximale en R40 : poutres du pont à treillis moins la marge exigée."""


def crank_point(angle, radius):
    """Retourne (y, z) d'un point de manivelle selon la convention de PIN_PHASE."""
    return radius * math.cos(angle), -radius * math.sin(angle)


def frustum(center, r_bottom, r_top, height, sections=24):
    """Construit un tronc de cône vertical fermé, base en center (convexe, donc étanche)."""
    x0, y0, z0 = center
    points = []
    for r, y in ((r_bottom, y0), (r_top, y0 + height)):
        points.extend((x0 + r * math.cos(t), y, z0 + r * math.sin(t))
                      for t in np.linspace(0, 2 * math.pi, sections, endpoint=False))
    return tm.convex.convex_hull(points)


def ring(center, r_in, r_out, width, sections=28):
    """Construit un anneau fermé d'axe X (bandage, jante)."""
    mesh = tm.creation.annulus(r_in, r_out, width, sections=sections)
    mesh.apply_transform(tm.transformations.rotation_matrix(math.pi / 2, [0, 1, 0]))
    mesh.apply_translation(center)
    return mesh


def link(x, start, end, thickness, height_start, height_end=None):
    """Construit une barre plate dans le plan (y, z), d'épaisseur latérale donnée, effilée.

    @param start Extrémité (y, z) de départ ; @param end extrémité (y, z) d'arrivée.
    """
    height_end = height_start if height_end is None else height_end
    (y0, z0), (y1, z1) = start, end
    length = math.hypot(y1 - y0, z1 - z0)
    ny, nz = -(z1 - z0) / length, (y1 - y0) / length
    points = []
    for (y, z), h in (((y0, z0), height_start), ((y1, z1), height_end)):
        for s in (-.5, .5):
            for dx in (-thickness / 2, thickness / 2):
                points.append((x + dx, y + s * h * ny, z + s * h * nz))
    return tm.convex.convex_hull(points)


def steam_wheelset(name, radius, spokes, crank=False):
    """Essieu monté à roues rouges à rayons, origine sur l'axe, tourné autour de X en roulant.

    Avec crank, chaque roue porte un contrepoids et un maneton calé selon PIN_PHASE : le
    maneton dépasse jusqu'au plan de la contre-manivelle pour porter les bielles.
    """
    v = Vehicle(name, 2 * radius, [])
    node = 'wheels'
    v.add('tyre', cylinder((0, 0, 0), .02, 2 * (GAUGE / 2 + WHEEL_WIDTH / 2 + .008), 'x', 12),
          node)
    rim = min(.03, radius * .22)
    for side in (-1, 1):
        xc = side * GAUGE / 2
        outer = side * (GAUGE / 2 + WHEEL_WIDTH / 2)
        v.add('tyre', ring((xc, 0, 0), radius - rim * .6, radius, WHEEL_WIDTH), node)
        v.add('tyre', ring((side * (GAUGE / 2 - WHEEL_WIDTH / 2 - .005), 0, 0), radius - rim * .6,
                           radius + FLANGE, .01), node)
        v.add('wheel_red', ring((xc, 0, 0), radius - rim * 1.4, radius - rim * .55,
                                WHEEL_WIDTH * .7), node)
        hub = radius * .24
        v.add('wheel_red', cylinder((xc, 0, 0), hub, WHEEL_WIDTH * .8, 'x', 16), node)
        v.add('brass', cylinder((outer + side * .004, 0, 0), hub * .5, .01, 'x', 12), node)
        span = radius - rim * 1.2 - hub * .8
        for k in range(spokes):
            angle = 2 * math.pi * (k + .5) / spokes
            y, z = crank_point(angle, hub * .8 + span / 2)
            v.add('wheel_red', block((xc, y, z), (WHEEL_WIDTH * .45, span + .01, radius * .12),
                                     .002, [1, 0, 0], -angle), node)
        if not crank:
            continue
        phase = PIN_PHASE[side]
        # Contrepoids en croissant, à l'opposé du maneton, entre moyeu et jante.
        arc = np.linspace(phase + math.pi - .55, phase + math.pi + .55, 7)
        points = []
        for r in (radius * .5, radius - rim * 1.3):
            for a in arc:
                y, z = crank_point(a, r)
                points.extend(((xc - WHEEL_WIDTH * .3, y, z), (xc + WHEEL_WIDTH * .3, y, z)))
        v.add('wheel_red', tm.convex.convex_hull(points), node)
        # Bossage et maneton jusqu'au plan de la contre-manivelle.
        y, z = crank_point(phase, CRANK_RADIUS)
        v.add('wheel_red', cylinder((outer + side * .002, y, z), .032, .012, 'x', 14), node)
        pin_end = side * (ROD_X['return'] + .012)
        v.add('rod', cylinder(((outer + pin_end) / 2, y, z), .014, abs(pin_end - outer), 'x', 10),
              node)
    return v


def steam_locomotive():
    """Locomotive à vapeur de 24 studs : châssis rigide, trois essieux couplés, bissel avant.

    Seule la caisse est exportée : roues et bielles sont des modèles séparés que le jeu place
    et anime. Chaudière vert sapin cerclée de laiton, dôme et cheminée évasée en laiton, boîte
    à fumée graphite, cabine crème ouverte à l'arrière (foyer visible), chasse-pierres et phare.
    """
    v = Vehicle('loco_steam', STEAM_LENGTH, [DRIVER_Z[0], DRIVER_Z[2]])
    half = v.length / 2
    plate_y, plate_t = .455, .03
    plate_top = plate_y + plate_t / 2
    # Longerons intérieurs et traverses de tête.
    for side in (-1, 1):
        v.add('black', block((side * .24, .31, 0), (.04, .26, 2 * half - .2), .008))
    for end in (-1, 1):
        v.add('wheel_red', block((0, .36, end * (half - .05)), (BODY_WIDTH, .12, .1), .01))
        for x in (-.24, .24):
            v.add('black', cylinder((x, .36, end * (half + .02)), .03, .06, 'z', 14))
            v.add('rod', cylinder((x, .36, end * (half + .055)), .05, .015, 'z', 16))
        v.add('black', block((0, .34, end * (half + .04)), (.1, .05, .08), .006))
    # Tablier (passerelles) vert foncé au-dessus des roues, bordure laiton.
    v.add('steam_green_dark', block((0, plate_y, 0), (BODY_WIDTH, plate_t, 2 * half - .12), .006))
    for side in (-1, 1):
        v.add('brass', block((side * (BODY_WIDTH / 2 + .004), plate_y, 0),
                             (.01, .012, 2 * half - .14), .002))
    # Boîte à fumée, porte et chaudière vert sapin cerclée de laiton.
    boiler_y, boiler_r = plate_top + .2, .2
    smoke_front, smoke_back = -half + .14, -.95
    v.add('smokebox', cylinder((0, boiler_y, (smoke_front + smoke_back) / 2), boiler_r + .01,
                               smoke_back - smoke_front, 'z', 32))
    v.add('smokebox', cylinder((0, boiler_y, smoke_front - .01), boiler_r - .02, .025, 'z', 32))
    v.add('brass', cylinder((0, boiler_y, smoke_front - .026), .025, .012, 'z', 12))
    v.add('black', block((0, plate_top + .05, (smoke_front + smoke_back) / 2),
                         (.42, .1, smoke_back - smoke_front), .01))
    boiler_back = .58
    v.add('steam_green', cylinder((0, boiler_y, (smoke_back + boiler_back) / 2), boiler_r,
                                  boiler_back - smoke_back, 'z', 32))
    for z in (smoke_back + .02, -.45, .05, boiler_back - .04):
        v.add('brass', cylinder((0, boiler_y, z), boiler_r + .006, .03, 'z', 32))
    # Rambardes le long de la chaudière.
    for side in (-1, 1):
        v.add('brass', cylinder((side * (boiler_r + .03), boiler_y + .06, -.2), .008, 1.4, 'z', 8))
    # Cheminée évasée, dôme et soupapes en laiton.
    top_y = boiler_y + boiler_r
    chimney_z = -1.17
    v.add('brass', cylinder((0, top_y - .02 + .09, chimney_z), .06, .18, 'y', 20))
    v.add('brass', frustum((0, top_y + .16, chimney_z), .06, .095, .1, 24))
    v.add('black', cylinder((0, top_y + .26, chimney_z), .07, .004, 'y', 20))
    dome_z = -.2
    v.add('brass', cylinder((0, top_y + .02, dome_z), .085, .1, 'y', 24))
    dome = tm.creation.icosphere(2, .085)
    dome.apply_translation((0, top_y + .07, dome_z))
    v.add('brass', dome)
    v.add('brass', cylinder((0, top_y + .03, .35), .03, .1, 'y', 12))
    v.add('brass', cylinder((0, top_y + .1, .35), .012, .06, 'y', 8))
    # Phare sur le haut de la boîte à fumée, tourné vers l'avant.
    lamp_y, lamp_z = top_y + .06, smoke_front + .06
    v.add('black', block((0, lamp_y, lamp_z), (.09, .09, .08), .01))
    v.add('light', cylinder((0, lamp_y, lamp_z - .045), .032, .012, 'z', 16))
    # Selle des cylindres, cylindres, boîtes à tiroir et glissières de crosse.
    cyl_mid = (CYLINDER_Z[0] + CYLINDER_Z[1]) / 2
    cyl_len = CYLINDER_Z[1] - CYLINDER_Z[0]
    v.add('black', block((0, DRIVER_AXLE_Y + .05, cyl_mid), (.66, .14, cyl_len - .04), .01))
    for side in (-1, 1):
        x = side * ROD_X['connecting']
        v.add('steam_green', cylinder((x, DRIVER_AXLE_Y, cyl_mid), CYLINDER_RADIUS, cyl_len, 'z',
                                      24))
        for z in CYLINDER_Z:
            v.add('brass', cylinder((x, DRIVER_AXLE_Y, z), CYLINDER_RADIUS + .006, .02, 'z', 24))
        v.add('steam_green_dark', block((x, VALVE_Y - .02, cyl_mid + .01), (.09, .1, cyl_len - .06),
                                        .01))
        for dy in (-.035, .035):
            v.add('rod', block((x, DRIVER_AXLE_Y + dy, -.62), (.016, .012, .30), .002))
        v.add('black', block((side * .38, .39, -.45), (.03, .12, .03), .005))
    # Bissel : longerons courts et boîtes autour de l'essieu porteur.
    for side in (-1, 1):
        v.add('black', block((side * .22, RAIL_TOP + PONY_RADIUS + .02, PONY_Z), (.03, .07, .22),
                             .006))
    # Boîtes d'essieu des roues motrices, sur les longerons.
    for z in DRIVER_Z:
        for side in (-1, 1):
            v.add('black', block((side * .245, DRIVER_AXLE_Y, z), (.05, .07, .08), .006))
    # Chasse-pierres en coin, à barreaux, sous la traverse avant.
    tip = -half - .06
    points = []
    for x, z in ((-.3, -half + .02), (.3, -half + .02), (0, tip)):
        points.extend(((x, RAIL_TOP + .03, z), (x * .9, .3, z + .01 if x else z + .03)))
    v.add('wheel_red', tm.convex.convex_hull(points))
    for x in (-.18, -.06, .06, .18):
        v.add('black', block((x, .19, -half - .015 - .04 * (1 - abs(x) / .3)), (.025, .16, .02),
                             .004))
    # Cabine crème ouverte à l'arrière : face avant à hublots, flancs à baie, toit vert.
    cab_front, cab_back = .55, half - .08
    cab_mid = (cab_front + cab_back) / 2
    cab_len = cab_back - cab_front
    cab_top = 1.06
    wall = .03
    v.add('cream', block((0, (plate_top + cab_top) / 2, cab_front + wall / 2),
                         (BODY_WIDTH - .02, cab_top - plate_top, wall), .006))
    for x in (-.2, .2):
        v.add('window', cylinder((x, cab_top - .2, cab_front - .003), .055, .012, 'z', 16))
        # Cerclage laiton du hublot, plus mince que la vitre qui le recouvre au centre.
        v.add('brass', cylinder((x, cab_top - .2, cab_front - .001), .068, .004, 'z', 16))
    for side in (-1, 1):
        x = side * (BODY_WIDTH / 2 - .01 - wall / 2)
        v.add('cream', block((x, plate_top + .17, cab_mid), (wall, .34, cab_len), .006))
        v.add('cream', block((x, cab_top - .05, cab_mid), (wall, .1, cab_len), .006))
        v.add('cream', block((x, (plate_top + cab_top) / 2, cab_front + .06), (wall, cab_top -
                                                                               plate_top, .12),
                             .006))
        v.add('cream', block((x, (plate_top + cab_top) / 2, cab_back - .05), (wall, cab_top -
                                                                              plate_top, .1),
                             .006))
        v.add('steam_green', block((x + side * .004, plate_top + .3, cab_mid), (.012, .03,
                                                                                cab_len + .01),
                                   .003))
        # Main courante de cabine.
        v.add('brass', cylinder((side * (BODY_WIDTH / 2 + .01), plate_top + .25, cab_back - .01),
                                .008, .3, 'y', 8))
    v.add('steam_green', block((0, cab_top + .03, cab_mid + .02), (BODY_WIDTH + .04, .05,
                                                                   cab_len + .12), .015))
    # Foyer : façade noire et porte orangée visibles par l'arrière ouvert de la cabine.
    v.add('black', block((0, plate_top + .22, cab_front + .1), (.46, .44, .14), .01))
    v.add('fire', block((0, plate_top + .16, cab_front + .175), (.14, .1, .012), .003))
    v.add('brass', cylinder((.12, plate_top + .38, cab_front + .18), .03, .02, 'z', 12))
    v.add('brass', cylinder((-.12, plate_top + .38, cab_front + .18), .03, .02, 'z', 12))
    # Marchepieds sous la cabine.
    for side in (-1, 1):
        v.add('black', block((side * (BODY_WIDTH / 2 - .02), .3, cab_back - .1), (.06, .02, .12),
                             .004))
        v.add('black', block((side * (BODY_WIDTH / 2 - .02), .38, cab_back - .1), (.015, .16, .1),
                             .003))
    return v


def steam_tender():
    """Tender à deux essieux de 16 studs : longerons extérieurs, caisse à eau, soute à charbon.

    Seule la caisse est exportée : les deux essieux (steam_tender_wheelset) sont placés par le
    jeu à ±TENDER_AXLE_Z. Les tampons et feux arrière sont à l'arrière (+Z).
    """
    v = Vehicle('steam_tender', TENDER_LENGTH, [-TENDER_AXLE_Z, TENDER_AXLE_Z])
    half = v.length / 2
    wheel_y = RAIL_TOP + WHEEL_RADIUS
    deck_y = DECK_BOTTOM + DECK_THICKNESS / 2
    deck_top = DECK_BOTTOM + DECK_THICKNESS
    v.add('black', block((0, deck_y, 0), (BODY_WIDTH, DECK_THICKNESS, v.length - .04), .01))
    # Longerons extérieurs à boîtes d'essieu et ressorts : les roues restent visibles.
    for side in (-1, 1):
        x = side * (FRAME_X + .005)
        v.add('black', block((x, DECK_BOTTOM - .025, 0), (.025, .05, v.length - .3), .006))
        for z in (-TENDER_AXLE_Z, TENDER_AXLE_Z):
            v.add('black', block((x + side * .01, (wheel_y + DECK_BOTTOM - .06) / 2, z),
                                 (.03, DECK_BOTTOM - wheel_y + .02, .07), .006))
            v.add('rod', block((x + side * .015, wheel_y + .07, z), (.02, .02, .2), .004))
    for end in (-1, 1):
        v.add('wheel_red', block((0, deck_y - .02, end * (half - .04)), (BODY_WIDTH + .01, .1,
                                                                          .08), .01))
        for x in (-.24, .24):
            v.add('black', cylinder((x, deck_y - .02, end * (half + .02)), .03, .06, 'z', 14))
            v.add('rod', cylinder((x, deck_y - .02, end * (half + .055)), .05, .015, 'z', 16))
        v.add('black', block((0, deck_y - .04, end * (half + .04)), (.1, .05, .08), .006))
    # Caisse à eau vert sapin, filets laiton, soute avant plus basse et chargée de charbon.
    tank_front, tank_back = -half + .2, half - .1
    tank_top = deck_top + .43
    tank_w = BODY_WIDTH - .03
    v.add('steam_green', block((0, (deck_top + tank_top) / 2, (tank_front + tank_back) / 2),
                               (tank_w, tank_top - deck_top, tank_back - tank_front), .012))
    for y in (deck_top + .06, tank_top - .05):
        v.add('brass', block((0, y, (tank_front + tank_back) / 2),
                             (tank_w + .012, .014, tank_back - tank_front + .012), .003))
    v.add('steam_green_dark', block((0, tank_top + .015, .45), (tank_w - .04, .03, .7), .006))
    v.add('brass', cylinder((0, tank_top + .045, .55), .07, .03, 'y', 16))
    # Hausses de la soute et tas de charbon reproductible (blocs fixes, sans hasard).
    coal_back = .1
    for side in (-1, 1):
        v.add('steam_green', block((side * (tank_w / 2 - .015), tank_top + .06,
                                    (tank_front + coal_back) / 2),
                                   (.03, .12, coal_back - tank_front), .006))
    v.add('steam_green', block((0, tank_top + .06, coal_back), (tank_w, .12, .03), .006))
    v.add('coal', block((0, tank_top + .04, (tank_front + coal_back) / 2),
                        (tank_w - .06, .08, coal_back - tank_front - .04), .01))
    for k, (x, z, s) in enumerate(((-.18, -.55, .11), (.02, -.6, .13), (.2, -.5, .1),
                                   (-.1, -.3, .12), (.12, -.25, .11), (-.22, -.12, .09),
                                   (.05, -.05, .1), (.22, -.02, .08))):
        rock = tm.creation.icosphere(0, s / 2)
        rock.apply_transform(tm.transformations.rotation_matrix(.7 * k, [0, 1, 0]))
        rock.apply_translation((x, tank_top + .08 + .02 * (k % 3), z))
        v.add('coal', rock)
    # Plateau avant, coffres à outils et passerelle vers la cabine.
    v.add('steam_green_dark', block((-.2, deck_top + .1, -half + .12), (.22, .2, .14), .01))
    v.add('steam_green_dark', block((.2, deck_top + .1, -half + .12), (.22, .2, .14), .01))
    # Échelle arrière et marchepieds.
    for x in (-.12, .12):
        v.add('black', block((x, (deck_top + tank_top) / 2, tank_back + .012), (.015, .4, .015),
                             .003))
    for y in np.linspace(deck_top + .08, tank_top - .06, 4):
        v.add('black', block((0, y, tank_back + .012), (.24, .012, .015), .003))
    for side in (-1, 1):
        for end in (-1, 1):
            v.add('black', block((side * (BODY_WIDTH / 2 - .02), DECK_BOTTOM - .05,
                                  end * (half - .2)), (.06, .02, .1), .004))
    return v


def steam_rods():
    """Pièces mobiles du mécanisme, chacune centrée sur son articulation, plan latéral x = 0.

    Le jeu les place à ±ROD_X de l'axe et les anime d'après l'angle des roues motrices :
    - steam_coupling_rod : bielle d'accouplement, origine au maneton du milieu, horizontale ;
    - steam_connecting_rod : bielle motrice, origine au maneton du milieu, vers l'avant (-Z)
      jusqu'à la crosse, inclinée par le jeu autour de X ;
    - steam_crosshead : crosse et tige de piston, origine à l'axe de la crosse ;
    - steam_return_crank : contre-manivelle, origine au maneton du milieu, tourne avec la roue ;
    - steam_eccentric_rod : barre d'excentrique, origine à la contre-manivelle, vers l'avant ;
    - steam_valve_rod : tige de tiroir, origine à son articulation, horizontale vers l'avant.
    """
    rods = []
    coupling = Vehicle('steam_coupling_rod', 2 * COUPLING_ROD, [])
    coupling.add('rod', link(0, (0, -COUPLING_ROD), (0, COUPLING_ROD), .018, .034, .034))
    for z in (-COUPLING_ROD, 0, COUPLING_ROD):
        coupling.add('rod', cylinder((0, 0, z), .026, .02, 'x', 14))
    rods.append(coupling)
    connecting = Vehicle('steam_connecting_rod', CONNECTING_ROD, [])
    connecting.add('rod', link(0, (0, 0), (0, -CONNECTING_ROD), .018, .042, .028))
    connecting.add('rod', cylinder((0, 0, 0), .034, .022, 'x', 16))
    connecting.add('rod', cylinder((0, 0, -CONNECTING_ROD), .022, .022, 'x', 12))
    rods.append(connecting)
    crosshead = Vehicle('steam_crosshead', PISTON_ROD, [])
    crosshead.add('rod', block((0, 0, 0), (.03, .05, .07), .006))
    crosshead.add('rod', cylinder((0, 0, -PISTON_ROD / 2 - .02), .012, PISTON_ROD - .04, 'z', 10))
    crosshead.add('brass', cylinder((0, 0, 0), .012, .036, 'x', 10))
    rods.append(crosshead)
    ret = Vehicle('steam_return_crank', CRANK_RADIUS, [])
    ey, ez = crank_point(RETURN_LEAD, RETURN_RADIUS)
    py, pz = crank_point(0., CRANK_RADIUS)
    ret.add('rod', link(0, (0, 0), (ey - py, ez - pz), .012, .03, .02))
    ret.add('rod', cylinder((0, 0, 0), .024, .014, 'x', 12))
    ret.add('brass', cylinder((0, ey - py, ez - pz), .014, .02, 'x', 10))
    rods.append(ret)
    eccentric = Vehicle('steam_eccentric_rod', ECCENTRIC_ROD, [])
    eccentric.add('rod', link(0, (0, 0), (0, -ECCENTRIC_ROD), .012, .022, .018))
    eccentric.add('rod', cylinder((0, 0, 0), .018, .016, 'x', 10))
    # L'articulation avant rejoint latéralement la tige de tiroir, plus près du châssis ; elle
    # est symétrique pour que le même modèle serve aux deux côtés.
    eccentric.add('rod', cylinder((0, 0, -ECCENTRIC_ROD), .014,
                                  2 * (ROD_X['eccentric'] - ROD_X['valve']) + .012, 'x', 10))
    rods.append(eccentric)
    valve = Vehicle('steam_valve_rod', VALVE_ROD, [])
    valve.add('rod', cylinder((0, 0, -VALVE_ROD / 2), .01, VALVE_ROD, 'z', 10))
    valve.add('rod', block((0, 0, -.02), (.02, .03, .05), .004))
    rods.append(valve)
    return rods


def swept_half_width(scene, pivots, radius):
    """Demi-largeur balayée d'une caisse sur un cercle : écart maximal à l'axe de la voie.

    Les deux points de la caisse posés sur la voie (pivots, en z local) sont sur le cercle ;
    la caisse suit leur corde, comme dans le jeu. Seuls les sommets au-dessus du rail comptent.
    """
    front, rear = pivots
    angle = (rear - front) / radius
    f = np.array([radius, 0.])
    r = np.array([radius * math.cos(angle), radius * math.sin(angle)])
    axis = (r - f) / np.linalg.norm(r - f)
    normal = np.array([axis[1], -axis[0]])
    middle = (f + r) / 2
    worst = 0.
    for mesh in scene.dump():
        points = mesh.vertices[mesh.vertices[:, 1] > RAIL_TOP]
        if len(points) == 0:
            continue
        along = points[:, 2] - (front + rear) / 2
        world = middle + np.outer(along, axis) + np.outer(points[:, 0], normal)
        worst = max(worst, float(np.abs(np.linalg.norm(world, axis=1) - radius).max()))
    return worst


def export_steam(output, manifest):
    """Exporte la vapeur : caisses, essieux, pièces mobiles ; contrôle budgets et gabarit."""
    def triangles(vehicle):
        return sum(len(m.faces) for ms in vehicle.parts.values() for m in ms)

    def save(vehicle, budget, extra=None):
        count = triangles(vehicle)
        assert count <= budget, f'{vehicle.name}: {count} triangles > {budget}'
        scene = vehicle.scene()
        scene.export(output / f'{vehicle.name}.glb', include_normals=True)
        desc = {'id': vehicle.name, 'triangles': count, 'bounds': scene.bounds.tolist()}
        desc.update(extra or {})
        manifest.append(desc)
        print(vehicle.name, count, flush=True)
        return scene

    loco = steam_locomotive()
    loco_scene = save(loco, STEAM_BUDGETS['loco_steam'],
                      {'length': loco.length, 'drivers': DRIVER_Z, 'pony': PONY_Z})
    tender = steam_tender()
    tender_scene = save(tender, STEAM_BUDGETS['steam_tender'],
                        {'length': tender.length, 'axles': [-TENDER_AXLE_Z, TENDER_AXLE_Z]})
    for scene, length in ((loco_scene, STEAM_LENGTH), (tender_scene, TENDER_LENGTH)):
        low, high = scene.bounds
        assert high[0] - low[0] < GAUGE + .3, 'vapeur : trop large'
        # Hauteur bornée par celle de la diesel (gabarit des ponts à treillis).
        assert high[1] < 1.178 + 1e-9, f'vapeur : trop haute ({high[1]})'
        assert abs(high[2] - low[2] - length) < .2, 'vapeur : longueur hors tampons'
    # Gabarit balayé en courbe R40 (rayon 5, plus petite courbe pontée) : marge d'au moins
    # VEHICLE_MARGIN (0,05) jusqu'à la face intérieure des poutres du pont à treillis la plus
    # proche de l'axe (0,663, voir art/prototypes/bridge/README.md).
    for scene, pivots in ((loco_scene, (DRIVER_Z[0], DRIVER_Z[2])),
                          (tender_scene, (-TENDER_AXLE_Z, TENDER_AXLE_Z))):
        swept = swept_half_width(scene, pivots, 5.)
        print(f'  gabarit balayé R40 : {swept:.3f}', flush=True)
        assert swept <= STEAM_SWEPT_LIMIT, f'vapeur : gabarit R40 {swept}'
    for name, radius, spokes, crank in (('steam_driver_wheelset', DRIVER_RADIUS, 12, True),
                                        ('steam_pony_wheelset', PONY_RADIUS, 8, False),
                                        ('steam_tender_wheelset', WHEEL_RADIUS, 10, False)):
        wheels = steam_wheelset(name, radius, spokes, crank)
        scene = save(wheels, STEAM_BUDGETS[name], {'radius': radius})
        # Le boudin descend sous le rail ; la bande de roulement repose sur lui.
        assert abs(scene.bounds[0][1] + radius + FLANGE) < 1e-6, f'{name}: rayon'
    for rod in steam_rods():
        save(rod, STEAM_BUDGETS['rod'])


# --- Trois nouveaux wagons (N3.2) ---------------------------------------------------------
#
# Wagons originaux de 28 studs, sur les mêmes bogies (centres à ±1,1) et essieux que le wagon
# porte-conteneur : le jeu les place avec les mêmes cotes (kWagonHalfLength, kWagonBogieOffset).

WAGON_PALETTE = {
    'tank': ('#f2b705', .0, .4),
    'tank_dark': ('#c98f00', .05, .45),
    'tombereau': ('#3f8f3a', .0, .45),
    'tombereau_dark': ('#2d6a2a', .05, .5),
    'coach_cream': ('#f3e6c4', .0, .5),
    'coach_red': ('#c4281c', .0, .45),
    'coach_roof': ('#5b6168', .1, .6),
}
"""Couleurs jouet des nouveaux wagons : (couleur, métal, rugosité) par rôle, ajoutées à PALETTE."""
PALETTE.update(WAGON_PALETTE)

WAGON_LENGTH = 28 * STUD
"""Longueur hors tampons des nouveaux wagons (3,5 unités), celle du wagon porte-conteneur."""
WAGON_BOGIES = [-1.1, 1.1]
"""Centres des bogies des nouveaux wagons, ceux du wagon porte-conteneur."""
WAGON_BUDGET = 8000
"""Budget de triangles de chaque nouvelle caisse (sans bogies ni essieux)."""
WAGON_HEIGHT_LIMIT = 1.178
"""Hauteur maximale d'une caisse : celle de la diesel, qui fixe le gabarit des ponts."""


def ladder(vehicle, x, y_bottom, y_top, z, rungs, role='metal'):
    """Ajoute une échelle verticale plaquée sur une face latérale : deux montants et barreaux."""
    for dz in (-.05, .05):
        vehicle.add(role, block((x, (y_bottom + y_top) / 2, z + dz), (.018, y_top - y_bottom, .018),
                                .004))
    for y in np.linspace(y_bottom + .05, y_top - .05, rungs):
        vehicle.add(role, block((x, y, z), (.014, .014, .1), .003))


def tank_wagon():
    """Wagon-citerne de 28 studs : citerne jaune cerclée, fonds bombés, dôme, échelles."""
    v = Vehicle('wagon_tank', WAGON_LENGTH, WAGON_BOGIES)
    underframe(v, 'black')
    top = DECK_BOTTOM + DECK_THICKNESS
    radius = .28
    length = 2.9
    axis_y = top + .05 + radius
    v.add('tank', cylinder((0, axis_y, 0), radius, length, 'z', 32))
    for end in (-1, 1):
        # Fond bombé en deux étages, plus sombre, et selle noire sous la citerne.
        v.add('tank_dark', cylinder((0, axis_y, end * (length / 2 + .02)), radius - .03, .04, 'z',
                                    32))
        v.add('tank_dark', cylinder((0, axis_y, end * (length / 2 + .055)), radius - .13, .03,
                                    'z', 24))
        v.add('black', block((0, top + .05, end * 1.05), (.5, .1, .16), .01))
    # Cerclages légèrement en saillie.
    for z in (-1.2, -.4, .4, 1.2):
        v.add('tank_dark', cylinder((0, axis_y, z), radius + .012, .04, 'z', 32))
    # Dôme de remplissage et son couvercle métallique.
    v.add('tank_dark', cylinder((0, axis_y + radius + .02, 0), .11, .1, 'y', 24))
    v.add('metal', cylinder((0, axis_y + radius + .08, 0), .12, .025, 'y', 24))
    # Petite plateforme autour du dôme, échelles de chaque côté et vannes de vidange.
    v.add('black', block((0, axis_y + radius - .015, 0), (.3, .02, .42), .005))
    for side in (-1, 1):
        ladder(v, side * (radius + .03), top + .02, axis_y + radius - .02, 0, 6)
        v.add('metal', cylinder((side * .12, top + .02, .7), .03, .06, 'y', 12))
    return v


def coal_wagon():
    """Tombereau de 28 studs chargé de charbon : ridelles vertes à montants, tas de gaillettes."""
    v = Vehicle('wagon_coal', WAGON_LENGTH, WAGON_BOGIES)
    underframe(v, 'black')
    top = DECK_BOTTOM + DECK_THICKNESS
    wall_h, wall_t = .42, .04
    inner = v.length - .14
    y = top + wall_h / 2
    for side in (-1, 1):
        x_face = side * (BODY_WIDTH / 2 - wall_t / 2)
        v.add('tombereau', block((x_face, y, 0), (wall_t, wall_h, inner)))
        v.add('tombereau', block((0, y, side * (inner / 2 - wall_t / 2)),
                                 (BODY_WIDTH - 2 * wall_t, wall_h, wall_t)))
        outer = side * BODY_WIDTH / 2
        # Montants, bande haute et porte centrale à deux battants.
        for z in np.linspace(-inner / 2 + .03, inner / 2 - .03, 11):
            v.add('tombereau_dark', block((outer + side * .015, y, z), (.03, wall_h + .02, .05),
                                          .006))
        v.add('tombereau_dark', block((x_face, top + wall_h + .015, 0),
                                      (wall_t + .02, .03, inner + .02), .006))
        v.add('metal', block((outer + side * .012, y, 0), (.02, .05, .7), .005))
    v.add('black', block((0, top + .01, 0), (BODY_WIDTH - 2 * wall_t, .02, inner - 2 * wall_t)))
    # Charbon : couche plane sous les ridelles, puis gaillettes sur une grille régulière dont la
    # hauteur et l'inclinaison suivent des formules fixes (tas bombé au centre, aucun hasard).
    fill_top = top + wall_h - .06
    v.add('coal', block((0, (top + .03 + fill_top) / 2, 0),
                        (BODY_WIDTH - 2 * wall_t - .01, fill_top - top - .03,
                         inner - 2 * wall_t - .01), .01))
    rows, columns = 13, 4
    for i in range(rows):
        z = -inner / 2 + .2 + i * (inner - .4) / (rows - 1)
        for j in range(columns):
            x = (j - (columns - 1) / 2) * .15
            crest = math.cos(z / inner * math.pi) * (1. - abs(x) / .5)
            size = .09 + .02 * ((i * 7 + j * 3) % 4) / 3
            lump_y = fill_top + .02 + .1 * crest
            tilt = .35 * math.sin(i * 1.7 + j * 2.3)
            v.add('coal', block((x, lump_y, z), (size, size * .8, size * 1.1), .012, [0, 1, 0],
                                tilt))
    return v


def passenger_coach():
    """Voiture de voyageurs de 28 studs : caisse crème à soubassement rouge, fenêtres, toit."""
    v = Vehicle('coach_passenger', WAGON_LENGTH, WAGON_BOGIES)
    underframe(v, 'black')
    top = DECK_BOTTOM + DECK_THICKNESS
    body_len = v.length - .2
    body_h = .56
    width = BODY_WIDTH - .02
    v.add('coach_cream', block((0, top + body_h / 2, 0), (width, body_h, body_len), .015))
    # Soubassement rouge et filet rouge sous le toit, en légère saillie.
    v.add('coach_red', block((0, top + .1, 0), (width + .014, .2, body_len + .014), .01))
    v.add('coach_red', block((0, top + body_h - .05, 0), (width + .01, .03, body_len + .01),
                             .006))
    # Fenêtres régulières et portes d'extrémité sur chaque face.
    door_z = body_len / 2 - .2
    for side in (-1, 1):
        x = side * (width / 2 + .004)
        for z in np.linspace(-door_z + .38, door_z - .38, 6):
            v.add('window', block((x, top + .36, z), (.012, .17, .3), .005))
        for end in (-1, 1):
            v.add('coach_red', block((x, top + .3, end * door_z), (.012, .44, .22), .005))
            v.add('window', block((x + side * .003, top + .4, end * door_z), (.01, .12, .14),
                                  .004))
            v.add('metal', block((x + side * .008, top + .27, end * door_z + .07),
                                 (.01, .07, .015), .003))
            v.add('black', block((side * (width / 2 - .02), DECK_BOTTOM - .05, end * door_z),
                                 (.06, .1, .18), .006))
    # Toit gris en deux étages et soufflets d'intercirculation aux extrémités.
    roof_y = top + body_h
    v.add('coach_roof', block((0, roof_y + .025, 0), (width + .04, .05, body_len + .04), .012))
    v.add('coach_roof', block((0, roof_y + .07, 0), (width - .2, .05, body_len - .1), .012))
    for z in np.linspace(-1.1, 1.1, 4):
        v.add('black', cylinder((0, roof_y + .11, z), .035, .03, 'y', 12))
    for end in (-1, 1):
        v.add('black', block((0, top + .3, end * (body_len / 2 + .03)), (.36, .46, .06), .01))
        v.add('window', block((0, top + .4, end * (body_len / 2 + .065)), (.16, .14, .01), .004))
    return v


def export_wagons(output, manifest):
    """Exporte les trois nouveaux wagons (N3.2) et contrôle budgets, gabarit et bogies."""
    for vehicle in (tank_wagon(), coal_wagon(), passenger_coach()):
        # Le budget porte sur la caisse seule : bogies et essieux sont des modèles communs.
        count = sum(len(m.faces) for (node, _), ms in vehicle.parts.items() for m in ms
                    if not node.startswith(('bogie', 'wheels')))
        assert count <= WAGON_BUDGET, f'{vehicle.name}: {count} triangles > {WAGON_BUDGET}'
        complete = vehicle.scene()
        low, high = complete.bounds
        assert high[0] - low[0] < GAUGE + .3, f'{vehicle.name}: trop large'
        assert high[1] < WAGON_HEIGHT_LIMIT, f'{vehicle.name}: trop haut ({high[1]})'
        assert abs(high[2] - low[2] - vehicle.length) < .2, f'{vehicle.name}: longueur'
        assert abs(low[1] - (RAIL_TOP - FLANGE)) < 1e-6, f'{vehicle.name}: roues hors du rail'
        body = vehicle.scene(bogies=False)
        assert body.bounds[0][1] > RAIL_TOP + 2 * WHEEL_RADIUS - .1, \
            f'{vehicle.name}: caisse trop basse pour les bogies'
        body.export(output / f'{vehicle.name}.glb', include_normals=True)
        desc = vehicle.describe()
        desc['bounds'] = body.bounds.tolist()
        manifest.append(desc)
        print(vehicle.name, count, f'hauteur {high[1]:.3f}', flush=True)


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
    export_steam(args.output, manifest)
    export_wagons(args.output, manifest)
    (args.output / 'rolling_stock.json').write_text(json.dumps(manifest, indent=2) + '\n')


if __name__ == '__main__':
    main()
