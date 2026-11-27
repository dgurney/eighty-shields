# Roadmap and design goals

## Goals

1. **Exact game logic.** Rules, AI, RNG, combat, and saves behave exactly
   like the original Civilization III Complete (Conquests 1.22, GOG's
   release), including its bugs ("warts and all"). Saves are interchangeable
   with the original game. Exact means as far as the game is concerned: what
   a player sees happen, and what a save holds that the game reads back.
   Online service integrations (GameSpy, DirectPlay) are platform code and
   are replaced (ENet LAN and Direct IP) without affecting game state or
   saves.
2. **A modern engine underneath:**
   - arbitrary resolutions, with optional HiDPI scaling;
   - Vulkan/Metal presentation (SDL_GPU) with configurable vsync and FPS cap,
     and no frame-rate limit by default;
   - windowed and fullscreen modes;
   - a modern audio engine (miniaudio) and Bink video decoding (FFmpeg).
3. **Drop-in install.** One executable pointed at (or placed next to) the
   GOG "Civ3 Complete" install, with no registry or Windows-only machinery.
   Configuring and building the executable require no game files.
4. **Portable.** Linux (x86-64 and ARM64), macOS (Apple silicon), Windows
   (ARM64; x86-64 untested), iPadOS, and iOS — portable C++20 on SDL3,
   SDL_GPU, miniaudio, FFmpeg, FreeType, and ENet.
5. **Use existing libraries** rather than reinventing them.
6. **Readable native source code.** All of `Civ3Conquests.exe` and `jgl.dll`
   rewritten into readable C++20 without a guest machine or recompiler.

## Phases

| Phase | Content | State |
|---|---|---|
| 1 | Static recompiler, guest runtime, Win32 HLE; boots to menu, loads saves, plays turns | done (archived at tag `recompiler-final`) |
| 2 | Modern engine: Vulkan/Metal presenter, miniaudio sound engine, FFmpeg Bink movies, OpenGL line rasterizer, ENet LAN/Direct IP multiplayer | done (ongoing polish) |
| 3 | Verification: CPU-level differential tester, deterministic replay, golden-master value hashes, rule tests, sanitizers, committed-expectations gate | done (differential tester archived at `recompiler-final`; `golden gate` active) |
| Rewrite | Rewrite 100% of `Civ3Conquests.exe` and `jgl.dll` into native C++20 and remove the guest machine, HLE, and recompiler (#440–#445) | done |
| 4 | Polish: settings UI/hotkeys, performance, robustness over long games, scenario and mod testing, native cleanup of legacy flat layouts | in progress |
| 5 | Multi-platform ports (macOS, iOS, iPadOS, Windows) | runs on Linux x86-64/ARM64, macOS Apple silicon, iOS/iPadOS, Windows ARM64; x86-64 macOS and x86-64 Windows untested |

## Completed rewrite history

The rewrite proceeded in five stages (tracked in #440–#445), keeping the game
working and verifiably identical to the original binary at every commit:

1. **Function-level overrides and typed views:** every function of
   `Civ3Conquests.exe` and `jgl.dll` was incrementally replaced in `civ3/`
   and `jgl/` and verified against the original instructions on the host CPU
   (`civ3-tester`) and by deterministic replay (`golden check`).
2. **Backing isolation (#442):** all guest-memory, register, and address
   mechanics were isolated behind `civ3/include/civ3/guest/`.
3. **Reference-free test suite (#444):** headless C++ rule tests
   (`civ3/test/rules/`), committed cross-platform session hashes
   (`tools/tests/golden-hashes.txt`), save round-tripping (`golden roundtrip`),
   and sanitizer builds (`golden gate`) replaced reliance on the original
   binary.
4. **Native backing (#443):** `civ3/include/civ3/guest/` switched to native
   host pointers, native calls, and host storage, verified against the
   guest-machine oracle build on `main`.
5. **Recompiler removal (#445):** the `rc::Cpu` parameter, stack depths,
   adapters, `runtime/`, `hle/`, the static recompiler, `overrides.toml`,
   and the differential tester were deleted. The final commit before removal
   is tagged `recompiler-final`, and original hex addresses and `docs/re/`
   remain in the repository for traceability.

## What comes next

- **Native cleanup:** simplify flat MSVC-style layouts, vtable plumbing, and
  legacy C-runtime patterns where doing so keeps game logic, value hashes,
  and `.SAV` compatibility untouched.
- **Settings UI and polish:** in-game settings controls, scenario/mod edge
  cases, long-game stability, and performance tuning.
- **Platform breadth:** verify x86-64 Windows and x86-64 macOS builds.
