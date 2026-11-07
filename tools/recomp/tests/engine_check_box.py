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
KINDS = {"popup-choices-memory": 1, "popup-choices-derived": 1, "popup-choices-full": 9, "popup-choices-kind": 3,
         "radio-list-memory": 2, "radio-list-derived": 1, "radio-list": 4, "radio-list-form": 4, "radio-list-part": 4,
         "check-box-part": 4, "control-parent-or-null": 3,
         "check-box-memory": 2, "check-box-derived": 1, "check-box": 4, "check-box-form": 4, "check-box-id": 3, "check-box-row": 3, "check-box-mask": 4}
ORDER = list(KINDS)
from . import drawing as _drawing
GUESTS = {k: (("thiscall0", None), ("cdecl1", None), ("menu_surface_rect", None), ("menu_surface_area", None)) + _drawing.GUESTS["drawing-font"] + _drawing.GUESTS["drawing-surface-live"] for k in ("check-box", "check-box-form", "check-box-part",
                                                                  "radio-list", "radio-list-form", "radio-list-part", "popup-choices-full")}
# The radio list (0x0061c7e0): the form at 0x28, the list's part at 0x5a0.
RADIO_SIZE, RADIO_FORM, RADIO_BASE = 0x69C, 0x28, 0x5A0
NAMES = (b"Mute music", b"Show animations", b"Always renegotiate deals", b"x", b"Show animations|F2", b"|right")


def d(v: int) -> bytes:
    return struct.pack("<I", v & M32)


def box(rng, lay, st, edge, places, guests, ctx, size=SIZE, FORM=FORM, BASE=BASE) -> int:
    from . import drawing, scenario_list, ui
    a = lay.place(size, 0)
    obj = Sparse(size)
    t = lay.place(12, 0)
    st.write(t, d(0) + d(FORM) + d(BASE))
    obj[0:4] = d(t)
    obj[4:0x14] = d(0) * 4
    obj[FORM:FORM + 4] = d(ui.vtable_of(lay, st, {0x124: "thiscall0"}, guests))
    obj[FORM - 4:FORM] = d(0)
    obj[BASE - 4:BASE] = d(0)
    n = (0, 1, 3, 8)[edge] if edge is not None else rng.randrange(9)
    # A radio list of more rows than its most a column (engine_choice_draw's
    # RADIO_PART: 10 or 18) splits them into columns; nothing bounds a
    # popup's rows.
    if FORM == RADIO_FORM and edge is None and rng.random() < 0.3:
        n = rng.randrange(11, 40)
    ids = rng.sample(range(0, 40), n)
    b = scenario_list.constructed(rng, places)
    scenario_list.nodes(rng, lay, st, places, [(i, rng.choice(NAMES), 0) for i in ids], b)
    b[0x18:0x1C] = d(0)
    obj[BASE + 0xC0:BASE + 0xF0] = b
    obj[BASE + 0xF0:BASE + 0xF4] = d(rng.getrandbits(n) if n else 0)
    obj[BASE + 0xF8:BASE + 0xFC] = d(0)
    # Its place and size, which the attach makes its window at, and its
    # styles and fonts, the list part's defaults.
    for at, v in ((0x28, 0), (0x2C, 0), (0x60, rng.randrange(40, 400)), (0x64, rng.randrange(20, 300))):
        obj[BASE + at:BASE + at + 4] = d(v)
    for k in range(3):
        obj[BASE + 0x74 + 4 * k:BASE + 0x78 + 4 * k] = d(drawing.value(rng, lay, st, "drawing-font", 2, places, guests, ctx)
                                                        if k == 0 else 0)
        for at, v in ((0x80, 0x80000000), (0x8C, -1), (0x98, 1), (0xA4, 1)):
            obj[BASE + at + 4 * k:BASE + at + 4 + 4 * k] = d(v)
    # The radio list's callback of its choice, none or one.
    if FORM == RADIO_FORM:
        obj[0x14:0x18] = d(guests["cdecl1"] if rng.random() < 0.6 else 0)
    obj[FORM + 0x130:FORM + 0x134] = d(0)
    st.write(a, obj)
    ctx["check-box-ids"] = ids
    # Its pictures, look and sizes, and its form's surface, which its
    # measure and draws read.
    from . import engine_choice_draw
    engine_choice_draw.complete(rng, lay, st, places, guests, ctx, edge, a, a + FORM, a + BASE, FORM == RADIO_FORM)
    return a


def choices(rng, lay, st, edge, ctx, memory=False, places=None, guests=None):
    """The popup's choices (ui.py's popup-choices), with each member's
    vbtable (CHOICES_VBTABLES), its rows' count in the shared list part and
    the picture grid's count at 0x128."""
    from . import ui
    a = lay.place(ui.CHOICES_SIZE, 0)
    if memory:
        st.write(a, rng.randbytes(ui.CHOICES_SIZE))
    for at, table in ui.CHOICES_VBTABLES.items():
        t = lay.place(12, 0)
        st.write(t, b"".join(d(v) for v in table))
        st.write(a + at, d(t))
    kind = ui.CHOICE_KINDS[edge] if edge is not None else rng.choice(ui.CHOICE_KINDS)
    ctx["popup-choices-kind"] = kind
    if not memory:
        from . import engine_choice_draw, scenario_list
        st.write(a + 0x204, d(kind))
        part, form = a + 4 + ui.CHOICES_VBTABLE[2], a + 4 + ui.CHOICES_VBTABLE[1]
        st.write(part + 0x60, d(rng.randrange(0, 400)) + d(rng.randrange(0, 300)))
        # The shared rows, which the radio list's and the check box's
        # measures go through.
        n = rng.randrange(0, 9)
        ids = rng.sample(range(0, 40), n)
        b = scenario_list.constructed(rng, places)
        scenario_list.nodes(rng, lay, st, places, [(i, rng.choice(NAMES), 0) for i in ids], b)
        b[0x18:0x1C] = d(0)
        st.write(part + 0xC0, bytes(b))
        ctx["check-box-ids"] = ids
        if kind in (1, 16):
            member = a + (0x84 if kind == 1 else 0x60)
            engine_choice_draw.complete(rng, lay, st, places, guests, ctx, None, member, form, part, kind == 16)
        if kind == 2:
            # The list box's (the choices themselves): what its measure
            # reads, and its form's flags and surface.
            from . import engine_list_box_draw
            engine_list_box_draw.measure_fields(rng, lay, st, a, part, places, guests, ctx, n)
            st.write(form + 0x9C, d(rng.choice((0, 0x20, 0x40))))
            st.write(form + 0x274, engine_choice_draw.surface_bytes(rng, lay, st, places, guests, ctx))
        st.write(a + 0x128, d(rng.randrange(0, 9)))
        # The list box's layout (0x14), which its draw rewrites.
        st.write(a + 0x14, d(rng.randrange(0, 4)))
    return a


def value(rng, lay, st, base, edge, places, guests, ctx):
    if base == "popup-choices-memory":
        # Its one call (0x0060f8cc, in popup_construct) pushes 1: no class
        # derives from the choices, so they are always the most derived.
        ctx["popup-choices-most-derived"] = 1
        return choices(rng, lay, st, None, ctx, memory=True, places=places, guests=guests)
    if base == "popup-choices-derived":
        return ctx["popup-choices-most-derived"]
    if base == "popup-choices-full":
        return choices(rng, lay, st, edge, ctx, places=places, guests=guests)
    if base == "popup-choices-kind":
        # popup_show passes the popup's kind (0x00611bc5, its +0x166c),
        # which popup_clear_choices and the script's reader set to 1, 2, 4
        # or 0x10 (civ3/ui/popup_reset.cpp, civ3/ui/popup_script.cpp); the
        # list box's (2) attach needs a list box of its own, which the
        # choices' test object is not (its own tests have one).
        kinds = (1, 4, 16)
        return kinds[edge] if edge is not None else rng.choice(kinds)
    if base in ("radio-list", "radio-list-form", "radio-list-part"):
        a = box(rng, lay, st, edge, places, guests, ctx, RADIO_SIZE, RADIO_FORM, RADIO_BASE)
        return a + {"radio-list": 0, "radio-list-form": RADIO_FORM, "radio-list-part": RADIO_BASE}[base]
    if base == "check-box-part":
        return box(rng, lay, st, edge, places, guests, ctx) + BASE
    if base == "control-parent-or-null":
        e = edge if edge is not None else rng.randrange(3)
        if e == 0:
            return 0
        p = lay.place(0x274, 0)
        st.write(p + 0x9C, d(0x1000 if e == 1 else rng.choice((0, 0x20, 0x40))))
        return p
    if base in ("radio-list-memory", "radio-list-derived"):
        if base == "radio-list-derived":
            return ctx["radio-list-most-derived"]
        derived = edge == 1 if edge is not None else rng.random() < 0.5
        a = lay.place(RADIO_SIZE, 0)
        st.write(a, rng.randbytes(RADIO_SIZE))
        t = lay.place(12, 0)
        st.write(t, d(0) + d(RADIO_FORM) + d(RADIO_BASE))
        if derived:
            st.write(a, d(t))
        else:
            # The list part's colours, which the constructor copies, as
            # its part's constructor (a stub here) leaves them.
            pass
        st.write(a + RADIO_BASE + 0x80, d(0x80000000))
        ctx["radio-list-most-derived"] = 0 if derived else 1
        return a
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
