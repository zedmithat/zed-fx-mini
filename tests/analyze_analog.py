"""Check cable captures from the V2 SRAM probe. Requires NumPy and analyze_latency.py."""
import argparse
import csv
import hashlib
import json
import math
from pathlib import Path

import numpy as np

from analyze_latency import FRAME_RATE, evaluate


def require(ok, text):
    if not ok:
        raise ValueError(text)


def db(ratio):
    return round(20 * math.log10(max(float(ratio), 1e-15)), 4)


def write_rows(path, rows):
    with path.open("w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(rows[0]))
        w.writeheader()
        w.writerows(rows)


def analyze(folder):
    manifest = json.loads((folder / "manifest.json").read_text())
    latency, quiet, tones, response = [], [], [], []
    bins = np.array([1, 2, 4, 8, 16, 32, 64, 128, 256, 384, 512, 576]) * 4
    window = slice(1536, 7680)
    n, k = 6144, 128
    freq = np.fft.rfftfreq(n, d=1/FRAME_RATE)
    band = (freq >= 20) & (freq <= 20_000)
    band[k] = False
    quiet_power = []
    frames = 0
    for index, info in enumerate(manifest["runs"], 1):
        tag, mode = info["name"], info["mode"]
        raw = (folder / (tag + ".bin")).read_bytes()
        require(hashlib.sha256(raw).hexdigest() == info["sha256"], tag + " hash")
        require(info["sequence"] == index and info["frames"] == 8192, tag + " sequence")
        require(info["wet_peak"] == 0, tag + " nonzero idle DSP")
        for when in ("before", "after"):
            state = info[when]
            require(not state["fault"] and not state["resync"] and state["worst"] < 144000,
                    tag + " stream fault")
        samples = np.frombuffer(raw, dtype="<i2").reshape(8192, 3).astype(np.float64)
        tx, rx = samples[:, 0], samples[:, 1:]
        require(np.abs(rx).max() == info["adc_peak"] < 32000, tag + " ADC")
        require(np.abs(tx).max() == info["tx_peak"] <= 8192, tag + " TX")
        frames += len(tx)
        warning = info["command_warning"]
        if mode == 1:
            for trial, side, phase, lag, ms, corr, rms, valid in evaluate(raw):
                require(valid and ms < 5, tag + " latency")
                latency.append(dict(take=tag, warning=warning, trial=trial, channel=side,
                                    phase=phase, frames=lag, ms=round(ms, 5),
                                    correlation=round(corr, 5), rms=round(rms, 3)))
            continue
        if mode == 2:
            require(not tx.any(), tag + " nonzero silence")
            rms = np.std(rx, axis=0)
            quiet_power.append(rms ** 2)
            quiet.append(dict(take=tag, warning=warning, left_dbfs=db(rms[0]/32768),
                              right_dbfs=db(rms[1]/32768), peak=info["adc_peak"]))
            continue
        require(3 <= mode <= 8, tag + " unknown mode")
        channel = (mode - 3) % 2
        # A coherent integer number of 48- or 1536-frame periods. Avoid both ramps.
        spectra = np.fft.rfft(samples[window], axis=0) * (2/n)
        src, active, other = (np.abs(spectra[:, i]) for i in (0, channel+1, 2-channel))
        require(active[k] > 0.1*src[k] and active[k] > 10*other[k], tag + " channel identity")
        common = dict(take=tag, warning=warning, channel="LR"[channel])
        if mode >= 7:
            require(np.min(src[bins]) > 510 and np.max(src[bins]) < 514, tag + " reference tones")
            for i in bins:
                gain = active[i]/src[i]
                response.append(dict(**common, hz=round(freq[i],3), gain_db=db(gain),
                                     relative_db=db(gain/(active[k]/src[k]))))
        else:
            expected = 4096 if mode < 5 else 8192
            require(abs(src[k]-expected)<1 and np.max(src[band])<1, tag + " sine")
            residual = np.linalg.norm(active[band])/active[k]
            harmonics = np.linalg.norm(active[k*np.arange(2,11)])/active[k]
            tones.append(dict(**common, hz=round(freq[k],3), tx_dbfs_peak=db(src[k]/32768),
                              rx_dbfs_peak=db(active[k]/32768), gain_db=db(active[k]/src[k]),
                              other_fundamental_dbc=db(other[k]/active[k]),
                              other_ac_dbc=db(np.std(rx[window,1-channel])*math.sqrt(2)/active[k]),
                              thd_pct=round(100*harmonics,6), thdn_pct=round(100*residual,6),
                              thdn_db=db(residual)))
    require(all([quiet, latency, tones, response]), "Missing probe modes")
    require({r["mode"] for r in manifest["runs"] if not r["command_warning"]} == set(range(1,9)),
            "Each mode must also have an independent warning-free take")
    for name, rows in (("latency",latency),("quiet",quiet),("tones",tones),("response",response)):
        write_rows(folder/(name+".csv"),rows)
    result = dict(rate_hz=FRAME_RATE, takes=len(manifest["runs"]), frames=frames,
                  command_warnings=[r["name"] for r in manifest["runs"] if r["command_warning"]],
                  pilots=len(latency), latency_ms=sorted(set(r["ms"] for r in latency)),
                  min_correlation=min(r["correlation"] for r in latency),
                  output_peak_before_probe=max(r["wet_peak"] for r in manifest["runs"]),
                  noise_dbfs=[db(v/32768) for v in np.sqrt(np.mean(quiet_power,axis=0))],
                  max_thdn_pct=max(r["thdn_pct"] for r in tones),
                  worst_other_ac_dbc=max(r["other_ac_dbc"] for r in tones),
                  worst_other_fundamental_dbc=max(r["other_fundamental_dbc"] for r in tones))
    (folder / "summary.json").write_text(json.dumps(result,indent=2)+"\n")
    print(result)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    analyze(parser.parse_args().folder)
