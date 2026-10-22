"""The players' queries of techs and wonders for the overrides suite
(gen_overrides.py; civ3/game/player_queries.cpp, docs/re/players.md, "Techs,
wonders and sight"). gen_overrides registers the kinds among its combined
ones, whose edge cases combine:

- query-player: the address of a player (world.PLAYER) of random bytes but
  its id, government and small wonders' cities, with the rules and the game
  state its queries read, which the kind writes to their named globals: the
  scenario's TECH count and records, and its BLDG count and records, of a
  few, none and a negative count each (QUERY_WORLDS); the game's masks of
  the players that know each tech and its great wonders' cities; and the
  city list, with or without slots, whose cities are mostly the player's.
  Its id is mostly one of the first four, and among the edge cases 0, 31
  and one with high bits, which the masks' shifts take modulo 32 and the
  owners' comparison does not; its government is now and then -1;
- query-tech: a tech: one of the world's, -1, the tech count, and indexes
  whose scaled offset wraps to just before or at the known masks;
- query-flags: a mask of the TECH or BLDG records' flags: none, one or two
  of their low bits, all or random;
- query-building: a building whose happiness a wonder doubles: mostly one
  the world's wonders name, -1 now and then;
- query-city: a city to count only, mostly none (0), else one of the city
  list's or one it lacks.

The other kinds need a query-player first among the arguments (ecx)."""

from __future__ import annotations

import random
import struct

from . import world

M32 = 0xFFFFFFFF

# The worlds of the edge states: tech count, building count, whether the
# city list has slots, and its last slot.
QUERY_WORLDS = [(4, 6, True, 7), (0, 0, True, 7), (1, 1, True, 0), (M32, M32, True, 7), (4, 6, False, 7),
                (4, 6, True, M32), (8, 12, True, 15)]
# The player's id in the edge states: random, 0, 31, and 1 with a high bit.
PLAYER_IDS = (None, 0, 31, 0x101)
# The known masks the world has room for, with two dwords before them that
# the wrapping indexes reach, and the most records of a section.
KNOWN, KNOWN_BEFORE = 20, 2
TECH_EDGES, FLAG_EDGES, BUILDING_EDGES, CITY_EDGES = 7, 5, 6, 3
KINDS = {"query-player": len(QUERY_WORLDS) * len(PLAYER_IDS), "query-tech": TECH_EDGES, "query-flags": FLAG_EDGES,
         "query-building": BUILDING_EDGES, "query-city": CITY_EDGES}

TECH_SIZE, TECH_FLAGS = 0x74, 0x68
BUILDING_SIZE = 0x110
BUILDING = {"doubles_happiness_of": 0x84, "required_government": 0xD4, "obsolete_by": 0xE0, "characteristics": 0xF0,
            "small_wonder_flags": 0xF4, "wonder_flags": 0xF8}
WONDER, SMALL_WONDER = 4, 8
GAME_KNOWN, GAME_WONDER_CITIES = 0x4F4, 0x4F8
CITY_LIST_SLOTS, CITY_LIST_LAST = 0x04, 0x10
# A city as far as the queries read it (city.h): its list item at 0x1c and
# its owner's byte.
CITY_SIZE, CITY_ITEM, CITY_OWNER = 0x2C, 0x1C, 0x28


def w32(st, a: int, v: int):
    st.write(a, (v & M32).to_bytes(4, "little"))


def place(lay, st, data: bytes) -> int:
    a = lay.place(len(data), 0)
    st.write(a, data)
    return a


def few_bits(rng: random.Random) -> int:
    """Flags of a record: a few of the low bits mostly, else any."""
    if rng.random() < 0.8:
        return sum(1 << b for b in range(8) if rng.random() < 0.3)
    return rng.getrandbits(32)


def records(n: int) -> int:
    """How many records a count gives, none for a negative one."""
    return n if n < 0x80000000 else 0


def city_id(rng: random.Random, last: int) -> int:
    """An id to look up in the city list: mostly one of its slots, else -1,
    one past its last or any."""
    r = rng.random()
    top = last if last < 0x80000000 else 0
    return rng.randrange(top + 1) if r < 0.7 else M32 if r < 0.8 else top + 1 if r < 0.9 else rng.getrandbits(32)


def make_world(rng: random.Random, lay, st, places: dict[str, int], edge: int | None) -> dict:
    """The rules and game state of a player's queries, written to their
    globals, and the player."""
    if edge is not None:
        techs, buildings, has_slots, last = QUERY_WORLDS[edge % len(QUERY_WORLDS)]
        pid = PLAYER_IDS[edge // len(QUERY_WORLDS)]
    else:
        techs = rng.randrange(9) if rng.random() < 0.9 else rng.choice((M32, 0x80000000))
        buildings = rng.randrange(13) if rng.random() < 0.9 else rng.choice((M32, 0x80000000))
        has_slots, last = rng.random() < 0.9, rng.randrange(-1, 16) & M32
        pid = None
    if pid is None:
        r = rng.random()
        pid = rng.randrange(4) if r < 0.7 else rng.randrange(32) if r < 0.95 else rng.getrandbits(32)
    government = rng.randrange(4) if rng.random() < 0.9 else M32
    nt, nb = records(techs), records(buildings)
    # The largest first, while the region has room for them in one piece.
    p = world.PLAYER
    player_at = lay.place(p.size, 0)
    buildings_at = lay.place(BUILDING_SIZE * max(nb, 1), 0)

    # The cities, mostly the player's, in the list's slots.
    cities = []
    slots = 0
    if has_slots:
        n = last + 1 if last < 0x80000000 else 1
        items = []
        for _ in range(n):
            r = rng.random()
            if r < 0.15:
                items.append(0)
            elif r < 0.2:
                items.append(CITY_ITEM)
            else:
                city = bytearray(rng.randbytes(CITY_SIZE))
                city[CITY_OWNER] = pid & 0xFF if rng.random() < 0.6 else rng.randrange(256)
                a = place(lay, st, bytes(city))
                cities.append(a)
                items.append(a + CITY_ITEM)
        slots = place(lay, st, b"".join(struct.pack("<II", rng.getrandbits(32), i) for i in items))
    w32(st, places["city_list"] + CITY_LIST_SLOTS, slots)
    w32(st, places["city_list"] + CITY_LIST_LAST, last)

    # Who knows each tech, and the techs' flags.
    known = place(lay, st, rng.randbytes(4 * (KNOWN_BEFORE + KNOWN))) + 4 * KNOWN_BEFORE
    w32(st, places["game"] + GAME_KNOWN, known)
    w32(st, places["scenario_tech_count"], techs)
    tech_records = bytearray(rng.randbytes(TECH_SIZE * max(nt, 1)))
    for i in range(nt):
        struct.pack_into("<I", tech_records, TECH_SIZE * i + TECH_FLAGS, few_bits(rng))
    w32(st, places["scenario_techs"], place(lay, st, bytes(tech_records)))

    # The buildings, great and small wonders mostly, and their cities.
    def tech() -> int:
        r = rng.random()
        return M32 if r < 0.3 else techs if r < 0.4 else rng.randrange(KNOWN)
    data = bytearray(rng.randbytes(BUILDING_SIZE * max(nb, 1)))
    for i in range(nb):
        at = BUILDING_SIZE * i
        kind = rng.choice((WONDER, WONDER, SMALL_WONDER, SMALL_WONDER, WONDER | SMALL_WONDER, 0))
        values = {"doubles_happiness_of": rng.randrange(-1, 4), "obsolete_by": tech(),
                  "required_government": rng.choice((M32, M32, government, government, rng.randrange(4))),
                  "characteristics": rng.getrandbits(32) & ~(WONDER | SMALL_WONDER) | kind,
                  "small_wonder_flags": few_bits(rng), "wonder_flags": few_bits(rng)}
        for field, v in values.items():
            struct.pack_into("<I", data, at + BUILDING[field], v & M32)
    w32(st, places["scenario_building_count"], buildings)
    st.write(buildings_at, bytes(data))
    w32(st, places["scenario_buildings"], buildings_at)
    ids = lambda: b"".join((city_id(rng, last)).to_bytes(4, "little") for _ in range(max(nb, 1)))
    w32(st, places["game"] + GAME_WONDER_CITIES, place(lay, st, ids()))

    player = world.random_object(rng, p)
    p.set(player, "id", pid)
    p.set(player, "government", government)
    p.set(player, "unknown_15e8", place(lay, st, ids()))
    st.write(player_at, bytes(player))
    return {"player": player_at, "techs": techs, "nt": nt, "cities": cities,
            "doubled": [struct.unpack_from("<i", data, BUILDING_SIZE * i + BUILDING["doubles_happiness_of"])[0]
                        for i in range(nb)]}


def value(rng: random.Random, lay, st, base: str, edge: int | None, ctx: dict, places: dict[str, int]) -> int:
    """A value of one of KINDS, with the edge'th case in edge states."""
    if base == "query-player":
        ctx["query"] = make_world(rng, lay, st, places, edge)
        return ctx["query"]["player"]
    w = ctx.get("query")
    if w is None:
        raise RuntimeError(f"a {base} argument needs a query-player before it")
    if base == "query-tech":
        e = edge if edge is not None else rng.choices(range(TECH_EDGES + 1), (1, 1, 1, 1, 1, 1, 1, 8))[0]
        own = rng.randrange(min(w["nt"], KNOWN)) if w["nt"] else 0
        return [M32, 0, w["techs"], w["techs"] - 1, 0x80000000, 0x7FFFFFFF, 0x40000001, own][e] & M32
    if base == "query-flags":
        e = edge if edge is not None else rng.randrange(FLAG_EDGES)
        one = 1 << rng.randrange(8)
        return [0, one, one | 1 << rng.randrange(8), M32, rng.getrandbits(32)][e]
    if base == "query-building":
        e = edge if edge is not None else rng.choices(range(BUILDING_EDGES + 1), (1, 1, 1, 1, 1, 1, 6))[0]
        named = rng.choice(w["doubled"]) if w["doubled"] else 0
        return [M32, 0, 1, 2, 3, rng.getrandbits(32), named][e] & M32
    e = edge if edge is not None else rng.choices(range(CITY_EDGES), (5, 4, 1))[0]
    if e == 1 and w["cities"]:
        return rng.choice(w["cities"])
    if e == 2:
        return place(lay, st, rng.randbytes(CITY_SIZE))
    return 0
