# Civilization III remaster: architecture

## Goal

Run Civilization III Complete (Conquests 1.22, GOG's release) natively on
Linux, macOS, Windows, iPadOS, and iOS, with a modern platform layer.
Arbitrary resolutions, live window resizing, HiDPI scaling, uncapped or
vsynced presentation, cross-platform LAN/Direct IP multiplayer, and a new
audio engine come from that layer. **Game logic matches the original**, gameplay bugs included, as far as the
game is concerned: what a player sees happen and what a save holds that the
game reads back, not the original's memory layout or unread bytes. Fixable
crash and memory-unsafety bugs (null dereferences, out-of-bounds accesses,
buffer overruns) are fixed cleanly and recorded in `docs/re/departures.md`.

## Native architecture

Both `Civ3Conquests.exe` and `jgl.dll` have been rewritten in portable C++20
(`civ3/` and `jgl/`) running directly on host memory, native function calls,
and the platform services in `platform/`:

```
 civ3/      native C++20 game logic, UI, engine, net, CRT, DCL (civ3::) ─┐
 jgl/       native C++20 graphics/window library (jgl::) ────────────────┼─> Civ3Remaster
 platform/  host services on SDL3, Symphonia, FFmpeg, ENet           ────┤
 src/       launcher, native startup, static constructor ordering ───────┘
```

Configuring and building `Civ3Remaster` require no original executable or
game files. At run time the game reads its art, rules, text, movies, and
sounds from the user's Civilization III Complete install (`CIV3_DIR` or
`--game-dir`; `docs/re/install.md`), including `Art/Terrain/FogOfWar.pcx`
for the fog-of-war graphics (#449).

### Historical reference tag (`recompiler-final`)

The rewrite was developed incrementally against a static x86-to-C++
recompiler, a 4 GiB guest machine (`runtime/`), a Win32 HLE (`hle/`), and a
CPU-level differential tester (`civ3-tester`). Once every function of both
binaries was rewritten and verified natively, that scaffolding was removed
(#440–#445). The last commit containing the guest machine, recompiler, HLE,
and differential tester is tagged **`recompiler-final`**. Original hex
addresses remain in source comments, `civ3/include/civ3/symbols.h`,
`jgl/include/jgl/symbols.h`, `civ3/state/code_identities.cpp`, and
`docs/re/` so any function or departure can still be cross-referenced
against `Civ3Conquests.exe`, `jgl.dll`, or a checkout of `recompiler-final`.

## Repository layout

| Path | What |
|---|---|
| `civ3/` | Rewritten game code (`game/`, `ui/`, `engine/`, `net/`, `crt/`, `dcl/`, `libs/`, `state/`), the game's classes and their support (`include/civ3/`), and headless C++ rule tests (`test/rules/`). |
| `jgl/` | Rewritten `jgl.dll` graphics, window, font, sprite, surface, and palette library (`include/jgl/`, `crt.cpp`, `start.cpp`, `test/`). |
| `platform/` | Host services on SDL3, SDL_GPU, Symphonia, FFmpeg, ENet, and egui. The Rust crates in `platform/` implement core runtime services, I/O, audio, networking, software rendering, windowing, and the debug overlay behind the C++ platform APIs. |
| `src/` | Launcher (`main.cpp`), native startup (`game_start.cpp` — initializes heaps, constructs static game objects in their original order, and enters WinMain), and platform entry manifests. |
| `tools/tester/crates/golden/` | `civ3-golden` (invoked via `tools/tests/tool.sh`): golden-master replay, committed hash verification (`golden verify`/`record`), save round-tripping (`golden roundtrip`), two-build comparison (`golden check`/`mp check`/`seeds`), the gate (`golden gate`), receipts, `savediff`, `savedebug`, `control`, and the heavy-work lock. |
| `tools/tests/` | Session scripts (`golden-sessions.txt`, `mp-sessions.txt`), committed expected hashes (`golden-hashes.txt`), unreached-function inventory (`unreached.txt`), coverage (`coverage.sh`), benchmarks (`bench.sh`), `json_ban`, `ui_ban`, `globals_check`, hooks/lock tests, containers (`container.sh`), and Boat (`boat.sh`). |
| `tools/hooks/` | Git hooks (`pre-commit`, `pre-merge-commit`, `pre-push`, `inputs-tree.sh`, `install.sh`) and agent harness hooks (`agent-bash.sh`). |
| `tools/ghidra/` | Headless Ghidra export scripts for reverse engineering. |
| `tools/gdb/` | gdb pretty-printers for the game's text, float, vtable, and word types. |
| `tools/extract-gog.sh` | Extracts GOG's offline installer (`innoextract`) into `game_gog/`. |
| `saves/` | Committed real saves used by golden sessions, `golden roundtrip`, and `rule_tests`. |
| `docs/` | Architecture, testing guide, subsystem docs (`presentation.md`, `audio.md`, `movies.md`, `opengl.md`), and `docs/re/` (`departures.md`, `install.md`). |
| `re/` (ignored) | Local Ghidra project and exports (never committed). |

Game implementations are grouped under `civ3/game/` by subsystem, including
AI, cities, combat, diplomacy, maps, players, saves, and units. Engine code
groups graphics, text, and windowing in their own directories. UI code and
vtable definitions live with the screens or controls they implement.
Platform implementations are grouped into audio, core services, I/O,
networking, video, and windowing under `platform/src/`.

## The rules' interface

The rules reach the interface through one boundary: the abstract class
`civ3::game::Interface` (`civ3/include/civ3/game/interface.h`), reached by
`civ3::game::the_interface()`. `civ3/ui/main/game_interface.cpp` implements
it once, and `civ3::ui::install_interface` installs it from
`initialize_game_process` (`src/game_start.cpp`), before any static
constructor or rule runs; the rule tests' runner goes through the same
start-up, so they use the real interface. A test may install its own with
`set_interface`.

- **Kinds of entry.** Queries (the screen player, whether a tile or unit is
  on screen, which screens are shown), requests that return an answer (a
  popup's choice, the next build, a diplomacy audience), and notifications
  (map messages, notices, progress steps, redraws, animations, the turn's
  and the game's lifecycle). Entries are named for what the rule wants, not
  for the interface function that does it.
- **Same calls, same order.** Each entry makes the calls the original makes
  at that point. A popup or screen still pumps events and can re-enter the
  rules before it returns; animations keep their passes and pacing.
- **Popups built in steps.** `civ3::game::Popup` is the rules' builder over
  an opaque `PopupForm` that only the interface sees: the game's shared
  popup, one of the rule's own (closed by its destructor or deleting
  destructor as the original chooses), or one of the interface's lasting
  ones. A rule's own popup gets zeroed storage of its own; where the
  original builds two popups in one frame slot, the rule keeps one
  `own_slot` popup and opens it again, over what the last one left.
  Every step goes to the interface when it is made; nothing is queued for
  the show.
- **The tutorial** is game state as far as the save's TUTR record goes
  (whether it runs and the lessons given); its lessons' popup and the city
  screen's pointers, which neither the save nor the value hash reads, are
  the interface's (`civ3/include/civ3/ui/tutorial_popup.h`).
- **The screen player** stays in the main screen object, the first word of
  its saved CNSL record; rules read and set it through the interface.
- **Screens are interface code.** Screens, forms, controls, animation
  frames, and interface art that the original's addresses put among the
  rules live in `civ3/ui/`; `civ3/game/` holds the rules.
- **The check.** ctest's `ui_ban` (`tools/tests/ui_ban.cpp`) follows every
  include from `civ3/game/` and `civ3/include/civ3/game/`, through any
  header, and fails on any chain that reaches `civ3/include/civ3/ui/`;
  `ui_ban_self` runs it over a tree of its own.

## State passed to the rules

Callers in the UI, engine, network and process startup pass `game_state`
when they enter rules that need it. Within the rules the same `GameState&`
follows the call, including through constructors, AI strategy dispatch and
the virtual save-record readers, writers and size calculations. The unit,
city and map classes retain their original fields.

The process owner is reached directly at three kinds of fixed-signature entry point.

- The lifetime registry calls the static objects' destroyers without arguments.
- The sound engine calls `button_hover_sound_play` and `unit_sound_event` through its callback slots.
- C++ calls `ScenarioBase::~ScenarioBase` and `biq::Flavors::~Flavors` without arguments. Both perform the original reset before member destruction.

The continent comparator gets its map from the original file-private
`landmass_sort_map`, set immediately before the synchronous CRT sort.
The election turn, turn-limit warning, espionage target, nuclear victims
and teleport coordinates live on `GameState` under their original symbols.
File-private audio, formatting, logging and lookup tables stay with their
consumers. The `globals_check` test reads the accessor names from the
owner header and checks the rules' sources and headers for global reads.

## Host platforms

`CMakeLists.txt` supports x86-64 and ARM64 hosts across Linux, macOS,
Windows, iPadOS, and iOS:

- **Linux (x86-64 and ARM64):** primary development and testing host (GCC
  and Clang; SDL_GPU Vulkan presentation; sanitizers including Clang MSan).
- **macOS (Apple silicon):** native Metal presentation via SDL_GPU, or
  self-contained `.app` bundle (`ninja -C build app`). Game data is bundled
  in `Contents/Resources/game` and player writes go to
  `~/Library/Application Support/Civ3Remaster` (`SDL_GetPrefPath`).
- **iOS and iPadOS:** `ios` presets (`./deploy-ios.sh`, `./run.sh --ios`).
  SDL's `main` runs UIKit on the main thread, whose 1 MiB stack is too small
  for the game, so `src/main.cpp` runs the game on its own larger stack;
  player data goes to the app's Documents folder. A simulator has no
  SDL_GPU device and falls back to `SDL_Renderer`.
- **Windows (ARM64, Visual Studio Clang + static vcpkg):** `CMakePresets.json`
  `windows` preset, Vulkan via SDL_GPU, Rust host threads and a Win32 named mutex
  (`platform/core/`), and a UTF-8 manifest
  (`src/win32/civ3remaster.manifest`).

Machine-independent verification (#457) confirmed that value hashes,
`--unset` save hashes, and output record files (`HighScores.cv3`,
`CampaignRecord.hof`) match identically across x86-64 GCC, x86-64 Clang,
ARM64 Linux, and macOS Apple silicon.

## Game classes

Game structures are ordinary C++ classes in `civ3/include/civ3/` and
`jgl/include/jgl/`. They keep the original's data members and use C++
inheritance and virtual methods for dispatch. Functions
that took the object first are member functions, pointers are C++ pointers,
and callbacks are function pointers of their slot's exact type. Integer
arithmetic wraps (`-fwrapv`). The classes keep what the original's object
mechanics decide:

- **Field listings:** each class lists its data members in declared order
  with `CIV3_FIELDS(...)` (`civ3/include/civ3/classes.h`), which the value
  hash (`civ3/state/value_hash.cpp`) and the saved-range checks walk. A
  listed member function stands for a field the compiler keeps (`vtable`)
  or a base that the original's layout has as a field.
- **Class identity:** a class with a vtable names its original vtable in
  `class_vtable()` (`CIV3_VTABLE(name)`, `JGL_VTABLE(name)`), and
  `vtable()` returns it as a `Vtable`, which hashes as the original
  vtable's address (`symbols.h`). An object has its class from the start
  of its constructor to the end of its destructor, at each level of its
  bases as C++ sets it, so nothing reads or calls through a class an
  object does not have (GCC's UBSan `vptr` check holds the sanitizer
  builds to it).
- **Slots with no function:** a pure virtual call ends the process
  (`vtable_purecall_trap`, `civ3/include/civ3/vtable_traps.h`), and so does
  a call of a slot whose function the port left out (`vtable_dropped_trap`).
  Where the original loads a slot before calls that change the object, a
  method chooses the function first and calls it later
  (`MapBase::capture_scenario_record`).
- **Construction:** the original's constructors and destructors are the
  classes' own. A constructor writes what the original's writes and leaves
  the rest unwritten on the zeroed heap; bases and members are constructed
  by C++ in the original's order (their declaration order) and destroyed in
  reverse, so a destructor keeps only its own work. Root classes have
  virtual destructors, and a deleting destructor (a vtable's slot 0) is
  `this->~X()` and the free (`DataIO::delete_object`).
- **Where objects live:** a heap object is made in its zeroed block with
  `block ? new (block) X : nullptr`, a `new[]` with `crt::new_array` and
  `crt::delete_array`, and an interface window the interface owns with
  `make_owned_window` / `WindowSlot` (`civ3/include/civ3/engine/form.h`).
  A frame local is a `ZeroFilled<X>` (`civ3/include/civ3/classes.h`),
  made where the original constructs it and ended by its scope, or a block
  where the original ends it early. A static is made with `new (&x) X` by
  its initialiser and ended by `std::destroy_at` in its atexit callback;
  a static array with `crt::construct_array` and `crt::destroy_array`.
- **Floats:** `Float<T>` (`civ3/include/civ3/float.h`) keeps a NaN with the
  sign the original's x87 code stores, so records hold the original's bits
  on ARM64 too.
- **Symbol identities:** `civ3/include/civ3/symbols.h`,
  `jgl/include/jgl/symbols.h`, and `civ3/state/code_identities.cpp` keep the
  original 32-bit addresses of globals, vtables, and the functions stored in
  callback fields, so value hashing produces stable, platform-independent
  identities. `Word` (`civ3/include/civ3/word.h`) remains only where a slot
  holds either an integer or a pointer.
- **Containers:** the MSVC 6 container copies (`IntVector`) remain where
  their layout or growth reaches a save or a hash; elsewhere the game uses
  standard library types.
- **Globals:** every writable global of the original is registered under
  its original address (`symbols.h`), which value hashing and pointer
  identities read, and has one declaration. A global one file uses is
  private to it: declared in that file's unnamed namespace. A global
  several files use is a member of one owner struct per layer, one object
  each: `GameState game_state` (`civ3/include/civ3/game/state.h`),
  `InterfaceState interface_state` (`ui/state.h`), `EngineState
  engine_state` (`engine/state.h`), `NetworkState network_state`
  (`net/state.h`) and `JglState jgl_state` (`jgl/include/jgl/state.h`).
  Members are named after their symbols; `CIV3_SHARED` registers each
  member and defines its accessor (`the_game()`). A field or element that
  the original names by its own address is a `CIV3_GLOBAL_PART`, with an
  accessor. The value-hash walk resolves the part through that accessor
  after startup has constructed its owner, so pointers into the part
  hash by its own address. Owner structs have no constructors: the objects are
  zero-filled, initial values (`_INIT`) are set by `bind_globals` once
  every global is registered, and `src/game_start.cpp` constructs the
  static objects in their original order. `bind_globals` fails on a
  second declaration of an address, and ctest's `globals_check` refuses a
  declaration outside these places. Host state with no original address
  (such as the installed interface) is an ordinary static.
- **Save serialization:** The save codec walks named fields in file order
  for city, unit, player, tile, and world records (`civ3/include/civ3/engine/dataio.h`,
  `saved_fields.h`), zeroing gaps on write and accepting truncated prefixes
  on read, matching the original `.SAV` format byte-for-byte. `CNSL` preserves
  the loaded timer vtable word as file data while constructing a live native
  vtable; `RPLE` stores its text in the trailing string and writes zero for
  the old pointer fragment.
- **Window events:** the game has one window (`platform/include/platform/window.h`).
  Its queue holds typed `platform::window::Event`s (keys, characters, mouse,
  paint, engine timer ticks, queued timers, display changes, closes) and
  delivers them in Windows' order: posted, then input, then painting, then
  queued timers, with mouse moves coalesced. A peek takes a `Filter` (a set of
  event types); the named filters are the original pumps' message ranges, and
  `pump_other` (`0x1003d4c0`) keeps its three ranges' order. The size and
  activation are given to the handler (jgl's window procedure) at once, as
  the original's sent messages were. Key, button, and cursor values are the
  virtual-key and cursor ids that game data holds (`platform/include/platform/input.h`).
- **Timers:** `platform::timer::start` keeps the original's two kinds,
  chosen by the engine (`civ3/engine/timer.cpp`) as the original chooses
  them: `queued` (the window's timer, the queue's lowest-priority event)
  and `threaded` (the multimedia timer, on its own thread; in deterministic
  mode run when the host's events are taken in). Their ticks come at
  different points of a pump, so they stay apart.

| Header (`civ3/include/civ3/`) | Purpose |
|---|---|
| `classes.h` | Field listings (`CIV3_FIELDS`) and `Vtable`. |
| `globals.h` | Mutable global declarations: private (`CIV3_GLOBAL`, `CIV3_GLOBAL_INIT`, `JGL_GLOBAL`, `JGL_GLOBAL_INIT`), owner-struct members (`CIV3_SHARED`, `CIV3_SHARED_INIT`, `JGL_SHARED`, `JGL_SHARED_INIT`), and parts of another global (`CIV3_GLOBAL_PART`). |
| `literals.h` | Original strings and numeric/table constants (`CIV3_STRING`, `CIV3_LITERAL`, `JGL_STRING`, `JGL_LITERAL`). |
| `exe_names.h`, `jgl_names.h` | Each binary's vtables by name (`CIV3_VTABLE`, `JGL_VTABLE`) and its global and literal macros. |
| `symbols.h` | Original addresses of globals, literals, vtables, and proven wait/round tokens. |
| `vtable_traps.h` | The traps of pure virtual calls and of slots with no function. |
| `x86.h` | The original's x86 arithmetic (`ftol`, `checked_div`, `checked_rem`, `alldiv`, `bit`, `wrapping_abs`) and callback identities. |
| `float.h` | `Float<T>`, a float or double as the game keeps it in memory. |
| `word.h` | `Word` (a slot holding either an integer or a pointer) and `pointer_bits` / `above_signed`. |
| `by_value.h` | `by_value<V>`, the callee's copy of an aggregate passed by value. |
| `host_pointers.h` | Conversions between game pointers and platform handles. |
| `inspect.h` | Named source objects and live allocations for the value-hash walk. |
| `scratch.h` | Owned temporary values for rule tests and host callers of game functions. |
| `diagnostic_sites.h` | Original instruction sites that the platform's diagnostics report. |
| `crt/format_arguments.h` | MSVC 6 runtime format arguments as 32-bit words. |

In gdb, `source tools/gdb/civ3_printers.py` prints text fields as text,
floats as stored, `Vtable`s as their original addresses, and `Word`s as
their bits.

### Text, records, and raw data

Every buffer has the type of what it holds:

- **Text** in the game's fixed `char[N]` fields, globals, and locals is
  `FixedString<N>` (`civ3/include/civ3/text.h`), a plain struct of `char[N]`
  that classes hold as the member type. Its copies mirror the C calls the
  original makes: `assign` (`strcpy`), `append` (`strcat`), `assign_n`
  (`strncpy`), `assign_padded` (`strncpy` of `N - 1` plus a trailing NUL),
  and `assign_capped` (`lstrcpynA`); `view()` stops at the first NUL or the
  field's end. A copy that does not fit ends the game (`platform::fatal`)
  instead of writing past the field. Where hand-edited files, settings, or
  long scenario names can legitimately exceed a buffer, `assign_truncated`
  and `append_truncated` keep as much text as fits and NUL-terminate so the
  game keeps playing. Where the original really overruns into state or a
  save, the site writes the spill into the named fields that follow, with a
  comment and its evidence, so it survives any change of layout; overruns
  past a frame or buffer that are not reproduced are recorded in
  `docs/re/departures.md`. Strings in buffers whose size the callee is not
  told use `civ3::cstr` (`view`, `copy`, `append`) on plain pointers.
- **Records** read at offsets are classes with `CIV3_FIELDS` (for example
  `RecordHeader` of a saved block, `civ3/include/civ3/engine/dataio.h`).
- **Raw data** (file contents, pixels, packets) is `std::span` of bytes or a
  `uint8_t*` walked as the original walks it, read and written a value at a
  time with `load<T>` and `store` (`civ3/include/civ3/raw.h`).
  `copy_forward` and `copy_dwords_forward` keep the file writers' order,
  in which a destination overlapping a later source word sees the earlier
  write.
- Untyped pointers (`void*`) remain only where the original is
  generic: the heap, `qsort`, the MSVC array iterators, deleting
  destructors, record readers and writers, and opaque callback contexts.

## C runtime, streams, dropped libraries, and exceptions

- **Host libc and thin compatibility wrappers:** Game code calls host libc
  for ordinary string, memory, math, and fixed-format operations
  (`civ3/include/civ3/crt/strings.h`, `scan.h`, `format.h`). Compatibility
  implementations live in `civ3/crt/` and `jgl/crt.cpp` only where the
  platform needs them or an MSVC 6 quirk affects game state or files:
  - heaps on the host allocator (`platform/heap.h`, zero-initialized on allocation);
  - `rand`/`srand` sequence (`civ3/crt/rand.cpp`) and `qsort` tie-breaking
    order (`civ3/crt/qsort.cpp`);
  - unbounded/runtime format strings (`civ3/crt/output.cpp`, used for
    `script.txt` battle logs, graph labels, network labels, remarks);
  - `_purecall` (ends the process via `platform::process::runtime_error`).
- **Streams and VFS:** The Rust crate in `platform/io/` presents the install
  as `C:\Civ3`, with case-insensitive lookup and CP1252-to-UTF-8 conversion.
  Audio resolves file paths through the Rust VFS directly. The C++ streams
  (`civ3/crt/streams.cpp` on `platform/stream.h`) wrap Rust files with
  Windows text-mode translation (CR LF ↔ LF and Ctrl-Z EOF) and per-stream
  locking. Linux prefix replay tracks the open descriptors across forks.
  Directory searches hold their entries, with times in nanoseconds since
  1970 until `_findfirst` turns them into 32-bit `time_t`. The same crate
  reads the game's INI files and the remaster's settings.
- **Static lifetimes:** `src/game_start.cpp` initializes the heap and runs
  static object constructors in their original order; host `std::atexit`
  (`platform/lifetime.h`) handles teardown.
- **Dropped libraries:** Intel's CPU-info library and the CD-drive
  minimal-install scan are left out (`civ3/game/win_main.cpp`,
  `civ3/game/install.cpp`). The GameSpy SDK is reduced to the lobby's peer
  calls (`civ3/libs/gamespy.cpp`), whose connect fails as it does without
  GameSpy's servers. The PKWARE DCL compressor (`crc32`, `implode`, `explode`) is rewritten in
  `civ3/dcl/`.
- **Exceptions:** The original executable catches no exception it throws.
  Throw sites call `platform::process::uncaught_throw`, which logs the type
  and message/value and terminates cleanly.

## Spins waited out

Where the original spins on the clock between ticks of a loop, game code may
wait instead (#58), strictly via `platform::timer::wait_until` with a proven
wait token (`civ3::spins::Proven`, currently `credits_run_tick` at
`0x004f8a96`, proved against the original CFG in `recompiler-final`):

```cpp
last = timeGetTime();
while (!done) {
	if (timeGetTime() - last > 50) { last = timeGetTime(); draw; drains; }
	else wait_until(spins::Proven::credits_run_tick, last + 51);
}
```

- Every original clock query and condition stays intact; the wait only runs
  on the spin branch and may wake early, after which the loop re-tests the
  original condition.
- In real time it sleeps until the due timestamp. In deterministic mode it
  advances the virtual clock by the exact query steps the original spin would
  have taken (`skip_queries_until_us` in `platform/core/src/clock.rs`), keeping sessions
  identical. `CIV3R_WAITS=spin` disables waiting and returns immediately.
- Loops that do work or count passes per round are not covered by this rule.

## Repeated rounds waited out

Where the original redraws a screen as fast as it can while nothing changes
(`victory_screen_show` at `0x005ce750`, `rank_view_show` at `0x00589610`, #60),
a loop may drop repeated identical rounds via one `platform::window::frame_wait`
call at the round's end with a proven round token (`civ3::rounds::Proven`,
proved against the original CFG in `recompiler-final`) and a still computed
from the draw's own clock comparisons (`remark_still`, `blink_still`):

- In real time (`platform/window/src/round_logic.rs`), `frame_wait` sleeps
  until the still's end, a host input event, a long press, or a timer callback whenever the
  previous round had the same token, read only `milliseconds()`/`ticks()`,
  ran no window/timer callback, left no pending input, and produced no side
  effects (audio, files, timers, movies). Active rounds pace to
  1/`UpdateRate`. `CIV3R_WAITS=spin` disables waiting.
- In deterministic mode it never sleeps or shifts the clock; instead it
  checks rounds that real time would drop by comparing hashes of game memory
  (every allocated heap block and the globals) and the screen, and the effect
  count (and trapping on any unexpected change). `CIV3R_ROUNDS_LOG=1`
  logs armed and checked rounds.

## The screen following the window

The original chooses its resolution once, as it starts. When the window's
pixel size, display scale or fullscreen state changes, the display marks a
new resolution as wanted (window pixels / `Scale`, at least 1024x768, an
explicit `GameWidth` or `GameHeight` kept, the width rounded down to even) and posts one display change
event to wake the game (`platform/include/platform/display.h`). The game takes it
only at three points where nothing open keeps the old size
(`civ3/ui/screens/screen_fit.cpp`, new code with no original address):

| Point | Conditions |
|---|---|
| Each round of the main menu's wait (`main_menu_choose`) | no modal window |
| Before each `pump_frame` of the person's turn (`main_screen_end_human_turn`, `0x004dfb90`) | no modal window, the main screen takes the input, the city screen is closed, the pump is not masked, the game is not quitting |
| Each round of the network game's loop (`net::run_game`) | as the person's turn |

Every other screen keeps the old size, with bars around it, until the game
is back at one of these points.

- **Principle:** after a resize, every screen is what a fresh start at that
  size shows (`window_resize_*` ctests). Layouts that look wrong at large sizes
  (#54) look wrong the same way.
- **Repeated:** what the start-up places by the screen's size is placed
  again by the original's own code: `popup_set_owner`, `map_renderer_init`,
  `main_gui_place_boxes`, `map_view_lay_out`, the line renderer's
  `opengl_init`, and the placing halves split out of `advisors_init`,
  `city_form_init` and `main_menu_choose`. jgl's screen surface is remade by
  `keep_mode` (`0x1003b810`) and the main screen's form by the host
  window's size event, as at startup. The command buttons are made again, as
  `units_control_toggle` makes them.
- **Resized or moved:** the other screen-sized forms (turn window, city
  screen, diplomacy screen, main interface) get the surface and area that
  `window_create` gives a new form. What the start-up placed around the
  screen's middle with code that also makes controls or loads art (the
  advisors' screens, the city screen's scroll bar, queue window, buttons
  and tips, the interface's other buttons) is moved by the change of that
  middle's corner. In a game, the map pixel in the screen's middle stays
  there, so a window dragged through many sizes does not move the map.
- **Not reproduced:** the map's unit and city animations depend on which
  tiles were shown and when, and the resize's own drawing takes game time,
  so after a resize on the map they show other frames than a fresh start
  would; the CRT `rand` they draw from goes on differently too.
- **Deterministic mode** ignores the host window. There the resolution
  changes only through the `resize <w> <h>` step, which applies whatever
  the settings (`GameWidth`/`GameHeight` pinned too), resizes the window
  where the settings leave its size to decide, and is recorded in
  `CIV3R_CONTROL_LOG` like any other step.

## Remembered path-search work

The path search (`TradeNet::set_unit_path` at `0x00580540`) prices every
step with `movement_cost` (`0x0057f360`), which asks
`Player::find_enemy_near` (`0x00449810`) about the step's destination (up
to 48 tiles each time) and recomputes per-unit, per-player, and per-tile
answers for every incoming and outgoing step (#63, #495). While it
explores, the search installs host-side memos (`civ3/include/civ3/game/enemy_scan.h`,
`players::EnemyScanMemo::Scope`, and `PathTileMemo` / `SearchContext` /
`FrontierIndex` in `civ3/game/map/path_search.cpp`):

- **Enemy scans:** a centre scanned before in the search returns its
  remembered word and `found`; a new one checks lazy 8×8 tile-block
  summaries once the search widens (skipping the 48-neighbour walk whenever
  no surrounding block holds a qualifying enemy on the centre's landmass)
  and otherwise walks its neighbours in the original's order, each tile's
  landmass and verdict asked once per search.
- **Per-search and per-tile path state:** unit and player invariants
  (abilities, class, attack/defence, max moves, moves left, tech/wonder
  flags, terrain masks) are read once per search; per-tile queries (holder,
  defenders, terrain, water, city, camp, territory, rivers, roads,
  railroads, barricades, movement cost, enemy scan, and AI defence/crowd
  terms) are remembered once per tile through `Tile`'s virtual methods.
  When `can_pass_between` runs with `transport == false`, land-to-water
  steps fail directly without invoking the read-only `select_transport`.
- **Frontier index:** a host-side bucket-tail index speeds up insertion
  into the sorted frontier linked list while producing the exact same
  list, extraction order, and `kept_steps` / `kept_frontier` bytes.
- It rests on a proof, recorded on the memos, that nothing between the
  guard's start and end writes what they read or draws a random number.
  The guard ends before the unit's path is written, and a scan under another
  player, flags, or reach starts the enemy memo afresh.
- Every step and scan still happens, in order, with the same results, so
  this is not a departure; only the work of answering it is shared.
- In real time the memos are trusted. In deterministic mode every
  remembered enemy scan, step cost, per-tile `set_unit_path` value, and
  frontier insertion point is also computed in full and compared (trapping
  on any difference), so all sessions check them. `CIV3R_SCAN_MEMO=off`
  disables the memos, `=check` checks them in real time, and `=on` trusts
  them in deterministic mode (for `tools/tests/bench.sh`).

## Display and presentation

- The game renders in software into 8- and 16-bit (RGB555) surfaces
  (`platform/include/platform/surface.h`), which stand for jgl's DIB
  sections and their DCs; `jgl` presents by copying the primary surface
  (`platform::surface::present`) to the virtual screen buffer
  (XRGB8888).
- The `civ3-render2d` crate owns the surfaces, fonts, and pens. A surface's
  allocation stays at one address until destruction so jgl can draw through
  its pixel pointer between platform calls. Headless presents queue RGB555
  spans until the display reads them. Text uses Windows metrics and TrueType
  hinting from skrifa. Zeno draws smooth glyphs and lines. Monochrome
  glyphs use pixel-center scan conversion with dropout control for thin
  strokes. The terrain decoder reads palette indices from the install using pcx.
- `civ3-window` manages the virtual display, SDL window, input, dialogs, and
  repeated-round waits behind the C++ platform APIs. It shares CMake’s SDL3
  target with audio and the overlay. The repeat check’s native hash helper
  can read unset game bytes without suppressing MSan on game reads.
- Presentation never stalls the game on vblank; instead, blitting to the
  window carries a modelled cost (1/60 s for the full window) because map
  animation loops count passes (`docs/presentation.md`, #427).
- Outside deterministic mode, empty back-to-back input polls wait up to 1 ms
  for host events (`pace_empty_poll`), keeping idle menus low-CPU.
- Details on SDL_GPU, filters, pacing, audio, movies, and OpenGL lines live
  in `docs/presentation.md`, `docs/audio.md`, `docs/movies.md`, and
  `docs/opengl.md`.

## Network sessions

Multiplayer runs over `platform/include/platform/net.h` from `civ3/net/layer.cpp`. The
C++ adapter in `platform/src/net/net_node.cpp` owns the game listener and a
Rust session. The CXX declarations in `platform/net/src/bridge.rs` define
the shared types and ownership at that boundary. The session releases its
state borrow before invoking a listener so game callbacks can query the
roster, send messages, leave, or stop the session synchronously.

- Hot seat and play-by-email run locally; LAN and Direct IP use ENet over
  UDP (reliable ordered channel for session links, UDP datagrams on ports
  from 2302 for LAN discovery and Direct IP queries) in a star topology
  around the host, with automatic host migration when the host leaves.
- The worker in `platform/net/src/transport.rs` owns a `rusty_enet` host
  and its peer handles. Its nonblocking UDP socket separates discovery
  datagrams from ENet traffic on the same port. Socket readiness, queued
  commands, and retransmission timers wake the worker. Owned arrivals cross
  to the game thread for `net::dispatch()` in the message pump.
- Session, wire, discovery, and transport code use safe Rust. The bridge
  declares the C++ callbacks as trusted. The ENet crate exposes a safe API
  over its translated implementation, which uses unsafe Rust.
- Each build embeds a protocol version and the source tree's inputs key
  (`cmake/BuildIdentity.cmake`, `tools/hooks/inputs-tree.sh`). Players on
  different platforms and CPUs play together as long as their build
  identities match; mismatched builds are refused with a clear message
  (overridable via `AllowUncomparedBuilds=1` in `[Network]` of
  `civ3remaster.ini` when no key was available at build time). Search
  datagrams carry the protocol version too, so machines of other versions
  ignore each other's searches.
- Player names and session names and passwords travel as the game's own
  bytes, unchanged.
- Every machine simulates the full game in lockstep from the host's seed.
  The only host-libm transcendentals (`std::sin` in Historical Ranking and
  `pow` in PNG gamma) do not affect game state.

## Testing aids

- `CIV3R_LOG=debug|trace` increases log verbosity.
- **Debug overlay** (`platform/include/platform/host/overlay.h`, egui;
  enabled by default, off in `CIV3_RELEASE` unless `-DCIV3_DEBUG_OVERLAY=ON`):
  toggle with the key left of `1` (`` ` `` or `§`) to see the presenter,
  screen updates, the game heap, the turn, game debug mode, and logs. The Rust presenters draw it over window frames. `shot`, F12, and
  `pshot` capture the game without it. The overlay keeps its layout in memory.
  `ctest -R '^overlay_rust$'` checks its input routing and log buffer.
- **Scripted input (`CIV3R_SCRIPT`):** semicolon-separated steps or
  `@<file>` (`civ3-autotest`), using 1024×768 game coordinates:
  `move`, `click`, `mouse down|up`, `wheel`, `touch`, `key`, `keydown`/`keyup`,
  `type`, `focus lost|gained`, `close`, `resize <w> <h>`, `wait <ms>`,
  `wait idle [timeout]`, `wait change [timeout]`, `wait stable [ms [timeout]]`,
  `shot <png>`, `pshot <png>`, `hash`, `state`, `dialog`, `net wait`, and
  `quit` (plus `cancel` over `CIV3R_CONTROL`).
- **Interactive control (`CIV3R_CONTROL=<socket>`):** accepts steps over a
  Unix socket via `tools/tests/tool.sh control -s <socket> -t <s> ...`,
  returning `ok` or `error` with game time, idle state, and cursor;
  `CIV3R_CONTROL_LOG=<file>` records a replayable script.
- **Headless / offscreen:** `SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy`
  and `CIV3R_HEADLESS=1` (skips presenter/GPU creation while still rendering
  to the software screen buffer for `hash` and `shot`; with no window to show
  them, presented 16-bit rows are converted only when something reads the
  screen).
- **Overlays:** `CIV3R_OVERLAY=<dir>` redirects all game writes out of the
  install; `CIV3R_OVERLAY_HIDE=<folder>,...` hides install folders (e.g.
  `Conquests/Saves`) from the session.
- **The game's own display mode (`CIV3R_GAME_DISPLAY=1`):** lets
  `conquests.ini`'s `KeepRes`, `Video Mode` and `Refresh` reach the game's
  startup logic instead of the remaster's answers (golden's `display=game`).
- **Deterministic mode (`CIV3R_DETERMINISTIC=1`):** virtual clock, main-thread
  timers, deterministic network step barriers (`CIV3R_NET_PORT`,
  `CIV3R_NET_LAN`, `CIV3R_NET_TIMEOUT_MS`, `CIV3R_NET_BUILD_KEY`), and
  reproducible `hash` output.
- **Value hash (`civ3/state/value_hash.cpp`):** hashes the game's semantic
  state by walking the game's classes (game, scenario, map, tiles, players, units,
  cities, trade network, replay log, CRT `rand`), skipping layout padding
  and known unset fields (`tools/tester/crates/golden/src/save.rs`). Each
  data-pointer field in the walk specifies an operation or an exclusion.
  Owned arrays, vectors, lists and replay text contribute their contents.
  References to live objects identify the object and original field offset.
  The battle participants, animation art and tile effects can outlive
  their targets and contribute only their presence. The kept path's unit
  identifies the exact live unit that could match the next path search.
  `CIV3R_VALUE_DUMP=<dir>` (or `VALUE_DUMP_DIR` in `golden`) writes a
  dump at each checkpoint. It labels presence, unresolved references, empty
  buffers and failed reads separately.
- **Watching sessions:** `CIV3R_WATCH=1` (or `tools/tests/tool.sh golden
  --watch[=<session>]`) replays deterministic sessions in real time with
  audio and a window.
- **Compiler coverage (`-DCIV3_COVERAGE=ON`):** enables Clang source-based
  coverage (`-fprofile-instr-generate -fcoverage-mapping`) or GCC
  `--coverage`, flushed cleanly in `platform/host/process.cpp` before `_Exit`.
  `tools/tests/coverage.sh [--mp] <build> <out>` runs sessions with
  `COVERAGE_DIR`, merges per-session `.profraw` files via `llvm-profdata`,
  and generates plain-text `llvm-cov report` summaries plus original-address
  correlation against `tools/tests/unreached.txt`.
- **Golden tool (`civ3-golden` via `tools/tests/tool.sh`):** drives
  single-player and multiplayer sessions (`golden`, `golden verify`,
  `golden record`, `golden roundtrip`, `golden check`, `golden mp`,
  `golden seeds`, `golden gate`), save diffing (`savediff [--unset]`), save
  debug-bit toggling (`savedebug`), and socket control (`control`).
- **Unit and rule tests (`ctest`):** platform tests (`vfs`, `platform_file`,
  `platform_stream`, `ini`, `net`, `heap`, `render2d_rust`,
  `version`, `version_deterministic`, `build_version`), window tests
  (`window_close_*`, `window_resize_*`), JGL tests (`jgl_keyed`,
  `jgl_exit_status`), text buffer tests (`civ3_text`, `civ3_text_overflow`),
  tooling and infrastructure checks (`json_ban`, `ui_ban`, `globals_check`
  and their `_self` tests, `heavy`, `hooks`, `slots`), and 16 headless C++
  rule-test groups (`rule_tests_*`, `civ3/test/rules/`).
