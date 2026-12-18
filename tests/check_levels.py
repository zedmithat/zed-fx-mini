"""Compare one control grid, one shifted window and the actual preset table."""
import csv
import re
import sys
from pathlib import Path
import numpy as np

from measure_levels import NAMES, POINTS

folder=Path(sys.argv[1])
text=(Path(__file__).parents[1]/"audio"/"return_trim.h").read_text()
targets={key:20*np.log10(float(val)) for key,val in
         re.findall(r"\[FX_(\w+)\]\s*=\s*([\d.]+)f",text)}
summary=[]


def read(name):
    with (folder/(name+".csv")).open() as f:
        rows=list(csv.DictReader(f))
    if len(rows)!=len(NAMES)*len(POINTS)*4:
        raise ValueError("Expected four fixtures and five pad points")
    return rows


for label, left, right in [("main","baseline","balanced"),("shifted","reference_check","balanced_check")]:
    a,b=read(left),read(right)
    for old,new in zip(a,b):
        if any(old[k]!=new[k] for k in ("fx","fixture","x","y")):
            raise ValueError("Unequal source or control selection")
        if float(new["peak_dbfs"])> -0.17 or float(new["peak_dbfs"])< -85:
            raise ValueError("Unexpected output amplitude")
        if new["fx"]=="MPTC" and old["sha256"]!=new["sha256"]:
            raise ValueError("Unity trim changed audio")
    if "--delay-voice" in sys.argv[2:]:
        previous = Path(__file__).parent/"evidence"/"v2-levels"/(right+".csv")
        with previous.open() as f:
            calibrated = list(csv.DictReader(f))
        if len(calibrated)!=len(b):
            raise ValueError("Wrong Stage 4 control matrix")
        for ref, row in zip(calibrated,b):
            if any(ref[k]!=row[k] for k in ("fx","fixture","x","y")):
                raise ValueError("Stage 4 fixtures or pad points changed")
            if row["fx"] not in ("DD-7","TAPE") and ref["sha256"]!=row["sha256"]:
                raise ValueError("Unexpected audio change in "+row["fx"])
        for effect in ("DD-7","TAPE"):
            def level(rows):
                return np.median([float(r["relative_db"]) for r in rows if r["fx"]==effect])
            drift = level(b)-level(calibrated)
            print(label, effect, "median drift vs calibrated Stage 4 (dB)", round(drift,4))
            if abs(drift)>.2:
                raise ValueError("Delay median moved beyond the voicing budget")
    before,after=[],[]
    for name in NAMES:
        def median(rows):
            return float(np.median([float(row["relative_db"]) for row in rows if row["fx"]==name]))
        before.append(median(a))
        after.append(median(b))
        trim=targets[name.replace("-","")]
        summary.append([label,name,round(trim,2),round(before[-1],3),round(after[-1],3)])
        if abs(after[-1]-before[-1]-trim)>0.4:
            raise ValueError(f"Unexpected response for {name}")
    print(label,round(np.ptp(before),3),round(np.ptp(after),3))
    if np.ptp(after)>2.5 or np.ptp(after)>=np.ptp(before):
        raise ValueError("Median spread exceeded the regression budget")
with (folder/"comparison.csv").open("w",newline="") as f:
    writer=csv.writer(f)
    writer.writerow(("window","fx","trim_db","previous_median_db","balanced_median_db"))
    writer.writerows(summary)
print("PASS: 640 matched renders, 16 wet trims and unchanged unity output")
