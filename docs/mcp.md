# MCP server

The game can serve AI agents over the [Model Context Protocol](https://modelcontextprotocol.io/specification/2026-07-28)
for testing and experiments: they see the screen, read the game's state, and
play with the mouse and keyboard as a player does, without a control socket
or a script.

## Codex and Claude Code

Build the stdio proxy once in a new checkout before opening a session.
It needs Rust and Cargo, with no SDL or game install. The desktop development
launchers (`./run.sh` and `.\run.ps1`) also build it alongside the game.

```sh
cargo build --release --locked -p civ3-mcp-proxy --target-dir target
```

Open the trusted repository at its root. Codex (`.codex/config.toml`) and
Claude Code (`.mcp.json`, approved in `.claude/settings.json`) start
`target/release/civ3-mcp-proxy` as the `civ3` server. All seven tools are
available even with the game closed. If the game is unavailable, the tool
reports how to start it. Start or restart the game and use the same session.
For a deterministic game, set `CIV3R_MCP=7303` explicitly.

To use another port, pass its number as the proxy's first argument and set
`CIV3R_MCP` to that number when starting the game. After a change to the
tool definitions, rebuild the proxy and restart the harness's MCP session
to load the new catalogue.

## Turning on the game's HTTP server

- **Build:** the `mcp` Cargo feature, in the default build
  (`cargo build --release --locked -p civ3-main`). The players' build
  (`--profile release-lto --no-default-features`, `./run.sh --release`)
  leaves the server out, with its dependencies.
- **Settings:** `[MCP] Port` in `eightyshields.ini`, `7303` by default in
  the builds with the server (`0` turns it off; a settings file written
  before this default holds `Port=0`). If the port is taken (by another copy
  of the game), the game logs a warning and goes on without the server.
  Deterministic runs (`CIV3R_DETERMINISTIC`: the tests, and agents' runs of
  their own) ignore it, so they never take the port from a person's game nor
  wait for its calls as a controlled game does.
- **Environment:** `CIV3R_MCP=<port>` serves on that port (`0` picks any free
  port and logs the address) whatever the settings say, deterministic or not,
  and the game refuses to start if it cannot listen there. Use it, with a
  per-instance `CIV3R_OVERLAY`, for agents' runs.

Clients that manage their own connection can still use the game's
loopback endpoint directly at `http://127.0.0.1:<port>/mcp`.

## Tools

| Tool | What it does |
|---|---|
| `screenshot` | The screen as a PNG image, in the coordinates input takes |
| `input` | Clicks, double clicks, mouse presses and releases, moves, keys (`ctrl+s`, `Keypad 8`), typing, the wheel, pauses and the window's close, in order; then a wait (idle by default, or change, stable, none) and an optional screenshot |
| `wait` | A wait with no input: the game waiting for input again (after an end of turn), the screen changing, or the screen stable |
| `game_state` | The turn and date, the map, every player (gold, tax rates, government, research, wars), the screen's player and selected unit, the map's messages, the main menu's items with the points to click, and the windows shown, front first. Each window comes with what it shows as text: a popup's text and numbered choices, a right-click menu's items, its lists' rows (the selected one marked, with the points to click those in view), its text fields' text, and its buttons with the points to click, by their label, their tip (the unit orders' tips give their keys) or, for a picture-only button that its window holds by name, that name (OK, Cancel, Close and the like). Up and Down move a popup's, menu's or main menu's selection and Return picks it |
| `units` | Units by player and map area: type, place, hit points, moves, experience, orders, transport |
| `cities` | Cities by player: place, size, food and shields stored, production, buildings |
| `tiles` | Up to 400 tiles: terrain, river, roads and improvements, resource, owner, city, units, whether the screen's player has seen them, and the screen point to click for a tile in view |

The reads show the whole map and every player, as a debugger would, whatever
the player at the screen has seen. A wait that times out is a tool error that
reports the game's state, as does an input the game cannot take (a key name
SDL does not know).

A screenshot remains the way to see what the game draws but keeps nowhere as
text or a control: the map and its units' pictures, the city screen's and
the advisors' drawn figures (their numbers are in `cities` and `game_state`),
the Civilopedia's pages, and buttons whose picture is their only label and
that no window holds by name (the domestic advisor's rate arrows, scroll
arrows).

## How it reaches the game

`civ3-mcp-proxy` (`tools/mcp-proxy`) answers initialization, discovery,
and tool listings locally. Both servers use the same rmcp tool router and
instructions from `civ3-mcp-tools` (`platform/mcp-tools`). On each invocation
the proxy allows 250 ms to connect and check the server's name with
`server/discover`. It sends the call once on that connection and lets the
game handle the tool's timeout. If the reply is lost, check the game state
before repeating input. Cancelling a call closes its connection.

`civ3-mcp` (`platform/mcp`) runs rmcp's Streamable HTTP server on a thread of
its own with a single-threaded tokio runtime. Each tool call becomes a `Call`
on a channel; the server never touches the game's state.

The game's thread takes calls where the window's pump runs the scripted
session (`civ3-autotest`, `engine.rs`), so a call runs in the same place and
the same way as a `CIV3R_CONTROL` step:

- **Input** becomes control-socket lines (`click 287 425 left`,
  `key ctrl+s`, `wait idle 30000`), whose SDL events go through the event
  pump as a player's do. Agents change the game only as a player can.
- **Reads** are `civ3_window::Game::query`, answered by
  `crates/ui/src/game_report.rs` through shared references only, with
  records looked up by `get`, so a read made mid-turn (an AI's turn pumps
  too) changes nothing and cannot end the game.
- **Answers** go back on a one-shot channel. A client that disconnects
  cancels its call: the engine drops the call's remaining steps and its wait.

The steps of concurrent calls run one call after another, in arrival order.

### Deterministic mode and recordings

With `CIV3R_DETERMINISTIC=1` the game stands still between calls, as with
the control socket, and runs only while a call's steps run (a call with
`"wait": "none"` leaves its input queued until the next call). Start a
session with `wait`, since the first call may come before the main menu.
`CIV3R_CONTROL_LOG` records the input and waits, not the reads, as a script
that `CIV3R_SCRIPT=@<file>` replays to the same state.

## Protocol

rmcp serves revision 2026-07-28 (stateless: `server/discover`, request
`_meta`, the `Mcp-Method` and `Mcp-Name` headers) and still answers clients
of the older revisions, without sessions. Requests with an `Origin` header
must come from `localhost`, `127.0.0.1` or `[::1]` (any port), and rmcp
checks `Host` against the same names, which stops another site's page from
reaching the server through DNS rebinding. There is no authentication beyond
listening on the loopback interface.

JSON-RPC goes through rmcp's `serde_json`. The [JSON check](../tools/checks/src/json_ban.rs)
allows `serde_json` in the workspace lockfile only for rmcp, rmcp-macros,
and schemars. The scenario editor has a separate lockfile with additional
exceptions for GPUI and its build dependencies.

## Tests

- `tools/mcp-proxy/tests/session.rs`: the proxy over stdio with the real
  HTTP server, including offline discovery, game restarts, cancellation,
  and a port occupied by an unresponsive listener.
- `platform/mcp/src/tests.rs`: the server over raw HTTP with the test in the
  game thread's place (discovery, the tools' requests and answers, argument
  errors, Origin and header checks, a call left by its client).
- `platform/autotest/src/mcp.rs`: calls as control-socket lines.
- `tools/game-runs/tests/runs/mcp.rs`: the built game played through the
  server, from the main menu to the benchmark save's state and out.
