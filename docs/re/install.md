# The install

The remaster targets GOG's Civilization III Complete (Conquests 1.22): the
offline installer `setup_civilization3_complete_2.0.0.7.exe` (GOG game id
1471405734), or an install made from it. `tools/extract-gog.sh` extracts the
installer with `innoextract` into `game_gog/`.

Configuring and building `Civ3Remaster` require no game files. At run time,
the executable reads art, rules, text, movies, and sounds from `CIV3_DIR`
(default `./game_gog`). The hashes below identify the exact original binaries
that `civ3/` and `jgl/` were rewritten from.

## Reference files

| File | MD5, size, link date |
|---|---|
| `Conquests/Civ3Conquests.exe` | `31c147c03035714c28e3512e5b71cfc6`, 3,417,464 bytes, linked 2006-08-29 |
| `Conquests/jgl.dll` | `6b3734df025f302b987fb906331bae3d`, 499,712 bytes, linked 2004-03-17 |
| `Conquests/sound.dll` | `0d7fad671f0b8ddb45a79511ce325561`, linked 2003-09-27 |
| `Conquests/binkw32.dll` | `92eabf10cb88dc558781497ee4f7cb92` |
| `Conquests/conquests.biq` | `ef1061adac40f32fe0a1d6646fbfffd9` |

## Notes on the original release

- `Civ3Conquests.exe` and `jgl.dll` were linked with MSVC 6. The executable
  is the Conquests 1.22 patch; `jgl.dll` is a 2004 debug-CRT build.
- The original executable creates no threads and loads nothing from GOG
  Galaxy (`goggame-1471405734.dll` is unused). It imports `WinExec` without
  calling it. `jgl.dll` imports `GetEnvironmentVariableA` and `GetVersionExA`
  for its C runtime's heap selection (`__MSVCRT_HEAP_SELECT`).
- Multiplayer strings in `labels.txt` and `script.txt` reference GameSpy
  ("Attempting to Connect to GameSpy", "Players remain in GameSpy Arcade
  room", etc.). There is no single-player `Conquests/Conquests/2 Rise of Rome.biq`
  (its art and text are present, along with `Scenarios/2 MP Rise of Rome.biq`).
- The GOG installer stores `Conquests/conquests.biq`, `conquests.mb`, and the
  `LSANS.TTF` copies under `__support/save/` and copies them into the
  install; `tools/extract-gog.sh` replicates this.

## Local Ghidra exports

For reverse-engineering reference against the original binaries, the scripts
in `tools/ghidra/` export disassembly metadata and decompiled C into the
git-ignored `re/` directory:

```sh
for f in Civ3Conquests.exe jgl.dll; do
	ghidra-headless re/ghidra civ3 -import "game_gog/Conquests/$f" -scriptPath tools/ghidra \
		-postScript ExportForRecomp.java "$PWD/re/exports/$f.tsv"
	ghidra-headless re/ghidra civ3 -process "$f" -readOnly -noanalysis -scriptPath tools/ghidra \
		-postScript Decompile.java "$PWD/re/exports/$f.c"
done
```

The static recompiler and its `.meta` workflow were retired once the native
rewrite completed and are archived at git tag `recompiler-final`.
