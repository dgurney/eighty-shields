"""The list box's states for the overrides suite, as its form's part's
methods and its vtables' thunks see it (civ3/ui/list_box_form.cpp,
docs/re/engine-controls.md, "The list box's form").

- list-box-form, list-box-surface, list-box-part: a list box (ui.py's
  list-box) as it is shown, by its form, its form's surface or its list's
  part, which its thunks are called with: its vtordisps zero (a list box
  is the most derived class of the objects the engine makes of it), its
  own vtable (its row's draw at slot 0), its form's vtable (the slots its
  methods call of it) and flags, and its parent, none or a window with the
  slots the box's methods call and the holder it notifies;
- list-box-scroll-how, list-box-scroll-value: a scroll bar's notice to the
  box (window_scroll's: by a column, -2, or to a row, -1, and others the
  box ignores) and its value, a row or a column of the box's.
"""

from __future__ import annotations

import struct

M32 = 0xFFFFFFFF
# ui.py's LIST_BOX_FORM and LIST_BOX_BASE (ui imports this module).
FORM, BASE = 0x64, 0x5DC
KINDS = {"list-box-form": 4, "list-box-surface": 4, "list-box-part": 4, "list-box-scroll-how": 4,
         "list-box-scroll-value": 4}
ORDER = list(KINDS)
from . import engine_choice_draw as _choice
_G = (("thiscall0", None), ("thiscall1", None), ("thiscall2", None), ("cdecl1", None)) + _choice.LIST_GUESTS
GUESTS = {"list-box-form": _G, "list-box-surface": _G, "list-box-part": _G}
FORM_SLOTS = {0x20: "thiscall0", 0x24: "thiscall1", 0x78: "thiscall2", 0x98: "thiscall2", 0xE8: "thiscall2"}
PARENT_SLOTS = {0x20: "thiscall0", 0x24: "thiscall1", 0x74: "thiscall2", 0x100: "thiscall2", 0x104: "thiscall1",
                0x108: "thiscall2", 0x10C: "thiscall1"}


def d(v: int) -> bytes:
    return struct.pack("<I", v & M32)


def box(rng, lay, st, edge, places, guests, ctx) -> int:
    from . import ui
    a = lay.place(ui.LIST_BOX_SIZE, 0)
    obj = ui.list_box_bytes(rng, lay, st, edge, places, guests, slots=FORM_SLOTS)
    obj[0:4] = d(ui.vtable_of(lay, st, {0: "thiscall1"}, guests))
    obj[FORM - 4:FORM] = d(0)
    # Its callback of a chosen row (0x5c), none or one.
    obj[0x5C:0x60] = d(guests["cdecl1"] if rng.random() < 0.5 else 0)
    obj[BASE - 4:BASE] = d(0)
    obj[FORM + 0x9C:FORM + 0xA0] = d(rng.choice((0, 8, 0x40, 0x48, 0x28, 0x1048)))
    if rng.random() < 0.8:
        parent = lay.place(0x274, 0)
        st.write(parent, d(ui.vtable_of(lay, st, PARENT_SLOTS, guests)))
        holder = 0
        if rng.random() < 0.6:
            holder = lay.place(4, 0)
            st.write(holder, d(ui.vtable_of(lay, st, {0x1C: "thiscall0"}, guests)))
        st.write(parent + 0x94, d(holder))
        st.write(parent + 0x9C, d(rng.choice((0, 0x1000, 0x1234))))
        st.write(parent + 0x98, d(holder))
        obj[FORM + 0x130:FORM + 0x134] = d(parent)
    else:
        obj[FORM + 0x130:FORM + 0x134] = d(0)
    st.write(a, obj)
    rows = struct.unpack("<i", bytes(obj[BASE + 0xD0:BASE + 0xD4]))[0]
    ctx["list-box-rows"] = rows
    ctx["list-box-columns"] = struct.unpack("<i", bytes(obj[BASE + 0x58:BASE + 0x5C]))[0]
    # What its paint, mouse and keys read (engine_choice_draw.py).
    from . import engine_choice_draw
    engine_choice_draw.list_box_complete(rng, lay, st, a, places, guests, ctx)
    return a


def value(rng, lay, st, base, edge, places, guests, ctx):
    if base == "list-box-form":
        return box(rng, lay, st, edge, places, guests, ctx) + FORM
    if base == "list-box-surface":
        return box(rng, lay, st, edge, places, guests, ctx) + FORM + 0x274
    if base == "list-box-part":
        return box(rng, lay, st, edge, places, guests, ctx) + BASE
    if base == "list-box-scroll-how":
        return ((-2, -1, 0, 3)[edge] if edge is not None else rng.choice((-2, -1, -1, 0, 3))) & M32
    if base == "list-box-scroll-value":
        rows = max(ctx["list-box-rows"], 1)
        return (0, rows - 1, rows // 2, 1)[edge] if edge is not None else rng.randrange(rows)
    raise AssertionError(base)
