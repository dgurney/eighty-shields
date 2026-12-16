# Working on this repo

Architecture lives in `docs/ARCHITECTURE.md`, subsystem guides in `docs/*.md`,
and testing details in `docs/testing.md`. Track bugs and review findings as
GitHub issues (`gh issue list`), not notes in docs.

## Policy & judgement calls

- **Code is the source of truth.** Answer game-behaviour questions from
  `crates/` and cite them.
- **Same game, gameplay bugs included — fix crashes players can hit.**
  Preserve original rules, AI, RNG, combat, and `.SAV` compatibility, including
  original gameplay bugs (e.g. broken scientific golden age, poor army AI). Fix
  crashes and memory-unsafety bugs that real play reaches: games, saves and
  scenarios made by the game or its editor, and messages from another copy of
  the game. Do not accommodate states that only hand-crafted or corrupted files
  can hold; a panic or the original's own crash there is fine. Record
  deliberate departures in `docs/departures.md`.
- **Loop pacing:**
  - *Clock-spin loops:* replace busy-waits only with
    `civ3_core::timer::wait_until` and a proven spin token
    (`civ3_base::symbols::spins::Proven`); never on loops that do work each
    iteration.
  - *Idle redraw loops:* skip repeated identical frames only with one
    `civ3_window::frame_wait` at loop end and a proven round token
    (`civ3_base::symbols::rounds::Proven`); never on loops that count
    iterations.
  - *Map animation loops:* do not add sleeps, frame-skipping, or custom pacing
    to unit-move, battle, or map animation loops; they count iterations paced
    only by the presenter's simulated blit cost.
- **Never commit** game install assets, build dirs, or `re/`, and never copy
  code from `re/thirdparty/`.
- **Prefer existing libraries** (SDL3, Symphonia, skrifa, zeno, pcx, ENet,
  egui, rmcp) over reimplementing them.
- **Self-contained comments:** explain *why*, not *what*. Comments must stand
  on their own with no placeholder TODOs, no GitHub issue numbers, no Markdown
  file references, and no references to deleted ports.
- **Fix misnamed identifiers immediately** (fields, functions, arguments)
  regardless of scope.
- **Issues:** record uncovered decisions on the issue and keep working on the
  rest. Report task results in one edited summary comment per issue, not a
  comment per finding.
- **Never bypass git hooks:** no `--no-verify`, `-n`, or changing
  `core.hooksPath`; fix what they refuse.

## Scenario editor (`tools/scenario-editor/`)

Follow standard desktop conventions when adding editor features. Offer
object-specific actions in the right-click menu for both map objects and
their labels. Support keyboard access, including Shift+F10 for the selected
object, Enter to activate, and Escape to dismiss. Let users switch open
menus by moving across the menu bar. Verify both mouse and keyboard paths
in the running editor when changing interactions.

## Build and run

Building requires no `CIV3_DIR` or game files:

```sh
cargo build --release --locked -p civ3-main
CIV3_DIR=$PWD/game_gog ./target/release/EightyShields
```

- `./run.sh [args]` builds and runs against `game_gog` (`--release` builds the
  players' build, without the debug overlay, with thin LTO in
  `target/release-thin/`; players get fat LTO from `release-lto`).
- macOS (Apple silicon): Homebrew deps in `README.md`; `CIV3R_CONTROL` socket
  paths max 103 bytes, so use a relative path.
- Windows: `cargo build --release --locked -p civ3-main` with CMake on the
  path for SDL3's source build (a VS Dev PowerShell has it), or `.\run.ps1`.
- iOS / iPadOS (Mac + Xcode): `./run.sh --ios` (`--ios-sim`, `IOS_DEVICE`);
  `./deploy-ios.sh` installs only.

## Testing

First ask whether tests are needed and whether a shorter check suffices
(`docs/testing.md`).

### The gate

Required before pushing committed code to `main`:

| Change | Required |
|---|---|
| `crates/`, `Cargo.toml`, or `tools/tester/` | `tools/tests/tool.sh golden gate` |
| Other changes (platform, debug overlay, etc.) | Appropriate build and tests for what changed |

Passing runs write a `.gate` receipt keyed by non-Markdown tree content,
shared across checkouts/worktrees and checked by `tools/hooks/pre-push`.
`--no-build` or mid-run edits exit `PARTIAL` (3) with no receipt.

### Adding tests and troubleshooting

- **Rule tests** (`crates/game/tests/rules/`, `crates/app/tests/rules/`): build
  reachable states from committed saves (`Harness::load_save`) or new games
  (`Harness::new_game`), fix RNG seeds (`set_game_rng`, `set_crt_rng`), and
  keep expected outputs in `crates/game/tests/rules/expected/<group>.txt`.
- **Golden sessions:** start from a real save set up via game actions and
  update `tools/tests/golden-hashes.txt` with `tools/tests/tool.sh golden record`.
- **Troubleshooting saves:** commit a save to `saves/` with an entry in
  `saves/README.md` before investigating it.

### Running tests

- **One heavy run at a time:** all `golden` commands and `gate` share one lock
  at nice 19 — never bypass it or detach with `setsid`/`nohup`/`systemd-run`.
  Use `tools/tests/tool.sh golden stop` (or `stop --now`) and `golden resume`.
- **Overlays:** always set a per-instance `CIV3R_OVERLAY=<scratch dir>` when
  running the game directly so the install is never written and concurrent runs
  do not clobber each other.

| Need | Command |
|---|---|
| Full gate + receipt | `tools/tests/tool.sh golden gate` |
| Workspace tests | `cargo test --workspace --release --locked` |
| One rule group | `cargo test -p civ3-game --test rules <group>` (or `-p civ3-app`) |
| Tooling tests | `cargo test --release --locked -p civ3-golden` |
| Session hashes | `tools/tests/tool.sh golden verify [--sessions=...] [build]` |
| Save round-trips | `tools/tests/tool.sh golden roundtrip [--saves=...] [build]` |
| Compare two builds | `tools/tests/tool.sh golden [mp] check --oracle=<ref> <build>` |
| Single-build hashes (incl. screen) | `tools/tests/tool.sh golden [build [save dir]]` |
| Coverage / benchmarks | `tools/tests/coverage.sh`, `tools/tests/bench.sh` |

- **Headless:** `SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy` (the
  default for every program but the game's executable, so tests are headless).
- **Interactive control:** launch with
  `CIV3R_DETERMINISTIC=1 CIV3R_CONTROL=<scratch>/ctl CIV3R_CONTROL_LOG=<scratch>/session.txt`
  and step via
  `tools/tests/tool.sh control -s <scratch>/ctl -t 300 'click 287 425' 'wait idle' 'shot <scratch>/a.png'`.
  Inspect shots before choosing next steps and prefer waits over guessed delays
  (`key RETURN; wait idle` ends a turn; animated screens ignore clicks until
  done). Replay with `CIV3R_SCRIPT=@<scratch>/session.txt`, ending with `quit`.
  `CIV3R_MCP=<port>` serves the same control to MCP clients (`docs/mcp.md`).

### Boat (only when explicitly requested)

- Create with `boat new --name civ3-tests --no-env --ttl 7200`, run
  `tools/tests/boat.sh <id> setup` once, run `gate`/`verify`, and stop with
  `boat stop <id>` when finished.
- Jobs run detached: if disconnected or timed out, wait and fetch via
  `tools/tests/boat.sh <id> collect <run>` (never poll in a loop). Clean up old
  `/home/user/civ3-tests/runs` dirs after collecting.
