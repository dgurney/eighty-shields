# The install

The remaster is built from GOG's Civilization III Complete, Conquests 1.22: the offline
installer `setup_civilization3_complete_2.0.0.7.exe` (GOG game id 1471405734), or an
install made with it. `tools/extract-gog.sh` extracts the installer with innoextract
into `game_gog/`. Configuring checks the MD5 of `Civ3Conquests.exe` against the
recompiler metadata (`tools/tester/data/`), which is made from these files.

## Files

| File | MD5, size, link date |
|---|---|
| `Conquests/Civ3Conquests.exe` | `31c147c03035714c28e3512e5b71cfc6`, 3,417,464 bytes, linked 2006-08-29 |
| `Conquests/jgl.dll` | `6b3734df025f302b987fb906331bae3d`, 499,712 bytes, linked 2004-03-17 |
| `Conquests/sound.dll` | `0d7fad671f0b8ddb45a79511ce325561`, linked 2003-09-27 |
| `Conquests/binkw32.dll` | `92eabf10cb88dc558781497ee4f7cb92` |
| `Conquests/conquests.biq` | `ef1061adac40f32fe0a1d6646fbfffd9` |

- The exe and jgl.dll are linked with the MSVC 6 linker. The exe is the original 1.22
  patch; jgl.dll is a build of 2004.
- The exe creates no threads, and nothing of GOG Galaxy is loaded (the
  `goggame-1471405734.dll` next to it is never loaded). It imports `WinExec` without
  calling it. jgl.dll imports `GetEnvironmentVariableA` and `GetVersionExA` for its C
  runtime's choice of heap (`__MSVCRT_HEAP_SELECT`).
- The multiplayer strings of `labels.txt` and `script.txt` are GameSpy's ("Attempting to
  Connect to GameSpy", "Players remain in GameSpy Arcade room", the connection failure
  messages). There is no `Conquests/Conquests/2 Rise of Rome.biq` (its art and text are
  there, and so is `Scenarios/2 MP Rise of Rome.biq`).
- The installer keeps `Conquests/conquests.biq`, `conquests.mb` and the `LSANS.TTF`
  copies in `__support/save/` and copies them into the install; `extract-gog.sh` does
  the same. It also writes the registry keys the exe reads its folders from.
  Beside the game it installs `Civ3Launcher.exe`, the
  manuals and the Galaxy files.

## Notes for the recompiler

- The game-state hash of `CIV3R_SCRIPT`'s `hash` covers the exe's `.data` section
  (`0x680000`, `0x651000` bytes), which it reads from the mapped PE headers
  (`platform/src/core/autotest.cpp`).
- Ghidra lists the pointer of the exe's `jmp [0xcaad34]` (a function the game looks up
  with `GetProcAddress`) as a computed-jump target, as it does for import thunks; the
  recompiler ignores the jump's own pointer (`Program._jumps_through`).
- The recompiler's scan for code pointers builds each new entry before it checks the next
  candidate, so that a value pointing into a function found in the same scan (`0x544f4e`,
  inside a function Ghidra missed) does not become a function of its own.

## Regenerating the metadata

The metadata comes from the Ghidra scripts in `tools/ghidra/`:

```sh
for f in Civ3Conquests.exe jgl.dll; do
	ghidra-headless re/ghidra civ3 -import "game_gog/Conquests/$f" -scriptPath tools/ghidra \
		-postScript ExportForRecomp.java "$PWD/re/exports/$f.tsv"
	ghidra-headless re/ghidra civ3 -process "$f" -readOnly -noanalysis -scriptPath tools/ghidra \
		-postScript Decompile.java "$PWD/re/exports/$f.c"
	tools/tests/recomp.sh trim-ghidra "re/exports/$f.tsv" "game_gog/Conquests/$f" "tools/tester/data/$f.meta"
done
```

`git config diff.recomp.textconv "tools/tests/recomp.sh dump"` makes `git diff` show a
change to a `.meta` file a function to a line (`.gitattributes`). The files are
sealed, as `trim-ghidra` writes them, and git merges two branches' function by
function and jump by jump (`docs/testing.md`, "Generated data files"): an entry
both changed differently is a conflict, which an export settles.
