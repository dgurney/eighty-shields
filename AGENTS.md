# Civ3 remaster: working on this repo

Read `docs/ARCHITECTURE.md`. Subsystem docs live in `docs/*.md`; check details
live in `docs/testing.md`. Track bugs and review findings as GitHub issues
(`gh issue list`), not notes in docs.

## Ground rules

- **The code is the only account of the game.** Answer game-behaviour questions from
  `civ3/` and `jgl/` and cite them. Keep original `Civ3Conquests.exe` and `jgl.dll`
  addresses in comments and `docs/re/`. Record what a comment or test entry relies on
  inside it, with its evidence.
- **Same game, gameplay bugs included — fix crashes and memory unsafety.** Match original
  rules, AI, RNG, combat, and saves exactly, keeping original gameplay bugs (e.g. broken
  scientific golden age, poor army AI). Do not preserve fixable crash bugs or
  memory-unsafety bugs (null dereferences, out-of-bounds reads/writes, buffer overruns —
  e.g. the hotseat setup null-dereference crash in #437); fix them cleanly and record each
  departure in `docs/re/departures.md`. Only `platform/` (including GameSpy and DirectPlay)
  is new.
- **Loop pacing (strict):**
  - **Clock-spin loops:** only replace original clock busy-waits via
    `platform::timer::wait_until` with a proven `civ3::spins::Proven` token
    (`civ3/include/civ3/symbols.h`; `docs/ARCHITECTURE.md`, "Spins waited out").
    Never use it on loops that do work each iteration.
  - **Idle redraw loops:** only skip repeated identical frames via one
    `platform::window::frame_wait` at loop end with a proven `civ3::rounds::Proven` token
    and a wake deadline from the draw's own clock checks (`docs/ARCHITECTURE.md`,
    "Repeated rounds waited out"). Never use it on loops that count iterations.
  - **Map animation loops:** do not add sleeps, frame-skipping, or custom pacing to
    unit-move, battle, or map animation loops. They count loop iterations rather than clock
    time, so their iteration rate (paced only by the presenter's simulated blit cost)
    controls movement and animation speed.
- **The game, not its memory.** Equivalence is decided by value hashes
  (`civ3/state/value_hash.cpp`) and saves without unset bytes (`--unset`), not raw memory
  layout, padding, or unread bytes.
- **Unset reads that decide something aren't reproduced.** When an original read of unset
  local/memory decides something (e.g. captive's way home, `map_make_regions`), take the
  sensible reading (e.g. "nothing found") and record the departure and reaching path in
  `docs/re/departures.md`.
- **Never commit** anything copied from the game install, build dirs, or `re/`
  (`re/thirdparty/`'s C3X has no licence: read, don't copy), nor binary install assets or
  exe art (`fog_pixels`). Original strings, numeric constants, small constant tables,
  initial values of writable globals, and vtable names and addresses in source
  (`civ3/include/civ3/{literals,globals,exe_names,symbols}.h`) are permitted.
- **Use existing libraries** (SDL3, Symphonia, FFmpeg, skrifa, zeno, pcx, ENet, egui)
  rather than reimplementing them.
- **No JSON in the tooling:** no JSON files, `json` imports, JSON crates, or JSON libraries
  except tool-mandated configs (`.vscode/`, `CMakePresets.json`, `vcpkg.json`,
  `.claude/settings.json`, `.codex/hooks.json`); enforced by ctest's `json_ban`.
- **Fix misnamed identifiers immediately** (struct fields, functions, arguments) regardless
  of scope.
- **Decisions & issue comments:** record uncovered decisions on the issue and keep working
  on the rest. Report task results in one edited summary comment per issue, not a comment
  per finding.

## Build and run

Configuring and building require no `CIV3_DIR` or game files:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
ninja -C build
CIV3_DIR=$PWD/game_gog ./build/Civ3Remaster
```

- `./run.sh [args]` builds and runs against `game_gog` (`tools/extract-gog.sh`,
  `docs/re/install.md`).
- Verify every change compiles with both GCC and Clang
  (`-DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++`).

| Platform | Build and run | Notes |
|---|---|---|
| macOS (Apple silicon) | Homebrew deps (`README.md`) | `CIV3R_CONTROL` socket paths max 103 bytes; use a relative path |
| Windows (VS Dev PowerShell) | `cmake --preset windows`, `cmake --build --preset windows`, or `.\run.ps1` | `game_gog` as a junction (`README.md`, "Windows") |
| iOS / iPadOS (Mac + Xcode) | `./run.sh --ios` (`--ios-sim`, `IOS_DEVICE`); `./deploy-ios.sh` installs only | `--release` builds the release app (`ios-release`) |

## Conventions

- **Style:** C++20, tabs, comments explaining why (not what), no placeholder TODOs.
- **Self-contained comments:** never reference GitHub issue numbers or Markdown files in code comments.
- **Rules and interface:** `civ3/game/` reaches the interface only through
  `civ3::game::the_interface()` (`civ3/include/civ3/game/interface.h`; `docs/ARCHITECTURE.md`,
  "The rules' interface"), never a `civ3/ui/` header; enforced by ctest's `ui_ban`.
- **Game classes:** game structs are ordinary classes in `civ3/include/civ3/` that list
  their data members with `CIV3_FIELDS(...)` (`civ3/classes.h`) and name their original
  vtable in `class_vtable()`; functions that take the object first are its methods. The
  original's constructors and destructors are the classes' own; frame locals are
  `ZeroFilled<X>` (`docs/ARCHITECTURE.md`, "Game classes").
- **Globals:** each original writable global has one declaration. One file's global sits
  in that file's unnamed namespace (`CIV3_GLOBAL`, `CIV3_GLOBAL_INIT`); a global several
  files use is a member of its layer's owner struct (`civ3/include/civ3/{game,ui,engine,net}/state.h`,
  `jgl/include/jgl/state.h`) with `CIV3_SHARED`; a part of another global that has an
  address of its own is a `CIV3_GLOBAL_PART` beside its owner. Enforced by ctest's
  `globals_check`. New state with no original address is an ordinary static.
- **Typed buffers:** text is `FixedString<N>` (`civ3/text.h`; copies never overrun —
  unexpected internal overflows trap, input-length overflows truncate via
  `assign_truncated`/`append_truncated`, and real original state/save overruns are written
  out at their site), records read at offsets are classes, raw data is
  `std::span`/`uint8_t*` with `load`/`store` (`civ3/raw.h`). No offset reads into untyped
  memory (`docs/ARCHITECTURE.md`, "Text, records, and raw data").

## Testing

First ask whether tests are needed and whether a shorter check suffices (`docs/testing.md`).

### The gate

Required before pushing committed code:

| Change | Required |
|---|---|
| `civ3/`, `jgl/`, or `tools/tester/` | `tools/tests/tool.sh golden gate` (`--full` before large merges) |
| Other changes (platform, debug overlay, etc.) | Appropriate build and tests for what changed |
| Any change | Compiles with both GCC and Clang (`golden gate` covers both) |

- **What it runs:** tooling `cargo test`, GCC and Clang builds/`ctest`/169 session hashes/
  67 save round-trips, and sanitizer builds (Clang ASan+UBSan, Linux Clang MSan; `--full`
  adds all 169 sessions under every sanitizer + GCC ASan+UBSan). Jobs run in one fail-fast
  pool and reuse matching passes (`--fresh` disables reuse; `docs/testing.md`).
- **Receipts:** passing runs write a `.gate` receipt keyed by tree content excluding `.md`
  files (`tools/hooks/inputs-tree.sh`), shared across checkouts/worktrees.
  `tools/hooks/pre-push` requires a matching receipt to push `civ3/`, `jgl/`, or
  `tools/tester/` to `main`. `--no-build` or mid-run input edits exit `PARTIAL` (3) with
  no receipt.
- **Never bypass git hooks:** no `--no-verify`, `-n`, or changing `core.hooksPath`; fix
  what they refuse.

### What tests must hold to

- **Rule tests (`civ3/test/rules/`):** build reachable states from committed real saves,
  or from a new game (`Harness::new_game`) when what's tested should hold on any world;
  name the original address in `CIV3_RULE_TEST(...)`, fix RNG seeds, and keep expected
  outputs in `civ3/test/rules/expected/<group>.txt`. A new-game test of something that
  doesn't depend on the seed may draw a new world each run if failures print the seed and
  `CIV3R_RULE_SEED` repeats it.
- **Golden sessions:** start from a real save set up via game actions and cover new code;
  update `tools/tests/golden-hashes.txt` with `tools/tests/tool.sh golden record`.
- **Troubleshooting saves:** commit a save to `saves/` with a line in its README before
  investigating it.

### Running tests

- **One heavy run at a time:** all `golden` runners and `gate` share one lock at nice 19
  (never bypass it or detach with `setsid`/`nohup`/`systemd-run`). Watchdog exits 74 on
  low memory/disk.
- **Shared slots:** `CIV3_BUILD_SLOTS` (default ON on Unix) shares one slot pool across
  builds, heavy tests, and golden playback (`CIV3R_SLOTS`, `CIV3R_SLOT_DIR`).
- **Stopping:** `tools/tests/tool.sh golden stop` drains (exit 75); `golden stop --now`
  stops immediately; `golden resume` re-enables runs.
- **Overlays:** always set a per-instance `CIV3R_OVERLAY=<scratch dir>` so the install is
  never written and concurrent instances don't clobber startup files.

### The instruments

Details in `docs/testing.md` (and script headers).

| Question | Command |
|---|---|
| Full gate + receipt? | `tools/tests/tool.sh golden gate [--full]` |
| Unit and rule tests? | `ctest --test-dir build --output-on-failure -j $(nproc)` |
| Tooling unit tests? | `cargo test --workspace --release --locked` (in `tools/tester`) |
| Committed session hashes? | `tools/tests/tool.sh golden verify [--sessions=...] [build]` |
| Save round-trips? | `tools/tests/tool.sh golden roundtrip [--saves=...] [build]` |
| Compare two builds (SP / MP)? | `tools/tests/tool.sh golden [mp] check --oracle=<ref> <build>` |
| Single-build hashes (incl. screen)? | `tools/tests/tool.sh golden [build [save dir]]` |
| Session function coverage? | `tools/tests/coverage.sh [--mp] <build> <out>` (`-DCIV3_COVERAGE=ON`) |
| Playback speed + hashes? | `tools/tests/bench.sh <build> [session ...]` |
| ARM64 / remote machine? | `tools/tests/container.sh`, `tools/tests/boat.sh` |

### Tools

- **Headless:** `SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy`.
- **Scripted input:** `CIV3R_SCRIPT="2000 click 287 425; 5000 shot /tmp/x.png; 6000 quit"`
  (1024x768 coordinates).
- **Interactive control (`docs/ARCHITECTURE.md`, "Testing aids"):** launch in background
  with `CIV3R_DETERMINISTIC=1 CIV3R_CONTROL=<scratch>/ctl CIV3R_CONTROL_LOG=<scratch>/session.txt`;
  step via `tools/tests/tool.sh control -s <scratch>/ctl -t 300 'click 287 425' 'wait idle' 'shot <scratch>/a.png'`.
  Check shots before choosing next steps; prefer waits over guessed delays
  (`key RETURN; wait idle` ends a turn; waits past `-t` cancel and print state; animated
  screens ignore clicks until done, e.g. `wait 10000` on Historical Ranking). Replay with
  `CIV3R_SCRIPT=@<scratch>/session.txt`, ending with `quit`.
- **`civ3-golden`:** `tools/tests/tool.sh` builds and runs `tools/tester/crates/golden`
  (`golden`, `savediff`, `savedebug`, `control`).

### Testing on Boat (only when explicitly requested)

- Create with `boat new --name civ3-tests --no-env --ttl 7200`, run `setup` once, and stop
  with `boat stop <sandbox-id>` when finished.
- `tools/tests/boat.sh <sandbox-id> <setup|gate|verify|collect>` uploads a fresh source
  snapshot (tracked + untracked non-ignored; never builds or `re/`), runs remotely,
  downloads to `build-boat/<run>/`, and installs passing `.gate` receipts locally
  (`docs/testing.md`, "Boat").
- Jobs run detached: if disconnected or timed out, wait and fetch via `collect <run>`
  (never poll in a loop). Remove old `/home/user/civ3-tests/runs` dirs after collecting.
