"""The windows' and forms' drawing methods (issue #296): their frame surfaces
made and drawn, their backgrounds and surfaces drawn into the screen
(docs/re/engine-windows.md, "Drawing a window"). Windows come from
engine_windows' trees, so their geometry, flags and style follow creation.
"""

from __future__ import annotations

import random
import struct

KINDS = {"window-jgl-surfaces": 1, "window-drawn": 4, "form-drawn": 4, "window-draw-which": 2, "window-draw-rect-or-null": 3,
         "form-resize-how": 3, "form-resize-size": 3, "window-color-key": 2}
ORDER = list(KINDS)

# The frame sprites' indices that a form copies from window_frame_defaults
# (window_create, flags 0x30000000).
FORM_SPRITES = 11


def _guests():
    from . import engine_window_parts
    return engine_window_parts._guests() + (("window_color_key", None), ("window_title_hook", None),
                                           ("window_new_surface", None), ("jgl_hwnd", None))


GUESTS = {k: _guests() for k in KINDS}


def _d(v: int) -> bytes:
    return struct.pack("<I", v & 0xffffffff)


def _surface(rng, lay, st, guests, places, ctx, live=None):
    """A frame surface (a Surface of the window's, made by window_create
    and sized by window_draw_frame), with or without its jgl surface; its
    jgl surface answers the frame's slots: the colour key (0xc0), the end
    of a drawing (0xc4) and its clip (0xd0, 0xd4)."""
    from . import drawing
    _jgl(rng, lay, st, guests, places, ctx)
    edge = (3 if live else 0) if live is not None else rng.choice((0, 2, 3, 3))
    a = drawing.value(rng, lay, st, "drawing-surface", edge, places, guests, ctx)
    jgl = struct.unpack("<I", st.read_written(a + 4, 4))[0]
    if jgl:
        slots = dict(ctx["drawing"]["surface_slots"]) | {0xc0: "window_color_key", 0xc4: "thiscall0",
                                                         0xd0: "drawing_get_clip"}
        st.write(jgl, _d(drawing.table(lay, st, guests, slots)))
    return a


def _window(rng, lay, st, guests, edge, places, ctx, form: bool):
    """A window of a tree (engine_windows), as a plain window or a form,
    with its four frame surfaces (window_create makes all four or fails),
    its title and its frame's colours and margin; a form with its own
    surface and, for a frame of sprites (flag 0x10000000), its sprites."""
    from . import drawing, engine_windows
    from .ui import vtable_of
    obj = engine_windows.value(rng, lay, st, "window-tree", edge, places, guests, ctx)
    size = 0x574 if form else 0x274
    a = lay.place(size, 0)
    data = bytearray(size)
    data[0:0x274] = st.read_written(obj, 0x274)
    slots = {0x11c: "thiscall2", 0x124: "thiscall0", 0x134: "thiscall0", 0x138: "thiscall1", 0x13c: "thiscall1",
             0x140: "thiscall2", 0x168: "thiscall2",
             0x120: "window_is_form" if form else "window_not_form"}
    struct.pack_into("<I", data, 0, vtable_of(lay, st, slots, guests))
    flags = struct.unpack_from("<I", data, 0x9c)[0]
    # Flags that creation passes through and that only the drawing reads:
    # the title's alignment, a frame of sprites, a copy's mode and the
    # background surface.
    flags |= rng.choice((0, 0, 0x10000, 0x40000))
    if form:
        flags |= rng.choice((0, 0x10000000, 0x10000000, 0x1000000, 0x40000000))
    struct.pack_into("<I", data, 0x9c, flags)
    for i in range(4):
        struct.pack_into("<I", data, 0x11c + 4 * i, _surface(rng, lay, st, guests, places, ctx))
    if rng.randrange(3):
        text = rng.choice((b"Title", b"", b"Advisor's Report"))
        t = lay.place(len(text) + 1, 0)
        st.write(t, text + b"\0")
        struct.pack_into("<I", data, 0x14c, t)
    struct.pack_into("<I", data, 0x164, drawing.font(rng, lay, st, guests))
    struct.pack_into("<I", data, 0x168, 0)
    struct.pack_into("<I", data, 0x16c, rng.choice((0, 0x80000000, 0x8000ffff, 0x40)))
    struct.pack_into("<4I", data, 0x170, *(rng.choice((-1, 0, 0x80000000, 0xc0)) & 0xffffffff for _ in range(4)))
    struct.pack_into("<I", data, 0x18c, rng.choice((0x80ffffff, 0xc0)))
    struct.pack_into("<I", data, 0x190, rng.choice((0x80000000, 0x10)))
    struct.pack_into("<i", data, 0x194, rng.choice((0, 1, 3)))
    struct.pack_into("<i", data, 0x198, rng.choice((0, 4)))
    # The background surface's cell keeps the constructor's zero
    # (docs/re/engine-windows.md, "Drawing a window"); the fill colour.
    struct.pack_into("<I", data, 0x19c, 0)
    struct.pack_into("<I", data, 0x1a0, 1)
    struct.pack_into("<I", data, 0x160, rng.choice((0, 0x80000000, 0x40)))
    struct.pack_into("<I", data, 0xb0, a)
    if form:
        data[0x274:0x274 + 0x2b8] = st.read_written(_surface(rng, lay, st, guests, places, ctx, live=True), 0x2b8)
        if flags & 0x30000000 or rng.randrange(2):
            for i in range(FORM_SPRITES):
                if rng.randrange(5):
                    sprite = drawing.value(rng, lay, st, "drawing-sprite", 2, places, guests, ctx)
                    struct.pack_into("<I", data, 0x52c + 4 * i, sprite)
        if flags & 0x40000000:
            # A Surface (surface_construct's vtable: no delegate, slot 0x10).
            background = _surface(rng, lay, st, guests, places, ctx)
            st.write(background, _d(vtable_of(lay, st, {0x10: "drawing_ok0"}, guests)))
            struct.pack_into("<I", data, 0x568, background)
        if rng.randrange(2):
            struct.pack_into("<I", data, 0x56c, guests["window_title_hook"])
        if flags & 0x1000000:
            for i in range(3):
                struct.pack_into("<I", data, 0xa4 + 4 * i, rng.choice((0, 0, 1, 0x80)))
    st.write(a, data)
    ctx["window-drawn"] = a
    return a


def _jgl(rng, lay, st, guests, places, ctx):
    """The window system's jgl (engine_window_parts), which also makes
    surfaces (slot 0x7c, a live jgl surface whose create, slot 4, succeeds)
    and destroys them (0x8c), for the surfaces that the drawing makes
    again (surface_init)."""
    from . import drawing, engine_window_parts
    if "window-jgl-surfaces" in ctx:
        return ctx["window-jgl-surfaces"]
    jgl = engine_window_parts.value(rng, lay, st, "window-jgl", None, places, guests, ctx)
    made = drawing.value(rng, lay, st, "drawing-surface", 3, places, guests, ctx)
    js = struct.unpack("<I", st.read_written(made + 4, 4))[0]
    slots = dict(ctx["drawing"]["surface_slots"]) | {0x04: "drawing_ok4", 0xc0: "window_color_key", 0xc4: "thiscall0",
                                                     0xd0: "drawing_get_clip"}
    st.write(js, _d(drawing.table(lay, st, guests, slots)))
    st.write(jgl + 0x14, _d(js))
    table = dict(engine_window_parts.JGL_SLOTS) | {0x7c: "window_new_surface", 0x8c: "drawing_ok1",
                                                    0x20: "jgl_hwnd", 0x150: "thiscall0"}
    st.write(jgl, _d(drawing.table(lay, st, guests, table)))
    ctx["window-jgl-surfaces"] = jgl
    return jgl


def value(rng: random.Random, lay, st, base: str, edge: int | None, places: dict[str, int],
          guests: dict[str, int], ctx: dict | None = None) -> int:
    if base == "window-jgl-surfaces":
        return _jgl(rng, lay, st, guests, places, ctx)
    if base in ("window-drawn", "form-drawn"):
        return _window(rng, lay, st, guests, edge, places, ctx, base == "form-drawn")
    if base == "window-draw-which":
        # All four parts, or the first: slot 0x138's callers pass -1
        # (window_draw_frame 0x006071d1, window_frame_surface's only caller
        # passes it -1) or 0 (0x00605317), and slot 0x140's -1 (0x00609368,
        # 0x00602ab8) or 0 (0x00605325); the parts' overrides forward theirs
        # (popup_draw_picture 0x006140bc, 0x0062cde0), form_draw_frame_parts
        # to window_draw_frame_parts (0x0060319d).
        which = (-1, 0)[edge if edge is not None else rng.randrange(2)]
        if which == 0:
            from . import ranges
            ranges.reached(st, "s1" if ctx["function"] == "window_draw_frame_to_screen" else "s0",
                           "0x00605290 draws the first part through slots 0x138 and 0x140 (0x00605317, 0x00605325)")
        return which & 0xffffffff
    if base == "window-draw-rect-or-null":
        from .engine_window_parts import SCREEN_RECTS, _rect
        # Slot 0x140's callers 0x00605325 and 0x00602ab8 pass none; its
        # other one, windows_redraw (0x00609368), and slot 0x13c's (form_
        # draw_to_screen's, 0x00609385) forward windows_redraw's own, which
        # is never null (engine_window_parts, window-tooltip-rect-or-null),
        # and form_blit_rect's one caller passes a local (0x0061b42a).
        if ctx["function"] == "window_draw_frame_to_screen" and \
                ((edge == 0) if edge is not None else rng.randrange(3) == 0):
            from . import ranges
            ranges.reached(st, "s0", "slot 0x140's callers 0x00605325 and 0x00602ab8 pass none")
            return 0
        return _rect(lay, st, rng.choice(SCREEN_RECTS))
    if base == "form-resize-how":
        return (1, 0, 2)[edge if edge is not None else rng.randrange(3)]
    if base == "form-resize-size":
        return (0, 64, 640)[edge if edge is not None else rng.randrange(3)]
    if base == "window-color-key":
        # The colour key that start-up sets (docs/re/exe-os.md): RGB565's
        # or RGB555's magenta.
        return (0x8000F81F, 0x80007C1F)[edge if edge is not None else rng.randrange(2)]
    raise ValueError(base)


def callbacks():
    from .gen_overrides import Guest
    from . import answers
    return {
        # A jgl surface's colour key (slot 0xc0): the start-up's.
        "window_color_key": Guest(0, ("mov eax, 0x8000f81f", "ret"), this=True,
                                  returns=answers.one_of(0x8000F81F - (1 << 32), why="the colour key that start-up sets")),
        # jgl's new surface (slot 0x7c): the fixture's jgl surface, which
        # the jgl object holds at +0x14.
        "window_new_surface": Guest(2, ("mov eax, dword ptr [ecx+0x14]", "ret 8"), this=True,
                                    returns=answers.pointer(why="the fixture's live jgl surface")),
        # A form's background hook (+0x56c), cdecl (form, title, surface).
        "window_title_hook": Guest(3, ("ret",)),
    }
