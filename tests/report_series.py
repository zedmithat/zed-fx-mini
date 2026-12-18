"""Summarize the four listening grids. Never export source recordings."""
import csv
from pathlib import Path
import wave

import numpy as np
from audit_series import D, NAMES, RATE, before, controls, fn, generate, pcm16, play, write


def load(path):
    with path.open(encoding="utf-8-sig", newline="") as handle:
        return list(csv.DictReader(handle))


def compare():
    ref=load(Path("tests/evidence/v2-series/calibration.csv"))
    prior={(r["setting"],r["slot1"],r["slot2"]):float(r["median_db"]) for r in ref}
    overview=[]
    cases=[]
    for kind in [*controls,"unseen"]:
        data=load(D/(kind+".csv"))
        keys=[(a,b) for a in NAMES for b in NAMES]
        assert len(data) in (1024,2048)
        assert [(r["slot1"],r["slot2"]) for r in data]==keys*(len(data)//256)
        delta=np.array([float(r["delta_db"]) for r in data]).reshape(-1,256)
        mid=np.median(delta,axis=0)
        compare_old=len(data)==2048 and kind!="unseen"
        previous=[prior[kind,a,b] if compare_old else "" for a,b in keys]
        for j,(a,b) in enumerate(keys):
            cases.append((kind,a,b,previous[j],round(mid[j],4),delta[:,j].min(),delta[:,j].max(),
                          int(np.sum(abs(delta[:,j])<=3))))
        overview.append((kind,len(data),int(np.sum(np.abs(previous)<=3)) if compare_old else "",
                         *(int(np.sum(abs(mid)<=v)) for v in (1,2,3)),int(np.sum(abs(delta)<=3)),
                         *(round(t,3) for t in np.percentile(abs(delta),[50,95,100])),
                         max(float(r["peak_dbfs"]) for r in data)))
        print(overview[-1])
    write("results",("pad","slot1","slot2","previous_median_db","median_db","min_db","max_db","within_3db"),cases)
    write("overview",("pad","renders","previous_pairs_within_3db","pairs_within_1db","pairs_within_2db",
                      "pairs_within_3db","renders_within_3db","median_abs_db","p95_abs_db","max_abs_db","peak_dbfs"),overview)
    gaps=load(D/"gaps.csv")
    assert len(gaps)==256
    for key in ("old","new"):
        longest=np.array([int(row[key+"_longest_zero_frames"]) for row in gaps])
        print(key,"gaps >=20 ms:",sum(longest>=960),"longest:",longest.max(),"frames")
    print("Solo PCM comparisons:",sum(r[1] for r in overview)//8)


def demo():
    # Identical synthetic stereo input, no private tracks, no per-file normalization.
    music=generate()
    src=pcm16(music[np.arange(8*RATE)%len(music)])
    folder=D/"demo"
    folder.mkdir(exist_ok=True)
    for i,j in [(5,4),(0,5),(6,7)]:
        for label,render in [("before",before),("after",fn)]:
            track=play(src,i,j,128,controls["main"],True,render)
            track[-960:]=np.rint(track[-960:]*np.linspace(1,0,960)[:,None])
            name=f"{NAMES[i]}-{NAMES[j]}-{label}.wav"
            with wave.open(str(folder/name),"wb") as output:
                output.setparams((2,2,RATE,0,"NONE","NONE"))
                output.writeframes(track.astype("<i2").tobytes())


if __name__=="__main__":
    compare()
    demo()
