"""Export the original 128 BPM groove through the before and after Club engines."""
import argparse
import wave
from pathlib import Path

import numpy as np
from measure_levels import NAMES, RATE, generate, pcm16, renderer, db

parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument("baseline",type=Path)
parser.add_argument("balanced",type=Path)
parser.add_argument("folder",type=Path)
args=parser.parse_args()
args.folder.mkdir(exist_ok=True,parents=True)
src=pcm16(np.tile(generate(),(2,1)))
frames=180000
fade=np.linspace(0,1,480)[:,None]
selected=["COMB","BLKH","TAPE","SPRG"]


def save(name,pcm):
    with wave.open(str(args.folder/name),"wb") as wav:
        wav.setparams((2,2,RATE,0,"NONE","not compressed"))
        wav.writeframes(pcm.astype("<i2").tobytes())


def clip(pcm):
    part=pcm[360000:360000+frames].astype(float)
    part[:480]*=fade
    part[-480:]*=fade[::-1]
    return np.rint(part).astype("<i2")


save("groove.wav",clip(src))
for label, path in (("before",args.baseline),("balanced",args.balanced)):
    render=renderer(path)
    returns={}
    for i,fx in enumerate(NAMES):
        # Capture near a chord. Keep original gain and channel relationship.
        wet=render(src,i,trigger=1.933)
        returns[fx]=clip(wet)
        if not np.any(returns[fx]) or np.max(np.abs(returns[fx]))>32112:
            raise RuntimeError(f"Check {label} {fx}")
    save(label+".wav",np.concatenate([returns[n] for n in selected]))
    save(label+"-all.wav",np.concatenate(list(returns.values())))
    print(label, {k:round(db(v.astype(float).std()/32768),2) for k,v in returns.items()})
