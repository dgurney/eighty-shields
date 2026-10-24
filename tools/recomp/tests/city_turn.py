"""The city's turn for the overrides suite (gen_overrides.py;
civ3/game/city_yields.cpp, docs/re/cities.md, "Yields, corruption and
happiness"). gen_overrides registers the kinds among its combined ones:

- turn-city: the address of a city of a cities' world (city_queries.py's
  city-world) with what the city's turn reads beyond the queries: the GOVT
  records' corruption and police, the DIFF records' percentages, the world
  sizes' optimal numbers of cities (the map-world gives the map's index of
  one), the civilizations (whose has_trait is a
  callback), the CTZN records' commerce and corruption, the GOOD records'
  types, the RULE's food per citizen, draft penalty, citizens per happy
  face and its 0xd8, the players' races, difficulties, rates, city counts,
  small wonders' cities and building counts, the game's human players and
  difficulty, and for each city of the list its status, tiles' yields,
  causes of unhappiness, pollution, buildings' entries, unhappy turns, founding date and citizens (in its
  list, of each mood, kind of worker and status); and the map's tiles
  mostly in the area of the world's cities. The edge states go through
  TURN_WORLDS: the owner's government's kind of corruption, its capital,
  and the RULE's divisors (0 for #DE);
- turn-player: such a world's city's owner;
- turn-kind: a yield's kind for tile_yield_at, 0 to 2 mostly, else around;
- turn-x, turn-y: a place around the city of a turn-city before it;
- turn-yield: a yield for the corruption, mostly small and positive, else
  0, -1, 1 or large."""

from __future__ import annotations

import random
import struct

from . import city_queries

M32 = 0xFFFFFFFF
cq = city_queries

# The records: GOVT (biq/government.h) and its corruption and police limit,
# DIFF (biq/difficulty.h), WSIZ (biq/world_size.h), RACE (0x974 bytes, a
# vtable first; one, as the tester's data has no room for more), CTZN (biq/citizen.h) and GOOD (biq/resource.h).
GOV_SIZE, GOV_CORRUPTION, GOV_POLICE, GOV_XENOPHOBIC = 0x1E8, 0x18C, 0x1AC, 0x24
GOVS = 4
DIFF_SIZE, DIFF_OPTIMAL, DIFF_CORRUPTION = 0x7C, 0x6C, 0x74
DIFFS = 4
WSIZE_SIZE, WSIZE_OPTIMAL = 0x54, 0x04
WSIZES = 5
CIV_SIZE, CIVS = 0x974, 1
CTZN_SIZE, CTZN_LUXURY, CTZN_CORRUPTION = 0x80, 0x6C, 0x78
CTZNS = 3
GOOD_SIZE, GOOD_TYPE = 0x5C, 0x3C
# A player's fields (player.h) that the turn reads, and the named globals the
# original reads them at (city_queries.PLAYER's way).
PLAYER = {"race": (0x20, None), "difficulty": (0x30, "players_difficulty"),
          "luxury_rate": (0x1A4, "players_luxury_rate"), "science_rate": (0x1A8, "players_science_rate"),
          "city_count": (0x194, "players_city_count"), "building_counts": (0x15DC, "players_building_counts"),
          "small_wonder_cities": (0x15E8, "players_small_wonder_cities")}
# The game's human players and difficulty (game.h).
GAME_HUMANS, GAME_DIFFICULTY = 0x64, 0x2C
# A city's fields (city.h) beyond the queries', and a citizen's.
CITY = {"status": (0x30, "<I"), "draft_unhappy_turns": (0x70, "<i"), "propaganda_unhappy": (0x1C0, "<i"),
        "rush_unhappy_turns": (0x1C4, "<i"), "date_unit": (0x358, "<i"), "date_month": (0x35C, "<i"),
        "date_week": (0x360, "<i"), "date_year": (0x364, "<i")}
CITY_TILE_YIELDS, CITY_UNHAPPINESS, CITY_CITIZENS = 0x1C8, 0xCC, 0xDC
# Its improvements' pollution and the buildings' entries ({year, civ,
# culture} each, city.h's BuildingEntry).
CITY_POLLUTION, CITY_ENTRIES, ENTRY_SIZE = 0x48, 0xC4, 0xC
CITIZEN_SIZE, CITIZEN_ITEM = 0x14C, 0x1C
CITIZEN = {"status": (0x20, "B"), "mood": (0x128, "<I"), "worker_type": (0x13C, "<I"), "race": (0x140, "<I")}
CITIZENS = 5
# A tile's city whose area it is in (map.h).
TILE_CITY_AREA = 0x6C
# The edge states' worlds: the owner's kind of corruption, its capital, and
# whether the RULE's divisors are 0.
TURN_WORLDS = [(0, "other", False), (5, "city", False), (4, "other", False), (6, "none", False), (2, "other", True),
               (1, "city", False), (3, "other", False)]
KIND_EDGES, YIELD_EDGES = 6, 7
KINDS = {"turn-city": len(TURN_WORLDS), "turn-player": len(TURN_WORLDS), "turn-kind": KIND_EDGES, "turn-x": 2,
         "turn-y": 2, "turn-yield": YIELD_EDGES}
FIRST = ("turn-city", "turn-player")
# The callbacks: the tables' key_index of a cities' world, and the
# civilizations' has_trait.
GUESTS = {"turn-city": (("hash_key_index", None), ("thiscall1", None)),
          "turn-player": (("hash_key_index", None), ("thiscall1", None))}


def w32(st, a: int, v: int):
    st.write(a, (v & M32).to_bytes(4, "little"))


def place(lay, st, data: bytes) -> int:
    a = lay.place(len(data), 0)
    st.write(a, data)
    return a


def records(rng: random.Random, n: int, size: int, fields) -> bytes:
    """n records of random bytes but for `fields`: (offset, value of the
    record's index)."""
    data = bytearray(rng.randbytes(size * n))
    for i in range(n):
        for off, value in fields:
            struct.pack_into("<I", data, size * i + off, value(i) & M32)
    return bytes(data)


def small(rng: random.Random, lo: int, hi: int, share: float = 0.9) -> int:
    """Mostly in [lo, hi), else around the edges of 32 bits."""
    return rng.randrange(lo, hi) if rng.random() < share else rng.choice((-1, 0x7FFFFFFF, -0x80000000, hi, lo - 1))


def citizens(rng: random.Random, lay, st, most: int) -> bytes:
    """A citizens' id list (id_list.h) of up to `most` citizens, in one
    block, some slots empty."""
    count = rng.randrange(most + 1)
    block = lay.place(CITIZEN_SIZE * count, 0) if count else 0
    items = []
    for i in range(count):
        data = bytearray(rng.randbytes(CITIZEN_SIZE))
        values = {"status": 0 if rng.random() < 0.8 else rng.randrange(1, 256),
                  "mood": rng.choice((0, 1, 1, 2, 2)) if rng.random() < 0.95 else rng.getrandbits(32),
                  "worker_type": rng.randrange(CTZNS) if rng.random() < 0.95 else CTZNS,
                  "race": rng.randrange(cq.PLAYERS)}
        for field, v in values.items():
            off, fmt = CITIZEN[field]
            struct.pack_into(fmt, data, off, v & (0xFF if fmt == "B" else M32))
        st.write(block + CITIZEN_SIZE * i, bytes(data))
        items.append(0 if rng.random() < 0.05 else block + CITIZEN_SIZE * i + CITIZEN_ITEM)
    slots = place(lay, st, b"".join(struct.pack("<iI", -1, i) for i in items)) if items or rng.random() < 0.7 else 0
    last = count - 1 if rng.random() < 0.95 else rng.randrange(-1, count + 1)
    return struct.pack("<IIiiiI", rng.getrandbits(32), slots, -1, 0, last, max(count, 1))


def city_turn(rng: random.Random, lay, st, a: int, capital_edge: bool, most: int, n: int):
    """A city's fields of the turn, at its address."""
    values = {"status": rng.getrandbits(32) & rng.choice((0, 0, 1, 2, 3, M32)),
              "draft_unhappy_turns": rng.choice((0, 0, 0, 1, 5)) if rng.random() < 0.95 else rng.getrandbits(32),
              "propaganda_unhappy": rng.choice((0, 0, 1, 2)), "rush_unhappy_turns": rng.choice((0, 0, 0, 1, 9)),
              "date_unit": rng.choice((0, 0, 1, 2, 3)), "date_month": rng.randrange(1, 13), "date_week": rng.randrange(52),
              "date_year": rng.choice((0, -4000, -3000, 1, 1500)) if capital_edge else rng.randrange(-4000, 2000, 50)}
    for field, v in values.items():
        off, fmt = CITY[field]
        st.write(a + off, struct.pack("<I", v & M32))
    for k in range(3):
        w32(st, a + CITY_TILE_YIELDS + 4 * k, small(rng, 0, 30, 0.95))
    st.write(a + CITY_UNHAPPINESS, bytes(rng.randrange(4) if rng.random() < 0.8 else rng.randrange(256)
                                         for _ in range(9)))
    st.write(a + CITY_CITIZENS, citizens(rng, lay, st, most))
    w32(st, a + CITY_POLLUTION, rng.choice((0, 0, 1, 3, -1)) if rng.random() < 0.95 else rng.getrandbits(32))
    w32(st, a + CITY_ENTRIES, place(lay, st, rng.randbytes(ENTRY_SIZE * max(n, 1))))


def make_world(rng: random.Random, lay, st, places: dict[str, int], guests, ctx: dict, edge: int | None) -> int:
    """A turn-city's world (the module's doc), and the city."""
    city = cq.make_world(rng, lay, st, places, guests, ctx, None, False)
    q = ctx["city-query"]
    n, goods = q["n"], q["goods"]
    kind, capital, zero = TURN_WORLDS[edge] if edge is not None else \
        (rng.randrange(7) if rng.random() < 0.95 else rng.getrandbits(32), rng.choice(("none", "city", "other")),
         rng.random() < 0.03)
    owner = q["owner"]

    def gov(i):
        return kind if i == q["government"] else rng.randrange(7)
    w32(st, places["scenario_governments"], place(lay, st, records(
        rng, GOVS, GOV_SIZE, ((GOV_CORRUPTION, gov), (GOV_POLICE, lambda i: rng.choice((-1, 0, 1, 2, 3))),
                              (GOV_XENOPHOBIC, lambda i: rng.choice((0, 0, 1)))))))
    w32(st, places["scenario_difficulties"], place(lay, st, records(
        rng, DIFFS, DIFF_SIZE, ((DIFF_OPTIMAL, lambda i: rng.choice((0, 50, 100, 150))),
                                (DIFF_CORRUPTION, lambda i: rng.choice((0, 50, 100, 200)))))))
    w32(st, places["scenario_world_sizes"], place(lay, st, records(
        rng, WSIZES, WSIZE_SIZE, ((WSIZE_OPTIMAL, lambda i: rng.choice((0, 1, 4, 9, 16, 32))),))))
    vtable = place(lay, st, guests["thiscall1"].entry.to_bytes(4, "little"))
    # Only the vtable of the one record is read.
    w32(st, places["scenario_civilizations"], place(lay, st, vtable.to_bytes(4, "little")))
    w32(st, places["scenario_citizens"], place(lay, st, records(
        rng, CTZNS, CTZN_SIZE, [(CTZN_LUXURY + 4 * k, lambda i: rng.choice((0, 0, 1, 2, 3))) for k in range(3)]
        + [(CTZN_CORRUPTION, lambda i: rng.choice((0, 0, 1, 2)))])))
    w32(st, places["scenario_goods"], place(lay, st, records(
        rng, max(goods, 1), GOOD_SIZE, ((GOOD_TYPE, lambda i: rng.choice((0, 1, 1, 2)) if rng.random() < 0.95 else
                                         rng.getrandbits(32)),))))
    for name, edge_value in (("scenario_food_per_citizen", 2), ("scenario_draft_turn_penalty", 20),
                             ("scenario_citizens_per_happy_face", 2), ("scenario_riot_chance", 20)):
        v = 0 if zero and name != "scenario_food_per_citizen" else edge_value if edge is not None else \
            rng.choice((1, 2, 3, 20)) if rng.random() < 0.97 else rng.choice((0, -1))
        w32(st, places[name], v)

    # The players' fields, at `players` and at their named globals.
    for k in range(cq.PLAYERS):
        values = {"race": rng.randrange(CIVS),
                  "difficulty": rng.randrange(DIFFS), "luxury_rate": rng.randrange(11) if rng.random() < 0.95 else 12,
                  "science_rate": rng.randrange(11), "city_count": rng.randrange(20),
                  "building_counts": place(lay, st, b"".join(
                      struct.pack("<h", rng.choice((0, 0, 1, 2, -1))) for _ in range(max(n, 1)))),
                  "small_wonder_cities": place(lay, st, cq.unit_queries.city_ids(rng, n))}
        for field, v in values.items():
            off, named = PLAYER[field]
            w32(st, places["players"] + cq.PLAYER_SIZE * k + off, v)
            if named:
                w32(st, places[named] + cq.PLAYER_SIZE * k, v)
    game = places["game"]
    w32(st, game + GAME_HUMANS, rng.getrandbits(32) & rng.getrandbits(32))
    w32(st, game + GAME_DIFFICULTY, rng.randrange(8))

    # The owner's capital, as the edge states say.
    if edge is not None:
        others = [i for i in range(len(q["cities"])) if i != q["own"]]
        cap = {"none": -1, "city": q["own"], "other": others[0] if others else -1}[capital]
        w32(st, places["players_capital"] + cq.PLAYER_SIZE * owner, cap)
        w32(st, places["players"] + cq.PLAYER_SIZE * owner + 0x2C, cap)
    for i, a in enumerate(q["cities"]):
        city_turn(rng, lay, st, a, edge is not None, CITIZENS if i == q["own"] else 1, n)
    m = ctx["world-map"]
    for t in m["pool"] + [m["dummy"]]:
        st.write(t + TILE_CITY_AREA, struct.pack("<h", q["own"] if rng.random() < 0.6 else rng.randrange(-1, 6)))
    return city


def value(rng: random.Random, lay, st, base: str, edge: int | None, ctx: dict, places: dict[str, int],
          guests) -> int:
    """A value of one of KINDS, with the edge'th case in edge states."""
    if base == "turn-city":
        return make_world(rng, lay, st, places, guests, ctx, edge)
    if base == "turn-player":
        make_world(rng, lay, st, places, guests, ctx, edge)
        return places["players"] + cq.PLAYER_SIZE * ctx["city-query"]["owner"]
    q = ctx.get("city-query")
    if q is None:
        raise RuntimeError(f"a {base} argument needs a turn-city before it")
    if base == "turn-kind":
        e = edge if edge is not None else rng.choices(range(KIND_EDGES + 1), (1,) * KIND_EDGES + (12,))[0]
        return [0, 1, 2, 3, M32, 0x80000000, rng.randrange(3)][e]
    if base in ("turn-x", "turn-y"):
        centre = q["x"] if base == "turn-x" else q["y"]
        if edge == 0 or edge is None and rng.random() < 0.3:
            return centre & M32
        return (centre + rng.randrange(-3, 4)) & M32
    # turn-yield
    e = edge if edge is not None else rng.choices(range(YIELD_EDGES + 1), (1,) * YIELD_EDGES + (12,))[0]
    return [0, 1, M32, 2, 100, 0x7FFFFFFF, 0x80000000, rng.randrange(1, 40)][e]
