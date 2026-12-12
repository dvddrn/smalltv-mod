#pragma once
#include <databus/Arduino_HWSPI.h>
#include "Rgb565Transfer.h"

// Keep Arduino_HWSPI's initialization, transactions, commands and mode-3
// configuration. Only RGB565 pixel writes use the pipelined FIFO path.
// This header is included only by the ESP8266 games build.
class Esp8266GameSPI : public Arduino_HWSPI {
public:
  using Arduino_HWSPI::Arduino_HWSPI;

  void writePixels(uint16_t* pixels, uint32_t count) override {
    PixelSink sink;
    display::writeRgb565(pixels, count, sink);
  }

private:
  struct PixelSink {
    void wait() {
      while (SPI1CMD & SPIBUSY) {
      }
    }

    void start(const uint32_t* words, size_t pixels) {
      // Match the core SPI driver's length setup, preserving unrelated bits.
      const uint32_t mask = (SPIMMOSI << SPILMOSI) | (SPIMMISO << SPILMISO);
      const uint32_t bits = pixels * 16 - 1;
      SPI1U1 = (SPI1U1 & ~mask) | (bits << SPILMOSI) | (bits << SPILMISO);
      if (pixels == 32) {
        // The common 64-byte batch: no scratch-buffer copy or FIFO loop overhead.
        SPI1W0 = words[0];
        SPI1W1 = words[1];
        SPI1W2 = words[2];
        SPI1W3 = words[3];
        SPI1W4 = words[4];
        SPI1W5 = words[5];
        SPI1W6 = words[6];
        SPI1W7 = words[7];
        SPI1W8 = words[8];
        SPI1W9 = words[9];
        SPI1W10 = words[10];
        SPI1W11 = words[11];
        SPI1W12 = words[12];
        SPI1W13 = words[13];
        SPI1W14 = words[14];
        SPI1W15 = words[15];
      } else {
        volatile uint32_t* fifo = &SPI1W0;
        for (size_t i = 0; i < (pixels + 1) / 2; ++i)
          fifo[i] = words[i];
      }
      __sync_synchronize();
      SPI1CMD |= SPIBUSY;
    }
  };
};
