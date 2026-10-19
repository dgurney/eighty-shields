# The engine in Civ3Conquests.exe

Firaxis's engine ("jackal", linked after the game code), as far as `civ3/`
hand-writes it: the memory helpers (`civ3/engine/memory.cpp`) and the FLC
decoder (`civ3/engine/flc.cpp`), with their structures in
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
bytes at a time with `movdqu` when the CPU-info code at start-up has set
its SSE2 flag (0x00b429ac), which it does on every host (`docs/re/gog.md`,
3.3), and leaves what is left of the count after the blocks in its frame;
the hand-written loader copies plainly and leaves the frame and xmm0 as
that path does.
