#!/usr/bin/env python3
"""@file generate.py
@brief Produit les rails droits, courbes et croisements du kit et leurs aperçus 3D.
"""
import argparse
import json
import math
from pathlib import Path

from catalog_source import load_catalog, verify_export_ports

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
    """Extrude la section de rail ; le nombre de segments suit la longueur."""
    steps = max(1, math.ceil(abs(path(end)[2]-path(start)[2]) / math.radians(1.25)),
                math.ceil((end-start)/.07) if taper else 1)
    rings = []
    for i,s in enumerate(np.linspace(start,end,steps+1)):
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
        self.add('chair',box(p,(.105,.018,depth),t,.004))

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
        if family=='crossing':
            model,desc=crossing(piece['id'],geometry['length'])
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
        if family!='crossing':
            model,desc=plain(piece['id'],path,length,radius,angle)
        verify_export_ports(piece,desc['ports'])
        scene=model.scene()
        name=piece['id'].removeprefix('rail.')
        assert all(m.is_watertight and m.is_winding_consistent for m in scene.geometry.values())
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
