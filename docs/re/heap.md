# Reads of heap memory nothing wrote

The platform allocates guest heap blocks with the host allocator (zeroed
blocks from `calloc`, with their sizes kept outside them); the C runtime's native
adapters call it directly (`civ3/crt/heap.cpp`), as jgl.dll's do (`jgl/crt.cpp`). The audit below checks what
the game reads of reused memory, rather than requiring a particular layout.
This finds those reads in the code that runs: the heap audit
(`docs/ARCHITECTURE.md`, "Testing aids") over
the stack audit's sessions, and the heap poison, which gives
the unset bytes other values and shows what that changes. Its outcome decides
what a heap with another layout has to keep (#103): it is the stack audit's
question (`docs/re/stack.md`) asked of the heap.
The tables of the reading sites are made when they are wanted ("The audit"),
from the sessions of the day; this explains them.

## What is read

A block's bytes are **unset** from the time `malloc`, `operator new` or
`realloc` hands them out (`realloc`'s new bytes past the old size) until
something writes them, and **freed** from `free` (or the block `realloc`
moves from) until something writes them; `calloc`'s are written. A read of
such a byte gets what the heap held there: an earlier block's data, or the
heap's own links. A heap that lays out memory otherwise gives it something
else.

The audit follows the C runtimes' heaps: the exe's, and jgl.dll's debug one
("jgl.dll's debug heap" below). The engine's arena hands out pieces of a
block of the heap, and is followed as that block. The exe's only call of an
allocator past the C runtime's heap is a GlobalAlloc for the clipboard
(0x00624b50).

## The audit

A stack audit build (`-DCIV3_STACK_AUDIT=ON -DCIV3_OVERRIDES=OFF`, as the
heap's functions have to be the original's, recompiled) runs the heap audit
when `CIV3R_HEAP_AUDIT=<file>` names its log. The recompiler gives the exe's
heap functions, by their names in `civ3/overrides.toml`, a hook of the audit
(`rc::audit::HeapScope`, `rc/audit.h`): `_heap_alloc`, which `malloc` and
`operator new` go through, marks the bytes it hands out unset, `calloc` its
bytes written, `realloc` moves the block's states with it and marks the rest
unset, and `free` marks the block freed before the heap writes its links into
it. A block's bytes are taken to the end of its last dword, which the C
runtime's string functions read whole. The states are a shadow of the
address space, a byte per guest byte, that every write through the guest
accessors clears (`rc/guest.h`), as `hle::written` does for what the HLE
writes itself (a file's read). `rep movs`, `memcpy` and `memmove` copy the
states with the bytes, marked *-copied*, rather than noting their reads: a
copy of a structure with unset padding matters only where something reads
the copy. Reads inside the heap's own functions and their wrappers (`malloc`,
`operator new`, `operator delete`, the engine's `heap_alloc` and the like)
are left out, and those wrappers are passed over to name who allocated a
block: the return address of the call into the heap. What the HLE writes to
a file from guest memory (WriteFile, a mapped file's view) is noted as the
host's read.

The log has a line per reading instruction, the function it is in and that
function's return address, the block (its allocation's return address, size
and the read's offset in it), the state and the read's size and part, with a
count. `golden audit` (`docs/re/stack.md`, "The runs") writes one per session to
`<out>/heap/<session>.tsv`, beside the stack audit's, and

```sh
tools/tests/recomp.sh heap-audit game_gog/Conquests/Civ3Conquests.exe /tmp/audit/heap \
    --markdown /tmp/audit/heap-sites.md
```

writes the tables, which are not kept in the repository: they are of the
sessions they were made from, and a kept copy is out of date at the next
session added. The audit only watches: the golden master gives the same
hashes and saves with it.

## Results

| | Count |
|---|---|
| blocks handed out in the sessions | 10,159,202 |
| instructions that read heap bytes nothing wrote (functions) | 37 (27) |
| of them reading freed bytes | 0 |
| of them in the game's code (not the C runtime's) | 20 |

No run reads a freed byte: what the game reads of a reused block is always
of a block it was handed since, so the heap's own links never reach it. The
reads are of new objects' fields before anything sets them.

## What the reads change

The heap poison (`CIV3R_HEAP_AUDIT_POISON`, `docs/ARCHITECTURE.md`, "Testing
aids") fills every block the heap hands out, and every block `free` takes
back, with a byte, and `tools/tests/stack-poison.sh <build> <out> heap:a5`
compares the stack audit's sessions with and without it. Every session plays as before: the same steps, waits and autosaves, and every
saved game is the same but for the bytes below and a new city's teleports
(the first dword of the CITY record of 8 bytes, in all 108 cities of
`pacific`'s save: "What the game reads"), where the clean run's saves
hold text of the game's files (`script.txt`, the `.txt` rules) and addresses
of an earlier block, and the poisoned run's 0xa5. The saves of
`load-<save>`, which load a save and save it again, are identical: a game
read from a file has every byte of its records set. The memory hashes would
all change, as the poison changes memory wherever the heap hands out a
block, and so the experiment compares the value and screen hashes and the
saves alone (`docs/re/stack.md`, "What the reads change").

So no read of the runs changes the game's course with another heap, and the
bytes the game saves without having set them are those of the next section.
The runs only show the paths they take, though, and the game's readers below
depend on what the memory holds in ways that a heap whose stale memory held
other values could reach.

## The saves

The bytes of the records that the poison changes, by record and size (a
record's parts share its FOURCC) (`tools/tester/crates/golden/src/save.rs`'s `unset_of`, which `civ3-tester savediff --unset` leaves out):

| Record (size) | Bytes of its data | The object's fields |
|---|---|---|
| UNIT (0x1d8) | 0x3e-0x3f, 0x49-0x4b, 0x55-0x8f, 0xa0-0x19f, 0x1ac-0x1af, 0x1bd-0x1bf, 0x1c9, 0x1ce-0x1cf | the padding, the name past its first byte, the go-to's path, `unknown_1cc` |
| CTZN (0x12c) | 0x03-0x107 | the citizen's bytes from 0x23 to 0x127, of which only `unknown_20` is declared |
| AIBS (0x14), an airfield's fields from 0x20 | 0x11-0x13 | the padding after the byte at 0x30 that its placing (0x005dad80) sets to 0 |
| CITY (0x88), the city's fields from 0x20 | 0x09-0x0b, 0x34-0x37, 0x40-0x47, 0x49-0x4b, 0x81-0x83 | `unknown_29`, `old_founding_year`, `unknown_60`, `unknown_69`, `unknown_a1` |
| CITY (0x94) | 0x03-0x17 | |
| CITY (0x10), CTPG (0x10) | 0x09-0x0b | the CTPG's padding at 0x29 |
| DATE (0x54) | 0x01-0x3f | the date's fields, not declared, of a city's founding date and the game's |
| RPLE (0x0a) | 0x07-0x09 | the replay's entries' last bytes |
| TILE (0x24), the tile's base | 0x02-0x03, 0x1d | `unknown_06`, `unknown_21` |
| TILE (0x80), the tile's own | 0x76-0x77 | the padding at 0xce |

## What the game reads

The readers by what they read:

- **A new city's order** (`City+0x4c`, the id of what it builds). The order's
  setter (0x004afab0, `(type, id)`) returns at once when the type and the id
  are what the city has: the city's set-up writes the type first, so for the
  city's first order the id it compares with is the heap's. Where that dword
  happens to be the id the city is given, the setter returns without setting
  the order; otherwise it keeps the old id (in `ebx`) for what follows. The
  order's getters (0x00437e30, 0x004acd70, 0x0055e5e0) read it in the same
  set-up. The rewrite's set-up sets `order.id` to `-2` ("no order yet",
  `docs/re/departures.md`, "A new city's order"), so nothing reads unset heap
  bytes and a later heap has nothing to keep for it.
- **A new city's tiles' yields** (`City+0x1c8` to `+0x1d0`). The new city's
  set-up (0x004acf40) and the yields' update (0x004b10f0, 0x004b05d0,
  0x004b07c0) compute the city's yields from them before the tiles' yields
  are counted, and no saved yield differs with the poison: the counting
  overwrites them, and what was computed from them, before the runs save.
- **A new city's owner** (`City+0x28`). The corruption of a city
  (0x004b1190) counts its owner's cities nearer the capital than it over the
  city list (0x004b1660), which holds a new city from `player_create_city`'s
  insertion on, before its set-up (0x004ae2a0) gives it an owner: the city
  whose area held the new city's tile stops working it and recomputes its
  yields in between (`pacific`). Where the heap's byte is that city's owner,
  the new city's x and y, unset too, may count it. The rewrite gives the
  new city no player until its set-up (`docs/re/departures.md`, "A new
  city's owner before its set-up"), so a later heap has nothing to keep for
  it.
- **A new city's teleports** (`City+0x36c`), which nothing sets until the
  city's first upkeep (0x004be999) and `city_can_teleport` (0x004c0f00)
  compares: no run teleports, but a save made before the upkeep keeps the
  heap's dword (`pacific`'s, `pbem`'s). The rewrite's set-up sets it to 0
  (`docs/re/departures.md`, "A new city's teleports"), and the golden master
  leaves out of a save a count that only the heap's dword can be
  (`save.rs`'s `NEVER_SET`).
- **A new unit's state** (`Unit+0x64`). set_state (0x005b3040, `(state)`)
  returns at once when the state is the one asked for, and later compares it
  with the go-to's (0x10); the unit's spawning (`unit_init`, 0x005bb9e0) calls
  it before anything sets the state. Where the dword happens to be 0,
  `set_state(0)` returns early and skips resetting the unit's animation to idle
  (`unit_init` already sets `goto_x`, `goto_y`, `path_length`, `job` and
  `job_progress`; `path`'s bytes reach saves because `path[0x100]` is never
  zeroed). Where it is 0x10, a unit of the screen player takes the go-to's
  branch. The rewrite's `unit_init` sets `state` to `-1` ("no state yet",
  `docs/re/departures.md`, "A new unit's state") before calling `set_state(0)`,
  so nothing reads unset heap bytes and a later heap has nothing to keep for it.
- **A Civilopedia section's head's chosen row** (`+0x134`). The list's
  callback of a choice (0x004d5ed0) compares the row's entry with it at
  0x004d5ee4, and for the first choice in a head never left it is the
  heap's: the constructor (0x004d5c30) does not set it. Where it happens to
  be the row's entry, the list closes and the entry opens. The hand-written
  constructor sets it to none (`docs/re/departures.md`, "A section's head's
  chosen row"), so a later heap has nothing to keep for it.

The others don't depend on what they read:

- **string's last dword**: `strlen`, `strcpy`, `strcat` and `strchr` read a
  string a dword at a time, and so the bytes after its NUL in its last
  dword; what they return does not depend on them;
- **overwritten**: `and m, 0` and `or m, -1`, which replace what they read
  (the C runtime's start-up, `fgets`' terminator);
- **copy**: the bytes copied to another object or a temporary (the CITY
  read's copy of the improvements' DataIO header at 0x004bc2f1, the date's
  copy at 0x004f4c86, and the TILE record's write at 0x005d984f), all copying
  `DataIO::last_error` (`+0x04`), which nothing in the game ever reads before
  a failed `DataIO` operation writes it;
- **masked**: a read that changes some bits and keeps the others, which keep
  what the heap held until the field is written whole: a new terrain record's
  flags at `+0xe8` (0x005e8bc8, `flags &= ~0xf`, where only bits 0 and 1 are
  ever read and `terrain_read` overwrites the whole dword), and a new tile's
  `tile_base_reset` calls to `clear_flags` (0x005eab4c) and `terrain_flags`
  (0x005ea4e0) before `tile_base_reset` zeroes all three `flags` dwords and
  calls `set_terrain_at` (with `tile_base_vtable` active, so the virtual
  `set_terrain` on a stale flood-plain match only writes `flags[terrain]`,
  which is immediately zeroed); none decides behaviour on any path;
- **saved**: DCL's memcpy, from the save's buffer into
  the compressor's window: the compressed save holds the bytes, as the
  uncompressed one does;
- **written to a file**: the HLE's writes of a file from guest memory (an
  autosave's mapped view, WriteFile), which take the bytes of the saves.

`tools/tester/data/heap-reads.toml` records the classes that the instruction
alone does not give.

## jgl.dll's debug heap

jgl.dll links MSVC 6's debug C runtime. Every allocation of it, `malloc` and
`operator new` and the runtime's own, goes through `_heap_alloc_dbg`
(0x1004e1c0), which takes `size + 0x24` bytes of a heap of jgl's own
(`HeapAlloc` on the `HeapCreate` of `_heap_init`, 0x10056be0; `__heap_select`
picks no small-block heap): a header of 0x20 bytes whose last four are a
guard, the block, and a guard of four bytes. It fills the guards with 0xFD
and the block with 0xCD (`_bNoMansLandFill`, `_bCleanLandFill`: 0x1006c5f4,
0x1006c5f6, which no instruction writes), and every free goes through
`_free_dbg` (0x1004ec00), which fills the whole of it with 0xDD
(`_bDeadLandFill`, 0x1006c5f5) before `HeapFree`. So what jgl's code reads of a
block it never wrote is a constant, wherever the block is.

The audit follows it by jgl/overrides.toml's names of these functions
(`crt_heap_alloc_dbg`, `crt_free_dbg`, and those that only call them, as
`heap_functions` in tools/tester/crates/recomp/src/emit.rs lists): a block is
unset from `_heap_alloc_dbg`'s return, after its fill, its header and guards
are the heap's own (*own*, at offsets below 0 and from the block's size), and
all of it is freed from `_free_dbg`'s return, after its fill. The heap poison
fills what `_heap_alloc_dbg` hands out over its 0xCD, so that it gives the
experiment another clean-land fill, and does nothing at `_free_dbg`, whose
0xDD the runtime writes after the poison's place at the free's start, and
whose block holds `HeapFree`'s links by its end; whether a freed byte matters
is the audit's freed reads. `CIV3R_HEAP_AUDIT_POISON_SITES=10000000-10080000`
poisons jgl's blocks alone, as their sites are jgl's code.

Over the stack audit's 165 sessions, jgl's code reads two fields of a new
block that nothing wrote, both of a surface: its `bits` (+0x24), in
`create`'s comparison of a 0×0 create of 0 bits (0x1000183d, called from
0x005fc761, in 33 sessions), and its `colours_serial` (+0x78), in
`set_palette` (0x10001cb4, in every session). No read is of a freed
byte or of the heap's own, and none of a palette's or a sprite's. With jgl's
blocks poisoned with 0xa5 and with 0x00, every session plays as before, with
the same value and screen hashes and saves. The host's reads of jgl's blocks
are not the audit's (host code is not watched): `CreateDIBSection`'s of an
8-bit surface's colour table (`platform::surface::create`'s now), and, when
the audit ran, the HLE's of a DEVMODEA record's size and of the global
palette's LOGPALETTE, which the platform no longer reads.

In the hand-written build jgl's code takes nothing of the debug heap: its
four functions are the platform's (jgl/crt.cpp), on the same zeroed
allocator, whose blocks are
zeros until written, so that every such read takes nothing set
(docs/re/departures.md, "jgl.dll's new blocks"); the constructor gives a new
surface's `colours_serial` a value that no palette's serial number is, as
0xcdcdcdcd is not (jgl/surface.cpp). The build without overrides, and the
audit's, keep the debug heap.
