// Runs the board's animation on a Mac. Writes 320x140 RGB frames to stdout. tools/film.py builds and uses it.
//   sim <ms per frame> <night 0|1> <day part 0-100> <mood number>:<act or -1>:<seconds>:<sessions>:<subagents>:<agent hours>:<cat 0|1> ...
#include "../../firmware/src/scene.h"

int main(int argc, char** argv) {
  const int step = atoi(argv[1]);
  night = atoi(argv[2]); dayPart = atoi(argv[3]) / 100.0f;
  srand(7);
  int mood = -1; uint32_t since = simNow;
  for (int k = 4; k < argc; k++) {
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
