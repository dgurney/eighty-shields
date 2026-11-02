"""Hand-written functions (civ3/overrides.toml) against the original code.

Each override gets two tests from the same states: the hand-written
function, and the recompiled original, each against Unicorn running the
original's bytes (copied as in gen_funcs). When both pass, the hand-written
function does what the recompiled one does on those states, which is what
an identical golden master with overrides on and off needs.

What the calling convention makes visible is compared: eax (and edx for
64-bit results), esp after the return (`ret n`), ebx, esi, edi and ebp, and
memory, except the called function's frame below the esp it returns with,
which is dead (the original's pushes and the arguments a `ret n` pops; the
game's state hashes leave stacks out too), but for the bytes of it that
their last writers keep (harness.Test.keeps): those of a function with
`frame = true` (civ3::push in override.h) and of code that is no copy, all;
of a hand-written one without it, the bytes its `keeps` lists, which must
hold what later code reads (kept.json); and of a recompiled one, the bytes
that the stack audit found read (kept.json's "<release> recompiled"). ecx, edx otherwise and the flags
are scratch, but for what a function keeps of them: all with `frame = true`,
else the parts its `keeps` lists. A hand-written function pushes the game's
return addresses, where the copies of the originals push their own, so a
dword of the frame that differs is the same if it holds the game address
that the copy's address stands for (harness.copies_of, the driver's `O`
lines), but for bytes that both sides have overwritten since.
There are no demand pages: an access outside the fixed regions faults, as
unmapped memory does in the game, so a hand-written function that reads
past the end of the data region where the original does not fails.
States in which the original traps (#DE, a fault) must trap in the same way.

The arguments come from the kinds overrides.toml lists, stack arguments in
order and register arguments as "<register>=<kind>":

- string: a NUL-terminated string in the data region, of random bytes
  (letters of both cases, so that bytes repeat, _, which is between them,
  and bytes from 0x80 up, which the CRT compares as unsigned);
- string-or-null: a string as above, or null in an edge state and an
  eighth of the others;
- similar-string: a string like the previous one: equal, shorter, longer, or
  with one byte changed (now and then only its case, across 0x80, or a
  letter to one of the bytes between the upper and lower case letters,
  [ \\ ] ^ _ `, which sort on the other side of the letter when it is
  folded to upper case instead of lower);
- number: a string that strtoul and atoi read: white space, a sign, a
  prefix (0, 0x, 0X), digits and letters of the bases up to 36 and random
  bytes after them, with values around the limits of 32 and 64 bits, and
  bytes from 0x80 up where white space, a sign or digits would be, among
  the edge cases;
- substring: a needle for strstr in the previous string: empty, one of its
  characters or one it lacks, two or more of them in a run, such a run
  with its last or a middle byte changed, all of it and more, or random;
- buffer: a destination of `count` bytes; buffer:<n> of n bytes;
- move-dest, move-source, move-count: memcpy's and memmove's destination,
  source and count, the source apart or at an offset from the destination
  (overlap_args): every offset from -8 to 8 at every alignment with each
  count of MOVE_COUNT_EDGES among the edge cases, and in half of the random
  states anywhere they overlap;
- copy-dest or cat-dest, cat-source, cat-count: a string copy's
  destination (strcpy's, or a string strcat and strncat append to),
  source string and count, the source apart or at an offset from where the
  copy writes, as for move-dest, with each source length of
  CAT_LENGTH_EDGES and counts around it;
- byte: an int whose low byte is the value: one in the string, its first,
  0 or one it lacks, with random high bytes;
- count: a byte count around the first string's length (0, 1, the length
  and one less or more, up to 200 more); cch: the same, or -1, which the
  national language functions take for the length with the terminator;
  count:reads and cch:reads, of a function that reads that many bytes
  whatever they hold (memchr's, GetStringTypeA's): the string is in a
  buffer of that many, so that one past the terminator moves it from the
  region's end, where the others keep it to catch a read past the
  terminator;
- code-page: a code page of CODE_PAGE_EDGES (_setmbcp's pseudo ones, the C
  runtime's own, single-byte ones and double-byte ones it asks GetCPInfo
  about), or now and then any;
- int32: a 32-bit value;
- radix: a radix of _itoa's, from 2 to 36, now and then an invalid one
  (37 and above; not 0 or 1, which the game never passes);
- random-state: the address of the game's random number generator, a dword
  of state, which among the edge cases is 0, 0xFFFFFFFF or one whose next
  step gives 0, 1, 0x4001 or 0x7FFF;
- limit: rand_int's limit, small mostly, with 0x7FFF, 0xFFFE, 0xFFFF,
  0x10000 and values with the high word set among the edge cases;
- map: a map (civ3/include/civ3/game/map.h), its fields up to the wrap flags
  (MAP_SIZE bytes) and its tiles, as many as its size gives, mostly a
  small one, and among the edge cases the maps of MAP_EDGES: wrapping
  either way, both or neither (with the constructor's bit 2 or without),
  the smallest the game makes, and the largest; an argument
  points to one, a global is one;
- map-tiles[:<callback>@<offset>,...]: a map (a global: map_tiles_object)
  as map's, of the sizes of MAP_TILES_EDGES or a small one, whose tiles,
  as many as its size gives, are a few of world.method_tile's with one vtable of those callbacks at those
  offsets, which the map's reader of its TILE section calls, and its
  fields on to the landmasses' count (MAP_TILES_SIZE bytes: map.h's
  continent_count, from none to a few or negative), which the CONT section's
  writer reads, with as many landmasses as that can be; its own vtable's
  lookup (0x8c) is map_record, whose GOOD count the WMAP record's write
  writes, with as many resources' counts (or none);
- map-world: a world's map (a global: map_world_object), small, wrapping
  either way, both or neither, whose tiles are a few of world.world_tile's,
  with a vtable of copies of the game's tile methods (world.TILE_WORLD_SLOTS)
  for the code under test to call, and guests for others (the overlays,
  the terrain type, whether it has a building and its city's and
  building's owners), on mostly one landmass, some with a barbarian camp
  and a few with a city or a building, and the players' sight of them; the
  dummy tile is one too;
- map-x, map-y, tile-index: a coordinate within the map's width or height,
  or an index of its tiles, as the game's callers pass them, with 0, 1, the
  last and the middle among the edge cases; map-x:off and so on, of a
  function that the game also calls off the map (the record of real games,
  ranges.py), one on the map or a few tiles off it, with -1, -2, the size
  and one more among the edge cases, and map-x:none, of one whose callers
  pass -1 for none, one on the map or -1; they need one map, whose edge
  cases they combine with;
- arena, arena-or-null: the address of an arena (civ3/include/civ3/engine/arena.h),
  mostly one with some of its buffer free, now and then fixed or with
  random flags, and among the edge cases the arenas of ARENA_EDGES:
  roomy, empty, new, fixed with and without room, ones whose growth
  realloc cannot give, and one with less than nothing free; arena-or-null
  is 0 in some states;
- arena-size: a size asked of the arena, around what it has free: the edge
  cases are 0, 1, the free bytes and one less or more, a growth or more
  beyond them, INT32_MIN, INT32_MAX and -1; it needs one arena, whose edge
  cases it combines with;
- dataio: the address of a DataIO object (civ3/include/civ3/engine/dataio.h),
  of random bytes but its FOURCC, size and block, mostly a block of a few
  hundred bytes, and among the edge cases the sizes of DATAIO_EDGES: 0 to 8
  bytes, the GAME record's, none, negative ones and one without a block;
- dataio-record: the address of a record of the object's (`fourcc, size,
  bytes`), with room for the object's block after it: mostly of its FOURCC
  and its size, and among the edge cases of the size 0, 1, one less or more,
  five more and INT32_MAX, and of another FOURCC in the low byte or the high
  one; in some random states it overlaps the block, either way. It needs one
  dataio, whose edge cases it combines with;
- index: a small index, from 0 to 0x7FF;
- neighbor-index: neighbor_offset's index of a tile around another: mostly
  from 0 to 0x7FF, now and then negative, and among the edge cases the
  first and last of the first rings (whose sizes, 8r, change at the odd
  squares), INT32_MIN, -1 and the largest whose ring's square does not
  overflow (above it the original never returns);
- id-list: the address of one of the game's lists by id (id_list.h), with
  the tile units' no_unit after it (unit.h): its slots 16 pairs of random
  words (an object's address, 0 now and then) or none, and its last slot,
  -1, 0, 7 or 15 among the edge cases; list-id: an id or a slot to look up
  in one, mostly around its 16 slots, and among the edge cases around its
  lasts and the 32-bit limits;
- game: the address of a game object (game.h) of random bytes, whose arrays
  by continent, tech, building and unit type point to 16 random dwords each
  (indexed by list-id);
- history: the history (score.h) of random bytes but for its list of
  turns, none or a few (each's next the next, the last's null);
- trade-net, trade-city: the trade network (trade_net.h), of random bytes
  and its connections between the first four cities' ids, few of them set,
  and the address of a city (city.h) of random bytes but its id (one of
  those four) and owner (mostly a player's index); trade-city is null now
  and then, and a second one is now and then the first, among the edge
  cases too;
- query-player, query-tech, query-flags, query-building, query-city: a
  player with the rules and game state its queries of techs and wonders
  read, and their arguments (player_queries.py);
- query-unit, query-unit-type, query-owner, query-mover, query-ability, query-terrain,
  query-x, query-y, query-game-setup, query-civ, query-at-x, query-at-y,
  query-filter, query-filter-arg, query-passenger, query-direction,
  attack-direction, query-step-x, query-step-y, query-here-x, query-here-y, query-rival,
  query-strength, query-near, query-pass-x, query-pass-y, battle-unit,
  battle-rival: a unit of a world
  of units, armies and stacks on a map-world, with the rules and players
  its queries read, a unit type of such rules, the GAME object's alliances,
  places of such a world and their neighbours, the count's filters and
  their arguments, another unit of the world, a direction, a rival
  defender and a strength, a unit around, a neighbour of a place next to a
  unit around, and a battle's attacker and candidate defender
  (unit_queries.py);
- city-world, city-world-units, city-building, city-resource,
  city-unit-type, city-neighbor, city-at-x, city-at-y, city-player,
  city-bitmap, city-bit: a city of a world of cities, with the rules,
  players and tables its queries read, on a map-world (around a units'
  world's unit for the second), and their arguments: one of its BLDG, GOOD
  or PRTO records, one of the 21 tiles of a city, places of it, a player,
  and a bitmap and a bit of it (city_queries.py);
- turn-city, turn-player, turn-kind, turn-x, turn-y, turn-yield,
  turn-order-id, phase-player: a city of such a world with what the city's
  turn reads beyond the queries, or its owner, a yield's kind, a place
  around the city, a yield, an order's id, and the owner or the barbarians
  with what a player's production phase reads (city_turn.py);
- path-net, path-search-net, path-x, path-y, path-to-x, path-to-y,
  path-goal-x, path-goal-y, path-unit, path-player, path-flags,
  path-direction, path-steps, path-walker: the trade network of a units'
  world with what the path search reads beyond it (for the search with its
  arrays), a place on its map, a neighbour of it and a destination, the
  world's unit or none, a player, the flags, a direction, the search's
  steps, and a unit's path (path_search.py);
- bombard-unit, bombard-unit-or-null, bombard-city, bombard-defender,
  bombard-x, bombard-y, bombard-direction, bombard-rate, mp-queue,
  mp-move-queue: a unit that bombards in a units' world with cities around
  it (or none), its city, another unit, a target, a direction and a least
  rate of fire, and the network game's queues of animations and of moves
  (bombard.py);
- claim-map, claim-city, claim-x, claim-y, claim-tile-index,
  claim-neighbor, claim-owner: the game's map with its vtable's tile
  lookups, the cities that claim its tiles and the players' culture, and a
  city, a place, a tile's index, a neighbour and a player of it
  (territory.py);
- noise-map, noise-carve, noise-carve-or-null, noise-width, noise-height,
  noise-frequency, noise-flags, noise-seed, noise-x, noise-y,
  noise-percent, gen-map: a noise map of the map generation's and another
  (or none), the fill's arguments, a tile of the noise map's map and a
  threshold's share, and a map for the generation's steps with its tiles'
  and its own vtables' methods (map_generation.py);
- site-map, site-x, site-y, site-player, site-multiplier, site-seed,
  site-slot, site-coastal: a map for what the generation places and the
  map's checks of a site, with its tiles' and its own vtables' methods and
  its GOOD and TERR records, a place and a player on it, and the steps'
  arguments (map_placement.py);
- terrain-map, terrain-x, terrain-y, terrain-region, terrain-type,
  terrain-visited: a map for the land terrain's steps with its regions'
  words and its tiles' and its own vtables' methods, a place on it, a
  region, a terrain and the spread's visited tiles (map_terrain.py);
- river-map, river-world, river-x, river-y, river-direction, river-length,
  river-forks, river-turn, river-straight, river-divisor, river-scores,
  river-tile-x, river-tile-y, river-rank, river-near-x, river-near-y: a
  map for the lakes' and rivers' steps with its tiles' and its own
  vtables' methods (a larger one for the whole steps), a place on its grid of half tiles, a river's course's
  direction, length, forks, turns and steps straight, an edge's appeal's
  divisor, three edges' appeals, and a tile of the map, its rank around
  another and a tile around it (map_rivers.py);
- scen-map, scen-scenario, scen-barbarians, scen-count, scen-civs,
  scen-player, scen-civ, scen-colony, scen-city, scen-unit, scen-tribe: a
  scenario's world of the game's map, its records, players and cities, as
  the map, the scenario or the barbarian player, and the start locations',
  placers' and camps' arguments (map_scenario.py);
- command-unit, command, command-x, command-y, command-target,
  command-carried, command-city, command-list, command-list-int: a unit of a units' world
  with cities around it and what the commands read beyond them, an action,
  a target, another unit of the world, a city of it or none, and a list of
  ints and an int (unit_commands.py);
- move-unit, strike-unit, attack-unit, attack-x, attack-y, attack-toward,
  move-x, move-y, move-direction, move-player, move-killer, move-state: a
  unit of the commands' world with what its moves read beyond it (one with
  a bombard strength for the second, of a battle's world for the third),
  the tile it attacks and the direction of it, a place around it, a
  direction, a player (one of the world's for a killer) and an order
  (unit_move.py);
- found-unit, found-owner, found-city, found-name, found-id, found-race,
  found-player, found-own-id, found-turns: such a unit, its owner or a city
  of its world with what the founding of a city reads beyond the moves',
  and a city's name, id, race, owner, own id and grace (unit_move.py);
- air-defence-unit: a found-unit of the AI's strategy of air defence, and
  move-in-x and move-in-y, a place on the map around it (unit_move.py);
- capture-owner, capture-loser, capture-city, capture-citizen,
  capture-unit, capture-player: a taker of a city of a founding's world
  with what the taking of a city reads beyond it, its loser, the city or
  a citizen of it, the unit that takes it and a player (unit_move.py);
- flip-city: a city of a capture's world with what the culture flip reads
  beyond it (unit_move.py);
- bool: a byte's flag, 0 or 1, now and then with random high bytes;
- only-of:<value>,...: one of the values, as one-of's, but no other in
  random states either (a list's last, which its slots hold);
- one-of:<value>,...: one of the values (mostly, in random states); the
  edge states take bools' and one-of's edge cases from a hash of their
  index, apart from the other kinds', which take its digits in the order of
  the arguments and globals, so that they go through their combinations
  wherever they are among them;
- world-player: the address of a player of a world (world.player_object):
  of index 0, 1 or 31 among the edge cases, mostly one of the first four,
  at war with most others;
- within:<lo>:<hi>: a value from lo to hi, as a whole dword, with both
  ends, the middle and the values next to the ends among the edge cases:
  what the game's callers pass (an index or -1 for none, a level);
- player-id: a player's index, 0 to 31, as within:0:31;
- enum:<n>: a value from 0 to n - 1 (n up to 256), as a whole dword, each
  of them among the edge cases: the game's callers pass no other;
- records:<n>: a count from 0 to n (n up to 256), each of them among the edge
  cases, as the game keeps the count of records it allocates for (an
  enum's values outside its range would be counts it never has, whose
  allocations the stubs' heap cannot give: README.md, "Reachable states");
- char: an argument of the C runtime's character functions, an int: like
  enum:256, and among the edge cases also values above 255 and negative
  ones whose low byte is a letter, a digit or a space, which a function
  that looks at the low byte only gets wrong;
- int64, divisor64: 64-bit values, divisor64 never 0 (the game divides
  by none) and with 1, -1 and INT64_MIN;
- double: a double on the stack (two dwords) or the x87 stack's top
  (st0=double): zeros, halves, values at and next to integers and to the
  limits of 32 and 64 bits, the largest exact integers, denormals, the
  largest finite values, infinities and NaNs (DOUBLE_EDGES), and random
  ones of every magnitude and any bits; on the stack, never a signalling
  NaN, which QEMU's fld keeps signalling where the x87 and the model quiet
  it (README.md, "blocks");
- rounding: the control word's rounding control (cw=rounding): to nearest,
  down, up or towards zero, the edge states each with every other edge
  combination;
- pointer, pointer-or-null: 0x20 random bytes (or as many as a parameter
  gives: pointer-or-null:0x800) with dwords of 0 and -1 now and then, or
  for pointer-or-null 0 in some states;
- command-line: a NUL-terminated command line of words, blanks, quotes,
  backslashes and bytes from 0x80 up, the first word quoted or not;
- environment: an environment block, NUL-terminated "name=value" strings
  (some starting with '=', as Windows' current directories of the drives)
  and an empty one at the end;
- array, elements, element-size: an array of `elements` elements of
  `element-size` bytes each (qsort's), random bytes whose first byte of
  each element is a key from 0 to 7, the keys random, all equal, sorted,
  reversed, random but the middle one the only smallest, or all equal but
  the last, which is larger (qsort's pivot is the middle element, so in
  both nothing is below the pivot after partitioning, and in the second
  the part above it is the larger and the sort ends there); last-element
  instead of elements passes the address of the last element
  (shortsort's), and without either the tester picks the number of
  elements itself;
- element: the address of an element of the array: its first (the array's
  own address), second, last or any, or a byte inside the first, which
  overlaps it; without an array argument the tester places one;
- callback:<guest>, callback-or-null:<guest>: the address of the guest
  function CALLBACKS names (or 0 in some states);
- stack-size: the bytes _chkstk allocates (eax=stack-size): none, a dword,
  around a page, and as many as fit below the tests' stack or more, whose
  touches fault (STACK_SIZE_EDGES);
- function-table, function-table-end: a table of function pointers (the C
  runtime's initialisers' and terminators'): each null now and then or one
  of the callbacks cdecl0 and stdcall0, which take no arguments and whose
  calls the call log tells apart, so that their order shows, with a null after them; among the edge
  cases none, one, a few and more than 32; function-table-end is its end,
  and now and then its start, one entry short or before its start;
- object:<guest>@<offset>[,<guest>@<offset>...]: an object of random bytes
  whose vtable has the guest functions at those byte offsets, and random
  words elsewhere; object:<size>:<guest>@<offset>,... one of <size> bytes,
  0x20 without, with dwords of 0 and -1 now and then (world.random_object);
- tile[:<guest>@<offset>,...]: a tile (world.method_tile), its fields
  mostly as the game has them, whose vtable has those guests;
- id-slots:<size>[:<guest>@<offset>,...]: the slots of a list by id
  (id_list.h), for its global's +4: ID_SLOTS of them, each in use,
  with the address of an object of <size> random bytes at its list-item
  base (0x1c), whose vtable has those guests if it lists any, or now and
  then empty; an object's id is its slot, and in the city and unit lists
  its owner a player (as large an object as those fields need);
- tile-io: the address of a tile's DataIO (world.TILE, at its `io`), the
  ecx of the tile's record functions: a tile of random bytes whose vtable
  has callbacks where the record's upgrade calls (terrain_type,
  set_water_base, set_terrain), with an effect or none among the edge cases;
- tile-records: the address of a tile's four records (`fourcc, size,
  bytes`, world.TILE_BLOCKS), one after the other, with room for them: of
  the tile's FOURCC and their sizes but in the edge cases of TILE_RECORD_EDGES,
  which go through the versions in the first record, each record a byte
  shorter, longer or empty, another FOURCC in each, and the 12 bytes that
  saved games before minor 8 have before the fourth. It needs one tile-io,
  whose edge cases it combines with;
- player: a player (world.PLAYER, players.py) in ecx, with lists of nodes
  whose vtable has a callback, the arrays its counts give or none, and the
  DataIOs of its culture and espionages with vtables of record0 and
  record1; player-buffer: the buffer for its record that its write
  writes; player-records: the record its read reads, made for the format
  and the player; player-count: a global that the player sets, of the
  save's format, the scenario's counts and its version (players.GLOBALS).
  They need one player, whose edge cases (players.EDGES) go through each
  part of it;
- unit: the address of a unit (world.UNIT) of random bytes whose escorters'
  vtable has callbacks where the record functions call (write, read,
  record_size), with the escorters' ids in a vector of their own: none,
  ten free slots, ids of units and of none, or an empty one, with records
  of version 2, 1 and others among the edge cases (world.UNIT_EDGES). Where the test sets the
  unit list's slots and last (unit_list+4, unit_list+0x10), it puts the
  unit there with escorters of its own at ids its vector has
  (world.escorter_objects);
- unit-record: the address of a UNIT record (`fourcc, size, bytes`) with
  room after it for what the oldest formats copy without a header: of the
  unit's FOURCC and today's size but in the edge cases of
  world.UNIT_RECORD_EDGES, the older formats' sizes, a byte shorter or
  longer, empty, of version 1 and of another FOURCC. It needs one unit,
  whose edge cases it combines with;
- city: a city (world.CITY, cities.py), the ecx of its record functions:
  one of random bytes whose parts and citizens share a vtable of callbacks
  for their record methods (record_write, record_read, thiscall0 for the
  size), the parts' blocks as the constructor sets them up, with
  citizens' lists, timers and sizes of cities.CITY_EDGES among the edge
  cases;
- city-records: the address of the records a city's read reads, with room
  for its write: of the city's blocks, and for its parts and citizens
  records their callbacks step over (the parts' copy theirs into their
  blocks, the population's with the city's size; a citizen's gives its
  index), for the
  format and version of cities.CITY_RECORD_EDGES (every version, formats
  before 0x14.0 and 0x18.4, the citizens in each order the list's insertion
  handles, a failure at each record), whose globals it sets (save_major,
  save_minor, the scenario's building count, the citizens' list's first
  capacity). It needs one city, whose edge cases it combines with;
- the scenario's records of group 2 (biq.py): biq-count, an array's or a
  list's count around what the allocator holds; biq-government and
  biq-civilization, records whose lists are null, their own or borrowed,
  and biq-civilization-source, one with getters (the callback `getter`
  answers with the object); biq-flavors, FLAV's object with as many
  flavours as its count, fewer or more, and their relations;
  biq-scenario:<tag>, the scenario's fields that the section's code uses,
  with an old array and versions around 2.08 and 11.18; biq-stream:<tag> and biq-stream:<tag>-section, a stream of the
  stdio world over a file of a record, or of the section, cut short,
  longer or past the file's end, of each format;
- the scenario's rules (rules.py, which describes them): unit-type,
  int-list and terrain, records with valid lists and resource bits;
  unit-type-stream, terrain-stream, resource-stream and int-list-stream,
  streams on a record's bytes, and biq-unread, the bytes of a record left;
  unit-types-stream and terrains-stream, streams on a section; and
  rules-scenario, the scenario's fields that the sections' readers and
  resizes use, of each version the readers tell apart; and record-count and
  resource-count, the numbers of the resizes and the terrains' bits;
- section-object:<record>, section-scenario,
  section-file:<record>[:section], section-count and section-version
  (sections.py): the scenario's records and its GAME and RULE objects with
  their arrays, the scenario object with its sections' arrays and a version
  at each one its readers compare, BIQ records and sections on a stream of
  the stdio world, of every length up to each field and counts at their
  edges, record counts for the resize functions, and the GAME reader's
  float versions; section-labels (a global), the text labels' table;
- where the game's files are (paths.py): paths-scenario, the scenario with
  its folders; paths-folders, paths-fantasy and paths-fantasy-folder (globals),
  its GAME section's search folders, fantasy flag and fantasy folder; and
  paths-name, paths-scenario-file and paths-copy, the names that the
  resolver, set_folder and the finder take, whose candidates are files of
  the stdio world;
- saved games and the files the DCL compresses (saves.py): saves-path, a
  file of the stdio world made a saved game of each format, compressed or
  not, or none; saves-guid and saves-guid-or-null, its GUID or another;
  saves-out and saves-name, the names compress, decompress and a save take;
  saves-temp, the temporary file; saves-count and saves-streams, a DCL
  callback's &size and streams; and saves-vtable and saves-popup
  (globals), the vtable of an object the global starts, and the popup that
  get_popup_form's stub gives;
- the scenario file (scenario_file.py): biqfile-scenario, the scenario
  that the loader and the load sequence read into (sections.py's, with the
  default rules' kind and file and the first human player);
  biqfile-written, the scenario that the writer writes (sections.py's,
  with every section's count small or negative); biqfile-mask, the request
  mask; biqfile-path, a BIQ file of the stdio world, with the
  default rules' files and conquests.mb; biqfile-title and
  biqfile-description (globals), the game's scenario's title and
  description; and for the scenario in a saved game, biqfile-in-name and
  biqfile-out-name (globals), the temporary files' names with the world's
  files of them, biqfile-embedded and biqfile-data, a scenario's BIQ data's
  size and its bytes, biqfile-copy, where a save copies its file, and
  biqfile-record-scenario and biqfile-record, a scenario and its "BIC "
  record;
- the campaigns' record and the high scores (hall_of_fame.py):
  hof-record and hof-record-global (in place), the record with its
  entries; hof-file, hof-folder, hof-labels and hof-labels-file
  (globals), the record's file, the scenarios' folder, the labels and
  Labels.txt, with the world's files of them; hof-name, hof-civ and
  hof-difficulty, a win's name and indexes; hof-civs and
  hof-difficulties (globals), the scenario's arrays; hof-screen, the
  Campaigns screen; hof-scores-out and hof-scores-in (globals, in place),
  HighScores.cv3's name and file; hof-hall, the Hall of Fame's lists;
  hof-players (players) and hof-player (screen_player), the players'
  fields and the screen player; none of them with an allocation or
  TlsSetValue failing, which the game would crash on;
- the interface (ui.py): popup-texts, a popup with its text's name list;
  popup-choices, a popup's list of choices of each kind; popup-object, a
  popup's memory before its constructor;
- the scenario list (scenario_list.py): slist-screen and
  slist-campaign-screen, the scenario screen with its list box, whose
  folders' scenario files the world has; slist-empty, slist-lists and
  slist-filled (globals, in place), the screen's name lists, empty or as
  the fill leaves them; slist-made and slist-conquests (globals),
  Conquests!' search's list, made or not, with the files earlier searches
  kept; slist-vtable (a global), the name lists' vtable of copies;
  slist-civ3-root and slist-ptw-root (globals, in place), the scenario's
  folders; slist-name and slist-id, the search's name and the list box's
  choice; slist-latest (a global, in place), Latest Scenario's key, and
  its value in the preferences' table; none of them with an allocation or
  TlsSetValue failing, which leaves a null name that the code then reads;
- the start-up's (startup.py), all globals: startup-folders, the
  language, with files of the stdio world at the folders it makes;
  startup-labels, the text labels' table with the popups' OK and Cancel;
  and startup-font, the default font, with a file of the stdio world at
  the stale font file it removes;
- the autosaves (autosaves.py), all globals: autosaves-folder and
  autosaves-prefix, the strings their paths start with, and
  autosaves-labels, the text labels' table with the autosaves' label,
  whose paths, and the folder's with the names of a listing, are files of
  the stdio world;
- the C runtime's file functions' (files.py): fh, fh-in-table, stream,
  stream-or-null, write-stream, stream-index, path, fopen-mode, find-pattern,
  find-handle, find-data, filetime and the preferences' prefs-key,
  prefs-text, prefs-line, prefs-default and prefs-setup (the new-game
  setup, a global) from the state's stdio world (world_value), which any
  of them sets up;
  oflag, shflag, pmode, access-mode, seek-origin, dos-error, file-mode,
  io-size, io-elements, io-count and file-offset, numbers around their
  limits (FILE_NUMERIC); io-buffer, a buffer of text as large as the
  io-count or io-size times io-elements;
- the formatted output's and input's (formats.py): printf-format,
  printf-varargs (the arguments on the stack) and printf-va-list (a
  va_list of them), and scanf-format, scanf-varargs, scanf-va-list,
  scanf-input (the text) and scanf-stream (a string stream over it), which
  share one format per state with its arguments, input and targets; the
  values of the conversions: ld12, man12 (a 96-bit mantissa),
  mantissa-digits, fp-format (_IeeeDbl's or _IeeeFlt's descriptor),
  float-text and va-pointer; and the numbers write-count, pow10,
  digit-count, mantissa-bit and scale.

An entry's `globals` sets named globals ([globals] in overrides.toml) the
same way, to a value of a kind, in every state, in the order it lists them,
and a dword in one as `<global>+<offset>`; its `thread` sets fields of the
thread's data block (below) by byte offset. Globals have eight
kinds of their own:

- vtable:<guest>@<offset>[,<guest>@<offset>...]: the global is a vtable
  (its `size` in overrides.toml) with the guest functions at those byte
  offsets and random words elsewhere, for code that stores a vtable's
  address in an object and then calls through it (a constructor);

- table:<n>:<kind>: n entries of a one-dword kind, each of them null half
  the time if the kind can be;
- image:<lo>:<hi>: the global keeps the image's value, a pointer into the
  image's data, and the bytes from <lo> to <hi> around where it points are
  the image's (the C runtime's ctype table, through its pointer);
- image: the global keeps the image's bytes, all of its size (the C
  runtime's locale handles, which nothing in the game changes). Globals
  that the copies read as absolute operands keep the image's values anyway;
  this is for those they reach otherwise (`lea` and an offset);
- image:strings: like image, but its dwords that point into the image's
  data point to strings there, which the tester copies to their relocated
  places, and the dwords to those (what printf's %s and %S print for a null
  pointer);
- onexit: the C runtime's atexit table: the global (__onexitend) and the
  one after it (__onexitbegin) are its end and its start, a function-table
  with room for one more entry, of none to more than 32 entries among the
  edge cases (never null: __onexitinit ends the process without a table);
- stdio-world: nothing of its own, but the state gets the stdio world,
  which writes the handle table's and the streams' globals (for functions
  that take none of the world's kinds);
- cfltcvt-table: printf's and scanf's table of conversions, of the copies
  of the functions _cfltcvt_init puts there (CFLTCVT_TABLE), which the
  test copies for it.

The first states go through each argument's edge cases: strings and
buffers start at every alignment, strings end at every alignment, half of
them with the terminator in the last dword of the data region (buffers end
there), the numeric arguments go through every combination of edge values
(up to 128 of them, or all of one enum), and callbacks return each of
RESULT_EDGES first.

The original and its callees are copies of the game's code, with the
hand-written functions whose game entries a copy pushes (an array
iterator's constructor and destructor), which the iterators' stubs call by
the entries that both sides pass (POINTED_TABLE); except for what needs the
rest of the process: the Win32 functions they import, and
the game functions of STUBS (the C runtime's allocator, the functions that
end the process, _msize, the heap's set-up, WinMain, sprintf, the tiles'
effects' removal, the queries of who holds a tile, which search the
game's lists, what the units'
functions call on other objects, a city's animation's set-up and the deferred
deletion of a listed object, the game's error message, the C runtime's
iterators over arrays of objects, the popup's parameters of an unexpected
count, the text labels' check, the autosaves' formatters of a date, the popup of a choice of transports, and
what the cities' queries call on the game's trade, the players' abilities
to build, the map's water, a city's citizens, a tile's resource and a hash
table, and the screen, animations, sound and network messages of the
zone of control), are
stubs that both
sides run (hand-written code calls the stub of a function it names, a
native function's direct calls too, which the tester makes through its
adapter's name). A function of STUBS that is hand-written
is copied for its own tests, which reach the hand-written function as
civ3_tested_<name> (civ3/include/civ3/override.h), while the stub takes
civ3_<name>'s place for its callers. Their state is one thread's (TLS
below), its TLS slot either empty, so that the C runtime allocates the
thread's data block, or holding a block of random bytes, with edge values of
rand's state among them. In some states an allocation or TlsSetValue fails,
so that the C runtime's error paths run: in a third of the edge states and
15% of the others of the C runtime's functions, which handle both, and in
the thread's own edge states and 3% of the others of the game's, which
meets them only when memory runs out (README.md, "Reachable states").

The copies' globals are relocated into the ABS region, as in gen_funcs, and
so are their other references to the game's data (indexed tables and
addresses as immediates): a global at A is at ABS + A - IMAGE_BASE
(harness.game_place), so that every address of the image keeps its
distance from every other. The hand-written side is compiled with a
civ3_names.h of those addresses, so that civ3::globals::<name> and
civ3::imports::<name> (the relocated IAT slots, which hold the import
stubs) are where the copies have them.

The stubs and callbacks are Guest functions: each call appends a tag for
the function, ecx for a thiscall one and the stack arguments to a call log
in the data region, which both sides compare as memory, so a callback
called with other arguments, another `this` or more often, an import called
with another handle, or an allocation of another size, fails the state.
Callbacks, and the stubs that need to, return the next value of a queue of
results, which wraps around.

Where the code uses the x87, an entry's `precision` lists the precision
controls its states start with (53 bits, Windows', by default): it gets a
pair of tests for each, from the same states otherwise.

Test-only overrides (tests/overrides/overrides.toml, sources beside it) are
tested like civ3/'s, but built into the tester only: they exercise parts of
the mechanism that no hand-written game function uses yet. A function with
a hand-written game override has no test-only one.
"""

from __future__ import annotations

import dataclasses
import json
import math
import os
import random
import re
import types
import zlib
from dataclasses import dataclass

import iced_x86 as ix

from .. import frame, libraries
from .. import overrides as overrides_toml
from .. import registers
from ..cfg import RecompileError
from . import answers
from . import templates as T
from . import (autosaves, biq, bombard, cities, city_queries, city_turn, dcl, file_dialog, files, flc, formats,
               hall_of_fame, heap, ini_file, invariants, map_generation, map_placement, path_search, paths, pcx,
               player_queries, players, rules, saves, scenario_file, scenario_list, sections, startup, territory,
               unit_commands, unit_move, unit_queries)
from . import map_terrain
from . import ranges as value_ranges
from . import real_biq
from . import map_rivers
from . import dates, tile_rules
from . import map_scenario
from . import replay
from . import ui
from . import file_browser
from . import world as objects
from . import text as text_files
from .assumptions import Checker
from .gen_forms import game_programs, game_release
from .gen_funcs import copy_snippet, function_info, globals_init, label, targets
from .harness import (ABS_SIZE, BIG, CODE_BASE, DATA, DATA_SIZE, FIXED_SLOTS_END, EAX, ECX, EDX, ESP0, IMAGE_BASE, M32, OPT_FP_FILL, OPT_FUNC,
                      OPT_IMAGE, OPT_NAN_ANY, OPT_NO_DEMAND, NoRoom, OPT_X87, OUT, SLOT_CALL, SLOT_CHOICES_VBTABLES,
                      SLOT_POPUP_CHOICES, POPUP_CHOICES_MAX, SLOT_POPUP_VTABLE, STACK, STACK_SIZE, DEEP_STACK, Snippet, Sparse, StateGen,
                      Test, game_place, hb)
from .values import dbits, rand_double, x87_state

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
TOML = os.path.join(ROOT, "civ3", "overrides.toml")
TEST_DIR = os.path.join(os.path.dirname(__file__), "overrides")
TEST_TOML = os.path.join(TEST_DIR, "overrides.toml")
# What the hand-written functions keep, which later code reads (python -m
# recomp audit --kept, docs/re/stack.md).
KEPT = os.path.join(ROOT, "tools", "recomp", "data", "kept.json")
EXE = "Civ3Conquests.exe"
M64 = (1 << 64) - 1
DATA_END = DATA + DATA_SIZE
REGS = {"eax": EAX, "ecx": ECX, "edx": EDX}
# The most bytes of a copy, from a function's first to its last: Steam's sin
# ends in the C runtime's _fast_exit, 25 KiB on, and GOG's tile's
# get_overlays jumps to the base's `ret 4`, 59 KiB on.
COPY_MAX = 0x10000
# Where the tester keeps the game's import table, and the named globals that
# have places of their own (Relocation).

# The kinds whose records do not fit in the data region beside the rest of
# a state as the game would have them (the scenario of the writer with every
# section's records, the stdio world it writes to): their tests' states are
# placed in the BIG region too, its first WIDE_ROOM bytes (Layout, Test.big);
# the commands' world of units, cities, techs and airbases, and the moves'
# on it; and the production phase's world with the units that the review of
# a player's units reads (city_turn's phase-reviewer).
WIDE_KINDS = {"biqfile-written", "command-unit", "phase-reviewer", "phase-dealer", "phase-negotiator", "phase-valuer", "phase-trader", "trader-screen", "phase-spy", "phase-spy-player"} | set(unit_move.FIRST)
WIDE_KINDS |= set(map_rivers.WIDE) | set(map_generation.WIDE) | set(map_terrain.WIDE)
# The scenario a load reads a file into: its stream's buffer and the
# sections' arrays take a heap that the data region has no room for beside
# the scenario and the files (a heap that fills starts again at its start,
# over the blocks still in use, which no game does).
WIDE_KINDS |= {"biqfile-scenario"}
# The largest map's tiles (MAP_EDGES).
WIDE_KINDS |= {"map"}
WIDE_KINDS |= set(map_scenario.WORLDS)
# The main screen, a form of 0x2e000 bytes and more (ui.py).
WIDE_KINDS |= {"main-screen", "main-screen-units", "main-screen-keys", "main-screen-menu"}
# The tile's info form, with the text labels' table.
WIDE_KINDS |= {"tile-info"}
# The map's renderer (0x3eb4 bytes), the cities' boxes' main screen and the
# animator (map_view.py).
WIDE_KINDS |= {"map-renderer", "art-renderer", "city-hud", "animator"}
# The front end's screens and the Civilopedia (front_end.py).
WIDE_KINDS |= {"world-setup", "player-setup", "civilopedia"}
# The city screen, a form of 0x99e0 bytes (city_screen.py).
WIDE_KINDS |= {"city-form"}
# An advisor's screen, of 0x28e00 bytes (advisors.py).
WIDE_KINDS |= {"advisor-form"}
# The diplomacy screen, of 0x39e0 bytes and more (diplomacy_screen.py).
WIDE_KINDS |= {"diplomacy-form"}
# The turn's label tables (0x600 bytes of pointers), beside a phase world
# that fills the data region.
WIDE_KINDS |= {"turn-labels", "end-labels"}
# And the phase worlds, whose players' arrays, records and lists fill the
# data region beside the city world they are made over.
WIDE_KINDS |= {k for k in city_turn.KINDS if k.startswith("phase-")}
# The bombards' worlds, with the text labels' table of a bombard's messages.
WIDE_KINDS |= set(bombard.FIRST)
# The text labels' table (ui.py), of 0x3000 bytes, which a world beside it
# has no room for in the data region.
WIDE_KINDS |= {"label-table"}
# A section's object: GAME's (0x3100 bytes, its arrays and every field set)
# beside its file's record of up to 0x2d10 bytes and the reader's stream.
WIDE_KINDS |= {"section-object"}
# A popup of 0x2140 bytes with its choices' buttons (0x6d4 bytes each).
WIDE_KINDS |= {"popup-show"}
WIDE_ROOM = 0x80000
# The tests whose states run long by design, with limits of their own
# (Unicorn's translation blocks, the lifted code's CPU seconds): the land's
# step, which fills two or three noise maps for each of its maps and may
# make several (map_generation.py).
LIMITS = {"map_make_land": map_generation.LIMITS}
# And the Civilopedia's reading of the install's file, line by line through
# its hundreds of sections (front_end.PEDIA).
LIMITS["civilopedia_read"] = (0x40000000, 600)
# And the rivers' steps, which trace up to a few rivers of up to 20 edges,
# each edge weighing the 98 tiles around three ahead of it (map_rivers.py).
LIMITS |= {name: map_rivers.LIMITS for name in ("map_make_rivers", "map_river_course", "map_river_fork")}
# And the chokepoints' pass, which searches paths between the tiles around
# each land tile of a river-world, and the regions' walks over a
# terrain-map's landmasses.
LIMITS |= {name: map_rivers.LIMITS for name in ("map_mark_chokepoints", "map_make_regions")}
# And the passes over a whole map the game makes, of 128 tiles at least
# (map_generation.SIDE_MIN): the borders' recomputation, which weighs every
# city's claim on each tile, and the start locations' search of the tiles.
LIMITS |= {name: (0x1000000, 30) for name in ("territory_recompute_borders", "scenario_start_locations_from_tiles",
                                                "map_place_scenario_start_locations")}

INT32_EDGES = [0, 1, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF]
INDEX_EDGES = [0, 1, 31, 32, 0x7FF]
# neighbor_offset's: around the start of the first rings, (2r - 1)^2, and the
# largest whose ring the original finds, 46339^2 - 1: at 46341 its square
# overflows, and it never finds one above n.
NEIGHBOR_INDEX_EDGES = [0x80000000, M32, 0, 1, 2, 7, 8, 9, 10, 23, 24, 25, 26, 48, 49, 50, 0x7FF, 46339 ** 2 - 1]
# The game's lists by id (id-list, id_list.h): its last slots among the edge
# cases, of its ID_LIST_SLOTS slots, and the ids and slots looked up in one
# (list-id), around them.
ID_LIST_SLOTS = 16
ID_LIST_LASTS = [M32, 0, 7, 15]
# Where an object's list-item base is, whose address a slot holds, and the
# slots of id-slots, whose objects are larger.
# The slots of id-slots' lists: room for a unit list's last at 8, the
# least of real games' (a game starts with its players' units).
ID_LIST_ITEM, ID_SLOTS = 0x1C, 9
# The owner of the objects of the lists whose objects have one: a city's
# byte and a unit's dword (city.h, unit.h).
ID_LIST_OWNERS = {"city_list": (0x28, 1), "unit_list": (0x34, 4)}
LIST_ID_EDGES = [0x80000000, M32, 0, 1, 7, 8, 15, 16, 0x7FFFFFFF]
INT64_EDGES = [0, 1, M64, 1 << 63, (1 << 63) - 1, 0xFFFFFFFF, 1 << 32, -(1 << 32) & M64]
# No 0: the game's 64-bit divisions never divide by it (the helpers' #DE).
DIVISOR64_EDGES = [1, M64, 1 << 63, 2, -2 & M64, 0xFFFFFFFF, 1 << 32, 3]
# Arrays (qsort's): none, one element, around qsort's cutoff of 8 below
# which it sorts by insertion, and more; elements of any size.
ELEMENTS_EDGES = [0, 1, 2, 3, 7, 8, 9, 40]
ELEMENT_SIZE_EDGES = [0, 1, 2, 3, 4, 8, 12, 0x34]
# Stack that _chkstk allocates: none, a dword, around one page and the
# largest that fits below the tests' entry esp (harness.STACK, ESP0 and
# templates.ESP_SHIFT leave 0x2000 bytes, and its return address goes below
# what it allocates); beyond that, its touches and its push fault on both
# sides, as they would below a thread's stack in the game.
STACK_SIZE_EDGES = [0, 4, 0xFFF, 0x1000, 0x1001, 0x1FFC, 0x2000, 0x3000]
# _itoa's and _ultoa's radices: 10, which _itoa gives a sign, invalid ones
# (beyond 36 the digits go past 'z'), then the others. Not 0, which divides
# by zero, nor 1, which never ends: the game passes neither.
RADIX_EDGES = [10, 37, M32, 0x80000000] + [r for r in range(2, 37) if r != 10]
# The character functions' arguments: every byte, EOF and 256, then the
# bytes that toupper, tolower and the classes change or pick out, above
# 255 and negative.
# A character as the game's callers pass one: a byte of a text, unsigned
# (0 to 255) or sign-extended (-128 to -1, which a movsx of a byte above
# 0x7f gives), or EOF (-1).
CHAR_EDGES = list(range(0x100)) + [M32, 0xFFFFFF80, 0xFFFFFFC1, 0xFFFFFFE9, 0xFFFFFFFE]
# The game's random number generator (docs/re/rand.md): the step, and states
# whose next step gives each of its edge results, 0, 1, 0x4001 and 0x7FFF
# (with and without the state's top bit), with 0 and 0xFFFFFFFF.
RANDOM_MULTIPLIER, RANDOM_INCREMENT = 0x41C64E6D, 0x3039
RANDOM_STATE_EDGES = [0, M32] + [(n - RANDOM_INCREMENT) * pow(RANDOM_MULTIPLIER, -1, 1 << 32) & M32
                                 for n in (0x00000000, 0x80010000, 0x40010000, 0x7FFF0000, 0xFFFFFFFF)]
# rand_int's limits: of its low word only, so 0x10000 is 0; 0xFFFE with the
# step's 0x4001 gives a product just below 32769, which 24-bit precision
# rounds up to it.
LIMIT_EDGES = [0, 1, 2, 0x7FFF, 0x8000, 0xFFFE, 0xFFFF, 0x10000, 0x10001, 0x80000000, M32]
# Doubles, as their bits: zeros, halves (which rounding to nearest takes to
# the even neighbour), next to 1, the limits of int32 and uint32, the largest
# exact half and the integers around 2^53, the largest int64 a double holds
# and the smallest outside the range (2^63, and below -2^63), 2^64,
# denormals, the largest finite values, infinities, quiet NaNs of both signs
# (the negative one the x87's real indefinite) and a signalling NaN.
DOUBLE_EDGES = [dbits(v) for v in (0.0, -0.0, 0.5, -0.5, 1.5, -1.5, 2.5, -2.5, math.nextafter(1.0, 0.0),
                                   -math.nextafter(1.0, 0.0), 1.0, -1.0, math.nextafter(1.0, 2.0), 2.0 ** 31 - 0.5,
                                   2.0 ** 31, -2.0 ** 31, -2.0 ** 31 - 1, 2.0 ** 32, -2.0 ** 32, 2.0 ** 52 + 0.5,
                                   2.0 ** 53, -2.0 ** 53, 2.0 ** 53 + 2, math.nextafter(2.0 ** 63, 0.0), 2.0 ** 63,
                                   -2.0 ** 63, math.nextafter(-2.0 ** 63, -math.inf), 2.0 ** 64, 5e-324, -5e-324,
                                   2.225073858507201e-308, 1.7976931348623157e308, -1.7976931348623157e308,
                                   math.inf, -math.inf)] + [0x7FF8000000000000, 0xFFF8000000000000, 0x7FF0000000000001]
# The rounding controls: to nearest, down, up and towards zero.
ROUNDING_EDGES = [0, 1, 2, 3]
NUMERIC = {"int32": INT32_EDGES, "index": INDEX_EDGES, "int64": INT64_EDGES, "divisor64": DIVISOR64_EDGES,
           "elements": ELEMENTS_EDGES, "last-element": ELEMENTS_EDGES, "element-size": ELEMENT_SIZE_EDGES,
           "stack-size": STACK_SIZE_EDGES, "radix": RADIX_EDGES, "char": CHAR_EDGES,
           "random-state": RANDOM_STATE_EDGES, "limit": LIMIT_EDGES, "double": DOUBLE_EDGES,
           "rounding": ROUNDING_EDGES, "neighbor-index": NEIGHBOR_INDEX_EDGES, "list-id": LIST_ID_EDGES}
# Where the x87 kinds go: the stack's top, and the control word's rounding
# control.
X87_ARGS = {"st0": ("double",), "cw": ("rounding",)}
# Numbers that strtoul and atoi read: the limits of 32 and 64 bits, signed
# and unsigned, from both sides, prefixes and signs without digits, octal
# digits that are not, and white space.
NUMBER_EDGES = [b"0", b"1", b"-1", b"+7", b"4294967295", b"4294967296", b"2147483647", b"2147483648",
                b"-2147483648", b"-2147483649", b"0xffffffff", b"0X100000000", b"0x7FFFFFFF", b"0x", b"0X", b"x1",
                b"077", b"08", b"zz", b"Zz", b" \t\n\v\f\r12", b"\xa0" b"5", b"- 1", b"+-1", b"", b"-",
                b"9223372036854775807", b"9223372036854775808", b"-9223372036854775808", b"18446744073709551615",
                b"18446744073709551616", b"1" * 40, b"\xb2", b"\x85" b"1", b"12\xb3", b"-\xb9"]
# The C runtime's file functions' numbers (files.py): _open's flags (each
# access, invalid ones, text and binary, appending, creating, truncating,
# exclusive, temporary and the hints), share flags, permission modes, seek
# origins, Win32 errors (the ones _dosmaperr's table lists, its ranges of
# EACCES and ENOEXEC and those around them), _setmode's modes, fread's and
# fwrite's sizes and counts, byte counts around _write_lk's 0x400 and the
# buffer's 0x1000, and offsets around the buffer and the files.
OFLAG_EDGES = [0, 1, 2, 3, 0x8000, 0x4000, 0x8001, 0x4002, 0x8108, 0x301, 0x8501, 0x4102, 0x80, 0x40, 0x1000, 0x20,
               0x10, 0x30, 0xC000, 0x702, 0x200, 0x8303, 0x4109, 0xFFFFFFFF]
OFLAG_BITS = [0x8, 0x10, 0x20, 0x40, 0x80, 0x100, 0x200, 0x400, 0x1000, 0x4000, 0x8000]
SHFLAG_EDGES = [0x40, 0x10, 0x20, 0x30, 0, 0x50, M32]
PMODE_EDGES = [0x180, 0x80, 0x100, 0, M32]
SEEK_EDGES = [0, 1, 2, 3, M32]
DOS_ERRORS = [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 15, 16, 17, 18, 33, 53, 65, 67, 80, 82, 83, 84, 86, 87, 89,
              108, 109, 112, 114, 128, 129, 130, 131, 132, 145, 158, 161, 164, 167, 183, 206, 215]
DOS_ERROR_EDGES = DOS_ERRORS + [0, 14, 19, 36, 37, 187, 188, 202, 203, 0x7FFFFFFF, M32]
FILE_MODE_EDGES = [0x4000, 0x8000, 0, 0xC000, 0x18000, M32]
ACCESS_MODE_EDGES = [0, 2, 4, 6, 1, 3, 8, 0x102, M32]
IO_SIZE_EDGES = [1, 0, 2, 4, 0x10, 0x400, 0x1000, 0x1001, M32]
IO_ELEMENTS_EDGES = [1, 0, 2, 3, 0x10, 0x100, 0x1000, 0x2000, M32]
IO_COUNT_EDGES = [0, 1, 2, 0x3FF, 0x400, 0x401, 0x800, 0xFFF, 0x1000, 0x1001, 0x1800, 0x2000]
FILE_OFFSET_EDGES = [0, 1, M32, 0x10, 0xFFF, 0x1000, 0x1001, 0x1800, -0x1000 & M32, 0x7FFFFFFF, 0x80000000]
# The most bytes of an io-buffer: more would leave the files no room.
IO_BUFFER_MAX = 0x2000
FILE_NUMERIC = {"access-mode": ACCESS_MODE_EDGES, "oflag": OFLAG_EDGES, "shflag": SHFLAG_EDGES, "pmode": PMODE_EDGES,
                "seek-origin": SEEK_EDGES,
                "dos-error": DOS_ERROR_EDGES, "file-mode": FILE_MODE_EDGES, "io-size": IO_SIZE_EDGES,
                "io-elements": IO_ELEMENTS_EDGES, "io-count": IO_COUNT_EDGES, "file-offset": FILE_OFFSET_EDGES}
NUMERIC |= FILE_NUMERIC
# fopen's modes: each of r, w and a, with + and t or b (twice, as fopen
# refuses), the hints c, n, S, R, T and D, and modes that are not.
FOPEN_MODES = [b"r", b"rb", b"w", b"wb", b"a", b"ab", b"r+", b"r+b", b"rb+", b"w+", b"w+b", b"a+", b"a+b", b"rt",
               b"wt", b"at", b"r+t", b"rbt", b"rbb", b"r++", b"wc", b"rn", b"wS", b"rR", b"wT", b"wD", b"rSR",
               b"wTT", b"x", b"", b"+r", b"rq"]
# Code pages: _setmbcp's pseudo ones (_MB_CP_OEM, _MB_CP_ANSI and
# _MB_CP_LOCALE), none, the C runtime's own East Asian ones (__rgcpinfo),
# Western, US and UTF-8, and double-byte ones it does not know (EUC-JP and
# GB18030), whose lead bytes it asks GetCPInfo for.
CODE_PAGE_EDGES = [M32 - 1, M32 - 2, M32 - 3, 0, 932, 936, 949, 950, 1361, 1252, 437, 65001, 20932, 54936]
NUMERIC["code-page"] = CODE_PAGE_EDGES
# The formatted output's and input's numbers (formats.py).
NUMERIC |= formats.NUMERIC
# The scenario's rules' counts (rules.py).
NUMERIC |= rules.NUMERIC
# The code pages GetACP and GetOEMCP report (code_pages()): Windows' own, and
# then any of CODE_PAGE_EDGES but the pseudo ones.
SYSTEM_CODE_PAGES = [1252, 437, 932, 936, 949, 950, 1361, 65001, 20932, 54936, 0]
# The lead-byte ranges GetCPInfo gives a double-byte code page, as Windows
# does, and those of the code pages it gives no lead bytes.
LEAD_BYTES = {932: b"\x81\x9f\xe0\xfc", 20932: b"\x8e\x8e\xa1\xfe", 936: b"\x81\xfe", 949: b"\x81\xfe",
              950: b"\x81\xfe", 54936: b"\x81\xfe", 1361: b"\x84\xd3\xd8\xde\xe0\xf9"}
# The kinds that need the stdio world (files.make_world): handles, streams
# and file names.
WORLD_KINDS = {"fh": 6, "fh-in-table": 2, "stream": 4, "stream-or-null": 5, "write-stream": 1, "input-stream": 1, "stream-index": 6, "path": 6,
               "fopen-mode": len(FOPEN_MODES), "find-pattern": 7, "find-handle": 4, "find-data": 1, "filetime": 4,
               "prefs-key": 5, "prefs-text": 1, "prefs-line": 2, "prefs-default": 6, "prefs-setup": 4}
# Edge cases of the other kinds, gone through in turn.
EDGES = {"string": 32, "string-or-null": 32, "similar-string": 16, "substring": 32, "number": len(NUMBER_EDGES), "byte": 4, "count": 8,
         "buffer": 8, "array": 1, "element": 5, "pointer": 1, "pointer-or-null": 2, "callback": 1,
         "callback-or-null": 1, "object": 1, "id-slots": 1, "tile": 1, "command-line": 1, "environment": 1,
         "io-buffer": 4,
         "function-table-end": 4, "cch": 9, "world-player": 3, "bool": 2, "game": 1, "trade-net": 1,
         "trade-city": 3, "history": 2} | WORLD_KINDS
# Function tables: their numbers of entries among the edge cases (_initterm's
# tables, of none to more than a few), and the atexit table's (which _onexit
# grows past 32; never none, as __onexitinit ends the process without one);
# the callbacks they hold, which take no arguments, as the initialisers and
# terminators take none: what is above their return addresses is their
# callers' frames.
FUNCTION_TABLE_EDGES = [0, 1, 2, 3, 8, 33]
ONEXIT_EDGES = [0, 1, 2, 31, 32, 33, 40]
FUNCTIONS = (("cdecl0", None), ("stdcall0", None))
EDGES |= {"function-table": len(FUNCTION_TABLE_EDGES), "onexit": len(ONEXIT_EDGES),
          "id-list": 2 * len(ID_LIST_LASTS)} | formats.KINDS
# The functions that _cfltcvt_init puts in printf's and scanf's table of
# conversions (_cfltcvt_tab), whose copies the cfltcvt-table kind gives it.
CFLTCVT_TABLE = ("_cfltcvt", "_cropzeros", "_fassign", "_forcdecpt", "_positive", "_cfltcvt")
# The game object (game.h): its size, and its arrays by continent, tech,
# building and unit type, which point to GAME_ARRAY dwords each.
GAME_SIZE, GAME_ARRAYS, GAME_ARRAY = 0x518, range(0x4F0, 0x514, 4), 16
# The history (score.h): its list of turns, by its first and last, and a
# turn's size.
HISTORY_SIZE, HISTORY_TURN_SIZE = 0x40, 0x28
# The trade network (trade_net.h): its connections, for the first
# TRADE_CITIES cities' ids, by two of them; a city, as far as its id and
# owner.
TRADE_CONNECTIONS, TRADE_CITIES = 0x38, 4
TRADE_NET_SIZE = TRADE_CONNECTIONS + 4 * (512 * (TRADE_CITIES - 1) + TRADE_CITIES)
TRADE_CITY_SIZE, TRADE_CITY_ID, TRADE_CITY_OWNER = 0x2C, 0x20, 0x28
# The map (civ3/include/civ3/game/map.h) as its coordinate helpers read it:
# its fields up to the wrap flags, and random bytes between them.
MAP_SIZE = 0x1F4
# The map's world size (map.h's 0x34).
MAP_WORLD_SIZE = 0x34
MAP_TILE_COUNT, MAP_TILES, MAP_HEIGHT, MAP_WIDTH, MAP_WRAP = 0x40, 0x148, 0x154, 0x168, 0x1F0
MAP_SEED = 0x1EC
GAME_RANDOM = 0x5C
# The edge maps: width, height and the wrap flags, with as many tiles as
# they give. Small maps that wrap either way, both or neither, the smallest
# the game makes, and the largest (362, whose tile count fills the word; its
# tiles take the BIG region, WIDE_KINDS). The game's maps have an even width
# and height of 16 to 362 (map_generation.SIDE_MIN), as many tiles as their
# size gives and their tiles: one without tiles, smaller, of an odd side or
# whose size overflows the index arithmetic no game makes.
MAP_EDGES = [(20, 16, 1), (20, 16, 2), (20, 16, 3), (20, 16, 0), (16, 16, 3), (64, 40, 7), (362, 362, 4),
             (100, 50, 5)]
# A world's map (map-world): width, height and wrap flags, as many tiles as
# they give, each one of a pool of tiles of world.TILE.
WORLD_MAP_EDGES = [(16, 16, 0), (16, 16, 1), (16, 16, 2), (16, 16, 3), (18, 16, 3), (16, 18, 3), (24, 16, 1)]
# A map of tiles with a vtable of callbacks (map-tiles): its tile counts,
# and its bytes, on to the fields of its landmasses' count (map.h's
# unknown_224, unknown_228 and unknown_230); its resources' counts (as many
# ints as map_record's count can be) and its landmasses (as many as their
# count can be, 0x28 bytes each).
MAP_TILES_EDGES = [(16, 16), (18, 16), (16, 20), (24, 18)]
MAP_TILES_SIZE = 0x234
MAP_LANDMASS_LOW, MAP_LANDMASS_HIGH, MAP_LANDMASS_COUNT = 0x224, 0x228, 0x230
MAP_RESOURCE_COUNTS, MAP_RESOURCES = 0x14C, 8
MAP_CONTINENTS, MAP_CONTINENT_SIZE, MAP_CONTINENTS_MAX = 0x214, 0x28, 4
MAP_KINDS = {"map": len(MAP_EDGES), "map-world": len(WORLD_MAP_EDGES), "map-tiles": len(MAP_TILES_EDGES), "map-x": 12,
             "map-y": 12, "tile-index": 10}
# The engine's arena (civ3/include/civ3/engine/arena.h): its flags, buffer,
# next free byte, size and free bytes, and what a growth adds.
ARENA_SIZE = 0x18
ARENA_FLAGS, ARENA_BUFFER, ARENA_NEXT, ARENA_BYTES, ARENA_FREE = 0x4, 0x8, 0xC, 0x10, 0x14
ARENA_GROWTH = 0x400
# The edge states of a test with a map go through every combination of its
# edge maps and coordinates, up to this many.
MAP_STATES_MAX = 2048
STRINGS = ("string", "string-or-null", "similar-string", "number", "substring")
# Copies whose source and destination can overlap (overlap_args): memcpy's
# and memmove's (move-dest, move-source, move-count), and strcpy's, strcat's
# and strncat's (copy-dest or cat-dest, cat-source and cat-count). Their edge
# states go through each offset of the source from where the copy writes,
# both ways, and apart, at each alignment, with each count or length.
MOVE_KINDS = ("move-dest", "move-source", "move-count")
CAT_KINDS = ("copy-dest", "cat-dest", "cat-source", "cat-count")
OVERLAP_OFFSETS = list(range(-8, 9)) + [None]
MOVE_COUNT_EDGES = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 12, 15, 16, 17, 31, 32, 33, 35, 36, 64, 100]
CAT_LENGTH_EDGES = [0, 1, 2, 3, 4, 5, 8, 33]
CAT_COUNT_EDGES = 8
# Kinds of one dword that need no other argument: what a table's entries
# can be, and with strings, a field of the thread's data block.
DWORD_KINDS = {"int32", "index", "enum", "records", "within", "player-id", "span", "count-out", "pioinfo-start", "char", "one-of", "pointer", "pointer-or-null", "callback",
               "callback-or-null", "object", "id-slots", "tile", "command-line", "environment", "rand-hit"} | \
    set(FILE_NUMERIC)
THREAD_KINDS = DWORD_KINDS | {"string"}
ENUM_MAX, TABLE_MAX, IMAGE_MAX, VTABLE_MAX, BUFFER_MAX = 0x100, 0x400, 0x1000, 0x1000, 0x1000
# The most bytes of an array (elements times element-size), and of what
# pointer-or-null points to.
ARRAY_MAX, BLOCK_SIZE = 0x3000, 0x20
RANDOM_STATES = 64
# The file functions' states (files.make_world) have more to go through.
WORLD_STATES = 256
# The x87 condition codes a function leaves, which a caller's fnstsw could
# read: C0, C2 and C3 (QEMU leaves C1 alone where the x87 clears it).
X87_CONDITIONS = 0x4500
# The exception flags IE to PE, which the model does not set: compared
# where the original clears them (fnclex, fninit), with states that start
# with some of them set.
X87_EXCEPTIONS = 0x003F
X87_CLEARS = (ix.Mnemonic.FNCLEX, ix.Mnemonic.FNINIT)
# The precision control field of the control word, by precision in bits.
PRECISION_CONTROL = {24: 0, 53: 2, 64: 3}

# The stubs' thread, in the first bytes of the data region, below every
# placement (Layout): its one TLS slot (whatever the index), last error and
# id, and the heap the stub calloc and malloc allocate from (the next free
# byte and the end), with the number of allocations left before one fails
# and whether TlsSetValue fails.
TLS, LAST_ERROR, THREAD_ID, HEAP = DATA + 0x10, DATA + 0x14, DATA + 0x18, DATA + 0x1C
HEAP_END, ALLOC_LEFT, TLS_FAILS = DATA + 0x3C, DATA + 0x40, DATA + 0x44
HEAP_SIZE = 0x2000
# Where the heap starts again when it is full (alloc()).
HEAP_START = DATA + 0x5C
# The edge arenas: size, free bytes and flags. Roomy, empty, new (no buffer),
# fixed short and with room, with every flag but fixed, one whose growth is a
# block larger than the stubs' heap gives and one whose growth is a size of
# 2 GiB or more, which realloc cannot give, and one with less than nothing
# free.
ARENA_EDGES = [(0x400, 0x400, 0), (0x400, 0, 0), (0, 0, 0), (0x400, 0x10, 1), (0x400, 0x400, 1), (0x100, 0x20, 0xFE),
               (HEAP_SIZE - ARENA_GROWTH, 0, 0), (0x7FFFFFF0, 0x10, 0), (0x400, -8 & M32, 0)]
# arena-or-null's edge states have no arena once after ARENA_EDGES.
ARENA_KINDS = {"arena": len(ARENA_EDGES), "arena-or-null": len(ARENA_EDGES) + 1, "arena-size": 11}
# The serialisation base class (civ3/include/civ3/engine/dataio.h): its
# FOURCC, its block's size and the block, and a record's header.
DATAIO_SIZE = 0x1C
DATAIO_FOURCC, DATAIO_BYTES, DATAIO_BEGIN = 0x8, 0xC, 0x14
RECORD_HEADER = 8
# The most bytes of a block that the states give one.
DATAIO_BLOCK_MAX = 0x400
# The edge objects: the block's size and whether it has a block. A few
# bytes around a dword, the GAME record's 0x350, none, negative ones (which
# are no record) and one without a block.
DATAIO_EDGES = [(0x10, True), (1, True), (2, True), (3, True), (4, True), (5, True), (8, True), (0x350, True),
                (0, True), (M32, True), (0x80000000, True), (0x10, False)]
# The edge records: the size, the object's plus a delta ("rel") or a size of
# its own ("abs"), and the FOURCC changed in its low or high byte (0 for the
# object's).
RECORD_EDGES = [("rel", 0, 0), ("abs", 0, 0), ("abs", 1, 0), ("rel", -1, 0), ("rel", 1, 0), ("rel", 5, 0),
                ("abs", 0x7FFFFFFF, 0), ("rel", 0, 0x01), ("rel", 0, 0x01000000)]
DATAIO_KINDS = {"dataio": len(DATAIO_EDGES), "dataio-record": len(RECORD_EDGES)}
# A tile's record functions (world.TILE): the vtable slots its upgrade calls
# through, and the edge records: the version in the first, the record whose
# size changes and by how much, the record with another FOURCC, and whether
# the 12 bytes of an older save are before the fourth.
TILE_IO_GUESTS = (("tile_nibble0", 0xC8), ("thiscall1", 0x08), ("thiscall1", 0x0C))
TILE_RECORD_EDGES = ([(v, None, 0, None, False) for v in (6, 0, 1, 2, 3, 4, 5, 7, -1, 0x7F, -0x80)]
                     + [(6, k, d, None, False) for k in range(4) for d in (-1, 1, "empty")]
                     + [(6, None, 0, k, False) for k in range(4)] + [(6, None, 0, None, True)])
# The edge tiles: without an effect, and with one.
TILE_KINDS = {"tile-io": 2, "tile-records": len(TILE_RECORD_EDGES)}
# A player (players.py), with the buffer its write writes, the records its
# read reads and the globals of the save's format and the scenario that it
# sets, which go with it.
PLAYER_KINDS = {"player": len(players.EDGES)}
PLAYER_PARTS = ("player-buffer", "player-records", "player-count")
# A unit's record functions (world.UNIT): the slots of its escorters' vtable
# that they call (write, read, record_size), and the edge units and records.
UNIT_GUESTS = (("dataio_write", 0x08), ("dataio_read", 0x0C), ("record_size", 0x10))
UNIT_KINDS = {"unit": len(objects.UNIT_EDGES), "unit-record": len(objects.UNIT_RECORD_EDGES)}
# A city's record functions (cities.py): the callbacks of its parts' and
# citizens' vtable, write, read and size; the edge cities and records.
CITY_GUESTS = (("record_write", 0x08), ("record_read", 0x0C), ("record_size", 0x10))
CITY_KINDS = {"city": len(cities.CITY_EDGES), "city-records": len(cities.CITY_RECORD_EDGES)}
# Kinds whose edge states combine: a map, an arena, a DataIO object, a tile,
# a player, a unit, a city or a scenario's record (biq.py, rules.py,
# sections.py) with what is around it.
COMBINED_KINDS = MAP_KINDS | ARENA_KINDS | DATAIO_KINDS | TILE_KINDS | PLAYER_KINDS | UNIT_KINDS | CITY_KINDS | \
    biq.KINDS | rules.KINDS | sections.KINDS | player_queries.KINDS | unit_queries.KINDS | city_queries.KINDS | \
    city_turn.KINDS | path_search.KINDS | bombard.KINDS | paths.KINDS | saves.KINDS | autosaves.KINDS | \
    scenario_file.KINDS | hall_of_fame.KINDS | scenario_list.KINDS | startup.KINDS | ini_file.KINDS | file_dialog.KINDS | \
    territory.KINDS | unit_commands.KINDS | unit_move.KINDS | map_generation.KINDS | \
    map_placement.KINDS | map_terrain.KINDS | map_rivers.KINDS | map_scenario.KINDS | replay.KINDS | ui.KINDS | \
    file_browser.KINDS | tile_rules.KINDS | dates.KINDS
# The process's environment blocks, which GetEnvironmentStrings and
# GetEnvironmentStringsW return: the same strings, in bytes and in UTF-16, or
# 0 (environment()).
ENV_A, ENV_W = DATA + 0x48, DATA + 0x4C
# The ANSI and the OEM code page, which GetACP and GetOEMCP return
# (code_pages()).
ACP, OEMCP = DATA + 0x6C, DATA + 0x70
# GetStartupInfoA's STARTUPINFO and GetCommandLineA's command line
# (startup_info(), command_line()).
STARTUP, CMDLINE = DATA + 0x50, DATA + 0x54
# The edge states' numbers of handles a parent passes in the STARTUPINFO
# (None: none), around a block of the C runtime's 32 and its most,
# _NHANDLE_ (0x800), and the numbers of allocations left with each, so
# that _ioinit's later blocks fail too. A failure ends the start-up
# (_amsg_exit, fast_error_exit) but for those blocks, after which the
# environment's copy fails, which _setenvp does not check: none is left
# for after _ioinit's first block (the second of WinMainCRTStartup's).
STARTUP_HANDLES = [None, 0, 1, 32, 33, 64, 65, 0x7FF, 0x800, 0x900, M32]
STARTUP_ALLOCS = [M32, 0, 1]
# Where the stubs of functions that end the process (exit) read, unmapped on
# both sides: the driver compares the states of a run that faults there as
# those of one that returned (driver.cpp, kExit).
EXIT = 0x0E0E0000
# The call log of the Guest functions (record()), next to it: the number of
# calls, an FNV-1a hash of every dword recorded, and the next free dword and
# the end of the log, which keeps the first LOG_SIZE bytes; then where the
# next result in the queue of results is, and the queue's start and end,
# where it wraps around.
LOG_COUNT, LOG_HASH, LOG_PTR, LOG_END, RESULTS = DATA + 0x20, DATA + 0x24, DATA + 0x28, DATA + 0x2C, DATA + 0x30
RESULTS_START, RESULTS_END = DATA + 0x34, DATA + 0x38
LOG_SIZE, RESULTS_SIZE = 0x400, 0x100
# The game popup on a stack that popup_construct's stub was given last, or 0:
# a stub's argument that points into it while its frame lives is logged by
# its offset in it plus POPUP_ARGUMENT (popup_anchored()), which the depths
# of the calls that lead to the stub leave alone, rather than as
# heap.STACK_ARGUMENT, so that a pointer to the wrong member of a popup on
# the stack fails. The stubs of its destructor's last steps drop it. Each
# side keeps its own popup's address, which memory does not compare.
POPUP_ANCHOR = DATA + 0x98
# The list that the choices of SLOT_POPUP_CHOICES were added to, which
# popup_show's stub gives them for only where it is the shown popup's (its
# member at POPUP_CHOICES_AT): a choice added to the wrong member is none of
# the popup's. Each side keeps its own list's address, which memory does not
# compare.
POPUP_CHOICES_LIST, POPUP_CHOICES_AT = DATA + 0xA0, 0x1468
POPUP_SPAN, POPUP_ARGUMENT = 0x26C0, 0x57AD0000
# The hand-written functions that hand-written code passes by their game
# entries (civ3::entries), for code that calls them through the pointer: the
# DCL's callbacks, which compress and decompress give implode and explode.
# The copies of the originals pass their copies' entries instead of the
# game's (gen_funcs.function_info's pointers), and so does hand-written code
# in the tester, whose civ3::entries has them (copy_entries): both sides
# keep the same pointers, and call the original callbacks' copies, whose
# hand-written functions have their own tests.
# And the Civilopedia's order of its entries, which its reading gives qsort
# (recompiled: its copy is the one both sides call).
BY_GAME_ENTRY = ("dcl_read_file", "dcl_write_file", "civilopedia_compare")
# A table of the functions whose game entries the code under test passes for
# others to call (an array's constructor and destructor): (game entry, its
# copy) pairs and a zero, or 0 for none. The array iterators' stubs call the
# copies.
POINTED_TABLE = DATA + 0x74
# The objects that the stubs of a player's new unit and of the game's popup
# give, of a city's world (city_turn.py).
SPAWNED_UNIT, POPUP_FORM, NEAREST_CITY = city_turn.SPAWNED_UNIT, city_turn.POPUP_FORM, city_turn.NEAREST_CITY
NO_OCCUPIERS = city_turn.NO_OCCUPIERS
# The last count of count_units_at's stub, which occupier_at's keeps to
# (0 in every state at its start).
UNITS_COUNTED = DATA + 0x130
SPY_CITIES = city_turn.SPY_CITIES
FNV_BASIS, FNV_PRIME = 0x811C9DC5, 0x01000193
# Results that the queue starts with in the first states, in turn.
RESULT_EDGES = [0, 1, 10, 0xFFFF, M32, 0x80000000]
# Where font_get's stub keeps the font it gives (0x24 bytes, its jgl font
# itself), and the hash of the texts of the context menu's items that its
# stubs add, which memory compares.
FONT, MENU_TEXT_HASH = DATA + 0xC0, DATA + 0xE8
# The table of the return addresses of the indirect calls in an overrides
# test's copies whose callers read the result (answer_sites_table), and its
# mark: a generic callback (CALLBACKS without a declared answer) called from
# one of them faults (GENERIC_CHECK), as its result is the queue's.
ANSWER_SITES, ANSWER_SITES_MARK, ANSWER_SITES_MAGIC = DATA + 0x118, DATA + 0x11C, 0x534E4141
# Where a generic callback reached from such a call reads, unmapped (the
# overrides tests have no demand pages): ANSWER_FAULT plus the call's
# return address's offset in the code, which the report gives as the game
# address of the call (report.answer_site).
ANSWER_FAULT = 0x0E100000
# The citizen that the stub of a city's list's add gives (city_add_citizen),
# whose init is a stub too: room in OUT that no slot has.
CITIZEN = OUT + 0x780
# The pixels that the stub of a jgl surface's LockBits gives (surface_lock_bits).
SURFACE_BITS = OUT + 0x7C0
# The lines of a script's section that the global text reader's stub reads
# (text_read_line's), where a state has one (diplomacy_screen.py's): the
# next of them (NUL-terminated, one after another), how many are left and
# the reader's line, which each read copies the next into, as the game's
# reader reads it into the buffer that prefs_value points to. With no lines
# (none, 0) the stub gives the queue's result.
TEXT_LINES, TEXT_LEFT, TEXT_LINE_AT = DATA + 0xF0, DATA + 0xF4, DATA + 0xF8
# Where a state's world has the game's pictures as its files give them
# (ctx "pcx-reads-hold": the map renderer's art, whose original writes into
# the picture it read unchecked), pcx_read's stub reads them: this slot holds
# PCX_HOLD_MAGIC, which the data region's fill never has.
PCX_HOLD, PCX_HOLD_MAGIC = DATA + 0xFC, 0x444C4F48
# The map's art's picture (map_view.py's art-renderer): the pixels its jgl
# surface gives, and its width and height.
ART_PIXELS, ART_SIZE = DATA + 0xB8, DATA + 0xBC
# The address of the map_zoomed byte, which the map's zoom (map_view.py's
# map-view, the map's slot 0x28, 0x005e0930) reads as the game's does.
MAP_ZOOMED = DATA + 0xB4
# The C runtime's per-thread data block (_tiddata) and rand's state in it.
PTD_SIZE, HOLDRAND = 0x74, 0x14
# The first states of a test with the thread go through: no data block yet,
# then blocks with each of INT32_EDGES as rand's state; each with nothing
# failing, with the first allocation failing, and with TlsSetValue failing.
THREAD_EDGES = 1 + len(INT32_EDGES)
THREAD_STATES = 3 * THREAD_EDGES

# The functions that end the process besides those overrides.toml calls
# noreturn, whose tests' stubs end the state (EXIT): nothing reads a frame
# after them.
ENDS = ("_amsg_exit", "fast_error_exit")


@dataclass(frozen=True)
class Guest:
    """A guest function that the tester maps for the rest of the process, an
    import stub, a game function's stub or a callback: each call is recorded
    (record()), then `body` runs."""
    nargs: int  # stack arguments recorded
    body: tuple[str, ...]
    this: bool = False  # thiscall: ecx is recorded too
    callbacks: tuple[str, ...] = ()  # the CALLBACKS whose labels (C_<name>) the body uses
    # Whether each call is recorded.
    recorded: bool = True
    # Whether it stands for a game function, whose frames or its callees'
    # later code may read (kept.json): where it does, the call log also has
    # the esp it is called with (`depth`), which those frames are below, and
    # the callee-saved registers it saves there (`saves`), which prepare()
    # works out (frame.Exposure).
    game: bool = False
    depth: bool = False
    saves: tuple[str, ...] = ()
    # The stack arguments recorded by their low byte: a flag the function
    # reads as a byte, whose caller leaves what it likes above it.
    bytes: tuple[int, ...] = ()
    # What a game function's stub answers, as the real function can return
    # it (answers.py), checked at its returns; None for one whose callers
    # read no result (check_answers).
    returns: answers.Returns | None = None


# The next result from the queue in eax; the queue wraps around, so that a
# function called more often than it has results (qsort's comparator) still
# gets results that both sides agree on.
RESULT = (f"mov eax, dword ptr [{RESULTS:#x}]", f"add dword ptr [{RESULTS:#x}], 4", "push edx",
          f"mov edx, dword ptr [{RESULTS:#x}]", f"cmp edx, dword ptr [{RESULTS_END:#x}]", "jb 2f",
          f"mov edx, dword ptr [{RESULTS_START:#x}]", f"mov dword ptr [{RESULTS:#x}], edx", "2:", "pop edx",
          "mov eax, dword ptr [eax]")

# A sprite's cut from a surface, after RESULT: success for most of the
# queue's results, which sets the sprite's width and height (+0x18) to the
# cut's (the stack's fourth and fifth arguments), else the failure 3 or 7.
SPRITE_CUT = ("test al, 7", "jz 2f", "push edx", "mov edx, dword ptr [esp+20]", "mov dword ptr [ecx+0x18], edx",
              "mov edx, dword ptr [esp+24]", "mov dword ptr [ecx+0x1c], edx", "pop edx", "xor eax, eax", "jmp 3f",
              "2:", "and eax, 8", "shr eax, 1", "or eax, 3", "3:")

# The stub of a player's name (its formal name, adjective or noun): a text
# of its own in the tester's slots, its letter and a digit by the result, as
# the game's give one of the player's names; each its own, as code may hold
# two of them at once.
PLAYER_NAMES = OUT + 0x190


def player_name(k: int, letter: str, pops: int = 0) -> tuple[str, ...]:
    at = PLAYER_NAMES + 8 * k
    return RESULT + ("and eax, 7", "add eax, 0x30", f"mov byte ptr [{at:#x}], {ord(letter):#x}",
                     f"mov byte ptr [{at + 1:#x}], al", f"mov byte ptr [{at + 2:#x}], 0", f"mov eax, {at:#x}",
                     f"ret {pops}" if pops else "ret")


def world_object(slot: int, otherwise: tuple[str, ...] = ("xor eax, eax",)) -> tuple[str, ...]:
    """Code that loads eax with the object of the world at the tester's
    dword `slot` (a city, a unit, a leader's name), which the worlds that
    have one set; in a state whose world has none, where the dword is the
    data region's random bytes, `otherwise` (none). It keeps every register
    but eax and the flags."""
    return (f"mov eax, dword ptr [{slot:#x}]", f"cmp eax, {answers.STATE_LO:#x}", "jb 88f",
            f"cmp eax, {answers.STATE_HI:#x}", "jb 89f", "88:", *otherwise, "89:")


# A popup's destructor's stub forgets the popup (POPUP_ANCHOR).
DROP_POPUP = (f"cmp ecx, dword ptr [{POPUP_ANCHOR:#x}]", "jne 3f", f"mov dword ptr [{POPUP_ANCHOR:#x}], 0", "3:")

# The AI's choice of a city of the player its argument names, as its
# choices of a city to spread propaganda in and to sabotage make one: one of
# that player's cities (city_turn.SPY_CITIES) by the result, or -1 for none.
AI_SPY_TARGET = (
    "push ebx", "push esi", "push edi", "push edx", f"mov esi, dword ptr [{SPY_CITIES:#x}]",
    "mov edi, dword ptr [esp+0x14]", "xor ebx, ebx", "mov ecx, dword ptr [esi]", "lea edx, [esi+4]",
    "3:", "test ecx, ecx", "jz 4f", "cmp dword ptr [edx+4], edi", "jne 5f", "inc ebx", "5:", "add edx, 8",
    "dec ecx", "jmp 3b",
    "4:", "inc ebx", "xor edx, edx", "div ebx", "dec ebx", "cmp edx, ebx", "jae 7f",
    "mov ecx, dword ptr [esi]", "add esi, 4",
    "6:", "cmp dword ptr [esi+4], edi", "jne 8f", "test edx, edx", "jz 9f", "dec edx", "8:", "add esi, 8",
    "dec ecx", "jnz 6b",
    "7:", "or eax, -1", "jmp 3f",
    "9:", "mov eax, dword ptr [esi]",
    "3:", "pop edx", "pop edi", "pop esi", "pop ebx", "ret 4")


def copy_out(data: bytes, buf: int, size: int) -> tuple[str, ...]:
    """Code that copies `data` to the buffer at [esp+buf] of no more than
    [esp+size] bytes (a stdcall stub's arguments), and returns in eax the
    bytes it copied. It keeps every register but eax, ecx, edx and the
    flags."""
    out = ["push edi", f"mov edi, dword ptr [esp+{buf + 4}]", f"mov ecx, dword ptr [esp+{size + 4}]", "xor eax, eax"]
    for b in data:
        out += ["cmp eax, ecx", "jae 5f", f"mov byte ptr [edi+eax], {b:#x}", "inc eax"]
    return tuple(out + ["5:", "pop edi"])


def counted(wide: bool, string: int, count: int) -> tuple[str, ...]:
    """Code that loads esi with the string at [esp+string] and ecx with its
    count at [esp+count], in bytes or (`wide`) 16-bit units, where -1 is its
    length with the terminator, as Windows' national language functions
    take them."""
    unit = "word" if wide else "byte"
    scale = "*2" if wide else ""
    return (f"mov esi, dword ptr [esp+{string}]", f"mov ecx, dword ptr [esp+{count}]", "cmp ecx, -1", "jne 31f",
            "xor ecx, ecx", "30:", f"cmp {unit} ptr [esi+ecx{scale}], 0", "lea ecx, [ecx+1]", "jne 30b", "31:")


def nls_copy(wide_in: bool, wide_out: bool, cch: int, nargs: int, sortkey: int | None = None,
             fails: bool = True) -> tuple[str, ...]:
    """The body of a conversion or mapping with the arguments (..., src,
    cch, dst, cchDst) at [esp+cch-4] on (MultiByteToWideChar, LCMapStringA
    and LCMapStringW): it fails when the queue's next result is 0 (the queue
    gives each first state's), or for a count of 0 or below; otherwise it
    gives the count, with cchDst 0 the count needed, with a cchDst below it
    0, and else copies the units as they are (bytes to words, for a sort
    key of LCMapStringW, where the flags' byte at [esp+sortkey] has
    LCMAP_SORTKEY, words to bytes). Without `fails`, the queue's result
    is taken but never fails it, as Windows' doesn't for valid arguments."""
    unit_in, step_in = ("word", 2) if wide_in else ("byte", 1)
    copy = [f"movzx edx, {unit_in} ptr [esi]", f"add esi, {step_in}"]
    words = ["mov word ptr [edi], dx", "add edi, 2"]
    byte_ = ["mov byte ptr [edi], dl", "inc edi"]
    out = list(RESULT) + ([] if fails else ["mov eax, 1"]) + ["test eax, eax", "jz 39f", "push esi", "push edi"]
    out += counted(wide_in, cch + 4, cch + 8)
    out += ["xor eax, eax", "test ecx, ecx", "jle 38f", "mov eax, ecx", f"mov edx, dword ptr [esp+{cch + 16}]",
            "test edx, edx", "jz 38f", "cmp edx, ecx", "jb 37f", f"mov edi, dword ptr [esp+{cch + 12}]"]
    if sortkey is not None:
        out += [f"test byte ptr [esp+{sortkey + 8}], 4", "jz 32f", "33:"] + copy + byte_ + \
            ["dec ecx", "jnz 33b", "jmp 38f"]
    out += ["32:"] + copy + (words if wide_out else byte_) + ["dec ecx", "jnz 32b", "jmp 38f"]
    return tuple(out + ["37:", "xor eax, eax", "38:", "pop edi", "pop esi", "39:", f"ret {4 * nargs}"])


def string_type(wide: bool, src: int, nargs: int, fails: bool = True) -> tuple[str, ...]:
    """GetStringTypeW(info, src, cch, types) or GetStringTypeA(lcid, info,
    src, cch, types), src at [esp+src]: it fails when the queue's next result
    is 0 or for a count of 0 or below, else gives each unit the type of its
    low two bits (C1_UPPER, C1_LOWER, both or neither), and 1."""
    unit, step = ("word", 2) if wide else ("byte", 1)
    return tuple(list(RESULT) + ([] if fails else ["mov eax, 1"]) + ["test eax, eax", "jz 39f", "push esi", "push edi"]
                 + list(counted(wide, src + 8, src + 12))
                 + ["xor eax, eax", "test ecx, ecx", "jle 38f", f"mov edi, dword ptr [esp+{src + 16}]",
                    "32:", f"movzx edx, {unit} ptr [esi]", "and edx, 3", "mov word ptr [edi], dx", f"add esi, {step}",
                    "add edi, 2", "dec ecx", "jnz 32b", "mov eax, 1",
                    "38:", "pop edi", "pop esi", "39:", f"ret {4 * nargs}"])


def compare_string(wide: bool) -> tuple[str, ...]:
    """CompareStringW or CompareStringA(lcid, flags, s1, n1, s2, n2): it
    fails when the queue's next result is 0 or for a count below -1, else
    compares the units with ASCII letters in either case equal, the shorter
    string first: CSTR_LESS_THAN, CSTR_EQUAL or CSTR_GREATER_THAN."""
    unit, step = ("word", 2) if wide else ("byte", 1)
    scale = "*2" if wide else ""

    def length(reg: str, string: int, count: int, back: int) -> list[str]:
        # The count, or for -1 the length without the terminator.
        return [f"mov {reg}, dword ptr [esp+{count}]", "cmp " + reg + ", -1", f"jne {back + 1}f",
                f"mov eax, dword ptr [esp+{string}]", f"xor {reg}, {reg}",
                f"{back}:", f"cmp {unit} ptr [eax+{reg}{scale}], 0", f"je {back + 1}f", f"inc {reg}", f"jmp {back}b",
                f"{back + 1}:"]

    def fold(reg: str, done: int) -> list[str]:
        return [f"cmp {reg}, 0x41", f"jb {done}f", f"cmp {reg}, 0x5a", f"ja {done}f", f"add {reg}, 0x20", f"{done}:"]

    # After the three pushes the arguments are at esp+16.
    return tuple(list(RESULT) + ["test eax, eax", "jz 39f", "push esi", "push edi", "push ebx"]
                 + length("ecx", 24, 28, 30) + length("edx", 32, 36, 32)
                 + ["xor eax, eax", "test ecx, ecx", "jl 38f", "test edx, edx", "jl 38f",
                    "mov esi, dword ptr [esp+24]", "mov edi, dword ptr [esp+32]",
                    "34:", "test ecx, ecx", "jz 35f", "test edx, edx", "jz 36f", "push ecx", "push edx",
                    f"movzx eax, {unit} ptr [esi]", f"movzx ebx, {unit} ptr [edi]"] + fold("eax", 40) + fold("ebx", 41)
                 + ["pop edx", "pop ecx", "cmp eax, ebx", "jb 37f", "ja 36f", f"add esi, {step}", f"add edi, {step}",
                    "dec ecx", "dec edx", "jmp 34b",
                    "35:", "mov eax, 2", "test edx, edx", "jz 38f",
                    "37:", "mov eax, 1", "jmp 38f",
                    "36:", "mov eax, 3",
                    "38:", "pop ebx", "pop edi", "pop esi", "39:", "ret 24"])


def cp_info() -> tuple[str, ...]:
    """GetCPInfo(cp, info): it fails when the queue's next result is 0,
    else gives a CPINFO with the default character '?' and, for the code
    pages of LEAD_BYTES, a MaxCharSize of 2 and their lead bytes, for others
    1 and none, and 1."""
    out = list(RESULT) + ["test eax, eax", "jz 39f", "push edi", "mov edi, dword ptr [esp+12]",
                          "mov ecx, dword ptr [esp+8]", "mov dword ptr [edi], 1", "mov dword ptr [edi+4], 0x3f",
                          "mov dword ptr [edi+8], 0", "mov dword ptr [edi+12], 0", "mov word ptr [edi+16], 0"]
    for k, (cp, lead) in enumerate(LEAD_BYTES.items()):
        out += [f"cmp ecx, {cp}", f"jne {50 + k}f", "mov dword ptr [edi], 2"]
        out += [f"mov byte ptr [edi+{6 + i}], {b:#x}" for i, b in enumerate(lead)]
        out += ["jmp 38f", f"{50 + k}:"]
    return tuple(out + ["38:", "mov eax, 1", "pop edi", "39:", "ret 8"])


def set_current_directory() -> tuple[str, ...]:
    """SetCurrentDirectoryA's body (IMPORT_STUBS): the path after the current
    directory, its drive or as it is, then its components in place, "."
    dropped and ".." taking the one before it away, each after a '\\'."""
    # The path is resolved in the stub's own frame, which nothing compares.
    tmp = "ebp"
    return (
        "push ebx", "push esi", "push edi", "push ebp", "sub esp, 0x220", "mov ebp, esp",
        f"cmp dword ptr [{files.CWD_MARK:#x}], {files.CWD_MAGIC:#x}", "jne 90f",
        f"mov ebx, dword ptr [{files.CWD_PTR:#x}]", "mov edi, ebp", "mov esi, dword ptr [ebp+0x234]",
        "mov al, byte ptr [esi]", "test al, al", "jz 10f", "cmp byte ptr [esi+1], 0x3a", "je 20f",
        "cmp al, 0x5c", "je 30f",
        # A relative path: the current directory, a '\\' and the path.
        "10:", "push esi", "mov esi, ebx", "11:", "lodsb", "stosb", "test al, al", "jnz 11b",
        "mov byte ptr [edi-1], 0x5c", "pop esi", "jmp 20f",
        # One from the root: the current directory's drive and the path.
        "30:", "mov ax, word ptr [ebx]", "mov word ptr [edi], ax", "add edi, 2",
        "20:", "lodsb", "stosb", "test al, al", "jnz 20b",
        # The components after the drive, each found to its end (edx).
        f"mov esi, {tmp}", "lea edi, [esi+2]", "add esi, 2",
        "40:", "mov al, byte ptr [esi]", "cmp al, 0x5c", "jne 41f", "inc esi", "jmp 40b",
        "41:", "test al, al", "jz 50f", "mov edx, esi",
        "42:", "mov al, byte ptr [edx]", "test al, al", "jz 43f", "cmp al, 0x5c", "je 43f", "inc edx", "jmp 42b",
        "43:", "mov ecx, edx", "sub ecx, esi", "cmp ecx, 1", "jne 44f", "cmp byte ptr [esi], 0x2e", "je 48f",
        "44:", "cmp ecx, 2", "jne 46f", "cmp word ptr [esi], 0x2e2e", "jne 46f",
        f"mov eax, {tmp}", "add eax, 2",
        "45:", "cmp edi, eax", "jbe 48f", "dec edi", "cmp byte ptr [edi], 0x5c", "jne 45b", "jmp 48f",
        "46:", "mov byte ptr [edi], 0x5c", "inc edi",
        "47:", "mov al, byte ptr [esi]", "mov byte ptr [edi], al", "inc esi", "inc edi", "dec ecx", "jnz 47b",
        "48:", "mov esi, edx", "jmp 40b",
        # The root's '\\' where no component is left, then the length.
        "50:", f"mov eax, {tmp}", "add eax, 2", "cmp edi, eax", "jne 51f", "mov byte ptr [edi], 0x5c", "inc edi",
        "51:", "mov byte ptr [edi], 0", f"sub edi, {tmp}", f"cmp edi, {file_browser.FOLDER_MAX:#x}", "ja 80f",
        f"mov esi, {tmp}", "mov edi, ebx", "52:", "lodsb", "stosb", "test al, al", "jnz 52b",
        "90:", "mov eax, 1", "jmp 99f",
        "80:", "xor eax, eax",
        "99:", "add esp, 0x220", "pop ebp", "pop edi", "pop esi", "pop ebx", "ret 4")


# Win32 functions, by name. TlsGetValue clears the last error, as Windows'
# does (the C runtime saves and restores it around the call).
IMPORT_STUBS = {
    # Not logged: the originals ask it after the file functions fail, and the
    # platform's file API, which hand-written code calls instead, has no last
    # error (files.PLATFORM_STUBS). The calls that read the last error show
    # what they make of it.
    "GetLastError": Guest(0, (f"mov eax, dword ptr [{LAST_ERROR:#x}]", "ret"), recorded=False),
    "SetLastError": Guest(1, ("mov eax, dword ptr [esp+4]", f"mov dword ptr [{LAST_ERROR:#x}], eax", "ret 4")),
    "TlsGetValue": Guest(1, (f"mov dword ptr [{LAST_ERROR:#x}], 0", f"mov eax, dword ptr [{TLS:#x}]", "ret 4")),
    "TlsSetValue": Guest(2, ("xor eax, eax", f"cmp dword ptr [{TLS_FAILS:#x}], eax", "jne 3f",
                             "mov eax, dword ptr [esp+8]", f"mov dword ptr [{TLS:#x}], eax", "mov eax, 1", "3:",
                             "ret 8")),
    "GetCurrentThreadId": Guest(0, (f"mov eax, dword ptr [{THREAD_ID:#x}]", "ret")),
    # An index, or TLS_OUT_OF_INDEXES among the edge results.
    "TlsAlloc": Guest(0, RESULT + ("ret",)),
    # These return nothing: eax is whatever the HLE leaves, which a caller
    # may pass on as its own result.
    "InitializeCriticalSection": Guest(1, RESULT + ("ret 4",)),
    "EnterCriticalSection": Guest(1, RESULT + ("ret 4",)),
    "LeaveCriticalSection": Guest(1, RESULT + ("ret 4",)),
    "GetModuleHandleA": Guest(1, RESULT + ("ret 4",)),
    # The program's path, as much of it as fits, and its length.
    "GetModuleFileNameA": Guest(3, copy_out(b"C:\\Civ 3\\civ3.exe\0", 8, 12) + ("ret 12",)),
    "GetEnvironmentStrings": Guest(0, (f"mov eax, dword ptr [{ENV_A:#x}]", "ret")),
    "GetEnvironmentStringsW": Guest(0, (f"mov eax, dword ptr [{ENV_W:#x}]", "ret")),
    "FreeEnvironmentStringsA": Guest(1, RESULT + ("ret 4",)),
    "FreeEnvironmentStringsW": Guest(1, RESULT + ("ret 4",)),
    # The size or length the queue gives, without converting.
    "WideCharToMultiByte": Guest(8, RESULT + ("ret 32",)),
    "GetVersion": Guest(0, RESULT + ("ret",)),
    "GetCommandLineA": Guest(0, (f"mov eax, dword ptr [{CMDLINE:#x}]", "ret")),
    "GetStartupInfoA": Guest(1, ("push esi", "push edi", f"mov esi, dword ptr [{STARTUP:#x}]",
                                 "mov edi, dword ptr [esp+12]", "mov ecx, 0x11", "rep movsd", "pop edi", "pop esi",
                                 "ret 4")),
    # Two results of the queue as the FILETIME.
    "GetSystemTimeAsFileTime": Guest(1, ("push edx", "mov edx, dword ptr [esp+8]") + RESULT
                                     + ("mov dword ptr [edx], eax",) + RESULT + ("mov dword ptr [edx+4], eax",
                                                                                 "pop edx", "ret 4")),
    "GetStdHandle": Guest(1, RESULT + ("ret 4",)),
    "SetHandleCount": Guest(1, RESULT + ("ret 4",)),
    "UnhandledExceptionFilter": Guest(1, RESULT + ("ret 4",)),
    # OK, or what the queue gives.
    "MessageBoxA": Guest(4, RESULT + ("ret 16",)),
    "OutputDebugStringA": Guest(1, RESULT + ("ret 4",)),
    # The FOURCC that the queue gives.
    "mmioStringToFOURCCA": Guest(2, RESULT + ("ret 8",)),
    # The time in milliseconds that the queue gives.
    "timeGetTime": Guest(0, RESULT + ("ret",)),
    "Sleep": Guest(1, RESULT + ("ret 4",)),
    # A key's state that the queue gives.
    "GetKeyState": Guest(1, RESULT + ("ret 4",)),
    "GetAsyncKeyState": Guest(1, RESULT + ("ret 4",)),
    # No procedure (a zero result), or one that takes a dword.
    "GetProcAddress": Guest(2, RESULT + ("test eax, eax", "jz 3f", "mov eax, offset C_stdcall1", "3:", "ret 8"),
                            callbacks=("stdcall1",)),
    # Returns, as a handler that continues execution would make it.
    "RaiseException": Guest(4, RESULT + ("ret 16",)),
    # Ends the process, as the stubs of exit do (EXIT); TerminateProcess
    # only the current one (GetCurrentProcess's -1, one of its results),
    # and otherwise returns what the queue gives. The load's result is
    # returned, so that the lifter does not drop it as dead.
    "ExitProcess": Guest(1, (f"mov eax, dword ptr [{EXIT:#x}]", "ret 4")),
    "TerminateProcess": Guest(2, ("cmp dword ptr [esp+4], -1", "jne 3f", f"mov eax, dword ptr [{EXIT:#x}]", "ret 8",
                                  "3:") + RESULT + ("ret 8",)),
    "GetCurrentProcess": Guest(0, RESULT + ("ret",)),
    # A module handle or none (0).
    "LoadLibraryA": Guest(1, RESULT + ("ret 4",)),
    "DeleteCriticalSection": Guest(1, RESULT + ("ret 4",)),
    # The count after the change (wctomb's and mbtowc's locale read lock).
    "InterlockedIncrement": Guest(1, ("mov ecx, dword ptr [esp+4]", "mov eax, 1", "lock xadd dword ptr [ecx], eax",
                                      "inc eax", "ret 4")),
    "InterlockedDecrement": Guest(1, ("mov ecx, dword ptr [esp+4]", "mov eax, -1", "lock xadd dword ptr [ecx], eax",
                                      "dec eax", "ret 4")),
    # The code pages and the national language support (code_pages(),
    # cp_info(), nls_copy(), string_type(), compare_string()).
    "GetACP": Guest(0, (f"mov eax, dword ptr [{ACP:#x}]", "ret")),
    "GetOEMCP": Guest(0, (f"mov eax, dword ptr [{OEMCP:#x}]", "ret")),
    "GetCPInfo": Guest(2, cp_info()),
    # MultiByteToWideChar(cp, flags, src, cb, dst, cch).
    "MultiByteToWideChar": Guest(6, nls_copy(False, True, 16, 6)),
    # LCMapStringA and LCMapStringW(lcid, flags, src, cch, dst, cchDst).
    "LCMapStringA": Guest(6, nls_copy(False, False, 16, 6)),
    "LCMapStringW": Guest(6, nls_copy(True, True, 16, 6, sortkey=9)),
    "GetStringTypeW": Guest(4, string_type(True, 8, 4)),
    "GetStringTypeA": Guest(5, string_type(False, 12, 5)),
    "CompareStringA": Guest(6, compare_string(False)),
    "CompareStringW": Guest(6, compare_string(True)),
    "SetEnvironmentVariableA": Guest(2, RESULT + ("ret 8",)),
    # The cursor a save and a load show, the clock their play time counts,
    # and a GUID of four results.
    "GetCursor": Guest(0, RESULT + ("ret",)),
    "LoadCursorA": Guest(2, RESULT + ("ret 8",)),
    "SetCursor": Guest(1, RESULT + ("ret 4",)),
    "ReleaseCapture": Guest(0, RESULT + ("ret",)),
    # A message posted to a window: a key the advisors were left with.
    "PostMessageA": Guest(4, RESULT + ("ret 16",)),
    # The screen's shake drawn on itself (screen_shake), the animator's
    # changed rectangles joined, as far as memory shows the same on both
    # sides, and its clock, two results as the LARGE_INTEGER.
    "StretchBlt": Guest(11, RESULT + ("ret 44",)),
    "UnionRect": Guest(3, RESULT + ("ret 12",)),
    "QueryPerformanceCounter": Guest(1, ("push edx", "mov edx, dword ptr [esp+8]") + RESULT
                                     + ("mov dword ptr [edx], eax",) + RESULT + ("mov dword ptr [edx+4], eax",
                                                                                 "pop edx", "ret 4")),
    "GetTickCount": Guest(0, RESULT + ("ret",)),
    "CoCreateGuid": Guest(1, ("push edi", "mov edi, dword ptr [esp+8]")
                          + sum((RESULT + (f"mov dword ptr [edi+{4 * k}], eax",) for k in range(4)), ())
                          + ("xor eax, eax", "pop edi", "ret 4")),
    # lstrcpynA(dst, src, n): at most n - 1 bytes and a NUL, as the HLE's;
    # dst. Not logged: hand-written code copies the string itself, which
    # memory shows.
    # CharUpperA(s): s's ASCII letters in upper case, in place; s. Both sides
    # call it, so its case mapping need not be the HLE's code page 1252.
    # GetCurrentDirectoryA(size, buffer): the current directory where the
    # stubs keep one (files.CWD_PTR, the file browser's folder), else the
    # game's folder, as the platform names it (ini_file.GAME_FOLDER), where
    # it fits, and its length, else the size it needs. Not logged:
    # hand-written code takes the platform's name for it, or the browser's.
    "GetCurrentDirectoryA": Guest(2, (f"cmp dword ptr [{files.CWD_MARK:#x}], {files.CWD_MAGIC:#x}", "jne 5f",
                                      f"mov ecx, dword ptr [{files.CWD_PTR:#x}]",
                                      "mov eax, ecx", "3:", "cmp byte ptr [eax], 0", "je 4f", "inc eax", "jmp 3b",
                                      "4:", "sub eax, ecx", "inc eax", "cmp dword ptr [esp+4], eax", "jb 9f",
                                      "push esi", "push edi", "mov esi, ecx", "mov edi, dword ptr [esp+16]",
                                      "mov ecx, eax", "rep movsb", "pop edi", "pop esi", "dec eax", "jmp 9f",
                                      "5:", f"mov eax, {len(ini_file.GAME_FOLDER) + 1}", "cmp dword ptr [esp+4], eax",
                                      "jb 9f", "push edi", "mov edi, dword ptr [esp+12]") +
                                  tuple(f"mov byte ptr [edi+{i}], {b:#x}" for i, b in enumerate(ini_file.GAME_FOLDER + b"\0")) +
                                  (f"mov eax, {len(ini_file.GAME_FOLDER)}", "pop edi", "9:", "ret 8"), recorded=False),
    # SetCurrentDirectoryA(path): where the stubs keep a current directory,
    # the path resolved from it as Windows resolves one (platform::path,
    # without the dots and spaces that end a component, which the file
    # browser's tests do not give it), in its own frame, and
    # set where it is at most file_browser.FOLDER_MAX bytes (every folder is
    # there: the file system has none of its own); 1, or 0 for one too long.
    # Not logged: the hand-written browser keeps its folder itself.
    "SetCurrentDirectoryA": Guest(1, set_current_directory(), recorded=False),
    "GetSaveFileNameA": Guest(1, file_dialog.stub(), recorded=False),
    "GetOpenFileNameA": Guest(1, file_dialog.stub(), recorded=False),
    "CharUpperA": Guest(1, ("mov eax, dword ptr [esp+4]", "push eax", "3:", "mov cl, byte ptr [eax]", "test cl, cl",
                            "jz 4f", "cmp cl, 0x61", "jb 5f", "cmp cl, 0x7a", "ja 5f", "sub cl, 0x20",
                            "mov byte ptr [eax], cl", "5:", "inc eax", "jmp 3b", "4:", "pop eax", "ret 4")),
    "lstrcpynA": Guest(3, ("push esi", "push edi", "mov edi, dword ptr [esp+12]", "mov esi, dword ptr [esp+16]",
                           "mov ecx, dword ptr [esp+20]", "mov eax, edi", "test ecx, ecx", "jz 5f",
                           "3:", "dec ecx", "jz 4f", "mov dl, byte ptr [esi]", "test dl, dl", "jz 4f",
                           "mov byte ptr [edi], dl", "inc esi", "inc edi", "jmp 3b",
                           "4:", "mov byte ptr [edi], 0", "5:", "pop edi", "pop esi", "ret 12"), recorded=False),
} | {name: Guest(nargs, body, recorded=name not in files.PLATFORM_STUBS)
     for name, (body, nargs) in files.stub_bodies(LAST_ERROR, RESULT).items()}
# The C runtime's locale locks, which it takes only outside the C locale,
# which the game never leaves (civ3/crt/c_locale.h): the states keep the C
# locale, so no test calls them, and one that did would fail against a
# hand-written function, which has no such path, by the call log.
LOCALE_LOCKS = {name: Guest(1, ("xor eax, eax", "ret 4"))
                for name in ("EnterCriticalSection", "LeaveCriticalSection", "InterlockedIncrement",
                             "InterlockedDecrement")}


def lock_race(places: dict[str, int]) -> Guest:
    """EnterCriticalSection for _lock's tests: on entering the lock-table
    lock (the C runtime's lock 0x11), now and then (an odd result) it fills
    every empty entry of the lock table, as if other threads had made their
    locks' critical sections meanwhile, so that _lock frees the one it
    allocated."""
    table = places["_locktable"]
    return Guest(1, RESULT + (
        "push ecx", "push edx", "mov edx, dword ptr [esp+12]", f"cmp edx, dword ptr [{table + 4 * 0x11:#x}]",
        "jne 5f", "test al, 1", "jz 5f", "xor ecx, ecx", "6:", f"cmp dword ptr [{table:#x}+ecx*4], 0", "jne 7f",
        f"mov dword ptr [{table:#x}+ecx*4], eax", "7:", "inc ecx", "cmp ecx, 0x30", "jb 6b", "5:", "pop edx",
        "pop ecx", "ret 4"))


# The parts of the process that make_args sets up, for the stubs that read
# them.
# The file system and the stdio world over it (files.py) are there for the
# stubs of the file functions but GetFileType, which _ioinit asks of the
# standard handles too, and SetStdHandle.
PROCESS = {"environment": {"GetEnvironmentStrings", "GetEnvironmentStringsW"}, "startup": {"GetStartupInfoA"},
           "command-line": {"GetCommandLineA"}, "code-page": {"GetACP", "GetOEMCP"},
           "files": set(files.stub_bodies(0, ())) - {"SetStdHandle", "GetFileType"}}


# Imports stubbed otherwise for some overrides' tests, by the override's
# name, as the stub or as a function of the places of the named globals
# (civ3_names.h) that makes it: _lock's EnterCriticalSection, and the
# locale locks of the C runtime's character functions, so that a copy of
# another function that takes those is refused rather than stubbed
# unawares.
TEST_IMPORT_STUBS = {
    # The FLC decoder's test (flc.py), the text test (text.py) and the pcx
    # test (pcx.py) find their files by their whole paths, along the search
    # path, which the platform's attributes tell the hand-written one.
    "flc": {name: Guest(nargs, body, recorded=False)
            for name, (body, nargs) in text_files.import_stub_bodies(LAST_ERROR).items()},
    # The heap's test (heap.py) has a process heap and address space of its
    # own.
    "heap": heap.import_stubs(),
    "text": {name: Guest(nargs, body, recorded=False)
             for name, (body, nargs) in text_files.import_stub_bodies(LAST_ERROR).items()},
    "pcx": {name: Guest(nargs, body, recorded=False)
            for name, (body, nargs) in text_files.import_stub_bodies(LAST_ERROR).items()},
    "_lock": {"EnterCriticalSection": lock_race},
    # And a load, which maps its file along the search path.
    "load_game": {name: Guest(nargs, body, recorded=False)
                  for name, (body, nargs) in text_files.import_stub_bodies(LAST_ERROR).items()},
    # PtInRect(rect, point by value) as Windows answers it: whether the point
    # is in the rectangle, its right and bottom edges out.
    "city_form_mouse_move": {"PtInRect": Guest(3, (
        "mov eax, dword ptr [esp+4]", "mov ecx, dword ptr [esp+8]", "cmp ecx, dword ptr [eax]", "jl 1f",
        "cmp ecx, dword ptr [eax+8]", "jge 1f", "mov ecx, dword ptr [esp+12]", "cmp ecx, dword ptr [eax+4]", "jl 1f",
        "cmp ecx, dword ptr [eax+12]", "jge 1f", "mov eax, 1", "ret 12", "1:", "xor eax, eax", "ret 12"))},
    # And the city screen's art, which resolves its pictures and labels
    # along it.
    "city_form_load_art": {name: Guest(nargs, body, recorded=False)
                           for name, (body, nargs) in text_files.import_stub_bodies(LAST_ERROR).items()},
} | {name: LOCALE_LOCKS for name in ("toupper", "tolower", "_strupr", "_strnicmp", "_stricmp")}
# The advisors' screens read their labels along the search path too, and
# the AI's words on the diplomacy screen their script.
TEST_IMPORT_STUBS |= {test: {name: Guest(nargs, body, recorded=False)
                             for name, (body, nargs) in text_files.import_stub_bodies(LAST_ERROR).items()}
                      for test in ("trade_advisor_show", "science_advisor_show", "culture_advisor_show",
                                   "domestic_advisor_show", "military_advisor_show", "foreign_advisor_show",
                                   "advisor_advice", "advisor_quip", "foreign_advisor_word",
                                   "diplomacy_form_print_ai_message", "game_start", "civilopedia_read",
                                   "civilopedia_show", "world_setup_load_art", "player_setup_load_art",
                                   "title_load_art")}
# The single-byte case tables' set-up (setSBUpLow) maps the code page's
# 256 bytes, which Windows does for a code page GetCPInfo gave: its
# mappings and types never fail (the C runtime's own tests fail them).
TEST_IMPORT_STUBS["setSBUpLow"] = {
    "MultiByteToWideChar": Guest(6, nls_copy(False, True, 16, 6, fails=False)),
    "WideCharToMultiByte": Guest(8, nls_copy(True, False, 16, 8, fails=False)),
    "LCMapStringA": Guest(6, nls_copy(False, False, 16, 6, fails=False)),
    "LCMapStringW": Guest(6, nls_copy(True, True, 16, 6, sortkey=9, fails=False)),
    "GetStringTypeW": Guest(4, string_type(True, 8, 4, fails=False)),
    "GetStringTypeA": Guest(5, string_type(False, 12, 5, fails=False))}
# The campaigns' record's tests (hall_of_fame.py) list a folder with
# FindFirstFileA's wildcards, as the platform's directory search does, and
# find files along the search path, as the platform's attributes tell the
# hand-written one, as the text test's stubs do: a pattern without a
# wildcard takes the text test's stubs, whose FindClose of that search does
# nothing, and one with them files.py's.
def find_either() -> dict[str, Guest]:
    generic = files.stub_bodies(LAST_ERROR, RESULT)
    whole = text_files.import_stub_bodies(LAST_ERROR)
    first = ("push eax", "mov eax, dword ptr [esp+8]", "91:", "mov dl, byte ptr [eax]", "test dl, dl", "jz 92f",
             "inc eax", "cmp dl, 0x2a", "je 93f", "cmp dl, 0x3f", "je 93f", "jmp 91b", "92:", "pop eax") + \
        whole["FindFirstFileA"][0] + ("93:", "pop eax") + generic["FindFirstFileA"][0]
    close = ("cmp dword ptr [esp+4], 0x5a5a", "jne 93f", "mov eax, 1", "ret 4", "93:") + generic["FindClose"][0]
    return {"FindFirstFileA": Guest(2, first, recorded=False), "FindClose": Guest(1, close, recorded=False)}


TEST_IMPORT_STUBS |= {test: find_either() for test in ("campaign_record_construct", "campaign_record_create",
                                                       "campaign_record_reload", "campaign_record_add",
                                                       "campaign_screen_init")}
# The tests whose copies read GOG's folders from the registry (registry()).
TEST_IMPORT_STUBS |= {test: {n: (lambda places, n=n: registry(places)[n])
                             for n in ("RegOpenKeyExA", "RegQueryValueExA", "RegCloseKey")}
                      for test in ("civ3_folder", "ptw_folder", "scenario_civ3_folder", "scenario_ptw_folder",
                                   "scenario_find_folder", "scenario_resolve", "scenario_lists_fill",
                                   "scenario_screen_list", "scenario_screen_choose")}
# min_install's copy reads Min_Install, which the HLE's registry has no value
# of (hle/src/services.cpp): the key opens, the value is not found.
TEST_IMPORT_STUBS["min_install"] = {
    "RegOpenKeyExA": Guest(5, ("mov eax, dword ptr [esp+8]", "mov ecx, dword ptr [esp+20]",
                               "mov dword ptr [ecx], eax", "xor eax, eax", "ret 20"), recorded=False),
    "RegQueryValueExA": Guest(6, ("mov eax, 2", "ret 24"), recorded=False),
    "RegCloseKey": Guest(1, ("xor eax, eax", "ret 4"), recorded=False),
}
# The terrain's fixes' clock (map_terrain.py): a year of today's, 2003 on,
# as every game's is, so that its Extras chore runs (docs/re/map.md, "The
# land's terrain").
TEST_IMPORT_STUBS["map_fix_terrain"] = {
    "GetLocalTime": Guest(1, ("mov eax, dword ptr [esp+4]", "mov word ptr [eax], 2026", "ret 4")),
}
# Guest functions that arguments and globals point to (callback:<name>), by
# calling convention: they return the next result. compare(a, b) is a
# comparator (qsort's) that orders elements by their first byte, unsigned,
# so that sorted, reversed and equal elements behave as with a real one.
CALLBACKS = {
    "cdecl0": Guest(0, RESULT + ("ret",)),
    "cdecl1": Guest(1, RESULT + ("ret",)),
    "cdecl2": Guest(2, RESULT + ("ret",)),
    "stdcall0": Guest(0, RESULT + ("ret",)),
    "stdcall1": Guest(1, RESULT + ("ret 4",)),
    "stdcall3": Guest(3, RESULT + ("ret 12",)),
    "stdcall4": Guest(4, RESULT + ("ret 16",)),
    "thiscall0": Guest(0, RESULT + ("ret",), this=True),
    "thiscall1": Guest(1, RESULT + ("ret 4",), this=True),
    "thiscall2": Guest(2, RESULT + ("ret 8",), this=True),
    "thiscall3": Guest(3, RESULT + ("ret 12",), this=True),
    "thiscall4": Guest(4, RESULT + ("ret 16",), this=True),
    "thiscall5": Guest(5, RESULT + ("ret 20",), this=True),
    "thiscall6": Guest(6, RESULT + ("ret 24",), this=True),
    # A popup's text, its vtable's slot 0x170 (script, key, a, b, flags, c),
    # which the stubs of popup_set_text_key and popup_form_set_text call too:
    # the releases' compilers inline those wrappers in different places.
    "popup_text": Guest(6, RESULT + ("ret 24",), this=True),
    "thiscall7": Guest(7, RESULT + ("ret 28",), this=True),
    "thiscall8": Guest(8, RESULT + ("ret 32",), this=True),
    "thiscall10": Guest(10, RESULT + ("ret 40",), this=True),
    # The jgl object's window handle, size and pixel format (its slots 0x20,
    # 0xa8, 0xac and 0xb4, docs/re/jgl.md), and a jgl surface's colour key,
    # width and height (its slots 0xc0, 0xd8 and 0xdc).
    "jgl_hwnd": Guest(0, RESULT + ("ret",), this=True),
    "jgl_width": Guest(0, RESULT + ("ret",), this=True),
    "jgl_height": Guest(0, RESULT + ("ret",), this=True),
    "jgl_is_rgb565": Guest(0, RESULT + ("ret",), this=True),
    "surface_color_key": Guest(0, RESULT + ("ret",), this=True),
    "surface_width": Guest(0, RESULT + ("ret",), this=True),
    "surface_height": Guest(0, RESULT + ("ret",), this=True),
    # The advisor an advisor's screen names (its slot 0x170, advisors.h).
    "advisor_kind": Guest(0, RESULT + ("ret",), this=True),
    # A tile's methods of random results, by their results (map.h's Tile
    # slots), for the tests of a tile of random bytes: a bool of a player's
    # and of its own, a dword of flags (its features, its overlays as a
    # player knows them), a byte (its rivers, its territory), a word (an id
    # in ax: its city, building, landmass) and a type (bits of its terrain).
    "tile_bool1": Guest(1, RESULT + ("ret 4",), this=True),
    "tile_bool0": Guest(0, RESULT + ("ret",), this=True),
    "tile_overlays_any": Guest(1, RESULT + ("ret 4",), this=True),
    "tile_dword0": Guest(0, RESULT + ("ret",), this=True),
    "tile_byte0": Guest(0, RESULT + ("ret",), this=True),
    "tile_word0": Guest(0, RESULT + ("ret",), this=True),
    "tile_nibble0": Guest(0, RESULT + ("ret",), this=True),
    "tile_stage": Guest(0, RESULT + ("ret",), this=True),
    # A player's methods whose results the AI's code reads (player.h's
    # slots): attitude_toward, mood_toward, relation_score, eight,
    # tech_value, map_value and consider_trade.
    "player_attitude": Guest(2, RESULT + ("ret 8",), this=True),
    "player_mood": Guest(2, RESULT + ("ret 8",), this=True),
    "player_relation_score": Guest(1, RESULT + ("and eax, 0x7ff8", "ret 4"), this=True),
    "player_eight": Guest(0, RESULT + ("ret",), this=True),
    "player_best_government": Guest(0, RESULT + ("ret",), this=True),
    # A city's AI's tile for a worker and the defenders it wants (city.h's
    # slots 0x40 and 0x5c).
    "city_best_worker_tile_slot": Guest(2, RESULT + ("ret 8",), this=True),
    "city_defenders_wanted": Guest(0, RESULT + ("ret",), this=True),
    # A unit's escorters wanted and its count of slot 0x2c (unit.h), a
    # city's levels (is_metropolis, is_city_or_larger), its slots 0x44 and
    # 0x6c, its supported units and its instruction of a worker (city.h).
    "unit_escorts_needed": Guest(0, RESULT + ("ret",), this=True),
    "unit_count_2c": Guest(3, RESULT + ("ret 12",), this=True),
    # And its value of a tile (its slot 0x30): slot 0x2c's count, halved and
    # raised by 2 or 4.
    "unit_tile_value": Guest(2, RESULT + ("ret 8",), this=True),
    "city_level": Guest(0, RESULT + ("ret",), this=True),
    "city_method_6c": Guest(2, RESULT + ("ret 8",), this=True),
    "city_count_44": Guest(1, RESULT + ("ret 4",), this=True),
    "city_supported_units": Guest(0, RESULT + ("ret",), this=True),
    "city_instruct_worker": Guest(4, RESULT + ("ret 16",), this=True),
    # A player's comparison of the civilizations' flavours (its slot 0xa8),
    # a popup form's can_show (0x19c), and a jgl surface's DC and its bits
    # (its slots 0x28 and 0x10, docs/re/jgl.md), these in the tester's own
    # pixels (SURFACE_BITS).
    "player_compare_races": Guest(1, RESULT + ("ret 4",), this=True),
    "popup_can_show": Guest(0, RESULT + ("ret",), this=True),
    # A window's modal loop (its slot 0x110), which answers whether it ran.
    "window_run": Guest(3, RESULT + ("ret 12",), this=True),
    "surface_dc": Guest(0, RESULT + ("ret",), this=True),
    "surface_lock_bits": Guest(0, (f"mov eax, {SURFACE_BITS:#x}", "ret"), this=True),
    # A DataIO record's size (its slot 0x10) and a civilization's free tech
    # (its RACE record's slot 0x1c).
    "record_size": Guest(0, RESULT + ("ret",), this=True),
    "civ_free_tech": Guest(1, RESULT + ("ret 4",), this=True),
    "player_tech_value": Guest(3, RESULT + ("ret 12",), this=True),
    "player_map_value": Guest(2, RESULT + ("ret 8",), this=True),
    "player_consider_trade": Guest(10, RESULT + ("ret 40",), this=True),
    # A civilization's has_trait(trait) and effective aggression (its RACE
    # record's slots 0 and 0x20, civilization.h).
    "civ_has_trait": Guest(1, RESULT + ("ret 4",), this=True),
    "civ_aggression": Guest(0, RESULT + ("ret",), this=True),
    # The map's art's picture's pixels and size (map_view.py's art-renderer).
    "art_pixels": Guest(0, (f"mov eax, dword ptr [{ART_PIXELS:#x}]", "ret"), this=True),
    "art_size": Guest(0, (f"mov eax, dword ptr [{ART_SIZE:#x}]", "ret"), this=True),
    "map_zoom": Guest(0, ("push edx", f"mov edx, dword ptr [{MAP_ZOOMED:#x}]", "mov al, byte ptr [edx]", "pop edx",
                          "ret"), this=True),
    # A slot that mostly succeeds (ui.py's popup-show, its slot 0x184,
    # whose error ends the showing): 0, but the queue's value when its
    # three low bits are 0.
    # A jgl object's new surface that fails, so that the pictures a test
    # reads leave their surfaces without one.
    "thiscall2_null": Guest(2, ("xor eax, eax", "ret 8"), this=True),
    "thiscall0_ok": Guest(0, RESULT + ("test al, 7", "jz 5f", "xor eax, eax", "5:", "ret"), this=True),
    # A context menu's modal loop (ui.py's context-menu, its slot 0x110):
    # the item it chooses, -1 to 6, from the queue.
    "menu_run": Guest(3, RESULT + ("and eax, 7", "dec eax", "mov dword ptr [ecx+0x2190], eax", "ret 12"),
                      this=True),
    # A city's choice of a unit type (city.h's best_attacker, best_defender
    # and best_warship): -1 or one of the world's first three types, by the
    # queue's two low bits.
    "thiscall0_type": Guest(0, RESULT + ("and eax, 3", "dec eax", "ret"), this=True),
    "thiscall2_type": Guest(2, RESULT + ("and eax, 3", "dec eax", "ret 8"), this=True),
    # A city's choice of a unit type (its slot 0x24, which a player's review
    # of its units asks): one of the first two (every world has them) or
    # none (-1), by the result.
    "city_unit_type_choice": Guest(0, RESULT + ("and eax, 3", "cmp eax, 2", "jb 5f", "mov eax, -1", "5:", "ret"),
                                   this=True),
    # A unit's sea (unit.h's slot 0x34, which the AI's fleet indexes the
    # players' arrays by): one of the moves' world's four landmasses.
    "thiscall0_landmass": Guest(0, RESULT + ("and eax, 3", "ret"), this=True),
    # A player's choice of a unit to disband (player.h's slot_34, which a
    # player's maintenance asks): none or the world's unit (city_turn.py's
    # SPAWNED_UNIT), as the queue's bit 0 says.
    # An AI's choice of research (player.h's choose_research, slot 0x58): a
    # tech of the phase-player's world's five, its count or -1.
    "player_choice_of_research": Guest(1, RESULT + ("and eax, 7", "cmp eax, 7", "jne 5f", "mov eax, -1", "5:", "ret 4"),
                                       this=True),
    "player_unit_to_disband": Guest(0, RESULT + ("test al, 1", "mov eax, 0", "jnz 5f",
                                                 *world_object(SPAWNED_UNIT), "5:", "ret"), this=True),
    # The tile methods that the TILE section's reader calls on each tile
    # (map-tiles): one each, so that the call log tells them apart.
    **{name: Guest(1, RESULT + ("ret 4",), this=True)
       for name in ("tile_set_stage", "tile_set_city", "tile_set_building", "tile_set_unit", "tile_set_territory")},
    # The map's lookup of the game's scenario's records (map.h's
    # Map::scenario_record), which the WMAP record's write asks for the GOOD
    # count (map-tiles): a count of at most 7, as the map's resources'
    # counts hold, or with the sign bit, whose count * 4 wraps.
    "map_record": Guest(3, RESULT + ("and eax, 0x80000007", "ret 12"), this=True),
    # A hash table's key_index(key) (player.h's PlayerHash): the key masked
    # with the table's mask, the bucket count less one in the cities'
    # worlds (city_queries.py).
    "hash_key_index": Guest(1, ("mov eax, dword ptr [esp+4]", "and eax, dword ptr [ecx+0x10]", "ret 4"), this=True),
    # A DataIO's record methods as a record of its size would have them: the
    # size plus 8, its record's bytes, from size() and write(bytes) or
    # read(bytes); 0 for a size of -8, a failure (players.py).
    "record0": Guest(0, ("mov eax, dword ptr [ecx+12]", "add eax, 8", "ret"), this=True),
    "record1": Guest(1, ("mov eax, dword ptr [ecx+12]", "add eax, 8", "ret 4"), this=True),
    # A DataIO's write(bytes) and read(bytes), which return the next result:
    # a stub each, so that a call of one for the other shows in the call log.
    "dataio_write": Guest(1, RESULT + ("ret 4",), this=True),
    "dataio_read": Guest(1, RESULT + ("ret 4",), this=True),
    # A getter of an object's field, which answers with the object itself
    # (a civilization's texts, biq.py).
    "getter": Guest(0, ("mov eax, ecx", "ret"), this=True),
    # A world's tiles' get_overlays(player), as the tile's own (map.h): the
    # overlays for player 0 or one who sees the tile now, else the low byte
    # of them that the player last saw. (GOG's tile's own tail-jumps to the
    # base's farther than a copy reaches.)
    "tile_overlays": Guest(1, ("mov edx, dword ptr [esp+4]", "test dl, dl", "jnz 5f", "mov eax, dword ptr [ecx+0x28]",
                               "ret 4", "5:", "push esi", "mov esi, dword ptr [ecx+0xd0]",
                               "or esi, dword ptr [ecx+0x64]", "or esi, dword ptr [ecx+0x60]",
                               "or esi, dword ptr [ecx+0x5c]", "push ecx", "movzx ecx, dl", "mov eax, 1", "shl eax, cl",
                               "pop ecx", "test eax, esi", "pop esi", "jz 6f", "mov eax, dword ptr [ecx+0x28]", "ret 4",
                               "6:", "movzx eax, dl", "movzx eax, byte ptr [ecx+eax+0xae]", "ret 4"),
                           this=True, recorded=False),
    # A world's tiles' set_terrain_at(type, x, y): the tile's terrain type,
    # and as the game's, its base terrain too for the land's bases (below 4)
    # and the water (from 11).
    "tile_set_terrain": Guest(3, ("push edx", "mov eax, dword ptr [esp+8]", "and eax, 15",
                                  "and dword ptr [ecx+0x2c], 0xffff0fff", "mov edx, eax", "shl edx, 12",
                                  "or dword ptr [ecx+0x2c], edx", "cmp eax, 4", "jb 5f", "cmp eax, 11", "jb 6f",
                                  "5:", "and dword ptr [ecx+0x2c], 0xfffff0ff", "shl eax, 8",
                                  "or dword ptr [ecx+0x2c], eax", "6:", "pop edx", "ret 12"), this=True),
    # The map's slots that the map generation's steps call (map_generation.py):
    # its landmasses' list completed and sorted, added to and cleared, the
    # terrain's reset, the landmasses found again and the terrain's fixes,
    # each logged; and its
    # landmass by index and their count, as the game's (map.h's
    # continent_count).
    "map_finish_sorted_continents_slot": Guest(0, RESULT + ("ret",), this=True),
    "map_add_continent_slot": Guest(1, RESULT + ("ret 4",), this=True),
    "map_clear_continents_slot": Guest(0, RESULT + ("ret",), this=True),
    "map_find_landmasses_slot": Guest(0, RESULT + ("ret",), this=True),
    "map_fix_terrain_slot": Guest(0, RESULT + ("ret",), this=True),
    "map_reset_terrain_slot": Guest(2, RESULT + ("ret 8",), this=True),
    "map_continent": Guest(1, ("mov eax, dword ptr [esp+4]", "mov ecx, dword ptr [ecx+0x214]",
                               "lea eax, [eax+eax*4]", "lea eax, [ecx+eax*8]", "ret 4"), this=True, recorded=False),
    "map_continent_count": Guest(0, ("movzx eax, word ptr [ecx+0x230]", "test eax, eax", "jnz 5f",
                                     "mov eax, dword ptr [ecx+0x228]", "sub eax, dword ptr [ecx+0x224]", "inc eax",
                                     "5:", "ret"), this=True, recorded=False),
    # The map's slots that what the generation places calls (map_placement.py):
    # the AI's value of a site, small; the resources' site check, whose
    # fourth argument its callee reads as a byte; and the scenario's GOOD and
    # TERR records, from the world's.
    "map_site_value": Guest(2, RESULT + map_placement.SITE_VALUE + ("ret 8",), this=True),
    "map_resource_site_slot": Guest(4, RESULT + ("ret 16",), this=True, bytes=(3,)),
    # And the hut's site check (its slot 0x48), a bool.
    "map_hut_site_ok": Guest(2, RESULT + ("ret 8",), this=True),
    "map_site_record": Guest(3, map_placement.SITE_RECORD, this=True),
    # A river map's tiles' methods that the lakes' and rivers' steps call
    # (map_rivers.py): add_rivers and clear_rivers, which set and clear the
    # bits of `rivers` (a byte the callers push with what they like above
    # it), each logged; and whether the tile is a landmark (bit 29 of its
    # features), as the game's.
    "tile_add_rivers": Guest(1, ("push eax", "mov eax, dword ptr [esp+8]", "or byte ptr [ecx+4], al", "pop eax",
                                 "ret 4"), this=True, bytes=(0,)),
    "tile_clear_rivers": Guest(1, ("push eax", "mov eax, dword ptr [esp+8]", "not eax", "and byte ptr [ecx+4], al",
                                   "pop eax", "ret 4"), this=True, bytes=(0,)),
    "tile_is_landmark": Guest(0, ("mov eax, dword ptr [ecx+0x30]", "shr eax, 29", "and eax, 1", "ret"), this=True,
                              recorded=False),
    # And the map's has_fresh_water(x, y), logged: from the queue of
    # results, yes for one in 64, so that a landmass's tiles may all
    # lack it.
    "map_has_fresh_water_guest": Guest(2, RESULT + ("cmp eax, 0x04000000", "setb al", "movzx eax, al", "ret 8"),
                                       this=True),
    # The tile's terrain type, base terrain and features as its own methods
    # answer (tile_methods.cpp), for the tests of the methods that compare
    # them with the 15 types and the features' bits.
    "tile_terrain_type": Guest(0, ("mov eax, dword ptr [ecx+0x2c]", "shr eax, 12", "and eax, 15", "ret"),
                               this=True, recorded=False),
    # A tile's terrain type or base terrain from the queue of results, for
    # the tests of a tile of random bytes: one of the 14, which index the
    # scenario's terrains (tile_rules.py).
    "tile_terrain_index": Guest(0, RESULT + ("and eax, 15", "cmp eax, 13", "jbe 5f", "sub eax, 8", "5:", "ret"),
                                this=True),
    # The owner of a tile's city or building from the queue of results: none
    # (-1) or one of the 32 players.
    "tile_player_index": Guest(0, RESULT + ("and eax, 0x3f", "cmp eax, 32", "jb 5f", "or eax, -1", "5:", "ret"),
                               this=True),
    # The map's TERR record of a terrain (tile_rules.py's rule-map).
    "rule_terrain_record": Guest(3, tile_rules.RECORD, this=True),
    # The tile's terrain's TERR record's 0x70 (Tile::terrain_rule_70), a
    # terrain to turn it into, which the workers' AI indexes the terrains
    # with: one of the 14, or none (-1), by the result.
    "tile_terrain_rule": Guest(0, RESULT + ("push edx", "push ecx", "xor edx, edx", "mov ecx, 15", "div ecx",
                                            "lea eax, [edx-1]", "pop ecx", "pop edx", "ret"), this=True),
    # Whether a world's tile has a building, and the owners of its city and
    # building, for the queries of who holds a tile (civ3/game/occupancy.cpp):
    # -1 where it has none, else one of the first four players by a byte of
    # it (unknown_21 for the city's, unknown_22 for the building's).
    "tile_has_building_guest": Guest(0, ("xor eax, eax", "cmp word ptr [ecx+0x1c], -1", "setne al", "ret"),
                                     this=True, recorded=False),
    "tile_city_owner_guest": Guest(0, ("or eax, -1", "cmp word ptr [ecx+0x1a], -1", "je 5f",
                                       "movzx eax, byte ptr [ecx+0x21]", "and eax, 3", "5:", "ret"),
                                   this=True, recorded=False),
    "tile_building_owner_guest": Guest(0, ("or eax, -1", "cmp word ptr [ecx+0x1c], -1", "je 5f",
                                           "movzx eax, byte ptr [ecx+0x22]", "and eax, 3", "5:", "ret"),
                                       this=True, recorded=False),
    "tile_base_terrain": Guest(0, ("mov eax, dword ptr [ecx+0x2c]", "shr eax, 8", "and eax, 15", "ret"),
                               this=True, recorded=False),
    "tile_features": Guest(0, ("mov eax, dword ptr [ecx+0x30]", "ret"), this=True, recorded=False),
    "compare": Guest(2, ("mov eax, dword ptr [esp+4]", "mov edx, dword ptr [esp+8]", "movzx eax, byte ptr [eax]",
                         "movzx edx, byte ptr [edx]", "sub eax, edx", "ret")),
    # The record methods of a city's parts and citizens (cities.py): a write
    # that writes nothing and returns up to 0x3c bytes, 0 now and then; a
    # read that steps over the record at its argument, returning its size
    # with the header (0 for a size of -8), and copies its bytes to the
    # part's block, as many as both have (DataIO's size and block_begin);
    # and a citizen's, which takes the citizen's index from the record.
    "record_write": Guest(1, RESULT + ("and eax, 0x3c", "ret 4"), this=True),
    "record_read": Guest(1, ("push esi", "push edi", "mov esi, dword ptr [esp+12]", "mov eax, dword ptr [esi+4]",
                             "test eax, eax", "js 5f", "mov edx, dword ptr [ecx+12]", "cmp edx, eax", "jbe 6f",
                             "mov edx, eax", "6:", "mov edi, dword ptr [ecx+0x14]", "add esi, 8", "mov ecx, edx",
                             "rep movsb", "5:", "add eax, 8", "pop edi", "pop esi", "ret 4"), this=True),
    # The campaigns' record's read (hall_of_fame.py): up to three entries in
    # use, named "a" and "b" by turns, with a score and a difficulty, from
    # the next result.
    "campaign_read": Guest(1, RESULT + ("push ebx", "push esi", "mov ebx, eax", "mov edx, eax", "and edx, 3",
                                        "mov dword ptr [ecx+0x20], edx", "mov esi, dword ptr [ecx+0x28]",
                                        "test esi, esi", "jz 6f",
                                        "5:", "test edx, edx", "jz 6f", "mov eax, edx", "and eax, 1", "add eax, 0x61",
                                        "mov dword ptr [esi+0x20], eax", "mov eax, ebx", "shr eax, 8",
                                        "and eax, 0xff", "mov dword ptr [esi+0x128], eax", "mov eax, ebx",
                                        "shr eax, 16", "and eax, 7", "mov dword ptr [esi+0x134], eax", "ror ebx, 5",
                                        "add esi, 0x348", "dec edx", "jmp 5b",
                                        "6:", "mov eax, ebx", "pop esi", "pop ebx", "ret 4"), this=True),
    "citizen_read": Guest(1, ("mov eax, dword ptr [esp+4]",
                              f"mov edx, dword ptr [eax+{8 + objects.CITY_CITIZEN_INDEX:#x}]",
                              f"mov dword ptr [ecx+{0x20 + objects.CITY_CITIZEN_INDEX:#x}], edx",
                              "mov eax, dword ptr [eax+4]", "add eax, 8", "ret 4"), this=True),
}


def alloc(zero: bool) -> tuple[str, ...]:
    """Code that allocates ecx bytes from the heap at HEAP into eax, zeroed
    if `zero`; 0 once ALLOC_LEFT allocations have been made. Each block is a
    new one until the heap is full; then the heap starts again at its start,
    and the blocks overlap, alike on both sides, so that a function that
    allocates more than the heap holds (_ioinit's 64 blocks of handles) gets
    as far as in the game. It keeps every register but eax, ecx, edx and the
    flags."""
    clear = ("push edi", "push eax", "mov edi, eax", "xor eax, eax", "rep stosb", "pop eax", "pop edi")
    # A size above the heap's would wrap around the end.
    return ((f"cmp dword ptr [{ALLOC_LEFT:#x}], 0", "je 3f", f"dec dword ptr [{ALLOC_LEFT:#x}]",
             f"mov eax, dword ptr [{HEAP_END:#x}]", f"sub eax, dword ptr [{HEAP_START:#x}]", "sub eax, 8",
             "cmp ecx, eax",
             "ja 3f", f"mov eax, dword ptr [{HEAP:#x}]", "lea edx, [eax+ecx+8]", "and edx, -8",
             f"cmp edx, dword ptr [{HEAP_END:#x}]", "jbe 5f", f"mov eax, dword ptr [{HEAP_START:#x}]",
             "lea edx, [eax+ecx+8]", "and edx, -8", "5:",
             f"mov dword ptr [{HEAP:#x}], edx")
            + (clear if zero else ()) + ("jmp 4f", "3:", "xor eax, eax", "4:"))


def pointed_copy(at: int) -> tuple[str, ...]:
    """Code that puts in eax the copy of the function whose game entry is the
    dword at [esp+at], from POINTED_TABLE, or 0 if the table has none."""
    return (f"mov eax, dword ptr [esp+{at:#x}]", f"mov edx, dword ptr [{POINTED_TABLE:#x}]", "test edx, edx",
            "jz 2f", "1:", "cmp dword ptr [edx], 0", "je 2f", "cmp dword ptr [edx], eax", "je 3f", "add edx, 8",
            "jmp 1b", "2:", "xor eax, eax", "jmp 4f", "3:", "mov eax, dword ptr [edx+4]", "4:")


# A result that is -1 (for an odd value of the queue's, so that searches go
# on about half the time) or a player's index: one of the first four with
# bit 9, as world.player_object's mostly are, so that they meet, else of the
# first eight.
OWNER = ("test al, 1", "jz 5f", "or eax, -1", "jmp 7f", "5:", "shr eax, 1", "test eax, 0x100", "jz 6f", "and eax, 3",
         "jmp 7f", "6:", "and eax, 7", "7:")
# The flag that a city's bombard destroyed nothing ([esp+4] points to it),
# from bit 9 of the result in eax, which it keeps.
NONE_DESTROYED = ("mov ecx, dword ptr [esp+4]", "test ecx, ecx", "jz 5f", "push eax", "shr eax, 9", "and al, 1",
                  "mov byte ptr [ecx], al", "pop eax", "5:")


# The bytes below the array iterators' stubs that they clear before each
# call, and the code that clears them (it keeps every register but eax, ecx,
# edi and the flags).
STUB_FRAME = 0x100
CLEAR_BELOW = (f"lea edi, [esp-{STUB_FRAME:#x}]", f"mov ecx, {STUB_FRAME:#x}", "xor eax, eax", "rep stosb")


# The stubs of the autosaves' formatters of a date: after the result, a or
# b at the end of the string the first argument points to, by `bit` (code
# that sets al's lowest bit and keeps edi). eax is the result.
def date_format(bit: tuple[str, ...]) -> tuple[str, ...]:
    return ("push edi", "push eax", *bit, "mov edi, dword ptr [esp+12]", "6:", "cmp byte ptr [edi], 0", "je 7f",
            "inc edi", "jmp 6b", "7:", "and al, 1", "add al, 0x61", "mov byte ptr [edi], al",
            "mov byte ptr [edi+1], 0", "pop eax", "pop edi", "ret")


# Game functions that need the rest of the process, by name: the C
# runtime's allocator needs the small-block heap that startup sets up, and
# _amsg_exit(code) ends the process after a runtime error such as a failed
# allocation, which the start-up and the per-thread data do not check: its
# stub ends the state as exit's does (EXIT), with the call in the log.
# _amsg_exit and the functions that end the process are hand-written too:
# their own tests copy them (generate).
GAME_STUBS = {
    "calloc": Guest(2, ("mov ecx, dword ptr [esp+4]", "imul ecx, dword ptr [esp+8]") + alloc(True) + ("ret",), game=True),
    "malloc": Guest(1, ("mov ecx, dword ptr [esp+4]",) + alloc(False) + ("ret",), game=True),
    # HeapFree's result, rather than the eax of the call, which a hand-written
    # caller need not keep.
    "free": Guest(1, ("mov eax, 1", "ret"), game=True),
    # operator new is _nh_malloc's, which malloc's stub stands for, and
    # operator delete free's.
    "operator_new": Guest(1, ("mov ecx, dword ptr [esp+4]",) + alloc(False) + ("ret",), game=True),
    "operator_delete": Guest(1, ("mov eax, 1", "ret"), game=True),
    # A new block of the size, whose bytes it leaves, or 0: the heap's
    # blocks are not the game's, so there is nothing to copy.
    "realloc": Guest(2, ("mov ecx, dword ptr [esp+8]",) + alloc(False) + ("ret",), game=True),
    "_amsg_exit": Guest(1, (f"mov eax, dword ptr [{EXIT:#x}]", "ret")),
    # The code page's case tables (civ3/crt/mbctype.cpp), which the original
    # fills from its conversions whether or not they work, then with what
    # the stack holds below its callers' frames: its callers' tests, which
    # reach it below frames other than the original's, have the call in the
    # log. Its own test runs it at the original's place.
    "setSBUpLow": Guest(0, ("ret",), game=True),
    # The size of a block, which the heap's blocks do not keep: what the
    # queue gives.
    "_msize": Guest(1, RESULT + ("ret",), game=True),
    # The heap that the allocator stubs stand for.
    "_heap_init": Guest(1, RESULT + ("ret",), game=True),
    # These end the process.
    "exit": Guest(1, (f"mov eax, dword ptr [{EXIT:#x}]", "ret")),
    "_exit": Guest(1, (f"mov eax, dword ptr [{EXIT:#x}]", "ret")),
    "fast_error_exit": Guest(1, (f"mov eax, dword ptr [{EXIT:#x}]", "ret")),
    # The game.
    "WinMain": Guest(4, RESULT + ("ret 16",), game=True),
    # The C runtime's sprintf, which DataIO's message formats with: the
    # call log has the buffer, the format and the first argument, whose
    # bytes the tests compare where they are, and it writes nothing, but for
    # the names of the temporary file that compress and decompress try,
    # "%s%d%s" of two strings and a digit, which it formats.
    "sprintf": Guest(3, ("push esi", "push edi", "mov eax, dword ptr [esp+16]",
                         "cmp dword ptr [eax], 0x64257325", "jne 8f", "cmp word ptr [eax+4], 0x7325", "jne 8f",
                         "cmp byte ptr [eax+6], 0", "jne 8f", "mov edi, dword ptr [esp+12]",
                         "mov esi, dword ptr [esp+20]",
                         "5:", "mov al, byte ptr [esi]", "test al, al", "jz 6f", "mov byte ptr [edi], al", "inc esi",
                         "inc edi", "jmp 5b",
                         "6:", "mov eax, dword ptr [esp+24]", "add al, 0x30", "mov byte ptr [edi], al", "inc edi",
                         "mov esi, dword ptr [esp+28]",
                         "7:", "mov al, byte ptr [esi]", "mov byte ptr [edi], al", "inc esi", "inc edi", "test al, al",
                         "jnz 7b",
                         "8:", "pop edi", "pop esi") + RESULT + ("ret",), game=True),
    # The tiles' animated effects' list (civ3/game/tile.cpp): removing one,
    # which the call log has with the list and its arguments.
    "tile_effects_remove": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    # What the tiles' methods call (civ3/game/tile_methods.cpp): the tile's
    # destructor, the map's redraw of a tile and a city's recomputation of
    # its yields and happiness, which work on the game's lists and map, and
    # the trade network's update for a road and a city's leaving a tile it
    # works: the call log has them with their objects and arguments.
    "tile_destruct": Guest(0, RESULT + ("ret",), this=True, game=True),
    "trade_net_road_changed": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "city_stop_working_tile": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "map_refresh_tile": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "city_recompute_yields_and_happiness": Guest(0, RESULT + ("ret",), this=True, game=True),
    # Who holds a tile, which the game finds in its lists of units, cities
    # and buildings: -1 for none or a player, as the queue gives.
    "city_owner_at": Guest(2, RESULT + OWNER + ("ret",), game=True),
    "building_owner_at": Guest(2, RESULT + OWNER + ("ret",), game=True),
    "combat_occupier_at": Guest(4, RESULT + OWNER + ("ret",), game=True),
    # The occupier: none where the world says that no one is around
    # (NO_OCCUPIERS is 1), else as the others, but a player (the
    # barbarians) where the units' count before it found some: the game's
    # finds the owner of a tile's first unit (occupancy.cpp).
    "occupier_at": Guest(4, (f"cmp dword ptr [{NO_OCCUPIERS:#x}], 1", "jne 4f", "or eax, -1", "ret", "4:") + RESULT
                         + OWNER + ("cmp eax, -1", "jne 7f", f"cmp dword ptr [{UNITS_COUNTED:#x}], 0", "je 7f",
                                    "xor eax, eax", "7:", "ret"), game=True),
    # The units on a tile, of a player and kinds: 0 to 3, around the counts
    # its callers compare with, or with bit 8 of the queue's a larger one,
    # never negative. Those of the strategy of air defence (filter 2 of 7),
    # which only the AI's air defence asks, where one of its units counts
    # (by which it divides), at least 1.
    "count_units_at": Guest(6, RESULT + ("test eax, 0x100", "jnz 5f", "and eax, 3",
                                         "cmp dword ptr [esp+12], 2", "jne 6f", "cmp dword ptr [esp+16], 7",
                                         "jne 6f", "inc eax", "6:", f"mov dword ptr [{UNITS_COUNTED:#x}], eax", "ret",
                                         "5:", "and eax, 0xffff", f"mov dword ptr [{UNITS_COUNTED:#x}], eax", "ret"),
                            game=True),
    # What the units' functions call (civ3/game/unit.cpp): the escorters'
    # reset and the animation's constructor, which allocate, and an
    # escorter's addition, which works on other units and the map. The call
    # log has their objects and arguments. (A unit's escortee's change is
    # copied: it works on the unit list, which the tests have.)
    "unit_escorters_reset": Guest(0, RESULT + ("ret",), this=True, game=True),
    "animation_construct": Guest(0, RESULT + ("ret",), this=True, game=True),
    "unit_add_escorter": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    # A city's animation's set-up after a read (civ3/game/city.cpp), which
    # works on the game's animations and draws a random number, and the
    # deferred deletion of an object a list held, which works on a list of
    # the game's: the call log has them with their arguments.
    "city_animation_setup": Guest(3, RESULT + ("ret 12",), this=True, game=True),
    "deferred_delete": Guest(0, RESULT + ("ret",), this=True, game=True),
    # The game's error message (the TERR section's reader's, for a count of
    # terrains it does not take), a dialog box: the call log has its text's
    # key and whether it is fatal.
    "error_message": Guest(2, RESULT + ("ret",), game=True),
    # The C runtime's iterators over arrays of objects (`eh vector constructor
    # iterator'(array, size, count, constructor, destructor), `eh vector
    # destructor iterator'(array, size, count, destructor)), as the game's do
    # it: the constructor on each element from the first, the destructor on
    # each from the last. The code passes the functions by their game entries,
    # whose copies POINTED_TABLE gives; an element whose constructor the test
    # did not copy (a recompiled one) is zeroed, and the destructor not called.
    # Each call is made with STUB_FRAME bytes below the stub cleared, as an
    # element's constructor reads an uninitialised local (a std::vector's
    # allocator byte, which only don't-care reads read): so that it reads the
    # same whatever depth the stub is called at.
    "eh_vector_constructor_iterator": Guest(5, ("push ebx", "push esi", "push edi", "push ebp")
                                            + pointed_copy(0x20) + (
        "mov ebp, eax", "mov esi, dword ptr [esp+0x14]", "mov ebx, dword ptr [esp+0x1c]", "test ebx, ebx", "jle 9f",
        "6:", "test ebp, ebp", "jz 7f") + CLEAR_BELOW + ("mov ecx, esi", "call ebp", "jmp 8f",
        "7:", "mov edi, esi", "mov ecx, dword ptr [esp+0x18]", "xor eax, eax", "rep stosb",
        "8:", "add esi, dword ptr [esp+0x18]", "dec ebx", "jnz 6b",
        "9:", "pop ebp", "pop edi", "pop esi", "pop ebx", "ret 20"), game=True),
    "eh_vector_destructor_iterator": Guest(4, ("push ebx", "push esi", "push edi", "push ebp")
                                           + pointed_copy(0x20) + (
        "mov ebp, eax", "test ebp, ebp", "jz 9f", "mov ebx, dword ptr [esp+0x1c]", "mov eax, dword ptr [esp+0x18]",
        "imul eax, ebx", "mov esi, dword ptr [esp+0x14]", "add esi, eax",
        "6:", "dec ebx", "js 9f", "sub esi, dword ptr [esp+0x18]") + CLEAR_BELOW + ("mov ecx, esi", "call ebp",
        "jmp 6b",
        "9:", "pop ebp", "pop edi", "pop esi", "pop ebx", "ret 16"), game=True),
    # The scenario's section readers (civ3/game/biq/sections.cpp): the
    # popup's parameters of a count they do not expect (whose error box is
    # error_message), and the text labels' check, which returns the label.
    "text_param_int": Guest(2, RESULT + ("ret",), game=True),
    "text_param_string": Guest(4, RESULT + ("ret",), game=True),
    # As the game's: the start of the buffer for a label at or before it,
    # none for one past its end, else the label; where the world sets no
    # buffer (ui.TEXT_BUFFER_MARK) and gives labels of its own, which are
    # the buffer's texts in the game, the label.
    "text_buffer_check_ptr": Guest(1, ("mov eax, dword ptr [esp+4]",
                                       f"cmp dword ptr [{ui.TEXT_BUFFER_MARK:#x}], {ui.TEXT_BUFFER_MAGIC:#x}",
                                       "jne 6f",
                                       "cmp eax, dword ptr [ecx+8]", "ja 5f",
                                       "mov eax, dword ptr [ecx+8]", "ret 4", "5:", "push edx",
                                       "mov edx, dword ptr [ecx+8]", "add edx, dword ptr [ecx+0x10]", "cmp eax, edx",
                                       "pop edx", "jbe 6f", "xor eax, eax", "6:", "ret 4"), this=True, game=True),
    # The popup that select_transport shows (civ3/game/unit_moves.cpp): its
    # text, a choice and its showing, which the call log has with their
    # arguments; the choice the player makes is the queue's.
    # The popup's text: its vtable's slot 0x170 with 0 for its last argument,
    # popup_text, as the popup's constructor's stub gives it.
    "popup_set_text_key": Guest(5, ("push 0",) + ("push dword ptr [esp+24]",) * 5 + ("call C_popup_text", "ret 20"),
                                this=True, recorded=False, game=True, callbacks=("popup_text",)),
    # The choice's value is kept (SLOT_POPUP_CHOICES) for the showing, with
    # the list it was added to (a choice added to another list starts it
    # again).
    "popup_add_choice": Guest(2, RESULT + (
        "push edx", f"mov edx, dword ptr [{SLOT_POPUP_CHOICES:#x}]", "test edx, edx", "jz 4f",
        f"cmp ecx, dword ptr [{POPUP_CHOICES_LIST:#x}]", "je 5f", "xor edx, edx",
        f"mov dword ptr [{SLOT_POPUP_CHOICES:#x}], edx", "4:", f"mov dword ptr [{POPUP_CHOICES_LIST:#x}], ecx", "5:",
        f"cmp edx, {POPUP_CHOICES_MAX}", "jae 3f",
        "push eax", "mov eax, dword ptr [esp+0x10]", f"mov dword ptr [{SLOT_POPUP_CHOICES + 4:#x}+edx*4], eax",
        "pop eax", f"inc dword ptr [{SLOT_POPUP_CHOICES:#x}]", "3:", "pop edx", "ret 8"), this=True, game=True),
    # The popup's showing, which leaves the button that closed it (its
    # 0x1fd8, 0 to 3 by the result's low bits) [guess: popup_show's], and
    # returns what the player picks, as popup_show does: the value of one
    # of the choices added to its list since it was made, or with none (the
    # choices of its text's, or a message) one of the first three, or -1 for
    # none (cancelled). The choices are then the next popup's to add.
    "popup_show": Guest(2, RESULT + (
        "push edx", "mov edx, eax", "and edx, 3", "mov dword ptr [ecx+0x1fd8], edx", "push ecx",
        f"lea edx, [ecx+{POPUP_CHOICES_AT:#x}]", f"cmp edx, dword ptr [{POPUP_CHOICES_LIST:#x}]", "je 6f",
        f"mov dword ptr [{SLOT_POPUP_CHOICES:#x}], 0", "6:",
        f"mov ecx, dword ptr [{SLOT_POPUP_CHOICES:#x}]", "test ecx, ecx", "jnz 3f", "mov ecx, 3", "3:",
        "inc ecx", "xor edx, edx", "div ecx", "dec ecx", "or eax, -1", "cmp edx, ecx", "jae 5f", "mov eax, edx",
        f"cmp dword ptr [{SLOT_POPUP_CHOICES:#x}], 0", "je 5f", f"mov eax, dword ptr [{SLOT_POPUP_CHOICES + 4:#x}+edx*4]",
        "5:", f"mov dword ptr [{SLOT_POPUP_CHOICES:#x}], 0", "pop ecx", "pop edx", "ret 8"), this=True, game=True),
    # What the cities' queries call (civ3/game/city_queries.cpp) that works
    # on the game's trade, the map's water and a hash table: the call log has
    # them with their objects and arguments, and their results are the
    # queue's, a landmass, a resource or -1 (OWNER) for the seas and a
    # tile's resource.
    "hash_table_look_up": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "trade_net_connected": Guest(3, RESULT + ("ret 12",), this=True, game=True),
    "player_imports_resource": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    # The AI's value of a deal's callees (#205): its adjustment of a value by
    # a draw and its attitude, its values of maps and of a tech, and the
    # tests of a resource's trade, which reach its whole view of the world.
    "player_ai_adjust_value": Guest(4, RESULT + ("ret 16",), this=True, game=True, bytes=(2, 3)),
    "player_ai_map_value": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "player_ai_tech_value": Guest(3, RESULT + ("ret 12",), this=True, game=True),
    # Whether a player can import a resource from another: the result, but
    # where the state counts the imports a negotiation finds
    # (city_turn.IMPORTS_LEFT), none past them, as each trade made takes its
    # resource off what the other lacks.
    "player_can_import_from": Guest(5, RESULT + (
        f"cmp dword ptr [{city_turn.IMPORTS_MARK_AT:#x}], {city_turn.IMPORTS_MARK:#x}", "jne 5f",
        f"cmp dword ptr [{city_turn.IMPORTS_LEFT:#x}], 0", "jg 4f", "xor eax, eax", "jmp 5f", "4:",
        f"dec dword ptr [{city_turn.IMPORTS_LEFT:#x}]", "5:", "ret 20"), this=True, game=True),
    "player_uses_received_resource": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "player_count_resource_offers": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "player_is_enemy_unit": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "player_can_build_unit": Guest(3, RESULT + ("ret 12",), this=True, game=True),
    "player_can_build_improvement": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "city_largest_adjacent_sea": Guest(0, RESULT + OWNER + ("ret",), this=True, game=True),
    "city_resisting_citizens": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "map_largest_adjacent_sea": Guest(2, RESULT + OWNER + ("ret 8",), this=True, game=True),
    "map_has_fresh_water": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "map_river_within": Guest(3, RESULT + ("ret 12",), this=True, game=True),
    "map_lake_within": Guest(3, RESULT + ("ret 12",), this=True, game=True),
    "tile_resource_visible_to": Guest(1, RESULT + OWNER + ("ret 4",), this=True, game=True),
    # What the battle's functions call (civ3/game/combat.cpp): the river's
    # bonus, a unit's army's bonus, the game's preferences, and the despawn
    # of a unit in a network game, which sends a message. The call log has
    # them with their objects and arguments, and their results are the
    # queue's, as small as the game's: a terrain's defence bonus and the
    # river's, and a share of the army's units' strengths, none negative, by
    # whose sums with the strengths the odds divide. The fortification and
    # the moves left, whose results some of the originals drop, run as they
    # are: they read only.
    "map_river_defence_bonus": Guest(4, RESULT + ("and eax, 0xff", "ret"), game=True),
    "unit_army_bonus": Guest(1, RESULT + ("and eax, 0x1f", "ret 4"), this=True, game=True),
    # The preferences mostly show the battles of the unit class (0x400), which
    # the bombard's animation needs.
    "game_preferences_for": Guest(1, RESULT + ("test al, 3", "jz 5f", "or eax, 0x400", "5:", "ret 4"), this=True,
                                  game=True),
    "mp_despawn": Guest(6, RESULT + ("ret 24",), this=True, game=True),
    # What bombardment calls (civ3/game/bombard.cpp) that works on the rest of
    # the game: the players' relations, the units' and cities' changes, the
    # screen, the animator and the network game. The call log has them with
    # their objects and arguments, and their results are the queue's; the
    # buildings a city's bombard destroys also give the flag that it
    # destroyed none, from the result's bit 9. The defender against
    # bombardment, which reads only, is copied.
    "player_count_aggression": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "unit_bombard_animation": Guest(3, RESULT + ("ret 12",), this=True, game=True, bytes=(2,)),
    "unit_can_pillage": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "unit_destroy_tile_improvements": Guest(4, RESULT + ("ret 16",), this=True, game=True),
    "unit_set_state": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "unit_score_kill": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "unit_despawn": Guest(7, RESULT + ("ret 28",), this=True, game=True),
    "unit_check_bombard_target": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "unit_bombard_tile": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "city_destroy_building": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "city_remove_population": Guest(3, RESULT + ("ret 12",), this=True, game=True),
    "city_bombard_defence": Guest(0, RESULT + ("ret",), this=True, game=True),
    "city_naval_bombard_defence": Guest(0, RESULT + ("ret",), this=True, game=True),
    "city_bombard_building": Guest(1, RESULT + NONE_DESTROYED + ("ret 4",), this=True, game=True),
    "city_naval_bombard_building": Guest(1, RESULT + NONE_DESTROYED + ("ret 4",), this=True, game=True),
    "fighter_air_bombard_targets": Guest(3, RESULT + ("ret 12",), this=True, game=True),
    "main_screen_tile_on_screen": Guest(4, RESULT + ("ret 16",), this=True, game=True),
    # Its last argument, whether the message is hidden, is read as a byte
    # (a capture's is a `sete al` above what eax held).
    "main_screen_map_message": Guest(4, RESULT + ("ret 16",), this=True, game=True, bytes=(3,)),
    "main_screen_show_tile": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "animator_start_battle": Guest(0, RESULT + ("ret",), this=True, game=True),
    "animator_run": Guest(0, RESULT + ("ret",), this=True, game=True),
    # The animator's wait returns nothing its callers read, and takes no
    # result: a pause more or fewer (known.py, the battle's) leaves the
    # results of the calls after it as they were.
    "animator_wait": Guest(2, ("xor eax, eax", "ret 8"), this=True, game=True),
    "animator_play_unit": Guest(3, RESULT + ("ret 12",), this=True, game=True),
    "mp_check_current_combat": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "message_log_add": Guest(3, RESULT + ("ret 12",), this=True, game=True),
    # And what the zone of control plays and sends (civ3/game/zone_of_control.cpp):
    # a sound and a network game's message of a unit's animation.
    "play_sound_effect": Guest(1, RESULT + ("ret",), game=True),
    "mp_send_unit_animation": Guest(10, RESULT + ("ret 40",), this=True, game=True),
    # And what the battle calls (civ3/game/fight.cpp): the units' animations,
    # those of its start and end, the nearest city (whose distance the
    # globals give), the network game's messages, and the Surface it
    # constructs on its stack, whose address the log has as a stack's.
    "unit_play_attack_animation": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "unit_animate_battle_move": Guest(4, RESULT + ("ret 16",), this=True, game=True),
    "unit_send_animation": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "fighter_animate_end": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "fighter_animate_start": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    # The nearest city: none, or the world's (NEAREST_CITY), as the queue's
    # bit 0 says. The function leaves its distance in unknown_009e5ce4 and
    # its steps in nearest_city_steps, 0x7fffffff where it finds none (its
    # start sets both so); a city's are the world's, which its kinds set, at
    # least 1 (no two players' cities share a tile), which the stub keeps to.
    "find_nearest_city": Guest(7, RESULT + ("test al, 1", "mov eax, 0", "jnz 5f",
                                            *world_object(NEAREST_CITY), "5:", "test eax, eax", "jnz 6f",
                                            "mov dword ptr [{unknown_009e5ce4}], 0x7fffffff",
                                            "mov dword ptr [{nearest_city_steps}], 0x7fffffff", "ret",
                                            "6:", "cmp dword ptr [{unknown_009e5ce4}], 0", "jg 7f",
                                            "mov dword ptr [{unknown_009e5ce4}], 1",
                                            "7:", "cmp dword ptr [{nearest_city_steps}], 0", "jg 8f",
                                            "mov dword ptr [{nearest_city_steps}], 1", "8:", "ret"),
                               game=True),
    "mp_send_battle": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "mp_send_defensive_bombard": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    # A surface without a jgl surface yet, as the constructor leaves it.
    "surface_construct": Guest(0, ("mov dword ptr [ecx+4], 0", "mov eax, ecx", "ret"), this=True, game=True),
    "surface_destruct": Guest(0, RESULT + ("ret",), this=True, game=True),
    # A defender's leaving of its group in a battle's set-up, which works on
    # its escorters' vector and the other units.
    "unit_leave_group": Guest(0, RESULT + ("ret",), this=True, game=True),
    # And what a unit's retreat asks and does (civ3/game/combat_units.cpp):
    # the path finder's look at a tile, the contact of a unit's owner, the
    # animation of its move, whose facing and flag are bytes, and the move.
    "path_finder_find": Guest(9, RESULT + ("ret 36",), this=True, game=True),
    "unit_in_contact_with": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "unit_animate_move": Guest(5, RESULT + ("ret 20",), this=True, game=True, bytes=(3, 4)),
    "unit_move": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    # What the city's turn calls (civ3/game/city_yields.cpp) that works on the
    # rest of the game: the map's yields of a tile, a building's tourism, the
    # income of building wealth, the citizens' base moods and their changes,
    # war's happiness, weariness and the citizens of an enemy nationality,
    # and the buildings of a continent. The call log has them with their
    # objects and arguments, and their results are the queue's.
    "map_food_yield_at": Guest(6, RESULT + ("ret 24",), this=True, game=True),
    "map_shield_yield_at": Guest(6, RESULT + ("ret 24",), this=True, game=True),
    "map_commerce_yield_at": Guest(6, RESULT + ("ret 24",), this=True, game=True),
    # A wonder's tourism is 0 or an even 2 to 14 by its age (city.h): the
    # queue's, so masked, as the improvements' list draws an icon each.
    "city_tourism": Guest(1, RESULT + ("and eax, 0xe", "ret 4"), this=True, game=True),
    "city_wealth_income": Guest(0, RESULT + ("ret",), this=True, game=True),
    "city_set_base_moods": Guest(0, RESULT + ("ret",), this=True, game=True),
    "city_change_moods": Guest(3, RESULT + ("ret 12",), this=True, game=True),
    "city_add_war_happiness": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "city_add_war_weariness": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "city_add_nationality_unhappiness": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "city_count_on_continent": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    # And its culture's: a building's culture by its owner's reckoning, the
    # citizens of a race and the recomputation of its cultural level. The
    # culture is a BLDG record's, the editor's small number, doubled for an
    # old wonder: below 16, as the improvements' list draws an icon each.
    "culture_building_points": Guest(2, RESULT + ("and eax, 0xf", "ret 8"), this=True, game=True),
    # And its production's and growth's (civ3/game/city_production.cpp): the
    # costs of its orders, the screens and popups, the player's counts and
    # economy, the techs, the wonders and the replay. A player's new unit is
    # none or the world's unit (SPAWNED_UNIT), as the queue's bit 0 says; the
    # game's popup is the world's (POPUP_FORM); a date of a turn has the
    # queue's year; a new citizen is the queue's value, which only the
    # citizen's set-up's stub gets.
    "city_order_cost": Guest(0, RESULT + ("ret",), this=True, game=True),
    "player_improvement_cost": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "player_unit_cost": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "city_confirm_production_switch": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "city_add_or_remove_tile_yield": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "city_tile_in_area": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "city_recompute_food_and_yields": Guest(0, RESULT + ("ret",), this=True, game=True),
    "city_update_food_consumption": Guest(0, RESULT + ("ret",), this=True, game=True),
    "player_remove_unit_strategies": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "player_add_unit_strategies": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "main_screen_wonder_started": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "city_form_refresh": Guest(0, RESULT + ("ret",), this=True, game=True),
    "main_screen_confirm_population_unit": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    # The game's spawn (0x00575900) makes no unit of no type (-1), and none
    # with its unit list full (8192 units) or where another player's unit
    # stands on the tile, unless told to (its sixth argument), which none of
    # the stub's callers' worlds have: else it makes one, here the world's.
    # The queue's result is taken all the same, so that the calls after it
    # get the results they had.
    "player_spawn_unit": Guest(8, RESULT + ("cmp dword ptr [esp+4], -1", "mov eax, 0", "je 5f",
                                            *world_object(SPAWNED_UNIT), "5:", "ret 32"), this=True, game=True),
    "city_unit_experience": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "city_raze": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    # Its flag of a king lost in regicide is read as a byte (GOG's despawn
    # sets al alone).
    "player_check_elimination": Guest(3, RESULT + ("ret 12",), this=True, game=True, bytes=(2,)),
    "unit_check_rebase_target": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "unit_rebase": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    # What a tile that changes hands calls of what is on it, the trade
    # network's recomputations after the borders change, and the path search
    # that the bounce of trespassers asks a cost of (which it leaves alone).
    "colony_remove": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "player_capture_camp": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "player_take_goody_hut": Guest(3, RESULT + ("ret 12",), this=True, game=True),
    "airfield_transfer": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "airfield_remove": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "radar_tower_remove": Guest(0, RESULT + ("ret",), this=True, game=True),
    "outpost_remove": Guest(0, RESULT + ("ret",), this=True, game=True),
    "trade_net_recompute_player_connections": Guest(4, RESULT + ("ret 16",), this=True, game=True),
    "trade_net_recompute_resources": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    # The path's direction, and its length into the pointer where there is
    # one (the game's always writes it), the next result.
    "trade_net_set_unit_path": Guest(8, RESULT + ("push eax",) + RESULT + (
        "mov edx, dword ptr [esp+36]", "test edx, edx", "jz 72f", "mov dword ptr [edx], eax", "72:", "pop eax",
        "ret 32"), this=True, game=True),
    # What the commands call (civ3/game/unit_commands.cpp) that works on the
    # rest of the game: the type a city upgrades a unit to and its telepad,
    # the worker jobs (#181) and a unit's road to a tile, and the map's tests
    # of a colony's and a city's place and of fresh water.
    # The type a city upgrades a unit's type to (or none, -1): the same for
    # the same city and type at each call, as the game's is, so that a
    # check that allowed an upgrade and the upgrade agree; the queue's
    # result is taken all the same.
    "city_upgrade_type": Guest(1, RESULT + (
        "mov eax, ecx", "xor eax, dword ptr [esp+4]", "imul eax, eax, 0x9E3779B1", "shr eax, 8", "test al, 3",
        "jnz 1f", "or eax, -1", "ret 4", "1:", "push edx", "push ecx", "xor edx, edx",
        "mov ecx, dword ptr [{scenario_unit_type_count}]", "test ecx, ecx", "jle 2f", "div ecx", "mov eax, edx",
        "jmp 3f", "2:", "or eax, -1", "3:", "pop ecx", "pop edx", "ret 4"), this=True, game=True),
    "city_can_teleport": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "player_can_do_worker_job": Guest(4, RESULT + ("ret 16",), this=True, game=True),
    "player_has_resources_for_job": Guest(3, RESULT + ("ret 12",), this=True, game=True),
    "unit_can_build_road_to_tile": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "map_colony_blocked": Guest(3, RESULT + ("ret 12",), this=True, game=True),
    "map_city_site_blocked": Guest(4, RESULT + ("ret 16",), this=True, game=True),
    "map_near_fresh_water": Guest(3, RESULT + ("ret 12",), this=True, game=True),
    # What the moves call (civ3/game/unit_move.cpp) that works on the rest
    # of the game: a stealth attack's target, a won battle's end, a
    # transport left, passengers set down, a unit added to an army, the
    # network game's messages and battle, the main screen's redraw and
    # look-up, a declaration of war, a leader's gender and title, a city
    # taken, a flag's unit spawned, a race's player, a palace's upgrade and
    # the radar tower's and outpost's removal.
    "unit_choose_stealth_target": Guest(5, RESULT + ("ret 20",), this=True, game=True),
    "unit_after_win": Guest(3, RESULT + ("ret 12",), this=True, game=True),
    # Off its transport, as the game's: a transport's passengers set down
    # one by one until none is left to (unit_disembark_passengers).
    "unit_disembark": Guest(2, ("mov dword ptr [ecx+0x60], -1",) + RESULT + ("ret 8",), this=True, game=True),
    "unit_disembark_passengers": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "unit_add_to_army": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "mp_send_leave_group": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "mp_send_war": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "unit_id_list_append": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "mp_send_attack": Guest(4, RESULT + ("ret 16",), this=True, game=True),
    "mp_fight": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "main_screen_redraw_explored_tile": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "main_screen_unit_on_screen": Guest(3, RESULT + ("ret 12",), this=True, game=True),
    "player_declare_war": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "player_leader_gender": Guest(0, RESULT + ("ret",), this=True, game=True),
    "player_capture_city": Guest(4, RESULT + ("ret 16",), this=True, game=True),
    "player_spawn_at_capital": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "government_leader_title": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    # The player whose race the civilization is, by the result: one of the
    # 32, or -1 for none, as the game's search of the players gives; in the
    # scenario map's world (map_scenario.RACE_SEARCH_AT), whose players and
    # civilizations in play are the game's, the search itself: the first of
    # the players up to the game's last (0x144) whose race is the
    # civilization's id.
    "race_player": Guest(0, (
        f"cmp dword ptr [{map_scenario.RACE_SEARCH_AT:#x}], {map_scenario.RACE_SEARCH_MARK:#x}", "je 80f")
        + RESULT + ("push edx", "xor edx, edx", "mov ecx, 33", "div ecx", "lea eax, [edx-1]", "pop edx", "ret",
                    "80:", "push esi", "xor eax, eax", "mov edx, {players_race}",
                    "81:", "cmp eax, dword ptr [{game}+0x144]", "jg 82f",
                    f"mov esi, dword ptr [ecx+{map_scenario.RACE_ID:#x}]", "cmp dword ptr [edx], esi", "je 83f",
                    "82:", f"add edx, {map_scenario.PLAYER_SIZE:#x}", "inc eax", "cmp eax, 32", "jl 81b",
                    "or eax, -1", "83:", "pop esi", "ret"), this=True, game=True),
    "palace_earn_upgrade": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "map_remove_radar_tower": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "map_remove_outpost": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    # What units' finds call (civ3/game/unit_finds.cpp): the main screen's
    # drawing of a tile and its hut message (cdecl, of 6 to 8 arguments,
    # of which the log keeps the first 6, which every call has), the map's
    # resource counts, the game's test of a city's site, a player's new city
    # (none, or the world's HUT_CITY), the unit a hut gives and a tech's
    # depth, the network game's messages of a city and of a capture, the
    # map's direction between places, a city's new people and an
    # animation's art.
    "main_screen_draw_tile": Guest(4, RESULT + ("ret 16",), this=True, game=True),
    "main_screen_hut_message": Guest(6, RESULT + ("ret",), game=True),
    "map_resource_count": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "map_set_resource_count": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "game_city_site_ok": Guest(5, RESULT + ("ret 20",), this=True, game=True),
    "player_create_city": Guest(6, RESULT + ("test al, 1", "mov eax, 0", "jz 4f",
                                            f"cmp dword ptr [{unit_move.CITY_MADE:#x}], {unit_move.CITY_MADE_MARK:#x}",
                                            "jne 5f", "4:", *world_object(unit_move.HUT_CITY),
                                            "5:", "ret 24"), this=True, game=True),
    "player_hut_unit_type": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "player_tech_depth": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "mp_send_city": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "mp_send_city_owner": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "mp_send_city_name": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "mp_send_capture": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "map_direction": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "city_add_population": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "animation_info_has": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    # What the workers' jobs call (worker_jobs.cpp): the worker's animations,
    # the tile's bonuses of a mine and a road, the trade net's link of a tile
    # to a city, the makers of an airbase (its trade
    # net's flag a byte), a radar tower and an outpost, and their objects'
    # constructors, which return the object, and placements.
    "unit_set_worker_animation": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "unit_clear_worker_animation": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "tile_mining_bonus": Guest(0, RESULT + ("ret",), this=True, game=True),
    "tile_road_bonus": Guest(0, RESULT + ("ret",), this=True, game=True),
    "trade_net_tile_connected": Guest(3, RESULT + ("ret 12",), this=True, game=True),
    "player_add_airbase": Guest(4, RESULT + ("ret 16",), this=True, game=True, bytes=(3,)),
    "player_add_radar_tower": Guest(3, RESULT + ("ret 12",), this=True, game=True),
    "player_add_outpost": Guest(3, RESULT + ("ret 12",), this=True, game=True),
    "airfield_construct": Guest(0, ("mov eax, ecx", "ret"), this=True, game=True),
    "radar_tower_construct": Guest(0, ("mov eax, ecx", "ret"), this=True, game=True),
    "outpost_construct": Guest(0, ("mov eax, ecx", "ret"), this=True, game=True),
    "airfield_place": Guest(5, RESULT + ("ret 20",), this=True, game=True, bytes=(4,)),
    "radar_tower_place": Guest(4, RESULT + ("ret 16",), this=True, game=True),
    "outpost_place": Guest(4, RESULT + ("ret 16",), this=True, game=True),
    # What the transport and air missions call (unit_air.cpp): the main
    # screen's watch of a unit, a city's improvements and air defence, the
    # path finder's reach, the air combat, the animations, a vector's range
    # error and the network game's messages.
    "main_screen_watches_unit_at": Guest(3, RESULT + ("ret 12",), this=True, game=True),
    "city_has_improvements": Guest(0, RESULT + ("ret",), this=True, game=True),
    "city_air_defence": Guest(0, RESULT + ("ret",), this=True, game=True),
    "path_finder_in_range": Guest(5, RESULT + ("ret 20",), this=True, game=True),
    "fighter_air_combat": Guest(4, RESULT + ("ret 16",), this=True, game=True),
    "unit_animate_interception": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "unit_animate_strike": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "unit_animate_air_drop": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "unit_animate_paradrop": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "vector_out_of_range": Guest(0, RESULT + ("ret",), this=True, game=True),
    "mp_send_unit_action": Guest(9, RESULT + ("ret 36",), this=True, game=True),
    "mp_send_rebase": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "mp_send_interception": Guest(4, RESULT + ("ret 16",), this=True, game=True),
    "mp_send_unit_moved": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "mp_unit_busy": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    # What the unit's life calls (unit_life.cpp): the animator's drop and
    # forgetting of a unit, its art's release, the network game's check and
    # forgetting of a unit, the player's loss of a unit type and golden age,
    # and a city's need of an improvement to grow and count of healing
    # buildings.
    "animator_drop_unit": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "animator_forget_unit": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "unit_animation_release": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "mp_holds_unit": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "mp_forget_unit": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "player_unit_type_lost": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "player_set_science_age": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "city_requires_improvement_to_grow": Guest(0, RESULT + ("ret",), this=True, game=True),
    "city_count_improvements_with_flag": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    # What the founding of a city calls (city_founding.cpp): a new city's
    # set-up (its flag of the borders a byte), the addition of an
    # improvement, the borders' recomputation, the map view's refresh of
    # the tiles around a place and the trade net's news of a city; and the
    # city's base's constructor, which copies a byte of its frame that
    # nothing writes into the timers' allocator (docs/re/cities.md), which
    # nothing reads, from code below create_city's that is the original's
    # on one side and hand-written on the other.
    "city_base_construct": Guest(0, ("mov eax, ecx", "ret"), this=True, game=True),
    "city_set_up": Guest(7, RESULT + ("ret 28",), this=True, game=True, bytes=(6,)),
    "city_add_or_remove_improvement": Guest(3, RESULT + ("ret 12",), this=True, game=True),
    "territory_recompute_borders": Guest(0, RESULT + ("ret",), this=True, game=True),
    "map_view_refresh": Guest(3, RESULT + ("ret 12",), this=True, game=True),
    "trade_net_add_city": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    # What the taking of a city calls (city_capture.cpp): its new order,
    # which works on its owner's orders, corruption and the rest of a city's
    # turn (city_production.cpp, whose own tests have it), a raid's sound,
    # the city's order (its own type and id, into the pointers it is given
    # where they are not null, as the game's gives them), its specialists put back to
    # work, a government's resettlement, the city on the screen, its CTPG's
    # constructor, a citizen's draw of resistance, the players' landmasses
    # recomputed and the network's forgetting of a city.
    "city_set_production": Guest(3, RESULT + ("ret 12",), this=True, game=True),
    "play_city_sound": Guest(1, RESULT + ("ret",), game=True),
    "city_get_order": Guest(2, RESULT + ("mov eax, dword ptr [esp+4]", "test eax, eax", "jz 2f",
                                         "mov edx, dword ptr [ecx+0x50]", "mov dword ptr [eax], edx", "2:",
                                         "mov eax, dword ptr [esp+8]", "test eax, eax", "jz 3f",
                                         "mov edx, dword ptr [ecx+0x4c]", "mov dword ptr [eax], edx", "3:",
                                         "ret 8"), this=True, game=True),
    "city_reset_specialists": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "city_force_resettlement": Guest(1, RESULT + ("ret",), game=True),
    "city_zoom_to": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "city_ctpg_construct": Guest(0, ("mov eax, ecx", "ret"), this=True, game=True),
    "citizen_update_resistance": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "player_recompute_landmasses": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "mp_forget_city": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    # What a player's end calls (player_end.cpp): the end of its deals with
    # another and of others' deals against it, the game's end, the network
    # layer's close, the message of a player destroyed and the network's drop
    # of a player.
    "player_cancel_deals": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "player_cancel_pact": Guest(4, RESULT + ("ret 16",), this=True, game=True),
    # And what the deals call (civ3/game/diplomacy_deals.cpp): peace, contact,
    # a trade route between two players and the network's message of a
    # treaty.
    "player_make_peace": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "player_make_contact": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "player_trade_route_to": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "mp_send_diplomacy": Guest(4, RESULT + ("ret 16",), this=True, game=True),
    # What contact, war and peace call (diplomacy_war.cpp): an AI's cities'
    # method 0x4c and its end of its deals (the slots 0x48 and 0x70, called
    # directly).
    "player_cities_method_4c": Guest(0, RESULT + ("ret",), this=True, game=True),
    "player_expire_deals": Guest(0, RESULT + ("ret",), this=True, game=True),
    "game_end": Guest(2, RESULT + ("ret",), game=True),
    "mp_close": Guest(0, RESULT + ("ret",), game=True),
    "main_screen_civ_destroyed": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "mp_drop_player": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "mp_send_unit": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "city_next_in_queue": Guest(0, RESULT + ("ret",), this=True, game=True),
    "advisor_close": Guest(0, RESULT + ("ret",), game=True),
    "main_screen_redraw_tile": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "main_screen_extend_dirty": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "unit_update_sight": Guest(3, RESULT + ("ret 12",), this=True, game=True),
    "window_refresh": Guest(0, RESULT + ("ret",), this=True, game=True),
    "city_show_production_done": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "game_wonder_built": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "city_wonder_lost": Guest(0, RESULT + ("ret",), this=True, game=True),
    "building_text_kind": Guest(1, RESULT + ("ret",), game=True),
    "civilopedia_link": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "text_param_link": Guest(3, RESULT + ("ret",), game=True),
    # The popup's constructor, which gives its name lists at 0x13e8 and
    # 0x1418 their vbtable, which the inline destructors read: a table in
    # the first list's cursor fields (0x13f0), which they leave alone, whose
    # base is at 0x24, as name_list_vbtable's, and both lists empty (their
    # counts at 0x10); and its list of choices at 0x1468 the class's five
    # (ui.CHOICES_VBTABLES), which the inline destructors read too, in
    # slots of the tester's.
    # Its vtable a table whose slot 0x170, which the text's setters call
    # (popup_set_text_key and popup_form_set_text, or their code inlined),
    # is a callback.
    "popup_construct": Guest(0, (f"mov dword ptr [{POPUP_ANCHOR:#x}], ecx",
                                 f"mov dword ptr [ecx], {SLOT_POPUP_VTABLE:#x}",
                                 f"mov dword ptr [{SLOT_POPUP_VTABLE + 0x170:#x}], offset C_popup_text",
                                 "push dword ptr [{object_arena}]", "pop dword ptr [ecx+0x1418+0x2c]",
                                 "push dword ptr [{object_arena}]", "pop dword ptr [ecx+0x13e8+0x2c]",
                                 "push edx", "lea edx, [ecx+0x13f0]", "mov dword ptr [edx+4], 0x24",
                                 "mov dword ptr [ecx+0x13ec], edx", "mov dword ptr [ecx+0x141c], edx",
                                 "mov dword ptr [ecx+0x13f8], 0", "mov dword ptr [ecx+0x1428], 0",
                                 f"mov dword ptr [{SLOT_POPUP_CHOICES:#x}], 0",
                                 *(line for n, (at, table) in enumerate(ui.CHOICES_VBTABLES.items())
                                   for line in [f"mov dword ptr [{SLOT_CHOICES_VBTABLES + 12 * n + 4 * k:#x}], "
                                                f"{v & M32:#x}" for k, v in enumerate(table)] +
                                   [f"mov dword ptr [ecx+{0x1468 + at:#x}], {SLOT_CHOICES_VBTABLES + 12 * n:#x}"]),
                                 "pop edx")
                             + (f"mov eax, dword ptr [{POPUP_ANCHOR:#x}]", "ret"), this=True, game=True,
                             callbacks=("popup_text",)),
    "popup_part_construct": Guest(0, RESULT + ("ret",), this=True, game=True),
    # The last steps of a popup's destructor, inlined or called, which drop
    # it as POPUP_ANCHOR.
    "popup_part_destruct": Guest(0, DROP_POPUP + RESULT + ("ret",), this=True, game=True),
    "popup_destruct": Guest(0, DROP_POPUP + RESULT + ("ret",), this=True, game=True),
    # The popup form's getter (0x004a6790 / 0x0049fc50) is `mov eax,
    # 0x009d9d48; ret`: how many times code asks it changes nothing the
    # game reads, so its calls are not logged (the main menu's network game
    # asks it again for the form it holds).
    "get_popup_form": Guest(0, (*world_object(POPUP_FORM), "ret"), game=True, recorded=False),
    "player_civ_adjective": Guest(0, player_name(0, "A"), this=True, game=True),
    "player_civ_noun": Guest(0, player_name(1, "N"), this=True, game=True),
    "message_log_add_summary": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    # A citizen's index into the dword its argument points to, as the list's
    # add gives it, and the citizen: one of the tester's own (CITIZEN), whose
    # init is a stub too, or none, now and then, where the list cannot grow.
    "city_add_citizen": Guest(1, RESULT + ("mov ecx, dword ptr [esp+4]", "mov edx, eax", "and edx, 7",
                                           "mov dword ptr [ecx], edx", "and eax, 0x38", "cmp eax, 0x38",
                                           "mov eax, 0", "je 5f", f"mov eax, {CITIZEN:#x}", "5:", "ret 4"),
                              this=True, game=True),
    "citizen_init": Guest(3, RESULT + ("ret 12",), this=True, game=True),
    "text_reader_base_destruct": Guest(0, RESULT + ("ret",), this=True, game=True),
    "spaceship_screen_update": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "player_set_capital": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "date_construct_turn": Guest(1, RESULT + ("mov dword ptr [ecx+0x68], eax", "ret 4"), this=True, game=True),
    "game_set_wonder_city": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "game_set_wonder_built": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "replay_add": Guest(6, RESULT + ("ret 24",), this=True, game=True),
    "player_recompute_maintenance": Guest(0, RESULT + ("ret",), this=True, game=True),
    "city_improvement_gold": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "player_set_treasury": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "city_can_take_outside_shields": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "city_improvement_shields": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "wonder_movie_play": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "popup_form_set_text": Guest(6, ("jmp C_popup_text",), this=True, recorded=False, game=True,
                                 callbacks=("popup_text",)),
    "player_wonder_built": Guest(0, RESULT + ("ret",), this=True, game=True),
    # Whether a player can research a tech: 0 or 1 in eax, as the game's
    # gives it, which its callers test whole (the AI's production choice); but in the
    # negotiations' world (city_turn.IMPORTS_MARK_AT) never one it knows (the
    # game's mask of who knows each tech, Game+0x4f4), as the game's check,
    # which the AI's trades of techs end by.
    "player_can_research": Guest(1, RESULT + (
        "and eax, 1",
        f"cmp dword ptr [{city_turn.IMPORTS_MARK_AT:#x}], {city_turn.IMPORTS_MARK:#x}", "jne 6f",
        "push edx", "push ebx", "mov edx, dword ptr [esp+0xc]", "cmp edx, dword ptr [{scenario_tech_count}]",
        "jae 5f", "mov ebx, dword ptr [{game}+0x4f4]", "mov ebx, dword ptr [ebx+edx*4]", "push ecx",
        "mov ecx, dword ptr [ecx+0x1c]", "and ecx, 31", "shr ebx, cl", "pop ecx", "test ebx, 1", "jz 5f",
        "xor eax, eax", "5:", "pop ebx", "pop edx", "6:", "ret 4"), this=True, game=True),
    # A tech's flags are read as bytes (players::unlock_technology): the
    # Great Library pushes its flag of the research from a register whose
    # upper bytes are whatever the code left there (GOG's edx).
    "mp_unlock_technology": Guest(5, RESULT + ("ret 20",), this=True, game=True, bytes=(2, 3, 4)),
    # A new tech: in the negotiations' world (city_turn.IMPORTS_MARK_AT), the
    # player knows it then (the game's mask of who knows each tech,
    # Game+0x4f4, of a tech of the scenario's), as the game's gives it, which
    # the AI's trades of techs end by.
    "player_unlock_technology": Guest(4, RESULT + (
        f"cmp dword ptr [{city_turn.IMPORTS_MARK_AT:#x}], {city_turn.IMPORTS_MARK:#x}", "jne 6f",
        "push eax", "push edx", "mov eax, dword ptr [esp+0xc]", "cmp eax, dword ptr [{scenario_tech_count}]",
        "jae 5f", "mov edx, dword ptr [{game}+0x4f4]", "push ecx", "mov ecx, dword ptr [ecx+0x1c]", "and ecx, 31",
        "push ebx", "mov ebx, 1", "shl ebx, cl", "or dword ptr [edx+eax*4], ebx", "pop ebx", "pop ecx", "5:",
        "pop edx", "pop eax", "6:", "ret 16"), this=True, game=True, bytes=(1, 2, 3)),
    "trade_net_recompute_city_connections": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "player_recompute_auto_improvements": Guest(0, RESULT + ("ret",), this=True, game=True),
    "player_recompute_gains": Guest(0, RESULT + ("ret",), this=True, game=True),
    "player_recompute_economy": Guest(0, RESULT + ("ret",), this=True, game=True),
    # Mostly none or one, the counts that a city's capture tells apart, else
    # a larger one, never negative (the AI's value of a nuke divides by one
    # more).
    "city_count_citizens_of_race": Guest(1, RESULT + ("test eax, 0x100", "jnz 5f", "and eax, 1", "ret 4", "5:",
                                                       "and eax, 0xffff", "ret 4"),
                                         this=True, game=True),
    "city_recompute_cultural_level": Guest(3, RESULT + ("ret 12",), this=True, game=True),
    # What a save and a load call (civ3/game/save.cpp): the records'
    # writer and reader, the sizes of the objects' records (a player's is
    # hand-written, whose own tests copy it), the save's size, which is the
    # next result's low byte and 0x40, a size the world's files hold, the
    # screen's, the sound's and the main screen's functions, the Save
    # dialog, and save_game for the dialog's saver. The call log has them
    # with their objects and arguments.
    "serialize_game_data": Guest(2, RESULT + ("ret",), game=True),
    "scenario_record_size": Guest(0, RESULT + ("ret",), this=True, game=True),
    "game_record_size": Guest(0, RESULT + ("ret",), this=True, game=True),
    "player_record_size": Guest(0, RESULT + ("ret",), this=True, game=True),
    "map_world_record_size": Guest(0, RESULT + ("ret",), this=True, game=True),
    "history_record_size": Guest(0, RESULT + ("ret",), this=True, game=True),
    "replay_record_size": Guest(0, RESULT + ("ret",), this=True, game=True),
    "save_size": Guest(0, RESULT + ("and eax, 0xff", "add eax, 0x40", "ret"), game=True),
    "sound_is_playing": Guest(0, RESULT + ("ret",), this=True, game=True),
    "sound_fade_out": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "map_music_stop": Guest(0, RESULT + ("ret",), game=True),
    "initialize_map_music": Guest(3, RESULT + ("ret",), game=True),
    "main_screen_select_unit": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "main_screen_center_on": Guest(5, RESULT + ("ret 20",), this=True, game=True),
    "main_screen_center_on_tile": Guest(4, RESULT + ("ret 16",), this=True, game=True),
    "message_log_progress": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "units_set_animations": Guest(0, RESULT + ("ret",), game=True),
    "flush_paint_messages": Guest(0, RESULT + ("ret",), game=True),
    # The save dialog (0x0059f9d0) leaves the saves' folder it browsed in
    # temp_str, and where it succeeds (0; its answer, 0 or 1, fitted here
    # before the test) the file chosen in its buffer: "Saves\" and
    # "Saves\Game1.SAV".
    "save_file_dialog": Guest(2, RESULT + (
        "mov dword ptr [{temp_str}], 0x65766153", "mov dword ptr [{temp_str}+4], 0x5c73", "and eax, 1", "jnz 3f",
        "push eax", "mov eax, dword ptr [esp+8]", "mov dword ptr [eax], 0x65766153", "mov dword ptr [eax+4], 0x61475c73",
        "mov dword ptr [eax+8], 0x2e31656d", "mov dword ptr [eax+12], 0x564153", "pop eax", "3:", "ret"), game=True),
    "save_game": Guest(3, RESULT + ("ret",), game=True),
    # The autosaves' formatters of a date (civ3/game/save.cpp): they add a
    # letter of two (autosaves.DATES) to the path, so that the path is one
    # that the world's files can have: by the parity of the low byte of the
    # date's year (Date+0x68, which the turn sets), or of the result for the
    # current turn's.
    "date_format": Guest(2, RESULT + date_format(("mov eax, dword ptr [esp+16]", "mov eax, dword ptr [eax+0x68]",
                                                  "test al, al", "setnp al")), game=True),
    "date_format_current": Guest(1, RESULT + date_format(("test al, al", "setnp al")), game=True),
    # What the scenario's loader and load sequence call (civ3/game/biq/scenario_file.cpp):
    # the readers of the sections that the loader does not read itself
    # (#160's), which read nothing, so that the loader skips their sections,
    # and the swap of two players, which works on the game's scenario. The
    # call log has them with their objects and arguments.
    **{name: Guest(1, RESULT + ("ret 4",), this=True, game=True) for name in (
        "scenario_read_buildings", "scenario_read_continents", "scenario_read_difficulties",
        "scenario_read_espionage", "scenario_read_governments", "scenario_read_leaders", "unit_types_read",
        "scenario_read_civilizations", "scenario_read_rules", "terrains_read", "scenario_read_worker_jobs",
        "scenario_read_tiles", "scenario_read_units", "scenario_read_world_characteristics",
        "scenario_read_world_map", "scenario_read_world_sizes", "flavors_read")},
    "scenario_swap_players": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    # What the readers of the map's sections call (civ3/game/biq/map_sections.cpp),
    # which work on the game's map, its tiles and landmasses: the records'
    # readers, the map's reset of WMAP's fields, its allocation of its tiles,
    # a tile's reader of its BIQ record, whose flags (old_format and an old
    # version) it reads as bytes, and a landmass's constructor, reset and
    # reader and the map's clear, addition and completion of its landmasses.
    # The clear sets the map's unknown_150 to -1, as the game's does, which
    # the CONT reader puts back. The call log has them with their objects and
    # arguments.
    "world_characteristics_read": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "world_map_reset": Guest(0, RESULT + ("ret",), this=True, game=True),
    "world_map_read": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "map_allocate_tiles": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "tile_read_biq": Guest(3, RESULT + ("ret 12",), this=True, game=True, bytes=(1, 2)),
    "continent_construct": Guest(0, ("mov eax, ecx", "ret"), this=True, game=True),
    "continent_reset": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "continent_read": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "map_clear_continents": Guest(0, ("mov dword ptr [ecx+0x150], -1",) + RESULT + ("ret",), this=True, game=True),
    "map_add_continent": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "map_finish_continents": Guest(0, RESULT + ("ret",), this=True, game=True),
    # What the scenario's writer calls (civ3/game/biq/scenario_writer.cpp):
    # its section writers, which have tests of their own (thiscall (file)).
    # The call log has them with the scenario and the file.
    **{name: Guest(1, RESULT + ("ret 4",), this=True, game=True) for name in (
        "scenario_write_cities", "scenario_write_colonies", "scenario_write_continents", "scenario_write_game_setup",
        "scenario_write_leaders", "scenario_write_civilizations", "scenario_write_start_locations",
        "scenario_write_techs", "scenario_write_terrains", "scenario_write_worker_jobs", "scenario_write_tiles",
        "scenario_write_units", "scenario_write_world_characteristics", "scenario_write_world_map",
        "scenario_write_world_sizes")},
    # What the scenario's "BIC " record's write and read call
    # (civ3/game/biq/saved_scenario.cpp): the save of the scenario into the
    # saved game and its load from there, which have tests of their own, and
    # what the load calls, the scenario loader (path, flag, mask, find the
    # folder), which works on the game's scenario. The call log has them with
    # the scenario and their arguments.
    "scenario_save_to_stream": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "scenario_load_from_stream": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "scenario_load": Guest(4, RESULT + ("ret 16",), this=True, game=True),
    # What a player's production phase calls (civ3/game/player_production.cpp):
    # the direction toward the sea, which it writes (0 to 7, from the
    # result's second byte) through its fourth argument, and the others, which
    # work on the game's players, cities, units and screens. The call log has
    # them with their objects and arguments.
    "map_sea_direction": Guest(5, RESULT + ("mov edx, dword ptr [esp+16]", "test edx, edx", "jz 71f", "mov ecx, eax",
                                        "shr ecx, 8", "and ecx, 7", "mov dword ptr [edx], ecx", "71:", "ret 20"),
                               this=True, game=True),
    "player_place_barbarian_camp": Guest(0, RESULT + ("ret",), this=True, game=True),
    "player_check_contact": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "player_collect_income": Guest(0, RESULT + ("ret",), this=True, game=True),
    "player_pay_unit_maintenance": Guest(0, RESULT + ("ret",), this=True, game=True),
    "player_improvements_maintenance": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "player_units_maintenance": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "player_sell_improvement": Guest(0, RESULT + ("ret",), this=True, game=True),
    "player_advance_research": Guest(0, RESULT + ("ret",), this=True, game=True),
    "player_update_cities_and_units": Guest(0, RESULT + ("ret",), this=True, game=True),
    "player_choose_government": Guest(0, RESULT + ("ret",), this=True, game=True),
    "player_war_weariness": Guest(0, RESULT + ("ret",), this=True, game=True),
    "player_start_revolution": Guest(0, RESULT + ("ret",), this=True, game=True),
    "culture_add_turn": Guest(0, RESULT + ("ret",), this=True, game=True),
    "player_update_war_weariness": Guest(0, RESULT + ("ret",), this=True, game=True),
    "player_limit_rates": Guest(0, RESULT + ("ret",), this=True, game=True),
    "palace_add_levels": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "palace_can_upgrade": Guest(0, RESULT + ("ret",), this=True, game=True),
    "palace_upgrade": Guest(0, RESULT + ("ret",), this=True, game=True),
    "palace_view_show": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "player_in_game": Guest(0, RESULT + ("ret",), this=True, game=True),
    "player_cities_gold": Guest(0, RESULT + ("ret",), this=True, game=True),
    "player_cities_corruption": Guest(0, RESULT + ("ret",), this=True, game=True),
    "player_gold_paid": Guest(0, RESULT + ("ret",), this=True, game=True),
    # And what its government calls (#195): the turns of anarchy (stdcall),
    # its government set, a golden age, two of the popup's members'
    # destructors, the network's revolution, the rest of a unit's military
    # test, the owner of a military unit at a tile (-16 to 15, which the war
    # weariness indexes the players' wars by), a city's upkeep and an
    # airbase's airlift cleared.
    "player_anarchy_length": Guest(1, RESULT + ("ret 4",), game=True),
    "player_set_government": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "player_start_golden_age": Guest(0, RESULT + ("ret",), this=True, game=True),
    "popup_1468_destruct": Guest(0, RESULT + ("ret",), this=True, game=True),
    "mp_start_revolution": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "unit_has_military_ability": Guest(0, RESULT + ("ret",), this=True, game=True),
    "map_military_owner_at": Guest(4, RESULT + ("movsx eax, al", "sar eax, 3", "ret"), game=True),
    "city_do_upkeep": Guest(0, RESULT + ("ret",), this=True, game=True),
    "airbase_reset_airlift": Guest(0, RESULT + ("ret",), this=True, game=True),
    # And what the world's turn calls (#196): a city's turn of the plague
    # and its end there, a resource's running out (its flag pushed as a
    # byte's setcc leaves it), a city's catching the plague, the city
    # screen, and the check of a resource's new site.
    "city_plague_turn": Guest(0, RESULT + ("ret",), this=True, game=True),
    "city_plague_end": Guest(0, RESULT + ("ret",), this=True, game=True),
    "map_resource_runs_out": Guest(3, RESULT + ("ret 12",), this=True, game=True, bytes=(2,)),
    "city_catch_plague": Guest(0, RESULT + ("ret",), this=True, game=True),
    "city_form_show": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "map_resource_site_ok": Guest(4, RESULT + ("ret 16",), this=True, game=True),
    # And the climate's: a tile's effect started and stopped, a lava flow,
    # a terrain's name, and the lava vector's resize (whose insert the
    # tester cannot copy: the world has the vector at its size already) and
    # range error.
    "lava_resize": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "lava_out_of_range": Guest(0, RESULT + ("ret",), this=True, game=True),
    # And the turn loop's (#197): a player's units' animations reset and
    # fortified, its start of turn and slot 0x3c's, the main screen's person
    # (a byte's result) and units, the units' orders, the message pump, the
    # AIs' diplomacy, the history book, the power ranking, the scores, the
    # history's turn, the units' art and the interface; and the hand-written
    # production phase, world's turn, units' start of turn and dates.
    "player_reset_unit_animations": Guest(1, RESULT + ("ret",), game=True),
    "player_fortify_unit_animations": Guest(1, RESULT + ("ret",), game=True),
    "player_begin_turn": Guest(0, RESULT + ("ret",), this=True, game=True),
    "player_review_units": Guest(0, RESULT + ("ret",), this=True, game=True),
    # What the review of a player's units calls: the network's state and
    # wake of a unit, the type its city would upgrade it to, and a city's
    # connection to the capital.
    "mp_unit_set_state": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "mp_unit_wake": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "unit_upgrade_type": Guest(0, RESULT + ("ret",), this=True, game=True),
    "city_reaches_capital": Guest(0, RESULT + ("ret",), this=True, game=True),
    # What the start of an AI's turn calls: its warning, threat, war, demand
    # and meeting, the offers that fill a meeting's deals, and the hotseat
    # queue's contact and deal. The offers' flags are bytes (their callees'
    # chars), which the original pushes from sete over is_multiplayer's eax.
    "player_ai_warn_intruder": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "player_ai_threaten_intruder": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "player_ai_choose_war": Guest(0, RESULT + ("ret",), this=True, game=True),
    "player_ai_propose_trade": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "player_ai_would_meet_with": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "player_ai_offer_peace": Guest(4, RESULT + ("ret 16",), this=True, game=True, bytes=(3,)),
    "player_ai_demand_tribute": Guest(3, RESULT + ("ret 12",), this=True, game=True),
    "player_ai_offer_trade": Guest(5, RESULT + ("ret 20",), this=True, game=True, bytes=(3, 4)),
    "player_ai_offer_demand": Guest(6, RESULT + ("ret 24",), this=True, game=True, bytes=(3, 4)),
    "player_ai_offer_gift": Guest(6, RESULT + ("ret 24",), this=True, game=True, bytes=(3, 4)),
    "player_queue_ai_contact": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "player_queue_ai_deal": Guest(8, RESULT + ("ret 32",), this=True, game=True),
    "main_screen_is_human": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "main_screen_refresh_units": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "player_run_unit_orders": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "pump_messages": Guest(0, RESULT + ("ret",), game=True),
    "game_ai_diplomacy": Guest(0, RESULT + ("ret",), this=True, game=True),
    "history_book_show": Guest(0, RESULT + ("ret",), this=True, game=True),
    "game_power_ranking": Guest(0, RESULT + ("ret",), this=True, game=True),
    "player_has_wonder": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "game_update_score_averages": Guest(0, RESULT + ("ret",), this=True, game=True),
    "history_record_turn": Guest(0, RESULT + ("ret",), this=True, game=True),
    "unit_art_refresh": Guest(0, RESULT + ("ret",), this=True, game=True),
    "interface_update": Guest(0, RESULT + ("ret",), game=True),
    "player_do_production_phase": Guest(0, RESULT + ("ret",), this=True, game=True),
    "world_plague": Guest(0, RESULT + ("ret",), game=True),
    "world_climate": Guest(0, RESULT + ("ret",), game=True),
    "world_resource_upkeep": Guest(0, RESULT + ("ret",), game=True),
    "world_mark_culture_leaders": Guest(0, RESULT + ("ret",), game=True),
    "history_years_since": Guest(0, RESULT + ("ret",), this=True, game=True),
    "player_begin_unit_turns": Guest(0, RESULT + ("ret",), this=True, game=True),
    "unit_start_turn": Guest(0, RESULT + ("ret",), this=True, game=True),
    # And the people's turns' and the game loop's (#197): the windows, the
    # password popups' text and field, the diplomacy, the victory and the
    # vote, the person's turn, the starts and ends, and the hand-written
    # autosave, save dialog, people's turns and turn between players'. A
    # game's start pushes its flag as setne leaves it.
    "window_set_state": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "window_open": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "message_log_reset": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "tile_effects_clear": Guest(0, RESULT + ("ret",), this=True, game=True),
    "player_civ_formal_name": Guest(0, player_name(2, "F"), this=True, game=True),
    "popup_add_text": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "text_field_init": Guest(3, RESULT + ("ret 12",), this=True, game=True),
    "map_view_update": Guest(0, RESULT + ("ret",), this=True, game=True),
    "player_ai_greet": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "player_ai_propose": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "diplomacy_form_do_diplomacy": Guest(8, RESULT + ("ret 32",), this=True, game=True),
    # What the AI's negotiations call beyond the value of a deal's (#206):
    # the network's messages of a relation and of a deal's item ended, the
    # resources two players trade both ways, the difficulty's margin of a
    # trade, the scenario's alliances and the AI's makeweight of gold.
    "mp_send_relation": Guest(4, RESULT + ("ret 16",), this=True, game=True),
    "mp_send_end_deal_item": Guest(5, RESULT + ("ret 20",), this=True, game=True),
    "player_exchanges_resource_with": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    # What espionage calls (#209, civ3/game/espionage_missions.cpp): the network's
    # mission sent to the host, the culture opinion of two players' cultures
    # (one of the world's first four CULT records), the AI's cities to spread
    # propaganda in and sabotage, and the nine missions' outcomes (#210).
    "mp_send_espionage": Guest(6, RESULT + ("ret 24",), this=True, game=True),
    "culture_opinion": Guest(2, RESULT + ("and eax, 3", "ret 8"), this=True, game=True),
    "player_ai_propaganda_target": Guest(1, RESULT + AI_SPY_TARGET, this=True, game=True),
    "player_ai_sabotage_target": Guest(1, RESULT + AI_SPY_TARGET, this=True, game=True),
    "espionage_establish_embassy": Guest(0, RESULT + ("ret",), this=True, game=True),
    "espionage_investigate_city": Guest(0, RESULT + ("ret",), this=True, game=True),
    "espionage_steal_tech": Guest(0, RESULT + ("ret",), this=True, game=True),
    "espionage_steal_world_map": Guest(0, RESULT + ("ret",), this=True, game=True),
    "espionage_plant_spy": Guest(0, RESULT + ("ret",), this=True, game=True),
    "espionage_steal_plans": Guest(0, RESULT + ("ret",), this=True, game=True),
    "espionage_spread_propaganda": Guest(0, RESULT + ("ret",), this=True, game=True),
    "espionage_sabotage_production": Guest(0, RESULT + ("ret",), this=True, game=True),
    "espionage_expose_spy": Guest(0, RESULT + ("ret",), this=True, game=True),
    # And what the outcomes call (#210): a player's map revealed to another,
    # a city's happiness recomputed, and the AI's tech of another's it values
    # most.
    "player_reveal_map": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "city_recompute_happiness": Guest(0, RESULT + ("ret",), this=True, game=True),
    "player_best_tech_from": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    # And what the settlers call (#214): an escort let go, a transport
    # looked for, the wait for escorts, a city founded and joined, the unit
    # disbanded and loaded.
    "unit_set_escortee": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    # A transport is none or a unit of the moves' world (unit_move.TRANSPORT),
    # as the queue's bit 0 says.
    "unit_find_transport": Guest(2, RESULT + ("test al, 1", "mov eax, 0", "jnz 5f",
                                              *world_object(unit_move.TRANSPORT), "5:", "ret 8"),
                                 this=True, game=True),
    "unit_ai_wait_for_escorts": Guest(0, RESULT + ("ret",), this=True, game=True),
    # A city founded: none, or the world's (HUT_CITY), as the queue's bit 0
    # says.
    "unit_found_city": Guest(2, RESULT + ("test al, 1", "mov eax, 0", "jnz 5f",
                                          *world_object(unit_move.HUT_CITY), "5:", "ret 8"),
                             this=True, game=True),
    "unit_join_city": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "unit_disband": Guest(0, RESULT + ("ret",), this=True, game=True),
    "unit_load": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    # Whether a site is clear of another's claim, which walks the unit list
    # on each of the map's tiles of the settlers' scan.
    "unit_site_unclaimed": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    # The map's yields of a tile for a city, which read the city's buildings
    # and citizens that the moves' world lacks (the workers' choice of a
    # tile, #215).
    "map_food_yield_at": Guest(6, RESULT + ("ret 24",), this=True, game=True),
    "map_shield_yield_at": Guest(6, RESULT + ("ret 24",), this=True, game=True),
    "map_commerce_yield_at": Guest(6, RESULT + ("ret 24",), this=True, game=True),
    # The optimal number of cities, whose rules the moves' world lacks: 1
    # to 32, as the game's is at least 1 (players::optimal_city_count) and a
    # city's corruption divides by it.
    "player_optimal_city_count": Guest(0, RESULT + ("and eax, 0x1f", "inc eax", "ret"), this=True, game=True),
    # A unit's attack on a tile, which reaches the battle and the network
    # (the AI's units, #217), its wait in a state, and the move functions
    # of the AI's strategies that the dispatcher calls (each its own test's).
    "unit_attack_tile": Guest(3, RESULT + ("ret 12",), this=True, game=True),
    "unit_wait": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    # The escort's searches for a city and a victory location, whose paths
    # the moves' world drives where the copies and the hand-written moves
    # part (each its own test's).
    "unit_ai_seek_city": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "unit_ai_seek_victory_location": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "unit_ai_barbarian": Guest(0, RESULT + ("ret",), this=True, game=True),
    "unit_ai_offence": Guest(0, RESULT + ("ret",), this=True, game=True),
    "unit_ai_defence": Guest(0, RESULT + ("ret",), this=True, game=True),
    "unit_ai_move_artillery": Guest(0, RESULT + ("ret",), this=True, game=True),
    "unit_ai_explore": Guest(0, RESULT + ("ret",), this=True, game=True),
    "unit_ai_army": Guest(0, RESULT + ("ret",), this=True, game=True),
    "unit_ai_cruise_missile": Guest(0, RESULT + ("ret",), this=True, game=True),
    "unit_ai_air_bombard": Guest(0, RESULT + ("ret",), this=True, game=True),
    "unit_ai_air_defence": Guest(0, RESULT + ("ret",), this=True, game=True),
    "unit_ai_naval_power": Guest(0, RESULT + ("ret",), this=True, game=True),
    "unit_ai_air_transport": Guest(0, RESULT + ("ret",), this=True, game=True),
    "unit_ai_naval_transport": Guest(0, RESULT + ("ret",), this=True, game=True),
    "unit_ai_carrier": Guest(0, RESULT + ("ret",), this=True, game=True),
    "unit_ai_move_leader": Guest(0, RESULT + ("ret",), this=True, game=True),
    "unit_ai_nuke": Guest(0, RESULT + ("ret",), this=True, game=True),
    "unit_ai_icbm": Guest(0, RESULT + ("ret",), this=True, game=True),
    "unit_ai_naval_missile": Guest(0, RESULT + ("ret",), this=True, game=True),
    "unit_ai_king": Guest(0, RESULT + ("ret",), this=True, game=True),
    "unit_sacrifice": Guest(0, RESULT + ("ret",), this=True, game=True),
    # The turns a player's research takes, whose techs' costs the moves'
    # world leaves to chance (the AI's production choice, #216).
    # The turns to research a tech, as player_research_turns gives them: none
    # (0) for no tech (-1), else one at least, or 9999 where the player has
    # no science, by the result.
    "player_research_turns": Guest(2, RESULT + (
        "cmp dword ptr [esp+4], -1", "jne 3f", "xor eax, eax", "ret 8",
        "3:", "push edx", "push ecx", "xor edx, edx", "mov ecx, 50", "div ecx", "lea eax, [edx+1]", "cmp edx, 49",
        "jne 4f", "mov eax, 9999", "4:", "pop ecx", "pop edx", "ret 8"), this=True, game=True),
    # A city's draft, whether it may draft and its rush of its order, which
    # tell the player on screen and play sounds (the AI city's turn, #216).
    "city_can_draft": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "city_draft": Guest(0, RESULT + ("ret",), this=True, game=True),
    "city_hurry": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "game_ai_trade_margin": Guest(0, RESULT + ("ret",), this=True, game=True),
    "game_setup_has_alliances": Guest(0, RESULT + ("ret",), this=True, game=True),
    "player_ai_add_gold": Guest(6, RESULT + ("ret 24",), this=True, game=True),
    "game_check_victory": Guest(1, RESULT + ("ret",), game=True),
    "game_united_nations_vote": Guest(1, RESULT + ("ret",), game=True),
    "main_screen_end_human_turn": Guest(0, RESULT + ("ret",), this=True, game=True),
    "main_screen_new_game": Guest(0, RESULT + ("ret",), this=True, game=True),
    "game_prepare_start": Guest(0, RESULT + ("ret",), game=True),
    "game_prepare_screens": Guest(0, RESULT + ("ret",), game=True),
    "game_start": Guest(1, RESULT + ("ret",), game=True, bytes=(0,)),
    "main_screen_start_turns": Guest(0, RESULT + ("ret",), this=True, game=True),
    "sound_start": Guest(3, RESULT + ("ret 12",), this=True, game=True),
    "history_book_start": Guest(0, RESULT + ("ret",), this=True, game=True),
    "message_log_start": Guest(0, RESULT + ("ret",), this=True, game=True),
    "map_place_scenario_things": Guest(0, RESULT + ("ret",), this=True, game=True),
    "main_screen_debug_start": Guest(0, RESULT + ("ret",), this=True, game=True),
    "window_shown": Guest(0, RESULT + ("ret",), this=True, game=True),
    "cursor_refresh": Guest(0, RESULT + ("ret",), this=True, game=True),
    "input_pause": Guest(0, RESULT + ("ret",), game=True),
    "input_resume": Guest(0, RESULT + ("ret",), game=True),
    "game_start_single": Guest(0, RESULT + ("ret",), game=True),
    "timer_set": Guest(4, RESULT + ("ret 16",), this=True, game=True),
    "mp_run_game": Guest(0, RESULT + ("ret",), this=True, game=True),
    "mp_host_end": Guest(0, RESULT + ("ret",), this=True, game=True),
    "pump_messages_idle": Guest(0, RESULT + ("ret",), game=True),
    "window_close": Guest(0, RESULT + ("ret",), this=True, game=True),
    "sound_stop": Guest(0, RESULT + ("ret",), game=True),
    "game_reset": Guest(0, RESULT + ("ret",), game=True),
    "game_cleanup": Guest(0, RESULT + ("ret",), game=True),
    "autosave": Guest(0, RESULT + ("ret",), game=True),
    "save_game_dialog": Guest(0, RESULT + ("ret",), game=True),
    # The people's turns, which end when a person ends the turn (the human
    # turn's flag cleared) or quits (the game's quit flag, by the result's
    # low bit), as the game loop waits for.
    "game_people_turns": Guest(0, RESULT + ("mov byte ptr [{human_turn}], 0", "test al, 1", "jz 5f",
                                            "mov dword ptr [{quit_game}], 1", "5:", "ret"), game=True),
    "perform_interturn": Guest(0, RESULT + ("ret",), game=True),
    # And a barbarian camp's site.
    "map_camp_site_ok": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "tile_start_effect": Guest(5, RESULT + ("ret 20",), this=True, game=True),
    "tile_stop_effect": Guest(0, RESULT + ("ret",), this=True, game=True),
    "volcano_lava": Guest(2, RESULT + ("ret",), game=True),
    # A terrain's name: its record, which holds bytes the callers copy.
    "terrain_name": Guest(0, RESULT + ("mov eax, ecx", "ret"), this=True, game=True),
    # And what its research calls: the next research, a person's on a popup,
    # and the network's message of it.
    "player_choose_research": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "mp_send_research": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    # And what a person's choice of research calls: the AI's suggestion, the
    # era's name, the popup's objects on its frame and their texts and
    # pictures, the civilopedia's tech of a link and the advisors' screens.
    # The suggestion is a tech of the phase-player's world's five, its count
    # or -1, which the choice reads the record of.
    "player_suggest_research": Guest(1, RESULT + ("and eax, 7", "cmp eax, 7", "jne 5f", "mov eax, -1", "5:", "ret 4"),
                                     this=True, game=True),
    "scenario_era_name": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "research_popup_construct": Guest(0, RESULT + ("ret",), this=True, game=True),
    "research_popup_clear": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "research_popup_destruct": Guest(0, RESULT + ("ret",), this=True, game=True),
    "popup_13a8_construct": Guest(0, ("mov eax, ecx", "ret"), this=True, game=True),
    # The picker's selection (its +0x1c), as the game's constructor and
    # select set it: none (-1) at first, then the item selected but -1.
    "picker_construct": Guest(0, RESULT + ("mov dword ptr [ecx+0x1c], -1", "ret"), this=True, game=True),
    "picker_set_parent": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "picker_add": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "picker_select": Guest(1, RESULT + ("push edx", "mov edx, dword ptr [esp+8]", "cmp edx, -1", "je 3f",
                                        "mov dword ptr [ecx+0x1c], edx", "3:", "pop edx", "ret 4"), this=True, game=True),
    "picker_destruct": Guest(0, RESULT + ("ret",), this=True, game=True),
    "text_param_list": Guest(3, RESULT + ("ret",), game=True),
    "popup_reset_list": Guest(0, RESULT + ("ret",), game=True),
    "popup_reset_text": Guest(0, RESULT + ("ret",), game=True),
    "tech_picture": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "popup_picture_set": Guest(3, RESULT + ("ret 12",), this=True, game=True),
    "civilopedia_tech_of_link": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "advisors_open": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    # And what a new tech calls of the screens: the civilopedia's entry, the
    # diplomats' screen, the map revealed, the era's splash, a unit's art,
    # and a city of a player's to name, none or the world's (NEAREST_CITY)
    # as the queue's bit 0 says.
    "civilopedia_open": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "diplomacy_screen_open": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "map_reveal": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "era_splash_show": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "unit_refresh_art": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "player_city_for_message": Guest(2, RESULT + ("test al, 1", "mov eax, 0", "jnz 5f",
                                                 *world_object(NEAREST_CITY), "5:", "ret 8"),
                                     this=True, game=True),
    # And the popup's destructor's, which it inlines.
    "popup_base_destruct": Guest(0, RESULT + ("ret",), this=True, game=True),
    "table_destruct": Guest(0, ("ret",), this=True, game=True),  # as pcx.py's
    "popup_1674_destruct": Guest(0, RESULT + ("ret",), this=True, game=True),
    "popup_1bec_destruct": Guest(0, RESULT + ("ret",), this=True, game=True),
    "arena_list_destruct": Guest(0, RESULT + ("ret",), this=True, game=True),
    "popup_13a8_destruct": Guest(0, RESULT + ("ret",), this=True, game=True),
    "button_destruct": Guest(0, RESULT + ("ret",), this=True, game=True),
    "popup_5a4_destruct": Guest(0, RESULT + ("ret",), this=True, game=True),
    # What the campaigns' record and the high scores call (civ3/game/hall_of_fame.cpp):
    # the resolver, which finds a file as it is named; the Campaigns
    # screen's surface, sprites, window and buttons, whose PCX read gives the
    # surface the image of its slot (hall_of_fame.HOF_IMAGE); and a player's
    # leader's name, its slot's (HOF_LEADER). The call log has them with
    # their objects and arguments.
    "scenario_resolve": Guest(2, ("mov eax, dword ptr [esp+4]", "ret 8"), this=True, game=True),
    # A resource's icon (the city screen's), as the game's gives it: the
    # icon's sprite (0x2c bytes) among the map's of the resources, the small
    # ones (0x3eb0) for a nonzero second argument, else the map's (0x3eac).
    "map_resource_sprite": Guest(2, ("mov eax, dword ptr [esp+4]", "lea edx, [eax+eax*4]", "lea eax, [eax+edx*2]",
                                     "cmp byte ptr [esp+8], 0", "je 2f", "mov ecx, dword ptr [ecx+0x3eb0]", "jmp 3f",
                                     "2:", "mov ecx, dword ptr [ecx+0x3eac]", "3:", "lea eax, [ecx+eax*4]", "ret 8"),
                                 this=True, game=True),
    "surface_init": Guest(6, RESULT + ("ret 24",), this=True, game=True),
    "surface_release": Guest(0, RESULT + ("ret",), this=True, game=True),
    # A read decodes into the surface (its jgl surface the slot's image) only
    # where it succeeds; a failure leaves the surface as it was
    # (docs/re/engine.md, "The reader").
    "pcx_read": Guest(5, RESULT + (f"cmp dword ptr [{PCX_HOLD:#x}], {PCX_HOLD_MAGIC:#x}", "jne 5f", "xor eax, eax", "5:",
                                   "test eax, eax", "jnz 3f", "push eax", f"mov eax, dword ptr [{hall_of_fame.HOF_IMAGE:#x}]",
                                   "mov dword ptr [ecx+4], eax", "pop eax", "3:", "ret 20"), this=True, game=True),
    # A sprite cut from a surface (0x006083d0) has the width and height it
    # was cut at where the cut succeeds (0x00652980), which its users lay
    # out by; else one of its failures: no jgl surface (7), or the jgl's
    # error for a cut outside the surface (3). A copy of the surface
    # (0x00608500) takes the surface's own palette (+0xac) too, which the
    # surface no longer holds.
    "sprite_from_surface": Guest(7, RESULT + SPRITE_CUT + ("ret 28",), this=True, game=True),
    "sprite_copy_surface": Guest(7, RESULT + SPRITE_CUT + (
        "push eax", "mov eax, dword ptr [esp+8]", "push edx", "mov edx, dword ptr [eax+0xac]",
        "mov dword ptr [ecx+0xc], edx", "mov dword ptr [eax+0xac], 0", "pop edx", "pop eax", "ret 28"),
                                 this=True, game=True),
    "window_set_rect": Guest(6, RESULT + ("ret 24",), this=True, game=True),
    "window_draw": Guest(1, RESULT + ("ret",), game=True),
    "window_show": Guest(1, RESULT + ("ret",), game=True),
    "button_create": Guest(8, RESULT + ("ret 32",), this=True, game=True),
    "button_set_tooltip": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "player_leader_name": Guest(0, (*world_object(hall_of_fame.HOF_LEADER, player_name(7, "L")[:-1]), "ret"), this=True,
                                game=True),
    # What the scenario list calls (civ3/game/scenario_list.cpp): the list
    # box's clear, add of a row and selection, its window's bounds, font and
    # text colour, the font of a size, the scenario's load for a
    # description and the screen's description of it. The call log has
    # them with their objects and arguments.
    "list_box_clear": Guest(0, RESULT + ("ret",), this=True, game=True),
    "list_box_add": Guest(3, RESULT + ("ret 12",), this=True, game=True),
    "list_box_select": Guest(1, RESULT + ("ret 4",), this=True, game=True),
    "window_set_bounds": Guest(5, RESULT + ("ret 20",), this=True, game=True),
    "window_set_font": Guest(3, RESULT + ("ret 12",), this=True, game=True),
    "window_set_text_color": Guest(4, RESULT + ("ret 16",), this=True, game=True),
    # A font of the table (ui.py's font): one the stub writes at FONT, its
    # jgl font itself, as the surface's set_font takes it.
    "font_get": Guest(3, RESULT + (f"mov dword ptr [{FONT + 4:#x}], {FONT:#x}", f"mov dword ptr [{FONT + 8:#x}], 10",
                                   f"mov dword ptr [{FONT + 12:#x}], 12", f"mov dword ptr [{FONT + 16:#x}], 2",
                                   f"mov eax, {FONT:#x}", "ret"), game=True),
    "scenario_reload": Guest(2, RESULT + ("ret 8",), this=True, game=True),
    "scenario_screen_describe": Guest(0, RESULT + ("ret",), this=True, game=True),
    # What the start-up calls (civ3/game/install.cpp): the global text
    # reader's open, read of a line (of a script's section where a state
    # has one, TEXT_LINES) and close, the language's and the
    # labels' set-up (whose al says whether the labels failed), the popups'
    # OK and Cancel, the explosions' palette and the start-up's fonts; and
    # what the fonts' set-up calls: the popups' script file, the controls'
    # default fonts, the font table's make and its font of a size and
    # style, the font for text without one, the text's colours and the rest
    # of the controls' defaults. The call log has them with their arguments.
    "text_open": Guest(2, RESULT + ("ret",), game=True),
    "text_read_line": Guest(0, RESULT + (f"cmp dword ptr [{TEXT_LINES:#x}], 0", "je 5f", "xor eax, eax",
                                         f"cmp dword ptr [{TEXT_LEFT:#x}], 0", "je 6f",
                                         f"dec dword ptr [{TEXT_LEFT:#x}]", "push esi", "push edi",
                                         f"mov esi, dword ptr [{TEXT_LINES:#x}]",
                                         f"mov edi, dword ptr [{TEXT_LINE_AT:#x}]", "4:", "mov al, byte ptr [esi]",
                                         "mov byte ptr [edi], al", "inc esi", "inc edi", "test al, al", "jnz 4b",
                                         f"mov dword ptr [{TEXT_LINES:#x}], esi", "pop edi", "pop esi",
                                         f"mov eax, dword ptr [{TEXT_LINE_AT:#x}]", "ret",
                                         # At the end, an empty line and none.
                                         "6:", "push ecx", f"mov ecx, dword ptr [{TEXT_LINE_AT:#x}]",
                                         "mov byte ptr [ecx], 0", "pop ecx", "ret",
                                         # Without a script's lines, none.
                                         "5:", "xor eax, eax", "ret"), game=True),
    "text_close": Guest(0, RESULT + ("ret",), game=True),
    "language_set": Guest(1, RESULT + ("ret",), game=True),
    "labels_load": Guest(0, RESULT + ("ret",), game=True),
    "popup_set_cancel_text": Guest(1, RESULT + ("ret",), game=True),
    "popup_set_ok_text": Guest(1, RESULT + ("ret",), game=True),
    "explosion_palette_load": Guest(0, RESULT + ("ret",), game=True),
    "fonts_init": Guest(0, RESULT + ("ret",), game=True),
    "script_set_path": Guest(1, RESULT + ("ret",), game=True),
    "control_set_default_fonts": Guest(3, RESULT + ("ret",), game=True),
    "popup_set_heading_fonts": Guest(3, RESULT + ("ret",), game=True),
    "popup_set_default_fonts": Guest(4, RESULT + ("ret",), game=True),
    "button_set_default_fonts": Guest(3, RESULT + ("ret",), game=True),
    "font_table_create": Guest(5, RESULT + ("ret 20",), this=True, game=True),
    # A font of the table: font_get's.
    "font_table_get": Guest(2, (f"mov dword ptr [{FONT + 4:#x}], {FONT:#x}", f"mov dword ptr [{FONT + 8:#x}], 10",
                                f"mov dword ptr [{FONT + 12:#x}], 12", f"mov dword ptr [{FONT + 16:#x}], 2",
                                f"mov eax, {FONT:#x}", "ret 8"), this=True, game=True),
    "font_set_default": Guest(1, RESULT + ("ret",), game=True),
    "text_colors_set": Guest(1, RESULT + ("ret",), game=True),
    "ui_styles_init": Guest(0, RESULT + ("ret",), game=True),
}
# Their entries per release (variants.py).
STUBS = {
    "steam": {0x006718ac: "calloc", 0x0066885e: "malloc", 0x00669e0b: "realloc", 0x00668816: "free",
              0x006683e1: "operator_new", 0x006683d6: "operator_delete",
              0x0066b1b1: "_amsg_exit", 0x00673547: "setSBUpLow",
              0x0066cec0: "_heap_init", 0x00668917: "exit", 0x00668928: "_exit",
              0x0066b1d6: "fast_error_exit", 0x005786f0: "WinMain",
              0x0066daf5: "_msize", 0x00668d51: "sprintf", 0x004f89d0: "tile_effects_remove",
              0x005e9d40: "tile_destruct", 0x005e5980: "map_refresh_tile",
              0x004b7e30: "city_recompute_yields_and_happiness", 0x0058ac30: "trade_net_road_changed",
              0x004c32d0: "city_stop_working_tile",
              0x0057a150: "city_owner_at", 0x0057a180: "building_owner_at", 0x00579cc0: "combat_occupier_at",
              0x00579ff0: "occupier_at", 0x005b4350: "count_units_at",
              0x005c0c70: "unit_escorters_reset", 0x00402720: "animation_construct",
              0x005c15f0: "unit_add_escorter",
              0x004c8090: "city_animation_setup", 0x005bec70: "deferred_delete",
              0x005dcab0: "error_message",
              0x00668ccf: "eh_vector_constructor_iterator", 0x00668a63: "eh_vector_destructor_iterator",
              0x0063e350: "text_param_int", 0x0063e390: "text_param_string",
              0x0062b460: "text_buffer_check_ptr", 0x0047ccc0: "popup_set_text_key", 0x00639ad0: "popup_add_choice",
              0x0062daf0: "popup_show", 0x004c96b0: "hash_table_look_up", 0x0058bdb0: "trade_net_connected",
              0x0056a7f0: "player_imports_resource", 0x0056a900: "player_count_resource_offers",
              0x00564e30: "player_is_enemy_unit", 0x00576c60: "player_can_build_unit",
              0x00576740: "player_can_build_improvement", 0x004b5260: "city_largest_adjacent_sea",
              0x004c28f0: "city_resisting_citizens", 0x005fe8a0: "map_largest_adjacent_sea",
              0x00603850: "map_has_fresh_water", 0x00603680: "map_river_within", 0x00603750: "map_lake_within",
              0x005e9710: "tile_resource_visible_to", 0x00579700: "map_river_defence_bonus",
              0x005cb670: "unit_army_bonus",
              0x005438f0: "game_preferences_for", 0x00476f70: "mp_despawn",
              0x0056f450: "player_count_aggression", 0x005d9eb0: "unit_bombard_animation",
              0x005c2400: "unit_can_pillage", 0x005c3710: "unit_destroy_tile_improvements",
              0x005c1970: "unit_set_state", 0x005cdb10: "unit_score_kill", 0x005ca720: "unit_despawn",
              0x005d2140: "unit_check_bombard_target", 0x005cffa0: "unit_bombard_tile",
              0x004c8b40: "city_destroy_building", 0x004c18a0: "city_remove_population",
              0x004c8270: "city_bombard_defence", 0x004c8600: "city_naval_bombard_defence",
              0x004c88f0: "city_bombard_building", 0x004c8a30: "city_naval_bombard_building",
              0x004aa330: "fighter_air_bombard_targets", 0x004ef460: "main_screen_tile_on_screen",
              0x004f6140: "main_screen_map_message", 0x004e8090: "main_screen_show_tile",
              0x004f8400: "animator_start_battle", 0x004f7ad0: "animator_run", 0x004f9020: "animator_wait",
              0x004f9100: "animator_play_unit", 0x0046bf90: "mp_check_current_combat",
              0x0055f810: "message_log_add",
              0x00541d30: "play_sound_effect", 0x0046e220: "mp_send_unit_animation",
              0x005d7060: "unit_play_attack_animation", 0x005c96e0: "unit_animate_battle_move",
              0x005dc450: "unit_send_animation", 0x004ab7e0: "fighter_animate_end",
              0x004aef20: "fighter_animate_start", 0x005799c0: "find_nearest_city", 0x00473c80: "mp_send_battle",
              0x00477710: "mp_send_defensive_bombard", 0x0060fc10: "surface_construct",
              0x0060fee0: "surface_destruct", 0x005dc2c0: "unit_leave_group",
              0x00536b80: "path_finder_find", 0x004f6e70: "unit_in_contact_with", 0x005c9990: "unit_animate_move",
              0x005cbde0: "unit_move", 0x005e65e0: "map_food_yield_at", 0x005e6a20: "map_shield_yield_at",
              0x005e6f30: "map_commerce_yield_at", 0x004b76c0: "city_tourism", 0x004b7a70: "city_wealth_income",
              0x004c5130: "city_set_base_moods", 0x004c5220: "city_change_moods",
              0x004c4d30: "city_add_war_happiness", 0x004c4de0: "city_add_war_weariness",
              0x004c5010: "city_add_nationality_unhappiness", 0x004c5410: "city_count_on_continent",
              0x00502450: "culture_building_points", 0x004c2a60: "city_count_citizens_of_race",
              0x004b7c10: "city_recompute_cultural_level", 0x004b3d30: "city_order_cost", 0x00576480: "player_improvement_cost", 0x005766b0: "player_unit_cost", 0x004b6590: "city_confirm_production_switch", 0x004b7430: "city_add_or_remove_tile_yield", 0x004c9eb0: "city_tile_in_area", 0x004b80a0: "city_recompute_food_and_yields", 0x004b7500: "city_update_food_consumption", 0x00565f90: "player_remove_unit_strategies", 0x00565ff0: "player_add_unit_strategies", 0x004e5df0: "main_screen_wonder_started", 0x0041d310: "city_form_refresh", 0x004e2ad0: "main_screen_confirm_population_unit", 0x00575900: "player_spawn_unit", 0x004b7120: "city_unit_experience", 0x004b5c80: "city_raze", 0x00574d60: "player_check_elimination", 0x005d2540: "unit_check_rebase_target", 0x005d6060: "unit_rebase", 0x00473390: "mp_send_unit", 0x004b7050: "city_next_in_queue", 0x00540370: "advisor_close", 0x005ea000: "colony_remove", 0x00571db0: "player_capture_camp", 0x00568730: "player_take_goody_hut", 0x005ea630: "airfield_transfer", 0x005ea420: "airfield_remove", 0x005eaed0: "radar_tower_remove", 0x005eaa30: "outpost_remove", 0x0058a680: "trade_net_recompute_player_connections", 0x0058b1a0: "trade_net_recompute_resources", 0x0058d270: "trade_net_set_unit_path", 0x004c7c50: "city_upgrade_type", 0x004c8510: "city_can_teleport", 0x0056b030: "player_can_do_worker_job", 0x0056af50: "player_has_resources_for_job", 0x0046a320: "unit_can_build_road_to_tile", 0x005e64e0: "map_colony_blocked", 0x00603000: "map_city_site_blocked", 0x005e7890: "map_near_fresh_water", 0x004f5fe0: "main_screen_redraw_tile", 0x004e6bf0: "main_screen_extend_dirty", 0x005c8cb0: "unit_update_sight", 0x00618e20: "window_refresh", 0x004bfd90: "city_show_production_done", 0x00543600: "game_wonder_built", 0x004c0fb0: "city_wonder_lost", 0x004d14b0: "building_text_kind", 0x004d3be0: "civilopedia_link", 0x0063e440: "text_param_link", 0x0062b5a0: "popup_construct", 0x006180d0: "popup_part_construct", 0x00618290: "popup_part_destruct", 0x00427180: "popup_destruct", 0x004a6790: "get_popup_form", 0x00566120: "player_civ_adjective", 0x00566150: "player_civ_noun", 0x00562220: "message_log_add_summary", 0x004c97d0: "city_add_citizen", 0x004b2d20: "citizen_init", 0x00629f50: "text_reader_base_destruct", 0x005b19f0: "spaceship_screen_update", 0x00568b90: "player_set_capital", 0x004c9770: "date_construct_turn", 0x00543630: "game_set_wonder_city", 0x00543610: "game_set_wonder_built", 0x00598bf0: "replay_add", 0x00568f90: "player_recompute_maintenance", 0x004ba270: "city_improvement_gold", 0x004c9b30: "player_set_treasury", 0x004bc030: "city_can_take_outside_shields", 0x004ba2c0: "city_improvement_shields", 0x005de750: "wonder_movie_play", 0x0047d220: "popup_form_set_text", 0x00568a20: "player_wonder_built", 0x0056d6e0: "player_can_research", 0x004782e0: "mp_unlock_technology", 0x0056d9e0: "player_unlock_technology", 0x0058abd0: "trade_net_recompute_city_connections", 0x00566470: "player_recompute_auto_improvements", 0x0056d3c0: "player_recompute_gains", 0x0056d420: "player_recompute_economy", 0x005e79b0: "map_sea_direction", 0x0056ba60: "player_place_barbarian_camp", 0x005674c0: "player_check_contact", 0x0056c230: "player_collect_income", 0x0056a070: "player_pay_unit_maintenance", 0x00569040: "player_improvements_maintenance", 0x005693a0: "player_units_maintenance", 0x0056c370: "player_sell_improvement", 0x0056e370: "player_advance_research", 0x0056c120: "player_update_cities_and_units", 0x00568c20: "player_choose_government", 0x0050a3b0: "player_war_weariness", 0x00568ed0: "player_start_revolution", 0x00502590: "culture_add_turn", 0x0050a6f0: "player_update_war_weariness", 0x0056c410: "player_limit_rates", 0x00589ae0: "palace_add_levels", 0x00589a70: "palace_can_upgrade", 0x00589a50: "palace_upgrade", 0x005895d0: "palace_view_show", 0x0047da70: "player_in_game", 0x005695e0: "player_cities_gold", 0x00569790: "player_cities_corruption", 0x00569690: "player_gold_paid", 0x0056e790: "player_choose_research", 0x00478210: "mp_send_research", 0x004d3e50: "civilopedia_open", 0x005355b0: "diplomacy_screen_open", 0x005e2330: "map_reveal", 0x0052d140: "era_splash_show", 0x00407150: "unit_refresh_art", 0x0050b3e0: "player_city_for_message", 0x0044b450: "player_suggest_research", 0x005a7060: "scenario_era_name", 0x0063ac80: "research_popup_construct", 0x0063af60: "research_popup_clear", 0x0063ae30: "research_popup_destruct", 0x00608170: "popup_13a8_construct", 0x006450d0: "picker_construct", 0x00645d20: "picker_set_parent", 0x006466d0: "picker_add", 0x00645fa0: "picker_select", 0x00645240: "picker_destruct", 0x0063e4c0: "text_param_list", 0x00557a40: "popup_reset_list", 0x005579a0: "popup_reset_text", 0x005b4a60: "tech_picture", 0x00632d50: "popup_picture_set", 0x004d3c30: "civilopedia_tech_of_link", 0x004a3af0: "advisors_open", 0x0062be20: "popup_base_destruct", 0x0062abf0: "table_destruct", 0x00426f70: "popup_1674_destruct", 0x00626b30: "popup_1bec_destruct", 0x00424830: "arena_list_destruct", 0x006081f0: "popup_13a8_destruct", 0x00416c20: "button_destruct", 0x006078d0: "popup_5a4_destruct", 0x005c5180: "unit_choose_stealth_target", 0x005c75a0: "unit_after_win", 0x005d4740: "unit_disembark", 0x005d4120: "unit_disembark_passengers", 0x005cb840: "unit_add_to_army", 0x004764e0: "mp_send_leave_group", 0x00476b30: "mp_send_war", 0x0047d960: "unit_id_list_append", 0x00478aa0: "mp_send_attack", 0x0046c360: "mp_fight", 0x004ef6a0: "main_screen_redraw_explored_tile", 0x004ef440: "main_screen_unit_on_screen", 0x0050bbb0: "player_declare_war", 0x00566280: "player_leader_gender", 0x0056f6c0: "player_capture_city", 0x00577460: "player_spawn_at_capital", 0x00544d70: "government_leader_title", 0x005443a0: "race_player", 0x00589a10: "palace_earn_upgrade", 0x005e57e0: "map_remove_radar_tower", 0x005e58b0: "map_remove_outpost", 0x004ef5c0: "main_screen_draw_tile", 0x004e54d0: "main_screen_hut_message", 0x00603cf0: "map_resource_count", 0x00603d00: "map_set_resource_count", 0x00444250: "game_city_site_ok", 0x00572730: "player_create_city", 0x0056b840: "player_hut_unit_type", 0x0056d780: "player_tech_depth", 0x004736b0: "mp_send_city", 0x004780c0: "mp_send_city_owner", 0x00474bc0: "mp_send_city_name", 0x00473e70: "mp_send_capture", 0x00406c60: "map_direction", 0x004c15d0: "city_add_population", 0x00405e90: "animation_info_has", 0x00406e40: "unit_set_worker_animation", 0x00406f20: "unit_clear_worker_animation", 0x005eb410: "tile_mining_bonus", 0x005eb460: "tile_road_bonus", 0x0058be40: "trade_net_tile_connected", 0x00573110: "player_add_airbase", 0x00573450: "player_add_radar_tower", 0x00573780: "player_add_outpost", 0x005ea260: "airfield_construct", 0x005ead10: "radar_tower_construct", 0x005ea780: "outpost_construct", 0x005ea2e0: "airfield_place", 0x005ead90: "radar_tower_place", 0x005ea800: "outpost_place", 0x004f6040: "main_screen_watches_unit_at", 0x004ba1a0: "city_has_improvements", 0x004c87d0: "city_air_defence", 0x00536c00: "path_finder_in_range", 0x004ab1c0: "fighter_air_combat", 0x005da1d0: "unit_animate_interception", 0x005d97a0: "unit_animate_strike", 0x005d7160: "unit_animate_air_drop", 0x005d7850: "unit_animate_paradrop", 0x00583ba0: "vector_out_of_range", 0x00476db0: "mp_send_unit_action", 0x00478f90: "mp_send_rebase", 0x00477a80: "mp_send_interception", 0x004731e0: "mp_send_unit_moved", 0x0046bd40: "mp_unit_busy", 0x004f92f0: "animator_drop_unit", 0x004f8710: "animator_forget_unit", 0x004070a0: "unit_animation_release", 0x0046e660: "mp_holds_unit", 0x0046e6a0: "mp_forget_unit", 0x00565f30: "player_unit_type_lost", 0x005688b0: "player_set_science_age", 0x00544b80: "player_anarchy_length", 0x00568de0: "player_set_government", 0x00568940: "player_start_golden_age", 0x00427150: "popup_1468_destruct", 0x00476010: "mp_start_revolution", 0x0044c8f0: "unit_has_military_ability", 0x00579e20: "map_military_owner_at", 0x004c5f60: "city_do_upkeep", 0x005ea410: "airbase_reset_airlift", 0x004bac00: "city_plague_turn", 0x004bb070: "city_plague_end", 0x005e5130: "map_resource_runs_out", 0x004ba6e0: "city_catch_plague", 0x00422bf0: "city_form_show", 0x006031b0: "map_resource_site_ok", 0x005e9b50: "tile_start_effect", 0x005e9d10: "tile_stop_effect", 0x004fd330: "volcano_lava", 0x005f8550: "terrain_name", 0x005006f0: "lava_resize", 0x00500930: "lava_out_of_range", 0x00602cb0: "map_camp_site_ok", 0x00618740: "window_set_state", 0x0061c6a0: "window_open", 0x00562120: "message_log_reset", 0x004f9620: "tile_effects_clear", 0x00566250: "player_civ_formal_name", 0x0062ce00: "popup_add_text", 0x006438a0: "text_field_init", 0x005858a0: "map_view_update", 0x00577ad0: "player_ai_greet", 0x00577b70: "player_ai_propose", 0x0050fd30: "diplomacy_form_do_diplomacy", 0x004fad70: "game_check_victory", 0x004ffc10: "game_united_nations_vote", 0x004e8540: "main_screen_end_human_turn", 0x004eae30: "main_screen_new_game", 0x0055b9f0: "game_prepare_start", 0x0064b600: "game_prepare_screens", 0x0055a5e0: "game_start", 0x004f4720: "main_screen_start_turns", 0x005851f0: "sound_start", 0x00548ce0: "history_book_start", 0x005632a0: "message_log_start", 0x005e1140: "map_place_scenario_things", 0x004eba60: "main_screen_debug_start", 0x006231a0: "window_shown", 0x00618320: "cursor_refresh", 0x004e70c0: "input_pause", 0x004e70a0: "input_resume", 0x00558700: "game_start_single", 0x00644c50: "timer_set", 0x0046bda0: "mp_run_game", 0x0047e9a0: "mp_host_end", 0x0064b3d0: "pump_messages_idle", 0x0061c8a0: "window_close", 0x00540490: "sound_stop", 0x005adb60: "game_reset", 0x005404f0: "game_cleanup", 0x005a13f0: "autosave", 0x005a0340: "save_game_dialog", 0x004fe8c0: "game_people_turns", 0x004ff290: "perform_interturn", 0x004fe2e0: "player_reset_unit_animations", 0x004fe210: "player_fortify_unit_animations", 0x00448650: "player_begin_turn", 0x00447c80: "player_review_units", 0x00474cc0: "mp_unit_set_state", 0x00474500: "mp_unit_wake", 0x005cf040: "unit_upgrade_type", 0x004b4da0: "city_reaches_capital", 0x00439c90: "player_ai_warn_intruder", 0x00439f00: "player_ai_threaten_intruder", 0x0043b360: "player_ai_choose_war", 0x0043b5a0: "player_ai_propose_trade", 0x00442c00: "player_ai_would_meet_with", 0x0043ee40: "player_ai_offer_peace", 0x0043d4b0: "player_ai_demand_tribute", 0x0043f5d0: "player_ai_offer_trade", 0x0043f900: "player_ai_offer_demand", 0x0043fb60: "player_ai_offer_gift", 0x00577930: "player_queue_ai_contact", 0x00577980: "player_queue_ai_deal", 0x004e84c0: "main_screen_is_human", 0x004e8460: "main_screen_refresh_units", 0x0044ba90: "player_run_unit_orders", 0x0064b450: "pump_messages", 0x00443d00: "game_ai_diplomacy", 0x00548d80: "history_book_show", 0x00443d70: "game_power_ranking", 0x00566420: "player_has_wonder", 0x00542ab0: "game_update_score_averages", 0x0054ca10: "history_record_turn", 0x00406730: "unit_art_refresh", 0x005bedf0: "interface_update", 0x0056c5a0: "player_do_production_phase", 0x004fe5c0: "world_plague", 0x004fd670: "world_climate", 0x004fe000: "world_resource_upkeep", 0x004fe3b0: "world_mark_culture_leaders", 0x00500a60: "history_years_since", 0x0056d350: "player_begin_unit_turns", 0x005d65b0: "unit_start_turn", 0x004b8d50: "city_requires_improvement_to_grow", 0x004b8f10: "city_count_improvements_with_flag", 0x004b5280: "city_set_up", 0x004b3f20: "city_add_or_remove_improvement", 0x005e3bb0: "territory_recompute_borders", 0x00585fb0: "map_view_refresh", 0x0058b070: "trade_net_add_city", 0x004b3510: "city_base_construct", 0x004b6a70: "city_set_production", 0x00540310: "play_city_sound", 0x004399d0: "city_get_order", 0x004c2150: "city_reset_specialists", 0x00568d70: "city_force_resettlement", 0x004b3cc0: "city_zoom_to", 0x004b32a0: "city_ctpg_construct", 0x004b2e20: "citizen_update_resistance", 0x0044a3b0: "player_recompute_landmasses", 0x00472260: "mp_forget_city", 0x0050a440: "player_cancel_deals", 0x0050d6b0: "player_cancel_pact", 0x0050c230: "player_make_peace", 0x0050b960: "player_make_contact", 0x0056aa60: "player_trade_route_to", 0x004784f0: "mp_send_diplomacy", 0x004f9fb0: "game_end", 0x0049f3e0: "mp_close", 0x004e5870: "main_screen_civ_destroyed", 0x00472300: "mp_drop_player", 0x0044a690: "player_cities_method_4c", 0x0043c340: "player_expire_deals",
              0x00476980: "mp_send_relation", 0x00478b80: "mp_send_end_deal_item", 0x0056a9f0: "player_exchanges_resource_with", 0x00445850: "game_ai_trade_margin", 0x005f1c30: "game_setup_has_alliances", 0x0043c180: "player_ai_add_gold",
              0x0059d690: "serialize_game_data", 0x005a7d60: "scenario_record_size", 0x00543510: "game_record_size",
              0x00565d30: "player_record_size", 0x005e8c00: "map_world_record_size",
              0x0054ce60: "history_record_size", 0x00598ba0: "replay_record_size", 0x0059f450: "save_size",
              0x0060ca60: "sound_is_playing", 0x0060c270: "sound_fade_out", 0x005405a0: "map_music_stop",
              0x00540670: "initialize_map_music", 0x004e4440: "main_screen_select_unit",
              0x004e8390: "main_screen_center_on", 0x004e80e0: "main_screen_center_on_tile",
              0x00564590: "message_log_progress", 0x0059d5b0: "units_set_animations",
              0x0064b4e0: "flush_paint_messages", 0x0059f9d0: "save_file_dialog", 0x0059f1d0: "save_game",
              0x005ee9c0: "date_format", 0x005eee00: "date_format_current",
              0x005a2820: "scenario_read_buildings", 0x005a29f0: "scenario_read_continents",
              0x005a2af0: "scenario_read_difficulties", 0x005a3120: "scenario_read_espionage",
              0x005a3310: "scenario_read_governments", 0x005a33b0: "scenario_read_leaders",
              0x005a3470: "unit_types_read", 0x005a3a10: "scenario_read_civilizations",
              0x005a3bc0: "scenario_read_rules", 0x005a3cb0: "terrains_read", 0x005a41b0: "scenario_read_worker_jobs",
              0x005a4500: "scenario_read_tiles", 0x005a4610: "scenario_read_units",
              0x005a4720: "scenario_read_world_characteristics", 0x005a47b0: "scenario_read_world_map",
              0x005a4800: "scenario_read_world_sizes", 0x00537750: "flavors_read",
              0x005a77b0: "scenario_swap_players", 0x005faa30: "world_characteristics_read",
              0x006038a0: "world_map_reset", 0x00604030: "world_map_read", 0x00603b40: "map_allocate_tiles",
              0x005f9a40: "tile_read_biq", 0x005f06e0: "continent_construct", 0x005f0770: "continent_reset",
              0x005f0820: "continent_read", 0x005e8140: "map_clear_continents", 0x005e8160: "map_add_continent",
              0x005e8260: "map_finish_continents",
              0x005a4fd0: "scenario_write_cities", 0x005a5050: "scenario_write_colonies",
              0x005a50d0: "scenario_write_continents", 0x005a5170: "scenario_write_game_setup",
              0x005a51c0: "scenario_write_leaders", 0x005a5240: "scenario_write_civilizations",
              0x005a52c0: "scenario_write_start_locations", 0x005a5340: "scenario_write_techs",
              0x005a53c0: "scenario_write_terrains", 0x005a5440: "scenario_write_worker_jobs",
              0x005a54c0: "scenario_write_tiles", 0x005a5540: "scenario_write_units",
              0x005a55c0: "scenario_write_world_characteristics", 0x005a5610: "scenario_write_world_map",
              0x005a5660: "scenario_write_world_sizes", 0x005a80e0: "scenario_save_to_stream",
              0x005a7f40: "scenario_load_from_stream", 0x005a8b60: "scenario_load",
              0x005a5e30: "scenario_resolve", 0x004cd290: "map_resource_sprite", 0x006101f0: "surface_init", 0x0060ff60: "surface_release",
              0x00610360: "pcx_read", 0x00608500: "sprite_copy_surface", 0x006083d0: "sprite_from_surface",
              0x006186d0: "window_set_rect", 0x00623410: "window_draw", 0x0061f640: "window_show",
              0x00625450: "button_create", 0x00625850: "button_set_tooltip", 0x00566180: "player_leader_name",
              0x006348a0: "list_box_clear", 0x00638bf0: "list_box_add", 0x006349d0: "list_box_select",
              0x00626e60: "window_set_bounds", 0x00627160: "window_set_font", 0x006271c0: "window_set_text_color",
              0x00557980: "font_get", 0x005a8fc0: "scenario_reload", 0x005aca70: "scenario_screen_describe",
              0x00629d20: "text_open", 0x00629d50: "text_read_line", 0x00629d00: "text_close",
              0x0064b6d0: "language_set", 0x0055b7c0: "labels_load", 0x0062cd70: "popup_set_cancel_text",
              0x0062cce0: "popup_set_ok_text", 0x00556770: "explosion_palette_load", 0x00558290: "fonts_init",
              0x006309f0: "script_set_path", 0x006272b0: "control_set_default_fonts",
              0x00630f00: "popup_set_heading_fonts", 0x00630da0: "popup_set_default_fonts",
              0x00625750: "button_set_default_fonts", 0x0064f050: "font_table_create",
              0x0064f300: "font_table_get", 0x0064fef0: "font_set_default", 0x00619a00: "text_colors_set",
              0x00557ae0: "ui_styles_init"},
    "gog": {0x00653832: "calloc", 0x00649fa7: "malloc", 0x0064b4fa: "realloc", 0x00649ebe: "free",
            0x00649a8b: "operator_new", 0x00649a80: "operator_delete",
            0x0064caf8: "_amsg_exit", 0x00655497: "setSBUpLow",
            0x0064e3c5: "_heap_init", 0x0064a10e: "exit", 0x0064a11f: "_exit",
            0x0064cb1d: "fast_error_exit", 0x0056bf90: "WinMain",
            0x0064f6f0: "_msize", 0x0064a531: "sprintf", 0x004ef9f0: "tile_effects_remove",
            0x005da7d0: "tile_destruct", 0x005d6500: "map_refresh_tile",
            0x004b0e80: "city_recompute_yields_and_happiness", 0x0057def0: "trade_net_road_changed",
            0x004bbc80: "city_stop_working_tile",
            0x0056d770: "city_owner_at", 0x0056d7a0: "building_owner_at", 0x0056d340: "combat_occupier_at",
            0x0056d630: "occupier_at", 0x005a6060: "count_units_at",
            0x005b2370: "unit_escorters_reset", 0x00402270: "animation_construct",
            0x005b2cd0: "unit_add_escorter",
            0x004c0ac0: "city_animation_setup", 0x005b0380: "deferred_delete",
            0x005cdac0: "error_message",
            0x0064a4af: "eh_vector_constructor_iterator", 0x0064a257: "eh_vector_destructor_iterator",
            0x0061c570: "text_param_int", 0x0061c5a0: "text_param_string",
            0x0060f6a0: "text_buffer_check_ptr", 0x00495840: "popup_set_text_key", 0x006193a0: "popup_add_choice",
            0x00611530: "popup_show", 0x004c1f80: "hash_table_look_up", 0x0057f0a0: "trade_net_connected",
            0x0055e730: "player_imports_resource", 0x0055e850: "player_count_resource_offers",
            0x00558f70: "player_is_enemy_unit", 0x0056a7c0: "player_can_build_unit",
            0x0056a2a0: "player_can_build_improvement", 0x004ae280: "city_largest_adjacent_sea",
            0x004bb2a0: "city_resisting_citizens", 0x005eedb0: "map_largest_adjacent_sea",
            0x005f39e0: "map_has_fresh_water", 0x005f37f0: "map_river_within", 0x005f38c0: "map_lake_within",
            0x005da1a0: "tile_resource_visible_to", 0x0056cd80: "map_river_defence_bonus",
            0x005bcae0: "unit_army_bonus",
            0x005392d0: "game_preferences_for", 0x00474140: "mp_despawn",
            0x005631b0: "player_count_aggression", 0x005caf80: "unit_bombard_animation",
            0x005b3ab0: "unit_can_pillage", 0x005b4dc0: "unit_destroy_tile_improvements",
            0x005b3040: "unit_set_state", 0x005bef00: "unit_score_kill", 0x005bbbc0: "unit_despawn",
            0x005c3510: "unit_check_bombard_target", 0x005c1410: "unit_bombard_tile",
            0x004c1590: "city_destroy_building", 0x004ba230: "city_remove_population",
            0x004c0c70: "city_bombard_defence", 0x004c1000: "city_naval_bombard_defence",
            0x004c1320: "city_bombard_building", 0x004c1470: "city_naval_bombard_building",
            0x004a36c0: "fighter_air_bombard_targets", 0x004e69f0: "main_screen_tile_on_screen",
            0x004ed220: "main_screen_map_message", 0x004df6b0: "main_screen_show_tile",
            0x004ef410: "animator_start_battle", 0x004eeb20: "animator_run", 0x004f0010: "animator_wait",
            0x004f00f0: "animator_play_unit", 0x004697b0: "mp_check_current_combat",
            0x005540d0: "message_log_add",
            0x00537700: "play_sound_effect", 0x0046b9f0: "mp_send_unit_animation",
            0x005c8180: "unit_play_attack_animation", 0x005babb0: "unit_animate_battle_move",
            0x005cd490: "unit_send_animation", 0x004a4b30: "fighter_animate_end",
            0x004a8240: "fighter_animate_start", 0x0056d040: "find_nearest_city", 0x00471180: "mp_send_battle",
            0x004748c0: "mp_send_defensive_bombard", 0x005fc420: "surface_construct",
            0x005fc580: "surface_destruct", 0x005cd300: "unit_leave_group",
            0x0052c720: "path_finder_find", 0x004edf20: "unit_in_contact_with", 0x005bae60: "unit_animate_move",
            0x005bd220: "unit_move", 0x005d7180: "map_food_yield_at", 0x005d75f0: "map_shield_yield_at",
            0x005d7ad0: "map_commerce_yield_at", 0x004b0710: "city_tourism", 0x004b0ac0: "city_wealth_income",
            0x004bdad0: "city_set_base_moods", 0x004bdbe0: "city_change_moods",
            0x004bd6d0: "city_add_war_happiness", 0x004bd780: "city_add_war_weariness",
            0x004bd9b0: "city_add_nationality_unhappiness", 0x004bdde0: "city_count_on_continent",
            0x004f8ce0: "culture_building_points", 0x004bb410: "city_count_citizens_of_race",
            0x004b0c60: "city_recompute_cultural_level", 0x004acd70: "city_order_cost", 0x00569fe0: "player_improvement_cost", 0x0056a210: "player_unit_cost", 0x004af5d0: "city_confirm_production_switch", 0x004b0470: "city_add_or_remove_tile_yield", 0x004c2680: "city_tile_in_area", 0x004b10f0: "city_recompute_food_and_yields", 0x004b0540: "city_update_food_consumption", 0x0055a080: "player_remove_unit_strategies", 0x0055a0e0: "player_add_unit_strategies", 0x004dd420: "main_screen_wonder_started", 0x0041c0b0: "city_form_refresh", 0x004da120: "main_screen_confirm_population_unit", 0x005694d0: "player_spawn_unit", 0x004b0160: "city_unit_experience", 0x004aecc0: "city_raze", 0x00568950: "player_check_elimination", 0x005c3900: "unit_check_rebase_target", 0x005c71c0: "unit_rebase", 0x004708b0: "mp_send_unit", 0x004b0090: "city_next_in_queue", 0x00535d80: "advisor_close", 0x005daa90: "colony_remove", 0x00565a00: "player_capture_camp", 0x0055c6b0: "player_take_goody_hut", 0x005db0d0: "airfield_transfer", 0x005daec0: "airfield_remove", 0x005db990: "radar_tower_remove", 0x005db4e0: "outpost_remove", 0x0057d980: "trade_net_recompute_player_connections", 0x0057e450: "trade_net_recompute_resources", 0x00580540: "trade_net_set_unit_path", 0x004c0690: "city_upgrade_type", 0x004c0f00: "city_can_teleport", 0x0055efa0: "player_can_do_worker_job", 0x0055eeb0: "player_has_resources_for_job", 0x00467c70: "unit_can_build_road_to_tile", 0x005d7080: "map_colony_blocked", 0x005f3160: "map_city_site_blocked", 0x005d8400: "map_near_fresh_water", 0x004ed0c0: "main_screen_redraw_tile", 0x004de210: "main_screen_extend_dirty", 0x005ba1d0: "unit_update_sight", 0x006027c0: "window_refresh", 0x004b8740: "city_show_production_done", 0x00538fe0: "game_wonder_built", 0x004b9950: "city_wonder_lost", 0x004c9860: "building_text_kind", 0x004cbba0: "civilopedia_link", 0x0061c620: "text_param_link", 0x0060f760: "popup_construct", 0x00601e20: "popup_part_construct", 0x00601f20: "popup_part_destruct", 0x00425a60: "popup_destruct", 0x0049fc50: "get_popup_form", 0x0055a210: "player_civ_adjective", 0x0055a240: "player_civ_noun", 0x005565b0: "message_log_add_summary", 0x004c2040: "city_add_citizen", 0x004abd90: "citizen_init", 0x0060e7f0: "text_reader_base_destruct", 0x005a3910: "spaceship_screen_update", 0x0055cb20: "player_set_capital", 0x004c1f20: "date_construct_turn", 0x00539010: "game_set_wonder_city", 0x00538ff0: "game_set_wonder_built", 0x0058b5d0: "replay_add", 0x0055cf10: "player_recompute_maintenance", 0x004b32f0: "city_improvement_gold", 0x004c2350: "player_set_treasury", 0x004b5050: "city_can_take_outside_shields", 0x004b3340: "city_improvement_shields", 0x005cf640: "wonder_movie_play", 0x0047a430: "popup_form_set_text", 0x0055c9a0: "player_wonder_built", 0x00561580: "player_can_research", 0x00475460: "mp_unlock_technology", 0x00561860: "player_unlock_technology", 0x0057de90: "trade_net_recompute_city_connections", 0x0055a560: "player_recompute_auto_improvements", 0x00561290: "player_recompute_gains", 0x005612f0: "player_recompute_economy", 0x005d8520: "map_sea_direction", 0x0055f9f0: "player_place_barbarian_camp", 0x0055b540: "player_check_contact", 0x00560160: "player_collect_income", 0x0055dfd0: "player_pay_unit_maintenance", 0x0055cfb0: "player_improvements_maintenance", 0x0055d310: "player_units_maintenance", 0x00560280: "player_sell_improvement", 0x00562200: "player_advance_research", 0x00560050: "player_update_cities_and_units", 0x0055cbb0: "player_choose_government", 0x005007b0: "player_war_weariness", 0x0055ce50: "player_start_revolution", 0x004f8e20: "culture_add_turn", 0x00500ad0: "player_update_war_weariness", 0x00560320: "player_limit_rates", 0x0057cda0: "palace_add_levels", 0x0057cd30: "palace_can_upgrade", 0x0057cd10: "palace_upgrade", 0x0057c8a0: "palace_view_show", 0x00495f80: "player_in_game", 0x0055d550: "player_cities_gold", 0x0055d6f0: "player_cities_corruption", 0x0055d600: "player_gold_paid", 0x005625d0: "player_choose_research", 0x00475390: "mp_send_research", 0x004cbe10: "civilopedia_open", 0x0052b170: "diplomacy_screen_open", 0x005d3030: "map_reveal", 0x00523080: "era_splash_show", 0x00406b40: "unit_refresh_art", 0x00501760: "player_city_for_message", 0x00449530: "player_suggest_research", 0x005995a0: "scenario_era_name", 0x00619c10: "research_popup_construct", 0x00619db0: "research_popup_clear", 0x00619d30: "research_popup_destruct", 0x005f7e50: "popup_13a8_construct", 0x006208a0: "picker_construct", 0x006214b0: "picker_set_parent", 0x00621c50: "picker_add", 0x00621610: "picker_select", 0x00620a30: "picker_destruct", 0x0061c690: "text_param_list", 0x0054cb90: "popup_reset_list", 0x0054caf0: "popup_reset_text", 0x005a67f0: "tech_picture", 0x00614d90: "popup_picture_set", 0x004cbbf0: "civilopedia_tech_of_link", 0x0049d070: "advisors_open", 0x0060fdf0: "popup_base_destruct", 0x0060f070: "table_destruct", 0x00425850: "popup_1674_destruct", 0x0060bfc0: "popup_1bec_destruct", 0x00423270: "arena_list_destruct", 0x005f7e80: "popup_13a8_destruct", 0x00416000: "button_destruct", 0x005f78d0: "popup_5a4_destruct", 0x005b6820: "unit_choose_stealth_target", 0x005b8b50: "unit_after_win", 0x005c59b0: "unit_disembark", 0x005c5420: "unit_disembark_passengers", 0x005bcc90: "unit_add_to_army", 0x004736b0: "mp_send_leave_group", 0x00473d00: "mp_send_war", 0x0047a780: "unit_id_list_append", 0x00475c20: "mp_send_attack", 0x00469b70: "mp_fight", 0x004e6c30: "main_screen_redraw_explored_tile", 0x004e69d0: "main_screen_unit_on_screen", 0x00501f20: "player_declare_war", 0x0055a370: "player_leader_gender", 0x00563410: "player_capture_city", 0x0056afb0: "player_spawn_at_capital", 0x0053aa50: "government_leader_title", 0x00539d60: "race_player", 0x0057ccd0: "palace_earn_upgrade", 0x005d6360: "map_remove_radar_tower", 0x005d6430: "map_remove_outpost", 0x004e6b50: "main_screen_draw_tile", 0x004dcaf0: "main_screen_hut_message", 0x005f3e70: "map_resource_count", 0x005f3e80: "map_set_resource_count", 0x00442480: "game_city_site_ok", 0x005663c0: "player_create_city", 0x0055f7b0: "player_hut_unit_type", 0x00561620: "player_tech_depth", 0x00470bd0: "mp_send_city", 0x00475240: "mp_send_city_owner", 0x004720b0: "mp_send_city_name", 0x00471370: "mp_send_capture", 0x004066e0: "map_direction", 0x004b9f60: "city_add_population", 0x00405890: "animation_info_has", 0x004068e0: "unit_set_worker_animation", 0x004069c0: "unit_clear_worker_animation", 0x005dbec0: "tile_mining_bonus", 0x005dbf10: "tile_road_bonus", 0x0057f130: "trade_net_tile_connected", 0x00566d50: "player_add_airbase", 0x00567080: "player_add_radar_tower", 0x005673a0: "player_add_outpost", 0x005dad00: "airfield_construct", 0x005db7d0: "radar_tower_construct", 0x005db230: "outpost_construct", 0x005dad80: "airfield_place", 0x005db850: "radar_tower_place", 0x005db2b0: "outpost_place", 0x004ed120: "main_screen_watches_unit_at", 0x004b3220: "city_has_improvements", 0x004c11e0: "city_air_defence", 0x0052c7a0: "path_finder_in_range", 0x004a4520: "fighter_air_combat", 0x005cb2a0: "unit_animate_interception", 0x005ca860: "unit_animate_strike", 0x005c8280: "unit_animate_air_drop", 0x005c8930: "unit_animate_paradrop", 0x00576cd0: "vector_out_of_range", 0x00473f80: "mp_send_unit_action", 0x00476110: "mp_send_rebase", 0x00474c30: "mp_send_interception", 0x00470700: "mp_send_unit_moved", 0x00469590: "mp_unit_busy", 0x004f02c0: "animator_drop_unit", 0x004ef740: "animator_forget_unit", 0x00406200: "unit_animation_release", 0x0046be30: "mp_holds_unit", 0x0046be70: "mp_forget_unit", 0x0055a020: "player_unit_type_lost", 0x0055c830: "player_set_science_age", 0x0053a860: "player_anarchy_length", 0x0055cd60: "player_set_government", 0x0055c8c0: "player_start_golden_age", 0x00425a30: "popup_1468_destruct", 0x004731e0: "mp_start_revolution", 0x0044a950: "unit_has_military_ability", 0x0056d480: "map_military_owner_at", 0x004be970: "city_do_upkeep", 0x005daeb0: "airbase_reset_airlift", 0x004b3c30: "city_plague_turn", 0x004b4090: "city_plague_end", 0x005d5d00: "map_resource_runs_out", 0x004b3700: "city_catch_plague", 0x004216a0: "city_form_show", 0x005f3320: "map_resource_site_ok", 0x005da5e0: "tile_start_effect", 0x005da7a0: "tile_stop_effect", 0x004f4040: "volcano_lava", 0x005e8d00: "terrain_name", 0x0058bf70: "lava_resize", 0x004f72e0: "lava_out_of_range", 0x005f2df0: "map_camp_site_ok", 0x00602230: "window_set_state", 0x00605010: "window_open", 0x005564b0: "message_log_reset", 0x004f0550: "tile_effects_clear", 0x0055a340: "player_civ_formal_name", 0x00610b30: "popup_add_text", 0x0061faa0: "text_field_init", 0x00578780: "map_view_update", 0x0056b5e0: "player_ai_greet", 0x0056b680: "player_ai_propose", 0x00505f40: "diplomacy_form_do_diplomacy", 0x004f1b60: "game_check_victory", 0x004f6810: "game_united_nations_vote", 0x004dfb90: "main_screen_end_human_turn", 0x004e26a0: "main_screen_new_game", 0x005508c0: "game_prepare_start", 0x00626a20: "game_prepare_screens", 0x0054f5d0: "game_start", 0x004eb8a0: "main_screen_start_turns", 0x005780e0: "sound_start", 0x0053e860: "history_book_start", 0x005574d0: "message_log_start", 0x005d1ea0: "map_place_scenario_things", 0x004e3210: "main_screen_debug_start", 0x00609ba0: "window_shown", 0x00601f80: "cursor_refresh", 0x004de6e0: "input_pause", 0x004de6c0: "input_resume", 0x0054d840: "game_start_single", 0x006205d0: "timer_set", 0x004695f0: "mp_run_game", 0x0047b520: "mp_host_end", 0x00626860: "pump_messages_idle", 0x006051c0: "window_close", 0x00535ea0: "sound_stop", 0x0059fd80: "game_reset", 0x00535f00: "game_cleanup", 0x00593c30: "autosave", 0x00592c50: "save_game_dialog", 0x004f5550: "game_people_turns", 0x004f5ef0: "perform_interturn", 0x004f4f70: "player_reset_unit_animations", 0x004f4ea0: "player_fortify_unit_animations", 0x00446840: "player_begin_turn", 0x00445ea0: "player_review_units", 0x00472190: "mp_unit_set_state", 0x00471a20: "mp_unit_wake", 0x005c04a0: "unit_upgrade_type", 0x004addc0: "city_reaches_capital", 0x004380f0: "player_ai_warn_intruder", 0x00438370: "player_ai_threaten_intruder", 0x004397f0: "player_ai_choose_war", 0x00439a10: "player_ai_propose_trade", 0x00440e10: "player_ai_would_meet_with", 0x0043d160: "player_ai_offer_peace", 0x0043b880: "player_ai_demand_tribute", 0x0043d8c0: "player_ai_offer_trade", 0x0043dbc0: "player_ai_offer_demand", 0x0043de10: "player_ai_offer_gift", 0x0056b450: "player_queue_ai_contact", 0x0056b4a0: "player_queue_ai_deal", 0x004dfb10: "main_screen_is_human", 0x004dfab0: "main_screen_refresh_units", 0x00449b20: "player_run_unit_orders", 0x006268c0: "pump_messages", 0x00441f10: "game_ai_diplomacy", 0x0053e900: "history_book_show", 0x00441f80: "game_power_ranking", 0x0055a510: "player_has_wonder", 0x00538480: "game_update_score_averages", 0x00542230: "history_record_turn", 0x00406120: "unit_art_refresh", 0x005b04f0: "interface_update", 0x005604b0: "player_do_production_phase", 0x004f5250: "world_plague", 0x004f4380: "world_climate", 0x004f4cb0: "world_resource_upkeep", 0x004f5040: "world_mark_culture_leaders", 0x004f73e0: "history_years_since", 0x00561220: "player_begin_unit_turns", 0x005c7700: "unit_start_turn", 0x004b1dc0: "city_requires_improvement_to_grow", 0x004b1f90: "city_count_improvements_with_flag", 0x004ae2a0: "city_set_up", 0x004acf40: "city_add_or_remove_improvement", 0x005d4830: "territory_recompute_borders", 0x00578e90: "map_view_refresh", 0x0057e320: "trade_net_add_city", 0x004ac590: "city_base_construct", 0x004afab0: "city_set_production", 0x00535d20: "play_city_sound", 0x00437e30: "city_get_order", 0x004baaf0: "city_reset_specialists", 0x0055cd00: "city_force_resettlement", 0x004acd20: "city_zoom_to", 0x004ac310: "city_ctpg_construct", 0x004abe90: "citizen_update_resistance", 0x004484c0: "player_recompute_landmasses", 0x0046f7e0: "mp_forget_city", 0x00500830: "player_cancel_deals", 0x00503a10: "player_cancel_pact", 0x005025b0: "player_make_peace", 0x00501cd0: "player_make_contact", 0x0055e9b0: "player_trade_route_to", 0x00475670: "mp_send_diplomacy", 0x004f0e60: "game_end", 0x00499940: "mp_close", 0x004dce90: "main_screen_civ_destroyed", 0x0046f880: "mp_drop_player", 0x00448790: "player_cities_method_4c", 0x0043a790: "player_expire_deals",
            0x00473b50: "mp_send_relation", 0x00475d00: "mp_send_end_deal_item", 0x0055e940: "player_exchanges_resource_with", 0x00443a40: "game_ai_trade_margin", 0x005e2420: "game_setup_has_alliances", 0x0043a5d0: "player_ai_add_gold",
            0x00590030: "serialize_game_data", 0x0059a270: "scenario_record_size", 0x00538ef0: "game_record_size",
            0x00559e30: "player_record_size", 0x005d9740: "map_world_record_size",
            0x00542670: "history_record_size", 0x0058b580: "replay_record_size", 0x00591e20: "save_size",
            0x005fa8d0: "sound_is_playing", 0x005fa500: "sound_fade_out", 0x00535fb0: "map_music_stop",
            0x00536080: "initialize_map_music", 0x004dba70: "main_screen_select_unit",
            0x004df9e0: "main_screen_center_on", 0x004df700: "main_screen_center_on_tile",
            0x00558700: "message_log_progress", 0x0058ff50: "units_set_animations",
            0x00626920: "flush_paint_messages", 0x00592380: "save_file_dialog", 0x00591bb0: "save_game",
            0x005df2b0: "date_format", 0x005df5d0: "date_format_current",
            0x00594ff0: "scenario_read_buildings", 0x005951c0: "scenario_read_continents",
            0x005952c0: "scenario_read_difficulties", 0x005958f0: "scenario_read_espionage",
            0x00595ae0: "scenario_read_governments", 0x00595b80: "scenario_read_leaders",
            0x00595c40: "unit_types_read", 0x005961f0: "scenario_read_civilizations",
            0x005963a0: "scenario_read_rules", 0x00596490: "terrains_read", 0x00596990: "scenario_read_worker_jobs",
            0x00596ce0: "scenario_read_tiles", 0x00596de0: "scenario_read_units",
            0x00596ef0: "scenario_read_world_characteristics", 0x00596f80: "scenario_read_world_map",
            0x00596fd0: "scenario_read_world_sizes", 0x0052d2c0: "flavors_read",
            0x00599cf0: "scenario_swap_players", 0x005eb1e0: "world_characteristics_read",
            0x005f3a30: "world_map_reset", 0x005f41b0: "world_map_read", 0x005f3cc0: "map_allocate_tiles",
            0x005ea1f0: "tile_read_biq", 0x005e0e90: "continent_construct", 0x005e0f30: "continent_reset",
            0x005e0fe0: "continent_read", 0x005d8cb0: "map_clear_continents", 0x005d8cd0: "map_add_continent",
            0x005d8dc0: "map_finish_continents",
            0x00597790: "scenario_write_cities", 0x00597800: "scenario_write_colonies",
            0x00597870: "scenario_write_continents", 0x00597910: "scenario_write_game_setup",
            0x00597960: "scenario_write_leaders", 0x005979d0: "scenario_write_civilizations",
            0x00597a50: "scenario_write_start_locations", 0x00597ac0: "scenario_write_techs",
            0x00597b30: "scenario_write_terrains", 0x00597bb0: "scenario_write_worker_jobs",
            0x00597c20: "scenario_write_tiles", 0x00597ca0: "scenario_write_units",
            0x00597d10: "scenario_write_world_characteristics", 0x00597d60: "scenario_write_world_map",
            0x00597db0: "scenario_write_world_sizes", 0x0059a5e0: "scenario_save_to_stream",
            0x0059a440: "scenario_load_from_stream", 0x0059b030: "scenario_load",
            0x00598580: "scenario_resolve", 0x004c59e0: "map_resource_sprite", 0x005fc710: "surface_init", 0x005fc5f0: "surface_release",
            0x005fc820: "pcx_read", 0x005f8080: "sprite_copy_surface", 0x005f7f90: "sprite_from_surface",
            0x006021e0: "window_set_rect", 0x00609d90: "window_draw", 0x00607260: "window_show",
            0x0060b050: "button_create", 0x0060b370: "button_set_tooltip", 0x0055a270: "player_leader_name",
            0x00615e80: "list_box_clear", 0x00618a10: "list_box_add", 0x00615f20: "list_box_select",
            0x0060c4b0: "window_set_bounds", 0x0060ca60: "window_set_font", 0x0060ca90: "window_set_text_color",
            0x0054cad0: "font_get", 0x0059b480: "scenario_reload", 0x0059ed20: "scenario_screen_describe",
            0x0060e6b0: "text_open", 0x0060e6d0: "text_read_line", 0x0060e6a0: "text_close",
            0x00628af0: "language_set", 0x005506a0: "labels_load", 0x00610aa0: "popup_set_cancel_text",
            0x00610a10: "popup_set_ok_text", 0x0054b9a0: "explosion_palette_load", 0x0054d3e0: "fonts_init",
            0x00613760: "script_set_path", 0x0060cb20: "control_set_default_fonts",
            0x00613ae0: "popup_set_heading_fonts", 0x006139e0: "popup_set_default_fonts",
            0x0060b2b0: "button_set_default_fonts", 0x0062bbb0: "font_table_create",
            0x0062bd60: "font_table_get", 0x0062c7b0: "font_set_default", 0x006031b0: "text_colors_set",
            0x0054cc30: "ui_styles_init"},
}
# The AI's value of a deal's (#205), by the AI's own code.
STUBS["steam"].update({0x0043a000: "player_ai_adjust_value",
                       0x0044b4b0: "player_ai_map_value", 0x0044ab10: "player_ai_tech_value",
                       0x0056acf0: "player_can_import_from", 0x0056a7c0: "player_uses_received_resource"})
STUBS["gog"].update({0x00438470: "player_ai_adjust_value",
                     0x00449590: "player_ai_map_value", 0x00448bf0: "player_ai_tech_value",
                     0x0055ec40: "player_can_import_from", 0x0055e700: "player_uses_received_resource"})
STUBS["steam"].update({0x00475a70: "mp_send_espionage", 0x005023c0: "culture_opinion",
                       0x0044c5b0: "player_ai_propaganda_target", 0x0044c780: "player_ai_sabotage_target",
                       0x00530b20: "espionage_establish_embassy", 0x00530eb0: "espionage_investigate_city",
                       0x00531050: "espionage_steal_tech", 0x00531710: "espionage_steal_world_map",
                       0x00531b10: "espionage_plant_spy", 0x00531e50: "espionage_steal_plans",
                       0x00532290: "espionage_spread_propaganda", 0x005326b0: "espionage_sabotage_production",
                       0x00532b20: "espionage_expose_spy", 0x00567300: "player_reveal_map",
                       0x004c4660: "city_recompute_happiness", 0x0044c540: "player_best_tech_from"})
STUBS["gog"].update({0x00472c90: "mp_send_espionage", 0x004f8c50: "culture_opinion",
                     0x0044a630: "player_ai_propaganda_target", 0x0044a800: "player_ai_sabotage_target",
                     0x00526870: "espionage_establish_embassy", 0x00526c00: "espionage_investigate_city",
                     0x00526da0: "espionage_steal_tech", 0x00527470: "espionage_steal_world_map",
                     0x00527870: "espionage_plant_spy", 0x00527bb0: "espionage_steal_plans",
                     0x00527fc0: "espionage_spread_propaganda", 0x005283e0: "espionage_sabotage_production",
                     0x00528800: "espionage_expose_spy", 0x0055b3a0: "player_reveal_map",
                     0x004bcff0: "city_recompute_happiness", 0x0044a5b0: "player_best_tech_from"})
STUBS["steam"].update({0x005c1840: "unit_set_escortee", 0x0044ee40: "unit_find_transport",
                       0x004506b0: "unit_ai_wait_for_escorts", 0x005c1e10: "unit_found_city",
                       0x005c2320: "unit_join_city", 0x005cae50: "unit_disband", 0x005d3df0: "unit_load",
                       0x00573ab0: "player_optimal_city_count", 0x0044f4a0: "unit_site_unclaimed",
                       0x005e65e0: "map_food_yield_at", 0x005e6a20: "map_shield_yield_at",
                       0x005e6f30: "map_commerce_yield_at",
                       0x004bbdb0: "city_can_draft", 0x004bbf50: "city_draft", 0x004bd0a0: "city_hurry",
                       0x005724c0: "player_research_turns", 0x005c3bf0: "unit_attack_tile", 0x00469090: "unit_wait", 0x0044f660: "unit_ai_seek_city", 0x0044fd70: "unit_ai_seek_victory_location",
                       0x00451b80: "unit_ai_barbarian", 0x00452860: "unit_ai_offence", 0x00454600: "unit_ai_defence", 0x00457310: "unit_ai_move_artillery", 0x00457850: "unit_ai_explore", 0x00457990: "unit_ai_army", 0x004588f0: "unit_ai_cruise_missile", 0x00458a50: "unit_ai_air_bombard", 0x00459bb0: "unit_ai_air_defence", 0x0045a2e0: "unit_ai_naval_power", 0x0045bf00: "unit_ai_air_transport", 0x0045c380: "unit_ai_naval_transport", 0x0045e2b0: "unit_ai_carrier", 0x004622a0: "unit_ai_move_leader", 0x004626b0: "unit_ai_nuke", 0x00462940: "unit_ai_icbm", 0x00462a20: "unit_ai_naval_missile", 0x00463300: "unit_ai_king", 0x005d1a90: "unit_sacrifice"})
STUBS["gog"].update({0x005b2f10: "unit_set_escortee", 0x0044ce50: "unit_find_transport",
                     0x0044e610: "unit_ai_wait_for_escorts", 0x005b34c0: "unit_found_city",
                     0x005b39d0: "unit_join_city", 0x005bc300: "unit_disband", 0x005c5110: "unit_load",
                     0x005676c0: "player_optimal_city_count", 0x0044d450: "unit_site_unclaimed",
                     0x005d7180: "map_food_yield_at", 0x005d75f0: "map_shield_yield_at",
                     0x005d7ad0: "map_commerce_yield_at",
                     0x004b4dd0: "city_can_draft", 0x004b4f70: "city_draft", 0x004b6010: "city_hurry",
                     0x00566140: "player_research_turns", 0x005b5280: "unit_attack_tile", 0x00466a60: "unit_wait", 0x0044d610: "unit_ai_seek_city", 0x0044dd00: "unit_ai_seek_victory_location",
                     0x0044fae0: "unit_ai_barbarian", 0x004507b0: "unit_ai_offence", 0x00452510: "unit_ai_defence", 0x00455140: "unit_ai_move_artillery", 0x00455690: "unit_ai_explore", 0x004557d0: "unit_ai_army", 0x004566e0: "unit_ai_cruise_missile", 0x00456840: "unit_ai_air_bombard", 0x004579e0: "unit_ai_air_defence", 0x00458120: "unit_ai_naval_power", 0x00459ce0: "unit_ai_air_transport", 0x0045a170: "unit_ai_naval_transport", 0x0045bf90: "unit_ai_carrier", 0x0045fed0: "unit_ai_move_leader", 0x004602c0: "unit_ai_nuke", 0x00460540: "unit_ai_icbm", 0x00460620: "unit_ai_naval_missile", 0x00460ee0: "unit_ai_king", 0x005c2e80: "unit_sacrifice"})


# A scenario's map (map_scenario.py, #225): what its functions call that
# needs the rest of the process (the progress dialog, the resources'
# counts, the tiles' survey, the redraws, the game's array per landmass,
# the trade network's set-up, a colony, a victory location and the
# generator's start locations), and their own steps, whose tests the
# callers' tests leave to them.
SCENARIO_STUBS = [(0x005644E0, 0x00558650, "message_log_begin_progress", 3, True),
                  (0x00603D20, 0x005F3EA0, "map_alloc_resource_counts", 0, True),
                  (0x005E2420, 0x005D3100, "map_mark_chokepoints", 0, True),
                  (0x005799B0, 0x0056D030, "request_redraw", 0, False),
                  (0x00542D70, 0x00538750, "game_resize_continents", 1, True),
                  (0x0058BF30, 0x0057F210, "trade_net_set_up", 0, True),
                  (0x00585B20, 0x00578A00, "map_view_redraw_tiles", 1, True),
                  (0x00572DD0, 0x00566A20, "player_add_colony", 4, True),
                  (0x005E8590, 0x005D90E0, "map_add_victory_location", 3, True),
                  (0x005FE9C0, 0x005EEEE0, "map_place_start_locations", 5, True),
                  (0x005E0C40, 0x005D1980, "map_place_scenario_start_locations", 2, True),
                  (0x005E1480, 0x005D21E0, "map_place_scenario_camps", 0, True),
                  (0x005E1650, 0x005D2370, "map_place_scenario_colonies", 0, True),
                  (0x005E17B0, 0x005D24B0, "map_place_scenario_colony", 2, True),
                  (0x005E18F0, 0x005D25F0, "map_place_scenario_cities", 0, True),
                  (0x005E1DF0, 0x005D2B20, "map_place_scenario_city", 3, True),
                  (0x005E1F90, 0x005D2CC0, "map_place_scenario_units", 0, True),
                  (0x005E2130, 0x005D2E40, "map_place_scenario_unit", 2, True),
                  (0x0056BA00, 0x0055F990, "player_place_camp_units", 3, True)]
for _steam, _gog, _name, _n, _this in SCENARIO_STUBS:
    STUBS["steam"][_steam] = STUBS["gog"][_gog] = _name
    GAME_STUBS[_name] = Guest(_n, RESULT + (f"ret {4 * _n}" if _n else "ret",), this=_this, game=True)
# The generation's start locations take two flags as bytes, which slot
# 0x74 pushes with what its registers held above them.
GAME_STUBS["map_place_start_locations"] = dataclasses.replace(GAME_STUBS["map_place_start_locations"], bytes=(0, 3))

# The victory check's and the hotseat vote's (civ3/game/victory.cpp, #232):
# the victory movie, the network's election and its request of the game's
# end, and the parts of the popups' destructors they inline, whose objects
# the popups' stubs never built.
VICTORY_STUBS = [(0x004EAFC0, 0x004E2820, "main_screen_victory_movie", 1),
                 (0x00470C20, 0x0046E3C0, "mp_un_election", 0),
                 (0x00478D40, 0x00475EC0, "mp_request_end", 0),
                 (0x00401DF0, 0x004015D0, "name_list_clear", 0),
                 (0x004010E0, 0x004010A0, "name_list_base_destruct", 0),
                 (0x00623E00, 0x0060A030, "button_destruct_members", 0),
                 (0x00625230, 0x0060AEE0, "button_base_destruct", 0),
                 (0x00642F10, 0x0061F540, "popup_1670_destruct", 0),
                 (0x00632450, 0x00614630, "popup_15e8_destruct", 0),
                 (0x00640CC0, 0x0061DF10, "popup_150c_destruct", 0),
                 (0x0063E8D0, 0x0061C8D0, "popup_14c8_destruct", 0),
                 (0x006347F0, 0x00615E20, "popup_14cc_destruct", 0)]
for _steam, _gog, _name, _n in VICTORY_STUBS:
    STUBS["steam"][_steam] = STUBS["gog"][_gog] = _name
    GAME_STUBS[_name] = Guest(_n, RESULT + (f"ret {4 * _n}" if _n else "ret",), this=True, game=True)


# The generation's sequence and the new game (#226): the steps that slot
# 0x74 calls directly, whose tests are their own; the generation that the
# generated map calls; and what the setup, the start, a player's start and
# the game's reset call that needs the rest of the process (the screen of the
# players' choices, the preferences, the game's arrays and lists, the main
# screen and the palaces' view) or has tests of its own (the start, a
# player's start, the scenario's map). `bytes` are the arguments recorded by
# their low byte, flags that a caller pushes with what its register held
# above them.
NEW_GAME_STUBS = [(0x00601D30, 0x005F1F50, "map_finalize_settings", 0, True, ()),
                  (0x005FC7E0, 0x005ECEB0, "map_make_land", 0, True, ()),
                  (0x005FCD90, 0x005ED440, "map_separate_continents", 0, True, ()),
                  (0x005FE5D0, 0x005EEB00, "map_make_coasts", 0, True, ()),
                  (0x005FD560, 0x005EDB70, "map_make_hills", 0, True, ()),
                  (0x005FD7E0, 0x005EDDB0, "map_make_regions", 0, True, ()),
                  (0x006011A0, 0x005F1480, "map_make_climate", 0, True, ()),
                  (0x005FCF50, 0x005ED5D0, "map_make_lakes", 0, True, ()),
                  (0x006003D0, 0x005F07D0, "map_make_rivers", 0, True, ()),
                  (0x006020D0, 0x005F22A0, "map_place_resources", 1, True, ()),
                  (0x00601FD0, 0x005F21B0, "map_place_huts", 1, True, ()),
                  (0x00601EA0, 0x005F2090, "map_add_bonus_grassland", 1, True, ()),
                  (0x005FADD0, 0x005EB580, "map_generate", 3, True, (1,)),
                  (0x005B09A0, 0x004C9220, "id_list_clear", 1, True, ()),
                  (0x004E4900, 0x004DBF40, "main_screen_reset_units", 0, True, ()),
                  (0x00588420, 0x0057B540, "palace_view_reset", 0, True, ()),
                  (0x0054C800, 0x00542020, "history_clear", 0, True, ()),
                  (0x00542EA0, 0x00538880, "game_reset_wonder_arrays", 0, True, ()),
                  (0x00542E10, 0x005387F0, "game_reset_tech_array", 0, True, ()),
                  (0x00543660, 0x00539040, "game_reset_building_arrays", 0, True, ()),
                  (0x005EE490, 0x005DEE10, "prefs_read_fdt", 0, False, ()),
                  (0x005A79B0, 0x00599EF0, "scenario_set_up_leaders", 0, True, ()),
                  (0x005438B0, 0x00539290, "game_has_setup_kind", 1, True, ()),
                  (0x005F1B90, 0x005E2380, "game_setup_is_playable", 1, True, ()),
                  (0x005E7F10, 0x005D8A90, "map_prepare_generation", 0, True, ()),
                  (0x0058E0B0, 0x00581380, "player_setup_screen_construct", 0, True, ()),
                  (0x0058E400, 0x005816D0, "player_setup_screen_run", 4, True, (3,)),
                  (0x0058E240, 0x00581510, "player_setup_screen_destruct", 0, True, ()),
                  (0x005E0950, 0x005D16F0, "map_generate_world", 2, True, ()),
                  (0x005E0AC0, 0x005D1840, "map_set_up_scenario", 2, True, ()),
                  (0x005944E0, 0x00587090, "prefs_write_setup", 0, False, ()),
                  (0x005ADE30, 0x005A0050, "game_start_players", 50, False, (49,)),
                  (0x005A1250, 0x00593AC0, "remove_autosaves", 0, False, ()),
                  (0x00574080, 0x00567C80, "player_start", 1, True, ())]
for _steam, _gog, _name, _n, _this, _bytes in NEW_GAME_STUBS:
    STUBS["steam"][_steam] = STUBS["gog"][_gog] = _name
    # A cdecl function's caller pops its arguments.
    _pops = 4 * _n if _this else 0
    GAME_STUBS[_name] = Guest(_n, RESULT + (f"ret {_pops}" if _pops else "ret",), this=_this, game=True,
                              bytes=_bytes)

# The screen of the players' choices fills the screen player's civilization
# and the others' as a person chose them (map_scenario's setup-mode, at
# map_scenario.SETUP_CHOICES; its result too), where the state gives them.
_CHOICES = map_scenario.SETUP_CHOICES
GAME_STUBS["player_setup_screen_run"] = Guest(4, (
    f"mov eax, dword ptr [{_CHOICES:#x}]", "test eax, eax", "jz 6f", "push esi", "push edi", "push ecx",
    "mov esi, eax", "mov edi, dword ptr [esp+0x10]", "mov eax, dword ptr [esi+4]", "mov dword ptr [edi], eax",
    "mov edi, dword ptr [esp+0x14]", "lea esi, [esi+8]", "mov ecx, 32", "cld", "rep movsd", "pop ecx", "pop edi",
    "pop esi", f"mov eax, dword ptr [{_CHOICES:#x}]", "mov eax, dword ptr [eax]", "ret 16", "6:") + RESULT +
    ("ret 16",), this=True, game=True, bytes=(3,))

# The check that the GAME section allows a civilization: as the game's (none
# listed allows any) where the state set up the section's list
# (map_scenario.PLAYABLE_SETUP holds its address), else a result.
_PLAYABLE = map_scenario.PLAYABLE_SETUP
GAME_STUBS["game_setup_is_playable"] = Guest(1, (
    f"cmp ecx, dword ptr [{_PLAYABLE:#x}]", "jne 6f", "push esi", "push edx", "push edi", "mov eax, 1",
    "mov esi, dword ptr [ecx+0x10]", "test esi, esi", "jz 8f", "xor eax, eax", "mov edx, dword ptr [ecx+8]",
    "mov edi, dword ptr [esp+0x10]", "7:", "test esi, esi", "jle 8f", "cmp dword ptr [edx], edi", "jne 9f",
    "mov eax, 1", "jmp 8f", "9:", "add edx, 4", "dec esi", "jmp 7b", "8:", "pop edi", "pop edx", "pop esi",
    "ret 4", "6:") + RESULT + ("ret 4",), this=True, game=True)

# The end of the game's and retirement's (civ3/game/victory.cpp, #233): the
# popups' closing, the turn timer's stop, the credits' music, the date's
# time units at a turn (which read the GAME's time scale), the screens and
# their loops (#59), and the high scores' and the campaigns' files (#165),
# whose tests are their own.
END_STUBS = [(0x004A6AE0, 0x0049FF90, "close_popups", 1, False),
             (0x00644E80, 0x00620760, "timer_stop", 0, True),
             (0x0060C690, 0x005FA6E0, "sound_play", 0, True),
             (0x005EE710, 0x005DF030, "date_units_at_turn", 1, True),
             (0x005DD790, 0x005CE750, "victory_screen_show", 2, True),
             (0x00599BE0, 0x0058C7D0, "replay_screen_show", 0, True),
             (0x00506A00, 0x004FD030, "demographics_show", 0, True),
             (0x005509C0, 0x00545EB0, "victory_status_show", 0, True),
             (0x00596AB0, 0x00589610, "rank_view_show", 0, True),
             (0x0054AE20, 0x00540710, "high_scores_write", 2, True),
             (0x0054A1B0, 0x0053FB80, "hall_of_fame_show", 0, True),
             (0x004B04D0, 0x004A97A0, "campaign_record_add", 7, True),
             (0x004B03F0, 0x004A96C0, "campaign_record_all_won", 0, True),
             (0x004B0F50, 0x004AA190, "campaign_screen_show", 1, True)]
for _steam, _gog, _name, _n, _this in END_STUBS:
    STUBS["steam"][_steam] = STUBS["gog"][_gog] = _name
    _pops = 4 * _n if _this else 0
    GAME_STUBS[_name] = Guest(_n, RESULT + (f"ret {_pops}" if _pops else "ret",), this=_this, game=True)
# The interface's (civ3/ui/, #241): what its windows, buttons, popups and
# menus call of the window and the form that needs the rest of the process
# (the window's constructors, its making), whose arguments the call log
# has.
UI_STUBS = [(0x00625040, 0x0060AD90, "control_construct", 0, True),
            (0x00618490, 0x00602030, "window_create", 9, True),
            (0x00639800, 0x00619150, "popup_choices_construct", 1, True),
            (0x00627020, 0x0060C840, "choice_list_add", 2, True),
            (0x0063C940, 0x0061B0C0, "context_menu_measure", 1, True),
            (0x0063B770, 0x0061A330, "context_menu_check", 1, True),
            (0x0063B7E0, 0x0061A380, "context_menu_set_state", 2, True),
            (0x00618A20, 0x00602450, "window_resize", 4, True),
            (0x0061C3E0, 0x00604DC0, "window_move", 2, True),
            (0x0064FF10, 0x0062C7C0, "menu_bar_choose", 1, True),
            (0x00650100, 0x0062C930, "menu_bar_close", 0, True),
            (0x0061C980, 0x00605290, "window_set_title", 1, True),
            (0x006399A0, 0x006192A0, "popup_choices_set_kind", 5, True),
            (0x006439B0, 0x0061FB80, "popup_choices_value", 1, True),
            (0x006255F0, 0x0060B1C0, "button_set_text_style0", 4, True),
            (0x00625650, 0x0060B200, "button_set_text_style1", 4, True),
            (0x006256B0, 0x0060B240, "button_set_text_style2", 4, True),
            (0x0046E420, 0x0046BBF0, "screens_busy", 2, True),
            (0x006087E0, 0x005F82E0, "sprite_draw", 4, True),
            (0x00612820, 0x005FE130, "surface_wrap", 4, True),
            (0x00626BA0, 0x0060C100, "list_part_reset", 0, True),
            (0x0061CAD0, 0x00605340, "window_scroll_v_to", 1, True),
            (0x0061CB10, 0x00605360, "window_scroll_h_to", 1, True),
            (0x0061CB50, 0x00605380, "window_scroll_v_range", 2, True),
            (0x0061CB90, 0x006053A0, "window_scroll_h_range", 2, True),
            (0x0061CBD0, 0x006053C0, "window_scroll_v_page", 1, True),
            (0x0061CC10, 0x006053E0, "window_scroll_h_page", 1, True),
            (0x00634D60, 0x00616160, "list_box_draw", 0, True),
            (0x00618C90, 0x00602650, "window_blit", 0, True),
            (0x006201D0, 0x00607B30, "window_register", 0, True),
            (0x00620740, 0x00607EC0, "windows_update", 0, False),
            (0x0061CEE0, 0x006055C0, "window_fit", 2, True),
            (0x0061C040, 0x00604A70, "window_invalidate", 1, True),
            (0x0061C090, 0x00604AC0, "window_invalidate_child", 1, True),
            (0x0061A360, 0x006033E0, "window_capture", 1, True),
            (0x0061A400, 0x00603480, "window_release_capture", 0, True),
            (0x0061BFC0, 0x00604A20, "window_contains", 1, True),
            (0x006233C0, 0x00609D60, "tooltip_hide", 0, False),
            (0x004E0170, 0x004D7810, "map_message_show", 4, True),
            (0x004EC6E0, 0x004E3E90, "main_screen_unit_at", 3, True),
            (0x004F0470, 0x004E79B0, "main_screen_production_menu", 3, True),
            (0x004F14E0, 0x004E8850, "main_screen_open_right_click_menu", 4, True),
            (0x005B8F40, 0x005AA820, "open_tile_info", 3, True),
            (0x005CD590, 0x005BE970, "unit_can_move", 0, True),
            (0x0064B360, 0x00626830, "pump_frame", 0, False),
            (0x004E7EF0, 0x004DF510, "main_screen_mode_reset", 0, True),
            (0x004E0FA0, 0x004D8620, "main_screen_mode_cursor", 3, True),
            (0x004EC4B0, 0x004E3C60, "main_screen_tile_from_point", 4, True),
            (0x004E4C90, 0x004DC2A0, "main_screen_mode_target", 2, True),
            (0x004E4E70, 0x004DC480, "main_screen_mode_path", 0, True),
            (0x005BF690, 0x005B0D80, "tutorial_key_check", 0, True),
            (0x00644F10, 0x006207B0, "main_screen_timer_poll", 0, True),
            (0x00559BE0, 0x0054EC40, "console_show", 1, False),
            (0x00559DD0, 0x0054EE20, "console_scroll", 0, False),
            (0x0046CBE0, 0x0046A3E0, "mp_key_down", 2, True),
            (0x0063AFE0, 0x00619E10, "menu_bar_key_reset", 0, True),
            (0x0063CC00, 0x0061B320, "menu_bar_highlight", 2, True),
            (0x004E87D0, 0x004DFE30, "main_screen_cancel", 0, True),
            (0x0047DAA0, 0x0047A880, "units_control_toggle", 1, True),
            (0x004EBED0, 0x004E3680, "main_screen_debug_key", 0, True),
            (0x005DF9E0, 0x005D08A0, "info_screen_f7_show", 0, True),
            (0x004E6C80, 0x004DE2A0, "main_screen_tile_size", 2, True),
            (0x004E70D0, 0x004DE6F0, "main_screen_move_unit", 3, True),
            (0x004E3430, 0x004DAA70, "main_screen_issue_command", 2, True),
            (0x004D3C60, 0x004CBC20, "civilopedia_show_entry", 2, True),
            (0x0055F930, 0x005541F0, "message_log_open", 0, True),
            (0x005A0490, 0x00592D90, "load_game_check", 1, False),
            (0x004F5A90, 0x004ECBD0, "main_screen_l_key", 0, True),
            (0x00579160, 0x0056C7F0, "map_m_key", 0, True),
            (0x004E7750, 0x004DED80, "main_screen_m_key", 0, True),
            (0x004F5460, 0x004EC5A0, "main_screen_n_key", 0, True),
            (0x00595AA0, 0x00588610, "p_key_toggle", 0, True),
            (0x005774F0, 0x0056B040, "player_p_key", 0, True),
            (0x004E7290, 0x004DE8B0, "main_screen_upgrade_all_units", 1, True),
            (0x0061BBD0, 0x006044B0, "window_set_cursor", 1, True),
            (0x0064B410, 0x006268A0, "cursor_update", 0, False),
            (0x004EAB90, 0x004E2400, "main_screen_zoom_key", 2, True),
            (0x004EAD40, 0x004E25B0, "main_screen_bracket_key", 2, True),
            (0x004E8AD0, 0x004E0130, "main_screen_retire", 0, True),
            (0x004E4FB0, 0x004DC5C0, "main_screen_confirm_revolution", 0, True),
            (0x0062C7D0, 0x00610510, "popup_clear_choices", 2, True),
            (0x004EBBC0, 0x004E3370, "main_screen_choose_player", 2, True),
            (0x0061BB70, 0x00604460, "window_set_cursor_image", 3, True),
            (0x004745F0, 0x00471B10, "mp_send_goto", 3, True),
            (0x00474700, 0x00471C20, "mp_send_teleport", 4, True),
            (0x00475B60, 0x00472D80, "mp_send_unit_target", 4, True),
            (0x00475CA0, 0x00472EC0, "mp_send_bombard", 4, True),
            (0x00476350, 0x00473520, "mp_send_join", 5, True),
            (0x00476720, 0x004738F0, "mp_send_air_action", 4, True),
            (0x00476CD0, 0x00473EA0, "mp_send_create_unit", 5, True),
            (0x00477570, 0x00474720, "mp_send_city_rally", 3, True),
            (0x00478DF0, 0x00475F70, "mp_send_city_mode_21", 3, True),
            (0x004C5520, 0x004BDF10, "city_mode_21", 2, True),
            (0x004EB950, 0x004E3100, "main_screen_unit_target", 4, True),
            (0x004EB870, 0x004E3030, "main_screen_unit_action", 4, True),
            (0x004EF720, 0x004E6CB0, "main_screen_create_unit", 2, True),
            (0x004EFFD0, 0x004E7540, "main_screen_join", 4, True),
            (0x004F02E0, 0x004E7830, "main_screen_join_air", 4, True),
            (0x004EC360, 0x004E3B10, "main_screen_tile_to_point", 4, True),
            (0x00613F70, 0x005FEF70, "surface_draw_text", 4, True),
            (0x006142A0, 0x005FF1A0, "surface_draw_text_in", 6, True),
            (0x005F8540, 0x005E8CF0, "terrain_landmark_name", 0, True),
            (0x004F08F0, 0x004E7E30, "menu_unit_item_write_text", 0, True),
            (0x0063B710, 0x0061A2E0, "context_menu_disable_item", 1, True),
            (0x004E0450, 0x004D7AF0, "context_menu_split", 3, True),
            (0x0063B480, 0x0061A160, "context_menu_add_separator", 1, True),
            (0x005D50E0, 0x005C6290, "unit_select", 0, True),
            (0x004E2DF0, 0x004DA440, "main_screen_other_unit", 2, True),
            (0x00477340, 0x00474510, "mp_send_wake_all", 1, True),
            (0x00478000, 0x00475180, "mp_send_wake_transported", 1, True),
            (0x00477200, 0x004743D0, "mp_send_fortify_all", 1, True),
            (0x004F3390, 0x004EA590, "main_screen_wake_all", 1, True),
            (0x004F31F0, 0x004EA400, "main_screen_wake_transported", 1, True),
            (0x004F3530, 0x004EA710, "main_screen_fortify_all", 1, True),
            (0x00407E80, 0x00407800, "aerial_view_open", 1, True),
            (0x004E5C10, 0x004DD240, "main_screen_disorder_report", 2, True),
            (0x004760D0, 0x004732A0, "mp_send_city_draft", 5, True),
            (0x004C14B0, 0x004B9E40, "city_can_conduct_espionage", 0, True),
            (0x004C8EB0, 0x004C18F0, "city_espionage_menu", 0, True),
            (0x005458F0, 0x0053B5C0, "governor_open", 0, True),
            (0x004770E0, 0x004742B0, "mp_send_abandon_city", 3, True),
            (0x004F3710, 0x004EA8E0, "main_screen_abandon_city", 2, True),
            (0x004E1110, 0x004D8790, "main_screen_set_mode", 2, True),
            (0x004E1010, 0x004D8690, "main_screen_set_mode_range", 4, True),
            (0x004E11F0, 0x004D8870, "main_screen_fortify", 1, True),
            (0x004E0910, 0x004D7F90, "main_screen_confirm_disband", 1, True),
            (0x004E1510, 0x004D8B80, "main_screen_confirm_upgrade", 1, True),
            (0x004E0C30, 0x004D82B0, "main_screen_confirm_sacrifice", 1, True),
            (0x004E1470, 0x004D8AE0, "main_screen_load", 1, True),
            (0x004E2610, 0x004D9C80, "main_screen_found_city", 0, True),
            (0x004E1940, 0x004D8FB0, "main_screen_irrigate", 1, True),
            (0x004E19F0, 0x004D9060, "main_screen_automate", 1, True),
            (0x004E1A20, 0x004D9090, "main_screen_join_city", 1, True),
            (0x004E1A60, 0x004D90D0, "main_screen_build_airfield", 1, True),
            (0x004E1B00, 0x004D9170, "main_screen_build_radar_tower", 1, True),
            (0x004E1AB0, 0x004D9120, "main_screen_build_outpost", 1, True),
            (0x004E18F0, 0x004D8F60, "main_screen_build_barricade", 1, True),
            (0x004E1B50, 0x004D91C0, "main_screen_bombing", 1, True),
            (0x004E1C50, 0x004D92C0, "main_screen_recon", 1, True),
            (0x004E1D50, 0x004D93C0, "main_screen_intercept", 1, True),
            (0x004E1D80, 0x004D93F0, "main_screen_rebase", 1, True),
            (0x004E1E80, 0x004D94F0, "main_screen_precision_strike", 1, True),
            (0x004E1F80, 0x004D95F0, "main_screen_sentry_wait", 1, True),
            (0x004E1FB0, 0x004D9620, "main_screen_auto_bombard", 1, True),
            (0x004EB430, 0x004E2C30, "main_screen_job_to_tile", 2, True),
            (0x004E2140, 0x004D97B0, "main_screen_road_to_tile", 1, True),
            (0x004E2170, 0x004D97E0, "main_screen_railroad_to_tile", 1, True),
            (0x004E21A0, 0x004D9810, "main_screen_auto_trade_routes", 1, True),
            (0x004E21D0, 0x004D9840, "main_screen_auto_irrigate", 1, True),
            (0x004E2280, 0x004D98F0, "main_screen_auto_clear_forest", 1, True),
            (0x004E22B0, 0x004D9920, "main_screen_auto_clear_swamp", 1, True),
            (0x004E22E0, 0x004D9950, "main_screen_auto_clear_pollution", 1, True),
            (0x004E2310, 0x004D9980, "main_screen_auto_city_actions", 1, True),
            (0x004E2340, 0x004D99B0, "main_screen_auto_save_tiles", 1, True),
            (0x004E2370, 0x004D99E0, "main_screen_auto_air_bombard", 1, True),
            (0x004E2470, 0x004D9AE0, "main_screen_auto_40002000", 1, True),
            (0x004E2570, 0x004D9BE0, "main_screen_auto_save_city_tiles", 1, True),
            (0x004E25A0, 0x004D9C10, "main_screen_go_to_city", 1, True),
            (0x004E25D0, 0x004D9C40, "main_screen_rename_unit", 1, True),
            (0x00473FC0, 0x004714C0, "mp_send_unit_command", 2, True),
            (0x00473770, 0x00470C90, "mp_send_build_city", 0, True),
            (0x0046B080, 0x004688F0, "mp_unit_wait", 0, True),
            (0x00474230, 0x00471700, "mp_send_end_turn", 0, True),
            (0x00587030, 0x00579F00, "navigator_toggle", 0, True),
            (0x00587E60, 0x0057AD70, "navigator_draw", 3, True),
            (0x00618BE0, 0x006025A0, "window_redraw_rect", 2, True),
            (0x006257A0, 0x0060B2E0, "button_set_text", 1, True),
            (0x004A3CC0, 0x0049D240, "advisors_refresh", 0, True),
            (0x004F6200, 0x004ED2D0, "main_screen_group_move", 2, True),
            (0x005615C0, 0x005559E0, "main_gui_command_tooltip", 1, True),
            (0x00608910, 0x005F83E0, "sprite_draw_for_hud", 6, True),
            # The map's drawing (civ3/ui/map_renderer.cpp, map_view.cpp and
            # animator.cpp): the surfaces' lines, clips, styles and texts, the
            # cities' boxes' colours, icons and OpenGL frames, and what the
            # animator draws and steps.
            (0x00610710, 0x005FCAB0, "surface_set_clip", 1, True),
            (0x00615610, 0x006000D0, "surface_draw_line", 5, True),
            (0x006152F0, 0x005FFED0, "surface_set_transparent", 2, True),
            (0x00612F50, 0x005FE560, "surface_text_width", 1, True),
            (0x006142F0, 0x005FF1F0, "surface_draw_text_in_rect", 3, True),
            (0x00616490, 0x006009F0, "surface_draw_frame", 6, True),
            (0x00566310, 0x0055A400, "player_color", 0, True),
            (0x004C12E0, 0x004B9C60, "city_draw_hud_icon", 3, True),
            (0x0064E220, 0x0062B1A0, "opengl_init", 1, True),
            (0x0064E600, 0x0062B570, "opengl_set_opacity", 1, True),
            (0x0064E560, 0x0062B490, "opengl_set_color", 1, True),
            (0x0064E660, 0x0062B5B0, "opengl_set_line_width", 1, True),
            (0x0064E510, 0x0062B450, "opengl_draw_line", 4, True),
            (0x004CC500, 0x004C4C50, "map_renderer_draw_changed", 2, True),
            (0x004CC7A0, 0x004C4EF0, "map_renderer_draw_overlays", 3, True),
            (0x004F9DF0, 0x004F0CD0, "map_list_flush", 2, True),
            (0x00618870, 0x00602360, "window_draw_cursor", 2, True),
            (0x0055F220, 0x00553B40, "main_gui_animate", 0, True),
            (0x004ECF60, 0x004E46C0, "main_screen_goto_path", 0, True),
            (0x004F8B60, 0x004EFB70, "animator_queue_units", 1, True),
            (0x004065D0, 0x00405FC0, "animations_step", 4, True),
            (0x00402AD0, 0x00402620, "animation_advance", 2, True),
            (0x004F9CA0, 0x004F0B90, "animator_place", 6, True),
            (0x005E9B00, 0x005DA590, "volcano_offset", 2, True),
            (0x004F9360, 0x004F0320, "animator_draw_animation", 4, True),
            (0x004035C0, 0x00403120, "animation_draw_extra", 4, True),
            (0x004F99D0, 0x004F08F0, "animator_draw_effects", 3, True),
            (0x004F9860, 0x004F0780, "animator_draw_messages", 4, True),
            (0x004E0740, 0x004D7DC0, "map_message_rect", 0, True),
            (0x004E06C0, 0x004D7D40, "map_message_draw", 2, True),
            (0x004F95A0, 0x004F04F0, "animator_end_message", 1, True),
            (0x00618C40, 0x006025F0, "window_present", 1, True),

            # The city screen's (civ3/ui/city_form.cpp): its lists, art,
            # animations, sounds, tips, the regions the mouse is over and
            # what it highlights, and the commands it passes on.
            (0x00426750, 0x00425060, "city_form_list_refresh", 0, True),
            (0x005A63A0, 0x00598A90, "scenario_unit_art_path", 4, True),
            (0x00406810, 0x004062A0, "unit_art_load_animation", 6, True),
            (0x005E7450, 0x005D7FF0, "map_draw_tile_yields", 7, True),
            (0x00426A10, 0x00425300, "city_form_load_improvement_art", 0, True),
            (0x00426E20, 0x00425730, "city_form_center", 0, True),
            (0x004A3D30, 0x0049D2B0, "advisors_can_close", 0, True),
            (0x004C6C10, 0x004BF660, "city_draw_citizens", 3, True),
            (0x005C01D0, 0x005B18C0, "tutorial_step", 0, True),
            (0x00423090, 0x00421B20, "city_form_close", 0, True),
            (0x0041CEF0, 0x0041BCE0, "city_form_previous_city", 0, True),
            (0x0041CCB0, 0x0041BAE0, "city_form_next_city", 0, True),
            (0x0041D3F0, 0x0041C170, "city_form_queue_set", 4, True),
            (0x00477CE0, 0x00474E60, "mp_send_clear_queue", 1, True),
            (0x0062AE50, 0x0060F240, "region_map_at", 4, True),
            (0x00626860, 0x0060BD90, "sounds_on", 0, False),
            (0x006267B0, 0x0060BD20, "play_named_sound", 1, False),
            (0x004C6220, 0x004BEC50, "city_citizen_at", 3, True),
            (0x00420450, 0x0041F030, "city_form_citizen_tip", 4, True),
            (0x00421D60, 0x00420860, "city_form_draw_highlighted_yields", 3, True),
            (0x00421A90, 0x004205B0, "city_form_hover_lists", 2, True),
            (0x00422000, 0x00420AE0, "city_form_list_row_at", 2, True),
            (0x00623220, 0x00609BF0, "window_show_tip", 2, True),
            (0x006189E0, 0x00602440, "window_fill_rect", 5, True),
            (0x00419FE0, 0x004191C0, "city_form_draw_header", 2, True),
            (0x00423230, 0x00421CB0, "city_form_fill_improvements", 0, True),
            (0x00614AF0, 0x005FF840, "surface_draw_text_fit", 4, True),
            (0x004C7070, 0x004BFAB0, "city_draw_production_income_icons", 2, True),
            (0x0041F3B0, 0x0041DFD0, "city_form_draw_stock", 6, True),
            (0x00614650, 0x005FF480, "surface_draw_text_right", 4, True),
            (0x0041DBF0, 0x0041C920, "city_form_draw_luxuries", 0, True),
            (0x00614190, 0x005FF0E0, "surface_draw_text_centered", 5, True),
            (0x004C7D10, 0x004C0750, "city_draw_units", 6, True),
            (0x00627F70, 0x0060D2C0, "scroll_bar_set_range", 2, True),
            (0x00628020, 0x0060D340, "scroll_bar_set_position", 1, True),
            (0x00423E50, 0x004228A0, "city_form_draw_production_art", 3, True),
            (0x00611850, 0x005FD750, "surface_draw_text_centered_in", 6, True),
            # The advisors' (civ3/ui/advisors.cpp): what an advisor says.
            # The diplomacy screen's (civ3/ui/diplomacy_form.cpp).
            (0x00476A60, 0x00473C30, "mp_send_end_deals", 2, True),
            (0x00526560, 0x0051C860, "message_list_append", 3, True),
            (0x00521360, 0x00517B70, "diplomacy_form_ai_answer", 0, True),
            (0x00525190, 0x0051B4F0, "diplomacy_form_ai_mood", 0, True),
            (0x0042CE10, 0x0042B2A0, "advisor_say", 1, True),
            (0x0051F990, 0x005161A0, "diplomacy_form_print_any_message", 2, True),
            (0x0051AA50, 0x00510730, "diplomacy_form_print_ai_message", 2, True),
            (0x0051F320, 0x005157E0, "diplomacy_form_print_message", 2, True),
            (0x00518670, 0x0050E4A0, "diplomacy_form_print_tradable_item_name", 6, True),
            (0x00613550, 0x005FE8A0, "surface_line_height", 0, True),
            (0x00439B20, 0x00437F80, "player_would_trade_tech", 2, True),
            (0x00520960, 0x00517150, "diplomacy_form_end_meeting", 0, True),
            (0x00612920, 0x005FE1F0, "surface_wrap_text", 3, True),
            (0x0051A9F0, 0x0050EA50, "surface_wrap_line", 2, True),
            (0x0042CE80, 0x0042B310, "advisor_advice", 1, True),
            (0x0042C4D0, 0x0042A9B0, "advisor_quip", 1, True),
            (0x00429900, 0x00517B10, "script_line_skip", 1, True),
            (0x00566040, 0x0055A130, "player_leader_possessive", 2, True),
            (0x0050AD20, 0x005010E0, "player_third_of_relation_1", 1, True),
            (0x0044AA20, 0x00448B00, "player_best_unit", 0, True),
            (0x00502530, 0x004F8DC0, "culture_compare_text", 2, True),
            (0x005BE5C0, 0x005AFCD0, "trade_net_resource_amount", 3, True),
            (0x0042AD00, 0x004292F0, "domestic_advisor_advice", 1, True),
            (0x0042B020, 0x004295F0, "trade_advisor_advice", 1, True),
            (0x0042B3D0, 0x00429970, "military_advisor_advice", 1, True),
            (0x0042BC80, 0x0042A200, "culture_advisor_advice", 1, True),
            (0x0042BFA0, 0x0042A4F0, "science_advisor_advice", 1, True),
            (0x0053FCA0, 0x005356B0, "foreign_advice_pending", 0, True),
            (0x0053FC70, 0x00535680, "foreign_advice_arg", 0, True),
            (0x0053F1E0, 0x00534CF0, "foreign_advice_text", 2, True),
            (0x004A67B0, 0x0049FC70, "script_line_condition", 1, False),
            (0x004A4700, 0x0049DCA0, "advisors_evaluate", 3, True),
            (0x0063D770, 0x0061BCA0, "process_text_snippet", 2, False),
            (0x0052C950, 0x00522890, "domestic_advisor_arrange", 0, True),
            (0x00580F30, 0x005741C0, "military_advisor_arrange", 0, True),
            (0x00584000, 0x00577120, "unit_rows_erase", 2, True),
            (0x00537D10, 0x0052D870, "unit_row_construct", 1, True),
            (0x00584960, 0x005778A0, "unit_row_reset", 0, True),
            (0x005838A0, 0x005769D0, "unit_rows_resize", 2, True),
            (0x004F9DC0, 0x0058AC80, "unit_row_destruct", 0, True),
            (0x00640D60, 0x0061DF70, "check_box_reset", 0, True),
            (0x006410A0, 0x0061E130, "check_box_set_text", 3, True),
            (0x006413C0, 0x0061E360, "check_box_set_checked", 1, True),
            (0x00627930, 0x0060CEB0, "scroll_bar_create", 7, True),
            (0x00539E00, 0x0052FB40, "foreign_advisor_arrange", 0, True),
            (0x005574B0, 0x0054C600, "unit_icon_index", 3, False),
            # The diplomacy screen's opening (diplomacy_form_do_diplomacy):
            # its popups, the leader's art, whom to meet and the network's
            # calls.
            (0x004A6BF0, 0x004A0090, "game_popup_construct", 0, True),
            (0x00428AC0, 0x00427360, "game_popup_destruct", 0, True),
            (0x004CFE30, 0x004C8220, "leader_art_load", 3, True),
            (0x004D0020, 0x004C8400, "leader_art_start", 2, True),
            (0x004D01B0, 0x004C8590, "leader_art_reset", 0, True),
            (0x004D04A0, 0x004C8880, "leader_art_set_speed", 1, True),
            (0x005180E0, 0x0050DF80, "diplomacy_form_choose_player", 1, True),
            (0x0046C070, 0x00469880, "mp_pump", 0, True),
            (0x00475360, 0x004726A0, "mp_send_audience", 2, True),
            # The front end's (civ3/ui/front_end.cpp): the main menu's screen,
            # music and the screens it resets, the preferences, the sound,
            # the scenarios' and saves' loads, the conquests, the credits,
            # the network game's setup, session and lobby, and the new game
            # and world setup screens' runs.
            (0x0055A370, 0x0054F370, "main_menu_choose", 0, False),
            (0x00592E10, 0x00585BC0, "prefs_read_setup", 1, False),
            (0x006116D0, 0x005FD6B0, "surface_draw_text_at", 5, True),
            (0x00611E60, 0x005FDA00, "surface_draw_text_lines", 5, True),
            (0x005EC280, 0x005DCD50, "world_setup_run", 2, True),
            (0x005EC4A0, 0x005DCF70, "world_setup_load_art", 2, True),
            (0x005ECEE0, 0x005DD980, "world_setup_release_art", 0, True),
            (0x005EBE40, 0x005DC910, "world_setup_construct", 0, True),
            (0x005EBFF0, 0x005DCAC0, "world_setup_destruct", 0, True),
            (0x005590C0, 0x0054E140, "game_set_up", 1, False),
            (0x006186D0, 0x006021E0, "window_set_rect", 6, True),
            (0x0064E910, 0x0062B750, "font_text_width", 1, True),
            (0x00647770, 0x006238B0, "text_field_create", 6, True),
            (0x0064B220, 0x00625F40, "text_field_set_limit", 1, True),
            (0x00554940, 0x00549D10, "popup_load_art", 0, False),
            (0x00646380, 0x006219A0, "combo_set_topbar", 1, False),
            (0x00646440, 0x006219F0, "combo_set_buttons", 1, False),
            (0x0058FC30, 0x00582E50, "player_setup_list_civs", 1, True),
            (0x0058FD60, 0x00582F80, "player_setup_fill_lists", 0, True),
            (0x00592940, 0x00585710, "player_setup_make_civ_list", 0, True),
            (0x00592A10, 0x005857E0, "player_setup_count_civs", 0, True),
            (0x00592B00, 0x005858D0, "player_setup_read_rules", 0, True),
            (0x004D4FB0, 0x004CCF10, "civilopedia_show", 0, True),
            (0x004D14F0, 0x004C98A0, "civilopedia_clear", 0, True),
            (0x004D5B20, 0x004CDA00, "civilopedia_entry_set_up", 0, True),
            (0x004DE430, 0x004D5C30, "civilopedia_section_construct", 4, True),
            (0x004D88C0, 0x004D04E0, "civilopedia_building_construct", 1, True),
            (0x004D6960, 0x004CE710, "civilopedia_good_construct", 1, True),
            (0x004DC320, 0x004D3C00, "civilopedia_worker_job_construct", 2, True),
            (0x004DADF0, 0x004D2800, "civilopedia_terrain_construct", 2, True),
            (0x0060A020, 0x005F9300, "sound_mixer_set_volume", 2, True),
            (0x005988F0, 0x0058B2E0, "replay_clear", 0, True),
            (0x005A1910, 0x005940F0, "scenario_set_up", 0, True),
            (0x0055A550, 0x0054F540, "main_menu_music", 0, False),
            (0x00529240, 0x0051F250, "main_menu_reset_window_a", 0, True),
            (0x005BE900, 0x005B0010, "main_menu_reset_resources", 0, True),
            (0x00583530, 0x00576670, "main_menu_reset_window_b", 0, True),
            (0x00540020, 0x00535A30, "main_menu_reset_foreign_advice", 0, True),
            (0x00505740, 0x004FBDB0, "main_menu_reset_culture", 0, True),
            (0x005BF3E0, 0x005B0B00, "main_menu_reset_tutorial", 1, True),
            (0x005A8D40, 0x0059B200, "scenario_load_default", 1, True),
            (0x005599F0, 0x0054EA40, "main_menu_new_game", 1, False),
            (0x004B1850, 0x004AAA40, "campaign_chosen", 0, True),
            (0x004E8EC0, 0x004E0520, "main_screen_hall_of_fame", 0, True),
            (0x00502170, 0x004F8A00, "credits_run", 0, True),
            (0x0060B350, 0x005F9C50, "sound_open_device", 1, False),
            (0x00541B70, 0x00537540, "sound_set_up", 0, True),
            (0x004892B0, 0x004848A0, "mp_game_type_reset", 1, True),
            (0x0048A580, 0x004858F0, "mp_session_reset", 0, True),
            (0x0048A4F0, 0x00485870, "mp_session_close", 0, True),
            (0x0048B3B0, 0x00486710, "mp_session_run", 0, True),
            (0x0046A3D0, 0x00467D20, "mp_reset_players", 0, True),
            (0x0046AAB0, 0x00468330, "mp_reset", 0, True),
            (0x0047E9E0, 0x0047B560, "mp_host_begin", 2, True),
            (0x004A0340, 0x0049A920, "mp_set_names", 2, False),
            (0x00482930, 0x0047F3E0, "mp_lobby_run", 0, True),
            (0x00499010, 0x00494630, "mp_setup_screen", 2, False),
            (0x0049C970, 0x00497DC0, "gamespy_connect", 1, True),
            (0x0065A9F0, 0x00626EC0, "gamespy_qr_shutdown", 1, False)]
for _steam, _gog, _name, _n, _this in UI_STUBS:
    STUBS["steam"][_steam] = STUBS["gog"][_gog] = _name
    _pops = 4 * _n if _this else 0
    GAME_STUBS[_name] = Guest(_n, RESULT + (f"ret {_pops}" if _pops else "ret",), this=_this, game=True)
# The main menu's run leaves the player's choice in main_menu_choice, which
# the game's start goes on by: one of its eleven (0 to 10, the last the
# exit), or none (-1).
GAME_STUBS["main_menu_choose"] = Guest(0, RESULT + ("and eax, 0xf", "cmp eax, 10", "jbe 4f", "or eax, -1", "4:",
                                                    "mov dword ptr [{main_menu_choice}], eax", "ret"), game=True)
# The diplomacy screen's printing of a message (the AI's, or any of the
# script's) leaves its text in temp_str, which the screen then takes: here
# a text of its own, of two dwords.
for _name in ("diplomacy_form_print_ai_message", "diplomacy_form_print_message", "diplomacy_form_print_any_message"):
    GAME_STUBS[_name] = Guest(2, RESULT + ("mov dword ptr [{temp_str}], 0x6c6c6557", "mov dword ptr [{temp_str}+4], 0x2e",
                                           "ret 8"), this=True, game=True)
# The third player whose regard of a player tips the advisors' words
# (player_third_of_relation_1) is a player, 1 to 31, or none (-1), as the
# search's (diplomacy_value.cpp's third_of) is, which its callers index the
# players by: the result's remainder by 32, 0 for none.
GAME_STUBS["player_third_of_relation_1"] = Guest(1, RESULT + (
    "push edx", "xor edx, edx", "mov ecx, 32", "div ecx", "mov eax, edx", "test eax, eax", "jnz 3f", "or eax, -1",
    "3:", "pop edx", "ret 4"), this=True, game=True)
# The animator's (animator.cpp): an animation's place on the screen into
# its two outputs, two results, and the flags of where the view wraps,
# which the callees read as bytes and the original passes from a register
# whose upper bytes it leaves.
# A new game's set-up (game_set_up), which answers whether the player
# backed out of it (to the world setup, or the menu that game_start's loop
# shows again), else plays it: where GAME_QUIT_MARK holds GAME_QUIT_MAGIC
# plus a count (front_end.py's main-loop), the player backs out at most that
# many more times, as the screens' and the main loop's ends need a player
# who does not back out for ever. The mark keeps the other tests, whose data
# region holds random words there, as they were. GAME_QUIT_AT is quit_game's
# address.
GAME_QUIT_AT, GAME_QUIT_MARK, GAME_QUIT_MAGIC = DATA + 0xAC, DATA + 0xB0, 0x51C70000
BACKS_OUT = RESULT + (
    "push edx", f"mov edx, dword ptr [{GAME_QUIT_MARK:#x}]", f"sub edx, {GAME_QUIT_MAGIC:#x}", "cmp edx, 8", "ja 9f",
    "test al, al", "jz 9f", "test edx, edx", "jz 8f", f"dec dword ptr [{GAME_QUIT_MARK:#x}]", "jmp 9f", "8:",
    "xor eax, eax", "9:", "pop edx", "ret")
GAME_STUBS["game_set_up"] = Guest(1, BACKS_OUT, game=True)
# And the menu's new game (main_menu_new_game, game_start's), whose answer
# is the same: whether the player came back to the menu.
GAME_STUBS["main_menu_new_game"] = Guest(1, BACKS_OUT, game=True)
# A network session's run (mp_session_run), which ends a pending join
# (mp_join_pending, at GAME_JOIN_AT, cleared) where the mark is, as the
# game's does, so that the main loop shows the menu after it.
GAME_JOIN_AT = DATA + 0xEC
GAME_STUBS["mp_session_run"] = Guest(0, RESULT + (
    "push edx", f"mov edx, dword ptr [{GAME_QUIT_MARK:#x}]", f"sub edx, {GAME_QUIT_MAGIC:#x}", "cmp edx, 8", "ja 9f",
    f"mov edx, dword ptr [{GAME_JOIN_AT:#x}]", "mov byte ptr [edx], 0", "9:", "pop edx", "ret"), this=True, game=True)
# The default rules' load (scenario_load_default) where the mark is: they
# load, as an install has them, but where the player has quit already. A
# quick start whose load fails shows the menu's loop again at once, without
# end but for a quit.
GAME_STUBS["scenario_load_default"] = Guest(1, RESULT + (
    "push edx", f"mov edx, dword ptr [{GAME_QUIT_MARK:#x}]", f"sub edx, {GAME_QUIT_MAGIC:#x}", "cmp edx, 8", "ja 9f",
    f"mov edx, dword ptr [{GAME_QUIT_AT:#x}]", "cmp dword ptr [edx], 0", "jne 9f", "xor eax, eax", "9:", "pop edx",
    "ret 4"), this=True, game=True)
GAME_STUBS["animator_place"] = Guest(6, ("push edx", "mov edx, dword ptr [esp+8]") + RESULT
                                     + ("mov dword ptr [edx], eax", "mov edx, dword ptr [esp+12]") + RESULT
                                     + ("mov dword ptr [edx], eax", "pop edx", "ret 24"), this=True, game=True,
                                     bytes=(4, 5))
# The advisors' evaluation of a script's condition (advisors.cpp's
# scripts) writes its two results, which the scripts' callers read.
GAME_STUBS["advisors_evaluate"] = Guest(3, ("push edx", "mov edx, dword ptr [esp+12]") + RESULT
                                        + ("mov dword ptr [edx], eax", "mov edx, dword ptr [esp+16]") + RESULT
                                        + ("mov dword ptr [edx], eax", "pop edx") + RESULT + ("ret 12",),
                                        this=True, game=True)
# The front end's stubs whose flag is a byte that its callers push with
# what they like above it: a new game's (world_setup_run's 2nd,
# world_setup_load_art's), a new game's list (player_setup_list_civs) and a
# LAN's (gamespy_connect), and the Civilopedia's remembering of a page (civilopedia_show_entry's 2nd).
for _name, _at in (("world_setup_run", 1), ("world_setup_load_art", 1), ("player_setup_list_civs", 0),
                   ("gamespy_connect", 0), ("civilopedia_show_entry", 1)):
    GAME_STUBS[_name] = dataclasses.replace(GAME_STUBS[_name], bytes=(_at,))
# The Civilopedia's entries' constructors: the entry, its vtable the
# callbacks' (its 8 and 0x14 among them).
# Each sets its kind (+0x10c) and the index of its record or section
# (+0x110), which the reading files it under in its kind's table, the links
# (+0x114 to +0x120) none, and a record's its name and Civilopedia key (+4
# and +0x44, at most 0x3f bytes each), as the constructors do (0x004de430:
# a section's kind is its font's, its index its own kind; a building's an
# improvement's, 5; a good's a bonus resource's, 0xd; a worker job's 7; a
# terrain's 8, each indexed by its record; a job's or terrain's of its
# flag none of a record's, its texts here empty).


def _pedia_text(src: str, dst: int) -> tuple[str, ...]:
    """Code that copies the text at esi+src to ecx+dst, at most 0x3f bytes
    and its NUL, keeping every register but eax and the flags."""
    return ("push esi", "push edi", f"lea esi, [esi+{src}]", f"lea edi, [ecx+{dst}]", "push ecx", "mov ecx, 0x3f",
            "81:", "mov al, byte ptr [esi]", "mov byte ptr [edi], al", "test al, al", "jz 82f", "inc esi", "inc edi",
            "dec ecx", "jnz 81b", "mov byte ptr [edi], 0", "82:", "pop ecx", "pop edi", "pop esi")


for _name, _n, _kind, _record in (("civilopedia_section_construct", 4, "dword ptr [esp+16]", None),
                                  ("civilopedia_building_construct", 1, "5", ("scenario_buildings", 0x110, 0x44, 0x64)),
                                  ("civilopedia_good_construct", 1, "0xd", ("scenario_goods", 0x5C, 4, 0x1C)),
                                  ("civilopedia_worker_job_construct", 2, "7", ("scenario_worker_jobs", 0x74, 4, 0x24)),
                                  ("civilopedia_terrain_construct", 2, "8", ("scenario_terrains", 0xF0, 4, 0x2C))):
    _body = ["mov dword ptr [ecx], offset 91f", f"mov eax, {_kind}", "mov dword ptr [ecx+0x10c], eax",
             "mov eax, dword ptr [esp+4]", "mov dword ptr [ecx+0x110], eax", "mov dword ptr [ecx+0x114], 0",
             "mov dword ptr [ecx+0x118], -1", "mov dword ptr [ecx+0x11c], 0", "mov dword ptr [ecx+0x120], -1",
             "mov byte ptr [ecx+4], 0", "mov byte ptr [ecx+0x44], 0"]
    if _record is not None:
        _global, _size, _name_at, _key_at = _record
        _body += ["cmp dword ptr [esp+8], 0" if _n == 2 else "cmp eax, eax", "jne 83f", "push esi",
                  f"imul esi, eax, {_size}", f"add esi, dword ptr [{{{_global}}}]"]
        _body += list(_pedia_text(f"{_name_at:#x}", 4)) + list(_pedia_text(f"{_key_at:#x}", 0x44)) + ["pop esi", "83:"]
    GAME_STUBS[_name] = Guest(_n, tuple(_body) + ("mov eax, ecx", f"ret {4 * _n}", "91:",
                                                  ".long C_thiscall0, C_thiscall0, C_thiscall0, C_thiscall0, C_thiscall0, C_thiscall0"),
                              this=True, callbacks=("thiscall0",), game=True)
# Whom the player meets: one of the first players, or none (-1).
GAME_STUBS["diplomacy_form_choose_player"] = Guest(1, RESULT + ("and eax, 3", "dec eax", "ret 4"), this=True,
                                                   game=True)
# The text's wrapping, whose callers loop while it gives the rest: none.
GAME_STUBS["surface_wrap_text"] = Guest(3, ("xor eax, eax", "ret 12"), this=True, game=True)
GAME_STUBS["surface_wrap_line"] = Guest(2, ("xor eax, eax", "ret 8"), this=True, game=True)
GAME_STUBS["animator_draw_effects"] = Guest(3, RESULT + ("ret 12",), this=True, game=True, bytes=(1, 2))
GAME_STUBS["animator_draw_messages"] = Guest(4, RESULT + ("ret 16",), this=True, game=True, bytes=(1, 2))
# The table's constructor (a member of the surface and of the popup), the
# pcx test's stub of it, which every test shares: it returns `this`.
STUBS["steam"][0x0062AB40] = STUBS["gog"][0x0060EFF0] = "table_construct"
GAME_STUBS["table_construct"] = Guest(0, ("mov eax, ecx", "ret"), this=True, game=True)
# The window's making mostly succeeds, as its error ends what makes it: 0,
# but the queue's value when its three low bits are 0.
GAME_STUBS["window_create"] = Guest(9, RESULT + ("test al, 7", "jz 5f", "xor eax, eax", "5:", "ret 36"), this=True,
                                    game=True)
# A window's invalidation of a rectangle (window_open's, on its stack):
# the rectangle copied into the window (0x230, random bytes otherwise),
# which compares it, as the call log has only its address.
for _name in ("window_invalidate", "window_invalidate_child"):
    GAME_STUBS[_name] = Guest(1, ("push esi", "push edi", "mov esi, dword ptr [esp+12]")
                              + sum(((f"mov edi, dword ptr [esi+{4 * k}]", f"mov dword ptr [ecx+{0x230 + 4 * k:#x}], edi")
                                     for k in range(4)), ())
                              + ("pop edi", "pop esi") + RESULT + ("ret 4",), this=True, game=True)
# The unit the main screen shows at a tile: the one that ui.py's
# main-screen holds at 0x5000, or none, the same at each call.
GAME_STUBS["main_screen_unit_at"] = Guest(3, RESULT + ("mov eax, dword ptr [ecx+0x5000]", "ret 12"), this=True,
                                          game=True)
# Whether the main screen hides a unit from its player, a query of the unit
# that gives the same at each call: one unit in eight, by its address.
STUBS["steam"][0x004EC5E0] = STUBS["gog"][0x004E3D90] = "main_screen_hides_unit"
GAME_STUBS["main_screen_hides_unit"] = Guest(1, RESULT + ("mov eax, dword ptr [esp+4]", "shr eax, 4", "test al, 7",
                                                          "setz al", "movzx eax, al", "ret 4"), this=True, game=True)
# A context menu's items, whose texts the stubs hash into MENU_TEXT_HASH as
# they are added, as the call log has only their address, and whose ids
# they keep in the menu's next item as the menu does; and its open, which
# chooses one of them, or none, by the queue's value.
_MENU_TEXT = ("push eax", "push ecx", "push edx", "push esi", "mov esi, dword ptr [esp+24]",
              f"mov edx, dword ptr [{MENU_TEXT_HASH:#x}]", "2:", "movzx ecx, byte ptr [esi]", "test ecx, ecx",
              "jz 3f", "imul edx, edx, 31", "add edx, ecx", "inc esi", "jmp 2b", "3:",
              f"mov dword ptr [{MENU_TEXT_HASH:#x}], edx", "pop esi", "pop edx", "pop ecx", "pop eax")
for _steam, _gog, _name, _n in ((0x0063B090, 0x00619E70, "context_menu_add_item", 4),
                                (0x0063B420, 0x0061A110, "context_menu_add_item_and_set_color", 3)):
    STUBS["steam"][_steam] = STUBS["gog"][_gog] = _name
    GAME_STUBS[_name] = Guest(_n, RESULT + _MENU_TEXT + (
        "push eax", "push edx", "mov eax, dword ptr [ecx+0x2184]", "cmp eax, 0x100", "jae 4f", "imul eax, eax, 0x1c",
        "mov edx, dword ptr [esp+12]", "mov dword ptr [ecx+eax+0x580], edx", "mov dword ptr [ecx+eax+0x584], 1",
        "inc dword ptr [ecx+0x2184]", "4:", "pop edx", "pop eax", f"ret {4 * _n}"), this=True, game=True)
# The tile's menu's list's index out of range, which throws: never, as
# the menu indexes only its items.
STUBS["steam"][0x004F6B20] = STUBS["gog"][0x004EDBE0] = "menu_unit_items_out_of_range"
GAME_STUBS["menu_unit_items_out_of_range"] = Guest(0, RESULT + ("ret",), this=True, game=True)
STUBS["steam"][0x0063B9F0] = STUBS["gog"][0x0061A480] = "context_menu_open"
GAME_STUBS["context_menu_open"] = Guest(3, RESULT + (
    "push edx", "push esi", "mov esi, dword ptr [ecx+0x2184]", "and esi, 0xff", "inc esi", "and eax, 0xffff",
    "xor edx, edx", "div esi", "dec edx", "mov dword ptr [ecx+0x2190], edx", "pop esi", "pop edx", "ret 12"),
    this=True, game=True)
# The tile under a point: the queue's value's two low bits its x and 1 its
# y, a tile of any world map, written where the two pointers say, and its
# bit 0 the result.
GAME_STUBS["main_screen_tile_from_point"] = Guest(4, RESULT + (
    "push edx", "mov edx, dword ptr [esp+16]", "push eax", "and eax, 3", "mov dword ptr [edx], eax", "pop eax",
    "mov edx, dword ptr [esp+20]", "mov dword ptr [edx], 1", "pop edx", "and eax, 1", "ret 16"), this=True,
    game=True)
# The main screen's size of a screen in tiles: the queue's value's four low
# bits its width and 3 its height, written where the two pointers say.
GAME_STUBS["main_screen_tile_size"] = Guest(2, RESULT + (
    "push edx", "mov edx, dword ptr [esp+8]", "push eax", "and eax, 15", "mov dword ptr [edx], eax", "pop eax",
    "mov edx, dword ptr [esp+12]", "mov dword ptr [edx], 3", "pop edx", "ret 8"), this=True, game=True)
# A unit command's result, 0 or 1 by the queue's bit 0, and a key's move
# of the selected unit, which ends the key where it moved it: done only by
# one in eight of the queue's values.
GAME_STUBS["main_screen_issue_command"] = Guest(2, RESULT + ("and eax, 1", "ret 8"), this=True, game=True)
GAME_STUBS["main_screen_move_unit"] = Guest(3, RESULT + ("test al, 7", "setz al", "movzx eax, al", "ret 12"), this=True,
                                            game=True)
# A command button's tooltip: one of the interface's command texts (ui.py's
# main-gui), as the original builds one of them into a buffer; a unit
# type's icon, one of the eight sprites of ui.py's gui-icons.
GAME_STUBS["main_gui_command_tooltip"] = Guest(1, RESULT + ("and eax, 0x3f", "imul eax, eax, 0x104",
                                                            "lea eax, [ecx+eax+0x4258]", "ret 4"), this=True, game=True)
GAME_STUBS["unit_icon_index"] = Guest(3, RESULT + ("and eax, 7", "ret"), game=True)
# A tile's place on the screen: the queue's value's ten low bits its x and
# its next seven its y (near the top, where a form put below the tile can
# go off the screen's top or bottom), written where the two pointers say. A landmark's name, as
# terrain_name's, its record.
GAME_STUBS["main_screen_tile_to_point"] = Guest(4, RESULT + (
    "push edx", "mov edx, dword ptr [esp+16]", "push eax", "and eax, 0x3ff", "mov dword ptr [edx], eax", "pop eax",
    "push eax", "shr eax, 10", "and eax, 0x7f", "mov edx, dword ptr [esp+24]", "mov dword ptr [edx], eax", "pop eax",
    "pop edx", "ret 16"), this=True, game=True)
GAME_STUBS["terrain_landmark_name"] = Guest(0, RESULT + ("mov eax, ecx", "ret"), this=True, game=True)
# A list box's draw, by the queue's bits: its layout changed (bit 0), and
# its result (bits 1 and 2): 0, 7 (the attach takes the box's own size) or
# an error.
GAME_STUBS["list_box_draw"] = Guest(0, RESULT + ("test al, 1", "jz 4f", "inc dword ptr [ecx+0x14]", "4:", "shr eax, 1",
                                                 "and eax, 3", "jz 5f", "cmp eax, 3", "je 6f", "mov eax, 7", "5:",
                                                 "ret", "6:", "mov eax, 0x13", "ret"), this=True, game=True)
# The FLC's constructor, which the end's Historical Ranking passes to an
# iterator, calls the FLC player's: the flc test's stub of it (flc.stubs),
# which every test shares.
STUBS["steam"][0x00607C00] = STUBS["gog"][0x005F7B30] = "flc_player_construct"
GAME_STUBS["flc_player_construct"] = Guest(0, ("mov eax, ecx", "ret"), this=True, game=True)
# A script line's condition is the index of its keyword (one of eight) or
# -1 for none, which ends the scripts' loops over their lines.
GAME_STUBS["script_line_condition"] = Guest(1, RESULT + ("and eax, 0xf", "cmp eax, 8", "jb 3f", "or eax, -1", "3:",
                                                         "ret"), game=True)
# A surface's line height is its font's ascent and descent, or its height,
# which every font has (1 to 32 pixels here): never 0, which the lists of
# the diplomacy screen divide their room by.
GAME_STUBS["surface_line_height"] = Guest(0, RESULT + ("and eax, 0x1f", "inc eax", "ret"), this=True, game=True)

# The popup's destructor and its parts. The releases' compilers inline the
# destructor to different depths at each place, GOG's even within one
# function (the file browser's OK, #169), and how they arrange it is no part
# of the game (AGENTS.md): so its stubs and its parts' are not in the call
# log and take no result. What the inlined code leaves is the popup's (a
# local, dead as its function returns, or the test's) but for the object
# arena that a name list's destruction gives back (popup_list_destruct,
# which runs as its code), which the stub of the popup's constructor makes
# the arena of its lists, so that giving it back changes nothing.
POPUP_PARTS = ("popup_destruct", "popup_base_destruct", "table_destruct", "popup_1468_destruct", "popup_1674_destruct",
               "popup_1bec_destruct", "popup_part_destruct", "name_list_clear", "name_list_base_destruct",
               "arena_list_destruct", "popup_13a8_destruct", "button_destruct", "button_destruct_members",
               "button_base_destruct", "popup_5a4_destruct", "popup_1670_destruct", "popup_15e8_destruct",
               "popup_150c_destruct", "popup_14c8_destruct", "popup_14cc_destruct")
for _name in POPUP_PARTS:
    GAME_STUBS[_name] = dataclasses.replace(
        GAME_STUBS[_name], body=(DROP_POPUP if _name in ("popup_destruct", "popup_part_destruct") else ()) + ("ret",),
        recorded=False)


def uses_result(body: tuple[str, ...]) -> bool:
    """Whether a guest's body takes a result from the queue (RESULT)."""
    n = len(RESULT)
    return any(body[k:k + n] == RESULT for k in range(len(body) - n + 1))


def answering(g: Guest, r: answers.Returns) -> Guest:
    """`g` answering `r`: a body that takes a result from the queue maps its
    answer into the range before each of its returns (answers.fit), which
    keeps one in it, so that what it makes of the queue's bits stays as it
    was; one that makes its answer otherwise answers as it does, which its
    returns' checks hold to the range."""
    body = g.body
    if answers.has_labels(body, answers.FIT_LABELS):
        raise ValueError(f"a stub's body has one of the labels {answers.FIT_LABELS}, which the range's code uses")
    if uses_result(body) and not r.pointer:
        fitted = answers.fit(r)
        body = tuple(x for line in body for x in ((*fitted, line) if answers.is_ret(line) else (line,)))
    return dataclasses.replace(g, body=body, returns=r)


# The texts that the game gives from its records (a government's leader
# title, a leader's possessive, an era's name, a culture's comparison):
# texts of their own, as player_name's, which the callers pass to the
# popups' parameters; and a message's rectangle, its member at 0x28.
for _name, _k, _letter, _pops in (("government_leader_title", 3, "T", 8), ("player_leader_possessive", 4, "P", 8),
                                  ("scenario_era_name", 5, "E", 4), ("culture_compare_text", 6, "C", 8)):
    GAME_STUBS[_name] = dataclasses.replace(GAME_STUBS[_name], body=player_name(_k, _letter, _pops))
GAME_STUBS["map_message_rect"] = dataclasses.replace(GAME_STUBS["map_message_rect"],
                                                     body=("lea eax, [ecx+0x28]", "ret"))
for _name, _r in answers.RETURNS.items():
    GAME_STUBS[_name] = answering(GAME_STUBS[_name], _r)
for _name, _r in answers.CALLBACK_RETURNS.items():
    CALLBACKS[_name] = answering(CALLBACKS[_name], _r)
# A callback of the queue's results without a declared answer stands for
# any method of its convention (thiscall1 in a vtable's slot), whose result
# the code calling it must not read as more than a bool: a thiscall one
# answers 0 or 1 (a cdecl or stdcall one, the C runtime's callbacks of its
# own tests, the queue's result),
# as a C++ bool, which the callers that read al alone take (MSVC's bool is
# 0 or 1 in al); called from an indirect call whose caller reads more of
# eax (the overrides test's ANSWER_SITES), it faults, and the state fails: a
# slot whose result is read takes a callback of its own, whose answer is
# the method's (answers.CALLBACK_RETURNS). Its return address is that of
# the call in the original's copy: the hand-written side's calls come from
# elsewhere, so the fault is the original's alone.
def generic_check(body: tuple[str, ...], method: bool) -> tuple[str, ...]:
    checked = ("push eax", "push ecx", f"cmp dword ptr [{ANSWER_SITES_MARK:#x}], {ANSWER_SITES_MAGIC:#x}", "jne 92f",
               f"mov ecx, dword ptr [{ANSWER_SITES:#x}]", "mov eax, dword ptr [esp+8]",
               "90:", "cmp dword ptr [ecx], 0", "je 92f", "cmp dword ptr [ecx], eax", "je 93f", "add ecx, 8",
               "jmp 90b",
               "93:", "cmp dword ptr [ecx+4], 0", "jne 92f",
               f"sub eax, {CODE_BASE:#x}", f"mov eax, dword ptr [eax+{ANSWER_FAULT:#x}]",
               "92:", "pop ecx", "pop eax")
    if not method:
        return checked + body
    return checked + tuple(x for line in body for x in (("and eax, 1", line) if answers.is_ret(line) else (line,)))


GENERIC_CALLBACKS = frozenset(n for n, g in CALLBACKS.items() if uses_result(g.body) and g.returns is None)
for _name in GENERIC_CALLBACKS:
    CALLBACKS[_name] = dataclasses.replace(CALLBACKS[_name], body=generic_check(CALLBACKS[_name].body,
                                                                                   CALLBACKS[_name].this))


def answer_sites_table(name: str, copied: list[tuple[int, Snippet]],
                       sites: dict[int, list[tuple[int, bool]]]) -> Snippet:
    """The table of ANSWER_SITES: the return addresses, in the copies, of
    the indirect calls of `copied` (function, its copy) whose callers read
    the result (`sites`, by function: the return addresses' offsets from
    its entry, and whether the callers read al alone), each with that
    flag, ended by 0."""
    # Its entry returns at once, as the lifter decodes from it: the table
    # follows, which it does not decode.
    lines = [f"{name}:", "ret"] + [f".long {copy.name} + {off:#x}, {int(al)}" for f, copy in copied
                                   for off, al in sites.get(f, ())]
    return Snippet(lines + [".long 0"], name=name)


def answer_sites_init(table: Snippet):
    """The state's ANSWER_SITES and its mark."""
    def f(rng, st):
        st.write(ANSWER_SITES, (table.entry + 1).to_bytes(4, "little"))
        st.write(ANSWER_SITES_MARK, ANSWER_SITES_MAGIC.to_bytes(4, "little"))
    return f


def check_stub_pops(prog, stubs: dict[int, str]):
    """Raises ValueError for a game function's stub that pops other than
    the function's returns do (its `ret`'s bytes): the original's caller
    then runs on with esp off, and an argument the stub leaves out is one
    the hand-written code may pass wrongly unseen (menu_bar_highlight's
    second once was). A function that ends only in tail jumps is left to
    the release whose function returns itself, as the stubs are both
    releases'."""
    bad = []
    for addr, name in sorted(stubs.items()):
        g = GAME_STUBS.get(name)
        rets = {line for line in (g.body if g else ()) if isinstance(line, str) and line.split()[0] == "ret"}
        if not rets:
            continue
        pops = {int(r.split()[1], 0) if len(r.split()) > 1 else 0 for r in rets}
        try:
            blocks = prog.build_function(addr).blocks.values()
        except RecompileError:
            continue
        orig = {b.last.i.immediate16 if b.last.i.op_count else 0 for b in blocks if b.kind == "ret"}
        if orig and pops != orig:
            bad.append(f"{name} at {addr:08x} pops {sorted(pops)}, the original {sorted(orig)}")
    if bad:
        raise ValueError("game stubs that pop other than their functions: " + "; ".join(bad))


def answer_reads(res: registers.Result, va: int) -> int:
    """The parts of eax that the callers of the function at `va` are known to
    read after it returns, as a value or by a push (registers.py)."""
    v = res.ret.get(va, 0)
    return (v >> registers.VALUE_KNOWN | v >> registers.PUSH_KNOWN) & registers.ALL & 7


def answer_problem(res: registers.Result, va: int, name: str, g: Guest) -> str | None:
    """Why the stub `g` of the game function at `va` does not answer as the
    function does (answers.py): its callers read a result that it declares
    no range of."""
    read = answer_reads(res, va)
    # A result has its low byte: reads of the bits above it alone are of
    # what the function leaves under a byte its caller writes (a merge).
    if not read & 1 or g.returns is not None:
        return None
    return f"{name} at {va:08x}, whose callers read {', '.join(registers.names(read))}, declares no range"


def check_answers(res: registers.Result, stubs: dict[int, str]):
    """Raises ValueError for the game stubs whose functions' callers read a
    result that the stub does not declare the range of (answer_problem)."""
    bad = [p for va, name in sorted(stubs.items())
           if (p := answer_problem(res, va, name, GAME_STUBS[name])) is not None]
    if bad:
        raise ValueError("game stubs that answer no declared range (answers.py): " + "; ".join(bad))


def check_keeps(path: str, ov, read: dict | None):
    """Checks that the `keeps` of an override without its frame hold what
    later code reads of its frame and registers (kept.json, `read`)."""
    if read is None:
        raise ValueError(f"{path}: [{ov.name}] has frame = false, but tools/recomp/data/kept.json, which says what "
                         "later code reads of it, predates it: rerun the stack audit (docs/re/stack.md)")
    have = {o + k for o, n in ov.keeps_frame for k in range(n)}
    missing = [[o, n] for o, n in read["frame"] if not set(range(o, o + n)) <= have]
    regs = registers.parse(ov.keeps_registers)
    lacking = registers.parse(read["registers"]) & ~regs
    if missing or lacking:
        raise ValueError(f"{path}: [{ov.name}] has frame = false, but its keeps lack what later code reads "
                         f"(tools/recomp/data/kept.json): frame {missing}, registers {registers.names(lacking)}")


def popup_anchored(load: str) -> list[str]:
    """`load` into eax, with a stack address replaced by its offset in the
    popup of POPUP_ANCHOR plus POPUP_ARGUMENT where it points into it and
    the popup's frame lives (it is not below esp), else by
    heap.STACK_ARGUMENT (heap.stack_masked)."""
    (lo, hi), (lo2, hi2) = (DEEP_STACK, STACK + STACK_SIZE), (heap.STACKS, heap.STACK_TOP)
    return [load, f"cmp eax, {lo:#x}", "jb 44f", f"cmp eax, {hi:#x}", "jb 45f", "44:", f"cmp eax, {lo2:#x}", "jb 47f",
            f"cmp eax, {hi2:#x}", "jae 47f", "45:", f"cmp dword ptr [{POPUP_ANCHOR:#x}], esp", "jb 46f",
            f"sub eax, dword ptr [{POPUP_ANCHOR:#x}]", f"cmp eax, {POPUP_SPAN:#x}", "jae 46f",
            f"add eax, {POPUP_ARGUMENT:#x}", "jmp 47f", "46:", f"mov eax, {heap.STACK_ARGUMENT:#x}", "47:"]


def record(tag: int, g: Guest) -> list[str]:
    """Code that appends a call of `g` to the call log: `tag`, then ecx if
    it is thiscall, then its stack arguments (heap.STACK_ARGUMENT for a stack
    address, or its offset in a popup on the stack, popup_anchored()), and where later code reads frames below it its esp and the
    callee-saved registers it saves there (Guest.depth and saves). It keeps
    every register but the flags."""
    values = [[f"mov eax, {tag:#x}"]] + ([popup_anchored("mov eax, ecx")] if g.this else [])
    # After the two pushes, the first argument is at esp + 12.
    values += [[f"movzx eax, byte ptr [esp+{12 + 4 * k}]"] if k in g.bytes else
               popup_anchored(f"mov eax, dword ptr [esp+{12 + 4 * k}]") for k in range(g.nargs)]
    if g.depth:
        values += [["lea eax, [esp+8]"]]
    values += [[f"mov eax, {r}"] for r in g.saves]
    out = ["push eax", "push edx", f"inc dword ptr [{LOG_COUNT:#x}]"]
    for v in values:
        out += v + [f"mov edx, dword ptr [{LOG_HASH:#x}]", "xor edx, eax", f"imul edx, edx, {FNV_PRIME:#x}",
                f"mov dword ptr [{LOG_HASH:#x}], edx", f"mov edx, dword ptr [{LOG_PTR:#x}]",
                f"cmp edx, dword ptr [{LOG_END:#x}]", "jae 1f", "mov dword ptr [edx], eax",
                f"add dword ptr [{LOG_PTR:#x}], 4", "1:"]
    return out + ["pop edx", "pop eax"]


def guest_snippet(name: str, g: Guest, tag: str | None = None) -> Snippet:
    """`g` at label `name`; the CRC of `tag` (by default `name`) is its tag
    in the call log."""
    rec = record(zlib.crc32((tag or name).encode()), g) if g.recorded else []
    body = answers.checked(g.body, g.returns) if g.returns else g.body
    # Its traps (ud2) are its answers' checks (answers.check, GENERIC_CHECK).
    return Snippet([f"{name}:"] + rec + list(body), name=name, answers="ud2" in body)


@dataclass(frozen=True)
class Kind:
    """An argument kind of overrides.toml, parsed (parse_kind)."""
    text: str
    base: str  # the kind without its parameters
    guests: tuple[tuple[str, int | None], ...] = ()  # CALLBACKS, with an object's vtable offsets
    n: int = 0  # enum:<n> values, table:<n> entries
    entry: Kind | None = None  # a table's entries
    span: tuple[int, int] | None = (0, 0)  # image:<lo>:<hi>; None for image, the global's own bytes
    values: tuple[int, ...] = ()  # one-of:<value>,...
    strings: bool = False  # image:strings
    reads: bool = False  # count:reads, cch:reads

    def callbacks(self) -> set[str]:
        return {g for g, _ in self.guests} | (self.entry.callbacks() if self.entry else set())

    def edges(self) -> list[int] | None:
        """The edge values of a numeric kind, None for the others."""
        if self.base == "enum":
            # Its values, as whole dwords: the game's callers pass no other
            # (a flag that the code reads as a byte is a bool or a char).
            return list(range(self.n))
        if self.base == "records":
            return list(range(self.n + 1))
        if self.base in ("within", "player-id"):
            lo, hi = self.values
            return [v & M32 for v in sorted({lo, lo + 1, (lo + hi) // 2, hi - 1, hi} & set(range(lo, hi + 1)))]
        if self.base == "span":
            # Its ends and its middle.
            lo, hi = self.values
            return sorted({lo & M32, hi & M32, (lo + hi) // 2 & M32})
        return NUMERIC.get(self.base)

    def edge_count(self) -> int:
        """How many edge cases the kind's edge states combine, 0 for kinds
        that go through theirs on their own."""
        edges = self.edges()
        if self.base == "one-of":
            return len(self.values)
        return len(edges) if edges is not None else 2 if self.base == "bool" else COMBINED_KINDS.get(self.base, 0)


def parse_kind(text: str) -> Kind:
    """The kind `text` names (README.md, "overrides"); ValueError if the
    tester does not know it."""
    base, _, param = text.partition(":")
    if base == "buffer" and param:
        n = int(param, 0)
        if not 1 <= n <= BUFFER_MAX:
            raise ValueError(text)
        return Kind(text, base, n=n)
    if base in ("pointer", "pointer-or-null") and param:
        n = int(param, 0)
        if not 0 < n <= ARRAY_MAX:
            raise ValueError(text)
        return Kind(text, base, n=n)
    if base in ("function-table", "onexit") and not param:
        return Kind(text, base, FUNCTIONS)
    if base == "function-table-end" and not param:
        return Kind(text, base)
    if base in ("count", "cch") and param == "reads":
        return Kind(text, base, reads=True)
    # only-of: a one-of whose random states take no other value either (n).
    if base in ("map-x", "map-y", "tile-index") and param in ("off", "none"):
        return Kind(text, base, n=1 if param == "off" else 2)
    # span:<lo>,<hi>: a number the game gives from lo to hi, both included.
    if base == "span" and param:
        lo, hi = (int(v, 0) for v in param.split(","))
        if not -0x80000000 <= lo <= hi <= 0x7FFFFFFF:
            raise ValueError(text)
        return Kind(text, base, values=(lo, hi))
    if base in ("one-of", "only-of") and param:
        return Kind(text, "one-of", values=tuple(int(v, 0) & M32 for v in param.split(",")), n=int(base == "only-of"))
    # A map of tiles without callbacks for its tiles has its own vtable's
    # lookup all the same.
    if base == "map-tiles" and not param:
        return Kind(text, base, (("map_record", None),))
    if base == "map-world" and not param:
        return Kind(text, base, (("tile_overlays", None), ("tile_terrain_type", None),
                                 ("tile_has_building_guest", None), ("tile_city_owner_guest", None),
                                 ("tile_building_owner_guest", None), ("thiscall4", None), ("thiscall1", None),
                                 ("thiscall0", None), ("tile_set_terrain", None), ("tile_terrain_rule", None)))
    if base in unit_queries.KINDS and not param:
        return Kind(text, base, unit_queries.GUESTS.get(base, ()))
    if base in city_queries.KINDS and not param:
        return Kind(text, base, city_queries.GUESTS.get(base, ()))
    if base in city_turn.KINDS and not param:
        return Kind(text, base, city_turn.GUESTS.get(base, ()))
    if base in path_search.KINDS and not param:
        return Kind(text, base, path_search.GUESTS.get(base, ()))
    if base in bombard.KINDS and not param:
        return Kind(text, base, bombard.GUESTS.get(base, ()))
    if base in territory.KINDS and not param:
        return Kind(text, base, territory.GUESTS.get(base, ()))
    if base in map_generation.KINDS and not param:
        return Kind(text, base, map_generation.GUESTS.get(base, ()))
    if base in map_placement.KINDS and not param:
        return Kind(text, base, map_placement.GUESTS.get(base, ()))
    if base in map_terrain.KINDS and not param:
        return Kind(text, base, map_terrain.GUESTS.get(base, ()))
    if base in map_rivers.KINDS and not param:
        return Kind(text, base, map_rivers.GUESTS.get(base, ()))
    if base in tile_rules.KINDS and not param:
        return Kind(text, base, tile_rules.GUESTS.get(base, ()))
    if base in dates.KINDS and not param:
        return Kind(text, base)
    if base in map_scenario.KINDS and not param:
        return Kind(text, base, map_scenario.GUESTS.get(base, ()))
    if base in unit_commands.KINDS and not param:
        return Kind(text, base, unit_commands.GUESTS.get(base, ()))
    if base in unit_move.KINDS and not param:
        return Kind(text, base, unit_move.GUESTS.get(base, ()))
    if base == "tile-io" and not param:
        return Kind(text, base, TILE_IO_GUESTS)
    if base == "player" and not param:
        return Kind(text, base, players.GUESTS)
    if base in PLAYER_PARTS and not param:
        return Kind(text, base)
    if base == "unit" and not param:
        return Kind(text, base, UNIT_GUESTS)
    if base == "city" and not param:
        return Kind(text, base, CITY_GUESTS)
    if base in biq.KINDS:
        biq.check(text)
        return Kind(text, base, biq.guests(text))
    if base in sections.KINDS:
        return Kind(text, base)
    if base in paths.KINDS and not param:
        return Kind(text, base)
    if base in saves.KINDS and not param:
        return Kind(text, base, saves.GUESTS.get(base, ()))
    if base in autosaves.KINDS and not param:
        return Kind(text, base)
    if base in scenario_file.KINDS and not param:
        return Kind(text, base)
    if base in hall_of_fame.KINDS and not param:
        return Kind(text, base, hall_of_fame.GUESTS.get(base, ()))
    if base in scenario_list.KINDS and not param:
        return Kind(text, base, scenario_list.GUESTS.get(base, ()))
    if base in ui.KINDS and not param:
        return Kind(text, base, ui.GUESTS.get(base, ()))
    if base in file_browser.KINDS and not param:
        return Kind(text, base, file_browser.GUESTS.get(base, ()))
    if base in startup.KINDS and not param:
        return Kind(text, base)
    if base in ini_file.KINDS and not param:
        return Kind(text, base)
    if base in file_dialog.KINDS and not param:
        return Kind(text, base)
    if base in replay.KINDS and not param:
        return Kind(text, base, replay.GUESTS.get(base, ()))
    if base in (*COMBINED_KINDS, *MOVE_KINDS, *CAT_KINDS) and not param:
        return Kind(text, base)
    if base in NUMERIC or base in EDGES and base not in ("callback", "callback-or-null", "object", "id-slots", "tile"):
        if param:
            raise ValueError(text)
        return Kind(text, base)
    if base == "rand-hit":
        n = int(param, 0)
        if not 1 <= n <= 0x8000:
            raise ValueError(text)
        return Kind(text, base, n=n)
    if base == "within" and param.count(":") == 1:
        lo, hi = (int(v, 0) for v in param.split(":"))
        if not -(1 << 31) <= lo <= hi < 1 << 32:
            raise ValueError(text)
        return Kind(text, base, values=(lo, hi))
    if base == "player-id" and not param:
        return Kind(text, base, values=(0, 31))
    if base in ("enum", "records"):
        n = int(param, 0)
        if not 1 <= n <= ENUM_MAX:
            raise ValueError(text)
        return Kind(text, base, n=n)
    if base in ("callback", "callback-or-null"):
        if param not in CALLBACKS:
            raise ValueError(text)
        return Kind(text, base, ((param, None),))
    if base == "tile" and not param:
        return Kind(text, base)
    if base in ("object", "vtable", "id-slots", "tile", "map-tiles"):
        guests = []
        n = 0
        size, colon, rest = param.partition(":")
        if base == "object" and colon or base == "id-slots":
            n, param = int(size, 0), rest
            if not 4 <= n <= ARRAY_MAX:
                raise ValueError(text)
        for slot in param.split(",") if param or base != "id-slots" else ():
            g, at, off = slot.partition("@")
            o = int(off, 0)
            if g not in CALLBACKS or not at or not 0 <= o < VTABLE_MAX or o % 4 or o in {x for _, x in guests}:
                raise ValueError(text)
            guests.append((g, o))
        # A map of tiles has its own vtable's lookup too.
        if base == "map-tiles":
            guests.append(("map_record", None))
        return Kind(text, base, tuple(guests), n=n)
    if base == "table":
        n, _, entry = param.partition(":")
        k = Kind(text, base, n=int(n, 0), entry=parse_kind(entry))
        if not 1 <= k.n <= TABLE_MAX or k.entry.base not in DWORD_KINDS:
            raise ValueError(text)
        return k
    if base in ("stdio-world", "cfltcvt-table", "count-out", "pioinfo-start", "mbctype") and not param:
        return Kind(text, base)
    if base == "image":
        if not param:
            return Kind(text, base, span=None)
        if param == "strings":
            return Kind(text, base, span=None, strings=True)
        lo, _, hi = param.partition(":")
        k = Kind(text, base, span=(int(lo, 0), int(hi, 0)))
        if not 0 < k.span[1] - k.span[0] <= IMAGE_MAX:
            raise ValueError(text)
        return k
    raise ValueError(text)


def parse_args(ov, path: str, globals_at: dict[str, int]) -> list[tuple[str | int | tuple | None, Kind]]:
    """(where, kind) per argument, global and thread field the override
    sets: where is a register, None for the next stack argument, a global's
    address, or ("thread", offset) for a field of the thread's data
    block."""
    out: list[tuple[str | int | tuple | None, str]] = []
    for a in ov.args:
        reg, _, kind = a.rpartition("=")
        if reg and reg not in ("edx:eax", "eax", "ecx", "edx", *X87_ARGS):
            raise ValueError(f"{path}: [{ov.name}] has an argument {a!r} the tester does not know")
        # A double can be a stack argument too.
        if reg in X87_ARGS and kind not in X87_ARGS[reg] or kind == "rounding" and reg != "cw" or \
                kind == "double" and reg not in ("", "st0"):
            raise ValueError(f"{path}: [{ov.name}] has an argument {a!r}: the x87 kinds are "
                             + ", ".join(f"{r}={'|'.join(k)}" for r, k in X87_ARGS.items())
                             + ", and a double on the stack")
        out.append((reg or None, kind))
    for g, kind in ov.globals:
        name, offset = overrides_toml.global_field(path, ov.name, g)
        out.append((globals_at[name] + offset, kind))
    out += [(("thread", off), kind) for off, kind in ov.thread]
    parsed = []
    for where, text in out:
        try:
            k = parse_kind(text)
        except ValueError:
            raise ValueError(f"{path}: [{ov.name}] has a kind {text!r} the tester does not know") from None
        # Tables and the image's data are globals' own; thread fields are
        # dwords.
        if k.base in ("table", "image", "stdio-world", "onexit", "cfltcvt-table", "vtable") and \
                not isinstance(where, int):
            raise ValueError(f"{path}: [{ov.name}] has the kind {text!r}, which only a global can have")
        if isinstance(where, tuple):
            if k.base not in THREAD_KINDS:
                raise ValueError(f"{path}: [{ov.name}] has the kind {text!r}, which a thread field cannot have")
            if not 0 <= where[1] <= PTD_SIZE - 4 or where[1] % 4:
                raise ValueError(f"{path}: [{ov.name}] sets thread field {where[1]:#x}, not a dword of the block")
        parsed.append((where, k))
    bases = [k.base for _, k in parsed]
    counts = bases.count("elements") + bases.count("last-element")
    if "array" in bases and (bases.count("element-size") != 1 or counts > 1):
        raise ValueError(f"{path}: [{ov.name}] has an array, which needs one element-size argument and at most "
                         "one elements or last-element")
    if bases.count("array") > 1 or "array" not in bases and {"elements", "last-element"} & set(bases):
        raise ValueError(f"{path}: [{ov.name}] has elements of an array, but not one array")
    if bases.count("function-table-end") > bases.count("function-table") or bases.count("function-table") > 1:
        raise ValueError(f"{path}: [{ov.name}] has a function-table-end without its function-table, or two tables")
    if "element" in bases and bases.count("element-size") != 1:
        raise ValueError(f"{path}: [{ov.name}] has elements, which need one element-size argument")
    if sum(where in X87_ARGS for where, _ in parsed) != len({where for where, _ in parsed if where in X87_ARGS}):
        raise ValueError(f"{path}: [{ov.name}] has an x87 argument twice")
    maps = bases.count("map") + bases.count("map-world") + bases.count("map-tiles")
    if maps > 1 or set(bases) & set(MAP_KINDS) and not maps:
        raise ValueError(f"{path}: [{ov.name}] has coordinates or maps, which need one map")
    moves = [bases.count(b) for b in MOVE_KINDS]
    if any(moves) and moves != [1, 1, 1]:
        raise ValueError(f"{path}: [{ov.name}] has a copy's {', '.join(b for b in MOVE_KINDS if b in bases)}, "
                         f"which needs one each of {', '.join(MOVE_KINDS)}")
    cats = [bases.count(b) for b in CAT_KINDS]
    if any(cats) and (cats[0] + cats[1] != 1 or cats[2] != 1 or cats[3] > 1):
        raise ValueError(f"{path}: [{ov.name}] has a string copy's {', '.join(b for b in CAT_KINDS if b in bases)}"
                         ", which needs one copy-dest or cat-dest, one cat-source and at most one cat-count")
    if any(k.base in MOVE_KINDS + CAT_KINDS and where is not None for where, k in parsed):
        raise ValueError(f"{path}: [{ov.name}] has a copy's argument elsewhere than on the stack")
    arenas = bases.count("arena") + bases.count("arena-or-null")
    if arenas > 1 or "arena-size" in bases and not arenas:
        raise ValueError(f"{path}: [{ov.name}] has arena sizes or arenas, which need one arena")
    if any(k.base in ARENA_KINDS and where is not None and where != "ecx" for where, k in parsed):
        raise ValueError(f"{path}: [{ov.name}] has an arena or its size elsewhere than in an argument")
    if bases.count("dataio") > 1 or "dataio-record" in bases and "dataio" not in bases:
        raise ValueError(f"{path}: [{ov.name}] has DataIO records or objects, which need one DataIO object")
    if any(k.base in DATAIO_KINDS and where is not None and where != "ecx" for where, k in parsed):
        raise ValueError(f"{path}: [{ov.name}] has a DataIO object or record elsewhere than in an argument")
    if bases.count("player") > 1 or {"player-buffer", "player-records"} & set(bases) and "player" not in bases:
        raise ValueError(f"{path}: [{ov.name}] has a player's buffer or records, which need one player")
    if any((k.base == "player-count") != isinstance(where, int) and k.base in ("player-count", "player")
           for where, k in parsed):
        raise ValueError(f"{path}: [{ov.name}] has a player in a global or a player-count in an argument")
    if bases.count("tile-io") > 1 or "tile-records" in bases and "tile-io" not in bases:
        raise ValueError(f"{path}: [{ov.name}] has tile records or tiles, which need one tile-io")
    if any(k.base in TILE_KINDS and isinstance(where, int) for where, k in parsed):
        raise ValueError(f"{path}: [{ov.name}] has a tile or its records in a global")
    if bases.count("unit") > 1 or "unit-record" in bases and "unit" not in bases:
        raise ValueError(f"{path}: [{ov.name}] has unit records or units, which need one unit")
    if any(k.base in UNIT_KINDS and isinstance(where, int) for where, k in parsed):
        raise ValueError(f"{path}: [{ov.name}] has a unit or its records in a global")
    if bases.count("city") > 1 or "city-records" in bases and "city" not in bases:
        raise ValueError(f"{path}: [{ov.name}] has city records or cities, which need one city")
    if any(k.base in CITY_KINDS and isinstance(where, int) for where, k in parsed):
        raise ValueError(f"{path}: [{ov.name}] has a city or its records in a global")
    return parsed


# The end of the data region's fixed slots, below which nothing is placed:
# the tester's (DATA + 0 to 0xff), and DATA + 0x140 to 0x17f, the units' and
# combat's (unit_move.TRANSPORT, 0x140; others from 0x144).


class Layout:
    """Disjoint placements in the data region, and with `wide` (a test of
    WIDE_KINDS, Test.big) in the first WIDE_ROOM bytes of the BIG region
    once the data region is full, and in the next WIDE_ROOM bytes for an
    object that the first have no room left for."""

    def __init__(self, rng: random.Random, compact: bool = False, wide: bool = False):
        self.rng = rng
        # The fixed slots (harness.FIXED_SLOTS_END), which no placement takes,
        # wherever it looks for room (free() keeps 4 bytes from each).
        self.used: list[tuple[int, int]] = [(DATA, DATA + FIXED_SLOTS_END - 4)]
        # Placed one after another (first fit) rather than at random: the
        # stdio world's states fill most of the region.
        self.compact = compact
        self.wide = wide
        # The end of the BIG region's room for a wide test, which strided
        # records (unit_queries.place_strided) also take once the data
        # region has none.
        self.wide_end = BIG + WIDE_ROOM if wide else None

    def first_fit(self, base: int, end: int, size: int, align: int) -> int | None:
        lo = base + (FIXED_SLOTS_END if base == DATA else 0x100) | align
        for a, b in sorted(u for u in self.used if base <= u[0] < end):
            if self.free(lo, lo + size):
                break
            lo = b + 4 + 3 & ~3 | align
        return lo if self.free(lo, lo + size) and lo + size <= end - 0x100 else None

    def free(self, lo: int, hi: int) -> bool:
        return all(hi + 4 <= a or b + 4 <= lo for a, b in self.used)

    def place(self, size: int, align: int, end: int | None = None) -> int:
        """Start of `size` bytes ending at `end` if that is free, else starting
        at `align` (mod 4)."""
        lo = end - size if end is not None else None
        if lo is None or not self.free(lo, lo + size):
            for _ in range(0 if self.compact or size > DATA_SIZE - 0x200 else 1000):
                lo = DATA + self.rng.randrange(FIXED_SLOTS_END, DATA_SIZE - 0x100 - size) & ~3 | align
                if self.free(lo, lo + size):
                    break
            else:
                lo = self.first_fit(DATA, DATA_END, size, align)
                if lo is None and self.wide:
                    lo = self.first_fit(BIG, BIG + WIDE_ROOM, size, align)
                # An object too large for the room that strided records left
                # (the main screen beside a command world) takes the next.
                if lo is None and self.wide:
                    lo = self.first_fit(BIG + WIDE_ROOM, BIG + 2 * WIDE_ROOM, size, align)
                if lo is None:
                    raise NoRoom(f"no room in the data region for {size:#x} bytes: "
                                       + ", ".join(f"{a:#x}+{b - a:#x}" for a, b in sorted(self.used)))
        self.used.append((lo, lo + size))
        return lo


def text(rng: random.Random, n: int) -> bytearray:
    out = bytearray()
    for _ in range(n):
        r = rng.random()
        out.append(rng.choice(b"abcdeABCDE_") if r < 0.5 else rng.randrange(0x80, 0x100) if r < 0.75 else
                   rng.randrange(1, 0x100))
    return out


DIGITS = b"0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ"


def number_text(rng: random.Random, edge: int | None) -> bytearray:
    """A number kind's string: NUMBER_EDGES[edge], or random white space
    (now and then 0xA0, which the C locale's isspace is false for), a sign,
    a prefix, digits of a random base, mostly decimal, and random bytes;
    or now and then one of NUMBER_EDGES, with random bases."""
    if edge is None and rng.random() < 0.4:
        edge = rng.randrange(len(NUMBER_EDGES))
    if edge is not None:
        return bytearray(NUMBER_EDGES[edge])
    out = bytearray(rng.choice(b" \t\n\v\f\r\xa0") for _ in range(rng.choice((0, 0, 0, 1, 3))))
    out += rng.choice((b"", b"", b"-", b"+"))
    out += rng.choice((b"", b"", b"0", b"0x", b"0X"))
    base = rng.choice((10, 10, 16, 8, 2, 36))
    alphabet = DIGITS[:base] + DIGITS[36:26 + base] if base > 10 else DIGITS[:base]
    r = rng.random()
    n = rng.randrange(1, 8) if r < 0.4 else rng.randrange(8, 24) if r < 0.9 else rng.randrange(24, 64)
    out += bytes(rng.choice(alphabet) for _ in range(n))
    return out + text(rng, rng.choice((0, 0, 1, 4)))


def substring(rng: random.Random, s: bytes, edge: int | None) -> bytearray:
    """A needle for strstr in `s`, by edge case: empty, a character of it or
    one it lacks (which strchr finds), two of its characters, more of them,
    such a run with its last or a middle byte changed (a near miss), or all
    of it and more; random ones are any of those or random text."""
    e = edge if edge is not None else rng.randrange(9)
    i = rng.randrange(len(s)) if s else 0
    run = bytearray(s[i:i + [0, 1, 1, 2, rng.randrange(3, 9)][min(e, 4)]] if e != 2 else b"")
    if e == 2:
        run = bytearray([next((x for x in rng.sample(range(1, 256), 255) if x not in s), 1)])
    elif e in (5, 6) and len(run) >= 2:
        p = len(run) - 1 if e == 5 else rng.randrange(1, len(run))
        run[p] = (run[p] + rng.randrange(1, 255)) % 256 or 1
    elif e == 7:
        run = bytearray(s) + text(rng, rng.randrange(1, 4))
    elif e == 8:
        run = text(rng, rng.randrange(1, 4))
    return run


def length(rng: random.Random) -> int:
    r = rng.random()
    return 0 if r < 0.1 else rng.randrange(1, 9) if r < 0.4 else rng.randrange(9, 65) if r < 0.8 else \
        rng.randrange(65, 300)


def int64(rng: random.Random, divisor: bool) -> int:
    r = rng.random()
    if r < 0.15:
        v = rng.randint(-20, 20)
    elif r < 0.4:
        v = rng.getrandbits(32)  # high dword 0, the helpers' fast path
    elif r < 0.55:
        v = (1 << rng.randrange(64)) - rng.randrange(2)
    else:
        v = rng.getrandbits(64) >> rng.choice((0, 0, 8, 24, 40))
    if rng.random() < 0.5:
        v = -v
    v &= M64
    if divisor and not v:
        v = rng.getrandbits(32) | 1
    return v


def numeric(rng: random.Random, k: Kind) -> int:
    """A random value of a numeric kind."""
    if k.base == "int32":
        return rng.getrandbits(32)
    if k.base == "span":
        return rng.randint(*k.values) & M32
    if k.base == "index":
        return rng.randrange(0x800)
    if k.base == "neighbor-index":
        return rng.randrange(0x800) if rng.random() < 0.9 else rng.getrandbits(31) | 0x80000000
    if k.base == "list-id":
        return rng.randrange(-2, ID_LIST_SLOTS + 2) & M32 if rng.random() < 0.9 else rng.getrandbits(32)
    if k.base == "records":
        return rng.randrange(k.n + 1)
    if k.base == "enum":
        return rng.randrange(k.n)
    if k.base in ("within", "player-id"):
        return rng.randint(*k.values) & M32
    if k.base == "char":
        r = rng.random()
        # A byte of a text, unsigned or sign-extended (CHAR_EDGES).
        return rng.randrange(0x100) if r < 0.8 else rng.randrange(0xFFFFFF80, 1 << 32)
    if k.base == "code-page":
        return rng.choice(CODE_PAGE_EDGES) if rng.random() < 0.85 else rng.getrandbits(16)
    if k.base == "random-state":
        return rng.getrandbits(32)
    if k.base == "limit":
        r = rng.random()
        return rng.randrange(1, 100) if r < 0.4 else rng.randrange(0x10000) if r < 0.75 else \
            rng.choice(LIMIT_EDGES) if r < 0.85 else rng.getrandbits(32)
    if k.base in ("elements", "last-element"):
        return rng.randrange(10) if rng.random() < 0.3 else rng.randrange(10, 160)
    if k.base == "radix":
        return rng.randrange(2, 37) if rng.random() < 0.95 else rng.choice(RADIX_EDGES[1:4])
    if k.base == "element-size":
        return rng.choice((1, 2, 4, 8, 12, 16)) if rng.random() < 0.7 else rng.randrange(1, 0x40)
    if k.base == "stack-size":
        return rng.randrange(0x1FFD) if rng.random() < 0.9 else rng.randrange(0x1FFD, 0x4000)
    if k.base in FILE_NUMERIC:
        return file_numeric(rng, k.base)
    if k.base in formats.NUMERIC:
        return formats.numeric(rng, k.base)
    if k.base in rules.NUMERIC:
        return rules.numeric(rng, k.base)
    if k.base == "double":
        r = rng.random()
        if r < 0.15:
            return rng.choice(DOUBLE_EDGES)
        if r < 0.3:
            # Around the integer limits, whole or with a fraction.
            return dbits(math.ldexp(1.0 + rng.random(), rng.randrange(29, 66)) * rng.choice((1, -1)))
        return rng.getrandbits(64) if r < 0.4 else dbits(rand_double(rng, rng.choice((None, "class", "range"))))
    if k.base == "rounding":
        return rng.randrange(4)
    return int64(rng, k.base == "divisor64")


def file_numeric(rng: random.Random, base: str) -> int:
    """A random value of one of FILE_NUMERIC's kinds."""
    r = rng.random()
    if r < 0.15:
        return rng.choice(FILE_NUMERIC[base])
    if base == "oflag":
        return rng.choice((0, 1, 2, 2, 3)) | sum(b for b in OFLAG_BITS if rng.random() < 0.25)
    if base == "shflag":
        return rng.choice((0x10, 0x20, 0x30, 0x40)) if r < 0.9 else rng.getrandbits(32)
    if base == "pmode":
        return rng.choice((0x80, 0x100, 0x180)) if r < 0.9 else rng.getrandbits(32)
    if base == "seek-origin":
        return rng.randrange(3) if r < 0.9 else rng.getrandbits(32)
    if base == "dos-error":
        return rng.choice(DOS_ERRORS) if r < 0.7 else rng.randrange(300) if r < 0.9 else rng.getrandbits(32)
    if base == "file-mode":
        return rng.choice((0x4000, 0x8000)) if r < 0.9 else rng.getrandbits(32)
    if base == "access-mode":
        return rng.choice((0, 2, 4, 6)) if r < 0.9 else rng.getrandbits(32)
    if base == "io-size":
        return rng.choice((1, 1, 2, 4, 8, 12, 0x10)) if r < 0.8 else rng.randrange(1, 0x300)
    if base == "io-elements":
        return rng.randrange(1, 0x20) if r < 0.6 else rng.randrange(0x20, 0x300) if r < 0.9 else \
            rng.randrange(0xF00, 0x1200)
    if base == "io-count":
        return rng.randrange(0x20) if r < 0.4 else rng.randrange(0x20, 0x2000)
    # file-offset: mostly within or just past the files, also backwards.
    return rng.randrange(-0x100, 0x1C80) & M32 if r < 0.85 else rng.getrandbits(32)


def command_line(rng: random.Random) -> bytes:
    """A command line: the program's name, quoted now and then, and words
    with the blanks, quotes and backslashes the C runtime's parsing treats
    specially, and bytes that may lead double-byte characters."""
    pieces = [b"abc", b"x y", b'"', b'""', b"\\", b'\\"', b'\\\\"', b" ", b"  ", b"\t", b"=",
              bytes([rng.randrange(0x80, 0x100)]), bytes([rng.randrange(0x80, 0x100), rng.randrange(1, 0x100)])]
    out = b'"' + text(rng, rng.randrange(8)) if rng.random() < 0.5 else bytearray()
    for _ in range(rng.randrange(24)):
        out += rng.choice(pieces)
    # Windows gives whole characters: a double-byte code page's line ends in
    # no lone lead byte, which the parsing would take its NUL as the trail of.
    if out and out[-1] >= 0x80:
        out += b"a"
    return bytes(out) + b"\0"


def environment(rng: random.Random) -> bytes:
    """An environment block, empty now and then (text() has no NULs)."""
    out = bytearray()
    for _ in range(0 if rng.random() < 0.15 else rng.randrange(1, 10)):
        name = b"=C:" if rng.random() < 0.2 else text(rng, rng.randrange(1, 8)).replace(b"=", b"a")
        out += name + b"=" + text(rng, rng.randrange(24)) + b"\0"
    return bytes(out) + b"\0"


def code_pages(rng: random.Random, edge: int | None) -> tuple[int, int]:
    """The ANSI and the OEM code page Windows reports (GetACP, GetOEMCP):
    the edge states go through SYSTEM_CODE_PAGES for both."""
    if edge is not None:
        cp = SYSTEM_CODE_PAGES[edge % len(SYSTEM_CODE_PAGES)]
        return cp, cp
    return tuple(rng.choice(SYSTEM_CODE_PAGES) if rng.random() < 0.9 else rng.getrandbits(16) for _ in range(2))


def function_table(rng: random.Random, lay: Layout, st, guests: dict[str, Snippet], n: int) -> int:
    """A table of `n` function pointers (FUNCTIONS, or null now and then)
    and a null after them, in the data region; its address."""
    words = [0 if rng.random() < 0.2 else guests[rng.choice(FUNCTIONS)[0]].entry for _ in range(n)] + [0]
    a = lay.place(4 * len(words), 0)
    st.write(a, b"".join(w.to_bytes(4, "little") for w in words))
    return a


def startup_info(rng: random.Random, lay: Layout, st, edge: int | None) -> int:
    """A STARTUPINFO as Windows fills it, and as a parent C runtime leaves
    it for its child (lpReserved2) half the time: a number of handles, a byte
    of osfile flags for each (mostly open ones) and the handles (some -1),
    at and beyond _NHANDLE_ now and then. The edge states go through
    STARTUP_HANDLES."""
    # As Windows fills it: its size, the desktop's and title's texts or
    # none, the window's place and size and the console's fields unused (0),
    # its flags (STARTF_USESHOWWINDOW or none) and the window's show command
    # (SW_SHOWNORMAL, SW_SHOWMINIMIZED, SW_SHOWMAXIMIZED, SW_SHOWMINNOACTIVE).
    info = Sparse(0x44)
    info[0:0x44] = bytes(0x44)
    info[0:4] = (0x44).to_bytes(4, "little")
    for off, text in ((8, b"WinSta0\\Default\0"), (0xC, b"Civ3Conquests\0")):
        if rng.random() < 0.8:
            t = lay.place(len(text), 0)
            st.write(t, text)
            info[off:off + 4] = t.to_bytes(4, "little")
    info[0x2C:0x30] = rng.choice((0, 1)).to_bytes(4, "little")
    info[0x30:0x32] = rng.choice((1, 1, 2, 3, 7)).to_bytes(2, "little")
    reserved = 0
    n = STARTUP_HANDLES[edge] if edge is not None else \
        (rng.randrange(0x7F0, 0xa00) if rng.random() < 0.1 else rng.randrange(0x60)) if rng.random() < 0.5 else None
    if n is not None:
        # A count below 0 has no handles.
        shown = n if n < 1 << 31 else 0
        flags = bytes(rng.choice((0x01, 0x09, 0x41, 0x81, 0x00, rng.randrange(256))) for _ in range(shown))
        handles = b"".join((M32 if rng.random() < 0.2 else rng.getrandbits(32)).to_bytes(4, "little")
                           for _ in range(shown))
        reserved = lay.place(4 + 5 * shown + 0x100, 0)
        st.write(reserved, n.to_bytes(4, "little") + flags + handles)
    info[0x32:0x34] = (rng.randrange(1, 0x10000) if reserved else rng.choice((0, rng.randrange(0x10000)))).to_bytes(
        2, "little")
    # Windows passes no block but a parent's (lpReserved2 null).
    info[0x34:0x38] = reserved.to_bytes(4, "little")
    a = lay.place(len(info), 0)
    st.write(a, info)
    return a


def rand_hit(rng: random.Random, n: int) -> int:
    """A state of rand (the thread's holdrand) whose next number is a
    multiple of n in half the states, else any: a draw of one in n that
    the code under test makes first then comes in half of them, rather than
    in one in n (any state is one that rand reaches)."""
    if rng.random() < 0.5:
        return rng.getrandbits(32)
    # rand: holdrand = holdrand * 214013 + 2531011, its number bits 16 to 30.
    after = rng.getrandbits(1) << 31 | n * rng.randrange((0x7FFF // n) + 1) << 16 | rng.getrandbits(16)
    return (after - 2531011) * pow(214013, -1, 1 << 32) & M32


def dword(rng: random.Random, st, lay: Layout, k: Kind, guests: dict[str, Snippet], null: bool,
          list_name: str | None = None) -> int:
    """A value of one of DWORD_KINDS, 0 if it can be null and `null`; of
    id-slots, the slots of the list by id named `list_name` (a global)."""
    if k.edges() is not None:
        return numeric(rng, k)
    if k.base == "one-of":
        return one_of(rng, k, None)
    if k.base == "rand-hit":
        return rand_hit(rng, k.n)
    if k.base in ("pointer-or-null", "callback-or-null") and null:
        return 0
    if k.base == "pioinfo-start":
        # The handle table's first block as the start-up's _ioinit leaves
        # it: the parent's handles (the standard three among them: a handle,
        # or none, -1, where the parent gave none) open as devices or files,
        # the rest closed (-1, no flags).
        block = Sparse(files.IOINFO_SIZE * files.IOINFO_BLOCK)
        for i in range(files.IOINFO_BLOCK):
            e = i * files.IOINFO_SIZE
            if i < 3 and rng.random() < 0.85:
                handle, flags = rng.choice((files.HANDLE_BASE + i, rng.randrange(1, 0x400) * 4)), \
                    files.FOPEN | rng.choice((files.FDEV, files.FDEV, 0, files.FPIPE))
            else:
                handle, flags = M32 if i < 3 or rng.random() < 0.9 else 0, 0
            block[e:e + 4] = handle.to_bytes(4, "little")
            block[e + files.IOINFO_OSFILE] = flags
            block[e + files.IOINFO_PIPECH] = 10
            block[e + files.IOINFO_PIPECH + 1:e + files.IOINFO_LOCKINIT + 4] = bytes(files.IOINFO_LOCKINIT + 3
                                                                                     - files.IOINFO_PIPECH)
        a = lay.place(len(block), 0)
        st.write(a, block)
        return a
    if k.base == "count-out":
        # The count of the characters a format wrote or read so far, which
        # its caller keeps (_output's and _input's locals): from 0 up, or -1
        # once a write failed.
        a = lay.place(4, 0)
        st.write(a, (rng.choice((0, 0, 1, 5, 40, 0x1FF)) if rng.random() < 0.9 else M32).to_bytes(4, "little"))
        return a
    if k.base in ("pointer", "pointer-or-null"):
        # Random bytes, with dwords of 0 and -1 now and then, which the C
        # runtime takes for none (a handle).
        data = Sparse(k.n or BLOCK_SIZE)
        for o in range(0, len(data) - 3, 4):
            r = rng.random()
            if r < 0.25:
                data[o:o + 4] = (0 if r < 0.125 else M32).to_bytes(4, "little")
        a = lay.place(len(data), 0)
        st.write(a, data)
        return a
    if k.base in ("command-line", "environment"):
        data = command_line(rng) if k.base == "command-line" else environment(rng)
        a = lay.place(len(data), rng.randrange(4))
        st.write(a, data)
        return a
    if k.base in ("callback", "callback-or-null"):
        return guests[k.guests[0][0]].entry
    if k.base == "tile":
        # A tile with its vtable's guests, if any, and random words in the
        # vtable's other slots.
        data = objects.method_tile(rng)
        table = vtable_words(rng, k, guests) if k.guests else [rng.getrandbits(32)]
        vtable = lay.place(4 * len(table), 0)
        st.write(vtable, b"".join(w.to_bytes(4, "little") for w in table))
        objects.TILE.set(data, "vtable", vtable)
        a = lay.place(objects.TILE.size, 0)
        st.write(a, data)
        return a
    if k.base == "id-slots":
        # The slots of a list by id: objects at their list-item base, an
        # empty one now and then. The objects are in one block, with one
        # vtable, which leaves the data region room for a map's tiles.
        vtable = 0
        if k.guests:
            table = vtable_words(rng, k, guests)
            vtable = lay.place(4 * len(table), 0)
            st.write(vtable, b"".join(w.to_bytes(4, "little") for w in table))
        # The list's objects keep what every list's do (invariants.id_list):
        # an object's id is its slot, and a city's or a unit's owner is a
        # player; each object is at least as large as those fields.
        owner = ID_LIST_OWNERS.get(list_name)
        size = max(k.n, ID_LIST_ITEM + 8, sum(owner) if owner else 0)
        block = lay.place(size * ID_SLOTS, 0)
        words = []
        for i in range(ID_SLOTS):
            # The fields the code reads; the others are the fill, which the
            # fill check finds read.
            data = Sparse(size)
            if vtable:
                data[0:4] = vtable.to_bytes(4, "little")
            data[ID_LIST_ITEM + 4:ID_LIST_ITEM + 8] = i.to_bytes(4, "little")
            if owner:
                data[owner[0]:owner[0] + owner[1]] = rng.randrange(32).to_bytes(owner[1], "little")
            st.write(block + size * i, data)
            # Each object a placement of its own in the block, for the range
            # check, which reads no field past it (ranges.check).
            lay.used.append((block + size * i, block + size * (i + 1)))
            # A free slot links to the next free one, -1 at the last
            # (id_list.h), a slot in use has -1 there.
            item = 0 if rng.random() < 0.2 else block + size * i + ID_LIST_ITEM
            words += [M32 if item else rng.choice((M32, rng.randrange(ID_SLOTS))), item]
        a = lay.place(4 * len(words), 0)
        st.write(a, b"".join(w.to_bytes(4, "little") for w in words))
        return a
    # An object. The vtable's other slots hold random words, so that a call
    # through another slot fails.
    words = vtable_words(rng, k, guests)
    vtable = lay.place(4 * len(words), 0)
    st.write(vtable, b"".join(w.to_bytes(4, "little") for w in words))
    data = objects.random_object(rng, objects.Struct("object", k.n, {})) if k.n else Sparse(0x20)
    data[0:4] = vtable.to_bytes(4, "little")
    obj = lay.place(len(data), 0)
    st.write(obj, data)
    return obj


def vtable_words(rng: random.Random, k: Kind, guests: dict[str, Snippet]) -> list[int]:
    """A vtable as far as its last guest, with the guests of `k` at their
    offsets and random words elsewhere (one, for none); a guest without an
    offset is another vtable's."""
    at = [(g, o) for g, o in k.guests if o is not None]
    words = [rng.getrandbits(32) for _ in range((max((o for _, o in at), default=0) + 4) // 4)]
    for g, o in at:
        words[o // 4] = guests[g].entry
    return words


def string_copy_overruns(d: bytes, s: bytes, off: int, cat: bool, count: int | None) -> bool:
    """Whether a string copy (overlap_args) of source `s` at `off` from
    where it writes reads a byte it wrote, with `d` the destination's string
    before it (strcat's and strncat's), as overlap_args lays them out and
    with strncat's `count`: where it writes is the first NUL from the
    destination's start, which the source can move down."""
    mem = {i - len(d): c for i, c in enumerate(d)}
    mem.update({off + i: c for i, c in enumerate(s + b"\0")})
    if cat:
        mem[0] = 0
    w = -len(d) if cat else 0
    while cat and mem.get(w, 0):
        w += 1
    written = set()
    for i in range(len(s) + 1 if count is None else min(len(s) + 1, count + 1)):
        if count is not None and i == count:
            break
        if off + i in written:
            return True
        c = mem[off + i]
        mem[w + i] = c
        written.add(w + i)
        if not c:
            break
    return False


def overlap_args(rng: random.Random, lay: Layout, st, bases: list[str], edge: int | None) -> dict[int, int]:
    """The arguments of a copy whose source and destination can overlap, by
    their index in `bases`: memcpy's and memmove's (MOVE_KINDS), or a string
    copy's (CAT_KINDS), whose destination is where it writes (copy-dest) or
    a string it appends to (cat-dest). The source starts at an offset from
    where the copy writes, in the edge states each of OVERLAP_OFFSETS (None:
    apart) with the source at each alignment and each count of
    MOVE_COUNT_EDGES or length of CAT_LENGTH_EDGES, and with each of
    CAT_COUNT_EDGES counts around that length; in half of the random states
    it overlaps. A string copy's source written over the destination's
    string ends that string earlier. A string copy that would write over
    its source before it read it (where it writes above its source and
    within it) reads what it wrote until it faults past the data region:
    the game's copies that overlap move a string down (a shift to its
    left), so such a state's source is apart (string_copy_overruns)."""
    at = {b: j for j, b in enumerate(bases) if b in MOVE_KINDS or b in CAT_KINDS}
    if edge is not None:
        off = OVERLAP_OFFSETS[edge % len(OVERLAP_OFFSETS)]
        align = edge // len(OVERLAP_OFFSETS) % 4
        rest = edge // (4 * len(OVERLAP_OFFSETS))
    else:
        off, align, rest = None, rng.randrange(4), 0
    slack = rng.randrange(9)
    # Now and then a source that ends at the data region's last bytes.
    end = DATA_END - rng.randrange(4) if edge is None and rng.random() < 0.2 else None
    if "move-dest" in at:
        n = MOVE_COUNT_EDGES[rest % len(MOVE_COUNT_EDGES)] if edge is not None else length(rng)
        if edge is None and rng.random() < 0.5:
            off = rng.randint(-n - 4, n + 4)
        # What they hold is the driver's fill.
        if off is None:
            dst = lay.place(n + slack + 1, rng.randrange(4))
            src = lay.place(n + 1, align, end=end)
        else:
            span = n + abs(off) + 1
            base = lay.place(span, (align - max(-off, 0)) % 4, end=end)
            src, dst = base + max(-off, 0), base + max(off, 0)
        return {at["move-dest"]: dst, at["move-source"]: src, at["move-count"]: n}
    cat = "cat-dest" in at
    n = CAT_LENGTH_EDGES[rest % len(CAT_LENGTH_EDGES)] if edge is not None else length(rng)
    s = bytes(text(rng, n))
    d = bytes(text(rng, rng.randrange(13))) if cat else b""
    if edge is None and rng.random() < 0.5:
        off = rng.randint(-n - len(d) - 4, n + 4)
    e = rest // len(CAT_LENGTH_EDGES) % CAT_COUNT_EDGES if edge is not None else rng.randrange(CAT_COUNT_EDGES)
    count = [0, 1, max(n - 1, 0), n, n + 1, n + rng.randrange(2, 17), rng.randrange(2 * n + 9), M32][e]
    if off is not None and string_copy_overruns(d, s, off, cat, count if "cat-count" in at else None):
        off = None
    # Places from where the copy writes: the destination's, and the source's
    # unless it is apart.
    to = -len(d)
    lo, hi = min(to, off if off is not None else 0), max(n + 1, (off or 0) + n + 1) + slack
    base = lay.place(hi - lo, (align - (off - lo)) % 4 if off is not None else rng.randrange(4),
                     end=end if off is not None else None)
    data = Sparse(hi - lo)
    data[to - lo:-lo] = d
    if off is None:
        src = lay.place(n + 1, align, end=end)
        st.write(src, s + b"\0")
    else:
        src = base + off - lo
        data[off - lo:off - lo + n + 1] = s + b"\0"
    if cat:
        data[-lo] = 0
    st.write(base, data)
    out = {at["cat-dest" if cat else "copy-dest"]: base + to - lo, at["cat-source"]: src}
    if "cat-count" in at:
        out[at["cat-count"]] = count
    return out


# The globals whose overrides.toml values are of games that the real games'
# sessions (single-player games of today's saves) do not play: older saves'
# and scenarios' formats, which the readers take (docs/re/saves.md,
# docs/re/bic.md), and network games' states and queues
# (docs/re/multiplayer.md): an edge case the game reaches.
REACHED_INPUTS = {
    "g:multiplayer_state": "a network game's state (docs/re/multiplayer.md)",
    "g:mp_object+0x3a268": "a network game's queue of messages (docs/re/multiplayer.md)",
    "g:mp_object+0x6a268": "a network game's queue of moves (docs/re/multiplayer.md)",
    "g:language": "a localized install's language (the cities' \"New\" in its tongue, unit_move.py's NEW_LABELS)",
    "g:game+0x28": "the debug mode's bits (game.h's debug_bits; city_founding.cpp, combat_units.cpp)",
    "g:save_major": "an older save's format, which the load reads (docs/re/saves.md)",
    "g:save_minor": "an older save's format, which the load reads (docs/re/saves.md)",
    "g:scenario_old_format": "a scenario of an older format (PTW's, the original's), which the BIC reader takes "
                             "(docs/re/bic.md)",
}


# The kinds of which some values are of games that the real games'
# sessions do not play, an edge case the game reaches, by which values and
# why: a stealth attack's target, which the attack passes the battle; a
# city that the barbarians (player 0) capture; a network game's city id,
# the host's, that a founding passes.
REACHED_KINDS = {
    "battle-rival": (lambda v: v != 0, "a stealth attack's target (civ3/game/unit_move.cpp, "
                                       "unit_choose_stealth_target)"),
    "capture-player": (lambda v: v == 0, "a city that the barbarians capture (player 0)"),
    "found-name": (lambda v: v == 0, "a city made without a name, which the game names (civ3/game/player_end.cpp, "
                                     "civ3/game/unit_finds.cpp: create_city's null name)"),
    "found-id": (lambda v: v != M32, "a network game's city id, the host's (civ3/game/city_founding.cpp, "
                                     "found_city)"),
}


# One function's arguments of which some values are of games that the
# real games' sessions do not play, by the function and the input: which
# values, and the caller that passes them.
REACHED_ARGS = {
    ("airfield_remove", "s0"): (lambda v: v & 0xFF == 0, "a player's elimination removes its airfields with 0 "
                                                         "(player_check_elimination, Steam 0x00574fec)"),
}


def make_args(args: list[tuple[str | int | tuple | None, Kind]], thread: bool = False, recorded: bool = False,
              guests: dict[str, Snippet] | None = None, process: frozenset[str] = frozenset(),
              places: dict[str, int] | None = None, heap_size: int = HEAP_SIZE, then=None,
              pushed: tuple[tuple[int, Snippet], ...] = (), wide: bool = False, failures: bool = True,
              release: str | None = None, name: str = "", inputs: list[str | None] = ()):
    """The indexed state constraint that sets up the arguments, globals and
    thread fields `args` (parse_args), with `thread` the stubs' thread, with
    `recorded` the call log and the queue of results, and the parts of the
    process that `process` names: "environment" (ENV_A, ENV_W), "startup"
    (STARTUP), "command-line" (CMDLINE) and "files" (the file system and the
    stdio world, files.make_world, which writes the named globals of the
    handle table and the streams at their `places`). `guests` are the
    snippets of the guest functions the kinds name, whose entries are known
    when the states are made (after assembly). The stubs' heap has
    `heap_size` bytes. `then(rng, layout, state, index, world)` sets up the
    rest of the state (a call sequence's operations). `pushed` are the game
    entries that the code passes for others to call, with their copies, for
    the array iterators' stubs (POINTED_TABLE). With DIFFTEST_RANGES on,
    each state's values are checked against the real games' of the
    hand-written function `name`, whose record names its args `inputs`
    (ranges.check)."""
    # Every combination of the numeric kinds' edge values, up to 128 of them
    # (any one kind's all), or with the x87 state's control word up to as
    # many as the edge states of a map.
    enumerated, most = 1, 128
    for _, k in args:
        if k.edge_count():
            enumerated *= k.edge_count()
            most = max(most, k.edge_count())
    if any(where in X87_ARGS for where, _ in args):
        most = max(most, min(enumerated, MAP_STATES_MAX))
    if any(k.base in COMBINED_KINDS for _, k in args):
        most = max(most, MAP_STATES_MAX)
    enumerated = max([min(enumerated, most)] + [EDGES[k.base] * 2 for _, k in args if k.base in EDGES])
    if thread:
        enumerated = max(enumerated, THREAD_STATES)
    if recorded:
        enumerated = max(enumerated, len(RESULT_EDGES))
    bases = [k.base for _, k in args]
    if "element" in bases and not {"elements", "last-element"} & set(bases):
        enumerated = max(enumerated, len(ELEMENTS_EDGES) * len(ELEMENT_SIZE_EDGES),
                         EDGES["element"] ** bases.count("element"))
    if any(k.base == "callback-or-null" for _, k in args):
        enumerated = max(enumerated, 2 * len(RESULT_EDGES))
    if "startup" in process:
        enumerated = max(enumerated, len(STARTUP_HANDLES) * len(STARTUP_ALLOCS))
    if "move-dest" in bases:
        enumerated = max(enumerated, len(OVERLAP_OFFSETS) * 4 * len(MOVE_COUNT_EDGES))
    if "cat-source" in bases:
        enumerated = max(enumerated, len(OVERLAP_OFFSETS) * 4 * len(CAT_LENGTH_EDGES)
                         * (CAT_COUNT_EDGES if "cat-count" in bases else 1))

    check_ranges = bool(name) and value_ranges.mode() != "off"
    negative = {k.base for where, (_, k) in zip(inputs, args)
                if where and any(v < 0 for v in value_ranges.recorded_outside(release, name, where, ()))}

    def f(rng: random.Random, st, index: int):
        edge = index < enumerated
        # The state's own writes, after the image's globals.
        own = len(st.writes)
        lay = Layout(rng, compact="files" in process, wide=wide)
        # What one kind tells those after it, and the release, whose
        # layouts a few kinds follow.
        # And the kinds of the inputs that real games pass negative values
        # (-1 for none) to this function (ranges.recorded_outside).
        ctx: dict[str, object] = {"release": release, "negative-kinds": negative}
        # No script's lines for the text reader's stub, unless a kind sets
        # them.
        st.write(TEXT_LINES, bytes(4))
        st.write(UNITS_COUNTED, bytes(4))
        # Nor the text buffer's mark (ui.TEXT_BUFFER_MARK), unless a kind
        # sets it: its stub reads it.
        st.write(ui.TEXT_BUFFER_MARK, bytes(4))
        # The heap first, while the region has room for it in one piece,
        # and a parent's handles, which can take a fifth of the region.
        heap = lay.place(heap_size, 0) if thread else 0
        # A heap larger than the suite's takes the room of the world's large
        # files (the DCL's work buffers), but in a wide test, whose files
        # have room of their own.
        world = files.make_world(rng, lay, st, places, large=wide or heap_size <= HEAP_SIZE, roomy=wide) \
            if "files" in process else None
        if thread and not world:
            st.write(files.FS_PTR, bytes(4))
        # The edge states go through each number of a parent's handles with
        # each number of allocations left.
        startup_edge = index % len(STARTUP_HANDLES) if index < len(STARTUP_HANDLES) * len(STARTUP_ALLOCS) else None
        if "startup" in process:
            st.write(STARTUP, startup_info(rng, lay, st, startup_edge).to_bytes(4, "little"))
        vals: list[int | list[int] | None] = [None] * len(args)
        strings: list[bytes] = []
        # The first string's argument, and whether it ends at the region's end.
        first_slot: tuple[int, bool] | None = None
        # Strings first: the other kinds depend on them.
        for j, (_, k) in enumerate(args):
            if k.base not in STRINGS:
                continue
            e = index % EDGES[k.base]
            if k.base == "string-or-null" and (e == 1 if edge else rng.random() < 0.125):
                vals[j] = 0
                continue
            if k.base == "substring" and strings:
                s = substring(rng, strings[0], e % 8 if edge else None)
                a = lay.place(len(s) + 1, (e // 8) % 4 if edge else rng.randrange(4))
            elif k.base not in ("similar-string", "substring") or not strings:
                s = number_text(rng, e if edge else None) if k.base == "number" else text(rng, length(rng))
                # Bytes to align the end with, which end a number in any base.
                pad = b".;:" if k.base == "number" else b"xyz"
                # Each number ends at the region's end in one edge state.
                at_end = (index // EDGES[k.base] % 2 if k.base == "number" else e >= 16) if edge else \
                    rng.random() < 0.2
                start_al = e % 4 if edge else rng.randrange(4)
                if at_end:
                    # The terminator in the last dword of the region, at every alignment.
                    nul = DATA_END - 1 - (3 - (e // 4) % 4 if edge else rng.randrange(4))
                    while (nul - len(s)) % 4 != start_al:
                        s.append(rng.choice(pad))
                    a = lay.place(len(s) + 1, start_al, end=nul + 1)
                else:
                    if edge:
                        while (start_al + len(s)) % 4 != (e // 4) % 4:
                            s.append(rng.choice(pad))
                    a = lay.place(len(s) + 1, start_al)
            else:
                base = strings[0]
                rel = e % 4 if edge else rng.randrange(4)
                s = bytearray(base)
                if rel == 1 and s:
                    del s[rng.randrange(len(s)):]
                elif rel == 2:
                    s += text(rng, rng.randrange(1, 9))
                elif rel == 3 and s:
                    p = rng.randrange(len(s))
                    # Across 0x80 now and then, as the bytes compare as
                    # unsigned, or another case, which _strnicmp ignores for
                    # letters only, or a letter to a byte between the cases'
                    # letters, which the letter is on one side of when
                    # folded to lower case and on the other when folded to
                    # upper case. The edge states make each change in turn.
                    change = index // EDGES[k.base] % 4 if edge else rng.choices(range(4), (3, 3, 3, 1))[0]
                    if change == 2:
                        p = rng.choice([q for q, x in enumerate(s) if chr(x).isalpha() and x < 0x80] or [p])
                    s[p] = [s[p] ^ 0x80, s[p] ^ 0x20, rng.randrange(0x5B, 0x61),
                            (s[p] + rng.randrange(1, 255)) % 256][change] or 1
                a = lay.place(len(s) + 1, (e // 4) % 4 if edge else rng.randrange(4))
            st.write(a, bytes(s) + b"\0")
            if not strings:
                first_slot = (j, a + len(s) + 1 > DATA_END - 4)
            strings.append(bytes(s))
            vals[j] = a
        first = strings[0] if strings else b""
        n = len(first)
        digit = index
        picks: dict[int, int | None] = {}  # the edge case of each map kind, or None
        # The bools', one-of's and a world's player's edge cases, from a hash
        # of the index rather than its digits, which the other kinds take from
        # the lowest up, so that they meet each other kind's edge cases
        # wherever they are among the arguments.
        apart = (index * 0x9E3779B1 & M32) >> 4
        # A map's edge cases first: its coordinates' are around its size, and
        # the other kinds' digits come after theirs.
        for j, (_, k) in enumerate(args):
            if k.base in ("map", "map-world"):
                picks[j] = digit % COMBINED_KINDS[k.base] if edge else None
                digit //= COMBINED_KINDS[k.base]
        for j, (_, k) in enumerate(args):
            edges = k.edges()
            if edges is not None:
                if edge:
                    vals[j] = edges[digit % len(edges)]
                    digit //= len(edges)
                else:
                    vals[j] = numeric(rng, k)
            elif k.base in COMBINED_KINDS and j not in picks:
                picks[j] = digit % COMBINED_KINDS[k.base] if edge else None
                digit //= COMBINED_KINDS[k.base]
            elif k.base == "byte":
                e = index % EDGES[k.base] if edge else rng.randrange(4)
                if not first:
                    b = 0 if e == 1 else rng.randrange(256)
                elif e == 0:
                    b = rng.choice(first)
                elif e == 2:
                    b = next((x for x in rng.sample(range(1, 256), 255) if x not in first), 0)
                else:
                    b = 0 if e == 1 else first[0]
                vals[j] = rng.getrandbits(24) << 8 | b
            elif k.base == "bool":
                # Now and then with the high bytes set, which the code
                # ignores, where real games' callers leave them so (the
                # record's values past 1), one they pass with that low byte.
                v = apart & 1 if edge else rng.randrange(2)
                apart >>= 1
                high = [h & M32 for h in value_ranges.recorded_outside(
                    release, name, inputs[j] if j < len(inputs) else None, (0, 1)) if h & 0xFF == v]
                vals[j] = rng.choice(high) if high and rng.random() < 0.25 else v
            elif k.base == "one-of":
                other = value_ranges.recorded_outside(release, name, inputs[j] if j < len(inputs) else None,
                                                      k.values)
                vals[j] = one_of(rng, k, apart % len(k.values) if edge else None, other)
                apart //= len(k.values)
            elif k.base == "world-player":
                vals[j] = lay.place(objects.PLAYER.size, 0)
                st.write(vals[j], objects.player_object(rng, apart % EDGES[k.base] if edge else None))
                invariants.register(st, "player", vals[j])
                apart //= EDGES[k.base]
            elif k.base in WORLD_KINDS:
                # The game's writers' streams are the game's thread's, whose
                # data block (errno's) and allocations the C runtime made
                # at startup or makes unchecked.
                if k.base == "write-stream":
                    ctx["allocations-hold"] = True
                vals[j] = world_value(rng, lay, st, world, k.base, index % WORLD_KINDS[k.base] if edge else None)
            elif k.base == "id-list":
                vals[j] = id_list_object(rng, lay, st, apart % EDGES[k.base] if edge else None)
                apart //= EDGES[k.base]
            elif k.base == "game":
                vals[j] = game_object(rng, lay, st)
            elif k.base == "history":
                vals[j] = history_object(rng, lay, st, apart % EDGES[k.base] if edge else None)
                apart //= EDGES[k.base]
            elif k.base == "trade-net":
                vals[j] = trade_net_object(rng, lay, st)
            elif k.base == "trade-city":
                e = apart % EDGES[k.base] if edge else rng.choices(range(EDGES[k.base]), (6, 1, 1))[0]
                apart //= EDGES[k.base]
                cities_ = ctx.setdefault("trade-city", [])
                vals[j] = 0 if e == 1 else cities_[0] if e == 2 and cities_ else trade_city_object(rng, lay, st)
                cities_.append(vals[j])
            elif k.base in ("count", "cch"):
                # A cch is -1 too, for a string with its terminator.
                e = index % EDGES[k.base] if edge else rng.randrange(EDGES[k.base])
                vals[j] = M32 if e == 8 else max(0, [0, 1, n - 1, n, n + 1, n + rng.randrange(2, 17),
                                                     rng.randrange(2 * n + 9), n + rng.randrange(17, 201)][e])
                if k.reads and first_slot and first_slot[1] and n + 1 < vals[j] != M32:
                    # The buffer the string is in has that many bytes: the
                    # game's code reads no further than its buffer, whose
                    # bytes past the terminator hold what it held before (an
                    # earlier text's).
                    a = lay.place(vals[j], vals[first_slot[0]] % 4)
                    st.write(a, first + b"\0" + bytes(text(rng, vals[j] - len(first) - 1)))
                    vals[first_slot[0]] = a
            elif k.base == "table":
                vals[j] = [dword(rng, st, lay, k.entry, guests, rng.random() < 0.5) for _ in range(k.n)]
            elif k.base == "mbctype":
                vals[j] = mbctype(rng)
            elif k.base == "function-table":
                n = FUNCTION_TABLE_EDGES[index % EDGES[k.base]] if edge else rng.randrange(12)
                vals[j] = function_table(rng, lay, st, guests, n)
                ctx["function-table"] = (vals[j], n)
            elif k.base == "onexit":
                n = ONEXIT_EDGES[index % EDGES[k.base]] if edge else rng.randrange(48)
                begin = function_table(rng, lay, st, guests, n)
                vals[j] = [begin + 4 * n, begin]
            elif k.base in formats.KINDS:
                vals[j] = formats.value(rng, lay, st, k.base, index if edge else None, ctx)
            elif k.base == "cfltcvt-table":
                vals[j] = [guests[f"copy:{n}"].entry for n in CFLTCVT_TABLE]
            elif k.base == "vtable":
                vals[j] = vtable_words(rng, k, guests)
            elif k.base in DWORD_KINDS:
                # The edge states call a callback with each first result,
                # then pass null.
                if k.base == "callback-or-null":
                    null = index // len(RESULT_EDGES) % 2 == 1 if edge else rng.random() < 0.25
                else:
                    null = index % 2 == 1 if edge else rng.random() < 0.25
                vals[j] = dword(rng, st, lay, k, guests, null,
                                next((n for n in ID_LIST_OWNERS if places and places.get(n, -1) + 4 == args[j][0]), None))
        for j, (_, k) in enumerate(args):
            if k.base in rules.KINDS:
                vals[j] = rules.value(rng, lay, st, world, k.base, picks[j], ctx)
        for j, (dest, k) in enumerate(args):
            if k.base not in ("map", "map-world", "map-tiles"):
                continue
            data, width, height, tiles = map_object(rng, lay, st, picks[j]) if k.base == "map" else \
                map_tiles_object(rng, lay, st, picks[j], k, guests) if k.base == "map-tiles" else \
                map_world_object(rng, lay, st, picks[j], guests, places, ctx)
            # A global is the map itself, an argument points to one.
            if isinstance(dest, int):
                vals[j] = data
            else:
                vals[j] = lay.place(len(data), 0)
                st.write(vals[j], data)
            for j2, (_, k2) in enumerate(args):
                if k2.base in ("map-x", "map-y"):
                    vals[j2] = coordinate(rng, width if k2.base == "map-x" else height, picks[j2], k2.n)
                elif k2.base == "tile-index":
                    vals[j2] = tile_index(rng, tiles, picks[j2], k2.n)
        for j, (_, k) in enumerate(args):
            if k.base not in ("arena", "arena-or-null"):
                continue
            free = 0
            if k.base == "arena-or-null" and (picks[j] == len(ARENA_EDGES) if edge else rng.random() < 0.25):
                vals[j] = 0
            else:
                vals[j], free = arena_object(rng, lay, st, picks[j])
            for j2, (_, k2) in enumerate(args):
                if k2.base == "arena-size":
                    vals[j2] = arena_size(rng, free, picks[j2])
        for j, (_, k) in enumerate(args):
            if k.base != "dataio":
                continue
            records = [j2 for j2, (_, k2) in enumerate(args) if k2.base == "dataio-record"]
            vals[j], record = dataio_object(rng, lay, st, picks[j], [picks[j2] for j2 in records])
            for j2, a in zip(records, record):
                vals[j2] = a
        for j, (_, k) in enumerate(args):
            if k.base != "tile-io":
                continue
            records = [j2 for j2, (_, k2) in enumerate(args) if k2.base == "tile-records"]
            vals[j], record = tile_io_object(rng, lay, st, k, guests, picks[j], [picks[j2] for j2 in records])
            for j2, a in zip(records, record):
                vals[j2] = a
        for j, (_, k) in enumerate(args):
            if k.base != "player":
                continue
            # A player's read allocates its arrays unchecked, as the game's
            # code does, which only running out of memory fails.
            ctx["allocations-hold"] = True
            obj, buf, recs, values = players.make(rng, lay, st, guests, picks[j], "player-buffer" in bases,
                                                  "player-records" in bases)
            vals[j] = obj
            named = {a: n for n, a in (places or {}).items()}
            for j2, (dest, k2) in enumerate(args):
                if k2.base in PLAYER_PARTS:
                    vals[j2] = buf if k2.base == "player-buffer" else recs if k2.base == "player-records" else \
                        values.get(named.get(dest), 0)
        for j, (_, k) in enumerate(args):
            if k.base != "unit":
                continue
            records = [j2 for j2, (_, k2) in enumerate(args) if k2.base == "unit-record"]
            # The unit list's slots and last where the test sets them.
            listed = {dest - places["unit_list"]: vals[j2] for j2, (dest, _) in enumerate(args)
                      if places and isinstance(dest, int) and dest - places.get("unit_list", 0) in (4, 0x10)}
            vals[j], record = unit_object(rng, lay, st, k, guests, picks[j], [picks[j2] for j2 in records],
                                          (listed[4], listed[0x10]) if len(listed) == 2 else None)
            invariants.register(st, "unit", vals[j])
            for j2, a in zip(records, record):
                vals[j2] = a
        for j, (_, k) in enumerate(args):
            if k.base != "city":
                continue
            # A city's read grows its citizens' list and its timers by blocks
            # of operator new that it never checks, so no allocation fails.
            ctx["allocations-hold"] = True
            records = [j2 for j2, (_, k2) in enumerate(args) if k2.base == "city-records"]
            vtable = lay.place(4 * len(words := vtable_words(rng, k, guests)), 0)
            st.write(vtable, b"".join(w.to_bytes(4, "little") for w in words))
            vals[j], record = cities.city_object(rng, lay, st, vtable, picks[j], [picks[j2] for j2 in records],
                                                 places)
            invariants.register(st, "city", vals[j])
            for j2, a in zip(records, record):
                vals[j2] = a
        # A query-player first: the others are of its world.
        for j, (_, k) in sorted(enumerate(args), key=lambda a: a[1][1].base != "query-player"):
            if k.base in player_queries.KINDS:
                vals[j] = player_queries.value(rng, lay, st, k.base, picks[j], ctx, places)
        # The path search's net, which makes a unit's world, and what goes
        # with it: its steps after its flags.
        flags, path = None, {}
        for base in ("path-net", "path-search-net", "path-walker", "path-x", "path-y", "path-to-x", "path-to-y",
                     "path-goal-x", "path-goal-y", "path-unit", "path-player", "path-flags", "path-direction",
                     "path-steps"):
            for j, (_, k) in enumerate(args):
                if k.base == base:
                    vals[j] = path[base] = path_search.value(rng, lay, st, base, picks[j], ctx, places, guests, flags)
                    if base == "path-flags":
                        flags = vals[j]
        path_search.finish(rng, st, ctx, path)
        # The kinds that make a unit's world first, which the zone of
        # control's kinds make otherwise (unit_queries.zoc).
        ctx["unit-kinds"] = {k.base for _, k in args}
        for j, (_, k) in sorted(enumerate(args), key=lambda a: a[1][1].base not in unit_queries.FIRST):
            if k.base in unit_queries.KINDS:
                vals[j] = unit_queries.value(rng, lay, st, k.base, picks[j], ctx, places, guests)
        # And of a city's world.
        for j, (_, k) in sorted(enumerate(args), key=lambda a: a[1][1].base not in city_queries.FIRST):
            if k.base in city_queries.KINDS:
                vals[j] = city_queries.value(rng, lay, st, k.base, picks[j], ctx, places, guests)
        # And of a city's turn.
        for j, (_, k) in sorted(enumerate(args), key=lambda a: a[1][1].base not in city_turn.FIRST):
            if k.base in city_turn.KINDS:
                vals[j] = city_turn.value(rng, lay, st, k.base, picks[j], ctx, places, guests)
        # And of a bombarder's.
        for j, (_, k) in sorted(enumerate(args), key=lambda a: a[1][1].base not in bombard.FIRST):
            if k.base in bombard.KINDS:
                vals[j] = bombard.value(rng, lay, st, k.base, picks[j], ctx, places, guests)
        # And of the territory's.
        for j, (_, k) in sorted(enumerate(args), key=lambda a: a[1][1].base not in territory.FIRST):
            if k.base in territory.KINDS:
                vals[j] = territory.value(rng, lay, st, k.base, picks[j], ctx, places, guests)
        # And of the map generation's.
        for j, (_, k) in sorted(enumerate(args), key=lambda a: a[1][1].base not in map_generation.FIRST):
            if k.base in map_generation.KINDS:
                vals[j] = map_generation.value(rng, lay, st, k.base, picks[j], ctx, places, guests)
        # And of what it places.
        for j, (_, k) in sorted(enumerate(args), key=lambda a: a[1][1].base not in map_placement.FIRST):
            if k.base in map_placement.KINDS:
                vals[j] = map_placement.value(rng, lay, st, k.base, picks[j], ctx, places, guests)
        # And of the land terrain's.
        for j, (_, k) in sorted(enumerate(args), key=lambda a: a[1][1].base not in map_terrain.FIRST):
            if k.base in map_terrain.KINDS:
                vals[j] = map_terrain.value(rng, lay, st, k.base, picks[j], ctx, places, guests)
        # And of the lakes' and rivers'.
        for j, (_, k) in sorted(enumerate(args), key=lambda a: a[1][1].base not in map_rivers.FIRST):
            if k.base in map_rivers.KINDS:
                vals[j] = map_rivers.value(rng, lay, st, k.base, picks[j], ctx, places, guests)
        # And of the rules a tile's methods look up.
        for j, (_, k) in enumerate(args):
            if k.base in tile_rules.KINDS:
                vals[j] = tile_rules.value(rng, lay, st, k.base, picks[j], ctx, places, guests)
            if k.base in dates.KINDS:
                vals[j] = dates.value(rng, lay, st, k.base, picks[j], ctx, places, guests)
        # And of the commands'.
        for j, (_, k) in sorted(enumerate(args), key=lambda a: a[1][1].base not in unit_commands.FIRST):
            if k.base in unit_commands.KINDS:
                vals[j] = unit_commands.value(rng, lay, st, k.base, picks[j], ctx, places, guests)
        # And of the moves'.
        for j, (_, k) in sorted(enumerate(args), key=lambda a: a[1][1].base not in unit_move.FIRST):
            if k.base in unit_move.KINDS:
                vals[j] = unit_move.value(rng, lay, st, k.base, picks[j], ctx, places, guests)
        # And of a scenario's map, whose map global's words follow.
        for j, (_, k) in sorted(enumerate(args), key=lambda a: a[1][1].base not in map_scenario.FIRST):
            if k.base in map_scenario.KINDS:
                vals[j] = map_scenario.value(rng, lay, st, k.base, picks[j], ctx, places, guests)
        # Whose map global, written after this, has the vtable of its lookups.
        if "claim" in ctx:
            for j, (dest, k) in enumerate(args):
                if k.base == "map-world" and isinstance(dest, int):
                    vals[j][0:4] = ctx["claim"]["vtable"].to_bytes(4, "little")
        # And the moves' (unit_move.jobs), the records of the workers' jobs
        # and a vtable of the terrain's change's lookup and redraw.
        if "map-words" in ctx:
            for j, (dest, k) in enumerate(args):
                if k.base == "map-world" and isinstance(dest, int):
                    for w, v in ctx["map-words"].items():
                        vals[j][4 * w:4 * w + 4] = (v & M32).to_bytes(4, "little")
        # The scenario first: its version says which counts its files have.
        for j, (_, k) in sorted(enumerate(args), key=lambda a: a[1][1].base != "section-scenario"):
            if k.base in sections.KINDS:
                vals[j] = sections.value(rng, lay, st, world, k.text, picks[j], ctx)
        for j, (_, k) in enumerate(args):
            if k.base in biq.KINDS:
                vals[j] = biq.value(rng, lay, st, k.text, picks[j], world, {g: guests[g].entry for g, _ in k.guests},
                                    ctx)
        # Where the game's files are: the scenario and its folders before the
        # names, whose candidates the world's files take.
        for base in paths.ORDER:
            for j, (_, k) in enumerate(args):
                if k.base == base:
                    vals[j] = paths.value(rng, lay, st, world, base, picks[j], ctx)
        # Saved games: the saved game before its GUID.
        for base in saves.ORDER:
            for j, (_, k) in enumerate(args):
                if k.base == base:
                    vals[j] = saves.value(rng, lay, st, world, base, picks[j], ctx,
                                          {g: guests[g].entry for g, _ in k.guests})
        # The autosaves: the strings their paths start with before the
        # label, whose kind names the world's files.
        for base in autosaves.ORDER:
            for j, (_, k) in enumerate(args):
                if k.base == base:
                    vals[j] = autosaves.value(rng, lay, st, world, base, picks[j], ctx)
        # The scenario file: the scenario's version and the mask before the
        # file, whose sections depend on them.
        for base in scenario_file.ORDER:
            for j, (_, k) in enumerate(args):
                if k.base == base:
                    vals[j] = scenario_file.value(rng, lay, st, world, base, picks[j], ctx)
        # The campaigns' record and the high scores: the labels, which name
        # the world's files, before the record.
        for base in hall_of_fame.ORDER:
            for j, (_, k) in enumerate(args):
                if k.base == base:
                    vals[j] = hall_of_fame.value(rng, lay, st, world, base, picks[j], ctx, places,
                                                 {g: guests[g].entry for g, _ in k.guests})
        # The replay log's objects, then the bytes made for them.
        for base in replay.ORDER:
            for j, (_, k) in enumerate(args):
                if k.base == base:
                    vals[j] = replay.value(rng, lay, st, base, picks[j], {g: guests[g].entry for g, _ in k.guests}, ctx)
        # The scenario list: the screen, which names the world's files,
        # before the lists, whose files the rest take.
        for base in scenario_list.ORDER:
            for j, (_, k) in enumerate(args):
                if k.base == base:
                    vals[j] = scenario_list.value(rng, lay, st, world, base, picks[j], ctx, places,
                                                  {g: guests[g].entry for g, _ in k.guests}
                                                  | {g: s.entry for g, s in guests.items() if g.startswith("copy:")})
        # The interface's popups, whose text's lists are the scenario list's.
        for base in ui.ORDER:
            for j, (_, k) in enumerate(args):
                if k.base == base:
                    vals[j] = ui.value(rng, lay, st, base, picks[j], places,
                                       {g: guests[g].entry for g, _ in k.guests}
                                       | {g: s.entry for g, s in guests.items() if g.startswith("copy:")}, ctx)
        # The file browser, which names the world's files.
        for base in file_browser.ORDER:
            for j, (_, k) in enumerate(args):
                if k.base == base:
                    vals[j] = file_browser.value(rng, lay, st, world, base, picks[j], places,
                                                 {g: guests[g].entry for g, _ in k.guests})
        # And the words of the map global that they set (ui.py's tile-info).
        if "map-words" in ctx:
            for j, (dest, k) in enumerate(args):
                if k.base == "map-world" and isinstance(dest, int):
                    for w, v in ctx["map-words"].items():
                        vals[j][4 * w:4 * w + 4] = (v & M32).to_bytes(4, "little")
        # The start-up's: the language, which names the world's folders, the
        # labels and the default font, which names its stale font file.
        for base in startup.ORDER:
            for j, (_, k) in enumerate(args):
                if k.base == base:
                    vals[j] = startup.value(rng, lay, st, world, base, picks[j], ctx)
        for j, (_, k) in enumerate(args):
            if k.base == "ini-file":
                # The path's copy is allocated unchecked.
                ctx["allocations-hold"] = True
                vals[j] = ini_file.value(rng, lay, st, picks[j])
            if k.base == "file-dialog":
                vals[j] = file_dialog.value(rng, lay, st, picks[j])
        for j, (_, k) in enumerate(args):
            if k.base == "function-table-end":
                table, n = ctx["function-table"]
                e = index // EDGES["function-table"] % EDGES[k.base] if edge else \
                    rng.choices(range(EDGES[k.base]), (5, 1, 1, 1))[0]
                vals[j] = [table + 4 * n, table, table + 4 * n - 4, table - 4][e] & M32
        for j, (_, k) in enumerate(args):
            if k.base == "random-state":
                # The generator, whose state is its one dword.
                a = lay.place(4, 0)
                st.write(a, vals[j].to_bytes(4, "little"))
                vals[j] = a
        count = next((vals[j] for j, (_, k) in enumerate(args) if k.base == "count"), 0)
        # The number of the array's elements: an argument's (elements, or
        # last-element until the array is placed), or the tester's own.
        elements = next((j for j, (_, k) in enumerate(args) if k.base in ("elements", "last-element")), None)
        size = next((vals[j] for j, (_, k) in enumerate(args) if k.base == "element-size"), 0)
        # The tester's own number goes through its edges at each edge size.
        num, array = 0, None
        if any(k.base in ("array", "element") for _, k in args):
            num = vals[elements] if elements is not None else \
                ELEMENTS_EDGES[index // len(ELEMENT_SIZE_EDGES) % len(ELEMENTS_EDGES)] if edge else \
                numeric(rng, Kind("elements", "elements"))
            if size:
                num = min(num, ARRAY_MAX // size)
            if elements is not None:
                vals[elements] = num
            # Random bytes, ordered by the first byte of each element
            # (CALLBACKS' compare): random, all equal, sorted, reversed,
            # the middle one the only smallest, or all equal but the last.
            # Written whole, not as the keys alone: a write of each key
            # would take more of the spec than the elements' bytes.
            data = bytearray(rng.randbytes(num * size))
            keys = [rng.randrange(8) for _ in range(num)]
            order = rng.randrange(6)
            if order == 1 and keys:
                keys = [keys[0]] * num
            elif order in (2, 3):
                keys = sorted(keys, reverse=order == 3)
            elif order == 4 and keys:
                keys = [rng.randrange(1, 8) for _ in range(num)]
                keys[num // 2] = 0
            elif order == 5 and keys:
                keys = [rng.randrange(7)] * num
                keys[-1] = rng.randrange(keys[0] + 1, 8)
            for i, key in enumerate(keys if size else ()):
                data[i * size] = key
            array = lay.place(len(data), rng.randrange(4))
            st.write(array, bytes(data))
        # An io-buffer is as large as the io-count, or io-size times
        # io-elements, as far as IO_BUFFER_MAX.
        io_bytes = next((vals[j] for j, (_, k) in enumerate(args) if k.base == "io-count"), None)
        if io_bytes is None:
            io_bytes = math.prod(vals[j] for j, (_, k) in enumerate(args) if k.base in ("io-size", "io-elements"))
        for j, (_, k) in enumerate(args):
            if k.base == "io-buffer":
                e = index % EDGES[k.base] if edge else rng.randrange(4)
                n = max(1, min(io_bytes & M32, IO_BUFFER_MAX))
                vals[j] = lay.place(n, e % 4)
                st.write(vals[j], files.text_bytes(rng, n))
            elif k.base == "buffer":
                e = index % EDGES[k.base] if edge else rng.randrange(8)
                at_end = e >= 4 if edge else rng.random() < 0.2
                vals[j] = lay.place(k.n or count, e % 4 if edge else rng.randrange(4),
                                    end=DATA_END if at_end else None)
            elif k.base == "array":
                vals[j] = array
        if any(b in MOVE_KINDS or b in CAT_KINDS for b in bases):
            for j, v in overlap_args(rng, lay, st, bases, index if edge else None).items():
                vals[j] = v
        nth = 0  # of the element arguments, whose edge cases combine
        for j, (_, k) in enumerate(args):
            if k.base == "last-element":
                vals[j] = array + (num - 1) * size & M32
            elif k.base == "element":
                e = index // EDGES[k.base] ** nth % EDGES[k.base] if edge else rng.randrange(5)
                nth += 1
                if e == 4:
                    vals[j] = array + (rng.randrange(1, size) if size > 1 and num else 0)
                else:
                    at = [0, 1, num - 1, rng.randrange(num) if num else 0][e]
                    vals[j] = array + max(0, min(at, num - 1)) * size
        slot = 1
        fields = {}
        for j, (dest, k) in enumerate(args):
            if k.base in ("image", "stdio-world"):
                continue  # the same in every state (generate), or the world's
            v = vals[j]
            if k.base == "double" and not dest and v & 0x7FF0000000000000 == 0x7FF0000000000000 and \
                    v & 0x000FFFFFFFFFFFFF and not v & 0x0008000000000000:
                v |= 0x0008000000000000  # quieted
            words = v if isinstance(v, list) else [v & 0xFFFFFFFF, v >> 32] \
                if k.base in ("int64", "divisor64", "double") else [v]
            if dest == "edx:eax":
                st.regs[EAX], st.regs[EDX] = v & 0xFFFFFFFF, v >> 32
            elif dest in X87_ARGS:
                # The stack's top is in use (generate), whatever its tag.
                cw, sw, tag, regs = st.x87
                top = sw >> 11 & 7
                if dest == "st0":
                    regs = regs[:top] + [v] + regs[top + 1:]
                    tag &= ~(3 << 2 * top)
                elif k.base == "rounding":
                    cw = cw & ~0xC00 | v << 10
                else:
                    cw = cw & 0x300 | v & ~0x300
                st.x87 = (cw, sw, tag, regs)
            elif isinstance(dest, tuple):
                fields[dest[1]] = v
            elif isinstance(dest, int):
                # A global that is an object (a map, the new-game setup) has
                # the bytes the state sets of it.
                st.write(dest, v if isinstance(v, Sparse) else b"".join(w.to_bytes(4, "little") for w in words))
            elif dest:
                st.regs[REGS[dest]] = v & 0xFFFFFFFF
            else:
                for w in words:
                    st.write(arg_addr(slot), w.to_bytes(4, "little"))
                    slot += 1
        if thread:
            # The first states: no block yet, then a block with each of
            # INT32_EDGES as rand's state; each with nothing failing, with
            # the first allocation failing and with TlsSetValue failing.
            e = index % THREAD_EDGES
            r = rng.random()
            # The game's code (not `failures`) meets a failed allocation only
            # when memory runs out, which few of its callers check (the
            # engine's arenas do; the others crash): only the thread's own
            # edge states and a few others have one, and the many edge
            # states of the other kinds after them none.
            if failures:
                fails = index // THREAD_EDGES % 3 if edge else 1 if r < 0.1 else 2 if r < 0.15 else 0
            else:
                fails = (index // THREAD_EDGES % 3 if index < THREAD_STATES else 0) if edge else \
                    1 if r < 0.02 else 2 if r < 0.03 else 0
            # Nor in the states of a kind that says the game would crash on
            # one (game objects allocated unchecked, the C runtime's streams),
            # nor in the game's code over the stdio world, whose files' code
            # allocates its buffers and copies unchecked.
            if ctx.get("allocations-hold") or not failures and "files" in process:
                fails = 0
            ptd = 0
            has_block = e != 0 if edge else rng.random() < 0.75
            # A thread without its block makes it at the first _getptd, where
            # a failure (its allocation, TlsSetValue) ends the process in
            # _amsg_exit. The game's thread has its block (_mtinit's) or gets
            # one: no state fails there, and _getptd's own failures are its
            # tests'.
            if not has_block:
                fails = 0
            if has_block:
                ptd = lay.place(PTD_SIZE, 0)
                block = Sparse(PTD_SIZE)
                state = INT32_EDGES[e - 1] if edge else rng.getrandbits(32)
                block[HOLDRAND:HOLDRAND + 4] = state.to_bytes(4, "little")
                # Its errno and _doserrno (0x8, 0xc): the C runtime's block
                # starts zeroed (_calloc_crt), then holds the last failure's
                # (ENOENT and ERROR_FILE_NOT_FOUND, EACCES and
                # ERROR_ACCESS_DENIED); by the state's index, as no random
                # number may be drawn here.
                block[8:0x10] = ((0, 0), (2, 2), (13, 5))[index % 3][0].to_bytes(4, "little") + \
                    ((0, 0), (2, 2), (13, 5))[index % 3][1].to_bytes(4, "little")
                for off, v in fields.items():
                    block[off:off + 4] = v.to_bytes(4, "little")
                st.write(ptd, block)
            # The number drawn where the C runtime's states would fail too, so
            # that the rest of a state is the same either way.
            left = rng.randrange(2) if not edge and r < 0.1 else 0
            left = left if fails == 1 else M32
            for a, v in ((TLS, ptd), (LAST_ERROR, rng.getrandbits(32)), (THREAD_ID, rng.getrandbits(32)),
                         (HEAP, heap), (HEAP_START, heap), (HEAP_END, heap + heap_size), (ALLOC_LEFT, left),
                         (TLS_FAILS, fails == 2)):
                st.write(a, int(v).to_bytes(4, "little"))
        table = 0
        if pushed:
            table = lay.place(8 * len(pushed) + 4, 0)
            st.write(table, b"".join(g.to_bytes(4, "little") + c.entry.to_bytes(4, "little") for g, c in pushed)
                     + bytes(4))
        st.write(POINTED_TABLE, table.to_bytes(4, "little"))
        if recorded:
            log = lay.place(LOG_SIZE, 0)
            results = [result(rng) for _ in range(RESULTS_SIZE // 4)]
            if edge:
                results[0] = RESULT_EDGES[index % len(RESULT_EDGES)]
            # A kind's own first results, where its function's first calls
            # would otherwise mostly end it (ui.py's main-screen-keys).
            for k, r in enumerate(ctx.get("first-results", ())):
                results[k] = r
            queue = lay.place(RESULTS_SIZE, 0)
            st.write(queue, b"".join(r.to_bytes(4, "little") for r in results))
            for a, v in ((LOG_COUNT, 0), (LOG_HASH, FNV_BASIS), (LOG_PTR, log), (LOG_END, log + LOG_SIZE),
                         (RESULTS, queue), (RESULTS_START, queue), (RESULTS_END, queue + RESULTS_SIZE),
                         (POPUP_ANCHOR, 0), (SLOT_POPUP_CHOICES, 0), (POPUP_CHOICES_LIST, 0),
                         (MENU_TEXT_HASH, FNV_BASIS)):
                st.write(a, v.to_bytes(4, "little"))
        if "startup" in process and startup_edge is not None:
            st.write(ALLOC_LEFT, STARTUP_ALLOCS[index // len(STARTUP_HANDLES)].to_bytes(4, "little"))
        if "command-line" in process:
            line = command_line(rng)
            a = lay.place(len(line), rng.randrange(4))
            st.write(a, line)
            st.write(CMDLINE, a.to_bytes(4, "little"))
        if "code-page" in process:
            for slot, cp in zip((ACP, OEMCP), code_pages(rng, index if edge else None)):
                st.write(slot, cp.to_bytes(4, "little"))
        if "environment" in process:
            block = environment(rng)
            # The start-up's _setenvp reads the block that
            # __crtGetEnvironmentStringsA returns unchecked, which Windows
            # always gives: there the bytes' block, as the stub of
            # WideCharToMultiByte gives a result of the queue rather than
            # the wide block's conversion. The getter's own test has either,
            # both or neither.
            given = [True, False] if "startup" in process else [rng.random() < 0.75 for _ in range(2)]
            block_w = b"".join(bytes([b, 0]) for b in block)
            for slot, data, has in ((ENV_A, block, given[0]), (ENV_W, block_w, given[1])):
                a = 0
                if has:
                    a = lay.place(len(data), 0)
                    st.write(a, data)
                st.write(slot, a.to_bytes(4, "little"))
        if then:
            then(rng, lay, st, index, world)
        search_folders(st, places)
        game_random(st, places)
        # The game's version (version_text, 0x20 bytes), which its start
        # reads from Text\version.txt: a text where nothing else set it.
        if places and "version_text" in places and \
                not any(a <= places["version_text"] < a + len(d) for a, d in st.writes):
            st.write(places["version_text"], b"1.22 F".ljust(0x20, b"\0"))
        # The address a network game is joined at (mp_join_address, 0x104
        # bytes), which the join's dialog writes and a joining start copies:
        # an address where nothing else set it, by the state's index (no
        # random number drawn, which would move every test's states).
        if places and "mp_join_address" in places and \
                not any(a <= places["mp_join_address"] < a + len(d) for a, d in st.writes):
            address = (b"", b"192.168.1.20", b"civ3.example.net")[index % 3]
            st.write(places["mp_join_address"], address.ljust(0x104, b"\0"))
        if ctx.get("pcx-reads-hold"):
            st.write(PCX_HOLD, PCX_HOLD_MAGIC.to_bytes(4, "little"))
        # No text buffer's mark where no kind set one (ui.TEXT_BUFFER_MARK):
        # text_buffer_check_ptr's stub then takes labels as they are.
        if not any(a <= ui.TEXT_BUFFER_MARK < a + len(d) for a, d in st.writes):
            st.write(ui.TEXT_BUFFER_MARK, bytes(4))
        invariants.settle(st, places)
        invariants.check(st, places, lay.used)
        if check_ranges:
            for where in inputs:
                if where in REACHED_INPUTS:
                    value_ranges.reached(st, where, REACHED_INPUTS[where])
            for where, (_, k), v in zip(inputs, args, vals):
                if where and k.base in REACHED_KINDS and isinstance(v, int) and REACHED_KINDS[k.base][0](v):
                    value_ranges.reached(st, where, REACHED_KINDS[k.base][1])
                if (name, where) in REACHED_ARGS and isinstance(v, int) and REACHED_ARGS[(name, where)][0](v):
                    value_ranges.reached(st, where, REACHED_ARGS[(name, where)][1])
            st.ranges = value_ranges.check(st, release, name, list(inputs), args, vals, own, edge, lay.used)

    return f, enumerated


# The search path's folders as the game sets them at its start, where a
# state leaves them unwritten: no scenario's folder, the expansion's folder,
# which is the working directory the game runs in (so its paths are as
# relative ones: empty), and the original game's, the one above it, each
# ending in its separator where it has one, as the search appends a name to
# it (civ3/engine/files.cpp, search_path_find), in buffers of 0x100 bytes of
# the loader's zeros that a copy wrote into.
SEARCH_FOLDERS = (("search_path_folder", b""), ("search_path_base", b""), ("search_path_last", b"..\\"))


def mbctype(rng: random.Random) -> list[int]:
    """The C runtime's _mbctype table (257 bytes, padded to dwords) as
    _setmbcp leaves it for a code page: a single-byte one's (1252: its
    letters' cases, _SBUP 0x10 and _SBLOW 0x20) or a double-byte one's (932:
    its lead bytes, _M1 4, and trail bytes, _M2 8, besides ASCII's cases)."""
    t = bytearray(0x104)
    for c in range(256):
        f = 0x10 if 0x41 <= c <= 0x5A else 0x20 if 0x61 <= c <= 0x7A else 0
        t[c + 1] = f
    if rng.random() < 0.7:
        for c in range(0xC0, 0x100):
            if c not in (0xD7, 0xF7):
                t[c + 1] |= 0x10 if c < 0xDF else 0x20
    else:
        for c in range(256):
            if 0x81 <= c <= 0x9F or 0xE0 <= c <= 0xFC:
                t[c + 1] |= 4
            if 0x40 <= c <= 0x7E or 0x80 <= c <= 0xFC:
                t[c + 1] |= 8
    return [int.from_bytes(t[k:k + 4], "little") for k in range(0, len(t), 4)]


def game_random(st, places: dict[str, int] | None):
    """The game's random number generator's state (game.h, random at
    0x5c), which every game has, any of its LCG's: where a state leaves it
    unwritten, from the state's seed, so that the draws after it stay."""
    if places and "game" in places:
        at = places["game"] + GAME_RANDOM
        if not any(a <= at < a + len(d) for a, d in st.writes):
            st.write(at, (st.seed * 0x9E3779B97F4A7C15 >> 32 & M32).to_bytes(4, "little"))


def search_folders(st, places: dict[str, int] | None):
    if not places:
        return
    written = {a for a, _ in st.writes}
    for name, folder in SEARCH_FOLDERS:
        if name in places and places[name] not in written:
            st.write(places[name], folder.ljust(0x100, b"\0"))


def world_value(rng: random.Random, lay: Layout, st, w: files.World | None, base: str, edge: int | None) -> int:
    """A value of one of WORLD_KINDS from the state's stdio world: in an edge
    state the edge'th of the kind's cases, otherwise mostly the usual one.

    - fh: an open handle, a closed one, -1, _nhandle, INT32_MAX or any below
      _nhandle; fh-in-table an open or a closed one only (for the functions
      that do not check);
    - stream: one in use, one not, a standard one (_iob's first three) or
      one beyond _iob; stream-or-null also null; write-stream the stream
      that the game's writers of a scenario's or a save's records write to
      (files.write_stream);
    - stream-index: the index in __piob of a stream in use, 19, 20, the
      last, -1 or INT32_MAX;
    - path: the name of a file, one that no file has, a directory, a
      read-only file, another name, or "";
    - fopen-mode: one of FOPEN_MODES, or random letters;
    - find-pattern: a pattern of a directory search, a file's name, "*",
      "*.*", one with wildcards in the middle, a name no file has, one too
      long for a file's or "", now and then after a directory;
    - find-handle: a search under way (or at its end), a file's handle, -1
      or any;
    - find-data: a _finddata_t of random bytes;
    - filetime: a FILETIME of a file's, 0, one of 2^63 or more, which
      FileTimeToSystemTime refuses, or one at the ends of a time_t's
      (files.EDGE_TIMES);
    - prefs-key: a key of the profile table, in other case, one it has not,
      "Prefs Format" or one too long for it;
    - prefs-text: the preferences' value buffer, 0x100 bytes of text;
    - prefs-line: the text reader's line, mostly that buffer, as the game
      has it, or another;
    - prefs-default: a string reader's default: short, with spaces at its
      end, all spaces, or of 0xff bytes or more, around what the value
      buffer takes;
    - prefs-setup: the new-game setup's bytes in place (a Sparse), random
      but for its texts: short, filling their fields
      without a NUL (the seed's name running into the dwords after it), with
      a comma and spaces, or empty."""
    if w is None:
        raise RuntimeError(f"a {base} argument needs the stdio world")
    if base == "fh-in-table":
        base = "fh"
        edge = edge if edge is not None else rng.choices(range(2), (3, 1))[0]
    if base == "write-stream":
        return files.write_stream(rng, lay, st, w, roomy=lay.wide_end is not None)
    if base == "input-stream":
        # A stream that the input functions read (_input's, _inc's): one
        # reading, or one not in use, which their first read sets up.
        pool = w.read_streams + w.idle_streams or w.streams
        return rng.choice(pool) if pool else w.iob + rng.randrange(files.IOB_ENTRIES) * files.FILE_STRUCT
    if base == "stream-or-null":
        if edge == 4 or edge is None and rng.random() < 0.15:
            return 0
        base = "stream"
    if base == "stream-index":
        e = edge if edge is not None else rng.choices(range(6), (12, 1, 1, 1, 1, 1))[0]
        used = [i for i, a in enumerate(w.table) if a in w.streams]
        if e == 0 and used:
            return rng.choice(used)
        return [0, 19, 20, len(w.table) - 1, M32, 0x7FFFFFFF][e] & M32
    if base == "fh":
        e = edge if edge is not None else rng.choices(range(6), (12, 3, 1, 1, 1, 2))[0]
        if e == 0 and w.open_fhs:
            return rng.choice(w.open_fhs)
        if e == 1 and w.closed_fhs:
            return rng.choice(w.closed_fhs)
        # Else -1, a stream's _file where it is not open, or a handle of
        # the table that is neither (the game's handles are its streams').
        return M32 if 2 <= e <= 4 else rng.randrange(w.nhandle)
    elif base == "stream":
        e = edge if edge is not None and edge < 4 else rng.choices(range(4), (14, 3, 2, 1))[0]
        pools = [w.streams, w.idle_streams, [s for s in w.streams + w.idle_streams if s in w.std_streams],
                 [s for s in w.streams + w.idle_streams if s not in w.iob_streams]]
        pool = pools[e] or w.streams or w.idle_streams
        # A world whose __piob lists no streams (_nstream 0) still has _iob's.
        return rng.choice(pool) if pool else w.iob + rng.randrange(files.IOB_ENTRIES) * files.FILE_STRUCT
    elif base == "path":
        e = edge if edge is not None else rng.choices(range(6), (10, 3, 1, 2, 2, 1))[0]
        named = [[n for n, attr, _ in w.files if attr and not attr & files.ATTR_DIRECTORY],
                 [n for n, attr, _ in w.files if not attr],
                 [n for n, attr, _ in w.files if attr & files.ATTR_DIRECTORY],
                 [n for n, attr, _ in w.files if attr & files.ATTR_READONLY], files.OTHER_NAMES, [b""]][e]
        name = rng.choice(named or files.OTHER_NAMES)
    elif base == "fopen-mode":
        name = FOPEN_MODES[edge] if edge is not None else rng.choice(FOPEN_MODES) if rng.random() < 0.9 else \
            bytes(rng.choice(b"rwab+tcnSRTDx") for _ in range(rng.randrange(1, 6)))
    elif base == "find-pattern":
        e = edge if edge is not None else rng.choices(range(7), (4, 3, 2, 3, 1, 1, 1))[0]
        names = [n for n, attr, _ in w.files if attr]
        name = [rng.choice(names) if names else b"a", b"*", b"*.*", rng.choice((b"?", b"*t*", b"b*", b"*.t?t")),
                b"none", b"a pattern too long", b""][e]
        if rng.random() < 0.3:
            name = b"dir\\" + name
    elif base == "find-handle":
        e = edge if edge is not None else rng.choices(range(4), (10, 2, 1, 1))[0]
        if e == 0 and w.find_handles:
            return rng.choice(w.find_handles)
        return [files.HANDLE_BASE, M32, rng.getrandbits(32)][max(e - 1, 0)]
    elif base == "find-data":
        return lay.place(files.FIND_T, rng.randrange(4))
    elif base == "prefs-key":
        e = edge if edge is not None else rng.randrange(5)
        key = rng.choice(w.profile) if w.profile else b"KeepRes"
        name = [key, key.swapcase(), b"Missing", b"Prefs Format", b"k" * files.PROFILE_KEY][e]
    elif base == "prefs-default":
        e = edge if edge is not None else rng.randrange(6)
        name = [b"def", b"def  ", b"   ", b"d" * 0xff, b"d" * 0xfe + b" ", b"d" * 0x140 + b"  "][e]
    elif base == "prefs-setup":
        e = edge if edge is not None else rng.randrange(4)
        b = Sparse(files.NEW_GAME_SIZE)
        for at, n in files.NEW_GAME_TEXTS:
            short = files.text_bytes(rng, rng.randrange(1, 8)).replace(b"\0", b".")[:n - 1]
            # The longest the set-up's text fields take, with their NUL.
            s = [short, b"n" * (n - 1), b" a, b ", b""][e]
            b[at:at + len(s)] = s
            if len(s) < n:
                b[at + len(s)] = 0
        # Its numbers (game.h, NewGameLayout), each key's that the writing
        # saves: the defaults or others the set-up's screens choose.
        for at, choices in files.NEW_GAME_NUMBERS:
            b[at:at + 4] = (rng.choice(choices) & M32).to_bytes(4, "little")
        for at in (0x10, 0x1E4):
            for k in range(31):
                b[at + 4 * k:at + 4 * k + 4] = (rng.choice((-1, -1, rng.randrange(1, 32))) & M32).to_bytes(4, "little")
        return b
    elif base in ("prefs-text", "prefs-line"):
        if base == "prefs-line" and w.prefs_text and (edge == 0 or edge is None and rng.random() < 0.8):
            return w.prefs_text
        # A block of the heap, as the game's is, with its header's size
        # before it (which a trim of an empty value reads the last byte of).
        a = lay.place(0x104, rng.randrange(4)) + 4
        st.write(a - 4, (0x111).to_bytes(4, "little") + files.text_bytes(rng, 0xff) + b"\0")
        if base == "prefs-text":
            w.prefs_text = a
        return a
    elif base == "filetime":
        e = edge if edge is not None else rng.choices(range(4), (10, 1, 1, 4))[0]
        t = [rng.choice(w.times), 0, 1 << 63 | rng.getrandbits(63), rng.choice(files.EDGE_TIMES)][e]
        a = lay.place(8, rng.randrange(4))
        st.write(a, t.to_bytes(8, "little"))
        return a
    a = lay.place(len(name) + 1, rng.randrange(4))
    st.write(a, name + b"\0")
    return a


# The call sequence over the stdio world: the hand-written functions it
# calls, by name, with the kinds of their arguments. A stream is mostly one
# that an fopen before it returned, and a handle that one's _file; the
# others are as in make_args. The functions overrides.toml does not list as
# hand-written are left out.
SEQUENCE = {
    "fopen": ("path", "fopen-mode"),
    "fclose": ("stream",),
    "fread": ("io-buffer", "io-size", "io-elements", "stream"),
    "fwrite": ("io-buffer", "io-size", "io-elements", "stream"),
    "fseek": ("stream", "file-offset", "seek-origin"),
    "ftell": ("stream",),
    "remove": ("path",),
    "_access": ("path", "enum:8"),
    "_read": ("fh", "io-buffer", "io-count"),
    "_write": ("fh", "io-buffer", "io-count"),
    "_lseek": ("fh", "file-offset", "seek-origin"),
    "rewind": ("stream",),
    "fgets": ("io-buffer", "io-count", "stream"),
    "fflush": ("stream-or-null",),
    "_chmod": ("path", "pmode"),
    "_mkdir": ("path",),
    "rename": ("path", "path"),
}
# How often each is called, relative to the others.
SEQUENCE_WEIGHTS = {"fopen": 6, "fclose": 2, "fread": 8, "fwrite": 8, "fseek": 6, "ftell": 3, "fgets": 4}
# Where the driver finds its operations (SEQ_OP dwords each: the function's
# index and its arguments), their number, and the results of those run.
SEQ_OPS, SEQ_COUNT, SEQ_SLOTS = DATA + 0x60, DATA + 0x64, DATA + 0x68
SEQ_ARGS, SEQ_MAX = 7, 32

# The tester's own dwords in DATA, which the report names where a state
# differs in them: a call log's count or a stub's queue of results tells a
# different call where a raw address doesn't.
TESTER_SLOTS = {
    TLS: "tester.TLS", LAST_ERROR: "tester.LAST_ERROR", THREAD_ID: "tester.THREAD_ID", HEAP: "tester.HEAP",
    LOG_COUNT: "tester.LOG_COUNT (calls logged)", LOG_HASH: "tester.LOG_HASH (the calls' hash)",
    LOG_PTR: "tester.LOG_PTR", LOG_END: "tester.LOG_END", RESULTS: "tester.RESULTS (the stubs' next result)",
    RESULTS_START: "tester.RESULTS_START", RESULTS_END: "tester.RESULTS_END", HEAP_END: "tester.HEAP_END",
    POPUP_ANCHOR: "tester.POPUP_ANCHOR", POPUP_CHOICES_LIST: "tester.POPUP_CHOICES_LIST",
    ALLOC_LEFT: "tester.ALLOC_LEFT", TLS_FAILS: "tester.TLS_FAILS", ENV_A: "tester.ENV_A", ENV_W: "tester.ENV_W",
    STARTUP: "tester.STARTUP", CMDLINE: "tester.CMDLINE", files.FS_PTR: "tester.FS_PTR",
    HEAP_START: "tester.HEAP_START", SEQ_OPS: "tester.SEQ_OPS", SEQ_COUNT: "tester.SEQ_COUNT",
    SEQ_SLOTS: "tester.SEQ_SLOTS", ACP: "tester.ACP", OEMCP: "tester.OEMCP", POINTED_TABLE: "tester.POINTED_TABLE",
    city_turn.SPAWNED_UNIT: "tester.SPAWNED_UNIT", city_turn.POPUP_FORM: "tester.POPUP_FORM",
    hall_of_fame.HOF_LEADER: "tester.HOF_LEADER", hall_of_fame.HOF_IMAGE: "tester.HOF_IMAGE",
    file_dialog.DIALOG_ANSWER: "tester.DIALOG_ANSWER", city_turn.NEAREST_CITY: "tester.NEAREST_CITY",
    city_turn.NO_OCCUPIERS: "tester.NO_OCCUPIERS", unit_move.TRANSPORT: "tester.TRANSPORT",
}
SEQ_OP = 1 + SEQ_ARGS
# An argument that is the result of operation k (TAG_RESULT | k), or the
# _file of the stream it returned (TAG_FILE | k); an operation whose
# argument is such a null stream is skipped, with -1 as its result.
TAG_RESULT, TAG_FILE = 0xF5F5F500, 0xF6F6F600
SEQ_HEAP = 0x4000
SEQ_IO = 0x2000  # the buffer that the reads and writes use
SEQ_STATES = 384
# The modes the call sequence's fopens mostly take.
SEQ_MODES = [b"r", b"rb", b"w", b"wb", b"a", b"ab", b"r+", b"r+b", b"w+", b"w+b", b"a+", b"a+b", b"rt", b"wt"]


def sequence_driver(name: str, targets: list[str], places: dict[str, int]) -> Snippet:
    """The driver of a call sequence, at label `name`: it runs the operations
    at SEQ_OPS, calling targets[i] for function i (through SLOT_CALL, which
    the hand-written functions' variant redirects) with its arguments
    (TAG_RESULT and TAG_FILE resolved), keeps each result in SEQ_SLOTS, and
    notes each call (SEQ_note): the operation's index, the result, errno and
    _doserrno of the thread's data block, and a hash of the streams (_iob),
    the first block of the handle table and the file system, so that a
    difference shows at the call that makes it. It returns the number of
    operations."""
    dispatch = []
    for i, t in enumerate(targets):
        dispatch += [f"cmp eax, {i}", f"jne {100 + i}f", f"mov dword ptr [{hb(SLOT_CALL)}], offset {t}",
                     f"call dword ptr [{hb(SLOT_CALL)}]", "jmp 15f", f"{100 + i}:"]
    hashes = []
    for addr, n in ((f"{places['_iob']:#x}", files.IOB_ENTRIES * files.FILE_STRUCT),
                    (f"dword ptr [{places['__pioinfo']:#x}]", files.IOINFO_SIZE * files.IOINFO_BLOCK),
                    (f"dword ptr [{files.FS_PTR:#x}]", files.FS_SIZE)):
        hashes += ["push edx", f"push {n:#x}", f"mov ecx, {addr}", "push ecx", "call SEQ_hash", "add esp, 12",
                   "mov edx, eax"]
    lines = [f"{name}:", "push ebx", "push esi", "push edi", "push ebp", f"mov esi, dword ptr [{SEQ_OPS:#x}]",
             "xor ebp, ebp",
             "10:", f"cmp ebp, dword ptr [{SEQ_COUNT:#x}]", "jae 19f", "xor ebx, ebx", f"mov ecx, {SEQ_ARGS}",
             "11:", "mov eax, dword ptr [esi+ecx*4]", "mov edx, eax", "and edx, 0xFFFFFF00",
             f"cmp edx, {TAG_RESULT:#x}", "jne 12f", "movzx eax, al", f"mov edx, dword ptr [{SEQ_SLOTS:#x}]",
             "mov eax, dword ptr [edx+eax*4]", "test eax, eax", "jnz 13f", "inc ebx", "jmp 13f",
             "12:", f"cmp edx, {TAG_FILE:#x}", "jne 13f", "movzx eax, al", f"mov edx, dword ptr [{SEQ_SLOTS:#x}]",
             "mov eax, dword ptr [edx+eax*4]", "test eax, eax", "jz 14f", "mov eax, dword ptr [eax+0x10]",
             "jmp 13f", "14:", "inc ebx",
             "13:", "push eax", "dec ecx", "jnz 11b", "or eax, -1", "test ebx, ebx", "jnz 15f",
             "mov eax, dword ptr [esi]", *dispatch,
             "15:", f"add esp, {4 * SEQ_ARGS}", f"mov edx, dword ptr [{SEQ_SLOTS:#x}]",
             "mov dword ptr [edx+ebp*4], eax", "xor ebx, ebx", "xor edi, edi", f"mov ecx, dword ptr [{TLS:#x}]",
             "test ecx, ecx", "jz 16f", "mov ebx, dword ptr [ecx+8]", "mov edi, dword ptr [ecx+12]",
             "16:", "push eax", f"mov edx, {FNV_BASIS:#x}", *hashes, "pop eax", "push edx", "push edi", "push ebx",
             "push eax", "push ebp", "call SEQ_note", "add esp, 20", f"add esi, {4 * SEQ_OP}", "inc ebp", "jmp 10b",
             "19:", "mov eax, ebp", "pop ebp", "pop edi", "pop esi", "pop ebx", "ret"]
    return Snippet(lines, name=name)


# The driver's helpers: SEQ_note records its arguments in the call log, and
# SEQ_hash(address, bytes, hash) goes on with an FNV-1a hash over the bytes
# (none from address 0).
SEQ_NOTE = Guest(5, ("ret",))
SEQ_HASH = Guest(3, ("mov eax, dword ptr [esp+12]", "mov ecx, dword ptr [esp+4]", "mov edx, dword ptr [esp+8]",
                     "test ecx, ecx", "jz 21f", "20:", "test edx, edx", "jz 21f", "xor al, byte ptr [ecx]",
                     f"imul eax, eax, {FNV_PRIME:#x}", "inc ecx", "dec edx", "jmp 20b", "21:", "ret"),
                 recorded=False)


def sequence_ops(rng: random.Random, lay: Layout, st, w: files.World, names: list[str]):
    """A random call sequence of the functions `names` (indices into the
    driver's targets) over the world `w`, written to SEQ_OPS."""
    n = rng.randrange(6, SEQ_MAX)
    io = lay.place(SEQ_IO + 0x400, 0)
    st.write(io, files.text_bytes(rng, SEQ_IO + 0x400))
    weights = [SEQUENCE_WEIGHTS.get(f, 1) for f in names]
    opened: list[int] = []  # the operations that are fopen's
    # Whether each stream (by its fopen's operation) last wrote or read
    # through its buffer: C wants an fflush or a seek between a write and a
    # read, and a seek between a read and a write (the game's files are
    # read or written, never both without one), without which the buffer's
    # bytes past what it held are read.
    last: dict[int, str] = {}
    ops = bytearray()
    for i in range(n):
        f = names.index("fopen") if "fopen" in names and (i < 2 or not opened and rng.random() < 0.5) else \
            rng.choices(range(len(names)), weights)[0]
        vals = []
        for kind in SEQUENCE[names[f]]:
            k = parse_kind(kind)
            if names[f] == "fopen" and k.base in ("path", "fopen-mode") and rng.random() < 0.8:
                # Mostly an fopen that works, so that the stream functions
                # have streams to work on.
                v = world_value(rng, lay, st, w, k.base, 0 if k.base == "path" else
                                FOPEN_MODES.index(rng.choice(SEQ_MODES)))
            elif k.base == "stream":
                v = TAG_RESULT | rng.choice(opened) if opened and rng.random() < 0.85 else \
                    world_value(rng, lay, st, w, "stream", None)
                # A read of one of the world's streams, one that reads (its
                # streams that last wrote ask for a seek first, as above).
                if STREAM_IO.get(names[f]) == "r" and v & ~0xFF & M32 != TAG_RESULT and w.read_streams and \
                        v in w.streams and v not in w.read_streams:
                    v = rng.choice(w.read_streams)
                if v & ~0xFF & M32 == TAG_RESULT:
                    use, was = STREAM_IO.get(names[f], "-"), last.get(v & 0xFF)
                    if use in ("r", "w") and was not in (None, use) and "rewind" in names:
                        # The seek C asks for between them, in its place
                        # (the stream is each such call's last argument).
                        f, vals = names.index("rewind"), []
                        use = None
                    if use != "-":
                        last[v & 0xFF] = use
            elif k.base == "stream-or-null" and names[f] == "fflush":
                v = TAG_RESULT | rng.choice(opened) if opened and rng.random() < 0.85 else \
                    world_value(rng, lay, st, w, k.base, None)
                if v & ~0xFF & M32 == TAG_RESULT:
                    last[v & 0xFF] = None
                elif v == 0:
                    last.clear()
            elif k.base == "fh":
                v = TAG_FILE | rng.choice(opened) if opened and rng.random() < 0.7 else \
                    world_value(rng, lay, st, w, "fh", None)
            elif k.base in WORLD_KINDS:
                v = world_value(rng, lay, st, w, k.base, None)
            elif k.base == "io-buffer":
                v = io + rng.randrange(0x400)
            else:
                v = numeric(rng, k)
                if k.base in ("io-size", "io-elements") and rng.random() < 0.7:
                    v = rng.choice((1, 2, 4, 0x10)) if k.base == "io-size" else rng.randrange(0x40)
                if v & 0xFFFFFF00 in (TAG_RESULT, TAG_FILE):
                    v = 0
            vals.append(v & M32)
        # No more bytes than the buffer has (SEQ_IO past its place), as the
        # game's callers pass their buffers' sizes.
        kinds = [parse_kind(x).base for x in SEQUENCE[names[f]]][:len(vals)]
        if "io-count" in kinds and vals[kinds.index("io-count")] > SEQ_IO:
            vals[kinds.index("io-count")] = rng.randrange(SEQ_IO + 1)
        if "io-size" in kinds and "io-elements" in kinds:
            size, count = kinds.index("io-size"), kinds.index("io-elements")
            if vals[size] * vals[count] > SEQ_IO:
                vals[count] = SEQ_IO // vals[size]
        if names[f] == "fopen":
            opened.append(i)
        # A closed stream is no more used (its FILE may be the next fopen's).
        if names[f] == "fclose" and vals and vals[0] & ~0xFF == TAG_RESULT and vals[0] & 0xFF in opened:
            opened.remove(vals[0] & 0xFF)
            last.pop(vals[0] & 0xFF, None)
        vals += [rng.getrandbits(32) for _ in range(SEQ_ARGS - len(vals))]
        ops += b"".join(v.to_bytes(4, "little") for v in [f] + vals)
    at = lay.place(len(ops), 0)
    st.write(at, bytes(ops))
    slots = lay.place(4 * SEQ_MAX, 0)
    for a, v in ((SEQ_OPS, at), (SEQ_COUNT, n), (SEQ_SLOTS, slots)):
        st.write(a, v.to_bytes(4, "little"))


# How a stream's call uses its buffer: reads, writes, or neither (a seek or
# an fflush, after which either may follow).
STREAM_IO = {"fread": "r", "fgets": "r", "fwrite": "w", "fseek": None, "rewind": None}


def signed(v: int) -> int:
    return v - (1 << 32) if v & 1 << 31 else v


def map_object(rng: random.Random, lay: Layout, st, edge: int | None) -> tuple[Sparse, int, int, int]:
    """A map's bytes (MAP_SIZE), its tiles placed, and its width, height and
    tile count: MAP_EDGES[edge], or a random map, mostly a small one, with
    as many tiles as its size gives."""
    if edge is not None:
        width, height, flags = MAP_EDGES[edge]
    else:
        width = map_generation.map_side(rng, 64 if rng.random() < 0.8 else 80)
        height = map_generation.map_side(rng, 40 if rng.random() < 0.85 else 16)
        # The wrap flags' bits (map.h): the world setup's two and the
        # constructor's bit 2.
        flags = rng.randrange(8)
    count = (width >> 1) * height
    data = Sparse(MAP_SIZE)
    # Whose words are the driver's fill.
    tiles = lay.place(4 * count, 0)
    for off, v, size in ((MAP_TILE_COUNT, count, 2), (MAP_TILES, tiles, 4), (MAP_HEIGHT, height, 4),
                         (MAP_WIDTH, width, 4), (MAP_WRAP, flags, 4)):
        data[off:off + size] = v.to_bytes(size, "little")
    return data, width, height, count


def id_list_object(rng: random.Random, lay: Layout, st, edge: int | None) -> int:
    """A list by id (id-list), with the tile units' no_unit after it: with
    ID_LIST_SLOTS slots of random words, 0 now and then, or none, and its
    last slot ID_LIST_LASTS[edge // 2], with slots for an even edge; random
    ones mostly have slots, and a last from -1 to the end of them."""
    if edge is not None:
        has_slots, last = edge % 2 == 0, ID_LIST_LASTS[edge // 2]
    else:
        has_slots, last = rng.random() < 0.9, rng.randrange(-1, ID_LIST_SLOTS) & M32
    slots = 0
    if has_slots:
        words = [0 if rng.random() < 0.2 else rng.getrandbits(32) for _ in range(2 * ID_LIST_SLOTS)]
        slots = lay.place(4 * len(words), 0)
        st.write(slots, b"".join(w.to_bytes(4, "little") for w in words))
    data = Sparse(0x1C)
    data[0x04:0x08] = slots.to_bytes(4, "little")
    data[0x10:0x14] = last.to_bytes(4, "little")
    data[0x18:0x1C] = (M32 if rng.random() < 0.9 else rng.getrandbits(32)).to_bytes(4, "little")
    a = lay.place(len(data), 0)
    st.write(a, data)
    return a


# The game's victory conditions (game.h's unknown_340, the GAME section's
# from cities to eliminate on, docs/re/bic.md): the stock rules' values.
GAME_VICTORY_CONDITIONS, VICTORY_CONDITIONS = 0x340, (1, 20000, 100000, 66, 66, 10, 10, 5, 100, 25, 1000)


def game_object(rng: random.Random, lay: Layout, st) -> int:
    """A game object (game): random bytes, but for its arrays of GAME_ARRAY
    random dwords each and its victory conditions, the stock rules' or now
    and then others of the real games'."""
    data = Sparse(GAME_SIZE)
    for off in GAME_ARRAYS:
        data[off:off + 4] = lay.place(4 * GAME_ARRAY, 0).to_bytes(4, "little")
    for i, v in enumerate(VICTORY_CONDITIONS):
        data.pack_into("<i", GAME_VICTORY_CONDITIONS + 4 * i,
                       v if rng.random() < 0.8 else rng.choice((0, 1, 5, 10, 25, 100, 1000)))
    a = lay.place(GAME_SIZE, 0)
    st.write(a, data)
    return a


def history_object(rng: random.Random, lay: Layout, st, edge: int | None) -> int:
    """The history (history): random bytes, but for its list of turns,
    none (edge 0) or a few of random bytes (edge 1), each the next's, the
    last's next null."""
    data = Sparse(HISTORY_SIZE)
    n = (0, rng.randrange(1, 4))[edge] if edge is not None else rng.choice((0, 1, 2, 3))
    turns = [lay.place(HISTORY_TURN_SIZE, 0) for _ in range(n)]
    for i, t in enumerate(turns):
        st.write(t + 4, (turns[i + 1] if i + 1 < n else 0).to_bytes(4, "little"))
    # Its count of turns and the players they have counted, which a turn's
    # addition adds to, and its top cities, which their ranking sets.
    data[0x1C:0x20] = (n + rng.choice((0, 0, 5, 100))).to_bytes(4, "little")
    data[0x20:0x24] = (rng.getrandbits(8) << 1 if n else 0).to_bytes(4, "little")
    data[0x2C:0x40] = b"".join(rng.choice((-1, 0, 1, 2)).to_bytes(4, "little", signed=True) for _ in range(5))
    data[0x24:0x28] = (turns[0] if turns else 0).to_bytes(4, "little")
    data[0x28:0x2c] = (turns[-1] if turns else 0).to_bytes(4, "little")
    a = lay.place(HISTORY_SIZE, 0)
    st.write(a, data)
    return a


def trade_net_object(rng: random.Random, lay: Layout, st) -> int:
    """The trade network (trade-net): random bytes, and as its connections
    of the first TRADE_CITIES cities, mostly none, a player's bit or two, or
    random bits."""
    data = Sparse(TRADE_NET_SIZE)
    for row in range(TRADE_CITIES):
        for column in range(TRADE_CITIES):
            r = rng.random()
            v = 0 if r < 0.4 else 1 << rng.randrange(32) | 1 << rng.randrange(32) if r < 0.9 else \
                rng.getrandbits(32)
            off = TRADE_CONNECTIONS + 4 * (512 * row + column)
            data[off:off + 4] = v.to_bytes(4, "little")
    a = lay.place(TRADE_NET_SIZE, 0)
    st.write(a, data)
    return a


def trade_city_object(rng: random.Random, lay: Layout, st) -> int:
    """A city (trade-city): random bytes, but its id, one of TRADE_CITIES,
    and its owner, mostly a player's index."""
    data = Sparse(TRADE_CITY_SIZE)
    data[TRADE_CITY_ID:TRADE_CITY_ID + 4] = rng.randrange(TRADE_CITIES).to_bytes(4, "little")
    data[TRADE_CITY_OWNER] = rng.randrange(32) if rng.random() < 0.9 else rng.randrange(256)
    a = lay.place(TRADE_CITY_SIZE, 0)
    st.write(a, data)
    return a


def map_tiles_object(rng: random.Random, lay: Layout, st, edge: int | None, k: Kind,
                     guests: dict[str, Snippet]) -> tuple[Sparse, int, int, int]:
    """A map whose tiles' vtable holds the callbacks of `k` (map-tiles), as
    map_object's: of MAP_TILES_EDGES[edge]'s size or a small one, with as
    many tiles as its size gives, each one of a pool
    of world.method_tile's, and random bytes but for its tile count and
    tiles, its landmasses' count: none or a few, by
    unknown_230, or where that is 0 by unknown_228 - unknown_224 + 1, and
    its landmasses (MAP_CONTINENTS_MAX of random bytes); its own vtable has
    map_record at 0x8c, and its resources' counts are MAP_RESOURCES random
    ints or now and then null."""
    width, height = MAP_TILES_EDGES[edge] if edge is not None else \
        (map_generation.map_side(rng, 20), map_generation.map_side(rng, 20))
    count = (width >> 1) * height
    table = vtable_words(rng, k, guests)
    vtable = lay.place(4 * len(table), 0)
    st.write(vtable, b"".join(w.to_bytes(4, "little") for w in table))
    pool = []
    for _ in range(min(max(count, 1), 4)):
        tile = objects.method_tile(rng)
        objects.TILE.set(tile, "vtable", vtable)
        pool.append(lay.place(objects.TILE.size, 0))
        st.write(pool[-1], tile)
    tiles = lay.place(4 * max(count, 1), 0)
    st.write(tiles, b"".join(rng.choice(pool).to_bytes(4, "little") for _ in range(max(count, 1))))
    data = Sparse(MAP_TILES_SIZE)
    # Its other fields: those of WMAP, which its writer writes, a real
    # scenario's (real_biq) but for the size, the others 0.
    data[:MAP_TILES_SIZE] = bytes(MAP_TILES_SIZE)
    wmap = real_biq.file_records("WMAP")
    if wmap:
        body = rng.choice(wmap)
        n = int.from_bytes(body[:4], "little")
        fields = body[4 + 4 * n:]
        if n < 0x100 and len(fields) >= 0xA4:
            data[0x150:0x154] = fields[:4]
            data[0x158:0x168] = fields[8:0x18]
            data[0x16C:0x1F4] = fields[0x1C:0xA4]
    data[MAP_TILE_COUNT:MAP_TILE_COUNT + 2] = count.to_bytes(2, "little")
    data[MAP_TILES:MAP_TILES + 4] = tiles.to_bytes(4, "little")
    data[MAP_WIDTH:MAP_WIDTH + 4] = (width & M32).to_bytes(4, "little")
    data[MAP_HEIGHT:MAP_HEIGHT + 4] = (height & M32).to_bytes(4, "little")
    # The landmasses' range as the game's maps have it, from 0 or none
    # (-1), and no more than the map's landmasses below.
    low = 0
    high = rng.randrange(-1, MAP_CONTINENTS_MAX)
    landmasses = 0 if rng.random() < 0.6 else rng.choice((1, 2, 3))
    data[MAP_LANDMASS_LOW:MAP_LANDMASS_LOW + 4] = low.to_bytes(4, "little")
    data[MAP_LANDMASS_HIGH:MAP_LANDMASS_HIGH + 4] = (high & M32).to_bytes(4, "little")
    data[MAP_LANDMASS_COUNT:MAP_LANDMASS_COUNT + 2] = landmasses.to_bytes(2, "little")
    # The map's vtable is its slot 0x8c alone: the data region has no room
    # for the slots below it, which nothing reads.
    slot = lay.place(4, 0)
    st.write(slot, guests["map_record"].entry.to_bytes(4, "little"))
    own = slot - 0x8C
    # The resources' counts and the landmasses: any, as their writers write
    # them.
    counts = 0 if rng.random() < 0.2 else lay.place(4 * MAP_RESOURCES, 0)
    if counts:
        st.write(counts, rng.randbytes(4 * MAP_RESOURCES))
    continents = lay.place(MAP_CONTINENT_SIZE * MAP_CONTINENTS_MAX, 0)
    st.write(continents, rng.randbytes(MAP_CONTINENT_SIZE * MAP_CONTINENTS_MAX))
    for off, v in ((0, own), (MAP_RESOURCE_COUNTS, counts), (MAP_CONTINENTS, continents)):
        data[off:off + 4] = v.to_bytes(4, "little")
    return data, width, height, count


def map_world_object(rng: random.Random, lay: Layout, st, edge: int | None, guests: dict[str, Snippet],
                     places: dict[str, int], ctx: dict) -> tuple[Sparse, int, int, int]:
    """A world's map, as map_object's: WORLD_MAP_EDGES[edge] or a random small
    one, with as many tiles as its size gives, each one of a pool of tiles
    (world.world_tile) whose vtable holds the copies of the game's methods
    of world.TILE_WORLD_SLOTS and the guests tile_overlays, tile_terrain_type and those of a building
    and the owners of its city and building; and the dummy tile,
    which the lookups give off the map, such a tile too. ctx["world-map"] has its size, tiles and pool,
    for the units' worlds (unit_queries.py)."""
    if edge is not None:
        width, height, flags = WORLD_MAP_EDGES[edge]
    else:
        width, height, flags = map_generation.map_side(rng), map_generation.map_side(rng), rng.randrange(4)
    count = (width >> 1) * height
    # The other slots are the driver's fill, which a call through faults.
    words: dict[int, int] = {}
    for slot, name in objects.TILE_WORLD_SLOTS.items():
        words[slot] = guests[f"copy:{name}"].entry
    words[objects.TILE_OVERLAYS_SLOT] = guests["tile_overlays"].entry
    words[objects.TILE_TERRAIN_TYPE_SLOT] = guests["tile_terrain_type"].entry
    # set_flags, which a city's pollution calls, and clear_flags, a callback
    # whose calls the call log has; and so the setters of the tile's
    # building, camp's tribe, resource and city, which the buildings'
    # removals, a camp's capture, a hut's gold and a new city call.
    words[objects.TILE_SET_FLAGS_SLOT] = guests["thiscall4"].entry
    words[objects.TILE_CLEAR_FLAGS_SLOT] = guests["thiscall4"].entry
    for slot in objects.TILE_SETTER_SLOTS:
        words[slot] = guests["thiscall1"].entry
    words[objects.TILE_TERRAIN_RULE_SLOT] = guests["tile_terrain_rule"].entry
    words[objects.TILE_TERRAIN_RULE_74_SLOT] = guests["tile_terrain_rule"].entry
    words[objects.TILE_SET_TERRAIN_SLOT] = guests["tile_set_terrain"].entry
    for slot, name in ((objects.TILE_HAS_BUILDING_SLOT, "tile_has_building_guest"),
                       (objects.TILE_CITY_OWNER_SLOT, "tile_city_owner_guest"),
                       (objects.TILE_BUILDING_OWNER_SLOT, "tile_building_owner_guest")):
        words[slot] = guests[name].entry
    vtable = lay.place(4 * objects.TILE_SLOTS, 0)
    table = Sparse(4 * objects.TILE_SLOTS)
    for slot, w in words.items():
        table[slot:slot + 4] = w.to_bytes(4, "little")
    st.write(vtable, table)
    pool = []
    for _ in range(min(count, objects.TILE_POOL)):
        pool.append(lay.place(objects.TILE.size, 0))
        st.write(pool[-1], objects.world_tile(rng, vtable))
    tiles = lay.place(4 * count, 0)
    by_index = [rng.choice(pool) for _ in range(count)]
    st.write(tiles, b"".join(t.to_bytes(4, "little") for t in by_index))
    st.write(places["dummy_tile"], objects.world_tile(rng, vtable))
    ctx["world-map"] = {"width": width, "height": height, "flags": flags, "tiles": by_index, "pool": pool,
                        "array": tiles,
                        "dummy": places["dummy_tile"], "vtable": vtable}
    data = Sparse(MAP_SIZE)
    for off, v, size in ((MAP_TILE_COUNT, count, 2), (MAP_TILES, tiles, 4), (MAP_HEIGHT, height, 4),
                         (MAP_WIDTH, width, 4), (MAP_WRAP, flags, 4)):
        data[off:off + size] = v.to_bytes(size, "little")
    # Its seed, which the renderers vary the art by, in the real games'
    # range: from the tiles' place, so that the other draws stay as they were.
    data[MAP_SEED:MAP_SEED + 4] = (tiles * 0x9E3779B1 % 187637349).to_bytes(4, "little")
    # And its world size, a WSIZ index of the five (city_turn.py).
    data[MAP_WORLD_SIZE:MAP_WORLD_SIZE + 4] = rng.randrange(5).to_bytes(4, "little")
    return data, width, height, count


def coordinate(rng: random.Random, size: int, edge: int | None, off: int = 0) -> int:
    """A coordinate on a map `size` tiles across (its width or height): on
    the map, as the game's callers pass them (the record of real games has
    no other, ranges.py), its edges and middle among the edge cases; with
    `off` 1 (map-x:off), of a function that the game also calls off the map
    (a neighbour of an edge tile to wrap, a test of the bounds), one on the
    map or a few tiles off it; with `off` 2 (map-x:none), of one whose
    callers pass -1 for none, on the map or -1."""
    on = [v for v in (0, 1, size - 1, size // 2) if 0 <= v < size] or [0]
    if off == 2:
        edges = on + [M32]
        return edges[edge % len(edges)] if edge is not None else \
            rng.randrange(max(size, 1)) if rng.random() < 0.85 else M32
    if not off:
        return on[edge % len(on)] if edge is not None else rng.randrange(max(size, 1))
    edges = [v & M32 for v in (-1, 0, 1, size - 1, size, size + 1, size // 2, -2)]
    if edge is not None:
        return edges[edge % len(edges)]
    return rng.randrange(-3, max(size, 0) + 3) & M32 if rng.random() < 0.85 else rng.choice(edges)


def tile_index(rng: random.Random, count: int, edge: int | None, off: int = 0) -> int:
    """An index of a map's tiles, as coordinate(): one of them, with `off`
    1 one of them or just past either end, with 2 one of them or -1."""
    on = [v for v in (0, 1, count - 1, count // 2) if 0 <= v < count] or [0]
    if off == 2:
        edges = on + [M32]
        return edges[edge % len(edges)] if edge is not None else \
            rng.randrange(max(count, 1)) if rng.random() < 0.85 else M32
    if not off:
        return on[edge % len(on)] if edge is not None else rng.randrange(max(count, 1))
    edges = [v & M32 for v in (-1, 0, 1, count - 1, count, count + 1)]
    if edge is not None:
        return edges[edge % len(edges)]
    return rng.randrange(-2, count + 3) & M32 if rng.random() < 0.85 else rng.choice(edges)


def arena_object(rng: random.Random, lay: Layout, st, edge: int | None) -> tuple[int, int]:
    """An arena placed in the data region, and its free bytes (signed):
    ARENA_EDGES[edge], or a random arena, mostly one whose growths the stubs'
    heap can give, with some of its buffer free."""
    if edge is not None:
        size, free, flags = ARENA_EDGES[edge]
        free = signed(free)
    else:
        size = rng.randrange(HEAP_SIZE) if rng.random() < 0.9 else rng.getrandbits(32)
        free = rng.randrange(-0x10, min(size, HEAP_SIZE) + 1)
        flags = rng.randrange(0x100) & ~1 | (rng.random() < 0.2)
    data = Sparse(ARENA_SIZE)
    buffer = rng.getrandbits(32) if size else 0
    # Its next free byte, the buffer's after the bytes in use (0x00607970
    # hands it out and moves it on).
    used = buffer + (size - free) & M32
    for off, v, n in ((ARENA_FLAGS, flags, 1), (ARENA_BUFFER, buffer, 4), (ARENA_NEXT, used, 4),
                      (ARENA_BYTES, size & M32, 4), (ARENA_FREE, free & M32, 4)):
        data[off:off + n] = v.to_bytes(n, "little")
    a = lay.place(ARENA_SIZE, 0)
    st.write(a, data)
    return a, free


def arena_size(rng: random.Random, free: int, edge: int | None) -> int:
    """A size asked of an arena with `free` bytes free: the edge'th of the
    edge cases around it in an edge state, or mostly one around it."""
    edges = [v & M32 for v in (0, 1, free - 1, free, free + 1, free + ARENA_GROWTH, free + ARENA_GROWTH + 1,
                               free + 4 * ARENA_GROWTH, -(1 << 31), (1 << 31) - 1, -1)]
    if edge is not None:
        return edges[edge]
    r = rng.random()
    if r < 0.7:
        return free + rng.randrange(-4, 3 * ARENA_GROWTH) & M32
    return rng.randrange(0x40) if r < 0.85 else rng.getrandbits(32)


def dataio_object(rng: random.Random, lay: Layout, st, edge: int | None,
                  record_edges: list[int | None]) -> tuple[int, list[int]]:
    """A DataIO object placed in the data region, with its block, and a
    record of its for each of `record_edges`: DATAIO_EDGES[edge] and
    RECORD_EDGES[record edge], or random ones. Each record has room for the
    object's block, and in some random states the first overlaps the
    block."""
    if edge is not None:
        size, has_block = DATAIO_EDGES[edge]
    else:
        r = rng.random()
        size = rng.randrange(1, 0x100) if r < 0.7 else rng.randrange(0x100, DATAIO_BLOCK_MAX + 1) if r < 0.8 else \
            0 if r < 0.9 else rng.randrange(0x80000000, 1 << 32)
        has_block = rng.random() >= 0.1
    fourcc = rng.getrandbits(32)
    # What a block of the size holds, and what a record of it copies.
    n = signed(size) if 0 < signed(size) <= DATAIO_BLOCK_MAX else 0
    sizes, fourccs = [], []
    for e in record_edges:
        if e is not None:
            how, v, change = RECORD_EDGES[e]
            rsize = v if how == "abs" else max(0, n + v)
        else:
            change = 0 if rng.random() < 0.8 else rng.choice((0x01, 0x80, 0x0100, 0x01000000, rng.getrandbits(32)))
            r = rng.random()
            rsize = n if r < 0.6 else rng.choice((0, 1, max(0, n - 1), n + 1, rng.randrange(2 * n + 9), 0x7FFFFFFF))
        sizes.append(rsize)
        fourccs.append(fourcc ^ change)
    overlap = edge is None and record_edges and rng.random() < 0.25
    # The block's bytes and the records' but their headers are the driver's
    # fill.
    records = []
    if overlap:
        # One region that holds the block and the first record, each at an
        # offset of its own, so that they overlap either way.
        region = lay.place(RECORD_HEADER + n + 24, 0)
        # Half of them with the block 1 to 4 bytes above the record's
        # bytes, which a copy that is not forwards gets wrong.
        records.append(region + rng.randrange(17))
        block = records[0] + RECORD_HEADER + rng.randrange(1, 5) if rng.random() < 0.5 else \
            region + rng.randrange(RECORD_HEADER + 17)
    else:
        block = lay.place(max(n, 1), rng.randrange(4))
    for _ in range(len(records), len(record_edges)):
        room = RECORD_HEADER + n + rng.randrange(9)
        end = DATA_END - rng.randrange(4) if edge is None and rng.random() < 0.25 else None
        records.append(lay.place(room, rng.randrange(4), end=end))
    for a, rsize, rfourcc in zip(records, sizes, fourccs):
        st.write(a, rfourcc.to_bytes(4, "little") + rsize.to_bytes(4, "little"))
    data = Sparse(DATAIO_SIZE)
    for off, v in ((DATAIO_FOURCC, fourcc), (DATAIO_BYTES, size), (DATAIO_BEGIN, block if has_block else 0)):
        data[off:off + 4] = v.to_bytes(4, "little")
    obj = lay.place(DATAIO_SIZE, 0)
    st.write(obj, data)
    return obj, records


def tile_io_object(rng: random.Random, lay: Layout, st, k: Kind, guests: dict[str, Snippet], edge: int | None,
                   record_edges: list[int | None]) -> tuple[int, list[int]]:
    """A tile (world.TILE) placed in the data region, with the callbacks of
    `k` in its vtable, and the address of its DataIO; and its four records
    for each of `record_edges` (TILE_RECORD_EDGES, or random ones), one
    after the other with room after them."""
    t = objects.TILE
    data = objects.random_object(rng, t)
    has_effect = edge == 1 if edge is not None else rng.random() < 0.5
    # An effect on it is an object of the tile effects' (map.h), which the
    # record's read passes to their removal, a stub.
    t.set(data, "effect", lay.place(0x20, 0) if has_effect else 0)
    fourcc = objects.TILE_FOURCC if rng.random() < 0.8 else rng.getrandbits(32)
    t.set(data, "io", fourcc, objects.DATAIO.offset("fourcc") // 4)
    vtable = lay.place(4 * len(words := vtable_words(rng, k, guests)), 0)
    st.write(vtable, b"".join(w.to_bytes(4, "little") for w in words))
    t.set(data, "vtable", vtable)
    obj = lay.place(t.size, 0)
    st.write(obj, data)
    records = []
    for e in record_edges:
        if e is not None:
            version, changed, delta, other, gap = TILE_RECORD_EDGES[e]
        else:
            version = 6 if rng.random() < 0.7 else rng.choice((0, 2, 3, 4, 5, 7, -1, rng.getrandbits(8)))
            changed = rng.randrange(4) if rng.random() < 0.15 else None
            delta = rng.choice((-1, 1, "empty", rng.randrange(-4, 9)))
            other = rng.randrange(4) if rng.random() < 0.1 else None
            gap = rng.random() < 0.3
        # Each block's header and the record version: the bodies, a gap and
        # the room after them are the driver's fill.
        parts, at = [], 0
        for n, (_, size) in enumerate(objects.TILE_BLOCKS):
            if n == 3 and gap:
                at += 12
            if n == changed:
                size = 0 if delta == "empty" else max(0, size + delta)
            parts.append((at, (fourcc ^ (rng.getrandbits(32) | 1 if n == other else 0)).to_bytes(4, "little")
                          + size.to_bytes(4, "little")))
            if n == 0 and size > 0x1C:
                parts.append((at + 8 + 0x1C, bytes([version & 0xFF])))
            at += 8 + size
        out = Sparse(at + 16)
        for o, b in parts:
            out[o:o + len(b)] = b
        records.append(lay.place(len(out), rng.randrange(4)))
        st.write(records[-1], out)
    return obj + objects.TILE_IO, records


def one_of(rng: random.Random, k: Kind, edge: int | None, other: list[int] = ()) -> int:
    """A value of a one-of kind: its edge-th, or mostly one of them, else
    (one-of, not only-of) one of `other`, the values outside them that real
    games pass (ranges.recorded_outside)."""
    if edge is not None:
        return k.values[edge]
    return rng.choice(k.values) if k.n or not other or rng.random() < 0.9 else rng.choice(other) & M32


def unit_object(rng: random.Random, lay: Layout, st, k: Kind, guests: dict[str, Snippet], edge: int | None,
                record_edges: list[int | None], unit_list: tuple[int, int] | None) -> tuple[int, list[int]]:
    """A unit (world.unit_object) with the callbacks of `k` in its
    escorters' vtable, its records, and escorters in the unit list whose
    slots and last are `unit_list`."""
    return objects.unit_object(rng, lay.place, st.write, vtable_words(rng, k, guests), edge, record_edges,
                               unit_list)


def result(rng: random.Random) -> int:
    """A guest function's result: an edge value, a small number or any."""
    r = rng.random()
    return rng.choice(RESULT_EDGES) if r < 0.3 else rng.randrange(13) if r < 0.7 else rng.getrandbits(32)


def arg_addr(k: int) -> int:
    """Stack argument k (from 1) at the called function's entry."""
    return ESP0 - T.ESP_SHIFT + 4 * k


def sealed(fn, info):
    """function_info's copy of `fn`, with a jump to itself after it if it
    ends in a call that does not return (ExitProcess, _exit), where the CFG
    ends: the tester's lifter does not know that the call does not return,
    and would lift on into the padding after the copy (a ret would pop what
    the call's arguments left). Neither side gets there."""
    if info is None:
        return None
    lo, raw = info[0], info[1]
    if any(b.kind == "noret" and b.last.next == lo + len(raw) for b in fn.blocks.values()):
        return (lo, raw + b"\xeb\xfe") + tuple(info[2:])
    return info


# GOG's install root and Play the World's folder, as GOG's installer leaves
# them in the registry and the HLE answers (hle/src/services.cpp): the
# platform's install root (platform/vfs.h).
INSTALL_PATHS = (b"C:\\Civ3", b"C:\\Civ3\\civ3PTW")


def registry(places: dict[str, int]) -> dict[str, Guest]:
    """The stubs of the registry as the HLE answers GOG's reads of its
    folders: any key opens, as the key's name (the relocated string the
    copies push), and Install_Path is the install root under the key of
    Civilization III and Play the World's folder under any other, with
    RegQueryValueExA's sizes and ERROR_MORE_DATA. Not logged: the
    hand-written folders ask the platform."""
    def query(path: bytes, done: int) -> list[str]:
        n = len(path) + 1
        return ["mov eax, dword ptr [esp+24]", "test eax, eax", f"jz {done}1f", "mov dword ptr [eax], 1",
                f"{done}1:", "xor ecx, ecx", "mov eax, dword ptr [esp+32]", "test eax, eax", f"jz {done}2f",
                "mov ecx, dword ptr [eax]", f"mov dword ptr [eax], {n}",
                f"{done}2:", "xor eax, eax", "mov edi, dword ptr [esp+28]", "test edi, edi", "jz 9f",
                "mov eax, 234", f"cmp ecx, {n}", "jb 9f"] + \
            [f"mov byte ptr [edi+{i}], {b:#x}" for i, b in enumerate(path + b"\0")] + ["xor eax, eax", "jmp 9f"]
    civ3 = places.get("registry_civ3_key", 0)
    return {
        "RegOpenKeyExA": Guest(5, ("mov eax, dword ptr [esp+8]", "mov ecx, dword ptr [esp+20]",
                                   "mov dword ptr [ecx], eax", "xor eax, eax", "ret 20"), recorded=False),
        "RegQueryValueExA": Guest(6, tuple(["push esi", "push edi", f"cmp dword ptr [esp+12], {civ3:#x}", "jne 8f"]
                                           + query(INSTALL_PATHS[0], 6) + ["8:"] + query(INSTALL_PATHS[1], 7)
                                           + ["9:", "pop edi", "pop esi", "ret 24"]), recorded=False),
        "RegCloseKey": Guest(1, ("xor eax, eax", "ret 4"), recorded=False),
    }


def import_stubs(ov, places: dict[str, int]) -> dict[str, Guest]:
    """The import stubs of `ov`'s tests, by import name, with `places` the
    named globals' places."""
    own = {n: g if isinstance(g, Guest) else g(places) for n, g in TEST_IMPORT_STUBS.get(ov.name, {}).items()}
    return IMPORT_STUBS | own


def import_calls(prog, ov, funcs: list[int]) -> dict[int, str]:
    """The IAT slots that `funcs` read, with the imports' names: calls
    through them (`call [slot]`), tail jumps to them (`jmp [slot]`,
    getSystemCP's) and loads of an import's address to call it through a
    register (`mov esi, [slot]; call esi`). Other indirect calls reach what
    the states point them to: callbacks, or nothing, and so do tail jumps
    through a pointer in an object (`jmp [edx+0x114]`, a vtable's slot).
    Switch tables are copied with their function (gen_funcs.function_info);
    other indirect jumps (through a global) would need the rest of the
    game."""
    out = {}
    for f in funcs:
        for b in prog.functions[f].blocks.values():
            for ins in b.insns:
                i = ins.i
                to_import = i.op0_kind == ix.OpKind.MEMORY and i.memory_base == i.memory_index == ix.Register.NONE \
                    and (i.memory_displacement & M32) in prog.iat
                through_object = i.op0_kind == ix.OpKind.MEMORY and i.memory_base != ix.Register.NONE
                if i.flow_control == ix.FlowControl.INDIRECT_BRANCH and not (b.kind == "jmpi" and b.switch) and \
                        not to_import and not through_object:
                    raise RuntimeError(f"override {ov.name}: the tester cannot copy {f:08x} "
                                       f"(indirect jump at {ins.ip:08x})")
                for k in range(i.op_count):
                    if i.op_kind(k) != ix.OpKind.MEMORY or i.memory_base != ix.Register.NONE or \
                            i.memory_index != ix.Register.NONE or i.memory_segment == ix.Register.FS:
                        continue
                    imp = prog.iat.get(i.memory_displacement & M32)
                    if imp is None:
                        continue
                    if imp.name not in IMPORT_STUBS and imp.name not in TEST_IMPORT_STUBS.get(ov.name, {}):
                        raise RuntimeError(f"override {ov.name}: {f:08x} calls {imp.dll}!{imp.name}, "
                                           "which has no stub")
                    out[imp.iat] = imp.name
    return out


class ImageData:
    """The image's initialised data, as the game's memory holds it from its
    start and as the copies see it (README.md, "Reachable states"): the raw
    data of every section but code and resources, at its relocated place,
    with each of its dwords that points into the image's data relocated as
    the copies' references are (data_refs). Pointers to code stay the
    game's, as the copies' immediates do. Every overrides state starts with
    these bytes (harness.OPT_IMAGE), but where it writes others; the
    uninitialised data after a section's raw data (.bss) is the generators'
    and the fill's, which the game sets at run time. The image has no
    relocations: a dword points into the data where its value is an address
    of the data, which no number the game's data holds there is (the
    sections' aligned dwords; MSVC aligns its pointers), but for text."""

    def __init__(self, img, gnames: overrides_toml.Names | None = None):
        def data(v: int) -> bool:
            sec = img.section_of(v)
            return sec is not None and not sec.executable

        def printable(b: int) -> bool:
            return 0x20 <= b < 0x7F

        def textual(d: bytes) -> bool:
            return len(d) == 4 and all(printable(b) or not b for b in d) and sum(map(printable, d)) >= 2

        def text(raw: bytes, o: int, v: int) -> bool:
            # A string's last three letters and its NUL ("ion\0" is
            # 0x006e6f69) look like an address of the data: such a dword is
            # text inside a string, or among other strings, or where it is
            # no address MSVC gives the data it points to (all aligned).
            return all(printable(b) for b in raw[o:o + 3]) and \
                (o > 0 and printable(raw[o - 1]) or textual(raw[o - 4:o]) or textual(raw[o + 4:o + 8]) or v % 4)

        self.spans: list[tuple[int, bytes]] = []  # (game address, bytes as relocated)
        for sec in img.sections:
            if sec.executable or sec.name == ".rsrc" or not sec.raw_size:
                continue
            raw = bytearray(img.read(sec.va, min(sec.raw_size, sec.vsize)))
            orig = bytes(raw)
            for o in range(0, len(raw) - 3, 4):
                v = int.from_bytes(orig[o:o + 4], "little")
                if data(v) and not text(orig, o, v):
                    raw[o:o + 4] = game_place(v).to_bytes(4, "little")
            self.spans.append((sec.va, bytes(raw)))
        # The uninitialised globals that the game never writes hold the
        # loader's zeros for good.
        for name, upto in UNWRITTEN if gnames is not None else ():
            a, end = gnames.globals[name], gnames.globals[upto]
            if any(lo < end and a < lo + len(d) for lo, d in self.spans) or not a < end <= a + 0x10:
                raise RuntimeError(f"UNWRITTEN's {name} up to {upto} is not a few bytes of the uninitialised data")
            self.spans.append((a, bytes(end - a)))
        self.img = img

    def read(self, va: int, n: int) -> bytes:
        """The game's bytes at [va, va + n) as the states start with them:
        relocated where the data is initialised, the image's (zeros, for the
        uninitialised data) elsewhere."""
        out = bytearray(self.img.read(va, n))
        for a, data in self.spans:
            lo, hi = max(a, va), min(a + len(data), va + n)
            if lo < hi:
                out[lo - va:hi - va] = data[lo - a:hi - a]
        return bytes(out)

    def placed(self) -> list[tuple[int, bytes]]:
        """The spans at their places in the tester (harness.Build.image)."""
        return [(game_place(a), data) for a, data in self.spans]


# Globals of the image's uninitialised data that the game's code never
# writes, which keep the loader's zeros (ImageData): each from its start up
# to the next global, with its evidence.
UNWRITTEN = (
    # The empty string: each of its 64 references (each release's) loads
    # its address as a string to read: the source of strcpy (Steam
    # 0x00669a90) and of the string setters, strlen's repne scasb, and the
    # C runtime's CompareStringA and LCMapStringA arguments; none writes it.
    # No instruction references the seven bytes after it, before
    # advisor_words, which strcpy's dword reads load with it.
    ("ansi_empty", "advisor_words"),
)


def image_data(game_dir: str) -> list[tuple[int, bytes]]:
    """The image's initialised data at its places in the tester, which the
    overrides suite's states start from (harness.Build.image)."""
    _, img, _ = next(p for p in game_programs(game_dir) if p[0] == EXE)
    return ImageData(img, game_names(game_release(game_dir), img)).placed()


class Relocation:
    """Where the tester keeps the game's data: each address of the image at
    harness.game_place's, a fixed distance from the game's, so that every
    address keeps its distance from every other: code reaches a field from
    its object's address (`scenario + 0x878`, the BLDG count), a table's
    end from its start, and the import table's slots from one another, as
    well as by the fields' own addresses."""

    def __init__(self, img=None):
        if img is not None and (img.base != IMAGE_BASE or img.size > ABS_SIZE):
            raise RuntimeError(f"the image at {img.base:08x} of {img.size:#x} bytes does not fit the tester's "
                               f"place of {ABS_SIZE:#x} bytes for one at {IMAGE_BASE:08x}")

    def __call__(self, a: int) -> int:
        return game_place(a)


MASKS = frozenset((ix.Mnemonic.AND, ix.Mnemonic.OR, ix.Mnemonic.XOR, ix.Mnemonic.TEST))

def selects(img, i: ix.Instruction) -> bool:
    """Whether `i` is `and r, imm` with r 0 or -1 from an `sbb r, r` before
    it (and a `not` of it, which keeps it so), so that it gives imm or 0
    (`cond ? &g : 0`): in the instructions that lead up to it, decoded from
    any of the 32 bytes before it from which the decoding lands on it, with
    no jump, call or return after the `sbb` and nothing else writing r in
    between. The compiler moves other code in between."""
    if i.mnemonic != ix.Mnemonic.AND or i.op0_kind != ix.OpKind.REGISTER:
        return False
    r = i.op0_register
    info = ix.InstructionInfoFactory()
    writes = (ix.OpAccess.WRITE, ix.OpAccess.READ_WRITE, ix.OpAccess.COND_WRITE, ix.OpAccess.READ_COND_WRITE)

    def from_sbb(chain: list[ix.Instruction]) -> bool:
        for x in reversed(chain):
            if x.flow_control != ix.FlowControl.NEXT:
                return False
            if x.op_count and x.op0_kind == ix.OpKind.REGISTER and x.op0_register == r:
                if x.mnemonic == ix.Mnemonic.SBB and x.op1_kind == ix.OpKind.REGISTER and x.op1_register == r:
                    return True
                if x.mnemonic == ix.Mnemonic.NOT:
                    continue
            if any(u.register == r and u.access in writes for u in info.info(x).used_registers()):
                return False
        return False

    for back in range(32, 0, -1):
        if not img.contains(i.ip - back):
            continue
        chain = list(ix.Decoder(32, img.read(i.ip - back, back), ip=i.ip - back))
        if chain and chain[-1].next_ip == i.ip and all(x.code != ix.Code.INVALID for x in chain) and from_sbb(chain):
            return True
    return False


def data_refs(img, i: ix.Instruction, constants: tuple[int, ...] = ()) -> tuple[list[int], list[int]]:
    """The game addresses in `i` that a copy relocates: memory displacements
    and 32-bit immediates. Absolute memory operands are relocated as in
    gen_funcs, and so is any other reference into the image's data
    (sections that are not code): a displacement next to registers (a
    table) or an immediate (an address taken), but for the immediates that
    the override's `constants` say are numbers, and those of the logical
    instructions, which are masks (popup_show's flag 0x800000 is no
    address, though the image's data holds it), but an `and` that selects
    its immediate or 0 by the `sbb r, r` before it (`cond ? &g : 0`)."""
    def data(a: int) -> bool:
        sec = img.section_of(a)
        return sec is not None and not sec.executable

    disps, imms = [], []
    for k in range(i.op_count):
        kind = i.op_kind(k)
        if kind == ix.OpKind.MEMORY and i.memory_segment != ix.Register.FS:
            d = i.memory_displacement & M32
            if i.memory_base == i.memory_index == ix.Register.NONE and i.mnemonic != ix.Mnemonic.LEA or data(d):
                disps.append(d)
        elif kind == ix.OpKind.IMMEDIATE32 and data(i.immediate32) and i.immediate32 not in constants \
                and (i.mnemonic not in MASKS or selects(img, i)):
            imms.append(i.immediate32)
    return disps, imms


def relocate(img, i: ix.Instruction, raw: bytes, relocated: Relocation,
             constants: tuple[int, ...] = (), image: ImageData | None = None) -> tuple[bytes, dict[int, bytes]]:
    """function_info's relocation for the copies (data_refs): the bytes of
    `i` with its references relocated, and the game's initial values of the
    globals it reads absolutely, as `image` holds them."""
    disps, imms = data_refs(img, i, constants)
    if not disps and not imms:
        return raw, {}
    i = ix.Decoder(32, raw, ip=i.ip).decode()  # a copy: the program's instruction stays
    init = {}
    if disps:
        d = disps[0]
        if i.memory_base == i.memory_index == ix.Register.NONE and img.contains(d):
            init[relocated(d)] = (image or img).read(d, max(ix.MemorySizeExt.size(i.memory_size), 4))
        i.memory_displacement = relocated(d)
    if imms:
        i.immediate32 = relocated(imms[0])
    enc = ix.Encoder(32)
    enc.encode(i, i.ip)
    return bytes(enc.take_buffer()), init


def import_slots(slots: dict[int, Snippet]):
    """The import stubs' entries in the relocated IAT slots."""
    def f(rng, st):
        for a, stub in slots.items():
            st.write(a, stub.entry.to_bytes(4, "little"))
    return f


def game_names(release: str, img) -> overrides_toml.Names:
    """The named globals and imports of both overrides.toml files, and the
    entries of their hand-written functions."""
    gl: dict[str, int] = {}
    im: dict[str, tuple[str, int]] = {}
    sizes: dict[str, int] = {}
    entries: dict[str, int] = {}
    for path in (TOML, TEST_TOML):
        n = overrides_toml.names(path, release, img)
        for name, a in n.globals.items():
            if (gl.setdefault(name, a), sizes.setdefault(name, n.sizes.get(name, 4))) != (a, n.sizes.get(name, 4)):
                raise ValueError(f"{path}: global {name} has another address or size than in the other "
                                 "overrides.toml")
        im |= n.imports
        entries |= n.entries
    return overrides_toml.Names(gl, im, {g: n for g, n in sizes.items() if n != 4}, entries)


def check_test_only(game: dict, test_only: dict):
    """Refuses a test-only override of a function that civ3/overrides.toml
    lists: hand-written there, or recompiled there for hand-written code to
    call, whose name would then be both the lifted copy's and the test-only
    function's."""
    for va in sorted(set(game) & set(test_only)):
        g, t = game[va], test_only[va]
        if t.recompiled:
            continue
        if g.recompiled:
            raise ValueError(f"{TEST_TOML}: [{t.name}] is [{g.name}], a recompiled function that hand-written "
                             f"code calls ({TOML}); make it hand-written there instead")
        raise ValueError(f"{TEST_TOML}: [{t.name}] is the hand-written game function [{g.name}] too; remove "
                         "its test-only override")


def generate(game_dir: str, rng: random.Random, names: list[str] | None = None, corpus: list[str] = (),
             data_dir: str | None = None):
    """The tests, the hand-written functions they need and the recompiled
    functions those call (copy label -> C++ name), which resolve() turns
    into harness.Build.lift's, the tester's civ3_names.h, with the
    relocated addresses of the named globals and imports, and the places
    of those globals and the tester's dwords that the report names. `names` limits
    them to those overrides. The dcl test (dcl.py), the flc test (flc.py) and
    the text test (text.py) also run over the compressed files, the FLC files
    and the text files under the paths of `corpus`, and keep their larger
    inputs under `data_dir`."""
    release = game_release(game_dir)
    # The real scenarios' records, which the generators take as the base of
    # theirs: read here, before the workers fork.
    real_biq.load(game_dir)
    _, img, prog = next(p for p in game_programs(game_dir) if p[0] == EXE)
    from . import front_end
    front_end.pedia_text(game_dir, data_dir)
    ch = Checker(prog, EXE, {})
    if data_dir is not None:
        bombard.keep_zeros(os.path.join(data_dir, "bombard"))
    stubs = STUBS[release]
    check_stub_pops(prog, stubs)
    # What the callers of the stubbed functions read of their results.
    reads = registers.analyze(prog, readers=False)
    check_answers(reads, stubs)
    # The C runtime's code, whose tests fail allocations and TlsSetValue now
    # and then (make_args): it handles both, and the game's code reaches
    # neither (README.md, "Reachable states").
    crt = tuple(libraries.load_areas()["crt"][release])
    # The indirect calls whose callers read the result's low byte, by
    # function: the offsets of their return addresses from its entry and
    # whether they read al alone (a bool), but
    # in the C runtime, whose callbacks (atexit's, qsort's) its own tests
    # stand for.
    read_sites: dict[int, list[tuple[int, bool]]] = {}
    for site in reads.sites:
        if site.kind != "indirect" or crt[0] <= site.caller < crt[1]:
            continue
        v = site.reads(reads.ret[site.caller])
        read = (v >> registers.VALUE_KNOWN | v >> registers.PUSH_KNOWN) & 7
        if read & 1:
            fn = prog.functions[site.caller]
            ins = next(i for b in fn.blocks.values() for i in b.insns if i.ip == site.ip)
            read_sites.setdefault(site.caller, []).append((ins.next - site.caller, read == 1))
    copies: dict[int, Snippet] = {}
    guests: dict[str, Snippet] = {}  # label -> snippet of an import stub or callback
    tests: list[Test] = []
    hand_written: dict[str, str] = {}  # override copy label -> C++ name
    named: dict[str, str] = {}  # copy label -> C++ name of a recompiled function overrides.toml names
    game, test_only = overrides_toml.load(TOML, release), overrides_toml.load(TEST_TOML, release)
    with open(KEPT) as f:
        all_kept = json.load(f)
    kept = all_kept[release]
    check_test_only(game, test_only)
    # An entry of a dropped library keeps nothing of the library's frames.
    for ov in game.values():
        if not ov.recompiled and not ov.frame and not ov.dropped:
            check_keeps(TOML, ov, kept.get(ov.name))
    recompiled = {va: ov for t in (game, test_only) for va, ov in t.items() if ov.recompiled}
    by_entry = {va: ov for t in (game, test_only) for va, ov in t.items()}
    # The hand-written functions whose addresses code pushes, as an array
    # iterator's constructor and destructor. (Recompiled ones that are pushed
    # are exception handlers, which never run.)
    pointers = frozenset(va for va, ov in by_entry.items() if not ov.recompiled)

    def pointed(fn) -> set[int]:
        return {ins.i.immediate32 for b in fn.blocks.values() for ins in b.insns
                if ins.i.mnemonic == ix.Mnemonic.PUSH and ins.len == 5 and ins.i.op_kind(0) == ix.OpKind.IMMEDIATE32
                and (ins.i.immediate32 in pointers or ins.i.immediate32 in by_game_entry)}
    noreturn = {va for va, ov in by_entry.items() if ov.noreturn}
    # Each frame-less function's kept bytes, and where its frame ends: above
    # the arguments its ret pops is its callers' memory, which they read, a
    # cdecl function's arguments among it (which it may use as variables),
    # but for those of one with dead_args.
    keeps = {va: (overrides_toml.frame_end(prog.functions[va], by_entry[va], noreturn, prog.functions), ranges)
             for va, ranges in overrides_toml.frame_keeps(game, test_only).items()}
    # A recompiled function's copy keeps what later code reads of its frame
    # (kept.json's "<release> recompiled", from the stack audit), nothing for
    # one whose frames the runs never read, as a hand-written function keeps
    # its `keeps`. One whose rets pop different sizes keeps all of it.
    read_of = {int(a, 16): tuple(tuple(x) for x in ranges)
               for a, ranges in all_kept[f"{release} recompiled"].items()}
    for va, fn in prog.functions.items():
        if va in keeps or va in by_entry and not by_entry[va].recompiled:
            continue
        try:
            keeps[va] = (4 + overrides_toml.popped(fn, noreturn), read_of.get(va, ()))
        except RecompileError:
            pass
    # Whether later code reads the frames of the functions that the game
    # stubs stand for, or of their callees, and the callee-saved registers
    # they save there (frame.Exposure): in what the stack audit found read.
    read = {va: ranges for va, (_, ranges) in keeps.items() if va not in by_entry or by_entry[va].recompiled}
    read |= {va: kept[ov.name]["frame"] for va, ov in game.items() if not ov.recompiled and ov.name in kept}
    # The test-only overrides are recompiled in the game: what the runs read
    # of their frames is the recompiled function's.
    read |= {va: read_of.get(va, ()) for va, ov in test_only.items() if not ov.recompiled}
    exposure = frame.Exposure(prog, {va: {o + k for o, n in ranges for k in range(n)} for va, ranges in read.items()},
                              noreturn | {va for va, ov in game.items() if ov.name in ENDS})
    all_names = {ov.name: va for va, ov in game.items()}
    gnames = game_names(release, img)
    # The copies take the copies of these instead of the game's (BY_GAME_ENTRY).
    by_game_entry = frozenset(gnames.entries[n] for n in BY_GAME_ENTRY if n in gnames.entries)
    # The flc test's world stubs operator new and delete, whose stubs keep
    # O_<entry>: where another test copies one of them as a root (the heap
    # test), its copy is P_<entry>, as a stubbed function's is.
    world_stubbed = {gnames.entries[n] for n in flc.stubs(release) if n in gnames.entries}
    # Globals that share an address (a table's end and the next global) keep
    # the larger size.
    sizes_at: dict[int, int] = {}
    for n, a in gnames.globals.items():
        sizes_at[a] = max(sizes_at.get(a, 0), gnames.sizes.get(n, 4))
    relocated = Relocation(img)
    image = ImageData(img, gnames)
    globals_at = {n: relocated(a) for n, a in gnames.globals.items()}
    # The hand-written functions' return addresses are the game's: the tests
    # compare them as the copies' (Test.keeps).
    header = overrides_toml.Names(globals_at, {n: (dll, relocated(a)) for n, (dll, a) in gnames.imports.items()},
                                  entries=gnames.entries)
    # The bytes of each named global and import slot (a table's extent).
    named_places = dict(sizes_at) | \
        {a: 4 for _, a in gnames.imports.values()}

    def constants(f: int) -> tuple[int, ...]:
        """The immediates of f's code that are numbers (Override.constants):
        its own override's, whichever test copies it, as the copy is made
        once for all of them."""
        return by_entry[f].constants if f in by_entry else ()

    def guest(name: str, g: Guest) -> Snippet:
        snip = guest_snippet(name, g)
        # A count that bounds its answer is a game's global, {<global>}.
        if any("{" in line for line in snip.lines):
            places = {k: f"{v:#x}" for k, v in globals_at.items()}
            snip.lines = [line.format(**places) if "{" in line else line for line in snip.lines]
        if name in guests and guests[name].lines != snip.lines:
            raise RuntimeError(f"guest {name} is not the one an earlier test made, which every test shares")
        return guests.setdefault(name, snip)

    def prepare(roots: list[int], ov, own: dict[int, tuple[str, Guest]] | None = None):
        """The functions `roots` call, copied (copies) or stubbed: (closure,
        copied, infos, imports, the import stubs by name). `own` are stubs of
        a dedicated test's own (entry -> tag and guest), of functions that only
        its tests reach, for which it sets up a world (flc.py)."""
        own = own or {}
        # A stubbed function is copied for its own tests.
        stubbed = set(stubs) - set(roots) | set(own)
        # The originals and everything they call, copied, but for the stubs.
        closure, work = [], list(reversed(roots))
        while work:
            f = work.pop()
            if f not in closure:
                closure.append(f)
                if f not in stubbed:
                    work += sorted(targets(prog.functions[f]) | pointed(prog.functions[f]))
        copied = [f for f in closure if f not in stubbed]
        imports = import_calls(prog, ov, copied)
        infos = {f: sealed(prog.functions[f], function_info(img, prog.functions[f], ch,
                                                             lambda *a, f=f: relocate(*a, relocated, constants(f), image),
                                                             COPY_MAX, frame_lea=True, pointers=by_game_entry))
                 for f in copied}
        # A function that its callers only tail-jump to returns from them
        # through their return address (Steam's sin's exits), as in the game.
        called = set(roots) | {t for f in copied for t in prog.functions[f].calls}
        for f, info in infos.items():
            if info is None or info[5] and (f in called or info[5] != "returns through another stack slot"):
                raise RuntimeError(f"override {ov.name}: the tester cannot copy {f:08x}"
                                   + (f" ({info[5]})" if info else ""))
            # The stub has the label O_<entry>; a stubbed function's own copy
            # P_<entry>, under its entry's key negated.
            key = -f if f in stubs or f in roots and f in world_stubbed else f
            if key in copies and copies[key].copy_of is None:
                # An earlier test stubbed it under the label that the
                # copy would have.
                raise RuntimeError(f"{ov.name}: copies {f:08x}, which an earlier test stubs")
            if key not in copies:
                copies[key] = copy_snippet(EXE, f, info, prefix="P" if key < 0 else "O", callees="O")
                if f in recompiled and key > 0:
                    named[copies[key].name] = f"civ3_{recompiled[f].name}"
        # Where the copies call a root that the other tests stub (realloc's
        # malloc and free), they reach its stub, as hand-written code does:
        # in the tester the stubs take the names civ3_<name>.
        reached = {t for f in copied for t in targets(prog.functions[f])}
        for f in closure:
            if f in stubbed or f in stubs and f in reached:
                name = label(EXE, f, "O")
                tag, g = own[f] if f in own else (stubs[f], GAME_STUBS[stubs[f]])
                if (problem := answer_problem(reads, f, tag, g)) is not None:
                    raise ValueError(f"override {ov.name}: its game stub of {problem} (answers.py)")
                if g.game:
                    g = dataclasses.replace(g, depth=exposure.reaches(f), saves=exposure.names(exposure.of(f)))
                stub = guest_snippet(name, g, tag=tag)
                # A stub's body names the game's globals it reads (the popup
                # constructor's object_arena, a count that bounds its answer),
                # as {<global>}.
                if any("{" in line for line in stub.lines):
                    places = {k: f"{v:#x}" for k, v in globals_at.items()}
                    stub.lines = [line.format(**places) if "{" in line else line for line in stub.lines]
                if f in copies:
                    # The copies call it by its label, hand-written code by
                    # its name: every test has the one that the first made,
                    # so a test whose own is another would run that one in a
                    # run of all the tests and its own in a run of its alone.
                    if copies[f].lines != stub.lines:
                        raise RuntimeError(f"{ov.name}: its stub of {f:08x} is not the one an earlier test has, "
                                           "which every test shares")
                    continue
                copies[f] = stub
                # Hand-written code calls the stub where the game has the
                # recompiled function, or the hand-written one, whose own
                # tests call it as civ3_tested_<name>.
                if f in by_entry:
                    named[name] = f"civ3_{by_entry[f].name}"
        # Import stubs of this test's own have labels of their own.
        own_stubs = TEST_IMPORT_STUBS.get(ov.name, {})
        stub_of = {n: guest(f"I_{ov.name}_{n}" if n in own_stubs else f"I_{n}", import_stubs(ov, globals_at)[n])
                   for n in sorted(set(imports.values()))}
        return closure, copied, infos, imports, stub_of

    for path, va, ov in [(path, va, ov) for path, t in ((TOML, game), (TEST_TOML, test_only))
                         for va, ov in sorted(t.items())
                         if not ov.recompiled and not ov.test and not ov.dropped and
                         (names is None or ov.name in names)]:
        args_ = parse_args(ov, path, globals_at)
        # printf's and scanf's table of conversions holds the copies of
        # the functions it lists (cfltcvt-table), which the code reaches
        # only through it.
        table = [all_names[n] for n in CFLTCVT_TABLE] if any(k.base == "cfltcvt-table" for _, k in args_) else []
        # A world's tiles hold copies of the game's methods in their vtable.
        tile_methods = [all_names[n] for n in objects.TILE_WORLD_SLOTS.values()] \
            if any(k.base == "map-world" for _, k in args_) else []
        # And the scenario list's name lists their item's fill and the free
        # of its name.
        list_methods = [all_names[n] for n in scenario_list.COPIED] \
            if any(k.base in scenario_list.COPYING or k.base in ui.COPYING for _, k in args_) else []
        # And the territory's map, the moves' (whose terrain changes ask it)
        # and a resource's new site's (city_turn's phase-map), its vtable's
        # lookups.
        map_methods = [all_names[n] for n in territory.COPIED] \
            if any(k.base in territory.COPYING or k.base in unit_move.FIRST or k.base in ("phase-map", "phase-map-id", "map-view")
                   for _, k in args_) \
            else []
        # And the map generation's map, its own and its tiles' methods.
        generation_methods = [all_names[n] for n in map_generation.COPIED] \
            if any(k.base in map_generation.COPYING for _, k in args_) else []
        # And the placement's map, its own and its tiles' methods.
        placement_methods = [all_names[n] for n in map_placement.COPIED] \
            if any(k.base in map_placement.COPYING for _, k in args_) else []
        # And the land terrain's map, its own and its tiles' methods.
        terrain_methods = [all_names[n] for n in map_terrain.COPIED] \
            if any(k.base in map_terrain.COPYING for _, k in args_) else []
        # And the river map's.
        river_methods = [all_names[n] for n in map_rivers.COPIED] \
            if any(k.base in map_rivers.COPYING for _, k in args_) else []
        # And a scenario's map's.
        scenario_methods = [all_names[n] for n in map_scenario.COPIED] \
            if any(k.base in map_scenario.COPYING for _, k in args_) else []
        # And a trader-screen's civilizations' name getters.
        civ_methods = [all_names[n] for n in city_turn.CIV_COPIED.values()] \
            if any(k.base in city_turn.CIV_COPYING for _, k in args_) else []
        closure, copied, infos, imports, stub_of = prepare(
            [va] + [f for f in dict.fromkeys(table + tile_methods + list_methods + map_methods + generation_methods
                                             + placement_methods + terrain_methods
                                             + river_methods + scenario_methods + civ_methods) if f != va], ov)
        stubs_ = import_stubs(ov, globals_at)
        callbacks = {g: guest(f"C_{g}", CALLBACKS[g])
                     for g in sorted({g for _, k in args_ for g in k.callbacks()}
                                     | {g for n in stub_of for g in stubs_[n].callbacks}
                                     | {g for f in closure if f in stubs for g in GAME_STUBS[stubs[f]].callbacks})}
        deps = [copies[-f if f == va and f in stubs else f] for f in closure] + list(stub_of.values()) + \
            list(callbacks.values())
        # The indirect calls of its copies whose callers read their results,
        # where a generic callback must not be reached.
        sites_table = answer_sites_table(f"A_{ov.name}", [(f, copies[-f] if -f in copies else copies[f])
                                                         for f in copied], read_sites)
        deps.append(sites_table)
        # A stubbed function that calls itself (a war's allies' wars, a
        # person's check of contact through the AI's), or a callee that calls
        # it back (the diplomacy screen's AI meeting), reaches its stub there,
        # as its hand-written code's direct call does.
        if va in stubs and va in copies and any(va in targets(prog.functions[f]) for f in copied):
            deps.append(copies[va])
        has_x87 = any(infos[f][3] for f in copied)
        clears = any(ins.i.mnemonic in X87_CLEARS for b in prog.functions[va].blocks.values() for ins in b.insns)
        init = {}
        for f in copied:
            init.update(infos[f][4])
        # The calls through the IAT read its relocated slots.
        slots = {relocated(a): stub_of[n] for a, n in imports.items()}
        # The globals' initial bytes that the kinds take from the image.
        fields = [overrides_toml.global_field(path, ov.name, g) for g, _ in ov.globals]
        for (where, k), (g, offset) in zip(args_[len(ov.args):], fields):
            a = gnames.globals[g] + offset
            if k.base == "vtable":
                n = max(o for _, o in k.guests) + 4
                if n > named_places[a]:
                    raise ValueError(f"{path}: [{ov.name}] sets {g} as a vtable of {n:#x} bytes, more than its size")
            elif k.base == "image" and k.span is None and k.strings:
                # The strings the global's dwords point to, at their
                # relocated places, as the dwords then point.
                data = bytearray(img.read(a, named_places[a]))
                for o in range(0, len(data) - 3, 4):
                    v = int.from_bytes(data[o:o + 4], "little")
                    sec = img.section_of(v)
                    if sec is None or sec.executable:
                        continue
                    text = img.read(v, min(IMAGE_MAX, sec.end - v)).split(b"\0")[0] + b"\0"
                    init[relocated(v)] = text
                    data[o:o + 4] = relocated(v).to_bytes(4, "little")
                init[where] = bytes(data)
            elif k.base == "image" and k.span is None:
                init[where] = image.read(a, named_places[a])
            elif k.base == "image":
                # The global points into the image's data, which the test
                # copies to its relocated place, and points there.
                v = int.from_bytes(img.read(a, 4), "little")
                lo, hi = v + k.span[0], v + k.span[1]
                sec = img.section_of(lo)
                if sec is None or sec.executable or img.section_of(hi - 1) is not sec:
                    raise RuntimeError(f"override {ov.name}: global {g} points to {v:08x}, which with "
                                       f"{k.text} is not data of the image")
                init[where] = relocated(v).to_bytes(4, "little")
                init[relocated(lo)] = image.read(lo, hi - lo)
        stubbed = [f for f in closure if f in stubs]
        thread = bool(stubbed or imports)
        # The game's code runs after the start-up's _mtinitlocks, which has
        # the lock table's static locks: without lock 0x11, which guards
        # the table, _lock would make the critical section of the lock it
        # takes under a lock it makes first, for ever. The C runtime's own
        # tests set the table themselves.
        if thread and not crt[0] <= va < crt[1]:
            for n in files.STATIC_LOCKS:
                slot = gnames.globals["_locktable"] + 4 * n
                init.setdefault(relocated(slot), relocated(int.from_bytes(img.read(slot, 4), "little"))
                                .to_bytes(4, "little"))
        if ov.thread and not thread:
            raise ValueError(f"{path}: [{ov.name}] sets thread fields, but it uses no thread")
        recorded = bool(stub_of or callbacks or stubbed)
        process = frozenset(part for part, users in PROCESS.items() if users & set(stub_of)) | \
            ({"files"} if any(k.base in WORLD_KINDS or k.base in rules.STREAM_KINDS or
                              k.base in ("stdio-world", "biq-stream", "section-file") or k.base in paths.WORLD or
                              k.base in saves.WORLD or k.base in autosaves.WORLD or k.base in scenario_file.WORLD or
                              k.base in hall_of_fame.WORLD or k.base in scenario_list.WORLD or
                              k.base in startup.WORLD or k.base in file_browser.WORLD
                              for _, k in args_) else set())
        copied_guests = {f"copy:{n}": copies[f] for n, f in zip(CFLTCVT_TABLE, table)} | \
            {f"copy:{n}": copies[f] for n, f in zip(objects.TILE_WORLD_SLOTS.values(), tile_methods)} | \
            {f"copy:{n}": copies[f] for n, f in zip(scenario_list.COPIED, list_methods)} | \
            {f"copy:{n}": copies[f] for n, f in zip(territory.COPIED, map_methods)} | \
            {f"copy:{n}": copies[f] for n, f in zip(map_generation.COPIED, generation_methods)} | \
            {f"copy:{n}": copies[f] for n, f in zip(map_placement.COPIED, placement_methods)} | \
            {f"copy:{n}": copies[f] for n, f in zip(map_terrain.COPIED, terrain_methods)} | \
            {f"copy:{n}": copies[f] for n, f in zip(map_rivers.COPIED, river_methods)} | \
            {f"copy:{n}": copies[f] for n, f in zip(map_scenario.COPIED, scenario_methods)} | \
            {f"copy:{n}": copies[f] for n, f in zip(city_turn.CIV_COPIED.values(), civ_methods)}
        pushed = tuple((t, copies[t]) for t in sorted({t for f in copied for t in pointed(prog.functions[f])}))
        wide = any(k.base in WIDE_KINDS for _, k in args_)
        args, enumerated = make_args(args_, thread=thread, recorded=recorded, guests=callbacks | copied_guests,
                                     process=process, places=globals_at, heap_size=ov.heap or HEAP_SIZE,
                                     pushed=pushed, wide=wide, failures=crt[0] <= va < crt[1], release=release,
                                     name="" if path == TEST_TOML else ov.name, inputs=value_ranges.inputs(ov))
        # The hand-written function's test calls a copy of its own, whose
        # entry the lifted side replaces with the hand-written function.
        own = copy_snippet(EXE, va, infos[va], prefix=f"H_{ov.name}", callees="O")
        hand_written[own.name] = f"civ3_tested_{ov.name}"
        # A wide test's stack reaches down into the deep stack below it.
        dead = (DEEP_STACK if wide else STACK,
                ESP0 - T.ESP_SHIFT + overrides_toml.frame_end(prog.functions[va], ov, noreturn, prog.functions))
        # ecx and edx are scratch, but what a function that keeps its frame
        # leaves in them can reach memory too (override.h, civ3::push), and
        # one without it keeps the parts later code reads.
        gpr = {}
        if not ov.frame:
            parts = registers.parse(ov.keeps_registers)
            parts = {ECX: parts >> 3 & 7, EDX: 7 if ov.returns == "edx:eax" else parts >> 6 & 7}
            gpr = {r: registers.part_bits(p) for r, p in parts.items() if p != 7}
            # A result in ST(0), or none, leaves nothing in eax that callers
            # read, and a bool in al or a word in ax the rest of it
            # (overrides.toml).
            if ov.returns in ("st0", "none"):
                gpr[EAX] = 0
            elif ov.returns == "al":
                gpr[EAX] = 0xFF
            elif ov.returns == "ax":
                gpr[EAX] = 0xFFFF
        x87_args = any(where in X87_ARGS for where, _ in args_)
        if not has_x87 and (ov.returns == "st0" or ov.precision != (53,) or x87_args):
            raise ValueError(f"{path}: [{ov.name}] takes or returns its result or sets a precision or rounding "
                             "for the x87, which its code does not use")
        opts = OPT_FUNC | OPT_NO_DEMAND | (OPT_X87 | OPT_NAN_ANY | OPT_FP_FILL if has_x87 else 0)
        # A test for each precision control, from the same states otherwise:
        # of the recompiled function, with the hand-written one's as its
        # variant (Test.redirect), which runs against the same runs of the
        # original. The original is called through a slot, which the
        # variant's calls take to the hand-written function's copy, the
        # address it is bound to.
        original = copies[-va if va in stubs else va]
        for bits in ov.precision:
            ret = f"R_{original.name}" + (f"_{bits}" if len(ov.precision) > 1 else "")
            snip = Snippet(["popfd"] + T.save_esp(True) +
                           [f"mov dword ptr [{hb(SLOT_CALL)}], offset {original.name}",
                            f"call dword ptr [{hb(SLOT_CALL)}]", f"{ret}:"] + T.restore_esp(True) + ["ret"])
            snip.deps = [own] + deps
            # As in gen_funcs: a few registers may be in use on entry, and C1
            # starts clear (QEMU's compares leave it alone).
            # An argument in ST(0) needs it in use.
            x87 = x87_state(int(any(where == "st0" for where, _ in args_)), 3, c1=False, exceptions=clears,
                            pc=PRECISION_CONTROL[bits]) if has_x87 else None
            gen = StateGen([globals_init(init), import_slots(slots), answer_sites_init(sites_table)], x87=x87,
                           df=False, indexed=[args])
            at = f" against {EXE}:{va:08x}" + (f" at {bits}-bit precision" if len(ov.precision) > 1 else "")
            test = Test(snip, "overrides", f"override {ov.name}", "recompiled" + at, gen,
                        masks={POPUP_ANCHOR: 0, POPUP_CHOICES_LIST: 0}, gpr_masks=dict(gpr), opts=opts,
                        nstates=enumerated + (ov.states or (WORLD_STATES if "files" in process
                                                            else RANDOM_STATES)),
                        ret_label=ret,
                        functions=tuple((EXE, f) for f in copied), state_key=f"overrides:{ov.name}",
                        dead=dead, keeps=keeps, big=wide,
                        limits=LIMITS.get(ov.name), places=globals_at,
                        sw_mask=(X87_CONDITIONS | (X87_EXCEPTIONS if clears else 0)) if has_x87 else 0)
            tests.append(dataclasses.replace(test, desc=f"civ3_{ov.name}" + at, variant_of=test,
                                             redirect=((original, own),)))
            tests.append(test)
    if names is None or "sequence" in names:
        tests += sequence_tests(game, prepare, copies, relocated, globals_at, hand_written, guest)
    if names is None or set(names) & {"dcl", *dcl.NAMES}:
        if data_dir is None:
            raise ValueError("the dcl test needs a directory for its data")
        tests += dcl.dcl_tests(game, img, gnames.globals, {n: gnames.sizes.get(n, 4) for n in gnames.globals},
                               prepare, copies, relocated, hand_written, list(corpus),
                               os.path.join(data_dir, "dcl"), keeps=keeps)
    heap_names = {ov.name for ov in game.values() if ov.test == "heap"}
    if names is None or set(names) & {"heap", *heap_names}:
        tests += heap.heap_tests(game, release, gnames.globals, prepare, copies,
                                 relocated, hand_written, guest, keeps=keeps)
    if names is None or set(names) & {"flc", *flc.NAMES}:
        if data_dir is None:
            raise ValueError("the flc test needs a directory for its data")
        tests += flc.flc_tests(game, gnames.entries, release, img, prog, prepare, copies,
                               relocated, gnames.globals, hand_written, guest, list(corpus),
                               os.path.join(data_dir, "flc"), keeps=keeps)
    if names is None or set(names) & {"text", *text_files.NAMES}:
        if data_dir is None:
            raise ValueError("the text test needs a directory for its data")
        tests += text_files.text_tests(game, release, img, prepare, copies, relocated,
                                       gnames.globals, hand_written, guest, list(corpus),
                                       os.path.join(data_dir, "text"), keeps=keeps)
    if names is None or set(names) & {"pcx", *pcx.NAMES}:
        if data_dir is None:
            raise ValueError("the pcx test needs a directory for its data")
        tests += pcx.pcx_tests(game, gnames.entries, release, img, prog, prepare, copies,
                               relocated, gnames.globals, hand_written, guest, list(corpus),
                               os.path.join(data_dir, "pcx"), keeps=keeps)
    # Where each named global and tester's dword is (start, size, name), for
    # the report.
    places = sorted([(a, gnames.sizes.get(n, 4), n) for n, a in globals_at.items()] +
                    [(a, 4, n) for a, n in TESTER_SLOTS.items()])
    # Every state starts from the image's initialised data (ImageData).
    for t in tests:
        t.opts |= OPT_IMAGE
    return tests, hand_written, named, overrides_toml.header(header, f"the tester's addresses, {release} release"), \
        places


# The tests of generate() that make several overrides' (or other code's)
# tests of their own, by group, as `names` takes them, and the sides whose
# names start their descriptions.
DEDICATED = ("sequence", "dcl", "heap", "flc", "text", "pcx")
SIDES = ("hand-written", "recompiled")


def matching(game_dir: str, pattern: re.Pattern) -> list[str]:
    """generate()'s `names` for the tests whose group or description
    `pattern` (--filter) can match, so that a filtered run makes only those
    (and maybe a few more, which the filter then drops). An override's tests
    are known by their group and descriptions before they are made; a
    dedicated test (DEDICATED) is left out only where neither its group nor
    a description can match: one starting with a side, which a pattern
    anchored to other text cannot."""
    release = game_release(game_dir)
    out = []
    for t in (overrides_toml.load(TOML, release), overrides_toml.load(TEST_TOML, release)):
        for va, ov in sorted(t.items()):
            if ov.recompiled or ov.test or ov.dropped:
                continue
            descs = [f"{who} against {EXE}:{va:08x}" + (f" at {bits}-bit precision" if len(ov.precision) > 1 else "")
                     for who in (f"civ3_{ov.name}", "recompiled") for bits in ov.precision]
            if pattern.search(f"override {ov.name}") or any(pattern.search(d) for d in descs):
                out.append(ov.name)
    prefix = literal_prefix(pattern)
    sides = prefix is None or any(f"{s} ".startswith(prefix) or prefix.startswith(f"{s} ") for s in SIDES)
    return out + [g for g in DEDICATED if pattern.search(g) or sides]


def literal_prefix(pattern: re.Pattern) -> str | None:
    """The text that every string `pattern` matches starts with, if it is
    anchored to the start, else None."""
    from re import _parser

    parsed = _parser.parse(pattern.pattern, pattern.flags)
    if parsed.state.flags & (re.IGNORECASE | re.MULTILINE | re.VERBOSE):
        return None
    items = list(parsed)
    if not items or items[0] != (_parser.AT, _parser.AT_BEGINNING):
        return None
    out = ""
    for op, arg in items[1:]:
        if op is not _parser.LITERAL:
            break
        out += chr(arg)
    return out


def root_copy(copies: dict[int, Snippet], va: int) -> Snippet:
    """The copy of a dedicated test's root `va` that its driver calls: at
    copies[-va] where `va` is a function that the other tests stub, whose
    stub is at copies[va] (generate's prepare)."""
    return copies[-va] if -va in copies else copies[va]


def closure_copies(copies: dict[int, Snippet], closure: list[int], roots: set[int]) -> list[Snippet]:
    """The copies of a dedicated test's `closure`, and of those of its
    `roots` that the other tests stub, the stubs if its copies call them:
    another test may have made a stub that these do not call, whose name
    (civ3_<name>) would then take the hand-written function's place in a
    run of all the tests but not in one of these alone."""
    out = [root_copy(copies, f) if f in roots else copies[f] for f in closure]
    named = {w for s in out for line in s.lines if not line.startswith(".byte ")
             for w in re.findall(r"[A-Za-z_]\w*", line)}
    return out + [copies[f] for f in closure if f in roots and -f in copies and f in copies
                  and copies[f].name in named]


def sequence_tests(game: dict, prepare, copies: dict[int, Snippet], relocated: Relocation,
                   places: dict[str, int], hand_written: dict[str, str], guest) -> list[Test]:
    """The call sequence's two tests (SEQUENCE), of the recompiled
    functions and of the hand-written ones (its variant), against the same
    runs of the originals, if overrides.toml lists any of its functions as
    hand-written."""
    by_name = {ov.name: (va, ov) for va, ov in game.items() if not ov.recompiled}
    seq = [n for n in SEQUENCE if n in by_name]
    if not seq:
        return []
    vas = [by_name[n][0] for n in seq]
    who = types.SimpleNamespace(name="sequence")
    closure, copied, infos, imports, stub_of = prepare(vas, who)
    if any(infos[f][3] for f in copied):
        raise RuntimeError("the call sequence's functions use the x87, which its tests do not set up")
    init = {}
    for f in copied:
        init.update(infos[f][4])
    slots = {relocated(a): stub_of[n] for a, n in imports.items()}
    note, hashing = guest("SEQ_note", SEQ_NOTE), guest("SEQ_hash", SEQ_HASH)
    args, _ = make_args([], thread=True, recorded=True, process=frozenset({"files"}), places=places,
                        heap_size=SEQ_HEAP,
                        then=lambda rng, lay, st, index, w: sequence_ops(rng, lay, st, w, seq))
    own = []
    for n, va in zip(seq, vas):
        h = copy_snippet(EXE, va, infos[va], prefix=f"S_{n}", callees="O")
        hand_written[h.name] = f"civ3_tested_{n}"
        own.append(h)
    originals = [copies[va] for va in vas]
    driver = sequence_driver("SEQ_driver", [o.name for o in originals], places)
    ret = f"R_{driver.name}"
    snip = Snippet(["popfd"] + T.save_esp(True) + [f"call {driver.name}", f"{ret}:"] + T.restore_esp(True)
                   + ["ret"])
    snip.deps = [driver] + own + [copies[f] for f in closure] + list(stub_of.values()) + [note, hashing]
    gen = StateGen([globals_init(init), import_slots(slots)], df=False, indexed=[args])
    test = Test(snip, "overrides", "sequence", f"recompiled {', '.join(seq)}", gen,
                masks={POPUP_ANCHOR: 0, POPUP_CHOICES_LIST: 0}, gpr_masks={ECX: 0, EDX: 0},
                opts=OPT_FUNC | OPT_NO_DEMAND, nstates=SEQ_STATES,
                ret_label=ret, functions=tuple((EXE, f) for f in copied), state_key="overrides:sequence",
                dead=(STACK, ESP0 - T.ESP_SHIFT + 4))
    return [dataclasses.replace(test, desc=f"hand-written {', '.join(seq)}", variant_of=test,
                                redirect=tuple(zip(originals, own))), test]


def resolve(names_: dict[str, str], snippets: list[Snippet]) -> dict[int, str]:
    """generate's functions (copy label -> C++ name) by the entries of the
    assembled copies, of those the tests kept (--filter)."""
    entry = {s.name: s.entry for s in snippets if s.name}
    return {entry[n]: name for n, name in names_.items() if n in entry}


def copy_entries(header: str, snippets: list[Snippet]) -> tuple[str, str]:
    """generate's civ3_names.h with the entries of BY_GAME_ENTRY's functions
    declared, and a source that defines them: those of their copies, where
    the assembled tests have them, else the game's. Their copies move with
    the tests a run assembles, and every hand-written source includes the
    header: as constants there, each run with another filter would compile
    all of them again; the code only passes them as values."""
    entry = {s.name: s.entry for s in snippets if s.name}
    defs = []

    def sub(m: re.Match) -> str:
        at = entry.get(label(EXE, int(m[3], 16), "O"), int(m[3], 16))
        defs.append(f"extern const uint32_t {m[2]} = 0x{at:08x}u;")
        return f"extern const uint32_t {m[2]};"

    for n in BY_GAME_ENTRY:
        header = re.sub(rf"(inline constexpr uint32_t ({n}) = )0x([0-9a-f]+)u;", sub, header)
    source = "#include <cstdint>\n\nnamespace civ3::entries {\n" + "".join(d + "\n" for d in defs) + "}\n"
    return header, source
