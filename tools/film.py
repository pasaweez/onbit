"""Draw the full screen on a Mac, no board needed: scene.h moves the robot, status.py draws the text.

  uv run --with pyserial --with pillow --with psutil --with pyobjc-framework-Cocoa --with pyobjc-framework-CoreText --no-project python tools/film.py

Writes docs/moods.png, docs/day.png, docs/outfits.png, docs/dressing.png, docs/threads.png, docs/jobs.png, docs/dots.gif, docs/timer.png, docs/onbit.gif, docs/sessions.gif, and docs/garden.gif. Needs clang++ and ffmpeg."""
import io, math, os, pathlib, subprocess, sys
from datetime import datetime
from PIL import Image
R = pathlib.Path(__file__).parents[1]
sys.path.insert(0, str(R / "mac"))
import status as s
OUT = R / "scratch/film"
OUT.mkdir(parents=True, exist_ok=True)
SIM = OUT / "sim"
subprocess.run(["clang++", "-std=c++17", "-O2", "-I", R / "tools/sim", R / "tools/sim/sim.cpp", "-o", SIM], check=True)
MOOD = {m: n for n, m in enumerate("off idle work ask wait done fail sleep dress love dizzy".split())}
ACT = {a: n for n, a in enumerate("calm stroll ball plant book rope dance snack chase stretch knock sweat think frenzy eureka sip".split())}
ITEMS = [("running", "Operation Paper Boat: demo", 60, "a", "running", None), ("ask", "Operation Tall Ladder: demo", 60, "b", "completed", "t"),
         ("seen", "Operation Slow River: demo", 9999, "c", "completed", "t")]
NAMES = "Paper Boat", "Blue Kite", "Long Road", "Red Fox", "Cold Lake", "Tin Drum"
SUBS, HOURS = 3, 26.4
USED = ("42.6M", "24", False)  # example numbers
LOAD = 34, 85  # CPU and memory in percent
INFO = {"a": (180_000, 417_000, "The boat page is ready to try."), "b": (342_000, 417_000, "The ladder is fixed. Should I merge it now?"), "c": (396_000, 417_000, "All tests pass.")}
PLANS = [(True, 53), (False, 82), (False, 15)]  # big plan, percent left


def light(night, part):
    """The light when part (0 to 100) of a clear day or night is over. The sun goes up to 55 degrees."""
    return s.air(math.sin(math.pi * part / 100) * (-50 if night else 55), part / 100, bool(night))


WEAR = s.WEEK[1]
DOTS = False  # the dot theme


JOBS = "any",


def film(night, part, *steps, ms=50, at=None):
    """Frames for steps of (mood, act, seconds) or (mood, act, seconds, sessions). at: a real time in Bangkok, instead of night and part."""
    air = s.sky(at) if at else light(night, part)
    if DOTS:
        air |= {"night": True, "light": 0, "colors": s.DOTS.split(), "dots": True}
    steps = [(*step, 1)[:4] for step in steps]
    works = lambda m: m in ("work", "ask", "done", "fail")
    args = [f"{MOOD[m]}:{ACT.get(a, -1)}:{sec}:{n}:{SUBS if works(m) else 0}:{HOURS}:{int(a == 'cat')}" for m, a, sec, n in steps]
    raw = subprocess.run([SIM, str(ms), s.sky_line(air).decode(), s.skin_line(WEAR).decode(), s.job_line(JOBS).decode(), *args], stdout=subprocess.PIPE, check=True).stdout
    size, n, out = 320 * 140 * 3, 0, []
    h = ((18 if night else 6) + part * .12) % 24
    s.today = lambda: "29 Dec"
    s.clock = lambda: f"{at:%H:%M}" if at else f"{int(h):02}:{int(h % 1 * 60):02}"
    for m, _, sec, busy in steps:
        srv = ("red", "inlay") if m == "fail" else ("green", "")
        items = [] if m in ("idle", "love") else ITEMS[1:] if m in ("wait", "sleep") else [("running", f"Operation {name}: demo", 60, name, "running", None) for name in NAMES[:busy]] + ITEMS[1:]
        head = Image.open(io.BytesIO(s.draw_head(items, srv, air, load=LOAD))).convert("RGB")
        running = sum(i[0] == "running" for i in items)
        foot = Image.open(io.BytesIO(s.draw_foot(s.speech(m, srv, ITEMS[1][1]), running, SUBS if running else 0, HOURS, USED, air, PLANS))).convert("RGB")
        for _ in range(-(-int(sec * 1000) // ms)):
            im = Image.new("RGB", (320, 240))
            im.paste(head, (0, 0)); im.paste(Image.frombytes("RGB", (320, 140), raw[n * size:(n + 1) * size]), (0, 38)); im.paste(foot, (0, 178))
            out.append(im); n += 1
    return out


def sheet(images, cols, path):
    im = Image.new("RGB", (cols * 330 - 10, -(-len(images) // cols) * 250 - 10), "#888")
    for n, i in enumerate(images):
        im.paste(i, (n % cols * 330, n // cols * 250))
    im.save(path, optimize=True)


def gif(frames, path, ms=50):
    p = subprocess.Popen(["ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", "320x240", "-r", str(1000 // ms), "-i", "-",
                          "-vf", "split[a][b];[a]palettegen=max_colors=64[p];[b][p]paletteuse=dither=none:diff_mode=rectangle", path], stdin=subprocess.PIPE)
    p.communicate(b"".join(f.tobytes() for f in frames))
    assert p.returncode == 0


if __name__ == "__main__":
    pick = lambda night, part, m, a, at: film(night, part, (m, "calm", 1), (m, a, at))[-1]
    sheet([pick(0, 20, "work", "", 2), film(0, 35, ("ask", "", 1.6))[-1], film(0, 50, ("done", "", 1.6))[-1], film(0, 65, ("fail", "", 2))[-1],
           pick(0, 80, "wait", "plant", 9), pick(1, 20, "wait", "book", 4), pick(1, 40, "wait", "chase", 5), film(1, 55, ("sleep", "", 6))[-1],
           pick(1, 75, "idle", "dance", 4), Image.open(io.BytesIO(s.draw_list(ITEMS, ("green", ""), sel="b", air=light(0, 50), load=LOAD, info=INFO))).convert("RGB"),
           Image.open(io.BytesIO(s.draw_list(ITEMS, ("green", ""), sel="b", air=light(1, 50), load=LOAD, info=INFO))).convert("RGB"), pick(1, 90, "work", "sip", 4)], 4, R / "docs/moods.png")
    times = "0530 0615 0630 0642 0705 0740 0900 1220 1630 1715 1740 1756 1808 1825 1850 2300".split()
    sheet([film(0, 0, ("work", "sip", 1.2), at=datetime.strptime(f"2026-12-29 {t} +0700", "%Y-%m-%d %H%M %z"))[-1] for t in times], 4, R / "docs/day.png")
    o = lambda png: Image.open(io.BytesIO(png)).convert("RGB")
    air = light(0, 50), light(0, 97), light(1, 50)
    sheet([o(s.draw_list(ITEMS, ("green", ""), sel="b", air=air[0], info=INFO))]
          + [o(s.draw_thread(i, ITEMS, ("green", ""), a, info=INFO[i[3]])) for i, a in zip(ITEMS, air)], 4, R / "docs/threads.png")
    jobs = []
    for j in s.JOBS[1:]:
        JOBS = j,
        jobs.append(film(j in ("think", "lead"), 30, ("work", "calm", 8.6))[-1])
    JOBS = "any",
    sheet(jobs, 4, R / "docs/jobs.png")
    DOTS, WEAR = True, ("beanie", "5DB7F5")
    JOBS = "code",
    dark = film(1, 62, ("work", "calm", 5))
    JOBS = "any",
    dark += film(1, 62, ("ask", "", 3)) + film(1, 62, ("idle", "calm", 1), ("idle", "dance", 7)) + film(1, 62, ("wait", "calm", 1), ("wait", "book", 7)) + film(1, 62, ("sleep", "", 6))
    gif(dark, R / "docs/dots.gif")
    DOTS, WEAR = False, s.WEEK[1]
    timers = []
    for state, night, m, sec in (("1 0 0 0 0", 0, "idle", 3), ("2 0 400 0 1", 0, "work", 6), ("2 0 60 1 4", 0, "work", 6), ("2 5 900 0 0", 1, "wait", 6)):
        os.environ["TIMER"] = state  # see tools/sim/sim.cpp
        timers.append(film(night, 40, (m, "", sec))[-1])
    del os.environ["TIMER"]
    sheet(timers, 4, R / "docs/timer.png")
    robots = []
    for wear in (*s.WEEK, *((h, "2F7F97") for h in ("santa", "party", "propeller", "lunar", "hearts", "flowers", "pumpkin", "krathong"))):
        WEAR = wear
        robots.append(film(0, 25, ("idle", "calm", 1.2))[-1].crop((90, 44, 230, 178)))
    WEAR = s.WEEK[1]
    im = Image.new("RGB", (5 * 150 - 10, 3 * 144 - 10), "#888")
    for n, i in enumerate(robots):
        im.paste(i, (n % 5 * 150, n // 5 * 144))
    im.resize((im.width * 2, im.height * 2), 0).save(R / "docs/outfits.png", optimize=True)
    rooms = []
    for night, room in ((0, ("auto", s.WEEK[1][1])), (0, ("frog", "F4F4F4")), (0, ("santa", "4B5563")), (0, ("headphones", "9A5B33")),
                        (1, ("plain", "4B5563")), (1, ("wizard", "F4F4F4")), (1, ("beanie", "9A5B33")), (1, ("helmet", "4B5563"))):
        day = datetime(2026, 12, 29)
        WEAR = s.wears(room, day)
        im = film(night, 40, ("dress", "", 1.2))[-1]
        im.paste(Image.open(io.BytesIO(s.draw_room(room, light(night, 40), day))).convert("RGB"), (0, 178))
        rooms.append(im)
    WEAR = s.WEEK[1]
    sheet(rooms, 4, R / "docs/dressing.png")
    gif(film(0, 30, ("work", "calm", 2), ("work", "eureka", 3.2), ("done", "", 5), ("wait", "calm", 1), ("wait", "plant", 10.5))
        + film(1, 40, ("wait", "calm", 1), ("wait", "chase", 11), ("ask", "", 3), ("love", "", 2.5), ("sleep", "", 6)), R / "docs/onbit.gif")
    gif(film(0, 70, ("wait", "calm", 1), ("wait", "cat", 12), ("work", "", 6, 1)), R / "docs/garden.gif")
    JOBS = "code", "run", "read", "draw", "web", "write"
    gif(film(0, 30, ("work", "calm", 4, 1), ("work", "calm", 12, 2), ("work", "", 12, 3)) + film(1, 45, ("work", "", 12, 6)), R / "docs/sessions.gif")
