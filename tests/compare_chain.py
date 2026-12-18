"""Reproduce the live DD-7 first, TAPE second comparison, including warm-up."""
import argparse
import csv
import ctypes as ct
from pathlib import Path

import numpy as np

from measure_levels import RATE, generate, pcm16, load_fixture, renderer, level, db
from compare_delays import save


def switch(path, src, start, stop):
    fn = ct.CDLL(str(path.resolve())).render_chain
    fn.argtypes = [ct.c_void_p, ct.c_void_p, ct.c_uint, ct.c_uint, ct.c_uint]
    fn.restype = None
    wet = np.empty_like(src)
    fn(src.ctypes.data, wet.ctypes.data, len(src), start, stop)
    return wet


def test(folder, fixtures):
    old, new = [folder/(name+".dll") for name in ("unmatched", "balanced")]
    before, after = renderer(old), renderer(new)
    songs = [("groove", generate(), 128), ("drums", generate(True), 128)]
    if fixtures:
        for i, tempo in enumerate([123.5, 128], 1):
            songs.append((f"track{i}", load_fixture(fixtures/f"auto-track-{i}.wav"), tempo))

    rows = []
    for label, music, bpm in songs:
        for offset in (0, 8.3):
            src = pcm16(music[(round(offset*RATE)+np.arange(10*RATE))%len(music)])
            def run(f, i, j=-1):
                return f(src, i, j, x=.5, y=.75, bpm=bpm)
            solo = run(after, 5)
            if not np.array_equal(solo, run(before, 5)):
                raise AssertionError("DD-7 solo level changed")
            for i, j in ((0, -1), (0, 5)):
                if not np.array_equal(run(before, i, j), run(after, i, j)):
                    raise AssertionError("TAPE solo or reverse order changed")
            ref = level(solo[2*RATE:])
            prior, current = run(before, 5, 0), run(after, 5, 0)
            a, b = (level(s[2*RATE:])-ref for s in (prior, current))
            if abs(b)>1 or abs(b)>=abs(a):
                raise AssertionError((label, offset, a, b))
            rows.append([label, offset, bpm, round(a, 3), round(b, 3),
                         round(db(np.max(abs(current.astype(float)))/32768), 3)])
    with (folder/"series-levels.csv").open("w", newline="") as f:
        writer = csv.writer(f)
        writer.writerow(["source", "offset_s", "bpm", "before_vs_dd7_db", "after_vs_dd7_db", "peak_dbfs"])
        writer.writerows(rows)

    # Same input and output gain, no added dry path. Both edges on DMA boundaries.
    src = pcm16(np.tile(songs[0][1], (2, 1)))
    start, stop = 4*RATE, 11*RATE
    one = switch(new, src, len(src), len(src))
    prior, current = [switch(path, src, start, stop) for path in (old, new)]
    first = start+22500
    if np.any(prior[start+576:first]) or not np.any(one[start+576:first]):
        raise AssertionError("Reference gap was not reproduced")
    if not np.array_equal(one[:first], current[:first]):
        raise AssertionError("Losing DD-7 while TAPE fills")
    if np.array_equal(one[first+576:stop], current[first+576:stop]):
        raise AssertionError("TAPE never took over")
    for label, data in (("before", prior), ("new", current)):
        data[-960:] = np.rint(data[-960:]*np.linspace(1, 0, 960)[:, None])
        save(folder/"demo", "chain-"+label, data)
    for x in (0, .25, .5, .75, 1):
        for y in (0, .75, 1):
            hot = after(pcm16(songs[0][1], .99), 5, 0, x=x, y=y, bpm=180)
            if not hot.any() or np.max(abs(hot.astype(int)))>32112:
                raise AssertionError("Hot return out of range")
    print(f"PASS: {len(rows)} level comparisons, DD-7 continuity through sample {first-1}, 15 hot positions")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("folder", type=Path)
    parser.add_argument("--fixtures", type=Path)
    args = parser.parse_args()
    test(args.folder, args.fixtures)
