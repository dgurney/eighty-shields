# Players in Civ3Conquests.exe

The 32 players, which the community calls Leader, as far as
`civ3/include/civ3/game/player.h` declares them, and their saved record,
LEAD. Their constructors and the record's write, read and size are
hand-written in `civ3/game/player.cpp`. Not to be confused with the
scenario's LEAD records (`docs/re/bic.md`), from which a game's players
are set up. Addresses are Steam's, then GOG's (`docs/re/gog.md`).
**[guess]** marks inference; everything else is read from the code of both
releases, and the offsets were checked in the benchmark save
(`saves/benchmark_civ3complete.SAV`), loaded, in both. Their diplomacy
(embassies, treaties, alliances and the queries of them) is in
`docs/re/diplomacy.md`.

## The object

A player is 0x20e4 bytes, the same layout in both releases: the static
initialiser constructs 32 of them, 0x20e4 apart, the destructor's last
field (the hash table at 0x20d0) is 0x14 bytes, and the destructors, the
static initialiser and every offset that code reaches through the array
are the same in both. It is a class derived from an abstract base, whose
vtable has the first five slots and `_purecall` in the other 36: the base
has all the fields, the constructor's body and the record's functions; the
class only overrides the virtual methods. The base derives from DataIO
(`docs/re/saves.md`, "Records") at 0. Code reaches a player through the
array, `players + i * 0x20e4`.

| | Steam | GOG |
|---|---|---|
| the 32 players (`players`) | 0x00a75698 | 0x00a52e98 |
| static initialiser (`__xc_a` slot 0x0069d170 / 0x00680164), destructor thunk | 0x00542370, 0x005423a0 | 0x00537d40, 0x00537d70 |
| vtable (43 slots), the base's (41) | 0x00689c24, 0x00689d1c | 0x0066cb38, 0x0066cc30 |
| constructor (thiscall, returns `this`) | 0x00543fb0 | 0x00539990 |
| the base's constructor (thiscall, returns `this`), its exception handler | 0x00564ac0, 0x0067db2e | 0x00558c20, 0x0065f7be |
| destructor, the base's (the same code), and their scalar deleting destructors (`ret 4`) | 0x00543fd0, 0x005441f0, 0x00544380, 0x005441d0 | 0x005399b0, 0x00539bb0, 0x00539d40, 0x00539b90 |
| the record's write, read (thiscall, `ret 4`), size (vtable slots 2, 3 and 4) | 0x00564f00, 0x005654b0, 0x00565d30 | 0x00559040, 0x005595e0, 0x00559e30 |
| free, allocate and initialise the arrays by type (thiscall) | 0x00573c20, 0x00573d50, 0x00573e90 | 0x00567830, 0x00567960, 0x00567a90 |
| free the arrays by landmass (thiscall; zeroes `landmass_count`) | 0x00573ff0 | 0x00567bf0 |
| set the treasury (thiscall, `ret 4`) | 0x004c9b30 | 0x004c2350 |

The static initialiser calls `eh_vector_constructor_iterator(players,
0x20e4, 32, constructor, destructor)` and registers the thunk with
`atexit`, which calls `eh_vector_destructor_iterator(players, 0x20e4, 32,
destructor)`. Nothing else allocates a player.

The constructor calls the base's and sets the class's vtable. The base's,
under an exception registration (state 0 to 9 as the members are made):
DataIO's constructor; `unknown_ac`, `unknown_ad[0]`, the byte at 0xcd and
`unknown_f0` (-1); the 32 lists at 0x161c (`eh_vector_constructor_iterator`
with the lists' constructor 0x00526500 / 0x0051c800 and destructor
0x00443a40 / 0x00441c60); the culture (DataIO's constructor, its vtable,
0, 0, 0, -1, the FOURCC from "Cult" and its block); the two espionages
(their constructor 0x005780d0 / 0x0056bbc0 with the kinds 1 and 2, then
their vtables); the ring (vtable, start, count and `changed` 0); the lists
at 0x1cd0 and 0x1ed0; the hash table (0, 0, 0, its vtable, 0x1f); the
base's vtable and the FOURCC "LEAD" (from "lead", `MMIO_TOUPPER`); the ring
again with `changed` 1; bit 0 of `unknown_15d0` cleared, all its other
bits kept; the 16 array pointers 0; `arrays_allocated` 0, `destroyed_by`
-1, `score_parts` 0, `unknown_130c` and `password[0]` 0, `capital_loss_turns` 0,
`capital_taker` -1; and for each other player the bytes of the byte arrays
0, the int arrays -1 and the two later lists emptied (their nodes deleted
through their vtables, though there are none yet). Everything else it
leaves: the array is static, so zero. Steam tests the FOURCCs' string
constants for null before the calls, which GOG does not; otherwise the
two differ in scheduling only.

The destructor (not hand-written) frees the arrays (0x00573c20, 0x00573ff0),
the hash table's buckets, destroys the lists, the ring, the espionages,
the culture and the DataIO.

### Fields

"Other" is another player's index. Benchmark values are player 1's, the
human (Persia, `Game+0x64` = 2, the human players' bits).

| Field | Offset | Type | What |
|---|---|---|---|
| `io` | 0x0000 | DataIO | "LEAD"; its vtable is the player's; the block's record is 0x1c to 0x15b7 |
| `id` | 0x001c | int32 | the player's own index: `players[i].id == i` for all 32; the path search's enemy scan (0x0044b760 / 0x00449810) compares a unit's owner with it, and `has_tech` (0x0056d5a0) tests bit `id` of a tech's mask |
| `race` | 0x0020 | int32 | a RACE record's index (0x974 bytes from scenario+0x3cc8, 0x00544b80); -1 for the unused players. 12, the Persians |
| `unknown_24` | 0x0024 | int32 | compared with 0x1f (0x0043afee) **[guess: power rank, 31 the strongest]**; 30 |
| `unknown_28` | 0x0028 | int32 | 56823; 0 for the dead and unused |
| `capital` | 0x002c | int32 | a city's id: 0x00531b23 indexes the city list with it; -1 for none |
| `difficulty` | 0x0030 | int32 | a DIFF record's index (0x7c bytes from scenario+0xbb8, 0x004a7bac); 0, and 2 for the AIs |
| `government_timer` | 0x0034 | int32 | slot 0x20: when not above 0, the AI picks a government (slot 0x1c) and sets it to 16 (8 with the race's trait 4) plus `unknown_9c`; slot 0x24 counts it down |
| `golden_age_end` | 0x003c | int32 | compared with -1 (0x0046933e) and with a turn (0x005611c1) **[guess]**; 179 |
| `flags` | 0x0040 | uint32 | bits 2 and 6 tested and set (0x00461a54, 0x0058b558); 0x1fc |
| `gold_key`, `gold_rest` | 0x0044, 0x0048 | int32 | the treasury is their sum: set_treasury(amount) (0x004c9b30 / 0x004c2350) stores `timeGetTime() % amount - 0x3039` in the first (WINMM's, through the IAT at 0x00682314 / 0x006652ec: 0x004c9b64 / 0x004c2384) and the rest in the second; for an amount of 0 or less, `timeGetTime() % 0xd431 - 0x8235` (0x004c9b3e / 0x004c235e) and the rest of 0, as a negative amount is zeroed first, so the treasury becomes 0. -9847 + 12823 = 2976 |
| `score` | 0x004c | float | `fld`/`fstp` at 0x004fa112; the score that the end of a game truncates for the Hall of Fame and a campaign's win, but under Game::flags 0x26000, where it takes the dword at 0x11cc (`docs/re/exe-os.md`, 3.9) |
| `unknown_50` | 0x0050 | uint8[0x4c] | set to 1 when a barbarian attack is reported (0x005c4c13), indexed by the attacker's field 0x3c **[guess: the length]** |
| `unknown_9c` | 0x009c | int32 | added to `government_timer` |
| `government` | 0x00a0 | int32 | a GOVT record's index; slot 0x20 compares it with the transition government (scenario+0x8c8). 5, Democracy |
| `mobilized` | 0x00a4 | int32 | compared with 1 (0x004b6c6c); slot 0x28 sets 1 **[guess]** |
| `tiles_discovered` | 0x00a8 | int32 | 12797 **[guess]** |
| `unknown_ac`, `unknown_ad`, `unknown_f0` | 0x00ac, 0x00ad, 0x00f0 | uint8, char[0x21], int32 | where a tech equals `research`, 0x005b7cb6 sets the byte to 1, `strcpy`s another player's civilisation noun to 0xad, clears 0xcd and stores the tech in 0xf0 **[guess: the tech came from that player]** |
| `era` | 0x00f4 | int32 | compared with 3 (0x00410a3b); 2 |
| `research_bulbs` | 0x00f8 | int32 | 2456 |
| `research` | 0x00fc | int32 | the tech being researched, or -1; 60 |
| `research_turns` | 0x0100 | int32 | 4 **[guess]** |
| `units_by_strategy` | 0x0108 | int16[32] | its units by AI strategy (accessor 0x004397a0 / 0x00437bf0): their sum, 211, is `unit_count`. Saves before minor 1 have 18 |
| `unknown_148` | 0x0148 | int16[32] | the same kind of array (accessor 0x004397b0 / 0x00437c00) **[guess: in production]**; 18 in old saves |
| `unit_count` | 0x018c | int32 | 211 (= the sum of `unit_type_counts`); decremented as a unit goes (0x005cac30). The save's load adds a negative one's magnitude to `Game+0x34` and clears it |
| `military_unit_count` | 0x0190 | int32 | 188 |
| `city_count` | 0x0194 | int32 | 59 (= the sum of `cities_on_landmass`); a new city adds one to it and to `cities_on_landmass` of its landmass (`docs/re/cities.md`, "Founding a city") |
| `landmass_count` | 0x019c | int32 | the arrays at 0x1600 to 0x1610 have as many; 26 (the map's) |
| `luxury_rate`, `science_rate`, `tax_rate` | 0x01a4, 0x01a8, 0x01ac | int32 | in tenths: 1, 4, 5 |
| `relations` | 0x01b0 | int32[32][19] | by other: what it did to this player (`docs/re/diplomacy.md`, "The relations"); slot 0x98 reads `relations[other][0]` and the other's `relations[id][0]` |
| `unknown_b30` | 0x0b30 | int32[32] | by other: slot 0x74 sets 0x20 |
| `unknown_c30` | 0x0c30 | int32[32] | by other: slot 0x90 adds an amount where the sum stays above 0 |
| `unknown_cb0` | 0x0cb0 | int32[32] | compared with 0x3c (0x004403f7) **[likely: the war weariness toward each player, which `player_war_weariness` averages and `player_update_war_weariness` updates]**; 44 against player 4 |
| `at_war` | 0x0d30 | uint8[32] | by other, not 0 at war: the enemy scan tests it (0x0044b98f); declaring war sets it (0x0050bd2c). 1 for players 0 (the barbarians) and 4 |
| `embassy`, `spy`, `unknown_d90` | 0x0d50, 0x0d70, 0x0d90 | uint8[32] each | by other: an embassy (`player_establish_embassy`), a spy planted (`espionage_plant_spy` sets it, `player_spy_caught` clears it) and a spy caught planting there, which bars another (`docs/re/espionage.md`) |
| `unknown_bb0`, `unknown_db0`, `unknown_e30` | | int32[32] each | by other: `unknown_db0` the threat of the other's units in its territory, `unknown_bb0` **[guess: a grudge]** that war and peace set (`docs/re/diplomacy.md`, "Contact, war and peace") |
| `treaties` | 0x0f30 | uint32[32] | by other: bits, 2 a right of passage, which the path search's cost tests (`docs/re/map.md`, "The path search") **[community: C3X's `Relation_Treaties`]** |
| `contact` | 0x0eb0 | uint32[32] | by other, bits: 1 contact (slot 0x80 negotiates only with those), 2, 4 and 0x20 are tested too. 1 for players 2 to 8 |
| `alliances`, `embargoes` | 0x0fb0, 0x1030 | uint32[32] each | by the third player e: bit p of `alliances[e]` an alliance with p against e, of `embargoes[e]` an embargo with p against e (`docs/re/diplomacy.md`; 0x0044329f, 0x0044330c) |
| `unknown_10b0` | 0x10b0 | int32[9][2] | copied from a dialog's list, the rest's second dwords zeroed (0x00420dfe) |
| `custom_leader_name` to `custom_198` | 0x10fc | 0xb8 bytes | the custom leader and civilization, copied as 0x2e dwords from the new game's screen (0x005ae026; NewGame's `leader_name` to `unknown_198`); 0x004fed49 formats it as a name. The leader's title of a player takes `custom_gender` (0x11ac) where `custom_leader_name` (0x10fc, 0x20 bytes) is set, else its civilization's `leader_gender` (`player_leader_gender`, 0x00566280); its noun and adjective are `custom_noun` (0x115c) and `custom_adjective` (0x1184, 0x28 bytes each) where set, else its civilization's (RACE vtable slots 0x18 and 0x08; `player_civ_noun` and `player_civ_adjective`, which the capture of a city inlines). `custom_leader_title` (0x111c, 0x18 bytes) and `custom_formal_name` (0x1134, 0x28 bytes) by their place in NewGame |
| `arrays_allocated` | 0x11b4 | uint8 | the arrays at 0x15dc to 0x15fc, 0x1614 and 0x1618 are allocated: their allocation sets it, their release clears it, and the record has them only with it set |
| `score_parts` | 0x11b8 | float[4] | the averages of the score's parts ("The score"): happy citizens, content ones, territory, future techs; `fld` at 0x00551ba8 to 0x00551f55, the score's view |
| `victory_points` | 0x11cc | int32[4] | [0] the victory points, which the victory point limit and, with `Game::flags` 0x26000, the Hall of Fame take; [1] the flag units a player is owed; [2] the victory locations' share of [0] ("The score") |
| `password` | 0x1204 | char | compared with an entered text (0x004fe9da), "MP_RETRIEVE_PASSWORD" **[guess: its length, to 0x1307]** |
| `next_city_name` | 0x1308 | int32 | the index in its civilization's list of city names that its next city's name starts from: the next name (0x00571f80) reads it and leaves it after the name it gave, modulo the list's count (`docs/re/cities.md`, "Founding a city") |
| `unknown_1330`, `unknown_13b0`, `unknown_1430`, `unknown_1530` | | int32[32] each | -1 from the constructor |
| `unknown_11e4`, `unknown_130d`, `unknown_14b0` to `unknown_1510` | | uint8[32] each | 0 from the constructor |
| `record_version` | 0x15b0 | int32 | the record's: the write sets 4; the read sets 0 and then reads it with the block (only the current format's has it) |
| `cities_lost` | 0x15b4 | int32 | the cities others took from it, razed or destroyed: a capture adds one before it checks the player's end (`docs/re/cities.md`, "Taking a city"), which in a game of elimination (`Game::flags` 0x400) comes at the game's `unknown_340[0]` of them; the block's last field |
| `unknown_15b8` to `unknown_15d8` | 0x15b8 | int32 ×9 | after the block in the record, by version; `unknown_15b8[3]` (0x15c4) adds a score's points as `victory_points[0]` does for each city taken (the capture's `unknown_340[8]` times its citizens, where `Game::flags` has 0x26000) |
| `capital_loss_turns`, `capital_taker` | 0x15c8, 0x15cc | int32 | the change of owner of its capital sets them to 1 and to the taker's id (0 and -1 from the constructor; saved from version 2); `player_update_cities_and_units` (Steam 0x0056c120 / GOG 0x00560050) takes 1 off the first where it is above 0, after its cities' turns, so its cities' culture flips are 1.4 times as likely in its first turn after the loss (`player_capital_loss_turns`, `docs/re/cities.md`, "The culture flip") |
| `building_counts` | 0x15dc | int16* | by BLDG record: Palace 1, Barracks 13, ... |
| `unknown_15e0`, `unknown_15e4` | 0x15e0 | int16* | by BLDG record |
| `unknown_15e8` | 0x15e8 | int32* | by BLDG record, -1 from the initialisation: the id of the city that has the small wonder ("Techs, wonders and sight") |
| `unknown_15ec` | 0x15ec | uint8* | by BLDG record |
| `unit_type_counts` | 0x15f0 | int16* | by PRTO record; the sum is 211 |
| `unknown_15f4`, `unknown_15f8` | 0x15f4 | int16* | by PRTO record |
| `spaceship_parts` | 0x15fc | int16* | one per spaceship part: `Rules::spaceship_part_count` (scenario+0x3cdc+0xc4, 0x3da0; 10 in Conquests; `docs/re/bic.md`): how many of the part it has built (the city's turn reads it); the loss of its capital zeroes them ("The capital and the spaceship") |
| `unknown_1600` to `unknown_160c`, `cities_on_landmass` | 0x1600 | int32* ×5 | by landmass; the read sets 0, 0, -1, -1, 0 before reading them; `cities_on_landmass` is 58 and 1 in the benchmark, and a city's change of owner moves one from the loser's to the taker's. `unknown_1608` and `unknown_160c` hold a city's id or -1: the change of owner clears the city's in every player's in the game, for its landmass **[guess: the AI's targets]** |
| `unknown_1614`, `unknown_1618` | 0x1614 | uint8* | by GOOD record, 32 players by 3 bytes each in the first: the resources traded; the second its spare copies of each (`docs/re/diplomacy.md`, "Deals") |
| `lists` | 0x161c | TripleList[32] | by other: the deals with it, nodes of three dwords (`docs/re/diplomacy.md`, "Deals") |
| `culture` | 0x181c | Culture | a DataIO of "CULT": its record is 0x1c to 0x2b; `total` (0x20) is 93789 **[guess: culture points]** |
| `espionage` | 0x1848 | Espionage[2] | DataIOs of "ESPN" of 0x3c bytes, of kinds 1 and 2, records 0x1c to 0x3b: the diplomat's and the spy's (`docs/re/espionage.md`) |
| `ring` | 0x18c0 | Ring | up to 256 dwords from `start`, `count` of them (the i'th at `(start + i) % 256`, C's remainder, so before the items for a negative start) **[guess: research goals: it holds 60, the tech researched]** |
| `lists_1cd0`, `lists_1ed0` | 0x1cd0, 0x1ed0 | TripleList[32] each | by other |
| `hash` | 0x20d0 | 0x14 bytes | a hash table: 2 items in 0x20 buckets, mask 0x1f; not saved |

The embedded classes are declared as far as the record functions and the
constructor use them, their methods are not hand-written: a TripleList is
`vtable` (1 slot, 0x00683b18 / 0x00666ac0), `count`, `head`, `tail`, its
nodes `vtable` (1 slot), three items, `next`, `prev` (0x18 bytes,
`append` 0x00443b30 / 0x00441d50, thiscall `ret 0xc` with the items by
value); the ring's vtable is 0x00683b88 / 0x00666b30 (2 slots); the
espionages' 0x0068ad3c and 0x0068ad20 / 0x0066dc54 and 0x0066dc38 (7: the
DataIO's five and two of their own), their base's 0x00689ce4 / 0x0066cbf8;
the culture's 0x00689cd0 / 0x0066cbe4 (5: its own scalar deleting
destructor, 0x00544180 / 0x00539b60, DataIO's serialize, write and read,
and the `jmp` to DataIO's `record_size` that the bitmaps' vtable has too,
0x005eb880 / 0x005e0f20); the hash table's
0x0068ad04 / 0x0066dc1c (7), its base's 0x00689d00 / 0x0066cc14.

## The record

serialize_game_data (0x0059d690 / 0x00590030) calls DataIO's `serialize` on
each player in turn, which calls slot 2 or 3. The record is one DataIO
record of the block and raw data after it, without headers, which the
functions step through themselves:

1. the block's record, `set_block(+0x1c, +0x15b4, 4)`: 0x159c bytes;
2. the 32 lists at 0x161c: a count each, then 12 bytes per item for a
   count above 0 (compared signed);
3. with `arrays_allocated`, the arrays that are allocated, by the
   scenario's counts: BLDG ×2, ×2, ×2, ×4, ×1; PRTO ×2, ×2, ×2;
   `spaceship_part_count` ×2; GOOD ×0x60, ×1;
4. with a `landmass_count`, the five arrays by landmass that are allocated,
   4 bytes each;
5. the records of the culture and the two espionages, through their
   vtables;
6. the ring: its count and its items, or 0;
7. the lists at 0x1cd0 and at 0x1ed0, as 2;
8. the nine dwords 0x15b8 to 0x15d8.

The write sets `record_version` to 4 first, and returns 0 as soon as the
block's or a nested record's write does. It tests `arrays_allocated` again
before each group of arrays, and writes the array at 0x160c whatever the
format.

The size is `record_size()` of the block plus the rest, as the write
writes it, but for the lists' counts, which it compares unsigned (12 bytes
per item for a negative count too), and the array at 0x160c, which it
counts from major 0xf on (`save_game` sets the current format before it
asks).

The read (`save_major` 0x00a553c8 / 0x00a32bc4, `save_minor` 0x00a553cc /
0x00a32bc8) clears `record_version`, then reads the block by format:

| Format | Block |
|---|---|
| minor 0 (before major 0x11) | a record of 0x1c to 0x12b (`set_block(+0x1c, +0x108, 0x24)`), stepping by its own `record_size()`, not the record's; then 0x24 bytes to 0x148 and 0x1040 bytes to 0x188, raw, by `set_block` and `size()`: the two int16 arrays have 18 items, and 0x12c to 0x147, 0x16c to 0x187 and 0x11c8 on are not read |
| before major 0x16 | 0x1c to 0x15af (`(+0x1c, +0x1530, 0x80)`) |
| from major 0x16 | 0x1c to 0x15b7 |

Then the lists: emptied (their nodes deleted through their vtables) and
appended to. With `arrays_allocated` as read, it frees, allocates and
initialises the arrays by type again and reads those whose count is not 0
and that are allocated: PRTO's from major 0x11, before it PRTO's count for
a scenario version below 3.0 and the base unit types' (scenario+0x874)
from 3.0, where the version is `fild qword` of the minor (zero-extended),
`fmul` 0.01f and `fiadd` the major, compared with 3.0f, at the x87's
precision. The allocation uses PRTO's count, so an older save's other count
copies past the arrays or short of them. The landmasses' arrays it frees,
allocates again with `new(count * 4)` (five calls, whose arguments stay
pushed until the last), sets 0, 0, -1, -1, 0 and reads, the one at 0x160c
from major 0xf on. The nested records; the ring, emptied if it has items,
then appended to (a negative count runs through 4 G items); the later
lists, emptied, then read from minor 3 on (0x1cd0) and minor 6 on
(0x1ed0); and the dwords of the record's version: 0x15b8 to 0x15c4 from 1,
0x15c8 and 0x15cc from 2, 0x15d0 and 0x15d4 from 3, 0x15d8 from 4. It
returns the bytes it read, or 0 when the block's or a nested record fails.

## The vtable

The class's slots (thiscall), named in `Player::Slot` where their code says
what they do; Steam's and GOG's are the same functions at the same index.
The base's vtable has slots 0 to 0x10 (its scalar deleting destructor, then
the same four) and `_purecall` for the rest.

| Slot | Steam | GOG | `ret` | What |
|---|---|---|---|---|
| 0x00 | 0x00544380 | 0x00539d40 | 4 | scalar deleting destructor |
| 0x04 | 0x00506460 | 0x004fcab0 | 8 | DataIO's serialize |
| 0x08, 0x0c, 0x10 | 0x00564f00, 0x005654b0, 0x00565d30 | 0x00559040, 0x005595e0, 0x00559e30 | 4, 4, 0 | the record's write, read, size |
| 0x14, 0x18 | 0x00445870, 0x00445960 | 0x00443a60, 0x00443b60 | 4 | (city) |
| 0x1c `best_government` | 0x004466f0 | 0x004448f0 | 0 | the GOVT of the best value (0x004464c0) of those whose tech it has, not the transition government ("The AI's evaluations") |
| 0x20 `update_government` | 0x00446760 | 0x00444970 | 0 | `government_timer`, above |
| 0x24 `consider_revolution` | 0x00446800 | 0x00444a10 | 0 | counts `government_timer` down, or a draw calls `update_government` ("The AI's evaluations") |
| 0x28 `consider_mobilization` | 0x00446980 | 0x00444b80 | 0 | may set `mobilized` ("The AI's evaluations") |
| 0x2c, 0x30 | 0x00446ac0, 0x00447290 | 0x00444cc0, 0x00445490 | 0 | |
| 0x34 | 0x00447530 | 0x00445730 | 0 | returns a unit |
| 0x38 | 0x0043b420 | 0x004398b0 | 0xc | |
| 0x3c `review_units`, 0x40 `begin_turn` | 0x00447c80, 0x00448650 | 0x00445ea0, 0x00446840 | 0 | the start of its turn ("The player's start of turn") |
| 0x44 | 0x0044a3b0 | 0x004484c0 | 4 | the landmass arrays and tiles |
| 0x48 `cities_method_4c` | 0x0044a690 | 0x00448790 | 0 | each of its cities' virtual method 0x4c |
| 0x4c, 0x50 | 0x0044a6f0, 0x0044aa20 | 0x004487f0, 0x00448b00 | 4, 0 | |
| 0x54 `tech_value` | 0x0044ab10 | 0x00448bf0 | 0xc | (tech, ai, noise): the AI's value of a tech ("The AI's evaluations") |
| 0x58 `choose_research` | 0x0044b450 | 0x00449530 | 4 | (noise): the researchable tech of the best `tech_value(tech, 1, noise)` |
| 0x5c `map_value` | 0x0044b4b0 | 0x00449590 | 8 | (other, own_territory): the value of other's map to it ("The AI's evaluations") |
| 0x60 `run_unit_orders` | 0x0044ba90 | 0x00449b20 | 4 | its units' standing orders (#63) |
| 0x64 `best_tech_from` | 0x0044c540 | 0x0044a5b0 | 4 | the tech of other's it values most and can research |
| 0x68, 0x6c | 0x0044c5b0, 0x0044c780 | 0x0044a630, 0x0044a800 | 4, 4 | (other): the AI's city of other's to spread propaganda in and to sabotage, which the starts call directly (`docs/re/espionage.md`) |
| 0x70 `expire_deals` | 0x0043c340 | 0x0043a790 | 0 | the deals whose turn has come end, and a person's are offered anew (`docs/re/diplomacy.md`, "The AI's negotiations") |
| 0x74 `hold_meeting` | 0x0043fd30 | 0x0043dfd0 | 8 | (other, propose): the meeting its contact's bit 2 asks for |
| 0x78 `propose_treaties` | 0x004401d0 | 0x0043e470 | 4 | (other): peace at war, else a right of passage, a pact, alliances and embargoes |
| 0x7c `negotiate_with` | 0x004411a0 | 0x0043f3f0 | 4 | (other): its trades of resources, techs, communications, maps and gold |
| 0x80 `negotiate_all` | 0x00441120 | 0x0043f370 | 0 | `negotiate_with` each live AI it has contact with |
| 0x84 `attitude_toward` | 0x00441ed0 | 0x00440100 | 8 | its hostility toward other (`docs/re/diplomacy.md`, "The AI's attitude") |
| 0x88 `mood_toward` | 0x004428b0 | 0x00440ad0 | 8 | 0 to 4 from `attitude_toward` and the map's size |
| 0x8c `roll_to_declare_war` | 0x00442940 | 0x00440b60 | 4 | whether other's provocation brings war (`docs/re/diplomacy.md`) |
| 0x90 `would_yield_to_demand` | 0x00442c80 | 0x00440e90 | 8 | `unknown_c30`, above, unless its mood toward other is 4 |
| 0x94 `consider_trade` | 0x00442cd0 | 0x00440ee0 | 0x28 | the AI's answer to a deal (`docs/re/diplomacy.md`, "The AI's value of a deal") |
| 0x98 `relation_score` | 0x00544320 | 0x00539ce0 | 4 | `((relations[o][0] + players[o].relations[id][0] + 1) / 2) * 8` |
| 0x9c `eight` | 0x00544370 | 0x00539d30 | 0 | 8 |
| 0xa0 `make_alliance_peace` | 0x0043fec0 | 0x0043e160 | 4 | (other): in a scenario of alliances, peace between alliances at war |
| 0xa4 | 0x00439b20 | 0x00437f80 | 8 | |
| 0xa8 `compare_races` | 0x00442850 | 0x00440a70 | 4 | the affinity of the RACE records' `flavours` (0x00537c00) |

## The AI's evaluations

The values the AI's choices compare, and the government's and
mobilization's decisions at the start of a turn
(`civ3/game/player_ai.cpp`, `native`; Steam's addresses, then GOG's).
They read the scenario's records, the player's fields and those of the
other players through the `players_` globals, as written below.

**A government's value** (`Leader_ai_eval_government`, 0x004464c0 /
0x004446c0, `ret 4`): `INT32_MIN` for a GOVT of high war weariness
(`war_weariness` 2) while the player's own (`player_war_weariness`) is 90
or more. Otherwise, with n its cities (`city_count`): 8n without a tile
penalty, 8n more with a trade bonus, by its corruption 12n (0, minimal),
8n, 4n, 2n, nothing (4, communal [guess]) or 4n (5), plus its military
police limit times n, less `player_units_maintenance(gov)` and
`player_improvements_maintenance(gov)`; for a GOVT with war weariness,
less 2n, 4n or 8n (twice that with high weariness) for each player in the
game at war with it whose `unknown_cb0` toward it is above 30, 60 or 120.
The civilization's favourite government (RACE 0x924) is worth 9/8 (7/8 of
a value below 1), its shunned one (0x920) 7/8 (9/8), truncated toward
zero. **The best government** (slot 0x1c) is the first of the highest of
those not the transition government whose tech it has (`has_tech`), or
-1.

**The government's update** (slot 0x20): where `government_timer` is not
above 0 and it is not in anarchy, a best government other than its own
starts a revolution (`player_start_revolution`), and then, unless the
civilization has trait 4 (short anarchy, as `anarchy_length`), the timer
is 16 plus `unknown_9c`. The trait is asked again in that sum, where it is
known to be false, so its 8 never apply. **The turn's revolution** (slot
0x24, from the production phase): a timer above 0 counts down; else a
draw of 1 in a chance (`random_int`) calls slot 0x20. The chance is 64,
128 while its golden age lasts (`turn` before `golden_age_end`), halved
at peace (`war_count(1)` 0, which counts the wars plotted, contact bit
0x20) and with trait 4; under a GOVT of war weariness divided by 1, 2 or
4 (2, 4 or 8 with high weariness) for each player at war with it whose
`unknown_cb0` is above 30, 60 or 120, else multiplied by `war_count(0)`
plus 1; at least 1. **Mobilization** (slot 0x28): outside anarchy, not
mobilized already (`mobilized` 1) and knowing a tech of flag 0x20, with a
capital: the aggression (`relations[q][13]`) it suffered from each player
q in the game at war with it that has cities on its capital's landmass
(`players_cities_on_landmass[q][landmass]`), less q's from it, summed; above
32 it mobilizes (`mobilized` 1, `player_recompute_gains`).

**A tech's value** (`Leader_ai_eval_technology`, slot 0x54, `ret 0xc`,
`(tech, ai, noise)`): `ai` for its own research (`choose_research`, and
the advisors' suggestion), clear for a trade (`docs/re/diplomacy.md`). It
starts from 40, 48 (`ai`) or 42 for TECH flag 1, and adds by flags: 4
(2), 2 (4), 4 (8), 1 each (0x10 to 0x80), 8 or 2 (`ai` or not) each for
0x100 to 0x800, 2 (0x1000), 4 (0x2000), 8 (0x4000), 2 (0x8000), 2
(0x10000), 1 without 0x20000, 8 (0x40000). Then 1 for each worker job and
16 for each resource that needs it; 1 for each tech it leads to (a
prerequisite of), and in a game of flag 2 [guess: the space race] 1 for
each spaceship part those make buildable that is not a wonder built
(`game_wonder_built`); for each unit type available to its civilization
that needs it 2, and for an offence or defence one (strategy bits 0 or 1)
4 more and, without required resources, 0x80 or 0x40 (trait 0, asked
either way [guess: militaristic]), 4 for a trade; 0x40 or 4 for a defence
type where it has no defensive units (`units_by_strategy[1]` and
`unknown_148[1]`), 0x20 or 4 for a naval transport where it has none
(`units_by_strategy[10]`); 1 for each government; for each building that
is not a wonder built 2, 4 more for a wonder, 16 or 4 for BLDG flags
0x1800, 1 for a spaceship part in a game of flag 2, and its flavours'
affinity with the civilization's (`flavors_affinity`) less 50; 2 for each
citizen kind. A positive value adds, for a trade, the tech's cost
(`player_tech_cost(tech, 1)`), for its research 256 / its turns of
research (`player_research_turns(tech, 1)`), and with `noise` outside a
network game two draws of `random_int(32)` (the branch to `rand`, which
the flag at 0x0076743b / 0x0074d09b chooses, follows a second test of
`is_multiplayer` that the first rules out, so it never runs). Flags 0x10,
0x20 or a government double it, and the spaceship parts double it again.
For its research, outside a person's player, half again where the game's
per-tech mask (`Game+0x510`) shares a bit with the civilization's
`build_often`, divided among the players in contact that research it (at
most 4); for a trade, doubled where at most one player in contact knows
it, scaled by the research left where it is its own research, and taken
2/3 of. Then times 0.3 plus 1.5 where the civilization's affinity with the
tech's flavours is 100 or more, 1 where the tech has none, else the
affinity squared times 0.0001 (x87, at the guest's precision, truncated);
times 1.5 for TECH flag 0x80000; 2/3 of it for flag 0x20000 unless an
offence or defence unit type cleared that or the affinity is 90 or more;
at least 10. **The suggested research** (slot 0x58, `ret 4`) is the first
tech of the best value above 0 (`tech_value(tech, 1, noise)`, through the
vtable) that it can research (`player_can_research`), else the tech
count.

**A map's value** (slot 0x5c, `ret 8`, `(other, own_territory)`): over
the map's tiles that other has explored (`explored`, by other's id), in
other's territory alone with `own_territory` (the tile's
`get_territory`): one it has not explored is worth 1 on water, else 4,
and 8 more for a person's player where at most one player in the game
has explored it; one it has explored, 2 where other's view of the
overlays (`get_overlays(other)`) is the tile's own and its own view is
not. The sum, where positive, is divided by 16, and at least 1. The
deals' value of maps and the espionage's theft of one ask it.

**The war target** (`Leader_begin_turn`'s choice, 0x0043b360, and its
helpers) is in `docs/re/diplomacy.md`, "The AI's attitude"; the bit 0x20
it sets in the target's `contact` counts as a war in `war_count(1)`, which
the turn's revolution reads above. The resources' values
(`Leader_ai_eval_strategic_resource` and `_luxury_resource`) are there too,
"The AI's value of a deal".

## The AI's city sites

`civ3/game/ai_city_sites.cpp` (`native`, #214); Steam's addresses, then
GOG's.

**A site's value** (`Match_ai_eval_city_location`, 0x00444250 /
0x00442480, `game_city_site_ok(x, y, player, fussy, details)`, a thiscall
of the game that reads no `this`, `ret 0x14`): 0 where
`map_city_site_blocked(x, y, player, 1)` holds, where the tile is another
player's territory (`get_territory`), where a city stands within two
tiles (`tile_has_city` on the 25 nearest, `neighbor_offset` 0 to 24,
wrapped), or where of the city's 21 tiles 4 or more beyond the first ring
are another's territory or 10 or more lie in a city's area (features bit
17, which a city sets on its area, `docs/re/cities.md`). Otherwise
1,000,000, plus 4 for the site's feature 23 and 8 for a sea beside it
(`map_sea_direction`), neither where `fussy`, 4 for fresh water
(`map_has_fresh_water`), and over its 21 tiles: 1 for a resource that is
not tradable, 4 (2 beyond the first ring) for a tradable one, twice that
where the player's capital lacks it (`city_has_resource`), 1 more for a
luxury; 1 for a river; and by each tile's food, shields and commerce
(the terrain's yield, mining and irrigation bonuses as the AI counts them,
the resource's, food 2 on the site itself, 1 food on water and 1 shield
on water of a landmass above 20 tiles or a plains tile of feature 16
[guess: pine forest]): twice the tiles of food above 2 with shields, those
of food above 2 with commerce, half those of food above 1 with shields or
commerce, a third of those of food above 0 with either, less those of no
food; less twice the tiles in cities' areas and those another player
occupies (`combat_occupier_at`). The nearest city (`find_nearest_city`)
takes 4 where it is another's, and 8 for each tile its distance
(`unknown_009e5ce4`) is off 5. `fussy` (the start's and the new game's
choices [guess]) then needs an irrigable site (`tile_irrigation_bonus`),
divides by the 9 tiles' water, by 16 without a luxury within 45 tiles, by
the coast within 20 tiles, by 64 with one good tile around it and 128 with
fewer than two strong ones (none: 0), by 256 without fresh water but with
a river within 45 tiles or a lake within 77 (`map_river_within`,
`map_lake_within`), else 512, and by 1024, 2048 or 4096 on coast, desert
or tundra. The result is at least 1; `details` takes the last tile's
food, shields and commerce and the counts. Where no tile of the area
reaches its yields (every one in a city's area, which the count of them
refuses but near a corner of the map), the three are the original's
locals it never set, which the rewrite reads as it does; only the
interface's advice on a site (0x005bf9b2, through 0x005c0670) passes
`details`. Steam's data holds 0x00444e49
("IND\0" at 0x0069ec34) and GOG's 0x0044314c ("L1D\0" at 0x00730a68),
inside the function, which the recompiler's scan takes for entries
(`stray`).

**A landmass's site** (0x0044bc60 / 0x00449cf0, player's, `ret 4`):
whether a tile of the landmass is a site for it (value above 0), the
first by index. `City_ai_choose_production` asks it.

**A site's claim** (0x0044f4a0 / 0x0044d450, unit's, `ret 8`): false
where another unit of its owner of strategy bit 13, or bit 10 carrying
one (`count_units_at(x, y, 0xb, 0xd, id, -1)`), has a target
(`target_x`, `target_y`, unit+0xb8) within 5 tiles of (x, y), by the
longer distance less half of what the shorter adds over half.

**The settlers** (0x004619a0 / 0x0045f630, strategy bit 13): a player
without cities founds one where its settler stands unless the spot is
blocked (`unit_found_city(ansi_empty, -1)`). With twice the optimal
number of cities, or without its flag 4 (player+0x40), the settler joins
the city it stands in (where `city_not_capped_or_starving`) or
disbands; outside a city it waits (state 0x1d) and disbands where that
leaves it idle. Otherwise it takes the best site within 4 tiles (3
outside its owner's territory) on its landmass, unclaimed, that the path
search (flags 0x601) reaches within as many turns, and founds a city
where it stands where that is the best and no enemy is near
(`player_find_enemy_near(..., 0x51, 0)`). Near an enemy its slot 0x24
answers two bytes: unless the second says go on, it fortifies, or waits
for an escort (state 0x1c) where an enemy is near enough for flags 0x31
and the first is clear. Then it follows its path (`unit_pop_next_move`),
waits for its escorts (0x004506b0, #217), sets off for its site (0x701),
boards a transport where it stands (`Unit_find_transport`, 0x0044ee40,
#217), goes to the nearest transport in one of its owner's cities on its
landmass (0x21, then 0x121), or sets off for the nearest site of its
landmass, the best of the nearest (0x601, then 0x701). With nothing to
do it waits (state 0x1d), and fortifies where that leaves it idle.

## Hand-written

`player_construct`, `player_base_construct`, `player_write`,
`player_read` and `player_record_size`, at `readable`: they keep no frame
(kept.json lists nothing of theirs).

The tester (`tools/recomp/tests/players.py`) gives them a player with
lists, arrays and DataIOs whose vtables are callbacks returning their size
plus 8, the buffer the write writes and the records the read reads for the
format it sets, and stubs the C++ runtime's vector constructor, which the
base's constructor passes the list constructor (the stub zeroes the lists).

Not hand-written: the destructors, the static initialiser, the embedded
classes' methods and the array functions the read calls.

A player's new city (C3X's `Leader_create_city`) and the name of its next
city are hand-written with the founding of cities, at `native`
(`civ3/game/city_founding.cpp`, `docs/re/cities.md`, "Founding a city").
A player's capture of a city (C3X's `Leader_capture_city`), the change of
owner (C3X's `Leader_do_capture_city`), the razing of a city it takes, its
new capital and the loss of its spaceship are hand-written with the taking
of cities, at `native` (`civ3/game/city_capture.cpp`, `docs/re/cities.md`,
"Taking a city"). Its end is
hand-written at `native` (`civ3/game/player_end.cpp`, "A player's end"
below).

## The capital and the spaceship

A player whose capital another takes (the change of owner, Steam
0x00570bb0 / GOG 0x00564800) loses its spaceship first, then records the
loss: `capital_taker` the taker's id, `capital_loss_turns` 1 (its turns of
likelier culture flips, `docs/re/cities.md`, "The culture flip"). Then its
new capital:

- **The new capital** (`player_choose_capital`, Steam 0x0044a1a0 / GOG
  0x004482b0, `(city lost)`; also City_raze's, 0x004b5e9a / 0x004aeebc,
  for the same pair of calls after the spaceship's): of its other cities
  (the city list's, not the lost one), the one with the highest score,
  the first of equals, and none for a score of 0 or less: its citizens
  (+0x138), plus `count_units_at(x, y, 4, -1, 0, -1)` of its tile, plus
  twice `city_count_citizens_of_race` of the player's race, plus for each
  of the 288 tiles around it (`neighbor_offset` 1 to 0x120, wrapped as the
  map wraps, on the map) with a city of the player's but the lost one,
  1 plus that city's level (`city_size_level` inlined: 0 to 2 by the RULE's
  `scenario_city_level_max_size`). `player_set_capital` with it, and
  `city_add_or_remove_improvement(b, 1, 0)` for the first BLDG record of
  flag bit 0 (`center_of_empire`, the palace) if there is one; or
  `player_set_capital(0)` without one. The change of owner then removes
  the palace (each improvement of that flag) from the city lost.
- **The spaceship** (`player_lose_spaceship`, Steam 0x0056f4c0 / GOG
  0x00563220, `(taker)`): each of `spaceship_parts` above 0 set to 0;
  where one was, a message to the loser on the screen (LOSTSPACESHIP,
  the taker's noun) or to the taker on the screen (DESTROYEDSPACESHIP, the
  loser's adjective), through the popup form's slot 0x170.

## A player's end

`players::check_elimination(landmass, killer, forced)`
(`player_check_elimination`, Steam 0x00574d60 / GOG 0x00568950, thiscall,
`ret 0xc`, `civ3/game/player_end.cpp`, at `native`) checks whether a player
that lost a city or a unit on `landmass` to `killer` is out of the game,
and ends it if so; eax is 1 where it is out (or was), else 0. `civ3/overrides.toml`
named it `player_landmass_changed` before #188. Its callers are the capture
and the change of owner (`docs/re/cities.md`, "Taking a city"), the razing
(`City_raze`, "Razing and losses"), a unit's despawn (`units::despawn`,
`docs/re/units.md`), a unit of a city's last citizens
(`cities::spawn_unit_if_done`) and the rest of its 161 calls of #184's
count. `forced` is a byte; GOG's partner is its `City_raze`'s call
(0x004af4b6, where Steam's is at 0x004b6478), with the same code but for
where the frame keeps two flags and the network's players' size (below).
The table of its branches and the sessions that take them is in
`docs/re/cities.md`, "Capture, culture flip and a player's end".

1. The barbarians (id 0) are never out (0). A player not in the game
   (`Game::player_bits`) goes to the network's clean-up (step 9).
2. Unless `forced`: outside regicide (`Game::flags` 0x1800) a player of a
   city (`city_count` above 0) stays (0); else a unit of its whose type's
   `worker_actions` has bit 1 (founds cities) keeps it, or in regicide one
   of ability 0x1d (a king, `unit_has_ability`), whatever its cities.
3. Its contacts: for each other player in the game (by `players_id`),
   its `embassy` and `spy` of the other and the other's of it
   are 0 (`players_embassy`, `players_spy`: the embassies and the
   planted spies, `docs/re/diplomacy.md`). Its bits in
   `Game::human_players` and `player_bits` and its race's in
   `Game::races` (0x6c, a bit per RACE of a player in the game) are
   cleared.
4. Its cities of any citizens are razed (`City_raze(killer, 1)`); its
   colonies and airbases removed (`colony_remove(0)`, `airfield_remove(0)`),
   then the trade network's resources recomputed where there was one
   (`trade_net_recompute_resources(0)`); its radar towers and outposts
   removed. Its units despawn (`unit_despawn(killer, 0, 0, 1, 0, 0, 0)`,
   keeping their landmass), but those of ability 0xd **[guess: which]**, and
   those without hit points (`clamp_int(max_hit_points - damage, 0, 9999)`
   0) that have no ability 0x12.
5. **A new start**: an AI's (it was not a person's), on a landmass (not
   -1), once (its flags' bit 1 clear), in a game whose flags have 0x80.
   Each tile of the map by index (`tile_count`, the index's row and column
   by the half width, `idiv`) of the landmass that no one holds
   (`holder_at(x, y, -1, 1)` -1), with none of the 121 tiles around it
   (`neighbor_offset` 0 to 0x78, wrapped) in anyone's territory nor
   occupied by another player's units (`occupier_at(x, y, -1, 1)`), is
   scored by `Match_ai_eval_city_location` (`game_city_site_ok(x, y,
   player, 0, 0)`); the best above 0, the first of equals, gets its new city
   (`Leader_create_city(x, y, -1, -1, 0, 1)`). There it gets three units of
   the city's defensive type (its `method_20(0, 1)`), one of its
   `best_unit_type`, the RULE's two start units, its civilization's king
   (`king_unit`) with regicide where the GAME section places kings (seven
   with mass regicide, 0x1000), and with the flag games (0x24000) where it
   places captured units, the RULE's flag unit unless a unit is its flag
   already: a captive whose race's player (`race_player`, its byte) it is,
   or one of its race whose type has the AI strategy bit 18. Each through
   `player_spawn_unit(type, x, y, -1, -1, 0, 0, -1)`. Its treasury is its
   gold plus ten times the RULE's start (`scenario_start_gold`), set as the
   treasury's setter sets it; its flag of a new start set, and its bits in
   the game back; 0. Without a place or a city, the end goes on.
6. Its deals: with each other player in the game
   (`player_cancel_deals(other, 0)`, 0x0050a440 / 0x00500830), and each such
   other's of kinds 1 and 2 with a third against it
   (`player_cancel_pact(third, kind, player, 0)`, 0x0050d6b0 / 0x00503a10)
   **[guess: a military alliance and a trade embargo]**. Each other player
   in the game at war with it (`players_at_war`) and mobilized
   (`players_mobilized` 1) is no longer, and its cities recompute their
   yields and happiness.
7. Its `destroyed_by` (0x11b5, a byte, -1 from the constructor) is the
   killer. **The person playing** (the screen player): the winner is the
   killer, but for the barbarians the player of the best score
   (`score`, a float compared on the x87 from -1.0, strictly above, from
   player 31 down, of those up to `Game::unknown_144`, not itself) or none
   (-1). Outside a hotseat game (`Game::is_offline_mp`), the game's
   `end_kind` is 1 and its `winner` the winner, and the main loop's flags of
   going back to the menu and of quitting are set (`docs/re/exe-os.md`);
   where no end was under way (`end_kind` was -1), the network layer
   closes in a network game (0x0049f3e0 / 0x00499940) and the game ends
   (`game_end(1, winner)`, 0x004f9fb0 / 0x004f0e60, "The end of a game" in
   `docs/re/exe-os.md`).
8. **Another player**: the main screen's message of it
   (0x004e5870 / 0x004dce90, `CIV_DESTROYED`, `(player, killer)`), which
   belongs to the interface and stays a call.
9. In a network game, each of the network's eight players (0x0093283c /
   0x00910274, entries of 0x644 bytes in Steam and 0x63c in GOG) whose id
   is the player's is dropped (`mp_object`'s 0x00472300 / 0x0046f880, of
   its index from 1) **[guess: what the call does]**; 1.

The function keeps no frame bytes (`kept.json`), and keeps
`neighbor_offset`'s offsets where its frame has them (-8 and -4).

In the golden master's sessions (markers on each block, Steam's build,
#188), the end's test runs in every session; a Settler keeps a player
without cities in campaign, the king's test in regicide; the end in
defeat, fate, rebuff, regicide and wonders, with the cities razed in
regicide, the contacts and deals (defeat, fate, rebuff, regicide); the new
start's search in fate, rebuff and wonders,
which find a place and start anew (Spain), with units of its defensive
and best types and the start units; the person's end in defeat and
regicide (the barbarians' best score in regicide), and another's message
in fate and rebuff. Not reached there: the kings and flag units of a new
start, a unit of ability 0xd kept, a unit without hit points, a colony or
airbase removed, a mobilized enemy's demobilization, and the network
game's parts.

The `overrides` suite's tests make the taking of cities' world
(`unit_move.py`'s `capture-` kinds), with what the end reads beyond it:
the game's flags of regicide and a new start, its end's kind, hotseat
byte and last player, the GAME section's rules of kings and flag units,
the players' scores, flags, mobilization and wars, the loser now and then
without cities, unit types that found cities or are flag units, the units'
races and captives' races, and now and then a map of no one's territory
whose occupiers' stub gives none (`city_turn.NO_OCCUPIERS`); the razing,
the deals, the game's end, the network's close and drop and the message
are stubs. With markers on each block, a run of the tests (Steam) reached
every branch but a captive's race of its own player (`race_player` is a
stub).

## The enemy scan

`find_enemy_near(x, y, by_sight, at_war_only, at_peace_only, barbarians,
camps_need_units, neighbours, int* found)` (Steam 0x0044b760, GOG
0x00449810; thiscall on the player, `ret 0x24`, the result in al) is
hand-written (`civ3/game/enemy_scan.cpp`). The path search's movement cost
calls it for every tile it explores (#63), about 8600 times per pass of the
turn loop in `saves/idle_workers_gog.SAV`.

It looks at the neighbours 1 to `neighbours - 1` of (x, y), in the order of
`neighbor_offset` (0x005f66a0 / 0x005e6e50: rings around the tile, (x, y)
itself being 0; `docs/re/map.md`, "Distances, neighbours and lookups"), wrapped as the map wraps, and skips those off the map or on
another landmass than (x, y) (`Tile::get_landmass`, slot 0xb8). Then:

- for a player whose bit `Game::human_players` has, a tile it has not
  explored is skipped; on a tile it does not see now (`visible` and
  `visible_by_recon`, through three calls of tile at (x, y)), the holder is the
  owner of a city (0x0057a150 / 0x0056d770) or else of a building
  (0x0057a180 / 0x0056d7a0) on it, or else the barbarians where it has a
  camp (`has_camp(player)`, slot 0x1c), and the tile is skipped without one;
- otherwise the holder is the tile's occupier, with `by_sight` the one its
  combat would meet (0x00579cc0 / 0x0056d340, else 0x00579ff0 /
  0x0056d630), and the tile is skipped without one.

A holder counts unless it is the player itself, with `at_war_only` one it
is not at war with (`at_war[holder]`), with `at_peace_only` one it is at
war with, without `barbarians` the barbarians (0), or with
`camps_need_units` a barbarian camp (`has_camp(0)`) that at most one unit
holds (0x005b4350 / 0x005a6060 with (x, y, 0, -1, -1, -1)). The first that
counts gives true, and its neighbour's index in `*found` (0 otherwise). The
rest of eax is what the original leaves: the high bytes of `found` with
true, of the loop's counter with false.

The two releases differ only in the registers their variables are in
(Steam keeps the player in edi, x in ebp and half of x in bx, GOG in ebx,
edi and bp; y in esi). The hand-written function keeps none of its frame
(`kept.json`) but the neighbour's offsets, whose addresses it passes to
`neighbor_offset` (hand-written too, called directly), below which it calls
the queries of who holds a tile (hand-written too, `docs/re/map.md`, "Who
holds a tile") directly.

The tester runs it over a world (`tools/recomp/tests/world.py`): a small
map whose tiles hold copies of the game's methods it calls, a player, the
human players' mask, and stubs of the queries of who holds a tile.

## Techs, wonders and sight

The player's queries that the tile's road methods, the unit's queries, the
path search's cost and the city's turn call (#114). They are thiscall on a
player, the same instructions in both releases but for addresses and the
scheduling of a few loads, and hand-written at `native` in
`civ3/game/player_queries.cpp`, as `civ3::players::*`.

| Function | Steam | GOG | `ret` | Calls |
|---|---|---|---|---|
| `has_tech(tech)`: whether it knows a tech, in al | 0x0056d5a0 | 0x00561440 | 4 | 753,543 |
| `knows_tech_with_flags(flags)`: whether it knows a tech whose flags include all of `flags`, in al | 0x0056d5e0 | 0x00561480 | 4 | 8,266,905 |
| `count_wonders_with_flag(flags, City* only)`: its wonders whose `wonder_flags` have one of `flags` | 0x005667e0 | 0x0055a8d0 | 8 | 632,177 |
| `count_wonders_with_small_flag(flags, City* only)`: the same by `small_wonder_flags` | 0x00566930 | 0x0055aa10 | 8 | 47,868 |
| `has_wonder_doubling_happiness_of(building)`: whether one of its cities has a great wonder that doubles the building's happiness, in al | 0x005666f0 | 0x0055a7e0 | 4 | 50,609 |
| `sees_tile(x, y)`: whether it sees the tile now, 0 or 1 in eax | 0x004af030 | 0x004a8350 | 8 | 9,716 |

Calls are summed over `golden.sh`'s seven sessions (#108). GOG's
0x0055a8d0, which `recomp.match` paired at a low similarity, is the same
code as Steam's 0x005667e0 but for the order of two loads in the small
wonders' branch. C3X calls the last four `Leader_count_wonders_with_small_flag`,
`Leader_has_wonder_doubling_happiness_from` and `Leader_is_tile_visible`
(the first two have no C3X name).

**Who knows a tech.** The game's `per_tech_1` (`Game+0x4f4`, one dword per
TECH record) is a mask with bit `id` of each player that knows the tech.
`has_tech` returns true for -1 (what a record without a required tech
holds), false for the tech count, and otherwise tests the player's bit, the
shift taken modulo 32 as `shl` takes it and the index unchecked. Its
callers pass a record's tech field: a building's `obsolete_by`, a worker
job's tech (the tile's `has_road` and `has_railroad`, `docs/re/map.md`).
`knows_tech_with_flags` goes through the TECH records (count
and array read once) for one whose `flags` (+0x68) have all the bits of
the mask and that the player knows; every call site passes a single bit,
from 1 to 0x100000 (Ghidra's export). Their results are bools in al: the
rest of eax is the tech, or the loop's counter. Callers read only al but
in one place, a city's function (Steam 0x00507b30, GOG 0x004fe170) that
merges what `has_tech` left, through a city query that returns its result
(`city_improvement_obsolete`, 0x004b3c60 / 0x004accc0, `docs/re/cities.md`,
"The queries"), with a
byte it loads into al and masks to it (`mov al, [m]; mov ecx, eax; and ecx,
0FFh`), so `returns = "al"`: `overrides.check_returns` lets merges read the
rest (`docs/re/stack.md`, "Classes").

**Wonders.** A BLDG record's `characteristics` (+0xf0) has bit 2 for a
great wonder and bit 3 for a small wonder (`biq::Building::wonder`,
`small_wonder`): the queries look a great wonder's city up by
`game_wonder_city` (`Game::per_building_1`, `docs/re/map.md`) and a small
wonder's in the player's `unknown_15e8` (by BLDG record), both ids in the
city list, which a missing slot, an id out of its range or an empty slot
leaves without a city (`IdList::object`, `docs/re/cities.md`). A wonder
counts for the player when the city's `owner` byte equals its whole `id`.
Only buildings whose `required_government` is -1 or the player's
`government` count. The two counts differ in the field they match `flags`
against and in the order of the branches: by `wonder_flags` a building with
both bits is a great wonder, and a great wonder whose `obsolete_by` tech the
player knows (the test of `has_tech` inlined: not for -1 or the tech count)
does not count; by `small_wonder_flags` it is a small wonder, and obsolete
great wonders count. With `only` set, only that city's wonders count.
`has_wonder_doubling_happiness_of` looks for a great wonder (bit 2) whose
`doubles_happiness_of` (+0x84) is the building, of the player's
government, not obsolete, in a city of the player's. Its eax holds the
building count with false, the city's address with true, both with al set;
callers read al.

**Sight.** `sees_tile` computes `tile_at`'s index inline, unchecked
(`(width >> 1) * y + (x & 0xffff) / 2`, 16 bits of it), looks the tile up
four times through `map_tile`, and tests the player's bit (modulo 32) in
the OR of the tile's `visible[0..2]` and `visible_by_recon`, which the enemy
scan tests the same way.

The tester's `query-player` (`tools/recomp/tests/player_queries.py`)
writes a world for them: TECH and BLDG records of a few, none and negative
counts, the game's masks and wonders' cities, the city list with cities
mostly of the player's, and a player whose id among the edge cases is 0,
31 and one with a high bit set. `sees_tile` runs over the enemy scan's
world.

## Sight

What a player knows and sees of the map: its bits in the tiles
(`docs/re/map.md`, "Tiles"), which these thiscall methods of the player set
and clear (#173). They take the tile's (x, y) and pop 8 bytes (0xc with
`building_sees_tile`'s flag); all look the tile up by `tile_at`'s index
inline and unchecked, again for each read and write, and take the player's
bit as `1 << (id & 31)`. They are hand-written at `native` in
`civ3/game/sight.cpp`, as `civ3::players::*`, the same code in both releases
but for the registers and one branch of Steam's (below).

| Function | Steam | GOG | Calls | What |
|---|---|---|---|---|
| `reveal_tile` | 0x00567100 | 0x0055b1a0 | 240,296 | explored, and the overlays remembered (below); C3X's `Leader_reveal_tile` |
| `see_by_units` | 0x00566cf0 | 0x0055ad90 | 80,671 | sets `visible[0]`, then `reveal_tile` |
| `unsee_by_units` | 0x00566ac0 | 0x0055ab70 | 39,330 | clears `visible[0]` |
| `see_by_buildings` | 0x00566df0 | 0x0055ae90 | 0 | sets `visible[1]`, then `reveal_tile` |
| `unsee_by_buildings` | 0x00566d50 | 0x0055adf0 | 0 | clears `visible[1]` |
| `see_by_territory` | 0x00566f90 | 0x0055b030 | 2,943 | sets `visible[2]`, then `reveal_tile` |
| `unsee_by_territory` | 0x00566ef0 | 0x0055af90 | 273 | clears `visible[2]` |
| `see_by_air_recon` | 0x005670a0 | 0x0055b140 | 0 | sets `visible_by_recon`, then `reveal_tile`; C3X's `Leader_reveal_tile_by_air_recon` |
| `unsee_by_air_recon` | 0x00566ff0 | 0x0055b090 | 0 | clears `visible_by_recon`; C3X's `Leader_clear_tile_air_recon` |
| `set_radar_cover` | 0x00566e50 | 0x0055aef0 | 0 | sets `radar_cover` |
| `clear_radar_cover` | 0x00566ea0 | 0x0055af40 | 0 | clears `radar_cover` |
| `building_sees_tile(x, y, radar_only)` | 0x00566b60 | 0x0055ac10 | 0 | whether one of its buildings sees the tile, in al |
| `refresh_unit_sight()` | 0x00567430 | 0x0055b4b0 | 8 | its units' sight again, no arguments |

The calls are those of `golden.sh`'s eleven sessions on a Steam coverage
build at 7c7ce0b; the borders session (#172) reaches the zeros but the air
reconnaissance's two, which no session does.

**Who sets what.** The words are the player's sight through its units
(`visible[0]`, a unit's sight 0x005c8cb0, which units' #179 hand-writes),
through its colonies, airfields, radar towers and outposts (`visible[1]`,
set and cleared as they are built and removed, units' #180 and #181),
through its territory (`visible[2]`, a tile's change of hands 0x005e2e50,
#175) and through air reconnaissance (`visible_by_recon`,
`Unit_perform_air_recon` and `Unit_clear_air_recon_visibility`, #182). A
radar tower's creation (0x005ead90) and removal (0x005eaed0) alone set and
clear `radar_cover`, which the defence bonus of the buildings at a place
reads (`docs/re/cities.md`, "The queries") and `sees_tile` does not.

**The setters** set the player's bit of their word and reveal the tile.
**The clearers**, for the main screen's player (`screen_player`), first
redraw the tile (the main screen's 0x004f5fe0 / 0x004ed0c0, `(x, y)`), then
clear the bit, and store what `get_overlays(0)` gives now in the tile's
`seen_overlays[id & 0xff]`: what the player is shown of a tile out of sight
is what it was when it went out of sight.

**Revealing a tile.** For the main screen's player, the tile marks the map
for a redraw (`map_redraw`, 0x00a4a9c4 / 0x00a281c4) where it has a city
(`tile_has_city`), or `has_goody_hut(0)`, `has_camp(0)`, `has_road(0)` or
`has_railroad(0)`, asked in that order until one is true; then the tile is
redrawn and the main screen's part of the map to redraw widened to it
(0x004e6bf0 / 0x004de210 **[guess: its dirty rectangle, whose bounds start
at -1]**). Then, where the player's bit of `explored` is clear, it sets the
bit and counts the tile in its `tiles_discovered` (0xa8); for the main
screen's player that also sets bit 0 of `map_view_flags` (0x00a31588 /
0x00a0ed88, whose bit 1 debug mode's toggle sets, `docs/re/debug.md`) and,
at 35, 55 and 75 tiles explored, calls `advisor_close`. Last, the tile's
`seen_overlays` of the player are its overlays now, as the clearers store
them. Its callers read the upper half of edx, which the last call, the
tile's `get_overlays`, leaves.

**A building's sight.** `building_sees_tile` looks at neighbor_offset's 0
to 80 around (x, y) (the offsets in locals 8 and 4 below its entry esp),
each wrapped once where the map wraps and skipped off the map, and is true
at the first that has, of the player's (the tile's `building_owner`):

1. a radar tower (`has_radar(0)`) among the first 25;
2. unless `radar_only`, a colony (`tile_has_colony`) or an airfield
   (`has_airfield(0)`) among the first 9;
3. unless `radar_only`, an outpost (`has_outpost(0)`): among the first 49
   on mountains (terrain 6), else among the first 25. Off mountains both
   releases ask the terrain once more; Steam then tests for hills (5) and,
   either way, the first 25, as GOG does without the test.

Its result is in al, the rest of eax what the last test left; its callers
read al.

**The units' sight again.** `refresh_unit_sight` calls the sight
(0x005c8cb0, with `(0, 0, 0)`) of each unit in the unit list whose `owner`
is the player, reading the list's slots and last again after each, as the
sight can change them, then for the main screen's player, where its bit of
the game's `player_bits` is set, refreshes the message log (0x00618e20 /
0x006027c0 on `message_log`, a tail jump) **[guess: the main screen's
view]**. The borders' recomputation calls it for each player that lost a
tile (#175), and the multiplayer set-up (0x00499010). Its callers read the
upper half of edx: the list's slots after the loop, the player's bit for
the main screen's player, or what the refresh leaves.

The tester's `world-player` (`tools/recomp/tests/world.py`) is a player of
a world's map (`map-world`), its tiles explored now and then one short of
35, 55 and 75, with the main screen's player among the first and 31; the
units' refresh has a unit list of random objects (`id-slots`), whose owner
is the player now and then, and the game's `player_bits` of a few masks.
The main screen's methods, the advisor's close, the unit's sight and the
message log's refresh are stubs whose calls the call log has.

## Trespassers

`Leader_bounce_trespassing_units(other)` (C3X's name; 0x00571790 /
0x00565400, thiscall on the player whose units move, `ret 4`) is hand-written
at `native` (`players::bounce_trespassers`, #175). It is called where a
player agrees to withdraw its troops from another's territory or the AI
agrees to (the diplomacy's handler 0x00511470, cases 0x4b and 0x47 of its
answers, the golden master's withdrawal session) and by a network game's
message (0x00472360). For each unit of the unit list (slots and last read
again each time) that is the player's, stands in `other`'s territory, is
visible to `other` (`unit_is_visible_to(other, 0)`), is in no army or
transport (`container`, 0x60, is -1) and lacks hidden nationality (ability
0x11):

1. the trade network's search key is reset (`key_x`, `key_y`, `key_player`
   -1, `key_unit` and `key_flags` 0);
2. every tile of the map is a candidate that is no one's or the player's,
   that `holder_at(x, y, -1, true)` gives no one (-1) or the player, whose
   terrain is not impassable (TERR 0x7a), nor impassable by wheeled (0x7b)
   for a wheeled unit (ability 0); not sea (12) for a unit that cannot leave
   the coast (ability 0xb) whose owner knows no tech of flag 0x2000 and has
   no wonder of flag 1, nor ocean (13) for one that cannot leave the sea
   (ability 0xc) without a tech of flag 0x4000 (the terrain asked again for
   each); and land for a land unit, water for a sea unit, a city for an air
   unit (PRTO `unit_class` 0, 1, 2), any for another class;
3. its cost is the trade network's path from the unit (`set_unit_path(ux,
   uy, x, y, none, 0, 1, &cost)`, the cost a local 0x30 below the entry
   esp in Steam, 0x2c in GOG), or without a path 100 times the map's distance (`distance_x` and
   `distance_y`, as `map_distance` computes it); a quarter of the value at
   0x009e5ce4 / 0x009c34ec (`unknown_009e5ce4` **[what: not known]**, signed,
   towards zero) more where `find_nearest_city(x, y, player, landmass, -1, -1,
   0)` finds a city of the tile's landmass, or else of any; and 100 times
   that on another landmass than the unit's. The cheapest, the first of
   equals, wins;
4. on a candidate the unit moves there (`unit_move(x, y)`) and its state is
   cleared (`unit_set_state(0)`); without one it is despawned, in a network
   game through `mp_despawn(id, 0, 0, 0, 0, 0)` on the network object, else
   `unit_despawn` with seven zeros. A map without tiles despawns every
   such unit.

## The optimal number of cities

`player_optimal_city_count` (C3X's `Leader_get_optimal_city_number`,
0x00573ab0 / 0x005676c0, thiscall, `civ3/game/city_yields.cpp`) is the
number of a player's cities from which the corruption counts the nearer
ones twice: `docs/re/cities.md`, "Yields, corruption and happiness".

## The production phase

`player_do_production_phase` (C3X's `Leader_do_production_phase`,
0x0056c5a0 / 0x005604b0, thiscall, no arguments, `ret` 0;
`civ3/game/player_production.cpp`) is a player's turn between its cities'
and its units': 166 calls in `golden.sh`'s ten sessions (Steam, the
coverage build's counts).
The code is the same in both releases but for where the compilers placed
blocks. Its frame is 0x26f4 bytes; it passes the addresses of four locals
(a direction at 0x26cc below the entry esp, `neighbor_offset`'s offsets at
0x26c8 and 0x26c4, and a popup at 0x26c0), which stay there.

**The barbarians** (player 0) do nothing while the map's final barbarian
activity (map +0x10, C3X's `Final_Barbarians_Activity`) is not above 0, or
while the game's city count (game +0x38) is below 2n - 2, n the players in
the game (`count_set_bits` of `player_bits`, which the original asks anew
at each use). Late in the game is above 4n - 4 cities. Every tile of the
map's `tile_count`, its (x, y) from the index as `tile_at`'s inverse
(`idiv` by the half width), with a camp (the tile's `has_camp(0)`): while
the barbarians' land units (the words of `unit_type_counts` of the PRTO
records of `unit_class` 0, summed and cut to a word) are fewer than
(n - 1) * activity * 2, one draw in 8 (`random_int(8)`, the game's
generator) spawns there an `advanced_barbarian` late, else a
`basic_barbarian` (the RULE's), of the camp's tribe (`get_barbarian_tribe`),
through `player_spawn_unit(type, x, y, tribe, -1, 0, 0, -1)`, made a
conscript (`experience` 0). Late, while their sea units are fewer than
(n - 1) * activity / 2 (truncated), one draw in 8 asks the map
(0x005e79b0 / 0x005d8520, `map_sea_direction` here) for a direction from
the camp toward the sea for the player; a direction that is not 0 whose
tile (`neighbor_offset`, wrapped) is on a landmass of more than 20 tiles
(a sea, not a lake) gets a `barbarian_sea_unit` there, of the camp's
tribe. After the map, fewer camps than n - 1 place another
(0x0056ba60 / 0x0055f9f0, a random tile).

**The others**, in this order:

- At the turn its golden age ends (`golden_age_end` equal to the game's
  turn), each of its cities' yields and happiness are recomputed
  (`city_recompute_yields_and_happiness`), and the screen's player has
  `SUMMARY_END_GOLDEN_AGE` in the message log.
- A person's AI weights wear off: each unit type's (0x15f8) one toward 0,
  each improvement's (0x15e4) one down to 0.
- Each other player in the game it has no contact with may meet it
  (0x005674c0 / 0x0055b540, by player); an AI then runs vtable slot 0x2c.
- The treasury: `gold_key + gold_rest` is the gold. It earns the interest
  of its small wonders of flag 3 (C3X's `treasury_earns_5_percent`,
  `player_count_wonders_with_small_flag(8, null)`): wonders * gold / 20, at
  most 50 (truncated, so a negative treasury earns a negative interest).
  Then each other player in the game pays it `unknown_e30[it]` of the
  payer's (the gold of a deal a turn), at most the payer's treasury where
  the payer is a person in a network game; its cities' science and gold
  are collected (0x0056c230 / 0x00560160); and it pays each other player in
  the game its own `unknown_e30[other]`, at most its treasury where it is a
  person in a network game. Each change splits the treasury anew: a total
  below 0 is 0; `gold_key` is `timeGetTime() % total - 0x3039` (unsigned)
  for a total above 0, else `timeGetTime() % 0xd431 - 0x8235`, and
  `gold_rest` the total less it. The key is an obfuscation of the
  treasury in memory; its value changes nothing but the two fields. It is
  the only value split so: the split's constants are at 75 places in the
  Steam exe, every one of them writing a player's `gold_key` (one setter,
  inlined), and each read of the players' `gold_key` at its address sums
  it with `gold_rest`, so nothing checks the pair. **[guess: to keep a
  memory scanner from finding the treasury by its value]**; no developer's
  or community account of it was found.
- Maintenance: at one draw in 4, its units' first (C3X's
  `Leader_pay_unit_maintenance`) and its improvements' after, else the
  other way round. The improvements' (C3X's
  `Leader_sum_improvements_maintenance` under its government) comes from
  the treasury through `player_set_treasury`; one larger than the
  treasury empties it (split as above) and, at a difficulty (+0x30) of 1
  or more, sells an improvement of a city of its own (0x0056c370 /
  0x00560280, a random city's through 0x004c8b40).
- Research of the turn (0x0056e370 / 0x00562200), then the cities' and
  airbases' turn and the end of a scientific age
  (`player_update_cities_and_units`), which a network game of game type 2
  (0x009b2a80 / 0x00990390) leaves out.
- Government: under the scenario's transition government (anarchy)
  `unknown_9c` counts down to 0, at which it chooses one
  (`player_choose_government`); under a government whose `war_weariness`
  is 2, a war weariness (`player_war_weariness`) above 90 starts a
  revolution (`player_start_revolution`; "Government, anarchy and the
  ages").
- Its culture's turn (0x00502590 / 0x004f8e20, on `culture`), its war
  weariness's (`player_update_war_weariness`); for each other player in the game
  it has contact with, contact bit 6 (`military_map`) is cleared, and a
  `unknown_d90` that is not 0 becomes 0 at one draw in 3.
- An AI runs vtable slots 0x30, 0x24 and 0x28. Its rates are cut to its
  government's `rate_cap` (0x0056c410 / 0x00560320).
- The palace: the palace records at 0x00b93aa8 / 0x00b71288, 0xb0 bytes a
  player, earn levels (0x00589ae0 / 0x0057cda0); where one is due
  (0x00589a70) for the screen's player outside a network game and the
  GAME's 0x1a72 is 0, it plays sound 0x10, takes the level (0x00589a50)
  and shows `PALACE_VIEW_UPGRADE` (flags 0x40) on the popup it constructs
  on its stack, then the palace's screen (0x00b90658 / 0x00b6de38,
  0x005895d0) unless the popup was cancelled, and redraws the map.
- The screen's player hears `SUMMARY_LOW_TREASURY` where next turn's net
  is below 0 and the treasury plus it below 10. The net is its cities' gold
  (0x005695e0) + the others' payments to it (of players in the game,
  0x0047da70) + its cities' `commerce_net` and `corruption` + the interest,
  less its cities' corruption (0x00569790) and `luxury` and `science`
  yields, its units' and improvements' maintenance (C3X's
  `Leader_sum_unit_maintenance`, `Leader_sum_improvements_maintenance`)
  and its payments to the others (0x00569690). (The sums are the
  original's, odd as they read.)

The tester gives it a cities' world's owner or the barbarians
(`phase-player`, `tools/recomp/tests/city_turn.py`) with the players'
treasuries, payments, contacts and vtables, and stubs every function it
calls but the hand-written ones; `map_sea_direction`'s stub writes a
direction of 0 to 7. The original inlines the popup's destructor
(`popup_destruct`, 0x00427180 / 0x00425a60), whose calls the call log
has one by one, so the hand-written code makes the same calls. Its loops
over the players end at a field past the 32nd, which is why the tester
keeps `players` and the 0x48 bytes after them in one piece.

The government session (`saves/iroquois_democracy_war_weary.SAV`, a
Democracy at war at a war weariness of 2000) reaches the revolution, the
palace's upgrade with its screen, and six turns later the end of anarchy,
once each; the other sessions reach the barbarians' units and camps
(0x0056ba60 runs 8 times) but none of those three.

## Income and maintenance

The money of a player's turn, which the production phase calls
(`civ3/game/player_economy.cpp`, native in both releases), read from
Steam's disassembly; the code is the same in both releases but for the
compilers' arrangement of blocks (`recomp.match` pairs each, the four
helpers of the units' support as the same code). All are thiscall on the
player but `government_unit_support`, a stdcall. "Its cities" are the city
list's slots up to `last`, read anew after each, whose city's `owner` byte
is the player's id; the players' loops go from 1 to 31, through the
`players_` globals where they index another player.

| Function (Steam / GOG) | What |
|---|---|
| `player_set_treasury(amount)` (0x004c9b30 / 0x004c2350, C3X's `Leader_set_treasury`) | the split of the treasury into `gold_key` and `gold_rest` ("Fields"); a negative amount is 0 |
| `player_collect_income()` (0x0056c230 / 0x00560160) | for each of its cities: status bit 5 (0x20) set while its order is an improvement (type 1) whose BLDG `flags` has 0x80000, else cleared; `city_net_commerce(1, 0)` added to `research_bulbs`, then `city_net_commerce(2, 0)` to the treasury, split anew |
| `player_cities_gold()` (0x005695e0 / 0x0055d550) | its cities' `city_specialist_commerce(2, 0)` (0x004b3980, recompiled), summed |
| `player_cities_corruption()` (0x00569790 / 0x0055d6f0) | its cities' `yields[corruption]`, summed |
| `player_gold_paid()` (0x00569690 / 0x0055d600) | its own `unknown_e30[q]` of each player q whose id's bit is in `Game::player_bits`: what it pays a turn |
| `player_compute_income()` (0x00569df0 / 0x0055dd50, C3X's `Leader_compute_income`) | next turn's net: its cities' `commerce_net` + `corruption`, what each player q in `player_bits` pays it (q's `unknown_e30[id]`), its cities' gold, and the interest of the treasury (`player_count_wonders_with_small_flag(8, null)` × gold / 20, at most 50, truncated); less its cities' `science`, `luxury` and `corruption`, its units' and improvements' maintenance under its government, and its `unknown_e30[q]` for each player q that `player_in_game` (0x0047da70) says is in. The production phase's warning of a low treasury inlines another version of it (above) |
| `government_unit_support(player, government, cost, free)` (0x00544c80 / 0x0053a960, C3X's `get_unit_support_info`) | the GOVT's `unit_cost` into `cost` and the units it keeps free into `free`, each unless null: `free_units` plus, for each city of the player's (its `owner` byte against the whole argument), `free_units_per_town`, `_per_city` or `_per_metropolis` by its size against the RULE's `city_level_max_size[0]` and `[1]`, at least 0. A government of `free_units` -1 gives a cost and support of 0 |
| `player_free_unit_count(government)` (0x00569330 / 0x0055d2a0, C3X's `Leader_get_free_unit_count`) | that support, and for an AI (not in `Game::human_players`) the game difficulty's DIFF `bonus_per_city` × its `city_count` + `additional_free_support` |
| `player_maintenance_free_units()` (0x005690c0 / 0x0055d030, C3X's `Leader_count_maintenance_free_units`) | its units in the unit list (`owner` its id) of another race than its own, or of a PRTO with `requires_support` 0 |
| `player_spare_unit_support(government)` (0x00569140 / 0x0055d0b0) | those units + the free count − its `unit_count`, 0 where that is negative |
| `player_units_maintenance(government)` (0x005693a0 / 0x0055d310, C3X's `Leader_sum_unit_maintenance`) | 0 without a city; else (`unit_count` − the free count − the free units) × `cost`, 0 where that is not above 0 |
| `player_pay_unit_maintenance()` (0x0056a070 / 0x0055dfd0, C3X's `Leader_pay_unit_maintenance`) | that cost under its government from the treasury, with a city and a cost above 0. A cost above the treasury takes the treasury, and at a `difficulty` of 1 or more the unit its vtable slot 0x34 gives goes: `NOSUPPORT` with the unit's name (its own or its type's) for the screen's player, then `unit_despawn(0, ...)`, or in a network game the network's (0x00476f70, by its id). The popup is `get_popup_form`'s, asked for at the start whatever happens |
| `player_improvements_maintenance(government)` (0x00569040 / 0x0055cfb0, C3X's `Leader_sum_improvements_maintenance`) | its cities' `upkeep` where the GOVT's `requires_maintenance` is not 0, else 0 |
| `player_recompute_maintenance()` (0x00568f90 / 0x0055cf10, C3X's `Leader_recompute_buildings_maintenance`) | each city's `upkeep` anew: the maintenance of each building it has (`city_has_improvement(b, 0)`) that is not obsolete |
| `player_sell_improvement()` (0x0056c370 / 0x00560280) | a draw of `last + 1` on the game's random number; from that slot on, round the list (modulo `last + 1`), the first of its cities whose `city_destroy_building(id)` (0x004c8b40) sells one; true where one did |
| `player_limit_rates()` (0x0056c410 / 0x00560320) | each of the luxury, science and tax rates above the government's `rate_cap` is set to it, its cities recomputed (`player_recompute_economy`) after each; then while the three sum to less than 10, the tax rate, else science, else luxury, whichever is below the cap, rises by one, and its cities are recomputed (`city_recompute_food_and_yields`); with all at the cap it stops |
| `player_recompute_economy()` (0x0056d420 / 0x005612f0) | its cities' `city_recompute_food_and_yields` (0x004b80a0, recompiled) |
| `player_recompute_gains()` (0x0056d3c0 / 0x00561290) | its cities' `cities::recompute_yields_and_happiness` |

The tester gives them the production phase's world (`phase-player`, and
`phase-id` and `phase-government` for the stdcall's arguments,
`tools/recomp/tests/city_turn.py`) with the governments' support,
maintenance and caps, the difficulties' support of an AI's units, the
unit types' need of support, a unit list of the player's units and
others', and a vtable whose slot 0x34 gives none or the world's unit.

## Research

A player's research (`civ3/game/player_research.cpp`, native in both
releases), read from Steam's disassembly and GOG's for the person's
popup; the code is the same in both releases but for the compilers'
arrangement of blocks and registers, GOG's frame of the choice of research
(4 bytes larger, with its objects in the same places), the text labels'
offsets (below), and the 2-byte strings GOG copies inline. All are thiscall
on the player. Its science of a turn is its cities'
`city_specialist_commerce(1, 0)` (0x004b3980, recompiled) and their
`yields[science]`; in a scientific age (bit 0 of player+0x15d0, while the
turn is not past player+0x15d4) `__ftol` of that times 1.25f
(`float_1_25`), as the x87 multiplies it at the guest's precision.

| Function (Steam / GOG) | What |
|---|---|
| `player_cities_science()` (0x005697f0 / 0x0055d750) | its cities' `yields[science]` |
| `player_in_science_age()` (0x00568910 / 0x0055c890) | bit 0 of player+0x15d0, and the turn not past player+0x15d4 (`Unit_start_science_age` sets them, `docs/re/units.md`) |
| `player_tech_cost(tech, full)` (0x00576070 / 0x00569c10) | the cost factor: 10 for a person (`Game::human_players`) or with `full`, else the game difficulty's DIFF `cost_factor`, halved (truncated) under Game::flags 0x200 (accelerated production), held to 1..10. The future tech (the tech count) costs RULE `future_tech_cost` × the factor; another tech its TECH `cost` × the factor × (s − k) / s, where s is (7n − 7) / 4 of the n players in `player_bits` (`count_bits`) and k the players q of 1 to 31 in the game that it has contact with (its `contact[q]` bit 0) and that know the tech (or a tech of -1); a single player in the game divides by 0. Then the world size's WSIZ `tech_rate` × that, over 10 × the difficulty's `cost_factor` (at most 10, a 0 dividing by 0), at least 1 |
| `player_research_cost(tech, full)` (0x005762f0 / 0x00569e80) | 0 for -1. For another tech than its research, that cost held between RULE `min_research_turns` and `max_research_turns` times its science (the turns themselves without science), the least where the two cross. For its research, its bulbs plus what is left of the cost, between the least and the most turns left (from `research_turns`, none where past) times its science, the least where they cross; without science its bulbs plus the most turns left |
| `player_research_turns(tech, left)` (0x005724c0 / 0x00566140) | 0 for -1, 9999 without science; else the research cost (less its bulbs, with `left`, for its research) over its science, rounded up, at least 1 |
| `player_can_research(tech)` (0x0056d6e0 / 0x00561580) | a tech it lacks below the tech count, of an era not past its own (and not -1), whose four prerequisites are each -1 or known (the tech count is never) |
| `player_advance_research()` (0x0056e370 / 0x00562200) | with a city and a research: with science above 0, `research_turns` + 1, and with bulbs at the research cost the tech (an AI's slot 0x58 where the research is -1, which it is not by then): `Leader_unlock_technology(tech, 1, 1, 1)`, or in a network game the network's (0x004782e0). Then the Great Library's techs; and with bulbs not below 0 and no research, the next (`player_choose_research(0)`), its bulbs and turns 0 where it changes, and in a network game the screen player's research sent (0x00478210) |
| `player_update_great_library()` (0x0056e4f0 / 0x00562380, C3X's `Leader_update_great_library_unlocks`) | with a wonder of `wonder_flags` 2 (`player_count_wonders_with_flag(2, null)`), each tech it lacks that `can_research` would allow (its era and prerequisites by `has_tech`) and that two or more players in the game with contact with it (players q's `contact[it]` bit 0, through `players_contact`) know. For its research it notes the first and the last of them (`unknown_ac` 1, their nouns into `unknown_ad` and +0xcd, the tech into `unknown_f0`), which the person's popup tells; then `Leader_unlock_technology(tech, 0, tech == research, 1)`, or the network's |
| `player_choose_research(goal_reached)` (0x0056e790 / 0x005625d0) | below |

**The choice of research.** Its frame holds three objects whose addresses
it passes, at the same places below the entry esp in both releases: a
popup's at 0x567c (constructed by 0x0063ac80, cleared by 0x0063af60,
destroyed by 0x0063ae30), a picture's at 0x56f8 (0x00608170, destroyed
with the vtable of `popup_13a8`), and the list of techs at 0x34c8
(0x006450d0, vtable 0x0068617c, destroyed by 0x00645240); they are made
and destroyed whatever the branch, and the result is the first goal of its
`ring` (C's remainder of the start by 256).

- An AI, or any player in a network game or while the byte 0x00a588a7 is
  set: goals it can no longer research (by `has_tech`, the count and the
  era) leave the front of the ring; with none left, its slot 0x58's choice
  (`choose_research(1)`) becomes the goal.
- A person: with `goal_reached`, the reached goal (the item at the raw
  start, unmasked) leaves the ring and the advisor closes (0x00540370).
  The leader's title and the era's name (0x005a7060) are the popup's
  parameters 0 and 1; spent goals leave the ring; the tech offered is the
  goal, else the AI's suggestion (0x0044b450, on the player through
  `players`). Where that is none or the future tech, the future tech is the
  goal. Else the list has that tech and every other it can research, each
  "name (turns turn)" built in `temp_str` with `research_turns(t, 1)`
  ("--" for 9999) and the label "turn" or "turns" (Labels.txt, at 0x370 and
  0x374 in Steam's table of labels, 0x36c and 0x370 in GOG's), linked to
  its civilopedia entry; the popup says `TECH_ADVANCED` with the reached
  goal's name and picture, `TECH_ACQUIRED_ONE_SOURCE` or
  `TECH_ACQUIRED_TWO_SOURCES` with the Great Library's noted gift (whose
  note it then clears), or `TECH_FIRST`. The choice repeats while it is -1:
  in a network game the list's selection; else the popup's first button
  takes the selection, the second makes it the goal and opens the Science
  Advisor (0x004a3af0(5)), whose goal is then taken. The goal is set from
  it (alone, where the ring had another first), and 0x00ce5f68 cleared.

The era and revolution sessions reach the person's branch, after the tech
each researches, whose popup the Return of their scripts answers. The tester gives these functions the
production phase's world (`phase-player`, `phase-tech`,
`tools/recomp/tests/city_turn.py`) with a few TECH records, the RULE's
turns of research, the player's era, research, bulbs, goals (whose items
before the first are the ring's own fields, as in the game), the Great
Library's note, the labels' table, a vtable whose slot 0x58 chooses among
the techs and a popup whose picture's fields reach into the data region;
the popup's functions are stubs.

## New techs and eras

What a new tech does (`civ3/game/player_techs.cpp`, native in both
releases), read from Steam's disassembly; GOG's calls the same functions in
the same order with the same frames. All are thiscall on the player but the
offer of a government, on the main screen. Their flags are tested by their
low bytes and passed on whole, as the original pushes them.

**`player_unlock_technology(tech, researched, silent, era_check)`**
(0x0056d9e0 / 0x00561860, C3X's `Leader_unlock_technology`; `ret 0x10`).
Research gives a tech as `(t, 1, 1, 1)`, the Great Library as `(t, 0, t is
the research, 1)`, an era's free techs as `(t, 0, silent, 0)`, debug mode
as `(t, 0, 1, 1)`. Its frame keeps a picture popup (`popup_13a8`) at 0x38
below the entry esp, constructed and destroyed whatever happens.

- A negative tech does nothing; the future tech (the tech count) clears
  `research_bulbs` and `research_turns` and adds one to player+0x104; a tech
  it knows does nothing.
- Its bit in the game's mask of the tech (`per_tech_1`), and player+0x1a0
  (its techs) + 1.
- To the screen's player, not researched and not silent: `TECH_FREE`, with
  its leader's title, the era's name, the tech's civilopedia link and
  picture.
- `player_after_new_tech`, `player_recompute_auto_improvements`; under
  Game::flags 0x26000 after turn 0, the tech's cost × the game's points of
  an advance (`Game::unknown_340[7]`) added to `victory_points[0]` and to
  `unknown_15b8[2]`; TECH flags 0x2000 or 0x4000, the trade network's city
  connections (0x0058abd0); the first GOOD whose `required_tech` it is, the
  player's connections and resources (`silent` passed on) and its cities'
  yields.
- The first player to learn it (no other player of 1 to 31 knows it): TECH
  flag 0x200000 notes a free tech; and researched, after turn 0, under
  Game::flags 0x40000, at a draw of 100 below 3 (5 for a civilization of
  trait 3) the RULE's `battle_created_unit` at its capital (a scientific
  leader, `player_spawn_unit(type, x, y, -1, -1, 1, 2, -1)`): the screen's
  player sees `NEWSCILEADER` on the map, and the replay has an event 0xd.
- With `era_check`, while `player_advance_era` lets it into the next era,
  `player_enter_new_era(silent, 0)`.
- Its research: the next is chosen (`player_choose_research(researched)`),
  as in the research of a turn.
- A person (`human_players`) that is the screen's player, without
  `popups_off` and where `researched` or not `silent`, outside a network
  game, hears of each government the tech allows
  (`main_screen_new_government_available`); an AI with a GOVT whose
  `required_tech` it is runs slot 0x20 (`update_government`).
- Where the screen's player is told so: each great wonder of its own that
  the tech makes obsolete (`SUMMARY_WONDER_OBSOLETE`), and with TECH flag
  1, where it has contact with another player (0x0050ab40), the diplomats'
  offer (`WRITING`, which opens the diplomacy screen at the first answer;
  in a network game a pending message of kind 1).
- TECH flag 0x400000 reveals the map (0x005e2330(1)), told as
  `SUMMARY_REVEAL_MAP`; with the byte 0x00cbecbc set and outside a network
  game, the summary "ACHIEVED_" + the tech's civilopedia key.
- The free tech: its research, or its slot 0x58's choice, given as
  `(t, 1, 1, 1)`.

| Function (Steam / GOG) | What |
|---|---|
| `player_after_new_tech()` (0x0056a680 / 0x0055e5e0) | where it knows the tech of the fifth worker job (TFRM +0x218, the record of index 4's `required_tech` **[guess: which job]**), each of its cities' tiles gets `set_flags(0, 3, x, y)`; each city building a unit (order type 2) builds the type `city_upgrade_type` gives, where there is one (`city_set_production(2, type, 0)`) |
| `player_advance_era()` (0x0056d7f0 / 0x00561690) | false while some tech of its era or before that the era needs (not TECH flag 0x20000), that it lacks, is reachable: its four prerequisites `player_tech_reachable` (0x0056d640, recursive). Else, where no player in the game is in a later era, its palace earns the era's upgrade (0x00589a10 with 1, 2, 4 or 8); then the era is counted up and it returns true, or false at the last era. It asks `get_popup_form` first, for nothing |
| `player_enter_new_era(silent, local)` (0x0056a220 / 0x0055e190) | to the screen's player the era's music (0x00540670), the advisor closed, and outside popups-off and a network game after turn 0 sound 0x36 and the era's splash (0x0052d140, `ERA_SPLASH_`). Then the era's free techs: of the LEAD record of its id less one, where the scenario has LEAD records, a human player (`first_human_player` not -1) and that record's `custom_civ_data`, its `start_techs` of this era, else its civilization's four free techs (RACE slot 0x1c) of this era, each given `(t, 0, silent, 0)` (by the network's in a network game but for `local`). A civilization of trait 3 gets `player_era_free_tech(1)`. After turn 0, where it is the second player of 1 to 31 in the game in the era, the barbarians' uprising; and each of its units' art anew (0x00407150 on 0x00757de8) |
| `player_era_free_tech(this_era)` (0x0056a500 / 0x0055e470) | the techs it lacks below the count, of its era or before (with `this_era`, of its era), whose prerequisites it knows (or are -1), in a list from `operator new`; one at the game's random draw of their number; -1 for none or a failed allocation; the list freed |
| `player_barbarian_uprising()` (0x0056bda0 / 0x0055fd00) | on the barbarians, with a barbarian activity above 0: new camps while the players in the game less the camps less one allow (0x0056ba60); then at each camp the activity × 8 units of the RULE's `advanced_barbarian` of the camp's tribe (`player_spawn_unit(type, x, y, tribe, -1, 0, 0, -1)`, experience 0), and where `map_sea_direction` finds a sea beside it whose landmass has more than 20 tiles, one `barbarian_sea_unit` there. Where there were camps, outside popups-off, the screen's player hears `SUMMARY_BARBARIAN_EXPLOSION_CITY` with a city of its own that 0x0050b3e0(-1, 0) gives. Its direction and offsets are locals below the entry esp, as in the production phase's barbarians |
| `main_screen_new_government_available(tech)` (0x004e52c0 / 0x004dc8e0) | in a network game a pending message of kind 0x40 with the tech; else for each GOVT whose `required_tech` it is (the network asked again before each), `NEW_GOVERNMENT_AVAILABLE` with the screen player's leader's title and government, the government's link and the government's picture of the tech (0x00cb6cf4 + tech × 0x2c), until an answer other than the first (which opens its civilopedia entry); the second answer starts a revolution |

The `era` session reaches the era's splash, the scientific civilizations'
tech and the uprising; `revolution` the offer of a government. The tester
gives these the production phase's world (`phase-player`, `phase-tech`,
`phase-main-screen`) with the fifth worker job's tech, the civilization's
free techs, the scenario's LEAD records and a city to name.

## Government, anarchy and the ages

A player's government and its ages (`civ3/game/player_government.cpp`,
native in both releases), read from Steam's disassembly. GOG's is the same
code in the same order but for blocks and registers: its
`player_start_revolution` tail-jumps to the choice of a government that
Steam's calls, and its frame of the revolution's confirmation is 4 bytes
larger (the popup stays at 0x26c0 below the entry esp). All are thiscall
on the player but those noted.

| Function (Steam / GOG) | What |
|---|---|
| `player_anarchy_length(id)` (0x00544b80 / 0x0053a860, C3X's `get_anarchy_length`; `ret 4`, its callers' ecx the leader titles, unread) | 2 for a civilization of trait 4 (RACE slot 0, the players' `race` by id); else 2 + two game draws of 3 + its cities (`city_count`) × 3 / `player_optimal_city_count`, at most 3 (the original divides a second time where the quotient is at most 3, and a count of 0 traps); an AI's is at most its DIFF's `max_government_transition` (+0x48) where that is not 0 |
| `player_start_revolution()` (0x00568ed0 / 0x0055ce50) | none where the scenario has no transition government (scenario+0x8c8, -1) or the player is in it already; else the transition government set, and `unknown_9c` the anarchy's length, but a length below 2 chooses a government at once. The screen's player hears `REVOLUTION` with its old government's name |
| `player_choose_government()` (0x00568c20 / 0x0055cbb0) | an AI's is its vtable's slot 0x1c, set but for -1. The screen's person: in a network game a pending message of kind 2 (four -1s after it); else `CHANGE_GOVERNMENT` (flags 0x40) with a choice of each government but the transition one whose `required_tech` is -1 or a tech it knows (the tech count, which no one knows, never), the answer set unless it is negative; another person nothing |
| `player_set_government(government)` (0x00568de0 / 0x0055cd60, `ret 4`) | sets `government`; where it changed to a government that forces resettlement (GOVT+0x28), `city_force_resettlement` on each of its cities; then `player_recompute_auto_improvements`, `player_recompute_maintenance` and each of its cities' yields and happiness |
| `city_force_resettlement(city)` (0x00568d70 / 0x0055cd00, cdecl) | `city_remove_population(n, -1, 0)` with n 3 above the second level's largest size (`scenario_city_level_max_size[1]`), 2 above the first's, else 1, less where the city would keep none (a city of 3 above the second level loses 2) |
| `main_screen_confirm_revolution()` (0x004e4fb0 / 0x004dc5c0, on the main screen) | the screen player's Shift+G: in anarchy `ALREADYREVOLTING` (with its civilization's noun, through `popup_form_set_text`); where at most one government but the transition one has a tech it knows (`player_has_tech`, which knows -1), `REVOLUTIONNOTAVAILABLE`; else `CONFIRMREVOLUTION` on a popup on the stack (the vtable's text slot read from the vtable it stores, as the palace's popup), whose first answer starts the revolution, through the network's message (0x00476010 / 0x004731e0, the player) in a network game. The popup's destructor is inlined but for its member at 0x1468's (0x00427150, which destroys those at 0x1674 and 0x1bec) |
| `player_war_weariness()` (0x0050a3b0 / 0x005007b0) | the mean over the players 1 to 31 in the game (`player_bits`, by their `id`) it has contact with (bit 0) of `unknown_cb0` toward those it is at war with; 0 for none |
| `player_update_war_weariness()` (0x0050a6f0 / 0x00500ad0) | below |
| `player_start_golden_age()` (0x00568940 / 0x0055c8c0) | none for a RULE `golden_age_turns` (+0x124) of 0; else `golden_age_end` the turn plus that, each of its cities' yields and happiness, `SUMMARY_GOLDEN_AGE` to the screen's player and the replay's event 0xe at its capital |
| `player_set_science_age(start)` (0x005688b0 / 0x0055c830, `ret 4`, the flag a byte) | starting, bit 0 of `unknown_15d0` and `unknown_15d4` the turn + 20, with `SUMMARY_SCIENCE_AGE` to the screen's player; else the bit cleared |
| `player_update_cities_and_units()` (0x0056c120 / 0x00560050) | each of its cities' upkeep (0x004c5f60, the cities', recompiled); `capital_loss_turns` less 1 where it is above 0; past `unknown_15d4` the scientific age's end, `SUMMARY_END_SCIENCE_AGE` where it was on and the player is the screen's, and the bit cleared whether it was set or not; each of its airbases (the list at 0x00a75638, owner at +0x2c) has its airlift of the turn cleared (0x005ea410, its byte at 0x30) |

The war weariness of a turn is `unknown_cb0`, by player: for each player 1
to 31 in the game, at peace, unless mobilized (`mobilized` 1), it falls to
19/20 of itself where it is above 0. At war it grows by both sides' 14th
relation (`relations[q][14]` of each toward the other, **[guess: units
lost]**), then by 1 where a military unit of its own stands in the other's
territory, else falls by 1 above 30 unless it sees (`unit_is_visible_to(p,
1)`) a military unit of the other's (by the owner its hidden nationality,
ability 0x11, shows) in its own territory, and grows by 1 more mobilized.
A military unit has an attack, a defence, a bombard without ability 3, or
0x0044c8f0's (ability 0x10, or a bombard with ability 3), the test
`Unit_despawn` makes for the military count. Then each tile of its
territory where 0x00579e20 (x, y, it, 1) finds a military unit it sees of
a player other than the barbarians at war with it has each player in the
game other than both whose treaty with it has bit 4 or 1 **[guess: an
alliance or a pact]** and that is at peace with the invader declare war
on it (`player_declare_war(invader, its id + 2)`).

The tester runs them in the production phase's world (`phase-player`,
`phase-id`, `phase-government`, `phase-main-screen`) with the governments'
resettlement and techs, their count, the RULE's golden age, the player's
weariness, wars, treaties, relations and ages, its vtable's best government
and an airbases' list; the world's unit types seldom have the army's and
invisibility's abilities, whose queries walk the map world's random stacks
without end. The revolution session (`saves/iroquois_democracy_research.SAV`)
reaches the confirmation both ways and the end of anarchy; the government
session the war weariness's revolution; goldenwonder and goldenbattle the
golden age; unitactions the scientific age (#191).

### The scientific age

The scientific age is meant to give a player a quarter more science for 20
turns. It doesn't: the bonus goes into the numbers the screens show and
into the bounds of the tech's cost, but never into the beakers the player
collects. The research gets no faster, and where a bound holds the cost,
it gets slower.

**Starting and ending.** A scientific leader in a city starts it
(`Unit_start_science_age`, 0x005cef50 / 0x005c03b0, `docs/re/units.md`):
`player_set_science_age(1)` sets bit 0 of `unknown_15d0` and sets
`unknown_15d4` to the turn + 20 (separate from the golden age's
`golden_age_end`). `player_in_science_age` (0x00568910 / 0x0055c890) is
true while the bit is set and the turn is not past `unknown_15d4`, and
`player_update_cities_and_units` clears it after that turn. The leader's
own checks (0x005cee90 / 0x005c0300 and `unit_can_perform_command`) read
it too, to refuse a second age.

**Where the bonus goes.** Everything else that reads the age multiplies a
science by 1.25f (`float_1_25`) and truncates it (`_ftol`). There are two
such places:

- `city_net_commerce`, `city_specialist_commerce` and `city_rate_commerce`
  (0x004b39f0, 0x004b3980, 0x004b3a80 / 0x004aca50, 0x004ac9e0,
  0x004acae0), but only when their second argument is 1. Only the screens
  pass 1: the city screen's commerce (0x0041a5d0 / 0x004196f0, 12 calls)
  and the domestic advisor's list of cities (0x00526960 / 0x0051cc50 once,
  0x0052ba00 / 0x005219e0 four times).
- `player_research_cost` and `player_research_turns` (above), through the
  player's science of a turn.

**Where the bonus doesn't go.** The beakers themselves are collected by
`player_collect_income`, which adds each city's `city_net_commerce(1, 0)`
to `research_bulbs` (+0xf8). That second argument is 0, so the age is not
applied. `player_advance_research` then gives the tech once those bulbs
reach `player_research_cost`. The age never adds a beaker.

**What it does to the cost.** `player_research_cost` holds the cost
between two bounds: the RULE's least and most turns of research, each
times the science of a turn. The age raises that science by a quarter, so
both bounds rise by a quarter, while the beakers collected stay the same:

- a tech whose cost lies between the bounds costs the same, and takes as
  long as without the age;
- a tech whose cost is held at either bound costs a quarter more, and takes
  a quarter longer, since the beakers a turn haven't changed.

Meanwhile `player_research_turns` divides the cost by the boosted science,
so the turns shown are fewer than it really takes.

**Measured.** `saves/rome_science_age.SAV` (Rome, player 1, and player 2
in an age) against `saves/rome_unit_actions.SAV` (the same game without
it), one turn on Steam. In both saves, Rome's bulbs go from 16 to 22 and
player 2's from 12 to 15, and both show Future Tech 1 in 46 turns. Rome's
future tech is held at the most turns (`research_turns` is 4, so 46 are
left), so its cost is its 16 bulbs + 46 × its science:

| | Science used for the cost | Cost | Beakers a turn | Real turns | Turns shown |
|---|---|---|---|---|---|
| Without the age | 6 | 16 + 46 × 6 = 292 | 6 | 46 | 46 |
| With the age | 7 (`_ftol` of 6 × 1.25 = 7.5) | 16 + 46 × 7 = 338 | 6 | 54 | 46 |

The age that should speed research up slows it down where a bound holds
the cost, and otherwise changes only what the screens show.

## A new game's start

A new game (#219, #226) is set up by `game::set_up(mode)` (0x005590c0 /
0x0054e140, cdecl, hand-written at `native` in `civ3/game/new_game.cpp`),
which 0x005599f0 / 0x0054ea40 calls after the setup's screens: each
player's civilization, the map, generated (`docs/re/map.md`, "Generation")
or the scenario's ("A scenario's map" there), then the start, which puts
the players on it (`game::start_players`, below), and each player's start
(`players::start`, below). The setup's preferences are those of
conquests.ini (#164, `civ3/game/prefs.cpp`). The civilizations left to
chance are drawn on the C runtime's `rand`, whose state the game's is
(`docs/re/rand.md`), in the original's order.

### The setup

`mode` is 2 for a game whose players' choices are taken as the setup has
them, else the screen of the players' choices asks them (0 for a new
game, 3 for a scenario's); for 3, the map is the scenario's where the
scenario has one (the scenario's `sections_loaded[1]`, 0x84c, is not 0).
Its frame is 0x6cc20 bytes in Steam (0x6cc1c in GOG), with `_chkstk`: the
screen's object (0x6ca40 below the entry esp in both releases), the
players' civilizations (0x6cbf8, a dword per player from player 1, -1 at
first), a copy of `NewGame`'s custom leader (0x6caf8, `CustomLeader`,
0xb8 bytes) and the scenario's start locations' civilizations (0x6cb78),
whose addresses it passes on, stay there. In order:

1. The copies made; conquests.ini's `FDTPrefs` read (0x005ee490 /
   0x005dee10); in a single-player game with achievements on
   (`achievements_on`), `NewGame::difficulty` 0.
2. For a generated map, the world size's (WSIZ, by the map's `world_size`)
   `width` and `height`, clamped to 16 to 362 (`clamp_int`) and made even,
   `civ_distance` to 1 to 362, and the players, the LEAD records' count
   where the scenario has them (`leader_count` above 0 and
   `first_human_player` not -1) else the WSIZ `civ_count`, to 1 to 31, as
   the map's `civ_count`. Then the scenario's LEAD records set up
   (0x005a79b0 / 0x00599ef0).
3. With `mode` 2: the game's rules, difficulty, turn limit (1 to 1000),
   victory point limit, the 12 victory conditions (0x340 to 0x36c) and
   aggression from `NewGame`; the screen player's civilization its
   `factions[0]` (1 where it is none of the RACE records but the
   barbarians'), each other player's of the map's `civ_count` its
   faction, or where that is none of them the random one (the RACE
   count), but none (0) from the seventh on where the game is not of the
   kind 2 of 0x005438b0 / 0x00539290 [what: not known; it tests bits of the
   scenario at 0x1c]. The players are 1 and those whose civilization is
   not 0 or -1, at most `civ_count`. A civilization that the screen player
   has, or that two players have, becomes the random one for the others.
4. Else the screen of the players' choices (0x0058e0b0 / 0x00581380, run by
   0x0058e400 / 0x005816d0 with the screen player's civilization's place,
   the civilizations, the custom leader and `mode == 0`, and destroyed by
   0x0058e240 / 0x00581510), which fills them; the players are 1 and those
   of the `civ_count` civilizations that are not 0 or -1, which can come to
   32. Cancelled (its result not 1), the setup returns 1.
5. A random civilization of the screen player (the RACE count): from
   `rand() % (count - 1)` (low words, no draw for 0) on, `(r + j) % (count
   - 1) + 1` for j from 1, the first that the GAME section allows (0x005f1b90
   / 0x005e2380, `game_setup_is_playable`: any where its list is empty) and
   that no player of the `civ_count` has; -1 for none (and the debug
   printf "+++Failed to assign a race to player %d+++", an empty function,
   0x00403a40 / 0x005f9920, which the rewrite does not call).
6. The map's `civ_count` the players, clamped to 1 to 31 (the setup goes on
   with them unclamped); the GAME section's byte 0x1a72 whether `mode` is 3;
   the custom leader copied back to `NewGame`.
7. The seafaring players, those whose civilization has the trait 7
   (`has_trait`, RACE slot 0): the screen player's, then each other's, after
   drawing the AI's random ones on `rand` as in 5, but from j = 0, taking at
   once one the GAME section does not allow, else one no player has, unless
   `Game::flags` has bit 6 [likely: the culturally linked start locations],
   with which the start draws them by their neighbours' culture groups. For `mode` 0 with the same civilizations as the
   last game (`NewGame::final_civs`), the last game's count
   (`NewGame::seafaring`), which keeps it for the next.
8. A generated map: the map made ready (0x005e7f10 / 0x005d8a90, 0x00603ac0
   and the trade network's set-up), then `map::generate_world(NewGame::seed,
   seafaring)`, and `NewGame`'s seed and final settings (`ActualWorld...`)
   the map's, for the next game. A scenario's: its start locations'
   civilizations (the screen player's first, -2 for a random one), then
   `map::set_up_scenario(players, those)`, which sets the random ones,
   and `NewGame::seed` 0.
9. The map's grid turned on (the map's object at 0x234, its slot 0x110)
   where conquests.ini's `GridOn` is set and the map's dword at 0x4ec is 0;
   the progress dialog begun with `players + 0xe` steps for a scenario with
   a map, else `players + 5`; the start (`game::start_players(players,
   civilizations, the screen player's, the custom leader, 0)`); the music
   for the screen player's era (`initialize_map_music`); the
   civilizations kept in `NewGame::final_civs` (the screen player's
   first, then the players', up to 32, the last over `seafaring`); the
   setup's preferences written (`prefs::write_setup`); 0.

### The start

The start (0x005ade30 / 0x005a0050, cdecl, `game::start_players(count,
civs, screen_civ, leader, hotseat)`, hand-written in
`civ3/game/game_start.cpp`) puts the players of a new game on the map once
the setup has made it. `count` is the players besides the barbarians;
`civs` their civilizations (RACE indices, the RACE count for a random one),
in slot order without the barbarians and the screen player; `screen_civ`
the screen player's; `leader` the setup's custom leader (NewGame's 0xe4 to
0x19b, `CustomLeader`, 0xb8 bytes passed by value); `hotseat` an offline
multiplayer game. The single-player setup (0x005590c0) passes
`(count, civs, its own civilization, the leader, 0)`, the multiplayer one
(0x00492080 / GOG's partner) `(count, null, -1, the leader, 1)`: a hotseat
game takes its players from the network game's players' records
(`mp_player_records`, 0x00931bcc / 0x0090f60c, one per slot, 0x644 bytes in
Steam and 0x63c in GOG: the custom leader's texts at 0x0, 0x104, 0x208,
0x30c and 0x410, its gender at 0x514, the civilization at 0x628, the id at
0x62c, which a player's end reads, and the kind at 0x630, 3 or 4 a person,
2 the AI), never `civs`.

In order, under the busy cursor and the progress dialog (`count + 5`
steps, labels 0xae4 to 0xafc of the text labels, 4 lower in GOG):

1. The save format set to 24.10 (0x005a1720 / 0x00593f00, `save_major`,
   `save_minor`); `count` clamped to the RACE count less one, to 31, and
   for a hotseat game to 8, each in its argument slot, which neither
   caller reads again (`dead_args`).
2. The game reset (`game::reset`, 0x005adb60), the autosaves removed
   (`save::remove_autosaves`, 0x005a1250, `docs/re/saves.md`), and each of
   the 32 players started anew without a civilization
   (`players::start(-1)`, 0x00574080), which sets every race to -1.
3. In a single-player game: the leader copied to the screen player's
   0x10fc (the screen player of the game before); a scenario's players
   (`leader_count` above 0 and `first_human_player` not -1) with
   `custom_civ_data` take their LEAD record's name (strcpy, unbounded)
   and, where it is not empty, its gender.
4. `Game::is_offline_mp` set to `hotseat`, `is_pbem` cleared but in a
   hotseat game; the barbarians in the game (`player_bits` and `races` bit
   0) and started with RACE 0.
5. The players matched with the start locations (the map's 0x16c, filled
   by the generation or the scenario before): a slot is placed where it
   has a start location (not -1) and a civilization:
   - hotseat: each person (kind 3 or 4) of slots 1 to `count` becomes the
     screen player in turn, so the last one is; one without a start
     location gets `error_message("START_LOC_ERROR", 1)`; else, with a
     civilization, its bit of `human_players` and `races` and its custom
     leader's texts (each but the name only where set). Then the AIs
     (kind 2) of a chosen civilization;
   - single player: the screen player is the scenario's first person
     (`first_human_player + 1`) or slot 1; without a start location,
     "START_LOC_ERROR"; else, unless `screen_civ` is -1, its bit of
     `human_players` and `races` and the leader copied to it again. Then
     the others of a chosen civilization.
   Then those of a random one, by slot: with `Game::flags` bit 6, first a
   pass for a civilization of the culture group of a placed player whose
   start location is on the same landmass (`get_landmass` of the two
   tiles); then any. Each pass draws `rand() % (RACE count - 1)` (low
   words; no draw where that is 0 in its low word) and tries the
   civilizations from that offset on, wrapped round the RACE records
   but the first, `(r + t) % (count - 1) + 1` for t from 1, taking the
   first that the GAME section allows (`game_setup_is_playable`,
   0x005f1b90 / 0x005e2380: any where its list is empty) and that is not
   in play (`race_in_play`). One left without is given -1 (and the debug
   printf "Failed to assign a race", an empty function). The culture pass
   compares the placed players' races, which are still -1 from step 2:
   the culture group it reads is 0x68 bytes before the RACE array, a
   heap word, so the rule picks by that word, not by the players'
   civilizations.
6. The coastal start locations: those of slots 1 to 31 beside a sea
   (`map_largest_adjacent_sea`) of more than 20 tiles. Where the scenario
   has no SLOC records, each seafaring civilization (`has_trait(7)`) keeps
   a coastal one of its own or swaps its start location for the first
   coastal one not yet taken, of slots 1 to `count`; in a hotseat game the
   people first keep their own, then everyone swaps among slots 1 to 8.
7. Each player started at its place (`players::start(civ)`, with its bit of
   `player_bits`): the screen player first (in a hotseat game each person,
   each becoming the screen player again), then the others with a
   progress text of their slot ("<label> <n>...").
8. `Game::unknown_144` set to the players in the game less one
   (`count_bits`).
9. The colours (`Player::unknown_10f8`): a scenario LEAD record's with
   custom civilization data, first come; then each civilization's
   default colour (RACE 0x930), or where that is taken its unique one
   (0x934); where that is taken too, the player that took its default
   moves to its own unique colour and the player takes its unique one
   anyway (both end with their unique colours); the rest the first free.
   Slots of `count` that were not placed read RACE[-1].
10. The scenario's alliances (`biq_game_setup_civ_alliance`), while the
    GAME section has playable civilizations: players of one alliance get
    treaty bit 4 and contact bits 3 with each other; those of two
    alliances at war (`alliance_wars`) get the first of the 19 relations
    one more, `at_war`, contact bit 1, `unknown_bb0` 1000000, their deals
    cleared (`triple_list::clear`) and `unknown_cb0` 0x78 more.
11. A scenario's embassies: two players whose LEAD records (by id less one)
    have `start_embassies` each get contact bit 1 and an embassy with the
    other (`players::establish_embassy`, both ways). The barbarians' record
    is the one before the array: its byte is the low byte of the array's
    count that new[] keeps before it, so with LEAD records the barbarians
    take part.

The busy cursor ends as the scenario's map's does, and the cursor before
it comes back.

### A player's start

`players::start(race)` (Steam 0x00574080 / GOG 0x00567c80, thiscall on
the player, `ret 4`; hand-written at `native` in
`civ3/game/player_start.cpp`): the new game's start calls it on each of
the 32 players with -1, then on the barbarians with 0 and on each player
it places with its civilization (`race`); the multiplayer start
(0x005afa50) calls it too. In order:

1. Its arrays freed (`player_free_arrays`, 0x00573c20), its arrays by
   landmass freed (`player_free_landmass_arrays`, 0x00573ff0) and made for
   no landmass (0x00573f90 / 0x00567b90 with 0, which sets
   `landmass_count` and allocates the five arrays at 0x1600 to 0x1610 of
   that many dwords, none for 0).
2. `race` set; `unknown_24`, `unknown_28`, `victory_points` and
   `unknown_15b8` cleared, `capital_loss_turns` 0, `capital_taker` -1, the
   low word of `unknown_188` 0 (a 16-bit write); then `player_set_capital(0)`.
3. Its culture's fields cleared but `unknown_28`, which becomes its id, as
   do both espionages' owners; `mobilized`, `tiles_discovered`, the bytes
   at 0xac, 0xad and 0xcd, the ring's start and count cleared (its
   `changed` 1), `unknown_f0` -1, `unknown_9c` 0.
4. Its treasury, government and difficulty. A player but the barbarians
   whose LEAD record exists (the scenario has LEAD records,
   `first_human_player` is not -1, and its id less 1 is below their count)
   takes the record's: the treasury split from `start_cash` (none for
   less, `players::split_treasury`, which calls timeGetTime), its
   government (`player_set_government`), its difficulty, or for -2 the
   game's where a person plays it (`Game::human_players`), else the RULE's
   `default_difficulty`. Any other player takes the RULE's
   `starting_treasury`, the scenario's `default_government` and that
   difficulty of the game's or the RULE's.
5. `era` 0, `research` -1 (with its bulbs and turns cleared where it was
   set), `research_turns` and `future_techs` 0; the luxury rate 0, the
   science rate 5 and the tax rate 5, each followed by
   `player_recompute_economy`.
6. Its units removed (`unit_despawn` with all its arguments 0), then its
   cities razed (`city_raze(0, 0)`), then its colonies (`colony_remove(1)`):
   each list's object whose owner it is, the list read again after each
   removal.
7. Its fields reset: `government_timer`, `unknown_15d8`, `unknown_38`,
   `next_city_name` 0, `golden_age_end` -1, `flags` 4, `score` and the
   bytes 0x50 to 0x9b 0; the first 20 of `units_by_strategy` and
   `unknown_148` 0 (of 32: the 18 of saves before minor 1, and two more);
   `record_version` 4; its counts of units, military units, cities,
   cities lost, airbases, radar towers and outposts and `unknown_198`,
   `unknown_1a0` 0; the password empty.
8. Toward each player k (0 to 31): its relations' 19 dwords and its
   fields by other cleared, `at_war[k]` set only between the barbarians
   and another player (one of the two is 0, and k is not itself), the
   embassy, spy, contact, treaties, alliances and embargoes cleared, its
   deals with k emptied (the original inlines `triple_list_clear` for
   `lists[k]`), `unknown_1330`, `unknown_13b0`, `unknown_1430` and
   `unknown_1530` -1, the other bytes by other 0, the lists at 0x1cd0 and
   0x1ed0 emptied (`triple_list_clear`). Where neither it nor k is the
   barbarians and k is another player, it starts with one deal with k: a
   header (0x0050ab00 / 0x00500ec0, `(k, 0)`: `{-1, 0, Game::turn + 0}`,
   as diplomacy's deals have it, `docs/re/diplomacy.md`, "Deals") whose
   count is set to 1, and the item `{0, 0, 0}` (`triple_list_append`)
   **[guess: peace]**.
9. The second dwords of `unknown_10b0`'s nine pairs and `unknown_10f8`
   cleared; for `race` -1 its custom leader, title, formal name, noun and
   adjective emptied, `custom_gender` 0 and `custom_198` 1; its hash of
   automatic improvements emptied (each bucket's value 0, key -1), where
   it has buckets.

That is all for a player not in the game (`Game::player_bits`). One in it:

10. Its arrays allocated anew (`player_free_arrays`,
    `player_allocate_arrays`, `player_clear_arrays` twice), and its arrays
    by landmass for the map's landmasses (`continent_count`), each
    landmass's entries 0, but those at 0x1608 and 0x160c, -1.

That is all for the barbarians. Another player, of LEAD record `id - 1`:

11. Its techs: where the record has a civilization of its own
    (`custom_civ_data`), its start techs, else its civilization's four free
    techs (RACE slot 0x1c); each that is not -1, it does not know
    (`Game::per_tech_1`) and is of era 0 or -1 given
    (`player_unlock_technology(t, 0, 1, 0)`).
12. Its start location, the map's for its id, as a place (the index's low
    word by the half width, with `idiv`).
13. Its first units there (`player_spawn_unit(type, x, y, -1, -1, 0, 0,
    -1)`): with LEAD records, each start unit of its record (`start_units`
    count times, read through the record's accessors 0x005f42e0 and
    0x005f42f0), each of the last type it can build
    (`player_can_build_unit`) of those the record's type upgrades to in
    turn (`upgrade_to`), or the type itself; without them the RULE's
    `start_unit_1` and `start_unit_2`. Then in regicide games (Game flags
    0x1800) with the GAME section's `auto_place_kings`, one king (seven in
    mass regicide, 0x1000) of its civilization's `king_unit`; in flag games
    (0x24000) with `place_captured_units`, the RULE's `flag_unit`; in
    victory point games (0x22000) with `auto_place_victory_locations`, a
    victory location there (`map_add_victory_location(x, y, -1)`); and for
    an expansionist civilization (trait 2) with a RULE `scout_unit`, its
    best upgrade as above.
14. The screen player's main screen centred there
    (`main_screen_center_on(x, y, 0, 0, 0)`); the eras it reaches entered
    (`player_advance_era`, then `player_enter_new_era(1, 1)` while it
    advances).
15. With LEAD records: each tech of an era before its record's
    `initial_era` (not -1) that it does not know given as in 11, then the
    eras again; and where its record exists (as in 4), `unknown_9c` 0 and
    the record's government set again.

The releases' code is the same but for the compilers' arrangement: GOG's
frame is 0x1c bytes to Steam's 0x10, keeps the tech count in a register
across the last loop where Steam reads it again, and calls
`player_clear_arrays` the second time with the ecx the first leaves, which
is the player (the function does not change it). The start location's
index is divided without the inlined helper's null checks of Steam's.

### The game's reset

`game::reset()` (0x005adb60 / 0x0059fd80, cdecl, hand-written in
`civ3/game/new_game.cpp`), at a new game's start and a game's end (the game
loop's, `civ3/game/turn_loop.cpp`): the lists of the units, then of the
units on each tile (`tile_units`, whose slots are freed whether it has them
or not), the palaces' (0x00589ab0 / 0x0057cd70 on each of the 32), the
palace's view's (0x00588420 / 0x0057b540) and the history's (0x0054c800 /
0x00542020) resets, then the lists of the cities, colonies and airbases:
each list's free list and last cleared, then each slot freed and its object
handed to the deferred deletion (`deferred_delete`); the victory
locations', radar towers' and outposts' lists cleared (`id_list_clear(1)`);
no unit selected on the main screen (`main_screen_select_unit(0, 0)`), the
main screen's 0x4dc0 and 0x4e5c to 0x4e68 -1 and its units reset
(0x004e4900 / 0x004dbf40); the game's play time 0, `ticks_at_save`
`GetTickCount()`, its debug bits, players, races, counts and turn 0, its
end -1, the arrays per building and per tech made anew (0x00542ea0 /
0x00538880, 0x00542e10 / 0x005387f0), its bytes 0x70 to 0xba and 0x13c 0,
and its buildings' arrays recomputed (0x00543660 / 0x00539040; GOG
tail-jumps there).

The autosaves' removal at the start is `remove_autosaves` (0x005a1250 /
0x00593ac0, `docs/re/saves.md`, "Autosaves").

### Testing

The golden master's newgame and World Setup sessions run the setup with
`mode` 2 and a generated map, the scenario, scenariolist and pacific
sessions a scenario's map, and `tools/tests/seed-check.sh` compares the
state after the start for many seeds and settings. The shadow check
(`tools/tests/shadow.sh`) compares none of the setup, the start, a player's
start or the reset there, as each calls the host (the busy cursor,
`GetTickCount`, `timeGetTime`); the `overrides` suite runs each on a world
of its own with what it calls stubbed: the setup and the start on a
scenario's world (the setup's frame, larger than the tester's stack, in
its deep stack), a player's start on a reviewer's world, the reset on the
game's lists.
The screen of the players' choices, the hotseat start and the culture
pass of `Game::flags` bit 6 run in no session.

## The turn loop

The loop that orders a turn (`civ3/game/turn_loop.cpp`, native in both
releases), read from Steam's disassembly; GOG's is the same code but for
blocks and registers, `perform_interturn`'s frame (without ebp, its last
message pump a tail jump) and the game loop's (8 bytes smaller, its popup
and flag at the same places below the entry esp). Hotseat and play by email
don't run (#89): their branches follow the original's code, checked by the
tester only.

| Function (Steam / GOG) | What |
|---|---|
| `game_loop(mode)` (0x004ff550 / 0x004f61b0, cdecl) | a new game's main screen (mode 0; 0x521 counts as a loaded game's 0 **[guess]**), the quit and back-to-menu flags cleared, the start's preparations and `game_start(loaded)` (0x0055a5e0, its flag a byte, `no_game_running` set around it), which ends it where it fails. Each start: outside a network game the main screen's and the sound's starts; the history's turn but after a cut person's turn (`human_turn`); the history book's start (0x00548ce0, the year it counts from); outside a network game the windows and the map centred on the main screen's unit or the screen player's start tile (map+0x16c). Then but after a cut turn: the map's turns where scenario+0x84c is set, the map revealed by the GAME's `map_visible`, the debug screen under `debug_mode`, the log's progress, the cursor, each land unit on water loaded into the transport `unit_select_transport` gives, and outside a network game in a hotseat game the master password (`MP_ENTER_ADMIN_PASSWORD` with a text field, on a popup 0x26c0 below the entry esp, into Game+0x15d, or none if cancelled), else the single game's start. The cursor again, the main screen's timer (30000, 5, its callback the recompiled 0x004f7720 / 0x004ee790, pushed by its address), the advisor closed; a network game runs on the network (0x0046bda0); else until the quit flag: the people's turns (again while `human_turn`), `perform_interturn`, and a game end that it brought (`Game::end_kind` from -1) quitting to the menu, else the victory's check (0x004fad70(0)), which ends the loop; then the interface. The windows closed, the sound stopped, the end's screens; back to the menu, it starts again |
| `game_people_turns()` (0x004fe8c0 / 0x004f5550) | below |
| `perform_interturn()` (0x004ff290 / 0x004f5ef0) | with the wait cursor (`IDC_WAIT`, the old one back at the end): from player 31 down, each in the game that is an AI, or a person in a play-by-email or network game: its units' animations reset first but for a person outside hotseat (0x004fe2e0), its start of turn (`player_begin_turn`, 0x00448650) and the review of its units (`player_review_units`, 0x00447c80, "The player's start of turn"); an AI's (or in hotseat a person's) units' turns (`player_begin_unit_turns`), around each of two runs of their orders (0x0044ba90 with 0 and 1) the main screen's units refreshed where it is a person to it, the units' animations fortified **[guess]** (0x004fe210) and the messages pumped. Then each player in the game's production phase but a hotseat game's people's (from `players_id`, as the original indexes them), the AIs' diplomacy of the turn (0x00443d00); the plague, the climate, the resources, the two most cultured cities; outside a network game the history book when 1000 years have passed in the first two eras, 500 from the third (`history_years_since`); "begin city net update...", the trade network, the power ranking, the scores' averages, the turn counted up, the history's turn, the map and units' art redrawn and the interface. The quit flag stops it between players, and before the world's turn |
| `player_begin_unit_turns()` (0x0056d350 / 0x00561220) | each of its units' `unit_start_turn`, but in a network game those with +0x22c set **[guess: the network holds them]** |
| `world_mark_culture_leaders()` (0x004fe3b0 / 0x004f5040) | the cities' status bit 8 cleared; then among those of a culture a turn (+0x13c) above 2, the city of most culture toward its own owner and the next of another owner (the second replaced only by a city of another owner than the first's, as the original keeps it) set it **[guess: what it marks]** |
| `game_power_ranking()` (0x00443d70 / 0x00441f80, on the game, which it reads at its addresses) | the best bombard, attack and defence of the unit types some player in the game has, by land, sea and air (at least 1); each player in the game's points: its treasury / (its cities + 1), 200 a city and one, its culture's +0x24 (not below 0), its techs (+0x1a0) × its cities × 10, 20 for each strategic and 10 for each luxury resource of each of its cities, each unit type's 20 × bombard / the best + 40 × attack / the best + 40 × defence / the best of its kind × its units of it, 100 a unit of ability 0x10, and 200 an improvement but a great wonder that `player_has_wonder` (0x00566420) gives. Its rank (`unknown_24`, 31 the most, the first among equals ahead) and points (`unknown_28`); the game's players by rank (Game+0xbc) |
| `history_years_since()` (0x00500a60 / 0x004f73e0, on the history book at 0x00b4c4e8) | now's year (0 is 1) less the book's at +0x2758, on a date that is a local 0x7c below the entry esp |
| `date_set_turn(turn)` (0x005ee7e0 / 0x005df100, on a DATE) | the GAME's seven parts of the time scale: each part's turns count its time units a turn (compared unsigned), the turns past them one each; in years the year is the start year plus them, in months and weeks (from the start month or week, less one) the year and the month (+0x60) or week (+0x64) of them; another unit leaves it. The original reads the parts' turns at `game_setup`'s address, their units in the loop at `auto_place_kings`'s and after it at their own, and the starts at theirs; the tester keeps those places apart, so the hand-written code reads each where the original does |

The people's turns: in a hotseat game from its player (Game+0x158) on,
else only the screen player's (`human_players` becomes its bit). Each person
in the game becomes the screen player, the original keeping the index in a
local 4 below the entry esp. In a hotseat game, but for the barbarians'
[sic]: the windows hidden (each after jgl's `IsRGB565`), the log reset and
the tiles' effects cleared; on turn 0 with no password `MP_ENTER_PASSWORD`
(its text field's text, or none if cancelled, becomes the password); with
one, `MP_RETRIEVE_PASSWORD` until the text is the password (cancelled, the
game quits to the menu), or the master password (Game+0x15d), which lets it
set its own, `MP_INVALID_PASSWORD` between; then the hotseat player is it,
`MOVEMENT_PHASE` with its leader's name and number, the map centred on its
capital or first unit, the map view, panels and log anew, each AI in the
game's greeting (`unknown_1510`) and proposal (`unknown_130d`) to it
**[guess]** (0x00577ad0, 0x00577b70), and the diplomats' form between it
and each player in the game whose trade's list toward the other has a head
(`DiploForm_do_diplomacy`, 0x0050fd30). Then in a hotseat game its
production phase (unless a cut turn outside play by email) and the victory's
check and the United Nations' vote (0x004ffc10); its start of turn and
units' turns and the autosave but after a cut turn; `human_turn` cleared
and its turn on the main screen (0x004e8540); and in a play-by-email game
the next person in the game, round to the first (`MP_PBEM_QUESTION`), whose
first answer runs `perform_interturn` where it went round, saves the game
and quits to the menu, the second redraws the map. The hotseat player is
cleared at the end.

The tester runs them on stubs in the production phase's world, with a
hotseat or play-by-email game now and then, passwords and the text given.
Every session reaches `perform_interturn`, `game_people_turns`,
`game_power_ranking` and the date; `game_loop` runs once a session.

## The player's start of turn

The player's vtable slots 0x40 and 0x3c, which `perform_interturn` calls
for each player before its units move (`civ3/game/player_turn.cpp`, native
in both releases), read from Steam's disassembly; GOG's is the same code
and frames but for the compilers' arrangement of registers. There is one
player vtable (0x00689c24 / 0x0066cb38), so the AI's and the person's are
the same functions, which test `Game::human_players` where they differ.
Both do nothing for the barbarians.

`player_review_units()` (slot 0x3c, 0x00447c80 / 0x00445ea0, depth 0x1c):

1. For the screen's player, where the preferences (Game+0x20) have 0x4000
   or 0x8000 **[guess: wake sentries on an enemy near, or in sight]**, each
   of its units of a person's that is not automated, in a state of none of
   0, 1, 0xf and 2 to 14, whose enemy scan (`player_find_enemy_near`, radius
   9, its flags 1, 0, 1, 1, 0 for 0x4000 and 1, 1, 0, 1, 0 for 0x8000) finds
   an enemy is stopped: `unit_set_state(0)`, or in a network game the
   network's (0x00474cc0, `mp_unit_set_state`).
2. Each of its fortified or sentried (states 1 and 0xf) units of status
   0x180 whose scan (by status 0x100) finds one is woken (`unit_wake`; in a
   network game a person's through the host's 0x00474500, `mp_unit_wake`).
3. With fewer than 0x200 cities in use, flag 4 of the player is whether a
   tile of the map, in their order, is a site for a city of its
   (`game_city_site_ok` above 0).
4. Its slot 0x44 with whether a game draw of 6 is 0 (a byte, which slot
   0x44 reads as one).
5. For an AI only: in debt (its income, `player_compute_income`, below 0,
   and every fourth turn or more than its treasury), without spare support,
   researching a tech at more turns than the RULE's least, at a tax rate
   above science and at war with no one (`player_war_count(1)`), the unit
   its slot 0x34 names is disbanded. At war with no one, while it has more
   offensive units (`units_by_strategy[0]`) than a quarter of its cities and
   one, each offensive unit in a city that is no army's, of none of
   abilities 7, 0x11 and 0x16, that its city would not upgrade
   (0x005cf040, `unit_upgrade_type`, -1), where the city has as many
   defenders as its slot 0x5c asks (`count_units_at(3, 1)`) and the type of
   its slot 0x1c attacks more than twice it, or as much with more moves
   (`unit_type_max_move_points` for the player), is disbanded; the same of
   its naval units (strategy 8) against the type that the slot 0x24 of the
   first of its cities on a sea of more than 20 tiles connected to the
   capital (0x004b4da0, `city_reaches_capital` **[guess]**) names, where a
   quarter of that type's attack and defence is above its own and a ship
   escorting another is in a city.
6. Its units offered an upgrade (unit slot 0x44): those of the defensive
   strategy, then the offensive, then those of strategies 8, 10, 11 and 17,
   then all where its treasury is above 16 by city and 1000 over its count
   of small wonders of flag 8 **[guess: Leonardo's Workshop]**.

`player_begin_turn()` (slot 0x40, 0x00448650 / 0x00446840, depth 0xd4;
its two deals' lists, TripleLists on the stack at 0xb0 and 0x9c below the
entry esp, and an offer's amount at 0xa0 (GOG's at 0xb4), which the
functions it calls take by address):

1. The threat of each unit it sees (`unit_is_visible_to(id, 0)`) in its
   territory (tile slot 0x98) toward the unit's owner (the barbarians for
   one of hidden nationality), where it or the owner is a person, it is at
   peace with the owner and has contact: on water 0x20 for a military unit
   (an attack or defence above 0, a bombard without ability 3, or
   `unit_has_military_ability`) else 4; on land, by the steps to its
   nearest city on that landmass (`find_nearest_city`, which leaves them in
   `nearest_city_steps`), next to it 0x100 or 0x20, else 0x80 or 0x10.
2. Toward each player in the game, the contact's bits 8 and 0x10 cleared;
   at peace, a threat adds to `unknown_db0` (bit 4 where it was 0, bit 8,
   and 0x10 from 0x200 on, without a right of passage), and no threat
   halves it.
3. Toward each other player in the game, the 19 relations fall by one at
   draws of 0x80, 0x100, 0x200, 0x200, 0x20, 4, 0x40, 0x20, 0x20, (the
   tenth by ten above ten), 0x10, 0x400, 0x100, 2, (the fifteenth to 0),
   0x400, 0x400, 0x80 and 0x20.
4. For an AI: its grudge (`unknown_c30`) toward each player it has contact
   with halves where its power rank (`unknown_24`) is above the other's,
   they share no landmass or its relation 13 is below the other's toward
   it, else grows by (32 − its rank) / (33 − the other's) while below ten
   times the other's cities; `unknown_b30` and `unknown_bb0` fall by one.
   The intruders (contact bits 2, 0x10 and 4) bring its slot 0x74, a
   threat (0x00439f00) or a warning (0x00439c90) **[guess]**, or for a
   person in a network game a note for the screen's person
   (`mp_meetings`), in hotseat a queued contact (0x00577930). Then the
   war's choice (0x0043b360, #206) behind draws by its rank, the
   difficulty, its civilization's aggression (RACE slot 0x20), its wars,
   anarchy, a site for a city on the capital's landmass, its government's
   war weariness, its units by strategy and its gold; its slot 0x78 toward
   a quarter of the AIs it has contact with; and at a draw of 8 a meeting
   with each person it has contact with, has not acted toward and would
   meet (0x00442c00): peace at war (0x0043ee40, kind 0x18); else a treaty
   (0x0043d4b0, kind 2) behind draws by the ranks, the relation and its
   attitude (slot 0x84) and aggression, a demand (0x0043b5a0), a trade
   (0x0043f5d0, kind 0x1a, at the C runtime's `rand() % 3` 0), a demand of
   an amount (0x0043f900, 0x1d, at `rand() % 2` 0) or a gift (0x0043fb60,
   0x1e, after a `rand()`). The person gets it through the hotseat queue
   (0x00577980), the network's pending deal (`mp_pending_deal`, the two
   lists copied by `triple_list_append`, one deal at a time) or the
   diplomacy screen (`diplomacy_form_do_diplomacy`); `unknown_b30` is then
   0x20.
5. Its slot 0x70, and the two lists destroyed.

The tester runs them in a production phase's world with the players'
diplomacy, a unit list of whole units with a vtable of callbacks, the
cities' slots, the civilization's aggression, people among the others and
a hotseat game now and then (`city_turn.py`, `phase-reviewer`), which the
data region holds only with the BIG region's room (`WIDE_KINDS`). The
offers' flags are bytes, which the original pushes from `sete` over
`is_multiplayer`'s eax and its callees read as chars. Two paths are seldom
reached: a threat's sum of exactly 0x200 and the network's pending deal
of a treaty.

## The turn's rare events

What reaches the events of a player's turn that the sessions before #191
never ran, read from Steam's code (`re/exports/Civ3Conquests.exe.c`); the
sessions named are `golden.sh`'s, which a coverage build shows reaching each
function (`tools/tests/coverage.sh`).

| Function (Steam / GOG) | Reached by | Session |
|---|---|---|
| 0x00568940 / 0x0055c8c0, a golden age | `player_wonder_built` (0x00568a20), and `unit_score_kill` (0x005cdb10) when the winner's type has ability 0xf (`UnitType::starts_golden_age`, the civilisations' unique units; an army is tested otherwise, not traced), the loser is not the barbarians' and the winner's `golden_age_end` is -1. It sets `golden_age_end` to the turn plus RULE+0x124 (where that is not 0), calls 0x004b7e30 on each of its cities, tells the human `SUMMARY_GOLDEN_AGE` and adds a replay entry of kind 0xe at its capital | goldenwonder, goldenbattle |
| 0x00568a20 / 0x0055c9a0, `player_wonder_built` | `city_add_or_remove_improvement` adding a great wonder (BLDG `characteristics` bit 2). Where `golden_age_end` is -1, it counts the traits its race has (RACE slot 0, traits 0 to 7) and those for which it owns a great wonder whose `characteristics` has the trait's bit (militaristic 2, commercial 0x40, expansionist 0x80, scientific 0x20, religious 0x100, industrious 0x200, agricultural 0x400, seafaring 0x800), and starts a golden age where the two are equal | goldenwonder (golden age), goldenbattle (already in one) |
| 0x005cef50 / 0x005c03b0 and 0x005688b0 / 0x0055c830, the scientific age | a scientific leader's age, in a city only; 0x005688b0(1) sets bit 0 of player+0x15d0 and player+0x15d4 to the turn + 20, and research reads them (0x00568910) | unitactions |
| 0x0056a220 / 0x0055e190, `Leader_enter_new_era` | `Leader_unlock_technology(tech, ..., era_check)` with its fourth argument set (a tech researched, and the debug grants), for as long as 0x0056d7f0 lets the player into the next era: no tech of its era or before lacks it that is not optional (TECH flag 0x20000) and whose prerequisites it can reach | era |
| 0x0052d140 / 0x00523080, the era's splash | the new era of the screen player, outside a network game, after turn 0 | era |
| 0x0056a500 / 0x0055e470 | the new era of a race with trait 3 (scientific): a tech of the era it lacks, with its prerequisites known, which it is given | era (the Byzantines and the Greeks) |
| 0x0056bda0 / 0x0055fd00 | the new era when exactly two players in the game (not the barbarians) are in it | era (the second of three) |
| 0x00544b80 / 0x0053a860, 0x00568ed0 / 0x0055ce50 | a revolution: from war weariness in the production phase, from `NEW_GOVERNMENT_AVAILABLE` and from `CONFIRMREVOLUTION` | government, revolution |
| 0x004e52c0 / 0x004dc8e0, `NEW_GOVERNMENT_AVAILABLE` | the grant of every tech to the human, outside a network game; it asks only for a tech that is a government's prerequisite (GOVT+0x1b8), and the second choice starts a revolution | era, revolution (the question) |
| 0x004e4fb0 / 0x004dc5c0, `CONFIRMREVOLUTION` | Shift+G on the main screen (and on the network game's). During a revolution (the government is the transition government, scenario 0x009e65d0) it only says `ALREADYREVOLTING`; with fewer than two other governments known, `REVOLUTIONNOTAVAILABLE` | revolution (both, and a revolution declined) |
| 0x00568c20 / 0x0055cbb0 | the end of anarchy | government, revolution |
| 0x004bac00 / 0x004b3c30, 0x004bb070 / 0x004b4090, the plague | `sub_004fe5c0` at each turn's end, outside a network game, where the scenario's GAME `permit_plagues` is set and fewer than `plague_max_occurrences` have come: the first time, the start is moved by a draw within the variation; from the start year to the duration's end each city has its turn of the plague (0x004bac00), then each has its end (0x004bb070) and the next start is set a grace period later. The saves of the standard rules don't permit it | plague (the "Fall of Rome" scenario) |
| 0x005e5130 / 0x005d5d00, a resource that runs out | `sub_004fe000` on every fifth turn: for each tile with a resource (GOOD) for which 0x005f2f60 holds **[guess: a city works it]**, whose owner knows the GOOD's tech (+0x4c) and whose GOOD has a chance (+0x44, 1 in that many) not 0, a draw of `rand_int(chance)` that comes out 0 | plague |
| 0x00548d80 / 0x0053e900, the history book | `perform_interturn` outside a network game, for the screen player in the first two eras once 1000 years have passed since the year of the object at 0x00b4c4e8 (+0x2758), 500 from the third era: the game loop sets that year as it starts (0x00548ce0, so at a load as at a new game) and this sets it again. It draws the C runtime's `rand` for its title and topic (`docs/re/rand.md`), from `Great_Books.txt` | plague (1000 years a turn) |
| 0x0056c370 / 0x00560280, `player_sell_improvement` | the production phase (0x0056c5a0, two calls) | borders, defeat, government, unitactions |

The sessions reach every function of #191's list. Each reaches the
branches named; others, such as an AI's golden age from a battle, the
scientific civilisation's free tech for the screen player, or a revolution
refused for want of governments, are not reached.

## The score

A player's `score` (player+0x4c, a float) is the average over the turns of
its score of the turn, and `score_parts` (+0x11b8) the averages of that
score's four parts; the turn limit's winner, retirement's and a player's
end take the highest score, and the Hall of Fame keeps it truncated. The
functions are in `civ3/game/score.cpp` (#229), `native`, the same in both
releases:

| Function | Steam / GOG | What |
|---|---|---|
| `score::turn_score(player, happy, content, territory, future_techs)` | 0x005428e0 / 0x005382b0, stdcall (its callers' ecx, the game, is not read) | (`Game::difficulty` + 1) × (each city of the player's (its owner's byte against the whole index): its citizens (city+0x138) less those `city_citizens_in_state` counts resisting (3) and unhappy (2), plus the happy (0) again; plus each tile of the map (`tile_count`'s word) that is land or a lake (terrain type 0xb) and whose territory is the player's; plus its `future_techs` (+0x104), the future techs it has learned), in 32 bits. Each part asked for (a pointer not null) is cleared first, then gets the happy citizens, the content and specialists (the citizens less the three counts), the tiles, and the future techs; the victory status's score (0x00551810) shows them |
| `score::update_averages()` | 0x00542ab0 / 0x00538480, thiscall on the game | for players 1 to `Game::unknown_144`: on turn 0 the score and its parts as they are, else `(average × turn + value) / (turn + 1)` on the x87 (one load of the turn and of turn + 1 for the five), stored as floats. Then with `Game::flags` 0x2000 each victory location of the list (0x00a755f0 / 0x00a52df0; x and y at +0x24 and +0x28, its holder the word at +0x2c, written as a dword): where `count_units_at(x, y, 6, -1, is_water, -1)` finds none it loses its holder; else `occupier_at(x, y, -1, 1)` holds it, but for the barbarians (0), who lose it; a change adds the replay's entries 0xc (lost, the old holder) and 0xb (taken), and the holder's `victory_points[0]` and `[2]` (+0x11cc, +0x11d4) gain the game's `unknown_340[9]` (+0x364, the points of a location a turn) |
| `score::culture_to_win()` | 0x00542860 / 0x00538230, thiscall on the game | `unknown_340[2]` (+0x348, the culture of a civilization's win) where the GAME has `unknown_1a72`; else `_ftol((width + height) × (that × 0.01f) × -0.5f)` subtracted from 499, truncated to thousands, from 5000 to 500000 (GOG adds the width to the height, which changes nothing) |
| `history::record_turn()` | 0x0054ca10 / 0x00542230, thiscall on the history | `rank_cities`, then `add_turn` (GOG tail-jumps) |
| `history::rank_cities()` | 0x0054ca30 / 0x00542240 | the history's five `top_cities`: each city of the list goes before the first listed city whose culture of its owner (city+0x140) it exceeds, the others moving down, or into the first empty slot; a listed id whose city is gone reads the object at 0 |
| `history::add_turn()` | 0x0054c840 / 0x00542060 | the turn's date on its frame (`date_set_turn`), and the players in the game but the barbarians counted, where the victories go to alliances an alliance once (its first player; counts by alliance on the frame, indexed by the scenario's alliances unchecked): their indices' bits or'ed into `players`, `turn_count` + 1, and a turn (`new 0x28`, `construct_turn(turn, year or 1 for 0, count)`) appended to the list |
| `history::construct_turn(turn, year, count)` | 0x0054c540 / 0x00541d80, thiscall | the vtable (0x0068a5e4 / 0x0066d4fc), its arrays of `count` dwords (`new`): the players' indices, `unknown_28`, scores (`_ftol`), cultures and, with `Game::flags` 0x26000, victory points; an alliance's later members add theirs to its first's entry |

The history (Steam 0x00b5b460, GOG 0x00b38c60, `History` in
`civ3/include/civ3/game/score.h`) is the saved game's HIST record. What
reads its turns is the end of the game's interface: the victory status
screen (0x005509c0) takes the first and last turns' turn and year, the
histograph (0x005525e0, which it and the replay's screen draw) walks the
turns, and the score's view (0x00551810) the players' bits. What reads
`top_cities` is not known **[guess: the demographics' Top 5 Cities]**.

Every session runs the averages and the history's turn; the victory
locations' points run in the alliancelimit and alliancevp sessions, whose
scenario's rules have 0x2000.

## What ends a game

After each turn the game loop calls the victory check (`game_check_victory`,
0x004fad70 / 0x004f1b60), which ends the game when it returns true. A game
ends with a kind in `Game::end_kind` (`Game+0x48`, -1 while it goes on) and
its winner in `Game::winner` (`+0x4c`); the rules that allow each kind are
bits of `Game::flags`, and the check tries them in this order, each while no
kind is set yet:

| Kind | Rule | Set by | What |
|---|---|---|---|
| 8 | 0x26000 | the check | a player's victory points (`victory_points[0]`, player+0x11cc), or an alliance's sum, at the victory point limit (`Game+0x268`) |
| 1 | 0x8 | the check, and a player's end ("A player's end") | one player (`player_bits` of two, with the barbarians), or one alliance, left; the person's end |
| 4 | 0x2 | the check | each of a player's `spaceship_parts` at the RULE's count |
| 7 | 0x10000 | the check | every great wonder (BLDG `characteristics` bit 2) built (`game_wonder_built`, `Game+0x4fc`'s byte); the highest score, or an alliance's |
| 0 | 0x1 | the check | a player's, or an alliance's, land tiles and population (city+0x11c) above the shares `Game+0x34c` and `+0x350` give of all of them |
| 2 | 0x10 | the check | a city whose culture of its owner reaches `Game+0x344`; or a player's culture (player+0x183c), or an alliance's, at what 0x00542860 gives and above twice every other's |
| 3 | 0x4 | the check, and the hotseat vote (0x004ffc10) | the United Nations' vote every 10 turns (`Game+0x50` counts down): more votes than half of the players in the game but one (0x005ef150, which counts the barbarians) |
| 5 | | the check | the turn limit (`Game+0x26c`, with a warning 20 turns before) or a network game's time limit: with 0x26000 the most victory points (the highest score among those tied), else or where no one has any the highest score |
| 6 | | retirement (`main_screen_retire`, 0x004e8ad0, "The end of the game") | the highest score |

Where the scenario's GAME has alliances (`game_setup_has_alliances`) and an
`alliance_victory_type` (`docs/re/bic.md`), the sums of kinds 8, 7, 0, 2 and
5 and the test of kind 1 are by alliance, and the winner is the screen
player if it is in the winning alliance, else the alliance's first player.
Of Conquests' scenarios only "9 MP WWII in the Pacific" and "Intro3 New
Alliances" have both; "3 Fall of Rome" (the campaign session's) has
alliances without the victory type.

What reaches each ending (#228), by the session's value hash taken at its
Hall of Fame, `end_kind` and `winner`:

| Kind | Session | Winner | How |
|---|---|---|---|
| 0 | domination | 1, the person | the shares lowered to 1% |
| 1 | conquest | 1, the person | Rome takes the last cities of the two players left; the turn after, the check finds Rome alone |
| 1 | defeat, regicide | an AI | the person's end (`players::check_elimination`) |
| 2 | culturecity | 8, an AI | one city's culture to win lowered to 1 |
| 2 | culture | 1, the person | the person's civilization's culture |
| 3 | unvote | 5, an AI | the Netherlands' election (0x00443920 accepts it, 0x00443990 gives the AIs' votes, the person's from the popup) |
| 4 | spacerace | 1, the person | the last part; the spaceship's screen (`spaceship_screen_update`) and the victory movie (0x004eafc0) |
| 5 | victory | 1, the person | the turn limit, on score |
| 5 | alliancelimit | 5, the person's alliance's first player | the turn limit, by alliance |
| 6 | retire | 1, the person | Ctrl+Q's Retire |
| 7 | wonderwin | 1, the person | every great wonder built |
| 8 | campaign | 1, the person | the victory point limit lowered to 1 |
| 8 | alliancevp | 1, the person | the victory point limit lowered to 1, by alliance |

The unvote session's save has the turn limit's warning come in its first
turn. The end of the game (`game_end`, 0x004f9fb0, "The end of the game")
and its screens run in each; unvote's
and conquest's play the replay's first events (0x0059ba30, `REPLAY_WIN`, the
event's place on the replay's map, which the replay calls per event and
which waits for the mouse), and retire shows the victory status's score
(0x00551810, which reads the parts of the turn's score, 0x005428e0). The
hotseat vote (0x004ffc10) is not reached, as a hotseat game can't start
(#89), nor are the network game's endings (0x0047c3a0, 0x00470c20,
0x00478d40).

## The victory check

The check and the United Nations' election are in `civ3/game/victory.cpp`
(#232), `native`, the same code in both releases (the two compilers differ
in registers and in GOG's copies of the results' strings as words and
dwords where Steam inlines `strcat`):

| Function | Steam / GOG | What |
|---|---|---|
| `victory::check(from_network)` | 0x004fad70 / 0x004f1b60, cdecl, a byte, returns al | the victory check, below |
| `victory::hotseat_vote(player)` | 0x004ffc10 / 0x004f6810, cdecl | the United Nations' vote of a hotseat game, below |
| `victory::accepts_election()` | 0x00443920 / 0x00441b40, thiscall on a player, returns al | whether an AI that owns the United Nations calls the election: a count from 1, plus each other player in the game (`player_bits` by its `id`, the index compared with the AI's `id`) whose `mood_toward(id, 1)` is 0, above `(count_bits(player_bits) - 1) / 2` (signed) |
| `victory::vote(candidates, votes)` | 0x00443990 / 0x00441bb0, thiscall on a player, `ret 8` | an AI's vote: itself where it is a candidate, else of the candidates in the game the one of the lowest `attitude_toward(q, 1)` (slot 0x84), below 0 (from 0 and none, the first of equals), else 0, to abstain; written to `votes[id]` |
| `biq::game_setup::has_alliances()` | 0x005f1c30 / 0x005e2420, thiscall on the GAME, returns al | whether an entry of `civ_alliances` (of `playable_civ_count`) is not 0 |

The check (each step only while `end_kind` is -1, but where said):

1. In a network game (`is_multiplayer`) whose vote of the United Nations
   is under way (`mp_object+0x213f`) it returns false, unless
   `from_network`: the network's own call (0x0047d6f0, once it sets
   `mp_object+0x216b`, the end agreed), which goes on. `quit_game` set,
   true; a kind already set, false.
2. Land and population: each tile that is land or a lake (`is_water`, slot
   0x8c, else terrain type 0xb by slot 0xc8) counts for its territory's
   owner (slot 0x98, a byte), and each city's citizens (city+0x138) for its
   owner, in two arrays of 32 on the frame and their totals.
3. Victory points (rules 0x26000): with alliances (`has_alliances` and
   the GAME's `alliance_victory_type`) each alliance's sum of its members'
   `victory_points[0]` at `victory_point_limit` or more wins, alliances 1
   to 4 in order; then each player from 0 to 31 not in an alliance (or not
   in the game, whose points count too) at the limit wins, the later pass
   taking the place of the alliances' winner.
4. Conquest (0x8): `count_bits(player_bits) - 1 == 1` (the barbarians'
   bit and one more) is won by the first player in the game from 1; else
   where the scenario has alliances (without the victory type), every
   player in the game in one alliance, not 0, wins it for the screen
   player where its bit is in the game (`players_id` of the index), else
   for the alliance's last player.
5. Space race (0x2): the first player in the game whose
   `spaceship_parts[j]` (a word, signed) reaches the RULE's
   `spaceship_parts[j]` for each of `spaceship_part_count` (none where the
   count is 0).
6. Wonders (0x10000): every BLDG record with characteristic bit 2 built
   (`game_wonder_built`'s al, and'ed): the highest of each alliance's sum,
   then of each other player's, by victory points with 0x26000, else by
   score, from 0, strictly above (`fcom`'s C0 and C3 clear, which a NaN
   never passes), stored as a float. An alliance's sum of scores is
   `_ftol(sum + score)` per member on the x87 (`fld score; fild sum; fadd`,
   so the precision control rounds it). The winner 0 where no one is above
   0.
7. Domination (0x1): an alliance's land and citizens above
   `percent × total / 100` (signed, the percentages `unknown_340[3]` and
   `[4]`, after a 32-bit product), won for the screen player where its race
   is in that alliance, else its first member; else a player's alone.
8. Culture (0x10): the first city of the list whose culture of its owner
   (city+0x140) reaches `unknown_340[1]` wins for its owner. Else an
   alliance's culture (player+0x183c) at `culture_to_win` and above twice
   every other alliance's (`sum > mine / 2`, signed) wins for its screen
   or first member; and then, whether or not it did, a player's alone the
   same way against every other player in the game.
9. The United Nations (0x4; not while a network vote is under way): the
   candidates (a byte per player on the frame, and `un_candidates`, which
   nothing here clears) are the players in the game with the wonder of
   flag 0x2000 (`count_wonders_with_flag`; the last of them owns it) or
   with more than a quarter of the land or of the citizens (signed
   division). Without an owner nothing happens; while `un_countdown` is
   above 0 it counts down (in a network game once a turn, by
   `un_last_turn`, 0x00a4abe4 / 0x00a283e0). At 0 it is 10 again and the
   owner calls the election: an AI by `accepts_election`; a person on the
   screen by the popup DIPLOVICTORYVOTEOPTION's first answer, or in a
   network game the host is asked (`mp_object+0x2064` = 0x200, the four
   after it -1, the vote under way); another person only outside network
   and hotseat games. `un_accepted` and `un_owner` keep it; a hotseat game
   goes to its vote (below) instead. In a network game an AI's election is
   the host's to send (0x00470c20). Else the vote: where one candidate is
   alone the most populous other player in the game is one too; each
   player in the game votes, an AI by `vote`, the person on the screen on
   the popup DIPLOVICTORYVOTE ("Abstain" or a candidate's leader, kept in
   `un_votes`, with `un_voted` set and 0x009d765c / 0x009b4e60 at 6 while
   it shows); the results (DIPLOVICTORYVOTERESULTS, a line per player in
   the game, "^leader abstains.  " or "^leader votes for leader.  ") are
   shown, and the first candidate with more votes than `(count_bits - 1) /
   2` wins; none, NODIPLOVICTORY.
10. The turn limit's warning: once (0x00a4abe1 / 0x00a283dd, cleared at
    the end) at `turn_limit - 20`, RETIREWARNING with the limit's date.
11. The turn limit (`turn == turn_limit`), or in a network game a time
    limit (`time_limit`, not 0) that `mp_object+0x24` has reached: it adds
    `timeGetTime()` less its last reading (`+0x2078`, where not 0) while
    not stopped (`+0x213d`). A network game whose end is not agreed asks
    the host (0x00478d40) and goes on. Else kind 5: with alliances their
    sums (victory points with 0x26000, else scores as for wonders); then
    each other player's score, strictly above the best, and victory
    points: the most above 0 win, and where several share them (a mask of
    their indices), the highest score among them, from 0.0, the earlier of
    equals (Steam's test of `fcom` takes a NaN score too, GOG's not; a
    score, an average of integers, is never one); without victory points
    the highest score.
12. A kind set: for a space race won by the screen player outside a
    network game, the spaceship's screen (`spaceship_screen_update(1)`)
    and the victory movie (0x004eafc0 on the main screen); `mp_close` in a
    network game; `game_end(kind, winner)`. Then a network game, or one
    that was at the check's start, ends (`back_to_menu`, `quit_game`,
    true); else the popup GAMEOVERMAN asks, and its first answer does the
    same, the other plays on (false).

The hotseat vote: a person in the game (by `human_players`) whose election
`un_accepted` called in a hotseat game, and who has not voted
(`un_voted`), votes on the ballot as above if it is the screen player,
its choice added to its `un_votes` entry. Once as many entries of
`un_voted` (all 32) are set as there are people in the game, the AIs vote
on copies of `un_candidates` and `un_votes`, the results are shown and
counted as in the check, and a winner ends the game with the question
whether to play on.

The popups live on the check's frame (the United Nations' 0x26c0 below the
entry esp, the question to play on 0x4d74, the warning's date 0x4ef4, the
candidates 0x4f14 and votes 0x4e74; the hotseat vote's 0x4d74, 0x26c0,
0x4e14 and 0x4df4), whose addresses go to their methods. Their
destructors (`popup_destruct`, 0x00427180) are inlined in four ways, whose
calls the hand-written code makes in the same order: the election's
question calls it; the vote's calls the member at 0x1468's destructor
and the lists'; the question to play on inlines that member too, with its
virtual bases' vtables and its parts' destructors (0x00642f10, 0x00632450,
0x00640cc0, 0x0063e8d0, 0x006347f0, named by their offsets in the popup;
its first call, Steam's 0x0060a9a0, does nothing, GOG's linker folded it
with `debug_trace`, and is left out), and each list's two steps, whose
clear (0x00401df0) it calls in some and inlines in others; the hotseat
vote's call the base's destructor of a list (0x004010e0) instead. Each
golden session of "What ends a game" runs the check every turn, and the
unvote session the election with an AI's acceptance and votes and the
person's ballot; the hotseat vote has no session (#89), so the tester alone
checks it.

## The end of the game

What follows a kind set ("What ends a game") is in `civ3/game/victory.cpp`
too (#233), `native`, the same code in both releases (GOG copies the
popup's keys as dwords and words where Steam inlines `strcat`, and tests
retirement's `fcom` otherwise, below):

| Function | Steam / GOG | What |
|---|---|---|
| `victory::end(kind, winner)` | 0x004f9fb0 / 0x004f0e60, cdecl | the end of the game, below; the victory check, the hotseat vote, a person's end (`players::check_elimination`), retirement and the network game's end (0x0047c3a0) call it |
| `main_screen::retire()` | 0x004e8ad0 / 0x004e0130, thiscall on the main screen | retirement, below; Ctrl+Q (0x0046cbe0) and 0x00579160's choice 4 call it |

The end, with the kind and winner it is given (the checks of Game's own
end kind and winner come last):

1. A date on its frame (`dataio_construct`, the DATE's vtable,
   `date_construct`). In a network game it runs once:
   `game_end_running` (Steam 0x00767440, GOG 0x0074d0a0) set, a second
   call does nothing; it is cleared at the end.
2. The popups closed (`close_popups(1)`, 0x004a6ae0 / 0x0049ff90) and the
   game's popup taken (`get_popup_form`). In a hotseat game a winner that
   is a person (`human_players` by its `id`), but by retirement, becomes the
   screen player.
3. The rest only where the history's `players` (0x0054cea0 /
   0x005426b0 reads it) has two bits or more (`x & (x - 1)`: two players
   counted): the turn timer stopped (`timer_stop`, 0x00644e80 /
   0x00620760, on `turn_timer`), the map's music stopped (its playlist's
   Stop, slot 0x20, where `map_music` is set) and, with bit 3 of the
   new-game setup's preferences, the credits' music played (`sound_play`,
   0x0060c690 / 0x005fa6e0, on `credits_music`, `docs/re/sound.md`).
4. The winner's bonus, but by the turn limit (5) and retirement (6),
   whoever won: `(date_units_at_turn(turn_limit) -
   date_units_at_turn(turn)) × (difficulty + 1)` (0x005ee710 / 0x005df030,
   the time units, years, from the start to a turn by the GAME's time
   scale; its date is not read), `fild` and `fadd` to the winner's float
   score.
5. The popup on the game's form: for the screen player's win but by
   retirement, END_GAME_WIN (END_GAME_WIN2 by the turn limit) with the
   kind's victory ("a Domination Victory" on, `labels::victories`: kinds
   0 to 8 take 0, 3, 4, 2, 1, 0, 3, 5, 6, another 3) and the winner's
   leader; else END_GAME_LOSS with the kind's defeat (kinds 0 to 8 take 1,
   4, 5, 3, 2, 7, 0, 6, 8 of "an embarrassing defeat" on, another 0),
   humiliating ("a humiliating loss" on) where `rand() % 2` is not 0. Outside
   network and hotseat games, in saves of minor version 5 on, the key's
   suffix _TT and the time taken: `play_time` brought up to GetTickCount
   (as a save does) and its hours, minutes and seconds.
6. The screen player's score cleared where the GAME's `debug_mode` is set
   or `Game::debug_bits` has bit 2 (a network game clears bits 2 and 3
   first).
7. The screens, which #59 hand-writes: the victory screen
   (`victory_screen_show(kind, winner)`, 0x005dd790 / 0x005ce750, on an
   object of 0x8fc bytes on the frame, art\VictoryScreen), the replay
   (`replay_screen_show`, 0x00599be0 / 0x0058c7d0, on 0x00caadf0 /
   0x00c885c8), the demographics (`demographics_show`, 0x00506a00 /
   0x004fd030, on 0x00a553d0 / 0x00a32bd0), the victory status
   (`victory_status_show`, 0x005509c0 / 0x00545eb0, on 0x00b52a48 /
   0x00b30248) and, unless the GAME's `unknown_1a72`, the Historical
   Ranking (`rank_view_show`, 0x00596ab0 / 0x00589610, art\RankView, on an
   object of 0xb80 bytes on the frame, with arrays of members, FLCs and
   FLC players that the C runtime's iterators construct and destroy).
8. The high scores, where the game's rules are the default rules
   (`game_has_setup_kind(2)` false): `high_scores_write(end_kind, won)`
   and the Hall of Fame (`hall_of_fame_show`, 0x0054a1b0 / 0x0053fb80, on
   0x00b4ee78 / 0x00b2c678), `won` the screen player being `Game::winner`
   but by retirement (`docs/re/exe-os.md`, 3.9).
9. A campaign's win, for that win where the GAME's `unknown_1b94` is set:
   the scenario's file name without its folder and extension (on the
   frame), `campaign_record_add`; where it took it, the victory movie
   where every campaign is won (`campaign_record_all_won`, 0x004b03f0 /
   0x004a96c0) and the Campaigns screen (`campaign_screen_show(0)`,
   0x004b0f50 / 0x004aa190).
10. With bit 0 of the preferences, the menu's and the credits' music
    faded out (2000 ms); the victory screen destroyed.

Retirement asks REALLYRETIRE on a popup on its frame; any answer but the
first (0) retires. The game goes back to the menu (`back_to_menu`,
`quit_game`), but in a hotseat game where another person (`human_players`
and `player_bits` by its `id`) is in the game. The winner is the highest
score of players 31 down to 1 that are not above `Game+0x144`, strictly
above -1.0f (`float_minus_1`), the higher index of equals; none, -1 (Steam
takes it on `fcom`'s C0 alone, GOG on C0 without C2, which differ only for a
NaN score, which an average of integers never is). The turn timer (the
main screen's +0x2e164) and the map's music stop; `Game::end_kind` becomes
6 and `Game::winner` the winner; where no kind was set before, the end
(`mp_close` first in a network game). Where the game goes on, the main
screen's byte at +0x2e198 is cleared [what: not known], the screen player
leaves the game (`check_elimination(-1, 0, forced)`) and the end kind is
-1 again. Its popup's destructor is inlined as the hotseat vote's end
popup's ("The victory check").

The end keeps on its frame the date (0x1614 below its entry esp), the
victory screen (0x14a0), the Historical Ranking (0xba4) and the
campaign's name (0x15a4), and calls 0x1628 below its entry before it knows
that it runs and 0x1634 after; retirement its popup at 0x26c0, with calls
at 0x26d0. Every golden session of "What ends a game" runs the end, the
retire session retirement (its refusal and its yes); none has a hotseat
game or a network game's end, which the tester alone checks.

## Open questions

- The meaning of most of the diplomacy arrays, the relation's 19 fields,
  `unknown_10b0`, the floats and ints at 0x11b8, the arrays at 0x1330 to
  0x1530, the three arrays of lists and the ring: their shape is certain,
  their meaning is a guess or unknown.
- `password`'s length.
- The unnamed vtable slots.
