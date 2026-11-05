"""A scenario's map at a new game, for the overrides suite (gen_overrides.py;
civ3/game/map_scenario.cpp, docs/re/map.md, "A scenario's map").
gen_overrides registers the kinds among its combined ones, whose edge cases
combine:

- scen-map: the game's map, a world's (map-world, which the test's globals
  make first), whose own vtable holds a guest for the progress dialog
  (0xc), copies of its tile lookups (0x30, 0x34) and the game's landmass
  count (0x88), and whose tiles' vtable holds copies of the game's methods
  of the features' bits 15 and 19 and of the victory point (has and get
  unknown_22), with guests for its setter and the camp's tribe's; the
  tiles' camps, tribes (none, a few, 0x4b), feature bits and victory
  points (mostly none, else an id of the victory locations', one of which
  is at a tile with its id); a few cities in the city list on the tiles,
  with a vtable of guests (0x38, 0x58) and names; the scenario's records:
  RACE (one to four, each with a few city names and a king's type, and a
  vtable whose has_trait is a guest), PRTO
  (none to six, strategies of one another now and then, with a few
  strategy bits), BLDG (none to five, wonders and small wonders, and the
  flags of a building given and one given as production), SLOC (none now
  and then, which the tiles' bits make), CLNY, CITY and UNIT (none to
  eight, of each owner_type and some others, owners around the players
  and civilizations, places mostly the map's and the cities'), each array
  with its count before it, as new[] has it; the 32 players' ids, races,
  next names, tiles explored, culture and small wonders' cities; the
  game's players, its last player's index and the races in play (those
  of the players up to it, whom the stub of a civilization's player
  searches), generator and tribes; the text labels'
  table with the progress dialog's labels and "New"; the city and unit
  that the stubs of a new city and unit give; the basic barbarian type.
- scen-scenario, scen-barbarians: the same world, as the scenario and the
  barbarian player (players[0]);
- scen-count: the players the setup asks start locations for (one, two,
  eight, else a few: the setup has one at least);
- scen-civs: their civilizations, nine of them, of the world's, -2 (any),
  -1 or one past them;
- scen-player: a player's slot, mostly 1 to 8, else 31, or 0 for a unit;
- scen-civ: a civilization of the world's (a scenario city's, never the
  barbarians'), or for the start's screen player -1 now and then;
- scen-colony, scen-city, scen-unit: a record of the world's, else a new
  one of the same kind;
- scen-tribe: a camp's tribe: a few, else 0x4b;
- setup-mode: the new game's setup's mode (gen_overrides' game_set_up): 2,
  which takes the players' choices as the setup has them, 0 or 3, which ask
  the screen of the players' choices, whose stub gives what the screen
  leaves (SETUP_CHOICES): done (else cancelled), the screen player's
  civilization (one of the world's but the barbarians', or the random one,
  their count) and the other players' (the same, or none: 0 or -1). Its
  world has two RACE records at least, as every scenario has the
  barbarians and a civilization to play, and the map's grid object (0x234)
  a vtable whose slot 0x110 (its grid turned on) is a guest;
- scen-mp-records: the network game's player records (a global, in
  place), as its setup leaves them: each one's texts none or a short name,
  its gender, its kind (none, an AI, a person or the host) and its
  civilization, one of the world's (but the barbarians' where it has
  others), the random choice (the RACE count), or none (-1);
- scen-alliance-count: the count of the setup's playable civilizations,
  with its civilization and alliance arrays, and a peaceful alliance-war
  matrix. Starting-player worlds also include scenarios' LEAD records
  with custom leaders, colours and starting embassies.

The kinds but the first three need one of those first among the
arguments (ecx)."""

from __future__ import annotations

import random
import struct

from . import city_turn, ranges, real_biq, unit_move
from .harness import DATA, Sparse
from .unit_queries import read32

M32 = 0xFFFFFFFF

# The scenario's fields (scenario.h): the sections' counts and arrays.
SC_BUILDING_COUNT, SC_CITY_COUNT, SC_COLONY_COUNT = 0x878, 0x87C, 0x884
SC_UNIT_TYPE_COUNT, SC_CIV_COUNT, SC_SLOC_COUNT, SC_UNIT_COUNT = 0x8A8, 0x8AC, 0x8B0, 0x8C0
SC_BUILDINGS, SC_CITIES, SC_COLONIES = 0xBA4, 0xBAC, 0xBB0
SC_CIVS, SC_UNIT_TYPES, SC_SLOCS, SC_UNITS = 0x3CC8, 0x3CD8, 0x3E14, 0x3E24
# The scenario's fields that have names of their own (overrides.toml).
SCENARIO_NAMES = {SC_BUILDING_COUNT: "scenario_building_count", SC_UNIT_TYPE_COUNT: "scenario_unit_type_count",
                  SC_BUILDINGS: "scenario_buildings", SC_UNIT_TYPES: "scenario_unit_types",
                  SC_CIVS: "scenario_civilizations"}
# The records' sizes and fields (biq/*.h).
SLOC_SIZE, CLNY_SIZE, CITY_SIZE, UNIT_SIZE = 0x10, 0x14, 0x48, 0x7C
BLDG_SIZE, BLDG_FLAGS, BLDG_CHARACTERISTICS = 0x110, 0xEC, 0xF0
PRTO_SIZE, PRTO_STRATEGIES, PRTO_BASE = 0x138, 0x8C, 0xA0
RACE_SIZE, RACE_NAMES, RACE_NAME_COUNT, RACE_ID, RACE_KING = 0x974, 0x14, 0x928, 0x91C, 0x95C
RACE_SLOTS = 9
RACE_COLOURS = 0x930
# NewGame's custom leader (new_game.h).
NEW_GAME_LEADER, NEW_GAME_LEADER_SIZE = 0xE4, 0xB8
# The map's start tiles (map.h's start_locations).
MAP_START_TILES = 0x16C
# Its landmasses' count and range (map.h).
MAP_LANDMASS_LOW, MAP_LANDMASS_HIGH, MAP_LANDMASS_COUNT = 0x224, 0x228, 0x230
# The players (player.h): their size and the fields read.
PLAYER_SIZE, PLAYER_ID, PLAYER_RACE, PLAYER_TILES = 0x20E4, 0x1C, 0x20, 0xA8
PLAYER_NEXT_NAME, PLAYER_SMALL_WONDERS, PLAYER_CULTURE, PLAYER_ERA = 0x1308, 0x15E8, 0x183C, 0xF4
# Its capital, none at a new game's start, before its first city.
PLAYER_CAPITAL = 0x2C
# The game's (game.h): its generator, players, civilizations and tribes.
GAME_RANDOM, GAME_PLAYERS, GAME_RACES, GAME_TRIBES, GAME_LAST_PLAYER = 0x5C, 0x68, 0x6C, 0x70, 0x144
# The cities (city.h) and their vtable's guests.
CITY_OBJECT, CITY_ID, CITY_X, CITY_Y, CITY_OWNER, CITY_NAME = 0x544, 0x20, 0x24, 0x26, 0x28, 0x1E0
CITY_5C = 0x5C
CITY_SLOTS = 0x70 // 4
CITY_GUESTS = {0x38: "thiscall1", 0x58: "thiscall1"}
# A victory location (a map building, tile.h): its x and y.
VICTORY_SIZE, VICTORY_X, VICTORY_Y = 0x30, 0x24, 0x28
# The tile's fields (world.TILE) and the bits the code asks.
TILE_TRIBE, TILE_CITY, TILE_UNKNOWN_22, TILE_OVERLAYS, TILE_FEATURES = 0x18, 0x1A, 0x22, 0x28, 0x30
CAMP, FEATURE_15, FEATURE_19 = 1 << 7, 1 << 15, 1 << 19
# The id lists' slots and last.
LIST_SLOTS, LIST_LAST = 0x04, 0x10
# The text labels the code reads: the progress dialog's (0xadc), the new
# game's start's steps (0xae0 to 0xaf8) and "New" (0x34c,
# civ3/include/civ3/game/labels.h); the dwords at 0x350 and 0xafc, which
# the code does not read, hold them too.
LABELS = (0xAE0, 0xADC, 0x350, 0x34C) + tuple(range(0xAE0, 0xB00, 4))
# The map's own slots and the copies and guests there, and the tiles'.
MAP_SLOTS = 0x8C // 4 + 1
MAP_COPIED = {0x30: "map_tile_xy", 0x34: "map_tile_unchecked"}
MAP_GUESTS = {0x0C: "thiscall0", 0x88: "map_continent_count"}
TILE_COPIED = {0x70: "tile_has_feature_15", 0x80: "tile_has_feature_19", 0x88: "tile_has_unknown_22",
               0xC0: "tile_get_unknown_22"}
TILE_GUESTS = {0x10C: "thiscall1"}
COPIED = tuple(MAP_COPIED.values()) + tuple(TILE_COPIED.values())
WORLDS = ("scen-map", "scen-scenario", "scen-barbarians")
COPYING = WORLDS
# The records' owner_types: anyone's, the barbarians', a civilization's, a
# player's, and one of none of these.
OWNER_TYPES = (0, 1, 2, 3, 7)
PLAYERS = 8
NAMES = (b"Aa", b"Bbb", b"Cc", b"Tokyo", b"Dd", b"Ee")

KINDS = {"scen-map": 3, "scen-scenario": 2, "scen-barbarians": 1, "scen-count": 3, "scen-civs": 3,
         "scen-player": 4, "scen-civ": 2, "scen-colony": 2, "scen-city": 2, "scen-unit": 2, "scen-tribe": 2,
         "scen-mp-records": 1, "scen-alliance-count": 2, "setup-mode": 3}
# What the stub of the screen of the players' choices gives (setup-mode):
# the address of its result, the screen player's civilization and the 32
# other players' civilizations, one after the other.
SETUP_CHOICES = DATA + 0x100
# Where RACE_SEARCH_MARK has the stub of a civilization's player search the
# world's players as the game does (gen_overrides' race_player): the
# placements take the player of a civilization in play unchecked, which the
# game always has.
RACE_SEARCH_AT, RACE_SEARCH_MARK = DATA + 0x114, 0x52414345
# The GAME section whose list of playable civilizations the stub of the
# check of one answers by, as the game's check does (setup-mode), where it
# holds its address; else the stub gives its results.
PLAYABLE_SETUP = DATA + 0x104
# NewGame's factions (game.h), 31 of them.
NEW_GAME_FACTIONS = 0x10
# The map's grid object (globals::map_grid_object) and its slot that turns
# its grid on.
GRID_SLOTS, GRID_ON = 0x114 // 4 + 1, 0x110
# The network game's player records (civ3/include/civ3/game/mp_player.h),
# nine of them, and their fields that the start reads: the
# custom leader's texts (0x104 bytes each), the gender, the civilization and
# the kind of player (2 an AI, 3 a person, 4 the host).
MP_RECORDS, MP_RECORD = 9, 0x63C
MP_TEXTS, MP_TEXT, MP_GENDER, MP_CIV, MP_KIND = (0x000, 0x104, 0x208, 0x30C, 0x410), 0x104, 0x514, 0x628, 0x630
FIRST = WORLDS
GUESTS = {k: (("thiscall0", None), ("thiscall1", None), ("thiscall4", None), ("map_continent_count", None))
          for k in WORLDS}


def w32(st, a: int, v: int):
    st.write32(a, v)


def w16(st, a: int, v: int):
    st.write(a, (v & 0xFFFF).to_bytes(2, "little"))


def place(lay, st, data: bytes | Sparse) -> int:
    a = lay.place(len(data), 0)
    st.write(a, data)
    return a


def array(lay, st, records: list[bytes | Sparse], before: bytes = b"") -> int:
    """The records, of one size, one after another (after `before`)."""
    a = lay.place(len(before) + sum(len(r) for r in records), 0)
    if before:
        st.write(a, before)
    at = a + len(before)
    for r in records:
        st.write(at, r)
        at += len(r)
    return a


def counted(lay, st, records: list[bytes | Sparse]) -> int:
    """An array of records with its count before it, as new[] makes it, or 0
    for none now and then."""
    if not records:
        return 0
    return array(lay, st, records, struct.pack("<I", len(records))) + 4


def vtable(lay, st, slots: int, entries: dict[int, int]) -> int:
    """A vtable of `slots` slots, `entries` at theirs (offset: entry), random
    words, the driver's fill, at the others."""
    data = Sparse(4 * slots)
    for slot, entry in entries.items():
        data.pack_into("<I", slot, entry)
    return place(lay, st, data)


def name_field(name: bytes, size: int = 24) -> bytes:
    return name[:size - 1] + bytes(size - min(len(name), size - 1))


def make_world(rng: random.Random, lay, st, places: dict[str, int], guests, ctx: dict, edge: int | None) -> dict:
    """The world (the module's doc), once per state."""
    if "scen" in ctx:
        return ctx["scen"]
    m = ctx.get("world-map")
    if m is None:
        raise RuntimeError("a scen- world needs a map-world for its map")
    width, height, tiles = m["width"], m["height"], m["tiles"]
    count = len(tiles)
    spot = lambda i: ((i % (width >> 1)) * 2 + (i // (width >> 1)) % 2, i // (width >> 1))
    # 0: the usual; 1: no SLOC records and few of the others; 2: a busy one.
    e = edge if edge is not None else rng.choices(range(3), (8, 1, 2))[0]
    many = lambda n: rng.randrange(n + 1) if e == 0 else (0 if e == 1 else n)

    # The map's vtable and the tiles' slots.
    ctx.setdefault("map-words", {})[0] = vtable(
        lay, st, MAP_SLOTS, {slot: guests[f"copy:{name}"].entry for slot, name in MAP_COPIED.items()} |
        {slot: guests[name].entry for slot, name in MAP_GUESTS.items()})
    for slot, name in TILE_COPIED.items():
        w32(st, m["vtable"] + slot, guests[f"copy:{name}"].entry)
    for slot, name in TILE_GUESTS.items():
        w32(st, m["vtable"] + slot, guests[name].entry)

    # The map's start tiles by player, which its generation or a scenario's
    # map gives and the players' start reads: a tile of the map each, or
    # none (-1, from WMAP's reset) for a player without one.
    st.write(places["map"] + MAP_START_TILES, b"".join(
        struct.pack("<i", -1 if rng.random() < 0.2 else rng.randrange(count)) for _ in range(32)))

    # The map's landmasses (CONT records), of which the tiles' are, with
    # their counts of tiles, which the players' start compares with 20.
    if "map_continents" in places:
        w32(st, places["map_continents"], place(lay, st, unit_move.continent_records(rng, (1, 20, 21, 300))))
        # Their count and range, the map's own (map+0x230, +0x224 and +0x228,
        # map.h) and at the globals the tester places them apart at.
        n = unit_move.CONTINENTS
        st.write(places["map"] + MAP_LANDMASS_COUNT, struct.pack("<H", n))
        w32(st, places["map"] + MAP_LANDMASS_LOW, 0)
        w32(st, places["map"] + MAP_LANDMASS_HIGH, n - 1)
        for name, data in (("map_landmass_count", struct.pack("<H", n)), ("map_landmass_low", bytes(4)),
                           ("map_landmass_high", struct.pack("<i", n - 1))):
            if name in places:
                st.write(places[name], data)

    # The victory locations, one of them at a tile with its id.
    victories, victory_spots = [], []
    for k in range(rng.randrange(4)):
        data = Sparse(VICTORY_SIZE)
        x, y = spot(rng.randrange(count))
        data.pack_into("<ii", VICTORY_X, x, y)
        victories.append(place(lay, st, data))
        victory_spots.append((x, y))
    items = [0 if rng.random() < 0.1 else v + 0x1C for v in victories]
    w32(st, places["victory_location_list"] + LIST_SLOTS,
        place(lay, st, b"".join(struct.pack("<iI", -1, i) for i in items)) if items else 0)
    w32(st, places["victory_location_list"] + LIST_LAST, len(items) - 1)
    for t in m["pool"] + [m["dummy"]]:
        r = rng.random()
        w16(st, t + TILE_TRIBE, -1 if r < 0.4 else 0x4B if r < 0.5 else rng.randrange(4))
        w16(st, t + TILE_UNKNOWN_22, -1 if rng.random() < 0.7 else rng.randrange(-1, len(victories) + 1))
        features = rng.getrandbits(32) & ~(FEATURE_15 | FEATURE_19)
        features |= (FEATURE_15 if rng.random() < 0.4 else 0) | (FEATURE_19 if rng.random() < 0.3 else 0)
        w32(st, t + TILE_FEATURES, features)
        overlays = read32(st, t + TILE_OVERLAYS) & ~CAMP
        w32(st, t + TILE_OVERLAYS, overlays | (CAMP if rng.random() < 0.3 else 0))
        w16(st, t + TILE_CITY, -1)
    if victories and rng.random() < 0.7:
        k = rng.randrange(len(victories))
        x, y = victory_spots[k]
        w16(st, tiles[(width >> 1) * y + (x >> 1)] + TILE_UNKNOWN_22, k)

    # The cities, on tiles, with names of their own.
    city_vtable = vtable(lay, st, CITY_SLOTS, {slot: guests[name].entry for slot, name in CITY_GUESTS.items()})
    cities, city_spots, city_tiles = [], [], set()
    for cid in range(rng.randrange(1, 5)):
        i = rng.randrange(count)
        x, y = spot(i)
        data = Sparse(CITY_OBJECT)
        data.pack_into("<I", 0, city_vtable)
        data.pack_into("<i", CITY_ID, cid)
        data.pack_into("<hhB", CITY_X, x, y, rng.randrange(PLAYERS + 1))
        # Its unknown_5c, which the map view's refresh of its tile takes:
        # small, as the real games' cities have it.
        data.pack_into("<i", CITY_5C, rng.choice((0, 0, 1, 2, 3)))
        data[CITY_NAME:CITY_NAME + 24] = name_field(rng.choice(NAMES + (b"Ff", b"Gg")))
        cities.append(place(lay, st, data))
        city_spots.append((x, y))
        city_tiles.add(tiles[i])
        w16(st, tiles[i] + TILE_CITY, cid)
    w32(st, places["city_list"] + LIST_SLOTS, place(lay, st, b"".join(
        struct.pack("<iI", -1, 0 if rng.random() < 0.05 else a + 0x1C) for a in cities)))
    w32(st, places["city_list"] + LIST_LAST, len(cities) - 1)
    # The city that the stub of a new city gives: as player_create_city
    # leaves it, the next slot of the list, on a tile, named.
    hut = Sparse(CITY_OBJECT)
    hut.pack_into("<I", 0, city_vtable)
    hut.pack_into("<i", CITY_ID, len(cities))
    hut.pack_into("<i", CITY_5C, 0)
    hut.pack_into("<hhB", CITY_X, *spot(rng.randrange(count)), rng.randrange(32))
    hut[CITY_NAME:CITY_NAME + 24] = name_field(rng.choice(NAMES))
    w32(st, unit_move.HUT_CITY, place(lay, st, hut))
    w32(st, city_turn.SPAWNED_UNIT, lay.place(0x404, 0))

    scenario = places["scenario"]
    # The RACE, PRTO and BLDG records.
    # A new game's setup draws civilizations among those past the
    # barbarians': every scenario has one at least (setup-mode).
    setup = "setup-mode" in ctx.get("unit-kinds", ())
    # The custom leader that the setup's screens and conquests.ini give the
    # screen player (new_game.h's CustomLeader, NewGame 0xe4 to 0x19b): none,
    # mostly (its texts empty), else a leader's, its gender 0 or 1.
    if setup and "new_game" in places:
        custom = rng.random() < 0.2
        leader = Sparse(NEW_GAME_LEADER_SIZE)
        for off, size, text in ((0x00, 0x20, b"Bob"), (0x20, 0x18, b"Chief"), (0x38, 0x28, b"Bobland"),
                                (0x60, 0x28, b"Bobs"), (0x88, 0x28, b"Bobbish")):
            leader[off:off + size] = (text if custom else b"").ljust(size, b"\0")
        leader.pack_into("<ii", 0xB0, rng.choice((0, 1)), 0)
        st.write(places["new_game"] + NEW_GAME_LEADER, leader)
    starting = ctx.get("function") == "game_start_players"
    # The barbarians and a civilization at least, as every scenario has
    # (the install's files have 6 RACE records or more).
    ncivs = rng.randrange(2, 9 if starting else 5)
    ntypes = many(6)
    nbuildings = many(5)
    civs, civ_ids = [], []
    # The civilizations' vtable, whose has_trait (slot 0) the new game's
    # setup and start ask.
    race_vtable = vtable(lay, st, RACE_SLOTS, {0: guests["thiscall1"].entry})
    for k in range(ncivs):
        data = Sparse(RACE_SIZE)
        data.pack_into("<I", 0, race_vtable)
        names = [rng.choice(NAMES) for _ in range(rng.randrange(1, 4))]
        data.pack_into("<I", RACE_NAMES, place(lay, st, b"".join(name_field(n) for n in names)))
        data.pack_into("<i", RACE_NAME_COUNT, len(names))
        # Its id the index the section's reader stores it at, its king a
        # PRTO record or none, and its colours (the PLTE's 32), which the
        # start gives its player.
        data.pack_into("<i", RACE_ID, k)
        if starting:
            data.pack_into("<i", 0x90C, rng.randrange(5))
        data.pack_into("<i", RACE_KING, -1 if rng.random() < 0.2 or not ntypes else rng.randrange(ntypes))
        data.pack_into("<ii", RACE_COLOURS, rng.randrange(28), rng.randrange(32))
        civs.append(data)
        civ_ids.append(data.unpack_from("<i", RACE_ID)[0])
    if starting:
        ranges.reached(st, "g:cursor_busy_flag", "game_start_players starts a progress log when cursor_busy_flag is zero")
        # The cultural-neighbours search reads the culture group of RACE
        # -1 while the other players are not started yet (game_start.cpp).
        before = Sparse(RACE_SIZE)
        before.pack_into("<i", 0x90C, rng.randrange(-1, 5))
        before.pack_into("<i", RACE_SIZE - 4, len(civs))
        civ_array = array(lay, st, civs, before) + RACE_SIZE
    else:
        civ_array = counted(lay, st, civs)
    if starting:
        # Scenarios with LEAD records choose custom names, colours and
        # starting embassies. An ordinary generated map has no records.
        custom = rng.random() < 0.6
        leaders = []
        for k in range(PLAYERS):
            record = Sparse(0x6C)
            record.pack_into("<ii", 4, rng.randrange(2), int(k == 0))
            record[0x0C:0x34] = name_field(rng.choice((b"", b"Leader")), 40)
            record.pack_into("<i", 0x38, rng.randrange(2))
            record.pack_into("<i", 0x5C, rng.randrange(4))
            record[0x68] = rng.randrange(2)
            leaders.append(record)
        # The barbarian slot's start_embassies is LEAD[-1]+0x68, exactly
        # the new[] count four bytes before the first record.
        before = bytearray(0x6C)
        struct.pack_into("<i", before, 0x68, len(leaders))
        at = array(lay, st, leaders, before) + len(before)
        w32(st, scenario + 0x86C, 0 if custom else M32)
        w32(st, scenario + 0x8A4, len(leaders) if custom else 0)
        w32(st, scenario + 0x3CD4, at if custom else 0)
    # The players' races, the game's players and its last player's index,
    # which the start sets before the placements (game_start.cpp): the
    # count of the players' bits less one, as far as which the lookup of a
    # civilization's player goes (race_player).
    races = [rng.randrange(ncivs) if rng.random() < 0.95 else 0 for _ in range(32)]
    player_bits = rng.getrandbits(32) if rng.random() < 0.8 else M32
    last_player = bin(player_bits).count("1") - 1
    has_player = lambda civ: civ_ids[civ] in races[:last_player + 1]
    types = []
    for k in range(ntypes):
        data = Sparse(PRTO_SIZE)
        data.pack_into("<I", PRTO_STRATEGIES, sum(1 << b for b in range(6) if rng.random() < 0.3))
        data.pack_into("<i", PRTO_BASE, -1 if rng.random() < 0.5 else rng.randrange(ntypes))
        types.append(data)
    buildings = []
    for k in range(nbuildings):
        data = Sparse(BLDG_SIZE)
        # A real scenario's flags and characteristics (real_biq), with the
        # bits the placements test set or not.
        flags = real_biq.field_value(rng, "BLDG", BLDG_FLAGS, signed=False, default=0) & ~(1 | 0x80000)
        flags |= (1 if rng.random() < 0.4 else 0) | (0x80000 if rng.random() < 0.3 else 0)
        data.pack_into("<I", BLDG_FLAGS, flags)
        chars = real_biq.field_value(rng, "BLDG", BLDG_CHARACTERISTICS, signed=False, default=0) & ~0xC
        chars |= rng.choice((0, 0, 4, 8, 0xC))
        data.pack_into("<I", BLDG_CHARACTERISTICS, chars)
        buildings.append(data)
    for off, v in ((SC_CIV_COUNT, ncivs), (SC_CIVS, civ_array), (SC_UNIT_TYPE_COUNT, ntypes),
                   (SC_UNIT_TYPES, array(lay, st, types) if types else 0), (SC_BUILDING_COUNT, nbuildings),
                   (SC_BUILDINGS, array(lay, st, buildings) if buildings else 0)):
        w32(st, scenario + off, v)
        # The copies reach a named global of the scenario's at its own place
        # where the tester gives it one (gen_overrides.Relocation), the
        # hand-written code through the scenario: both have the value.
        name = SCENARIO_NAMES.get(off)
        if name in places and places[name] != scenario + off:
            w32(st, places[name], v)
    w32(st, places["scenario_basic_barbarian"], rng.randrange(max(ntypes, 1)))
    if setup:
        w32(st, places["map_grid_object"], vtable(lay, st, GRID_SLOTS, {GRID_ON: guests["thiscall0"].entry}))

    # A player's 1 to the game's eight, now and then beyond them as far as
    # the 31st (the placements index the players by it), never the
    # barbarians' or below, as none of the install's scenarios has them. A
    # civilization's is one of the RACE records past the barbarians', which
    # the placements index by it unchecked (CLNY, CITY and UNIT: an id
    # without its record; SLOC: the byte of the civilizations taken).
    owner = lambda kind: (
        rng.randrange(1, ncivs) if kind == 2 and ncivs > 1 else 0 if kind == 2
        else rng.randrange(1, PLAYERS + 1) if rng.random() < 0.97 else rng.randrange(1, 31))
    # The owner types that the readers' resets and the install's scenario
    # files give each record (docs/re/bic.md, "The records' resets";
    # real_biq).
    kind = rng.choice

    # A record's place is on the map, as the install's files' are (2..133).
    def where(off_map: bool = False) -> tuple[int, int]:
        r = rng.random()
        if r < 0.5 and city_spots:
            return rng.choice(city_spots)
        if r < 0.97 or not off_map:
            return spot(rng.randrange(count))
        return rng.choice(((-1, 0), (width, height - 1)))

    slocs = []
    for _ in range(0 if e == 1 or rng.random() < 0.15 else many(8)):
        k = kind((0, 0, 2, 3, 3))
        x, y = where()
        # The start locations take any record's owner but anyone's for a
        # civilization where a player may have any, indexing the bytes of
        # those taken unchecked: the real scenarios' owners are below their
        # count of civilizations, which their 31 RACE records always keep.
        slocs.append(struct.pack("<iiii", k, 0 if k == 0 else owner(2), x, y))
    colonies = []
    for _ in range(many(6)):
        # A civilization's, as the install's scenarios have them, or a
        # player's (3), as their cities and units have.
        k = kind((2, 3, 3))
        # On the map: a colony's placement takes its tile unchecked, and the
        # editor places one on a tile. Its improvement as the scenarios', or
        # an outpost (3), which the placement adds as one.
        x, y = where(off_map=False)
        colonies.append(struct.pack("<iiiii", k, owner(k), x, y, rng.choice((0, 1, 2, 3))))
    city_records = []
    for _ in range(many(6)):
        data = Sparse(CITY_SIZE)
        k = kind((2, 3, 3))
        x, y = where()
        o = owner(k)
        # A record of a player that is none (a slot below 0) or of a
        # civilization without a player, which the start does not place, is
        # on a tile without a city (the tiles are a pool's, and a place off
        # the map can wrap onto one): the cities on the map at a new game are
        # those that records of players in play placed, and the wonders'
        # placement takes the player of a record at a city's tile unchecked.
        on_city = not (0 <= x < width and 0 <= y < height) or tiles[(width >> 1) * y + (x >> 1)] in city_tiles
        if (k == 3 and o < 0 or k == 2 and not has_player(o)) and on_city:
            free = [i for i in range(count) if tiles[i] not in city_tiles]
            if free:
                x, y = spot(rng.choice(free))
            elif k == 3:
                o = rng.randrange(PLAYERS + 1)
            else:
                o = next((c for c in range(ncivs) if has_player(c)), o)
        data[2:26] = name_field(rng.choice(NAMES))
        listed = [rng.randrange(nbuildings) for _ in range(rng.randrange(4))] if nbuildings else []
        # (The reader reallocates the block for the count, so a record without
        # buildings has one too.)
        built = place(lay, st, b"".join(struct.pack("<i", b) for b in listed) or struct.pack("<i", -1))
        culture = rng.choice((0, 1, 10, 150)) if rng.random() < 0.9 else rng.randrange(1000)
        data.pack_into("<iIiiiiii", 0x1C, k, built, culture, len(listed), o, rng.choice((1, 1, 2, 5)),
                       x, y)
        data.pack_into("<i", 0x44, rng.choice((0, 0, 1)))
        city_records.append(data)
    units = []
    for _ in range(many(8)):
        data = Sparse(UNIT_SIZE)
        k = kind((1, 2, 3, 3))
        x, y = where()
        unit_type = rng.randrange(max(ntypes, 1))
        strategy = -1 if rng.random() < 0.6 else rng.choice((0, 1, 2, 5, 19))
        data.pack_into("<iiiiiii", 0x20, k, rng.randrange(4), owner(k) if k != 1 else rng.randrange(5),
                       unit_type, strategy, x, y)
        data[0x3C:0x3C + 57] = name_field(b"" if rng.random() < 0.6 else b"Custom", 57)
        data.pack_into("<i", 0x78, rng.choice((0, 0, 0, 1)))
        units.append(data)
    for off, coff, recs in ((SC_SLOCS, SC_SLOC_COUNT, slocs), (SC_COLONIES, SC_COLONY_COUNT, colonies),
                            (SC_CITIES, SC_CITY_COUNT, city_records), (SC_UNITS, SC_UNIT_COUNT, units)):
        at = counted(lay, st, recs)
        w32(st, scenario + off, at)
        w32(st, scenario + coff, len(recs))
        if off == SC_COLONIES:
            for i, record in enumerate(recs):
                if struct.unpack_from("<i", record)[0] == 3:
                    ranges.reached(st, at + CLNY_SIZE * i, "a scenario's colony of a player (owner type 3), which "
                                   "the placement handles (docs/re/map.md, the records' owner_type) and the CLNY "
                                   "reader takes from the file (docs/re/bic.md, CLNY's owner_type and owner)")
                if struct.unpack_from("<i", record, 0x10)[0] == 3:
                    ranges.reached(st, at + CLNY_SIZE * i + 0x10, "a scenario's outpost, the colony's improvement "
                                   "3 that its placement adds as one (map_scenario.cpp, place_scenario_colony)")
        if off == SC_CITIES:
            for i, record in enumerate(recs):
                if record.unpack_from("<I", 0x20)[0] == 0:
                    ranges.reached(st, at + CITY_SIZE * i + 0x20,
                                   "a scenario CITY record with no buildings has an empty array (docs/re/bic.md, CITY)")

    # The players, the game and the labels.
    players = places["players"]
    for p in range(32):
        at = players + PLAYER_SIZE * p
        if starting:
            # The start's player-reset stub has no world to reset; these
            # are the empty relations that the real reset leaves for the
            # alliances and embassies to add to.
            st.write(at + 0xEB0, bytes(32 * 4 * 2))
        # A player's id is its index (invariants.players), and its race one
        # of the scenario's civilizations, whose city names the placements
        # take (the new game gives every player one).
        values = {PLAYER_ID: p,
                  PLAYER_RACE: races[p],
                  PLAYER_TILES: rng.randrange(80), PLAYER_NEXT_NAME: rng.randrange(4),
                  PLAYER_CULTURE: rng.choice((0, 3, 100)),
                  # Its era, one of the four, which the setup reads of the
                  # screen's player after the players' start (a new game's
                  # player keeps the last game's until its start sets it).
                  PLAYER_ERA: rng.randrange(4), PLAYER_CAPITAL: -1,
                  PLAYER_SMALL_WONDERS: place(lay, st, b"".join(
                      struct.pack("<i", rng.choice((-1, -1, 0, 2))) for _ in range(max(nbuildings, 1))))}
        for off, v in values.items():
            w32(st, at + off, v)
            for name, field in (("players_id", PLAYER_ID), ("players_race", PLAYER_RACE),
                                ("players_capital", PLAYER_CAPITAL),
                                ("players_small_wonder_cities", PLAYER_SMALL_WONDERS), ("players_era", PLAYER_ERA)):
                if field == off and name in places and places[name] != players + off:
                    w32(st, places[name] + PLAYER_SIZE * p, v)
    game = places["game"]
    if starting:
        # Random civilization selection reads the culturally-linked start
        # setting before the player's start stubs have changed anything.
        w32(st, game + 0x24, rng.choice((0x4801F, 0x4805F)))
    w32(st, game + GAME_RANDOM, rng.getrandbits(32))
    w32(st, game + GAME_PLAYERS, player_bits)
    w32(st, game + GAME_LAST_PLAYER, last_player)
    # The races in play, those of the players up to the last, as the start
    # sets them.
    w32(st, game + GAME_RACES, sum({1 << (r & 31) for r in races[:last_player + 1]}))
    w32(st, RACE_SEARCH_AT, RACE_SEARCH_MARK)
    # The game's tribes random bytes, the driver's fill.
    label = place(lay, st, b"New\0")
    progress = place(lay, st, b"Placing\0")
    table = Sparse(max(LABELS) + 4)
    for o in LABELS:
        table.pack_into("<I", o, label if o < 0x400 else progress)
    w32(st, places["text_labels"], place(lay, st, table))
    w32(st, places["screen_player"], rng.choice((0, 1, 2, 31)))

    def new_city() -> bytes:
        data = bytearray(CITY_SIZE)
        data[2:26] = name_field(NAMES[0])
        # (Its buildings' block, which the reader reallocates for no count.)
        struct.pack_into("<iIiiiiii", data, 0x1C, 2, place(lay, st, struct.pack("<i", -1)), 0, 0, 1, 1, 2, 2)
        struct.pack_into("<ii", data, 0x3C, 0, 1)
        return bytes(data)

    def new_unit() -> bytes:
        data = bytearray(UNIT_SIZE)
        struct.pack_into("<iiiiiii", data, 0x20, 1, 0, 0, 0, -1, 2, 2)
        return bytes(data)

    ctx["scen"] = {"ncivs": ncivs, "colonies": colonies, "cities": city_records, "units": units,
                   "arrays": {k: read32(st, scenario + off)
                              for k, off in (("colony", SC_COLONIES), ("city", SC_CITIES), ("unit", SC_UNITS))},
                   # A new record of the kind: the world's first, else one
                   # as the editor makes them, of the first civilization's,
                   # a city of size 1 and a unit of the first type.
                   "make": {"colony": lambda: colonies[0] if colonies else struct.pack("<iiiii", 2, 1, 2, 2, 0),
                            "city": lambda: city_records[0] if city_records else new_city(),
                            "unit": lambda: units[0] if units else new_unit()}}
    return ctx["scen"]


def value(rng: random.Random, lay, st, base: str, edge: int | None, ctx: dict, places: dict[str, int],
          guests) -> int:
    """A value of one of KINDS, with the edge'th case in edge states."""
    if base in WORLDS:
        # The placements allocate the scenario's new arrays, cities and
        # units unchecked: the game would crash where an allocation failed.
        ctx["allocations-hold"] = True
        make_world(rng, lay, st, places, guests, ctx, edge if base == "scen-map" else None)
        return {"scen-map": places.get("map"), "scen-scenario": places.get("scenario"),
                "scen-barbarians": places.get("players")}[base]
    w = ctx.get("scen")
    if w is None:
        raise RuntimeError(f"a {base} argument needs a scen- world before it")
    if base == "scen-count":
        if ctx.get("function") == "game_start_players":
            return [1, 1, PLAYERS][edge] if edge is not None else rng.randrange(1, PLAYERS + 1)
        return [1, 2, PLAYERS][edge] if edge is not None else rng.randrange(1, PLAYERS + 1)
    if base == "scen-civs":
        pick = lambda: (rng.randrange(w["ncivs"]) if rng.random() < 0.6 else
                        rng.choice((-2, -2, -1, w["ncivs"])))
        civs = [[-2] * 9, [k % w["ncivs"] for k in range(9)], None][edge] if edge is not None else None
        civs = civs or [pick() for _ in range(9)]
        if "scen-mp-records" in ctx.get("unit-kinds", ()):
            # The setup resolves its random choice (the RACE count) at
            # start, whereas -2 is the scenario owner's "any" sentinel.
            civs = [w["ncivs"] if c == -2 else c for c in civs]
        return place(lay, st, b"".join(struct.pack("<i", c) for c in civs))
    if base == "scen-player":
        # A player of the game: the placements' callers give one whose bit
        # is in the game's, or the civilization's player, never -1.
        # The barbarians (0) only for a unit: the scenario files' cities
        # and colonies are civilizations' and players' (owner types 2 and
        # 3), their units the barbarians' too (owner type 1).
        low = 0 if ctx.get("function") == "map_place_scenario_unit" else 1
        return ([1, low, 2, 31][edge] if edge is not None else
                rng.randrange(1, PLAYERS + 1) if rng.random() < 0.9 else rng.choice((low, 31)))
    if base == "scen-civ":
        if ctx.get("function") == "game_start_players":
            return [1, M32][edge] if edge is not None else rng.randrange(1, w["ncivs"]) if rng.random() < 0.9 else M32
        # A scenario city's: a civilization's, never the barbarians' nor
        # none (the install's CITY records' owners are 1 to 19).
        return [1, w["ncivs"] - 1][edge] if edge is not None else rng.randrange(1, w["ncivs"])
    if base in ("scen-colony", "scen-city", "scen-unit"):
        what = base[5:]
        records = w[{"colony": "colonies", "city": "cities", "unit": "units"}[what]]
        size = {"colony": CLNY_SIZE, "city": CITY_SIZE, "unit": UNIT_SIZE}[what]
        if records and (edge == 0 or edge is None and rng.random() < 0.8):
            return w["arrays"][what] + size * rng.randrange(len(records))
        return place(lay, st, w["make"][what]())
    if base == "scen-mp-records":
        size = MP_RECORD
        data = Sparse(size * MP_RECORDS)
        for i in range(MP_RECORDS):
            at = size * i
            for off in MP_TEXTS:
                text = rng.choice((b"", b"", rng.choice(NAMES))) + b"\0"
                data[at + off:at + off + len(text)] = text
            data.pack_into("<i", at + MP_GENDER, rng.choice((0, 0, 1, 2)))
            # A chosen civilization: one past the world's (any), which the
            # start resolves for an AI only where it has a start location,
            # and uses anyway, is the setup screen's to resolve before.
            kind = rng.choice((0, 2, 2, 3, 4))
            civs = list(range(1, w["ncivs"])) + [-1]
            if i and kind == 2 and read32(st, places["map"] + MAP_START_TILES + 4 * i) != M32:
                civs.append(w["ncivs"])
            data.pack_into("<i", at + MP_CIV, rng.choice(civs))
            data.pack_into("<i", at + MP_KIND, kind)
        return data
    if base == "scen-alliance-count":
        n = 0 if edge == 0 else w["ncivs"] - 1
        setup = places["game_setup"]
        w32(st, setup + 8, place(lay, st, b"".join(struct.pack("<i", k) for k in range(1, n + 1))) if n else 0)
        w32(st, setup + 12, place(lay, st, b"".join(struct.pack("<i", rng.randrange(3)) for _ in range(n))) if n else 0)
        st.write(setup + 0x1A04, bytes(5 * 5 * 4))
        return n
    if base == "setup-mode":
        mode = [2, 0, 3][edge] if edge is not None else rng.choice((2, 0, 3))
        # The C runtime's data of the thread, which rand allocates at its
        # first draw, where a failure ends the process (_amsg_exit, whose
        # stub returns): the setup's draws have it (gen_overrides.make_args).
        ctx["allocations-hold"] = True
        # The GAME section's playable civilizations, which the stub of their
        # check answers by (PLAYABLE_SETUP): none mostly, which makes every
        # one playable, else a few of the world's past the barbarians', with
        # their alliances.
        n = w["ncivs"]
        playable = rng.sample(range(1, n), rng.randrange(1, n)) if rng.random() < 0.3 else []
        setup = places["game_setup"]
        st.write(setup + 8, struct.pack("<IIi", place(lay, st, b"".join(struct.pack("<i", c) for c in playable)
                                                      or bytes(4)),
                                        place(lay, st, b"".join(struct.pack("<i", rng.choice((0, 1, 2)))
                                                                for _ in playable) or bytes(4)), len(playable)))
        w32(st, PLAYABLE_SETUP, setup)
        # The players' choices, the screen's or the setup's (NewGame's
        # factions): a playable civilization of the world's or the random
        # one (their count) for the screen player and each other, or none,
        # each of the world's to one player at most, as the screen offers
        # those not taken; and where the screen player's is the random one,
        # one is left for it to draw.
        free = playable[:] or list(range(1, n))
        rng.shuffle(free)
        screen = free.pop() if rng.random() < 0.6 else n
        keep = 1 if screen == n else 0

        def civ() -> int:
            return free.pop() if len(free) > keep and rng.random() < 0.6 else n
        others = [civ() if rng.random() < 0.7 else rng.choice((0, -1)) for _ in range(32)]
        if mode != 2:
            choices = [1 if rng.random() < 0.9 else M32, screen] + others
            w32(st, SETUP_CHOICES, place(lay, st, b"".join(struct.pack("<I", v & M32) for v in choices)))
        else:
            # NewGame's factions, -1 by default (conquests.ini's).
            factions = [screen if rng.random() < 0.8 else -1] + [c if c else -1 for c in others[:30]]
            st.write(places["new_game"] + NEW_GAME_FACTIONS, b"".join(struct.pack("<i", c) for c in factions))
        return mode
    # scen-tribe
    return [0x4B, 0][edge] if edge is not None else rng.randrange(4) if rng.random() < 0.8 else 0x4B
