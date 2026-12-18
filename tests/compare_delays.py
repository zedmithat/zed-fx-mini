"""Offline delay checks using identical 48 kHz input and controls on both builds."""
import argparse
import ctypes as ct
import json
from pathlib import Path
import wave
import numpy as np
from measure_levels import generate, pcm16, db, RATE as SR

MODES = {"dd7": (5, 12000), "tape": (0, 24000)}


def engine(path, mode):
    fn = ct.CDLL(str(path.resolve())).render_delay
    fn.argtypes = [ct.c_void_p, ct.c_void_p, ct.c_uint, ct.c_int, ct.c_void_p,
                   ct.c_float, ct.c_int, ct.c_uint, ct.c_uint, ct.c_uint]
    def render(pcm, x=.5, y=.9, bpm=120, free=False, latch=999, release=999, off=999):
        pcm = np.ascontiguousarray(pcm, dtype="<i2")
        xy = np.empty((len(pcm)//64, 2), np.float32)
        xy[:, 0], xy[:, 1] = x, y
        out = np.empty_like(pcm)
        if pcm.shape != (len(pcm), 2) or not fn(pcm.ctypes.data, out.ctypes.data,
                len(pcm), MODES[mode][0], xy.ctypes.data, bpm, free,
                *[round(t*750)*64 for t in (latch, release, off)]):
            raise ValueError("Bad block or effect")
        if np.max(np.abs(out.astype(np.int32))) > 32113:
            raise ValueError("Limiter ceiling")
        return out
    return render


def burst(hz, peak=.28):
    tone = np.zeros((SR*4, 2), dtype="<i2")
    t = np.arange(4800)
    sine = np.hanning(len(t))*np.sin(2*np.pi*t*hz/SR)
    tone[SR:SR+len(t)] = pcm16(sine[:, None], peak)
    return tone


def echo_levels(render, period):
    levels = {}
    for hz in (1000, 8000):
        pcm = render(burst(hz))
        vals = []
        for i in (1, 2, 4):
            start = SR+period*i
            samples = pcm[start:start+6000].astype(float)
            vals.append(db(np.sqrt(np.mean(samples**2))/32768))
        levels[str(hz)] = np.round(vals, 3).tolist()
    levels["treble_change_4_vs_1_db"] = round(
        (levels["8000"][2]-levels["8000"][0]) -
        (levels["1000"][2]-levels["1000"][0]), 3)
    return levels


def freeze(render, period, seconds):
    rng = np.random.default_rng(342)
    src = rng.integers(-5000, 5001, ((seconds+3)*SR, 2), dtype=np.int16)
    x = np.full(len(src)//64, .5)
    x[3*750:] = .95
    wet = render(src, x=x, latch=2)
    src[3*SR:] = 0
    ref = render(src[:5*SR], latch=2)
    if not np.array_equal(ref[3*SR:], wet[3*SR:5*SR]):
        raise AssertionError("Frozen signal changed with input or controls")
    if not wet[-period:].any() or not np.array_equal(wet[3*SR:3*SR+period], wet[-period:]):
        raise AssertionError("Frozen loop drift")
    return {"identical_hold_seconds": seconds, "period_frames": period}


def seam_noise(render, period):
    """RMS below 100 Hz, including DC, over one exact loop of a 997 Hz source."""
    t = np.arange(4*SR)*(2*np.pi*997/SR)
    src = pcm16(np.column_stack((np.sin(t), np.cos(t))), .30)
    loop = render(src, y=.1, latch=2)[-period:].astype(float)/32768
    spectrum = np.fft.rfft(loop, axis=0)
    spectrum[np.fft.rfftfreq(period, 1/SR)>=100] = 0
    return round(db(np.sqrt(np.mean(np.fft.irfft(spectrum, axis=0)**2))), 3)


def motion(render, period):
    """Shift the impulse relative to the motor phase. Measure second-echo peak."""
    shifts = []
    for offset in (0, 12000, 24000, 36000, 48000, 60000):
        src = np.zeros((4*SR, 2), dtype="<i2")
        src[SR+offset, 0] = 16000
        at = SR+offset+period*2
        samples = render(src)[at-32:at+64].astype(float)
        if abs(samples).max()<100:
            raise AssertionError("Missing repeat")
        shifts.append(int(abs(samples).max(axis=1).argmax())-32)
    return shifts


def save(parent, name, pcm):
    with wave.open(str(parent/(name+".wav")), "wb") as f:
        f.setparams((2, 2, SR, 0, "NONE", "NONE"))
        f.writeframes(pcm.astype("<i2").tobytes())


def compare(mode, args):
    period = MODES[mode][1]
    demo = args.folder/"demo"
    demo.mkdir(parents=True, exist_ok=True)
    src = pcm16(generate())
    music = np.zeros((12*SR, 2), dtype="<i2")
    music[:len(src)] = src
    # Short fades only at the edit points of the demo source.
    music[135000:225000] = 0
    for end in (135000, len(src)):
        music[end-240:end] = np.rint(music[end-240:end]*np.linspace(1, 0, 240)[:, None])
    music[225000:225240] = np.rint(music[225000:225240]*np.linspace(0, 1, 240)[:, None])
    save(demo, "source", music)
    result = {}
    t = np.arange(len(music)//64)/750
    x = np.interp(t, [0, 4.8, 5.2, 6.1, 6.6], [.5, .5, .68, .41, .5])
    first = []
    for label, path in [("before", args.before), ("new", args.after)]:
        if not path:
            continue
        render = engine(path, mode)
        metrics = echo_levels(render, period)
        impulse = np.zeros((SR*2, 2), dtype="<i2")
        impulse[SR] = [12500, 4800]
        out = render(impulse)
        onset = int(np.flatnonzero(np.any(out, axis=1))[0]-SR)
        if onset != period:
            raise AssertionError((mode, onset, period))
        first.append(render(burst(1000))[:SR+2*period])
        metrics.update(freeze(render, period, args.seconds))
        wet = render(music, x=x, y=.89, bpm=128, free=mode=="dd7", latch=7, release=9)
        # Fade the file boundary without changing the measured DSP output.
        clip = wet.copy()
        clip[-960:] = np.rint(clip[-960:]*np.linspace(1, 0, 960)[:, None])
        save(demo, mode+"-"+label, clip)
        if mode=="dd7":
            metrics["freeze_below_100_dbfs"] = seam_noise(render, period)
        else:
            metrics["second_echo_offsets"] = motion(render, period)
        metrics["demo_peak_dbfs"] = round(db(np.abs(wet.astype(float)).max()/32768), 3)
        hot = render(pcm16(generate(), .98), y=1)
        metrics["hot_peak_dbfs"] = round(db(np.abs(hot.astype(float)).max()/32768), 3)
        result[label] = metrics
    if len(first)==2:
        if not np.array_equal(*first):
            raise AssertionError("First echo changed")
        if not result["new"]["treble_change_4_vs_1_db"] < result["before"]["treble_change_4_vs_1_db"]:
            raise AssertionError("Expected darker repeats")
        if mode=="dd7":
            if result["new"]["freeze_below_100_dbfs"] > result["before"]["freeze_below_100_dbfs"]-10:
                raise AssertionError("Insufficient seam suppression")
        else:
            offsets = result["new"]["second_echo_offsets"]
            if min(offsets)<1 or max(offsets)>20 or np.ptp(offsets)<4:
                raise AssertionError("TAPE motion outside bounds")
        result["identical_first_echo"] = True
    print(mode, result)
    (args.folder/(mode+".json")).write_text(json.dumps(result, indent=2)+"\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("before", type=Path)
    parser.add_argument("folder", type=Path)
    parser.add_argument("--after", type=Path)
    parser.add_argument("--mode", choices=MODES)
    parser.add_argument("--seconds", type=int, default=60)
    options = parser.parse_args()
    if options.seconds<2:
        parser.error("Use at least 2 seconds")
    for key in ([options.mode] if options.mode else MODES):
        compare(key, options)
