# Civilization III remaster

A remaster of **Sid Meier's Civilization III Complete** (Conquests 1.22, GOG's
release) that runs natively on Linux, macOS, Windows, iPadOS and iOS, with a modern
engine: any resolution, HiDPI scaling, Vulkan/Metal presentation, uncapped or
vsynced frame rates and a new audio engine.

The game code is **statically recompiled** into C++ from your copy of
`Civ3Conquests.exe` and `jgl.dll`, and rewritten from it as hand-written source.
The game is built from the rewrite alone; the recompiled originals are the reference
that every rewritten function is checked against, so every rule, AI decision and
quirk matches the original game.

## Status

| Area | State |
|---|---|
| Game code (rewritten, checked against the recompiled original) | Menus, new games, saves, player and AI turns |
| Display | Any resolution, HiDPI, windowed/fullscreen (Alt+Enter), sharp pixel-art scaling, non-blocking vsync |
| Text, input | Working (FreeType with GDI metrics; mouse, keyboard, wheel, clipboard) |
| Saves | The original format: saves move freely between this and the original game |
| Sound, music, movies | Working (miniaudio, SDL3; Bink via FFmpeg) |
| Multiplayer (DirectPlay, GameSpy) | Not supported |

**Hosts:** Linux x86-64 and ARM64; macOS on Apple silicon; Windows on ARM64 (x64
untested); iPadOS and iOS.

## Game files

The build needs GOG's 1.22 release (`Civ3Conquests.exe` MD5
`31c147c03035714c28e3512e5b71cfc6`, see `docs/re/install.md`). Either point
`CIV3_DIR` at a GOG install, or extract GOG's offline installer with
[innoextract](https://constexpr.org/innoextract/) 1.9+:

```sh
tools/extract-gog.sh ~/Downloads/setup_civilization3_complete_2.0.0.7.exe   # into ./game_gog
```

## Building

### Linux and macOS

Requirements: CMake ≥ 3.28, Ninja, GCC 13+ or Clang 17+, Rust (the first configure
builds the recompiler with cargo, which fetches its crates), FreeType, and on Linux
the Vulkan loader. On macOS, Xcode's command line tools plus:

```sh
brew install cmake ninja freetype sdl3 glslang innoextract rust   # sdl3, glslang optional
```

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCIV3_DIR="$PWD/game_gog"
ninja -C build
```

SDL3 is built from source when no system package is found; FFmpeg (Bink decoders
only), miniaudio and TLSF always are. FFmpeg is cached in `~/.cache/civ3-remaster/`
(`$XDG_CACHE_HOME`, or `-DCIV3_CACHE_DIR`) and objects go through ccache when installed
(`-DCIV3_CCACHE=OFF` disables it), so other build directories and worktrees with the
same inputs reuse them.

In a git checkout, configure also enables the repository's git hooks
(`tools/hooks/install.sh`, `docs/testing.md`, "The hooks").

For playing, the release build is a faster game, at the cost of a longer build
(about 2 minutes on 24 CPUs, against 25 to 40 seconds) that a change to the code
makes again in full: `-O3` with link-time and profile-guided optimisation, with
the debug overlay off by default (`-DCIV3_DEBUG_OVERLAY=ON` keeps it). The
build makes an instrumented game that plays some of the golden master's sessions,
and compiles the release with the profile they leave. The measured sessions, a
save's load and its AI turns and a huge map's generation, take 10 to 25% less
time with Clang and 28 to 59% less with GCC than in the default build;
`CMakeLists.txt` has the measurements, which were made on Linux. `./run.sh
--release` builds it in `build-release/` and runs it.

```sh
cmake -S . -B build-release -G Ninja -DCMAKE_BUILD_TYPE=Release -DCIV3_RELEASE=ON -DCIV3_DIR="$PWD/game_gog"
ninja -C build-release
```

The profile needs Clang (with LLVM's `llvm-profdata`) or GCC on Linux, and isn't
made on Windows: there, or for `-O3` and link-time optimisation alone, add
`-DCIV3_PGO=OFF`. The iOS release (`./deploy-ios.sh --release`, below) records it
with a macOS build of the same code on the building Mac.

### Windows

Install Visual Studio 2022+ with the "Desktop development with C++" workload and its
"C++ Clang tools for Windows" and "vcpkg package manager" components, then:

```powershell
winget install Rustlang.Rustup
```

From a Developer PowerShell for VS, in the checkout:

```powershell
cmake --preset windows -DCIV3_DIR="C:/Program Files (x86)/GOG Galaxy/Games/Civilization III Complete"
cmake --build --preset windows
```

The preset uses Visual Studio's clang and static vcpkg libraries (`vcpkg.json`), so
the executable needs no DLLs. The first configure builds those libraries, and vcpkg
caches them for later builds.

## Running

```sh
./run.sh                                         # build if needed, run against ./game_gog
CIV3_DIR=<install> ./build/Civ3Remaster          # or: ./build/Civ3Remaster --game-dir <install>
cmake --install build --strip --prefix "<install>/Conquests"   # install next to Civ3Conquests.exe
```

On Windows, `.\run.ps1` does what `run.sh` does from any PowerShell; `game_gog` can be
a junction to the install (`New-Item -ItemType Junction game_gog -Target <install>`).

Nothing in the install is modified apart from the files the game itself writes
(saves, `conquests.ini`). Press **F12** to save a screenshot to the `Conquests` folder.

## Packaging

These targets copy the game files from `CIV3_DIR` (without saves and settings) into a
self-contained package. Settings, saves, `conquests.ini` and screenshots then live in
a per-user data folder laid out like the install.

| Platform | Command | Result | Data folder |
|---|---|---|---|
| macOS | `ninja -C build app` | `build/Civ3Remaster.app` | `~/Library/Application Support/Civ3Remaster` |
| Linux | `ninja -C build install-user` | `~/.local/bin/civ3remaster`, desktop entry | `~/.local/share/Civ3Remaster` |
| iOS, iPadOS | `./deploy-ios.sh` | App on the connected iPhone or iPad | App's Documents folder (Files app) |

- **macOS:** the app is signed ad hoc (`CODESIGN_IDENTITY` picks another identity).
  That works on the building Mac; copies elsewhere need Developer ID signing and
  notarisation to pass Gatekeeper.
- **Linux:** `tools/install-linux.sh` accepts another prefix, and `--uninstall`
  removes the install (not the saves).

### iPhone and iPad

Needs a Mac with Xcode, and jq (part of macOS 15 and later, else `brew install jq`),
which reads Xcode's device lists. The `ios` preset builds FFmpeg, SDL3 and FreeType for iOS.
One app runs on both; the iPhone gets the same 1024×768 interface as the iPad,
unchanged and so very small.

```sh
./deploy-ios.sh      # build and install on the connected iPhone or iPad
./run.sh --ios       # same, then run it with output in the terminal
./run.sh --ios-sim   # same, in a simulator (a booted one, else an iPad Pro)
./deploy-ios.sh --release   # the release build, in build-ios-release/ (also run.sh --release --ios)
IOS_DEVICE="iPhone 18 Pro" ./run.sh --ios-sim   # a simulator by name
cmake --preset ios -DCIV3_DIR=$PWD/game_gog && ninja -C build-ios app   # by hand
```

Signing uses your Apple Development identity and a provisioning profile for
`dev.gurney.civ3remaster` (`IOS_BUNDLE_ID` overrides); `tools/ios/profile.sh` creates
one if missing, which needs Xcode signed in and the device registered.
`DEVELOPMENT_TEAM` and `IOS_DEVICE` choose between several teams or devices. Each install
copies the full 1.8 GB app.

The game runs in landscape fullscreen at the screen's size in points (scaled to fit
below 1024×768). A tap is a left click, dragging a left drag (a unit's go-to), and
holding still for half a second a right click. The Apple Pencil works the same
way; while it touches the screen, fingers are ignored, so a resting hand doesn't
click. Keyboards, mice and trackpads work as on a
computer (two-finger click = right click). The key left of 1 opens the debug overlay.
Keyboards without a function row, such as the Magic Keyboard, type F1–F10 as Cmd+1–0
and F11 and F12 as Cmd with the two keys right of 0.

## Settings

`civ3remaster.ini` is created on first run next to the executable (or in the
package's data folder).

| Setting | Meaning |
|---|---|
| `[Display] Fullscreen` | Borderless fullscreen on the current desktop |
| `WindowWidth`, `WindowHeight` | Window size (0 = fit the desktop) |
| `GameWidth`, `GameHeight` | Render resolution, at least 1024×768 (0 = window size ÷ `Scale`) |
| `Scale` | UI scale for HiDPI (0 = desktop scale factor) |
| `Filter` | `pixelart` (sharp at any scale), `nearest`, `linear` |
| `ForceKeepRes` | Keep this resolution even when `conquests.ini` asks for 1024×768 |
| `[Presentation] VSync`, `FpsCap` | Presentation pacing; neither makes the game wait |
| `[Audio] MasterVolume` | Volume of sounds, music and movies (1.0 = original, 0 = mute) |

## Documentation

- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md): how the recompiler, runtime and platform layer fit together
- [docs/ROADMAP.md](docs/ROADMAP.md): where the project is heading
- [docs/testing.md](docs/testing.md): the checks a change must pass, the tools run on demand, and how to run them
- [docs/re/](docs/re/): the rewrite's departures from the original, the stack and heap audits, and the install

## Prior art

- [C3X](https://github.com/maxpetul/C3X), [OpenCiv3](https://github.com/C7-Game/OpenCiv3)
  and the CivFanatics community documented the game's internals and file formats.
- [sp00nznet/civ3](https://github.com/sp00nznet/civ3) is an independent static
  recompilation of the same executable, on a different toolkit.
