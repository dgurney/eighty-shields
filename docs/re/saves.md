# Saved games in Civ3Conquests.exe

How a `.SAV` file is written and read: its header, the records it is made
of, their order, and the game object, whose record comes second. What
`civ3/include/civ3/game/save.h`, `game.h` and `engine/dataio.h` declare is
listed here. Addresses are Steam's, then GOG's (`docs/re/gog.md`).
**[guess]** marks inference; everything else is read from the code of both
releases, and the offsets were checked in the decompressed benchmark save
(`saves/benchmark_civ3complete.SAV`; GOG's own saves have the same header and
record offsets) and in the running game of both with it loaded. Every
offset here is the same in both releases.

## Writing and reading

The functions are hand-written (`civ3/game/save.cpp`,
`civ3/include/civ3/game/save.h`, #157), all `native`, on the mapped file
(`civ3/engine/files.cpp`), the C runtime's streams and the DCL
(`civ3/dcl/dcl.cpp`). The play time and the GUID stay as the original
computes them, from GetTickCount and CoCreateGuid, as the saves hold them:
in deterministic mode the HLE's clock and seeded GUIDs make them the same
from run to run.

`save_game(path, compress, const GUID* guid)` (0x0059f1d0 / 0x00591bb0,
cdecl), with the wait cursor (LoadCursorA's IDC_WAIT) until it is done:

1. Gives the path ".SAV" (".", and the string 0x0074a89c / 0x0072d844 points
   to) where it has no '.'.
2. Adds the play time: `Game+0x270 += GetTickCount() - Game+0x4ec`, one less
   where the clock has not moved past `Game+0x4ec`, then `Game+0x4ec =
   GetTickCount()`.
3. Sets the format globals to the current one, 0x18.0x0a.
4. Adds up the file's size (`save_size`, 0x0059f450 / 0x00591e20): the
   header's 0x1e bytes (the magic's length and 0x1a), each object's record
   size (DataIO's vtable slot 4, or the object's own size method) in the
   order `serialize_game_data` writes them, and 0x100: the scenario, the
   game, CNSL (0x00a1b474 / 0x009f8c74), the 32 players, the map's world
   (map + 0x1f4, WRLD and the tiles), the units', cities' and colonies'
   lists, the 0x100, the 32 palaces (PALV, 0xb0 bytes apart up to the trade
   network at 0x00b950a8 / 0x00b72888), HIST (0x00b5b460 / 0x00b38c60),
   TUTR (0x00cbeca0 / 0x00c9c440), FAXX (0x00a69738 / 0x00a46f38), the
   replay (RPLS), the network game's queue (NETQ, at 0x216c in the network
   game's object, whose own record is PEER), the network game's object, and
   the airbases', victory locations' (0x00a755f0 / 0x00a52df0), radar
   towers' and outposts' lists. A list's objects are asked as far as its
   last, which each call can change.
5. Creates the file at that size and maps it (the mapped file's create,
   its view zeroed).
6. Writes the header: "CIV3", its NUL and 0x1a (0x005dcd40 / 0x005cdc70 in
   the original, which the hand-written one writes itself), the format, and
   `guid`, or a new one from CoCreateGuid; then the records
   (`serialize_game_data(view + 0x1e, 1)`). It returns 0x1e and what that
   wrote, or 0 where it wrote nothing or the file could not be made.
7. Closes the mapped file, and with `compress` implodes it (`compress_file`,
   below), through the temporary file of its frame.

`guid` is null on the usual paths: the autosave (`autosave`, below,
`save_game(temp_str, 0, 0)`, uncompressed) and the Save dialog's
`save_game_dialog` (0x005a0340 / 0x00592c50, below, compressed). 0x00471bd7 /
0x0046f152, a network game's, passes none too; 0x0047271b / 0x0046fc5b passes
one from its caller's structure, and 0x00490480 / 0x0048b7e0 sends
the game's GUID in the network message 0x6f **[guess: it identifies a
multiplayer game across reloads]**.

`load_game(path)` (0x0059f710 / 0x005920e0, cdecl), with the wait cursor:
decompresses the file to the temporary file (`decompress_file`; where
explode fails it keeps the path, so an uncompressed save loads too), opens
it as a mapped file along the search path, fades the menu's music out over
two seconds if it plays (0x00a747e0 / 0x00a51fe0, `docs/re/sound.md`),
stops the map's (0x005405a0 / 0x00535fb0), reads the header into the
globals below, clears the main screen's selected unit (0x004e4440 /
0x004dba70), clears 0x00a49098 / 0x00a26898 and sets 0x00a49099 /
0x00a26899 (the human player's turn, `docs/re/exe-os.md`), steps the message
log's progress (0x00564590 / 0x00558700, (1, 0)) and calls
`serialize_game_data(p, 0)`. After a load it sets `Game+0x4ec =
GetTickCount()` and the map's redraw, centres the main screen on its
selected unit (0x004e8390 / 0x004df9e0) or on its tile at `+0x4e98`
(0x004e80e0 / 0x004df700), sets the units' animations (0x0059d5b0 /
0x0058ff50) and starts the map's music of the screen player's era
(0x00540670 / 0x00536080). It returns 0, or 1 when the file cannot be
opened or mapped, 2 for a bad magic, 3 for a format it refuses and 4 for a
data error.

The original's loader copies the magic out of the view into a buffer of
0x100 bytes of its frame, with a string copy that goes as far as the view's
first NUL (0x005dcd20 / 0x005cdc50), and compares the copy: a file whose
first 0x100 bytes hold no NUL, which no saved game is, overruns the buffer
into the temporary file's name, which then names no file and is left
behind, and on towards the return address. The hand-written loader compares
the view's bytes in place; the tester's files have a NUL in their first
0x100 bytes (`tools/recomp/tests/saves.py`).

`save_present_with_guid(path, GUID*)` (0x005a01e0 / 0x00592b10) reads a
decompressed file's header with `fread`, and is true when it is "CIV3", the
0x1a, a major above 0x10 and a minor above 6, and the GUID: the only check of
the 0x1a. 0x00494610 / 0x00490400 calls it **[guess: a multiplayer
reload]**. Its locals are where the original's frame has them in both
releases, as a short file leaves their bytes as they were and the checks
read them.

`save_game_dialog()` (0x005a0340 / 0x00592c50), the game menu's Save Game
(and Ctrl+S, and a play-by-email game's end of turn), during the player's
turn (0x00a49098 / 0x00a26898) or in a play-by-email game (`Game+0x15c`):
the Save dialog (0x0059f9d0 / 0x00592380) gives a path, whose copy without
its extension it writes to conquests.ini as "Latest Save", then it saves
the game compressed; where that fails, the popup SAVEFAILED with the path,
its flags 0x4000 in a network game. The original's strrchr of the copy and
of the game's temporary string, whose results it drops, the hand-written one
leaves out.

### Compressing a file

The temporary file (constructor 0x006075d0 / 0x005f7800, which zeroes its
0x400 bytes) holds the name of the file that compress or decompress made;
its destructor (`temp_file_destruct`, 0x006075f0 / 0x005f7820) deletes the
file if it has a name and `_access` finds it. Of its 0x400 bytes only the
name is read: the hand-written save_game and load_game set its first byte,
not all of them.

`compress_file(path, out)` and `decompress_file(path, out)` (0x006072e0 /
0x005f7540 and 0x00607470 / 0x005f76c0, thiscall on the temporary file,
`ret 8`) open `path` with "rb" and then the first of save0.tmp to save4.tmp
("%s%d%s" of the strings 0x0074ce00 / 0x0072fdc4 and 0x0074ce04 / 0x0072fdc8
point to, with sprintf in a buffer of their frame) that opens with "wb",
whose name they copy into the temporary file. Without both files they close
what they opened and return 6, or the path. Then they allocate the DCL's
work buffer (0x8dd8 bytes for implode, 0x3134 for explode, with operator
new; without it they return as before, the files left open) and run implode
(binary, a 4 KiB dictionary) or explode, whose `param` is their streams and
a CRC-32 from -1 that nothing reads, close the files and free the buffer.
compress then deletes `out`, or `path` without one, and renames the
temporary file to it, and returns implode's result. decompress returns
`path` where explode fails; else it puts the temporary file in the place of
`out` and returns it, or returns the temporary file's name without one.
The work buffers are allocated and freed as the original does: the heap's
later blocks, and the stale heap memory that the saves hold, depend on it
(`docs/re/heap.md`), and the DCL's code keeps its state in them.

The DCL's callbacks (`dcl_read_file` 0x00607250 / 0x005f74b0 and
`dcl_write_file` 0x006072a0 / 0x005f7500, cdecl `(buffer, &size,
streams)`) fread or fwrite `*size` bytes, keep the count in their streams
argument's slot and, where there are some, run the CRC-32 (`crc32`,
`docs/re/dcl.md`) with it over the buffer into the streams' CRC; the read
gives the count, the write the CRC or 0. compress and decompress give
implode and explode their game entries, which reach them through the
dispatch table.

What runs compress: the game menu's Save Game and Ctrl+S
(`save_game_dialog`), a play-by-email game's save at the end of a turn,
which goes through the same function, and the multiplayer transfers
(0x00497c60, 0x00497db0 and 0x00497ee0 / 0x00493300 to 0x00493600:
MPSave.tmp, MPRules.tmp and MPScenario.tmp, which recompress what they
decompress). The golden master's sessions save only by autosaving,
uncompressed, as the Save dialog opens on the install's Saves folder, whose
listing would affect them; every session that loads a compressed save runs
decompress and explode, and the two uncompressed saves of `saves/` run
explode's failure. The compress path was checked by saving the benchmark
and the doomstacked save with Ctrl+S in each release's build with and
without hand-written code: the compressed files are the same bytes, and
the same to `tools/tests/savediff.py`; the tester's `overrides` suite runs
compress_file over the stdio world's files, with the DCL's work buffer in
its heap.

### Autosaves

`autosave()` (0x005a13f0 / 0x00593c30, cdecl) and `remove_autosaves()`
(0x005a1250 / 0x00593ac0, cdecl) are hand-written too (#158), `native`, on
the preferences (`civ3/game/prefs.cpp`), the C runtime's `remove` and
directory search and `save_game`. Both do nothing without the game's autosave
preference, bit 1 of `Game+0x20` (`Game::autosaves`).

An autosave is `saves\auto\Conquests <label> <date>.SAV`: the strings
0x0074a8a0 / 0x0072d848 and 0x0074a8a4 / 0x0072d84c point to, the text
label at 0x304 in Steam's labels' table and at 0x300 in GOG's ("Autosave"),
through the text buffer's check (0x0062b460 / 0x0060f6a0), a space, the
date's text, and "." and the string 0x0074a89c / 0x0072d844 points to. The
path is built in the game's temporary string (0x00ccdb88 / 0x00cab2d8),
which `save_game` and `remove` take: `Conquests Autosave 1350 AD.SAV` and
the like, in the folder that the start-up makes as `Saves\Auto\`
(`docs/re/exe-os.md`, 3.4).

`autosave` first reads "Max Autosaves" from conquests.ini (`prefs_read_int`,
5 by default). Where the game's turn (`Game+0x54`) less that is above 0, it
removes the autosave of that turn by its name: a DATE (0x70 bytes, DataIO's
constructor, the vtable 0x00686090 / 0x00668f74, the set-up 0x005ee960 /
0x005df250) at that turn (0x005ee7e0 / 0x005df100), whose text the
formatter (0x005ee9c0 / 0x005df2b0, `date_format(string, date)`) adds to
the path. Then it writes the game to the path of the current turn's date
(0x005eee00 / 0x005df5d0, `date_format_current(string)`), uncompressed and
with a new GUID. The rotation never looks at the folder. So with
autosaves of every turn the folder holds the last `Max Autosaves` of them,
but the first turn's: the turn of the autosave to remove is above 0, so
turn 0's autosave stays (the newgame session ends with six). An autosave
that a turn did not write (a game loaded from an earlier save, a session
that started later) is never removed, and one of another game with the
same date is. The date's DATE is guest memory where the original's frame
has it (0x7c below the entry esp), as its address goes to the date's
functions. The player's turn calls `autosave` at its start (0x004fe8c0 /
0x004f5550), but not on the turn a load sets up (0x00a49099 / 0x00a26899,
which `load_game` sets), and so does a network game's (0x004791b0 /
0x00476330).

`remove_autosaves`, at a new game's start (0x005ade30 / 0x005a0050, which
places the players, and 0x005afa50 / 0x005a1b20), removes every file of
the folder: it lists `saves\auto\*.*` (0x0074aa08 / 0x0072d9b0) with
`_findfirst` and `_findnext`, and removes each name the search gives in
the folder, then closes the search. It reads only the names of the
`_finddata_t`, so the file times, which the original converts to local time
(`docs/re/crt.md`, "Time"), change nothing; and every name is removed, so
the order the search gives them in (FindFirstFileA's, the platform's
listing in upper-case order, `platform/file.h`) changes only the order of
the removes. The platform lists the folder when the search starts, so a
remove during it skips nothing; the listing's "." and ".." are removed too,
which fails as for any directory. It stays on the C runtime's search rather than the platform's listing, so that errno and
the `_finddata_t` are the original's; the pattern and the find data are
where the original's frame has them (0x104 and 0x21c below the entry esp).

The golden master's sessions run both: every session autosaves, the
government session's turns, more than five, remove its first ones, the rotation
session's overlay starts with the autosaves of the five turns up to its
save's (1325 to 1345 AD), of which its turn removes the oldest, and the
newgame session's starts with them too, which the new game removes
(`tools/tests/golden.sh`). In the tester, the paths are short strings of
the states' own, with files of the stdio world at them
(`tools/recomp/tests/autosaves.py`), and the date's formatters are stubs.

## The header

| File offset | Size | Field | What |
|---|---|---|---|
| 0x00 | 5 | `magic` | "CIV3" and its NUL. Steam compares with `strcmp`, GOG with `repe cmpsb` of 5 bytes; else 2 |
| 0x05 | 1 | `end_of_text` | 0x1a; `load_game` skips it unchecked |
| 0x06 | 4 | `major` | 0x18 as written; below 0x0e is refused (3) |
| 0x0a | 4 | `minor` | 0x0a; only from major 0x11 on (else 0), and 1 is refused |
| 0x0e | 16 | `guid` | only from minor 7 on (else the loader takes a new one from CoCreateGuid) |
| 0x1e | | | the records |

Before major 0x11 there is no minor, and before minor 7 no GUID: the fields
after them are 4 and 16 bytes earlier. The writer writes the magic and the
0x1a with 0x005dcd40 / 0x005cdc70, which returns 6, and the loader skips the
magic with 0x005dcd20 / 0x005cdc50 (its length and 2).

There is no header structure in memory: the loader keeps the fields in
globals, which are next to each other **[guess: one structure]**:

| Global | Steam | GOG | Type |
|---|---|---|---|
| `save_guid` | 0x00a553b8 | 0x00a32bb4 | GUID |
| `save_major` | 0x00a553c8 | 0x00a32bc4 | int32 |
| `save_minor` | 0x00a553cc | 0x00a32bc8 | int32 |

## Records

Every object of a saved game, and the scenario, derives from one base class,
which the game's error messages call DataIO ("DataIO Error"). It is
hand-written (`civ3/engine/dataio.cpp`, `civ3/include/civ3/engine/dataio.h`).
The code is the same instructions in both releases.

### The object

| Field | Offset | Type | What |
|---|---|---|---|
| `vtable` | 0x00 | ptr | 0x00686064 / 0x00668f48 in the base; below |
| `last_error` | 0x04 | int32 | `fail` sets it before its message box; the constructor leaves it |
| `fourcc` | 0x08 | uint32 | the records' FOURCC, the first character in the low byte |
| `size` | 0x0c | int32 | the bytes of the block the object works on |
| `reserved` | 0x10 | int32 | zeroed by the constructor; no function of the base uses it |
| `block_begin` | 0x14 | ptr | the block's first field |
| `block_end` | 0x18 | ptr | its last field (not past it); nothing of the base reads it |

0x1c bytes: the derived classes' fields start there (the GAME's record at
`+0x1c`), and the inlined copy constructors that some derived classes have
(Steam 0x004b2700) copy the base's 0x04 to 0x18 and set its vtable.

The object works on one block of its fields at a time. `set_block(begin,
last, last_size)` sets `block_begin = begin`, `block_end = last` and `size =
last - begin + last_size`, and returns 0; with an argument 0, or `begin`
above `last` compared signed, it returns 1 and changes nothing. A derived
class with several blocks (the GAME, the PLGI, most others) sets each in turn
and writes or reads each as a record of its own, all under its one FOURCC,
adding up what each returns to step through the file, so one object can be
several records in a row (the GAME's "GAME", PLGI, the dates).

### A record

A record is `uint32 fourcc, int32 size, size bytes`: the object's FOURCC,
the block's size and the block's bytes as they are in memory. There is no
alignment or padding between records.

- `write(bytes)` writes the record at `bytes` and returns `size + 8`, or 0
  (writing nothing) when `size` is below 1 or `block_begin` is null. It
  reads `fourcc`, `size`, then `size` again and `block_begin` after each
  write before it, and `size` once more after the copy for its result.
- `read(bytes)` returns 0 when `size` is below 1 or `block_begin` is null.
  Otherwise it compares the record's FOURCC with the object's; another one
  sends "Fourcc mismatch in readData\n" to OutputDebugStringA, calls
  `fail(0, 3)` and returns 0, so the caller reads its next block at the same
  place. On a match it copies `min(the record's size, size)` bytes (compared
  signed) into the block and returns the record's size plus 8, so a record
  of another length (another format) still loads, and the caller steps over
  all of it. A shorter record leaves the rest of the block as it was; a
  negative size in the file is a copy of nearly 4 GiB, which faults.

Both copy with `rep movsd` and then `rep movsb` for the remainder: forwards,
so a block above an overlapping record would read what the copy wrote.

`fail(has_code, code)` (thiscall, `ret 8`) takes `code` as the error (2,
past the end, when it is 0), or 4, a system error, when `has_code` is 0;
formats "DataIO operation past End of File: %s", "Out of sync: %s" for 3 or
"System Error: %s" for any other code with the FOURCC as a string (in its
frame, with a NUL after it) into a 0x100-byte buffer of its frame with
`sprintf`; sets `last_error`; and shows the text in a message box captioned
"DataIO Error" (MB_OK, no owner). It returns MessageBoxA's result. Its only
callers are `read` and the DATE's old-format read (0x005eeff0 /
0x005df7a0), both on a FOURCC mismatch and both with `(0, 3)`: so the error
they set is 4, and the box says "System Error", not "Out of sync". Nothing
calls it with an error that names an end of file.

The constructor (thiscall, returns `this`) sets the vtable, zeroes `size`,
0x10, `block_begin` and `block_end`, and sets `fourcc` to
`mmioStringToFOURCCA("xxxx", MMIO_TOUPPER)`, "XXXX"; the derived classes'
constructors then set their own. The destructor only puts the base's vtable
back (the scalar deleting destructor, 0x004b27d0 / 0x004ab880, calls it and
then `operator delete` when bit 0 of its argument is set).

### The vtable

Each slot is a thiscall method that returns the bytes it wrote or read, and
0 when it failed:

| Slot | Offset | Method | Base's |
|---|---|---|---|
| 0 | 0x00 | scalar deleting destructor (flags) | 0x004b27d0 / 0x004ab880 |
| 1 | 0x04 | `serialize(write, bytes)`: `write(bytes)` if the low byte of `write` is not 0, else `read(bytes)`, through slots 2 and 3; `ret 8` | 0x00506460 / 0x004fcab0 |
| 2 | 0x08 | `write(bytes)`, `ret 4` | 0x00506520 / 0x004fcb60 |
| 3 | 0x0c | `read(bytes)`, `ret 4` | 0x00506570 / 0x004fcbb0 |
| 4 | 0x10 | the bytes of the object's records, which `save_game` adds up for the file's size | pure: 0x00668c07 / 0x0064a3e7, `_purecall` |

42 vtables of Steam's besides the base's have its `serialize` in slot 1
(the derived classes found by it). 16 keep its `write` and `read` and have
one block, and they and one more (0x00683b70, with a `read` of its own) have
in slot 4 a one-`jmp` function (0x005eb880, in one 0x004f47e0) to
`record_size` (`size + 8`, 0x005064d0 / 0x004fcb10, 47 direct callers); the
others write and read several blocks or more than blocks (the arrays and
nested records of the GAME), calling the base's `set_block`, `write`, `read`
and `record_size` directly. Some have more slots past 4, as the DATE's
old-format read in slot 5. `size` (0x005064c0 / 0x005eaa90, 11 direct
callers) returns `size`; the linker shares its code with a method of another
class, whose two vtables hold it.

### Writing a save, and reading it

`save_game` asks each object for slot 4, maps a file of the sum, then
`serialize_game_data(view + 0x1e, 1)` calls each object's `serialize(1, p)`
and steps `p` by what it returns; a load is the same with 0. `serialize`
dispatches to the derived class's `write` or `read`, which set their blocks
and call the base's for each. So every record of a saved game is written by
the base's `write` and read by its `read`, which the golden master's
benchmark load runs for each record.

`serialize_game_data(p, write)` (0x0059d690 / 0x00590030, cdecl) writes or
reads the records in this order:

| | When | Object (Steam / GOG) | FOURCC |
|---|---|---|---|
| 1 | major 8 on | the scenario, 0x009e5d08 / 0x009c3508 (`docs/re/bic.md`), then its BIQ data | "BIC " |
| 2 | always | the game, 0x00a74e50 / 0x00a52658; on write, first `Game+0x1c = rand() % 1024` | "GAME" |
| 3 | always | 0x00a1b474 / 0x009f8c74 | "CNSL" |
| 4 | minor 9 on | the map's world, 0x009e9d60 / 0x009c7560 (map + 0x1f4) | "WRLD" |
| 5 | always | 32 players at 0x00a75698 / 0x00a52e98, 0x20e4 bytes apart (`docs/re/players.md`, with the record's blocks); a negative `player+0x18c` is added to `Game+0x34` as its absolute value and cleared ("Fixing corrupt saved game") | "LEAD" |
| 6 | before minor 9 | the map | |
| 7 | | the units (`Game+0x34` of them, `new 0x404`, `docs/re/units.md`), cities (+0x38, `new 0x544`, `docs/re/cities.md`), colonies (+0x3c), airbases (+0x148), victory locations (+0x14c), radar towers (+0x150) and outposts (+0x154) | UNIT, CITY, CLNY, AIBS, VLOC, RADT, OUTP |

In the benchmark save, "BIC " is at 0x1e with 0x20c bytes, then 0x2089 bytes
of BIQ data (the scenario's `biq_size`, 8329), and "GAME" at 0x22bb.

## The game object

A static object (0x00a74e50 / 0x00a52658), constructed in place by its
static initialiser (0x005423c0 / 0x00537d90), which registers its destructor
with `atexit`. Its record is "GAME". The write functions are the same
instructions in both releases; the constructor, read and size differ in
scheduling, registers and addresses.

| | Steam | GOG |
|---|---|---|
| vtable, and its base's | 0x00689c10, 0x00689bf4 | 0x0066cb20, 0x0066cb04 |
| constructor, base constructor, destructor | 0x00543e60, 0x005425c0, 0x00543e80 | 0x00539840, 0x00537f90, 0x00539860 |
| write, read (thiscall, `ret 4`), size | 0x00543350, 0x00542f80, 0x00543510 | 0x00538d30, 0x00538960, 0x00538ef0 |
| the arrays' allocators | 0x00542de0, 0x00542e80, 0x00542ea0, 0x00542f40, 0x00543660 | 0x005387c0, 0x00538860, 0x00538880, 0x00538920, 0x00539040 |

Most likely 0x518 bytes: the constructor writes nothing past 0x514 (a byte),
the destructor nothing past 0x4fc, and no method that gets it uses a larger
displacement. The globals after it are separate objects, at other distances
in the two releases (the unit list at Steam `Game+0x830`, GOG `Game+0x828`,
and the players at `+0x848` and `+0x840`). The layout declares all of it
(`civ3/include/civ3/game/game.h`), what is not known as `unknown_` fields;
the names that only C3X gives (`docs/research/community-re.md`) are below.

| Field | Offset | Type | What |
|---|---|---|---|
| `io` | 0x000 | DataIO | "GAME"; its record is `set_block(+0x1c, +0x368, 4)`, 0x350 bytes (major 0x15 on; before, `(+0x1c, +0x339, 1)`, and before 0x12 a short record is padded with zeros) |
| `save_nonce` | 0x01c | int32 | `rand() % 1024`, set as each save starts and by nothing else; 299 in the benchmark |
| `flags` | 0x024 | uint32 | bit 8: loading keeps the saved `random` state, where otherwise the generator is seeded from `timeGetTime()` (`docs/re/rand.md`); from the new-game setup's rules (0x00a75374) at a new game (0x0055923e) |
| `unit_count` | 0x034 | int32 | the UNIT records ("Reading %d units"; 1107 in the benchmark) |
| `city_count` | 0x038 | int32 | the CITY records (280) |
| `colony_count` | 0x03c | int32 | the CLNY records |
| `random` | 0x05c | Random | the game's random number generator, a dword of state (`docs/re/rand.md`, `civ3/include/civ3/game/random.h`), in the record; 0 from the constructor |
| `preferences`, `debug_bits`, `difficulty` | 0x020, 0x028, 0x02c | uint32, uint32, int32 | C3X's names; 0x02c from the new-game setup's difficulty (0x00a75370) at a new game, and the setup's preferences or'ed into 0x020 as the setup is read (`docs/re/exe-os.md`, 4) |
| `turn` | 0x054 | int32 | the turn, from 0 (C3X's `p_current_turn_no`) |
| `human_players` | 0x064 | uint32 | a bit per player whom a person plays: 2 (Persia) in the benchmark, in both releases. The enemy scan (`docs/re/players.md`) limits such a player to the tiles it has explored and what it sees on them |
| `player_bits` | 0x068 | uint32 | a bit per player in the game (C3X) |
| `continent_count` | 0x140 | int32 | the length of the int32 array at 0x4f0 (26 in the benchmark, as many as its CONT records **[guess: per continent]**) |
| `airbase_count`, `victory_location_count`, `radar_tower_count`, `outpost_count` | 0x148 to 0x154 | int32 | the AIBS, VLOC, RADT and OUTP records; the read zeroes 0x148 and 0x14c first |
| `is_pbem` | 0x15c | uint8 | a play-by-email game (C3X) |
| `turn_limit` | 0x26c | int32 | 540 from the constructor (C3X) |
| `play_time` | 0x270 | uint32 | the game's play time in ms, added to as each save starts |
| `is_offline_mp` | 0x339 | uint8 | a hotseat game (C3X) |
| `record_version` | 0x33c | int32 | the GAME record's format: 5 as written, zeroed before a read. Its dates are from 2 on, PLGI from 3, `+0x36c` from 4 and `+0x4e8` from 5 |
| `date` | 0x370 | Date | a DATE record |
| `ticks_at_save` | 0x4ec | uint32 | `GetTickCount()` at the last load or save; not saved |
| `end_kind` | 0x048 | int32 | the kind of the game's end, -1 before it: 0 to 8, `docs/re/players.md`, "What ends a game" (6 for retiring, 1 for the person's player destroyed, "A player's end") |
| `winner` | 0x04c | int32 | the index of the player who won, which the end compares with the screen player's (`docs/re/exe-os.md`, 3.9): the victory check's, `docs/re/players.md`, "The victory check"; a player's end sets it to its killer, or the best score's |
| `un_countdown` | 0x050 | int32 | the turns to the United Nations' next election: the check sets it to 10 at an election and counts it down each turn while a player has the wonder (once a turn in a network game, `un_last_turn`); 0 at a new game |
| `time_limit` | 0x264 | uint32 | a network game's time limit, in ms of the network object's clock (`mp_object+0x24`), 0 for none, which ends the game as the turn limit does; 0 from the constructor |
| `victory_point_limit` | 0x268 | int32 | the victory points that win, 50000 from the constructor, the new-game setup's at a new game (a save with it lowered to 1, `saves/huns_victory_point_limit.SAV`, wins on victory points at the next turn) |
| `un_owner` | 0x274 | int32 | the player whose United Nations called the last election; -1 from the constructor |
| `un_voted` | 0x278 | uint8[32] | per player: a person has voted in the election, which the hotseat vote asks once of each |
| `un_votes` | 0x298 | int32[32] | per player: a person's vote, the candidate's index or 0 to abstain (the AIs' are the check's own) |
| `un_candidates` | 0x318 | uint8[32] | per player: a candidate of the election, which the check sets and nothing in it or the hotseat vote clears |
| `un_accepted` | 0x338 | uint8 | the owner called the election (an AI's acceptance, a person's answer) |
| `races` | 0x06c | uint32 | a bit per RACE record of a player in the game, which a player's end clears and a new start sets |

Declared but not known: 0x030, 0x040 to 0x047, 0x058, 0x060, 0x070 to
0x13f, 0x144, 0x158, 0x15d to 0x263; eleven int32 at 0x340 to 0x368, the new-game setup's victory conditions
at a new game, in its order (1, 20000, 100000, 66, 66, 10, 10, 5, 100, 25 and 1000
from the constructor, the keys' defaults: `docs/re/exe-os.md`, 4); 0x36c; the PLGI record at
0x3e0 (`Plague`, 0x108 bytes: dwords at 0x1c, 0x20 and 0x24, and dates
at 0x28 and 0x98; vtable 0x00689be0 / 0x0066caf0); 0x4e8 (2 from the
constructor); the arrays at 0x4f0 to 0x510 (per continent, tech,
improvement and unit type) and a byte at 0x514 (1).

The GAME record in a file, from the benchmark (record version 5):

| File offset | Bytes | What |
|---|---|---|
| 0x22bb | 8 | "GAME", 0x350 |
| 0x22c3 | 0x350 | `Game+0x1c` to `+0x36b`: `random` is at 0x2303 |
| 0x2613 | | the arrays: int32[`+0x140`] from `+0x4f0`, int32[techs] `+0x4f4`, int32[improvements] `+0x4f8`, uint8[improvements] `+0x4fc`, int32[improvements] `+0x500` and `+0x504`, int32[unit types] `+0x508` and `+0x50c`, int32[techs] `+0x510`, by the scenario's counts (0x8b4, 0x878, 0x8a8; before major 0x11 the unit types are 0x874's for a BIQ version of 3.0 or more, `major + minor * 0.01f` as the x87 has it, and 0x8a8's below) |
| 0x31b2 | 0x5c | DATE (`+0x370`); a record of version 1 is read with the vtable's slot 5 |
| 0x320e, 0x321a | 0xc, 0x10 | PLGI: 4 bytes from `PLGI+0x1c`, then 8 from `+0x20` |
| 0x322a, 0x3286 | 0x5c each | DATE (`+0x408`, `+0x478`) |
| 0x32e2, 0x32e6 | 4 each | `+0x36c`, `+0x4e8` |
| 0x32ea | | "CNSL" |

The writer skips an array whose pointer is null; the reader always reads its
count's elements, which it allocates first.

### Dates

A DATE record is 0x70 bytes (vtable 0x00686090 / 0x00668f74; write
0x005ef050 / 0x005df800, read 0x005ef080 / 0x005df830, size 0x005eefd0 /
0x005df780, the old format's read 0x005eeff0 / 0x005df7a0; set up by
0x005ee960 / 0x005df250). Its record is 0x1c to 0x6f. It starts with the
date as text, 0x40 bytes at 0x1c, which the set-up makes empty (it writes
only the terminator) and the formatter (0x005ee9c0) writes with `sprintf`
and reads as a string, so nothing reads past its terminator. Its year is at
0x68 (`civ3::Date::year`, -4000 for 4000 BC), which the set-up writes
(0x005ee9b6) and a city's CTPG takes (`docs/re/cities.md`); its other
fields (0x5c, 0x60 and 0x64, which the set-up writes too) are not declared
yet. `recomp.match` pairs
Steam's read with GOG 0x004ac4b0, but GOG's vtable has 0x005df830.

The benchmark's DATE at `Game+0x370` holds what look like a code address
(0x00683b18) and a stack address (0x0019d4ac) after its empty text: the
GAME's date is copied from a stack temporary that nothing sets in full
(`docs/re/stack.md`, "What the reads change"), one source of the
differences between the releases' saved games ("What varies"). Nothing reads
those bytes, in the game or in a save loaded again (`docs/re/stack.md`,
"Loading the date's bytes", #131).

## What varies

`tools/tests/golden.sh` keeps the autosave that each of its sessions ends
with, which the game writes uncompressed at the start of the player's turn
(`Saves\Auto\Conquests Autosave <date>.SAV`), so its bytes are the records'.
In deterministic mode two runs of a build write identical saves, and so do
builds with and without the hand-written functions, in both releases and both
sessions: what would vary from run to run comes from the deterministic clock
(the play time), the HLE's seeded `CoCreateGuid` (the header's GUID) and the
C runtime's `rand` (`save_nonce`).

The releases' saves differ, in memory that the game saves without having set
it. In both sessions every differing byte is in one of four places
(`tools/tests/savediff.py` finds them):

| Record (size) | Bytes of its data | Records that differ (benchmark / doomstacked) | What |
|---|---|---|---|
| UNIT (0x1d8) | 0x3e to 0x1cf, in pieces | 11 of 1112 / 13 of 557 | stale heap memory: in Steam 0xff fill and the dword 0x0068e934 (in its image) every 0x20 bytes, in GOG addresses in its image and heap and text from the game's files from units made during the session, whose constructors write none of the game's fields (`docs/re/units.md`) |
| CTZN (0x12c) | 0x03 to 0x107 | 7 of 2415 / 5 of 971 | the same kinds of stale memory |
| RPLE (0x0a) | 0x08 and 0x09, and in a few 0x07 | 353 of 7910 / 162 of 3417 | two bytes that change by a fixed step from one differing record to the next (GOG adds 0x3e0, Steam mostly subtracts 0x330) **[guess: the low half of an address]** |
| DATE (0x54) | 0x01 to 0x3f, in pieces | the GAME's (`Game+0x370`) | addresses in each release's image (Steam 0x00683b18, GOG 0x00666ac0) and of the guest's stacks or heaps **[likely: a date copied from a stack temporary with fields nothing set]** |

A GOG session that visits the multiplayer lobby before a new game adds two
more: in the TILE records `unknown_21` and the padding at 0xce
(`docs/re/map.md`), which nothing sets, hold what the GameSpy SDK's
allocations left in the heap in the build that still runs it
(`docs/re/multiplayer.md`, "LAN games and GameSpy").

The heap audit's poison (`docs/re/heap.md`, "The saves") gives every byte
that the game saves from heap memory it never set, over the golden master's
and the stack audit's sessions in both releases: the four places above, the
RPLE records' 0x07 to 0x09 among them (so the guess holds), and in the
sessions that found cities and play turns of a new game parts of the CITY,
CTPG and TILE records too (the lobby's TILE bytes among them).
`tools/tests/savediff.py --unset` leaves them all out, by record and size,
and `golden.sh` hashes the saves without them with `GOLDEN_UNSET=ignore`.
A date's unset bytes can come from the stack too (`docs/re/stack.md`, "What
the reads change").

So a hand-written function that leaves the heap or the stack otherwise than
the original can change a save without changing the game: a difference
confined to these places is that, one elsewhere is the game's state. Other
sessions may show more such places.

## The replay log

The replay that the end of the game shows is a log the game keeps all
along (`civ3/include/civ3/game/replay.h`, `civ3/game/replay.cpp`, #230,
`native`, the same in both releases): a static object (Steam 0x00caada8,
GOG 0x00c88588), the RPLS record, holding a `std::list` of turns (RPLT,
`new 0x34`), each a `std::list` of entries (RPLE, `new 0x28`). The lists
are MSVC 6's: a head node without a value (`new 0xc`: next, prev, value),
linked to itself when the list is empty, the items in the nodes before it,
which the saved game's reader and the replay's screen (0x00599be0,
0x00598f60) walk.

| Function | Steam / GOG | What |
|---|---|---|
| `replay::construct()` | 0x00598710 / 0x0058b110 | the DataIO, the list, a first turn of turn 0 and the FOURCC RPLS; the log's byte at 0x1c and its first turn's at 0x24 are a byte of the frame that nothing set |
| `replay::destruct()` | 0x00598850 / 0x0058b240 | the clear (0x005988f0 / 0x0058b2e0, recompiled: each turn's entries and the turn deleted through their vtables, the nodes freed, and a first turn added again, Steam's 0x005985f0), then the list's nodes and head freed, which leaves that turn allocated |
| `replay::add(kind, player, x, y, text, other)` | 0x00598bf0 / 0x0058b5d0 | a turn for each turn from the last turn's to `Game::turn` (its turn the last's plus one and so on, `unknown_20` 1), then the entry in the last turn (a copy of `text` where it is not null), whose `unknown_20` is then 0 |
| RPLS write, read, size | 0x005989b0, 0x00598a10, 0x00598ba0 / 0x0058b3a0, 0x0058b400, 0x0058b580 | the FOURCC and the count of turns, 8 bytes, then the turns' records. The read fails (0) for another FOURCC, clears the log (which adds a first turn), then adds and reads each turn, the count up before the read's result is tested; a read or nested write or size not above 0 fails all |
| RPLT write, read, size | 0x005983b0, 0x00598430, 0x00598590 / 0x0058ade0, 0x0058ae50, 0x0058afa0 | the block `turn` and `unknown_20` (`set_block(0x1c, 0x20, 1)`), the count of entries, then the entries; the read appends to the entries the turn has |
| RPLE write, read, size | 0x00598230, 0x005982c0, 0x00598360 / 0x0058aca0, 0x0058ad10, 0x0058ad90 | the block from `kind` to `other`'s dword (`set_block(0x1c, 0x22, 4)`), then the text and its NUL, or a NUL alone where there is none. The read copies a text that is not empty (`new`), and leaves the entry's text as the block's read left it where it is empty |

The GOG partners of the records' functions are the slots of GOG's vtables
(RPLS 0x0066e808, RPLT 0x0066e7f4, RPLE 0x0066e7e0; Steam 0x0068b8e0,
0x0068b8cc, 0x0068b8b8: the scalar deleting destructor, DataIO's
`serialize`, then write, read and size), which `recomp.match` swaps for
RPLE's and RPLT's writes.

The kinds of entry, as `replay_add`'s callers give them (`Replay::Kind`):
0 and 1 a city founded (0 where the map's `unknown_210` is set), 2 a city
razed, 3 one razed by its owner, 4 a city taken, 5 a wonder built, 6 a
tile's territory (`other` its old owner), 7 a king killed, 8 and 10 a
flag, 0xb a victory location taken and 0xc lost, 0xd a great leader or
tech, 0xe a golden age, 0xf a scenario's placement. `player` is whom it
happened to; most callers pass a city's name or none as the text.

An entry's block ends with the dword at 0x22, so its record holds the
padding at 0x23 and the low half of the text's address (the record's 0x07
to 0x09, "What varies"). Nothing reads them: a read puts them in the
padding and the text's low half, whose high half the constructor cleared,
and replaces the text with its copy wherever the save has a text but an
empty one; an entry without a text has 0 there, so the half read is 0.
Only an entry whose text is an empty string would come back with the low
half of an address as its text; no caller passes one. `savediff.py
--unset` leaves the three bytes out, and every session saves and loads the
log.

## Functions

`save_game`, `save_size`, `load_game`, `save_present_with_guid`,
`save_game_dialog`, `compress_file`, `decompress_file`,
`temp_file_destruct`, the DCL's callbacks, `autosave` and
`remove_autosaves` are hand-written
(`civ3/game/save.cpp`); `serialize_game_data` and the records' functions
are recompiled, but for DataIO's (#76).

| What | Steam | GOG | Convention |
|---|---|---|---|
| `save_game`, `save_size`, `load_game`, `serialize_game_data` | 0x0059f1d0, 0x0059f450, 0x0059f710, 0x0059d690 | 0x00591bb0, 0x00591e20, 0x005920e0, 0x00590030 | cdecl |
| `save_present_with_guid` | 0x005a01e0 | 0x00592b10 | cdecl |
| `save_game_dialog`, the Save dialog's saver ("Latest Save") | 0x005a0340 | 0x00592c50 | cdecl |
| `autosave`, `remove_autosaves` | 0x005a13f0, 0x005a1250 | 0x00593c30, 0x00593ac0 | cdecl |
| a date's formatter, the current turn's | 0x005ee9c0, 0x005eee00 | 0x005df2b0, 0x005df5d0 | cdecl |
| the magic's writer, skipper | 0x005dcd40, 0x005dcd20 | 0x005cdc70, 0x005cdc50 | cdecl |
| `compress_file`, `decompress_file` | 0x006072e0, 0x00607470 | 0x005f7540, 0x005f76c0 | thiscall, `ret 8` |
| the temporary file: constructor, `temp_file_destruct` | 0x006075d0, 0x006075f0 | 0x005f7800, 0x005f7820 | thiscall |
| the DCL's callbacks: `dcl_read_file`, `dcl_write_file` | 0x00607250, 0x006072a0 | 0x005f74b0, 0x005f7500 | cdecl |
| implode, explode (`docs/re/dcl.md`) | 0x00667270, 0x00667d50 | 0x00648920, 0x00649400 | cdecl |
| mapped file: constructor, destructor, close, create (`ret 0xc`), open (`ret 8`) | 0x0064dd70, 0x0064ddf0, 0x0064e0b0, 0x0064df40, 0x0064de20 | 0x0062ae90, 0x0062aed0, 0x0062b0c0, 0x0062afa0, 0x0062aee0 | thiscall |
| DataIO: constructor, destructor, `set_block`, `write`, `read`, `fail`, `serialize` | 0x005064e0, 0x00506510, 0x00506480, 0x00506520, 0x00506570, 0x005065d0, 0x00506460 | 0x004fcb20, 0x004fcb50, 0x004fcad0, 0x004fcb60, 0x004fcbb0, 0x004fcc10, 0x004fcab0 | thiscall |
| DataIO: `record_size`, `size` | 0x005064d0, 0x005064c0 | 0x004fcb10, 0x005eaa90 | thiscall |
| PLGI: write, read, size | 0x00542500, 0x00542490, 0x00542570 | 0x00537ed0, 0x00537e60, 0x00537f40 | thiscall |

A mapped file is `vtable` (0x0068f848 / 0x006724ac), the view, the file
handle (-1 when closed), the mapping and the size, at 0x00 to 0x10.

## Open questions

- The fields not declared, above, and what CNSL's object is.
- Whether the game ends at 0x518. The new-game setup after it (Steam
  0x00a75368, `Game+0x518`), which the code reaches only by its fields'
  addresses, is an object of its own (`docs/re/exe-os.md`, 4).
- Which of a DATE record's bytes nothing sets, which code copies the GAME's
  date with them.
- "Handling compatible save version 7" looks unreachable, as `load_game`
  refuses majors below 0x0e.
