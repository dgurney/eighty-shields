# Civ3 remaster: working on this repo

Read `docs/ARCHITECTURE.md` first, then `docs/ROADMAP.md`. Platform-layer subsystem docs
are in `docs/*.md`, and check details in `docs/testing.md`. Track bugs and review findings
as GitHub issues (`gh issue list`), not notes in docs.

## The code is the only account of the game

- Don't document the game's systems until the rewrite is done, and don't restore removed
  docs from git history.
- Answer questions about game behaviour from the code that decides it (hand-written if
  listed in `civ3/overrides.toml` or `jgl/overrides.toml`, otherwise `build/gen/` or
  `re/`), and cite it.
- Record what a comment or test entry relies on inside it, with its evidence.

## Ground rules

- **Same game, bugs included.** Match original rules, AI decisions, random draws, combat
  results, and saves exactly. Never fix game behaviour in the HLE, the recompiler, or
  hand-written code, not even obvious bugs (the broken scientific golden age, the AI's
  poor handling of armies). Only the platform layer is new, including GameSpy and
  DirectPlay.
- **Spins waited out.** Replace an original clock spin in hand-written code only via
  `platform::timer::wait_until` with a recompiler-proved wait token
  (`docs/ARCHITECTURE.md`, "Spins waited out"). This is decided and strict; loops that do
  work each round are not covered by it and need their own analysis.
- **Repeated rounds waited out.** Drop a redrawing loop's repeated rounds only via one
  `platform::window::frame_wait` call at the round's end, with a recompiler-proved round
  token and a still from the draw's own compares (`docs/ARCHITECTURE.md`, "Repeated
  rounds waited out"). This is decided and strict; loops that count passes are not covered.
- **Map animation loops stay the original's.** The animator's plays, the waits for
  pending moves, and the battle's slide keep every pass and are paced only by the blit
  charge (#427): their pass rate decides how long moves and animations last. Pace one
  only by a new rule of the two above's strength, decided on its own issue.
- **The game, not its memory.** Don't reproduce original memory layout, stack frames,
  registers, padding, or unset bytes that decide nothing. Before keeping anything that
  complicates rewritten code, check whether the game reads it; keep original layout only
  where guest memory still needs it (typed views, the heap, and locals whose addresses
  are passed on). When a check differs only in unread bytes, prove via stack and heap
  audit poison runs (`docs/re/stack.md`, `docs/re/heap.md`) that neither the game nor a
  reloaded save changes, then make the check ignore them. The golden master's verdict is
  value hashes and saves without unset bytes; memory hashes are a debugging aid.
- **Unset reads that decide something aren't reproduced.** When an original read of an
  unset local or memory decides something (e.g., the captive's way home or
  `map_make_regions`), take the sensible reading (such as "nothing found"), document the
  departure and reaching path in `docs/re/departures.md`, and add a known difference
  narrowed to those exact states and outputs. This is decided: apply it to each new case
  without asking.
- **Never commit** generated code (`build/gen/`, derived from the user's game files),
  anything copied from the game install, or `re/` (the Ghidra project and exports;
  `re/thirdparty/`'s C3X has no licence: read it, don't copy it). The one exception:
  `Civ3Conquests.exe`'s and `jgl.dll`'s strings, constants (float and double
  constants, small constant tables), initial values of writable globals, and
  vtables and vbtables (function names and virtual-base offsets) in source,
  which ctest's `source_literals` checks against the images
  (`civ3/include/civ3/guest/literal.h`, `civ3/include/civ3/guest/global.h`,
  `civ3/include/civ3/guest/vtable.h`; decisions 2 and 3 of #440, #482, #483).
  Not the exe's art (`fog_pixels`) or other data.
- **Use existing libraries** (SDL3, miniaudio, FFmpeg, FreeType, and TLSF) rather than
  reimplementing them.
- **Don't hand-write C runtime functions** unless the platform needs one (the heap,
  files) or a hand-written caller needs the original's behaviour (`qsort`'s order,
  `rand`'s sequence; `docs/ROADMAP.md`, "Toward readable source"). Other callers use host
  libc, with a thin wrapper (`civ3/include/civ3/crt/`) only where an MSVC 6 quirk reaches
  game state or files; the game's build has no recompiled runtime to fall back on. Each
  hand-written C runtime function (`civ3/crt/`, `jgl/crt.cpp`) names `needed_by` (the
  platform reason or hand-written callers), checked against code and the call graph by
  `recomp report` (ctest's `report_check` and `report_check_jgl`).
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

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCIV3_DIR=$PWD/game_gog
ninja -C build
CIV3_DIR=$PWD/game_gog ./build/Civ3Remaster
```

- `./run.sh [args]` runs all three steps using `game_gog` (GOG's 1.22 release extracted by
  `tools/extract-gog.sh`, or a link to a GOG install; `docs/re/install.md`).
- Configure builds `tools/tester/crates/recomp` with cargo and reruns it when its sources,
  metadata, or input binaries change. Run other subcommands via `tools/tests/recomp.sh`;
  `recomp dump <file>` prints binary files.
- Verify every change compiles with both GCC and Clang by configuring a second build with
  `-DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++`.

| Platform | Build and run | Notes |
|---|---|---|
| macOS (Apple silicon) | Homebrew deps (`README.md`) | `CIV3R_CONTROL` Unix socket paths are limited to 103 bytes; use a relative path |
| Windows (Developer PowerShell for VS) | `cmake --preset windows -DCIV3_DIR=<install>`, `cmake --build --preset windows`, or `.\run.ps1` | `game_gog` as a junction (`README.md`, "Windows") |
| iPhone and iPad (Mac with Xcode) | `./run.sh --ios` builds, installs, and runs on the connected device (`--ios-sim` for a simulator, `IOS_DEVICE` to pick a device); `./deploy-ios.sh` only builds and installs | `--release` on either builds the release app (`ios-release` presets, macOS PGO; `README.md`, "iPhone and iPad") |

## Conventions

- **Style:** C++20, tabs, comments explaining why rather than what, and no placeholder
  TODOs.
- **HLE APIs:** `HLE_API("dll", Name, nargs) { ... A(i) ...; return eax; }` in
  `hle/src/<area>.cpp`; access guest memory via `hle::rd32`/`wr32` and `rc::gptr`.
- **Typed views:** represent game structures in `civ3/include/civ3/` (`game/`, `ui/`,
  `engine/`, `crt/`, `dcl/`) with a `Layout` struct (offset `static_assert`s) and a view
  (`civ3/include/civ3/guest/view.h`) that lists its fields in `CIV3_FIELDS(...)`. Never deduce
  `auto` from a field.
- **No new raw offsets:** ctest's `guest_offsets` fails on any new raw constant-offset
  access (`rc::rd32(c.mem, city + 0x10)`, including file-local wrappers), holding each
  file to `tools/tests/guest_offsets.baseline`. Lower the baseline in the same commit with
  `build/guest_offsets_test . --write` (never raises counts).
- **The guest backing:** only `civ3/include/civ3/guest/` touches guest memory, the guest's
  registers and calling convention, and guest addresses; other code uses its interfaces
  (`docs/ARCHITECTURE.md`, "The guest backing"). Outside it no integer holds an address:
  views, `gaddr`, `Code`, `Vtable` and `Bytes` keep theirs private, and the platform's
  integer addresses go through `civ3::to_platform`/`from_platform`. ctest's
  `guest_boundary` holds each file to `tools/tests/guest_boundary.baseline`; lower it in
  the same commit with `build/guest_boundary_test . --write` (never raises counts).
- **Hand-written code:** lives in `civ3/`, uses `CIV3_*` macros from
  `civ3/include/civ3/guest/override.h`, and is listed with its address in `civ3/overrides.toml`.
  Pass a function's entry as `civ3::code_of<&fn>()` (`civ3/include/civ3/guest/code.h`),
  making the function native first where it is not. Check each with the
  `overrides` suite and `civ3-tester golden check`. `jgl.dll` follows the same pattern in
  `jgl/` with `JGL_*` (`civ3/include/civ3/guest/jgl_override.h`), `jgl/overrides.toml`, and
  `jgl::entries` (`docs/ARCHITECTURE.md`, "jgl.dll's hand-written functions").
- **Recompiler traps:** runtime failures appear as traps with a guest address and host
  backtrace. In the game's build one is a call of a dropped function or of an address with
  no function; in recompiled code (the tester, the build without overrides) usually a
  missed indirect-jump target (such as a switch table); see `resolve_switch` in
  `tools/tester/crates/recomp/src/cfg.rs`.

## Testing

First ask whether tests are needed at all, and whether a shorter check suffices. See
`docs/testing.md` for how to run each check, what it answers, and the build it needs.

### The gate

Required before pushing committed code:

| Change | Required |
|---|---|
| Game code (hand-written, HLE affecting game state), recompiler, or tester | `civ3-tester all --scratch <dir>`, or both `civ3-tester --suites overrides` and `civ3-tester selfcheck` |
| Other changes (platform input, display, debug overlay, etc.) | Appropriate build and tests for what changed |
| Any change | Compiles with both GCC and Clang ("Build and run"); `all` builds with one compiler |

- **Gate with committed expectations:** run `tools/tests/tool.sh golden gate`
  alongside the differential gate. It builds with GCC and Clang, runs ctest
  without the `original_reference` checks, verifies the recorded session
  hashes, and round-trips the saves (`docs/testing.md`, "The gate with
  committed expectations"). Until #445 the pre-push hook still requires the
  differential gate's receipts.
- **Receipts:** passing row 1 writes a receipt keyed by tree content without Markdown
  files (so commits, checkouts, and copies with identical inputs share one).
  `tools/hooks/pre-push` refuses pushes to `main` touching `civ3/`, `jgl/`, `hle/`,
  `runtime/`, or `tools/tester/` without an `all` receipt, or both `overrides` and
  `selfcheck` receipts, for the pushed tree. `all --skip` or mid-run input changes exit
  `PARTIAL` (never `PASS`) and write no receipt (`docs/testing.md`, "Receipts").
- **Never bypass git hooks:** no `--no-verify`, `-n`, or changed `core.hooksPath`; fix
  what they refuse.

### Checkpoints

- Before pushing, verify that the required checks cover the committed code.
- Reuse a completed gate run if its relevant source, build, and test inputs stayed
  unchanged during the run and match the commit (including new hand-written files that
  were untracked when tested). A new commit, checkout, or unrelated docs edit does not
  require rerunning; rerun only checks whose inputs changed.
- To keep editing during a final run, freeze inputs first (`git worktree add` or
  `git archive` into a scratch dir with its own build dir), test that snapshot, and commit
  the same inputs: its receipt counts for the commit without rerunning.
- Reuse one frozen copy and its build for later runs rather than making a new one each
  time, and delete it, its build, and its caches as soon as its runs end.
- Prefer one warm build per compiler over new build trees: each tree compiles about
  100 MB of generated code from scratch, and several at once exhaust memory.

### What tests must hold to

- **States the game makes.** New or changed `overrides` tests build only states a real
  game can produce (`tools/tester/README.md`, "Reachable states" and "Real values"). Every
  run checks fill, the coverage floor, and real values, failing on anything not allowed by
  `coverage::EXCEPTIONS`, `limits.toml`, or `reached.toml`.
- **Evidence, not samples.** Limits, coverage exceptions, unreachable-path claims, and
  replaced planted bugs must rest on what code, readers'/editor bounds, and call sites
  allow, never on samples (install files, golden sessions, or the real-values record). Not
  finding a writer does not prove a constant (writes through pointers count), and values
  outside the record are real unless code rules them out. Narrow inputs only where code
  excludes values; allow unchecked computed or file-read values by citing those call
  sites. Every limit and narrowed input must cite original code addresses
  (`recomp evidence`, `tools/tester/README.md`, "Real values").
- **No blanket waivers.** Every `known::KNOWN`, `coverage::EXCEPTIONS`, `limits.toml`, and
  `reached.toml` entry must name its evidence and be as narrow as that evidence allows
  (states, outputs, and blocks). If states stop catching a selfcheck planted bug, reach
  its path again rather than swapping the bug unless the old path is shown unreachable.
  `tools/tester/data/waivers.txt` counts every waiver table; every run fails until an
  added entry updates its count in the same commit.
- **Stubs of hand-written functions.** Let the real function run wherever callers' worlds
  allow. Each stub declares its reason in `tools/tester/crates/gen-stubs/src/why.rs`, is
  counted in `waivers.txt`, and is reported by group when reached.
- **Real golden sessions.** Start from a real save set up through game actions, reach code
  no other session covers, and run the poison experiment (`docs/re/stack.md`, "What the
  reads change").
- **Troubleshooting saves.** Commit a save to `saves/` with a line in its README before
  investigating it (the player's copy is overwritten by the next save).

### Running tests

- **One heavy run at a time.** Every tester run (filtered too) and session runner
  (`civ3-tester golden`, `golden audit`, `tools/tests/stack-bisect.sh`, and their callers)
  takes one lock (`tools/tester/crates/golden/src/heavy.rs`, `tools/tests/heavy.sh`), uses
  every CPU (`CIV3R_JOBS`) at nice 19, and makes the next run wait. Never bypass the lock
  or detach heavy work (`setsid`, `nohup`, `systemd-run`). Its watchdog ends runs low on
  memory or disk (exit 74; `docs/testing.md`, "The heavy lock"). Judge speed only by
  post-lock times (`ran in`, `in all`, `golden check`'s `ran in`, `all`'s phase lines, and
  `PASS in`/`PARTIAL in`/ `FAIL in`); earlier wall time may be lock wait.
- **Stopping everything.** `tools/tests/tool.sh golden stop` lets the running run finish
  its current step and starts no more (exit 75); `golden stop --now` stops them
  immediately; `golden resume` re-enables runs.
- **Overlays.** Always set `CIV3R_OVERLAY=<scratch dir>` so the install is never written,
  with a separate overlay per running instance (the game deletes and recreates files in
  its folder at startup).
- **Filtered while working.** Use `--filter` on touched groups; instruction or fill
  tracing requires `--long`.
- **Don't end a turn** while a needed run is still going. The Stop hook refuses while your
  session's build, test, or heavy run still runs or waits for the lock (`docs/testing.md`,
  "The stop hook").

### The instruments

Run on demand or to generate test data:

| Question | Command | Documented in |
|---|---|---|
| Do touched override groups pass? | `civ3-tester --suites overrides --filter '<group>'` | `tools/tester/README.md`, "Running" |
| Does lifted code match original CPU runs? | `civ3-tester --suites forms,edge,sweep,x87,blocks,funcs` | `tools/tester/README.md`, `docs/recomp-verification.md` |
| Do tooling unit tests pass? | `cargo test --workspace --release --locked` (in `tools/tester`) | `tools/tester/README.md`, "Unit tests" |
| Build hashes vs. a same-machine baseline? | `civ3-tester golden` | `docs/testing.md`, "The instruments" |
| Do builds with/without overrides match? | `civ3-tester golden check` | `docs/testing.md`, "The instruments" |
| Does an override match its original in real games? (Use for high-level functions hard to build tester worlds for.) | `tools/tests/shadow.sh <build> <out> <function>,...` | `docs/ARCHITECTURE.md`, "Testing aids" |
| Real-game input values (`ranges.bin`), or staleness for a new override? | `tools/tests/ranges.sh <build> <out>`; without a run: `tools/tests/recomp.sh ranges unrecorded` | `tools/tester/README.md`, "Real values" |
| What do sessions run, and which overrides do they miss? | `tools/tests/coverage.sh <build> <out>` | `docs/ARCHITECTURE.md`, "Testing aids" |
| What reads dead stack, scratch regs, or unset heap, and does it matter? | `tools/tests/tool.sh golden audit`, `tools/tests/stack-poison.sh`, `tools/tests/stack-bisect.sh` | `docs/re/stack.md`, `docs/re/heap.md` |
| What original frame bytes does an override keep (`kept.toml`)? | `tools/tests/kept.sh`; seal/staleness without a run: `tools/tests/kept.sh --check` | `docs/re/stack.md`, "The runs" |
| Does the game's build compile no recompiled function, with every dropped function that data holds waived? | `tools/tests/recomp.sh report <exe> --check` (ctest's `report_check` and `report_check_jgl`) | `docs/ARCHITECTURE.md`, "Levels of hand-written code" |
| Which stubs skip RNG draws seen by later draws? | `civ3-tester draws` | `tools/tester/README.md`, "Stubs, callbacks and the call log" |
| Is every address/name mapping 1-to-1? | `recomp names <exe>` (ctest's `names_unique`) | `docs/testing.md`, "The instruments" |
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
  - Send steps with `civ3-tester control -s <scratch>/ctl -t 300 'click 287 425'
    'wait idle' 'shot <scratch>/a.png'`, checking each screenshot before choosing next
    steps. Prefer waits over guessed delays (`key RETURN; wait idle` ends a turn to the
    next input screen; waits past `-t` cancel and print state; animated screens ignore
    clicks until finished, e.g., `wait 10000` on Historical Ranking).
  - Replay with `CIV3R_SCRIPT=@<scratch>/session.txt`; end with `quit`.
- **`civ3-tester`:** `cargo build --release --locked -p civ3-tester --manifest-path
  tools/tester/Cargo.toml`. `tools/tests/tool.sh` runs golden-master commands (`golden`,
  `savediff`, `savedebug`, and `control`) without building generators.
- **Generated data files:** `tools/tester/data/kept.toml`, `ranges.bin`, and `*.meta` are
  written and merged only by their generators, never by hand. The gate checks seals
  (`recomp sealed`), and git merges branches with the generators once
  `tools/hooks/install.sh` has run (`docs/testing.md`, "Generated data files").

### Testing on Boat (only when explicitly requested)

- Create a private sandbox with `boat new --name civ3-tests --no-env --ttl 7200`, run
  the `setup` mode once, and stop it with `boat stop <sandbox-id>` when finished.
- `tools/tests/boat.sh <sandbox-id> <mode>` uploads a fresh source snapshot (uncommitted
  and untracked files included; never local builds or `re/`), runs remotely while local
  editing continues, and downloads results and a record of what was tested to
  `build-boat/<run>/` (`docs/testing.md`, "Boat" for modes including `check` with GCC and
  Clang, options, and sandbox desktop usage).
- Jobs run detached: if the local command stops early (timeout or disconnect), wait and
  fetch results with `tools/tests/boat.sh <sandbox-id> collect <run>`, never with a
  polling loop. Old directories in `/home/user/civ3-tests/runs` on the sandbox can be
  removed once results are collected.
