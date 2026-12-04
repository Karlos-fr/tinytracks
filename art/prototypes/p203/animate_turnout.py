#!/usr/bin/env python3
"""@file animate_turnout.py
@brief Produit les aiguillages gauche et droit du kit avec cœur à ornières et mécanisme animé.
"""
import argparse
import json
import math
import struct
from pathlib import Path

import numpy as np
import trimesh as tm
from shapely import LineString, Point, Polygon, box as rectangle, constrained_delaunay_triangles

from generate import Model, GAUGE, facet, WIDTH, TOP, TIE_THICKNESS, TIE_SPACING, TIE_MARGIN, box, curve, frame, half_station, port, straight, sweep
from catalog_source import load_catalog, validator, verify_export_ports
import generate as rail_generator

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
# Aiguillages R40 d'origine : modèles figés, exportés à la finesse d'origine et sans allègement.
LEGACY = ('rail.turnout_r40_left', 'rail.turnout_r40_right')


def configure(piece, defaults):
    """Configure l'aiguillage exclusivement depuis sa définition de catalogue."""
    global RADIUS, ANGLE, LEAD, TAIL, END, LENGTH, CROSS_ANGLE, CROSS, FROG_Z, TOE, HEEL, FROG_HALF, G
    global GAUGE, WIDTH, TOP, TIE_THICKNESS, TIE_SPACING
    assert piece['family']=='turnout' and piece['geometry']['hand'] in ('left','right')
    params=piece['geometry']
    GAUGE=defaults['gauge']/1000
    WIDTH=defaults['sleeper_width']
    TOP=defaults['rail_top']
    TIE_THICKNESS=defaults['sleeper_thickness']
    TIE_SPACING=defaults['sleeper_spacing']
    G=GAUGE/2
    rail_generator.GAUGE=GAUGE
    rail_generator.WIDTH=WIDTH
    rail_generator.TIE_THICKNESS=TIE_THICKNESS
    rail_generator.TIE_SPACING=TIE_SPACING
    rail_generator.TOP=TOP
    RADIUS=params['radius']
    ANGLE=params['angle_steps']*math.pi/16
    LEAD=params['lead']
    TAIL=params['tail']
    TOE=params['toe']
    HEEL=params['heel']
    FROG_HALF=params['frog_half']
    END=LEAD+RADIUS*ANGLE+TAIL
    LENGTH=params['main_length']
    # Même calcul que le validateur : croisement dans l'arc ou dans l'alignement final.
    CROSS,FROG_Z=validator().frog_position(RADIUS,ANGLE,LEAD,G)
    assert TOE < HEEL < min(CROSS,FROG_Z)-FROG_HALF
    assert abs(LENGTH+BRANCH(END)[1])<1e-8
    assert abs(TOP-.1)<1e-10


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
        if rail_generator.DETAIL.outline>0:
            # Retire les sommets presque alignés (échantillons des cœurs) ; aucun n'est déplacé.
            item=item.simplify(rail_generator.DETAIL.outline,preserve_topology=True)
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


def sleeper_layout():
    """Construit les traverses droites et radiales, réunies par un coude local.

    La partie sous la voie directe reste horizontale. La partie déviée
    suit la normale de son axe. Les deux parties partagent une jonction
    verticale dans la zone commune, sans superposition de maillages.
    """
    rows = []
    thickness = TIE_THICKNESS
    spacing = TIE_SPACING
    # Les traverses extrêmes sont centrées sur les raccords puis coupées de moitié.
    margin = 0.
    half = thickness / 2
    split_x = G + .075
    for q in np.linspace(margin, END-margin, round(END/spacing)+1):
        x,z,t = BRANCH(q)
        n = np.array([math.cos(t),math.sin(t)])
        v = np.array([math.sin(t),-math.cos(t)])
        center = np.array([x,z])
        radial = Polygon([center+a*WIDTH/2*n+b*half*v
                          for a,b in [(-1,-1),(1,-1),(1,1),(-1,1)]])
        # Les voies deviennent indépendantes dès que les deux rails intérieurs
        # laissent assez de place aux attaches. Raccourcir la traverse côté joint
        # si nécessaire ; ne pas attendre la séparation de deux lits entiers.
        if x-G*math.cos(t) >= split_x+.075:
            clipped = radial.intersection(rectangle(split_x,-LENGTH-2,WIDTH+END,2))
            rows.append((clipped,None,float(q),t,None))
            continue
        # La jonction avance vers le rail droit intérieur en suivant la divergence.
        seam = min(G, max(-.10, x-G*math.cos(t)-.045))
        seam_z = z+(seam-x)*math.tan(t)
        direct = -seam_z
        # Mitre : coupe verticale de la traverse radiale, puis raccord horizontal.
        section = half/math.cos(t)
        right = center+WIDTH/2*n
        poly = Polygon([(-WIDTH/2,seam_z-half), (seam-.03,seam_z-half),
                        (seam,seam_z-section), tuple(right+half*v),tuple(right-half*v),
                        (seam,seam_z+section),(seam-.03,seam_z+half),(-WIDTH/2,seam_z+half)])
        if t < 1e-12:
            poly = Polygon([(-WIDTH/2,z-half),(WIDTH/2,z-half),
                            (WIDTH/2,z+half),(-WIDTH/2,z+half)])
        assert poly.is_valid and poly.area>0, 'Contour commun invalide'
        rows.append((poly,direct,float(q),t,seam))
    shared = [row for row in rows if row[1] is not None]
    assert shared and len(shared)<len(rows), 'Séparation impossible'
    # Compléter la voie droite avec des traverses horizontales indépendantes, réparties
    # régulièrement entre la dernière traverse commune et le raccord : un pas recalculé
    # uniquement en fin de pièce créerait deux traverses serrées au raccord suivant.
    previous = shared[-1][1]
    last = LENGTH-margin
    count = max(1,round((last-previous)/spacing))
    candidates = list(np.linspace(previous,last,count+1)[1:])
    candidates[-1] = last
    for d in candidates:
        poly = Polygon([(-WIDTH/2,-d-half),(WIDTH/2,-d-half),
                        (WIDTH/2,-d+half),(-WIDTH/2,-d+half)])
        if any(poly.intersection(row[0]).area>=1e-9 for row in rows if row[1] is None):
            poly = poly.intersection(rectangle(-WIDTH,-LENGTH-2,split_x-.015,2))
        if all(poly.intersection(row[0]).area<1e-9 for row in rows):
            rows.append((poly,float(d),None,0.,None))
    assert any(q is None and abs(d-last)<1e-8 for _,d,q,_,_ in rows), 'Traverse terminale absente'
    for i,(poly,d,q,t,seam) in enumerate(rows):
        assert all(poly.intersection(other[0]).area<1e-9 for other in rows[:i]), 'Traverses superposées'
        if d is not None:
            for offset in (-G,G):
                station = d if seam is None or offset<=seam else d-(offset-seam)*math.tan(t)
                assert poly.buffer(1e-8).covers(Point(offset,-station)), 'Rail droit sans support'
        if q is not None:
            for offset in (-G,G):
                point = frame(BRANCH,q,offset)[0][[0,2]]
                assert poly.buffer(1e-8).covers(Point(point)), 'Rail courbe sans support'
        if seam is not None:
            # Le bord externe de la voie directe ne doit jamais s'incliner.
            for x in (-WIDTH/2+.02,-G-.02,-G+.02):
                edge = poly.intersection(LineString([(x,-LENGTH-1),(x,1)]))
                assert abs(edge.length-thickness)<1e-9, 'Traverse droite déformée'
                assert abs((edge.bounds[1]+edge.bounds[3])/2+d)<1e-9
    for index in (1,2):
        stations = sorted(row[index] for row in rows if row[index] is not None)
        assert len(stations)>=2 and np.all(np.diff(stations)>spacing*.5) and np.all(np.diff(stations)<spacing*1.45), 'Espacement incohérent'
    return rows


def end_part(d, q):
    """Indique si une rangée de traverses se trouve sur un raccord de la pièce."""
    if (d is not None and abs(d)<1e-9) or (q is not None and abs(q)<1e-9):
        return 'start'
    if (d is not None and abs(d-LENGTH)<1e-9) or (q is not None and abs(q-END)<1e-9):
        return 'end'
    return 'full'


def clip_to_piece(poly, d, q, t):
    """Coupe une traverse de raccord au plan de son port, pour n'en garder que la moitié."""
    if abs(d or 0.)<1e-9 and (q is None or abs(q)<1e-9):
        return poly.intersection(rectangle(-WIDTH*4,-LENGTH-4,WIDTH*4,0.))
    if q is not None and abs(q-END)<1e-9:
        x,z,_=BRANCH(END)
        direction=np.array([math.sin(t),-math.cos(t)])
        normal=np.array([math.cos(t),math.sin(t)])
        origin=np.array([x,z])
        keep=Polygon([origin+4*normal, origin+4*normal-4*direction,
                      origin-4*normal-4*direction, origin-4*normal])
        return poly.intersection(keep)
    if d is not None and abs(d-LENGTH)<1e-9:
        return poly.intersection(rectangle(-WIDTH*4,-LENGTH,WIDTH*4,4.))
    return poly


def add_sleepers(model):
    """Extrude les traverses coudées et place les attaches aux intersections."""
    for poly,d,q,t,seam in sleeper_layout():
        part=end_part(d,q)
        clipped=clip_to_piece(poly,d,q,t)
        assert clipped.geom_type=='Polygon' and clipped.area>0, 'Traverse de raccord invalide'
        if part!='full':
            assert abs(clipped.area-poly.area/2)<1e-9, 'Demi-traverse incorrecte'
        if seam is None and abs(poly.area-WIDTH*TIE_THICKNESS)<1e-9:
            if q is None:
                model.tie(straight,d,chairs=False,part=part)
            else:
                model.tie(BRANCH,q,chairs=False,part=part)
        else:
            # Une seule pièce moulée, plutôt que deux planches qui se traversent.
            model.add('tie',extrude(clipped,0.,.042))
        contacts=[]
        if d is not None:
            for offset in (-G,G):
                station = d if seam is None or offset<=seam else d-(offset-seam)*math.tan(t)
                model.chair(straight,station,offset,part if abs(station-d)<1e-12 else 'full')
                contacts.append(frame(straight,station,offset)[0])
        if q is not None:
            for offset in (-G,G):
                point=frame(BRANCH,q,offset)[0]
                if all(np.linalg.norm(point-contact)>.075 for contact in contacts):
                    model.chair(BRANCH,q,offset,part)
                    contacts.append(point)


def build(progress):
    """Construit les maillages fixes et une pose interpolée du mécanisme."""
    m=Model()
    add_sleepers(m)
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


def mobile_scene(scene):
    """Copie d'une pose réduite à ses nœuds mobiles, pour le GLB animé (le jeu ne le charge pas
    et interpole lui-même les poses statiques)."""
    result=tm.Scene()
    for name in MOBILE:
        result.add_geometry(scene.geometry[name].copy(),node_name=name,geom_name=name)
    return result


def export_light(poses, paths, animated):
    """Exporte allégés les GLB d'un aiguillage N5 : poses aux sommets partagés par face plane
    et indices sur 16 bits, puis GLB animé réduit aux nœuds mobiles, de la première pose à la
    deuxième. Affiche les triangles et les Ko de chaque GLB écrit.

    poses : scènes des poses, dans l'ordre des chemins paths ; animated : chemin du GLB animé.
    """
    mobiles=[mobile_scene(poses[0]),mobile_scene(poses[1])]
    rail_generator.share_facets(poses)
    rail_generator.share_facets(mobiles)
    for scene,path in zip(poses,paths):
        rail_generator.write_light(scene,path)
    animate(mobiles[0],mobiles[1],animated)
    animated.write_bytes(rail_generator.compact(animated.read_bytes()))
    rail_generator.report(animated)


def mirror(scene):
    """Transforme un aiguillage droit en aiguillage gauche par symétrie de l'axe X."""
    matrix=np.diag([-1.,1.,1.,1.])
    for mesh in scene.geometry.values():
        mesh.apply_transform(matrix)
        assert mesh.is_watertight and mesh.is_winding_consistent and mesh.volume>0
    return scene


def mirror_port(item):
    """Applique la symétrie de l'axe X à une description de port."""
    x,y,z=item['position']; u,v,w=item['tangent']
    return {'position':[-x,y,z],'tangent':[-u,v,w]}


def export_turnout(piece, defaults, out):
    """Exporte les deux poses, le GLB animé et la description d'un aiguillage du catalogue."""
    configure(piece,defaults)
    left=piece['geometry']['hand']=='left'
    light=piece['id'] not in LEGACY
    with rail_generator.detail(rail_generator.LIGHT if light else rail_generator.Detail()):
        a,b=build(0),build(1)
    if left:
        a,b=mirror(a),mirror(b)
    for scene in (a,b): assert all(m.is_watertight and m.is_winding_consistent for m in scene.geometry.values())
    for name in a.geometry:
        assert np.array_equal(a.geometry[name].faces,b.geometry[name].faces)
        assert (np.max(np.abs(a.geometry[name].vertices-b.geometry[name].vertices))>1e-8)==(name in MOBILE)
    triangles=sum(len(m.faces) for m in a.geometry.values())
    if light:
        export_light([a,b],[out/Path(piece['model']).name,out/Path(piece['diverging_model']).name],
                     out/Path(piece['animated_model']).name)
    else:
        # Facettage identique des deux poses : mêmes faces, cibles de morphing cohérentes.
        a,b=facet(a),facet(b)
        a.export(out/Path(piece['model']).name,include_normals=True)
        b.export(out/Path(piece['diverging_model']).name,include_normals=True)
        animate(a,b,out/Path(piece['animated_model']).name)
    ports=[port(straight,0,-1),port(straight,LENGTH,1),port(BRANCH,END,1)]
    if left:
        ports=[mirror_port(item) for item in ports]
    verify_export_ports(piece,ports)
    desc={'id':piece['id'],'gauge':GAUGE,'sleeper_width':WIDTH,'sleeper_thickness':TIE_THICKNESS,
          'sleeper_spacing':TIE_SPACING,'radius':RADIUS,'angle_deg':math.degrees(ANGLE),
          'hand':piece['geometry']['hand'],'duration_s':.25,'mobile_nodes':list(MOBILE),
          'ports':ports,'triangles':triangles}
    stem=Path(piece['model']).stem
    (out/f'{stem}.json').write_text(json.dumps(desc,indent=2)+'\n'); print(stem,desc['triangles'],flush=True)


def main():
    """Exporte tous les aiguillages du catalogue, ou celui désigné par --piece."""
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output',type=Path)
    parser.add_argument('--piece',help="Identifiant de catalogue d'un seul aiguillage à exporter")
    parser.add_argument('--catalog',type=Path,default=Path(__file__).resolve().parents[3]/'assets/rail_catalog.json')
    args=parser.parse_args()
    out=args.output
    out.mkdir(parents=True,exist_ok=True)
    catalogue=load_catalog(args.catalog)
    # Les variantes (geometry.kind : wye, three_way, curved, crossover) sont produites par
    # turnout_kit.py ; ce script garde les aiguillages simples.
    turnouts=[p for p in catalogue['pieces'] if p['family']=='turnout' and 'kind' not in p['geometry'] and args.piece in (None,p['id'])]
    assert turnouts, 'Aucun aiguillage correspondant dans le catalogue'
    for piece in turnouts:
        export_turnout(piece,catalogue['defaults'],out)


if __name__=='__main__': main()
