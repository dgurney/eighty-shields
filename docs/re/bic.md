# The scenario (BIC) in Civ3Conquests.exe

A scenario's rules and setup, the data of a `.biq` file (`conquests.biq` for
the standard game), as the loader keeps it in the scenario object, and the
file's header. `civ3/include/civ3/game/scenario.h` declares what this lists.
Addresses are Steam's, then GOG's (`docs/re/gog.md`). **[guess]** marks
inference; everything else is read from the code of both releases, whose
functions that touch these fields use the same displacements, and the
offsets were checked in the running game of both, with the benchmark save
loaded (its scenario is `conquests.biq`'s).

## The object

The game's debug strings call its class "Scenario". There is one, a static
object, constructed in place by a static initialiser, which also registers
its destructor with `atexit`; the map is its member at 0x3e64
(`docs/re/map.md`). It is a DataIO (`docs/re/saves.md`, "Records"), with the
FOURCC "BIC ": a saved game's first record is the scenario's 0x124 to
0x32f, followed by the BIQ data.

| | Steam | GOG |
|---|---|---|
| the scenario | 0x009e5d08 | 0x009c3508 |
| vtable (5 slots), and its base's | 0x00687748, 0x00687760 | 0x0066a63c, 0x0066a654 |
| static initialiser (`__xc_a` slot 0x0069d0d8 / 0x006800cc), destructor thunk | 0x004d0990, 0x004d09b0 | 0x004c8d70, 0x004c8d90 |
| constructor, base constructor, destructor, reset | 0x004d0f20, 0x005a1760, 0x004d1150, 0x005a1910 | 0x004c92d0, 0x00593f40, 0x004c9500, 0x005940f0 |

Its size is 0x24f68 to 0x24f88 bytes, to the next global (0x00a0ac90 /
0x009e8490). The layout declares it to the start of the map (`partial`).

| Field | Offset | Type | What |
|---|---|---|---|
| `io` | 0x000 | DataIO | FOURCC "BIC " |
| `biq_size` | 0x124 | uint32 | the BIQ data's bytes: `ftell` at the end of the file in the loader (3, too large, from 0xfffffffe on), what the writer wrote, and in a saved game the bytes that follow its "BIC " record |
| `path` | 0x128 | char[0x104] | the scenario's path, in the saved game's record |
| `path_changed` | 0x330 | uint8 | reading the record sets it if `path` differs from the one before |
| `load_path` | 0x63f | char[0x104] | the file the loader reads (`lstrcpynA`); `save0.tmp` after a saved game's load |
| `sections_loaded` | 0x848 | uint32[5] | a bit per section as it loads, as in the loader's request mask (below): -1 from the constructor, 0 from the reset |
| `default_citizen` | 0x85c | int32 | the last CTZN record whose first field is set |
| `default_government` | 0x868 | int32 | the last GOVT record whose `is_default` is set, else 0: Despotism, 1, in the benchmark |
| counts | 0x878 to 0x8c4 | int32 | one per section (below), compared signed |
| `transition_government` | 0x8c8 | int32 | the last GOVT record whose `is_transition` is set, else -1: Anarchy, 0 |
| `version` | 0x8cc | 0x2d4 bytes | the VER# record (below) |
| `old_format` | 0xba0 | uint8 | set for a version below 12.03 (`major + minor * 0.01`), or 12 TERR records, which the loader converts to 14; the TILE reader reads it |
| arrays | 0xba4 to 0x3e28 | pointers | one per section (below) |

Not declared: a byte at 0x1c that reading the "BIC " record sets; a char[0x104]
at 0x22c, in the record; at 0x860 and 0x864 dwords that CULT's load sets to
0 and -1; at
0x86c the first LEAD record with 0x08 set, else 0 **[guess: the human
player]**; at 0x870 the TECH records whose era is not -1; at 0x874 the PRTO
records with 0xa0 equal to -1 (a saved game's GAME record of a format
before 0x11 sizes an array by it **[guess: base unit types]**); the GAME
section's object at 0xbc8, the RULE section's at 0x3cdc (vtable
0x0068775c / 0x0066a650), and at 0x3e2c the pointer to the FLAV section's
records, which are nested.

## Sections

Each section has a count and an array, which a resize function (thiscall,
`ret 4`, the count) frees and allocates again with `new(count * size)` and
the records' constructor. The record accessor (0x005a70c0 / 0x00599600,
thiscall `(tag, index, void** out)`, `ret 0xc`) gives the same pairs. A
record holds its fields as in the file. Its reader reads the record's
length, then a field only while enough of it is left, and skips the rest.
Most keep what is left in the record (*Left*: its offset), so it is 0 once
all of it is read; the map sections' (CITY, CLNY, SLOC, UNIT) keep it in
a local, and their records start with a field. The bit is the one in
`sections_loaded` (word, bit).

| Tag | Count | Array | Record | Left | Bit | Resize |
|---|---|---|---|---|---|---|
| BLDG | 0x878 | 0xba4 | 0x110 | 0x00 | 0, 0 | 0x005a91e0 / 0x0059b6a0 |
| CITY | 0x87c | 0xbac | 0x48 | - | 1, 0 | 0x005a92d0 / 0x0059b750 |
| CTZN | 0x880 | 0xba8 | 0x80 | 0x00 | 0, 1 | 0x005a93a0 / 0x0059b820 |
| CLNY | 0x884 | 0xbb0 | 0x14 | - | 1, 1 | 0x005a9490 / 0x0059b8d0 |
| CULT | 0x888 | 0xbb4 | 0x5c | 0x00 | 0, 2 | 0x005a9550 / 0x0059b990 |
| DIFF | 0x88c | 0xbb8 | 0x7c | 0x00 | 0, 3 | 0x005a9620 / 0x0059ba50 |
| ERAS | 0x890 | 0xbbc | 0x10c | 0x00 | 0, 4 | 0x005a96f0 / 0x0059bb20; the count must be 4 |
| ESPN | 0x894 | 0xbc0 | 0xec | 0x00 | 0, 5 | 0x005a97e0 / 0x0059bc10 |
| EXPR | 0x898 | 0xbc4 | 0x2c | 0x00 | 0, 6 | 0x005a98d0 / 0x0059bcf0; the count must be 4 |
| GOOD | 0x89c | 0x3ccc | 0x5c | 0x00 | 0, 7 | 0x005a9980 / 0x0059bd90 |
| GOVT | 0x8a0 | 0x3cd0 | 0x1e8 | 0x08 | 0, 8 | 0x005a9a70 / 0x0059be40 |
| LEAD | 0x8a4 | 0x3cd4 | 0x6c | 0x00 | 2, 1 | 0x005a9b10 / 0x0059bee0 |
| PRTO | 0x8a8 | 0x3cd8 | 0x138 | 0x00 | 0, 10 | 0x005a9be0 / 0x0059bfb0 |
| RACE | 0x8ac | 0x3cc8 | 0x974 | 0x10 | 0, 11 | 0x005a9d90 / 0x0059c150, which its reader inlines with the count at most 32 |
| SLOC | 0x8b0 | 0x3e14 | 0x10 | - | 1, 2 | 0x005a9e50 / 0x0059c210 |
| TECH | 0x8b4 | 0x3e18 | 0x74 | 0x00 | 0, 12 | 0x005a9f00 / 0x0059c2c0 |
| TFRM | 0x8b8 | 0x3e1c | 0x74 | 0x00 | 0, 14 | 0x005a9ff0 / 0x0059c370 |
| TERR | 0x8bc | 0x3e20 | 0xf0 | 0x04 | 0, 13 | 0x005aa0e0 / 0x0059c420; always 14 |
| UNIT | 0x8c0 | 0x3e24 | 0x7c | - | 1, 3 | 0x005aa190 / 0x0059c4d0 |
| WSIZ | 0x8c4 | 0x3e28 | 0x54 | 0x00 | 0, 15 | 0x005aa250 / 0x0059c590 |

The other sections: VER# (4, 0) goes to `version`, GAME (2, 0) to the
object at 0xbc8, RULE (0, 9) to the one at 0x3cdc, FLAV (0, 16) through the
pointer at 0x3e2c, and WCHR (1, 7), WMAP (1, 4), TILE (1, 6) and CONT (1, 5)
to the map. After the benchmark save's load, the words are 0x1ffff, 0, 1, 0
and 1. The BLDG record's name is at 0x44 (char[32]; the constructor sets
"New Building" with `strncpy` of 31 and a NUL): the benchmark's are Palace,
Barracks, Granary, Temple and so on to Secret Police HQ, the 83rd.

## BLDG, TECH, GOVT, RACE and CTZN

The rules that cities and players read, declared in
`civ3/include/civ3/game/biq/` (`building.h`, `tech.h`, `government.h`,
`civilization.h`, `citizen.h`), the same layouts in both releases. Each
offset is where the record's reader reads the file's field (or a
constructor writes it), in the file's order but where said; the names of
the fields are the BIQ format's (`docs/research/community-re.md`, 4.2), and
**[guess]** marks a meaning that no code here shows. The values are the
benchmark's, after its load, the same in both releases.

The functions are thiscall. Those marked * are hand-written
(`civ3/game/biq/`, `readable`); the section readers of TECH and CTZN are
inline in the loader (0x005a1ab0 / 0x00594290: TECH at 0x005a1f59 to
0x005a1ff4 / 0x00594742 to 0x005947d2, CTZN at 0x005a207b to 0x005a2118 /
0x00594864 to 0x005948f6), which stays recompiled, as do the records'
writers and the functions that only call them.

| Function | Steam | GOG | Convention |
|---|---|---|---|
| BLDG: init*, read(file)*, write(file) | 0x005ef170, 0x005ef790, 0x005ef330 | 0x005df920, 0x005dff40, 0x005dfae0 | `ret`, `ret 4`, `ret 4` |
| BLDG: resize(count)*, section reader(file)* | 0x005a91e0, 0x005a2820 | 0x0059b6a0, 0x00594ff0 | `ret 4` |
| TECH: init*, read*, write, resize*, section writer | 0x005f7c30, 0x005f7e00, 0x005f7c90, 0x005a9f00, 0x005a5340 | 0x005e83e0, 0x005e85b0, 0x005e8440, 0x0059c2c0, 0x00597ac0 | |
| CTZN: constructor*, read*, write, resize* | 0x005efd90, 0x005eff20, 0x005efe00, 0x005a93a0 | 0x005e0540, 0x005e06d0, 0x005e05b0, 0x0059b820 | |
| GOVT: constructor*, destructor*, deleting destructor (vtable slot 0, `ret 4`) | 0x005f3280, 0x004039a0, 0x00403930 | 0x005e3a20, 0x004034d0, 0x00403460 | |
| GOVT: set_relations(count, allocate)* (`ret 8`), read*, write, resize*, section reader* | 0x005f31e0, 0x005f36e0, 0x005f3380, 0x005a9a70, 0x005a3310 | 0x005e3980, 0x005e3e80, 0x005e3b20, 0x0059be40, 0x00595ae0 | |
| RACE: base constructor*, constructor*, destructor* | 0x005f5420, 0x005aa320, 0x005a9040 | 0x005e5bc0, 0x0059c660, 0x0059b500 | |
| RACE: set_city_names, set_military_leaders, set_scientific_leaders (count, allocate)* (`ret 8`) | 0x005f5610, 0x005f5670, 0x005f56d0 | 0x005e5db0, 0x005e5e10, 0x005e5e70 | |
| RACE: read*, assign(src)* (returns `this`), write, resize*, section reader*, section writer | 0x005f5b60, 0x005f6160, 0x005f5740, 0x005a9d90, 0x005a3a10, 0x005a5240 | 0x005e6300, 0x005e6900, 0x005e5ee0, 0x0059c150, 0x005961f0, 0x005979d0 | |
| exception handlers: the resizes of BLDG, TECH, CTZN, GOVT, RACE; RACE's section reader | 0x0067f5fb, 0x0067f7bb, 0x0067f63b, 0x0067f6bb, 0x0067f77b; 0x0067f539 | 0x0066128b, 0x0066144b, 0x006612cb, 0x0066134b, 0x0066140b; 0x006611c9 | |

The code is the same in both releases but for scheduling, and for the BLDG
section reader's tests of its x87 compares (Steam's `test ah, 1; je`,
GOG's `test ah, 5; jp`, which differ only for a NaN). The BLDG and TECH
inits return what their last instructions leave in eax (0, and the TECH
record's 0x58) rather than `this`: the resize's loop calls them where an
inlined constructor would **[guess]**.

### Readers and resizes

A record's reader reads the length into the record's *Left* (`unread`),
then each field (`fread(field, 1, n, file)`) only if that much is left,
taking what fread read off it, and at the end `fseek(file, left,
SEEK_CUR)`, whose result it returns. Fields in a group (*chain* below)
stop at the first that does not fit; the others are tried each on its own.
A list (GOVT's relations, RACE's names) is read only if all of it fits, and
otherwise skipped without a seek, so the fields after it are read from its
bytes, as in the original. Fields that are not read keep what the
constructor gave them, but for the defaults below.

The resizes of BLDG, TECH and CTZN free the array (`operator delete`), and
for a count above 0 allocate `count * size` and init each record; those of
GOVT and RACE allocate `count * size + 4` with the count first and
construct the records with `eh vector constructor iterator`; GOVT frees
its array through the first record's deleting destructor (flags 3), RACE
through `eh vector destructor iterator` and `operator delete`. They store
the count whatever it is, the array 0 for none or a failed allocation, and
keep the new block in their argument's slot for their exception handler.

The section readers read the tag and the count (into the argument's slot
in GOVT's), resize, and read each record. BLDG's then leaves
`center_of_empire` on the first building that has it only, makes a
`spaceship_part` below -1 -1, and computes the scenario's version as a float
(`fild` of the minor, `fmul` by 0.01f, `fiadd` of the major, `fst` to its
argument's slot): below 2.08 (compared before the store's rounding) it
tells the debugger "Setting up data added in v2.08" and sets
`small_wonder_flags` bit 10 where bit 0 or 1 is set and `armies_required`
3 where bit 2 is; below 11.18 (the rounded float) "Setting up data removed
in v11.18" and clears `flags` bit 26. GOVT's notes the default and
transition governments. RACE's reads each record into a local record of
the base class (in its frame, 0x980 below its entry), and assigns the
first 32 to the scenario's record at the record's `id`, or 0 for an id
above the count: an id equal to the count is past the array, as in the
original. Records past 32 are read and dropped, and the local record keeps
what a record lacks from the one before.

### BLDG (0x110)

| Field | Offset | Type | What |
|---|---|---|---|
| `unread` | 0x000 | uint32 | Left: 0 |
| `description` | 0x004 | char[64] | "" for the Palace; 0xcc bytes of the editor's stack in some |
| `name` | 0x044 | char[32] | Palace; the init's "New Building" |
| `civilopedia` | 0x064 | char[32] | BLDG_Palace |
| `doubles_happiness_of`, `gain_in_every_city`, `gain_on_continent`, `required_building` | 0x084 | int32 x4 | buildings, -1 for none (the init's) |
| `cost` | 0x094 | int32 | in tens of shields: Palace 10, Barracks 4 |
| `culture` | 0x098 | int32 | Palace 1 |
| `bombard_defence`, `naval_bombard_defence`, `defence_bonus`, `naval_defence_bonus` | 0x09c | int32 x4 | |
| `maintenance` | 0x0ac | int32 | Barracks 1 |
| `happy_all_cities`, `happy`, `unhappy_all_cities`, `unhappy` | 0x0b0 | int32 x4 | |
| `required_building_count` | 0x0c0 | int32 | 1 in all 83 |
| `air_power`, `naval_power`, `pollution`, `production` | 0x0c4 | int32 x4 | |
| `required_government` | 0x0d4 | int32 | Secret Police HQ 3 (Communism), else -1 |
| `spaceship_part` | 0x0d8 | int32 | -1; compared signed by the section reader |
| `required_tech`, `obsolete_by` | 0x0dc | int32 x2 | techs: the Palace's 1 (Masonry) |
| `required_resources` | 0x0e4 | int32[2] | GOOD records, -1 for none; one 8-byte field |
| `flags` | 0x0ec | uint32 | bit 0 the palace's (only the Palace has it), bit 1 the Barracks' **[guess: veteran ground units]**, and bits 26, 30 and 31, which the reader and section reader move or clear |
| `characteristics` | 0x0f0 | uint32 | Barracks 2, Secret Police HQ 8 **[guess: militaristic, small wonder]** |
| `small_wonder_flags`, `wonder_flags` | 0x0f4 | uint32 x2 | Secret Police HQ 0x20 |
| `armies_required` | 0x0fc | int32 | |
| `flavours` | 0x100 | uint32 | bits |
| `format` | 0x104 | int32 | the BIQ's "questionmark": the reader converts by it and sets 4 |
| `unit_produced` | 0x108 | int32 | -1 if not read |
| `unit_frequency` | 0x10c | int32 | 1 if not read |

The reader reads `description`, then `name` and `civilopedia` (a chain),
the 24 dwords from 0x84 to 0xe0 (a chain), `required_resources`, the seven
dwords from 0xec to 0x104 (a chain: `format` is 0 unless all are read),
then `unit_produced` and `unit_frequency`. A format of 0 kept the flavours
in `characteristics`' bits 10 to 16, which it moves to bits 0 to 6 of
`flavours`; below 3 `wonder_flags` bit 15 becomes `flags` bit 30, below 4
`small_wonder_flags` bit 9 `flags` bit 31.

The init: `name` "New Building" and an empty `civilopedia` (`strncpy` of
31 and a NUL), -1 for the buildings, techs, government, spaceship part,
resources and unit produced, the editor's least values through
`clamp_int(value, least, most)` (cost 0 to 1000, culture -100 to 100, the
defences 0 to 1000, maintenance 0 to 100, the faces 0 to 255,
`required_building_count` 1 to 25, the powers 0 to 1000, pollution -100
to 100, production 0 to 100), the flags 0, `unit_frequency` 1. It leaves
`description`, `flavours` and `format`.

### TECH (0x74)

| Field | Offset | Type | What |
|---|---|---|---|
| `unread` | 0x00 | uint32 | Left: 0 |
| `name`, `civilopedia` | 0x04 | char[32] x2 | Bronze Working, TECH_Bronze_Working; the init's "Tech Name" and "" |
| `cost` | 0x44 | int32 | 3 |
| `era` | 0x48 | int32 | 0 to 3; the loader counts those not -1 into the scenario's 0x870 (83) |
| `icon` | 0x4c | int32 | 6 **[guess: the BIQ's advance icon]**; 0xcccccccc for Fascism |
| `x`, `y` | 0x50 | int32 x2 | 82, 72: the tree's position |
| `prerequisites` | 0x58 | int32[4] | techs, -1 for none; one field |
| `flags` | 0x68 | uint32 | Espionage 0x20000 |
| `flavours` | 0x6c | uint32 | 0 if it or `flags` is not read |
| `format` | 0x70 | int32 | 1; 0 if not read, which the reader converts (the flavours' bits 10 to 16 to 0 to 6) and makes 1 |

Chains: `name` and `civilopedia`; `cost` to `y`; `flags` and `flavours`.
The init leaves `icon`, `flavours` and `format`.

### CTZN (0x80)

| Field | Offset | Type | What |
|---|---|---|---|
| `unread` | 0x00 | uint32 | Left: 0 |
| `is_default` | 0x04 | int32 | Laborer's 1: the scenario's `default_citizen` is 0 |
| `name`, `civilopedia`, `plural` | 0x08 | char[32] x3 | Laborer, CTZN_Laborer, Laborers (a chain) |
| `required_tech` | 0x68 | int32 | Policeman 43, Civil Engineer 57, else -1 |
| `luxury`, `research`, `tax` | 0x6c | int32 x3 | one field: Entertainer 1, Scientist 3, Tax Collector 2 |
| `corruption`, `construction` | 0x78 | int32 x2 | a chain: Policeman 1, Civil Engineer 2 |

### GOVT (0x1e8)

A class with a vtable of one slot (0x006824c4 / 0x00665454), its deleting
destructor, which the GOVT resize calls. The relations are an array the
record allocates, one entry per government, of the count in the record
(not the scenario's GOVT count, which the reader does not compare).

| Field | Offset | Type | What |
|---|---|---|---|
| `vtable` | 0x000 | ptr | |
| `relations_borrowed` | 0x004 | uint32 | set by `set_relations` without `allocate`: the record does not free `relations` |
| `unread` | 0x008 | uint32 | Left: 0 |
| `is_default`, `is_transition` | 0x00c | int32 x2 | Despotism's and Anarchy's 1 |
| `requires_maintenance` | 0x014 | int32 | 0 for Anarchy |
| `unknown_18` | 0x018 | int32 | 1, 1, 1, 1, 0, 0 and 0xcccccccc for Fascism and Feudalism; the constructor leaves it |
| `tile_penalty`, `trade_bonus` | 0x01c | int32 x2 | Anarchy and Despotism; Republic and Democracy |
| `xenophobic`, `force_resettlement` | 0x024 | int32 x2 | Fascism's 1; read last |
| `name`, `civilopedia` | 0x02c | char[64], char[32] | Anarchy, GOVT_Anarchy |
| `ruler_titles` | 0x08c | char[4][2][32] | masculine and feminine, one field: Revolutionary, "", Leader, ""... |
| `corruption` | 0x18c | int32 | Anarchy 4, Communism 5, Democracy 0 |
| `immune_to` | 0x190 | int32 | Democracy 6, else -1 |
| `diplomat_level`, `spy_level` | 0x194 | int32 x2 | 1; Communism's and Fascism's spies 2 |
| `relations` | 0x19c | ptr | `relation_count` entries of 12 bytes: +0 int32 **[guess: the BIQ's "can bribe"]**, 0xcdcdcdcd in every entry of conquests.biq; +4 the bribery modifier; +8 the resistance modifier (Despotism's: 15/-5, 0/0, -10/5...) |
| `hurrying`, `assimilation`, `draft_limit`, `military_police_limit` | 0x1a0 | int32 x4 | Despotism 1, 1, 2, 2 |
| `relation_count` | 0x1b0 | int32 | 8 |
| `ruler_title_pairs` | 0x1b4 | int32 | Anarchy 2, Communism 1 |
| `required_tech` | 0x1b8 | int32 | Fascism 82 (the Fascism tech) |
| `rate_cap`, `worker_rate` | 0x1bc | int32 x2 | 10 for all; 1 to 4 |
| `unknown_1c4` | 0x1c4 | int32[3] | one field: Despotism -1, 0, 0; the constructor leaves them |
| `free_units`, `free_units_per_town`, `_per_city`, `_per_metropolis`, `unit_cost` | 0x1d0 | int32 x5 | one field: Anarchy -1, 0, 0, 0, 1; Despotism 0, 4, 4, 4, 1 |
| `war_weariness` | 0x1e4 | int32 | Democracy 2 |

The reader: chains `is_default` to `trade_bonus`; `name`; `civilopedia`;
`ruler_titles`; chain `corruption` to `spy_level` and `relation_count`,
after which it calls `set_relations(relation_count, true)`; the relations;
chain `hurrying`, `assimilation`, `draft_limit`, `military_police_limit`,
`ruler_title_pairs`, `required_tech`, `rate_cap`, `worker_rate`;
`unknown_1c4`; the free units; chain `war_weariness`, `xenophobic`,
`force_resettlement`. `set_relations(count, allocate)` stores the count,
frees the relations unless borrowed, and for a count allocates them and
zeroes their modifiers (not +0), or without `allocate` borrows none. The
constructor sets everything but `unknown_18` and `unknown_1c4`
(`immune_to` and `required_tech` -1, the levels 1, `rate_cap` 5,
`worker_rate` 2) and calls `set_relations(0, true)`; the destructor that.

### RACE (0x974)

A class with a vtable, of which the scenario's records are a derived
class's: its vtable (0x0068baf8 / 0x0066ea24, 9 slots) overrides the
base's (0x006824cc / 0x0066545c, 8 slots), its name getters setting the
grammar's gender and plurality (0x00ce54bc and 0x00ce54c0 / 0x00cc2bb0
and 0x00cc2bb4) **[guess]**. Neither has a virtual destructor. The three
lists of names are arrays the record allocates as it reads their counts.

| Field | Offset | Type | What |
|---|---|---|---|
| `vtable` | 0x000 | ptr | |
| `city_names_borrowed`, `military_leaders_borrowed`, `scientific_leaders_borrowed` | 0x004 | uint32 x3 | the record does not free that list: assigning one whose list is borrowed shares it |
| `unread` | 0x010 | uint32 | Left: 0 |
| `city_names` | 0x014 | ptr | char[24] each: Persepolis ... Ura Tyube (29) |
| `military_leaders` | 0x018 | ptr | char[32] each: Darius, Cyrus, Achaemenes |
| `leader_name`, `leader_title`, `civilopedia` | 0x01c | char[32], char[24], char[32] | Xerxes, Emperor, RACE_PERSIAN |
| `adjective`, `name`, `noun` | 0x074 | char[40] x3 | Persian, Persia, Persians (a chain) |
| `forward_animations`, `reverse_animations` | 0x0ec | char[4][260] x2 | per era, each one field (a chain): Art\Flics\Xe_01.flc to Xe_D01.flc, Xe_02.flc to Xe_D02.flc |
| `culture_group`, `leader_gender`, `gender`, `aggression`, `id`, `shunned_government`, `favourite_government` | 0x90c | int32 x7 | 3, 0, 0, 1, 12, 4, 2 |
| `city_name_count`, `military_leader_count` | 0x928 | int32 x2 | 29, 3 |
| `default_colour`, `unique_colour` | 0x930 | int32 x2 | 10, 14 |
| `free_techs` | 0x938 | int32[4] | 0, 1, -1, -1; one field |
| `traits` | 0x948 | uint32 | 0x28: a bit per trait, as slot 0 tests them |
| `governor_settings`, `build_never`, `build_often` | 0x94c | uint32 x3 | 0x11, 0, 0x1801 |
| `plurality`, `king_unit` | 0x958 | int32 x2 | 1, 83 |
| `flavours` | 0x960 | uint32 | 0 |
| `format` | 0x964 | int32 | 2; 0 if not read, which the reader converts (the traits' bits 8 to 14 to the flavours' 0 to 6) and makes 3 |
| `diplomacy_text` | 0x968 | int32 | -1 |
| `scientific_leader_count`, `scientific_leaders` | 0x96c | int32, ptr | 7, char[32] each (the last "") |

The reader: the city names' count, the list allocated for it and the
names, the same for the military leaders, then `leader_name`,
`leader_title` and `civilopedia` each on its own, the chains above,
`free_techs`, chain `traits` to `format` (the format 0 unless all are
read), then `diplomacy_text` and, if read, the scientific leaders' count,
list and names. Every record of the benchmark has its index as its `id`.
`assign(src)` copies `src` field by field, its texts but `civilopedia`
through `src`'s getters (slots 2 to 6) and its free techs through slot 7,
`aggression` clamped to -2 to 2, and each list shared if `src` borrows it,
copied into one of its own otherwise. The base constructor sets the texts
"" (`strncpy` and NULs), the lists null, `culture_group`, the governments,
`free_techs`, `king_unit` and `diplomacy_text` -1, `aggression`
`clamp_int(0, -2, 2)`, `governor_settings` 0x11 and the rest 0 but
`flavours` and `format`; the constructor then sets the derived vtable; the
destructor sets the base's and frees the lists (`set_<list>(0, true)`,
which frees a list unless borrowed and allocates a count's, or borrows
without `allocate`).

| Slot | Base (Steam / GOG) | Derived (Steam / GOG) | What |
|---|---|---|---|
| 0x00 | 0x00403af0 / 0x00403600 | 0x005446c0 / 0x0053a080 | `has_trait(n)` (`ret 4`): `traits` bit n, as 0 or 1 |
| 0x04 | 0x00403b10 / 0x00403620 | the base's | `get_traits()` |
| 0x08 | 0x00403b20 / 0x00403630 | the base's | `get_adjective()`: `&adjective` |
| 0x0c | 0x00403b30 / 0x00403640 | 0x005aa340 / 0x0059c680 | `get_name()`: `&name`; the derived one sets `gender` and `plurality` for the grammar |
| 0x10 | 0x00403b40 / 0x00403650 | 0x005aa360 / 0x0059c6a0 | `get_leader_name()`: `&leader_name`; the derived one sets `leader_gender` |
| 0x14 | 0x00403b50 / 0x00403660 | 0x005aa380 / 0x0059c6c0 | `get_leader_title()`: as 0x10 |
| 0x18 | 0x00403b60 / 0x00403670 | 0x005aa3a0 / 0x0059c6e0 | `get_noun()`: as 0x0c |
| 0x1c | 0x00403b70 / 0x00403680 | 0x005446e0 / 0x0053a0a0 | `get_free_tech(i)` (`ret 4`) |
| 0x20 | | 0x005446f0 / 0x0053a0b0 | `effective_aggression()`: `aggression` for the game's difficulty and settings, -2 to 2 |

### Testing

The overrides suite reads the records from files of the stdio world
(`tools/recomp/tests/biq.py`): a record whole, cut at or inside a field,
longer than its fields or past the file's end, of each format, with lists
that fit or not, and the sections with counts around the arrays' and
RACE's 32. The copies of the resizes and of RACE's section reader push the
records' constructors and destructors, which the tester points at their
copies, as the lifted side reaches them by their game entries.

## The file

A `.biq` file is PKWARE DCL imploded (`conquests.biq` is). The load sequence
(0x005a8660 / 0x0059ab50) explodes it to a temporary file
(0x00607470 / 0x005f76c0), which the loader reads with `fread`. After the
magic, a file is sections, in any order (the loader dispatches on the tag):
`tag, int32 count`, and count records of `uint32 length` and that many
bytes. A section whose bit the request mask (uint32[3], the loader's second
argument) does not have is skipped. Before version 4.00 a CULT record has 8
bytes more.

| File offset | Size | What |
|---|---|---|
| 0x00 | 4 | the magic: "BIC ", "BICX" or "BICQ", which the loader takes alike (else 4); `conquests.biq` has BICX, the writer writes BICQ. The scenario list (0x005aba10, 0x005aaee0, 0x005ad490) tells them apart **[what each means: not known]** |
| 0x04 | 4 | "VER#", the first section |
| 0x08 | 4 | its count, 1 |
| 0x0c | 4 | the record's length, 0x2d0 |
| 0x10 | 0x2d0 | the record, which `version` holds from 0x04 on |
| 0x2e0 | | the next section: BLDG in `conquests.biq` |

`conquests.biq` has VER#, BLDG (83), CTZN (6), CULT (6), DIFF (8), ERAS (4),
ESPN (9), EXPR (4), GOOD (26), GOVT (8), RULE (1), PRTO (141), RACE (32),
TECH (83), TFRM (13), TERR (14), WSIZ (5), FLAV and GAME (1): no map and no
players.

The VER# record (0x2d4 bytes in the scenario, 0x2d0 of them from the file):

| Offset | File offset | Type | What |
|---|---|---|---|
| 0x000 | 0x0c | uint32 | the record's length, then what is left of it |
| 0x004 | 0x10 | uint32 | `cdcdcdcd` in `conquests.biq` **[guess: memory the editor did not set]**; nothing uses it |
| 0x008 | 0x14 | uint32 | 0; nothing uses it |
| 0x00c | 0x18 | uint32 | the major version: 2 to 12 (else 7); 12 |
| 0x010 | 0x1c | uint32 | the minor version: 8. Code compares `major + minor * 0.01` with 4.00, 12.03 and 12.08 |
| 0x014 | 0x20 | char[640] | the description |
| 0x294 | 0x2a0 | char[64] | the title |

The VER# reader (0x005f79d0 / 0x005e8180) reads a field only while what is
left of the length holds it, and then seeks past the rest: with exactly 4
bytes left after 0x04, it skips 0x08 and reads 0x0c.

## Loading and writing

| Function | Steam | GOG | Convention |
|---|---|---|---|
| the loader `(path, uint32 mask[3])`: 0 ok, 2 truncated, 3 too large, 4 bad magic, 6 `fopen` failed, 7 bad version | 0x005a1ab0 | 0x00594290 | thiscall, `ret 8` |
| the writer `(path, uint32 mask[3])` | 0x005a48a0 | 0x00597070 | thiscall, `ret 8` |
| the load sequence (explode, then load) | 0x005a8660 | 0x0059ab50 | thiscall, `ret 8` |
| VER#'s reader, writer, reset | 0x005f79d0, 0x005f78d0, 0x005a9080 | 0x005e8180, 0x005e8080, 0x0059b540 | thiscall |
| the "BIC " record's write, read, size | 0x005a7ec0, 0x005a7d90, 0x005a7d60 | 0x0059a3c0, 0x0059a2a0, 0x0059a270 | thiscall |
| the scenario in a saved game: load ("Scenario::loadFromFileStream"), save ("Scenario::saveToFileStream") | 0x005a7f40, 0x005a80e0 | 0x0059a440, 0x0059a5e0 | thiscall, `ret 4` |

The writer writes "BICQ" with the version 12.8, then the sections that the
mask has, in this order: BLDG, CTZN, CULT, DIFF, ERAS, ESPN, EXPR, FLAV,
GOOD, GOVT, RULE, PRTO, RACE, TECH, TFRM, TERR, WSIZ, then WCHR, WMAP, TILE,
CONT, SLOC, CITY, UNIT, CLNY, then GAME and LEAD (whose bit it clears
without players), and sets `biq_size`. A saved game holds the scenario
through it: saving writes it to a temporary file, maps that and copies it
into the saved game after the "BIC " record; loading does the reverse and
loads the file.

Section readers, Steam: BLDG 0x005a2820, CONT 0x005a29f0, DIFF 0x005a2af0,
ESPN 0x005a3120, GOVT 0x005a3310, LEAD 0x005a33b0, PRTO 0x005a3470, RACE
0x005a3a10, RULE 0x005a3bc0, TERR 0x005a3cb0, TFRM 0x005a41b0, TILE
0x005a4500, UNIT 0x005a4610, WCHR 0x005a4720, WMAP 0x005a47b0, WSIZ
0x005a4800. GOG: BLDG 0x00594ff0, CONT 0x005951c0, DIFF 0x005952c0, ESPN
0x005958f0, GOVT 0x00595ae0, LEAD 0x00595b80, PRTO 0x00595c40, RACE
0x005961f0, RULE 0x005963a0, TERR 0x00596490, TFRM 0x00596990, TILE
0x00596ce0, UNIT 0x00596de0, WCHR 0x00596ef0, WMAP 0x00596f80, WSIZ
0x00596fd0.

The loader's checks of the version are x87 compares, which Steam tests with
`test ah, 1; je` and GOG with `test ah, 5; jp`: they differ only for a NaN,
which a version cannot be.
