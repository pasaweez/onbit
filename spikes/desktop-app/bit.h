#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
enum { BIT_W = 60, BIT_H = 70 };  // dots
// mood: 0 walk, 1 work, 2 ask, 3 happy, 4 stand. dir: -1 left, 0 front, 1 right. out: BIT_W * BIT_H RGBA pixels.
void bit_draw(double seconds, int mood, int dir, uint8_t* out);
#ifdef __cplusplus
}
#endif
