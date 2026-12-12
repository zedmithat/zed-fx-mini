"""Map the supplied oak SVG onto the two original cheek solids and print meshes."""
import argparse
import json
import re
import struct
from pathlib import Path
from xml.etree import ElementTree
from zipfile import ZipFile, ZIP_DEFLATED

import numpy as np
from fontTools.pens.basePen import BasePen
from fontTools.svgLib.path import parse_path
from matplotlib.backends.backend_agg import RendererAgg
from matplotlib.path import Path as PlotPath
from matplotlib.transforms import Affine2D
from scipy.interpolate import NdBSpline
from scipy.ndimage import gaussian_filter, map_coordinates
from PIL import Image, ImageDraw

from build123d import Face, Solid, export_step, import_step
from OCP.BRep import BRep_Builder, BRep_Tool
from OCP.BRepTools import BRepTools, BRepTools_ReShape
from OCP.Geom import Geom_BSplineSurface
from OCP.TopAbs import TopAbs_FORWARD
from OCP.TopoDS import TopoDS, TopoDS_Face
from OCP.collections import Array1_double, Array1_int, Array2_gp_Pnt
from OCP.gp import gp_Pnt
from displace_wood import FACET, Outline, ROOT, indexed, planar_grid, read_stl, verify_intersections
from build_ultra import FRONT

OUT = ROOT/"oak_panels"
DEPTH = .43
HEIGHT = 61.167706145363


class FillPen(BasePen):
    def __init__(self):
        super().__init__(None)
        self.vertices, self.codes = [], []

    def add(self, code, points):
        self.codes.extend([code]*len(points))
        self.vertices.extend(points)

    def _moveTo(self, p): self.add(PlotPath.MOVETO,[p])
    def _lineTo(self, p): self.add(PlotPath.LINETO,[p])
    def _curveToOne(self, a,b,c): self.add(PlotPath.CURVE4,[a,b,c])
    def _qCurveToOne(self, a,b): self.add(PlotPath.CURVE3,[a,b])
    def _closePath(self): self.add(PlotPath.CLOSEPOLY,[(0,0)])


def oak_image(path):
    with ZipFile(path) as src:
        root = ElementTree.fromstring(src.read("oak-wood.svg"))
    w,h = int(root.attrib["width"]),int(root.attrib["height"])
    renderer = RendererAgg(w*2,h*2,72)
    gc = renderer.new_gc()
    gc.set_linewidth(0)
    transform = Affine2D().scale(2,-2).translate(0,h*2)
    for element in root.iter("{http://www.w3.org/2000/svg}path"):
        pen = FillPen()
        parse_path(element.attrib["d"],pen)
        colour = re.search(r"fill:#([0-9a-fA-F]{6})",element.attrib["style"])[1]
        rgb = tuple(int(colour[i:i+2],16)/255 for i in (0,2,4))
        renderer.draw_path(gc,PlotPath(pen.vertices,pen.codes),transform,rgb)
    gray = np.asarray(renderer.buffer_rgba())[:,:,:3] @ [.299,.587,.114]
    # Preserve local oak bands while suppressing unprintable isolated flecks.
    smooth = gaussian_filter(gray,(2.5,5.5))
    coarse = gaussian_filter(smooth,(21,46))
    contrast = .88*(coarse-smooth)+.12*(gray.mean()-smooth)
    low,high = np.percentile(contrast,[10,97.5])
    return np.clip((contrast-low)/(high-low),0,1)


def spline_axis(lo,hi):
    ticks = np.linspace(lo-2,hi+2,int(np.ceil((hi-lo+4)/.50))+1)
    mult = np.ones(len(ticks),dtype=int)
    mult[[0,-1]] = 4
    full = np.repeat(ticks,mult)
    greville = (full[1:-3]+full[2:-2]+full[3:-1])/3
    knots,counts = Array1_double(1,len(ticks)),Array1_int(1,len(ticks))
    for i,(t,n) in enumerate(zip(ticks,mult),1):
        knots.SetValue(i,t)
        counts.SetValue(i,int(n))
    return greville,full,knots,counts


def make_surface(side,blank,image,xy,outline):
    sign = 1 if side=="R" else -1
    face = max((f for f in blank.faces() if abs(f.center().X-sign*73)<1e-5),key=lambda f:f.area)
    old = Face(TopoDS.Face(face.wrapped.Oriented(TopAbs_FORWARD)))
    frame = BRep_Tool.Surface_s(old.wrapped).Position()
    origin = np.array(frame.Location().Coord())
    ex = np.array(frame.XDirection().Coord())
    ey = np.array(frame.YDirection().Coord())
    (umin,umax,vmin,vmax) = BRepTools.UVBounds_s(old.wrapped)
    u,ku,uk,um = spline_axis(umin,umax)
    v,kv,vk,vm = spline_axis(vmin,vmax)
    points = origin + u[:,None,None]*ex + v[None,:,None]*ey
    y,z = points[:,:,1],points[:,:,2]
    source_xy = np.column_stack(((z if sign==1 else HEIGHT-z).ravel(),(y-FRONT).ravel()))
    distance = outline.clearance(source_xy).reshape(y.shape)
    # Four cubic basis functions affect each point. Allow for their support
    # in addition to the 1.5 mm untouched band and the tessellation spacing.
    fade = np.clip((distance-3.35)/1.65,0,1)
    fade *= fade*(3-2*fade)
    # Keep the artwork aspect ratio: crop two different lengths from the same board.
    scale = 12.2
    col = (y-FRONT)*scale + (55 if sign<0 else 190)
    row = (HEIGHT-z)*scale + (76 if sign<0 else 398)
    heights = map_coordinates(image,[row,col],order=1,mode="nearest")*fade
    yz = np.column_stack((xy[:,1]+FRONT,xy[:,0] if sign==1 else HEIGHT-xy[:,0]))
    p = np.column_stack((np.full(len(xy),sign*73.),yz))
    uv = np.column_stack(((p-origin) @ ex,(p-origin) @ ey))
    height = NdBSpline((ku,kv),heights,(3,3))(uv)
    gain = DEPTH/height.max()
    height *= gain
    points[:,:,0] -= sign*heights*gain
    poles = Array2_gp_Pnt(1,len(u),1,len(v))
    for (i,j),point in np.ndenumerate(heights):
        poles.SetValue(i+1,j+1,gp_Pnt(*points[i,j]))
    surface = Geom_BSplineSurface(poles,uk,vk,um,vm,3,3)
    # Original edges, holes, and plane UV curves are exact in the flat guard.
    builder = BRep_Builder()
    new = TopoDS_Face()
    builder.MakeFace(new,surface,1e-7)
    for edge in old.edges():
        c = BRep_Tool.CurveOnSurface_s(edge.wrapped,old.wrapped,0.,0.)
        builder.UpdateEdge(edge.wrapped,c,new,1e-7)
    for wire in old.wires():
        builder.Add(new,wire.wrapped)
    reshape = BRepTools_ReShape()
    reshape.Replace(old.wrapped,new)
    updated = Solid(reshape.Apply(blank.wrapped))
    assert updated.is_valid and len(updated.faces())==len(blank.faces())
    return updated,height,uv


def build(side,image,preview,offset):
    blank = import_step(ROOT/f"side_cheek_{side}.step")
    src = read_stl(ROOT/f"side_cheek_{side}.stl")
    original = indexed(src)
    selected = (original.face_normals[:,2]<-.99999)&(src["v"][:,:,2]==0).all(axis=1)
    outline = Outline(indexed(src[selected]))
    xy,faces = planar_grid(outline)
    solid,height,uv = make_surface(side,blank,image,xy,outline)
    assert (height[outline.clearance(xy)<1.8]==0).all()
    solid.label = f"side_cheek_{side}_oak"
    step = OUT/(solid.label+".step")
    assert export_step(solid,str(step))
    reopened = import_step(step)
    assert len(reopened.solids())==1 and reopened.is_valid
    assert np.allclose(tuple(reopened.bounding_box().size),tuple(blank.bounding_box().size),atol=.001,rtol=0)
    patch = np.zeros(len(faces),dtype=FACET)
    patch["v"] = np.column_stack((xy,height))[faces]
    n = np.cross(patch["v"][:,1]-patch["v"][:,0],patch["v"][:,2]-patch["v"][:,0])
    patch["normal"] = n/np.linalg.norm(n,axis=1)[:,None]
    raw = np.concatenate((src[~selected],patch))
    # Half turn about Y: flat mating face down, wood face up, same handedness.
    raw["v"][:,:,0] *= -1
    raw["v"][:,:,2] = 3.5-raw["v"][:,:,2]
    raw["normal"][:,[0,2]] *= -1
    filename = OUT/f"side_cheek_{side}_wood.stl"
    tmp = filename.with_suffix(".tmp.stl")
    try:
        tmp.write_bytes(b"ZED FX MINI / oak SVG / face up".ljust(80,b" ")+struct.pack("<I",len(raw))+raw.tobytes())
        saved = read_stl(tmp)
        assert saved.tobytes()==raw.tobytes()
        mesh = indexed(saved)
        assert mesh.is_volume and mesh.is_watertight and mesh.is_winding_consistent
        assert mesh.euler_number==-4 and mesh.body_count==1
        assert abs(np.ptp(height)-DEPTH)<1e-6
        # Compare the reopened STEP surface with actual STL vertex and centroid depths.
        surface, = [BRep_Tool.Surface_s(f.wrapped) for f in reopened.faces()
                    if BRep_Tool.Surface_s(f.wrapped).DynamicType().Name()=="Geom_BSplineSurface"]
        def step_depth(parameters):
            return np.array([73.-abs(surface.Value(u,v).X()) for u,v in parameters])
        assert np.max(np.abs(step_depth(uv)-height))<1e-6
        center_error = np.abs(step_depth(uv[faces].mean(axis=1))-height[faces].mean(axis=1))
        assert center_error.max()<.04,center_error.max()
        verify_intersections(mesh,len(src)-selected.sum())
        tmp.replace(filename)
    finally:
        tmp.unlink(missing_ok=True)
    draw = ImageDraw.Draw(preview)
    verts = raw["v"]
    flip = -1 if side=="L" else 1
    z = HEIGHT+verts[:,:,0] if side=="L" else -verts[:,:,0]
    pixels = np.dstack((offset+flip*(verts[:,:,1]-52.8)*10,665-z*10)).round().astype(int)
    shade = np.clip(.55+.58*(raw["normal"] @ [.85*flip,-.20,.47]),.40,1.08)
    colours = (shade[:,None]*[184,135,87]).astype(int)
    for i in np.argsort(verts[:,:,2].mean(axis=1)):
        if raw["normal"][i,2]>0:
            draw.polygon(pixels[i].flatten().tolist(),fill=tuple(colours[i]))
    print(side,len(raw),"triangles; STEP reimported; mesh verified",flush=True)
    return {"triangles":len(raw),"depth_mm":float(height.max()),"watertight":True,
            "self_intersections":0,"print_bounds_mm":mesh.bounds.tolist(),
            "max_step_stl_centroid_deviation_mm":float(center_error.max())}


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive",type=Path,nargs="?",default=Path.home()/"Downloads/oak-wood-vector-texture.zip")
    args=parser.parse_args()
    OUT.mkdir(exist_ok=True)
    artwork=oak_image(args.archive)
    preview=Image.new("RGB",(2280,720),"#212326")
    report={s:build(s,artwork,preview,x) for s,x in [("L",564),("R",1702)]}
    preview.resize((1140,360),Image.Resampling.LANCZOS).save(OUT/"oak_preview.png")
    (OUT/"verification.json").write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")
    with ZipFile(OUT/"oak_panels.zip","w",ZIP_DEFLATED) as archive:
        for side in "LR":
            for suffix in ["oak.step","wood.stl"]:
                path=OUT/f"side_cheek_{side}_{suffix}"
                archive.write(path,path.name)
    with ZipFile(OUT/"oak_panels.zip") as archive:
        assert archive.testzip() is None and len(archive.namelist())==4
