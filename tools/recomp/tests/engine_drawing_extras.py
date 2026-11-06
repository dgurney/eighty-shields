"""Frame parts, drop-down regions and PCX headers used by the engine."""
from __future__ import annotations
import struct
from . import drawing, files
from .state import Sparse

KINDS = {n: 4 for n in ("drawing-surface-zero", "drawing-surface-state", "drawing-dropdown-surface", "drawing-border",
                       "drawing-border-rect", "drawing-size-path", "drawing-size-output")}
KINDS["drawing-size-path"] = 16
ORDER = list(KINDS)
GUESTS = {n: (() if n.startswith("drawing-size-") else tuple((g, None) for g in drawing.GUEST_NAMES)) for n in KINDS}


def value(rng, lay, st, base, edge, places, guests, ctx):
    if base == "drawing-size-output":
        a = lay.place(4, 0)
        st.write(a, rng.randbytes(4))
        return a
    if base == "drawing-size-path":
        case = edge if edge is not None else rng.randrange(16)
        header = bytearray(128)
        header[0] = 0 if case == 3 else 10
        header[2] = 0 if case == 5 else 1
        struct.pack_into("<HHHH", header, 4, *(rng.randrange(65536) for _ in range(4)))
        data = (b"monkey sweats on a tuesday\0" if case & 1 else b"") + header
        payload = lay.place(len(data), 0)
        st.write(payload, data)
        fs = st.read_word32(files.FS_PTR)
        stem = b".hidden" if case == 4 else b"Art\\DrawingSize"
        for i, extension in enumerate((b".pcx", b".pcf", b".pcg")):
            name = stem + extension
            record = bytearray(files.FILE_SIZE)
            record[files.F_NAME:files.F_NAME+len(name)+1] = name+b"\0"
            for off, v in ((files.F_ATTR, files.ATTR_NORMAL), (files.F_SIZE, len(data)), (files.F_DATA, payload),
                           (files.F_CAP, len(data)), (files.F_TYPE, files.TYPE_DISK)):
                struct.pack_into("<I", record, off, v)
            st.write(fs+i*files.FILE_SIZE, record)
        name = b"Art\\Missing" if case == 1 else stem + (b".pcx" if case % 3 == 0 else b"")
        a = lay.place(len(name)+1, 0)
        st.write(a, name+b"\0")
        return 0 if case == 0 else a
    if base in ("drawing-surface-zero", "drawing-surface-state"):
        result = Sparse(0x2b8)
        data = bytearray(0x2b8)
        if base == "drawing-surface-state":
            struct.pack_into("<I", data, 0, places["surface_vtable"])
            struct.pack_into("<i", data, 0x2c, -1)
            struct.pack_into("<I", data, 0x40, 1)
            struct.pack_into("<i", data, 0x44, -1)
            for i in range(4):
                struct.pack_into("<i", data, 0x6c+i*4, -1 if i else 0)
                struct.pack_into("<i", data, 0x7c+i*4, -1)
                struct.pack_into("<i", data, 0x8c+i*4, 2)
                struct.pack_into("<i", data, 0x9c+i*4, 2)
            for i in range(40): struct.pack_into("<i", data, 0x114+i*4, -2)
        result[0:0x2b8] = data
        return result
    if base == "drawing-border-rect":
        a = lay.place(16, 0)
        st.write(a, struct.pack("<iiii", -8, -8, 64, 64))
        return 0 if edge == 0 else a
    w = drawing.world(rng, lay, st, guests, places, ctx)
    if base == "drawing-border":
        parts = []
        for _ in range(8):
            parts.append(drawing.value(rng, lay, st, "drawing-sprite", 2, places, guests, ctx) if rng.randrange(2) else 0)
        parts += [drawing.value(rng, lay, st, "drawing-surface-live", edge, places, guests, ctx) if rng.randrange(2) else 0,
                  255]
        a = lay.place(0x28, 0)
        st.write(a, b"".join(drawing.d(p) for p in parts))
        return 0 if edge == 0 else a
    if base == "drawing-dropdown-surface":
        ctx["allocations-hold"] = True
        a = drawing.value(rng, lay, st, "drawing-surface-live", edge, places, guests, ctx)
        count = (0, 19, 20, 21)[edge] if edge is not None else rng.choice((0, 19, 20, 21))
        n = min(count, 20)
        entries = lay.place(20*0x20, 0)
        for i in range(20):
            st.write(entries+i*0x20, struct.pack("<IiiiiiiI", places["region_entry_vtable"], 0, 0, 8, 8, 0, i, 0))
        data = bytearray(0x60)
        struct.pack_into("<Iii", data, 0, places["region_map_vtable"], -1, -1)
        struct.pack_into("<Iii", data, 0x50, entries if n else 0, 20 if n else 0, n)
        st.write(a+0x254, data)
        st.write(a+0x2b4, drawing.d(count))
        return a
    raise ValueError(base)
