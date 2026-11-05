# Units

The units of a game in progress: the objects that a saved game's UNIT
records hold, `Game+0x34` of them (`docs/re/saves.md`, "Writing a save, and
reading it"), and the list that holds them by id. Not the scenario's UNIT
records (`docs/re/bic.md`, `biq::Unit` in `civ3/include/civ3/game/biq/map_objects.h`),
a section of a scenario's map, which share the FOURCC. The layout is
`civ3::Unit` (`civ3/include/civ3/game/unit.h`); the constructors and the
record's size, write and read are hand-written (`civ3/game/unit.cpp`).

Evidence is instruction addresses and the benchmark save loaded
(`saves/benchmark_civ3complete.SAV`, save format 0x18, minor 0xa: 1107
units, ids 0 to 1164).

## The object

A unit is `new 0x404` (0x0059037c, 0x0056957e, 0x00569767): three
classes, laid out flat. The unit's base
derives from DataIO, at 0, with the FOURCC "UNIT", and from a class with
one virtual method (its scalar deleting destructor) at 0x1c, whose objects
the game's lists hold: the unit list's items point at 0x1c, so the code
finds a unit as `item - 0x1c`. The unit's methods take the unit itself.
Only the unit derives from the base, whose vtable has DataIO's five slots
and 23 pure ones. Inside it are the ids of its escorters, a record of their
own (IDLS, at 0x1f8), and its animation (0x27c, 0x188 bytes, to the end;
below).

| | Address |
|---|---|
| the unit's vtable (28 slots), its list item's at 0x1c (1) | 0x0066dcf0, 0x0066dce8 |
| the base's (28, 5 to 27 `_purecall`), its list item's | 0x0066fae0, 0x0066fad8 |
| the list item's own (1), which the base's constructor stores first | 0x00669058 |
| the escorters' (5: DataIO's slots) | 0x0066fac4 |
| the unit's constructor (thiscall, returns `this`) | 0x0056be00 |
| the base's constructor, its exception handler | 0x005b2850, 0x00661e22 |
| the unit's destructor, scalar deleting destructor (`ret 4`), the item's thunk (`sub ecx, 0x1c; jmp`) | 0x0056bee0, 0x0056bec0, 0x0056bd00 |
| the base's destructor (exception handler 0x00661e7b), scalar deleting destructor, thunk | 0x005b29e0, 0x005b29c0, 0x005cd820 |
| the record's size, write, read (slots 4, 2 and 3; thiscall, write and read `ret 4`) | 0x005cd010, 0x005cd050, 0x005cd0a0 |
| `init(id, type, owner, barbarian_tribe)` (`ret 0x10`): the game's fields, then `set_state(0)` | 0x005bb9e0 |
| `Leader::spawn_unit(type, x, y, barbarian_tribe, id, flag, leader_kind, race)` (`ret 0x20`, C3X's name) | 0x005694d0 |
| the escorters' reset to ten free slots, write, read, size, scalar deleting destructor | 0x005b2370, 0x005b2520, 0x005b2450, 0x005b2420, 0x005b2160 |
| `set_escortee(id)` (`ret 4`): takes the unit out of its escortee's escorters, sets `escortee` | 0x005b2f10 |
| `add_escorter(id)` (`ret 4`): adds an escorter, the farthest one out when there are `escorts_needed` already | 0x005b2cd0 |
| `set_state(state)` (`ret 4`), `escortee()` (`mov eax, [ecx+0x1c4]`), `set_leader_kind(k)` (`ret 4`) | 0x005b3040, 0x005b3030, 0x005b6620 |
| `pop_next_move_from_path()` ("Moving"), `max_move_points()`, `max_hit_points()`, `containing_army()` ("The queries") | 0x005b3290, 0x005be470, 0x005be5b0, 0x005bca90 |
| `add_to_army(Unit*)` (`ret 4`, `this` the army), `move(x, y)` (`ret 8`, C3X's name, "Moving") | 0x005bcc90, 0x005bd220 |
| the go-to (#63) | 0x00461c90 |
| the animation's constructor, destructor | 0x00402270, 0x004023a0 |

The constructors put three units together: `spawn_unit` calls the unit's
constructor for a new id (0x00569786), but inlines it for a given id
(0x0056959f), and so does the load (0x005903a1): all three
call the base's constructor.

### Construction

The base's constructor makes the DataIO, the list item (its vtable), the
escorters and the animation, then sets the base's vtables, the FOURCC
`mmioStringToFOURCCA("unit", MMIO_TOUPPER)`, the block `set_block(+0x20,
+0x1ed, 1)` (the record of the save formats 0x13 to 0x17, which every
write and read sets again) and the fields of the table below that it
gives. It registers its exception handler (states 0, 1, 3, 4 and 5 as the
parts are made). The escorters are a DataIO of the FOURCC "idls", whose
vector is empty, then reset to ten free slots (-1), with 1 at their 0x1c.
The vector's allocator, an empty class whose byte the vector keeps at 0x24,
is copied from the top byte of a local of the constructor's frame that
nothing writes ([esp+0x13], 0x005b289a), so it holds what the stack held
there. The unit's constructor then sets the unit's vtables.

Neither constructor writes the game's fields (0x20 to 0x1d8 and the others
the table says nothing of): `init` sets them when a unit is spawned, and
the record when one is read. A unit spawned in a session keeps there what
the memory held before, which its record saves: the stale bytes that
`tools/tests/savediff.py` finds in UNIT records (`docs/re/saves.md`, "What
varies") are those of the pads, the name past its NUL, the path past its
length and `unknown_1cc`.

The base's constructor does not test the string's address before calling
`mmioStringToFOURCCA`.

### Fields

"init" is `init` 0x005bb9e0, "ctor" the base's constructor; "rec" a field
in the record.

| Field | Offset | Type | What |
|---|---|---|---|
| `io` | 0x000 | DataIO | "UNIT"; the benchmark's: size 0x1d8, block +0x20 to +0x1f4 (a read's) |
| `item_vtable` | 0x01c | ptr | the list item's vtable; the unit list points here |
| `id` | 0x020 | int32 | rec; its index in the unit list: init 0x005bba0b; the load puts the unit in the list's slot `id` (0x00590470); equal to the index in all 1107 units |
| `x`, `y` | 0x024, 0x028 | int32 | rec; init -1; `move` 0x005bd26d, 0x005bd273; the tile is `(width / 2) * y + x / 2` (0x00590598); 4 to 154 and 10 to 157 in the benchmark (160 wide) |
| `previous_x`, `previous_y` | 0x02c, 0x030 | int32 | rec; `move` copies `x` and `y` there (0x005bd262, 0x005bd270); init -1, as 736 units have |
| `owner` | 0x034 | int32 | rec; the player, an index into the players at 0x00a52e98 (0x20e4 apart, 0x0059068d); 0 to 8 in the benchmark |
| `race` | 0x038 | int32 | rec; init from the owner's `+0x20` (0x005bba2c); `spawn_unit` gives its own (0x00569988); 0 to 31 |
| `barbarian_tribe` | 0x03c | int32 | rec; init's argument, or 0x4b for player 0's when it is -1 (0x005bb9f5) |
| `type` | 0x040 | int32 | rec; a PRTO record's index: the scenario's `unit_types` (0x009c71e0) times 0x138 (0x0056be36); 1 to 140 in the benchmark, of 141 |
| `experience` | 0x044 | int32 | rec; an EXPR record's index (0x009c40cc, 0x2c apart, whose 0x24 is the hit points, 0x005be695); init 1; 0 to 3 |
| `status` | 0x048 | uint32 | rec; flags: init 0; bit 2 tested (0x005b3ab4, C3X: attacked this turn), bit 3 set by the air recon (0x005c74b1), bits 7 and 8 cleared by `clear_orders` (0x0056be83, C3X: sentry) |
| `damage` | 0x04c | int32 | rec; hit points lost: `max_hit_points() - damage`, signed (`js`, 0x00461f6b); an army's adds up its units' (0x005bccaf); init 0 |
| `moves_used` | 0x050 | int32 | rec; `max_move_points() - moves_used` (0x00449b70); the go-to sets it to the maximum (0x00461e75); init 0; 0 to 18 in the benchmark (thirds) |
| `job_progress` | 0x054 | int32 | rec; a worker's turns of work on its job: 2 to 36 on the benchmark's workers at work; `set_state` and `move` zero it (0x005b3220, 0x005bd276) |
| `job` | 0x058 | int32 | rec; the worker's job, the map's index of it: state 2 has 0, 3 1, 5 3, 6 4, 9 7, 24 8 in the benchmark; `set_state` and `move` set -1 (0x005b3227, 0x005bd27d) |
| `selected` | 0x05c | uint8 | rec; the unit selection (0x004dba70) clears the last one's and sets the new one's (0x004dbaac, 0x004dbab3); the load selects the last unit read with it (0x00590733, 0x00591b8b); init 0 |
| `unknown_5d` | 0x05d | uint8 | rec; init 0; set and cleared in 0x005babb0, 0x005bae60 and 0x005bb210, read in 0x005ba69a for a unit of the human player without moves |
| | 0x05e | 2 bytes | padding, in the record |
| `container` | 0x060 | int32 | rec; the id of the army it is in, or -1: `max_move_points` adds up the units whose `container` is the army's id (0x005be513), `containing_army` 0x005bca90; init -1, as all units in the benchmark; or the transport it is aboard: what a unit carries are the units on its tile with its id here (0x005be9e0, `can_disembark_anything`, "Moving and transport") |
| `state` | 0x064 | int32 | rec; its orders (below): `set_state` writes it (0x005b322e); the load adds 3 to a state from 0xb on in a save of minor 0 (0x0059071c) |
| `automated` | 0x068 | uint8 | rec; the go-to's path flags (0x00461dea), the standing orders (0x00449ca5); `clear_orders` clears it (0x0056be89); init 0 |
| | 0x069 | 3 bytes | padding, in the record |
| `recon_x`, `recon_y` | 0x06c, 0x070 | int32 | rec; the tile of its last air recon (C3X's `perform_air_recon`, 0x005c74a0, with `status` bit 3); init -1 |
| `name` | 0x074 | char[0x3c] | rec; a name of its own, empty from init (0x005bbaac); `spawn_unit` copies a great leader's name in (0x00569b44); the records before the format 0x12 hold its first 0x20 bytes **[guess: 0x3c bytes, to the next field]** |
| `goto_x`, `goto_y` | 0x0b0, 0x0b4 | int32 | rec; the go-to's destination: the go-to passes it to `Trade_Net_set_unit_path` (0x00461e04 to 0x00461e30) and compares it with `x` and `y` (0x00461f4a); `set_state` sets -1 (0x005b30c7); -1 in 1105 units of the benchmark, the automated workers' (-1, -1) of #63 |
| `target_x`, `target_y` | 0x0b8, 0x0bc | int32 | rec; `set_target` (slot 0x60) sets them to its tile when the type has bit 13 of PRTO+0x8c and 0x0044d450 agrees; `clear_orders` and init -1; read by 0x005c21bc; -1 in the benchmark **[guess: what for]** |
| `path` | 0x0c0 | int8[0x100] | rec; the go-to's path, directions to the next tile taken from the end: `path[path_length - 1]` (`movsx`, 0x005b32dd, 0x005b33af) |
| `path_length` | 0x1c0 | int32 | rec; signed (`jg`, 0x005b329f); `set_state` and the go-to zero it (0x005b30db, 0x00461cec); 0 to 23 in the benchmark |
| `escortee` | 0x1c4 | int32 | rec; the id of the unit it escorts, or -1: `set_escortee`, `escortee()`; in the benchmark each escortee's escorters list the unit (162 and 388, 513 and 689, 612 and 32, 1036 and 467) |
| `ai_city` | 0x1c8 | int32 | rec; a city's id, which the AI's worker code (0x0045c750, 0x00454270 to 0x00454da0) looks up in the city list (0x0045c8ce); init and `clear_orders` -1; 6 to 262 on workers in the benchmark **[guess: the city it works for]** |
| `unknown_1cc` | 0x1cc | int32 | rec; nothing of the unit's writes it: stale in the benchmark |
| `army_top_defender` | 0x1d0 | int32 | rec; an army's best defender's id, which `add_to_army` sets (0x005bce38, 0x005bce46) and `move` reads (0x005bd317); init -1 |
| `army_size` | 0x1d4 | int32 | rec; the units added to an army (0x005bcce6); init 0 |
| `old_escorter` | 0x1d8 | int32 | rec; the escorter of a record before the format 0x18, which the read adds again; a record of version 1 sets -1; init -1; nothing else uses it |
| `unknown_1dc` | 0x1dc | uint8 | rec; set to 1, then 0, around calls in 0x005b34c0, 0x005b5280 and 0x005b6ce0; init and the base's destructor 0 **[guess: busy]** |
| | 0x1dd | 3 bytes | padding, in the record |
| `bombard_x`, `bombard_y` | 0x1e0, 0x1e4 | int32 | rec; the tile its automatic bombardment aims at: 0x004669a0 (from `carry_out_orders`) checks it and bombards it; ctor and init -1 |
| `group_move` | 0x1e8 | uint8 | rec; `take_turn` of a unit with it goes up its escortees to the first and takes that one's turn, or the go-to's (0x0046713b to 0x0046722b); 0x005cd300 lets the group go and clears it (0x005cd47c); ctor and init 0 **[guess: it moves with the units it escorts]** |
| | 0x1e9 | 1 byte | padding, in the record |
| `captive_type` | 0x1ea | int16 | rec; the PRTO index of a unit it carries, which 0x005b6ce0 spawns where it is brought (0x005b6e9f to 0x005b6ed0) and then sets -1; ctor and init -1 **[guess: the princesses of capture-the-princess scenarios]** |
| `captive_race` | 0x1ec | int8 | rec; that unit's race (`movsx`, 0x005b6ed9), -1 for none (0x005b6da7); ctor and init -1 |
| `unknown_1ed` | 0x1ed | uint8 | rec; ctor and init 0; cleared at the start of 0x005c7700 **[guess: the unit's turn's start]**, and by a read of a record of the format 0x12; set, it halves the type's defence above 1 (`defence_strength`, 0x005be953) |
| | 0x1ee | 2 bytes | padding, in the record |
| `record_version` | 0x1f0 | int32 | rec; 2 (`Unit::current_record_version`) from ctor, init and write; a read of a record below 2 (signed) reads no escorters |
| `leader_kind` | 0x1f4 | int32 | rec, the last field; bits: 1 a military great leader, 2 a scientific one (C3X's names): `set_leader_kind` (from `spawn_unit`), tested at 0x005c00f0 (`& 3`) and 0x005c0378 (`& 2`); 0 in the benchmark |
| `escorters` | 0x1f8 | IDLS | the escorters (below) |
| `unknown_22c` | 0x22c | int32 | ctor 0; read by 0x005c6574. Not in the record, nor anything after it |
| `unknown_230` | 0x230 | int32 | ctor -1 |
| `unknown_234` to `unknown_240` | 0x234 to 0x240 | int32 | ctor 0 |
| `unknown_244` | 0x244 | uint8 | ctor 0 (0x245 to 0x247 are padding) |
| `unknown_248` | 0x248 | int32 | ctor -1 |
| `unknown_24c` | 0x24c | uint8 | ctor 0; 0 or 1 in the benchmark |
| `unknown_24d` | 0x24d | uint8 | ctor and init 0; `set_state` picks an animation by it (0x005b31fb) |
| `unknown_24e`, `unknown_24f`, `unknown_250` | 0x24e to 0x250 | uint8 | ctor and init 0 |
| `unknown_254` | 0x254 | int32 | ctor -1 |
| `unknown_258`, `unknown_259` | 0x258, 0x259 | uint8 | ctor 1 and 0 |
| `screen_rect` | 0x25c | int32[4] | nothing of ctor or init: (740, 201, 792, 267) in some units of the benchmark, stale in others **[guess: where it was last drawn]** |
| `unknown_26c` | 0x26c | int32[4] | init: the dwords at 0x009c7338 and 0x009c733c, then 0 and 0 |
| `animation` | 0x27c | Animation | its animation on the map (below): constructed with the unit, which the load and `spawn_unit` place at the unit's tile (its 0x10, 0x14 and 0x134, 0x005906e2) |

The states that the code compares with: 0 no orders (`set_state(0)`, as
`clear_orders` gives), 1 fortified **[guess]**, 2 to 0xe workers' jobs (the
first pass of the standing orders, below), 0x10 go-to, 0x22 exhausted
(`set_state` gives it to a unit without moves left, 0x005b30b8). C3X's
enum names the others (0xf intercept, 0x11 to 0x19 automation, 0x1a
explore, 0x1f to 0x21 automatic bombardment).

### The escorters (IDLS)

0x34 bytes at 0x1f8, a DataIO of their own whose record is `set_block(+0x1c,
+0x20, 4)`, 8 bytes, followed by `count` ids without a header.

| Field | Offset | Type | What |
|---|---|---|---|
| `io` | 0x00 | DataIO | "IDLS" |
| `unknown_1c` | 0x1c | int32 | 1 from the constructor; in the record |
| `count` | 0x20 | int32 | the ids the record has; the reset sets it to the vector's size, 10 |
| `allocator` | 0x24 | uint8 | the vector's allocator (above) |
| `first`, `last`, `end` | 0x28 to 0x30 | ptr | a `std::vector<int>` of MSVC's: the ids, -1 for a free slot |

In the benchmark every unit has 10 of 10, as the reset gives. The write
writes the record, then `count` ids; the read reads the record, resizes the
vector to its `count` (growing with 0x0057aff0), then reads
the ids; the size is the record's and four bytes per id. The reset
(0x005b2370) sizes the vector to 10 and fills it with -1. `next_escorter_id`
(0x005b2b20) and the escorters' own iterator (0x005b21e0) step over the free slots.

### The animation

`civ3::Animation` (`civ3/include/civ3/engine/animation.h`), an object of
the engine's of 0x188 bytes that units hold at 0x27c and cities at 0x3bc
(`docs/re/cities.md`): vtable 0x00665444, constructor
0x00402270 (thiscall, returns `this`), destructor 0x004023a0. The constructor builds two objects of its own at 0x58 and
0x9c, writes fields up to 0x186 and calls the C runtime's `rand()` once, for
an idle timer at 0x130 (`docs/re/rand.md`). A city's set-up from its
`animation_id` registers it with the map's animations (0x0073da40) and puts the city's x and y at its 0x10 and 0x14. Its fields
are not declared yet.

## The UNIT record

In a saved game: `"UNIT", 0x1d8`, the fields 0x20 to 0x1f7, then the
escorters' `"IDLS", 8` and their ids, 0x218 bytes with ten. The load reads
each into a new unit (`docs/re/saves.md`), puts it at its id in the list,
links it into the tile's units, and places its animation.

- **size** (`ret`): `set_block(+0x20, +0x1f4, 4)`, then DataIO's
  `record_size` plus the escorters' size, through their vtable (slot 4).
- **write** (`ret 4`): sets `record_version` to 2, `set_block(+0x20,
  +0x1f4, 4)`, DataIO's `write(bytes)`, then the escorters' write through
  their vtable (slot 2) after what it wrote, also after a write that failed
  (0); returns the sum.
- **read** (`ret 4`): first lets go of the units its escorters list (each
  id that is not -1 and whose unit the list has gets `set_escortee(-1)`)
  and resets the escorters. Then by the save format (`save_major`, signed):
  - from 0x18: `set_block(+0x20, +0x1f4, 4)` and DataIO's `read`; a
    `record_version` from 2 on is followed by the escorters' read (slot 3)
    and the sum returned, a lower one sets `old_escorter` and `escortee`
    to -1;
  - 0x13 to 0x17: `set_block(+0x20, +0x1ed, 1)`, `read`,
    `add_escorter(old_escorter)`;
  - 0x12: `set_block(+0x20, +0x1ec, 1)`, `read`, `unknown_1ed` = 0,
    `add_escorter(old_escorter)`;
  - before: `set_block(+0x20, +0x74, 0x20)` and `read` (what it returns is
    not used), then from `record_size()` on, without headers: from 0x10
    the bytes from 0xb0 on, before 0x10 the 0x90 bytes from 0xb0 (a path
    of 0x80 bytes) and then those from 0x1c0 on, each to 0x1dc in a save of
    minor 0 and to 0x1ec otherwise, as `set_block` sets them and
    DataIO's `size` gives; then `add_escorter(old_escorter)`, and returns
    their sum. The bytes copied are `rep movsd` and `rep movsb`.

The read loads `save_minor` only for the oldest formats.

## The vtable

Each slot is thiscall; the base's are DataIO's and `_purecall`. Names from
callers where they show it; the others' arguments are what their `ret`
pops. C3X's names are guides where noted.

| Slot | Method | Address | What |
|---|---|---|---|
| 0x00 | `scalar_deleting_destructor` | 0x0056bec0 | (flags) |
| 0x04 | `serialize` | 0x004fcab0 | DataIO's |
| 0x08 | `write` | 0x005cd050 | (bytes) |
| 0x0c | `read` | 0x005cd0a0 | (bytes) |
| 0x10 | `record_size` | 0x005cd010 | () |
| 0x14 | `escorts_needed` | 0x0044a990 | () -> how many escorters it wants: `add_escorter` compares its escorters with it (0x005b2e60) |
| 0x18 | `escort_worth` | 0x0044ad50 | () -> its worth to escort: cost, half its capacity and twice its passengers over three times its defence (C3X: eval_cost_per_defense) |
| 0x1c | `escort_strength` | 0x0044ae00 | () -> twice its defence and its air defence, each at least 1 (C3X: eval_total_defense) |
| 0x20 | `has_enough_escorts` | 0x0044ae40 | () -> bool: its escorters against `escorts_needed` |
| 0x24 | `escorts_with_it` | 0x0044af40 | (any*, moving*): whether an escorter is on its tile, and one there with moves left that is unhurt or cannot heal there (C3X: check_escorter_health) |
| 0x28 | `ai_pillage_at` | 0x0044b010 | (x, y): an AI's army (ability 0x12) pillages a tile of a player at war with its owner (C3X: pillage_if_ai_army) |
| 0x2c | `unknown_2c` | 0x0044bef0 | (a, b, c) |
| 0x30 | `unknown_30` | 0x0044bc60 | (a, b) |
| 0x34 | `unknown_34` | 0x00466aa0 | () (C3X: get_sea_id) |
| 0x38 | `takes_aboard` | 0x00466b30 | (Unit*) -> bool: not a unit slower than it while it carries any; an attacker, or a defender where it carries no other (C3X: ai_is_good_army_addition) |
| 0x3c | `is_enemy_of_player` | 0x00466bb0 | (player, bool) -> bool **[guess, C3X's]** |
| 0x40 | `is_enemy_of_unit` | 0x00466c60 | (Unit*, bool) -> bool, through slot 0x3c **[guess, C3X's]** |
| 0x44 | `unknown_44` | 0x00466cc0 | (): may upgrade the unit (0x005c0740) |
| 0x48 | `unknown_48` | 0x0044aa40 | (a) |
| 0x4c | `step` | 0x00466f40 | (direction, flag): moves to the neighbouring tile (0x005b8fc0); the go-to's (0x00461e63, with 0) |
| 0x50 | `teleport` | 0x00466d30 | (x, y, Unit*) **[guess, C3X's]** |
| 0x54 | `take_turn` | 0x00467130 | (): the unit's turn (#63): the standing orders' first pass calls it for states 2 to 14 (0x00449bc5); it ends in the go-to for a unit with somewhere to go |
| 0x58 | `standing_orders` | 0x00467590 | (pass, 0 to 14): through a table of the passes (0x004677a4), `take_turn` if the type's AI strategies (PRTO+0x8c) have the pass's bit; the turn loop's 15 passes (0x00449b20 with 0) call it for each unit with moves left |
| 0x5c | `carry_out_orders` | 0x004677e0 | (): what `state` asks, the automatic bombardment (0x004669a0) among it (C3X: work) |
| 0x60 | `set_target` | 0x0056be20 | (x, y): `target_x` and `target_y`, above |
| 0x64 | `unknown_64` | 0x0044aed0 | (): goes through its escorters |
| 0x68 | `clear_orders` | 0x0056be70 | (): `set_state(0)`, `status` bits 7 and 8 cleared, not automated, the group let go, `target` and `ai_city` -1, `set_escortee(-1)` |
| 0x6c | `unknown_6c` | 0x0044b470 | (Unit*): compares the two units' types' PRTO values |

### Teleporting

Slot 0x50 and 0x005c44e0 (thiscall, `(x, y, telepad)`, `ret
0xc`, with a result) are the teleport, an unfinished feature of the rules
that only a third-party editor can turn on. The teleport is the special
action 0x10008000 (`actions[1]` bit 15, C3X's `UCV_Teleport`); a telepad is
a unit of a type with bit 14 (`UCV_Telepad`), or a city's building, and a
unit can use one only where the telepad's type lists the traveller's type,
`unit_telepads` and `building_telepads` of PRTO (0x005e4cd0, the list's
search), within the traveller's type's `unknown_d8` tiles (0x005c4e70, for
a unit telepad) or once a turn (city+0x36c, 0x004c0f00 and 0x004c0ff0, for a
building's):

- `Unit_can_perform_command(0x10008000)` (0x005c1ad0) asks for a unit not
  aboard anything (`container` -1) and a telepad from its tile
  (`Unit_find_telepad_on_tile`, 0x005c3c80, or 0x005c3aa0); the main screen
  then sets its cursor action 0x16 (0x004d8790), whose click calls slot 0x50.
- Slot 0x50 (0x00466d30) looks among the units on the
  traveller's tile (0x005b2b20) for a telepad it can use, and calls 0x005c44e0
  for it, which failing, for the traveller.
- 0x005c44e0 moves the unit to (x, y) as `Unit_move_to_adjacent_tile` steps:
  the zone of control (`fighter::apply_zone_of_control`), the war that a
  foreign city or units there make (`Unit_confirm_war`'s callee 0x005b5600),
  the passengers set down for a transport (`Unit_disembark_passengers`), the
  capture of a city (0x00563410) and the move (`Unit_move`); then its moves
  are used up, and the use is counted: the city's (0x004c0ff0) or the unit
  telepad's `damage` plus one.

The three are hand-written ("Commands"): `find_telepad` writes 0 to `out`,
and for a city telepad on (x, y) that can take the unit
(`city_can_teleport`) gives true with `out` 0; else of the units there, its
owner's that `can_carry_by_telepad` lets carry it, the first without
`ask`, or with it the only one, or for the player at the screen the one it
picks in the `SELECT_TELEPAD` popup (a popup form of its own, 0x00ca12a0, whose choices name each unit as a transport's are named, its
hit points less one for the room). Its walk's next slot is x's argument slot. `find_teleport_target` gives the telepad the unit's
AI likes best (its slot 0x2c, `(x, y, city or 0)`, above 0), units first,
then cities, and whether `find_telepad` finds one there, its result in
out_y's argument slot. `can_carry_by_telepad` is the check above, of a
telepad with more than a hit point left.

No PRTO record of conquests.biq or of the Conquests scenarios has either
action bit or a telepad in either list (all of them empty, `unknown_d8` 0),
and the game's own editor does not set them **[likely, from the community's
study of it]**, so no game of the shipped rules reaches it: the golden master
has no session of it (#177).

## The unit list

A static `civ3::IdList` (`civ3/include/civ3/game/id_list.h`) at 0x00a52e80 (`Game+0x828`): `docs/re/cities.md`, "The city list",
has its fields, the lookup by id and the putting of an object at an id, which
the city list shares. Its vtable has one slot (0x0066cae8, its
scalar deleting destructor 0x005395f0; 0x0066cae0 and
0x0066cae4 are other lists of the same template). Its static initialiser,
0x00537c00, sets it empty and registers its destructor,
0x00537c40, with `atexit`.

In the benchmark `free_head` is 949, `free_count` 58, `last` 1164 and
`capacity` 1600: 1165 ids less 58 free are the 1107 of `Game+0x34`. The code
finds a unit by id with `IdList::object` (`civ3::find_unit`), which it calls
on the unit list (0x0046c4c7 among 26 sites) or inlines, about 450 times
(0x005b2820 inlines it for the id at its object's 0x1c), and
goes through the units with `for (id = 0; id <= last; id++)` and the same
checks.

## The queries

What the path search, combat, the AI and the sight ask of a unit, `native`
(`civ3/game/unit_queries.cpp`, `civ3::units` in
`civ3/include/civ3/game/unit.h`), and the unit type's ability test and move
points under it. All are thiscall but the type's move points (cdecl).
Names with `Unit_` are C3X's (`docs/research/community-re.md`).

| Function | Address | What |
|---|---|---|
| `unit_type::has_ability(a)` | 0x005e4ef0 | (`ret 4`) bit `a` of PRTO `abilities`, from 32 on of `more_abilities`, the shift's count modulo 32 (`shl edx, cl`); `setne al` leaves the record's address in the rest of eax, which callers only merge |
| `has_ability(a)` (`Unit_has_ability`) | 0x005bc8b0 | (`ret 4`) its type's, or for `a` other than the army's (0x12) and a unit that `army_type` gives a type, its type's or that type's |
| `army_type()` | 0x005bc6d0 | () the type of the units in it, or -1: below |
| `ignores_movement_cost(t)` | 0x005bc830 | (`ret 4`) PRTO `ignore_movement_cost[t]` (`[type + t + 0xc0]`, unchecked); as `has_ability` with `army_type`'s, 0 or 1 then, else the byte itself in al |
| `containing_army()` | 0x005bca90 | () the unit whose id is its `container` if its type has the army ability, else 0 |
| `escortee()` | 0x005b3030 | () `escortee` |
| `max_move_points()` (`Unit_get_max_move_points`) | 0x005be470 | () below |
| `unit_type::max_move_points(type, owner)` (C3X's `get_max_move_points`) | 0x005cddf0 | (cdecl) `movement` times RULE's `road_movement_rate` (`[0x009c72c8]`, the move points of a move); for an owner above 0 and a sea unit (`unit_class` 1, 0x005cde0b) a move more if it has a wonder with `wonder_flags` 8, two with 0x4000 (`count_wonders_with_flag(flags, 0)`, `docs/re/players.md`; the editor's "+1 ship movement" and "+2"), and one if its civilization's `has_trait(7)` (seafaring, C3X's RBF_Seafaring) |
| `max_hit_points()` | 0x005be5b0 | () EXPR `base_hit_points` of its `experience` (`[0x009c40cc] + experience * 0x2c + 0x24`), or an army's sum of its units' `max_hit_points`, plus PRTO `hit_point_bonus` (0xa4), at least 1 |
| `attack_strength()`, `defence_strength()` (`Unit_get_attack_strength`, `_defense_`) | 0x005be6e0, 0x005be820 | () PRTO `attack` (0x60) and `defence` (0x58), or an army's mean of its units': their sum plus half their count, divided by it (`cdq; idiv`), unless that is -1; the type's defence is halved (`sar`) where `unknown_1ed` is set and it is above 1 (0x005be953), an army's mean is not |
| `can_see_tile(x, y)` (`Unit_can_see_tile`) | 0x005ba010 | (`ret 8`) below |
| `is_visible_to(player, p)` (`Unit_is_visible_to_civ`) | 0x005bb650 | (`ret 8`) below |
| `owner_seen_by(player)` | 0x0052ca00 | (`ret 4`) its `owner`, or 0 (the barbarians) for a unit of hidden nationality (ability 0x11) not the player's, unless the player is -1 or 0 (`docs/re/map.md`, "Who holds a tile") |
| `GameSetup::civ_alliance(civ)` | 0x005e23c0 | (`ret 4`) the GAME object's `civ_alliances[i]` for the `i` with `playable_civs[i] == civ`, else 0 (none playable: a count of 0 or less) |

The map's two helpers that the sight calls stay recompiled: half the sum
of the distances in x and y (0x0044a8d0, `(x1, y1, x2, y2)`,
each the short way round where the map wraps that way) and the index of
(x2, y2) among the first n tiles around (x1, y1), neighbor_offset's order
(0x005f3f50, `(x1, y1, x2, y2, n)`, its distances wrapped
always, through 0x005e6d20).

### Armies

An army is a unit whose type has the army ability (0x12, C3X's UTA_Army).
Its units are the units on its tile whose `container` is its id: the
queries walk the tile's stack (`get_unit`, then `tile_units_get` and its
inlined copies, `civ3/include/civ3/game/unit.h`) for them, from the tile
`map_in_bounds` lets through (`army_type` tests the bounds itself and
gives -1 off the map). `army_type` (0x005bc6d0) gives the type they share:
the first one's type, -1 if another differs (0x005bc7d6) or there are
none; a unit counts if its container, looked up in the unit list, has the
army ability (`has_ability(0x12)`, which is the type's alone: so the
recursion ends) and is this unit, and the unit itself does not.

`max_move_points` (0x005be470) of an army is the fewest of its units'
plus a move (`road_movement_rate`, 0x005be569): the first unit's, then each
unit's that is no more than the fewest so far, which the code asks a
second time (0x005be52e), and for an army without units -1 plus a move.
Where that sum is -1 (a rate of 0 and a unit of -1), and for a unit that is
no army, the type's for its owner. `max_hit_points` adds its units' up, and
the strengths take their mean (above).

### Sight

`can_see_tile(x, y)` (0x005ba010) takes the distance (half the sum,
above) first. A sea unit (`unit_class` 1) in `state` 1 or 0xf sees a
water tile (`is_water`) up to 3 away whose `landmass` is its own tile's.
Past 2 it sees nothing else; within 2 a unit with radar (ability 5, its
own or its army's type's) sees the tile, and the others as its tile's
`unknown_68` says: bit n for the n-th of the 25 tiles around it
(0x005ba197, 0x005ba1af), its line of sight **[likely]**.

`is_visible_to(player, p)` (0x005bb650): the owner sees its units; a unit
in an army is seen as its army is (`p` passed on, its only use), one whose
army is not in the unit list always; a unit not invisible (ability 7, its
or its army's type's) is seen by every player, an invisible one by no
player -1. Otherwise by a player of the GAME object's alliances whose
civilization's alliance (its race, `Player+0x20`) is the owner's, when the
owner's is not 0 (0x005bb743, three lookups); by one whose `contact` with
the owner has bit 6 (0x005bb7be; C3X's LCF_HAVE_MILITARY_MAP); and by one
with a unit on the 24 tiles around it (neighbor_offset 1 to 24, wrapped
once inline, in bounds) that detects the invisible (ability 0x16, its own
or its army's type's) and `can_see_tile` it.

### What they keep

The game's date is copied from a stack temporary that nothing sets in full
(`docs/re/stack.md`, "What the reads change"), and in the stack audit's runs
it holds bytes of the frames of `has_ability`, `max_move_points`,
`max_hit_points` and the type's `max_move_points`. Nothing reads
those bytes (`docs/re/stack.md`, "Loading the date's bytes"), so these keep
no frame, as the other queries keep none: they call from their entry esp,
or below the walks' `next` and `is_visible_to`'s dx and dy, locals whose
addresses they pass on, where the original's frames have them. From #116 to
#131 they wrote the original's frame bytes as they returned, and their
callers called them at the original's depths with the callee-saved
registers the original holds there. `escortee` keeps edx's top half, which
it leaves alone.

## Moving and transport

Whether a unit can step to a neighbouring tile, and how units board and
leave transports, `native` (`civ3/game/unit_moves.cpp`,
`civ3::units`), all thiscall. The path search's cost asks
`can_pass_between`; the unit's move asks `can_move_to_adjacent_tile`.
A unit aboard a transport has the transport's id in `container`, as a unit
in an army has the army's: what a unit carries is the units on its tile
whose `container` is its id.

| Function | Address | What |
|---|---|---|
| `can_pass_between(x, y, to_x, to_y, transport)` (`Unit_can_pass_between`) | 0x005ccbb0 | (`ret 0x14`) below |
| `can_move_to_adjacent_tile(direction, amphibious)` (`Unit_can_move_to_adjacent_tile`) | 0x005b5cd0 | (`ret 8`) below |
| `can_load(passenger)` (`Unit_can_load`) | 0x005c5bd0 | (`ret 4`, al) whether `passenger` can board this transport: below |
| `select_transport(x, y, ask)` (`Unit_select_transport`) | 0x005c5f70 | (`ret 0xc`) a transport on (x, y) it can board, or 0: below |
| `can_disembark_anything(x, y)` (`Unit_can_disembark_anything`) | 0x005c5160 | (`ret 8`, al) whether one of the units it carries can go ashore at (x, y): below |

What they call stays recompiled: the unit's capacity (0x00437f20, PRTO `capacity`, one more for an army whose owner has a small
wonder with flag 4, `count_wonders_with_small_flag(4, 0)`), the units it
carries (0x005be9e0: each unit on its tile whose `container`
is its id, and what that one carries, recursively), the first unit on a
tile (0x00467be0, cdecl `(x, y, &next)`, -1 off the map), what
a unit finds at a tile (0x005b8e10, `(record, x, y)`: the
place, `occupier_at(x, y, owner, 0)`, the owner of its city, colony or camp
(`city_owner_at`, `building_owner_at`, or 0 for a camp, `has_camp(0)`, else
-1) and the first of those two not -1; it returns 1 off the map), and the
popup (C3X's `PopupForm_set_text_key_and_flags`, `PopupSelection_add_item`
and `show_popup`).

### can_pass_between

What stops the step from (x, y) to the neighbouring (to_x, to_y), 0 for
nothing. In order:

- 0 where `city_owner_at(to_x, to_y)` is its owner, and for an air unit
  (PRTO `unit_class` 2).
- A sea unit (class 1): where both tiles are water and (to_x, to_y) is a
  diagonal step (`map_neighbor_index(x, y, to_x, to_y, 9)` 2, 4, 6 or 8),
  the two tiles it passes between, neighbours n - 2 and n (mod 8) of (x,
  y), wrapped (`map_wrap_x`, `map_wrap_y`): 2 unless one of them is on the
  map and water. Then with `transport` and `can_disembark_anything(to_x,
  to_y)` the destination may be land; else 2 unless it is water. Then 4
  where its TERR record (`impassable`, 0x7a) is impassable, or
  `has_ability(0)` (wheeled) and `impassable_by_wheeled` (0x7b), else 0.
- A land unit (class 0 or any other): 3 where the destination is water,
  unless `transport` and `select_transport(to_x, to_y, 0)` finds one. Where
  the terrain is impassable, or the unit's type or its army's
  (`army_type`, the type's test inlined) is wheeled and the terrain
  impassable to wheels, 0 if both tiles have a road (`has_road(0)`), else 1.
  Otherwise 0.

### can_move_to_adjacent_tile

Why the unit cannot step to its neighbour in `direction` (neighbor_offset's
index), 0 if it can. The target is wrapped (`map_wrap_x`, `map_wrap_y`) and
looked at through 0x005b8e10: off the map, 0x10. Then:

- 2 without moves left: `clamp_int(max_move_points() - moves_used, 0, 9999)`.
- Where a city, colony or camp of another player is there: 3 for a unit
  without attack, 4 for one not of land; from water, 5 unless it is
  amphibious (6) with attack, and has not attacked this turn (`status` bit
  2) or has blitz (2) or `amphibious` is set. A unit that has attacked
  without blitz: 8 at a city, or without hidden nationality (0x11, its
  type's or its army's). A unit that may attack, of hidden nationality, at
  a city of a player (above 0) it is not at war with (`at_war`, players'
  0xd30): 0xa.
- Where units of another player are there: 7 for a unit without attack. A
  land unit on water that is not amphibious with attack, or that has
  attacked with blitz: 6 if one of the units there of another owner has
  defence (`defence_strength`). Then 8 if it has attacked without blitz,
  unless it is amphibious with attack and has not attacked.
- `can_pass_between(x, y, to_x, to_y, 1)`: 1, 2, 3 and 4 give 0xc, 0xd, 0xf
  and 0x11 (a switch table, 0x005b61d0).
- Else 9 for a unit not of hidden nationality going where the first of the
  holders is a player above 0 it is at peace with, and 0 otherwise.

### can_load, select_transport and can_disembark_anything

`can_load(passenger)` is false for the transport itself, and without room:
its capacity less what it carries, at most 0 (the original asks it twice:
below 0, then at most 0), for a transport that is itself aboard something
(`container` not -1). A passenger that carries units itself (its capacity,
inlined, not 0) must be an army and the transport not, with room for it
and what its units carry (each unit on the passenger's tile in it, one and
what it carries). Then the passenger's class must be the air units' where
the transport's type (or its army's) carries only aircraft (8), else land.
An army transport takes only its own class, and units with attack and
defence. A transport of only foot units (0xe) takes land units that are
foot units (1), one of only tactical missiles (0x18) only units whose type
or army's is one (0x17), and a tactical missile boards only such a
transport.

`select_transport(x, y, ask)` walks the units on (x, y) (`tile_at`) of its
owner that it can board (`transport.can_load(this)`), and returns the
first; with `ask` it counts them, and for the player at the screen (the
main screen's `Player_CivID`, 0x009fd4bc) shows the
popup SELECT_TRANSPORT of `script.txt` with a choice for each, "name
(label n)": the unit's name or its type's, the text label of a unit's room
(the 0xc5th) and the room left, with the unit's id. It
returns the first found for one, or for another player, else the unit of
the id the popup returns (unchecked but by the unit list's lookup).

`can_disembark_anything(x, y)` is false where (x, y) is on the map, the
unit's type (or its army's) carries only aircraft and the tile has no city.
Otherwise it walks the units on its own tile that it carries: true for one
if (x, y) is off the map or its own place; else, onto terrain that is not
impassable (nor impassable to it on wheels), with moves left, true where
no one holds (x, y) (`holder_at(x, y, -1, 1)`) or its owner does, or for an
amphibious unit with attack that has not attacked or has blitz.

### Registers and frames

They keep no frame ("What they keep"): they call from their entry esp, or
below the locals whose addresses they pass on, where the original's frames
have them (`can_pass_between`'s corner offsets, `can_move_to_adjacent_tile`'s
dx and the holders that `unit_holders_at` fills, `select_transport`'s walk
slot and the free room's text). It asks a transport's room as what it
carries, then its capacity. Where the original
keeps a walk's next slot in an argument slot (x's, the passenger's, the
flag's), the hand-written walk keeps it there; the other values the
original keeps in its argument slots (a corner's y, the army's type, the
room's class, the first transport) are in the frame its `ret` pops, which
nothing reads.

## Commands

Whether a unit can carry out a command, and the queries under it (#178),
`native` (`civ3/game/unit_commands.cpp`, `civ3::units` and
`civ3::biq` in `civ3/include/civ3/game/unit.h` and `biq/unit_type.h`). A command is an action of the unit
types' `actions` (`UnitType::Actions`): its word in the top 4 bits, its bit
below (C3X's `Unit_Command_Values` name them). All are thiscall on the
unit; names with `Unit_` are C3X's.

| Function | Address | What |
|---|---|---|
| `can_perform_command(command)` (`Unit_can_perform_command`) | 0x005c1ad0 | (`ret 4`, al) below |
| `can_upgrade()` (`Unit_can_upgrade`) | 0x005c0620 | (al) not in an army (its `container`'s army ability); in a city (`city_at`) where `city_upgrade_type(type)` (0x004c0690, recompiled) is not -1; `upgrade_cost` no more than the treasury (`gold_rest` plus `gold_key`); and a city again whose improvements count one with the flag of its class (`city_count_improvements_with_flag`: 2 land, 0x20000 sea, 0x40000 air, none of another class) |
| `upgrade_cost()` (`Unit_get_upgrade_cost`) | 0x005c04d0 | (eax) 0 outside such a city; else RULE's `upgrade_cost` times the cost of the type it upgrades to less its own (`player_unit_cost(type, 0)`, the upgrade's first), halved (`/ 2`, toward 0) where its owner has a wonder of flag 0x40 (`count_wonders_with_flag`), and for an owner not among the game's `human_players` (by `players_id`'s bit) divided by 8, 6 or 4 at a difficulty above 4, 3 or 2; never below 0 |
| `can_rescue_captive()` | 0x005c0960 | (al) the Rescue Princess action (0x10000200): a unit without a captive (`captive_race` -1) on a tile with a unit of ability 0xd, which it rescues where the GAME section's `capture_any_flag` is set; else, with the game's flag 0x20000, where that unit's civilization's alliance (`civ_alliance`) is the unit's, or of no alliance where the races are the same; else where the races differ |
| `can_hurry_production(city, strict)` (`Unit_can_hurry_production`) | 0x005c00a0 | (`ret 8`, al) of `city`, or the city it is in for none: an improvement order (`city_get_order`); a great leader (ability 0x13) of no kind hurries a wonder, small wonder or spaceship part, a military one anything but a great wonder, one of the type or army's ability 0x13 that is scientific anything; `strict` refuses an ordinary improvement whose cost (`player_improvement_cost`) is below 100 (military) or 200 (scientific) |
| `can_airlift()` (`Unit_can_airlift`) | 0x005c4f60 | (al) from a city with an airport (flag 0x40000) that has not airlifted this turn (`status` bit 2), or a tile with an airfield whose airbase (the airbases' list by the tile's building id) has not (its byte at 0x30) |
| `can_airdrop()` (`Unit_can_airdrop`) | 0x005c14b0 | (al) an aircraft that carries something (the units on its tile whose `container` is its id and what they carry), or another unit that has not moved (`moves_used` 0) in a city with an airport or on an airfield with its airbase |
| `check_airdrop_target(x, y)` | 0x005c33a0 | (`ret 8`, eax 0 or 1) not water its owner has explored, nor a tile that the tile search (`path_finder_find(1, x, y, owner, id, 0, 0xfffe, 0, 0)`) finds |
| `check_airlift_target(x, y)` | 0x005c3460 | (al) an airfield its owner owns, or with the path finder's building flags 0x40000 a tile the search 0x1002 finds |
| `check_precision_strike_target(x, y)` | 0x005c37b0 | (al) a tile the search 2 finds; the search's argument is 0xfffe whether the unit has ability 3 or not (`neg al; sbb; and 0xfffffe00; add 0x200; or 0xfffe`) |
| `in_rebase_range(x, y)` (`Unit_is_in_rebase_range`) | 0x005c3860 | (al) the distances in x and y (the short way round where the map wraps), summed and halved, no more than six times its type's `operational_range` (500 for one below 1) |
| `check_rebase_target(x, y)` | 0x005c3900 | (al) in that range by the map's `distance_x` and `distance_y`; then an airfield its owner owns, or a tile the search 0x403 finds |
| `find_telepad(x, y, ask, out)` (`Unit_find_telepad_on_tile`) | 0x005c3c80 | (`ret 0x10`, al) "Teleporting" below |
| `find_teleport_target(out_x, out_y)` | 0x005c3aa0 | (`ret 8`, al) "Teleporting" |
| `can_carry_by_telepad(traveller)` | 0x005c4e70 | (`ret 4`, al) "Teleporting" |
| `can_stealth_attack(target)` (`Unit_can_stealth_attack`) | 0x005b64c0 | (`ret 4`, al) of a target unit: a land unit not against water, and from water only an amphibious one with an attack that has not attacked (`status` bit 2) or has blitz; then the target's type, or the type it is a strategy of (`base_type`), among its type's `stealth_targets` |
| `unit_type::has_action(action)` | 0x00437730 | (eax 0 or 1) the action's bit in the type's word of `actions`, read at the word's index unchecked |
| `int_list::contains(v)` | 0x005e4cd0 | (al) one of an `IntList`'s ints is `v` |

`can_perform_command` asks, in order: the moves left (`max_move_points`
less `moves_used`, clamped to 0 to 9999) above 0; the action's bit in its
type's word (read unchecked for a word past the five); the unit on the
map (`in_bounds`). Then, by word:

- **orders** (0): the seven bits from 1 to 0x40 are true;
- **special actions** (1): load (1) a transport there for it
  (`select_transport(x, y, 0)`); unload (2) something it carries, off the
  water, not an army; airlift (4) `can_airlift`; pillage (8) and bombard
  (0x10) not after an attack without blitz, pillage of a tile without a
  city or colony whose overlays (`get_overlays(0)`) have 0x1000001f, bombard
  from land, by a ship or by a tactical missile (ability 0x17, the type's or
  its army's); airdrop (0x20) `can_airdrop`; build army (0x40) a great
  leader of no kind or a military one in a city, whose owner's cities are at
  least RULE's `cities_per_army` times its `unknown_188` (a word, its
  armies **[likely]**) plus one; hurry (0x80) `can_hurry_production(none,
  0)`; upgrade (0x100) `can_upgrade`; rescue (0x200) `can_rescue_captive`;
  teleport (0x8000) below; sacrifice (0x100000) of a player's unit, without
  ability 0xd and with hit points left, whose owner knows a tech of flag
  0x100000 and is not of its race, in a city; science age (0x200000) of a
  scientific leader in a city whose owner is not in a scientific age
  (`player_in_science_age`, `docs/re/players.md`);
- **worker actions** (2): a colony (1) and a city (2) where the map's
  tests (0x005d7080 and 0x005f3160, recompiled) give 0; the jobs
  (`player_can_do_worker_job(job, x, y, 0)`, #181): road 3, railroad 4,
  fortress 2, mine 0, irrigation 1 (with the job's tech first), clear forest
  6, clear jungle 7, plant forest 5, clear pollution 8, airfield 9, radar
  tower 0xa, outpost 0xb, barricade 0xc; automate (0x800) for an owner with
  cities; join a city (0x1000) that needs no improvement to grow
  (`requires_improvement_to_grow` -1) and whose `yields[3]` is not below 0;
- **air missions** (3): bombing (1) not after an attack without blitz;
  recon, intercept and rebase (2, 4, 8) true; precision bombing (0x10) not
  after an attack without blitz, for an owner that knows a tech of flag 0x80;
- **the mix** (4): the automatic orders, mostly a worker job's tech and its
  resources (`player_has_resources_for_job`) or another command again: 1
  sentry (0x40); 2 auto-bombard (0x10000010), 0x1000 and 0x2000 automatic
  bombing (0x30000001, 0x30000010), each for a unit whose type or army has
  neither ability 0x10 nor 3; 4 the road's or else `unit_can_build_road_to_tile`
  (0x00467c70); 8 and 0x10 the road's and the railroad's; 0x20 either, for
  an owner with cities; 0x40 the nearest city of its owner on its landmass
  (`find_nearest_city`) that needs no improvement to grow, near fresh water
  (0x005d8400) or its owner's tech of flag 2, and irrigation's tech; 0x80,
  0x100 and 0x200 automate and clear forest's, jungle's or pollution's
  tech; 0x400 and 0x4000 automate and a nearest city; 0x800 automate; 0x8000
  for an owner with cities, a go-to (0x10) or a rebase (0x30000008); 0x10000
  true.

Any other command, or word, is false. The command's argument slot holds
the unload's walk and the teleport's result. The tile search, the worker
jobs and their resources, the map's tests, the upgrade's type and a city's
telepad stay recompiled; the `overrides` suite stubs them, with the unit
costs, the improvement costs, the nearest city and the popups.

## Moving

A unit's orders, its path's next step, its step to a neighbouring tile and
its move onto a tile, and what an attack on another player's units brings
(#179), `native` (`civ3/game/unit_move.cpp`, `civ3::units` in
`civ3/include/civ3/game/unit.h`). All are thiscall on the unit.

| Function | Address | What |
|---|---|---|
| `set_state(state)` | 0x005b3040 | (`ret 4`) below |
| `pop_next_move()` (`Unit_pop_next_move_from_path`) | 0x005b3290 | (al) the direction of `path[path_length - 1]`, `path_length` one less; 0 for an empty path, and for a person's unit (`human_players` by `players_id`'s bit) where the step's `trade_net_movement_cost` (flags 0x80000000, the terrain alone) is -1, which leaves the path |
| `may_declare_war(player, in_territory)` | 0x005b5600 | (`ret 8`) below |
| `confirm_war(player, tell)` (`Unit_confirm_war`) | 0x005b5790 | (`ret 8`, al) below |
| `update_sight(hiding, from_previous, redraw)` | 0x005ba1d0 | (`ret 0xc`) below |
| `attack(x, y, player, direction)` | 0x005b61e0 | (`ret 0x10`, eax) below |
| `move(x, y)` (`Unit_move`) | 0x005bd220 | (`ret 8`) below |
| `step(direction, fast, unused, no_ask)` (`Unit_move_to_adjacent_tile`, slot 0x4c) | 0x005b8fc0 | (`ret 0x10`, eax) below |

**`set_state`** does nothing for the state it has. Outside a network game,
any state but 0 for a unit without moves left (`max_move_points` less
`moves_used`, clamped to 0 to 9999, asked twice) that is in no transport
(`container` -1) and is not 0x1f, 0x20 or 0x21 becomes 0x22, which writes
nothing else (0x005b30b8). Otherwise `goto_x`, `goto_y` are -1 and
`path_length` 0; for state 0, a go-to (0x10) of the screen player's unit
ends its group's go-to when the unit moves with its group (`group_move`):
from the end of its `escortee` chain, each unit of the group by the
escorters' walk (0x005b21e0, whose index is the frame's top local) leaves
it (`unit_leave_group`, or in a network game the message 0x004736b0); then
`battle_animating` is set around `main_screen_show_tile` (not in a network
game) and `animator_run` of the tile effects, and the state is 0. For
state 0 otherwise the animation's `queued_kind` is 1 where `unknown_24d` is
set, else 0 with the animation's 0x24 set to 1. `job_progress` is 0 and
`job` -1 after either, and the state is written.

**`may_declare_war`** does nothing for a player below 1 or the unit's own.
A unit whose type or army has hidden nationality (ability 0x11) declares
nothing; else its owner declares war on the player (`player_declare_war`,
0x00501f20, recompiled, `(player, 0)`) unless the game is a network one and
the owner a person, and with `in_territory` each other player in the game
(`player_bits`) whose treaty with the player (the player's `treaties`, bit 4
or 1) is an alliance [guess] declares war on the owner, `(owner, player +
2)`. Either way the player's fifth field of its relations with the owner
(`players_relations_5`) counts one more (0x005b577d).

**`confirm_war`** refuses (false) a war on a player whose treaty with the
owner has bit 4, and with `tell` the screen player, if either of the two,
hears of it at the unit's tile (NOALLIANCE_AGGRESSION, after the main
screen's redraw of the tile, 0x004e6c30). It allows (true) without asking a
unit of hidden nationality, no player (below 1), its own owner, a war
already (`players_at_war`), and an owner other than the screen player.
Else the screen player answers DECLARE_WAR, a popup on the stack (at the
frame's top, 0x26c0 below the entry), of the player's adjective and the
owner's leader's title (0x0053aa50 by the owner's government and leader's
gender, 0x0055a370; the title is one of the government's at random,
through `rand`); a refusal is false, an acceptance true, sent to the other
players in a network game (0x00473d00). The popup's destructor is inlined
as the palace's (`civ3/game/player_production.cpp`) but for one list's
member destructor, which it calls (0x004233d0).

**`update_sight`** works on the 49 tiles within 3 of a place
(`neighbor_offset` 0 to 0x30, wrapped). Without `hiding`, a unit in no
transport adds its owner's sight (`sight_see_by_units`) of the tiles around
it that it sees (`can_see_tile`); then, for each tile around it, or with
`from_previous` around `previous_x`, `previous_y`, that its owner sees (the
tile's visible bits of `players_id`) but it does not, the owner loses its
sight (`sight_unsee_by_units`) unless another of its units on a tile within
3 of it sees it. With `hiding` the same check takes the tiles around it
that it does see. `redraw` sets the byte at 0x00a281c5 for the screen
player's unit. `move` calls it with (1, 0, 1)
for a move off the map, before the move, and (0, 1, 1) at its end.

**`attack`** first lets `may_declare_war` judge the player, in its
territory where the tile's territory is the player. A barbarian unit
(owner 0) attacking the screen player tells it once per tribe
(BARBARIAN_ATTACK, the tribe's name from the first RACE record's names,
the screen player's byte of `players_unknown_50` set). In a network game
it stores the direction, place and player at 0x230 to 0x238 and 0x254,
sends its animation and queues the attack (a person's, 0x0047a780, which
then fights it, 0x00469b70) or sends it (a computer's on the host,
0x00475c20), and returns 1. Otherwise its stealth attack picks a target
(0x005b6820, into a local; a debug
string where it does) and `fighter_fight` fights; a win returns what
0x005b8b50 gives (the defender's capture or the attacker's advance, 2 or
3 [guess]), a loss 0 where the attacker died (its hit points left at most
0), with the palace's upgrade 0x10000000 for the defender where the tile
has a city, and 3 where it lived, with the upgrade 0x4000000 for the
attacker's owner, not the barbarians, at difficulty 0 or 1.

**`move`** does nothing for the unit's own place. It writes `previous_x`,
`previous_y`, `x`, `y`, `job_progress` 0 and `job` -1. The animation's
place (0x18 and 0x28, x * 64 + 64 and y * 32 + 32) follows, unless the
network game's queue of moves holds the unit (`mp::move_queued`), or for
a unit without the animation's byte 0x111 outside a network game. An army
idles its top defender's animation. On the map, the unit leaves its old
tile's list of units (the tile units' slots: a unit missing from it leaves
the tile with no units); a city whose area that tile is in and that sees
the unit as an enemy (`player_is_enemy_unit`) is told (its vtable's 0x38);
an army or transport (its type's `capacity`, one more for an army whose
owner has a small wonder of flag 4) takes the units whose `container` is it
along (`set_state(1)` but for a sentry, then `move`); a unit whose
transport is elsewhere leaves it (`unit_disembark(-1, -1)`); a military
unit (attack or defence) under a government with military police
(`military_police_limit` above 0) has the city it leaves recompute its
happiness. On the new tile the unit goes first in the list (in a free slot,
or after the last, the list grown where full), an enemy city whose area it
is in stops working the tile and is told, the city there recomputes its
happiness as above, and then:

- a colony of another owner is taken: the aggression counted
  (`player_count_aggression(owner, 2)`), the colony's owner told if at the
  screen (COLONY_BARBS of a barbarian's tribe, COLONY_CIV with the nearest
  city of the colony's owner on the landmass, or the label 0x7ec's text, and
  the taker's noun), the colony removed;
- an airfield, radar tower or outpost of another owner at (x, y): the
  aggression counted; the airbase passes to the owner where it knows the
  airfield job's tech (TFRM 9), else is removed; the radar tower and the
  outpost are removed (0x005d6360, 0x005d6430, the map's);
- a camp, for a player's unit: `player_capture_camp`, the palace's upgrade
  0x4000000 at difficulty up to 4, and the screen player's unit with the
  animation's byte 0x111 plays kind 9 facing its 0x20;
- a goody hut, for a player's unit: `player_take_goody_hut`;
- a flag (`captive_race` not -1) brought to its owner's capital where the
  game's flags have 0x4000, or to a victory location where they have
  0x20000: the replay's entry 8, WE_CAPTURE_FLAG or WE_RETURNED_FLAG for
  the owner at the screen, THEY_CAPTURE_FLAG (unless the GAME section's
  `capture_any_flag`) or THEY_RETURNED_FLAG for the flag's civilization's
  player at the screen; the game's gold for a flag (`unknown_36c`) added to
  the treasury, split anew by `timeGetTime` as the treasury always is, the
  score `unknown_340[10]` added to the owner's 0x11cc and 0x11d8, and with
  the setup's rule at 0x009c5b3c the flag's unit spawned at its
  civilization's capital (0x0056afb0); then no captive.

Last, the sight (`update_sight(0, 1, 1)`).

**`step`** returns 0 for a step made, 1 for none, 10 against an ally. With
`fast` it needs the game's `unknown_514`, and a step costs at least 1. A
network game's unit with its 0x22c set, a unit of ability 0xa (type or
army), no direction and a tile off the map give no step. It looks at the
neighbour: who occupies it (`occupier_at`), holds it (`holder_at`) and its
city. A sea unit onto land without a city sets down what it carries
(0x005c5420) and returns that; a land unit onto water boards a transport
(`select_transport`, asked of the screen player outside a network game
unless `no_ask`), or makes no step. Against another's units: the scenario's
alliances (`civ_alliance` of the owners' races) of an ally return 10, else
it attacks (`attack(x, y, holder, direction)`), and a network game's
counts as a step; 3 costs a road's move (`scenario_road_movement_rate`)
and leaves the unit, 2 goes on to the step, any other ends it. Onto a
holder that is another's: the alliances again, then `may_declare_war`. The
step: the zone of control between tiles of the same kind
(`fighter_apply_zone_of_control`); the cost (`trade_net_movement_cost`,
flags 0x80000080), where -1 the unit's reason not to step
(`can_move_to_adjacent_tile`) ends it, else all its moves; after an attack
at least a road's move. A land unit coming ashore uses all its moves. The
screen player watches it where the unit is visible to it
(`unit_is_visible_to`), the debug bits show all (a network game clears
0xc), it sees the unit's tile, the unit is in contact with it, or it sees
the neighbour; then the game's preferences for the unit's class
(`game_preferences_for`) give whether it animates and follows: bits 8 and 4
for its own unit with no orders not fast, 9 and 5 for its own otherwise,
0x18 and 7 for an enemy's, 0x17 and 6 for another's. Caps lock
(`GetKeyState`) against shift (`GetAsyncKeyState`) turns following off; a
unit moving with its group of escorters does not animate. The animation:
`queued_kind` 0, the animation's 0x186 set, the main screen at the old
tile, the bytes 0x24f (it comes into sight) and 0x250 (it goes out of
sight), the effects' battle start, the move's animation (`unit_animate_move`,
the follow flag in the holder's dword) or in a network game the queue of
moves (`mp::queue_move`), then idle. A city of another's at the neighbour
is taken there (`player_capture_city(city, unit, 1, 0)`, which may end it
with 0), else the unit moves (`move`). After an animated step the screen
follows: a person's own unit at the screen with a step that cost nothing
and no go-to or automation, or a computer's whose moves are spent, a
tile with units or one the screen player does not see, runs the effects.
The unit's vtable 0x28 gets the neighbour, and a unit that can do command
0x20000002 on the main screen's view redraws the map. A transport boarded
holds the unit (`container`, `set_state(1)`, an army's `add_to_army`).

The tester's worlds (`tools/recomp/tests/unit_move.py`) are the commands'
with units as large as the game's and what the moves read beyond them;
the code that the moves call outside them (the declaration of war, the
network game's messages, the popups, the camps, huts, colonies and
airbases, the leader's title) is stubbed.

## Huts, camps and captures

What a unit finds on a tile it enters and what it takes off one (#180),
`native` (`civ3/game/unit_finds.cpp`, `civ3::players` and
`civ3::units`); the buildings' removals are the map's (`docs/re/map.md`,
"The buildings' removals"). The players' are thiscall on
the player, the rest on the unit.

| Function | Address | What |
|---|---|---|
| `hut_kind()` | 0x0055b7d0 | (eax) the kind of a hut's outcome, below |
| `hut_outcome(x, y, kind, done, unit)` | 0x0055b8b0 | (`ret 0x14`) below |
| `take_goody_hut(x, y, unit)` | 0x0055c6b0 | (`ret 0xc`) nothing for the barbarians; else the tile's hut off (`clear_flags(0, 0x20, -1, -1)`, the main screen's redraw of it where it is on the screen and explored), the outcome of `hut_kind()`, or of a city (2) for no unit, with `done` the x argument's slot cleared; the screen player's advisor closed after |
| `capture_camp(x, y)` | 0x00565a00 | (`ret 8`) 25 gold, split as the treasury always is; the screen player hears CAPTURE_BARBARIAN with the tribe's name (the first RACE record's names, 0x18 bytes each, by the tile's `get_barbarian_tribe()`) and sound 6; the camp off (`clear_flags(0, 0x80, -1, -1)`), the game's byte of the tribe (0x70 on) cleared, the tile's tribe -1, and the map redrawn where its tile is on the screen and explored |
| `spawn_at_capital(type)` | 0x0056afb0 | (`ret 4`) in a flag game (`Game::flags` 0x24000) of a player in the game, a unit of the type at its capital (`player_spawn_unit(type, x, y, -1, -1, 0, 0, -1)`), or without cities player+0x11d0 one more |
| `can_pillage(x, y)` (`Unit_can_pillage`) | 0x005b3ab0 | (`ret 8`, al) not after an attack (`status` bit 2) without blitz (type or army); a tile without a city or colony whose overlays (`get_overlays(0)`) have 0x1000001f |
| `destroy_tile_improvements(bombard, x, y, player)` (`Unit_destroy_tile_improvements`) | 0x005b4dc0 | (`ret 0x10`) below |
| `capture_units(x, y, player)` (`Unit_do_capture_units`) | 0x005b6ce0 | (`ret 0xc`, al) below |

**`hut_kind`** draws 20 (`random_int`), then takes the level of the
player's difficulty, one more for a civilization without trait 2 (its
`has_trait`, vtable slot 0); a level outside 0 to 8 gives nothing (3).
Seven tables of nine levels (0x0072c844, `hut_odds`) give the
kind: below the first a city (2, unless the game's flags have 0x400),
then a tech (6), gold (0), a settler (4), a map (1), a unit (5), and past
the sixth the seventh table's kind itself (3 at level 0, else 7):

| Level | city | tech | gold | settler | map | unit | else |
|---|---|---|---|---|---|---|---|
| 0 | 2 | 9 | 12 | 15 | 17 | 19 | 3 |
| 1 | 2 | 8 | 11 | 14 | 16 | 18 | 7 |
| 2 | 2 | 7 | 9 | 11 | 13 | 15 | 7 |
| 3 | 1 | 5 | 7 | 9 | 11 | 13 | 7 |
| 4 | 1 | 4 | 6 | 8 | 10 | 12 | 7 |
| 5 | 1 | 3 | 4 | 5 | 6 | 7 | 7 |
| 6 | 0 | 1 | 2 | 3 | 4 | 5 | 7 |
| 7 | 0 | 0 | 1 | 1 | 2 | 3 | 7 |
| 8 | 0 | 0 | 0 | 0 | 1 | 2 | 7 |

The draw below each bound picks its kind; the bounds are cumulative.

**`hut_outcome`**'s kinds are the hut's outcomes: 0 gold, 1 a map of the
land, 2 a city, 3 nothing, 4 a settler, 5 a unit, 6 a tech and 7
barbarians. It first asks the nearest city of the player on the tile's
landmass (`find_nearest_city`, whose distance the barbarians' check
reads) and, with the game's flag 0x400, draws another kind for a city.
Then, as long as `done` is 0, it tries the kind; a kind whose conditions
fail draws another (`hut_kind`), and one that succeeds tells the player
(the main screen's hut message 0x004dcaf0, of the player, the place, a
tribe and the kind, with what it gave) and sets `done`. The tribe is the
first not in use (the game's bytes from 0x70) of the 15 of the
civilization's culture group (`culture_group` * 15), from one drawn, or
0x4b. The kinds:

- **gold**: not on a tile with a resource; 25 gold, 50 from the 50th turn;
  the tile gets RULE's money resource where there is one (the map's count
  of it one more); sound 6;
- **map**: the tiles 1 to 0x4c around it of its landmass or of coast
  (terrain 0xb), each revealed one time in four (`sight_reveal_tile`);
  the sight redrawn; sound 3;
- **city**: a civilization of trait 2 only, with cities, but no more than
  the game's cities over the other players in it (a game of one player
  divides by 0), the dword at 0x009c34ec (set by `find_nearest_city`) at
  least 4, a site the game allows (0x00442480), and no flag 0x400; the
  player's new city there (0x005663c0, `Leader_create_city`,
  `docs/re/cities.md`, "Founding a city"), sent in a
  network game; from the 51st turn a draw of 4 people more; sound 3;
- **nothing**: the message alone;
- **settler**: for a player without units of AI strategy 13 (both of its
  counts), and no more cities than the city's bound, RULE's first start
  unit there; sound 3;
- **unit**: the type the player's 0x0055f7b0 picks, there, its experience
  0; sound 3;
- **tech**: in the first era only; of the techs the player does not know
  of an era up to its own and at most 1, all of whose prerequisites it
  knows, the one researched is kept aside; the others whose prerequisites
  are at most 4 deep (0x00561620) score a draw of 100 plus the player's
  liking of it (vtable slot 0x54); the lowest, or else the one researched,
  is unlocked (`player_unlock_technology(tech, 0, 1, 1)`, or the network
  game's); sound 3;
- **barbarians**: for a civilization without trait 2 whose nearest city is
  at least 2 away, with cities and military units, a unit without ability
  4; on each of the 8 neighbours from the turn's direction (`(turn + k) %
  8 + 1`) that is land, held by no one, a basic barbarian of the tribe, the
  barbarians' (player 0), one time in what is left of 4; any at all, with
  sound 3.

**`destroy_tile_improvements`**: with `bombard`, a bombard whose roll
(`fighter_bombard_roll`) fails plays its animation (0x005caf80 with 0) and
tells the owner and the player at the screen (BOMBFAILED, BOMBARDFAILED,
and THEIR..., by the unit's class: air bombs). Otherwise the owner's
aggression against the player is counted (1), and of the tile's
improvements one kind goes: a barricade falls back to a fortress (the
overlays cleared of 0xf000001f and set again without bit 28 and with
0x10), else a railroad (bit 2), else the land improvements (bits 0 to 3),
else everything (0xf000001f), with the airbase, outpost and radar tower
removed. The owner sees the tile anew where it has explored it, the
animation plays (with 1), the owner and the player at the screen hear of a
bombard's success, and the player at the screen, if other than the owner,
of an improvement destroyed near its nearest city (HAVEARTYDESTROYED for a
bombard, HAVEDESTROYED). A bombard of a type that creates craters leaves
them (0x100) on a tile left without improvements.

**`capture_units`** returns whether no unit was captured. In a flag game
(`Game::flags` 0x24000) the units of `player` on (x, y) that carry a flag
(`captive_race`) give it up: on water to its civilization's capital (the
replay's entry 10, `spawn_at_capital`), on land as a unit of the flag's
type for `player` at the attacker's place, of the flag's race. Then each
unit of `player` there, unless the attacker's owner is `player`, that has
no defence or is an aircraft: for a player's attacker (not the
barbarians), on water a flag unit (ability 0xd) of a flag game goes to its
civilization's capital; in capture-the-flag (0x4000) a flag unit goes to
the attacker's owner's capital where the races match and the GAME section
does not let any flag be captured, else it is captured; in return-the-flag
(0x20000) one of another alliance (or race, without alliances) goes to its
owner's capital, else it is captured; a unit with no defence becomes as
many of RULE's captured units as its population cost, or, where the
attacker's owner can build its type and it is neither of ability 0x10,
an army nor a great leader, a unit of its type. A capture is shown where
the screen player sees the unit's tile and prefers to see captures (bit
0x400 of the class's preferences) and its art has the kind 10 (but for
the population's), as the network game's queued animation or played here
facing the attacker. Every such unit is then destroyed: a barbarian
attacker's flag goes home where the setup says so, its death is shown
(kind 6) where nothing was captured and it is not of ability 0x10 or 0x17,
the aggression is counted, and outside a network game it is despawned. A
network game queues each death after the next, the last with the
attacker's id and direction, or on the host without deaths sends the
capture. The screen player hears UNITCAPTURED, UNITSCAPTURED, UNITDESTROYED
or UNITSDESTROYED for its units, with the type's name for one, and
THEIRUNITCAPTURED or THEIRUNITSCAPTURED of its attacker's captures.

The tester runs them in the moves' worlds (`tools/recomp/tests/unit_move.py`)
with the players' vtables and eras, whole civilizations and techs, the
buildings' lists at the unit's place and around it, the stubs' new city
and unit; the game's code they call outside the hand-written (the new city
and unit, the main screen, the network game, the tech's unlocking) is
stubbed.

## Workers' jobs

A worker's jobs (#181) are `native`
(`civ3/game/worker_jobs.cpp`, `civ3::units`, `civ3::players`, `civ3::tile`);
the terrain's change and the makers
of the buildings are the map's (`docs/re/map.md`, "The terrain's change"
and "The buildings' makers"). The jobs are TFRM's indices
(`biq::WorkerJob::Job`): 0 a mine, 1 irrigation, 2 a fortress, 3 a road, 4
a railroad, 5 planting a forest, 6 clearing a forest, 7 clearing wetlands,
8 clearing pollution or craters, 9 an airfield, 10 a radar tower, 11 an
outpost, 12 a barricade. The map holds a record of 0x14 bytes for each from
0x44 (`MapJob`): the overlay bits it adds and takes off, those the tile
must have, its TFRM record, and -1 or not for whether it changes the
terrain.

| Function | Address | What |
|---|---|---|
| `job_rate(job)` | 0x005b33c0 | (`ret 4`, eax) below; `job` is not read |
| `job_turns_left(job)` (C3X's `get_worker_remaining_turns_to_complete`) | 0x005c66d0 | (`ret 4`, eax) below |
| `work_simple_job(job)` (`Unit_work_simple_job`) | 0x00461470 | (`ret 4`) below |
| `build_airfield()`, `build_radar_tower()`, `build_outpost()` | 0x005b3790, 0x005b3840, 0x005b38f0 | the owner's new building at the worker's place (`add_airbase(x, y, -1, 1)`, `add_radar_tower(x, y, -1)`, `add_outpost(x, y, -1)`), the map redrawn where the worker is on the screen (`main_screen_unit_on_screen`) and the screen player has explored the tile, and the worker despawned (`unit_despawn(0, 1, 0, 0, 0, 0, 0)`) |
| player's `can_do_worker_job(job, x, y, ask)` (`Leader_can_do_worker_job`) | 0x0055efa0 | (`ret 0x10`, al) below |
| player's `has_resources_for_job(job, x, y)` (`Leader_has_resources_for_job_at`) | 0x0055eeb0 | (`ret 0xc`, al) for a road always; else for each of the job's two resources (TFRM 0x4c) that is not -1, a city of the player's (by `owner`) linked to (x, y) (`trade_net_tile_connected`, 0x0057f130) that has it (`city_has_resource`) |
| tile's `set_flags_by(kind, mask, x, y, unit)` | 0x005da240 | (`ret 0x14`) for kind 0, the unit's job's end for the airfield's, outpost's and radar tower's bits of the mask, in that order; then the tile's `set_flags(kind, mask, x, y)` |

**`job_rate`** is the owner's government's worker rate (GOVT 0x1c0), as a
float, half again (1.5) for a civilization of trait 5 (its `has_trait`,
vtable slot 0), stored as a float; then doubled where the owner knows a
tech of flag 0x40000 (`player_knows_tech_with_flags`), halved for a unit
of another race than its owner's, times its type's `worker_strength`, and
truncated (`_ftol`): at least 1.

**`job_turns_left`**: the cost is the job's TFRM `turns` (by the map's
record of the job) times the tile's `tile_movement_cost`; less the unit's
rate where it has moves left (`max_move_points` above `moves_used`); less,
for each unit on the tile on the job, its `job_progress`, and for each
other one its rate where it has moves left, whose rate adds to the rates.
The turns are the rest over the rates, plus 1, plus 2 where the division
leaves a remainder (`idiv`, which faults for rates of 0).

**`work_simple_job`**: on a city's tile the worker stops (`unit_set_state(0)`).
A computer's worker, or an automated one (`automated`), stops for enemies
near (`player_find_enemy_near(x, y, 1, !has_ability(0x11), 0, 1, 0, 0x31,
0)`, the flag a `sete cl` above what ecx held). Otherwise the turn's work:
`job_progress` plus its rate, `job` the job, `moves_used` its moves, and
the job's animation (0x004068e0) where the screen player is in the game.
Once the `job_progress` of the units on the tile on the job reaches the
cost (TFRM `turns` times `tile_movement_cost`), the job is done: those
units' progress is 0 and job -1, and units whose orders are the job's (job
+ 2) stop. Then, of the tile:

- a job its TERR record names (`worker_job`) changes the terrain
  (`change_tile_terrain` with the tile's slot 0x11c), a forest planted on
  tundra (base terrain 3) first a pine forest (features bit 21);
- a fortress or barricade on a building's tile removes its airbase
  (`airfield_remove(1)`), radar tower and outpost;
- planting or clearing a forest or wetlands takes the landmark off;
- the jobs but clearing a forest, wetlands or pollution set `unknown_24` 0;
- the job's bits to take off are cleared (`clear_flags(0, removes, x, y)`),
  clearing pollution taking the craters (0x100) where the tile has them and
  no pollution, and its bits to add are set (`set_flags_by(0, adds, x, y,
  unit)`), which ends the jobs of the buildings;
- a forest cleared for the first time (features bit 28 unset) gives RULE's
  forest shields to the first city of the owner's among neighbor_offset's 1
  to 20 that takes them (`city_can_take_outside_shields(0)`), up to its
  order's cost (`city_order_cost`, asked twice where the sum is not
  below), with status bit 0x10, and tells the screen player
  (HARVEST_FOREST, with the city's name and the shields); the tile gets
  bit 28 either way.

The map is redrawn where the worker is on the screen and the tile
explored, as the airfield's job, and the worker's animation idle
(0x004069c0).

**`can_do_worker_job`** first looks up the popup form (`get_popup_form`).
The job's own conditions: an airfield or outpost not in another player's
territory and allowed by the terrain (TERR 0x7c, 0x7e); a radar tower in
the player's own territory and allowed (0x7f); a mine where the tile's
mining bonus (0x005dbec0, C3X's `Tile_get_mining_bonus`) is not 0;
irrigation where its irrigation bonus is not 0 and fresh water is near
(`map_near_fresh_water(x, y, 1)`) or the player knows a tech of flag 2; a
road or railroad where its road bonus (0x005dbf10) is not 0; clearing
damage where the tile has pollution or craters; a fortress where the
terrain allows forts (0x7d); a barricade where it does and the tile has a
fortress and no barricade. Then for every job: no city on the tile; its
tech (TFRM 0x48) -1, or known, the tech count itself counting as not
known; none of the bits it adds on the tile already, all it needs there; a
job that changes the terrain in the player's or no one's territory and
named by the terrain's record; and the resources
(`has_resources_for_job`). Outside a network game, with `ask` and the
player at the screen, the player confirms (MIMIMI, `popup_show(0, 0)` not
0) each job's improvement that the job takes off (a job whose adds have
bits the tile has of the job's removes, its TFRM name as the text), or
else, building an airfield, radar tower or outpost by a colony
(`tile_has_colony`), the colony's warning (the text label 0xacc).

The tester runs them in the moves' worlds (`tools/recomp/tests/unit_move.py`)
with the TERR and TFRM records whole, the map's records of the jobs, the
units on the tile at work on a few jobs, base terrains that TERR records
have, and the buildings' lists of a few shapes; the world's tiles' slots
of the terrain's change (`set_terrain_at` a guest that sets the type, and
the base terrain for a land base or water, as the game's does) and the
game's code they call outside the hand-written (the animations, the
bonuses, the trade net's link, the makers and the buildings' constructors
and placements) are stubbed. Now and then the map's tiles are laid as a
checkerboard of four base terrains, where a change of terrain stays.

## Transport and air missions

A unit's transport and air missions (#182) are `native`
(`civ3/game/unit_air.cpp`, `civ3::units`), thiscall on the unit;
`try_flying_over_tile`'s walk has its next slot at 8 below the entry esp.
A network game sends most of their results instead
(`mp_send_unit_action`, 0x00473f80, with a kind), where the message is this
machine's: the unit's owner at the screen, or the host for a computer's.

| Function | Address | What |
|---|---|---|
| `load(transport)` (`Unit_load`) | 0x005c5110 | (`ret 4`) `container` the transport's id, `set_state(1)`, and into a transport of the army ability (0x12) as one of its units (`unit_add_to_army`) |
| `disembark(x, y)` (`Unit_disembark`) | 0x005c59b0 | (`ret 8`) below |
| `disembark_passengers(x, y)` (`Unit_disembark_passengers`) | 0x005c5420 | (`ret 8`, eax 0) below |
| `airdrop(x, y)` (`Unit_airdrop`) | 0x005c1920 | (`ret 8`) below |
| `airdrop_passengers(x, y)` | 0x005c1610 | (`ret 8`) the `airdrop` of each unit in the unit list whose `container` is the unit, then a pause of 500 (`animator_wait`) outside a network game where the main screen watches the unit at (x, y) (0x004ed120), and a road move's cost (RULE's `road_movement_rate`) |
| `land_airdrop(x, y)` | 0x005c16e0 | (`ret 8`) below |
| `airlift(x, y)` (`Unit_airlift`) | 0x005c5040 | (`ret 8`) the city it leaves marked airlifted (`status` bit 2), or the airbase on its tile (its byte 0x30); then `Unit_move` and its moves spent |
| `rebase(x, y)` (`Unit_rebase`) | 0x005c71c0 | (`ret 8`) below |
| `air_recon(x, y)` (`Unit_perform_air_recon`) | 0x005c74a0 | (`ret 8`) `status` bit 3, `recon_x` and `recon_y`; the owner sees neighbor_offset's 0 to 24 around (x, y) (`sight_see_by_air_recon`, wrapped, on the map); its moves spent. The offsets' dx is y's argument slot |
| `clear_air_recon()` (`Unit_clear_air_recon_visibility`) | 0x005c7570 | `status` bit 3 cleared; of the same 25 tiles around `recon_x` and `recon_y` (`map_wrap_x`, `map_wrap_y`), those where no other unit of the owner's has a recon out are unseen (`sight_unsee_by_air_recon`); `recon_x` and `recon_y` -1 |
| `precision_strike(x, y)` (`Unit_do_precision_strike`) | 0x005c7350 | (`ret 8`) below |
| `try_flying_over_tile(x, y)` (`Unit_try_flying_over_tile`) | 0x005c68a0 | (`ret 8`, al) below |

**`disembark`**: where (x, y) is on the map, not the unit's tile, and its
terrain impassable to it (0x005cd960: TERR 0x7a, or 0x7b for a wheeled
unit), without moves left (`unit_moves_left`), or held by another player
(`holder_at(x, y, -1, 1)`) that it cannot attack from the transport
(0x005cd860: amphibious, with an attack, not after an attack without
blitz), it stays. Otherwise onto a neighbouring tile it steps (vtable slot
0x4c, with the direction of `map_neighbor_index(.., 9)` and 0), or for its
own tile or off the map it leaves the transport there (`container` -1,
`set_state(0)`, `set_target` of its place). Either way a unit with hit
points left queues its animation's kind 1.

**`disembark_passengers`**: for the transport's owner at the screen outside
a network game, a DISEMBARK popup lists each passenger that could go to
(x, y) (as above, but with `unit_is_at`, 0x005cd830, for the place): a
fighting unit's experience level, and outside an army its hit points as
"(left/max) ", then its name or its type's and ".", the choice its id plus
2. None ends it, a unit disembarks alone, and all (1, or below) or any
other player sets down every passenger: while the transport can disembark
anything (`unit_can_disembark_anything`), each of its passengers
disembarks, or in a network game one the game is moving stops it, and its
move is sent. The labels' numbers are buffers of the frame, at 0xa0 and
0x50 below the entry esp.

**`airdrop`**: an aircraft flies over the tile first (`try_flying_over_tile`,
none on an interception) and drops its passengers (`airdrop_passengers`),
with its animation (0x005c8280) where the main screen watches it. Another
unit lands (`land_airdrop`), with its animation (0x005c8930) where its type
has the airdrop action (`actions[1]` bit 5), it is in no transport and the
screen watches. **`land_airdrop`** fails onto water or a tile held by
another (AIRDROPFAILED to its owner at the screen, and the unit despawned);
otherwise the screen player hears MADEAIRDROP of another player's drop,
with the owner's adjective, where it sees the tile now (or the game's debug bit 8, which a network game
clears with bit 2 first), and the unit moves there (`Unit_move`), its moves
spent.

**`rebase`**: the move and a road move's cost; outside a city and its
owner's airbase, the carrier at (x, y) it lands on (`select_transport(x, y,
1)`) takes it as a passenger (or a unit of its army), or a network game
sends the rebase (0x00476110), unless the owner is a person at another
machine or this one is not the host.

**`precision_strike`**: on a city only, with the war on its owner confirmed
(`confirm_war(owner, 1)`) outside a network game, or declared on a
computer's player in one (`player_declare_war`), then `may_declare_war`.
After a flight over the tile without an interception, its animation where
the screen watches, and a bombard of the city (`fighter_bombard_city`) of
its buildings where it has any (0x004b3220), else of its people, and a
second one on a draw of 0 in 32; the unit has attacked (`status` bit 2) and
spent a road move.

**`try_flying_over_tile`** returns whether the aircraft's mission ends:

- a city of an enemy of the unit (`player_is_enemy_unit` of its owner) with
  air defence (0x004c11e0) draws 100 against RULE's interception chance
  (0xbc, or 0xc0 for a stealth unit: ability 0x15 of its type or army); on
  an interception the aircraft spends a road move and draws its defence
  plus the air defence, and below its defence escapes (true), else is shot
  down;
- the four enemy units on the tile with the best air defence (type 0x134),
  kept in a vector of the game's (0x00ca6044): each draws its air defence
  plus five times the aircraft's defence times its experience level plus
  one, and at least the latter shoots it down;
- an enemy aircraft on air superiority (orders 0xf) with moves left, within
  half its operational range (at least 1, 0 for none; the path finder's
  0x0052c7a0) of (x, y), on RULE's chance, intercepts: the aircraft spends a
  road move, the interceptor its moves and its orders, and they fight
  (0x004a4520), or a network game sends the interception (0x00474c30).

Shot down, it is shown (0x005cb2a0) where the screen player sees the tile
and the unit (`unit_is_visible_to`), or with the debug bit, its owner at
the screen hears AIRSAMINTERCEPTED or AIRFLAKINTERCEPTED, and it is
despawned (or a network game sends the action, 5 or 9).

The tester runs them in the moves' worlds (`tools/recomp/tests/unit_move.py`)
with aircraft among the types, air defence and range, units on air
superiority and with air recons out, the RULE's chances and the game's
flak vector; the game's code they call outside the hand-written (the main
screen's watch, the city's improvements and air defence, the path finder,
the air combat, the animations and the network game's messages) is
stubbed, and the stub of `Unit_disembark` takes the unit off its transport,
as the game's does, so that a set-down ends.

## Upgrades, disbanding and the unit's turn

The rest of a unit's life (#183) is `native`
(`civ3/game/unit_life.cpp`, `civ3::units`, and `civ3::cities` for the city's
check), thiscall on the unit. `load_into_army` asks the unit's strength
before its best defender's (it queries both, and the order changes nothing). Where a function
ends with the unit's despawn, its arguments are those of `despawn` below.

| Function | Address | What |
|---|---|---|
| `upgrade(free)` (`Unit_upgrade`) | 0x005c0740 | (`ret 4`, eax) below |
| `disband()` (`Unit_disband`) | 0x005bc300 | below |
| `join_city(city)` (`Unit_join_city`) | 0x005b39d0 | (`ret 4`) for each of its type's `population_cost`, a citizen of its race where the city needs no improvement to grow (`city_requires_improvement_to_grow` -1, then `city_add_population(1, race)`); the map redrawn where it is on the screen and the screen player has explored its tile; despawn (all 0) |
| `cities::not_capped_or_starving(city)` (C3X's `is_not_pop_capped_or_starving`) | 0x005b39a0 | (stdcall, `ret 4`, al) the city needs no improvement to grow and its dword at 0x250 is not below 0 |
| `start_turn()` | 0x005c7700 | below |
| `can_heal_at(x, y)` (`Unit_can_heal_at`) | 0x005beb60 | (`ret 8`, eax 0 or 1) below |
| `heal()` (`Unit_heal_at_start_of_turn`) | 0x005bece0 | below |
| `hurry_production()` (`Unit_hurry_production`) | 0x005c0420 | in a city: status bit 4 (shields from outside), its shields the lesser of two asks of its order's cost (`city_order_cost`) or a third, the map redrawn for the screen player's city; despawn (0, 1, ...) |
| `start_science_age()` (`Unit_start_science_age`) | 0x005c03b0 | in a city, the owner's scientific age (`player_set_science_age(1)`, 0x0055c830: player 0x15d0 bit 0, 0x15d4 the turn plus 20) and SUMMARY_GOLDEN_AGE where the unit's id equals the screen player's number, as the original compares them; despawn (0, 1, ...) |
| `form_army()` (`Unit_form_army`) | 0x005bca20 | (eax) RULE's army unit (0x009c7290) at its place (`player_spawn_unit`), of its race; despawn (all 0) |
| `load_into_army(unit)` (`Unit_load_into_army`, `unit_add_to_army`) | 0x005bcc90 | (`ret 4`) below |
| `despawn(killer, count_loss, lose_aircraft_passengers, keep_landmass, keep_landmass_too, quiet, flag_home)` (`Unit_despawn`) | 0x005bbbc0 | (`ret 0x1c`) below |
| `wake()` | 0x005beb10 | its orders cleared (vtable slot 0x68), and a ship fortified (1) or on air superiority (0xf) sees anew (`unit_update_sight(0, 0, 1)`) |

**`upgrade`**: unless free, the cost (`unit_upgrade_cost`) comes off the
owner's treasury, split anew by `timeGetTime` as `player_set_treasury`
does. The new unit is of the type a city at its place upgrades it to
(`city_upgrade_type`, -1 without a city), spawned there; a fortified unit
leaves it fortified (with the animation's direction 3 and kind 7 for a unit
whose byte 0x38d is set), and it takes the name, the experience (0 to 2) and
the race, and spends its moves. Each passenger disembarks, and boards the
new unit where it can (`unit_can_load`, as a unit of an army for an army).
The old one is despawned quietly; the new one is returned.

**`disband`**: in a network game a unit without hit points stays. In a city
that takes shields from outside, a quarter of the unit's cost
(`player_unit_cost(type, 0)`), where above 0, goes to the city (status bit
4, up to its order's cost), told to the owner at the screen
(DISBANDSHIELDS with the name and shields). Its death is shown where the
owner prefers it (`game_preferences_for` of its class, bit 0x10) or in a
network game: queued for a person's unit, played outside a network game. In
a network game a person's unit keeps no hit points and stays; otherwise it
is despawned, the loss counted.

**`start_turn`**: byte 0x1ed cleared. A unit outside a transport is lost at
sea where its type sinks in the sea (ability 0xb) and its owner has no tech
of flag 0x2000 and no wonder of flag 1, on sea (0xc), or sinks in the ocean
(0xc) without a tech of flag 0x4000, on ocean (0xd): a draw of 2, of 4 for a
civilization of trait 7, of 0 sinks it (SHIPSUNK, the screen centred on it
first); a fortified unit without a population cost on jungle (8) catches
the disease on a draw of 0 in 1000 (UNITJUNGLEDISEASE). The owner at the
screen hears it and sees the death, or a network game queues it, and
outside a network game the unit is despawned. Otherwise a damaged unit that
has not moved (or has status bit 0) heals where it can, and a person's
fortified unit outside a network game, healed fully and in no transport,
wakes, but a land unit on water, a city or a colony. A ship fortified or on
air superiority sees anew, an air recon out ends, and the moves used are 0
and status bits 0, 1, 2 and 6 cleared.

**`can_heal_at`**: never for a ship on water or a unit on a tile another
holds (`holder_at`); in its own or no one's territory; elsewhere with
ability 0x12 of its type or of the army it is in, a right of passage
(`treaties` bit 1), or a small wonder of flag 0x100 of the owner's.

**`heal`**: nothing for a unit the network game is moving. Of all its hit
points with ability 0x12, else of the elite level's (the fourth EXPR record),
less one: all in a city with its class's healing building
(`city_count_improvements_with_flag` 2 for land, 0x20000 for sea, 0x40000
for air), else a half in a city; without ability 0x12 a quarter outside
one; with it a third in its own, no one's or a friend's territory and a
quarter elsewhere; with a small wonder of flag 0x100 and the ability, a step
more (two thirds, a half, a third). The damage does not go below 0.

**`load_into_army`**: the army's moves used are the larger of the two, the
unit's damage moves to the army's and its moves are 0; its attack (status
bit 2) the army's; the army's size one more. Its best defender
(`army_top_defender`) is the unit where it has none, or where the fighter
prefers the unit (`fighter_prefer_defender(.., 1)`) by defence times the
fortification bonus plus 100 times hit points (to 9999) over 100: the
army's or the unit's own bonus (`unit_fortification_bonus`), or for a
fortified land unit off water with moves left RULE's fortification bonus.

**`despawn`** takes a unit out of the game. A network game forgets it.
Unless `quiet`, a king (ability 0x1d) in a king's game (`Game::flags`
0x1800) enters the replay (7). The animator drops it, its group lets go of
it, and with `count_loss` the player of its race counts it lost to its owner
(their `relations[owner][17]`). In a flag game a flag it carries goes home
(replay 10 and `player_spawn_at_capital` of its race's player), on water
unless another player killed it with the GAME section's any-flag rule, or
on land with `flag_home` or for the barbarians, and otherwise stays as a
unit of the flag's type for its owner; a flag unit with `flag_home` goes
home the same way, but by its race as a player's index. Its damage is its
hit points, its escortee none; a kill in the games that score them
(0x26000) gives the killer a tenth of its cost times the game's rate (0x358)
in both of its counts (player 0x11cc and 0x15bc). Its escorters let go;
its passengers go down with it (with ability 0x12, an aircraft's with
`lose_aircraft_passengers`, a ship's at sea) or disembark. It moves off the
map (`Unit_move(-1, -1)`), the game's and the owner's unit counts are one
less, and its military count for a unit with an attack, a defence or a
bombard (without ability 3, or with it), or ability 0x10. The owner loses
one of its type (0x0055a020 and the count by type, and the army count for
an army), the animations forget it, its slot of the unit list is freed,
the main screen selects another where it was selected, and but with
`keep_landmass`, `keep_landmass_too` or `quiet` the owner's landmass is
updated (with a king in regicide, 0x800).

The tester runs them in the moves' worlds (`tools/recomp/tests/unit_move.py`),
with `move-city` for a city of the world; the game's code they call outside
the hand-written (the animator, the network game, the player's counts and
golden age, the city's growth and buildings) is stubbed; the fortification
bonus runs as the game's, so that the order of the army's queries reads
the same.

## The AI

The unit's turn (`take_turn`, slot 0x54) calls the dispatcher
(0x004611f0) for a unit of an AI, or a person's automated
one. It lets an escort follow its escortee (0x0044e8e0), asks
`Unit_ai_can_sacrifice` (0x005c32f0) twice for an AI's unit, and then
calls the barbarians' AI for a unit of player 0, or the move function of
the lowest bit set in the type's `ai_strategies` (PRTO+0x8c, C3X's names):
offence 0, defence 1, artillery 2, explore 3, army 4, cruise missile 5,
air bombard 6, air defence 7, naval power 8, air transport 9, naval
transport 10, naval carrier 11, terraform 12, settle 13, leader 14,
tactical nuke 15, ICBM 16, naval missile transport 17, flag unit 18
(inline: `set_escortee(-1)`, `set_state(1)`) and king 19. In
`conquests.biq` the Helicopter is the only air transport, the Army the
only army, the ICBM the only ICBM and the 36 civilizations' kings the
kings, so the strategies run only where an AI has such a unit.

What reaches the rarer ones (#212; the saves that showed them, edited
by hand, are gone since #293):

- The offence, defence and army AIs first send a unit carrying a captive
  (`captive_race` not -1) home in a flag game: with `Game::flags` 0x4000
  (Capture the Princess) through `Unit_ai_go_to_capital` (0x0044f040), with 0x20000 (Reverse Capture the Flag) through
  0x0044f760. A save of such a game holds a fifth array per
  entry in its HIST record (flags 0x26000, the reader 0x00542450), so the
  flags can't be set in a save without it.
- The air transport looks for an airdrop's target
  (`Unit_ai_eval_airdrop_target`, 0x0044b870) only while it
  carries a unit (0x005c14b0, `can_airdrop`, counts what it carries).
- The leader's AI (0x0045fed0) in a city hurries its
  production (0x005c0420, which uses the leader up) where
  `city_turns_to_build` (0x004bfd40) gives more than 10, and only
  otherwise asks `Unit_ai_can_form_army` (0x005bc980) and
  `Unit_ai_can_start_science_age` (0x005c0300). It passes that the
  address of a local it never set (0x0045ff66: `city_turns_to_build(local[1],
  local[0], 1)` through 0x004bfd20), whose dwords are what
  `Unit_ai_can_sacrifice` left: the unit's address, which `push esi` saved
  there, as the order's id, and the dispatcher's return address 0x00461231
  as its type, which is none of nothing, improvement and unit.
  So the cost is the unit's address, less the city's shields, and an AI's
  leader in a city hurries unless the city's shields reach the address. The
  rewrite has to keep that (#217).
- A person's city whose wonder another city has built (the game's built
  byte, `Game+0x4fc`) chooses again through its slot 0x50 (0x00436bb0) at
  its turn ("A building done", `docs/re/cities.md`).

### The land units' AI

`civ3/game/ai_units.cpp` (`native`, #217).

- **The dispatcher** (`unit_ai_dispatch`, 0x004611f0): the
  escort's turn (`unit_ai_escort`, 0x0044e8e0) first; then an
  AI's unit that `Unit_ai_can_sacrifice` (0x005c32f0) allows
  is asked again, its turn skipped where the second answer is no, and it
  gives itself up in a city (0x005c2e80) or waits (state 0x1d); else the
  move functions above. It returns whether the unit has no hit points left.
- **The escort** follows its escortee where `unit_escort_released`
  (0x0044e730) does not let it go: a land unit by its search
  for a city within a turn, in a game of victory locations (flag 0x2000)
  by its search for one, then by a path to the escortee; it boards the
  escortee's transport, or pillages where the escortee has no moves left.
  An attacker is released on a city or victory location with at most one
  defender's worth of units (defenders twice, artillery and attackers
  once), a defender on a victory location with at most one defender or a
  city with none.
- **The searches**: of a city (`unit_ai_seek_city`, 0x0044d610), a victory location (0x0044dd00) and a colony
  (C3X's `Unit_seek_colony`, 0x0044d980) of the unit's
  landmass within `turns`: an enemy's without a defender (filter 6), the
  nearest, or with `own` an open one of its owner's first. The airbases'
  and radar towers' (0x0044e0a0, 0x0044e2e0) are the same and stay
  recompiled. `Unit_find_transport` (0x0044ce50) takes the
  last transport on a coast's tile that suits the unit's strategy;
  `Unit_ai_go_to_capital` (0x0044f040) and the captive's way
  home in Reverse Capture the Flag (0x0044f760, to the
  victory location 0x0044f400 names, "The fleet's AI") airlift, walk,
  board a transport in the city, or head for the transport the owner's
  cities of the landmass reach soonest.
- **The escorters' choice** (`unit_ai_seek_escortee`, 0x0044ec70, the defence's and offence's): an unhurt defender joins a
  unit of a strategy as its escort, the first on its tile or the one
  within the 4 turns of the global at 0x00684a48 that wants
  the most escorters, unless the choice of defender prefers the other to
  it (but for transports).
- **The values**: of a pillage (C3X's `Unit_ai_eval_pillage_target`,
  0x0044c130) and of a bombardment (C3X's
  `Unit_ai_eval_bombard_target`, 0x0044c340, whose
  confirmation of war builds its popup on the stack at the original's
  depth).
- **The move functions**: explore 0x00455690, artillery
  0x00455140, army 0x004557d0, defence
  0x00452510, offence 0x004507b0, barbarians
  0x0044fae0, leader 0x0045fed0, king 0x00460ee0; and the worker jobs a unit of another strategy takes on
  (0x00454180, through 0x00454270). Each ends, where nothing
  gave the unit its turn, by waiting (state 0x1d) or fortifying. The
  attack of the defence and the army is the same search of the 288 tiles
  around the unit; the offence's takes the 289th too, a lower threshold
  and a higher bonus for the flags' places; the armies, defenders and
  attackers also walk the whole map for their enemies' tiles. Their
  comments in the source give the order of their choices.

What the rewrite keeps of the original's quirks: the leader's uninitialised
order (above), whose kind the code passes as the dispatcher's return
address; the artillery's target where it has attacked this
turn without blitz, which the original never sets (the unit has no moves
left then, so the move function does not run); the barbarians' search of
the 168 tiles around them, which wraps y from dx rather than dy; and the
upper bytes of `get_city`'s eax that `tile_has_city` leaves, which the
attacks pass whole to `is_enemy_of_player`.

### The fleet's AI

`civ3/game/ai_fleet.cpp` (`native`, #218).
The dispatcher's move functions of the naval, air and missile strategies,
and what they share. Each ends, where nothing gave the unit its turn, by
waiting (state 0x1d, carrying out its orders where it can) or fortifying;
the source's comments give the order of their choices.

- **The missiles**: the cruise missile (bit 5, 0x004566e0)
  strikes the tile of its bombard range whose strike value (0x0044cd40: the shield cost of the enemy unit there, scaled by its
  experience, where it costs no more than the missile) is highest; the
  tactical nuke (bit 15, 0x004602c0) the enemy city of its
  range, else it boards a naval missile transport on its tile; the ICBM
  (bit 16, 0x00460540) the city anywhere, by the nuclear value
  (0x0044c8e0, a name of ours: the city's citizens of its
  owner's race, culture, commerce, shields, the units of all players
  around it and the resources its owner values there, halved by a wonder
  of small flag 0x40, over the citizens of the attacker's race; none where
  a neighbour's territory or holder is not an enemy, or, asked with
  `checked`, where the attacker's attitude is not the map's half size and
  its relations 11 and 12 toward the owner are not above 0).
- **The aircraft**: the bombers (bit 6, 0x00456840) strike
  their best target in operational range (bombardment over one more than
  the danger there, 0x0044b2a0) from a base near the fronts:
  a city, carrier or airbase whose landmasses' cities lie within range,
  rated by its owner's cities on each landmass and the flags of
  `unknown_1600` less the bombers already there; a precision strike (air mission bit 4,
  the tech of flag 0x80) where the target is a city not its owner's city of
  that landmass. The air defence (bit 7, 0x004579e0) rebases
  to the base where enemy aircraft threaten most per fighter (0x0044b100), and strikes as the bombers do where it can. The air
  transport (bit 9, 0x00459ce0) airdrops on the tile its
  airdrop value (C3X's `Unit_ai_eval_airdrop_target`, 0x0044b870) gives the most where no danger threatens, else rebases to the
  city whose landmasses' cities its range reaches with the most defenders
  and artillery.
- **The ships**: the naval power units (bit 8, 0x00458120)
  escort transports, attack the enemy tile of their sea with the best odds
  (at least 0x100 and eight times the civilization's aggression), bombard,
  guard tiles of feature 23, besieged cities by sea and coasts within
  bombard range of targets, guard the sea (state 0x1a) where the sea's flags
  of `unknown_1604` ask it, hunt the enemies' tiles of the sea, or wander.
  The carriers (bit 11, 0x0045bf90) take their bombers within
  range of the fronts or an enemy city on their sea; the naval missile
  transports (bit 17, 0x00460620) fetch missiles from a city
  and take them within range of the best nuclear target. Both, without
  other ships, attack and defence and passengers, move as the naval power
  units do. The naval transports (bit 10, 0x0045a170) keep the
  tile they mean to set their passengers down on (`target_x`, `target_y`):
  a captive's home coast in a flag game, a settler's best city site on a
  coast of their sea (within a turn, else 8, else any), an invader's coast
  nearest to its owner's target city of each landmass (0x160c) at war;
  empty, a port of its owner by landmass.
- **The captive's victory location** in Reverse Capture the Flag
  (0x0044f400), which the captive's way home and the naval
  transports take: the nearest of its landmass by path that its owner may
  enter, else the first of all by the length the last search left (see
  "A deliberate departure" below).

What the rewrite keeps of the original's quirks: the airdrop value's count
of unoccupied neighbours, which asks whether the dropped tile, not the
neighbour, is on the map.

**A deliberate departure.** Two of the game's bugs read locals that may
never have been set. The rewrite takes them as nothing found, which the
user chose over reproducing what the frame held (#291); the game differs
from the original there.

1. The captive's victory location (0x0044f400). Its first pass searches a
   path (`trade_net_set_unit_path`, the call at 0x0044f5b5) only to the
   victory locations of the unit's landmass that it may enter and doesn't
   stand on. Where none is found, the second pass (its body at 0x0044f637)
   goes over every place the unit may enter and compares the length the last
   search left (0x0044f715). Where no search ran in the call, that is what
   earlier code left at the frame's depth: the original takes the first such
   place whose leftover is under 9999 (signed), the rewrite none, and it
   skips the second pass's queries, which change nothing. The result
   decides the move that follows. `take_captive_home` (0x0044f760) returns 0
   instead of going home, and the attackers, the defenders and the armies,
   which take it with a captive (`bring_captive`), go on with the rest of
   their move. A naval transport, which asks with itself as the unit (always
   at sea, so never with a search), heads for its owner's capital instead.
2. The naval transport's port search (0x0045a170). With a captive in a
   city, its first search weighs a port by a quarter where a captive is on
   the tile its last scan of the map ended on (meaning the port's, the
   in-bounds check at 0x0045b809). The tile's x and y are unset where none
   of its three scans ran (their stores at 0x0045a759, 0x0045aa43 and
   0x0045b06d). The rewrite takes no tile, which decides the port and the
   transport's move.

Real games reach both. Of the install's scenarios only `4 MP Middle
Ages.biq` plays Reverse Capture the Flag ("Reverse Capture the Flag"
above): its GAME `rules` 0x2b209 reach `Game::flags` (bits 0x6ffe0, where
`use_default_rules` is 0, 0x00494000), and its map's one victory point
(TILE `unknown_22`, tile 5873, Jerusalem) is on landmass 0 of 40, with
`auto_place_victory_locations` 0. An AI's carrier that may not enter
Jerusalem, or that is on another landmass, and every transport carrying
one, takes the second pass with nothing searched. The golden master's
aiflag session plays it (`saves/middle_ages_flags.SAV`, #292).

The tester's `overrides` suite allows these differences only in the states
whose original run shows the precondition, from the blocks Unicorn ran
(`known.py`'s `CAPTIVE_UNSEARCHED` and `PORT_UNSCANNED`). Every other state
of these functions compares exactly. For `unit_ai_captive_home` only the
result and its stubs' traces may differ; for the others, whatever the move
that follows writes.

### Reverse Capture the Flag

How the mode plays (`Game::flags` 0x20000, from a scenario's GAME section
only; the Civilopedia's GCON_Short_Game_Modes). Conquests' only scenario
of it is "4 MP Middle Ages.biq" (#292, `saves/middle_ages_flags.SAV`).

- **The flags** are units of ability 0xd (AI strategy 18). They have no
  moves of their own and belong to a civilization. RULE's `flag_unit` is
  the type the game hands out itself. In the Middle Ages they are four
  relics (PRTO 42 to 45): Germany's Splinter of True Cross, the Franks'
  Crown of Thorns, England's Holy Grail, and the Shroud of Turin, which
  the scenario's map does not place.
- **Picking one up** is the Rescue Princess action (`can_rescue_captive`,
  0x005c0960; the rescue, 0x005c0b70). A unit carrying none, on the flag's
  tile, may take it: any unit where the GAME section's `capture_any_flag`
  is set (the Middle Ages sets it), otherwise one of the flag's alliance,
  or of its race where there are no alliances. The carrier's
  `captive_type` and `captive_race` become the flag's, the replay gets
  entry 9, and the flag unit is gone.
- **Losing one**: a carrier killed or captured gives up its flag
  (`capture_units`, `despawn`): at sea it goes home to its civilization's
  capital, on land it stays on the map as a flag unit. A flag left
  undefended goes to an enemy that takes its tile where any flag may be
  captured, else it goes home unless the taker is of its alliance or race.
- **Delivering one**: a carrier that moves onto a victory location
  (`move`, above) gives its owner the GAME section's `gold_for_capture`
  (500 in the Middle Ages) and `capture_special_unit_vp` victory points
  (10000). The replay gets entry 8, the owner and the flag's civilization
  hear of it where they are at the screen, and the carrier is empty again.
- **Respawning** (`respawn_flag_units`, 0 in the Middle Ages): a delivered
  flag comes back as a new flag unit at its civilization's capital
  (`spawn_at_capital`). A player without cities is owed it
  (`victory_points[1]`) and gets it in its next first city.
- **Victory locations** are the scenario's map buildings (the list at
  0x00a52df0); with the GAME section's `auto_place_victory_locations`
  **[community]** each player's start is one (the Civilopedia). The Middle
  Ages has that off and one location, the Abbasid city of Jerusalem
  (86,106). Each turn, a location with a defending unit on it is held by
  that unit's owner, who scores the location's points (25)
  (`score::update_averages`, `docs/re/players.md`). Victory points (flag
  0x26000) win at the `victory_point_limit` (30000), otherwise by the most
  points at the game's end.
- **The AI**: the attackers', defenders' and armies' move functions first
  pick up a flag they may, and a carrier then goes home (0x0044f760). Home
  is the victory location that 0x0044f400 names: the nearest by path on
  the carrier's landmass among those its owner may enter. With alliances
  it may enter one whose holder is of its alliance; otherwise one no one
  holds, or its owner's own with at most one defender. A city's holder is
  its owner, so in the Middle Ages only the Abbasids may enter Jerusalem,
  and every other carrier, on the mainland too, has no home there.
  0x0044f400 then searches no path, but the original still compares the
  path's length, a local no search set (0x0044f715), and may take the
  first location of all. The rewrite takes none, and the carrier carries
  on as the unit it is (the Middle Ages' carriers stay fortified). A naval
  transport with a carrier aboard takes it to the coast of its home's
  landmass, or of its owner's capital without one. An empty transport goes
  for a carrier in a city off the capital's landmass, and asks in its port
  search after a carrier on the tile its last search of the map ended on.
  Where no search of the map ran that turn, that tile is again a local
  never set (0x0045b809).

### Capture the Princess

How the mode plays (`Game::flags` 0x4000, a rule of the Player Setup;
the Civilopedia's GCON_Short_Game_Modes), beside Reverse Capture the Flag
above. The golden master plays one (#293, `saves/rome_princess_captured.SAV`).

- **The Princess**: each player starts with one, RULE's `flag_unit`
  (PRTO 76, ability 0xd), on its start tile. It has no moves of its own.
- **Taking one**: an enemy unit that takes the tile of an undefended
  Princess of another race captures it (`capture_units`): it becomes a
  unit of the taker's player that keeps its race. One of the taker's own
  race goes to the taker's capital instead, unless the GAME section's
  `capture_any_flag` lets any be captured.
- **Carrying one**: the Rescue action (0x005c0960, 0x005c0b70) puts a
  Princess into a unit's `captive_type` and `captive_race`, but in this
  mode only one that a player of another race owns, on the unit's own
  tile. A captured Princess is owned by its taker, so the taker's units
  never qualify, and no unit shares a tile with another player's. We
  found no way a single-player game gives a unit a captive in this mode.
  So the AI's carrier going home (`Unit_ai_go_to_capital`, 0x0044f040,
  from the attackers', defenders' and armies' move functions) is not
  reached by play.
- **Delivering one**: a carrier that reaches its owner's capital (`move`,
  above) scores the GAME section's `capture_special_unit_vp` (1000 by
  default), and the Princess comes back at its civilization's capital
  where the setup respawns flags.

## The terraformers

`civ3/game/ai_workers.cpp` (`native`, #215).
The AI's workers and a person's automated ones (`automated`) go through
the same code: the dispatcher's strategy bit 12 calls
`Unit_ai_move_terraformer` (0x0045c750), and the city tells a
worker its job through its slots 0x3c and 0x40 (`docs/re/cities.md`, "The
workers").

**The terraformers' move function.** Its city is the one of its
`ai_city`, else the nearest of its owner's (`find_nearest_city`); without
one a person's worker fortifies and an AI's disbands unless its owner has
cities. It then tries, in turn, each try ending its turn with a state:

1. An enemy near (`player_find_enemy_near(..., 0x31, 0)`, at war only
   where the unit lacks ability 0x11): an AI's worker outside its owner's
   territory disbands where the nearest city is more than 6 tiles away (4
   for a worker of another race than its owner's, `nearest_city_steps`);
   else it waits (state 0x1d) and fortifies where that leaves it idle.
2. A road from its city to a tradable resource (`resource_is_tradable`)
   the city lacks, within the city's reach by its culture level
   (`unknown_5c`), in its owner's territory, not connected
   (`trade_net_tile_connected`) and with no worker bound for it
   (0x0044a2a0): standing there, a road or railroad back to the city
   (states 0x11, 0x12); connected to the city, one to the resource; else
   outside a network game it goes to the city (0x10).
3. Where irrigation needs water (no tech of flag 2), the city's food
   surplus is below 2, it needs no improvement to grow, it has no fresh
   water and the worker may change terrain (`status` bit 4 clear): state
   0x14 [guess: irrigation toward water].
4. Where the city's slot 0x30 says so: state 0x18 [guess: stay].
5. The city's best tile (slot 0x40), unless it is outside any city's area,
   unpolluted and the city's size, plus 1 for a capital and 1, is below its
   slot 0x44: there it takes the job that slot 0x3c gives, else it goes.
6. A road to a tradable resource anywhere on its landmass in its owner's
   territory, the nearest by the path search's 0x21 (half as far where the
   city lacks it).
7. A road to another of its owner's cities on the landmass whose network
   (the tile's `connected_city`) differs, else to a foreign one of a player
   at peace, without a war plotted (contact bit 0x20), whose capital is not
   connected to its owner's (`trade_net_connected`) and to which no worker
   builds already (0x0044a380).
8. The best tile of another of its owner's cities with fewer than 3 units
   of its own (`supported_units`), nearer by those units.
9. For an AI with more than one city on the landmass, whose city reaches
   its capital: a road to a strategic resource the city lacks
   (`resource_is_strategic`), state 0x13.
10. The city's best tile again, where its owner has one city or the city
    fewer than 3 units (4 for its own home city).
11. For an AI: an airfield [guess] (job 10, state 0xc) on the tile of its
    territory of the best defence (`tile_defence_bonus` plus 1000, the
    river's bonus, 100 for each neighbour outside its territory) over its
    radar towers within 80 tiles (4 for each in the 48 nearest, 1 beyond).
12. As 9, for a tradable resource, eight times nearer where the city lacks
    it.
13. It waits (state 0x18); where that leaves it idle, a barricade or
    fortress [guess] (jobs 12 and 2) on its land of feature 23 where units
    stand, then a road or railroad on any tile of its territory, where
    fewer than two workers are; the nearest by the path search, times the
    units of filter (2, 0xc) there plus 1.
14. Home: in its city an AI's worker joins it (`unit_join_city`, where
    `city_not_capped_or_starving`) or disbands, a person's fortifies;
    elsewhere it goes there, or waits and fortifies (`unit_skip_turn`).

The worker's freedom to change terrain that it passes the city's slots is
its `status` shifted right by 4 with the low byte the inverse of bit 4,
read again at each call; the slots test the low byte.

**The player's counts** (all `ret 8`, over the unit list): terraformers on
(x, y) or bound for it by the go-to (states 0x10, 0x16 to 0x19,
0x0044a1c0); terraformers or units of worker action 2 building a route to
(x, y) (states 0x11 to 0x13 and 0x15, 0x0044a2a0); terraformers building a
road or railroad (0x11, 0x12, 0x15) to a city of a player on a landmass
(0x0044a380).

The idle workers of #63 stay as they are: a worker that finds nothing to do
keeps the go-to's (-1, -1).

## Hand-written

The base's constructor, the unit's and the record's size, write and read
are `readable` (`civ3/game/unit.cpp`): later code reads nothing of their
frames or of the ecx and edx they leave (`tools/recomp/data/kept.json`), so
they keep none, but read the allocator's byte where the original does. The
escorters' reset and
records, the animation's constructor, `set_escortee` and `add_escorter`
stay recompiled: they are other objects' code (the vector's insert, the
animation's, the map's distances), which the views of those objects will
bring. In the `overrides` suite the reset, the animation's constructor and
`add_escorter` are stubs whose calls the call log keeps, and the escorters'
records are callbacks in their vtable. `set_escortee` runs as the game's
code: the read's tests put the unit in the unit list with escorters of its
own (`tools/recomp/tests/world.py`, `escorter_objects`), whose change frees
an id in the unit's escorters that the read's loop may find later. A unit
whose escorters' `last` is below their `first` makes the read take a huge
size (`sar`, compared unsigned) and read past the vector until it faults,
as the game's would: the tester only sees both sides trap.

The AI's units ("The land units' AI") are tested in the moves' worlds,
the move functions in the founding's (`found-unit`, with the players'
landmass arrays and the unit types' bombard ranges); the tester's path
stub writes the path's length as the game's always does, and the leader's
world leaves the order the dispatcher leaves (`leader-unit`).

The queries are `native` ("The queries"). Their tests run in a world of
units (`tools/recomp/tests/unit_queries.py`): a map-world whose tiles' stacks
hold a unit, its army's units of one type or several, an army in the army,
units whose container is no army and units around it, with the rules, the
first players and the alliances they read. The tiles' `get_unit`,
`is_water` and the base's `has_road` are copies of the game's there. Moving
and transport ("Moving and transport") are `native` too, tested in the same
worlds, with terrains, and a third of them a transports' world: the units
on the unit's tile outside its army are its owner's, of a type that carries
units. The popup's functions are the tester's stubs.

## Open questions

- What `unknown_5d`, `target_x` and `target_y`, `unknown_1cc`,
  `unknown_1dc`, `unknown_1ed` (which halves a unit's defence) and the
  fields from 0x22c on are for; `unknown_1cc` seems unused.
- What `state` 0xf is, which lets a sea unit see as far as a fortified one.
- The name's length: 0x3c is the room to the next field; nothing found
  copies a name with a bound.
- The states that C3X names but the code here was not seen to compare.
- The slots named `unknown_` and C3X's guesses.
