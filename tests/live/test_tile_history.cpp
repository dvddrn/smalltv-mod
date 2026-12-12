#include "../../games/platformer/render/TileHistory.h"
#include <array>
#include <cassert>
#include <iostream>
#include <vector>
using Tile = std::array<uint16_t, 64>;
int main() {
  platformer::TileHistory cache;
  cache.invalidate();
  std::vector<Tile> previous(900);
  std::vector<bool> known(900, false);
  uint32_t random = 17;
  for (int frame = 0; frame < 12; ++frame) {
    for (int index = 0; index < 900; ++index) {
      Tile pixels;
      for (int i = 0; i < 64; ++i) {
        random = random * 1664525 + 1013904223;
        // Solid colors, two-color patterns (exceeding the pool), and arbitrary
        // richly colored textures. No artwork assumptions may cause false skips.
        pixels[i] = index % 3 == 0   ? uint16_t(index)
                    : index % 3 == 1 ? uint16_t(random & 1)
                                     : uint16_t(random >> 16);
      }
      if (frame % 2 && known[index])
        pixels = previous[index];
      const bool changed = cache.changed(index % 15, index / 15, pixels.data(), 16);
      if (!changed)
        assert(known[index] && previous[index] == pixels);
      previous[index] = pixels;
      known[index] = true;
    }
  }
  assert(cache.uncacheable > 0);
  if (platformer::TileHistory::patternCapacity)
    assert(cache.evictions > 0);
  // Solid -> patterned -> detailed -> solid, plus invalidation and forced draws.
  Tile pixels;
  pixels.fill(0xf800);
  cache.invalidate();
  assert(cache.changed(0, 0, pixels.data(), 16));
  assert(!cache.changed(0, 0, pixels.data(), 16));
  pixels[63] = 0x07e0;
  assert(cache.changed(0, 0, pixels.data(), 16));
  assert(cache.changed(0, 0, pixels.data(), 16) == (platformer::TileHistory::patternCapacity == 0));
  pixels[32] = 0x001f;
  assert(cache.changed(0, 0, pixels.data(), 16));
  assert(cache.changed(0, 0, pixels.data(), 16));
  pixels.fill(0xf800);
  assert(cache.changed(0, 0, pixels.data(), 16));
  assert(!cache.changed(0, 0, pixels.data(), 16));
  cache.invalidateRegion(1, 1, 1, 1);
  assert(cache.changed(0, 0, pixels.data(), 16));
  assert(cache.changed(0, 0, pixels.data(), 16, true));
  assert(!cache.changed(0, 0, pixels.data(), 16));
  // Cover two-byte source alignment and an odd row stride as well as the
  // aligned pair-load path used by the current stripe renderer.
  for (int offset : {0, 1}) {
    for (int stride : {16, 17}) {
      std::array<uint16_t, 80> source;
      source.fill(0xa55a);
      cache.invalidate();
      assert(cache.changed(0, 0, source.data() + offset, stride));
      assert(!cache.changed(0, 0, source.data() + offset, stride));
      source[offset + 3 * stride + 15] = 0x1234;
      assert(cache.changed(0, 0, source.data() + offset, stride));
      assert(cache.changed(0, 0, source.data() + offset, stride) ==
             (platformer::TileHistory::patternCapacity == 0));
    }
  }
  std::cout
      << "Tile cache: exact comparisons, eviction, rich artwork fallback and invalidation passed.\n";
}
