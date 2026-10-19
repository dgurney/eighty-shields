# The engine's memory helpers in Civ3Conquests.exe

The memory arena, `operator new(size, arena)` and the small wrappers of the
C runtime's allocator and string functions around them, as far as
`civ3/engine/memory.cpp` hand-writes them and
`civ3/include/civ3/engine/arena.h` declares the arena. Addresses are
Steam's, then GOG's (`docs/re/gog.md`). **[guess]** marks inference;
everything else is read from the code of both releases. Steam's functions
here are compiled without optimisation; GOG's compiler inlined the wrappers
into their callers, so GOG has only the arena's allocation and operator new
of this table.

## The functions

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

## The arena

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

## Objects in an arena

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
