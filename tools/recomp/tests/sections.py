"""The scenario's records for the overrides suite's states (gen_overrides.py):
the records of the other sections, VER#'s and the GAME and RULE objects in
memory (world.py), the scenario object that the sections' resize functions
and readers work on, and BIQ files of records and sections on a stream of the
stdio world (files.py), for their readers (civ3/game/biq/,
docs/re/bic.md, "The other sections").

Kinds (README.md, "overrides"):

- biq-record:<tag>: a record of a section whose memory is the file's
  fields (real_biq.SIMPLE), a real scenario's;
- biq-records:<tag>: conquests.biq's array of such records;
- biq-reset:<tag>: a map object's record (UNIT, CLNY, SLOC) as its reset
  leaves it, which its section's reader reads into (RESETS);
- section-object:<record>: a record of OBJECTS (or the GAME or RULE object) of
  random bytes, its arrays allocated with their counts (a few, or none for
  a count of 0, as the readers leave them);
- section-scenario: the scenario object as far as the RULE object (SCENARIO),
  of random bytes but the counts and arrays of the sections here, from none
  to a few records (real scenarios' where their memory is the file's
  fields, with the cultures' lowest ratio as a reading leaves it), the arrays of the map's sections with their count
  before them (new[] of objects with a destructor), and a version that is
  among the edge cases at each version the readers compare, or has a minor
  or major that is negative as a signed dword;
- section-file:<record>[:section]: a stream of the stdio world reading from
  the start of a file of one record of the reader's format, or with
  `section` a section (tag, count and records): every field of the format,
  the record's length shorter at each field, longer, empty, and the file
  ending before it, and counts of arrays and sections at their edges (a
  section's records each ending where its length says, but for the last);
- section-version: a float version, as the loader passes the GAME reader:
  that of each of VERSIONS;
- section-count: a count of records for a resize function: mostly a few, and
  among the edge cases those the loader expects or allocates, negative ones
  and one too many to allocate;
- section-labels (a global): the text labels' table, the pointers to the
  strings that TFRM's reader copies its added jobs' names from.
"""

from __future__ import annotations

import random
import struct

from . import files, ranges, real_biq, world
from .harness import Sparse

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
    "version": [I, I, I, I, ("b", 0x280), ("b", 0x40)],
    # The map's sections (WCHR, WMAP, TILE, CONT), whose readers give the
    # records on to the map's readers, which the tests stub.
    "map": [("b", 0x10)],
    "game": [I, I, ("n", "c"), ("a", "c", 4)] + [I] * 12 + [("b", 28), ("b", 28), ("b", 0x1450), ("a", "c", 4)]
            + [I] * 13 + [("b", 1), ("b", 0x500), ("b", 0x64), I, ("b", 0x104), ("b", 1)] + [I] * 7
            + [("b", 0x104), I, ("b", 1), I, ("b", 1), ("b", 1), I, I, I, I, I],
}
TAGS = {"culture": b"CULT", "difficulty": b"DIFF", "era": b"ERAS", "espionage": b"ESPN", "experience": b"EXPR",
        "worker_job": b"TFRM", "world_size": b"WSIZ", "leader": b"LEAD", "city": b"CITY", "colony": b"CLNY",
        "start_location": b"SLOC", "unit": b"UNIT", "rules": b"RULE", "game": b"GAME", "version": b"VER#",
        "map": b"TILE"}
# The counts the edge states give the arrays: none, one, a few and more than
# RULE's reader allocates, as the editor writes them (README.md, "Reachable
# states"). RULE's reader clamps its counts to what it allocates, so its
# records also have a negative count and one whose array's size overflows,
# which the others' readers allocate for unchecked and write past (the
# original crashes as they do, on a file no editor wrote).
COUNT_EDGES = [0, 1, 3, 101]
CLAMPED_COUNT_EDGES = COUNT_EDGES + [M32, 0x40000001]
# A record's length as the edge states give it (before the cuts at each
# field): its own, a byte or more longer, empty, odd, and the file ending a
# few bytes into it.
LENGTH_EDGES = ["full", 1, 0x10, "empty", 3, "eof"]
# The counts of a section's records, by its expected count: that, none,
# one, one more and too many (more than the array that TFRM's reader makes,
# which it only shows an error for, apart from its fix-up's 10). Not a
# negative one: the readers resize to it, which leaves no array, and then
# write their first record or their fix-ups' through the null array, as the
# original does (README.md, "Reachable states").
SECTION_COUNT_EDGES = ["expected", 0, 1, "more", "too-many"]
EXPECTED = {"difficulty": 8, "espionage": 9, "worker_job": 10, "world_size": 5, "leader": 3, "unit": 3,
            "experience": 4, "era": 4, "culture": 6, "rules": 1, "version": 1, "map": 3}
TOO_MANY = {"worker_job": 14}
# The versions below which a section's reader fixes its records up, as far
# as the expected count's, whatever count the file had.
FIXED_UP = {"difficulty": 3.06, "espionage": 2.1}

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
# The sections above whose records are their file's fields, by their tags
# (real_biq.SIMPLE), and a CULT record's ratio.
SIMPLE_TAGS = {"culture": "CULT", "difficulty": "DIFF", "era": "ERAS", "espionage": "ESPN", "experience": "EXPR",
               "world_size": "WSIZ"}
CULTURE_RATIO = 0x48
# The versions the edge states give the scenario: on each side of every
# version the readers compare (major, minor), and the current; of the files
# the loader takes, whose major is 2 to 12 (bic.md, VER#).
VERSIONS = [(12, 8), (2, 5), (2, 6), (2, 7), (2, 8), (2, 9), (2, 10), (3, 5), (3, 6), (3, 99), (4, 0), (11, 6),
            (11, 7), (11, 14), (11, 15), (11, 18), (11, 19), (11, 20), (12, 4), (12, 5), (12, 7), (2, 0)]
# The float versions of section-version: the loader passes the GAME reader
# major + minor * 0.01 of the file's VER# record (civ3/game/biq/version.h),
# so those of VERSIONS, which have both sides of 11.19 (11.18, 11.19, 11.20)
# and of 12.08. The GAME reader's edge states reach each with each record
# and cut of section-file:game.
FLOAT_VERSIONS = sorted({struct.unpack("<f", struct.pack("<f", major + minor * 0.01))[0] for major, minor in VERSIONS})
# The scenario's old_format byte and its RULE object (scenario.h), and its
# objects in place: VER#, GAME and RULE.
OLD_FORMAT, RULES = 0xBA0, 0x3CDC
IN_SCENARIO = {"version": 0x8CC, "game": 0xBC8, "rules": RULES}
# The scenario's other sections' counts and arrays (bic.md's Sections table).
OTHER_ARRAYS = {"BLDG": (0x878, 0xBA4), "CTZN": (0x880, 0xBA8), "GOOD": (0x89C, 0x3CCC), "TECH": (0x8B4, 0x3E18),
                "GOVT": (0x8A0, 0x3CD0), "RACE": (0x8AC, 0x3CC8), "PRTO": (0x8A8, 0x3CD8), "TERR": (0x8BC, 0x3E20)}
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
    "version": (0x2D4, []),
} | {k: (v[2], []) for k, v in SECTIONS.items() if k not in ("city", "leader")}

KINDS = {"biq-record": 4, "biq-records": 1, "biq-reset": 1, "section-object": 6, "section-scenario": len(VERSIONS), "section-file": 64, "section-version": len(FLOAT_VERSIONS),
         "section-labels": 1, "section-count": len(COUNTS)}


def dword(rng: random.Random) -> int:
    """A field's value: mostly small, and 0, -1, 6 (a difficulty that a
    LEAD record turns into its default) or any now and then."""
    r = rng.random()
    return rng.randrange(8) if r < 0.5 else rng.choice((0, M32, 6, 1)) if r < 0.8 else rng.getrandbits(32)


def place_bytes(lay, st, data: bytes) -> int:
    a = lay.place(len(data), 0)
    st.write(a, data)
    return a


def array(lay, st, n: int, size: int, cookie: bool = False, rng: random.Random | None = None) -> int:
    """n elements: the driver's fill (a count before them for new[] of
    objects), or with `rng` random bytes, for those a writer writes or a
    search reads; or 0 for none."""
    if cookie:
        a = lay.place(4 + n * size, 0)
        st.write(a, n.to_bytes(4, "little"))
        return a + 4
    a = lay.place(max(4, n * size), 0)
    if rng is not None and n:
        st.write(a, rng.randbytes(n * size))
    return a


def biq_record(rng: random.Random, lay, st, tag: str, edge: int | None) -> int:
    """A record of a section whose memory is its file's fields
    (real_biq.SIMPLE), as its reader leaves it: a real scenario's, where
    the install has them; else of random bytes, as before. The edge states
    are a scenario's first records of the section."""
    size = real_biq.SIMPLE[tag]
    real = real_biq.file_records(tag)
    a = lay.place(size, 0)
    if real:
        body = real[edge % len(real)] if edge is not None else rng.choice(real)
        st.write(a, real_biq.memory(tag, body))
    return a


def biq_records(rng: random.Random, lay, st, tag: str) -> int:
    """The array of a section whose memory is its file's fields
    (real_biq.SIMPLE): conquests.biq's records (the first of the install's
    files), as its reader leaves them, or random bytes of five records
    where the install has none."""
    size = real_biq.SIMPLE[tag]
    real = real_biq.first_file_records(tag)
    a = lay.place(size * max(len(real), 5), 0)
    for i, body in enumerate(real):
        st.write(a + size * i, real_biq.memory(tag, body))
    return a


# A record as its reset leaves it (civ3/game/biq/map_objects.cpp), which its
# section's reader reads into: its size and its fields (offset, format,
# value); the names (UNIT's 32 bytes at 0 and 57 at 0x3c) empty.
RESETS = {
    "UNIT": (0x7C, ((0x00, "32s", b""), (0x20, "<iiiiiii", (1, 1, 75, 0, -1, -1, -1)), (0x3C, "57s", b""),
                    (0x78, "<i", 0))),
    "CLNY": (0x14, ((0x00, "<iiiii", (2, 0, -1, -1, 0)),)),
    "SLOC": (0x10, ((0x00, "<iiii", (0, 0, -1, -1)),)),
}


def reset_record(lay, st, tag: str) -> int:
    """A record of `tag` (RESETS) as its constructor's reset leaves it."""
    size, fields = RESETS[tag]
    data = Sparse(size)
    for at, fmt, v in fields:
        data.pack_into(fmt, at, *(v if isinstance(v, tuple) else (v,)))
    a = lay.place(size, 0)
    st.write(a, data)
    return a


def record_object(rng: random.Random, lay, st, name: str, edge: int | None) -> int:
    """A record of `name` (OBJECTS) of random bytes, its arrays allocated
    with their counts, or none for a count of 0."""
    obj = lay.place(OBJECTS[name][0], 0)
    data = record_object_bytes(rng, lay, st, name, edge)
    st.write(obj, data)
    for ptr, cnt, _ in OBJECTS[name][1]:
        if not data.unpack_from("<I", ptr)[0] and not data.unpack_from("<I", cnt)[0]:
            ranges.reached(st, obj + ptr, "a reader allocates no array for a count of 0 (civ3/game/biq/leader.cpp, "
                                          "counted; map_objects.cpp, the city's buildings)")
    return obj


def record_object_bytes(rng: random.Random, lay, st, name: str, edge: int | None) -> Sparse:
    """The bytes of record_object()'s record that it sets, its arrays
    placed."""
    size, arrays = OBJECTS[name]
    data = Sparse(size)
    # A real scenario's record as its reader leaves it (real_biq), where the
    # install has one; its arrays below.
    tag = TAGS[name].decode()
    real = real_biq.file_records(tag)
    if real and tag in real_biq.SIMPLE:
        data[:size] = real_biq.memory(tag, rng.choice(real))
    elif real and tag == "RULE":
        r = None
        for _ in range(8):
            r = real_biq.rules(rng.choice(real))
            if r:
                break
        # Its vtable is the constructor's, which the tests leave.
        if r:
            data[4:size] = bytes(r[0][4:])
    elif real and tag == "LEAD":
        r = None
        for _ in range(8):
            r = real_biq.leader(rng.choice(real))
            if r:
                break
        # Its own arrays, as its reader allocates them (but in the edge
        # states, below, the record's other fields its own all the same).
        if r:
            data[:size] = bytes(r[0])
        if r and edge is None:
            units, techs = r[1], r[2]
            data.pack_into("<I", 0x34, place_bytes(lay, st, units) if units else 0)
            data.pack_into("<I", 0x3C, place_bytes(lay, st, techs) if techs else 0)
            return data
    # A record of real_biq.MAPPED as its reader leaves a real one, its
    # arrays below: in the edge states their own counts, else the record's.
    elif real and tag in real_biq.MAPPED:
        g = None
        for _ in range(8):
            g = real_biq.mapped(tag, rng.choice(real))
            if g:
                break
        if g:
            data[:size] = bytes(g[0])
            if edge is None or not arrays:
                for (ptr, cnt, elem), ints in zip(arrays, g[1]):
                    data.pack_into("<I", ptr, place_bytes(lay, st, struct.pack(f"<{len(ints)}i", *ints))
                                   if ints else 0)
                return data
    counts = {}
    for ptr, cnt, elem in arrays:
        # As many as the count, as the readers allocate them, or none for a
        # count of 0, where the readers allocate none (leader.cpp's
        # counted; a count without its array is a failed allocation's, which
        # the reader then writes through: the game would crash).
        # GAME's two arrays share a count. Drawing it twice can leave the
        # first allocation shorter than the count the writer copies.
        if cnt not in counts:
            e = edge if edge is not None else rng.choices(range(KINDS["section-object"]), (3, 3, 3, 3, 1, 6))[0]
            counts[cnt] = e, [0, 1, 3, 2, 4, rng.randrange(1, 4)][e]
        e, n = counts[cnt]
        a = array(lay, st, n, elem, rng=rng) if n else 0
        data.pack_into("<I", ptr, a)
        data.pack_into("<I", cnt, n)
    return data


def scenario_object(rng: random.Random, lay, st, edge: int | None, ctx: dict | None = None) -> int:
    """The scenario object: its sections' arrays from none to a few
    records, and the version of VERSIONS[edge], which it tells `ctx`."""
    s = SCENARIO
    # First, while the region has room for it in one piece.
    obj = lay.place(s.size, 0)
    data = Sparse(s.size)
    major, minor = VERSIONS[edge] if edge is not None else rng.choice(VERSIONS) if rng.random() < 0.8 else \
        (rng.randrange(2, 13), rng.randrange(100))
    # Its VER# object a real scenario's (its title and description, which
    # a save writes), of the version chosen.
    ver = real_biq.records(rng, "VER#", 1)
    if ver:
        at = IN_SCENARIO["version"]
        data[at:at + real_biq.SIMPLE["VER#"]] = ver[0]
    s.set(data, "major", major)
    s.set(data, "minor", minor)
    if ctx is not None:
        ctx["scenario-version"] = version(major, minor)
    cultures = None
    for name, (count, field, size, cookie) in SECTIONS.items():
        r = rng.random()
        n = 0 if r < 0.2 else rng.randrange(1, 4)
        a = 0 if r < 0.1 or name == "worker_job" else array(lay, st, n, size, cookie)
        if name == "worker_job":
            # TFRM's array is never smaller than the 13 jobs the reset makes
            # and its reader resizes to at the least, its count 13 (bic.md);
            # a file of more than 13 it reads into that array, with room for
            # TOO_MANY's.
            n = 13
            a = array(lay, st, TOO_MANY[name], size, cookie)
        # No count without its array: the resize allocates the array for its
        # count unchecked, so only a failed allocation leaves one, on which
        # the game crashes first.
        s.set(data, count, n)
        s.set(data, field, a)
        # Records of a section whose memory is its file's fields:
        # conquests.biq's, as a reading before left them (the culture's
        # lowest ratio searches them, the games' 0 or 33).
        pool = real_biq.first_file_records(SIMPLE_TAGS[name]) if name in SIMPLE_TAGS else []
        recs = [real_biq.memory(SIMPLE_TAGS[name], rng.choice(pool)) for _ in range(n)] if a and n and pool else None
        if recs:
            st.write(a, b"".join(recs))
        if name == "culture":
            cultures = recs
        # A record's own arrays (a city's buildings, a leader's start units
        # and techs), which the reader's destructors of the old records
        # free: none, or those that a reading allocated, with their counts.
        if a and name in OBJECTS and OBJECTS[name][1]:
            for i in range(n):
                for ptr, cnt, elem in OBJECTS[name][1]:
                    k = rng.randrange(4)
                    at = a + size * i
                    st.write(at + ptr, (array(lay, st, k, elem) if k or rng.random() < 0.5 else 0).to_bytes(4, "little"))
                    st.write(at + cnt, k.to_bytes(4, "little"))
    # The lowest ratio of the cultures and its record, as the reading of
    # the whole section left them (conquests.biq's lowest, the games' 33),
    # its record one of those here; or none (-1), as the reset leaves it,
    # now and then.
    if cultures and rng.random() < 0.7:
        pool = real_biq.first_file_records("CULT")
        lowest = min(struct.unpack_from("<i", real_biq.memory("CULT", r), CULTURE_RATIO)[0] for r in pool)
        s.set(data, "lowest_culture_ratio_index", rng.randrange(len(cultures)))
        s.set(data, "lowest_culture_ratio", lowest)
    else:
        s.set(data, "lowest_culture_ratio_index", -1)
        s.set(data, "lowest_culture_ratio", 0)
    # The other sections' arrays, which a load's resizes free: none, as the
    # reset leaves them (the sections above have the old arrays).
    for tag, (count_off, array_off) in OTHER_ARRAYS.items():
        data.pack_into("<i", count_off, 0)
        data.pack_into("<I", array_off, 0)
    # Whether the version is before 12.03, which the loader sets from it
    # (scenario.h's old_format) before the sections' readers.
    data[OLD_FORMAT] = int(version(major, minor) < 12.03)
    # The RULE object a real scenario's (but its vtable, the constructor's),
    # which a save writes; its arrays, which its reader's reset frees: none
    # (the constructor's) or those of a reading before, with their counts.
    recs = real_biq.file_records("RULE")
    for _ in range(8 if recs else 0):
        r = real_biq.rules(rng.choice(recs))
        if r:
            data[RULES + 4:RULES + OBJECTS["rules"][0]] = bytes(r[0][4:])
            break
    for ptr, cnt, elem in OBJECTS["rules"][1]:
        n = rng.randrange(4)
        a = array(lay, st, n, elem) if n or rng.random() < 0.5 else 0
        data.pack_into("<I", RULES + ptr, a)
        data.pack_into("<i", RULES + cnt, n)
    # The GAME object's two arrays of its playable civilisations, which
    # the resize frees: none, or those of a reading, of its count.
    game = IN_SCENARIO["game"]
    n = rng.randrange(4)
    for ptr, cnt, elem in OBJECTS["game"][1]:
        a = array(lay, st, n, elem, rng=rng) if n or rng.random() < 0.5 else 0
        data.pack_into("<I", game + ptr, a)
        data.pack_into("<i", game + cnt, n)
    st.write(obj, data)
    return obj


def file_object(rng: random.Random, n: int) -> bytes:
    """n bytes of a file: random, with dwords of 0 and -1 now and then, as
    pointers and ids are in the game (world.random_object's, but all of
    them, as the file has them)."""
    data = bytearray(rng.randbytes(n))
    for o in range(0, n - 3, 4):
        r = rng.random()
        if r < 0.2:
            data[o:o + 4] = (0 if r < 0.1 else 0xFFFFFFFF).to_bytes(4, "little")
    return bytes(data)


def record_bytes(rng: random.Random, fmt: list, counts: dict[str, int]) -> list[bytes]:
    """The fields of a record of the format, as the file has them, each
    array of its count's elements (a negative one or more than 0x100 has
    none in the file: the reader cannot allocate it)."""
    out = []
    for item in fmt:
        if item[0] == "b":
            out.append(file_object(rng, item[1]))
        elif item[0] == "i":
            out.append(dword(rng).to_bytes(4, "little"))
        elif item[0] == "n":
            out.append((counts[item[1]] & M32).to_bytes(4, "little"))
        else:
            n = counts[item[1]]
            out.append(rng.randbytes(item[2] * n) if 0 < n <= 0x100 else b"")
    return out


def record_file(rng: random.Random, name: str, edge: int | None, small: bool = False) -> tuple[bytes, int]:
    """A record of `name`'s format with its length before it and bytes after
    it, and how many of them the file has: in the edge states each length of
    LENGTH_EDGES, then a cut at each field, with each count of COUNT_EDGES
    (with `small`, as a section's records have them, a few)."""
    fmt = FORMATS[name]
    # In the format's order: a set's order of strings changes from one
    # process to the next (PYTHONHASHSEED), and with it which count each
    # random number went to, so that no two runs had the same states.
    keys = list(dict.fromkeys(item[1] for item in fmt if item[0] == "n"))
    if small:
        counts = {k: rng.randrange(4) for k in keys}
    else:
        edges = CLAMPED_COUNT_EDGES if name == "rules" else COUNT_EDGES
        if edge is not None:
            counts = {k: edges[(edge // 2 + i) % len(edges)] for i, k in enumerate(sorted(keys))}
        else:
            counts = {k: rng.choice(edges) if rng.random() < 0.2 else rng.randrange(4) for k in keys}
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
        # Not inside a count: a read of part of it keeps the bytes of the
        # count before it above those it read, a count that no file has.
        at = 0
        for item, field in zip(fmt, fields):
            if item[0] == "n" and at < have < at + len(field):
                have = at
            at += len(field)
    else:
        # The length cut at a field: what is left is short of it. A reader
        # skips a field of bytes that the rest of the length cannot hold
        # and reads the next fields from its bytes, so that a cut inside one
        # before a count reads the count from the file's other bytes, which
        # it then allocates for unchecked: old files' records are shorter at
        # a field, and the cuts inside one are of those with no count after.
        k = (e - len(LENGTH_EDGES)) % len(fmt)
        inside = rng.randrange(len(fields[k])) if fields[k] else 0
        if any(item[0] == "n" for item in fmt[k + 1:]):
            inside = 0
        length = len(b"".join(fields[:k])) + inside
        have = len(full)
    # All of the record and the bytes after it, of which the file has
    # `have`: a section's record before its last has all its fields, where
    # the file goes on after it.
    body = full + rng.randbytes(0x20)
    return length.to_bytes(4, "little") + body, 4 + min(have, len(body))


def version(major: int, minor: int) -> float:
    """The scenario's version as the readers compare it: the minor
    unsigned, the major signed."""
    return minor * 0.01 + (major - (1 << 32) if major & 1 << 31 else major)


def section_file(rng: random.Random, name: str, edge: int | None, scenario: float | None = None) -> bytes:
    """A section: its tag, a count of SECTION_COUNT_EDGES and as many
    records. Each but the last ends where its length says, so that the next
    one starts there: a record cut short or extended is one of a shorter or
    longer length, rather than bytes that its next would start inside. A
    file older than its reader's fix-ups (`scenario`, the version, below
    FIXED_UP) has the expected count, which those versions' editors wrote:
    the fix-ups set fields of each record the game expects, through the
    array of as many as the file has."""
    e = edge % len(SECTION_COUNT_EDGES) if edge is not None else 0 if rng.random() < 0.6 else \
        rng.randrange(len(SECTION_COUNT_EDGES))
    # A version at a fix-up's bound, in single precision, can be either side.
    if scenario is not None and name in FIXED_UP and scenario < FIXED_UP[name] + 0.01:
        e = 0
    expected = EXPECTED[name]
    v = SECTION_COUNT_EDGES[e]
    n = expected if v == "expected" else expected + 1 if v == "more" else \
        TOO_MANY.get(name, expected + 2) if v == "too-many" else v
    out = TAGS[name] + (n & M32).to_bytes(4, "little")
    count = min(n, 16)
    whole = True
    for i in range(count):
        rec, have = record_file(rng, name, None if rng.random() < 0.8 else (edge or 0) + i, small=True)
        end = 4 + int.from_bytes(rec[:4], "little")
        out += rec[:have] if i == count - 1 else (rec + rng.randbytes(max(0, end - len(rec))))[:end]
        whole = have >= end
    # Bytes after the section, but not after a file that ends inside its
    # last record, whose reads past it would take its counts from them.
    tail = rng.randbytes(8)
    return out + tail if whole else out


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


def value(rng: random.Random, lay, st, w: files.World | None, text: str, edge: int | None,
          ctx: dict | None = None) -> int:
    """A value of one of KINDS (`text` with its parameters); `ctx` tells a
    section's file the version of the state's scenario."""
    ctx = {} if ctx is None else ctx
    base, _, param = text.partition(":")
    # The readers and the resize functions allocate their arrays
    # unchecked: the game would crash where an allocation failed.
    if base in ("section-file", "section-count", "section-scenario"):
        ctx["allocations-hold"] = True
    if base == "biq-record":
        return biq_record(rng, lay, st, param, edge)
    if base == "biq-records":
        return biq_records(rng, lay, st, param)
    if base == "biq-reset":
        return reset_record(lay, st, param)
    if base == "section-object":
        # The scenario's own objects are where the game has them, in a
        # scenario (as its loader passes them).
        if param in IN_SCENARIO:
            obj = scenario_object(rng, lay, st, None, ctx)
            st.write(obj + IN_SCENARIO[param], record_object_bytes(rng, lay, st, param, edge))
            return obj + IN_SCENARIO[param]
        return record_object(rng, lay, st, param, edge)
    if base == "section-scenario":
        return scenario_object(rng, lay, st, edge, ctx)
    if base == "section-version":
        v = FLOAT_VERSIONS[edge] if edge is not None else rng.choice(FLOAT_VERSIONS)
        return struct.unpack("<I", struct.pack("<f", v))[0]
    if base == "section-file":
        name, _, section = param.partition(":")
        if section:
            data = section_file(rng, name, edge, ctx.get("scenario-version"))
        else:
            rec, have = record_file(rng, name, edge)
            data = rec[:have]
        return files.read_stream(rng, lay, st, w, data)
    if base == "section-labels":
        return labels(rng, lay, st)
    if base == "section-count":
        return COUNTS[edge] if edge is not None else rng.randrange(7) if rng.random() < 0.9 else rng.choice(COUNTS)
    raise ValueError(text)
