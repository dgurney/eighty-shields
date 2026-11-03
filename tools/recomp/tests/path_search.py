"""The path search's movement cost for the overrides suite (gen_overrides.py;
civ3/game/path_search.cpp, docs/re/map.md, "The path search"). gen_overrides
registers the kinds among its combined ones, whose edge cases combine:

- path-net: the trade network (trade_net.h) of a units' world
  (unit_queries.py's query-unit), which the kind makes: its map width mostly
  the map's, and among the edge cases a little more and 0. The world gains
  what the movement cost reads beyond the units' queries: its units'
  vtables, whose is_enemy_of_player (0x3c) is the callback thiscall2, mostly
  not automated, and on the unit's tile mostly of its owner; unit types
  without a defence now and then; the first four players' wars,
  treaties (a right of passage now and then) and the last fields of their
  relations with each other; the scenario's TECH records (a few, none now
  and then) with the flags of bridges and of trade by sea and ocean, and
  the game's masks of who knows them; in a third of the worlds a unit of a
  sea unit type that sinks at sea or in the ocean, on a map mostly of water;
  the scenario's TERR records, whose
  costs and irrigation bonuses are small (0 now and then), whose defence
  bonuses are the game's (10 to 100 percent) and whose terrains are mostly
  passable; and the tiles' territories, mostly of the first
  players or none, and always of one of the 32, and their terrains, a third
  of them water. Its wonders include those of safe sea travel,
  and its unit types the abilities of moving and sinking that the cost asks
  about (unit_queries.py);
- path-search-net: the same for the search, with its arrays (the kept pair
  and the other the same two, of random bytes) and their next free records,
  its width the map's; where the flags keep the arrays, now and then the
  key is the search's (finish()), and the kept steps a finished search's,
  none in its empty frontier;
- path-x, path-y: a place on the map, the unit's or any (with a city there
  for a search along roads, finish());
- path-to-x, path-to-y: a neighbour of that place on the map, around its
  edges where the map wraps that way (any, a diagonal or a straight one),
  else the place itself or one two away;
- path-goal-x, path-goal-y: the search's destination: any place on the
  map, else the start or none (-1, -1);

(a place off the map only for an input that real games' callers pass so,
ranges.recorded_outside's negative values);
- path-walker: a unit's path of random bytes and its length, around its
  0x100 bytes;
- path-unit: the world's unit, another unit of its world or none (0);
- path-player: the unit's owner, another of the first players, or the
  barbarians (0): as the territories, players whose treaties the world has;
- path-flags: the movement cost's flags (trade_net.h's PathFlag): a few of
  them (those that end it early for most steps less often), with
  unknown_capped only beside keep_arrays and new_path, now and then with
  terrain_only, or the callers' (0x80000080, 0x80000000, the search's
  0x2081 and the AI's), sea trade or all; terrain_only and all only where
  real games' callers pass them;
- path-direction: neighbor_offset's index of a neighbour, 1 to 8;
- path-steps: the search's steps (PathStep, 0x10 bytes each) for as many
  tiles as the net's width and the map's height give, and a few more, whose
  moves left are mostly small; none (0) now and then, where the flags have
  terrain_only or lack unknown_capped, as the game's callers pass it (the
  original reads the steps' place there whatever it is).

The flags, the direction and the steps are random in the edge states too,
so that the edge states' combinations go through the others' and meet the
flags. The kinds but path-net need it first among the arguments (ecx), and
the second of each pair of places the first."""

from __future__ import annotations

import random

from . import invariants, player_queries, unit_queries
from .harness import Sparse

M32 = 0xFFFFFFFF

# The trade network's map width (trade_net.h).
NET_SIZE, NET_WIDTH = 0x38, 0x04
# A step (PathStep) and its moves left.
STEP_SIZE, STEP_MOVES_LEFT = 0x10, 0x02
# A unit's vtable as far as the cost calls it: is_enemy_of_player.
UNIT_SLOTS, UNIT_ENEMY_SLOT = 0x70 // 4, 0x3C
# A unit type's defence (unit_queries' TYPE), and a unit's owner and
# whether it is automated.
TYPE_SIZE, TYPE_DEFENCE = unit_queries.TYPE_SIZE, unit_queries.TYPE["defence"]
UNIT_OWNER, UNIT_AUTOMATED = unit_queries.UNIT["owner"], 0x68
TYPE_CLASS, TYPE_ABILITIES = unit_queries.TYPE["unit_class"], unit_queries.TYPE["abilities"]
# The abilities of the unit types (UnitType's index) that the cost asks
# about and that the units' world keeps.
SINKS_IN_SEA, SINKS_IN_OCEAN = 0x0B, 0x0C
RADAR, INVISIBLE, DETECTS, ARMY = unit_queries.RADAR, unit_queries.INVISIBLE, unit_queries.DETECTS, unit_queries.ARMY
# A player's fields that the cost reads (player.h), from the first
# player's at the named globals: its wars by other, its treaties and the
# last field of its relations, a record of 0x4c bytes by other.
PLAYER_SIZE, PLAYERS, OTHERS = 0x20E4, unit_queries.PLAYERS, 32
PLAYER_AT_WAR, PLAYER_TREATIES = 0xD30, 0xF30
RELATION_SIZE = 0x4C
PASSAGE = 2
# The TECH records' flags the cost asks for: bridges, trade by sea and by
# ocean (player_queries' records).
TECH_BITS = (2, 13, 14)
KNOWN = player_queries.KNOWN
# The tile's territory and its terrain (map.h): the type in bits 12 to 15,
# the base in 8 to 11; the water types.
TILE_TERRITORY, TILE_TERRAIN, TILE_CITY_OWNER = 0x05, 0x2C, 0x21
WATER = (11, 12, 13)
# The scenario's terrains (TERR, biq/terrain.h), as many as a tile's type
# gives, and the fields the cost and what it calls read.
TERR_SIZE, TERR_COUNT = 0xF0, 16
TERR = {"irrigation_bonus": 0x4C, "defence_bonus": 0x58, "movement_cost": 0x5C, "landmark_irrigation_bonus": 0x94,
        "landmark_movement_cost": 0xA0, "landmark_defence_bonus": 0xA4}
TERR_IMPASSABLE, TERR_IMPASSABLE_BY_WHEELED = 0x7A, 0x7B
# The flags' bits (PathFlag), and terrain_only.
FLAGS = (0x1, 0x2, 0x4, 0x8, 0x10, 0x20, 0x40, 0x80, 0x100, 0x200, 0x400, 0x800, 0x1000, 0x2000)
TERRAIN_ONLY, UNKNOWN_CAPPED = 0x80000000, 0x2000
CALLERS_FLAGS = (0x80000080, TERRAIN_ONLY, 0x2081, 0x8, M32, 0x81, 0x101, 0x181, 0x201, 0x301)
# The neighbours of a tile (x + y is even on the map): the diagonal steps
# and the straight ones, two apart.
NEIGHBOURS = unit_queries.NEIGHBOURS
KINDS = {"path-net": 3, "path-search-net": 2, "path-x": 2, "path-y": 1, "path-to-x": 4, "path-to-y": 1,
         "path-goal-x": 3, "path-goal-y": 1, "path-unit": 3, "path-player": 3, "path-flags": 1, "path-direction": 1,
         "path-steps": 1, "path-walker": 8}
# The trade network's key and arrays (trade_net.h).
NET_KEY = {"x": 0x08, "y": 0x0C, "unit": 0x10, "player": 0x14, "flags": 0x18}
NET_ARRAYS = {"kept_steps": 0x20, "kept_frontier": 0x24, "kept_count": 0x28, "steps": 0x2C, "frontier": 0x30,
              "count": 0x34}
STEP_NEXT = 0x0E
KEEP_ARRAYS, ROADS_ONLY, NEW_PATH = 0x1, 0x4, 0x100
# A step's flag of a tile in the frontier (PathStep).
IN_FRONTIER = 1 << 30
# A unit's path and its length (unit.h), and the lengths of the path-walker
# kind's edge cases, around the path's 0x100.
UNIT_PATH, UNIT_PATH_LENGTH, WALKER_SIZE = 0xC0, 0x1C0, 0x1C4
WALKER_LENGTHS = (0, 1, 0xFE, 0xFF, 0x100, 0x101, 0x7FFFFFFF, M32)
# The flags that end the cost early for most steps, drawn less often, but
# for sea trade, whose rules are many.
NARROW, SEA_TRADE = (0x4, 0x10), 0x8
# The callbacks the worlds use: the civilizations' has_trait (the units'
# world's) and the units' is_enemy_of_player.
GUESTS = {"path-net": (("thiscall1", None), ("thiscall2", None)),
          "path-search-net": (("thiscall1", None), ("thiscall2", None))}


def w32(st, a: int, v: int):
    st.write(a, (v & M32).to_bytes(4, "little"))


def place(lay, st, data: bytes | Sparse) -> int:
    a = lay.place(len(data), 0)
    st.write(a, data)
    return a


def make_net(rng: random.Random, lay, st, places: dict[str, int], guests, ctx: dict, edge: int | None,
             search: bool) -> int:
    """A units' world with what the cost reads beyond it, and the net: for
    the search with its four arrays, else the cost's steps."""
    m = ctx.get("world-map")
    if m is None:
        raise RuntimeError("a path-net needs a map-world for its map")
    e = edge if edge is not None else rng.choices(range(4), (12, 1, 1, 1))[0]
    width = [m["width"], m["width"] + 2, 0, m["width"] - 2][e]
    # The search's net is the game's, whose width is the map's: the edge
    # cases are the movement cost's alone.
    if search:
        width = m["width"]
    # The steps first, the largest, while the region has room for them in
    # one piece.
    # A search's arrays are the net's, one record per tile of the map.
    step_count = (m["width"] >> 1) * m["height"] if search else \
        (max(width, m["width"]) // 2 + 1) * (m["height"] + 1) + 4
    data = Sparse(STEP_SIZE * step_count)
    for i in range(step_count):
        data[STEP_SIZE * i + STEP_MOVES_LEFT] = rng.choice((0, 1, 2, 3, 3, 6, 9)) if rng.random() < 0.9 else \
            rng.randrange(256)
    arrays = {}
    if search:
        # A search uses one pair, the kept one or the other: both are the
        # same pair here, as the data region has no room for two. The net's
        # set-up allocates its arrays one after the other (0x0057f210: the
        # kept pair, then this one), so that the steps follow the end of a
        # frontier, which each new search clears whole, and the frontier
        # follows the steps: the search's look at the step of a destination
        # off the map, (-1, -1) as real games' callers pass it, 1 + width / 2
        # records before the first, reads those. The heap's own bytes
        # between blocks are left out; a few records after the frontier
        # are room for the free records its list can run past it to.
        before, after = STEP_SIZE * (m["width"] // 2 + 1), STEP_SIZE * 4
        block = lay.place(before + 2 * len(data) + after, 0)
        st.write(block, bytes(before))
        st.write(block + before + 2 * len(data), bytes(after))
        steps = block + before
        st.write(steps, data)
        frontier = steps + len(data)
        arrays = {"kept_steps": steps, "kept_frontier": frontier, "steps": steps, "frontier": frontier}
    else:
        steps = place(lay, st, data)
    terrains = Sparse(TERR_SIZE * TERR_COUNT)
    for i in range(TERR_COUNT):
        at = TERR_SIZE * i
        for field, v in (("irrigation_bonus", rng.choice((0, 0, 1, 2))), ("defence_bonus", rng.choice((10, 25, 50, 100))),
                         ("movement_cost", rng.choice((1, 1, 2, 3))),
                         ("landmark_irrigation_bonus", rng.choice((0, 1, 2))),
                         ("landmark_movement_cost", rng.choice((1, 2, 3))),
                         ("landmark_defence_bonus", rng.choice((10, 25, 50, 100)))):
            terrains.pack_into("<i", at + TERR[field], v)
        terrains[at + TERR_IMPASSABLE] = 0 if rng.random() < 0.85 else 1
        terrains[at + TERR_IMPASSABLE_BY_WHEELED] = 0 if rng.random() < 0.85 else 1
    terrains_at = place(lay, st, terrains)
    unit_queries.make_world(rng, lay, st, places, guests, ctx, None)
    q = ctx["query"]
    w32(st, places["scenario_terrains"], terrains_at)
    rules = ctx["unit-rules"]

    # The units' vtables, and types without a defence, which keep away from
    # enemies.
    slots = [guests["thiscall2"].entry if 4 * k == UNIT_ENEMY_SLOT else rng.getrandbits(32) for k in range(UNIT_SLOTS)]
    vtable = place(lay, st, b"".join(v.to_bytes(4, "little") for v in slots))
    # In a third of the worlds the unit is of a sea unit type that sinks at
    # sea or in the ocean, and most of the tiles are water: the cost's rules
    # of sinking and of going ashore.
    sea = rng.random() < 0.3
    if sea:
        t = rules["types"] + TYPE_SIZE * q["type"]
        w32(st, t + TYPE_CLASS, unit_queries.SEA)
        w32(st, t + TYPE_ABILITIES, unit_queries.few(rng, (RADAR, INVISIBLE, DETECTS) + unit_queries.PATH, 0.4) |
            1 << rng.choice((SINKS_IN_SEA, SINKS_IN_OCEAN)) | (1 << ARMY if q["army"] else 0))
    # The units: mostly not automated, and mostly the unit's owner's on its
    # tile.
    for u in [q["unit"]] + q["stack"] + q["near"]:
        w32(st, u, vtable)
        st.write(u + UNIT_AUTOMATED, bytes([0 if rng.random() < 0.8 else 1]))
    for u in q["stack"]:
        if rng.random() < 0.8:
            w32(st, u + UNIT_OWNER, q["owner"])
    for t in range(rules["n"]):
        if rng.random() < 0.3:
            w32(st, rules["types"] + TYPE_SIZE * t + TYPE_DEFENCE, 0)

    # The first players' wars, treaties and relations, where `players` has
    # them and at their named globals, which the tester may keep apart: the
    # code reads the treaties at both. Wars and treaties are both ways, and
    # none with itself (invariants.relations): a right of passage now and
    # then, a pact (bits 1 and 4) at random, as real games' (never both:
    # their values are 0 to 4 and 6).
    wars = invariants.mutual(lambda: rng.choice((0, 0, 1)), OTHERS)
    treaties = invariants.mutual(lambda: rng.choice((0, 1, 1, 4)) | (PASSAGE if rng.random() < 0.3 else 0), OTHERS)
    invariants.toward(st, places["players"], PLAYER_AT_WAR, wars, range(PLAYERS), 1)
    invariants.toward(st, places["players"], PLAYER_TREATIES, treaties, range(PLAYERS))
    for k in range(PLAYERS):
        for o in range(OTHERS):
            war = bytes([wars[k][o]])
            st.write(places["players"] + PLAYER_SIZE * k + PLAYER_AT_WAR + o, war)
            st.write(places["players_at_war"] + PLAYER_SIZE * k + o, war)
            w32(st, places["players"] + PLAYER_SIZE * k + PLAYER_TREATIES + 4 * o, treaties[k][o])
            w32(st, places["players_treaties"] + PLAYER_SIZE * k + 4 * o, treaties[k][o])
        # The relations of the territories' owners alone: the others' places
        # are other globals' in the tester.
        for o in range(PLAYERS):
            w32(st, places["players_relations_18"] + PLAYER_SIZE * k + RELATION_SIZE * o,
                rng.choice((0, 0, 1, 5, 100)))

    # The techs and who knows them.
    n = rng.randrange(1, 9) if rng.random() < 0.9 else 0
    records = Sparse(player_queries.TECH_SIZE * max(n, 1))
    for i in range(n):
        flags = unit_queries.few(rng, TECH_BITS, 0.4)
        records.pack_into("<I", player_queries.TECH_SIZE * i + player_queries.TECH_FLAGS, flags)
    w32(st, places["scenario_tech_count"], n)
    w32(st, places["scenario_techs"], place(lay, st, records))
    # Each tech's mask of the players who know it, of the first players.
    known = b"".join(rng.getrandbits(PLAYERS).to_bytes(4, "little") for _ in range(KNOWN))
    w32(st, places["game"] + player_queries.GAME_KNOWN, place(lay, st, known))

    # The tiles' territories, of players the treaties have: the tester
    # keeps the treaties apart from `players`, where the code reads them
    # too, so beyond those the world writes the two would differ. A third of
    # the tiles are water.
    for t in m["pool"] + [m["dummy"]]:
        st.write(t + TILE_TERRITORY, bytes([rng.choice((0, 0, *range(PLAYERS))) if rng.random() < 0.9 else
                                            rng.randrange(OTHERS)]))
        kind = rng.choice(WATER) if rng.random() < (0.8 if sea else 0.35) else rng.randrange(11)
        w32(st, t + TILE_TERRAIN, rng.getrandbits(32) & ~0xFF00 | kind << 12 | rng.randrange(14) << 8)

    net = Sparse(NET_SIZE)
    net.pack_into("<i", NET_WIDTH, width)
    for name, a in arrays.items():
        net.pack_into("<I", NET_ARRAYS[name], a)
    for name in ("kept_count", "count"):
        net.pack_into("<I", NET_ARRAYS[name], rng.choice((0, 2, rng.randrange(min(step_count, 200)))))
    # The key of the last search that kept its arrays: the set-up's
    # (0x0057f210: -1, -1, none, -1, 0), else another search's of the world
    # (finish() gives it the search's own now and then).
    if rng.random() < 0.3:
        key = {"x": -1, "y": -1, "unit": 0, "player": -1, "flags": 0}
    else:
        key = {"x": rng.randrange(m["width"]), "y": rng.randrange(m["height"]),
               "unit": rng.choice([0, q["unit"]] + q["stack"] + q["near"]), "player": rng.randrange(PLAYERS),
               "flags": rng.choice((KEEP_ARRAYS, KEEP_ARRAYS | ROADS_ONLY, KEEP_ARRAYS | UNKNOWN_CAPPED))}
    for name, v in key.items():
        net.pack_into("<I", NET_KEY[name], v & M32)
    at = place(lay, st, net)
    ctx["path"] = {"steps": steps, "map": m, "net": at, "arrays": arrays, "step_count": step_count,
                   "negative": ctx.get("negative-kinds", ())}
    return at


def finish(rng: random.Random, st, ctx: dict, vals: dict[str, int]):
    """For the search, with keep_arrays now and then the net's key the
    search's, so that it goes on from the kept arrays: their steps hold
    what they hold (random bytes, of which a step's state, reached or not,
    and its direction back count) and the frontier is empty."""
    p = ctx.get("path")
    if not p or not p["arrays"] or "path-flags" not in vals:
        return
    # The search along roads is the trade network's from a city (a city's
    # connections), which it marks the tiles with: a city of the world's
    # list on the start's tile, with its owner's byte (map.h's unknown_21,
    # which the tiles' world answers the owner of their city from), the
    # player's whose connections they are.
    m = p["map"]
    x, y = (v - (1 << 32) if v >= 0x80000000 else v for v in (vals["path-x"], vals["path-y"]))
    if vals["path-flags"] & ROADS_ONLY and 0 <= x < m["width"] and 0 <= y < m["height"]:
        t = unit_queries.tile_of(m, x, y)
        st.write(t + unit_queries.TILE_CITY, rng.randrange(unit_queries.CITIES).to_bytes(2, "little"))
        st.write(t + TILE_CITY_OWNER, bytes([vals["path-player"] & 0xFF]))
    if not vals["path-flags"] & KEEP_ARRAYS:
        return
    if rng.random() < 0.5:
        return
    # The key's flags the search's, new_path either way, but beside
    # unknown_capped (real games' keys have none with both).
    flags = vals["path-flags"] ^ (NEW_PATH if rng.random() < 0.5 else 0)
    key = {"x": vals["path-x"], "y": vals["path-y"], "unit": vals["path-unit"], "player": vals["path-player"],
           "flags": flags & ~NEW_PATH if flags & UNKNOWN_CAPPED else flags}
    for name, v in key.items():
        w32(st, p["net"] + NET_KEY[name], v)
    st.write(p["arrays"]["kept_frontier"] + STEP_NEXT, bytes(2))
    # A finished search leaves no step in its frontier, which is empty: the
    # steps' random bytes but for that flag, and their moves left small.
    data = bytearray(rng.randbytes(STEP_SIZE * p["step_count"]))
    for i in range(p["step_count"]):
        data[STEP_SIZE * i + 3] &= ~(IN_FRONTIER >> 24) & 0xFF
        data[STEP_SIZE * i + STEP_MOVES_LEFT] = rng.choice((0, 1, 2, 3, 3, 6, 9))
    st.write(p["arrays"]["kept_steps"], bytes(data))


def from_place(rng: random.Random, p: dict, q: dict, edge: int | None) -> tuple[int, int]:
    """path-x and path-y: the unit's place or any on the map, and in random
    states now and then one off it."""
    w, h = p["map"]["width"], p["map"]["height"]
    # The search starts on the map, at a unit's or a city's place, whose
    # step it indexes.
    if edge is None and rng.random() < 0.05 and not p["arrays"] and "path-x" in p["negative"]:
        return rng.choice(((-1, 0), (w, 0), (0, -1), (0, h), (rng.getrandbits(31), rng.randrange(h))))
    e = edge if edge is not None else rng.randrange(2)
    if e == 0 and 0 <= q["x"] < w and 0 <= q["y"] < h:
        return q["x"], q["y"]
    return rng.randrange(w), rng.randrange(h)


def to_place(rng: random.Random, p: dict, edge: int | None) -> tuple[int, int]:
    """path-to-x and path-to-y: a neighbour of the place on the map, wrapped
    as the map wraps (any, a diagonal one or a straight one); else the
    place, one two away or one off the map."""
    m = p["map"]
    w, h, flags = m["width"], m["height"], m["flags"]
    x, y = p["from"]
    e = edge if edge is not None else rng.choices(range(4), (6, 4, 4, 2))[0]
    steps = rng.sample(NEIGHBOURS, len(NEIGHBOURS))
    if e == 3:
        # Off the map only where real games' callers ask so.
        dx, dy = steps[0]
        off = [(x + 2 * dx, y + 2 * dy), (x + dx, y + dy) if not flags else (-1, y)]
        return rng.choice([(x, y)] + [t for t in off if "path-to-x" in p["negative"] or 0 <= t[0] < w and 0 <= t[1] < h])
    # The diagonal steps change both coordinates, the straight ones one.
    steps = [d for d in steps if e == 0 or (e == 1) == (0 not in d)] + steps
    for dx, dy in steps:
        tx, ty = x + dx, y + dy
        if flags & 1:
            tx %= w
        if flags & 2:
            ty %= h
        if 0 <= tx < w and 0 <= ty < h:
            return tx, ty
    dx, dy = steps[0]
    return (x + dx, y + dy) if "path-to-x" in p["negative"] else (x, y)


def value(rng: random.Random, lay, st, base: str, edge: int | None, ctx: dict, places: dict[str, int],
          guests, flags: int | None = None) -> int:
    """A value of one of KINDS, with the edge'th case in edge states; the
    steps need the flags."""
    if base in ("path-net", "path-search-net"):
        return make_net(rng, lay, st, places, guests, ctx, edge, base == "path-search-net")
    if base == "path-walker":
        # A unit's path: random bytes but for its length.
        a = lay.place(WALKER_SIZE, 0)
        v = WALKER_LENGTHS[edge] if edge is not None else rng.choice(WALKER_LENGTHS + (rng.randrange(0x100),) * 4)
        w32(st, a + UNIT_PATH_LENGTH, v)
        return a
    p = ctx.get("path")
    if p is None:
        raise RuntimeError(f"a {base} argument needs a path-net before it")
    q = ctx["query"]
    if base == "path-x":
        p["from"] = from_place(rng, p, q, edge)
    if base == "path-to-x":
        if "from" not in p:
            raise RuntimeError("a path-to-x needs a path-x before it")
        p["to"] = to_place(rng, p, edge)
    if base in ("path-x", "path-y"):
        if "from" not in p:
            raise RuntimeError("a path-y needs a path-x before it")
        return p["from"][base == "path-y"] & M32
    if base == "path-goal-x":
        w, h = p["map"]["width"], p["map"]["height"]
        e = edge if edge is not None else rng.choices(range(3), (18, 1, 1))[0]
        # Off the map, none (-1), where real games' callers pass it.
        p["goal"] = [(rng.randrange(w), rng.randrange(h)), p["from"],
                     (-1, -1) if "path-goal-x" in p["negative"] else p["from"]][e]
        return p["goal"][0] & M32
    if base == "path-goal-y":
        return p["goal"][1] & M32
    if base == "path-to-y" and "to" not in p:
        raise RuntimeError("a path-to-y needs a path-to-x before it")
    if base in ("path-to-x", "path-to-y"):
        return p["to"][base == "path-to-y"] & M32
    if base == "path-unit":
        e = edge if edge is not None else rng.choices(range(3), (12, 3, 2))[0]
        return [q["unit"], rng.choice(q["stack"] + q["near"] or [q["unit"]]), 0][e]
    if base == "path-player":
        e = edge if edge is not None else rng.choices(range(3), (10, 6, 1))[0]
        return [q["owner"], rng.randrange(1, PLAYERS), 0][e]
    if base == "path-flags":
        # terrain_only (the high bit) only where real games' callers pass it,
        # none never; with unknown_capped only new_path and keep_arrays, as
        # the search's callers have it (real games' flags are at most 0x2101).
        neg = "path-flags" in p["negative"]
        if rng.random() < 0.15:
            return rng.choice([f for f in CALLERS_FLAGS if neg or f < TERRAIN_ONLY])
        v = sum(f for f in FLAGS if rng.random() < (0.15 if f == SEA_TRADE else 0.06 if f in NARROW else 0.2))
        if v & UNKNOWN_CAPPED:
            v &= UNKNOWN_CAPPED | NEW_PATH | KEEP_ARRAYS
        return v | (TERRAIN_ONLY if neg and rng.random() < 0.15 else 0) or KEEP_ARRAYS
    if base == "path-direction":
        return rng.randrange(1, 9)
    if base not in ("path-steps",):
        raise RuntimeError(f"unknown kind {base}")
    none = rng.random() < 0.3 and (flags is None or flags & TERRAIN_ONLY or not flags & UNKNOWN_CAPPED)
    return 0 if none else p["steps"]
