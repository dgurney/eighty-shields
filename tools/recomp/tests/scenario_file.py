"""The scenario file for the overrides suite's states (gen_overrides.py):
the scenario object that the loader and the load sequence read a file into,
their request masks, and BIQ files of the stdio world (files.py) with the
files of the default rules and conquests.mb (civ3/game/biq/scenario_file.cpp,
docs/re/bic.md, "The file" and "Loading and writing"); and the scenario that
the writer and its section writers write (civ3/game/biq/scenario_writer.cpp).

A file is the magic and sections in any order: those the loader reads
itself (VER#, GAME, GOOD, TECH, CTZN, EXPR, ERAS, CULT, SLOC, CLNY and CITY)
of records of their readers' formats (sections.py, biq.py, rules.py), and
those of other readers, which are stubs in these tests and read nothing, so
that the loader skips them by their records' lengths, with records of
random bytes, and sections of unknown tags. Each record ends where its
length says, as the loader finds the next section after the last record
its reader reads (the readers seek past what they do not read). VER# and
GAME have one record, which is all the loader reads of them (GAME's count
is 1 where the mask does not have it, which the loader skips by its count),
and a FLAV
section is there only where the mask does not have it: the loader reads
FLAV's tag before its reader, whose stub then leaves the stream inside it.
A CULT section of a file of a version before 4.00 has its 8 bytes more,
the version the file's last VER# leaves, or the scenario's.

A file ends after its last section, or inside a record or its length, but
never inside a section's tag and count: the loader would take what its
frame held before for the count, which the tester's two sides hold alike,
but which could make it loop for a long time.

Kinds (README.md, "overrides"):

- biqfile-scenario: the scenario (ecx), sections.py's with a version of
  sections.VERSIONS, the default rules' kind, the kind it loaded last and
  whether its last load worked, the file of the default rules (none
  mostly, or a file of the world), and its first human player around its
  LEAD records;
- biqfile-written: the scenario that the writer writes, sections.py's with
  the count of every section's records small, 0 or negative (the same for
  each in the edge states), the arrays of as many records of random bytes,
  with the arrays and lists of their own that GOVT, PRTO, RACE, TERR, CITY,
  LEAD and the RULE and GAME objects have, FLAV's object (biq.py's
  biq-flavors, as many flavours as its count), and the first human player
  among the LEAD records or -1;
- biqfile-mask: the request mask, five words: all, none, the default
  rules', a group's, and words of random bits;
- biqfile-title and biqfile-description (globals): the game's scenario's
  title and description, which the load sequence keeps across a load of
  the default rules, with a NUL or without one;
- biqfile-path: a BIQ file's name: of a few sections, of every kind of
  section, cut at a section's end or inside a record, of a major version
  the loader refuses, of a version before 4.00 with CULT sections, of its
  magic only, shorter than its magic, of a bad magic, without rules (named
  conquests.biq or not), named bic__in_.tmp, and a name no file has. The world's other files are
  mostly conquests.biq, civ3F.bix and the scenario's file of default rules,
  each a file of rules sections, and conquests.mb, with the sum of the
  file's data or another, or cut short.

The scenario in a saved game (civ3/game/biq/saved_scenario.cpp):

- biqfile-in-name and biqfile-out-name (globals): the pointers to the
  names of the temporary files, "bic__in_.tmp" and "bic__out.tmp", as the
  image's, and the world's file of that name: none, a file, a read-only
  one or a directory; now and then the world's mappings or views fail;
- biqfile-embedded: the scenario whose BIQ data a load copies out, of
  random bytes but its biq_size: 0, 1, the capacity of the file it goes to
  and one more (which the file cannot take), or with the sign bit;
- biqfile-data: as many bytes for it to copy (at most a large file's);
- biqfile-copy: where a save copies the file it wrote to, with room for
  as much as the file can hold and a little more (what the C runtime's
  buffer had of a write that filled the file, which ftell counts and the
  copy then takes from the bytes after the file's);
- biqfile-record-scenario: the scenario whose "BIC " record a save writes
  and a load reads, of random bytes but its DataIO's FOURCC, its default
  rules' kind, the kind it loaded last and whether that load worked, and
  its folder, a short name;
- biqfile-record: a "BIC " record (or one of another FOURCC), of the
  block's size or shorter, longer or empty, whose folder is the scenario's,
  the same but for its case, or another, with room after it.
"""

from __future__ import annotations

import random
import struct
import zlib

from . import biq, files, real_biq, rules, sections
from . import ranges as value_ranges
from .unit_queries import read32
from .harness import Sparse

M32 = 0xFFFFFFFF

# The scenario's fields that the code here uses (civ3/include/civ3/game/scenario.h).
RULES_KIND, DEFAULT_RULES_KIND, LOADED, RULES_FILE = 0x1C, 0x1D, 0x1E, 0x1F
FIRST_HUMAN_PLAYER, LEADER_COUNT, SECTIONS_LOADED = 0x86C, 0x8A4, 0x848
VERSION = 0x8CC
MAJOR, MINOR = VERSION + 0xC, VERSION + 0x10

MAGICS = [b"BIC ", b"BICX", b"BICQ"]
# The sections the loader reads itself, by their tags, with the format of
# their records; the mask's word and bit of every section.
INLINE = {b"GOOD": "resource", b"TECH": "TECH", b"CTZN": "CTZN", b"EXPR": "experience", b"ERAS": "era",
          b"CULT": "culture", b"SLOC": "start_location", b"CLNY": "colony", b"CITY": "city"}
BITS = {b"BLDG": (0, 0), b"CTZN": (0, 1), b"CULT": (0, 2), b"DIFF": (0, 3), b"ERAS": (0, 4), b"ESPN": (0, 5),
        b"EXPR": (0, 6), b"GOOD": (0, 7), b"GOVT": (0, 8), b"RULE": (0, 9), b"PRTO": (0, 10), b"RACE": (0, 11),
        b"TECH": (0, 12), b"TERR": (0, 13), b"TFRM": (0, 14), b"WSIZ": (0, 15), b"FLAV": (0, 16),
        b"CITY": (1, 0), b"CLNY": (1, 1), b"SLOC": (1, 2), b"UNIT": (1, 3), b"WMAP": (1, 4), b"CONT": (1, 5),
        b"TILE": (1, 6), b"WCHR": (1, 7), b"GAME": (2, 0), b"LEAD": (2, 1)}
# The rules' sections, at least one of which a file of default rules has,
# so that the sequence's load of them does not load the default rules
# again.
RULES = [t for t, (w, _) in BITS.items() if w == 0 and t != b"FLAV"]
# The mask of the load sequence's load of the default rules: every rules
# section and FLAV, and nothing else.
RULES_MASK = [M32, 0, 0, 0, 0]
STUBBED = [t for t in BITS if t not in INLINE and t not in (b"GAME", b"FLAV")]

# The masks of biqfile-mask's edge states.
MASKS = [[M32] * 5, [0] * 5, [M32, 0, 0, 0, 0], [M32, M32, M32, 0, 0], [0, M32, 0, 0, 0], [0, 0, M32, 0, 0],
         [0, 0, 0, 0, M32], [0x10000, 0, 0, 0, 0], None]
# The files of biqfile-path's edge states.
PATHS = ["few", "all", "cut-at-section", "cut-in-record", "bad-major", "old", "magic-only", "short", "bad-magic",
         "no-rules-default", "no-rules", "bic-in-tmp", "none"]
DEFAULT_FILES = [b"conquests.biq", b"civ3F.bix"]
# The bytes of a file past which no section is added.
BUDGET = 0x900
MB = b"conquests.mb"
NO_FILE = b"z.biq"
BIC_IN_TMP = b"bic__in_.tmp"
# The scenario's file of default rules: none, mostly, or one of the world.
RULES_FILES = [b"", b"", b"", b"r.bic", b"conquests.biq"]
# The scenario's own names of the main file, which the sequence takes the
# scenario's name from.
NAMES = [b"s.biq", b"d\\s.biq", b"s", b".biq", b"a.b.biq", b"S.BIQ"]

# The count and array of each section of an array of records that the
# writer writes, those whose counts sections.py's scenario leaves as random
# bytes (BLDG, CTZN, GOOD, GOVT, PRTO, RACE, TECH, TERR) and sections.py's,
# with the size of a record; the counts that biqfile-written's edge states
# give them all. The records of GOVT, PRTO, RACE, TERR, CITY and LEAD are
# those of their writes' own tests (WRITTEN_RECORDS), with their arrays and
# lists.
WRITTEN = {0x878: (0xBA4, 0x110), 0x880: (0xBA8, 0x80), 0x89C: (0x3CCC, 0x5C), 0x8A0: (0x3CD0, 0x1E8),
           0x8A8: (0x3CD8, 0x138), 0x8AC: (0x3CC8, 0x974), 0x8B4: (0x3E18, 0x74), 0x8BC: (0x3E20, 0xF0)} | {
    sections.SCENARIO.offset(count): (sections.SCENARIO.offset(field), size)
    for count, field, size, _ in sections.SECTIONS.values()}
WRITTEN_RECORDS = {0x8A0: lambda rng, lay, st: biq.government_bytes(rng, lay, st, None),
                   0x8A8: lambda rng, lay, st: rules.unit_type(rng, lay, st, None),
                   0x8AC: lambda rng, lay, st: biq.civilization_bytes(rng, lay, st, None),
                   0x8BC: lambda rng, lay, st: rules.terrain(rng, lay, st, None),
                   sections.SCENARIO.offset("city_count"):
                       lambda rng, lay, st: sections.record_object_bytes(rng, lay, st, "city", None),
                   LEADER_COUNT: lambda rng, lay, st: sections.record_object_bytes(rng, lay, st, "leader", None)}
# And the other sections' records, real scenarios' (real_biq) where the
# install has them.
for _at, _tag in ((0x878, "BLDG"), (0x880, "CTZN"), (0x89C, "GOOD"), (0x8B4, "TECH")):
    WRITTEN_RECORDS.setdefault(_at, lambda rng, lay, st, tag=_tag: (real_biq.records(rng, tag, 1) or
                                                                     [rng.randbytes(real_biq.SIMPLE[tag])])[0])
for _name, (_count, _, _, _) in sections.SECTIONS.items():
    WRITTEN_RECORDS.setdefault(sections.SCENARIO.offset(_count),
                               lambda rng, lay, st, name=_name: sections.record_object_bytes(rng, lay, st, name, None))
# The GAME and RULE objects, which the writer writes from the scenario, and
# the pointer to FLAV's.
GAME_OBJECT, RULES_OBJECT, FLAVORS = 0xBC8, 0x3CDC, 0x3E2C
# The counts of biqfile-written's edge states: none, one and a few records
# of every section (its tests' states are wide, gen_overrides.WIDE_KINDS);
# never negative, which no file's count the editor wrote is.
WRITTEN_COUNTS = [0, 1, 3, 2]

# The temporary files of a saved game's scenario, and what the world has of
# each in the edge states: none, a file, a read-only one, a directory.
TEMP_NAMES = {"biqfile-in-name": b"bic__in_.tmp", "biqfile-out-name": b"bic__out.tmp"}
TEMP_FILES = [None, files.ATTR_ARCHIVE, files.ATTR_ARCHIVE | files.ATTR_READONLY, files.ATTR_DIRECTORY]
# The capacity of bic__out.tmp's record at most: a roomy world's, which
# the copy has room for beside the writer's scenario.
OUT_CAP = files.ROOMY_CAP
# The scenario's biq_size in biqfile-embedded's edge states: of the capacity
# of the file it goes to, which "cap" and "over" stand for.
EMBEDDED_SIZES = [0, 1, "cap", "over", 0x80000000, M32]
# The fields of the scenario that its "BIC " record holds (DataIO's block,
# 0x124 to 0x32f) and that the code around it reads.
BIQ_SIZE, PATH, FILE, PATH_CHANGED, RECORD_END = 0x124, 0x128, 0x22C, 0x330, 0x333
BLOCK = FILE + 0x104 - BIQ_SIZE
PATHS_OF_RECORDS = [b"Conquests\\", b"Scenarios\\s\\", b""]
# The record's edge states: its block's size and FOURCC, and its folder.
RECORD_EDGES = [(BLOCK, True, "same"), (BLOCK, True, "case"), (BLOCK, True, "other"), (BLOCK - 1, True, "same"),
                (BLOCK + 4, True, "other"), (0, True, "same"), (BLOCK, False, "other")]

KINDS = {"biqfile-scenario": len(sections.VERSIONS), "biqfile-mask": len(MASKS), "biqfile-path": len(PATHS),
         "biqfile-title": 2, "biqfile-description": 2, "biqfile-written": len(WRITTEN_COUNTS),
         "biqfile-in-name": len(TEMP_FILES), "biqfile-out-name": len(TEMP_FILES),
         "biqfile-embedded": len(EMBEDDED_SIZES), "biqfile-data": 1, "biqfile-copy": 1,
         "biqfile-record-scenario": 3, "biqfile-record": len(RECORD_EDGES)}
# The order the kinds are made in: the scenario's version and the mask
# before the file, whose CULT and FLAV sections depend on them; the
# temporary files before the sizes that their files' capacity decides, and
# the scenario before its record.
ORDER = ["biqfile-scenario", "biqfile-written", "biqfile-mask", "biqfile-path", "biqfile-title",
         "biqfile-description", "biqfile-in-name", "biqfile-out-name", "biqfile-embedded", "biqfile-data",
         "biqfile-copy", "biqfile-record-scenario", "biqfile-record"]
# The kinds whose files are the stdio world's.
WORLD = {"biqfile-path", "biqfile-in-name", "biqfile-out-name"}


def d(v: int) -> bytes:
    return (v & M32).to_bytes(4, "little")


def f32(x: float) -> float:
    return struct.unpack("<f", struct.pack("<f", x))[0]


def version_value(major: int, minor: int) -> float:
    """The version as the loader computes it on the x87, with 53 bits:
    `minor` unsigned, times 0.01f, plus `major` signed."""
    signed = major - (1 << 32) if major & 0x80000000 else major
    return float(minor) * f32(0.01) + signed


def text(rng: random.Random, n: int, nul: bool = True) -> bytes:
    """A field of n bytes: a name and NULs, or without a NUL."""
    if not nul:
        return bytes(rng.choice(b"abcXYZ ") for _ in range(n))
    return biq.text(rng, n)


def record(rng: random.Random, fields: list[bytes], length: str = "whole") -> bytes:
    """A record of the fields: its length and as many bytes, its fields'
    (whole), cut at a field, or with bytes after them (longer)."""
    body = b"".join(fields)
    if length == "at-field":
        k = rng.randrange(len(fields) + 1)
        body = b"".join(fields[:k])
    elif length == "in-field" and any(0 < len(f) <= 4 for f in fields):
        # Inside a field of a word at most: a reader skips a wider field
        # (a name) that the record has too few bytes left for, and takes
        # what is left of it for the fields after, such as a city's count of
        # buildings, which it then allocates and fills (biq_city_read); no
        # version of the format leaves a name cut short.
        k = rng.choice([i for i, f in enumerate(fields) if 0 < len(f) <= 4])
        cut = sum(len(f) for f in fields[:k]) + (rng.randrange(len(fields[k])) if fields[k] else 0)
        body = body[:cut]
    elif length == "longer":
        body += rng.randbytes(rng.randrange(1, 9))
    return d(len(body)) + body


def length_kind(rng: random.Random) -> str:
    return rng.choices(("whole", "at-field", "in-field", "longer"), (6, 1, 1, 1))[0]


def inline_fields(rng: random.Random, fmt: str) -> list[bytes]:
    if fmt in ("TECH", "CTZN"):
        return biq.fields(rng, fmt, rng.choices(range(3), (6, 2, 1))[0])
    if fmt == "resource":
        return rules.resource_fields(rng)
    f = sections.FORMATS[fmt]
    keys = list(dict.fromkeys(item[1] for item in f if item[0] == "n"))
    return sections.record_bytes(rng, f, {k: rng.randrange(4) for k in keys})


class File:
    """A BIQ file being made: its bytes, where a cut may go, and the version
    its VER# sections leave, starting from the scenario's."""

    def __init__(self, rng: random.Random, version: tuple[int, int], mask: list[int]):
        self.rng = rng
        self.version = version
        self.mask = mask
        self.data = bytearray()
        self.sections: list[int] = []  # the ends of the sections
        self.records: list[tuple[int, int]] = []  # each record's span, length and all
        # Each VER# section's span and the version before it, by which a cut
        # gives back the version that the file's sections before it leave.
        self.versions: list[tuple[int, int, tuple[int, int]]] = []
        self.has_rules = False

    def section(self, tag: bytes, count: int, records: list[bytes], padded: bool = False):
        rng = self.rng
        self.data += tag
        if padded:
            self.data += rng.randbytes(8)
        self.data += d(count)
        for r in records:
            self.records.append((len(self.data), len(self.data) + len(r)))
            self.data += r
        self.sections.append(len(self.data))
        if tag in RULES:
            self.has_rules = True

    def add(self, tag: bytes):
        rng = self.rng
        # The data region holds the scenario and the world too.
        if len(self.data) > BUDGET:
            return
        if tag == b"VER#":
            self.add_version(rng.choice((12, 12, 11, 4, 3, 2)), rng.choice((8, 3, 2, 0, 99)))
            return
        if tag == b"GAME":
            # Cut before the search folders: whole, the record is 7 KiB,
            # which the data region has no room for beside the scenario (its
            # reader's tests have whole ones).
            fmt = sections.FORMATS["game"]
            fields = sections.record_bytes(rng, fmt, {"c": rng.randrange(4)})
            # Not longer than its fields: the reader would take the bytes
            # after them for the fields that follow, such as the count of
            # playable civilizations, which it allocates and fills.
            kind = length_kind(rng)
            rec = record(rng, fields[:rng.randrange(18)], "whole" if kind == "longer" else kind)
            # A skipped GAME section's count is its one record's, as the loader
            # walks it by the count.
            count = rng.choice((1, 1, 0, 2)) if self.mask[2] & 1 else 1
            self.section(tag, count, [rec])
            return
        n = rng.choices((0, 1, 2, 3, 4, M32), (1, 3, 3, 2, 2, 1))[0]
        if tag in (b"EXPR", b"ERAS") and rng.random() < 0.5:
            n = 4
        count = n if n != M32 else 0
        if tag in INLINE:
            recs = [record(rng, inline_fields(rng, INLINE[tag]), length_kind(rng)) for _ in range(count)]
        else:
            recs = [d(k) + rng.randbytes(k) for k in (rng.randrange(0x20) for _ in range(count))]
        padded = tag == b"CULT" and version_value(*self.version) < 4.0
        self.section(tag, n, recs, padded)

    def add_version(self, major: int, minor: int):
        rng = self.rng
        fields = [rng.randbytes(4), d(0), d(major), d(minor), text(rng, 0x280), text(rng, 0x40)]
        rec = record(rng, fields, rng.choices(("whole", "at-field", "longer"), (6, 2, 1))[0])
        # The fields its reader reads (biq::read_version), after its reset
        # to 12.8.
        left = int.from_bytes(rec[:4], "little")
        got = [12, 8]
        if left >= 4:
            left -= 4
            if left > 4:
                left -= 4
            if left >= 4:
                got[0] = major
                left -= 4
                if left >= 4:
                    got[1] = minor
        start, before = len(self.data), self.version
        self.version = (got[0], got[1])
        self.section(b"VER#", rng.choice((1, 1, 1, 0, 2)), [rec])
        self.versions.append((start, len(self.data), before))

    def cut(self, where: str):
        """The file cut after a section, or inside a record, past its
        length: the loader reads a record's length into a local and walks a
        section it skips by it unchecked, so a file that ends before the
        length's last byte has it take what its frame held there (as after
        a failed read, path())."""
        rng = self.rng
        records = [(lo, hi) for lo, hi in self.records if hi > lo + 4]
        if where == "section" and self.sections:
            del self.data[rng.choice(self.sections):]
        elif where == "record" and records:
            lo, hi = rng.choice(records)
            del self.data[rng.randrange(lo + 4, hi):]
        else:
            return
        # The version the sections before the cut leave; none known where
        # the cut is inside a VER# section, whose reader then keeps what
        # fread put of a field the file ends inside.
        end = len(self.data)
        for start, stop, before in reversed(self.versions):
            if stop <= end:
                break
            self.version = before
            if start < end:
                self.version = None
                break


def tags(rng: random.Random, mask: list[int], n: int) -> list[bytes]:
    """n sections' tags in any order: known ones mostly, now and then an
    unknown one; FLAV only where the mask does not have it."""
    known = [t for t in BITS if t != b"FLAV" or not mask[0] & 0x10000]
    out = []
    for _ in range(n):
        out.append(rng.choice(known) if rng.random() < 0.92 else bytes(rng.choice(b"QZXJ") for _ in range(4)))
    return out


def biq_file(rng: random.Random, version: tuple[int, int], mask: list[int], kind: str) -> tuple[bytes, tuple[int, int] | None]:
    """A file of the kind (PATHS), and the version its sections leave (None
    where that is not known)."""
    f = File(rng, version, mask)
    magic = rng.choice(MAGICS)
    if kind == "bad-magic":
        magic = rng.choice((b"BICY", b"bic ", b"CIV3", rng.randbytes(4)))
    f.data += magic
    if kind in ("magic-only", "bad-magic"):
        return bytes(f.data) + (rng.randbytes(rng.randrange(8)) if kind == "bad-magic" else b""), f.version
    if kind == "short":
        return bytes(f.data[:rng.randrange(4)]), f.version
    if kind in ("no-rules-default", "no-rules"):
        if rng.random() < 0.5:
            f.add_version(rng.choice((12, 11)), 8)
        for t in tags(rng, mask, rng.randrange(4)):
            if t not in RULES:
                f.add(t)
        return bytes(f.data), f.version
    if kind == "bad-major":
        f.add_version(rng.choice((13, 1, 0, M32, 0x80000000)), 8)
    elif kind == "old":
        f.add_version(rng.choice((3, 2)), rng.choice((99, 5, 0)))
        f.add(b"CULT")
    elif rng.random() < 0.7:
        f.add(b"VER#")
    if kind == "all":
        order = list(BITS) + [b"QQQQ"]
        rng.shuffle(order)
        for t in order:
            if t != b"FLAV" or not mask[0] & 0x10000:
                f.add(t)
    else:
        for t in tags(rng, mask, rng.randrange(1, 7) if kind != "few" else rng.randrange(1, 4)):
            f.add(t)
    if kind in ("bad-major", "old") and rng.random() < 0.5:
        f.add(b"CULT")
    if kind == "cut-at-section":
        f.cut("section")
    elif kind == "cut-in-record":
        f.cut("record")
    elif kind not in ("few", "all") and rng.random() < 0.2:
        f.cut(rng.choice(("section", "record")))
    return bytes(f.data), f.version


def rules_file(rng: random.Random, version: tuple[int, int] | None) -> bytes:
    """A file of default rules: a few sections, a rules one among them, for
    the load sequence's load of them, with its mask (RULES_MASK) and the
    version that the main file left (where it is not known, the file's
    VER# sets it first)."""
    f = File(rng, version or (12, 8), RULES_MASK)
    f.data += rng.choice(MAGICS)
    if version is None or rng.random() < 0.5:
        f.add(b"VER#")
    for t in [rng.choice(RULES)] + tags(rng, RULES_MASK, rng.randrange(3)):
        f.add(t)
    return bytes(f.data)


def put_file(rng: random.Random, lay, st, w: files.World, i: int, name: bytes, data: bytes):
    """The world's record i a disk file of `name` holding `data`: in the
    record's room where it fits, else in a block of its own, with bytes
    after it that a read must not reach."""
    at, _, cap = w.records[i]
    if len(data) > cap or not at:
        cap = len(data) + rng.choice((0, 0x10))
        at = lay.place(len(data) + 0x10, 0)
    if data:
        st.write(at, data)
    rec = bytearray(files.FILE_SIZE)
    rec[files.F_NAME:files.F_NAME + files.NAME_MAX] = name.ljust(files.NAME_MAX, b"\0")
    for off, v in ((files.F_ATTR, files.ATTR_ARCHIVE), (files.F_SIZE, len(data)), (files.F_DATA, at),
                   (files.F_CAP, cap), (files.F_TYPE, files.TYPE_DISK)):
        rec[off:off + 4] = v.to_bytes(4, "little")
    st.write(w.fs + i * files.FILE_SIZE, bytes(rec))
    w.files[i] = (name, files.ATTR_ARCHIVE, len(data))
    w.records[i] = (at, len(data), cap)


def string(rng: random.Random, lay, st, s: bytes) -> int:
    a = lay.place(len(s) + 1, rng.randrange(4))
    st.write(a, s + b"\0")
    return a


# The bits of the sections loaded that a load sets, by word (bic.md's
# Sections table and the other sections').
LOADED_BITS = (0x1FFFF, 0xFF, 0x3, 0, 0x1)


def scenario(rng: random.Random, lay, st, edge: int | None, ctx: dict) -> int:
    obj = sections.scenario_object(rng, lay, st, edge)
    major, minor = sections.VERSIONS[edge] if edge is not None else \
        rng.choice(sections.VERSIONS) if rng.random() < 0.8 else (rng.randrange(2, 13), rng.randrange(100))
    st.write(obj + MAJOR, d(major) + d(minor))
    # The default rules it has (conquests.biq's, civ3F.bix's or others) and
    # those the load sequence loaded last, and whether that load worked.
    kind = rng.choice((0, 1, 1, 2))
    loaded_kind = kind if rng.random() < 0.5 else rng.choice((0, 1, 2))
    st.write(obj + RULES_KIND, bytes([kind, loaded_kind, rng.choice((0, 1, 1))]))
    for at, v in ((obj + RULES_KIND, kind), (obj + RULES_KIND + 1, loaded_kind)):
        if v == 2:
            value_ranges.reached(st, at, "civ3F.bix's default rules (scenario.h's rules_kind 2)", 1)
    rules_name = rng.choice(RULES_FILES)
    st.write(obj + RULES_FILE, rules_name + b"\0")
    # The first human LEAD record of the scenario's, or -1.
    leaders = read32(st, obj + LEADER_COUNT)
    first = rng.randrange(-1, max(leaders, 0)) if leaders else -1
    st.write(obj + FIRST_HUMAN_PLAYER, d(first))
    if first > 0:
        value_ranges.reached(st, obj + FIRST_HUMAN_PLAYER, "a scenario's first human leader past its first")
    # The sections loaded, of their bits (bic.md's table).
    st.write(obj + SECTIONS_LOADED, b"".join(d(rng.getrandbits(32) & m if rng.random() < 0.7 else m * rng.randrange(2))
                                             for m in LOADED_BITS))
    ctx["biqfile"] = {"version": (major, minor), "rules-file": rules_name}
    return obj


def written(rng: random.Random, lay, st, edge: int | None) -> int:
    """The scenario that the writer writes: every section's count small, 0
    (each WRITTEN_COUNTS[edge] in the edge states), its arrays
    as many records of random bytes (WRITTEN), with
    their own arrays and lists where they have them, the RULE and GAME objects' arrays of a few elements or none, FLAV's
    object, the first human player one of the LEAD records, or -1, and the
    default rules' kinds and whether the last load worked."""
    # The arrays that sections.py's scenario places are replaced below: their
    # room is given back.
    mark = len(lay.used)
    obj = sections.scenario_object(rng, lay, st, edge)
    del lay.used[mark + 1:]

    def count() -> int:
        return WRITTEN_COUNTS[edge] if edge is not None else rng.randrange(4) if rng.random() < 0.85 else \
            rng.choice(WRITTEN_COUNTS)

    for at, (array, size) in WRITTEN.items():
        n = count()
        st.write(obj + at, d(n))
        records = n if n < 0x80000000 else 0
        if at in WRITTEN_RECORDS and records:
            a = lay.place(records * size, 0)
            for k in range(records):
                st.write(a + k * size, WRITTEN_RECORDS[at](rng, lay, st))
        else:
            a = sections.array(lay, st, records, size, rng=rng)
        st.write(obj + array, d(a))
    # The RULE object's arrays, as section-object:rules has them.
    for ptr, cnt, elem in sections.OBJECTS["rules"][1]:
        n = rng.randrange(4)
        a = sections.array(lay, st, n, elem, rng=rng) if n and rng.random() < 0.9 else 0
        st.write(obj + RULES_OBJECT + ptr, d(a))
        st.write(obj + RULES_OBJECT + cnt, d(n))
    # The GAME object's two arrays of its one count, as section-object:game
    # has them (the fields it sets).
    st.write(obj + GAME_OBJECT, sections.record_object_bytes(rng, lay, st, "game", None))
    # FLAV's vector as many as its count, as the game's always is: the
    # write's insert copies an allocator byte from below the writer's frame,
    # which differs from the original's, and which nothing reads.
    st.write(obj + FLAVORS, d(biq.flavors(rng, lay, st, None, as_read=True)))
    # The first human LEAD record of the written ones, or -1.
    leaders = read32(st, obj + LEADER_COUNT)
    first = rng.randrange(-1, leaders) if leaders else -1
    st.write(obj + FIRST_HUMAN_PLAYER, d(first))
    if first > 0:
        value_ranges.reached(st, obj + FIRST_HUMAN_PLAYER, "a scenario's first human leader past its first")
    # The default rules' kind, the kind the load sequence loaded last and
    # whether that load worked, by which the save asks for the rules'
    # sections (the default rules loaded last) or not.
    kind = rng.choice((0, 1, 1, 2))
    loaded_kind = kind if rng.random() < 0.5 else rng.choice((0, 1, 2))
    st.write(obj + RULES_KIND, bytes([kind, loaded_kind, rng.choice((0, 1, 1))]))
    for at, v in ((obj + RULES_KIND, kind), (obj + RULES_KIND + 1, loaded_kind)):
        if v == 2:
            value_ranges.reached(st, at, "civ3F.bix's default rules (scenario.h's rules_kind 2)", 1)
    return obj


def mask(rng: random.Random, lay, st, edge: int | None, ctx: dict) -> int:
    m = MASKS[edge] if edge is not None else rng.choice(MASKS)
    if m is None or edge is None and rng.random() < 0.4:
        m = [rng.choice((0, M32, rng.getrandbits(32), 1 << rng.randrange(17))) for _ in range(5)]
    ctx.setdefault("biqfile", {})["mask"] = m
    a = lay.place(20, 0)
    st.write(a, b"".join(d(x) for x in m))
    return a


def path(rng: random.Random, lay, st, w: files.World, edge: int | None, ctx: dict) -> int:
    c = ctx.get("biqfile", {})
    version = c.get("version", (12, 8))
    m = c.get("mask", [M32] * 5)
    kind = PATHS[edge] if edge is not None else rng.choices(PATHS, (4, 2, 2, 2, 1, 2, 1, 1, 1, 1, 1, 1, 1))[0]
    data, left = biq_file(rng, version, m, kind)
    # No ReadFile fails: the loader does not check its reads, and after a
    # failed one takes what its frame held for the counts of the sections
    # it then walks, which can keep it reading for a long time; the reads'
    # errors are the C runtime's tests' (as files.read_stream's).
    st.write(w.fs + files.FS_FAIL, bytes(4))
    slots = list(range(files.NFILES))
    rng.shuffle(slots)
    name = BIC_IN_TMP if kind == "bic-in-tmp" else b"conquests.biq" if kind == "no-rules-default" else \
        rng.choice(NAMES)
    if kind != "none":
        put_file(rng, lay, st, w, slots.pop(), name, data)
    else:
        name = NO_FILE
    # The files of the default rules, conquests.mb, and now and then another
    # name the main file's in another case.
    for other in DEFAULT_FILES + [c.get("rules-file", b"")]:
        if other and other != name and other not in (n for n, _, _ in w.files) and rng.random() < 0.7:
            put_file(rng, lay, st, w, slots.pop(), other, rules_file(rng, left))
    r = rng.random()
    if r < 0.8:
        target = data if r < 0.5 else rng.randbytes(8)
        mb = d(zlib.adler32(target))
        put_file(rng, lay, st, w, slots.pop(), MB, mb if rng.random() < 0.9 else mb[:rng.randrange(4)])
    return string(rng, lay, st, name)


def words(data: bytes) -> list[int]:
    return [int.from_bytes(data[o:o + 4], "little") for o in range(0, len(data), 4)]


def temp_name(rng: random.Random, lay, st, w: files.World, base: str, edge: int | None, ctx: dict) -> int:
    """The pointer to a temporary file's name, and the world's file of that
    name (TEMP_FILES), whose capacity, or that of the record a new file
    takes (the first free one), ctx keeps (0 for none)."""
    name = TEMP_NAMES[base]
    attr = TEMP_FILES[edge] if edge is not None else rng.choices(TEMP_FILES, (4, 4, 1, 1))[0]
    slots = [i for i, (n, a, _) in enumerate(w.files) if n not in TEMP_NAMES.values()]
    if attr is not None and slots:
        i = rng.choice(slots)
        at, _, cap = w.records[i]
        size = 0 if attr & files.ATTR_DIRECTORY else files.file_size(rng, cap)
        put_file(rng, lay, st, w, i, name, rng.randbytes(size))
        if attr != files.ATTR_ARCHIVE:
            st.write(w.fs + i * files.FILE_SIZE + files.F_ATTR, d(attr))
            w.files[i] = (name, attr, size)
    held = next((i for i, (n, a, _) in enumerate(w.files) if n == name and a), None)
    free = next((i for i, (_, a, _) in enumerate(w.files) if not a), None)
    i = held if held is not None else free
    # A save copies as much as its file holds: at most OUT_CAP, for which
    # the copy has room beside the scenario.
    if i is not None and base == "biqfile-out-name" and w.records[i][2] > OUT_CAP:
        at, size, _ = w.records[i]
        st.write(w.fs + i * files.FILE_SIZE + files.F_CAP, d(OUT_CAP))
        w.records[i] = (at, min(size, OUT_CAP), OUT_CAP)
        if size > OUT_CAP:
            st.write(w.fs + i * files.FILE_SIZE + files.F_SIZE, d(OUT_CAP))
    ctx.setdefault("biqfile", {})[base] = w.records[i][2] if i is not None else 0
    # Now and then the world's mappings, or their views, fail.
    if rng.random() < 0.1:
        st.write(w.fs + rng.choice((files.FS_MAP_FAIL, files.FS_VIEW_FAIL)), d(1))
    return string(rng, lay, st, name)


def embedded(rng: random.Random, lay, st, edge: int | None, ctx: dict) -> int:
    """The scenario whose BIQ data a load copies to bic__in_.tmp: random
    bytes but its biq_size (EMBEDDED_SIZES), which ctx keeps."""
    cap = ctx.get("biqfile", {}).get("biqfile-in-name", 0)
    size = EMBEDDED_SIZES[edge] if edge is not None else \
        rng.choice(EMBEDDED_SIZES) if rng.random() < 0.3 else rng.randrange(1, max(cap, 1) + 1)
    size = cap if size == "cap" else cap + 1 if size == "over" else size
    data = Sparse(RECORD_END)
    data[BIQ_SIZE:BIQ_SIZE + 4] = d(size)
    a = lay.place(len(data), 0)
    st.write(a, data)
    if size >= 0x80000000:
        value_ranges.reached(st, a + BIQ_SIZE, "a saved game's \"BIC \" record: scenario_record_read (0x0059a2a0, "
                             "civ3/game/biq/saved_scenario.cpp) reads its block, biq_size included, with dataio_read "
                             "and checks no field of it, so a save gives any dword")
    ctx.setdefault("biqfile", {})["embedded"] = size
    return a


def record_scenario(rng: random.Random, lay, st, edge: int | None, ctx: dict) -> int:
    """The scenario of a "BIC " record: random bytes but its FOURCC (its
    constructor's), the
    default rules' kinds and whether the last load worked, and its folder
    and file; the edge states with the default rules loaded last, with
    other rules, or with none of its own."""
    data = Sparse(RECORD_END)
    data[8:12] = b"BIC "
    kinds = [(1, 1, 1), (2, 1, 1), (0, 0, rng.getrandbits(1))][edge] if edge is not None else \
        (rng.choice((0, 1, 2)), rng.choice((0, 1, 2)), rng.getrandbits(1))
    data[0x1C:0x1F] = bytes(kinds)
    path = rng.choice(PATHS_OF_RECORDS)
    data[PATH:PATH + 0x104] = path.ljust(0x104, b"\0")
    data[FILE:FILE + 0x104] = (path + b"s.biq").ljust(0x104, b"\0")
    a = lay.place(len(data), 0)
    st.write(a, data)
    value_ranges.reached(st, a + 8, "the scenario's FOURCC, \"BIC \" (docs/re/bic.md), whose 0x20434942 the record "
                         "of real games took for an address")
    for k, v in enumerate(kinds[:2]):
        if v == 2:
            value_ranges.reached(st, a + 0x1C + k, "civ3F.bix's default rules (scenario.h's rules_kind 2), which a "
                                 "network game's set-up chooses (0x0054f5d0)", 1)
    ctx.setdefault("biqfile", {})["record-path"] = path
    return a


def record_bytes_of(rng: random.Random, lay, st, edge: int | None, ctx: dict) -> int:
    """A "BIC " record (RECORD_EDGES), with room after it for the BIQ data's
    copies of the stubs."""
    size, ours, folder = RECORD_EDGES[edge] if edge is not None else \
        (rng.choice((BLOCK, BLOCK, BLOCK, BLOCK - 1, BLOCK + 4, 4, 0)), rng.random() < 0.9,
         rng.choice(("same", "same", "case", "other")))
    path = ctx.get("biqfile", {}).get("record-path", b"")
    path = path.swapcase() if folder == "case" else rng.choice(PATHS_OF_RECORDS) + b"x\\" if folder == "other" else \
        path
    # The block random bytes but its folder, and the room after it, the
    # driver's fill.
    a = lay.place(8 + BLOCK + 0x20, 0)
    st.write(a, (b"BIC " if ours else rng.randbytes(4)) + d(size))
    st.write(a + 8 + 4, path.ljust(0x104, b"\0"))
    return a


def value(rng: random.Random, lay, st, w: files.World | None, base: str, edge: int | None, ctx: dict):
    """A value of one of KINDS; a global's is its words."""
    # The loader, the writer and the saved scenario's code allocate their
    # buffers, sections and copies unchecked: the game would crash where an
    # allocation failed.
    ctx["allocations-hold"] = True
    if base in ("biqfile-title", "biqfile-description"):
        n = 0x40 if base == "biqfile-title" else 0x280
        nul = edge == 0 if edge is not None else rng.random() < 0.8
        return words(text(rng, n, nul))
    if base == "biqfile-scenario":
        return scenario(rng, lay, st, edge, ctx)
    if base == "biqfile-written":
        return written(rng, lay, st, edge)
    if base == "biqfile-mask":
        return mask(rng, lay, st, edge, ctx)
    if base == "biqfile-embedded":
        return embedded(rng, lay, st, edge, ctx)
    if base == "biqfile-data":
        # Random bytes, the driver's fill, as are the copy's.
        size = ctx.get("biqfile", {}).get("embedded", 0)
        return lay.place(max(size if size <= files.BIG_FILE else 0x10, 1), 0)
    if base == "biqfile-copy":
        cap = ctx.get("biqfile", {}).get("biqfile-out-name", 0)
        return lay.place(cap + 0x40, 0)
    if base == "biqfile-record-scenario":
        return record_scenario(rng, lay, st, edge, ctx)
    if base == "biqfile-record":
        return record_bytes_of(rng, lay, st, edge, ctx)
    if w is None:
        raise RuntimeError(f"a {base} argument needs the stdio world")
    if base in TEMP_NAMES:
        return temp_name(rng, lay, st, w, base, edge, ctx)
    return path(rng, lay, st, w, edge, ctx)
