# Cities

A city is a `new 0x544` object (`civ3/include/civ3/game/city.h`), one per
CITY record of a saved game (`Game+0x38` of them; 280 in the benchmark), read
by `serialize_game_data` (`docs/re/saves.md`). Its layout is the same in both
releases: the constructor, the record functions and the benchmark's 280
cities, loaded, agree field by field in both. Its constructor and its
record's write, read and size are hand-written (`civ3/game/city.cpp`).

Not to be confused with a scenario's CITY section records (`biq::City`,
`docs/re/bic.md`), from which a scenario's cities are made.

## The classes

A city is three classes deep, laid out flat:

- **DataIO** at 0x00 (`docs/re/saves.md`, "Records"), its FOURCC "CITY".
- **A list-item base** at 0x1c: a vptr only, whose vtable's one slot is the
  scalar deleting destructor. The game's id lists hold the address of this
  base, `city + 0x1c` (below). Citizens and units derive from it too. Its
  constructor and destructor are inlined.
- **The city's base**, which holds every field, constructed by
  0x004b3510 / 0x004ac590. Its vtable's slots from 0x14 on are
  `_purecall`: it is abstract.
- **The city**, which gives those slots (the AI's methods) and adds no field:
  its constructor (0x00578150 / 0x0056bd20) calls the base's and stores the
  two vptrs.

| | Steam | GOG |
|---|---|---|
| the city's vtable (28 slots), its list-item base's (1) | 0x0068ad5c, 0x0068ad58 | 0x0066dc78, 0x0066dc70 |
| the base's vtable (28: 5, then 23 `_purecall`), its list-item base's | 0x006860c0, 0x006860bc | 0x00668fa8, 0x00668fa0 |
| the list-item base's vtable (scalar deleting destructor 0x004c9690 / 0x004c1f00) | 0x00686170 | 0x00669058 |
| constructor (thiscall, returns `this`) | 0x00578150 | 0x0056bd20 |
| the base's constructor (thiscall, returns `this`), its exception handler | 0x004b3510, 0x00677d99 | 0x004ac590, 0x00659a09 |
| destructor (puts the vptrs back, then `jmp` to the base's), scalar deleting destructor (`ret 4`), its thunk on the list-item base (`sub ecx, 0x1c`) | 0x00578210, 0x005781f0, 0x005780c0 | 0x0056bde0, 0x0056bdc0, 0x0056bd10 |
| the base's destructor, scalar deleting destructor, thunk | 0x004b37d0, 0x004b37b0, 0x004c9b20 | 0x004ac840, 0x004ac820, 0x004c2330 |
| the record's write, read (thiscall, `ret 4`), size (`ret`): vtable slots 2, 3 and 4 | 0x004c3cc0, 0x004c3530, 0x004c3fa0 | 0x004bc650, 0x004bbed0, 0x004bc930 |
| the read's exception handler | 0x0067840e | 0x0065a07e |
| the new-city set-up (`cities::set_up`, "Founding a city") | 0x004b5280 | 0x004ae2a0 |
| a player's new city (`players::create_city`, C3X's `Leader_create_city`: `new 0x544`, the constructor, the list, the set-up) | 0x00572730 | 0x005663c0 |
| the animation's set-up from `animation_id` (thiscall `(id, 1, 5)`, `ret 0xc`) | 0x004c8090 | 0x004c0ac0 |

Every city is constructed through the base's constructor: the three
`new 0x544` sites (`serialize_game_data`, create-city and the city's
constructor) inline the city's constructor or call it. The write is the same
instructions in both releases, and the read and size are but for scratch
registers. The base's constructor differs in its frame (`sub esp, 0xc`,
GOG's `0x10`) and in what it keeps in ebx and ebp. `recomp.match` mispairs
the size (with 0x004a8fd0) and pairs the parts' sizes with it; the vtables
decide.

## The base's constructor

It constructs the parts below, each a DataIO with its vtable and FOURCC
(`mmioStringToFOURCCA(name, MMIO_TOUPPER)`), in the order of the layout,
with the scenario's building count (`scenario+0x878`, Steam 0x009e6580, GOG
0x009c3d80; 83) as it is when each is made:

- the buildings' entries, `new count * 12`, each {0, -1, 0}, by
  0x004c4310 / 0x004bcca0 (thiscall `(count)`, `ret 4`), and the block of
  `count`;
- the citizens' list, empty (no slots, -1, 0, -1, 0);
- the population, both fields 0;
- the two bitmaps, of `count` bits, cleared, by 0x005ef0b0 / 0x005df860
  (thiscall `(bits, clear)`, `ret 8`), and their blocks;
- the founding DATE, by 0x005ee960 / 0x005df250;
- the timers' vector, empty: its allocator byte is a copy of a byte of the
  constructor's frame that nothing sets (MSVC 6's `std::vector` takes its
  allocator by value; `docs/re/stack.md`), the entry esp − 0x15 in Steam and
  − 0x19 in GOG, 0 in all the benchmark's cities;
- CTPG, by 0x004b3380 / 0x004ac400, which sets its fields from a DATE it
  makes on its stack;
- the animation (`docs/re/units.md`, "The animation"), by 0x00402720 /
  0x00402270, which calls the C runtime's `rand()` once.

Then the base's vptrs, the FOURCC "CITY", `unknown_1d4 = 0`,
`extra_shields = 0`, `record_version = 4`, `timer_count = count`, the vector
resized to `count` zeros (0x00583600 / 0x00576770, `std::vector<int>`'s,
`(n, &value)`, `ret 8`, with a local of 0), its first `timer_count` entries
set to 0 again by a loop (0x004b377a), and `extra_shields = 0` again. The
exception state goes from 0 to 0xf as the parts are made (1 before the
buildings' DataIO, 0x004b3552 / 0x004ac5d2).
The other fields are left as they are: `new` does not clear, and the new-city
set-up or a read writes them. Every other byte of a loaded city that the
record does not hold is stale heap.

## The city list

A static id list (`civ3/include/civ3/game/id_list.h`), not part of the game
object: at Steam 0x00a75668 (`Game+0x818`), GOG 0x00a52e68 (`Game+0x810`).
The units are in one like it at 0x00a75680 / 0x00a52e80, and each city's
citizens.

| Field | Offset | What |
|---|---|---|
| `vtable` | 0x00 | 0x00689bc0 / 0x0066cad0 for the city list, 0x00686158 / 0x00669040 for a citizens' list: one slot, the scalar deleting destructor (0x00543910 / 0x005392f0, 0x004c9a10 / 0x004c2240), which deletes the objects through their list-item base and frees the slots |
| `slots` | 0x04 | `{next_free, item}`[capacity], `new capacity * 8`, or null; `item` is the object's list-item base |
| `free_head` | 0x08 | the first free slot below `last`, -1 for none |
| `free_count` | 0x0c | |
| `last` | 0x10 | the highest slot in use, -1 for none: 279 in the benchmark |
| `capacity` | 0x14 | 400 in the benchmark |

An object's id is its slot: in the benchmark every city's `id` is its slot
(0 to 279, none free). The lookup by id, 0x0047d8f0 / 0x00437870 (thiscall
`(id)`, `ret 4`; `IdList::object`), returns the slot's item less 0x1c, or 0
without slots, below 0, above `last` or in an empty slot. The linker shares
it between the city list (40 call sites), the unit list (26) and the
citizens' lists, and the game inlines it at about 500 more. `city_at(x, y)`
(0x00579c40 / 0x0056d2c0, cdecl) takes the id from the tile's `get_city`.
Both are hand-written (`docs/re/map.md`, "Distances, neighbours and
lookups").

Putting an object at an id is inlined (`serialize_game_data`, a player's new
city, the makers of airbases, radar towers and outposts, the CITY read's
citizens; `id_list::insert` is the makers' and the new city's): without slots, `reset(100)` (0x004d0e40 /
0x0056bc60, `ret 4`); an object already there is handed to the deferred
deletion (0x005bec70 / 0x005b0380, thiscall on the item, `ret`), which puts
it on a static id list of its own (0x00cbec88 / 0x00c9c428) instead of
deleting it; else `grow()` (0x004c9a90 / 0x004c22c0, doubles the capacity)
until the id fits, the slots between the last and the id become free, the
id is taken off the free list, and `last` is raised. `clear(defer)`
(0x005b09a0 / 0x004c9220, `ret 4`) empties a list, handing its objects to
the deferred deletion if `defer`. A citizens' list starts with the capacity
at 0x00686080 / 0x00668f64, 8.

## Fields

"New city" is what the new-city set-up (0x004b5280, "Founding a city")
writes; the constructor's are above. Values are the benchmark's (Steam and GOG alike).

| Field | Offset | Type | What |
|---|---|---|---|
| `io` | 0x000 | DataIO | "CITY"; `last_error` is stale (0x1000 in city 0) |
| `item_vtable` | 0x01c | ptr | the list-item base's: 0x00686170, then 0x006860bc, then 0x0068ad58 |
| `id` | 0x020 | int32 | its slot in the city list; the set-up's first argument |
| `x`, `y` | 0x024, 0x026 | int16 | `movsx` where the animation is set up (0x004c80df); the tile index is `x / 2 + y * (width / 2)` (0x004b3bae); x + y is even in all 280 |
| `owner` | 0x028 | uint8 | a player, zero-extended to index the players at 0x00a75698 (0x20e4 bytes apart); all below 32 |
| `unknown_29` | 0x029 | uint8[3] | saved; nothing of the city's writes it |
| `upkeep` | 0x02c | int32 | the improvements' maintenance: adding one adds 0x004b3dd0's result (0x004b41a5); 0 in a new city |
| `status` | 0x030 | uint32 | flags: bit 0 civil disorder (`City::civil_disorder`), bit 1 We Love the King Day (`City::celebrating`), as their messages show ("The culture flip"); 0 in a new city; set_production (0x004b6a70) changes it; the other bits **[guess]** |
| `governor` | 0x034 | uint32 | getter 0x004c92f0 / 0x004c1d30; 0x00546520 shows bits 0 to 6 as the governor's settings **[likely]**; a new city's is its capital's, the preferences' `governor` or its civilization's `governor_settings` (`cities::set_default_governor`) |
| `build_never`, `build_often` | 0x038, 0x03c | uint32 | getters 0x004c9310 / 0x004c1d50 and 0x004c9330 / 0x004c1d70, setter of 0x3c 0x004c9320 / 0x004c1d60; a new city's come with `governor` from the preferences' "Gov Prod Never" and "Gov Prod Often" or the civilization's `build_never` and `build_often` **[likely: the governor's kinds of builds]** |
| `food` | 0x040 | int32 | 0 in a new city; the growth code (0x004b8fb0) adds to it and empties it **[likely: stored]**; 23 in city 0 |
| `shields` | 0x044 | int32 | toward the order: get_order_progress (0x004b3ce0 / 0x004acd40) returns it, at least 0, with `extra_shields` for an improvement |
| `pollution` | 0x048 | int32 | adding an improvement adds the BLDG record's 0xcc (0x004b41ba) **[likely]** |
| `order` | 0x04c | CityOrder | what it builds: `id`, `type` (0 nothing, 1 an improvement, whose cost is 0x00576480's, 2 a unit, 0x005766b0's; get_order_cost 0x004b3d30 / 0x004acd70) |
| `old_founding_year` | 0x054 | int32 | from saved games before minor 4, the read makes the founding date from it (`year_to_turn`, 0x005eef60 / 0x005df710, cdecl) **[likely]**; 0 in the benchmark |
| `flip_grace` | 0x058 | int32 | the turns before its people may go over to another player by culture: the culture flip's test (0x004b9850 / 0x004b28d0) counts it down while it is above 0 and tests nothing else; 10 in a new city, and at least as much in other players' cities around it (`cities::set_flip_grace`) |
| `unknown_5c` | 0x05c | int32 | 1 in a new city; the cultural level, 1 to 6, by which its borders reach (`docs/re/map.md`, "The borders' recomputation") |
| `unknown_60`, `unknown_68`, `unknown_69`, `unknown_6c` | 0x060 to 0x06f | | 0x68 (a byte) and 0x6c are 0 in a new city; 0x6c is C3X's DraftCount |
| `draft_unhappy_turns` | 0x070 | int32 | 0 in a new city; the happiness makes `(n - 1) / draft_turn_penalty + 1` faces unhappy ("Yields, corruption and happiness") |
| `variants`, `variants_too` | 0x074, 0x08c | int32[6], int32[4] | a new city gets distinct `rand() % 8` in each, the second a copy of the first four (0x004b5c26 on) **[guess: art]** |
| `resources` | 0x09c | uint32 | a bit per GOOD record: has_resource (0x004b4e10 / 0x004ade30) tests it; 0 in a new city |
| `unknown_a0`, `unknown_a1` | 0x0a0, 0x0a1 | uint8, uint8[3] | 0xa0 is 0 in a new city |
| `animation_id` | 0x0a4 | int32 | the last of the first record; after reading it, the read sets the animation up from it if it is not 0: the set-up removes the animation from the map's animations (0x004070a0) if the city has one there and adds it with this id (0x00406f40); 2 in 46 cities, else 0 |
| `buildings` | 0x0a8 | CityBuildings | "BINF": `entries` at 0xc4, `{year, civ, culture}`[count] (the year a DATE's, -4000 for 4000 BC; the civ that built it, -1 for none), and `count` at 0xc8 (83). Adding an improvement fills its entry (0x004b412a) |
| `unhappiness`, `unknown_d5`, `unknown_d8` | 0x0cc, 0x0d5, 0x0d8 | uint8[9], uint8[3], int32 | the second record: the unhappy faces by cause (`City::Unhappiness`, C3X's names), as percentages of their sum once the happiness is recomputed; 0xd8 is 0 in a new city |
| `citizens` | 0x0dc | IdList | of Citizen, by their `index`: as many as `population.size` in all 280 |
| `unknown_f4` | 0x0f4 | int32[9] | the third record; -1 in a new city; (1, 0x500, 0x280), (2, 0x500, 0x280), (-1, -1, -1) in city 0 |
| `population` | 0x118 | CityPopulation | "POPD": `specialists` at 0x134 (0 to 10; the citizens of another `worker_type` than the scenario's default, which the loss of one counts down, "Razing and losses") [likely], `size` at 0x138, the number of citizens (1 to 12+) |
| `culture_income` | 0x13c | int32 | 46 in city 0: the culture its buildings earn a turn **[likely]** |
| `culture` | 0x140 | int32[32] | per player: city 0's owner has 12025 **[likely]**; 0 in a new city |
| `propaganda_unhappy`, `rush_unhappy_turns` | 0x1c0, 0x1c4 | int32 | 0 in a new city: unhappy faces of propaganda, and turns of unhappiness from rushing by population (C3X's names); the happiness counts them |
| `tile_yields` | 0x1c8 | int32[3] | the food, shields and commerce of the tiles it works, which the recomputation sums |
| `unknown_1d4` | 0x1d4 | int32 | 0 from the constructor; 0 to 3 in the benchmark |
| `rally_x`, `rally_y` | 0x1d8, 0x1dc | int32 | -1 in a new city and for none: where its new units go (C3X's rally point), read as words; ordering an improvement clears it |
| `name` | 0x1e0 | char[24] | `lstrcpynA(name, 0x18)` in the set-up, or the owner's next name (0x00571f80, "Founding a city") |
| `queue_count`, `queue` | 0x1f8, 0x1fc | int32, CityOrder[9] | the production queue: contains (0x004ba160 / 0x004b31e0, `ret 8`) and its pop (0x004b7050) keep the count in 0 to 9 |
| `yields` | 0x244 | int32[12] | recomputed each turn (`City::Yield`, "Yields, corruption and happiness"); city 0's first is 22 at size 11, the food it eats |
| `improvements` | 0x274 | Bitmap | "BITM", a bit per improvement it has: has_improvement (0x004b3af0 / 0x004acb50) ends by testing it; 83 bits, 11 bytes |
| `improvements_too` | 0x2b8 | Bitmap | adding an improvement sets both (0x004b40e8, 0x004b40f6); not saved: the read copies `improvements` over it |
| `founded` | 0x2fc | Date | the set-up sets it to the current turn (`Game+0x54`); its year is -4000 in city 0 |
| `unknown_36c` | 0x36c | int32 | saved with the version; 0x004c85f0 increments it, 0x004c5f60 writes it |
| `record_version` | 0x370 | int32 | the record's, 4 as written; the read clears it first and sets 4 last |
| `timer_count` | 0x374 | int32 | the timers' count when written, the scenario's building count from the constructor |
| `timers_allocator` | 0x378 | uint8 | the vector's allocator (above) |
| `timers` | 0x37c | `std::vector<int32_t>` | `_First`, `_Last`, `_End` at 0x37c to 0x387: per improvement, the turns toward the unit that improvements of BLDG flag 0x40000000 make (0x004c5dc4, the record's 0x10c and 0x108) |
| `ctpg` | 0x388 | CityCtpg | "CTPG": `unknown_1c` 1, `unknown_20` 0, `year` (a fresh DATE's year, 1 if 0: -4000), `unknown_28` (a byte) and `unknown_2c` 0 |
| `extra_shields` | 0x3b8 | int32 | added to `shields` toward an improvement **[guess]**; 0 in all 280 |
| `animation` | 0x3bc | Animation | its animation on the map, of the units' class (`docs/re/units.md`, "The animation"). The set-up from `animation_id` registers it with the map's animations at 0x00757de8 / 0x0073da40 and puts x and y at its 0x10 and 0x14 |

The size is `new 0x544`: the animation ends there, and its constructor writes
up to its 0x186.

A **citizen** (`Citizen`) is a `new 0x14c` object: DataIO "CTZN" (vtable
0x0068618c / 0x00669074, the DataIO's write and read, `record_size`), the
list-item base at 0x1c (0x00686188 / 0x00669070), and one record of 0x20 to
0x14b, in which `index` (0x138) is its slot in its city's list. The city's
turn reads its `status` (0x20, a byte: not 0 for one that resists its
city's owner and neither works nor eats, C3X's Status; the resistance sets
it, "Taking a city"), `mood` (0x128, 0 happy, 1 content, 2 unhappy; 3 a
resister's and 4 a specialist's, as the end of resistance leaves it),
`worker_type` (0x13c, its CTZN record) and `race` (0x140, its nationality
**[likely]**). The capture reads and writes `race_turn` (0x130, the turn it
took its city's owner's race as its own), `city_id` (0x134, its city's id),
`owner_race` (0x144, its city's owner's race where it is not its own, else
-1) and `owner_turn` (0x148, the turn that owner took the city, else -1).
The read's inlined constructor sets 0x20 to 0x22 (bytes), 0x12c, 0x130,
0x13c and 0x140 to 0, 0x128 to 1, and 0x134, 0x138, 0x144 and 0x148 to -1.
The citizens' own code (0x004c97d0 / 0x004c2040, the list's add) is not
looked at here.

## The CITY record

Each block is a record of its own, "CITY" for the city's, written by its
DataIO's `set_block` and `write`; the parts write theirs through their
vtables. In order:

| # | What | Bytes | Fields |
|---|---|---|---|
| 1 | `set_block(0x20, 0xa4, 4)` | 0x88 | `id` to `animation_id` |
| 2 | `set_block(0xcc, 0xd8, 4)` | 0x10 | `unhappiness` to `unknown_d8` |
| 3 | `set_block(0xf4, 0xf4, 0x24)` | 0x24 | `unknown_f4` |
| 4 | `set_block(0x13c, 0x1dc, 4)` | 0xa4 | `culture_income` to `rally_y` |
| 5 | `set_block(0x1e0, 0x268, 0xc)` | 0x94 | `name` to `yields` |
| 6 | the population's | 8 | "POPD": `set_block(0x1c, 0x20, 4)`; before major 0x0b two bytes (`specialists`, `size`), read into a local of its read |
| 7 | each citizen's, by its slot | 0x12c each | "CTZN" |
| 8 | the buildings' | 4 + count × 12 | "BINF": the record of `count`, then the entries raw, outside the record's size; a read of another count frees the entries and makes new ones |
| 9 | `improvements`' | 0x28 | "BITM": `set_block(0x1c, 0x40, 4)`; `improvements_too` is not written |
| 10 | `founded` | 0x54 | "DATE" |
| 11 | `set_block(0x36c, 0x370, 4)` | 8 | `unknown_36c`, `record_version` |
| 12 | `timer_count`, which the write and read set to the vector's size first | 4 | |
| 13 | each timer, through a local of the frame that `set_block` is given | 4 each | |
| 14 | `ctpg`'s | 4, 0x10 | "CTPG": `set_block(0x1c, 0x1c, 4)`, then `(0x20, 0x2c, 4)` |
| 15 | `set_block(0x3b8, 0x3b8, 4)` | 4 | `extra_shields` |

The benchmark's city 0 (Persepolis, size 11) is 6164 bytes from file offset
0x36a84d of the decompressed save: CITY 0x88, 0x10, 0x24, 0xa4, 0x94, POPD 8,
11 × CTZN 0x12c, BINF 4 and 83 × 12, BITM 0x28, DATE 0x54, CITY 8, 85 × CITY
4 (the count, 83 timers, `extra_shields`), CTPG 4 and 0x10: 2776 bytes and
308 a citizen, as cities 1 and 2, of 12 and 17 citizens, show.

The **write** returns the bytes written, or 0 if a record fails, but for
CTPG's, whose result it adds unchecked. It counts the timers in its
argument's slot.

The **size** sets the same blocks and adds each record's size; each timer's
block is the slot of its `push ecx`, which nothing writes. Block 12's size is
taken with whatever `timer_count` holds.

The **read**, version by version:

- `record_version = 0`; block 1; the animation set up from `animation_id`
  (0x004c8090, which draws a random number for it); blocks 2 to 5; the
  population.
- The citizens: the list is emptied, its citizens handed to the deferred
  deletion, its slots freed (`clear(1)`, `operator delete`) and made anew
  with the starting capacity; then for each of `population.size`, a citizen
  is made (`new 0x14c` and its constructor, inlined), read, and put in the
  list at its `index`. A citizen whose record fails is left as it is: the
  read returns 0.
- The buildings, `improvements` (copied to `improvements_too` field by
  field, the bits a byte at a time), and the DATE from saved games of minor 4
  on; before, `founded` is set to the turn of `old_founding_year`.
- Block 11 from major 0x14 on; before, `unknown_36c = 0` and the version
  stays 0.
- From version 2 on, the count and the timers, each into the frame's local
  and then the vector: the vector is not resized, so a count above its size
  writes past it. Before, `timer_count` is the scenario's building count and
  the vector is resized to it (`insert` 0x004c9430 / 0x0057aff0 with a zero
  local, or `erase` 0x00584af0 / 0x004c1e50) and cleared.
- From version 3 on, CTPG's records (the result added unchecked); before,
  CTPG's fields as its set-up gives them, from a DATE made on the stack.
- From version 4 on, block 15; before, `extra_shields = 0`.
- `record_version = 4`. It returns the bytes read, or 0 if a record fails.

## The vtable

The slots from 0x14 on are the derived class's, reached only through the
vtable: no direct call reaches them, and their names need their virtual call
sites. Their arguments are by their `ret`.

| Offset | Steam | GOG | `ret` | `City::Slot` | What |
|---|---|---|---|---|---|
| 0x00 | 0x005781f0 | 0x0056bdc0 | 4 | `scalar_deleting_destructor` | |
| 0x04 | 0x00506460 | 0x004fcab0 | 8 | `serialize` | DataIO's |
| 0x08 | 0x004c3cc0 | 0x004bc650 | 4 | `write` | |
| 0x0c | 0x004c3530 | 0x004bbed0 | 4 | `read` | |
| 0x10 | 0x004c3fa0 | 0x004bc930 | | `record_size` | |
| 0x14 | 0x004357d0 | 0x00433d40 | | `sell_replaced` | sells the improvements of flag 0x2000 that a better one replaces ("The production choice") |
| 0x18 | 0x00435960 | 0x00433ee0 | | `ai_manage` | the AI's defence, drafts, rushes and upgrades ("The production choice") |
| 0x1c | 0x00436740 | 0x00434c40 | | `best_attacker` | over the unit types it can build (0x004c7ab0) with PRTO 0x8c bit 0: of the best PRTO 0x60, the cheapest; -1 for none |
| 0x20 | 0x00436840 | 0x00434d50 | 8 | `best_defender` | (aircraft, offence): the same of the best defence ("The production choice") |
| 0x24 | 0x00436a50 | 0x00434f70 | | `best_warship` | the same of strategy 8 by attack and defence |
| 0x28 to 0x38 | 0x00436b70 to 0x00437000 | 0x00435090 to 0x00435520 | 4, 0, 0, 0, 4 | `method_28` to `method_38` | AI methods; 0x30 and 0x34 look at the tiles around |
| 0x3c | 0x00437630 | 0x00435ba0 | 0x10 | `instruct_worker` | (x, y, exact, unit): a worker's job on a tile of its area, as the unit's state ("The workers") |
| 0x40 | 0x00437d60 | 0x004362d0 | 8 | `best_worker_tile` | (unit, exact): the tile of its area a worker should go to ("The workers") |
| 0x44 | 0x004382a0 | 0x00436830 | 4 | `method_44` | (exact): a count the workers compare with its size [guess: the tiles it can work] |
| 0x48 | 0x00438410 | 0x004369a0 | | `supported_units` | the units of the list at 0x00a75680 whose owner is the city's and whose home (unit 0x1c8) is this city **[likely]** |
| 0x4c | 0x00438480 | 0x00436a10 | | `method_4c` | |
| 0x50 | 0x00438640 | 0x00436bb0 | | `build_costliest` | sets its production to the costliest it can build ("The production choice") |
| 0x54 | 0x004387a0 | 0x00436d10 | | `method_54` | |
| 0x58 | 0x00438a90 | 0x00436fe0 | 4 | `ai_set_production` | (ask): the AI's choice of its production ("The production choice") |
| 0x5c | 0x00438d60 | 0x004371d0 | | `defenders_wanted` | the defenders the AI wants in it ("The production choice") |
| 0x60 | 0x00578170 | 0x0056bd40 | | `is_metropolis` | the city's level, 2 for `size` above `Rules::city_level_max_size[1]` (scenario+0x3cdc+0x104, 0x009e9ae8), 1 above `[0]` (+0x100, 0x009e9ae4), else 0; 2 or more **[likely]** |
| 0x64 | 0x005781b0 | 0x0056bd80 | | `is_city_or_larger` | the same level, 1 or more **[likely]** |
| 0x68 | 0x0042df10 | 0x0042c3a0 | 0xc | `method_68` | |
| 0x6c | 0x0042dd80 | 0x0042c210 | 8 | `method_6c` | |

`recomp.match` mispairs slots 0x1c to 0x24; the vtables give the pairs above.

## The parts

| Part | Vtable | sdd, write, read, size | FOURCC string |
|---|---|---|---|
| `buildings` (CityBuildings) | 0x0068615c / 0x00669044 | 0x004c9cb0, 0x004c42a0, 0x004c41f0, 0x004c42f0 / 0x004c24c0, 0x004bcc30, 0x004bcb80, 0x004bcc80 | "BInf" 0x006a3150 / 0x00686158 |
| `population` (CityPopulation) | 0x00686144 / 0x0066902c | 0x004c9d30, 0x004c9d00, 0x004c4170, 0x004c9ce0 / 0x004c2540, 0x004c2510, 0x004bcb00, 0x004c24f0 | "PopD" 0x006a3148 / 0x00686150 |
| `improvements`, `improvements_too` (Bitmap) | 0x00686130 / 0x00669018 | 0x004c99f0, DataIO's write and read, `jmp record_size` 0x005eb880 / 0x004ac3d0, DataIO's, 0x005e0f20 | "bitm" 0x006a3140 / 0x00686148 |
| `founded` (Date) | 0x00686090 / 0x00668f74 | `docs/re/saves.md`, "Dates" | |
| `ctpg` (CityCtpg) | 0x006860a8 / 0x00668f8c | 0x004c99f0, 0x004b3480, 0x004b3430, 0x004b34d0 / 0x004ac3d0, 0x004ac500, 0x004ac4b0, 0x004ac550 | "CTPG" 0x006a3130 / 0x00686138 |
| a citizen | 0x0068618c / 0x00669074 | 0x004c9b90, DataIO's, 0x005eb880 / 0x004c23b0, DataIO's, 0x005e0f20 | "Ctzn" 0x006a3380 / 0x00686388 |

A bitmap's bits are tested by `bitmap_contains` (0x005ef120 / 0x005df8d0,
`(i)`, `ret 4`; C3X's City_Improvements_contains) and set or cleared by
`bitmap_set` (0x005ef0e0 / 0x005df890, `(i, on)`, `ret 8`): bit `i & 7` of
the byte at `bits + (i >> 3)`, the shift arithmetic and nothing checked, so
that a negative index reaches the bytes before the bits. `contains` leaves
the rest of eax as the byte's index left it (`returns = "al"`), `set`
leaves it too (`returns = "none"`); on reads `on` as a byte. Both are
hand-written (`civ3/game/city_queries.cpp`).

## The queries

The city's queries (`civ3::cities`, `civ3/game/city_queries.cpp`), all
thiscall on the city but the last, which is cdecl. Names with `City_` are
C3X's, the others the repo's. The code is the same in both releases but for
the frames and one order of calls; every one reads its owner (the byte at
0x28) as a player of the 32 at 0x00a75698 / 0x00a52e98, and the owner's
fields at addresses of their own (`players_` in `civ3/overrides.toml`).

| Function | Steam | GOG | `ret` | Calls (Steam) |
|---|---|---|---|---|
| `city_has_improvement` (City_has_improvement) | 0x004b3af0 | 0x004acb50 | 8 | 86,412,229 |
| `city_improvement_obsolete` | 0x004b3c60 | 0x004accc0 | 4 | 364,367 |
| `city_has_resource` (City_has_resource) | 0x004b4e10 | 0x004ade30 | 4 | 762,114 |
| `city_can_trade_via_air`, `_via_water` | 0x004b4f70, 0x004b5010 | 0x004adf90, 0x004ae030 | 0 | 40,991, 188,002 |
| `city_improvement_maintenance` (City_get_improvement_maintenance) | 0x004b3dd0 | 0x004acdf0 | 4 | 776 |
| `city_net_commerce` (City_get_net_commerce) | 0x004b39f0 | 0x004aca50 | 8 | 1,697 |
| `city_controls_tile` (City_controls_tile) | 0x004c2b20 | 0x004bb4d0 | 8 | 140,388 |
| `city_requires_improvement_to_grow` | 0x004b8d50 | 0x004b1dc0 | 0 | 282,748 |
| `city_can_build_unit` (City_can_build_unit) | 0x004c7ab0 | 0x004c04e0 | 0x10 | 381,943 |
| `city_can_build_improvement` (City_can_build_improvement) | 0x004c7580 | 0x004bff80 | 8 | 17,763 |
| `city_building_defence_bonus` (City_get_building_defense_bonus) | 0x004c86a0 | 0x004c10b0 | 0 | 78,728 |
| `building_defence_bonus_at` (cdecl `(x, y, player)`) | 0x00579830 | 0x0056ceb0 | | 9,100,561 |

**An improvement it has.** `has_improvement(b, include_auto)` is true for
-1; false where the BLDG record's `required_government` (+0xd4) is not -1
and not the owner's government (+0xa0); with `include_auto`, true where the
owner's table at +0x20d0 (`PlayerHash`, C3X's Auto_Improvements) has the key
`b` or the key `(landmass + 1) * the building count + b`, the landmass the
city's tile's (`get_landmass`, its index inlined as `tile_at`'s); else its
bit of `improvements`. The table's look-up is inlined: none without buckets,
else from the bucket that the table's virtual key_index (+0x18) gives, each
bucket after it in turn, round to the first past the bucket count. The
second key is looked up whether the table has buckets or not, after the
tile's call. A building is **obsolete** for the city where its `obsolete_by`
(+0xe0) is not negative and the owner knows it (`players::has_tech`); the
function `improvement_obsolete` and its inlined copies in the others agree.
The result of these and of `has_resource`, `controls_tile`,
`can_build_unit` and `can_build_improvement` is in al: on the false paths
the rest of eax is a callee's or a field's, and their callers read al only
(`returns = "al"`, which the recompiler checks; Steam 0x00507b30's merge of
`improvement_obsolete`'s, `docs/re/players.md`).

**Resources.** `has_resource(r)` is false for -1 or `r` at or past the GOOD
count; where the owner has no capital (+0x2c, -1) or the city no trade route
to it (`trade_net_connected(city, capital, owner)`, `docs/re/map.md`, the
capital found in the city list inlined), its own bit `r & 31` of
`resources` (+0x9c, as 0 or 1 in eax); else true where the owner imports it
(0x0056a7f0 / 0x0055e730, which looks for another player in the game whose
entry of the owner's `unknown_1614` has its first two bytes set); else
false, but where the owner is in the game (`Game.player_bits`, bit `id &
31`) and the city has the bit it first calls 0x0056a900 / 0x0055e850, the
count of the players whose entry has the first byte set and the second not,
and leaves its result. `can_trade_via_air` and `can_trade_via_water` count
the improvements it has (with `include_auto`), not obsolete, with BLDG flag
0x200000 (allows air trade) or 0x100000 (water trade): the count above 0,
as 0 or 1 in eax. The building count is read again after each.

**Maintenance and commerce.** `improvement_maintenance(b)` is 0 where the
owner's table has `b` (here through `hash_table_look_up(b, null)`, 0x004c96b0
/ 0x004c1f80, C3X's Hash_Table_look_up) or the landmass's key, and where the
owner has a great or small wonder of flag 0x80 (pays the maintenance of
trade buildings, `players::count_wonders_with_flag(0x80, none)`) and the
building is commercial (characteristics bit 6); else its `maintenance`
(+0xac). `net_commerce(kind, science_age)` is `yields[6 + kind] + yields[9 +
kind]` (+0x25c and +0x268, the kind unchecked), and for kind 1 with
`science_age` while the owner's science age lasts (0x00568910 / 0x0055c890:
bit 0 of `unknown_15d0` and `unknown_15d4` at least the game's turn) that sum
`fild`ed, `fmul`ed by the float 1.25 (0x00686174 / 0x0066905c) and
truncated by `_ftol`: the product rounds to the precision control.

**The tiles it controls.** `controls_tile(n, consider_enemies)` is true for
n = 0 and false for n of 21 or more (n is signed: a negative one goes on to
neighbor_offset). The tile is `neighbor_offset(n)` from the city, x through
`map_wrap_x`, y wrapped inline where the map wraps north to south; off the
map, or with a territory (`get_territory`'s al) other than the owner's
byte, false. With `consider_enemies` and the tile in bounds
(`map_in_bounds`), each unit of the tile's stack (`get_unit` and
`tile_units_get`, the walk's next slot in n's argument slot, the units by the
unit list inlined) that can attack or defend (`units::attack_strength` or
`defence_strength` above 0) and that the owner takes for an enemy's
(0x00564e30 / 0x00558f70, C3X's Leader_is_enemy_unit) and that is visible
(`units::is_visible_to(-1, 1)`) makes it false. neighbor_offset's offsets
are locals 0xc and 8 (Steam) or 0x10 and 0xc (GOG) below the entry esp,
and the calls are below them.

**Growth.** `requires_improvement_to_grow()` gives, from the town's largest
size (`Rules::city_level_max_size[0]`, the scenario's +0x3ddc) on, where the
city has no improvement that is not obsolete with BLDG flag 0x800 (allows
city level 2, an aqueduct) and its place has no fresh water (0x00603850 /
0x005f39e0: the map's virtual 0x54 of (x, y, 9) or the tile's has_river,
C3X's ADDR_FRESH_WATER_GROWTH_BYPASS is in this test), the first BLDG record
with that flag; and from the city's largest size (`[1]`) on, unless it has
one with flag 0x1000 (level 3, a hospital), the first with that flag; else
-1. The size is `population.size` (+0x138).

**Units it can build.** `can_build_unit(type, exclude_upgradable, a,
allow_kings)` is false where the owner cannot (0x00576c60 / 0x0056a7c0,
C3X's Leader_can_build_unit, given type, a and allow_kings as the caller's
dwords); with `exclude_upgradable` (a byte), unless the type has ability
0xf (starts a golden age) and the owner's `golden_age_end` (+0x3c) is -1,
false where it can build a type of the type's upgrades (`upgrade_to`, +0x78,
to -1; recursively with `exclude_upgradable` 0); for a sea unit (class 1),
false unless the largest sea next to the city's place (0x005fe8a0 /
0x005eedb0) is a landmass (map+0x214, CONT records of 0x28 bytes) of more
than 20 tiles (+0x24); false where it lacks one of the type's three
resources (+0x7c, -1 for none); and for an army type (ability 0x12), false
unless the owner has a small wonder of flag 2 (builds armies without a
leader) in this city or any (`players::count_wonders_with_small_flag(2,
city)`).

**Improvements it can build.** `can_build_improvement(b, strict)` is false,
in this order, where the owner cannot (0x00576740 / 0x0056a2a0, C3X's
Leader_can_build_city_improvement, given b and the dword `strict`), where
it has the improvement (with `include_auto`) or it is obsolete, where it
lacks one of the two resources (+0xe4); for a coastal installation
(characteristics bit 0) where the largest sea next to it (0x004b5260 /
0x004ae280, C3X's City_get_largest_adjacent_sea) is not one of more than
20 tiles; where the building needs another (+0x90, not -1) of which it
needs one (+0xc0 is 1) and the city lacks it; for flag 0x800 where the place
has fresh water; for flag 0x1000 where the city is no larger than the town
and the city levels' largest sizes; for flag 0x8000 without a river within
the 21 tiles around (0x00603680 / 0x005f37f0, `(x, y, 21)`), for flag
0x4000 without a river or a lake (0x00603750 / 0x005f38c0, a water tile of a
landmass of fewer than 21) there; for a `bombard_defence` (+0x9c) above 0
where the city is larger than a town; with `strict`'s byte, where the
city's status has bit 4 and it has more than one shield and the building is
not a plain one (0x00576010 / 0x00569bb0: none of flag 1, characteristics
bits 2 and 3, flag 0x80000 and a spaceship part) and not capitalization
(flag 0x80000); for small wonder flag 0x20 where the city is the owner's
capital; for flag 0x80000000 (its resources in the city's radius) where a
resource is on none of the 21 tiles around in the owner's territory, as the
owner sees them (0x005e9710 / 0x005da1a0, C3X's
Tile_get_resource_visible_to), the tiles wrapped inline; and where the
landmass's key is in the owner's table. neighbor_offset's offsets are
locals 0x10 and 0xc below the entry esp in both releases, and the calls
below them.

**Defence.** `building_defence_bonus()` is the largest `defence_bonus`
(+0xa4) of the improvements it has, not obsolete, but those with a
`bombard_defence` (+0x9c) not 0 where the city is larger than a town (`size
> max[1] || size > max[0]`), twice that of one with a `bombard_defence`
above 0 where the owner has a wonder of flag 0x1000 (doubles city defences),
or 0. `building_defence_bonus_at(x, y, player)` is, on the map
(`map_in_bounds`), for the city of the tile there (`get_city`,
`id_list_object`) 0 where it has resisting citizens (0x004c28f0 /
0x004bb2a0 with race -1: the citizens whose status byte, +0x20, is set,
C3X's Citizen.Status **[guess: resisting]**), else
`Rules::city_level_defence_bonus` (+0x3dd0) of its level (2 above
`max[1]`, 1 above `max[0]`) plus its buildings' bonus; else, with no city
or off the map, `Rules::fortress_defence_bonus` (+0x3d64) for a tile with a
fortress (`has_fortress(0)`) or twice it with a barricade; and 25 more
where `player`, 0 to 31, has its bit in the tile's `radar_cover`. Steam looks
the tile up for that after testing the player's range, GOG before: the
only difference in calls.

The `overrides` suite's tests make a world of cities on a map-world
(`tools/recomp/tests/city_queries.py`): BLDG, PRTO and GOOD records with the
fields and flags the queries read, four players with their governments,
capitals, golden and science ages and tables (none, empty, or with
buildings' keys), the city list, the tiles' territories and cities, and
the landmasses. The owner's methods that work on its trade and its
abilities to build, the map's of the water around a place, the citizens'
count, a tile's resource and the table look-up are stubs, whose calls the
call log has; `controls_tile`'s world is a units' world
(`unit_queries.py`), whose strengths and sight run as the game's. The
golden master reaches every function.

## Yields, corruption and happiness

Each turn and whenever its tiles change, a city's yields are recomputed
(`civ3::cities`, `civ3/game/city_yields.cpp`), all thiscall on the city.
Names with `City_` and `Leader_` are C3X's, the others the repo's. The code is
the same in both releases. Calls are of `golden.sh`'s seven sessions (Steam,
#111).

| Function | Steam | GOG | `ret` | Calls (Steam) |
|---|---|---|---|---|
| `city_tile_yield_at` (City_calc_tile_yield_at) | 0x004b72f0 | 0x004b0330 | 0xc | 500,374 |
| `city_recompute_yields_and_happiness` (City_recompute_yields_and_happiness) | 0x004b7e30 | 0x004b0e80 | 0 | 226 |
| `city_recompute_production` (City_recompute_production) | 0x004b7590 | 0x004b05d0 | 0 | 19,342 |
| `city_recompute_commerce` (City_recompute_commerce) | 0x004b7770 | 0x004b07c0 | 0 | 19,342 |
| `city_recompute_happiness` (City_recompute_happiness) | 0x004c4660 | 0x004bcff0 | 0 | 23,763 |
| `city_compute_corrupted_yield` (City_compute_corrupted_yield) | 0x004b8140 | 0x004b1190 | 8 | 38,684 |
| `city_add_happiness_from_buildings` (City_add_happiness_from_buildings) | 0x004c4a80 | 0x004bd420 | 8 | 23,763 |
| `player_optimal_city_count` (Leader_get_optimal_city_number), on a player | 0x00573ab0 | 0x005676c0 | 0 | 38,743 |

`yields` (0x244, `City::Yield`) holds what they compute: the food the
citizens eat, the shields wasted, the commerce lost to corruption, the food
over, the shields and the commerce left, the commerce's luxury, science and
tax, and the luxury, science and tax of the specialists.

**A tile's yield.** `tile_yield_at(kind, x, y)` is, for kind 0, 1 or 2 (else
0), the map's food, shields or commerce of the tile there for the city's
owner (C3X's `Map_calc_food_yield_at`, `_shield_` and `_commerce_`:
0x005e65e0, 0x005e6a20, 0x005e6f30 / 0x005d7180, 0x005d75f0, 0x005d7ad0,
thiscall on the map, `(x, y, terrain_type, owner, 0, city)`, `ret 0x18`),
the tile's terrain type from its virtual 0xc8. It keeps the owner's byte in
the kind's argument slot meanwhile.

**The recomputation.** `recompute_yields_and_happiness()` clears
`tile_yields` (0x1c8), adds the three yields of the city's own tile
(neighbor_offset 0, wrapped by `map_wrap_x` and `map_wrap_y`) where it is on
the map, and of each of the 20 tiles around (neighbor_offset 1 to 20) that is
on the map and whose `city_area` (the tile's 0x6c) is the city's id, found
again by neighbor_offset for the yields; the offsets are locals at -0x18 and
-0x14 for the first, -0x10 and -0x14 for each tile, and -0xc and -8 again.
The food eaten is all of the tiles' food where status bit 0 is set, else
`food_per_citizen` (RULE 0xd0) for each citizen of `population.size` but
those whose status byte (the citizen's 0x20) is set, which it finds with
`id_list_object` in the citizens' list from 0 to `last`; the surplus is the
tiles' food less that. Then it recomputes production, commerce and
happiness.

**Production.** `recompute_production()`: the waste is
`corrupted_yield(tile shields, 1)`, the shields left the rest, and that
times a sum in quarters / 4 (truncated): 4, and the BLDG `production`
(+0xd0) of each improvement it has (with `include_auto`) whose `obsolete_by`
its owner lacks, but of those with flag 0x2000 (C3X's
Replaces_Other_Buildings) only the largest, of one whose
`required_building` the city has.

**Commerce.** `recompute_commerce()`: the tiles' commerce and the tourism of
each improvement it has (C3X's `City_get_tourism_amount`, 0x004b76c0 /
0x004b0710, `(b)`), less `corrupted_yield(that, 0)`, the corruption. Of
what is left the luxury is `(luxury_rate * net + 5) / 10` (the owner's
0x1a4) and the science `(science_rate * net + 5) / 10` (0x1a8), the luxury
`net - science` where both would take more than there is, and the tax the
rest. Each is then multiplied by its factor / 2: 2, one more for each
improvement it has, not obsolete, of BLDG flag 8 (luxury), 4 (science) or
0x10 (tax) 50%, and the science's two more for each wonder of flag 0x10
(doubles research) of its owner in this city
(`count_wonders_with_flag(0x10, city)`); the tax adds the income of building
wealth (C3X's `City_get_income_from_wealth_build`, 0x004b7a70 / 0x004b0ac0).
Negative ones are 0, and `commerce_net` their sum. The specialists' three
are the sums of their CTZN records' `luxury`, `research` and `tax`
(scenario+0xba8, 0x80 bytes each, by the citizen's `worker_type`, 0x13c) of
the citizens whose status byte is 0, the list's look-up inlined.

**Corruption.** `corrupted_yield(yield, reduced)` (`reduced` a byte, the
shields') is 0 for a yield not above 0 and all of it with `reduced` where
status bit 0 is set; 0 where the owner's capital (+0x2c) is no city of the
list (inlined); all of it under a government whose `corruption` (GOVT
0x18c) is 4 (C3X's catastrophic). Otherwise:

- the reducers: the improvements it has, not `improvement_obsolete`, of BLDG
  flag 0x100 (a courthouse), 10 more for the capital itself, 7 more for each
  wonder below that is in this city;
- the optimal number: `player_optimal_city_count`, plus a quarter of the
  world size's `optimal_cities` (WSIZ +4, of the map's 0x34) per reducer,
  and a quarter more with `reduced` and status bit 1;
- the distance: `map_distance` from the capital, or less from a wonder of
  small wonder flag 0x20 (reduces corruption) of the owner's government
  (`required_government` -1 or its own): a small wonder's city from the
  owner's 0x15e8 array, a great one's from `game_wonder_city`, of the owner;
- the share: by the government's kind, 3/4 of the distance (0, minimal),
  the distance (1 and 2), 3/2 of it (3), a quarter of the map's (width +
  height) / 4 (5, communal), else that quarter; times 5/4 without a capital
  or a trade route to it (`trade_net_connected`); between 2 and the
  quarter (2 where the quarter is below 2); halved, rounding up, with
  `reduced` and status bit 1, and once for each reducer;
- the nearer cities: for communal, half the owner's `city_count` (0x194);
  else the owner's other cities of the list that are nearer the capital, by
  the larger of the axes' distances (`map_distance_x` and `_y`, absolute)
  less ((their sum / 2 - the smaller) + 1) / 2, than this city's
  `map_distance`, or as near and founded earlier (the founding dates' unit,
  0x5c: years by the year, 0 counting as 1; months by the year, then the
  month; weeks where the years are equal, the original's test of equality
  where it means less) or as near, of the same date and of a lower id;
  past the optimal number they count twice, less it;
- the corruption: `(quarter * ((nearer * yield + 1) / 2) + share * yield *
  optimal + quarter * optimal / 2) / (quarter * optimal)` (`idiv`, which
  traps on 0), less the CTZN `corruption` (+0x78) of its citizens whose
  status byte is 0, at least 0, times the difficulty's `corruption_percent`
  (DIFF +0x74, of the owner's 0x30) / 100, at most `(9 - reducers) * yield /
  10` (the factor at least 0), and 0 where either is negative.

**The optimal number of cities.** `player_optimal_city_count()`: the world
size's `optimal_cities`, plus 3/8 of it for each small wonder of flag 0x20 of
the player (all of 3 times it under communal corruption), a quarter more
for a civilization (RACE, by the player's 0x20) whose `has_trait(1)` holds,
an eighth more under minimal or nuisance corruption, a sixteenth under
problematic, twice it under communal; for an AI (not in the game's
`human_players`) at the game's difficulty 3, 4 or above, an eighth, a
quarter or a half more; times the player's difficulty's
`optimal_cities_percent` (DIFF +0x6c) / 100, at least 1. It reads the
player's fields through its `this`.

**Happiness.** `recompute_happiness()` works on two counts, locals at -8
(`happy`) and -4 (`content`), which its callees add to through their
addresses. In order:

- the citizens' moods are set to content or unhappy (0x004c5130 /
  0x004bdad0: the citizens whose status byte is 0, content up to the
  difficulty's `content_citizens`, the others unhappy, counted in
  `unhappiness[1]`);
- `add_happiness_from_buildings(&content, &happy)`: of each building, of a
  wonder only where the owner's government allows it and it is not
  obsolete for the owner, where the city has it (with `include_auto`, not
  obsolete) its `happy` (+0xb4) is added and its `unhappy` (+0xbc)
  subtracted, the second also to `unhappiness[7]`; and where the owner's
  `building_counts` (0x15dc, a word per building) less one for this city
  is not 0, `happy_all_cities` (+0xb0) and `unhappy_all_cities` (+0xb8)
  times that count, or times the count of its continent's cities with it
  for a building of characteristics bit 4 (C3X's
  `City_count_other_buildings_on_continent`, 0x004c5410 / 0x004bdde0), the
  second to `unhappiness[8]`; each doubled where the owner has a wonder
  that doubles the building's happiness. Its second argument is not read;
- the draft: `(draft_unhappy_turns - 1) / draft_turn_penalty + 1` (RULE
  0x80) fewer happy faces, also in `unhappiness[5]`;
- the military police: where `city_resisting_citizens(-1)` is not above 0,
  the units on its tile of `count_units_at`'s filter 4, at most the
  government's `military_police_limit` (0x1ac), 0 for a negative limit or
  count, make content faces;
- the luxuries: the specialists' and the rates' luxury (0x004b3980 and
  0x004b3a80 / 0x004ac9e0 and 0x004acae0, `(0, 0)`: the yields' 9 + kind and
  6 + kind, kind 1's a quarter more in a science age with the second
  argument) / `citizens_per_happy_face` (RULE 0x8c); and the luxury
  resources it has (`has_resource` and the GOOD record's type 1, at most
  11), or with a marketplace (a building of flag 0x400, C3X's
  `City_count_improvements_with_flag`) the table at 0x006828d0 / 0x00665868
  of that count (0, 1, 2, 4, 6, 9, 12, 16, 20, 24, 28, 32), less the
  propaganda's `propaganda_unhappy` (0x1c0, also in `unhappiness[4]`), make
  happy faces;
- rushing: `(rush_unhappy_turns - 1) / RULE's 0xd8 + 1` (0x1c4; the RULE's
  `riot_chance` in `docs/re/bic.md`, 20 in Conquests) fewer, also in
  `unhappiness[6]`;
- war: three callees `(&content, &happy)`: 0x004c4d30 / 0x004bd6d0 adds a
  quarter of the size for each player in the game the owner is at war with
  and whose 0xcb0 entry of the owner is negative, at most the size, to
  `happy` **[guess: the happiness of a defensive war]**; 0x004c4de0 /
  0x004bd780 takes the war weariness (by the government's 0x1e4) from it,
  also in `unhappiness[2]`; 0x004c5010 / 0x004bd9b0 takes one for each
  citizen of the race of a player at war with the owner, also in
  `unhappiness[3]`.

The faces then change moods through 0x004c5220 / 0x004bdbe0 (`(n, from,
to)`, which returns how many changed): where `happy` is at least 0 and
`content` at most 0 they first cancel, as do the opposite signs, and then
the happy faces make n content citizens happy, half the rest of them unhappy
ones happy, and one unhappy citizen content where one face is left over;
the negative ones the same towards unhappy; the content faces make unhappy
citizens content and the negative ones happy citizens content (`content`
first where both counts are positive, last where they cancelled). Last,
`unhappiness` (0xcc, nine bytes by cause, C3X's names in `City::Unhappiness`)
is cleared where no citizen is unhappy (mood 2, the citizen's 0x128), else
each byte becomes its share of their sum in percent, through the x87 (`fild`,
`fdiv`, `fmul` by the float 100.0 at 0x006861a0 / 0x00669088, `_ftol`), as
the precision control rounds it.

**The tile's methods.** The tile's own `set_flags` and `clear_flags` (slots
0xe0 and 0xcc) and `set_resource` (0xec) are the base's, then: for kind 0
with a road's or a railroad's bit where the tile (as player 0 knows it) had
no road for `set_flags`, or had one for `clear_flags`, the trade network
told at (x, y) on the map (0x0058ac30 / 0x0057def0, `(x, y)`, **[guess: its
routes]**); for the overlays a city's yields count (bits 0 to 3) and for
`set_resource` always, the city of the tile's `city_area` recomputed and its
virtual 0x38(0) called; and for pollution (bit 6) at (x, y) on the map,
`set_flags` has that city recomputed and leave the tile
(`City_stop_working_tile`, 0x004c32d0 / 0x004bbc80, with `map_neighbor_index`
of the tile from the city within 21), and `clear_flags` the city of each of
the 20 tiles around (x, y) (`city_at`, the offsets in its kind's argument
slot and a local at -4) recomputed.

## Pollution and culture

Each turn a city may pollute a tile and gathers culture
(`civ3/game/city_pollution.cpp`, `civ3/game/city_culture.cpp`), all
thiscall without arguments and the same code in both releases; C3X's names.

| Function | Steam | GOG | Calls (Steam) |
|---|---|---|---|
| `city_pollution_from_population` (City_get_pollution_from_pop) | 0x004b8a10 | 0x004b1a50 | 816 |
| `city_pollution_from_buildings` (City_get_pollution_from_buildings) | 0x004b8b00 | 0x004b1b40 | 816 |
| `city_total_pollution` (City_get_total_pollution) | 0x004b8bc0 | 0x004b1c10 | 821 |
| `city_spawn_pollution` (City_update_spawn_pollution) | 0x004b9f00 | 0x004b2f80 | 816 |
| `city_update_culture` (City_update_culture) | 0x004b9600 | 0x004b2680 | 816 |
| `city_recompute_culture_income` (City_recompute_culture_income) | 0x004b7b20 | 0x004b0b70 | 3 |

**Pollution.** The population's is the size over the city's largest
(`city_level_max_size[1]`), and the buildings' the city's `pollution`
(0x48, which adding an improvement adds to); each is 1 instead where the
city has an improvement (with `include_auto`) whose `obsolete_by` its owner
lacks, of BLDG flag 0x20 for the first (C3X's Removes_Population_Pollution)
and 0x40 for the second (Reduces_Buildings_Pollution), and at least 0. The
total is their sum, the tests inlined. Each turn, where the total (the
buildings' first) is above 0 and the game's random number of 100
(`random_int` on `Game.random`, its low word) is below it, a random start
of 20 (the second draw) picks the tile: the first of neighbor_offset
`(i + start) % 20 + 1` for i of 1 to 20 that is on the map, in the city's
area (`city_area`) and not water (virtual 0x8c) gets pollution (virtual
`set_flags(0, 0x40, x, y)`), and for the screen's player the message
"POLLUTION" with the city's name (`text_param_string`,
`main_screen_map_message`). neighbor_offset's offsets are locals at -0xc
and -8.

**Culture.** The income (`culture_income`, 0x13c) sums, never below 0 as
it adds, what each improvement the city has (with `include_auto`), not
obsolete or a wonder, earns by the owner's Culture's reckoning (0x00502450 /
0x004f8ce0, thiscall on the player's Culture at 0x181c, `(b, city)`: the
BLDG's `culture` +0x98, doubled where the building's age (0x004c9c10)
is above 999 **[likely: years]**, halved, rounding up, while the owner is
`mobilized`; 0 for one obsolete and no wonder, or that the city has, without
`include_auto`, built by another civilization). `recompute_culture_income` tests obsolescence inline,
`update_culture` with `improvement_obsolete`. `update_culture` then stops
under a government whose corruption is 4 (catastrophic, anarchy's), and
under a xenophobic one (GOVT 0x24) where fewer than 0.51 of the citizens
(0x004c2950 / 0x004bb300, those of the list) are of the owner's race (C3X's
`City_count_citizens_of_race`), the share compared through the x87
(`fild`, `fidiv`, `fcomp` of the float at 0x00686178 / 0x00669060); else it
adds to each building's entry's `culture` (BINF) what it earns, the
obsolescence inlined, and to `culture[owner]` the income (at least 0), and
recomputes the cultural level (C3X's `City_recompute_cultural_level`,
0x004b7c10 / 0x004b0c60, `(0, 0, 0)`). `recompute_culture_income` runs
only in the defeat, idle-workers and victory sessions (four calls): through
improvements the city lacks, improvements without an `obsolete_by`, and
sums above 0 and at 0 or below; never through an improvement with an
obsolete tech or the wonders' exemption, which the `overrides` suite alone
tests.

## Production and growth

A city's orders and growth (`civ3/game/city_production.cpp`), thiscall,
C3X's names. The code is the same in both releases but for where the
compilers placed a shared call. Each keeps the locals whose addresses it
passes where its frame has them; their exception frames, which only
unwinding reads, are left out.

| Function | Steam | GOG | `ret` | Calls (Steam) |
|---|---|---|---|---|
| `city_turns_to_build` (City_get_turns_to_build) | 0x004c7300 | 0x004bfd40 | 0xc | 2,203 |
| `city_set_production` (City_set_production) | 0x004b6a70 | 0x004afab0 | 0xc | 299 |
| `city_spawn_unit_if_done` (City_spawn_unit_if_done) | 0x004c0210 | 0x004b8ba0 | 0 | 359 |
| `city_add_building_if_done` (City_add_building_if_done) | 0x004c08e0 | 0x004b9270 | 0 | 417 |
| `city_add_or_remove_improvement` (City_add_or_remove_improvement) | 0x004b3f20 | 0x004acf40 | 0xc | 49 |
| `city_add_population` (City_add_population) | 0x004c15d0 | 0x004b9f60 | 8 | 12 |

The order's type and id come through `city_get_order` (0x004399d0 /
0x00437e30, two pointers, either may be null), its cost through
`city_order_cost` (C3X's City_get_order_cost), an improvement's and a unit
type's costs to the owner through 0x00576480 / 0x00569fe0 and C3X's
`Leader_get_unit_cost`. A player's counts of the improvements and units its
cities order and the AI's weights of them are words at 0x15e0, 0x15e4,
0x15f4 and 0x15f8, by BLDG or PRTO record.

**Turns to build.** `turns_to_build(type, id, use_stored)`: 9999 where
`shields_net` is not above 0; the cost of an improvement or a unit type,
0 for nothing, the id itself for a type of another kind; for an improvement,
where the city's own order is one, the production gains its specialists'
`construction` (CTZN +0x7c, those of status 0), at least 0; with
`use_stored`'s byte, less its shields (and `extra_shields` for an
improvement), at least 0. The turns are the cost / production (`idiv`)
rounded up, at least 1.

**A new order.** `set_production(type, id, ask)`: nothing for the order it
has (but the city screen's refresh); where `ask`'s byte is set for the
screen's player outside a network game, C3X's
`City_confirm_production_switch` may refuse it. Then the order changes; a
capitalization (BLDG flag 0x80000) sets status bit 5, else it is cleared;
for an order but nothing, shields above the new order's cost are cut to it
(the cost of an order of no known type is `ask`'s whole dword, as the
original passes it); a mobilized owner's city (the player's 0xa4) sums its
tiles' yields again (C3X's `City_add_or_remove_tile_yield` of each tile in
its area, then its food and yields); a capitalization coming or going
recomputes the food, production, commerce and happiness; the old order's
count drops by one and the new one's rises (and C3X's
strategies of a unit type's), with the weights 0x40 down and 0x80 up for a
person's asked order; a new improvement clears the rally point, and a new
wonder tells the main screen (0x004e5df0 / 0x004dd420).

**A unit done.** `spawn_unit_if_done()`: where its shields (and an
improvement's extra ones) reach the unit's cost. A unit that costs more
population than the city has waits where the city's food surplus is 1 or
more, where a person plays in a network game, for the screen's player's
answer (0x004e2ad0 / 0x004da120: 2 builds it, 1 zooms to the city after the
turn), and for an AI's city a new choice (virtual 0x58(0)); a person's
other cities build it. Then status bit 4 is cleared, `extra_shields`
emptied, the shields kept that the next order allows, and the unit made
(C3X's `Leader_spawn_unit(type, x, y, -1, -1, 0, 0, -1)`) with its
experience from 0x004b7120 / 0x004b0160 (0 to 3). A unit of population cost
takes its citizens (`city_remove_population`) of the owner's race, then of
the others' players' up to the game's 0x144, the unit taking the race of
the last; where none is left the city is razed and the owner's end checked
(`players::check_elimination`, `docs/re/players.md`, "A player's end"). A rally point (`rally_x`, `rally_y`, as
words) sends the unit there: an air unit rebases where it can (C3X's
`Unit_check_rebase_target`, `Unit_rebase`; Steam traces "CityProd"
through a function that returns at once, GOG through `debug_trace`), the
others go to it (`unit_set_state(0x10)` and the unit's go-to); in a network
game the unit takes its turn and its message is sent. Then the queue's next
order or a new choice (virtual 0x58(1)), and for the screen's player the
advisor's report or the "CITYPRODUCE" message, and the map's redraw where
the tile is on the screen and in sight.

**A building done.** `add_building_if_done()`: a wonder the game already
has (its 0x4fc byte) makes a person's city choose again (virtual 0x50) and
shows the screen's player the "WONDERCHANGE" popup, constructed on the
stack at -0x26c0 with its part at +0x2138 (in a network game, a pending
message of the mp object at 0x2064 instead), and an AI's city choose again
(virtual 0x54) and, unless it chose the same wonder, 0x004c0fb0 /
0x004b9950. Otherwise an improvement it has or its owner cannot build
waits for the queue (a person's city with governor bit 4 clear asks the
owner again). Where the shields reach the cost, the shields are kept as
for a unit, the improvement added (`add_or_remove_improvement(b, 1, 0)`)
and the queue or a choice follows; the screen's player gets the report or
"CITYPRODUCE", another player's wonder the "WONDERPRODUCE" popup, and a
spaceship part of a player the screen's player has met (its 0xd70 of the
other) a summary.

**Adding and removing an improvement.**
`add_or_remove_improvement(b, add, quiet)`: it constructs a text reader
(-0x4e0) and a Surface (-0x2c4) on its stack and destructs them at the
end, using neither. Adding a spaceship part counts it (the player's
0x15fc) and does no more; the palace moves from the old capital (removed
there, recursively) and sets the capital; otherwise the improvement's bits
of both bitmaps are set, its BINF entry gets the year of a date of the
current turn (constructed on the stack at -0x550; 1 for 0), the owner and
no culture, the owner's building count rises, the upkeep adds its
maintenance and the pollution its pollution; a wonder is recorded in the
game (its city and its built byte) and the replay, a small wonder in the
owner's 0x15e8; a building that replaces others (BLDG 0x2000) sells each
other one it has that is not a wonder, palace or level building (the
treasury gaining its gold, the shields gaining its shields where the city
takes them, up to the order's cost) and removes it; a wonder's completion
shows its movie, or a popup in a network game, unless `quiet`; a wonder's
cost counts toward two scores where the game's rules 0x26000 say so; a
wonder of two free advances gives two techs from the owner's research on.
Removing clears the improvement's bit of `improvements` only, lowers the
count, upkeep and pollution, and forgets a wonder's or a small wonder's
city. Then either way the trade network, the owner's improvements without
building them, maintenance and economy where the building touches them;
the tiles' yields again for a building of water yields (BLDG 0x3800000) or
a wonder of trade in tiles (0x20), the food, production, commerce and
happiness, and the culture income for a building of culture.

**Growth.** `add_population(count, race)`: up to 255, each new citizen
(the list's add, its id through a local at -0x20, set up with the city and
the race, the owner's for -1) raises the size, and the tiles' yields, food,
production, commerce and happiness are recomputed as
`recompute_yields_and_happiness` does but through `map_in_bounds` and the
citizens' query of who resists; then the city's virtual 0x38(0).

## Founding a city

A unit founds a city, a goody hut gives one (`docs/re/units.md`, "Huts,
camps and captures"), a player's end respawns one (`docs/re/players.md`,
"A player's end") and a
scenario places them (0x005e1df0, `Placed city %s for %d`, from 0x005e18f0,
which no session runs): all through a player's new city, which sets it up.
Six functions, hand-written at `native` in both releases
(`civ3/game/city_founding.cpp`):

| Function | Steam | GOG | `ret` | What |
|---|---|---|---|---|
| `units::found_city(name, id)` (`unit_found_city`) | 0x005c1e10 | 0x005b34c0 | 8 | a unit founds a city at its place; the city or 0 |
| `players::create_city(x, y, race, id, name, recompute_borders)` (`player_create_city`, C3X's `Leader_create_city`) | 0x00572730 | 0x005663c0 | 0x18 | a player's new city; the city or 0 |
| `cities::set_up(id, x, y, owner, race, name, recompute_borders)` (`city_set_up`) | 0x004b5280 | 0x004ae2a0 | 0x1c | the new city's set-up |
| `players::next_city_name(name, city)` (`player_next_city_name`) | 0x00571f80 | 0x00565bd0 | 8 | the name of the player's next city |
| `cities::set_flip_grace(turns)` (`city_set_flip_grace`) | 0x004c4450 | 0x004bcde0 | 4 | the city's grace from the culture flip |
| `cities::set_default_governor()` (`city_set_default_governor`) | 0x004c4510 | 0x004bcea0 | | its governor's settings |

All are thiscall. `recompute_borders` is read as a byte. The GOG partner of
the set-up is the function that GOG's `create_city` calls where Steam's
calls 0x004b5280 (0x00566975, with the same seven arguments), and that of
the next name the one GOG's set-up calls where Steam's calls 0x00571f80
(0x004ae310): the same code, but for GOG's strcats of constant strings
inlined and the label's offset in the labels' table (below). The two
releases' code is otherwise the same but for the order of a few writes.

**The unit's founding** (callers: the AI's settlers 0x004619a0, the main
screen's command 0x004e2610, `NEWCITY` and `SETTLEMENT_FOUNDED`, and the
network game's 0x00479060). It takes the game's popup form first. Where the
screen player sees everything (`Game::has_debug_bit(8)`, 0x00428a70 /
0x00427310, which clears 4 and 8 in a network game), sees the tile
(`player_sees_tile`) or the unit is in contact with it
(`unit_in_contact_with`), the main screen shows the tile, and where the
unit's byte at 0x38d is set outside a network game, its animation 0xc plays
(`animator_play_unit`, with `battle_animating` and the unit's `unknown_1dc`
set around it). The territory's owner of its tile (the tile's
`get_territory`, a byte) may go to war with it (`unit_may_declare_war(owner,
1)`). Then its owner's new city at its place, of its race (unit 0x38), at
`id` (-1 for any, which the callers pass) and named `name` (none, for the
owner's next). Without one, the unit's owner, if it is the screen player,
is told `TOOMANYCITIES` (the popup's text, slot 0x170, flag 0x4000 in a
network game, then `popup_show`), and the founding returns 0. Else, where
the screen player sees everything, sees the tile or has the owner's
military map (contact bit 6), the unit's byte at 0x400 is cleared; the
unit despawns (`unit_despawn(0, 1, 0, 0, 0, 0, 0)`), and outside a network
game the city's `ai_set_production(1)`.

**A player's new city.** None where the city list holds 512 cities (`last
- free_count + 1`; C3X's `ADDR_CITY_LIM_CMP_IN_CREATE_CITY` patches the
compare) or the tile has a city (`tile_has_city`). The tile's landmass
(`tile_at`, slot 0xb8) is read before the city is made: `new 0x544` and
the city's constructor, put in the city list as the makers of airbases,
radar towers and outposts put theirs (`id_list::insert`, "The city list"):
for -1 in the first free slot or a new one; at an id, none where one is
there, the base's constructor and the two vptrs inlined (for -1 the
constructor 0x00578150 is called), the list grown and its slots between
freed. Then:

- each unit of another player on the tile despawns: in a network game
  through the network object (`mp_despawn(id, player, 0, 0, 0, 1)`), else
  `unit_despawn(player, 0, 0, 0, 1, 0, 0)`;
- where the tile is not a landmark (slot 0x78) and its terrain has a
  worker job that changes it (`terrain_rule_70`, TERR 0x70, not -1), the
  map changes it to its base terrain (`map_change_tile_terrain(base, x,
  y)`): a forest, jungle or marsh goes; the overlays 0x5c (mine,
  irrigation, fortress, pollution) are cleared (`clear_flags(0, 0x5c, x,
  y)`);
- the game's `city_count` and its count of cities on the landmass
  (`Game+0x4f0`), the player's `city_count` and `cities_on_landmass` one
  more;
- the city whose area the tile was in (the tile's `city_area`) stops
  working it (`city_stop_working_tile` of `map_neighbor_index(its x, its y,
  x, y, 21)`), the tile gets the city (`set_city(id)` and `city_area = id`)
  and that city's `method_38(0)`;
- the set-up (below), with the player's id;
- the map is redrawn where the screen player sees everything or has
  explored the city's tile, and the tile is on the screen.

**The set-up** writes the fields below; the constructor's are in "The base's
constructor", and the rest stay as `new` left them. It sets `id`, `x`, `y`,
`owner` (a byte), the rally point to -1, and the name: `lstrcpynA(name,
0x18)` of a name that is not empty, else the owner's next. It empties the
citizens' list as the CITY record's read does (its citizens to the deferred
deletion, `clear(1)`, the slots freed and made anew with the starting
capacity, 0x00686080 / 0x00668f64), and clears `resources`,
`culture_income`, `culture`, `propaganda_unhappy`, `rush_unhappy_turns`,
`status`, `upkeep`, `food`, `shields`, `pollution`, `animation_id`, the
order's type, `queue_count` (`clamp_int(0, 0, 9)`) and the queue's types,
`unknown_68`, `unknown_d8`, `unknown_6c`, `draft_unhappy_turns`,
`improvements` and `improvements_too`'s bits, `yields`, `unknown_a0`,
`extra_shields` and `tile_yields`; it sets `unknown_f4` to -1,
`unknown_5c` to 1 and `founded` to the game's turn (`date_set_turn`). Its
governor's settings (`set_default_governor`) and grace (`set_flip_grace(10)`)
come in between, and `city_reset_specialists(population.specialists, -1)`
(0x004c2150 / 0x004baaf0 **[guess: the specialists put back to work]**),
which an empty list leaves alone. Then:

- the 21 tiles of its area on the map get bit 0x20000 of their features
  (`set_flags(2, 0x20000, -1, -1)`) **[guess: a city's area]**;
- where the owner has one city (`players_city_count`), it is the owner's
  capital (`player_set_capital`) and gets the first building that is the
  centre of an empire (BLDG flag 1: `city_add_or_remove_improvement(b, 1,
  0)`, the palace); in a flag game (`Game::flags` 0x24000), where the
  owner is owed a flag unit (`victory_points[1]`, which a flag sent home to a
  player without cities counts, `players::spawn_at_capital`), the RULE's
  flag unit there (`player_spawn_unit`), without the debt paid;
- with `recompute_borders`, the borders (`territory_recompute_borders`);
- the map view's refresh of the tiles around it by its cultural level
  (0x00585fb0 / 0x00578e90 on 0x00a30a70 / 0x00a0e270, the object whose
  flags `map_view_flags` are **[guess: the main screen's map]**);
- the replay's entry of a new city (`replay_add(kind, owner, x, y, name,
  0)`, kind 0 where the map's byte at 0x210 is set, else 1);
- where its tile has a road bonus (`tile_road_bonus`, C3X's
  `Tile_get_road_bonus`: its terrain's, a landmark's own), the road
  (`set_flags(0, 1, x, y)`), with the railroad where the owner knows its
  worker job's tech (TFRM 4, `set_flags(0, 3, x, y)`);
- the trade net's news of a city (0x0058b070 / 0x0057e320: for each player
  from 1 to 31 in the game and not at war with the owner, the owner among
  them, its connections
  recomputed through the tile's `connected_city`, then the resources);
- the timers: `timer_count` the building count, the vector grown to it by
  inserts of 0 at its end (`int_vector_insert(last, n, &zero)`, the zero a
  local of the frame) or cut by an erase, and each 0;
- the yields of its tile and of the tiles of its area whose `city_area` is
  its id (`city_add_or_remove_tile_yield(k, 1)`), then
  `city_recompute_food_and_yields`;
- below 255 citizens, a citizen: `city_add_citizen(&index)` and
  `citizen_init(index, id, race)` (the owner's race for -1), the size one
  more (up to `INT32_MAX`), `city_recompute_yields_and_happiness` and
  `method_38(0)`;
- an AI's first city gets the free units of the game's difficulty (DIFF
  0x4c to 0x58): `ai_defensive_start_units` of `best_defender(0, 1)`'s type,
  `ai_offensive_start_units` of `best_attacker`'s, and of the RULE's start
  units 1 and 2 (0x009e9acc, 0x009e9ad0 / 0x009c72cc, 0x009c72d0) as many
  as `extra_start_unit_1` and `_2`, each count read again each time; and an
  AI's city a unit of `method_20(0, 1)`'s type where the game's flags have
  one of 0x25c00 and its difficulty is above 2 **[guess: which modes]**;
- `method_58(1)` and `method_38(1)`;
- a colony on its tile is removed (`colony_remove(1)`, by the tile's
  building in the colonies' list), an airbase (`airfield_remove(1)`), a
  radar tower and an outpost (`map_remove_radar_tower`,
  `map_remove_outpost`);
- bit 1 of `map_view_flags`;
- `variants`, six distinct values of the C runtime's `rand() % 8`, drawn
  until six differ, and the first four in `variants_too` (both -1 first).

**The next name** (callers: the set-up, the main screen's founding command
0x004e2610 twice, for the name it offers, with no city, and the scenario's
placement 0x005e1df0).
From the player's `next_city_name` (0x1308), each turn of a loop builds a
name in the game's temporary string, `name` gets it (`lstrcpynA(name,
temp, 0x18)`), and it is taken where another city than `city` has it
(`_stricmp`) or where it is empty and any other city exists; the index goes
on by one each turn. With a civilization's list of `count` names
(`city_name_count`, the RACE record's 0x928), the index's name is the list's
`index % count` and its round `index / count`:

- an odd round's names are new: "Neo-Tokyo" for Tokyo in the English game
  (`language` 0), else the label 0x350 / 0x34c of the labels' table ("New",
  through `text_buffer_check_ptr`) and a space before the name, but for a
  name that starts with the label (`_strnicmp` over the label's length);
- the second round's Istanbul is "Not Constantinople" and Tenochtitlan
  "Mingapulco" in the English game; rounds from the third have a space and
  `round / 2 + 1` after the name ("Rome 2", "New Rome 2").

A list of none gives `index / 2 + 1` as the name. At the end the player's
index is the one after the name's, modulo the count: a list of none
divides by 0 there, as `idiv` traps. The strings are 0x00749c04 to
0x00749c48 / 0x0072cc90 to 0x0072ccd4.

**The grace** sets the city's `flip_grace` and raises that of every city of
another player on the 76 tiles around it (neighbor_offset's 1 to 0x4c,
wrapped inline once, `city_at`) to at least as much (callers: the set-up
with 10, and the change of owner, `Leader_do_capture_city` 0x00570bb0,
#187).

**The governor's settings** (callers: the set-up, and the change of
owner): for a person's city outside a network game, those of the
owner's capital (`governor`, `build_never` and `build_often`) where the
game's preferences have bit 20 and the capital is in the list, else the
preferences' (`governor`, `governor_never` and `governor_often` of the new
game's setup, `docs/re/exe-os.md`); for an AI's, its civilization's
(`governor_settings`, `build_never` and `build_often`, RACE 0x94c to
0x954).

The functions keep no frame bytes (`kept.json`), and keep the locals whose
addresses the original passes on in its frame: the grace's and the set-up's
neighbor_offset offsets (in the set-up, both rings at the first ring's
places: Steam's second ring has them in other argument slots, GOG's in
others still, which nothing reads after it) and the set-up's local of the
citizen's index, which is the timers' zero before it. The original's next
name formats its numbers into buffers of its frame, which the hand-written
one formats on the host.

The `overrides` suite's tests make the moves' world (`unit_move.py`'s
`found-` kinds) with the civilizations' lists of names (of none now and
then, which traps), the players' next names and city counts, the city list
with free slots, the cities' names (some that the lists give), grace,
timers and vtables, the label of "New", the DIFF records' free units and
the game's preference, modes and difficulty; and the ids, names, races
and grace's turns of the edge cases above (the list full, an id in use, a
free slot, past the last and past the capacity). The new city's set-up,
the addition of an improvement, the borders' recomputation, the map view's
refresh, the trade net's news and the base's constructor are stubbed (the
last because it copies a byte of its frame, which nothing reads, into the
timers' allocator, from code below `create_city`'s that is the original's
on one side and hand-written on the other), and the stub of
`city_add_citizen` gives the index.

## Capture, culture flip and a player's end

Read from Steam's code (`re/exports/Civ3Conquests.exe.c` and the
disassembly); the counts are of the golden master's sessions on Steam's
`build`, from gdb breakpoints on the blocks named below (by the address of
their first instruction), and agree with the coverage build's call counts.
The `fate`, `rebuff`, `regicide` and `wonders` sessions (#185) were added
to reach them.

**`Leader_capture_city(city, unit, by_force, flip)`** (0x0056f6c0 / GOG
0x00563410, thiscall on the capturing player) decides what happens to a city
another player enters or wins over; its callers are a unit's move into the
city (0x005c7a40, 0x005d3180, and the network's 0x00479910: `by_force` 1),
the culture flip (0x004b9850: `(city, 0, 1, 1)`), the Propaganda mission of
espionage (0x00532290: `(city, 0, 1, 1)`), a city traded in diplomacy
(0x0050ca20: `(city, 0, 0, 0)`) and the network's 0x0046c1c0. Its branches:

| Branch | Block | Taken by |
|---|---|---|
| the barbarians (player 0): no unit, nothing | 0x0056fb87 | |
| barbarians: a town (not above the rules' town size) with a building of defence loses it (`BARBARIAN_DESTROY_WALLS`) | 0x0056f758 | fate, rebuff (Neapolis, City Walls) |
| barbarians: under 11 shields and two citizens or more of the owner's race: one dies (`_POPULATION`) | 0x0056f8ce | fate, rebuff (Pisae) |
| barbarians: under 11 shields, under two of the owner's race and gold in the treasury: they take the treasury over the owner's city count (`_GOLD`) | 0x0056f94e | fate, rebuff (9 each), borders (10), unitactions (1) |
| barbarians: 11 shields or more, or no gold: the shields are lost (`_PRODUCTION`) | 0x0056fa79 | fate, rebuff (Ravenna) |
| flip to the human: `WE_CONVERT_CITY` (`_WITH_WONDER`) asks; the first choice takes the city | 0x0056fd72 | fate, rebuff (Antium); wonders (Brundisium, `_WITH_WONDER`) |
| flip to the human, rebuffed: the city stays, and the owner's player+0x1ec + 0x4c × capturer counts it | 0x0056fe25 | rebuff |
| flip to an AI that refuses (vtable slot 0x14 false): `THEY_REFUSED_TO_CONVERT_CITY` to a human owner, and the same count | 0x0056fecc | fate (Caesaraugusta) |
| flip to an AI that accepts, `THEY_CONVERT_CITY` (`_WITH_WONDER`) to a human owner | 0x00570043, 0x00570077 | fate, rebuff (Veii to America); wonders (Veii, `_WITH_WONDER`) |
| flip or Propaganda to a human in a network game: the deal is stored (0x00767364) for the network and nothing else | 0x0056fe63, 0x0057005f | multiplayer only |
| by force: a city of size 1 with one citizen of its owner's race, where the capturer has no culture in it, is destroyed (`WE_DESTROY_CITY_GOLD`, `THEY_DESTROY_CITY_GOLD` to a human owner), `City_raze`, then the owner's end | 0x00570477, 0x0057055b, 0x00570584 | battles (Nisibis, `WE_`); wonders (`THEY_`: Tarentum, Rome, Neapolis) |
| by force, by the human: `WE_CAPTURE_CITY_GOLD` (`SEIZE_CITY_WITH_WONDER`) asks; the second choice razes (0x0056f620), then the owner's end | 0x00570838, 0x00570881 | battles, campaign (kept); fate, rebuff (Cuzco kept, Madrid razed); wonders (both `_WITH_WONDER`) |
| by force, by an AI that razes (vtable slot 0x18 true): `THEY_RAZE_CITY_GOLD` (`CITY_RAZED_WITH_WONDER`) to a human owner, 0x0056f620, the owner's end | 0x005709d4, 0x00570a1b | wonders (Caesarea, `_WITH_WONDER`); the text without a wonder not reached |
| by force, by an AI that keeps it: `THEY_CAPTURE_CITY_GOLD` (`CITY_LOST_WITH_WONDER`) to a human owner | 0x00570b42 | defeat, campaign, government; AI from AI in government, idleworkers, rotation, victory; wonders (Jerusalem, Brundisium, `_WITH_WONDER`) |
| neither: a city traded | 0x0057017f to 0x00570b82 | wonders (Syracuse given to America) |

Every branch but the barbarians', the refusals, the razes and the
network's ends in `Leader_do_capture_city` (0x00570bb0), which for the
owner's capital loses its spaceship (0x0056f4c0) and makes a new capital
(0x0044a1a0), as `City_raze` (0x004b5c80) does for a capital it razes:
fate's Cuzco, the Incas' only city, defeat's last city, and regicide's Rome,
which the player's end razes. Game::flags 0x400 (elimination) makes the end
that follows a raze or a destroyed city forced once the owner has lost
`Game+0x340` cities (its `cities_lost`, player+0x15b4, counts them); the sessions' games
are without it. The
`_WITH_WONDER` texts need a wonder (BLDG flag 4) in the city, which the
`wonders` session's cities have: the text is chosen past a branch of one
instruction that the optimised build's line table loses, so they were
told apart by the messages on screen and the breakpoints on the blocks
that find a wonder (0x0056fc17 for a flip, twice, and 0x0057066f by force,
five times). The AI never razes (vtable slot 0x18, 0x00445960) a city with
a wonder it built or one not obsolete to it, so the Aztecs of
`rome_city_wonders.SAV` are given Metallurgy, which makes Caesarea's Great
Wall obsolete, and keep Jerusalem for Sun Tzu's Art of War.

**The culture flip** (0x004b9850, a city's each turn, "The culture flip"
below) offers a city to another player whose claim on it wins a draw. A
capture sets its countdown (`flip_grace`) to 1 by
force and 10 for a flip or a trade, and at least that in the other players'
cities around it. The AI's slot 0x14 (0x00445870) accepts a city where it
is at war with its owner, the city has a wonder (BLDG flag 4) that the
slot's tests of techs and governments let count, it has citizens of the
AI's race, or the AI has fewer than twice its optimal
number of cities (`player_optimal_city_count`): in a game of a few cities
only a byte-edited city count makes it refuse (`saves/README.md`,
`rome_city_fate.SAV`).

**The player's end** (`players::check_elimination(landmass, killer,
forced)`, 0x00574d60 / 0x00568950, which `civ3/overrides.toml` called
`player_landmass_changed`; `docs/re/players.md`, "A player's end"). Its
branches:

| Branch | Block | Taken by |
|---|---|---|
| the barbarians: returns 0 | 0x00574d72 | (not told apart by its breakpoint, which shares its line) |
| a player already out: only the network's clean-up | 0x0057584f | |
| not forced, Game::flags without 0x1800 and a city left: returns 0 | 0x00574db9 | every session (the 161 calls of #184) |
| no city left (or 0x1800): a unit with PRTO `worker_actions` bit 1 (a Settler) keeps the player in | 0x00574e28, 0x00575601 | campaign, fate, rebuff |
| with 0x1800 (regicide, mass regicide): only a unit of ability 0x1d (a king) keeps it in, whatever its cities | 0x00574e06 | regicide (22 units, no king) |
| the end: diplomacy and contacts cleared, its cities razed (`City_raze(killer, 1)`), its colonies, airfields, radar towers and outposts removed, its units killed but for some | 0x00574e55 | defeat, fate, rebuff, regicide |
| an AI's respawn (Game::flags 0x80, a landmass, player flag 2 clear): a city on the landmass's best free tile (`Leader_create_city`) with units, the kings with 0x1800, flag 2 set, the player back | 0x00575181 | fate, rebuff (Spain at Barcelona) |
| the human's end: the game ends (0x004f9fb0) | 0x0057582d | defeat, regicide |
| an AI's end: `CIV_DESTROYED_BY_PLAYER` (0x004e5870) | 0x00575839 | fate, rebuff (the Incas, whose flag 2 the save sets) |

The respawn's kings (0x1800 with a respawn) are not reached: the regicide
session's end is the human's, which never respawns.

## Taking a city

A player takes a city by moving a unit into it (the step to a neighbouring
tile, `units::step`, `docs/re/units.md`), by its people's choice (the
culture flip, 0x004b9850, #189), by a propaganda mission (0x00532290,
`ESPIONAGE_MISSION_INITIATE_PROPA...`), by a treaty (0x0050ca20, with
`MILITARYALLIANCE` and `TRADEEMBARGO`), 0x005d3180 and the network game's
messages (0x0046c1c0, 0x00479910): all through `Leader_capture_city`. The
barbarians raid a city instead. Nine functions, hand-written at `native` in
both releases (`civ3/game/city_capture.cpp`); `unit_wake` (0x005cd730 /
0x005beb10), which the issue lists too, is #183's (`docs/re/units.md`):

| Function | Steam | GOG | `ret` | What |
|---|---|---|---|---|
| `players::capture_city(city, unit, involuntary, converted)` (`player_capture_city`, C3X's `Leader_capture_city`) | 0x0056f6c0 | 0x00563410 | 0x10 | the capture, or the barbarians' raid; whether the barbarians raided it (al) |
| `players::do_capture_city(city, involuntary, converted)` (`player_do_capture_city`, C3X's `Leader_do_capture_city`) | 0x00570bb0 | 0x00564800 | 0xc | the change of owner; 0 (al) |
| `players::raze_captured_city(city)` (`player_raze_captured_city`) | 0x0056f620 | 0x00563370 | 4 | a city its taker razes |
| `players::choose_capital(lost)` (`player_choose_capital`) | 0x0044a1a0 | 0x004482b0 | 4 | the loser's new capital (`docs/re/players.md`, "The capital and the spaceship") |
| `players::lose_spaceship(taker)` (`player_lose_spaceship`) | 0x0056f4c0 | 0x00563220 | 4 | the loser's spaceship lost |
| `cities::capture_citizens(taker, loser, involuntary, converted)` (`city_capture_citizens`) | 0x004c26e0 | 0x004bb090 | 0x10 | the citizens under the new owner, and those who resist (`RESISTERS`) |
| `cities::release_animation(force)` (`city_release_animation`) | 0x004c8180 | 0x004c0bb0 | 4 | the city's animation off the map |
| `citizens::set_owner(player)` (`citizen_set_owner`) | 0x004b2da0 | 0x004abe10 | 4 | a citizen under a player |
| `citizens::set_resisting(resisting)` (`citizen_set_resisting`) | 0x004b2f90 | 0x004ac000 | 4 | a citizen's resistance begun or ended (`RESISTANCEENDS`) |

All are thiscall, of the taker for the first three, of the loser for the
next two. The flags are bytes. `recomp.match` gave no GOG partner for
0x0044a1a0: it is 0x004482b0, which GOG's `City_raze` (0x004aecc0) calls at
0x004aeebc right after `player_lose_spaceship` (0x004aeeb4) where Steam's
(0x004b5c80) calls 0x0044a1a0 at 0x004b5e9a right after 0x0056f4c0, with
the same code (523 bytes, the same calls). The releases' code is the same
but for the order of a few reads, the frames, and GOG's strcats of the
wonder's link's constant strings, which it inlines as moves of their bytes
(Steam's `strcat` of 0x00745d38, 0x00745d34 and 0x00745d20; GOG's 0x00728d40,
0x00728d2c, 0x00728d28): it also reads some of the players' fields through
the named globals of the first player's where Steam reads them through the
player's address and the other way round (the loser's treasury in the gold
taken), which the game keeps in one place.

**The barbarians' raid** (`capture_city` with player 0). Without a unit it
returns 1 at once. A town (`city_size_level` 0) with walls
(`city_bombard_defence` above 0) loses them (`city_bombard_building(0)`:
`BARBARIAN_DESTROY_WALLS` to its owner on the screen, with the owner's
leader title, the city, the tribe's name, RACE 0's city names + 0x18 ×
the unit's `barbarian_tribe`, and the building). Otherwise, a city of more
than 10 shields, or of one citizen of its owner's race or none and an
owner without gold, loses its production: its shields are 0, or for an
order that costs nothing (`city_order_cost` 0 or less) that cost
(`BARBARIAN_CAPTURE_CITY_PRODUCTION`, with what it builds, `city_get_order`).
A city of more citizens of its owner's race loses one
(`city_remove_population(1, race, 0)`, `BARBARIAN_CAPTURE_CITY_POPULATION`),
and else its owner loses its gold divided by its city count (`idiv`; at
least 1, or all of less than 2), the treasury set as `player_set_treasury`
sets it, inlined (a key of `timeGetTime() % total - 0x3039`, or `% 0xd431 -
0x8235` for none, and the rest; `BARBARIAN_CAPTURE_CITY_GOLD`). Each message
plays the raid's sound (`play_city_sound(0)`). The unit leaves
(`unit_despawn(0, 0, 0, 0, 0, 0, 0)`) and the capture returns 1.

**A player's capture.** In a network game the city's id is marked in
the network's flags of cities (0x007e10d4 / 0x007c6d34, for the city the
list has) and the network forgets its messages (`mp_forget_city`).

- `converted` (the culture flip): the wonders' link (below) for the text;
  the taker on the screen is asked (`WE_CONVERT_CITY`, `..._WITH_WONDER`),
  in a network game instead a pending message is left in the network
  object (+0x2064: 0x1000 with a wonder, else 0x800, the city's id, the
  taker, the loser, -1) and the capture returns 0; a choice of 1 refuses,
  which adds one to the loser's relation 15 with the taker (+0x1b0 +
  taker × 0x4c + 0x3c, **[guess: conversions refused]**). An AI taker asks
  its slot_14 (the city), and refuses where it says no
  (`THEY_REFUSED_TO_CONVERT_CITY` to the loser on the screen, and the same
  count). A person taker in a network game returns 0. Otherwise the loser
  on the screen hears it (`THEY_CONVERT_CITY`, `..._WITH_WONDER`), and the
  change of owner follows.
- Neither `converted` nor `involuntary`: the change of owner at once.
- `involuntary` (by force): where neither is the barbarians and the loser
  is another, its relation 13 with the taker goes up by 0x10 and 14 is
  set to its own plus 0x10 (`player_set_relation`); in a game whose flags
  have 0x26000 the taker's `victory_points[0]` and `unknown_15b8[3]` add
  the game's `unknown_340[8]` per citizen. The gold: all of the loser's
  for its last city, else its gold divided by its city count, halved for a
  town and three quarters for a city (rounded to 0, `city_size_level`
  inlined), and for a unit whose type has the special actions 0x10080000
  **[guess: which]** as much again (the bonus); the taker's treasury plus
  both, the loser's less the share, each set as the treasury's setter
  does. A city without the taker's race among its citizens and without its
  culture (`culture[taker]`) loses a citizen
  (`city_remove_population(1, -1, 0)`, with one more each in the loser's
  relations 13 and 14 as above), but one of a single citizen of the
  loser's race and of `unknown_5c` 1 is destroyed: `WE_DESTROY_CITY_GOLD`
  (the taker on the screen, the gold with the bonus) or
  `THEY_DESTROY_CITY_GOLD` (the loser, the share), `City_raze(taker, 0)`,
  the loser's end checked (below), and the capture returns 0. Then the
  wonders' link; the taker on the screen outside a network game chooses
  (`SEIZE_CITY_WITH_WONDER` or `WE_CAPTURE_CITY_GOLD`, 1 razes), an AI asks
  its slot_18 (`CITY_RAZED_WITH_WONDER` or `THEY_RAZE_CITY_GOLD` to the
  loser on the screen); a razed city goes through `raze_captured_city` and
  the loser's end, and the capture returns 0. A kept one tells the loser
  on the screen (`CITY_LOST_WITH_WONDER` or `THEY_CAPTURE_CITY_GOLD`) and
  changes owner.

The texts' players are the leader's title (`government_leader_title` of
the government and the gender, `player_leader_gender` inlined), the city's
name, the taker's noun and adjective (`player_civ_noun` and
`player_civ_adjective` inlined: the custom ones where set, else the RACE
record's slots 0x18 and 0x08) and the gold; the texts go through the popup
form's slot 0x170 (or `popup_form_set_text`, `popup_set_text_key`) with the
flag 0x4000 in a network game, and `popup_show(0, 0)`. **The wonders'
link** is the last of the city's great wonders (BLDG characteristics bit 2,
`city_has_improvement`) as `$LINK<name=civilopedia>` in the game's
temporary string, each wonder starting it anew, which is the text's fourth
parameter where there is one. **The loser's end**: its `cities_lost` goes
up by one, and `players::check_elimination(landmass, taker, out)` checks it,
`out` (a byte) set in a game of elimination (`Game::flags` 0x400) once the
count reaches the game's `unknown_340[0]`; the original builds the byte in
the low byte of an argument slot it reuses (Steam's city argument, GOG's
unit argument), and the callee reads only that byte (GOG 0x00568981), so
the hand-written capture passes the flag alone.

**Razing the city** (`raze_captured_city`): the loser's relation 16 with the
taker (`players_relations_16`, **[guess: cities razed]**) up by one, half
its citizens (rounded to 0) the taker's slaves (`player_spawn_unit` of
RULE's captured unit at the city, -1, -1, 0, 0, of the loser's race), and
`City_raze(taker, 0)`.

**The change of owner** (`do_capture_city`; callers: the capture and the
network game's message, the call at 0x0047d75e) keeps the city's CTPG in a local
(`city_ctpg_construct`, DataIO's assignment, its fields 0x1c to 0x2c) and
puts it back after: 0x4 to 0x24 and 0x2c as dwords, 0x28 as a byte.

1. Its capital: where the city is the loser's, its spaceship
   (`lose_spaceship`), `capital_taker` and `capital_loss_turns`, its new capital
   (`choose_capital`), and the palace (BLDG flag bit 0) removed from the city
   (`city_add_or_remove_improvement(b, 0, 0)`, as all removals).
2. The buildings: each improvement of culture above 0 that is no wonder,
   small wonder, palace or of BLDG flags 0x1800
   (`city_has_unprotected_improvement`, C3X's `City_has_unprotected_improv`)
   goes; by force (not `converted`), without the taker's race among its
   citizens, each other such improvement goes for a draw of 0 in 4
   (`random_int(4)`, its low word); every small wonder (characteristics
   bit 3) goes.
3. The players in the game (`Game::player_bits`, from player 1) clear the
   city's id in their `unknown_1608` and `unknown_160c` of its landmass;
   the units whose AI's city it is (+0x1c8) wake (`unit_wake`); its order
   is none (`city_set_production(0, -1, 0)`).
4. The counts: the loser's `building_counts` down by one for each of its
   improvements (not below 0) and the taker's up, the city counts and the
   counts of cities on the landmass moved; the owner byte is the taker's.
5. The roads: where its tile has a road bonus (`tile_road_bonus`), the tile
   gets a road (`set_flags(0, 1, x, y)`, slot 0xe0), and the railroad too
   (3) where the taker knows the tech of worker job 4's (TFRM
   `required_tech`; `player_has_tech` inlined).
6. The loser's units on its tile, but those in an army
   (`unit_containing_army`): by force they despawn (`unit_despawn(taker,
   0, ...)`); else, with the loser's capital in the list, their orders are
   cleared (`unit_set_state(0)`) and they move to the capital
   (`unit_move`), but ships (unit class 1) whose capital's largest adjacent
   sea is none or of 20 tiles or fewer (`city_largest_adjacent_sea`, the
   landmasses' +0x24) go a step towards the sea near the city instead
   (`map_sea_direction(x, y, loser, &direction, 0)`, `neighbor_offset`,
   `map_wrap_x`, `map_wrap_y`, on the map); those still on the tile
   despawn (`unit_despawn(loser, 0, ...)`).
7. A network game sends the city (`mp_send_city(id, 0)`). A taker of no
   other city gets it as its capital, with the palace
   (`player_set_capital`, the first improvement of BLDG flag bit 0 added).
   Both players' automatic improvements are recomputed.
8. Its fields anew: food 0, shields 0 or the cost of an order that costs
   nothing, grace from the culture flip 1 by force and 10 otherwise
   (`city_set_flip_grace`); by force, unless both players are persons,
   `draft_unhappy_turns` and `rush_unhappy_turns` halved (rounded to 0);
   `status` bits 0 to 4 cleared, `propaganda_unhappy` 0, the CTPG back, and
   its animation off the map (`release_animation(0)`).
9. Its governor: a person's in a network game is left to the network
   (`mp_send_city_owner(id, screen player)`, for the taker on the screen),
   others get the default settings (`city_set_default_governor`). Its
   culture: with the GAME section's rule that a city keeps its culture
   (`game_setup_retain_culture`, 0x009e856c / 0x009c5d6c) the taker's is
   the loser's (at least 0), else its income is recomputed
   (`city_recompute_culture_income`); then `city_recompute_cultural_level(1,
   0, 0)`, and for a government that forces resettlement (GOVT +0x28)
   `city_force_resettlement`.
10. Its citizens (`capture_citizens`), yields and happiness, both players'
    maintenance, the city's `method_38(0)` and `method_58(0)`, and the
    replay (`replay_add(4, taker, x, y, name, 0)`).
11. A defender for a converted city, or for one that changed hands between
    two AIs without force (the city's `method_20(0, 1)`'s type,
    `player_spawn_unit(type, x, y, -1, -1, 0, 0, -1)`), and the city on the
    screen for the taker by force outside a network game
    (`city_zoom_to(0)`).
12. The map view refreshes the city's tiles (`map_view_refresh(x, y,
    unknown_5c)`, and the redraw's byte): the original looks for a tile of
    its 21 that the screen player has explored first, but leaves the loop
    with its index as the test, which is not 0 past the last tile, so the
    refresh always comes. The loser's end as in the capture (`out` a whole
    0 or 1), and each player in the game's landmasses
    (`player_recompute_landmasses(1)`).

**The citizens under the new owner** (`capture_citizens`): each of the city's
citizens is the taker's (`set_owner`); by force and not `converted`, each
draws whether it resists (`citizen_update_resistance(1)`, 0x004b2e20 /
0x004abe90, which sets its resistance); otherwise those of the loser's race
take the taker's (`race` the `owner_race`, `race_turn` the turn,
`owner_race` and `owner_turn` -1). The city's owner on the screen hears of
those who resist (`RESISTERS`, the count and the owner's leader's title).

**A citizen under a player** (`set_owner`): a citizen of another race has
the player's in `owner_race` and the turn in `owner_turn`; one of the
player's race stops resisting (`set_resisting(0)`) and has -1 in both.
**Its resistance** (`set_resisting`): nothing where its `status` is the
flag already, or its city (`city_id`) is not in the list; else the status
is the flag and the city's `method_38(0)`. A resister stops working: a
specialist (a `worker_type` other than the scenario's default citizen) is
put back (`city_reset_specialists(1, index)`), a worker leaves its tile
(`city_stop_working_tile(tile)`, its byte at 0x21), `method_38(0)` again,
and its mood is 3. One that stops resisting is content (1), or 4 for a
specialist; the city's owner on the screen, once no citizen of the city
resists (`city_resisting_citizens(-1)` 0), gets `RESISTANCEENDS` on the
main screen's map (`main_screen_map_message(x, y, text, 1)`).

**The animation** (`release_animation`): a city with an animation
(`animation_id`, 0xa4) lets it go (`unit_animation_release` of the map's
animations, the city's animation at 0x3bc) and clears the id, but not
for `force` 0 and kind 0xb with the CTPG's byte at 0x28 set **[guess: a
city's own animation that the change of owner keeps]**.

The functions keep no frame bytes (`kept.json`), and keep the locals whose
addresses the original passes on where its frames have them: the
capture's city order type and id, the change of owner's CTPG, sea
direction and neighbor_offset's offsets, and the new capital's offsets.

The `overrides` suite's tests make the founding's world with what the
taking reads (`unit_move.py`'s `capture-` kinds): a city of it, its loser
and its taker (the barbarians or a player), the players' ids, races,
governments, treasuries, city counts, capitals, custom names, relations,
scores, spaceships, cities by landmass and AI's choices, the human and
screen players by the kind of capture (a raid, a person's capture, an AI's
of the screen player's city or of another's), the game's flags and counts,
the rules the capture reads, the buildings' names and culture, the
civilizations' adjective and noun, the city's level, size, shields,
culture, animation and citizens, and the loser's units on the city's tile.
The tester keeps the players' array with the 0x160c bytes after it (the
change of owner's loop over the players' `unknown_1608` ends at a 33rd's).
A city's new order, a raid's sound, the order's query, its specialists put
back, the resettlement, the zoom, the CTPG's constructor, a citizen's draw
of resistance, the landmasses' recomputation and the network's forgetting
are stubbed; the stub of `city_count_citizens_of_race` gives mostly 0 or 1,
the counts the capture tells apart. With markers on each branch, a run of
the tests (Steam, the default 48 states) reached every one of them: each
raid's outcome, the conversions accepted, refused (by a person and by an
AI) and left to the network, the cities destroyed, razed by a person and
by an AI and kept, the capital lost, the units sent home and to the sea,
and the citizens' resistance begun and ended.

## The culture flip

`cities::culture_flip` (`city_culture_flip`, Steam 0x004b9850 / GOG
0x004b28d0, thiscall on the city, no arguments, a bool in al) is the test of
whether a city's people go over to another player by their culture; its one
caller is the city's turn (0x004c5f60 / GOG 0x004be970), once for each city
each turn. Read from both releases' disassembly, which is the same code but
for the frame (0x24 bytes of locals in Steam, 0x28 in GOG, whose
neighbor_offset locals are 4 bytes lower) and GOG's test of the game's flag
(`test ah, ah; jns` for Steam's `test ah, 0x80; je`). The steps, with
Steam's addresses:

1. **Grace** (0x004b985b): where `flip_grace` is above 0 it takes 1 off and
   returns 0, testing nothing.
2. **The rule** (0x004b9870): nothing without `Game::flags` bit 15 (0x8000,
   `Game::cultural_conversions`, the GAME section's "Allow Cultural
   Conversions" **[community]**), nor for the owner's capital (the owner's
   `capital`, read through `players_capital` indexed by the owner, equal to
   the city's id). The owner's capital city is found once (the city list's
   look-up inlined, none for -1 or a free slot).
3. **Each other player** p from 1 to 31 (0x004b98e6; the barbarians, 0,
   never), whose bit (by its `id`) is in `Game::player_bits` and which is
   not the city's owner (`owner` read again each time, as a refused offer
   leaves it):
   - **its claim** (0x004b990e to 0x004b9a62): the city's citizens of p's
     `race` (each citizen by `id_list_object` over 0 to the citizens'
     `last`, `city_count_citizens_of_race` inlined), those of them whose
     `status` byte is set (the resisters, 0x004bb2a0 inlined with race -1
     meaning any), and of the tiles 1 to 20 around it (`neighbor_offset`,
     `map_wrap_x`, `map_wrap_y`, `map_in_bounds`, `map_tile`), those whose
     territory (the tile's slot 0x98, `get_territory`) is p, less 2 and at
     least 0. The sum is at most 10; 0 or less ends p's test.
   - **its multipliers** (0x004b9a68 to 0x004b9ae1): twice that with status
     bit 0 (`City::civil_disorder`: 0x004c5600 / GOG 0x004bdff0 sets it
     with CIVIL_DISORDER and clears it with CIVIL_DISORDER_OVER; C3X's
     CSF_Civil_Disorder), twice again where the city's `culture[p]` is above
     its `culture[owner]`; then with p's culture total (`culture.total`,
     player+0x183c) plus 1 above 4 times the owner's (`players_culture`'s
     `total` indexed by the owner) plus 1, times 4, else times p's over the
     owner's (an `idiv`: a divide error where the owner's total is -1);
     halved (toward 0) with status bit 1 (`City::celebrating`: 0x004c5a40 /
     GOG 0x004be440 sets it with WELOVEKING and clears it with
     WELOVEKINGOVER). The status is read once, before the first.
   - **the garrison** (0x004b9ae5 to 0x004b9b83): less
     `count_units_at(x, y, 4, -1, 0, -1)` times the owner's difficulty's
     `quelled_citizens` (DIFF+0x78, the difficulty through
     `players_difficulty`). Both releases count the units twice, once to
     test the difference's sign (`js`) and once to take it; 0 or less ends
     p's test.
   - **the draw's limit** (0x004b9b89 to 0x004b9cc7): 2000, or where both
     the owner's capital and p's (`capital`, through p's address) are
     cities, 2000 times the city's distance from p's capital over its
     distance from the owner's (an `idiv`), 500 to 8000. A distance is the
     larger of `|map_distance_x(city x, capital x)|` and
     `|map_distance_y(city y, capital y)|` less ((their sum / 2 - the
     smaller) + 1) / 2, the divisions toward 0; p's capital's first.
   - **the loss of a capital** (0x004b9ccc): where
     `player_capital_loss_turns(owner, p)` is not 0, the claim is `fild`ed,
     multiplied by the float 1.4 (`float_1_4`) and truncated by `_ftol`.
   - **the draw** (0x004b9d13): `random_int(game random, limit)`, its low
     word, against the claim; below it, `Leader_capture_city(p, city, 0, 1,
     1)` (`players::capture_city`: no unit, `involuntary`, `converted`), and
     where the city is then p's the test returns 1. Otherwise (the draw
     lost, or the offer refused by a person or by the AI's slot 0x14) the
     next player is tested.
4. Past player 31 it returns 0.

**`player_capital_loss_turns(other)`** (Steam 0x00564e10 / GOG 0x00558f50,
thiscall, `ret 4`) gives 0 where `other` is the player itself (its `id`),
else its `capital_loss_turns` (player+0x15c8). The change of owner of a
player's capital sets that to 1, and `player_update_cities_and_units`
(0x0056c120 / GOG 0x00560050) takes 1 off it where it is above 0 after its
cities' turns (`docs/re/players.md`), so that the flips are 1.4 times as
likely in the cities of a player during its first turn after it lost its
capital. The flip is its only caller.

So the draws of `random_int` are one for each player whose claim is left
after the garrison, in player order, until one wins and its offer is taken.

**The sessions.** With markers on each branch of the hand-written test,
the golden master's sessions on Steam's `build` reached:

| Branch | Sessions |
|---|---|
| grace counted down | every session (battles 135 times, fate 133, wonders 87) |
| the owner's capital | every session that tests a city (battles' one call) |
| a player's claim 0 or less | benchmark, defeat, government and the other sessions of the benchmark's save |
| a claim capped at 10 | defeat, doomstacked, fate, rebuff, wonders and others |
| the garrison's difference negative (`js`), and 0 (`jle`) | defeat, doomstacked, government, skirmish and others |
| both capitals: the limit by the distances; at 500 and at 8000 | every session that draws; 500 in defeat, fate, rebuff and wonders; 8000 once in benchmark |
| the draw lost | benchmark, defeat, fate, government, rebuff, wonders and others |
| the draw won and the city taken: the return of 1 | fate (Veii, Antium), rebuff (Veii), wonders (Veii, Brundisium) |
| the draw won and the offer refused, the next player tested | fate (Caesaraugusta, by the AI), rebuff (Antium, by the player) |

Not reached: a game without cultural conversions (every session's has the
rule), a limit of 2000 for want of a capital (every claim that came to a
draw had both), the factor of a lost capital (no flip was tested in an
owner's first turn after it lost its capital), and a player of race -1. The
`overrides` suite's tests reach those.

**The tests.** The `overrides` suite's `flip-city` kind
(`tools/recomp/tests/unit_move.py`) is a capture's world with what the
flip reads beyond it: the game's flag of cultural conversions (off in an
edge case), the city's grace (above 0 in an edge case), its status bits,
culture by player and citizens of the players' races, the players'
capitals (the city itself, the owner's, in an edge case), difficulties,
culture totals (now and then -1, whose divide error both sides trap) and
turns of a lost capital, the DIFF records' `quelled_citizens`, the tiles'
territory, and now and then a player of race -1; and, in two of five of the
other states, the strongest claims, so that the factor of a lost capital
shows in the draws (without it, 5 of 512 states fail). `count_units_at`
and `player_capture_city` are stubs, so the city never changes hands
there, and the return of 1 is reached only in the game.

## Razing and losses

A city goes (`City_raze`) when its taker razes it or destroys it
(`Leader_capture_city`, "Taking a city", and the raze of a captured city,
0x0056f620), in its owner's end (`docs/re/players.md`, "A player's end"),
when it starves at size 1 (0x004b8fb0, `STARVE`), when it builds a unit of
its last citizens (`cities::spawn_unit_if_done`, "Production and growth"),
in a volcano's eruption (0x004fd330) and at 0x004f3710 and 0x00574080. It
loses citizens (`City_remove_population`) to the barbarians' raid and a
capture, a bombardment (`docs/re/combat.md`), a unit's population cost, its
turn and the rest of its 13 callers. Five functions, hand-written at
`native` in both releases (`civ3/game/city_raze.cpp`), and the trade
network's of the city gone:

| Function | Steam | GOG | `ret` | What |
|---|---|---|---|---|
| `cities::raze(player, ending)` (`city_raze`, C3X's `City_raze`) | 0x004b5c80 | 0x004aecc0 | 8 | the city razed by `player`; `ending` in its owner's end |
| `cities::despawn_sea_and_air_units(player)` (`city_despawn_sea_and_air_units`) | 0x004c4390 | 0x004bcd20 | 4 | its ships and aircraft gone with it |
| `trade_net::remove_city(city, player)` (`trade_net_remove_city`, on `trade_net`) | 0x0058b120 | 0x0057e3d0 | 8 | the players' connections without it |
| `cities::remove_population(count, race, count_nationals)` (`city_remove_population`, C3X's `City_remove_population`) | 0x004c18a0 | 0x004ba230 | 0xc | citizens taken; the number taken (eax) |
| `cities::sell_improvement(building, set_status)` (`city_sell_improvement`, C3X's `City_sell_improvement`) | 0x004ba3a0 | 0x004b3400 | 8 | a building sold |

All are thiscall, of the city but the trade network's. The flags are
bytes, but `set_status`, whose whole dword is also read (below). GOG's
partners of 0x004c4390 and of the player's end, which `recomp.match` gave
at a low similarity, are its `City_raze`'s calls: 0x004bcd20 at 0x004aedd3
where Steam's calls 0x004c4390 at 0x004b5db1, and 0x00568950 at 0x004af4b6
where Steam's calls 0x00574d60 at 0x004b6478, with the same code (the
same calls, constants and branches). The releases' code is the same but
for the order of a few reads and where the frames keep their flags.

**The razing** (`raze`). It keeps the city's level (`unknown_5c`), id,
place, landmass and owner, asks its tile's `has_railroad(0)` and
`has_road(0)` (whose results it drops), keeps its draft, rush and
propaganda unhappiness, and takes all its citizens
(`remove_population(size, -1, 0)`). Then:

1. Its order no longer counts: an improvement's in the owner's
   `players_improvements_ordered`, a unit's in `players_units_ordered`
   (words, by record), with `player_remove_unit_strategies(type, 1)`.
2. Its ships and aircraft (`despawn_sea_and_air_units(player)`): each unit
   on its tile of `unit_class` 1 or 2 despawns (`unit_despawn(player, 0,
   ...)`), in a network game through the network's `mp_despawn(id,
   player, 0, 0, 0, 0)`.
3. The players in the game (from player 1) clear its id in their
   `unknown_1608` and `unknown_160c` of its landmass, and the units whose
   AI's city it is (+0x1c8) have none (-1).
4. The owner's capital: its spaceship lost to `player`
   (`players::lose_spaceship`) and a new capital (`players::choose_capital`),
   "The capital and the spaceship" in `docs/re/players.md`. Each of its
   improvements removed (`city_add_or_remove_improvement(b, 0, 0)`), and its
   tile's city cleared (`set_city(-1)`, slot 0xe4).
5. Its area: each of the 21 tiles around it on the map (`neighbor_offset`,
   `map_wrap_x`, `map_wrap_y`) loses the area's feature bit
   (`clear_flags(2, 0x20000, -1, -1)`) where none of the 21 tiles around
   that tile has a city (`tile_has_city`), and `city_area` (+0x6c) where it
   is the city's.
6. The counts: the owner's city count (`players_city_count`) and cities on
   the landmass, the game's `city_count` and `per_continent` of the landmass
   one less; its tile's `set_unknown_24(1)`; its slot of the city list
   freed (`deferred_delete`, the free list); the trade network without it
   (`trade_net::remove_city(id, owner)`: for each player in the game, and
   the owner, that is not at war with the owner,
   `Trade_Net_recompute_city_connections(player, 1, 0, id)` on the game's
   `trade_net`, then `trade_net_recompute_resources(0)` on the network it
   is called on).
7. Its tile loses the road (`clear_flags(0, 1, x, y)`) where the owner
   lacks worker job 3's tech, and the railroad (`clear_flags(0, 2, x, y)`)
   where it lacks job 4's (`player_has_tech`).
8. The borders (`territory_recompute_borders`), the map view
   (`map_view_refresh(x, y, level + 1)`) and the replay (`replay_add(kind,
   owner, x, y, name, 0)`, kind 3 where its tile is in the owner's
   territory, else 2).
9. Every city's area marked again: each tile on the map of the 21 around
   each city in the list gets the feature bit (`set_flags(2, 0x20000, -1,
   -1)`).
10. Razed by its owner (`player` the owner: starvation, a unit of its last
    citizens, a volcano), the nearest of the owner's cities
    (`find_nearest_city(x, y, owner, -1, -1, -1, 0)`) takes its draft, rush
    and propaganda unhappiness.
11. Its tile loses every overlay a city keeps (`clear_flags(0, 0x1000001f,
    x, y)`) and is asked `has_railroad(0)` and `has_road(0)` again; unless
    `ending`, its owner's end is checked (`players::check_elimination(landmass,
    player, 0)`); every player in the game recomputes its landmasses
    (`player_recompute_landmasses(1)`).
12. The map is redrawn (`map_redraw`) where the screen player has explored
    one of the 21 tiles around it (wrapped as the map wraps, inlined), and
    always in an end.

**The citizens taken** (`remove_population(count, race, count_nationals)`):
nothing for a count of 0 or less (0). Else `count` times: from a citizen
drawn at random (`random_int(last + 1)` of the game's generator, its low
word), the first of the citizens' list in turn (modulo `last + 1`) of the
race, or of any for -1; where there is none, nothing that time. With
`count_nationals`, the player of its race (`race_player` of its RACE
record), where it is not the city's owner, counts one more in its 17th
relation with the owner (`players_relations_17`, **[guess: its nationals
lost]**). Its worked tile (its byte at 0x21, a `neighbor_offset` index), on
the map (`map_in_bounds`), leaves the city's area (`city_area` -1) and the
city's yields (`city_add_or_remove_tile_yield(tile, 0)`). It leaves the
list (`deferred_delete`, the free list), and the city's size goes down by
one (not below 0), and its `specialists` (population +0x1c, the citizens
whose `worker_type` is not the scenario's default citizen: 0x004b2e00 /
0x004abe70, inlined) for a specialist. One that resisted (`status`), where
none resists any more in a city of the screen player's, ends the resistance
with `RESISTANCEENDS` on the main screen's map. Where the city's level
changes (the RULE's `scenario_city_level_max_size`, inlined), its stored
food is at most `Leader_get_food_cost_factor(0)` (0x00572460 / 0x005660e0)
times its new level (`city_size_level`) plus one, with an improvement of
BLDG flag bit 9 (`doubles_city_growth` **[likely: a granary]**) that is not
obsolete (`city_has_improvement(b, 1)`, `city_improvement_obsolete`), else
0. Its tiles' yields anew: its own tile's (`city_tile_yield_at` of the
three kinds), then each of the 20 around it in its area
(`city_tile_in_area`, `city_add_or_remove_tile_yield(t, 1)`), its food
eaten, production, commerce and happiness recomputed and its
`method_38(1)`. The number taken.

**A building sold** (`sell_improvement(building, set_status)`): the owner
gets its cost (`player_improvement_cost(b, 0)`) over the RULE's shield
cost in gold (`scenario_shield_cost_in_gold`, `idiv`), the treasury set as
the treasury's setter sets it. Where the city's order is not an
improvement other than a plain one (`player_improvement_is_plain`, asked of
the order as the city holds it, then of `city_get_order`'s, whose locals
stay at the original's -4 and -8) and the owner knows a tech of flag 0x40
(`player_knows_tech_with_flags`) **[guess: which tech]**, a quarter of its
cost (rounded to 0), where above 0, goes into the production: with
`set_status`'s byte, status bit 4 (0x10), and the shields are the stored
ones plus that, at most the order's cost (`city_order_cost` inlined: 0 for
none, `player_improvement_cost` or `player_unit_cost`, and for a type of no
known kind the whole dword of `set_status`, the local the original leaves
unset there being that argument's slot). Then the building goes
(`city_add_or_remove_improvement(b, 0, 0)`).

The functions keep no frame bytes (`kept.json`), and keep the locals whose
addresses the original passes on where Steam's frames have them (GOG's are elsewhere):
`neighbor_offset`'s offsets in the razing (-0x28 and -0x24, and -0x10 and
-0x14 for the other cities') and the citizens' loss (-0x14 and -0x10, and
-8 and -4), and the sale's order type and id.

In the golden master's sessions (markers on each block of the hand-written
functions in Steam's build, #188): cities are razed in battles, borders,
fate, rebuff, regicide (14, those of the player's end) and wonders; a
city's order of a unit (most) and of an improvement (regicide), the
players' cities by landmass and the units' cities cleared, a capital razed
(fate, rebuff, regicide, wonders), a city razed by its owner, whose
unhappiness the nearest city takes (borders, fate, rebuff), and the
owner's end checked unless in an end. Every session with cities loses
citizens; the count of nationals, the worked tiles and specialists, the
level's change with and without a granary are reached, a resister's end of
resistance (`RESISTANCEENDS`) is not. A building is sold in fate and rebuff
(also into production, with the status bit) and victory. The ships and
aircraft of a razed city and the trade network's recomputation run with
each razing; none of the sessions is a network game.

The `overrides` suite's tests of the razing and the ships' despawn make
the taking of cities' world (`unit_move.py`'s `capture-` kinds), with what
the razing reads beyond it: the city's order and the owners' counts of
orders, and the nearest city, which the stub of `find_nearest_city` gives
from the world (`city_turn.NEAREST_CITY`) or none, as its result's bit 0
says. The citizens' loss and the sale take a city's turn's world
(`turn-city`), with the RULE's shield cost in gold and a few TECH records'
flags (whose count the world then is), and the screen player among the
cities' owners. The trade network's is tested on a trade network
(`trade-net`). With markers on each block, a run of the tests (Steam, the
default 48 states) reached every branch but a resister's end of
resistance in the citizens' loss.

## The workers

`civ3/game/ai_workers.cpp` (`native`, #215); Steam's addresses, then GOG's.

**A worker's job** (slot 0x3c, `City_instruct_worker`, `ret 0x10`, `(x, y,
exact, unit)`): 0 on water, a city, a tile outside the city's area
(`map_neighbor_index(city, x, y, 21)`) or another's territory. Else, by
the unit's type's worker actions (PRTO `actions[2]`; all for no unit), as
the unit's state (the job plus 2): for an AI with action 14, where neither
the city's nor the tile's radar cover nor a building is there, an airfield
[guess] (job 10, 0xc); with action 10, a tile with pollution or craters
cleaned (job 8, 0xa); a change of terrain (TERR `worker_job`) that pays
(0x0042d720, by `exact`), with action 7 for terrain 7, 8 for 8 and 9, and
only for no unit else; a road (job 3, action 2) or railroad (4, action 3);
then irrigation (1, action 6) or a mine (0, action 5): without `exact`
none on a tile irrigated or mined; where it may irrigate or has irrigation and may mine or has
a mine, by 0x0042d390 (irrigation where it pays, nothing where the tile
has what pays); else a draw of `random_int(3)`: irrigation on an odd draw
or where it cannot mine, else a mine.

**A worker's tile** (slot 0x40, `ret 8`, `(unit, exact)`): over the 20
tiles around the city, not where more than one other worker of the owner
works or is bound (0x0044c140, the unit's own tile and go-to apart) or an
enemy is near (`player_find_enemy_near(..., 0x31, 0)`): a tile whose job
(slot 0x3c) cleans pollution at once; else the best by
`map_food_yield_at` × 4.0 × 1.4 (with irrigation where it pays),
`map_shield_yield_at` × 4.0 × 1.1 (with a mine where it does not and the
tile has a mining bonus) and `map_commerce_yield_at` × 1.0, on the x87
and truncated each, from, for an airfield, the terrain's defence plus
1000 (and the river's) over the owner's radar towers within 80 tiles;
twice that for irrigation where the city has no fresh water and the tile
has, or the owner knows a tech of flag 2. The first of the best, 1 to 20,
or 0.

**Irrigation's worth** (0x0042d390, `ret 0x10`, `(x, y, kind, exact)`,
`kind` unread): the tile's irrigation and mining bonuses times 4.0 (none
for irrigation where the owner may not irrigate it); irrigation where it
is the larger; where they are equal, not on a mine, yes on irrigation;
then by the tile's food and shields (the base's, the resource's, a plains'
pine forest): not where the government has a tile penalty and the food
would cross 2 but the shields are already above 2 or would not reach it;
yes below the food a citizen eats, no above it; at it yes with more than 1
shield or on an odd row, else unless 3 or more of its 4 diagonal
neighbours (0x0068d600, 0x0068d610) would irrigate too (asked again,
after a change of terrain that pays). **A change of terrain's worth**
(0x0042d720, `ret 0x14`, `(x, y, kind, to, exact)`): the yields after it
(the new terrain's food, shields, commerce, road bonus, best of
irrigation and mining, and a plains' pine forest) against the tile's now;
with `exact` more, or equal with more food and irrigation, else twice as
much.

## The production choice

`civ3/game/ai_production.cpp` and `civ3/game/ai_city_turn.cpp` (`native`,
#216); Steam's addresses, then GOG's.

**The choice** (C3X's `City_ai_choose_production`, 0x0042e430 /
0x0042c8a0, `ret 4`, `(order*)`): what an AI city should build, into the
order: the improvement or unit type of the highest worth, the last of
equal ones; the order's type stays 0 where it can build nothing, and its
id then is the caller's. It counts first:

- the city's landmass and largest adjacent sea (0x004b5260); the owner's
  government, contacts, wars, income, spare unit support, research turns,
  the best worker tile (slot 0x40 for no unit), the best defender
  (slot 0x20(0, 0)), the defenders the city lacks of its kind
  (0x0042d8c0), its want of defenders (slot 0x5c), twice the optimal
  number of cities, a site on the landmass (0x0044bc60), whether the
  owner's city for messages there is this one (0x0050b3e0), an enemy near
  (`player_find_enemy_near(..., 0x31, 0)`), a unit type of strategy 8 it
  can build, and slot 0x68's ask (a count and two bytes it writes);
- the enemies' bombers in range (0x0044bd40), the owner's units of
  strategies 13, 10 and 11 on the landmass and sea (0x0044bf00), the
  rival people's navies (0x0044c060), the owner's units in state 0x1a on
  the landmass (0x0044c490), the rivals with cities on it (0x0050b130),
  the foreign cities on the sea (0x0050b190) and the owner's colonies,
  airbases and radar towers on the landmass (0x0050b200, 0x0050b2a0,
  0x0050b340); 0x0050b0c0's capital landmass it computes and drops;
- the owner's armies (actions[1] 0x10004000, 0x10008000), its best
  improvement of flag 0x2000 (production, then maintenance, pollution),
  the foreign tiles of the city's 20, the land of its landmass among the
  25 to 80 around it, its water tiles;
- the owner's units and the unit orders of its cities, by each of the 20
  AI strategies (PRTO `ai_strategies`): at the city, on its landmass, on
  its sea and anywhere; units of strategies 1, 2 and 7 out of cities, and
  what each city lacks of them (its order, less its slot 0x5c, 0x60 or
  0x64, plus those at it); the spare capacity of strategy 4; the nearest
  city; the cities on the landmass that trade by water or build
  improvement flag 0x100000; the best attack, defence and bombard of what
  it can build, in three groups (strategies 0 to 2; 8, 10, 11 and 17; 6,
  7 and 9).

From these it wants a number of units of each strategy (0x0042f95b to
0x00430e95), clamped to the larger of the first two wants where that is
above 1 (but for strategies 10, 12 and 13); where neither is 1 or more, a draw of `random_int(2)` wants one
of either. Where the original takes the larger of two values it computes
the one it keeps again, calls included.

An improvement's worth (0x00430ebf to 0x00432a87; skipped where the
governor forbids wonders or small wonders, a wonder's government or tech
does not let it work, or the owner can research what makes it obsolete)
adds the effects of its flags, wonder flags and small wonder flags (of the
improvement it gains in every city or on the continent where it does),
its defences, culture, production, and happiness against unhappiness
(with two draws of `random_int(9)` where they are worth anything); a
person's improvements' counts; it is multiplied by the cities it reaches,
lessened by the turns its cost takes, raised by flavours of the owner's
traits, and 0 where the city lacks defenders or food or the governor
forbids it (`INT32_MIN`). A unit's produced by the improvement counts by
`unit_value` (0x0042dbb0). A unit type's worth (0x00432ac0 to
0x00435730) sums, for each strategy of the type with a want, its
strengths against the best of its group, its moves, abilities and army
actions times the want, by the original's weights (constant tables at
0x006a1808 to 0x006a199c, the same values in both releases); then two
draws of `random_int(9)`, the turns its cost takes, the defender it lacks,
settlers and armies, population, money, the governor's wishes and slot
0x68's ask (× 4.0).

**Its slot 0x58** (`ai_set_production`, `ret 4`, `(ask)`): clears the
queue and the order, then keeps building its unit where the screen's player
(in a network game, a person with player 0x130c) builds on with preference
0x20000 and the governor lets it; else, where `ask` and no defender of
filter 6 is there (or one is, in a young city of a small peaceful empire)
and the governor does not forbid units, the cheapest defender
(0x0042da80); else the choice's.

**Its slot 0x18** (`ai_manage`): where an enemy holds a tile of its
landmass near it (80 tiles, 48 where it has a defender), it drafts while it
lacks defenders, builds its best defender (or attacker where its landmass
has few) unless it has twice its cost in shields and a defender, rushes the
order as the government's hurrying and the unrest it left allow, and lets
its units of strategies 19, 1 and 0 upgrade (unit slot 0x44). Then it
rushes a unit slot 0x68 asks for, builds what its unit order upgrades to,
and rushes an order that pays (0x004bd0a0 by a reason: 0 to 8).

**Its slot 0x14** (`sell_replaced`): sells the improvements of flag 0x2000
it has itself (0x004ba210) that do no better than the best it has from
elsewhere. **Slot 0x5c** (`defenders_wanted`): 2 to 4 by the city's level,
one more per working wonder, half as many again in a capital of three
cities, the foreign tiles of its area, and doubled or more by the game's
rules (flags 0x400 to 0x24000) with units of filters 0x12 and 0x13.
**Slot 0x50** (`build_costliest`): the costliest it can build. **Slots
0x1c, 0x20, 0x24**: the cheapest of the best attackers, defenders and
ships of strategy 8.

GOG's slots 0x58, 0x5c and 0x50 keep fewer registers at places; their
calls go where GOG's do. Steam's choice and GOG's slot 0x18 hold 0x00434942,
the scenario's extension "BIC\0" read as a code address, and GOG's slot
0x20 0x00434e41, a data word: both are `stray`.

## Hand-written

`civ3/game/city.cpp` has the base's constructor and the city's, and the
record's write, read and size, at `readable`; `civ3/game/city_queries.cpp`
the queries above and the bitmaps' bits, and `civ3/game/city_yields.cpp`
the yields, corruption and happiness and the player's optimal number of
cities, `city_pollution.cpp` and `city_culture.cpp` the pollution and
culture, `city_production.cpp` the production and growth,
`city_founding.cpp` the founding ("Founding a city"),
`city_capture.cpp` the taking of cities ("Taking a city"), `city_flip.cpp`
the culture flip ("The culture flip"), `city_raze.cpp` the razing and
losses ("Razing and losses"), `ai_workers.cpp` the workers ("The workers")
and `ai_production.cpp` and `ai_city_turn.cpp` the AI's production choice
and turn ("The production choice"), at `native` (the
tile's methods that recompute a city are in
`civ3/game/tile_methods.cpp`). The citizens' constructor is
inlined in the read, and their record functions and the parts' are DataIO's
or not hand-written yet. The functions keep no frame bytes (`kept.json`
lists none for them), and keep the locals whose addresses the original
passes on where they are in its frame: the timers' local in the
write, read and size (`set_block` leaves its address in the city's DataIO
until block 15 replaces it), the vector's zero, and the read's DATE. The
constructor reads its frame's uninitialised byte for the vector's allocator
as the original does.

The `overrides` suite's tests make cities whose parts and citizens have
callbacks for their record methods (`tools/recomp/tests/cities.py`), and the
records the read reads, for every version and format, the citizens in each
order the list's insertion handles, and a failure at each record. The parts'
read copies its record into the part's block, so that the population's size
that the read goes by and the improvements' bits that it copies are the
record's. The animation's constructor and set-up and the deferred deletion
are stubbed.

The city's turn's tests make the cities' worlds of the queries larger
(`tools/recomp/tests/city_turn.py`): the GOVT, DIFF, WSIZ, RACE, CTZN and
GOOD records it reads, the RULE's values it divides by (0 in some edge
states, where the original traps), the players' rates, city counts,
building counts and small wonders, each city's tiles' yields, causes of
unhappiness, founding date and citizens, and the tiles' areas. The map's
yields, the tourism, wealth, the moods' changes and the war's effects are
stubs, whose calls the call log has; the tile's methods' tests stub the
recomputation.

The production choice's tests run in the moves' worlds
(`tools/recomp/tests/unit_move.py`), whose cities' vtables have guests for
the AI's slots (those that give a unit type return -1 or one of the
world's first three), and whose found world has the players' arrays by
landmass and by improvement and unit type and the map's continents. A
unit's defence strength, a player's research turns and a city's draft and
rush are stubs. Most states of the choice, its slot 0x58 and slot 0x18
still fault in the original's copied callees (their reasons are in
`TRAP_SHARE_REASONS`); the shadow check covers them in the golden master's
sessions.

## Open questions

- What the fields marked unknown or **[guess]** are, `improvements_too`
  against `improvements`, and what CTPG is.
- The names of the AI's slots, from their virtual call sites.
- The animation (also the units'): its fields and its class.
- The citizens' fields.
- What the third argument of `can_build_unit` is, which it passes on to the
  owner's; what the status bit 4 that the strict rules of
  `can_build_improvement` test means; what a tile's `radar_cover`, whose bit
  of a player adds 25 to the defence bonus there, is; whether the citizens
  whose status byte is set are those that resist; what the GOOD entries of
  a player's `unknown_1614` that the functions `has_resource` calls read are.
- What the founding's guesses are: the features' bit 0x20000 of a city's
  area, the unit's bytes at 0x38d and 0x400, the map's byte at 0x210 (the
  replay's kind 0 of a new city), the modes 0x25c00 that give the AI a
  defender, 0x004c2150 (`city_reset_specialists`) and the map view's
  refresh.
