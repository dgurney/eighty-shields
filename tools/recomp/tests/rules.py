"""The scenario's rules for the overrides suite (gen_overrides.py): unit
types, terrains and resources (civ3/game/biq/, docs/re/bic.md, "PRTO, TERR
and GOOD"), their records as a BIQ file has them, which a stream of the
stdio world reads (files.py), and the scenario's fields that the sections'
readers and resizes use. gen_overrides registers the kinds among its
combined ones, whose edge cases combine:

- unit-type: a unit type of random bytes whose three lists' vectors
  (world.INT_LIST) are null or hold a few ints in the data region, by
  LIST_EDGES each;
- int-list: one such list on its own;
- terrain: a terrain whose resource bits are its own block of the bytes
  its count needs, or null for no resources (TERRAIN_EDGES);
- unit-type-stream, terrain-stream, resource-stream: a stream on a file
  that holds a record, its length and its fields, with what follows it:
  each record of every length up to its fields' and beyond, cut at each
  field and within each, with lists of several counts and resource bits of
  several counts, and of a file that ends early;
- int-list-stream: a stream on a list's bytes, its field, its count and
  its ints, of several counts; biq-unread, an argument after it, the bytes
  of the record left (a dword it points to), each around the list's;
- unit-types-stream, terrains-stream: a stream on a section: its tag, a
  count and the records (of 12, 13, 14 and other counts of terrains,
  records cut short among them; a PRTO file with fewer than its count);
- rules-scenario: the scenario's fields (world.SCENARIO_FIELDS), placed
  where the scenario would have them, of each version that the readers
  tell apart (and those around them), with arrays of unit types and
  terrains to free or none;
- record-count, resource-count: counts for the resizes and the terrains'
  bits (NUMERIC).

A stream is one of its own on a file of the stdio world's file system that
it rewrites (files.read_stream)."""

from __future__ import annotations

import random
import struct

from . import files as F
from . import ranges, real_biq
from . import world
from .harness import DATA, DATA_SIZE, FIXED_SLOTS_END, Sparse

M32 = 0xFFFFFFFF

# The counts the resizes take: none, a few, the terrains' and resources'
# (a file's counts, which no editor writes negative).
RECORD_COUNT_EDGES = [0, 1, 2, 3, 14, 26]
# The terrains' counts of resources: none, around a byte's bits and the
# scenario's 26.
RESOURCE_COUNT_EDGES = [0, 1, 7, 8, 9, 26]
NUMERIC = {"record-count": RECORD_COUNT_EDGES, "resource-count": RESOURCE_COUNT_EDGES}


def numeric(rng: random.Random, base: str) -> int:
    if rng.random() < 0.2:
        return rng.choice(NUMERIC[base])
    return rng.randrange(0, 20 if base == "record-count" else 80)


# A list's vector: (capacity, size) in ints, or None for no block.
LIST_EDGES = [None, (0, 0), (2, 2), (3, 1), (5, 5), (8, 3)]
# Unit types' lists: the three lists' states.
UNIT_EDGES = [(None, None, None), ((0, 0), None, (3, 1)), ((2, 2), (5, 5), (8, 3)), ((8, 3), (0, 0), (2, 2))]
# Terrains: the count of resources and unknown_80 (0 after reading a
# record without it). Readers allocate their bits; set_resource_count's
# callers pass allocate = 1, so none leaves borrowed bits.
TERRAIN_EDGES = [(0, 3), (26, 3), (9, 3), (1, 3), (64, 3), (2, 3), (26, 0)]
# The versions the readers tell apart, (major, minor), and those next to
# them: the readers compare major + minor * 0.01f with 12.03, 12.0 and
# 12.02 (TERR), 3.09, 3.13, 11.10 and 11.12 (TERR), and 10.0, 2.11, 11.0,
# 11.01, 11.03 and 11.05 (PRTO).
VERSION_EDGES = [(12, 8), (12, 3), (12, 2), (12, 1), (12, 0), (11, 12), (11, 11), (11, 10), (11, 5), (11, 4),
                 (11, 3), (11, 2), (11, 1), (11, 0), (10, 0), (9, 99), (3, 13), (3, 12), (3, 9), (3, 8), (2, 11),
                 (2, 10), (2, 0)]
# The scenario's old arrays: the unit types' and terrains' records.
SCENARIO_EDGES = [(v, old) for v in VERSION_EDGES for old in (0, 2)]
# The sections: their counts of records, and whether the file ends before
# them.
# No negative count of unit types: the reader allocates for it unchecked
# (README.md, "Reachable states").
UNIT_SECTION_EDGES = [(1, False), (0, False), (2, False), (3, False), (3, True)]
TERRAIN_SECTION_EDGES = [(14, False), (12, False), (13, False), (0, False), (1, False), (M32, False), (2, False)]


def place(lay, st, data: bytes | Sparse, align: int = 0) -> int:
    a = lay.place(max(len(data), 4), align)
    st.write(a, data)
    return a


def name(rng: random.Random, n: int) -> bytes:
    """A name field of n bytes: a name and NULs, or now and then n bytes of
    text without a NUL."""
    if rng.random() < 0.1:
        return bytes(rng.choice(b"abcdefXYZ_ ") for _ in range(n))
    s = bytes(rng.choice(b"abcdefXYZ_ ") for _ in range(rng.randrange(n)))
    return s + bytes(n - len(s))


def i32(v: int) -> bytes:
    return (v & M32).to_bytes(4, "little")


def small(rng: random.Random) -> int:
    r = rng.random()
    return rng.choice((0, 1, 2, 3, 10, 100, M32)) if r < 0.6 else rng.randrange(-5, 50) if r < 0.9 else \
        rng.getrandbits(32)


def bits(rng: random.Random) -> int:
    r = rng.random()
    return rng.getrandbits(32) & rng.getrandbits(32) if r < 0.7 else rng.choice((0, M32, 1 << rng.randrange(32)))


def int_list_fields(rng: random.Random, count: int) -> list[bytes]:
    return [i32(1 if rng.random() < 0.8 else small(rng)), i32(count)] + [i32(small(rng)) for _ in range(count)]


def unit_type_fields(rng: random.Random, lists: tuple[int, int, int]) -> list[bytes]:
    """A unit type's fields in the file, one bytes object each (a list's
    first field, count and each int apart)."""
    f = [i32(rng.choice((0, 1))), name(rng, 32), name(rng, 32)]
    f += [i32(small(rng)) for _ in range(13)]
    f += [b"".join(i32(small(rng)) for _ in range(3))]
    f += [i32(bits(rng)) for _ in range(5)] + [i32(small(rng)) for _ in range(3)]
    f += [b"".join(i32(bits(rng)) for _ in range(5)), i32(small(rng)), bytes(rng.choice((0, 0, 1)) for _ in range(14))]
    cost_format = 7 if rng.random() < 0.6 else rng.choice((0, 6, 8, M32, small(rng)))
    f += [i32(rng.choice((0, 1))), i32(cost_format), i32(small(rng))]
    f += int_list_fields(rng, lists[0]) + [i32(small(rng))] + int_list_fields(rng, lists[1]) + \
        int_list_fields(rng, lists[2])
    strength = rng.choice((0.0, 1.0, 0.5, 2.0)) if rng.random() < 0.9 else struct.unpack("<f", rng.randbytes(4))[0]
    f += [bytes([rng.choice((0, 1))]), struct.pack("<f", strength), i32(bits(rng)), i32(small(rng))]
    return f


def terrain_fields(rng: random.Random, count: int) -> list[bytes]:
    n = (count + 7 >> 3) if count < 0x80000000 else max(0, (count - (1 << 32) + 7) >> 3)
    f = [i32(count), rng.randbytes(n), name(rng, 32), name(rng, 32)]
    f += [i32(small(rng)) for _ in range(5)] + [b"".join(i32(small(rng)) for _ in range(3))]
    f += [i32(small(rng)) for _ in range(2)] + [bytes([rng.choice((0, 1))]) for _ in range(8)]
    f += [i32(3 if rng.random() < 0.8 else small(rng)), bytes([rng.choice((0, 1))])]
    f += [i32(small(rng)) for _ in range(8)] + [name(rng, 32), name(rng, 32), i32(small(rng)), i32(bits(rng)),
                                                  i32(rng.choice((50, 0, small(rng))))]
    return f


def resource_fields(rng: random.Random) -> list[bytes]:
    f = [name(rng, 24), name(rng, 32)] + [i32(small(rng)) for _ in range(5)]
    return f + [b"".join(i32(small(rng)) for _ in range(3))]


def cuts(fields: list[bytes]) -> list[int]:
    """The lengths of a record cut at each field and within each."""
    out, total = [], 0
    for f in fields:
        out.append(total)
        if len(f) > 1:
            out.append(total + rng_free_middle(len(f)))
        total += len(f)
    return out + [total, total + 1, total + 9]


def rng_free_middle(n: int) -> int:
    # A cut within a field, the same for every state.
    return max(1, n // 2)


def record(rng: random.Random, fields: list[bytes], length: int | None) -> bytes:
    """A record's bytes: its length (all its fields' if None), its fields,
    and bytes after them."""
    body = b"".join(fields)
    return i32(len(body) if length is None else length) + body


# The edge records of each stream: the lists' or resources' counts and
# the record's length (None: its fields').
UNIT_LISTS = [(0, 0, 0), (2, 0, 1), (0, 3, 0)]
# A unit type's fields to the end of the group that holds its old orders
# and air missions (unit_type_fields: to hit_point_bonus).
OLD_ACTIONS_END = 25
TERRAIN_COUNTS = [26, 0, 9, 1, (-1) & M32]


def unit_record_edges() -> list[tuple]:
    rng = random.Random(0)
    return [(lists, cut) for lists in UNIT_LISTS for cut in cuts(unit_type_fields(rng, lists))]


def terrain_record_edges() -> list[tuple]:
    rng = random.Random(0)
    return [(count, cut) for count in TERRAIN_COUNTS for cut in cuts(terrain_fields(rng, count))]


def resource_record_edges() -> list[tuple]:
    return [(None, cut) for cut in cuts(resource_fields(random.Random(0)))]


UNIT_RECORD_EDGES = unit_record_edges()
TERRAIN_RECORD_EDGES = terrain_record_edges()
RESOURCE_RECORD_EDGES = resource_record_edges()
# A list's count of ints, then the bytes left of the record (biq-unread):
# none, less than its field, its field, less than the count, the count, as
# far as each int, all, and more.
INT_LIST_COUNTS = [0, 1, 2, 3, 5, 9]
UNREAD_EDGES = 9

KINDS = {"unit-type": len(UNIT_EDGES), "int-list": len(LIST_EDGES), "terrain": len(TERRAIN_EDGES),
         "unit-type-stream": len(UNIT_RECORD_EDGES) + 2, "terrain-stream": len(TERRAIN_RECORD_EDGES) + 2,
         "resource-stream": len(RESOURCE_RECORD_EDGES) + 2, "int-list-stream": len(INT_LIST_COUNTS),
         "biq-unread": UNREAD_EDGES, "unit-types-stream": len(UNIT_SECTION_EDGES),
         "terrains-stream": len(TERRAIN_SECTION_EDGES), "rules-scenario": len(SCENARIO_EDGES)}
STREAM_KINDS = {"unit-type-stream", "terrain-stream", "resource-stream", "int-list-stream", "unit-types-stream",
                "terrains-stream"}


def vector(rng: random.Random, lay, st, state, room: int = 0) -> tuple[int, int, int]:
    """A vector's first, last and end: null, or a block of `capacity` ints
    holding `size` (with ints past it, to `room`, for a count past it)."""
    if state is None:
        return 0, 0, 0
    capacity, size = state
    # Each a PRTO record's index, as the lists hold unit types.
    block = place(lay, st, b"".join(i32(rng.randrange(32)) for _ in range(max(capacity, room, 1))))
    return block, block + 4 * size, block + 4 * capacity


def random_list_state(rng: random.Random):
    if rng.random() < 0.4:
        return None
    capacity = rng.randrange(8)
    return capacity, rng.randrange(capacity + 1)


def list_bytes(rng: random.Random, lay, st, state, data: Sparse | None = None, at: int = 0,
               unknown_0: int = 0) -> Sparse:
    """A list as its reader leaves it (at `at` of `data`, or on its own):
    the count its vector's size (none for no block), or now and then
    another of a block's (README.md, "Reachable states": the record's write
    goes by the count, and reads past a vector that holds fewer)."""
    size = state[1] if state else 0
    count = size if state is None or rng.random() < 0.85 else rng.choice((0, 1, 3, size + 1, size + 2))
    # The ints past the vector's that a count past its size reads are what
    # the heap holds after it: any.
    first, last, end = vector(rng, lay, st, state, count)
    data = Sparse(world.INT_LIST.size) if data is None else data
    s = world.INT_LIST
    s.set(data, "unknown_0", unknown_0, at=at)
    s.set(data, "first", first, at=at)
    s.set(data, "last", last, at=at)
    s.set(data, "end", end, at=at)
    s.set(data, "count", count, at=at)
    return data


def unit_type(rng: random.Random, lay, st, edge: int | None) -> Sparse:
    """A unit type as its reader leaves it: a real scenario's PRTO record
    (real_biq.unit_type) where the install has one, with lists of the edge
    case's or any shape."""
    lists = UNIT_EDGES[edge] if edge is not None else tuple(random_list_state(rng) for _ in range(3))
    data = Sparse(world.UNIT_TYPE.size)
    real = None
    recs = real_biq.file_records("PRTO")
    for _ in range(8 if recs else 0):
        real = real_biq.unit_type(rng.choice(recs))
        if real:
            break
    if real:
        data[:world.UNIT_TYPE.size] = real[0]
    for i, (at, state) in enumerate(zip(world.UNIT_TYPE_LISTS, lists)):
        list_bytes(rng, lay, st, state, data, at, real[1][i] if real else 0)
    return data


def terrain(rng: random.Random, lay, st, edge: int | None) -> Sparse:
    count, unknown = TERRAIN_EDGES[edge] if edge is not None else (rng.choice(RESOURCE_COUNT_EDGES[:7]), 3)
    t = world.TERRAIN
    data = Sparse(t.size)
    # A real scenario's record as its reader leaves it (real_biq), which
    # the writer writes whole; in the random states with its own resources'
    # bits.
    real = None
    recs = real_biq.file_records("TERR")
    for _ in range(8 if recs else 0):
        real = real_biq.terrain(rng.choice(recs))
        if real:
            break
    if real:
        data[:t.size] = bytes(real[0])
        if edge is None:
            n = t.get(data, "resource_count")
            t.set(data, "resource_bits", place(lay, st, real[1]) if n else 0)
            t.set(data, "resource_bits_borrowed", 0)
            t.set(data, "unread", 0)
            return data
    t.set(data, "resource_count", count)
    n = (count + 7 >> 3) if count < 0x80000000 else 0
    t.set(data, "resource_bits", place(lay, st, rng.randbytes(n)) if count else 0)
    t.set(data, "resource_bits_borrowed", 0)
    # Its flags, which a record of an old format keeps but for the bits the
    # reader sets: those of a reading before, of the defined bits
    # (biq::Terrain::Flags).
    t.set(data, "flags", rng.choice((0, 0, 1, 2, 3, 4, 0xC)))
    # And its bytes of whether cities, colonies and units may be on it
    # (biq/terrain.h, 0x78 to 0x7b), which a record of an old format that
    # ends before them keeps: as a reading leaves them, 0 or 1.
    for name in ("allow_cities", "allow_colonies", "impassable", "impassable_by_wheeled"):
        t.set(data, name, rng.choice((0, 0, 1)))
    t.set(data, "unknown_80", unknown)
    if not unknown:
        # terrain_read (0x005e9300) defaults this missing field to zero,
        # recomputes the low flags and defaults disease_strength; the
        # landmark fields keep what an earlier read left in the object.
        t.set(data, "flags", (t.get(data, "flags") & ~0xF) | t.get(data, "impassable") |
              t.get(data, "impassable_by_wheeled") << 1)
        t.set(data, "disease_strength", 50)
    return data


def record_stream_data(rng: random.Random, base: str, edge: int | None) -> bytes:
    """A record of unit-type-stream, terrain-stream or resource-stream: in
    the edge states each of the edge records, then one whose file ends
    early and one whose length is 0, and otherwise mostly a whole one."""
    edges = {"unit-type-stream": UNIT_RECORD_EDGES, "terrain-stream": TERRAIN_RECORD_EDGES,
             "resource-stream": RESOURCE_RECORD_EDGES}[base]
    if edge is not None and edge < len(edges):
        shape, length = edges[edge]
        early = False
    else:
        shape = rng.choice([s for s, _ in edges]) if base != "unit-type-stream" else \
            tuple(rng.choice((0, 0, 0, 1, 2, 4)) for _ in range(3))
        r = rng.random()
        length = None if r < 0.6 else rng.choice([c for _, c in edges]) if r < 0.9 else rng.getrandbits(8)
        early = edge == len(edges) if edge is not None else rng.random() < 0.05
        if edge == len(edges) + 1:
            length = 0
    if base == "unit-type-stream":
        fields = unit_type_fields(rng, shape)
    elif base == "terrain-stream":
        fields = terrain_fields(rng, shape)
    else:
        fields = resource_fields(rng)
    data = record(rng, fields, length)
    # A file that ends early ends there: what follows a record cut short in
    # the file is no field of it (a list's count of random bytes, which
    # the reader allocates for unchecked).
    if early:
        data = data[:rng.randrange(len(data) + 1)]
        # Not inside a terrain's count of resources: a read of part of it
        # keeps the bytes of the count before it above those it read, a
        # count that no file has, which the reader allocates bits for.
        if base == "terrain-stream" and 4 < len(data) < 8:
            data = data[:4]
    # Bytes after the record, but not after a file that ends inside it,
    # whose reads past it would take its count from them.
    tail = rng.randbytes(rng.choice((0, 8, 64)))
    return data if early else data + tail


def section_data(rng: random.Random, base: str, edge: int | None, old_actions: bool = False) -> bytes:
    """A section: its tag, its count and the records, each mostly whole, the
    others of a shorter or longer length, each ending where its length says,
    so that the next one starts there. With `old_actions` (a scenario before
    10.0, whose reader translates the old orders and air missions), a unit
    type's record is never cut before its old fields' group ends: the files
    of those versions have them, and are shorter at their last fields."""
    edges = UNIT_SECTION_EDGES if base == "unit-types-stream" else TERRAIN_SECTION_EDGES
    count, short = edges[edge] if edge is not None else (rng.choice([c for c, _ in edges]), rng.random() < 0.05)
    # Not a TERR section with fewer records than its count: the record after
    # its last would read its length and count of resources from the bytes
    # after the file's or the allocator's, and allocate as many bits. Nor a
    # PRTO section of a version before 10.0 with fewer: the translation of
    # the old actions would make the missing record's actions of the
    # allocator's bytes (#268).
    short = short and base == "unit-types-stream" and not old_actions
    n = count if count < 0x80000000 else 0
    tag = b"PRTO" if base == "unit-types-stream" else b"TERR"
    out = tag + i32(count)
    for k in range(n - 1 if short else n):
        if base == "unit-types-stream":
            fields = unit_type_fields(rng, tuple(rng.choice((0, 0, 0, 1, 3)) for _ in range(3)))
        else:
            fields = terrain_fields(rng, 26 if rng.random() < 0.8 else rng.choice(TERRAIN_COUNTS))
        length = None
        if rng.random() < 0.15:
            # A terrain's count of resources whole: a new record's count is
            # what the allocator left (no constructor sets it), for which a
            # record without one allocates its bits, and old files' records
            # are shorter at their last fields.
            least = len(b"".join(fields[:OLD_ACTIONS_END])) if old_actions and base == "unit-types-stream" else 0
            length = rng.choice([c for c in cuts(fields) if (base == "unit-types-stream" or c >= 4) and c >= least])
        rec = record(rng, fields, length)
        out += rec if length is None else (rec + rng.randbytes(9))[:4 + length]
    return out + rng.randbytes(16)


def old_array(rng: random.Random, lay, st, n: int, size: int, make) -> int:
    """An array of n records with its count before it, or null for none."""
    if not n:
        return 0
    a = lay.place(4 + n * size, 0)
    st.write(a, i32(n))
    for k in range(n):
        st.write(a + 4 + k * size, make())
    return a + 4


def scenario(rng: random.Random, lay, st, edge: int | None, ctx: dict | None = None) -> int:
    """The scenario's fields where the scenario would have them: an address
    whose fields (world.SCENARIO_FIELDS) are all free in the data region, so
    that the code reads and writes them there; the rest of the scenario is
    other placements, which the code does not touch."""
    (major, minor), old = SCENARIO_EDGES[edge] if edge is not None else \
        ((rng.choice(VERSION_EDGES) if rng.random() < 0.8 else (rng.randrange(2, 13), rng.randrange(20))),
         rng.choice((0, 1, 2)))
    last = max(o + n for o, n in world.SCENARIO_FIELDS.values())
    for _ in range(4000):
        base = DATA + rng.randrange(FIXED_SLOTS_END, DATA_SIZE - 0x100 - last) & ~3
        if lay.free(base, base + 4) and \
                all(lay.free(base + o, base + o + n) for o, n in world.SCENARIO_FIELDS.values()):
            break
    else:
        raise RuntimeError("no room in the data region for the scenario's fields")
    # Its start too, so that no other object is where it starts (which the
    # range check would take for its first fields).
    lay.used.append((base, base + 4))
    for o, n in world.SCENARIO_FIELDS.values():
        lay.used.append((base + o, base + o + n))
        # The scenario is those fields alone (ranges.check's parts).
        st.parts.append((base + o, base + o + n))
    f = world.SCENARIO_FIELDS
    path = b"C:\\Civ3\\Conquests\\Scenarios\\x.biq"[:rng.randrange(1, 40)]
    st.write(base + f["load_path"][0], path + b"\0")
    st.write(base + f["version_major"][0], i32(major))
    st.write(base + f["version_minor"][0], i32(minor))
    if ctx is not None:
        ctx["rules-old-actions"] = major + minor * 0.01 < 10.0
    # The counts of the old arrays as their reading left them (the base
    # unit types among the unit types), and the old format by the version
    # (scenario.h: before 12.03).
    st.write(base + f["unit_type_count"][0], i32(old))
    st.write(base + f["base_unit_type_count"][0], i32(rng.randrange(old + 1)))
    st.write(base + f["terrain_count"][0], i32(old))
    st.write(base + f["old_format"][0], i32(int(major + minor * 0.01 < 12.03)))
    # GOOD's count, which its reader read before (the terrains' readers
    # allocate a bit for each resource): a scenario's.
    st.write(base + f["resource_count"][0], i32(rng.choice((0, 1, 7, 8, 9, 26)) if rng.random() < 0.3 else
                                                rng.randrange(27)))
    units = old_array(rng, lay, st, old, world.UNIT_TYPE.size, lambda: unit_type(rng, lay, st, None))
    terrains = old_array(rng, lay, st, old, world.TERRAIN.size, lambda: terrain(rng, lay, st, None))
    st.write(base + f["unit_types"][0], i32(units))
    st.write(base + f["terrains"][0], i32(terrains))
    st.write(base + f["resources"][0], i32(rng.choice((0, DATA + rng.randrange(DATA_SIZE)))))
    return base


def value(rng: random.Random, lay, st, w: F.World | None, base: str, edge: int | None, ctx: dict) -> int:
    """A value of one of KINDS, with the edge'th case in edge states."""
    if base == "unit-type":
        data = unit_type(rng, lay, st, edge)
        at = place(lay, st, data)
        for offset in world.UNIT_TYPE_LISTS:
            pointer = offset + world.INT_LIST.offset("first")
            if data.unpack_from("<I", pointer)[0]:
                ranges.reached(st, at + pointer,
                               "unit_type_read reads each PRTO list with int_list_read, which allocates its items")
        return at
    if base == "int-list":
        return place(lay, st, list_bytes(rng, lay, st, LIST_EDGES[edge] if edge is not None else
                                         random_list_state(rng)))
    if base == "terrain":
        # Its resources' bits are allocated unchecked: the game would crash
        # where the allocation failed.
        ctx["allocations-hold"] = True
        data = terrain(rng, lay, st, edge)
        at = place(lay, st, data)
        if world.TERRAIN.get(data, "unknown_80") == 0:
            ranges.reached(st, at + world.TERRAIN.offset("unknown_80"),
                           "terrain_read defaults unknown_80 to 0 when the record ends before it")
        return at
    if base == "rules-scenario":
        return scenario(rng, lay, st, edge, ctx)
    if base == "int-list-stream":
        # Its reader allocates the list unchecked.
        ctx["allocations-hold"] = True
        count = INT_LIST_COUNTS[edge] if edge is not None else rng.choice(INT_LIST_COUNTS + [small(rng) % 16])
        data = b"".join(int_list_fields(rng, count))
        ctx["int-list"] = (count, len(data))
        return F.read_stream(rng, lay, st, w, data + rng.randbytes(rng.choice((0, 8))))
    if base == "biq-unread":
        count, total = ctx.get("int-list", (rng.randrange(4), 0))
        e = edge if edge is not None else rng.randrange(UNREAD_EDGES + 2)
        v = [0, 3, 4, 7, 8, 8 + 4 * (count // 2) + 2, total - 1, total, total + 4][e] if e < UNREAD_EDGES else \
            rng.getrandbits(32) if e == UNREAD_EDGES else rng.randrange(total + 8)
        return place(lay, st, i32(max(v, 0)))
    # The streams' readers allocate their records' lists and arrays
    # unchecked.
    ctx["allocations-hold"] = True
    if base in ("unit-types-stream", "terrains-stream"):
        return F.read_stream(rng, lay, st, w, section_data(rng, base, edge, ctx.get("rules-old-actions", False)))
    return F.read_stream(rng, lay, st, w, record_stream_data(rng, base, edge))
