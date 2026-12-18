"""Check non-halting SRAM snapshots captured with a matching GNU nm symbol file."""
import argparse
import csv
import json
import re
import struct
from pathlib import Path

parser = argparse.ArgumentParser()
parser.add_argument("run", type=Path)
parser.add_argument("--injection", action="store_true")
args = parser.parse_args()
p = args.run


def read_text(name):
    raw = (p / name).read_bytes()
    return raw.decode("utf-16" if raw.startswith(b"\xff\xfe") else "utf-8-sig", errors="replace")


symbols = {}
for line in read_text("symbols.txt").splitlines():
    fields = line.split()
    if len(fields) == 4:
        symbols[fields[-1]] = int(fields[0], 16), int(fields[1], 16)


def segment(label, filename, length):
    data = (p / (filename + ".bin")).read_bytes()
    if len(data) != length:
        raise ValueError(f"Unexpected {filename} length")
    start = symbols[label][0]
    if label == "pair_index":
        start &= ~15
    return start, data


def get(section, label, fmt="I"):
    base, data = section
    address, size = symbols[label]
    if address < base or size != struct.calcsize("<" + fmt):
        raise ValueError(f"Check symbol layout for {label}")
    numbers = struct.unpack_from("<" + fmt, data, address - base)
    return numbers[0] if len(numbers) == 1 else numbers


def errors(name):
    log = read_text(name)
    match = re.search(r"e000ed28\s*:\s*(?:0x)?([0-9a-f]{8})\s+(?:0x)?([0-9a-f]{8})", log, re.I)
    if not match or "Core halted" in log:
        raise ValueError(f"Invalid live snapshot {name}")
    return [int(x, 16) for x in match.groups()]


# Both the legacy and four-page builds derive array sizes from their ELF.
extra = ("VORT+GATE PONG+GATE BLKH+GATE GATE+GATE DUCK+BLKH FRZE+PLUK PLUK+RESO "
         "PHAS+CHOR RING+DUCK RESO+BLKH VORT+BLKH CHOR+CHOR PHAS+PHAS VORT+VORT").split()
cases = symbols["pair_cpu"][1] // 4
if cases not in (38,38+len(extra)):
    raise ValueError("Unknown scenario array")
size_profile = 992 if cases == 38 else 1184
bases = [symbols["pair_index"][0] & ~15, symbols["touch_diagnostics"][0],
         symbols["pair_cpu"][0]]
for base, size in zip(bases, [288, 128, size_profile]):
    if base % 4 or not 0x20000000 <= base <= 0x20010000-size:
        raise ValueError("Invalid internal RAM snapshot range")
for filename, addresses in [("read.log", bases), ("post.log", bases[:1])]:
    expected = [f"{addr:08x}" for addr in addresses]+["e000ed28"]
    found = re.findall(r"Address[\s:]+0x([0-9a-f]{8})", read_text(filename).lower(), re.I)
    if found != expected:
        raise ValueError(f"Unexpected upload ranges in {filename}. Check the ELF and snapshot layout.")

first = segment("pair_index", "stream", 288)
post = segment("pair_index", "post-stream", 288)
touch = segment("touch_diagnostics", "sensors", 128)
profile = segment("pair_cpu", "profile", size_profile)
counts = get(profile, "pair_blocks", f"{cases}I")
peaks = get(profile, "pair_peaks", f"{cases}I")
badge = get(profile, "pair_cpu", f"{cases}I")
labels = ("reads errors maximum multi_with_button bus_errors invalid_counts startup_errors "
          "first_valid_ms streak max_streak stale_releases last_error_ms invalid_header "
          "startup_waits probe_reads probe_errors").split()
metrics = dict(zip(labels, get(touch, "touch_diagnostics", "16I64x")))
fields = "attempts muted_halves successes at_block expected observed owner tx_left rx_left".split()
result = dict(image_sha256=read_text("image.txt").strip(), injected=args.injection,
              start_utc=read_text("start-utc.txt").strip(), read_utc=read_text("read-utc.txt").strip(),
              stage=get(first, "board_stage"), complete=get(profile, "signature_profile_done"),
              index=get(first, "pair_index"), pilot=get(profile, "latency_state"),
              cases=sum(int(x > 0) for x in counts), min_blocks=min(counts), max_blocks=max(counts),
              touch=metrics, faults=[errors("read.log"), errors("post.log")])
for which, data in [("initial", first), ("followup", post)]:
    result[which] = dict(blocks=get(data, "processed_blocks"), peak=get(data, "max_block_cycles"),
                         fault=get(data, "stream_fault", "B"),
                         snapshot=get(data, "audio_fault_snapshot", "B3x13I"),
                         recovery=dict(zip(fields, get(data, "resync_log", "9I"))))
a, b = result["initial"], result["followup"]
checks = [
    result["stage"] == 5, not result["pilot"], not any(map(any, result["faults"])),
    b["blocks"] > a["blocks"] > 256, max(peaks) <= a["peak"] <= b["peak"] < 144000,
    not metrics["bus_errors"], not metrics["probe_errors"], not metrics["errors"],
    not metrics["stale_releases"], a["recovery"] == b["recovery"],
]
for state in [a, b]:
    checks.extend([not state["fault"], not any(state["snapshot"])])
audit = a["recovery"]
if args.injection:
    checks.extend([audit["attempts"] == audit["successes"] == 1, audit["muted_halves"] == 2,
                   audit["expected"] != audit["observed"], audit["at_block"] == 256])
else:
    checks.extend([not any(audit.values()), result["complete"] == 1, result["index"] == cases,
                   a["blocks"] >= 2048*(cases+1), min(peaks) > 0, min(counts) > 1900, max(counts) < 2100])
result["passed"] = all(checks)
(p / "summary.json").write_text(json.dumps(result, indent=2) + "\n")
print(result["passed"], a["blocks"], b["blocks"], a["peak"], audit, metrics)
if not args.injection:
    baseline = Path(__file__).parent / "evidence/v2-profile-2026-12-17.csv"
    with baseline.open(encoding="utf-8-sig") as f:
        reference = list(csv.DictReader(f))
    if cases>38:
        reference.extend(dict(case=name) for name in extra)
    if len(reference) != len(counts):
        raise ValueError("Reference case count changed")
    with (p / "cases.csv").open("w", newline="") as f:
        w = csv.writer(f)
        w.writerow("case,blocks,peak_cycles,max_badge_pct,baseline_peak,delta_cycles".split(","))
        for row, n, cycles, pct in zip(reference, counts, peaks, badge):
            old = int(row["worst_cycles"]) if "worst_cycles" in row else None
            w.writerow([row["case"], n, cycles, pct, old, cycles - old if old else None])
    for i in sorted(range(cases), key=lambda j: -peaks[j])[:8]:
        print(reference[i]["case"], peaks[i], round(peaks[i] / 2880, 2))
if not result["passed"]:
    raise SystemExit(1)
