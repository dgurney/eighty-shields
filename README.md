# Eighty Shields

Eighty Shields is an unofficial remaster of **Sid Meier's
Civilization III Complete**. It's called Eighty Shields because the Cavalry is my favourite military unit in the game.

The game logic and engine are written in safe Rust and preserve the original game's rules, AI, RNG, combat, and `.SAV` compatibility. Building requires no game files.

Playing requires your own copy of Civilization III Complete for all game assets.

> [!NOTE]
> Yes, it's quite obviously AI-written. My own part was planning, playtesting, and telling the agents to stop doing stupid things.

## Status

All game functionality, to the best of my knowledge, works identically to the original. Most deviations from the original are visual fixes, crash fixes, multiplayer hardening that leaves gameplay unchanged, or minor UX improvements, so you will still find that the AI sucks at using armies, or that the scientific age doesn't work correctly, and so on.

Multiplayer is functional, but I have not personally tested it much, so it might have more rough edges than single player.

The [WebAssembly build](#web-browser) is **experimental** and single-player only.

## Game files

Playing requires an install of Conquests 1.22. Point `CIV3_DIR` at it, or
extract GOG's offline installer with
[innoextract](https://constexpr.org/innoextract/) 1.9+:

```sh
tools/extract-gog.sh ~/Downloads/setup_civilization3_complete_2.0.0.7.exe   # into ./game_gog
```

The Linux installer, macOS and iOS app bundles, and web build include three
[scenarios](scenarios/README.md) under **Civ-Content**. For other builds,
follow the installation instructions there.

- **Giant World** adds **Giant**, a 362 × 362 random map, alongside Huge.
- **Austria** lets you play with or as Austria alongside all 31 original
  civilizations.
- **Critical Mass** stress-tests the engine with 30 AI opponents, 512 cities,
  and 8,192 units on a 362 × 362 map.

## Building

### Linux, macOS, and Windows

Install stable Rust with Cargo and the dependencies for your platform.

- **Linux** requires GCC or Clang, pkg-config, SDL3 3.4+ development files,
  and the Vulkan loader.
- **macOS** requires Xcode Command Line Tools, SDL3 3.4+, and pkg-config
  (`brew install sdl3 pkgconf`).
- **Windows** requires the MSVC Rust toolchain and Visual Studio 2022+ with
  "Desktop development with C++" and "C++ CMake tools for Windows".
  Run Cargo in Developer PowerShell so it can find CMake.

The standard build puts `EightyShields` (`EightyShields.exe` on Windows)
in `target/release/`.

```sh
cargo build --release --locked -p civ3-main
```

For [MCP access from Codex or Claude Code](docs/mcp.md), add
`-p civ3-mcp-proxy` to the build command. The proxy keeps the tools available
while the game is closed.

For the best game performance, use `release-lto`. This command also disables
the debug overlay and MCP server.

```sh
cargo build --profile release-lto --no-default-features --locked -p civ3-main
```

The executable goes in `target/release-lto/`. For a quicker build, replace
`release-lto` with `release-thin`.

If SDL3 3.4+ is unavailable on Linux or macOS, add `--features sdl3-from-source`
to either command. This requires CMake and, on Linux, [SDL's build dependencies](https://wiki.libsdl.org/SDL3/README-linux#build-dependencies).

### iOS and iPadOS

On a Mac with Xcode, CMake, and Rust installed via rustup, add the target
for your device or simulator, then follow the
[iPhone and iPad instructions](#iphone-and-ipad).

```sh
rustup target add aarch64-apple-ios       # device
rustup target add aarch64-apple-ios-sim   # simulator
```

### Web browser

You'll need your [game files](#game-files), stable Rust, CMake, Python 3, and the
[Emscripten SDK](https://emscripten.org/docs/getting_started/downloads.html)
(tested with 7.0.5).

```sh
rustup target add wasm32-unknown-emscripten
source /path/to/emsdk/emsdk_env.sh
./run.sh --web
```

On Linux and macOS, the script builds the game and opens
[localhost:8000](http://localhost:8000/) in your default browser. Use a recent
version of Chrome or Firefox and press Ctrl+C in the terminal to stop the
server. Clearing the browser's site data deletes your saves and settings.

To build the bundle without launching it, run `python3 tools/bundle-web.py`.
To serve it manually, run
`python3 -m http.server 8000 --bind 127.0.0.1 --directory target/web`.
To host the game elsewhere, copy the entire `target/web/` folder to a
**private** static web server. The folder contains your game files.

## Running

With the game files in `game_gog/`, run `./run.sh` on Linux or macOS, or
`.\run.ps1` in PowerShell on Windows. Both scripts build and launch the game.

If you've already [built the game](#building), put `EightyShields`
(`EightyShields.exe` on Windows) in `Conquests/` and run it there.
To run it from elsewhere, point `CIV3_DIR` or `--game-dir` at the folder
containing `Conquests/`.

```sh
target/release/EightyShields --game-dir "<install>"
```

The game writes saves and `conquests.ini` to your install. Press **F12** to
save a screenshot in `Conquests/`.

### Adding scenarios

For the Linux installer and the macOS and iOS apps, copy the `.biq` file and
any accompanying folders into `Conquests/Scenarios/` inside the game's
[data folder](#packaging). On Linux, the default path is
`~/.local/share/EightyShields/Conquests/Scenarios/`.

Open **Civ-Content** to choose your scenario alongside the bundled ones.
If a file has the same relative path in both the data folder and the game
install, the game uses the copy in the data folder.

`./run.sh` looks in `game_gog/Conquests/Scenarios/` by default. On Linux,
use this command to share scenarios and saves with the installed game.

```sh
CIV3R_OVERLAY="${XDG_DATA_HOME:-$HOME/.local/share}/EightyShields" ./run.sh
```

## Scenario editor

Run `./run-editor.sh` to open the desktop editor, or pass a scenario path
such as `./run-editor.sh scenarios/Austria.biq`. Press **Ctrl+N** to start a
scenario and **F1** for help. The [editor guide](tools/scenario-editor/README.md)
covers map editing, rules, player setup, and expanded civilization rosters.

## Packaging

These scripts bundle a copy of your game files, so keep the packages private.
Saves, settings, and screenshots go in a separate data folder.

| Platform | Command | Result | Default data folder |
|---|---|---|---|
| Linux | `tools/install-linux.sh` | `~/.local/bin/eighty-shields` and a desktop entry | `~/.local/share/EightyShields` |
| macOS | `tools/bundle-macos.sh` | `target/release-lto/EightyShields.app` | `~/Library/Application Support/EightyShields` |
| macOS [scenario editor](tools/scenario-editor/README.md#macos-app) | `tools/bundle-editor-macos.sh` | `target/scenario-editor/release/Scenario Editor.app` | `~/Library/Application Support/eighty-shields` |
| [iPhone and iPad](#iphone-and-ipad) | `./deploy-ios.sh` | App on the connected device | The app's Documents folder in Files |
| [Browser](#web-browser) | `tools/bundle-web.py` | `target/web/` | IndexedDB for the site |

Linux, macOS, and web use `CIV3_DIR` if set, otherwise `game_gog/`. On Linux,
`tools/install-linux.sh --uninstall` keeps your saves.

<a id="ipad"></a>

### iPhone and iPad

You'll need the [iOS build tools](#ios-and-ipados), `jq` (`brew install jq`
if needed), and the game files in `game_gog/`. Device builds use your
Apple Development identity and provisioning profile.

To install and launch in one step, use `./run.sh --ios` on a connected
device or `./run.sh --ios-sim` in the simulator. Both run in landscape.

**On iPhone**, choose **Touch controls** on the title screen for an
illustrated guide. On smaller screens the button says **Controls**.
During play, open the menu at the top left of the map and choose **Touch controls**.

- Drag the terrain to pan. Pinch or spread two fingers to zoom. Hold a tile
  to inspect it.
- Drag the minimap to move the view, or tap it to open the **World Map**.
  Tap a location there, or drag and lift your finger to return to the map
  at that location.
- In a short menu, slide to a choice and lift your finger to select it.
  In a longer menu, drag to scroll and tap to choose.
- Tap a unit to select it. Tap its name to center the map on it, or tap
  its portrait to choose from the stack. **Orders** lists every available
  action, including those that don't fit on the map.
- To preview a route, drag from the selected unit, its portrait, or
  **Go to** onto a tile. You can also tap **Go to**, then tap a destination.
  Drag the unit or destination, or tap another tile, to change the route.
  Tap the marked destination or **Confirm order** to move.
  Tap **X** to cancel.
- Double-tap a city on the map to open it. Inside the city, tap a tile
  to start or stop working it.
  Spread two fingers to enlarge the city map. Tap the faces below the map,
  then tap a specialist to change their job.
  Tap the project to change production. **Add to Queue** appends a project.
  To replace one, open **Queue** and tap its slot. Tap food, commerce, or
  culture for the city's figures.
- Hold a project, building, citizen, unit, or advance in a list to read about
  it in the Civilopedia. Tap a resource or an output figure for its entry.
  Close the book to return to the same place.
- Tap a text field for the keyboard. Tap or drag to move the cursor, or
  hold and drag to select text. Use **äé** for accents and **123** for numbers.
- Tap a scenario preview for details. Double-tap a save or scenario to open
  it. During setup, tap the leader's name or portrait to edit your tribe.
- Tap the date for reports and **End Turn**. Use **Aa** for the Civilopedia
  and the speech bubble for your advisors. Tap a blue city name to visit
  the city. Tap the advice text for another suggestion.
- Tap a trade partner's name to start talks. You can also double-tap a
  foreign unit on the map or a leader in the Foreign Advisor. Hold a
  technology or resource in the trade list to look it up. Tap a blue gold
  amount to change it, or tap the minus sign to remove it from the deal.

**On iPad**, tap to click, hold to right-click, drag with two fingers to pan,
and pinch to zoom. With a keyboard, hold `Cmd` and press one of the 12 keys
starting at `1` on the number row for `F1` through `F12`.

## Settings

On first run, Eighty Shields creates `eightyshields.ini` next to the executable
or in the [package's data folder](#packaging). The file documents every option.

| Setting | Meaning |
|---|---|
| `[Display] Fullscreen` | Borderless desktop fullscreen (`Alt+Enter` toggles) |
| `GameWidth`, `GameHeight` | Render resolution, ≥ 1024×768 with even width (`0` = follow window ÷ `Scale`) |
| `Scale` | UI scale for HiDPI (`0` = desktop scale factor) |
| `IntegerScale` | Scale by whole multiples only (when the window is large enough) |
| `KeepAspect` | Letterbox at the screen's aspect ratio (`1`, default) or stretch (`0`) |
| `[MCP] Port` | Serve AI agents over MCP at `http://127.0.0.1:<Port>/mcp` (`7303` by default, `0` = off; development builds only) |

The game also keeps the window's size there (`[Window]`), rewriting the file
when it closes.

## Documentation

- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md): crate layout, design invariants, and platform architecture
- [docs/testing.md](docs/testing.md): verification gate (`golden gate`), tests, golden sessions, and tooling
- [docs/mcp.md](docs/mcp.md): the MCP server for agents
- [docs/presentation.md](docs/presentation.md), [docs/audio.md](docs/audio.md), [docs/movies.md](docs/movies.md), [docs/opengl.md](docs/opengl.md): presentation, sound, Bink movies, and line drawing
- [Departures from the original](docs/departures.md)
- [Installation and Bink format references](docs/re/)

## License

The project's code is available under the [MIT License](LICENSE).

## Prior art

- [C3X](https://github.com/maxpetul/C3X), [OpenCiv3](https://github.com/C7-Game/OpenCiv3),
  and the CivFanatics community documented the game's internals and file formats, and were extremely useful references.

## Legalese

Eighty Shields is an independent project. It is not affiliated with or
endorsed by Firaxis Games, 2K, or Take-Two Interactive. Civilization and Civ
are trademarks of Take-Two Interactive Software, Inc.
