"""The check box's states for the overrides suite (civ3/ui/check_box.cpp,
docs/re/engine-controls.md, "The check box").

- check-box: a box as its constructor and its adds leave it: its vbtable
  (the form at 0x20, the list's part at 0x598), its fields and pictures,
  its form's vtable (its refresh), and its list's part, whose rows are a
  name list of a few rows (the preferences' boxes have up to eight) and
  whose `selected` is the mask of their marks, a bit by row;
- check-box-memory, check-box-derived: the memory a box is constructed in
  and whether it is the most derived class: a class derived from it (the
  popup's choices, 0x00619209) has set its vbptr and made the virtual bases
  before it calls the box's constructor with 0;
- check-box-form: such a box's form, which its form's destructor is called
  with;
- check-box-id: a row's id, the first's or the last's, or one no row has;
- check-box-row: a row's index, the box's next one (its add marks the row
  it adds) or one past it;
- check-box-mask: the marks check_box_set_checked's callers set: the
  preferences' flags' bits.
"""

from __future__ import annotations

import struct

from .state import Sparse

M32 = 0xFFFFFFFF
SIZE, FORM, BASE = 0x694, 0x20, 0x598
KINDS = {"check-box-memory": 2, "check-box-derived": 1, "check-box": 4, "check-box-form": 4, "check-box-id": 3, "check-box-row": 3, "check-box-mask": 4}
ORDER = list(KINDS)
GUESTS = {"check-box": (("thiscall0", None),), "check-box-form": (("thiscall0", None),)}
NAMES = (b"Mute music", b"Show animations", b"Always renegotiate deals", b"x")


def d(v: int) -> bytes:
    return struct.pack("<I", v & M32)


def box(rng, lay, st, edge, places, guests, ctx) -> int:
    from . import scenario_list, ui
    a = lay.place(SIZE, 0)
    obj = Sparse(SIZE)
    t = lay.place(12, 0)
    st.write(t, d(0) + d(FORM) + d(BASE))
    obj[0:4] = d(t)
    obj[4:0x10] = d(0) * 3
    for k in range(3):
        obj[0x10 + 4 * k:0x14 + 4 * k] = d(lay.place(0x2C, 0))
    obj[FORM:FORM + 4] = d(ui.vtable_of(lay, st, {0x124: "thiscall0"}, guests))
    obj[FORM - 4:FORM] = d(0)
    obj[BASE - 4:BASE] = d(0)
    n = (0, 1, 3, 8)[edge] if edge is not None else rng.randrange(9)
    ids = rng.sample(range(0, 40), n)
    b = scenario_list.constructed(rng, places)
    scenario_list.nodes(rng, lay, st, places, [(i, rng.choice(NAMES), 0) for i in ids], b)
    b[0x18:0x1C] = d(0)
    obj[BASE + 0xC0:BASE + 0xF0] = b
    obj[BASE + 0xF0:BASE + 0xF4] = d(rng.getrandbits(n) if n else 0)
    obj[BASE + 0xF8:BASE + 0xFC] = d(0)
    st.write(a, obj)
    ctx["check-box-ids"] = ids
    return a


def value(rng, lay, st, base, edge, places, guests, ctx):
    if base == "check-box-memory":
        derived = edge == 1 if edge is not None else rng.random() < 0.5
        a = lay.place(SIZE, 0)
        st.write(a, rng.randbytes(SIZE))
        if derived:
            t = lay.place(12, 0)
            st.write(t, d(0) + d(FORM) + d(BASE))
            st.write(a, d(t))
        ctx["check-box-most-derived"] = 0 if derived else 1
        return a
    if base == "check-box-derived":
        return ctx["check-box-most-derived"]
    if base == "check-box":
        return box(rng, lay, st, edge, places, guests, ctx)
    if base == "check-box-form":
        return box(rng, lay, st, edge, places, guests, ctx) + FORM
    if base == "check-box-id":
        ids = ctx["check-box-ids"]
        e = edge if edge is not None else rng.randrange(3)
        if e < 2 and ids:
            return ids[0 if e == 0 else -1]
        missing = 0
        while missing in ids:
            missing += 1
        return missing
    if base == "check-box-row":
        n = len(ctx["check-box-ids"])
        e = edge if edge is not None else rng.randrange(3)
        return rng.randrange(n) if e == 0 and n else (n if e == 1 else n + 1)
    if base == "check-box-mask":
        return (0, 1, 0xFF, 0x5A)[edge] if edge is not None else rng.getrandbits(8)
    raise AssertionError(base)
