"""The picker's drop list's states for the overrides suite
(civ3/ui/drop_list.cpp, docs/re/engine-controls.md, "The picker's drop
list").

- drop-list, drop-list-form, drop-list-surface, drop-list-part: a drop list as its
  picker has it shown, by its form, its form's surface or its list's part,
  which its thunks are called with: engine_list_box's list box with its
  virtual bases 4 bytes on (its vbtable 0x0067213c: the form at 0x64 and
  the list's part at 0x5dc from the vbptr), its vtordisps zero (the
  picker's drop list is the most derived class), its form's vtable (the
  slots its methods call: its close among them) and its parent, a window
  with the slots the list box's methods and its own call (the
  focus, 0x130), completed as engine_choice_draw.list_box_complete
  completes a list box; by the list itself for its destructor;
- drop-list-scroll-how, drop-list-scroll-value: engine_list_box's scroll
  bar's notices, of the drop list's rows;
- drop-list-x, drop-list-y, drop-list-press-x, drop-list-press-y: the
  mouse's place and a press's, as engine_choice_draw's list-box-x and the
  others are of a list box's.
"""

from __future__ import annotations

import struct

from . import engine_list_box
from .state import Sparse

M32 = 0xFFFFFFFF
SIZE, FORM, BASE = 0x6DC, 0x68, 0x5E0
KINDS = {"drop-list": 2, "drop-list-form": 4, "drop-list-surface": 2, "drop-list-part": 3, "drop-list-scroll-how": 4,
         "drop-list-scroll-value": 4, "drop-list-x": 6, "drop-list-y": 6, "drop-list-press-x": 3,
         "drop-list-press-y": 3}
ORDER = list(KINDS)
GUESTS = {k: engine_list_box._G for k in ("drop-list", "drop-list-form", "drop-list-surface", "drop-list-part")}


def d(v: int) -> bytes:
    return struct.pack("<I", v & M32)


def _copy(src: Sparse, dst: Sparse, at: int, size: int, to: int) -> None:
    k = 0
    while k < size:
        if not src.set[at + k]:
            k += 1
            continue
        j = k
        while j < size and src.set[at + j]:
            j += 1
        dst[to + k:to + j] = bytes(src.data[at + k:at + j])
        k = j


def drop_list(rng, lay, st, edge, places, guests, ctx) -> int:
    from . import ui
    a = lay.place(SIZE, 0)
    box = ui.list_box_bytes(rng, lay, st, edge, places, guests,
                            slots=engine_list_box.FORM_SLOTS | {8: "thiscall0"})
    obj = Sparse(SIZE)
    # The list box's own fields stay where they are; its virtual bases are
    # 4 bytes on.
    _copy(box, obj, 0, 0x60, 0)
    _copy(box, obj, engine_list_box.FORM, ui.LIST_BOX_SIZE - engine_list_box.FORM, FORM)
    t = lay.place(12, 0)
    st.write(t, d(-4) + d(FORM - 4) + d(BASE - 4))
    obj[0:8] = d(ui.vtable_of(lay, st, {0: "thiscall1"}, guests)) + d(t)
    obj[0x5C:0x60] = d(guests["cdecl1"] if rng.random() < 0.5 else 0)
    obj[FORM - 4:FORM] = d(0)
    obj[BASE - 4:BASE] = d(0)
    obj[FORM + 0x9C:FORM + 0xA0] = d(rng.choice((0, 8, 0x40, 0x48, 0x28, 0x1048)))
    # Its parent: the pointer's move reads its vtable unchecked
    # (0x00621ef2), so a shown drop list has one.
    parent = 0
    if True:
        parent = lay.place(0x274, 0)
        st.write(parent, d(ui.vtable_of(lay, st, engine_list_box.PARENT_SLOTS | {0x130: "thiscall1"}, guests)))
        holder = 0
        if rng.random() < 0.6:
            holder = lay.place(4, 0)
            st.write(holder, d(ui.vtable_of(lay, st, {0x1C: "thiscall0"}, guests)))
        st.write(parent + 0x94, d(holder))
        st.write(parent + 0x9C, d(rng.choice((0, 0x1000, 0x1234))))
        st.write(parent + 0x98, d(holder))
    obj[FORM + 0x130:FORM + 0x134] = d(parent)
    st.write(a, obj)
    ctx["list-box-rows"] = struct.unpack("<i", bytes(obj[BASE + 0xD0:BASE + 0xD4]))[0]
    ctx["list-box-columns"] = struct.unpack("<i", bytes(obj[BASE + 0x58:BASE + 0x5C]))[0]
    # What the list box's paint, mouse and keys read, which its thunks reach
    # (engine_choice_draw.py).
    from . import engine_choice_draw
    engine_choice_draw.list_box_complete(rng, lay, st, a, places, guests, ctx, FORM, BASE, {0x130: "thiscall1"})
    return a


def value(rng, lay, st, base, edge, places, guests, ctx):
    if base in ("drop-list-x", "drop-list-y", "drop-list-press-x", "drop-list-press-y"):
        from . import engine_choice_draw
        return engine_choice_draw.list_value(rng, lay, st, base.replace("drop-list", "list-box"), edge, places,
                                             guests, ctx)
    if base in ("drop-list-scroll-how", "drop-list-scroll-value"):
        return engine_list_box.value(rng, lay, st, base.replace("drop-list", "list-box"), edge, places, guests, ctx)
    a = drop_list(rng, lay, st, edge, places, guests, ctx)
    return a + {"drop-list": 0, "drop-list-form": FORM, "drop-list-surface": FORM + 0x274, "drop-list-part": BASE}[base]
