#!/usr/bin/env python3
"""@file animate_turnout.py
@brief Produit un aiguillage R104 révisé avec cœur à ornières et mécanisme animé.
"""
import argparse
import json
import math
import struct
from pathlib import Path

import numpy as np
import trimesh as tm
from shapely import LineString, constrained_delaunay_triangles

from generate import Model, GAUGE, WIDTH, TOP, box, curve, frame, port, straight, sweep

RADIUS = 6.5
ANGLE = math.pi / 8
LEAD = .45
TAIL = 1.35
END = LEAD + RADIUS * ANGLE + TAIL
BRANCH = lambda s: curve(s, RADIUS, ANGLE, LEAD)
LENGTH = -BRANCH(END)[1]
G = GAUGE / 2
CROSS_ANGLE = math.acos((RADIUS-G)/(RADIUS+G))
CROSS = LEAD + RADIUS*CROSS_ANGLE
FROG_Z = LEAD + (RADIUS+G)*math.sin(CROSS_ANGLE)
TOE, HEEL = .48, 1.98
FROG_HALF = .32
MOBILE = ('blade_direct', 'blade_diverging', 'throwbar', 'lever')


def strip(path, start, end, offset, width):
    """Construit l'enveloppe plane d'une file de roulement échantillonnée."""
    points = [frame(path, s, offset)[0][[0,2]] for s in np.linspace(start,end,121)]
    return LineString(points).buffer(width/2, cap_style=2, join_style=1)


def extrude(poly, bottom, top):
    """Extrude des contours polygonaux avec ornières, sans boucher leurs ouvertures."""
    meshes=[]
    for item in (list(poly.geoms) if poly.geom_type == 'MultiPolygon' else [poly]):
        if item.area < 1e-8:
            continue
        vertices=[]; index={}; faces=[]
        for tri in constrained_delaunay_triangles(item).geoms:
            face=[]
            for p in list(tri.exterior.coords)[:3]:
                if p not in index:
                    index[p]=len(vertices); vertices.append(p)
                face.append(index[p])
            faces.append(face)
        mesh=tm.creation.extrude_triangulation(np.array(vertices),np.array(faces),top-bottom)
        mesh.apply_transform(tm.transformations.rotation_matrix(math.pi/2,[1,0,0]))
        mesh.vertices[:,1] += top
        mesh.fix_normals()
        assert mesh.is_watertight and mesh.is_winding_consistent
        meshes.append(mesh)
    return tm.util.concatenate(meshes)


def frog(model):
    """Assemble un cœur moulé avec deux ornières de 0,018 unité et support continu."""
    direct=(straight,FROG_Z-FROG_HALF,FROG_Z+FROG_HALF,G)
    branch=(BRANCH,CROSS-FROG_HALF,CROSS+FROG_HALF,-G)
    # Le champignon commun est taillé par les deux passages des boudins de roues.
    head=strip(*direct,.040).union(strip(*branch,.040))
    flanges=strip(straight,FROG_Z-.60,FROG_Z+.60,G-.034,.018).union(
        strip(BRANCH,CROSS-.60,CROSS+.60,-G+.034,.018))
    head=head.difference(flanges)
    model.add('frog',extrude(head,.078,TOP),'frog_head')
    base=strip(*direct,.066).union(strip(*branch,.066))
    model.add('chair',extrude(base,.040,.073),'frog_base')
    # Les rails rejoignent exactement les limites longitudinales de l'insert.
    model.rail(straight,HEEL,direct[1],G)
    model.rail(straight,direct[2],LENGTH,G)
    model.rail(BRANCH,HEEL,branch[1],-G)
    model.rail(BRANCH,branch[2],END,-G)
    model.rail(straight,FROG_Z-.34,FROG_Z+.34,-G+.076,'chair','guard_straight')
    model.rail(BRANCH,CROSS-.30,CROSS+.30,G-.076,'chair','guard_branch')


def blade(path, offset, opened):
    """Déforme une lame effilée autour de son talon immobile, par déplacement latéral."""
    mesh=sweep(path,TOE,HEEL,offset,True)
    # Le balayage crée les anneaux dans l'ordre de la longueur ; la pointe est fine.
    from generate import PROFILE
    rings=mesh.vertices.reshape(-1,len(PROFILE),3)
    for i, s in enumerate(np.linspace(TOE,HEEL,len(rings))):
        _,_,t=path(s)
        u=(s-TOE)/(HEEL-TOE)
        # Fermer contre le rail extérieur, ouvrir vers l'intérieur de la voie.
        travel=(.025 + (.052 if opened else 0.))*(1-u)**2
        rings[i] += np.array([math.cos(t),0,math.sin(t)]) * (-math.copysign(travel,offset))
    mesh.fix_normals()
    return mesh


def build(progress):
    """Construit les maillages fixes et une pose interpolée du mécanisme."""
    m=Model()
    ss=np.linspace(0,END,500); zs=[-BRANCH(s)[1] for s in ss]
    for s in np.linspace(.075,LENGTH-.075,round(LENGTH/.19)):
        q=float(np.interp(s,zs,ss)); x,_,t=BRANCH(q)
        if x < WIDTH+.04:
            m.tie(straight,s,WIDTH+x,x/2,False)
            for o in (-G,G): m.chair(straight,s,o)
            for o in (-G,G):
                if abs(x+o*math.cos(t)-G)>.075 and abs(x+o*math.cos(t)+G)>.075:
                    m.chair(BRANCH,q,o)
        else:
            m.tie(straight,s); m.tie(BRANCH,q)
    # Les deux files extérieures et le cœur sont fixes, les lames intérieures bougent.
    m.rail(straight,0,LENGTH,-G)
    m.rail(BRANCH,0,END,G)
    frog(m)
    for path,offset,node,amount in [(straight,G,MOBILE[0],progress),(BRANCH,-G,MOBILE[1],1-progress)]:
        closed=blade(path,offset,False); opened=blade(path,offset,True)
        closed.vertices=(1-amount)*closed.vertices+amount*opened.vertices
        m.add('blade',closed,node)
    pos=TOE+.06
    m.add('chair',box((-.02-.052*progress,.046,-pos),(.88,.022,.045),0,.005),'throwbar')
    m.add('chair',box((-.49,.035,-pos),(.23,.070,.22),0,.018),'switch_case')
    lever=box((-.52,.087,-pos),(.19,.035,.075),.28,.012)
    lever.apply_transform(tm.transformations.rotation_matrix(-.56*progress,[0,1,0],point=[-.52,.087,-pos]))
    m.add('lever',lever,'lever')
    return m.scene()


def animate(base, target, path):
    """Ajoute des cibles de morphing GLTF et deux clips de 250 ms au GLB statique."""
    raw=base.export(file_type='glb',include_normals=True)
    n=struct.unpack_from('<I',raw,12)[0]; data=json.loads(raw[20:20+n]); binary=bytearray(raw[28+n:])
    def accessor(values, kind):
        values=np.asarray(values,dtype='<f4'); offset=len(binary); payload=values.tobytes(); binary.extend(payload)
        data['bufferViews'].append({'buffer':0,'byteOffset':offset,'byteLength':len(payload)})
        item={'bufferView':len(data['bufferViews'])-1,'componentType':5126,'count':len(values),'type':kind}
        if kind=='SCALAR': item.update(min=[float(values.min())],max=[float(values.max())])
        else: item.update(min=values.min(axis=0).tolist(),max=values.max(axis=0).tolist())
        data['accessors'].append(item); return len(data['accessors'])-1
    channels=[]
    t=accessor(np.linspace(0,.25,5),'SCALAR'); w=accessor([0,.15625,.5,.84375,1],'SCALAR'); rev=accessor([1,.84375,.5,.15625,0],'SCALAR')
    for i,node in enumerate(data['nodes']):
        name=node.get('name')
        if name not in MOBILE: continue
        mesh=data['meshes'][node['mesh']]; primitive=mesh['primitives'][0]; a=base.geometry[name]; b=target.geometry[name]
        assert np.array_equal(a.faces,b.faces)
        pa=data['accessors'][primitive['attributes']['POSITION']]; view=data['bufferViews'][pa['bufferView']]
        vertices=np.frombuffer(binary,dtype='<f4',count=pa['count']*3,offset=view.get('byteOffset',0)+pa.get('byteOffset',0)).reshape(-1,3).copy()
        assert np.allclose(vertices,a.vertices,atol=1e-6)
        primitive['targets']=[{'POSITION':accessor(b.vertices-a.vertices,'VEC3'),'NORMAL':accessor(b.vertex_normals-a.vertex_normals,'VEC3')}]
        mesh['weights']=[0]; channels.append({'sampler':0,'target':{'node':i,'path':'weights'}})
    assert len(channels)==4
    data['animations']=[{'name':name,'samplers':[{'input':t,'output':weights,'interpolation':'LINEAR'}],'channels':channels} for name,weights in [('diverge',w),('straight',rev)]]
    data['buffers'][0]['byteLength']=len(binary)
    js=json.dumps(data,separators=(',',':')).encode(); js+=b' '*((-len(js))%4); binary.extend(b'\0'*((-len(binary))%4))
    path.write_bytes(struct.pack('<4sII',b'glTF',2,28+len(js)+len(binary))+struct.pack('<I4s',len(js),b'JSON')+js+struct.pack('<I4s',len(binary),b'BIN\0')+binary)


def main():
    """Exporte les poses, le GLB animé et les métadonnées de contrôle."""
    parser=argparse.ArgumentParser(description=__doc__); parser.add_argument('output',type=Path); args=parser.parse_args(); out=args.output; out.mkdir(parents=True,exist_ok=True)
    a,b=build(0),build(1)
    for scene in (a,b): assert all(m.is_watertight and m.is_winding_consistent for m in scene.geometry.values())
    for name in a.geometry:
        assert np.array_equal(a.geometry[name].faces,b.geometry[name].faces)
        assert (np.max(np.abs(a.geometry[name].vertices-b.geometry[name].vertices))>1e-8)==(name in MOBILE)
    a.export(out/'r104-direct.glb',include_normals=True); b.export(out/'r104-devie.glb',include_normals=True); animate(a,b,out/'r104-anime.glb')
    desc={'gauge':GAUGE,'radius':RADIUS,'angle_deg':22.5,'duration_s':.25,'mobile_nodes':list(MOBILE),'ports':[port(straight,0,-1),port(straight,LENGTH,1),port(BRANCH,END,1)],'triangles':sum(len(m.faces) for m in a.geometry.values())}
    (out/'r104.json').write_text(json.dumps(desc,indent=2)+'\n'); print(desc)


if __name__=='__main__': main()
