"""The text reader's fields and buffers, the key indexes' objects and the
string pool, as the game makes them (civ3/engine/text_fields.cpp).

A reader's line is what read_line leaves: at most 0x1fe bytes, trimmed, of
the game's text files' comma-separated records; `next` is where the field
reads before have left it, the line's start, after a comma or at its end.
The buffers are the heap's blocks of the size init gave (0x200, the global
reader's, or a caller's), with the heap's header before each, which the
trimming of an empty field reads. The string pool is text_buffer's arena
as string_pool_reset leaves it (labels_load gives it 0xc320 bytes, then
copies the label file's lines into it), or as its constructor leaves it.
"""

from __future__ import annotations

import struct

from .state import Sparse

KINDS = {"text-reader-buffers": 3, "text-reader-size": 4, "text-reader-fields": 8, "text-reader-global": 8,
         "text-reader-closed": 2, "text-index-empty": 1, "text-indexes-empty": 1, "text-string-pool": 2,
         "text-string-pool-object": 4, "text-string-pool-filled": 3, "text-pool-string": 4, "text-pool-pointer": 7, "text-labels-block": 2,
         "text-label-count": 2, "text-script-cursor": 7}
ORDER = list(KINDS)
GUESTS: dict = {}

BUFFER = 0x200
LINE_MAX = 0x1fe
# The bytes before a heap block: its header's last bytes, none a space.
HEADER = b"\x11\x02\x00\x00"

# Records of the game's text files: what a reader's fields are.
LINES = (b"Warriors,1,1,1,10,0,0x10,%0101",
         b"  spaced , fields ,, trailing,",
         b"0,-1,2147483647,-2147483648,4294967295",
         b"$1F,0x7fff,%11111111,%2,abc,12abc",
         b"one",
         b"",
         b",",
         b",,,",
         b"a," * 100,
         b"\t tab\t,\x0bvt\x0c,\r",
         b"x" * LINE_MAX)

# The popup script's keywords (script_keywords), as its lines start.
SCRIPT_LINES = (b"caption=Hello", b"CAPTION Hello", b"xs=200", b"x =10", b"ys 12", b"ok_text=OK", b"cancel_text =No",
                b"itemlist", b"unknown line", b"", b"  text", b"col 3", b"button=1", b"comment ; x", b"x", b"y")


def _place(lay, st, data) -> int:
    at = lay.place(len(data), 0)
    st.write(at, data)
    return at


def _block(rng, lay, st, size: int, data: bytes = b"") -> int:
    """A heap block of `size` bytes after its header, holding `data` then
    what the heap left there."""
    at = lay.place(size + len(HEADER), 0) + len(HEADER)
    st.write(at - len(HEADER), HEADER)
    st.write(at, data + rng.randbytes(size - len(data)))
    return at


def _line(rng, edge) -> bytes:
    if edge is not None and edge < len(LINES):
        return LINES[edge]
    if rng.random() < 0.5:
        return rng.choice(LINES)
    parts = []
    for _ in range(rng.randrange(1, 12)):
        kind = rng.randrange(5)
        if kind == 0:
            parts.append(str(rng.randrange(-1000, 100000)).encode())
        elif kind == 1:
            parts.append(b"%" + bytes(rng.choice(b"01") for _ in range(rng.randrange(1, 32))))
        elif kind == 2:
            parts.append(b" " * rng.randrange(3) + bytes(rng.choice(b"abcXYZ _.'") for _ in range(rng.randrange(12)))
                         + b" " * rng.randrange(3))
        elif kind == 3:
            parts.append(b"0x" + f"{rng.getrandbits(rng.choice((8, 16, 32))):x}".encode())
        else:
            parts.append(b"")
    return b",".join(parts)[:LINE_MAX].strip(b" \t\r\n\x0b\x0c")


def _reader_fields(rng, lay, st, edge) -> tuple[Sparse, int, int, int]:
    """A reader's bytes with a line to read fields from: (bytes, line,
    field, next)."""
    line = _line(rng, edge)
    at_line = _block(rng, lay, st, BUFFER, line + b"\0")
    at_field = _block(rng, lay, st, BUFFER)
    commas = [k + 1 for k, ch in enumerate(line) if ch == ord(",")]
    if edge is not None:
        offset = 0
    else:
        offset = rng.choice([0] + commas + [len(line)])
    data = Sparse(0x21c)
    data[0:4] = rng.randbytes(4)
    data[0x20c:0x21c] = struct.pack("<4I", at_line + offset, rng.getrandbits(32), at_line, at_field)
    return data, at_line, at_field, at_line + offset


def _pool(rng, lay, st, edge, places, filled: bool | None = None) -> Sparse:
    """text_buffer's bytes: a pool as reset leaves it with the label file's
    lines after "-Nil-", or as its constructor leaves it (no buffer)."""
    data = Sparse(0x1c)
    if filled is False:
        data[0:0x1c] = struct.pack("<I4B5I", places["string_pool_vtable"], 0, 0, 0, 0, 0, 0, 0, 0, 0)
        return data
    # labels_load's size. Only the part from `next` on is placed (what the
    # copies write), as the data region has no room for the whole buffer;
    # the rest is only compared with, never read.
    size = 0xc320
    used = 6 if edge == 0 else 6 + rng.randrange(0, size - 0x400)
    region = lay.place(0x400, 0)
    buffer = region - used

    data[0:0x1c] = struct.pack("<I4B5I", places["string_pool_vtable"], 0, 0, 0, 0, buffer, buffer + used, size,
                               size - used, 1)
    return data


def value(rng, lay, st, base, edge, places, guests, ctx):
    if base == "text-reader-buffers":
        # Constructed (no buffers), after init, or after init whose second
        # allocation failed; no file open (its callers close it first, or
        # never opened one).
        shape = edge if edge is not None else rng.choice((0, 1, 1, 2))
        line = _block(rng, lay, st, BUFFER) if shape else 0
        fld = _block(rng, lay, st, BUFFER) if shape == 1 else 0
        data = Sparse(0x21c)
        data[0:4] = struct.pack("<I", places["text_reader_vtable"])
        data[4:0x20c] = rng.randbytes(0x208)
        data[0x20c:0x21c] = struct.pack("<4I", rng.getrandbits(32), 0, line, fld)
        return _place(lay, st, data)
    if base == "text-reader-size":
        # The callers' sizes: the global reader's 0x200 and the screens'
        # 0x400 and 0x1000; the heap failing at the first or the second.
        size = (0x200, 0x200, 0x200, 0x1000)[edge] if edge is not None else rng.choice((0x200, 0x400, 0x1000))
        if edge in (1, 2):
            ctx["allocation-limit"] = edge - 1
        return size
    if base == "text-reader-fields":
        data, *_ = _reader_fields(rng, lay, st, edge)
        return _place(lay, st, data)
    if base == "text-reader-global":
        data, *_ = _reader_fields(rng, lay, st, edge)
        return data
    if base == "text-reader-closed":
        # The global reader at exit: its buffers, and closed (its stream 0).
        data = Sparse(0x21c)
        data[0:4] = rng.randbytes(4)
        data[4:0x20c] = rng.randbytes(0x208)
        line = _block(rng, lay, st, 0x200) if edge != 1 else 0
        fld = _block(rng, lay, st, 0x200) if edge != 1 else 0
        data[0x20c:0x21c] = struct.pack("<4I", rng.getrandbits(32), 0, line, fld)
        return data
    if base == "text-index-empty":
        # As its constructor leaves it: the arena without a buffer.
        data = Sparse(0x124)
        data[0:4] = struct.pack("<I", places["text_index_vtable"])
        data[4:0x108] = b"\0" + rng.randbytes(0x103)
        data[0x108:0x124] = struct.pack("<iI4B4I", 0, places["arena_vtable"], 0, 0, 0, 0, 0, 0, 0, 0)
        return _place(lay, st, data)
    if base == "text-indexes-empty":
        data = Sparse(0x490)
        for k in range(4):
            at = 0x124 * k
            data[at:at + 4] = struct.pack("<I", places["text_index_vtable"])
            data[at + 4:at + 5] = b"\0"
            data[at + 0x108:at + 0x124] = struct.pack("<iI4B4I", 0, places["arena_vtable"], 0, 0, 0, 0, 0, 0, 0, 0)
        return data
    if base == "text-string-pool":
        return _pool(rng, lay, st, edge, places)
    if base in ("text-string-pool-object", "text-string-pool-filled"):
        # Constructed (no buffer) or as reset leaves it; the strings are
        # added to and looked up in a pool reset has filled.
        if base == "text-string-pool-filled":
            filled = True
        else:
            filled = (False, True, True, True)[edge] if edge is not None else rng.random() < 0.8
        data = _pool(rng, lay, st, None if edge is None else edge % 2, places, filled)
        address = _place(lay, st, data)
        buffer, size = struct.unpack("<I4xI", bytes(data[8:0x14]))
        ctx["text-pool"] = (buffer, size)
        return address
    if base == "text-pool-string":
        line = (b"", b"-Nil-", b"x" * LINE_MAX, b"Label text")[edge] if edge is not None else _line(rng, None)
        return _place(lay, st, line + b"\0")
    if base == "text-pool-pointer":
        # A label's address: in the pool's buffer mostly; the callers'
        # values are not otherwise bounded, so also its start, below it, at
        # and past its end, and none.
        buffer, size = ctx.get("text-pool", (0, 0))
        choices = (buffer, buffer + 6, buffer + size, buffer + size + 1, 0, buffer + rng.randrange(1, size + 1)
                   if size else 1, max(buffer - 1, 0))
        if edge is not None:
            return choices[edge] & 0xffffffff
        return (buffer + rng.randrange(size + 1) if size and rng.random() < 0.8 else rng.choice(choices)) & 0xffffffff
    if base == "text-labels-block":
        # labels_load's array of 0x362 labels, or none yet.
        if edge == 1 or (edge is None and rng.random() < 0.2):
            return Sparse(4)
        data = Sparse(4)
        data[0:4] = struct.pack("<I", _block(rng, lay, st, 0xd88))
        return data
    if base == "text-label-count":
        data = Sparse(4)
        data[0:4] = struct.pack("<I", 0x362 if edge != 1 else 0)
        return data
    if base == "text-script-cursor":
        # The address of a pointer to a popup script line's rest: both
        # callers pass a local's (0x004d7810, 0x00610df0).
        line = SCRIPT_LINES[edge] if edge is not None else rng.choice(SCRIPT_LINES)
        text = _place(lay, st, b"\x11" + line + b"\0") + 1
        return _place(lay, st, struct.pack("<I", text))
    raise AssertionError(base)
