#!/usr/bin/env python3
"""@file generate.py
@brief Produit trois références ferroviaires originales et leurs aperçus 3D.
"""
import argparse
import json
import math
from pathlib import Path

import numpy as np
import trimesh as tm
from shapely import Polygon, constrained_delaunay_triangles

GAUGE = .36
WIDTH = .76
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

    def tie(self,path,s,width=WIDTH,shift=0.,chairs=True):
        """Ajoute une traverse chanfreinée et ses attaches stylisées."""
        p,t=frame(path,s,shift); p[1]=.021
        self.add('tie',box(p,(width,.042,.105),t))
        if chairs:
            for offset in (-GAUGE/2, GAUGE/2):
                self.chair(path,s,offset)

    def chair(self,path,s,offset):
        """Ajoute un patin et deux attaches discrètes au pied du rail."""
        p,t=frame(path,s,offset); p[1]=.043
        self.add('chair',box(p,(.105,.018,.077),t,.004))

    def scene(self):
        """Construit une scène GLB avec les groupes de géométrie nommés."""
        scene=tm.Scene()
        for (role,node), meshes in self.parts.items():
            mesh=tm.util.concatenate(meshes)
            mesh.visual=tm.visual.TextureVisuals(material=material(role))
            scene.add_geometry(mesh,node_name=node,geom_name=node)
        return scene


def port(path,s,sign):
    """Décrit la position et la tangente sortante de l'axe de voie."""
    x,z,t=path(s)
    return {'position':[x,TOP,z], 'tangent':[sign*math.sin(t),0,-sign*math.cos(t)]}


def plain(name,path,length,radius=None,angle=None):
    """Crée un droit ou une courbe à double file de rails et traverses régulières."""
    m=Model()
    for s in np.linspace(.075,length-.075, max(2,round(length/.19))):
        m.tie(path,s)
    for o in (-GAUGE/2,GAUGE/2):
        m.rail(path,0,length,o)
    return m,{'id':name,'length':length,'radius':radius,'angle_deg':angle,
              'ports':[port(path,0,-1),port(path,length,1)]}


def turnout():
    """Crée un aiguillage progressif avec approche, lames séparées et lacune au cœur."""
    r=6.5; a=math.pi/8; lead=.45; tail=1.35
    end=lead+r*a+tail
    branch=lambda s:curve(s,r,a,lead)
    length=-branch(end)[1]
    g=GAUGE/2
    cross_angle=math.acos((r-g)/(r+g))
    crossing=lead+r*cross_angle
    frog_z=lead+(r+g)*math.sin(cross_angle)
    m=Model()
    # Traverses communes élargies jusqu'à séparation des deux voies.
    for s in np.linspace(.075,length-.075,round(length/.19)):
        q=float(np.interp(s,[-branch(u)[1] for u in np.linspace(0,end,300)],np.linspace(0,end,300)))
        x,_,t=branch(q)
        if x<WIDTH+.04:
            m.tie(straight,s,WIDTH+x,x/2,False)
            for o in (-g,g): m.chair(straight,s,o)
            for o in (-g,g):
                if abs(x+o*math.cos(t)-g)>.075 and abs(x+o*math.cos(t)+g)>.075: m.chair(branch,q,o)
        else:
            m.tie(straight,s)
            m.tie(branch,q)
    # Rails fixes, lames effilées et cœur à lacunes : état de référence, non animé.
    m.rail(straight,0,length,-g)
    m.rail(straight,0,frog_z-.035,g)
    m.rail(straight,frog_z+.035,length,g,'frog','frog_straight')
    for o,node in [(-g,'blade_inner'),(g,'blade_outer')]:
        blade_start=lead+.56; blade_end=lead+1.12
        m.rail(branch,blade_start,blade_end,o,'blade',node,True)
        if o<0:
            m.rail(branch,blade_end,crossing-.040,o)
            m.rail(branch,crossing+.040,end,o,'frog','frog_branch')
        else:
            m.rail(branch,blade_end,end,o)
    # Contre-rails en retrait des files de roulement.
    m.rail(straight,frog_z-.34,frog_z+.34,-g+.076,'chair','guard_straight')
    m.rail(branch,crossing-.30,crossing+.30,g-.076,'chair','guard_branch')
    # Traverse de commande, boîtier et levier contrasté, à côté de la voie.
    pos=lead+.65
    m.add('chair',box((-.02,.046,-pos),(.88,.022,.045),0,.005),'throwbar')
    m.add('chair',box((-.49,.035,-pos),(.23,.070,.22),0,.018),'switch_case')
    m.add('lever',box((-.52,.087,-pos),(.19,.035,.075),.28,.012),'lever')
    return m,{'id':'rail.turnout_r104_right','radius':r,'angle_deg':22.5,'lead':lead,
              'tail':tail,'length':length,'branch_length':end,'ports':[port(straight,0,-1),
              port(straight,length,1),port(branch,end,1)],'routes':[[0,1],[0,2]],
              'mobile_nodes':['blade_inner','blade_outer','throwbar','lever']}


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
    """Exporte les trois références, leurs paramètres et les captures de contrôle."""
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('output',type=Path);args=parser.parse_args()
    args.output.mkdir(parents=True,exist_ok=True)
    models=[plain('rail.straight_2',straight,2.),plain('rail.curve_r72_45',lambda s:curve(s,4.5,math.pi/4),4.5*math.pi/4,4.5,45),turnout()]
    manifest={'gauge':GAUGE,'width':WIDTH,'rail_top':TOP,'pieces':[]}
    for model,desc in models:
        scene=model.scene();name=desc['id'].removeprefix('rail.')
        assert all(m.is_watertight and m.is_winding_consistent for m in scene.geometry.values())
        desc['triangles']=sum(len(m.faces) for m in scene.geometry.values());desc['bounds']=scene.bounds.tolist()
        scene.export(args.output/f'{name}.glb',include_normals=True);render(scene,args.output/f'{name}.png');render(scene,args.output/f'{name}_top.png',True)
        manifest['pieces'].append(desc);print(name,desc['triangles'],flush=True)
    (args.output/'catalogue-prototype.json').write_text(json.dumps(manifest,indent=2)+'\n')


if __name__=='__main__': main()
