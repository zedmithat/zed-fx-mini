"""Compare stereo wet returns using the Club DSP and a fixed spectral weighting."""
import argparse
import csv
import ctypes as ct
from functools import lru_cache
import hashlib
import json
from pathlib import Path
import wave

import numpy as np

RATE = 48000
NAMES = "TAPE SPIR ROLL PLAT REVR DD-7 BLKH SHIM COMB FRZE FSHF TERA SPRG CRYS PONG MPTC".split()
POINTS = [(0.5, 0.5), (0.25, 0.30), (0.75, 0.70), (0.20, 0.80), (0.80, 0.20)]


def generate(beat_only=False):
    """Original four-bar 128 BPM loop. Do not distribute private calibration tracks."""
    rng = np.random.default_rng(7843)
    step = 5625
    pcm = np.zeros((64*step, 2))
    def add(start, sample, pan=0):
        ix = (start + np.arange(len(sample))) % len(pcm)
        pcm[ix] += sample[:, None] * np.sqrt([1-pan, 1+pan])
    for i in range(64):
        t = np.arange(19000)/RATE
        if i%4 == 0:
            phase = 2*np.pi*(48*t+2.15*(1-np.exp(-t/0.014)))
            kick = np.tanh(1.7*np.sin(phase))*np.exp(-t*10)
            add(i*step, kick + 0.12*rng.normal(size=len(t))*np.exp(-t*360))
        if i%2 == 0 or i%8 == 7:
            noise = np.diff(rng.normal(size=8001))
            add(i*step, noise*np.exp(-t[:8000]*(29 if i%4 == 2 else 120)) *
                (0.073 if i%4 == 2 else 0.031), 0.28*(-1)**(i//2))
        if i%8 == 4:
            for j in (0, 443, 924):
                noise = np.convolve(rng.normal(size=len(t)), np.ones(5)/5, mode="same")
                add(i*step+j, 0.21*noise*np.exp(-t*(19 if j else 84)), j/3100-0.14)
        if beat_only:
            continue
        if i%8 in (2, 5, 7):
            f = 97.999 if i%8 != 5 else 130.813
            add(i*step, 0.38*np.sin(2*np.pi*f*t)*np.exp(-t*15)*(1-np.exp(-t*550)))
        if i%16 in (3, 10, 14):
            fade = np.exp(-t*(11 if i%16 == 3 else 18))*(1-np.exp(-t*480))
            for j, f in enumerate((196, 233.08, 293.665, 349.228, 440)):
                a = 2*np.pi*f*t*(1+0.0005*(j-2))
                add(i*step+j*34, 0.125*fade*(np.sin(a)+0.33*np.sin(2*a)+0.16*np.sin(3*a)),
                    (-1)**j*0.46)
    return pcm


def load_fixture(path):
    with wave.open(str(path)) as f:
        if (f.getframerate(), f.getsampwidth(), f.getnchannels()) != (RATE, 2, 2):
            raise ValueError(path)
        return np.frombuffer(f.readframes(f.getnframes()), dtype="<i2").reshape(-1,2).astype(float)


def pcm16(x, peak=0.47):
    return np.rint(x*(peak*32767/np.max(np.abs(x)))).astype("<i2")


def renderer(path):
    lib = ct.CDLL(str(path.resolve()))
    fn = lib.render_levels
    fn.argtypes = [ct.c_void_p, ct.c_void_p, ct.c_uint, ct.c_int, ct.c_int, ct.c_float,
                   ct.c_float, ct.c_float, ct.c_uint, ct.c_uint]
    fn.restype = ct.c_int

    def render(src, first, second=-1, x=0.5, y=0.5, bpm=128, trigger=1.5, off=999):
        src = np.ascontiguousarray(src, dtype="<i2")
        out = np.empty_like(src)
        if src.shape != (len(src), 2) or not fn(src.ctypes.data, out.ctypes.data, len(src),
                first, second, x, y, bpm, round(trigger*750)*64, round(off*750)*64):
            raise ValueError("Invalid render")
        return out
    return render


@lru_cache(maxsize=4)
def weighting(n):
    # K-weighting biquad magnitudes at 48 kHz. No loudness gating or LUFS claim.
    z = np.exp(-2j*np.pi*np.fft.rfftfreq(n))
    shelf = (1.53512486-2.69169619*z+1.19839281*z*z)/(1-1.69065929*z+0.73248077*z*z)
    hp = (1-2*z+z*z)/(1-1.99004745*z+0.99007225*z*z)
    w = abs(shelf*hp)**2
    w[[0,-1]] *= 0.5
    return w


def db(v):
    return float(20*np.log10(max(float(v), 1e-10)))


def level(pcm):
    n = len(pcm)
    power = np.sum(abs(np.fft.rfft(pcm.T, axis=1))**2, axis=0)
    return db(np.sqrt(np.sum(weighting(n)*power))/n/32768)


def measure(lib, output, fixtures, offset):
    render = renderer(lib)
    rows = []
    inputs = [('groove', generate(), 128), ('drums', generate(True), 128)]
    if fixtures:
        for i, bpm in enumerate([123.5, 128], 1):
            inputs.append((f'track{i}', load_fixture(fixtures/f'auto-track-{i}.wav'), bpm))
    for name, source, tempo in inputs:
        start = int(offset*RATE)
        src = pcm16(source[(start+np.arange(6*RATE))%len(source)])
        ref = level(src[2*RATE:])
        for x, y in POINTS:
            for i, fx in enumerate(NAMES):
                wet = render(src, i, x=x, y=y, bpm=tempo, trigger=1.5+0.22*x)
                score = level(wet[2*RATE:])-ref
                peak = db(np.max(np.abs(wet.astype(float)))/32768)
                rows.append(dict(fixture=name, x=x, y=y, fx=fx, relative_db=round(score,3),
                                 peak_dbfs=round(peak,3), sha256=hashlib.sha256(wet).hexdigest()))
    with output.open('w', newline='') as f:
        w = csv.DictWriter(f, fieldnames=list(rows[0]))
        w.writeheader()
        w.writerows(rows)
    medians = []
    for name in NAMES:
        vals = [r['relative_db'] for r in rows if r['fx']==name]
        peak = max(r['peak_dbfs'] for r in rows if r['fx']==name)
        medians.append(np.median(vals))
        print(f"{name:4} {np.median(vals):6.2f} dB   p10..90 {np.percentile(vals,10):6.2f} {np.percentile(vals,90):6.2f}    peak {peak:6.2f}")
    print(f"Median span {np.ptp(medians):.2f} dB, std {np.std(medians):.2f} dB")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("lib", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--fixtures", type=Path)
    parser.add_argument("--offset", type=float, default=0)
    args = parser.parse_args()
    measure(args.lib, args.output, args.fixtures, args.offset)
