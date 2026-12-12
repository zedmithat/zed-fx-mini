"""ZED FX MINI, 25 degree wedge, board reference MB1191B-V14, millimetres."""
from math import cos, radians, tan
from contextlib import chdir
import json
from pathlib import Path
from build123d import Axis, Color, Compound, Face, GeomType, Plane, Solid, Wire, export_step, export_stl

OUT = Path(__file__).resolve().parent/'native'
ANGLE = 25
DEPTH = 110
FRONT_HEIGHT = 28
BOARD_Y = 6
SLOPE = tan(radians(ANGLE))
COSINE = cos(radians(ANGLE))
VIEW_CENTER = (-.25, -2.65)
VIEW_SIZE = (95.04, 53.86)
SEATS = [(x,y) for x in (-61.00019,61.00019) for y in (-36.00019,36.00019)]
SEAT_HEIGHT = -6.0508
def top(y):
    return FRONT_HEIGHT+(y+DEPTH/2)*SLOPE

def world(shape):
    return shape.rotate(Axis.X,ANGLE).translate((0, BOARD_Y, top(BOARD_Y)-3.5/COSINE))

def block(x,y,z,w,d,h):
    return Solid.make_box(w,d,h,Plane(origin=(x,y,z)))

def cylinder(point,direction,radius,length):
    return Solid.make_cylinder(radius,length,Plane(origin=point,z_dir=direction))

def wedge(left,right,front,rear,bottom,offset=0):
    loop=[(left,front,bottom),(left,rear,bottom),(left,rear,top(rear)+offset),
          (left,front,top(front)+offset)]
    return Solid.extrude(Face(Wire.make_polygon(loop,close=True)),(right-left,0,0))

def top_edges(s):
    return [e for e in s.edges() if e.bounding_box().size.X>100
            and e.center().Z>20]

def outline(z, width, height):
    x,y=VIEW_CENTER
    return Wire.make_polygon([(x+i*width/2,y+j*height/2,z)
                              for i,j in [(-1,-1),(1,-1),(1,1),(-1,1)]],close=True)

def bezel(zlo,zhi):
    w,h=VIEW_SIZE
    return Solid.make_loft([outline(zlo-.1,w,h),outline(zlo,w,h),
                            outline(zhi+.1,w+2*(zhi+.1-zlo),h+2*(zhi+.1-zlo))],ruled=True)

def make_jig():
    # The thin frame registers to the PCB holes with four feet at glass height.
    x,y=VIEW_CENTER
    frame=block(x-52,y-31,.5,104,62,2).cut(bezel(.5,2.5))
    for sx,sy in SEATS:
        sign_x=1 if sx>0 else -1
        sign_y=1 if sy>0 else -1
        a=(x+50.5*sign_x,y+29.5*sign_y)
        dx,dy=sx-a[0],sy-a[1]
        length=(dx*dx+dy*dy)**.5
        nx,ny=-dy/length*2,dx/length*2
        rail=Face(Wire.make_polygon([(a[0]+nx,a[1]+ny,.5),(sx+nx,sy+ny,.5),
                 (sx-nx,sy-ny,.5),(a[0]-nx,a[1]-ny,.5)],close=True))
        frame=frame.fuse(Solid.extrude(rail,(0,0,2)),
                         cylinder((sx,sy,SEAT_HEIGHT),(0,0,1),3.7,2.5-SEAT_HEIGHT))
        frame=frame.cut(cylinder((sx,sy,SEAT_HEIGHT-.1),(0,0,1),1.65,10))
    return frame

def make_parts(drill=True):
    outer=wedge(-71,71,-55,55,3)
    outer=outer.fillet(3,top_edges(outer))
    shell=outer.cut(wedge(-68,68,-52,52,-1,-3/COSINE),world(bezel(.5,3.5)))
    for side in (-1,1):
        for y in (-25,25):
            shell=shell.fuse(world(block(65.5 if side>0 else -68,y-2,-8.35,2.5,4,9)))
    for x,y in SEATS:
        post=cylinder((x,y,SEAT_HEIGHT),(0,0,1),4.2,7)
        post=post.cut(cylinder((x,y,SEAT_HEIGHT-.1),(0,0,1),2.3,5.3))
        shell=shell.fuse(world(post))
    base=block(-70.8,-54.8,0,141.6,109.6,3)
    for x in (-64,64):
        for y in (-47.5,47.5):
            shell=shell.fuse(cylinder((x,y,3),(0,0,1),5.5,10))
            shell=shell.cut(cylinder((x,y,2.9),(0,0,1),2.3,6.6))
            base=base.cut(cylinder((x,y,-.1),(0,0,1),1.7,3.3),
                          Solid.make_cone(3.2,1.65,1.55,Plane(origin=(x,y,0))))
    for x in (-52,52):
        for y in (-46,46):
            base=base.cut(cylinder((x,y,-.05),(0,0,1),5.25,1.55))
    parts={}
    for side,tag in [(-1,'L'),(1,'R')]:
        x=side*75
        cheek=wedge(-75 if side<0 else 71,-71 if side<0 else 75,-55,55,0)
        cheek=cheek.fillet(3,[e for e in cheek.edges() if abs(e.center().X-x)<.001])
        for y in (-31,31):
            axis=(-side,0,0)
            shell=shell.fuse(cylinder((side*71,y,14),axis,4.4,5.5))
            shell=shell.cut(cylinder((side*71.1,y,14),axis,1.3,5.1))
            cheek=cheek.cut(cylinder((x+.1*side,y,14),axis,1.65,4.3),
                      Solid.make_cone(3.15,1.65,1.5,Plane(origin=(x,y,14),z_dir=axis)))
        parts['side_cheek_'+tag]=cheek
    # A removable insert lets the PCB slide onto the four posts first.
    opening=block(-67.4,39.1,-27.9,134.8,40,24.6)
    rim=block(-70,37.6,-29.4,140,30,27.6)
    rim=rim.cut(block(-64.5,37,-26.2,129,32,21.4),opening)
    pcb_relief=block(-65.5,36,-8.82,131,4.5,3.28)
    rim=rim.cut(pcb_relief)
    panel=block(-67.2,39.1,-27.7,134.4,1.75,24.2).cut(pcb_relief)
    profiles=json.loads((OUT.parents[1]/'c03'/'port_contours.json').read_text())
    for i,(back,front) in enumerate(profiles):
        if i<2:
            if drill:
                panel=panel.cut(cylinder(([-51.204,-40.004][i],39,-10.8114),(0,1,0),2.7,2.1))
            continue
        spans=[(front,39.0,41.0)] if front==back else [(back,39.0,40.31),(front,40.30,41.0)]
        for contour,y0,y1 in spans:
            wire=Wire.make_polygon([(x,y0,z) for x,z in contour],close=True)
            panel=panel.cut(Solid.extrude(Face(wire),(0,y1-y0,0)))
    for x in (-64,64):
        rim=rim.fuse(cylinder((x,32.6,-17),(0,1,0),3.6,6.5))
        rim=rim.cut(cylinder((x,32.75,-17),(0,1,0),1.3,6.45))
        panel=panel.cut(cylinder((x,39,-17),(0,1,0),1.65,2))
    shell=shell.cut(world(opening)).fuse(*world(rim).intersect(outer).solids())
    parts['port_insert']=world(panel)
    return {'top_shell':shell,'bottom_plate':base,**parts}

def output_print(name,s):
    if name=='top_shell':
        s=s.rotate(Axis.X,180-ANGLE)
    elif name.startswith('side_cheek'):
        s=s.rotate(Axis.Y,90 if name.endswith('L') else -90)
    elif name=='fit_test_jig':
        s=s.rotate(Axis.X,180)
    elif name=='port_insert':
        s=s.rotate(Axis.X,-90-ANGLE)
    low=s.bounding_box().min
    with chdir(OUT):
        assert export_stl(s.translate((-low.X,-low.Y,-low.Z)),name+'.stl',
                          tolerance=.035,angular_tolerance=.09)

def assembly(parts):
    for name,s in parts.items():
        assert s.is_valid and len(s.solids())==1,name
        s.label=name
        s.color=Color('#777a7f' if 'cheek' in name else '#282a2e')
    return Compound(label='ZED FX MINI 150', children=list(parts.values()))

if __name__=='__main__':
    OUT.mkdir(exist_ok=True)
    stock=make_parts(False)
    export_step(assembly(stock),str(OUT/'rear_panel_blank.step'))
    parts=make_parts()
    export_step(assembly(parts),str(OUT/'wedge_assembly.step'))
    for name,s in {**parts,'fit_test_jig':make_jig()}.items():
        assert s.is_valid and len(s.solids())==1,name
        export_step(s,str(OUT/(name+'.step')))
        output_print(name,s)

