# ESP8266 game pixel writer

`Esp8266GameSPI` subclasses the existing `Arduino_HWSPI` bus and overrides only `writePixels`. The games-only ESP8266 build uses it; other builds use their original bus. Define `GEEKTV_SLOW_PIXELS` when building to select the original pixel path for A/B comparison or rollback.

The stock driver converts 32 RGB565 pixels into a byte buffer, calls `SPI.writeBytes`, and waits for that transfer before converting the next batch. Our writer packs the next 32 pixels into sixteen FIFO words while the previous batch is transmitting, waits before loading the FIFO, then starts the next transfer. Full batches use explicit register stores; partial batches write only their needed words. A final wait guarantees completion before the caller reuses the source or changes D/C. There is no DMA, interrupt disabling, heap allocation or clock change.

`Rgb565Transfer.h` handles the packing and pipeline against a small sink interface. It reads two-byte-aligned `uint16_t` pixels, swaps bytes within each pixel, and never reads a second pixel past an odd tail. The unused halfword of a final FIFO word is zero; the transfer length sends only the requested pixels. Sources are not modified. The 64-byte scratch buffer lives on the stack, and the renderer retains its existing 1,920-byte stripe buffer. CPU and SPI remain at their existing 80 MHz / 40 MHz configurations.

The hardware sink changes only the MOSI/MISO length fields in `SPI1U1`, loads the FIFO and starts the transfer. Arduino_HWSPI still owns initialization, mode 3, transaction boundaries, pin selection, commands, address windows, repeated colors and byte writes. This avoids replacing display rotation, color order, tinting or unrelated drawing paths. Cooperative yields remain between stripes in the renderer; the writer does not yield inside a batch.

The FIFO batch preparation can overlap SPI transmission because the temporary words live in ordinary RAM and the hardware FIFO is not touched until the previous transfer completes. Loading the FIFO itself remains synchronous. Interrupt time can still appear in measured transfer times.

## Checks

From the firmware repository root:

```sh
c++ -std=c++11 -Wall -Wextra -Werror -fsanitize=address,undefined -O1 tests/display/test_rgb565_transfer.cpp -o /tmp/test-rgb565-transfer
/tmp/test-rgb565-transfer
c++ -std=c++11 -Wall -Wextra -Werror -fsanitize=address,undefined -O1 -Itests/display/stubs tests/display/test_esp8266_spi.cpp -o /tmp/test-esp8266-spi
/tmp/test-esp8266-spi
```

The first test compares the wire bytes with independent big-endian RGB565 expectations for lengths 0–2049 at both four-byte and two-byte source alignments. It checks final completion and consecutive odd-length writes. The second runs the production hardware sink with a simulated register bank, including full 240×240 transfers, odd tails, FIFO word order, exact transmitted bit counts and preservation of unrelated control bits. Sanitizers check bounds/undefined behavior. These are digital protocol tests; physical panel appearance still needs a device check.

The unchanged game scene tests cover partial FPS-chart restoration and sprite/scene behavior. `games/platformer/profile_device.py` supplies on-device before/after timing measurements; use identical workload, input cadence, clock settings and overlay state. The archived games17 image uses the old driver and games18 uses this writer.
