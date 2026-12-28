// The few board calls that scene.h uses, for tools/sim/sim.cpp on a Mac.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
using std::max; using std::min;

static uint32_t simNow = 1;
static uint32_t millis() { return simNow; }
static long random(long n) { return rand() % n; }
static long random(long a, long b) { return a + rand() % (b - a); }
struct { int Display; } M5;

struct M5Canvas {
  static const int W = 320, H = 140;
  uint8_t px[H][W]; uint32_t pal[16];
  M5Canvas(int*) {}
  void setPaletteColor(int i, uint32_t c) { pal[i] = c; }
  void dot(int x, int y, uint8_t c) { if (x >= 0 && y >= 0 && x < W && y < H) px[y][x] = c; }
  void fillSprite(uint8_t c) { memset(px, c, sizeof(px)); }
  void fillRect(int x, int y, int w, int h, uint8_t c) { for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) dot(i, j, c); }
  void fillRoundRect(int x, int y, int w, int h, int, uint8_t c) { fillRect(x + 2, y, w - 4, h, c); fillRect(x, y + 2, w, h - 4, c); }
  void fillEllipse(int x, int y, int a, int b, uint8_t c) {
    if (a <= 0 || b <= 0) return;
    for (int j = -b; j <= b; j++) for (int i = -a; i <= a; i++) if ((float)i * i / (a * a) + (float)j * j / (b * b) <= 1) dot(x + i, y + j, c);
  }
  void fillCircle(int x, int y, int r, uint8_t c) { fillEllipse(x, y, r, r, c); }
  void fillTriangle(int ax, int ay, int bx, int by, int cx, int cy, uint8_t c) {
    auto e = [](int ax, int ay, int bx, int by, int x, int y) { return (bx - ax) * (y - ay) - (by - ay) * (x - ax); };
    for (int y = min(ay, min(by, cy)); y <= max(ay, max(by, cy)); y++)
      for (int x = min(ax, min(bx, cx)); x <= max(ax, max(bx, cx)); x++) {
        int p = e(ax, ay, bx, by, x, y), q = e(bx, by, cx, cy, x, y), r = e(cx, cy, ax, ay, x, y);
        if ((p >= 0 && q >= 0 && r >= 0) || (p <= 0 && q <= 0 && r <= 0)) dot(x, y, c);
      }
  }
  void pushSprite(int, int) {}
};
