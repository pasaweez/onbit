"""Pictures and a clip of the clock mode, no board needed. It runs the same farm.h as the board.

  uv run --with pillow --no-project python tools/farm_film.py

Writes docs/farm.png and docs/farm.gif. Needs clang++ and ffmpeg."""
import calendar, pathlib, subprocess
from PIL import Image
R = pathlib.Path(__file__).parents[1]
SIM, PIX = R / "scratch/farm", R / "firmware/art/farm.pix"
PLACES = "field town river mine barn beach forest home".split()
SIZE = 320 * 240 * 3


def film(when, seconds, weeks=7, place=None, ms=100):
    """Frames from a local time such as "2026-12-31 17:20". place: go there at once, as button A does."""
    y, m, d, hh, mm = (int(v) for v in when.replace(" ", "-").replace(":", "-").split("-"))
    args = [calendar.timegm((y, m, d, hh, mm, 0)), seconds, ms, weeks, PLACES.index(place) if place else -1]
    raw = subprocess.run([SIM, PIX, *map(str, args)], stdout=subprocess.PIPE, check=True).stdout
    return [Image.frombytes("RGB", (320, 240), raw[i:i + SIZE]) for i in range(0, len(raw), SIZE)]


if __name__ == "__main__":
    SIM.parent.mkdir(exist_ok=True)
    subprocess.run(["clang++", "-std=c++17", "-O2", R / "tools/sim/farm.cpp", "-o", SIM], check=True)
    shots = [film("2026-12-31 09:12", 5)[-1], film("2026-12-31 10:30", 3, place="town")[-1], film("2026-12-31 17:20", 22, place="river")[-1],
             film("2026-12-31 14:30", 6, place="mine")[-1], film("2026-12-31 08:30", 6, place="barn")[-1], film("2026-12-31 15:30", 55, place="beach")[-1],
             film("2026-12-31 18:20", 13, place="forest")[-1], film("2026-12-31 19:55", 50, place="home")[-1], film("2026-12-31 22:20", 5)[-1]]
    sheet = Image.new("RGB", (980, 740), "#888")
    for i, im in enumerate(shots): sheet.paste(im, (i % 3 * 330, i // 3 * 250))
    sheet.save(R / "docs/farm.png", optimize=True)
    # picks, then walks to the first trip of this hour, at three times the speed
    clip = film("2026-12-31 16:02", 7) + film("2026-12-31 16:24", 105, ms=100)[560:880:3] + film("2026-12-31 19:30", 12, place="river")[::2] + film("2026-12-31 22:20", 4)
    p = subprocess.Popen(["ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", "320x240", "-r", "10", "-i", "-",
                          "-vf", "split[a][b];[a]palettegen=max_colors=128[p];[b][p]paletteuse=dither=none:diff_mode=rectangle", R / "docs/farm.gif"], stdin=subprocess.PIPE)
    p.communicate(b"".join(f.tobytes() for f in clip))
    assert p.returncode == 0
