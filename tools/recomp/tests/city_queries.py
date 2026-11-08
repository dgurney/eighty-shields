"""The cities' queries for the overrides suite (gen_overrides.py;
civ3/game/city_queries.cpp).
gen_overrides registers the kinds among its combined ones, whose edge cases
combine:

- city-world: the address of a city of a world, which the kind writes to
  the named globals the queries read: the scenario's BLDG records (a few,
  none or one in the edge states, CITY_WORLDS), with the flags,
  characteristics and wonders' flags the queries test, the techs that make
  them obsolete, their resources, governments and required buildings; its
  TECH count, GOOD count and PRTO records (whose upgrades are chains to
  later types, and whose abilities include the army's and the golden
  age's); the RULE's city levels' sizes and defence bonuses and the
  fortress's; the map's landmasses (CONT records whose tile counts are
  around 20); the game's masks of who knows a tech, its great wonders'
  cities, the players in the game and the turn; and the first four players'
  ids, governments, capitals, golden ages, science ages, small wonders'
  cities and tables of improvements without building them, whose buckets
  hold buildings' keys of all cities and of the two landmasses (none in
  some), with one past their end, and whose key_index is the callback
  hash_key_index. In some worlds the buildings need nothing but their
  resources on the city's tiles. The city list
  holds a few cities of those players on the map-world's tiles, whose tiles
  have their ids and mostly their owners' territory; the city is one of
  them, each on a tile of its own. Its improvements are a few of the world's
  buildings, its resources some of the GOODs', its size around the levels'
  and its yields small;
- city-world-units: the cities of such a world, around the unit of a
  units' world (unit_queries.py's query-unit), with its rules and players,
  for the tiles a city controls;
- city-building: a BLDG record of the world, the first, the last or any
  (a world that asks of one has one at least); city-building-or-none: such
  a record, or none (-1);
- city-resource, city-unit-type: a GOOD or PRTO record of the world: mostly
  one it has, else -1, its count or one past it;
- city-neighbor: neighbor_offset's index of one of the 21 tiles of a
  city, mostly, else 0, 21, -1 or any;
- city-at-x, city-at-y: a city-world's (which the first makes), and a place
  of it, mostly its city's, else around it or another of the map;
- city-player: a player whose sight of a tile counts: one of the first,
  -1, 0, 31 or any;
- city-unbuilt: the bytes of a city before its constructor, whose
  allocations then do not fail;
- city-bitmap, city-bit: a bitmap (city.h) of 256 random bits and their
  counts, with room around it, and a bit of it, a building's index as the
  game's callers pass.

The kinds but the first of each pair need it first among the arguments
(ecx, or x)."""

from __future__ import annotations

import random
import struct

from . import harness, unit_queries

M32 = 0xFFFFFFFF

# A city (civ3/include/civ3/game/city.h), as far as the queries and the
# city's turn (city_turn.py) read it (up to its extra shields), the rest
# random bytes.
CITY_SIZE, CITY_ITEM = 0x3C0, 0x1C
# The whole object, as operator new gives it to the constructor.
CITY_OBJECT_SIZE = 0x544
CITY = {"id": (0x20, "<i"), "x": (0x24, "<H"), "y": (0x26, "<H"), "owner": (0x28, "B"), "status": (0x30, "<I"),
        "build_never": (0x38, "<I"), "build_often": (0x3C, "<I"),
        "shields": (0x44, "<i"), "resources": (0x9C, "<I"), "size": (0x138, "<I")}
CITY_YIELDS, CITY_IMPROVEMENTS, CITY_IMPROVEMENTS_TOO = 0x244, 0x274 + 0x1C, 0x2B8 + 0x1C
# A player's fields (player.h), and their named globals, which hold the
# first player's: the code reads each player's at that one plus its index
# times the size, where the tester keeps them apart from `players`.
PLAYER_SIZE = 0x20E4
PLAYER = {"id": (0x1C, "players_id"), "capital": (0x2C, "players_capital"),
          "golden_age_end": (0x3C, "players_golden_age_end"), "government": (0xA0, "players_government"),
          "unknown_15d0": (0x15D0, None), "unknown_15d4": (0x15D4, None), "unknown_15e8": (0x15E8, None)}
PLAYER_HASH, HASH_SIZE = 0x20D0, 0x14
PLAYERS = 4
# A BLDG record (biq/building.h) and the fields the queries read.
BUILDING_SIZE = 0x110
BUILDING = {"doubles_happiness_of": 0x84, "gain_in_every_city": 0x88, "gain_on_continent": 0x8C,
            "required_building": 0x90, "cost": 0x94, "required_tech": 0xDC, "armies_required": 0xFC,
            "unit_produced": 0x108, "culture": 0x98, "naval_bombard_defence": 0xA0, "naval_defence_bonus": 0xA8,
            "happy_all_cities": 0xB0, "happy": 0xB4, "unhappy_all_cities": 0xB8, "unhappy": 0xBC,
            "air_power": 0xC4, "naval_power": 0xC8, "pollution": 0xCC, "production": 0xD0,
            "unit_frequency": 0x10C, "bombard_defence": 0x9C, "defence_bonus": 0xA4,
            "maintenance": 0xAC, "required_building_count": 0xC0, "required_government": 0xD4,
            "spaceship_part": 0xD8, "obsolete_by": 0xE0, "required_resources": 0xE4, "flags": 0xEC,
            "characteristics": 0xF0, "small_wonder_flags": 0xF4, "wonder_flags": 0xF8}
# The bits of those that the queries and what they call test.
FLAGS = (0, 5, 6, 11, 12, 13, 14, 15, 19, 20, 21, 31)
CHARACTERISTICS = (0, 2, 3, 6)
SMALL_WONDER_FLAGS, WONDER_FLAGS = (1, 2, 5), (7, 10, 12)
# A PRTO record (biq/unit_type.h): its upgrade, resources, abilities and
# class.
TYPE_SIZE = 0x138
TYPE = {"upgrade_to": 0x78, "required_resources": 0x7C, "abilities": 0x88, "unit_class": 0x9C, "more_abilities": 0x130,
        "population_cost": 0x68}
ABILITIES = (0x0F, 0x12)
# The game's (game.h): the players in it, its turn, who knows each tech and
# its great wonders' cities.
GAME_PLAYER_BITS, GAME_TURN, GAME_KNOWN, GAME_WONDER_CITIES = 0x68, 0x54, 0x4F4, 0x4F8
KNOWN = 20
# The map's landmasses (map.h's Continent) as many as the stubs of the
# largest adjacent sea give (gen_overrides' OWNER), and their tile counts.
CONTINENT_SIZE, CONTINENT_TILES, CONTINENTS = 0x28, 0x24, 8
# The city list's slots and last (id_list.h).
LIST_SLOTS, LIST_LAST = 0x04, 0x10
LIST_FREE_HEAD, LIST_FREE_COUNT, LIST_CAPACITY = 0x08, 0x0C, 0x14
CITIES = 6
# The edge states' worlds: the building count, the owner's capital (none,
# the city or another), its table of improvements without building them
# (none, empty, or with keys) and its government's requirements.
CAPITALS = ("none", "city", "other")
# A city's buildings are as many as the scenario's BLDG records, which every
# scenario file of the install has 20 to 83 of (real_biq.counts): the world
# has the fewest of them, as the cities' arrays and the tables have room for.
CITY_WORLDS = [(20, "other", "keys"), (25, "city", "keys"), (20, "none", "none"), (27, "city", "empty"),
               (20, "other", "keys"), (25, "none", "keys")]
BUILDING_COUNTS = (20, 20, 25, 27)
BUILDING_EDGES, RESOURCE_EDGES, TYPE_EDGES, NEIGHBOR_EDGES, PLAYER_EDGES, BIT_EDGES = 2, 5, 2, 7, 6, 8
KINDS = {"city-world": len(CITY_WORLDS), "city-world-units": len(CITY_WORLDS), "city-building": BUILDING_EDGES,
         "city-building-or-none": BUILDING_EDGES + 1,
         "city-resource": RESOURCE_EDGES, "city-unit-type": TYPE_EDGES, "city-neighbor": NEIGHBOR_EDGES,
         "city-unbuilt": 1, "city-at-x": 2, "city-at-y": 2, "city-player": PLAYER_EDGES, "city-bitmap": 1,
         "city-bit": BIT_EDGES}
# The kinds that make a world, before those that take from it.
FIRST = ("city-world", "city-world-units", "city-at-x", "city-bitmap")
# The callbacks the kinds' worlds use: the tables' key_index, and the
# civilizations' has_trait of a units' world.
GUESTS = {"city-world": (("hash_key_index", None),), "city-at-x": (("hash_key_index", None),),
          "city-world-units": (("hash_key_index", None), ("thiscall1", None))}
# The bitmap's room before it, its bytes with those a bit index of 0x800
# reaches, and its own 256 bits after its DataIO, which the state draws,
# with their counts (city.h's Bitmap; the room and the DataIO are the
# driver's fill).
BITMAP_BEFORE, BITMAP_ROOM, BITMAP_BYTES, BITMAP_BITS = 0x40, 0x140, 0x20, 0x1C


def w32(st, a: int, v: int):
    st.write32(a, v)


def place(lay, st, data: bytes) -> int:
    a = lay.place(len(data), 0)
    st.write(a, data)
    return a


def few(rng: random.Random, bits: tuple[int, ...], share: float) -> int:
    """A mask of a few of `bits`, now and then with others."""
    return unit_queries.few(rng, bits, share)


def small(rng: random.Random, n: int) -> int:
    """An index of n mostly, else -1, n or any."""
    r = rng.random()
    return rng.randrange(n) if n and r < 0.75 else M32 if r < 0.9 else n if r < 0.95 else rng.getrandbits(32)


def buildings(rng: random.Random, n: int, techs: int, goods: int, plain: bool, types: int = 0) -> harness.Sparse:
    """n BLDG records of random bytes but for the fields the queries read,
    and those that name other records, which name ones the world has (of
    its `types` PRTO records); `plain` ones need nothing but their resources
    on the city's tiles."""
    data = harness.Sparse(BUILDING_SIZE * max(n, 1))
    for i in range(n):
        at = BUILDING_SIZE * i
        # The improvement it doubles the happiness of, or none, one of the
        # first 20, as the install's scenarios name.
        values = {"doubles_happiness_of": rng.randrange(-1, max(min(n, 20), 1)),
                  "required_building": M32 if rng.random() < 0.6 else rng.randrange(n),
                  "bombard_defence": rng.choice((0, 0, 0, 1, 2, 8)), "defence_bonus": rng.choice((0, 25, 50, 100)),
                  "maintenance": rng.randrange(5), "required_building_count": rng.choice((1, 1, 2, 5)),
                  "required_government": M32 if rng.random() < 0.7 else rng.randrange(4),
                  "spaceship_part": M32 if rng.random() < 0.8 else rng.randrange(3),
                  "obsolete_by": M32 if rng.random() < 0.5 or not techs else rng.randrange(techs),
                  # Bit 31 of its flags, which the reader moves (from_wonder_bit_15,
                  # civ3/game/biq/building.cpp), on its own as real games' records have it.
                  "flags": few(rng, FLAGS[:-1], 0.25) if rng.random() < 0.9 else 1 << 31,
                  "characteristics": few(rng, CHARACTERISTICS, 0.25),
                  "small_wonder_flags": few(rng, SMALL_WONDER_FLAGS, 0.3), "wonder_flags": few(rng, WONDER_FLAGS, 0.4)}
        # The records it names (an improvement it gives each city or each of
        # the landmass's, the tech it needs and the unit it makes), a cost and
        # the armies it needs, as the editor allows them.
        # The stock rules' (all real games' records): a wonder's gift is the
        # improvement 3 in every city, or one of a few on its landmass.
        values |= {"gain_in_every_city": M32 if rng.random() < 0.85 or n <= 3 else 3,
                   "gain_on_continent": M32 if rng.random() < 0.85 else
                   rng.choice([g for g in (1, 2, 3, 7, 15, 17, 20) if g < n] or [M32]),
                   "required_tech": M32 if rng.random() < 0.5 or not techs else rng.randrange(techs),
                   "unit_produced": M32 if rng.random() < 0.8 or not types else rng.randrange(types),
                   "cost": rng.choice((1, 4, 10, 30)), "armies_required": rng.choice((0, 0, 0, 1, 2))}
        # And its effects, small as the editor's are (the city screen draws
        # an icon for each).
        values |= {f: rng.choice((0, 0, 1, 2, 3)) for f in (
            "culture", "happy_all_cities", "happy", "unhappy_all_cities", "unhappy", "air_power", "naval_power",
            "pollution", "production")}
        values |= {"naval_bombard_defence": rng.choice((0, 0, 25, 50)),
                   "naval_defence_bonus": rng.choice((0, 0, 25, 50)), "unit_frequency": rng.choice((1, 1, 2, 5))}
        for field, v in values.items():
            data.pack_into("<I", at + BUILDING[field], v & M32)
        for k in range(2):
            r = M32 if rng.random() < 0.5 or not goods else rng.randrange(goods)
            data.pack_into("<I", at + BUILDING["required_resources"] + 4 * k, r & M32)
        if plain:
            for field, v in (("required_building", M32), ("bombard_defence", 0), ("required_government", M32),
                             ("obsolete_by", M32), ("flags", 1 << 31), ("characteristics", 0),
                             ("small_wonder_flags", 0)):
                data.pack_into("<I", at + BUILDING[field], v & M32)
    return data


def unit_types(rng: random.Random, n: int, goods: int) -> harness.Sparse:
    """n PRTO records: upgrades to later ones (so that the recursion over
    them ends), resources, abilities, classes and population costs, the
    rest random."""
    data = harness.Sparse(TYPE_SIZE * n)
    for i in range(n):
        at = TYPE_SIZE * i
        later = list(range(i + 1, n))
        values = {"upgrade_to": rng.choice(later) if later and rng.random() < 0.6 else M32,
                  # Only an ability from 32 on reads more_abilities, which no caller asks
                  # for (coverage.EXCEPTIONS, unit_type_has_ability).
                  "abilities": few(rng, ABILITIES, 0.3), "more_abilities": 0,
                  "unit_class": rng.choice((0, 0, 1, 1, 2)),
                  "population_cost": rng.choice((0, 0, 0, 1, 2))}
        for field, v in values.items():
            data.pack_into("<I", at + TYPE[field], v & M32)
        for k in range(3):
            r = M32 if rng.random() < 0.6 else rng.randrange(goods) if goods and rng.random() < 0.9 else goods
            data.pack_into("<I", at + TYPE["required_resources"] + 4 * k, r & M32)
    return data


def hash_table(rng: random.Random, lay, st, kind: str, n: int, vtable: int) -> bytes:
    """A player's table of improvements without building them (player.h's
    PlayerHash): its vtable, and none (`none`, as the constructor leaves
    it, with its mask 0x1f) or the 32 buckets that real games' tables have,
    of which a few hold keys (`keys`: a building's for all cities, or of
    one of the two landmasses, as many as real games' have, up to 2), the
    others free (-1), as `empty`'s all are."""
    count = 0 if kind == "none" else HASH_BUCKETS
    buckets, used = 0, 0
    if kind != "none":
        keys = [M32] * count
        if kind != "empty":
            for i in rng.sample(range(count), rng.randrange(1, 3)):
                keys[i] = rng.randrange(max(n, 1)) if rng.random() < 0.5 else \
                    rng.randrange(1, 3) * n + rng.randrange(max(n, 1))
                used += 1
        # And a bucket past the end with a building's key, which a look-up
        # that probes one too far finds.
        keys.append(rng.randrange(max(n, 1)))
        buckets = place(lay, st, b"".join(struct.pack("<II", k & M32, rng.getrandbits(32)) for k in keys))
    return struct.pack("<IIiiI", vtable, buckets, used, count, HASH_MASK)


# The buckets of a player's table that real games have, and its mask, the
# constructor's (player.h).
HASH_BUCKETS, HASH_MASK = 32, 0x1F


# A city's status flags as real games' cities have them.
CITY_STATUSES = (0, 0, 1, 2, 8, 10, 16, 18, 20, 24, 32, 33, 34, 40, 42)


def city_object(rng: random.Random, cid: int, x: int, y: int, owner: int, n: int, goods: int) -> harness.Sparse:
    """A city of random bytes but for the fields the queries read: its
    improvements a few of the n buildings, its resources a few of the GOODs'
    and its size around the city levels' (3 to 12)."""
    data = harness.Sparse(CITY_SIZE)
    values = {"id": cid, "x": x, "y": y, "owner": owner, "status": rng.choice(CITY_STATUSES),
              "shields": rng.choice((0, 1, 2, 10)),
              # The governor's kinds of builds it never makes and makes often,
              # mostly none.
              "build_never": rng.choice((0, 0, 0, 1, 2, 3)), "build_often": rng.choice((0, 0, 0, 1, 4, 0x10)),
              "resources": sum(1 << g for g in range(min(goods, 32)) if rng.random() < 0.4),
              "size": rng.choice((1, 3, 4, 7, 8, 12, 13)) if rng.random() < 0.95 else rng.choice((0, 30, 35))}
    for field, v in values.items():
        off, fmt = CITY[field]
        data.pack_into(fmt, off, v if fmt == "<i" else v & {"B": 0xFF, "<H": 0xFFFF}.get(fmt, M32))
    for k in range(12):
        data.pack_into("<i", CITY_YIELDS + 4 * k, rng.randrange(-2, 40) if rng.random() < 0.95 else
                         rng.choice((0, 200, 1000)))
    bits = bytearray(rng.randbytes(32)) if rng.random() < 0.1 else bytearray(32)
    for b in range(n):
        if rng.random() < 0.5:
            bits[b >> 3] |= 1 << (b & 7)
    data[CITY_IMPROVEMENTS:CITY_IMPROVEMENTS + 32] = bits
    # And its copy, which the game sets with it (city.h's improvements_too).
    data[CITY_IMPROVEMENTS_TOO:CITY_IMPROVEMENTS_TOO + 32] = bits
    return data


def set_player(st, places: dict[str, int], k: int, field: str, v: int):
    """A player's field where `players` has it, and at its named global."""
    off, named = PLAYER[field]
    w32(st, places["players"] + PLAYER_SIZE * k + off, v)
    if named in places:
        w32(st, places[named] + PLAYER_SIZE * k, v)


def make_world(rng: random.Random, lay, st, places: dict[str, int], guests, ctx: dict, edge: int | None,
               units: bool) -> int:
    """A city's world (the module's doc), and the city."""
    m = ctx.get("world-map")
    if m is None:
        raise RuntimeError("a city-world needs a map-world for its map")
    if units:
        unit_queries.make_world(rng, lay, st, places, guests, ctx, None)
    if edge is not None:
        n, capital, table = CITY_WORLDS[edge]
    else:
        # One of BUILDING_COUNTS, by a draw of 0 to 9.
        n = BUILDING_COUNTS[(rng.randrange(1, 10) if rng.random() < 0.9 else rng.choice((0, 1))) % len(BUILDING_COUNTS)]
        capital, table = rng.choice(CAPITALS), rng.choice(("none", "empty", "keys", "keys", "keys"))
    # A world whose kinds need a city the list has (a spy's target's
    # capital): its own city and the next in their slots, the list whole.
    needed = ctx.get("cities-needed", False)
    techs = rng.randrange(KNOWN - 4, KNOWN + 1)
    goods = rng.randrange(1, 8)
    ntypes = rng.randrange(2, 7)
    if units:
        # A units' world's own rules: its PRTO records, and its BLDG records
        # (unit_queries.wonders'), which the cities' improvements are of.
        ntypes = ctx["unit-rules"]["n"]
        n = unit_queries.read32(st, places["scenario_building_count"])
    w, h = m["width"], m["height"]

    # The rules, the largest objects first; a units' world keeps its own,
    # as the tiles a city controls need no more.
    buildings_at = None
    # The GOOD records' count, of the goods the world's records and tiles
    # name (invariants.tile).
    w32(st, places["scenario_good_count"], goods)
    if not units:
        w32(st, places["scenario_building_count"], n)
        buildings_at = place(lay, st, buildings(rng, n, techs, goods, rng.random() < 0.3, ntypes))
        w32(st, places["scenario_buildings"], buildings_at)
        w32(st, places["scenario_tech_count"], techs)
        types_at = place(lay, st, unit_types(rng, ntypes, goods))
        w32(st, places["scenario_unit_types"], types_at)
        w32(st, places["scenario_unit_type_count"], ntypes)
    # The cities, of the first players, on tiles of the map: the city near
    # the units' unit for a units' world.
    # A city is on a tile of the map: one whose coordinates' sum is even.
    def on_map(x: int, y: int) -> tuple[int, int]:
        x, y = min(max(x, 0), w - 1), min(max(y, 0), h - 1)
        return (x if (x + y) % 2 == 0 else x + 1 if x + 1 < w else x - 1), y
    if units and "x" in ctx.get("query", {}):
        ux, uy = ctx["query"]["x"], ctx["query"]["y"]
        cx, cy = on_map(ux + rng.randrange(-2, 3), uy + rng.randrange(-2, 3))
    else:
        cx, cy = on_map(rng.randrange(w), rng.randrange(h))
    count = min(rng.randrange(2, CITIES + 1), (w >> 1) * h)
    own = rng.randrange(count)
    addresses, owners, tiles = [], [], []
    # Each city on a tile of its own, as the game founds none on another's.
    taken = {(w >> 1) * cy + (cx >> 1)}
    for cid in range(count):
        if cid == own:
            x, y = cx, cy
        else:
            while True:
                x, y = on_map(rng.randrange(w), rng.randrange(h))
                if (w >> 1) * y + (x >> 1) not in taken:
                    break
            taken.add((w >> 1) * y + (x >> 1))
        # Never the barbarians (player 0), who raid a city rather than take
        # it (player_capture_city, 0x00563410) and own none in any
        # of the install's scenarios.
        owner = rng.randrange(1, PLAYERS)
        addresses.append(place(lay, st, city_object(rng, cid, x, y, owner, n, goods)))
        owners.append(owner)
        tiles.append(None)
        if 0 <= x < w and 0 <= y < h:
            t = tiles[-1] = unit_queries.tile_of(m, x, y)
            st.write(t + 0x1A, cid.to_bytes(2, "little", signed=True))
            # And its owner, the byte its city_owner's guest answers by.
            st.write(t + 0x21, bytes([owner]))
    items = []
    for cid in range(count):
        items.append(0 if rng.random() < 0.05 and not (needed and cid in (own, (own + 1) % count)) else addresses[cid] + CITY_ITEM)
    # The last slot in use, none below a city's.
    top = max((cid for cid in range(count) if items[cid]), default=-1)
    last = count - 1 if rng.random() < 0.95 or needed else rng.randrange(top, count)
    # The free slots below the last chained, each to the next (id_list.h),
    # and the list's room past its slots (unit_queries.capacity).
    free = [cid for cid in range(last) if not items[cid]]
    nexts = {f: (free[k + 1] if k + 1 < len(free) else -1) for k, f in enumerate(free)}
    w32(st, places["city_list"] + LIST_SLOTS, place(lay, st, b"".join(
        struct.pack("<iI", nexts.get(cid, -1), i) for cid, i in enumerate(items)) + unit_queries.spare_slots(count)))
    w32(st, places["city_list"] + LIST_LAST, last)
    for off_, v in ((LIST_FREE_HEAD, free[0] if free else -1), (LIST_FREE_COUNT, len(free)),
                    (LIST_CAPACITY, unit_queries.capacity(count))):
        w32(st, places["city_list"] + off_, v)
    # The tiles' territory: mostly the city's owner's.
    city_owner = owners[own]
    for t in m["pool"] + [m["dummy"]]:
        st.write(t + 0x05, bytes([city_owner if rng.random() < 0.6 else rng.randrange(32)]))

    ctx["city-query"] = {"n": n, "goods": goods, "types": ntypes, "x": cx, "y": cy, "owners": sorted(set(owners)),
                         "cities": addresses, "city_owners": owners, "city_tiles": tiles, "own": own, "owner": city_owner,
                         "types_at": None if units else types_at, "buildings_at": buildings_at,
                         "listed": [cid for cid in range(count) if items[cid] and cid <= last]}
    # The map's landmasses (CONT records whose tile counts are around 20),
    # which a city's landmass indexes, a units' world's too.
    continents = lay.place(CONTINENT_SIZE * CONTINENTS, 0)
    for i in range(CONTINENTS):
        w32(st, continents + CONTINENT_SIZE * i + CONTINENT_TILES, rng.choice((1, 20, 21, 300)))
    w32(st, places["map_continents"], continents)
    if units:
        # Each player's capital, its first city in the list or none, as a
        # player has one where it has cities (invariants.cities).
        for k in range(PLAYERS):
            mine = [c for c in range(count) if owners[c] == k and items[c] and c <= last]
            set_player(st, places, k, "capital", mine[0] if mine else -1)
        return addresses[own]
    # The city levels' largest sizes (RULE's, which the editor gives 0 to
    # 1000; the rules' 6 and 12), small now and then, as a scenario's, so
    # that a city's citizens are over them.
    small_levels = rng.random() < 0.4
    sizes = [rng.choice((2, 3)), rng.choice((4, 5)), 1000] if small_levels else \
        [rng.choice((4, 6, 8)), rng.choice((8, 12, 16)), 1000]
    for k, v in enumerate(sizes):
        w32(st, places["scenario_city_level_max_size"] + 4 * k, v)
        w32(st, places["scenario_city_level_defence_bonus"] + 4 * k, rng.choice((0, 50, 100)))
    w32(st, places["scenario_fortress_defence_bonus"], rng.choice((0, 50, 100)))
    game = places["game"]
    # Who knows each tech, a bit per player (game.h's per_tech_1), of the
    # world's players.
    w32(st, game + GAME_KNOWN, place(lay, st, b"".join(rng.getrandbits(PLAYERS).to_bytes(4, "little")
                                                         for _ in range(KNOWN))))
    w32(st, game + GAME_WONDER_CITIES, place(lay, st, unit_queries.city_ids(rng, n)))
    # The players in the game: of the first, which the world sets up, as
    # the game's are; the city's owner mostly among them.
    w32(st, game + GAME_PLAYER_BITS, rng.getrandbits(PLAYERS) | 1 << city_owner if rng.random() < 0.7 else
        rng.getrandbits(PLAYERS))
    w32(st, game + GAME_TURN, rng.randrange(100))

    # The first players.
    slots = [guests["hash_key_index"].entry if k == 6 else rng.getrandbits(32) for k in range(7)]
    vtable = place(lay, st, b"".join(v.to_bytes(4, "little") for v in slots))
    unit_queries.player_ids(st, places)
    for k in range(PLAYERS):
        government = rng.randrange(4)
        set_player(st, places, k, "government", government)
        if k == city_owner:
            ctx["city-query"]["government"] = government
        # A capital is none or a city of the player's own (invariants.cities).
        mine = [c for c in range(count) if owners[c] == k and items[c] and c <= last]
        others = [c for c in mine if c != own]
        cap = {"none": -1, "city": own, "other": rng.choice(others) if others else -1}[capital] if k == city_owner \
            else rng.choice(mine + [-1])
        set_player(st, places, k, "capital", cap)
        set_player(st, places, k, "golden_age_end", M32 if rng.random() < 0.5 else rng.randrange(100))
        # A bool and a small count, as real games' players have them.
        set_player(st, places, k, "unknown_15d0", rng.randrange(2))
        set_player(st, places, k, "unknown_15d4", rng.randrange(26))
        set_player(st, places, k, "unknown_15e8", place(lay, st, unit_queries.city_ids(rng, n)))
        data = hash_table(rng, lay, st, table if k == city_owner else rng.choice(("none", "keys")), n, vtable)
        st.write(places["players"] + PLAYER_SIZE * k + PLAYER_HASH, data)
        st.write(places["players_hash"] + PLAYER_SIZE * k, data)
    return addresses[own]


def value(rng: random.Random, lay, st, base: str, edge: int | None, ctx: dict, places: dict[str, int],
          guests) -> int:
    """A value of one of KINDS, with the edge'th case in edge states."""
    if base in ("city-world", "city-world-units"):
        return make_world(rng, lay, st, places, guests, ctx, edge, base == "city-world-units")
    if base == "city-unbuilt":
        # The game's operator new gives a city its bytes and the
        # constructor's allocations of its parts are never checked, so none
        # fails (gen_overrides.make_args).
        ctx["allocations-hold"] = True
        return lay.place(CITY_OBJECT_SIZE, 0)
    if base == "city-bitmap":
        a = lay.place(BITMAP_BEFORE + BITMAP_ROOM, 0) + BITMAP_BEFORE
        st.write(a + BITMAP_BITS, rng.randbytes(BITMAP_BYTES) + struct.pack("<ii", 8 * BITMAP_BYTES, BITMAP_BYTES))
        ctx["city-bitmap"] = a
        return a
    if base == "city-bit":
        e = edge if edge is not None else rng.choices(range(BIT_EDGES + 1), (1,) * BIT_EDGES + (12,))[0]
        # A building's index, of the bitmap's 256 bits, as the game's
        # callers pass (cities' improvements are BLDG records).
        return [0, 7, 8, 0xFF, 1, 0x80, 0x7F, 0xF8, rng.randrange(0x100)][e]
    if base == "city-at-x":
        make_world(rng, lay, st, places, guests, ctx, None, False)
    q = ctx.get("city-query")
    if q is None:
        raise RuntimeError(f"a {base} argument needs a city-world before it")
    if base in ("city-at-x", "city-at-y"):
        centre, size = (q["x"], ctx["world-map"]["width"]) if base == "city-at-x" else \
            (q["y"], ctx["world-map"]["height"])
        if edge == 0 or edge is None and rng.random() < 0.6:
            return centre & M32
        # Else another tile of the map, as the callers pass (wrapped).
        return rng.choice((centre + 1, centre - 2, 0, size - 1, centre + rng.randrange(-3, 4))) % size
    if base == "city-building":
        e = edge if edge is not None else rng.choices(range(BUILDING_EDGES + 1), (1,) * BUILDING_EDGES + (10,))[0]
        # One the scenario has: the game asks of none past its count.
        b = [0, q["n"] - 1, rng.randrange(q["n"])][e]
        if ctx.get("function") == "city_can_build_improvement" and rng.random() < 0.7:
            # Ask about an unbuilt improvement with one requirement at a
            # time. Independent requirements usually reject it before the
            # city checks its coast, water, size and worked resources.
            city = q["cities"][q["own"]]
            for off in (CITY_IMPROVEMENTS, CITY_IMPROVEMENTS_TOO):
                at = city + off + 4 * (b >> 5)
                w32(st, at, unit_queries.read32(st, at) & ~(1 << (b & 31)))
            owner = places["players"] + PLAYER_SIZE * q["owner"] + PLAYER_HASH
            st.write(owner + 4, bytes(12))
            if "players_hash" in places:
                st.write(places["players_hash"] + PLAYER_SIZE * q["owner"] + 4, bytes(12))
            at = q["buildings_at"] + BUILDING_SIZE * b
            mode = rng.randrange(11)
            fields = {"obsolete_by": M32, "required_government": M32, "required_building": M32,
                      "bombard_defence": int(mode == 8), "small_wonder_flags": 1 << 5 if mode == 9 else 0,
                      "characteristics": 8 if mode == 9 else int(mode == 7),
                      "flags": 1 << (0, 11, 12, 14, 15, 19, 31)[mode] if mode < 7 else 0}
            if mode == 10 and q["n"] > 1:
                fields["required_building"] = (b + 1) % q["n"]
                fields["required_building_count"] = 1
            for field, v in fields.items():
                w32(st, at + BUILDING[field], v)
            st.write(at + BUILDING["required_resources"], struct.pack("<ii", 0 if mode == 6 else -1, -1))
            if mode == 6:
                w32(st, city + CITY["resources"][0], unit_queries.read32(st, city + CITY["resources"][0]) | 1)
        return b
    if base == "city-building-or-none":
        # Or none (-1), a BLDG record's requirement of none, which whether a
        # city has an improvement answers.
        e = edge if edge is not None else rng.choices(range(BUILDING_EDGES + 2), (1,) * (BUILDING_EDGES + 1) + (10,))[0]
        # None only where real games' callers pass it (ranges.recorded_outside).
        none = M32 if base in ctx.get("negative-kinds", ()) else rng.randrange(q["n"])
        return [none, 0, q["n"] - 1, rng.randrange(q["n"])][e]
    if base == "city-resource":
        e = edge if edge is not None else rng.choices(range(RESOURCE_EDGES + 1), (1,) * RESOURCE_EDGES + (10,))[0]
        # And past the GOODs only so where real games' callers pass it.
        neg = base in ctx.get("negative-kinds", ())
        return [M32 if neg else 0, 0, q["goods"] - 1, q["goods"], 0x80000000 if neg else rng.randrange(q["goods"]),
                rng.randrange(q["goods"])][e] & M32
    if base == "city-unit-type":
        e = edge if edge is not None else rng.choices(range(TYPE_EDGES + 1), (1, 1, 8))[0]
        return [0, q["types"] - 1, rng.randrange(q["types"])][e]
    if base == "city-neighbor":
        e = edge if edge is not None else rng.choices(range(NEIGHBOR_EDGES + 1), (1,) * NEIGHBOR_EDGES + (12,))[0]
        # One of the city's 21 tiles (0 its own), as the game's callers pass.
        return [0, 1, 8, 20, 19, 10, 5, rng.randrange(1, 21)][e]
    # city-player
    e = edge if edge is not None else rng.choices(range(PLAYER_EDGES + 1), (1,) * PLAYER_EDGES + (8,))[0]
    # A player, or none (-1).
    return [M32, 0, 31, 1, rng.randrange(32), rng.randrange(32), rng.choice(q["owners"])][e]
