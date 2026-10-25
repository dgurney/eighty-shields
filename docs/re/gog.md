# The GOG release next to the Steam one

Civilization III Complete is sold by Steam and by GOG. Both are Conquests 1.22, and the
remaster supports both (issue #28): a build is made from one install, and configuring picks
the recompiler metadata by the MD5 of its `Civ3Conquests.exe` (`tools/recomp/data/steam/`,
`tools/recomp/data/gog/`, `tools/recomp/variants.py`). This document records how the two
releases differ, and what that means for the platform layer.

Sources: GOG's offline installer `setup_civilization3_complete_2.0.0.7.exe` (GOG game id
1471405734), extracted with `tools/extract-gog.sh`; the Ghidra exports of both releases
(`re/exports/` for Steam, `re/exports/gog/` for GOG, same scripts); the function comparison
of `python -m recomp.match` (section 2). Addresses are VAs; "Steam X / GOG Y" names the same
function or global in both. The other specs in `docs/re/` give Steam addresses; `recomp.match
--json` maps them to GOG's (paired functions, and a map of globals).

## 1. Files

| File | Steam (2015 rebuild) | GOG |
|---|---|---|
| `Conquests/Civ3Conquests.exe` | MD5 `38e79a32832e17adbfe95112ad7c9e10`, 3,518,464 bytes, linked 2015-03-19 | MD5 `31c147c03035714c28e3512e5b71cfc6`, 3,417,464 bytes, linked 2006-08-29 |
| `Conquests/jgl.dll` | MD5 `99a4d232848423e8c11cb892fa11f113`, 479,232 bytes, linked 2015-03-19 | MD5 `6b3734df025f302b987fb906331bae3d`, 499,712 bytes, linked 2004-03-17 |
| `Conquests/sound.dll` | identical: MD5 `0d7fad671f0b8ddb45a79511ce325561`, linked 2003-09-27 | |
| `Conquests/binkw32.dll` | identical: MD5 `92eabf10cb88dc558781497ee4f7cb92` | |
| `Conquests/IFC23.dll` | identical | |
| `Conquests/conquests.biq` | identical: MD5 `ef1061adac40f32fe0a1d6646fbfffd9` | |

- Both exes and jgls are linked with the MSVC 6 linker. GOG's exe is the original 1.22 patch;
  Steam's is a rebuild from modified sources, so **no address is the same** in the two.
- GOG's exe imports no `steam_api.dll` and no `SHELL32.dll`, and nothing of GOG Galaxy (the
  `goggame-1471405734.dll` next to it is never loaded). Steam's imports 28 functions GOG's
  lacks: the Steam API, `ShellExecuteA` and the process and thread functions of the lobby
  restart and voice chat (`CreateThread`, `CreateToolhelp32Snapshot`, `OpenProcess`, ...):
  **GOG's exe creates no threads**. GOG's imports 8 that Steam's lacks: `RegCreateKeyExA`,
  `RegSetValueExA`, `GetEnvironmentVariableA`, `GetSystemTime`, `WinExec` (imported, never
  called) and Winsock's `connect`, `ioctlsocket`, `setsockopt`. GOG's jgl also imports
  `GetEnvironmentVariableA` and `GetVersionExA`, both for its C runtime's heap selection
  (`__MSVCRT_HEAP_SELECT`).
- Data files are the same apart from:
  - the multiplayer strings in every `labels.txt` and `script.txt` (GameSpy in GOG's, Steam
    in Steam's: "Attempting to Connect to GameSpy/Steam", "Players remain in GameSpy Arcade
    room/Steam lobby", the connection failure messages) and four multiplayer backgrounds in
    `civ3PTW/Art/Multiplayer`;
  - GOG has no `Conquests/Conquests/2 Rise of Rome.biq` (its art and text are there, and so
    is `Scenarios/2 MP Rise of Rome.biq`);
  - the editors (`Civ3ConquestsEdit.exe`, `Civ3XEdit.exe`) and `LSANS.fot`.
- GOG's installer keeps `Conquests/conquests.biq`, `conquests.mb` and the `LSANS.TTF` copies
  in `__support/save/` and copies them into the install; `extract-gog.sh` does the same.
  It also writes the registry keys of section 3.1. Steam-only files: `steam_api.dll`,
  `steam_appid.txt`, `Civ3Restarter.exe`, `TestApp3910.exe`; GOG-only: `Civ3Launcher.exe`,
  the manuals, the Galaxy files.

## 2. Function comparison

`cd tools && .venv/bin/python -m recomp.match ../game_steam/Conquests/Civ3Conquests.exe
../game_gog/Conquests/Civ3Conquests.exe --list` (and the same for jgl.dll) pairs the
functions the recompiler finds in both builds (its docstring has the method; Ghidra's Version
Tracking is the interactive equivalent):

| | exe functions (Steam instructions) | jgl.dll functions |
|---|---|---|
| same instructions (addresses aside) | 3,810 (104,132) | 650 |
| same instructions, other order or constants | 316 (29,595) | 17 |
| paired, different instructions | 2,755 (607,589) | 136 |
| unpaired | Steam 4,096 (65,939), GOG 4,101 (51,277) | Steam 103, GOG 159 |

Most of the code by size is paired but different, for reasons that are not game logic:

- **Code generation.** The two builds inline differently: GOG's exe inlines small accessors
  that Steam's calls (popup centring, Steam 0061c320 / GOG 00604cb0; the popup show function
  Steam 0062daf0 / GOG 00611530), and GOG's has an SSE2 path in an inlined copy (section
  3.3). Register allocation and instruction scheduling differ throughout. Two thirds of the
  unpaired functions have at most 5 instructions: accessors that one build inlined.
- **Structure layouts.** Field offsets moved in some of the game's structures (e.g. `0x1cbc`
  in Steam, `0x1cb8` in GOG in Steam 00525fb0 / GOG 0051c300), so code that is otherwise the
  same differs in its displacements. Saves are interchangeable all the same: the save format
  is written field by field.

So the instructions cannot show that the game logic is the same. The behaviour can: the
benchmark session (`tools/tests/golden.sh`'s script, extended through a second turn) draws
the same pixels in both builds at every screenshot, through the AI's turn and the next
turn's advisor popups. The saved games differ (section 4).

Functional differences found (all outside the rules of the game):

| What | Steam | GOG |
|---|---|---|
| Base game and PTW folders | constants `..\` and `..\Civ3PTW` (00557920, 00557950) | registry `Install_Path` (0054ca10, 0054ca70), section 3.1 |
| Online play | Steam lobbies, P2P and voice chat (`docs/re/exe-os.md` 8.1) | GameSpy, and a "Direct IP" button in the lobby |
| Start-up | `SteamAPI_Init`, "Steam must be running" message on failure | nothing |
| CPU-info library result | unused | SSE2 flag used by the FLC palette copy; the library is dropped (section 3.3) |

## 3. What the platform layer does for GOG

### 3.1 Registry

GOG 00597e20 (Steam 005a56e0) gets the Civilization III folder from 0054ca10, which reads
`HKLM\SOFTWARE\Infogrames Interactive\Civilization III\Install_Path`; without it, the
game stops with `INSTALLATION_ERROR_CIV3` (its own error popup, GOG 005cdac0). 0054ca70
reads PTW's folder from `HKLM\SOFTWARE\Infogrames\Civ3PTW\Install_Path`. The HLE answers
both as GOG's installer leaves them, with the install root (`C:\Civ3`) and `C:\Civ3\civ3PTW`
(`hle/src/services.cpp`). Steam's exe opens the first key too, for `Min_Install`, which stays
absent. File paths in GOG's exe are therefore absolute (`C:\Civ3\Sounds\...`) where Steam's
are relative (`..\Sounds\...`). The two folders are hand-written (`civ3/game/paths.cpp`,
`docs/re/exe-os.md`, 3.1): GOG's take the platform's install root, the same strings, without
the registry, which only the build without hand-written code still reads.

GOG's GameSpy code (00637580) keeps a generated key in `HKCU\Software\GameSpy\GameSpy 3D
Registration\Crypt` with `RegCreateKeyExA`/`RegSetValueExA`. The HLE refuses to create keys.
The SDK is dropped (`docs/re/multiplayer.md`, "LAN games and GameSpy"), so only the build
without hand-written code still asks.

### 3.2 jgl.dll (2004)

GOG's jgl is an older build with another object layout: the jgl object's vtable is at
`0x100685f8` (Steam `0x100655f0`) and its slots are in the same order, but the fields moved
(`GetWidth`/`GetHeight`, slots 42/43, read `+0x12c`/`+0x130`, Steam `+0x13c`/`+0x140`). It
fills `DEVMODEA` with `dmSize = 148`, the size before Windows 2000, which Windows accepts:

- `SetModeByIndex` (slot 25, 1003b9e0) passes such a `DEVMODEA` to `ChangeDisplaySettingsA`.
  The HLE took any size but 156 for an unfilled `DEVMODEA` (`docs/re/jgl.md` 3.4) and kept
  the desktop mode, so GOG ran at 32 bpp; it now accepts 148 as well.
- `PushTempMode` (slot 27, 1003bc40) saves the current mode with `EnumDisplaySettingsA` into
  the 148 bytes at `+0x98`, without setting `dmSize`. The HLE wrote a 156-byte `DEVMODEA`,
  whose last 8 bytes cleared the screen width and height at `+0x12c`. The exe centres every
  popup on jgl's `GetWidth()`/`GetHeight()` (GOG 00604cb0), so popups opened centred on
  (0, 0). `EnumDisplaySettingsA` now writes no further than the size the caller declares, or
  the fields up to `dmDisplayFrequency` (124 bytes, as in Wine) when it declares none. This
  changes Steam's game-state hashes too: Steam's jgl makes the same call into a 156-byte
  buffer, whose last 32 bytes are no longer cleared.

### 3.3 SSE2

GOG's exe runs the Intel CPU-info library at start-up (GOG 0062ce00, as Steam's does) and,
unlike Steam's, uses its result: the FLC palette loader (GOG 00601870) copies 16 bytes at a
time with `movdqu` when the SSE2 flag at `0xB429AC` is set. The library sets it when its
probe (00642290: `xorpd xmm0, xmm0` inside `__try`) does not fault, even though the runtime's
`cpuid` reports no SSE2. The recompiler supports `movdqu` for this (`op_movdqu` in
`tools/recomp/lift.py`).

Both paths give the same palette, and the loader is hand-written now (`civ3/engine/flc.cpp`,
`docs/re/engine.md`, "FLC animations"). The library is dropped (#86, `civ3/libs/cpu_info.cpp`,
`docs/ARCHITECTURE.md`, "Dropped libraries"), so the flag stays 0 and the loader takes the plain
path, as the original does on a CPU without SSE2. The two paths leave different values in one
slot of the frame, `[esp+0Ch]`: each packet stores its byte count there (`count*3`, 006018ed),
and the SSE2 path, when the count is at least 16, overwrites it with what is left after the
16-byte blocks (`count*3 & 0xF`, 0060192d). The hand-written loader leaves the count, the
plain path's, and the tester's flc test leaves the flag at 0. The SSE2 path also left its last
block in xmm0, which nothing else reads: the only other code with xmm registers was the
library's own probes, which ran before any FLC is loaded. The recompiler keeps `movdqu` for the
build without hand-written code (`-DCIV3_OVERRIDES=OFF`), which runs the original library and
loader.

### 3.4 Steam presented as offline

With GOG's behaviour as the reference, the Steam build gets a Steam that is running but
offline: `SteamAPI_Init` succeeds, `SteamUser()->BLoggedOn()` returns false and the other
interfaces are NULL (`hle/src/services.cpp`; the alternative `docs/re/exe-os.md` 8.1
describes). The game then starts without the "Steam must be running" message (which the HLE
used to suppress by its text) and never uses Steam. Choosing Internet play shows each
release's own message and falls back to local games: "Failed to connect to Steam..." in
Steam's, "No Multiplayer support present..." in GOG's (GameSpy's connect fails, as it does on
Windows now that GameSpy's servers are gone; the SDK is dropped, `docs/re/multiplayer.md`).

### 3.5 Other

- The game-state hash of `CIV3R_SCRIPT`'s `hash` covers the exe's `.data` section, which
  differs (Steam `0x69d000`, `0x657000` bytes; GOG `0x680000`, `0x651000` bytes); it is read
  from the mapped PE headers (`hle/src/autotest.cpp`).
- Ghidra lists the pointer of GOG's `jmp [0xcaad34]` (a function the game looks up with
  `GetProcAddress`) as a computed-jump target, as it does for import thunks; the recompiler
  ignores the jump's own pointer (`Program._jumps_through`).
- The recompiler's scan for code pointers builds each new entry before it checks the next
  candidate, so that a value pointing into a function found in the same scan (GOG's
  `0x544f4e`, inside a function Ghidra missed) no longer becomes a function of its own. In
  Steam's exe this removed two such entries (`0x514942`, `0x564153`); the generated code is
  otherwise unchanged.
- The differential tester's per-function tables and known differences are per release
  (`tools/recomp/tests/known.py`, `gen_funcs.py`).

## 4. Verification

- `python -m recomp.tests --game ../game_gog` passes, with the GOG counterparts of Steam's
  function-specific known differences (the Cyrix check 00642320, jgl's CRT `exp`
  100593e1/10059810, the FDIV workaround 1005f230/1005fa21).
- `tools/tests/golden.sh` gives the same hashes run after run on GOG; its baseline is its
  own (the hashes cover memory, which the releases lay out differently).
- The benchmark session draws the same pixels in both releases (section 2).
- Saved games are not byte-identical between the releases. The uncompressed autosave after
  the benchmark session (5,340,382 bytes in both) differs in 5,106 bytes, all of them memory
  that the game saves without having set it, in some `UNIT`, `CTZN` and `RPLE` records and
  the GAME record's date (`docs/re/saves.md`, "What varies"), and so does the doomstacked
  session's. `golden.sh` compares saves of the same release only.

## 5. Regenerating the metadata

GOG's metadata comes from the same Ghidra scripts as Steam's, with the programs in the
project's `gog` folder:

```sh
for f in Civ3Conquests.exe jgl.dll; do
	ghidra-headless re/ghidra civ3/gog -import "game_gog/Conquests/$f" -scriptPath tools/ghidra \
		-postScript ExportForRecomp.java "$PWD/re/exports/gog/$f.json"
	ghidra-headless re/ghidra civ3/gog -process "$f" -readOnly -noanalysis -scriptPath tools/ghidra \
		-postScript Decompile.java "$PWD/re/exports/gog/$f.c"
	(cd tools && .venv/bin/python -m recomp.trim_ghidra "../re/exports/gog/$f.json" \
		"../game_gog/Conquests/$f" "recomp/data/gog/$f.json")
done
```
