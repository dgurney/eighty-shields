"""The overrides suite's states for the scenario's records of group 2
(civ3/game/biq/, docs/re/bic.md, "BLDG, TECH, GOVT, RACE and CTZN"):
their records in a file, as a stream of the stdio world reads them, the
scenario's arrays of them, and records in memory with lists of their own.
gen_overrides.py's docstring lists the kinds:

- biq-count: an array's or list's count;
- biq-government, biq-civilization: a record whose relations or lists are
  null, the record's own or borrowed, with their counts; the source of an
  assignment (biq-civilization-source) also has a vtable of callbacks for
  its getters, those of texts returning the record itself;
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

from . import files, world
from .harness import DATA, DATA_SIZE

M32 = 0xFFFFFFFF
TAGS = ("BLDG", "TECH", "CTZN", "GOVT", "RACE")
STRUCTS = {"BLDG": world.BUILDING, "TECH": world.TECH, "CTZN": world.CITIZEN, "GOVT": world.GOVERNMENT,
           "RACE": world.CIVILIZATION}
# The scenario's count and array of each section, and the window of its
# fields that the code uses: the counts, the defaults and the version.
COUNT = {"BLDG": 0x878, "CTZN": 0x880, "GOVT": 0x8A0, "RACE": 0x8AC, "TECH": 0x8B4}
ARRAY = {"BLDG": 0xBA4, "CTZN": 0xBA8, "GOVT": 0x3CD0, "RACE": 0x3CC8, "TECH": 0x3E18}
WINDOW = (0x848, 0x8E0)
VERSION_MAJOR, VERSION_MINOR = 0x8D8, 0x8DC
# Versions (major, minor) around 2.08 and 11.18, and the game's 12.8.
VERSIONS = [(12, 8), (2, 7), (2, 8), (2, 9), (11, 17), (11, 18), (11, 19), (0, 0), (4, 0), (0x80000000, 5)]

COUNT_EDGES = [0, 1, 2, 3, 5, 8, M32, 0x80000000, 0xFFFFFFF0]
RECORD_EDGES = 3
SCENARIO_EDGES = len(VERSIONS)
# The record's length (whole, at a field, inside one, longer, past the
# file's end) by the format's edge cases.
LENGTHS = ("whole", "at-field", "in-field", "longer", "past-end")
STREAM_EDGES = len(LENGTHS) * 3
KINDS = {"biq-count": len(COUNT_EDGES), "biq-government": RECORD_EDGES, "biq-civilization": RECORD_EDGES,
         "biq-civilization-source": RECORD_EDGES, "biq-scenario": SCENARIO_EDGES, "biq-stream": STREAM_EDGES}
# The getters of a civilization that an assignment calls: texts, which the
# callback answers with the record itself, and the free techs.
SOURCE_GUESTS = (("getter", 0x08), ("getter", 0x0C), ("getter", 0x10),
                 ("getter", 0x14), ("getter", 0x18), ("thiscall1", 0x1C))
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


def names(rng: random.Random, lay, st, n: int, size: int) -> int:
    a = lay.place(max(n * size, 4), 0)
    st.write(a, b"".join(text(rng, size) for _ in range(n)))
    return a


def government(rng: random.Random, lay, st, edge: int | None) -> int:
    """A government record: random bytes, with no relations, relations of
    its own, or borrowed ones."""
    g = world.GOVERNMENT
    data = world.random_object(rng, g)
    e = edge if edge is not None else rng.choices(range(RECORD_EDGES), (1, 3, 1))[0]
    n = rng.randrange(1, 5)
    g.set(data, "relations", 0 if e == 0 else names(rng, lay, st, n, world.GOVERNMENT_RELATION))
    g.set(data, "relation_count", 0 if e == 0 and rng.random() < 0.9 else n)
    g.set(data, "relations_borrowed", int(e == 2))
    obj = lay.place(g.size, 0)
    st.write(obj, bytes(data))
    return obj


def civilization(rng: random.Random, lay, st, edge: int | None, vtable: int | None = None) -> int:
    """A civilization record: random bytes, its lists null, of its own or
    borrowed (the edge cases: each kind for all three lists), with names."""
    c = world.CIVILIZATION
    data = world.random_object(rng, c)
    for names_field, borrowed, counted, size in world.CIVILIZATION_LISTS:
        e = edge if edge is not None else rng.choices(range(RECORD_EDGES), (1, 3, 1))[0]
        n = rng.randrange(1, 4)
        c.set(data, names_field, 0 if e == 0 else names(rng, lay, st, n, size))
        # A null list with a count, now and then, which a copy reads from.
        c.set(data, counted, (0 if rng.random() < 0.9 else n) if e == 0 else n)
        c.set(data, borrowed, int(e == 2))
    c.set(data, "aggression", rng.choice((-3, -2, 0, 1, 2, 3, rng.getrandbits(32))))
    if vtable is not None:
        c.set(data, "vtable", vtable)
    obj = lay.place(c.size, 0)
    st.write(obj, bytes(data))
    return obj


def scenario(rng: random.Random, lay, st, tag: str, edge: int | None, vtable: int) -> int:
    """The scenario's fields that the section's code uses, at `this` and
    the window's and the array's offsets, the rest of it in other data or
    unmapped; with an old array (none, one or two records) and a version."""
    old = rng.randrange(3)
    count_ = old if rng.random() < 0.9 else rng.choice((0, M32))
    if old == 0:
        array = 0
    elif tag in ("GOVT", "RACE"):
        # After the array's count; a government's deleting destructor is a
        # callback, a civilization's the record's own destructor.
        if tag == "GOVT":
            body = d(vtable) + rng.randbytes(0x1C)
        else:
            body = b"".join(record_bytes(rng, lay, st) for _ in range(old))
        block = lay.place(4 + len(body), 0)
        st.write(block, d(old) + body)
        array = block + 4
    else:
        array = lay.place(0x20, 0)
        st.write(array, rng.randbytes(0x20))
    major, minor = VERSIONS[edge] if edge is not None else \
        rng.choice(VERSIONS) if rng.random() < 0.6 else (rng.randrange(13), rng.randrange(100))
    for _ in range(10000):
        this = DATA + rng.randrange(0, DATA_SIZE - 0x4000) & ~3
        spans = [(this + WINDOW[0], this + WINDOW[1]), (this + ARRAY[tag], this + ARRAY[tag] + 4)]
        if all(lay.free(lo, hi) and DATA <= lo and hi <= DATA + DATA_SIZE for lo, hi in spans):
            break
    else:
        raise RuntimeError("no room in the data region for the scenario's fields")
    lay.used += spans
    window = bytearray(rng.randbytes(WINDOW[1] - WINDOW[0]))
    for off, v in ((COUNT[tag], count_), (VERSION_MAJOR, major), (VERSION_MINOR, minor)):
        window[off - WINDOW[0]:off - WINDOW[0] + 4] = d(v)
    st.write(this + WINDOW[0], bytes(window))
    st.write(this + ARRAY[tag], d(array))
    return this


def record_bytes(rng: random.Random, lay, st) -> bytes:
    """A civilization of an old array, whose destructor frees its lists."""
    c = world.CIVILIZATION
    data = world.random_object(rng, c)
    for names_field, borrowed, _, _ in world.CIVILIZATION_LISTS:
        c.set(data, borrowed, rng.choice((0, 1)))
    return bytes(data)


def fields(rng: random.Random, tag: str, case: int) -> list[bytes]:
    """The record's fields as the file has them, `case` (0 to 2) choosing
    the format: the current one, 0 (older, converted), or another."""
    dw = [d(dword(rng)) for _ in range(40)]
    if tag == "BLDG":
        out = [text(rng, 0x40), text(rng, 0x20), text(rng, 0x20)]
        out += [d(rng.choice((-1, -2, -0x80000000, 0, 3, dword(rng)))) if k == 20 else dw[k] for k in range(24)]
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
    # RACE: the lists, each of a count and its names.
    lists = []
    for size in (24, 32, 32):
        n = [rng.randrange(0, 4), 0, rng.choice((1, 5, M32))][case]
        lists.append((d(n), b"".join(text(rng, size) for _ in range(n if n < 0x100 else 0))))
    out = [lists[0][0], lists[0][1], lists[1][0], lists[1][1], text(rng, 0x20), text(rng, 0x18), text(rng, 0x20),
           text(rng, 0x28), text(rng, 0x28), text(rng, 0x28), rng.randbytes(0x410), rng.randbytes(0x410)]
    out += [d(rng.choice((-3, -2, 0, 2, 5))) if k == 3 else dw[k] for k in range(4)]
    out += [d(0), dw[5], dw[6], dw[7], dw[8], b"".join(dw[9:13])]
    out += [d(rng.getrandbits(32)), dw[13], dw[14], dw[15], dw[16], dw[17], dw[18],
            d([2, 0, rng.choice((3, 1, rng.getrandbits(32)))][case]), dw[19], lists[2][0], lists[2][1]]
    return out


def record(rng: random.Random, tag: str, edge: int | None, rid: int | None = None) -> bytes:
    """A record of the section, its length and its fields, cut or extended
    as edge (STREAM_EDGES) says; the file may end inside it ("past-end"),
    which the caller sees in the length being larger than what follows."""
    case = edge % 3 if edge is not None else rng.choices(range(3), (6, 2, 1))[0]
    how = LENGTHS[edge // 3] if edge is not None else rng.choices(LENGTHS, (6, 2, 2, 1, 1))[0]
    out = fields(rng, tag, case)
    if tag == "RACE" and rid is not None:
        # The id, the fifth dword after the animations.
        out[16] = d(rid)
    body = b"".join(out)
    length = len(body)
    if how == "at-field":
        k = rng.randrange(len(out))
        length = sum(len(f) for f in out[:k])
    elif how == "in-field":
        k = rng.randrange(len(out))
        length = sum(len(f) for f in out[:k]) + (rng.randrange(1, len(out[k])) if len(out[k]) > 1 else 0)
    elif how == "longer":
        body += rng.randbytes(rng.randrange(1, 9))
        length = len(body)
    data = d(length) + body[:length]
    if how == "past-end":
        data = data[:rng.randrange(4, len(data) + 1)]
    return data


def section(rng: random.Random, tag: str, edge: int | None) -> bytes:
    """The section: its tag (or another), its count and its records; each
    record of RACE names an id around the count, or the count is above 32
    with empty records."""
    e = edge if edge is not None else None
    n = [0, 1, 2, 3, M32][e % 5] if e is not None else rng.choices((0, 1, 2, 3, M32), (1, 4, 3, 2, 1))[0]
    big = tag == "RACE" and (e == 5 if e is not None else rng.random() < 0.1)
    if big:
        n = rng.choice((33, 34))
    out = (tag.encode() if rng.random() < 0.9 else rng.randbytes(4)) + d(n)
    count_ = n if n < 0x100 else 0
    for k in range(count_):
        if big:
            out += d(0)
            continue
        rid = rng.choice((k, k, 0, count_, count_ + 1, -1, 40)) if tag == "RACE" else None
        out += record(rng, tag, edge if k == 0 else None, rid)
    if rng.random() < 0.1:
        out = out[:rng.randrange(len(out) + 1)]
    return out


def stream(rng: random.Random, lay, st, w: files.World, data: bytes) -> int:
    """A stream reading `data` from its start: a file of the world's file
    system holding it, opened for reading on the last handle record, and an
    fh of the first ioinfo block on that, without a buffer yet."""
    i = rng.randrange(files.NFILES)
    cap = len(data) + rng.choice((0, 0, 16))
    at = lay.place(max(cap, 4), 0)
    st.write(at, data + rng.randbytes(max(cap, 4) - len(data)))
    rec = bytearray(files.FILE_SIZE)
    rec[files.F_NAME:files.F_NAME + 6] = b"r.biq\0"
    for off, v in ((files.F_ATTR, files.ATTR_NORMAL), (files.F_SIZE, len(data)), (files.F_DATA, at),
                   (files.F_CAP, max(cap, 4)), (files.F_TYPE, files.TYPE_DISK)):
        rec[off:off + 4] = v.to_bytes(4, "little")
    file_rec = w.fs + i * files.FILE_SIZE
    st.write(file_rec, bytes(rec))
    h = files.NHANDLES - 1
    hrec = bytearray(files.HANDLE_SIZE)
    for off, v in ((files.H_FILE, file_rec), (files.H_POS, 0), (files.H_ACCESS, files.GENERIC_READ),
                   (files.H_KIND, 1)):
        hrec[off:off + 4] = v.to_bytes(4, "little")
    st.write(w.fs + files.FS_HANDLES + h * files.HANDLE_SIZE, bytes(hrec))
    fh = rng.randrange(files.IOINFO_BLOCK)
    entry = bytearray(rng.randbytes(files.IOINFO_SIZE))
    entry[0:4] = (files.HANDLE_BASE + h).to_bytes(4, "little")
    entry[files.IOINFO_OSFILE] = files.FOPEN
    entry[files.IOINFO_PIPECH] = 10
    entry[files.IOINFO_LOCKINIT:files.IOINFO_LOCKINIT + 4] = bytes(4)
    st.write(w.pioinfo[0] + fh * files.IOINFO_SIZE, bytes(entry))
    f = bytearray(rng.randbytes(files.FILEX))
    for off, v in ((files.S_PTR, 0), (files.S_CNT, 0), (files.S_BASE, 0), (files.S_FLAG, files.IOREAD),
                   (files.S_FILE, fh), (files.S_BUFSIZ, 0), (files.S_TMPFNAME, 0)):
        f[off:off + 4] = v.to_bytes(4, "little")
    s = lay.place(files.FILEX, 0)
    st.write(s, bytes(f))
    return s


def value(rng: random.Random, lay, st, text_: str, edge: int | None, w: files.World | None,
          entry: dict[str, int]) -> int:
    """The argument of a kind of KINDS (text_ with its parameter); `entry`
    has the callbacks' entries, `w` the stdio world."""
    base, _, param = text_.partition(":")
    if base == "biq-count":
        return count(rng, edge)
    if base == "biq-government":
        return government(rng, lay, st, edge)
    if base == "biq-civilization":
        return civilization(rng, lay, st, edge)
    if base == "biq-civilization-source":
        words = [rng.getrandbits(32) for _ in range(8)]
        for g, o in SOURCE_GUESTS:
            words[o // 4] = entry[g]
        vtable = lay.place(len(words) * 4, 0)
        st.write(vtable, b"".join(d(x) for x in words))
        return civilization(rng, lay, st, edge, vtable)
    if base == "biq-scenario":
        vtable = lay.place(4, 0)
        st.write(vtable, d(entry["thiscall1"] if param == "GOVT" else rng.getrandbits(32)))
        return scenario(rng, lay, st, param, edge, vtable)
    if base == "biq-stream":
        if w is None:
            raise RuntimeError("a biq-stream needs the stdio world")
        tag, _, whole = param.partition("-")
        data = section(rng, tag, edge) if whole else record(rng, tag, edge)
        return stream(rng, lay, st, w, data)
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
