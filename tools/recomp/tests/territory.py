"""Territory for the overrides suite (gen_overrides.py; civ3/game/territory.cpp,
docs/re/map.md, "Territory"). gen_overrides registers the kinds among its
combined ones, whose edge cases combine:

- claim-map: the game's map, a world's (map-world, which the test's globals
  make first), with the map's vtable of copies of the game's tile lookups
  of slots 0x30 and 0x34 (COPIED), the rest random; a few cities of the
  first players (0, the barbarians, among them) on its tiles, in the city
  list, whose tiles have their ids; each city's culture per player, mostly
  small, and its founding date in years, months or weeks (now and then
  another unit), of a few years and months; the tiles' territory, mostly
  none or a city's owner, now and then another of the first 32 players,
  their terrain now and then ocean, and the mark of tiles no city claims
  any more (bit 18 of the features) now and then, the cities' cultural
  levels 1 to 6; and the players' culture totals, small. In the edge
  states the first two cities tie: not at all, on their owners' culture,
  on that and their founding (of each unit), on those and their owners'
  totals, or with the same owner; and the map wraps as map-world's edge
  state has it;
- claim-city: a city of the claim-map, the first, then the second, then any
  (the same now and then);
- claim-x, claim-y: a tile's place (x + y even), mostly a city's or one
  around it, else any, a corner of the map or one on its edge: the
  lookups check none, and the game's callers pass the places of tiles;
- claim-tile-index: an index of the map's tiles, mostly any, else the
  first or the last;
- claim-neighbor: neighbor_offset's index of one of the 8 around a tile: 0
  mostly (the borders' recomputation's), else one of the four diagonals the
  hole-filling pass looks at, as its two other calls pass (0x004ddb24,
  0x004ddc8a): the index among the first nine of the signs of a move's
  differences, each divided by its magnitude (0x005e6d20), which are the
  diagonals 1, 3, 5 and 7;
- claim-owner: a player: 0, one of the cities' owners, or another of the
  first 32;
- claim-map also makes what a tile's change of hands and the borders'
  recomputation read: the tiles' vtable with copies of the game's
  set_flags, clear_flags and set_territory (TILE_COPIED), their camps,
  goody huts, airfields, radar towers, outposts, colonies' ids and
  resources now and then; the lists of colonies, airbases, radar towers and
  outposts, a colony and one or two of the others, each on a tile of a
  player's, and the players' and the game's counts of them; a few units on
  the tiles, some of an air type; the scenario's worker jobs (real
  scenarios' records, each of a tech of a few or none), resources and their
  techs, and the players that know each tech; the players' ids, wars and
  tiles discovered, the game's players and the main screen's player; and
  the city nearest a tile, which find_nearest_city's stub gives (none or one
  of the cities), with the distance it leaves;
- bounce-player, bounce-other: the player of a unit of a world of units
  (unit_queries.py's query-unit), which stands in the territory of
  bounce-other, another civilization (never the barbarians, as a deal's
  other side is), the tiles' territory mostly none, the player's or that
  one's; and that civilization, else another of the first or any; the
  city nearest a tile is one of that world's.

The kinds but the first need it first among the arguments (ecx)."""

from __future__ import annotations

import random
import struct

from . import city_turn, invariants, real_biq, unit_queries
from .harness import Sparse

M32 = 0xFFFFFFFF

# The game's tile lookups that the map's vtable holds, and the tile methods
# a claim-map's tiles hold, by slot, whose copies the tests that make a
# claim-map need.
MAP_COPIED = {0x30: "map_tile_xy", 0x34: "map_tile_unchecked"}
TILE_COPIED = {0xCC: "tile_clear_flags", 0xE0: "tile_set_flags", 0x108: "tile_set_territory"}
COPIED = tuple(MAP_COPIED.values()) + tuple(TILE_COPIED.values())
COPYING = ("claim-map",)
MAP_VTABLE_SLOTS = 0x38 // 4

# A city (civ3/include/civ3/game/city.h): what the claims read.
CITY_SIZE, CITY_ITEM = 0x544, 0x1C
CITY_ID, CITY_X, CITY_Y, CITY_OWNER, CITY_CULTURE, CITY_FOUNDED = 0x20, 0x24, 0x26, 0x28, 0x140, 0x2FC
CITY_LEVEL = 0x5C
# The founding date's unit, month, week and year (game.h's Date).
DATE_UNIT, DATE_MONTH, DATE_WEEK, DATE_YEAR = 0x5C, 0x60, 0x64, 0x68
# The players' culture totals (player.h's Culture at 0x181c, its total at 0x20).
PLAYER_SIZE, PLAYER_CULTURE_TOTAL = 0x20E4, 0x183C
PLAYERS = 4
# The city list's slots and last (id_list.h).
LIST_SLOTS, LIST_LAST = 0x04, 0x10
CITIES = 6
# A tile's territory, terrain (flags[1] bits 12 to 15) and features
# (flags[2]), and the mark and the ocean.
TILE_TERRITORY, TILE_CITY, TILE_TERRAIN, TILE_FEATURES = 0x05, 0x1A, 0x2C, 0x30
MARK, OCEAN = 1 << 18, 13

# The edge states' ties of the first two cities, and the founding date's
# unit for a tie on it.
TIES = [("none", 0), ("culture", 0), ("founded", 0), ("founded", 1), ("founded", 2), ("total", 0), ("total", 1),
        ("owner", 0)]
TILE_INDEX_EDGES, NEIGHBOR_EDGES, OWNER_EDGES, PLACE_EDGES = 3, 5, 4, 6
KINDS = {"claim-map": len(TIES), "claim-city": 3, "claim-x": PLACE_EDGES, "claim-y": 2,
         "claim-tile-index": TILE_INDEX_EDGES, "claim-neighbor": NEIGHBOR_EDGES, "claim-owner": OWNER_EDGES,
         "bounce-player": 4, "bounce-other": 3}
FIRST = ("claim-map", "bounce-player")
GUESTS = {"bounce-player": (("thiscall1", None),)}

# The overlays' bits of what goes with a tile that changes hands, and the
# tile's building, resource and unknown_22, whose low bits the world's
# building_owner answers (gen_overrides' tile_building_owner_guest).
TILE_OVERLAYS, TILE_RESOURCE, TILE_BUILDING, TILE_UNKNOWN_22 = 0x28, 0x08, 0x1C, 0x22
CAMP, HUT, AIRFIELD, RADAR, OUTPOST = 1 << 7, 1 << 5, 1 << 29, 1 << 30, 1 << 31
# The building lists by their globals, their slots and last (id_list.h),
# and a building's size.
LISTS = ("colony_list", "airbase_list", "radar_tower_list", "outpost_list")
BUILDINGS, BUILDING_SIZE = 2, 0x40
# A building's id (tile.h's MapBuilding, its place and owner after it), and
# the players' and the game's counts of each kind (player.h, game.h).
BUILDING_ID = 0x20
BUILDING_COUNTS = {"colony_list": (0x198, 0x3C), "airbase_list": (0x11C8, 0x148),
                   "radar_tower_list": (0x11DC, 0x150), "outpost_list": (0x11E0, 0x154)}
PLAYER_TILES_DISCOVERED = 0xA8
# The units: their id, place, owner and type (unit.h), and the unit types'
# class (biq/unit_type.h).
UNIT_SIZE, UNIT_ID, UNIT_X, UNIT_Y, UNIT_OWNER, UNIT_TYPE = 0x404, 0x20, 0x24, 0x28, 0x34, 0x40
UNITS, TYPE_SIZE, TYPE_CLASS, TYPES = 6, 0x138, 0x9C, 4
# The worker jobs (13 of 0x74, the airfield's the 9th, its tech at 0x48),
# the resources (0x5c each, their tech at 0x4c), the techs, and the game's
# mask of who knows each.
JOB_SIZE, JOBS, JOB_TECH, AIRFIELD_JOB = 0x74, 13, 0x48, 9
GOOD_SIZE, GOODS, GOOD_TECH = 0x5C, 4, 0x4C
TECHS, GAME_KNOWN, GAME_PLAYER_BITS = 8, 0x4F4, 0x68
PLAYER_ID, PLAYER_AT_WAR = 0x1C, 0xD30


def w32(st, a: int, v: int):
    st.write32(a, v)


def place(lay, st, data: bytes | Sparse) -> int:
    a = lay.place(len(data), 0)
    st.write(a, data)
    return a


def date(rng: random.Random, unit: int | None = None) -> bytes:
    """A founding date: its unit (years, months or weeks), a month, a week
    and a year, each of a few."""
    if unit is None:
        unit = rng.choice((0, 0, 1, 2))
    year = rng.choice((0, 0, 1, 2, -1, -4000)) if rng.random() < 0.9 else rng.randrange(-4000, 2050)
    return struct.pack("<IiiI", unit & M32, rng.randrange(3), rng.randrange(3), year & M32)


def city_object(rng: random.Random, cid: int, x: int, y: int, owner: int) -> Sparse:
    """A city of random bytes but for its id, place, owner, culture per
    player and founding date."""
    data = Sparse(CITY_SIZE)
    data.pack_into("<iHHB", CITY_ID, cid, x & 0xFFFF, y & 0xFFFF, owner)
    # Its cultural level, which indexes the claims' reach: 1 to 6.
    data.pack_into("<i", CITY_LEVEL, rng.randrange(1, 7))
    for p in range(32):
        v = rng.choice((0, 0, 1, 5, 10)) if rng.random() < 0.9 else rng.randrange(5000)
        data.pack_into("<i", CITY_CULTURE + 4 * p, v)
    data[CITY_FOUNDED + DATE_UNIT:CITY_FOUNDED + DATE_YEAR + 4] = date(rng)
    return data


def make_world(rng: random.Random, lay, st, places: dict[str, int], guests, ctx: dict, edge: int | None) -> int:
    """The claim-map (the module's doc): the map's address."""
    m = ctx.get("world-map")
    if m is None:
        raise RuntimeError("a claim-map needs a map-world for its map")
    w, h = m["width"], m["height"]
    words = [rng.getrandbits(32) for _ in range(MAP_VTABLE_SLOTS)]
    for slot, name in MAP_COPIED.items():
        words[slot // 4] = guests[f"copy:{name}"].entry
    for slot, name in TILE_COPIED.items():
        w32(st, m["vtable"] + slot, guests[f"copy:{name}"].entry)
    vtable = place(lay, st, b"".join(v.to_bytes(4, "little") for v in words))

    # The cities, at places of their own, but now and then two at one.
    count = rng.randrange(2, CITIES + 1)
    spots = [(x, y) for y in range(h) for x in range(w) if (x + y) % 2 == 0]
    rng.shuffle(spots)
    cities, owners = [], []
    for cid in range(count):
        x, y = spots[cid % len(spots)] if rng.random() < 0.95 else spots[0]
        owner = rng.randrange(PLAYERS)
        cities.append(place(lay, st, city_object(rng, cid, x, y, owner)))
        owners.append(owner)
        st.write(m["tiles"][(w >> 1) * y + (x >> 1)] + TILE_CITY, struct.pack("<h", cid))
    tie, unit = TIES[edge] if edge is not None else rng.choice(TIES)
    a, b = cities[0], cities[1]
    if tie == "owner":
        st.write(b + CITY_OWNER, bytes([owners[0]]))
        owners[1] = owners[0]
    if tie != "none":
        culture = rng.choice((0, 1, 7, 400))
        w32(st, a + CITY_CULTURE + 4 * owners[0], culture)
        w32(st, b + CITY_CULTURE + 4 * owners[1], culture)
    if tie in ("founded", "total", "owner"):
        founded = date(rng, unit)
        st.write(a + CITY_FOUNDED + DATE_UNIT, founded)
        # The same date, or one that the original's comparison takes for
        # the same by its unit, or that ties on it in months but not weeks.
        other = bytearray(founded)
        if rng.random() < 0.3:
            k = rng.choice((DATE_MONTH, DATE_WEEK)) - DATE_UNIT
            # A step the other way at 0, as a date's month and week are never negative.
            v = struct.unpack_from("<i", other, k)[0]
            struct.pack_into("<i", other, k, v + (1 if v == 0 else rng.choice((1, -1))))
        if rng.random() < 0.2 and struct.unpack_from("<i", other, 12)[0] in (0, 1):
            struct.pack_into("<i", other, 12, 1 - struct.unpack_from("<i", other, 12)[0])
        st.write(b + CITY_FOUNDED + DATE_UNIT, bytes(other))
    items = [0 if rng.random() < 0.03 else c + CITY_ITEM for c in cities]
    w32(st, places["city_list"] + LIST_SLOTS, place(lay, st, b"".join(struct.pack("<iI", -1, i) for i in items)))
    w32(st, places["city_list"] + LIST_LAST, count - 1 if rng.random() < 0.95 else rng.randrange(-1, count))

    # The tiles' territory, terrain and mark.
    known = sorted(set(owners))
    for t in m["pool"] + [m["dummy"]]:
        r = rng.random()
        owner = 0 if r < 0.3 else rng.choice(known) if r < 0.9 else rng.randrange(32)
        st.write(t + TILE_TERRITORY, bytes([owner]))
        kind = OCEAN if rng.random() < 0.15 else rng.choice((0, 1, 2, 11, 12, 14))
        w32(st, t + TILE_TERRAIN, rng.getrandbits(32) & ~0xF000 | kind << 12)
        w32(st, t + TILE_FEATURES, rng.getrandbits(32) & ~MARK | (MARK if rng.random() < 0.35 else 0))

    # The players' culture totals: small, with ties.
    for p in range(32):
        total = rng.choice((0, 0, 3, 10, 100)) if rng.random() < 0.9 else rng.randrange(100000)
        w32(st, places["players"] + PLAYER_SIZE * p + PLAYER_CULTURE_TOTAL, total)
    if tie in ("total", "owner"):
        total = rng.choice((0, 5))
        for p in (owners[0], owners[1]):
            w32(st, places["players"] + PLAYER_SIZE * p + PLAYER_CULTURE_TOTAL, total)
    extras(rng, lay, st, places, ctx, m)
    # The city nearest an airfield's tile, whose stub gives none or this one:
    # find_nearest_city gives a city of the list.
    w32(st, city_turn.NEAREST_CITY, rng.choice(cities))
    ctx["claim"] = {"vtable": vtable, "cities": cities, "owners": known, "places": [spots[k % len(spots)] for k in range(count)],
                    "picked": 0}
    return places["map"]


def id_slots(rng: random.Random, lay, st, places: dict[str, int], name: str, objects: list[int]):
    """A list by id of `objects` (none now and then a slot), its last mostly
    theirs."""
    items = [0 if rng.random() < 0.05 else o + 0x1C for o in objects]
    w32(st, places[name] + LIST_SLOTS, place(lay, st, b"".join(struct.pack("<iI", -1, i) for i in items)))
    w32(st, places[name] + LIST_LAST, len(objects) - 1 if rng.random() < 0.95 else rng.randrange(-1, len(objects)))


def extras(rng: random.Random, lay, st, places: dict[str, int], ctx: dict, m: dict):
    """What a tile's change of hands and the borders' recomputation read
    beyond the claims (the module's doc)."""
    w, h = m["width"], m["height"]
    for t in m["pool"] + [m["dummy"]]:
        bits = sum(b for b in (CAMP, HUT, AIRFIELD, RADAR, OUTPOST) if rng.random() < 0.25)
        w32(st, t + TILE_OVERLAYS, rng.getrandbits(32) & ~(CAMP | HUT | AIRFIELD | RADAR | OUTPOST) | bits)
        st.write(t + TILE_BUILDING, struct.pack("<h", -1 if rng.random() < 0.4 else rng.randrange(BUILDINGS)))
        st.write(t + TILE_UNKNOWN_22, bytes([rng.getrandbits(8)]))
        w32(st, t + TILE_RESOURCE, M32 if rng.random() < 0.5 else rng.randrange(GOODS))
    # The buildings, each at a tile of the map, mostly of the world's
    # players; the players' and the game's counts of each kind are those of
    # the lists, as the makers and the removals keep them: a colony, one or
    # two of the others, as many as the real games have.
    owned: dict[str, list[int]] = {}
    for name in LISTS:
        objs = []
        for bid in range(1 if name == "colony_list" else rng.randrange(1, BUILDINGS + 1)):
            data = Sparse(BUILDING_SIZE)
            x, y = rng.randrange(w), rng.randrange(h)
            owner = rng.randrange(PLAYERS) if rng.random() < 0.9 else rng.randrange(32)
            data.pack_into("<iHHHHB", BUILDING_ID, bid, (x - (x + y) % 2) & 0xFFFF, 0, y, 0, owner)
            objs.append(place(lay, st, data))
            owned.setdefault(name, []).append(owner)
        id_slots(rng, lay, st, places, name, objs)
    for name, (player_off, game_off) in BUILDING_COUNTS.items():
        for p in range(32):
            w32(st, places["players"] + PLAYER_SIZE * p + player_off, owned[name].count(p))
        w32(st, places["game"] + game_off, len(owned[name]))
    # The units, some of an air type, mostly on the tiles of buildings.
    types = Sparse(TYPE_SIZE * TYPES)
    for k in range(TYPES):
        types.pack_into("<i", TYPE_SIZE * k + TYPE_CLASS, (0, 1, 2, 2)[k])
    w32(st, places["scenario_unit_types"], place(lay, st, types))
    units = []
    for uid in range(rng.randrange(1, UNITS + 1)):
        data = Sparse(UNIT_SIZE)
        x, y = rng.randrange(w), rng.randrange(h)
        data.pack_into("<iii", UNIT_ID, uid, x - (x + y) % 2, y)
        data.pack_into("<i", UNIT_OWNER, rng.randrange(PLAYERS))
        data.pack_into("<i", UNIT_TYPE, rng.randrange(TYPES))
        units.append(place(lay, st, data))
    id_slots(rng, lay, st, places, "unit_list", units)
    # The rules: the worker jobs, the resources and the techs.
    # The jobs are the real scenarios' records (their turns and names), of
    # the world's techs and resources: a few or none.
    real = real_biq.records(rng, "TFRM", JOBS) or [bytes(JOB_SIZE)] * JOBS
    jobs = Sparse(JOB_SIZE * JOBS)
    for k, record in enumerate(real):
        jobs[JOB_SIZE * k:JOB_SIZE * (k + 1)] = record
        jobs.pack_into("<iii", JOB_SIZE * k + JOB_TECH,
                       rng.choice((-1, TECHS)) if rng.random() < 0.2 else rng.randrange(TECHS),
                       *(-1 if rng.random() < 0.7 else rng.randrange(GOODS) for _ in range(2)))
    unit_queries.scenario_array(st, places, ctx, "worker_jobs", place(lay, st, jobs), JOBS)
    goods = Sparse(GOOD_SIZE * GOODS)
    for k in range(GOODS):
        goods.pack_into("<i", GOOD_SIZE * k + GOOD_TECH, -1 if rng.random() < 0.2 else rng.randrange(TECHS))
    w32(st, places["scenario_goods"], place(lay, st, goods))
    w32(st, places["scenario_tech_count"], TECHS)
    # Who knows each tech: a few of the players, as a game's of up to 10
    # civilizations has them.
    known = [sum(1 << p for p in range(1, 11) if rng.random() < 0.3) for _ in range(TECHS)]
    w32(st, places["game"] + GAME_KNOWN, place(lay, st, b"".join(v.to_bytes(4, "little") for v in known)))
    # The players: their ids, wars (both ways, none with itself), the game's
    # players and the main screen's.
    wars = invariants.wars(rng)
    for p in range(32):
        base = places["players"] + PLAYER_SIZE * p
        w32(st, base + PLAYER_ID, p)
        st.write(base + PLAYER_AT_WAR, wars[p])
        w32(st, base + PLAYER_TILES_DISCOVERED, tiles_discovered(rng, m))
    w32(st, places["game"] + GAME_PLAYER_BITS, rng.getrandbits(32) if rng.random() < 0.8 else M32)
    w32(st, places["screen_player"], rng.choice((0, 1, 2, 31)))
    nearest_distance(rng, st, places)


def tiles_discovered(rng: random.Random, m: dict) -> int:
    """A player's count of the tiles it has discovered (player.h), which a
    tile it comes to see adds to: up to the map's, now and then one short of
    a count at which the game's advisor speaks."""
    return rng.choice((34, 54, 74)) if rng.random() < 0.3 else rng.randrange(len(m["tiles"]) + 1)


def nearest_distance(rng: random.Random, st, places: dict[str, int]):
    """The distance and steps to the nearest city that find_nearest_city
    leaves, which its stub keeps where it gives a city: a few tiles."""
    for name in ("nearest_city_steps", "unknown_009e5ce4"):
        if name in places:
            w32(st, places[name], rng.choice((1, 1, 2, 4, 9)))


def bounce_world(rng: random.Random, lay, st, places: dict[str, int], guests, ctx: dict, edge: int | None) -> int:
    """The bounce's player and its world (the module's doc)."""
    unit_queries.make_world(rng, lay, st, places, guests, ctx, None)
    q = ctx["query"]
    m = ctx["world-map"]
    owner = q["owner"] & 31
    e = edge if edge is not None else rng.choices(range(4), (6, 1, 1, 1))[0]
    # Another civilization: the deal's other side (docs/re/players.md,
    # "Trespassers"), never the barbarians nor the player itself.
    near = [p for p in range(1, 4) if p != owner] or [1]
    far = [p for p in range(1, 32) if p != owner]
    other = [rng.choice(near), near[0], near[-1], rng.choice(far)][e]
    for t in m["pool"] + [m["dummy"]]:
        st.write(t + TILE_TERRITORY, bytes([rng.choice((0, 0, owner, other, other))]))
    if 0 <= q["x"] < m["width"] and 0 <= q["y"] < m["height"]:
        st.write(m["tiles"][(m["width"] >> 1) * q["y"] + (q["x"] >> 1)] + TILE_TERRITORY, bytes([other]))
    ctx["bounce"] = other
    # The city that find_nearest_city's stub gives: one of the world's list
    # (unit_queries.wonders).
    slots = unit_queries.read32(st, places["city_list"] + LIST_SLOTS)
    w32(st, city_turn.NEAREST_CITY,
        unit_queries.read32(st, slots + 8 * rng.randrange(unit_queries.CITIES) + 4) - CITY_ITEM)
    nearest_distance(rng, st, places)
    return places["players"] + PLAYER_SIZE * owner


def value(rng: random.Random, lay, st, base: str, edge: int | None, ctx: dict, places: dict[str, int],
          guests) -> int:
    """A value of one of KINDS, with the edge'th case in edge states."""
    if base == "claim-map":
        return make_world(rng, lay, st, places, guests, ctx, edge)
    if base == "bounce-player":
        return bounce_world(rng, lay, st, places, guests, ctx, edge)
    if base == "bounce-other":
        if "bounce" not in ctx:
            raise RuntimeError("a bounce-other argument needs a bounce-player before it")
        # A civilization, never the barbarians: the other side of a deal
        # (the diplomacy's cases 0x4b and 0x47) or of a network game's
        # message (docs/re/players.md, "Trespassers").
        e = edge if edge is not None else rng.choices(range(3), (8, 1, 1))[0]
        owner = ctx["query"]["owner"] & 31
        return [ctx["bounce"], rng.choice([p for p in range(1, 4) if p != owner] or [1]),
                rng.choice([p for p in range(1, 32) if p != owner])][e]
    q = ctx.get("claim")
    if q is None:
        raise RuntimeError(f"a {base} argument needs a claim-map before it")
    m = ctx["world-map"]
    w, h = m["width"], m["height"]
    if base == "claim-city":
        k = q["picked"]
        q["picked"] += 1
        if k < 2 and (edge is not None or rng.random() < 0.8):
            return q["cities"][k]
        return rng.choice(q["cities"])
    if base in ("claim-x", "claim-y"):
        if base == "claim-x":
            e = edge if edge is not None else rng.choices(range(PLACE_EDGES), (8, 6, 4, 1, 1, 1))[0]
            cx, cy = rng.choice(q["places"])
            # The game's callers pass the places of tiles (a tile index's,
            # or a neighbour's that they wrapped and checked): on the map,
            # x + y even.
            near = (cx + rng.randrange(-2, 3), min(max(cy + rng.randrange(-2, 3), 0), h - 1))
            near = (near[0] % w if m["flags"] & 1 else min(max(near[0], 0), w - 1), near[1])
            ry = rng.randrange(h)
            spot = [(cx, cy), near, (rng.randrange(w), ry), (0, 0), (w - 1, h - 1),
                    rng.choice(((w - 1, 0), (0, h - 1), (1, h - 1)))][e]
            x, y = spot
            if (x + y) % 2:
                x = x - 1 if x > 0 else x + 1
            q["y"] = y
            return x & M32
        if "y" in q:
            return q.pop("y") & M32
        y = rng.randrange(h)
        return y & M32
    if base == "claim-tile-index":
        # An index of the map's tiles: its lookup checks none, and the game
        # gives it only those (a tile's place's, or one of its loops').
        n = len(m["tiles"])
        e = edge if edge is not None else rng.choices(range(TILE_INDEX_EDGES), (1, 1, 10))[0]
        return [0, n - 1, rng.randrange(n)][e]
    if base == "claim-neighbor":
        e = edge if edge is not None else rng.choices(range(NEIGHBOR_EDGES), (12, 2, 2, 2, 2))[0]
        return [0, 1, 3, 5, 7][e]
    # claim-owner
    e = edge if edge is not None else rng.choices(range(OWNER_EDGES), (2, 6, 1, 1))[0]
    return [0, rng.choice(q["owners"]), rng.randrange(32), rng.choice(q["owners"])][e]
