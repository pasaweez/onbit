// Runs the board's animation on a Mac. Writes 320x140 RGB frames to stdout. tools/film.py builds and uses it.
//   sim <ms per frame> "<SKY line>" "<SKIN line>" "<JOB line>" <mood number>:<act or -1>:<seconds>:<sessions>:<subagents>:<agent hours>:<cat 0|1> ...
#include "../../firmware/src/scene.h"
#include <cassert>

// sim test: the rules of the timer
static int test() {
  Timer t; uint32_t n = 4294000000u;  // the clock of the board starts again during this test
  auto go = [&](uint32_t s) { int rang = 0; for (uint32_t k = 0; k < s * 10; k++) { n += 100; rang += t.tick(n); } return rang; };
  assert(!t.press('B', n)); t.open(n); assert(t.shown(n) == 1500);
  t.press('C', n); assert(t.shown(n) == 300); t.press('B', n); assert(t.state == T_RUN);
  assert(go(100) == 0 && t.shown(n) == 200 && !t.press('A', n));   // A still opens the list
  t.press('B', n); go(500); assert(t.shown(n) == 200); t.press('B', n);  // a break in the count
  assert(go(199) == 0 && t.shown(n) == 1); assert(go(2) == 1 && t.state == T_RING);
  assert(go(60) == 2); t.press('A', n); assert(t.state == T_OFF);  // rings three times in all
  t.open(n); assert(t.item == 1); t.press('A', n); t.press('A', n); assert(t.state == T_OFF);  // up from the first closes it
  t.open(n); t.press('B', n);
  assert(go(1500) == 1 && t.rest && t.length() == 5 * MINUTE); assert(go(300) == 1 && !t.rest);
  for (int k = 0; k < 2; k++) go(1800);
  assert(go(1500) == 1 && t.rounds == 4 && t.length() == 15 * MINUTE);  // the long break
  t.press('B', n); t.press('C', n); assert(t.state == T_OFF);
  t.item = TIME_COUNT - 1; t.open(n); t.press('B', n); assert(go(7265) == 0 && t.shown(n) == 7265);  // counts up
  t.press('B', n); t.press('C', n); t.open(n); go(31); assert(t.state == T_OFF);
  assert(setSky("SKY 1 50 80 0 12130F 12130F 55564F 8C8D84 F2F0E6 1") && dots);
  assert(setSky("SKY 1 50 80 0 232A5C 1E3A3A 152B2C 2F3A72 F2F0E6") && !dots && !setSky("SKY 1 50"));  // an old Mac script sends no theme
  puts("ok"); return 0;
}

int main(int argc, char** argv) {
  if (argc == 2 && !strcmp(argv[1], "test")) return test();
  if (const char* e = getenv("TIMER")) {  // "<state> <item> <seconds that are over> <rest> <rounds>"
    int s, i, over, rest, rounds;
    if (sscanf(e, "%d %d %d %d %d", &s, &i, &over, &rest, &rounds) != 5) return 1;
    timer.state = (TimerState)s; timer.item = i; timer.done = over * 1000; timer.rest = rest; timer.rounds = rounds; timer.from = simNow;
  }
  const int step = atoi(argv[1]);
  if (!setSky(argv[2]) || !setSkin(argv[3]) || !setJobs(argv[4])) return 1;
  srand(7);
  int mood = -1; uint32_t since = simNow;
  for (int k = 5; k < argc; k++) {
    int m, act; float seconds; int guest;
    if (sscanf(argv[k], "%d:%d:%f:%d:%d:%f:%d", &m, &act, &seconds, &load, &subs, &grown, &guest) != 7) return 1;
    catNow = guest;
    if (m != mood) { mood = m; since = simNow; }
    forced = act;
    for (const uint32_t end = simNow + seconds * 1000; simNow < end; simNow += step) {
      drawMascot((Mood)m, since);
      for (uint8_t two : stage.bytes) for (int p : {two >> 4, two & 15}) {
        const uint32_t c = stage.pal[p];
        putchar(c >> 16); putchar(c >> 8 & 255); putchar(c & 255);
      }
    }
  }
}
