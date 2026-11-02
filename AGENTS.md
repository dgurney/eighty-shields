# Civ3 remaster: notes for working on this repo

Read `docs/ARCHITECTURE.md` first, then `docs/ROADMAP.md`. Reverse-engineering
specs are in `docs/re/` (`jgl.md`, `sound.md`, `exe-os.md`, `gog.md`, `rand.md`,
`multiplayer.md`, `crt.md`, `map.md`, `bic.md`, `saves.md`, `players.md`, `units.md`, `cities.md`,
`engine.md`, `dcl.md`, `stack.md`, `heap.md`, `combat.md`, `debug.md`,
`diplomacy.md`, `espionage.md`, `interface.md`); subsystem docs are in `docs/*.md`.
Bugs and review findings are tracked as GitHub issues (`gh issue list`), not in
the docs.

## Ground rules
- Game logic must stay exactly the original's: the same rules, AI decisions,
  random draws, combat results and saves, bugs included. Never "fix" game
  behaviour in the HLE, the recompiler or hand-written code, not even an obvious
  bug (the broken scientific golden age, `docs/re/players.md`, "The scientific
  age"; the AI's poor handling of armies); only the platform layer is new. Integration with Steam, GameSpy and DirectPlay is
  platform code (see the roadmap's first goal).
- "Exactly the original's" is about the game, not its memory. The goal is a clean,
  modern codebase that plays the same game. The original's memory layout, stack
  frames, registers, padding, and the leftover bytes it writes to memory and saves
  without ever setting them, are not part of that goal. Don't write code to
  reproduce bytes that nothing reads to make a decision. When a check differs only
  in such bytes, show that they change neither the course of a game nor a save
  loaded again (the stack and heap audits' poison runs, `docs/re/stack.md`,
  `docs/re/heap.md`), then make the check ignore them. If keeping something of the
  original makes rewritten code more complicated, first find out whether the game
  reads it. The original's layout stays only where recompiled code still reads it
  (the typed views, the heap, a local whose address is passed on). That's a
  constraint of the transition, not a goal. The golden master's verdict is the
  value hashes and the saves without their unset bytes; the memory hashes are a
  debugging aid (`docs/ARCHITECTURE.md`, "What a hand-written function keeps").
- The two releases are the same game. Where their code differs only in how
  each build's compiler arranged it (the order of calls, what it inlined, a
  value read once or twice, a frame's layout), don't match it per release.
  Hand-written function bodies never test the release: `release_is_gog` is
  `civ3::detail`'s, for `off()` alone. The differences live in the typed
  views' layouts (`civ3/include/civ3/game/`, `off()`) and in
  `civ3/overrides.toml`, which gives each function and global the releases
  that have it; a body uses one value for both (the shallower frame, the
  value no caller reads). The `release_branches` test
  (`tools/tests/releases.py`) enforces it, with a short reviewed list of
  exceptions, each with its reason (an unset slot the original reads, a
  runtime that differs); shrink the list, don't grow it. If a check flags a
  difference that changes nothing the game reads, show that, then make the
  check accept it.
- Generated code (`build/gen/`) is derived from the user's game files: never
  commit it. The same goes for anything copied from the game install, `re/`
  (Ghidra project, exports) and `re/thirdparty/` (C3X has no licence: read, don't copy).
- Use existing libraries (SDL3, miniaudio, FFmpeg, FreeType, TLSF) rather
  than reimplementing them.
- Don't hand-write C runtime functions without a practical reason: the
  platform needs one, or a hand-written caller does. The goal is to rewrite
  the whole program, and the rewritten callers will mostly use the host's C
  library, with the original's quirks only where game state or files depend
  on them (`qsort`'s order, `rand`, number formatting). Most of the runtime
  is plumbing a native program won't have, and its recompiled code is exact
  already (`docs/ROADMAP.md`, "Toward readable source").

## Build and run
```sh
uv sync --project tools --frozen   # the recompiler's Python environment (add --extra test for its tests)
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCIV3_DIR=$PWD/game_steam
ninja -C build
CIV3_DIR=$PWD/game_steam ./build/Civ3Remaster
```
`./run.sh [--steam|--gog] [args]` does all of this in one step. `game_steam` is a
local symlink to the Steam install and `game_gog` GOG's installer extracted by
`tools/extract-gog.sh` (both ignored by git); `run.sh` builds GOG in `build-gog`.
On macOS (Apple silicon) the dependencies come from Homebrew (README), and
`run.sh --gog` works the same; mind its 103-byte Unix socket paths for
`CIV3R_CONTROL` (a relative path avoids the limit).
On Windows, from a Developer PowerShell for VS: `cmake --preset windows
-DCIV3_DIR=<install>` and `cmake --build --preset windows` (README, "Windows");
`.\run.ps1 [--steam|--gog]` does that from any PowerShell, with
`game_steam`/`game_gog` as junctions.
On a Mac with Xcode, `./run.sh --ipad` builds the iPadOS app (`ipad` preset,
`build-ipad`), installs it on the connected iPad and runs it with its output
here; `--ipad-sim` uses the simulator, and `./deploy-ipad.sh` only builds
and installs (README, "iPad").
The two releases are different builds with different addresses (`docs/re/gog.md`):
a build is for the release of its `CIV3_DIR`, and platform code must work for
both. Configure reruns the recompiler when `tools/recomp/*.py`, its metadata or
the input binaries change.
Check that a change compiles with both GCC and Clang (where the system has GCC):
configure a second build with `-DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++`.

## Testing

- Before anything else, check: are running the tests actually needed? Can the change be verified without a lengthy test cycle?
- Headless: `SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy`.
- The tester (`tools/recomp/tests`): work with `--filter` runs of the tests your change
  touches. Run the whole suite once, at the end, and only when the change needs it: the
  machine runs one whole-suite run at a time, a filter that picks over a quarter of the
  overrides tests counting as one (a second waits), and a run estimated at over 20
  minutes stops unless given `--long`. A change to `driver.cpp` discards every kept
  Unicorn result, so every state runs anew: land it on its own. Don't end a turn while a
  run you need is still going.
- A new or changed overrides test must make states the game makes (the tester's README,
  "Reachable states"; #284): its groups pass a filtered run with `--fill-check
  --coverage-floor --ranges=report`, with no state that fails the fill check, no function
  under the coverage floor that `coverage.EXCEPTIONS` doesn't list with its reason, and no
  range finding of a kind (null, number or pointer where real games had another).
- Work split across agents: at most three at once that run tests; they use filtered runs,
  and whoever merges their work runs the whole suite on the merge.
- The test scripts (`golden.sh`, `stack-audit.sh` and those that run them) start
  their sessions through `tools/tests/slots.sh`, which runs at most `CIV3R_JOBS`
  (default: the CPU count) games at once across every script on the machine. The
  tester's drivers and compiles take the same slots (`tools/recomp/tests/slots.py`),
  so a tester run beside another, or beside `golden-check.sh`, shares the CPUs
  rather than each taking all of them.
- Always set `CIV3R_OVERLAY=<scratch dir>` for test runs, so the install is never
  written. Don't run two instances without separate overlays: the game deletes and
  recreates files in its folder at startup.
- A save being troubleshot **must** be committed to `saves/` (with a line in its
  README) before investigating it. The player's copy gets overwritten by the next
  save, and without the exact save an investigation can't be repeated or checked.
- Scripted input and screenshots: `CIV3R_SCRIPT="2000 click 287 425; 5000 shot /tmp/x.png; 6000 quit"`
  (1024x768 screen coordinates in offscreen mode). To load the benchmark save, copy
  `saves/benchmark_civ3complete.SAV` (test saves are in `saves/`, see its README) to
  `<overlay>/Conquests/Saves/Bench/bench.SAV`, write
  `<overlay>/Conquests/conquests.ini` as `[Conquests]` and
  `Latest Save=C:\Civ3\Conquests\Saves\Bench\bench` (CRLF line ends), and use
  `2000 click 287 425;2500 click 287 425;4500 click 622 557;9000 click 726 232`.
  The Load dialog opens on that folder with the save selected (as in `tools/tests/golden.sh`).
- Driving the game interactively (`docs/ARCHITECTURE.md`, "Testing aids"): start it in
  the background with `CIV3R_DETERMINISTIC=1 CIV3R_CONTROL=<scratch>/ctl
  CIV3R_CONTROL_LOG=<scratch>/session.txt`, then send steps with
  `tools/control.py -s <scratch>/ctl -t 300 'click 287 425' 'wait idle' 'shot <scratch>/a.png'`
  and look at the screenshot before choosing the next steps. Untimed steps, waits instead
  of guessed delays: the same save loads with `wait idle; click 287 425; wait idle;
  click 287 425; wait idle; click 622 557; wait idle; click 726 232; wait idle`, and
  `key RETURN; wait idle` ends a turn and returns at the next screen that wants input.
  The game stops between steps, so take your time; a wait that runs past `-t` is
  cancelled and the game's state printed (then `shot` to see why). An animated screen
  can ignore clicks until its animation is over (`wait 10000` first on the end-of-game
  Historical Ranking). Replay the session with
  `CIV3R_SCRIPT=@<scratch>/session.txt`; end it with `quit`.
- Determinism and golden master: `CIV3R_DETERMINISTIC=1` plus the `hash` script
  command; `tools/tests/golden.sh` (compare against a baseline from the same machine
  and release), which also hashes each session's autosave; keep the saves with its
  second argument and compare them with `tools/tests/savediff.py`.
- Coverage of the golden master: `tools/tests/coverage.sh <build> <out>` on a
  `-DCIV3_COVERAGE=ON` build lists what its sessions run, and the hand-written
  functions they don't reach.
- The shadow check: `tools/tests/shadow.sh <build> <out> <function>,...` on a
  `-DCIV3_SHADOW=ON` build runs each named hand-written function beside its
  original at every call in the golden master's sessions and compares what
  they leave (docs/ARCHITECTURE.md, "Testing aids"). Use it for the functions
  whose tester worlds are hard to make (those high in the call graph), beside
  the `overrides` suite.
- Recompiler instruction tests: `tools/recomp/tests/` (differential against Unicorn;
  `--game ../game_gog` for GOG).

## Conventions
- C++20, tabs, comments explain why (not what), no placeholder TODOs.
- HLE APIs: `HLE_API("dll", Name, nargs) { ... A(i) ...; return eax; }` in
  `hle/src/<area>.cpp`. Guest memory through `hle::rd32/wr32`, `rc::gptr`.
- Game structures in hand-written code are typed views (`civ3/include/civ3/view.h`,
  `docs/ARCHITECTURE.md`): a `Layout` struct with offset `static_assert`s and a view with a
  `CIV3_FIELD` per field, in `civ3/include/civ3/game/`; never `auto` from a field. An
  offset, size or text label that differs between the releases is an `off()` there, never
  in a `.cpp` (`tools/tests/releases.py`).
- Hand-written game code: `civ3/`, `CIV3_*` macros from `civ3/include/civ3/override.h`,
  listed with each release's address in `civ3/overrides.toml`, which says which releases
  have a function (no `#ifdef CIV3_RELEASE_*` around one); a code address the code passes
  is a `recompiled = true` entry's `civ3::entries::<name>`. Check each one with the
  tester's `overrides` suite (both releases, which can run at once) and `golden.sh`
  against a `-DCIV3_OVERRIDES=OFF` build: `tools/tests/golden-check.sh` does all four
  builds at once (`build`, `build-off-steam`, `build-gog`, `build-off-gog` by default).
- Recompiler failures show up at runtime as traps with a guest address and a host
  backtrace; the usual cause is a missed indirect-jump target (switch tables), see
  `resolve_switch` in `tools/recomp/cfg.py`.
