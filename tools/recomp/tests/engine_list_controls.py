"""List-part searches and whole-buffer arenas made by interface controls."""
from __future__ import annotations
import struct

KINDS = {"control-arena-memory": 1, "control-list-font-defaults": 4, "control-arena": 4, "control-arena-size": 6,
         "control-list-part": 4, "control-list-row-id": 3}
ORDER = list(KINDS)
from . import drawing
GUESTS = {"control-list-font-defaults": drawing.GUESTS["drawing-font"], "control-list-part": (("thiscall0", None), ("thiscall1", None),
                                ("thiscall2", None), ("cdecl1", None))}

def value(rng, lay, st, base, edge, places, guests, ctx):
    if base == "control-arena-memory":
        address = lay.place(24, 0)
        st.write(address, struct.pack("<I", places["arena_vtable"])+rng.randbytes(20))
        return address
    if base == "control-list-font-defaults":
        from .state import Sparse
        result = Sparse(12)
        fonts = [drawing.value(rng, lay, st, "drawing-font-or-null", edge, places, guests, ctx) for _ in range(3)]
        result[0:12] = struct.pack("<3I", *fonts)
        return result
    if base == "control-arena":
        count = (0, 0, 1024, 4096)[edge] if edge is not None else rng.choice((0, 1024, 4096))
        block = lay.place(count, 0) if count else 0
        used = rng.randrange(count + 1) if count else 0
        address = lay.place(24, 0)
        data = bytearray(24)
        struct.pack_into("<I", data, 0, places["arena_vtable"])
        data[4] = 0
        struct.pack_into("<4I", data, 8, block, block + used if block else 0, count, count - used)
        st.write(address, data)
        return address
    if base == "control-arena-size":
        # Size is passed straight to malloc; it has no file-independent
        # upper bound. Allocation failure is possible even for small sizes.
        size = (0, 1, 32, 1024, 4096, 0x7fffffff)[edge] if edge is not None else rng.choice((24, 128, 1024, 4096))
        if size == 0x7fffffff or edge == 0:
            ctx["allocation-limit"] = 0
        return size
    if base == "control-list-part":
        from .ui import LIST_BOX_BASE, list_box
        address = list_box(rng, lay, st, edge, places, guests) + LIST_BOX_BASE
        first, _, count = struct.unpack("<IIi", st.read_written(address + 0xc8, 12))
        ids = []
        node = first
        for _ in range(count):
            ids.append(struct.unpack("<i", st.read_written(node + 4, 4))[0])
            node = struct.unpack("<I", st.read_written(node + 12, 4))[0]
        ctx["control-list-ids"] = ids
        return address
    if base == "control-list-row-id":
        ids = ctx["control-list-ids"]
        if edge in (0, 1) and ids:
            return ids[0 if edge == 0 else -1] & 0xffffffff
        missing = 0
        while missing in ids:
            missing += 1
        return missing
    raise AssertionError(base)
