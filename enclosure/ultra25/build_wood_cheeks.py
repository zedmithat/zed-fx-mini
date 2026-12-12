"""Cut wood grain into the released cheek solids, preserving their mating faces."""
from collections import Counter
from math import ceil, cos, exp, sin, tanh
from zipfile import ZIP_DEFLATED, ZipFile

import numpy as np
from build123d import Color, Edge, Face, Solid, Wire, export_step, import_step
from PIL import Image, ImageDraw
from scipy.spatial import ConvexHull

from build_ultra import CHEEK, HALF_SHELL, OUT, SIDE_SCREWS, print_part

DEPTH = .20
EDGE_MARGIN = 2.
HEAD_RADIUS = 3.15


def grain_height(y, level, phase):
    # Adjacent fibres bend together around two broad growth features.
    meander = 1.3*sin(y/17 + level/19 + phase) + .55*sin(y/7.6 + level/23)
    def swell(cy, cz, spread, rise):
        return rise*exp(-((y-cy)/spread)**2)*tanh((level-cz)/3)*exp(-((level-cz)/12)**2)
    return level+.22*y+meander+swell(8+phase*3, 21, 18, 4)+swell(-31, 17, 12, 2.3)


def ribbons(face, side):
    points = np.array([(v.Y,v.Z) for v in face.outer_wire().vertices()])
    hull = ConvexHull(points).equations
    if not np.allclose(np.linalg.norm(hull[:,:2],axis=1), 1):
        raise ValueError("Unexpected edge normal")
    phase = .6 if side == "L" else -.35
    for i in range(19):
        level = -3 + 3.45*i + .85*sin(i*1.81+phase)
        width = .63+.10*cos(i*1.45+phase)
        spans = [(-54.,54.,False)]
        if i in (4,8,11):
            start = {4:-33.,8:-9.,11:14.}[i]+phase*4
            spans.append((start,start+23.,True))
        for low,high,fork in spans:
            def height(y):
                extra = 1.75*(1-exp(-max(0,y-low)/8)) if fork else 0.
                return grain_height(y,level,phase)+extra
            ys = np.linspace(low,high,ceil((high-low)/.25)+1)
            yz = np.array([(y,height(y)) for y in ys])
            clearance = -(yz @ hull[:,:2].T + hull[:,2]).max(axis=1)
            for center in SIDE_SCREWS:
                clearance = np.minimum(clearance,np.linalg.norm(yz-center,axis=1)-HEAD_RADIUS)
            keep = np.flatnonzero(clearance >= EDGE_MARGIN+width/2+.12)
            for run in np.split(keep,np.where(np.diff(keep)>1)[0]+1):
                if len(run)<2 or ys[run[-1]]-ys[run[0]]<5:
                    continue
                a,b = ys[run[[0,-1]]]
                stations = np.linspace(a,b,max(4,ceil((b-a)/3)+1))
                curve = np.array([(y,height(y)) for y in stations])
                slope = np.array([(height(y+.02)-height(y-.02))/.04 for y in stations])
                tangent = np.column_stack((np.ones_like(slope),slope))/np.hypot(1,slope)[:,None]
                normal = tangent[:,::-1].copy()
                normal[:,0] *= -1
                yield curve,tangent,normal,width/2


def engraving_tool(x, sign, curve, tangent, normal, radius):
    def point(p):
        return (x+.03*sign,*p)
    upper,lower = curve+radius*normal,curve-radius*normal
    boundary = Wire([
        Edge.make_spline([point(p) for p in upper]),
        Edge.make_three_point_arc(point(upper[-1]),point(curve[-1]+radius*tangent[-1]),point(lower[-1])),
        Edge.make_spline([point(p) for p in lower[::-1]]),
        Edge.make_three_point_arc(point(lower[0]),point(curve[0]-radius*tangent[0]),point(upper[0])),
    ])
    return Solid.extrude(Face(boundary),(-sign*(DEPTH+.03),0,0))


def check_mesh(path):
    dtype = np.dtype([("n","<f4",(3,)),("vertices","<f4",(3,3)),("flags","<u2")])
    facets = np.fromfile(path,dtype=dtype,offset=84)
    vertices = np.round(facets["vertices"].astype(float),5)
    counts = Counter()
    for tri in vertices:
        pts = [tuple(p) for p in tri]
        assert len(set(pts))==3
        counts.update(tuple(sorted((pts[i-1],pts[i]))) for i in range(3))
    assert set(counts.values())=={2}
    z = vertices[:,:,2]
    floor = np.all(np.isclose(z,DEPTH,atol=.0001),axis=1)
    triangles = vertices[floor]
    area = np.linalg.norm(np.cross(triangles[:,1]-triangles[:,0],triangles[:,2]-triangles[:,0]),axis=1).sum()/2
    assert z.min()==0 and abs(z.max()-CHEEK)<.0001
    return area


def preview(image, shape, sign, offset):
    vertices,faces = shape.tessellate(.025,.07)
    pts = np.array([list(v) for v in vertices])
    draw = ImageDraw.Draw(image)
    for tri in sorted(faces,key=lambda f:sign*pts[list(f),0].mean()):
        p = pts[list(tri)]
        normal = np.cross(p[1]-p[0],p[2]-p[0])
        length = np.linalg.norm(normal)
        if length<1e-9 or normal[0]*sign<=0:
            continue
        shade = .77+.23*np.dot(normal/length,[sign*.83,-.3,.46])
        if abs(sign*p[:,0].mean()-(HALF_SHELL+CHEEK-DEPTH))<.001:
            shade *= .76
        rgb = tuple((np.array([183,137,92])*shade).astype(int))
        draw.polygon([(offset+sign*v[1]*10,662-v[2]*10) for v in p],fill=rgb)


if __name__ == "__main__":
    image = Image.new("RGB",(2250,720),"#232427")
    names = []
    for side,sign,offset in [("L",-1,565),("R",1,1685)]:
        name = "side_cheek_wood_"+side
        blank = import_step(OUT/("side_cheek_"+side+".step"))
        x = sign*(HALF_SHELL+CHEEK)
        face = max((f for f in blank.faces() if abs(f.center().X-x)<1e-5),key=lambda f:f.area)
        assert len(face.inner_wires())==3
        tools = [engraving_tool(x,sign,*r) for r in ribbons(face,side)]
        cut = blank.cut(*tools).clean()
        assert cut.is_valid and len(cut.solids())==1
        cut.label,cut.color = name,Color("#B7895C")
        export_step(cut,str(OUT/(name+".step")))
        released = import_step(OUT/(name+".step"))
        removed = blank.cut(released)
        assert released.is_valid and len(released.solids())==1
        assert sum(s.volume for s in released.cut(blank).solids())<.001
        perimeter = [face.outer_wire(),*face.inner_wires()]
        for s in removed.solids():
            assert abs(s.bounding_box().size.X-DEPTH)<1e-5
            assert abs(sign*s.center().X-(abs(x)-DEPTH/2))<1e-4
            assert min(s.distance_to(w) for w in perimeter)>=EDGE_MARGIN
        print_part(name,released,tolerance=.006,angular_tolerance=.07)
        floor_area = check_mesh(OUT/(name+".stl"))
        # Compare tessellated area to the curved STEP ribbons, within one percent.
        assert abs(floor_area*DEPTH/removed.volume-1)<.01
        preview(image,released,sign,offset)
        print(side,len(tools),"strokes;",round(floor_area,1),"mm2 of verified STL groove floor",flush=True)
        names += [name+".step",name+".stl"]
    image.resize((1125,360),Image.Resampling.LANCZOS).save(OUT/"wood_cheeks.png")
    with ZipFile(OUT/"wood_cheeks.zip","w",ZIP_DEFLATED) as archive:
        for name in names:
            archive.write(OUT/name,name)
    with ZipFile(OUT/"wood_cheeks.zip") as archive:
        assert archive.testzip() is None and set(archive.namelist())==set(names)
