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
| `rules_kind` | 0x01c | uint8 | the default rules that the scenario's are: 1 conquests.biq's (the load sequence sets it where the file's Adler-32 is the one conquests.mb holds, and it was 0), 2 civ3F.bix's, which a network game's set-up chooses by a popup (0x0055a5e0: `(choice != 0) + 1`), 0 its own; reading the "BIC " record sets it |
| `default_rules_kind` | 0x01d | uint8 | the `rules_kind` of the default rules that the load sequence loaded last |
| `loaded` | 0x01e | uint8 | whether the last load sequence's load gave 0 |
| `rules_file` | 0x01f | char[0x104] | a file to take the default rules from instead (a network game's `MPRules.tmp`), cleared at each load sequence's end |
| `biq_size` | 0x124 | uint32 | the BIQ data's bytes: `ftell` at the end of the file in the loader (3, too large, from 0xfffffffe on), what the writer wrote, and in a saved game the bytes that follow its "BIC " record |
| `path` | 0x128 | char[0x104] | the scenario's folder, its file's path without the extension and with a `\` (`scenario_set_folder`, `docs/re/exe-os.md`, 3.1), in the saved game's record |
| `file` | 0x22c | char[0x104] | the scenario's file, which `scenario_set_folder` sets the folder from, in the record |
| `path_changed` | 0x330 | uint8 | `scenario_set_folder` and reading the record set it if `path` differs from the one before |
| `unknown_331` | 0x331 | uint8 | set while a saved game's scenario loads (0x005a7f40), cleared by the load sequence after the default rules; no read of it found |
| `from_saved_game` | 0x332 | uint8 | set while the "BIC " record's read loads a saved game's scenario (0x005a7d90), so that the scenario loader (0x005a8b60) keeps the folder the record gave |
| `civ3_folder`, `ptw_folder` | 0x333, 0x437 | char[0x104] | the folders of Civilization III and Play the World, with a `\` at the end, empty until the resolver or their getters ask for them |
| `load_path` | 0x63f | char[0x104] | the file the loader reads (`lstrcpynA`); `save0.tmp` after a saved game's load |
| `found` | 0x743 | char[0x104] | the resolver's result (`scenario_resolve`, `docs/re/exe-os.md`, 3.2) |
| `sections_loaded` | 0x848 | uint32[5] | a bit per section as it loads, as in the loader's request mask (below): -1 from the constructor, 0 from the reset |
| `default_citizen` | 0x85c | int32 | the last CTZN record whose first field is set |
| `lowest_culture_ratio`, `lowest_culture_ratio_index` | 0x860, 0x864 | int32 | the lowest CULT `ratio_percent` and its record (the first of equal ones), which CULT's load sets to 0 and -1 and then finds (0x005a7000 / 0x00599550); 33 and 5 in the benchmark |
| `default_government` | 0x868 | int32 | the last GOVT record whose `is_default` is set, else 0: Despotism, 1, in the benchmark |
| `first_human_player` | 0x86c | int32 | the first LEAD record whose `human` is set; -1 without LEAD records (the benchmark's); with records but none human, record 0 is made human and it is 0. The load sequence moves that player to the first place, outside a network game, and sets it to 0 |
| `dated_tech_count` | 0x870 | int32 | the TECH records whose era is not -1, which the loader counts |
| `base_unit_type_count` | 0x874 | int32 | the PRTO records whose `base_type` is -1, which the PRTO reader counts ("PRTO, TERR and GOOD"); a saved game's GAME record of a format before 0x11 sizes an array by it; 124 in the benchmark |
| counts | 0x878 to 0x8c4 | int32 | one per section (below), compared signed |
| `transition_government` | 0x8c8 | int32 | the last GOVT record whose `is_transition` is set, else -1: Anarchy, 0 |
| `version` | 0x8cc | 0x2d4 bytes | the VER# record (below) |
| `old_format` | 0xba0 | uint8 | set for a version below 12.03 (`major + minor * 0.01`), or 12 TERR records, which the loader converts to 14; the TILE reader reads it |
| arrays | 0xba4 to 0x3e28 | pointers | one per section (below) |
| `game_setup` | 0xbc8 | 0x3100 bytes | the GAME section's object ("The other sections") |
| `rules` | 0x3cdc | 0x138 bytes | the RULE section's object ("The other sections") |
| `flavors` | 0x3e2c | pointer | the FLAV section's object, whose records are nested ("FLAV") |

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
| ERAS | 0x890 | 0xbbc | 0x10c | 0x00 | 0, 4 | 0x005a96f0 / 0x0059bb20; a count other than 4 shows an error |
| ESPN | 0x894 | 0xbc0 | 0xec | 0x00 | 0, 5 | 0x005a97e0 / 0x0059bc10; a count other than 9 shows an error |
| EXPR | 0x898 | 0xbc4 | 0x2c | 0x00 | 0, 6 | 0x005a98d0 / 0x0059bcf0; a count other than 4 shows an error |
| GOOD | 0x89c | 0x3ccc | 0x5c | 0x00 | 0, 7 | 0x005a9980 / 0x0059bd90 |
| GOVT | 0x8a0 | 0x3cd0 | 0x1e8 | 0x08 | 0, 8 | 0x005a9a70 / 0x0059be40 |
| LEAD | 0x8a4 | 0x3cd4 | 0x6c | 0x00 | 2, 1 | 0x005a9b10 / 0x0059bee0 |
| PRTO | 0x8a8 | 0x3cd8 | 0x138 | 0x00 | 0, 10 | 0x005a9be0 / 0x0059bfb0 |
| RACE | 0x8ac | 0x3cc8 | 0x974 | 0x10 | 0, 11 | 0x005a9d90 / 0x0059c150, which its reader inlines with the count at most 32 |
| SLOC | 0x8b0 | 0x3e14 | 0x10 | - | 1, 2 | 0x005a9e50 / 0x0059c210 |
| TECH | 0x8b4 | 0x3e18 | 0x74 | 0x00 | 0, 12 | 0x005a9f00 / 0x0059c2c0 |
| TFRM | 0x8b8 | 0x3e1c | 0x74 | 0x00 | 0, 14 | 0x005a9ff0 / 0x0059c370; always 13 |
| TERR | 0x8bc | 0x3e20 | 0xf0 | 0x04 | 0, 13 | 0x005aa0e0 / 0x0059c420; always 14 |
| UNIT | 0x8c0 | 0x3e24 | 0x7c | - | 1, 3 | 0x005aa190 / 0x0059c4d0 |
| WSIZ | 0x8c4 | 0x3e28 | 0x54 | 0x00 | 0, 15 | 0x005aa250 / 0x0059c590; a count other than 5 shows an error |

The other sections: VER# (4, 0) goes to `version`, GAME (2, 0) to the
object at 0xbc8, RULE (0, 9) to the one at 0x3cdc, FLAV (0, 16) through the
pointer at 0x3e2c, and WCHR (1, 7), WMAP (1, 4), TILE (1, 6) and CONT (1, 5)
to the map. After the benchmark save's load, the words are 0x1ffff, 0, 1, 0
and 1. The BLDG record's name is at 0x44 (char[32]; the constructor sets
"New Building" with `strncpy` of 31 and a NUL): the benchmark's are Palace,
Barracks, Granary, Temple and so on to Secret Police HQ, the 83rd.

## PRTO, TERR and GOOD

The unit types, the terrains and the resources: the rules that units, tiles
and the path search read (`civ3/include/civ3/game/biq/unit_type.h`,
`terrain.h` and `resource.h`). A unit's type, a tile's terrain and a tile's
resource are indexes in their arrays. The records' code is the same in
both releases, but for the registers some of the readers hold. The fields
are from the readers and constructors of both releases, and from
`conquests.biq` (decompressed: GOOD records of 88 bytes, TERR records of
233 and PRTO records of 255 bytes and 4 per int of their lists, as the
fields below add up to). The benchmark's values below are the same in
both releases after the save's load.

| Function | Steam | GOG | Convention |
|---|---|---|---|
| PRTO's reader `(stream)`: the section | 0x005a3470 | 0x00595c40 | thiscall on the scenario, `ret 4` |
| a unit type's read `(stream, version)` (the version is not used), constructor, reset, destructor | 0x005f4d20, 0x005a9ca0, 0x005f4560, 0x00403a70 | 0x005e54b0, 0x0059c070, 0x005e4d00, 0x00403590 | thiscall, `ret 8`, `ret`, `ret`, `ret` |
| a list's read `(stream, record)`, reset | 0x005f43d0, 0x005f4380 | 0x005e4b70, 0x005e4b20 | thiscall, `ret 8`, `ret` |
| `has_ability(index)`: bit `index` of `abilities`, from 32 of `more_abilities` | 0x005f4750 | 0x005e4ef0 | thiscall, `ret 4`; a bool in al |
| the translation of a file's actions before 10.0 | 0x005f5310 | 0x005e5ab0 | thiscall |
| a unit type's write `(stream)` | 0x005f4790 | 0x005e4f20 | thiscall, `ret 4` |
| TERR's reader `(stream)` | 0x005a3cb0 | 0x00596490 | thiscall on the scenario, `ret 4` |
| a terrain's read `(stream)`, constructor, destructor | 0x005f8b50, 0x005f8340, 0x00403b80 | 0x005e9300, 0x005e8af0, 0x00403690 | thiscall, `ret 4`, `ret`, `ret` |
| `set_resource_count(count, allocate)`, `share_resource_count(Terrain*)`, `default_landmark(index)` | 0x005f8600, 0x005f8460, 0x005f8680 | 0x005e8db0, 0x005e8c10, 0x005e8e30 | thiscall, `ret 8`, `ret 4`, `ret 4` |
| the flags' setters: causes disease, cured, disease strength | 0x005f8570, 0x005f85d0, 0x005f85b0 | 0x005e8d20, 0x005e8d80, 0x005e8d60 | thiscall, `ret 4` |
| TERR's writer, a terrain's write `(stream)` | 0x005a53c0, 0x005f8740 | 0x00597b30, 0x005e8ef0 | thiscall, `ret 4` |
| a resource's read `(stream)`, constructor, write `(stream)` | 0x005f30c0, 0x005f2f00, 0x005f2fa0 | 0x005e3860, 0x005e36a0, 0x005e3740 | thiscall, `ret 4`, `ret`, `ret 4` |

GOOD's section has no reader of its own: the loader (0x005a1ab0 / 0x00594290)
reads it inline, at 0x005a1d6d / 0x0059454b: the tag again, the count, the
resize and each record's read. The writer (0x005a48a0 / 0x00597070) writes
PRTO's and GOOD's inline and TERR's with its own function. A terrain is not
always an array's: the object of vtable 0x0068814c / 0x0066b04c that
0x004dadf0 / 0x004d2800 constructs has one of its own, from `new(0xf0)`, at
+0x130.

### The resizes

PRTO's and TERR's resizes (above, "Sections") free the array with the C
runtime's `eh_vector_destructor_iterator` and the records' destructor, then
`delete` the block with its count before the array; then for a count above
0 they make `new(count * size + 4)`, write the count first and construct
the records with `eh_vector_constructor_iterator`. They keep the block in
their argument's slot and set the count whatever happens, with no array for
a count of 0 or less or a failed allocation. RACE's resize and those of
LEAD and the map's sections are the same code (`resize_array` in
`civ3/game/biq/records.h`). GOOD's resize frees its array
with a plain `delete` (no destructors, no count before it), makes
`new(count * 0x5c)` and runs the constructor on each record itself. The
exception handlers of the three and of the unit type's constructor are
0x0067f6fb, 0x0067f7fb, 0x0067f69b and 0x0067f75b / 0x0066138b, 0x0066148b,
0x0066132b and 0x006613eb.

### The readers

A record's reader reads its length (`fread(&unread, 4, 1)`, which it does
not count), then each field with `fread(field, 1, size)` if `unread >=
size`, taking off what fread returns; at the end it seeks past what is left
(`fseek(stream, unread, SEEK_CUR)`) and leaves that in the record. In a
*run* of fields, the first that does not fit skips the rest of the run; the
other fields are tested on their own. A field that is not read keeps the
constructor's value, but for those with a *default* below, which the reader
stores instead.

The PRTO reader reads the tag again, the count, resizes the array and reads
each record. It counts the records whose `base_type` is -1 in
`base_unit_type_count`, then sets up what older versions lack. The version
is `major + minor * 0.01f`: on the x87, `fild qword` of the minor version as
an unsigned dword, `fmul` by 0.01f and `fiadd` of the major. It is stored
as a float, which each test loads and compares with a float constant
(Steam: `test ah, 1; je`, GOG: `test ah, 5; jp`). Each test of a version
below 10.0, 2.11, 11.0, 11.01, 11.03 and 11.05 notes it with
OutputDebugStringA ("[Scenario::loadPRTO()]: Setting up data added in
v2.11", and so on), then goes over the records:

- below 10.0: the translation of `old_orders` and `old_air_missions`
  (bits 0 to 4 to `actions[0]`, 5 to 13 to `[1]`, 14 to 26 to `[2]`; of the
  air missions 0 to 4 to `[3]` and 5 to 18 to `[4]`, after clearing them),
  which then zeroes both;
- below 2.11: bits of `actions[4]` from the others (from `[1]` bit 4, `[2]`
  bits 0 or 2, 2, 3, 2, 6, 7, 8, 10, 11, 11 and `[3]` bits 0 and 4, to bits
  1 to 13 in turn);
- below 11.0: `actions[0]` bit 6 from its bit 2, bit 5 from the AI's bit 3;
  `actions[1]` bit 9 for a land unit with an attack that is not immobile;
  `actions[2]` bits 13 to 15 for the terraformers; `actions[4]` bit 0 from
  `actions[0]` bit 6, bit 14 from `actions[2]` bit 11, and bit 15 from
  `actions[0]` bit 4 or `actions[3]` bit 3;
- below 11.01: `actions[0]` bit 5 for those that are not immobile;
- below 11.03: `actions[4]` bit 16 for all;
- below 11.05: `bombard_effects` 1 for those with a bombard strength.

The TERR reader reads the tag and the count, sets `old_format` to 0 and
always makes 14 records. A count of 14 reads them in order. A count of 12
reads the first 9 to 0 to 8 and the last 3 to 11 to 13, and sets
`old_format`: the marsh and the volcano stay as constructed. Any other count
shows the error BIC_ERROR_TERR (the text parameters 0 = 14 and 0 = the
file's path, 0x0063e350 and 0x0063e390 / 0x0061c570 and 0x0061c5a0, then
0x005dcab0 / 0x005cdac0 `(key, 1)`) and then reads that many records into
the 14, past them for more than 14, as the original does. Its version is
stored with `fst`, so that its first test compares the unrounded sum
(`test ah, 0x41`, Steam's `je`, GOG's `jp`); for a 12.03 file that is above
12.03f, and the test does not hold:

- at most 12.03: the marsh and the jungle cause disease of strength 50,
  not cured, and the flood plain causes it, cured;
- below 12.0: the marsh and the volcano get bits of the desert's count of
  resources (if they have none), the flags 0, 0, 1, 1, 0, 0, 0, 0 (volcano)
  and 0, 0, 0, 1, 0, 1, 1, 0 (marsh) from `allow_cities` on, movement costs
  9 and 2 and their names;
- below 12.02: each terrain's `default_landmark(index)`: the landmark's
  fields from the terrain's, the names copied with `strncpy` of 31 (no NUL
  after), and `landmark_enabled` for desert, plains, grassland, hills,
  mountains, forest and sea;
- below 3.09 (noted): no cities on mountains, coast, sea and ocean;
- below 3.13 (noted): no colonies on coast, sea and ocean;
- below 11.10 (noted): mountains and jungle impassable by wheeled units;
- below 11.12 (noted): no airfields, forts, outposts or radar on coast, sea
  and ocean.

The writers write the same fields in the same order with `fwrite(field, 1,
size)` (each a record's length placeholder first, then its fields, then
the length, the bytes written, over the placeholder). They keep the length
in the stream's argument slot. TERR's writes `landmark_mining_bonus` again
in the place of the dword that its reader does not keep; `conquests.biq`
has that. It copies it to a local of its frame and writes it from there,
and it sets `unknown_80` to 3, the constructor's value, in the record before
it writes it, so that a record read without it (0) is written and left
with 3. PRTO's writes a list as its own field, its count and `count` ints
from the vector's start, whatever the vector's size, each copied to a
local first; it writes an int only while the length so far (the sum of
what `fwrite` gave) is at least 4, a copy of the reader's test of what is
left, which holds after the first field for a stream that takes every
byte. How the writes' counts and the readers' compare is in "Loading and
writing".

### Unit types

0x138 bytes (the resize's `new(count * 0x138 + 4)`, the readers' stride).
*File* is the field's offset in the file's record from its length on,
which is the record's own up to the padding after `ignore_movement_cost`;
after the first list it depends on the lists' counts.

| Field | Offset | Type | File | Default | What |
|---|---|---|---|---|---|
| `unread` | 0x000 | uint32 | length | | what is left of the length; 0 in the benchmark |
| `zone_of_control` | 0x004 | int32 | 0x04 | | *zoneOfControl*: 1 for Cavalry, Tank, Mech Infantry, Modern Armor, Army, Panzer, Cossack and the rest of 16 |
| `name`, `civilopedia_entry` | 0x008, 0x028 | char[32] | 0x08, 0x28 | | "Settler", "PRTO_Settler"; read only together (the entry only if the name was); the constructor gives "New Proto" (0x0074cbbc / 0x0072fb80) and "" with `strncpy` of 31 and a NUL |
| `bombard_strength`, `bombard_range` | 0x048, 0x04c | int32 | 0x48 | | a run of 13 to `upgrade_to`; Catapult 4 and 1, Bomber 12 |
| `capacity` | 0x050 | int32 | 0x50 | | units it carries: Galleon 4, Army 3 |
| `shield_cost` | 0x054 | int32 | 0x54 | | Settler 30, Army 400; ×10 for a record of `cost_format` below 7 |
| `defence`, `icon`, `attack`, `operational_range`, `population_cost` | 0x058 to 0x068 | int32 | 0x58 to 0x68 | | Galleon's defence 2; icon mostly the record's index; Bomber's range 10; Settler's population 2 |
| `rate_of_fire` | 0x06c | int32 | 0x6c | | Bomber 3; the constructor's clamp gives 0 (at most 10) |
| `movement` | 0x070 | int32 | 0x70 | | whole moves: Galleon 4, Leader 3; the constructor's clamp gives 1 (1 to 100) |
| `required_tech`, `upgrade_to` | 0x074, 0x078 | int32 | 0x74, 0x78 | | TECH and PRTO indexes or -1: Explorer's tech 32, Catapult's upgrade 109 |
| `required_resources` | 0x07c | int32[3] | 0x7c | | GOOD indexes or -1: Bomber's {4, -1, -1} |
| `abilities` | 0x088 | uint32 | 0x88 | | `has_ability`'s first 32 (a run of 8 to `hit_point_bonus`); Warrior 0x2, Explorer 0x10 (all terrain as roads **[guess, C3X]**); 10 is immobile **[guess, C3X]** |
| `ai_strategies` | 0x08c | uint32 | 0x8c | | a bit per strategy: Settler 0x2000 (13, settle), Worker 0x1000 (12, terraform), which the movement cost tests |
| `available_to` | 0x090 | uint32 | 0x90 | | 0xfffffffe **[guess: a bit per RACE record]** |
| `old_orders`, `old_air_missions` | 0x094, 0x098 | uint32 | 0x94, 0x98 | | a file's actions before 10.0 (*standardOrdersSpecialActions*, *airMissions*); 0 once translated; the constructor leaves them |
| `unit_class` | 0x09c | int32 | 0x9c | | 0 land, 1 sea, 2 air (112, 21 and 8 of them), which the movement cost compares |
| `base_type` | 0x0a0 | int32 | 0xa0 | | *otherStrategy*: -1, or the PRTO record of which this one is a copy with another AI strategy (records 124 to 140) |
| `hit_point_bonus` | 0x0a4 | int32 | 0xa4 | | 2 have 1 |
| `actions` | 0x0a8 | uint32[5] | 0xa8 (20 bytes) | | a word each of orders, special actions, worker actions, air missions and *actionsMix*: an action's id has its word in the top 4 bits; Settler 0x7f, 0x1, 0x1002, 0, 0x18001; the constructor's words 0, and the orders' 0x0fffffff |
| `bombard_effects` | 0x0bc | int32 | 0xbc | | 16 have 1 |
| `ignore_movement_cost` | 0x0c0 | uint8[14] | 0xc0 | | per terrain; 0x005cb3b0 / 0x005bc830 reads it for the movement cost; 86 records have [12] set |
| `requires_support` | 0x0d0 | int32 | 0xce | | 110 have 1; the constructor gives 1 (the two bytes before are padding) |
| `cost_format` | 0x0d4 | int32 | 0xd2 | 0 | *useExactCost* in the community's notes; the reader multiplies `shield_cost` by 10 below 7 and then sets 7; 7 everywhere |
| `unknown_d8` | 0x0d8 | int32 | 0xd6 | 0 | 0 everywhere **[guess: *telepadRange*]** |
| `unit_telepads` | 0x0dc | IntList | 0xda | | empty everywhere |
| `enslave_results_in` | 0x0f4 | int32 | | -1 | Man-O-War 63, Privateer 65, Javelin Thrower 1 |
| `stealth_targets` | 0x0f8 | IntList | | | Submarine's 18 types, Stealth Fighter's 92 |
| `building_telepads` | 0x110 | IntList | | | empty everywhere; the reset leaves it |
| `creates_craters` | 0x128 | uint8 | | 0 | 19 have 1; 3 bytes of padding |
| `worker_strength` | 0x12c | float | | 1.0 or 0 | Worker 1.0; the default is 1.0 for the terraformers (`ai_strategies` bit 12) and those with any of `actions[2]` bits 0, 2 to 10 and 13 to 16 |
| `more_abilities` | 0x130 | uint32 | | 0 | `has_ability` from 32 on; 0 everywhere |
| `air_defence` | 0x134 | int32 | | 0 | Flak 2, Mobile SAM 4, AEGIS Cruiser 3 |

A list (`biq::IntList`, 0x18 bytes) is the file's int, count and ints: its
`unknown_0` (1 everywhere; the reset gives 1), `count`, and an MSVC 6
`std::vector<int>` at 0x08 (its allocator's byte, then the start, end and
capacity of its block). Its reader reads the first field, then the count;
it resizes the vector to the count (`insert(end, n, &zero)` 0x004c9430 /
0x0057aff0 or `destroy(first + count, end)` 0x004c9640 / 0x004c1e80), then
reads each int while 4 bytes are left: an int not read keeps its value, 0
for a new one. Where the file ends before the record, fread reads short
and each int left gets what its local held: the last int read, or for
the first an uninitialised local's value. The compiler put that local
in a dead argument slot, which each build chose differently: Steam's
holds the stream's address, GOG's the 0 that new ints are copied from.
The hand-written reader gives 0 in both. The loader still reports
success (it stops at the next section tag it cannot read), but Steam's
game then faults while starting such a scenario, in 0x004dadf0, without
the sections after PRTO; with or without overrides, so before it uses
the list. With less than 4 bytes left it resets the list. The
constructor copies an uninitialised byte of its frame into each vector's
allocator byte (0 in the benchmark).

### Terrains

0xf0 bytes, in the order of the tiles' terrain types: desert, plains,
grassland, tundra, flood plain, hills, mountains, forest, jungle, marsh,
volcano, coast, sea, ocean. *File* is the field's offset in the file's
record from its length on; the bits' bytes move the fields after them.

| Field | Offset | Type | File | Default | What |
|---|---|---|---|---|---|
| `resource_bits_borrowed` | 0x00 | uint32 | | | 0 while `resource_bits` are the terrain's own, which it frees; `set_resource_count(n, false)` sets 1 and no bits |
| `unread` | 0x04 | uint32 | length | | |
| `resource_bits` | 0x08 | uint8* | 0x08 | | a bit per GOOD record that can appear: `(count + 7) >> 3` bytes (`sar`), read if the count is not 0 and that many bytes are left. Desert 14 08 00 01: saltpeter, oil, incense, oasis |
| `resource_count` | 0x60 | int32 | 0x04 | | 26; reading it frees the bits (if owned) and makes zeroed new ones for a count other than 0. The reader keeps it in its stream's argument slot |
| `name`, `civilopedia_entry` | 0x0c, 0x2c | char[32] | | | "Desert", "TERR_Desert"; read together |
| `irrigation_bonus`, `mining_bonus`, `road_bonus` | 0x4c to 0x54 | int32 | | | a run of 5 to `movement_cost`; hills' mining 2 |
| `defence_bonus` | 0x58 | int32 | | | percent: hills 50, mountains 100, volcano 80; the constructor's clamp allows -100 to 1000 |
| `movement_cost` | 0x5c | int32 | | | hills 2, mountains 3, which the tile's movement cost (0x005eb4b0 / 0x005dbf60) returns for a tile without a landmark |
| `food`, `shields`, `commerce` | 0x64 to 0x6c | int32 | | | read as 12 bytes: grassland's food 2, forest's shields 2, coast's commerce 2 |
| `worker_job`, `pollution_effect` | 0x70, 0x74 | int32 | | | a run of two: plains 5 and 0, forest 6 and 14, marsh 7 and 11, others -1 **[guess: *workerJob* (TFRM) and *pollutionEffect* (TERR)]** |
| `allow_cities` to `allow_radar_towers` | 0x78 to 0x7f | uint8 ×8 | | | a run: cities, colonies, impassable, impassable by wheeled, airfields, forts, outposts, radar towers. The constructor gives 1 but 0 for the two impassabilities |
| `unknown_80` | 0x80 | int32 | | 0 | 3 everywhere; the constructor gives 3 |
| `landmark_enabled` | 0x84 | uint8 | | | 3 bytes of padding |
| `landmark_food` to `landmark_defence_bonus` | 0x88 to 0xa4 | int32 ×8 | | | a run: food, shields, commerce, irrigation, mining, road, movement cost, defence; the constructor leaves them |
| `landmark_name`, `landmark_civilopedia_entry` | 0xa8, 0xc8 | char[32] | | | "LM Desert", "TERR_Desert" |
| (none) | | int32 | | | a dword that the reader reads into its stream's argument slot and drops; the writer writes `landmark_mining_bonus` |
| `flags` | 0xe8 | uint32 | | | read only after that dword. Bit 0 impassable, 1 impassable by wheeled, 2 causes disease (0x005f8560, which the city's disease 0x004bb590 / 0x004b45a0 counts), 3 cured by a building of flag 8 **[guess: an aqueduct]** (0x005f85c0); the higher bits are what the editor left, 0xcccccccX in conquests.biq. The default sets bits 0 and 1 from the impassabilities and clears 2 and 3; the constructor clears the low 4 and leaves the rest |
| `disease_strength` | 0xec | int32 | | 50 | 50 everywhere |

### Resources

0x5c bytes, `new(count * 0x5c)`.

| Field | Offset | Type | What |
|---|---|---|---|
| `unread` | 0x00 | uint32 | |
| `name` | 0x04 | char[24] | "Horses"; the constructor gives "Good Name" (0x0074cb68 / 0x0072fb2c) with `strncpy` of 23 and a NUL |
| `civilopedia_entry` | 0x1c | char[32] | "GOOD_Horses" |
| `type` | 0x3c | int32 | 0 bonus, 1 luxury, 2 strategic (a run of 5 to `required_tech`) |
| `appearance_ratio`, `disappearance_probability`, `icon` | 0x40 to 0x48 | int32 | Horses 160, Iron's 800, 0 to 25 |
| `required_tech` | 0x4c | int32 | TECH index or -1: Horses 4; the constructor gives -1 |
| `food`, `shields`, `commerce` | 0x50 to 0x58 | int32 | read as 12 bytes: Whales 1, 1, 2; Gems' commerce 4 |

### Hand-written

`civ3/game/biq/` hand-writes the records' readers, constructors, resets,
destructors and the methods the readers call, the three resizes, and the
PRTO and TERR sections' readers, at `readable`, but for `has_ability`, which
is `native` for the units' queries (`docs/re/units.md`, "The queries"):
its callers merge the rest of eax, the record's address, which it leaves 0
or 1 as a bool. They call the vector's
methods, which stay recompiled, as the original does. GOOD's section is
the loader's, and the writers are the scenario writer's ("Loading and
writing"). The records' writes are hand-written too, `native`
(`resource::write`, `unit_type::write`, `terrain::write`, "Loading and
writing"). The tester stubs the C runtime's array iterators,
which call the copies of the constructors and destructors that the code
passes by their game entries, and the error message
(`tools/recomp/tests/README.md`); the copies of `default_landmark` hold its
switch's table of indexes, so that its tests and those of TERR's reader run
it.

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
0x00594864 to 0x005948f6), which is hand-written ("Loading and writing"), as
are the section writers (with the writer, which writes BLDG and CTZN
itself). The records' writes are hand-written too, `native` ("Loading
and writing").

| Function | Steam | GOG | Convention |
|---|---|---|---|
| BLDG: init*, read(file)*, write(file)* | 0x005ef170, 0x005ef790, 0x005ef330 | 0x005df920, 0x005dff40, 0x005dfae0 | `ret`, `ret 4`, `ret 4` |
| BLDG: resize(count)*, section reader(file)* | 0x005a91e0, 0x005a2820 | 0x0059b6a0, 0x00594ff0 | `ret 4` |
| TECH: init*, read*, write*, resize*, section writer* | 0x005f7c30, 0x005f7e00, 0x005f7c90, 0x005a9f00, 0x005a5340 | 0x005e83e0, 0x005e85b0, 0x005e8440, 0x0059c2c0, 0x00597ac0 | |
| CTZN: constructor*, read*, write*, resize* | 0x005efd90, 0x005eff20, 0x005efe00, 0x005a93a0 | 0x005e0540, 0x005e06d0, 0x005e05b0, 0x0059b820 | |
| GOVT: constructor*, destructor*, deleting destructor (vtable slot 0, `ret 4`) | 0x005f3280, 0x004039a0, 0x00403930 | 0x005e3a20, 0x004034d0, 0x00403460 | |
| GOVT: set_relations(count, allocate)* (`ret 8`), read*, write*, resize*, section reader* | 0x005f31e0, 0x005f36e0, 0x005f3380, 0x005a9a70, 0x005a3310 | 0x005e3980, 0x005e3e80, 0x005e3b20, 0x0059be40, 0x00595ae0 | |
| RACE: base constructor*, constructor*, destructor* | 0x005f5420, 0x005aa320, 0x005a9040 | 0x005e5bc0, 0x0059c660, 0x0059b500 | |
| RACE: set_city_names, set_military_leaders, set_scientific_leaders (count, allocate)* (`ret 8`) | 0x005f5610, 0x005f5670, 0x005f56d0 | 0x005e5db0, 0x005e5e10, 0x005e5e70 | |
| RACE: read*, assign(src)* (returns `this`), write*, resize*, section reader*, section writer* | 0x005f5b60, 0x005f6160, 0x005f5740, 0x005a9d90, 0x005a3a10, 0x005a5240 | 0x005e6300, 0x005e6900, 0x005e5ee0, 0x0059c150, 0x005961f0, 0x005979d0 | |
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
| `characteristics` | 0x0f0 | uint32 | Barracks 2, Secret Police HQ 8: bit 2 a great wonder, bit 3 a small wonder, as the players' wonder queries take them (`docs/re/players.md`, "Techs, wonders and sight"); bit 1 **[guess: militaristic]** |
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
| `flags` | 0x68 | uint32 | Espionage 0x20000. What the diplomacy reads (`docs/re/diplomacy.md`): 0x100 a mutual protection pact, 0x200 a right of passage, 0x400 a military alliance, 0x800 a trade embargo, 0x8000 the maps' trade and 0x10000 the communications' trade, each allowed where either player knows a tech of the flag (`player_knows_tech_with_flags`) |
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
| 0x20 | | 0x005446f0 / 0x0053a0b0 | `effective_aggression()`: `aggression` less the scenario's DIFF count / 6, plus the game's dword at 0x2c / 2, then for the game's dword at 0x4e8 of 0 to 4 -2, one less, as is, one more or 2, clamped to -2 to 2: for the game's difficulty and AI aggression setting **[guess]** |

### Testing

The overrides suite reads the records from files of the stdio world
(`tools/recomp/tests/biq.py`): a record whole, cut at or inside a field,
longer than its fields or past the file's end, of each format, with lists
that fit or not, and the sections with counts around the arrays' and
RACE's 32. The tester's array iterators call the copies of the records'
constructors and destructors that the resizes and RACE's section reader
pass by their game entries.

## The other sections

The records of CULT, DIFF, ERAS, ESPN, EXPR, LEAD, TFRM and WSIZ, of the
map's CITY, CLNY, SLOC and UNIT, and the GAME and RULE sections' objects,
as `civ3/include/civ3/game/biq/` declares them. The fields are read from
their readers, constructors and the fix-ups of older files, in both
releases, and checked in the benchmark save's rules (identical in both
releases but for heap pointers). conquests.biq has no map and no players:
the CITY, CLNY, SLOC, UNIT and LEAD fields were checked in the scenarios
of `Conquests/Scenarios/` instead, whose records the readers' order parses
to their lengths (`9 MP WWII in the Pacific.biq` has all of them).
Names from the community's BIQ documents and the C3X header, whose order
the readers confirm, are **[community]**: what such a field does in the
game is not traced.

The hand-written functions are in `civ3/game/biq/`. Each section's reader
reads `tag, count` (a section the loader reads itself the same way), the
resize function frees the array and allocates `count` records, storing the
count as given even when it is not positive or the allocation fails, and
each record's reader keeps what is left of the length (the *Left* of the
table above, or the argument slot of its file for the map's records and
GAME's) as it reads a field only while that holds it. Fields come in
groups, which the original's checks leave at the first that does not fit
(`civ3/include/civ3/game/biq/reader.h`); the end seeks past what is left,
which stays in the record. A file that ends early leaves the rest of the
length to the seek. The fix-ups of older files write records by their
index, without checking the count.

| What | Steam | GOG | Hand-written |
|---|---|---|---|
| CULT reader, find_lowest_culture_ratio, write | 0x005f09c0, 0x005a7000, 0x005f08b0 | 0x005e1180, 0x00599550, 0x005e1070 | yes |
| DIFF reader, section reader, write | 0x005f0ca0, 0x005a2af0, 0x005f0ad0 | 0x005e1460, 0x005952c0, 0x005e1290 | yes |
| ERAS reader, clear_researchers, write | 0x005f0fd0, 0x005f0ec0, 0x005f0ee0 | 0x005e1790, 0x005e1680, 0x005e16a0 | yes |
| ESPN reader, section reader, write | 0x005f1190, 0x005a3120, 0x005f10a0 | 0x005e1950, 0x005958f0, 0x005e1860 | yes |
| EXPR reader, write | 0x005f1310, 0x005f1260 | 0x005e1ad0, 0x005e1a20 | yes |
| TFRM constructor, reader, section reader, write | 0x005f7fe0, 0x005f8140, 0x005a41b0, 0x005f8050 | 0x005e8790, 0x005e88f0, 0x00596990, 0x005e8800 | yes |
| WSIZ reader, section reader, write | 0x00607130, 0x005a4800, 0x00607010 | 0x005f7390, 0x00596fd0, 0x005f7270 | yes |
| resize: CULT, DIFF, ERAS, ESPN, EXPR, TFRM, WSIZ | the table above | | yes |
| LEAD constructor, reset `(human)`, destructor, reader, section reader, write | 0x005a9bc0, 0x005f3c60, 0x00403a50, 0x005f3cf0, 0x005a33b0, 0x005f4010 | 0x0059bf90, 0x005e4400, 0x00403570, 0x005e4490, 0x00595b80, 0x005e47b0 | yes |
| LEAD set_start_tech_count, set_start_unit_count `(n)` | 0x005f4240, 0x005f4320 | 0x005e49e0, 0x005e4ac0 | yes |
| CITY constructor, reset, destructor, set_building_count `(n)`, reader, write | 0x005a9380, 0x005f0040, 0x00403a30, 0x005f04b0, 0x005f00c0, 0x005f0300 | 0x0059b800, 0x005e07f0, 0x00403560, 0x005e0c60, 0x005e0870, 0x005e0ab0 | yes |
| CLNY constructor, reset, reader, write | 0x005a9540, 0x005f0540, 0x005f0560, 0x005f0620 | 0x0059b980, 0x005e0cf0, 0x005e0d10, 0x005e0dd0 | yes |
| SLOC constructor, reset, reader, write | 0x005a9070, 0x005f7ac0, 0x005f7ae0, 0x005f7b80 | 0x0059b530, 0x005e8270, 0x005e8290, 0x005e8330 | yes |
| UNIT constructor, reset, reader, section reader, write | 0x005aa240, 0x005fa590, 0x005fa5f0, 0x005a4610, 0x005fa750 | 0x0059c580, 0x005ead40, 0x005eada0, 0x00596de0, 0x005eaf00 | yes |
| resize: CITY, CLNY, LEAD, SLOC, UNIT | the table above | | yes (below) |
| the records' destructor with nothing to free | 0x00403a40 | 0x005f9920 | no: an empty function |
| GAME constructor, reset, destructor, set_playable_civ_count `(n)`, reader `(file, float version)`, write | 0x005f1b70, 0x005f1c60, 0x004d1100, 0x005f2e70, 0x005f1f40, 0x005f27f0 | 0x005e2360, 0x005e2450, 0x004c94b0, 0x005e3610, 0x005e26e0, 0x005e2f90 | yes |
| RULE reset, destructor, scalar deleting destructor (its vtable's one slot), reader, section reader, write | 0x005f6870, 0x004d1050, 0x004d10a0, 0x005f7130, 0x005a3bc0, 0x005f6b70 | 0x005e7020, 0x004c9400, 0x004c9450, 0x005e78e0, 0x005963a0, 0x005e7320 | yes |

All are thiscall; the readers pop their file (`ret 4`), GAME's its version
too (`ret 8`). The record functions of a section are the same code in both
releases but for scheduling: GOG's compiler folds Steam's `_ftol` of the
CULT constructor's ratio to 100, calls the GAME reset's clamp once for
equal values and copies "Unknown" a byte at a time, and the readers'
version tests differ for a NaN only, as the loader's do (below).

The resize functions of CITY, CLNY, LEAD, SLOC and UNIT are PRTO's code
("The resizes" above): their arrays are new[] of objects with destructors,
which the C runtime's iterators construct and destroy, with the count
before the records; CLNY's, SLOC's and UNIT's destructor is the empty
function. Their exception handlers are 0x0067f61b, 0x0067f65b, 0x0067f6db,
0x0067f79b and 0x0067f81b / 0x006612ab, 0x006612eb, 0x0066136b, 0x0066142b
and 0x006614ab. The tester's array iterators call the copies of the
records' constructors and destructors that they pass by their game
entries, in their own tests and their section readers'.

A count the loader does not expect (EXPR 4, ERAS 4, ESPN 9, WSIZ 5, more
than 13 TFRM) only shows an error: `text_param_int(0, expected)`
(0x0063e350 / 0x0061c570), `text_param_string(0, load_path, -1, -1)`
(0x0063e390 / 0x0061c5a0) and the error box of its key, "BIC_ERROR_<tag>"
(0x005dcab0 / 0x005cdac0), all cdecl; the file's count is used, but TFRM's
array is always resized to 13 and a larger count is not resized at all,
and read past the array.

### GAME

The GAME section's object, the scenario's at 0xbc8, 0x3100 bytes to the
RACE array: no vtable. Its record is as in the file but for `search_path`,
and the reader reads `gold_for_capture`, the flags at 0x1a70 to 0x1a72,
`unknown_1b90` and `eruption_period` out of order. A version up to 11.19
ends the record after `search_folders` with one dword for `map_visible`
(its truth) and clears `unknown_1a72`; for later ones a record that ends
before them clears `unknown_1a72` and sets `eruption_period` to 5000 (as
the older format does). The loader reads the section's count but one
record, resets the object first, passes the version as a float, and for a
version before 12.08 sets 0x40000 in `rules`. `set_playable_civ_count`
frees both arrays and allocates the count's, the civilizations -1 and the
alliances 0. Reset sets what the table gives; the constructor clears the
arrays and `unknown_b0` and resets.

| Field | Offset | Type | Reset | Bench | What |
|---|---|---|---|---|---|
| `use_default_rules` | 0x0000 | int32 | 1 | 1 | **[community]** |
| `default_victory_conditions` | 0x0004 | int32 | 1 | 1 | **[community]** |
| `playable_civs` | 0x0008 | int32* | | 1 to 31 | RACE indices, `new int[playable_civ_count]` |
| `civ_alliances` | 0x000c | int32* | | 0 ×31 | the alliance of each, read only after 11.19 **[community]** |
| `playable_civ_count` | 0x0010 | int32 | 0 | 31 | |
| `rules` | 0x0014 | uint32 | 0 | 0x40000 | bits **[community: victory conditions and rules]** |
| `place_captured_units`, `auto_place_kings`, `auto_place_victory_locations` | 0x0018 to 0x0020 | int32 | 1 | 1 | **[community]** |
| `debug_mode`, `use_time_limit`, `base_time_unit` | 0x0024 to 0x002c | int32 | 0 | 0 | **[community]** |
| `start_month`, `start_week`, `start_year` | 0x0030 to 0x0038 | int32 | 1, 1, -4000 | same | clamped to 1..12, 1..52, ±10000 (0 becomes 1) |
| `minute_time_limit`, `turn_limit` | 0x003c, 0x0040 | int32 | 0, 540 | same | |
| `turns_per_timescale_part` | 0x0044 | int32[7] | 25, 25, 40, 50, 100, 100, 100 | same | |
| `time_units_per_turn` | 0x0060 | int32[7] | 50, 40, 25, 20, 10, 5, 2 | same | |
| `victory_point_limit` to `capture_special_unit_vp` | 0x007c to 0x00a8 | int32 ×12 | 50000, 1, 20000, 100000, 66, 66, 10, 10, 5, 100, 25, 1000 | the same but `defeating_unit_vp` 5 | victory point limit, cities to eliminate, one city's and all cities' culture to win, domination's terrain and population percentages, and the points of a wonder, a unit defeated, an advance, a city conquered, a victory location and a special unit captured **[community]** |
| `gold_for_capture` | 0x00ac | int32 | 0 | 0 | **[community]** |
| `unknown_b0` | 0x00b0 | int32 | (constructor 0) | 0 | read after `capture_special_unit_vp`; 1 makes the resolver (`scenario_resolve`, 0x005a5e30) search "Fantasy" too **[guess: a fantasy scenario]** |
| `search_folders` | 0x00b4 | char[0x1450] | "" | "" | the scenario's folders, separated by `;`, which the resolver searches in the scenario folder's parent |
| `alliance_names` | 0x1504 | char[5][256] | zeroed | "" | |
| `alliance_wars` | 0x1a04 | int32[5][5] | zeroed | 0 | 1 where two alliances are at war **[community]** |
| `alliance_victory_type` | 0x1a68 | int32 | 0 | 0 | **[community]** |
| `respawn_flag_units` | 0x1a6c | int32 | 1 | 1 | **[community]** |
| `capture_any_flag`, `map_visible` | 0x1a70, 0x1a71 | uint8 | 0 | 0 | **[community]** |
| `unknown_1a72` | 0x1a72 | uint8 | 0 | 0 | read after `unknown_b0`; read by some twenty functions (0x00407e80, 0x0041a5d0, 0x004f9fb0, 0x00558700, ...) and set by 0x005afa50 |
| `plague_name` | 0x1a73 | char[260] | "Black Death" | "Plague" | |
| `permit_plagues` | 0x1b77 | uint8 | 0 | 0 | **[community]** |
| `plague_earliest_start` to `plague_max_occurrences` | 0x1b78 to 0x1b8c | int32 ×6 | 0, 0, 0, 0, 1, 1 | -700, 5, 100, 80, 1000, 3 | earliest start, variation, duration, strength, grace period and most occurrences **[community]**, which 0x004fe5c0 reads |
| `unknown_1b90` | 0x1b90 | int32 | -1 | -1 | read with `eruption_period` |
| `unknown_1b94` | 0x1b94 | int32 | 0 | 0 | a campaign's: 1 in Conquests! 1 and 3 (Mesopotamia, Fall of Rome); the end of a game adds the screen player's win to the campaigns' record where it is not 0, and the entry keeps it (`docs/re/exe-os.md`, 3.9) |
| `unknown_name` | 0x1b98 | char[260] | "Unknown" | "conquests" | the scenario's name: the load sequence sets it to its file's name, without the folder and the extension, for all but a saved game's |
| `retain_culture` | 0x1c9c | uint8 | 0 | 0 | **[community]** |
| `eruption_period` | 0x1ca0 | int32 | 5000 | 5000 | **[community]** |
| `search_path` | 0x1ca4 | char[0x1450] | | "" | not in the file: the resolver's fantasy folder, which it clears and sets to `Fantasy` for a fantasy scenario |
| `mp_base_time`, `mp_city_time`, `mp_unit_time` | 0x30f4 to 0x30fc | int32 | 24, 3, 1 | same | **[community]** |

### RULE

The RULE section's object, the scenario's at 0x3cdc, 0x138 bytes to the
SLOC array: a class whose vtable (0x0068775c / 0x0066a650) has one slot,
the scalar deleting destructor. The scenario's base constructor stores
the vtable, clears the arrays and resets it; its destructor frees the
arrays. The reader keeps what is left at 0x04; it reads
`spaceship_part_count` before the parts (clamped to 0..100 before they are
allocated) and `culture_level_count` before the names, each array freed and
allocated again from its count. The section's reader resets the object and
reads the one record, then for a version before 2.09 sets the future tech
cost (400), the research turns (40 and 4), the golden age (20) and the
border factor (10), and before 12.05 the upgrade cost (4). Reset clamps
most fields to ranges (`civ3/game/biq/game_rules.cpp`) and leaves
`unknown_90`, `unknown_94` and `unknown_cc`. The fields' order is
`General`'s of the C3X header, the names **[community]**.

| Field | Offset | Type | Reset | Bench |
|---|---|---|---|---|
| `vtable`, `unread` | 0x000, 0x004 | | | |
| `city_level_names` | 0x008 | char[3][32] | "" | Town, City, Metropolis |
| `spaceship_parts` | 0x068 | int32* | 0 | ten 1s |
| `advanced_barbarian`, `basic_barbarian`, `barbarian_sea_unit` | 0x06c to 0x074 | int32 | -1 | 11, 6, 29 |
| `cities_per_army`, `hurry_turn_penalty`, `draft_turn_penalty`, `shield_cost_in_gold`, `fortress_defence_bonus`, `citizens_per_happy_face` | 0x078 to 0x08c | int32 | 1, 0, 0, 1, 0, 1 | 4, 20, 20, 4, 50, 1 |
| `unknown_90`, `unknown_94` | 0x090, 0x094 | int32 | | 50, 2 |
| `forest_shields`, `shield_value_in_gold`, `citizen_value_in_shields`, `default_difficulty` | 0x098 to 0x0a4 | int32 | 0, 1, 1, 0 | 10, 4, 20, 2 |
| `battle_created_unit`, `build_army_unit` | 0x0a8, 0x0ac | int32 | -1 | 47, 48 |
| `building_defence_bonus`, `citizen_defence_bonus` | 0x0b0, 0x0b4 | int32 | 0 | 16, 16 |
| `default_money_resource` | 0x0b8 | int32 | -1 | -1 |
| `air_intercept_chance`, `stealth_intercept_chance` | 0x0bc, 0x0c0 | int32 | 0 | 50, 5 |
| `spaceship_part_count` | 0x0c4 | int32 | 0 | 10 |
| `starting_treasury` | 0x0c8 | int32 | 0 | 10 |
| `unknown_cc` | 0x0cc | int32 | | 16 |
| `food_per_citizen`, `river_defence_bonus`, `riot_chance` | 0x0d0 to 0x0d8 | int32 | 1, 0, 0 | 2, 25, 20 |
| `scout_unit`, `captured_unit` | 0x0dc, 0x0e0 | int32 | -1 | 2, 1 |
| `road_movement_rate` | 0x0e4 | int32 | 1 | 3 |
| `start_unit_1`, `start_unit_2` | 0x0e8, 0x0ec | int32 | -1 | 0, 1 |
| `love_king_min_population` | 0x0f0 | int32 | 0 | 6 |
| `city_level_defence_bonus` | 0x0f4 | int32[3] | 0 | 0, 50, 100 |
| `city_level_max_size` | 0x100 | int32[3] | 0 | 6, 12, 1000 |
| `fortification_defence_bonus` | 0x10c | int32 | 0 | 25 |
| `culture_level_names` | 0x110 | char(*)[64] | 0 | Fledgling, Weak, Fragile, Solid, Strong, Glorious |
| `border_expansion_multiplier` | 0x114 | int32 | 1 | 1000 |
| `culture_level_count` | 0x118 | int32 | 0 | 6 |
| `border_factor`, `future_tech_cost`, `golden_age_turns` | 0x11c to 0x124 | int32 | 1, 0, 0 | 10, 400, 20 |
| `max_research_turns`, `min_research_turns` | 0x128, 0x12c | int32 | 1 | 50, 4 |
| `flag_unit`, `upgrade_cost` | 0x130, 0x134 | int32 | -1, 1 | 76, 3 |

### The sections' records

The records' fields, in the file's order but where noted, with what their
constructors (in the resize functions) or resets set, and the benchmark's
records. *Groups* are the reader's: a group stops at its first field that
does not fit.

- **CULT** (0x5c): `unread` 0x00; `name` char[64] 0x04; `propaganda_chance`
  0x44, `ratio_percent` 0x48, `ratio_denominator` 0x4c, `ratio_numerator`
  0x50, `initial_resistance_chance` 0x54, `continued_resistance_chance`
  0x58 (int32, one group) **[community but for the ratio]**. The
  constructor makes a ratio of 1:1 at 100 percent; in the files
  `ratio_percent` is the ratio's percentage (300 for 3:1, 33 for 1:3). The
  benchmark's: "in awe of" to "disdainful of", 300 to 33 percent.
- **DIFF** (0x7c): `unread`; `name` char[64]; then one group of int32:
  `content_citizens` 0x44, `max_government_transition` 0x48,
  `ai_defensive_start_units` 0x4c, `ai_offensive_start_units` 0x50,
  `extra_start_unit_1` 0x54, `extra_start_unit_2` 0x58,
  `additional_free_support` 0x5c, `bonus_per_city` 0x60,
  `barbarian_attack_bonus` 0x64, `cost_factor` 0x68 (1 from the
  constructor), `optimal_cities_percent` 0x6c, `ai_trade_rate` 0x70,
  `corruption_percent` 0x74 (100 each), `quelled_citizens` 0x78 (1)
  **[community]**. The benchmark's: Chieftain to Sid, content citizens 4 to
  1, cost factors 20 to 4. Before 2.06, 2.07 and 3.06 the section's reader
  sets these for records 0 to 4 and 6 (a game of six levels in
  Conquests' eight, Demigod's left alone): the transition, start units,
  support and city bonus (clamped to 0..100), barbarian bonus and cost
  factor; the optimal cities; the AI's trade rate.
- **ERAS** (0x10c): `unread`; `name` char[64] 0x04; `civilopedia_entry`
  char[32] 0x44; `researcher_names` char[5][32] 0x64; then one group:
  `researcher_name_count` 0x104 and `unknown_108` (1 from the constructor
  and in conquests.biq). The constructor's clear_researchers clears the
  count and each name's first byte. The benchmark's: Ancient Times to
  Modern Times, 3, 3, 3 and 5 researcher names.
- **ESPN** (0xec): `unread`; `description` char[128] 0x04, the prompt;
  `name` char[64] 0x84; `civilopedia_entry` char[32] 0xc4; then
  `performed_by` 0xe4 (1 for the embassy, 3 for investigating a city and
  stealing a tech, 2 for the rest) **[guess: diplomats 1, spies 2]** and
  `base_cost` 0xe8 (`docs/re/espionage.md`). Before 2.10 the section's reader sets the nine
  missions' costs, the benchmark's.
- **EXPR** (0x2c): `unread`; `name` char[32]; `base_hit_points` 0x24 (1
  from the constructor) and `retreat_bonus` 0x28: Conscript 2/34 to Elite
  5/66.
- **TFRM** (0x74): `unread`; `name` and `civilopedia_entry` char[32] (one
  group); `turns` 0x44 (1) and `required_tech` 0x48 (-1, one group);
  `required_resources` int32[2] 0x4c (-1, one field); `order` char[32] 0x54.
  Before 11.15, a file of ten jobs gets the airfield, the radar tower and
  the outpost at 9 to 11, their names and orders from the text labels
  (`TextBuffer::check_ptr` 0x0062b460 / 0x0060f6a0 of the table at
  0x00cd0504 / 0x00cadc0c, at byte offsets 0xc38 to 0xc4c in Steam's and
  0xc34 to 0xc48 in GOG's: the releases' tables differ by an entry).
- **WSIZ** (0x54): `unread`; `optimal_cities` 0x04 (16) and `tech_rate`
  0x08 (1000), one group; `unknown_0c` 24 bytes (one field, which the
  constructor leaves; 0 in the files seen); `name` char[32] 0x24; then
  `height` 0x44 (100), `civ_distance` 0x48 (1), `civ_count` 0x4c (8) and
  `width` 0x50 (100): Tiny 60 by 60 for 4 to Huge 160 by 160 for 16.
- **LEAD** (0x6c): `unread`; `custom_civ_data` 0x04 and `human` 0x08 (one
  group); `name` char[40] 0x0c, one field, which reset clears **[community:
  a name of 32 and two dwords]**; `start_unit_count` 0x54 and
  `start_units` 0x34, pairs of `count` (1) and `unit_type` (-1); `gender`
  0x38 and `start_tech_count` 0x50 (one group) and `start_techs` 0x3c (-1
  each); then one group: `difficulty` 0x40 (-2), `initial_era` 0x44,
  `start_cash` 0x48, `government` 0x4c (-1), `civ` 0x58 (-3), `color` 0x5c
  and `skip_first_turn` 0x60, cleared if the group stops early;
  `unknown_64` 0x64 (1 from reset, cleared before the reader reads it: a
  record without it, or 0 in it, has difficulty 6 turned into -2); and
  `start_embassies` 0x68, a byte, cleared if missing. The arrays are
  reallocated as the setters do. WWII's: era 3, cash 600 to 1000.
- **CITY** (0x48): `has_walls` 0x00 and `has_palace` 0x01 (bytes, one
  group); `name` char[24] 0x02; `owner_type` 0x1c (2 from reset) and
  `building_count` 0x28 (one group, the buildings reallocated, -1 each);
  `buildings` 0x20; `culture` 0x24, `owner` 0x2c and `size` 0x30 (1, one
  group); `x`, `y` 0x34 (-1, one field); then `city_level` 0x3c **[community]**,
  `border_level` 0x40 (1) and `use_auto_name` 0x44 (one group). WWII's
  first: Lanchow, walls, culture 100, size 9 at (7, 25).
- **CLNY** (0x14): `owner_type` (2) and `owner`, one group; `x`, `y` (-1);
  `improvement` 0x10 **[guess: colony, airfield, radar tower or outpost]**.
- **SLOC** (0x10): `owner_type` (0) and `owner`, one group; `x`, `y` (-1).
- **UNIT** (0x7c): `name` char[32]; then one group: `owner_type` 0x20 (1),
  `experience` 0x24 (an EXPR index, 1), `owner` 0x28 (75 from reset, 1 to
  5 in WWII's 455 units), `unit_type` 0x2c, `ai_strategy` 0x30 (-1); `x`,
  `y` 0x34 (-1); `custom_name` char[57] 0x3c; `use_civ_king` 0x78
  **[community]**. Before 11.07 the section's reader moves each unit's name
  to its custom name.

Owner types: the resets give CITY and CLNY 2, SLOC 0 and UNIT 1, and all
of WWII's are 2 **[community: 0 none, 1 barbarians, 2 a civilization, 3 a
player]**.

### FLAV

The pointer at 0x3e2c is to a heap object of 0x1c bytes
(`civ3/include/civ3/game/biq/flavor.h`), a class with a vtable (0x006899f0 /
0x0066c900, its scalar deleting destructor), whose `std::vector` holds one
group of flavours, 0x118 bytes each:

| Field | Offset | Type | What |
|---|---|---|---|
| `vtable` | 0x00 | uint32 | |
| `version` | 0x04 | int32 | the group's, 1: the reader throws on another |
| `count` | 0x08 | int32 | the flavours, 7 from the reset |
| `flavors` | 0x0c | `std::vector<Flavor>` | the allocator's byte, then first, last and end |

| A flavour's field | Offset | Type | What |
|---|---|---|---|
| `version` | 0x000 | int32 | 1: the reader throws on another |
| `name` | 0x004 | char[256] | |
| `relation_count` | 0x104 | int32 | the group's count from the reset |
| `relations` | 0x108 | `std::vector<int>` | one per flavour: the reset's 100 for itself, 50 for the others |

| Function | Steam | GOG |
|---|---|---|
| the scenario's new object (its reset calls it): the old one deleted through its vtable, a new one constructed | 0x005a32a0 | 0x00595a70 |
| constructor, scalar deleting destructor, destructor | 0x005372d0, 0x00537330, 0x00537350 | 0x0052ce40, 0x0052cea0, 0x0052cec0 |
| reset: version 1, count 7, seven flavours of 100 and 50, named from the text (when it is loaded) | 0x00537420 | 0x0052cf90 |
| reader `(file)`, and a flavour's `(file)` | 0x00537750, 0x00537150 | 0x0052d2c0, 0x0052ccc0 |
| write `(file)` (`flavors_write`) | 0x005379c0 | 0x0052d530 |
| the affinity of two sets of flavours `(bits, bits)`, which `compare_races` asks of RACE's `flavours` (`docs/re/players.md`): the mean of the relations between them, 100 where one is 100 or more, 50 for none | 0x00537c00 | 0x0052d770 |
| `std::vector<Flavor>`'s `insert(where, n, &value)` (`flavor_vector_insert`), `erase(first, last)` (`flavor_vector_erase`) | 0x00537da0, 0x00538180 | 0x0052d900, 0x0052dcc0 |
| a flavour's destructor (frees its relations), copy into new memory, assignment | 0x00537720, 0x00538240, 0x00538320 | 0x0052d290, 0x0052ddb0, 0x0052de90 |

The reset, the reader and the write each make the vector as many flavours
as the count: a default flavour on the stack (version 1, no name, 7
relations of 0; the write's relations by `int_vector_resize`, 0x00583600 /
0x00576770), then `insert` at the end of copies of it where the vector
holds fewer, or `erase` of those past the count where it holds more, then
the default's relations freed (`operator delete`). Nothing else sets the
count: the object's other users (the affinity, the scenario's writer) only
read it, so by a write the vector holds as many as the count, and the
write's `insert` and `erase` never run in the game. The default's block of
7 ints is allocated and freed on every write, and the hand-written write
keeps it, as the heap's later blocks depend on it (`docs/re/heap.md`).

The reader resets the object, reads the group's version (and throws on one
other than 1) and count, makes the vector as many, and reads each flavour:
its relations made the group's count first, then the flavour's reader,
which resets it (version 1, no name, 7 relations), reads its version
(throws on one other than 1), name and count, makes the relations as many
and reads them, an int at a time. The benchmark has one group of seven
flavours. The reset and the readers stay recompiled: they are the only
code of the scenario's readers that throws (`docs/ARCHITECTURE.md`,
"Exceptions"), and the reset's names come from the text.

The write (`civ3/game/biq/flavor.cpp`, `native`), after the writer's FLAV
tag: the group's version and count, the vector made as many, then each
flavour's version, name and `relation_count`, and `relation_count` ints
from its relations' start, whatever the vector holds (as PRTO's lists),
each `fwrite(x, size, 1)`. A record the reader made writes what it read,
with no record's length: not the shape of the other records' writes.

## The file

A `.biq` file is PKWARE DCL imploded (`conquests.biq` is). The load sequence
(0x005a8660 / 0x0059ab50) explodes it to a temporary file
(0x00607470 / 0x005f76c0), which the loader reads with `fread`. After the
magic, a file is sections, in any order (the loader dispatches on the tag):
`tag, int32 count`, and count records of `uint32 length` and that many
bytes. A section whose bit the request mask (five words, the loader's second
argument, as `sections_loaded` has them) does not have is skipped. Before
version 4.00 a CULT section has 8 bytes more between its tag and its count,
which the loader skips whether it reads the section or not.

| File offset | Size | What |
|---|---|---|
| 0x00 | 4 | the magic: "BIC ", "BICX" or "BICQ", which the loader takes alike (else 4); `conquests.biq` has BICX, the writer writes BICQ. The scenario list reads no file's magic: its tags of the same names are the game whose folder had the file ("BIC " Civilization III's, "BICX" Play the World's, "BICQ" the current folder's, `docs/re/exe-os.md`, 3.5) |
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
bytes left after 0x04, it skips 0x08 and reads 0x0c. The reset before it (0x005a9080 /
0x0059b540) clears 0x00 and 0x08, sets the version 12.8 and empties the
description and the title (`strncpy` of "" and a NUL at their ends), and
leaves 0x04.

## Loading and writing

| Function | Steam | GOG | Convention |
|---|---|---|---|
| the load sequence `(path, uint32 mask[5])`: the loader's result, or 5 where a file of default rules has no rules | 0x005a8660 | 0x0059ab50 | thiscall, `ret 8` |
| the loader `(path, uint32 mask[5])`: 0 ok, 2 truncated, 3 too large, 4 bad magic, 6 `fopen` failed, 7 bad version | 0x005a1ab0 | 0x00594290 | thiscall, `ret 8` |
| the Adler-32 of a file `(path)`, read 0x1000 bytes at a time | 0x005a8490 | 0x0059a980 | thiscall (`this` unused), `ret 4` |
| the writer `(path, uint32 mask[3])` | 0x005a48a0 | 0x00597070 | thiscall, `ret 8` |
| VER#'s reader, writer, reset | 0x005f79d0, 0x005f78d0, 0x005a9080 | 0x005e8180, 0x005e8080, 0x0059b540 | thiscall |
| the swap of two players' places `(a, b)`: their LEAD records, and the owners of the SLOC, CITY, UNIT and CLNY records that name them | 0x005a77b0 | 0x00599cf0 | thiscall, `ret 8` |
| a mask's test and set `(word, bits)`, clear, fill (-1), the default rules' file `(by_file)`, whether the default rules are loaded | 0x005a9110, 0x005a9130, 0x005a9150, 0x005a9170, 0x005a9190, 0x005a91c0 | 0x0059b5d0, 0x0059b5f0, 0x0059b610, 0x0059b630, 0x0059b650, 0x0059b680 | thiscall |
| the "BIC " record's write, read, size | 0x005a7ec0, 0x005a7d90, 0x005a7d60 | 0x0059a3c0, 0x0059a2a0, 0x0059a270 | thiscall |
| the scenario in a saved game: load ("Scenario::loadFromFileStream"), save ("Scenario::saveToFileStream") | 0x005a7f40, 0x005a80e0 | 0x0059a440, 0x0059a5e0 | thiscall, `ret 4` |
| the removal of `bic__in_.tmp` and `bic__out.tmp`, the scenario's destructors' | 0x005a7d30 | 0x0059a240 | no arguments |
| the scenario loader `(path, flag, mask, find_folder)`: the folder set from the path (or found, `scenario_find_folder`) unless `from_saved_game`, then the load sequence | 0x005a8b60 | 0x0059b030 | thiscall, `ret 0x10` |

The load sequence, the loader, VER#'s reset and reader and the Adler-32 are
hand-written (`civ3/game/biq/scenario_file.cpp`, `native`), and so are the
section readers they call (below) but FLAV's; the swap stays recompiled, and
the mask's helpers, which only the loader, the sequence and the writer call,
are inlined in them. The writer is hand-written too, with VER#'s writer and
the section writers (`civ3/game/biq/scenario_writer.cpp`, below).

**The loader** clears `old_format`, copies the path to `load_path`
(`lstrcpynA`, 0x104), opens the file (6 where it cannot) and takes its size
from `ftell` at its end (3 from 0xfffffffe on). It reads the magic with
`fread(&x, 1, 4)` (2 where it gets fewer than 4 bytes; 4 for another magic),
then section after section: it notes `ftell`, reads the tag (the end of the
file where it gets fewer than 4 bytes, which gives 0), seeks back and
dispatches. Where the mask has the section's bit (VER# whatever the mask),
the section's reader reads it and the loader sets the bit in
`sections_loaded`; VER#, GAME, GOOD, TECH, CTZN, EXPR, ERAS, CULT, SLOC,
CLNY and CITY it reads itself, `fread(&x, 4, 1)` of the tag and the count,
the resize to the count and each record's read, the count and the array read
again before each. TECH's counts `dated_tech_count`; CTZN's sets
`default_citizen`; EXPR's and ERAS's show the error box of a count other
than 4 (`BIC_ERROR_EXPR`, `BIC_ERROR_ERAS`) and use the count; CULT's resets
the lowest culture ratio and finds it after the records; FLAV's reads the
tag and gives the stream to its object's reader. VER# resets the version
(12.8), reads its one record, sets `old_format` below 12.03 and the bit
(4, 0), and ends the load with 7 for a major outside 2 to 12 (unsigned);
GAME resets its object, reads one record with the version as a float and
below 12.08 sets 0x40000 in its `rules`, with a debug message. A section
whose reader leaves the stream where it started (one the mask does not
have, of an unknown tag, or one its reader does not read) is skipped: the
tag, CULT's 8 bytes before 4.00, the count, and each record by its length.
Each tag, count and length that `fread` reads goes to a local of its own in
the frame, so a file that ends inside one leaves what that local held
before, which the loader takes for the count or the length (the stack
audit's static candidates, `docs/re/stack-sites.md`). The loader's debug
output (the version, its errors) goes to an empty function (0x00403a40 /
0x005f9920).

**The load sequence** sets the wait cursor, clears the words of
`sections_loaded` that the mask has set, and with word 2 resizes the LEAD
records to none, sets `first_human_player` to -1 and resets GAME, with word
1 resizes SLOC, CITY, UNIT and CLNY to none. It explodes the file into a
temporary file and loads what decompress gives (the temporary file, or the
file itself where it cannot be exploded); `loaded` is whether that gave 0.
Then, after a load of 0:

- without rules (word 0 of `sections_loaded` 0): where the file is that of
  the default rules (`rules_file`, else civ3F.bix for a `rules_kind` of 2,
  else conquests.biq; `_stricmp`), 5 and the error box
  `LOAD_SCENARIO_ERROR_NO_DEFAULT_RULES`, `loaded` cleared; else, unless the
  default rules are loaded already (`loaded`, a `rules_kind` and
  `default_rules_kind` equal to it) and there is no `rules_file`, it loads
  them by itself with the mask `{-1, 0, 0, 0, 0}`, `default_rules_kind` set
  to `rules_kind` before and after, keeping the game's scenario's title and
  description (by their addresses, 0x009e6868 and 0x009e65e8 / 0x009c4068
  and 0x009c3de8), and clears `unknown_331`;
- with rules: `rules_kind` 0, or 1 where it was 0, by whether the file's
  Adler-32 is the dword in conquests.mb (0 where it cannot be read). The
  file is the exploded one: conquests.mb holds the sum of conquests.biq's
  data, 0xc7248b7a, in both releases;
- with LEAD or GAME loaded (word 2), LEAD records and a human player after
  the first, outside a network game: that player swapped one place towards
  the first at a time, and `first_human_player` 0.

It clears `rules_file`, gives the cursor back, and shows `LOAD_SCENARIO_ERROR`
for a result below 0 or above 1 but 7, or `LOAD_SCENARIO_ERROR_VERSION` for
7 (the version as `%d.%02d` in the text parameter); for 0 or 1, unless the
path is `bic__in_.tmp` (a saved game's scenario), GAME's `unknown_name` gets
the file's name without its folder and extension. Its copies of the title,
the path, the name and the description are 0x40, 0x104, 0x104 and 0x280
bytes of its frame one after the other, below the temporary file, each made
with `strcpy`: a title without a NUL in its 0x40 bytes goes on with the
scenario's bytes after it into the path's copy, which then names the
scenario, and a description without one into the temporary file's name,
which is then left behind; longer still, the copy runs over the frame's
exception registration and return address. The hand-written sequence keeps
those buffers where they are.

The loader's checks of the version are x87 compares, which Steam tests with
`test ah, 1; je` and GOG with `test ah, 5; jp`: they differ only for a NaN,
which a version cannot be. The two releases' sequences differ in their
frames, by a dword: decompress, the loader and the recursion are called 0x900
bytes below the entry esp in Steam, 0x904 in GOG.

**The writer** clears the LEAD bit (word 2, 2) of its caller's mask where
the scenario has no LEAD records (a count of 0 or less) or no
`first_human_player` (negative), opens the file with `fopen(path, "wb")` (6
where it cannot) and writes "BICQ", then VER#'s tag, a count of 1, and the
scenario's VER# record after setting its version to 12.8. Then the sections
that the mask has, in this order: BLDG, CTZN, CULT, DIFF, ERAS, ESPN, EXPR,
FLAV, GOOD, GOVT, RULE, PRTO, RACE, TECH, TFRM, TERR, WSIZ, then WCHR, WMAP,
TILE, CONT, SLOC, CITY, UNIT, CLNY, then GAME and LEAD. It flushes the file,
sets `biq_size` from `ftell` and closes it, and gives 0. It reads only the
mask's first three words. A section is its tag and its count, `fwrite(&x,
4, 1)` each, then each record by its write `(file)`, with the count and the
array read again before each record (the records' writes, below). The
writer writes BLDG to PRTO itself, as the original inlines them: FLAV is
its tag and then the FLAV object's write, which writes the rest; RULE a
count of 1 and the RULE object. The section writers (below)
write the others. The debug output (the version saved, a file it cannot
open) goes to the empty logger.

**The scenario in a saved game** is the saved game's first record, the
scenario's "BIC " record (its DataIO's block, 0x124 to 0x32f: `biq_size`,
`path` and `file`), and the BIQ data after it. The record's write sets the
block, writes the record, then has the save write the data after it, and
writes the record again, now with the data's `biq_size`; it gives the bytes
of both, or 0 where the record cannot be written. The save has the writer
write the scenario to `bic__out.tmp` with the mask `{-1, 0, -1, -1, -1}`:
the rules, GAME and LEAD, never the map's sections, and no rules where the
scenario's default rules are those it loaded last (0x005a91c0 inlined:
`loaded`, a `rules_kind` that is not 0, and `default_rules_kind` equal to
it, bytes 0x1e, 0x1c and 0x1d), which a load of the saved game takes from
the default rules' file again. It opens the file (`OPEN_EXISTING`), maps it
read-only and copies `biq_size` bytes of the view, and gives `biq_size`, or
0 where the writer fails or the file cannot be opened or mapped (an empty
one cannot).

The record's read copies the folder (`path`) into its frame, sets the block
and reads the record. The default rules' kind stays where the read gave the
record's whole size and `rules_kind` was not 0; otherwise it is 0 for the
load. `path_changed` is whether the record's folder differs from the one
before (`_stricmp`). With `from_saved_game` (0x332) set, the load copies the
data out and loads it; then, where the kind did not stay but the load left
the default rules loaded last (0x005a91c0), it stays as the load left it.
At the end `rules_kind` is that kind where both it and `rules_kind` are not
0, else 0. It gives the bytes of the record and of the load. The load makes
`bic__in_.tmp` (`CREATE_ALWAYS`), sets its end at `biq_size`
(`SetFilePointer` without a high dword, so a size with the sign bit fails),
maps it writable and copies `biq_size` bytes into the view; where that
worked it sets `unknown_331` and has the scenario loader load the file with
the mask `{-1, 0, -1, -1, -1}`, a flag of 0 and `find_folder` 0, and gives
`biq_size` where the loader gives 0, else 0. The scenario loader sets the
folder from its path only without `from_saved_game`, so the saved game's
scenario keeps the record's.

Neither function removes its file, nor does the loader: `bic__out.tmp` is
left after a save and `bic__in_.tmp` after a load (their `CreateFileA`
flags, 0x8000080, are `FILE_FLAG_SEQUENTIAL_SCAN` and
`FILE_ATTRIBUTE_NORMAL`, without `FILE_FLAG_DELETE_ON_CLOSE`), and the next
save or load writes them anew. The scenario's base constructor (0x005a1760
/ 0x00593f40) deletes both at the start, inlined, and 0x005a7d30 /
0x0059a240 deletes both (`DeleteFileA`) at the exit: the scenario's base
destructor (0x004d0f90 / 0x004c9340, whose deleting destructor is
0x004d1110 / 0x004c94c0) and its destructor (0x004d1150 / 0x004c9500, which
inlines the base's) call it, the last through the static object's `atexit`
thunk. No golden session runs it: the script's `quit` ends the process
without the `atexit` functions.

All five are hand-written (`civ3/game/biq/saved_scenario.cpp`, `native`):
the files go through the platform's (`platform/file.h`), opened, sized,
mapped and closed as the original's, but without a file mapping of their
own (`docs/re/engine.md`, "The mapped file"). The temporary files stay, in
the game's folder of the overlay. The scenario loader and the record's
size stay recompiled. The
calls go from where the originals' are, and the masks that the writer and
the loader get stay where the originals' frames have them (0x14 below the
entry in both). The code is the same in both releases but for the read's
copy of the folder, which GOG's compiler made a byte loop and Steam's
`repne scasb` and `rep movsd`. The debug output of the load and the save
(a file it cannot open, size or map) goes to the empty logger, which is not
called.

**A record's write** `(file)`, thiscall `ret 4`, has the shape that most
of the 27 between 0x005ef330 and 0x00607010 share, VER#'s among them: it
notes `ftell`, writes the record's length as 0 (`fwrite(&length, 4, 1)`),
then each field, `fwrite(field, 1, size)`, notes `ftell` again, seeks back
to the first, writes the length again and seeks to the second (`SEEK_SET`
both), whose result it returns. The length is the sum of what those
`fwrite`s gave, which it adds up in the length's own dword from the 0 on,
not the difference of the two `ftell`s: the same for a stream that takes
every byte (0x2d0 for VER#'s record), but a stream that takes fewer bytes
(one opened for reading, a full disk) gets a length of what it took. The
length's dword is the file's argument slot, which the write no longer reads
once it holds the file in a register. The fields are written one `fwrite`
each, a group of the reader's (DIFF's dwords, ERAS' counts) as as many, in
the reader's order and with the reader's sizes, so that the reader's
fields of several (CTZN's rates, GOOD's yields, TECH's prerequisites,
TFRM's resources) are one `fwrite` too. Whatever a record holds is
written, the bytes that the constructor or the init left as they were
where the file did not have them among them (WSIZ's `unknown_0c`, TECH's
`icon`).

The writes of records of variable length (BLDG's has none: it is BLDG's
fields alone) write each count as a field, then what it counts, as one
`fwrite`: GOVT's relations (`relation_count * 12` bytes), RULE's
spaceship parts (`* 4`) and culture levels' names (`* 64`), RACE's city
names (`* 24`), military and scientific leaders (`* 32`), TERR's resource
bits (`(count + 7) >> 3`, `sar`), and PRTO's lists, int by int (above).
Each array is written only where the record has both a count that is not 0
and the array (PRTO's ints whatever the vector holds). The counts against
their readers:

- Every count a write writes is one its reader reads, in the same place,
  and the reader reads the array where it has allocated it and all of it
  is left, so a record that the game read writes what it read.
- A count without its array (a null pointer: a RACE list or GOVT's
  relations that `set_*(count, false)` borrows none for, RULE's arrays
  where the allocation failed) is written without it, but its reader
  allocates for the count and reads the array from the fields that follow:
  such a file does not read back as it was written. The scenario's records
  come from their readers (RACE's through `assign`, which copies the lists
  that the read record allocated), which allocate for every count but a
  failed allocation's.
- RULE's reader clamps the spaceship parts' count to 0 to 100 before it
  allocates; the write writes the count as it is, and whatever its array
  holds of it. A count the reader made is never above 100.
- A negative count is written as it is, and its array, if any, as the
  `fwrite` of a size that wraps (GOVT's, RACE's, RULE's) or of a negative
  `sar` (TERR's), whose bytes the readers cannot read back either.
- PRTO's ints go by the list's count, not its vector's size, which its
  reader makes the count; a list whose vector holds fewer reads past it.
  Where the length so far is below 4 (a stream that took nothing), the
  count is written without its ints.

The fields that nothing set are written as the record holds them, as the
small records' are: GOVT's `unknown_18` and `unknown_1c4` (the constructor
leaves them), RULE's `unknown_90`, `unknown_94` and `unknown_cc` (reset
leaves them), PRTO's `old_orders` and `old_air_missions` (the reset leaves
them, and the section reader clears them only for a file before 10.0),
BLDG's `description` and `flavours` (the init leaves them), where the file
lacked them.

The hand-written writes (`civ3/include/civ3/game/biq/writer.h`, each
beside its record's reader, `native`) are VER#'s, CTZN's, CULT's, DIFF's,
ERAS', ESPN's, EXPR's, GOOD's, TECH's, TFRM's and WSIZ's (#247), and
BLDG's, GOVT's, RULE's, PRTO's, RACE's and TERR's (#248), FLAV's
object's ("FLAV", #249), the map's WCHR, WMAP, TILE and CONT
(`civ3/game/biq/map_records.cpp`, #250, below), and the map's objects'
SLOC, CITY, UNIT and CLNY (`civ3/game/biq/map_objects.cpp`, #251, below),
and GAME's object's and LEAD's (#252, below): every record's write, which
the writer and the section writers call directly.

**The map's records' writes** have the shape above, and write the fields
their readers (which stay recompiled) read, in their order and sizes:

| Record | Steam | GOG | `this` | Its fields |
|---|---|---|---|---|
| WCHR (`world_characteristics_write`) | 0x005fa890 | 0x005eb040 | the map's world settings (map+4) | the thirteen dwords at 0x04 to 0x34 of the map, the twelve settings and the world size |
| WMAP (`world_map_write`) | 0x00603e50 | 0x005f3fd0 | the map | the GOOD count, then its `resource_counts` (0x14c, `count * 4` bytes) where the count is not 0 and the map has them, then 0x150 to 0x168 (seven dwords), the 32 `start_locations` (0x16c, 0x80 bytes), `seed` (0x1ec) and `wrap_flags` (0x1f0) |
| TILE (`tile_write_biq`) | 0x005f9880 | 0x005ea030 | a tile | its version set to 6 first, then 0x04 and 0x05 (a byte each), 0x08, 0x10, 0x14 (dwords), 0x18 to 0x1e (four words), 0x20 (the version), 0x22 (a word), 0x24, the flags (0x28, 12 bytes) and 0x34; not its unit (0x0c), 0x06 or 0x21 |
| CONT (`continent_write`) | 0x005f0790 | 0x005e0f50 | a landmass | 0x20 and 0x24 |

WMAP's count is not the map's own: the write asks the map's vtable's slot
0x8c with `('GOOD', -1, null)`, and the map's method (0x005e8570 /
0x005d90d0) hands its three arguments to the game's scenario's record
accessor (0x005a70c0 / 0x00599600, on the scenario at 0x009e5d08 /
0x009c3508, whatever map it is called on), which for an index of -1 gives
the section's count, `resource_count`, and leaves `out` alone. The map is
the scenario's, constructed once with the scenario (`docs/re/map.md`), so
its vtable is always that one while a write can run; the hand-written write
still makes the call through the map's view (`Map::scenario_record`), as
the original does, so that its count is the lookup's, which the tester's
maps answer with a callback. The counts are as many as the scenario's GOOD
count, whatever the map's block holds; the reader allocates them for the
count it reads.

**The map's objects' writes** have the shape above too, and write the
fields their readers (hand-written, "The other sections") read, in their
order and sizes, the coordinates (`x` and `y`) as one `fwrite` of 8 bytes:

| Record | Steam | GOG | Its fields |
|---|---|---|---|
| SLOC (`biq_start_location_write`) | 0x005f7b80 | 0x005e8330 | `owner_type`, `owner`, the coordinates |
| CITY (`biq_city_write`) | 0x005f0300 | 0x005e0ab0 | `has_walls`, `has_palace` (a byte each), `name` (0x18 bytes), `owner_type`, `building_count`, then its `buildings` (`count * 4` bytes, wrapping) where the count is not 0 and the city has them, then `culture`, `owner`, `size`, the coordinates, `city_level`, `border_level`, `use_auto_name` |
| UNIT (`biq_unit_write`) | 0x005fa750 | 0x005eaf00 | `name` (0x20 bytes), `owner_type`, `experience`, `owner`, `unit_type`, `ai_strategy`, the coordinates, `custom_name` (0x39 bytes), `use_civ_king` |
| CLNY (`biq_colony_write`) | 0x005f0620 | 0x005e0dd0 | `owner_type`, `owner`, the coordinates, `improvement` |

Every field that a reader reads only where enough of the length is left
(SLOC's coordinates, CLNY's `improvement`, UNIT's `use_civ_king`, CITY's
`building_count` after a whole `owner_type`) is written whatever the
record holds, so a file the writer wrote reads back whole. CITY's count
goes as WMAP's does: read after its own `fwrite`, and a count without its
array (a null `buildings`, which reset and a count of 0 leave) is written
without it, which its reader, allocating for the count, would read from the
fields after it; the setter and the reader allocate for every count but 0,
so a city the game read writes what it read.

No caller in the game writes the map's sections, and no session runs these
eight. Each of the map objects' writes has one call, in its section
writer, and each of those section writers one, in the writer, behind its
bit of the mask's second word (Steam 0x005a4f04, 0x005a4f1b, 0x005a4f32
and 0x005a4f49 for SLOC, CITY, UNIT and CLNY); no other code holds their
addresses. Every caller of the writer passes the mask's second word as 0, and
that word holds every map section's bit (WCHR 0x80, WMAP 0x10, TILE 0x40,
CONT 0x20, SLOC 4, CITY 1, UNIT 8, CLNY 2): the save's (Steam 0x005a80e0,
GOG 0x0059a5e0) and the five others, the network game's transfer (from
0x0047bee0) among them (Steam 0x005a79b0, 0x005a8270, 0x005a8b60,
0x005a8d40 and 0x005a8ef0; GOG 0x00599ef0, 0x0059a760, 0x0059b030,
0x0059b200 and 0x0059b3b0). A saved game holds its map in records of its own
(`docs/re/saves.md`), so saving a game started from a scenario with a map
writes none of them either. **[likely: only the scenario editor,
`Civ3ConquestsEdit.exe`, a separate program whose bytes hold the tags,
writes a map's sections; it is not read]**. The tester's `overrides` suite is
their only check.

**GAME's and LEAD's writes** have the shape above, and write the fields
their readers (hand-written, "The other sections") read, in their order and
sizes, each array after its count where the record has both a count that is
not 0 and the array (GAME's two arrays of its one `playable_civ_count`, the
count read again for the second). The code is the same in both releases but
for scheduling.

| Record | Steam | GOG | Its fields |
|---|---|---|---|
| GAME (`biq_game_setup_write`) | 0x005f27f0 | 0x005e2f90 | `use_default_rules`, `default_victory_conditions`, `playable_civ_count`, `playable_civs` (`count * 4`), `rules` to `turn_limit` (twelve dwords), the timescale (two of 0x1c bytes), `search_folders` (0x1450), `civ_alliances` (`count * 4`), `victory_point_limit` to `capture_special_unit_vp` (twelve dwords), `unknown_b0`, `unknown_1a72` (a byte), `alliance_names` (0x500), `alliance_wars` (0x64), `alliance_victory_type`, `plague_name` (0x104), `permit_plagues` (a byte), `plague_earliest_start` to `plague_max_occurrences` (six dwords), `unknown_1b94`, `unknown_name` (0x104), `respawn_flag_units`, `capture_any_flag`, `gold_for_capture`, `map_visible`, `retain_culture` (the three flags a byte each), `unknown_1b90`, `eruption_period`, `mp_base_time`, `mp_city_time`, `mp_unit_time`: 59 `fwrite`s |
| LEAD (`biq_leader_write`) | 0x005f4010 | 0x005e47b0 | `custom_civ_data`, `human`, `name` (0x28), `start_unit_count`, `start_units` (`count * 8`), `gender`, `start_tech_count`, `start_techs` (`count * 4`), `difficulty`, `initial_era`, `start_cash`, `government`, `civ`, `color`, `skip_first_turn`, `unknown_64`, `start_embassies` (a byte): 19 `fwrite`s |

GAME's write always writes the newer format, whatever the version the
object was read from: the fields that its reader reads only after 11.19
(`civ_alliances` and the rest, from `victory_point_limit` on), and
`map_visible` as its byte, which the older format's reader takes the truth
of a dword for. The reader clears `unknown_1a72` and sets `eruption_period`
to 5000 for the older format, so a scenario of that format writes those.
The strings are written whole, past their NULs: `search_folders`' 0x1450
bytes, `alliance_names`' 0x500, `plague_name`'s and `unknown_name`'s 0x104.
Reset fills the folders with NULs to their end and the plague's name to
all but its last byte (`strncpy`), and zeroes the alliances' names; the
reader reads all four whole from a file of the newer format (the folders
from any); past "Unknown" and the name the load sequence copies (`strcpy`),
`unknown_name` holds what was there before. LEAD's records are new[] of the resize, whose
constructor's reset sets every field the write writes, the name's 40 bytes
among them, so a LEAD write writes no unset byte either (`docs/re/heap.md`):
`unread` and the padding after `start_embassies` are not written.

Every save runs GAME's write (the save's mask has GAME), and LEAD's where
the scenario has LEAD records and a human player (above): of the golden
master's 27 saves, all hold a GAME section and five a LEAD section (the
sessions amphibious and battles with 10 records, scenario with 7).

The magic, the tags, the counts and VER#'s length are written from the
locals whose addresses `fwrite` gets: the writer's magic from its path's
argument slot, a section writer's count and VER#'s length from their
file's slot, which they no longer read, and the tags from the frame. The
hand-written functions keep those places and call below them.

| Section writer `(file)`, thiscall `ret 4` | Steam | GOG | Its count and records | The record's write, Steam / GOG |
|---|---|---|---|---|
| CITY | 0x005a4fd0 | 0x00597790 | `city_count`, `cities` (0x48 bytes) | 0x005f0300 / 0x005e0ab0 |
| CLNY | 0x005a5050 | 0x00597800 | `colony_count`, `colonies` (0x14) | 0x005f0620 / 0x005e0dd0 |
| CONT | 0x005a50d0 | 0x00597870 | the game's map's landmasses (`docs/re/map.md`), its `continents` (0x28) | 0x005f0790 / 0x005e0f50 |
| GAME | 0x005a5170 | 0x00597910 | 1, `game_setup` | 0x005f27f0 / 0x005e2f90 |
| LEAD | 0x005a51c0 | 0x00597960 | `leader_count`, `leaders` (0x6c) | 0x005f4010 / 0x005e47b0 |
| RACE | 0x005a5240 | 0x005979d0 | `civilization_count`, `civilizations` (0x974) | 0x005f5740 / 0x005e5ee0 |
| SLOC | 0x005a52c0 | 0x00597a50 | `start_location_count`, `start_locations` (0x10) | 0x005f7b80 / 0x005e8330 |
| TECH | 0x005a5340 | 0x00597ac0 | `tech_count`, `techs` (0x74) | 0x005f7c90 / 0x005e8440 |
| TERR | 0x005a53c0 | 0x00597b30 | `terrain_count`, `terrains` (0xf0) | 0x005f8740 / 0x005e8ef0 |
| TFRM | 0x005a5440 | 0x00597bb0 | `worker_job_count`, `worker_jobs` (0x74) | 0x005f8050 / 0x005e8800 |
| TILE | 0x005a54c0 | 0x00597c20 | the game's map's `tile_count` (unsigned), each the tile its index gives (`map_tile`) | 0x005f9880 / 0x005ea030 |
| UNIT | 0x005a5540 | 0x00597ca0 | `unit_count`, `units` (0x7c) | 0x005fa750 / 0x005eaf00 |
| WCHR | 0x005a55c0 | 0x00597d10 | 1, the game's map's world settings (map+4) | 0x005fa890 / 0x005eb040 |
| WMAP | 0x005a5610 | 0x00597d60 | 1, the game's map | 0x00603e50 / 0x005f3fd0 |
| WSIZ | 0x005a5660 | 0x00597db0 | `world_size_count`, `world_sizes` (0x54) | 0x00607010 / 0x005f7270 |

The writer's own sections' records' writes, Steam / GOG: BLDG 0x005ef330 /
0x005dfae0, CTZN 0x005efe00 / 0x005e05b0, CULT 0x005f08b0 / 0x005e1070,
DIFF 0x005f0ad0 / 0x005e1290, ERAS 0x005f0ee0 / 0x005e16a0, ESPN 0x005f10a0
/ 0x005e1860, EXPR 0x005f1260 / 0x005e1a20, FLAV's object 0x005379c0 /
0x0052d530, GOOD 0x005f2fa0 / 0x005e3740, GOVT 0x005f3380 / 0x005e3b20, RULE
0x005f6b70 / 0x005e7320, PRTO 0x005f4790 / 0x005e4f20. The map's section
writers write the game's map (0x009e9b6c / 0x009c736c), whatever scenario
`this` is, as its readers read into it. The code is the same in both
releases but for scheduling.

Section readers, Steam: BLDG 0x005a2820, CONT 0x005a29f0, DIFF 0x005a2af0,
ESPN 0x005a3120, GOVT 0x005a3310, LEAD 0x005a33b0, PRTO 0x005a3470, RACE
0x005a3a10, RULE 0x005a3bc0, TERR 0x005a3cb0, TFRM 0x005a41b0, TILE
0x005a4500, UNIT 0x005a4610, WCHR 0x005a4720, WMAP 0x005a47b0, WSIZ
0x005a4800. GOG: BLDG 0x00594ff0, CONT 0x005951c0, DIFF 0x005952c0, ESPN
0x005958f0, GOVT 0x00595ae0, LEAD 0x00595b80, PRTO 0x00595c40, RACE
0x005961f0, RULE 0x005963a0, TERR 0x00596490, TFRM 0x00596990, TILE
0x00596ce0, UNIT 0x00596de0, WCHR 0x00596ef0, WMAP 0x00596f80, WSIZ
0x00596fd0.

The section readers are native (`civ3/include/civ3/game/biq/section_readers.h`),
thiscall `(file)` on the scenario, `ret 4`; the loader calls them directly, and
nothing reads what they leave in eax. Those of the rules and the players are
in "PRTO, TERR and GOOD", "BLDG, TECH, GOVT, RACE and CTZN" and "The other
sections"; the map's four (`civ3/game/biq/map_sections.cpp`) read into the
game's map (0x009e9b6c / 0x009c736c), whatever scenario `this` is, with the
map's, a tile's and a landmass's readers, which stay recompiled:

| Function | Steam | GOG | Convention |
|---|---|---|---|
| WCHR's record reader, on the map's world settings (map+4) | 0x005faa30 | 0x005eb1e0 | thiscall, `ret 4` |
| WMAP's reset of the map's fields (width and height 100, wrap flags 5, the 32 dwords at 0x16c -1), its record reader | 0x006038a0, 0x00604030 | 0x005f3a30, 0x005f41b0 | thiscall |
| the map's allocation of its tiles `(count)` | 0x00603b40 | 0x005f3cc0 | thiscall, `ret 4` |
| a tile's BIQ record reader `(file, old_format, below_12)`, which reads the flags as bytes | 0x005f9a40 | 0x005ea1f0 | thiscall, `ret 0xc` |
| a landmass's constructor, reset `(flag)` (0x20 = flag is 0, 0x24 = 0), record reader | 0x005f06e0, 0x005f0770, 0x005f0820 | 0x005e0e90, 0x005e0f30, 0x005e0fe0 | thiscall |
| the map's clear of its landmasses (which sets 0x150 to -1), addition of one `(&landmass)`, completion | 0x005e8140, 0x005e8160, 0x005e8260 | 0x005d8cb0, 0x005d8cd0, 0x005d8dc0 | thiscall |

- **WCHR** reads the tag into its argument's slot and the count into its
  frame, sets the map's twelve world settings at 0x04 to 0x30 to 1 and its
  world size (0x34) to 2, and gives the file to the record's reader. The
  count is not used.
- **WMAP** reads the tag and count as WCHR's, resets the map's fields and
  reads the record.
- **TILE** reads the tag into its frame and the count into its argument's
  slot, has the map allocate that many tiles, and then for each of the map's
  `tile_count` (read again each time) takes the tile by index, calls its
  `set_stage(0)`, its record reader with the file, the scenario's
  `old_format` and whether the version (as the other readers compute it) is
  below 12.00, then `set_city(-1)`, `set_building(-1)`, `set_unit(-1)` and
  `set_territory(0)`. Steam pushes the version's flag as 0 or 1 and
  `old_format` zero-extended; GOG's dwords have the status word's high byte
  in bits 8 to 15, which the reader, reading bytes, ignores.
- **CONT** constructs a local landmass 0x34 bytes below its entry (the tag
  and count below it), reads the tag and count, clears the map's landmasses
  but keeps the map's 0x150 (`unknown_150`, a WMAP field, which the clear
  sets to -1), and for each of the count (signed, read again each time)
  resets the local one (with 0), reads its record and adds it to the map;
  then tells the map they are all there, and destroys the local one (its
  list-item vtable at 0x1c put back, then the DataIO's destructor).

The shipped Conquests scenarios (`Conquests/Conquests/*.biq`) have the map's
sections; the golden master's scenario session starts `1 Mesopotamia.biq`,
whose load is the only one in the sessions that runs these four.
