#include "../../src/display/Rgb565Transfer.h"
#include <cassert>
#include <vector>
#include <algorithm>

struct FakeSpi {
  bool busy = false;
  size_t pendingPixels = 0, batches = 0;
  uint32_t fifo[16] = {};
  std::vector<uint8_t> bytes;
  void wait() {
    if (!busy)
      return;
    for (size_t i = 0; i < pendingPixels * 2; ++i)
      bytes.push_back(uint8_t(fifo[i / 4] >> ((i % 4) * 8)));
    busy = false;
  }
  void start(const uint32_t* words, size_t count) {
    assert(!busy && count > 0 && count <= 32);
    std::copy_n(words, (count + 1) / 2, fifo);
    pendingPixels = count;
    busy = true;
    ++batches;
  }
};

int main() {
  assert(display::packPixelPair(0x1234, 0xabcd) == 0xcdab3412U);
  for (size_t count = 0; count <= 2049; ++count) {
    // ASan catches even a single halfword read beyond the final odd pixel.
    for (size_t offset : {0, 1}) {
      std::vector<uint16_t> source(count + offset);
      for (size_t i = 0; i < source.size(); ++i)
        source[i] = uint16_t(i * 7919 + count * 13);
      const auto original = source;
      FakeSpi spi;
      const uint16_t* pixels = count ? source.data() + offset : nullptr;
      display::writeRgb565(pixels, count, spi);
      assert(!spi.busy);
      assert(spi.bytes.size() == count * 2);
      assert(spi.batches == (count + 31) / 32);
      for (size_t i = 0; i < count; ++i) {
        assert(spi.bytes[i * 2] == uint8_t(pixels[i] >> 8));
        assert(spi.bytes[i * 2 + 1] == uint8_t(pixels[i]));
      }
      assert(source == original);
    }
  }
  // Repeated window/band writes and partial regions must preserve byte order
  // across odd lengths, rather than padding a pixel onto the wire.
  FakeSpi spi;
  uint16_t colors[] = {0xf800, 0x07e0, 0x001f, 0xffff, 0x0000};
  display::writeRgb565(colors, 3, spi);
  display::writeRgb565(colors + 3, 2, spi);
  assert((spi.bytes == std::vector<uint8_t>{0xf8, 0x00, 0x07, 0xe0, 0x00, 0x1f, 0xff, 0xff, 0, 0}));
}
