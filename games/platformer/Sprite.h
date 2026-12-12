#pragma once
#include <Arduino.h>
namespace platformer {
// 12 x 16 source pixels at 2x: pink ears, a right-facing snout, rosy cheek,
// red dress and black shoes. The last rows retain the two-frame walking pose.
static const char hero[16][13] PROGMEM = {
    "...P.P......", "...PPPPPP...", "..PPPWWPPPN.", "..PPPWEPPPNN", "..PPPPPPPPNN", "..PPCCPPPP..",
    "...PCPPMP...", "....PPPP....", "...RRRRR....", ".PPRRRRRPP..", "...RRRRRR...", "..RRRRRRR...",
    "..RRRRRRR...", "....P..P....", "....P..P....", "...KK..KK..."};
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
