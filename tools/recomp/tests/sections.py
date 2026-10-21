"""The scenario's records for the overrides suite's states (gen_overrides.py):
the records of the other sections and the GAME and RULE objects in memory
(world.py), the scenario object that the sections' resize functions and
readers work on, and BIQ files of records and sections on a stream of the
stdio world (files.py), for their readers (civ3/game/biq/,
docs/re/bic.md, "The other sections").

Kinds (README.md, "overrides"):

- section-object:<record>: a record of RECORDS (or the GAME or RULE object) of
  random bytes, its arrays allocated (a small one, an empty one or none)
  with their counts, or a count without one;
- section-scenario: the scenario object as far as the RULE object (SCENARIO),
  of random bytes but the counts and arrays of the sections here, from none
  to a few records, the arrays of the map's sections with their count
  before them (new[] of objects with a destructor), and a version that is
  among the edge cases at each version the readers compare;
- section-file:<record>[:section]: a stream of the stdio world reading from
  the start of a file of one record of the reader's format, or with
  `section` a section (tag, count and records): every field of the format,
  the record's length shorter at each field, longer, empty, and the file
  ending before it, and counts of arrays and sections at their edges;
- section-version: a float version, as the loader passes the GAME reader:
  those on each side of 11.19, and others;
- section-count: a count of records for a resize function: mostly a few, and
  among the edge cases those the loader expects or allocates, negative ones
  and one too many to allocate;
- section-labels (a global): the text labels' table, the pointers to the
  strings that TFRM's reader copies its added jobs' names from.
"""

from __future__ import annotations

import random
import struct

from . import files, world

M32 = 0xFFFFFFFF

# A record's format in the file, as its reader reads it: ("b", n) bytes,
# ("i",) a dword, ("n", key) a count and ("a", key, size) the array that it
# counts, of elements of size bytes.
I = ("i",)
FORMATS = {
    "culture": [("b", 0x40)] + [I] * 6,
    "difficulty": [("b", 0x40)] + [I] * 14,
    "era": [("b", 0x40), ("b", 0x20), ("b", 0xA0), I, I],
    "espionage": [("b", 0x80), ("b", 0x40), ("b", 0x20), I, I],
    "experience": [("b", 0x20), I, I],
    "worker_job": [("b", 0x20), ("b", 0x20), I, I, ("b", 8), ("b", 0x20)],
    "world_size": [I, I, ("b", 0x18), ("b", 0x20)] + [I] * 4,
    "leader": [I, I, ("b", 0x28), ("n", "u"), ("a", "u", 8), I, ("n", "t"), ("a", "t", 4)] + [I] * 8 + [("b", 1)],
    "city": [("b", 1), ("b", 1), ("b", 0x18), I, ("n", "b"), ("a", "b", 4), I, I, I, ("b", 8), I, I, I],
    "colony": [I, I, ("b", 8), I],
    "start_location": [I, I, ("b", 8)],
    "unit": [("b", 0x20)] + [I] * 5 + [("b", 8), ("b", 0x39), I],
    "rules": [("b", 0x60), ("n", "p"), ("a", "p", 4)] + [I] * 33 + [("b", 12), ("b", 12), I, ("n", "c"),
                                                                   ("a", "c", 0x40)] + [I] * 8,
    "game": [I, I, ("n", "c"), ("a", "c", 4)] + [I] * 12 + [("b", 28), ("b", 28), ("b", 0x1450), ("a", "c", 4)]
            + [I] * 13 + [("b", 1), ("b", 0x500), ("b", 0x64), I, ("b", 0x104), ("b", 1)] + [I] * 7
            + [("b", 0x104), I, ("b", 1), I, ("b", 1), ("b", 1), I, I, I, I, I],
}
TAGS = {"culture": b"CULT", "difficulty": b"DIFF", "era": b"ERAS", "espionage": b"ESPN", "experience": b"EXPR",
        "worker_job": b"TFRM", "world_size": b"WSIZ", "leader": b"LEAD", "city": b"CITY", "colony": b"CLNY",
        "start_location": b"SLOC", "unit": b"UNIT", "rules": b"RULE", "game": b"GAME"}
# The counts the edge states give the arrays: none, one, a few, more than
# RULE's reader allocates, and negative.
COUNT_EDGES = [0, 1, 3, 101, M32, 0x40000001]
# A record's length as the edge states give it (before the cuts at each
# field): its own, a byte or more longer, empty, odd, and the file ending a
# few bytes into it.
LENGTH_EDGES = ["full", 1, 0x10, "empty", 3, "eof"]
# The counts of a section's records, by its expected count: that, none,
# one, one more and negative.
SECTION_COUNT_EDGES = ["expected", 0, 1, "more", M32]
EXPECTED = {"difficulty": 8, "espionage": 9, "worker_job": 10, "world_size": 5, "leader": 3, "unit": 3,
            "experience": 4, "era": 4, "culture": 6, "rules": 1}

# The scenario object's fields that the code here uses (scenario.h).
SCENARIO = world.Struct("Scenario", 0x3E30, {
    "major": (0x8D8, "I", 1), "minor": (0x8DC, "I", 1), "lowest_culture_ratio": (0x860, "i", 1),
    "lowest_culture_ratio_index": (0x864, "i", 1), "first_human_player": (0x86C, "i", 1),
    "city_count": (0x87C, "i", 1), "colony_count": (0x884, "i", 1), "culture_count": (0x888, "i", 1),
    "difficulty_count": (0x88C, "i", 1), "era_count": (0x890, "i", 1), "espionage_count": (0x894, "i", 1),
    "experience_count": (0x898, "i", 1), "leader_count": (0x8A4, "i", 1), "start_location_count": (0x8B0, "i", 1),
    "worker_job_count": (0x8B8, "i", 1), "unit_count": (0x8C0, "i", 1), "world_size_count": (0x8C4, "i", 1),
    "cities": (0xBAC, "I", 1), "colonies": (0xBB0, "I", 1), "cultures": (0xBB4, "I", 1),
    "difficulties": (0xBB8, "I", 1), "eras": (0xBBC, "I", 1), "espionage": (0xBC0, "I", 1),
    "experience": (0xBC4, "I", 1), "leaders": (0x3CD4, "I", 1), "start_locations": (0x3E14, "I", 1),
    "worker_jobs": (0x3E1C, "I", 1), "units": (0x3E24, "I", 1), "world_sizes": (0x3E28, "I", 1),
})
# The sections whose arrays the scenario object holds: their count and
# array fields, record size, and whether the array has its count before it.
SECTIONS = {
    "city": ("city_count", "cities", 0x48, True), "colony": ("colony_count", "colonies", 0x14, True),
    "culture": ("culture_count", "cultures", 0x5C, False),
    "difficulty": ("difficulty_count", "difficulties", 0x7C, False), "era": ("era_count", "eras", 0x10C, False),
    "espionage": ("espionage_count", "espionage", 0xEC, False),
    "experience": ("experience_count", "experience", 0x2C, False),
    "leader": ("leader_count", "leaders", 0x6C, True),
    "start_location": ("start_location_count", "start_locations", 0x10, True),
    "worker_job": ("worker_job_count", "worker_jobs", 0x74, False), "unit": ("unit_count", "units", 0x7C, True),
    "world_size": ("world_size_count", "world_sizes", 0x54, False),
}
# The versions the edge states give the scenario: on each side of every
# version the readers compare (major, minor), and the current.
VERSIONS = [(12, 8), (2, 5), (2, 6), (2, 7), (2, 8), (2, 9), (2, 10), (3, 5), (3, 6), (3, 99), (4, 0), (11, 6),
            (11, 7), (11, 14), (11, 15), (11, 18), (11, 19), (11, 20), (12, 4), (12, 5), (12, 7), (0, 0)]
# The float versions of section-version: each side of 11.19 and others.
FLOAT_VERSIONS = [12.08, 11.19, 11.190001, 11.189999, 12.8, 2.0, 0.0, -1.0]
LABELS = 0x314  # the labels' table, as far as TFRM's reader indexes it

# The counts of section-count: few, those the loader expects or allocates,
# negative and too many to allocate.
COUNTS = [0, 1, 2, 3, 4, 5, 6, 8, 9, 13, 14, M32, 0x80000000, 0x10000]

# The objects of section-object, by record: size, and arrays as (pointer
# offset, count offset, element size).
OBJECTS = {
    "city": (0x48, [(0x20, 0x28, 4)]),
    "leader": (0x6C, [(0x34, 0x54, 8), (0x3C, 0x50, 4)]),
    "rules": (0x138, [(0x68, 0xC4, 4), (0x110, 0x118, 0x40)]),
    "game": (0x3100, [(0x08, 0x10, 4), (0x0C, 0x10, 4)]),
} | {k: (v[2], []) for k, v in SECTIONS.items() if k not in ("city", "leader")}

KINDS = {"section-object": 6, "section-scenario": len(VERSIONS), "section-file": 64, "section-version": len(FLOAT_VERSIONS),
         "section-labels": 1, "section-count": len(COUNTS)}


def dword(rng: random.Random) -> int:
    """A field's value: mostly small, and 0, -1, 6 (a difficulty that a
    LEAD record turns into its default) or any now and then."""
    r = rng.random()
    return rng.randrange(8) if r < 0.5 else rng.choice((0, M32, 6, 1)) if r < 0.8 else rng.getrandbits(32)


def array(rng: random.Random, lay, st, n: int, size: int, cookie: bool = False) -> int:
    """n elements of random bytes (a count before them for new[] of
    objects), or 0 for none."""
    data = bytes(world.random_object(rng, world.Struct("array", max(4, n * size), {})))[:n * size]
    if cookie:
        a = lay.place(4 + len(data), 0)
        st.write(a, n.to_bytes(4, "little") + data)
        return a + 4
    a = lay.place(max(4, len(data)), 0)
    st.write(a, data)
    return a


def record_object(rng: random.Random, lay, st, name: str, edge: int | None) -> int:
    """A record of `name` (OBJECTS) of random bytes, its arrays (allocated
    with their counts, none, or a count without one in the edge states)."""
    size, arrays = OBJECTS[name]
    obj = lay.place(size, 0)
    data = world.random_object(rng, world.Struct(name, size, {}))
    for ptr, cnt, elem in arrays:
        e = edge if edge is not None else rng.randrange(KINDS["section-object"])
        n = [0, 1, 3, 2, 0, rng.randrange(1, 4)][e]
        a = array(rng, lay, st, n, elem) if e not in (0, 4) else 0
        struct.pack_into("<I", data, ptr, a)
        struct.pack_into("<I", data, cnt, n if e != 4 else 5)
    st.write(obj, bytes(data))
    return obj


def scenario_object(rng: random.Random, lay, st, edge: int | None) -> int:
    """The scenario object: its sections' arrays from none to a few
    records, and the version of VERSIONS[edge]."""
    s = SCENARIO
    # First, while the region has room for it in one piece.
    obj = lay.place(s.size, 0)
    data = world.random_object(rng, world.Struct("Scenario", s.size, {}))
    major, minor = VERSIONS[edge] if edge is not None else rng.choice(VERSIONS) if rng.random() < 0.8 else \
        (rng.randrange(13), rng.randrange(100))
    s.set(data, "major", major)
    s.set(data, "minor", minor)
    for name, (count, field, size, cookie) in SECTIONS.items():
        r = rng.random()
        n = 0 if r < 0.2 else rng.randrange(1, 4)
        a = 0 if r < 0.1 else array(rng, lay, st, n, size, cookie)
        s.set(data, count, n if a or rng.random() < 0.5 else rng.randrange(4))
        s.set(data, field, a)
    if rng.random() < 0.3:
        s.set(data, "lowest_culture_ratio_index", -1)
    st.write(obj, bytes(data))
    return obj


def record_bytes(rng: random.Random, fmt: list, counts: dict[str, int]) -> list[bytes]:
    """The fields of a record of the format, as the file has them, each
    array of its count's elements (a negative one or more than 0x100 has
    none in the file: the reader cannot allocate it)."""
    out = []
    for item in fmt:
        if item[0] == "b":
            out.append(bytes(world.random_object(rng, world.Struct("b", max(4, item[1]), {})))[:item[1]])
        elif item[0] == "i":
            out.append(dword(rng).to_bytes(4, "little"))
        elif item[0] == "n":
            out.append((counts[item[1]] & M32).to_bytes(4, "little"))
        else:
            n = counts[item[1]]
            out.append(rng.randbytes(item[2] * n) if 0 < n <= 0x100 else b"")
    return out


def record_file(rng: random.Random, name: str, edge: int | None, small: bool = False) -> tuple[bytes, int]:
    """A record of `name`'s format with its length before it, and how many
    of its bytes the file has: in the edge states each length of
    LENGTH_EDGES, then a cut at each field, with each count of COUNT_EDGES
    (with `small`, as a section's records have them, a few)."""
    fmt = FORMATS[name]
    keys = {item[1] for item in fmt if item[0] == "n"}
    if small:
        counts = {k: rng.randrange(4) for k in keys}
    elif edge is not None:
        counts = {k: COUNT_EDGES[(edge // 2 + i) % len(COUNT_EDGES)] for i, k in enumerate(sorted(keys))}
    else:
        counts = {k: rng.choice(COUNT_EDGES) if rng.random() < 0.2 else rng.randrange(4) for k in keys}
    # The RULE reader allocates at most 100 parts, so 101 has 100 in it.
    if name == "rules" and counts.get("p") == 101:
        counts["p"] = 100
    fields = record_bytes(rng, fmt, counts)
    full = b"".join(fields)
    e = edge % (len(LENGTH_EDGES) + len(fmt)) if edge is not None else \
        rng.randrange(len(LENGTH_EDGES) + len(fmt)) if rng.random() < 0.5 else 0
    if e < len(LENGTH_EDGES):
        v = LENGTH_EDGES[e]
        length = len(full) if v in ("full", "eof") else 0 if v == "empty" else v if v == 3 else len(full) + v
        have = rng.randrange(len(full) + 1) if v == "eof" else len(full) + (v if isinstance(v, int) and v > 3 else 0)
    else:
        # The length cut at a field: what is left is short of it.
        k = (e - len(LENGTH_EDGES)) % len(fmt)
        length = len(b"".join(fields[:k])) + (rng.randrange(len(fields[k])) if fields[k] else 0)
        have = len(full)
    body = (full + rng.randbytes(0x20))[:have]
    return length.to_bytes(4, "little") + body, 4 + len(body)


def section_file(rng: random.Random, name: str, edge: int | None) -> bytes:
    """A section: its tag, a count of SECTION_COUNT_EDGES and its records."""
    e = edge % len(SECTION_COUNT_EDGES) if edge is not None else 0 if rng.random() < 0.6 else \
        rng.randrange(len(SECTION_COUNT_EDGES))
    expected = EXPECTED[name]
    v = SECTION_COUNT_EDGES[e]
    n = expected if v == "expected" else expected + 1 if v == "more" else v
    out = TAGS[name] + (n & M32).to_bytes(4, "little")
    for i in range(min(n, expected + 1) if n != M32 else 0):
        rec, have = record_file(rng, name, None if rng.random() < 0.8 else (edge or 0) + i, small=True)
        out += rec[:have]
    return out + rng.randbytes(8)


def stream(rng: random.Random, lay, st, w: files.World, data: bytes) -> int:
    """A stream of the stdio world reading a file of `data` from its start:
    a handle of the table, redirected to a handle record on the file, and
    the stream's buffer the C runtime's own (empty), the program's or none."""
    if w is None:
        raise RuntimeError("a section-file needs the stdio world")
    blob = lay.place(len(data) + 0x10, 0)
    st.write(blob, data)
    i = rng.randrange(files.NFILES)
    rec = bytearray(files.FILE_SIZE)
    rec[files.F_NAME:files.F_NAME + 6] = b"x.biq\0"
    for off, v in ((files.F_ATTR, files.ATTR_ARCHIVE), (files.F_SIZE, len(data)), (files.F_DATA, blob),
                   (files.F_CAP, len(data)), (files.F_TYPE, files.TYPE_DISK)):
        rec[off:off + 4] = v.to_bytes(4, "little")
    st.write(w.fs + i * files.FILE_SIZE, bytes(rec))
    h = files.NHANDLES - 1
    hrec = bytearray(files.HANDLE_SIZE)
    for off, v in ((files.H_FILE, w.fs + i * files.FILE_SIZE), (files.H_POS, 0), (files.H_ACCESS, files.GENERIC_READ),
                   (files.H_KIND, 1)):
        hrec[off:off + 4] = v.to_bytes(4, "little")
    st.write(w.fs + files.FS_HANDLES + h * files.HANDLE_SIZE, bytes(hrec))
    fh = rng.choice(w.open_fhs) if w.open_fhs else 0
    entry = bytearray(rng.randbytes(files.IOINFO_SIZE))
    entry[0:4] = (files.HANDLE_BASE + h).to_bytes(4, "little")
    entry[files.IOINFO_OSFILE] = files.FOPEN
    entry[files.IOINFO_PIPECH] = 10
    entry[files.IOINFO_LOCKINIT:files.IOINFO_LOCKINIT + 4] = rng.choice((0, 1)).to_bytes(4, "little")
    st.write(w.pioinfo[fh >> 5] + (fh & 31) * files.IOINFO_SIZE, bytes(entry))
    # No failing ReadFile: the readers' paths, not the C runtime's.
    st.write(w.fs + files.FS_FAIL, bytes(4))
    f = bytearray(rng.randbytes(files.FILEX))
    r = rng.random()
    if r < 0.4:
        # The C runtime's own buffer, of fseek's small size, as the region
        # has little room to spare.
        flag, size = files.IOREAD | files.IOMYBUF, 0x200
    elif r < 0.6:
        flag, size = files.IOREAD | files.IOYOURBUF, 0x10
    elif r < 0.8:
        flag, size = files.IOREAD | files.IONBF, 2
    else:
        flag, size = files.IOREAD, 0
    a = lay.place(files.FILEX, 0)
    base = (a + files.S_CHARBUF if flag & files.IONBF else lay.place(size, 0)) if size else 0
    for off, v in ((files.S_PTR, base), (files.S_CNT, 0), (files.S_BASE, base), (files.S_FLAG, flag),
                   (files.S_FILE, fh), (files.S_BUFSIZ, size), (files.S_TMPFNAME, 0)):
        f[off:off + 4] = v.to_bytes(4, "little")
    st.write(a, bytes(f))
    return a


def resize_stub(count: int, array: int, size: int, alloc: tuple[str, ...]) -> tuple[str, ...]:
    """The body of a stub of a resize function whose array is new[] of
    objects (thiscall, the count): the count stored and an array of its
    records, zeroed, with the count before them, or none. The
    original passes the records' constructor and destructor to the C++
    runtime's iterators as immediates, which the copies cannot relocate.
    `alloc` allocates ecx bytes into eax (gen_overrides.alloc)."""
    return (("mov eax, dword ptr [esp+4]", f"mov dword ptr [ecx+{count:#x}], eax",
             f"mov dword ptr [ecx+{array:#x}], 0", "test eax, eax", "jle 7f", "push ecx",
             f"imul ecx, eax, {size:#x}", "add ecx, 4") + alloc
            + ("pop ecx", "test eax, eax", "je 7f", "mov edx, dword ptr [esp+4]", "mov dword ptr [eax], edx",
               "add eax, 4", f"mov dword ptr [ecx+{array:#x}], eax", "7:", "ret 4"))


def labels(rng: random.Random, lay, st) -> int:
    """The labels' table: pointers to a few strings, one of them longer
    than the names' 31 bytes."""
    strings = []
    for n in (5, 12, 0x30):
        s = lay.place(n + 1, 0)
        st.write(s, bytes(rng.choice(b"abcXYZ ") for _ in range(n)) + b"\0")
        strings.append(s)
    table = lay.place(4 * LABELS, 0)
    st.write(table, b"".join(rng.choice(strings).to_bytes(4, "little") for _ in range(LABELS)))
    return table


def value(rng: random.Random, lay, st, w: files.World | None, text: str, edge: int | None) -> int:
    """A value of one of KINDS (`text` with its parameters)."""
    base, _, param = text.partition(":")
    if base == "section-object":
        return record_object(rng, lay, st, param, edge)
    if base == "section-scenario":
        return scenario_object(rng, lay, st, edge)
    if base == "section-version":
        v = FLOAT_VERSIONS[edge] if edge is not None else rng.choice(FLOAT_VERSIONS) if rng.random() < 0.7 else \
            rng.uniform(0, 13)
        return struct.unpack("<I", struct.pack("<f", v))[0]
    if base == "section-file":
        name, _, section = param.partition(":")
        if section:
            data = section_file(rng, name, edge)
        else:
            rec, have = record_file(rng, name, edge)
            data = rec[:have]
        return stream(rng, lay, st, w, data)
    if base == "section-labels":
        return labels(rng, lay, st)
    if base == "section-count":
        return COUNTS[edge] if edge is not None else rng.randrange(7) if rng.random() < 0.9 else rng.choice(COUNTS)
    raise ValueError(text)
