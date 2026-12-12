# How GeekTV Play Lab works

This document describes the code currently in this workspace and installed as **3.17.0-geektv-games14** on the GeekMagic SmallTV Ultra at **192.168.0.27**. It is an explanation of the implementation, including its limitations, rather than a description of a future design.

## 1. The whole system

Open **http://192.168.0.27/play** on a phone connected to the same network. The GeekMagic serves the page, receives its commands, and draws the graphics. The Mac is needed for editing, compilation and uploading firmware, but is not part of the live control path.

```mermaid
sequenceDiagram
    participant B as Phone browser
    participant H as ESP8266 HTTP server
    participant L as LiveDemo state and renderer
    participant D as ST7789 display
    B->>H: GET /play
    H-->>B: HTML, CSS and JavaScript from flash
    B->>H: POST /api/live {active:true, x:120, y:140, seq:1}
    H->>H: Request guards, authentication, JSON validation
    H->>L: Enable session and update state
    L->>D: Draw scene over SPI
    H-->>B: JSON stats, seq:1, rendered:true
    loop Device animation between commands
        L->>D: Update ball and square when frame is due
    end
    B->>H: POST /api/live {x:180, y:100, seq:2}
    H->>L: Replace position and render immediately
    L->>D: Erase old objects and draw new positions
    H-->>B: JSON stats and seq:2
```

The phone sends **commands**, not images. A movement request contains two coordinates. The device generates the yellow ball animation independently, using its own clock. Closing the page does not stop that animation; Exit demo or a reboot does.

## 2. What hardware is doing the work?

The Ultra has an ESP-12F/ESP8266, 4 MB flash, and a 240 × 240 ST7789 display. Flash holds executable firmware, the embedded page and a filesystem for existing settings/assets. RAM holds running state, network buffers, JSON documents and other temporary allocations.

Our build reports 46,472 bytes of static RAM use out of the toolchain's 81,920-byte accounting region. Runtime free heap is smaller than the difference because the Wi-Fi stack and other allocations also need memory. The initial benchmark had about 20.8 KB free heap.

A full RGB565 framebuffer would take:

```text
240 × 240 × 2 bytes = 115,200 bytes
```

We therefore draw directly into the display controller's memory through the existing Arduino_GFX driver. The screen retains pixels between writes. It does not need the ESP8266 to retransmit every pixel continuously.

The board mapping in `src/board_esp8266.h` uses hardware SPI clock GPIO14, data GPIO13, data/command GPIO0, reset GPIO2, chip select GPIO15 and backlight GPIO5. `Gfx.cpp` handles initialization, the required SPI mode 3, rotation, colour order, tint and backlight behaviour. These are inherited hardware adaptations; the live demo did not change them.

## 3. Where the code lives

Paths below refer to this firmware repository. Archived firmware binaries, the original controller server, and benchmark results mentioned later live in the original development workspace and are not tracked here.

| File | Responsibility |
| --- | --- |
| `src/liveui.html` | Editable phone page: layout, pointer input, commands, metrics and browser benchmark |
| `src/liveui.h` | Generated copy of that page stored in firmware flash |
| `tools/embed_live_ui.py` | Regenerates the header after HTML changes |
| `src/LiveDemo.h` | Interface between HTTP handlers, main loop and renderer |
| `src/LiveDemo.cpp` | Session state, drawing, animation scheduling and device metrics |
| `src/WebPortal.cpp` | Existing HTTP server, plus our three new routes |
| `src/main.cpp` | Existing cooperative loop, plus dispatch into the live demo |
| `src/Gfx.cpp` and `Gfx.h` | Existing shared display driver and drawing helpers |
| `platformio.ini` | Build targets, dependencies and custom build flags |
| `tools/benchmark_live.py` | Desktop hardware benchmark |
| `benchmarks/mac-http.json` | Saved initial desktop benchmark, including individual samples |
| `firmware/geektv-live1/` | Installed custom binary and SHA-256 checksum |

The source checkout starts at upstream smalltv-mod v3.17.0, commit `9159e6979ff2c9db86601a8afb2f67dedff1c93c`.

## 4. Loading the browser page

The browser requests `GET /play` on port 80. `handleLivePage()` checks the existing request/authentication rules and calls `server.send_P()` with `LIVE_UI`. The page is a C++ string marked `PROGMEM`, so it is held in flash rather than copied wholesale into scarce RAM. `Cache-Control: no-store` asks browsers not to reuse an old page after firmware changes.

The response contains its own CSS and JavaScript. It uses no framework, external scripts, fonts or cloud service. The browser builds the UI and starts two timers:

- A 50 ms timer calls `pump()` to send a pending movement.
- A two-second timer calls `poll()` to fetch device statistics, unless a command or benchmark is in progress. There is also an initial poll.

Relative fetch URLs such as `/api/live` resolve to the page's origin, `http://192.168.0.27`. This is why opening the HTML source with a `file://` URL does not work: it does not have the device as its origin. Use the actual device URL.

## 5. Turning a finger movement into a command

The pad listens to Pointer Events, covering both touch and mouse input. On pointer-down it captures that pointer, allowing tracking to continue while the finger moves beyond the pad. Pointer-up/cancel ends dragging. CSS `touch-action: none` prevents the gesture from becoming browser scrolling within the pad.

The page maps the pointer's position within the pad to device coordinates:

```text
u = clamp((pointerX - padLeft) / padWidth, 0, 1)
v = clamp((pointerY - padTop) / padHeight, 0, 1)
x = round(16 + 208 × u)
y = round(65 + 139 × v)
```

The ranges keep the square inside the demo's display area. The renderer clamps them again, so a client cannot move it off the intended area. Arrow keys move by eight pixels and use the same bounds.

The browser moves its local cursor immediately for feedback. That cursor is optimistic: it is not proof that the hardware has moved. Device acknowledgements and returned `x`/`y` are the confirmation.

Each movement assigns `pending = {x, y}`. A newer event overwrites it. `pump()` takes the latest position when the device is active and the browser is not busy. There is at most one HTTP request in flight from this page. Thus a burst of 100 finger events does not produce 100 queued positions to replay later.

The 50 ms timer gives a nominal maximum of 20 movement submissions per second. It is a scheduling limit, not a guarantee: a request lasting longer than 50 ms reduces throughput. A position may wait for the next timer tick and any current request before it is sent. That waiting time is not included in the reported request RTT.

## 6. The HTTP protocol

### Routes

| Method and route | Purpose |
| --- | --- |
| `GET /play` | Phone controller page |
| `GET /api/live` | Snapshot of current live session and rendering statistics |
| `POST /api/live` | Update the transient session and acknowledge the resulting render |
| `GET /api/status` | Existing overall firmware/network/heap diagnostics |
| `POST /update` | Existing multipart firmware upload |

A typical command looks like this:

```http
POST /api/live HTTP/1.1
Host: 192.168.0.27
Content-Type: application/json
Origin: http://192.168.0.27

{"x":180,"y":100,"seq":42}
```

There is no WebSocket connection or MQTT broker in this implementation. It uses ordinary HTTP request/response exchanges over the LAN.

### Command fields

| Field | Behaviour |
| --- | --- |
| `active` | Optional boolean. `true` enters the demo; `false` exits. |
| `x`, `y` | Optional integers. Both must be present for a position update; values are clamped. |
| `text` | Optional string. Replaces caption; device retains up to 32 printable ASCII characters. |
| `reset` | If converted to true by ArduinoJson, resets statistics while active. |
| `seq` | Converted to an unsigned 32-bit value and echoed in the response. |

The handler explicitly validates the types of `active`, `x`, `y` and `text`. It does not apply the same strict type validation to `reset` and `seq`; they use ArduinoJson conversions. Unknown keys are ignored. A missing sequence converts to zero. Sequence numbers are correlation IDs, not replay protection, device-side ordering or duplicate suppression.

The body must be valid JSON and at most 256 characters as measured by the server's Arduino String length. A normal movement body is only a few dozen bytes. HTTP/TCP/Wi-Fi overhead and the statistics response are additional traffic.

A response might contain:

```json
{
  "active": true,
  "frames": 900,
  "elapsedMs": 30000,
  "fps": 30,
  "lastDrawUs": 800,
  "meanDrawUs": 950,
  "maxDrawUs": 50000,
  "maxFrameGapMs": 90,
  "heap": 20800,
  "x": 180,
  "y": 100,
  "seq": 42,
  "receiveToDrawUs": 1100,
  "rendered": true
}
```

These numbers are illustrative. `GET /api/live` returns the session/statistics fields, without the POST-specific sequence and render acknowledgement fields.

The browser increments `seq`, records `performance.now()` just before fetch, waits for the response and JSON parsing, then verifies the echoed sequence. A four-second timeout prevents a request from blocking the UI indefinitely. Failed commands are reported; there is no automatic command replay.

### Handler order

`handleLiveInput()` performs these steps synchronously:

1. Run existing request guards and authentication.
2. Reject the operation with 503 during Wi-Fi setup or crash recovery.
3. Start the `receiveToDrawUs` timer.
4. Check body size, parse JSON and validate fields.
5. Update session enabled state if requested.
6. On first entry, call `appRelease()` so ordinary modes can free rebuildable resources.
7. Apply coordinates, caption and statistics reset as requested.
8. Call `liveRender()` immediately when active.
9. On exit, call `appInvalidate()` so ordinary modes can repaint/reinitialize.
10. Build and send JSON statistics and acknowledgement.

Even an empty valid command draws a frame if the session is active. A command containing coordinates alone does not activate an inactive demo. Start demo sends `active:true`; Show caption also activates it.

`rendered:true` means the drawing calls ran before the response was formed. It does not mean the phone has observed the pixels or that the LCD completed its physical scanout.

### Authentication and browser origins

The new routes call upstream `requireAuth()`, reusing the device's configured password behaviour and guards in `WebGuard.h`. State-changing browser requests must have an acceptable same-origin Origin/Sec-Fetch-Site, and Host values are checked. Command-line clients without those browser headers remain supported by upstream policy.

This works naturally when the page and API are on the device's same HTTP origin. Moving the page to a separate host would need a deliberate proxy or protocol design; disabling guards is not the appropriate fix for a cross-origin error. These guards are not network encryption: this remains a LAN HTTP service.

## 7. The device's cooperative loop

Arduino calls `setup()` once and `loop()` repeatedly. The firmware does not create a dedicated graphics thread. Network handling, HTTP callbacks and rendering share the cooperative execution path.

The relevant loop order is:

1. Service network and web portal requests.
2. Handle reboot scheduling and existing housekeeping.
3. Preserve crash-recovery behaviour.
4. Service MQTT if compiled/configured.
5. Preserve Wi-Fi setup/AP screen behaviour.
6. Service the clock and resolve/apply brightness.
7. If live mode is active, call `liveService()`, yield with `delay(0)`, and return.
8. Otherwise continue existing theme, notification and ordinary-mode dispatch.

Safe-mode and AP handling run before the live branch. `appLiveAvailable()` also prevents starting live mode in those states. This keeps recovery paths accessible.

During live mode, ordinary feature rendering/fetching and notification dispatch below the branch are bypassed. Clock/brightness and the earlier networking work still run. Night brightness can therefore make a successfully rendered demo dark. MQTT service still runs if configured, so unrelated background work can affect timing.

The live session is a transient override, not a newly persisted entry in the existing mode registry. It never writes its coordinates, caption or active flag to flash. Exit demo resumes the saved ordinary mode; reboot initializes the demo inactive. It does not automatically stop when a browser disconnects.

## 8. Rendering and animation

`LiveDemo.cpp` owns a small set of static state: enabled flag, desired square coordinates, previous drawn positions, caption, dirty flag, next-frame deadline and counters.

On entry, or whenever text changes, `dirty` triggers a full redraw:

- Clear the screen to black.
- Draw title, subtitle, boundary and caption.
- Forget previous object positions so their old areas are not erased again.

On each subsequent render:

1. Paint black over the previous 13 × 13 square area.
2. Paint black over the previous 9 × 9 ball area.
3. Compute the ball's horizontal position from device uptime.
4. Draw the yellow ball and green square.
5. Save positions and update timing counters.

The ball uses a triangular wave: `(millis()/8) % 416`, reflected after 208, plus an x offset of 16. Its centre travels between x=16 and x=224 at y=115. It is based on time rather than frame count, so a stalled frame causes a jump to the current position rather than slowing the animation clock.

Only small areas change during normal movement. That is why normal drawing takes around a millisecond while clearing/redrawing the full scene is much slower. Caption replacement currently redraws the whole scene; it is an obvious optimization opportunity.

`liveRender()` sets the next deadline to `millis() + 33` after drawing. `liveService()` draws when that deadline is due. Therefore the nominal animation period is **draw duration + 33 ms + other scheduling delays**, not a strict 33.333 ms cadence. A command also draws immediately and resets the deadline, so command traffic changes the observed frame count.

This erase-and-redraw approach assumes a black background under moving objects. Adding patterned backgrounds requires restoring those pixels properly. There is also no double buffer or synchronization to panel scanout, so visible tearing/flicker remains possible. All drawing finishes serially on the current execution path.

## 9. Measurements and their limits

| Metric | Exact meaning in this implementation |
| --- | --- |
| `frames` | Number of calls to `liveRender()` since the last statistics reset |
| `elapsedMs` | Device time since reset, including time spent inactive if no new reset occurred |
| `fps` | `frames × 1000 / elapsedMs`; cumulative average, not instantaneous FPS |
| `lastDrawUs` | Time inside the latest renderer, including display writes |
| `meanDrawUs` | Sum of measured draw durations divided by frame count |
| `maxDrawUs` | Slowest draw since reset, including any full redraws |
| `maxFrameGapMs` | Largest interval between recorded render-start times |
| `receiveToDrawUs` | Time after auth/availability checks through validation, state update and drawing; excludes earlier socket/body reception and later response construction/transmission |
| Browser RTT | From fetch start until response JSON has been read and parsed |
| `heap` | Free heap at response snapshot time |

The browser records RTT samples only for rendered commands containing `x`. Caption-only updates and polls do not enter those latency percentiles. Normal interaction keeps at most 2,000 samples in memory; Start demo resets device statistics but does not clear the browser sample history. The benchmark explicitly clears samples/errors after its initial setup command.

The browser benchmark sends a moving target for about 30 seconds, with a nominal 50 ms cadence and one command in flight. It avoids trying to replay a growing backlog when requests are slow. It disables its main command buttons and pad input during the run, then fetches final stats. Save results creates a local JSON download containing raw samples and summary; it does not upload those results elsewhere.

The reported browser visibility is only a final snapshot, not a log of whether the tab was hidden during the run. Background timer throttling can distort a test. Keep it visible and use one controlling tab/device for comparable runs.

`tools/benchmark_live.py` performs a five-second idle measurement followed by a nominal 20 Hz command test. It opens a fresh HTTP connection per request because the ESP8266 closes idle keep-alive sockets. Browser connection reuse may differ. Consequently desktop and phone results measure their respective complete client/network paths, not interchangeable hardware constants.

Initial desktop results in `benchmarks/mac-http.json`:

| Measurement | Result |
| --- | ---: |
| Commands over 30.04 seconds | 555, no recorded errors |
| Achieved command rate | 18.48/s |
| RTT p50 / p95 / p99 | 33.36 / 78.05 / 153.90 ms |
| Idle render rate | 30.35 calls/s |
| Loaded render rate | 37.52 calls/s |
| Mean idle / loaded draw time | 0.756 / 1.126 ms |
| Largest loaded frame gap | 237 ms |

Loaded FPS exceeds the nominal target because commands trigger extra renders. These are render-call counts, not panel refresh measurements. A short full redraw can dominate max draw time. A long frame gap can come from networking, request handling or other cooperative work; these counters alone do not identify its cause.

To measure physical touch-to-photon latency, film the phone input and the actual display together at high frame rate, or use appropriate external instrumentation. Subtracting device draw time from HTTP RTT does not yield one-way network latency: both network directions and client/server work are mixed together.

## 10. What changed from upstream?

The custom work is intentionally concentrated:

- Added `LiveDemo.h/.cpp` for state, graphics and metrics.
- Added `liveui.html`, its generated flash header, and the embedding script.
- Added page, status and input handlers/routes to `WebPortal.cpp`.
- Added `appLiveAvailable()` and the live dispatch branch to `main.cpp`.
- Added the `geektv_live` PlatformIO environment, inheriting `smalltv`.
- Applied `FW_VERSION_SUFFIX="-geektv-live1"` and `FW_NO_GITHUB_UPDATE`.

The full standard feature build remains compiled in. Manual OTA remains available. Automatic upstream updates are disabled so they do not erase the custom additions. Existing storage layout and Wi-Fi settings were preserved; the custom demo did not introduce a filesystem migration.

The initial stock-to-smalltv-mod install needed the small Ultra loader because stock firmware's OTA slot was too small. Once smalltv-mod was installed, the custom image used its ordinary OTA updater. Do not repeat the stock loader stage for subsequent custom updates.

## 11. Editing, building and installing

From the workspace root:

```sh
cd /path/to/smalltv-mod

# Required whenever liveui.html changes:
python3 tools/embed_live_ui.py

# Compile the custom target using the PlatformIO installation (install PlatformIO Core 6.2+ first):
pio run -e geektv_live
```

The compiler output is `.pio/build/geektv_live/firmware.bin`. Editing HTML alone does not update the installed page: regenerate the header, rebuild and upload. Editing the generated header directly is fragile because the embedding script overwrites it.

Our original custom image was 965,376 bytes; the configured application limit was 1,044,464 bytes. Check the build's size report after adding features. Static RAM and runtime contiguous heap also matter, especially for OTA and TLS.

Upload through the device's existing System page or, with the current unlocked local API:

```sh
curl --fail-with-body --max-time 120 \
  -F firmware=@.pio/build/geektv_live/firmware.bin \
  http://192.168.0.27/update
```

Keep power connected. The updater reports `OK`, schedules a reboot and briefly disappears from the network. After it returns, check `/api/status` for the expected version and reload `/play`. Give new builds a distinct suffix so you can identify what is installed. Preserve known-good binaries/checksums before experimenting.

Rollback to unmodified smalltv-mod uses `firmware/v3.17.0/smalltv-mod-firmware.bin` through the same manual updater. If a custom image crashes, upstream crash recovery is intended to keep its web interface available. If it cannot boot or provide Wi-Fi at all, recovery may require the internal UART pads and a 3.3 V serial adapter.

## 12. Debugging layer by layer

### First separate connection, state and drawing

```sh
# Overall firmware and network state:
curl --max-time 5 http://192.168.0.27/api/status

# Demo state and metrics:
curl --max-time 5 http://192.168.0.27/api/live

# Start and move to a known position:
curl --max-time 5 http://192.168.0.27/api/live \
  -H 'Content-Type: application/json' \
  -d '{"active":true,"x":180,"y":100,"seq":123}'

# Replace text immediately:
curl --max-time 5 http://192.168.0.27/api/live \
  -H 'Content-Type: application/json' \
  -d '{"text":"Testing caption","seq":124}'

# Restore normal mode:
curl --max-time 5 http://192.168.0.27/api/live \
  -H 'Content-Type: application/json' -d '{"active":false}'
```

If curl works and the page does not, inspect the browser Console and Network panels. Check the actual page URL, request URL, POST JSON, HTTP status, response and timings. If returned coordinates change but no pixels are visible, inspect brightness/night state and device mode rather than only the phone cursor.

| Symptom | Likely checks |
| --- | --- |
| Page opened as a local file | Use `http://192.168.0.27/play` instead |
| Request times out | Device IP changed, Wi-Fi isolation, device reboot/offline, congested network |
| 404 on `/play` or `/api/live` | Wrong device or upstream firmware installed; check version |
| 400 on POST | Invalid JSON, body too large, wrong field type |
| 401 | Existing device password/login requirements |
| 403 | Host/origin request guard; avoid a separately hosted browser page |
| 503 | Device is in AP setup or crash recovery |
| Drag cursor moves but hardware does not | Demo inactive, pending command not sent, failed request, or different controlling tab |
| First tap on a button seems ignored | Current UI returns early when `busy`, including during a status poll; retry after the request finishes |
| Text loses characters | Only printable ASCII is retained, maximum 32 characters |
| FPS drops over time after exiting | Counter elapsed time continues while inactive; start/reset a fresh measurement |
| Unexpected positions or benchmark variance | Multiple tabs/controllers; there is no device-side ownership lock |
| Large max draw time | Full clear on entry/caption change, or interruption during drawing |
| Old page after editing | Header not regenerated, firmware not rebuilt/uploaded, or browser not reloaded |

The source already supports serial diagnostics at 115200 baud, but the Ultra's USB-C is power-only. Accessing serial output requires internal UART connections. Inspect `reset`, heap and uptime in `/api/status` first; repeated low uptime can reveal resets without opening the case.

## 13. Useful next changes

For a game, keep simulation and drawing on the ESP8266. Send intent such as direction, held buttons or paddle position. Add game state next to the live state, then split simulation updates from rendering. Use elapsed time or a fixed simulation timestep so movement does not depend on network request frequency.

For smoother timing, separate command application from scheduled drawing. A render acknowledgement would then need to identify the frame/sequence that actually incorporated a command. Simply acknowledging receipt would make RTT look smaller without improving visible responsiveness.

For UI reliability, replace silent busy-button returns with an explicit pending action or temporarily disabled controls. Synchronize the pad cursor from returned device coordinates when appropriate. Keep move commands replaceable, while treating actions such as start/stop separately.

For graphics complexity, replace black erasure with dirty-region restoration or small sprite buffers. A full framebuffer does not fit the current memory budget. Optimize full caption redraws before attempting to stream full images.

For protocol experiments, persistent WebSockets or a small binary format may reduce repeated HTTP overhead, but require reconnect, authentication, flow control and acknowledgement design. First compare measured results under repeatable conditions. The current HTTP path is deliberately simple enough to inspect with curl and browser tools.

## 14. Device-local FPS overlay (live2)

The subtitle on the physical screen now displays a short-window FPS value and the 30 FPS target. `liveRender()` counts calls locally and, once at least 1,000 ms has elapsed, calculates `windowFrames * 1000 / windowMs`. It resets that window and repaints the subtitle. The counter keeps working with every browser closed. It measures render calls, including command-triggered renders, rather than LCD refresh.

The label is repainted only when a new rate is calculated, statistics are reset, or a full scene redraw occurs. It occupies y=32..47, above the play area. Its drawing cost is included in the existing draw-time statistics. Until the first window finishes it shows “FPS measuring...”. Resetting statistics restarts the window. `recentFps` exposes this value through GET/POST `/api/live`; the existing `fps` field remains the cumulative rate used by the browser. The first window includes the initial render, so it can have a small startup counting bias.

The live2 image is archived in `firmware/geektv-live2/`. The prior live1 image remains available for rollback.

## 15. IP-only idle screen (live3)

When the selected ticker mode has no configured tickers and no allocation error, `TickerMode::render()` clears the screen to black and draws only the IP address in white. It uses the existing centered-text helper for horizontal placement and `(TFT_HEIGHT - GFX_FONT_H * size) / 2` for vertical placement. The maximum text scale is 2 (a 16-pixel font cell). The actual “No memory” error path remains intact. This is the ordinary idle mode seen after networking at boot; the live graphics demo remains an explicit transient override. The live3 binary is archived in `firmware/geektv-live3/`.

## 16. WebSocket transport (live4)

The preceding HTTP walkthrough describes the original implementation, which remains available through the transport selector. In live4 the page defaults to WebSocket controls. HTTP still serves `/play`, settings, firmware updates, and the fallback control API.

### Connection and authentication

The page first sends `POST /api/live-ticket` on port 80. This route uses the existing HTTP authentication and origin/Host guards, returns `Cache-Control: no-store`, and supplies a random single-use ticket with a 30-second validity period. Two ticket slots are kept in RAM. The page then opens `ws://<device-host>:81/live` and sends `{"ticket":"..."}` as its first text message. The device consumes the ticket and replies `{"event":"ready"}`. Commands are rejected until authorization. Tickets and connections are cleared if the configured device password changes.

The server uses pinned `links2004/WebSockets @ 2.7.0`, compiled only for the `geektv_live` environment via `GEEKTV_WEBSOCKETS`. It supports at most two socket clients, with a 512-byte library frame limit and a 256-byte application message limit. Unauthenticated clients are disconnected after five seconds. Fragmented/binary commands are unsupported. Ping/pong handles liveness; the server sends heartbeat pings after 15 seconds, with a three-second pong timeout and two missed-pong allowance. This is plain LAN WebSocket, not encrypted WSS.

The ticket protects the separate socket port from bypassing the existing web login: a foreign browser origin cannot read a ticket, and a password-protected device requires its normal HTTP login to get one. Possession of a ticket authorizes a socket; avoid exposing ticket values in logs or URLs. A socket disconnect does not exit the demo or reset absolute coordinates. Future held-button game controls would need a separate release-on-disconnect policy.

### Commands, acknowledgement and telemetry

After readiness, commands use the same JSON fields as HTTP, including `seq`. `applyLiveCommand()` is shared by both transports, with the same render-before-ack ordering. Socket acknowledgements add `"event":"ack"`; validation errors return `error` and the command sequence. The device also pushes `"event":"stats"` snapshots once a second to authorized clients, so the browser stops HTTP statistics polling in WebSocket mode. Telemetry and acknowledgements are distinguished by event type and sequence.

The browser keeps one command promise outstanding, resolves it only for the matching acknowledgement, and maintains the existing latest-position pending slot. It closes the socket on a four-second acknowledgement timeout. On disconnect it drops pending movement, rejects any outstanding command, reconnects after 1.5 seconds and obtains a fresh ticket. Failed connection/ticket attempts retry after 2.5 seconds. Commands are not automatically replayed. Browser RTT begins when sending the command, after connection/authentication, and ends after decoding the acknowledgement. It excludes reconnect and initial handshake time. Periodic telemetry does not create latency samples.

The transport selector can switch between HTTP and WebSocket while idle. Switching clears pending movement and browser samples, and closes the unused socket. The benchmark disables transport changes during its run and records the selected transport. Both modes retain the nominal 20 Hz input cadence, making the comparison primarily about transport costs rather than different input throttling.

### Testing

`tools/benchmark_websocket.py` requires Python `websockets`. It obtains a ticket, authenticates, checks invalid coordinate types and clamping, then sends a nominal 20 Hz workload for 30 seconds. It saves raw RTT samples and counts pushed telemetry. Run it from the repository root:

```sh
python3 -m pip install websockets
python3 tools/benchmark_websocket.py --host 192.168.0.27
```

Compare with `tools/benchmark_live.py` under similar network conditions and without other controlling clients. Use the phone's selector and benchmark button to compare that phone's actual browser path. WebSocket RTT can still include Wi-Fi stalls and cooperative-loop delays; it is not a measurement of physical LCD scanout.

In live4 the shared receive-to-draw timer starts after JSON parsing (and after HTTP authentication or WebSocket authorization), just before command validation. RTT is the more useful end-to-end software measurement. The WebSocket connection supports absolute position/caption state only; no held-button state is currently implemented.

Initial live4 hardware comparison (sequential 30-second Mac tests, not a controlled radio experiment): WebSocket acknowledged 483 commands with median RTT 14.00 ms and p95 125.66 ms, plus 30 telemetry messages. HTTP acknowledged 570 commands without errors, median RTT 35.42 ms and p95 59.95 ms. WebSocket reduced typical RTT in this run but had worse tail latency and throughput; do not conclude it is universally faster. Repeat tests on the phone and across multiple runs before tuning the transport. Hardware authorization tests also rejected foreign-origin ticket requests, unauthenticated commands and consumed-ticket replay, and passed fresh-ticket reconnect, ping/pong and telemetry checks (`tools/test_websocket.py`).


## 17. Debug and Pong (live5)

The `/play` page now has a Game selector. Debug preserves the existing square movement, caption and benchmark. Selecting Pong enters a local game with the player on the left (green) and a speed-limited computer paddle on the right (white). Drag vertically or use arrow keys; the yellow ball runs on the device. First to seven wins. New game resets the score and ball; Exit game restores the ordinary display mode. Caption and automatic benchmark controls are hidden for Pong. Both HTTP and WebSocket transports work for either mode.

Commands can include `game: "debug"` or `game: "pong"` and a boolean `restart`. Invalid game names/types are rejected before state changes. The game is transient, like the existing live session. Telemetry adds `game` and, in Pong, `you`, `cpu`, `finished`, `paddleY`, `ballX` and `ballY`. Selecting a game sends an explicit restart. Position commands still contain x/y; Pong ignores x for its paddle and clamps its vertical centre to 76–192. Debug retains its previous bounds.

`src/Pong.h` contains a pure C++ simulation with no graphics or network dependencies. It integrates ball position and AI motion in seconds, applies wall and paddle collisions, and advances scores on a miss. Paddle impact offset changes the outgoing vertical velocity. Ball speed increases per paddle hit up to a horizontal cap. An 800 ms serve delay follows each point. CPU movement is capped at 65 pixels/second so it can miss angled shots. Winning freezes simulation until restart.

`LiveDemo.cpp` advances that simulation before rendering, using device elapsed time in substeps of at most 8 ms. Catch-up is capped at 100 ms per render to bound work after a long network stall. Network requests may trigger extra draws, but do not grant an extra fixed amount of simulation time. Rendering erases old paddle/ball rectangles, then draws their new positions. A score change or mode switch redraws the scene and score; the FPS overlay remains above the court. No framebuffer is allocated.

Run the host physics checks from the repository root:

```sh
c++ -std=c++11 -Wall -Wextra -pedantic tests/pong/test_pong.cpp -o /tmp/geektv-pong-test
/tmp/geektv-pong-test
```

### Automatic page embedding

`tools/embed_live_ui.py` now runs as a PlatformIO pre-build script inherited by the firmware build targets. It supports both direct Python execution and PlatformIO's SCons environment. It writes `src/liveui.h` only when content differs, avoiding needless recompiles. Editing `src/liveui.html` and running `pio run -e geektv_live` is sufficient; the earlier manual embedding commands remain valid but are optional. The generated header remains tracked for review.


## 18. Games-only firmware (games6)

The default PlatformIO target is now `geektv_games`: one firmware containing all current games (Debug and Pong). Build it with `pio run -e geektv_games`, or simply `pio run`. The older `geektv_live` target remains available to reproduce the full widget build; it is no longer the default.

The games-only target sets WITH_TICKER, WITH_USAGE, WITH_RADAR, WITH_RAIN, WITH_HA, WITH_THEME and WITH_NOTIFY to zero and excludes `src/features/` and `MqttClient.cpp` from compilation. It declares only ArduinoJson, Arduino_GFX and WebSockets as external libraries. Widget graphics/assets and MQTT are not part of this firmware. Existing upstream source remains in the repository for history/rollback, not in this image.

A small `src/gamesettings.html` replaces the widget web UI on `/`. The page supports Wi-Fi configuration/scanning, brightness/rotation, web password settings, device diagnostics, reboot and manual firmware upload. The pre-build script gzip-embeds it into `gamesettings.h`. `/play` still serves the shared Debug/Pong controller, and the existing authentication/request guards cover both pages and all control/update routes.

The configuration API exposes core settings only. Saved settings retain the existing serialization schema, including dormant widget configuration, so Wi-Fi/authentication and supported rollback remain compatible. This is intentionally a storage-compatibility choice; dormant settings do not enable widget code. Night schedules, sunrise dimming and automatic brightness are not serviced: games-only uses the configured manual brightness. Display colour correction and rotation still apply.

With no active game, `liveShowIdle()` draws only the centered IP address. This is independent of the removed ticker. Exiting a game or invalidating display settings redraws it. AP setup and crash recovery screens still take priority. Beginning an OTA upload stops active gameplay before the write-buffer check. No upstream self-update is enabled.

Build measurements: application flash 502,675 / 1,044,464 bytes; static data RAM 36,232 / 81,920 bytes; installable .bin 506,832 bytes. Compared with live5, this saves 478,292 bytes of application flash and 11,952 bytes of static RAM. These are linker figures; runtime heap is measured separately after networking starts. The archived binary/checksum is in the workspace's `firmware/geektv-games6/` directory.

Hardware verification for games6: device reconnected at the existing IP, non-secret Wi-Fi/auth/display configuration matched the pre-update baseline, startup was idle, configuration exposed no widget slices, Pong scoring/restart and Debug restoration passed, WebSocket ticket/reconnect/telemetry checks passed, and the OTA handler rejected an empty upload with HTTP 400. Idle free heap was 37,112 bytes (largest block 36,992 bytes) shortly after boot; connected clients and settings requests change these readings. The settings page was rendered in a browser and its display-save action was exercised.


## 19. Star Walk platformer (games7)

Select **Platformer** on `/play` to start the device-local Star Walk demo. Hold left/right and tap Jump. Keyboard left/right and Space/Up work too; touch users can hold a direction and jump with another finger. Restart demo returns to the start. The character always faces right and has a small walking animation. A following camera, parallax stars, distant ridges and patterned ground make scrolling visible. Raised platforms can be jumped through from below and landed on from above. This is a movement demo without enemies, gaps or lives.

The module lives in `games/platformer/`: `Simulation.h` owns pure C++ physics, `Sprite.h` stores a 12×16 palette sprite in flash, `PlatformerGame.h` owns the lifecycle and rendering, and `web_controls.js` owns the browser controls. The normal pre-build HTML embedding script substitutes that JavaScript into the marker in `src/liveui.html`, then generates `src/liveui.h`. Edit the source HTML/JavaScript, not the generated header.

The browser sends state snapshots such as `{"move":1,"jumpSeq":3}` through the existing WebSocket connection or HTTP comparison transport. Move is -1, 0 or 1. Each jump increments a 32-bit sequence; receiving the same sequence again does not jump again. Held horizontal controls are refreshed roughly every 100 ms through the existing latest-state, one-command-in-flight pump. Games9 sends input changes once and keeps idle pages silent, so another open page cannot continually overwrite the active phone with neutral input. Pointer capture and multiple pointer IDs support simultaneous direction/jump touches. Focus loss and visibility changes release held input; the device also expires horizontal input after 500 ms without refresh. Use one active controller at a time; idle viewers can stay open after reloading to games9.

`WebPortal.cpp` validates both fields before applying a command, then dispatches them through `LiveDemo.cpp` to the platformer. The device owns position, velocity, gravity, collision detection and the camera. Walking targets 90 pixels/second with acceleration and friction; jumping starts at -300 pixels/second and gravity is 780 pixels/second squared. Short coyote time and jump buffering make edges and landings forgiving. Simulation uses at-most-8 ms substeps with catch-up bounded to 100 ms after a stall. World x is bounded at 0–2200.

The renderer composes the 240×170 play region in four-row RGB565 bands, using a 1,920-byte static buffer instead of a full framebuffer. It streams those bands to the TFT through the new region variant of the existing blit API. The common host draws the title, local FPS and footer outside that region. When position, camera and animation are unchanged, the renderer skips the scene paint. In games7, the common FPS metric counted render calls including skipped paints. Games8 changes the platformer readouts to actual scene paints over approximately the last second, including 0 when stationary. Scrolling requires repainting the full region and is substantially more expensive than Debug/Pong's small updates. Platformer schedules the next frame from its start time, so drawing does not incur an extra 33 ms sleep afterward.

Telemetry adds `playerX`, `playerY`, `grounded`, `velocityX` and `jumpSeq` when `game` is `platformer`. The pure C++ simulation test covers movement, jumping, platform landings, friction, bounds and long-running stability. `games/platformer/test_device.py` checks the same control route on hardware, including input expiry, invalid input rejection and switching back to Pong/Debug. Browser checks verified that holding Right moves the player and Jump increments the device's sequence. Firmware build, Pong regression test, JavaScript syntax check and generated-header synchronization passed.

Build measurements: application flash 509,395 / 1,044,464 bytes; static RAM 38,456 / 81,920 bytes. The archived firmware/checksum is in the workspace's `firmware/geektv-games7/` directory. Networking, settings and manual OTA are retained.


## 20. Platformer performance (games8)

Continuous walking reproduced the reported ~7 FPS. Profiling split scene paints into terrain generation, object overlays, display transfer and explicit yields. The terrain renderer was recalculating the ridge formula, including integer divisions, for every pixel of every row. It was also calling colour correction per pixel. Neither depends on both x and y: ridge heights can be calculated once per column, and corrected palette colours once per paint.

The optimized renderer caches those values for one paint, fills uniform sky/ridge/grass rows directly, and fills checkerboard ground in 12-pixel runs. It retains all scenery and the existing four-row static buffer. A host comparison across 520 scenes (positions spanning the world, different heights and walking poses) produced identical pixel output. Runtime timing showed roughly 7.7 → 22.5 scenery FPS, with terrain CPU time dropping from 88 → 6 ms per scene. See `games/platformer/performance.md` for exact measurements and tradeoffs.

The platformer adds a `renderProfile` object to HTTP/WebSocket telemetry: `scenePaints`, `sceneFps`, `paintUs`, `terrainUs`, `objectsUs`, `transferUs`, and `yieldUs`. Time counters are cumulative microseconds summed only over paints; divide counter deltas by paint-count deltas for per-paint averages. Reset by restarting the game. Timers themselves add some overhead; phase sums exclude physics, timing bookkeeping, header/FPS drawing, networking outside draw and loop scheduling.

The on-device FPS overlay and `/play` now show actual platformer scene paints during approximately the last second. The browser also uses mean actual-paint duration (`paintUs / scenePaints`) for Platformer, excluding calls that skip painting. An unchanged, stationary scene reports 0 because it needs no paint. Previously, calls that skipped all scene drawing counted as frames, and the browser displayed a lifetime average, so idle periods could inflate the apparent scrolling performance. The browser now uses recent render FPS for Debug/Pong as well. Existing `fps` and `recentFps` telemetry remain available for render-call statistics and compatibility.

`benchmark_device.py` drives continuous right input through HTTP, warms up until the camera is scrolling, then measures ten seconds using counter deltas. This counts both scheduled and command-triggered paints. It measures this device/render workload, not phone touch-to-photon latency or panel scanout. Close other controllers before running it. Physics/input/device tests, Pong regression tests, generated HTML synchronization and JavaScript syntax checks also pass for games8. The firmware remains OTA-capable; its archived binary is in `firmware/geektv-games8/` in the workspace.


## 21. Horizontal controls and multiple open pages (games9)

The reported symptom was horizontal movement stopping while Jump still worked and scenery FPS read 0. The device had reached x=2200, the demo world boundary, but that alone does not explain Left failing. Native regression tests now explicitly check reversing away from both boundaries. Physics and networking continue when no scene paint is necessary; 0 scenery FPS is not evidence that the game loop has stopped.

A controller bug could suppress horizontal input: games7/8 sent a complete input snapshot every ~100 ms from every open `/play` page, even when that page had no held controls. An idle Mac page could therefore overwrite the phone's held direction with `move:0`. Jump is an edge counter and is not cancelled by a subsequent horizontal-neutral snapshot in the same way, so this is consistent with the reported symptom. This is a confirmed flaw in the old control code; it is not proof that every reported stop has this cause.

Games9 sends real input changes once, continues heartbeat updates only while a horizontal direction is held, and sends one neutral update when released. A page merely observing telemetry sends no control packets. Focus loss still releases its own held direction once; the firmware's 500 ms lease remains the fallback if a release cannot be sent. Input changes are retained while a request is in flight, preserving the existing latest-state pump.

The touch release handler also checks which button owns a pointer before deleting it. A delayed `lostpointercapture` event from Right can no longer clear a newer Left press that reused the same pointer ID. Pointer-up, cancel and capture-loss paths still release genuine held input.

`test_controls.mjs` exercises the real browser control module using two independent page contexts: idle silence, held-direction heartbeats, release silence, touch reversal, simultaneous direction/jump, blur, cancellation, delayed capture loss with reused pointer IDs, and keyboard repeat. Idle pages also follow the device jump sequence in telemetry without sending commands; this prevents a direction-only press from acting like a jump when returning to another controller. Locally queued/held/in-flight inputs are protected from that synchronization. Native simulation tests cover reversing off the world edges. `inputMove` and `inputAgeMs` telemetry now expose the effective device direction and elapsed input age for debugging missing packets/expiry versus blocked outward movement.

Reload every open `/play` page after this update, including phones and Mac tabs. Firmware OTA does not replace JavaScript that is already running in an existing browser page. Old pages retain the old neutral-heartbeat behavior until reloaded or closed. The build remains OTA-capable and is archived in `firmware/geektv-games9/` in the workspace.

Hardware verification for games9 left the updated Mac controller open and idle, confirmed input age kept increasing (no unwanted neutral packets), walked to x=2200, reversed left to x≈2093, then verified jumping and release/expiry. Unit tests cover the two-page controller logic and delayed touch events; the firmware build, generated HTML synchronization and JavaScript syntax checks passed.


## 22. Recovering a missing long-press release (games10)

The edge lockup was reported again after games9. The initial device snapshot was x=2200, vx=0, inputMove=0, grounded=true; no new phone direction packets were captured during the initial observation window. That snapshot alone cannot establish what happened in the phone browser. The previous idle-viewer fix therefore should not be treated as confirmation of the original report's exact cause.

A regression test exposed another matching input failure: start Right, omit its release/cancel entirely, then start Left with a new primary touch ID. The old code kept Right in its pointer map, so Left and Right cancelled to move=0. At x=2200, Right alone also cannot advance outward. Jump remains independent, producing the reported combination of symptoms. The test failed with move=0 against the games9 controls.

Games10 records each pointer's action and device type. On a fresh primary pointer, it discards stale pointers of the same type before adding the new one. The browser's primary-pointer definition establishes that this new pointer started with no other active pointers of that type. Actual secondary fingers still retain simultaneous direction/Jump. Different input device types remain independent. See [the PointerEvent primary-pointer documentation](https://developer.mozilla.org/en-US/docs/Web/API/PointerEvent/isPrimary). This is a recovery path for an omitted terminal event, not just for a delayed event on the wrong button (games9's fix).

The controls also suppress context menus and Safari touch callouts on long holds, refresh pressed visuals from actual held state, and continue registering input even if pointer capture is unavailable. Regression tests cover missing Right release followed by primary Left, missing Right release followed by primary Jump, and genuine secondary-finger Jump preserving Right. The existing idle-viewer, delayed capture-loss and jump-counter tests continue to pass.

The optional **Input diagnostics** panel under the controls displays the controls revision, client-held actions, requested horizontal axis, last received device axis, input age, world position and velocity. This makes the next phone reproduction distinguish client input state from transport/device/physics problems. The fields update on local input and device telemetry; the panel does not add control packets. Reloading `/play` is required to load games10 in a page that is already open. The firmware archive is `firmware/geektv-games10/` in the workspace.

Games10 browser verification used a real 28-second Right-button hold to reach x=2200, followed by a 2.5-second Left-button hold that returned the player to x≈1978. Jump incremented the device counter. The expanded diagnostics showed `controls: games10` and the matching device position. This verifies the desktop browser path and the new synthetic missing-release tests; a direct capture of the reporting phone’s omitted event was not obtained.


## 23. Make a stuck direction recoverable without primary-pointer assumptions (games11)

The controls could still stick after games10: its cleanup depended on the next press having `isPrimary=true`. A secondary touch can occur while another contact remains primary, and retaining old horizontal pointers meant a missed release could survive both opposite-arrow presses and re-pressing the same arrow. A new regression test held Right, omitted its release, pressed Right again with a different non-primary pointer ID, then released the new pointer. Games10 still returned move=1 because the first Right remained in the map. This test failed before the change with 1 instead of the expected 0.

Games11 uses an explicit ownership rule for horizontal intent: **the latest new Left or Right press replaces every previous horizontal hold**, whether recorded as a pointer or keyboard action. Releasing it returns to neutral. It does not resume a superseded direction. Jump records are independent, preserving two-finger movement/jump. Thus both pressing the opposite arrow and re-pressing/releasing the same arrow can recover from a stale direction, regardless of browser primary-pointer flags. Genuine simultaneous left/right presses now use this latest-press rule rather than cancelling to zero.

Window-level capturing pointer-up/cancel handlers release tracked pointers even when the button misses its own terminal event or pointer capture failed. Touch-end/cancel with no remaining physical touches clears touch pointer records, providing a second event stream for recovery. Keyboard autorepeat cannot revive an old direction that a newer touch superseded, and a key-up can clear a held key after focus has moved into an input/select. Global game keys leave ordinary buttons' native keyboard activation alone.

**Release controls** provides an explicit local reset without restarting the game: clear all keys and pointers, clear pressed styling, and queue neutral input even if the local state was already empty. It responds immediately on pointer-down and also supports ordinary click activation. Idle pages still send no periodic neutral packets. An actively used second controller can still compete for the device; there is no server-side controller ownership protocol.

The control tests cover non-primary Right re-press/release, non-primary Left overriding stale Right, old releases not cancelling a newer owner, capture failure with window-level release/cancel, all fingers lifting, explicit reset, stale keyboard holds, and key-up after form focus. Existing tests for idle viewers, independent Jump, delayed capture loss and jump-counter synchronization continue to pass. The diagnostic panel identifies the new page with `controls: games11`; reload `/play` after updating. The firmware archive is `firmware/geektv-games11/` in the workspace.

Games11 hardware verification passed for movement, jumping, input expiry and game switching. Actual browser input moved x≈48 → 222 with Right and back to x≈119 with Left. Activating Release controls kept the current game/position, and diagnostics reported `controls: games11`, `held: []`, `requestedMove: 0`, `receivedMove: 0`. The synthetic stale non-primary re-press test failed against games10 before the fix and passed afterward.

Games12 disables text selection and long-press callouts across the `/play` control surface using both standard and WebKit CSS. Delegated `selectstart`/`contextmenu` handlers suppress selection menus outside editable form fields and the copyable input diagnostics. The caption field and diagnostic text retain normal editing/copying. Reload the page after updating to load these rules.


## 24. Full-screen platformer (games13)

Platformer now owns the full 240×240 TFT. `LiveDemo.cpp` no longer draws its title or bottom control legend, and skips the local FPS/target overlay while Platformer is active. The common FPS window, draw-time counters, scene-paint counters, profiling and network telemetry continue to run. Debug/Pong retain their existing layouts and FPS overlay. The phone `/play` metrics remain available.

`PlatformerGame.h` streams all rows 0–239 using the same four-row, 1,920-byte strip buffer. The star distribution extends into the former header. Ground contact remains at y=208, so physics and platform collision heights are unchanged; grass and warm brown checkerboard dirt continue to the bottom edge, replacing the former black instruction bar. Platform undersides use the same earth colour. The full-screen renderer overwrites the panel on entry, so the shared host skips its redundant initial black clear in Platformer.

A frame produced by the actual renderer was inspected using a host graphics shim; it covers all 57,600 pixels and shows no title/FPS/legend. The full-frame transfer is 115,200 RGB565 bytes, about 41% more pixels than the previous 240×170 scene, so moving scenes cost more display-transfer time. No full framebuffer is allocated. The archived firmware/checksum is `firmware/geektv-games13/` in the workspace.

Hardware verification for games13 passed movement, jumping, grounded state, input expiry, input validation and switching Debug/Pong/Platformer. A five-second continuous-scrolling sample after warm-up measured 16.74 scenery FPS, with ~9.19 ms terrain generation, ~2.56 ms object overlays, ~38.39 ms display transfer and ~3.80 ms explicit yields per paint. FPS, recent FPS, paint count/rate and draw-time fields remained populated without an on-device overlay. Raw results are archived beside the games13 binary as `benchmark.json`.


## 25. Optional on-device FPS history (games14)

The `/play` page's **Debug UI** checkbox sends a boolean `debugUi` through the same HTTP/WebSocket command path as the game controls. It can be set while idle without starting the game. The command validates type before applying any changes; telemetry echoes the authoritative device state. All open pages follow it, except while a local toggle is awaiting acknowledgement. Checkbox changes wait for an in-flight command rather than being dropped while a direction is held; the latest requested value wins. The option defaults off at boot, is transient and does not write settings flash.

`src/FpsGraph.h` owns a fixed 26-float ring buffer and the chart's RGB565 pixel composition. The shared host records roughly once per second, including while hidden. Platformer samples its existing scene-paint FPS; Debug/Pong sample recent render-call FPS. New samples enter at the right, moving history left. The square is 56×56 pixels at x=172,y=12, leaving 12 pixels to the right/top edges. Its inner 52×52 plot uses two-pixel columns. Heights use a 0–40 FPS scale, clamped above 40. Color thresholds use the original float sample: ≥30 green, ≥25 orange, otherwise red. A zero sample is a one-pixel red baseline. Game restart or statistics reset clears history while preserving the enabled option.

For Platformer, the chart is composited into the existing row bands after scene objects, so scenery cannot erase it. A moving scene paints normally. A stationary scene only recomposes the chart rectangle when graph history or visibility changes, including restoring the stars/sky when hiding it. These overlay-only paints are tracked as `renderProfile.overlayPaints`; they do not increment `scenePaints`, scene FPS or the per-scene timing totals. This avoids a self-generated FPS signal caused by the chart's own refreshes. The overall render-call counters still account for host activity. Debug/Pong draw the same square through the common host and redraw their normal layout when it is hidden.

The shared API adds `debugUi`, `fpsGraphSamples` and `fpsGraphFps` telemetry. Native tests cover exact color thresholds, ring-buffer rollover, plot clipping, tinted composition, hiding/restoring different scene poses, and idle graph updates producing zero scene FPS. The hardware test covers idle toggling, stationary graph updates, hiding without restarting, boolean validation and switching games. The firmware archive/checksum is `firmware/geektv-games14/` in the workspace.

Games14 verification passed the native threshold/ring tests, tinted pixel restoration tests and idle scene-FPS isolation tests, along with the existing controller tests and JavaScript syntax/generated-header checks. On hardware, the option was toggled while idle, samples refreshed without incrementing scene paints, hiding preserved a non-default player position, invalid types were rejected and all three games accepted the setting. The live browser checkbox disabled the device overlay, then enabled it while Right input was held; the player advanced to x≈183 and telemetry confirmed `debugUi: true`. Build usage: 518,111 bytes application flash and 38,772 bytes static RAM.


## 26. Dedicated Platformer controls (games15)

`/play` now opens the family-facing Star Walk controller directly. `/lab` retains the original multi-game Play Lab. The device settings home page links to Star Walk. The new source files live alongside the game in `games/platformer/controller.html` and `controller.js`; the shared `web_controls.js` retains touch ownership, multitouch jump, cancellation and keyboard handling. The pre-build script gzip-embeds the combined page into generated `src/platformerui.h`, excluded from C++ formatting. `WebPortal.cpp` serves it with the same authentication and no-store behavior as the old page, plus Content-Encoding gzip.

The browser requests a WebSocket ticket, authenticates port 81, then reads current state with an empty command. It resumes an active Platformer without restarting; otherwise it selects/starts Platformer. It copies the current jump sequence before accepting input. Only one command is in flight, with held-direction refreshes about every 100 ms and a 50 ms pump. Idle viewers stay silent. Disconnect disables controls, clears held input and retries; the existing 500 ms device lease provides a fallback release. Restart explicitly resets the game. Opening the settings dialog releases input. The optional FPS overlay stays accessible inside settings, while telemetry and render profiling remain unchanged.

Right and Jump occupy the bottom third in equal columns; Left spans the width immediately above at half the height. The top-right cog opens the modal settings dialog with restart, release controls, Debug UI, connection status and links to device settings and Play Lab. The phone page uses safe-area insets and dynamic viewport units, and suppresses text selection/callouts. All assets are served by the GeekTV itself.

Validation: the firmware builds at 524,115 bytes of application flash and 38,784 bytes of static RAM. Controller lifecycle tests cover resuming without restart, jump-counter initialization, silent idle viewers, restart, Debug UI and disabled controls after disconnect; the existing shared input tests pass. Hardware verification confirmed games15 after OTA, automatic Platformer start, Right/Left movement and jumping from the new page, the settings dialog and Debug UI toggle, and both `/play` and `/lab` routes. The served `/play` HTML matches the generated gzip header. At a 390×844 viewport, the lower controls are 278.5 px high and Left is 139.3 px; all fit without scrolling. The archived firmware/checksum is `firmware/geektv-games15/` in the workspace.


## 27. Prevent controller-page scrolling (games16)

The dedicated `/play` controller fixes the body to the viewport and hides root overflow, with `overscroll-behavior: none` on both root and body. The game surface disables browser touch gestures with `touch-action: none`. A non-passive document `touchmove` handler prevents moves outside the open settings dialog, covering Safari rubber-banding/pull-to-refresh behavior on non-overflowing pages. It does not stop propagation or change the shared pointer controls. The modal remains independently scrollable vertically (`touch-action: pan-y`, `overflow: auto`) with overscroll disabled. The previous 360px minimum page height is removed so short viewports cannot force document scrolling. Reload existing phone tabs after OTA; already-running JavaScript is not replaced automatically.


## 28. Daytime pig theme (games17)

Platformer’s first Peppa-inspired visual pass updates only presentation: its small flash-resident sprite is now a pink pig with ears, a right-facing snout, rosy cheek, red dress and dark shoes. Source dimensions remain 12×16 at 2× scale, matching the existing 24×32 collision box and foot-animation logic. The scenery palette is grouped in `PlatformerGame.h` as RGB565 constants: blue sky, green hills/grass, warm brown earth, white clouds and pale yellow sun. A per-column parabola shapes distant hills at half camera speed. Three overlapping circular spans form each cloud at quarter camera speed; another circle forms the sun. These draw into the same 1,920-byte stripe buffer, including partial restoration under the optional FPS chart. No full-screen image asset, new heap allocation or gameplay/level changes are introduced. The phone page has matching light colors and the visible title “Peppa’s Day Out”; its route and the `platformer` module/API name remain unchanged. Games16’s scroll lock remains in place.

Validation: simulation and partial-overlay restoration tests pass with the new sprite/scenery, as do the shared touch and controller lifecycle checks. Games17 builds at 524,779 bytes of flash and 38,784 bytes of static RAM (unchanged static RAM). A short continuous-walking hardware baseline measured 16.95 scene paints/s on games16; the settled games17 run measured 17.02 scene paints/s. These short runs establish no obvious slowdown, rather than a precise performance guarantee. The first games17 measurement overlapped a browser reload and measured 14.77, so the settled run was used for comparison. The renderer’s object phase increased from about 2.55 to 3.47 ms/paint, while display transfers remained about 38 ms/paint. OTA/version, the served daytime controller and move/jump input were verified on-device. Firmware/checksum: `firmware/geektv-games17/` in the workspace. A native render preview of the actual stripe renderer is saved as `platformer-peppa-preview.png` in the workspace; it is a software preview rather than a photograph of the panel.


## 29. Profiling the full-screen daytime platformer

See `games/platformer/performance-games17.md` and its raw results JSON. With games17 unchanged, ten-second continuous scrolling measured 17.33 scene FPS over WebSocket and 17.12 over HTTP. The representative 57.69 ms frame breaks down into 38.08 ms display transfer, 7.87 ms terrain, 3.40 ms objects, 1.95 ms band yields, 0.48 ms other paint work and 5.91 ms outside paint. Fixed-camera jumping still transfers the full panel, whereas idle skips scene paints entirely. Full-screen RGB565 output is 115,200 bytes per paint; the current configured 40 MHz SPI link has a 23.04 ms pixel-only wire-time floor, and the library adds byte-order conversion, copying and 1,800 synchronous FIFO batches per frame. The report distinguishes measurements from estimates and recommends selective region updates before removing artwork or offloading physics. `profile_device.py` reproduces HTTP/WebSocket scrolling, jumping and idle profiles without changing firmware.


## 30. Pipelined RGB565 display driver (games18)

The ESP8266 games build uses `Esp8266GameSPI`, a small Arduino_HWSPI subclass that overrides only `writePixels`; all display initialization, mode 3, address-window and command behavior remains with the existing driver. The `Rgb565Transfer` helper packs up to 32 pixels into sixteen FIFO words while the previous batch is transmitting, waits before loading the FIFO, starts the next transfer and waits for the final completion before returning. It reads no pixel beyond an odd tail and sends exactly the requested bit count. The scratch buffer is 64 bytes on the stack, with no heap allocation or clock changes. Other board/build variants retain the old driver. `GEEKTV_SLOW_PIXELS` is a compile-time fallback to the original path.

On-device full-screen transfer falls from 38.08 ms to 28.9 ms, and scene painting from 51.83 to about 42.4 ms. Uninterrupted scrolling measured 20.6–20.7 FPS versus 17.06 before; two WebSocket runs had long gaps outside painting and measured 17.7–18.9 FPS, retained in the report rather than discarded. Median WebSocket render-ack RTT decreased from 114.9 ms to 86–88 ms in these runs. The user confirmed normal visual output; native packing/register tests with sanitizers, game regressions and hardware movement/partial-overlay/game-switching tests pass. Build: 525,419 bytes flash, 38,792 bytes static RAM. See `games/platformer/performance-games18.md`, its raw JSON and `src/display/README.md`. Full-scene pixel count, artwork and renderer behavior are unchanged; selective region work is deferred. Archive: `firmware/geektv-games18/`.


## 31. Direction-aware Peppa sprite (games20)

`Simulation` remembers `facingRight`, initially true, and updates it only when the clamped horizontal position actually changes. This retains facing when idle or jumping vertically and follows real velocity during a momentum-driven direction reversal. `Sprite.h::heroPixel` mirrors the same source artwork for the left-facing variant, including the walking-foot offsets; no second sprite bitmap needs to be maintained. The renderer includes facing in its scene-change check so turning at the same integer screen position still updates. Full and selective drawing consume the same pixel lookup, and telemetry exposes `facingRight` for debugging.

Games20 verification: motion-facing/idle/jump/reversal simulation checks and exact mirrored sprite/rendered-pose checks pass. The 308-scene full-versus-selective comparison and overlay restoration checks pass. The device reports games20, and `test_facing_device.py` verifies right/left travel, a persistent stopped pose and a vertical jump retaining facing. Flash is 527,063 bytes; static RAM remains 40,996 bytes. Firmware/checksum archive: `firmware/geektv-games20/`.


## 32. Character-only sizing (games22-peppa-size)

After reviewing the general 2× world-zoom trial, the user requested doubling only Peppa. The original renderer, backdrop, platform dimensions, ground line and horizontal camera were restored from the committed games20 baseline. `games/platformer/Character.h` now owns character dimensions: the original 12×16 sprite is drawn at four physical pixels per source pixel, giving a 48×64 character. `Simulation` uses those matching collision dimensions and starts at `y = ground - height`, keeping the shoes at the original ground surface. Both facing directions and walking poses use the same source artwork/scale. World speed, gravity and jump impulse remain unchanged. The general View/SceneRenderer trial is no longer part of the working source; a local copy is retained outside the repository in `benchmarks/games21-general-scaling/`. This character-only sizing was retained alongside the following solid-ground change; direction-aware movement was introduced in `ac91acb`.

Validation: the 308-scene full-versus-selective comparison, updated body/landing physics checks, facing/mirroring checks and partial-overlay tests pass. On-device movement, jumping, input expiry, facing, game switching and Debug UI checks pass. The facing test now polls fresh status after each hold instead of using a potentially stale input acknowledgement. A short continuous-scroll run measured 26.59 scene FPS. Build: 527,075 bytes flash and 41,000 bytes static RAM. Experimental archive: `firmware/geektv-games22-peppa-size/`. The size knob is `Character::pixelScale` in `Character.h`; 4 means a 48×64 character, while the original value 2 means 24×32.


## 33. Thinner solid-brown ground (games23-ground)

The previous ground occupied rows 208–239: four green grass rows followed by 28 brown checkerboard rows. The new ground surface is y=217, keeping four grass rows and 19 brown rows (about one third less brown). Peppa's standing height derives from the ground line, so her 64-pixel body stands at y=153. Jump impulse/gravity and platform coordinates are unchanged; a native trajectory check verifies the first platform remains reachable.

The checkerboard generation and secondary brown color are removed. A uniform earth fill creates exact solid-color tiles that the existing cache can skip while scrolling, avoiding both texture-generation work and unnecessary SPI output. Fully interior tiles are cached; tiles crossing grass/earth or other color boundaries may still redraw, and invalidation/first paint still sends the scene normally. The pixel-reference test covers 308 scenes and explicitly verifies that the uniform ground interior is not retransmitted on a camera change. Build: 526,911 bytes flash, 40,996 bytes static RAM. Archive: `firmware/geektv-games23-ground/`. This is the retained sizing/appearance configuration.

Hardware movement, jumping, facing, input expiry and game-switching checks pass. A five-second scrolling sample sent about 10,497 pixels per scene versus 14,803 in the prior character-only sample (roughly 29% fewer). Mean transfer fell from 11.25 to 9.04 ms and scene painting from 33.47 to 30.64 ms. Overall sampled FPS remained around 26 because outside-paint time varied; the reduction in transmitted work is the direct cache benefit, rather than a guaranteed FPS increase.
