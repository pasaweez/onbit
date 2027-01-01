// The robot: a terminal that listens, sees and talks.
// It lives in one landscape: the header is the sky, the speech text is written in the ground.
// Every mood sets a target pose. The drawn pose follows it, so each change has in-between frames.
// Blink and gaze timing follow stack-chan/m5stack-avatar (MIT): blink each 2.5-4.4 s, gaze each 0.5-2.4 s.
#pragma once
#include <M5Unified.h>
#include "timer.h"

enum Mood { OFF, IDLE, WORK, ASK, WAIT, DONE_, FAIL, SLEEP, DRESS, LOVE, DIZZY };  // DRESS: stands still in the dressing room
static const char* MOODS[] = {"off", "idle", "work", "ask", "wait", "done", "fail", "sleep", "dress"};

static const int STAGE_Y = 38, STAGE_H = 140, PX = 6, GROUND = 126;
enum { C_SKY, C_BODY, C_GROUND, C_EYE, C_TEAL, C_AMBER, C_INK, C_RED, C_SOIL, C_PINK, C_WHITE, C_DIM, C_GREY, C_GREEN, C_BLUE, C_HILL };
// Noon, then night. mac/status.py mixes the sky, ground, bushes, hills, and clouds for the real sun, and draws its text on the same colors.
static const uint32_t PALETTE[2][16] = {
  {0xCFE9F3, 0xD6EDB9, 0x5FA777, 0x7EE8FF, 0x2F7F97, 0xFFB347, 0x0B1220, 0xE5484D,
   0x4A8C61, 0xF26B8F, 0xFFFFFF, 0x8A5A1E, 0x98A3AD, 0x1F9D61, 0x2F7FD0, 0xA9D3BF},
  {0x232A5C, 0xC4DDA6, 0x1E3A3A, 0x7EE8FF, 0x4C9DB5, 0xFFB347, 0x090D1E, 0xFF6166,
   0x152B2C, 0xFF8FAB, 0xF2F0E6, 0x7A5120, 0x8A93A8, 0x4CC98A, 0x6DB6FF, 0x2F3A72}};
static M5Canvas stage(&M5.Display);

// Pixel art: the scene is drawn on a grid of 160x70 dots, and each dot is 2x2 on the screen.
// Callers use screen coordinates. Everything snaps to the grid here, so all dots have one size.
struct Dots {
  static const int W = 160, H = STAGE_H / 2;
  uint8_t at[H][W];
  int floor = H;  // nothing is drawn from this row down: things come up from behind the ground
  static int half(float v) { return (int)floorf(v / 2 + .01f); }
  static int size(float v) { return max(1, (int)floorf(v / 2 + .5f)); }
  void dot(int x, int y, uint8_t c) { if (x >= 0 && y >= 0 && x < W && y < floor) at[y][x] = c; }
  void fillSprite(uint8_t c) { memset(at, c, sizeof(at)); }
  void box(int x, int y, int w, int h, uint8_t c) {
    const int x0 = max(0, x), x1 = min(W, x + w);
    for (int j = max(0, y); j < min(floor, y + h) && x1 > x0; j++) memset(at[j] + x0, c, x1 - x0);
  }
  void fillRect(float x, float y, float w, float h, uint8_t c) { if (w > 0 && h > 0) box(half(x), half(y), size(w), size(h), c); }
  void fillRoundRect(int x, int y, int w, int h, int, uint8_t c) { fillRect(x + 2, y, w - 4, h, c); fillRect(x, y + 2, w, h - 4, c); }
  void fillEllipse(float x, float y, float rx, float ry, uint8_t c) {
    if (rx <= 0 || ry <= 0) return;
    const int cx = half(x), cy = half(y), b = size(ry); const float a = size(rx) + .35f, k = b + .35f;
    for (int j = -b; j <= b; j++) { const int w = a * sqrtf(max(0.0f, 1 - j * j / (k * k))); box(cx - w, cy + j, 2 * w + 1, 1, c); }
  }
  void fillCircle(float x, float y, float r, uint8_t c) { fillEllipse(x, y, r, r, c); }
  void fillTriangle(float x0, float y0, float x1, float y1, float x2, float y2, uint8_t c) {
    const int ax = half(x0), ay = half(y0), bx = half(x1), by = half(y1), cx = half(x2), cy = half(y2);
    auto side = [](int ax, int ay, int bx, int by, int x, int y) { return (bx - ax) * (y - ay) - (by - ay) * (x - ax); };
    for (int y = min(ay, min(by, cy)); y <= max(ay, max(by, cy)); y++)
      for (int x = min(ax, min(bx, cx)); x <= max(ax, max(bx, cx)); x++) {
        const int p = side(ax, ay, bx, by, x, y), q = side(bx, by, cx, cy, x, y), r = side(cx, cy, ax, ay, x, y);
        if ((p >= 0 && q >= 0 && r >= 0) || (p <= 0 && q <= 0 && r <= 0)) dot(x, y, c);
      }
  }
  // Mixes two colors with an ordered pattern. amount: 0 none, 1 full.
  void dither(int y, float amount, uint8_t from, uint8_t to) {
    static const uint8_t bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    if (y < 0 || y >= H) return;
    for (int x = 0; x < W; x++) if (at[y][x] == from && (bayer[y & 3][x & 3] + .5f) / 16 < amount) at[y][x] = to;
  }
  // The dot theme: behind the robot is a print of round dots, one for each 4x4 pixels. 0 is no dot, 3 is the largest.
  // CLEAR in at[] means that nothing stands there, so the print shows.
  static const int PW = W / 2, PH = H / 2;
  static const uint8_t CLEAR = 255;
  uint8_t print[PH][PW];
  void showPrint() {
    static const uint8_t SHAPE[4][4] = {{0, 0, 0, 0}, {0, 2, 0, 0}, {0, 6, 6, 0}, {6, 15, 15, 6}};  // for each size, which pixels of the four rows are on
    uint8_t* out = (uint8_t*)stage.getBuffer();
    for (int y = 0; y < STAGE_H; y++) for (int x = 0; x < W; x++) {
      const uint8_t c = at[y / 2][x];
      if (c != CLEAR) { *out++ = c * 17; continue; }
      const uint8_t size = print[y / 4][x / 2], two = SHAPE[size][y & 3] >> (x & 1 ? 0 : 2), on = size > 1 ? C_HILL : C_SOIL;
      *out++ = (two & 2 ? on : C_SKY) << 4 | (two & 1 ? on : C_SKY);
    }
    stage.pushSprite(0, STAGE_Y);
  }
  void show() {  // two 4-bit dots are one byte
    uint8_t* out = (uint8_t*)stage.getBuffer();
    for (int y = 0; y < H; y++, out += W * 2) {
      for (int x = 0; x < W; x++) out[x] = at[y][x] * 17;
      memcpy(out + W, out, W);
    }
    stage.pushSprite(0, STAGE_Y);
  }
};
static Dots px;

static const char MAP[16][17] = {
  "................", "................", ".......aa.......", ".......dd.......",
  "..PPPPPPPPPPPP..", "..PSSSSSSSSSSP..", "..PSSSSSSSSSSP..", "..PSSSSSSSSSSP..",
  "..PSSSSSSSSSSP..", "..PSSSSSSSSSSP..", "..PSSSSSSSSSSP..", "..PPPPPPPPPPPP..",
  "....dd....dd....", "....dd....dd....", "................", "................"};

enum Eyes { OPEN, BLINK, HAPPY, SHUT, CROSS, WIDE };
enum Mouth { FLAT, TALK, SMILE, SMALL };
struct Pose {
  Eyes eyes = OPEN; Mouth mouth = FLAT;
  int gx = 0, gy = 0;                // gaze, in pixels of the mascot
  int lift = 0;                      // 1 or 2: this foot is off the ground
  char lamp = 'a';                   // antenna
  float armL = 0, armR = 0;          // 0 down, 1 at the head, 1.5 over the head
  float y = 0, dx = 0;               // up, sideways. The body never tilts, because a tilt breaks the pixels
  float tall = 1, zoom = 1, legs = 1; // height (the width does the opposite), size, legs 0 = sits
  float lap = 0;                     // laptop: 0 folded away, 1 open
};

static uint8_t ink(char c) {
  switch (c) {
    case 'P': return C_BODY; case 'c': return C_EYE; case 'd': return C_TEAL; case 'a': return C_AMBER;
    case 'r': return C_RED; case 'g': return C_GREEN; case 'x': return C_DIM; case 'p': return C_PINK; case 'b': return C_BLUE; case 'w': return C_WHITE; default: return C_INK;
  }
}

static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static float ease(float v) { v = clamp01(v); return v * v * (3 - 2 * v); }
static float part(float t, float period, float shift) { float v = t / period + shift; return v - floorf(v); }

// What the robot wears. mac/status.py picks one by the date, and gives C_TEAL ('d') the color of the day.
// Each row is centered. A letter is one dot, 'L' is the lamp of the antenna. The dark edge is added when it is drawn.
struct Hat { const char* name; bool antenna; uint8_t over; const char* rows[14]; };  // over: how many rows hang below the top of the head
static const Hat HATS[] = {
  {"plain", 1, 0, {}},
  {"cap", 0, 1, {"LL", "dddddddd", "dddwwddddddd", "ddwwdddddddddd", "dddddddddddddddd", "..........dddddddddddddddddddddddddd", "..........dddddddddddddddddddddddddd"}},
  {"helmet", 0, 1, {"ddLLdd", "dddwwddddddd", "dddwwddddddddddd", "ddwwdddddddddddddd", "dddddddddddddddddd", "dddddddddddddddddddddddd", "dddddddddddddddddddddddd"}},
  {"bow", 1, 1, {"ddddd........ddddd", "ddwdddd....ddwdddd", "dddddddddddddddddd", "dddddddkkkkddddddd", "dddddddddddddddddd", "ddddddd....ddddddd", "ddddd........ddddd"}},
  {"frog", 0, 1, {"wwwwww......wwwwww", "wwkkww......wwkkww", "wwkkwwddLLddwwkkww", "dddddddddddddddddddd", "dddddddddddddddddddddd", "ddddddppddddddppdddddd"}},
  {"beanie", 0, 2, {"LLLL", "LLLL", "dddddddddd", "dddwwddddddddd", "ddwwdddddddddddd", "dddddddddddddddddd", "wwwwwwwwwwwwwwwwwwwwww", "wwwwwwwwwwwwwwwwwwwwww", "wwwwwwwwwwwwwwwwwwwwww"}},
  {"headphones", 1, 12, {"dddddddddddddddddddddddddd", "dddddddddddddddddddddddddddddddddd", "dddddd............................dddddd", "dddd..................................dddd", "ddd....................................ddd", "ddd....................................ddd", "dddd......................................dddd", "dddddd..................................dddddd", "dwwddd..................................dddddd", "dwwddd..................................dddddd", "dddddd..................................dddddd", "dddddd..................................dddddd", "dddddd..................................dddddd", "dddd......................................dddd"}},
  {"wizard", 0, 1, {"LL", "dddd", "dddddd", "ddaadd", "ddaaaadd", "dddaaddd", "dddddddddd", "dddddddddddd", "aaaaaaaaaaaaaa", "dddddddddddddddddddddddddd", "dddddddddddddddddddddddddd"}},
  {"santa", 0, 2, {"rrrrrr", "rrrrrrrrrr", "rrrrrrrrrrrrrr", "......rrrrrrrrrrrrrrrrrr....", "......rrrrrrrrrrrrrrrrrrwwww", "......rrrrrrrrrrrrrrrr..wwww", "rrrrrrrrrrrrrrrrrr", "wwwwwwwwwwwwwwwwwwwwwwww", "wwwwwwwwwwwwwwwwwwwwwwww", "wwwwwwwwwwwwwwwwwwwwwwww"}},
  {"party", 0, 1, {"LLLL", "LLLL", "aa", "pppp", "pppp", "aaaaaa", "bbbbbbbb", "bbbbbbbb", "aaaaaaaaaa", "pppppppppppp", "pppppppppppp"}},
  {"propeller", 0, 1, {"rrrrrrrr....bbbbbbbb", "rrrrrrrrLLLLbbbbbbbb", "kk", "aaaarrrrbbbb", "aaaaarrrrrrbbbbb", "aaaaaarrrrrrbbbbbb", "aaaaaarrrrrrbbbbbb", "gggggggggggggggggggggg"}},
  {"hearts", 1, 1, {"pp.pp..............pp.pp", "ppppp..............ppppp", "ppppp..............ppppp", ".ppp................ppp.", "..p..................p..", "..k..................k..", "..k..................k..", "rrrrrrrrrrrrrrrrrrrrrrrrrr"}},
  {"lunar", 0, 1, {"LL", "aaaa", "rrrrrrrrrr", "rrrrrraarrrrrr", "rrrrrraaaarrrrrr", "rrrrrrrraarrrrrrrr", "rrrrrrrrrrrrrrrrrr", "aaaaaaaaaaaaaaaaaaaa", "aaaaaaaaaaaaaaaaaaaa"}},
  {"flowers", 1, 2, {".ww.....pp.....ww.....pp.....ww.", "wwww...pppp...wwww...pppp...wwww", "waaw...paap...waaw...paap...waaw", "waawgggpaapgggwaawgggpaapgggwaaw", "wwwwgggppppgggwwwwgggppppgggwwww", ".ww.....pp.....ww.....pp.....ww."}},
  {"pumpkin", 0, 1, {"gg", "gggg", "aaaaaaaaaa", "aaaaaaaaaaaaaa", "aaakkaaaaaakkaaa", "aaakkkaaaakkkaaa", "aaaaaaaaaaaaaaaaaa", "aaakakkkkkkkkakaaa", "aaaakkkakkkkaaaa", "aaaaaaaaaaaaaa"}},
  {"krathong", 0, 1, {"LL", "LL", "ww", "ww", "pp......ww......pp", "pppp..pp..pp..pppp", "ppppppppppppppppppppp.", "pwppppwppppwppppwppp", "gggggggggggggggggggggg", "gggggggggggggggggggg"}},
};
static const int HAT_COUNT = sizeof(HATS) / sizeof(HATS[0]);
static int wears = 0;
static uint32_t dayColor = 0x2F7F97;

static void bot(float cx, float base, const Pose& p, const Hat& hat) {
  char g[16][17];
  memcpy(g, MAP, sizeof(g));
  g[2][7] = g[2][8] = p.lamp;
  if (!hat.antenna) g[2][7] = g[2][8] = g[3][7] = g[3][8] = '.';
  const bool sits = p.legs < .2f;
  for (int side = 0; side < 2; side++) {
    if ((side ? p.armR : p.armL) < -.2f) continue;  // this hand is in front, on the pencil
    int top = 8 - (int)lroundf(4 * (side ? p.armR : p.armL)), end = top < 4 ? 5 : top + 1;
    for (int r = top; r <= end; r++) g[r][side ? 14 : 1] = 'd';
  }
  if (sits) for (int x = 0; x < 16; x++) g[12][x] = g[13][x] = '.';
  if (p.lift) { int x = p.lift == 1 ? 4 : 10; g[13][x] = g[13][x + 1] = '.'; }
  for (int ex : {5 + p.gx, 10 + p.gx}) {
    int y = 6 + p.gy;
    switch (p.eyes) {
      case OPEN:  g[y][ex] = g[y + 1][ex] = 'c'; break;
      case WIDE:  g[5][ex] = g[6][ex] = g[7][ex] = 'c'; break;
      case BLINK: g[y + 1][ex] = 'c'; break;
      case HAPPY: g[7][ex - 1] = g[6][ex] = g[7][ex + 1] = 'c'; break;
      case SHUT:  g[7][ex - 1] = g[7][ex] = g[7][ex + 1] = 'c'; break;
      case CROSS: g[6][ex - 1] = g[6][ex + 1] = g[7][ex] = g[8][ex - 1] = g[8][ex + 1] = 'c'; break;
    }
  }
  switch (p.mouth) {
    case TALK:  for (int x = 6; x < 10; x++) g[9][x] = g[10][x] = 'a'; break;
    case SMILE: g[9][5] = g[9][10] = 'a'; for (int x = 6; x < 10; x++) g[10][x] = 'a'; break;
    case SMALL: g[9][7] = g[9][8] = 'a'; break;
    default:    for (int x = 6; x < 10; x++) g[9][x] = 'a';
  }
  // Both sides of a cell use the same edge function, so a stretched body has no gaps.
  const float sy = p.tall * p.zoom, sx = (2 - p.tall) * p.zoom;
  auto rows = [&](float y) { return sits ? 12 - y : y >= 12 ? (14 - y) * (y > 14 ? 1 : p.legs) : 12 - y + 2 * p.legs; };
  auto Y = [&](float y) { return 2 * (int)lroundf((base - rows(y) * PX * sy) / 2); };
  auto X = [&](float x) { return 2 * (int)lroundf(cx / 2) + 2 * (int)lroundf((x - 8) * PX * sx / 2); };
  // The outline is one dot. The sides of the frame and the arms take the width that a wider outline would use.
  const int grow = max(0, 2 * (int)lroundf(PX * sx / 2) - 2);
  auto edge = [&](int x) { return X(x) + (x <= 2 ? -grow : x >= 14 ? grow : 0); };
  // All the dark edges first, so that no edge covers a fill.
  for (int fill = 0; fill < 2; fill++)
  for (int y = 0; y < 16; y++)
    for (int x = 0; x < 16; x++) {
      if (g[y][x] == '.') continue;
      const int x0 = edge(x), y0 = Y(y);
      const int w = edge(x + 1) - x0, h = Y(y + 1) - y0;
      if (w <= 0 || h <= 0) continue;  // a squashed row
      if (!fill) { px.fillRect(x0 - 2, y0, w + 4, h, C_INK); px.fillRect(x0, y0 - 2, w, h + 4, C_INK); continue; }
      px.fillRect(x0, y0, w, h, ink(g[y][x]));
      // Light comes from the top left.
      if (g[y][x] == 'P' && y == 4) px.fillRect(x0, y0, w, 2, C_WHITE);
      if (g[y][x] == 'P' && x == 2) px.fillRect(x0, y0, 2, h, C_WHITE);
      if (g[y][x] == 'P' && y == 11) px.fillRect(x0, y0 + h - 2, w, 2, C_GREY);
      if (g[y][x] == 'P' && x == 13) px.fillRect(x0 + w - 2, y0, 2, h, C_GREY);
      if (y == 2 && x == 7 && hat.antenna) px.fillRect(x0, y0, 2, 2, C_WHITE);
      if (g[y][x] == 'c' && p.eyes != SHUT && p.eyes != CROSS && (y == 0 || g[y - 1][x] != 'c')) px.fillRect(x0, y0, 2, 2, C_WHITE);
    }
  // The hat stretches with the head. Three of its dots are as wide as one square of the robot.
  int n = 0, len[14];
  for (; n < 14 && hat.rows[n]; n++) len[n] = strlen(hat.rows[n]);
  auto at = [&](int r, int k) {  // k: dots from the middle
    if (r < 0 || r >= n) return '.';
    const int i = k + len[r] / 2;
    return i < 0 || i >= len[r] ? '.' : hat.rows[r][i];
  };
  for (int r = -1; r <= n; r++)
    for (int k = -25; k <= 25; k++) {
      const char d = at(r, k);
      if (d == '.' && at(r - 1, k) == '.' && at(r + 1, k) == '.' && at(r, k - 1) == '.' && at(r, k + 1) == '.') continue;
      const float x = 8 + k / 3.0f, y = 4 + (r - n + hat.over) / 3.0f;
      const int x0 = X(x), y0 = Y(y);
      px.fillRect(x0, y0, max(2, X(x + 1 / 3.0f) - x0), max(2, Y(y + 1 / 3.0f) - y0), d == '.' ? (uint8_t)C_INK : ink(d == 'L' ? p.lamp : d));
    }
}

static void art(const char* const* rows, int n, int x, int y, int s, uint8_t c) {
  s = max(2, (s + 1) / 2 * 2); x = x / 2 * 2; y = y / 2 * 2;
  for (int r = 0; r < n; r++)
    for (int k = 0; rows[r][k]; k++)
      if (rows[r][k] == '#') px.fillRect(x + k * s, y + r * s, s, s, c);
}
static const char* const HEART[] = {".#.#.", "#####", "#####", ".###.", "..#.."};
static const char* const ZED[] = {"####", "..#.", ".#..", "####"};
static const char* const BANG[] = {"##", "##", "##", "..", "##"};
static const char* const STAR[] = {".#.", "###", ".#."};
static const char* const DROP[] = {".#.", ".#.", "###", "###"};
static const char* const NOTE[] = {"..##", "..#.", "..#.", "###.", "###."};
static const char* const BULB[] = {".###.", "#####", "#####", ".###."};
static const char* const CODE[3][5] = {{".#.", "#..", "#..", "#..", ".#."}, {"..#", "..#", ".#.", "#..", "#.."}, {"#..", ".#.", "..#", ".#.", "#.."}};

// What it does with its time. The first group is for a quiet or a waiting desk, the second is for work.
enum Act { CALM, STROLL, BALL, PLANT, BOOK, ROPE, DANCE, SNACK, CHASE, STRETCH, KNOCK, SWEAT, THINK, FRENZY, EUREKA, SIP, ACTS };
static const uint8_t SECONDS[ACTS] = {0, 5, 9, 10, 10, 8, 8, 9, 10, 5, 5, 4, 5, 4, 3, 5};

static bool night;
static bool dots;            // the dot theme: a dark print of dots in place of the landscape
static uint8_t thin() { return dots ? C_GREY : C_INK; }  // for a dark line with nothing behind it: on the dark theme nobody would see it
static float dayPart = .5f;  // 0 at the start of this day or night, 1 at its end
static float high = .8f;     // of the sun or the moon, 0 on the horizon, 1 over your head
static uint32_t want[16];    // the palette for this minute
static int load = 1;         // sessions that work now. Each number has its own way to work.
static int subs = 0;         // subagents that work now: one small robot for each, up to six
static float grown = 0;      // agent hours today: one flower for each hour, one tree for each ten
// What the sessions really do, up to six, from their tool calls. mac/status.py has the same order in JOBS.
enum Job { ANY, CODING, WRITE, DRAW, READ, WEB, RUN, PONDER, LEAD, TEST, ADVICE, LOOK, JOB_COUNT };
static uint8_t jobs[6];
static int jobCount = 0;
static bool catNow;          // tools/sim.cpp calls the cat with this
static int forced = -1;      // tools/sim.cpp picks the act with this

// One jump: crouch, fly, land. The body is long in the air and flat on the ground.
static void jump(float t, float period, float height, Pose& p) {
  const float v = part(t, period, 0);
  if (v < .22f) p.tall = 1 - .22f * sinf(v / .22f * 3.14f);
  else if (v < .8f) {
    const float q = (v - .22f) / .58f;
    p.y = 4 * height * q * (1 - q);
    p.tall = 1 + .13f * fabsf(1 - 2 * q);
  } else p.tall = 1 - .2f * sinf((v - .8f) / .2f * 3.14f);
}

// "SKY <night> <part 0-100> <height 0-100> <light 0-100> <sky> <ground> <bushes> <hills> <clouds> <1: dot theme>", colors in hex.
// The last number may be missing, so an old Mac script works with this firmware, and the other way round.
static bool setSky(const char* line) {
  unsigned n, p, h, light, c[5], print = 0;
  if (sscanf(line, "SKY %u %u %u %u %x %x %x %x %x %u", &n, &p, &h, &light, c, c + 1, c + 2, c + 3, c + 4, &print) < 9) return false;
  night = n; dots = print; dayPart = min(p, 100u) / 100.0f; high = min(h, 100u) / 100.0f;
  const float dark = 1 - min(light, 100u) / 100.0f;
  for (int i = 0; i < 16; i++) {
    want[i] = 0;
    for (int s = 0; s < 24; s += 8) {
      const int a = PALETTE[0][i] >> s & 255, b = PALETTE[1][i] >> s & 255;
      want[i] |= (uint32_t)(a + (b - a) * dark) << s;
    }
  }
  want[C_TEAL] = dayColor;
  static const uint8_t AIR[] = {C_SKY, C_GROUND, C_SOIL, C_HILL, C_WHITE};
  for (int k = 0; k < 5; k++) want[AIR[k]] = c[k] & 0xFFFFFF;
  return true;
}

// "JOB <one number for each session, up to six>". "JOB 0": not known.
static bool setJobs(const char* line) {
  uint8_t got[6]; int n = 0;
  for (const char* c = line + 3; *c == ' ' && n < 6; n++) {
    char* end; const long v = strtol(c + 1, &end, 10);
    if (end == c + 1 || v < 0 || v >= JOB_COUNT) return false;
    got[n] = v; c = end;
  }
  if (!n) return false;
  memcpy(jobs, got, n); jobCount = got[0] == ANY ? 0 : n;
  return true;
}

// "SKIN <number of the hat> <color of the day>"
static bool setSkin(const char* line) {
  unsigned n, c;
  if (sscanf(line, "SKIN %u %x", &n, &c) != 2 || n >= HAT_COUNT) return false;
  wears = n; want[C_TEAL] = dayColor = c & 0xFFFFFF;
  return true;
}

// The colors of the screen follow want[], so a new light never jumps.
static void fade(float dt) {
  static float now[48];
  static uint32_t set[16];
  static bool first = true;
  for (int i = 0; i < 16; i++) {
    uint32_t rgb = 0;
    for (int k = 0; k < 3; k++) {
      float& v = now[i * 3 + k]; const float to = want[i] >> 8 * k & 255;
      v = first ? to : v + max(-250 * dt, min(250 * dt, to - v));
      rgb |= (uint32_t)(v + .5f) << 8 * k;
    }
    if (first || rgb != set[i]) stage.setPaletteColor(i, set[i] = rgb);
  }
  first = false;
}

// A dance in four frames, like an old game: left, down, right, down. The body stays straight.
static void dance(float t, Pose& p) {
  const int frame = (int)(t / .19f) % 4, side = frame == 0 ? -1 : frame == 2 ? 1 : 0;
  p.eyes = HAPPY; p.mouth = SMILE; p.dx = side * 12;
  p.tall = side ? 1.05f : .86f; p.lift = side < 0 ? 2 : side > 0 ? 1 : 0;
  p.armL = side < 0 ? 1.5f : side ? 0 : .75f; p.armR = side > 0 ? 1.5f : side ? 0 : .75f;
}

// Rocks from foot to foot in four held frames.
static void sway(float t, float beat, int far, Pose& p) {
  const int frame = (int)(t / beat) % 4, side = frame == 0 ? -1 : frame == 2 ? 1 : 0;
  p.dx = side * far; p.lift = side < 0 ? 2 : side > 0 ? 1 : 0; p.tall = side ? 1.03f : .93f;
}

static void sky(float t) {
  px.fillSprite(C_SKY);
  const int x = 24 + dayPart * 272, y = 88 - high * 68;  // low, it is half behind the hills
  if (night) {
    for (int k = 0; k < 18; k++)
      if (sinf(t * (1 + k % 3 * .6f) + k * 2) > -.6f)
        px.fillRect((k * 71 + 13) % 316, (k * 37 + 5) % 88, 2, 2, k % 3 ? C_GREY : C_WHITE);
    const float s = part(t, 17, 0) * 20;  // a shooting star
    if (s < 1) for (int k = 0; k < 6; k++) px.fillRect(60 + s * 170 - k * 5, 8 + s * 46 - k * 1.4f, 3, 2, k < 2 ? C_WHITE : C_GREY);
    px.fillCircle(x, y, 13, C_WHITE);
    px.fillCircle(x - 6, y - 4, 11, C_SKY);
  } else {
    px.fillCircle(x, y, 13 + 2 * (sinf(t * 1.3f) > 0), C_AMBER);
    px.fillRect(x - 6, y - 8, 4, 2, C_WHITE); px.fillRect(x - 8, y - 6, 2, 4, C_WHITE);
    for (int k = 0; k < 3; k++) {
      const int cx = part(t, 90 + k * 25, k * .37f) * 420 - 60, cy = 14 + k * 21;
      px.fillRect(cx, cy + 8, 48, 6, C_WHITE);
      px.fillRect(cx + 6, cy + 4, 34, 4, C_WHITE);
      px.fillRect(cx + 14, cy, 16, 4, C_WHITE);
    }
  }
  for (int k = 0; k < 26; k++) px.dither(38 + k, k / 34.0f, C_SKY, C_HILL);  // haze
  px.fillEllipse(58, GROUND + 8, 100, 34, C_HILL);
  px.fillEllipse(268, GROUND + 8, 120, 46, C_HILL);
  for (int k = 0; k < 9; k++) px.dither(GROUND / 2 - 9 + k, k / 16.0f, C_HILL, C_GROUND);
  px.fillRect(0, GROUND, 320, STAGE_H - GROUND, C_GROUND);
  for (int k = 0; k < 15; k++) {  // grass moves with the wind
    const int gx = (k * 47 + 9) % 316, w = sinf(t * 1.6f + gx * .03f) > .2f;
    px.fillRect(gx, GROUND - 3, 2, 4, C_GROUND);
    px.fillRect(gx + 3 + w, GROUND - 6, 2, 7, C_GROUND);
  }
}

// The landscape of the dot theme: a hut in the snow, a moon, hills, and a slow wind. All of it is our own picture: take no
// character or scene from a game or a video, because this repo is public. One pine is ten agent hours. Flowers are too small for dots.
static void snowNight(float t) {
  static const uint8_t bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
  const int G = GROUND / 4;
  px.fillSprite(px.CLEAR);
  auto put = [](int x, int y, int size) { if (x >= 0 && y >= 0 && x < px.PW && y < px.PH) px.print[y][x] = size; };
  float hill[Dots::PW];
  for (int x = 0; x < px.PW; x++) {
    hill[x] = 20 + 5 * sinf(x * .075f + 2.2f) + 2.5f * sinf(x * .19f);
    const float bend = x * .055f + t * .12f + sinf(x * .1f - t * .07f);  // once for each column, because sinf() is slow on the board
    for (int y = 0; y < px.PH; y++) {
      const float b = (bayer[y & 3][x & 3] + .5f) / 16;
      const float v = y == G ? 2 : y > G ? .9f + .5f * sinf(x * .3f + y) : y > hill[x] ? (y - hill[x] < 1.2f ? 1.5f : .28f) : .75f * sinf(bend + y * .21f) - .15f;
      put(x, y, v > b + 1 ? 3 : v > b + .45f ? 2 : v > b);
    }
  }
  const int mx = 6 + dayPart * 68, my = 14 - high * 9;  // the moon goes its way by day too, because this theme is always dark
  for (int y = -4; y <= 4; y++) for (int x = -4; x <= 4; x++) {
    const int d = x * x + y * y, at = mx + x;
    if (d <= 17 && at >= 0 && at < px.PW && my + y <= hill[at]) put(at, my + y, d > 9 || (x + y * 2) % 5 ? 3 : 1);
  }
  static const int8_t AT[] = {72, 41, 62, 50, 77, 35}, TALL[] = {17, 11, 13, 9, 10, 8};
  for (int k = 0; k < 6 && grown >= 10 * (k + 1); k++) {
    for (int j = 0; j < TALL[k]; j++) {
      const int left = TALL[k] - j, w = left * .32f + left % 4 * .5f;
      for (int x = -w - 1; x <= w + 1; x++) put(AT[k] + x, G - 2 - j, abs(x) > w ? 0 : abs(x) == w ? 3 : 1 + (x + j) % 2);
    }
    put(AT[k], G - 1, 3);
  }
  const int L = 5, R = 27, TOP = 10;  // the hut: walls, and the top of the roof
  for (int x = L - 3; x <= R + 3; x++) {
    const int roof = TOP + abs(x - (L + R) / 2) / 2;
    for (int y = roof; y < G; y++) if (y <= roof + 1 || (x >= L && x <= R)) put(x, y, y <= roof + 1 || x == L || x == R ? 3 : 0);
  }
  for (int y = 7; y < 12; y++) for (int x = 21; x < 24; x++) put(x, y, x == 22 ? 1 : 3);  // chimney
  for (int y = 19; y < 25; y++) for (int x = 8; x < 15; x++) put(x, y, x == 8 || x == 11 || x == 14 || y == 19 || y == 21 || y == 24 ? 3 : 1);  // window
  for (int y = 20; y < G; y++) for (int x = 18; x < 24; x++) put(x, y, x == 18 || x == 23 || y == 20 ? 2 : 0);  // door
  for (int k = 0; k < 5; k++) { const float v = part(t, 7, k / 5.0f); put(22 + sinf(v * 5 + k) * 1.5f + v * 4, 6 - v * 8, v < .5f ? 3 : 2); }  // smoke
  for (int k = 0; k < 34; k++) { const float v = part(t, 9 + k % 5 * 2, k * .37f); put((int)(k * 23 + sinf(v * 7 + k) * 2 + v * 6) % px.PW, v * G, k % 3 ? 2 : 3); }  // snow
}

// The garden is a count that you can see. The last flower is as tall as the part of the hour that is done.
static void garden(float t, float dt) {
  static const int16_t FLOWER[] = {38, 282, 66, 254, 96, 226, 10, 310, 122, 198}, TREE[] = {22, 298, 54, 270, 84, 240};
  static const uint8_t col[] = {C_PINK, C_AMBER, C_WHITE, C_RED, C_BLUE};
  static float now;
  now += max(-6 * dt, min(6 * dt, grown - now));  // grows on the screen, also after a start
  for (int k = 0; k < 6; k++) {
    const float s = ease((now - 10 * (k + 1)) * 2 + .3f);
    if (s <= 0) break;
    const int x = TREE[k], h = (30 + k % 3 * 6) * s, w = 2 * (sinf(t * .8f + k) > .5f);
    px.fillRect(x - 2, GROUND - h, 4, h, C_DIM);
    px.fillCircle(x + w, GROUND - h, 15 * s, C_SOIL);
    px.fillCircle(x + w - 4, GROUND - h - 4, 8 * s, C_GROUND);
  }
  const float f = now >= 60 ? 10 : now - 10 * floorf(now / 10);
  for (int k = 0; k < 10; k++) {
    const float s = clamp01(f - k);
    if (s <= 0) break;
    const int x = FLOWER[k], h = 2 + (12 + k % 3 * 4) * s, w = 2 * (sinf(t * 1.6f + x * .03f) > .2f);
    px.fillRect(x, GROUND - h, 2, h, C_GREEN);
    if (s > .4f) px.fillRect(x - 2, GROUND - h / 2, 2, 2, C_GREEN);
    if (s < .8f) { px.fillRect(x + w, GROUND - h - 2, 2, 2, col[k % 5]); continue; }  // a bud
    px.fillRect(x + w - 2, GROUND - h - 4, 6, 2, col[k % 5]); px.fillRect(x + w, GROUND - h - 6, 2, 6, col[k % 5]);
    px.fillRect(x + w, GROUND - h - 4, 2, 2, col[k % 5] == C_AMBER ? C_WHITE : C_AMBER);
  }
}

static void sprite(const char* const* rows, int n, int x, int y, bool flip) {  // x is the middle, y the ground
  const int w = strlen(rows[0]);
  for (int r = 0; r < n; r++)
    for (int k = 0; k < w; k++)
      if (rows[r][flip ? w - 1 - k : k] != '.') px.fillRect((x / 2 - w / 2 + k) * 2, y - 2 * (n - r), 2, 2, ink(rows[r][flip ? w - 1 - k : k]));
}

// The helpers carry boxes from the left to the right and run back for more.
static void crew(float t, float dt) {
  static const char* const HELPER[] = {"...a...", "kkkkkkk", "kPPPPPk", "kckkkck", "kPPPPPk", "kkkkkkk"};
  static float here;
  here += max(-3 * dt, min(3 * dt, min(6, subs) - here));
  for (int k = 0; k < 6; k++) {
    const float s = clamp01(here - k);
    if (s <= 0) break;
    const float v = part(t, 7.5f + k % 3 * 1.7f, k * .37f + .1f);
    const bool right = v < .5f, step = part(t, .24f, k * .3f) < .5f;
    const int x = 16 + (right ? v * 2 : 2 - v * 2) * 288, y = STAGE_H - 2 + (1 - s) * 24;
    px.fillRect(x - 4 + (step ? 0 : 2), y - 2, 2, 2, C_TEAL); px.fillRect(x + (step ? 4 : 2), y - 2, 2, 2, C_TEAL);
    sprite(HELPER, 6, x, y - 2 - 2 * step, !right);
    if (right) {
      const int by = y - 24 - 2 * step;
      px.fillRect(x - 6, by, 12, 10, C_INK); px.fillRect(x - 4, by + 2, 8, 6, C_AMBER); px.fillRect(x - 4, by + 4, 8, 2, C_DIM);
    }
  }
}

// A cat comes by sometimes when the desk is quiet. Returns its x, or -1.
static int cat(float dt, bool quiet) {
  static const char* const WALK[2][8] = {
    {"..........a.a.", ".a........aaaa", "a.........akak", "a..aaaaaaaaapa", ".aaawaawaaaaa.", "..aaaaaaaaaa..", "..a.a....a.a..", ".a...a..a...a."},
    {"..........a.a.", "a.........aaaa", "a.........akak", "a..aaaaaaaaapa", ".aaawaawaaaaa.", "..aaaaaaaaaa..", "...aa....aa...", "...aa....aa..."}};
  static const char* const SIT[2][10] = {
    {"....a..a.", "....aaaa.", "....kaak.", "....aapa.", "...aaaw..", "..waaaw..", ".aaaaaa..", ".awaaa.a.", "a.aaaa.a.", "aa.aaaaa."},
    {"....a..a.", "....aaaa.", "....aaaa.", "....aapa.", "...aaaw..", "..waaaw..", ".aaaaaa..", ".awaaa.a.", "..aaaa.a.", "aaaaaaaa."}};
  static float x = -30, wait = 240, sits;  // the first visit is after four minutes
  if (catNow) { catNow = false; wait = 0; }
  if (x < -20) {
    if (!quiet || (wait -= dt) > 0) return -1;
    x = -20; sits = 24;
  }
  const bool in = x < 62 && sits > 0, out = sits <= 0 || !quiet;
  const float t = sits * 2;
  if (out) sits = 0;
  if (in && !out) x += 34 * dt; else if (out) x -= (quiet ? 34 : 90) * dt; else sits -= dt;  // runs away when work starts
  if (x < -20) { x = -30; wait = 480 + random(600); return -1; }
  if (!in && !out) sprite(SIT[part(t, 5, 0) < .12f], 10, x, GROUND + 6, false);
  else sprite(WALK[part(x, 14, 0) < .5f], 8, x, GROUND + 6, out);
  return x;
}

static void bubble(int x, int y, int s, uint8_t c) {
  px.fillRoundRect(x, y, 6 * s, 7 * s + 2, s, c);
  px.fillTriangle(x + 2, y + 6 * s, x + 2 * s, y + 7 * s, x - s, y + 9 * s, c);
  art(BANG, 5, x + 2 * s, y + s + 1, s, C_INK);
}

// The robot does one job for as long as the session does. dir: 1 has the tools on the right, -1 on the left.
// t: seconds with this tool. out: 0 to 1, the arm brings the tool up.
static const float SHEET = 9.5f;       // seconds for one page or one picture
static float fresh(float t) { return clamp01((t - SHEET + .6f) * 2); }  // then a new sheet comes down over the old one
static float tipX, tipY;               // the point of the pencil or the brush: from the middle of the robot, over the ground
static const float LINE = 1.6f;        // seconds for one line of the test list. It has four, and then a short look at all of them
static int testLine(float t) { return part(t, LINE * 5, 0) * 5; }
static bool robotAsks(float t) { return part(t, 6, 0) < .4f; }  // then the owl answers
static void jobPose(Job job, float t, float out, float dt, int dir, Pose& p) {
  auto tip = [&](float x, float y) { const float f = t < .1f ? 1 : 1 - expf(-dt * 14); tipX += (x - tipX) * f; tipY += (y - tipY) * f; };
  float work = 0, rest = 0;  // the arm with the tool, and the other one
  p.mouth = SMALL; p.y = 0; p.gx = 1; p.gy = 0;
  switch (job) {
    case WRITE:  p.gy = 1; p.gx = (int)(t * 1.6f) % 3 - 1; work = out > .5f ? -.5f : 0; { const int d = fresh(t) > 0 ? 0 : min(111.0f, t * 13); tip(d % 28 * 2 - 28, 36 - d / 28 * 9 + (int)(t * 6) % 2 * 2); } break;
    case DRAW:   {  // the arm is as high as the brush, and the paint starts at the brush
      const float v = t / 1.8f, q = v - (int)v;
      if (fresh(t) > 0) tip(92, 86);  // ready for the next picture
      else if (v < 1) tip(62 + 30 * fabsf(1 - 2 * part(t, .6f, 0)), 86 - 34 * q); else if (v < 2) tip(52 + 50 * q, 46);
      else if (v < 3) tip(88, 76); else if (v < 4) tip(62 + 16 * fabsf(1 - 2 * part(t, .5f, 0)), 46 + 14 * q); else tip(50, 62);
      work = (tipY - 42) / 24; if (v > 4) { p.mouth = SMILE; p.eyes = HAPPY; }
      break;
    }
    case READ:   p.legs = 0; p.gy = 1; p.gx = (int)(t * 1.6f) % 3 - 1; break;
    case WEB:    work = part(t, 3, 0) < .5f ? .75f : 1; p.gy = part(t, 3, 0) < .5f; break;
    case RUN:    work = part(t, .9f, 0) < .3f ? .25f : .6f; p.eyes = part(t, 7, 0) > .8f ? WIDE : p.eyes; break;
    case PONDER: work = 1; p.gy = -1; p.gx = part(t, 5, 0) < .7f ? 1 : 0; p.mouth = FLAT; break;
    case LEAD:   work = 1; rest = part(t, 1.6f, 0) < .5f ? .8f : .2f; p.mouth = part(t, .5f, 0) < .5f ? TALK : SMALL; break;
    case TEST:   { const int k = testLine(t); work = k > 3 ? .5f : 1.6f - .5f * k; p.gy = k > 1 && k < 4; if (k > 3) p.eyes = HAPPY; break; }
    case ADVICE:
      if (robotAsks(t)) { work = part(t, .8f, 0) < .5f ? .5f : .8f; p.mouth = part(t, .4f, 0) < .5f ? TALK : SMALL; }
      else p.tall *= part(t, 1.2f, 0) < .3f ? .95f : 1;  // it nods
      break;
    case LOOK:   { const float q = part(t, 3.2f, 0); work = .75f; p.eyes = q < .25f ? WIDE : p.eyes; p.gy = q > .6f; p.mouth = q > .7f ? SMILE : SMALL; break; }
    default:     p.lap = 1; p.gy = 1; p.gx = (int)(t * 1.4f) % 3 - 1; p.y = part(t, .26f, 0) < .5f ? 0 : 1; return;
  }
  (dir > 0 ? p.armR : p.armL) = work < 0 ? work : work * out; (dir > 0 ? p.armL : p.armR) = rest * out;
  if (dir < 0 && job != WRITE && job != READ) p.gx = -p.gx;
}

static void jobTools(Job job, float t, float out, int cx, int G, int hand, int dir) {
  auto box = [&](int from, int y, int w, int h, uint8_t c) { px.fillRect(dir > 0 ? cx + from : cx - from - w, y, w, h, c); };
  auto side = [&](int from) { return cx + dir * from; };
  switch (job) {
    case WRITE: {  // a page that fills with words
      px.fillRect(cx - 36, G - 44, 72, 46, C_INK); px.fillRect(cx - 34, G - 42, 68, 42, C_WHITE);
      const int done = min(112.0f, t * 13);
      for (int k = 0; k < 4; k++) {
        const int y = G - 36 + k * 9, x = max(0, min(28, done - k * 28));
        for (int i = 0; i < x; i++) if ((i * 5 + k * 3) % 7) px.fillRect(cx - 28 + i * 2, y, 2, k ? 2 : 4, k ? C_GREY : C_BLUE);
      }
      if (const float s = fresh(t)) { px.fillRect(cx - 34, G - 42, 68, 42 * s, C_WHITE); if (s < 1) px.fillRect(cx - 34, G - 42 + 40 * s, 68, 2, C_GREY); }
      const int x = cx + tipX, y = G - tipY;
      for (int i = 0; i < 13; i++) px.fillRect(x + i * 2, y - 2 - i * 2, 6, 4, i ? i > 10 ? C_PINK : C_AMBER : C_INK);
      px.fillRect(x + 10, y - 20, 12, 12, C_INK); px.fillRect(x + 12, y - 18, 8, 8, C_TEAL);  // the hand
      break;
    }
    case DRAW: {  // a picture in four steps: sky, hill, sun, house
      const float v = t / 7.2f;
      box(54, G - 36, 4, 38, C_DIM); box(98, G - 36, 4, 38, C_DIM); box(48, G - 36, 60, 4, C_DIM);
      box(48, G - 90, 60, 54, C_INK); box(50, G - 88, 56, 50, C_WHITE);
      box(50, G - 88, 56, 34 * clamp01(v * 4), C_EYE);
      if (v > .25f) box(50, G - 54, 56 * clamp01(v * 4 - 1), 16, C_GREEN);
      if (v > .5f) px.fillCircle(side(88), G - 76, 7 * clamp01(v * 4 - 2), C_AMBER);
      if (v > .75f) { const float s = clamp01(v * 4 - 3); box(60, G - 46 - 14 * s, 20, 14 * s, C_RED); if (s == 1) { box(58, G - 64, 24, 4, C_INK); box(68, G - 54, 6, 8, C_AMBER); } }
      const float s = fresh(t);
      if (s > 0) { box(50, G - 88, 56, 50 * s, C_WHITE); if (s < 1) box(50, G - 88 + 48 * s, 56, 2, C_GREY); }
      for (int i = 0; i <= 20; i++) box(40 + (tipX - 40) * i / 20, hand + 6 + (G - tipY - hand - 6) * i / 20, 4, 4, thin());
      box(tipX - 2, G - tipY - 2, 8, 8, v < .25f || s > 0 ? C_EYE : v < .5f ? C_GREEN : v < .75f ? C_AMBER : C_RED);
      break;
    }
    case READ: {
      const float turn = part(t, 2.6f, 0);
      px.fillRect(cx - 38, G - 22, 76, 24, C_INK);
      px.fillRect(cx - 36, G - 20, 34, 20, C_BLUE); px.fillRect(cx + 2, G - 20, 34, 20, C_BLUE);
      px.fillRect(cx - 36, G - 26, 34, 6, C_WHITE); px.fillRect(cx + 2, G - 26, 34, 6, C_WHITE);
      if (turn < .22f) { const float r = turn / .22f * 3.14f; px.fillTriangle(cx - 4, G - 24, cx + 4, G - 24, cx + cosf(r) * 34, G - 26 - sinf(r) * 22, C_WHITE); }
      px.fillRect(cx - 8, G - 14, 16, 8, C_AMBER);
      break;
    }
    case WEB: {  // a globe that turns, under a magnifying glass
      const int gx = side(82), gy = G - 44;
      box(78, G - 18, 8, 16, C_DIM); box(64, G - 4, 36, 6, C_INK);
      px.fillCircle(gx, gy, 30, C_INK); px.fillCircle(gx, gy, 27, C_BLUE);
      for (int k = 0; k < 5; k++) {
        const float at = part(t, 7, k / 5.0f) * 2 - 1, wide = sqrtf(1 - at * at);  // thin at the edge
        const int up = (k * 13) % 5 * 8 - 16; const float room = sqrtf(1 - up * up / 729.0f);
        px.fillEllipse(gx + at * 22 * room, gy + up, 9 * wide * room, 5, C_GREEN);
      }
      px.fillRect(gx - 14, gy - 18, 8, 4, C_WHITE);
      const int mx = side(60), my = hand - 6;
      for (int i = 0; i < 5; i++) px.fillRect(mx - dir * (8 + i * 3) - 2, my + 8 + i * 3, 6, 6, thin());
      px.fillCircle(mx, my, 13, C_INK); px.fillCircle(mx, my, 9, C_EYE); px.fillRect(mx - 6, my - 6, 4, 4, C_WHITE);
      break;
    }
    case RUN: {  // a console: the robot hits the button, and lines come out
      const bool down = part(t, .9f, 0) < .3f;
      box(46, G - 88, 72, 54, C_INK); box(48, G - 86, 68, 8, C_GREY);
      for (int k = 0; k < 3; k++) px.fillRect(side(82) - 30 + k * 8, G - 84, 4, 4, k == 0 ? C_RED : k == 1 ? C_AMBER : C_GREEN);
      const int n = t / .9f;
      for (int k = 0; k < 4; k++) {
        const int w = k == 3 && down ? 6 : 14 + (n + k) * 11 % 34;
        px.fillRect(side(82) - 30, G - 72 + k * 9, 4, 4, C_AMBER); px.fillRect(side(82) - 22, G - 72 + k * 9, w, 4, (n + k) % 5 ? C_GREEN : C_WHITE);
      }
      box(50, G - 34, 64, 36, C_INK); box(52, G - 32, 60, 32, C_GREY);
      box(38, G - 30, 14, 32, C_INK); { const int top = max(G - 36, min(G - 30, hand + 12)); box(40, top, 12, G - 28 - top, C_RED); }  // under the hand
      for (int k = 0; k < 3; k++) box(62 + k * 14, G - 22, 8, 8, (n + k) % 3 ? C_GREEN : C_AMBER);
      break;
    }
    case PONDER: {
      for (int k = 0; k < 2; k++) px.fillCircle(side(50 + k * 12), 44 - k * 10, (3 + k * 2) * out, C_WHITE);
      const int bx = side(92); px.fillEllipse(bx, 20, 34 * out, 16 * out, C_WHITE);
      if (out == 1) for (int k = 0; k < 3; k++) px.fillRect(bx - 16 + k * 13, 18 - 4 * ((int)(t * 2.5f) % 4 == k), 6, 6, thin());
      break;
    }
    case LEAD: {  // a megaphone for the helpers
      box(44, hand - 2, 8, 12, C_INK);
      for (int i = 0; i < 6; i++) { box(50 + i * 4, hand - 4 - i * 2, 4, 16 + i * 4, C_INK); box(50 + i * 4, hand - 2 - i * 2, 4, 12 + i * 4, i > 4 ? C_WHITE : C_AMBER); }
      if (part(t, .5f, 0) < .5f) for (int k = -1; k < 2; k++) for (int i = 0; i < 3; i++) box(80 + i * 4, hand + 2 + k * 14 + k * i * 3, 4, 4, C_RED);
      break;
    }
    case TEST: {  // a list on a board: each line runs, then gets a check
      static const char* const CHECK[] = {"....#", "...##", "#.##.", "###..", ".#..."};
      const int now = testLine(t);
      box(58, G - 14, 6, 16, C_DIM); box(104, G - 14, 6, 16, C_DIM);
      box(46, G - 92, 76, 80, C_INK); box(48, G - 90, 72, 76, C_AMBER); box(52, G - 84, 64, 66, C_WHITE);
      box(74, G - 96, 20, 10, C_INK); box(76, G - 94, 16, 6, C_GREY);
      for (int k = 0; k < 4; k++) {
        const int y = G - 80 + k * 15, x = side(84) - 28;  // the list reads from left to right on both sides
        if (k < now) art(CHECK, 5, x, y, 2, C_GREEN);
        else if (k > now || part(t, .4f, 0) < .5f) px.fillRect(x + 2, y + 2, 6, 6, k == now ? C_AMBER : C_GREY);
        px.fillRect(x + 16, y + 2, 26 + k * 7 % 12, 6, k < now ? C_GREEN : k == now ? C_INK : C_GREY);
      }
      if (now < 4) { const int y = G - 77 + now * 15; for (int i = 0; i <= 8; i++) box(38 + i, hand + 6 + (y - hand - 6) * i / 8, 6, 4, thin()); }
      break;
    }
    case LOOK: {  // a photo in the hand, and then the next one
      const int n = (int)(t / 3.2f) % 3, y = G - 84 + (part(t, 3.2f, 0) < .06f ? 4 : 0);
      box(54, y + 6, 72, 74, C_INK); box(56, y + 8, 68, 70, C_GREY);  // more photos behind it
      box(48, y, 72, 74, C_INK); box(50, y + 2, 68, 70, C_WHITE); box(54, y + 6, 60, 48, n == 2 ? C_PINK : C_EYE);
      if (n == 0) {  // mountains
        px.fillCircle(side(100), y + 18, 6, C_AMBER);
        px.fillTriangle(side(58), y + 53, side(74), y + 20, side(90), y + 53, C_BLUE); px.fillTriangle(side(80), y + 53, side(96), y + 32, side(112), y + 53, C_GREEN);
        box(54, y + 48, 60, 6, C_GREEN);
      } else if (n == 1) {  // a boat
        box(54, y + 40, 60, 14, C_BLUE); box(82, y + 14, 4, 22, C_INK); px.fillTriangle(side(88), y + 14, side(88), y + 32, side(102), y + 32, C_RED);
        box(68, y + 34, 32, 4, C_AMBER); box(72, y + 38, 24, 6, C_AMBER);
      } else art(HEART, 5, side(84) - 20, y + 12, 8, C_RED);
      box(44, hand + 2, 12, 10, C_INK); box(46, hand + 4, 8, 6, C_PINK);  // the hand on the edge
      break;
    }
    case ADVICE: {  // an owl on a post that knows more
      static const char* const OWL[] = {"a..........a", "aaa......aaa", "aaaaaaaaaaaa", "awwwwaawwwwa", "wwkkwaawkkww", "wwkkwrrwkkww", "awwwwrrwwwwa", "aaaaaaaaaaaa",
        "aawwwwwwwwaa", "aawawwawwaaa", "aawwwwwwwwaa", ".aawwwwwwaa.", "..rr....rr.."};
      static const char* const WHY[] = {".###.", "#...#", "...#.", "..#..", ".....", "..#.."};
      const bool asks = robotAsks(t);
      box(80, G - 16, 20, 18, C_INK); box(82, G - 14, 16, 16, C_DIM); box(60, G - 20, 60, 6, C_INK);
      const bool shut = part(t, 3.1f, 0) < .06f;
      const int left = side(90) - 24, top = G - 72 + (!asks && part(t, .5f, 0) < .5f ? 2 : 0);  // it moves when it talks
      for (int fill = 0; fill < 2; fill++) for (int r = 0; r < 13; r++) for (int k = 0; k < 12; k++) {
        const char d = OWL[r][k];
        if (d == '.') continue;
        if (fill) px.fillRect(left + k * 4, top + r * 4, 4, 4, ink(shut && r == 4 && d == 'k' ? 'w' : d));
        else px.fillRect(left + k * 4 - 2, top + r * 4 - 2, 8, 8, C_INK);  // the thin edge
      }
      if (out < 1) break;
      const int bx = side(asks ? 58 : 90), by = 18;
      px.fillRoundRect(bx - 16, by - 16, 32, 26, 4, C_WHITE);
      if (asks) { box(48, by + 8, 6, 4, C_WHITE); box(46, by + 12, 4, 4, C_WHITE); art(WHY, 6, bx - 5, by - 9, 2, C_INK); }
      else {  // an idea
        box(88, by + 10, 6, 4, C_WHITE);
        px.fillCircle(bx, by - 6, 7, C_AMBER); px.fillRect(bx - 4, by + 2, 8, 4, C_INK);
      }
      break;
    }
    default: break;
  }
}

// The time in large digits on the left. The robot sits on the right.
static void timerFace(uint32_t now) {
  static const uint8_t DIGIT[10][7] = {{14, 17, 17, 17, 17, 17, 14}, {4, 12, 4, 4, 4, 4, 14}, {14, 17, 1, 6, 8, 16, 31}, {30, 1, 1, 14, 1, 1, 30}, {2, 6, 10, 18, 31, 2, 2},
    {31, 16, 30, 1, 1, 17, 14}, {14, 16, 16, 30, 17, 17, 14}, {31, 1, 2, 4, 4, 8, 8}, {14, 17, 17, 14, 17, 17, 14}, {14, 17, 17, 15, 1, 1, 14}};
  static const char* const TOMATO[] = {"....gg....", "..gggggg..", ".rrrggrrr.", "rrwrrrrrrr", "rwrrrrrrrr", "rrrrrrrrrr", "rrrrrrrrrr", ".rrrrrrrr.", "..rrrrrr.."};
  static const char* const CUP[] = {"..w..w....", ".w..w.....", "..w..w....", "wwwwwwww..", "wwwwwwwwww", "wwwwwwww.w", "wwwwwwwwww", ".wwwwww...", "gggggggg.."};
  static const char* const GLASS[] = {"kkkkkkkkk", ".kwwwwwk.", ".kaaaaak.", "..kaaak..", "...kak...", "..kwawk..", ".kwaaawk.", ".kaaaaak.", "kkkkkkkkk"};
  static const char* const WATCH[] = {"...kkk...", "....k..k.", "..kkkkk..", ".kwwkwwk.", "kwwwkwwwk", "kwwwkkkwk", "kwwwwwwwk", ".kwwwwwk.", "..kkkkk.."};
  const uint32_t s = timer.shown(now), m = min(s / 60, (uint32_t)999);
  const bool off = (timer.state == T_PAUSE || timer.state == T_RING) && now % 1000 > 600;  // blinks
  const int d = m > 99 ? 4 : 6, y0 = 8;
  char text[8]; snprintf(text, sizeof text, "%u:%02u", (unsigned)m, (unsigned)(s % 60));
  for (int fill = 0; fill < 2 && !off; fill++) {
    int x = 10;
    for (const char* c = text; *c; c++) {
      auto cell = [&](int i, int j) { fill ? px.fillRect(x + i * d, y0 + j * d, d, d, night ? C_WHITE : C_INK) : px.fillRect(x + i * d - 4, y0 + j * d - 4, d + 8, d + 8, C_SKY); };  // the edge keeps the sun and the moon away
      if (*c == ':') { cell(0, 2); cell(0, 4); x += 2 * d; continue; }
      for (int j = 0; j < 7; j++) for (int i = 0; i < 5; i++) if (DIGIT[*c - '0'][j] >> (4 - i) & 1) cell(i, j);
      x += 6 * d;
    }
  }
  const bool up = !TIMES[timer.item];
  sprite(timer.rest ? CUP : timer.pomodoro() ? TOMATO : up ? WATCH : GLASS, 9, 20, 78, false);
  if (timer.state == T_PICK)  // where this choice is in the list
    for (int k = 0; k < TIME_COUNT; k++) { const int s = k == timer.item ? 12 : 4; px.fillRect(46 + k * 14 - s / 2, 70 - s / 2, s, s, C_INK); if (s > 4) px.fillRect(48 + k * 14 - s / 2, 72 - s / 2, 8, 8, C_AMBER); }
  else if (!up) {
    const uint32_t all = timer.length(); const float f = timer.state == T_RING ? 1 : clamp01((float)timer.spent(now) / all);
    px.fillRect(38, 64, 124, 12, C_INK); px.fillRect(40, 66, 120, 8, C_GREY); if (f > .01f) px.fillRect(40, 66, 120 * f, 8, timer.rest ? C_GREEN : C_AMBER);
  }
  if (timer.pomodoro() && timer.state != T_PICK)  // the parts that are done, up to four
    for (int k = 0; k < (timer.rounds ? (timer.rounds - 1) % 4 + 1 : 0); k++) { px.fillRect(38 + k * 14, 82, 10, 10, C_INK); px.fillRect(40 + k * 14, 84, 6, 6, C_RED); }
}

static void drawMascot(Mood mood, uint32_t since) {
  static float x = 160, goal = 160, tallV;
  static uint32_t blinkAt, gazeAt, actAt, last, deskAt;
  static int wasLoad = 1;
  static float desks, jug, ball;  // 0 to 1: the two desks, the windows in the air, and the ball under it come and go
  // One thing at a time: the tool of a job, or JOB_COUNT + an act. It comes up, and goes down before the next one or a walk.
  static int thing, thingDir;
  static float out, clock, heldA, heldU;
  static int gx, gy, act, before, sinceKnock;
  static Mood was = OFF;
  static Pose c;  // what is on the screen
  const uint32_t now = millis();
  const float t = (now % 3600000) / 1000.0f, age = (now - since) / 1000.0f;
  const float dt = min((now - last) / 1000.0f, .1f);
  last = now;
  // With a timer the robot reads with you, eats in a break, and still gets up when an agent calls.
  const bool timed = timer.state != T_OFF && mood != DRESS, waits = mood == WAIT;
  if (timed && (mood == WORK || mood == WAIT || mood == SLEEP)) mood = IDLE;
  const int plan = !timed ? forced : timer.state != T_RUN ? (int)CALM : timer.rest ? (int)SNACK : (int)BOOK;
  clock += dt;
  if (clock > SHEET && (thing == WRITE || thing == DRAW)) clock = 0;

  fade(dt);

  // Choose what to do: a calm pause, then one act, never the same one twice in a row.
  const bool free = mood == IDLE || mood == WAIT;
  static float actLen = 2;
  if (mood != was) {
    if (was != OFF) tallV -= 3.5f;  // every change starts with a small crouch
    was = mood; act = CALM; actAt = now; actLen = 1.5f; goal = 160;
  }
  static int wasPlan = -1;
  if (plan != wasPlan) { wasPlan = plan; if (timed) actLen = 0; }
  if ((free || mood == WORK) && now - actAt > actLen * 1000) {
    actAt = now;
    if (plan >= 0) act = plan;
    else if (act != CALM) act = CALM;
    else {
      if (mood == WAIT && ++sinceKnock > 2) { act = KNOCK; sinceKnock = 0; }
      else if (mood == WORK && load > 2) act = before == SWEAT ? FRENZY : SWEAT;
      else do act = free ? random((long)STROLL, (long)KNOCK) : random((long)SWEAT, (long)ACTS); while (act == before);
      before = act;
    }
    actLen = act == CALM ? 2.5f + random(3500) / 1000.0f : SECONDS[act];
    if (act == STROLL) goal = x > 160 ? 70 + random(50) : 200 + random(50);
    else if (free && act != CALM) goal = 135;  // room for a thing on the right
  }
  if (mood == WORK && load != wasLoad) { tallV -= 3.5f; goal = 160; act = CALM; actAt = deskAt = now; actLen = 3; }
  wasLoad = load;
  const bool two = mood == WORK && load == 2, many = mood == WORK && load > 2;
  const bool known = mood == WORK && jobCount && !(many && now % 12000 >= 9000), juggles = many && !known;  // with three or more: one job for 9 s, a short juggle, the next job
  if (known) act = CALM;  // a real job has one pose
  if (two && act == CALM && now >= deskAt) { deskAt = now + (known ? 9000 : 3800) + random(2200); goal = goal == 92 ? 228 : 92; }  // runs to the other desk
  const bool right = two && goal > 160;
  const Job job = known ? (Job)jobs[(many ? now / 12000 : right) % jobCount] : ANY;
  const int dir = right ? -1 : 1;
  if (known && !two) goal = job == CODING || job == WRITE || job == READ ? 160 : 130;
  if (juggles) goal = 160;
  if (juggles && load > 3) goal = 160 + sinf(t * .8f) * 34;  // rolls on a ball
  if (timed) goal = 214;
  const float a = (now - actAt) / 1000.0f, u = a / actLen;

  if (now > blinkAt + 160) blinkAt = now + 2500 + random(1900);
  if (now > gazeAt) { gazeAt = now + 500 + random(1900); gx = random(3) - 1; gy = random(4) == 0; }
  Pose p;
  p.eyes = now >= blinkAt ? BLINK : OPEN;
  p.gx = gx; p.gy = gy;
  p.tall = 1 + .018f * sinf(t * 1.9f);  // breath, 3.3 s

  const float bug = act == CHASE ? a : 0;  // butterfly by day, firefly by night
  float bx = 0, by = 0;
  if (act == CHASE) {
    bx = 160 + sinf(bug * .9f) * 95; by = 21 + sinf(bug * 2.3f) * 13;
    if (u < .72f) goal = 160 + sinf(bug * .9f) * 70;
  }
  const bool loud = mood == ASK || mood == DONE_ || mood == FAIL || mood == LOVE || mood == DIZZY;
  const bool far = fabsf(goal - x) > 2 && (!loud || timed) && !(juggles && load > 3), walking = far && (!thing || act == CHASE);
  if (fabsf(goal - x) > 2 && (walking || !far)) x += (goal > x ? 1 : -1) * min(fabsf(goal - x), (two ? 105 : act == CHASE ? 75 : 55) * dt);
  if (walking) {
    const float s = part(t, two ? .24f : .36f, 0);
    p.lift = s < .5f ? 1 : 2; p.gx = goal > x ? 1 : -1; p.gy = 0;
    p.y = fabsf(sinf(s * 6.28f)) * 4;
    p.armL = s < .5f ? .5f : 0; p.armR = s < .5f ? 0 : .5f;
  }

  bool props = false;  // the act has started and its things are on the stage
  if (loud) {
    switch (mood) {
      case ASK:
        jump(age, .62f, 17, p); p.gx = p.gy = 0; p.eyes = part(t, 1.3f, 0) < .5f ? WIDE : OPEN;
        p.armR = part(t, .36f, 0) < .5f ? 1.5f : .8f; p.armL = 2.3f - p.armR;
        p.mouth = part(t, .4f, 0) < .5f ? TALK : FLAT; p.lamp = part(t, .5f, 0) < .5f ? 'r' : 'x';
        break;
      case DONE_:  // sees it, crouches, jumps three times, then dances
        p.gx = p.gy = 0; p.lamp = 'g';
        if (age < .55f) { p.eyes = WIDE; p.tall = age < .25f ? 1.08f : .74f; }
        else if (age < 3.6f) { jump(age - .55f, .76f, 20, p); p.eyes = HAPPY; p.mouth = SMILE; p.armL = p.armR = 1.5f; }
        else dance(age, p);
        break;
      case FAIL:
        p.dx = part(t, .12f, 0) < .5f ? 2 : -2; p.eyes = CROSS; p.gx = p.gy = 0; p.tall = .93f + .05f * sinf(t * 9);
        p.lamp = part(t, .4f, 0) < .5f ? 'r' : 'x';
        break;
      case LOVE:
        p.eyes = HAPPY; p.mouth = SMILE; p.lamp = 'p';
        if (since % 3 == 0) sway(t, .22f, 6, p);                                                       // sways
        else if (since % 3 == 1) { p.dx = sinf(t * 34) * 3; p.tall = .9f; p.armL = p.armR = .6f; }     // giggles
        else { jump(age, .6f, 16, p); p.armL = p.armR = 1.2f; }                                        // jumps
        break;
      default:  // DIZZY
        p.eyes = CROSS; p.gx = 0; p.mouth = TALK; sway(t, .16f, 10, p);
    }
  } else if (mood == SLEEP) {
    if (!far) {
      p.legs = age > 1.8f ? 0 : 1; p.gx = 0;
      if (age < 1.8f) { p.eyes = SHUT; p.mouth = TALK; p.tall = 1.12f; p.armL = p.armR = 1.4f; }  // yawns first
      else { p.eyes = SHUT; p.mouth = SMALL; p.lamp = 'x'; p.tall = .97f + .05f * sinf(t * 1.4f); }
    }
  } else if (juggles) {
    props = act != CALM;
    const float s = sinf(t * 7.5f);
    p.gy = -1; p.gx = s > .4f ? 1 : s < -.4f ? -1 : 0; p.armL = .55f - s * .35f; p.armR = .55f + s * .35f;
    p.tall = .97f + .04f * fabsf(s); p.mouth = act == FRENZY ? TALK : SMALL; p.lamp = part(t, .5f, 0) < .5f ? 'a' : 'x';
    if (load > 3) {  // small, on a ball, and its feet never stop
      p.zoom = 2 / 3.0f; p.y = 28 * ball; p.lift = part(t, .24f, 0) < .5f ? 1 : 2;
      p.eyes = part(t, 2.6f, 0) < .3f ? WIDE : p.eyes;
    }
  } else if (known && !far) {
    p.lamp = part(t, .8f, 0) < .5f ? 'a' : 'x';
    if (thing == job && thingDir == dir) jobPose(job, clock, ease(out), dt, dir, p);
  } else if (mood == WORK && !far) {
    p.lap = !two; p.gy = 1; p.gx = (int)(t * 1.4f) % 3 - 1;  // reads along the line
    p.mouth = SMALL; p.lamp = part(t, .8f, 0) < .5f ? 'a' : 'x'; p.y = part(t, .26f, 0) < .5f ? 0 : 1;
    props = act != CALM;
    switch (act) {
      case SWEAT:  p.eyes = u > .5f && u < .8f ? SHUT : p.eyes; p.armR = u > .45f && u < .8f ? 1.1f : 0; p.tall = .93f; break;
      case THINK:  p.gy = -1; p.gx = u < .5f ? 1 : -1; p.dx = u < .5f ? 4 : -4; p.mouth = FLAT; p.y = 0; break;
      case FRENZY: p.eyes = WIDE; p.dx = sinf(t * 45) * 1.5f; p.tall = .92f + .05f * sinf(t * 26); p.mouth = FLAT; p.lamp = 'r'; break;
      case EUREKA: jump(a, .7f, a < .7f ? 14 : 0, p); if (a > .7f) p.tall = 1; p.eyes = a < 1 ? WIDE : HAPPY; p.mouth = SMILE; p.lamp = 'g'; p.armR = 1.5f; p.gy = 0; break;
      case SIP:    p.armR = u > .25f && u < .75f ? 1 : .3f; p.eyes = u > .3f && u < .9f ? HAPPY : OPEN; p.y = 0; break;
      default: break;
    }
  } else if (free && (!far || act == CHASE)) {
    props = act != CALM;
    switch (act) {
      case BALL: {
        const float v = part(a, .8f, 0), h = 4 * v * (1 - v);
        if (u < .75f) { p.gx = 1; p.gy = h < .5f; p.armR = h * .8f; p.tall = .96f + .06f * h; p.eyes = OPEN; }
        else { p.gx = 1; p.gy = 0; p.eyes = WIDE; p.mouth = TALK; p.armR = p.armL = 1; p.tall = 1.05f; }  // it got away
        break;
      }
      case PLANT:
        p.gx = 1; p.gy = u < .75f; p.armR = u < .7f ? .9f : 0; p.dx = u < .7f ? 4 : 0;
        if (u > .75f) { p.eyes = HAPPY; p.mouth = SMILE; p.armL = p.armR = 1; }
        break;
      case BOOK:
        p.legs = 0; p.gy = 0; p.gx = (int)(a * 1.6f) % 3 - 1; p.mouth = SMALL;
        if (u > .55f && u < .75f) { p.eyes = WIDE; p.mouth = TALK; p.tall = 1.07f; }  // a good part
        break;
      case ROPE:
        jump(a, .66f, 13, p); p.armL = p.armR = .35f; p.gx = p.gy = 0; p.mouth = SMILE;
        break;
      case DANCE: dance(a, p); break;
      case SNACK:  // it eats a battery
        p.legs = 0; p.gx = 1; p.gy = 0; p.armR = .7f;
        if (u < .8f) p.mouth = part(a, .3f, 0) < .5f ? TALK : SMALL;
        else { p.eyes = HAPPY; p.mouth = SMILE; p.lamp = 'g'; p.tall = 1.08f; p.armR = 0; }
        break;
      case CHASE:
        p.gx = bx > x + 12 ? 1 : bx < x - 12 ? -1 : 0; p.gy = -1;
        if (u < .72f) { p.armR = p.gx > 0 ? 1.3f : .3f; p.armL = p.gx < 0 ? 1.3f : .3f; }
        else { p.gx = 0; p.mouth = SMILE; p.eyes = WIDE; }  // it sits on the antenna: do not move
        break;
      case STRETCH:
        if (u < .6f) { p.tall = 1.16f; p.armL = p.armR = 1.5f; p.eyes = SHUT; p.mouth = u > .25f ? TALK : SMALL; }
        else if (u < .8f) { p.tall = .86f; p.dx = sinf(t * 38) * 2; p.eyes = SHUT; }
        else { p.eyes = HAPPY; p.mouth = SMILE; }
        break;
      case KNOCK:  // comes to the glass and taps
        p.zoom = u < .85f ? 4 / 3.0f : 1;  // whole dots for each cell
        p.gx = p.gy = 0; p.eyes = part(a, 2, 0) < .85f ? OPEN : BLINK;
        p.armR = part(a, .5f, 0) < .5f && u < .7f ? 1.1f : .7f; p.mouth = u > .7f ? SMILE : SMALL; p.tall = 1;
        break;
      default: break;
    }
  }

  // The drawn pose follows the target. The height is a spring, so it goes too far and comes back.
  const float f = 1 - expf(-dt * 16), quick = 1 - expf(-dt * 38), slow = 1 - expf(-dt * 9);
  for (int k = 0; k < 4; k++) {
    const float h = dt / 4;
    tallV += ((p.tall - c.tall) * 420 - tallV * 20) * h;
    c.tall += tallV * h;
  }
  c.tall = min(1.22f, max(.68f, c.tall));
  c.armL += (p.armL - c.armL) * f; c.armR += (p.armR - c.armR) * f;
  c.y += (p.y - c.y) * quick; c.dx += (p.dx - c.dx) * quick;
  c.zoom += (p.zoom - c.zoom) * slow; c.legs += (p.legs - c.legs) * f; c.lap += (p.lap - c.lap) * slow;
  desks += ((two && !known) - desks) * slow; jug += (juggles - jug) * slow; ball += ((juggles && load > 3) - ball) * slow;
  c.eyes = p.eyes; c.mouth = p.mouth; c.gx = p.gx; c.gy = p.gy; c.lift = p.lift; c.lamp = p.lamp;

  int next = known && !far ? job : props ? (int)JOB_COUNT + act : 0;
  if (next == thing && thingDir == dir) {
    out = min(1.0f, out + dt * 4); heldA = a; heldU = u;
  } else if ((out -= dt * 5) <= 0 && (c.lap < .2f || next <= CODING || next > JOB_COUNT)) { thing = next; thingDir = dir; out = clock = 0; }
  out = max(0.0f, out);

  if (dots) snowNight(t);
  else { sky(t); garden(t, dt); }
  const int cx = x + c.dx, G = GROUND + 2;
  const float base = G - c.y;
  auto handY = [&](float arm) { return (int)(G - (36 + 6 * lroundf(4 * arm)) * c.tall * c.zoom - c.y); };  // the row where bot() draws it
  const int hand = handY(c.armR), rise = (1 - ease(out)) * 96, headY = G - (c.legs * 12 + 68) * c.tall * c.zoom - c.y;
  px.fillEllipse(cx, G + 4, max(10.0f, 40 * c.zoom - c.y), 4, C_SOIL);

  auto rope = [&](bool front) {  // from hand to hand: down in front, under the feet when they are high, and up behind the body
    const float v = part(heldA, .66f, .75f);
    if (thing - JOB_COUNT != ROPE || front != (v < .25f || v >= .75f)) return;
    for (int k = 0; k <= 20; k++) { const float q = k / 10.0f - 1; px.fillRect(cx + q * 44, hand + 6 + (1 - q * q) * (v < .5f ? G - 4 - hand : 78) * out * sinf(v * 6.28f), 3, 3, C_RED); }
  };
  rope(false);
  if (ball > .1f) {  // the ball turns with the way it rolls
    const int by = G - 12 * ball; const float r = x / 14;
    px.fillCircle(cx, by, 16 * ball, C_INK); px.fillCircle(cx, by, 14 * ball, C_PINK);
    for (int k = 0; k < 3; k++) px.fillCircle(cx + cosf(r + k * 2.09f) * 8 * ball, by + sinf(r + k * 2.09f) * 8 * ball, 3 * ball, C_WHITE);
  }
  const int guest = cat(dt, free || mood == SLEEP);
  if (guest > 0 && c.eyes == OPEN && act == CALM) { c.gx = -1; c.gy = 1; }  // looks at the cat
  bot(cx, base, c, HATS[mood == SLEEP && c.legs < .2f ? 0 : wears]);  // asleep it has a nightcap

  auto laptop = [&](int lx, float open) {  // the back of a laptop. It opens and folds.
    if (open < .06f) return;
    const int h = 2 * (int)(15 * open);
    px.fillRect(lx - 36, G - 4 - h, 72, h, C_INK);
    if (h > 6) { px.fillRect(lx - 34, G - 2 - h, 68, h - 2, C_GREY); px.fillRect(lx - 34, G - 2 - h, 68, 2, C_WHITE); }
    if (h > 20) px.fillRect(lx - 4, G - 4 - h / 2 - 4, 8, 8, C_AMBER);
    px.fillRect(lx - 44, G - 4, 88, 6, C_INK);
  };
  laptop(cx, c.lap);
  if (thing && thing < JOB_COUNT && out > 0) {
    px.floor = (G + 2) / 2;
    jobTools((Job)thing, clock, ease(out), cx, G + rise, handY(thingDir > 0 ? c.armR : c.armL) + rise, thingDir);
    px.floor = px.H;
  }
  laptop(92, desks); laptop(228, desks);
  if (desks > .8f && mood == WORK)
    for (int d = 0; d < 2; d++) for (int k = 0; k < 3; k++) {  // both jobs go on. The one with the robot is faster.
      const int lx = d ? 228 : 92; const bool here = fabsf(x - lx) < 20; const float v = part(t, here ? 1.6f : 4.5f, k / 3.0f + d * .2f);
      if (v < .85f) art(CODE[(k + d) % 3], 5, lx + (here ? (k - 1) * 22 + (k > 0 ? 38 : -46) : (k - 1) * 26 - 6), (here ? 78 : 84) - v * 76, 4, d ? C_RED : C_BLUE);
    }
  if (jug > .15f) {  // one window in the air for each session, up to six
    static const uint8_t col[] = {C_BLUE, C_RED, C_GREEN, C_AMBER, C_PINK, C_TEAL};
    const int n = min(6, max(3, load)); const float turn = (.38f * n + .5f) * (act == FRENZY ? .75f : 1);
    static float phase; phase = part(phase + dt / turn, 1, 0);
    const int hx = 56 * c.zoom + 6, hy = G - 50 * c.zoom - c.y;
    for (int k = 0; k < n; k++) {
      const float v = part(phase, 1, (float)k / n), q = part(v * 2, 1, 0), dir = v < .5f ? 1 : -1;
      const int wx = cx + dir * (q * 2 - 1) * hx, wy = hy - 4 * q * (1 - q) * (hy - 13), w = 2 * (int)(10 * jug), h = 2 * (int)(8 * jug);
      px.fillRect(wx - w / 2 - 2, wy - h / 2 - 2, w + 4, h + 4, C_INK);
      px.fillRect(wx - w / 2, wy - h / 2, w, h, C_WHITE);
      px.fillRect(wx - w / 2, wy - h / 2, w, 4, col[k]);
      if (jug > .8f) { px.fillRect(wx - 7, wy, 10, 2, C_GREY); px.fillRect(wx - 7, wy + 4, 6, 2, C_GREY); }
    }
  }
  static bool typed; static float typeFrom, typeTo = -9, typeX;  // the first letters fly up one by one, and the last ones go out one by one
  const bool typing = mood == WORK && c.lap > .8f && act != THINK && act != SIP;
  if (typing) { if (!typed) typeFrom = t; typeTo = t; typeX = cx; }
  typed = typing;
  if (typeFrom > t) typeFrom = typeTo = 0;  // t starts again each hour
  if (t - typeTo < .4f) {
    const float pace = act == FRENZY ? 1.3f : 3.2f;
    for (int k = 0; k < 6; k++) {
      const float v = part(t, pace, k / 6.0f);
      const int side = k % 2 ? 1 : -1;
      const float born = t - v * pace;
      if (v < .85f && born >= typeFrom && k < 6 - (t - typeTo) * 15) art(CODE[k % 3], 5, typeX + side * (64 + (k * 13) % 34) - 6, 104 - v * 100, 4, k % 3 == 0 ? C_BLUE : k % 3 == 1 ? C_TEAL : C_RED);
    }
  }

  if (thing > JOB_COUNT && out > 0) {
  const float a = heldA, u = heldU;
  const int G = GROUND + 2 + rise, hand = handY(c.armR) + rise;
  px.floor = GROUND / 2 + 2;
  switch (thing - JOB_COUNT) {
    case SWEAT:
      for (int k = 0; k < 2; k++) { const float v = part(a, 1.1f, k * .5f); if (u < .75f) art(DROP, 4, cx + (k ? 44 : -56) + (k ? v : -v) * 10, headY + 16 + v * 34, 4, C_BLUE); }
      break;
    case THINK:
      for (int k = 0; k < 3; k++) if (a > .4f + k * .5f) px.fillCircle(cx + 52 + k * 17, 40 - k * 9 + sinf(t * 3 + k) * 2, (4 + k * 2) * out, C_WHITE);
      break;
    case FRENZY:
      for (int k = 0; k < 4; k++) { const float v = part(a, .8f, k / 4.0f); px.fillCircle(cx + (k % 2 ? 1 : -1) * (30 + v * 14), headY + 8 - v * 26, 3 + v * 5, C_WHITE); }
      break;
    case EUREKA:
      if (a > .25f) {
        const int y0 = max(4, headY - 26);
        art(BULB, 4, cx + 48, y0, 4, C_AMBER); px.fillRect(cx + 54, y0 + 16, 8, 6, C_GREY); px.fillRect(cx + 52, y0 + 4, 4, 4, C_WHITE);
        for (int k = 0; k < 5; k++) if (part(t, .5f, 0) < .6f) px.fillRect(cx + 57 + cosf(k * .78f + 3.14f) * 22, y0 + 8 + sinf(k * .78f + 3.14f) * 20, 3, 3, C_AMBER);
      }
      break;
    case SIP: {
      const int mx = cx + 38, my = hand - 6;
      px.fillRect(mx - 2, my - 2, 24, 24, C_INK); px.fillRect(mx, my, 20, 20, C_WHITE);
      px.fillRect(mx + 22, my + 4, 6, 12, C_INK); px.fillRect(mx + 22, my + 7, 3, 6, C_SKY);
      for (int k = 0; k < 3; k++) { const float v = part(a, 1.8f, k / 3.0f); px.fillRect(mx + 4 + k * 5 + sinf(v * 6) * 2, my - 6 - v * 20, 3, 5, C_GREY); }
      break;
    }
    case BALL: {
      const float v = part(a, .8f, 0), h = 4 * v * (1 - v), away = max(0.0f, a - .75f * SECONDS[BALL]);
      const int ox = cx + 66 + away * 95, oy = G - 11 - (away > 0 ? fabsf(sinf(away * 5)) * 46 : h * 52);
      const float squash = h < .12f && away == 0 ? 2 : 0;
      px.fillEllipse(ox, G + 4, 11, 3, C_SOIL);
      px.fillEllipse(ox, oy + squash, 13 + squash, 13 - squash, C_INK); px.fillEllipse(ox, oy + squash, 11 + squash, 11 - squash, C_PINK);
      px.fillRect(ox - 6, oy - 6 + squash, 5, 5, C_WHITE);
      break;
    }
    case PLANT: {
      const int sx = cx + 76; const float grow = ease(u / .7f), sway = sinf(t * 2) * 2;
      const int top = G - 22 - grow * 46;
      px.fillRect(sx - 2, top, 4, G - 20 - top, C_GREEN);
      if (grow > .3f) { px.fillEllipse(sx - 9, G - 36, 8, 4, C_GREEN); }
      if (grow > .55f) { px.fillEllipse(sx + 9, G - 47, 8, 4, C_GREEN); }
      const float open = ease((u - .6f) / .15f);
      if (open > 0) { for (int k = 0; k < 5; k++) px.fillCircle(sx + sway + cosf(k * 1.257f + t * .4f) * 9 * open, top + sinf(k * 1.257f + t * .4f) * 9 * open, 6 * open, C_PINK); px.fillCircle(sx + sway, top, 5 * open + 1, C_AMBER); }
      px.fillRect(sx - 15, G - 22, 30, 7, C_INK); px.fillRect(sx - 12, G - 15, 24, 17, C_INK); px.fillRect(sx - 10, G - 14, 20, 14, C_RED); px.fillRect(sx - 13, G - 20, 26, 4, C_RED);
      if (u < .76f) {  // the can and its water
        const int can = hand + max(0.0f, u - .7f) * 1400;  // then it puts the can down
        px.fillRect(cx + 40, can - 4, 22, 18, C_INK); px.fillRect(cx + 42, can - 2, 18, 14, C_BLUE); px.fillTriangle(cx + 60, can + 6, cx + 60, can + 12, cx + 72, can - 2, C_INK);
        if (u < .7f && out == 1) for (int k = 0; k < 5; k++) { const float v = part(a, .6f, k / 5.0f); px.fillRect(cx + 70 + v * 6 + k % 2 * 4, hand + v * (G - 26 - hand), 3, 5, C_BLUE); }
      } else art(HEART, 5, sx - 40 + sway, top - 8 - (u - .7f) * 40, 3, C_PINK);
      break;
    }
    case BOOK: {
      const float turn = part(a, 2.2f, 0);
      px.fillRect(cx - 36, G - 20, 72, 22, C_INK);
      px.fillRect(cx - 34, G - 18, 32, 18, C_RED); px.fillRect(cx + 2, G - 18, 32, 18, C_RED);
      px.fillRect(cx - 36, G - 24, 34, 4, C_WHITE); px.fillRect(cx + 2, G - 24, 34, 4, C_WHITE);
      if (turn < .22f) { const float r = turn / .22f * 3.14f; px.fillTriangle(cx - 4, G - 22, cx + 4, G - 22, cx + cosf(r) * 32, G - 24 - sinf(r) * 20, C_WHITE); }
      px.fillRect(cx - 8, G - 14, 16, 8, C_AMBER);
      break;
    }
    case ROPE: rope(true); break;
    case DANCE:
      for (int k = 0; k < 4; k++) { const float v = part(a, 2.4f, k / 4.0f); art(NOTE, 5, cx + (k % 2 ? 60 : -80) + sinf(v * 6 + k) * 8, 84 - v * 80, 4, k % 3 == 0 ? C_BLUE : k % 3 == 1 ? C_RED : thin()); }
      break;
    case SNACK:
      if (u < .8f) {
        const int left = 30 - (int)(u / .8f * 4) * 8, sx = cx + 34;  // four bites
        px.fillRect(sx, hand - 2, left + 4, 18, C_INK); px.fillRect(sx + 2, hand, left, 14, C_GREEN);
        px.fillRect(sx + left + 4, hand + 4, 4, 6, C_INK); px.fillRect(sx + left - 4, hand, 5, 14, C_AMBER);
        for (int k = 0; k < 3; k++) { const float v = part(a, .6f, k / 3.0f); px.fillRect(sx + 14 + k * 6, hand + 18 + v * 34, 3, 3, C_AMBER); }
      } else for (int k = 0; k < 4; k++) { const float r = k * 1.57f + t; art(STAR, 3, cx + cosf(r) * 66 - 5, headY + 34 + sinf(r) * 26, 3, C_AMBER); }
      break;
    case CHASE: {
      const float land = ease((u - .72f) / .12f);
      const int ox = bx + (cx - bx) * land, oy = by + (headY - 5 - by) * land - rise, wing = part(t, land > .9f ? 1.2f : .22f, 0) < .5f ? 8 : 3;
      if (night) { px.fillCircle(ox, oy, wing > 4 ? 7 : 5, C_DIM); px.fillCircle(ox, oy, 3, C_AMBER); }
      else { px.fillEllipse(ox - wing + 1, oy, wing, 6, C_PINK); px.fillEllipse(ox + wing - 1, oy, wing, 6, C_PINK); px.fillRect(ox - 1, oy - 6, 3, 12, C_INK); }
      break;
    }
    case KNOCK:
      if (c.zoom > 1.2f && u < .7f && part(a, .5f, 0) < .4f)
        for (int k = 0; k < 5; k++) { const float r = k * 1.257f; for (int d = 9; d < 18; d += 4) px.fillRect(cx + 68 + cosf(r) * d, hand + 8 + sinf(r) * d, 3, 3, C_AMBER); }
      break;
    default: break;
  }
  px.floor = px.H;
  }

  if (mood == ASK) bubble(cx > 215 ? cx - 88 : cx + 54, 6 + c.y * .4f, 6, C_RED);
  // The amber mark is the message "someone waits", so it stays in every act.
  if (timed && waits) bubble(cx + 58, 14 + sinf(t * 2.4f) * 3, 4, C_AMBER);
  if (mood == WAIT) bubble(cx - 68 - (c.zoom - 1) * 70, 14 + sinf(t * 2.4f) * 3, 4, C_AMBER);
  if (mood == DONE_) {
    static const uint8_t col[] = {C_RED, C_AMBER, C_GREEN, C_BLUE, C_PINK};
    for (int k = 0; k < 30; k++) {
      const float b = age - .6f;
      if (b < 0) break;
      if (b < 1.1f) {  // a burst first, then rain
        const float r = k * .7f, d = 40 + k % 5 * 26;
        px.fillRect(cx + cosf(r) * d * b * 2, headY + 20 - fabsf(sinf(r)) * d * b * 2 + 120 * b * b, 6, k % 2 ? 6 : 3, col[k % 5]);
      } else if (k < 22) {
        const float v = part(b - 1.1f, 1.9f + k % 5 * .2f, 0) - k % 7 * .1f;
        if (v > 0) px.fillRect((k * 53) % 312 + sinf(t * 4 + k) * 5, v * 150 - 10, 7, (int)(t * 6 + k) % 2 ? 7 : 3, col[k % 5]);
      }
    }
  }
  if (mood == LOVE)
    for (int k = 0; k < 3; k++) art(HEART, 5, cx + (k - 1) * 74 - 10, 74 - part(age, 1.6f, k / 3.0f) * 70, 4, C_PINK);
  if (mood == SLEEP && c.legs < .2f) {
    const int hy = headY + 14;  // a nightcap that falls to one side
    px.fillTriangle(cx - 24, hy + 6, cx + 24, hy + 6, cx + 32, hy - 18, C_INK);
    px.fillTriangle(cx - 18, hy + 4, cx + 20, hy + 4, cx + 28, hy - 12, C_RED);
    px.fillRect(cx - 26, hy + 4, 52, 6, C_WHITE); px.fillCircle(cx + 32, hy - 15 + sinf(t * 1.4f) * 2, 5, C_WHITE);
    for (int k = 0; k < 3; k++) { const float v = part(t, 4.5f, k / 3.0f); art(ZED, 4, cx + 56 + v * 34, 66 - v * 60, 3 + v * 3, C_TEAL); }
  }
  if (mood == FAIL)
    for (int k = 0; k < 5; k++) { const float v = part(t, 2.0f, k / 5.0f); px.fillCircle(cx + sinf(v * 6 + k) * 14, headY - v * 34, 4 + v * 9, C_GREY); }
  if (mood == DIZZY)
    for (int k = 0; k < 4; k++) art(STAR, 3, cx + cosf(t * 5 + k * 1.57f) * 62 - 6, 26 + sinf(t * 5 + k * 1.57f) * 12, 4, C_AMBER);

  crew(t, dt);
  if (timed) timerFace(now);
  if (dots) px.showPrint(); else px.show();
}
