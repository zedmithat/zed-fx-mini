"""Calibrate only new pairs. Check the final release with an independent pad setting."""
import argparse
import concurrent.futures as cf
import csv
import ctypes as ct
import os
from pathlib import Path

import numpy as np
from measure_levels import generate, pcm16, level, RATE, NAMES, renderer

names = NAMES + "GATE DUCK PLUK PHAS RESO CHOR RING VORT".split()
root = Path(__file__).resolve().parents[1]
build = root/"build-24"
evidence = root/"tests/evidence/v2-24"
settings = dict(main=(.5,.75,.5,.75), centre=(.5,.5,.5,.5), cross=(.25,.3,.75,.7),
                unseen=(.72,.62,.31,.43))


def render_task(job):
    setting, drums, i = job
    check = setting == "unseen"
    dll = build/("current.dll" if check else "raw.dll")
    fn = ct.CDLL(str(dll)).play_pair
    fn.argtypes = [ct.c_void_p]*2+[ct.c_uint,ct.c_int,ct.c_int]+[ct.c_float]*5+[ct.c_uint]*3
    fn.restype = ct.c_int
    xy = settings[setting]
    source = pcm16(generate(drums))
    bpm = 128
    if check:
        # Keep source transient rate and delay sync consistent at the new tempo.
        bpm = 137
        pos = np.arange(len(source))*bpm/128
        source = np.column_stack([np.interp(pos, np.arange(len(source)), ch,
                                 period=len(source)) for ch in source.T]).astype("<i2")
    def play(j):
        out = np.empty_like(source)
        if not fn(source.ctypes.data,out.ctypes.data,len(source),i,j,*xy,bpm,0,72000,91200):
            raise ValueError("Invalid render")
        return out
    solo = play(-1)
    ref = level(solo[2*RATE:])
    if check and i < 16 and (build/"stage6.dll").is_file():
        old = renderer(build/"stage6.dll")
        assert np.array_equal(solo, old(source,i,x=xy[0],y=xy[1],bpm=bpm)), names[i]
    rows = []
    for j, name in enumerate(names):
        if not check and max(i,j)<16:
            continue
        wet = play(j)
        peak = int(np.max(np.abs(wet.astype(np.int32))))
        assert 0 < peak <= 32112, (setting, drums, names[i],name,peak)
        val = level(wet[2*RATE:])
        rows.append((setting,names[i],name,round(val-ref,4),peak))
    return rows


def main(check):
    evidence.mkdir(exist_ok=True,parents=True)
    jobs = [(key,drums,i) for key in settings if (key=="unseen")==check
            for drums in [False,True] for i in range(24)]
    groups = {}
    with cf.ProcessPoolExecutor(max_workers=min(6,os.cpu_count() or 1)) as pool:
        for result in pool.map(render_task,jobs):
            for key,a,b,delta,peak in result:
                groups.setdefault((key,a,b),[]).append((delta,peak))
    assert len(groups) == (576 if check else 960)
    dest = evidence/("validation.csv" if check else "calibration.csv")
    with dest.open("w",newline="",encoding="ascii") as f:
        out = csv.writer(f)
        out.writerow(["setting","slot1","slot2","median_db","groove_delta_db","drums_delta_db","peak_pcm"])
        for key,values in groups.items():
            (g,pg),(d,pd) = values
            out.writerow([*key,round((g+d)/2,5),g,d,max(pg,pd)])
    print("PASS",len(groups),"settings x 2 inputs",dest)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--calibrate",action="store_true")
    main(not parser.parse_args().calibrate)
