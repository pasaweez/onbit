// FRIDAY's mascot, from Friday/assets/make_avatar.py: a terminal that listens, sees and talks.
// Drawn on the board, so it moves while the Mac is quiet. All motion is a function of time.
// Blink and gaze timing follow stack-chan/m5stack-avatar (MIT): blink each 2.5-4.4 s, gaze each 0.5-2.4 s.
#pragma once
#include <M5Unified.h>

enum Mood { OFF, IDLE, WORK, ASK, WAIT, DONE_, FAIL, SLEEP, LOVE, DIZZY };
static const char* MOODS[] = {"off", "idle", "work", "ask", "wait", "done", "fail", "sleep"};

static const int STAGE_Y = 38, STAGE_H = 140, PX = 7, GROUND = 128;
enum { C_BG, C_BODY, C_SCREEN, C_EYE, C_TEAL, C_AMBER, C_INK, C_RED, C_SHADE, C_PINK, C_WHITE, C_DIM, C_GREY, C_GREEN, C_BLUE, C_LINE };
static const uint32_t PALETTE[16] = {0xF6F3EA, 0xCFE6B4, 0x050810, 0x7EE8FF, 0x3F8FA6, 0xFFB347, 0x0B1220, 0xE5484D,
                                     0xDDD8CA, 0xFF8FAB, 0xFFFFFF, 0x8A5A1E, 0xA9AEB4, 0x30A46C, 0x3E8EDE, 0xC9C3B2};
static M5Canvas stage(&M5.Display);

static const char MAP[16][17] = {
  "................", "................", ".......aa.......", ".......dd.......",
  "..PPPPPPPPPPPP..", "..PSSSSSSSSSSP..", "..PSSSSSSSSSSP..", "..PSSSSSSSSSSP..",
  "..PSSSSSSSSSSP..", "..PSSSSSSSSSSP..", "..PSSSSSSSSSSP..", "..PPPPPPPPPPPP..",
  "....dd....dd....", "....dd....dd....", "................", "................"};

enum Eyes { OPEN, BLINK, HAPPY, SHUT, CROSS };
enum Mouth { FLAT, TALK, SMILE, SMALL };
struct Pose {
  Eyes eyes = OPEN; Mouth mouth = FLAT;
  int gx = 0, gy = 0;               // gaze, in pixels of the mascot
  bool upL = false, upR = false;    // arms
  int lift = 0;                     // 1 or 2: this foot is off the ground
  bool sit = false;
  char lamp = 'a';                  // antenna
};

static uint8_t ink(char c) {
  switch (c) {
    case 'P': return C_BODY; case 'S': return C_SCREEN; case 'c': return C_EYE; case 'd': return C_TEAL;
    case 'a': return C_AMBER; case 'r': return C_RED; case 'g': return C_GREEN; case 'x': return C_DIM;
    case 'p': return C_PINK; default: return C_INK;
  }
}

static void bot(int cx, int base, const Pose& p) {
  char g[16][17];
  memcpy(g, MAP, sizeof(g));
  g[2][7] = g[2][8] = p.lamp;
  for (int r = 0; r < 2; r++) { g[(p.upL ? 4 : 8) + r][1] = 'd'; g[(p.upR ? 4 : 8) + r][14] = 'd'; }
  if (p.sit) for (int x = 0; x < 16; x++) g[12][x] = g[13][x] = '.';
  if (p.lift) { int x = p.lift == 1 ? 4 : 10; g[13][x] = g[13][x + 1] = '.'; }
  for (int ex : {5 + p.gx, 10 + p.gx}) {
    int y = 6 + p.gy;
    switch (p.eyes) {
      case OPEN:  g[y][ex] = g[y + 1][ex] = 'c'; break;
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
  const int x0 = cx - 8 * PX, y0 = base - (p.sit ? 12 : 14) * PX;
  auto body = [&](int y, int x) { return y >= 0 && y < 16 && x >= 0 && x < 16 && g[y][x] != '.'; };
  for (int y = 0; y < 16; y++)
    for (int x = 0; x < 16; x++) {
      if (g[y][x] != '.') stage.fillRect(x0 + x * PX, y0 + y * PX, PX, PX, ink(g[y][x]));
      else if (body(y - 1, x) || body(y + 1, x) || body(y, x - 1) || body(y, x + 1))
        stage.fillRect(x0 + x * PX, y0 + y * PX, PX, PX, C_INK);
    }
}

static void art(const char* const* rows, int n, int x, int y, int s, uint8_t c) {
  for (int r = 0; r < n; r++)
    for (int k = 0; rows[r][k]; k++)
      if (rows[r][k] == '#') stage.fillRect(x + k * s, y + r * s, s, s, c);
}
static const char* const HEART[] = {".#.#.", "#####", "#####", ".###.", "..#.."};
static const char* const ZED[] = {"####", "..#.", ".#..", "####"};
static const char* const BANG[] = {"##", "##", "##", "..", "##"};
static const char* const STAR[] = {".#.", "###", ".#."};
static const char* const CODE[3][5] = {{".#.", "#..", "#..", "#..", ".#."}, {"..#", "..#", ".#.", "#..", "#.."}, {"#..", ".#.", "..#", ".#.", "#.."}};

static float part(float t, float period, float shift) { float v = t / period + shift; return v - floorf(v); }

static void drawMascot(Mood mood, uint32_t since) {
  static float x = 160, goal = 160;
  static uint32_t blinkAt, gazeAt, walkAt;
  static int gx, gy;
  const uint32_t now = millis();
  const float t = now / 1000.0f, age = (now - since) / 1000.0f;

  if (now > blinkAt + 160) blinkAt = now + 2500 + random(1900);
  if (now > gazeAt) { gazeAt = now + 500 + random(1900); gx = random(3) - 1; gy = random(4) == 0; }
  Pose p;
  p.eyes = now >= blinkAt ? BLINK : OPEN;
  p.gx = gx; p.gy = gy;
  int dy = sinf(t * 1.9f) > 0 ? 2 : 0;  // breath, 3.3 s
  int dx = 0;

  if (mood == IDLE && now > walkAt) { walkAt = now + 4000 + random(6000); goal = 70 + random(181); }
  if (mood != IDLE) goal = 160;
  bool walking = fabsf(goal - x) > 2;
  if (walking) {
    x += goal > x ? 2.4f : -2.4f;
    p.lift = 1 + (now / 160) % 2; p.gx = goal > x ? 1 : -1; p.gy = 0; dy = (now / 160) % 2 * 3;
  }

  stage.fillSprite(C_BG);
  stage.fillRect(0, GROUND + 3, 320, 2, C_LINE);
  const float hop = fabsf(sinf(t * 6.5f));

  switch (mood) {
    case WORK:
      if (!walking) {
        p.gy = 1; p.gx = (int)(t * 1.4f) % 3 - 1;  // reads along the line
        p.mouth = SMALL; p.lamp = (now / 400) % 2 ? 'a' : 'x'; dy = (now / 130) % 2;
      }
      break;
    case ASK:
      dy = hop * 16; p.upR = (now / 180) % 2; p.upL = !p.upR; p.gx = p.gy = 0;
      p.mouth = (now / 200) % 2 ? TALK : FLAT; p.lamp = (now / 250) % 2 ? 'r' : 'x';
      break;
    case WAIT:
      p.upR = true; p.lift = (now / 350) % 6 == 0 ? 1 : 0; p.gx = 0;
      break;
    case DONE_:
      dy = hop * 18; p.eyes = HAPPY; p.mouth = SMILE; p.upL = p.upR = true; p.lamp = 'g';
      break;
    case FAIL:
      dx = (now / 60) % 2 ? 2 : -2; p.eyes = CROSS; p.mouth = FLAT; p.gx = p.gy = 0; p.lamp = (now / 200) % 2 ? 'r' : 'x';
      break;
    case SLEEP:
      p.sit = !walking; p.eyes = SHUT; p.mouth = SMALL; p.lamp = 'x'; p.gx = 0;
      break;
    case LOVE:
      p.eyes = HAPPY; p.mouth = SMILE; p.lamp = 'p'; dx = sinf(t * 7) * 5;
      break;
    case DIZZY:
      p.eyes = CROSS; p.gx = 0; p.mouth = TALK; dx = sinf(t * 5) * 12;
      break;
    default: break;
  }

  const int cx = (int)x + dx;
  stage.fillEllipse(cx, GROUND + 1, 44 - dy, 4, C_SHADE);
  bot(cx, GROUND - dy, p);

  if (mood == WORK && !walking) {
    // The back of a laptop, in front of the mascot. Code rises from it.
    stage.fillRect(cx - 42, GROUND - 38, 84, 34, C_INK);
    stage.fillRect(cx - 38, GROUND - 34, 76, 30, C_GREY);
    stage.fillRect(cx - 5, GROUND - 24, 10, 10, C_AMBER);
    stage.fillRect(cx - 52, GROUND - 5, 104, 7, C_INK);
    for (int k = 0; k < 6; k++) {
      float v = part(t, 3.2f, k / 6.0f);
      int side = k % 2 ? 1 : -1;
      if (v < .85f) art(CODE[k % 3], 5, cx + side * (72 + (k * 13) % 34) - 6, 104 - v * 100, 4, k % 3 == 0 ? C_BLUE : k % 3 == 1 ? C_TEAL : C_AMBER);
    }
  }
  if (mood == ASK || mood == WAIT) {
    int bx = cx + 62, by = 6 + (mood == ASK ? (int)(hop * 5) : 0);
    uint8_t c = mood == ASK ? C_RED : C_AMBER;
    stage.fillRoundRect(bx, by, 36, 44, 8, c);
    stage.fillTriangle(bx + 4, by + 40, bx + 16, by + 42, bx - 4, by + 54, c);
    art(BANG, 5, bx + 12, by + 7, 6, C_WHITE);
  }
  if (mood == DONE_)
    for (int k = 0; k < 22; k++) {
      float v = part(t, 1.9f + k % 5 * .2f, k * .37f);
      const uint8_t c[] = {C_RED, C_AMBER, C_GREEN, C_BLUE, C_PINK};
      stage.fillRect((k * 53) % 312 + sinf(t * 4 + k) * 5, v * 150 - 10, 7, (int)(t * 6 + k) % 2 ? 7 : 3, c[k % 5]);
    }
  if (mood == LOVE || mood == SLEEP)
    for (int k = 0; k < 3; k++) {
      float v = part(mood == SLEEP ? t : age, mood == SLEEP ? 4.5f : 1.6f, k / 3.0f);
      if (mood == SLEEP) art(ZED, 4, cx + 52 + v * 34, 66 - v * 60, 3 + v * 3, C_TEAL);
      else art(HEART, 5, cx + (k - 1) * 74 - 10, 74 - v * 70, 4, C_PINK);
    }
  if (mood == FAIL)
    for (int k = 0; k < 4; k++) {
      float v = part(t, 2.0f, k / 4.0f);
      stage.fillCircle(cx + sinf(v * 6 + k) * 14, 34 - v * 34, 4 + v * 8, C_GREY);
    }
  if (mood == DIZZY)
    for (int k = 0; k < 4; k++) art(STAR, 3, cx + cosf(t * 5 + k * 1.57f) * 62 - 6, 26 + sinf(t * 5 + k * 1.57f) * 12, 4, C_AMBER);

  stage.pushSprite(0, STAGE_Y);
}
