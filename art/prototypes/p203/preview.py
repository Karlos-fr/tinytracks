#!/usr/bin/env python3
"""@file preview.py
@brief Render les deux poses GLB et leurs transitions interpolées, sans génération d'image artificielle.
"""
import argparse
from pathlib import Path
import numpy as np
import trimesh as tm
import vtk
from vtk.util.numpy_support import numpy_to_vtk,numpy_to_vtkIdTypeArray
from PIL import Image


def main():
    """Affiche les géométries dans VTK et exporte les images et le GIF."""
    cli=argparse.ArgumentParser(description=__doc__);cli.add_argument('output',type=Path);cli.add_argument('--radius',type=int,choices=(40,104),default=104);args=cli.parse_args();out=args.output;stem=f'r{args.radius}'
    base=tm.load(out/f'{stem}-direct.glb',force='scene',process=False);target=tm.load(out/f'{stem}-devie.glb',force='scene',process=False)
    ren=vtk.vtkRenderer(); ren.SetBackground(.92,.925,.90)
    win=vtk.vtkRenderWindow();win.SetOffScreenRendering(1);win.AddRenderer(ren);win.SetSize(1800,1400);win.SetMultiSamples(4)
    ren.AutomaticLightCreationOff();center=base.bounds.mean(axis=0)
    for pos,intensity in [((center[0]-3,5,center[2]+3),.95),((center[0]+4,4,center[2]-3),.50),((center[0],5,center[2]-6),.33)]:
        light=vtk.vtkLight();light.SetLightTypeToSceneLight();light.SetPosition(*pos);light.SetFocalPoint(*center);light.SetIntensity(intensity);ren.AddLight(light)
    moving=[]
    for name,mesh in base.geometry.items():
        other=target.geometry[name]; assert np.array_equal(mesh.faces,other.faces)
        pts=vtk.vtkPoints();pts.SetData(numpy_to_vtk(np.asarray(mesh.vertices),deep=True));faces=np.c_[np.full(len(mesh.faces),3),mesh.faces].astype(np.int64)
        cells=vtk.vtkCellArray();cells.SetCells(len(faces),numpy_to_vtkIdTypeArray(faces.ravel(),deep=True))
        data=vtk.vtkPolyData();data.SetPoints(pts);data.SetPolys(cells)
        norm=vtk.vtkPolyDataNormals();norm.SetInputData(data);norm.SetFeatureAngle(35);norm.SplittingOn();norm.Update()
        mapper=vtk.vtkPolyDataMapper();mapper.SetInputConnection(norm.GetOutputPort());actor=vtk.vtkActor();actor.SetMapper(mapper);prop=actor.GetProperty()
        rgba=mesh.visual.material.baseColorFactor/255.;prop.SetColor(*rgba[:3]);prop.SetAmbient(.32);prop.SetDiffuse(.75);prop.SetSpecular(.42 if mesh.visual.material.metallicFactor else .10);prop.SetSpecularPower(34);prop.SetInterpolationToPhong();ren.AddActor(actor)
        if not np.allclose(mesh.vertices,other.vertices): moving.append((pts,data,mesh.vertices,other.vertices))
    assert len(moving)==4
    cam=ren.GetActiveCamera();cam.ParallelProjectionOn()
    def pose(p):
        for pts,data,a,b in moving:
            pts.SetData(numpy_to_vtk(np.asarray(a*(1-p)+b*p),deep=True));pts.Modified();data.Modified()
    def shot():
        ren.ResetCameraClippingRange();win.Render();cap=vtk.vtkWindowToImageFilter();cap.SetInput(win);cap.ReadFrontBufferOff();cap.Update()
        from vtk.util.numpy_support import vtk_to_numpy
        arr=vtk_to_numpy(cap.GetOutput().GetPointData().GetScalars()).reshape(1400,1800,3)[::-1]
        return Image.fromarray(arr.copy()).resize((1350,1050),Image.Resampling.LANCZOS)
    cam.SetFocalPoint(*center);cam.SetPosition(*(center+np.array([3.8,6.8,4.2])));cam.SetViewUp(0,1,0);cam.OrthogonalizeViewUp()
    vertices=np.concatenate([m.vertices for m in base.geometry.values()])-center;up=np.array(cam.GetViewUp());right=np.cross(np.array(cam.GetDirectionOfProjection()),up);cam.SetParallelScale(max(np.max(np.abs(vertices@up)),np.max(np.abs(vertices@right))/(1800/1400))*1.12)
    for p,name in [(0,'direct'),(1,'devie')]:pose(p);shot().save(out/f'{stem}-{name}.png')
    cam.SetPosition(center[0],center[1]+10,center[2]);cam.SetViewUp(0,0,-1);cam.SetParallelScale(max((base.bounds[1,2]-base.bounds[0,2])*.57,(base.bounds[1,0]-base.bounds[0,0])*.57/(1800/1400)))
    for p,name in [(0,'direct'),(1,'devie')]:pose(p);shot().save(out/f'{stem}-{name}-dessus.png')
    # Gros plan stable sur les lames, avec la course réelle issue des deux poses exportées.
    cam.SetFocalPoint(.02,0,-1.13);cam.SetPosition(.02,10,-1.13);cam.SetParallelScale(1.34)
    weights=[0,.15625,.5,.84375,1]; frames=[]
    for p in weights:pose(p);frames.append(shot().resize((900,700),Image.Resampling.LANCZOS))
    frames[0].save(out/'bascule.gif',save_all=True,append_images=frames[1:]+frames[-2:0:-1],duration=[900,65,65,65,900,65,65,65],loop=0,disposal=2)
    win.Finalize()


if __name__=='__main__':main()
