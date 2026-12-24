# Testing

How to run the verification gate, workspace tests, golden-master replays, and
remote/container checks. Policy on which checks a change requires lives in
`AGENTS.md`; in-game testing flags live in `docs/ARCHITECTURE.md`.

## The gate

```sh
tools/tests/tool.sh golden gate [--no-build] [--fresh] [<target dir>]
```

Required before pushing changes to `crates/`, `Cargo.toml`, or `tools/tester/`
to `main`. Under the heavy-work lock, it runs one fail-fast job pool:

- **Tooling tests:** `cargo test --release --locked -p civ3-golden`.
- **Formatting:** `cargo +stable fmt --all --check`.
- **Build & verify (cargo target directory `target` by default, `cargo build
  --release` with stable Rust):** runs the workspace tests (below), all 135
  single-player and 36 multiplayer session hashes (`golden verify
  --no-build`), and all 67 save round-trips (`golden roundtrip --no-build`)
  concurrently once built.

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
hashes, the executable's loaded ELF sections (excluding its stamps' section
`.civ3_stamp` and build id) and runtime libraries on Linux, the install, the
tool, and relevant environment variables. Markdown-only or stamp-only commits,
in any checkout, reuse all session and round-trip passes. Pass `--fresh` to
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

`tools/hooks/install.sh` sets `core.hooksPath = tools/hooks`; `./run.sh` and
`tools/tests/tool.sh` run it, so a fresh clone has the hooks once either runs
(or run it yourself):

- `pre-push`: requires a matching `.gate` receipt to push changes to `crates/`,
  `Cargo.toml`, or `tools/tester/` to `main`.
- `pre-commit` / `pre-merge-commit`: blocks `re/`, `build*/`, `gen/`,
  `game_gog/`, symlinks, ignored files, copies of game install files (except
  saves), and binaries over 300 KiB outside `saves/`.
- `.claude/settings.json` / `.codex/hooks.json` (`tools/hooks/agent-bash.sh`):
  blocks `--no-verify` / `-n` and changes to `core.hooksPath`.

## Workspace and rule tests

### The gate's workspace tests

The gate builds each workspace member's tests in turn (`cargo test --release
--no-run -p <member>`, as each takes its own features), then runs them side by
side, each in the shared slots (`civ3-app`, `civ3-game`, `civ3-game-runs`, and
`civ3-ui`, which play the game on every CPU, take the whole pool), with the
install (`CIV3_DIR`) and the built game (`CIV3_GAME`):

- `civ3-checks` covers `json_ban` and `statics`; `civ3-stamp` the build's
  stamps and, on Unix, their inputs key against `inputs-tree.sh`'s.
- `civ3-game-runs` runs the built `EightyShields`: headless startup and CLI
  validation (`launch::*`), closing the window (`window_close::*`), dynamic
  resize equivalence (`window_resize::*`), phone controls (`phone::*`),
  the Remaster Settings popup
  (`remaster_settings::*`), a new game's starting rates (`start_rates::*`),
  and a game played through the MCP server (`mcp::*`). The game runs on its
  virtual clock, so a scripted run, even of several turns, takes well under a
  second; a fast pass is normal, not a sign the game did not run.
- Beside them, on Unix: `tools/tests/heavy_test.sh`, `hooks_test.sh`, and
  `slots_test.sh` (with the `civ3-slot` launcher it builds).

### Cargo directly

```sh
CIV3_DIR=$PWD/game_gog cargo test --workspace --release --locked
cargo test -p civ3-game --test rules [<group>]
cargo test -p civ3-checks
CIV3_DIR=$PWD/game_gog CIV3_GAME=$PWD/target/release/EightyShields cargo test -p civ3-game-runs [<case>]
```

Every program but the game's executable defaults SDL to its offscreen video
and dummy audio drivers, so tests stay off the desktop (`SDL_VIDEO_DRIVER` and
`SDL_AUDIO_DRIVER` override). Tests requiring the game install skip cleanly
when `CIV3_DIR` is unset, and `civ3-game-runs` also skips without
`CIV3_GAME`. The movie decoder's comparison with `ffmpeg` is
`tools/tests/bink-oracle.py` (`docs/movies.md`).

The [scenario editor checks](../tools/scenario-editor/verification.md) run
in a separate Cargo workspace and include tests against installed scenarios.

### Phone controls

To play the iPhone 18 Pro layout in a desktop window, run

```sh
CIV3R_PHONE_WINDOW=874x402 ./run.sh
```

Click to tap, hold the left button for a long press, drag to pan or
scroll, and use the wheel to zoom. The window size is in desktop
coordinates. Resizing scales the same phone interface and leaves the
saved desktop window size alone. At 150% desktop scaling on Wayland,
`1748x804` presents the phone's full 2622×1206 pixels. To approximate
physical size, multiply those pixel dimensions by the monitor's pixels
per inch, divide by 460, then divide by the desktop scale factor.

Run `civ3-game-runs` with the filter `phone` to play through the interface
in a separate process. The cases use real saves, touch contacts, and an
isolated overlay. They check that the End Turn shell flashes inside its
scroll and responds to a tap, and that rule checkboxes, locked rules,
and Default Rules produce the expected settings in a new game.
Other cases check the budget with different safe areas, a specialist's
output, and a production queue before and after reading the Civilopedia.
One case covers founding, naming, saving, and reloading a city, moving a
worker, and choosing research. Movement tests compare a map corner before
and after travel and zoom, redirect a stack after picking impassable
terrain, land an infantry unit, and board a transport with an explorer.
The phone cases compare minimap drags against taps at the same locations
and check that dragging a unit or its destination only previews a move.
Tapping the marked destination confirms the move, even on a quick double tap.
A single tap on a city or its label must select the same tile as a mouse
click. Double taps must open cities, saves, scenarios, and diplomatic
contacts, avoid choosing an order through a new menu, and still let the
player queue two copies of the same unit.

To capture a phone title screen with a local release build, run this from
the repository root. The temporary directory holds the capture and settings.

```sh
trial=$(mktemp -d)
(
  cd "$trial" || exit 1
  export SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy CIV3R_DETERMINISTIC=1
  export CIV3R_PHONE=874x402,62,0,62,20
  CIV3_DIR="$OLDPWD/game_gog" CIV3R_OVERLAY="$PWD" CIV3R_SETTINGS="$PWD/test.ini" \
    CIV3R_HEADLESS=0 CIV3R_SCRIPT="wait idle;pshot title.png 2622 1206;quit" \
    "$OLDPWD/target/release/EightyShields"
)
```

`CIV3R_PHONE` takes landscape width and height in points, optionally followed
by left, top, right, and bottom insets. It requires a safe area of at least
480×280 points. It overrides the default preview layout or selects a phone
in a deterministic run with an invisible video driver. Use
`touch down 1 201 249` and `touch up 1 201 249`
for a tap in points. A `click` still addresses the game framebuffer.
`shot` captures the composition at two pixels per point. With presentation
enabled, `pshot phone.png 2622 1206` captures the scaled output.

To check a transition, put `frames start era` before the input and
`frames stop` after the next `wait idle`. This writes the initial frame
to `era-0000.png` and each subsequent change to a numbered PNG, even
when two frames share a clock tick. Use a fresh prefix and a short
interval. Recording saves the whole screen on every change.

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

### Save tests

- **Save loads (`civ3-game` `save::load_tests`):** loads and resaves every
  committed save headlessly, checking value-dump and resaved-file digests
  against `crates/game/src/save/load_tests/expected.txt`. The dump includes
  field paths, so renaming a field can change its digest. Check the game-state
  hash, unwalked count, and resaved bytes separately. Compare the old and new
  dumps in order before updating a digest to make sure only paths changed.
- **Multiplayer messages (`civ3-ui`):** the save test records each added and
  removed dump line in
  `crates/ui/src/net/received/received/save_tests/expected.txt`. Check the
  values as well as the paths when reviewing a change.

## Browser smoke test

After [building the site](../README.md#web-browser), copy it to a subdirectory
of an empty document root to catch absolute URLs and missing files.

```sh
site=$(mktemp -d)
cp -R target/web "$site/play"
python3 -m http.server 8000 --bind 127.0.0.1 --directory "$site"
# After stopping the server
rm -rf "$site"
```

In a fresh browser profile, open [the copy](http://127.0.0.1:8000/play/).
Check that the intro starts without a click and Escape brings up the menu.
At 150% display scaling, check the copyright and version for even strokes.
Multiplayer should open a game popup and return to the menu.

Choose **Civ-Content → Austria**, start as Austria, found Vienna, and save
with Ctrl+S. Reload, load the saved game, and check that Vienna is there.
Repeat with WebGL disabled to cover SDL's software renderer. The native
gate does not run the browser build.

## Scenario selection in replays

Single-player replays, multiplayer replays, and benchmarks use a temporary
view of the install. Only the scenarios in
`tools/tester/crates/golden/src/scenarios.txt` appear in the two pickers.
The game previews files as the selection changes and builds
`CampaignRecord.hof` from the campaign list at startup. Both can affect
the recorded results, even for files the player never starts.

The harness finds each file by SHA-256 in the three game folders, their
`Scenarios` folders, or `Conquests/Conquests`. It links the matching file
under the name in the catalog. You can rename, move, or add scenarios in
those folders without changing the replays. If a required file is missing
or edited and no original copy remains, the error gives its name and hash.

Use `$(scenario pacific)` in a script to click the entry named `pacific`.
The harness calculates the click from the catalog in the game's sort order.
Keep each picker on one page with names that fit on one line. The UI list
tests use a separate set of maps to exercise scrolling.

## Instruments

Commands below run through `tools/tests/tool.sh` (which builds `civ3-golden` on
demand) and acquire the heavy-work lock. A `build` is a cargo target directory
(`target` by default) whose release build they play, an executable, or a
directory that holds one. A target directory beside a checkout's `Cargo.toml`
is built from that checkout first (unless `--no-build`), so an oracle can be
another worktree's `target`; any other build is played as it is.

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
  `Civ3Conquests.exe` (load, end a turn, save, reload in `EightyShields`).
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
- **Coverage:** `tools/tests/coverage.sh [--mp] [--sessions=...] <target dir> <out>`
  builds the game with `-Cinstrument-coverage` in a target directory of its
  own and plays the sessions on it (requires matching `llvm-tools`; optional
  `rustfilt`). Matches functions against original hex addresses.
- **Benchmarks:** `tools/tests/bench.sh <build> [session ...]` runs sessions
  serially (default 5 runs) and prints median wall/CPU times. Use
  `CIV3R_SCAN_MEMO=on` to benchmark without deterministic memo cross-checking.
- **Turn times:** `tools/tests/bench.sh --turns <build> [session ...]`
  loads each save, switches off animations and move displays in Preferences,
  and times End Turn through the next autosave and idle map. It checks the
  preferences and compares the game, screen, and autosave hashes across
  runs. Compare those hashes between builds too. The timer excludes
  loading, setup, and hashing. Pauses advance on the virtual clock.
  The reported wall time includes work the game does during notices,
  prompts, and each 500 ms virtual idle check. A check can overlap a
  notice, so subtracting the whole interval would omit game work.
  This mode uses the player build's path search settings by default.
  The default sessions are `benchmark`, `doomstacked`, `idleworkers`, `unvote`,
  `table`, `stealthattack`, and `growthlimit`.
- **Critical Mass turn:** `tools/tests/bench.sh --turns <build> critical-mass`
  starts the bundled scenario as Rome on Sid with Most Aggressive opponents
  and animations and move displays off. It times Shift+Enter in 2000 AD
  through the playable map in 2001 AD and checks both autosaves. Set
  `RUNS=1` for one run or `CIV3R_SCAN_MEMO=check` to cross-check the path
  search against the full calculation.

## Concurrency, lock, and caches

- **Heavy lock:** all `golden` runners serialize through
  `/tmp/civ3r-heavy-<uid>.lock` at nice 19. Check with
  `tools/tests/tool.sh golden lock --status`; stop cleanly with `golden stop`
  (exit 75) or immediately with `golden stop --now`; re-enable with
  `golden resume`. A watchdog exits 74 on low memory/disk
  (`CIV3R_MEM_FLOOR_MB`, `CIV3R_MEM_PRESSURE`, `CIV3R_DISK_FLOOR_MB`);
  `CIV3R_SESSION_TIMEOUT` (default 1800 s) kills hung games.
- **Shared slots (`civ3-slot`):** on Unix, the gate's workspace tests and
  golden replays share `/tmp/civ3r-slots-<uid>/` across worktrees
  (`CIV3R_SLOTS` overrides size; `0` disables). Multiplayer plays also reserve
  non-overlapping 32-port blocks under `/tmp/civ3r-ports-<uid>/`.
- **Prefix replay (Linux):** headless SP runs fork from a shared quiescent root
  process for common script prefixes (`CIV3R_PREFIX_REPLAY=0` disables;
  `CIV3R_PREFIX_CROSSCHECK=1` cross-checks against fresh runs).
- **Builds:** Cargo's artifacts live in the target directory (`target/` by
  default); scripts that build (`./run.sh`, `deploy-ios.sh`,
  `tools/tests/coverage.sh`) do so under the heavy-work lock unless there is
  nothing to compile (`tools/tests/heavy-build.sh`).

## Boat and containers

- **Boat** (only when explicitly requested):
  `tools/tests/boat.sh <sandbox-id> <setup|gate|verify|collect>` uploads a
  source snapshot (never builds or `re/`), runs detached remotely, downloads to
  `build-boat/<run>/`, and installs matching `.gate` receipts locally. `setup`
  builds SDL3 3.4 into the sandbox's `/usr/local` once, so that its builds
  need no CMake.
- **Containers:** `tools/tests/container.sh <arm64|amd64> <image|rpms|golden|verify|shell>`
  builds and tests inside a Fedora 45 container (ARM64 via `qemu-user-static`)
  with identical system libraries.
