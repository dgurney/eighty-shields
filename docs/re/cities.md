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
| the new-city set-up (id, x, y, owner, ?, name, ...; thiscall, `ret 0x1c`) | 0x004b5280 | 0x004ae2a0 |
| a player's create-city (`new 0x544`, the city's constructor inlined, the set-up, the list) | 0x00572730 | 0x005663c0 |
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

Putting an object at an id is inlined (`serialize_game_data`, create-city,
the CITY read's citizens): without slots, `reset(100)` (0x004d0e40 /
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

"New city" is what the new-city set-up (0x004b5280) writes; the
constructor's are above. Values are the benchmark's (Steam and GOG alike).

| Field | Offset | Type | What |
|---|---|---|---|
| `io` | 0x000 | DataIO | "CITY"; `last_error` is stale (0x1000 in city 0) |
| `item_vtable` | 0x01c | ptr | the list-item base's: 0x00686170, then 0x006860bc, then 0x0068ad58 |
| `id` | 0x020 | int32 | its slot in the city list; the set-up's first argument |
| `x`, `y` | 0x024, 0x026 | int16 | `movsx` where the animation is set up (0x004c80df); the tile index is `x / 2 + y * (width / 2)` (0x004b3bae); x + y is even in all 280 |
| `owner` | 0x028 | uint8 | a player, zero-extended to index the players at 0x00a75698 (0x20e4 bytes apart); all below 32 |
| `unknown_29` | 0x029 | uint8[3] | saved; nothing of the city's writes it |
| `upkeep` | 0x02c | int32 | the improvements' maintenance: adding one adds 0x004b3dd0's result (0x004b41a5); 0 in a new city |
| `status` | 0x030 | uint32 | 0 in a new city; set_production (0x004b6a70) changes it **[guess: flags]** |
| `governor` | 0x034 | uint32 | getter 0x004c92f0 / 0x004c1d30; 0x00546520 shows bits 0 to 6 as the governor's settings **[likely]** |
| `unknown_38`, `unknown_3c` | 0x038, 0x03c | uint32 | getters 0x004c9310 / 0x004c1d50 and 0x004c9330 / 0x004c1d70, setter of 0x3c 0x004c9320 / 0x004c1d60 |
| `food` | 0x040 | int32 | 0 in a new city; the growth code (0x004b8fb0) adds to it and empties it **[likely: stored]**; 23 in city 0 |
| `shields` | 0x044 | int32 | toward the order: get_order_progress (0x004b3ce0 / 0x004acd40) returns it, at least 0, with `extra_shields` for an improvement |
| `pollution` | 0x048 | int32 | adding an improvement adds the BLDG record's 0xcc (0x004b41ba) **[likely]** |
| `order` | 0x04c | CityOrder | what it builds: `id`, `type` (0 nothing, 1 an improvement, whose cost is 0x00576480's, 2 a unit, 0x005766b0's; get_order_cost 0x004b3d30 / 0x004acd70) |
| `old_founding_year` | 0x054 | int32 | from saved games before minor 4, the read makes the founding date from it (`year_to_turn`, 0x005eef60 / 0x005df710, cdecl) **[likely]**; 0 in the benchmark |
| `unknown_58`, `unknown_5c` | 0x058, 0x05c | int32 | 0x5c is 1 in a new city |
| `unknown_60`, `unknown_68`, `unknown_69`, `unknown_6c`, `unknown_70` | 0x060 to 0x073 | | 0x68 (a byte), 0x6c and 0x70 are 0 in a new city |
| `variants`, `variants_too` | 0x074, 0x08c | int32[6], int32[4] | a new city gets distinct `rand() % 8` in each, the second a copy of the first four (0x004b5c26 on) **[guess: art]** |
| `resources` | 0x09c | uint32 | a bit per GOOD record: has_resource (0x004b4e10 / 0x004ade30) tests it; 0 in a new city |
| `unknown_a0`, `unknown_a1` | 0x0a0, 0x0a1 | uint8, uint8[3] | 0xa0 is 0 in a new city |
| `animation_id` | 0x0a4 | int32 | the last of the first record; after reading it, the read sets the animation up from it if it is not 0: the set-up removes the animation from the map's animations (0x004070a0) if the city has one there and adds it with this id (0x00406f40); 2 in 46 cities, else 0 |
| `buildings` | 0x0a8 | CityBuildings | "BINF": `entries` at 0xc4, `{year, civ, culture}`[count] (the year a DATE's, -4000 for 4000 BC; the civ that built it, -1 for none), and `count` at 0xc8 (83). Adding an improvement fills its entry (0x004b412a) |
| `unknown_cc`, `unknown_d8` | 0x0cc, 0x0d8 | uint8[12], int32 | the second record; 0xd8 is 0 in a new city |
| `citizens` | 0x0dc | IdList | of Citizen, by their `index`: as many as `population.size` in all 280 |
| `unknown_f4` | 0x0f4 | int32[9] | the third record; -1 in a new city; (1, 0x500, 0x280), (2, 0x500, 0x280), (-1, -1, -1) in city 0 |
| `population` | 0x118 | CityPopulation | "POPD": `unknown_1c` at 0x134 (0 to 10), `size` at 0x138, the number of citizens (1 to 12+) |
| `unknown_13c` | 0x13c | int32 | 46 in city 0 **[likely: culture a turn]** |
| `culture` | 0x140 | int32[32] | per player: city 0's owner has 12025 **[likely]**; 0 in a new city |
| `unknown_1c0`, `unknown_1c4` | 0x1c0, 0x1c4 | int32 | 0 in a new city |
| `tile_yields` | 0x1c8 | int32[3] | written by the new city's recomputation (0x004b5777) **[likely: food, shields and commerce of its tiles]** |
| `unknown_1d4` | 0x1d4 | int32 | 0 from the constructor; 0 to 3 in the benchmark |
| `unknown_1d8`, `unknown_1dc` | 0x1d8, 0x1dc | int32 | -1 in a new city |
| `name` | 0x1e0 | char[24] | `lstrcpynA(name, 0x18)` in the set-up, or a name the player's list gives (0x00571f80) |
| `queue_count`, `queue` | 0x1f8, 0x1fc | int32, CityOrder[9] | the production queue: contains (0x004ba160 / 0x004b31e0, `ret 8`) and its pop (0x004b7050) keep the count in 0 to 9 |
| `yields` | 0x244 | int32[12] | recomputed each turn (the commerce's 0x004b7770 writes 0x258 on); city 0's first is 22 at size 11, the food it eats |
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
0x14b, in which `index` (0x138) is its slot in its city's list. Nothing else
of it is known but what the read's inlined constructor sets: 0x20 to 0x22
(bytes), 0x12c, 0x130, 0x13c and 0x140 to 0, 0x128 to 1, and 0x134, 0x138,
0x144 and 0x148 to -1. The citizens' own code (0x004c97d0 / 0x004c2040, the
list's add) is not looked at here.

## The CITY record

Each block is a record of its own, "CITY" for the city's, written by its
DataIO's `set_block` and `write`; the parts write theirs through their
vtables. In order:

| # | What | Bytes | Fields |
|---|---|---|---|
| 1 | `set_block(0x20, 0xa4, 4)` | 0x88 | `id` to `animation_id` |
| 2 | `set_block(0xcc, 0xd8, 4)` | 0x10 | `unknown_cc`, `unknown_d8` |
| 3 | `set_block(0xf4, 0xf4, 0x24)` | 0x24 | `unknown_f4` |
| 4 | `set_block(0x13c, 0x1dc, 4)` | 0xa4 | `unknown_13c` to `unknown_1dc` |
| 5 | `set_block(0x1e0, 0x268, 0xc)` | 0x94 | `name` to `yields` |
| 6 | the population's | 8 | "POPD": `set_block(0x1c, 0x20, 4)`; before major 0x0b two bytes (`unknown_1c`, `size`), read into a local of its read |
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
| 0x14 | 0x004357d0 | 0x00433d40 | | `method_14` | over the improvements of BLDG flag 0x2000 it has only with auto: calls 0x004ba3a0(i, 1) **[guess: replaces obsolete ones]** |
| 0x18 | 0x00435960 | 0x00433ee0 | | `method_18` | a large AI method |
| 0x1c | 0x00436740 | 0x00434c40 | | `best_unit_type` | over the unit types it can build (0x004c7ab0) with PRTO 0x8c bit 0: of the best PRTO 0x60, the cheapest; -1 for none |
| 0x20 | 0x00436840 | 0x00434d50 | 8 | `method_20` | like 0x1c, with two arguments |
| 0x24 | 0x00436a50 | 0x00434f70 | | `method_24` | like 0x1c |
| 0x28 to 0x44 | 0x00436b70 to 0x004382a0 | 0x00435090 to 0x00436830 | 4, 0, 0, 0, 4, 0x10, 8, 4 | `method_28` to `method_44` | AI methods; 0x30 and 0x34 look at the tiles around |
| 0x48 | 0x00438410 | 0x004369a0 | | `supported_units` | the units of the list at 0x00a75680 whose owner is the city's and whose home (unit 0x1c8) is this city **[likely]** |
| 0x4c to 0x5c | 0x00438480 to 0x00438d60 | 0x00436a10 to 0x004371d0 | 0, 0, 0, 4, 0 | `method_4c` to `method_5c` | 0x50 compares costs and calls set_production (0x004b6a70) |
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
(`units::is_visible_to(-1, 1)`) makes it false. The strengths and
is_visible_to save edi where the game's date reads it
(`docs/re/units.md`, "The queries"): it holds the unit list's slots there,
and they and the enemy test are called 0x1c below the entry esp, as is the
stack's walk; neighbor_offset's offsets are locals 0xc and 8 (Steam) or
0x10 and 0xc (GOG) below it.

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
locals 0x10 and 0xc below the entry esp in both releases, and its calls
0x28 (Steam) or 0x2c (GOG) below it.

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
where `player`, 0 to 31, has its bit in the tile's `unknown_d4`. Steam looks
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

## Hand-written

`civ3/game/city.cpp` has the base's constructor and the city's, and the
record's write, read and size, at `readable`; `civ3/game/city_queries.cpp`
the queries above and the bitmaps' bits, at `native`. The citizens' constructor is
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

## Open questions

- What the fields marked unknown or **[guess]** are, `improvements_too`
  against `improvements`, and what CTPG is.
- The names of the AI's slots, from their virtual call sites.
- The animation (also the units'): its fields and its class.
- The citizens' fields.
- What the third argument of `can_build_unit` is, which it passes on to the
  owner's; what the status bit 4 that the strict rules of
  `can_build_improvement` test means; what a tile's `unknown_d4`, whose bit
  of a player adds 25 to the defence bonus there, is; whether the citizens
  whose status byte is set are those that resist; what the GOOD entries of
  a player's `unknown_1614` that the functions `has_resource` calls read are.
