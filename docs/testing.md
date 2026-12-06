# Testing

How to run the verification gate, workspace tests, golden-master replays, and
remote/container checks. Policy on which checks a change requires lives in
`AGENTS.md`; in-game testing flags live in `docs/ARCHITECTURE.md`.

## The gate

```sh
tools/tests/tool.sh golden gate [--no-build] [--fresh] [<build dir>]
```

Required before pushing changes to `crates/`, `Cargo.toml`, or `tools/tester/`
to `main`. Under the heavy-work lock, it runs one fail-fast job pool:

- **Tooling tests:** `cargo test --workspace --release --locked` in `tools/tester`.
- **Formatting:** `cargo +stable fmt --all --check`.
- **Build & verify (`build` by default, Ninja + `RelWithDebInfo` + stable Rust):**
  runs `ctest`, all 135 single-player and 35 multiplayer session hashes
  (`golden verify --no-build`), and all 67 save round-trips
  (`golden roundtrip --no-build`) concurrently once built.

Verdicts:

| Verdict | Exit | Meaning |
|---|---|---|
| `PASS` | 0 | All checks passed or reused on unchanged inputs; writes a `.gate` receipt |
| `PARTIAL` | 3 | Checks passed, but `--no-build` skipped compiling or inputs changed mid-run; no receipt |
| `FAIL` | 1 | A check failed (remaining jobs are stopped) |
| `DRAINED` | 75 | Stopped cleanly via `golden stop` |

### Pass reuse

Passing checks are cached in `${XDG_STATE_HOME:-~/.local/state}/civ3-results/`
(shared across worktrees) keyed by inputs: session definitions, saves, expected
hashes, the linked executable's inputs (excluding `civ3_stamp.o` on Linux),
the install, the tool, and relevant environment variables. Markdown-only or
stamp-only commits reuse all session and round-trip passes. Pass `--fresh` to
bypass reuse.

### Receipts

A passing gate writes `${XDG_STATE_HOME:-~/.local/state}/civ3-receipts/<key>.gate`,
keyed by a git tree hash of all non-ignored, non-Markdown files
(`tools/hooks/inputs-tree.sh`). Because the key depends only on file contents,
receipts are shared across worktrees, rebases with unchanged inputs, and Boat
runs. It is also the build's inputs key, which `civ3-stamp` (`tools/stamp`)
takes without git; its tests check that it equals the script's.

The gate refuses to start (exit 2) if untracked non-ignored, non-Markdown files
exist, since they would change the key. Commit, delete, or ignore them
(`.git/info/exclude` for local scratch files).

### Git hooks

CMake configure installs `core.hooksPath = tools/hooks` automatically (via
`tools/hooks/install.sh`):

- `pre-push`: requires a matching `.gate` receipt to push changes to `crates/`,
  `Cargo.toml`, or `tools/tester/` to `main`.
- `pre-commit` / `pre-merge-commit`: blocks `re/`, `build*/`, `gen/`,
  `game_gog/`, symlinks, ignored files, copies of game install files (except
  saves), and binaries over 256 KiB outside `saves/`.
- `.claude/settings.json` / `.codex/hooks.json` (`tools/hooks/agent-bash.sh`):
  blocks `--no-verify` / `-n` and changes to `core.hooksPath`.

## Workspace and rule tests

### ctest

```sh
ctest --test-dir build --output-on-failure -j $(nproc)
```

Runs:
- `cargo_<member>` for every workspace crate (including `cargo_civ3-checks` for
  `json_ban` and `statics`, and `cargo_civ3-stamp` for the build's stamps and,
  on Unix, their inputs key against `inputs-tree.sh`'s), pre-built by the
  `cargo_build` fixture.
  `cargo_civ3-game-runs` runs the built `Civ3Remaster` (`CIV3_GAME`): headless
  startup and CLI validation (`launch::*`), closing the window
  (`window_close::*`), dynamic resize equivalence (`window_resize::*`), and the
  Remaster Settings popup (`remaster_settings::*`).
- `heavy`, `hooks`, and `slots` (Unix).

### Cargo directly

```sh
CIV3_DIR=$PWD/game_gog cargo test --workspace --release --locked
cargo test -p civ3-game --test rules [<group>]
cargo test -p civ3-checks
CIV3_DIR=$PWD/game_gog CIV3_GAME=$PWD/build/Civ3Remaster cargo test -p civ3-game-runs [<case>]
```

`.cargo/config.toml` sets `SDL_VIDEO_DRIVER=offscreen` and
`SDL_AUDIO_DRIVER=dummy`. Tests requiring the game install skip cleanly when
`CIV3_DIR` is unset, and `civ3-game-runs` also skips without `CIV3_GAME`. The
movie decoder's comparison with `ffmpeg` is `tools/tests/bink-oracle.py`
(`docs/movies.md`).

### Rule tests

Rule tests check game functions against committed expected outputs in
`crates/game/tests/rules/expected/<group>.txt` from states built on real saves
(`Harness::load_save`) or generated worlds (`Harness::new_game`):

- `civ3-game` (`crates/game/tests/rules/`): headless interface (`testing::Headless`)
  for `ai`, `ai_players`, `ai_units`, `city`, `combat`, `combat_pilot`,
  `scenario`, and `trade`.
- `civ3-app` (`crates/app/tests/rules/`): real interface for `engine`, `files`,
  `jgl`, `network`, `remaining`, `ui_lists`, `ui_misc`, `ui_screens`, and
  screen-driving cases.

Useful env vars:
- `CIV3R_RULE_FILTER=<substr>`: run matching `group/function/address` tests
  only.
- `CIV3R_RULE_FIRST_FAILURE=1`: stop each shard on first failure.
- `CIV3R_RULE_SEED=<seed>`: repeat a random-world test seed.

### Save and fuzz tests

- **Save loads (`civ3-game` `save::load_tests`):** loads and resaves every
  committed save headlessly, checking value-dump and resaved-file digests
  against `crates/game/src/save/load_tests/expected.txt`.
- **Crafted saves (`save::fuzz_tests`):** `crafted_saves_regressions` replays
  known crash/hang mutations by default; `crafted_saves_fuzz` (`--ignored`)
  runs systematic mutations controlled by `CIV3R_FUZZ_*` env vars.

## Instruments

Commands below run through `tools/tests/tool.sh` (which builds `civ3-golden` on
demand) and acquire the heavy-work lock:

- **Committed session hashes (`golden verify` / `golden record`):**
  - `tools/tests/tool.sh golden verify [--sp-only [--first-failure] | --mp-only] [--sessions=[sp/|mp/]<name>,...] [--no-build] [build]`
    verifies machine-independent hashes (`value hash`, `--unset` save, and
    output files) against `tools/tests/golden-hashes.txt`. Fails immediately if
    session definitions or input saves are stale.
  - `tools/tests/tool.sh golden record [--oracle=<build>] [--no-build] [build]`
    replays all sessions and rewrites `tools/tests/golden-hashes.txt` only if
    every session passes cleanly.
  - Screen hashes depend on the renderer and host math; when editing UI or
    rendering code, compare `tools/tests/tool.sh golden [build]` against a
    same-machine baseline.
- **Save round-trips (`golden roundtrip`):**
  `tools/tests/tool.sh golden roundtrip [--saves=<name>,...] [--no-build] [--keep=<dir>] [-v] [build]`
  loads and immediately resaves every `.SAV` in `saves/`, verifying every byte
  except unset padding and fields intentionally refreshed on load/save (GUID,
  save nonce/play time, viewport, recomputed trade-network/happiness fields).
  When changing save serialization, also verify a `--keep` save in original
  `Civ3Conquests.exe` (load, end a turn, save, reload in `Civ3Remaster`).
- **Single-build run:** `tools/tests/tool.sh golden [--watch[=...]] [--sessions=...] [--unset] [build [save dir]]`
  (`golden list` lists sessions; with a save dir, keeps saves for
  `tools/tests/tool.sh savediff [--unset]`).
- **Two-build comparison:**
  - `tools/tests/tool.sh golden check [--oracle=<ref>] [--sessions=...] [--no-build] [--keep=<dir>] [<candidate> <reference>...]`
  - `tools/tests/tool.sh golden mp check --oracle=<ref> [--sessions=...] [--no-build] [candidate]`
    (runs all-candidate, all-reference, and mixed host/peer variants)
  - `tools/tests/tool.sh golden seeds [--seeds=<n>] [--first=<k>] <candidate> <reference>`
    (compares map generation across seeds, default 60)
- **Clock trace (`CIV3R_CLOCK_TRACE=<file>`):** logs every virtual-clock event
  in deterministic mode; `cut -d' ' -f2-` diffs two traces to the first
  divergence. `CIV3R_CLOCK_TRACE_STACKS=<first>[-<last>]` captures backtraces.
- **Coverage:** build with `-DCIV3_COVERAGE=ON` and run
  `tools/tests/coverage.sh [--mp] [--sessions=...] <build> <out>` (requires
  matching `llvm-tools`; optional `rustfilt`). Matches functions against
  original hex addresses and `tools/tests/unreached.txt`.
- **Benchmarks:** `tools/tests/bench.sh <build> [session ...]` runs sessions
  serially (default 5 runs) and prints median wall/CPU times. Use
  `CIV3R_SCAN_MEMO=on` to benchmark without deterministic memo cross-checking.

## Concurrency, lock, and caches

- **Heavy lock:** all `golden` runners serialize through
  `/tmp/civ3r-heavy-<uid>.lock` at nice 19. Check with
  `tools/tests/tool.sh golden lock --status`; stop cleanly with `golden stop`
  (exit 75) or immediately with `golden stop --now`; re-enable with
  `golden resume`. A watchdog exits 74 on low memory/disk
  (`CIV3R_MEM_FLOOR_MB`, `CIV3R_MEM_PRESSURE`, `CIV3R_DISK_FLOOR_MB`);
  `CIV3R_SESSION_TIMEOUT` (default 1800 s) kills hung games.
- **Shared slots (`civ3-slot`):** on Unix (`CIV3_BUILD_SLOTS=ON`), C compiles,
  links, tests, and golden replays share `/tmp/civ3r-slots-<uid>/` across
  worktrees (`CIV3R_SLOTS` overrides size; `0` disables). Multiplayer plays
  also reserve non-overlapping 32-port blocks under `/tmp/civ3r-ports-<uid>/`.
- **Prefix replay (Linux):** headless SP runs fork from a shared quiescent root
  process for common script prefixes (`CIV3R_PREFIX_REPLAY=0` disables;
  `CIV3R_PREFIX_CROSSCHECK=1` cross-checks against fresh runs).
- **Caches:** the `civ3-slot` launcher (built by cargo when CMake configures,
  keyed by its sources) and ccache live in `~/.cache/civ3-remaster/`
  (`CIV3_CACHE_DIR`, `-DCIV3_CCACHE=OFF`). Cargo artifacts live in
  `<build>/cargo`.

## Boat and containers

- **Boat** (only when explicitly requested):
  `tools/tests/boat.sh <sandbox-id> <setup|gate|verify|collect>` uploads a
  source snapshot (never builds or `re/`), runs detached remotely, downloads to
  `build-boat/<run>/`, and installs matching `.gate` receipts locally.
- **Containers:** `tools/tests/container.sh <arm64|amd64> <image|rpms|golden|verify|shell>`
  builds and tests inside a Fedora 45 container (ARM64 via `qemu-user-static`)
  with identical system libraries.
