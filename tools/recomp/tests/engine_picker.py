"""The picker's states for the overrides suite (civ3/ui/picker.cpp,
docs/re/engine-controls.md, "The picker").

- picker: a picker as its constructor, its creation and its adds leave it:
  its flags, its choice, its popup (its form's vtable and its choices'
  vbtable, whose list part's rows are a name list), its field (a form,
  with a jgl surface or none), its button (a form) and its drop list (a
  list box: its vbtable, its form's vtable and its list part's rows);
  where it shows its choices in its popup (with_popup) only the popup's
  rows have choices, else only the drop list's;
- picker-id: the id of its choice the text snippets ask the name of (its
  `chosen`): a row's, the first's or the last's, one no row has, or -1,
  the constructor's;
- picker-memory, picker-field-memory: the memory a picker and its field
  are constructed in;
- picker-field, picker-field-surface: a field as its constructor leaves it,
  and its surface part (its surface's deleting destructor's `this`);
- picker-parent: the window picker_set_parent's callers pass, the screen's
  form;
- picker-sprites: the three sprites a screen gives a picker's field or
  button, or the defaults (combo_set_topbar's and combo_set_buttons'
  arrays);
- picker-defaults: the defaults of every picker as the front end sets them
  (three sprites of the heap, with their deleting destructor) or as the
  start leaves them (none).
"""

from __future__ import annotations

import struct

from . import answers
from .state import Sparse

M32 = 0xFFFFFFFF
SIZE = 0x34BC
POPUP, FIELD, BUTTON, DROP = 0x24, 0x215C, 0x26E4, 0x2DB8
FIELD_SIZE = 0x588
# The popup's choices' vbptr (0x146c in the popup) and their list part
# (0x1bec in the popup): the third vbtable entry places the part.
CHOICES_VBPTR, CHOICES_PART = POPUP + 0x146C, POPUP + 0x1BEC
# The drop list's vbptr (+4) and its virtual bases: its form at 0x64 and its
# list part at 0x5dc from the vbptr (the vbtable at 0x0067213c).
DROP_VBPTR = DROP + 4
DROP_FORM, DROP_PART = DROP_VBPTR + 0x64, DROP_VBPTR + 0x5DC
ROWS = 0xC0
NAMES = (b"Rome", b"Very Large", b"Regent", b"x")

KINDS = {"picker": 8, "picker-chosen": 8, "picker-id": 4, "picker-field-memory": 1, "picker-memory": 1, "picker-field": 2, "picker-field-surface": 2, "picker-parent": 1,
         "picker-sprites": 2, "picker-defaults": 2}
ORDER = list(KINDS)
_GUESTS = (("thiscall0", None), ("thiscall1", None), ("picker_surface_width", None), ("picker_surface_height", None))
GUESTS = {k: _GUESTS for k in KINDS}


def callbacks():
    from .gen_overrides import Guest, RESULT
    # A jgl surface's width and height (its slots 0xd8 and 0xdc): the
    # field's, which creation makes at the size its caller gives, a screen's
    # control's.
    return {"picker_surface_width": Guest(0, RESULT + ("and eax, 0x1ff", "ret"), this=True,
                                          returns=answers.span(0, 0x1FF, why="a control's surface, within the screen")),
            "picker_surface_height": Guest(0, RESULT + ("and eax, 0xff", "ret"), this=True,
                                           returns=answers.span(0, 0xFF, why="a control's surface, within the screen"))}


def d(v: int) -> bytes:
    return struct.pack("<I", v & M32)


def _vtable(lay, st, guests, slots):
    from .ui import vtable_of
    return vtable_of(lay, st, slots, guests)


def _rows(rng, lay, st, places, n):
    from . import scenario_list
    ids = rng.sample(range(0, 40), n)
    b = scenario_list.constructed(rng, places)
    scenario_list.nodes(rng, lay, st, places, [(i, rng.choice(NAMES), 0) for i in ids], b)
    return ids, b


def _surface(rng, lay, st, guests):
    """A jgl surface whose width and height its slots give, or none (a
    field not yet made)."""
    if rng.random() < 0.2:
        return 0
    s = lay.place(8, 0)
    st.write(s, d(_vtable(lay, st, guests, {0xD8: "picker_surface_width", 0xDC: "picker_surface_height"})))
    return s


def picker(rng, lay, st, edge, places, guests, ctx, chosen=False) -> int:
    a = lay.place(SIZE, 0)
    obj = Sparse(SIZE)
    e = edge if edge is not None else rng.randrange(8)
    with_popup = e & 1 if edge is not None else rng.random() < 0.5
    flags = (4 if with_popup else 0) | rng.choice((0, 1, 2, 8, 9, 3))
    obj[4] = rng.randrange(2)
    obj[5] = flags
    obj[0x1C:0x20] = d(-1 if e == 2 else rng.randrange(0, 40))
    # The popup's form, and its choices' vbtable and rows.
    obj[POPUP:POPUP + 4] = d(_vtable(lay, st, guests, {4: "thiscall1", 8: "thiscall0"}))
    t = lay.place(12, 0)
    st.write(t, d(0) + d(0) + d(CHOICES_PART - CHOICES_VBPTR))
    obj[CHOICES_VBPTR:CHOICES_VBPTR + 4] = d(t)
    # The drop list's vbtable and form.
    t = lay.place(12, 0)
    st.write(t, d(-4) + d(DROP_FORM - DROP_VBPTR) + d(DROP_PART - DROP_VBPTR))
    obj[DROP_VBPTR:DROP_VBPTR + 4] = d(t)
    obj[DROP_FORM:DROP_FORM + 4] = d(_vtable(lay, st, guests, {4: "thiscall1", 8: "thiscall0"}))
    # The rows: the list its choices are in has a few (none, one, the
    # civilizations' 31), the other none.
    n = (0, 1, 3, 31, 2, 0, 5, 8)[e] if edge is not None else rng.choice((0, 1, 2, 3, 5, 8, 16, 31))
    if chosen:
        # A picker that is drawn has its choices: its screen adds them
        # before it shows it.
        n = max(n, 1)
    ids, rows = _rows(rng, lay, st, places, n)
    _, empty = _rows(rng, lay, st, places, 0)
    obj[CHOICES_PART + ROWS:CHOICES_PART + ROWS + 0x30] = rows if with_popup else empty
    obj[DROP_PART + ROWS:DROP_PART + ROWS + 0x30] = empty if with_popup else rows
    # Its field and button.
    obj[FIELD:FIELD + 4] = d(_vtable(lay, st, guests, {4: "thiscall1", 8: "thiscall0"}))
    obj[FIELD + 0x274 + 4:FIELD + 0x274 + 8] = d(_surface(rng, lay, st, guests))
    obj[FIELD + 0x574:FIELD + 0x578] = d(a)
    obj[BUTTON:BUTTON + 4] = d(_vtable(lay, st, guests, {4: "thiscall1", 8: "thiscall0", 0x124: "thiscall0"}))
    obj[BUTTON + 0xA0:BUTTON + 0xA4] = d(rng.choice((0, 4, 5, 8, 0xC, 0xD)))
    obj[0x34B0:0x34B4] = d(lay.place(0x274, 0) if with_popup else 0)
    st.write(a, obj)
    ctx["picker-ids"] = ids
    return a


def field(rng, lay, st, places, guests, ctx) -> int:
    a = lay.place(FIELD_SIZE, 0)
    obj = Sparse(FIELD_SIZE)
    # Its vtables, which the destructors write anew.
    obj[0:4] = d(rng.getrandbits(32))
    obj[0x274:0x278] = d(rng.getrandbits(32))
    obj[0x574:0x578] = d(rng.choice((0, lay.place(SIZE, 0))))
    obj[0x578:0x588] = bytes(16)
    st.write(a, obj)
    return a


def value(rng, lay, st, base, edge, places, guests, ctx):
    if base in ("picker", "picker-chosen"):
        return picker(rng, lay, st, edge, places, guests, ctx, base == "picker-chosen")
    if base == "picker-id":
        ids = ctx["picker-ids"]
        e = edge if edge is not None else rng.randrange(4)
        if e < 2 and ids:
            return ids[0 if e == 0 else -1]
        if e == 3:
            return M32
        missing = 0
        while missing in ids:
            missing += 1
        return missing
    if base == "picker-memory":
        a = lay.place(SIZE, 0)
        st.write(a, rng.randbytes(SIZE))
        return a
    if base == "picker-field-memory":
        a = lay.place(FIELD_SIZE, 0)
        st.write(a, rng.randbytes(FIELD_SIZE))
        return a
    if base in ("picker-field", "picker-field-surface"):
        return field(rng, lay, st, places, guests, ctx) + (0x274 if base == "picker-field-surface" else 0)
    if base == "picker-parent":
        return lay.place(0x274, 0)
    if base == "picker-sprites":
        a = lay.place(12, 0)
        st.write(a, b"".join(d(lay.place(0x2C, 0)) for _ in range(3)))
        return a
    if base == "picker-defaults":
        from .state import Sparse as _S
        result = _S(12)
        e = edge if edge is not None else rng.randrange(2)
        sprites = []
        for _ in range(3):
            if e == 0:
                sprites.append(0)
                continue
            s = lay.place(0x2C, 0)
            st.write(s, d(_vtable(lay, st, guests, {0: "thiscall1"})))
            sprites.append(s)
        result[0:12] = b"".join(d(s) for s in sprites)
        return result
    raise AssertionError(base)
