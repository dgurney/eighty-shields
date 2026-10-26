"""The moves for the overrides suite (gen_overrides.py;
civ3/game/unit_move.cpp, docs/re/units.md, "Moving"). gen_overrides
registers the kinds among its combined ones, whose edge cases combine:

- move-unit: a unit of the commands' world (unit_commands.py's command-unit),
  its world's units as large as the game's (unit_queries.py's, with their
  animations), and what the moves read beyond it: its vtable's step's end
  a callback (thiscall2) beside the commands' (thiscall3); the units'
  escorters' vectors, a few ids or none, its chain of escortees, its group
  move and its orders, its path and its place before; its flag's captive,
  mostly none; the tiles' airfields, radar towers, outposts, camps, huts,
  colonies (whose list's objects have their owners) and city areas; the
  victory locations, now and then at a neighbour; the players' capitals,
  treaties, wars, reported barbarian attacks and races, the game's players,
  flags' rewards and unknown_514, the setup's flag rule, and the
  governments' military police;
- move-x, move-y: a place: mostly a neighbour of the unit, else its own, one
  off the map or any;
- move-direction: a direction (neighbor_offset's): mostly 1 to 8, else 0, 9
  or any;
- move-player: a player: mostly one of the world's, else -1, 0, the unit's
  owner or any;
- move-state: an order (Unit::State): mostly one set_state treats apart.

The kinds but the first need it first among the arguments (ecx), but for
move-direction and move-state, which need none."""

from __future__ import annotations

import random
import struct

from . import city_turn, unit_commands, unit_queries

M32 = 0xFFFFFFFF

# The unit's fields (unit.h) beyond the queries': its place before, its
# orders, the go-to's path and its length, its escortee and its flag's
# captive, its group move, its escorters' vector (first, last, end), its
# animation's bytes that set_state and the moves read.
UNIT_PREVIOUS, UNIT_STATE, UNIT_PATH, UNIT_PATH_LENGTH = 0x2C, 0x64, 0xC0, 0x1C0
UNIT_ESCORTEE, UNIT_CAPTIVE_TYPE, UNIT_CAPTIVE_RACE, UNIT_GROUP_MOVE = 0x1C4, 0x1EA, 0x1EC, 0x1E8
UNIT_ESCORTERS_FIRST, UNIT_24D, UNIT_22C, UNIT_AUTOMATED = 0x220, 0x24D, 0x22C, 0x68
UNIT_VTABLE, UNIT_SLOTS, STEP_END_SLOT, AI_LIKES_SLOT = 0x00, 0x70 // 4, 0x28, 0x2C
UNIT_IDS = unit_queries.UNIT_IDS
# A tile's (map.h): its overlays and their bits of a goody hut, a camp, an
# airfield, a radar tower and an outpost; its building's id, its territory
# and the city whose area it is in.
TILE_OVERLAYS, TILE_BUILDING, TILE_TERRITORY, TILE_AREA = 0x28, 0x1C, 0x05, 0x6C
HUT, CAMP, AIRFIELD, RADAR, OUTPOST = 1 << 5, 1 << 7, 1 << 29, 1 << 30, 1 << 31
# The colonies' and victory locations' lists (id_list.h) and their objects:
# a colony's owner byte, a location's place as words.
COLONIES, COLONY_SIZE, COLONY_OWNER = 6, 0x30, 0x2C
PLACES, PLACE_SIZE, PLACE_X, PLACE_Y = 4, 0x2C, 0x24, 0x28
ITEM = 0x1C
# The players' (player.h): treaties by other, and the game's players, its
# flags' gold and score (unknown_340[10], unknown_36c) and unknown_514.
PLAYER_SIZE = 0x20E4
PLAYER_TREATIES, PLAYER_BUILDING_COUNTS = 0xF30, 0x15DC
PLAYERS = 4
GAME_PLAYERS, GAME_FLAG_SCORE, GAME_FLAG_GOLD, GAME_514 = 0x68, 0x368, 0x36C, 0x514
# A city's vtable (city.h) and the slot the moves call.
CITY_SLOTS, CITY_METHOD_38 = 0x40, 0x38
# The network object's queue of moves' units (animation_queue.cpp).
MOVE_IDS = 0x44268
# The governments (GOVT, 0x1e8 bytes) and their military police limit.
GOVERNMENTS, GOVERNMENT_SIZE, GOVERNMENT_POLICE = 4, 0x1E8, 0x1AC
STATES = (0, 1, 0x0F, 0x10, 0x1F, 0x20, 0x21, 0x22)
KINDS = {"move-unit": 4, "move-x": 4, "move-y": 1, "move-direction": 3, "move-player": 4, "move-state": len(STATES)}
FIRST = ("move-unit",)
GUESTS = {"move-unit": unit_commands.GUESTS["command-unit"] + (("thiscall2", None),)}


def w32(st, a: int, v: int):
    st.write(a, (v & M32).to_bytes(4, "little"))


def w16(st, a: int, v: int):
    st.write(a, (v & 0xFFFF).to_bytes(2, "little"))


def read_bytes(st, a: int, n: int) -> bytes:
    """The n bytes at `a` as the state's last write of them leaves them."""
    for at, data in reversed(st.writes):
        if at <= a and a + n <= at + len(data):
            return bytes(data[a - at:a - at + n])
    raise KeyError(f"the state writes no {n} bytes at {a:08x}")


def place(lay, st, data: bytes) -> int:
    a = lay.place(len(data), 0)
    st.write(a, data)
    return a


def neighbours(x: int, y: int) -> list[tuple[int, int]]:
    return [(x + dx, y + dy) for dx, dy in unit_queries.NEIGHBOURS]


def on_map(m: dict, x: int, y: int) -> bool:
    return 0 <= x < m["width"] and 0 <= y < m["height"]


def tiles(rng: random.Random, st, ctx: dict, ux: int, uy: int):
    """The unit's tile's and its neighbours' buildings, camps, huts and city
    areas, as the game has them: a building's id with its kind's bit, the
    tile's owner of it its territory now and then."""
    m, cq = ctx["world-map"], ctx["city-query"]
    for x, y in [(ux, uy)] + neighbours(ux, uy):
        if not on_map(m, x, y):
            continue
        t = unit_queries.tile_of(m, x, y)
        flags = unit_queries.read32(st, t + TILE_OVERLAYS) & ~(HUT | CAMP | AIRFIELD | RADAR | OUTPOST)
        for bit, share in ((HUT, 0.15), (CAMP, 0.15), (AIRFIELD, 0.15), (RADAR, 0.1), (OUTPOST, 0.1)):
            if rng.random() < share:
                flags |= bit
        w32(st, t + TILE_OVERLAYS, flags)
        w16(st, t + TILE_BUILDING, rng.choice((-1, -1, rng.randrange(COLONIES))))
        w16(st, t + TILE_AREA, rng.choice((-1, -1, rng.randrange(len(cq["cities"])), rng.randrange(-1, 8))))
        st.write(t + TILE_TERRITORY, bytes([rng.randrange(PLAYERS) if rng.random() < 0.9 else rng.randrange(256)]))


def make_world(rng: random.Random, lay, st, places: dict[str, int], guests, ctx: dict, edge: int | None) -> int:
    u = unit_commands.make_world(rng, lay, st, places, guests, ctx, edge)
    q, r, m = ctx["query"], ctx["unit-rules"], ctx["world-map"]
    ux, uy = q["x"], q["y"]
    units = [u] + q["stack"] + q["near"]

    # The unit's vtable: the step's end and the commands' callback.
    slots = [rng.getrandbits(32) for _ in range(UNIT_SLOTS)]
    slots[STEP_END_SLOT // 4] = guests["thiscall2"].entry
    slots[AI_LIKES_SLOT // 4] = guests["thiscall3"].entry
    w32(st, u + UNIT_VTABLE, place(lay, st, b"".join(v.to_bytes(4, "little") for v in slots)))

    # The units' escorters' vectors, escortees and group moves: chains end,
    # and only the unit escorts in a group, now and then.
    ids = {unit_queries.read32(st, v + unit_queries.UNIT["id"]): v for v in units}
    for v in units:
        n = rng.choice((0, 0, 1, 2, 3))
        escorters = [rng.choice((M32, M32, rng.choice(list(ids)))) for _ in range(n)]
        first = place(lay, st, b"".join(e.to_bytes(4, "little") for e in escorters) or bytes(4))
        st.write(v + UNIT_ESCORTERS_FIRST, struct.pack("<III", first, first + 4 * n, first + 4 * n))
        w32(st, v + UNIT_ESCORTEE, M32)
        st.write(v + UNIT_GROUP_MOVE, b"\0")
    others = [i for i in ids if ids[i] != u]
    if others and rng.random() < 0.3:
        chain = rng.sample(others, min(len(others), rng.choice((1, 1, 2))))
        at = u
        for i in chain:
            w32(st, at + UNIT_ESCORTEE, i)
            at = ids[i]
    st.write(u + UNIT_GROUP_MOVE, bytes([0 if rng.random() < 0.6 else rng.choice((1, 1, rng.randrange(256)))]))

    # Its orders, path, place before, flag and the bytes the animation
    # reads.
    w32(st, u + UNIT_STATE, rng.choice(STATES + (rng.randrange(0x30),)))
    length = rng.choice((0, 0, 1, 2, 5, 0x100)) if rng.random() < 0.95 else rng.getrandbits(32)
    w32(st, u + UNIT_PATH_LENGTH, length)
    st.write(u + UNIT_PATH, bytes(rng.choice((1, 2, 3, 4, 5, 6, 7, 8, 8, 0, 9)) for _ in range(0x100)))
    px, py = rng.choice(neighbours(ux, uy) + [(ux, uy), (-1, -1)])
    st.write(u + UNIT_PREVIOUS, struct.pack("<ii", px, py))
    if rng.random() < 0.25:
        st.write(u + UNIT_CAPTIVE_RACE, bytes([rng.randrange(unit_queries.CIVS)]))
        w16(st, u + UNIT_CAPTIVE_TYPE, rng.randrange(r["n"]))
    st.write(u + UNIT_24D, bytes([rng.choice((0, 1))]))
    st.write(u + UNIT_AUTOMATED, bytes([rng.choice((0, 0, 1))]))
    w32(st, u + UNIT_22C, 0 if rng.random() < 0.9 else 1)

    tiles(rng, st, ctx, ux, uy)
    # The tile units' list as the game keeps it: its slots with room for a
    # few more, mostly, else full, which grows it; free slots on its free
    # list now and then.
    lst = places["tile_units"]
    last = unit_queries.read32(st, lst + 0x10)
    last = -1 if last == M32 else last
    used = read_bytes(st, unit_queries.read32(st, lst + 4), 8 * (last + 1)) if last >= 0 else b""
    spare = rng.choice((0, 2, 4, 4))
    free = [last + 1 + k for k in range(spare) if rng.random() < 0.5]
    entries = bytearray(used + b"".join(struct.pack("<iI", -1, M32) for _ in range(spare)))
    for k, at in enumerate(free):
        struct.pack_into("<i", entries, 8 * at, free[k + 1] if k + 1 < len(free) else -1)
    w32(st, lst + 4, place(lay, st, bytes(entries) or bytes(8)))
    w32(st, lst + 0x08, free[0] if free else M32)
    w32(st, lst + 0x0C, len(free))
    w32(st, lst + 0x10, max(free) if free else last)
    w32(st, lst + 0x14, last + 1 + spare)
    # The cities' vtables: the method the moves call when their tiles
    # change (slot 0x38) a callback.
    slots = [rng.getrandbits(32) for _ in range(CITY_SLOTS)]
    slots[CITY_METHOD_38 // 4] = guests["thiscall1"].entry
    vtable = place(lay, st, b"".join(v.to_bytes(4, "little") for v in slots))
    for city in ctx["city-query"]["cities"]:
        w32(st, city, vtable)

    # The colonies' list, its objects' owners mostly the world's players.
    items = []
    for _ in range(COLONIES):
        obj = bytearray(rng.randbytes(COLONY_SIZE))
        obj[COLONY_OWNER] = rng.randrange(PLAYERS) if rng.random() < 0.9 else rng.randrange(256)
        items.append(0 if rng.random() < 0.1 else place(lay, st, bytes(obj)) + ITEM)
    w32(st, places["colony_list"] + 4, place(lay, st, b"".join(struct.pack("<iI", -1, i) for i in items)))
    w32(st, places["colony_list"] + 0x10, COLONIES - 1)
    # The victory locations, now and then at a neighbour of the unit.
    if "victory_location_list" in places:
        items = []
        for _ in range(PLACES):
            obj = bytearray(rng.randbytes(PLACE_SIZE))
            x, y = rng.choice(neighbours(ux, uy)) if rng.random() < 0.5 else (rng.randrange(m["width"]), 0)
            struct.pack_into("<H", obj, PLACE_X, x & 0xFFFF)
            struct.pack_into("<H", obj, PLACE_Y, y & 0xFFFF)
            items.append(0 if rng.random() < 0.1 else place(lay, st, bytes(obj)) + ITEM)
        w32(st, places["victory_location_list"] + 4, place(lay, st, b"".join(struct.pack("<iI", -1, i) for i in items)))
        w32(st, places["victory_location_list"] + 0x10, PLACES - 1)

    # The players: capitals mostly the world's cities, treaties, wars and
    # the barbarian attacks they have heard of.
    cities = len(ctx["city-query"]["cities"])
    for k in range(PLAYERS):
        off = PLAYER_SIZE * k
        capital = rng.randrange(cities) if rng.random() < 0.8 else M32
        w32(st, places["players"] + off + 0x2C, capital)
        if "players_capital" in places:
            w32(st, places["players_capital"] + off, capital)
        st.write(places["players"] + off + PLAYER_TREATIES,
                 b"".join(rng.choice((0, 0, 1, 4, 5, 2)).to_bytes(4, "little") for _ in range(32)))
        if "players_at_war" in places:
            st.write(places["players_at_war"] + off, bytes(rng.choice((0, 0, 1)) for _ in range(32)))
        if "players_unknown_50" in places:
            st.write(places["players_unknown_50"] + off, bytes(rng.choice((0, 0, 1)) for _ in range(0x4C)))
        if "players_race" in places:
            w32(st, places["players_race"] + off, rng.randrange(unit_queries.CIVS))
    game = places["game"]
    w32(st, game + GAME_PLAYERS, rng.getrandbits(PLAYERS) if rng.random() < 0.9 else rng.getrandbits(32))
    w32(st, game + GAME_FLAG_SCORE, rng.choice((0, 1, 10)))
    w32(st, game + GAME_FLAG_GOLD, rng.choice((0, 25, 100, -50)))
    st.write(game + GAME_514, bytes([rng.choice((0, 1))]))
    if "game_setup_respawn_flag" in places:
        w32(st, places["game_setup_respawn_flag"], rng.choice((0, 1, 1, 2)))
    if "scenario_governments" in places:
        govs = bytearray(rng.randbytes(GOVERNMENT_SIZE * GOVERNMENTS))
        for g in range(GOVERNMENTS):
            struct.pack_into("<i", govs, GOVERNMENT_SIZE * g + GOVERNMENT_POLICE, rng.choice((0, 0, 1, 3)))
        w32(st, places["scenario_governments"], place(lay, st, bytes(govs)))
    # What a city's happiness, which a military unit's police change,
    # reads as city_turn.py's worlds have it: the rules it divides by and
    # the players' counts of their buildings.
    for name in ("scenario_citizens_per_happy_face", "scenario_draft_turn_penalty", "scenario_riot_chance"):
        if name in places:
            w32(st, places[name], rng.choice((1, 2, 3, 20)))
    if "scenario_citizens" in places:
        w32(st, places["scenario_citizens"], place(lay, st, city_turn.records(
            rng, city_turn.CTZNS, city_turn.CTZN_SIZE,
            [(city_turn.CTZN_LUXURY + 4 * k, lambda i: rng.choice((0, 0, 1, 2, 3))) for k in range(3)])))
    for city in ctx["city-query"]["cities"]:
        city_turn.city_turn(rng, lay, st, city, False, 3, ctx["city-query"]["n"], ctx["city-query"]["types"])
    if "players_building_counts" in places:
        n = max(ctx["city-query"]["n"], 1)
        for k in range(PLAYERS):
            counts = place(lay, st, b"".join(struct.pack("<h", rng.choice((0, 0, 1, 2))) for _ in range(n)))
            w32(st, places["players"] + PLAYER_SIZE * k + PLAYER_BUILDING_COUNTS, counts)
            w32(st, places["players_building_counts"] + PLAYER_SIZE * k, counts)
    # The network game's queue of moves holds the unit now and then.
    if "mp_object" in places and rng.random() < 0.3:
        w32(st, places["mp_object"] + MOVE_IDS + 4 * rng.randrange(4), unit_queries.read32(st, u + 0x20))
    ctx["move"] = {"unit": u}
    return u


def value(rng: random.Random, lay, st, base: str, edge: int | None, ctx: dict, places: dict[str, int],
          guests) -> int:
    """A value of one of KINDS, with the edge'th case in edge states."""
    if base == "move-unit":
        return make_world(rng, lay, st, places, guests, ctx, edge)
    if base == "move-direction":
        e = edge if edge is not None else rng.choices(range(3), (1, 1, 30))[0]
        return [0, 9, rng.randrange(1, 9)][e] if rng.random() < 0.98 or edge is not None else rng.getrandbits(32)
    if base == "move-state":
        e = edge if edge is not None else rng.randrange(len(STATES) + 2)
        return STATES[e] if e < len(STATES) else rng.randrange(0x30)
    if "move" not in ctx:
        raise RuntimeError(f"a {base} argument needs a move-unit before it")
    q, m = ctx["query"], ctx["world-map"]
    if base == "move-x":
        e = edge if edge is not None else rng.choices(range(4), (12, 3, 1, 1))[0]
        ctx["move-to"] = [rng.choice(neighbours(q["x"], q["y"])), (q["x"], q["y"]),
                          (rng.choice((-1, m["width"])), rng.randrange(m["height"])),
                          (rng.getrandbits(32), rng.getrandbits(32))][e]
        return ctx["move-to"][0] & M32
    if base == "move-y":
        if "move-to" not in ctx:
            raise RuntimeError("a move-y needs a move-x before it")
        return ctx["move-to"][1] & M32
    if base == "move-player":
        e = edge if edge is not None else rng.choices(range(4), (2, 2, 2, 12))[0]
        return [M32, 0, q["owner"], rng.randrange(PLAYERS) if rng.random() < 0.95 else rng.getrandbits(32)][e] & M32
    raise RuntimeError(f"unknown kind {base}")
