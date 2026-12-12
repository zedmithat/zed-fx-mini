"""Generate printable wood relief from the released flat, print-oriented cheek STLs (mm)."""
import argparse
import json
import struct
from pathlib import Path

import numpy as np
import trimesh
from scipy.spatial import ConvexHull, Delaunay
from vtkmodules.util.numpy_support import numpy_to_vtk, numpy_to_vtkIdTypeArray
from vtkmodules.vtkCommonCore import vtkIdList, vtkPoints
from vtkmodules.vtkCommonDataModel import vtkCellArray, vtkPolyData, vtkStaticCellLocator, vtkTriangle


FACET = np.dtype([("normal", "<f4", 3), ("v", "<f4", (3, 3)), ("attr", "<u2")])
EDGE = .28
GUARD = 1.5
FADE = 1.8
ROOT = Path(__file__).resolve().parent


def read_stl(path):
    data = path.read_bytes()
    count, = struct.unpack_from("<I", data, 80)
    if len(data) != 84 + count*FACET.itemsize:
        raise ValueError(f"Expected a binary STL in mm: {path}")
    return np.frombuffer(data, dtype=FACET, offset=84)


def indexed(records):
    vertices, indices = np.unique(records["v"].reshape(-1, 3), axis=0, return_inverse=True)
    return trimesh.Trimesh(vertices=vertices, faces=indices.reshape(-1,3), process=False)


def orient(a, b):
    return a[...,0]*b[...,1] - a[...,1]*b[...,0]


def hull_distance(xy, ring):
    # Positive inside a convex perimeter. Chunking also bounds memory for fine hole rims.
    equations = ConvexHull(ring).equations
    return np.concatenate([-(p @ equations[:,:2].T + equations[:,2]).max(axis=1)
                           for p in np.array_split(xy, max(1, len(xy)//2000))])


class Outline:
    def __init__(self, patch):
        edges, counts = np.unique(patch.edges_sorted, axis=0, return_counts=True)
        rim = edges[counts == 1]
        loops = [patch.vertices[g,:2] for g in trimesh.graph.connected_components(rim,min_len=3)]
        self.outer, *self.holes = sorted(loops, key=lambda p: ConvexHull(p).volume, reverse=True)
        if len(self.holes) != 3:
            raise ValueError("Expected three countersinks on the external face")
        self.boundary = np.vstack([self.outer,*self.holes])

    def clearance(self, xy):
        distance = hull_distance(xy, self.outer)
        for hole in self.holes:
            # The circle containing the tessellated rim is a conservative keep-out.
            center = hole.mean(axis=0)
            radius = np.linalg.norm(hole-center, axis=1).max()
            distance = np.minimum(distance, np.linalg.norm(xy-center,axis=1)-radius)
        return distance


def planar_grid(outline):
    low, high = outline.outer.min(axis=0), outline.outer.max(axis=0)
    xs = np.arange(low[0],high[0]+EDGE,EDGE)
    ys = np.arange(low[1],high[1]+EDGE,EDGE*np.sqrt(3)/2)
    x,y = np.meshgrid(xs,ys)
    x[1::2] += EDGE/2
    samples = np.column_stack((x.ravel(),y.ravel()))
    samples = samples[outline.clearance(samples) > EDGE*.55]
    # Triangulate the very coordinates that binary STL will store.
    xy = np.vstack([outline.boundary,samples]).astype("<f4").astype(float)
    faces = Delaunay(xy).simplices
    centroids = xy[faces].mean(axis=1)
    keep = np.ones(len(faces),dtype=bool)
    for rim in outline.holes:
        keep &= hull_distance(centroids,rim) < 0
    faces = faces[keep]
    winding = orient(xy[faces[:,1]]-xy[faces[:,0]],xy[faces[:,2]]-xy[faces[:,0]])
    assert np.all(winding > 0)
    # Do not add vertices to shared boundary edges: neighbours retain their exact STL records.
    return xy, faces[:,::-1]


def grain(xy, side, seed, ring_scale, fiber_freq):
    rng = np.random.default_rng(seed)
    u = xy[:,1]  # Source Y follows the long, front-to-rear axis on both print beds.
    v = xy[:,0] if side == "R" else xy[:,0].max()-xy[:,0]
    phase = rng.uniform(0,2*np.pi,12)
    center = rng.uniform(40,67)
    z0 = v-.12*u
    warp = (1.5*np.sin(u/22+phase[0])+.65*np.sin(u/10+z0/23+phase[1])
            + .28*np.sin(u/5.7+z0/13+phase[2]))
    # A plane slicing an eccentric virtual log: the third coordinate is distance
    # to the pith beneath the plank. Slowly changing depth produces cathedral arcs.
    z = z0+warp-rng.uniform(6,11)
    radial_depth = 8.5+3.4*np.cos((u-center)/21)+1.4*np.sin(u/34+phase[3])
    radius = np.hypot(z,radial_depth)
    radius += .44*np.sin(radius/3.6+phase[4])+.24*np.sin(u/15+radius/6+phase[5])
    knot_y = rng.uniform(22,31)
    knot = np.hypot((u-center)/2.7, v-knot_y)
    influence = np.exp(-((u-center)/18)**2-((v-knot_y)/7.5)**2)
    radius += influence*(1.6+.8*np.sin(knot/2.4))
    def band(cycles):
        return (.5+.5*np.cos(2*np.pi*cycles))**2
    growth = (1-influence)*band(radius/ring_scale) + influence*band(knot/(ring_scale*.84))
    fiber = band((z+.25*np.sin(u/8+phase[6])+.12*np.sin(u/4+z/3))*fiber_freq)
    fiber *= .62+.38*np.sin(u/19+z/6+phase[7])**2
    return .70*growth+.22*fiber+.08*band(radius/(ring_scale*2.2)+phase[8])


def new_surface(xy, faces, outline, side, seed, args):
    clearance = outline.clearance(xy)
    fade = np.clip((clearance-GUARD-EDGE*1.2)/FADE,0,1)
    fade = fade*fade*(3-2*fade)
    height = grain(xy,side,seed,args.ring_scale,args.fiber_freq)*fade
    height *= args.grain_depth/height.max()
    verts = np.column_stack((xy,height.astype("<f4")))
    triangles = verts[faces]
    # Even the interiors of all displaced triangles must clear the 1.5 mm guard.
    active = height[faces].max(axis=1)>0
    edges = np.linalg.norm(triangles-np.roll(triangles,1,axis=1),axis=2)
    span = np.linalg.norm(xy[faces]-np.roll(xy[faces],1,axis=1),axis=2).max(axis=1)
    assert np.all(clearance[faces[active]].max(axis=1)-span[active] >= GUARD)
    normals = np.cross(triangles[:,1]-triangles[:,0], triangles[:,2]-triangles[:,0])
    assert (normals[:,2]<0).all()
    result = np.zeros(len(faces),dtype=FACET)
    result["v"] = triangles
    result["normal"] = normals/np.linalg.norm(normals,axis=1)[:,None]
    return result, np.percentile(edges[active],[50,95,100]).tolist()


def locator(mesh):
    points = vtkPoints()
    points.SetData(numpy_to_vtk(np.ascontiguousarray(mesh.vertices),deep=True))
    cells = vtkCellArray()
    cells.SetData(numpy_to_vtkIdTypeArray(np.arange(0,3*len(mesh.faces)+1,3,dtype=np.int64),deep=True),
                  numpy_to_vtkIdTypeArray(np.ascontiguousarray(mesh.faces.ravel(),dtype=np.int64),deep=True))
    poly = vtkPolyData()
    poly.SetPoints(points)
    poly.SetPolys(cells)
    tree = vtkStaticCellLocator()
    tree.SetDataSet(poly)
    tree.BuildLocator()
    return tree


def adjacent_overlap(t, ids, q, jds, shared):
    # Intersections on the common simplex are legal. Check for any extension beyond it.
    if len(shared)==2:
        a,b = [t[ids.index(k)] for k in shared]
        p = t[next(i for i,k in enumerate(ids) if k not in shared)]-a
        r = q[next(i for i,k in enumerate(jds) if k not in shared)]-a
        n = np.cross(b-a,p)
        if abs(n@r)>1e-12*np.linalg.norm(n)*np.linalg.norm(r):
            return False
        return n@np.cross(b-a,r)>0
    o = t[ids.index(shared[0])]
    a,b = [p-o for p,k in zip(t,ids) if k!=shared[0]]
    c,d = [p-o for p,k in zip(q,jds) if k!=shared[0]]
    n,m = np.cross(a,b),np.cross(c,d)
    axis = np.cross(n,m)
    if np.linalg.norm(axis)<=1e-12*np.linalg.norm(n)*np.linalg.norm(m):
        drop = np.argmax(abs(n))
        a,b,c,d = (np.delete(p,drop) for p in (a,b,c,d))
        def in_wedge(p,x,y):
            sign = np.sign(orient(x,y))
            return sign*orient(x,p)>=0 and sign*orient(p,y)>=0
        return any((in_wedge(a,c,d),in_wedge(b,c,d),in_wedge(c,a,b),in_wedge(d,a,b)))
    def direction(p,q,normal):
        s,r = p@normal,q@normal
        eps = 1e-13*np.linalg.norm(normal)
        if abs(s)<=eps*np.linalg.norm(p): s=0.
        if abs(r)<=eps*np.linalg.norm(q): r=0.
        if s*r>0: return 0
        return np.sign((abs(r)*p+abs(s)*q)@axis)
    return direction(a,b,m)*direction(c,d,n)>0


def verify_intersections(mesh, fixed_count):
    # The patch is a single-valued height field on the exact nonoverlapping
    # 2D Delaunay triangles. Only pairs involving an original face remain to test.
    tree = locator(mesh)
    ids = vtkIdList()
    tri = mesh.triangles
    low,high = tri.min(axis=1),tri.max(axis=1)
    faces = mesh.faces.tolist()
    for i in range(fixed_count):
        bounds = np.column_stack((low[i],high[i])).ravel()
        tree.FindCellsWithinBounds(bounds,ids)
        candidates = np.fromiter((ids.GetId(k) for k in range(ids.GetNumberOfIds())),dtype=int)
        candidates = candidates[(candidates>i)&(low[candidates]<=high[i]).all(axis=1)
                                &(high[candidates]>=low[i]).all(axis=1)]
        for j in candidates:
            f,g = faces[i],faces[j]
            shared = [k for k in f if k in g]
            if shared:
                overlap = adjacent_overlap(tri[i],f,tri[j],g,shared)
            else:
                overlap = vtkTriangle.TrianglesIntersect(*tri[i],*tri[j])
            if overlap:
                raise ValueError(f"Self-intersection between triangles {i} and {j}")


def run(side, args):
    path = ROOT/f"side_cheek_{side}.stl"
    original = read_stl(path)
    source = indexed(original)
    assert source.is_volume and source.is_winding_consistent
    # In the released STL rotation the outward +/-X assembly normals both become -Z.
    mask = (source.face_normals[:,2]<-.999999) & (source.triangles[:,:,2]==source.bounds[0,2]).all(axis=1)
    assert source.bounds[0,2]==0 and source.area_faces[mask].sum()>3000
    outline = Outline(indexed(original[mask]))
    xy,faces = planar_grid(outline)
    seed = 716 if side=="L" else 731
    patch,lengths = new_surface(xy,faces,outline,side,seed,args)
    fixed = original[~mask]
    result = ROOT/f"side_cheek_{side}_wood.stl"
    candidate = result.with_suffix(".tmp.stl")
    try:
        with candidate.open("wb") as fp:
            fp.write(b"ZED FX MINI / carved wood".ljust(80,b" "))
            fp.write(struct.pack("<I",len(fixed)+len(patch)))
            fp.write(fixed.tobytes())
            fp.write(patch.tobytes())
        saved = read_stl(candidate)
        assert saved[:len(fixed)].tobytes()==fixed.tobytes()
        assert saved[len(fixed):].tobytes()==patch.tobytes()
        mesh = indexed(saved)
        assert mesh.is_watertight and mesh.is_winding_consistent and mesh.is_volume
        assert mesh.body_count==1 and mesh.euler_number==source.euler_number==-4
        assert np.array_equal(mesh.bounds,source.bounds) and mesh.volume<source.volume
        depth = float(saved["v"][len(fixed):,:,2].max())
        assert .35<depth<.50 and abs(depth-args.grain_depth)<1e-6
        verify_intersections(mesh,len(fixed))
        candidate.replace(result)
    finally:
        candidate.unlink(missing_ok=True)
    return {"file":result.name,"seed":seed,"triangles_before":len(original),"triangles_after":len(saved),
            "unchanged_facets":len(fixed),"bounds_before_mm":source.bounds.tolist(),
            "bounds_after_mm":mesh.bounds.tolist(),"depth_mm":depth,"edge_target_xy_mm":EDGE,
            "active_edge_3d_p50_p95_max_mm":lengths,"watertight":True,"consistently_outward":True,
            "self_intersections":0,"protected_band_mm":GUARD}


if __name__=="__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--grain-depth",type=float,default=.43,help="Peak-to-valley relief in mm")
    parser.add_argument("--ring-scale",type=float,default=3.2,help="Growth ring spacing in mm")
    parser.add_argument("--fiber-freq",type=float,default=.84,help="Fibres per mm")
    args = parser.parse_args()
    if not (.35<args.grain_depth<.50 and args.ring_scale>=1.5 and 0<args.fiber_freq<=1.2):
        parser.error("Use 0.35 < depth < 0.50, ring scale >= 1.5, and 0 < fibre frequency <= 1.2")
    reports = []
    for side in ("L","R"):
        reports.append(run(side,args))
        print(json.dumps(reports[-1]),flush=True)
    (ROOT/"wood_displacement_report.json").write_text(
        json.dumps({"parameters":vars(args),"panels":reports},indent=2)+"\n",encoding="utf-8")
