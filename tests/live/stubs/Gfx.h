#pragma once
#include <stdint.h>
// Non-identity correction catches both missing tint and double-tint errors.
inline uint16_t gfxTint(uint16_t color) {
  return color ^ 0x0020;
}
void gfxBlitRegionBegin(int, int, int, int);
void gfxBlitRow(uint16_t*, uint32_t);
void gfxBlitEnd();
