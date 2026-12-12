#include "../../src/Pong.h"
#include <assert.h>
int main() {
  Pong p;
  p.target(-999);
  assert(p.player == 76);
  p.target(999);
  assert(p.player == 192);
  p.reset();
  p.wait = 0;
  p.bx = 26;
  p.by = 134;
  p.player = 134;
  p.vx = -120;
  p.vy = 0;
  p.step(.008f);
  p.step(.008f);
  assert(p.vx > 0 && p.you == 0 && p.opponent == 0);
  p.by = 60;
  p.vy = -80;
  p.bx = 120;
  p.step(.008f);
  assert(p.vy > 0 && p.by >= 60);
  p.by = 208;
  p.vy = 80;
  p.step(.008f);
  assert(p.vy < 0 && p.by <= 208);
  p.reset();
  p.wait = 0;
  p.bx = 3;
  p.by = 80;
  p.player = 192;
  p.step(.008f);
  assert(p.opponent == 1 && p.wait > 0 && p.bx == 120);
  p.you = 6;
  p.wait = 0;
  p.bx = 237;
  p.by = 80;
  p.step(.008f);
  assert(p.you == 7 && p.finished);
  float x = p.bx;
  p.step(.008f);
  assert(p.bx == x);
  p.reset();
  assert(p.you == 0 && p.opponent == 0 && !p.finished);
  // Long-running simulation remains inside its field, with finite velocities.
  for (int i = 0; i < 100000 && !p.finished; i++) {
    p.target(134 + 100 * sinf(i * .01f));
    p.step(.008f);
    assert(isfinite(p.bx) && isfinite(p.by) && p.by >= 60 && p.by <= 208);
  }
}
