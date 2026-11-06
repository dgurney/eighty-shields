"""The list box's measure and its row's draw, for the overrides suite
(civ3/ui/list_box_draw.cpp, docs/re/engine-controls.md, "The list box's
measure and row").

- list-box-measured: a list box (engine_list_box.box's) as its owner leaves
  it for the measure: its rows' texts (some with a part after a '|') and
  lines (what their adds left, at least one) and its lines their sum, its
  list part's look, size, margins, gap, indent, columns and a column's
  most rows as the part's reset and its owners set them (a row's height of
  its own, -1 or the scenario screen's 0x1e; a column at least), its fonts
  (the drawing world's) and text styles, its chosen row's frame's
  thickness (the look's 2, or the scenario screen's 0), and its form's
  flags, with the scroll bar's room outside it or not;
- list-box-drawn: the same box as it is shown (its measure's sizes), with
  what its row's draw reads too: the chosen row's colours (its text's, or
  -1 for the background's; its fill's, or -1 for none, and its tint), the
  frame's colours, its callbacks (the row's background, the whole row and
  the row's own draw, each none or one), its parent's slot 0x2c (which
  draws a row or declines) and focus (on the box or another control);
- list-box-row: a row the paint, the mouse and the keys draw: one of the
  rows, or none (-1, the hover's none), or past the last;
- list-box-shown-row: the row's place among those shown that its callers
  leave in list_box_shown_row: the row less the first shown.
"""

from __future__ import annotations

import struct

M32 = 0xFFFFFFFF
KINDS = {"list-box-measured": 6, "list-box-drawn": 6, "list-box-row": 5, "list-box-shown-row": 1}
ORDER = list(KINDS)
from . import engine_choice_draw as _choice
_G = _choice.LIST_GUESTS + (("choice_parent_row", None), ("list_box_whole_row", None),
                            ("list_box_row_callback", None))
GUESTS = {"list-box-measured": _G, "list-box-drawn": _G}
NAMES = _choice.NAMES + (b"apple", b"Zebra")


def d(v: int) -> bytes:
    return struct.pack("<I", v & M32)


def callbacks():
    from .gen_overrides import Guest, RESULT
    from . import answers
    return {"list_box_whole_row": Guest(5, RESULT + ("and eax, 1", "ret"),
                                        returns=answers.one_of(0, 1, why="whether the hook drew the whole row")),
            "list_box_row_callback": Guest(6, RESULT + ("ret",))}


def _rd(st, a: int) -> int:
    return struct.unpack("<I", st.read_written(a, 4))[0]


def measure_fields(rng, lay, st, box: int, part: int, places, guests, ctx, n: int) -> None:
    """What the measure reads of a list box (`box`, its list's part at
    `part`, `n` rows) beyond its rows' list: its rows' texts and lines and
    its lines, its part's look, sizes, margins, gap, indent and columns,
    fonts and styles, and its chosen row's frame's thickness."""
    from . import drawing, scenario_list
    # The rows' texts and lines, and the box's lines their sum.
    node = _rd(st, part + 0xC0 + scenario_list.L_FIRST) if n else 0
    lines = 0
    for _ in range(n):
        item = _rd(st, node + 8)
        st.write(item + 4, d(scenario_list.string(rng, lay, st, rng.choice(NAMES))))
        tag = rng.choice((1, 1, 1, 2, 3))
        st.write(item + 0xC, d(tag))
        lines += tag
        node = _rd(st, node + 0xC)
    st.write(box + 0x34, d(lines))
    st.write(box + 0x40, d(rng.choice((2, 2, 0))))
    st.write(part + 0x24, d(rng.choice((3, 3, 0, 1, 2))))
    st.write(part + 0x30, struct.pack("<2i", rng.choice((0, 40, 120, 320)), rng.choice((0, 100, 200, 300))))
    st.write(part + 0x38, struct.pack("<4i", rng.choice((0, 0, 16)), rng.choice((0, 0, 4)),
                                      rng.choice((0, 0, 3)), rng.randrange(0, 6)))
    st.write(part + 0x48, struct.pack("<4i", rng.choice((6, 6, 0, 2)), rng.choice((-1, -1, 0x1E)),
                                      rng.choice((1, 1, 1, 2, 3)), rng.choice((0x12, rng.randrange(1, 9)))))
    st.write(part + 0x74, d(drawing.value(rng, lay, st, "drawing-font", 2, places, guests, ctx)) + d(0) + d(0))
    for at, v in ((0x80, rng.choice((0, 0x80000000))), (0x8C, -1), (0x98, 1), (0xA4, 1)):
        st.write(part + at, d(v) * 3)


def measured(rng, lay, st, edge, places, guests, ctx) -> int:
    from . import engine_list_box as lb
    a = lb.box(rng, lay, st, edge if edge is None else min(edge, 3), places, guests, ctx)
    measure_fields(rng, lay, st, a, a + lb.BASE, places, guests, ctx, ctx["list-box-rows"])
    return a


def drawn(rng, lay, st, edge, places, guests, ctx) -> int:
    from . import drawing, engine_list_box as lb
    a = measured(rng, lay, st, edge, places, guests, ctx)
    form = a + lb.FORM
    ctx["list-box-top"] = struct.unpack("<i", st.read_written(a + 0x2C, 4))[0]
    st.write(a + 0x18, d(rng.choice((-1, -1, 0x7FFF))) + d(rng.choice((-1, 0x1F, 0x7BEF)))
             + d(rng.choice((0, 0, 50))))
    st.write(a + 0x38, d(0xF7) + d(rng.choice((0xF7, 0x80000000))))
    st.write(a + 0x4C, d(guests["list_box_row_callback"] if rng.random() < 0.3 else 0)
             + d(guests["list_box_whole_row"] if rng.random() < 0.3 else 0))
    parent = _rd(st, form + 0x130)
    if parent:
        slots = dict(lb.PARENT_SLOTS) | {0x28: "choice_parent_paint", 0x2C: "choice_parent_row", 0xD4: "thiscall1"}
        st.write(parent, d(drawing.table(lay, st, guests, slots)))
        # Its controls, the focus on the box or another.
        node = lay.place(8, 0)
        st.write(node, d(0) + d(form if rng.random() < 0.5 else lay.place(4, 0)))
        st.write(parent + 0x134, d(0) + d(node) + d(node) + d(1) + d(0))
    return a


def value(rng, lay, st, base, edge, places, guests, ctx):
    if base == "list-box-measured":
        return measured(rng, lay, st, edge, places, guests, ctx)
    if base == "list-box-drawn":
        return drawn(rng, lay, st, edge, places, guests, ctx)
    if base == "list-box-row":
        n = ctx["list-box-rows"]
        e = edge if edge is not None else rng.randrange(5)
        row = rng.randrange(n) if e == 0 and n else ((-1, n - 1, n, 0, -1)[e] if n else (-1, 0, 0, -1, 1)[e])
        ctx["list-box-row"] = row
        return row & M32
    if base == "list-box-shown-row":
        return (ctx.get("list-box-row", 0) - ctx.get("list-box-top", 0)) & M32
    raise AssertionError(base)
