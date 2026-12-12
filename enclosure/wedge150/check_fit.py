"""Check the release solids and installation envelopes in assembly coordinates."""
import collections
import itertools
import struct
from functools import lru_cache
from build123d import import_step
from build_wedge import *

@lru_cache(maxsize=64)
def bounds(shape):
    return shape.bounding_box()

def intersect_volume(a,b):
    ba,bb=bounds(a),bounds(b)
    if any(min(u,v)-max(p,q)<1e-6 for u,v,p,q in zip(ba.max,bb.max,ba.min,bb.min)):
        return 0.
    overlap=a.intersect(b)
    return sum(s.volume for s in overlap.solids()) if overlap else 0.

def check_pair(a,b,name):
    v=intersect_volume(a,b)
    if v>.001:
        errors.append((name,round(v,4)))

def envelopes():
    extras={}
    for name,x in [('CN11',-40.004),('CN10',-51.204)]:
        extras[name]=world(cylinder((x,40.967,-10.8114),(0,1,0),5.5,30))
    for name,x,y,z,w,h in [('RJ45',-15.84,41.67,-15.7,17,14),
                            ('USB_FS',5.737,40.97,-9.7,12,7),
                            ('USB_HS',23.229,40.91,-9.7,12,7),
                            ('STLINK',44.373,41.68,-10.25,13,8)]:
        extras[name]=world(block(x-w/2,y,z-h/2,w,30,h))
    return extras

if __name__=='__main__':
    errors=[]
    assembly_shape=import_step(OUT/'scanruler_assembly.step')
    parts={p.label:p for p in assembly_shape.children}
    print('Release bodies',list(parts),flush=True)
    assert set(parts)=={'top_shell','bottom_plate','side_cheek_L','side_cheek_R','port_insert'}
    for n,p in parts.items():
        other=import_step(OUT/(n+'.step'))
        # Independent native holes and the parametric print master must agree.
        assert abs(p.volume-other.volume)<.05
        delta=p.cut(other)
        assert sum(s.volume for s in delta.solids())<.02
    for (a,u),(b,v) in itertools.combinations(parts.items(),2):
        check_pair(u,v,a+' / '+b)
    for name in [*parts,'fit_test_jig']:
        file=OUT/(name+'.stl')
        data=file.read_bytes()
        edges=collections.Counter()
        for t in struct.iter_unpack('<12fH',data[84:]):
            pts=[tuple(round(k,4) for k in t[i:i+3]) for i in (3,6,9)]
            assert len(set(pts))==3,file.name
            for i in range(3):
                edges[tuple(sorted((pts[i],pts[i-1])))]+=1
        assert set(edges.values())=={2},file.name
    probes=envelopes()
    for n,p in probes.items():
        for k,q in parts.items(): check_pair(p,q,n+' / '+k)
    for (a,p),(b,q) in itertools.combinations(probes.items(),2): check_pair(p,q,a+' / '+b)
    source=import_step(Path.home()/'Downloads'/'MB1191B-V14 v3.step')
    checked=0
    for idx,component in enumerate(source.children):
        flat=component.translate((-255.05892,-266.23804,8.3114)).rotate(Axis.X,180)
        native=flat.bounding_box()
        p=world(flat)
        bb=p.bounding_box()
        # In this interior prism, only the four LCD-facing standoffs project
        # toward the PCB. Rear component boxes are tested independently below.
        inside=(bb.min.X>-63.8 and bb.max.X<63.8 and bb.min.Y>-51 and bb.max.Y<51
                and native.max.Y<32.5
                and bb.min.Z>13.1 and native.max.Z<.49
                and (native.max.Z<SEAT_HEIGHT-.001 or (native.min.X>-56 and native.max.X<56)))
        if not inside:
            checked+=1
            for n,q in parts.items(): check_pair(p,q,f'{idx} {component.label} / {n}')
        for n,q in probes.items(): check_pair(p,q,f'{idx} {component.label} / {n}')
    print('Board placements:',len(source.children),'case narrow-phase candidates:',checked)
    print('Assembly dimensions',tuple(round(v,3) for v in assembly_shape.bounding_box().size))
    print('Interference greater than 0.001 cubic mm:',errors,flush=True)
    assert not errors

