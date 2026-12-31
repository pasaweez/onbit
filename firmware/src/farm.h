// The clock mode: the date and the time on a sign, and the robot that lives on a farm. It runs on the board with no Mac.
// The places are one picture, firmware/art/farm.pix, made by tools/farm_art.py. This file draws what moves, and the camera follows the robot.
// All that grows is worked out from the clock, so nothing is saved, and the farm is the same after a restart.
// No board calls here: main.cpp sends the frame to the screen, and tools/sim/farm.cpp makes a picture of it on a Mac.
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <initializer_list>

namespace farm {

static const int W = 160, H = 120, MAP_W = 480, MAP_H = 240;
static const int SLEEP_FROM = 22, SLEEP_TO = 6;  // hours. The robot is in bed, and main.cpp turns the light down.

// Colors of farm.h. 1 to 4 have the same numbers in tools/farm_art.py (SPECIAL). The art starts at 64.
enum : uint8_t { NONE, GLASS, GLINT, GLINT2, GLINT3, INK, BODY, SCREEN, EYE, TEAL, AMBER, GREY, WHITE, RED, REDL, YEL, YELL, PUR, PURL, ORA, ORAL, BLU, BLUL, PIN, PINL,
  LEAF, LEAFL, LEAFD, WOOD, WOODD, WATER, STEEL, SEED, SAND, SANDD, COW, COWD, SHADE, SIGN0, SIGN1, SIGN2, SIGN3, SIGN4, SIGN5, COLORS };
static const uint32_t RGB[COLORS] = {0, 0x9ADCF5, 0xBFE6F0, 0x7CC4F0, 0x58A8E2, 0x0B1220, 0xD6EDB9, 0x0B1220, 0x7EE8FF, 0x35B36B, 0xFFB347, 0x98A3AD, 0xFFFFFF,
  0xE5484D, 0xFF9A8A, 0xF0A020, 0xFFE070, 0x8A4FC0, 0xC79AF0, 0xE8742A, 0xFFB060, 0x4A6FE0, 0x9AC0FF, 0xE05A9A, 0xFFB0D0,
  0x3F9A3C, 0x7ED04F, 0x2A6B30, 0xA56A3A, 0x5A3520, 0x7CC4F0, 0x8FA3B8, 0xF5E6B0, 0xF6E6B8, 0xC9A864, 0xF5F0E6, 0x4A3A34, 0x3E7A34,
  0x4A2A18, 0xB87840, 0x7A4828, 0xFBE3B0, 0x4A2A18, 0x8A4B2A};  // SIGN0..5: edge, wood, inner edge, paper, digits, date
static const uint8_t FRUIT[6][2] = {{RED, REDL}, {YEL, YELL}, {PUR, PURL}, {ORA, ORAL}, {BLU, BLUL}, {PIN, PINL}};

static const uint8_t* pix;  // farm.pix
static const uint8_t* mapPix() { return pix + 768; }
static const uint8_t* roomPix(int n) { return pix + 768 + MAP_W * MAP_H + n * W * H; }  // 0 empty home, 1 full home, 2 mine
static const uint8_t* glyphs() { return roomPix(3); }

static uint8_t at[H][W];        // the picture, one byte for each dot
static uint16_t colors[256];    // RGB565 for this light
static uint8_t dateBits[28][21];  // the date in fine dots: 168 x 28 pixels, over the sign
static bool redraw;             // the colors or the date changed, so every dot is new

// ---- drawing. Callers use dots of the map or of the room, and the camera moves them.
static int ox, oy;
static void dot(int x, int y, uint8_t c) { x -= ox; y -= oy; if (x >= 0 && y >= 0 && x < W && y < H) at[y][x] = c; }
static void rect(int x, int y, int w, int h, uint8_t c) { for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) dot(x + i, y + j, c); }
static uint8_t ink(char c) {
  switch (c) {
    case 'k': return INK; case 'P': return BODY; case 'S': return SCREEN; case 'c': return EYE; case 'd': return TEAL; case 'a': return AMBER; case 'e': return GREY; case 'w': return WHITE;
    case 'g': return LEAF; case 'G': return LEAFL; case 'D': return LEAFD; case 'o': return WOOD; case 'O': return WOODD; case 'b': return WATER; case 's': return STEEL; case 'n': return SEED;
    case 'r': return RED; case 'R': return REDL; case 'y': return YEL; case 'Y': return YELL; case 'p': return PIN; case 'q': return PINL; case 'v': return PUR; case 'u': return BLU; case 'U': return BLUL;
    case 'C': return COW; case 'B': return COWD; case 't': return SAND; case 'T': return SANDD; case 'h': return ORA; default: return INK;
  }
}
// x is the middle, y the ground. f and l take the place of '1' and '2', the fruit.
static void spr(const char* const* rows, int n, int x, int y, bool flip = false, uint8_t f = RED, uint8_t l = REDL) {
  const int w = strlen(rows[0]);
  for (int r = 0; r < n; r++) for (int k = 0; k < w; k++) {
    const char c = rows[r][flip ? w - 1 - k : k];
    if (c != '.') dot(x - w / 2 + k, y - n + r, c == '1' ? f : c == '2' ? l : ink(c));
  }
}
#define SPR(rows, ...) spr(rows, sizeof(rows) / sizeof(rows[0]), __VA_ARGS__)
static float part(float t, float period, float shift = 0) { const float v = t / period + shift; return v - floorf(v); }
static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

// ---- the plan. Each place has a way from the main road (y = 127) to the spot where the robot works.
struct P { int16_t x, y; };
enum Place : uint8_t { FIELD, TOWN, RIVER, MINE, BARN, BEACH, FOREST, HOME, PLACES };
static const int ROAD = 127;
static const struct { P way[4]; uint8_t n; } WAY[PLACES] = {
  {{{112, ROAD}, {112, 113}}, 2}, {{{400, ROAD}, {400, 114}, {414, 114}}, 3}, {{{168, ROAD}, {168, 174}, {178, 174}}, 3}, {{{250, ROAD}, {250, 86}, {280, 68}, {280, 48}}, 4},
  {{{90, ROAD}, {90, 178}}, 2}, {{{290, ROAD}, {290, 194}}, 2}, {{{250, ROAD}, {250, 88}}, 2}, {{{32, ROAD}, {32, 74}}, 2}};
static const uint8_t TRIPS[] = {TOWN, RIVER, MINE, BARN, BEACH, FOREST};

// One hour: the field, two trips, and home. The trips change each hour, and each place comes back every third hour.
// Why a new round each hour, and not one for the whole day: the clock is often on for one evening only, and that evening should show it all.
static bool asleep(uint32_t s) { const int h = s / 3600 % 24; return h >= SLEEP_FROM || h < SLEEP_TO; }
static Place plan(uint32_t s) {
  const uint32_t h = s / 3600, m = s / 60 % 60;
  if (asleep(s) || m >= 52) return HOME;
  if (m < 25) return FIELD;
  return (Place)TRIPS[(h * 2 + (m >= 39)) % 6];
}

// Six beds. The robot stays PICK seconds at each one, and a plant takes the time until its next visit. By night the ripe ones wait.
static const int PICK = 230, FIRST = 20;
static uint32_t picked(int bed, uint32_t s) {  // the last time that this bed was picked and sown
  uint32_t t = s - (s % 3600) + FIRST + bed * PICK + PICK / 4;
  while (t > s || asleep(t)) t -= 3600;
  return t;
}
static float grown(int bed, uint32_t s) { return clamp01((s - picked(bed, s)) / 3300.0f); }  // 55 of the 60 minutes, so it is ripe a little before
static int visits(Place p, uint32_t s) {  // how often today, with this one
  int n = 0;
  for (uint32_t t = s - s % 86400 + SLEEP_TO * 3600; t <= s; t += 60 * 13) if (plan(t) == p && plan(t - 60 * 13) != p) n++;
  return n;
}

// ---- the light: what each hour does to the colors
static void light(uint32_t s, bool room, bool bed, float shown, int beat) {
  static const struct { float h, r, g, b; } SKY[] = {{0, .34f, .40f, .74f}, {5, .34f, .40f, .74f}, {6.2f, .92f, .72f, .74f}, {7.5f, 1, .95f, .88f}, {9, 1, 1, 1}, {16, 1, 1, 1}, {17.6f, 1, .80f, .60f}, {18.4f, .80f, .58f, .68f}, {19.5f, .42f, .46f, .80f}, {24, .34f, .40f, .74f}};
  const float h = s % 86400 / 3600.0f;
  int k = 0; while (h >= SKY[k + 1].h) k++;
  const float q = (h - SKY[k].h) / (SKY[k + 1].h - SKY[k].h);
  float c[3] = {SKY[k].r + q * (SKY[k + 1].r - SKY[k].r), SKY[k].g + q * (SKY[k + 1].g - SKY[k].g), SKY[k].b + q * (SKY[k + 1].b - SKY[k].b)};
  const bool dark = c[0] < .85f;
  if (room) { c[0] = c[1] = c[2] = 1; if (bed) { c[0] = .42f; c[1] = .42f; c[2] = .66f; } }
  for (int i = 1; i < 256; i++) {
    uint32_t rgb = i < COLORS ? RGB[i] : pix[i * 3] << 16 | pix[i * 3 + 1] << 8 | pix[i * 3 + 2];
    if (i >= GLINT && i <= GLINT3) rgb = RGB[GLINT + (i - GLINT + beat) % 3];
    float t[3] = {c[0], c[1], c[2]};
    if (i == GLASS) { if (room) rgb = dark ? 0x2A3266 : 0x9ADCF5; else if (dark) { rgb = 0xFFD36A; t[0] = t[1] = t[2] = 1; } }
    if (i >= SIGN0 && i <= SIGN5) t[0] = t[1] = t[2] = bed ? .62f : dark ? .85f : 1;  // by night the sign is not a lamp
    else for (float& v : t) v *= shown;
    if (i == EYE) t[0] = t[1] = t[2] = shown;
    const int r = (rgb >> 16) * t[0], g = (rgb >> 8 & 255) * t[1], b = (rgb & 255) * t[2];
    colors[i] = (r >> 3) << 11 | (g >> 2) << 5 | b >> 3;
  }
}

// ---- the robot, one dot for each square of the large one in scene.h
enum Face { AHEAD, LEFT, RIGHT, BACK };
struct Look { Face face = AHEAD; bool happy = false, shut = false, talk = false; int step = 0; int up = 0; bool armL = false, armR = false; };
static void robot(int x, int y, const Look& l, uint8_t body = BODY, uint8_t trim = TEAL) {  // x is the middle, y the feet
  static const char* const MAP[12] = {".....aa.....", ".....dd.....", "PPPPPPPPPPPP", "PSSSSSSSSSSP", "PSSSSSSSSSSP", "PSSSSSSSSSSP", "PSSSSSSSSSSP", "PSSSSSSSSSSP", "PSSSSSSSSSSP", "PPPPPPPPPPPP", "..dd....dd..", "..dd....dd.."};
  uint8_t g[14][16] = {};
  for (int r = 0; r < 12; r++) for (int k = 0; k < 12; k++) if (MAP[r][k] != '.') g[r + 1][k + 2] = MAP[r][k] == 'P' ? body : MAP[r][k] == 'd' ? trim : ink(MAP[r][k]);
  if (l.face == BACK) { for (int r = 4; r < 10; r++) for (int k = 3; k < 13; k++) g[r][k] = body; for (int r = 5; r < 9; r += 2) for (int k = 5; k < 11; k++) g[r][k] = GREY; }
  else {
    const int gx = l.face == LEFT ? -2 : l.face == RIGHT ? 2 : 0;
    for (int ex : {5 + gx, 10 + gx}) {
      if (l.shut) g[6][ex - 1] = g[6][ex] = g[6][ex + 1] = EYE;
      else if (l.happy) g[6][ex - 1] = g[5][ex] = g[6][ex + 1] = EYE;
      else g[5][ex] = g[6][ex] = EYE;
    }
    for (int k = 6; k < 10; k++) { g[8][k + gx] = AMBER; if (l.talk) g[7][k + gx] = AMBER; }
  }
  const int a = l.armL ? 4 : 7, b = l.armR ? 4 : 7;
  g[a][1] = g[a + 1][1] = trim; g[b][14] = g[b + 1][14] = trim;
  if (l.step) { const int k = l.step == 1 ? 4 : 10; g[12][k] = g[12][k + 1] = 0; }
  for (int k = -6; k <= 6; k++) dot(x + k, y, SHADE);
  const int x0 = x - 8, y0 = y - 13 - l.up;
  for (int r = 0; r < 14; r++) for (int k = 0; k < 16; k++) if (g[r][k]) { dot(x0 + k - 1, y0 + r, INK); dot(x0 + k + 1, y0 + r, INK); dot(x0 + k, y0 + r - 1, INK); dot(x0 + k, y0 + r + 1, INK); }
  for (int r = 0; r < 14; r++) for (int k = 0; k < 16; k++) if (g[r][k]) dot(x0 + k, y0 + r, g[r][k]);
}

static const char* const HEART[] = {".r.r.", "rrrrr", "rrrrr", ".rrr.", "..r.."};
static const char* const ZED[] = {"wwww", "..w.", ".w..", "wwww"};
static const char* const COIN[] = {".OOO.", "OYYyO", "OYyyO", "OyyyO", ".OOO."};
static const char* const VEG[] = {"..g..", ".121.", "12111", "11111", ".111."};
static const char* const FISH[] = {".hhh..h", "hYYhhhh", "hhhhh.h"};
static const char* const CRATE[] = {".112233.", "OOOOOOOO", "OooooooO", "OOOOOOOO", "OooooooO", "OOOOOOOO"};

static void plant(int bed, float s, int x, int y) {
  static const char* const DOTS[] = {"n.n.n", "....."};
  static const char* const SPROUT[] = {"G...G", ".G.G.", "..g..", "..D.."};
  static const char* const YOUNG[] = {"..G...G..", ".gGg.gGg.", "..gGgGg..", "g..DGD..g", ".gg.D.gg.", "...gDg...", "....D...."};
  static const char* const BIG[] = {"...ggg...", "..gGGGg..", ".gGgGgGg.", "gGGgGgGGg", ".gDGGGDg.", "gGgGDGgGg", ".DgGDGgD.", "..D.D.D..", "....D...."};
  static const char* const RIPE[] = {"...ggg...", "..gGGGg..", ".gG12gGg.", "gGG11GGGg", "12DGGG12g", "11gGDG11g", ".Dg12GgD.", "..D11DD..", "....D...."};
  const uint8_t f = FRUIT[bed][0], l = FRUIT[bed][1];
  if (s < .12f) SPR(DOTS, x, y - 2); else if (s < .35f) SPR(SPROUT, x, y - 1); else if (s < .62f) SPR(YOUNG, x, y); else if (s < .9f) SPR(BIG, x, y); else SPR(RIPE, x, y, false, f, l);
}

struct Farm {
  float x = 32, y = 60, camX = 0, camY = 0;
  Place in = HOME, to = HOME;     // where the robot is, and where it goes
  bool walking = false, started = false;
  P route[10]; int legs = 0, leg = 0;
  float arrived = 0, fade = 1; int room = -1, was = -1;  // room: -1 outside, 0 home, 2 mine
  uint32_t last = 0, petAt = 0; bool petted = false;
  int extra = 0;                  // button A: how many places ahead of the plan
  uint32_t extraAt = 0;

  void pet(uint32_t ms) { petAt = ms; petted = true; }
  // Button A shows the next place, so nobody has to wait an hour to see them all. After three minutes there the plan goes on.
  void next(uint32_t ms) { extra = (walking || extra ? (int)to : (int)in) + 1; extraAt = ms; }

  static int roomOf(Place p) { return p == HOME ? 0 : p == MINE ? 2 : -1; }
  static P spot(Place p) { return p == HOME ? P{44, 78} : p == MINE ? P{84, 92} : WAY[p].way[WAY[p].n - 1]; }

  void go(Place p) {
    if (p == in && !walking) return;
    legs = leg = 0;
    if (room == 0) { route[legs++] = {39, 116}; } else if (room == 2) route[legs++] = {84, 116};
    for (int k = WAY[in].n - 1; k >= 0; k--) route[legs++] = WAY[in].way[k];
    for (int k = 0; k < WAY[p].n; k++) route[legs++] = WAY[p].way[k];
    to = p; walking = true;
  }
  int low() const { return in == FIELD && !walking ? 110 : 94; }  // how far down the screen the robot is. At the field it is lower, so the sign hides no beds.
  void enter(int r) { room = r; fade = 0; }

  // Walks towards a point. True: it is there.
  bool step(float tx, float ty, float far, Look& l, float t) {
    const float dx = tx - x, dy = ty - y, d = sqrtf(dx * dx + dy * dy);
    if (d <= far || d < .01f) { x = tx; y = ty; return true; }
    x += dx / d * far; y += dy / d * far;
    l.face = fabsf(dx) >= fabsf(dy) ? (dx > 0 ? RIGHT : LEFT) : dy < 0 ? BACK : AHEAD;
    const float s = part(t, .44f); l.step = s < .5f ? 1 : 2; l.up = part(s, .5f) < .5f;
    return false;
  }

  // s: seconds of the local time since 1970. known: false before the first time from the internet. weeks: since the robot moved in.
  void draw(uint32_t s, bool known, uint32_t ms, int weeks) {
    const float t = ms % 3600000 / 1000.0f, dt = fminf((ms - last) / 1000.0f, .1f);
    last = ms;
    Look l; Place want = plan(s);
    if (extra && ms - extraAt > 180000) extra = 0;
    if (extra) want = (Place)(extra % PLACES);
    if (!started) { started = true; in = to = want; room = roomOf(in); const P p = spot(in); x = p.x; y = p.y; arrived = 9; camX = x - 64; camY = y - low(); }
    if (walking) {
      const bool inside = room >= 0;
      if (step(route[leg].x, route[leg].y, 17 * dt, l, t)) {  // 17 dots a second: a calm walk, and home to town takes about half a minute
        leg++;
        if (inside) { enter(-1); x = route[leg].x; y = route[leg].y; leg++; camX = x - 64; camY = y - low(); }  // out of the door
        if (leg >= legs) {
          walking = false; in = to; arrived = 0;
          if (roomOf(in) >= 0) { enter(roomOf(in)); x = room == 0 ? 39 : 84; y = 112; }
        }
      }
    } else { arrived += dt; if (want != in) go(want); }
    fade = fminf(1, fade + dt * 2.5f);
    const bool bed = room == 0 && !walking && want == HOME && !extra && asleep(s);

    // The camera keeps the robot at the left and under the sign. It follows a little late, and stops at the edge of the map.
    if (room < 0) {
      const float follow = fminf(1, dt * 2.2f);
      camX += (x - 64 - camX) * follow; camY += (y - low() - camY) * follow;
      camX = fmaxf(0, fminf(MAP_W - W, camX)); camY = fmaxf(0, fminf(MAP_H - H, camY));
    }
    ox = room < 0 ? (int)(camX + .5f) : 0; oy = room < 0 ? (int)(camY + .5f) : 0;
    const uint8_t* from = room < 0 ? mapPix() + oy * MAP_W + ox : roomPix(room);
    for (int r = 0; r < H; r++) memcpy(at[r], from + r * (room < 0 ? MAP_W : W), W);

    if (room < 0) outside(s, t, l, dt); else if (room == 0) home(s, t, l, dt, weeks, bed); else mine(t, l, dt);
    if (petted && ms - petAt < 2500) { const float v = (ms - petAt) / 2500.0f; for (int k = -1; k < 2; k++) SPR(HEART, x + k * 11, y - 16 - v * 12 - (k ? 0 : 4)); }
    sign(s, known, t);

    const int key = s / 60 * 6 + (int)(t / .55f) % 3 + (room >= 0) * 3;  // the colors change each minute, with the water, and in a door
    if (key != was || fade < 1 || lit != bed) { was = key; lit = bed; light(s, room >= 0, bed, fade, (int)(t / .55f) % 3); redraw = true; }
  }
  bool lit = false;

  void me(Look& l, uint32_t ms) { if (petted && ms - petAt < 2500) { l.happy = true; l.shut = false; l.face = AHEAD; l.armL = l.armR = true; } robot(x, y, l); }

  void outside(uint32_t s, float t, Look& l, float dt) {
    static const char* const COWS[2][9] = {{".B.........B..", ".CCC.CCCCCCC.B", "CkCCCBBCCCCCCB", "CCCCCBBCCBBCC.", "qqCCCCCCCBBCC.", "...CCCCCCCCCC.", "...CqqCC..CC..", "...C..C...C.C.", "...B..B...B.B."},
                                           {"..............", ".....CCCCCCC.B", ".B.CCBBCCCCCCB", ".CCCCBBCCBBCC.", "CkCCCCCCCBBCC.", "CCCCCCCCCCCCC.", "qqCCqqCC..CC..", "...C..C...C.C.", "...B..B...B.B."}};
    static const char* const HEN[2][7] = {{"..r....", ".CC....", "yCk..C.", ".CCCCC.", ".CCCCC.", "..CCC..", "..y.y.."}, {".......", ".......", "....CC.", ".CCCCC.", "rCCCCC.", "yCkCC..", "..y.y.."}};
    static const char* const FLY[2][3] = {{"p.p", "pkp", "p.p"}, {".p.", ".k.", ".p."}};
    const int m = s / 60 % 60, hour = s / 3600 % 24; const bool night = hour >= 20 || hour < 6;
    for (int k = 0; k < 6; k++) { const float g = grown(k, s); for (int r = 0; r < 3; r++) plant(k, g, 76 + k * 13, 68 + r * 14); }
    // the box beside the field: one kind for each bed that is picked in this hour, empty when the robot takes it along
    const bool carries = walking && in == FIELD;
    if (!carries) {
      rect(48, 88, 16, 10, WOODD); rect(49, 90, 14, 7, WOOD); rect(49, 93, 14, 1, WOODD);
      for (int k = 0; k < 6; k++) if (m < 25 && s % 3600 >= (uint32_t)(FIRST + k * PICK + PICK / 4)) { rect(49 + k * 7 / 3, 87 + k % 2, 2, 3, FRUIT[k][0]); dot(49 + k * 7 / 3, 87 + k % 2, FRUIT[k][1]); }
    }
    if (!night) {
      for (int k = 0; k < 2; k++) { const float v = part(t, 60, k * .45f); const bool back = v > .5f; SPR(COWS[part(t, 9, k * .4f) < .45f], (int)(90 + k * 26 + (back ? 1 - v : v) * 34), 192 + k * 22, !back); }
      for (int k = 0; k < 3; k++) { const float v = part(t, 24 + k * 7, k * .3f); const bool back = v > .5f; SPR(HEN[part(t, 1.4f, k * .3f) < .5f], (int)(62 + k * 9 + (back ? 1 - v : v) * 22), 206 + k * 8, !back); }
      for (int k = 0; k < 4; k++) SPR(FLY[part(t, .4f, k * .3f) < .5f], (int)(80 + k * 95 + sinf(t * .5f + k) * 18), (int)(110 + k % 2 * 34 + sinf(t * 1.3f + k * 2) * 8));
      for (int k = 0; k < 2; k++) {  // two neighbors in the town
        const float v = part(t, 40, k * .5f); const bool back = v > .5f; Look n; n.face = back ? LEFT : RIGHT; n.step = part(t, .5f) < .5f ? 1 : 2;
        robot(334 + (back ? 1 - v : v) * 2 * 60, 119 + k * 9, n, k ? COW : PINL, k ? BLU : PUR);
      }
    } else for (int k = 0; k < 14; k++) if (sinf(t * 1.1f + k * 2.4f) > .1f) dot(20 + k * 33 + sinf(t * .4f + k) * 9, 70 + k * 37 % 90 + cosf(t * .5f + k * 2) * 7, YELL);  // fireflies
    { Look n; n.talk = in == TOWN && !walking && part(t, 3) < .4f; robot(450, 92, n, PINL, PIN); rect(422, 94, 55, 16, WOODD); rect(423, 95, 53, 14, WOOD); rect(423, 95, 53, 2, SIGN1);
      for (int k = 0; k < 4; k++) { rect(425 + k * 13, 90, 12, 7, WOODD); rect(426 + k * 13, 91, 10, 5, WOOD); for (int q = 0; q < 3; q++) { rect(426 + k * 13 + q * 3, 88, 3, 3, FRUIT[k][0]); dot(426 + k * 13 + q * 3, 88, FRUIT[k][1]); } } }

    if (walking) {
      me(l, last);
      if (carries) SPR(CRATE, x + (l.face == LEFT ? -10 : 10), y - 2);
      return;
    }
    const float a = arrived;
    switch (in) {
      case FIELD: field(s, t, l, dt); break;
      case TOWN: {  // sells one kind after the other
        l.happy = part(t, 6) < .5f; l.face = l.happy ? AHEAD : RIGHT; l.talk = part(t, .6f) < .5f && !l.happy;
        l.armR = part(t, 6) > .5f; if (l.happy) l.up = fabsf(sinf(t * 6)) * 3;
        SPR(CRATE, x - 15, y); me(l, last);
        const float v = part(t, 6); if (v < .4f) SPR(COIN, x + 2, y - 15 - v * 30); else if (v > .55f) SPR(VEG, x + 8 + (v - .55f) * 34, y - 12 - sinf((v - .55f) * 7) * 6, false, FRUIT[(int)(t / 6) % 6][0], FRUIT[(int)(t / 6) % 6][1]);
        break; }
      case RIVER: {  // a fish bites every 24 seconds
        const float v = part(a, 24); const bool pull = v > .84f; const int fx = 200 + 2 * sinf(t * .7f), fy = 172 + (sinf(t * 2.2f) > 0) + (v > .76f && !pull ? (int)(t * 8) % 2 * 2 : 0);
        l.face = pull ? AHEAD : RIGHT; l.happy = pull; l.armR = true; l.armL = pull;
        rect(163, 166, 8, 7, INK); rect(164, 167, 6, 5, STEEL); if (a > 24) { rect(165, 165, 3, 3, ORA); dot(165, 164, YELL); }
        me(l, last);
        for (int k = 0; k < 13; k++) dot(x + 8 + k * .7f, y - 9 - k, WOODD);
        const int tx = x + 17, ty = y - 22;
        if (!pull) { for (int k = 0; k <= 16; k++) dot(tx + (fx - tx) * k / 16, ty + (fy - 3 - ty) * k / 16 + sinf(k / 16.0f * 3.14f) * 3, WHITE); rect(fx, fy - 3, 3, 2, RED); rect(fx, fy - 1, 3, 1, WHITE); const int r = part(t, 1.6f) * 6; dot(fx - r - 1, fy, WHITE); dot(fx + r + 3, fy, WHITE); }
        else { const float q = (v - .84f) / .16f; SPR(FISH, fx + (168 - fx) * q, fy - 6 - sinf(q * 3.14f) * 26, true); for (int k = 0; k < 4; k++) dot(fx + (k - 2) * 3 * (1 + q), fy - 6 * sinf(q * 6), WHITE); }
        break; }
      case BARN: {  // brings hay, and the milk comes back
        l.happy = part(a, 9) > .5f; l.face = l.happy ? AHEAD : RIGHT; l.armR = !l.happy;
        me(l, last);
        if (!l.happy) for (int k = 0; k < 4; k++) { const float v = part(a, .9f, k / 4.0f); dot(x + 10 + v * 14, y - 9 + v * v * 14 - v * 5, k % 2 ? YEL : YELL); }
        else { rect(x - 15, y - 8, 6, 8, INK); rect(x - 14, y - 7, 4, 6, WHITE); rect(x - 13, y - 9, 2, 2, STEEL); SPR(HEART, x + 22, y - 6 - part(a, 2) * 12); }
        break; }
      case BEACH: {  // the castle is ready when the visit is over
        const float g = clamp01((extra ? a / 60 : a / 600)); const int cx = x + 24, h = 2 + g * 12;
        rect(cx - 12, y - 2, 24, 3, SANDD); rect(cx - 9, y - h, 18, h, SAND); rect(cx + 6, y - h, 3, h, SANDD);
        if (g > .35f) for (int k = -1; k < 2; k += 2) { const int q = (g - .35f) * 14; rect(cx + k * 9 - 3, y - h - q, 6, h + q, SAND); rect(cx + k * 9 + 1, y - h - q, 2, h + q, SANDD); }
        if (g > .6f) { rect(cx - 2, y - 5, 4, 5, WOODD); for (int k = 0; k < 4; k++) rect(cx - 9 + k * 5, y - h - 2, 3, 2, SAND); }
        if (g > .9f) { rect(cx, y - h - 11, 1, 10, WOODD); rect(cx + 1, y - h - 11, 6, 4, RED); }
        const float v = part(t, 1.6f); l.face = RIGHT; l.armR = v < .5f; if (g >= 1) { l.face = AHEAD; l.happy = l.armL = l.armR = true; }
        me(l, last); rect(x + 9, y - (l.armR ? 11 : 5), 2, 5, WOODD); rect(x + 8, y - (l.armR ? 14 : 2), 4, 3, STEEL);
        if (v > .5f && g < 1) for (int k = 0; k < 3; k++) dot(x + 12 + k * 3, y - 6 - sinf((v - .5f) * 6) * (4 + k * 2), SAND);
        break; }
      case FOREST: {  // three places with mushrooms, one after the other
        static const P SPOTS[] = {{250, 88}, {262, 110}, {284, 92}};
        static const char* const SHROOM[] = {".rrr.", "rwrrw", "rrwrr", ".CCC.", ".CCC."};
        const int k = (int)(a / 14) % 3; const float v = part(a, 14); const bool there = step(SPOTS[k].x, SPOTS[k].y, 13 * dt, l, t);
        for (int q = 0; q < 3; q++) if (q != k || v < .75f) SPR(SHROOM, SPOTS[q].x + 14, SPOTS[q].y);
        if (there) { l.face = v < .75f ? RIGHT : AHEAD; l.happy = l.armL = l.armR = v >= .75f; }
        me(l, last); if (there && v >= .75f) SPR(SHROOM, x, y - 16);
        break; }
      default: me(l, last);
    }
  }

  void field(uint32_t s, float t, Look& l, float dt) {  // at each bed: pick, sow, water
    const int now = (int)(s % 3600) - FIRST, bed = now < 0 || extra ? (extra ? (int)(arrived / 20) % 6 : 0) : now / PICK < 6 ? now / PICK : 5;
    const float v = extra ? part(arrived, 20) : now < 0 ? 0 : fminf(1, (float)(now - bed * PICK) / PICK);
    const bool there = step(76 + bed * 13 - 9, 113, 13 * dt, l, t);
    const uint8_t f = FRUIT[bed][0], g = FRUIT[bed][1];
    if (!there) { me(l, last); return; }
    if (v < .25f) {
      const float q = part(t, 2.4f); l.face = AHEAD; l.happy = l.armL = l.armR = q > .5f; if (!l.happy) l.face = BACK;
      me(l, last); if (q > .5f) SPR(VEG, x, y - 15 - (q - .5f) * 6, false, f, g);
    } else if (v < .4f) {
      l.face = BACK; l.armR = part(t, .8f) < .5f; me(l, last);
      for (int k = 0; k < 3; k++) { const float q = part(t, .8f, k / 3.0f); dot(x + 8 + q * 5, y - 12 - q * 10 + q * q * 8, SEED); }
    } else {  // the can, away from the plant so that the plant stays in view
      l.face = part(t, 9) < .8f ? RIGHT : AHEAD; l.armR = true; me(l, last);
      rect(x + 9, y - 10, 6, 6, INK); rect(x + 10, y - 9, 4, 4, STEEL); dot(x + 15, y - 10, INK); dot(x + 16, y - 11, INK);
      for (int k = 0; k < 4; k++) { const float q = part(t, .7f, k / 4.0f); dot(x + 17 + q * 3, y - 11 + q * 9, WATER); }
    }
  }

  void home(uint32_t s, float t, Look& l, float dt, int weeks, bool bed) {
    // One new thing at home each week. Parts of the full picture: x, y, width, height.
    static const uint8_t THINGS[][4] = {{44, 74, 61, 37}, {4, 78, 20, 27}, {34, 7, 34, 11}, {76, 50, 34, 22}, {120, 100, 34, 18}, {58, 26, 12, 14}, {98, 108, 17, 11}};
    const int have = weeks < 0 ? 1 : weeks + 1 > 7 ? 7 : weeks + 1;
    for (int k = 0; k < have; k++) for (int r = 0; r < THINGS[k][3]; r++) memcpy(&at[THINGS[k][1] + r][THINGS[k][0]], roomPix(1) + (THINGS[k][1] + r) * W + THINGS[k][0], THINGS[k][2]);
    if (have > 3) {  // today's fish, one for each trip to the river
      const int n = visits(RIVER, s);
      for (int k = 0; k < n && k < 4; k++) { const float v = part(t, 14 + k * 3, k * .29f); const bool back = v > .5f; const int fx = 82 + (back ? 1 - v : v) * 2 * 19; SPR(FISH, fx, 57 + k * 5 % 8, !back); }
    }
    if (bed) {
      l.shut = true; x = 138; y = 73; l.up = 0; robot(x, y, l); rect(122, 70 - (sinf(t * 1.4f) > 0), 32, 23, BLU); rect(122, 70 - (sinf(t * 1.4f) > 0), 32, 2, BLUL);
      for (int k = 0; k < 3; k++) { const float v = part(t, 5, k / 3.0f); SPR(ZED, 150 + v * 6, 62 - v * 12); }
      if (petted && last - petAt < 2500) return;
      return;
    }
    if (walking) { me(l, last); return; }
    if (y == 73 && x == 138) { x = 112; y = 84; }  // gets up
    const float v = part(arrived, 60);  // cooks, eats, and reads
    const P at3 = v < .45f || have < 1 ? P{44, 76} : v < .72f ? P{54, 100} : P{112, 92};
    if (!step(at3.x, at3.y, 15 * dt, l, t)) { me(l, last); return; }
    if (v < .45f) {
      l.face = BACK; l.armR = part(t, .8f) < .5f; me(l, last);
      for (int k = 0; k < 4; k++) { const float q = part(t, 2.4f, k / 4.0f); rect(38 + k * 3 + sinf(q * 6 + k) * 2, 26 - q * 16, 2, 2, WHITE); }
    } else if (v < .72f) {
      const float q = part(t, 1.6f); l.face = q < .5f ? RIGHT : AHEAD; l.talk = q > .5f; l.happy = q > .7f; l.armR = q < .7f; me(l, last);
      if (q < .7f) { const int fx = x + 14 - q * 14; rect(fx, y - 11 + (q < .3f) * 3, 3, 3, RED); }
    } else {
      l.face = AHEAD; l.shut = part(t, 5) < .05f; me(l, last);
      rect(x - 7, y - 5, 14, 6, INK); rect(x - 6, y - 4, 6, 4, RED); rect(x + 1, y - 4, 5, 4, RED); rect(x - 6, y - 5, 12, 1, WHITE); if (part(t, 3) < .15f) rect(x - 1 + part(t, 3) * 30, y - 7, 2, 2, WHITE);
    }
  }

  void mine(float t, Look& l, float dt) {  // hits the stone. After each eighth hit a gem comes out
    if (walking) { me(l, last); return; }
    if (!step(84, 92, 15 * dt, l, t)) { me(l, last); return; }
    static const char* const STONE[] = {"....kkkkkk....", "..kkeeeeekkk..", ".keeeeeeeeeek.", "keewweeeUeeeek", "keeweeeeUUeeek", "keeeeqeeeeeeek", "keeeeqqeeeesek", "ksseeeeeeesssk", ".kssssssssssk.", "..kkkkkkkkkk.."};
    static const char* const GEM[] = {".kkk.", "kwUUk", "kUUuk", ".kuk.", "..k.."};
    const float hit = part(t, 1.1f); const int n = (int)(t / 1.1f) % 8; const bool found = n == 7;
    SPR(STONE, 106 + (hit > .5f && hit < .58f && !found), 93);
    l.face = found ? AHEAD : RIGHT; l.happy = l.armL = found; l.armR = found || hit < .5f; l.up = found ? fabsf(sinf(t * 6)) * 4 : 0; me(l, last);
    if (found) SPR(GEM, x, y - 17 - l.up);
    else if (hit < .5f) { for (int k = 0; k < 8; k++) dot(x + 8 + k * .5f, y - 9 - k, WOOD); for (int k = -4; k < 5; k++) dot(x + 12 + k, y - 17 + abs(k) / 2, STEEL); }
    else { for (int k = 0; k < 8; k++) dot(x + 8 + k, y - 7 + k * .2f, WOOD); for (int k = -4; k < 5; k++) dot(x + 16 - abs(k) / 2, y - 6 + k, STEEL); }
    if (hit > .5f && hit < .8f && !found) for (int k = 0; k < 5; k++) { const float r = k * 1.1f - 2.6f, d = (hit - .5f) * 40; dot(x + 17 + cosf(r) * d * .7f, y - 7 + sinf(r) * d, k % 2 ? YELL : WHITE); }
  }

  // The sign never moves, so the time is always at the same place.
  static const int SX = 74, SY = 3, SW = 83, SH = 44;
  void sign(uint32_t s, bool known, float t) {
    static const uint8_t DIGIT[11][7] = {{14, 17, 17, 17, 17, 17, 14}, {4, 12, 4, 4, 4, 4, 14}, {14, 17, 1, 6, 8, 16, 31}, {30, 1, 1, 14, 1, 1, 30}, {2, 6, 10, 18, 31, 2, 2},
      {31, 16, 30, 1, 1, 17, 14}, {14, 16, 16, 30, 17, 17, 14}, {31, 1, 2, 4, 4, 8, 8}, {14, 17, 17, 14, 17, 17, 14}, {14, 17, 17, 15, 1, 1, 14}, {0, 0, 0, 14, 0, 0, 0}};
    ox = oy = 0;
    rect(SX, SY, SW, SH, SIGN0); rect(SX + 1, SY + 1, SW - 2, SH - 2, SIGN1); rect(SX + 3, SY + 3, SW - 6, SH - 6, SIGN2); rect(SX + 4, SY + 4, SW - 8, SH - 8, SIGN3);
    const int h = s / 3600 % 24, m = s / 60 % 60, d[4] = {known ? h / 10 : 10, known ? h % 10 : 10, known ? m / 10 : 10, known ? m % 10 : 10};
    for (int k = 0, dx = SX + 7; k < 4; k++, dx += 17) {
      for (int r = 0; r < 7; r++) for (int c = 0; c < 5; c++) if (DIGIT[d[k]][r] >> (4 - c) & 1) rect(dx + c * 3, SY + 7 + r * 3, 3, 3, SIGN4);
      if (k == 1) { rect(dx + 17, SY + 13, 3, 3, SIGN4); rect(dx + 17, SY + 19, 3, 3, SIGN4); dx += 5; }
    }
    static uint32_t day = ~0u;
    if (day != (known ? s / 86400 : 0)) { day = known ? s / 86400 : 0; date(day, known); redraw = true; }
  }
  static void date(uint32_t day, bool known) {
    static const char LETTERS[] = "0123456789 ADFJMNOSTWabcdeghilnoprtuvy";  // the same order as in tools/farm_art.py
    memset(dateBits, 0, sizeof dateBits);
    if (!known) return;
    // The day and month from a day count: Howard Hinnant, "chrono-Compatible Low-Level Date Algorithms", civil_from_days (public domain)
    const uint32_t z = day + 719468, e = z / 146097, o = z % 146097, y = (o - o / 1460 + o / 36524 - o / 146096) / 365, n = o - (365 * y + y / 4 - y / 100), p = (5 * n + 2) / 153;
    (void)e;
    const int mday = n - (153 * p + 2) / 5 + 1, mon = p < 10 ? p + 3 : p - 9;
    char text[16]; snprintf(text, sizeof text, "%.3s %d %.3s", &"ThuFriSatSunMonTueWed"[day % 7 * 3], mday, &"JanFebMarAprMayJunJulAugSepOctNovDec"[(mon - 1) * 3]);
    int w = 0; const int each = 1 + 28 * 3;
    for (const char* c = text; *c; c++) w += glyphs()[(strchr(LETTERS, *c) - LETTERS) * each];
    int px = (168 - w) / 2;
    for (const char* c = text; *c; c++) {
      const uint8_t* g = glyphs() + (strchr(LETTERS, *c) - LETTERS) * each;
      for (int r = 0; r < 28; r++) for (int k = 0; k < 24; k++) if (g[1 + r * 3 + k / 8] >> (7 - k % 8) & 1 && px + k >= 0 && px + k < 168) dateBits[r][(px + k) / 8] |= 128 >> (px + k) % 8;
      px += g[0];
    }
  }
};
static Farm robotFarm;

// Two rows of the screen (320 pixels) from one row of dots. The date has finer dots, so the two rows are not always the same.
static const int DATE_X = Farm::SX * 2 - 1, DATE_Y = (Farm::SY + 27) * 2;
static void line(int row, uint16_t* out) {  // row: 0 to 239
  const uint8_t* in = at[row / 2];
  for (int x = 0; x < W; x++) out[x * 2] = out[x * 2 + 1] = colors[in[x]];
  const int r = row - DATE_Y;
  if (r >= 0 && r < 28) for (int x = 0; x < 168; x++) if (dateBits[r][x / 8] >> (7 - x % 8) & 1) out[DATE_X + x] = colors[SIGN5];
}

}  // namespace farm
