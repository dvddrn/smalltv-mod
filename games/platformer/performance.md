# Platformer performance investigation — games8

For the current full-screen daytime game, see [games17 profiling and recommendations](performance-games17.md). The measurements below describe the older, smaller play area.

Measured on the installed GeekMagic Ultra at 192.168.0.27 on 12 December 2026. **Continuous scrolling improved from 7.7 to 22.5 actual scenery paints/second**, retaining all visuals. Raw counters and results are in [performance-results.json](performance-results.json).

## Where the frame went

Mean milliseconds per scene paint during ten-second continuous-right runs after a two-second warm-up:

| Work | Original renderer | Optimized renderer |
| --- | ---: | ---: |
| Terrain: sky, ridge, ground and palette | 88.05 ms | 6.07 ms |
| Stars, platforms and character combined | 3.19 ms | 2.26 ms |
| RGB565 display transfer and window setup | 27.28 ms | 27.26 ms |
| Explicit system yields between bands | 4.65 ms | 3.45 ms |
| Actual scenery paints per second | 7.68 | 22.48 |

These are device microsecond counters, divided by actual paint counts. They include instrumentation overhead, and phase sums exclude physics, counter bookkeeping, header/FPS overlay drawing, command handling outside draw and loop scheduling. A separate short hold-right check through the phone UI/WebSocket controls showed about 25 scene FPS and 37 ms mean paint duration.

The benchmark uses HTTP input refreshes and counts both scheduled and command-triggered paints. Wi-Fi activity affects the results; these are measurements of these runs, not guarantees or panel scanout rates.

The original run also advanced only about 65 world pixels/second while holding Right: frames often exceeded the simulation’s 100 ms catch-up cap, which discards excess time. The optimized run advanced about 90 pixels/second as intended. No physics constants changed.

The original terrain loop recalculated a ridge formula containing integer division for all 40,800 pixels, although ridge height only depends on the column/camera. It also corrected colour per pixel. This consumed far more time than stars or the character.

## What changed

- Compute 240 ridge heights once per paint instead of 40,800 times.
- Correct each palette colour once per paint.
- Fill uniform sky/ridge/grass rows directly; only rows crossing the ridge need per-pixel comparisons.
- Fill the ground checkerboard in runs rather than dividing for every pixel.
- Keep the 1,920-byte strip buffer and all scenery; no full framebuffer added.
- Expose cumulative phase timings and paint counts in `renderProfile` telemetry.
- Show approximately one-second actual scenery FPS in the local overlay and browser. A stationary scene reports 0; skipped scene paints no longer inflate this readout. Debug/Pong browser readouts use recent render FPS rather than the lifetime average. Platformer mean draw time also excludes skipped paints.

A host comparison checked the original and optimized renderer pixel-for-pixel in 520 scenes spanning the world, different heights and walking poses. Output matched exactly. Physics, device input expiry, jumping/landing and switching games were also verified. Final linker usage: 510,731 bytes application flash and 38,616 bytes static RAM; no display-driver, clock, Wi-Fi or OTA changes.

## What is worth removing or changing next?

**Keep the stars and character.** All stars, platform overlays and sprite work together cost only about 2.3 ms after optimization. Removing one of them can save only part of that. This combined timing does not measure individual objects separately.

**Simplifying terrain alone has limited remaining upside.** Its complete measured CPU cost is now about 6 ms. Making the whole scene a solid colour while still transmitting all the pixels retains the roughly 27 ms display-transfer cost. Removing visual detail does not automatically reduce the pixel count sent.

**Sending fewer pixels is the strongest next direction.** Currently every changed scene transfers 240×170×2 = 81,600 bytes. Possible approaches, not yet implemented or benchmarked:

| Direction | Expected benefit | Cost/tradeoff |
| --- | --- | --- |
| Fixed camera / static background, redraw only old/new sprite regions | Large reduction in transferred pixels; a good route to stable 30 FPS | Scrolling changes to screen-by-screen levels or a fixed arena; restored regions must include scenery |
| Camera moves less often / only when crossing a wider boundary | Avoid full-scene updates on many frames | Camera may visibly step; needs dirty-region rendering to realize the saving |
| Smaller play area | Reduces composition and transfer proportional to area | Less visible world |
| TFT hardware scroll | Potentially move existing pixels and update only exposed strips | Driver work; vertical row scrolling does not directly implement this horizontal parallax scene |
| Faster/batched SPI transfer | Could reduce software transfer overhead | Needs separate driver benchmark and hardware verification; no guaranteed gain |
| Browser runs physics | Device may have more logic headroom | Does not remove this display transfer; it is not the measured bottleneck |

I would first try dirty-region rendering with a fixed or screen-by-screen camera if steady 30 FPS matters more than continuous parallax scrolling. A full-screen scrolling renderer can also be improved further, but the next work belongs mainly in display transfer/update strategy rather than deleting stars.

## Reproduce

Close other `/play` controllers so their neutral heartbeats do not interfere. Run from the firmware repo root:

```sh
python3 games/platformer/benchmark_device.py --host 192.168.0.27 --output /tmp/platformer-benchmark.json
```

This takes control of the game, resets it, warms up for two seconds, measures ten seconds of walking and releases the direction afterward. The output includes scene FPS, render-call FPS, position delta and per-phase means. Default run length stays away from the world boundary; the optional `--seconds` is limited to 1–15. Host-native physics tests remain in `test_simulation.cpp`; device functional tests are in `test_device.py`.

`renderProfile.paintUs` records complete scene-paint duration; the browser divides it by `scenePaints` for mean draw time. The other phase counters break this down.

`renderProfile` time counters accumulate only when a scene is painted and reset with the game. Compare deltas, not lifetime totals or render-call counts. The local/browser scenery FPS is a short-window paint rate; 0 while still is intentional and does not indicate a stalled simulation or broken connection.
