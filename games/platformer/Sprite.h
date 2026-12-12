#pragma once
#include <Arduino.h>
#include "Character.h"
namespace platformer {
// 12 x 16 source pixels, sized by Character::pixelScale: pink ears, a right-facing snout, rosy
// cheek, red dress and black shoes. The last rows retain the two-frame walking pose.
static const char hero[16][13] PROGMEM = {
    "...P.P......", "...PPPPPP...", "..PPPWWPPPN.", "..PPPWEPPPNN", "..PPPPPPPPNN", "..PPCCPPPP..",
    "...PCPPMP...", "....PPPP....", "...RRRRR....", ".PPRRRRRPP..", "...RRRRRR...", "..RRRRRRR...",
    "..RRRRRRR...", "....P..P....", "....P..P....", "...KK..KK..."};
// Derive the left-facing variant from the same artwork so sprite edits only
// need to be made once. Mirror the complete walking pose, including the feet.
inline char heroPixel(int x, int y, bool facingRight, int frame) {
  if (x < 0 || x >= 12 || y < 0 || y >= 16)
    return '.';
  int sourceX = facingRight ? x : 11 - x;
  if (y >= 12 && frame)
    sourceX += sourceX < 6 ? -1 : 1;
  if (sourceX < 0 || sourceX >= 12)
    return '.';
  return pgm_read_byte(&hero[y][sourceX]);
}
inline uint16_t colour(char c) {
  switch (c) {
  case 'P':
    return 0xf5ba;
  case 'N':
    return 0xdc15;
  case 'C':
    return 0xec56;
  case 'M':
    return 0xbab1;
  case 'W':
    return 0xffff;
  case 'E':
    return 0x2926;
  case 'R':
    return 0xea2a;
  case 'K':
    return 0x2926;
  default:
    return 0;
  }
}
} // namespace platformer
