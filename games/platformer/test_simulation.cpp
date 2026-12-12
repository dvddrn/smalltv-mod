#include "Simulation.h"
#include <assert.h>
int main() {
  using namespace platformer;
  Simulation s;
  for (int i = 0; i < 125; ++i)
    s.step(.008f, 1);
  assert(s.x > 125 && s.x < 140 && s.grounded && s.y == 176);
  float before = s.x;
  s.jump();
  s.step(.008f, 1);
  assert(s.vy < 0 && !s.grounded);
  float startY = s.y;
  for (int i = 0; i < 25; ++i)
    s.step(.008f, 1);
  assert(s.y < startY - 20 && s.x > before);
  for (int i = 0; i < 250; ++i)
    s.step(.008f, 0);
  assert(s.grounded && s.vx == 0);
  s.reset();
  s.x = 250;
  s.y = 120;
  s.vy = 30;
  s.grounded = false;
  for (int i = 0; i < 100; ++i)
    s.step(.008f, 0);
  assert(s.grounded && s.y == 134);
  s.jump();
  s.step(.008f, 0);
  assert(s.vy < 0);
  s.reset();
  s.x = 0;
  for (int i = 0; i < 1000; ++i)
    s.step(.008f, -1);
  assert(s.x == 0);
  s.x = 2200;
  for (int i = 0; i < 1000; ++i)
    s.step(.008f, 1);
  assert(s.x == 2200);
  // A world boundary blocks only outward movement; reverse must always work.
  for (int i = 0; i < 125; ++i)
    s.step(.008f, -1);
  assert(s.x < 2120 && s.vx < 0);
  s.x = 0;
  s.vx = 0;
  for (int i = 0; i < 125; ++i)
    s.step(.008f, 1);
  assert(s.x > 80 && s.vx > 0);
  // Facing follows actual movement and survives stopping / vertical jumping.
  s.reset();
  assert(s.facingRight);
  for (int i = 0; i < 30; ++i)
    s.step(.008f, -1);
  assert(!s.facingRight);
  for (int i = 0; i < 100; ++i)
    s.step(.008f, 0);
  assert(s.vx == 0 && !s.facingRight);
  s.jump();
  s.step(.008f, 0);
  assert(!s.facingRight && !s.grounded);
  for (int i = 0; i < 100; ++i)
    s.step(.008f, 1);
  assert(s.facingRight);
  // Opposite input does not flip the sprite while momentum still carries her right.
  s.vx = 90;
  s.step(.008f, -1);
  assert(s.vx > 0 && s.facingRight);
  for (int i = 0; i < 30; ++i)
    s.step(.008f, -1);
  assert(s.vx < 0 && !s.facingRight);
  s.x = 0;
  s.vx = 0;
  for (int i = 0; i < 30; ++i)
    s.step(.008f, -1);
  assert(s.x == 0 && !s.facingRight);
  s.reset();
  assert(s.facingRight);
  // No spontaneous air-jumps; long-running movement stays finite and above the floor.
  s.reset();
  for (int i = 0; i < 100000; ++i) {
    if (i % 130 == 0)
      s.jump();
    s.step(.008f, i % 2000 < 1000 ? 1 : -1);
    assert(isfinite(s.x) && isfinite(s.y) && s.y <= 176.01f && s.x >= 0 && s.x <= 2200);
  }
}
