# Community reverse-engineering resources for Civ3 Conquests 1.22 (Steam)

Research date: 2026-10-17. Target: Steam `Conquests/Civ3Conquests.exe`, md5
`38e79a32832e17adbfe95112ad7c9e10`, SHA-1 `01f705b1ce6f5d1cfd5a861f88ca1413764f8019`,
3,518,464 bytes, PE timestamp 2015-03-19 (0x550A3E1F).

How to read this document:

- **[verified]** means checked against our own install, binaries or a cloned repo.
- **[reported]** means taken from a third-party source and not independently checked.
- **[uncertain]** means sources disagree or the information is partial.

## 0. The most important findings

1. **Someone has already statically recompiled this exact exe.** `sp00nznet/civ3`
   (<https://github.com/sp00nznet/civ3>) lifts the Steam `Civ3Conquests.exe` (SHA-1
   `01f705b1ce6f5d1cfd5a861f88ca1413764f8019`, the same file as ours) to C with the
   `pcrecomp` toolkit. It reports 15,929 lifted functions, 0 lift errors, and a
   differential "oracle" test that matches the original's state for 19 turns. It also
   claims a native Linux build in which `jgl.dll` and `sound.dll` are lifted too and run
   on a Win32 HLE (Win32 reimplementation) over SDL2 and ffmpeg. The project is 16 days
   old, MIT-licensed, and has 1 star. Its bring-up notes are the most implementation-relevant
   documents found in this research (section 6.1). [reported]
2. **There is no DirectDraw.** `jgl.dll` (the 2015 Steam build, and also the 2002/2003
   builds in our install) imports only KERNEL32, USER32 and GDI32. It renders into GDI DIB
   sections (`CreateDIBSection`), presents with `BitBlt`/`StretchBlt`, and switches modes with
   `EnumDisplaySettingsA`/`ChangeDisplaySettingsA`. The game asks for 1024x768 at **16 bpp**.
   The DIBs are **RGB555** 16-bit, plus 8-bit DIBs with colour tables. The exe separately
   uses **OpenGL 1.1 immediate mode, only to draw lines**, into the same DIB.
   [verified: imports. reported: RGB555 and the OpenGL/GDI overlap, from Wine bug 41930,
   C3X and sp00nznet]
3. **C3X has address tables for this exe.** `civ_prog_objects.csv` in C3X has ~1,017 Steam
   addresses (globals, functions, call sites, vtable slots), with GOG and PCGames.de
   equivalents for each. `Civ3Conquests.h` (6,524 lines) defines the game's structs, including
   the `JGL_*`, `Sprite`, `PCX_Image` and `FLC_Animation` types. The repo has **no licence**.
   [verified]
4. **Every proprietary format has an open reader.** SAV and BIQ are PKWARE DCL
   (binary-literal mode, 4 KiB dictionary), readable with zlib's `contrib/blast`. AMB is
   RIFF-like chunks plus an embedded SMF MIDI, fully documented. FLC is standard FLIC with a
   Civ3 header extension. Bink 1 (`BIKi`) decodes with FFmpeg: all 10 movies in our install
   decode with no errors under FFmpeg 8.1.2 (the system build used for this check; the
   remaster builds its own n8.0.3). [verified]

## 1. C3X (Flintlock / maxpetul)

- Repository: <https://github.com/maxpetul/C3X>. Home page:
  <https://forums.civfanatics.com/resources/c3x.28759/>. Main thread:
  <https://forums.civfanatics.com/threads/c3x-exe-mod-including-bug-fixes-stack-bombard-and-much-more.666881/>.
- What it is: an EXE mod. A launcher/installer (`ep.c`) uses TCC, which it bundles in
  `tcc/`, to compile `injected_code.c` (1.7 MB of C) and inject it into a new `.c3x`
  section of `Civ3Conquests.exe`. The injected code patches the game at the addresses in the
  CSV. It is actively developed (last commit 2026-10-12).
- **Licence: none.** The GitHub API reports `license: null`, and the repo has no LICENSE file
  (only `tcc/COPYING.txt`, for TCC). Treat it as all rights reserved: we can read it for
  reference, but should not copy code from it. [verified]
- Cloned (shallow) to `re/thirdparty/C3X`, at commit
  `d4e71c4e644bbfe52638c1d180778136e3b906b6` (2026-10-12). It is 384 MB, of which 175 MB is
  `.git` and most of the rest is images and video. Nothing from it was built or run.

### 1.1 Files that matter

| File | Content |
|---|---|
| `civ_prog_objects.csv` | 1,026 rows: `JOB, GOG ADDR, STEAM ADDR, PCG ADDR, NAME, TYPE`. `TYPE` is a C type or function-pointer signature with calling convention. |
| `Civ3Conquests.h` | Structs and enums. The header says it was "originally created by Antal1987, modified for use by TCC". Uses `__fastcall` plus a dummy `int edx` parameter to emulate `__thiscall`. |
| `C3X.h` | The mod's own state; also some game-object notes. |
| `Trade Net X/Civ3Conquests.hpp`, `convert_header_for_cpp.py` | A C++-compatible version of the header. |
| `Ghidra scripts/Civ3TypesFromHeader.py` | Imports `Civ3Conquests.h` into a Ghidra data-type manager. Its notes say to first copy the `wingdi.h` and `WinDef.h` categories from Ghidra's `windows_vs12_32` archive. |
| `Ghidra scripts/Copy{DataTypes-1,Functions-2,SymbolsMarksComments-3,SymbolTypes-4}.py` | Port types, functions and symbols between two open programs (GOG to Steam). |
| `Ghidra scripts/ExportProgForPython.py`, `correlator/correlator.py` | Export functions to JSON and match them across builds by similarity. The 90 MB GOG/Steam JSON exports are not in the repo. |
| `trade_net_addresses.txt` | 282 code references to the trade-network array, per build. |
| `Notes/*.txt` | RE notes, e.g. `Antal's Hex Patches.txt` and `interesting_object_notes.txt`. |
| `Sound Test/sound_test.cpp` | A standalone program that drives `sound.dll` to play an AMB (section 1.4). |
| `AMB Editor/amb_file.c` | A complete AMB reader and writer (section 4.3). |
| `DayNight/*.py` | PCX/FLC palette tooling (indexed PCX writer, FLC darkener, etc.). |
| `lend/ld32.c` | An x86-32 instruction length decoder. |

### 1.2 How addresses are keyed per executable

- `ep.c` identifies the exe **by file size only** [verified]:

  | Build | File size | `.rdata` | `.rdata` size | CSV column |
  |---|---|---|---|---|
  | GOG | 3,417,464 | 0x665000 | 0x1B000 | 1 |
  | **Steam** | **3,518,464** | **0x682000** | **0x1B000** | **2** |
  | PCGames.de | 3,395,072 | 0x665000 | 0x1A400 | 3 |

  An exe with a `.c3x` section is reported as "Modded".
- Values in the `JOB` column [verified, counts from the CSV]:

  | `JOB` | Meaning | Rows |
  |---|---|---|
  | `define` | Global or function address | 363 |
  | `inlead` | Function entry hooked with a trampoline | 225 |
  | `repl call` | A call site redirected | 311 |
  | `repl vptr` | A vtable slot replaced | 47 |
  | `repl vis` | Not investigated | 31 |
  | `ext walup` | Extends work-area loops | 25 |
  | `ignore` | Entry not processed | 22 |

  The special address `0x0FF` means "off for this exe". The Steam column is zero in 9 rows,
  all `ignore` rows. Some of them are known only for GOG:
  `PCX_Image_create_and_init_jgl_image(w, h, bit_depth, ...)` (GOG `0x5FC710`),
  `PCX_Image_draw_region_to_location`, `PCX_Image_fill` and `PCX_Image_set_color_table`.
  These are worth locating in the Steam build ourselves.
- Antal1987's addresses (section 2) match the **PCGames.de** column. For example,
  `BIC_get_asset_path` is `0x5982A0` and `p_bic_data` is `0x9C34C8`. So his work was done on
  the retail/no-CD 1.22 exe, not the Steam one. [verified]

### 1.3 Sample of Steam addresses (from the CSV)

Spot-checked: `0x439620`, `0x541D30`, `0x610360` and `0x64E510` all start with function
prologues in our exe. `tile_at` computes `(map_width/2)*y + x/2`, with the map width read
from global `0x9E9CD4`. [verified]

| Name | Kind | Steam | GOG | PCG | Type / notes |
|---|---|---|---|---|---|
| `p_bic_data` | global | `0x9E5D08` | `0x9C3508` | `0x9C34C8` | `BIC *` |
| `p_game` | global | `0xA74E50` | `0xA52658` | `0xA52618` | `Game *` |
| `p_main_screen_form` | global | `0xA1AF00` | `0x9F8700` | `0x9F86C0` | `Main_Screen_Form *` |
| `p_units` / `p_cities` / `leaders` | global | `0xA75680` / `0xA75668` / `0xA75698` | | | |
| `tile_at` | fn | `0x439620` | `0x437A70` | `0x437AF0` | `Tile * __cdecl (int x, int y)` |
| `rand_int` | fn | `0x626440` | `0x60BAB0` | `0x60B9E0` | |
| `get_int_from_conquests_ini` | fn | `0x592D50` | `0x585B00` | `0x585860` | |
| `do_load_game` / `do_save_game` | fn | `0x5A0490` / `0x59F1D0` | | | |
| `load_scenario` | fn | `0x5A8660` | `0x59AB50` | `0x59A870` | |
| `BIC_get_asset_path` | fn | `0x5A5E30` | `0x598580` | `0x5982A0` | `char * __thiscall (BIC*, char*, bool show_error_popup)` |
| `perform_interturn_in_main_loop` | call site | `0x4FFB21` | `0x4F6759` | `0x4F6819` | |
| `PCX_Image_construct` | fn | `0x60FC10` | `0x5FC420` | `0x5FC300` | |
| `PCX_Image_read_file` | fn | `0x610360` | `0x5FC820` | `0x5FC700` | `(this, char *path, PCX_Color_Table *out_ct, int ct_start, int ct_count, unsigned flags)` |
| `Sprite_construct` / `Sprite_slice_pcx` | fn | `0x608170` / `0x6083D0` | | | slice takes `(PCX_Image*, x, y, w, h, arg6, arg7)` |
| `Sprite_draw` | fn | `0x6087E0` | `0x5F82E0` | `0x5F8210` | `(this, PCX_Image *canvas, x, y, PCX_Color_Table *ct)` |
| `handle_cursor_change_in_jgl` | fn | `0x64B410` | `0x6268A0` | `0x624C00` | |
| `get_font` | fn | `0x557980` | `0x54CAD0` | `0x54CB30` | `(int size, FontStyleFlags style)` |
| `OpenGLRenderer_initialize` | fn | `0x64E220` | `0x62B1A0` | `0x6274B0` | `(this, PCX_Image *texture)` |
| `OpenGLRenderer_draw_line` / `_set_color` / `_set_opacity` | fn | `0x64E510` / `0x64E560` / `0x64E600` | | | |
| `play_sound_effect` | fn | `0x541D30` | `0x537700` | `0x537780` | `void __cdecl (int sound_effect)` |
| `initialize_map_music` / `deinitialize_map_music` | fn | `0x540670` / `0x5405A0` | | | `(int civ_id, int era_id, bool)` |
| `Units_Image_Data_load_animation` | fn | `0x406810` | `0x4062A0` | `0x4062D0` | `(this, char *asset, FLC_Animation*, civ_id, ...)` |
| `Animator_update` | fn | `0x4F7BE0` | `0x4EEC40` | `0x4EED00` | |
| `Timer_clear` | fn | `0x644F10` | | | |

The CSV also has the Steam IAT slots for `OutputDebugStringA` (`0x68219C`),
`GetAsyncKeyState` (`0x6822E0`), `GetProcAddress` (`0x682130`), `GetModuleHandleA`
(`0x6820B8`) and `MessageBoxA` (`0x6822E4`).

### 1.4 What C3X knows about jgl, Sprite, PCX and sound [verified, from the header and sources]

- **jgl structs:**
  - `JGL_Graphics` has a vtable with 86 slots (`m00`-`m85`). Only a few are named:
    `m01_Create_Window`, `m31_Create_Image`, `m39/m40_*Triple_Values` and `m45_Null`. Per
    sp00nznet, slot 22 (`+0x58`) is set-mode.
  - `JGL_Image` holds `RTL_CRITICAL_SECTION`, `BitCount`, clip and image `RECT`s, a
    back-pointer to `PCX_Image`, `BITMAPINFO` plus 255 palette dwords, `HRGN`, `HBITMAP`, two
    `HDC`s, `Bits_Data`, and DC/bits refcounts. In other words, a GDI DIB section wrapper.
  - The `JGL_Image` vtable names `acquire_dc`/`release_dc`, `m13_Set_Clip_Region`,
    `m16_Copy_To_Dest`, `m17_fill_area`, `m54_Get_Width`, `m55_Get_Height`,
    `m57_Get_Bit_Count` and `m59_Set_Color_Table`. `m07_m05_Get_Pixel` returns
    `unsigned short *`, i.e. 16-bit pixels.
  - `JGLSprite` (vtable: `m04_set_color_table`, `m05_get_color_table`,
    `m10_get_bits_per_pixel`, `m11_get_stride`, `m12_get_width`, `m13_get_height`).
  - `JGL_Color_Table` (vtable: `m04_Get_Palette_Colors`, `m05_Set_Palette_Colors`,
    `m08_Get_Palette_Color`).
  - `JGL_Renderer` is `{ JGL_Image *Image; int field_8[171]; ... }`, embedded in
    `PCX_Image`.
- **Game-side wrappers:**
  - `PCX_Image` is `{ vtable; JGL_Renderer JGL; }`.
  - `Sprite` is `{ vtable; JGLSprite *jgl_sprite; ...; PCX_Color_Table *; widths/heights }`.
  - `PCX_Color_Table` wraps a `JGL_Color_Table`.
  - `FLC_Animation`, `FLC_Frame_Image`, `FLC_Direction_Start_Frames`, plus a full FLIC chunk
    type enum (`FLCT_COLOR_256 = 4`, `FLCT_BYTE_RUN = 0xF`, `FLCT_DELTA_FLC = 7`,
    `FLCT_PREFIX_TYPE = 0xF100`, `FLCT_FRAME_TYPE = 0xF1FA`, etc.).
- **jgl entry point:** `get_graphsy_object_ptr` returns the `JGL_Graphics` object, and
  everything else goes through vtables. Wrapping jgl at the DLL boundary means implementing
  those vtables. Alternatively, follow sp00nznet's route of lifting `jgl.dll` too and
  implementing GDI underneath it.
- **`sound.dll` interface** (from `Sound Test/sound_test.cpp`; MSVC `__thiscall` methods):
  - `init_sound_timer(0, 0)` (cdecl; Civ3 passes 0, 0).
  - `create_sound(SoundCore **out, const char *path, int type)`, with type
    `1=WAV, 2=MIDI, 3=AIF, 5=AMB`. 0 means "detect from extension" and does not work.
  - Export ordinal 5 is `Dll_Wave_Device::create_device(Wave_Device **, unsigned long)`,
    returning enum `SNDERR`. Ordinal 7 is the MIDI equivalent. C3X uses ordinals because the
    names are mangled. The exe contains no `create_sound` string, so it probably also
    resolves by ordinal. [uncertain]
  - Device vtable slot 4 is `initialize(HWND, flags)`: flags 2 for wave, 0 for MIDI.
  - `SoundCore` vtable slots (at least 77 slots):

    | Slot | Method |
    |---|---|
    | 4 | `load_file(path)` |
    | 7 | `play()` |
    | 16 | `set_volume(0..127)` |
    | 22, 24 | Unnamed; return 0 |
    | 27 | `set_flags(unsigned)` (Civ3 passes 0) |
    | 50 | A getter |

  - The exe contains the string "The sound header files used in the game do not match the
    ones used in sound.dll", so `get_sound_version` is checked at startup.
- The README says C3X supports GOG, Steam and PCGames.de 1.22. The changelog has "Fix
  graphical issues when running on Wine". The config has `draw_lines_using_gdi_plus = wine`,
  which reimplements the game's OpenGL line drawing with GDI+ because "the game using both
  Windows GDI and OpenGL to draw to the same canvas" breaks under Wine.

## 2. Antal1987's work

- Repository: <https://github.com/Antal1987/C3CPatchFramework>, created 2014-05-27, last push
  2014-06-11, no licence. Release thread:
  <https://forums.civfanatics.com/threads/patch-framework-for-c3c-v1-22.526966/>. Patches
  thread (Patch_v1 to v8, attachment links):
  <https://forums.civfanatics.com/threads/useful-patches-for-civ-3-conquests-v1-22.526285>.
- Contents:
  - `Info/Civ3Conquests.h` (6,225 lines). Its header says "This file has been generated by
    IDA Pro. It contains local type definitions from `...\Conquests\Civ3Conquests.idb`".
  - Per-class headers in `Civ3/*.h` (BIC, City, Leader, Unit, Map_Renderer, etc.).
  - Hand-decompiled functions: `Info/class_Combat_Controller__Process_Combat.cpp` (53 KB),
    `class_Unit__Process_AI.cpp` and `class_City__Check_Mobilization_Bonus.cpp`.
  - A DLL patch framework (`C3CPF.dll`) with hard-coded addresses.
- **No IDA database (.idb) was ever published** as far as I can find. Neither thread nor the
  repo links one. The "SDK" is just the IDA local-types export. [uncertain: absence of
  evidence]
- **Addresses target the PCGames.de/retail 1.22 exe, not Steam** (section 1.2). Use C3X's
  CSV to translate them.
- Value today: C3X's `Civ3Conquests.h` is a maintained superset of Antal's header, so read
  Antal's mainly for the decompiled combat and AI routines and the `Civ3/*.h` class split.

## 3. OpenCiv3 (formerly C7), and c3sat

- Repository: <https://github.com/C7-Game/OpenCiv3> (MIT, ~670 stars, active). Site:
  <https://www.openciv3.org>. Forum: <https://forums.civfanatics.com/forums/civ3-future-development.604/>.
- What it is: a from-scratch remake in **Godot 4 and C#**, pre-alpha and partly playable. It
  is not a reimplementation of the original engine; it imports Civ3 data and assets. Its save
  format is its own JSON.
- Format code (C#, MIT) rather than prose documentation:

  | Path | What it reads |
  |---|---|
  | `QueryCiv3/` | BIQ and SAV: `Biq.cs`, `Sav.cs`, and `BiqSections/*.cs` / `SavSections/*.cs` with one struct per 4-char section (BLDG, PRTO, RACE, TILE, CITY, LEAD, ...). A port of c3sat's Go `queryciv3`. |
  | `Blast/` | PKWARE DCL decompression (Apache-2.0, from jamestelfer/Blast, a port of zlib's `contrib/blast`). |
  | `ConvertCiv3Media/ReadPcx.cs` | 8-bit PCX with the 768-byte palette at EOF. |
  | `ConvertCiv3Media/ReadFlic.cs` | Civ3 FLC, including the Civ3 header fields (section 4.4). |
  | `ConvertCiv3Media/ReadAmb.cs` | AMB to a list of `{delayStart, wavName, speed/volume random ranges}`. |
  | `C7Engine/C7GameData/ImportCiv3.cs` | Maps BIQ/SAV into its own model (2,214 lines). |
  | `C7/Lua/civ3/textures/*.lua` | Which PCX sheet and cell each UI element and unit icon comes from. Useful for asset layout. |

- The wiki has no format pages, but its "Index of resources"
  (<https://github.com/C7-Game/OpenCiv3/wiki/Index-of-resources>) links the canonical
  threads: AMB analysis (<https://forums.civfanatics.com/threads/amb-format-analysis.675489/>),
  BIX/BIQ format
  (<https://apolyton.net/forum/civilization-series/civilization-iii/122361-civilization-iii-bix-biq-file-format>),
  the save format (<https://forums.civfanatics.com/threads/the-civilization-iii-save-format.48270/>),
  and conquests.ini (<https://forums.civfanatics.com/threads/conquests-ini-settings.68520/>).
- **c3sat** (<https://github.com/JimOfLeisure/c3sat>; the old `myjimnelson/c3sat` URL
  redirects there; MIT):
  - Go DCL decompressor: `civ3decompress/`.
  - Data-format notes: `_dev_notes/data_format/`, including `Civ3C-SaveFileNotes.txt`,
    `2020notes.md` (LEAD layout, nesting), and `biq-notes-from-apolyton`, a 2,291-line copy
    of Gramphos' BIX/BIQ spec.

## 4. File formats

### 4.1 SAV

- **Container:** PKWARE DCL "implode". Our saves and `conquests.biq` start `00 06`: byte 0 is
  0, meaning binary (uncoded) literals, and byte 1 is 6, meaning a 4 KiB dictionary. zlib's
  `contrib/blast` (<https://github.com/madler/zlib/tree/master/contrib/blast>) handles this.
  A scratch Python port decompressed `saves/benchmark_civ3complete.SAV` from 616,036 to 5,335,485
  bytes in 0.6 s. Autosaves are written uncompressed [reported, CFC], so the loader must
  detect the format: an uncompressed file starts with `CIV3`. [verified]
- **Layout:** a stream of sections. Each starts with a 4-char tag, usually followed by an
  int32 byte length, and the data is little-endian. Some sections are unnamed arrays sized
  from BIQ counts, and some tags repeat with different meanings in different scopes. Parse in
  order; do not seek by tag text, because tags can occur inside strings.
  [reported: c3sat, CFC 48270]
- **Our benchmark save** [verified]:
  - Header: `CIV3`, then `00 1a`, `18 00 00 00`, `0a 00 00 00`. QueryCiv3 reads these as a
    short "magic", major version 24 and minor version 10. Then 16 bytes that look like a GUID.
  - Next, a `BIC ` block of 0x20C bytes holding the BIQ reference. When a custom
    scenario is used, a complete embedded BIQ (`BICQ`/`BICX`) follows. This save has none: it
    uses the default `conquests.biq`. [reported, c3sat]
  - Section order, with the tag offset and its int32 length (the scan is approximate,
    because tags also match inside data):
    1. `GAME` at 0x512, then the main `GAME` (848 bytes) at 0x22BB.
    2. `DATE`x3 interleaved with `PLGI`x2 (4 and 8 bytes), then `CNSL` (228).
    3. `WRLD`x3, with lengths 2, 164 and 52, as in c3sat's notes.
    4. `TILE`x51200, one per tile. Tiles are stored as width/2 x height.
    5. `CONT`x26 (8 bytes each).
  - Then an unnamed int32 array of resource counts, then 32 x
    (`LEAD`, `CULT`, `ESPN`x2), with 32 LEADs in every Conquests save.
  - Then 1,108 `UNIT`+`IDLS` pairs and 280 `CITY` blocks. Each city has
    `POPD`/`CTZN`/`BINF`/`BITM`/`DATE`/`CTPG` children.
  - Then `CLNY` (absent in this save), `HIST`, `PALV`x32 (148 bytes each), `TUTR` (92),
    `FAXX` (88), `RPLS` (548; the replay, with `RPLT`/`RPLE` children), and `PEER` (24)
    at the end.
- **Field-level docs:** QueryCiv3 `SavSections/*.cs` is the most complete and current
  source. Next best are c3sat's notes and CFC thread 48270 (Sirp and Adrain; PTW/vanilla era,
  so some offsets are stale). LEAD gold is "encoded". [reported]
- For a recompilation, the exe's own save/load code is ground truth. These docs are only for
  tooling and for validating our own loader.

### 4.2 BIQ / BIX / BIC

- File types: `.bic` (vanilla, magic `BIC `, versions 2 to 4.01), `.bix` (PTW, `BICX`,
  version 11.x) and `.biq` (Conquests, `BICX` or `BICQ`, version 12.x). Usually DCL-compressed;
  the editor can save them uncompressed. [reported, Gramphos]
- Our `conquests.biq` decompresses from 30,501 to 209,222 bytes. It starts `BICX` `VER#`;
  version major/minor at offset 24 reads **12.8**.

  | Section | Count |
  |---|---|
  | BLDG | 83 |
  | CTZN | 6 |
  | CULT | 6 |
  | DIFF | 8 |
  | ERAS | 4 |
  | ESPN | 9 |
  | EXPR | 4 |
  | GOOD | 26 |
  | GOVT | 8 |
  | RULE | 1 |
  | PRTO | 141 |
  | RACE | 32 |
  | TECH | 83 |
  | TFRM | 13 |
  | TERR | 14 |
  | WSIZ | 5 |
  | FLAV | 1 |
  | GAME | 1 |

  Map sections (`WCHR`, `WMAP`, `TILE`, `CONT`, `SLOC`, `CITY`, `UNIT`, `CLNY`) appear only in
  scenarios with custom maps. [verified]
- Spec: the Apolyton thread above (Gramphos), mirrored in c3sat's `biq-notes-from-apolyton`.
  Code: `QueryCiv3/Biq.cs` and `BiqSections/*.cs`. The C3X header's `BIC`, `UnitType` etc.
  structs show the in-memory form.

### 4.3 AMB (unit and ambience sound scripts)

Spec: <https://github.com/maxpetul/Civ3AMBAnalysis/blob/master/AMBFormat.org> (MIT), with
`AMBReader.py`. C3X's `AMB Editor/amb_file.c` has a complete reader and writer. [verified]

- **Chunks:** a RIFF-like sequence of chunks: many `prgm` and `kmap` chunks, one `glbl`
  chunk, and one embedded Standard MIDI File (`MThd` plus `MTrk`s). Each of our 419 `.amb`
  files starts with `prgm`.
- **Endianness:** outside the MIDI, integers are little-endian and strings are
  NUL-terminated. Inside the MIDI, integers are big-endian and strings are not terminated.
- **`prgm` chunk:**
  - Fields: `size`, `number`, `flags`, `max_speed`, `min_speed` (signed), `max_vol`,
    `min_vol`, then `0xFA`, then two strings: `effect_name` and `var_name`.
  - Flags: bit 0 randomises speed, bit 1 randomises volume.
  - Speed scale is roughly 100 units per 6%.
- **`kmap` chunk:** `size`, flags=2, 0, 0, `var_name`, `item_count`, `item_size`=12, then
  items of `[12 bytes: 127,0,1]` + `wav_filename`, then a closing `0xFA`.
- **`glbl` chunk:** 12 bytes with no known use.
- **MIDI:** format 1. Track 0 is the info track (always named "Seq-1"; carries the tempo).
  Each further track is one sound: its program change selects a `prgm` and its NoteOn delta
  gives the start time.
- **Playback:** start each WAV at its NoteOn time, with a random speed (pitch) and volume
  within the `prgm` ranges. This is easy to do with miniaudio.
- **Shipped data quirks:**
  - A few AMBs are malformed: `GalleyAttack`, `HopliteAttackA`, `WarChariotAttack` and
    `AntiTankAttack` have orphan tracks, and `ChariotAttack` has a duplicate prgm number.
  - Some `.mid` files ship next to units: `Conquests/Art/Units/Crusader/*.mid` are AMB
    fragments (`glbl` + MIDI), and the PTW Guerilla ones are plain SMF. They seem to be
    unreferenced leftovers. [verified magic. "unreferenced" is not checked exhaustively]

### 4.4 FLC (unit, leaderhead and other animations)

- Standard Autodesk FLC (magic `0xAF12`) with 8-bit frames, a `COLOR_256` palette chunk (4),
  `BYTE_RUN` (15) and `DELTA_FLC` (7) chunks.
- **Civ3 header extension**, in the normally reserved bytes of the 128-byte header
  (offsets per `ReadFlic.cs`; our `warriorAttackA.flc` shows the same):

  | Offset | Field | warriorAttackA |
  |---|---|---|
  | 0x06 | Total frames | 120 = 8 x 15 |
  | 0x08 / 0x0A | Cropped width / height | 91 x 71 |
  | 0x10 | Frame delay | 83 ms |
  | 0x60 | Number of directions ("animations") | 8 |
  | 0x62 | Frames per direction | 15 |
  | 0x64 / 0x66 | x/y offset of the cropped frame | 73 / 71 |
  | 0x68 / 0x6A | Original frame size | 240 x 240 |
  | 0x6C | Total animation time | 1250 ms |

  Leaderheads have 0 at 0x60, so treat them as a single animation. OpenCiv3 notes that every
  direction ends with a "ring frame". [verified bytes. field meanings partly uncertain]
- **Unit INI** (e.g. `Art/Units/warrior/Warrior.INI`) [verified]:

  | Section | Content |
  |---|---|
  | `[Speed]` | `Normal Speed`, `Fast Speed` |
  | `[Animations]` | FLC per action: `DEFAULT RUN WALK ATTACK1-3 DEFEND DEATH DEAD FORTIFY FORTIFYHOLD FIDGET VICTORY TURNLEFT TURNRIGHT BUILD ROAD MINE IRRIGATE FORTRESS CAPTURE STOP_AT_LAST_FRAME PauseROAD PauseMINE PauseIRRIGATE` |
  | `[Timing]` | A float per action |
  | `[Sound Effects]` | `.amb` or `.wav` per action |
  | `[Version]` | `VERSION=1` |
  | `[Palette]` | `PALETTE=` |

- **Palette** [uncertain: one forum layout, partly matched by our files]:

  | Indices | Use |
  |---|---|
  | 0-63 | Civ colours. Placeholders in the FLC, replaced at runtime from `Art/Units/Palettes/ntpNN.pcx` (a 1x1 PCX that carries a full 256-entry palette). |
  | 64-223 | Unit colours |
  | 224-239 | Smoke/fog shades |
  | 240-254 | Shadow shades |
  | 255 | Transparent (magenta) |

  Our warrior FLC has 220-254 as pure red placeholders and 255 as `FF00FF`.

### 4.5 PCX conventions [verified on our files]

- 8-bit, 1 plane, RLE. Palette marker `0x0C` at EOF-769, then 768 bytes of RGB.
  `BytesPerLine` is even, so odd widths carry a pad byte per row.
- **Index 255 = magenta `FF00FF`** and **index 254 = green `00FF00`** (near-green, e.g.
  `06FC02`, in some files) are reserved keys. For example, `Art/interface/menuButtons.pcx` and
  `Art/Terrain/xtgc.pcx` have both. Forum posts say they are "preset slots for transparency".
  In vanilla files the last colour is the background, while in PTW files the next-to-last is.
  How the engine treats 254 versus 255 (transparent, shadow, or alpha) should be confirmed in
  `PCX_Image_read_file` / `Sprite_slice_pcx` (`flags`, `ct_start`, `ct_count`). [uncertain]
- Separate greyscale alpha PCXs exist (e.g. `Art/interface/box left alpha.pcx`,
  `Art/city screen/TopFadeBarAlpha.pcx`). `Sprite_draw_for_hud` takes an `alpha` sprite.
- Install totals: 3,861 PCX, 1,686 FLC, 419 AMB, 2,275 WAV, 54 MP3 (diplomacy and
  build/wonder music) and 6 MID.

### 4.6 Text

`Conquests/Text/*.txt` are CRLF files in Windows-1252: `script.txt` (dialogs), `labels.txt`,
`Civilopedia.txt`, `PediaIcons.txt`, `diplomacy.txt` and the credits files.

- `;` starts a comment.
- `#KEY` lines open entries; the first word after `#` is a key, e.g. `#caption`, `#button`.
- `^` forces a new line and `^^` centres it. `{...}` is bold and `[...]` is italic, and either
  can span lines.
- `$NAMEn` substitutes string *n*. `$NUMn` and `$HEXn` are numbers; `$LINKn`, `$DROPDOWNn`
  and `$DROPLINKn` are special.
- The Civilopedia uses `$LINK<Text=Key>`.

The translator notes at the top of `script.txt` document all this. They also warn that adding
or removing blank lines breaks the file, so the parser is line-sensitive. [verified]

### 4.7 Bink and other middleware

- All 10 `.bik` files in the install are **Bink 1 revision `i`** (`BIKi`):
  - `intro.bik` is 640x480; the others are 640x360 or 320x240, at 29.97 or 30 fps.
  - Audio is 44.1 kHz stereo `binkaudio_dct` (most) or `binkaudio_rdft` (`race.bik`,
    `security_briefing.bik`).
  - Every file fully decodes with the system's FFmpeg 8.1.2 (decoders `binkvideo`, `binkaudio_dct`,
    `binkaudio_rdft`; demuxer `bink`) with no errors. [verified]
- The exe imports 16 `binkw32` functions: `BinkOpen`, `BinkDoFrame`, `BinkNextFrame`,
  `BinkWait`, `BinkClose`, `BinkCopyToBuffer`, `BinkGetRects`, `BinkSetIOSize`,
  `BinkSetSoundSystem`, `BinkOpenDirectSound`, and the `BinkBuffer{Open,Close,Lock,Unlock,Blit,SetOffset}`
  family. sp00nznet reimplemented the `BinkBuffer*` path as an in-memory 32-bit buffer,
  because Bink's own DirectDraw presentation faulted headless.
- **`sound.dll`** (2003 build) imports DSOUND, WINMM, ole32 and `mss32.dll`:
  - WAV mixing goes through DirectSound; MIDI goes through WINMM.
  - From Miles it imports only `AIL_startup`/`AIL_shutdown`, `AIL_set_redist_directory`,
    `AIL_file_*` and `AIL_mem_*`, and it references `RIB_*`/`ASI_stream_*`. So Miles appears
    to be used **only to decode MP3** (via `Redist/win32/Mp3dec.asi`). [verified imports;
    "MP3 only" inferred]
  - It runs its own thread with a message loop (`MsgWaitForMultipleObjects`,
    `PostThreadMessageA`). [reported, sp00nznet]
- The exe also imports `IFC23.dll` (Immersion force-feedback mouse; 7 C++ entry points),
  `steam_api.dll` (13 entry points; the game runs after a "Steam must be running" message if
  `SteamAPI_Init` fails), `WSOCK32` (multiplayer), and WINMM `mmio*`/`time*`. It loads
  `DPLAYX.dll` and `MSVFW32.dll` by name.

## 5. Display handling, conquests.ini, Wine/Proton

### 5.1 How the game drives the display

- **WinMain is `sub_005786F0`** in the Steam exe [reported, sp00nznet; our bytes at `0x5786F0`
  are a prologue].
  1. It reads `conquests.ini` and calls jgl's set-mode through the `JGL_Graphics` vtable
     (`[edx+0x58]`, slot 22) with 1024x768 at **16 bpp**.
  2. jgl walks its `EnumDisplaySettingsA` list for an exact width, height and 16 bpp match.
  3. Windows 8+ lists no 16-bit modes, so the lookup fails, set-mode returns 1, and WinMain
     exits silently with code 0.
  4. The shipping exe only works on modern Windows because the app-compat database applies a
     16-bit-colour shim to `Civ3Conquests.exe` by name. RDP sessions, which offer only the
     client's mode, fail the same way.

  [reported, sp00nznet bring-up notes]
- Rendering is GDI DIB sections: 16-bit RGB555 plus 8-bit with colour tables. Presentation is
  `BitBlt`/`StretchBlt`, mostly from `WM_PAINT` (`InvalidateRect`, then
  `BeginPaint`/`EndPaint`). A hidden window therefore never presents. jgl also uses
  `CreatePalette`, `SelectPalette`, `RealizePalette`, `AnimatePalette`, `SetDIBColorTable`,
  and fonts via `CreateScalableFontResourceA`/`AddFontResourceA` (`LSANS.TTF` to
  `LSANS.fot`).
- OpenGL 1.1 (`wglCreateContext` on the DIB's DC; `glOrtho`, `glLineStipple`, `glLineWidth`,
  `glBlendFunc`, `glColor4f`, `glBegin`/`glVertex2i`/`glEnd`, `glFlush`) is used **only to
  draw lines** into the same 16-bit DIB that GDI draws into. Per C3X these are map/diplomacy
  lines.
- **Implementation implication:** a faithful backend is a 16-bit 555 software framebuffer,
  plus a tiny stippled/blended line rasteriser, uploaded to Vulkan per frame. No DirectDraw
  emulation is needed.

### 5.2 conquests.ini keys

**Developer-documented list** (Mike Breitkreutz, Firaxis, 2003):
<https://forums.civfanatics.com/threads/conquests-ini-settings.68520/>, also quoted in
<https://forums.civfanatics.com/threads/technical-support-faqs.118126/>. The key name is
**`Video Mode`, with a space**. Some forum copies write `VideoMode`, but the string in our exe
is `Video Mode`. [verified]

| Key | Values / meaning |
|---|---|
| `KeepRes` | 0/1. Use the desktop resolution instead of 1024x768. |
| `Video Mode` | 1024/1152/1280/1600/1792, giving 1024x768, 1152x864, 1280x1024 (5:4), 1600x1200 or 1792x1344. |
| `Refresh` | Monitor refresh rate, e.g. 70. A documented fix for a black screen after the intro. |
| `PlayIntro`, `QuickStart`, `NoSound`, `NoForceFeedback`, `NoAIPatrol`, `WindowsFileBox` | 0/1 |
| `Main Volume`, `Music Volume`, `Sound Volume` | 0-127. `SFX Volume` is a known bogus name. |
| `Voice Quality` | 0-7 |
| `ScrollSpeed` | 0-2 |
| `GridOn`, `MapZoom` | Last-game state |
| `Difficulty`, `Aggression`, `Top Menu`, `Faction0`..`Faction30` | Indices. Faction values: -1 none, 32 random. |
| `Preferences`, `Rules`, `CleanMap`, `Governor`, `Gov Prod Never`, `Gov Prod Often` | 32-bit flag strings |
| Victory-limit keys | `num cities to eliminate` ... `Turn Limit` |
| `Custom*` | Custom civ names |
| `World*`, `WorldSeed`, `BarbarianActivity` | Map generator settings |
| `Max Autosaves`, `Latest Save`, `Latest Scenario`, `Location`, `Net Name`, `Prefs Format` | |

**Other keys found in our exe:** `MainFontSize` (probably a Steam-build addition), `Yumbo`,
`ActualCiv`, `ActualWorld*`, `WorldSeedName` and `Seafaring`. sp00nznet reports that `Yumbo`
is compared against 907 and is "a developer switch, not yet explored". [verified strings;
semantics unknown]

**Resolution logic** (derived from the WinMain disassembly) [reported, sp00nznet; I have not
verified it]:

| `KeepRes` | `Video Mode` | Resolution |
|---|---|---|
| 0 or absent | (ignored) | 1024x768 |
| 1 | 1600 / 1280 / 1152 / other | 1600x1200 / 1280x1024 / 1152x864 / 1024x768 |
| 1 | absent or 0 | Desktop size, 1024x768 up to 8192x8192 |

In every case the map fills the screen, the UI sits in the corners, and full-screen art is
centred.

**PCGamingWiki** (<https://www.pcgamingwiki.com/wiki/Sid_Meier%27s_Civilization_III>):

- `KeepRes=1` gives borderless desktop resolution. With Windows display scaling other than
  100% the game crashes on launch.
- `KeepRes=1` plus `Video Mode=1152` gives a borderless window that must not be resized.
- The Steam build is less stable: crashes when clicking to skip the intro, during AI turns,
  and on the victory screen.
- Diplomacy-screen audio is lost after the Windows 10 "two channel" change (fixed with
  IndirectSound).
- The space-race screen freezes.

[reported]

### 5.3 Wine/Proton

- **WineHQ bug 41930**, "black terrain" (<https://bugs.winehq.org/show_bug.cgi?id=41930>):
  - Root cause: Wine rendered GL-to-DIB through OSMesa, which ignored the DIB's existing
    contents, so `glFlush` overwrote GDI's terrain with black.
  - It also used RGB565 where the game expects **RGB555**. Simultaneous GDI and OpenGL drawing
    into one DIB lost diplomacy-screen leader icons.
  - Closed WORKSFORME on 2026-01-14, because Wine dropped OSMesa (works on Wine 10.18).
  - Old workarounds: `KeepRes=1` plus removing libOSMesa, the C3X GDI+ line option, or
    Proton 5.0-10.

  [reported]
- WineHQ bug 33926: menu items covered by the KDE panel. A related report says disabling the
  intro also fixed overlapping panels. [reported]
- ProtonDB app 3910: tier "silver" from 97 reports (best "platinum"). Typical advice is
  `KeepRes=1` and `PlayIntro=0`. Users report crashes every 5-10 minutes on some setups, maybe
  compositor/Wayland related; edge scrolling does not work across multiple monitors; and
  C3X reportedly improves stability.
  (<https://www.protondb.com/app/3910>,
  <https://steamcommunity.com/app/3910/discussions/0/600765934005657125>) [reported]
- **Pitfalls for our own HLE** (from sp00nznet's Linux bring-up) [reported]:
  - The game keeps its folder path in fixed-size buffers. A path of ~150 characters loads but
    never draws.
  - It writes into its own folder: `bic__in_.tmp`, `bic__out.tmp`, `save0.tmp`, autosaves,
    `conquests.ini` and a regenerated `LSANS.fot`.
  - A file whose name starts with `Com...` must not be opened as a serial port.
  - `FindFirstFileA` should return files in NTFS order.
  - jgl keeps a window DC across the intro's mode switch.
  - jgl creates a DC per surface, and the game makes 37 font sizes in 8 styles: limits of 64
    DCs and 64 fonts were not enough.
  - `GetTextMetricsA` must be exact for text to match Windows.
  - `sound.dll`'s `PeekMessage(NULL)` loop must not steal the game window's messages.
  - A missing sound device must yield a silent device, not a failure.
  - The MP3 stream reads past the end of the file through `sound.dll`'s callback.
  - At exit, WinMain frees `jgl.dll` before static destructors touch jgl objects, so make
    `FreeLibrary` a no-op.
  - Main-menu items need two clicks (select, then activate), as in the original. This is not
    a bug.

## 6. Static recompilation and decompilation projects

### 6.1 Directly relevant

- **sp00nznet/civ3**: <https://github.com/sp00nznet/civ3> (MIT, created 2026-10-01).
  - Static recompilation of *our exact exe* (same SHA-1) to C, giving 15,929 functions and
    6.3M lines of C. The generated C is not in the repo; it is built from your own copy.
  - Windows host: a 32-bit process that lifts only the exe and loads the real DLLs.
  - Linux host: also lifts `jgl.dll` and `sound.dll` and runs on pcrecomp's `win32hle` (GDI,
    DirectSound, Bink-on-ffmpeg, Miles MP3 ASI on ffmpeg, over SDL2).
  - Claims: 100 scripted play-tests passing, and an original-versus-lifted state match over
    19 turns.
  - Very new, with 1 star. Its LICENSE text mentions "The Movies", copied from a sibling
    project. Read `docs/RECON.md`, `docs/host.md`, `docs/linux.md`, `docs/bringup.md` and
    `docs/testing.md` before designing our jgl/sound layers.
  - [reported, not built or run]
- **pcrecomp**: <https://github.com/sp00nznet/pcrecomp> (MIT, created 2026-02).
  - Toolkit behind the above: PE/NE/LE parsers, a `disasm32` function catalogue, vtable/RTTI
    recovery, x86-16/32/64 lifters with differential testers, and the `native32` and
    `win32hle` runtimes.
  - Used by the same author for The Movies, Gunman Chronicles, Red Alert 2, Civ1 and Civ2.
  - Young but prolific; quality unknown.
- **JTM-rootstorm/x86recomp**: <https://github.com/JTM-rootstorm/x86recomp> (MIT, created
  2026-10-12, ~76 commits).
  - A Zydis-based PE-to-C++ lifter with exact flags, a bit-exact 80-bit x87 on SoftFloat, and
    SSE.
  - HLE for Win32 on SDL3, Miles, Bink, DirectDraw 7/D3D7 and OpenGL 1.x on SDL_GPU/Vulkan,
    plus DirectSound 8.
  - Targets a **64-bit host**, which is the same design choice we face. Used by DS1-Rebuilt
    (Dungeon Siege, reportedly playable on Linux).
  - Days old. Its x87 approach is worth studying, since Civ3 is MSVC6 x87 code.
- **TGP482/XboxXBERecomp** (<https://github.com/TGP482/XboxXBERecomp>, MIT) and
  **sp00nznet/xboxrecomp** (<https://github.com/sp00nznet/xboxrecomp>, MIT): x86-32 static
  recompilers for original-Xbox XBEs. Their function discovery, jump-table recovery, x87
  handling and "every function overridable" hook design all transfer to PE. Both are active.
  XBERecomp was used for the Splinter Cell: Double Agent and BLACK ports; xboxrecomp was built
  against Burnout 3.

### 6.2 Decompilation tooling for MSVC x86 PE

- **reccmp**: <https://github.com/isledecomp/reccmp> (AGPL-3.0, active).
  - Annotation-driven matching (`// FUNCTION: MODULE 0xADDR`) of a recompiled MSVC x86 binary
    against the original via PDB.
  - Supports old MSVC (4.20) today; newer MSVC is "in progress".
  - Born from the LEGO Island decomp (<https://github.com/isledecomp/isle>, LGPL-3.0, mature).
  - Useful if we ever want matching decompilation of hot functions.
- **decomp.me** (<https://decomp.me>, <https://github.com/decompme/decomp.me>): has a
  "Windows (9x/NT)" platform with MSVC 4.0 to 8.0, **including MSVC 6.0/6.x**. Mature.
- **objdiff**: <https://github.com/encounter/objdiff> (Apache-2.0). Supports x86 COFF.
  Mature for console decomps; x86 support is newer.
- **ghidra-delinker-extension**: <https://github.com/boricj/ghidra-delinker-extension>
  (Apache-2.0). Exports relocatable COFF/ELF objects from a Ghidra program, enabling
  incremental relinking of x86 code. Mature and actively used.
- **Classic "hook and replace" decomps of MSVC PE games:**
  - OpenRCT2 (<https://github.com/OpenRCT2/OpenRCT2>, GPL-3.0): started by hooking
    `openrct2.dll` into the original exe, then fully replaced it. Very mature.
  - DevilutionX (<https://github.com/diasurgical/DevilutionX>): a Diablo decompilation ported
    to SDL. Very mature.
  - Both prove the Win32-to-SDL path, but they are hand decompilations, not recompilations.

### 6.3 Binary lifters (general purpose; less suited to whole-game recomp)

- **remill** (<https://github.com/lifting-bits/remill>, Apache-2.0): active, x86 to LLVM IR.
- **McSema** (<https://github.com/lifting-bits/mcsema>): archived 2022.
- **llvm-mctoll** (<https://github.com/microsoft/llvm-mctoll>): archived 2024; mainly x86-64
  and ARM.
- **RetDec** (<https://github.com/avast/retdec>, MIT): low activity.
- **rev.ng** (<https://github.com/revng/revng>, GPL-2.0): active; QEMU-based lifting to LLVM
  and C.
- All of these handle self-contained code well, but none give you the Win32/x87/SEH runtime
  you need. The game-specific recompilers above (N64Recomp
  <https://github.com/N64Recomp/N64Recomp>, XenonRecomp
  <https://github.com/hedge-dev/XenonRecomp>) are the proven model, though for MIPS/PPC.

### 6.4 Other Civ3 reimplementations (low relevance)

- **FreeC3** (<https://github.com/andrewimm/FreeC3>): a from-scratch remake, small and inactive.
- **steelwater/civ3-touch**: an Android prototype on FreeC3.
- **IndieCiv**: <https://github.com/jimmyh77/IndieCiv>.
- **tachigigas-sys/civ3-** (<https://github.com/tachigigas-sys/civ3->): a Japanese
  translation and bug-fix patch for the Steam exe (no licence). It may contain
  Steam-specific patch offsets.

## 7. Housekeeping

- `re/thirdparty/C3X` was cloned with `git clone --depth 1`.
- **`/re/thirdparty/` is not in `.gitignore`**, and `git check-ignore` confirms the clone is
  currently untracked rather than ignored. Add `/re/thirdparty/` to `.gitignore`, because the
  clone is 384 MB and has no licence.
- Scratch copies of the Antal1987, OpenCiv3, c3sat and sp00nznet files read for this report,
  and the Python DCL decompressor used to inspect the SAV and BIQ, were kept in the session
  scratchpad, not the repo.
