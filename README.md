# Eighty Shields

Eighty Shields is an unofficial, fan-made remaster of **Sid Meier's
Civilization III Complete** (Conquests 1.22) for Linux, macOS, Windows,
iPadOS, and iOS. Its native Rust engine supports any resolution, live window
resizing, HiDPI scaling, Vulkan/Metal presentation, uncapped or vsynced frame
rates, cross-platform LAN/Direct IP multiplayer, and a new audio engine.

Eighty Shields is an independent project. It is not affiliated with or
endorsed by Firaxis Games, 2K, or Take-Two Interactive. Civilization and Civ
are trademarks of Take-Two Interactive Software, Inc.

The game logic and engine (`crates/`) are written in safe Rust and preserve
the original game's rules, AI, RNG, combat, and `.SAV` compatibility.
Building requires no game files. **Playing requires your own copy of
Civilization III Complete** for the art, rules, text, movies, and sounds.

> [!NOTE]
> Yes, it's quite obviously AI-written. My own part was planning, playtesting, and telling the agents to stop doing stupid things.

## Status

| Area | State |
|---|---|
| Game code | Safe Rust: menus, new games, saves, player and AI turns, scenarios, victory/hall of fame |
| Display | Any resolution, live resize, HiDPI, windowed/fullscreen (`Alt+Enter`), sharp pixel-art scaling, non-blocking vsync |
| Text, input | Rust glyph rasterization with GDI metrics; mouse, keyboard, wheel, clipboard, touch/Apple Pencil on iOS |
| Saves | Original `.SAV` format for ordinary games. [Expanded scenarios](scenarios/README.md) require the remaster |
| Sound, music, movies | Rust mixer with Symphonia decoding and SDL3 playback. Bink movies by a Rust decoder |
| Multiplayer | Hot seat, PBEM, and cross-platform LAN / Direct IP between remaster builds (ENet); legacy GameSpy servers not supported |

Out of these, multiplayer has received the least amount of testing, so it may have more rough edges.

## Game files

Playing requires an install of Conquests 1.22. Point `CIV3_DIR` at it, or
extract GOG's offline installer with
[innoextract](https://constexpr.org/innoextract/) 1.9+:

```sh
tools/extract-gog.sh ~/Downloads/setup_civilization3_complete_2.0.0.7.exe   # into ./game_gog
```

To play as Charles V without replacing any of the original civilizations,
copy [Austria.biq](scenarios/Austria.biq) into `Conquests/Scenarios/` and
choose **Civ-Content → Austria**. The macOS and iOS app bundles already
include the scenario.

## Building

Cargo builds everything; building requires no `CIV3_DIR` or game files.
Warnings fail the build (`.cargo/config.toml`). A fresh clone's git hooks are
set by `tools/hooks/install.sh`, which `./run.sh` and `tools/tests/tool.sh`
run.

### Linux and macOS

Requirements: a recent stable Rust with Cargo, a C compiler for the link,
SDL3 3.4 or newer with its development files (found with pkg-config), and on
Linux the Vulkan loader. On macOS, install Xcode command line tools plus:

```sh
brew install rust sdl3 pkgconf innoextract
```

```sh
cargo build --release --locked -p civ3-main   # target/release/EightyShields
```

Where the system has no SDL3 3.4, `--features sdl3-from-source` builds it
from source, which takes CMake and, on Linux, SDL's
[build dependencies](https://wiki.libsdl.org/SDL3/README-linux#build-dependencies),
X11's extensions' headers among them. Cargo builds the game, the audio engine with
Symphonia, the Bink movie decoder, the ENet transport, the debug overlay
with egui, and the MCP server for agents ([docs/mcp.md](docs/mcp.md)). The
release build that players get has fat LTO, one codegen unit, and neither the
debug overlay nor the MCP server (`./run.sh --release` builds and runs it with
thin LTO instead, which builds much faster, in `target/release-thin/`):

```sh
cargo build --profile release-lto --no-default-features --locked -p civ3-main   # target/release-lto/EightyShields
```

### Windows

Install Visual Studio 2022+ with "Desktop development with C++" (the MSVC
compiler, Windows SDK, and linker) and "C++ CMake tools for Windows", and a
recent stable Rust with Cargo and the MSVC Rust target for the build
architecture. SDL3 is built from source and linked statically, so the
executable needs no extra DLLs. With CMake on the path (a Developer
PowerShell for VS has Visual Studio's):

```powershell
cargo build --release --locked -p civ3-main   # target\release\EightyShields.exe
```

### iOS and iPadOS

For iPhone and iPad builds, install CMake (`brew install cmake`; SDL3 is
built from source) and a recent stable Rust with rustup, and add the target
for the device or simulator on the build Mac:

```sh
rustup target add aarch64-apple-ios       # device
rustup target add aarch64-apple-ios-sim   # Apple silicon simulator
```

## Running

```sh
./run.sh                                       # build and run against ./game_gog
target/release/EightyShields --game-dir "<install>"
CIV3_DIR="<install>" target/release/EightyShields
install -s target/release-lto/EightyShields "<install>/Conquests"
```

On Windows, `.\run.ps1` builds and runs against `game_gog` from any
PowerShell; `game_gog` can be a junction to the install
(`New-Item -ItemType Junction game_gog -Target <install>`).

The game writes saves and `conquests.ini` to the install. Press **F12** to
save a numbered screenshot in the `Conquests` folder.

## Packaging

These scripts copy game files from your install into a self-contained
package for personal use. Keep the package private. Settings, saves,
`conquests.ini`, and screenshots stay in a per-user data folder.

| Platform | Command | Result | Data folder |
|---|---|---|---|
| macOS | `tools/bundle-macos.sh` | `target/release-lto/EightyShields.app` | `~/Library/Application Support/EightyShields` |
| Linux | `tools/install-linux.sh` | `~/.local/bin/eighty-shields`, desktop entry | `~/.local/share/EightyShields` |
| iOS, iPadOS | `./deploy-ios.sh` | App on the connected iPhone or iPad | App's Documents folder (Files app) |

- On **macOS**, the script builds the release version, bundles `game_gog`,
  and signs the app ad hoc. You can specify an executable, an install, and
  an app path. Set `CODESIGN_IDENTITY` to sign with a different identity.
- On **Linux**, the installer puts the release build and a copy of `game_gog`
  in `~/.local/lib/eighty-shields` by default. You can specify an executable,
  an install, and a prefix. Pass `--uninstall` to remove the app and keep
  your saves.

### iPhone and iPad

Requires a Mac with Xcode and `jq` (included on macOS 15+, else
`brew install jq`). One universal app runs on both iPhone and iPad in
landscape fullscreen:

```sh
./deploy-ios.sh [--release]    # build and install on the connected device
./deploy-ios.sh --thin         # same, release build with thin LTO
./run.sh [--release] --ios     # build, install, and launch with console output
./run.sh [--release] --ios-sim # same in a simulator (IOS_DEVICE selects a device)
```

Device builds sign with your Apple Development identity and provisioning
profile (`IOS_BUNDLE_ID`, `DEVELOPMENT_TEAM`, and `IOS_DEVICE` override
defaults). Tap to left-click, drag to left-drag, hold for half a second to
right-click, drag with two fingers to pan the map, and pinch to zoom (Apple
Pencil works for single-contact gestures); keyboards, mice, and trackpads work
as on desktop (`Cmd+1`–`0` and the two keys right of `0` send `F1`–`F12`).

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
- [docs/re/](docs/re/): documented departures from the original and install reference

## License

The project's code is available under the [MIT License](LICENSE).
The license does not cover the original game's assets or trademarks.

## Prior art

- [C3X](https://github.com/maxpetul/C3X), [OpenCiv3](https://github.com/C7-Game/OpenCiv3),
  and the CivFanatics community documented the game's internals and file formats, and were extremely useful references.
