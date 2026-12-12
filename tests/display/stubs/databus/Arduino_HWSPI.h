#pragma once
#include <stddef.h>
#include <stdint.h>
#include <vector>
#include <cassert>
#define SPIBUSY (1U << 18)
#define SPILMISO 8
#define SPILMOSI 17
#define SPIMMISO 0x1ffU
#define SPIMMOSI 0x1ffU
extern uint32_t testSpiUser1;
extern volatile uint32_t testFifo[16];
extern std::vector<uint8_t> testWire;
extern size_t testStarts;
#define SPI1U1 testSpiUser1
#define SPI1W0 testFifo[0]
#define SPI1W1 testFifo[1]
#define SPI1W2 testFifo[2]
#define SPI1W3 testFifo[3]
#define SPI1W4 testFifo[4]
#define SPI1W5 testFifo[5]
#define SPI1W6 testFifo[6]
#define SPI1W7 testFifo[7]
#define SPI1W8 testFifo[8]
#define SPI1W9 testFifo[9]
#define SPI1W10 testFifo[10]
#define SPI1W11 testFifo[11]
#define SPI1W12 testFifo[12]
#define SPI1W13 testFifo[13]
#define SPI1W14 testFifo[14]
#define SPI1W15 testFifo[15]
struct TestCommand {
  operator uint32_t() const {
    return 0;
  }
  void operator|=(uint32_t flag) {
    assert(flag == SPIBUSY);
    const uint32_t bits = ((SPI1U1 >> SPILMOSI) & SPIMMOSI) + 1;
    assert(((SPI1U1 >> SPILMISO) & SPIMMISO) + 1 == bits);
    assert(bits % 16 == 0 && bits <= 512);
    for (uint32_t i = 0; i < bits / 8; ++i)
      testWire.push_back(uint8_t(testFifo[i / 4] >> ((i % 4) * 8)));
    ++testStarts;
  }
};
extern TestCommand testCommand;
#define SPI1CMD testCommand
class Arduino_HWSPI {
public:
  Arduino_HWSPI(int, int) {
  }
  virtual ~Arduino_HWSPI() = default;
  virtual void writePixels(uint16_t*, uint32_t) = 0;
};
