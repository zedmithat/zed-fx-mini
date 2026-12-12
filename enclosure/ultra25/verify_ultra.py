"""Validate the delivered solids, print meshes, datum fit and connector shoulders."""
from pathlib import Path
import collections, itertools, json, struct
import sys
from build123d import import_step, Compound, GeomType
from build_ultra import *
from check_fit import intersect_volume
from scipy.spatial import ConvexHull
import numpy as np
from OCP.Bnd import Bnd_Box
from OCP.BRepBndLib import BRepBndLib
from OCP.STEPCAFControl import STEPCAFControl_Reader
from OCP.TCollection import TCollection_ExtendedString, TCollection_AsciiString
from OCP.TDataStd import TDataStd_Name
from OCP.TDF import TDF_Label
from OCP.TDocStd import TDocStd_Document
from OCP.XCAFDoc import XCAFDoc_DocumentTool
from OCP.collections import Sequence_TDF_Label

profiles=json.loads((OUT/'PortProfiles.json').read_text())
source=Path(sys.argv[1]) if len(sys.argv)>1 else Path.home()/'Downloads'/profiles['source']
if not source.is_file():
    raise FileNotFoundError(source)
doc=TDocStd_Document(TCollection_ExtendedString("XCAF"))
st=XCAFDoc_DocumentTool.ShapeTool_s(doc.Main())
reader=STEPCAFControl_Reader()
reader.SetColorMode(False)
reader.SetLayerMode(False)
reader.ReadFile(str(source))
if not reader.Transfer(doc):
    raise ValueError(f"Cannot read board assembly: {source}")
roots=Sequence_TDF_Label()
st.GetFreeShapes(roots)
seq=Sequence_TDF_Label()
st.GetComponents_s(roots.Value(1),seq)
assert seq.Length()>0, "Expected the original board assembly"
items={p.label:p for p in import_step(OUT/'Ultra25.step').children}
assert set(items)=={'top_shell','bottom_plate','side_cheek_L','side_cheek_R'}
def corner_arcs(part,x):
    return [e for e in part.edges() if e.geom_type==GeomType.CIRCLE
            and abs(e.radius-CORNER_RADIUS)<1e-5 and abs(e.arc_center.X-x)<1e-5]

for side,x in [('L',-HALF_SHELL),('R',HALF_SHELL)]:
    body_arcs=corner_arcs(items['top_shell'],x)
    cheek_arcs=corner_arcs(items['side_cheek_'+side],x)
    assert len(body_arcs)==len(cheek_arcs)==3
    for edge in body_arcs:
        mate=min(cheek_arcs,key=lambda a:(a.arc_center-edge.arc_center).length)
        assert abs(edge.length-mate.length)<1e-5
        assert all(edge.distance_to(mate.position_at(t))<1e-5 for t in (0,.25,.5,.75,1))
test_jig=world(import_step(OUT/'fit_test_jig.step'))
errors=[]
def compare(a,b,name):
    volume=intersect_volume(a,b)
    if volume>.001: errors.append((name,round(volume,4)))

for name,p in items.items():
    local=import_step(OUT/(name+'.step'))
    assert abs(p.volume-local.volume)<.04
    assert sum(s.volume for s in p.cut(local).solids())<.02
for (a,p),(b,q) in itertools.combinations(items.items(),2):compare(p,q,a+'/'+b)
for name in [*items,'fit_test_jig']:
    data=(OUT/(name+'.stl')).read_bytes()
    assert len(data)==84+50*struct.unpack_from('<I',data,80)[0]
    edges=collections.Counter()
    for t in struct.iter_unpack('<12fH',data[84:]):
        pts=[tuple(round(k,4) for k in t[n:n+3]) for n in (3,6,9)]
        assert len(set(pts))==3,(name,pts)
        edges.update(tuple(sorted((pts[n],pts[n-1]))) for n in range(3))
    assert set(edges.values())=={2},name

probes={}
for name,x in zip(['CN10','CN11'],AUDIO_X):
    probes[name]=world(cylinder((x,40.966,-10.8114),(0,1,0),5.5,36))
for name,x,y,z,w,h in [('RJ45',-15.84,41.66,-15.7,17,14),('USB_1',5.737,40.97,-9.7,13,8),
        ('USB_2',23.229,40.91,-9.7,13,8),('CN14',44.373,41.673,-10.25,13,8)]:
    probes[name]=world(block(x-w/2,y,z-h/2,w,36,h))
for (a,p),(b,q) in itertools.combinations(probes.items(),2):compare(p,q,a+'/'+b)
shell=items['top_shell']
fixing_paths={}
base_bounds=items['bottom_plate'].bounding_box()
base_rims=[e for e in items['bottom_plate'].edges() if e.geom_type==GeomType.CIRCLE
           and abs(e.radius-3.2)<1e-5 and abs(e.arc_center.Z)<1e-5]
assert len(base_rims)==4
for edge in base_rims:
    x,y,_=edge.arc_center
    edge_margin=min(x-base_bounds.min.X,base_bounds.max.X-x,
                    y-base_bounds.min.Y,base_bounds.max.Y-y)-edge.radius
    assert edge_margin>=8.099,(x,y,edge_margin)
    seat=[e for e in shell.edges() if e.geom_type==GeomType.CIRCLE and abs(e.radius-2.3)<1e-5
          and abs(e.arc_center.Z-3)<1e-5 and abs(e.arc_center.X-x)<1e-5 and abs(e.arc_center.Y-y)<1e-5]
    assert len(seat)==1,(x,y,'base insert')
for sign,side in [(-1,'L'),(1,'R')]:
    cheek=items['side_cheek_'+side]
    assert abs(cheek.bounding_box().size.X-CHEEK)<1e-5
    def rim_centers(body,radius,x):
        return [edge.arc_center for edge in body.edges() if edge.geom_type==GeomType.CIRCLE
                and abs(edge.radius-radius)<1e-5 and abs(edge.arc_center.X-x)<1e-5]
    rims=rim_centers(cheek,3.15,sign*73)
    pilots=rim_centers(shell,1.3,sign*HALF_SHELL)
    assert len(rims)==len(pilots)==3
    front=min(rims,key=lambda p:p.Y)
    upper=GLASS_Z+(front.Y*S+3.5-SIDE_INSET)/C
    assert abs(front.Y-FRONT-SIDE_INSET)<1e-4 and abs(front.Z-(upper+SIDE_INSET)/2)<1e-4
    for p in rims:
        roof=3.5+(GLASS_Z-p.Z)*C+p.Y*S
        rear_slope=PORT_PLANE-p.Y*C-(p.Z-GLASS_Z)*S
        margins=[p.Y-FRONT,REAR-p.Y,p.Z,roof,rear_slope]
        if p.Y>0:
            assert all(abs(d-SIDE_INSET)<1e-4 for d in sorted(margins)[:2])
        assert any(abs(q.Y-p.Y)<1e-4 and abs(q.Z-p.Z)<1e-4 for q in pilots)
    for y,z in SIDE_SCREWS:
        screw=cylinder((sign*73,y,z),(-sign,0,0),1.5,8)
        fixing_paths[f'{side} screw {y}/{z}']=screw
        compare(screw,cheek,f'{side} screw {y}/{z} clearance')
port_region=world(block(-58,39.65,-23.5,112,2.9,19))
trial=Compound(children=world(import_step(OUT/'rear_port_trial_1p2.step')).intersect(port_region).solids())
for wall in (shell,test_jig):
    section=Compound(children=wall.intersect(port_region).solids())
    assert sum(s.volume for s in section.cut(trial).solids())<.001
    assert sum(s.volume for s in trial.cut(section).solids())<.001
# Evaluate the original full-width shoulder at its original seating depth.
# Also check the boot if its wide shoulder starts at the revised pocket floor.
for n,p in probes.items():
    stop=world(block(-65, CABLE_POCKET_FLOOR,-30,130,50,40))
    for d,q in {**items,'jig':test_jig}.items():
        if n=='RJ45' or d not in ('top_shell','jig'):
            compare(p,q,n+'/'+d)
            continue
        overlap=intersect_volume(p,q)
        print('Flush boot overlap, mm3:',n,d,round(overlap,3))
        compare(Compound(children=p.intersect(stop).solids()),q,n+'/'+d+' shoulder outside floor')
# Insertion along +Y: accumulated forward profiles cover connector changes
# at and beyond each wall layer. At the first lift the PCB is retracted 5 mm.
walls=[shell,test_jig]
for i,port in profiles['ports'].items():
    contours=port['insertion_xz']
    for (a,b),profile in zip([(39.65,40.30),(40.30,40.85)],contours):
        wire=Wire.make_polygon([(x,a,z) for x,z in profile],close=True)
        swept=world(Solid.extrude(Face(wire),(0,b-a,0)))
        for k,wall in enumerate(walls):compare(swept,wall,f'port {i} / {k}')
    # The last section lies inside the larger boot recess.
    wire=Wire.make_polygon([(x,40.85,z) for x,z in contours[1]],close=True)
    for k,wall in enumerate(walls):compare(world(Solid.extrude(Face(wire),(0,1.71,0))),wall,f'pocket {i} / {k}')

groups={'PCB':np.array([[-65.001,65.001],[-40.001,40.001],[-8.3115,-6.0508]]),
        'LCD':np.array([[-53.001,53.001],[-34.001,34.001],[-6.0001,0]])}
members={}
candidates=0
for i in range(1,seq.Length()+1):
    placement=seq.Value(i);sh=st.GetShape_s(placement)
    ref=TDF_Label();st.GetReferredShape_s(placement,ref)
    attr=TDataStd_Name();ref.FindAttribute(TDataStd_Name.GetID_s(),attr)
    name=TCollection_AsciiString(attr.Get()).ToCString()
    bb=Bnd_Box();BRepBndLib.Add_s(sh,bb,False)
    lo,hi=bb.CornerMin(),bb.CornerMax()
    bounds=np.array([[lo.X()-255.05892,hi.X()-255.05892],[266.23804-hi.Y(),266.23804-lo.Y()],
                     [-8.3114-hi.Z(),-8.3114-lo.Z()]])
    if name not in ('Board','lcd'):
        key=tuple((bounds[:2].mean(axis=1)//12).astype(int))
        members.setdefault(key,[]).append((i,name,bounds.copy()))
        if key not in groups:groups[key]=bounds.copy()
        else:
            groups[key][:,0]=np.minimum(groups[key][:,0],bounds[:,0])
            groups[key][:,1]=np.maximum(groups[key][:,1],bounds[:,1])
    # Centres within this prism cannot reach a boss, wall, bezel or plug.
    (xl,xh),(yl,yh),(zl,zh)=bounds
    if xl>-53 and xh<53 and yl>-37 and yh<38 and zh<.4 and GLASS_Z+yl*S+zl*C>3.1:
        continue
    candidates+=1
    p=world(Compound(sh).translate((-255.05892,-266.23804,8.3114)).rotate(Axis.X,180))
    for n,q in {**items,**probes,**fixing_paths,'jig':test_jig}.items(): compare(p,q,f'{i} {name}/{n}')

# For the forward slide, the strip itself is checked above with connector
# profiles and below with the PCB outline. The remaining walls use grouped
# swept solids. Vertical loading is tested against the complete shell.
clear_region=world(block(-65.51,39.65,-24.7,131.02,5,19.4))
inner_shell=shell.cut(clear_region)
motions=[((-BOARD_RETRACTION-85*S,-85*C),(-BOARD_RETRACTION,0)),((-BOARD_RETRACTION,0),(0,0))]
def swept_box(bounds,start,end):
    (xl,xh),(yl,yh),(zl,zh)=bounds
    yz=np.array([(y+dy,z+dz) for y in [yl,yh] for z in [zl,zh] for dy,dz in [start,end]])
    yz=yz[ConvexHull(yz).vertices]
    wire=Wire.make_polygon([(xl,y,z) for y,z in yz],close=True)
    return world(Solid.extrude(Face(wire),(xh-xl,0,0)))

for name,bounds in groups.items():
    for i,(start,end) in enumerate(motions):
        target=shell if i==0 or name=='PCB' else inner_shell
        p=swept_box(bounds,start,end)
        if name in members and intersect_volume(p,target)>.001:
            for index,label,box_bounds in members[name]:
                if intersect_volume(swept_box(box_bounds,start,end),target)<=.001:
                    continue
                # A jack's round nose is narrower than its rectangular body.
                # Clip its STEP solid before bounding each millimetre of travel profile.
                piece=Compound(st.GetShape_s(seq.Value(index))).translate(
                    (-255.05892,-266.23804,8.3114)).rotate(Axis.X,180)
                for station in range(int(np.floor(box_bounds[1,0])),int(np.ceil(box_bounds[1,1]))):
                    slab=piece.intersect(block(-75,station,-30,150,1,35))
                    if slab and slab.solids():
                        bb=Compound(children=list(slab.solids())).bounding_box()
                        section_bounds=np.array([tuple(bb.min),tuple(bb.max)]).T
                        compare(swept_box(section_bounds,start,end),target,f'mount {label} at {station}')
        else:
            compare(p,target,f'mount {name} {i}')
print('STEP placements',seq.Length(),'narrow phase',candidates,'swept groups',len(groups),flush=True)
print('W/D/H',tuple(round(v,3) for v in Compound(children=list(items.values())).bounding_box().size))
print('Intersections over 0.001 mm3',errors,flush=True)
assert not errors

