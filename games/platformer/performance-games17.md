# Platformer profiling: games17 daytime theme

The subsequent [games18 driver optimization](performance-games18.md) reduces transfer time to about 28.9 ms. This document preserves the original 38 ms baseline and diagnosis.

The main limit is **full-screen display output**, not the pig, game physics or the choice of HTTP/WebSocket. Continuous scrolling measured **17.33 scene FPS**, or **57.69 ms per frame**. Of that, **38.08 ms (66%)** is in the display-transfer phase. A 30 FPS budget is only 33.33 ms: the transfer phase alone exceeds it.

These measurements use the installed `3.17.0-geektv-games17` firmware on the GeekMagic Ultra at `192.168.0.27`. No firmware changes or device settings were installed during this investigation. Raw before/after counters, durations and methodology are in [performance-games17-results.json](performance-games17-results.json). The earlier, smaller play-area investigation is preserved in [performance.md](performance.md).

## Measured frame budget

Ten seconds of continuous right movement over WebSocket, after a two-second warm-up. Input refresh targets 100 ms, with one request in flight, matching the dedicated controller's held-direction policy. Debug UI is off; other open controllers remain idle.

| Work | Mean time per frame | Share of wall time |
| --- | ---: | ---: |
| Display transfer, window setup and finish | **38.08 ms** | **66.0%** |
| Terrain: palette, hill heights, sky/grass/earth composition | **7.87 ms** | **13.6%** |
| Objects: sun/clouds, platforms, pig and graph checks | **3.40 ms** | **5.9%** |
| Explicit system yields between four-row bands | **1.95 ms** | **3.4%** |
| Other work inside paint, including timing/bookkeeping | **0.48 ms** | **0.8%** |
| Outside scene paint: game host, networking, scheduling and other loop work | **5.91 ms** | **10.3%** |
| Total | **57.69 ms** | **100%** |

A scene paint itself averages 51.78 ms. The outside-paint figure is the remaining wall time per paint; it is **not a separately measured physics or Wi-Fi timer**. The counters include interrupt time and instrumentation overhead. They are useful for ranking large costs, not claiming isolated function-level CPU utilization.

The WebSocket run advanced 911.9 world pixels in 10.27 seconds, close to the intended 90 px/s. Physics catches up across frames; it is not running the character at 17 world steps per second.

## Checks that isolate the cause

| Workload | Result | Interpretation |
| --- | --- | --- |
| Continuous scroll, WebSocket | 17.33 scene FPS; 38.08 ms transfer; 51.78 ms paint | Main reference run |
| Continuous scroll, HTTP | 17.12 scene FPS; 38.11 ms transfer; 53.10 ms paint | HTTP versus WebSocket barely changes scene throughput |
| Repeated jumps, stationary camera | 38.09 ms transfer; 51.16 ms per actual paint | Moving only the pig still redraws and sends the entire screen |
| Idle, no input refreshes | 0 scene paints; 30.49 render-service calls/s | Existing unchanged-scene skipping works; zero idle FPS is intentional |

The jump run's 15.47 scene FPS includes stationary landing gaps between jumps, so it is not a continuous-render ceiling. Its **time per actual paint** is the useful comparison.

Median command-to-render-ack round trips were 115 ms over WebSocket and 176 ms over HTTP in these runs. This is not touch-to-photon latency. A synchronous paint blocks normal command dispatch for about 52 ms, and the command handler itself renders before acknowledging. A command arriving during a paint can therefore wait for that paint and another paint before its acknowledgement. This is a plausible contributor to the WebSocket RTT; these measurements do not isolate radio/network delay. Faster display output should improve both throughput and responsiveness.

## Why display output costs 38 ms

The current path is:

```text
PlatformerGame::draw()
  -> generate four RGB565 rows in a 1,920-byte buffer
  -> gfxBlitRow()
  -> Arduino_TFT::writePixels()
  -> Arduino_HWSPI::writePixels()
  -> SPIClass::writeBytes()
  -> ESP8266 SPI FIFO -> ST7789 display
```

Every changed scene opens a **240×240** window and sends **57,600 pixels × 2 bytes = 115,200 bytes**, in 60 calls of four rows each. That happens even when a pixel remains the same flat blue/green. While scrolling, the camera/character changes on each frame, so the existing whole-scene skip rarely applies.

The installed Arduino_GFX 1.6.9 HWSPI driver defaults to **40 MHz** on ESP8266, and our `gfx->begin()` does not override it. This is the configured clock inferred from source, not a logic-analyzer measurement. At 40 MHz, raw pixel bits alone require:

```text
115,200 bytes × 8 / 40,000,000 = 23.04 ms
```

The measured transfer phase is **38.08 ms**, about **15.04 ms above the raw wire-time floor**. The phase includes:

- Converting native little-endian RGB565 pixels into display byte order.
- Copying into the driver's 32-pixel / 64-byte scratch buffer.
- Approximately **1,800 FIFO batches per full scene**.
- Loading registers, starting transfers and synchronously polling completion.
- Address-window/transaction setup, plus interrupts that occur during that phase.

The source establishes these mechanisms, but the current timers cannot separately attribute the extra 15 ms among them. It would take finer driver instrumentation or a logic analyzer to do that. Simply making our four-row buffer larger would reduce the 60 outer calls, but the library still splits into 32-pixel batches; a larger stripe alone does not remove those 1,800 batches or the pixel count.

The board currently builds for an **80 MHz CPU** (`esp12e` default). SPI is a separate setting; increasing the CPU clock must not be presented as automatically doubling the SPI bit rate.

## Why it used to be nearer 22–25 FPS

Games8 painted a 240×170 scene: 81,600 bytes per paint. The full-screen change paints 240×240: **41% more pixels**. Its measured transfer phase grew from 27.26 ms in the older investigation to 38.08 ms now, almost exactly in proportion to the area. Those historical runs are not a controlled same-session A/B, but both the byte arithmetic and timing support full-screen output as the main explanation.

The night-to-day theme comparison added roughly 1 ms of terrain work and 1 ms of object work, while transfer stayed about 38 ms. The daytime art is a much smaller cost than the decision to repaint the entire panel.

## Where to get useful headroom

### 1. Send fewer pixels — strongest first step

Add a region renderer that can reconstruct arbitrary rectangles from the current procedural scene, then track the regions affected by changes. This does not require storing a full framebuffer (115,200 bytes, larger than the chip's entire 81,920-byte DRAM arena).

- **Fixed camera:** repaint old/new character bounds; clouds, hills and earth do not move. This directly addresses the jump test, where a 24×32 character currently causes 57,600 pixels to be sent. Both old and new bounds, walking-foot overhang and optional FPS-chart changes must be covered.
- **Scrolling camera:** repaint the lower hills/ground band, old/new cloud bounds, old/new pig bounds and changed FPS-chart area. The sun and otherwise unchanged flat sky do not need to be sent each frame. At present the hills start at row 146, so the lower band is only **240×94 = 22,560 pixels**, versus 57,600 for the full scene. Cloud and airborne-character rectangles add some pixels; exact savings depend on overlap and window overhead.
- A wider camera dead zone or screen-by-screen levels could reduce how often large regions change, if that fits the desired game. They are optional design tradeoffs; continuous scrolling can still benefit from selective updates.

Keep the same four-row scratch buffer and compose correct backgrounds under the old sprite/cloud positions. Merge overlapping dirty rectangles where useful. Retain the graph's existing partial-restoration behavior and test camera edges, jumping, feet and graph toggles. This is the most promising way to preserve the art and recover time for new game features.

### 2. Benchmark a faster display data path

The ~15 ms gap above raw wire time makes driver work worthwhile. Candidate experiments are a platform-specific batched RGB565 writer or a faster existing ESP8266 bus implementation. Measure byte swapping/copying separately and preserve mode 3, display offsets, tinting and non-platformer graphics.

A higher SPI clock is another experiment, but supported/stable rates for this exact panel/wiring need hardware validation. Doubling the requested clock does not eliminate the software portion of the transfer time. An 80 MHz CPU-to-160 MHz experiment could reduce composition and driver CPU overhead, while leaving raw wire time unchanged; its gain must be measured rather than assumed.

### 3. Optimize composition where profiling supports it

Terrain's 7.87 ms is the next-largest known block: hill/ground row fills, hill-boundary comparisons and checkerboard runs. Region rendering reduces this work too. Later refinements could cache camera-dependent hill heights or improve span filling. Clouds/sun/platforms/pig together are only 3.40 ms. Their sub-costs are not yet separately timed, so it would be misleading to identify the pig or clouds as the primary problem.

Do not spend the first optimization pass moving physics to the phone: all work outside scene painting together accounts for only 5.91 ms/frame in the reference run. Physics is only part of that bucket. It cannot remove the 38 ms display cost. Likewise, keep cooperative system yields while optimizing; they service the network and their measured cost is relatively small.

## What the numbers say about 30 FPS

These are arithmetic illustrations holding every other cost constant, **not measured implementations**:

| Hypothetical change | Resulting FPS |
| --- | ---: |
| Remove all object composition, still transmit the full screen | 18.4 |
| Remove all terrain CPU work, still transmit the full screen | 20.1 |
| Remove both terrain and object CPU work | 21.5 |
| Make full-screen transfer reach ideal 40 MHz wire time | 23.4 |
| Halve measured transfer time, with other costs unchanged | 25.9 |

Getting from 17.33 to 30 FPS means saving **24.36 ms/frame (42%)**. No small sprite simplification will accomplish that. A combination of selective display updates and less composition/driver work is the credible route to 30 FPS plus room for richer gameplay. Avoid using all recovered time just to raise the frame target; retain some budget for additional features and latency spikes.

## Reproduce / extend

From `firmware-source`, using the existing workspace Python environment with `websockets` installed:

```sh
../.venv/bin/python games/platformer/profile_device.py --transport ws --workload scroll --output /tmp/ws-scroll.json
../.venv/bin/python games/platformer/profile_device.py --transport http --workload scroll --output /tmp/http-scroll.json
../.venv/bin/python games/platformer/profile_device.py --transport ws --workload jump --output /tmp/ws-jump.json
../.venv/bin/python games/platformer/profile_device.py --transport ws --workload idle --seconds 4 --output /tmp/ws-idle.json
```

The tool takes over Platformer, resets it and disables Debug UI during the measured window, then releases movement and restores the previous Debug UI flag. It leaves Platformer active. Leave other controller pages idle. Defaults are ten seconds of sampling after two seconds of warm-up; duration is capped at fifteen seconds to avoid hitting the world boundary. HTTP mode uses only Python's standard library. The original `benchmark_device.py` remains available for comparison with older results.

`paintUs` is measured directly by the firmware. Phase means and scene FPS use before/after deltas, avoiding misleading lifetime render-call FPS. The outside-paint remainder uses elapsed wall time and should not be read as a single function timer. Statistics-message counts include warm-up/queued messages as well as the sample window. No source instrumentation changes, clock changes, visual removals or firmware upload were needed for this profile.
