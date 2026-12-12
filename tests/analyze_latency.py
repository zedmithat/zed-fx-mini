"""Estimate broadband loopback delay from the SRAM diagnostic's paired frames."""
import argparse
import math
from pathlib import Path
import statistics
import struct

FRAME_RATE = 344_000_000 / 7 / 4 / 256
FRAMES = 1024
PHASES = (0, 17, 37, 63)


def evaluate(data):
    if len(data) != 8 * FRAMES * 6:
        raise ValueError("Incomplete stereo capture")
    results = []
    for trial in range(8):
        start = 128 + PHASES[trial // 2]
        channel = trial % 2
        chunk = data[trial * FRAMES * 6:(trial + 1) * FRAMES * 6]
        sent, left, right = zip(*struct.iter_unpack("<hhh", chunk))
        pilot = sent[start:start + 126]
        register = 1
        expected = []
        for _ in range(63):
            expected.extend([4096 if register & 1 else -4096] * 2)
            register = (register >> 1) | (((register ^ (register >> 1)) & 1) << 5)
        if any(sent[:start]) or any(sent[start + 126:]) or list(pilot) != expected:
            raise ValueError(f"Unexpected TX marker in trial {trial}")
        mean = statistics.mean(pilot)
        ref = [s - mean for s in pilot]
        ref_power = sum(s*s for s in ref)

        def matched_curve(samples):
            return [sum(a*b for a, b in zip(ref, samples[i:i + len(ref)]))
                    for i in range(start, FRAMES - len(ref) + 1)]

        active, other = (left, right) if channel == 0 else (right, left)
        curve = matched_curve(active)
        lag = max(range(len(curve)), key=lambda i: abs(curve[i]))
        peak = abs(curve[lag])
        segment = active[start + lag:start + lag + len(pilot)]
        avg = statistics.mean(segment)
        power = sum((v-avg)**2 for v in segment)
        corr = peak / math.sqrt(max(ref_power * power, 1))
        outside = max(abs(v) for i, v in enumerate(curve) if abs(i-lag) > 4)
        other_peak = max(map(abs, matched_curve(other)))
        rms = math.sqrt(power / len(segment))
        baseline = max(statistics.pstdev(active[:start]), 1)
        valid = (0 < lag < len(curve)-1 and corr >= 0.60 and peak > 2 * outside
                 and peak > 4 * other_peak and rms > 8 * baseline
                 and max(map(abs, active)) < 32000)
        results.append((trial, "LR"[channel], start % 64, lag, lag * 1000 / FRAME_RATE,
                        corr, rms, valid))
    return results


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("captures", type=Path, nargs="+")
    args = parser.parse_args()
    passed = True
    print("capture,trial,channel,phase,frames,ms,correlation,return_rms,valid")
    for path in args.captures:
        for trial, ch, phase, lag, ms, corr, rms, valid in evaluate(path.read_bytes()):
            print(f"{path.name},{trial},{ch},{phase},{lag},{ms:.4f},{corr:.3f},{rms:.1f},{valid}")
            passed &= valid and ms < 5
    raise SystemExit(0 if passed else 1)
