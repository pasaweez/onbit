"""Draw the mascot packs with the real scene.h, on a Mac. Pack colors get palette slots 16 and up, apart from the scenery.

  uv run --with pyserial --with pillow --with psutil --with pyobjc-framework-Cocoa --with pyobjc-framework-CoreText --no-project python spikes/mascot-pack/render.py

Writes mascots.png beside this file. Needs clang++."""
import json, pathlib, re, subprocess, sys
from PIL import Image
S = pathlib.Path(__file__).parent; R = S.parents[1]
sys.path.insert(0, str(R / "mac")); import status as s
src = (R / "firmware/src/scene.h").read_text(); sim = (R / "tools/sim/sim.cpp").read_text(); head = (R / "tools/sim/M5Unified.h").read_text()
sheet = Image.new("RGB", (5 * 330 - 10, 3 * 150 - 10), "#888")
for row, name in enumerate(("cat", "ghost", "plant")):
    p = json.loads((S / f"packs/{name}.json").read_text())
    bad = [(n, len(r)) for n, r in enumerate(p["body"]) if len(r) != 16]
    odd = set("".join(p["body"])) - set(".PSd12")
    slots = [n for n in range(5, 11) if len(set(p["body"][n][3:13])) > 1]
    print(name, "rows", len(p["body"]), "bad width", bad, "unknown letters", odd, "face rows not one color", slots)
    if bad or len(p["body"]) != 16: continue
    d = R / f"scratch/mascot-pack/{name}"; d.mkdir(parents=True, exist_ok=True)
    keys = "PScda12"
    body = ", ".join(f'"{r}"' for r in p["body"])
    t = re.sub(r"static const char MAP\[16\]\[17\] = \{.*?\};", f"static const char MAP[16][17] = {{{body}}};", src, count=1, flags=re.S)
    t = t.replace("  switch (c) {\n    case 'P': return C_BODY; case 'c': return C_EYE; case 'd': return C_TEAL; case 'a': return C_AMBER;",
                  "  switch (c) {\n" + "".join(f"    case '{k}': return {16 + n};" for n, k in enumerate(keys)))
    assert "return 16;" in t
    t = t.replace("g[2][7] = g[2][8] = p.lamp;", "", 1).replace("if (!hat.antenna) g[2][7]", "if (0) g[2][7]", 1).replace("if (y == 2 && x == 7 && hat.antenna)", "if (0)", 1)
    (d / "scene.h").write_text(t)
    (d / "M5Unified.h").write_text(head.replace("pal[16]", "pal[32]"))
    pal = "".join(f"stage.pal[{16 + n}]=0x{p['colors'].get(k, 'FF00FF')};" for n, k in enumerate(keys))
    m = sim.replace('../../firmware/src/scene.h', 'scene.h')
    m = re.sub(r"for \(uint8_t two : stage\.bytes\) for \(int p : \{two >> 4, two & 15\}\) \{", pal + " for (int y = 0; y < 140; y++) for (int x = 0; x < 320; x++) { const int p = px.at[y / 2][x / 2];", m)
    (d / "sim.cpp").write_text(m)
    subprocess.run(["clang++", "-std=c++17", "-O2", "-I", d, d / "sim.cpp", "-o", d / "sim"], check=True)
    air = s.air(50, .4, False); size = 320 * 140 * 3
    # mood, act, seconds, hat
    for col, (mood, act, sec, hat, job) in enumerate([(1, 0, 1.2, "plain", "any"), (2, -1, 3, "plain", "code"), (3, -1, 1.6, "plain", "any"), (7, -1, 6, "plain", "any"), (1, 0, 1.2, "santa", "any")]):
        raw = subprocess.run([d / "sim", "50", s.sky_line(air).decode(), s.skin_line((hat, "2F7F97")).decode(), s.job_line([job]).decode(), f"{mood}:{act}:{sec}:1:0:5:0"], stdout=subprocess.PIPE, check=True).stdout
        sheet.paste(Image.frombytes("RGB", (320, 140), raw[-size:]), (col * 330, row * 150))
sheet.save(S / "mascots.png")
