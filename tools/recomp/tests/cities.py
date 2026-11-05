"""The overrides suite's cities (gen_overrides.py's city and city-records
kinds): a city (world.CITY) whose parts and citizens have the same vtable of
callbacks for their record methods, and the records its read reads, which
the callbacks of the parts step over by their size and copy into the
parts' blocks (the population's size, which the citizens are read by, and
the improvements' bits, which the read copies), and the citizens' read
takes the index from.

The read's course depends on the saved game's format and the record's
version, which the records are made for: their generator writes the format's
globals, the scenario's building count (the timers' before version 2) and
the capacity the citizens' list starts with, as the game has them. The edge
cases go through the versions and formats, the orders the citizens come in
(each new, reversed, into occupied slots, beyond the list's capacity, with
free slots between), and a failure at each record."""

from __future__ import annotations

import random
import struct

from . import harness, world
from . import ranges as value_ranges

M32 = 0xFFFFFFFF
# The lists of the edge cities: the slots of their citizens' list (None for
# none; 1 a citizen, 0 an empty slot, "base" an item whose object is at 0),
# its last slot, the timers (None for no storage) and the city's size.
CITY_EDGES = [
    ([1, 1, 1, 0, 0, 0, 0, 0], 2, 83, 3),
    (None, -1, None, 0),
    ([0, 0, 0, 0], -1, 0, 1),
    ([1, 0, "base", 1], 3, 1, 5),
    ([1] * 8, 7, 2, 9),
    ([1, 1], 1, 5, -1),
]
# The citizens' orders of the records (their indices) and the edge records:
# the saved game's major and minor, the record's version, the order, the
# record that fails (a FOURCC of the city's blocks, or a part's or citizen's
# callback returning 0) and the scenario's building count, which the timers
# are resized to before version 2 (fewer than a city's, and more).
ORDERS = ("each", "reversed", "occupied", "far", "free")
FAILURES = ([("block", k) for k in range(5)] + [("version",), ("count",), ("timer",), ("extra",)]
            + [("part", p) for p in ("population", "citizen", "buildings", "improvements", "founded", "ctpg")])
CITY_RECORD_EDGES = ([(0x18, 0x0A, v, "each", None, 83) for v in (4, 3, 2, 1, 0, 5, -1)]
                     + [(0x18, 0x0A, 1, "each", None, 0), (0x18, 0x0A, 0, "each", None, 1)]
                     + [(0x13, 0x0A, 4, "each", None, 83), (0x18, 3, 4, "each", None, 83),
                        (0x0E, 0, 0, "each", None, 100)]
                     + [(0x18, 0x0A, 4, o, None, 83) for o in ORDERS[1:]]
                     + [(0x18, 0x0A, 4, "each", f, 83) for f in FAILURES])
# The bytes the records are given at least: room for what the write writes.
RECORDS_ROOM = 0x1000
# The parts' records, as their callbacks step over them: their bytes.
PART_SIZES = {"population": 8, "buildings": 4 + 12 * 3, "improvements": 0x28, "founded": 0x54, "ctpg": 0x1C}
# The parts' blocks as the constructor sets them up, which the read callback
# copies a record into: the first field's offset in the part and the bytes.
PART_BLOCKS = {"population": (0x1C, 8), "buildings": (0x20, 4), "improvements": (0x1C, 0x28), "founded": (0x1C, 0x54),
               "ctpg": (0x20, 0x10)}


def w32(st, a: int, v: int):
    st.write32(a, v)


def city_object(rng: random.Random, lay, st, vtable: int, edge: int | None, record_edges: list[int | None],
                places: dict[str, int]) -> tuple[int, list[int]]:
    """A city placed in the data region, its parts' and citizens' vtable
    `vtable`, and for each of `record_edges` (CITY_RECORD_EDGES, or random)
    its records, with the globals they are read with."""
    c = world.CITY
    data = harness.Sparse(c.size)
    obj = lay.place(c.size, 0)
    # Its DataIO's FOURCC, which its constructor sets.
    fourcc = world.CITY_FOURCC
    c.set(data, "io", fourcc, world.DATAIO.offset("fourcc") // 4)
    for part in world.CITY_PARTS:
        c.set(data, part, vtable)
        first, n = PART_BLOCKS[part]
        for f, v in (("size", n), ("block_begin", obj + c.offset(part) + first),
                     ("block_end", obj + c.offset(part) + first + n - 4)):
            c.set(data, part, v, world.DATAIO.offset(f) // 4)
    # The founding date as a city's has it (game.h's Date): its text empty,
    # as the set-up leaves it, a time unit, the month, the week and the year.
    at = c.offset("founded")
    data[at + 0x1C:at + 0x5C] = bytes(0x40)
    data.pack_into("<iiiii", at + 0x5C, rng.randrange(3), rng.randrange(12), rng.randrange(52),
                   rng.randrange(-4000, 2051), 0)
    if edge is not None:
        slots, last, timers, size = CITY_EDGES[edge]
    else:
        n = rng.randrange(13)
        slots = None if rng.random() < 0.15 else [rng.choice((1, 1, 0, "base")) for _ in range(n)]
        last = rng.randrange(-1, len(slots)) if slots is not None else rng.choice((-1, 2))
        timers = None if rng.random() < 0.15 else rng.choice((0, 1, 83, rng.randrange(100)))
        size = rng.choice((-1, 0, 1, 2, rng.randrange(10)))
    capacity = len(slots) if slots is not None else rng.randrange(9)
    if slots is not None:
        table = bytearray()
        for item in slots:
            citizen = 0
            if item == 1:
                citizen = lay.place(0x20, 0)
                w32(st, citizen, vtable)
            table += struct.pack("<iI", -1 if rng.random() < 0.7 else rng.randrange(-1, 8),
                                 citizen + 0x1C if item == 1 else 0x1C if item == "base" else 0)
        at = lay.place(max(len(table), 4), 0)
        if table:
            st.write(at, bytes(table))
    else:
        at = 0
    base = world.CITY.offset("citizens")
    for f, v in (("slots", at), ("free_head", -1), ("free_count", 0), ("last", last), ("capacity", capacity)):
        data.pack_into("<I", base + world.ID_LIST.offset(f), v & M32)
    if timers is None:
        # No storage: a vector's three pointers are null together.
        for f in ("timers", "timers_last", "timers_end"):
            c.set(data, f, 0)
    else:
        first = lay.place(4 * timers + 0x10, 0)
        c.set(data, "timers", first)
        c.set(data, "timers_last", first + 4 * timers)
        c.set(data, "timers_end", first + 4 * timers + 4 * rng.randrange(4))
    # The size before the read, which the read's POPD replaces.
    c.set(data, "population_size",
          size if rng.random() < 0.2 else rng.choice((-1, 0, 1, size + 1, rng.randrange(10))))
    # None (-1), 0 as the founding and the capture set, or an id of the map's
    # animations.
    c.set(data, "animation_id", rng.choice((-1, 0, 0, 1, 2, rng.randrange(1 << 20))))
    st.write(obj, data)
    if timers is None:
        value_ranges.reached(st, obj + c.offset("timers"), "a city's timers before any storage: the construction "
                             "empties the vector (civ3/game/city.cpp) and it grows to the scenario's BLDG count, "
                             "which the reader takes from the file, 0 among them")
    records = []
    for e in record_edges:
        out = city_records(rng, e, size, timers or 0, places, st)
        # With room after them for what the write writes.
        records.append(lay.place(max(len(out) + 0x10, RECORDS_ROOM), rng.randrange(4)))
        st.write(records[-1], bytes(out))
    return obj, records


def city_records(rng: random.Random, edge: int | None, size: int, timers: int, places: dict[str, int],
                 st) -> bytearray:
    """The records the read of a city of `size` citizens and `timers` timers
    reads, for one of CITY_RECORD_EDGES or at random; writes the globals the
    read is made for."""
    if edge is not None:
        major, minor, version, order, fail, buildings = CITY_RECORD_EDGES[edge]
        count, capacity = timers, 8
    else:
        major = 0x18 if rng.random() < 0.7 else rng.choice((0x0E, 0x13, 0x14, 0x17))
        minor = 0x0A if rng.random() < 0.7 else rng.randrange(0x0B)
        version = 4 if rng.random() < 0.6 else rng.choice((0, 1, 2, 3, 5, -1))
        order = rng.choice(ORDERS)
        fail = rng.choice(FAILURES) if rng.random() < 0.2 else None
        # As many timers as the city's vector holds, which the save wrote
        # (the read writes its count's into the vector as it is).
        count = timers
        capacity = 8 if rng.random() < 0.7 else rng.randrange(1, 11)
        buildings = rng.choice((0, 1, 83, rng.randrange(100)))
    w32(st, places["save_major"], major)
    w32(st, places["save_minor"], minor)
    w32(st, places["citizen_list_capacity"], capacity)
    w32(st, places["scenario_building_count"], buildings)
    out = bytearray()

    def record(fourcc: int, n: int, body: bytes | None = None, failed=None):
        if failed is not None and fail == failed:
            fourcc ^= 1
        out.extend(struct.pack("<II", fourcc & M32, n & M32))
        out.extend(body if body is not None else rng.randbytes(max(n, 0)))

    def part(name: str, n: int, body: bytes | None = None):
        # A callback steps over a record by its size, and fails on -8.
        failed = fail == ("part", name)
        record(rng.getrandbits(32), -8 if failed else n, b"" if failed else body)

    for k, n in enumerate(world.CITY_HEAD_BLOCKS):
        if edge is None and rng.random() < 0.05:
            n += rng.choice((-1, 1, 4))
        record(world.CITY_FOURCC, n, failed=("block", k))
    part("population", PART_SIZES["population"], rng.randbytes(4) + struct.pack("<i", size))
    indices = {"each": lambda i: i, "reversed": lambda i: size - 1 - i, "occupied": lambda i: i // 2,
               "far": lambda i: 3 * i + 7, "free": lambda i: [5, 2, 9, 0, 3, 12, 1, 7, 4][i % 9]}[order]
    for i in range(max(size, 0)):
        body = bytearray(rng.randbytes(world.CITY_CITIZEN_RECORD))
        struct.pack_into("<i", body, world.CITY_CITIZEN_INDEX, indices(i))
        n = -8 if fail == ("part", "citizen") and i == size - 1 else world.CITY_CITIZEN_RECORD
        record(rng.getrandbits(32), n, bytes(body) if n > 0 else b"")
    for name in ("buildings", "improvements"):
        part(name, PART_SIZES[name])
    if minor >= 4:
        part("founded", PART_SIZES["founded"])
    saved = 0
    if major >= 0x14:
        record(world.CITY_FOURCC, 8, rng.randbytes(4) + struct.pack("<i", version), failed=("version",))
        saved = version
    if saved >= 2:
        record(world.CITY_FOURCC, 4, struct.pack("<i", count), failed=("count",))
        for k in range(count):
            record(world.CITY_FOURCC ^ (1 if fail == ("timer",) and k == count - 1 else 0), 4)
    if saved >= 3:
        part("ctpg", PART_SIZES["ctpg"])
    if saved >= 4:
        record(world.CITY_FOURCC, 4, failed=("extra",))
    return out
