"""Check the real board: show each mood by day and by night, and save what the board drew to scratch/board.png.
Stop the Mac side first: launchctl remove onbit

  uv run --with pyserial --with pillow --with psutil --with pyobjc-framework-Cocoa --with pyobjc-framework-CoreText --no-project python tools/shots.py
"""
import re, sys, time
import film
from PIL import Image
s, R = film.s, film.R
HEX = [bytes.fromhex(x) for x in re.findall(r"0x([0-9A-F]{6})", (R / "firmware/src/scene.h").read_text())[:32]]
port = s.connect()
port.timeout = 2


def shot(night):
    port.write(b"SHOT\n")
    line = next((l for l in iter(port.readline, b"") if l.startswith(b"SHOT ")), None)
    _, size, ms, _ = line.split()
    raw = port.read(int(size))
    im = Image.frombytes("P", (320, 140), bytes(v for b in raw for v in (b >> 4, b & 15)))
    im.putpalette(b"".join(HEX[16 * night:16 * night + 16]))
    return im.convert("RGB"), int(ms)


out = []
for night in (0, 1):
    for m in ("idle", "work", "ask", "wait", "done", "fail", "sleep", "dress"):
        srv = ("red", "inlay") if m == "fail" else ("green", "")
        items = [] if m == "idle" else film.ITEMS
        head, foot = s.draw_head(items, srv, film.light(night, 40)), s.draw_foot(s.speech(m, srv, film.ITEMS[1][1]), 1, film.SUBS, film.HOURS, film.USED, film.light(night, 40))
        ans = [s.say(port, v) for v in (s.sky_line(film.light(night, 40)), s.skin_line((s.HATS[(len(out) + 1) % len(s.HATS)], "9A6BE0")), s.job_line([s.JOBS[1 + len(out) % (len(s.JOBS) - 1)]]), s.image(0, head), s.image(178, foot), b"LOAD 1 %d\n" % film.SUBS, b"GROW %d\n" % (film.HOURS * 10), f"MOOD {m}\n".encode())]
        time.sleep(2.2)
        im, ms = shot(night)
        print(night, m, ans, f"{ms} ms a frame")
        assert ans == ["OK"] * 8
        out.append(im)
sheet = Image.new("RGB", (8 * 325, 2 * 145))
for n, im in enumerate(out):
    sheet.paste(im, (n % 8 * 325, n // 8 * 145))
sheet.save(R / "scratch/board.png")
