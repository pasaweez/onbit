// The timer runs on the board, so it also works on a power bank with no Mac.
#pragma once
#include <stdint.h>

enum TimerState { T_OFF, T_PICK, T_RUN, T_PAUSE, T_RING };
static const uint32_t MINUTE = 60000;
// Minutes. The first is a Pomodoro: 25 of focus, then 5 of rest, and 15 after each fourth focus. 0 counts up.
static const uint8_t TIMES[] = {25, 5, 10, 15, 20, 30, 45, 60, 0};
static const int TIME_COUNT = sizeof(TIMES);

struct Timer {
  TimerState state = T_OFF;
  int item = 0;        // of TIMES. It stays for the next time.
  bool rest = false;   // a Pomodoro break
  int rounds = 0;      // focus parts that are done
  uint32_t from = 0, done = 0;  // when this part started or went on, and the time before that
  uint32_t touched = 0; int rings = 0;

  bool pomodoro() const { return item == 0; }
  uint32_t length() const { return (rest ? rounds % 4 ? 5 : 15 : TIMES[item]) * MINUTE; }  // 0: no end
  uint32_t spent(uint32_t now) const { return done + (state == T_RUN ? now - from : 0); }
  uint32_t shown(uint32_t now) const {  // seconds on the screen. Counting down, 0:00 comes only at the end.
    if (state == T_PICK) return TIMES[item] * 60;
    if (state == T_RING) return 0;
    const uint32_t s = spent(now), all = length();
    return all ? (s >= all ? 0 : (all - s + 999) / 1000) : s / 1000;
  }
  void open(uint32_t now) { state = T_PICK; touched = now; }

  // A, B, or C. False: this button is not for the timer.
  bool press(char b, uint32_t now) {
    touched = now;
    switch (state) {
      case T_RING: state = T_OFF; return true;
      case T_PICK:
        if (b == 'B') { state = T_RUN; from = now; done = 0; rest = false; rounds = 0; }
        else if (b == 'C') item = (item + 1) % TIME_COUNT;
        else if (item) item--;
        else state = T_OFF;
        return true;
      case T_RUN:
        if (b == 'B') { done = spent(now); state = T_PAUSE; }
        return b != 'A';
      case T_PAUSE:
        if (b == 'B') { from = now; state = T_RUN; }
        if (b == 'C') state = T_OFF;
        return b != 'A';
      default: return false;
    }
  }

  // True: play the tune now.
  bool tick(uint32_t now) {
    if (state == T_PICK && now - touched > 30000) state = T_OFF;
    if (state == T_RING && rings < 3 && now - from > rings * 10000u) { rings++; return true; }
    if (state != T_RUN || !length() || spent(now) < length()) return false;
    from = now; done = 0;
    if (pomodoro()) { rest = !rest; rounds += rest; }
    else { state = T_RING; rings = 1; }
    return true;
  }
};
static Timer timer;
