#pragma once
#include <stddef.h>
#include <stdint.h>

namespace display {
// The SPI FIFO sends the lowest byte of each word first. Swap the bytes within
// each RGB565 pixel, retaining pixel order. Halfword reads also support sources
// aligned to two bytes rather than four, without reading past an odd tail.
inline uint32_t packPixelPair(uint16_t first, uint16_t second) {
  const uint32_t pair = uint32_t(first) | (uint32_t(second) << 16);
  return ((pair & 0x00ff00ffU) << 8) | ((pair & 0xff00ff00U) >> 8);
}

// A sink owns the FIFO: wait() completes the previous batch; start() loads up
// to 32 pixels and begins transmission. Prepare the next batch while the last
// one is on the wire, then wait before touching the hardware FIFO. Return only
// after the final batch completes, so callers may reuse buffers/change D/C.
template <class Sink> void writeRgb565(const uint16_t* pixels, size_t count, Sink& sink) {
  alignas(4) uint32_t words[16];
  while (count) {
    const size_t batch = count < 32 ? count : 32;
    size_t i = 0;
    for (; i + 1 < batch; i += 2)
      words[i / 2] = packPixelPair(pixels[i], pixels[i + 1]);
    if (i < batch)
      words[i / 2] = packPixelPair(pixels[i], 0);
    sink.wait();
    sink.start(words, batch);
    pixels += batch;
    count -= batch;
  }
  sink.wait();
}
} // namespace display
