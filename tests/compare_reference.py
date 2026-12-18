"""Run from the VS x64 developer shell with an isolated V1 source tree."""
import csv
import hashlib
from pathlib import Path
import subprocess
import sys
from panel_preview import png

root = Path(__file__).resolve().parents[1]
ref = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else root / "build-reference/reference"
if root == ref or not (ref / "audio/fx_engine.c").is_file():
    raise SystemExit("Supply a separate extracted V1 reference directory")
out = root / "build-parity"
out.mkdir(exist_ok=True)
labels = "TAPE SPIR ROLL PLAT REVR DD-7 BLKH SHIM COMB FRZE FSHF TERA SPRG CRYS PONG MPTC".split()
names = "panel splash reverse page-c".split()
defines = "DUB_DELAY DJ_FILTER BEAT_ROLL STEREO_REVERB PERFORMANCE AUTO_TEMPO SIGNATURE CLUB_UI".split()

def build(tree, name):
    folder = out / name
    folder.mkdir(exist_ok=True)
    flags = ["cl", "/nologo", "/std:c11", "/experimental:c11atomics", "/O2", "/D_CRT_SECURE_NO_WARNINGS"]
    flags += ["/DXONE_" + s for s in defines]
    flags += ["/I" + str(tree / d) for d in ("audio", "board", "ui", "tests", "tests/panel_bsp")]
    sources = sorted((tree / "audio").glob("*.c"))
    for exe, extras in (("trace", [root/"tests/pcm_trace.c"]),
                        ("profile", [root/"tests/profile_trace.c", tree/"tests/signature_profile.c"]),
                        ("panel", [tree/"tests/club_panel_test.c", tree/"ui/club_panel.c"])):
        subprocess.run(flags + sources + extras + ["/Fe:" + exe + ".exe"], cwd=folder, check=True)
    screens = names + (["page-d"] if name == "v2" else [])
    subprocess.run([folder / "panel.exe"] + [s + ".ppm" for s in screens], cwd=folder, check=True)
    return folder

# V1 and the safe-area release intentionally use different geometry.
# Pin the old fixtures and compare the new screens to the checked-in, unmarked renders.
legacy = {
    "panel":"73f2dcc9c25f50625c651049e0fcf32de233342f245fb10a73e426eb9788d508",
    "reverse":"dfcb41c068e51e512eab1cc095e370956b19f0d2e575180bff999d7b30c30a0b",
    "page-c":"5ede551725209ffc1cac73f91bf28335b7b3ff9e429cd6b88b135b354a4c8cc5",
    "splash":"c4eb9b54f9a32e136be7f40d3e49425a468abde56e0fc3a946141689476d9627",
}
screens = {"panel":"club", "reverse":"club-a", "page-c":"club-c", "page-d":"club-d"}
v1, v2 = build(ref, "v1"), build(root, "v2")
for key in names:
    first = (v1 / (key + ".ppm")).read_bytes()
    if hashlib.sha256(first).hexdigest() != legacy[key]:
        raise SystemExit("V1 reference framebuffer changed: " + key)
    if key=="splash" and first != (v2 / "splash.ppm").read_bytes():
        raise SystemExit("Startup framebuffer mismatch")
(out / "splash.png").write_bytes(png((v2 / "splash.ppm").read_bytes()))
for key, screen in screens.items():
    second = (v2 / (key + ".ppm")).read_bytes()
    rendered = png(second)
    if rendered != (root / "docs" / (screen + ".png")).read_bytes():
        raise SystemExit("Safe-area framebuffer mismatch: " + key)
    (out / (key + ".png")).write_bytes(rendered)
    (out / (key + "-guide.png")).write_bytes(png(second, guide=True))
    print("MATCH safe area", key, hashlib.sha256(second).hexdigest())

profile_v1, profile_v2 = [subprocess.check_output([p / "profile.exe"]) for p in (v1,v2)]
if (len(profile_v1) != 39*2048*64*4 or len(profile_v2) != 53*2048*64*4
        or profile_v1 != profile_v2[:len(profile_v1)]):
    raise SystemExit("Board scheduler PCM mismatch")
print("MATCH 38 profile cases + warm-up", hashlib.sha256(profile_v1).hexdigest())
size = 1250*64*2*2
total = hashlib.sha256()
bad = 0
with (out/"pairs.csv").open("w", newline="") as f, \
        subprocess.Popen([v1/"trace.exe"], stdout=subprocess.PIPE) as p, \
        subprocess.Popen([v2/"trace.exe"], stdout=subprocess.PIPE) as q:
    writer = csv.writer(f)
    writer.writerow(["fx1","fx2","v1_sha256","v2_sha256","different_samples"])
    for left in labels:
        for right in labels:
            a, b = p.stdout.read(size), q.stdout.read(size)
            if min(len(a),len(b)) != size:
                p.kill()
                q.kill()
                raise SystemExit("Truncated PCM trace")
            total.update(b)
            diff = 0 if a == b else sum(x != y for x,y in zip(memoryview(a).cast("h"), memoryview(b).cast("h")))
            bad += diff
            writer.writerow([left,right,hashlib.sha256(a).hexdigest(),hashlib.sha256(b).hexdigest(),diff])
    if p.stdout.read() or q.stdout.read() or p.wait() or q.wait():
        raise SystemExit("Unexpected PCM data or exit code")
print("V2 PCM SHA256", total.hexdigest())
print("Different PCM samples:", bad, "of", size*128)
raise SystemExit(int(bad != 0))
