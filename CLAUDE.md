# Civ3 remaster: notes for working on this repo

Read `docs/ARCHITECTURE.md` first, then `docs/ROADMAP.md`. Reverse-engineering
specs are in `docs/re/` (`jgl.md`, `sound.md`, `exe-os.md`); subsystem docs are in
`docs/*.md`.
Bugs and review findings are tracked as GitHub issues (`gh issue list`), not in
the docs.

## Ground rules
- Game logic must stay exactly the original's. Never "fix" game behaviour in the
  HLE or the recompiler; only the platform layer is new. Integration with Steam,
  GameSpy and DirectPlay is platform code (see the roadmap's first goal).
- Generated code (`build/gen/`) is derived from the user's game files: never
  commit it. The same goes for anything copied from the game install, `re/`
  (Ghidra project, exports) and `re/thirdparty/` (C3X has no licence: read, don't copy).
- Use existing libraries (SDL3, miniaudio, FFmpeg, FreeType, TLSF) rather
  than reimplementing them.

## Build and run
```sh
uv sync --project tools --frozen   # the recompiler's Python environment (add --extra test for its tests)
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCIV3_DIR=$PWD/game
ninja -C build
CIV3_DIR=$PWD/game ./build/Civ3Remaster
```
`./run.sh [args]` does all of this in one step. `game` is a local symlink to the
Steam install (ignored by git). Configure reruns the recompiler when
`tools/recomp/*.py`, its metadata or the input binaries change.

## Testing
- Headless: `SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy`.
- Always set `CIV3R_OVERLAY=<scratch dir>` for test runs, so the install is never
  written. Don't run two instances without separate overlays: the game deletes and
  recreates files in its folder at startup.
- Scripted input and screenshots: `CIV3R_SCRIPT="2000 click 287 425; 5000 shot /tmp/x.png; 6000 quit"`
  (1024x768 screen coordinates in offscreen mode). To load the benchmark save, copy
  it to `<overlay>/Conquests/Saves/Bench/bench.SAV`, write
  `<overlay>/Conquests/conquests.ini` as `[Conquests]` and
  `Latest Save=C:\Civ3\Conquests\Saves\Bench\bench` (CRLF line ends), and use
  `2000 click 287 425;2500 click 287 425;4500 click 622 557;9000 click 726 232`.
  The Load dialog opens on that folder with the save selected (as in `tools/tests/golden.sh`).
- Determinism and golden master: `CIV3R_DETERMINISTIC=1` plus the `hash` script
  command; `tools/tests/golden.sh` (compare against a baseline from the same machine).
- Recompiler instruction tests: `tools/recomp/tests/` (differential against Unicorn).

## Conventions
- C++20, tabs, comments explain why (not what), no placeholder TODOs.
- HLE APIs: `HLE_API("dll", Name, nargs) { ... A(i) ...; return eax; }` in
  `hle/src/<area>.cpp`. Guest memory through `hle::rd32/wr32`, `rc::gptr`.
- Recompiler failures show up at runtime as traps with a guest address and a host
  backtrace; the usual cause is a missed indirect-jump target (switch tables), see
  `resolve_switch` in `tools/recomp/cfg.py`.
