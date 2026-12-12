# Modular game firmware for GeekTV

Date: 12 December 2026  
Status: architecture proposal; no implementation or device changes made for this document  
Starting point: the SmallTV Ultra ESP8266, firmware `3.17.0-geektv-live5`, and the `geektv-live` branch of our smalltv-mod fork.

## Current product decision

After this exploration, the chosen near-term direction is **one games-only firmware containing all games**, rather than separate per-game images. `geektv_games` is the current default build and includes Debug and Pong. The modular boundaries discussed below remain useful design guidance; per-game releases are deferred. The rest of this document preserves the earlier proposal for reference.

## 1. Recommendation

Use **one repository containing a reusable firmware core and independently selectable game modules**. Build one complete firmware image per game. Keep games in separate directories with their own simulation, rendering, controls, assets and tests. Select the game at build time through a named PlatformIO environment.

The normal development action should be conceptually:

```sh
# Proposed targets; these do not exist yet.
pio run -d geektv -e pong-ultra
pio run -d geektv -e breakout-ultra
```

Both games can be edited in the same checkout. They share the current version of the core. Their build outputs and generated assets are separate. Changing games on the physical device means uploading the selected image through the shared OTA interface and rebooting.

Treat three choices as independent:

1. **Where code lives:** shared core and isolated game modules in one repository.
2. **Where game logic executes:** on the ESP8266, in the phone browser, or split between them.
3. **What a firmware contains:** one game, a small collection, or a generic graphics runtime.

A native Pong build and a browser-driven adventure build can use the same networking, graphics and update foundation without forcing their gameplay architectures to match.

The architecture should make the simple case small. A game should not need an ECS, scripting VM, generic physics engine, dynamic plugin loader or cloud service merely to draw a paddle.

## 2. What is shared, and what is replaced?

“Shared core” means **shared source code and contracts**, linked into every game image. It does not mean a separately installed operating system or an untouchable recovery partition.

```text
Source repository
  Common core ───┬── Pong module ─────────► complete Pong firmware
                 ├── Breakout module ─────► complete Breakout firmware
                 └── Adventure module ────► complete Adventure firmware

Device, after installing one image
  Boot support + networking + OTA + graphics + selected game
```

An OTA game switch replaces the application, including that image's compiled copy of the core. The filesystem is a separate concern. A saved core build on disk is a useful recovery artifact, but not an automatically bootable rescue environment on the device.

Consequences:

- A core bug fix must be incorporated into and rebuilt with each released game.
- An image that accidentally omits OTA can strand the normal wireless upgrade path.
- A faulty game can interfere with the core because both execute native code on the same processor.
- Filesystem/settings compatibility must be a deliberate cross-game contract.
- A larger game may use the space freed by excluding every other game, but still shares the approximately 1 MB application limit with its core.

This is feasible with the current toolchain: it already supports application OTA and a separate filesystem. It does not provide an ESP32-style application-slot selection and automatic trial-boot rollback system simply because spare flash exists. [ESP8266 OTA documentation](https://arduino-esp8266.readthedocs.io/en/stable/ota_updates/readme.html)

## 3. What we have today

Useful existing pieces:

- Hardware initialization and panel adaptations in `src/Gfx.cpp` and the board headers.
- Wi-Fi credentials, fallback setup AP and reconnect handling in `src/Net.cpp`.
- Settings, guarded web access, password support and firmware upload in `Settings.cpp` and `WebPortal.cpp`.
- Crash diagnostics and recovery behaviour in `main.cpp`.
- Ticket-authorized WebSocket transport, acknowledgements and pushed telemetry.
- An independently testable Pong simulation in `src/Pong.h`.
- Automatic HTML embedding through `tools/embed_live_ui.py`.

The temporary prototype also exposes the boundaries we should improve:

- `LiveDemo.cpp` owns both Debug and Pong, selected using a boolean and branches in the renderer.
- `WebPortal.cpp` knows game-specific fields such as x/y, game selection and restart.
- One HTML page contains the transport client, control pad, game selector and all UI behaviour.
- Background application features remain compiled in despite being unrelated to games.
- The current `DisplayMode` interface is aimed at the upstream app carousel, not a standalone game lifecycle.

This is an appropriate prototype, but adding every game as another conditional in those files would become the spaghetti design we want to avoid. The next step should establish module boundaries before adding several more games.

## 4. Resource evidence and its limits

From the live5 build and the earlier compile-only experiment:

| Resource | Current full build | Non-game features disabled |
|---|---:|---:|
| Application flash used | 980,967 bytes | 551,751 bytes |
| Application limit | 1,044,464 bytes | 1,044,464 bytes |
| Application space remaining | 63,497 bytes | 492,713 bytes |
| Static data RAM used | 48,184 bytes | 38,020 bytes |
| Build-reported RAM region | 81,920 bytes | 81,920 bytes |

The experimental build kept our two demos, existing settings and web plumbing, and disabled the ticker, usage meter, radar, rain, Home Assistant screens, themes and notifications. It compiled but was not flashed or validated as a standalone product. Its size is an estimate of a useful starting point, not a guaranteed size for a future extracted core.

The remaining RAM in a linker report is not all available game memory. Our earlier full-firmware runtime tests had roughly 18–21 KB free heap after networking and runtime initialization. A new core needs fresh heap and largest-contiguous-block measurements. The experiment saved about 10 KB of static data, but its runtime heap gain is not yet measured.

A dedicated native game could plausibly use hundreds of additional kilobytes for code and embedded assets after trimming unrelated features. Large assets can also live in the separate filesystem, with small buffers for drawing. It still cannot assume a full-colour 240 × 240 framebuffer fits: that requires 115,200 bytes for one buffer.

Do not use all available memory just because a linker permits it. Establish measured reserves for Wi-Fi, authenticated control connections, the OTA write buffer, JSON parsing, the stack and fragmentation. Stop the game and release its optional buffers before accepting a firmware update.

The executable limit is not the physical flash capacity: ESP8266 Arduino documents a main sketch limit of approximately 1 MB, with other space serving OTA and filesystem purposes. Shrinking the filesystem alone does not turn this into a 4 MB executable platform. [Flash configuration](https://arduino-esp8266.readthedocs.io/en/latest/ideoptions.html#flash-size)

## 5. Repository choices

| Approach | Benefits | Costs | Decision |
|---|---|---|---|
| One repository, game folders, separate targets | Atomic core/game changes; easy switching; shared tests | Core changes require a game build matrix | Recommended now |
| One branch per game | Initially familiar | Repeated cherry-picks, diverging cores, hard comparisons | Avoid as the permanent structure |
| Separate game repositories with a versioned core package | Independent ownership and release cadence | Dependency upgrades and local core development need more coordination | Useful later for external authors |
| Copied starter project per game | Easy first copy | Core fixes drift and must be repeated | Avoid |
| One firmware with all games | Instant menu selection | All code/assets share one image budget | Support for small collections, not a requirement |
| Native game binaries loaded as plugins | Potentially separate deployment | Complex loader, ABI, relocation, memory and recovery problems | Not a first-generation solution |

Games are products/modules, not Git branches. Use branches for work such as `feature/pong-spin` or `core/asset-cache`; merge completed work into the development branch. A branch changing core and Pong together is an ordinary atomic change. Use worktrees when genuinely separate experiments need independent checkouts, not as the only way to switch games.

Start inside the current fork so existing history and working recovery code remain accessible. Keep the upstream application build available during extraction. A proposed `geektv/` project directory separates the new application composition from the upstream `src/` tree. It can later be moved into a dedicated repository if upstream merges become more burden than benefit.

Do not prematurely maintain the same core independently in both trees: use a staged extraction, record provenance, and decide which implementation is authoritative. Broad upstream merges touching graphics/networking need intentional review once the architectures diverge.

## 6. Proposed directory structure

All paths here are proposed, relative to the firmware repository:

```text
geektv/
  platformio.ini                  # Small entry point for this application family
  config/
    board-ultra.ini               # CPU, pins/layout profile, pinned platform
    core.ini                      # Mandatory networking/OTA dependencies and flags
    games/*.ini                   # Per-game targets and declared dependencies
  src/
    main.cpp                      # Common application composition; not gameplay
  core/
    library.json
    include/geektv/
      Game.h
      GameContext.h
      Input.h
      Renderer.h
      Assets.h
      Storage.h
      Diagnostics.h
    src/
      Application.cpp
      Network.cpp
      HttpServer.cpp
      WebSocketTransport.cpp
      OtaService.cpp
      SettingsStore.cpp
      GameHost.cpp
  graphics/
    library.json
    include/geektv/graphics/
    src/                          # Primitives, sprites, dirty regions, optional tiles
  games/
    debug/
      game.json
      library.json
      src/DebugGame.h
      src/DebugGame.cpp
      web/controller.js
      tests/
    pong/
      game.json
      library.json
      src/PongGame.h
      src/PongGame.cpp             # Lifecycle and rendering adapter
      src/PongSimulation.h
      src/PongSimulation.cpp       # Rules/physics, no Arduino dependency
      web/controller.js
      assets/
      tests/
    breakout/
      ...
  web/
    shell/                        # Device connection, pairing, navigation and metrics
    sdk/                          # Common browser transport/input/graphics client
  tools/
    build_game.py
    prepare_assets.py
    package_release.py
    install_game.py
  tests/
    core/
    protocol/
    integration/
  examples/
    minimal-game/
```

Generated headers, packed assets and game binding files belong under an environment-specific build directory, not mixed into source folders. Packaged releases belong under ignored `dist/<game>/<version>/` directories. Source assets and manifests are tracked; large firmware artifacts go into releases rather than ordinary Git commits.

A separate graphics package is a boundary, not a demand to implement a huge graphics engine now. It could initially wrap the working primitives and add only what two real games need.

## 7. Build composition: exactly one selected game

Use a common application entry point and explicit per-game dependencies. A build's selected game must be determined at build time, rather than a runtime global registry that constructs every game.

PlatformIO supports environment inheritance, local library dependencies and additional configuration files. Those are sufficient building blocks for this structure. `extends` does not automatically merge list values: dependency lists, flags and extra scripts need deliberate interpolation. [Environment inheritance](https://docs.platformio.org/en/latest/projectconf/sections/env/options/advanced/extends.html), [additional configuration files](https://docs.platformio.org/en/stable/projectconf/sections/platformio/options/generic/extra_configs.html), [library dependencies](https://docs.platformio.org/en/latest/librarymanager/dependencies.html).

A target such as `pong-ultra` should compose:

1. The tested Ultra hardware/flash profile.
2. Mandatory core and transport libraries.
3. The Pong package and only its optional dependencies.
4. A generated game binding and generated web/asset bundle for that target.

The binding can include Pong's public adapter header and return its statically allocated game instance through the core interface. `GameHost` calls the interface; it does not contain `if (pong)`, `if (breakout)` branches. A generated binding per target is a small compilation convenience, not a dynamic plugin system.

Keep packages outside the common application's `src/` source tree, and explicitly select the game's local library dependency. Include the selected public header so library dependency discovery has an unambiguous entry point. Do not rely solely on dead-code elimination to exclude all other games: unwanted global constructors or include dependencies can still pull them in. Check the link map in CI for unexpected packages.

Prefer local symlinked library dependencies when iterating in the monorepo, so editing the core changes the next build without copying packages. Pin external library and platform versions. If games move to separate repositories, replace the local core path with a versioned Git/package dependency; do not make a release depend on a moving branch. [Local dependency support](https://docs.platformio.org/en/latest/librarymanager/dependencies.html)

Avoid modifying a global `SelectedGame.h` in the source tree. Parallel builds could overwrite it. Generated files need paths scoped to the target, and optional source generators must become normal, deterministic build steps.

The existing root project can retain `geektv_live` during migration. The new project must not accidentally compile upstream's entire `src/` alongside its own `main.cpp`.

## 8. Core responsibilities and boundaries

### Mandatory core

The core owns:

- Boot sequencing and device identity.
- Wi-Fi setup, saved networks, reconnect policy and address display.
- The HTTP settings and manual firmware-upload service.
- Authentication, origin checks, WebSocket ticket exchange and connection limits.
- Display initialization and backlight policy.
- The cooperative scheduler and game lifecycle.
- A reserved diagnostics route/page, independent of the game's page.
- Core settings schema, namespaced game storage and update preparation.
- Resource measurements and build/game identity reporting.

A game is not allowed to replace core networking callbacks, change flash layout, redefine update routes or format storage. Core route names are reserved. Optional game HTTP routes, if necessary, must use a registered namespace and the core's guards.

### Game responsibilities

A game owns its rules, scene transitions, animation, scores, levels, rendering decisions and game-specific input mapping. It may use a shared sprite/tile renderer or draw primitives directly through a bounded rendering API.

Its simulation should be testable without Wi-Fi or display hardware. Pong already demonstrates this separation. The adapter translates core input to simulation intent and simulation state to drawing operations.

A game receives a small context of services rather than the whole upstream `Settings` object. For example: render access, asset lookup, elapsed time, input, namespaced save data and diagnostics. Do not expose a giant service object that eventually becomes an unstructured bag of everything.

### Optional packages

Tile maps, sprite animation helpers, sound-event descriptions for the phone, collision helpers and procedural-level tools can be separate packages. Add shared abstractions after two games establish the common need. Their code/assets should only enter images that use them.

This avoids a core that grows to contain every game's mechanics in the name of reuse.

## 9. Lifecycle and scheduling contract

A small conceptual native-game contract is sufficient:

| Operation | Purpose |
|---|---|
| `begin(context)` | Initialize the selected game after core services are ready |
| `onInput(input)` | Apply validated player intent |
| `update(step)` | Advance simulation with a defined timestep |
| `render(renderer)` | Draw the current state or dirty regions |
| `pause(reason)` | Stop simulation for disconnect, setup, menu or update |
| `releaseResources()` | Release optional buffers before OTA or other heavy requests |
| `end()` | Clean up a running session |

Names and signatures are illustrative; this document does not add this API.

The host should run network service frequently, advance fixed-step simulation within a bounded catch-up budget, and render on a separate schedule. The current prototype advances physics inside render and renders immediately for input commands. That was useful for initial timing, but extra network traffic should not define a game's simulation cadence.

Long frame stalls should have an explicit policy: bounded catch-up, temporary slow motion, or resynchronization. Never run an unbounded update loop to catch up several seconds of game time while starving the network.

Use a small bounded input/state buffer. Replaceable absolute paddle positions can coalesce; discrete actions such as jump/start need sequence semantics so they are not silently dropped or replayed. A disconnect should clear held buttons and pause games whose controls require an active phone.

Input acknowledgements and presentation acknowledgements should be distinct once update/render are decoupled. Report the last input sequence incorporated into each rendered frame. Keep the distinction between software render completion and physical screen scanout.

Native C++ games are cooperative, not sandboxed. A game that loops forever, corrupts memory or dereferences an invalid pointer can still break the whole image. Interface discipline and tests reduce this risk; they do not create an operating-system isolation boundary.

## 10. Native, browser-driven and hybrid games

All three fit this module structure:

| Model | Device package | Browser package | Best fit |
|---|---|---|---|
| Native | Rules, simulation, rendering, assets | Controller and optional audio | Low-latency autonomous animation; compact games |
| Browser-driven | Bounded scene renderer and asset support | Rules, simulation, level loading, control UI | Fast iteration and larger game logic |
| Hybrid | Time-critical movement/rendering | High-level events, levels, menus or AI | Selected cases with a clear authority boundary |

Do not force a second game framework into the core just to unify every model. A native game implements the lifecycle. A browser-driven game can be a lifecycle adapter around the generic scene runtime. Both use common connection, pairing, settings and update services.

For hybrid games, explicitly name the authority for each state. If both phone and device independently decide collision or scoring, divergence becomes difficult to debug. Choose one simulation authority and treat the other side as input, prediction or presentation.

Browser game code should also be modular. Keep the shared connection SDK separate from the game's rules and controller views. The controller does not need to be a huge inline script simply because firmware eventually serves bundled HTML. Build small source modules into the selected game's embedded or filesystem bundle.

Serving HTML on-device still executes JavaScript on the phone. Hosting game scripts off-device is an independent packaging option. Fully external browser origins need a deliberate pairing/origin strategy because our current ticket exchange assumes the page is served by the device; HTTPS pages also face restrictions connecting to plain HTTP/WS endpoints. Keep the first implementation same-origin and local rather than solve external hosting before it is needed.

## 11. Assets and levels

Use a game manifest to declare identity, target board, execution model, core/API compatibility, asset version and build options. It should be build metadata, not a second hand-maintained dependency/configuration system. Generate release metadata from the same authoritative values.

Keep source artwork distinct from device representations:

```text
Source PNGs / sprite sheets / maps
              ↓ deterministic conversion
Palette-indexed sprites / RGB565 blocks / packed tile maps
              ↓ selected-game build
Embedded flash assets or versioned filesystem bundle
```

Asset conversion should check dimensions, palette size, transparency conventions and worst-case decode buffers. Preserve source files so artists do not have to edit C++ byte arrays. Palette/RLE decoding and strip drawing can save storage without needing full-frame RAM.

Two packaging choices should be supported deliberately:

**Embedded assets first:** firmware and assets are one immutable, self-contained update. This is easiest to switch reliably and is a good starting choice for dedicated games. The application-size limit includes those embedded assets.

**Filesystem assets when justified:** large maps, sprite sets or browser bundles can live outside the executable. Every game needs a versioned namespace, for example `/games/pong/assets/<bundle-id>/`. Validate the bundle before starting gameplay. Missing assets must lead to a usable core page with instructions, not a reboot loop.

Avoid automatic raw-filesystem flashing as the standard game switch. The current settings share LittleFS; replacing its image can erase Wi-Fi credentials and saves. Prefer file-level bundle uploads managed by the core. Application OTA alone does not install a matching asset bundle.

When enough filesystem space exists, upload to a staging directory, verify it, then change an active-bundle pointer. On low-space devices, reject the install or explicitly accept that asset rollback is unavailable. Two simultaneous bundles may not fit. Atomic rename of a pointer does not make an entire multi-file install magically transactional.

Do not write transient simulation or per-frame state to flash. Save progress at explicit checkpoints with a bounded write rate.

## 12. Settings compatibility across firmware switches

Use a shared settings schema for Wi-Fi, device name, authentication and brightness. Give each game its own save schema and namespace, separate from core settings and assets.

Existing root `/config.json` needs a migration strategy. Preserve or import its networking/authentication values before introducing a new representation. Keep the old image able to reconnect after a downgrade, or document the exact point where that compatibility changes. Parsing a newer config and then writing only known fields can silently delete settings needed by another image; namespacing and lossless preservation deserve tests.

Each game should retain only its own progress, so installing Breakout does not overwrite Pong scores. An incompatible save should be backed up or ignored with a clear message; it must not block network setup or the updater. Core migrations must be versioned and tested for both forward switching and supported downgrade paths.

The current `Settings.cpp` can format LittleFS after a mount failure. A new preservation-oriented core should review that behaviour: it must not treat a recoverable mount/layout mismatch as permission to erase all networks, game bundles and saves. Explicit recovery controls are preferable to an automatic format during ordinary game switching.

## 13. OTA switching and recovery

The simplest first release is **a user-uploaded, complete game image through the common System page**. No catalogue or automatic download system is required to prove the architecture.

A proposed release directory would contain:

```text
pong-1.0.0-ultra/
  firmware.bin
  manifest.json
  SHA256SUMS
  release-notes.md
  assets.zip             # Only if this release requires external assets
```

The manifest should identify hardware variant, flash-layout ID, game ID/version, core version, protocol/API versions, firmware size/hash, asset bundle and save-schema compatibility. A checksum detects accidental corruption; it is not proof of who published an image. If distribution later needs publisher authenticity, consider signed firmware with a deliberate key and recovery policy. Do not enable a signing requirement casually and then lose the only trusted key. [Signing support](https://arduino-esp8266.readthedocs.io/en/stable/ota_updates/readme.html#advanced-security-signed-updates)

A later package-aware installer can validate manifest compatibility before accepting a binary, but our current raw updater does not enforce that metadata. Compatibility checks must exist in the actual installer, not merely in a README or filename. A web tool may parse a package and stream the raw binary to the existing endpoint as an intermediate step.

Before flash writing, the core should stop game updates, release optional assets/buffers, indicate installation state, retain sufficient heap and perform the existing authentication/request checks. Reboot should show game identity and IP, then expose its controls and the core settings/update page.

Standardize the flash layout across this game family. Prefer file/asset management improvements over partition experiments. Avoid installing board-mismatched binaries. A generic ESP8266 magic-byte check is not sufficient hardware compatibility validation.

Keep these recovery claims honest:

- Known-good binaries stored on the Mac/GitHub are manual rollback sources.
- A small “maintenance” firmware can be useful, but must be installed like any other image.
- A working core can intentionally skip game startup after a detected crash or during a bounded maintenance window.
- A core page can remain functional when assets are absent or a game reports initialization failure.
- None of those guarantees survival of arbitrary memory corruption, every watchdog failure, early boot faults or lost Wi-Fi access.
- Standard ESP8266 sketch OTA should not be described as permanently keeping the previous playable game in a selectable slot.
- Serial recovery remains the fallback if the installed image cannot provide OTA.

Document and test which reset reasons enter recovery. The existing upstream exception-oriented mechanism is a starting point, not proof that every failure mode is covered. A future boot-attempt counter must account for flash wear and the possibility that its own storage writes fail.

## 14. Development workflow without game juggling

A developer should choose the game, not rearrange files or stash unrelated source changes merely to build it.

Proposed workflow:

1. Open the repository and work on `geektv/games/pong/`.
2. Run the native simulation tests, ideally without an ESP toolchain.
3. Build `pong-ultra`; the tool bundles only Pong's controller/assets.
4. Inspect the size report and package identity.
5. Upload through the device's existing updater and confirm its reported build ID.
6. Switch to `breakout-ultra` to work on Breakout without changing the branch.

Keep build caches and generated outputs per environment. Do not run competing builders against one environment simultaneously; use separate targets or worktrees for that case. Shared source files and shared generated asset paths must not be rewritten by different targets.

Browser-driven games can have a local preview using a simulated transport/display. A real-device development bridge can later serve or proxy the device API from a local page origin. That improves iteration without weakening production authentication. Keep preview stubs separate from actual pairing and device connections.

Hardware is a shared deployment resource: one physical device runs one image at a time. Show installed game/core/commit in both the device page and development tool. Keep an install history locally so the most recent known-good image is obvious. A developer can build several games simultaneously but should serialize updates to one device.

A sensible target list could be:

| Target | Contents |
|---|---|
| `debug-ultra` | Core, diagnostics and graphics/input test module |
| `pong-ultra` | Core and native Pong |
| `breakout-ultra` | Core, sprite support and native Breakout |
| `scene-ultra` | Core, retained scene renderer and browser-driven games |
| `arcade-ultra` | Optional small curated multi-game build |

These are proposed targets. Today the working target remains `geektv_live`.

## 15. Testing and releases

Core changes affect every game, even if the build under active development is Pong. The CI matrix should build all supported game targets, validate generated assets/manifests, check application size and report static RAM/IRAM changes. A linker map should confirm that a Pong build does not unexpectedly include Breakout or unrelated upstream features.

Tests should cover actual boundaries:

- Pure simulation: collisions, scoring, state transitions and fixed-step behaviour.
- Core host: game initialization failure, update/disconnect pause, cleanup and stable dispatch.
- Protocol: schema validation, sequence handling, bounds, authentication and reconnect.
- Storage: saves for two games coexisting, unknown fields, missing assets and interrupted bundle installation.
- Hardware: boot, AP setup, controls, heap under load, long sessions and manual OTA.
- Cross-game switching: Pong → Breakout → Pong with networking/authentication preserved.
- Upgrade/downgrade: known-good release to next release and back, within stated compatibility.
- Update while a memory-heavy game runs: release resources, install and reboot successfully.

Resource thresholds should be based on measured OTA/network requirements and worst-case game load. A static RAM threshold alone cannot detect runtime fragmentation. Capture free heap, largest block, frame timing and command latency during hardware tests.

Do not flash automatically on every commit. CI can build/test/package, while publishing a release and installing on hardware remain deliberate steps. The existing upstream workflow primarily targets its own main branch/tags and board variants; a new game matrix must be configured explicitly rather than assumed to run on our branch.

Preserve per-game version and core version independently in release metadata, plus the Git commit. During monorepo development all games use the checkout's core version; reproducible tags/commits let an older game release retain its exact core. Avoid multiple embedded core copies in one working tree just to give each game an independent pin.

## 16. How another person could build a game

Provide a minimal example game containing a manifest, adapter, tiny simulation, controller and host test. Its author should be able to copy that directory, rename its identity, add a target and build, without changing networking or OTA implementation.

A documented public game API should specify lifecycle, coordinate/colour conventions, asset formats, input semantics, allocation ownership and protocol compatibility. Use namespaced headers and stable types. Do not expose internal ESP8266 server classes as the default integration surface.

If external game repositories become useful, extract the same core as a versioned library and provide a project template that depends on a pinned core release. Local development can substitute a path dependency to the core checkout; releases use immutable versions/commits. A template should be small composition code, not copied core implementations.

Retain source and asset license notices for reused components. Our current fork starts from v3.17.0 and its included license; other libraries/artwork have their own terms. Record provenance while extracting modules. Future upstream license changes should be evaluated when importing those later versions, rather than assumed to apply retroactively or ignored.

## 17. Migration plan

### Phase A: modularize the existing two demos

Create a separate game application composition and extract a mandatory core from tested existing code. Give Debug and Pong separate adapters, rendering files, controller modules and tests. Preserve behaviour and existing OTA credentials. Prove that two dedicated images can switch between each other while keeping Wi-Fi and authentication.

Acceptance: build either game without source edits; neither adapter references the other; game changes do not require editing core dispatch; OTA/settings/recovery checks pass.

### Phase B: establish resource and asset contracts

Add size reports, namespaced saves, deterministic asset tools, generated per-target bundles and release manifests. Add a sprite-based game such as Breakout to test the boundaries with actual artwork and different game mechanics.

Acceptance: only selected-game assets are embedded; asset conversion is automatic; missing data cannot block the updater; shared code remains shared without expanding one giant game switch.

### Phase C: support larger external assets

Only if embedded assets become limiting, implement file-level asset bundles, validation, staging and storage cleanup. Define partial-install and downgrade behaviour before distributing multi-part releases.

Acceptance: interrupted installs leave either the prior valid bundle or a recoverable maintenance UI; settings and other game saves survive.

### Phase D: introduce browser-driven games

Implement the bounded scene renderer and browser SDK described in `game-runtime-exploration.md`. Port Pong as a comparison first, then build a game whose levels/logic benefit from the phone's resources.

Acceptance: gameplay modules can change without native firmware updates within an established graphics/protocol version; memory and timing remain bounded; stale frames and disconnects are handled explicitly.

### Phase E: optional distribution improvements

Add a game catalogue, package-aware installer or external SDK repositories once there are several real games and a reason to maintain them. Keep manual upload and explicit recovery available.

## 18. Decisions to make first

My suggested defaults are:

- **Repository:** one monorepo inside the current fork during extraction.
- **Build unit:** one selected game and mandatory shared core per image.
- **Primary hardware:** Ultra/ESP8266 first; no initial cross-board abstraction project.
- **Execution:** native first, browser-driven scene runtime as another module later.
- **Assets:** embedded initially, optional versioned filesystem bundles later.
- **Updates:** shared manual OTA, fixed flash layout, no presumed automatic rollback.
- **Development:** target selection, isolated outputs and pure host-side simulation tests.
- **Game API:** small lifecycle plus services; no universal engine before real reuse exists.
- **Web UI:** shared shell/transport SDK, separate game controllers and automatic bundles.
- **Release policy:** identify game, core, board, layout, assets and commit explicitly.

The key design test is simple: **could we add the third game by creating its module, assets, controller and target, without modifying the core's gameplay logic?** If the answer is no, the boundaries need work before adding a fourth game.

## References and related notes

This proposal is grounded in the local live5 source, current PlatformIO configuration, existing OTA/settings code, and earlier measured build sizes. Proposed directory names, APIs, targets and installation tools have not been implemented or benchmarked.

- [Game headroom and browser offloading exploration](game-runtime-exploration.md)
- [Current end-to-end implementation](how_it_works.md)
- [PlatformIO environment inheritance](https://docs.platformio.org/en/latest/projectconf/sections/env/options/advanced/extends.html)
- [PlatformIO extra configuration files](https://docs.platformio.org/en/stable/projectconf/sections/platformio/options/generic/extra_configs.html)
- [PlatformIO dependency management](https://docs.platformio.org/en/latest/librarymanager/dependencies.html)
- [PlatformIO source filtering](https://docs.platformio.org/en/stable/projectconf/sections/env/options/build/build_src_filter.html) — applies to project sources; it is not a universal exclusion rule for every library.
- [ESP8266 OTA](https://arduino-esp8266.readthedocs.io/en/stable/ota_updates/readme.html)
- [ESP8266 filesystem](https://arduino-esp8266.readthedocs.io/en/stable/filesystem.html)
