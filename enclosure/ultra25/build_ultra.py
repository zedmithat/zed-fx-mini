"""Compact housing, PCB datum in mm. +Y faces the PCB connectors."""
from contextlib import chdir
from math import sin, cos, tan, radians
import json
import struct
from pathlib import Path
import sys
from build123d import Axis, Color, Compound, Face, Plane, Solid, Wire, export_step, export_stl

OUT=Path(__file__).resolve().parent
sys.path.insert(0,str(OUT.parent/'wedge150'))
from build_wedge import bezel, block, cylinder, make_jig as basic_jig, SEATS, SEAT_HEIGHT

ANGLE=25
S,C=sin(radians(ANGLE)),cos(radians(ANGLE))
GLASS_Z=41
FRONT,REAR=-52.8,52.8
WALL=2.9
PORT_PLANE=42.55
CABLE_POCKET_FLOOR=41.70
HALF_SHELL=69.5
CHEEK=3.5
CORNER_RADIUS=3.0
PROFILES=json.loads((OUT.parent/'c03'/'port_contours.json').read_text())
AUDIO_X=(-51.20411,-40.00411)
BASE_SCREW_X=58
BASE_SCREW_Y=(-41.3,41.3)
BOARD_RETRACTION=3.5
SIDE_INSET=7.5
# Centre the single front fixing between the previous inset corner positions.
FRONT_FIXING_Y=FRONT+SIDE_INSET
FRONT_FIXING_Z=(SIDE_INSET+GLASS_Z+(FRONT_FIXING_Y*S+3.5-SIDE_INSET)/C)/2
UPPER_REAR_Y=(PORT_PLANE-SIDE_INSET)*C-(3.5-SIDE_INSET)*S
SIDE_SCREWS=((FRONT_FIXING_Y,FRONT_FIXING_Z),(REAR-SIDE_INSET,SIDE_INSET),
             (UPPER_REAR_Y,GLASS_Z+(UPPER_REAR_Y*S+3.5-SIDE_INSET)/C))

def world(shape):
    return shape.rotate(Axis.X,ANGLE).translate((0,0,GLASS_Z))

def section(x0,x1,bottom,inset=0):
    front,rear=FRONT+inset,REAR-inset
    port=PORT_PLANE-inset
    roof=.5 if inset else 3.5
    crest=(port*C-roof*S, GLASS_Z+port*S+roof*C)
    yz=[(front,bottom),(rear,bottom),(rear,GLASS_Z+(port-rear*C)/S),
        crest,(front,GLASS_Z+front*S/C+roof/C)]
    wire=Wire.make_polygon([(x0,y,z) for y,z in yz],close=True)
    return Solid.extrude(Face(wire),(x1-x0,0,0))

def rounded_section(x0,x1,bottom,outer_side=None):
    shape=section(x0,x1,bottom)
    # Run the same three profile arcs through both sides of each parting line.
    edges=[e for e in shape.edges().filter_by(Axis.X) if e.center().Z>bottom+.01]
    if outer_side is not None:
        edges.extend(e for e in shape.edges()
                     if abs(e.bounding_box().min.X-outer_side)<.001
                     and abs(e.bounding_box().max.X-outer_side)<.001)
    return shape.fillet(CORNER_RADIUS,edges)

def slot(x,y,z,w,h,length,r):
    b=block(x-w/2,y,z-h/2,w,length,h)
    return b.fillet(r,b.edges().filter_by(Axis.Y))

def ports(shape, bore=True, cable_pocket_floor=CABLE_POCKET_FLOOR):
    # The PCB edge relief ends at Y=40.50 in the jack and USB pocket areas.
    shape=shape.cut(block(-65.5,39.5,-8.82,131,1,3.28))
    shape=shape.cut(slot(sum(AUDIO_X)/2,cable_pocket_floor,-10.8114,22.85,11.65,5,5.8))
    for i,(back,front) in enumerate(PROFILES):
        if i<2:
            if bore:
                shape=shape.cut(cylinder((AUDIO_X[i],39.55,-10.8114),(0,1,0),2.7,
                                         cable_pocket_floor-39.55+.2))
            continue
        spans=[(front,39.55,43)] if back==front else [(back,39.55,40.31),(front,40.3,43)]
        for polygon,low,high in spans:
            wire=Wire.make_polygon([(x,low,z) for x,z in polygon],close=True)
            shape=shape.cut(Solid.extrude(Face(wire),(0,high-low,0)))
        x,z,w,h=[(-15.84,-15.7,19,16),(5.737,-9.7,14,9),
                 (23.229,-9.7,14,9),(44.373,-10.25,14,9)][i-2]
        shape=shape.cut(slot(x,40.85 if i==2 else cable_pocket_floor,z,w,h,5,.85))
    return shape

def parts(bore=True):
    stock=rounded_section(-HALF_SHELL,HALF_SHELL,3)
    cavity=section(-HALF_SHELL+WALL,HALF_SHELL-WALL,-1,WALL)
    # Keep 0.5 mm normal clearance above the glass at the bezel datum.
    shell=stock.cut(cavity,world(bezel(.5,3.5)))
    # Make the functional openings in board coordinates, then rotate back.
    shell=world(ports(shell.translate((0,0,-GLASS_Z)).rotate(Axis.X,-ANGLE),bore))
    for x,y in SEATS:
        post=cylinder((x,y,SEAT_HEIGHT),(0,0,1),4.2,7.1)
        shell=shell.fuse(world(post.cut(cylinder((x,y,SEAT_HEIGHT-.1),(0,0,1),2.3,5.3))))
    for side in (-1,1):
        for y in (-24,24):
            shell=shell.fuse(world(block(65.5 if side>0 else -67.1,y-2,-8.35,1.6,4,9.1)))
    base=block(-69.3,FRONT+.2,0,138.6,REAR-FRONT-.4,3)
    for x in (-BASE_SCREW_X,BASE_SCREW_X):
        for y in BASE_SCREW_Y:
            # Each boss joins the nearest end wall with a straight, solid web.
            anchor=FRONT+WALL-.4 if y<0 else REAR-WALL+.4
            web=block(x-4,min(y,anchor),3,8,abs(anchor-y),8.5)
            boss=cylinder((x,y,3),(0,0,1),4,8.5).fuse(web)
            shell=shell.fuse(boss).cut(cylinder((x,y,2.9),(0,0,1),2.3,6.6))
            base=base.cut(cylinder((x,y,-.1),(0,0,1),1.7,3.3),
                          Solid.make_cone(3.2,1.65,1.55,Plane(origin=(x,y,0))))
    for x in (-46,46):
        for y in (-38.5,42):
            base=base.cut(cylinder((x,y,-.05),(0,0,1),5.25,1.55))
    result={}
    for sign,tag in [(-1,'L'),(1,'R')]:
        x=sign*(HALF_SHELL+CHEEK)
        cheek=rounded_section(min(x,sign*HALF_SHELL),max(x,sign*HALF_SHELL),0,x)
        for y,z in SIDE_SCREWS:
            axis=(-sign,0,0)
            shell=shell.fuse(cylinder((sign*HALF_SHELL,y,z),axis,4,4))
            shell=shell.cut(cylinder((sign*(HALF_SHELL+.1),y,z),axis,1.3,4.2))
            cheek=cheek.cut(cylinder((x+.1*sign,y,z),axis,1.65,4),
                      Solid.make_cone(3.15,1.65,1.5,Plane(origin=(x,y,z),z_dir=axis)))
        result['side_cheek_'+tag]=cheek
    return {'top_shell':shell,'bottom_plate':base,**result}

def jig():
    strip=ports(block(-64,39.65,-24.6,128,2.9,27.1))
    frame=basic_jig()
    for x,y in SEATS:
        if y>0:
            frame=frame.fuse(block(x-2,y+2,.5,4,4,2))
    return frame.fuse(strip)

def print_part(name,shape,tolerance=.03,angular_tolerance=.09):
    if name=='top_shell':
        shape=shape.rotate(Axis.X,180-ANGLE)
    elif name.startswith('side_cheek'):
        shape=shape.rotate(Axis.Y,-90 if name.endswith('L') else 90)
    elif name=='fit_test_jig':
        shape=shape.rotate(Axis.X,180)
    low=shape.bounding_box().min
    with chdir(OUT):
        assert export_stl(shape.translate((-low.X,-low.Y,-low.Z)),name+'.stl',
                          tolerance=tolerance,angular_tolerance=angular_tolerance)
        if name.startswith('side_cheek'):
            # OCCT writes a collapsed facet at each spherical fillet pole.
            path=Path(name+'.stl')
            data=path.read_bytes()
            facet=struct.Struct('<12fH')
            kept=[]
            for pos in range(84,len(data),facet.size):
                t=facet.unpack_from(data,pos)
                if len({t[3:6],t[6:9],t[9:12]})==3:
                    kept.append(data[pos:pos+facet.size])
            path.write_bytes(data[:80]+struct.pack('<I',len(kept))+b''.join(kept))

def assembly(items):
    for name,s in items.items():
        assert s.is_valid and len(s.solids())==1,name
        s.label=name
        s.color=Color('#777a7f' if 'cheek' in name else '#282a2e')
    return Compound(label='ZED FX MINI Ultra',children=list(items.values()))

if __name__=='__main__':
    export_step(assembly(parts(False)),str(OUT/'housing_stock.step'))
    items=parts()
    assembly(items)
    for name,s in {**items,'fit_test_jig':jig()}.items():
        assert s.is_valid and len(s.solids())==1,name
        export_step(s,str(OUT/(name+'.step')))
        print_part(name,s)

