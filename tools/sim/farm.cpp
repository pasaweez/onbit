// The clock mode on a Mac. tools/farm_film.py builds and uses it.
//   farm <farm.pix> test
//   farm <farm.pix> <local seconds since 1970> <seconds> <ms per frame> <weeks> <place to show, or -1>  > 320x240 RGB frames
#include "../../firmware/src/farm.h"
#include <cassert>
#include <cstdlib>
#include <vector>
using namespace farm;

static int test() {
  const uint32_t day = 20818 * 86400u;  // 2026-12-31, a Thursday
  int seen[PLACES] = {};
  for (uint32_t s = day + 18 * 3600; s < day + 21 * 3600; s += 60) seen[plan(s)]++;
  for (int n : seen) assert(n >= 12);  // three hours of one evening show every place
  assert(plan(day + 23 * 3600) == HOME && plan(day + 3 * 3600 + 600) == HOME && plan(day + 6 * 3600 + 60) == FIELD);
  for (int b = 0; b < 6; b++) {
    const uint32_t visit = day + 10 * 3600 + FIRST + b * PICK;
    assert(grown(b, visit) >= .9f);  // ripe when the robot comes
    assert(grown(b, visit + PICK / 4 + 1) < .12f);  // then it is seed again
    assert(grown(b, day + 5 * 3600) == 1);  // and it waits in the night
  }
  // One afternoon: the robot gets to every place of the plan in time, stays on the map, and is never under the sign.
  Farm f; int late = 0, work = 0;
  for (uint32_t ms = 1; ms < 6 * 3600 * 1000u; ms += 50) {
    const uint32_t s = day + 12 * 3600 + ms / 1000; f.draw(s, true, ms, 3);
    const float x = f.x - (f.room < 0 ? f.camX : 0), y = f.y - (f.room < 0 ? f.camY : 0);
    assert(x >= 6 && x <= W - 6 && y >= 13 && y <= H);
    assert(y - 14 >= Farm::SY + Farm::SH || x + 8 <= Farm::SX);
    if (f.walking) late++; else { work++; assert(f.in == plan(s) || s % 60 == 0); }
  }
  assert(late < work / 3);
  puts("ok"); return 0;
}

int main(int argc, char** argv) {
  static std::vector<uint8_t> data(1 << 20);
  FILE* in = fopen(argv[1], "rb"); if (!in || fread(data.data(), 1, data.size(), in) < 768 + MAP_W * MAP_H + 3 * W * H) return 1;
  pix = data.data();
  if (argc == 3) return test();
  const uint32_t s = strtoul(argv[2], 0, 10), all = atoi(argv[3]) * 1000, step = atoi(argv[4]);
  if (atoi(argv[6]) >= 0) { robotFarm.extra = atoi(argv[6]) ? atoi(argv[6]) : PLACES; robotFarm.extraAt = 1; }
  for (uint32_t ms = 1; ms <= all; ms += step) {
    robotFarm.draw(s + ms / 1000, s > 86400 * 365, ms, atoi(argv[5]));
    for (int y = 0; y < 240; y++) { uint16_t row[320]; line(y, row); for (uint16_t c : row) { putchar(c >> 8 & 0xF8); putchar(c >> 3 & 0xFC); putchar(c << 3 & 0xF8); } }
  }
}
