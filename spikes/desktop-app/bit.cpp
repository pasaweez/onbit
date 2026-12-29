// The robot of firmware/src/scene.h without its landscape.
#include "../../firmware/src/scene.h"
#include "bit.h"

void bit_draw(double seconds, int mood, int dir, uint8_t* out) {
  static const uint8_t NOTHING = 255;
  const float t = fmod(seconds, 3600);
  Pose p;
  p.gx = dir;
  if (fmodf(t, 3.4f) < .13f) p.eyes = BLINK;
  if (mood == 0) { p.lift = 1 + (int)(t / .16f) % 2; p.tall = p.lift == 1 ? 1.03f : .97f; }
  if (mood == 1) { p.gy = 1; const bool up = (int)(t / .14f) % 2; p.armL = up ? .5f : .2f; p.armR = up ? .2f : .5f; }
  if (mood == 2) { jump(t, .9f, 26, p); p.eyes = WIDE; p.mouth = TALK; p.armR = 1.5f; }
  if (mood == 3) dance(t, p);
  px.fillSprite(NOTHING);
  bot(160 + p.dx, GROUND - p.y, p, HATS[0]);
  for (int y = 0; y < BIT_H; y++)
    for (int x = 0; x < BIT_W; x++, out += 4) {
      const uint8_t c = px.at[y][x + (Dots::W - BIT_W) / 2];
      const uint32_t rgb = c == NOTHING ? 0 : PALETTE[0][c];
      out[0] = rgb >> 16; out[1] = rgb >> 8; out[2] = rgb; out[3] = c == NOTHING ? 0 : 255;
    }
}
