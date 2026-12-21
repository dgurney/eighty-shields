# Architecture

## Goal

Run Civilization III Complete (Conquests 1.22) natively on Linux, macOS,
Windows, iPadOS, and iOS with a modern platform layer (arbitrary
resolutions, live resizing, HiDPI scaling, Vulkan/Metal presentation, ENet
multiplayer, and a software audio engine). The same game also runs in a
[browser](#webassembly) for single-player games.

**Game logic matches the original**, gameplay bugs included, in everything a
player observes or a `.SAV` file stores. Fixable crashes and memory-unsafety
bugs (null dereferences, out-of-bounds accesses, buffer overruns) are fixed
cleanly and recorded in `docs/departures.md`. Original hex addresses remain
in function comments and `civ3_base::symbols` for cross-referencing the
original binaries (`docs/re/install.md`).

## Workspace and crates

One Cargo workspace (`Cargo.toml`) builds all game crates (`crates/`),
platform crates (`platform/`), repo policy checks (`tools/checks/`), tests
of the built executable (`tools/game-runs/`), and the build's stamps
(`tools/stamp/`):

```
crates/        safe Rust game code (rules, UI, engine, JGL, app) ──┐
platform/      host services (SDL3, Symphonia, ENet, egui)         ┼─> EightyShields
tools/stamp    build commit hash and inputs key (civ3-stamp)      ─┘
```

### Game crates (`crates/`)

Stacked strictly bottom-up (no cycles):
`civ3-derive` ← `civ3-base` ← `civ3-jgl` ← `civ3-engine` ← `civ3-game` ←
`civ3-ui` ← `civ3-app` (run by `civ3-main`).

| Crate | Role |
|---|---|
| `civ3-derive` | `#[derive(Fields)]`: value-hash traversal, original 32-bit layouts, and `.SAV` field lists. |
| `civ3-base` | `FixedString`, `F32`/`F64`, x86 math helpers, raw byte access, `Arena`/`Handle`, value-hash core, original symbols/literals, MSVC 6 CRT pieces (`crt`), PKWARE DCL (`dcl`). |
| `civ3-jgl` | Graphics primitives, surfaces, sprites, palettes, fonts, and window event routing (originally `jgl.dll`). |
| `civ3-engine` | Engine layer below rules: surfaces, sprites, PCX/FLC decoders, line renderer, unit art, animation data, text pools, audio proxies, files/INI, timers, and arenas. |
| `civ3-game` | Game rules, `GameState`, BIQ/SAV serialization, multiplayer state, and the game value hash. Its `testing` feature provides the headless interface and rule-test harness. |
| `civ3-ui` | Window system, message pumps, text layout, controls, screens, advisors, map view, animator, popups, and network game layer (`net`). |
| `civ3-app` | CLI launcher (`main`), static initialization order (`game_start`), and `win_main`. |

Every crate under `crates/` starts with `#![forbid(unsafe_code)]`. `unsafe` is
confined to FFI bindings in `platform/`.

### Platform crates (`platform/`)

Platform crates keep no game state; game crates call them directly as needed.

| Crate | Role |
|---|---|
| `civ3-core` | Clocks, timers, spin waits, logging/fatal exit, single-instance lock, GUIDs, build stamps, repeated-round effect tracking. |
| `civ3-io` | Virtual file system over the install + overlay, Windows text-mode streams, INI files, `eightyshields.ini` settings, CP1252 helpers. |
| `civ3-render2d` | 8/16-bit software surfaces, skrifa/zeno text rendering with Windows metrics, antialiased line pens (`docs/opengl.md`), fog-of-war art, surface presentation with modelled blit cost. |
| `civ3-window` | SDL3 window, event queue, virtual display and GPU/renderer presenters (`docs/presentation.md`), input, clipboard, dialogs, queued timers, repeated-round waits. |
| `civ3-audio` | Software mixer, Symphonia decoding, AMB sequencer, and SDL3 audio stream (`docs/audio.md`). |
| `civ3-movie` | Bink 1 decoding (safe Rust, from specifications of `binkw32.dll`) and playback on SDL3 (`docs/movies.md`). |
| `civ3-net` | Cross-platform LAN / Direct IP multiplayer over ENet (`rusty_enet`). |
| `civ3-autotest` | Scripted input, interactive control socket, screenshots, hashes, and prefix replay. |
| `civ3-overlay` | Optional egui debug overlay. |
| `civ3-mcp-tools` | MCP tool definitions and instructions shared by the game and the stdio proxy. |
| `civ3-mcp` | Optional MCP server for agents: rmcp over HTTP on its own thread, whose calls the scripted session runs (`docs/mcp.md`). |
| `civ3-spirv` | Build-time SPIR-V for the Vulkan presenter and overlay shaders (`rspirv`). |
| `civ3-main` | Process `main`, stamp registration, and iOS 16 MiB stack trampoline. |

### Tooling (`tools/`)

- `tools/checks/` (`civ3-checks`): enforces repo invariants (`json_ban`, `statics`).
- `tools/game-runs/` (`civ3-game-runs`): tests that run the built
  `EightyShields` headlessly: launcher, window close, resize, Remaster
  Settings, and MCP server cases (`docs/testing.md`).
- `tools/mcp-proxy/` (`civ3-mcp-proxy`) serves the agent tools over stdio
  and connects to the game on each call (`docs/mcp.md`).
- [`tools/scenario-editor/`](../tools/scenario-editor/README.md) is a separate
  GPUI workspace. It owns the authored records, history, and BIQ writer.
  The preview uses the game's scenario reader and map generation routines.
- `tools/stamp/` (`civ3-stamp`): the build's stamps, and the inputs key of a
  source tree without git (`--inputs-key`).
- `tools/tester/crates/golden/` (`civ3-golden`, via `tools/tests/tool.sh`):
  golden replay, `golden gate`, save round-tripping, `savediff`, `savedebug`,
  `control`, and the heavy-work lock (`docs/testing.md`).
- `tools/slot/` (`civ3-slot`): the build/test concurrency slot pool that
  checkouts share: a library for the gate's tests, golden's games, and prefix
  replay's suffixes, and a launcher for any other command.
- `tools/hooks/`: git hooks (`pre-commit`, `pre-merge-commit`, `pre-push`,
  `inputs-tree.sh`) and agent hook (`agent-bash.sh`).
- `tools/gdb/civ3_printers.py`: gdb pretty-printers for `FixedString`,
  `F32`/`F64`, `Vtable`, and `Handle`.

## The build

Cargo builds everything with stable Rust: `cargo build --release --locked -p
civ3-main` makes `target/release/EightyShields`.

- `civ3-main` (`platform/main`) is the executable. Its build script gives the
  Windows executable its manifest (UTF-8 narrow strings) and an 8 MiB main
  thread stack, and on Linux exports the symbols (`-rdynamic`), so that a
  stripped executable's backtraces keep function names.
- SDL3 comes through `sdl3-sys`: from pkg-config (3.4 or newer) on Linux and
  macOS, built from source and linked statically on Windows and iOS, or on any
  host with `--features sdl3-from-source`.
- Profiles: `dev`, `release` (line tables), and `release-lto` (fat LTO, one
  codegen unit), the players' build with `--no-default-features`, which leaves
  out the debug overlay and the MCP server; `release-thin` (thin LTO) builds
  the same for `./run.sh --release` in about a third of the time. Every
  profile disables `overflow-checks` so integer arithmetic wraps identically
  in debug and release.
- `.cargo/config.toml` denies warnings (`build.warnings`) and sets the iOS
  deployment target (17.0). Coverage builds (`tools/tests/coverage.sh`) add
  `-Cinstrument-coverage` and `--cfg civ3_coverage`.
- Programs other than the game's executable, such as tests, default SDL to its
  offscreen video and dummy audio drivers (`civ3_core::process::interactive`),
  so `cargo test` stays off the desktop; `SDL_VIDEO_DRIVER` and
  `SDL_AUDIO_DRIVER` still decide.
- **Build stamps:** commit hash and source inputs key (compared by multiplayer
  peers) are taken by `civ3-main`'s build script with `civ3-stamp`
  (`tools/stamp`), which reads the tree with gix rather than git, and compiled
  only into `civ3-main`, so commits that touch nothing else recompile only that
  crate and relink. The script runs again only when what the stamps come from
  changes (the tree's inputs, HEAD and its branch, git's configuration). On
  Linux the stamps have a section of their own (`.civ3_stamp`), which the
  gate's reuse leaves out of the executable's key. The key equals
  `tools/hooks/inputs-tree.sh --worktree`'s: it applies git's configuration
  and attributes as git does, so line-ending and file-mode settings (as on
  Windows) leave a checkout's key as its commit's.
- **Reproducibility:** Cargo compiles the workspace with paths relative to its
  root, so the same sources build the same loaded code in every checkout.

## State, memory, and layers

### Owner states and arenas

Game crates hold no mutable global state (`civ3-checks` forbids interior-mutable
statics, `static mut`, and `thread_local!` outside tests). State lives in one
owner struct per layer:

- `GameState` (`civ3-game`)
- `EngineState` (`civ3-engine`, containing `JglState`)
- `InterfaceState` (`civ3-ui`, containing `NetworkState` as `ui.net`)

`civ3-app` owns all three and runs static initializers and exit destructors in
the original startup/shutdown order (`game_start`).

Heap objects (units, cities, tiles, citizens, windows, sprites, surfaces, etc.)
live in generational `Arena<T>` pools on their owner state and are referenced
via `Copy` handles (`Handle<T>`, aliased as `UnitRef`, `CityRef`, `WindowId`,
etc.). Freed slots are reused LIFO for deterministic handle reuse.

- **Deferred deletion:** `TrashArray` preserves exact slot layouts and free lists.
  Deleted objects are removed from their `TrashArray` and queued on
  `gs.deferred_deletions` while remaining readable in their arena until
  `deferred_deletions_flush`, preserving code that inspects a unit right after
  death.
- **Re-entrancy rule:** methods take state + handle (`City::base_growth(cx, city)`).
  Never hold an `&mut` borrow into an arena across any call that takes state or
  context — copy what you need, call, then re-fetch. Modal popups and message
  pumps routinely re-enter both UI handlers and game rules.
- **Host-only state:** caches or memos with no original counterpart (such as
  `GameState::path_tile_memos`) live on the relevant owner state and are
  skipped by value hashes and saves.

### Calling between layers

- **Rules (`civ3-game`)** take `cx: &mut Cx<'_>` (`{ gs, es, ui: &mut dyn Interface }`),
  or `&GameState`/`&mut GameState` when they need less.
- **Interface (`civ3-ui`)** takes `cx: &mut UiCx<'_>` (`{ gs, es, ui }`),
  lending `cx.rules()` to game rules.
- Upward calls cross crate boundaries through small traits:

| Trait | Defined in | Implemented by | Purpose |
|---|---|---|---|
| `Interface`, `Network` | `civ3-game` | `InterfaceState` (`civ3-ui`); `testing::Headless` (`civ3-game`) | Queries, popups, animations, turn/UI notifications, multiplayer senders |
| `DataIO` | `civ3-game` | Game record keys; `TheConsoleRecord`, `TheForeignRecord` (`civ3-ui`) | Virtual `.SAV` record serialization |
| `ArtPaths` | `civ3-engine` | `ScenarioPaths` (`civ3-game`) | Scenario-aware unit art INI resolution |
| `BufferOwner`, `TimerSink` | `civ3-engine` | `UiCx`, `EngineCalls` (`civ3-ui`); `Statics`/`NoSink` | Flushing timer ticks and resizing owning windows on surface changes |
| `EventSink` (`: civ3_window::Game`) | `civ3-jgl` | `UiCx` (`civ3-ui`) | Host window events, screen surface lifecycle, value/state hashes, overlay view |
| `EngineBuffer`, `PaletteHolder`, `Holders` | `civ3-jgl` | `civ3-engine` | Linking JGL objects back to engine wrappers |

### Window system and UI dispatch

Every window lives in `InterfaceState::windows` (`WindowId`), storing its
common `Window` base plus a boxed `Class` variant (`crates/ui/src/classes.rs`).
Virtual calls dispatch statically via `match` on `ClassId` in
`crates/ui/src/dispatch.rs`, calling associated functions on each class struct.
Nested modal loops (`Window::run_modal`) reborrow the same `UiCx` through the
message pump and `EventSink`.

Embedded child windows (`Embedded<T>`) and engine resources (`Held<T>`) are
allocated and freed automatically with their owning window.

## Compatibility invariants

### Arithmetic and CRT

- **Wrapping integers:** `overflow-checks = false` across all profiles; use
  plain `+`, `-`, `*`. Variable shifts mask counts via `civ3_base::x86::bit`.
- **Division:** zero divisors and `i32::MIN / -1` fault via `checked_div` /
  `checked_rem` (`divide_error`) where reachable.
- **Floats:** IEEE `f32`/`f64` with no FMA (`mul_add` forbidden). Stored fields
  use `F32`/`F64` to preserve x87 NaN sign bits on ARM64. WebAssembly can
  produce either sign and different payloads, so arithmetic NaNs are stored
  as the x87 indefinite. Float-to-int
  truncation uses `civ3_base::x86::ftol` (never `as`, which saturates).
- **CRT:** `civ3_base::crt` provides deterministic MSVC 6 `Rand` (owned per
  state, e.g. `es.rand`), `qsort` (matching tie order), `sprintf` formatting
  (used instead of Rust's `format!` so `%e`/`%g`/NaN output matches), and
  `dcl` PKWARE compression.

### Text

Game text is CP1252 bytes (`FixedString<N>` or `&[u8]`, never Rust `String` /
`&str`). Internal buffer overflows end the game (`fatal`); overflows from user
or edited file inputs truncate cleanly via `assign_truncated` /
`append_truncated`.

### Value hash and saves

`#[derive(Fields)]` (`civ3-derive`) generates three things from each struct's
field order:

1. **Original 32-bit layout (`OriginalLayout`):** MSVC x86 field offsets for
   pointer-offset hashing and save bounds.
2. **Semantic value hash (`Visit`):** walks game state (plus `interface_tail`
   for chat/replay/lobby state), hashing handles as canonical object keys
   (`unit[17]+0x1c`) and skipping padding or host-only fields (`#[hash(skip)]`).
   `CIV3R_VALUE_DUMP=<dir>` writes human-readable dumps at each `hash` step.
3. **Save records (`SavedFields` / `SaveBytes`):** `write_block`/`read_block`
   serialize `#[save(at = ...)]` fields in file order, matching original `.SAV`
   bytes while zeroing gaps.

### Overruns, indexes, and crashes

Crashes that real play reaches (games, saves and scenarios made by the game or
its editor, and messages from another copy of the game) are fixed cleanly.
States that only hand-crafted or corrupted files can hold are not supported: a
panic or the original's own crash (`civ3_base::x86::divide_error`) there is
fine. Every deliberate departure from original behaviour is recorded in
`docs/departures.md`.

## Runtime subsystems

### Loop pacing

- **Clock spins:** `civ3_core::timer::wait_until` sleeps until the due time in
  real time and advances the virtual clock in exact query steps in deterministic
  mode, gated by `civ3_base::symbols::spins::Proven`.
- **Idle redraw loops:** `civ3_window::frame_wait` (gated by
  `civ3_base::symbols::rounds::Proven`) sleeps out repeated identical frames in
  real time when no input, timer, or side effect (`civ3_core::rounds::effect`)
  occurred, and verifies state/screen invariance in deterministic mode.
- **Map animations:** iteration-counted loops are paced solely by the
  presenter's simulated blit cost (`1/60` s per full window;
  `docs/presentation.md`). `CIV3R_WAITS=spin` disables clock/round waits.

### Dynamic resolution

When the window size, display scale, or fullscreen state changes, `civ3-window`
records a target resolution (≥ 1024×768, even width). The game applies it via
`civ3_ui::screens::screen_fit` only at safe idle points — the main menu, the
human turn on the map with no modal/city screen open, and the MP game loop.
Other screens scale/letterbox until then. In deterministic mode, resolution
changes only via the `resize <w> <h>` script step.

### iPhone presentation

UIKit's device idiom selects the phone layout. Window size alone never
selects it. The game keeps its 1024×768 surfaces, input coordinates, and
blit costs. `civ3_window::phone` maps live rectangles of that framebuffer
to the display in points. Terrain can extend past the safe area. Buttons
and text stay within it.

`crates/ui/src/phone` lays out the active window and its touch targets
together. It takes labels, sprites, and values from that window and routes
actions back to its handlers. Native menus can run nested event loops,
so the phone layout releases its borrows before dispatch. `civ3-window`
composites the controls over the live views for presentation and captures.
They stay out of the game's surfaces, screen digest, and save data.

Only a screen that owns a phone layout can take focus. A portrait, a
production list, and a turn animation belong to their parent screens.
When a screen closes, the presenter keeps the last composition and stops
sampling its live rectangles. The incoming screen supplies its layout
and artwork together at the blit that covers those rectangles. Input and
timers can update the active layout while its artwork is current. Nested
dialogs keep the parent's backdrop, scroll position, and touch targets.

The map presents movement and combat on the game's normal animation
steps. A background repaint or an update to a unit's resting pose can
refresh an open map without bringing it in front of a report. City
labels, orders, and the camera follow the same completed map frame.

### Path-search memos

`PathManager::compute_path` installs host-side memos (`EnemyScanMemo`,
`PathTileMemo`, `FrontierIndex`) for the read-only exploration phase to avoid
redundant neighbour scans and tile queries. Results are bit-identical to the
unmemoized search and are cross-checked against full computation in
deterministic mode (`CIV3R_SCAN_MEMO=on|off|check`).

### Presentation, audio, movies, lines, and networking

- **Presentation:** software 16-bit surfaces presented through `SDL_GPU`
  (Vulkan/Metal, sharp bilinear scaling, non-blocking swapchain acquire) with
  `SDL_Renderer` fallback (`docs/presentation.md`).
- **Audio:** 44.1 kHz float software mixer, Symphonia WAV/MP3 decoding, AMB
  MIDI sequencer, and SDL3 playback (`docs/audio.md`).
- **Movies:** Bink 1 decoding by a Rust reimplementation with audio-driven
  clock (`docs/movies.md`).
- **Line drawing:** zeno antialiased software line pens replacing generic
  OpenGL 1.1 (`docs/opengl.md`).
- **Networking:** `civ3-net` uses ENet over UDP in a star topology with
  automatic host migration, LAN UDP broadcast discovery (ports from 2302),
  Direct IP queries, and a build-identity handshake (`AllowUncomparedBuilds=1`
  overrides when no build key exists). Lockstep simulation relies on
  cross-architecture determinism across x86-64 and ARM64.

## Host platforms

The clocks and timers require 64-bit atomics. The GPU presenter requires a
little-endian target because it uploads XRGB8888 words directly to a BGRA
texture. The iOS stack switch uses ARM64 assembly.

Tested on **x86-64** and **ARM64**: Linux (Vulkan), macOS Apple silicon
(Metal, optional `.app` bundle), Windows ARM64 (MSVC, static SDL3, Vulkan),
and iOS/iPadOS (Metal on device, `SDL_Renderer` on simulator, 16 MiB
game stack). Value hashes and saves match across x86-64 and ARM64. On a
new architecture, check the x87 NaN bits with `cargo test -p civ3-base`,
then verify the golden session hashes and save round-trips.

### WebAssembly

`tools/bundle-web.py` builds `civ3-main` for `wasm32-unknown-emscripten`
with stock SDL3 linked statically. The browser runs the game on one thread.
[JSPI](https://emscripten.org/docs/porting/asyncify.html) suspends the Wasm
stack during waits and asset fetches. Input and Web Audio can then run
without unwinding the game's nested modal loops. The event pump services
timers against the real clock. SDL opens audio on that thread and presents
through WebGL or its software renderer. The offline implementation of
`civ3-net` keeps UDP and network discovery out of the build.

The site uses only relative URLs. `assets.txt` lists each gzip pack followed
by the byte count and relative path of each file in order. The player
creates the directory tree under `/game` in
[MEMFS](https://emscripten.org/docs/api_reference/Filesystem-API.html)
so case-insensitive lookups, sizes, and scenario lists work immediately.
Before handing a file to a reader, the VFS asks the player to fetch its
pack if needed. Files in the same relative folder across the base game and
both expansions share packs of up to 2 MiB before compression. Unit folders
allow up to 4 MiB to keep each unit's animations and sounds together. Larger
files stand alone. Naming packs by content lets the browser reuse unchanged
downloads across builds.

The writable overlay at `/eighty-shields` uses IDBFS. The player restores
it before startup and enables automatic persistence. Where available, a
Web Lock keeps two tabs from writing the same origin's saves concurrently.

## Testing and debugging aids

- **Debug overlay (`civ3-overlay`):** toggle with `` ` `` / `§` (excluded from
  screenshots and left out of the players' build, `--no-default-features`).
- **MCP server (`civ3-mcp`):** agents' screenshots, input and reads of the
  game's state over the Model Context Protocol, on with `[MCP] Port` (7303
  by default, which deterministic runs ignore) or `CIV3R_MCP` (left out of
  the players' build; `docs/mcp.md`).
- **Environment variables:**
  - `CIV3R_LOG=trace|debug|info|warn|error`: log verbosity.
  - `CIV3R_DETERMINISTIC=1`: virtual clock, main-thread timers, reproducible
    `hash` output, movie skip, memo cross-checking.
  - `CIV3R_HEADLESS=1`: skip GPU presenter while keeping software screen buffer
    (pair with `SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy`). Programs
    other than the game's executable (tests) skip it anyway on the offscreen
    or dummy video driver.
  - `CIV3R_OVERLAY=<dir>`, `CIV3R_OVERLAY_HIDE=<paths>`: redirect writes out of
    the install and hide individual installed files or the contents of
    directories. Paths are comma-separated and relative to the install.
  - `CIV3R_SETTINGS=<file>`, `CIV3R_GAME_DISPLAY=1`: override settings path or
    let `conquests.ini` display settings pass through.
  - `CIV3R_SCRIPT="<steps>"` or `@<file>`: scripted input in 1024×768
    coordinates (`click`, `key`, `type`, `resize`, `wait idle|change|stable`,
    `shot`, `pshot`, `hash`, `state`, `dialog`, `net wait`, `quit`, etc.).
  - `CIV3R_PHONE_WINDOW=WxH` opens an interactive desktop preview of the
    phone interface. `CIV3R_PHONE=WxH[,left,top,right,bottom]` sets the
    phone layout in this preview or in deterministic offscreen tests.
    `touch` uses phone points in these runs.
    See [Phone controls](testing.md#phone-controls).
  - `CIV3R_CONTROL=<socket>`, `CIV3R_CONTROL_LOG=<file>`: interactive socket
    control via `tools/tests/tool.sh control` and replay recording (of MCP
    sessions too).
  - `CIV3R_MCP=<port>`: the MCP server at `http://127.0.0.1:<port>/mcp`.
  - `CIV3R_WATCH=1`: replay a deterministic session in real time with a window
    and audio.
  - `CIV3R_VALUE_DUMP=<dir>`, `CIV3R_CLOCK_TRACE=<file>`,
    `CIV3R_ROUNDS_LOG=1`, `CIV3R_SCAN_MEMO=on|off|check`: diagnostics.
