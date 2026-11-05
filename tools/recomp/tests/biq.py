"""The overrides suite's states for the scenario's records of group 2
(civ3/game/biq/, docs/re/bic.md, "BLDG, TECH, GOVT, RACE and CTZN"):
their records in a file, as a stream of the stdio world reads them, the
scenario's arrays of them, and records in memory with lists of their own.
gen_overrides.py's docstring lists the kinds:

- biq-count: an array's or list's count;
- biq-tech: a constructed TECH record, including the heap bytes its init
  leaves intact and a short read can retain;
- biq-length: the count of a record's own array, for the setters that
  allocate it, as their readers pass them a count of a file the editor
  wrote: none to a few, mostly, and up to 0x100 (README.md, "Reachable
  states": the setters allocate for any count unchecked and fill as many
  elements, which a negative count, or one whose size overflows, writes
  past, as the original does);
- biq-government: a real scenario's record as its reader leaves it, with
  its relations;
- biq-civilization: a record whose lists are
  null, the record's own or borrowed, with their counts; the source of an
  assignment (biq-civilization-source) also has a vtable of callbacks for
  its getters, those of texts returning the record itself;
- biq-flavors: FLAV's object, its vector of flavours null or a block of
  them, as many as its count or fewer or more (FLAVOR_EDGES), each
  flavour's relations null or a block of ints as many as its count or more;
- biq-scenario:<tag>: the scenario's fields that the section's resize and
  reader use, the rest of it unmapped, with the section's array (null, or
  one or two records, a government's with a callback for its deleting
  destructor) and the scenario's version around the bounds the buildings'
  reader compares it with;
- biq-stream:<tag> and biq-stream:<tag>-section: a stream that reads a file
  of one record of the section, or of the section (its tag, count and
  records), each record whole, cut short at and inside a field, longer than
  its fields, or past the end of the file, of each format, with lists that
  fit or not.
"""

from __future__ import annotations

import random

from . import files, ranges, real_biq, world
from .harness import DATA, DATA_SIZE, FIXED_SLOTS_END, Sparse

M32 = 0xFFFFFFFF
TAGS = ("BLDG", "TECH", "CTZN", "GOVT", "RACE")
# The scenario's count and array of each section, and the window of its
# fields that the code uses: the counts, the defaults and the version.
COUNT = {"BLDG": 0x878, "CTZN": 0x880, "GOVT": 0x8A0, "RACE": 0x8AC, "TECH": 0x8B4}
ARRAY = {"BLDG": 0xBA4, "CTZN": 0xBA8, "GOVT": 0x3CD0, "RACE": 0x3CC8, "TECH": 0x3E18}
WINDOW = (0x848, 0x8E0)
VERSION_MAJOR, VERSION_MINOR = 0x8D8, 0x8DC
# Versions (major, minor) around 2.08 and 11.18, the game's 12.8 and 4.00:
# files the loader takes, whose major is 2 to 12 (bic.md, VER#).
VERSIONS = [(12, 8), (2, 7), (2, 8), (2, 9), (11, 17), (11, 18), (11, 19), (4, 0), (2, 0), (12, 0)]

COUNT_EDGES = [0, 1, 2, 3, 5, 8, M32, 0x80000000, 0xFFFFFFF0]
RECORD_EDGES = 3
# The governments' vtable (bic.md, GOVT), and edge states of as many records.
GOVERNMENT_VTABLE = 0x00665454
GOVERNMENT_EDGES = 8
LENGTH_EDGES = [0, 1, 2, 3, 5, 8, 0x20, 0x100]
# The index of a RACE record's id among its fields (fields()).
RACE_ID = 16
SCENARIO_EDGES = len(VERSIONS)
# The record's length (whole, at a field, inside one, longer, past the
# file's end) by the format's edge cases.
LENGTHS = ("whole", "at-field", "in-field", "longer", "past-end")
STREAM_EDGES = len(LENGTHS) * 3
# FLAV's object: its count and its vector's (capacity, size) in flavours,
# or None for no block: as many as the count, none, fewer (which the write
# erases) and more (which it inserts, into the block or a new one).
FLAVOR_EDGES = [(7, (7, 7)), (0, None), (0, (0, 0)), (1, (1, 1)), (2, (3, 3)), (3, (2, 2)), (3, (4, 1)),
                (2, None)]
FLAVOR_SIZE, FLAVOR_RELATIONS = 0x118, 0x108
KINDS = {"biq-count": len(COUNT_EDGES), "biq-length": len(LENGTH_EDGES), "biq-government": GOVERNMENT_EDGES,
         "biq-tech": 1,
         "biq-civilization": RECORD_EDGES, "biq-civilization-source": RECORD_EDGES, "biq-flavors": len(FLAVOR_EDGES),
         "biq-scenario": SCENARIO_EDGES, "biq-stream": STREAM_EDGES}
# The getters of a civilization that an assignment calls: texts, which the
# callback answers with the record itself, and the free techs.
SOURCE_GUESTS = (("getter", 0x08), ("getter", 0x0C), ("getter", 0x10),
                 ("getter", 0x14), ("getter", 0x18), ("civ_free_tech", 0x1C))
# The deleting destructor of a government of an old array.
GOVERNMENT_GUESTS = (("thiscall1", 0x00),)


def count(rng: random.Random, edge: int | None) -> int:
    if edge is not None:
        return COUNT_EDGES[edge]
    r = rng.random()
    return rng.randrange(9) if r < 0.85 else rng.choice(COUNT_EDGES) if r < 0.95 else -rng.randrange(1, 9) & M32


def dword(rng: random.Random) -> int:
    r = rng.random()
    return 0 if r < 0.15 else M32 if r < 0.3 else rng.randrange(-4, 100) & M32 if r < 0.6 else rng.getrandbits(32)


def text(rng: random.Random, n: int) -> bytes:
    """A field of n bytes: a name and NULs, or now and then without a NUL."""
    if rng.random() < 0.1:
        return rng.randbytes(n)
    s = bytes(rng.choice(b"abcdefXYZ _") for _ in range(rng.randrange(n)))
    return s + bytes(n - len(s))


def d(v: int) -> bytes:
    return (v & M32).to_bytes(4, "little")


def place_bytes(lay, st, data: bytes) -> int:
    a = lay.place(len(data), 0)
    st.write(a, data)
    return a


def names(rng: random.Random, lay, st, n: int, size: int) -> int:
    a = lay.place(max(n * size, 4), 0)
    st.write(a, b"".join(text(rng, size) for _ in range(n)))
    return a


def government(rng: random.Random, lay, st, edge: int | None, vtable: int = 0) -> int:
    """A government record as its reader leaves it, with the vtable at
    `vtable` (the image's, relocated)."""
    data = government_bytes(rng, lay, st, edge, vtable)
    obj = lay.place(len(data), 0)
    st.write(obj, data)
    return obj


def government_bytes(rng: random.Random, lay, st, edge: int | None, vtable: int = 0) -> Sparse:
    """The bytes of government()'s record that it sets, its relations
    placed: a real scenario's record (real_biq), with the vtable its
    constructor sets and the relations its reader allocates. Every call of
    set_relations allocates (bic.md, GOVT), so none is borrowed, and the
    reader allocates for the count it reads, so none is null where it
    counts some."""
    g = world.GOVERNMENT
    data = Sparse(g.size)
    # Writers serialize these fields too. Leaving them to the fill can
    # copy just one unwritten dword where another allocation overlaps the
    # old scenario's records, too little for the copy check to recognize.
    recs = [r for r in map(real_biq.government, real_biq.file_records("GOVT")) if r]
    if not recs:
        raise RuntimeError("the install's scenarios have no GOVT records")
    fields, relations = recs[edge % len(recs)] if edge is not None else rng.choice(recs)
    data[:g.size] = bytes(fields)
    g.set(data, "vtable", vtable or GOVERNMENT_VTABLE)
    n = len(relations) // world.GOVERNMENT_RELATION
    g.set(data, "relations", place_bytes(lay, st, relations) if n else 0)
    g.set(data, "relation_count", n)
    g.set(data, "relations_borrowed", 0)
    return data


def civilization(rng: random.Random, lay, st, edge: int | None, vtable: int | None = None,
                 written: bool = False) -> int:
    """A civilization record: texts and random numbers, its lists null, of
    its own or borrowed (the edge cases: each kind for all three lists),
    with names."""
    if written and edge == 2:
        # The scenario's records, which the writer writes, borrow no list.
        edge = 0
    data = civilization_bytes(rng, lay, st, edge, vtable)
    obj = lay.place(len(data), 0)
    st.write(obj, data)
    c = world.CIVILIZATION
    for _, borrowed, _, _ in world.CIVILIZATION_LISTS:
        if c.get(data, borrowed):
            ranges.reached(st, obj + c.offset(borrowed), "a local RACE record that its reader's caller cleans up "
                           "with set_*(0, borrowed 1) (0x00596340, 0x0059b4f0; coverage._RACE_LISTS)")
    return obj


def civilization_bytes(rng: random.Random, lay, st, edge: int | None, vtable: int | None = None) -> Sparse:
    """The bytes of civilization()'s record that it sets, its lists
    placed."""
    c = world.CIVILIZATION
    data = Sparse(c.size)
    # A real scenario's record as its reader leaves it (real_biq), whose
    # texts a copy reads up to their NULs; in the random states its own
    # lists, at most a few names of each.
    real = None
    recs = real_biq.file_records("RACE")
    for _ in range(8 if recs else 0):
        real = real_biq.civilization(rng.choice(recs))
        if real:
            break
    if real:
        data[:c.size] = bytes(real[0])
    else:
        data[:c.size] = b"".join(d(dword(rng)) for _ in range(c.size // 4))
        for field in ("leader_name", "leader_title", "civilopedia", "adjective", "name", "noun"):
            at, n = c.offset(field), c.fields[field][2]
            data[at:at + n] = text(rng, n)
        for field in ("forward_animations", "reverse_animations"):
            at = c.offset(field)
            data[at:at + 0x410] = b"".join(text(rng, 0x104) for _ in range(4))
    # Its vtable: the caller's, or one of random words, as nothing these
    # tests run calls it (the games' records have the constructor's).
    if vtable is None:
        vtable = place_bytes(lay, st, rng.randbytes(0x20))
    if real and edge is None:
        for (names_field, borrowed, counted, size), names_ in zip(world.CIVILIZATION_LISTS, real[1]):
            n = min(len(names_) // size, rng.randrange(1, 5))
            c.set(data, names_field, place_bytes(lay, st, names_[:n * size]) if n else 0)
            c.set(data, counted, n)
            c.set(data, borrowed, 0)
        if vtable is not None:
            c.set(data, "vtable", vtable)
        return data
    for names_field, borrowed, counted, size in world.CIVILIZATION_LISTS:
        e = edge if edge is not None else rng.choices(range(RECORD_EDGES), (1, 3, 1))[0]
        n = rng.randrange(1, 4)
        # None, or of its own; borrowed only where none, as the readers'
        # clean-up of a local record leaves it (set_*(0, borrowed 1),
        # coverage._RACE_LISTS: no caller borrows a list it has).
        c.set(data, names_field, 0 if e != 1 else names(rng, lay, st, n, size))
        # A null list has no count: only a failed allocation leaves one, and
        # the reader allocates its lists unchecked.
        c.set(data, counted, 0 if e != 1 else n)
        c.set(data, borrowed, int(e == 2))
    # -2 to 2, to which assign clamps it (bic.md, RACE).
    c.set(data, "aggression", rng.choice((-2, -1, 0, 1, 2)))
    if vtable is not None:
        c.set(data, "vtable", vtable)
    return data


def flavor(rng: random.Random, lay, st) -> bytes:
    """A flavour: its version (mostly 1), a name, and its relations, null
    with a count of 0 or less, or a block of ints with a count up to it."""
    out = bytearray(d(1 if rng.random() < 0.8 else dword(rng)) + text(rng, 0x100) + bytes(0x14))
    capacity = rng.randrange(9) if rng.random() < 0.85 else None
    if capacity is None:
        n, first, last, end = rng.choice((0, 0, M32)), 0, 0, 0
    else:
        size = capacity if rng.random() < 0.7 else rng.randrange(capacity + 1)
        first = lay.place(4 * max(capacity, 1), 0)
        st.write(first, b"".join(d(rng.choice((50, 100, dword(rng)))) for _ in range(max(capacity, 1))))
        last, end = first + 4 * size, first + 4 * capacity
        n = size if rng.random() < 0.8 else rng.choice((0, capacity, M32))
    out[0x104:0x108] = d(n)
    out[FLAVOR_RELATIONS] = rng.getrandbits(8)
    out[FLAVOR_RELATIONS + 4:FLAVOR_RELATIONS + 0x10] = d(first) + d(last) + d(end)
    return bytes(out)


def flavors(rng: random.Random, lay, st, edge: int | None, as_read: bool = False) -> int:
    """FLAV's object (FLAVOR_EDGES): a vtable that nothing calls, a version,
    the count and the vector of flavours; `as_read`, as many as the count,
    as the reset and the reader leave it."""
    if edge is not None:
        count_, state = FLAVOR_EDGES[edge]
    else:
        capacity = rng.randrange(5)
        state = None if rng.random() < 0.1 else \
            (capacity, capacity if rng.random() < 0.7 else rng.randrange(capacity + 1))
        count_ = (state[1] if state else 0) if as_read or rng.random() < 0.7 else rng.randrange(5)
    if state is None:
        first = last = end = 0
    else:
        capacity, size = state
        first = lay.place(FLAVOR_SIZE * max(capacity, 1), 0)
        st.write(first, b"".join(flavor(rng, lay, st) for _ in range(max(capacity, 1))))
        last, end = first + FLAVOR_SIZE * size, first + FLAVOR_SIZE * capacity
    obj = lay.place(0x1C, 0)
    # The vtable and the vector's allocator byte the driver's fill.
    st.write(obj + 4, d(1 if rng.random() < 0.9 else dword(rng)) + d(count_))
    st.write(obj + 0x10, d(first) + d(last) + d(end))
    return obj


def scenario(rng: random.Random, lay, st, tag: str, edge: int | None, vtable: int) -> int:
    """The scenario's fields that the section's code uses, at `this` and
    the window's and the array's offsets, the rest of it in other data or
    unmapped; with an old array (none, one or two records) and a version."""
    # The old array's count, as its last reading left it (a count without
    # its array only where an allocation failed, which the game meets only
    # out of memory).
    old = rng.randrange(3)
    count_ = old
    if old == 0:
        array = 0
    elif tag == "GOVT":
        # After the array's count; a government's deleting destructor is a
        # callback.
        block = lay.place(4 + 0x20, 0)
        st.write(block, d(old) + d(vtable))
        array = block + 4
    elif tag == "RACE":
        # A civilization's deleting destructor is the record's own.
        size = world.CIVILIZATION.size
        block = lay.place(4 + old * size, 0)
        st.write(block, d(old))
        for k in range(old):
            st.write(block + 4 + k * size, record_bytes(rng, lay, st))
        array = block + 4
    else:
        array = lay.place(0x20, 0)
    major, minor = VERSIONS[edge] if edge is not None else \
        rng.choice(VERSIONS) if rng.random() < 0.6 else (rng.randrange(2, 13), rng.randrange(100))
    for _ in range(10000):
        # Past the tester's fixed slots, which would be its first fields.
        this = DATA + rng.randrange(FIXED_SLOTS_END, DATA_SIZE - 0x4000) & ~3
        # Its start too, so that no other object is where it starts (which
        # the range check would take for its first fields).
        spans = [(this, this + 4), (this + WINDOW[0], this + WINDOW[1]), (this + ARRAY[tag], this + ARRAY[tag] + 4)]
        if all(lay.free(lo, hi) and DATA <= lo and hi <= DATA + DATA_SIZE for lo, hi in spans):
            break
    else:
        raise RuntimeError("no room in the data region for the scenario's fields")
    lay.used += spans
    # The scenario is those spans alone (ranges.check's parts).
    st.parts += spans
    window = Sparse(WINDOW[1] - WINDOW[0])
    for off, v in ((COUNT[tag], count_), (VERSION_MAJOR, major), (VERSION_MINOR, minor)):
        window[off - WINDOW[0]:off - WINDOW[0] + 4] = d(v)
    st.write(this + WINDOW[0], window)
    st.write(this + ARRAY[tag], d(array))
    return this


def record_bytes(rng: random.Random, lay, st) -> Sparse:
    """A civilization of an old array, whose destructor frees its lists:
    the bytes it sets."""
    c = world.CIVILIZATION
    data = Sparse(c.size)
    # Its lists as a reading leaves them, its own (or none) or borrowed,
    # with their counts.
    for names_field, borrowed, counted, size in world.CIVILIZATION_LISTS:
        own = rng.random() < 0.6
        n = rng.randrange(1, 4) if own else 0
        c.set(data, names_field, names(rng, lay, st, n, size) if own else 0)
        c.set(data, counted, n)
        c.set(data, borrowed, 0 if own else rng.choice((0, 1)))
    return data


def fields(rng: random.Random, tag: str, case: int, assigned: bool = False) -> list[bytes]:
    """The record's fields as the file has them, `case` (0 to 2) choosing
    the format: the current one, 0 (older, converted), or another; RACE's
    `assigned` by its section's reader."""
    dw = [d(dword(rng)) for _ in range(40)]
    if tag == "BLDG":
        out = [text(rng, 0x40), text(rng, 0x20), text(rng, 0x20)]
        # The spaceship part (the 22nd dword) around the -1 that the section's
        # reader makes of one below it.
        out += [d(rng.choice((-1, -2, -0x80000000, 0, 3, dword(rng)))) if k == 21 else dw[k] for k in range(24)]
        out.append(dw[24] + dw[25])
        flags = rng.getrandbits(32)
        out += [d(flags), d(rng.getrandbits(32)), d(rng.getrandbits(32)), d(rng.getrandbits(32)), dw[26], dw[27],
                d([4, 0, rng.choice((1, 2, 3, 5, -1, rng.getrandbits(32)))][case]), dw[28], dw[29]]
        return out
    if tag == "TECH":
        return [text(rng, 0x20), text(rng, 0x20)] + dw[:5] + [b"".join(dw[5:9]), d(rng.getrandbits(32)),
                                                              d(rng.getrandbits(32)),
                                                              d([1, 0, rng.choice((2, -1, rng.getrandbits(32)))][case])]
    if tag == "CTZN":
        return [d(rng.choice((0, 1, dword(rng)))), text(rng, 0x20), text(rng, 0x20), text(rng, 0x20), dw[0],
                dw[1] + dw[2] + dw[3], dw[4], dw[5]]
    if tag == "GOVT":
        n = [rng.randrange(1, 9), 0, rng.choice((0, 1, 12, M32, 0x80000000))][case]
        relations = rng.randbytes(12 * n) if n < 0x100 else b""
        return (dw[:6] + [text(rng, 0x40), text(rng, 0x20), rng.randbytes(0x100)] + dw[6:10] + [d(n), relations]
                + dw[10:18] + [dw[18] + dw[19] + dw[20], b"".join(dw[21:26]), dw[26], dw[27], dw[28]])
    # RACE: the lists, each of a count and its names (a negative count's
    # allocation fails, which the reader skips, but not in a record that the
    # section's reader assigns, which copies from the null names, as the
    # original does).
    lists = []
    for size in (24, 32, 32):
        n = [rng.randrange(0, 4), 0, rng.choice((1, 5) if assigned else (1, 5, M32))][case]
        lists.append((d(n), b"".join(text(rng, size) for _ in range(n if n < 0x100 else 0))))
    out = [lists[0][0], lists[0][1], lists[1][0], lists[1][1], text(rng, 0x20), text(rng, 0x18), text(rng, 0x20),
           text(rng, 0x28), text(rng, 0x28), text(rng, 0x28), rng.randbytes(0x410), rng.randbytes(0x410)]
    out += [d(rng.choice((-3, -2, 0, 2, 5))) if k == 3 else dw[k] for k in range(4)]
    out += [d(0), dw[5], dw[6], dw[7], dw[8], b"".join(dw[9:13])]
    out += [d(rng.getrandbits(32)), dw[13], dw[14], dw[15], dw[16], dw[17], dw[18],
            d([2, 0, rng.choice((3, 1, rng.getrandbits(32)))][case]), dw[19], lists[2][0], lists[2][1]]
    return out


def record(rng: random.Random, tag: str, edge: int | None, rid: int | None = None, last: bool = True) -> bytes:
    """A record of the section, its length and its fields, cut or extended
    as edge (STREAM_EDGES) says; the file may end inside it ("past-end"),
    which the caller sees in the length being larger than what follows. A
    RACE record of a section (`rid`) has its id, which the section's reader
    assigns the record by: it is cut only after it, as a file of an older
    version is (README.md, "Reachable states": an id left unread is what the
    reader's frame held, through which it assigns anywhere)."""
    case = edge % 3 if edge is not None else rng.choices(range(3), (6, 2, 1))[0]
    how = LENGTHS[edge // 3] if edge is not None else rng.choices(LENGTHS, (6, 2, 2, 1, 1))[0]
    out = fields(rng, tag, case, rid is not None)
    first = 0
    if tag == "RACE" and rid is not None:
        # The id, the fifth dword after the animations.
        out[RACE_ID] = d(rid)
        first = RACE_ID + 1
    body = b"".join(out)
    length = len(body)
    if how == "at-field":
        k = rng.randrange(first, len(out))
        length = sum(len(f) for f in out[:k])
    elif how == "in-field":
        # The reader skips a field that the rest of the length cannot hold
        # and reads the next from its bytes: before a count (COUNTS), a
        # count of the file's other bytes, which it allocates for unchecked.
        # Old files' records are shorter at a field; the cuts inside one are
        # of those after the counts.
        k = rng.randrange(first, len(out))
        inside = rng.randrange(1, len(out[k])) if len(out[k]) > 1 else 0
        if any(c > k for c in counts(tag, len(out))):
            inside = 0
        length = sum(len(f) for f in out[:k]) + inside
    elif how == "longer":
        body += rng.randbytes(rng.randrange(1, 9))
        length = len(body)
    data = d(length) + body[:length]
    # Only the file's last record can go past its end: the file goes on
    # after the others, with their fields.
    if how == "past-end" and last:
        data = data[:rng.randrange(min(4 + sum(len(f) for f in out[:first]), len(data)), len(data) + 1)]
        # Not inside a count: a read of part of it keeps the bytes of the
        # count before it above those it read, a count that no file has.
        for c in counts(tag, len(out)):
            at = 4 + sum(len(f) for f in out[:c])
            if at < len(data) < at + 4:
                data = data[:at]
    return data


def counts(tag: str, n: int) -> tuple[int, ...]:
    """The indices among a record's n fields (fields()) of the counts its
    reader allocates for."""
    return {"GOVT": (13,), "RACE": (0, 2, n - 2)}.get(tag, ())


def section(rng: random.Random, tag: str, edge: int | None) -> bytes:
    """The section: its tag (or another), its count and its records; each
    record of RACE names an id, mostly its own. Not made: more than RACE's 32
    records, whose array the tester's heap does not hold, and ids that the
    reader assigns past its array (the count, or negative), which the
    original writes through unchecked, on a file no editor wrote (README.md,
    "Reachable states")."""
    e = edge if edge is not None else None
    n = [0, 1, 2, 3, M32][e % 5] if e is not None else rng.choices((0, 1, 2, 3, M32), (1, 4, 3, 2, 1))[0]
    out = (tag.encode() if rng.random() < 0.9 else rng.randbytes(4)) + d(n)
    count_ = n if n < 0x100 else 0
    starts = [len(out)]
    for k in range(count_):
        # Mostly its own id, so that most states assign each record; now and
        # then another's, or one above the count, which the reader assigns
        # to the first record.
        rid = rng.choices((k, 0, count_ + 1, 40), (12, 2, 1, 1))[0] if tag == "RACE" else None
        data = record(rng, tag, edge if k == 0 else None, rid, k == count_ - 1)
        # Only the last record ends before its length: the next starts where
        # the length says.
        end = 4 + int.from_bytes(data[:4], "little")
        out += data if k == count_ - 1 else data + rng.randbytes(max(0, end - len(data)))
        starts.append(len(out))
    # A file that ends before its records: at one's start (inside one is
    # each record's "past-end"), as a file cut anywhere else would have a
    # record read its counts from part of their bytes, which no file has.
    if rng.random() < 0.1:
        out = out[:rng.choice(starts)]
    return out


def value(rng: random.Random, lay, st, text_: str, edge: int | None, w: files.World | None,
          entry: dict[str, int], ctx: dict) -> int:
    """The argument of a kind of KINDS (text_ with its parameter); `entry`
    has the callbacks' entries, `w` the stdio world."""
    base, _, param = text_.partition(":")
    if base == "biq-count":
        return count(rng, edge)
    if base == "biq-tech":
        # init sets the fields below, but leaves icon, flavours and format
        # as the heap held them. A short read can retain part of flavours.
        data = bytearray(0x74)
        data[4:13] = b"Tech Name"
        data[0x48:0x4C] = d(-1)
        data[0x58:0x68] = d(-1) * 4
        for at in (0x4C, 0x6C, 0x70):
            data[at:at + 4] = rng.randbytes(4)
        return place_bytes(lay, st, bytes(data))
    if base == "biq-length":
        # The setters allocate it unchecked.
        ctx["allocations-hold"] = True
        return LENGTH_EDGES[edge] if edge is not None else rng.randrange(9) if rng.random() < 0.85 else \
            rng.choice(LENGTH_EDGES)
    # A record's lists are allocated unchecked: the game would crash where
    # an allocation failed.
    if base == "biq-government":
        ctx["allocations-hold"] = True
        return government(rng, lay, st, edge, ctx.get("government-vtable", GOVERNMENT_VTABLE))
    if base == "biq-civilization":
        ctx["allocations-hold"] = True
        return civilization(rng, lay, st, edge, written=ctx.get("function") == "biq_civilization_write")
    if base == "biq-flavors":
        # The writer's default flavour's relations, and the vectors it
        # grows, are allocated unchecked too.
        ctx["allocations-hold"] = True
        return flavors(rng, lay, st, edge)
    if base == "biq-civilization-source":
        words = [rng.getrandbits(32) for _ in range(8)]
        for g, o in SOURCE_GUESTS:
            words[o // 4] = entry[g]
        vtable = lay.place(len(words) * 4, 0)
        st.write(vtable, b"".join(d(x) for x in words))
        return civilization(rng, lay, st, edge, vtable)
    if base == "biq-scenario":
        # Its resizes allocate the new array unchecked.
        ctx["allocations-hold"] = True
        vtable = lay.place(4, 0)
        st.write(vtable, d(entry["thiscall1"] if param == "GOVT" else rng.getrandbits(32)))
        return scenario(rng, lay, st, param, edge, vtable)
    if base == "biq-stream":
        # Its readers allocate the records' lists and the sections' arrays
        # unchecked.
        ctx["allocations-hold"] = True
        tag, _, whole = param.partition("-")
        data = section(rng, tag, edge) if whole else record(rng, tag, edge)
        return files.read_stream(rng, lay, st, w, data)
    raise ValueError(text_)


def guests(text_: str) -> tuple[tuple[str, int], ...]:
    """The callbacks a kind's values need."""
    base, _, param = text_.partition(":")
    if base == "biq-civilization-source":
        return SOURCE_GUESTS
    if base == "biq-scenario" and param == "GOVT":
        return GOVERNMENT_GUESTS
    return ()


def check(text_: str):
    """ValueError if the kind's parameter is not one it takes."""
    base, _, param = text_.partition(":")
    tag, _, whole = param.partition("-")
    if base == "biq-scenario" and param not in TAGS or \
            base == "biq-stream" and (tag not in TAGS or whole not in ("", "section")) or \
            base not in ("biq-scenario", "biq-stream") and param:
        raise ValueError(text_)
