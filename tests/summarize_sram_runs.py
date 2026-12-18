"""Combine one injected and three normal Stage 2 runs into the evidence tables."""
import csv
import json
from pathlib import Path
import sys

if not __debug__:
    raise SystemExit("Run with assertions enabled.")
evidence = Path(__file__).parent / "evidence"
dirs = [Path(x) for x in sys.argv[1:]]
runs = [json.loads((p / "summary.json").read_text()) for p in dirs]
assert len(runs)==4 and runs[0]["injected"] and all(r["passed"] for r in runs)
assert not any(r["injected"] for r in runs[1:])
assert len(set(r["image_sha256"] for r in runs[1:])) == 1
assert runs[0]["image_sha256"] != runs[1]["image_sha256"]

def table(file):
    with file.open(encoding="utf-8-sig") as f:
        return list(csv.DictReader(f))

base=table(evidence/"v2-profile-2026-12-17.csv")
rows = [table(p/"cases.csv") for p in dirs[1:]]
assert len(base)==38 and all(len(data)==38 for data in rows)
summary=[]
for i,original in enumerate(base):
    row=dict(case=original["case"],stage1_peak=int(original["worst_cycles"]))
    for j,data in enumerate(rows,1):
        assert data[i]["case"]==row["case"]
        for field in ("blocks","peak_cycles","max_badge_pct"):
            row[f"run{j}_{field}"]=int(data[i][field])
    worst=max(row[f"run{j}_peak_cycles"] for j in (1,2,3))
    row.update(worst_cycles=worst,worst_pct=round(worst/2880,3),worst_us=round(worst/216,3),
               margin_cycles=144000-worst,margin_us=round((144000-worst)/216,3),
               delta_stage1=worst-row["stage1_peak"],above_40_pct=worst>115200)
    summary.append(row)
with (evidence/"v2-stage2-profile.csv").open("w", newline="") as f:
    w=csv.DictWriter(f,fieldnames=summary[0])
    w.writeheader()
    w.writerows(summary)
(evidence/"v2-stage2-profile.json").write_text(json.dumps({"injection":runs[0],"normal_runs":runs[1:]},indent=2)+"\n")
for r in runs[1:]:
    print(r["initial"]["blocks"],r["followup"]["blocks"],r["initial"]["peak"],r["min_blocks"],r["max_blocks"],r["touch"]["reads"])
for s in sorted(summary,key=lambda x:-x["worst_cycles"])[:9]:
    print(s["case"],s["stage1_peak"],s["worst_cycles"],s["worst_pct"],s["margin_us"],s["delta_stage1"])
print("above40",sum(row["above_40_pct"] for row in summary),"increased",sum(row["delta_stage1"]>0 for row in summary))
print("max_badge",max(row[f"run{j}_max_badge_pct"] for row in summary for j in (1,2,3)))
