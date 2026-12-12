#pragma once
#include "Character.h"
#include <math.h>
#include <stdint.h>
namespace platformer {
struct Platform {
  int x, y, w;
};
static const Platform platforms[] = {{240, 166, 72}, {410, 132, 64},  {650, 158, 96},
                                     {950, 166, 80}, {1140, 132, 72}, {1460, 158, 100},
                                     {1800, 166, 80}};
struct Simulation {
  static constexpr int width = Character::width, height = Character::height, ground = 217;
  float x = 48, y = ground - height, vx = 0, vy = 0;
  bool grounded = true, facingRight = true;
  float coyote = .10f, buffer = 0, walk = 0;
  void reset() {
    *this = Simulation();
  }
  void jump() {
    buffer = .12f;
  }
  void step(float dt, int move) {
    const float target = move * 90.f, accel = (move ? 700.f : 900.f) * dt;
    vx += fmaxf(-accel, fminf(accel, target - vx));
    const float previousX = x;
    x = fmaxf(0, fminf(2200.f, x + vx * dt));
    // Remember actual travel, including momentum during a reversal. Standing
    // still, jumping vertically or pressing into a wall retains the last facing.
    if (x != previousX)
      facingRight = x > previousX;
    if ((x == 0 && vx < 0) || (x == 2200 && vx > 0))
      vx = 0;
    walk += fabsf(vx) * dt;
    coyote = grounded ? .10f : fmaxf(0, coyote - dt);
    if (buffer > 0 && coyote > 0) {
      vy = -300;
      grounded = false;
      coyote = 0;
      buffer = 0;
    }
    buffer = fmaxf(0, buffer - dt);
    float previousBottom = y + height;
    vy = fminf(430, vy + 780 * dt);
    y += vy * dt;
    grounded = false;
    float landing = ground;
    if (vy >= 0)
      for (const auto& p : platforms)
        if (x + width > p.x && x < p.x + p.w && previousBottom <= p.y + .01f && y + height >= p.y)
          landing = fminf(landing, p.y);
    if (vy >= 0 && y + height >= landing) {
      y = landing - height;
      vy = 0;
      grounded = true;
    }
  }
};
} // namespace platformer
