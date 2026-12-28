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
  uint8_t bytes[160 * 140];  // 4 bits for each pixel
  uint32_t pal[16];
  M5Canvas(int*) {}
  void setPaletteColor(int i, uint32_t c) { pal[i] = c; }
  void* getBuffer() { return bytes; }
  void pushSprite(int, int) {}
};
