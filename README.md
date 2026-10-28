# Civilization III remaster

A native port of **Sid Meier's Civilization III Complete** (Conquests 1.22, Steam or GOG)
to Linux, macOS and Windows, with a modern engine: any resolution, HiDPI scaling, a Vulkan presentation path,
uncapped or vsynced frame rates, windowed or fullscreen play, and a new audio engine.

The game itself is not fully rewritten at this time. The original game code is **statically
recompiled** from your copy of `Civ3Conquests.exe` and `jgl.dll` into C++, so every
rule, AI decision and quirk behaves exactly like the original.

It is the eventual goal of the project to be exclusively readable source code.

Current architecture: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Status

| Area | State |
|---|---|
| Recompiled game code (10,995 exe functions + 916 jgl.dll functions) | runs: menus, loading saves, playing turns, AI turns |
| Display (any resolution, HiDPI scale, windowed/fullscreen, Alt+Enter) | working: Vulkan (SDL_GPU) presenter, sharp pixel-art scaling, mailbox vsync that never stalls the game |
| Text (Lucida Sans via FreeType, GDI metrics) | working |
| Input (mouse, keyboard, wheel, clipboard) | working |
| Saves | original saves load (save format is the game's own) |
| New games (map generation) | working |
| Sound and music (sound.dll replacement: miniaudio decoding, SDL3 output) | working |
| Intro and victory movies (Bink via FFmpeg) | working |
| Map and advisor lines (the game's software OpenGL) | working |
| Multiplayer (DirectPlay, GameSpy, Steam lobbies) | not supported |
| Hosts | Linux x86-64 and ARM64; macOS on Apple silicon (Metal); Windows on ARM64 (Vulkan, or Direct3D 12 via SDL_Renderer); iPadOS (Metal; touch, Magic Keyboard and trackpad) |

## Building

You need CMake ≥ 3.28, Ninja, a C++20 compiler (GCC 13+ or Clang 17+), uv
(it provides Python ≥ 3.12), FreeType and, on Linux, the Vulkan loader. SDL3 is fetched and built when no system package
is found; FFmpeg (Bink decoders only), miniaudio and TLSF are always fetched and built.
FFmpeg is built once per compiler and kept in `~/.cache/civ3-remaster/` (in
`$XDG_CACHE_HOME` if set, or `-DCIV3_CACHE_DIR`), which later build directories use.
On ARM64 (Linux and Apple silicon, see `docs/ARCHITECTURE.md`, "Host CPU") `uv sync`
also needs Rust, to build the recompiler's decoder (iced-x86) from source.

On macOS, Xcode's command line tools provide the compiler and Homebrew the rest
(`sdl3` and `glslang` are optional, they are built from source without them):

```sh
brew install cmake ninja uv freetype sdl3 glslang innoextract rust
```

```sh
# Python tools for the recompiler, at the locked versions (tools/.venv)
uv sync --project tools --frozen
# Point CIV3_DIR at your Civilization III Complete install (the folder containing Conquests/)
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
      -DCIV3_DIR="$HOME/.local/share/Steam/steamapps/common/Sid Meier's Civilization III Complete"
ninja -C build
```

Configuring runs the recompiler over your game files, which takes about 10 seconds.
Its output is kept in the same cache, by the contents of everything it reads, and
objects go through ccache where it is installed (`-DCIV3_CCACHE=OFF` turns it off),
so another build directory or worktree at the same inputs recompiles and compiles nothing.
The build accepts the 1.22 files of either release, and a build is for the
release it was made from:

| Release | `Civ3Conquests.exe` MD5 |
|---|---|
| Steam | `38e79a32832e17adbfe95112ad7c9e10` |
| GOG | `31c147c03035714c28e3512e5b71cfc6` |

### Windows

Install Visual Studio 2022 or later with the "Desktop development with C++"
workload and its "C++ Clang tools for Windows" and "vcpkg package manager"
components (CMake and Ninja come with it), plus uv and Rust (iced-x86 has no
ARM64 wheels):

```powershell
winget install astral-sh.uv Rustlang.Rustup
```

From a Developer PowerShell for VS (which sets `VCPKG_ROOT` and puts clang
on the path), in the checkout:

```powershell
uv sync --project tools --frozen
cmake --preset windows -DCIV3_DIR="C:/Program Files (x86)/GOG Galaxy/Games/Civilization III Complete"
cmake --build --preset windows
```

The preset builds with Visual Studio's clang and takes SDL3, FreeType and
FFmpeg from vcpkg (`vcpkg.json`) as static libraries, so the executable
needs no DLLs. The first configure builds them, which takes about 15 minutes;
vcpkg caches them for later builds. Visual Studio can also open the folder
and use the preset. Only ARM64 has been built so far; on x64 the preset
picks the x64 libraries.

`.\run.ps1 [--steam|--gog]` is `run.sh` for Windows: it enters the developer
environment itself, builds when needed and runs the game against
`game_steam` or `game_gog`, which can be junctions to the installs
(`New-Item -ItemType Junction game_gog -Target <install>`).

The two are different builds of the game (`docs/re/gog.md`). For GOG, point
`CIV3_DIR` at your GOG install, or extract GOG's offline installer with
[innoextract](https://constexpr.org/innoextract/) (1.9 or later):

```sh
tools/extract-gog.sh ~/Downloads/setup_civilization3_complete_2.0.0.7.exe   # into ./game_gog
```

## Installing and playing

Install the executable into the `Conquests` folder of the install, next to
`Civ3Conquests.exe`, and run it from there. Nothing else in the install is changed.

```sh
cmake --install build --strip --prefix "$HOME/.local/share/Steam/steamapps/common/Sid Meier's Civilization III Complete/Conquests"
```
Saves, `conquests.ini` and scenarios are the game's own, so existing saves work and
new saves load in the original game.

You can also run it in place: `CIV3_DIR=<install> ./build/Civ3Remaster`, or
`./build/Civ3Remaster --game-dir <install>`. For development, `./run.sh` builds
when needed and runs against `./game_steam` (a symlink to the Steam install, built
in `build/`) or, with `--gog`, `./game_gog` (built in `build-gog/`).

Press F12 to save a screenshot to the `Conquests` folder.

### macOS app

On macOS a build can also make a self-contained `Civ3Remaster.app`, which carries
the game files of its `CIV3_DIR` (GOG's, as Steam doesn't offer the Windows
release on macOS) and the Homebrew libraries it needs. It leaves out the saves,
settings and other files the game writes, so a played-in install can be used:

```sh
ninja -C build app   # build/Civ3Remaster.app, which can go in /Applications
```
The app never writes inside itself: settings (`civ3remaster.ini`), saves
(`Conquests/Saves`), `conquests.ini` and screenshots go to
`~/Library/Application Support/Civ3Remaster`, laid out like the install.
It is signed ad hoc (`CODESIGN_IDENTITY` names another identity): that is enough
on the Mac that made it, but Gatekeeper blocks a downloaded copy that lacks a
Developer ID signature and notarisation.

### iPad

On a Mac with Xcode, the `ipad` preset builds an iPadOS app that carries the
game files of its `CIV3_DIR` (GOG's): FFmpeg, SDL3 and FreeType are built for
iOS, and the recompiler runs on the Mac as usual. It runs in landscape,
fullscreen, at the screen's size in points (at least 1024x768, scaled to fit
on smaller iPads). A tap is a left click; a hardware keyboard,
mouse or trackpad works as on a computer (a two-finger click is a right click).

```sh
./deploy-ipad.sh      # build, install on the connected iPad (start it from the home screen)
./run.sh --ipad       # the same, then run it with its output here
./run.sh --ipad-sim   # the same in Xcode's iPad simulator (deploy-ipad.sh --sim installs only)
# or by hand:
cmake --preset ipad -DCIV3_DIR=$PWD/game_gog && ninja -C build-ipad app   # build-ipad/Civ3Remaster.app
```
The device build is signed with your Apple Development identity and a
development provisioning profile for its bundle identifier
(`dev.gurney.civ3remaster`, or `IOS_BUNDLE_ID`); when there is none, Xcode makes
it (`tools/ios/profile.sh`), which needs Xcode signed in to the team and the
iPad registered with it. `DEVELOPMENT_TEAM` picks a team when the keychain has
several; `IPAD` names the device when several are connected. Installing copies
the whole 1.8 GB app.

Settings (`civ3remaster.ini`), saves (`Conquests/Saves`), `conquests.ini` and
screenshots go to the app's Documents folder, laid out like the install, which
the Files app shows under On My iPad, so saves can be copied to and from a computer.
The key left of 1 opens the debug overlay; on Apple's ISO keyboards the key
beside left Shift does too, as iPadOS reports those two swapped.

### Linux user install

On Linux a build can install itself for the current user in the same way, with a
desktop entry and the game's icon:

```sh
ninja -C build install-user   # ~/.local/lib/civ3remaster, ~/.local/bin/civ3remaster
```
It copies the game files of its `CIV3_DIR` into `~/.local/lib/civ3remaster/game`
(1.8 GB, shared with the original on Btrfs and XFS), without the saves and settings,
and copies them again only for a build of the other release. As with the macOS app,
settings, saves, `conquests.ini` and screenshots go to `~/.local/share/Civ3Remaster`.
`tools/install-linux.sh` takes another prefix than `~/.local`, and
`tools/install-linux.sh --uninstall` removes the install but not the saves.

## Settings

`civ3remaster.ini` is created next to the executable on first run (for the macOS
app, in `~/Library/Application Support/Civ3Remaster`; for the Linux user install,
in `~/.local/share/Civ3Remaster`).

| Setting | Meaning |
|---|---|
| `[Display] Fullscreen` | Borderless fullscreen on the current desktop |
| `WindowWidth`, `WindowHeight` | Window size (0 = fit the desktop) |
| `GameWidth`, `GameHeight` | Resolution the game renders at, at least 1024×768 (0 = window size ÷ `Scale`) |
| `Scale` | UI scale for HiDPI screens (0 = follow the desktop's scale factor) |
| `Filter` | `pixelart` (sharp at any scale), `nearest`, `linear` |
| `ForceKeepRes` | Use this resolution even if `conquests.ini` asks for 1024×768 |
| `[Presentation] VSync`, `FpsCap` | Presentation pacing; neither makes the game wait |
| `[Audio] MasterVolume` | Volume of sounds, music and movies (1.0 = original, 0 = mute) |

## Prior art

- [C3X](https://github.com/maxpetul/C3X), [OpenCiv3](https://github.com/C7-Game/OpenCiv3)
  and the CivFanatics community documented the game's internals and file formats.
- [sp00nznet/civ3](https://github.com/sp00nznet/civ3) is an independent static
  recompilation of the same executable, built on a different toolkit.
