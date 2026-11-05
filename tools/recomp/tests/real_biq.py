"""The records of the real scenarios: the install's conquests.biq and its
scenarios' BIQ files, read at test time (as the corpus of the dcl, text,
flc and pcx tests is), never kept in the checkout. The generators take them
as the base of the records they make (README.md, "Reachable states"): a
record of a real scenario is one the game reads, and an edge case varies it
within what the game's readers or the editor give (data/limits.toml).

docs/re/bic.md, "The file" and "Sections": each section is its tag, a count
and as many records, each its length and its fields as the file has them;
in memory a record of most sections holds the fields as in the file after
a dword of the bytes its reader left unread (0 for a whole record). FLAV's
records are nested and have no length, so the reading skips to the next
section's tag after it.

`load(game_dir)` reads them once, before the tester's workers fork
(gen_overrides.generate); the generators then use `records`, `memory` and
`file_records`, which give nothing where the install has no BIQ files (the
generators keep their own records then).
"""

from __future__ import annotations

import functools
import glob
import importlib.util
import os
import random
import struct

# The sections whose records in memory are the file's fields after the
# unread dword (bic.md's table, Left at 0x00), by their record's size.
SIMPLE = {"BLDG": 0x110, "CTZN": 0x80, "CULT": 0x5C, "DIFF": 0x7C, "ERAS": 0x10C, "ESPN": 0xEC, "EXPR": 0x2C,
          "GOOD": 0x5C, "TECH": 0x74, "TFRM": 0x74, "WSIZ": 0x54, "VER#": 0x2D4}
# Every section's tag, for the skip after FLAV.
TAGS = (b"VER#", b"BLDG", b"CTZN", b"CULT", b"DIFF", b"ERAS", b"ESPN", b"EXPR", b"GOOD", b"GOVT", b"RULE", b"PRTO", b"RACE",
        b"TECH", b"TFRM", b"TERR", b"WSIZ", b"FLAV", b"WCHR", b"WMAP", b"TILE", b"CONT", b"SLOC", b"CITY", b"UNIT",
        b"CLNY", b"GAME", b"LEAD")

_files: dict[str, list[bytes]] = {}
# Each file's count of records of each section it has.
_counts: dict[str, list[int]] = {}
# The first file's (conquests.biq's) records alone, by section.
_first: dict[str, list[bytes]] = {}
# Each file's (PRTO records, base types).
_unit_counts: list[tuple[int, int]] = []
_loaded: str | None = None


def _explode():
    path = os.path.join(os.path.dirname(__file__), "..", "..", "tests", "savediff.py")
    spec = importlib.util.spec_from_file_location("savediff", path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod.explode


def parse(data: bytes) -> dict[str, list[bytes]]:
    """A BIQ file's records by section: each record's fields, without its
    length, as far as the sections that have lengths go."""
    out: dict[str, list[bytes]] = {}
    o = 4 if data[:4] in (b"BICX", b"BIC ", b"BICQ") else 0
    while o + 8 <= len(data):
        tag = data[o:o + 4]
        if tag not in TAGS:
            break
        n = struct.unpack_from("<i", data, o + 4)[0]
        o += 8
        if tag == b"FLAV":
            nxt = [data.find(t, o) for t in TAGS if t != b"FLAV"]
            nxt = [x for x in nxt if x > 0]
            if not nxt:
                break
            o = min(nxt)
            continue
        recs = out.setdefault(tag.decode(), [])
        for _ in range(max(n, 0)):
            if o + 4 > len(data):
                return out
            length = struct.unpack_from("<i", data, o)[0]
            if length < 0 or o + 4 + length > len(data):
                return out
            recs.append(data[o + 4:o + 4 + length])
            o += 4 + length
    return out


def load(game_dir: str):
    """Reads the install's BIQ files once (conquests.biq first, then the
    scenarios'), each exploded where the game compressed it."""
    global _loaded
    if _loaded == game_dir:
        return
    _loaded = game_dir
    _files.clear()
    _first.clear()
    _counts.clear()
    field_values.cache_clear()
    nested_values.cache_clear()
    explode = None
    conquests = os.path.join(game_dir, "Conquests")
    paths = [os.path.join(conquests, "conquests.biq")] + sorted(glob.glob(os.path.join(conquests, "Scenarios", "*.biq")))
    for path in paths:
        try:
            with open(path, "rb") as f:
                raw = f.read()
        except OSError:
            continue
        if raw[:1] == b"\0" and raw[1:2] in (b"\4", b"\5", b"\6"):
            explode = explode or _explode()
            try:
                raw = explode(raw)
            except ValueError:
                continue
        parsed = parse(raw)
        if not _first:
            _first.update(parsed)
        for tag, recs in parsed.items():
            _files.setdefault(tag, []).extend(recs)
            _counts.setdefault(tag, []).append(len(recs))
        # The file's unit types and its base types among them, those whose
        # base_type (0xa0 in memory, 0x9c in the record) is -1.
        prto = parsed.get("PRTO", [])
        if prto:
            bases = sum(1 for r in prto if len(r) >= 0xA0 and struct.unpack_from("<i", r, 0x9C)[0] == -1)
            _unit_counts.append((len(prto), bases))


def file_records(tag: str) -> list[bytes]:
    """The real scenarios' records of the section, as the file has them."""
    return _files.get(tag, [])


def unit_counts() -> list[tuple[int, int]]:
    """Each real scenario file's count of PRTO records and of its base types
    among them (bic.md, base_unit_type_count)."""
    return list(_unit_counts)


def counts(tag: str) -> list[int]:
    """Each real scenario file's count of records of the section."""
    return _counts.get(tag, [])


def memory(tag: str, body: bytes) -> bytes:
    """A record of a SIMPLE section as its reader leaves it in memory: the
    unread dword (0 for a whole record) and the fields."""
    size = SIMPLE[tag]
    fields = body[:size - 4]
    return struct.pack("<I", max(len(body) - (size - 4), 0)) + fields + bytes(size - 4 - len(fields))


def records(rng: random.Random, tag: str, n: int) -> list[bytes] | None:
    """n records of a SIMPLE section in memory, each drawn from the real
    scenarios', or None where the install has none."""
    recs = file_records(tag)
    if not recs:
        return None
    return [memory(tag, rng.choice(recs)) for _ in range(n)]


# The RULE object (biq/game_rules.h): its fields as in the file, but for
# the two counts, which the file has before their arrays and the object
# among its dwords (spaceship_part_count at 0xc4, culture_level_count at
# 0x118); the arrays are new[]'s, which the object points to.
RULES_SIZE, RULES_PARTS, RULES_PART_COUNT, RULES_NAMES, RULES_NAME_COUNT = 0x138, 0x68, 0xC4, 0x110, 0x118


def rules(body: bytes) -> tuple[bytearray, list[int], bytes] | None:
    """A RULE record's object (its vtable 0, its arrays' pointers 0 for the
    caller to set), its spaceship parts and its culture levels' names, or
    None for a record shorter than its fields."""
    try:
        parts_n = struct.unpack_from("<i", body, 0x60)[0]
        o = 0x64
        parts = list(struct.unpack_from(f"<{parts_n}i", body, o))
        o += 4 * parts_n
        ints = list(struct.unpack_from("<33i", body, o))
        o += 4 * 33
        levels = body[o:o + 28]
        o += 28
        names_n = struct.unpack_from("<i", body, o)[0]
        o += 4
        names = body[o:o + 0x40 * names_n]
        o += 0x40 * names_n
        tail = list(struct.unpack_from("<8i", body, o))
    except struct.error:
        return None
    if len(names) != 0x40 * names_n:
        return None
    data = bytearray(RULES_SIZE)
    data[8:0x68] = body[:0x60]
    dwords = ints[:22] + [parts_n] + ints[22:]
    struct.pack_into("<34i", data, 0x6C, *dwords)
    data[0xF4:0xF4 + 28] = levels
    struct.pack_into("<i", data, RULES_NAMES + 4, tail[0])
    struct.pack_into("<i", data, RULES_NAME_COUNT, names_n)
    struct.pack_into("<7i", data, RULES_NAME_COUNT + 4, *tail[1:])
    return data, parts, names


# A LEAD record (biq/leader.h): the file's fields, but for its two arrays,
# which the object points to (start_units 0x34, start_techs 0x3c), and their
# counts, among its dwords (0x54, 0x50).
LEADER_SIZE = 0x6C


def leader(body: bytes) -> tuple[bytearray, bytes, bytes] | None:
    """A LEAD record's object (its arrays' pointers 0 for the caller), its
    start units (8 bytes each) and its start techs (4 each), or None for a
    record shorter than its fields."""
    try:
        custom, human = struct.unpack_from("<ii", body, 0)
        name = body[8:0x30]
        units_n = struct.unpack_from("<i", body, 0x30)[0]
        o = 0x34
        units = body[o:o + 8 * units_n]
        o += 8 * units_n
        gender, techs_n = struct.unpack_from("<ii", body, o)
        o += 8
        techs = body[o:o + 4 * techs_n]
        o += 4 * techs_n
        difficulty, era, cash, government, civ, color, skip, unknown_64 = struct.unpack_from("<8i", body, o)
        o += 32
        embassies = body[o:o + 1]
    except struct.error:
        return None
    if len(units) != 8 * units_n or len(techs) != 4 * techs_n or not embassies:
        return None
    data = bytearray(LEADER_SIZE)
    struct.pack_into("<Iii", data, 0, 0, custom, human)
    data[0x0C:0x34] = name
    struct.pack_into("<i", data, 0x38, gender)
    struct.pack_into("<10i", data, 0x40, difficulty, era, cash, government, techs_n, units_n, civ, color,
                     skip, unknown_64)
    data[0x68] = embassies[0]
    return data, units, techs


# A PRTO record (biq/unit_type.h): its fields as in the file from 0x4 to
# its first list (but for padding at 0xCE), each list's first dword and count, then its ints; the
# enslaved unit between the lists, and the last fields (a byte, then three
# dwords) at 0x128.
UNIT_TYPE_SIZE, UNIT_TYPE_FIELDS, UNIT_TYPE_LISTS, UNIT_TYPE_ENSLAVE = 0x138, 0xDC, (0xDC, 0xF8, 0x110), 0xF4


def unit_type(body: bytes) -> tuple[bytearray, list[int]] | None:
    """A PRTO record's memory as its reader leaves it, but its lists'
    vectors, and each list's first dword; None for a record of another
    shape."""
    m = bytearray(UNIT_TYPE_SIZE)
    # The fields but the two bytes of padding after ignore_movement_cost.
    at = UNIT_TYPE_FIELDS - 6
    if len(body) < at:
        return None
    m[4:0xCE] = body[:0xCA]
    m[0xD0:UNIT_TYPE_FIELDS] = body[0xCA:at]
    # The reader's cost in tens for a record of an older cost format.
    cost, fmt = struct.unpack_from("<i", m, 0x54)[0], struct.unpack_from("<i", m, 0xD4)[0]
    if fmt < 7:
        struct.pack_into("<i", m, 0x54, (cost * 10 + (1 << 31)) % (1 << 32) - (1 << 31))
    struct.pack_into("<i", m, 0xD4, 7)
    firsts = []
    for i in range(3):
        if len(body) < at + 8:
            return None
        u0, n = struct.unpack_from("<iI", body, at)
        at += 8 + 4 * n
        firsts.append(u0)
        if i == 0:
            if len(body) < at + 4:
                return None
            m[UNIT_TYPE_ENSLAVE:UNIT_TYPE_ENSLAVE + 4] = body[at:at + 4]
            at += 4
    if len(body) < at + 13:
        return None
    m[0x128] = body[at]
    m[0x12C:0x138] = body[at + 1:at + 13]
    return m, firsts


# The records whose memory is their file's fields in another order or
# with padding (biq/game_rules.h, biq/map_objects.h): each one's size and
# its fields' places in the object in the file's order, ("count", at) for
# the count of its arrays' ints and ("array", at) for an array of them,
# which the object points to at `at`. GAME is of the newer format.
MAPPED = {
    "GAME": (0x3100, [(0x00, 8), ("count", 0x10), ("array", 0x08), (0x14, 0x30), (0x44, 0x38), (0xB4, 0x1450),
                      ("array", 0x0C), (0x7C, 0x30), (0xB0, 4), (0x1A72, 1), (0x1504, 0x500), (0x1A04, 0x64),
                      (0x1A68, 4), (0x1A73, 0x104), (0x1B77, 1), (0x1B78, 0x18), (0x1B94, 4), (0x1B98, 0x104),
                      (0x1A6C, 4), (0x1A70, 1), (0xAC, 4), (0x1A71, 1), (0x1C9C, 1), (0x1B90, 4), (0x1CA0, 4),
                      (0x30F4, 0xC)]),
    "CITY": (0x48, [(0x00, 0x1A), (0x1C, 4), ("count", 0x28), ("array", 0x20), (0x24, 4), (0x2C, 0x1C)]),
    "UNIT": (0x7C, [(0x00, 0x75), (0x78, 4)]),
    "CLNY": (0x14, [(0x00, 0x14)]),
    "SLOC": (0x10, [(0x00, 0x10)]),
}
# A GAME record of before the multiplayer times ends before them: the
# reset's stay.
GAME_MP_TIMES = (0x30F4, (24, 3, 1))


def mapped(tag: str, body: bytes) -> tuple[bytearray, list[list[int]]] | None:
    """A record of MAPPED as its reader leaves it, but for its arrays'
    pointers, and the arrays' ints; None for a record of another shape."""
    size, fields = MAPPED[tag]
    m = bytearray(size)
    at, n, arrays = 0, 0, []
    for kind, off in ((f[0], f[1]) if isinstance(f[0], str) else (None, f) for f in fields):
        if kind == "count":
            if len(body) < at + 4:
                return None
            n = struct.unpack_from("<i", body, at)[0]
            if not 0 <= n <= 0x100:
                return None
            struct.pack_into("<i", m, off, n)
            at += 4
        elif kind == "array":
            if len(body) < at + 4 * n:
                return None
            arrays.append(list(struct.unpack_from(f"<{n}i", body, at)))
            at += 4 * n
        else:
            start, length = off
            if tag == "GAME" and start == GAME_MP_TIMES[0] and at == len(body):
                struct.pack_into("<3i", m, start, *GAME_MP_TIMES[1])
                break
            if len(body) < at + length:
                return None
            m[start:start + length] = body[at:at + length]
            at += length
    return (m, arrays) if at == len(body) else None


# A RACE record (biq/civilization.h): its lists of names, each after its
# count (city names of 24 bytes, leaders' of 32), the texts from 0x1c to
# 0x90c, then its numbers in the file's order (the lists' counts are among
# the object's dwords, not the file's).
CIVILIZATION_SIZE = 0x974
CIVILIZATION_FIELDS = [("list", 24), ("list", 32), (0x1C, 0x8F0), (0x90C, 0x1C), (0x930, 8), (0x938, 0x10),
                       (0x948, 0x1C), (0x964, 4), (0x968, 4), ("list", 32)]


def government(body: bytes) -> tuple[bytearray, bytes] | None:
    """A GOVT record's fields and its relations, without host pointers."""
    m = bytearray(0x1E8)
    at = 0
    for off, size in ((0x0C, 0x18), (0x2C, 0x160), (0x18C, 0x10)):
        if len(body) < at + size:
            return None
        m[off:off + size] = body[at:at + size]
        at += size
    if len(body) < at + 4:
        return None
    n = struct.unpack_from("<i", body, at)[0]
    if not 0 <= n <= 0x100 or len(body) < at + 4 + 12 * n:
        return None
    struct.pack_into("<i", m, 0x1B0, n)
    at += 4
    relations = body[at:at + 12 * n]
    at += 12 * n
    for off, size in ((0x1A0, 0x10), (0x1B4, 0x1C), (0x1D0, 0x18), (0x24, 8)):
        if len(body) < at + size:
            return None
        m[off:off + size] = body[at:at + size]
        at += size
    return m, relations


def civilization(body: bytes) -> tuple[bytearray, list[bytes]] | None:
    """A RACE record as its reader leaves it, but for its lists, whose
    names it gives; None for a record of another shape."""
    m = bytearray(CIVILIZATION_SIZE)
    at, lists = 0, []
    for kind, n in CIVILIZATION_FIELDS:
        if kind == "list":
            if len(body) < at + 4:
                return None
            count = struct.unpack_from("<i", body, at)[0]
            if not 0 <= count <= 0x400 or len(body) < at + 4 + count * n:
                return None
            lists.append(body[at + 4:at + 4 + count * n])
            at += 4 + count * n
        else:
            if len(body) < at + n:
                return None
            m[kind:kind + n] = body[at:at + n]
            at += n
    if at != len(body):
        return None
    # The reader's flavours from an older format's traits.
    traits, fmt = struct.unpack_from("<I", m, 0x948)[0], struct.unpack_from("<i", m, 0x964)[0]
    if fmt == 0:
        if traits & 0x7F00:
            flavours = struct.unpack_from("<I", m, 0x960)[0] | (traits >> 8 & 0x7F)
            struct.pack_into("<I", m, 0x948, traits & ~0x7F00)
            struct.pack_into("<I", m, 0x960, flavours)
        struct.pack_into("<i", m, 0x964, 3)
    return m, lists


# A TERR record (biq/terrain.h): its resources' count and bits, then its
# fields in the file's order (a dword that nothing keeps before the flags).
TERRAIN_SIZE = 0xF0
TERRAIN_FIELDS = [(0x0C, 0x40), (0x4C, 0x14), (0x64, 0xC), (0x70, 8), (0x78, 8), (0x80, 4), (0x84, 1), (0x88, 0x20),
                  (0xA8, 0x40), (None, 4), (0xE8, 4), (0xEC, 4)]


def terrain(body: bytes) -> tuple[bytearray, bytes] | None:
    """A TERR record of the current format as its reader leaves it, but
    for its resources' bits, which it gives; None for another shape."""
    m = bytearray(TERRAIN_SIZE)
    if len(body) < 4:
        return None
    n = struct.unpack_from("<i", body)[0]
    if not 0 <= n <= 0x100:
        return None
    struct.pack_into("<i", m, 0x60, n)
    at = 4 + (n + 7 >> 3)
    bits = body[4:at]
    for off, size in TERRAIN_FIELDS:
        if len(body) < at + size:
            return None
        if off is not None:
            m[off:off + size] = body[at:at + size]
        at += size
    return (m, bits) if at == len(body) else None


def game_setup(body: bytes) -> tuple[bytearray, list[int], list[int]] | None:
    """A GAME record's object (mapped()) and its two arrays."""
    r = mapped("GAME", body)
    return (r[0], *r[1]) if r else None


def first_file_records(tag: str) -> list[bytes]:
    """The section's records of the first file read (conquests.biq), as a
    scenario's own array of them."""
    return _first.get(tag, [])


def _mapped_spans(tag: str) -> list[tuple[int, int]]:
    return [(f[1], 4) if f[0] == "count" else f for f in MAPPED[tag][1] if f[0] != "array"]


# Each section's records as their readers leave them in memory, and the
# spans of a record that the decoder sets (not the vectors and pointers it
# leaves to its caller).
DECODED = {
    **{tag: (lambda body, tag=tag: memory(tag, body), [(0, size)]) for tag, size in SIMPLE.items() if tag != "VER#"},
    "GOVT": (lambda body: (government(body) or (None,))[0],
             [(0x0C, 0x18), (0x24, 8), (0x2C, 0x160), (0x18C, 0x10), (0x1A0, 0x10), (0x1B0, 4), (0x1B4, 0x1C),
              (0x1D0, 0x18)]),
    "LEAD": (lambda body: (leader(body) or (None,))[0], [(0x04, 8), (0x0C, 0x28), (0x38, 4), (0x40, 0x28), (0x68, 1)]),
    "PRTO": (lambda body: (unit_type(body) or (None,))[0],
             [(0x04, 0xCA), (0xD0, UNIT_TYPE_FIELDS - 0xD0), (UNIT_TYPE_ENSLAVE, 4), (0x128, 1), (0x12C, 0xC)]),
    "RACE": (lambda body: (civilization(body) or (None,))[0], [f for f in CIVILIZATION_FIELDS if f[0] != "list"]),
    "TERR": (lambda body: (terrain(body) or (None,))[0],
             [(0x60, 4)] + [f for f in TERRAIN_FIELDS if f[0] is not None]),
    **{tag: (lambda body, tag=tag: (mapped(tag, body) or (None,))[0], _mapped_spans(tag))
       for tag in ("CITY", "UNIT", "CLNY", "SLOC")},
}


@functools.cache
def field_values(tag: str, offset: int, size: int = 4, signed: bool = True) -> tuple[int, ...]:
    """The values that the real scenarios' records of the section hold in the
    field at `offset` (`size` bytes), as their reader leaves it in memory;
    none where the decoder does not set the field."""
    decode, spans = DECODED[tag]
    if not any(lo <= offset and offset + size <= lo + n for lo, n in spans):
        return ()
    out = []
    for body in file_records(tag):
        m = decode(body)
        if m is not None and offset + size <= len(m):
            out.append(int.from_bytes(m[offset:offset + size], "little", signed=signed))
    return tuple(out)


def field_value(rng: random.Random, tag: str, offset: int, size: int = 4, signed: bool = True,
                default: int | None = None) -> int:
    """A value of the field that a real scenario's record of the section
    holds (field_values), or `default` where the install has none."""
    values = field_values(tag, offset, size, signed)
    if not values:
        if default is None:
            raise ValueError(f"no {tag} records in the install for the field at {offset:#x}")
        return default
    return rng.choice(values)


# The arrays that a section's records point to, by the record's base of
# their elements: the section, the decoder's part that holds them and an
# element's size.
NESTED = {"scenario.leaders[].start_units[]": ("LEAD", leader, 1, 8),
          "scenario.leaders[].start_techs[]": ("LEAD", leader, 2, 4)}


@functools.cache
def nested_values(key: str, offset: int, size: int = 4, signed: bool = True) -> tuple[int, ...]:
    """The values that the real scenarios' records hold in the field at
    `offset` of each element of the array `key` (NESTED)."""
    tag, decode, part, stride = NESTED[key]
    out = []
    for body in file_records(tag):
        r = decode(body)
        if r is None:
            continue
        data = r[part]
        out += [int.from_bytes(data[at + offset:at + offset + size], "little", signed=signed)
                for at in range(0, len(data) - stride + 1, stride)]
    return tuple(out)
