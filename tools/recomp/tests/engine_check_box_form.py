"""The check box's form's states for the overrides suite
(civ3/ui/check_box_form.cpp, docs/re/engine-controls.md, "The check box's
form").

- check-box-shown: a box as its attach and its parent's open leave it,
  `this` its form: engine_check_box's box with rows (a box is shown with
  its rows, the preferences' and the game's options' lists), its cells'
  measure (check_box_measure: the gap the list part's reset gives, each
  cell's width and height, the rows of a column), the cursor's row and the
  hover's, its callbacks (none or one), its pictures, its form's surface
  (a text surface: the rows' draw writes their text) and its parent (a
  window whose slot 0x28 says whether it draws the box's background and
  whose surface the box's background is copied from), or, now and then,
  no parent (the form's methods run before it is attached only where the
  screen pumps its input with the box not yet made; a paint without one
  draws nothing);
- check-box-shown-surface, check-box-shown-part: its surface's part and
  its list's part (the deleting destructors' and the part's slots' `this`);
- check-box-x, check-box-y: a point in the box (the press's and the
  pointer's), in its cells or past the last row of a column;
- check-box-key: the keys the window gives its focused control: the
  space, the arrows and the keypad's, and others.
"""

from __future__ import annotations

import struct

from . import answers, drawing, engine_check_box, engine_fonts, engine_surface_text

M32 = 0xFFFFFFFF
FORM, BASE = engine_check_box.FORM, engine_check_box.BASE
KEYS = (0x20, 0x25, 0x26, 0x27, 0x28, 0x62, 0x64, 0x66, 0x68, 0x0D, 0x1B, 0x41, 0x09, 0x21, 0x69)

KINDS = {"check-box-shown": 6, "check-box-shown-surface": 2, "check-box-shown-part": 2, "check-box-x": 3,
         "check-box-y": 3, "check-box-key": len(KEYS)}
ORDER = list(KINDS)
_GUESTS = (("thiscall0", None), ("cdecl1", None), ("check_box_parent_draws", None),
           ("check_box_parent_draws_row", None), ("menu_surface_rect", None), ("menu_surface_area", None)) + tuple((g, None) for g in drawing.GUEST_NAMES + engine_fonts.NAMES)
GUESTS = {k: _GUESTS for k in KINDS}


def callbacks():
    from .gen_overrides import Guest, RESULT
    # The parent's slot 0x28 (with the box's form) and 0x2c (with the
    # form, a row's id, its focus and its rectangle): whether it draws the box's background or a row's
    # itself, which the screens' windows answer with a bool.
    bool_ = answers.one_of(0, 1, why="a window's own draw of a control's background, a bool")
    return {"check_box_parent_draws": Guest(1, RESULT + ("and eax, 1", "ret 4"), this=True, returns=bool_),
            "check_box_parent_draws_row": Guest(4, RESULT + ("and eax, 1", "ret 16"), this=True, returns=bool_)}


def d(v: int) -> bytes:
    return struct.pack("<I", v & M32)


def _surface_at(rng, lay, st, at, places, guests, ctx):
    """A form's surface at `at`, a text surface's fields after the form's
    surface vtable."""
    surface = engine_surface_text.value(rng, lay, st, "drawing-text-surface", None, places, guests, ctx)
    st.write(at, d(places["form_surface_vtable"]) + st.read_written(surface + 4, 0x2B4))


def shown(rng, lay, st, edge, places, guests, ctx) -> int:
    from .ui import vtable_of
    drawing.world(rng, lay, st, guests, places, ctx)
    a = engine_check_box.box(rng, lay, st, (1, 2, 3, 3, 2, 1)[edge] if edge is not None else rng.choice((1, 2, 3)),
                             places, guests, ctx)
    ids = ctx["check-box-ids"]
    n = len(ids)
    # The measure's cells: the gap of the list part's reset (6, from its
    # defaults), a cell's width (the widest text and the picture) and
    # height (a line's), and the rows of a column (one column, or two).
    columns = 2 if (edge == 4 or edge is None and rng.random() < 0.3) and n > 1 else 1
    column_rows = (n + columns - 1) // columns
    width, height = rng.randrange(40, 300), rng.randrange(12, 25)
    base = a + BASE
    st.write(base + 0x38, d(rng.choice((0, 4))))
    st.write(base + 0x44, d(rng.choice((0, 4))) + d(6))
    st.write(base + 0x58, d(columns) + d(column_rows))
    st.write(base + 0x68, d(width) + d(height))
    # The hover's row (none, or a row), and whether its sound has played.
    st.write(base + 0xF4, d(rng.choice((-1, rng.randrange(n)))) + d(rng.choice((0, -1))))
    # The cursor's row, its callbacks.
    st.write(a + 4, d(rng.randrange(n)))
    for at in (8, 0xC):
        st.write(a + at, d(guests["cdecl1"] if rng.random() < 0.6 else 0))
    # Its pictures, unchecked, checked and the mark, each a sprite.
    for k in range(3):
        sprite = drawing.value(rng, lay, st, "drawing-sprite", 2, places, guests, ctx)
        st.write(a + 0x10 + 4 * k, d(sprite))
    form = a + FORM
    _surface_at(rng, lay, st, form + 0x274, places, guests, ctx)
    parent = 0
    if edge != 5 and (edge is not None or rng.random() < 0.9):
        parent = lay.place(0x574, 0)
        st.write(parent, d(vtable_of(lay, st, {0x28: "check_box_parent_draws", 0x2C: "check_box_parent_draws_row"},
                                     guests)))
        _surface_at(rng, lay, st, parent + 0x274, places, guests, ctx)
    st.write(form + 0x130, d(parent))
    ctx["check-box-cells"] = (columns, column_rows, 6 + width, 6 + height)
    return a


def value(rng, lay, st, base, edge, places, guests, ctx):
    if base == "check-box-shown":
        return shown(rng, lay, st, edge, places, guests, ctx) + FORM
    if base == "check-box-shown-surface":
        return shown(rng, lay, st, edge, places, guests, ctx) + FORM + 0x274
    if base == "check-box-shown-part":
        return shown(rng, lay, st, edge, places, guests, ctx) + BASE
    if base in ("check-box-x", "check-box-y"):
        columns, rows, cell_w, cell_h = ctx["check-box-cells"]
        span = columns * cell_w if base == "check-box-x" else rows * cell_h
        e = edge if edge is not None else rng.randrange(3)
        return (0, span - 1, rng.randrange(span))[e]
    if base == "check-box-key":
        return KEYS[edge] if edge is not None else rng.choice(KEYS)
    raise AssertionError(base)
