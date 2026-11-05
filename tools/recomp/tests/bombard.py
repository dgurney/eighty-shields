"""Bombardment for the overrides suite (gen_overrides.py; civ3/game/bombard.cpp,
docs/re/combat.md, "Bombardment"). gen_overrides registers the kinds among
its combined ones, whose edge cases combine:

- bombard-unit: a unit of a world of units and cities (city_queries.py's
  city-world-units, around unit_queries.py's query-unit), their damage
  mostly small, that bombards: its type's bombard strength mostly 1 to 8,
  else 0, its lethal land and sea bombardment now and then, every type's
  rate of fire mostly 1 to 3, else 0, -1 or 6, and its own mostly 2 to 6;
  the screen player mostly its owner; and the target of its automatic
  bombardment mostly the city's place, else a unit's around it, -1 or
  another;
- bombard-city: the city of the world near the unit, its size mostly a
  few, else 1 or 0;
- bombard-defender: another unit of the world, mostly one around it, which
  is now and then moved onto the city's place (its x and y only);
- bombard-x, bombard-y: a target: mostly a unit's around it or the city's
  place, else the unit's own or -500 for both (the neighbour of the
  direction, which unit_bombard passes at 0x005c1481);
- bombard-direction: neighbor_offset's index of a tile around, in the
  bombard's range: a neighbour mostly, else one two tiles away;
- bombard-rate: a least rate of fire, 0 or 1, as the callers pass;
- mp-queue: the network game's queue of animations (the global mp_object's
  arrays, at an offset of it: bombard.cpp's queue): a few entries, their
  times rising with gaps among them, some started, and the rest empty; as
  the dword at its first time. mp-move-queue is the
  same of the queue of moves after it, which has no started flags.
- strike-order-unit: a full move-unit world, with the weapon's nuclear,
  cruise or special bombard ability, and the strike's valid map target;
  nuclear victims follow the nine target tiles, and SDI belongs to an
  affected rival's listed city and small-wonder table;
- air-unit, air-rival: two living enemy aircraft, with their actual type
  strengths and experience hit points, for an interception;
- credit-unit, credit-loser: a winner and enemy loser before removal,
  sometimes an army member or an elite unit, with per-type counts derived
  from the units. Naval cases include a ship carrying a flag's captor.

The kinds but the first need it first among the arguments (ecx, or x)."""

from __future__ import annotations

import os
import random
import struct

from . import city_queries, ranges, unit_move, unit_queries

M32 = 0xFFFFFFFF

# The unit types' fields that bombardment reads.
TYPE_SIZE, BOMBARD, RATE, ABILITIES = 0x138, 0x48, 0x6C, 0x88
# Lethal land and sea bombardment, without which a defender keeps a hit point.
LETHAL = (0x1B, 0x1C)
UNIT_X, UNIT_DAMAGE, UNIT_BOMBARD_TARGET = 0x24, 0x4C, 0x1E0
NEIGHBOUR = -500 & M32
KINDS = {"bombard-unit": 4, "bombard-city": 3, "bombard-defender": 3, "bombard-x": 5,
         "bombard-y": 1, "bombard-direction": 4, "bombard-rate": 5, "mp-queue": 4, "mp-move-queue": 4,
         "air-unit": 4, "air-rival": 1, "air-x": 1, "air-y": 1,
         "strike-order-unit": 4, "strike-x": 4, "strike-y": 1,
         "credit-unit": 4, "credit-loser": 3, "nuke-victims": 1, "nuke-victim-flags": 1, "nuke-sdi": 3}
FIRST = ("bombard-unit", "air-unit", "strike-order-unit", "credit-unit")
GUESTS = {"bombard-unit": city_queries.GUESTS["city-world-units"],
          "air-unit": unit_queries.GUESTS["query-unit"],
          "strike-order-unit": unit_move.GUESTS["move-unit"] + (("nuke_terrain_rule", None),),
          "credit-unit": unit_move.GUESTS["move-unit"]}
# The queue's arrays (bombard.cpp's queue), by their offsets in mp_object:
# the times and the started flags, and the entries' other dwords and bytes,
# which an insertion moves up with them. 0x2000 entries each.
QUEUE_ENTRIES = 0x2000
QUEUE_TIME, QUEUE_STARTED = 0x3A268, 0x2268
QUEUE_DWORDS, QUEUE_BYTES = (0x4268, 0xC268, 0x14268, 0x28268, 0x30268, 0x72268), (0x1C268, 0x1E268, 0x38268)
# The queue of moves after it (animation_queue.cpp's queue_move): its times
# and its other arrays.
MOVE_TIME = 0x6A268
MOVE_DWORDS, MOVE_BYTES = (0x44268, 0x4C268, 0x54268, 0x5C268), (0x64268, 0x66268, 0x68268)
# A file of zeros as large as the queue's times, which a state's driver reads
# (its F line) rather than the spec, where generate() keeps the tests'
# inputs (keep_zeros); the spec's writers are forked from it.
zeros: str | None = None


def keep_zeros(data_dir: str):
    global zeros
    os.makedirs(data_dir, exist_ok=True)
    path = os.path.join(data_dir, "queue-zeros.bin")
    if not os.path.exists(path) or os.path.getsize(path) != 4 * QUEUE_ENTRIES:
        with open(path + ".tmp", "wb") as f:
            f.write(bytes(4 * QUEUE_ENTRIES))
        os.replace(path + ".tmp", path)
    zeros = path


def w32(st, a: int, v: int):
    st.write32(a, v)


def make_world(rng: random.Random, lay, st, places: dict[str, int], guests, ctx: dict, edge: int | None,
               strike: bool = False) -> int:
    if strike:
        unit_move.make_world(rng, lay, st, places, guests, ctx, edge)
        cities = ctx["city-query"]
        city = cities["cities"][cities["own"]]
    else:
        city = city_queries.make_world(rng, lay, st, places, guests, ctx, None, True)
    q = ctx["query"]
    r = ctx["unit-rules"]
    # The players' tables of the improvements they have without building
    # them, which a city's defence against a bombard asks (has_improvement),
    # as the cities' own worlds have them.
    slots = [guests["hash_key_index"].entry if k == 6 else rng.getrandbits(32) for k in range(7)]
    vtable = city_queries.place(lay, st, b"".join(v.to_bytes(4, "little") for v in slots))
    n = unit_queries.read32(st, places["scenario_building_count"])
    for k in range(city_queries.PLAYERS):
        data = city_queries.hash_table(rng, lay, st, rng.choice(("none", "empty", "keys")), n, vtable)
        st.write(places["players"] + city_queries.PLAYER_SIZE * k + city_queries.PLAYER_HASH, data)
        st.write(places["players_hash"] + city_queries.PLAYER_SIZE * k, data)
    e = edge if edge is not None else rng.choices(range(4), (1, 1, 1, 12))[0]
    for t in range(r["n"]):
        # (Of the install's PRTO records' rates, 0 to 3.)
        rate = rng.choice((1, 1, 2, 3)) if rng.random() < 0.85 else 0
        w32(st, r["types"] + TYPE_SIZE * t + RATE, rate)
    # The units' damage small, as real games' (0 to 4), so that most can
    # defend and some die.
    for u in [q["unit"]] + q["stack"] + q["near"]:
        st.write(u + UNIT_DAMAGE, struct.pack("<i", rng.choice((0, 0, 1, 2, 3, 4))))
    own = r["types"] + TYPE_SIZE * q["type"]
    # A type without a bombard strength only for the roll, which checks for
    # one: the game's other bombards come from a bombard order or a battle's
    # collateral damage, which a type with a bombard strength gives.
    w32(st, own + BOMBARD, [0 if ctx.get("function") == "fighter_bombard_roll" else 1, 1, 255, rng.randrange(1, 9)][e])
    # Its own rate of fire mostly higher, so that its rounds kill, and the
    # screen mostly its owner's, so that the battle is shown.
    if rng.random() < 0.7:
        w32(st, own + RATE, rng.randrange(2, 7))
    if "screen_player" in places and rng.random() < 0.5:
        w32(st, places["screen_player"], q["owner"])
    # The abilities' top byte, which holds the lethal ones, random but for
    # them, and never bit 31, which no PRTO record of the install has.
    top = rng.getrandbits(7)
    for a in LETHAL:
        top = top & ~(1 << a - 24) | (rng.random() < 0.5) << a - 24
    st.write(own + ABILITIES + 3, bytes([top]))
    # The city's size, which a bombard of its population needs above 1.
    st.write(city + 0x138, struct.pack("<i", rng.choice((1, 0, 3, 5, 8)) if rng.random() < 0.9 else
                                       rng.randrange(-2, 30)))
    cq = ctx["city-query"]
    ctx["bombard"] = {"city": city, "x": cq["x"], "y": cq["y"]}
    # The target of its automatic bombardment.
    near = [(x, y) for _, x, y, _ in q["near_units"]]
    target = rng.choice([(cq["x"], cq["y"]), (cq["x"], cq["y"]), rng.choice(near) if near else (q["x"], q["y"]),
                         (-1, -1), ((q["x"] + 3) % ctx["world-map"]["width"],
                                    q["y"] - 1 if q["y"] > 0 else q["y"] + 1)])
    st.write(q["unit"] + UNIT_BOMBARD_TARGET, struct.pack("<ii", *target))
    return q["unit"]


def value(rng: random.Random, lay, st, base: str, edge: int | None, ctx: dict, places: dict[str, int],
          guests) -> int:
    """A value of one of KINDS, with the edge'th case in edge states."""
    if base == "credit-unit":
        ctx["unit-kinds"].add("battle-unit")
        make_world(rng, lay, st, places, guests, ctx, edge, True)
        return credit_world(rng, lay, st, places, ctx)
    if base == "credit-loser":
        q = ctx["query"]
        if "credit-loser" in ctx:
            return ctx["credit-loser"]
        winner = ctx["credit-winner"]
        others = [u for u in [q["unit"]] + q["stack"] + q["near"] if u != winner and
                  unit_queries.read32(st, u + 0x34) != unit_queries.read32(st, winner + 0x34)]
        return others[0] if edge == 0 else others[-1] if edge == 1 else rng.choice(others)
    if base == "nuke-victim-flags":
        a = victims(lay, st, places, ctx)
        return [unit_queries.read32(st, a + i * 4) for i in range(8)]
    if base == "nuke-victims":
        return victims(lay, st, places, ctx)
    if base == "nuke-sdi":
        return sdi_world(rng, st, places, ctx, edge)
    if base == "strike-order-unit":
        unit = make_world(rng, lay, st, places, guests, ctx, edge, True)
        q, rules = ctx["query"], ctx["unit-rules"]
        own = rules["types"] + TYPE_SIZE * q["type"]
        fn = ctx["function"]
        ability = 16 if fn in ("unit_prepare_nuke", "unit_nuke", "unit_nuke_blast", "unit_nuke_intercepted", "unit_animate_nuke_launch", "unit_animate_sdi") else \
                  3 if fn in ("unit_cruise_missile", "fighter_missile_bombard", "unit_animate_cruise_missile") else \
                  rng.choice((0, 3, 16)) if fn in ("unit_prepare_bombard", "unit_bombard_tile", "unit_check_bombard_target") else 0
        bits = unit_queries.read32(st, own + ABILITIES) & ~((1 << 3) | (1 << 16))
        w32(st, own + ABILITIES, bits | (1 << ability if ability else 0))
        if fn == "fighter_special_bombard":
            w32(st, own + 0xAC, unit_queries.read32(st, own + 0xAC) | 0x20000)
        if fn.startswith("unit_animate_"):
            animation_world(rng, lay, st, places, ctx)
        if fn in ("unit_prepare_nuke", "unit_nuke", "unit_nuke_blast", "unit_nuke_intercepted"):
            w32(st, places["game"] + 0x40, rng.randrange(5))
            for p in range(unit_queries.PLAYERS):
                for field, offset in (("players_relations_11", 11 * 4), ("players_relations_12", 12 * 4)):
                    for other in range(32):
                        value = unit_queries.read32(st, places["players"] + p * unit_queries.PLAYER_SIZE + 0x1B0 + 19 * 4 * other + offset)
                        w32(st, places[field] + p * unit_queries.PLAYER_SIZE + 19 * 4 * other, value)
        if fn == "unit_nuke_blast":
            terrain = unit_queries.read32(st, places["scenario_terrains"])
            effect = rng.choice((-1, 0, 1, 2, 3, 11, 14))
            for i in range(unit_queries.TERR_COUNT):
                w32(st, terrain + unit_queries.TERR_SIZE * i + 0x74, effect)
            w32(st, ctx["world-map"]["vtable"] + 0x120, guests["nuke_terrain_rule"].entry)
        return unit
    if base == "strike-x":
        q, b = ctx["query"], ctx["bombard"]
        m = ctx["world-map"]
        near = [(x, y) for _, x, y, _ in q["near_units"] if 0 <= x < m["width"] and 0 <= y < m["height"]]
        e = edge if edge is not None else rng.randrange(4)
        target = [(b["x"], b["y"]), (q["x"], q["y"]), rng.choice(near) if near else (q["x"], q["y"]),
                  ((q["x"] + 2) % ctx["world-map"]["width"], q["y"])][e]
        ctx["strike-target"] = target
        # The replay's coordinates are samples. An order can target any
        # valid map tile within its weapon's range, including row/column 0.
        for slot in ("s0", "s1"):
            ranges.reached(st, slot, "a valid strike target selected on the world's map "
                           "(unit_check_bombard_target and the strike order, docs/re/combat.md)")
        if ctx["function"] == "unit_nuke" and rng.random() < 0.5:
            sdi_world(rng, st, places, ctx, None)
        return target[0] & M32
    if base == "strike-y":
        return ctx["strike-target"][1] & M32
    if base == "air-unit":
        return air_world(rng, lay, st, places, guests, ctx, edge)
    if base.startswith("air-"):
        q = ctx["air"]
        if base in ("air-x", "air-y"):
            ranges.reached(st, "s2" if base == "air-x" else "s3",
                           "an interception at the bomber's valid map tile, passed by "
                           "unit_try_flying_over_tile (0x005c68a0) to fighter_air_combat")
        return q[{"air-rival": "rival", "air-x": "x", "air-y": "y"}[base]]
    if base == "bombard-unit":
        return make_world(rng, lay, st, places, guests, ctx, edge)
    if base == "bombard-direction":
        e = edge if edge is not None else rng.choices(range(4), (1, 1, 1, 12))[0]
        return [1, 8, 24, rng.randrange(1, 9)][e]
    if base == "bombard-rate":
        e = edge if edge is not None else rng.choices(range(5), (6, 6, 1, 1, 1))[0]
        return [0, 1, 0, 1, rng.randrange(2)][e]
    if base in ("mp-queue", "mp-move-queue"):
        return queue(rng, st, places, edge, base == "mp-move-queue")
    b = ctx.get("bombard")
    if b is None:
        raise RuntimeError(f"a {base} argument needs a bombard-unit before it")
    q = ctx["query"]
    if base == "bombard-city":
        return b["city"]
    if base == "bombard-defender":
        e = edge if edge is not None else rng.choices(range(3), (8, 2, 1))[0]
        pick = [q["near"], q["stack"], [q["unit"]]][e] or q["stack"] or [q["unit"]]
        d = rng.choice(pick)
        if rng.random() < 0.4:
            st.write(d + UNIT_X, struct.pack("<ii", b["x"], b["y"]))
        return d
    if base == "bombard-x":
        e = edge if edge is not None else rng.choices(range(5), (5, 8, 2, 2, 1))[0]
        near = [(x, y) for _, x, y, _ in q["near_units"]]
        b["target"] = [(b["x"], b["y"]), rng.choice(near) if near else (q["x"], q["y"]), (q["x"], q["y"]),
                       (NEIGHBOUR, NEIGHBOUR), (NEIGHBOUR, NEIGHBOUR)][e]
        return b["target"][0] & M32
    # bombard-y
    if "target" not in b:
        raise RuntimeError("a bombard-y needs a bombard-x before it")
    return b["target"][1] & M32


def credit_world(rng, lay, st, places, ctx):
    """A kill occurs before the losing unit is removed. Counts therefore
    include it; the RULE's battle-created unit can be any PRTO index.
    Enslavement's target is another valid PRTO index, or none, as its reader
    accepts, and the action is its bit within actions[1], not its selector.
    """
    q, r = ctx["query"], ctx["unit-rules"]
    units = list(dict.fromkeys([q["unit"]] + q["stack"] + q["near"]))
    # A member can win on behalf of its army, too. Keep its real container
    # and the army's other members, rather than inventing a container id.
    winner = rng.choice(units) if rng.random() < 0.35 else q["unit"]
    def ship(u):
        t = r["types"] + TYPE_SIZE * unit_queries.read32(st, u + 0x40)
        return unit_queries.read32(st, t + 0x9C) == 1 and not unit_queries.read32(st, t + ABILITIES) & (1 << 18)
    m = ctx["world-map"]
    ships = [u for u in units if ship(u) and unit_queries.read32(st, u + 0x60) == M32 and
             unit_queries.read32(st, u + 0x24) < m["width"] and unit_queries.read32(st, u + 0x28) < m["height"] and
             11 <= unit_queries.read32(st, unit_queries.tile_of(m, unit_queries.read32(st, u + 0x24),
                                                                unit_queries.read32(st, u + 0x28)) + unit_queries.TILE_TERRAIN) >> 12 & 15 <= 13]
    if ships and rng.random() < 0.5:
        winner = rng.choice(ships)
        enemies = [u for u in units if u != winner and ship(u) and
                   unit_queries.read32(st, u + 0x34) != unit_queries.read32(st, winner + 0x34)]
        if enemies:
            loser = ctx["credit-loser"] = rng.choice(enemies)
            held = {unit_queries.read32(st, u + 0x60) for u in units}
            flags = [u for u in units if u not in (winner, loser) and
                     unit_queries.read32(st, u + 0x34) == unit_queries.read32(st, loser + 0x34) and
                     unit_queries.read32(st, u + 0x20) not in held]
            if flags:
                flag = rng.choice(flags)
                # A ship carrying a unit which has captured a flag, as
                # capture_units and embark leave it in a flag game.
                w32(st, flag + 0x60, unit_queries.read32(st, loser + 0x20))
                st.write(flag + 0x24, unit_move.read_bytes(st, loser + 0x24, 8))
                st.write(flag + 0x1EC, bytes([rng.randrange(1, 4)]))
                st.write(flag + 0x1EA, struct.pack("<h", rng.randrange(r["n"])))
                t = r["types"] + TYPE_SIZE * unit_queries.read32(st, loser + 0x40)
                w32(st, t + unit_queries.TYPE["capacity"], 8)
                rechain(lay, st, places, m, units)
            w32(st, places["game"] + 0x24, unit_queries.read32(st, places["game"] + 0x24) | 0x20000)
            st.write(places["game_setup_capture_any_flag"], b"\1")
    ctx["credit-winner"] = winner
    kind = unit_queries.read32(st, winner + 0x40)
    t = r["types"] + TYPE_SIZE * kind
    if rng.random() < 0.5:
        w32(st, t + ABILITIES, unit_queries.read32(st, t + ABILITIES) | (1 << 15))
    if rng.random() < 0.5:
        w32(st, winner + 0x44, 3)
        w32(st, winner + 0x48, unit_queries.read32(st, winner + 0x48) & ~0x20)
    # Kill credit is given to the survivor, including when a scenario's
    # elite level has fewer hit points than another experience level.
    levels = unit_queries.read32(st, places["scenario_experience"])
    hp = unit_queries.read32(st, levels + unit_queries.EXPR_SIZE * unit_queries.read32(st, winner + 0x44) + unit_queries.EXPR_HP)
    hp += unit_queries.read32(st, t + unit_queries.TYPE["hit_point_bonus"])
    w32(st, winner + UNIT_DAMAGE, min(unit_queries.read32(st, winner + UNIT_DAMAGE), hp - 1))
    leader = rng.randrange(r["n"])
    w32(st, places["scenario_battle_created_unit"], leader)
    counts = [[0] * r["n"] for _ in range(32)]
    for u in units:
        counts[unit_queries.read32(st, u + 0x34)][unit_queries.read32(st, u + 0x40)] += 1
    for p in range(32):
        a = unit_queries.place(lay, st, b"".join(struct.pack("<h", n) for n in counts[p]))
        w32(st, places["players"] + unit_queries.PLAYER_SIZE * p + 0x15F0, a)
        w32(st, places["players_unit_type_counts"] + unit_queries.PLAYER_SIZE * p, a)
    for i in range(r["n"]):
        t = r["types"] + TYPE_SIZE * i
        w32(st, t + 0xF4, M32 if rng.random() < 0.4 else rng.randrange(r["n"]))
        action = unit_queries.read32(st, t + 0xAC)
        w32(st, t + 0xAC, action & ~0x40000 | (0x40000 if rng.random() < 0.5 else 0))
    if "credit-loser" in ctx:
        t = r["types"] + TYPE_SIZE * kind
        w32(st, t + 0xAC, unit_queries.read32(st, t + 0xAC) | 0x40000)
        w32(st, t + 0xF4, rng.randrange(r["n"]))
    return winner


def rechain(lay, st, places, m, units):
    """Rebuild TileUnits after moving a transported unit onto its ship."""
    chains = {t: [] for t in m["pool"] + [m["dummy"]]}
    for u in units:
        x, y = unit_queries.read32(st, u + 0x24), unit_queries.read32(st, u + 0x28)
        if x < m["width"] and y < m["height"]:
            chains[unit_queries.tile_of(m, x, y)].append(unit_queries.read32(st, u + 0x20))
    entries = []
    for tile, ids in chains.items():
        head = -1
        for i in reversed(ids):
            entries.append((head, i))
            head = len(entries) - 1
        w32(st, tile + unit_queries.TILE_UNIT, head)
    slots = b"".join(struct.pack("<iI", nxt, i) for nxt, i in entries)
    w32(st, places["tile_units"] + unit_queries.LIST_SLOTS,
        unit_queries.place(lay, st, slots + unit_queries.spare_slots(len(entries))))
    w32(st, places["tile_units"] + unit_queries.LIST_LAST, len(entries) - 1)
    unit_queries.list_room(st, places["tile_units"], len(entries))


def animation_world(rng, lay, st, places, ctx):
    """The map's two vectors have spare room for the launch's unit and SDI
    effect. Their existing entries are live units/animations. Completion
    is a stubbed query: the animator advances between its calls.
    """
    q = ctx["query"]
    for name in ("battle_units", "battle_effects"):
        a = unit_queries.place(lay, st, bytes(8 * 4))
        st.write(places[name], struct.pack("<IIII", 0, a, a, a + 8 * 4))
    m = ctx["world-map"]
    for name, value in (("screen_tile_left", 0), ("screen_tile_right", m["width"] - 2),
                        ("screen_tile_top", rng.randrange(m["height"])), ("screen_tile_bottom", m["height"] - 1)):
        w32(st, places[name], value)
    # The art's launch and death slots are populated or absent. These are
    # art pointers used only by the two presence queries, never dereferenced.
    art = unit_queries.place(lay, st, bytes(0x224))
    for offset in (0x214, 0x21C):
        w32(st, art + offset, art if rng.random() < 0.7 else 0)
    w32(st, q["unit"] + 0x360, art)


def victims(lay, st, places, ctx):
    """The affected players of the strike's nine tiles, as prepare_nuke
    records them: territory and holder, whose world-tile city/building
    methods use unknown_21/22 for their owners (gen_overrides.py).
    """
    q, m, rules = ctx["query"], ctx["world-map"], ctx["unit-rules"]
    x, y = ctx["strike-target"]
    owner = unit_queries.read32(st, q["unit"] + 0x34)
    marked = bytearray(32)
    def word(a):
        return unit_queries.read32(st, a)
    def small(a, n=1, signed=False):
        return int.from_bytes(unit_move.read_bytes(st, a, n), "little", signed=signed)
    def object_(name, slot):
        head = places[name]
        last = word(head + 0x10)
        slots = word(head + 4)
        if slot < 0 or last == M32 or slot > last or not slots:
            return 0
        item = word(slots + slot * 8 + 4)
        return item - 0x1C if item else 0
    def hidden(u):
        bits = word(rules["types"] + word(u + 0x40) * TYPE_SIZE + ABILITIES)
        container = object_("unit_list", word(u + 0x60))
        if container:
            army = word(rules["types"] + word(container + 0x40) * TYPE_SIZE + ABILITIES)
            if army & (1 << 0x12):
                bits |= army
        return bool(bits & (1 << 0x11))
    for dx, dy in [(0, 0)] + unit_queries.NEIGHBOURS:
        nx, ny = x + dx, y + dy
        if m["flags"] & 1:
            nx %= m["width"]
        if m["flags"] & 2:
            ny %= m["height"]
        if not (0 <= nx < m["width"] and 0 <= ny < m["height"]):
            continue
        tile = unit_queries.tile_of(m, nx, ny)
        territory = small(tile + 5)
        if territory and territory != owner:
            marked[territory] = 1
        city = small(tile + 0x1A, 2, True)
        if city != -1:
            holder = small(tile + 0x21) & 3
        else:
            holder = small(tile + 0x22) & 3 if small(tile + 0x1C, 2, True) != -1 else -1
            slot = word(tile + 0x0C)
            while slot != M32:
                # TileUnits slots contain an id, not an object pointer.
                table = word(places["tile_units"] + 4)
                entry = table + slot * 8
                u = object_("unit_list", word(entry + 4))
                if u:
                    who = word(u + 0x34)
                    holder = 0 if owner not in (0, M32, who) and hidden(u) else who
                    if holder:
                        break
                slot = word(entry)
        if holder > 0 and holder != owner:
            marked[holder] = 1
    a = places["nuke_victims"]
    st.write(a, marked)
    return a


def sdi_world(rng, st, places, ctx, edge):
    """An affected rival's city has an SDI small wonder. It is building 0
    in these scenario rules; the player's small-wonder table points to its
    real city, as count_wonders_with_small_flag follows it.
    """
    q = ctx["query"]
    owner = unit_queries.read32(st, q["unit"] + 0x34)
    rivals = [p for p in (1, 2, 3) if p != owner]
    who = rivals[edge % len(rivals)] if edge is not None else rng.choice(rivals)
    city = ctx["city-query"]["cities"][0]
    st.write(city + 0x28, bytes([who]))
    city_id = unit_queries.read32(st, city + 0x20)
    slots = unit_queries.read32(st, places["city_list"] + 4)
    w32(st, slots + city_id * 8 + 4, city + 0x1C)
    last = unit_queries.read32(st, places["city_list"] + 0x10)
    w32(st, places["city_list"] + 0x10, city_id if last == M32 else max(last, city_id))
    table = unit_queries.read32(st, places["players"] + who * unit_queries.PLAYER_SIZE + 0x15E8)
    w32(st, table, city_id)
    b = unit_queries.read32(st, places["scenario_buildings"])
    w32(st, b + 0xF0, (unit_queries.read32(st, b + 0xF0) & ~4) | 8)
    w32(st, b + 0xF4, 64)
    w32(st, b + 0xD4, M32)
    x, y = ctx["strike-target"]
    st.write(unit_queries.tile_of(ctx["world-map"], x, y) + 5, bytes([who]))
    w32(st, places["game"] + 0x68, unit_queries.read32(st, places["game"] + 0x68) | (1 << who))
    return who


def air_world(rng: random.Random, lay, st, places: dict[str, int], guests, ctx: dict, edge: int | None) -> int:
    """Two living aircraft of enemy players, as the interception calls give:
    not in armies, with damage below their hit points. The first two PRTO
    records are aircraft in these scenario rules; their strengths include
    zero, which the PRTO reader accepts without a lower bound. A zero in
    both of the interceptor's strengths exercises the original's early
    return (0x004a4520). No ground battle or retreat is made up here.
    """
    q = unit_queries
    m = ctx["world-map"]
    rules = q.rules(rng, lay, st, places, guests, ctx)
    levels = q.read32(st, places["scenario_experience"])
    e = edge if edge is not None else rng.randrange(4)
    aircraft = []
    positions = ((0, 0), (m["width"] - 2, m["height"] - 2))
    for i, (x, y) in enumerate(positions):
        t = rules["types"] + TYPE_SIZE * i
        w32(st, t + q.TYPE["unit_class"], 2)
        w32(st, t + q.TYPE["abilities"], q.read32(st, t + q.TYPE["abilities"]) & ~(1 << q.ARMY))
        w32(st, t + q.TYPE["capacity"], 0)
        attack = (0 if e == 0 else rng.randrange(1, 13)) if i == 0 else 0
        defence = 0 if e == 0 else rng.randrange(1, 13)
        w32(st, t + q.TYPE["attack"], attack)
        w32(st, t + q.TYPE["defence"], defence)
        unit = q.unit_object(rng, i, x, y, i + 1, rules["n"], -1, size=q.FULL_UNIT_SIZE)
        unit.pack_into("<i", q.UNIT["type"], i)
        unit.pack_into("<i", q.UNIT["race"], q.read32(st, places["players"] + q.PLAYER_SIZE * (i + 1) + 0x20))
        hp = q.read32(st, levels + q.EXPR_SIZE * unit.unpack_from("<I", q.UNIT["experience"])[0] + q.EXPR_HP) + \
            q.read32(st, t + q.TYPE["hit_point_bonus"])
        unit.pack_into("<i", q.UNIT["damage"], rng.randrange(hp))
        aircraft.append(q.place(lay, st, unit))
        q.escorters(lay, st, aircraft[-1])
    slots = b"".join(struct.pack("<iI", -1, u + q.UNIT_ITEM) for u in aircraft)
    w32(st, places["unit_list"] + q.LIST_SLOTS, q.place(lay, st, slots + q.spare_slots(2)))
    w32(st, places["unit_list"] + q.LIST_LAST, 1)
    q.list_room(st, places["unit_list"], 2)
    for p in range(q.PLAYERS):
        w32(st, places["players"] + q.PLAYER_SIZE * p + q.PLAYER_UNIT_COUNT, int(p in (1, 2)))
        w32(st, places["players"] + q.PLAYER_SIZE * p + q.PLAYER_UNIT_COUNT + 4, int(p in (1, 2)))
    # Each pool tile's chain contains the aircraft at its coordinates;
    # pool tiles may occur at several indices, as in the other test worlds.
    chains = {t: [] for t in m["pool"] + [m["dummy"]]}
    for i, (x, y) in enumerate(positions):
        chains[q.tile_of(m, x, y)].append(i)
    entries = []
    for tile, ids in chains.items():
        head = -1
        for i in reversed(ids):
            entries.append((head, i))
            head = len(entries) - 1
        w32(st, tile + q.TILE_UNIT, head)
    slots = b"".join(struct.pack("<iI", nxt, i) for nxt, i in entries)
    w32(st, places["tile_units"] + q.LIST_SLOTS, q.place(lay, st, slots + q.spare_slots(2)))
    w32(st, places["tile_units"] + q.LIST_LAST, 1)
    w32(st, places["tile_units"] + q.NO_UNIT, M32)
    q.list_room(st, places["tile_units"], 2)
    ctx["air"] = {"unit": aircraft[0], "rival": aircraft[1], "x": positions[1][0], "y": positions[1][1]}
    return aircraft[0]


def queue(rng: random.Random, st, places: dict[str, int], edge: int | None, moves: bool = False) -> int:
    """The queue's entries (the module's doc), of animations or of moves:
    none, or a few whose times rise, mostly around the stubs' timeGetTime
    (the queue's results, mostly small), the rest 0. Its first time, which
    the global's dword is."""
    base = places["mp_object"]
    time, started = (MOVE_TIME, None) if moves else (QUEUE_TIME, QUEUE_STARTED)
    e = edge if edge is not None else rng.choices(range(4), (1, 1, 1, 6))[0]
    n = [0, 1, 6, rng.randrange(1, 9)][e]
    times, t = [], rng.choice((0, 0, 3, 1000, 0x7FFFFFF0))
    for _ in range(n):
        t = (t + rng.choice((0, 1, 1, 2, 3, 10, 200))) & M32
        times.append(t if rng.random() < 0.95 else 0)
    room = n + 2
    # No more entries than those: the game's queue ends at its first time
    # of 0 (mp_object is cleared at the start, and a removal moves the
    # entries after it down).
    if zeros:
        st.write_file(base + time, zeros)
    else:
        st.write(base + time, bytes(4 * QUEUE_ENTRIES))
    # The entries' other fields, which nothing here decides by: what earlier
    # entries left.
    dwords, small = (MOVE_DWORDS, MOVE_BYTES) if moves else (QUEUE_DWORDS, QUEUE_BYTES)
    for off in dwords:
        st.write(base + off, rng.randbytes(4 * room))
    for off in small:
        st.write(base + off, rng.randbytes(room))
    if started is not None:
        st.write(base + started, bytes(rng.choice((0, 0, 1)) for _ in range(room)))
    st.write(base + time, b"".join(v.to_bytes(4, "little") for v in times) + bytes(4 * 2))
    return times[0] if times else 0
