// Run the actual production sink against a simulated SPI register bank. This
// checks full FIFO and partial-tail branches, lengths and register preservation.
#include "../../src/display/Esp8266GameSPI.h"
#include <vector>
#include <cassert>
uint32_t testSpiUser1 = 0;
volatile uint32_t testFifo[16] = {};
std::vector<uint8_t> testWire;
size_t testStarts = 0;
TestCommand testCommand;
int main() {
  Esp8266GameSPI bus(0, -1);
  const uint32_t lengthMask = (SPIMMOSI << SPILMOSI) | (SPIMMISO << SPILMISO);
  for (size_t count : {0, 1, 2, 3, 31, 32, 33, 63, 64, 65, 224, 240, 960, 3136, 57600}) {
    for (size_t offset : {0, 1}) {
      std::vector<uint16_t> pixels(count + offset);
      for (size_t i = 0; i < pixels.size(); ++i)
        pixels[i] = uint16_t(i * 7919);
      const auto original = pixels;
      testSpiUser1 = 0xa5a5a5a5;
      testWire.clear();
      testStarts = 0;
      bus.writePixels(count ? pixels.data() + offset : nullptr, count);
      assert((testSpiUser1 & ~lengthMask) == (0xa5a5a5a5U & ~lengthMask));
      assert(testWire.size() == count * 2 && testStarts == (count + 31) / 32);
      for (size_t i = 0; i < count; ++i) {
        assert(testWire[i * 2] == uint8_t(pixels[i + offset] >> 8));
        assert(testWire[i * 2 + 1] == uint8_t(pixels[i + offset]));
      }
      assert(pixels == original);
    }
  }
}
