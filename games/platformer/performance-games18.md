# Display-driver optimization: games18

The pipelined ESP8266 pixel writer reduces full-screen display-transfer time from **38.08 ms to about 28.9 ms**, saving **9.2 ms / 24%** without changing the renderer, visuals, clocks or number of pixels sent. Complete scene painting falls from **51.83 to about 42.4 ms**. Uninterrupted scrolling runs reached **20.6–20.7 FPS**, compared with a fresh games17 baseline of **17.06 FPS**.

Games18 is installed on the GeekMagic Ultra at `192.168.0.27`. The user confirmed the moving scene looks normal, with correct colors and no visible corruption/banding. Raw results, including the less favorable runs, are in [performance-games18-results.json](performance-games18-results.json). The original diagnosis is in [performance-games17.md](performance-games17.md).

## What changed

`src/display/Esp8266GameSPI.h` subclasses the existing Arduino_HWSPI bus and overrides only RGB565 `writePixels`. Initialization, SPI mode 3, command writes, address windows, transactions, rotation, tinting and repeated-color fills keep the existing path. The ESP8266 games build selects the new subclass in `Gfx.cpp`; other builds retain their original bus.

The stock driver prepares 32 pixels in a byte buffer, copies those bytes into the hardware FIFO and waits for completion before preparing another batch. Our writer packs pairs of pixels directly into sixteen temporary FIFO words. While SPI transmits the previous batch, the CPU prepares the next one. It waits before touching the hardware FIFO, loads the next words and starts the next transmission. Full 32-pixel batches use explicit register stores to avoid the generic FIFO-loading loop. The final batch completes before returning, preserving the caller's buffer and D/C lifetime assumptions.

The pure transfer/packing logic is in `src/display/Rgb565Transfer.h`. It handles zero length, odd tails and sources aligned to two bytes. It neither mutates source pixels nor reads a spare pixel beyond the end of a buffer. Partial FIFO words are zero-padded in RAM, but the hardware bit count sends exactly the requested pixels. Only the MOSI/MISO length fields in the SPI control register change; other fields are preserved.

There is no full framebuffer, heap allocation, DMA or interrupt disabling. The writer uses 64 bytes of stack scratch space. CPU remains 80 MHz and configured SPI remains 40 MHz. The scene still streams all **240×240×2 = 115,200 bytes** per changed paint in four-row stripes, with the same cooperative yields. This isolates driver improvements from the planned selective-region work.

## Measurements

All runs use the existing `profile_device.py`: two-second warm-up, ten seconds of continuous right movement, 100 ms nominal input refresh, one request in flight and Debug UI off. Values are deltas of the on-device phase counters; RTT is host command-to-render-ack time, not touch-to-photon latency.

| Run | Scene FPS | Transfer ms/paint | Whole paint ms | Outside-paint ms/scene | Median ack RTT |
| --- | ---: | ---: | ---: | ---: | ---: |
| Games17 baseline, WebSocket | 17.06 | 38.08 | 51.83 | 6.77 | 114.9 ms |
| Games18, WebSocket 1 | 20.70 | 28.91 | 42.45 | 5.86 | 88.0 ms |
| Games18, WebSocket 2 | 18.87 | 28.91 | 42.39 | 10.60 | 86.0 ms |
| Games18, WebSocket 3 | 17.67 | 28.90 | 42.27 | 14.33 | 86.9 ms |
| Games18, HTTP | 20.62 | 28.95 | 43.67 | 4.82 | 151.6 ms |

**The transfer improvement is consistent; overall FPS still varies.** WebSocket runs 2 and 3 acquired 611 ms and 1,651 ms maximum render-call gaps outside the paint phase. Their per-paint transfer/terrain/object costs stayed stable. The pre-change baseline already had a lifetime 1,113 ms maximum gap, so long gaps existed before this driver, but these runs alone do not prove their precise cause or establish unchanged stall frequency. Network/client handling and scheduling need separate profiling if these pauses recur. The HTTP run avoids adding another WebSocket client and reached 20.62 FPS, but this is not sufficient to blame a second WebSocket client specifically.

The saved reports retain lifetime `maxFrameGapMs` and before/after snapshots. Only an increase within the sampled window establishes a new maximum gap; the old baseline's lifetime maximum is not evidence that a 1,113 ms gap occurred during that baseline window. The original task here was the display writer, so no unrelated networking changes were bundled with it.

The mean transfer is now about **5.9 ms above** the configured 40 MHz pixel-only wire-time floor of 23.04 ms, versus about 15 ms previously. More driver tuning has diminishing room at this clock. No claim is made that the physical clock was measured with a logic analyzer.

## Validation and resources

- Both native transfer tests pass with AddressSanitizer and UndefinedBehaviorSanitizer. They verify exact big-endian wire bytes, odd lengths, both source alignments, consecutive writes, final completion, FIFO order, exact hardware bit lengths and preservation of unrelated register fields. Full-panel transfers are covered.
- Physics and FPS-overlay restoration native tests pass. The controller lifecycle and shared touch-input regressions pass.
- Hardware tests pass for movement, jumping, input expiry/validation, switching Debug/Pong/Platformer, inactive graph toggles, partial graph updates, hiding/restoring the graph without restarting and scene-FPS isolation.
- The user visually checked the actual panel and reported normal output.
- The games18 build succeeds: **525,419 bytes flash**, **38,792 bytes static RAM**. That is **+640 bytes flash and +8 bytes static RAM** compared with games17; the writer additionally uses 64 bytes of stack scratch during pixel transfers.
- Firmware/checksum archive: `firmware/geektv-games18/` in the workspace. The known-good games17 archive remains available.

[Display implementation and test commands](../../src/display/README.md) document the contract. Adding `-D GEEKTV_SLOW_PIXELS` to the games build flags selects the original pixel path for A/B experiments; it requires rebuilding and uploading the resulting firmware. It is not a runtime setting.

## Remaining headroom

The measured saving is around **9 ms per painted frame**. At the same workload this is enough to improve uninterrupted scrolling by about 21%, while reducing median WebSocket render-ack RTT in these runs by roughly 24%. The RTT figures are separate from physical input-to-photon latency and are not guarantees.

A full paint still takes about 42 ms, exceeding the entire 33.3 ms budget for 30 FPS even before other loop work. The next step is selective-region rendering: avoid resending unchanged sky and reconstruct only old/new sprite/cloud bounds plus the scrolling lower scenery band. That is deliberately deferred from this driver change so its effects can be measured independently. The art, gameplay, 30 FPS target and full-screen behavior are unchanged.
