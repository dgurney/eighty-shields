# The install

The remaster targets GOG's **Civilization III Complete** (Conquests 1.22):
offline installer `setup_civilization3_complete_2.0.0.7.exe` (GOG game id
`1471405734`), or an install made from it. `tools/extract-gog.sh` extracts it
with `innoextract` into `game_gog/` (including copying `conquests.biq`,
`conquests.mb`, and `LSANS.TTF` out of `__support/save/`).

Building requires no game files. At run time, `EightyShields` reads assets from
`CIV3_DIR` (or `--game-dir`, defaulting to `./game_gog`).

## Reference binaries

Original binaries the game code matches:

| File | MD5, size, link date |
|---|---|
| `Conquests/Civ3Conquests.exe` | `31c147c03035714c28e3512e5b71cfc6`, 3,417,464 bytes, 2006-08-29 |
| `Conquests/jgl.dll` | `6b3734df025f302b987fb906331bae3d`, 499,712 bytes, 2004-03-17 |
| `Conquests/sound.dll` | `0d7fad671f0b8ddb45a79511ce325561`, 2003-09-27 |
| `Conquests/binkw32.dll` | `92eabf10cb88dc558781497ee4f7cb92` |
| `Conquests/conquests.biq` | `ef1061adac40f32fe0a1d6646fbfffd9` |

Notes:
- `Civ3Conquests.exe` (Conquests 1.22) and `jgl.dll` (2004 debug-CRT build) were
  linked with MSVC 6. GOG Galaxy (`goggame-1471405734.dll`) is unused.
- There is no single-player `Conquests/Conquests/2 Rise of Rome.biq` in this
  release (only `Scenarios/2 MP Rise of Rome.biq`, though its art and text are
  present).

## Local Ghidra exports

To cross-reference original binary addresses locally in the git-ignored `re/`
directory:

```sh
for f in Civ3Conquests.exe jgl.dll; do
	ghidra-headless re/ghidra civ3 -import "game_gog/Conquests/$f" -scriptPath tools/ghidra \
		-postScript ExportForRecomp.java "$PWD/re/exports/$f.tsv"
	ghidra-headless re/ghidra civ3 -process "$f" -readOnly -noanalysis -scriptPath tools/ghidra \
		-postScript Decompile.java "$PWD/re/exports/$f.c"
done
```

## Looking up the original C++ names

[Aspyr's Mac 1.22 Rev A update](https://www.macgamefiles.com/detail.php?item=19275)
includes Conquests and Play the World. Both executables retain method names,
signatures, vtables, and static data names. The update used here is
`Civilization3MacRevA.dmg` with SHA-256
`d9bed06dba6882db4096efae87ece20ba662e5580da27c6e2ac34f4fd8c2d4b0`.

Run these commands in a scratch directory with 7-Zip and LLVM. The files
inside the installer have a 128-byte MacBinary header before the Mach-O data.

```sh
7z e Civilization3MacRevA.dmg -r Installer.zip
7z e Installer.zip -r 'Civilization 3 * X'
for game in 'Civilization 3 Complete X' 'Civilization 3 Play the World X'; do
    tail -c +129 "$game" > "$game.fat"
    llvm-lipo "$game.fat" -thin i386 -output "$game.i386"
    llvm-nm -an "$game.i386" | sed -E 's/ _(_Z)/ \1/' | llvm-cxxfilt > "$game.symbols"
done
```

Instance fields need evidence from code. For example, the Intel Conquests
constructor `EditGroup::EditGroup()` at `0x00266b24` loads
`EditGroup::def_selected_color` from `0x00416f60` and stores it at
`this + 0x84`. The Windows constructor at `0x0061f4a0` makes the same copy.
The PowerPC slice (`-thin ppc`) also has byte-swapping routines such as
`Game::swizzle()` and `GovernmentType::swizzle(bool)` that show the widths
and array boundaries of saved fields.

Use the GOG executable for addresses and layouts. Match a function by its
arguments, calls, and data accesses. Check each virtual slot against the
Windows caller because destructor entries, overload order, and base class
offsets differ between the compilers.
