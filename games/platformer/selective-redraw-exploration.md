# Selective redraw exploration — solid-color tile prototype

The device is running an experimental `3.17.0-geektv-games19-experiment` image. The known-good games18 image remains archived. The user approved committing this prototype after reviewing the exploration and measurements.

## Design goal

Save display bandwidth without making future sprites, colors, backgrounds or scenery depend on manually maintained dirty rectangles. The scene should produce its normal final pixels; a separate comparison step decides which of those pixels need to be sent. Changing a pig into another sprite, adding a house or changing the palette should require no matching edits to a list of sky/character/cloud bounds.

The prototype implements **exact content-derived tile comparison**, not hashes. It renders each existing four-row stripe normally, divides it into 16×4 tiles and coalesces adjacent changed tiles into display windows. It sends the original rasterized pixels, not a reconstruction from the cache. The existing ESP8266 driver optimization remains active.

A full RGB565 framebuffer needs 115,200 bytes, exceeding the ESP8266's entire 81,920-byte DRAM arena. The tile cache retains just enough information to prove certain rendered tiles are unchanged. If it cannot prove that, it sends the tile normally.

## Variants explored

### Solid-color history — current default

A solid tile is represented by one RGB565 color plus a small validity/type tag. The fast path checks aligned pairs of pixels, returns immediately for an unchanged solid tile, and does not encode a per-pixel pattern. Non-solid tiles are **always sent**. Previously non-solid tiles becoming solid are sent once before being eligible for skipping, restoring the background correctly.

The cache is **2,056 bytes total**, including tags, counters, alignment and minimal unused storage retained by the shared optional-pattern implementation. That is a fixed budget, independent of how colorful future artwork becomes. The stripe buffer is still 1,920 bytes; there is no full framebuffer or dynamic allocation.

This embodies the user's observation that much of a typical frame is a single color. It also keeps the correctness rule particularly simple: skip only a tile that is demonstrably the same solid color as last time. Richer tiles are handled by ordinary drawing, so artwork can evolve without teaching the cache about the new design.

### Exact two-color patterns — optional experiment

Building with `-D PLATFORMER_PATTERN_CAPACITY=256` enables a bounded pool of two-color tile patterns. Each pattern is two RGB565 colors plus a 64-bit pixel-selection mask. All 900 screen tiles have a small value/tag entry, interpreted as either a solid color or a pool slot. Total cache size is **5,624 bytes**, much smaller than reserving a 12-byte pattern for every tile (~11 KB).

An evicted pattern makes its old tile unknown. A tile with three or more colors is uncacheable. Both cases cause an ordinary redraw. There are no hash-collision assumptions, ignored pixels or fixed sprite/background rules. Exhausting the pool affects performance, never correctness. The pool is reserved statically even if mostly unused; it does not shrink the heap dynamically with scene contents.

This variant sends fewer pixels, but encoding/comparing patterns costs CPU time. The first implementation cost about 13.1 ms/frame of comparison; the solid-color scan/early-return optimization reduced that to about 10.4 ms. Its scrolling run reached 27.0 FPS versus 20.2 FPS for full redraw on the same build, sending about 12,040 rather than 57,600 pixels per frame. The smaller solid-only variant was then tested to evaluate the CPU/RAM tradeoff rather than assuming fewer transmitted pixels must always win.

## Final measurements and recommendation

**Use solid-color history as the starting point.** On the same solid-only binary, continuous scrolling measured **27.58 FPS with selective updates versus 20.85 FPS with full redraws**, about a 32% increase. The comparison is one pair of ten-second samples, not a steady-FPS guarantee. It keeps the artwork unrestricted while recovering useful bandwidth with a modest, fixed RAM budget.

| Current-build scrolling | Full redraw | Solid-only selective |
| --- | ---: | ---: |
| Scene FPS | 20.85 | 27.58 |
| Pixels sent per scene | 57,600 | 14,174 |
| Mean transfer time | 28.97 ms | 10.62 ms |
| Comparison cost | 0 ms | 6.25 ms |
| Complete scene-update time | 42.94 ms | 30.68 ms |
| Median command-to-render-ack RTT | 93.7 ms | 71.1 ms |
| Display windows per scene | 1 | 68.3 |

Solid-only therefore sends **75.4% fewer pixels**, with **63.3% less transfer time**. The new comparison and many smaller display windows consume part of that saving. This is why a pixel-count reduction is not an equal percentage reduction in frame time. The 30 FPS target is unchanged, and the remaining loop/network work still matters.

The optional two-color pool sends fewer pixels (~12,040 per scrolling scene) and lowers transfer time to 8.96 ms, but its comparison costs 10.40 ms and its cache uses 5,624 bytes. Its measured 27.00 FPS offers no clear scrolling benefit over the simpler solid-only version. It did perform better per paint during fixed-camera jumps (25.04 ms versus 29.64 ms), because it can skip unchanged non-solid scenery; that is a workload-specific tradeoff rather than grounds to reserve the extra memory for every game.

The solid-only jump run sends about 13,281 pixels per paint. Its 22.16 scene FPS includes stationary landing gaps and is not directly comparable with continuously scrolling FPS. In particular, do not interpret this as the jump rendering path taking 45 ms: actual paints average 29.64 ms.

The final solid-only build uses **40,996 bytes static RAM / 81,920** and **526,919 bytes flash / 1,044,464**. Compared with games18, this is +2,204 bytes static RAM and +1,500 bytes flash, including the experimental API/profiling plumbing. The cache itself is 2,056 bytes. Idle after reboot had about 32,760 bytes free heap and a 32,488-byte largest block; browser connections and requests change those readings. OTA was exercised between experimental variants while the cache was present.

The device has been left on the solid-only experiment with selective redraw enabled. The preceding driver baseline is commit `ef91a16`; the selective-redraw prototype builds on that change.

## Correctness and design evolution

- Tile decisions inspect the **final tinted/composited pixels**, including the sprite, clouds, platforms and optional FPS graph. There is no special-case knowledge of their shapes or colors.
- If a sprite overlaps background or an overlay, the normal renderer computes the correct result first. Old sprite pixels are replaced by the freshly composed scene wherever needed; no separate background-restoration recipe is maintained.
- Initial paint, restart, external invalidation and switching redraw modes force a complete refresh. Existing graph-only updates remain exact partial writes and invalidate intersecting tile history, so later scene updates cannot trust stale data there.
- Native tests compare complete screen contents against the full-redraw reference across **308 successive scenes**: both walking poses, camera thresholds and reversals, world edges, many heights, top/bottom clipping and graph transitions. Both cache variants match pixel-for-pixel.
- Cache tests cover arbitrary colorful textures, more patterns than fit in the pool, solid/pattern/detail transitions, forced/partial invalidation, two-byte source alignment and odd source strides. AddressSanitizer and UndefinedBehaviorSanitizer pass.
- Hardware checks cover movement/jumping, input expiry, switching games, graph-only refreshes and hiding/restoring overlays. The user confirmed the selective scene looked clean, with no trails or missing scenery.

The comparison is design-independent, but the **performance benefit depends on the artwork**. A highly textured or gradient background may make most tiles non-solid and therefore send nearly the whole screen. It remains correct, with some extra comparison/window overhead. Full-redraw mode remains an explicit fallback. A cache is not a promise that any future image can be rendered at the same FPS.

The existing game's scene wake-up logic still skips drawing when player/camera/walking pose and graph state are unchanged. A future autonomous animation must request a scene repaint through the game lifecycle, as it would in the full renderer. Before turning this prototype into a shared game core, a distinct “scene needs recomposition” signal should be separated from “external screen contents are invalid; force a refresh.” That is a normal render-scheduling contract, not a list of selective drawing bounds. Time-varying scene content should be sampled once per frame so stripe composition stays consistent.

## Profiling and reproducibility

The API accepts an experimental boolean `selectiveRedraw`. Both modes use the same binary, artwork, 80 MHz CPU, configured 40 MHz SPI and profiling counters. No controller UI setting was added. The profiler now accepts `--redraw full|selective` and reports comparison time, pixels and windows sent per paint. Existing `scenePaints` counts scene recompositions/updates; use `pixelsSent` to measure the actual transmitted work.

```sh
../.venv/bin/python games/platformer/profile_device.py --redraw full --transport ws --workload scroll --output /tmp/full.json
../.venv/bin/python games/platformer/profile_device.py --redraw selective --transport ws --workload scroll --output /tmp/selective.json
../.venv/bin/python games/platformer/profile_device.py --redraw selective --transport ws --workload jump --output /tmp/jump.json
```

These reset/take over Platformer, warm up for two seconds, sample ten seconds by default, then release movement. Leave other controllers idle. Repeated-jump FPS includes stationary landing gaps and must not be interpreted as a continuous-render ceiling; per-paint times are the meaningful comparison there. Wi-Fi/scheduling stalls can affect wall-clock FPS independently of transfer/comparison cost.

Native checks, from the firmware repo root:

```sh
c++ -std=c++11 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined tests/live/test_tile_history.cpp -o /tmp/test-tile-history
/tmp/test-tile-history
c++ -std=c++11 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -DPLATFORMER_PATTERN_CAPACITY=256 tests/live/test_tile_history.cpp -o /tmp/test-pattern-history
/tmp/test-pattern-history
c++ -std=c++11 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -Itests/live/stubs -Isrc tests/live/test_selective_redraw.cpp -o /tmp/test-selective-redraw
/tmp/test-selective-redraw
```

The simple prototype puts its post-composition transport step in `PlatformerGame::draw()` and keeps history logic in `render/TileHistory.h`. Before adoption, the transport/coalescing layer would be a good candidate for extraction into a reusable display component. Scene authors would submit complete stripes and avoid interacting with tile-cache bookkeeping directly. The optional pattern-pool experiment should also be retained only if its measured benefit justifies the extra code and RAM.

Raw before/after counters, intermediate prototypes and binary hashes are saved in [selective-redraw-results.json](selective-redraw-results.json). The laptop/device lost power between early runs; the experiment resumed from saved files. Experimental variants share the games19 version string, so the saved binary hashes/archive folders distinguish them. Those images are under `firmware/geektv-games19-experiment/`, `firmware/geektv-games19-solid-experiment/` and `firmware/geektv-games19-solid-only-experiment/` in the workspace.
