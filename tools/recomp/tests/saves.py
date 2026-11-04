"""Saved games and the files compressed through PKWARE's DCL, for the
overrides suite's states (gen_overrides.py): the files of the stdio world
(files.py) made saved games of each format, compressed or not, the
temporary file that compress and decompress write through, the streams the
DCL's callbacks get, and the names and GUIDs that a save and a load take
(civ3/game/save.cpp, docs/re/saves.md, "Writing and reading").

A compressed file is a stream of binary literals that explode reads back
(docs/re/dcl.md, "The format"): a literal is a 0 bit and its byte, the end
the length code of 519, a 1 bit, the seven bits of its code and eight bits
of 255, least significant first, then a byte of zeros.

Kinds (README.md, "overrides"):

- saves-path: a file's name: a saved game of a world's file, of the
  current format with a GUID, compressed or not, of a format the loader
  refuses (major 0x0d, minor 1), without a minor (major 0x10) or a GUID
  (minor 6), with a bad magic or end of text, cut short in its magic, and
  compressed but cut short; a world's file as it is, but for a NUL in its
  first 0x100 bytes and a first byte of no DCL mode (MAGIC_COPY); a name no
  file has; "". Now and then
  save0.tmp is a read-only file of the world, so that compress and
  decompress make save1.tmp;
- saves-guid, saves-guid-or-null: a GUID, the saved game's (of the
  saves-path before it) or another, or (the second) none;
- saves-out: where decompress and compress put the temporary file: none,
  mostly, a world's file, a new name or "";
- saves-name: a save's path: without a dot, with one, a world's file's,
  "" and one too long for a file of the world;
- saves-temp: the temporary file (its first 0x40 bytes): no name, also
  with bytes after its NUL, a world file's name, a name no file has, a
  directory's;
- saves-data: the buffer that implode gives the write callback, 0x1000
  bytes of its output (random bytes, as compressed data is);
- saves-unit (a global): the main screen's unit, which a load centres the
  map on: none, or one (as far as its place, 0x30 bytes) on a map's tile;
- saves-count: a callback's &size: 0, 1, 7, 0x800, 0x1000 or any up to it,
  as large as its buffer (buffer:0x1000, saves-data);
- saves-streams: a callback's streams, the file a save reads and the one
  it writes (files.read_stream and write_stream), and a CRC;
- saves-vtable (a global): the vtable of an object that the global
  starts, random words with record_size at its record size's slot (0x10):
  the network game's queue's, which save_size asks;
- saves-popup (a global): the global keeps its path's first dword, and
  the popup that get_popup_form's stub gives (gen_overrides.POPUP_FORM) is
  an object whose vtable has thiscall6 at its text slot (0x170).
"""

from __future__ import annotations

import random
import struct

from . import files, ranges
from .harness import Sparse

M32 = 0xFFFFFFFF

GUID = 16
# The temporary file's bytes: its first, which hold its name, as the
# functions touch no others (the game's has 0x400).
TEMP_SIZE = 0x40
STREAMS_SIZE = 0xC
# The popup's vtable slot that a failed save's message is set with.
# The popup's size as far as popup_show's stub reaches (the button that
# closed it, at 0x1fd8): a smaller object at the end of the room would have
# the stub write past it.
POPUP_TEXT, POPUP_SLOTS, POPUP_SIZE = 0x170, 0x60, 0x1FDC

# The saved games: (major, minor or None, GUID, magic, end of text,
# compressed, cut), where cut keeps that many bytes of the file.
SAVES = [(0x18, 0x0A, True, b"CIV3\0", 0x1A, True, None),
         (0x18, 0x0A, True, b"CIV3\0", 0x1A, False, None),
         (0x0D, None, False, b"CIV3\0", 0x1A, False, None),
         (0x10, None, False, b"CIV3\0", 0x1A, False, None),
         (0x11, 0x01, False, b"CIV3\0", 0x1A, False, None),
         (0x11, 0x06, False, b"CIV3\0", 0x1A, False, None),
         (0x18, 0x0A, True, b"CIV2\0", 0x1A, False, None),
         (0x18, 0x0A, True, b"CIV3\0", 0x1B, False, None),
         (0x18, 0x0A, True, b"CIV3\0", 0x1A, False, 3),
         (0x18, 0x0A, True, b"CIV3\0", 0x1A, True, 9)]
# After them: a world's file as it is, a name no file has, "". The
# original's loader copies the magic, as far as the view's first NUL, into a
# buffer of 0x100 bytes of its frame, which a longer run overflows into the
# temporary file's name and on (civ3/game/save.cpp): the files have a NUL
# in their first 0x100 bytes, and zeros past their end. A world's file as it
# is starts with no DCL mode (2 and up), which explode refuses at once:
# explode over random bytes can write over the callbacks' pointers in its
# work buffer, which the two sides hold as different addresses (the copy's
# and the game's), so that its next call fails otherwise on each.
MAGIC_COPY = 0x100
PATHS = len(SAVES) + 3
OUTS = [None, "file", b"o.sav", b""]
NAMES = [b"s", b"t.sav", "file", b"", b"a long name for a save"]
COUNTS = [0, 1, 7, 0x800, 0x1000]
# The bytes of implode's buffer that the write callback writes, at most.
DATA_BYTES = 0x1000
# A unit's bytes as far as its place, and its place (unit.h).
UNIT_BYTES, UNIT_X = 0x30, 0x24

KINDS = {"saves-path": PATHS, "saves-guid": 2, "saves-guid-or-null": 3, "saves-out": len(OUTS),
         "saves-name": len(NAMES), "saves-temp": 5, "saves-count": len(COUNTS) + 1, "saves-streams": 4,
         "saves-popup": 1, "saves-vtable": 1, "saves-data": 1, "saves-unit": 2}
# The order the kinds are made in: the saved game before its GUID.
ORDER = ["saves-path", "saves-guid", "saves-guid-or-null", "saves-out", "saves-name", "saves-temp", "saves-data",
         "saves-count", "saves-streams", "saves-popup", "saves-vtable", "saves-unit"]
# The kinds whose files and streams are the stdio world's.
WORLD = {"saves-path", "saves-out", "saves-name", "saves-temp", "saves-streams"}
GUESTS = {"saves-popup": (("thiscall6", None),), "saves-vtable": (("record_size", None),)}
# The record size's slot of a DataIO's vtable.
RECORD_SIZE, DATAIO_SLOTS = 0x10, 5


class Bits:
    def __init__(self):
        self.out, self.acc, self.n = bytearray(), 0, 0

    def put(self, value: int, bits: int):
        self.acc |= (value & ((1 << bits) - 1)) << self.n
        self.n += bits
        while self.n >= 8:
            self.out.append(self.acc & 0xFF)
            self.acc >>= 8
            self.n -= 8

    def bytes(self) -> bytes:
        return bytes(self.out) + (bytes([self.acc]) if self.n else b"")


def implode(data: bytes, dict_bits: int) -> bytes:
    """`data` as a compressed stream of binary literals (the module's
    docstring)."""
    w = Bits()
    for b in data:
        w.put(0, 1)
        w.put(b, 8)
    w.put(1, 1)
    w.put(0, 7)
    w.put(0xFF, 8)
    # And a byte after the end, as implode's output has, which explode's bit
    # buffer reads ahead into.
    return bytes([0, dict_bits]) + w.bytes() + b"\0"


def save_bytes(rng: random.Random, spec: tuple, guid: bytes) -> bytes:
    major, minor, with_guid, magic, mark, compressed, cut = spec
    data = magic + bytes([mark]) + struct.pack("<i", major)
    if minor is not None:
        data += struct.pack("<i", minor)
    if with_guid:
        data += guid
    data += rng.randbytes(rng.randrange(0x40))
    if compressed:
        data = implode(data, rng.choice((4, 5, 6)))
    return data[:cut] if cut is not None else data


def files_of(w: files.World) -> list[int]:
    """The world's records that hold a file (not a directory)."""
    return [i for i, (_, attr, _) in enumerate(w.files) if attr and not attr & files.ATTR_DIRECTORY]


def set_file(st, w: files.World, i: int, data: bytes | None = None, name: bytes | None = None,
             attr: int | None = None):
    """Gives the world's record i bytes (as many as its room holds), a name
    or attributes."""
    rec = w.fs + i * files.FILE_SIZE
    n, a, size = w.files[i]
    at, _, cap = w.records[i]
    if data is not None:
        data = data[:cap]
        # The rest of its room zeros, as a view has them past a file's end.
        st.write(at, data + bytes(cap - len(data)))
        size = len(data)
        st.write(rec + files.F_SIZE, size.to_bytes(4, "little"))
        st.write(rec + files.F_SIZE_HIGH, bytes(4))
        if not a or a & files.ATTR_DIRECTORY:
            a = files.ATTR_NORMAL
        w.records[i] = (at, size, cap)
    if name is not None:
        n = name
        st.write(rec + files.F_NAME, name.ljust(files.NAME_MAX, b"\0"))
    if attr is not None:
        a = attr
    st.write(rec + files.F_ATTR, a.to_bytes(4, "little"))
    w.files[i] = (n, a, size)


def string(lay, rng: random.Random, st, s: bytes) -> int:
    a = lay.place(len(s) + 1, rng.randrange(4))
    st.write(a, s + b"\0")
    return a


def path(rng: random.Random, lay, st, w: files.World, edge: int | None, ctx: dict) -> int:
    e = edge if edge is not None else rng.choices(range(PATHS), [6, 3, 1, 1, 2, 1, 1, 1, 1, 2, 2, 1, 1])[0]
    guid = rng.randbytes(GUID)
    ctx["guid"] = guid
    held = files_of(w)
    # The temporary file's first name taken now and then by a read-only
    # file, which fopen cannot open for writing.
    if len(w.files) > 1 and rng.random() < 0.25:
        free = [i for i in range(files.NFILES) if not w.files[i][1]] or list(range(files.NFILES))
        set_file(st, w, rng.choice(free), name=b"save0.tmp", attr=files.ATTR_ARCHIVE | files.ATTR_READONLY)
        held = files_of(w)
    if e < len(SAVES):
        data = save_bytes(rng, SAVES[e], guid)
        room = [i for i in range(files.NFILES) if w.records[i][2] >= len(data) and w.files[i][0] != b"save0.tmp"]
        if room:
            i = rng.choice(room)
            set_file(st, w, i, data=data)
            return string(lay, rng, st, w.files[i][0])
        e = len(SAVES)
    if e == len(SAVES) and held:
        i = rng.choice(held)
        _, size, _ = w.records[i]
        if size:
            st.write(w.records[i][0], bytes([rng.randrange(2, 256)]))
            st.write(w.records[i][0] + rng.randrange(1, max(2, min(size, MAGIC_COPY))), b"\0")
        return string(lay, rng, st, w.files[i][0])
    return string(lay, rng, st, b"" if e == len(SAVES) + 2 else rng.choice((b"none", b"z.zz")))


def named(rng: random.Random, lay, st, w: files.World, s) -> int:
    """A name: a world's file's for "file", else the bytes."""
    if s == "file":
        held = files_of(w)
        s = w.files[rng.choice(held)][0] if held else b"none"
    return string(lay, rng, st, s)


def temp(rng: random.Random, lay, st, w: files.World, edge: int | None) -> int:
    e = edge if edge is not None else rng.choices(range(5), (6, 2, 2, 1, 1))[0]
    # A name and zeros after it, or the driver's fill's random bytes.
    data = Sparse(TEMP_SIZE)
    if e == 1:
        data[0] = 0
    elif e >= 2:
        held = files_of(w)
        dirs = [i for i, (_, attr, _) in enumerate(w.files) if attr & files.ATTR_DIRECTORY]
        s = w.files[rng.choice(held)][0] if e == 2 and held else \
            w.files[rng.choice(dirs)][0] if e == 4 and dirs else b"save3.tmp"
        data[:len(s) + 1] = s + b"\0"
        if rng.random() >= 0.5:
            data[len(s) + 1:] = bytes(TEMP_SIZE - len(s) - 1)
    else:
        data[:] = bytes(TEMP_SIZE)
    a = lay.place(TEMP_SIZE, 0)
    st.write(a, data)
    return a


def value(rng: random.Random, lay, st, w: files.World | None, base: str, edge: int | None, ctx: dict,
          guests: dict[str, int]):
    """A value of one of KINDS."""
    # The saves' code allocates its buffers and records unchecked: the game
    # would crash where an allocation failed.
    ctx["allocations-hold"] = True
    if base == "saves-guid" or base == "saves-guid-or-null":
        e = edge if edge is not None else rng.choices(range(KINDS[base]), (3, 2, 2)[:KINDS[base]])[0]
        if e == 2:
            return 0
        g = ctx.get("guid", rng.randbytes(GUID))
        if e == 1:
            g = bytes(b ^ (1 << rng.randrange(8)) if k == rng.randrange(GUID) else b for k, b in enumerate(g))
            if g == ctx.get("guid"):
                g = bytes([g[0] ^ 1]) + g[1:]
        a = lay.place(GUID, rng.randrange(4))
        st.write(a, g)
        return a
    if base == "saves-unit":
        if (edge == 0) if edge is not None else rng.random() < 0.2:
            return 0
        unit = Sparse(UNIT_BYTES)
        unit.pack_into("<ii", UNIT_X, rng.randrange(0, 200, 2), rng.randrange(100))
        a = lay.place(UNIT_BYTES, 0)
        st.write(a, unit)
        ranges.reached(st, "g:main_screen_unit", "a game loaded during another's play (the game menu's Load), "
                       "whose screen has a unit selected, which the load clears (docs/re/saves.md, load_game)")
        return a
    if base == "saves-data":
        a = lay.place(DATA_BYTES, rng.randrange(4))
        st.write(a, rng.randbytes(DATA_BYTES))
        return a
    if base == "saves-count":
        e = edge if edge is not None else rng.randrange(KINDS[base])
        n = COUNTS[e] if e < len(COUNTS) else rng.randrange(0x1001)
        a = lay.place(4, 0)
        st.write(a, n.to_bytes(4, "little"))
        return a
    # The vtables' other slots and the popup's other bytes are the driver's
    # fill.
    if base == "saves-vtable":
        vtable = lay.place(4 * DATAIO_SLOTS, 0)
        st.write(vtable + RECORD_SIZE, struct.pack("<I", guests["record_size"]))
        return vtable
    if base == "saves-popup":
        vtable = lay.place(4 * POPUP_SLOTS, 0)
        st.write(vtable + POPUP_TEXT, struct.pack("<I", guests["thiscall6"]))
        at = lay.place(POPUP_SIZE, 0)
        st.write(at, struct.pack("<I", vtable))
        from .gen_overrides import POPUP_FORM
        st.write(POPUP_FORM, at.to_bytes(4, "little"))
        # The global's first dword: the script's path, which the popups
        # are given, starts "text" (the game's text\\script.txt).
        return int.from_bytes(b"text", "little")
    if w is None:
        raise RuntimeError(f"a {base} argument needs the stdio world")
    if base == "saves-path":
        return path(rng, lay, st, w, edge, ctx)
    if base == "saves-out":
        e = edge if edge is not None else rng.choices(range(len(OUTS)), (6, 2, 2, 1))[0]
        return 0 if OUTS[e] is None else named(rng, lay, st, w, OUTS[e])
    if base == "saves-name":
        e = edge if edge is not None else rng.choices(range(len(NAMES)), (3, 3, 3, 1, 1))[0]
        return named(rng, lay, st, w, NAMES[e])
    if base == "saves-temp":
        return temp(rng, lay, st, w, edge)
    # saves-streams: the save's streams as it opened them, the file it
    # reads ("rb") and the one it writes ("wb"), as the C runtime's own
    # streams (files.read_stream, write_stream); any other stream has a
    # handle and a buffer that no stream the game opened has.
    e = edge if edge is not None else rng.choices(range(4), (6, 1, 1, 1))[0]
    out = files.write_stream(rng, lay, st, w)
    src = files.read_stream(rng, lay, st, w, rng.randbytes(rng.choice((0, 1, 0x40, rng.randrange(0x400)))), out)
    a = lay.place(STREAMS_SIZE, 0)
    st.write(a, struct.pack("<III", src, out, rng.getrandbits(32) if e != 3 else M32))
    return a
