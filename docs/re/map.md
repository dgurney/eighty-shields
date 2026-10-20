# The map in Civ3Conquests.exe

The map object and its tiles, as far as `civ3/include/civ3/game/map.h`
declares them: the fields that the coordinate helpers
(`civ3/game/map.cpp`) use. Addresses are Steam's, then GOG's
(`docs/re/gog.md`). **[guess]** marks inference;
everything else is read from the code of both releases, and the offsets
were checked in the running game of both, with the benchmark save loaded
(a 160 x 160 map with 12800 tiles).

## The object

The map is not an object of its own: it is the scenario's member at 0x3e64
(`docs/re/bic.md`), to the scenario's end, and the scenario's constructor
(0x004d0f20 / 0x004c92d0) constructs it, the map constructor's only caller.
Every call of the helpers below passes it in ecx.

| | Steam | GOG |
|---|---|---|
| the map (scenario + 0x3e64) | 0x009e9b6c | 0x009c736c |
| its vtable (36 slots), and its base's | 0x0068d1d0, 0x0068d86c | 0x00670120, 0x006707d0 |
| constructor, base constructor | 0x005e7e10, 0x006038f0 | 0x005d8990, 0x005f3a80 |
| base destructor (the scenario's destructor 0x004d1150 / 0x004c9500 inlines the map's) | 0x00603a90 | 0x005f3c10 |
| the tile allocator (vtable slot 0, thiscall, `ret 4`) | 0x00603b40 | 0x005f3cc0 |
| the WMAP section's reader | 0x00604030 | 0x005f41b0 |

Its size is 0x21104 to 0x21124 bytes: from 0x3e64 to the scenario's end,
where the next global starts (0x00a0ac90 / 0x009e8490), less the
scenario's padding, if any. The layout declares it up to the wrap flags
(`partial`).

| Field | Offset | Type | What |
|---|---|---|---|
| `vtable` | 0x000 | ptr | |
| `tile_count` | 0x040 | uint16 | the tiles in `tiles`. The allocator and the base constructor write it as a word, and it is read zero-extended (`movzx`, or a dword masked with 0xffff) or compared as a word (`cmp r16`, `jbe`); tile by index compares the zero-extended count signed, which is the same. Nothing reads or writes 0x042 |
| `tiles` | 0x148 | `Tile**` | `tile_count` tile pointers, `new`ed by the allocator, or null; tile by index tests it |
| `height` | 0x154 | int32 | signed compares (in bounds, wrap y) |
| `width` | 0x168 | int32 | signed compares (wrap x); tile at (x, y) shifts it arithmetically |
| `wrap_flags` | 0x1f0 | uint32 | bit 0 wraps x, bit 1 wraps y (`test byte [ecx+0x1f0], 1` and `2`); WMAP reads the whole dword. The constructor sets 5, so bit 2 is set too: what it means is not known |

What else the constructor and WMAP's reader touch, not declared yet:
13 dwords at 0x04 to 0x34 (set to 1, and 0x34 to 2; the WCHR section
resets and reads them **[guess: the world's settings]**); 13 objects of
0x14 bytes at 0x44; an array of int32 at 0x14c whose length WMAP reads
first; dwords at 0x150, 0x158 to 0x164 and 0x1ec from WMAP; 32 dwords at
0x16c, set to -1 **[guess: start locations]**; at 0x1f4 an object with the
FOURCC `wrld` (vtable 0x0068d1bc / 0x0067010c), the record "WRLD" of a
saved game (`docs/re/saves.md`); objects at 0x218 and 0x234, the last at
least 0x20ed0 bytes. WMAP reads 0x14c, 0x150 to 0x168, 0x16c (0x80 bytes),
0x1ec and 0x1f0, in that order. The default width and height are
`clamp(100, 16, 362) & ~1`.

Tiles exist where `x + y` is even **[guess: Civ3's diamond map]**: a row has
`width / 2` of them, and the map of the benchmark save has
`160 / 2 * 160 = 12800`.

## Tiles

A tile is 0xdc bytes: its constructor (0x005e8f70 / 0x005d9aa0, vtable
0x0068d274 / 0x006701c8, FOURCC `Tile`) writes up to 0xd8, and the static
dummy tile is followed by the next global at 0xdc. The tiles are declared
by their size and vtable only.

| | Steam | GOG |
|---|---|---|
| the dummy tile, which tile by index returns outside the map | 0x00cccb98 | 0x00caa330 |
| its static initialiser, destructor thunk | 0x005e08d0, 0x005e08f0 | 0x005d1670, 0x005d1690 |

## The coordinate helpers

All are the same instructions in both releases (`recomp.match`).

| Function (`civ3/game/map.cpp`) | Steam | GOG | Convention |
|---|---|---|---|
| `map_tile`, tile by index: `tiles[index]` if `tiles` is set and `0 <= index < tile_count`, else the dummy tile | 0x005e0900 | 0x005d16a0 | thiscall, `ret 4` |
| `tile_at`, tile at (x, y): index `((width >> 1) * y + ((uint16)x >> 1)) & 0xFFFF` on the game's map, then tile by index; reads `width` at 0x009e9cd4 / 0x009c74d4 | 0x00439620 | 0x00437a70 | cdecl |
| `map_wrap_x`: with bit 0, `x < 0` gives `x + width` and `x >= width` gives `x - width`, once | 0x00428340 | 0x00426c00 | thiscall, `ret 4` |
| `map_wrap_y`: the same with bit 1 and `height` | 0x00428380 | 0x00426c40 | thiscall, `ret 4` |
| `map_in_bounds`: `0 <= x < width && 0 <= y < height` | 0x00428310 | 0x00426bd0 | thiscall, `ret 8` |

They are hand-written, with what later code reads of what each path leaves
(`tools/recomp/data/kept.json`): below the stack, the esi that tile by index
saves to compare with the count, and Steam's return address of tile at (x,
y)'s call; the wrap of y leaves y in edx on a map that wraps, and the height
in ecx where y is not negative, whose upper halves its callers read. (The
original's tile by index leaves `tiles` in edx, tile at (x, y) the map in
ecx, and the wrap of x what the wrap of y does, which nothing reads.)
Coordinates and indices are signed. In tile at (x, y) only bit 31 tells the
arithmetic shift of the width from a logical one, and no bit of the product
above 15 reaches the index, so for the index the shift could be either;
the 16 bits of x and of the index matter. The wraps add or subtract the size
once, so a coordinate twice the size or more, or below minus the size, stays
off the map.
