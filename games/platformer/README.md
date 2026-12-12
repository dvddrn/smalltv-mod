# Star Walk platform demo

A device-local platformer with its own family-facing controller on `/play`. The development selector remains on `/lab`. Hold left/right and tap Jump; keyboard arrows plus Space/Up also work. The character faces the last direction she traveled, with a two-frame walking animation, gravity, acceleration/friction, a scrolling camera, parallax stars, distant ridges and one-way raised platforms. There are no enemies, lives or gaps in this demo. Restart demo returns to the start.

- `Simulation.h`: pure C++ rules; 90 px/s walking, 780 px/s² gravity, -300 px/s jump impulse, short coyote time/jump buffering. World x is bounded at 0–2200.
- `Sprite.h`: small flash-resident palette sprite at 2x scale.
- `PlatformerGame.h`: lifecycle, input expiry, simulation clock and striped RGB565 renderer. The full 240×240 play area streams in four-row bands (1,920-byte static buffer), redrawing scenery without allocating a full framebuffer. Unchanged scenes are skipped. The shared FPS readout counts actual scene paints over roughly the last second, including 0 when stationary.
- `web_controls.js`: touch/mouse/keyboard state, combined multi-touch controls, focus-loss release and jump sequence handling. Shared by the dedicated controller and Play Lab, embedded automatically by the build script.

Control messages use `move: -1|0|1` and `jumpSeq: uint32`. A changed jump sequence queues a jump once; repeated heartbeat messages do not repeat it. The browser sends changes immediately through its 50 ms pump and refreshes held horizontal directions approximately every 100 ms. Idle viewers stay silent; releasing a direction sends one neutral update. This prevents a second open page from cancelling the active controller. The device releases horizontal input after 500 ms without a refresh; friction then brings the character to rest. Use one active controller at a time; other idle pages can remain open. After updating from games8 or earlier, reload all `/play` pages so they stop running the old neutral-heartbeat loop.

The shared game host integrates this module and exposes player position, grounded state, horizontal velocity and jump sequence in telemetry. Debug and Pong remain available. No asset uploads or extra servers are required.

## Tests

From the firmware repository root:

```sh
c++ -std=c++11 -Wall -Wextra -pedantic games/platformer/test_simulation.cpp -o /tmp/platformer-test
/tmp/platformer-test
node games/platformer/test_controls.mjs
node games/platformer/test_controller.mjs
python3 games/platformer/test_device.py --host 192.168.0.27
python3 games/platformer/test_facing_device.py --host 192.168.0.27
python3 games/platformer/benchmark_device.py --host 192.168.0.27 --output /tmp/platformer-benchmark.json
```

The hardware test takes control of the device temporarily. Add `--endurance` to walk all the way to the right boundary and reverse back (~35 seconds); leave idle viewers open but do not press their controls during that test. Build with `pio run -e geektv_games`; normal OTA remains available. The scrolling demo schedules frames from their start time, so drawing time does not incur an additional 33 ms sleep as in the earlier demos. Simulation catch-up is bounded to 100 ms per render in at-most-8 ms steps.

See [performance.md](performance.md) for profiling results, optimizations and the remaining bottlenecks. `renderProfile` in live telemetry exposes cumulative microseconds per phase and the actual scene-paint count/rate. Counters reset on restarting/selecting the game; compare counter deltas to exclude warm-up and idle time. Close other controllers before benchmarking.

`inputMove` and `inputAgeMs` telemetry show the current leased direction and time since the last input, useful for distinguishing missing input from a world boundary. A stopped scene reports 0 FPS, although physics and networking continue. World x ends at 2200 (about 24 seconds of walking from the start); Left should always move back from there.

Games10 additionally recovers stale touches after an omitted release/cancel: a fresh primary pointer clears old pointers of the same type, while secondary touches preserve movement plus jumping. Long-press context menus are suppressed on the controls. Expand **Input diagnostics** on `/play` to compare `held` / `requestedMove` in the browser with `receivedMove`, `inputAgeMs`, `playerX` and `velocityX` from the device. `controls: games10` identifies the updated page. The lost-release test intentionally omits Right's release before a fresh primary Left, then checks that the result is -1 rather than neutral.

Games11 makes horizontal input exclusive: the newest Left/Right press replaces all older horizontal holds, including stale keyboard holds, regardless of `isPrimary`. Releasing that press stops movement; an older direction does not resume. Jump touches remain independent. Window-level pointer releases and an empty TouchEvent touch list clear missed button releases. **Release controls** clears every local hold and explicitly sends neutral input without restarting the game. It acts on pointer-down, with click support for keyboard/assistive activation. Keyboard repeats cannot reclaim superseded movement, and key-up still clears a hold after focus enters a form field. Diagnostics show `controls: games11`.

Games13 uses the entire TFT: no title, FPS/target overlay or control legend is drawn in Platformer. Stars extend into the former header, and brown checkerboard earth fills the ground through the bottom edge. FPS, frame timing, profiling and HTTP/WebSocket telemetry continue; phone metrics remain visible. Debug and Pong retain their overlays. Full-frame paints now send 115,200 bytes rather than 81,600, increasing display-transfer work.

**Debug UI** on `/play` toggles a 56×56 FPS column chart at (172,12), inset 12 pixels from the top/right edges. It shows the latest 26 one-second samples, newest at the right, with a 0–40 FPS height scale (taller values clamp). Green is ≥30 FPS, orange ≥25 and red below 25. Zero FPS is a one-pixel red baseline. It defaults off after reboot, follows the device state across open controller pages, and works through both transports. Samples continue while hidden; game restart resets history. The toggle is temporary and does not write flash settings.

The shared chart model is `src/FpsGraph.h`. Platformer composites it into the stripe buffer. While stationary, only its rectangle is recomposed for history/toggle changes; hiding restores the actual scene underneath. Those overlay-only writes are counted separately as `overlayPaints` and do not increment scene FPS or scene-paint timing totals. Debug/Pong also support the overlay through the shared game host. API commands use `debugUi: true|false`; telemetry includes `debugUi`, `fpsGraphSamples` and `fpsGraphFps`.

Chart checks from the repo root:

```sh
c++ -std=c++11 -Wall -Wextra -pedantic tests/live/test_fps_graph.cpp -o /tmp/fps-graph-test
/tmp/fps-graph-test
c++ -std=c++11 -Wall -Wextra -pedantic -Itests/live/stubs -Isrc tests/live/test_platformer_overlay.cpp -o /tmp/platformer-overlay-test
/tmp/platformer-overlay-test
python3 tests/live/test_debug_ui.py --host 192.168.0.27
```

The hardware check takes over the game and leaves Debug UI enabled.

## Family controller (games15)

`/play` serves `controller.html` with `controller.js` and the shared `web_controls.js` embedded and gzip-compressed into `src/platformerui.h` by `tools/embed_live_ui.py`. Do not edit the generated header. `/lab` retains the old Debug/Pong/Platformer development page.

The bottom third holds Right on the left and Jump on the right, with a full-width Left button at half that height above. All other actions live in the top-right settings dialog: restart, release controls, Debug UI, connection information and links to device settings / Play Lab. The layout uses dynamic viewport units and safe-area insets for phones; controls suppress selection and long-press callouts.

The page authenticates a WebSocket using the existing HTTP ticket endpoint. It reads current state before enabling controls, selects/starts Platformer if necessary, and otherwise resumes without resetting position or jump sequence. It sends at most one command at a time using the existing 50 ms pump / 100 ms held-direction refresh. An idle open page sends no movement commands. Connection loss disables controls and clears local holds, then retries automatically; the existing device input lease stops stale movement. Opening Settings also releases held input. The controller does not need the Mac or a separate web server.

Games16 locks the controller document to the viewport (`position: fixed`, hidden root overflow and disabled overscroll). The game surface uses `touch-action: none`; a non-passive touchmove listener also cancels gestures outside Settings as a Safari fallback. Settings retains its own vertical scrolling with overscroll containment, so small-screen users can still reach all options. Reload `/play` after updating to replace the old page JavaScript.

## Daytime pig theme (games17)

The first Peppa-inspired pass replaces the night palette with blue sky, smooth green hills, white parallax clouds and a pale yellow sun. The right-facing 12×16 sprite now has pink ears/snout, a rosy cheek, red dress and dark shoes; its 2× scale, walking animation and collision size stay the same. `Sprite.h` owns the character palette and pixel map. `PlatformerGame.h` groups the RGB565 scenery palette next to the renderer. Clouds and sun are span-composited into the existing four-row buffer; no full framebuffer or downloaded artwork is required. The phone controller uses matching daytime colors and the visible title “Peppa’s Day Out”; internal folder/API game identifiers remain `platformer`. The existing move/jump physics, platforms, input leases, FPS overlay and profiling remain available.

Current full-screen/daytime profiling: [games17 frame budget and next optimization steps](performance-games17.md). The key limit is display output (~38 ms of a ~58 ms scrolling frame), with raw measurements and a transport/workload profiling tool included.

Games18 replaces only the ESP8266 games build's RGB565 pixel writer with a pipelined FIFO path. Full-frame transfer drops from about 38.1 to 28.9 ms without changing artwork, pixel count or clocks. See [driver measurements and remaining limits](performance-games18.md) and [implementation/tests](../../src/display/README.md). Selective region rendering remains a separate next step.

Selective-redraw prototype: [content-derived selective redraws](selective-redraw-exploration.md). The installed games19 experiment currently uses a ~2 KB exact solid-color tile cache, with full redraw available for A/B comparison. The exploration documents the measured tradeoffs and correctness checks.

Games20 makes Peppa face her last actual horizontal movement direction. The initial/reset pose faces right; releasing movement, jumping in place or pressing into a boundary preserves her facing. Momentum during reversal keeps the old facing until she actually starts traveling the other way. `Simulation::facingRight` owns the state and live telemetry exposes `facingRight`. `Sprite.h::heroPixel` derives the left-facing variant by mirroring the complete right-facing walking pose, so both directions share one editable sprite map. A facing change participates in scene invalidation, and the tile cache compares the resulting pixels normally. Native checks cover motion/reversal/idle/jump facing, mirrored sprite pixels/feet, actual mirrored rendered output, and full-versus-selective screen equivalence.

## Larger Peppa and solid ground (games23-ground)

Only Peppa is doubled: `Character.h` sets `Character::pixelScale = 4` for the 12×16 source sprite, producing a 48×64 character instead of 24×32. Her collision dimensions follow the same setting, and her default top position is `ground - height` (153 with the current y=217 ground line). Scenery, platform dimensions/positions, camera behavior, movement speed and jump/gravity constants retain their games20 values; the ground band is shortened as described below. The general world-zoom trial was replaced; there is no viewport-wide scale setting in this version.

Games23-ground shortens the brown earth from 28 to 19 pixels, keeping the four-pixel grass lip. The collision ground line moves from y=208 to y=217 and Peppa's standing top follows it. The earth is now a flat brown fill, so fully solid 16×4 tiles are skipped after their initial paint even while the camera scrolls. Tiles straddling a color boundary may still be sent by the solid-only cache. Native checks verify uniform earth, zero retransmission of its fully solid interior during a camera change, and reachability of the first platform from the lower ground.
