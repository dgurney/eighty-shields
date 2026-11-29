# Civ3 remaster: working on this repo

Read `docs/ARCHITECTURE.md` first, then `docs/ROADMAP.md`. Platform-layer subsystem docs
are in `docs/*.md`, and check details in `docs/testing.md`. Track bugs and review findings
as GitHub issues (`gh issue list`), not notes in docs.

The last revision with the guest machine, static recompiler, Win32 HLE, and CPU-level
differential tester is preserved at the `recompiler-final` git tag.

## The code is the only account of the game

- Answer questions about game behaviour from the C++ source (`civ3/`, `jgl/`) and cite it.
- Keep original `Civ3Conquests.exe` and `jgl.dll` addresses in comments and in `docs/re/`
  so functions and departures remain traceable to the original binaries.
- Record what a comment or test entry relies on inside it, with its evidence.

## Ground rules

- **Same game, bugs included.** Match original rules, AI decisions, random draws, combat
  results, and saves exactly. Never fix original game behaviour in `civ3/` or `jgl/`, not
  even obvious bugs (the broken scientific golden age, the AI's poor handling of armies).
  Only the platform layer is new, including GameSpy and DirectPlay.
- **Spins waited out.** Replace an original clock spin only via
  `platform::timer::wait_until` with a proven wait token (`civ3::spins::Proven`,
  `civ3/include/civ3/guest/symbols.h`; `docs/ARCHITECTURE.md`, "Spins waited out"). This is
  decided and strict; loops that do work each round are not covered by it and need their
  own analysis.
- **Repeated rounds waited out.** Drop a redrawing loop's repeated rounds only via one
  `platform::window::frame_wait` call at the round's end, with a proven round token
  (`civ3::rounds::Proven`) and a still from the draw's own compares
  (`docs/ARCHITECTURE.md`, "Repeated rounds waited out"). This is decided and strict; loops
  that count passes are not covered.
- **Map animation loops stay the original's.** The animator's plays, the waits for
  pending moves, and the battle's slide keep every pass and are paced only by the blit
  charge (#427): their pass rate decides how long moves and animations last. Pace one
  only by a new rule of the two above's strength, decided on its own issue.
- **The game, not its memory.** Game equivalence is decided by value hashes
  (`civ3/state/value_hash.cpp`) and saves without unset bytes (`--unset`), not raw memory
  layout, padding, or unread bytes.
- **Unset reads that decide something aren't reproduced.** When an original read of an
  unset local or memory decides something (e.g., the captive's way home or
  `map_make_regions`), take the sensible reading (such as "nothing found") and document the
  departure and reaching path in `docs/re/departures.md`.
- **Never commit** anything copied from the game install, build directories, or `re/` (the
  Ghidra project and exports; `re/thirdparty/`'s C3X has no licence: read it, don't copy
  it). Original strings, float/double constants, small constant tables, initial values of
  writable globals, and vtable/vbtable metadata in source are permitted
  (`civ3/include/civ3/guest/literal.h`, `global.h`, `vtable.h`, `symbols.h`; decisions 2
  and 3 of #440, #482, #483). Never commit the exe's art (`fog_pixels`) or other binary
  assets from the install.
- **Use existing libraries** (SDL3, miniaudio, FFmpeg, FreeType, ENet, Dear ImGui, and
  TLSF) rather than reimplementing them.
- **C runtime:** prefer host libc, using thin wrappers (`civ3/include/civ3/crt/`,
  `civ3/crt/`, `jgl/crt.cpp`) only where the platform needs one (TLSF heaps, Windows
  text-mode streams) or an MSVC 6 quirk reaches game state or files (`qsort`'s order,
  `rand`'s sequence, compatibility `sprintf`).
- **No JSON in the tooling:** no JSON files, `json` imports, JSON crates, or JSON
  libraries. Only tool-mandated configs are allowed (`.vscode/`, `CMakePresets.json`,
  `vcpkg.json`, `.claude/settings.json`, and `.codex/hooks.json`), with no exceptions;
  enforced by ctest's `json_ban`.
- **Fix misnamed identifiers immediately.** If a previously named struct field, function
  name, argument, etc. turns out to be misnamed while working, fix it at once regardless
  of scope.
- **Decisions.** When an item needs a decision these rules don't cover, record it on its
  issue and keep working on the rest.
- **Issue comments.** Report a task's results on its issue in one summary comment, edited
  as results change, not a comment per finding.

## Build and run

Configuring and building require no `CIV3_DIR` or game files:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
ninja -C build
CIV3_DIR=$PWD/game_gog ./build/Civ3Remaster
```

- `./run.sh [args]` configures, builds, and runs against `game_gog` (GOG's 1.22 release
  extracted by `tools/extract-gog.sh`, or a link to a GOG install; `docs/re/install.md`).
- Verify every change compiles with both GCC and Clang by configuring a second build with
  `-DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++`.

| Platform | Build and run | Notes |
|---|---|---|
| macOS (Apple silicon) | Homebrew deps (`README.md`) | `CIV3R_CONTROL` Unix socket paths are limited to 103 bytes; use a relative path |
| Windows (Developer PowerShell for VS) | `cmake --preset windows`, `cmake --build --preset windows`, or `.\run.ps1` | `game_gog` as a junction (`README.md`, "Windows") |
| iPhone and iPad (Mac with Xcode) | `./run.sh --ios` builds, installs, and runs on the connected device (`--ios-sim` for a simulator, `IOS_DEVICE` to pick a device); `./deploy-ios.sh` only builds and installs | `--release` on either builds the release app (`ios-release` presets, macOS PGO; `README.md`, "iPhone and iPad") |

## Conventions

- **Style:** C++20, tabs, comments explaining why rather than what, and no placeholder
  TODOs.
- **Self-contained comments:** Never reference GitHub issue numbers (`#123`) or Markdown
  files (`docs/*.md`, `AGENTS.md`, `README.md`) in code comments. If a comment is worth
  keeping, it must stand on its own without external pointers.
- **Typed views:** game structures live in `civ3/include/civ3/` (`game/`, `ui/`,
  `engine/`, `crt/`, `dcl/`) with a `Layout` struct and a view
  (`civ3/include/civ3/guest/view.h`) listing fields in `CIV3_FIELDS(...)`. Never deduce
  `auto` from a field proxy; write the value type or call `.get()`.
- **Backing interfaces:** `civ3/include/civ3/guest/` provides the native views, `gaddr<T>`,
  `Code`, `Vtable`, `Bytes`, `Word`, `Frame`/`Local`, and original symbol/vtable/function
  identities (`symbols.h`, `civ3/engine/vtables.cpp`, `jgl/vtables.cpp`,
  `civ3/state/code_identities.cpp`) used by value hashing and virtual dispatch.

## Testing

First ask whether tests are needed at all, and whether a shorter check suffices. See
`docs/testing.md` for how to run each check, what it answers, and the build it needs.

### The gate

Required before pushing committed code:

| Change | Required |
|---|---|
| Game code (`civ3/`, `jgl/`) or test tooling (`tools/tester/`) | `tools/tests/tool.sh golden gate` (`--full` before large merges for full sanitizer session coverage) |
| Other changes (platform input, display, debug overlay, etc.) | Appropriate build and tests for what changed |
| Any change | Compiles with both GCC and Clang (`golden gate` builds and tests both) |

- **What `golden gate` runs:** tooling unit tests (`cargo test --workspace --release
  --locked`), GCC and Clang builds, `ctest` (including all `rule_tests_*`, platform tests,
  hook tests, and `json_ban`), committed session hash verification (`golden verify`, 134 SP
  + 35 MP sessions), save round-tripping (`golden roundtrip`, 67 saves), and sanitizer
  builds (Clang ASan+UBSan and, on Linux, Clang MSan; `--full` adds all 169 sessions under
  every sanitizer plus GCC ASan+UBSan when `libubsan` is installed). The trees build side
  by side and each tree's checks start once it is built, all in one pool that fails fast.
  A session, round trip, or tree's `ctest` that passed under the same key (executable link
  inputs without the build stamps, definitions, expected hashes, install, tool) is reused;
  `--fresh` reuses nothing (`docs/testing.md`, "Reuse of passes").
- **Receipts:** a passing `golden gate` run writes a receipt keyed by tree content without
  Markdown files (`tools/hooks/inputs-tree.sh`), so commits, checkouts, and copies with
  identical inputs share one. `tools/hooks/pre-push` refuses pushes to `main` touching
  `civ3/`, `jgl/`, or `tools/tester/` without a `.gate` receipt for the pushed tree.
  `--no-build` or mid-run input changes exit `PARTIAL` (3) and write no receipt
  (`docs/testing.md`, "Receipts").
- **Never bypass git hooks:** no `--no-verify`, `-n`, or changed `core.hooksPath`; fix
  what they refuse.

### Checkpoints

- Before pushing, verify that the required checks cover the committed code.
- Reuse a completed gate run if its relevant source, build, and test inputs stayed
  unchanged during the run and match the commit. A new commit, checkout, or unrelated docs
  edit does not require rerunning; rerun only checks whose inputs changed.
- To keep editing during a final run, freeze inputs first (`git worktree add` or
  `git archive` into a scratch dir with its own build dir), test that snapshot, and commit
  the same inputs: its receipt counts for the commit without rerunning.
- Reuse one warm build per compiler (`build/`, `build-clang/`,
  `build-clang-address-undefined/`, `build-clang-memory/`) rather than creating fresh build
  trees each time, and delete temporary frozen checkouts once their runs end.

### What tests must hold to

- **Rule tests (`civ3/test/rules/`):** build reachable states from committed real saves,
  name the original address in `CIV3_RULE_TEST(...)`, fix RNG seeds, and keep expected
  outputs in `civ3/test/rules/expected/<group>.txt`.
- **Real golden sessions:** start from a real save set up through game actions and cover
  code no other session reaches. When adding or editing a session or save, update
  `tools/tests/golden-hashes.txt` with `tools/tests/tool.sh golden record`.
- **Troubleshooting saves:** commit a save to `saves/` with a line in its README before
  investigating it (the player's copy is overwritten by the next save).

### Running tests

- **One heavy run at a time.** Every `golden` session runner and gate run takes one lock
  (`tools/tester/crates/golden/src/heavy.rs`, `tools/tests/heavy.sh`), runs at nice 19,
  and makes the next run wait. Never bypass the lock or detach
  heavy work (`setsid`, `nohup`, `systemd-run`). Its watchdog ends runs low on memory or
  disk (exit 74; `docs/testing.md`, "The heavy lock"). Judge speed only by post-lock times
  (`ran in`, phase lines, `PASS in`/`PARTIAL in`/`FAIL in`); earlier wall time may be lock
  wait.
- **Shared build and test slots.** On Unix hosts, `CIV3_BUILD_SLOTS` (default ON)
  gives compiler misses, links, and heavy CTest jobs the same slot pool that golden
  playback uses across worktrees. `CIV3R_SLOTS` sets its size at run time and
  `CIV3R_SLOT_DIR` isolates a test pool (`docs/testing.md`, "Shared build and test slots").
- **Stopping everything.** `tools/tests/tool.sh golden stop` lets the running run finish
  its current step and starts no more (exit 75); `golden stop --now` stops them
  immediately; `golden resume` re-enables runs.
- **Overlays.** Always set `CIV3R_OVERLAY=<scratch dir>` so the install is never written,
  with a separate overlay per running instance (the game deletes and recreates files in
  its folder at startup).

### The instruments

| Question | Command | Documented in |
|---|---|---|
| Full gate (GCC, Clang, ctest, sessions, round-trips, sanitizers, receipt)? | `tools/tests/tool.sh golden gate [--full]` | `docs/testing.md`, "The gate" |
| Do unit and rule tests pass? | `ctest --test-dir build --output-on-failure -j $(nproc)` | `docs/testing.md`, "The instruments" |
| Do tooling unit tests pass? | `cargo test --workspace --release --locked` (in `tools/tester`) | `docs/testing.md`, "The instruments" |
| Do committed session hashes match one build? | `tools/tests/tool.sh golden verify [--sessions=...] [build]` | `docs/testing.md`, "The instruments" |
| Do all committed saves round-trip? | `tools/tests/tool.sh golden roundtrip [--saves=...] [build]` | `docs/testing.md`, "The instruments" |
| Do two builds produce identical hashes and saves? | `tools/tests/tool.sh golden check [--oracle=<ref>] <build>` | `docs/testing.md`, "The instruments" |
| Do two builds match in multiplayer (including mixed)? | `tools/tests/tool.sh golden mp check --oracle=<ref> <build>` | `docs/testing.md`, "The instruments" |
| Single build's hashes (including screen hashes)? | `tools/tests/tool.sh golden [build [save dir]]` | `docs/testing.md`, "The instruments" |
| What functions do sessions cover? | `tools/tests/coverage.sh [--mp] <build> <out>` (on `-DCIV3_COVERAGE=ON`) | `docs/testing.md`, "The instruments" |
| How fast does a build play, and does it play the same game? | `tools/tests/bench.sh <build> [session ...]` | Script header |
| Pass on arm64 or another machine? | `tools/tests/container.sh`, `tools/tests/boat.sh` | `docs/testing.md` |

### Tools

- **Headless:** `SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy`.
- **Scripted input and screenshots:** `CIV3R_SCRIPT="2000 click 287 425; 5000 shot
  /tmp/x.png; 6000 quit"` (1024x768 screen coordinates).
- **The benchmark save:** copy `saves/benchmark_civ3complete.SAV` to
  `<overlay>/Conquests/Saves/Bench/bench.SAV` and write
  `<overlay>/Conquests/conquests.ini` with CRLF (`[Conquests]` / `Latest
  Save=C:\Civ3\Conquests\Saves\Bench\bench`) so the Load dialog opens on it, then click
  `287 425` twice, `622 557`, and `726 232`.
- **Driving the game interactively** (`docs/ARCHITECTURE.md`, "Testing aids"):
  - Launch in background with `CIV3R_DETERMINISTIC=1 CIV3R_CONTROL=<scratch>/ctl
    CIV3R_CONTROL_LOG=<scratch>/session.txt`.
  - Send steps with `tools/tests/tool.sh control -s <scratch>/ctl -t 300 'click 287 425'
    'wait idle' 'shot <scratch>/a.png'`, checking each screenshot before choosing next
    steps. Prefer waits over guessed delays (`key RETURN; wait idle` ends a turn to the
    next input screen; waits past `-t` cancel and print state; animated screens ignore
    clicks until finished, e.g., `wait 10000` on Historical Ranking).
  - Replay with `CIV3R_SCRIPT=@<scratch>/session.txt`; end with `quit`.
- **`civ3-golden`:** `tools/tests/tool.sh` builds and runs `tools/tester/crates/golden`
  (`golden`, `savediff`, `savedebug`, and `control`).

### Testing on Boat (only when explicitly requested)

- Create a private sandbox with `boat new --name civ3-tests --no-env --ttl 7200`, run
  the `setup` mode once, and stop it with `boat stop <sandbox-id>` when finished.
- `tools/tests/boat.sh <sandbox-id> <mode>` (`setup`, `gate`, `verify`, `collect`) uploads
  a fresh source snapshot (uncommitted and untracked files included; never local builds or
  `re/`), runs remotely while local editing continues, downloads results to
  `build-boat/<run>/`, and installs passing `.gate` receipts locally (`docs/testing.md`,
  "Boat").
- Jobs run detached: if the local command stops early (timeout or disconnect), wait and
  fetch results with `tools/tests/boat.sh <sandbox-id> collect <run>`, never with a
  polling loop. Old directories in `/home/user/civ3-tests/runs` on the sandbox can be
  removed once results are collected.
