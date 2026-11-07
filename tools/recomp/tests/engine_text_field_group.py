"""The text field group's states for the overrides suite
(civ3/ui/text_field_group.cpp, docs/re/engine-controls.md, "The text field
group").

- text-field-group-memory: the memory the popup's choices construct it in
  (their member at 0x17c, `this` the group; its vbptr and virtual bases
  the choices' own where it is not the most derived class);
- text-field-group-made, -made-form, -made-part: a group as the popup's
  script fills it (text_field_init) and its making leaves it, by itself,
  its form and its list part: its vbtable (the form at 0x8c, the list part
  at 0x604), its rows (the fields' names, a name list of the heap, none to
  ten), their labels (or none) and limits, its fields (edit fields of the
  heap with their deleting destructor, where it is made), its list part's
  measures, styles and fonts and its form's text surface and parent (a
  form with a surface);
- text-field-group-parent: the window the popup's choices make it in (the
  popup's form);
- text-field-text, -text-or-null: a field's default text or label, as the
  popup's script passes it: its caller's text (a city's name for the city's
  renaming), a buffer of entered_text, or none where the script has more
  fields than buffers (civ3/ui/popup_script.cpp).
"""

from __future__ import annotations

import struct

from . import drawing, engine_check_box_form, engine_fonts, engine_surface_text, scenario_list
from .state import Sparse

M32 = 0xFFFFFFFF
FORM, PART = 0x8C, 0x604
SIZE = PART + 0x100
TEXTS = (b"", b"Rome", b"A default text of a field")
NAMES = (b"Name:", b"Password:", b"", b"A longer label of a field")

KINDS = {"text-field-group-memory": 2, "text-field-group-made": 6, "text-field-group-made-form": 4,
         "text-field-group-made-part": 4, "text-field-group-parent": 1, "text-field-text": 3,
         "text-field-text-or-null": 4}
ORDER = list(KINDS)
_GUESTS = (("thiscall0", None), ("thiscall1", None), ("thiscall2", None), ("thiscall4", None)) + tuple(
    (g, None) for g in drawing.GUEST_NAMES + engine_fonts.NAMES)
GUESTS = {k: _GUESTS for k in KINDS}


def d(v: int) -> bytes:
    return struct.pack("<I", v & M32)


def _vtable(lay, st, guests, slots):
    from .ui import vtable_of
    return vtable_of(lay, st, slots, guests)


def _text_surface(rng, lay, st, places, guests, ctx, at, width, height):
    """A form's text surface at `at` whose jgl surface is `width` by
    `height`."""
    engine_check_box_form._surface_at(rng, lay, st, at, places, guests, ctx)
    jgl = st.read_word32(at + 4)
    if jgl:
        st.write(jgl + 0xC, d(width) + d(height))


def _parent(rng, lay, st, places, guests, ctx):
    if "text-field-group-parent" in ctx:
        return ctx["text-field-group-parent"]
    a = lay.place(0x574, 0)
    st.write(a, d(_vtable(lay, st, guests, {0x28: "thiscall1"})))
    st.write(a + 0x9C, d(rng.choice((0, 0x1000))))
    _text_surface(rng, lay, st, places, guests, ctx, a + 0x274, 640, 480)
    ctx["text-field-group-parent"] = a
    return a


def group(rng, lay, st, edge, places, guests, ctx) -> int:
    drawing.world(rng, lay, st, guests, places, ctx)
    engine_fonts.world(rng, lay, st, guests, places, ctx)
    a = lay.place(SIZE, 0)
    obj = Sparse(SIZE)
    t = lay.place(12, 0)
    st.write(t, d(0) + d(FORM) + d(PART))
    obj[0:4] = d(t)
    e = edge if edge is not None else rng.randrange(6)
    n = (0, 1, 2, 10, 4, 3)[e] if edge is not None else rng.randrange(11)
    made = e not in (0,) and rng.random() < 0.7
    for k in range(10):
        field = 0
        if k < n and made:
            field = lay.place(0x20, 0)
            st.write(field, d(_vtable(lay, st, guests, {0: "thiscall1"})))
        obj[4 + 4 * k:8 + 4 * k] = d(field)
        label = 0
        if k < n and rng.random() < 0.8:
            text = rng.choice(NAMES)
            label = lay.place(len(text) + 1, 0)
            st.write(label, text + b"\0")
        # A label may be given before its field is added
        # (text_field_group_set_label).
        if k >= n and rng.random() < 0.2:
            label = lay.place(6, 0)
            st.write(label, b"Name:\0")
        obj[0x2C + 4 * k:0x30 + 4 * k] = d(label)
        obj[0x54 + 4 * k:0x58 + 4 * k] = d(rng.choice((10, 0x1F, 0x104)) if k < n else 10)
    obj[0x7C:0x88] = d(rng.randrange(0, 200)) + d(rng.randrange(10, 200)) + d(rng.getrandbits(32))
    # Its form: a vtable, its parent and its text surface.
    form = FORM
    obj[form:form + 4] = d(_vtable(lay, st, guests, {4: "thiscall1", 8: "thiscall0"}))
    obj[form + 0x130:form + 0x134] = d(_parent(rng, lay, st, places, guests, ctx))
    st.write(a, obj)
    width, height = rng.randrange(100, 500), rng.randrange(20, 300)
    _text_surface(rng, lay, st, places, guests, ctx, a + form + 0x274, width, height)
    # Its list part: its rows (the fields' names), its place, measures,
    # flags, styles and fonts.
    p = a + PART
    part = Sparse(0x100)
    part[0:4] = d(_vtable(lay, st, guests, {0: "thiscall1"}))
    b = scenario_list.constructed(rng, places)
    scenario_list.nodes(rng, lay, st, places, [(k, rng.choice(NAMES), 0) for k in range(n)], b)
    b[0x18:0x1C] = d(0)
    part[0xC0:0xF0] = b
    # The list part's flags: its reset's, with 0x1000 where the popup's
    # fields are passwords [guess]; its cells are its rows in one column
    # (+0x50), as the list part's reset leaves them, at most ten.
    part[0x24:0x28] = d(rng.choice((0, 0x1000)))
    part[0x28:0x30] = d(rng.randrange(0, 600)) + d(rng.randrange(0, 400))
    part[0x30:0x38] = d(rng.choice((0, width))) + d(rng.choice((0, height)))
    part[0x38:0x3C] = d(rng.randrange(0, 8))
    part[0x44:0x4C] = d(rng.randrange(0, 6)) + d(rng.choice((0, 3, 6)))
    part[0x50:0x58] = d(1) + d(rng.choice((1, 4, 10)))
    for at in range(0x58, 0x74, 4):
        part[at:at + 4] = d(rng.randrange(1, 64))
    part[0x58:0x60] = d(rng.randrange(0, 3)) + d(rng.randrange(0, 4))
    part[0x68:0x70] = d(rng.randrange(40, 300)) + d(rng.randrange(14, 30))
    for k in range(3):
        part[0x74 + 4 * k:0x78 + 4 * k] = d(engine_fonts.font(rng, lay, st, guests, force_live=True) if k == 0 or rng.random() < 0.7 else 0)
    for k in range(12):
        part[0x80 + 4 * k:0x84 + 4 * k] = d(rng.choice((-1, 0x80000000 | rng.randrange(0x8000))))
    for at in (0x70, 0xB0, 0xB4, 0xB8):
        part[at:at + 4] = d(rng.choice((-1, 0x80000000 | rng.randrange(0x8000))))
    st.write(p, part)
    st.write(p - 4, d(0))
    st.write(a + form - 4, d(0))
    return a


def value(rng, lay, st, base, edge, places, guests, ctx):
    if base == "text-field-group-memory":
        a = lay.place(SIZE, 0)
        st.write(a, rng.randbytes(SIZE))
        # Not the most derived class: the choices' vbtable places its bases.
        t = lay.place(12, 0)
        st.write(t, d(0) + d(FORM) + d(PART))
        st.write(a, d(t))
        return a
    if base == "text-field-group-parent":
        return _parent(rng, lay, st, places, guests, ctx)
    if base in ("text-field-text", "text-field-text-or-null"):
        if base == "text-field-text-or-null" and (edge == 3 or edge is None and rng.random() < 0.1):
            return 0
        words = TEXTS[edge] if edge is not None and edge < len(TEXTS) else rng.choice(TEXTS)
        # Where a city's name would be in its city (0x1e0), with nothing of
        # the state's around it: the text is the only thing the code reads,
        # and the games' one text of a city is its name.
        a = lay.place(0x1e0 + 0x400, 0) + 0x1e0
        st.write(a, words + b"\0")
        # The label's setter copies it to the heap, which may have no room.
        if base == "text-field-text" and (edge == 2 or edge is None and rng.random() < 0.05):
            ctx["allocation-limit"] = 0
        return a
    a = group(rng, lay, st, edge, places, guests, ctx)
    if base == "text-field-group-made-part":
        # Its making's fields' texts are allocated unchecked (their limit's
        # setter): the game would crash where one is not had.
        ctx["allocations-hold"] = True
    return a + {"text-field-group-made": 0, "text-field-group-made-form": FORM,
                "text-field-group-made-part": PART}[base]
