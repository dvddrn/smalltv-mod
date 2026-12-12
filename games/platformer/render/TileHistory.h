#pragma once
#include <stdint.h>
#include <string.h>

// Set to 256 to reproduce the experimental two-color pattern-pool variant.
// Zero keeps only solid-color history; all non-solid tiles are sent normally.
#ifndef PLATFORMER_PATTERN_CAPACITY
#define PLATFORMER_PATTERN_CAPACITY 0
#endif

namespace platformer {
// Exact, content-derived comparison, independent of scene/sprite design.
// Solid tiles need only a RGB565 value and a two-bit tag. Two-color tiles use
// a bounded shared pattern pool. Detailed tiles and evicted patterns are always
// redrawn; neither hashing nor successful compression is required for correctness.
class TileHistory {
public:
  static constexpr int tileWidth = 16, tileHeight = 4;
  static constexpr int columns = 240 / tileWidth, rows = 240 / tileHeight;
  static constexpr int patternCapacity = PLATFORMER_PATTERN_CAPACITY;

  TileHistory() {
    invalidate();
  }
  void invalidate() {
    memset(kinds, 0, sizeof(kinds));
    memset(owners, 0xff, sizeof(owners));
    nextSlot = 0;
    checked = uncacheable = evictions = 0;
  }
  void invalidateRegion(int x, int y, int width, int height) {
    for (int row = y / tileHeight; row <= (y + height - 1) / tileHeight; ++row)
      for (int column = x / tileWidth; column <= (x + width - 1) / tileWidth; ++column)
        forget(row * columns + column);
  }
  bool changed(int column, int row, const uint16_t* pixels, int stride, bool force = false) {
    ++checked;
    const int index = row * columns + column;
    const uint16_t first = pixels[0];
    if (isSolid(pixels, stride, first)) {
      if (!force && kind(index) == solid && values[index] == first)
        return false;
      forget(index);
      values[index] = first;
      setKind(index, solid);
      return true;
    }
    if (patternCapacity == 0) {
      forget(index);
      ++uncacheable;
      return true;
    }
    Pattern next = {};
    next.first = first;
    next.second = first;
    bool twoColors = false;
    for (int y = 0; y < tileHeight; ++y) {
      for (int x = 0; x < tileWidth; ++x) {
        const uint16_t color = pixels[y * stride + x];
        if (color == first)
          continue;
        if (!twoColors) {
          next.second = color;
          twoColors = true;
        } else if (color != next.second) {
          forget(index);
          ++uncacheable;
          return true;
        }
        const int bit = y * tileWidth + x;
        next.mask[bit / 32] |= uint32_t(1) << (bit % 32);
      }
    }
    const bool cached = kind(index) == patterned;
    const int slot = cached ? values[index] : allocate(index);
    const Pattern& previous = patterns[slot];
    // Do not read an uninitialized newly allocated pattern.
    const bool dirty = force || !cached || next.first != previous.first ||
                       next.second != previous.second || next.mask[0] != previous.mask[0] ||
                       next.mask[1] != previous.mask[1];
    patterns[slot] = next;
    values[index] = slot;
    setKind(index, patterned);
    return dirty;
  }
  uint32_t checked = 0, uncacheable = 0, evictions = 0;

private:
  enum Kind { unknown, solid, patterned };
  struct Pattern {
    uint16_t first, second;
    uint32_t mask[2];
  };
  static_assert(sizeof(Pattern) == 12, "Pattern memory budget changed");
  Pattern patterns[patternCapacity ? patternCapacity : 1];
  uint16_t owners[patternCapacity ? patternCapacity : 1];
  // A solid color or a pool slot, interpreted only when its tag is known.
  uint16_t values[columns * rows];
  uint8_t kinds[(columns * rows + 3) / 4] = {};
  uint16_t nextSlot = 0;

  static bool isSolid(const uint16_t* pixels, int stride, uint16_t color) {
    // Render stripes are four-byte aligned. memcpy respects strict aliasing;
    // the alignment hint lets the ESP8266 load pairs of pixels at once.
    if ((reinterpret_cast<uintptr_t>(pixels) & 3) == 0 && (stride & 1) == 0) {
      const uint32_t packed = uint32_t(color) | (uint32_t(color) << 16);
      for (int y = 0; y < tileHeight; ++y) {
        const uint16_t* row =
            static_cast<const uint16_t*>(__builtin_assume_aligned(pixels + y * stride, 4));
        for (int x = 0; x < tileWidth; x += 2) {
          uint32_t pair;
          memcpy(&pair, row + x, sizeof(pair));
          if (pair != packed)
            return false;
        }
      }
    } else {
      for (int y = 0; y < tileHeight; ++y)
        for (int x = 0; x < tileWidth; ++x)
          if (pixels[y * stride + x] != color)
            return false;
    }
    return true;
  }
  Kind kind(int index) const {
    return Kind((kinds[index / 4] >> ((index % 4) * 2)) & 3);
  }
  void setKind(int index, Kind value) {
    const int shift = (index % 4) * 2;
    kinds[index / 4] = (kinds[index / 4] & ~(3U << shift)) | (uint8_t(value) << shift);
  }
  void forget(int index) {
    if (kind(index) == patterned)
      owners[values[index]] = UINT16_MAX;
    setKind(index, unknown);
  }
  int allocate(int index) {
    const int slot = nextSlot;
    nextSlot = (nextSlot + 1) % (patternCapacity ? patternCapacity : 1);
    if (owners[slot] != UINT16_MAX) {
      setKind(owners[slot], unknown);
      ++evictions;
    }
    owners[slot] = index;
    return slot;
  }
};
} // namespace platformer
