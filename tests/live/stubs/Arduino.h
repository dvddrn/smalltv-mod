#pragma once
#include <stdint.h>
#include <stdlib.h>
#define PROGMEM
#define pgm_read_byte(p) (*(p))
extern uint32_t testMillis;
inline uint32_t millis() {
  return testMillis;
}
inline uint32_t micros() {
  static uint32_t ticks = 0;
  return testMillis * 1000 + ++ticks;
}
inline void yield() {
}
