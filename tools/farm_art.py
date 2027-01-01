"""Draws the places of the clock mode: one map (480x240 dots) and three rooms (160x120). One dot is 2x2 pixels on the board.

  uv run --with pillow --no-project python tools/farm_art.py

Writes firmware/art/farm.pix, which goes into the firmware, and scratch/farm_art.png, to look at. Run it after each change here.
All art is our own. Take nothing from a game: this repo is public.
The board draws what moves (firmware/src/farm.h): the robot, plants, animals, fish, and the sign. It walks on fixed paths, so when you
move a place here, move its path in WAY there too.

farm.pix: 256 colors of 3 bytes, the map, the empty home, the full home, the mine, then the letters of the date."""
import math, pathlib, random
from PIL import Image, ImageDraw, ImageFont
R = pathlib.Path(__file__).parents[1]
W, H = 480, 240
O = "5A3520"  # the dark edge of wood
# These colors change on the board: the window gets dark when the robot sleeps, and the three lights on the water take turns. Same numbers in farm.h.
SPECIAL = {"9ADCF5": 1, "BFE6F0": 2, "BFE6F1": 3, "BFE6F2": 4}
FIRST = 64  # colors before this one belong to farm.h
LETTERS = "0123456789 ADFJMNOSTWabcdeghilnoprtuvy"
FRUIT = [("E5484D", "FF9A8A"), ("F0A020", "FFE070"), ("8A4FC0", "C79AF0"), ("E8742A", "FFB060"), ("4A6FE0", "9AC0FF"), ("E05A9A", "FFB0D0")]
h = lambda s: tuple(int(s[i:i + 2], 16) for i in (0, 2, 4))


class Art:
    def __init__(s, w, k, base, seed=4):
        s.w, s.k, s.r = w, k, random.Random(seed)
        s.im = Image.new("RGB", (w, k), h(base)); s.d = ImageDraw.Draw(s.im)

    def dot(s, x, y, c):
        if 0 <= x < s.w and 0 <= y < s.k: s.im.putpixel((int(x), int(y)), h(c))

    def rect(s, x, y, w, k, c):
        if w >= 1 and k >= 1: s.d.rectangle([x, y, x + w - 1, y + k - 1], fill=h(c))

    def oval(s, x0, y0, x1, y1, c): s.d.ellipse([x0, y0, x1, y1], fill=h(c))

    def box(s, x, y, w, k, c, top=None, o=O):
        s.rect(x, y, w, k, o); s.rect(x + 1, y + 1, w - 2, k - 2, c)
        if top: s.rect(x + 1, y + 1, w - 2, 2, top)

    def ground(s, test, main, light, edge, amount=.07):
        ins = {(x, y) for x in range(s.w) for y in range(s.k) if test(x, y)}
        for x, y in sorted(ins):
            rim = any((x + a, y + b) not in ins and 0 <= x + a < s.w and 0 <= y + b < s.k for a, b in ((1, 0), (-1, 0), (0, 1), (0, -1)))
            s.dot(x, y, edge if rim else light if s.r.random() < amount else main)

    def path(s, test): s.ground(test, "D9B277", "EACB95", "B98A50")

    def tree(s, cx, cy, z=1.0, tones=("5CB548", "3C9440", "2A7338", "1F5A32")):
        s.oval(cx - 9, cy + 17, cx + 9, cy + 22, "4F8A3A")
        s.rect(cx - 3, cy + 8, 7, 13, O); s.rect(cx - 2, cy + 8, 5, 12, "8A5530"); s.rect(cx - 2, cy + 8, 2, 12, "A56A3A")
        balls = [(-7 * z, 3, 8 * z), (7 * z, 3, 8 * z), (0, -5 * z, 9 * z), (0, 5, 8 * z)]
        pts = {(x, y) for x in range(-20, 21) for y in range(-20, 21) if any((x - a) ** 2 + (y - b) ** 2 < r * r for a, b, r in balls)}
        for x, y in sorted(pts):
            rim = any((x + a, y + b) not in pts for a, b in ((1, 0), (-1, 0), (0, 1), (0, -1)))
            v = min(math.hypot(x - a + r * .35, y - b + r * .45) / r for a, b, r in balls) + s.r.random() * .22
            s.dot(cx + x, cy + y, tones[3] if rim else tones[0] if v < .5 else tones[1] if v < .95 else tones[2])

    def pine(s, cx, cy):
        s.oval(cx - 8, cy + 17, cx + 8, cy + 21, "4F8A3A"); s.box(cx - 2, cy + 12, 5, 8, "8A5530")
        for top, half in ((-16, 6), (-8, 8), (0, 10)):
            for j in range(13):
                w = int(half * j / 12); s.rect(cx - w - 1, cy + top + j, 2 * w + 3, 1, "1B4A38")
                if j < 12: s.rect(cx - w, cy + top + j, 2 * w + 1, 1, "2C7A50"); s.rect(cx - w, cy + top + j, max(1, w), 1, "46A062")

    def bush(s, x, y, berry=None):
        s.oval(x, y, x + 13, y + 9, "1F5A32"); s.oval(x + 1, y + 1, x + 12, y + 8, "3C9440"); s.oval(x + 2, y + 1, x + 8, y + 5, "5CB548")
        if berry: [s.rect(x + a, y + b, 2, 2, berry) for a, b in ((3, 3), (8, 2), (6, 6), (10, 5))]

    def flower(s, x, y, c):
        for a, b in ((1, 0), (0, 1), (2, 1), (1, 2)): s.dot(x + a, y + b, c)
        s.dot(x + 1, y + 1, "E8A030")

    def fence(s, x0, x1, y):
        for x in range(x0, x1, 12): s.rect(x, y, 3, 9, O); s.rect(x, y, 2, 8, "C98B52")
        for q in (2, 5): s.rect(x0, y + q, x1 - x0, 1, "C98B52"); s.rect(x0, y + q + 1, x1 - x0, 1, "8A5530")

    def post(s, x, y0, y1):
        for y in range(y0, y1, 10): s.rect(x, y, 3, 8, O); s.rect(x, y, 2, 7, "C98B52")
        s.rect(x + 1, y0, 1, y1 - y0, "8A5530")

    def rock(s, x, y, w, k):
        s.oval(x, y, x + w, y + k, "4A4650"); s.oval(x + 1, y + 1, x + w - 1, y + k - 1, "8A8794"); s.oval(x + 2, y + 1, x + w * .7, y + k * .6, "B4B1BC")

    def window(s, x, y, box="E05A9A"):
        s.box(x, y, 9, 9, "9ADCF5"); s.rect(x + 4, y, 1, 9, O); s.rect(x, y + 4, 9, 1, O); s.rect(x - 1, y + 9, 11, 2, box)

    def roof(s, x, y, w, k, c, dark, light):
        for j in range(k):
            inset = max(0, (8 - j) // 2); a, n = x + inset, w - 2 * inset
            s.rect(a, y + j, n, 1, "4A1F1C"); s.rect(a + 1, y + j, n - 2, 1, dark if j % 4 == 3 else c)
            if j % 4 != 3:
                for q in range(a + 2 + (j // 4 % 2) * 3, a + n - 2, 6): s.dot(q, y + j, dark)
            if j % 4 == 0:
                for q in range(a + 4 + (j // 4 % 2) * 3, a + n - 3, 6): s.dot(q, y + j, light)
        s.rect(x, y + k, w, 1, "4A1F1C")

    def planks(s, x, y, w, k, c, line):
        s.box(x, y, w, k, c)
        for q in range(y + 4, y + k - 1, 4): s.rect(x + 1, q, w - 2, 1, line)

    def shop(s, x, y, w, a, b, wall, goods):
        s.roof(x - 2, y - 10, w + 4, 12, "5B6FA8", "44547F", "8FA2D6"); s.box(x, y, w, 40, wall)
        s.box(x + 4, y + 2, w - 8, 8, "F2E2B8")
        for i, c in enumerate(goods): s.rect(x + 9 + i * 8, y + 4, 5, 3, c)
        for i in range(x - 2, x + w + 2):
            c = a if (i - x) // 5 % 2 else b; s.rect(i, y + 12, 1, 8, c); s.rect(i, y + 20, 1, 2 if (i - x) % 5 in (1, 2, 3) else 1, c)
        s.rect(x - 2, y + 11, w + 4, 1, O)
        s.box(x + 4, y + 25, w - 22, 11, "9ADCF5"); s.box(x + w - 14, y + 24, 10, 16, "8A4B2A"); s.dot(x + w - 7, y + 33, "FFD84A")
        for i, c in enumerate(goods): s.rect(x + 6 + i * 6, y + 31, 4, 4, c)


river = lambda y: 194 + 8 * math.sin(y * .03) + 2 * math.sin(y * .21)
sea = lambda x: 210 + 3 * math.sin(x * .05) + math.sin(x * .23)


def world():
    s = Art(W, H, "6FB84A"); r = s.r
    for _ in range(170):
        x, y = r.randrange(W), r.randrange(H)
        for _ in range(26): s.dot(x + r.gauss(0, 5), y + r.gauss(0, 2.5), "7EC655")
    for _ in range(640):
        x, y = r.randrange(W), r.randrange(H)
        for a, b in ((0, 0), (1, 1), (2, 0)): s.dot(x + a, y + b, "4F9A3C")
    for _ in range(90): s.flower(r.randrange(W), r.randrange(50, 170), r.choice(["FFFFFF", "FFD84A", "F59AC0"]))
    # sand, sea, river
    s.ground(lambda x, y: x > river(y) + 10 and y > 168 + 5 * math.sin(x * .06) + 2 * math.sin(x * .31), "EBD49A", "F6E6B8", "CFB070", .1)
    s.ground(lambda x, y: x > 156 + 3 * math.sin(y * .4) and y > sea(x) - 5, "D9BC7C", "EBD49A", "CFB070")
    s.ground(lambda x, y: x > 160 + 3 * math.sin(y * .4) and y > sea(x) or abs(x - river(y)) < 15, "4A9BD8", "58A8E2", "2F6FB0")
    for _ in range(150):
        y = r.randrange(H); x = r.randrange(162, W) if y > 216 else river(y) + r.randrange(-12, 7)
        s.rect(int(x), y, r.randrange(3, 7), 1, r.choice(["BFE6F0", "BFE6F1", "BFE6F2", "7CC4F0"]))
    for x in range(222, W): s.dot(x, sea(x) + 1, "FFFFFF" if (x // 5) % 3 else "BFE6F1")
    # roads. The robot walks on y = 127
    wob = lambda v: 1.5 * math.sin(v * .3) + math.sin(v * .9)
    lanes = (32, 70, 128), (90, 126, 178), (168, 126, 176), (250, 80, 128), (290, 126, 176)
    s.path(lambda x, y: 24 < x < 470 and 121 + wob(x) < y < 133 + wob(x + 40) or any(y0 < y < y1 and abs(x - cx - wob(y)) < 6 for cx, y0, y1 in lanes)
           or 247 < x < 288 and abs(y - (84 - (x - 250) * .6)) < 6 or 274 < x < 286 and 44 < y < 68)
    # bridge
    s.rect(174, 118, 42, 17, O); s.rect(174, 120, 42, 13, "B87840")
    for x in range(174, 216, 4): s.rect(x, 120, 1, 13, "8A5530")
    for y in (116, 133): s.rect(174, y, 42, 3, O); s.rect(174, y, 42, 2, "D9A066")
    # the farm
    for x, y in ((62, 26), (150, 28), (10, 92), (154, 88)): s.tree(x, y)
    s.planks(10, 44, 42, 28, "C98B52", "A56A3A"); s.roof(6, 22, 50, 23, "C8503C", "933328", "E8785A")
    s.box(40, 14, 8, 12, "A8A2A0", "C8C2BC")
    s.box(27, 54, 11, 18, "8A4B2A"); s.dot(35, 63, "FFD84A"); s.window(14, 53); s.window(41, 53)
    s.ground(lambda x, y: 68 <= x < 148 and 56 <= y < 102, "8A5A34", "9C6A40", "5F3A20")
    for k in range(6):
        for q in range(3):
            x, y = 71 + k * 13, 59 + q * 14; s.rect(x, y, 11, 10, "6B4226")
            for j in (2, 5, 8): s.rect(x, y + j, 11, 1, "55321C")
    s.rect(107, 38, 2, 18, O); s.rect(101, 43, 14, 2, O); s.box(103, 41, 10, 9, "4A6FE0"); s.box(104, 33, 8, 8, "F2D5A0"); s.rect(102, 32, 12, 2, "D9A030"); s.rect(105, 29, 6, 3, "D9A030"); s.dot(106, 36, O); s.dot(109, 36, O)
    # barn and field for the animals
    s.fence(66, 82, 142); s.fence(99, 152, 142); s.fence(6, 152, 228); s.post(150, 142, 234); s.post(4, 188, 234)
    s.planks(10, 156, 52, 34, "B8443A", "933328"); s.roof(6, 140, 60, 18, "7A4A3A", "5C342A", "A56A58")
    s.box(26, 166, 20, 24, "F5F0E0"); s.box(28, 168, 16, 22, "7A2E28")
    for k in range(16): s.dot(28 + k, 168 + k * 1.3, "F5F0E0"); s.dot(43 - k, 168 + k * 1.3, "F5F0E0")
    s.box(108, 152, 26, 8, "8A5530"); s.rect(109, 153, 24, 4, "F0C850"); s.rect(112, 152, 5, 1, "F0C850"); s.rect(121, 152, 7, 1, "FFE070")
    s.box(14, 198, 14, 11, "F0C850", "FFE070"); s.rect(20, 198, 1, 11, "C89830"); s.box(31, 202, 14, 11, "F0C850", "FFE070"); s.rect(37, 202, 1, 11, "C89830")
    # pier
    for x in range(164, 188, 4): s.rect(x, 166, 4, 13, O); s.rect(x, 167, 3, 10, "B87840"); s.rect(x, 167, 3, 1, "D9A066")
    for x in (172, 184): s.rect(x, 178, 3, 7, O)
    s.tree(152, 180, .8); s.bush(158, 150)
    # forest and mine
    for x, y in ((222, 20), (238, 14), (226, 48), (244, 40), (220, 80), (232, 104), (312, 64), (308, 112)): s.pine(x, y) if (x // 2) % 2 else s.tree(x, y, .9, ("4FA860", "338A50", "24693F", "17452C"))
    s.ground(lambda x, y: 254 + 3 * math.sin(y * .5) < x < 310 + 3 * math.sin(y * .4) and 4 + 4 * math.sin(x * .3) < y < 46, "8A8794", "9C99A6", "4A4650", .12)
    for x, y, w in ((260, 12, 14), (290, 10, 12), (258, 26, 10), (296, 28, 11), (278, 6, 10)): s.rock(x, y, w, 8)
    s.rect(269, 22, 22, 26, O); s.rect(271, 24, 18, 24, "1C1826"); s.rect(269, 22, 22, 3, "A56A3A"); s.rect(269, 22, 3, 26, "A56A3A"); s.rect(288, 22, 3, 26, "A56A3A")
    s.box(292, 38, 5, 7, "FFE070")
    s.box(232, 76, 9, 6, "8A5530"); s.oval(232, 73, 240, 78, "D9A066"); s.oval(234, 74, 238, 77, "A56A3A")
    s.bush(266, 80, "E5484D"); s.bush(296, 74, "8A4FC0")
    # town
    s.ground(lambda x, y: 324 + wob(y) < x < 480 and 64 + wob(x) < y < 122, "CFC3AE", "CFC3AE", "A3957C")
    for y in range(68, 120, 6):
        for x in range(328 + (y // 6 % 2) * 5, 478, 10): s.rect(x, y, 9, 5, r.choice(["D9CEBA", "C6B9A2", "D2C6B0"])); s.rect(x, y + 5, 9, 1, "B3A58C")
    s.tree(324, 40); s.tree(434, 30); s.tree(470, 28)
    s.shop(332, 32, 40, "C8503C", "F5F0E0", "E8C48C", ("E5484D", "3F9A3C", "F0A020")); s.shop(376, 32, 42, "3F9A3C", "F5F0E0", "D9CEE0", ("F59AC0", "FFD84A", "4A6FE0"))
    s.oval(332, 84, 374, 112, "6A6460"); s.oval(333, 84, 373, 108, "A8A2A0"); s.oval(337, 87, 369, 104, "4A9BD8")
    for x, y, c in ((341, 94, "BFE6F0"), (360, 96, "BFE6F1"), (347, 100, "BFE6F2")): s.rect(x, y, 5, 1, c)
    s.rect(350, 76, 6, 20, "6A6460"); s.rect(351, 76, 4, 19, "C8C2BC"); s.rect(346, 74, 14, 3, "A8A2A0")
    for a in (-1, 1):
        for k in range(8): s.dot(353 + a * (2 + k * 1.3), 72 - 3 * math.sin(k / 7 * 3.1) + k * 2.2, "FFFFFF"); s.dot(353 + a * (3 + k * 1.3), 72 - 3 * math.sin(k / 7 * 3.1) + k * 2.2, "BFE6F1")
    s.rect(384, 78, 2, 34, "3A3A48"); s.box(381, 70, 8, 9, "9ADCF5", o="3A3A48")
    s.rect(424, 72, 3, 34, O); s.rect(472, 72, 3, 34, O)
    for i in range(420, 479): c = "4A9BD8" if i // 6 % 2 else "F5F0E0"; s.rect(i, 66, 1, 11, c); s.rect(i, 77, 1, 2, c)
    s.rect(420, 65, 59, 1, O); s.box(422, 94, 55, 16, "B87840", "D9A066")
    for i in range(4):
        c = FRUIT[i]; s.box(425 + i * 13, 90, 12, 7, "8A5530")
        for k in range(3): s.rect(426 + i * 13 + k * 3, 88, 3, 3, c[0]); s.dot(426 + i * 13 + k * 3, 88, c[1])
    s.bush(330, 138); s.bush(400, 142, "F59AC0"); s.tree(440, 142); s.tree(356, 146, .8); s.tree(236, 142, .9)
    # beach
    for x, y in ((330, 172), (452, 178)):
        for k in range(20): s.rect(x + int(3 * math.sin(k * .1)), y + 14 - k, 3, 1, "A56A3A" if k % 4 else "7A4828")
        for a in (-1, 1):
            for lift in (0, 5):
                for k in range(13): s.rect(x + 1 + a * k, y - 6 - lift + int(k * k * .07) - (k < 5) * lift // 4, 2, 2, "2C8A4A" if lift else "46A862")
    s.oval(368, 178, 400, 192, "C9AE74"); s.rect(384, 164, 2, 24, O)
    for i in range(34):
        k = int(math.sqrt(max(0, 1 - ((i - 17) / 17) ** 2)) * 12); s.rect(368 + i, 168 - k, 1, k, "E5484D" if i // 6 % 2 else "FFFFFF")
    s.box(404, 186, 26, 12, "4A6FE0"); s.rect(405, 190, 24, 2, "FFFFFF"); s.rect(405, 194, 24, 2, "FFFFFF")
    for x, y, c in ((262, 196, "F59AC0"), (318, 200, "FFFFFF"), (350, 198, "F0A020"), (440, 200, "F59AC0"), (276, 184, "FFFFFF")): s.rect(x, y, 4, 2, c); s.rect(x + 1, y - 1, 2, 1, c)
    s.rock(236, 200, 14, 9); s.rock(246, 205, 10, 7)
    return s


def home(full):
    """Two pictures. The board shows a part of the full one for each thing that the robot has. The parts are in THINGS in farm.h."""
    s = Art(160, 120, "C98F58"); s.rect(0, 0, 160, 52, "E8C48C")
    for x in range(0, 160, 8): s.rect(x, 0, 2, 52, "DDB478")
    s.rect(0, 48, 160, 4, "8A5530"); s.rect(0, 52, 160, 1, O)
    for y in range(53, 120, 8):
        s.rect(0, y + 7, 160, 1, "A56A3A")
        for x in range((y * 7) % 34, 160, 34): s.rect(x, y, 1, 7, "A56A3A")
    s.box(6, 8, 22, 20, "9ADCF5"); s.rect(16, 9, 1, 18, O); s.rect(7, 17, 20, 1, O); s.rect(4, 6, 5, 24, "E05A9A"); s.rect(25, 6, 5, 24, "E05A9A")
    s.box(4, 38, 26, 22, "B87840", "EACB95"); s.box(8, 47, 8, 11, "A56A3A"); s.box(18, 47, 8, 11, "A56A3A")
    s.box(30, 36, 24, 24, "8A8F98", "C8CCD2"); s.box(34, 46, 16, 11, "3A2A28"); s.rect(37, 51, 10, 4, "F0A020"); s.rect(39, 53, 6, 2, "FFE070")
    s.box(35, 28, 14, 10, "C8503C", "E8785A"); s.rect(33, 31, 2, 2, O); s.rect(49, 31, 2, 2, O)
    s.box(120, 52, 36, 12, "8A5530", "B87840"); s.rect(121, 60, 34, 34, O); s.rect(122, 60, 32, 33, "4A6FE0"); s.rect(122, 60, 32, 9, "F5F0E0"); s.box(127, 58, 22, 8, "FFFFFF"); s.rect(122, 69, 32, 2, "9AC0FF")
    for x in range(126, 150, 8): s.rect(x, 77, 3, 3, "9AC0FF"); s.rect(x + 4, 85, 3, 3, "9AC0FF")
    s.rect(28, 114, 22, 6, "9A3B3B"); s.rect(29, 115, 20, 5, "D96A5A")
    if not full: return s
    s.box(34, 14, 34, 4, "B87840")
    for i in range(5): c = FRUIT[i]; s.box(36 + i * 6, 7, 5, 7, c[0]); s.dot(37 + i * 6, 9, c[1])
    s.oval(44, 74, 104, 110, "9A3B3B"); s.oval(47, 77, 101, 107, "D96A5A"); s.oval(54, 82, 94, 102, "F2C078")
    s.box(64, 82, 24, 14, "B87840", "D9A066"); s.rect(66, 96, 3, 6, O); s.rect(83, 96, 3, 6, O)
    s.box(70, 80, 12, 6, "FFFFFF"); s.rect(72, 81, 8, 3, "E5484D")
    s.box(76, 50, 34, 18, "4A9BD8", "BFE6F1"); s.rect(77, 64, 32, 3, "EACB95"); s.rect(105, 58, 1, 6, "3F9A3C"); s.rect(79, 60, 1, 4, "3F9A3C"); s.rect(76, 68, 34, 4, O)
    s.box(8, 92, 12, 12, "C8503C", "E8785A"); s.oval(4, 78, 23, 93, "2A7338"); s.oval(6, 79, 18, 89, "5CB548")
    s.box(120, 100, 34, 18, "8A5530")
    for i, c in enumerate("E5484D 4A6FE0 F0A020 3F9A3C 8A4FC0 E05A9A 4A9BD8".split()): s.rect(123 + i * 4, 103 + i % 3, 3, 13 - i % 3, c)
    s.oval(98, 110, 114, 118, "4A6FE0"); s.oval(100, 111, 112, 116, "9AC0FF"); s.oval(102, 109, 111, 115, "F0A020"); s.rect(101, 109, 4, 4, "F0A020"); s.dot(101, 108, "F0A020"); s.dot(104, 108, "F0A020"); s.rect(106, 109, 1, 3, "C87818")
    s.box(58, 26, 12, 14, "F2E2B8", o="8A5530"); s.rect(60, 34, 8, 4, "6FB84A"); s.rect(64, 29, 3, 3, "F0A020")
    return s


def mine():
    s = Art(160, 120, "4A4458"); r = s.r
    for _ in range(420): x, y = r.randrange(160), r.randrange(50, 120); s.rect(x, y, r.randrange(1, 4), 1, r.choice(["565068", "3E394C"]))
    s.ground(lambda x, y: y < 50 + 4 * math.sin(x * .12) + 2 * math.sin(x * .5), "2C2738", "373146", "1C1826", .1)
    for x, y in ((8, 10), (30, 24), (52, 8), (120, 52), (140, 48), (62, 32)): s.rock(x, y, 14, 9)
    for x in (18, 66): s.rect(x, 0, 5, 56, O); s.rect(x + 1, 0, 3, 55, "A56A3A")
    s.rect(14, 4, 62, 6, O); s.rect(14, 5, 62, 4, "A56A3A"); s.box(42, 12, 7, 9, "FFE070"); s.rect(45, 9, 1, 3, O)
    for y in (108, 114): s.rect(0, y, 160, 2, "8A8F98"); s.rect(0, y + 1, 160, 1, "5A5F68")
    for x in range(3, 160, 9): s.rect(x, 106, 4, 12, "6B4226")
    for y in (108, 114): s.rect(0, y, 160, 1, "B8BCC4")
    s.box(120, 94, 28, 16, "7A7F8A", "B8BCC4"); s.oval(124, 108, 131, 115, "2A2A34"); s.oval(138, 108, 145, 115, "2A2A34")
    for i, c in enumerate(("7CE0E8", "E05A9A", "F0A020", "7CE0E8", "8A4FC0")): s.rect(122 + i * 5, 90 + i % 2 * 2, 4, 4, c); s.dot(122 + i * 5, 90 + i % 2 * 2, "FFFFFF")
    for x, y, c, l in ((8, 62, "7CE0E8", "D0FAFF"), (142, 68, "8A4FC0", "C79AF0"), (34, 92, "E05A9A", "FFB0D0")):
        for a, k in ((0, 9), (4, 14), (8, 7)): s.rect(x + a, y + 14 - k, 4, k, O); s.rect(x + a, y + 15 - k, 3, k - 1, c); s.rect(x + a, y + 15 - k, 1, k - 2, l)
    return s


def letters():
    font = ImageFont.truetype(str(R / "mac/fonts/Jersey20-Regular.ttf"), 34); out = b""
    for ch in LETTERS:  # a width, then 28 rows of 24 dots
        im = Image.new("1", (24, 28)); d = ImageDraw.Draw(im); d.fontmode = "1"; d.text((0, 24), ch, font=font, fill=1, anchor="ls")
        out += bytes([round(font.getlength(ch))]) + im.tobytes()
    return out


if __name__ == "__main__":
    pics = [world().im, home(False).im, home(True).im, mine().im]
    index = {h(c): n for c, n in SPECIAL.items()}; palette = bytearray(768)
    for im in pics:
        for _, c in sorted(im.getcolors(99999), reverse=True):
            if c not in index: index[c] = FIRST + len(index) - len(SPECIAL)
    assert max(index.values()) < 256, "too many colors"
    for c, n in index.items(): palette[n * 3:n * 3 + 3] = bytes(c)
    data = bytes(palette) + b"".join(bytes(index[p] for p in im.getdata()) for im in pics) + letters()
    (R / "firmware/art/farm.pix").write_bytes(data)
    (R / "scratch").mkdir(exist_ok=True)
    o = Image.new("RGB", (490, 370), "#888")
    o.paste(pics[0], (0, 0))
    for i, im in enumerate(pics[1:]): o.paste(im, (i * 165, 248))
    o.resize((1470, 1110), 0).save(R / "scratch/farm_art.png")
    print(len(index), "colors,", len(data), "bytes")
