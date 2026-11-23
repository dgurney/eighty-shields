# Roadmap and design goals

## Goals

1. **Exact game logic.** Rules, AI, RNG, combat and saves behave exactly like the
   original Civilization III Complete (Conquests 1.22, GOG's release), including its
   bugs ("warts and all"). Saves are interchangeable with the original game.
   Exact means as far as the game is concerned: what a player sees happen, and
   what a save holds that the game reads back. The original's memory layout,
   frames and registers, and the bytes it leaves unset in memory and saves, are
   not part of the goal, and the finished program needn't reproduce them.
   The integration with online services (GameSpy, DirectPlay) is
   platform code, not game logic: the remaster may drop or replace it, as long
   as game state and saves stay the same.
2. **A new engine underneath.** This is where most of the work goes:
   - arbitrary resolutions, with optional HiDPI scaling;
   - Vulkan presentation (SDL_GPU) with configurable vsync and FPS cap, and no
     frame-rate limit by default;
   - windowed and fullscreen modes;
   - an audio engine that doesn't depend on DirectSound hardware acceleration.
3. **Drop-in install.** One executable placed next to `Civ3Conquests.exe` in the
   GOG "Civ3 Complete" install. No registry or other Windows-only machinery
   (the exe reads its folders from the registry; the HLE answers for it).
4. **Portable.** Linux first, with macOS (including Apple Silicon) kept possible:
   portable C++ only, SDL3 / SDL_GPU / miniaudio / FFmpeg / FreeType, and no
   assumptions about the host CPU (guest memory is accessed bytewise, and x87 is
   emulated with IEEE doubles).
5. **Use existing libraries** rather than reinventing them.
6. **Readable source code.** Turn the machine-translated game code into readable
   C++, one function at a time, alongside the engine work (see below).

## Phases

The engine work runs in phases:

| Phase | Content | State |
|---|---|---|
| 1 | Static recompiler; runtime; Win32 HLE; boots to the menu; loads saves; plays turns | done |
| 2 | Engine: Vulkan presenter, sound.dll replacement (miniaudio), Bink movies (FFmpeg), the game's OpenGL lines | in progress |
| 3 | Verification: instruction-level differential testing of the lifter against the original code run on the CPU; deterministic replay mode with golden-master game-state hashes | in progress |
| 4 | Polish: settings UI/hotkeys (fullscreen toggle, scaling), performance, robustness over long games, scenario and mod testing | |
| 5 | macOS port (Metal via SDL_GPU, Apple Silicon) | runs on Apple silicon, also as a self-contained app; x86-64 Macs untested |

The macOS port needs the engine of phase 2, and is easiest after the robustness
work of phase 4, so that problems seen on macOS are known not to be on Linux too.
It doesn't wait for readable source. The game's code is portable C++, and the
work of the port is in the platform layer, which is the same under recompiled
and hand-written game code: the HLE, presentation, audio and the build.

Readable source isn't a phase. It is a track of its own that runs alongside
phases 2 to 5 from now on, and is verified by the tools of phase 3.

## Toward readable source

The recompiled code is correct but unreadable: one C++ function per original
function, written in terms of registers and guest memory. The plan to make it
readable is incremental and keeps the game working and verifiably identical at
every step, as OpenRCT2 did:

1. **Function-level overrides** (done, `docs/ARCHITECTURE.md`, "Hand-written
   functions"). Every original function has a stable identity
   (`civ3_<address>`) and an entry in the dispatch table. The recompiler accepts
   a list of functions implemented by hand (`civ3/overrides.toml`, with each
   one's address). For those it emits no body (only a thunk
   under the address's name), and a
   hand-written C++ function with the same ABI (`void civ3_<name>(rc::Cpu&)`,
   arguments on the guest stack) takes its place, for both direct and indirect
   calls.
2. **Typed views of guest memory** (done, `docs/ARCHITECTURE.md`, "Typed views of
   game structures"). Game structures get C++ declarations laid out exactly like the
   original, so readable code works with `city.owner()` instead of offsets: the tiles,
   units, cities, players and every record of the scenario's rules are declared, with
   their constructors and saved records hand-written.
   The community's reverse-engineering (C3X's `Civ3Conquests.h`, Antal1987's headers)
   guided this, but it can't be copied verbatim (it has no licence). Generating the
   declarations from a schema is to follow (#61).
3. **Verification of every replacement.** A replaced function must leave the game
   state the same by value:
   - **deterministic replay:** `CIV3R_DETERMINISTIC=1` plus scripted sessions over
     an AI turn of the benchmark save and of a war of large stacks, comparing
     game-state hashes and the game's autosave with the recompiled baseline;
   - **function-level differential tests:** run the hand-written and recompiled
     versions on the same inputs, which works well for pure functions (the
     tester's `overrides` suite runs both against the original code under
     the reference, from the same states).

   The finished program is the original's game logic, not its memory, so
   the golden master checks by value (#103): a state hash from the typed
   views, and saves compared without the bytes the game never set
   (`docs/re/heap.md`). The memory hashes, which need the original's layout,
   are an aid. The switch came with #102, when hand-written code stopped
   keeping the bytes of the original's frames that later code reads without
   effect on the game (`docs/ARCHITECTURE.md`, "Hand-written functions").
4. **Grow outwards** (done). From leaf utilities and data access to subsystems
   (map, cities, combat, AI), with the recompiled code as the reference. The game
   builds without the original exe's code (#441), though it still needs the original
   data files; the tester and the build without overrides still run the recompiled
   originals as the reference, until #440 removes them. Functions that only talk
   to GameSpy or DirectPlay are rewritten without them (goal 1), with the
   behaviour of the original when those services are unreachable (GameSpy's
   servers are gone) as the reference. They leave different guest memory behind, so their check is the saved game, not the
   memory hashes.
5. **From transcription to readable code.** Each hand-written function has a level,
   `faithful`, `readable` or `native` (`docs/ARCHITECTURE.md`, "Levels of
   hand-written code"), and `recomp report` counts the functions and bytes
   at each level, by area, and lists the frontier of recompiled
   functions whose callees are all hand-written.

   An issue that rewrites part of the game holds every function it leaves
   behind (#330). A class's issue lists its constructor, destructors, static
   initialiser and `atexit` destructor by address, found from the code that
   installs its vtable, as the report's dominance leaves them in "shared" or
   "none". Each `recompiled = true` entry that a rewrite adds is named in an open
   issue or removed before the issue closes. An area's issue closes by setting
   its subsystem's `done = true` in `areas.toml`, which `recomp report --check`
   tests, or by pointing its `rest` at the open issues that hold what is left
   (`docs/ARCHITECTURE.md`, "Levels of hand-written code").

The C runtime is the exception to growing outwards. Most of it is plumbing
that a program without the original's code doesn't have (startup, exit and
runtime errors, exceptions, signals, the environment, locales), and where its
results do matter, a rewrite of its callers can mostly use the host's C
library, with the original's quirks only where game state or files depend on
them (`qsort`'s order of equal elements, `rand`, the formatting of numbers).
So a runtime function is hand-written only for a practical reason: the
platform needs it (the heap, the file system), or a hand-written caller needs
the original's behaviour where it cannot use the host's, directly or through
runtime functions hand-written for that reason. Where the platform needs one,
it adapts an existing library under the runtime's interface (TLSF for
allocation and the host C library for streams): the streams are the host's
buffered files, with Windows' text mode that the game's files are written for
(`docs/ARCHITECTURE.md`, "The C runtime's streams"). How often the game runs
a function is no reason: every hand-written copy is code to test and keep. The
game's build has no recompiled runtime, so the rest is the host's C library,
through a thin wrapper (`civ3/include/civ3/crt/`) where an MSVC 6 quirk reaches
game state or files.
