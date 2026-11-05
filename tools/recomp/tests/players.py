"""The overrides suite's players (civ3/game/player.cpp, docs/re/players.md):
the states of the `player` kind and the kinds that go with it
(gen_overrides.py, README.md).

A player (world.PLAYER) of random bytes, with lists of nodes whose vtables
have a callback where their destructor is, arrays of the sizes the
scenario's counts give or none, the culture's and espionages' DataIOs with
a vtable of the `record0` and `record1` callbacks, which return their size
plus 8 as a record's size, and a ring. With it, as the code under test
needs: a buffer for the record that the write writes, of its size, or the
record that the read reads, made for the save's format and the player as
the read goes through it, so that every count it reads is one this module
chose. The save's format, the scenario's counts and its BIQ version are
globals that the state sets (`player-count`).

The edge states change one thing each from a player of the current format
with something in each part: each format, the arrays' flag, the block's
record shorter, longer, empty or of another FOURCC, each record version,
each of the three records failing, empty lists, negative counts and counts
below the nodes there are, no counts, the game's counts, landmasses, the
ring empty, wrapping and starting below 0 with items and without (the read
keeps the start of an empty ring, and stores below the items), and the
scenario versions about 3.0 that decide the unit types' count of the oldest
saves."""

from __future__ import annotations

import copy
import random
import struct

from . import harness, real_biq, world

P = world.PLAYER
# The save formats, (major, minor): the current, the oldest (minor 0) with
# and without the second -1 array of the landmasses, a block to 0x1530, and
# the full block before minors 3 and 6, which add the other lists.
FORMATS = [(0x18, 0x0A), (0x10, 0), (0x0F, 0), (0x0E, 0), (0x11, 1), (0x15, 3), (0x16, 2), (0x16, 5), (0x17, 6)]
# The scenario's versions (major, minor) for the oldest format: 12.08, two
# below 3.0, 3.0, and 2 + 100 * 0.01f, below 3.0 at 53 bits.
BIQ_VERSIONS = [(12, 8), (2, 99), (1, 0), (3, 0), (2, 100)]
# The scenario's counts: base unit types, BLDG, GOOD, PRTO and spaceship
# parts.
COUNT_GLOBALS = ("scenario_base_unit_type_count", "scenario_building_count", "scenario_good_count",
                 "scenario_unit_type_count", "scenario_spaceship_part_count")
GAME_COUNTS = (124, 83, 26, 141, 10)
# The globals the kind sets.
GLOBALS = ("save_major", "save_minor", "scenario_biq_major", "scenario_biq_minor") + COUNT_GLOBALS
# The callbacks the player's vtables have: the nodes' destructor, and the
# records' write, read and size.
GUESTS = (("thiscall1", 0x00), ("record1", 0x08), ("record1", 0x0C), ("record0", 0x10))
DEFAULT = {"format": 0, "flag": 1, "record": "exact", "version": 4, "fails": None, "lists": "some",
           "counts": "files", "landmasses": 2, "ring": "some", "biq": 0}
EDGES = ([{"format": f} for f in range(1, len(FORMATS))] + [{"flag": 0}, {"flag": 0x80}]
         + [{"record": r} for r in ("short", "long", "empty", "fourcc")]
         + [{"version": v} for v in (0, 1, 2, 3, 5, -1)] + [{"fails": k} for k in range(3)]
         + [{"lists": m} for m in ("empty", "negative", "fewer")]
         + [{"counts": m} for m in ("least", "game", "bases")] + [{"landmasses": n} for n in (0, 1, 4)]
         + [{"ring": m} for m in ("empty", "wraps", "below", "below-empty")]
         + [{"format": 1, "biq": b} for b in range(1, len(BIQ_VERSIONS))])
M32 = 0xFFFFFFFF


def choices(rng: random.Random, edge: int | None) -> dict:
    """The player's parts: the edge'th of EDGES, or random."""
    if edge is not None:
        return DEFAULT | EDGES[edge]
    return {"format": rng.randrange(len(FORMATS)) if rng.random() < 0.5 else 0,
            "flag": rng.choice((1, 1, 1, 0, 0x80)),
            "record": rng.choice(("exact",) * 6 + ("short", "long", "empty", "fourcc")),
            "version": rng.choice((4, 4, 4, 0, 1, 2, 3, 5, -1)),
            "fails": rng.randrange(3) if rng.random() < 0.15 else None,
            "lists": rng.choice(("some", "some", "empty", "negative", "fewer")),
            "counts": rng.choice(("files", "files", "files", "least", "game", "bases")),
            "landmasses": rng.choice((0, 1, 2, 3, 4)), "ring": rng.choice(("some", "empty", "wraps", "below", "below-empty")),
            "biq": rng.randrange(len(BIQ_VERSIONS))}


# The sections whose records the counts count (but the base unit types'):
# the install's scenario files' counts of them are the real ones.
COUNT_TAGS = {"scenario_building_count": "BLDG", "scenario_good_count": "GOOD"}
# The strategy copies among a file's PRTO records, which the unit types'
# count has and the base count has not: real games' are 2 to 17 (20 and
# 22, 124 and 141).
STRATEGY_COPIES = (0, 2, 5, 17)


def counts(rng: random.Random, mode: str) -> dict[str, int]:
    """The scenario's counts, as the install's scenario files have them: the
    least of each ("least"), the game's ("game"), any file's ("files"), or
    with many strategy copies ("bases"), so that the read's choice of the
    two unit counts shows. The PRTO records of a file are its unit types,
    their base types fewer by the strategies' copies."""
    if mode == "game":
        return dict(zip(COUNT_GLOBALS, GAME_COUNTS))
    files = {g: real_biq.counts(t) or [n] for (g, t), n in zip(COUNT_TAGS.items(), (83, 26))}
    prto = real_biq.counts("PRTO") or [141]
    pick = min if mode == "least" else rng.choice
    out = {g: pick(n) for g, n in files.items()}
    # A file's PRTO records are its unit types, the strategies' copies too;
    # the base types are those less the copies.
    units = pick(prto)
    copies = STRATEGY_COPIES[-1] if mode == "bases" else 0 if mode == "least" else rng.choice(STRATEGY_COPIES)
    # Ten spaceship parts, the rules' (RULE) in every file.
    return out | {"scenario_base_unit_type_count": max(units - copies, 1), "scenario_unit_type_count": units,
                  "scenario_spaceship_part_count": 10}


def units_read(g: dict[str, int]) -> int:
    """The unit types' count the read uses: the scenario's version as the
    x87 has it at 53 bits, `fild` of the minor, times 0.01f, plus the major."""
    if g["save_major"] >= 0x11:
        return g["scenario_unit_type_count"]
    scale = struct.unpack("<f", struct.pack("<f", 0.01))[0]
    v = g["scenario_biq_minor"] * scale + g["scenario_biq_major"]
    return g["scenario_unit_type_count"] if v < 3.0 else g["scenario_base_unit_type_count"]


def get(data: harness.Sparse, field: str, index: int = 0) -> int:
    return data.unpack_from("<" + P.fields[field][1], P.offset(field, index))[0]


def s32(v: int) -> int:
    v &= M32
    return v - (1 << 32) if v >> 31 else v


def make(rng: random.Random, lay, st, guests: dict, edge: int | None, buffer: bool, records: bool):
    """A player, its buffer or records as asked, and the globals' values:
    (player, buffer or 0, records or 0, {global: value})."""
    ch = choices(rng, edge)
    major, minor = FORMATS[ch["format"]]
    g = {"save_major": major, "save_minor": minor} | counts(rng, ch["counts"])
    g["scenario_biq_major"], g["scenario_biq_minor"] = BIQ_VERSIONS[ch["biq"]]
    data = harness.Sparse(P.size)
    entry = {n: guests[n].entry for n, _ in GUESTS}
    # The player first, then what it points to, one after another in a
    # block of their own: placed at random, the small pieces would leave
    # no room for the records.
    player = lay.place(P.size, 0)
    nodes = [[0 if ch["lists"] == "empty" or rng.random() < 0.8 else rng.randrange(1, 4) for _ in range(32)]
             for _ in range(3)]
    sizes = array_sizes(g, ch["landmasses"])
    arena = Arena(lay, 0x18 + sum(max(n, 1) + 3 & ~3 for n in sizes.values())
                  + world.TRIPLE_NODE * sum(map(sum, nodes)))
    # The nodes' vtable, and the records'.
    node_vt = arena.place(4)
    st.write(node_vt, entry["thiscall1"].to_bytes(4, "little"))
    record_vt = arena.place(0x14)
    st.write(record_vt + 8, b"".join(entry[n].to_bytes(4, "little") for n in ("record1", "record1", "record0")))
    P.set(data, "io", world.PLAYER_FOURCC if rng.random() < 0.9 else rng.getrandbits(32), 2)
    P.set(data, "arrays_allocated", ch["flag"])
    P.set(data, "landmass_count", ch["landmasses"])
    # The arrays, of the sizes their counts give, or none.
    for name, n in sizes.items():
        a = 0
        if rng.random() < 0.85 or edge is not None:
            a = arena.place(max(n, 1))
        P.set(data, name, a)
    # The lists: chains of nodes, their counts mostly theirs.
    for field, ms in zip(("lists", "lists_1cd0", "lists_1ed0"), nodes):
        for k, m in enumerate(ms):
            count = m
            if ch["lists"] == "negative" and rng.random() < 0.3:
                count = rng.choice((-1, -0x80000000))
            elif ch["lists"] == "fewer" and m and rng.random() < 0.5:
                count = rng.randrange(m)
            head = 0
            for _ in range(m):
                node = arena.place(world.TRIPLE_NODE)
                st.write(node, node_vt.to_bytes(4, "little"))
                st.write(node + 0x10, head.to_bytes(4, "little"))
                head = node
            base = 4 * k
            P.set(data, field, count & M32, base + 1)
            P.set(data, field, head, base + 2)
    # The records after the block: their DataIOs' sizes, which the callbacks
    # return plus 8; -8 for the one that fails.
    for i, at in enumerate(world.PLAYER_RECORDS):
        data.pack_into("<Ii", at, record_vt, 0)
        data.pack_into("<i", at + 0xC, -8 if ch["fails"] == i else rng.choice((0x10, 0x20, 0x10, 0)))
    start = -rng.randrange(1, 256) if ch["ring"].startswith("below") else \
        {"wraps": rng.randrange(200, 256)}.get(ch["ring"], rng.randrange(256))
    ring = {"empty": 0, "below-empty": 0, "wraps": rng.randrange(60, 300)}.get(ch["ring"], rng.randrange(1, 6))
    P.set(data, "ring_start", start)
    P.set(data, "ring_count", ring)
    st.write(player, data)
    buf = recs = 0
    # With 16 bytes of room after them.
    if buffer:
        buf = lay.place(write_size(data, g) + 16, rng.randrange(4))
    if records:
        out = record(rng, data, g, ch)
        recs = lay.place(len(out) + 16, rng.randrange(4))
        st.write(recs, bytes(out))
    return player, buf, recs, g


def array_sizes(g: dict[str, int], landmasses: int) -> dict[str, int]:
    """The arrays' bytes, by their fields, as their counts give them."""
    b, u = g["scenario_building_count"], g["scenario_unit_type_count"]
    return ({"building_counts": 2 * b, "unknown_15e0": 2 * b, "unknown_15e4": 2 * b, "unknown_15e8": 4 * b,
             "unknown_15ec": b, "unit_type_counts": 2 * u, "unknown_15f4": 2 * u, "unknown_15f8": 2 * u,
             "spaceship_parts": 2 * g["scenario_spaceship_part_count"], "unknown_1614": 0x60 * g["scenario_good_count"],
             "unknown_1618": g["scenario_good_count"]}
            | dict.fromkeys(("unknown_1600", "unknown_1604", "unknown_1608", "unknown_160c", "cities_on_landmass"),
                            4 * landmasses))


class Arena:
    """Placements one after another, dword-aligned, in a block of the data
    region."""

    def __init__(self, lay, size: int):
        self.at = lay.place(size, 0)
        self.end = self.at + size

    def place(self, n: int) -> int:
        a = self.at
        self.at = a + n + 3 & ~3
        if self.at > self.end:
            raise RuntimeError("the player's block is too small")
        return a


def lists_bytes(data: harness.Sparse, field: str) -> int:
    """A field's 32 lists in the write's record: a count each, and the
    items of a count above 0."""
    return sum(4 + 12 * max(s32(get(data, field, 4 * k + 1)), 0) for k in range(32))


def write_size(data: harness.Sparse, g: dict[str, int]) -> int:
    """The bytes the write writes, as it goes through the player."""
    n = 0x159C + 8 + lists_bytes(data, "lists") + array_bytes(data, g)
    for at in world.PLAYER_RECORDS:
        r = s32(data.unpack_from("<i", at + 0xC)[0] + 8)
        if not r:
            return n
        n += r
    n += 4 + 4 * max(s32(get(data, "ring_count")), 0)
    return n + lists_bytes(data, "lists_1cd0") + lists_bytes(data, "lists_1ed0") + 0x24


def array_bytes(data: harness.Sparse, g: dict[str, int]) -> int:
    """The arrays' bytes the write writes."""
    n = 0
    if get(data, "arrays_allocated"):
        b, u = g["scenario_building_count"], g["scenario_unit_type_count"]
        for name, size in (("building_counts", 2 * b), ("unknown_15e0", 2 * b), ("unknown_15e4", 2 * b),
                           ("unknown_15e8", 4 * b), ("unknown_15ec", b), ("unit_type_counts", 2 * u),
                           ("unknown_15f4", 2 * u), ("unknown_15f8", 2 * u),
                           ("spaceship_parts", 2 * g["scenario_spaceship_part_count"]),
                           ("unknown_1614", 0x60 * g["scenario_good_count"]),
                           ("unknown_1618", g["scenario_good_count"])):
            if get(data, name):
                n += size
    m = s32(get(data, "landmass_count"))
    if m:
        for name in ("unknown_1600", "unknown_1604", "unknown_1608", "unknown_160c", "cities_on_landmass"):
            if get(data, name):
                n += 4 * m
    return n


def record(rng: random.Random, data: harness.Sparse, g: dict[str, int], ch: dict) -> bytearray:
    """The bytes the read reads, as it goes through them."""
    major, minor = g["save_major"], g["save_minor"]
    after = copy.deepcopy(data)  # the player as the block's read leaves it
    fourcc = world.PLAYER_FOURCC if ch["record"] != "fourcc" else world.PLAYER_FOURCC ^ 0x20
    out = bytearray()

    def resize(n: int) -> int:
        return {"short": n - 1, "long": n + 4, "empty": 0}.get(ch["record"], n)

    # The read clears the version first; only the full block has it.
    after.pack_into("<i", P.offset("record_version"), 0)
    if minor == 0:
        body = bytearray(rng.randbytes(0x110))
        out += struct.pack("<Ii", fourcc, resize(0x110)) + body
        copied = min(resize(0x110), 0x110)
        after[0x1C:0x1C + copied] = body[:copied]
        raw = bytearray(rng.randbytes(0x24 + 0x1040))
        struct.pack_into("<i", raw, 0x24 + P.offset("landmass_count") - 0x188, ch["landmasses"])
        raw[0x24 + P.offset("arrays_allocated") - 0x188] = ch["flag"]
        out += raw
        after[0x148:0x16C] = raw[:0x24]
        after[0x188:0x11C8] = raw[0x24:]
    else:
        size = 0x1594 if major < 0x16 else 0x159C
        n = resize(size)
        body = bytearray(rng.randbytes(n))
        for name, fmt, value in (("arrays_allocated", "<B", ch["flag"]), ("landmass_count", "<i", ch["landmasses"]),
                                 ("record_version", "<i", ch["version"])):
            off = P.offset(name) - 0x1C
            if off + struct.calcsize(fmt) <= min(n, size):
                struct.pack_into(fmt, body, off, value)
        out += struct.pack("<Ii", fourcc, n) + body
        after[0x1C:0x1C + min(n, size)] = body[:min(n, size)]
    if ch["record"] == "fourcc":
        return out

    def lists():
        for _ in range(32):
            c = 0 if ch["lists"] == "empty" or rng.random() < 0.8 else rng.randrange(1, 4)
            if ch["lists"] == "negative" and rng.random() < 0.2:
                c = rng.choice((-1, -0x80000000))
            out.extend(struct.pack("<i", c))
            out.extend(rng.randbytes(12 * max(c, 0)))

    lists()
    if after[P.offset("arrays_allocated")]:
        b, u, r, gd = (g["scenario_building_count"], g["scenario_unit_type_count"],
                       g["scenario_spaceship_part_count"], g["scenario_good_count"])
        # The arrays are allocated again by the counts, where they are not 0.
        if b:
            out += rng.randbytes(11 * b)
        if units_read(g) and u:
            out += rng.randbytes(6 * units_read(g))
        if r:
            out += rng.randbytes(2 * r)
        if gd:
            out += rng.randbytes(0x61 * gd)
    m = s32(get(after, "landmass_count"))
    if m > 0:
        out += rng.randbytes(4 * m * (5 if major >= 0x0F else 4))
    for at in world.PLAYER_RECORDS:
        r = s32(data.unpack_from("<i", at + 0xC)[0] + 8)
        if not r:
            return out
        out += rng.randbytes(r)
    ring = {"empty": 0, "wraps": rng.randrange(250, 300)}.get(ch["ring"], rng.randrange(1, 6))
    out += struct.pack("<i", ring) + rng.randbytes(4 * ring)
    if minor >= 3:
        lists()
    if minor >= 6:
        lists()
    version = s32(get(after, "record_version"))
    out += rng.randbytes(4 * ((4 if version >= 1 else 0) + (2 if version >= 2 else 0) + (2 if version >= 3 else 0)
                              + (1 if version >= 4 else 0)))
    return out
