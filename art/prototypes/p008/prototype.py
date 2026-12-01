#!/usr/bin/env python3
"""@file prototype.py
@brief Génère deux dioramas ferroviaires originaux et leurs rendus de contrôle.
"""
import argparse
import math
from pathlib import Path

import numpy as np
import trimesh as tm


# Palette commune par rôle ; les variantes conservent la même géométrie.
PALETTES = {
    'pastel': ['#c5dba7','#e4caa2','#b49375','#858c95','#e66b58','#f4e1b5','#467e82','#546c82','#578e68','#73aa78','#eed6a3','#91b7c8','#f2ca63','#f8e9d2','#516472'],
    'twilight': ['#627e86','#35465b','#8b6573','#929eb8','#c84c50','#f4c778','#447d91','#22334e','#32645d','#4b8279','#c18e75','#91afbd','#ffca72','#fff3bf','#37435e'],
}


def rgb(code):
    """Convertit une couleur hexadécimale en triplet RGB.
    @param code Couleur hexadécimale.
    @return Triplet de canaux entre zéro et un.
    """
    return tuple(int(code[i:i+2],16)/255 for i in (1,3,5))


def generate():
    """Construit la géométrie commune aux deux variantes.
    @param none Aucun paramètre.
    @return Liste des maillages et de leurs propriétés.
    """
    parts = []
    def add(mesh, role, name, pos=(0,0,0), angle=0, light=False):
        """Ajoute un maillage orienté au catalogue de scène.
        @param mesh Maillage à transformer.
        @param role Indice de couleur.
        @param name Nom de l’objet.
        @param pos Position XYZ.
        @param angle Rotation en radians.
        @param light Indique un matériau émissif.
        @return Aucun (void).
        """
        mesh.apply_transform(tm.transformations.rotation_matrix(angle,[0,0,1]))
        mesh.apply_translation(pos)
        parts.append((mesh,role,name,light,tuple(pos)))
    def box(name, pos, size, role, angle=0, bevel=.05):
        """Crée un parallélépipède à coins chanfreinés.
        @param name Nom de l’objet.
        @param pos Centre XYZ.
        @param size Dimensions XYZ.
        @param role Indice de couleur.
        @param angle Rotation en radians.
        @param bevel Largeur du chanfrein.
        @return Aucun (void).
        """
        half=np.array(size)/2; b=min(bevel,min(half)*.49)
        points=[]
        for axis in range(3):
            for sx in (-1,1):
                for sy in (-1,1):
                    for sz in (-1,1):
                        p=np.array([sx,sy,sz])*half
                        for a in range(3):
                            if a!=axis: p[a]-=np.sign(p[a])*b
                        points.append(p)
        add(tm.convex.convex_hull(points),role,name,pos,angle)
    def cylinder(name,pos,radius,length,role,axis=(0,0,1),sections=16):
        """Ajoute un cylindre orienté selon son axe.
        @param name Nom de l’objet.
        @param pos Centre XYZ.
        @param radius Rayon.
        @param length Longueur.
        @param role Indice de couleur.
        @param axis Axe du cylindre.
        @param sections Nombre de segments.
        @return Aucun (void).
        """
        mesh=tm.creation.cylinder(radius=radius,height=length,sections=sections)
        mesh.apply_transform(tm.geometry.align_vectors([0,0,1],axis))
        add(mesh,role,name,pos)
    def ball(name,pos,radius,role,light=False):
        """Ajoute une sphère low poly, éventuellement lumineuse.
        @param name Nom de l’objet.
        @param pos Centre XYZ.
        @param radius Rayon.
        @param role Indice de couleur.
        @param light Indique un matériau émissif.
        @return Aucun (void).
        """
        add(tm.creation.icosphere(subdivisions=1,radius=radius),role,name,pos,light=light)
    def cone(name,pos,radius,height,role):
        """Ajoute un cône dont la base se situe à la position donnée.
        @param name Nom de l’objet.
        @param pos Centre de la base.
        @param radius Rayon de la base.
        @param height Hauteur.
        @param role Indice de couleur.
        @return Aucun (void).
        """
        mesh=tm.creation.cone(radius=radius,height=height,sections=12)
        mesh.apply_translation([0,0,-mesh.bounds[0,2]])
        add(mesh,role,name,pos)
    def track(radius):
        """Échantillonne une boucle ovale avec des segments droits.
        @param radius Rayon des virages.
        @return Tableau des positions XY.
        """
        right=[(2.4+radius*math.cos(t),radius*math.sin(t)) for t in np.linspace(-math.pi/2,math.pi/2,41)]
        left=[(-2.4+radius*math.cos(t),radius*math.sin(t)) for t in np.linspace(math.pi/2,3*math.pi/2,41)]
        return np.array(right+left+[right[0]])
    def rail(radius):
        """Extrude un rail fermé de section rectangulaire.
        @param radius Rayon des virages.
        @return Aucun (void).
        """
        p=track(radius)[:-1]; v=[]; f=[]
        for i,point in enumerate(p):
            t=p[(i+1)%len(p)]-p[(i-1)%len(p)]; n=np.array([-t[1],t[0]])/np.linalg.norm(t)
            for side,z in [(-1,.22),(1,.22),(1,.32),(-1,.32)]:
                v.append([*(point+n*side*.045),z])
        for i in range(len(p)):
            for j in range(4):
                a=4*i+j; b=4*i+(j+1)%4; c=4*((i+1)%len(p))+(j+1)%4; d=4*((i+1)%len(p))+j
                f.extend([(a,b,c),(a,c,d)])
        mesh=tm.Trimesh(vertices=v,faces=f); mesh.fix_normals(); add(mesh,3,'rail')
    box('socle',(0,0,-.35),(11.5,7.7,.65),1,bevel=.22)
    box('terrain',(0,0,-.015),(11.25,7.45,.16),0,bevel=.12)
    path=track(2.48); distances=np.r_[0,np.cumsum(np.linalg.norm(np.diff(path,axis=0),axis=1))]
    for distance in np.arange(0,distances[-1],.32):
        i=min(np.searchsorted(distances,distance,side='right')-1,len(path)-2)
        vec=path[i+1]-path[i]; p=path[i]+vec*(distance-distances[i])/(distances[i+1]-distances[i])
        box('traverse',(*p,.15),(.20,.93,.12),2,math.atan2(vec[1],vec[0]),.035)
    rail(2.48-.34); rail(2.48+.34)
    # Locomotive et wagon, posés sur la voie avant.
    y=-2.48
    box('chassis',(.65,y,.61),(1.85,.94,.25),7)
    cylinder('chaudiere',(.95,y,.99),.31,1.04,4,(1,0,0),20)
    cylinder('face',(1.48,y,.99),.28,.13,7,(1,0,0),20)
    cylinder('cheminee',(1.19,y,1.43),.12,.39,7)
    cylinder('chapeau',(1.19,y,1.64),.17,.085,7)
    box('cabine',(.0,y,1.09),(.65,.78,.85),4,bevel=.085)
    box('toit',(.0,y,1.56),(.83,.96,.18),7,bevel=.08)
    for side in (-1,1):
        box('vitre',(.01,y+side*.397,1.19),(.36,.035,.33),11,bevel=.05)
    ball('phare',(1.57,y,.99),.11,12,True)
    box('wagon',(-1.36,y,.88),(1.3,.83,.50),6,bevel=.07)
    box('couvercle',(-1.36,y,1.17),(1.4,.91,.12),5,bevel=.055)
    box('attelage',(-.57,y,.58),(.4,.13,.12),7)
    for x in (-1.77,-.98,.04,.68,1.27):
        for side in (-1,1):
            cylinder('roue',(x,y+side*.36,.49),.22,.14,7,(0,1,0),16)
            cylinder('moyeu',(x,y+side*.44,.49),.095,.035,12,(0,1,0),12)
    # Maison en jouet et toit prismatique.
    box('maison',(-2.1,.55,.61),(1.66,1.20,1.1),10,bevel=.055)
    verts=[(-.98,-.72,0),(.98,-.72,0),(.98,.72,0),(-.98,.72,0),(-.98,0,.62),(.98,0,.62)]
    faces=[(0,2,1),(0,3,2),(0,1,5),(0,5,4),(3,4,5),(3,5,2),(0,4,3),(1,2,5)]
    roof=tm.Trimesh(vertices=verts,faces=faces); roof.fix_normals(); add(roof,4,'toit maison',(-2.1,.55,1.18))
    box('porte',(-2.1,-.068,.43),(.36,.04,.64),7)
    for x in (-2.62,-1.58): box('fenetre',(x,-.068,.77),(.34,.04,.35),12)
    cylinder('cheminee maison',(-1.62,.76,1.79),.13,.53,2)
    for x in np.linspace(-2.94,-1.26,9): ball('guirlande maison',(x,-.19,1.17),.047,12,True)
    # Sapin de Noël et guirlande hélicoïdale.
    def tree(x,y,scale,decorated=False):
        """Construit un sapin à trois étages, avec ampoules en option.
        @param x Abscisse.
        @param y Ordonnée au sol.
        @param scale Facteur de taille.
        @param decorated Active les guirlandes.
        @return Aucun (void).
        """
        cylinder('tronc',(x,y,.30*scale),.14*scale,.45*scale,2)
        tiers=[(.36,.83,.98),(.82,.67,.91),(1.26,.48,.86)]
        for i,(base,r,h) in enumerate(tiers):
            cone('branche',(x,y,base*scale),r*scale,h*scale,8+i%2)
            if decorated:
                for j in range(13):
                    t=j*2*math.pi/13+i*.5; rr=r*.70*scale
                    ball('ampoule',(x+rr*math.cos(t),y+rr*math.sin(t),(base+h*.30)*scale),.054*scale,12 if j%3 else 13,True)
        if decorated: ball('sommet',(x,y,2.15*scale),.14*scale,12,True)
    tree(1.50,.65,1.18,True); tree(3.35,.9,.70); tree(-.65,1.35,.65)
    for i,(x,yy) in enumerate([(2.17,-.25),(1.55,-.33),(2.6,.1)]):
        box('cadeau',(x,yy,.22),(.36,.35,.30),4 if i%2 else 6)
        box('ruban',(x,yy,.38),(.10,.36,.025),12)
        box('ruban',(x,yy,.39),(.36,.10,.025),12)
    for x in (-4.65,4.65):
        for yy in (-3.15,3.15):
            cylinder('lampadaire',(x,yy,.54),.055,.95,14)
            ball('lanterne',(x,yy,1.02),.13,12,True)
    return parts



def export_glb(parts, variant, output):
    """Exporte un modèle GLB d'origine sans contexte graphique ni VTK.
    @param parts Géométrie et propriétés de la scène.
    @param variant Identifiant de palette à exporter.
    @param output Répertoire de destination.
    @return Chemin du modèle exporté.
    """
    palette = PALETTES[variant]
    night = variant == 'twilight'
    scene = tm.Scene()
    for index, (mesh, role, name, emissive, pos) in enumerate(parts):
        color = rgb(palette[role])
        material = tm.visual.material.PBRMaterial(
            name=f'{variant}_{role}_{int(emissive)}',
            baseColorFactor=[*color, 1.0],
            metallicFactor=.15 if role == 3 else 0,
            roughnessFactor=.32 if night else .73,
            emissiveFactor=list(color) if emissive else [0, 0, 0],
        )
        asset = mesh.copy()
        asset.visual = tm.visual.TextureVisuals(material=material)
        asset.apply_transform(tm.transformations.rotation_matrix(-math.pi / 2, [1, 0, 0]))
        scene.add_geometry(asset, node_name=f'{name}_{index}', geom_name=f'mesh_{index}')
    destination = output / f'{variant}.glb'
    scene.export(str(destination))
    return destination


def render(parts, variant, output):
    """Rend le contrôle photographique VTK de la scène exportée.
    @param parts Géométrie et propriétés de la scène.
    @param variant Nom de la palette.
    @param output Répertoire de destination.
    @return Aucun (void).
    """
    import vtk
    from PIL import Image, ImageFilter
    from vtk.util.numpy_support import numpy_to_vtk, numpy_to_vtkIdTypeArray

    palette=PALETTES[variant]; night=variant=='twilight'
    ren=vtk.vtkRenderer(); ren.SetBackground(*(rgb('#18253f') if night else rgb('#eee9dc')))
    window=vtk.vtkRenderWindow(); window.SetOffScreenRendering(1); window.SetSize(1400,1000); window.SetMultiSamples(8); window.AddRenderer(ren)
    ren.AutomaticLightCreationOff()
    for pos,color,intensity in [((2,-5,9),'#ffdfaf',.95 if night else 1.1),((-5,4,7),'#9dbdff',.52 if night else .65),((4,5,2),'#ffd9a1',.25 if night else .45)]:
        light=vtk.vtkLight(); light.SetLightTypeToSceneLight(); light.SetPosition(*pos);light.SetFocalPoint(0,0,0);light.SetColor(*rgb(color));light.SetIntensity(intensity);ren.AddLight(light)
    bulbs=[]
    for i,(mesh,role,name,emissive,pos) in enumerate(parts):
        color=rgb(palette[role])
        pts=vtk.vtkPoints();pts.SetData(numpy_to_vtk(np.asarray(mesh.vertices),deep=True)); cells=vtk.vtkCellArray(); faces=np.c_[np.full(len(mesh.faces),3),mesh.faces].astype(np.int64);cells.SetCells(len(faces),numpy_to_vtkIdTypeArray(faces.ravel(),deep=True))
        data=vtk.vtkPolyData();data.SetPoints(pts);data.SetPolys(cells); normals=vtk.vtkPolyDataNormals();normals.SetInputData(data);normals.ComputePointNormalsOff();normals.ComputeCellNormalsOn();normals.Update()
        mapper=vtk.vtkPolyDataMapper();mapper.SetInputConnection(normals.GetOutputPort());actor=vtk.vtkActor();actor.SetMapper(mapper); prop=actor.GetProperty();prop.SetColor(*color);prop.SetAmbient(.32 if night else .35);prop.SetDiffuse(.7);prop.SetSpecular(.38 if night else .10);prop.SetSpecularPower(34 if night else 12);prop.SetInterpolationToFlat()
        if emissive: prop.SetAmbient(1);prop.SetDiffuse(0);prop.SetSpecular(0);bulbs.append((pos,color))
        ren.AddActor(actor)
    camera=ren.GetActiveCamera();camera.SetPosition(8,-12,16);camera.SetFocalPoint(0,0,.15);camera.SetViewUp(0,0,1);camera.ParallelProjectionOn();camera.SetParallelScale(5.8);ren.ResetCameraClippingRange()
    window.Render(); capture=vtk.vtkWindowToImageFilter();capture.SetInput(window);capture.ReadFrontBufferOff();capture.Update();writer=vtk.vtkPNGWriter();writer.SetFileName(str(output/f'{variant}.png'));writer.SetInputConnection(capture.GetOutputPort());writer.Write()
    # Halo photographique de contrôle, pas un effet du moteur Raylib.
    if night:
        glow=Image.new('RGB',(1400,1000)); from PIL import ImageDraw
        draw=ImageDraw.Draw(glow)
        for pos,color in bulbs:
            ren.SetWorldPoint(*pos,1);ren.WorldToDisplay();x,y,_=ren.GetDisplayPoint(); y=1000-y
            draw.ellipse((x-8,y-8,x+8,y+8),fill=tuple(int(c*220) for c in color))
        base=np.asarray(Image.open(output/f'{variant}.png').convert('RGB')).astype(float); halo=np.asarray(glow.filter(ImageFilter.GaussianBlur(12))).astype(float)
        Image.fromarray(np.uint8(np.clip(base+halo*1.65,0,255))).save(output/f'{variant}.png')
    window.Finalize()
    print(variant,len(parts),'objets',sum(len(m.faces) for m,*_ in parts),'triangles')


def main():
    """Génère les deux variantes dans le répertoire choisi.
    @param none Aucun paramètre.
    @return Aucun (void).
    """
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output',type=Path)
    parser.add_argument('--glb-only',action='store_true',help='Exporter les modèles sans VTK ni écran')
    args=parser.parse_args()
    args.output.mkdir(parents=True,exist_ok=True)
    parts=generate()
    for variant in PALETTES:
        export_glb(parts,variant,args.output)
        if not args.glb_only:
            render(parts,variant,args.output)


if __name__=='__main__': main()
