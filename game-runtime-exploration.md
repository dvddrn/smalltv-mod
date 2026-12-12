# Game headroom and browser offloading exploration

Saved: 12 December 2026. This records the question and answer from our discussion of firmware `3.17.0-geektv-live5`. Measurements and implementation details describe that point in time.

## Question

I'd love to be able to build more and richer games. But I know the device is pretty constrained. Explore, think about, and then report back on:

1. What headroom we have in ROM/RAM/compute for more games and more involved games (e.g. more features, levels, graphics, etc)
2. How we might offload some of the work from the device. E.g., if the game has some primitives (like "draw rectangle at x,y") then the HTML can handle the logic of when that needs to be drawn, and other things. We could even serve the HTML off-device.

## Answer

**There’s enough headroom for substantially richer 2D games—especially if we turn the firmware into a small graphics engine and let the phone run game logic.** The current firmware is carrying many unrelated features, so its nearly-full flash image overstates how close we are to the hardware’s practical limits.

I inspected the source and build output, and compiled a temporary games-focused variant. **I haven’t changed or flashed your device.** It wasn’t reachable during this investigation, so runtime figures below come from our previous hardware tests.

### 1. Available headroom

#### Flash: considerably more room if we remove unused features

What we’ve been calling ROM is writable flash: it holds firmware, embedded pages, assets and the filesystem.

| Resource | Current live5 | Experimental games-focused build |
|---|---:|---:|
| Application flash used | 958 KiB | 539 KiB |
| Application flash remaining | **62 KiB** | **481 KiB** |
| Static data RAM used | 47.1 KiB | 37.1 KiB |
| RAM remaining before runtime allocations | 32.9 KiB | 42.9 KiB |

The experimental build disables the ticker, usage meter, radar, rain, Home Assistant screens, themes and notifications. It retains our games, controller page, WebSockets, networking and OTA code. It **compiled successfully**, but needs boot testing and a deliberate idle screen before becoming a replacement firmware.

That recovers approximately **419 KiB of application flash and 10 KiB of static RAM**.

The physical chip has 4 MB flash, but our application cannot simply grow to 4 MB. The current Arduino memory arrangement limits the main application to approximately 1 MB; other space supports OTA and files. Increasing the filesystem or removing OTA would not automatically remove the executable-code limit. [ESP8266 Arduino flash layout](https://arduino-esp8266.readthedocs.io/en/latest/ideoptions.html#flash-size)

There’s also a separate filesystem region of approximately **1 MB**. We haven’t measured its current free space. It could hold sprites, tile maps, levels and game files without embedding everything into the executable.

**Implication:** many more simple games could fit locally, and levels are especially cheap. For example, a 15 × 15 tile map using one byte per tile needs only **225 bytes** before metadata.

#### RAM: the tighter graphics constraint

Our previous connected-device tests showed roughly **18–21 KB of free heap** with the full firmware running. That is the useful starting point, rather than the larger “RAM remaining” figure in the build report: networking, settings and temporary allocations consume memory after boot.

The games-focused build should improve that budget, but its actual runtime heap needs measuring.

Some graphics allocations put the scale into perspective:

| Data | Memory required |
|---|---:|
| Current Pong simulation state | About 32 bytes |
| 16 × 16 RGB565 sprite | 512 bytes |
| 32 × 32 RGB565 sprite | 2 KB |
| 64 × 64 RGB565 drawing buffer | 8 KB |
| 240 × 16 RGB565 strip buffer | 7.5 KB |
| Full-screen monochrome buffer | 7 KB |
| Full-screen RGB565 buffer | **112.5 KB** |

A full-colour framebuffer remains impractical. Two full buffers for smooth page flipping are further out of reach.

However, sprites can stay in flash or the filesystem and be drawn using small buffers. A 16 × 16 sprite with a 16-colour palette needs **128 bytes of pixel indices**, plus its palette, rather than 512 bytes.

**Implication:** tile-based worlds, small sprites, animations and multiple levels are feasible. We should avoid loading entire worlds or large images into RAM.

#### Compute: our current 30 FPS is not the measured ceiling

The build currently configures the ESP8266 at **80 MHz**. The platform supports 160 MHz as another configuration, although the benefit would need benchmarking; it won’t double Wi-Fi or display throughput. [CPU frequency options](https://arduino-esp8266.readthedocs.io/en/latest/ideoptions.html#cpu-frequency)

Our renderer deliberately waits about **33 ms after drawing** before its next scheduled frame. Consequently, seeing 30 FPS does not mean the processor is saturated.

In previous tests, routine graphics updates took approximately **1–1.5 ms**, while full scene redraws were closer to **50 ms**. Our timing includes the work inside the renderer, including Pong simulation, but isn’t a complete CPU profiler.

There is room for more collision checks, enemies, scoring, menus and animation. The harder constraints are:

- How many pixels need repainting.
- Temporary memory and allocation behaviour.
- Long operations that delay networking and animation.
- Wi-Fi latency variation.

I would consider Snake, Breakout, Tetris, puzzle games, tile-based adventures and modest sprite-based action games reasonable targets. A scrolling platformer could be possible with careful rendering; I wouldn’t promise its frame rate before a prototype.

### 2. Offloading game logic to the phone

**Your primitives idea is a strong direction.** We can separate the system into:

```text
Phone/browser
  Game rules, physics, AI, levels, input, sound
           │
           │ Small scene updates over WebSocket
           ▼
GeekTV
  Asset cache, scene state, redraw scheduling, display driver
```

The phone would run JavaScript game code. GeekTV would understand a stable graphics protocol rather than contain a separate C++ implementation of every game.

That would let us add and modify games without rebuilding firmware, provided the graphics engine already supports the required features.

#### Prefer sprites and objects over individual drawing calls

We could begin with commands such as:

```text
fillRect(x, y, width, height, colour)
drawText(x, y, text)
drawSprite(assetId, x, y)
```

But sending one WebSocket message per drawing call would be wasteful and could expose half-finished frames.

I’d instead send a **batch describing a scene update**:

```json
{
  "frame": 123,
  "objects": [
    {"id": 1, "sprite": "player", "x": 40, "y": 120},
    {"id": 2, "sprite": "enemy", "x": 160, "y": 80}
  ]
}
```

The device would remember the previous positions, identify damaged areas, restore their backgrounds and draw the updated objects.

That background restoration matters. Our current Pong renderer simply paints black over old positions. It works for Pong’s black court, but would erase terrain in a richer game.

A small **retained scene with object IDs, sprites and tiles** would therefore be more useful than just exposing the drawing library remotely.

#### Bandwidth can remain small

Illustratively, a compact binary format using 12 bytes per object would need:

```text
20 updated objects × 12 bytes × 30 updates/sec
= 7,200 bytes/sec, plus framing
```

That is dramatically smaller than sending rendered images.

By comparison, full-screen RGB565 video at 30 FPS needs:

```text
240 × 240 × 2 × 30
= 3.46 MB/sec of raw pixel data
```

Those pixels must cross both Wi-Fi and the display bus. At the driver’s configured 40 MHz SPI clock, one full frame already takes a theoretical minimum of about **23 ms**, before software overhead.

**Offloading simulation is attractive. Streaming every pixel is much less attractive for fast games.** Compressed images remain useful for occasional backgrounds or slower experiences.

#### We need explicit handling of delayed frames

Our existing “keep only the latest position” rule works because a position is self-contained. Arbitrarily dropping drawing commands does not work:

- Dropping a “move right” event changes the outcome.
- Dropping a “delete sprite” leaves stale graphics.
- Dropping an asset upload breaks later frames.

The protocol should distinguish:

- **Reliable setup:** upload assets, create scenes, change levels.
- **Replaceable state:** latest object positions or complete snapshots.
- **Presentation acknowledgements:** which frame has actually been drawn.

A browser running simulation at 60 Hz could send scene updates at 20–30 Hz. The device would render complete updates at its own sustainable rate. Receiving a whole batch before drawing avoids partially received commands, although physical screen tearing remains possible without a framebuffer.

### 3. Does the HTML need to live on the device?

**No—but where it is served and where it executes are separate decisions.**

Even when GeekTV serves the HTML, the JavaScript executes on the phone. We can offload game logic immediately while still serving the page from GeekTV.

Our current page occupies only **14,040 bytes**. Compressing it produced **5,222 bytes**, so there’s an easy flash saving without introducing another host.

Options include:

| Approach | Advantages | Trade-offs |
|---|---|---|
| Embedded game page | Self-contained and simple | Page updates require firmware updates |
| Game files in LittleFS | Upload new games without recompiling | Needs file management and storage limits |
| Device page loading external game scripts | Small device shell; rapid game development | Requires the script host and trusting its code |
| Entire page hosted elsewhere | Flexible development and hosting | Connection, authentication and browser-origin issues |
| Local server acting as game host/bridge | Supports heavier engines and tooling | Mac/server must remain available |

A public HTTPS page connecting directly to our plain `ws://` device needs care: browsers restrict insecure connections from secure pages, and our existing ticket endpoint intentionally protects access across origins. That would need a proper pairing/connection design rather than removing the guards. [Browser mixed-content restrictions](https://developer.mozilla.org/en-US/docs/Web/Security/Defenses/Mixed_content)

For now, **serving uploaded game files from the device** offers a particularly good balance: the phone performs the computation, while the device remains portable and self-contained.

### 4. What I’d build next

I’d make a small **GeekTV graphics runtime**:

1. A games-focused firmware with Wi-Fi setup, OTA, WebSockets and the existing diagnostics.
2. A bounded scene containing rectangles, text, sprites and a tile background.
3. Asset upload/storage, with assets transferred once and referenced by ID.
4. Batched frame updates, dirty-region rendering and frame acknowledgements.
5. A JavaScript client library that handles connection, asset loading and backpressure.
6. A browser-driven version of Pong as the first comparison against our device-driven Pong.

The first prototype should measure **bytes per frame, render time, dropped/replaced frames, heap, and acknowledgement latency** at different object counts and redraw sizes.

That gives us a practical path to richer games: **the browser supplies the game; GeekTV supplies a predictable, reusable screen engine.** We can keep small standalone games on the device too, but we won’t need to spend firmware space implementing every new game’s rules.
