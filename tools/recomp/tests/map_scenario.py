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
  game's players, civilizations, generator and tribes; the text labels'
  table with the progress dialog's labels and "New"; the city and unit
  that the stubs of a new city and unit give; the basic barbarian type.
- scen-scenario, scen-barbarians: the same world, as the scenario and the
  barbarian player (players[0]);
- scen-count: the players the setup asks start locations for (none, one,
  eight, else a few);
- scen-civs: their civilizations, nine of them, of the world's, -2 (any),
  -1 or one past them;
- scen-player: a player's slot, mostly 1 to 8, else 0, -1 or 31;
- scen-civ: a civilization, mostly the world's, else -1;
- scen-colony, scen-city, scen-unit: a record of the world's, else a new
  one of the same kind;
- scen-tribe: a camp's tribe: a few, else 0x4b;
- scen-mp-records: the network game's player records (a global, in
  place), as its setup leaves them: each one's texts none or a short name,
  its gender, its kind (none, an AI, a person or the host) and its
  civilization, one of the world's (but the barbarians' where it has
  others).

The kinds but the first three need one of those first among the
arguments (ecx)."""

from __future__ import annotations

import random
import struct

from . import city_turn, unit_move
from .harness import Sparse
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
# The players (player.h): their size and the fields read.
PLAYER_SIZE, PLAYER_ID, PLAYER_RACE, PLAYER_TILES = 0x20E4, 0x1C, 0x20, 0xA8
PLAYER_NEXT_NAME, PLAYER_SMALL_WONDERS, PLAYER_CULTURE = 0x1308, 0x15E8, 0x183C
# The game's (game.h): its generator, players, civilizations and tribes.
GAME_RANDOM, GAME_PLAYERS, GAME_RACES, GAME_TRIBES = 0x5C, 0x68, 0x6C, 0x70
# The cities (city.h) and their vtable's guests.
CITY_OBJECT, CITY_ID, CITY_X, CITY_Y, CITY_OWNER, CITY_NAME = 0x544, 0x20, 0x24, 0x26, 0x28, 0x1E0
CITY_SLOTS = 0x70 // 4
CITY_GUESTS = {0x38: "thiscall1", 0x58: "thiscall1"}
# A victory location (a map building, tile.h): its x and y.
VICTORY_SIZE, VICTORY_X, VICTORY_Y = 0x30, 0x24, 0x28
# The tile's fields (world.TILE) and the bits the code asks.
TILE_TRIBE, TILE_CITY, TILE_UNKNOWN_22, TILE_OVERLAYS, TILE_FEATURES = 0x18, 0x1A, 0x22, 0x28, 0x30
CAMP, FEATURE_15, FEATURE_19 = 1 << 7, 1 << 15, 1 << 19
# The id lists' slots and last.
LIST_SLOTS, LIST_LAST = 0x04, 0x10
# The text labels the code reads: the progress dialog's (Steam, GOG), the
# new game's start's steps (0xae4 to 0xafc in Steam, a dword lower in GOG)
# and "New" (civ3/include/civ3/game/labels.h).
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
         "scen-mp-records": 1}
# The network game's player records (civ3/include/civ3/game/mp_player.h),
# nine of them, by release, and their fields that the start reads: the
# custom leader's texts (0x104 bytes each), the gender, the civilization and
# the kind of player (2 an AI, 3 a person, 4 the host).
MP_RECORDS, MP_RECORD = 9, {"steam": 0x644, "gog": 0x63C}
MP_TEXTS, MP_TEXT, MP_GENDER, MP_CIV, MP_KIND = (0x000, 0x104, 0x208, 0x30C, 0x410), 0x104, 0x514, 0x628, 0x630
FIRST = WORLDS
GUESTS = {k: (("thiscall0", None), ("thiscall1", None), ("thiscall4", None), ("map_continent_count", None))
          for k in WORLDS}


def w32(st, a: int, v: int):
    st.write(a, (v & M32).to_bytes(4, "little"))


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
    cities, city_spots = [], []
    for cid in range(rng.randrange(1, 5)):
        i = rng.randrange(count)
        x, y = spot(i)
        data = Sparse(CITY_OBJECT)
        data.pack_into("<I", 0, city_vtable)
        data.pack_into("<i", CITY_ID, cid)
        data.pack_into("<hhB", CITY_X, x, y, rng.randrange(PLAYERS + 1))
        data[CITY_NAME:CITY_NAME + 24] = name_field(rng.choice(NAMES + (b"Ff", b"Gg")))
        cities.append(place(lay, st, data))
        city_spots.append((x, y))
        w16(st, tiles[i] + TILE_CITY, cid)
    w32(st, places["city_list"] + LIST_SLOTS, place(lay, st, b"".join(
        struct.pack("<iI", -1, 0 if rng.random() < 0.05 else a + 0x1C) for a in cities)))
    w32(st, places["city_list"] + LIST_LAST, len(cities) - 1)
    hut = Sparse(CITY_OBJECT)
    hut.pack_into("<I", 0, city_vtable)
    hut[CITY_OWNER] = rng.randrange(32)
    w32(st, unit_move.HUT_CITY, place(lay, st, hut))
    w32(st, city_turn.SPAWNED_UNIT, lay.place(0x404, 0))

    scenario = places["scenario"]
    # The RACE, PRTO and BLDG records.
    ncivs = rng.randrange(1, 5)
    ntypes = many(6)
    nbuildings = many(5)
    civs = []
    # The civilizations' vtable, whose has_trait (slot 0) the new game's
    # setup and start ask.
    race_vtable = vtable(lay, st, RACE_SLOTS, {0: guests["thiscall1"].entry})
    for k in range(ncivs):
        data = Sparse(RACE_SIZE)
        data.pack_into("<I", 0, race_vtable)
        names = [rng.choice(NAMES) for _ in range(rng.randrange(1, 4))]
        data.pack_into("<I", RACE_NAMES, place(lay, st, b"".join(name_field(n) for n in names)))
        data.pack_into("<i", RACE_NAME_COUNT, len(names))
        data.pack_into("<i", RACE_ID, k if rng.random() < 0.9 else rng.randrange(32))
        data.pack_into("<i", RACE_KING, rng.choice((-1, ntypes)) if rng.random() < 0.2 or not ntypes else
                       rng.randrange(ntypes))
        civs.append(data)
    civ_array = counted(lay, st, civs)
    types = []
    for k in range(ntypes):
        data = Sparse(PRTO_SIZE)
        data.pack_into("<I", PRTO_STRATEGIES, sum(1 << b for b in range(6) if rng.random() < 0.3))
        data.pack_into("<i", PRTO_BASE, -1 if rng.random() < 0.5 else rng.randrange(ntypes))
        types.append(data)
    buildings = []
    for k in range(nbuildings):
        data = Sparse(BLDG_SIZE)
        flags = rng.getrandbits(32) & ~(1 | 0x80000)
        flags |= (1 if rng.random() < 0.4 else 0) | (0x80000 if rng.random() < 0.3 else 0)
        data.pack_into("<I", BLDG_FLAGS, flags)
        chars = rng.getrandbits(32) & ~0xC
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

    owner = lambda kind: (rng.randrange(-1, ncivs + 1) if kind == 2 else rng.randrange(-2, PLAYERS + 1)
                          if rng.random() < 0.97 else rng.getrandbits(32) - (1 << 31))
    kind = lambda kinds: rng.choice(kinds) if rng.random() < 0.95 else rng.getrandbits(32) - (1 << 31)

    def where() -> tuple[int, int]:
        r = rng.random()
        if r < 0.5 and city_spots:
            return rng.choice(city_spots)
        if r < 0.97:
            return spot(rng.randrange(count))
        return rng.choice(((-1, 0), (width, height - 1)))

    slocs = []
    for _ in range(0 if e == 1 or rng.random() < 0.15 else many(8)):
        k = kind((0, 0, 2, 3, 3, 7))
        x, y = where()
        slocs.append(struct.pack("<iiii", k, owner(k), x, y))
    colonies = []
    for _ in range(many(6)):
        k = kind((2, 3, 3, 7))
        x, y = where()
        colonies.append(struct.pack("<iiiii", k, owner(k), x, y, rng.choice((0, 1, 2, 3, 3, 4, -1))))
    city_records = []
    for _ in range(many(6)):
        data = Sparse(CITY_SIZE)
        k = kind((2, 3, 3, 7))
        x, y = where()
        data[2:26] = name_field(rng.choice(NAMES))
        listed = [rng.randrange(-1, nbuildings) for _ in range(rng.randrange(4))] if nbuildings else []
        built = place(lay, st, b"".join(struct.pack("<i", b) for b in listed)) if listed else 0
        culture = rng.choice((0, 1, 10, -5)) if rng.random() < 0.9 else rng.randrange(-100, 1000)
        data.pack_into("<iIiiiiii", 0x1C, k, built, culture, len(listed), owner(k), rng.choice((0, 1, 1, 2, 5)),
                       x, y)
        data.pack_into("<i", 0x44, rng.choice((0, 0, 1)))
        city_records.append(data)
    units = []
    for _ in range(many(8)):
        data = Sparse(UNIT_SIZE)
        k = kind((1, 2, 3, 3, 7))
        x, y = where()
        unit_type = rng.choice((-1, ntypes)) if rng.random() < 0.15 or not ntypes else rng.randrange(ntypes)
        strategy = -1 if rng.random() < 0.6 else rng.choice((0, 1, 2, 5, 33))
        data.pack_into("<iiiiiii", 0x20, k, rng.randrange(4), owner(k) if k != 1 else rng.randrange(-1, 5),
                       unit_type, strategy, x, y)
        data[0x3C:0x3C + 57] = name_field(b"" if rng.random() < 0.6 else b"Custom", 57)
        data.pack_into("<i", 0x78, rng.choice((0, 0, 0, 1)))
        units.append(data)
    for off, coff, recs in ((SC_SLOCS, SC_SLOC_COUNT, slocs), (SC_COLONIES, SC_COLONY_COUNT, colonies),
                            (SC_CITIES, SC_CITY_COUNT, city_records), (SC_UNITS, SC_UNIT_COUNT, units)):
        w32(st, scenario + off, counted(lay, st, recs))
        w32(st, scenario + coff, len(recs))

    # The players, the game and the labels.
    players = places["players"]
    for p in range(32):
        at = players + PLAYER_SIZE * p
        # A player's id is its index (invariants.players).
        values = {PLAYER_ID: p,
                  PLAYER_RACE: rng.randrange(ncivs) if rng.random() < 0.95 else M32,
                  PLAYER_TILES: rng.randrange(80), PLAYER_NEXT_NAME: rng.randrange(4),
                  PLAYER_CULTURE: rng.choice((0, 3, 100)),
                  PLAYER_SMALL_WONDERS: place(lay, st, b"".join(
                      struct.pack("<i", rng.choice((-1, -1, 0, 2))) for _ in range(max(nbuildings, 1))))}
        for off, v in values.items():
            w32(st, at + off, v)
            for name, field in (("players_id", PLAYER_ID), ("players_race", PLAYER_RACE),
                                ("players_small_wonder_cities", PLAYER_SMALL_WONDERS)):
                if field == off and name in places and places[name] != players + off:
                    w32(st, places[name] + PLAYER_SIZE * p, v)
    game = places["game"]
    w32(st, game + GAME_RANDOM, rng.getrandbits(32))
    w32(st, game + GAME_PLAYERS, rng.getrandbits(32) if rng.random() < 0.8 else M32)
    w32(st, game + GAME_RACES, rng.getrandbits(32) if rng.random() < 0.8 else M32)
    # The game's tribes random bytes, the driver's fill.
    label = place(lay, st, b"New\0")
    progress = place(lay, st, b"Placing\0")
    table = Sparse(max(LABELS) + 4)
    for o in LABELS:
        table.pack_into("<I", o, label if o < 0x400 else progress)
    w32(st, places["text_labels"], place(lay, st, table))
    w32(st, places["screen_player"], rng.choice((0, 1, 2, 31)))

    ctx["scen"] = {"ncivs": ncivs, "colonies": colonies, "cities": city_records, "units": units,
                   "arrays": {k: read32(st, scenario + off)
                              for k, off in (("colony", SC_COLONIES), ("city", SC_CITIES), ("unit", SC_UNITS))},
                   "make": {"colony": lambda: colonies[0] if colonies else struct.pack("<iiiii", 3, 1, 0, 0, 0),
                            "city": lambda: city_records[0] if city_records else bytes(CITY_SIZE),
                            "unit": lambda: units[0] if units else bytes(UNIT_SIZE)}}
    return ctx["scen"]


def value(rng: random.Random, lay, st, base: str, edge: int | None, ctx: dict, places: dict[str, int],
          guests) -> int:
    """A value of one of KINDS, with the edge'th case in edge states."""
    if base in WORLDS:
        make_world(rng, lay, st, places, guests, ctx, edge if base == "scen-map" else None)
        return {"scen-map": places.get("map"), "scen-scenario": places.get("scenario"),
                "scen-barbarians": places.get("players")}[base]
    w = ctx.get("scen")
    if w is None:
        raise RuntimeError(f"a {base} argument needs a scen- world before it")
    if base == "scen-count":
        return [0, 1, PLAYERS][edge] if edge is not None else rng.randrange(1, PLAYERS + 1)
    if base == "scen-civs":
        pick = lambda: (rng.randrange(w["ncivs"]) if rng.random() < 0.6 else
                        rng.choice((-2, -2, -1, w["ncivs"])))
        civs = [[-2] * 9, [k % w["ncivs"] for k in range(9)], None][edge] if edge is not None else None
        civs = civs or [pick() for _ in range(9)]
        return place(lay, st, b"".join(struct.pack("<i", c) for c in civs))
    if base == "scen-player":
        return ([1, 0, M32, 31][edge] if edge is not None else
                rng.randrange(1, PLAYERS + 1) if rng.random() < 0.9 else rng.choice((0, M32)))
    if base == "scen-civ":
        return [0, M32][edge] if edge is not None else rng.randrange(w["ncivs"]) if rng.random() < 0.9 else M32
    if base in ("scen-colony", "scen-city", "scen-unit"):
        what = base[5:]
        records = w[{"colony": "colonies", "city": "cities", "unit": "units"}[what]]
        size = {"colony": CLNY_SIZE, "city": CITY_SIZE, "unit": UNIT_SIZE}[what]
        if records and (edge == 0 or edge is None and rng.random() < 0.8):
            return w["arrays"][what] + size * rng.randrange(len(records))
        return place(lay, st, w["make"][what]())
    if base == "scen-mp-records":
        size = MP_RECORD[ctx["release"]]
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
            data.pack_into("<i", at + MP_CIV, rng.randrange(1, w["ncivs"]) if w["ncivs"] > 1 else 0)
            data.pack_into("<i", at + MP_KIND, kind)
        return data
    # scen-tribe
    return [0x4B, 0][edge] if edge is not None else rng.randrange(4) if rng.random() < 0.8 else 0x4B
