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
| counts | 0x878 to 0x8c4 | int32 | one per section (below), compared signed |
| `version` | 0x8cc | 0x2d4 bytes | the VER# record (below) |
| `old_format` | 0xba0 | uint8 | set for a version below 12.03 (`major + minor * 0.01`), or 12 TERR records, which the loader converts to 14; the TILE reader reads it |
| arrays | 0xba4 to 0x3e28 | pointers | one per section (below) |

Not declared: a byte at 0x1c that reading the "BIC " record sets; a char[0x104]
at 0x22c, in the record; at 0x860 and 0x864 dwords that CULT's load sets to
0 and -1; at 0x868 the last GOVT record with 0x0c set, 0x8c8 the last with
0x10 set (else -1) **[guess: the default and transition governments]**; at
0x86c the first LEAD record with 0x08 set, else 0 **[guess: the human
player]**; at 0x870 the TECH records with 0x48 not -1; at 0x874 the PRTO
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
a local, and their records start with a field. RACE's is not traced: it
reads its first field into 0x1c. The bit is the one in `sections_loaded`
(word, bit).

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
| RACE | 0x8ac | 0x3cc8 | 0x974 | - | 0, 11 | in its reader, 0x005a3a10 / 0x005961f0; at most 32 |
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
