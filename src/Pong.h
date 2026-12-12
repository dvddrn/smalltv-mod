#pragma once
#include <math.h>
#include <stdint.h>

// Pure simulation: no networking or display calls. Units are pixels / seconds.
struct Pong {
  float bx = 120, by = 134, vx = -120, vy = 45, player = 134, cpu = 134;
  float wait = 0.8f;
  uint8_t you = 0, opponent = 0;
  bool finished = false;
  void reset() {
    *this = Pong();
  }
  void serve(bool toPlayer) {
    bx = 120;
    by = 134;
    vx = toPlayer ? -120 : 120;
    vy = ((you + opponent) & 1) ? -45 : 45;
    wait = 0.8f;
  }
  void target(int y) {
    player = fmaxf(76, fminf(192, float(y)));
  }
  void step(float dt) {
    if (finished)
      return;
    // AI has a speed limit, so it can miss angled shots.
    float d = by - cpu, travel = 65 * dt;
    cpu += fmaxf(-travel, fminf(travel, d));
    cpu = fmaxf(76, fminf(192, cpu));
    if (wait > 0) {
      wait = fmaxf(0, wait - dt);
      return;
    }
    float previousX = bx;
    bx += vx * dt;
    by += vy * dt;
    if (by < 60) {
      by = 120 - by;
      vy = fabsf(vy);
    }
    if (by > 208) {
      by = 416 - by;
      vy = -fabsf(vy);
    }
    if (vx < 0 && previousX >= 25 && bx <= 25 && fabsf(by - player) <= 19) {
      bx = 25;
      vx = fminf(190, fabsf(vx) + 7);
      vy = (by - player) * 6;
    }
    if (vx > 0 && previousX <= 215 && bx >= 215 && fabsf(by - cpu) <= 19) {
      bx = 215;
      vx = -fminf(190, fabsf(vx) + 7);
      vy = (by - cpu) * 6;
    }
    if (bx < 4 || bx > 236) {
      bool missed = bx < 4;
      if (missed)
        ++opponent;
      else
        ++you;
      finished = you >= 7 || opponent >= 7;
      serve(missed);
    }
  }
};
