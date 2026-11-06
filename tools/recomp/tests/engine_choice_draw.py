"""The radio list's and the check box's states as they are drawn, for the
overrides suite (civ3/ui/choice_lists_draw.cpp, docs/re/engine-controls.md,
"The radio list's and the check box's drawing").

- radio-list-drawn, radio-list-drawn-form, check-box-drawn: a list
  (engine_check_box.py's box) as it is shown: its pictures (the engine's
  text sprites, cut 32 by 32, or the front end's 16 by 16, or none before
  they are cut), its callbacks and colours, its rows' lines as the radio
  list's measure leaves them (one or more; the check box's adds leave 0,
  which nothing changes), its list part's look, place, margins and sizes
  as the attach and the measures leave them (a column's rows at least
  one, columns at least one), its chosen row (the radio list's: none or a
  row; the check box's mask stays its marks), the row under the mouse
  and the last one, its form's vtable (its refresh), its form's surface
  a drawing surface whose jgl surface has the list's size, and its parent
  (a window whose slots 0x28 and 0x2c draw the list's background and a
  row, or decline, and whose surface the background is copied from);
- choice-row: a row the list's methods draw: one of its rows, none (-1,
  the chosen row of a radio list without one), or past the last;
- choice-x, choice-y: the mouse's place in the list's window, over it or
  off it (unclipped while it holds the input); choice-press-x and -y over
  it, where a press reaches the window;
- choice-key: the keys the radio list's form gets, the arrows and the
  keypad's among them.
"""

from __future__ import annotations

import struct

M32 = 0xFFFFFFFF
KINDS = {"radio-list-drawn": 6, "radio-list-drawn-form": 6, "check-box-drawn": 6, "choice-row": 5, "choice-x": 6,
         "choice-y": 6, "choice-press-x": 3, "choice-press-y": 3, "choice-key": 10}
ORDER = list(KINDS)
from . import drawing as _drawing
_G = _drawing.GUESTS["drawing-surface-live"] + (
    ("thiscall0", None), ("thiscall1", None), ("cdecl1", None), ("choice_parent_paint", None),
    ("choice_parent_row", None), ("menu_surface_rect", None), ("menu_surface_area", None))
GUESTS = {k: _G for k in ("radio-list-drawn", "radio-list-drawn-form", "check-box-drawn")}
NAMES = (b"Mute music", b"Show animations|F2", b"Always renegotiate deals", b"x", b"|right")


def d(v: int) -> bytes:
    return struct.pack("<I", v & M32)


def callbacks():
    from .gen_overrides import Guest, RESULT
    from . import answers
    why = "the parent's slots 0x28 and 0x2c: whether it drew the list's background or a row itself"
    return {"choice_parent_paint": Guest(1, RESULT + ("and eax, 1", "ret 4"), this=True,
                                         returns=answers.one_of(0, 1, why=why)),
            "choice_parent_row": Guest(4, RESULT + ("and eax, 1", "ret 16"), this=True,
                                       returns=answers.one_of(0, 1, why=why))}


def surface_bytes(rng, lay, st, places, guests, ctx, size=None):
    """A drawing surface of the drawing world's, as its form holds it. A
    list's own has the list's size, and as the data region cannot hold its
    pixels, one row of them that every row shares (a pitch of 0), with room
    on either side for the dotted frame around a row that starts left of
    the list."""
    surface = _drawing.value(rng, lay, st, "drawing-surface-live", 2, places, guests, ctx)
    data = bytearray(st.read_written(surface, 0x2b8))
    if size:
        # Its jgl surface also gives its rectangle (slot 0xd0 into a
        # rectangle, 0xd4 its address), as engine_menus.drawn's.
        w = _drawing.world(rng, lay, st, guests, places, ctx)
        jgl = struct.unpack_from("<I", data, 4)[0]
        pixels = lay.place(0xA00, 0)
        st.write(pixels, bytes(0xA00))
        inner = bytearray(st.read_written(jgl + 4, 0x20))
        struct.pack_into("<3i", inner, 8, size[0], size[1], 0)
        struct.pack_into("<I", inner, 0x1C, pixels + 0x40)
        table = _drawing.table(lay, st, guests, w["surface_slots"] | {0xc4: "drawing_ok0", 0xd0: "menu_surface_rect",
                                                                        0xd4: "menu_surface_area"})
        own = lay.place(0x34, 0)
        st.write(own, d(table) + bytes(inner) + struct.pack("<4i", 0, 0, size[0], size[1]))
        struct.pack_into("<I", data, 4, own)
    return bytes(data)


def images(rng, lay, st, edge):
    from . import engine_menus
    size = (32, 16, 0, 32, 16, 32)[edge] if edge is not None else rng.choice((32, 32, 16, 0))
    if size == 0:
        return [0, 0, 0]
    out = []
    for _ in range(3):
        a = lay.place(0x2C, 0)
        st.write(a, engine_menus.sprite(size, size, 0))
        out.append(a)
    return out


def complete(rng, lay, st, places, guests, ctx, edge, member, form, part, radio):
    """A radio list's or a check box's (`member`, its form and its list's
    part at those addresses) pictures, callbacks, rows' lines, look and
    sizes as the attach and the measures leave them, and its form's
    surface; the rows' count is ctx's check-box-ids'."""
    from . import scenario_list
    n = len(ctx["check-box-ids"])
    pics = images(rng, lay, st, edge)
    if radio:
        st.write(member + 4, b"".join(d(x) for x in pics))
        st.write(member + 0x10, d(guests["cdecl1"] if rng.random() < 0.5 else 0)
                 + d(guests["cdecl1"] if rng.random() < 0.5 else 0))
        st.write(member + 0x18, d(0x80000000) + d(0x80000000))
        st.write(member + 0x20, d(scenario_list.string(rng, lay, st, b"mouseover")))
    else:
        st.write(member + 0x10, b"".join(d(x) for x in pics))
    # The rows' lines, by the radio list's measure (at least one), or as the
    # check box's adds leave them (0).
    node = struct.unpack("<I", st.read_written(part + 0xC0 + scenario_list.L_FIRST, 4))[0] if n else 0
    for _ in range(n):
        item = struct.unpack("<I", st.read_written(node + 8, 4))[0]
        st.write(item + 8, d(rng.choice((1, 1, 1, 2, 3)) if radio else 0))
        node = struct.unpack("<I", st.read_written(node + 0xC, 4))[0]
    look = rng.randrange(8)
    width = rng.choice((0, rng.randrange(200, 400)))
    height = rng.choice((0, rng.randrange(60, 300)))
    margin, gap = rng.randrange(0, 9), rng.randrange(0, 11)
    # The columns and a column's rows as the measures leave them: the radio
    # list's split its rows into columns of at most its most; the check
    # box's one column of them all, its columns the part's (one).
    most = rng.randrange(1, 9)
    columns, column_rows = 1, max(n, 1)
    if radio:
        column_rows = min(n, most)
        if column_rows < n:
            columns = n // column_rows + 1
            column_rows = n // columns
            if columns * column_rows < n:
                column_rows += 1
        column_rows = max(column_rows, 1)
    # A row's height of its own, or the pictures' (-1), none without
    # pictures, which then leaves the surface's baseline height, 0 for a
    # font without its jgl font; a fixed height divides by it, and its
    # lists have a height of their own.
    own = rng.choice((-1, -1, rng.randrange(4, 31)))
    if not pics[0] and own == -1 and look & 1 and height:
        own = rng.randrange(4, 31)
    row_height = rng.randrange(8, 33) if pics[0] or own != -1 else rng.choice((0, 12))
    column_width = rng.randrange(20, 60)
    window_width = columns * (column_width + gap) + 2 * margin
    window_height = column_rows * (row_height + gap)
    st.write(part + 0x24, bytes((look,)))
    st.write(part + 0x30, struct.pack("<2i", width, height))
    st.write(part + 0x38, struct.pack("<i", rng.choice((0, 0, 16, 32))))
    st.write(part + 0x44, struct.pack("<4i", margin, gap, own, columns))
    st.write(part + 0x54, struct.pack("<i", most))
    st.write(part + 0x58, struct.pack("<2i", columns, column_rows))
    st.write(part + 0x60, struct.pack("<4i", window_width, window_height, column_width, row_height))
    st.write(part + 0xBC, d(rng.choice((-1, -1, 0x80007BFF))))
    # Its fonts and text styles, the list part's defaults.
    st.write(part + 0x74, d(_drawing.value(rng, lay, st, "drawing-font", 2, places, guests, ctx)) + d(0) + d(0))
    for at, v in ((0x80, 0x80000000), (0x8C, -1), (0x98, 1), (0xA4, 1)):
        st.write(part + at, d(v) * 3)
    ctx["choice-size"] = (window_width, window_height)
    st.write(form + 0x274, surface_bytes(rng, lay, st, places, guests, ctx, (window_width, window_height)))


def drawn(rng, lay, st, edge, places, guests, ctx, radio: bool) -> int:
    """engine_check_box.box's list, completed (complete), with its chosen
    row, its hovered rows, its form's vtable and event hook, and its
    parent."""
    from . import engine_check_box as cb
    size, form, base = (cb.RADIO_SIZE, cb.RADIO_FORM, cb.RADIO_BASE) if radio else (cb.SIZE, cb.FORM, cb.BASE)
    a = cb.box(rng, lay, st, edge if edge is None else min(edge, 3), places, guests, ctx, size, form, base)
    p = a + base
    n = len(ctx["check-box-ids"])
    ctx["choice-count"] = n
    rows = list(range(n))
    if radio:
        st.write(p + 0xF0, d(rng.choice([-1] + rows)))
    st.write(p + 0xF4, d(rng.choice([-1, -1] + rows)) + d(rng.choice([-1, -1] + rows)))
    f = a + form
    st.write(f, d(_drawing.table(lay, st, guests, {0x124: "thiscall0"})))
    hook = 0
    if rng.random() < 0.5:
        hook = lay.place(4, 0)
        st.write(hook, d(_drawing.table(lay, st, guests, {0x1C: "thiscall0"})))
    st.write(f + 0x4C, d(hook))
    # Its parent, which can draw the background and the rows itself.
    parent = 0
    if rng.random() < 0.9:
        parent = lay.place(0x274 + 0x2b8, 0)
        st.write(parent, d(_drawing.table(lay, st, guests, {0x28: "choice_parent_paint", 0x2C: "choice_parent_row",
                                                          0xD4: "thiscall1"})))
        st.write(parent + 0x274, surface_bytes(rng, lay, st, places, guests, ctx))
    st.write(f + 0x130, d(parent))
    return a


def value(rng, lay, st, base, edge, places, guests, ctx):
    from . import engine_check_box as cb
    if base in LIST_KINDS:
        return list_value(rng, lay, st, base, edge, places, guests, ctx)
    if base == "radio-list-drawn":
        return drawn(rng, lay, st, edge, places, guests, ctx, True)
    if base == "radio-list-drawn-form":
        return drawn(rng, lay, st, edge, places, guests, ctx, True) + cb.RADIO_FORM
    if base == "check-box-drawn":
        return drawn(rng, lay, st, edge, places, guests, ctx, False)
    if base == "choice-row":
        n = ctx["choice-count"]
        e = edge if edge is not None else rng.randrange(5)
        if e == 0 and n:
            return rng.randrange(n)
        return ((-1, n - 1, n, 0, -1)[e] if n else (-1, 0, 0, -1, 1)[e]) & M32
    if base in ("choice-x", "choice-y"):
        size = max(ctx["choice-size"][base == "choice-y"], 1)
        values = (-5, 0, size // 2, size - 1, size, size + 30)
        v = values[edge % len(values)] if edge is not None else rng.choice(values + (rng.randrange(size),) * 3)
        return v & M32
    if base in ("choice-press-x", "choice-press-y"):
        # A press is the window's only while the mouse is over it.
        size = max(ctx["choice-size"][base == "choice-press-y"], 1)
        values = (0, size // 2, size - 1)
        return values[edge] if edge is not None else rng.randrange(size)
    if base == "choice-key":
        keys = (0x25, 0x26, 0x27, 0x28, 0x62, 0x64, 0x66, 0x68, 0x0D, 0x41)
        return keys[edge] if edge is not None else rng.choice(keys + (rng.randrange(0x08, 0x80),))
    raise AssertionError(base)


# The list box's paint, mouse and keys (civ3/ui/list_box_input.cpp).
LIST_KINDS = {"list-box-drawn-form": 6, "list-box-x": 6, "list-box-y": 6, "list-box-press-x": 3,
              "list-box-press-y": 3, "list-box-key": 12}
KINDS |= LIST_KINDS
ORDER += list(LIST_KINDS)
LIST_GUESTS = _drawing.GUESTS["drawing-surface-live"] + (
    ("thiscall0", None), ("thiscall1", None), ("thiscall2", None), ("cdecl1", None), ("choice_parent_paint", None),
    ("list_box_paint_hook", None), ("menu_surface_rect", None), ("menu_surface_area", None))
GUESTS["list-box-drawn-form"] = LIST_GUESTS


def list_callbacks():
    from .gen_overrides import Guest, RESULT
    from . import answers
    return {"list_box_paint_hook": Guest(4, RESULT + ("and eax, 1", "ret"),
                                         returns=answers.one_of(0, 1, why="whether the hook drew the background"))}


def list_box_complete(rng, lay, st, a, places, guests, ctx, form_at=None, part_at=None,
                      parent_slots=None):
    """A list box (engine_list_box.box's) as it is shown: its look, its
    marks (a box of several choices), its first row shown and the rows
    that fit, its sound, frame sprites and background hook, its list
    part's top margin, margins, sizes, colours and frame as its owner and
    its draw set them, the row under the mouse, its form's flags and
    surface, and its parent (none, or a window that can draw its
    background, with its own surface and holder). Its form and list's part
    are at `form_at` and `part_at` where its class has its virtual bases
    elsewhere (the picker's drop list's), its parent with `parent_slots`
    too."""
    from . import engine_list_box as lb, engine_menus, scenario_list
    form, part = a + (form_at or lb.FORM), a + (part_at or lb.BASE)
    n = ctx["list-box-rows"]
    rows = list(range(n))
    st.write(a + 8, bytes((rng.randrange(2),)))
    st.write(a + 0xC, d(rng.choice((0, 1))))
    st.write(a + 0x2C, d(rng.choice([0, 0] + rows)))
    st.write(a + 0x30, d(rng.randrange(1, max(2, n + 1))))
    st.write(a + 0x44, d(scenario_list.string(rng, lay, st, b"mouseover")))
    frame = 0
    if rng.random() < 0.3:
        frame = lay.place(9 * 4, 0)
        for k in range(9):
            s = lay.place(0x2C, 0)
            st.write(s, engine_menus.sprite(8, 8, 0))
            st.write(frame + 4 * k, d(s))
    st.write(a + 0x48, d(frame))
    st.write(a + 0x54, d(guests["list_box_paint_hook"] if rng.random() < 0.3 else 0))
    # The rows' marks (their items' word at +8), set in a box of several.
    node = struct.unpack("<I", st.read_written(part + 0xC0 + scenario_list.L_FIRST, 4))[0] if n else 0
    for _ in range(n):
        item = struct.unpack("<I", st.read_written(node + 8, 4))[0]
        st.write(item + 8, d(rng.randrange(2)))
        node = struct.unpack("<I", st.read_written(node + 0xC, 4))[0]
    st.write(part + 0x24, bytes((rng.randrange(8),)))
    st.write(part + 0x3C, d(rng.choice((0, 0, 4))))
    st.write(part + 0x44, d(rng.randrange(0, 6)) + d(rng.randrange(0, 6)))
    cw, rh = rng.randrange(20, 120), rng.randrange(8, 24)
    st.write(part + 0x68, d(cw) + d(rh) + d(rng.choice((0, 0x7BFF))))
    st.write(part + 0xB0, d(0x80000000) + d(0x80007BFF) + d(rng.randrange(0, 3)))
    st.write(part + 0xF4, d(rng.choice([-1, -1] + rows)))
    # The selected row: none, or one, the last as often as all the others.
    if n:
        st.write(part + 0xF0, d(rng.choice([-1, n - 1, n - 1] + rows)))
    width = 2 * cw
    height = max(1, n) * (rh + 4)
    ctx["list-box-size"] = (width, height)
    flags = struct.unpack("<I", st.read_written(form + 0x9C, 4))[0]
    st.write(form + 0x9C, d(flags | (0x80000 if rng.random() < 0.4 else 0)))
    st.write(form + 0x274, surface_bytes(rng, lay, st, places, guests, ctx, (width, height)))
    parent = struct.unpack("<I", st.read_written(form + 0x130, 4))[0]
    if parent:
        big = lay.place(0x274 + 0x2b8, 0)
        slots = dict(lb.PARENT_SLOTS) | {0x28: "choice_parent_paint", 0xD4: "thiscall1"} | (parent_slots or {})
        st.write(big, d(_drawing.table(lay, st, guests, slots)))
        for at in (0x94, 0x98, 0x9C):
            st.write(big + at, st.read_written(parent + at, 4))
        st.write(big + 0x274, surface_bytes(rng, lay, st, places, guests, ctx))
        st.write(form + 0x130, d(big))


def list_value(rng, lay, st, base, edge, places, guests, ctx):
    from . import engine_list_box as lb
    if base == "list-box-drawn-form":
        return lb.box(rng, lay, st, edge if edge is None else min(edge, 3), places, guests, ctx) + lb.FORM
    if base in ("list-box-x", "list-box-y"):
        size = max(ctx["list-box-size"][base == "list-box-y"], 1)
        values = (-5, 0, size // 2, size - 1, size, size + 30)
        v = values[edge % len(values)] if edge is not None else rng.choice(values + (rng.randrange(size),) * 3)
        return v & M32
    if base in ("list-box-press-x", "list-box-press-y"):
        size = max(ctx["list-box-size"][base == "list-box-press-y"], 1)
        return (0, size // 2, size - 1)[edge] if edge is not None else rng.randrange(size)
    if base == "list-box-key":
        keys = (0x25, 0x26, 0x27, 0x28, 0x62, 0x64, 0x66, 0x68, 0x41, 0x6C, 0x61, 0x40041)
        return keys[edge] if edge is not None else rng.choice(keys + (rng.randrange(0x08, 0x80),))
    raise AssertionError(base)
