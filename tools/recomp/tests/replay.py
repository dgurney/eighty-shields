"""The replay log for the overrides suite (gen_overrides.py;
civ3/game/replay.cpp, docs/re/saves.md, "The replay log"): the log, a turn
and an entry, the ecx of their functions, and the bytes their reads read
and their writes write. gen_overrides registers the kinds among its
combined ones:

- replay: the log (replay.h's Replay), its DataIO's FOURCC RPLS,
  with one to three turns in its list (it always has its first), each with up to three entries in its
  own, whose vtables are callbacks (VTABLE), their turns around the
  game's: the scalar deleting destructor
  that the log's clear calls, and the records' write, read and size, which
  step over a record by the DataIO's size (gen_overrides' record1,
  record_read and record0); its cursor random;
- replay-turn: a turn of such a log, of the game's layout but for its
  DataIO's vtable, its FOURCC RPLT;
- replay-entry: an entry, its FOURCC RPLE mostly, its text none, empty or
  a few characters;
- replay-room: the room the log's constructor makes a log in, the
  driver's fill;
- replay-bytes: room for what the writes write, holding the record that
  the read of the ecx's object reads: its FOURCC (an entry's now and then another), its
  count of turns or entries (now and then 0 or -1), and records of a few
  bytes for the nested reads to step over (now and then one of size -8,
  which the step makes 0, a failure); an entry's text after its block, or
  its NUL alone.

The turns and entries that the reads and the log's constructor make take
the vtables of `replay_turn_vtable` and `replay_entry_vtable`, which the
tests give the callbacks too."""

from __future__ import annotations

import random
import struct

from .harness import Sparse

M32 = 0xFFFFFFFF
# The objects' sizes, and a list node's: next, prev, value.
LOG_SIZE, TURN_SIZE, ENTRY_SIZE, NODE_SIZE = 0x2C, 0x34, 0x28, 0xC
# The DataIO's fields (dataio.h): vtable, last_error, fourcc, size, reserved,
# block_begin, block_end.
DATAIO_FOURCC, DATAIO_SIZE, DATAIO_BEGIN, DATAIO_END = 0x8, 0xC, 0x14, 0x18
FOURCCS = {"replay": b"RPLS", "replay-turn": b"RPLT", "replay-entry": b"RPLE"}
# The bytes the writes get at least.
ROOM = 0x400
# The vtable of the nested turns and entries.
VTABLE = (("thiscall1", 0), ("record1", 8), ("record_read", 0xC), ("record0", 0x10))
EDGES = 3
KINDS = {"replay": EDGES, "replay-turn": EDGES, "replay-entry": EDGES, "replay-bytes": EDGES, "replay-room": 1}
# The objects first: the bytes are made for the object.
ORDER = ("replay", "replay-turn", "replay-entry", "replay-bytes", "replay-room")
GUESTS = {k: VTABLE for k in ("replay", "replay-turn", "replay-entry")}


def w32(st, a: int, v: int):
    st.write(a, (v & M32).to_bytes(4, "little"))


def dataio(rng: random.Random, data: Sparse, fourcc: bytes, vtable: int):
    """A DataIO's fields: the vtable, FOURCC (another now and then), a small
    size and no block, which the functions' set_block give it."""
    data[0:4] = vtable.to_bytes(4, "little")
    # Its own FOURCC, which its constructor sets: one of another would have
    # every read of its record fail as a record of another (read_bytes).
    data[DATAIO_FOURCC:DATAIO_FOURCC + 4] = fourcc if rng.random() < 0.9 or fourcc != FOURCCS["replay-entry"] \
        else rng.randbytes(4)
    data[DATAIO_SIZE:DATAIO_SIZE + 4] = rng.choice((0, 1, 4, 8, 0x20)).to_bytes(4, "little")


def place_list(rng: random.Random, lay, st, values: list[int]) -> int:
    """A std::list of `values`: its head node, linked to itself when empty."""
    head = lay.place(NODE_SIZE, 0)
    nodes = [lay.place(NODE_SIZE, 0) for _ in values]
    ring = [head] + nodes
    for i, node in enumerate(ring):
        value = values[i - 1] if i else rng.getrandbits(32)
        st.write(node, struct.pack("<III", ring[(i + 1) % len(ring)], ring[i - 1], value))
    return head


def text(rng: random.Random, lay, st) -> int:
    r = rng.random()
    if r < 0.4:
        return 0
    s = b"" if r < 0.55 else bytes(rng.randrange(0x20, 0x7F) for _ in range(rng.randrange(1, 12)))
    a = lay.place(len(s) + 1, 0)
    st.write(a, s + b"\0")
    return a


def entry(rng: random.Random, lay, st, vtable: int, own: bool) -> int:
    """An entry: the nested ones of a list with `vtable`, or the tested one
    (`own`) with the callbacks' vtable too, as its functions call none of it."""
    data = Sparse(ENTRY_SIZE)
    dataio(rng, data, FOURCCS["replay-entry"], vtable)
    data[0x24:0x28] = text(rng, lay, st).to_bytes(4, "little")
    a = lay.place(ENTRY_SIZE, 0)
    st.write(a, data)
    return a


def turn(rng: random.Random, lay, st, vtable: int, entries: int) -> int:
    data = Sparse(TURN_SIZE)
    dataio(rng, data, FOURCCS["replay-turn"], vtable)
    items = [entry(rng, lay, st, vtable, False) for _ in range(entries)]
    data[0x28:0x2C] = place_list(rng, lay, st, items).to_bytes(4, "little")
    data[0x2C:0x30] = len(items).to_bytes(4, "little")
    # Its turn around the game's (Game::turn, 0 to 5 in the tests), which
    # replay_add adds a turn for each turn since.
    data[0x1C:0x20] = rng.choice((0, 1, 2, 3, 5, -1)).to_bytes(4, "little", signed=True)
    a = lay.place(TURN_SIZE, 0)
    st.write(a, data)
    return a


def records(rng: random.Random, n: int) -> bytes:
    """n records of a few bytes for record_read to step over, one of size -8
    now and then (a failure)."""
    out = b""
    for _ in range(n):
        size = -8 if rng.random() < 0.08 else rng.randrange(0, 12)
        out += rng.randbytes(4) + struct.pack("<i", size) + rng.randbytes(max(size, 0))
    return out


def read_bytes(rng: random.Random, base: str, fourcc: bytes, edge: int | None) -> bytes:
    """What the read of the object of `base` reads."""
    own = fourcc if rng.random() < 0.9 else rng.randbytes(4)
    count = (0, 1, 3)[edge] if edge is not None else rng.choice((0, 1, 2, 3, 3, -1))
    # Not a log's or a turn's record of another FOURCC: the DataIO's read
    # shows the error and reads nothing (0 bytes), and the log or turn then
    # takes the FOURCC for its count of turns or entries, which it
    # allocates and reads past the record; no game writes one.
    if base in ("replay", "replay-turn"):
        own = fourcc
    if base == "replay":
        return own + struct.pack("<i", count) + records(rng, max(count, 0))
    if base == "replay-turn":
        # The turn's own block, of as many bytes as its size says: a save
        # whose block is longer or shorter than its size would have the
        # count and the entries after it read from the other's bytes.
        size = 5 if rng.random() < 0.9 else rng.choice((0, 4, 8))
        block = struct.pack("<i", size) + rng.randbytes(size)
        return own + block + struct.pack("<i", count) + records(rng, max(count, 0))
    size = 10 if rng.random() < 0.9 else rng.choice((0, 4, 16))
    s = b"" if rng.random() < 0.4 else bytes(rng.randrange(0x20, 0x7F) for _ in range(rng.randrange(1, 12)))
    return own + struct.pack("<i", size) + rng.randbytes(max(size, 0)) + s + b"\0"


def value(rng: random.Random, lay, st, base: str, edge: int | None, guests, ctx: dict) -> int:
    # The log's turns and entries are allocated unchecked: the game would
    # crash where an allocation failed.
    ctx["allocations-hold"] = True
    if base == "replay-room":
        return lay.place(LOG_SIZE, 0)
    if base == "replay-bytes":
        owner = ctx.get("replay-object", "replay")
        data = read_bytes(rng, owner, FOURCCS[owner], edge)
        a = lay.place(max(len(data), ROOM), 0)
        st.write(a, data)
        return a
    words = [rng.getrandbits(32) for _ in range(5)]
    for g, o in VTABLE:
        words[o // 4] = guests[g]
    vtable = lay.place(4 * len(words), 0)
    st.write(vtable, b"".join(w.to_bytes(4, "little") for w in words))
    ctx["replay-object"] = base
    n = (0, 1, 3)[edge] if edge is not None else rng.randrange(4)
    if base == "replay":
        # The game's log always has its first turn, which the constructor
        # and the clear add.
        n = max(n, 1)
        data = Sparse(LOG_SIZE)
        dataio(rng, data, FOURCCS[base], vtable)
        turns = [turn(rng, lay, st, vtable, rng.randrange(4)) for _ in range(n)]
        data[0x20:0x24] = place_list(rng, lay, st, turns).to_bytes(4, "little")
        data[0x24:0x28] = len(turns).to_bytes(4, "little")
        a = lay.place(LOG_SIZE, 0)
        st.write(a, data)
        return a
    if base == "replay-turn":
        return turn(rng, lay, st, vtable, n)
    return entry(rng, lay, st, vtable, True)
