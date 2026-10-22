# The map in Civ3Conquests.exe

The map object and its tiles, as far as `civ3/include/civ3/game/map.h`
declares them: the fields that the coordinate helpers
(`civ3/game/map.cpp`) use, and the tiles, whose constructor, resets and
records are hand-written in `civ3/game/tile.cpp`. Addresses are Steam's, then GOG's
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

A tile is 0xdc bytes, the same layout in both releases
(`civ3/include/civ3/game/map.h`): its constructor writes up to 0xd8, the
map's allocator makes them with `new 0xdc`, and the static dummy tile is
followed by the next global at 0xdc. It is a class derived from a base of
its own (the base's vtable has the same 77 slots, 11 of which the tile
overrides) and from DataIO, at 0x3c (`docs/re/saves.md`, "Records"), laid
out flat as MSVC laid them out. The base's fields, 0x04 to 0x3b, are the
terrain and what is on the tile; the tile's own, 0x58 to 0xdb, the players'
view of it. Every tile method is virtual, and game code calls them through
the vtable; the tile's own code reads and writes its fields directly. The
code is the same in both releases but for the constructor's scheduling,
and the offsets were checked in all 12800 tiles of the benchmark save,
loaded, in both.

| | Steam | GOG |
|---|---|---|
| the tile's vtable (77 slots), its DataIO's (5), its base's (77) | 0x0068d274, 0x0068d260, 0x0068d730 | 0x006701c8, 0x006701b0, 0x00670690 |
| constructor (thiscall, returns `this`), its exception handler | 0x005e8f70, 0x00680748 | 0x005d9aa0, 0x006623d8 |
| destructor (puts the vtables back, removes the effect, then DataIO's and the base's) | 0x005e9d40 | 0x005da7d0 |
| the base's constructor, reset (thiscall, `ret 4`), set_terrain_at (`ret 0xc`), destructor | 0x005f90a0, 0x005f90f0, 0x005f9190, 0x005f90e0 | 0x005e9850, 0x005e98a0, 0x005e9940, 0x005e9890 |
| the records' size, write, read (the DataIO's vtable, slots 4, 2 and 3; thiscall on the DataIO) | 0x005e9010, 0x005e91d0, 0x005e9080 | 0x005d9b30, 0x005d9cf0, 0x005d9ba0 |
| the dummy tile, which tile by index returns outside the map | 0x00cccb98 | 0x00caa330 |
| its static initialiser, destructor thunk | 0x005e08d0, 0x005e08f0 | 0x005d1670, 0x005d1690 |
| `tile_record_version`: the version of the first tile record read, -1 before (set by 0x005e8a40, Steam) | 0x00cccb90 | 0x00caa32c |
| `tile_map`: the map, which the tiles' methods ask for rules and tell of terrain changes (set by 0x005f9e50, Steam) | 0x00ccd08c | 0x00caa830 |
| `tile_effects`: the animated effects, and their remove (thiscall `(effect, 1)`, `ret 8`), which the tile's reset, read and destructor call | 0x00a490b8, 0x004f89d0 | 0x00a268b8, 0x004ef9f0 |

The constructor calls the base's constructor, which sets the base's vtable
and calls the base's reset with the ocean's terrain (13), then DataIO's
constructor on 0x3c, sets both vtables and `effect` to 0, and gives the
DataIO the FOURCC `mmioStringToFOURCCA("Tile", MMIO_TOUPPER)`, "TILE". The
base's reset is where the base's fields are set, through the vtable that
is in the object when it runs (the base's in the constructor, the tile's
when the tile's reset calls it): `set_stage(6)` (which stores 0, as it
does any value but 2 to 4), no rivers, `clear_flags(features, 0x0f000000,
-1, -1)`, a flood plain set to desert, then every base field below, the
version 6, `set_terrain_at(type, -1, -1)` and `set_unknown_34(0)`. The
map's allocator (slot 0 of its vtable) calls each new tile's reset (slot
0x12c) with 13, which clears the tile's own fields too and removes its
effect.

| Field | Offset | Type | What |
|---|---|---|---|
| `vtable` | 0x00 | ptr | the tile's; the base's while its constructor runs |
| `rivers` | 0x04 | uint8 | bits that `add_rivers` sets and `clear_rivers` clears, removing the river with the last **[guess: one per edge]**; 0 for none |
| `territory` | 0x05 | uint8 | the player whose territory it is: 0 to 7 in the benchmark, 0 on half the tiles |
| `unknown_06` | 0x06 | int16 | nothing of the tile's writes it; in the record |
| `resource` | 0x08 | int32 | a GOOD record's index (26 values in the benchmark), or -1 |
| `unit` | 0x0c | int32 | the id of a unit on it (412 values in the benchmark), or -1; the read sets -1 |
| `art` | 0x10 | int32 | 0 from reset; 533 values in the benchmark, such as 0x51f **[guess: the terrain art, sheet << 8 \| sprite]** |
| `old_flags` | 0x14 | uint32 | a record before version 4 holds the flags here, which `upgrade` splits into `flags` |
| `barbarian_tribe` | 0x18 | int16 | -1, or 0x4b where `add_improvement` adds a camp **[guess: the camp's tribe]** |
| `city` | 0x1a | int16 | the id of the city on it (280 values in the benchmark, its cities), or -1 |
| `building` | 0x1c | int16 | the id of the colony, airbase, radar tower or outpost on it (`building_owner` looks it up in their lists), or -1 |
| `landmass` | 0x1e | int16 | its landmass, a CONT record's index (26 values in the benchmark, which has 26) |
| `version` | 0x20 | int8 | the record's version, 6 as written (below); `set_stage` stores 2 to 4 here too, and 0 for any other value |
| `unknown_21` | 0x21 | uint8 | nothing of the tile's writes it; in the record |
| `unknown_22` | 0x22 | int16 | -1 from reset |
| `unknown_24` | 0x24 | int32 | 0 from reset and wherever a city, a building, a camp or a goody hut is added |
| `flags` | 0x28 | uint32[3] | indexed by the flag methods' `kind`: the overlays (below), the terrain (the type in bits 12 to 15, the base in 8 to 11) and the features (bits 15 to 31: the rivers' are 24 to 27, a pine forest's 21, a snowcap's 20, a landmark's 29) |
| `unknown_34` | 0x34 | int32 | 0 from reset, and from the upgrade of a record before version 5 |
| `unknown_38` | 0x38 | int32 | 0 from reset; not in the records |
| `io` | 0x3c | DataIO | "TILE" |
| `explored` | 0x58 | uint32 | a bit per player **[guess: who has seen it]**: 0x1ee, 0x1fe and 0x1ff on most tiles of the benchmark |
| `visible` | 0x5c | uint32[3] | bits per player that `get_overlays` tests, with `visible_too`, for whether the player sees the tile now **[guess: by unit, by city and otherwise]** |
| `unknown_68` | 0x68 | uint32 | 0 from the tile's reset; 0x1ffffff on half the tiles of the benchmark |
| `city_area` | 0x6c | int16 | the id of the city whose area it is in, or -1: `set_resource` and `set_terrain_at` update that city |
| `connected_city` | 0x6e | int16[32] | per player, -1 from the tile's reset **[guess: the city it is connected to]** |
| `seen_overlays` | 0xae | uint8[32] | per player, the overlays' low byte as the player last saw them, which `get_overlays` gives a player out of sight |
| | 0xce | 2 bytes | padding, in the record (stale heap bytes in some tiles) |
| `visible_too` | 0xd0 | uint32 | a bit per player, with `visible` |
| `unknown_d4` | 0xd4 | uint32 | 0 from the tile's reset |
| `effect` | 0xd8 | ptr | an animated effect on the tile, or 0: the tile's reset, its read and its destructor remove it from `tile_effects`; not in the records |

The overlays' bits, as their methods name them: 0 road, 1 railroad, 2 mine,
3 irrigation, 4 fortress, 5 goody hut, 6 pollution, 7 barbarian camp, 8
craters, 28 barricade, 29 airfield, 30 radar tower, 31 outpost. The
benchmark's overlays are 0, 1, 3, 5, 7, 9 and 0xb on nearly every tile:
roads, railroads and mines or irrigation, never both. The terrain types are
the TERR records' order: desert, plains, grassland, tundra, flood plain,
hills, mountains, forest, jungle, marsh, volcano, coast, sea and ocean (0
to 13); the base is the land or water type under a terrain that has one.

### Records

The tile is four records under its FOURCC, written and read one after the
other by the DataIO's methods (`set_block`, then the base's `write` or
`read`):

| | Block | Bytes |
|---|---|---|
| 1 | 0x04 to 0x27 (`set_block(+0x04, +0x24, 4)`) | 0x24 |
| 2 | `flags` (`(+0x28, +0x28, 0xc)`) | 0x0c |
| 3 | `unknown_34` | 4 |
| 4 | 0x58 to 0xd7 (`(+0x58, +0xd4, 4)`) | 0x80 |

The size adds up the four records with their headers (0xd0). The write
writes them one after the other and returns the bytes written up to the
first that fails (0 if the first does). The read:

1. reads the first record; 0 if it fails. Before the save format 0x16, the
   version is 0.
2. The first tile read decides the version of all: if `tile_record_version`
   is -1, it becomes the tile's version (0 for a negative one); otherwise
   a tile of another version is given it.
3. From version 3 the second record, from version 5 the third; 0 if one
   fails.
4. Removes the effect, if any; from version 6 in a saved game before minor
   8, skips 12 bytes.
5. Calls `upgrade(old_format)` (slot 5, directly) with the scenario's
   `old_format` (`docs/re/bic.md`): for a version before 5 `unknown_34` is
   0; for a version before 4, or with `old_format`, `old_flags` is split
   into the three flags (with `old_format` also the terrain types 11 and
   10 become 13 and 12, and 9 becomes coast); the version
   becomes 6.
6. Reads the fourth record (0 if it fails), sets `unit` to -1 and returns
   the bytes read.

### The vtable

Each slot is a thiscall method. Those the tile overrides are noted with
the base's; the base's of the others are the tile's. `player` is the
player who looks, 0 for what is there: the tile's `get_overlays` answers a
player out of sight with `seen_overlays`, and the has_ methods of overlays
go through it. Bool results are in al, ids and words in ax.

| Slot | Method | Steam / GOG | What |
|---|---|---|---|
| 0x000 | `terrain_flags` | 0x005f9d30 / 0x005ea4e0 | () -> flags[terrain] |
| 0x004 | `set_land_base` | 0x005f9d40 / 0x005ea4f0 | (type): the base, a land type below flood_plain, else grassland |
| 0x008 | `set_water_base` | 0x005f9d90 / 0x005ea540 | (type): the base, a water type, else coast below it, ocean above |
| 0x00c | `set_terrain` | 0x005f9e00 / 0x005ea5b0 | (type), or `any` for the base |
| 0x010 | `scalar_deleting_destructor` | 0x005e8ff0 / 0x005d9b10 (the base's: 0x005f90c0 / 0x005e9870) | (flags) |
| 0x014 | `upgrade` | 0x005f9c60 / 0x005ea410 | (old_format): after reading a record of an older version |
| 0x018 | `has_airfield` | 0x005f9e60 / 0x005ea610 | (player) -> bool |
| 0x01c | `has_camp` | 0x005f9e80 / 0x005ea630 | (player) -> bool |
| 0x020 | `has_feature_23` | 0x005f9ea0 / 0x005ea650 | () -> bool, bit 23 of the features |
| 0x024 | `stage` | 0x005f9eb0 / 0x005ea660 | () -> `version` where it is 2 to 4, else 0 [what for: not known] |
| 0x028 | `in_stage` | 0x005f9ed0 / 0x005ea680 | () -> bool, `version` is 2 to 4 |
| 0x02c | `set_stage` | 0x005f9ef0 / 0x005ea6a0 | (v): `version` = v where it is 2 to 4, else 0 |
| 0x030 | `is_pine_forest` | 0x005f9f80 / 0x005ea730 | () -> 0 or 1, forest with bit 21 of the features |
| 0x034 | `has_fortress` | 0x005f9fb0 / 0x005ea760 | (player) -> bool |
| 0x038 | `has_barricade` | 0x005f9fd0 / 0x005ea780 | (player) -> bool |
| 0x03c | `has_goody_hut` | 0x005f9ff0 / 0x005ea7a0 | (player) -> bool |
| 0x040 | `is_hills_or_mountains` | 0x005fa010 / 0x005ea7c0 | () -> 0 or 1 |
| 0x044 | `has_irrigation` | 0x005fa040 / 0x005ea7f0 | (player) -> bool |
| 0x048 | `has_mine` | 0x005fa060 / 0x005ea810 | (player) -> bool |
| 0x04c | `has_outpost` | 0x005fa080 / 0x005ea830 | (player) -> bool |
| 0x050 | `has_pollution` | 0x005fa0d0 / 0x005ea880 | (player) -> bool |
| 0x054 | `has_craters` | 0x005fa0f0 / 0x005ea8a0 | (player) -> bool |
| 0x058 | `has_pollution_or_craters` | 0x005fa0a0 / 0x005ea850 | (player) -> 0 or 1 |
| 0x05c | `has_railroad` | 0x005e9630 / 0x005da0d0 (the base's: 0x005fa110 / 0x005ea8c0) | (player) -> bool; a tile's own counts the city's or building's on it |
| 0x060 | `has_river` | 0x005fa130 / 0x005ea8e0 | () -> 0 or 1 |
| 0x064 | `has_road` | 0x005e9540 / 0x005d9ff0 (the base's: 0x005fa140 / 0x005ea8f0) | (player) -> bool; as has_railroad |
| 0x068 | `has_building` | 0x005fa160 / 0x005ea910 | () -> bool |
| 0x06c | `has_feature_16` | 0x005fa180 / 0x005ea930 | () -> bool |
| 0x070 | `has_feature_15` | 0x005fa190 / 0x005ea940 | () -> bool |
| 0x074 | `is_snowcapped` | 0x005fa1a0 / 0x005ea950 | () -> 0 or 1, mountains with bit 20 of the features |
| 0x078 | `is_landmark` | 0x005fa1d0 / 0x005ea980 | () -> 0 or 1, bit 29 of the features |
| 0x07c | `set_landmark` | 0x005fa1e0 / 0x005ea990 | (bool) |
| 0x080 | `has_feature_19` | 0x005fa210 / 0x005ea9c0 | () -> bool |
| 0x084 | `has_radar` | 0x005fa220 / 0x005ea9d0 | (player) -> bool |
| 0x088 | `has_unknown_22` | 0x005fa260 / 0x005eaa10 | () -> bool, unknown_22 is not -1 |
| 0x08c | `is_water` | 0x005fa280 / 0x005eaa30 | () -> 0 or 1, coast, sea or ocean |
| 0x090 | `get_unknown_24` | 0x005fa2b0 / 0x005eaa60 | () -> unknown_24 |
| 0x094 | `get_rivers` | 0x005fa2c0 / 0x005eaa70 | () -> rivers, in al |
| 0x098 | `get_territory` | 0x005fa2d0 / 0x005eaa80 | () -> territory, in al |
| 0x09c | `get_resource` | 0x00406310 / 0x00405d00 | () -> resource |
| 0x0a0 | `get_unit` | 0x005064c0 / 0x005eaa90 | () -> unit |
| 0x0a4 | `get_art` | 0x005fa2e0 / 0x005eaaa0 | () -> art |
| 0x0a8 | `get_overlays` | 0x005eb820 / 0x005dc300 (the base's: 0x005fa2f0 / 0x005eaab0) | (player) -> the overlays as the player knows them (a byte if out of sight) |
| 0x0ac | `get_features` | 0x005fa300 / 0x005eaac0 | () -> flags[features] |
| 0x0b0 | `get_barbarian_tribe` | 0x005fa310 / 0x005eaad0 | () -> barbarian_tribe, in ax |
| 0x0b4 | `get_city` | 0x005fa320 / 0x005eaae0 | () -> city, in ax |
| 0x0b8 | `get_landmass` | 0x005fa330 / 0x005eaaf0 | () -> landmass, in ax |
| 0x0bc | `get_building` | 0x005fa340 / 0x005eab00 | () -> building, in ax |
| 0x0c0 | `get_unknown_22` | 0x005fa350 / 0x005eab10 | () -> unknown_22, in ax |
| 0x0c4 | `base_terrain` | 0x005fa360 / 0x005eab20 | () -> bits 8 to 11 of the terrain |
| 0x0c8 | `terrain_type` | 0x005fa370 / 0x005eab30 | () -> bits 12 to 15 of the terrain |
| 0x0cc | `clear_flags` | 0x005e9950 / 0x005da3e0 (the base's: 0x005fa380 / 0x005eab40) | (kind, mask, x, y); a tile's own updates the map's display at (x, y) |
| 0x0d0 | `clear_rivers` | 0x005fa3b0 / 0x005eab70 | (mask): remove_river once none is left |
| 0x0d4 | `remove_river` | 0x005fa3d0 / 0x005eab90 | (): rivers and their features, and a flood plain becomes desert |
| 0x0d8 | `set_art` | 0x005fa410 / 0x005eabd0 | (v) |
| 0x0dc | `set_barbarian_tribe` | 0x005fa420 / 0x005eabe0 | (v) |
| 0x0e0 | `set_flags` | 0x005e9810 / 0x005da2a0 (the base's: 0x005fa430 / 0x005eabf0) | (kind, mask, x, y); as clear_flags |
| 0x0e4 | `set_city` | 0x005fa4d0 / 0x005eac80 | (id): unknown_24 = 0 for one that is not -1 |
| 0x0e8 | `set_landmass` | 0x005fa4f0 / 0x005eaca0 | (v) |
| 0x0ec | `set_resource` | 0x005e9760 / 0x005da1f0 (the base's: 0x004041d0 / 0x00403cc0) | (v); a tile's own updates the city whose area it is in |
| 0x0f0 | `set_unknown_24` | 0x005fa500 / 0x005eacb0 | (v) |
| 0x0f4 | `add_rivers` | 0x005fa510 / 0x005eacc0 | (mask): a desert becomes a flood plain |
| 0x0f8 | `set_building` | 0x005fa540 / 0x005eacf0 | (id): as set_city |
| 0x0fc | `get_unknown_34` | 0x005eb6d0 / 0x005dc170 | () -> unknown_34 |
| 0x100 | `set_unknown_34` | 0x005eb6e0 / 0x005dc180 | (v) |
| 0x104 | `set_unit` | 0x005fa560 / 0x005ead10 | (id) |
| 0x108 | `set_territory` | 0x005fa570 / 0x005ead20 | (player) |
| 0x10c | `set_unknown_22` | 0x005fa580 / 0x005ead30 | (v) |
| 0x110 | `has_improvement` | 0x005f9320 / 0x005e9ad0 | (which, 0 to 0x11) -> bool, through the has_ methods for player 0 |
| 0x114 | `city_owner` | 0x005e9370 / 0x005d9e90 (the base's: 0x005f9300 / 0x005e9ab0) | () -> the owner of the city on it, or -1; the base's -1 |
| 0x118 | `building_owner` | 0x005e93d0 / 0x005d9ef0 (the base's: 0x005f9310 / 0x005e9ac0) | () -> the owner of the building on it, or -1; the base's -1 |
| 0x11c | `terrain_rule_70` | 0x005f9250 / 0x005e9a00 | () -> from the TERR record's 0x70 [what: not known] |
| 0x120 | `terrain_rule_74` | 0x005f92b0 / 0x005e9a60 | () -> from the TERR record's 0x74 [what: not known] |
| 0x124 | `add_improvement` | 0x005f94e0 / 0x005e9c90 | (which, 1 to 0x11) |
| 0x128 | `set_terrain_at` | 0x005e9270 / 0x005d9d90 (the base's: 0x005f9190 / 0x005e9940) | (type, x, y): set_*_base and set_terrain, and the map told |
| 0x12c | `reset` | 0x005eb7a0 / 0x005dc280 (the base's: 0x005f90f0 / 0x005e98a0) | (type): the tile's fields, then the base's (tile_base_reset) |
| 0x130 | `remove_improvement` | 0x005f9660 / 0x005e9e10 | (which, 0 to 0x11) |

The tile's `has_road` and `has_railroad` say that a city's or a colony's
tile has none where its owner (`city_owner`, `building_owner`) lacks the
tech that the road's or railroad's worker job requires (the TFRM records 3
and 4 at 0x48, through the owner's `has_tech`, 0x0056d5a0 / 0x00561440,
`docs/re/players.md`); otherwise
they test the overlays. The tile's `clear_flags` and `set_flags` also
update the minimap at (x, y) and the city whose area the tile is in, and
redraw the tiles around (x, y) for a mask with bit 6. The players' enemy
scan (`docs/re/players.md`), which the path search (#63) calls, calls
`get_landmass` (0xb8) and `has_camp` (0x1c).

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

## Distances, neighbours and lookups

The leaves under the game's queries on tiles, units, players and cities
(#108). All are the same instructions in both releases but for addresses
and GOG's `add r, r` for Steam's `shl r, 1` (and one redundant `cmp` less
in GOG's distance). They are hand-written at `native`: the map's in
`civ3/game/map.cpp`, the lookups in `civ3/game/id_list.cpp` and
`civ3/game/unit.cpp`, the trade network's test in
`civ3/game/trade_net.cpp` and the wonder's city in `civ3/game/game.cpp`.

| Function | Steam | GOG | Convention |
|---|---|---|---|
| `neighbor_offset(n, int* dx, int* dy)`: the offset of the n-th tile around a tile (below) | 0x005f66a0 | 0x005e6e50 | cdecl |
| `map_distance_x(x1, x2)`: `\|x1 - x2\|`, or with bit 0 of the wrap flags and more than `width / 2` of it, `width` less it | 0x00443cc0 | 0x00441ed0 | thiscall, `ret 8` |
| `map_distance_y(y1, y2)`: the same with bit 1 and `height` | 0x00439520 | 0x00437970 | thiscall, `ret 8` |
| `map_distance(x1, y1, x2, y2)`: the moves between two places (below) | 0x00439480 | 0x004378d0 | thiscall, `ret 0x10` |
| `city_at(x, y)`: the city at (x, y), or 0 | 0x00579c40 | 0x0056d2c0 | cdecl |
| `id_list_object(id)`: `IdList::object` (`docs/re/cities.md`, "The city list") | 0x0047d8f0 | 0x00437870 | thiscall, `ret 4` |
| `tile_units_get(slot, int* next)`: a unit on a tile, and the next one's slot (below) | 0x004283c0 | 0x00426c80 | thiscall, `ret 8` |
| `trade_net_connected(City* a, City* b, player)`: whether two cities are connected, in al (below) | 0x0058bdb0 | 0x0057f0a0 | thiscall, `ret 0xc` |
| `game_wonder_city(building)`: `per_building_1[building]` of the game, the id of the city that has the wonder | 0x00543650 | 0x00539030 | thiscall, `ret 4` |

Callers pass the map (0x009e9b6c / 0x009c736c) to the distances, the
tile units' list (0x00a755d0 / 0x00a52dd4) to `tile_units_get` and the game
(0x00a74e50 / 0x00a52658) to `game_wonder_city`, whose callers look the
result up in the city list. The differences are taken with wrapping
arithmetic, made positive by `cdq; xor; sub` (so INT32_MIN stays itself),
and halved by `cdq; sub; sar`, towards zero; nothing checks an index.
What they leave in ecx and edx no run reads (`tools/recomp/data/kept.json`),
but for the upper half of edx after GOG's `game_wonder_city`, which never
writes edx: its callers' value passes through it, and the hand-written one
leaves it too. `neighbor_offset`'s callers read nothing of eax
(`returns = "none"`).

**The tiles around a tile.** `neighbor_offset` numbers the tiles around
one in rings: ring r, from n = (2r - 1)^2 to (2r + 1)^2 - 1, is the 8r tiles
r moves away, a diamond with its corners at (0, -2r), (2r, 0), (0, 2r) and
(-2r, 0). With p = n - (2r - 1)^2 + 1, from 1 to 8r, the first ring (n 1 to
8) goes round clockwise from (1, -1), through the corners, and ends at the
north one, (0, -2); the others go round their four sides clockwise from the
tile after the north corner, (1, 1 - 2r), and then the corners, north,
east, south and west, which are p = 8r - 3 to 8r. n = 0 gives (0, 0), a
negative n (n, n). The ring is found by counting r up until (2r + 1)^2 is
above n, a square that overflows past 46339^2 - 1, above which the loop
never ends. The enemy scan (`docs/re/players.md`) asks for n from 1 up to
its count of neighbours.

**The distance** is, with dx and dy the two coordinates' distances (as
`map_distance_x` and `map_distance_y`, made positive again after the wrap),
`max(dx, dy) - ((dx + dy) / 2 - min(dx, dy) + 1) / 2`: one tile along a
diagonal is 1 along both coordinates, one along an axis 2 along one of
them, as the diamond map's tiles are.

**The tile units.** A tile's `unit` is a slot of the tile units' list,
which is laid out as an id list but whose slots hold `{next, unit}`, with
`no_unit` (-1) after the list's fields (`civ3/include/civ3/game/unit.h`).
`tile_units_get` returns the slot's unit and writes its `next` through the
pointer, if any; for a slot outside the slots (none, below 0 or above
`last`) it writes -1 and returns `no_unit`. A slot within them is taken as
it is, free or not. The walks of a tile's units call it for the tile's
`unit` and go on through `next` with copies of it inlined, until a unit of
-1 (55 million calls over the golden master's sessions).

**The trade network's test** reads `connections[a.id][b.id]`
(`civ3/include/civ3/game/trade_net.h`), a bit per player, without checking
the ids: for a player of -1 the bit of either city's owner, otherwise the
player's, both shifted modulo 32 as `shl` does. No city (either null) is
connected to none, and a city to itself. The result is a bool in al: where
a city is null or the two are the same the original sets only al, and
leaves the rest of eax as it finds it, but its callers read only al
(`overrides.toml`'s `returns = "al"`, which the recompiler checks against
`registers.py`'s reads).
