# Civ3 remaster: working on this repo

Read `docs/ARCHITECTURE.md` first, then `docs/ROADMAP.md`. The subsystem docs of the
platform layer are in `docs/*.md`. Bugs and review findings are GitHub issues
(`gh issue list`), not notes in the docs.

## The code is the only account of the game

The game's systems are undocumented until the rewrite is done: don't write docs of
them or restore the removed ones from git history. Answer questions about the game's
behaviour from the code that decides it (hand-written if `civ3/overrides.toml` lists
it, else `build/gen/` or `re/`), and cite it. What a comment or test entry relies on
goes in it, with its evidence.

## Ground rules

- **Same game, bugs included.** Rules, AI decisions, random draws, combat results and
  saves stay exactly the original's. Never fix game behaviour in the HLE, the
  recompiler or hand-written code, not even an obvious bug (the broken scientific
  golden age; the AI's poor handling of armies). Only the
  platform layer is new, and that includes GameSpy and DirectPlay.
- **The game, not its memory.** The original's memory layout, stack frames, registers,
  padding and bytes it never sets aren't part of the goal. Don't write code to
  reproduce bytes nothing reads to make a decision. When a check differs only in such
  bytes, show that they change neither the game nor a reloaded save (the stack and
  heap audits' poison runs, `docs/re/stack.md`, `docs/re/heap.md`), then make the
  check ignore them. Before keeping something of the original that complicates
  rewritten code, find out whether the game reads it. The layout stays only where
  recompiled code still reads it (the typed views, the heap, a local whose address is
  passed on). The golden master's verdict is the value hashes and the saves without
  their unset bytes; the memory hashes are a debugging aid.
- **Unset reads that decide something aren't reproduced.** When the original reads a
  local or memory nothing set and the leftover value decides something (the captive's
  way home, `map_make_regions`: `docs/re/departures.md`), what it holds
  depends on the original's stack, not on the game. The rewrite takes the sensible
  reading, such as "nothing found", documents the departure in `docs/re/departures.md` with
  the path that reaches it, and gets a known difference narrowed to exactly those states and
  outputs. This is decided: apply it to each new case without asking.
- **Never commit** generated code (`build/gen/`, derived from the user's game files),
  anything copied from the game install, or `re/` (the Ghidra project and exports;
  `re/thirdparty/`'s C3X has no licence: read it, don't copy it).
- **Use existing libraries** (SDL3, miniaudio, FFmpeg, FreeType, TLSF) rather than
  reimplementing them.
- **Don't hand-write C runtime functions** unless the platform or a hand-written caller
  needs one. Rewritten callers will use the host's C library, with the original's
  quirks only where game state or files depend on them (`qsort`'s order, `rand`,
  number formatting); the recompiled runtime is already exact (`docs/ROADMAP.md`,
  "Toward readable source").
- If it turns out that a previously named struct field, function name, argument, etc. is misnamed while working, it is to be corrected immediately regardless of the scope.

## Build and run

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCIV3_DIR=$PWD/game_gog
ninja -C build
CIV3_DIR=$PWD/game_gog ./build/Civ3Remaster
```

- `./run.sh [args]` does all of this. `game_gog` is GOG's installer extracted by
  `tools/extract-gog.sh`, or a link to a GOG install. The build uses the 1.22 files of
  GOG's release (`docs/re/install.md`).
- Configure builds the recompiler (`tools/tester/crates/recomp`) with cargo and reruns it
  when its sources, its metadata or the input binaries change. `tools/tests/recomp.sh`
  runs its other commands; `recomp dump <file>` prints its binary files.
- Check that a change compiles with both GCC and Clang: configure a second build with
  `-DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++`.
- macOS (Apple silicon): dependencies from Homebrew (README); `CIV3R_CONTROL`'s Unix
  socket path is limited to 103 bytes, so use a relative path.
- Windows, from a Developer PowerShell for VS: `cmake --preset windows
  -DCIV3_DIR=<install>`, `cmake --build --preset windows`; `.\run.ps1` does both, with
  `game_gog` as a junction (README, "Windows").
- iPhone and iPad, on a Mac with Xcode: `./run.sh --ios` builds, installs and runs the
  app on the connected device (`--ios-sim` for a simulator, `IOS_DEVICE` to pick one);
  `./deploy-ios.sh` only builds and installs (README, "iPhone and iPad").

## Testing

First ask whether tests are needed at all, and whether the change can be checked
without a long run.

### What tests must hold to

- **States the game makes.** A new or changed overrides test builds only states a real
  game can produce (the tester's README, "Reachable states" and "Real values"). Every
  run checks the fill, the coverage floor and real games' values, and fails on a
  finding that `coverage::EXCEPTIONS`, `limits.toml` or `mark_reached` doesn't allow.
- **Evidence, not samples.** A limit, a coverage exception, a claim that a path is
  unreachable, or a replaced planted bug rests on what the game allows: its code, its
  readers' and the editor's bounds, its call sites. What the install's files or the
  golden master's sessions happen to hold is a sample, not a bound. Not finding a
  writer isn't evidence that a value is constant: writes through pointers count. The
  record of real games is a sample too: a value outside it is real unless the code
  rules it out. Where the code doesn't bound a value (callers pass a computed or
  file-read value with no check), allow it with an entry that cites those call sites;
  narrow only where code excludes the value.
- **No blanket waivers.** Every `known::KNOWN`, `coverage::EXCEPTIONS`, `limits.toml` and
  `mark_reached` entry names its evidence and is as narrow as that evidence allows:
  only the states where its condition holds, the outputs it explains, the blocks its
  reason makes unreachable. A selfcheck planted bug the states stop catching is fixed
  by reaching its path again, not by swapping the bug, unless the old path is shown
  unreachable.
- **Real golden sessions.** A golden-master session starts from a real game's save, set
  up through the game's own actions, and must reach code no other session does. A new
  one goes through the poison experiment (`docs/re/stack.md`, "What the reads change").
- **Troubleshooting saves.** Commit a save to `saves/`, with a line in its README,
  before investigating it: the player's copy is overwritten by the next save.

### Running tests

- **One heavy run at a time.** Every tester run, filtered too, and everything that
  plays the game's sessions (`civ3-tester golden`, `stack-audit.sh`,
  `stack-bisect.sh` and their callers) takes one lock (`tools/tester/crates/golden/src/heavy.rs`,
  `tools/tests/heavy.sh`), uses every CPU (`CIV3R_JOBS`) at nice 19, and makes the next
  run wait. Don't work around the lock, and don't start heavy work detached from your
  session (`setsid`, `nohup`, `systemd-run`).
- **Overlays.** Always set `CIV3R_OVERLAY=<scratch dir>`, so the install is never
  written, and give each running instance its own: the game deletes and recreates
  files in its folder at startup.
- **Filtered while working.** Use `--filter` runs of the groups you touch. A run with
  instruction or fill tracing needs `--long`.
- **Checkpoints.** Before pushing, verify that the required checks cover the committed
  code. Reuse a completed run if its relevant source, build and test inputs stayed
  unchanged during the run and match those in the commit, including new hand-written
  files that were untracked when tested. A new commit or checkout, or an unrelated
  docs edit, is not itself a reason to repeat checks. Rerun only checks whose inputs
  changed.
  If you will keep editing during a final run, freeze its inputs first (`git worktree
  add` or `git archive` into a scratch directory, with its own build directory), test
  that snapshot, and commit the same tested inputs. Do not add another full run just
  because the commit was created afterward.
  Changes to the game's code (hand-written, HLE that game state depends on), the
  recompiler or the tester require `civ3-tester all --scratch <dir>`, or at least the
  whole overrides suite (`civ3-tester --suites overrides`) and the full self-check
  (`civ3-tester selfcheck`). Other changes, such as platform input, display or the
  debug overlay, need only the appropriate build and tests of what they touch.
  Judge a run's speed by its "ran in" line; the rest may be waiting for the lock.
- **Don't end a turn** while a run you need is still going.
- **Decisions.** When one item needs a decision these rules don't cover, record it on
  its issue and keep working on the rest.

### Testing on Boat

Development stays local; Boat tests run only when requested. Create a private
sandbox with `boat new --name civ3-tests --no-env --ttl 7200`, then prepare it once:

```sh
tools/tests/boat.sh <sandbox-id> setup
```

This installs Ubuntu build dependencies and copies `game_gog/` (or `CIV3_DIR`)
separately from the source. The sandbox needs a current Rust toolchain, as Boat's
base image provides. Game files and caches stay under `/home/user/civ3-tests`,
outside Boat's disposable `/tmp` and `~/.cache`.

```sh
tools/tests/boat.sh <sandbox-id> check                         # GCC + Clang, ctest, golden check
tools/tests/boat.sh <sandbox-id> check --sessions=benchmark    # a shorter game check
tools/tests/boat.sh <sandbox-id> tester --suites overrides --filter '<group>'
tools/tests/boat.sh <sandbox-id> tester selfcheck
tools/tests/boat.sh <sandbox-id> all                           # the whole checkpoint suite
boat stop <sandbox-id>
```

Each run resumes the sandbox and uploads a fresh source snapshot, including
uncommitted changes and untracked files that Git does not ignore, without local
builds or `re/`. It builds and tests that copy while local editing can continue.
The existing tester takes the remote machine's heavy-run lock and uses its CPUs
at nice 19. Golden sessions use separate overlays and run without a GPU.
For a desktop check, use `[Presentation] Backend=renderer` in the file named by
`CIV3R_SETTINGS` and `SDL_RENDER_DRIVER=software`, with `CIV3R_HEADLESS=0` and
`SDL_VIDEO_DRIVER=x11`; Boat's desktop is `DISPLAY=:0`.

Results come back to `build-boat/<run>/`, including the source archive's SHA-256,
local HEAD and changes, the remote path, command and test log. The source stays in
the sandbox's run directory; `check` keeps its builds, and `all --keep` keeps the
checkpoint's builds. Stop it when finished; resume retains the assets and caches.

Reuse the sandbox ID in `build-boat/sandbox-id`. If its disk has expired, create a
new sandbox and run `setup` again.
Old run directories under `/home/user/civ3-tests/runs` can be removed after
collecting results; keep `game` and `cache`.

### Tools

- **Headless:** `SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy`.
- **Scripted input and screenshots:** `CIV3R_SCRIPT="2000 click 287 425; 5000 shot
  /tmp/x.png; 6000 quit"`, in 1024x768 screen coordinates.
- **The benchmark save:** copy `saves/benchmark_civ3complete.SAV` to
  `<overlay>/Conquests/Saves/Bench/bench.SAV` and write `<overlay>/Conquests/conquests.ini`
  as `[Conquests]` / `Latest Save=C:\Civ3\Conquests\Saves\Bench\bench` (CRLF line
  ends). The Load dialog then opens on it, as in the golden master's sessions: click 287 425
  twice, then 622 557, then 726 232.
- **Driving the game interactively** (`docs/ARCHITECTURE.md`, "Testing aids"):
  - Start it in the background with `CIV3R_DETERMINISTIC=1 CIV3R_CONTROL=<scratch>/ctl
    CIV3R_CONTROL_LOG=<scratch>/session.txt`.
  - Send steps with `civ3-tester control -s <scratch>/ctl -t 300 'click 287 425' 'wait idle'
    'shot <scratch>/a.png'`, and look at each screenshot before choosing the next steps.
  - Use waits, not guessed delays: `key RETURN; wait idle` ends a turn and returns at
    the next screen that wants input. A wait past `-t` is cancelled and prints the
    game's state. Animated screens ignore clicks until they finish (`wait 10000` first
    on the end-of-game Historical Ranking).
  - Replay a session with `CIV3R_SCRIPT=@<scratch>/session.txt`; end it with `quit`.
- **Golden master:** `CIV3R_DETERMINISTIC=1` with the `hash` script command;
  `civ3-tester golden` prints them, to compare against a baseline from the same
  machine, and hashes each session's autosave (its second argument keeps the saves;
  compare them with `civ3-tester savediff`). `civ3-tester golden check` plays a build
  tree's `Civ3Remaster` and `Civ3RemasterWithout` (or a `build` and a
  `-DCIV3_OVERRIDES=OFF` `build-off`) side by side and compares them.
- **`civ3-tester`** comes from `cargo build --release --locked -p civ3-tester
  --manifest-path tools/tester/Cargo.toml`. `tools/tests/tool.sh` runs its commands
  around the golden master (`golden`, `savediff`, `savedebug`, `control`) without
  building the generators.
- **The whole suite:** `civ3-tester all --scratch <dir>` builds and runs everything
  from its own tree with nothing kept (differential, self-check, game builds, ctest,
  golden master): a line per phase with its wall and CPU time, and one verdict.
- **Coverage:** `tools/tests/coverage.sh <build> <out>`, on a `-DCIV3_COVERAGE=ON` build,
  lists what the golden master's sessions run and the hand-written functions they miss.
- **Closing an area's issue:** set its subsystem's `done` or `rest` in
  `tools/tester/data/areas.toml`, then run `tools/tests/areas-issues.sh`, which checks
  them against `recomp report --check` and the issues' states on GitHub.
- **The shadow check:** `tools/tests/shadow.sh <build> <out> <function>,...`, on a
  `-DCIV3_SHADOW=ON` build, runs each named hand-written function beside its original at
  every call in the golden master's sessions and compares what they leave. Use it for
  functions whose tester worlds are hard to make (high in the call graph).
- **Recompiler instruction tests:** `civ3-tester --suites forms,edge,sweep,x87,blocks,funcs`,
  differential against the original code run on the CPU (`tools/tester/README.md`). The
  tooling's own unit tests: `cargo test --workspace --release --locked`, from `tools/tester`.

## Conventions

- C++20, tabs, comments that explain why rather than what, no placeholder TODOs.
- HLE APIs: `HLE_API("dll", Name, nargs) { ... A(i) ...; return eax; }` in
  `hle/src/<area>.cpp`. Guest memory goes through `hle::rd32`/`wr32` and `rc::gptr`.
- Game structures in hand-written code are typed views (`civ3/include/civ3/view.h`): a
  `Layout` struct with offset `static_assert`s and a view with a `CIV3_FIELD` per field,
  in `civ3/include/civ3/game/`. Never `auto` from a field.
- Hand-written game code lives in `civ3/`, uses the `CIV3_*` macros from
  `civ3/include/civ3/override.h`, and is listed with its address in
  `civ3/overrides.toml`. A code address it passes is a `recompiled = true` entry's
  `civ3::entries::<name>`. Check each one with the tester's `overrides` suite and with
  `civ3-tester golden check`.
- Recompiler failures show up at runtime as traps with a guest address and a host
  backtrace. The usual cause is a missed indirect-jump target, such as a switch table:
  see `resolve_switch` in `tools/tester/crates/recomp/src/cfg.rs`.
