# Running the checks

How to run the project's checks: the gate that a change must pass, the
instruments that answer other questions on demand, the machine's lock for
heavy work, shared build and test slots, prefix replay, and runs on Boat or
in a container. What tests
must hold to and which checks a change requires are `AGENTS.md`'s rules
("Testing"). How the aids inside the game work (scripted input, the control
socket, the hashes, and coverage) is `docs/ARCHITECTURE.md`, "Testing aids".

The last revision with the guest machine, static recompiler, and CPU-level
differential tester is tagged **`recompiler-final`**. If you ever need to
compare a native build against the old guest-machine oracle, check out
`recompiler-final` in a separate directory, build it there, and pass
`--oracle=<oracle-build>` to `golden check` or `golden mp check`.

The network checks run with `ctest --test-dir build -R '^net(_rust)?$'`.
They cover the Rust packet codec, peer roles, LAN discovery, and the
game-facing C++ API over loopback. Run the audio parser, sequencer, mixer,
and queue checks with `ctest --test-dir build -R "^audio_rust$"`. Run the
Rust runtime checks with `ctest --test-dir build -R "^core_rust$"`.
Run the movie color conversion, clipping, clock, and WAV tests with
`ctest --test-dir build -R "^movie_rust$"`.
Sanitizer builds also instrument the Rust platform and its
standard library, except with Apple's clang, whose AddressSanitizer runtime rejects
objects from other compilers: there only the C++ side of the bridge is instrumented. Install the sanitizer toolchain once with
`rustup toolchain install nightly --profile minimal --component rust-src`.
A compatible installed nightly can be selected with `CIV3_RUST_SANITIZER_TOOLCHAIN`.

## The gate

```sh
tools/tests/tool.sh golden gate [--no-build] [--full] [--fresh] [<GCC build> <Clang build>]
```

This is the single gate required before pushing changes to `civ3/`, `jgl/`,
or `tools/tester/` to `main` (`AGENTS.md`, "The gate"). It takes the heavy
lock once and checks:

- **Tooling unit tests:** `cargo test --workspace --release --locked` in
  `tools/tester`.
- **GCC build (`build` by default):** configure if absent, build, `ctest`
  (including `json_ban`, `ui_ban`, `globals_check` and their `_self` tests,
  platform/window/hook/lock/slot tests, and the `rule_tests_*` shards of all
  16 groups), all 134 single-player and 35 multiplayer session hashes, and all
  67 save round trips.
- **Clang build (`build-clang` by default):** the same.
- **Clang ASan+UBSan (`<Clang build>-address-undefined`):** build, `ctest`
  (excluding `json_ban`, already checked above, while keeping `json_ban_self`,
  `ui_ban`, `globals_check`, and their `_self` tests), and the 14-session
  sanitizer subset (or all 169 sessions with `--full`).
- **Clang MSan on Linux (`<Clang build>-memory`):** build, `ctest`, and the
  14-session sanitizer subset (or all 169 sessions with `--full`).
- **GCC ASan+UBSan (`--full` only, `<GCC build>-address-undefined`):** all 169
  sessions when `gcc` can link `-fsanitize=address,undefined` (or that build
  directory is already configured).

The curated 14-session sanitizer subset (9 SP and 5 MP: `mode_refresh`,
`benchmark`, `newgame`, `telepads`, `advisors`, `wondermovie`, `savedialog`,
`victory`, `scenario`, `lan`, `directip`, `refused`, where `newgame` and
`scenario` select both SP and MP) covers gameplay, UI, map generation, saves,
wonder-splash rendering, teleports, and ENet multiplayer.

### One pool of jobs

The checks are not phases run one after another but jobs in one pool
(`crates/golden/src/gate.rs`):

- The tooling tests and the builds of all trees start at once. A tree's
  `ctest`, its `golden verify --no-build`, and its `golden roundtrip
  --no-build` start as soon as that tree is built, beside every other tree's.
- Each job is a process with its output in a file of its own. A job that
  fails prints its output (ninja's from its first `FAILED:` edge, otherwise
  the last 200 lines, without progress lines), ends every other job and what
  they started, and the gate exits `FAIL`.
- The work inside the jobs (compiles, links, games, heavy tests) takes the
  machine's slots ("Shared build and test slots"), which keep all CPUs busy
  without overloading them. Inside a `verify`, multiplayer sessions play
  beside single-player ones.
- A phase line reads `g++ session hashes: PASS in 180.3s (765 CPU-s, 169 ran,
  0 reused; 4.7s to 185.0s)`: the wall span from its first job's start to its
  last's end (phases overlap), the CPU time its processes used, and how many
  checks ran or were reused. The receipt keeps the same figures.
- `golden stop` lets running jobs finish their current step and starts no
  more (`DRAINED`); `golden stop --now` and the watchdog end everything.

### Reuse of passes

A check that passed before under the same key passes again without running
(`crates/golden/src/reuse.rs`). Keys cover everything that decides a result:

| Check | Keyed by |
|---|---|
| A session, per tree | The session's definition and saves (`key.rs`), its expected lines in `golden-hashes.txt`, the executable, the install, the tool, the environment, the sanitizer, and whether the inputs key is comparable (the multiplayer handshake depends only on that and on equality) |
| A save's round trip, per tree | The save's content, the executable, the install, the tool, the environment |
| A tree's `ctest` | The source inputs key (its tests read the whole repository), the tree's build files (`build.ninja`, `rules.ninja`, `CTestTestfile.cmake`, `CMakeCache.txt`), the executable, the install, the tool, the environment, the arguments |

- **The executable** is keyed by what the linker recorded reading
  (`-Wl,--dependency-file`, which ninja keeps: `ninja -t deps Civ3Remaster`),
  each file by content (archives by their members' names and contents, not
  their dates), with the link command, the compiler driver and linker, the
  shared libraries `ldd` resolves, and whether a bundled `game/` is beside it.
  The stamp library `libbuild_stamp.a` is left out: it alone holds the commit
  hash and inputs key, which change with almost every commit, and no other
  object can include their headers. The list is written to
  `<build>/civ3-link-inputs/Civ3Remaster.txt`; content hashes are cached by
  file identity in `<build>/civ3-gate-hashes.txt`.
- **The install** is keyed by each file's path, size, and modification time;
  **the tool** by the sources of `tools/tester` and `tools/slot` with the
  `rustc` and `cargo` versions (`tool.sh` builds it from them); **the
  environment** by the variables that can change a result (`CIV3R_*` but the
  lock's and slots' own, `SDL_*`, `*SAN_OPTIONS`, `LD_*`, locale, `CIV3_DIR`).
- So a commit that changes only Markdown, only the stamps, or tooling outside
  `tools/tester` reuses every session and round trip; any change of a
  non-Markdown file reruns the four ctests; a change to `tools/tester` or
  to what an executable links reruns that executable's checks.
- A failed, drained, or killed check is never kept. A pass is kept only if the
  tree's executable key at the end of the run is the one it ran under, and a
  ctest pass only if the inputs key held and the run built the tree.
- Passes live in `${XDG_STATE_HOME:-~/.local/state}/civ3-results/<key>.pass`
  (plain `name = value`, shared across checkouts and worktrees); a hit
  refreshes a file's date, and beyond 40,000 files the oldest go.
- `--full` reuses like the default run. `--fresh` reuses nothing (and keeps
  what passes). A receipt is written only when every check either ran or was
  reused under its key.

Verdicts:

| Verdict | Exit | Meaning |
|---|---|---|
| `PASS in` | 0 | Every check passed or was reused on unchanged inputs; writes a `.gate` receipt |
| `PARTIAL in` | 3 | Checks passed, but `--no-build` skipped compiling or inputs changed mid-run; no receipt |
| `FAIL in` | 1 | A check failed |
| `DRAINED in` | 75 | `golden stop` drained heavy runs ("The heavy lock") |

### Sanitizer builds

Pass `-DCIV3_SANITIZER=<mode>` to CMake in a separate warm build directory (at
`-O1 -g1 -DNDEBUG` so builds stay fast and stack traces stay readable):

| Mode | Flags and scope | Notes |
|---|---|---|
| `none` (default) | Uninstrumented | Regular GCC and Clang builds |
| `address-undefined` | `-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all` | Works with GCC and Clang; `CIV3_GAME_FLAGS` keeps `-fwrapv` and adds `-fno-sanitize-signed-integer-overflow` because game arithmetic relies on two's-complement wrap. |
| `memory` | `-fsanitize=memory -fsanitize-memory-track-origins=2 -fno-omit-frame-pointer -fno-sanitize-recover=all` | Clang on Linux only. Builds and caches MSan-instrumented `libc++`/`libc++abi` (without `libunwind`, using host `libgcc_s`) via `cmake/MsanLibcxx.cmake` (override with `-DCIV3_MSAN_LIBCXX=<prefix>`), builds headless SDL3 from source, and configures FFmpeg with `--disable-asm`. |

Uninitialised-memory checking uses Clang MSan rather than Valgrind Memcheck:
on `sp/mode_refresh`, Clang MSan ran in 3.5s vs. 131.6s under Valgrind
`--track-origins=yes` (37.6x faster), with exact origin traces. Sanitizer
`ctest` phases exclude `json_ban` (`-E ^json_ban$`) because regular GCC and
Clang already run it and MSan-instrumented `std::regex` over the repository
takes over three minutes; `json_ban_self`, `ui_ban`, `globals_check`, and
their `_self` tests still run under every sanitizer.

Measured on a 24-thread Ryzen 9 9900X with warm builds (`golden gate`,
post-lock times):

| Run | Wall | What ran |
|---|---|---|
| Before the pool (phases one after another) | ~650s | Everything |
| `--fresh`, or a change to `tools/tester` | 162s | All 504 checks, about 3,340 CPU-s |
| No change | 0.8s | Nothing: 504 checks reused |
| A commit that changes only the stamps or only Markdown | 3.3–3.4s | Relinks after the stamp object; all reused |

A run with nothing reused is bound by the machine: its CPU time is about 139s
of 24 busy threads. The sessions of GCC and Clang (about 600 CPU-s each) and
the sanitizer trees' ctests (about 510 and 760 CPU-s) are most of it. The
longest single test is a shard of `rule_tests_ai_units`, about 30s under MSan.
Clang's sanitizer objects change with any edit of their source, even a
comment: DWARF 5 line tables hold each source file's MD5. Their sessions then
run again, which costs time but never reuses a wrong pass.

### Receipts

A passing `golden gate` run writes a receipt for the inputs it ran on, which
`tools/hooks/pre-push` requires for a push to `main`. Its key is the git tree
of the tree's content as it is on disk, tracked and untracked files excluding
ignored paths and Markdown files (`tools/hooks/inputs-tree.sh`): nothing in
the build, tests, or scripts reads `.md` files, while the rest of `docs/`
stays an input (as `json_ban` scans it). The same content gives the same key
as a commit, an uncommitted checkout, a `git archive` copy, or a Boat
snapshot, so a frozen copy's run counts for the commit of its inputs, and a
rebase that changes no input keeps its receipt. The key is taken under the
heavy lock before phases start and again at the end; if it changed, the run
exits `PARTIAL` (3) and writes no receipt.

In a git checkout the gate refuses to start (exit 2) while untracked files
that aren't ignored or Markdown are present, and lists them: they would be
part of the key, so the receipt would match no commit made without them.
Commit, delete, or ignore them (`.git/info/exclude` for local scratch files).

Receipts are plain `name = value` files in
`${XDG_STATE_HOME:-~/.local/state}/civ3-receipts/<key>.gate`, shared across
checkouts and worktrees (`tools/tester/crates/golden/src/receipt.rs`),
recording `key`, `kind = gate`, UTC `date`, `head`, `tool`, `mode`, compiler
versions, how many checks ran and were reused, and each phase's wall span,
CPU time, and counts. Boat's `gate` mode brings back its
receipt and installs it locally when its key matches the uploaded snapshot.

### The hooks

`tools/hooks/install.sh` sets `core.hooksPath` to `tools/hooks` in the
repository's shared configuration so every worktree runs its checkout's
hooks; CMake configure runs it automatically in a git checkout, leaving any
custom setting alone. The hooks need nothing built:

- `pre-push` refuses a push to `main` touching `civ3/`, `jgl/`, or
  `tools/tester/` without a `.gate` receipt for the pushed tip's key. Pushes
  to other branches pass.
- `pre-commit` (and `pre-merge-commit`) refuses staged paths under `re/`,
  `build*/`, `gen/`, or `game_gog/`, symbolic links, tracked files matched
  by `.gitignore`, files of 256+ bytes copied from the game install (except
  player saves in `Saves/`), and binaries over 256 KiB outside `saves/`.

The agents' `PreToolUse` hook (`.claude/settings.json`, `.codex/hooks.json`)
runs `tools/hooks/agent-bash.sh`, refusing `git commit --no-verify`/`-n`,
`git push`/`merge --no-verify`, and changes to `core.hooksPath`.
`tools/tests/hooks_test.sh` (ctest's `hooks`) tests the key, hooks,
`install.sh`, and `agent-bash.sh` on temporary repositories.

## The instruments

Most session-playing commands run via `tools/tests/tool.sh` (which builds
`tools/tester/crates/golden` on demand) and take the heavy lock:

- **Unit and rule tests (`ctest`):** `ctest --test-dir build
  --output-on-failure -j $(nproc)` runs platform, window, JGL, text,
  hook/lock/slot tests, `json_ban`, `ui_ban`, and `globals_check` (each with
  its `_self` self-test), and the 16 headless C++ rule-test groups
  (`civ3/test/rules/*_test.cpp`). Each group runs as one or more shards
  (`rule_tests_<group>` or `rule_tests_<group>_<i>`) so that no test is a
  long serial job: `rule_tests --group=<group> --shard=<i>/<n>` runs every
  `n`th of the group's tests from the `i`th (0-based), and
  `CIV3_RULE_TEST_SHARDS` in `CMakeLists.txt` gives each group's `n`. The
  `window_close_*` and `window_resize_*` tests are one per `case_<name>`
  function of `tools/tests/window_{close,resize}_test.cmake`.
  - Each `*_test.cpp` registers functions via
    `CIV3_RULE_TEST(group, fn_name, orig_addr, fn)`, loads committed saves
    from `saves/` through `Harness::load_save`, sets fixed RNG seeds, and
    checks outputs against `civ3/test/rules/expected/<group>.txt`.
  - A test of something that should hold on any world can start a Quick
    Start game on a generated world instead (`Harness::new_game(seed)`). Such
    a test may draw a new seed each run (the first-turn capitals test in
    `ai_test.cpp` does); it prints the seed with each failure, and
    `CIV3R_RULE_SEED=<seed>` repeats that world.
  - When adding a new rule-test source file or group, list it in
    `CIV3_RULE_TEST_SOURCES` and `CIV3_RULE_TEST_GROUPS` in `CMakeLists.txt`
    (`rule_tests_groups` verifies the list matches and that each group's
    shards run each of its tests once; `rule_tests_groups_missing` checks
    that it reports a missing group). Historical baseline
    expectations were recorded against the recompiled original binary
    (`recompiler-final`).
- **Tooling unit tests:** `cargo test --workspace --release --locked` in
  `tools/tester` (also run as the first phase of `golden gate`).
- **Committed session hashes (`golden verify` / `golden record`):**
  `tools/tests/golden-hashes.txt` holds the expected machine-independent
  hashes (`value hash`, `--unset` `save`, and `file` lines) for all 134
  single-player and 35 multiplayer sessions.
  - `tools/tests/tool.sh golden verify [--sp-only [--first-failure] |
    --mp-only] [--sessions=[sp/|mp/]<name>,...] [--passed=<file>] [--no-build]
    [build]` checks a single build against `tools/tests/golden-hashes.txt`. A
    bare name selects sessions of both kinds, `sp/` or `mp/` one kind;
    `--passed` lists the sessions that matched, for the gate's reuse. Before launching any game,
    it checks every session's definition and input-file SHA-256 key
    (`crates/golden/src/key.rs`) and fails if `golden-hashes.txt` is stale.
  - `tools/tests/tool.sh golden record [--oracle=<build>] [--no-build]
    [build]` replays all SP and MP sessions (optionally cross-checking
    against `--oracle=<build>` first) and rewrites
    `tools/tests/golden-hashes.txt` only if every session passes and no
    session definition or input save changed during playback.
  - The committed hashes cover gameplay and files. Screen hashes also depend
    on the renderer and host math. When editing UI or rendering code, compare
    `tools/tests/tool.sh golden [build]` against a pre-edit same-machine
    baseline.
- **Save round trip (`golden roundtrip`):** `tools/tests/tool.sh golden
  roundtrip [--saves=<name>,...] [--no-build] [--keep=<dir>] [-v] [build]`
  loads every `.SAV` in `saves/`, saves it again with no turn played, and
  compares the resaved file against the original (`crates/golden/src/roundtrip.rs`).
  The comparison strips heap-unset bytes (`save::UNSET` / `save::NEVER_SET`),
  the 17-byte empty turn-0 `RPLT` prepended by `replay::read`, and the narrow
  fields rewritten by load/save (header GUID, `GAME` `save_nonce`/`play_time`
  and `random` when `!(flags & keep_random_state)`, `CNSL` viewport/scroll,
  compacted `TILE` `unit` slots, boolean `UNIT` `selected`, `CITY`
  `hud_icons`, and trade-network/happiness fields recomputed by
  `rebuild_trade_network`). Every other byte must match.
  - **Manual check in the original game:** whenever save serialization or
    saved layouts change, copy a resaved file (`--keep=<dir>`) into a
    Windows/Wine install's `Conquests/Saves/`, load it in original
    `Civ3Conquests.exe`, end a turn, save again, and load that save back in
    `Civ3Remaster`.
- **Single-build golden run:** `tools/tests/tool.sh golden [--watch[=...]]
  [--sessions=...] [--memory] [--unset] [build [save dir]]` plays sessions
  from `tools/tests/golden-sessions.txt` (`golden list` prints them) and
  prints value, screen, save, and file hashes. With a save dir, keeps saves
  for `tools/tests/tool.sh savediff [--unset]`.
- **Two-build comparison (`golden check` / `golden mp check` / `golden seeds`):**
  - `tools/tests/tool.sh golden check [--oracle=<ref>] [--by-memory]
    [--sessions=...] [--no-build] [--keep=<dir>] [<candidate> <reference>...]`
    compares two builds side by side on single-player sessions.
  - `tools/tests/tool.sh golden mp check --oracle=<ref> [--sessions=...]
    [--no-build] [candidate]` (or `golden mp check <candidate> <reference>`)
    plays all multiplayer sessions (`tools/tests/mp-sessions.txt`, `golden mp
    list`) in three variants: all candidate, all reference, and candidate
    host with reference peers. Plain `golden mp [--keep=<dir>]
    [--game=<game>:<exe>] [build]` runs one play on a single build.
  - `tools/tests/tool.sh golden seeds [--seeds=<n>] [--first=<k>] <candidate>
    <reference>` compares map generation across `n` seeds (default 60).
- **Coverage (`tools/tests/coverage.sh`):** on a build configured with
  `-DCIV3_COVERAGE=ON`, `tools/tests/coverage.sh [--mp] [--sessions=...]
  <build> <out>` plays sessions with `COVERAGE_DIR=<out>` (writing
  per-session `.profraw` on Clang or `.gcda` trees on GCC). On Clang builds,
  it merges profiles with `llvm-profdata`, writes plain-text `llvm-cov
  report` summaries (`report.txt`, `functions.txt`), and matches functions
  against original hex addresses in comments and `tools/tests/unreached.txt`
  (`addresses.txt`).
- **Unreached-function inventory (`tools/tests/unreached.txt`):** records
  each function not reached by replays at `4504974a2` (#465) with its
  disposition (session, rule test, unreachable with original-code evidence,
  folded, or untested).
- **Speed (`tools/tests/bench.sh`):** `tools/tests/bench.sh <build> [session
  ...]` runs sessions one at a time (default 5 runs each) and prints median
  wall/CPU times and hashes. Deterministic sessions check the path
  search's memos against full computations (`docs/ARCHITECTURE.md`,
  "Remembered path-search work"); `CIV3R_SCAN_MEMO=on` trusts them as real
  time does, so the times match play, and `CIV3R_SCAN_MEMO=off` disables
  them.

## The heavy lock

Every `golden` session runner (`golden`, `golden verify`, `golden roundtrip`,
`golden check`, `golden mp`, `golden seeds`, `golden gate`) takes the
machine's lock for heavy work (`crates/golden/src/heavy.rs`) before starting,
and runs at nice 19. A second run waits. It is an `flock` on
`/tmp/civ3r-heavy-<uid>.lock` with a per-pid
register in `/tmp/civ3r-heavy-<uid>.d/`.

- `tools/tests/tool.sh golden lock --status` lists the holder, waiters, and
  drain status.
- `tools/tests/tool.sh golden lock [--writes <dir>]... <what> -- <command>...`
  runs an arbitrary command under the lock (used by `tools/tests/heavy.sh`
  and `tools/tests/heavy-build.sh`).
- **Watchdog:** on Linux, checks available memory (`CIV3R_MEM_FLOOR_MB`,
  default 1/20 of RAM, min 1 GiB), memory pressure (`CIV3R_MEM_PRESSURE`,
  default 40%), and free disk space (`CIV3R_DISK_FLOOR_MB`, default 4096 MiB)
  once a second; ends the run with exit 74 if a limit trips for 3 seconds
  (0 disables a limit). On macOS, only the disk floor applies.
- **Stopping:** `tools/tests/tool.sh golden stop` writes a drain marker so
  running jobs finish their current step and exit 75 (`DRAINED`); `golden
  stop --now` terminates holder and waiters immediately; `golden resume`
  clears the marker.
- **Session timeout:** `CIV3R_SESSION_TIMEOUT` (default 1800 s, 0 disables)
  kills any hung game process.

## Shared build and test slots

On Unix build hosts, CMake builds a small host launcher (`civ3-slot`) and
keeps it in the shared build cache. It uses the same per-user
`/tmp/civ3r-slots-<uid>/` pool as golden playback across worktrees. The
launcher admits individual jobs even when Ninja or CTest explicitly asks
for more parallelism. Direct ccache hits bypass it. If the launcher's path
contains spaces, the launcher wraps ccache and its hits also take a slot.

- A compiler invocation, a rule or window test, a single-player replay, or a
  whole multiplayer replay takes one slot: the harness steps one game at a
  time, so a play's games together use about 0.6 of a CPU (107 CPU-s over
  179 s of the 35 sessions' play). A normal link takes two.
- Each multiplayer play holds a block of 32 ports between 20000 and 32767 by
  an flock in `/tmp/civ3r-ports-<uid>/` (below Linux's and macOS/Windows's
  ephemeral port ranges, and avoiding `/proc/sys/net/ipv4/ip_local_port_range`
  on Linux), taking only a block whose ports all
  bind, so plays of any process, tree, or worktree never share ports.
  `net_test` likewise holds one of 10 windows of 1000 ports from 10000. Release links and
  `bench.sh` reserve the whole pool. The release linker uses the slot count
  to size its LTO worker pool. Benchmark timing and CTest's heavy test
  timeouts start after admission.
- Each job keeps its slot descriptors open through exec. The kernel releases
  the locks when the last holder exits, including after a kill. `golden stop`
  stops golden runs at their drain points while bare builds keep using the pool.
- `CIV3_BUILD_SLOTS` enables the CMake launchers (ON on Unix hosts, OFF on
  Windows). `CIV3R_SLOTS` sets the pool size at run time, falling back to
  `CIV3R_JOBS` when set. The default is the smaller of online CPU count and
  one slot per 1,536 MiB after reserving 2,048 MiB, with a minimum of one
  slot. `CIV3R_SLOTS=0` disables the pool for the invocation.
- A first request (`civ3-slot --first`, or a prefix replay's root taking a
  slot for a suffix) waits ahead of the other single-slot jobs: while one
  waits, they don't take a freed slot.
- On Linux, the launcher stops admitting jobs above slot zero when
  `MemAvailable` is below 2 GiB or 10% of RAM, whichever is greater.
  Multi-slot jobs can still run alone once the pool is idle.
  `CIV3R_SLOT_MEM_FLOOR_MB` overrides that floor in MiB (0 disables the check).
- Use the same budget across processes sharing a pool. `CIV3R_SLOT_DIR`
  gives isolated tests a separate private directory on a local filesystem.
  Keep the pool files in place while jobs are using them.

## ccache

On Unix hosts, builds compile through ccache where it is installed
(`-DCIV3_CCACHE=OFF` disables it). They use the
project's own cache, `ccache/` in the build cache (`CIV3_CCACHE_DIR`, by
default `~/.cache/civ3-remaster/ccache`), limited to `CIV3_CCACHE_SIZE`
(default 10 GiB, about a dozen commits' objects for all five gate
configurations), so other projects neither share nor evict it. Paths in
arguments and debug information are relative, so every build directory and
worktree at the same inputs shares its objects. Precompiled-header compiles
are cacheable: the launcher sets `pch_defines,time_macros` sloppiness, GCC
compiles with `-fpch-preprocess`, and Clang with `-fno-pch-timestamp`. Its
statistics: `CCACHE_DIR=~/.cache/civ3-remaster/ccache ccache -s`.

## Prefix replay

On Linux, headless single-player runs (`golden`, `golden verify`, `golden
check`, `golden seeds`) share deterministic script prefixes by default
(`CIV3R_PREFIX_REPLAY=0` disables it). Sessions sharing executable, options,
save, INI, and initial steps are grouped (`units` in
`crates/golden/src/play.rs`). A quiescent single-threaded root executes the
common prefix and forks private suffixes with copied overlays, independent
file descriptors, and disabled D-Bus. With the shared slot pool, the suffixes
play side by side: the first in the root's slot and each other once the root
takes a slot of the pool for it, ahead of other single-slot jobs, so a group
takes about as long as its longest session, and groups start before the
sessions that play alone. Without the pool (`CIV3R_SLOTS=0`), the root plays
them one after another and groups are cut into chains of at most
`jobs / (2 * workers)` sessions. Watch mode, coverage, value dumps, and
unknown `CIV3R_*` variables automatically fall back to fresh processes.
`CIV3R_PREFIX_CROSSCHECK=1` replays every branched session fresh as well
and fails on any disagreement.

## Boat

When explicitly requested (`AGENTS.md`, "Testing on Boat"),
`tools/tests/boat.sh <sandbox-id> <mode> [arguments]` uploads a fresh source
snapshot (tracked and untracked non-ignored files, never local builds or
`re/`), runs detached on the sandbox under its own lock, streams output, and
downloads results to `build-boat/<run>/`:

| Mode | What it runs |
|---|---|
| `setup` | One-time apt packages, the nightly Rust toolchain for sanitizer builds, and upload of the game install (`CIV3_DIR` or `game_gog`). |
| `gate [--full]` | `civ3-golden golden gate` on warm sandbox builds (`build-gcc`, `build-clang`); brings back the `.gate` receipt and installs it locally if its key matches the uploaded snapshot. |
| `verify [args]` | Clang build, `ctest`, and `civ3-golden golden verify --no-build`. |
| `collect <run>` | Re-attaches to an existing detached run, fetches results, and installs any passing receipt. |

Files persist under `/home/user/civ3-tests` on the sandbox.

## Containers

`tools/tests/container.sh <arm64|amd64> <command>` builds and tests inside a
Fedora 45 container (ARM64 via `qemu-user-static`, AMD64 natively) so both
architectures share identical system library versions:

- `image`: build the container image (once)
- `rpms`: list installed package versions
- `golden`: configure, build, `ctest`, and `golden`
- `verify [args]`: configure, build `Civ3Remaster`, and `golden verify`
- `shell`: interactive shell in the container

`golden` and `verify` acquire the host's heavy lock and clean up the
container on exit or signal.
