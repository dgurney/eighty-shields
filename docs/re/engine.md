# The engine in Civ3Conquests.exe

Firaxis's engine ("jackal", linked after the game code), as far as `civ3/`
hand-writes it: the memory helpers (`civ3/engine/memory.cpp`), the FLC
decoder (`civ3/engine/flc.cpp`), the files (`civ3/engine/files.cpp`), the
PCX decoders (`civ3/engine/pcx.cpp`) and the surface with its PCX reader
(`civ3/engine/surface.cpp`), with their structures in
`civ3/include/civ3/engine/`. Addresses are Steam's, then GOG's
(`docs/re/gog.md`). **[guess]** marks inference; everything else is read
from the code of both releases. Steam's engine is compiled without
optimisation, each function in a frame of its own; GOG's compiler inlined
the small ones into their callers.

## Memory

The memory arena, `operator new(size, arena)` and the small wrappers of the
C runtime's allocator and string functions around them, as far as
`civ3/engine/memory.cpp` hand-writes them and
`civ3/include/civ3/engine/arena.h` declares the arena. GOG's compiler
inlined the wrappers into their callers, so GOG has only the arena's
allocation and operator new of this table.

### The functions

| Function (`civ3/engine/memory.cpp`) | Steam | GOG | Convention |
|---|---|---|---|
| `arena_alloc(size)`: the arena's next `size` bytes (below) | 0x00607970 | 0x005f7920 | thiscall, `ret 4` |
| `arena_new(size, arena)`: `operator new(size, arena)` (below) | 0x00607660 | 0x00601810 | cdecl |
| `heap_alloc(size)`: `malloc(size)` | 0x006076e0 | inlined | cdecl |
| `heap_realloc(block, size)`: `realloc(block, size)`; the arena, its one caller, pushes a third argument, 0, which it ignores | 0x00607ae0 | inlined | cdecl |
| `heap_free(block)`: `free(block)` unless it is null; returns 0 | 0x00607700 | inlined | cdecl |
| `string_clear(s)`: `*s = 0`; returns s | 0x00607b20 | inlined | cdecl |
| `string_append(s, more)`: `strcat(s, more)` | 0x00607b70 | inlined | cdecl |

The pairs were checked by hand: `recomp.match` pairs both of GOG's
functions (as "changed", the code is optimised), but its GOG partners of
`string_clear` (0x0062c700, a search for a byte between two bounds) and
`string_append` (0x0061b0c0, a method of an object of 0x2188 bytes or more)
are other functions.

Other functions of the same family stay recompiled:

| Function | Steam | GOG |
|---|---|---|
| `operator delete(block)` of the classes that take an arena: frees the block unless `object_arena` is set, then clears it | 0x00607730 | not paired |
| The arena's constructor: its vtable (0x0068da2c) and the reset | 0x00607820 | not paired |
| Its reset: flags, buffer, next, size and free bytes 0 | 0x006077d0 | not paired |
| `arena_create(size)`: a buffer of `size` bytes from `heap_alloc`, the old one freed first; returns whether it failed | 0x00607900 | not paired |
| Its release: frees the buffer, then the reset | 0x00607890 | not paired |
| Its destructor, and the scalar deleting one | 0x006078d0, 0x00607850 | not paired |
| The game's temporary string `temp_str` (0x00ccdb88, 0x00cab2d8; C3X's name): cleared, a string appended, a number appended (`_itoa` in base 10 into a buffer of 0x50 bytes, then `strcat`) | 0x00607b00, 0x00607b40, 0x00607b90 | inlined |
| A newline appended to a string | 0x00618090 | 0x00601e00 |

### The arena

An object of 0x18 bytes that holds one buffer and hands out its bytes in
turn. Nothing is freed on its own: the buffer is freed as a whole.

| Offset | Type | Field |
|---|---|---|
| 0x00 | vtable | 0x0068da2c (Steam) |
| 0x04 | byte | flags: bit 0, the arena is fixed and does not grow. Who sets it is not known |
| 0x08 | pointer | the buffer |
| 0x0c | pointer | the next free byte |
| 0x10 | int32 | the buffer's size |
| 0x14 | int32 | the bytes free from `next` to the end |

`arena_alloc(size)` compares `free` and `size` signed. While `free < size`
it returns 0 for a fixed arena; otherwise it grows the buffer by 0x400
bytes with `realloc(buffer, size + 0x400)` and adds 0x400 to the size and
the free bytes, once per 0x400. Then it returns `next`, adds `size` to it and
takes `size` from `free`. A negative size always fits and moves `next`
back.

The growth keeps `next` where it was: if `realloc` moves the buffer, `next`
and every block handed out before still point into the old one, which
`realloc` freed. That is the original's, and stays; the hand-written
function logs a warning when it happens ("realloc moved its buffer"), to
find out whether the game ever gets there. The golden master's sessions do
not.

A growth that fails ends the game. The arena writes its message into
`temp_str`:

```
Aborting due to a heap shortage!
Base size: <size>
Free size: <free>
Requested size: <size asked for>
```

with the size and free bytes as they are after the growths that succeeded,
then shows it with `MessageBoxA(0, temp_str, "Heap Notice!!", MB_OK)` and calls
`exit(3)`. Steam's code builds the message with the `temp_str` functions above.
GOG's has them inlined: `strcat` of the labels as moves of their dwords,
and the numbers through `_itoa` into a buffer of the frame (0x50 bytes
below the entry's esp), whose arguments stay on the stack until the last
one's are popped together.

GOG's code after the call to `exit` falls through into the next function
(0x005f7b30), as nothing tells the recompiler that `exit` does not return:
`noreturn = true` on `[exit]` in `civ3/overrides.toml` keeps that code out
of the check of the hand-written function (`tools/recomp/overrides.py`).

### Objects in an arena

`arena_new(size, arena)` is the `operator new` of the classes that can live
in an arena; the game mostly inlines it. With an arena it takes the block
from `arena_alloc`, and if that fails (a fixed arena) shows "out of heap
space in new function" (`MessageBoxA(0, …, "Aborting", MB_OK)`) and calls
`exit(3)`; without one it takes `malloc`'s, and returns 0 if that fails.

The global `object_arena` (Steam 0x00ccd09c, GOG 0x00caa838) hands the
arena on. `operator new` sets it to the arena the block came from, or 0 for
`malloc`'s block (not when `malloc` fails). The constructor of the classes'
virtual base (vtable 0x00682428, Steam) keeps it in the object, at +4 of
the base, and clears it (e.g. Steam 0x00401080, which keeps it at +0x20 of
its object). The destructors put the object's arena back into it (Steam
0x00401040), and the inlined `operator delete` that follows frees the block
only when it is 0, a block of `malloc`'s, then clears it: a block in an arena
goes with the arena.

## FLC animations

Units' animations and other animated art are FLC files, Autodesk's FLIC
format with Civ3's fields in the header's reserved bytes. The engine reads
one whole into memory and decodes its frames into a sprite of jgl's
(`docs/re/jgl.md`, 2.5), a byte a pixel. `civ3/engine/flc.cpp` hand-writes
the decoder, and `civ3/include/civ3/engine/flc.h` declares its structures.

### The functions

The FLC object (vtable 0x00687740, 0x0066a634) derives from a player of
FLCs (below), which it is itself after open; the functions are its methods,
thiscall.

| Function (`civ3/engine/flc.cpp`) | Steam | GOG | `ret` |
|---|---|---|---|
| `flc_construct()`: the player's constructor, then the FLC's fields cleared | 0x00616a50 | 0x00600cd0 | |
| `flc_close()`: everything the FLC holds deleted, its fields cleared | 0x00616b10 | 0x00600d20 | |
| `flc_load(flags)`: the open file's bytes and header (below) | 0x00616dd0 | 0x00600e20 | 4 |
| `flc_index(directions, frames)`: the tables of the frames | 0x00617060 | 0x00600fc0 | 8 |
| `flc_open(path, flags, palette, mode)`: close, open, load, index, and the player set up | 0x00617220 | 0x006010c0 | 0x10 |
| `flc_next_frame(player, target)`: the player's next frame | 0x006174c0 | 0x00601540 | 8 |
| `flc_decode_frame(direction, frame, player, target)` | 0x00617560 | 0x006015b0 | 0x10 |
| `flc_chunk(chunk, player, target)`: the chunk dispatcher | 0x006176c0 | 0x00601690 | 0xc |
| `flc_color(chunk)`: COLOR_256 and COLOR_64 | 0x006178f0 | 0x00601870 | 4 |
| `flc_delta_flc(chunk, player, sprite)` | 0x00617ac0 | 0x006019b0 | 0xc |
| `flc_black(chunk, player, sprite)` | 0x00617ce0 | 0x00601b10 | 0xc |
| `flc_byte_run(chunk, player, sprite)` | 0x00617d60 | 0x00601b60 | 0xc |
| `flc_fli_copy(chunk, player, sprite)` | 0x00617e90 | 0x00601c50 | 0xc |
| `flc_delta_fli(chunk, player, sprite)`: returns 0 | 0x0060a980 | 0x005f9870 | 0xc |

The GOG partners were checked by hand: `recomp.match` pairs the decoder's
functions with low similarity, as GOG's compiler inlined differently, and
its partners of Steam's palette loader (0x00601b60, the BYTE_RUN handler)
and DELTA_FLI stub are other functions. The linker folded the DELTA_FLI
stub with other classes' empty methods of three arguments, so it is in
their vtables too (Steam 0x0068dbbc and 0x0068dc20).

open is called in four places: the loader of a unit's animations (Steam
0x00404c70, which its INI's reader calls), a class with two FLCs
(0x004cfe30, which opens both) and the end of game's rank view
(0x00596810), each with the
`flags` that the FLC's +0x50 holds, which close clears, and palette mode 0
or 1. The
game decodes through the player's method (Steam 0x00608030), which passes
the player's FLC in ecx. The decoder's callees that stay recompiled are the
player's constructor and its setup after open (Steam 0x00607c00,
0x00607c60; GOG 0x005f7b30, 0x005f7b60), the sprite's copy (0x00609210,
0x005f8af0), the mapped file's constructor and open (0x0064dd70,
0x0064de20; 0x0062ae90, 0x0062aee0), the palette's constructor (0x0060f580,
0x005fbfa0) and destructor, operator new and delete, and the palette
list's `add` (Steam 0x006134d0, which GOG's open has inlined).

### The file

The header is Autodesk's 128 bytes, of which the decoder reads the magic
(0xaf12, FLC; else load fails with 0x16), the depth (8, else 0x17), the
width and height, the frames and the first frame's offset (`oframe1`, at
0x50). Civ3's own files have the creator 0xf1f1f2f2 (at 0x1a) and their
fields after `oframe2`:

| Offset | Type | Field |
|---|---|---|
| 0x58 | uint32 | 0x1c in a made-up header (below) |
| 0x5c | uint32 | 0 in a made-up header |
| 0x60 | uint16 | directions: the rows of frames |
| 0x62 | uint16 | frames a direction |
| 0x64, 0x66 | uint16 | where the sprite's picture is in the frame (the player's sprite keeps them) |
| 0x68, 0x6a | uint16 | the sprite's width and height |
| 0x70 | uint32 | the directions the file has, by bit, or 0 for all |

Each direction's frames follow each other, with a ring frame after its last,
a delta back to its first; in the files every direction has one. A file of
another creator (319 of the installs' 1576 FLCs, 169 of them with creator
0) is always copied, and the copy gets a header of one direction
of all its frames (0x58 = 0x1c, 0x5c = 0, the left and top 0, the sprite
the frame's size, and the creator Civ3's).

A frame is a chunk of type 0xf1fa whose `count` chunks follow its 16 bytes
of header; a chunk is its size, its type and data. The dispatcher knows:

| Type | Chunk | What the decoder does |
|---|---|---|
| 4, 11 | COLOR_256, COLOR_64 | packets of a skip and a count (0 for 256) of RGB entries, loaded into the FLC's palette, if it has one. COLOR_64's 6-bit entries are not scaled to 8 bits |
| 7 | DELTA_FLC | for each of the chunk's lines: words of top bits 11 skip lines (their absolute value), one of top bits 10 is the line's last byte, then the line's packets: a byte of pixels to skip and a signed count of words, copied or (negative) one word repeated; -128 repeats nothing but its word is read |
| 12 | DELTA_FLI | nothing (the stub) |
| 13 | BLACK | the sprite's width times height cleared |
| 15 | BYTE_RUN | the header's height of lines, each a count byte the decoder skips and then signed counts until the header's width of pixels is written: negative ones of bytes copied, positive ones of a byte repeated |
| 16 | FLI_COPY | the sprite's width times height copied from the chunk |
| 0xf1fa | a frame | its chunks, in turn (below) |

Others (PSTAMP, 0x12, which 50 of the files have, and garbage such as the
0xcdcd of one) are skipped, returning 0. The handlers lock the jgl sprite's
pixels (slot 0x20), write them, and call its slot 0x24 with 1; BYTE_RUN
and DELTA_FLC lines are the header's width apart and BLACK and FLI_COPY
the sprite's width times height of bytes, all without the sprite's pitch.
DELTA_FLC writes the last byte of a line at the header's width less one.

### The objects

The player (vtable 0x006824c0 in Steam), 0x44 bytes:

| Offset | Type | Field |
|---|---|---|
| 0x00 | vtable | |
| 0x04 | pointer | the FLC it plays |
| 0x08 | sprite (0x2c bytes) | the engine's sprite that frames decode into; at its +4 jgl's sprite |
| 0x34 | pointer | a cache of the directions' first frames, a sprite each, or null |
| 0x38 | pointer | the chunk of the next frame |
| 0x3c | int32 | the frame last decoded, in the direction's cycle |
| 0x40 | int32 | the direction, or -1 |

The FLC, 0x84 bytes, after its player:

| Offset | Type | Field |
|---|---|---|
| 0x44 | pointer | the file's bytes: the mapped file's view, or a copy |
| 0x48 | pointer | each direction's first frame (`directions` of them) |
| 0x4c | pointer | the other frames of the directions, the ring frames left out |
| 0x50 | uint32 | the flags the callers pass to open; close clears them |
| 0x54 | pointer | the mapped file (0x14 bytes: vtable, view, handle), while the data is its view |
| 0x58 | pointer | the header, the data's |
| 0x5c..0x70 | pointers | objects close deletes, which the decoder never makes: through slot 0 of their vtables (0x5c, 0x60), the palette's destructor (0x64, 0x68) or slot 3 (0x6c, 0x70) |
| 0x74 | pointer | the palette the colour chunks load, or null |
| 0x78 | pointer | a palette the FLC made for itself |
| 0x7c | uint32 | the file's size |

A palette (0x58 bytes) holds jgl's (`docs/re/jgl.md`, 2.6) at +4 once its
slot 0 has made it; the colour loader reads and writes jgl's entries
through its slots 4 and 5 (GetRGB and SetRGB). The palette list
(Steam 0x00ccd688, GOG 0x00caade8) is an instance of a list template of the
game's: vtable, vbptr, head, current, count, last index, an arena and the
palette its last `add` made. `add` makes a node (0x1c bytes, in a circle
through next and prev) and an item (0x10 bytes) in the list's arena, or
with none in its virtual base's (through the vbtable), or else with
malloc, and has the list's slot 0 fill the item, which leaves the palette.

### open

open(path, flags, palette, mode) returns 0, or an error after closing the
FLC:
- without a path, it indexes the FLC it has again (7 if it has no data);
- with one, it closes the FLC, makes a mapped file (`operator new` of 0x14
  and its constructor, null if new fails, which the game does not check)
  and opens `path` read-only (6 if that fails);
- the palette: with mode bit 0, one of the FLC's own (made once, 4 if new
  fails; 3 if `palette` is not null), whose slot 0 makes its jgl palette;
  with bit 1, the own one deleted and a new one from the palette list,
  whose slot 0 makes it, which is kept in a global (Steam 0x00ccdb84, GOG
  0x00cab2d0) that nothing reads (open's read of it is behind a test of
  `mode & 3`, which is always 0 there); otherwise
  `palette`. Mode 3 is mode 1;
- load(flags): the file's size (GetFileSize) and bytes; bit 2 of the
  flags (and any file of another creator) copies them, and deletes the
  mapped file;
- index(directions, frames), with the header's counts as words: the tables
  (4 if new fails for the directions'; the frames table is cleared only a
  quarter of its size, and a failed new of it is not checked). Each
  direction's frames are found by the size of each chunk, from the one
  before, skipping chunks that are not frames; the last direction's ring
  frame is not looked for;
- the player's setup (Steam 0x00607c60): its sprite, with bit 1 of the
  flags a cache of each direction's first frame, which it decodes into the
  cache, and direction 0's first frame decoded.

### Decoding

decode_frame(direction, frame, player, target) returns the player's sprite
(player + 8), or 0 without a header:
- frame -1 is 0, and leaves the direction as it is;
- with a direction mask, a direction outside it gives 0, and the others are
  the number of the mask's bits below them (the shift's count taken modulo
  32, the direction compared signed); without one, the direction is taken
  modulo the directions (signed: a negative one stays negative, and indexes
  before the directions' table);
- the frame is taken modulo the frames a direction, signed. A count of 0
  divides by zero;
- if the player's direction changes, its first frame is decoded (into
  `target`'s sprite if given), and the player is at frame 0 of it;
- then next_frame until the player is at the frame (a negative frame never
  ends). next_frame decodes the next frame into the player's sprite; after
  the ring frame (frame `frames`), the cycle starts again at the
  direction's second frame.

The dispatcher decodes a frame's chunks in turn into `target`'s sprite, or
the player's; while the player has a cache, is at frame 0 and has no
target, each chunk of the frame copies the cached sprite of the direction
instead (the sprite's copy, Steam 0x00609210). A frame inside a frame is
decoded like one.

### The releases

GOG's compiler inlined the mapped file's size and view, the palettes'
read, write and deleting destructor, memcpy, memset and abs into the
decoder, and the palette list's `add` (which Steam's open calls, 0x006134d0
and the template's 0x004019d0) into open, which calls the nodes' and
items' constructors (GOG 0x00601cb0, 0x00601cf0) but where it makes the
list's first node in the list's own arena, whose constructor it inlined
too. Its functions
keep values in their argument slots (index the frames and the count
indexed, open the blocks its constructors are called on, delta_flc and
byte_run where the pixels go next), and decode_frame leaves its own alone,
which Steam's overwrites with the direction and the frame it decodes.

GOG's colour loader copies each packet's entries at once from the
packet's first, so a packet past entry 255 writes past its buffer, into
its own frame; Steam's wraps the index around entry by entry. It copies 16
bytes at a time with `movdqu` when the CPU-info library at start-up has
set its SSE2 flag (0x00b429ac), and leaves what is left of the count after
the blocks in its frame. The library is dropped, so the flag stays 0
(`docs/re/gog.md`, 3.3): the hand-written loader copies plainly and leaves
the packet's byte count there, as the plain path does.

The hand-written functions keep none of the originals' frames but the
palette entries whose address the colour loaders pass on
(`tools/recomp/data/kept.json` lists nothing of theirs). GOG's load leaves
ecx and edx as the original's paths do, as open pushes their high words
with the counts it passes to index. Of the argument slots that the
originals use as variables, which are their own frames once they return,
nothing is read.

## Text files, search paths and mapped files

How the engine finds and reads its files: the search path, the reader of the
`#KEY` sections of the text files, and the file mapped into memory whole.
`civ3/engine/files.cpp` hand-writes them, and
`civ3/include/civ3/engine/files.h` declares the reader and the mapped file.
The game reads its `text\*.txt` files (and the scenarios') through the
reader, and the FLC and PCX readers, among others, read their files through
mapped files. The global reader and a mapped file are used before WinMain,
by the static constructor that reads `text\Labels.txt` and
`CampaignRecord.hof` (`docs/re/exe-os.md`, 1.2 and 3.9).

### The functions

| Function (`civ3/engine/files.cpp`) | Steam | GOG | Convention |
|---|---|---|---|
| `search_path_find(name)`: where the file is, in the search buffer, or 0 (below) | 0x006521a0 | 0x0062e6f0 | cdecl |
| `search_path_fopen(name, mode)`: `fopen` of what find gives, or of `name` | 0x00657e80 | 0x006340b0 | cdecl |
| `mapped_file_open(path, sequential)`: the view, or 0 (below) | 0x0064de20 | 0x0062aee0 | thiscall, `ret 8` |
| `mapped_file_close()`: the view unmapped, the mapping and the file closed | 0x0064e0b0 | 0x0062b0c0 | thiscall |
| `text_reader_construct()`: the vtable, an empty name, no file or buffers | 0x00629e10 | 0x0060e730 | thiscall |
| `text_reader_close()`: `fclose` of the file, if one is open | 0x00629fd0 | 0x0060e840 | thiscall |
| `text_reader_open(name, key)`: 0 at the key's line, else 1 (below) | 0x0062a010 | 0x0060e870 | thiscall, `ret 8` |
| `text_reader_read_line()`: the next line (below) | 0x0062a2d0 | 0x0060eae0 | thiscall |
| `text_open(name, key)`: the global reader's open | 0x00629d20 | 0x0060e6b0 | cdecl |
| `text_read_line()`: the global reader's read_line | 0x00629d50 | 0x0060e6d0 | cdecl |
| `string_strip_newline(s)`: the last LF cut off, with what follows it | 0x00618060 | 0x00601de0 | cdecl |
| `string_trim(s)`: trim_end, then trim_start | 0x00618030 | 0x00601dc0 | cdecl |
| `string_trim_end(s)`: white space cut off the end (below) | 0x00617fd0 | 0x00601d80 | cdecl |
| `string_trim_start(s)`: the white space at the start cut off, the rest moved with strcpy | 0x00617f80 | 0x00601d30 | cdecl |

The GOG partners, which `recomp.match` pairs with low similarity, were
checked by hand: the thunks name the global reader (Steam 0x00ccfe18, GOG
0x00cad530) and the methods they call, and the methods' bodies are the same
but for what GOG's compiler inlined. Steam's `string_clear` and
`string_append` (above) build the search path's paths; GOG's compiler
inlined them, and `strlen`, `strcpy` and `strcat` in the reader's open, as
string instructions, which leave in esi and edi what the callees after them
save (`civ3/engine/files.cpp` sets them so). GOG's `text_read_line`
is `mov ecx, reader; jmp read_line`, and its `search_path_fopen` writes the
path into its own argument's slot and jumps to `fopen`.

Other methods of the reader stay recompiled: the constructor with a buffer
size (Steam 0x00629e70) and `init(size)` (0x00629ee0), which allocate the
line and field buffers with `heap_alloc` (returning 4 if that fails), and
their release (0x00629f50); the field reader (0x0062a3c0, GOG 0x0060eb70),
which copies the line from `next` up to a comma into the field buffer and
trims it, and the methods that pass a line or a field on (0x0062a390,
0x0062a480, 0x0062a4b0, 0x0062a4e0), with their thunks of the global reader
(Steam 0x00629d70 to 0x00629df0, GOG 0x0060e6e0 to 0x0060e720, of which
`civ3/overrides.toml` names those of the field, the number and the bits,
`text_read_field`, `text_read_number` and `text_read_bits`, which the
new-game setup's reader calls: `docs/re/exe-os.md`, 4);
`text_index_find` (0x0062a700, GOG 0x0060ed70, below); and the mapped file's
constructor (0x0064dd70) and its open for writing (0x0064df40).

### The search path

`search_path_find(name)` returns the search buffer (Steam 0x00ceea30, GOG
0x00ccc6f0, 0x100 bytes) holding the path that FindFirstFileA finds, or 0:
- no name gives 0, and the buffer itself is taken as found;
- a name with a drive (its second byte `:`) is taken as it is, if it
  exists (the handle goes to FindClose even when it is
  INVALID_HANDLE_VALUE);
- otherwise the search folder (Steam 0x00cee930, GOG 0x00ccc5f0), if it is
  set, then the base folder (0x00ceeb30, 0x00ccc7f0), set or not, then the
  last folder (0x00cee830, 0x00ccc4f0), if it is set, each with the name
  appended. The game sets only the search folder (Steam 0x00652130, which
  puts the base folder before a relative one); nothing writes the other
  two, so the base folder's try is the name as it is, relative to the
  working directory (or absolute, in GOG's paths, `docs/re/gog.md`, 3.1).

The paths are appended with `strcat`, so a folder and a name of more than
0xff bytes run past the buffer, into the base folder.

### The mapped file

| Offset | Type | Field |
|---|---|---|
| 0x00 | vtable | Steam 0x0068f848, GOG 0x006724ac: slot 0 the scalar deleting destructor |
| 0x04 | pointer | the view, or null |
| 0x08 | handle | the file's, INVALID_HANDLE_VALUE while none is open |
| 0x0c | handle | the file mapping's, or 0 (on the platform the view) |
| 0x10 | uint32 | the file's size, from GetFileSize |

`open(path, sequential)` closes what it had, and opens the file that the
search path finds (or `path`) with CreateFileA(GENERIC_READ,
FILE_SHARE_READ, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL with
FILE_FLAG_SEQUENTIAL_SCAN for a non-zero `sequential`, else
FILE_FLAG_RANDOM_ACCESS), maps it whole with
CreateFileMappingA(PAGE_READONLY) and MapViewOfFile(FILE_MAP_READ), keeps
GetFileSize's size, and returns the view. A failure returns 0 with nothing
open: CreateFileA's after GetLastError (whose result Steam keeps in a local
and compares with ERROR_FILE_NOT_FOUND, to return 0 either way), the
mapping's and the view's after close. `close()` unmaps a view, closes a
mapping and the file, and clears each.

`create(path, size, sequential)` (Steam 0x0064df40, GOG 0x0062afa0, `ret
0xc`), with which the game writes its saves and `CampaignRecord.hof`, closes
what it had, keeps the size, makes the file with CreateFileA(GENERIC_READ |
GENERIC_WRITE, CREATE_ALWAYS), sets its end at the size (whether that works
or not), maps it with PAGE_READWRITE and FILE_MAP_ALL_ACCESS and zeroes the
view's `size` bytes; closing writes the view back. The constructor (Steam
0x0064dd70, GOG 0x0062ae90) gives the fields above their empty values, the
destructor (0x0064ddf0, 0x0062aed0) is `close`, and Steam's size (0x006106e0)
and view (0x0060b0f0) are GetFileSize of the handle and the view, which
GOG's compiler inlined.

On the platform (`civ3/engine/files.cpp`, all `native`, #154) the file is
the platform's (`platform/file.h`), and its view is guest memory of the
platform's (`platform::file::map`) that holds the file's bytes, read whole:
the game never shares a mapping or maps a file twice, so a view is a copy,
and a writable one, `create`'s, is written back by `unmap`. There is no
mapping object: the mapping field holds the view's address while there is
one, which nothing reads: the field keeps the original's meaning of a
mapping that is open, and lets the tester compare the object whole. An empty file has no view, as
Windows maps none. Where GOG's code asks GetFileSize of an open mapped file's
handle (the FLC's load, the PCX reader), the hand-written code takes the
size that open measured, which a file opened for reading keeps. The view's
address changes nothing the game reads (#103): the golden master's value
hashes and saves are those of the build without overrides.

### The text reader

The reader, 0x21c bytes:

| Offset | Type | Field |
|---|---|---|
| 0x000 | vtable | Steam 0x00683270, GOG 0x00666218 |
| 0x004 | char[0x104] | the file's name, as open was last given it, ".txt" added if it had no dot |
| 0x108 | char[0x104] | the search buffer's path when the file was opened |
| 0x20c | pointer | where the field reader goes on: the line, after a read |
| 0x210 | FILE* | the C runtime's stream, or null while no file is open |
| 0x214 | pointer | the line buffer, of the size init allocated (0x200 for the global reader) |
| 0x218 | pointer | the field buffer, as large |

The constructor writes the vtable, an empty name and nulls; the buffers
come from `init(size)`. The global reader's static constructor uses the
sized constructor, with 0x200.

`read_line()` returns null with an empty line once the stream is at its end
(`_IOEOF`); otherwise it reads with `fgets(line, 0x1ff, stream)`, which
gives up to 0x1fe bytes, and returns the line, empty if that fails, or else
once `string_strip_newline` and `string_trim` have trimmed it, with `next`
set to it. So:
- the C runtime's text mode (`rt`) has turned CR LF into LF and ended the
  file at a Ctrl-Z; lone CRs stay;
- a line longer than 0x1fe bytes goes on as the next line, which is trimmed
  in its turn;
- strip_newline cuts at the last LF, which fgets leaves only at the end; a
  NUL in a line ends it, as fgets copies it and the string functions stop
  at it;
- trim removes isspace's white space at both ends: space, tab, LF, VT, FF
  and CR (the C locale's; no byte from 0x80 up). The end goes back from the
  last byte while it is white space, writing NULs: for an empty line that
  is the byte before the buffer, and the bytes before that while they are
  white space;
- the last line, without an LF, is read and trimmed too; the read after it
  returns null.

`open(name, key)` returns 0 once the reader is at the line `#key`, which
`next` then points to, or at once without a key; else 1:
- with a name, `_strnicmp(name, reader.name, strlen(name))` decides whether
  it is the open file: without case, and only as far as `name` goes, so a
  name that is a prefix of the open file's (`text\Civ` of
  `text\Civilopedia.txt`) is taken for it. Another name is copied to the
  reader, ".txt" added if it has no dot anywhere (`..\text\x` has one), the
  file closed and the new one opened with `search_path_fopen(name, "rt")`:
  1 if that fails. The search buffer is copied to the path;
- without a name, or with the same one, an open file is kept, and the
  search may go round once (below); a closed one is opened again by the
  reader's name;
- `#` and the key go into a local of 0x50 bytes, so a key of 0x4f bytes or
  more runs past it: in Steam into open's other locals (the key's offset,
  then from 0x53 bytes whether the search may go round, then `this`), which
  it reads back from the frame; in GOG into its return address and
  arguments. The game's keys are short; the installs' longest lines that
  start with `#` are comments, which nothing looks up;
- the key indexes (Steam 0x00cd0040, GOG 0x00cad758: four of 0x124 bytes, a
  file's name at +4, the number of its keys at +0x108 and an arena at
  +0x10c whose buffer holds them, each an offset and the key) give the
  key's offset in the file, the names and keys compared without case and
  the key without its `#` (`text_index_find`). With one, open seeks there,
  and the search may go round. Nothing in the game fills them, so their
  counts stay 0;
- the search reads lines from where the reader is, trims each unless the
  read reached the end, and compares each with `#key` with `_stricmp`:
  without case, and the whole line, so `#CITY` is not `#CITY_NAME`,
  `# CITY` is not `#CITY` and `#CITY ; comment` is no `#CITY`. White space
  around a key's line is trimmed, but the last line, read up to the end, is
  compared untrimmed;
- at the end of the file a search that may go round rewinds and goes on
  once; otherwise it returns 1, and the file stays open, at its end. A read
  that fails short of the end closes the file and returns 1. So a file just
  opened is searched from its start to its end, and one open already from
  the reader's place round to it, whether its name was given again or
  not.

The section's lines follow with read_line. Comments (`;`) are the callers'
to skip; the reader knows none.

The tester's text test (`tools/recomp/tests/text.py`) runs these functions
on the C runtime's streams over its in-memory file system, with the
installs' 121 different text files (of `Text`, `Conquests`, `civ3PTW` and
their scenarios) read whole and searched for their keys, and generated
files for the cases above (`tools/recomp/tests/README.md`).

## INI files

The engine reads files of `[section]` and `key=value` lines, such as the units'
animations (`Art\Units\<unit>\<unit>.ini`), through an object of its own and the
text reader, by a full path (`civ3/include/civ3/engine/ini_file.h`):

| Steam | GOG | Name | What |
|---|---|---|---|
| 0x00428ce0 | | (recompiled) | sets the file: with a `\` in the name, the folder before it (+0x04) and the name after it (+0x08), else the name, each a copy on the heap |
| 0x00428dc0 | | (recompiled) | sets the section (+0x20c) to a name of up to 0x40 characters, else leaves it |
| 0x00428e10, 0x00428e70, 0x00428f90 | | (recompiled) | read an int, a float and a string of a key of the section, with a default, through 0x00429380 and 0x004295d0 (the text reader, `CINIError` for none) |
| 0x004290f0 | 0x004278b0 | `ini_file_path` | the path the reads take, in +0x0c (0x200 bytes) |

`ini_file_path` (#169, `native`, `civ3/engine/ini_file.cpp`) fails (al 0) where the
file has no name or no section; where it has no folder, it first takes a copy of the
process's current directory on the heap, which the original reads with
GetCurrentDirectoryA and the hand-written one takes as the platform names it
(`platform::vfs::kGameFolder`, `C:\Civ3\Conquests`): the game relies on that
directory (`docs/re/exe-os.md`, 3.1), which only the original file browser
changed, and set back before anything read a file again; the hand-written one
keeps its folder to itself. It then copies the folder into the
path and, where the folder and the name with the `\` between them are at most 0x200
bytes, adds `\` and the name and succeeds: a path of 0x200 bytes puts its NUL in the
section's first byte, as the original's does. The golden master's sessions call it
15,936 times, for the units' animations.

## PCX images

Most of the game's art is 8-bit PCX files, ZSoft's run-length coded format,
which the engine decodes into its surfaces, each holding one of jgl's
(`docs/re/jgl.md`, 2.4; jgl has no PCX decoder of its own).
`civ3/engine/pcx.cpp` hand-writes the decoders and the dotted lines that
the same code draws on those surfaces, and
`civ3/include/civ3/engine/pcx.h` declares their structures.

### The functions

All are methods of the engine's surface, thiscall:

| Function (`civ3/engine/pcx.cpp`) | Steam | GOG | `ret` |
|---|---|---|---|
| `pcx_decode(data, size, palette, first, count)`: the front end (below) | 0x006157e0 | 0x00600220 | 0x14 |
| `pcx_decode16(data, size, palette, first, count)`: into a 16-bit surface | 0x006537c0 | 0x0062fda0 | 0x14 |
| `pcx_decode8(data, size, palette, first, count)`: into an 8-bit surface | 0x00653ce0 | 0x0062fa80 | 0x14 |
| `dotted_hline16(x1, x2, y, colour)` | 0x006531d0 | 0x0062f6c0 | 0x10 |
| `dotted_vline16(x, y1, y2, colour)` | 0x00653370 | 0x0062f890 | 0x10 |
| `dotted_hline8(x1, x2, y, colour)` | 0x00653570 | 0x0062f410 | 0x10 |
| `dotted_vline8(x, y1, y2, colour)` | 0x00653690 | 0x0062f550 | 0x10 |

The GOG partners were checked by hand: the front end calls the two
decoders, which make surfaces of 16 and 8 bits; the 16-bit lines convert
through the default palette, the vertical ones step by four times the
pitch, the 8-bit ones by twice; GOG's lines read the clip RECT through
the same sides in the same order. `recomp.match` had paired them with low
similarity, as GOG's compiler inlined the surface's methods, strlen,
memcpy and memset.

The PCX reader (Steam 0x00610360, GOG 0x005fc820), the engine's method that
the game's 377 calls go through, maps the file and calls the front end with
its view and size ("The engine's surface", below). The
lines are not PCX code: the engine draws a dotted rectangle with them
(Steam 0x006165d0, through 0x00615700 and 0x00615770, which pick the 8-
or 16-bit line by the surface's bits), and they sit next to the decoders.

The callees that stay recompiled are the screen's bits (`screen_depth`,
Steam 0x00652f90, GOG 0x0062f2e0, 8 when its global is 0), the palette's
constructor and destructor (0x0060f580 and 0x0060f620,
0x005fbfa0 and 0x005fbfe0) and a method of it that does nothing
(0x0060f650, 0x005fbff0: returns `this`), its load of a BITMAPINFO's colours
(0x0060f820, 0x005fc0b0), the surface's taking of a palette (0x00615340,
0x005fff10), and the fill of 16-bit pixels (0x0064fe70, 0x0062c770). Steam
calls the surface's small methods, which GOG inlined: its pixel format, clip
RECT, pitch, pixels and pixel addresses, and unlock (0x00609620, 0x00653190,
0x00616920, 0x0061a090 and 0x00588110, 0x00652ef0 and 0x00653530,
0x006168e0), the default palette (0x00608070, the global Steam 0x00ccd70c,
GOG 0x00caae68) and the palette's lookup tables (0x00619d90, 0x00619dd0).

### The front end

`decode(data, size, palette, first, count)` returns 3 without data. A file
may start with the string `monkey sweats on a tuesday` and its NUL, which
the front end and each decoder skip (each function has a copy of the
string: Steam 0x0074ce34, 0x007556b8, 0x007556d4; GOG 0x0072fe70,
0x00738f34, 0x00738f18), taking its length off the size but in GOG's front
end and 16-bit decoder, whose size is not read afterwards. None of the
installs' files has it. A header whose bits a pixel are not 8 gives 0x17.
Then it decodes into 16 bits if the surface's slot 0x10 gives another
surface it stands for (a delegate) and the screen is not 8 bits deep, else
into 8 bits, with the same arguments.

### The decoders

Both decoders check the header again: manufacturer 10 and encoding 1, else
3, and a version below 4 with a palette asked for is 3 too. The surface is
made of the header's width (`xmax - xmin + 1`) and height, with 16 or 8
bits; its error is returned. A line has `planes * bytes_per_line * (8 /
bits)` bytes, and the planes shifted by the bits (the count taken modulo
32) must be 256, else 3: with the front end's 8 bits, one plane. The pixels
come from the surface's LockBits (jgl slot 0x20 for 16 bits, 0x18 for 8),
7 if it gives none, and are released with its unlock (slot 0x24) with 1.

The data after the header is a byte at a time: one with both top bits set
is a run of its low six bits' count (0 to 63, so a run of 0 writes nothing)
of the next byte, any other is one pixel. `first` is added to every pixel
byte (modulo 256). A run is written whole. When the line's bytes are
reached, the rest of the surface's line (its pitch) is skipped, and the
pixels of a run past the line's end, written into the surface's padding
and the next line (which writes over them), are not counted: they are
added back to what is left. The decoders
stop when the image's bytes (the line's bytes times the height) are
written, wherever that is in the data: a file cut short is read on past
its end. A header with `ymax` below `ymin` makes the count negative, which
never reaches 0, but then the surface of that height cannot be made either
**[guess]**.

`decode16` converts each byte through the lookup table (RGB555 or RGB565,
by the surface's format) of a palette it constructs on its stack for the
purpose. That palette never has a jgl palette, so the table is null and
the lookup would read the guest's page 0. The golden master's sessions
never get there: they decode into 8 bits only. The decoder fills the pixels
with the fill of 16-bit pixels. With a palette given it calls the palette's
method that does nothing, then destroys its own palette; the palette's
construction is inside a `__try` whose handler (Steam 0x00681c7c, GOG
0x00663aeb) destroys it, which the hand-written code registers in its frame
but leaves out otherwise.

The surface's creation (`surface_create(width, height, bits)`, below) gives
the decoders their jgl surface.

`decode8` writes each byte with memset, and then, with a palette given,
loads the file's 256 colours (its last 0x300 bytes, after the 0x0c that
marks them) into it: entries `first` to `first + count - 1`, each as an
RGBQUAD in a BITMAPINFO on its stack, whose index is the entry modulo 256
as C computes it, so entries past 255 wrap around and negative ones are
written before the table, as far as the saved registers (Steam's entries
-27 to -29, GOG's -49 to -52), which the function then returns with. The
palette's load reads the quads from `first` on, past the table where they
wrap: in Steam's frame into the locals after it (the last entry's index,
the entry after the last, the surface's creation's result, the height and
the width), in GOG's as far as the return address. The surface then takes
the palette.

### The dotted lines

Each draws every other pixel of a horizontal or vertical line from its
lower end, half the line's pixels rounded down (so an odd line's other end
is left out), either way round (ordered by swapping the ends in their
argument slots), clipped to the jgl surface's clip RECT. Nothing is drawn
without a jgl surface, for a line across the RECT's other sides, for equal
ends, or for a pixel address of null (a clipped end outside the surface). A
line whose clipped ends are the same pixel counts 0 pixels down with a
`dec; jnz` loop, which wraps its count around and writes on until it
faults. The 16-bit lines take a pixel in the colour's low word when bit 31
is set (`docs/re/jgl.md`, 2.4); otherwise its low byte is an index into the
default palette's table of the surface's format, or nothing is drawn for a
format other than RGB555 and RGB565. Without a default palette, the
colour's low word is the pixel.

### The releases

Steam's functions keep every variable in their frames; GOG's keep them in
registers, and write the pointer that the lines draw from into an argument
slot (the hlines' y, the vlines' reserved local) and the vlines' pitch into
x's slot. GOG's 8-bit decoder keeps the data and size past the prefix in
their argument slots, as Steam's three do; GOG's front end and 16-bit
decoder keep them in registers.

## The engine's surface

The engine's object around one of jgl's surfaces (`docs/re/jgl.md`, 2.4),
which the PCX decoders and the dotted lines draw on and most of the game's
art is loaded into; C3X calls it `PCX_Image`. jgl's surface keeps it as its
owner, and the screen (Steam 0x00ccf900, `docs/re/jgl.md`, 2.3) is one.
`civ3/engine/surface.cpp` hand-writes the constructor, the destructors and
release, the making of the jgl surface and the PCX reader, and
`civ3/include/civ3/engine/pcx.h` declares the object. The rest of the class
(its drawing, fills and palettes, which follow the reader in the code, from
Steam 0x00610710) stays recompiled.

### The functions

All are methods, thiscall:

| Function (`civ3/engine/surface.cpp`) | Steam | GOG | `ret` |
|---|---|---|---|
| `surface_construct()`: the base's and the tables' constructors, the fields cleared | 0x0060fc10 | 0x005fc420 | |
| `surface_delete(flags)`: the scalar deleting destructor (vtable slot 3) | 0x0060fea0 | 0x005fc560 | 4 |
| `surface_destruct()`: release, and the tables' destructors | 0x0060fee0 | 0x005fc580 | |
| `surface_release()`: everything the surface holds let go (below) | 0x0060ff60 | 0x005fc5f0 | |
| `surface_init(width, height, bits, flags, kind, unused)`: a new jgl surface (below) | 0x006101f0 | 0x005fc710 | 0x18 |
| `surface_create(width, height, bits)`: the decoders' (below) | 0x006102c0 | 0x005fc7b0 | 0xc |
| `pcx_read(path, palette, first, count, flags)`: the PCX reader (below) | 0x00610360 | 0x005fc820 | 0x14 |

The GOG partners were checked by hand, C3X's table's among them (its
constructor and reader): GOG's constructor and destructor write the same
vtable (0x006711d0), whose slots lead to GOG's functions of the table, and
the other functions call each other as Steam's do, with GOG's compiler's
inlining: the base's constructor, the default font (Steam's
`default_font_get`, 0x006111f0), the mapped file's size and view, the
palettes' deleting destructor, the reader's `strcat` and `strlen` (string
instructions) and the palette list's `add` but for the template's (GOG
0x004017e0, `palette_list_template_add`, Steam 0x004019d0, which Steam's
`palette_list_add` 0x006134d0 calls).

The vtable (Steam 0x0068e2cc, GOG 0x006711d0):

| Slot | Steam | GOG | |
|---|---|---|---|
| 0 | 0x00415520 | 0x00414910 | `(width, height, bits, flags)`: `surface_init` with a kind of 0 |
| 1 | 0x00415540 | 0x00414930 | `surface_create`, Steam's through a copy of its arguments, GOG's a `jmp` |
| 2 | 0x00415560 | 0x00414940 | `jmp surface_release` |
| 3 | 0x0060fea0 | 0x005fc560 | `surface_delete` |
| 4 | 0x004cf6b0 | 0x005f9930 | the delegate: `xor eax, eax; ret`, none. A derived class's gives the object it stands for, whose slot 3 makes the jgl surface |

The base's vtable (Steam 0x0068e2f8, GOG 0x006711e4) has `_purecall` in
three slots; its constructor (Steam 0x00612f20) writes it and clears the
jgl surface.

### The object

0x2b8 bytes (the game makes arrays of them of that size, Steam 0x00423e6b):

| Offset | Type | Field |
|---|---|---|
| 0x000 | vtable | |
| 0x004 | pointer | the jgl surface, or null |
| 0x008 | uint32 | the flags the jgl surface is made with; 0 from the constructor, 1 once one is made unless given others |
| 0x00c | code pointer | a hook, cdecl `(text, x, y, length)`, that the text drawing (Steam 0x00611fe0) calls first: if it returns other than 0, that is returned and nothing drawn |
| 0x010 | code pointer | a hook, cdecl `(text, kind)`, that the paragraph drawing (Steam 0x00611400) calls before each paragraph of its list |
| 0x014 | int32 | the indent of a wrapped text's lines after the first |
| 0x018 | int32 | the indent still to apply: set to 0x014's as a wrapped text starts, and cleared once its first line is done, when the width shrinks by it and, in drawing, x grows by it |
| 0x01c | uint32 | the count of lines that the last wrapped text took, drawn or measured |
| 0x020 | uint32 | the kind, `surface_init`'s fifth argument; release clears it. The text drawing reads its bit 2 |
| 0x024 | uint32 | cleared by the constructor and release; nothing in the engine reads it |
| 0x028 | byte | whether the OpenGL renderer (Steam 0x0064e220) has set the pixel format of the DC that the jgl surface gives it (slot 0x28), which it does once |
| 0x02c | int32 | -1 from the constructor and release; nothing in the engine reads it |
| 0x030, 0x034, 0x038 | uint32 | the markup style (below) that drawing, finding where a line wraps (Steam 0x00612920) and measuring (Steam 0x00612f90) are each in; Steam 0x00616440 sets all three (0 to 3, else 0) and clears 0x03c |
| 0x03c | uint32 | the tag being read, which the three share: 1 in `$LINK<`, 2 in its target, up to `>` |
| 0x040 | uint32 | whether text is read with markup; the global Steam 0x0074ce2c, GOG 0x0072fe68 (1) from the constructor and release |
| 0x044 | int32 | the index of the drop-down being drawn, the digit after `$DROPDOWN` or `$DROPLINK`; -1 from the constructor and release |
| 0x048, 0x04c, 0x050 | uint32 | the drop-down state of finding where a line wraps, measuring and drawing: 1 in one, 2 at its closing `~` |
| 0x054 | pointer | the sprite that the end of a drop-down is drawn with, or null, which measuring counts as 25 pixels wide (30 without it); cleared by the constructor only |
| 0x058 | uint32 | cleared by the constructor only; nothing in the engine reads it |
| 0x05c | 4 pointers | a font for each style: the default font (Steam 0x00ce6254, GOG 0x00cc3f20) and three nulls from the constructor and release; `surface_set_font` (Steam 0x00611210, GOG 0x005fd320) sets the four, the first only if its second dword is set. A style without a font is drawn with the first |
| 0x06c | 4 int32 | each style's text colour: a palette index, or with bit 31 an RGB colour; 0 and -1 three times from the constructor and release, and a style with -1 takes the first style's colour and shadow |
| 0x07c | 4 int32 | each style's shadow colour, -1 for none, from the constructor and release |
| 0x08c, 0x09c | 4 int32 each | each style's shadow offset, x and y, 2 from the constructor and release. Steam 0x00611290, 0x006112d0, 0x00611320 and 0x00611370 set a style's four values (C3X's `PCX_Image_set_text_effects`, the first) |
| 0x0ac | pointer | the surface's own palette (0x58 bytes, `docs/re/engine.md`, "The objects"), which the reader makes |
| 0x0b0 | uint32 | the count of hypertext links of the text drawn since `surface_reset_links`, which clears it; past 0x28, a message box says "Maximum hypertext links exceeded" |
| 0x0b4 | 0x60 bytes | the links' spots: a table (vtable Steam 0x0068e938, constructor 0x0062ab40, destructor 0x0062abf0) of entries of 0x20 bytes, which Steam 0x0062ad20 adds with the link's index and the rectangle it was drawn in, and `surface_reset_links` (Steam 0x006153b0) resets to 0x50 entries |
| 0x114 | 0x28 int32 | each link's target: its number, or -1 for a name; -2 from the constructor, release and `surface_reset_links` |
| 0x1b4 | 0x28 pointers | each link's name, a block of the heap, which release frees with `heap_free` (GOG's `free`) and `surface_reset_links` forgets without freeing |
| 0x254 | 0x60 bytes | the drop-downs' spots, of their text and of their arrows (Steam 0x00615460): a table as at 0x0b4, which `surface_reset_dropdowns` (Steam 0x00615430) resets to 10 entries |
| 0x2b4 | uint32 | the count of drop-down spots, which `surface_reset_dropdowns` clears; past 20, a message box says "Maximum drop down spots exceeded!" and the spot is not kept |

Text read with markup (0x040) changes style at `{` (1), `[` (2) and a
link (3), and back to 0 at `}` and `]`; a doubled bracket stands for
itself. A link is `$LINK<text=target>`, whose target is a number or a
name. `$DROPDOWN` and `$DROPLINK`, followed by the drop-down's digit,
start a drop-down, in the current style or as a link, which `~` ends.
The constructor and release clear the fields from 0x00c to 0x050 that the
table gives no other value for. Nothing in the surface's own code sets the
hooks, the indent or the drop-down's sprite.

### Making the jgl surface

jgl's object (the global `jgl`, Steam 0x00ccdb7c, GOG 0x00cab2cc,
`docs/re/jgl.md`, 2.2) makes a jgl surface of an owner with its slot 0x7c
`(owner, flags)` and destroys one with its slot 0x8c `(surface)`, whose
destructor clears the owner's pointer to it. The surface owns its jgl
surface and its own palette:

- release destroys the jgl surface, deletes the own palette unless
  `surface_creating` (Steam 0x00ccdb78, GOG 0x00cab2c8) is set, frees the
  links' names at 0x1b4, and resets the fields as the constructor does, but
  for the flags at 0x008, the tables and the fields at 0x054 and 0x058;
- `surface_init(width, height, bits, flags, kind, unused)` releases the
  surface, takes `flags` for its flags if they are not 0 (or 1 if its flags
  are 0 too), has jgl's object make a jgl surface of them and calls its
  slot 1, Create(width, height, bits, flags). An error is returned after
  release again; otherwise the tables are reset, the fonts set to the
  default font and three 0s, and the kind kept. The last argument is not
  read;
- `surface_create(width, height, bits)` sets `surface_creating` meanwhile,
  so that release keeps the palette that the decoder is loading the file's
  colours into, and makes the jgl surface through `surface_init(width,
  height, bits, 0, kind, 0)` with the surface's kind, or, with a delegate,
  through the delegate's slot 3 `(width, height, 1, bits)`. Steam's code
  pushes those arguments before it asks for the delegate, MSVC's order
  without optimisation, and GOG's after.

So a second read into a surface releases the first's jgl surface and makes
another of the new image's size and bits, but keeps its own palette, and
the jgl surface that the game's art lives in is replaced whatever its size.

### The reader

`pcx_read(path, palette, first, count, flags)` returns 0 once the file is
decoded into the surface, or an error, with the mapped file (a local)
destroyed either way:
- without a path, 3;
- the palette that the file's colours `first` to `first + count - 1` are
  loaded into (`docs/re/engine.md`, "The decoders") is, with flags bit 0,
  the surface's own: 3 if `palette` is given, else made once (operator new
  of 0x58 and its constructor, 4 if new fails) and its slot 0 called, which
  makes its jgl palette; with bit 1 (and not bit 0), a new one of the
  engine's palette list (the own one deleted first), whose slot 0 is called
  too and which is kept in `pcx_list_palette` (Steam 0x00ccdb60, GOG
  0x00cab2b0), which nothing else reads; otherwise `palette`, which may be
  null. Most of the game's 377 direct calls (Steam; 383 in GOG) pass 1 or
  2, about half each, and a few 0;
- the name is `path` copied into a local of 0x104 bytes with `strcat`, and
  ".pcx" added if the search for a dot, back from its end, does not find one
  before it reaches the first byte: so a dot in a folder's name is taken for
  the extension's, and one in the first byte is not;
- the mapped file opens it with `mapped_file_open(name, 1)`, which finds it
  along the search path ("The search path", above): 6 if that fails, which
  is all the game sees of a missing file, one the mapping cannot open or an
  empty one. Nothing is shown;
- the front end decodes the file's view and size into the surface, which
  surface_create gives a jgl surface of the image's size and bits; its error
  is returned. With either palette mode the jgl surface then takes the
  palette's jgl palette (its slot 0xec). A mode 3 is mode 1, and the
  reader's test of `flags & 3` after the two bits is always false; other
  bits are not read.

GOG's reader inlines the mapped file's size (GetFileSize through the
import table) and view, and the template's add's wrapper: it clears the
list's `made` itself, calls the template's add and reads `made` back.
