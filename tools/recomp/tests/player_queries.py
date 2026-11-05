"""The players' queries of techs and wonders for the overrides suite
(gen_overrides.py; civ3/game/player_queries.cpp, docs/re/players.md, "Techs,
wonders and sight"). gen_overrides registers the kinds among its combined
ones, whose edge cases combine:

- query-player: the address of a player (world.PLAYER) of random bytes but
  its id, government and small wonders' cities, with the rules and the game
  state its queries read, which the kind writes to their named globals: the
  scenario's TECH count and records, and its BLDG count and records, of a
  few or none each (QUERY_WORLDS); the game's masks of the players that
  know each tech and its great wonders' cities (a listed city's id or
  none); and the city list, whose cities are mostly the player's. Its id is mostly one
  of the first four, and among the edge cases 0, 31 and 1;
- query-tech: a tech: one of the world's, or none (-1);
- query-flags: one of the TECH or BLDG records' flags that the function's
  callers pass (CALLED_FLAGS), a single bit;
- query-building: a building whose happiness a wonder doubles: mostly one
  the world's wonders name, else one of the first;
- query-city: a city to count only, mostly none (0), else one of the city
  list's or one it lacks.

The other kinds need a query-player first among the arguments (ecx)."""

from __future__ import annotations

import random
import struct

from . import harness, invariants, world

M32 = 0xFFFFFFFF

# The worlds of the edge states: tech count, building count, whether the
# city list has slots, and its last slot. A section's count is never
# negative (invariants.scenario_sections).
QUERY_WORLDS = [(4, 6, True, 7), (0, 0, True, 7), (1, 1, True, 0), (4, 6, True, 3), (4, 6, True, 1),
                (4, 6, True, M32), (8, 12, True, 15)]
# The flags the queries' callers pass, a single bit each (their constants).
CALLED_FLAGS = {"player_count_wonders_with_flag": (1, 2, 4, 8, 16, 32, 64, 128, 512, 2048, 4096, 8192, 16384),
                "player_count_wonders_with_small_flag": (1, 2, 4, 8, 16, 32, 64, 128, 256),
                "player_knows_tech_with_flags": tuple(1 << b for b in range(21))}
# The player's id in the edge states: random, 0, 31 and 1.
PLAYER_IDS = (None, 0, 31, 1)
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
    st.write32(a, v)


def place(lay, st, data: bytes) -> int:
    a = lay.place(len(data), 0)
    st.write(a, data)
    return a


def few_bits(rng: random.Random) -> int:
    """Flags of a record: a few of the low bits, as real records' are."""
    return sum(1 << b for b in range(8) if rng.random() < 0.3)


def records(n: int) -> int:
    """How many records a count gives, none for a negative one."""
    return n if n < 0x80000000 else 0


def city_id(rng: random.Random, last: int) -> int:
    """An id to look up in the city list: mostly one of its slots, else -1
    (none), as the game's ids are."""
    if last >= 0x80000000:
        return M32
    return rng.randrange(last + 1) if rng.random() < 0.8 else M32


def make_world(rng: random.Random, lay, st, places: dict[str, int], edge: int | None) -> dict:
    """The rules and game state of a player's queries, written to their
    globals, and the player."""
    if edge is not None:
        techs, buildings, has_slots, last = QUERY_WORLDS[edge % len(QUERY_WORLDS)]
        pid = PLAYER_IDS[edge // len(QUERY_WORLDS)]
    else:
        techs = rng.randrange(9)
        buildings = rng.randrange(13)
        has_slots, last = True, rng.randrange(-1, 16) & M32
        pid = None
    if pid is None:
        r = rng.random()
        pid = rng.randrange(4) if r < 0.7 else rng.randrange(32)
    government = rng.randrange(4)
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
            if r < 0.2:
                items.append(0)
            else:
                city = harness.Sparse(CITY_SIZE)
                # The player's, else another of the 32 (invariants.city_record).
                city[CITY_OWNER] = pid if rng.random() < 0.6 else rng.randrange(32)
                a = place(lay, st, city)
                cities.append(a)
                items.append(a + CITY_ITEM)
        # (Each slot's next free one none, -1: the list's own links.)
        slots = place(lay, st, b"".join(struct.pack("<iI", -1, i) for i in items))
    w32(st, places["city_list"] + CITY_LIST_SLOTS, slots)
    w32(st, places["city_list"] + CITY_LIST_LAST, last)

    # Who knows each tech, and the techs' flags.
    known = place(lay, st, rng.randbytes(4 * (KNOWN_BEFORE + KNOWN))) + 4 * KNOWN_BEFORE
    w32(st, places["game"] + GAME_KNOWN, known)
    w32(st, places["scenario_tech_count"], techs)
    tech_records = harness.Sparse(TECH_SIZE * max(nt, 1))
    for i in range(nt):
        tech_records.pack_into("<I", TECH_SIZE * i + TECH_FLAGS, few_bits(rng))
    w32(st, places["scenario_techs"], place(lay, st, tech_records))

    # The buildings, great and small wonders mostly, and their cities.
    def tech() -> int:
        r = rng.random()
        return M32 if r < 0.3 else techs if r < 0.4 else rng.randrange(KNOWN)
    data = harness.Sparse(BUILDING_SIZE * max(nb, 1))
    for i in range(nb):
        at = BUILDING_SIZE * i
        kind = rng.choice((WONDER, WONDER, SMALL_WONDER, SMALL_WONDER, WONDER | SMALL_WONDER, 0))
        values = {"doubles_happiness_of": rng.randrange(-1, 4), "obsolete_by": tech(),
                  "required_government": rng.choice((M32, M32, government, government, rng.randrange(4))),
                  "characteristics": rng.getrandbits(12) & ~(WONDER | SMALL_WONDER) | kind,
                  "small_wonder_flags": few_bits(rng), "wonder_flags": few_bits(rng)}
        for field, v in values.items():
            data.pack_into("<I", at + BUILDING[field], v & M32)
    w32(st, places["scenario_building_count"], buildings)
    st.write(buildings_at, data)
    w32(st, places["scenario_buildings"], buildings_at)
    ids = lambda: b"".join((city_id(rng, last)).to_bytes(4, "little") for _ in range(max(nb, 1)))
    w32(st, places["game"] + GAME_WONDER_CITIES, place(lay, st, ids()))

    for field, v in (("id", pid), ("government", government), ("unknown_15e8", place(lay, st, ids()))):
        w32(st, player_at + p.offset(field), v)
    invariants.register(st, "player", player_at)
    return {"player": player_at, "techs": techs, "nt": nt, "cities": cities,
            "doubled": [data.unpack_from("<i", BUILDING_SIZE * i + BUILDING["doubles_happiness_of"])[0]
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
        # None (-1), the first or last, or one of the world's.
        return [M32, 0, max(w["techs"] - 1, 0), own, own, own, own, own][e] & M32
    if base == "query-flags":
        # A single bit, one its callers pass.
        called = CALLED_FLAGS.get(ctx.get("function"), tuple(1 << b for b in range(8)))
        return called[edge % len(called)] if edge is not None else rng.choice(called)
    if base == "query-building":
        e = edge if edge is not None else rng.choices(range(BUILDING_EDGES + 1), (1, 1, 1, 1, 1, 1, 6))[0]
        # A building a wonder doubles (none's field is -1, which no caller
        # passes).
        doubled = [b for b in w["doubled"] if b >= 0]
        named = rng.choice(doubled) if doubled else 0
        return [0, 0, 1, 2, 3, 3, named][e]
    e = edge if edge is not None else rng.choices(range(CITY_EDGES), (5, 4, 1))[0]
    if e == 1 and w["cities"]:
        return rng.choice(w["cities"])
    if e == 2:
        return lay.place(CITY_SIZE, 0)
    return 0
