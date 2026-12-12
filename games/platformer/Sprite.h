#pragma once
#include <Arduino.h>
namespace platformer {
// 12 x 16 source pixels, rendered at 2x. The eye/nose point right.
static const char hero[16][13] PROGMEM = {
    "....HHHH....", "...HHHHHH...", "...HSSSSS...", "...SSSSESS..", "...SSSSSSS..", "....SSSS....",
    "...BBBBBB...", "..SBBBBBBS..", "..SBBBBBBS..", "...BBBBBB...", "...DDDDDD...", "...DDDDDD...",
    "...DD..DD...", "...DD..DD...", "..KKK..KKK..", "..KKK..KKK.."};
inline uint16_t colour(char c) {
  switch (c) {
  case 'H':
    return 0xfbc0;
  case 'S':
    return 0xfdcb;
  case 'E':
    return 0x0841;
  case 'B':
    return 0x365f;
  case 'D':
    return 0x21b4;
  case 'K':
    return 0xffff;
  default:
    return 0;
  }
}
} // namespace platformer
