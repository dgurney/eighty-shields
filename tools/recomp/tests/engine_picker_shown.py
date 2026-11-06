"""The picker's states for its draw, creation, choices and input (civ3/ui/picker.cpp,
docs/re/engine-controls.md, "The picker's methods").

- picker-shown: a picker as its screen has it made, created and drawn:
  engine_picker's picker with its choices (a screen adds them before it
  creates it), its vtable (slot 0 its open, 4 its choice's notice, 8 its
  slot after a choice), its field (a form whose window has its area, its
  place and its parent, the screen's form, and a text surface whose jgl
  surface has a control's size), its field's and button's sprites (its own,
  or none where every picker's defaults are set, which the front end does
  before any screen makes one), its button (its jgl surface's rectangle),
  its drop list's form (its parent, which gives it the focus) and list
  part, its popup's lists and members as its constructor leaves them, and
  the creation's words: the button's width and height, the drop list's
  height and the window its popup opens over;
- picker-shown-field, picker-shown-popup, picker-shown-popup-surface,
  picker-shown-drop-form, picker-shown-drop-vbase: its field, its popup,
  its popup's surface part, its drop list's form and the drop list's
  form less its vtordisp (its thunk's `this`);
- picker-made: a picker as its constructor and its adds leave it, for its
  creation (its field's window not made: no jgl surface yet on the drop
  list's side, the field's surface's jgl one the screen's size);

Every picker's default sprites (picker_field_defaults,
picker_button_defaults) are set as the front end sets them, or, now and
then, none; jgl has the drawing world's slots, the screen's format (slot
0xb4) and the blit of a rectangle (slot 0x30).
- picker-x, picker-y, picker-width, picker-height, picker-create-flags: the
  creation's place, size and flags as the screens pass them (constants in
  the screens' code: 0x2c to 0x2ae across, 0x56 to 0x1b6 down, 0x5a to
  0x12c wide, a list's height, and the flags 0 to 7 that 0x0048f6f5's and
  others' registers carry);
- picker-point: a point of the field's (its own area, or out of it);
- picker-shown-id: the id a screen chooses (engine_picker's picker-id, of
  the shown picker's rows);
- picker-screen: the window a picker is made in, the screen's form (the
  shown picker's);
- picker-own-sprites: the three sprites a screen gives a picker's field or
  button (the field's ends and middle, as high as each other).
"""

from __future__ import annotations

import struct

from . import drawing, engine_check_box_form, engine_text, engine_fonts, engine_picker, engine_surface_text, scenario_list
from .state import Sparse

M32 = 0xFFFFFFFF
SIZE = engine_picker.SIZE
POPUP, FIELD, BUTTON, DROP = engine_picker.POPUP, engine_picker.FIELD, engine_picker.BUTTON, engine_picker.DROP
DROP_FORM, DROP_PART = engine_picker.DROP_FORM, engine_picker.DROP_PART
CHOICES_PART = engine_picker.CHOICES_PART

KINDS = {"picker-shown": 8, "picker-shown-field": 4, "picker-shown-popup": 2, "picker-shown-popup-surface": 2,
         "picker-shown-drop-form": 2, "picker-shown-drop-vbase": 2, "picker-made": 6, "picker-x": 3, "picker-y": 3, "picker-width": 3, "picker-height": 3,
         "picker-create-flags": 8, "picker-point": 3, "picker-own-sprites": 2, "picker-shown-id": 4, "picker-screen": 1}
ORDER = ["picker-shown", "picker-shown-field", "picker-shown-popup",
         "picker-shown-popup-surface", "picker-shown-drop-form", "picker-shown-drop-vbase", "picker-made",
         "picker-x", "picker-y", "picker-width", "picker-height", "picker-create-flags", "picker-point", "picker-own-sprites", "picker-shown-id", "picker-screen"]
_GUESTS = (("thiscall0", None), ("thiscall1", None), ("thiscall2", None), ("thiscall4", None), ("cdecl1", None),
           ("jgl_is_rgb565", None), ("picker_surface_width", None), ("picker_surface_height", None)) + tuple(
    (g, None) for g in drawing.GUEST_NAMES + engine_fonts.NAMES)
GUESTS = {k: _GUESTS for k in KINDS}


def d(v: int) -> bytes:
    return struct.pack("<I", v & M32)


def _vtable(lay, st, guests, slots):
    from .ui import vtable_of
    return vtable_of(lay, st, slots, guests)


def _jgl_surface(rng, lay, st, places, guests, ctx, width, height):
    """A text surface's bytes whose jgl surface is `width` by `height`, with
    the slots a form's blit and the picker's draws call."""
    surface = engine_surface_text.value(rng, lay, st, "drawing-text-surface", 2, places, guests, ctx)
    jgl = st.read_word32(surface + 4)
    w = drawing.world(rng, lay, st, guests, places, ctx)
    st.write(jgl, d(drawing.table(lay, st, guests, w["surface_slots"] | {0xD0: "drawing_get_clip"})))
    st.write(jgl + 0xC, d(width) + d(height))
    clip = st.read_word32(jgl + 8)
    st.write(clip, struct.pack("<iiii", 0, 0, width, height))
    return surface


def _sprite(rng, lay, st, places, guests, ctx, width, height):
    s = drawing.value(rng, lay, st, "drawing-sprite", 2, places, guests, ctx)
    st.write(s + 0x10, struct.pack("<ii", width, height))
    st.write(s + 0x18, struct.pack("<ii", width, height))
    return s


def _sprites(rng, lay, st, places, guests, ctx, height):
    return [_sprite(rng, lay, st, places, guests, ctx, w, height) for w in (rng.randrange(4, 12), 4, rng.randrange(4, 12))]


def defaults(rng, lay, st, places, guests, ctx, edge=None):
    """Every picker's default sprites, the front end's, or none."""
    if "picker-defaults" in ctx:
        return ctx["picker-defaults"]
    on = (edge == 1) if edge is not None else rng.random() < 0.8
    field = _sprites(rng, lay, st, places, guests, ctx, rng.choice((20, 24))) if on else [0, 0, 0]
    button = [_sprite(rng, lay, st, places, guests, ctx, b, b) for b in (rng.choice((18, 20, 25)),) * 3] if on else [0, 0, 0]
    st.write(places["picker_field_defaults"], b"".join(d(s) for s in field))
    st.write(places["picker_button_defaults"], b"".join(d(s) for s in button))
    ctx["picker-defaults"] = (field, button)
    return ctx["picker-defaults"]


def _form_window(rng, lay, st, places, guests, ctx, a, slots, width, height, parent):
    """A form's window at `a`: its vtable, its place in its parent and its
    area (`width` by `height`), and its surface."""
    st.write(a, d(_vtable(lay, st, guests, slots)))
    x, y = rng.randrange(0, 700), rng.randrange(0, 600)
    st.write(a + 0x9C, d(0x20 if parent else 0))
    st.write(a + 0x130, d(parent))
    st.write(a + 0x1AC, struct.pack("<iiii", 0, 0, width, height))
    st.write(a + 0x1BC, struct.pack("<iiii", x, y, x + width, y + height))
    engine_check_box_form._surface_at(rng, lay, st, a + 0x274, places, guests, ctx)
    surface = _jgl_surface(rng, lay, st, places, guests, ctx, width, height)
    st.write(a + 0x278, st.read_written(surface + 4, 4))


def _screen(rng, lay, st, places, guests, ctx):
    if "picker-screen" in ctx:
        return ctx["picker-screen"]
    from . import engine_list_box
    a = lay.place(0x574, 0)
    # The slots the drop list's methods call of their parent too.
    _form_window(rng, lay, st, places, guests, ctx, a, engine_list_box.PARENT_SLOTS | {0x130: "thiscall1"}, 1024, 768, 0)
    st.write(a + 0x94, d(0) + d(0) + d(0))
    ctx["picker-screen"] = a
    return a


def _drop_list(rng, lay, st, places, guests, ctx, a, flags, width, screen):
    from . import engine_drop_list, engine_list_box, ui
    ids = ctx["picker-ids"] if not flags & 4 else []
    rows = [(i, rng.choice(engine_picker.NAMES), 1) for i in ids]
    slots = engine_list_box.FORM_SLOTS | {4: "thiscall1", 8: "thiscall0", 0xC: "thiscall4"}
    box = ui.list_box_bytes(rng, lay, st, None, places, guests, rows=rows, slots=slots)
    obj = Sparse(engine_drop_list.SIZE)
    engine_drop_list._copy(box, obj, 0, 0x60, 0)
    engine_drop_list._copy(box, obj, engine_list_box.FORM, ui.LIST_BOX_SIZE - engine_list_box.FORM, engine_drop_list.FORM)
    obj[0:4] = d(_vtable(lay, st, guests, {0: "thiscall1"}))
    obj[4:8] = st.read_written(a + DROP + 4, 4)
    obj[0x60:0x64] = d(a)
    obj[engine_drop_list.FORM - 4:engine_drop_list.FORM] = d(0)
    obj[engine_drop_list.BASE - 4:engine_drop_list.BASE] = d(0)
    form, part = engine_drop_list.FORM, engine_drop_list.BASE
    obj[form + 0x130:form + 0x134] = d(screen)
    height = rng.randrange(0x40, 0x113)
    x, y = rng.randrange(0, 700), rng.randrange(0, 600)
    obj[form + 0x1AC:form + 0x1CC] = struct.pack("<iiiiiiii", 0, 0, width, height, x, y, x + width, y + height)
    obj[part:part + 4] = d(_vtable(lay, st, guests, {4: "thiscall4"}))
    # Its form's style (a child window, or not yet made), its list part's
    # flags and its text's styles (the list part's reset's defaults or a
    # screen's colours).
    obj[form + 0xA0:form + 0xA4] = d(rng.choice((0, 2, 0xA)))
    obj[part + 0x24:part + 0x28] = d(rng.choice((0, 3, 0x10)))
    for k in range(12):
        obj[part + 0x80 + 4 * k:part + 0x84 + 4 * k] = d(rng.choice((-1, 0x80000000 | rng.randrange(0x8000))))
    st.write(a + DROP, obj)


def _popup_lists(rng, lay, st, places):
    """Its popup's name lists (its texts' at 0x1418 and the one at 0x13e8)
    as the popup's constructor leaves them: empty, their bases' arena."""
    for at in (0x1418, 0x13E8):
        b = scenario_list.constructed(rng, places)
        b[0x28:0x2C] = d(places["arena_object_vtable"])
        b[0x2C:0x30] = d(rng.getrandbits(32))
        yield at, bytes(b)


def _jgl(rng, lay, st, places, guests, ctx):
    """jgl with the drawing world's slots, the screen's format (0xb4) and
    the blit of a rectangle (0x30)."""
    if "picker-jgl" in ctx:
        return
    w = drawing.world(rng, lay, st, guests, places, ctx)
    jgl = lay.place(24, 0)
    slots = {0x30: "drawing_ok1", 0x78: "drawing_new_palette", 0x80: "drawing_new_sprite", 0x90: "drawing_ok1",
             0x94: "drawing_destroy_sprite", 0x9C: "drawing_ok3", 0xA0: "drawing_get_scale",
             0xB4: "jgl_is_rgb565", 0xB8: "drawing_ok0", 0xBC: "drawing_ok0", 0xC0: "drawing_ok2", 0xC4: "drawing_ok0"}
    st.write(jgl, d(drawing.table(lay, st, guests, slots)) + st.read_written(w["jgl"] + 4, 12))
    st.write(places["jgl"], d(jgl))
    ctx["picker-jgl"] = jgl


def picker(rng, lay, st, edge, places, guests, ctx, made=False) -> int:
    # The picker first: the data region has room for it before the world's
    # objects.
    # A shown picker has its choices (its screen adds them before it
    # creates it); one being made may have none yet.
    a = engine_picker.picker(rng, lay, st, edge, places, guests, ctx, chosen=not made)
    _jgl(rng, lay, st, places, guests, ctx)
    engine_fonts.world(rng, lay, st, guests, places, ctx)
    # The popups' fourth font, which a picker that draws its background
    # gives its field: the engine's start makes it.
    st.write(places["popup_fonts"] + 0xC, d(engine_fonts.font(rng, lay, st, guests, force_live=True)))
    field_defaults, button_defaults = defaults(rng, lay, st, places, guests, ctx)
    flags = st.read_written(a + 5, 1)[0]
    if edge is not None:
        flags = (flags & ~0xB) | (0, 1, 8, 9, 0, 1, 8, 9)[edge] | (2 if edge in (1, 6) else 0)
    st.write(a + 5, bytes((flags,)))
    st.write(a + 4, bytes((rng.randrange(2),)))
    st.write(a, d(_vtable(lay, st, guests, {0: "thiscall0", 4: "thiscall1", 8: "thiscall0"})))
    screen = _screen(rng, lay, st, places, guests, ctx)
    # Its sprites: its own, or none where the defaults are set.
    own = not field_defaults[0] or rng.random() < 0.4
    # One being made may have no sprites of its own where the defaults are
    # not set either (its creation then fails).
    bare = made and not field_defaults[0] and rng.random() < 0.2
    height = rng.choice((20, 24))
    fs = _sprites(rng, lay, st, places, guests, ctx, height) if own and not bare else [0, 0, 0]
    bsize = rng.choice((18, 20, 25))
    bs = [_sprite(rng, lay, st, places, guests, ctx, bsize, bsize)] * 3 if (own or not button_defaults[0]) and not (
        made and rng.random() < 0.2) else [0, 0, 0]
    st.write(a + 0x3494, b"".join(d(s) for s in fs + bs))
    width = rng.randrange(0x5A, 0x12D)
    # Its field: a form in the screen's.
    _form_window(rng, lay, st, places, guests, ctx, a + FIELD,
                 {4: "thiscall1", 8: "thiscall0", 0xC: "thiscall4", 0xD4: "thiscall1"}, width, height, screen)
    if made:
        # Not created yet: its field's window is not made.
        st.write(a + FIELD + 0x1AC, bytes(16))
    st.write(a + FIELD + 0x574, d(a))
    st.write(a + FIELD + 0x578, struct.pack("<iiii", 0, 0, width - bsize, height))
    st.write(a + FIELD + 0x208, d(rng.choice((0, 0, 1))) + bytes(8) + d(rng.choice((0, 0, 1))) + d(rng.choice((0x7F89, 0x7F00))))
    # Its button: its jgl surface's rectangle.
    st.write(a + BUTTON, d(_vtable(lay, st, guests, {4: "thiscall1", 8: "thiscall0", 0x124: "thiscall0"})))
    bsurface = _jgl_surface(rng, lay, st, places, guests, ctx, bsize, bsize)
    st.write(a + BUTTON + 0x278, st.read_written(bsurface + 4, 4))
    # Its drop list: a list box (ui.py's) 4 bytes on from its own word,
    # with the picker's rows where it shows its choices in it, its picker
    # at +0x60, its form's parent the screen.
    _drop_list(rng, lay, st, places, guests, ctx, a, flags, width, screen)
    st.write(a + CHOICES_PART + 0x30, d(width))
    st.write(a + CHOICES_PART + 0x60, d(rng.choice((0, 0, width))))
    st.write(a + DROP + 8, d(rng.choice((0, 2))))
    # Its popup's flags, its choices' byte 8, its lists and members.
    st.write(a + POPUP + 0x1F80, d(rng.choice((0, 2, 0x80, 0x82))))
    st.write(a + POPUP + 0x1468 + 8, d(rng.choice((0, 1))))
    st.write(a + POPUP + 0x274, d(rng.getrandbits(32)))
    for at, b in _popup_lists(rng, lay, st, places):
        st.write(a + POPUP + at, b)
    st.write(a + POPUP + 0x2134, d(a))
    # Its creation's words: the button's width and height, the drop list's
    # height, and the window its popup opens over.
    st.write(a + 0x8, struct.pack("<iii", rng.randrange(0, 700), rng.randrange(0, 600), bsize))
    st.write(a + 0x14, struct.pack("<ii", rng.randrange(0x40, 0x113), bsize))
    st.write(a + 0x34AC, d(screen))
    # The name of its current choice, which the stub of picker_selected_text
    # answers (engine_text.PICKER_ANSWER).
    name = lay.place(16, 0)
    st.write(name, rng.choice(engine_picker.NAMES) + b"\0")
    st.write(engine_text.PICKER_ANSWER, d(name))
    st.write(a + 0x34B4, d(engine_fonts.font(rng, lay, st, guests, force_live=True) if rng.random() < 0.3 else 0))
    ctx["picker-shown"] = a
    return a


def value(rng, lay, st, base, edge, places, guests, ctx):
    if base in ("picker-shown", "picker-made"):
        return picker(rng, lay, st, edge, places, guests, ctx, made=base == "picker-made")
    if base == "picker-screen":
        return ctx["picker-screen"]
    if base == "picker-shown-id":
        return engine_picker.value(rng, lay, st, "picker-id", edge, places, guests, ctx)
    if base.startswith("picker-shown-"):
        a = picker(rng, lay, st, edge, places, guests, ctx)
        return a + {"picker-shown-field": FIELD, "picker-shown-popup": POPUP,
                    "picker-shown-popup-surface": POPUP + 0x274, "picker-shown-drop-form": DROP_FORM,
                    "picker-shown-drop-vbase": DROP_FORM}[base]
    e = edge if edge is not None else rng.randrange(3)
    if base == "picker-x":
        return (0x2C, 0x2AE, rng.randrange(0x2C, 0x2AF))[e]
    if base == "picker-y":
        return (0x56, 0x1B6, rng.randrange(0x56, 0x1B7))[e]
    if base == "picker-width":
        return (0x5A, 0x12C, rng.randrange(0x5A, 0x12D))[e]
    if base == "picker-height":
        return (0x40, 0x112, rng.randrange(0x40, 0x113))[e]
    if base == "picker-create-flags":
        return edge if edge is not None else rng.randrange(8)
    if base == "picker-own-sprites":
        a = lay.place(12, 0)
        st.write(a, b"".join(d(x) for x in _sprites(rng, lay, st, places, guests, ctx, rng.choice((18, 20, 24)))))
        return a
    if base == "picker-point":
        field = ctx["picker-shown"] + FIELD
        right = struct.unpack("<i", st.read_written(field + 0x580, 4))[0]
        return (0, right - 1, right + 3)[e]
    raise AssertionError(base)
