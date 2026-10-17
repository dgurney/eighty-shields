# Roadmap and design goals

## Goals

1. **Exact game logic.** Rules, AI, RNG, combat and saves behave exactly like the
   original Civilization III Complete (Conquests 1.22, Steam), including its
   bugs ("warts and all"). Saves are interchangeable with the original game.
2. **A new engine underneath.** This is where most of the work goes:
   - arbitrary resolutions, with optional HiDPI scaling;
   - Vulkan presentation (SDL_GPU) with configurable vsync and FPS cap, and no
     frame-rate limit by default;
   - windowed and fullscreen modes;
   - an audio engine that doesn't depend on DirectSound hardware acceleration.
3. **Drop-in install.** One executable placed next to `Civ3Conquests.exe` in the
   Steam "Civ3 Complete" install. No registry or other Windows-only machinery.
4. **Portable.** Linux first, with macOS (including Apple Silicon) kept possible:
   portable C++ only, SDL3 / SDL_GPU / miniaudio / FFmpeg / FreeType, and no
   assumptions about the host CPU (guest memory is accessed bytewise, and x87 is
   emulated with IEEE doubles).
5. **Use existing libraries** rather than reinventing them.
6. **Eventually, readable source code.** Later, once the engine is solid, turn the
   machine-translated game code into readable C++ (see below).

## Phases

| Phase | Content | State |
|---|---|---|
| 1 | Static recompiler; runtime; Win32 HLE; boots to the menu; loads saves; plays turns | done |
| 2 | Engine: Vulkan presenter, sound.dll replacement (miniaudio), Bink movies (FFmpeg), the game's OpenGL lines | in progress |
| 3 | Verification: instruction-level differential testing of the lifter against Unicorn; deterministic replay mode with golden-master game-state hashes | in progress |
| 4 | Polish: settings UI/hotkeys (fullscreen toggle, scaling), performance, robustness over long games, scenario and mod testing | |
| 5 | macOS port (Metal via SDL_GPU, Apple Silicon) | |
| 6 | Readable source: progressive decompilation | later |

## Open review items

Found by independent reviews and deliberately left for later. None affects the
game on any path the benchmark and test sessions exercise.

Differential tester (`tools/recomp/tests`):
- The known-difference list (`report.py`) classifies whole groups by name, and
  some entries (x87 constants, `fild m64`, rounding modes, "special values",
  transcendentals) hide real bugs: planted bugs there passed. Compare TOP, C2,
  tags and integer results exactly with a tolerance only on libm results, split
  NaN/inf/zero cases from exponent-range ones, give `fild` values above 2^53
  their own group, and classify each failing test on its own.
- Inconclusive and both-trapped states count as passes; count compared,
  failed and inconclusive states separately and fail tests that compared none.
- Entry-flag publishing at tail and conditional tail jumps, and flag returns
  through tail calls, have no tests.
- `blocks.pickle`/`funcs.pickle` are reused without a stamp; only function
  tests have a time limit; lifter warnings are collected but never read; the
  harness rebuilds objects only when `guest.h` changes, not other headers.

Recompiler (no instances in the current binaries, so latent):
- jgl's CRT `exp` helper (0x1005760e) pops its own return address for huge
  arguments; the lifted code then continues with esp 4 bytes too high. Make it
  a trap (the `pop` at 0x100575c0, or an esp check at the rets 0x100575e2 and
  0x100577ca).
- The switch-bound walk doesn't stop at join points (e.g. exe 0x00518b3f), and
  a tracked memory slot isn't invalidated by non-`mov` writes or base-register
  changes.
- A self-recursive `call` in a flag-entry function would publish stale flags;
  flags read after an indirect call are only a warning (make it an error).
- Text-like dwords rejected as entries are also left out of `code_pointers`,
  so the indirect-reach check for flag-entry functions can't see them.
- `fscale` and `fxtract` special values (infinities, NaN) differ from the x87.
- `trapcc` and "call to unknown target" traps are missing from the warnings
  files; a few guards and `.get` defaults in `cfg.py`/`lift.py` can't fire.

Platform layer:
- Each overlay test run leaves an empty lock file in `XDG_RUNTIME_DIR`.
- In an overlay, a deleted and recreated file takes the deleted install
  file's spelling.
- DeleteCriticalSection of a section another thread holds is fatal; Windows
  tolerates it if the section is never used again.

## Toward readable source (phase 6)

The recompiled code is correct but unreadable: one C++ function per original
function, written in terms of registers and guest memory. The plan to make it
readable is incremental and keeps the game working and verifiably identical at
every step, as OpenRCT2 did:

1. **Function-level overrides.** Every original function has a stable identity
   (`civ3_<address>`) and an entry in the dispatch table. The recompiler will
   accept a list of addresses implemented by hand. For those it emits no body, and
   a hand-written C++ function with the same ABI (`void civ3_XXXXXXXX(rc::Cpu&)`,
   arguments on the guest stack) takes its place, for both direct and indirect
   calls.
2. **Typed views of guest memory.** Game structures (cities, units, leaders, the
   BIC rules data, ...) get C++ declarations laid out exactly like the original, so
   readable code can work with `City*` instead of offsets. The community's
   reverse-engineering (C3X's `Civ3Conquests.h`, Antal1987's headers) can guide
   this, but it can't be copied verbatim (it has no licence).
3. **Verification of every replacement.** A replaced function must leave the game
   state bit-identical:
   - **deterministic replay:** `CIV3R_DETERMINISTIC=1` plus a scripted session over
     several turns of the benchmark save, comparing game-state hashes and the saved
     game with the recompiled baseline;
   - **function-level differential tests:** run the hand-written and recompiled
     versions on the same inputs, which works well for pure functions.
4. **Grow outwards.** Start with leaf utilities and data access, then subsystems
   (map, cities, combat, AI), keeping the recompiled code as the reference until
   nothing of it remains. At that point the game builds without the original exe's
   code, though it still needs the original data files.
