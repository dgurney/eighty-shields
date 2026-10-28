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
scenario's padding, if any. The layout declares it up to the landmasses
(`partial`).

| Field | Offset | Type | What |
|---|---|---|---|
| `vtable` | 0x000 | ptr | |
| `world` | 0x004 | 0x34 bytes | the WCHR record (`WorldCharacteristics`), which its reader and write take as `this`: `aridity` to `final_age` (0x004 to 0x030), six world settings, each as chosen on the World Setup screen and as the map was made (climate, barbarians, landmass, ocean coverage, temperature, age; "Generation" below has their values), which the WCHR section's reader sets to 1 before it reads the record, `barbarian_activity` (0x010, the final one) what the barbarians' turn reads; and `world_size` (0x034), a WSIZ index, which the reader sets to 2 first |
| `tile_count` | 0x040 | uint16 | the tiles in `tiles`. The allocator and the base constructor write it as a word, and it is read zero-extended (`movzx`, or a dword masked with 0xffff) or compared as a word (`cmp r16`, `jbe`); tile by index compares the zero-extended count signed, which is the same. Nothing reads or writes 0x042 |
| `tiles` | 0x148 | `Tile**` | `tile_count` tile pointers, `new`ed by the allocator, or null; tile by index tests it |
| `resource_counts` | 0x14c | `int32*` | one per GOOD record **[community: C3X's name]**, or null: WMAP's reader frees it and allocates as many as the count it reads, and the write writes as many as the game's scenario's GOOD count |
| `unknown_150` | 0x150 | int32 | WMAP's first field after the resources' counts; the clear of the landmasses (0x005e8140 / 0x005d8cb0) sets -1, which the CONT section's reader puts back |
| `height` | 0x154 | int32 | signed compares (in bounds, wrap y) |
| `civ_distance`, `civ_count` | 0x158, 0x15c | int32 | as WSIZ's **[community: C3X's names]** |
| `unknown_160`, `unknown_164` | 0x160, 0x164 | int32 | **[community: 0x160 a tile count]** |
| `width` | 0x168 | int32 | signed compares (wrap x); tile at (x, y) shifts it arithmetically |
| `start_locations` | 0x16c | int32 x32 | -1 from WMAP's reset **[community: C3X's name]** |
| `seed` | 0x1ec | int32 | **[community: the map's random seed, C3X's name]** |
| `wrap_flags` | 0x1f0 | uint32 | bit 0 wraps x, bit 1 wraps y (`test byte [ecx+0x1f0], 1` and `2`); WMAP reads the whole dword. The constructor sets 5, so bit 2 is set too: what it means is not known |
| `unknown_210` | 0x210 | uint8 | a new city's replay entry is of kind 0 where it is set, else 1 (`docs/re/cities.md`, "Founding a city") |
| `continents` | 0x214 | `Continent*` | one CONT record of 0x28 bytes per landmass, by a tile's `landmass` (the map's slot 0x84 gives the one of an index, 0x00439600 / 0x00437a50, and slot 0x88 their count, `continent_count`): `is_land` (0x20) and `tile_count` (0x24), which the landmasses' search counts ("Generation"); the cities' queries compare the count with 20, as does the lake test of the map's 0x00603750 (`docs/re/cities.md`, "The queries") |
| `unknown_224`, `unknown_228` | 0x224, 0x228 | int32 | the clear of the landmasses sets 0 and -1 **[guess: the lowest and highest index of the landmasses in use]** |
| `unknown_230` | 0x230 | uint16 | where it is not 0, the count of the landmasses; else it is `unknown_228 - unknown_224 + 1` (`continent_count` in `map.h`, which the original inlines at some 40 places, the CONT section's writer among them) |

What else the constructor and WMAP's reader touch, not declared yet: 13
objects of 0x14 bytes at 0x44; at 0x1f4 an object with the FOURCC `wrld`
(vtable 0x0068d1bc / 0x0067010c), the record "WRLD" of a saved game
(`docs/re/saves.md`); objects at 0x218 and 0x234, the last at least
0x20ed0 bytes. WMAP reads 0x14c, 0x150 to 0x168, 0x16c (0x80 bytes), 0x1ec
and 0x1f0, in that order. The readers of the scenario's map sections (WCHR,
WMAP, TILE, CONT) and the writes of their records are hand-written
(`docs/re/bic.md`, "Loading and writing"); the WMAP record's write asks the
map's vtable's slot 0x8c (`Map::scenario_record`, 0x005e8570 / 0x005d90d0)
for the GOOD count: the slot hands its `(tag, index, void** out)` to the
game's scenario's record accessor, whatever map it is called on. The
constructor (0x005e7e10 / 0x005d8990) is the only code that sets the map's
vtable, and the scenario's constructor its only caller, so the game has one
map and that one vtable but while its base is constructed or destroyed.
The CONT records are landmasses of 0x28 bytes: a DataIO, the list-item
base's vtable at 0x1c (`item_vtable`), `is_land` at 0x20 and `tile_count`
at 0x24: the reset (0x005f0770 / 0x005e0f30, thiscall) takes whether the
landmass is water and sets `is_land` to its negation and the count to 0,
and the reader resets with 0, so a record read is land until it is read.
The default width and height are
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
| `rivers` | 0x04 | uint8 | a bit per direction of `neighbor_offset` modulo 8 (bit 0 the north): the odd ones a river along that edge, the even ones a river between the tile and the tile at that corner ("The lakes and the rivers"); `add_rivers` sets them and `clear_rivers` clears them, removing the river with the last; 0 for none |
| `territory` | 0x05 | uint8 | the player whose territory it is: 0 to 7 in the benchmark, 0 on half the tiles |
| `unknown_06` | 0x06 | int16 | nothing of the tile's writes it; in the record |
| `resource` | 0x08 | int32 | a GOOD record's index (26 values in the benchmark), or -1 |
| `unit` | 0x0c | int32 | the id of a unit on it (412 values in the benchmark), or -1; the read sets -1 |
| `art` | 0x10 | int32 | 0 from reset; 533 values in the benchmark, such as 0x51f: the terrain's art, the set << 8 \| the picture, which `map::choose_terrain_art` gives each tile ("The land's terrain") |
| `old_flags` | 0x14 | uint32 | a record before version 4 holds the flags here, which `upgrade` splits into `flags` |
| `barbarian_tribe` | 0x18 | int16 | -1, or 0x4b where `add_improvement` adds a camp **[guess: the camp's tribe]** |
| `city` | 0x1a | int16 | the id of the city on it (280 values in the benchmark, its cities), or -1 |
| `building` | 0x1c | int16 | the id of the colony, airbase, radar tower or outpost on it (`building_owner` looks it up in their lists), or -1 |
| `landmass` | 0x1e | int16 | its landmass, a CONT record's index (26 values in the benchmark, which has 26) |
| `version` | 0x20 | int8 | the record's version, 6 as written (below); `set_stage` stores 2 to 4 here too, and 0 for any other value |
| `unknown_21` | 0x21 | uint8 | nothing of the tile's writes it; in the record |
| `unknown_22` | 0x22 | int16 | -1 from reset |
| `unknown_24` | 0x24 | int32 | 0 from reset and wherever a city, a building, a camp or a goody hut is added |
| `flags` | 0x28 | uint32[3] | indexed by the flag methods' `kind`: the overlays (below), the terrain (the type in bits 12 to 15, the base in 8 to 11) and the features (bits 15 to 31: the rivers' are 24 to 27, a pine forest's 21, a snowcap's 20, a landmark's 29, a grassland's bonus shield 16, and 22 a tile that the terrain's fixes keep; "The land's terrain") |
| `unknown_34` | 0x34 | int32 | 0 from reset, and from the upgrade of a record before version 5 |
| `unknown_38` | 0x38 | int32 | 0 from reset; not in the records |
| `io` | 0x3c | DataIO | "TILE" |
| `explored` | 0x58 | uint32 | a bit per player who has explored it, which `players::reveal_tile` sets and counts (`docs/re/players.md`, "Sight"): 0x1ee, 0x1fe and 0x1ff on most tiles of the benchmark |
| `visible` | 0x5c | uint32[3] | a bit per player who sees it now, which `get_overlays` tests with `visible_by_recon`: [0] through its units (a unit's sight, 0x005c8cb0), [1] through its colonies, airfields, radar towers and outposts (their creation and removal), [2] through its territory (a tile's change of hands, 0x005e2e50); each word has a setter and a clearer of the player's (`docs/re/players.md`, "Sight") |
| `unknown_68` | 0x68 | uint32 | 0 from the tile's reset; 0x1ffffff on half the tiles of the benchmark; a unit's `can_see_tile` tests bit n of its tile's for the n-th of the 25 tiles around it (`docs/re/units.md`, "Sight") **[likely: the tile's line of sight]** |
| `city_area` | 0x6c | int16 | the id of the city whose area it is in, or -1: `set_resource` and `set_terrain_at` update that city |
| `connected_city` | 0x6e | int16[32] | per player, -1 from the tile's reset **[guess: the city it is connected to]** |
| `seen_overlays` | 0xae | uint8[32] | per player, the overlays' low byte as the player last saw them, which `get_overlays` gives a player out of sight |
| | 0xce | 2 bytes | padding, in the record (stale heap bytes in some tiles) |
| `visible_by_recon` | 0xd0 | uint32 | a bit per player who sees it now through air reconnaissance (`Unit_perform_air_recon`, `Unit_clear_air_recon_visibility`), with `visible` |
| `radar_cover` | 0xd4 | uint32 | a bit per player one of whose radar towers covers it: only a radar tower's creation (0x005ead90) and removal (0x005eaed0) set and clear it, and the defence bonus of the buildings at a place adds 25 for it; `player_sees_tile` does not test it; 0 from the tile's reset |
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
| 0x020 | `is_chokepoint` | 0x005f9ea0 / 0x005ea650 | () -> bool, bit 23 of the features, a chokepoint ("Generation", the chokepoints) |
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
| 0x09c | `get_resource` | 0x00406310 / 0x00405d00 | () -> resource; the same code as a slot of another class's vtable (Steam's 0x00682538 and 0x00682574), which the linker folded with it |
| 0x0a0 | `get_unit` | 0x005064c0 / 0x005eaa90 | () -> unit; in both releases the code of DataIO's `size()` (`dataio_size`, the dword at 0x0c), which the linker folded with it |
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
| 0x110 | `has_improvement` | 0x005f9320 / 0x005e9ad0 | (which, 0 to 0x11) -> bool, through the has_ methods for player 0 (below) |
| 0x114 | `city_owner` | 0x005e9370 / 0x005d9e90 (the base's: 0x005f9300 / 0x005e9ab0) | () -> the owner of the city on it, or -1; the base's -1 |
| 0x118 | `building_owner` | 0x005e93d0 / 0x005d9ef0 (the base's: 0x005f9310 / 0x005e9ac0) | () -> the owner of the building on it, or -1; the base's -1 |
| 0x11c | `terrain_rule_70` | 0x005f9250 / 0x005e9a00 | () -> the terrain its terrain's worker job (TERR 0x70) makes of it **[likely]**, -1 for none (below) |
| 0x120 | `terrain_rule_74` | 0x005f92b0 / 0x005e9a60 | () -> the terrain that pollution makes of it (TERR 0x74) **[likely]** (below) |
| 0x124 | `add_improvement` | 0x005f94e0 / 0x005e9c90 | (which, 1 to 0x11) |
| 0x128 | `set_terrain_at` | 0x005e9270 / 0x005d9d90 (the base's: 0x005f9190 / 0x005e9940) | (type, x, y): set_*_base and set_terrain, and the map told |
| 0x12c | `reset` | 0x005eb7a0 / 0x005dc280 (the base's: 0x005f90f0 / 0x005e98a0) | (type): the tile's fields, then the base's (tile_base_reset) |
| 0x130 | `remove_improvement` | 0x005f9660 / 0x005e9e10 | (which, 0 to 0x11) |

The tile's `has_road` and `has_railroad` say that a city's or a colony's
tile has none where its owner (`city_owner`, `building_owner`) lacks the
tech that the road's or railroad's worker job requires (the TFRM records 3
and 4 at 0x48, through the owner's `has_tech`, 0x0056d5a0 / 0x00561440,
`docs/re/players.md`); otherwise
they test the overlays. The tile's `clear_flags` and `set_flags` also tell
the trade network of a road's change at (x, y), recompute the city whose
area the tile is in, and for pollution (bit 6) have that city leave the
tile or recompute the cities of the tiles around (x, y)
(`docs/re/cities.md`, "Yields, corruption and happiness"). The players' enemy
scan (`docs/re/players.md`), which the path search (#63) calls, calls
`get_landmass` (0xb8) and `has_camp` (0x1c).

### The methods

Every slot of both vtables is hand-written at `native` in
`civ3/game/tile_methods.cpp` (the resets in `civ3/game/tile.cpp`), with the
C++ signatures of `civ3/include/civ3/game/tile.h`: functions of a
`civ3::tile` namespace, the base's own in `civ3::tile::base`. The tile's own
`set_flags`, `clear_flags` and `set_resource` recompute the city whose area
the tile is in (`docs/re/cities.md`, "Yields, corruption and happiness").
`get_unit` is `dataio_size`'s code. The code is the same in both
releases but for scheduling, and for GOG's tail jumps where Steam calls and
returns: the tile's `get_overlays`, which jumps to the base's with its
argument slot set to 0 for player 0, and the three TERR values below, which
jump to the record's getter. Nothing reads the popped slot, so the
hand-written `get_overlays` calls the base's as a C++ function in both
releases, which writes nothing below its frame as GOG's jump does not, and
reads the landmark's values itself.

The methods call one another through the vtable, as the original does, so
that the base's constructor and reset get the base's methods, and the
hand-written ones keep the original's calls in order (the tester's call log
compares them). Where a method calls another directly (the tile's
`has_road` its base's, `set_terrain_at` the base's, the reset the base's),
so does the hand-written one (`civ3::direct`). Their results are as the
original's callers read them: a bool that the original sets only in al
(the has_ methods of overlays and features, `shr eax, n; and al, 1`, and
`setne` after a word compare) is `returns = "al"`, and the five getters of
words (`mov ax, [ecx+n]`, which keeps the upper half of eax) `returns =
"ax"`; the bools that set all of eax (`mov eax, 1`, `neg al; sbb eax, eax;
neg eax`, `and eax, 1`) are bools in eax. The methods without a result
leave what their last instruction leaves, which no caller reads (`returns =
"none"`). Of ecx and edx, callers read only the upper half of ecx after
the base's `get_overlays` (Steam), which keeps `this`, and after
`has_colony` (below), which leaves what its last call leaves: the
hand-written ones leave the same.

**The overlays.** The base's `set_flags(kind, mask, x, y)` or-s `mask`
into `flags[kind]`, indexed unchecked, and then for the overlays (kind 0):
a railroad adds a road; a mine clears irrigation and irrigation a mine; a
fortress or a barricade clears the airfield, radar tower and outpost (`and
0x1fffffff`); an airfield clears the fortress, barricade, radar tower and
outpost (`and 0x2fffffef`), and so do a radar tower and an outpost with the
other two (`0x4fffffef`, `0x8fffffef`); a camp or a goody hut sets
`unknown_24` to 0. Its `clear_flags` clears `mask`, and for the overlays a
road's bit clears the railroad too. Neither does anything with (x, y).

**The terrain.** `set_land_base` and `set_water_base` clear the base bits
(0xf00, through `clear_flags`) and set them (`set_flags`): a land type below
a flood plain is its own base, any other grassland; a water type (coast to
ocean) is its own, below coast gives coast and above ocean ocean. Compares
are signed. `set_terrain(type)` clears the type's bits (0xf000) and sets
them, with the base terrain for `any` (14). The base's `set_terrain_at(type,
x, y)`: desert where `has_river()` is a flood plain on a desert; otherwise
the type, on its own base below a flood plain, on desert for a flood plain,
on grassland for hills to volcano but a forest, which keeps a land base
other than desert (`base_terrain()` asked twice, below coast and not 0), and
on its own base for water; then the map (`tile_map`, slot 0x3c) is told of
(x, y) unless both are -1. The tile's calls the base's, then the city
whose area the tile is in (`city_area`, the city list's lookup inlined)
recomputes its tile yields (0x004b7e30 / 0x004b0e80) and gets its slot 0x38
with 0; then, for (x, y) on the map, the 25 tiles of `neighbor_offset` 0 to
24 around it are redrawn (0x005e5980 / 0x005d6500, on the map, with the
tile's coordinates), each coordinate wrapped once where the map wraps that
way and skipped off the map. The original keeps the offsets in its own x
and y argument slots (dy in x's, dx in y's), reads the map's width, height
and wrap flags again for each, and calls the recomputation and the redraw
below its saved registers, where the hand-written one calls them too: the
redraw's callees read the dead stack there (`docs/re/stack-sites.md`, a
don't-care read).

`add_rivers(mask)` or-s the byte into `rivers` and makes a desert a flood
plain; `clear_rivers(mask)` clears it, and `remove_river()` once none is
left, which clears `rivers` first, then the rivers' features (0x0f000000)
and makes a flood plain desert. `upgrade(old_format)` is described with the
records above; the old format's types are mapped in the order 11 (to
ocean, base and type), 10 (to sea) and 9 (to coast, on a grassland base),
each test asking the type again after the one before.

**The improvements.** `has_improvement`, `add_improvement` and
`remove_improvement` take the index of `tile::Improvement`: 0 river, 1
goody hut, 2 camp, 3 fortress, 4 irrigation, 5 mine, 6 railroad, 7 road, 8
pollution, 9 feature 19, 10 colony, 11 airfield, 12 radar tower, 13
outpost, 14 barricade, 15 `unknown_22`, 16 `unknown_24`, 17 craters (the
switch tables at 0x005f9490, 0x005f9614 and 0x005f9830 in Steam). The test
asks the has_ method for player 0 and returns the byte it leaves in al (0 or
1 in the game), a river by `has_river()` or the rivers' features, a colony
as `has_colony` does (inlined), `unknown_24` as not 0; none for an index
above 17 (unsigned). The addition sets the overlay's or feature's bit, with
a camp's barbarian tribe 0x4b and `unknown_24` 1, and adds nothing for a
river, a colony, the airfield, radar tower and outpost, and `unknown_22`;
the removal clears them, removes the river, sets the tribe and the building
to -1 (with the airfield's, radar tower's and outpost's bits), `unknown_22`
to -1 and `unknown_24` to 0.

**The owners.** The tile's `city_owner` asks `get_city` twice, looks the
second up in the city list (`IdList::object`, inlined) and returns the
city's owner byte, else -1. Its `building_owner` asks `has_building`, then
`has_airfield(0)`, `has_radar(0)`, `has_outpost(0)` and `has_colony()` in
turn, looks `get_building` up in the list of the first that says yes (the
airbases', radar towers', outposts' or colonies' lists at 0x00a75638,
0x00a75620, 0x00a75608 and 0x00a75650 / 0x00a52e38, 0x00a52e20, 0x00a52e08
and 0x00a52e50: the game's AIBS, RADT, OUTP and CLNY objects) and returns
the object's owner byte at 0x2c, else -1. The base's ask `get_city` or
`get_building` and return -1. The tile's `has_road(player)` and
`has_railroad(player)` take the owner of a city (`has_city`) or else a
colony (`has_colony`) on the tile; for one that is not -1, false where the
owner (`players[owner]`) lacks the `required_tech` of TFRM 3 or 4
(`players::has_tech`, direct), and otherwise the base's method, called
directly.

**The terrain's rules.** `terrain_rule_70` and `terrain_rule_74` ask the
map that the tiles ask for rules (`tile_map`, its slot 0x8c) for the TERR
record of `terrain_type()` (`'TERR', type, &record`, into the slot of the
frame that its `push ecx` reserves, so `this` until the lookup writes it;
the lookup's slot is read before the type is asked). The first takes the
record's 0x70, -1 for none, and returns the dword at 0x54 + 0x14 * job of
the map: the 13 objects of 0x14 bytes at the map's 0x44, one per worker
job (TFRM), so the terrain that the job makes **[likely]**. The second
returns the record's 0x74. Both give the base terrain for `any`.

**The rest** read and write their field, or test bits of what other
methods give: the getters and setters by the vtable's table above, the
has_ methods of the overlays a bit of `get_overlays(player)`, those of the
features one of `get_features()`, the terrain tests `terrain_type()`
(`is_hills_or_mountains` and `is_water` ask it twice where the first
compare fails), `stage` and `in_stage` the signed byte `version`, and the
destructors their `flags` bit 0 for the delete (the tile's after its
destructor, 0x005e9d40 / 0x005da7d0; the base's after putting its vtable
back). The golden master's sessions never call the tile's
`scalar_deleting_destructor`, `stage`, `in_stage`, `set_landmark`,
`get_barbarian_tribe`, `set_barbarian_tribe`, `set_building`, `set_unit`,
`set_unknown_22`, `has_improvement`, `add_improvement` or
`remove_improvement`, nor the base's `scalar_deleting_destructor`,
`city_owner` or `building_owner` (a Steam coverage build at 1c79045); the
tester's `overrides` suite does.

## The tile's other methods

Methods of the tile outside its vtable, which the road methods, the
building's owner and the path search call directly; hand-written at
`native` with the vtable's (`civ3::tile`). The same code in both releases,
but for GOG's tail jumps to the TERR record's getters.

| Function | Steam | GOG | What |
|---|---|---|---|
| `tile_has_city` | 0x005f9f10 | 0x005ea6c0 | `get_city()` is not -1 (a word compare), in al |
| `tile_has_colony` | 0x005f9f30 | 0x005ea6e0 | `get_building()` is not -1 and none of `has_airfield(0)`, `has_radar(0)`, `has_outpost(0)`: a colony, 0 or 1 in eax |
| `tile_irrigation_bonus` | 0x005eb3c0 | 0x005dbe70 | TERR `irrigation_bonus` (0x4c) of `terrain_type()`, or for `is_landmark()` its `landmark_irrigation_bonus` (0x94, through the record's getter 0x005f84f0) |
| `tile_movement_cost` | 0x005eb4b0 | 0x005dbf60 | `movement_cost` (0x5c), or `landmark_movement_cost` (0xa0, 0x005f8520) |
| `tile_defence_bonus` | 0x005eb500 | 0x005dbfb0 | `defence_bonus` (0x58), or `landmark_defence_bonus` (0xa4, 0x005f8530) |
| `tile_has_road_for(player)` | 0x005e95c0 | 0x005da060 | `has_road(0)`, and for a player other than 0 on a tile with a `get_territory()` other than 0, the player is not at war with that territory's owner (`players[player].at_war[territory]`): a road that the player may use, in al |

`has_colony` is the colony test of `has_improvement` and `building_owner`,
which ask the has_ methods again in that order. The TERR records are
0xf0 bytes from the scenario's pointer at 0x009e9b28 / 0x009c7328,
indexed by the type without a check, and the bytes of the player and the
territory index `at_war` unchecked (from the first player's, 0x00a763c8 /
0x00a53bc8). `has_road_for`'s name is the repo's; that Civ3's units do not
use roads in the territory of a civilization at war with them is its
evidence.

## The buildings' removals

The colonies, airbases, radar towers and outposts (CLNY, AIBS, RADT, OUTP)
are objects of the lists at 0x00a75650, 0x00a75638, 0x00a75620 and
0x00a75608 (GOG 0x00a52e50, 0x00a52e38, 0x00a52e20, 0x00a52e08), their
`id` at 0x20, their place at 0x24 and 0x28 (words) and their owner at
0x2c (a byte; an airbase's 0x30 is its airlift of the turn). Their
removals and an airbase's change of owner are thiscall on the object,
`native` in both releases (#180, `civ3/game/map_buildings.cpp`,
`civ3::buildings`), the same code in both but for frames.

| Function | Steam / GOG | What |
|---|---|---|
| `remove_colony(recompute)` (`colony_remove`) | 0x005ea000 / 0x005daa90 | (`ret 4`) below |
| `remove_airbase(recompute)` (`airfield_remove`) | 0x005ea420 / 0x005daec0 | (`ret 4`) below |
| `transfer_airbase(player)` (`airfield_transfer`) | 0x005ea630 / 0x005db0d0 | (`ret 4`) below |
| `remove_radar_tower()` (`radar_tower_remove`) | 0x005eaed0 / 0x005db990 | below |
| `remove_outpost()` (`outpost_remove`) | 0x005eaa30 / 0x005db4e0 | below |
| `map::remove_radar_tower(x, y)`, `map::remove_outpost(x, y)` | 0x005e57e0, 0x005e58b0 / 0x005d6360, 0x005d6430 | (`ret 8`, `this` the map, which they do not read) the tower or outpost of the tile at (x, y), where its `has_radar(0)` or `has_outpost(0)` is set, by its `get_building()` in the list |

Each removal clears the tile's building (`set_building(-1)`), counts the
building one less in the game (`colony_count`, `airbase_count`,
`radar_tower_count`, `outpost_count`) and in the owner's count (player
0x198, 0x11c8, 0x11dc and 0x11e0, through `players_colony_count` and the
rest), frees its slot of the list (its item to the deferred deletion, the
slot first on the free list) and clears its overlay bit (`clear_flags`:
0x20000000 the airfield, 0x40000000 the radar tower, 0x80000000 the
outpost). A colony's tile loses its road (bit 1) and its railroad (bit 2)
where the owner lacks the techs of the road's and the railroad's worker
jobs (TFRM 3 and 4). With `recompute`, a colony's and an airbase's removal
recompute the trade net's resources (`trade_net_recompute_resources(0)`).
Then the owner's sight from the building goes (`sight_unsee_by_buildings`)
from each tile where none of its buildings sees it any longer
(`sight_building_sees_tile(x, y, 0)`): the 9 tiles around a colony or an
airfield, the 25 around a radar tower, and around an outpost 9, 25 on
hills (terrain 5) or 49 on mountains and volcanoes (6 and 0xa), as
`sight_building_sees_tile` counts an outpost's sight. A radar tower's tiles
lose the owner's radar cover (`sight_clear_radar_cover`) where no other
radar tower of the owner's is within 2; the check skips the tiles in the
removed tower's own row and column (`nx != x && ny != y`, 0x005eb0f3),
not only its own tile. All but the transfer set `map_redraw`.

A transfer to player 0 removes the airbase (with `recompute`). Otherwise
the old owner's count is one less and the new one's one more, the owner's
byte is written as a dword (0x005ea6aa: the three bytes after it cleared),
the trade net recomputes the resources, and on the 9 tiles around it the
new owner sees (`sight_see_by_buildings`) and the old one loses its sight
as above. The loop's count lives in the player argument's slot.

`Unit_move` (#179) removes a colony it takes, an airbase whose airfield
job's tech the taker lacks (or transfers it), a radar tower and an outpost
of another owner; a pillage (`docs/re/units.md`, "Huts, camps and
captures") removes them with the overlay; a
player's end and the workers' jobs (#181) make and remove them too.

## The buildings' makers

An airbase, a radar tower and an outpost are made by thiscall methods of
the player, `native` in both releases (#181, `civ3/game/map_buildings.cpp`,
`civ3::buildings`), the same code in both but for the order of a few
instructions. Their callers are the workers' jobs' ends (`docs/re/units.md`,
"Workers' jobs"), with id -1, and 0x005e17b0, which reads a scenario's
buildings with their ids.

| Function | Steam / GOG | What |
|---|---|---|
| `add_airbase(x, y, id, recompute)` (`player_add_airbase`) | 0x00573110 / 0x00566d50 | (`ret 0x10`, eax) the airbase or 0 |
| `add_radar_tower(x, y, id)` (`player_add_radar_tower`) | 0x00573450 / 0x00567080 | (`ret 0xc`) |
| `add_outpost(x, y, id)` (`player_add_outpost`) | 0x00573780 / 0x005673a0 | (`ret 0xc`) |

Each makes none where the tile has its kind already (`has_airfield(0)`,
`has_radar(0)`, `has_outpost(0)`). Its object (0x34 bytes for an airbase,
0x30 for the others: `operator new` and the constructors 0x005ea260,
0x005ead10, 0x005ea780 / GOG 0x005dad00, 0x005db7d0, 0x005db230) goes into
its list by the list's insert, inlined: at `id`, none where the slot holds
an object already, the list given its first 100 slots where it has none
(`id_list_reset`), grown (`id_list_grow`) until `id` fits, the slots
between the last and `id` made free, and the slot taken off the free list;
or for -1, the first free slot or one past the last (grown where the list
is full and none is free), filled even where the memory is short. A slot
below `last` that holds the base's address alone (an object at 0) has it
handed to the deferred deletion and takes the new one. Then the player's
count (player 0x11c8, 0x11dc or 0x11e0, by the player's address) and the
game's are one more, the tile's building is the id (`set_building`), and
the object is placed (0x005ea2e0, 0x005ead90, 0x005ea800 / GOG 0x005dad80,
0x005db850, 0x005db2b0: its id, place and owner, the overlay bit, the
owner's sight of the tiles around, and for an airbase whose `recompute` is
set, the trade net's resources). An airbase's maker returns it, or 0; the
others return what eax last held, which their callers do not read.

## The terrain's change

`change_tile_terrain(terrain, x, y)` (C3X's `Map_change_tile_terrain`,
0x005e4e20 / 0x005d59e0, `ret 0xc`, thiscall on the map) is `native` in
both releases (#181, `civ3/game/worker_jobs.cpp`), the same code in both.
It notes the tile's base terrain and terrain type, sets the new terrain
(the tile's `set_terrain_at(terrain, x, y)`, slot 0x128), and where the
base terrain is still the same returns. Otherwise it looks at the four
groups of tiles that meet at the tile's corners, by
`corner_base_terrains` (0x005fb630 / 0x005ebdc0, `ret 8`), at (x + i / 2 -
i % 2, y + (i + 1) / 2 - 1) for i of 0 to 3; unless each of the four has
four base terrains it sets the old terrain type back. Where each has, it
marks the 8 neighbours (`set_flags(2, 0x400000, -1, -1)` on those on the
map, wrapped as the map wraps), calls the map's vtable slot 0x80 (the
terrain's fixes, `map::fix_terrain`, docs/re/map.md, "The land's terrain"),
which change a marked tile's neighbour rather than the tile, and clears the
mark again. As read, the change of a base terrain
stays only where all four groups have four base terrains each [guess:
whether that was meant]; the hand-written code keeps it.

`corner_base_terrains(x, y)` counts the distinct base terrains (the tiles'
`base_terrain()`) of the tiles at (x, y - 1), (x - 1, y), (x + 1, y) and
(x, y + 1), through the map's vtable lookup (slot 0x30), unwrapped; a tile
off the map counts as coast (0xb). It counts them in an array of 14 dwords
on its frame: a base terrain of 14 or 15, which no TERR record has, would
write past it (14 into its return address), which the hand-written code
does not do.

The workers' jobs change the terrain where the tile's TERR record names
the job (`worker_job`, 0x70) to the terrain its `terrain_rule_70` slot
(0x11c) gives.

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

## Who holds a tile

The queries of who is at (x, y), which the enemy scan (`docs/re/players.md`),
the path search's cost, combat and the AI call. All are cdecl and give a
player's id, or -1 for none; they are hand-written at `native` in
`civ3/game/occupancy.cpp` (#117), and the enemy scan calls them directly.
The two releases' code is the same but for the registers and frames.

| Function | Steam | GOG | Calls (golden master) |
|---|---|---|---|
| `city_owner_at(x, y)`: the tile's `city_owner` (slot 0x114) | 0x0057a150 | 0x0056d770 | 8,949,909 |
| `building_owner_at(x, y)`: the tile's `building_owner` (slot 0x118) | 0x0057a180 | 0x0056d7a0 | 5,562,581 |
| `combat_occupier_at(x, y, player, by_sight)`: whose unit a combat at (x, y) would meet | 0x00579cc0 | 0x0056d340 | 37,496,145 |
| `occupier_at(x, y, player, by_sight)`: whose unit is at (x, y) | 0x00579ff0 | 0x0056d630 | 526,201 |
| `holder_at(x, y, player, by_sight)`: who holds (x, y) as the player sees it (C3X's `get_tile_occupier_id`) | 0x0057a1b0 | 0x0056d7d0 | 8,598,684 |
| `unit_owner_seen_by(player)`: thiscall on a unit, `ret 4` | 0x00536e90 | 0x0052ca00 | 292,908 |
| `count_units_at(x, y, filter, a, b, d)`: the units at (x, y) that pass a filter | 0x005b4350 | 0x005a6060 | 2,128,778 |

**The owners of the city and the building** look the tile up as `tile_at`
does, inline, without checking (x, y), and tail-jump to its method.

**The occupiers.** `combat_occupier_at` and `occupier_at` give -1 off the
map, and walk the tile's units (`tile_units_get`, the first through the
tile's `get_unit`; the units by the unit list, `IdList::object` inline).
A unit counts where `by_sight` is false, the player is -1 or the player
sees it (`Unit_is_visible_to_civ(player, 1)`, `docs/re/units.md`), and for
the combat only one with an attack or a defence above 0. Of a unit that
counts, one of hidden nationality (ability 0x11, C3X's
`UTA_Hidden_Nationality`) makes the result the barbarians (0), unless the
player is -1, the barbarians or its owner; else the result is its owner,
and the walk stops at the first that is not 0. So the barbarians are the
result only where no other player's unit counts. `unit_owner_seen_by` is
the same test for one unit: 0 for a unit of hidden nationality not the
player's (but for -1 and 0), else its owner.

**The holder** (`holder_at`, `respect_unit_invisibility` in C3X) is the
owner of the city on the tile (`tile_has_city`, then `city_owner`); else on
a tile with a building (`has_building`, slot 0x68) the first owner but the
barbarians of a unit there that the player sees (as `by_sight` above, then
`unit_owner_seen_by`), or the barbarians where those are all that is
there, or the building's owner where the player sees no unit; else the
same of the units, -1 for none. A result of -1 is the barbarians (0) where
the tile has a camp (`has_camp`, slot 0x1c). It walks the units only where
`map_in_bounds(x, y)`, through `tile_at`; it looks up the city and the
building without the check. The camp's player is the player but for -1,
for which the original's `sete; dec; and` leaves the bits above the low
byte of what the register held: Steam's ecx, the map that `map_tile`
leaves in it (0x009e9b00), and GOG's ebx, the caller's.

**The count** gives 0 where `map_in_bounds(x, y)` is false, and otherwise
counts the tile's units, each by `filter` (a jump table of 0x17 cases;
above them none counts). "Seen by p" is `p == -1` or `is_visible_to(p, 1)`,
which each filter asks first; "in c" is `c == -1` or the unit's
`container` is c; the unit type's fields are PRTO's (`docs/re/bic.md`):

| Filter | Counts a unit that | C3X |
|---|---|---|
| 0 | is seen by a | `UF_0` |
| 1 | is seen by b, of type a | |
| 2 | is seen by b, with AI strategy a (`ai_strategies` bit a, modulo 32) | `UF_AI_STRAT_A_VIS_TO_B` |
| 3 | as 2, escorting none (`escortee` -1) and in no container | `UF_NO_ESCORTEE_OR_CONTAINER_AI_STRAT_A_VIS_TO_B` |
| 4 | is of class b (-1 for any), seen by a, with an attack or a defence above 0 | |
| 5, 6, 7 | as 4, with an attack, a defence or a bombard strength above 0 | `UF_ATTACKER_`, `UF_DEFENDER_`, `UF_BOMBARDER_VIS_TO_A_OF_CLASS_B` |
| 8 | is seen by b, with ability a | |
| 9 | is seen by a: in a container it takes one off the count, else adds its type's `capacity`, one more for an army whose owner has a wonder of small wonder flag 4 (`Leader_count_wonders_with_small_flag(4, 0)`) | |
| 0xa, 0xb, 0xc | is seen by d, in b, of type a, with strategy a or with ability a | |
| 0xd | is seen by b, in a, amphibious (ability 6) with an attack above 0, and with blitz (2) where its `status` has bit 2 | |
| 0xe | is seen by b, in state a | `UF_IN_STATE_A_VIS_TO_B` |
| 0xf, 0x10 | is seen by b, with an action of a (the word of `actions` in a's top 4 bits, unchecked, and a's other bits) | |
| 0x11 | is seen by a, with its dword at 0x22c not 0 | |
| 0x12, 0x13 | is seen by a, with ability 0x1d or 0xd | `UF_KING_VIS_TO_A` is 0x12 |
| 0x14 | is seen by b, in a, with ability 0xd | |
| 0x15, 0x16 | is seen by a; seen by b and in a; with a captive's race (`captive_race` not -1) | |

The enemy scan counts with filter 0 and -1, -1, -1: the units of a camp.

**Registers and frames.** No run reads their frames, nor those of the
units' queries they call (`kept.json`; `docs/re/units.md`, "What they
keep"), so they keep none and call from their entry esp. The combat keeps
the walk's next slot in x's argument slot, the count in y's, and
`occupier_at` in edi.
`holder_at` keeps more there, and differs by release: Steam keeps what it
finds in y's slot and the walks' next slot in x's; GOG halves x's low word
in its slot, keeps the building's owner in a local, and the walk's next
slot in y's on a building's tile and in x's elsewhere, where it keeps what
it finds in y's. None of its 45 callers in either release reads the slots
before it pops them (Steam's two that call `city_at` first push its
arguments below them), so the hand-written function has `dead_args` and
keeps its walks in C++ locals (`overrides.check_dead_args`).

The tester runs them over a world of units (`tools/recomp/tests/
unit_queries.py`, places mostly at its unit's stack) on a world's map, whose
tiles answer `has_building`, `city_owner` and `building_owner` from their
fields (`gen_overrides.py`'s guests); their callers' tests have them as
stubs. One detail no state shows: an owner of -1, which stops the
building tile's walk as any owner but 0 does. The camp's player is 0 for
the game's -1, and the player otherwise: the original's bits above the low
byte for -1 (Steam's of the map's address, GOG's of the caller's ebx) are
dropped, as the tile's `get_overlays` reads the low byte only.

## Territory

Which player's territory each tile is in (its `territory`, slot 0x098 and
0x108), as the cities' claims give it (#171). The claims and the
hole-filling pass's owner are hand-written at `native` in
`civ3/game/territory.cpp` (#174), with the map's two vtable lookups they
call; the code is the same in both releases but for the registers and the
order of a few loads.

| Function | Steam | GOG | Calls (golden master) |
|---|---|---|---|
| `map_tile_unchecked(index)`: the map's slot 0x34, `tiles[index]` without a check | 0x005eb710 | 0x005dc1b0 | |
| `map_tile_xy(x, y)`: the map's slot 0x30, `tile_at`'s index (`(width >> 1) * y + ((uint16)x >> 1)`, its low word) through slot 0x34 | 0x005eb720 | 0x005dc1c0 | |
| `territory_stronger_claim(a, b)`: of two cities, the one whose claim on a tile wins | 0x005e2bf0 | 0x005d3850 | 32,712 |
| `territory_claimant_at(x, y)`: the owner of the city at (x, y), or of the strongest claim among the 9 tiles around | 0x005e3610 | 0x005d4290 | 81 |
| `territory_hole_owner(x, y, index, owner)`: the hole-filling pass's owner for a tile, or 0 | 0x005e36f0 | 0x005d4370 | 618,957 |

All are thiscall on the map (0x009e9b6c / 0x009c736c); the stronger claim
pops 8 bytes, the claimant 8, the hole's owner 0x10. The calls are the
coverage build's over `golden.sh`'s sessions at 7c7ce0b; the lookups, which
recompiled code calls through the vtable, have no count of their own there.

**The stronger claim** (`territory_stronger_claim`) compares, in order:

1. each city's culture of its own owner (`culture[owner]`, City+0x140 +
   4 * owner): the larger wins;
2. the founding dates (City+0x2fc), as corruption's comparison of two
   cities' distances to the capital compares them (`game::compare_founding`,
   `civ3/game/game.cpp`): by the first city's `unit`, a year of 0 counting
   as 1; in years the earlier year wins; in months the earlier year, or the
   same year and the earlier month (compared one up, `month + 1`); in weeks
   **the same year** makes the first city the winner, whatever the weeks
   (the test is for equality where the comparison of months tests less),
   and another year the second; a unit other than the three gives the
   second. A tie (years: the same year; months: the same year and month)
   goes on;
3. the owners' culture in all, the player's `culture.total` (Player+0x181c +
   0x20, which the original reads at 0x00a76ed4 / 0x00a546d4 + 0x20e4 *
   owner): the larger wins;
4. the lower owner wins; the same owner gives the second city.

A city is `a` or `b` as the caller passes them; the result is one of the
two.

**The claimant** (`territory_claimant_at`) is `city_at(x, y)`'s owner where a
city is there. Otherwise it walks neighbor_offset's 0 to 8 (the tile and
the 8 around it), wrapping the coordinates once where the map wraps and
skipping a place off the map, and keeps the stronger claim of each city it
finds against the best so far (the first found is the best until then);
it returns the owner byte of the best (City+0x28), or 0 for none. The
original keeps the offsets in y's argument slot (dx) and a local 4 below
its entry esp (dy).

**The hole's owner** (`territory_hole_owner`) is what the borders'
recomputation's second pass (#175) gives a tile without a territory or with
the mark that the first pass leaves on a tile no city claims any more, bit
18 of the features (`territory::unclaimed`, 0x40000):

- it is 0 for an ocean (terrain type 13, slot 0x0c8) and for a tile that
  has a territory and no mark;
- otherwise it takes the territories of neighbor_offset's 7 and 3 (the
  neighbours south-west and north-east of the first ring) and of 1 and 5
  (south-east and north-west), each wrapped once, a neighbour off the map
  or with the mark counting as none: a pair whose two territories are the
  same gives that player, else none (a pair of two 0 gives 0);
- with both pairs' players (above 0) and different, the one whose owner has
  more culture in all (`culture.total`, as the stronger claim reads it)
  wins, 7 and 3's on a tie; else the one there is, or 0.

The neighbours are looked up through the map's slot 0x30 (`map_tile_xy`).
`index` and `owner` are the map view's preview of a settler's new borders
(0x004e61e0, which passes the neighbour of the settler's city-to-be): with
`index` above 0, the neighbour of that index (wrapped y first, then x)
counts as `owner`'s, in place of its territory, where `territory_claimant_at`
finds no city around it or one of `owner`'s, if that neighbour is one of
the four the pairs read. The recomputation passes 0 for both, and the
preview's own call of `territory_claimant_at` is the only one with an index.
The offsets are locals 0xc and 8 below the entry esp.

### A tile changes hands

`territory_give_tile(x, y, player)` (0x005e2e50 / 0x005d3ab0, thiscall on the map,
`ret 0xc`; 63,035 calls) gives a tile to a player, 0 for none, and is
hand-written at `native` (`territory::give_tile`, #175). For a tile already
the player's it does nothing. Otherwise, looking the tile up through the
map's slot 0x30 each time:

1. `set_territory(player)` (slot 0x108), and the replay's entry of kind 6
   (`replay_add(6, player, x, y, 0, old)`, on `replay`);
2. for an old owner (above 0), each of the 9 tiles around (x, y) that none
   of the 9 tiles around it is the old owner's (a tile off the map counting
   as none) loses the old owner's `visible[2]` (`unsee_by_territory`,
   `docs/re/players.md`, "Sight"); the offsets are locals 0x10 and 0xc below
   the entry esp, which the inner loop reuses;
3. for a new owner (above 0), the 9 tiles around get its `visible[2]`
   (`see_by_territory`), then what is on the tile:
   - a colony (`tile_has_colony`): the colony of the tile's building id
     in the colony list is removed (0x005ea000 / 0x005daa90, `(1)`),
     whoever's it is;
   - `has_camp(0)`: the new owner takes the camp (0x00571db0 /
     0x00565a00, `(x, y)`: 25 gold, "CAPTURE_BARBARIAN" for the main
     screen's player, the camp's overlay and tribe cleared);
   - `has_goody_hut(0)`: the new owner takes the hut (0x00568730 /
     0x0055c6b0, `(x, y, 0)`);
   - `has_airfield(0)` of another player (`building_owner`, asked twice):
     that player's nearest city (`find_nearest_city(x, y, owner, -1, -1,
     -1, 0)`), then each unit at (x, y) of an air type (PRTO `unit_class`
     2) is rebased there (`unit_rebase(city x, city y)`) or, without one,
     despawned (`unit_despawn`, seven zeros); the original traces
     "setTerritory" first, through a function that returns at once (Steam
     0x004a2040, GOG `debug_trace`), which the hand-written code leaves
     out. Then the airfield of the tile's building id in the airbases' list
     is the new owner's (0x005ea630 / 0x005db0d0, `(player)`) where it knows
     the tech of the worker job TFRM 9 (its `required_tech`, 0x48), the
     airfield's, else removed (0x005ea420 / 0x005daec0, `(1)`);
   - `has_radar(0)` of another player, asked again: the radar tower is
     removed (0x005eaed0 / 0x005db990);
   - `has_outpost(0)` of another player, asked again: the outpost is
     removed (0x005eaa30 / 0x005db4e0).

The seven functions of what is on the tile are units' #180 and stay
recompiled. The golden master's borders session (#172) reaches each.

### The borders' recomputation

`territory_recompute_borders()` (0x005e3bb0 / 0x005d4830, thiscall on the map; 37
calls) gives every tile its territory from the cities' claims, hand-written
at `native` (`territory::recompute_borders`). Its callers are direct calls:
the city's creation (0x004b5280), `City_raze`, `City_recompute_cultural_level`
when the level changes and the placing of a scenario's cities (0x005e18f0).
It goes over the tiles by index, (x, y) from an index `k` being `y = k / (width
/ 2)` and `x = (y & 1) + 2 * (k % (width / 2))` (a signed division: a map
narrower than 2 would trap as `idiv` does), the count read again each time:

1. **The claims.** For each tile, the cities (`city_at`) on neighbor_offset's
   0 to 0xa8 around it, wrapped once, and for an ocean (terrain 13, through
   slot 0x30) only those below 0x15, the 21 of a city's area. A city claims
   the tile where `dx² + dy²` of the offset is at most `claim_radii[level]`,
   the table at 0x0068d5e4 / 0x00670540 (0, 4, 10, 20, 36, 52, 82) indexed by
   the city's cultural level (`unknown_5c`, 1 to 6) unchecked. The first city
   found holds the claim; a later one takes it only where its claim wins
   (`territory_stronger_claim`) and its own offset is within the smallest
   of the table's first six reaches that holds the first one's (the
   seventh, 82, where none does). A claimed tile goes to the city's owner
   (`territory_give_tile`); an unclaimed tile with a territory gets the mark,
   `set_flags(2, 0x40000, -1, -1)` (slot 0xe0).
2. **The holes**, again and again while a tile changes: each tile without a
   territory or with the mark takes the owner `territory_hole_owner(x, y,
   0, 0)` gives it, where that is not 0, and loses the mark
   (`clear_flags(2, 0x40000, -1, -1)`, slot 0xcc), whether or not the
   owner is a new one; a new one gets the tile (`territory_give_tile`).
3. **The tiles still marked** lose the mark and their territory
   (`territory_give_tile` with 0).

The offsets are locals 0x28 and 0x24 below the entry esp. Meanwhile it
keeps three masks of players (bits 1 to 31, of the players in the game:
`player_bits` has their `id`'s bit) and a flag (the hand-written code's
names):

- `lost`: the old owner of a tile that the claims or the holes gave to
  another player (not the third pass);
- `roads`: for a tile that changed hands with a road on it (`has_road(0)`),
  the players at war with the new owner (`at_war[new]`), where the tile had
  none, or those at war with exactly one of the old and the new owner
  (`at_war[old] != at_war[new]`), where it had one; in the third pass, the
  players at war with the old owner;
- `waters`: the same for a water tile (`is_water`, slot 0x8c) without a
  road;
- `resources`: set where a road's tile that changed hands has a city
  (`tile_has_city`) or a resource (`resource`, 0x08) whose GOOD
  `required_tech` the owner knows (`has_tech`), the old owner's asked
  first where there was one, then the new one's, the resource read again
  after each yes.

At the end, for each player of 1 to 31 in the game: in `lost`, its units'
sight again (`refresh_unit_sight`, `docs/re/players.md`, "Sight"); in
`roads`, `Trade_Net_recompute_city_connections(player, 1, 0, -1)`
(0x0058a680 / 0x0057d980 on `trade_net`), else in `waters`, the same with
0, either setting the flag; then, with the flag,
`Trade_Net_recompute_resources(0)` (0x0058b1a0 / 0x0057e450). The two stay
recompiled with the trade network.

## The path search

The trade network (`civ3/include/civ3/game/trade_net.h`, C3X's `Trade_Net`)
holds the path search's state: the units' go-to (Steam 0x00464110, GOG
0x00461c90) asks it for a unit's path to (x, y) (`Trade_Net_set_unit_path`,
Steam 0x0058d270, GOG 0x00580540), which asks the movement cost of each step
it explores. Both, and the step the search adds to a unit's path, are
hand-written at `native` in `civ3/game/path_search.cpp` (#120, #121); the
two releases' code is the same but for the registers it keeps its variables
in.

| Function | Steam | GOG | Calls (golden master) |
|---|---|---|---|
| `movement_cost(x, y, to_x, to_y, unit, player, flags, direction, steps)` (C3X's `Trade_Net_get_movement_cost`): thiscall on the net, `ret 0x24` | 0x0058c080 | 0x0057f360 | 12,114,526 |
| `set_unit_path(x, y, to_x, to_y, unit, player, flags, int* length)` (C3X's `Trade_Net_set_unit_path`): thiscall on the net, `ret 0x20` | 0x0058d270 | 0x00580540 | 23,810 |
| `add_path_step(direction)`: thiscall on a unit, `ret 4` | 0x005c1b80 | 0x005b3240 | 3,546 |

**The cost** of a step from (x, y) to the neighbouring (to_x, to_y) is in
move points (thirds of a move: RULE's `road_movement_rate`, 3), or -1 where
the unit may not step. The search passes its own flags and steps; the two
other callers, units' functions (Steam 0x005c1be0 and 0x005c7a40), pass
0x80000080 or 0x80000000 and no steps. `unit`
may be none (0); `direction` is neighbor_offset's index of the step, 1 to
8, of which 8 is taken for 0 (the original writes 0 to its argument slot).
The steps are the search's (0x10 bytes a tile, `PathStep`), indexed by the
start's index as the net computes it, `net.map_width / 2 * y + x / 2`.

It gives -1 for a place off the map (the map's width and height, not the
net's), a direction outside 1 to 8, or places that are not neighbours
(`(distance_x + distance_y) / 2` is not 1, the short way round where the
map wraps). The tiles are `map_tile` of the two indexes; where it asks
about a tile's sight, exploration or index again, it computes it as
`tile_at` does, inline.

Then, unless `flags` has bit 31 (`terrain_only`, the other callers'), the
rules (`trade_net.h`'s `PathFlag`; "explored" and "sees" are bits of the
player's id in the tile's `explored`, and in `visible[0..2]` or
`visible_by_recon`):

1. With a unit, the start: an AI's or an automated unit (`automated` at
   0x68) leaves a tile another player holds (`holder_at(x, y, player, 1)`)
   only to attack (`may_attack`, 0x80), at a player its virtual
   `is_enemy_of_player(other, 0)` (slot 0x3c) allows, with an attack above
   0, and where the player sees no defenders of the tile's class there
   (`count_units_at` filter 6, "Who holds a tile" above). A human's unit
   that is not automated leaves a tile the player sees only where no other
   player holds it, and one the player has explored but does not see only
   where no other player's city or building and no camp (the tile's
   `has_camp`, slot 0x1c) is there.
2. With a unit and `unknown_capped` (0x2000), a unit that cannot sink (it
   lacks `sinks_in_sea`, ability 0xb, or its owner knows a tech of trade
   over the sea, flag 0x2000, or has a wonder of safe sea travel,
   `wonder_flags` 1; and it lacks `sinks_in_ocean`, 0xc, or its owner knows a
   tech of trade over the ocean, 0x4000) steps onto a tile the player has
   not explored for a move at most, or for its moves at the start (the
   steps' `moves_left`) if fewer; onto a barricade there (slot 0x38) of a
   player whose territory it has no right of passage into (`treaties` bit
   2), for its moves left this turn (`clamp(max_move_points - moves_used,
   0, 9999)` times the rate) if more. That is the cost, which nothing below
   changes.
3. With `roads_only` (0x4), the cost is 0 onto a tile with a road the
   player may use (`tile_has_road_for`), else -1.
4. A human player, or `sea_trade` (0x8), steps only between tiles the
   player has explored.
5. With `no_war_units` (0x1000), not onto a tile where a unit of a player
   at war with it would fight (`combat_occupier_at(to_x, to_y, player, 0)`).

With a unit, whatever the flags:

6. Unless `terrain_only` or `near_enemies` (0x200), a unit without a
   defence that is an AI's, automated or exploring (state 0x1a) keeps away
   from the enemies it fears, where no defenders of the destination's class
   are there: if the player's enemy scan (`find_enemy_near(to_x, to_y, 1,
   at_war_only, 0, 1, 0, n, &found)`, `docs/re/players.md`) finds one
   within the 8 neighbours of the destination (the 48 within 3 for a
   worker, PRTO `ai_strategies` bit 12), on its landmass, -1; but with
   `away_from_enemies` (0x800), where one is near the start too and the
   destination's is in a farther ring than the start's. `at_war_only` is
   false for a unit of hidden nationality and for a settler (`ai_strategies`
   bit 13), which fear everyone. The rings are those of a helper (Steam
   0x005f6680, GOG 0x005e6e30) that counts the odd squares up to n, which
   the scan's index always passes at once (its `jge` skips the loop for n
   of 1 and more), so every neighbour is in ring 0 and the step is never
   allowed: the flag only makes it ask the second scan. The scan's two
   results are the original's locals at 4 and 8 below its entry esp.
7. The destination: another player's tile (`holder_at`, or for a human's
   own unit as the player sees it, as in 1) only with `may_attack`, an
   attack above 0, and a player its `is_enemy_of_player(other, 1)` allows,
   or for the human's unit one the player is at war with.
8. -1 where `unit_can_pass_between(x, y, to_x, to_y, 0)` stops the unit
   (`docs/re/units.md`, "Moving and transport").

Then, of the territories of the two tiles (`get_territory`), unless
`terrain_only`:

9. `own_ground` (0x20): not from a tile of no player, the player's own or
   one it has a right of passage into, into another's that it has none
   into; `no_war_ground` (0x40): not from a tile that is not an enemy's into
   an enemy's.
10. `irrigable` (0x10): only onto a city or a terrain with an irrigation
    bonus (`tile_irrigation_bonus`, its landmark's for a landmark).
11. `sea_trade` (0x8): not into an enemy's territory; from water or a city
    to water or a city; the sea (terrain 12) on either side only with the
    tech of sea trade or safe sea travel, the ocean (13) only with that of
    ocean trade.
12. `liked_ground` (0x400): not from a tile of no player, the player's own
    or one whose relation's last field (`relations[other][18]` at 0x1f8, a
    record of 0x4c bytes by other) is not above 0, into another's whose is.

**The cost itself**: where neither tile is water, none from railroad to
railroad and a third of a move (1) from road to road (slots 0x5c and
0x64 for player 0), unless the step crosses a river of the start (its
`get_rivers` bit of the direction) without a tech of bridges (flag 4), or
goes between tiles of players it has no right of passage into; else, with
no unit, the terrain's (`tile_movement_cost` times the rate); with one, 1
for a unit that takes all terrain as roads (ability 4), the rate (a move)
for an air unit or one whose type ignores the destination's terrain
(`unit_ignores_movement_cost`), and the terrain's for the others. Where a
tile is water it is the same, but for railroads and roads, and a sea unit
going ashore pays the rate. Onto a barricade of a player whose territory it
has no right of passage into, a unit pays its moves left this turn.

Last, with a unit, the rules and the steps: -1 onto the sea for a unit that
sinks there, without the tech of sea trade or safe sea travel, and onto the
ocean for one that sinks in it, without the tech of ocean trade, where its
moves at the start are not above the cost; and the cost is at most those
moves.

**Evidence.** The disassembly of both releases (the flags' tests, the
tiles' slots, the players' arrays at 0xd30, 0xf30 and 0x1f8 indexed by the
player and the other), C3X's names of the arguments and the abilities
(`UTA_Sinks_In_Sea`, `UTA_All_Terrain_As_Roads`), of the techs' and
wonders' flags (`ATF_Enables_Bridges`, `ATF_Enables_Trade_Over_Sea_Tiles`,
`ITW_Safe_Sea_Travel`) and of the treaties (`Relation_Treaties`, 2 for a
right of passage), and the tester's states.

**Registers and frames.** Callers read nothing it leaves in ecx or edx
that a run sees (`kept.json`), and nothing reads its frame but the two
results of the enemy scan, which stay where the original has them.

The tester runs it over a world of units (`tools/recomp/tests/
path_search.py`) on a world's map: places on the map and their neighbours,
the units' world's unit, another or none, the unit's owner or another of
the first players, flags of each kind and the search's steps. The world's
tiles answer the methods the cost and what it calls ask through their
copies; the queries of who holds a tile and the count of its units are the
tester's stubs, so the enemy scan's results follow them. The paths that
need the most at once are reached by few states, and some by none in a
run: a sea trade between seas of a player without the tech or the wonder,
a sinking unit's last step, and a sea unit going ashore.

**The search** (`set_unit_path`) gives the direction (neighbor_offset's 1
to 8) of the first step of the cheapest path from (x, y) to (to_x, to_y), or
0 for none, and writes the path's cost in move points to `length` (-1 for
none, 0 where the two places are the same, for which it gives 0). With a
unit whose destination is on the map, the sea or the ocean there for a unit
that sinks in it, without the tech or the wonder that make it safe (as the
cost's step 2), gives 0 at once. With `roads_only` (0x4) it gives 0 unless
the start has a road the player may use, and then searches the roads from
the city at the start (`city_at(x, y)`, which must be there) and marks each
tile it reaches as connected to that city for the player
(`connected_city[player]`, at 0x6e), giving 0.

It is Dijkstra's search over the tiles with two arrays of the map's tile
count of records (`PathStep`, 0x10 bytes): the steps, one per tile by its
index (the net's `map_width / 2 * y + x / 2`), and the frontier, a list of
the tiles still to explore. The net has two pairs: with `keep_arrays` (0x1)
it uses the kept pair, and where its key (the start, the unit, the player
and the flags but `new_path`) is the last such search's, it goes on with
the arrays as that one left them; otherwise it stores the key, and clears
the arrays. A cleared pair's frontier holds the start, with the unit's
moves left this turn (or its whole moves where none are left) and its
`in_frontier` flag (bit 30), in its record 1, which record 0's `next`
heads; the pair's count, the frontier's next free record, is 2. The
frontier's items are linked by `next` and hold their tile in `link`; a
tile's step holds its item's previous in `link`, so that a cheaper way to
the tile can take its item out of the list. Taken items go back to the free
records, which run on from the count to records not used yet.

Until the destination is reached (`reached`, bit 31; for the roads until
the frontier is empty), it takes the frontier's first item, marks its tile
reached, and of its neighbours on the map (in the order of a table at Steam
0x0068d620, GOG 0x0067057c: the diagonal steps 1, 3, 5, 7 first, then 2, 4,
6, 8; the coordinates wrapped once where the map wraps, the tile's place
from its index by a division by the net's half width, which traps where it
is 0) those not reached, and for the roads not in the frontier, it asks the
movement cost. A step it may take costs, in the top 16 bits, the cost, and
below: 1 into the player's own territory, 2 into no one's or a partner's
(right of passage), 3 into another's; with `by_terrain` (0x2) the
destination's terrain cost once more (`tile_movement_cost`, not times the
rate); and for an AI, a quarter of the units of its unit's type on the tile
(`count_units_at` filter 1, for a unit of a type with AI strategy bit 0,
offence), and unless `by_terrain` or the roads, a fifth of what the
destination's defence lacks of 100 (the tile's `tile_defence_bonus`, the
buildings' `building_defence_bonus_at`, and on the last step RULE's
`river_defence_bonus` across a river of the tile it leaves), from 0 to 40.
The sum, with the cost so far, is the tile's `cost` where it is less than
the one the tile has in the frontier; with a unit, its moves left there
are those at the tile it comes from less the cost, or its whole moves where
that leaves none. Its `estimate`, the frontier's order (unsigned), is the
cost plus the distance left (half the sum of the x and y distances, the
short way round where the map wraps): in move points for a sea unit that
does not take all terrain as roads, in moves (the top 16 bits) for others,
and in tiles (the low bits) onto a railroad of a player it may enter; and
the direction back (the opposite, by a table at Steam 0x0068d68c, GOG
0x006705e8) is in bits 24 to 26, less 1. Its item goes in the list before
the first of a greater estimate, or for the roads first.

Then, unless for the roads, if the destination was reached: `length` gets
its cost's top 16 bits. With no unit the result is the opposite of the
destination's direction back, the last step's direction. With one, it walks
back from the destination by the directions back, at most 257 steps, and
gives the direction of the step that leaves the start; with `new_path`
(0x100) the unit's path (0x1c0 cleared first) gets the directions of the
other steps from the last, each through `add_path_step`, which adds one at
the end of the unit's path (`path`, 0xc0, of 0x100 bytes, and its length
at 0x1c0), and where it is full moves the path a byte to the front, the
first dropped (Steam a byte at a time, GOG with `rep movsb`).

The hand-written search has the two tables as constants. Its frame keeps
neighbor_offset's offsets, at 0x30 and 0x2c below its entry esp, and calls
below them; callers read nothing else of it, nor of what `add_path_step`
leaves in eax (which differs between the releases: the count, or `this`).

The tester runs the search over the cost's worlds (`path-search-net`),
from places on the map to any (now and then the start itself or off the
map), with the net's kept pair and the other the same two arrays, and with
`keep_arrays` now and then the net's key the search's, so that it goes on
from what the arrays hold. The direction tables keep the image's bytes
(`image`). A net of width 0, whose search divides by it, is in random
states only; a roads' search with no city at its start faults, as the
original does.

## The world's turn

What `perform_interturn` runs after the players' production phases
(`civ3/game/world_turn.cpp`, native in both releases), read from Steam's
disassembly; GOG's is the same code but for blocks and registers and its
frames (the climate's 12 bytes smaller, the resources' and a city's plague
turn's 4 larger, with the locals passed on at offsets of their own). All
are cdecl without arguments but those noted. The GAME section's fields that
they read lie past the 0x14 bytes of `game_setup` that the tester keeps,
and are read at globals of their own (`game_setup_plague`,
`game_setup_eruption_period`).

### The plague

The game's PLGI record (`Game::plague`, 0x3e0, `PlagueLayout`) holds the
plagues that have ended (`occurrences`, +0x20), the date one came
(`start`, +0x28) and the date of the last turn that looked (`checked`,
+0x98); a city's CTPG (`City::ctpg`, 0x388) whether it has it (`infected`,
+0x28), the year it caught it (+0x24) and its losses (+0x2c). A year of 0
counts as 1 throughout.

| Function (Steam / GOG) | What |
|---|---|
| `world_plague()` (0x004fe5c0 / 0x004f5250) | outside a network game, with the GAME's `permit_plagues` and fewer than `plague_max_occurrences` ended: its date of now on the stack (0x7c below the entry esp). The first time (GAME +0x1b90, the variation drawn, -1), the variation is drawn and the earliest start moved by a draw of 100 of the variation × the grace period / 100 (centred), where that is later than now. The `checked` year read, `checked` set to now; at the start year, or past it where the last turn was before it, `start` is set and each city has its turn; within the duration after `start` each has its turn; after it, each city's plague ends, one more occurrence, and the next start is drawn as much around now plus the grace period |
| `city_plague_turn()` (0x004bac00 / 0x004b3c30, thiscall on a city) | its chance at a draw of 0x400: its size (at most 12) × 5, × 10 where connected to its owner's capital (`trade_net_connected`), plus its third tile yield × 5, plus four of its size more for a small city (`city_size_level` 0) with a bombard defence; then × the strength / 100 + half, an eighth where the owner knows tech 8 **[guess: Medicine]**. A city free of it catches it below the chance (0x004ba6e0, which sets the year, one loss and a citizen, and tells its owner). Where it has it, each land unit on its tile not of ability 0x1d dies (`unit_despawn`) at a draw of 0x800 below the strength + 5 × its losses (at most 20), counted as a loss, with `PLAGUE_KILL` to its owner on the screen; a citizen (of a city above 1) at a draw of 0x6e8 below the same, with `SUMMARY_PLAGUE`. Then the city screen the plague asked for (`zoom_to_city`), and its animation of the plague (0xb) where the screen player has explored its tile, or its release where it is free. The tile's stack's next slot is a local 4 below the entry esp |
| `city_plague_end()` (0x004bb070 / 0x004b4090, thiscall on a city) | `infected` and the losses cleared, the plague's animation released |

### The resources

| Function (Steam / GOG) | What |
|---|---|
| `world_resource_upkeep()` (0x004fe000 / 0x004f4cb0) | every fifth turn (`OutputDebugStringA` of "performing resource upkeep..."), each tile's luxury or strategic resource (GOOD `type` 1 or 2) whose owner (a colony's `building_owner`, else the territory's but the barbarians') knows its GOOD's tech and has the tile's `connected_city` word not -1 **[guess: works it]** runs out at a draw of 1 in its `disappearance_probability` |
| `map_resource_runs_out(x, y, tell)` (0x005e5130 / 0x005d5d00, thiscall on the map) | the resource off the tile (`set_resource(-1)`) and the map's count, a colony there removed, and `GOODDISAPPEARED` where `tell`. A strategic one comes back: the tiles in an order shuffled by draws (a block from `operator new`, unchecked), a player in the game drawn of 32, then the first tile of its territory in a city's area that the map's vtable slot 0x44 allows, else the first of its territory so allowed, else the first that 0x006031b0 allows; its count up, and `GOODAPPEARED` to the person whose territory it is where it knows the tech. The trade network's resources are recomputed |

### Volcanoes and global warming

`world_climate()` (0x004fd670 / 0x004f4380). Outside a network game, with
its date of now on the stack: where the game's date (`Game::date`) counts
in another unit it is reset; the years since it (at most 50), where more
than 1, give each volcano (terrain 10) its turn by its stage (Tile's
`unknown_34`): a dormant one (0, or above 4) at a draw of the GAME's
`eruption_period` below the years starts smoking at a stage drawn of 4 (1
to 3 with the smoke's effect, 0x005e9b50, and `VLC_ACTIVE` where the
screen player has explored it; the fourth silently), else stays dormant
(0x005e9d10 stops its effect); a smoking one goes on to the next stage; the
fourth erupts (`VLC_ERUPTS`, the lava's effect): the vector of lava at
0x00a4abd0 is sized to three {-1, -1}, and each of the eight neighbours on
the map, while fewer than three flowed, has lava at a draw of 100 below 15,
25 beside a tile of the vector, which 0x004fd330 lays (its units and city
**[guess: its extent]**), and the volcano itself last. Then the game's date
becomes now (also where the years went back).

The world's pollution is its cities' `city_total_pollution` and
`Game::unknown_040` squared; `Game::warming_level` (0x44) becomes 3 above
half the tiles, 2 above a quarter, else 1 for any. As many times as a tenth
of it and one, at a draw of the tiles below it, a tile drawn at random that
is not water turns to the terrain its `terrain_rule_74` gives (below the
terrain count, `map_change_tile_terrain`), its flags 0xc cleared, and the
person who sees it now is told: `GLOBALWARMING` with both terrains' names
for a terrain below 4, else `GLOBALWARMING_FOREST_JUNGLE`. The draws' limit
is the dword at the map's `tile_count`, the word after it with it.

### Barbarian camps

`player_place_barbarian_camp()` (0x0056ba60 / 0x0055f9f0, thiscall on the
barbarians, which the production phase and the uprising call): none for
another player or a map below 16 tiles. Up to a sixteenth of the tiles
are drawn; the first that is on neither the first nor the last row, that
`map::camp_site_ok` (0x00602cb0, "What is placed" below) allows, that has
no unit on it or the 24 around (`combat_occupier_at(-1, 1)`) and that has
a nearest city on its landmass gets the camp's overlay (0x80) and the
tribe that is the first not in use of that city's owner's culture group,
from one drawn of 15 (0x4b for none), with two of the RULE's
`basic_barbarian` there at experience 0.

The tester runs them in the production phase's world, built through the
screen player for those without arguments (`phase-id`), a city of it
(`phase-city`) and its map with a vtable of the tile lookups (`phase-map`):
the plague's GAME fields and dates, the cities' plague and animations, the
tiles' resources, stages and stacks, the GOOD records, the colonies' list
and a vector of lava already at the size an eruption gives it (its resize
copies an insert the tester cannot copy). The climate's states with the
world's random pollution in the millions run past Unicorn's limit
(`gen_overrides.TRAP_SHARE_REASONS`). The plague session
(`saves/huns_plague_resources.SAV`) reaches the plague and a resource
that runs out (`docs/re/players.md`, "The turn's rare events").


## Generation

A new game's map (#219) is made by the map's vtable slot 0x74,
`Map_impl_generate` (0x005fadd0 / 0x005eb580, thiscall, `ret 0xc`,
`map::generate(seed, several_people, seafaring)`), which the new game's
setup reaches through 0x005e0950 / 0x005d16f0 (`map::generate_world(seed,
seafaring)`, "A generated map" below) with the world seed. `several_people`
is a multiplayer or hotseat game (its low byte is read), `seafaring` the
players whose civilization is seafaring (`docs/re/players.md`, "A new
game's start"). Its steps, in order, each followed by a step of the
progress dialog (the map's slot 0xc, 0x005e0940, which stays a call
through the vtable):

| # | Steam / GOG | What | Hand-written |
|---|---|---|---|
| 1 | slot 0x78, 0x005fac90 / 0x005eb440 | every tile reset to ocean (13), without renumbering (`map::reset_terrain`) | #221 |
| 2 | | the seed stored at 0x1ec, after the reset cleared it | #226 |
| 3 | 0x00601d30 / 0x005f1f50 | the world's settings' final values (`map::finalize_settings`) | #221 |
| 4 | 0x005fc7e0 / 0x005eceb0 | land and water (`map::make_land`) | #221 |
| 5 | 0x005fcd90 / 0x005ed440 | for continents (`final_landmass` 1) only: the two largest kept apart (`map::separate_continents`) | #221 |
| 6 | 0x005fe5d0 / 0x005eeb00 | coasts and seas (`map::make_coasts`) | #221 |
| 7 | 0x005fd560 / 0x005edb70 | hills, mountains and volcanoes (`map::make_hills`) | #222 |
| 8 | | where the landmasses' count (slot 0x88) is not 0, a word per landmass at the map's 0x38, zeroed; and where there are tiles, a word per tile at 0x3c, -1 | #226 |
| 9 | 0x005fd7e0 / 0x005eddb0, 0x006011a0 / 0x005f1480 | the regions (`map::make_regions`), then their terrain by the climate, forests and snow (`map::make_climate`) | #222 |
| 10 | | the words at 0x38 and 0x3c freed, the pointers cleared | #226 |
| 11 | 0x005fcf50 / 0x005ed5d0, 0x006003d0 / 0x005f07d0 | a lake on each large landmass without fresh water (`map::make_lakes`), then the rivers (`map::make_rivers`; "The lakes and the rivers" below) | #223 |
| 12 | | each desert tile (`terrain_type` 0) with a river (`has_river`) becomes a flood plain (`set_terrain_at(4, -1, -1)`), in the tiles' order | #226 |
| 13 | slot 0x80, 0x005fb6f0 / 0x005ebe80 | the terrain's fixes and art (`map::fix_terrain`) | #222 |
| 14 | | bit 22 of every tile's features cleared (`clear_flags(2, 0x400000)`) | #226 |
| 15 | 0x006020d0 / 0x005f22a0, 0x00601fd0 / 0x005f21b0, 0x00601ea0 / 0x005f2090, each `(1)` | the resources (`map::place_resources`) and the goody huts (`map::place_huts`, none for no barbarians, `barbarian_activity` -1), "What is placed" below; then the bonus grassland (`map::add_bonus_grassland`), "The land's terrain" below | #224, #222 |
| 16 | 0x005fe9c0 / 0x005eeee0 | the start locations (`map::place_start_locations`), `(1, 0, a ? -1 : 1, !a, b)` of the low byte of `a` | #224 |

Slot 0x74 itself is hand-written in `civ3/game/map_generate.cpp`
(`civ3/include/civ3/game/new_game.h`, #226), which calls the steps
directly, but slots 0x78 and 0x80, which stay calls through the vtable, as
the original's and the other steps' calls of the map's slots; the steps of #221 are in `civ3/game/map_generation.cpp`
(`civ3/include/civ3/game/map_generation.h`), with the noise maps that they
and the later steps draw from, those of #222 in `civ3/game/map_terrain.cpp`
("The land's terrain" below), of #223 in `civ3/game/map_rivers.cpp` and of
#224 in `civ3/game/map_placement.cpp`. Slot 0x74 pushes two registers, and
0x005e0950 keeps a frame of 0x18 bytes, in both releases: the rewrite calls
from those depths, so that slot 0x80's Extras chore runs where the
original's does (its explode work buffer, which the heap keeps, holds
addresses of the frames). Each step that draws seeds a generator of
its own on the stack from the seed (`docs/re/rand.md`, "The map
generator's seeds"), so the same seed and settings give the same map.

### The settings

The WCHR record's settings (`WorldCharacteristics`, the map's 0x04 to 0x30)
are pairs: the value chosen on the World Setup screen, then the one the map
was made with. Their names are those of `conquests.ini`'s keys
(`WorldAridity` and `ActualWorldAridity` and so on, `docs/re/exe-os.md`).
The values, read from the keys after picking each choice on the screen
(the leftmost choice of each group, then the defaults the WCHR reader
gives, 1, at the middle):

| Field (chosen, final) | Screen | 0 | 1 | 2 | Random |
|---|---|---|---|---|---|
| `aridity`, `final_aridity` (0x04, 0x08) | Climate | arid | normal | wet | 3 |
| `chosen_barbarian_activity`, `barbarian_activity` (0x0c, 0x10) | Barbarians | sedentary | roaming | restless | 4; -1 is no barbarians, 3 raging |
| `landmass`, `final_landmass` (0x14, 0x18) | Land Mass | archipelago | continents | pangaea | 3 |
| `ocean_coverage`, `final_ocean_coverage` (0x1c, 0x20) | Water Coverage | 80% | 70% | 60% | 3 |
| `temperature`, `final_temperature` (0x24, 0x28) | Temperature | cool | temperate | warm | 3 |
| `age`, `final_age` (0x2c, 0x30) | Age | 3 billion | 4 billion | 5 billion | 3 |

The screen shows the land masses' nine pictures as pangaea, continents and
archipelago, each at 80%, 70% and 60% water, and the temperatures as warm,
temperate and cool: the leftmost picture gave `WorldLandmass=2`,
`WorldOceanCoverage=0`, and Warm `WorldTemperature=2`. That 0 is the
archipelago is the land step's: it makes the most landmasses for 0 and
asks for three, and it parts two continents for 1.

`map::finalize_settings` (0x00601d30 / 0x005f1f50, thiscall on the map):
a generator seeded with the seed plus 0xcc98, stepped three times; then
each final value is the chosen one clamped, or where that is the random
choice (3) a draw of 3 (`random_int(3)`), in this order: the ocean
coverage (clamped to 0 to 4 by `clamp_int`, so a chosen 4, which no
screen offers, stays: the land step reads it as 40% water), the climate
and the age (`clamp_int`, 0 to 2), the landmass and the temperature
(clamped inline, 0 to 2), and the barbarians, which are drawn of 5 less 1
for their own random choice, 4, and clamped to -1 to 3. Only the random
choices draw.

### The noise maps

A noise map (`NoiseMap`, 0x20e8 bytes) is a grid of 129 by 65 bytes at
0x20, by x then y, after the map's width (0x00) and height (0x04) in
tiles, flags (0x08), a generator (0x0c) and the scales from a tile to the
grid, 128 / width (0x10) and 64 / height (0x18), doubles. The steps keep
them in their frames, hence the `_chkstk` of their callers (0x62fc bytes
for the land's three); they have no constructor, but the frames inline the
generator's (`state = 0`). The flags:

| Bit | `NoiseMap::` | What |
|---|---|---|
| 0 | `wraps_x` | the column x = 128 is a copy of x = 0, and the fill draws no last column |
| 1 | `wraps_y` | the row y = 64 a copy of y = 0, and no last row drawn |
| 2 | `percent` | `at` gives the value × 100 / 256 |
| 3 | `low_poles` | the rows y = 0 and 64 are 0, instead of bit 1's copy |
| 4 | `two_seams` | `carve` cuts a second seam |

| Function (Steam / GOG) | What |
|---|---|
| `noise::fill(width, height, frequency, flags, seed, carve)` (0x005f13a0 / 0x005e1b60, thiscall, `ret 0x18`) | stores the size, flags and scales (`fild`, `fdivr` of 128.0 and 64.0, under the precision control), seeds the generator with `seed` or for 0 `timeGetTime()`, and steps it once. The coarsest level is `6 - frequency` clamped to 0 to 6 (by the subtraction's sign, which wraps for a frequency near INT32_MIN), its cells `2^level` apart drawn of 256 each; at each finer level, row by row of x, a cell in an odd row and an odd column of that level is the average (>> 2) of the four at its corners, one in an odd row or column only the average (>> 1) of the two beside it along that, plus a draw of `2^(8 - k)` less `2^(7 - k)` at `k` levels below the coarsest, clamped to a byte. The edges are fixed by the flags before each level and after the last; then, where `carve` is not null, `carve(carve)`. Returns its `seed` argument, which callers read the upper half of in eax |
| `noise::carve(by)` (0x005f17e0 / 0x005e1fd0, thiscall, `ret 4`) | for each row y and i from 0 to 15: the seam's x is `(by[96][y] - 128) / 8` (towards zero), and the cells i to either side of it, wrapped round 128, become `cell × i / 16`; with `two_seams`, the cells i to either side of `(by[32][y] - 128) / 4 + 64` become `(cell × i + 16 - i) / 16`. Each seam's x is read again for each i, after the writes before it. Then x = 128 is a copy of x = 0. The land's step carves its noise maps with a map of frequency 2 of its own, so that the land leaves water between its east and west edges, and for continents a second band of it across the middle |
| `noise::at(x, y)` (0x005f19a0 / 0x005e2180, thiscall, `ret 8`) | `fx = x × scale_x` and `fy = y × scale_y`, truncated (`_ftol`) to the cell (ix, iy) and with fractions `rx = fx - ix`, `ry = fy - iy`; the value is `v00 (1 - rx)(1 - ry) + v10 (1 - ry) rx + v01 (1 - rx) ry + v11 ry rx` of the four cells from (ix, iy), each product and sum rounded in that order (the releases' x87 code differs in its stack, not its operations), truncated, clamped to 0 to 255, and with `percent` × 100 >> 8 |
| `noise::threshold(percent)` (0x005f1a90 / 0x005e2280, thiscall, `ret 4`) | the percent's low byte clamped to 100; the guess starts at `percent × 255 / 100` (0 returns 0) and bisects the bytes between 0 and 255: where more than `percent` of the 128 × 64 cells, in whole percent (`count × 100 >> 13`), are below the guess, the guess is the upper bound and the next the average with the lower, else the lower bound and the average with the upper, until the guess comes back to the lower bound, which it returns: about the value below which `percent` of the cells are |

### The steps

`map::reset_terrain(terrain, renumber)` (slot 0x78, 0x005fac90 /
0x005eb440, `ret 8`): clears the map's `unknown_164` and `seed`, and resets
every tile (`Tile::reset`, through the map's `tile_unchecked`) to the
terrain; 14 to 23 stand for a base terrain with more (a jump table): 14
grassland with features bit 16 (the bonus shield, "The land's terrain"), 15 snow-capped
mountains (bit 20), 16 a pine forest (bit 21), each set with `set_flags(2,
bits)`, and 17 to 23 desert, plains, grassland, hills, mountains, forest
and sea with `set_landmark(1)`. With `renumber` it then calls slots 0x7c
and 0x80. The generation passes `(13, 0)`; the other terrains and
`renumber` are for callers through the vtable that no session reaches,
which the rewrite keeps.

`map::make_land` (0x005fc7e0 / 0x005eceb0): its generator is seeded with
the seed plus 0xcc98 and stepped twice. By the final ocean coverage it
takes two shares of the cells, the land's and the sea's: 82 and 67 for 0,
72 and 57 for 1, 42 and 27 for 4, else 62 and 47. Its noise maps wrap east
to west always, and north to south where the map does, else have
`low_poles`; continents add `two_seams`. Then, for the k-th noise map made
(k counting on over the retries), with `s = seed + 113k`:

- an archipelago: the land's map of frequency 3, seeded `~s`;
- else a seam map of frequency 2 seeded `s + 0x3039` (wrapping as the map
  does north to south, no other flag), then the land's of frequency 2
  seeded `~s` carved by it; for continents also a detail map of frequency
  3 seeded `s`, carved by it too, which the land's cells are averaged
  with.

The land's map's thresholds of 96%, the land's share and the sea's give
three cuts. While the land's cut is 70 to 130 (in the first ten maps, 80 to
120 in the next five, any after) another map is made. Then each tile, by
its place (`index / (width / 2)`, its row, and twice the remainder plus
the row's parity), with its noise `at(x, y)` (`set_terrain_at`):

- above the top cut, where a draw of 50 gives 0: sea;
- else above the land's cut: grassland where one of its eight neighbours'
  noise (`neighbor_offset` 1 to 8, wrapped as the map wraps, on the map)
  is above it too, else it stays as the reset left it, ocean;
- else sea above the sea's cut, ocean below.

Then the landmasses are found
(slot 0x7c) and, unless they suit the landmass, all of it is made again,
up to ten times; with the list sorted, the land's first and the largest
first, they suit:

- an archipelago: three or more landmasses, the third land and the
  largest less than twice it;
- continents: three or more, the second land and the largest less than
  three halves of it, and the third water or less than a quarter of the
  largest;
- a pangaea: two or more, the second water or less than an eighth of the
  largest.

`map::separate_continents` (0x005fcd90 / 0x005ed440), for continents
only: `k = (width + height) / 2 / 50` (each towards zero), at most 4; for
each tile of landmass 1 (the second largest) each of the `(2k + 5)^2 - 1`
tiles around it (`neighbor_offset`) that is on the map and of landmass 0
makes it sea again, once for each such tile. Then the landmasses are found
again.

`map::make_coasts` (0x005fe5d0 / 0x005eeb00): each water tile with land
among its eight neighbours becomes coast (11), in the tiles' order, so that
later tiles see the coast as water; then each ocean tile (13) with a coast
among its neighbours becomes sea (12), unless its features have bit 22,
which nothing in these steps sets and step 14 clears: a tile that the
terrain's fixes keep ("The land's terrain").

`map::find_landmasses` (slot 0x7c, 0x005fb010 / 0x005eb7d0): the map's
landmasses cleared (slot 0x1c), every tile's landmass set to -1, then from
each tile not yet in one a walk, breadth first, through a queue of tile
indices (`operator new`, a word per tile, its head and tail words that
wrap): a water landmass through the four tiles that share an edge with a
tile, (1, -1), (1, 1), (-1, 1) and (-1, -1) (a table at 0x0068d600 /
0x0067055c, its dy at +0x10), a land one through the eight
(`neighbor_offset` 1 to 8), joining the tiles of its kind not yet of it.
A local landmass (constructed, reset with whether it is water, at 0x34
below the entry esp in both releases) counts them, gets the index of the
count of landmasses at its start (slot 0x88) and is added to the map's
list (slot 0x18, a copy); then the list is completed and sorted (slot
0x14, 0x005e8340 / 0x005d8ea0, which completes it as the CONT section's
reader does and sorts the records with `qsort`, the land's first and the
largest first, renumbering the tiles), the queue freed and the local
landmass destroyed as its DataIO.

### The land's terrain

The steps of #222 (`civ3/game/map_terrain.cpp`) turn the land, grassland
after `map::make_coasts`, into its terrain, and slot 0x80 fixes what the
terrain's art can't draw. Each keeps the original's frame only for the
locals whose addresses it passes on: its generators, its noise map (at
0x20e8 below the entry esp, as `map::make_land`'s third) and
neighbor_offset's two dwords, at the original's places (some of which
differ between the releases). Several shuffle the tiles first: from the
first, each index in turn is swapped with one drawn at or after it
(`random_int(count - i) + i`), in words (the regions, the climate) or
dwords (the bonus grassland).

`map::make_hills` (0x005fd560 / 0x005edb70): a noise map of frequency 2
that wraps east to west (seeded with the seed plus 0x9a2112), then a
shuffle's draws from a generator seeded with the seed plus 0xd431, whose
order nothing reads. The final age (the map's 0x30) picks the thresholds
of the noise map (`noise::threshold`) and a share: 18%, 28%, 55%, 65% and
77% for 3 billion years, 20%, 25%, 63%, 70% and 77% for 4, 21%, 24%, 66%,
70% and 74% for 5, and 94, 96 or 98. Each grassland tile (`terrain_type`,
through the map's `tile_xy`) whose noise (`noise::at`) is at most the
fifth threshold becomes mountains (6) from the fourth on, or a volcano
(10) where a draw of 100 is at least the share; hills (5) from the third
on, or between the first and the second. The older the world, the fewer
hills, mountains and volcanoes.

`map::make_regions` (0x005fd7e0 / 0x005eddb0), between step 8's
allocation and step 10's free of the map's words at 0x38 and 0x3c, which
it and the climate are the only readers of (`MapLayout::landmass_regions`
and `tile_regions`): every tile's region none (0xffff) and every
landmass's count of regions 0 (to slot 0x88's count), then the tiles
shuffled (a generator seeded with the seed plus 0xd431). Each land tile
(`is_water`) without a region in that order starts the next region of its
landmass (`map::grow_region(x, y, count)`), but where the landmass's count
is 0xffff, which no map reaches: then it takes the region of a neighbour of
its landmass, first among the tiles after it in the order without one, of
the four that share an edge with each (from one of them by a draw of 4,
the table at 0x0068d600), else of the eight (from one by a draw of 8),
until it has one. The coordinates' checks there are of their low words,
as in several of these steps, which a map's sizes never tell apart.

`map::grow_region(x, y, region)` (0x005fdf10 / 0x005ee470, `ret 0xc`; its
408 calls in the golden master are 408 regions): a generator seeded with
the seed plus 29 times the region and stepped four times. Sixteen walks
each start at (x, y), wrapped: a tile without a region takes it at once;
else a step goes to a tile that shares an edge with it (from one of the
four by a draw of 4, trying them in turn), on the map, of the landmass and
of the same kind as (x, y) (`is_hills_or_mountains`), in no region or this
one, and the walk ends after three steps or at a tile without a region,
which takes it. Where no tile will do, the walks end. A region of fewer
than four tiles gives its tiles away again: (x, y)'s first neighbour
(`neighbor_offset(1)`), then (x, y) itself, where they are in it, take the
region that two or more of the four tiles that share an edge with them
are in, else the last of them in one (of this landmass, but not this
region), until the count stops changing; the four words of that choice
are the frame's last eight bytes, and only those of tiles on the map are
written, so a tile at the map's edge reads what the last choice, of this
call or an earlier one, left there, which the rewrite keeps at the same
place. Before a map's first choice, the words are what the regions' shuffle
left at that depth, which differs by release (its last draw, `random_int(1)`:
in Steam the limit as a double and as a dword, in GOG `_ftol`'s result's
upper half and control words). The rewrite doesn't reproduce those: a
generated map never wraps north to south, and its land's noise map has low
poles (`map::make_land`), which keeps its land off the first and last rows
**[likely]**, so that no tile of a region has a neighbour off the map. In 600 maps of `seed-check.sh` no
choice skipped a neighbour, and with the words poisoned (0x7777, 0 and
0xffff) every one of 600 maps per release came out as the original's; only
the tester's maps, with land on their edges, read them (`known.py`).
The landmass's count is one more where the region kept a tile.

`map::make_climate` (0x006011a0 / 0x005f1480): the final temperature (the
map's 0x28) and climate (0x08) set the bands of a tile's chill (its
latitude, made colder or warmer by a noise map and by water):

| Temperature (cool, temperate, warm) | jungle below | cold above | tundra above latitude | marsh below | marsh per nearness |
|---|---|---|---|---|---|
| 0, 1, 2 | 3, 4, 5 | 35, 50, 55 | 45, 60, 65 | 10, 12, 16 | 3, 5, 7 |

| Climate (arid, normal, wet) | jungle | plains between | desert between | marsh on jungle, grassland |
|---|---|---|---|---|
| 0, 1, 2 | 1 less, as is, 2 more | 12 and 44, 14 and 42, 16 and 40 | 13 and 34, 17 and 30, 20 and 27 | 7 and 2, 10 and 5, 15 and 8 |

A noise map of frequency 3 (seeded with the seed plus 0x1e1735; wrapping
north to south where the map does, else with `low_poles`), and the tiles
shuffled (a generator seeded with the seed plus 0xf0ff3). For each land
tile in that order, its latitude is `180 × |height / 2 - y| / height` (0 at
the middle row, 90 at the edges) and its chill the latitude plus `(noise -
128) × 30 / 256` (each division towards zero); its nearness is 2 where one
of its 8 neighbours is water, 1 where one of the 24 within two is, else 0,
and its chill is two more per nearness in the band from 23 to 47, else one
less. Above the cold band the
tile gets the pine forest's bit (21, `set_flags(2, 0x200000)`), and
between the middle of the jungle and cold bands where a draw of 100 is
under 50. Unless its region is done, its terrain is grassland, or plains,
or desert between their bounds, and jungle (8) below the jungle band, else
tundra (3) above the cold band at a latitude above the tundra's; below the
marsh band, grassland and jungle become marsh (9) where a draw of 100 is
under their share plus the nearness times the temperature's. Then
`map::spread_terrain(x, y, terrain, visited)` (0x00601ac0 / 0x005f1ce0,
`ret 0x10`) sets it over the region: it marks the tile in `visited` (a
byte per tile from `operator new`), stops at hills, mountains and
volcanoes, sets the terrain where it is not grassland (`set_terrain_at`,
-1, -1), and goes on, depth first, to each of the 8 neighbours on the map
of the same landmass and region that is not hilly and not visited. So a
region takes its first tile's climate.

Then a second noise map of frequency 5 (seeded with the seed plus
0x34b59e) and its 70% and 100% thresholds: each land tile, but desert
(by its base terrain), jungle, marsh, hills, mountains and volcanoes,
becomes forest (7) where its noise (10 less on plains) is between them.
And each mountain tile gets snow (bit 20, `set_flags(2, 0x100000)`) where,
of the 49 tiles within three of it in `neighbor_offset`'s order (itself
first), a tile on the map whose base terrain is tundra, or within two that
is snow-capped (`is_snowcapped`), meets a draw of 100 under a chance of 50
that halves at the 9th and the 25th tile (where those are on the map), the
first of the next ring; the first such draw that passes ends the search.

`map::add_bonus_grassland(factor)` (0x00601ea0 / 0x005f2090, `ret 4`, step
15's third, `(1)`): a generator in the argument's slot, seeded with the
seed plus 0x8cf78, times the argument; the tiles shuffled in dwords; then
each tile in that order whose base terrain is grassland and that has no
resource (`get_resource`, -1; the resources come before it) gets bit 16 of
the features (`set_flags(2, 0x10000)`) where a draw of 3 is 0. Bit 16 is
the bonus shield: `map_shield_yield_at` (0x005e6a20) adds one shield to
grassland with it (`has_feature_16`), 0x006031b0 (#224's site check of a
resource) asks it too, and the reset's terrain 14 sets it.

`map::fix_terrain` (slot 0x80, 0x005fb6f0 / 0x005ebe80): the two fixes,
then the Extras chore (`docs/re/dcl.md`, "The game's callers"): from the
year 2003 on (`GetLocalTime`) and where `_access("Extras\Jaimo.zip", 4)`
fails, `Civ3XInf.dat` decompressed into a temporary file (`decompress_file`,
at 0x41c below the entry esp as in the original, with the temporary file
at 0x40c and the time at 0x41c, whose explode work buffer the heap keeps)
and moved there (`MoveFileA`), which fails in both installs, then the
temporary file destroyed. The chore is a function of its own in the
rewrite, which changes no game state; its fate is #148's. The map's
vtable calls slot 0x80 from `map::reset_terrain` (with `renumber`), step
13 and `change_tile_terrain`, which marks the changed tile's 8 neighbours
with bit 22 around the call.

`map::fix_tundra_and_coasts` (0x005fb7a0 / 0x005ebf30): for each tile in
order, a tundra (by its base terrain) with a neighbour (of the 8, on the
map) that is land other than tundra or grassland becomes grassland, and
forest again where it was forest (`set_terrain_at(2, x, y)`, then 7); a
sea or ocean with a land neighbour becomes coast (11). Each stops at the
first such neighbour. Where the tile has bit 22, it stays as it is and
each such neighbour changes instead: to grassland (forest again where it
was) or to coast. So bit 22 is a tile that the fixes keep: change_tile_terrain
marks the neighbours of the tile it changed, so that the fixes change that
tile again rather than them, and step 14 clears it after the generation's.

`map::choose_terrain_art` (0x005fbb90 / 0x005ec2d0): each tile's art
(`set_art`, the set << 8 | the picture) shows the four tiles that meet at
its north corner, (x, y - 2), (x - 1, y - 1), (x + 1, y - 1) and (x, y),
wrapped, each off the map as coast. Its generator is seeded with the seed
plus 101 times the tile's index plus 0x1d9d3, stepped five times. It
counts their base terrains (an array of 14 on the frame, before the four
terrains: a base terrain of 14 or 15, which no TERR record has, counts in
the first two tiles' terrains, as the rewrite keeps). Where four meet, it
tries to change the tile once, then counts again:

1. to the base terrain of the tile up and to the side of its row's parity
   (x + 1 in odd rows, x - 1 in even ones, y - 1), where that is water or
   land as the tile is, "Fixed on 1st try!" to the debugger
   (`OutputDebugStringA`);
2. else of the other tile up (x ∓ 1, y - 1), the same, "Fixed on 2nd
   try!";
3. else of the tile two rows up (x, y - 2), water or not, and the tile two
   rows down (x, y + 2) becomes coast where it is water; "Fixed on 3rd
   try!", and the landmasses are found again (slot 0x7c) after all tiles,
   as this one may have turned land into water.

`set_terrain_at` tells the map's display at (x, y) here. Where four still
meet, the art is set 6, picture 80. Otherwise a picture is, per tile of
the four, a digit of 0 to 2 times 1, 3, 9 and 27, and the set:

| Base terrains that meet | Set | Digits (0, 1, else 2) |
|---|---|---|
| four of water (coast, sea, ocean) | 6; 8 or 7 where all are ocean or all sea, with a picture of a draw of 81 | coast, sea, ocean |
| tundra among them | 0 | tundra, grassland |
| three, no water | 4 | desert, grassland |
| three, no grassland | 3 | desert, plains |
| three, desert | 2 | desert, grassland |
| three, else | 1 | plains, grassland |
| two, grassland and desert | 2 or 4, by a draw of 2 | |
| two, grassland and plains | 1 or 4, by a draw of 2 | |
| two, grassland and another (water) | a draw of 3, or 5 | (below) |
| two, desert and plains, or desert and another | 3 or 4, 2 or 3, by a draw of 2 | |
| two, plains and another | 1 or 3, by a draw of 2 | |
| one, grassland | 5, a picture of four draws of 2 | |
| one, desert; one, plains | 2 to 4; 1, 3 or 4, by a draw of 3 | |
| none of these | -1 | desert, grassland |

The sets that a draw picks take their digits by the set's row. For
grassland and another, each of the four tiles is 2 where it is water, 1
where it is hills, mountains or a volcano, else 1 where one of the 9
tiles of its neighbourhood (itself first) is neither coast nor grassland
of a non-hilly type, else 1 where a draw of 4 from a generator of that
tile's own (its index, as the tile's) is 0, else 0; where one is 0 the
set is 5 with those digits, else the draw of 3. The function returns 0
in al, which slot 0x80 ignores.

The art sets are the terrain's art files **[likely: the PCX sheets of
`Art/Terrain`, 81 pictures each]**.

### The lakes and the rivers

Step 11 is two steps, the lakes (`map::make_lakes`) and then the rivers
(`map::make_rivers`), each followed by a step of the progress dialog; with
the functions only they call they are hand-written in
`civ3/game/map_rivers.cpp` (`map_generation.h`, #223). The code is the same
in both releases but for the compilers' arrangement of it (GOG's keeps
other values in registers and its frames are smaller); the calls, their
arguments and the jump tables' values are the same.

**The grid of half tiles.** A river runs along the edges between tiles,
and its course is traced on a grid of twice the tiles' coordinates: the
tile (x, y) is at (2x, 2y), the corners of its diamond at (2x, 2y ± 2) and
(2x ± 2, 2y), the middle of each of its edges at (2x ± 1, 2y ± 1). A
tile's place on it is the half of each coordinate, towards zero (`cdq; sub;
sar`). The course's four directions, 0 to 3, are north-east, south-east,
south-west and north-west, steps of (1, -1), (1, 1), (-1, 1) and (-1, -1):
the landmasses' search's steps to the four tiles that share an edge (the
table at 0x0068d600 / 0x0067055c, its dy at +0x10), which these functions
read too. From the middle of an edge, a step of `direction` is the corner
at the edge's end, and a second the middle of the next edge; the two
tiles beside the middle of an edge are a step of `d` and of `d + 2` from
it, where `d = ~direction & 1` is the direction across the edge.

**The rivers' bits.** A tile's `rivers` has a bit per direction of
`neighbor_offset`'s numbering, modulo 8: bit 0 the north (8), 1 the
north-east, 2 the east and on clockwise to 7, the north-west. The odd bits
are the tile's edges, the even ones its corners:

| Bit | Mask | Where | Set by |
|---|---|---|---|
| 1, 3, 5, 7 | 0x02, 0x08, 0x20, 0x80 | a river along the tile's north-east, south-east, south-west or north-west edge | `add_river_edge`, on both tiles of the edge: 0x20 on the one north-east of the middle and 0x02 on the one south-west of it, 0x80 on the south-east one and 0x08 on the north-west one |
| 0, 2, 4, 6 | 0x01, 0x04, 0x10, 0x40 | a river between the tile and the tile at its north, east, south or west corner: along the edges on either side of the corner, its own or those of the tiles beside it that meet there | the rivers' step's last pass (`river_crosses`) |

The evidence: the path search tests bit `direction` of the tile it leaves
for a step to its neighbour `direction` (1 to 8, "The path search"), a
road's step over a river without bridges, so a bit is a direction; the
edge's two masks are the same edge seen from each side (0x20 the
south-west edge of the tile north-east of the middle, 0x02 the north-east
edge of the other); and the last pass sets bit `e` for `e` = 0, 2, 4 and
6 by `neighbor_offset(e ? e : 8)`. The features' river bits (24 to 27),
which `remove_river` clears, neither step sets.

| Function (Steam / GOG) | What |
|---|---|
| `map::make_lakes()` (0x005fcf50 / 0x005ed5d0, thiscall, `ret`) | a lake on each landmass of 75 tiles or more without fresh water (below) |
| `map::make_rivers()` (0x006003d0 / 0x005f07d0, thiscall, `ret`) | the rivers' starts and courses, then the corners' bits (below) |
| `map::river_course(x, y, direction, length, since_fork, turn, straight)` (0x005ffc30 / 0x005f00c0, thiscall, `ret 0x1c`) | one edge of a course; whether it ends at a source, in al |
| `map::river_fork(x, y, direction, length, since_fork, turn, straight, int* scores)` (0x00600100 / 0x005f0530, thiscall, `ret 0x20`) | from a corner, the course on along one to three edges; whether one ends at a source, in al |
| `map::river_edge_appeal(x, y, direction, length, divisor)` (0x005ff610 / 0x005efa90, thiscall, `ret 0x14`) | how much the course wants an edge, -1 where it cannot go |
| `map::river_tile_appeal(x, y, length, rank)` (0x005ff400 / 0x005ef880, thiscall, `ret 0x10`) | how much a course wants a tile ahead, -10 off the map or on water |
| `map::add_river_edge(x, y, ne_sw)`, `map::clear_river_edge(x, y, ne_sw)` (0x005fff40 / 0x005f0370, 0x00600020 / 0x005f0450, thiscall, `ret 0xc`) | the edge's bits of its two tiles, of those on the map, by `add_rivers` (slot 0xf4) or `clear_rivers` (0xd0) |
| `map::river_crosses(x, y, x2, y2)` (0x00600f60 / 0x005f1240, thiscall, `ret 0x10`) | whether a river runs between a tile and the tile at one of its corners, 0 or 1 |

`map::make_lakes`: its generator is seeded with the seed plus 0x7c0 and
stepped three times; a list of the tiles' indices (`operator new`, a dword
each) is shuffled by it (the i-th swapped with the i + `random_int(count -
i)`-th, in order). Then for each landmass (slot 0x88's count, slot 0x84's
records) of 75 tiles or more (the CONT record's count): its tiles in their
order are asked for fresh water (the map's slot 0x60, `map_has_fresh_water`,
at the tile's place) and the irrigation bonus (`tile::irrigation_bonus`) of
the first that has some decides: above 0, the landmass has fresh water and
gets no lake. Otherwise the first tile of it in the shuffled order without
rivers (`get_rivers`) whose tiles around (`neighbor_offset` 0 to 8, the
tile itself and its eight neighbours, wrapped once, those on the map) are
land (`is_water`) with an irrigation bonus not 0 becomes coast
(`set_terrain_at(11, -1, -1)`), and where none is, the first whose tiles
around are land. After all of them the landmasses are found again (slot
0x7c) and the list is freed. Before each irrigation bonus it looks up the
TERR record of the tile's terrain (the map's slot 0x8c with `'TERR'`, of
the base terrain where `terrain_rule_70` is not -1, else the terrain) into
a local that nothing reads: the bonus looks the terrain up itself. The
hand-written step makes the lookup still, in the original's order.

`map::make_rivers`: its generator is seeded with the seed plus 0x87b01,
never stepped first, and shuffles a list of the tiles' indices (words) as
the lakes' does. The rivers' share of the map is `tile_count × 75 / 5000`
(3 in 200), clamped to 0 to 256, less one for each landmass of 37 tiles or
more, which each get one (a byte per landmass, `operator new`). The rest
goes to the landmasses from the last to the second, each `its tiles × the
rest / the tiles of it and those before it` (the sum of all the landmasses'
counts, land and water, kept in a word: a divide error where its low word
is 0), and what is left of it, as a byte, to the first; a rest below zero
(more landmasses of 37 tiles than rivers) adds its low byte, 256 less it.
Then the shares become the ends of each landmass's run of the 256 slots of
starts, a running sum from the second landmass on, up to the first with
none, after which the shares stay as they are.

Each tile in the shuffled order whose landmass has a share is a candidate
start at the corner south of it, where exactly two of the four tiles
around that corner (the tile, the tiles south-west and south-east of it
and the tile south of it, wrapped once, the low words of their places on
the map: one off the map rules the tile out) are water, on one side (the
tile and the one south of it differ): the corner where a coast meets the
land. Its score is 8 for each of the 121 tiles within 5 of it
(`neighbor_offset` 0 to 120, on the map as above) of its landmass, plus by
their terrain, for those within 2 (25), 1 (9) and the tile itself: 8, 16
and 32 more, 16, 32 and 64 for a jungle, 32, 64 and 64 for a marsh, none
for a flood plain (a byte table, 0x00600f48 / 0x005f1234). Its landmass's
run of slots (from the share before its own to its own) keeps the starts by
their scores, the best first: the candidate goes after the first slot whose
score is below its own (a word) unless a start in the run, its slots
without one too (which hold tile 0, at (0, 0)), is within 3 of it (half the
sum of the two coordinates' distances, the shorter way round where the map
wraps). The original's search leaves its index one past the slot it
found, so the candidate takes the next slot, the starts after it move down
one (their indices made again from their places) and the last of the run
is dropped; the slot found keeps its start, and a landmass with a share of
one river never gets one.

Then each start, in the slots' order, is traced from the middle of the
edge between the corner's two land tiles (the sum of their places, the
water's left out): `river_course(x, y, d, 0, 0, 0, 0)` with `d` away from
the corner, 1 (south-east) where the tile and the one south-west of it are
water, 2 where only the tile is, 0 where only the one south-west of it
is, else 3. The list of tiles is freed, and each tile's corner bits are
set: for its north, east, south and west neighbours on the map,
`add_rivers(1 << e)` (`e` 0, 2, 4, 6) where `river_crosses` says a river
runs between them. Then the shares are freed.

`map::river_course`: a course more than 20 steps long ends at once: the
corner behind the edge (`(x, y)` less a step of `direction`) is its
source, and the tile north of that corner (`(x / 2, y / 2 - 1)`, wrapped
once, not checked against the map) becomes mountains (`set_terrain_at(6,
-1, -1)`, through the map's slot 0x30). Otherwise the edge gets the river
(`add_river_edge`, across the direction), and the three edges on from the
corner ahead, a quarter turn left, straight on and a quarter turn right,
get their appeals, in that order: the left one -1 where the course has
turned left twice (`turn` below -1), else divided by 2 where it has turned
left once (-1); straight on divided by `2^(straight - 1)` after two or more
steps straight; the right one as the left. Where all three are below 0 the
course ends: at a source at the corner ahead, where it is 4 steps long or
more and 2 or more past its last fork, else not, and the edge loses its
river again (`clear_river_edge`). Otherwise the fork goes on from the
corner, and where no branch of it ends at a source the edge loses its river
too. So a river that ends nowhere leaves nothing behind.

`map::river_fork`: its generator is the corner's own, seeded with the
seed plus 42 times the corner's tile index (`(width / 2) × y + (x & 0xffff)
/ 2`, a word) and stepped four times. It orders the three appeals by the
first of the six orders that holds (`s0 ≥ s1 ≥ s2`, then 0 2 1, 1 0 2, 1 2
0, 2 0 1 and 2 1 0), so that ties keep the earlier first. It takes one
branch, the best; two or more past the last fork, where the best is more
than an eighth (`>> 3`) above the second, it takes the second too for a
draw of 2 that is 1 and only where the second is 0 or above; else two, and
the third too for a draw of 2 that is 1, where the third is 0 or above.
Each branch is `river_course` from the middle of its edge, one step
longer, `since_fork` 0 where it forks in exactly two (a three-way fork
counts on), `turn` one less to the left and one more to the right, and
`straight` one more straight on, else 0. A branch whose appeal is below 0
is never taken: a second within an eighth of the best is 0 or above.

`map::river_edge_appeal`: -1 where either tile beside the edge is off the
map or water; or where, two and four steps further in `direction`, the
tiles beside the edge there and those one and a half tiles across it
(three half steps) are off the map or have a river (`has_river`), and the
two beside the edge two steps on are water. Otherwise the tiles beside
the edge six steps on, both on the map, are weighed: for each of
`neighbor_offset` 0 to 48 (within 3) around each, on the map (not
wrapped), `river_tile_appeal(x, y, length, n + 1)`, summed and divided by
`divisor` where it is above 0. The course thus looks three tiles ahead.

`map::river_tile_appeal`: its generator is the tile's own, seeded with the
seed plus 666 times its index (as the fork's) and stepped four times,
before the test that it is on the map; then -10 off the map or on water.
Else a value by the terrain type (slot 0xc8) and the course's length:

| Terrain | Length 0 to 3 | 4 to 7 | 8 on |
|---|---|---|---|
| desert | 2 | 0 | -1 |
| plains, forest, jungle, marsh | 4 | 2 | -1 |
| grassland | 5 | 2 | -1 |
| hills | -3 | 5 | 5 |
| mountains | -3 | 10 | 15 |
| volcano | -5 | -5 | -5 |
| tundra, flood plain, other | 0 | 0 | -1 |

plus `random_int(11) - 5`, doubled where `rank` is 2 or less and doubled
again where it is 1 or less, plus another `random_int(11) - 5`. A rank of
1 is the tile itself and 2 the first of its neighbours only (the north-east
one), which is how `river_edge_appeal` passes `n + 1`: the course near its
mouth wants the lowland, and further on the hills and mountains, where it
ends at a source.

`map::add_river_edge` and `map::clear_river_edge`: the tiles beside the
edge, a step of `ne_sw` (the low byte, as an index of the steps' table)
and of `ne_sw + 2` from its middle, each where it is on the map, get or
lose its bits (the table above). `clear_rivers` removes the river of a
tile that has no bit left (`remove_river`, "The methods").

`map::river_crosses`: `map_neighbor_index(x, y, x2, y2, 9)` (the map's
slot 0x70) gives the corner's direction `n`; the directions before and
after it round the tile, `(n + 7) % 8` and `(n + 1) % 8` (signed), are the
edges on either side of the corner. On each side whose neighbour (that
direction's `neighbor_offset`, wrapped once) is on the map, a river is
there where the tile has that edge's bit or the neighbour has the bit of
its edge that meets the corner (the other direction's); the result is 1
where both sides have one. The rivers' last pass calls it for the corners
only, where the two sides' edges are the river's line through the corner.

`Map_impl_generate` calls the two steps; nothing else calls any of these
functions but each other. The tester's `overrides` suite runs them on a
map of its own (`river-map`, and the larger `river-world` for the two
steps, in the BIG region; `tools/recomp/tests/map_rivers.py`), with the
landmasses as the search finds them and the game's methods for the tiles'
rivers, water and landmasses, and with places, directions and courses'
counts around the thresholds above.

### What is placed

The resources, the goody huts and the start locations, and the map's three
checks of a site, which the rest of the game asks too, are hand-written in
`civ3/game/map_placement.cpp` (`civ3/include/civ3/game/map_placement.h`),
native in both releases, whose code is the same but for the compilers'
arrangement of it. Each step seeds a generator on the stack (`docs/re/rand.md`,
"The map generator's seeds"). A tile's place by its index is as the land
step's (`index / (width / 2)`, its row, by `idiv`, so a width below 2 is a
divide error); its neighbours are `neighbor_offset`'s, wrapped once as the
map wraps and only those on the map, inline in each function; the tiles
are looked up through the map's slots 0x30 and 0x34 and asked through the
tile's vtable, but for `tile_has_city`, `tile_has_colony` and
`tile_has_units` (`get_unit` not -1), which the original calls directly.
The GOOD and TERR records come from the map's slot 0x8c, `(tag, index,
&out)`, or their count for an index of -1.

| Function (Steam / GOG) | What |
|---|---|
| `map::city_site_blocked(x, y, player, check_city)` (slot 0x64, 0x00603000 / 0x005f3160, `ret 0x10`) | whether a city of `player` may stand at (x, y), as a code (below): with `check_city` (a byte, which every caller passes as 1) a city there; a building there (`has_building`) whose `building_owner` is not `player`; a camp there (`has_camp(0)`); its terrain's TERR record's `allow_cities` (0x78) of 0, then 3 for water and 4 for land (`neg al; sbb eax, eax; add eax, 4` of `is_water`); a city on one of the eight tiles around (`neighbor_offset` 1 to 8). Steam keeps the TERR record in the y argument's slot and dx in x's, GOG the record in x's; both keep the loop's code in `check_city`'s |
| `map::camp_site_ok(x, y)` (slot 0x40, 0x00602cb0 / 0x005f2df0, `ret 8`, al) | whether a barbarian camp may be there: not water, no hut, not a start location (`has_feature_19`), no city, colony or units; its landmass (slot 0x84) of 75 tiles or more (`cmp [eax+0x24], 0x4b`); and, `k = (width + height) / 2` (cdq, sub, sar) and each division towards zero (the `0x51eb851f` multiplier, by 100 with `sar 5`, by 25 with `sar 3`), no territory (`get_territory`'s al not 0) within the first `(2 min(k / 100, 4) + 3)^2` tiles of `neighbor_offset` (the tile itself first) and no camp within the first `(2 min(k / 25, 4) + 5)^2`. `player_place_barbarian_camp` calls it directly (`civ3/game/world_turn.cpp`) |
| `map::hut_site_ok(x, y)` (slot 0x48, 0x00602b30 / 0x005f2c60, `ret 8`, al) | whether a goody hut may be there: not water, not a start location, no camp, city, colony, units or resource (`get_resource` -1), and no hut (`has_goody_hut(0)`) within the 49 tiles of `neighbor_offset` 0 to 48 |
| `map::place_resources(multiplier)` (0x006020d0 / 0x005f22a0, `ret 4`) | below |
| `map::place_huts(multiplier)` (0x00601fd0 / 0x005f21b0, `ret 4`) | its generator seeded `(seed + 0x8ace) × multiplier`; nothing where the barbarians are none (the map's 0x10, `barbarian_activity`, -1); else `tile_count >> 5` times (read again each time) a tile index drawn of `tile_count`, and where slot 0x48 accepts its place's low words, the tile's overlay bit 5 (`set_flags(0, 0x20, -1, -1)` of slot 0x34's tile) |
| `map::place_start_locations(reset, seed_offset, middle_slot, group_landmasses, coastal)` (0x005fe9c0 / 0x005eeee0, `ret 0x14`) | below |

The city site's codes (`map::SiteBlocked`), which the units' commands and
the AI's site value (`docs/re/players.md`, "The AI's city sites") test for
0:

| Code | `SiteBlocked` | Where |
|---|---|---|
| 0 | `site_open` | a city may stand there |
| 2 | `site_taken` | a city there (with `check_city`), another player's building, a barbarian camp |
| 3 | `site_water` | a terrain whose TERR record allows no city, of water |
| 4 | `site_terrain` | the same, of land |
| 5 | `site_next_to_city` | a city on one of the eight tiles around |

The resources: the tiles' indices in an order shuffled by a generator
seeded `(seed + 0x180e3) × multiplier`: each index in turn swapped with
one at a draw of `tile_count - i` past it, as the start locations shuffle
theirs. The counts of the map's `resource_counts` are cleared, one per GOOD
record (their count read once, from slot 0x8c). Each resource's share of
the terrains is the TERR records whose resource bits (`[record + 8]`, a
bit per GOOD index) have it, the water's (from index 11 on) five each; its
count is its `appearance_ratio` (for 0, 50 plus two draws of 26) of the
map's `civ_count` (`imul`, then by 100 towards zero), the x87's product
with 0.5 for a share of 1 (`fild`, `fmul` of the floats at 0x00682414 and
0x0068d868 / 0x006653b4 and 0x006707c8, `_ftol`), with 0.75 for 2 or 3,
at least 1, or 2 for a share of 4 or more; none for a share of 0. The
site's check is slot 0x44 (`map_resource_site_ok`, 0x006031b0 /
0x005f3320, `(x, y, good, early)` of the place's low words, which reads its
`early` as a byte), and a placed resource is the tile's `set_resource` and
one more of its count. In GOOD order:

- each luxury (`type` 1), in rounds until it has its count: a scan of the
  order from its first for a tile on the luxury's landmass (any, for its
  first tile, whose landmass it then keeps in a block of a dword per GOOD
  record) that the check accepts, `early` for the tiles in the first two
  thirds of the order (`(tile_count << 1) / 3`); then, while it has fewer
  than its count and a draw of 2 gives 0, the first of the tile's eight
  neighbours that has fewer than 3 of the luxury among its own eight (whose
  y is wrapped by `map_wrap_y`, its x inline) and that the check accepts
  (with the same `early`, of the neighbour's place unmasked) gets one. A
  round counts one more besides the neighbours placed, and so does a scan
  that finds no tile. Then a step of the progress dialog (slot 0xc);
- each strategic resource (`type` 2): as many rounds as its count, each the
  first tile of the order that the check accepts (`early` 1). Then a step
  of the progress dialog;
- the bonus resources (the others), in rounds while the round before
  placed one and fewer than `tile_count >> 5` strategic and bonus
  resources are placed (the luxuries' count is set back to 0): each where
  a draw of 6 (a share of 1), 4 (2 or 3) or 2 gives 0 or 1, the first tile
  of the order that the check accepts (`early` 1). Then a step of the
  progress dialog, and the two blocks freed: the GOOD records' landmasses
  even without GOOD records, where the original frees what its local holds.

The start locations, the map's 32 dwords at 0x16c, by player slot (0 is the
barbarians', which none gets): `map::place_start_locations(reset,
seed_offset, middle_slot, group_landmasses, coastal)`. `Map_impl_generate`
passes `(1, 0, a ? -1 : 1, !a, b)` of its own second and third arguments,
and a scenario with too few start locations (0x005e0c40 / 0x005d1980,
#225) `(0, random_int(0xffff) of the game's instance, -1, 0, 0)`:

- `reset` (byte): all 32 set to -1, the generator stepped once for each;
  else slot 0 set to -1, the scenario's others kept and counted (slots 1 to
  `civ_count`), and four steps;
- `seed_offset`: added to the generator's seed, `seed + 0x16062 +
  seed_offset`, and with `reset` to its state again before the shuffle of
  the players below;
- `middle_slot`: with `reset`, the slot that gets the start placed at
  `(2k - 2) / 3 + 1` of the k - 1 placed, rather than one drawn; -1 for none;
- `group_landmasses` (byte): with `reset`, the players brought together by
  landmass (below);
- `coastal`: how many of the first starts placed, in the first four passes,
  need a sea beside them (`map_largest_adjacent_sea` not -1, of more than
  20 tiles).

A block of a dword per landmass (slot 0x88) counts the luxuries whose first
tile, in the tiles' order, is on it (one per luxury, `get_resource` of
slot 0x34's tiles), another the starts placed on it. Each tile's place is
valued by the map's slot 0x8 (0x005e2bd0 / 0x005d3830, which calls
`Match_ai_eval_city_location(-1, 1, 0)` of the AI's, recompiled), the
indices sorted by their values, the highest first (`sort_by_values(count,
indices, values, 1)`, 0x005dcda0 / 0x005cdcd0, cdecl, recompiled: for each
value from the least to the greatest, as its last argument 1 asks, else
from the greatest down, the entries of that value swapped to the end of
the part not yet sorted), and the starts given out in eight passes over
the sorted tiles, each while slots are left (the count of starts, from 1,
at most `civ_count`), into the first slot without one. A tile is refused
on the first and last rows (its y's low word), with a start already
(`has_feature_19`), water, a hut, a city, a colony, units or a camp; then
by the pass:

| Refused | Until pass |
|---|---|
| the luxuries' balance: its landmass has no more luxuries than starts, while the starts are fewer than the luxuries | 1 |
| a landmass of fewer than 75 tiles | 2 |
| the same, of fewer than 37 tiles | 5 |
| a start of its landmass within the map's `civ_distance` (from pass 3 half of it, towards zero) | 6 |
| no sea of more than 20 tiles beside it, for the first `coastal` placed | 4 |
| its value 0 or below | 7 |

The distance to another start is that of their places' low words: the
larger of the distances across and down (the short way round where the map
wraps, `abs` by the sign's mask), less half of half their sum less the
smaller, plus one, each half towards zero; refused at the limit or below.
A placed start gets the features' bit 19 (`set_flags(2, 0x80000, -1, -1)`),
and its landmass one more. With `reset` then, the players' order among the
k - 1 starts is shuffled, slot s from 1 swapped with one at a draw of
`k - s` past it but `middle_slot`'s; and with `group_landmasses` too, for
each slot s from 2, each later slot whose start is on another landmass than
slot s - 1's swapped with the first after it that is on that one. The
blocks are freed.

### A generated map and its chokepoints

`map::generate_world(seed, seafaring)` (0x005e0950 / 0x005d16f0, thiscall,
`ret 8`) is the new game's setup's call (`docs/re/players.md`, "A new
game's start") and the scenario's map's twin (`map::set_up_scenario`, "A
scenario's map" below): under the busy cursor, with the progress dialog of
0x16 steps started where no busy cursor was up (`message_log_begin_progress
(0x16, 1, 0)`), `several_people` is `is_multiplayer()` (through the network
interface's `jmp`, 0x0047e9b0 / 0x0047b530) or `Game::is_offline_mp`, the
seed is its argument or for 0 `timeGetTime()`, which the map keeps
(slot 0x74 stores it at 0x1ec, and the setup copies it to `NewGame::seed`),
then slot 0x74, the chokepoints, a step, `map_refresh_tile(x, y)` on every
tile (by its index's low word, the half width with `idiv`), a step, the
main screen's redraw (`request_redraw`), the game's array per landmass
sized for the landmasses (`game_resize_continents(slot 0x88)`) and a step;
then the busy cursor's end, as the scenario's map's. Its arguments are not
used as variables. GOG's `several_people` is a byte register pushed whole,
the upper bytes whatever the register held: slot 0x74 reads its low byte.

`map::mark_chokepoints` (0x005e2420 / 0x005d3100, thiscall; the scenario's
map calls it too) sets bit 23 of the features (`set_flags(2, 0x800000, -1,
-1)`, `Tile::is_chokepoint`, slot 0x20) of each tile without which its
landmass would fall apart into parts of more than 25 tiles each. For each
tile in order, by its place (the index's low word):

1. Its landmass (`get_landmass`, sign-extended), then the four tiles that
   share an edge with it, (1, -1), (1, 1), (-1, 1) and (-1, -1), each
   wrapped as the map wraps: one off the map (its coordinates' low words
   compared with the width and the height) or of another landmass is apart.
   Fewer than two apart: the tile is no chokepoint.
2. Two apart edges that meet at a corner (north-east and south-east, south-
   east and south-west, south-west and north-west, north-west and
   north-east) count one less where the tile at that corner, (x + 2, y),
   (x, y + 2), (x - 2, y) or (x, y - 2) unwrapped, is off the map or of
   another landmass too: a coast or a strait the tile only touches. Fewer
   than two left: no chokepoint.
3. A byte per tile (`operator new` of the tile count, made once for the
   whole pass, as is a word per tile for a queue) is cleared and the tile
   marked. From each of its eight neighbours (`neighbor_offset` 1 to 8,
   wrapped, on the map) of its landmass (compared by word), in turn: a walk,
   breadth first, from the neighbour (marked, and queued whether it was
   marked or not) through the tiles of its kind not yet marked (`is_water`
   of the tile, asked again for each neighbour): water by the four edges'
   tiles (the table at 0x0068d600 / 0x0067055c), land by the eight
   neighbours, each wrapped and on the map. The marks stay from one
   neighbour's walk to the next, so a part is counted from its first
   neighbour only. Where the walk took more than 25 tiles and fewer than
   the landmass's size (slot 0x84 of its landmass, the CONT record's
   `tile_count`) less 25, the tile is a chokepoint, and the next tile is
   looked at.

The bytes and the queue are freed at the end. The AI reads the bit: a
city site's value takes 4 more for one (`civ3/game/ai_city_sites.cpp`), and
its fleet's, units' and workers' choices ask it (`ai_fleet.cpp`,
`ai_units.cpp`, `ai_workers.cpp`).
The releases' code is the same but for the frames: the offsets that
`neighbor_offset` fills are at 0x24 and 0x1c below the entry esp in Steam,
0x18 and 0x14 in GOG.

### Testing

The golden master's World Setup sessions (#220) and
`tools/tests/seed-check.sh` generate maps of every setting with the
hand-written steps and without, and compare them; since #226 the whole
generation, the setup and the players' start are hand-written, which
seed-check compares by the game's state after the start. The tester's `overrides`
suite runs each on noise maps (`noise-map`) and on a small map whose tiles
and vtable hold copies of the game's methods and logged guests for the
slots the steps call (`gen-map`, `tools/recomp/tests/map_generation.py`), and what is placed and
the site checks on a small map with its GOOD and TERR records, whose wide
edge map has a hut, a camp and territory at the ends of the checks' reaches
(`site-map`, `tools/recomp/tests/map_placement.py`);
the land step's world has landmasses that suit its landmass mostly, so
that it makes one map, and its tests have limits of their own
(`gen_overrides.LIMITS`), as each noise map takes some 10^5 of Unicorn's
blocks. The land terrain's steps run on a map of their own
(`terrain-map`, `tools/recomp/tests/map_terrain.py`), with the regions'
words and a few more of the tiles' methods; slot 0x80, whose chore needs
the files, is checked by the shadow check (`tools/tests/shadow.sh`) and
its two fixes by the suite.

## A scenario's map

A new game on a scenario whose file has a map (#219, #225) takes that map
instead of generating one: its start locations come from the SLOC records,
and once the game starts its CLNY, CITY and UNIT records and the tiles'
camps and victory points are placed. All of it is hand-written in
`civ3/game/map_scenario.cpp` (`civ3/include/civ3/game/map_scenario.h`),
native in both releases, whose code is the same but for the compilers'
arrangement of it, the text label of the progress dialog (the labels'
0xae0 in Steam, 0xadc in GOG) and GOG's tail jump at the end of the
reveal, which leaves the redraw's argument, 1, in the reveal's own
argument slot. Unlike generation's steps, which seed generators of their
own, the start locations and the placers draw on the game's generator
(`Game::random`, 0x00a74eac / 0x00a526b4, `docs/re/rand.md`), so a
scenario's game depends on that generator's state when it starts. The
records are read from the scenario object itself (the counts at 0x87c to
0x8c0, the arrays at 0xbac to 0x3e24, `scenario.h`), again wherever the
original reads them again. The debug strings ("Placing colonies...",
"Setting up tile objects..." and the others) still go to
`OutputDebugStringA`, which the HLE logs; the formatted ones ("Placed city
%s for %d" and the like) went to an empty function, which is not called.

Each record's `owner_type` says who it is for: 0 anyone (start locations
only), 1 the barbarians (units only, whose `owner` is then the tribe), 2
a civilization (`owner` a RACE index), 3 a player (`owner` a LEAD index,
the player's slot `owner + 1`, the barbarians being slot 0); others place
nothing. A civilization's record is placed where the civilization is in
play (0x005446a0 / 0x0053a060, `race_in_play`: its `id`'s bit of the
game's `races`), for its player (`race_player`); a player's where the
player is (its `id`'s bit of the game's `player_bits`). Neither checks
`owner` against anything, so an owner of -1 is slot -1, whose fields are
below the players' array, as the original reads them. Each list of records
is placed in an order shuffled on the game's generator: the indices from
0, each in turn swapped with the one at a draw of the count (read again
for each draw), unless that is itself.

| Function (Steam / GOG) | What |
|---|---|
| `map::set_up_scenario(player_count, player_civs)` (0x005e0ac0 / 0x005d1840, thiscall on the map, `ret 8`) | under the busy cursor (`GetCursor`, `SetCursor(LoadCursorA(0, IDC_WAIT))`, and where no busy cursor was up the progress dialog of 0xf steps, 0x005644e0 / 0x00558650, which the end takes down as the game loop does), each step followed by one of the progress dialog (the map's slot 0xc): the world's settings' final values (`map::finalize_settings`); the resources' counts made anew, one per GOOD record (0x00603d20 / 0x005f3ea0); the start locations (below); the tiles' survey that generation's 0x005e0950 also runs (0x005e2420 / 0x005d3100) and `map_refresh_tile` of each tile's place; a redraw asked for (0x005799b0 / 0x0056d030); the game's array per landmass sized by the map's count of them (slot 0x88, 0x00542d70 / 0x00538750); the trade network's set-up (0x0058bf30 / 0x0057f210). The new game's setup (0x005590c0, #226) calls it with its players' count and their civilizations, -2 for one the start locations may choose |
| `map::place_scenario_start_locations(player_count, player_civs)` (0x005e0c40 / 0x005d1980, `ret 8`) | below |
| `scenario::start_locations_from_tiles()` (0x005a7ae0 / 0x0059a020, thiscall on the scenario) | the SLOC records destroyed and freed (the array iterator with the records' empty destructor, then the block from 4 before them), the array and count cleared; then for each of the game's map's tiles (`tiles[i]`, unchecked) with a start location's bit (`has_feature_19`), a record of anyone's (owner_type 0, owner 0) at the tile's place, its x and y the place's low words, added (0x005a7c00 / 0x0059a110, which copies the records into an array one longer). The record is a local 0x1c below the entry esp, reset once (`biq_start_location_reset`) |
| `map::place_scenario_things()` (0x005e1140 / 0x005d1ea0, C3X's `Map_place_scenario_things`) | below |
| `map::place_scenario_camps()` (0x005e1480 / 0x005d21e0) | for each tile (slot 0x34): where it has a camp (`has_camp(0)`), its tribe set to 0x4b where it has none (`get_barbarian_tribe`'s word -1), then `players::place_camp_units` of the barbarians with the tribe at the tile's place; and where it has a victory point (`has_unknown_22`), unless the victory location list's object of the tile's id (`get_unknown_22`'s word, looked up as the lists' inline lookup does) is at the tile's place (its x's and y's words, signed, against the place's low words), the tile's id set to -1 (`set_unknown_22`) and a victory location added on the game's map at the place (0x005e8590 / 0x005d90e0, id -1) |
| `players::place_camp_units(tribe, x, y)` (0x0056ba00 / 0x0055f990, thiscall on the barbarian player, `ret 0xc`) | the game's byte 0x70 + `tribe` set (the tribes in play, unchecked), and two units of the scenario's basic barbarian type (read for each) spawned at (x, y) for the tribe (`player_spawn_unit(type, x, y, tribe, -1, 0, 0, -1)`), each made a conscript (experience 0) |
| `map::place_scenario_colonies()` (0x005e1650 / 0x005d2370) | the CLNY records in the shuffled order (its block allocated unchecked), each of a civilization in play or a live player placed |
| `map::place_scenario_colony(player, record)` (0x005e17b0 / 0x005d24b0, `ret 8`) | the airfield, radar tower and outpost bits of the tile at the record's place (slot 0x30, of the coordinates' words) cleared (`clear_flags(0, 0xe0000000, -1, -1)`), then by `improvement` (unsigned): 0 a colony (0x00572dd0 / 0x00566a20, `(x, y, -1, 0)`), 1 an airfield (`player_add_airbase(x, y, -1, 0)`), 2 a radar tower, 3 an outpost (`(x, y, -1)`), else nothing |
| `map::place_scenario_cities()` (0x005e18f0 / 0x005d25f0) | below |
| `map::place_scenario_city(player, civ, record)` (0x005e1df0 / 0x005d2b20, `ret 0xc`) | with `use_auto_name` the player's next city name (`player_next_city_name`, into a buffer 0x18 below the entry esp), else the record's; the player's city of the civilization at the record's place (`player_create_city(x, y, civ, -1, name, 0)`), nothing more without one; in a network game `mp_send_city(id, 0)`; `size - 1` more citizens of no race where `size` is above 1; its culture for its owner the record's, at least 0, and the player's culture total plus the record's, at least 0; each of the record's buildings but -1, the wonders (characteristics bits 2 and 3) and those of BLDG flag bit 0: with flag bit 19 the city's production (`city_set_production(1, b, 0)`), else built (`city_add_or_remove_improvement(b, 1, 1)`); then its AI's production (slot 0x58, `(1)`) |
| `map::place_scenario_units()` (0x005e1f90 / 0x005d2cc0) | the UNIT records in the shuffled order, each the barbarians' (owner_type 1, where slot 0 is live and RACE record 0 in play), a civilization's or a player's placed |
| `map::place_scenario_unit(player, record)` (0x005e2130 / 0x005d2e40, `ret 8`) | below |
| `map::reveal(all)` (0x005e2330 / 0x005d3030, C3X's `Map_process_after_placing`, `ret 4`) | each tile (the bounds-checked lookup, the dummy tile outside), or with `all` 0 those with bit 15 of the features (`has_feature_15`), revealed (`sight_reveal_tile`) to each of the 32 players that is live, at the tile's place's low words; then the map view's tiles redrawn (0x00585b20 / 0x00578a00, `(1)`). The game loop calls it after `place_scenario_things` (for a new game of a scenario whose 0x84c is set, out of a network game) with the setup's byte at 0x2639 (`game_setup_map_visible`), and a tech of flag 0x400000 with 1 |

The start locations (`place_scenario_start_locations`): where there are no
SLOC records, `start_locations_from_tiles` makes them, then a step of the
progress dialog. A byte per RACE record (the civilizations taken) and per
SLOC record (the records used), zeroed, and the order of the SLOC records,
each block only for a count not 0; the map's 32 start locations set to -1;
the order shuffled; then three passes over the records in that order, each
until `player_count` start locations or as many as there are records are
placed, each followed by a step of the progress dialog. A start location
is the record's place as a tile index, `((width >> 1) × y + (x's low word
>> 1))`'s low word, in the map's slot of the player.

1. A player's record (3) whose owner is below `player_count`: in slot
   `owner + 1` (an owner of -1 or less is that slot itself, below the 32),
   where that is -1, then the player's civilization (`player_civs[owner]`)
   is taken where it is not negative; the record is used either way.
2. A civilization's record (2): used where the civilization is taken;
   else for the first player from 0 whose slot is -1 and whose
   civilization is the record's, until it is used.
3. For a record not yet used, the first player from 0 whose slot is -1,
   where the record is anyone's (0), or where the player's civilization is
   -2 (any) and the record's owner, as a civilization, is not taken: the
   record placed and used, the player made of the record's civilization
   where it is a civilization's (written to `player_civs`), and the
   player's civilization taken where it is not negative.

Then the blocks freed, a step of the progress dialog, and where fewer than
`player_count` were placed generation's start locations make the rest:
`map::place_start_locations(0, random_int(0xffff), -1, 0, 0)` on the
game's generator ("What is placed" above), keeping those placed; a last
step of the progress dialog.

What the scenario places (`place_scenario_things`), which the game loop
calls once the game has started: the map's byte at 0x210 set (a city
made meanwhile has a replay entry of kind 0), the busy cursor and a
progress dialog of 8 steps, its text the label's (`text_buffer_check_ptr`,
copied to `temp_str`, `message_log_progress(0, temp_str)`); the camps; the
colonies, the cities and the units where there are records of each, each
after its debug string, a step of the progress dialog after each; the
SLOC, CITY, UNIT and CLNY arrays resized to none (`scenario_resize_*`
**[likely: so that a saved game holds none of them]**); "Building trade
network...", each live player's automatic improvements recomputed (slots
1 to 31, `player_recompute_auto_improvements`), then for each live player
from slot 1 its connections (`trade_net_recompute_player_connections(slot,
0, 0, -1)`) and the resources (`trade_net_recompute_resources(1)`); each
city of the city list's AI production (slot 0x58, `(1)`); the cursor
back, the byte cleared.

The cities (`place_scenario_cities`): first the records named in the file
(`use_auto_name` 0), then the others, each in the records' order **[likely:
so that an automatic name takes none that a later record has]**; a replay
entry of kind 0xf. Then for each BLDG record that is a great or small
wonder or of flag bit 0 (a building that `place_scenario_city` does not
give): the order of the CITY records shuffled anew (its block allocated
once, unchecked), and twice through it, the first time the records of the
building's kind (civilizations', 2, for a wonder; players', 3, for the
others), the second time the other kind's; a great wonder stops where it
has been built (`game_wonder_built`); a record that has the building
(0x005f0510 / 0x005e0cc0, its building list) and whose place has a city
(`city_at`) gives it the building (`city_add_or_remove_improvement(b, 1,
1)`), but a small wonder only where its player (the record's, as above)
has it in no city yet (the player's array at 0x15e8 by BLDG record, -1).
Then a step of the progress dialog, each record's city's cultural level
recomputed (`city_recompute_cultural_level(0, 1, 1)`) and redrawn
(`map_view_refresh(x, y, unknown_5c)`), a step, the borders
(`territory::recompute_borders`), each city's slot 0x38 `(1)` and redraw
again, and a replay entry of kind 0xf.

A unit (`place_scenario_unit`): with `use_civ_king`, the record's type
becomes its player's civilization's king (RACE `king_unit`, written to the
record); none for a type of -1. Without a strategy (`ai_strategy` -1) the
type is drawn among it and the PRTO records from it on that are its
strategies (`base_type` the type): a draw of their count plus one, 0 the
type itself, n the n-th of them; with a strategy, the type where its
`ai_strategies` has that bit (a shift by the strategy's low five bits),
else the first record from it on that is its strategy and has the bit.
None where that is past the PRTO records. The unit is spawned at the
record's place (`player_spawn_unit(type, x, y, tribe, -1, 0, 0, -1)`, the
tribe the record's owner for the barbarians', else -1), and given the
record's custom name where it has one and the record's experience.

### Testing

The golden master's pacific session (#220) places colonies, cities and
units from a map's records, the scenario session camps' units and units,
and the scenariolist session makes the SLOC records from the tiles; all
three run the start locations, and every new game the reveal. The
tester's `overrides` suite runs each function in a scenario's world
(`scen-map`, `tools/recomp/tests/map_scenario.py`): a world's map whose
tiles have camps, tribes, victory points and the features' bits, a few
cities on them, the scenario's RACE, PRTO, BLDG, SLOC, CLNY, CITY and
UNIT records of each owner_type and some other, and the players, game and
text labels the code reads. What needs the rest of the process is stubbed
(the progress dialog, the redraws, the trade network's set-up, the
generator's start locations), and so are the placers in their callers'
tests, which their own tests cover.
