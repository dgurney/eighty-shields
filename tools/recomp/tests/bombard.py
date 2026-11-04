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
  another. bombard-unit-or-null is now and then none;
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

The kinds but the first need it first among the arguments (ecx, or x)."""

from __future__ import annotations

import os
import random
import struct

from . import city_queries, unit_queries

M32 = 0xFFFFFFFF

# The unit types' fields that bombardment reads.
TYPE_SIZE, BOMBARD, RATE, ABILITIES = 0x138, 0x48, 0x6C, 0x88
# Lethal land and sea bombardment, without which a defender keeps a hit point.
LETHAL = (0x1B, 0x1C)
UNIT_X, UNIT_DAMAGE, UNIT_BOMBARD_TARGET = 0x24, 0x4C, 0x1E0
NEIGHBOUR = -500 & M32
KINDS = {"bombard-unit": 4, "bombard-unit-or-null": 4, "bombard-city": 3, "bombard-defender": 3, "bombard-x": 5,
         "bombard-y": 1, "bombard-direction": 4, "bombard-rate": 5, "mp-queue": 4, "mp-move-queue": 4}
FIRST = ("bombard-unit", "bombard-unit-or-null")
GUESTS = {"bombard-unit": city_queries.GUESTS["city-world-units"],
          "bombard-unit-or-null": city_queries.GUESTS["city-world-units"]}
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
               null: bool) -> int:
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
    w32(st, own + BOMBARD, [0 if null else 1, 1, 255, rng.randrange(1, 9)][e])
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
                         (-1, -1), (q["x"] + 3, q["y"] - 1)])
    st.write(q["unit"] + UNIT_BOMBARD_TARGET, struct.pack("<ii", *target))
    if null and (edge == 0 if edge is not None else rng.random() < 0.1):
        return 0
    return q["unit"]


def value(rng: random.Random, lay, st, base: str, edge: int | None, ctx: dict, places: dict[str, int],
          guests) -> int:
    """A value of one of KINDS, with the edge'th case in edge states."""
    if base in ("bombard-unit", "bombard-unit-or-null"):
        return make_world(rng, lay, st, places, guests, ctx, edge, base == "bombard-unit-or-null")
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
