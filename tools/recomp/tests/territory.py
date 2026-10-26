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
  any more (bit 18 of the features) now and then; and the players' culture
  totals, small. In the edge states the first two cities tie: not at all,
  on their owners' culture, on that and their founding (of each unit), on
  those and their owners' totals, or with the same owner; and the map
  wraps as map-world's edge state has it;
- claim-city: a city of the claim-map, the first, then the second, then any
  (the same now and then);
- claim-x, claim-y: a place, mostly a city's or one around it, else on the
  map, an edge of it or now and then just off it;
- claim-tile-index: an index of the map's tiles, mostly within them, else
  the first, the last or the one past it;
- claim-neighbor: neighbor_offset's index of one of the 8 around a tile: 0
  mostly (the borders' recomputation's), else one of the four the
  hole-filling pass looks at, another, 9 or -1;
- claim-owner: a player: 0, one of the cities' owners, or another of the
  first 32.

The kinds but the first need it first among the arguments (ecx)."""

from __future__ import annotations

import random
import struct

M32 = 0xFFFFFFFF

# The game's tile lookups that the map's vtable holds, by slot, whose copies
# the tests that make a claim-map need.
COPIED = {0x30: "map_tile_xy", 0x34: "map_tile_unchecked"}
COPYING = ("claim-map",)
MAP_VTABLE_SLOTS = 0x38 // 4

# A city (civ3/include/civ3/game/city.h): what the claims read.
CITY_SIZE, CITY_ITEM = 0x544, 0x1C
CITY_ID, CITY_X, CITY_Y, CITY_OWNER, CITY_CULTURE, CITY_FOUNDED = 0x20, 0x24, 0x26, 0x28, 0x140, 0x2FC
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
TILE_INDEX_EDGES, NEIGHBOR_EDGES, OWNER_EDGES, PLACE_EDGES = 4, 9, 4, 6
KINDS = {"claim-map": len(TIES), "claim-city": 3, "claim-x": PLACE_EDGES, "claim-y": 2,
         "claim-tile-index": TILE_INDEX_EDGES, "claim-neighbor": NEIGHBOR_EDGES, "claim-owner": OWNER_EDGES}
FIRST = ("claim-map",)


def w32(st, a: int, v: int):
    st.write(a, (v & M32).to_bytes(4, "little"))


def place(lay, st, data: bytes) -> int:
    a = lay.place(len(data), 0)
    st.write(a, data)
    return a


def date(rng: random.Random, unit: int | None = None) -> bytes:
    """A founding date: its unit (years, months or weeks, now and then
    another), a month, a week and a year, each of a few."""
    if unit is None:
        unit = rng.choice((0, 0, 1, 2)) if rng.random() < 0.95 else rng.choice((3, M32))
    year = rng.choice((0, 0, 1, 2, -1, -4000)) if rng.random() < 0.9 else rng.randrange(-4000, 2050)
    return struct.pack("<IiiI", unit & M32, rng.randrange(-1, 3), rng.randrange(-1, 3), year & M32)


def city_object(rng: random.Random, cid: int, x: int, y: int, owner: int) -> bytearray:
    """A city of random bytes but for its id, place, owner, culture per
    player and founding date."""
    data = bytearray(rng.randbytes(CITY_SIZE))
    struct.pack_into("<iHHB", data, CITY_ID, cid, x & 0xFFFF, y & 0xFFFF, owner)
    for p in range(32):
        v = rng.choice((0, 0, 1, 5, 10)) if rng.random() < 0.9 else rng.randrange(-0x80000000, 0x80000000)
        struct.pack_into("<i", data, CITY_CULTURE + 4 * p, v)
    data[CITY_FOUNDED + DATE_UNIT:CITY_FOUNDED + DATE_YEAR + 4] = date(rng)
    return data


def make_world(rng: random.Random, lay, st, places: dict[str, int], guests, ctx: dict, edge: int | None) -> int:
    """The claim-map (the module's doc): the map's address."""
    m = ctx.get("world-map")
    if m is None:
        raise RuntimeError("a claim-map needs a map-world for its map")
    w, h = m["width"], m["height"]
    words = [rng.getrandbits(32) for _ in range(MAP_VTABLE_SLOTS)]
    for slot, name in COPIED.items():
        words[slot // 4] = guests[f"copy:{name}"].entry
    vtable = place(lay, st, b"".join(v.to_bytes(4, "little") for v in words))

    # The cities, at places of their own, but now and then two at one.
    count = rng.randrange(2, CITIES + 1)
    spots = [(x, y) for y in range(h) for x in range(w) if (x + y) % 2 == 0]
    rng.shuffle(spots)
    cities, owners = [], []
    for cid in range(count):
        x, y = spots[cid % len(spots)] if rng.random() < 0.95 else spots[0]
        owner = rng.randrange(PLAYERS)
        cities.append(place(lay, st, bytes(city_object(rng, cid, x, y, owner))))
        owners.append(owner)
        st.write(m["tiles"][(w >> 1) * y + (x >> 1)] + TILE_CITY, struct.pack("<h", cid))
    tie, unit = TIES[edge] if edge is not None else rng.choice(TIES)
    a, b = cities[0], cities[1]
    if tie == "owner":
        st.write(b + CITY_OWNER, bytes([owners[0]]))
        owners[1] = owners[0]
    if tie != "none":
        culture = rng.choice((0, 1, 7, -1))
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
            struct.pack_into("<i", other, k, struct.unpack_from("<i", other, k)[0] + rng.choice((1, -1)))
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
        total = rng.choice((0, 0, 3, 10, 100)) if rng.random() < 0.9 else rng.randrange(-0x80000000, 0x80000000)
        w32(st, places["players"] + PLAYER_SIZE * p + PLAYER_CULTURE_TOTAL, total)
    if tie in ("total", "owner"):
        total = rng.choice((0, 5))
        for p in (owners[0], owners[1]):
            w32(st, places["players"] + PLAYER_SIZE * p + PLAYER_CULTURE_TOTAL, total)
    ctx["claim"] = {"vtable": vtable, "cities": cities, "owners": known, "places": [spots[k % len(spots)] for k in range(count)],
                    "picked": 0}
    return places["map"]


def value(rng: random.Random, lay, st, base: str, edge: int | None, ctx: dict, places: dict[str, int],
          guests) -> int:
    """A value of one of KINDS, with the edge'th case in edge states."""
    if base == "claim-map":
        return make_world(rng, lay, st, places, guests, ctx, edge)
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
            spot = [(cx, cy), (cx + rng.randrange(-2, 3), cy + rng.randrange(-2, 3)), (rng.randrange(w),
                    rng.randrange(h)), (0, 0), (w - 1, h - 1), rng.choice(((w, 0), (-1, h - 1), (0, h)))][e]
            q["y"] = spot[1]
            return spot[0] & M32
        return q.pop("y", rng.randrange(h)) & M32
    if base == "claim-tile-index":
        n = len(m["tiles"])
        e = edge if edge is not None else rng.choices(range(TILE_INDEX_EDGES), (1, 1, 1, 10))[0]
        return [0, n - 1, n, rng.randrange(n)][e]
    if base == "claim-neighbor":
        e = edge if edge is not None else rng.choices(range(NEIGHBOR_EDGES), (12, 2, 2, 2, 2, 1, 1, 1, 1))[0]
        return [0, 1, 3, 5, 7, 2, 8, 9, M32][e]
    # claim-owner
    e = edge if edge is not None else rng.choices(range(OWNER_EDGES), (2, 6, 1, 1))[0]
    return [0, rng.choice(q["owners"]), rng.randrange(32), rng.choice(q["owners"])][e]
