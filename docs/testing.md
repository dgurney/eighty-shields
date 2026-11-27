# Running the checks

How to run the project's checks: the gate that a change must pass, the
instruments that answer other questions on demand or make data the tests read,
the machine's lock for heavy work, the agents' stop hook, profiling, prefix
replay, verified checkpoints, and runs on Boat or in a container. What tests must hold to and
which checks a change requires are `AGENTS.md`'s rules ("Testing"). The
differential tester's specification is `tools/tester/README.md`; how the aids
inside the game work (scripted input, the control socket, the hashes, the
audits, coverage and the shadow check) is `docs/ARCHITECTURE.md`, "Testing
aids".

## Comparing the native branch with main

Keep a separate checkout of `main` and its warm build. Update that checkout
when `main` moves. From the native checkout, run both checks with the path
to that build (here `../civ3-main/build`):

```sh
tools/tests/tool.sh golden check --oracle=../civ3-main/build build
tools/tests/tool.sh golden mp check --oracle=../civ3-main/build build
```

Each command builds `Civ3Remaster` in both directories and runs the sessions
against the candidate's install. The multiplayer check plays each session with
all candidate processes, all oracle processes, and a candidate host with oracle
peers. Commit `3615c7e5b` is the native build verified with protocol 2 against
`main`. Later native builds use protocol 3 and refuse a protocol 2 peer. Use
`golden verify --mp-only` to check these builds against the recorded sessions.
For builds speaking the same protocol the harness supplies a shared network build key. The
session for rejecting a different build still overrides its peer's key. Pass
the same main build on both sides to check the harness itself.

The native Cargo workspace builds the golden tool (`civ3-golden` and
`civ3-tester`) with Rust. The differential tester runs in the main checkout.

## The gate

Which checks a change requires, by kind of change, is `AGENTS.md`'s table
("Testing"). This section says what the whole suite runs.

```sh
civ3-tester all --scratch DIR [--game DIR] [--cxx COMPILER] [--fresh-ffmpeg] \
    [--dependencies DIR] [--keep] [--skip PHASE,...]
```

runs the whole suite from this program's tree, with nothing kept between runs:
the differential tests, the self-check, the game's two builds, their unit tests
and the golden master, side by side under the machine's lock
(`tools/tester/crates/tester/src/all.rs`). Its phases:

| Phase | What it runs |
|---|---|
| `differential` | `civ3-tester` with its default suites (all of them), in the self-check's build directory once the self-check has compiled, so it takes the hand-written objects the self-check compiled |
| `selfcheck` | `civ3-tester selfcheck` |
| `configure` | CMake, `RelWithDebInfo` without `-g` (`-O2 -DNDEBUG`: the code a player's build runs, which the golden master judges), ccache off |
| `build` | `ninja all Civ3RemasterWithout`: the build with overrides and the one without |
| `ctest` | the game's unit tests |
| `golden` | `golden check --no-build` of the two executables, with prefix replay off: a fresh process for every session, and the call guard on in the one with overrides (`docs/ARCHITECTURE.md`, "What a hand-written function keeps") |
| `multiplayer` | `golden mp check --no-build`: the multiplayer harness's sessions with, without and mixed (below, "The instruments") |
| `unit` | the tooling's `cargo test --workspace --release --locked` and `tools/tests/verify_test.py`, the verification's mutation probes |

It prints one line per phase as it ends, with its wall and CPU time, then one
verdict, with the logs' folder:

| Verdict | Exit | What it means |
|---|---|---|
| `PASS in` | 0 | every phase ran and passed on inputs that stayed the same; it names its receipt (below) |
| `PARTIAL in` | 3 | the phases that ran passed, but some were skipped (`--skip`, named), or the inputs changed while it ran: no receipt |
| `FAIL in` | 1 | a phase failed |
| `DRAINED in` | 75 | `golden stop` drained the heavy runs ("The heavy lock") |

 `DIR/civ3-all` holds
everything and is emptied first; all but its logs go at the end, unless
`--keep`. It compiles with `$CXX`, else `clang++` where it is, else `c++`:
one compiler, so the second compiler's build is a build of its own
(`AGENTS.md`, "Build and run"); Boat's `check` builds with both (below). FFmpeg's
pinned libraries come from the user's cache unless `--fresh-ffmpeg`.
`--dependencies DIR` takes the frozen dependency sources of a verified
checkpoint (below). Full checkpoints retain `logs/timeline.tsv` with phase
start/end, user/system CPU, largest process RSS, faults and block I/O. Lock
wait precedes that timeline.

When a completed run can be reused for a commit, and how to freeze its inputs
while editing goes on, is `AGENTS.md`, "Checkpoints"; a verified checkpoint
(below) is a run whose reuse a receipt proves.

### The gate with committed expectations

```sh
tools/tests/tool.sh golden gate [--no-build] [--full] [<GCC build> <Clang build>]
```

The command builds with GCC and Clang, runs ctest, checks the committed hashes
of the 132 single-player and 35 multiplayer sessions, round-trips every save,
and runs the sanitizer builds (`<Clang build>-address-undefined` and, on Linux,
`<Clang build>-memory`). It takes the heavy lock once and prints the time for
each phase and a final `PASS in` or `FAIL in`. The default build directories
are `build` and `build-clang`. The command configures absent directories,
checks the compiler family and `CIV3_SANITIZER` setting for each build, and
runs `ctest` and the curated 14-session sanitizer subset (9 SP and 5 MP:
`mode_refresh`, `benchmark`, `newgame`, `telepads`, `advisors`, `wondermovie`,
`savedialog`, `victory`, `scenario`, `lan`, `directip`, `refused`, where
`newgame` and `scenario` select both SP and MP). Pass `--full` before merging
to run all 167 sessions under Clang ASan+UBSan, Clang MSan on Linux, and GCC
ASan+UBSan (`<GCC build>-address-undefined`) when `gcc` can link
`-fsanitize=address,undefined` (or that build directory is already configured).

This gate compares results with committed expectations. Paths that no test
exercises and effects that none of the checks observes can escape it.
The `army_attacker_switch` combat case catches an omitted pause when the
attacker changes. A one-millisecond change to the pause between rounds
changes step 2 of `goldenbattle`.
The full measurement is tracked in #466.
`golden gate` writes no receipt.

### Sanitizer builds

Pass `-DCIV3_SANITIZER=<mode>` to CMake in a separate warm build directory (at
`-O1 -g1 -DNDEBUG` so builds stay fast and stack traces stay readable):

| Mode | Flags and scope | Notes |
|---|---|---|
| `none` (default) | Uninstrumented | Regular GCC and Clang builds |
| `address-undefined` | `-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all` | Works with GCC and Clang; `CIV3_GAME_FLAGS` keeps `-fwrapv` and adds `-fno-sanitize=signed-integer-overflow` because game arithmetic relies on two's-complement wrap. Third-party `enet` narrows out `null,object-size,shift-base` (`protocol.c:627, 631, 1021, 1031`). |
| `memory` | `-fsanitize=memory -fsanitize-memory-track-origins=2 -fno-omit-frame-pointer -fno-sanitize-recover=all` | Clang on Linux only. Builds and caches MSan-instrumented `libc++`/`libc++abi` (without `libunwind`, using host `libgcc_s`) via `cmake/MsanLibcxx.cmake` (override with `-DCIV3_MSAN_LIBCXX=<prefix>`), builds headless SDL3 and FreeType from source, and configures FFmpeg with `--disable-asm`. |

Uninitialised-memory checking uses Clang MSan rather than Valgrind Memcheck: on
`sp/mode_refresh`, Clang MSan ran in 3.5s vs. 131.6s under Valgrind
`--track-origins=yes` (37.6x faster), with exact origin traces. Sanitizer
`ctest` phases exclude `json_ban` (`-E ^json_ban$`) because regular GCC and
Clang already run it and MSan-instrumented `std::regex` over the repository
takes over three minutes; `json_ban_self` still runs under every sanitizer.

Measured wall times on a 24-thread Ryzen 9 9900X (warm builds, `--no-build`):

| Phase | Per-push (`golden gate`) | Pre-merge (`golden gate --full`) |
|---|---|---|
| `g++` (`ctest`, 167 sessions, 67 round-trips) | 115s | 115s |
| `clang++` (`ctest`, 167 sessions, 67 round-trips) | 110s | 110s |
| `clang++ address-undefined` (`ctest` + sessions) | 106s (14 sessions) | 240s (167 sessions) |
| `clang++ memory` (`ctest` + sessions) | 166s (14 sessions) | 355s (167 sessions) |
| Total (`golden gate` without GCC ASan+UBSan) | ~500s | ~820s |
| `g++ address-undefined` (`ctest` + 167 sessions, when `libubsan` is present) | — | ~1,190s (281s + 910s) |

### Measuring the recorded checks with planted bugs

```sh
tools/tests/tool.sh mutations <new scratch directory> [--from=PLANT] [<function> ...]
```

This experiment uses the applicable selfcheck plants (#466). The native
branch omits changes to x86 register contents, argument cleanup, stack-slot
ownership and the trim loop's read before the start of its string. Native
calls use the host ABI and the trim loop stops at its first byte.

The experiment archives `HEAD` into the new directory, builds with
coverage, and checks the baseline against the
recorded expectations. It builds the game and rule tests with one change at
a time. For a bug it tries rule cases registered under the plant's function
first, then up to `CIV3R_JOBS` of the shortest replays that reached that exact
entry in the baseline. If those pass, it runs rule groups and remaining
sessions that reached entries in the changed source file, followed by the save
round trips. A replay that could not finish during the first check is still
eligible for the later run. Rule groups run in batches of up to `CIV3R_JOBS`,
each with its own overlay. Each group stops after its first failing fixture.
The first failing group in the batch's sorted order is the verdict.
Single-player verification shares fixture prefixes across the selected
sessions and stops starting replay work on the first hash mismatch. Started
replays finish. Multiplayer verification stops between batches.
A replay also catches the mutation if both attempts report the same game
fault or the same unexpected outputs from a completed game. A rule group or
replay that crashes on native code must reproduce the fatal signal. Timeouts
and processes killed by the harness are excluded. An incomplete
rule group or replay batch leaves the other checks eligible to catch the
mutation. A timeout or other runner error leaves the plant unmeasured if no
check catches it. A save round trip counts when the comparison reports a
difference in the saved data.
A multiplayer session that kills a client can lose its coverage log and is
always considered. Harmless changes go through all the checks.

The command takes the heavy lock and prints a TSV with the commit, each
change, and the first check that fails, `none` if every selected check passes,
or `unmeasured` for a build or repeat playback failure. It continues
with the remaining plants and exits with status 2 if any could not be
measured. Logs stay in the scratch directory. Use the matching checkout's
tester binary and set `CIV3_DIR` to the install when it is outside `game_gog/`.
After an interruption, pass `--from=PLANT` with the first unfinished plant's
number and a new scratch directory. Use the same source revision and build
settings so the results can be combined. The command checks the baseline again
and keeps the original plant numbers in its output.

### Receipts

A passing run of the gate leaves a receipt for the inputs it ran on, which the
pre-push hook asks of a push to `main` (below). Its key is the git tree of the
tree's content as it is on disk, tracked and untracked files but not ignored ones,
without the Markdown files (`tools/hooks/inputs-tree.sh`): nothing of the build, the
tester, the scripts or their tests reads a `.md` file, and the rest of `docs/` stays
an input, as `json_ban` reads it. The same content has the same key as a commit, as
an uncommitted checkout, as a `git archive` copy and as Boat's snapshot, so a run of
a frozen copy counts for the commit of its inputs, and a rebase that changes no input
keeps its receipt. The key is taken when a run holds the heavy lock and again at its
end; where they differ, the inputs changed under it and it leaves none. So a scratch
directory inside the checkout must be an ignored one (`build-all/`, as `/build*/`).

The receipts are `name = value` lines in
`${XDG_STATE_HOME:-~/.local/state}/civ3-receipts/<key>.<kind>`, shared by every
checkout and copy (`tools/tester/crates/tester/src/receipt.rs`): the key, the kind,
the date, the commit of the tree where it is a checkout, the tester, the compiler,
the game install's files with the MD5s the tester accepted, and for `all` each
phase's wall time. The kinds:

- `all`: a `PASS` of `civ3-tester all`, also in its `logs/receipt.txt`.
- `overrides`: a passing run of the overrides suite (`--suites overrides`, or the
  default suites) that nothing narrows or weakens: no `--filter`, `--corpus`, `-D`,
  `--ignore-known-counts` or `--again`, and the default states, instances, blocks,
  functions and seed.
- `selfcheck`: a passing `civ3-tester selfcheck` with the same defaults.

The gate is met for a key by an `all` receipt, or by both an `overrides` and a
`selfcheck` one. `all`'s differential and self-check phases leave those two as well.
Boat's `all` and `verified` modes bring back the receipt of the sandbox's `all`
(`all/receipt.txt` and `verified/logs/receipt.txt` of the results, the original
run's where `verified` reused its evidence); `boat.sh` keeps a passing run's in the
local receipts where its key is the one of what it uploaded, which `source.txt`
records as `inputs:`.

### The hooks

`tools/hooks/install.sh` sets `core.hooksPath` to `tools/hooks` in the
repository's shared configuration, so each worktree runs its own checkout's hooks,
and registers the generated data files' merge driver ("Generated data files"
below); configure runs it in a git checkout, and leaves a setting that holds
something else as it is, saying so. Its settings are a list, one a line. The hooks need
nothing built:

- `pre-push` refuses a push to `main` whose changes against what the remote has
  touch `civ3/`, `jgl/`, `hle/`, `runtime/` or `tools/tester/` without the gate's
  receipts for the pushed tip's key, naming the key, the receipts it has and the
  runs that make them. Pushes to other branches pass.
- `pre-commit` (and `pre-merge-commit`, for a merge's commit) refuses a staged path
  under `re/`, `build*/`, `gen/` or `game_gog/`, a symbolic link, a tracked file that
  `.gitignore` matches (which would give a copy without git another key), a file of
  256 bytes or more with the bytes of a file of the game install (`CIV3_DIR`, else
  `game_gog`; the player's saves in its `Saves/` excepted; skipped without an
  install), and a binary over 256 KiB outside `saves/`,
  `tools/tester/data/ranges.bin` and `tools/tester/data/*.meta`. Where this
  checkout's recompiler is built (`tools/tester/target`), it also refuses a staged
  generated data file whose seal fails; otherwise ctest and the tester do.

The agents' `PreToolUse` hook of their shell tool (`.claude/settings.json`,
`.codex/hooks.json`) runs `tools/hooks/agent-bash.sh`, which refuses a command line
that runs `git commit` with `--no-verify` or `-n`, `git push` or `git merge` with
`--no-verify`, or sets or unsets `core.hooksPath` (`git -c`, `--config-env`, `git
config`, `GIT_CONFIG_*`). It reads the words as the shell splits them, so a
message, a here-document or an `echo` that names them passes; it misses aliases,
scripts that run git and commands made at run time. Codex runs its `PreToolUse`
hook for shell commands and unified exec, but not for every tool, and only once
its `/hooks` has trusted it, as for the stop hook. A check that fails refuses
nothing. `tools/tests/hooks_test.sh` (ctest's `hooks`) checks the key, the hooks,
`install.sh` and the agents' hook on repositories of their own.

### Generated data files

`tools/tester/data/kept.toml` (`tools/tests/kept.sh`), `ranges.bin`
(`tools/tests/ranges.sh`) and the `.meta` files (`recomp trim-ghidra`,
`docs/re/install.md`) are written by their generators, never by hand
(`tools/tester/crates/recomp/src/seal.rs`). Each carries a seal: its generator's
name and version, and the SHA-256 of the rest of the file. kept.toml and
ranges.bin also record the game binaries they were made from, which must be
the metadata's, and each session's definition when it was audited or recorded
(the part of the stack audit's cache key that the repository gives:
`crates/golden/src/key.rs`). `recomp sealed` (ctest's `sealed`, and every
tester run at its start) fails on a file whose seal is not of its content, of
another version of its generator, or of other game binaries, naming the command
that writes it again; it notes, without failing, the sessions a file is stale for
(added, changed or gone since), as a committed save or session needs no new
audit or recording. `tools/tests/kept.sh --check` and `tools/tests/ranges.sh
--check` check one file. Nothing seals a file as it is: `recomp sealed
--convert` sealed the files of before the seal once, and only those, by their
digests.

Git merges them with their generators once `install.sh` has run: `.gitattributes`
gives them `merge=recomp`, `tools/hooks/merge-driver`, which runs `recomp merge3`
on the ancestor's, ours and theirs, in a rebase too, and seals the result. The
record of real values merges as the union of what each side added to the
ancestor's, the ancestor's counted once; kept.toml and the metadata merge
entry by entry, by function (and jump). Where both sides changed one entry
differently, or corrected one field's layout differently, the driver says so and
leaves the file in conflict, as ours: take one side and run its generator.
Without the driver git merges them as before, the binary ones in conflict.
`tools/tests/merge_test.sh` (ctest's `merge_drivers`) merges and rebases two
branches of a repository of its own, whose files the real recompiler writes.

## The instruments

Each answers one question, on demand, or makes data that the tests read. The
filtered runs, the instruction suites, the unit tests and the golden check are
parts of the gate run on their own. Most play the golden master's sessions, and
so take the machine's lock.

- **Filtered tester runs:** `civ3-tester --suites overrides --filter '<group>'`,
  for the groups a change touches while working; `--again` runs the same tests
  again after each edit of a hand-written file (`tools/tester/README.md`,
  "Running").
- **The recompiler's instruction suites:** `civ3-tester --suites
  forms,edge,sweep,x87,blocks,funcs`, which `all`'s differential phase runs among
  the rest: the lifted code against the original run on the CPU
  (`tools/tester/README.md`, `docs/recomp-verification.md`).
- **The tooling's unit tests:** `cargo test --workspace --release --locked`, from
  `tools/tester`, which `all`'s unit phase runs.
- **The golden master's hashes:** `civ3-tester golden [build dir [save dir]]`
  plays the sessions (`tools/tests/golden-sessions.txt`; `golden list` prints
  them) and prints their hashes. The value hashes, the saves hashed without
  their unset bytes (`--unset`), and the Hall of Fame and campaign record files
  (`HighScores.cv3`, `CampaignRecord.hof`) are the same across machines and
  compilers — verified across all 123 single-player and 10 multiplayer sessions
  on x86-64 Linux (GCC and Clang), arm64 Linux, and macOS on Apple silicon
  (#457). Memory hashes (`--memory`) remain machine- and build-specific. Screen
  hashes also matched across those four setups (FreeType 2.14.3 on Linux and
  2.15.0 on macOS, using the fixed-point TrueType v35 interpreter), though they
  still depend on FreeType's rasterizer and build options (and host `libm`
  `std::sin` during the Historical Ranking animation in
  `civ3/ui/rank_view.cpp`), so they are not guaranteed across arbitrary library
  versions. The second argument keeps the saves, which `civ3-tester savediff`
  compares (`docs/ARCHITECTURE.md`, "Testing aids").
- **The golden check on its own:** `civ3-tester golden check` plays a build
  tree's `Civ3Remaster` and `Civ3RemasterWithout` (or a `build` and a
  `-DCIV3_OVERRIDES=OFF` `build-off`) side by side and compares them, as the
  gate's golden phase does, but on the build trees given, which it brings up to
  date first unless `--no-build`, and with prefix replay on (below). The
  executable with overrides plays with the call guard on; `--no-scribble` leaves
  it off, as does `--by-memory`, whose memory hashes cover the stack
  (`docs/ARCHITECTURE.md`, "What a hand-written function keeps").
- **The multiplayer harness:** `civ3-tester golden mp check [--sessions=...]
  [build]` plays each session of `tools/tests/mp-sessions.txt` (`golden mp list`)
  three times: every game with hand-written code, every game without, and the host
  with and the others without, which shows that the two builds speak the same
  protocol; it compares each game's value and screen hashes and saves, as `golden
  check` does for one game. The games run on this machine in deterministic mode,
  each with its own overlay, control socket and ports, and the harness sends one
  step to one game at a time, so a session depends on its steps alone
  (`docs/ARCHITECTURE.md`, "Testing aids"; `crates/golden/src/mp.rs`). Plain
  `golden mp [--keep=<dir>] [build]` prints the hashes of one play with
  `Civ3Remaster`, and `--game=<game>:<executable>` gives a game another one, such
  as a wrapper that runs a build of another machine. A play takes a few seconds,
  so the gate runs it (`multiplayer`).
- **Functions no replay reached (`tools/tests/unreached.txt`):** each
  hand-written function that no session reached at 4504974a2 (#465), with the
  session or rule case that reaches it since, the original-code evidence that
  no game can, `folded` where the hand-written code does its work inline, or
  `untested` with what reaching it needs. It is plain text so that it survives
  step 5 (#445), where the compiler's coverage replaces `coverage.sh`'s
  measure.
- **Committed expected session hashes (`golden verify` / `golden record`):**
  `tools/tests/golden-hashes.txt` holds the expected machine-independent hashes
  (`value hash`, `--unset` `save`, and `file` lines, verified across x86-64 GCC,
  x86-64 Clang, arm64 Linux, and macOS Apple silicon in #457) for all 123
  single-player and 10 multiplayer sessions.
  - `civ3-tester golden verify [--sp-only | --mp-only] [--sessions=<name>,...]
    [--no-build] [build]` (also via `tools/tests/tool.sh`) checks a single
    `Civ3Remaster` build against `tools/tests/golden-hashes.txt` under the heavy
    lock, with no recompiler and no second build. Before starting any game, it
    checks each selected session's definition and input-file SHA-256 key
    (`crates/golden/src/key.rs`) and fails with a staleness message if a session
    script or save changed since recording; on a hash difference it names the
    session and step.
  - `civ3-tester golden record [--no-build] [--no-scribble] [build]` runs
    `golden check` and `golden mp check` against `Civ3RemasterWithout` and
    updates `tools/tests/golden-hashes.txt` only if both pass. The file lives in
    `tools/tests/` rather than `tools/tester/data/` and uses per-session
    definition keys instead of `recomp sealed` so it survives step 5 (#445) when
    `crates/recomp` is removed. Screen hashes are not committed (they depend on
    FreeType and host `libm`); when editing UI or rendering code, compare
    `golden [build]` against a same-machine baseline taken before the edit.
- **Map generation from many seeds:** `civ3-tester golden seeds`, beyond the
  golden master's six maps (`docs/ARCHITECTURE.md`, "Testing aids").
- **Save round trip:** `civ3-tester golden roundtrip [--saves=<name>,...]
  [--no-build] [--keep=<dir>] [-v] [build]` (also via `tools/tests/tool.sh`)
  loads every `.SAV` in `saves/` with one build, saves it again with no turn
  played, and compares the resaved file against the original under the heavy
  lock (`crates/golden/src/roundtrip.rs`). It needs no recompiler and no second
  build. All 64 saves currently round-trip unattended (the hot-seat save
  `hotseat_vikings_3400bc.SAV` dismisses its turn-handoff dialog first). The
  comparison strips heap-unset bytes (`save::UNSET` / `save::NEVER_SET`), the
  17-byte empty turn-0 `RPLT` that `replay::read` (`civ3/game/replay.cpp:335`)
  prepends on load (verifying `RPLS` turn count increased by 1 and the exact
  prepended bytes), and the narrow fields that loading and saving rewrite by
  design: the header GUID (`0x0e..0x1d`), `GAME` `save_nonce` (bounded to
  `0..1023`) / `play_time` (and `random` only when `!(flags &
  keep_random_state)`), `CNSL` viewport bounds and scroll, compacted `TILE`
  `unit` slots (the last `UNIT` record placed on each tile supplies its head),
  boolean `UNIT` `selected` (at most one unit selected), `CITY` `hud_icons`,
  and the trade-network / happiness fields recomputed on load by
  `rebuild_trade_network` (`CITY` `resources` and `unhappiness`, `CTZN` `mood`
  for citizens who work and do not resist,
  and active players' tradable-resource entries of `LEAD` post-block
  `unknown_1614` / `spare_resources`). Every other byte in every record must
  match.
  - **Manual check in the original game:** `golden roundtrip` checks that the
    remaster reads and writes its own format consistently, not that the
    original `Civ3Conquests.exe` still accepts the file after layout or
    serialization changes (especially when migrating away from guest-memory
    layouts in step 4). Whenever save serialization or `SavedRange` layouts
    change, copy a resaved file (`--keep=<dir>`) into a Wine/Windows install's
    `Conquests/Saves/` folder, load it in the original `Civ3Conquests.exe`, end
    at least one turn, save again, and load that save back in the remaster.
- **Rule-logic unit tests (`rule_tests`):** headless C++ unit tests of
  hand-written game rules in `civ3/test/rules/*_test.cpp`, checked by ctest's
  `rule_tests` target without a window, a golden session, or the recompiler.
  - **Test sources:** each `*_test.cpp` registers functions via
    `CIV3_RULE_TEST(group, fn_name, orig_addr, fn)` (naming the original
    `Civ3Conquests.exe` address per decision 1 of #440), loads committed real
    saves from `saves/` through `Harness::load_save`, sets up reachable game
    states using only step 2's interfaces (typed views, accessors, `civ3::direct`,
    and `civ3::Scratch*`), fixes both RNG seeds (`set_game_rng`, `set_crt_rng`),
    and records outputs and post-call RNG state via `Harness::check`. Test
    sources must contain no `rc::` names or guest addresses as values; ctest's
    `guest_boundary` enforces 0 guest-machine uses in `civ3/test/rules/harness.h`
    and every `*_test.cpp` so the same source compiles unchanged on the native
    branch (#443).
  - **Expected data:** plain-text files in
    `civ3/test/rules/expected/<group>.txt` (one line per case:
    `<group> <function> <orig_addr> <case> | <key=value ...>`).
  - **Recording expectations from the reference:** build the separate
    `rule_tests_reference` target (`ninja -C build rule_tests_reference`), which
    compiles the exact same test sources with `-DCIV3_RULE_TEST_REFERENCE` and
    links `generated_originals` with **no** hand-written game code so every
    `civ3::direct<fn>` runs the recompiled original binary. Record with
    `build/rule_tests_reference --record [--group=<g>] --repo . --game-dir
    game_gog`. The hand-written `rule_tests` binary refuses `--record` (exit 2),
    preventing a hand-written bug from ever being recorded as expected output.
  - **Adding a test:** add a `*_test.cpp` file (or a new `CIV3_RULE_TEST` in an
    existing group), list any new source file in `CIV3_RULE_TEST_SOURCES` in
    `CMakeLists.txt` and any new group in `CIV3_RULE_TEST_GROUPS` (ctest runs
    each group as its own test, `rule_tests_<group>`, and `rule_tests_groups`
    fails on a group the list lacks), record its expected file with
    `build/rule_tests_reference --record --group=<group> --repo . --game-dir
    game_gog`, and verify with `ctest --test-dir build -R
    '^(rule_tests_.*|guest_boundary)$' --output-on-failure` on both GCC and
    Clang.
- **The shadow check:** `tools/tests/shadow.sh <build> <out> <function>,...`, on
  a `-DCIV3_SHADOW=ON` build (Linux and macOS), runs each named hand-written
  function beside its original at every call in the sessions and compares what
  they leave. Its states are those of real games, which the overrides suite's
  made-up worlds can't easily give the functions high in the call graph (the
  turn, a player's start of turn); a path that no session reaches stays the
  suite's alone (`docs/ARCHITECTURE.md`, "Testing aids").
- **Real values:** `tools/tests/ranges.sh <build> <out>`, on a `-DCIV3_SHADOW=ON`
  build, records the values that the sessions give the hand-written functions'
  inputs and adds them to `tools/tester/data/ranges.bin`, which the overrides
  suite checks its states against (`tools/tester/README.md`, "Real values"; the
  script's header). The record is stamped with the hand-written functions each
  session was recorded against: the suite fails on a function under test that
  the record is stale for (a session recorded before it was hand-written), and
  on one no session calls unless `tools/tester/data/unrecorded.toml` says why,
  with evidence. `tools/tests/recomp.sh ranges unrecorded` prints that verdict
  without a run. Boat's `ranges` mode makes the build and the record there
  (below). The file is sealed, and git merges two branches' records with
  `recomp merge3` ("Generated data files" above): a branch records its own
  sessions onto its own `ranges.bin`, and a merge or rebase needs nothing more.
  `--check` checks the seal without recording.
- **Coverage:** `tools/tests/coverage.sh <build> <out>`, on a
  `-DCIV3_COVERAGE=ON` build, lists what the golden master's sessions run, by area
  and by session, and the hand-written functions that no session reaches, which
  the golden master doesn't check (`docs/ARCHITECTURE.md`, "Testing aids").
- **The stack and heap audits:** on a `-DCIV3_STACK_AUDIT=ON
  -DCIV3_OVERRIDES=OFF` build, `tools/tests/tool.sh golden audit [--verdict]
  [--no-cache] [--sessions=...] <build> <out>` finds where the original's code
  reads stack that nothing wrote since it was freed, scratch registers that
  another function left, and heap bytes that nothing wrote;
  `tools/tests/recomp.sh audit` and `heap-audit` make the tables of those reads.
  `tools/tests/stack-poison.sh` gives those reads other values and compares the
  outcome (the poison experiment, which a new golden-master session goes
  through), and `tools/tests/stack-bisect.sh` finds the reads that change a
  session (`docs/re/stack.md`, "The runs" and "What the reads change";
  `docs/re/heap.md`).
- **What hand-written functions keep:** `tools/tests/kept.sh [<audit build>]`
  writes `tools/tester/data/kept.toml` from the stack audit's runs; the overrides
  suite refuses a hand-written function that it lacks (`docs/re/stack.md`, "The
  runs"). The file is sealed, and git merges it entry by entry ("Generated data
  files" above); `--check` checks the seal and lists the sessions it is stale for
  without running the audit.
- **No recompiled function in the game's build:** `recomp report <exe> --check`
  (ctest's `report_check` and `report_check_jgl`) fails on each function of the
  module that the build with overrides would compile from its original, and on a
  dropped function that data holds without a waiver in
  `tools/tester/data/areas.toml` (`jgl-areas.toml` for jgl.dll).
- **One name per address:** `recomp names <exe>` (ctest's `names_unique`, and the
  tester at its start) checks that the generators'
  tables of the game's functions (`(0x00443300, "game_building_kinds")`) and the
  hand-written code's named constants of an address name it as overrides.toml
  does, and that no name is two addresses' there or in the metadata
  (`tools/tester/crates/recomp/src/unique.rs`). It counts, without checking, the
  constants of an address overrides.toml does not name (they may be numbers: a
  flag can be an address of jgl.dll) and the other literal addresses in code.
- **Speed:** `tools/tests/bench.sh <build> [session ...]` plays sessions one
  at a time, five times each (`RUNS`), and prints their median wall and CPU
  seconds and their hashes, which builds that play the same game share. It
  measured the release build's options (`CMakeLists.txt`, "The release
  build"), and records the release's profile (`tools/pgo-train.sh`).
- **Other machines:** `tools/tests/container.sh` and `tools/tests/boat.sh`
  (below).

## The heavy lock

Every tester run, filtered or not, `civ3-tester all`, and each `golden` command
that plays sessions (`golden`, `golden check`, `golden seeds`, `golden audit`)
takes the machine's lock for heavy work (`crates/golden/src/heavy.rs`) before it
does anything, and runs at nice 19: a second run waits for it, and says which run
holds it. It is an flock on `/tmp/civ3r-heavy-<uid>.lock`, which the processes
a holder starts inherit; the kernel lets go of it when the last process holding
it ends, however it ends. `golden lock [--writes <dir>]... <what> -- <command>...`
runs a command under it, as its parent; under a holder already it becomes the
command. The game's test scripts take it through `tools/tests/heavy.sh`, which
runs the script again under the lock unless it already holds it (a script
another one runs), and gives it `limit_jobs`: the outermost script plays
`CIV3R_JOBS` (by default one per CPU) sessions at a time, and a script it runs
plays its own one after another. A Boat job holds the sandbox's own lock too (below).

Beside the lock, its register `/tmp/civ3r-heavy-<uid>.d/` has a plain-text file
per process that holds the lock or waits for it, named by its pid: its state
(`waiting` or `holding`), its start time (to tell it from a later process with the
same pid), what it runs, its working directory, since when (seconds since the
epoch), and the agent session it runs for (`CLAUDE_CODE_SESSION_ID` or
`CODEX_THREAD_ID`), if any. A process writes it before it waits and again once it
holds the lock, and removes it when it lets go; the file of one that ended without
letting go (killed, or `golden lock` under a holder, which becomes its command),
or whose pid another process has since, is removed by whoever reads the register
next. `golden lock --status` (`tools/tests/tool.sh golden lock --status`) prints
the holder, the waiters and whether the runs drain.

A run is the holder's descendants and every process whose environment has the
holder's `CIV3R_HEAVY_OWNER`, which a process keeps when `setsid` or an ended
parent takes it out of the holder's tree. Ending a run sends each of its processes
SIGTERM, gives them 5 seconds for their traps, then sends SIGKILL to what is
left; it never signals a process group or session, which an agent's shell may
share with the agent. On macOS there is no `/proc`: a run is only the holder's
descendants (by `ps`), so a process that left its tree isn't ended there.

**The watchdog.** While a process holds the lock, a thread of it looks once a
second at the machine's available memory (`MemAvailable` in `/proc/meminfo`), its
memory pressure (`/proc/pressure/memory`'s `full avg10`, absent on kernels without
PSI) and the free space of the filesystems the run writes to. When available
memory stays under the floor or the pressure over the ceiling for 3 seconds, or a
filesystem's free space falls under the disk floor, it ends the run, prints which
run it was, the numbers that tripped it, the run's resident memory and the
largest other processes, and the holder exits with status 74. If it can't read
one of these files, it says so once and goes on without that signal. The memory
checks are Linux only; on macOS only the disk floor holds.

| Setting | Default | Off |
|---|---|---|
| `CIV3R_MEM_FLOOR_MB` | a twentieth of the memory, at least 1 GiB (3.1 GB on a 62 GB machine, 1 GiB on an 8 GiB Boat sandbox) | 0 |
| `CIV3R_MEM_PRESSURE` | 40 (percent) | 0 |
| `CIV3R_DISK_FLOOR_MB` | 4096: more than a full `civ3-tester all` writes (about 3 GB) | 0 |

`heavy::limits` says how they were chosen.

**The disk floor.** A run doesn't start (status 74, naming the path, its free
space and the floor) while one of the filesystems it writes to has less free space
than the floor: the temporary directory, the user's cache (the tester's default
build directory is there), the repository's, the current directory's, the golden
master's `CIV3R_GOLDEN_WORK`, and those the command names: the tester's
`--build-dir`, `all`'s `--scratch`, the `golden` commands' build, save and output
directories, and `golden lock --writes` (a script that sources `heavy.sh` sets
`civ3r_writes`). This holds for a command that runs under a holder already too, so
a run stops at its next command when it fills the disk.

**Stopping.** `golden stop` (`civ3-tester stop`, `tools/tests/tool.sh golden
stop`) writes the drain marker `/tmp/civ3r-heavy-<uid>.drain`, which says who
asked and when. While it is there, a run doesn't start, nor does one that was
waiting once the lock reaches it, and the holder stops at its next step: `all`
before each phase, the tester between its steps (discovering the functions,
making, assembling and lifting the tests, compiling) and while it runs them (its
workers take no other test, and the tests that run finish), the `golden` commands
before each session (the games that play finish), `heavy.sh`'s `limit_jobs`
before each job, and any command that takes the lock under a holder. A drained
run says what it had done (the tester: how many of its tests it ran) and exits
with status 75, never with a pass, a report or a receipt: `all` prints `DRAINED`
and the phases that passed.
`golden stop --now` also ends the holder's run and the waiters at once.
`golden resume` removes the marker; a reboot clears it too, since it is in `/tmp`.

**Builds.** Builds that the repository's scripts start take the lock: `run.sh`'s
and `deploy-ios.sh`'s (through `tools/tests/heavy-build.sh`: only the build, not
the game, and not at all when `ninja -n` finds nothing to do, so that an up-to-date
tree starts at once), `kept.sh`'s, a Boat job's and those of `civ3-tester` and
`all`. The other scripts that play sessions (`shadow.sh`, `ranges.sh`,
`coverage.sh`, `bench.sh`, `stack-*.sh`, `pgo-train.sh` through `bench.sh`) don't
build. `tool.sh`'s cargo build makes the lock's own tool, so it can't take it;
`recomp.sh`'s, of the recompiler alone, is left out too: cargo can't tell
whether it has anything to do without building, so it would wait at every call
during a heavy run. A `ninja` or `cmake --build` typed by hand or by an agent takes no
lock: limiting builds machine-wide, however they are started, is #257's shared
jobserver.

Each command's times start once it holds the lock: the tester's line per step
(`made the tests in`, `compiled in`, `ran in` and the rest) and its total
(`<seconds>s in all`), `all`'s line per phase and its `PASS in`, `PARTIAL in` or `FAIL in`
line, and `golden check`'s `ran in`, which also covers
bringing its builds up to date. Plain `golden`, `golden seeds` and `golden
audit` print no total. The rest of a run's wall time may be waiting for the
lock.

Every command that plays sessions kills a game that plays one for longer than
`CIV3R_SESSION_TIMEOUT` seconds (1800 by default, 0 for no limit), and that
session fails; a prefix replay's root gets the limit once for each session it
plays. Without it, a session that hangs stalls the whole run.

## The stop hook

An agent can't end its turn while a run of its session still goes: Claude Code's
and Codex's Stop hook (`.claude/settings.json`, `.codex/hooks.json`) runs
`tools/hooks/stop-hook.sh`, which refuses, naming each run with its pid, how long
it has run and its command, while the session has a process holding or waiting
for the heavy lock, or running `ninja`, `cmake --build`, `ctest`, a cargo build,
test or run, `civ3-tester`, `civ3-golden`, `recomp` or a script of `tools/tests/`.
The agent is told to wait for it or to stop it. A process is the session's when
its environment names the session (on Linux, which reads it even after `setsid`
or `nohup`), when it descends from Claude Code's process, or when its register
entry names the session; another session's runs never count, in the same
checkout or not. Runs that an agent's subagents start are its own. The hook needs
nothing built; `tools/tests/stop_hook_test.sh` (ctest's `stop_hook`) checks it
against made-up runs and sessions.

What it doesn't cover:

- **Codex needs it trusted.** Codex runs a project's hooks only once its `/hooks`
  has reviewed and trusted them (and again after they change), and only in a
  project it trusts. Without that the hook is skipped and nothing is refused.
- **Codex on macOS** has no `/proc` to read a process's environment, and one Codex
  process serves many sessions, so there only the heavy lock's register ties a run
  to its session: a build or a script that isn't queued for the lock isn't seen.
  Claude Code on macOS falls back to descent from its process, which `setsid` and
  `nohup` don't escape but a process whose parent ended does.
- **T3 Code** has no hook of its own for the end of a turn (none of its tools or
  settings has one). It starts Claude Code with the project's settings and Codex
  with its own configuration, so their sessions there run these hooks.

## Profiling and equivalence checks

`--profile=DIR` records sampled exclusive thread CPU and wall time by test group
and phase (generation, invariants, real values, reset/fill, reference, lifted,
comparison, coverage and fill audit). The default interval is 64 states;
`--profile-every=N` changes it. Sampling uses state indices and takes no RNG
draws. All states still run every check. These are sampled measurements, not
exact totals or elapsed time labelled as CPU. Worker resource files give actual
user/system CPU, peak process RSS, page faults, filled and explicitly copied
bytes, comparison span lengths, and reference translation-cache counters.
Comparison span lengths include retried comparisons and do not measure physical
memory traffic. Compiler process files distinguish lifted/runtime, hand-written,
planted, prefix, preprocessing, compiler identity and link work, and object-cache
hits. `all` also writes its
overlapping phase timeline, including actual child CPU and largest-process RSS.

`CIV3R_NATIVE_PROFILE=DIR` records native replay's script intervals, nested
hash/presentation/audio CPU, and process resources. Script intervals are
inclusive; nested spans are exclusive. `--profile` covers the golden runner's
processes and save normalization/hashing too. Compare profiling enabled and
disabled on identical frozen workloads when reporting its overhead.

`CIV3R_STATE_PROOF=DIR` writes a streaming SHA-256 receipt for each generated
test: ordered execution inputs, complete RNG state after each state, ownership,
reachability and real-value findings, with the state count. It retains no state
pool. Use identical seeds and test selections when comparing implementations;
proof hashing is separate from performance measurements.

Boat's `--profile`, `--native-profile` and `--state-proof` place these artifacts
in its run's results (below).

## Prefix replay

Linux headless golden checks share deterministic prefixes by default;
`CIV3R_PREFIX_REPLAY=0` forces fresh playback. Sessions
with the same executable, options, save, seeded autosaves, INI and first command
form a group. A group is cut, in session order, into parts of at most
jobs / (2 × workers) sessions (at least one; `CIV3R_JOBS` sets the workers), so
that no worker's chain outlasts fresh playback on a machine with many CPUs
(`units` in `crates/golden/src/play.rs`). Each part of two or more shares its
longest expanded script prefix, and a part of one plays fresh, so a run with
fewer than four plays per worker replays nothing. Each executable executes its
own prefix. A quiescent single-threaded root forks private suffixes, including guest
and HLE memory, RNGs, virtual time, pending input and a copied overlay with
independent file positions and named-object locks. Headless replay disables
SDL's desktop D-Bus connection. A root and its children, which play their
suffixes one after another, take one worker;
all observations remain in the original session order. Unsupported resources,
devices, audits and instrumentation use fresh processes. A root that never
branches, such as an executable built before prefix replay (a
`Civ3RemasterWithout` that `ninja` left stale, as it is not in the default
target), has its sessions played fresh. No process snapshots
persist between runs. `CIV3R_PREFIX_CROSSCHECK=1` additionally replays every
branched session fresh and fails on any report disagreement. It checks only the
sessions that replay, so on a short `--sessions` list lower `CIV3R_JOBS`.

So plain `golden`, `golden check` and `golden seeds` replay prefixes, but for
what needs fresh processes (`prefix_rejection` in `crates/golden/src/play.rs`):
a host other than Linux, watch mode, the audits' logs, coverage, the shadow
check, ranges, the value dumps and value coverage, and any `CIV3R_` variable it
doesn't know, such as `CIV3R_NATIVE_PROFILE` and `CIV3R_STATE_PROOF`. `golden
audit` always plays fresh, `all` sets `CIV3R_PREFIX_REPLAY=0` for its golden
phase, and a verified checkpoint, which runs `all`, removes both variables.

## Verified checkpoints

`tools/tests/boat.sh <id> verified --dependencies <frozen-build>/_deps` runs the
explicit checkpoint-reuse mode. It hashes the complete source, assets, frozen
dependency sources, toolchain/system files, relevant environment and shared
build inputs, and retains the manifest and successful logs. Source, dependency
and asset file times are inputs too. A traced fresh audit must have no unresolved filesystem or
network dependencies and no changing source/system inputs before it can issue a
reusable receipt. Boat keeps the foreground audit in a stable cgroup and keys
its resource limits. The explicitly listed kernel resource files key their
presence, permissions and values; their synthetic inode timestamps are not
resource settings. Ordinary files, including system headers, still key mtime.
The dependency directory supplies CMake's source dependencies;
objects and all sessions still run fresh. Its dedicated scratch tree (including
HOME and temporary files) is cleared first; compiler dates use SOURCE_DATE_EPOCH=0.
The audit uses the installed system/Rust tool PATH, excluding Boat's live monitor directory.
Bootstrap Cargo dependency reports use fixed output times; their bytes remain keyed.
Cargo gets a private copy of the keyed registry and fresh Rust outputs, keeping
its mutable bookkeeping and user configuration out of the audit's inputs.
`--fresh` forces execution. Reuse rechecks content and
evidence integrity, and labels the result `reused exact evidence`, with its
original run. Executions say `executed now`; failures say `not covered`. The
evidence cache evicts whole receipts above `--max-bytes` (1 GiB by default).
`verified/` holds `inputs.txt`, the manifest (a line per input, its fields
separated by tabs, with the machine's lines first), whose SHA-256 is the key;
`receipt.txt`, the receipt (a field's name, then its values, by tabs), which
names the key and each log's SHA-256; and, when an input changed during the
audit, `changed-inputs.txt`, its lines before and after. A cache entry of an
earlier schema, such as one with `receipt.json`, never matches.

`civ3-tester all` remains the fresh audit, with every phase and check and fresh
processes for every game session. It also
accepts `--dependencies DIR` for an explicitly frozen dependency source set.
Changes to dependency discovery or receipt validation need a fresh audit and
the verification mutation probes, which are part of the `unit` phase.

## Boat

When to use Boat, what `tools/tests/boat.sh <sandbox-id> <mode> [arguments]`
does and how to make and end a sandbox are `AGENTS.md`'s ("Testing on Boat").
Each run also resumes the sandbox and extends its time to live to 7200 s. Its
snapshot is the files that `git ls-files` lists, tracked and untracked but not
ignored, and the record of what was tested is `source.txt` (the commit, `git
status`, the snapshot's hash and the command) and `changes.patch`, beside the
results and `run.log` in `build-boat/<run>/`. The job runs detached from the
local command (`boat exec --detach`), which follows its output and ends with its
exit status; its process id is in `process` and the status in `exit-status`.
If the local command stops first, `collect <run>` waits for the job, again with
its output, and brings the results back. On the sandbox each job
takes `run.lock` (in `/home/user/civ3-tests`) for its whole run, builds the
tools and runs under the heavy lock, with every CPU.

| Mode | What it runs |
|---|---|
| `setup` | Once: the build's packages, with apt, and a copy of the install (`CIV3_DIR`, else `game_gog`). |
| `check [--reuse-builds=<dir>] [golden check options]` | For Clang, then GCC: a build (`all` and `Civ3RemasterWithout`, without the shadow check, the stack audit or coverage), `ctest` and `golden check --no-build`, whose hashes come back in `golden-clang/` and `golden-gcc/`. `--sessions=benchmark` makes a shorter game check. `--reuse-builds=<dir>`, given first, keeps the builds in the sandbox's `<dir>/build-<compiler>` instead of the run's folder. |
| `tester [arguments]` | `civ3-tester [arguments]`: `--suites overrides --filter '<group>'`, `selfcheck`, a `golden` command. |
| `all [arguments]` | `civ3-tester all --scratch <run>/work [arguments]`, whose logs come back in `all/`. |
| `ranges [--sessions=...]` | A Clang `-DCIV3_SHADOW=ON` build in the sandbox's `build-ranges`, then `ranges.sh` with `--merged=`: each session's record comes back in `ranges/`, and `ranges.bin` holds this run's records alone, not added to the repository's. |
| `shadow <function>[,...] [--sessions=...]` | The same build, then `shadow.sh` (`docs/ARCHITECTURE.md`, "Testing aids"): the sessions' reports come back in `shadow/`. It plays with the call guard on, as `shadow.sh` does; `--no-call-scribble` leaves it off (`CIV3R_CALL_SCRIBBLE=0`). |
| `kept` | A Clang stack-audit build without the hand-written code (`-DCIV3_STACK_AUDIT=ON -DCIV3_OVERRIDES=OFF`) in the sandbox's `build-audit`, then `kept.sh` on it: the `kept.toml` it writes comes back in the results, to copy into `tools/tester/data/`. |
| `collect <run>` | Nothing new: waits for the job of `build-boat/<run>/`, then brings its results back and exits with its status. |
| `verified --dependencies <dir> [--fresh] [--max-bytes N]` | A verified checkpoint (above), with `tools/tests/verify.py`; its manifest, receipt and logs come back in `verified/`. |

Every mode but `setup` and `collect` takes these, anywhere among its arguments:

- `--profile`, `--native-profile`, `--state-proof`: `CIV3R_PROFILE`,
  `CIV3R_NATIVE_PROFILE` and `CIV3R_STATE_PROOF` in the results' `profile/`,
  `profile-native/` and `state-proof/` ("Profiling and equivalence checks").
  `verified` profiles in any case, into `verified/logs/profile/` and
  `verified/logs/native-profile/`, whatever these say.
- `--prefix-crosscheck`: `CIV3R_PREFIX_CROSSCHECK=1`, with
  `CIV3R_PREFIX_REPLAY=1` ("Prefix replay"). It has
  an effect only where sessions are played with prefix replay: `check`, and
  `tester` running `golden`, `golden check` or `golden seeds`. In `all`,
  `verified` and `ranges` they play fresh, as they do beside `--native-profile`
  or `--state-proof`, and it checks nothing.

Files stay under `/home/user/civ3-tests` (`game`, `cache`, `runs`, and the
`source` that each job installs), since Boat's `/tmp` and `~/.cache` are
disposable.

The sandbox has no GPU. For a desktop check, set `[Presentation]
Backend=renderer` in the file named by `CIV3R_SETTINGS`, with `CIV3R_HEADLESS=0`,
`SDL_VIDEO_DRIVER=x11` and `SDL_RENDER_DRIVER=software`; the desktop is
`DISPLAY=:0`.

## Containers

`tools/tests/container.sh <arm64|amd64> <command>` builds and tests in a Fedora
45 container: arm64 under qemu-user, amd64 natively, from the same repositories,
so that the golden master's hashes of the two architectures can be compared. Its
commands build the image, list its packages, run `guest_test`, the tester (amd64
only: its reference needs an x86-64 CPU) or the game's build, ctest and golden
master, or open a shell; the script's header says how. `guest`, `tester` and
`golden` take the host's heavy lock on the host side, and the script removes its
container when it ends or is signalled, so that the watchdog and `golden stop
--now` end a container's run; the tools inside take a lock of the container's
own.
