#!/usr/bin/env python3
"""@file generate.py
@brief Produit les rails droits, rampes, courbes et croisements du kit et leurs aperçus 3D.
"""
import argparse
import contextlib
import json
import math
import struct
from dataclasses import dataclass
from pathlib import Path

from catalog_source import load_catalog, validator, verify_export_ports

import numpy as np
import trimesh as tm
from shapely import Polygon, constrained_delaunay_triangles

GAUGE = .625
WIDTH = 1.0
TIE_THICKNESS = .25
TIE_SPACING = .5
TIE_MARGIN = .075
TOP = .10
PALETTE = {
    'rail': ('#737e88', .65, .34), 'tie': ('#80604b', .0, .66),
    'chair': ('#474c52', .18, .52), 'blade': ('#89949d', .55, .35),
    'frog': ('#737e88', .65, .34), 'lever': ('#db9d3e', .0, .45),
}
# Section de rail symétrique : patin, âme et champignon aux arêtes cassées.
PROFILE = np.array([[-.033,.040],[.033,.040],[.033,.048],[.013,.053],
    [.013,.074],[.024,.080],[.024,.094],[.018,TOP],[-.018,TOP],
    [-.024,.094],[-.024,.080],[-.013,.074],[-.013,.053],[-.033,.048]])


@dataclass(frozen=True)
class Detail:
    """Finesse des maillages produits par sweep, Model.chair et animate_turnout.extrude.

    Les valeurs par défaut sont celles des modèles d'origine (droits, courbes, aiguillages R40) :
    les changer modifierait ces GLB, qui doivent rester identiques octet pour octet.
    """
    arc_step: float = math.radians(1.25)
    """Virage maximal entre deux sections d'une file de rail, en radians."""
    taper_step: float = .07
    """Longueur maximale entre deux sections d'une lame effilée, en unités."""
    adaptive: bool = False
    """Sections d'un rail placées sur les seuls virages (vrai) ou régulières sur toute la file."""
    chair_bevel: float = .004
    """Chanfrein des patins en unités ; 0 donne un simple pavé à six faces."""
    outline: float = 0.
    """Tolérance de simplification des contours extrudés (cœurs, traverses découpées), en
    unités ; 0 garde tous les sommets."""


DETAIL = Detail()
"""Finesse courante ; modifiée uniquement le temps d'un export par le gestionnaire detail."""
LIGHT = Detail(arc_step=math.radians(2.5), taper_step=.1, adaptive=True, chair_bevel=0.,
               outline=.0005)
"""Finesse allégée des aiguillages N5 : une section tous les 2,5° de virage et aucune sur les
alignements (écart de corde de 0,004 unité au plus sur R120), lames à une section par 0,1 unité,
patins sans chanfrein, contours simplifiés à 0,0005 unité (0,03 mm)."""


@contextlib.contextmanager
def detail(settings):
    """Applique une finesse le temps d'un bloc with, puis rétablit la précédente."""
    global DETAIL
    previous = DETAIL
    DETAIL = settings
    try:
        yield settings
    finally:
        DETAIL = previous


def material(role):
    """Retourne un matériau PBR original pour le rôle indiqué."""
    color, metal, rough = PALETTE[role]
    return tm.visual.material.PBRMaterial(name=role, baseColorFactor=color_rgba(color),
        metallicFactor=metal, roughnessFactor=rough)


def color_rgba(color):
    """Convertit la palette hexadécimale en RGBA normalisé."""
    return [int(color[i:i+2],16)/255 for i in (1,3,5)]+[1.]


def straight(s):
    """Évalue la voie droite orientée vers le nord, position et angle."""
    return 0., -s, 0.


def curve(s, radius, angle, lead=0.):
    """Évalue une approche droite, un arc et son prolongement tangent."""
    if s <= lead:
        return straight(s)
    t = min((s-lead)/radius, angle)
    extra = max(0., s-lead-radius*angle)
    return radius*(1-math.cos(t))+extra*math.sin(t), -lead-radius*math.sin(t)-extra*math.cos(t), t


def frame(path, s, offset=0.):
    """Transforme un décalage transversal en coordonnées X/Z."""
    x,z,t = path(s)
    return np.array([x+offset*math.cos(t),0.,z+offset*math.sin(t)]), t


def sweep(path, start, end, offset=0., taper=False):
    """Extrude la section de rail ; le nombre de segments suit la longueur.

    Les sections sont régulières (lames, ou finesse non adaptative), sinon placées par
    turn_stations sur les seuls virages : les deux sections extrêmes restent exactement aux
    stations start et end.
    """
    if DETAIL.adaptive and not taper:
        stations = turn_stations(path, start, end, DETAIL.arc_step)
    else:
        steps = max(1, math.ceil(abs(path(end)[2]-path(start)[2]) / DETAIL.arc_step),
                    math.ceil((end-start)/DETAIL.taper_step) if taper else 1)
        stations = np.linspace(start,end,steps+1)
    steps = len(stations)-1
    rings = []
    for i,s in enumerate(stations):
        p,t = frame(path,s,offset)
        n = np.array([math.cos(t),0.,math.sin(t)])
        factor = min(1., .12+5*i/steps) if taper else 1.
        rings.append([p+n*u*factor+[0,y,0] for u,y in PROFILE])
    count=len(PROFILE); faces=[]
    for i in range(steps):
        for j in range(count):
            a=i*count+j; b=i*count+(j+1)%count
            faces.extend([[a,b,b+count],[a,b+count,a+count]])
    # Bouchons triangulés sans remplir les concavités de la section en I.
    indices={tuple(p):i for i,p in enumerate(PROFILE)}
    for tri in constrained_delaunay_triangles(Polygon(PROFILE)).geoms:
        a,b,c=[indices[tuple(p)] for p in list(tri.exterior.coords)[:3]]
        faces.extend([[a,b,c],[steps*count+c,steps*count+b,steps*count+a]])
    mesh=tm.Trimesh(vertices=np.array(rings).reshape(-1,3),faces=faces,process=False)
    mesh.fix_normals()
    assert mesh.is_watertight and mesh.is_winding_consistent
    return mesh


def turn_stations(path, start, end, step):
    """Stations des sections d'une file : extrémités, débuts et fins de virage, et partage de
    chaque virage en parts égales d'au plus step radians.

    La trajectoire est sondée tous les 0,005 unité au plus ; un alignement ne reçoit aucune
    section intermédiaire. Le virage cumulé est la somme des variations absolues du cap, ce qui
    couvre les contre-courbes. Retourne un tableau croissant de stations.
    """
    count = max(64, math.ceil((end-start)/.005))
    probe = np.linspace(start, end, count+1)
    heading = np.array([path(s)[2] for s in probe])
    change = np.abs(np.diff(heading))
    turning = change > 1e-12
    stations = {float(start), float(end)}
    # Bords des virages : passage d'un intervalle droit à un intervalle courbe ou l'inverse.
    for i in np.nonzero(turning[1:] != turning[:-1])[0]:
        stations.add(float(probe[i+1]))
    cumulative = np.concatenate([[0.], np.cumsum(change)])
    total = cumulative[-1]
    parts = math.ceil(total/step - 1e-9) if total > 1e-12 else 0
    for k in range(1, parts):
        target = total*k/parts
        i = int(np.searchsorted(cumulative, target))
        ratio = (target-cumulative[i-1])/(cumulative[i]-cumulative[i-1])
        stations.add(float(probe[i-1]+ratio*(probe[i]-probe[i-1])))
    ordered = sorted(stations)
    kept = [ordered[0]]
    for s in ordered[1:]:
        if s-kept[-1] > 1e-6:
            kept.append(s)
    kept[-1] = float(end)
    return np.array(kept)


def box(center, size, angle=0., bevel=.008):
    """Construit un parallélépipède chanfreiné, tourné dans le repère du rail."""
    a,b,c=np.array(size)/2; v=min(bevel,a*.45,b*.45,c*.45)
    points=[]
    for y, inset in [(-b,v),(-b+v,0),(b-v,0),(b,v)]:
        x=a-inset; z=c-inset; d=min(v,x*.4,z*.4)
        points.extend([(px,y,pz) for px,pz in [(-x+d,-z),(x-d,-z),(x,-z+d),(x,z-d),
            (x-d,z),(-x+d,z),(-x,z-d),(-x,-z+d)]])
    mesh=tm.convex.convex_hull(points)
    mesh.apply_transform(tm.transformations.rotation_matrix(-angle,[0,1,0]))
    mesh.apply_translation(center)
    return mesh


def plain_box(center, size, angle=0.):
    """Pavé sans chanfrein (8 sommets, 12 triangles), tourné du cap angle autour de Y."""
    mesh=tm.creation.box(extents=size)
    mesh.apply_transform(tm.transformations.rotation_matrix(-angle,[0,1,0]))
    mesh.apply_translation(center)
    return mesh


class Model:
    """Regroupe les géométries fixes par matériau et isole les pièces mobiles."""
    def __init__(self):
        self.parts={}

    def add(self, role, mesh, node=None):
        """Ajoute un maillage à son groupe de matériau ou nœud indépendant."""
        self.parts.setdefault((role,node or role),[]).append(mesh)

    def rail(self,path,start,end,offset,role='rail',node=None,taper=False):
        """Ajoute une file de rail sur un intervalle de trajectoire."""
        if end>start:
            self.add(role,sweep(path,start,end,offset,taper),node)

    def tie(self,path,s,width=None,shift=0.,chairs=True,part='full'):
        """Ajoute une traverse chanfreinée et ses attaches stylisées.

        Une traverse d'extrémité (part='start' ou 'end') n'est qu'une demi-traverse
        coupée au raccord : deux pièces raccordées forment ainsi une seule traverse.
        """
        center,depth=half_station(s,TIE_THICKNESS,part)
        p,t=frame(path,center,shift); p[1]=.021
        self.add('tie',box(p,(WIDTH if width is None else width,.042,depth),t))
        if chairs:
            for offset in (-GAUGE/2, GAUGE/2):
                self.chair(path,s,offset,part)

    def chair(self,path,s,offset,part='full'):
        """Ajoute un patin au pied du rail, coupé de moitié au raccord si nécessaire."""
        center,depth=half_station(s,.077,part)
        p,t=frame(path,center,offset); p[1]=.043
        if DETAIL.chair_bevel>0:
            self.add('chair',box(p,(.105,.018,depth),t,DETAIL.chair_bevel))
        else:
            self.add('chair',plain_box(p,(.105,.018,depth),t))

    def scene(self):
        """Construit une scène GLB avec les groupes de géométrie nommés."""
        scene=tm.Scene()
        for (role,node), meshes in self.parts.items():
            mesh=tm.util.concatenate(meshes)
            mesh.visual=tm.visual.TextureVisuals(material=material(role))
            scene.add_geometry(mesh,node_name=node,geom_name=node)
        return scene


# Matières à arêtes vives : traverses et patins sont ombrés à plat, une normale par face.
FACETED_ROLES = ('tie', 'chair')


def facet(scene, roles=FACETED_ROLES):
    """Duplique les sommets des matières à arêtes vives pour exporter une normale par face.

    Les autres matières (rails, lames) gardent des normales lissées le long des courbes.
    À appeler juste avant l'export : les maillages ne sont plus étanches ensuite.
    """
    for mesh in scene.geometry.values():
        if mesh.visual.material.name in roles:
            mesh.unmerge_vertices()
    return scene


def share_facets(scenes, roles=FACETED_ROLES):
    """Ombre à plat les matières à arêtes vives de plusieurs poses en partageant les sommets
    d'une même face plane : même rendu que facet, avec environ deux fois moins de sommets.

    Un sommet n'est fusionné que si position et normale coïncident dans toutes les poses : les
    poses gardent les mêmes faces et des sommets en correspondance un à un, ce qu'exige
    l'interpolation du jeu (TurnoutAnimator). À appeler juste avant l'export.
    """
    for name in scenes[0].geometry:
        meshes = [scene.geometry[name] for scene in scenes]
        if meshes[0].visual.material.name not in roles:
            continue
        keys = []
        for mesh in meshes:
            mesh.unmerge_vertices()
            normals = np.repeat(mesh.face_normals, 3, axis=0)
            keys.append(np.round(np.hstack([mesh.vertices, normals]), 7))
        _, first, inverse = np.unique(np.hstack(keys), axis=0, return_index=True,
                                      return_inverse=True)
        # Ordre stable : celui de la première apparition de chaque sommet dans les faces.
        order = np.argsort(first, kind='stable')
        rank = np.empty_like(order)
        rank[order] = np.arange(len(order))
        remap = rank[inverse.ravel()]
        for mesh in meshes:
            faces = remap[mesh.faces]
            vertices = mesh.vertices[first[order]]
            mesh.vertices = vertices
            mesh.faces = faces
    return scenes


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


def report(path):
    """Affiche les triangles et le poids d'un GLB écrit, lus dans le fichier lui-même."""
    raw = path.read_bytes()
    size = struct.unpack_from("<I", raw, 12)[0]
    data = json.loads(raw[20:20 + size])
    triangles = sum(data["accessors"][primitive["indices"]]["count"] // 3
                    for mesh in data["meshes"] for primitive in mesh["primitives"])
    print(f"  {path.name} : {triangles} triangles, {len(raw) / 1024:.1f} Ko", flush=True)


def write_light(scene, path):
    """Exporte une pose déjà passée par share_facets en GLB à indices 16 bits, puis l'affiche."""
    path.write_bytes(compact(scene.export(file_type="glb", include_normals=True)))
    report(path)


def half_station(s, depth, part):
    """Retourne le centre et la profondeur d'un élément entier ou coupé au raccord."""
    if part=='start':
        return s+depth/4, depth/2
    if part=='end':
        return s-depth/4, depth/2
    assert part=='full'
    return s, depth


def tie_stations(length):
    """Répartit les traverses régulièrement, les deux extrêmes étant des demi-traverses."""
    count=max(1,round(length/TIE_SPACING))
    return [(length*k/count, 'start' if k==0 else 'end' if k==count else 'full')
            for k in range(count+1)]


def port(path,s,sign):
    """Décrit la position et la tangente sortante de l'axe de voie."""
    x,z,t=path(s)
    return {'position':[x,TOP,z], 'tangent':[sign*math.sin(t),0,-sign*math.cos(t)]}


def plain(name,path,length,radius=None,angle=None):
    """Crée un droit ou une courbe à double file de rails et traverses régulières."""
    m=Model()
    for s,part in tie_stations(length):
        m.tie(path,s,part=part)
    for o in (-GAUGE/2,GAUGE/2):
        m.rail(path,0,length,o)
    return m,{'id':name,'length':length,'radius':radius,'angle_deg':angle,
              'ports':[port(path,0,-1),port(path,length,1)]}


def crossing(name,length):
    """Crée un croisement à 90° : voie principale continue, voie croisée interrompue.

    Les rails de la voie croisée s'arrêtent de part et d'autre des rails principaux
    (ornières de 3 mm, soit 0,047 unité). Comme sur les croisements TrixBrix, le centre
    reste vide : les traverses voisines du centre forment un cadre en « # », celles de la
    voie croisée étant raccourcies pour s'arrêter contre celles de la voie principale.
    """
    half=length/2
    g=GAUGE/2
    across=lambda s: (-half+s, -half, math.pi/2)
    m=Model()
    stations=tie_stations(length)
    pitch=length/(len(stations)-1)
    # Demi-longueur maximale d'une traverse croisée logée entre deux traverses principales.
    inner_half=pitch-TIE_THICKNESS/2
    assert g+.0525 < inner_half < WIDTH/2, 'Cadre central impossible avec ce pas'
    for s,part in stations:
        if abs(s-half)<1e-9:
            continue
        m.tie(straight,s,part=part)
        inside=abs(s-half)<WIDTH/2+TIE_THICKNESS/2
        m.tie(across,s,width=2*inner_half if inside else None,part=part)
    for o in (-g,g):
        m.rail(straight,0,length,o)
    gap=.14  # tête du rail principal (0,048) et deux ornières LEGO de 3 mm (0,047)
    cuts=[0.,half-g-gap/2,half-g+gap/2,half+g-gap/2,half+g+gap/2,length]
    for o in (-g,g):
        for start,end in zip(cuts[0::2],cuts[1::2]):
            m.rail(across,start,end,o)
    return m,{'id':name,'length':length,'radius':None,'angle_deg':90,
              'ports':[port(straight,0,-1),port(straight,length,1),
                       port(across,0,-1),port(across,length,1)]}


# Hauteur d'une plaque (0,05 unité, 3,2 mm), lue dans le validateur partagé avec le build ;
# longueur et montée des rampes viennent du catalogue (geometry.length, routes[].rise_plates).
PLATE_HEIGHT = validator().PLATE_HEIGHT


def inclination(rise, length):
    """Retourne la rotation qui incline la voie nord autour de l'axe X.

    Le pivot est le haut des rails au port de départ (0, TOP, 0) : la direction -Z
    devient (0, sin θ, -cos θ) et le haut des rails passe exactement par les deux ports.
    """
    return tm.transformations.rotation_matrix(math.atan2(rise,length),[1,0,0],[0,TOP,0])


def cut_convex(mesh, length):
    """Coupe un maillage convexe par les plans verticaux des ports z = 0 et z = -length.

    Le résultat reste convexe et étanche : enveloppe des sommets conservés et des
    intersections des arêtes avec les plans. La face de coupe est plane et verticale.
    """
    points=mesh.vertices
    if points[:,2].max()<=1e-12 and points[:,2].min()>=-length-1e-12:
        return mesh
    for origin,normal in ((0.,-1.),(-length,1.)):
        signed=(points[:,2]-origin)*normal
        kept=[points[signed>=0]]
        edges=tm.convex.convex_hull(points).edges_unique
        a,b=signed[edges[:,0]],signed[edges[:,1]]
        crossing=edges[(a*b)<0]
        if len(crossing):
            pa,pb=points[crossing[:,0]],points[crossing[:,1]]
            ta=signed[crossing[:,0]]/(signed[crossing[:,0]]-signed[crossing[:,1]])
            hit=pa+(pb-pa)*ta[:,None]
            hit[:,2]=origin
            kept.append(hit)
        points=np.concatenate(kept)
    return tm.convex.convex_hull(points)


def cut_rail(mesh, rise, length):
    """Ramène les sections extrêmes d'une file de rail inclinée sur les plans des ports.

    Chaque sommet des deux anneaux extrêmes glisse le long de la pente jusqu'au plan
    vertical du port : le rail reste une extrusion exacte, coupée verticalement.
    """
    count=len(PROFILE)
    assert len(mesh.vertices)==2*count, 'Rail droit attendu : deux anneaux de section'
    slope=np.array([0.,rise,-length])/math.hypot(rise,length)
    vertices=mesh.vertices.copy()
    for ring,plane in ((slice(0,count),0.),(slice(count,2*count),-length)):
        vertices[ring]+=slope*((plane-vertices[ring,2])/slope[2])[:,None]
        vertices[ring,2]=plane
    mesh=tm.Trimesh(vertices=vertices,faces=mesh.faces,process=False)
    mesh.fix_normals()
    return mesh


def ramp(name, length, rise):
    """Crée un droit incliné, port de départ en bas, montant de rise vers -Z.

    La voie d'un droit de longueur développée √(length² + rise²) est tournée autour du
    haut des rails au départ : traverses perpendiculaires à la pente, rails suivant la
    pente. Les traverses sont avancées le long de la pente pour que le milieu de leur
    épaisseur tombe à l'aplomb des mêmes abscisses que celles du droit (pas de 0,5 en
    plan). Les éléments d'extrémité (traverses, patins, rails) sont coupés par les plans
    verticaux des ports : deux rampes successives reforment exactement une traverse.
    """
    developed=math.hypot(length,rise)
    grade=rise/length
    turn=inclination(rise,length)
    # Hauteur, sous le haut des rails, du milieu des traverses (centre de box à y = 0,021).
    shift=(.021-TOP)*grade
    m=Model()
    for s,_ in tie_stations(developed):
        m.tie(straight,s+shift)
    for o in (-GAUGE/2,GAUGE/2):
        m.rail(straight,0,developed,o)
    for (role,_),meshes in m.parts.items():
        for i,mesh in enumerate(meshes):
            mesh=mesh.copy(); mesh.apply_transform(turn)
            meshes[i]=cut_rail(mesh,rise,length) if role=='rail' else cut_convex(mesh,length)
    ports=[port(straight,0,-1),port(straight,length,1)]
    ports[1]['position'][1]+=rise
    return m,{'id':name,'length':length,'rise':rise,'grade':grade,'radius':None,'angle_deg':None,
              'ports':ports}


def verify_ramp(scene, rise, length):
    """Contrôle pente, hauteur des rails aux ports et coupe verticale des extrémités."""
    rails=[g for g in scene.geometry.values() if g.visual.material.name=='rail']
    vertices=np.concatenate([g.vertices for g in rails])
    for plane,top in ((0.,TOP),(-length,TOP+rise)):
        face=vertices[np.abs(vertices[:,2]-plane)<1e-12]
        assert len(face)==2*len(PROFILE), 'Section de rail absente du plan du port'
        assert abs(face[:,1].max()-top)<1e-12, f'Haut des rails au port z={plane}'
    assert np.all(vertices[:,2]<=1e-12) and np.all(vertices[:,2]>=-length-1e-12)
    for g in scene.geometry.values():
        assert g.bounds[1][2]<=1e-12 and g.bounds[0][2]>=-length-1e-12, 'Débord au-delà des ports'
    # Pente mesurée sur le dessus des champignons (sommets du profil à y = TOP).
    heads=vertices[np.abs(vertices[:,1]-(TOP-vertices[:,2]*rise/length))<1e-9]
    assert len(heads)>=8
    slope=np.polyfit(-heads[:,2],heads[:,1],1)[0]
    assert abs(slope-rise/length)<1e-12, f'Pente {slope}'
    return slope


def render(scene,path,top=False):
    """Rend le véritable maillage à haute résolution avec VTK et suréchantillonnage."""
    import vtk
    from vtk.util.numpy_support import numpy_to_vtk,numpy_to_vtkIdTypeArray
    from PIL import Image
    ren=vtk.vtkRenderer(); ren.SetBackground(.92,.925,.90)
    win=vtk.vtkRenderWindow();win.SetOffScreenRendering(1);win.AddRenderer(ren)
    win.SetSize(3200,2200);win.SetMultiSamples(4)
    ren.AutomaticLightCreationOff()
    bounds=scene.bounds; center=bounds.mean(axis=0); span=bounds[1]-bounds[0]
    for pos,intensity in [((center[0]-3,5,center[2]+3),.95),((center[0]+4,4,center[2]-3),.50),((center[0],5,center[2]-6),.33)]:
        light=vtk.vtkLight();light.SetLightTypeToSceneLight();light.SetPosition(*pos);light.SetFocalPoint(*center);light.SetIntensity(intensity);ren.AddLight(light)
    for mesh in scene.geometry.values():
        pts=vtk.vtkPoints();pts.SetData(numpy_to_vtk(np.asarray(mesh.vertices),deep=True))
        faces=np.c_[np.full(len(mesh.faces),3),mesh.faces].astype(np.int64)
        cells=vtk.vtkCellArray();cells.SetCells(len(faces),numpy_to_vtkIdTypeArray(faces.ravel(),deep=True))
        data=vtk.vtkPolyData();data.SetPoints(pts);data.SetPolys(cells)
        norm=vtk.vtkPolyDataNormals();norm.SetInputData(data);norm.SetFeatureAngle(35);norm.SplittingOn();norm.Update()
        mapper=vtk.vtkPolyDataMapper();mapper.SetInputConnection(norm.GetOutputPort())
        actor=vtk.vtkActor();actor.SetMapper(mapper);prop=actor.GetProperty()
        rgba=mesh.visual.material.baseColorFactor/255.;prop.SetColor(*rgba[:3]);prop.SetAmbient(.32);prop.SetDiffuse(.75)
        prop.SetSpecular(.42 if mesh.visual.material.metallicFactor else .10);prop.SetSpecularPower(34);prop.SetInterpolationToPhong();ren.AddActor(actor)
    camera=ren.GetActiveCamera();camera.SetFocalPoint(*center)
    if top:
        camera.SetPosition(center[0],center[1]+10,center[2]);camera.SetViewUp(0,0,-1)
    else:
        camera.SetPosition(*(center+np.array([5,6.8,4.2])));camera.SetViewUp(0,1,0)
    camera.ParallelProjectionOn()
    # Cadre ajusté aux sommets réels dans le repère de la caméra.
    camera.OrthogonalizeViewUp()
    up=np.asarray(camera.GetViewUp()); forward=np.asarray(camera.GetDirectionOfProjection())
    right=np.cross(forward,up); vertices=np.concatenate([m.vertices for m in scene.geometry.values()])-center
    camera.SetParallelScale(max(np.max(np.abs(vertices@up)),np.max(np.abs(vertices@right))/(3200/2200)) * 1.13)
    ren.ResetCameraClippingRange();win.Render()
    capture=vtk.vtkWindowToImageFilter();capture.SetInput(win);capture.ReadFrontBufferOff();capture.Update()
    writer=vtk.vtkPNGWriter();writer.SetFileName(str(path));writer.SetInputConnection(capture.GetOutputPort());writer.Write();win.Finalize()
    image=Image.open(path).convert('RGB');image.resize((1600,1100),Image.Resampling.LANCZOS).save(path)


def ramp_rise(piece):
    """Retourne la montée de la route d'un droit, en unités du monde (0 pour un droit à plat).

    Une rampe est un droit du catalogue dont la route monte de rise_plates plaques de l'entrée
    (port bas) vers la sortie (port haut) ; la descente est la même pièce retournée.
    """
    plates=[route.get('rise_plates',0) for route in piece['routes']]
    assert len(set(plates))==1, f"{piece['id']}: routes de dénivelés différents"
    assert plates[0]>=0, f"{piece['id']}: une rampe monte de l'entrée vers la sortie"
    return plates[0]*PLATE_HEIGHT


def main():
    """Exporte les références fixes à partir du catalogue partagé."""
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output',type=Path)
    parser.add_argument('--catalog',type=Path,default=Path(__file__).resolve().parents[3]/'assets/rail_catalog.json')
    parser.add_argument('--no-render',action='store_true',help='Ne pas générer les PNG VTK')
    args=parser.parse_args()
    args.output.mkdir(parents=True,exist_ok=True)
    catalogue=load_catalog(args.catalog)
    global GAUGE, WIDTH, TIE_SPACING, TIE_THICKNESS, TOP
    defaults=catalogue['defaults']
    GAUGE=defaults['gauge']/1000
    WIDTH=defaults['sleeper_width']
    TIE_SPACING=defaults['sleeper_spacing']
    TIE_THICKNESS=defaults['sleeper_thickness']
    TOP=defaults['rail_top']
    # Le profil utilise les cotes de référence du rail et reste fixe pour la V4.
    assert abs(TOP-.1)<1e-10
    manifest={'gauge':GAUGE,'width':WIDTH,'rail_top':TOP,'pieces':[]}
    for piece in catalogue['pieces']:
        family=piece['family']
        if family not in ('straight','curve','crossing'):
            continue
        geometry=piece['geometry']
        # Pièces en réseau (croisements N6) et section de dételage : produites par network_kit.py.
        if geometry.get('kind')=='network' or geometry.get('uncoupler'):
            continue
        rise=ramp_rise(piece) if family=='straight' else 0.
        if family=='crossing':
            model,desc=crossing(piece['id'],geometry['length'])
        elif rise:
            model,desc=ramp(piece['id'],geometry['length'],rise)
        elif family=='straight':
            length=geometry['length']
            path=straight
            radius=angle=None
        else:
            radius=geometry['radius']
            angle=geometry['angle_steps']*11.25
            radians=math.radians(angle)
            length=radius*radians
            path=lambda station, r=radius, a=radians: curve(station,r,a)
        if family!='crossing' and not rise:
            model,desc=plain(piece['id'],path,length,radius,angle)
        verify_export_ports(piece,desc['ports'])
        scene=model.scene()
        name=piece['id'].removeprefix('rail.')
        assert all(m.is_watertight and m.is_winding_consistent for m in scene.geometry.values())
        if rise:
            desc['grade']=verify_ramp(scene,rise,geometry['length'])
        desc['triangles']=sum(len(m.faces) for m in scene.geometry.values())
        desc['bounds']=scene.bounds.tolist()
        facet(scene).export(args.output/Path(piece['model']).name,include_normals=True)
        if not args.no_render:
            render(scene,args.output/f'{name}.png')
            render(scene,args.output/f'{name}_top.png',True)
        manifest['pieces'].append(desc)
        print(name,desc['triangles'],flush=True)
    (args.output/'catalogue-prototype.json').write_text(json.dumps(manifest,indent=2)+'\n')



if __name__=='__main__': main()
