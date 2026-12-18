"""Run from the V2 project root. The board is never contacted."""
import concurrent.futures as cf
import csv
import ctypes as ct
from pathlib import Path
import sys
import numpy as np
sys.path.insert(0,'tests')
from measure_levels import generate, load_fixture, pcm16, db, level, renderer, RATE, NAMES

D=Path('build-series').resolve()
u=ct.c_uint
v=ct.c_void_p
fn=ct.CDLL(str(D/'current.dll')).play_pair
fn.argtypes=[v,v,u,ct.c_int,ct.c_int]+[ct.c_float]*5+[u]*3
fn.restype=ct.c_int
old=renderer(D/"previous.dll")
new=renderer(D/"current.dll")
before=ct.CDLL(str(D/"previous.dll")).play_pair
before.argtypes=fn.argtypes
before.restype=fn.restype
controls={'main':(.5,.75,.5,.75),'centre':(.5,.5,.5,.5),'cross':(.25,.3,.75,.7)}

def play(src,a,b,bpm,xy,live=False,processor=fn):
    result=np.empty_like(src)
    if not processor(src.ctypes.data,result.ctypes.data,len(src),a,b,*xy,bpm,
              3*RATE if live else 0, int(1.5*RATE),int((3.5 if live else 1.9)*RATE)):
        raise ValueError("render failed")
    return result

def short_power(pcm):
    # Rolling stereo power in 12 ms windows at a 1 ms stride.
    blocks=pcm.reshape(-1,96).astype(float)
    cumulative=np.r_[0,(blocks*blocks).sum(axis=1).cumsum()]
    return 10*np.log10(1+(cumulative[12:]-cumulative[:-12])/1152)

def gap_check():
    # Continuous input isolates startup gaps from natural rests in the track.
    src=np.random.default_rng(125).integers(-5500,5501,size=(5*RATE,2),dtype=np.int16)
    start=3*RATE
    rows=[]
    for i,a in enumerate(NAMES):
        solo=play(src,i,-1,128,controls['main'],True)
        envelope=short_power(solo[start:])
        for j,b in enumerate(NAMES):
            pair=play(src,i,j,128,controls['main'],True)
            assert np.array_equal(solo[:start],pair[:start])
            onset=np.flatnonzero(pair[start+576:].any(axis=1))
            gap=int(onset[0]) if len(onset) else -1
            ref=db(np.sqrt(np.mean(solo[start+576:start+576+gap].astype(float)**2))/32768) if gap>0 else None
            if i==5 and j==0:
                assert np.array_equal(pair[:start+22500],solo[:start+22500])
            previous=play(src,i,j,128,controls['main'],True,before)
            assert np.array_equal(previous[:start],solo[:start])
            p,q=[short_power(data[start:])-envelope for data in (previous,pair)]
            def silent(data):
                ix=np.flatnonzero(data[start:].any(axis=1))
                return int(np.diff(np.r_[-1,ix,len(src)-start]).max()-1)
            rows.append((a,b,gap,round(gap/48,3),round(ref,2) if ref is not None else '',
                         silent(previous),silent(pair),round(p.min(),2),round(q.min(),2),int(q.argmin())))
    write("gaps",("slot1","slot2","silent_frames_after_ramp","gap_ms","solo_during_gap_dbfs",
                  "old_longest_zero_frames","new_longest_zero_frames","old_min_db","new_min_db","new_min_at_ms"),rows)
    assert all(0<=r[3]<1 for r in rows)
    assert all(r[6]<48 for r in rows)
    print("Switches",len(rows),"gap >= 20ms",sum(r[3]>=20 for r in rows),flush=True)

def task(args):
    kind,name,offset=args
    bpm=137 if kind=='unseen' else (123.5 if name=='track1' else 128)
    song=generate(name=='drums') if name in ('groove','drums') else load_fixture(Path('../build-host/auto-track-'+name[-1]+'.wav'))
    src=pcm16(song[(round(offset*RATE)+np.arange(10*RATE))%len(song)])
    xy=(.72,.62,.31,.43) if kind=='unseen' else controls[kind]
    rows=[]
    for i,a in enumerate(NAMES):
        solo=play(src,i,-1,bpm,xy)
        assert np.array_equal(solo,old(src,i,x=xy[0],y=xy[1],bpm=bpm)), a
        args=dict(x=xy[2],y=xy[3],bpm=bpm,trigger=1.9)
        assert np.array_equal(new(src,-1,i,**args),old(src,-1,i,**args)), a
        ref=level(solo[2*RATE:])
        for j,b in enumerate(NAMES):
            wet=play(src,i,j,bpm,xy)
            value=level(wet[2*RATE:])
            if kind=='main' and (i,j)==(5,0):
                assert np.array_equal(wet,old(src,i,j,x=.5,y=.75,bpm=bpm))
            peak=int(abs(wet[2*RATE:].astype(np.int32)).max())
            assert peak<=32112
            rows.append((kind,name,offset,a,b,round(ref,4),round(value,4),round(value-ref,4),round(db(peak/32768),3)))
    return rows

def write(name,headers,rows):
    with (D/(name+'.csv')).open('w',newline='') as f:
        out=csv.writer(f)
        out.writerow(headers)
        out.writerows(rows)

if __name__=='__main__':
    music=all(Path(f'../build-host/auto-track-{i}.wav').exists() for i in (1,2))
    sources=['groove','drums']+(['track1','track2'] if music else [])
    print("Input fixtures",sources,flush=True)
    with cf.ProcessPoolExecutor(max_workers=8) as pool:
        gaps=pool.submit(gap_check)
        for key in sys.argv[1:] or [*controls,'unseen']:
            cases=[(key,name,off) for name in sources for off in ((3.77,6.15) if key=='unseen' else (0,8.3))]
            rows=[r for result in pool.map(task,cases) for r in result]
            if key=='main' and music:
                with open('tests/evidence/v2-delays/series-levels.csv') as f:
                    check=list(csv.DictReader(f))
                values=[r[7] for r in rows if r[3:5]==('DD-7','TAPE')]
                assert np.allclose(values,[float(r['after_vs_dd7_db']) for r in check],atol=.0006),values
            write(key,("pad","source","offset_s","slot1","slot2","solo_db","series_db","delta_db","peak_dbfs"),rows)
            print("Done",key,len(rows),flush=True)
        gaps.result()
