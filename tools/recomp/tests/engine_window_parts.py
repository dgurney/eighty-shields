"""The window manager's smaller methods (issue #296): the cursor a window
shows, its caption buttons, its frame's surfaces, the tooltip's rectangle and
the form's forwarders. Windows come from engine_windows' trees, so their
geometry and style follow creation (docs/re/engine-windows.md).
"""

from __future__ import annotations

import random
import struct

# The cursor sprites' array (ui_styles_init 0x0054d3e0 loads them):
# every window_set_cursor_image caller passes 0x00a52240 + 0x2c * k, a
# constant or an index's, never null.
CURSOR_SPRITES = 0x00A52240
CURSOR_SPRITE_COUNT = 16

KINDS = {"window-cursor-world": 4, "window-cursor-image": 2, "window-frame-reader": 4,
         "window-tooltip-text": 2, "window-tooltip-rect": 3, "window-fill-form": 4,
         "window-shown-form": 4, "window-form-rect": 2, "window-tooltip-rect-or-null": 2,
         "window-tooltip-defaults": 1, "window-tip-text": 4, "window-tip-anchor": 3,
         "window-screen-surface": 1, "window-pending-surface": 1, "window-cursor-sprite": 2,
         "window-cursor-width": 1, "window-cursor-height": 1, "window-redraw-order": 4,
         "window-redraw-count": 1, "window-redraw-from": 2,
         "window-typed-text": 1, "window-typed-keys": 3, "window-typed-cursor": 4, "window-typed-char": 2,
         "window-route-target": 4, "window-route-held": 3, "window-route-held2": 3,
         "window-input-defaults": 4, "window-input-popup": 2, "window-reset-button": 4,
         "window-pointer-coordinate": 3, "window-host": 3,
         "text-field-form": 3, "text-field-surface": 1, "text-field-button": 1, "text-field-focus": 4,
         "surface-color": 4, "window-fill-target": 4, "window-fill-rect": 3, "window-create-flags": 4,
         "window-control-registration": 5, "window-registration-parent": 1, "window-caption-owner": 4, "window-resize-form": 4,
         "window-route-x": 1, "window-route-y": 1, "window-route-dispatch": 1, "window-jgl": 1,
         "window-hit-owner": 4, "window-hit-x": 6, "window-hit-y": 6,
         "window-resize-target": 4, "window-fit-target": 4,
         "window-modal-target": 4, "window-modal-poll": 2, "window-modal-other": 2,
         "window-modal-defaults": 5, "window-modal-stack": 1, "window-modal-others": 1, "engine-file-window-title": 2,
         "form-background-hook": 2, "engine-start-jgl": 1, "engine-jgl-hook": 1, "engine-static-surface": 1}
ORDER = list(KINDS)
def _guests():
    from . import drawing
    names = ("cdecl0", "cdecl1", "cdecl2", "thiscall0", "thiscall1", "thiscall2", "thiscall3", "thiscall4",
             "drawing_height", "drawing_get_clip", "drawing_clip", "window_region_handled", "window_key_one",
             "window_key_two", "window_hook_one", "window_hook_two", "window_is_form", "window_not_form",
             "window_link_press", "window_host_rect", "window_modal_poll", "window_modal_running", "jgl_window_init", "jgl_width", "jgl_height",
             "drawing_new_palette", "drawing_new_sprite", "drawing_destroy_sprite", "drawing_get_scale",
             *drawing.GUEST_NAMES)
    return tuple((n, None) for n in dict.fromkeys(names))


GUESTS = {k: _guests() for k in KINDS}


def _surface(rng, lay, st, guests, places, ctx):
    """A live drawing surface's bytes, for an object embedded or at a global;
    its jgl surface also takes the present's slot 0xc4 (end of a clip)."""
    from . import drawing
    data = bytearray(st.read_written(drawing.value(rng, lay, st, "drawing-surface-live", 2, places, guests, ctx), 0x2b8))
    jgl = struct.unpack_from("<I", data, 4)[0]
    if jgl:
        slots = dict(ctx["drawing"]["surface_slots"]) | {0xc4: "thiscall0", 0xd0: "drawing_get_clip"}
        st.write(jgl, struct.pack("<I", drawing.table(lay, st, guests, slots)))
    _window_jgl(lay, st, guests, places, ctx)
    return bytes(data)


# The drawing world's jgl object (drawing.world), which it puts at the jgl
# global, with all its slots (IsRGB565, 0xb4, which the text asks for an RGB
# colour, among them) and the window system's too: its window's SetWindowPos
# (0x28), ScreenToClient (0x2c), the blit of a rectangle (0x30) and
# GetWindowRect (0x38), the present's (0xa4) and the screen's size.
JGL_SLOTS = {0x78: "drawing_new_palette", 0x80: "drawing_new_sprite", 0x90: "drawing_ok1",
             0x94: "drawing_destroy_sprite", 0x9c: "drawing_ok3", 0xa0: "drawing_get_scale",
             0xb4: "drawing_rgb565", 0xb8: "drawing_ok0",
             0xbc: "drawing_ok0", 0xc0: "drawing_ok2", 0xc4: "drawing_ok0",
             0x28: "thiscall4", 0x2c: "thiscall2", 0x30: "thiscall1", 0x38: "window_host_rect", 0xa4: "thiscall1",
             0xa8: "jgl_width", 0xac: "jgl_height"}


def _window_jgl(lay, st, guests, places, ctx):
    from . import drawing
    if ctx.get("window-jgl"):
        return
    old = ctx["drawing"]["jgl"]
    data = bytearray(st.read_written(old, 16)) + bytes(8)
    struct.pack_into("<I", data, 0, drawing.table(lay, st, guests, JGL_SLOTS))
    jgl = lay.place(24, 0)
    st.write(jgl, bytes(data))
    st.write(places["jgl"], struct.pack("<I", jgl))
    ctx["window-jgl"] = jgl


def _rect(lay, st, rect):
    a = lay.place(16, 0)
    st.write(a, struct.pack("<4i", *rect))
    return a


# Rectangles of the screen the game presents: a control's, a form's, the
# whole screen.
SCREEN_RECTS = ((0, 0, 1024, 768), (10, 20, 210, 44), (700, 600, 1020, 660), (0, 0, 0, 0), (-8, -8, 40, 40))


def _engine_start_jgl() -> int:
    # The tester's reserved dword 0x17c (engine_windows' engine-jgl-loader
    # uses it in engine_load_jgl's own tests, which do not stub it).
    from .harness import DATA
    return DATA + 0x17c


ENGINE_START_JGL = _engine_start_jgl()


def _sprite(k: int) -> int:
    # Where the tester keeps the image's array (an address of the image,
    # as the callers' lea and push give it).
    from .harness import game_place
    return game_place(CURSOR_SPRITES + 0x2C * k)


def value(rng: random.Random, lay, st, base: str, edge: int | None, places: dict[str, int],
          guests: dict[str, int], ctx: dict | None = None) -> int:
    from . import engine_windows
    from .ui import vtable_of
    if base == "window-cursor-world":
        obj = engine_windows.value(rng, lay, st, "window-tree", edge, places, guests, ctx)
        # A window starts with no cursor image (window_construct) and keeps
        # the last one set.
        current = _sprite(rng.randrange(CURSOR_SPRITE_COUNT)) if rng.randrange(2) else 0
        st.write(obj + 0x208, struct.pack("<I", current))
        ctx["window-cursor-current"] = current
        return obj
    if base == "window-cursor-image":
        # The same image again, which changes nothing, or another one.
        current = ctx.get("window-cursor-current", 0)
        same = (edge == 0) if edge is not None else rng.randrange(3) == 0
        if same and current:
            return current
        return _sprite(rng.randrange(CURSOR_SPRITE_COUNT))
    if base == "window-frame-reader":
        obj = engine_windows.value(rng, lay, st, "window-tree", edge, places, guests, ctx)
        st.write(obj, struct.pack("<I", vtable_of(lay, st, {0x138: "thiscall1", 0x0c: "thiscall4"}, guests)))
        for i in range(4):
            if rng.randrange(2):
                st.write(obj + 0x11c + 4 * i, struct.pack("<I", lay.place(0x2b8, 0)))
        return obj
    if base == "window-tooltip-text":
        # The text of the tooltip shown (window_show_tip), or none. The only
        # caller of window_present_pending (0x0041f204) first shows a tip
        # of a text and an anchor that are never null (0x0041f1f3..0x0041f1ff),
        # with the font that start-up sets.
        shown = (edge == 1) if edge is not None else rng.randrange(2)
        if not shown and ctx["function"] != "window_present_pending":
            return 0
        if ctx["function"] in ("window_cursor_erase", "window_show_tip"):
            from . import ranges
            ranges.reached(st, "g:window_tooltip_text",
                           "window_show_tip 0x00609d3e keeps the shown tip's text until tooltip_hide 0x00609d77: the "
                           "pointer moves (window_cursor_update's erases) and the next tip (its own hide at 0x00609c1d) "
                           "find it")
        text = lay.place(8, 0)
        st.write(text, b"Tip^two\0")
        return text
    if base == "window-tooltip-rect":
        from .state import Sparse
        result = Sparse(16)
        # The rectangle window_show_tip leaves (placed inside the screen),
        # or the loader's zeros before the first tooltip.
        rect = ((0, 0, 0, 0), (10, 20, 210, 44), (700, 600, 1020, 660))
        result[0:16] = struct.pack("<4i", *rect[edge if edge is not None else rng.randrange(3)])
        return result
    if base == "window-fill-form":
        from . import drawing
        surface = drawing.value(rng, lay, st, "drawing-surface", edge, places, guests, ctx)
        form = lay.place(0x574, 0)
        data = bytearray(0x574)
        data[0x274:0x274 + 0x2b8] = st.read_written(surface, 0x2b8)
        st.write(form, data)
        return form
    if base == "window-shown-form":
        # A window of a tree (its parents' open bits decide whether it is
        # shown) as a form with its surface.
        engine_windows.value(rng, lay, st, "window-tree", edge, places, guests, ctx)
        chain = ctx["window-tree-targets"]
        window = chain[rng.randrange(len(chain))]
        form = lay.place(0x574, 0)
        data = bytearray(0x574)
        data[0:0x274] = st.read_written(window, 0x274)
        data[0x274:0x274 + 0x2b8] = _surface(rng, lay, st, guests, places, ctx)
        struct.pack_into("<I", data, 0xb0, form)
        st.write(form, data)
        return form
    if base == "window-form-rect":
        # Never null: window_set_rect's callers pass a local's or a field's
        # address (0x004174ba..0x0062ca7e, which forwards 0x005586de's
        # local), window_redraw_area's only caller form_redraw its local
        # (0x0060257a), window_redraw_rect's a local or a field
        # (0x004fb2a0, 0x005579fa, 0x005701b0).
        return _rect(lay, st, (rng.randrange(0, 8), rng.randrange(0, 8), rng.randrange(8, 64), rng.randrange(8, 64)))
    if base == "window-tooltip-rect-or-null":
        # Never null: windows_redraw's callers pass a local (0x0060949e,
        # 0x00609b33), the tooltip's rectangle (0x00609d7c) or the paint's
        # (engine_sink_paint 0x006300e8 forwards jgl's &rcPaint, docs/re/
        # jgl.md); window_redraw_area's none (0x00609443) never runs, as its
        # only caller, form_redraw, passes a local (0x0060257a).
        # window_present_rectangle's callers pass a local, the cursor's or
        # the tooltip's rectangle, or the paint's.
        return _rect(lay, st, rng.choice(SCREEN_RECTS))
    if base == "window-tooltip-defaults":
        from . import drawing
        from .state import Sparse
        # ui_defaults: the tooltips' font (startup's) and fill colour;
        # +0x18 is never set.
        result = Sparse(0xa4)
        result[0:0xa4] = bytes(0xa4)
        result[0:4] = struct.pack("<I", drawing.value(rng, lay, st, "drawing-font", None, places, guests, ctx))
        result[0x10:0x14] = struct.pack("<I", rng.choice((0x80000000, 0x8000ffff, 0xc0)))
        return result
    if base == "window-tip-text":
        # The texts of tooltips: one line, lines cut at '^', and "^^" for a
        # '^' of the text.
        text = (b"Tip", b"Line one^Line two", b"A^^B^C", b"^Lead^^^Tail")[edge if edge is not None else rng.randrange(4)]
        a = lay.place(len(text) + 1, 0)
        st.write(a, text + b"\0")
        return a
    if base == "window-tip-anchor":
        return _rect(lay, st, ((0, 0, 40, 24), (300, 200, 360, 230), (980, 700, 1024, 768))[edge if edge is not None else rng.randrange(3)])
    if base in ("window-screen-surface", "window-pending-surface"):
        from .state import Sparse
        result = Sparse(0x2b8)
        result[0:0x2b8] = _surface(rng, lay, st, guests, places, ctx)
        return result
    if base == "window-cursor-sprite":
        from . import drawing
        # The software cursor's sprite (cursor_update) or none. The cursor
        # sprites are cut 32 by 32 (0x0054afa0..0x0054afb2), and the size's
        # only writers (0x00606c56, 0x00606c64) take the shown one's; before
        # the first it is the loader's zero.
        if (edge == 0) if edge is not None else rng.randrange(3) == 0:
            ctx["window-cursor-size"] = rng.choice(((0, 0), (32, 32)))
            if ctx["function"] == "window_cursor_erase":
                from . import ranges
                ranges.reached(st, "g:window_cursor_sprite",
                               "window_cursor_update's frame cases erase without testing for a sprite (0x00606e24, "
                               "0x00606e3a, 0x00606e5e, 0x00606e6f, 0x00606e90, 0x00606eb1, 0x00606ed2)")
            return 0
        sprite = drawing.value(rng, lay, st, "drawing-sprite", 2, places, guests, ctx)
        st.write(sprite + 0x10, struct.pack("<4i", 32, 32, 32, 32))
        ctx["window-cursor-size"] = (32, 32)
        return sprite
    if base in ("window-cursor-width", "window-cursor-height"):
        size = ctx.get("window-cursor-size") or (32, 32)
        return size[0 if base == "window-cursor-width" else 1] & 0xffffffff
    if base in ("window-redraw-order", "window-redraw-count", "window-redraw-from"):
        from .state import Sparse
        if "window-redraw-windows" not in ctx:
            engine_windows.value(rng, lay, st, "window-manager-roots", edge, places, guests, ctx)
            vt = vtable_of(lay, st, {8: "thiscall0", 0x0c: "thiscall4", 0x13c: "thiscall1", 0x140: "thiscall2"}, guests)
            for a in ctx["window-manager-all"]:
                st.write(a, struct.pack("<I", vt))
            ctx["window-redraw-windows"] = ctx["window-manager-order"]
        order = ctx["window-redraw-windows"]
        if base == "window-redraw-count":
            return len(order)
        if base == "window-redraw-from":
            return rng.choice([0, *ctx["window-manager-all"]]) if ctx["window-manager-all"] else 0
        result = Sparse(2048)
        result[0:2048] = struct.pack("<512I", *order, *([0] * (512 - len(order))))
        return result
    if base in ("text-field-form", "text-field-surface", "text-field-button"):
        # The text field (0x0061f4a0): its parts' pointers at -0x88 from
        # its form part (+0x8c), whose vtordisp before it is the complete
        # object's 0. The thunks of its surface (+0x274 of the form) and
        # its button (+0x578) reach the same form.
        obj = lay.place(0x700, 0)
        data = bytearray(0x700)
        vt = vtable_of(lay, st, {0xf0: "thiscall1"}, guests)
        count = (0, 1, 10)[edge] if base == "text-field-form" and edge is not None else rng.randrange(11)
        for i in range(10):
            if i < count and rng.randrange(4):
                part = lay.place(4, 0)
                st.write(part, struct.pack("<I", vt))
                struct.pack_into("<I", data, 4 + 4 * i, part)
        st.write(obj, data)
        form = obj + 0x8c
        return form + {"text-field-form": 0, "text-field-surface": 0x274, "text-field-button": 0x578}[base]
    if base == "text-field-focus":
        # The focus thunk's virtual base: the field's window, whose control
        # ring (window-focus-member's) the method reads at +0x8c past it.
        # A window with a ring of controls, or one of its controls (whose
        # own ring is empty): the method takes the ring's selected control
        # or moves the focus as a window's.
        member = engine_windows.value(rng, lay, st, "window-focus-member", edge, places, guests, ctx)
        window = member
        if rng.randrange(2):
            # The ring's path asks only the selected control (its slot
            # 0x12c, the text field's focus move).
            window = ctx["window-control-parent"]
            vt = vtable_of(lay, st, {0x12c: "thiscall0"}, guests)
            for control in ctx["window-control-members"]:
                st.write(control, struct.pack("<I", vt))
        block = lay.place(0x100, 0)
        st.write(block, bytes(0x100))
        form = block + 0x8c
        vbtable = lay.place(8, 0)
        st.write(vbtable, struct.pack("<II", 0, (window + 0x8c - form) & 0xffffffff))
        st.write(block, struct.pack("<I", vbtable))
        return form
    if base == "surface-color":
        # A surface colour: a palette index, or bit 31 and an RGB value.
        mode = edge if edge is not None else rng.randrange(4)
        return (rng.randrange(256), 0x80000000, 0x80000000 | rng.randrange(0x10000), 255)[mode]
    if base == "window-fill-target":
        # A form with its surface; one of flag 0x80000 draws through its
        # parent, a form or a plain window.
        from . import drawing
        form = lay.place(0x574, 0)
        data = bytearray(0x574)
        data[0x274:0x274 + 0x2b8] = _surface(rng, lay, st, guests, places, ctx)
        struct.pack_into("<I", data, 0x9c, rng.choice((0, 0x80000, 0x80020)))
        for off, v in zip((0x1ac, 0x1b0, 0x1bc, 0x1c0), (rng.randrange(0, 16), rng.randrange(0, 32),
                                                         rng.randrange(-64, 960), rng.randrange(-64, 700))):
            struct.pack_into("<i", data, off, v)
        if rng.randrange(4):
            parent = lay.place(0x574, 0)
            pdata = bytearray(0x574)
            struct.pack_into("<I", pdata, 0, vtable_of(lay, st, {0x120: "window_is_form" if rng.randrange(3) else "window_not_form"}, guests))
            pdata[0x274:0x274 + 0x2b8] = _surface(rng, lay, st, guests, places, ctx)
            st.write(parent, pdata)
            struct.pack_into("<I", data, 0x130, parent)
        st.write(form, data)
        return form
    if base == "window-fill-rect":
        return _rect(lay, st, ((0, 0, 8, 8), (1, 2, 7, 5), (0, 0, 0, 0))[edge if edge is not None else rng.randrange(3)])
    if base == "window-create-flags":
        # Creation flags of the callers of window_set_rect: constants and
        # their combinations with a frame's.
        return (0, 0xa0, 0x1000020, 0x1000000)[edge if edge is not None else rng.randrange(4)]
    if base == "window-control-registration":
        # Creation's registration (0x00603e20, flag 0x100000) of a new
        # window in its parent's ring, before it sets its made bit; a parent
        # of flag 0x1000 takes no controls.
        engine_windows.value(rng, lay, st, "window-focus-ring", edge, places, guests, ctx)
        parent = ctx["window-control-parent"]
        if not ctx["window-control-members"] and rng.randrange(2):
            st.write(parent + 0x9c, struct.pack("<I", 0x1000))
        obj = lay.place(0x274, 0)
        st.write(obj, bytes(0x274))
        flags = rng.choice((0x100000, 0x100001, 0x300000))
        st.write(obj + 0x9c, struct.pack("<I", flags))
        st.write(obj + 0xa0, struct.pack("<I", 2 if flags & 0x1d else 0))
        st.write(obj + 0x130, struct.pack("<I", parent))
        ctx["window-registration-parent"] = parent
        ctx["allocations-hold"] = False
        return obj
    if base == "window-registration-parent":
        return ctx["window-registration-parent"]
    if base == "window-caption-owner":
        # A framed window with its caption buttons (forms whose surfaces
        # give their widths), some of the three missing.
        obj = engine_windows.value(rng, lay, st, "window-tree", edge, places, guests, ctx)
        for i in range(3):
            if rng.randrange(3):
                button = lay.place(0x574, 0)
                data = bytearray(0x574)
                data[0:0x274] = st.read_written(ctx["window-tree-targets"][0], 0x274)
                data[0x274:0x274 + 0x2b8] = _surface(rng, lay, st, guests, places, ctx)
                struct.pack_into("<I", data, 0x130, obj)
                st.write(button, data)
                st.write(obj + 0x150 + 4 * i, struct.pack("<I", button))
        st.write(obj + 0x194, struct.pack("<i", rng.choice((0, 1, 3))))
        return obj
    if base == "window-resize-form":
        # A form of a window tree with its surface; its slot 0x54 may
        # change the size it is given.
        obj = engine_windows.value(rng, lay, st, "window-tree", edge, places, guests, ctx)
        form = lay.place(0x574, 0)
        data = bytearray(0x574)
        data[0:0x274] = st.read_written(obj, 0x274)
        struct.pack_into("<I", data, 0, vtable_of(lay, st, {0x54: "thiscall3", 0x0c: "thiscall4"}, guests))
        struct.pack_into("<I", data, 0x9c, struct.unpack_from("<I", data, 0x9c)[0] | rng.choice((0, 0x80000000)))
        data[0x274:0x274 + 0x2b8] = _surface(rng, lay, st, guests, places, ctx)
        struct.pack_into("<I", data, 0xb0, form)
        st.write(form, data)
        return form
    if base == "window-jgl":
        # The drawing world's jgl with the window system's slots
        # (_window_jgl), which the surfaces' world puts at the global.
        from . import drawing
        drawing.value(rng, lay, st, "drawing-jgl", None, places, guests, ctx)
        _window_jgl(lay, st, guests, places, ctx)
        return ctx["window-jgl"]
    if base == "window-modal-target":
        obj = lay.place(0x274, 0)
        st.write(obj, bytes(0x274))
        slots = {4: "thiscall1", 0x10: "thiscall0", 0x114: "thiscall0", 0x118: "window_modal_running"}
        st.write(obj, struct.pack("<I", vtable_of(lay, st, slots, guests)))
        st.write(obj + 0xb0, struct.pack("<I", obj))
        ctx["window-modal-target"] = obj
        return obj
    if base == "window-modal-poll":
        # A popup's poll of its own (0x0051b4e0, 0x00585280), or none.
        return guests["window_modal_poll"] if ((edge == 1) if edge is not None else rng.randrange(2)) else 0
    if base == "window-modal-other":
        if not ((edge == 1) if edge is not None else rng.randrange(3) == 0):
            return 0
        from . import ranges
        ranges.reached(st, "s2", "slot 0x110's callers forward their own argument (0x00612a60 the popup run's [esp+0x44], "
                                 "0x0050d81e its caller's) with no check")
        other = lay.place(0x274, 0)
        st.write(other, bytes(0x274))
        st.write(other, struct.pack("<I", vtable_of(lay, st, {4: "thiscall1"}, guests)))
        return other
    if base == "window-modal-defaults":
        from .state import Sparse
        # The stack's depth (four at most), the window that holds the input
        # (none, the target, or another) and the shown one.
        count = edge if edge is not None else rng.randrange(5)
        stack = [lay.place(0x274, 0) for _ in range(count)]
        for w in stack:
            st.write(w, bytes(0x274))
        ctx["window-modal-windows"] = stack
        held = rng.choice((0, ctx.get("window-modal-target", 0), lay.place(0x274, 0)))
        if held and held != ctx.get("window-modal-target"):
            st.write(held, struct.pack("<I", vtable_of(lay, st, {0x10: "thiscall0"}, guests)))
        result = Sparse(0xa4)
        result[0:0xa4] = bytes(0xa4)
        result[0x68:0x6c] = struct.pack("<I", held)
        result[0x70:0x74] = struct.pack("<I", rng.choice((0, ctx.get("window-modal-target", 0))))
        result[0x8c:0x90] = struct.pack("<I", stack[-1] if stack else 0)
        result[0x90:0x94] = struct.pack("<I", count)
        return result
    if base == "engine-file-window-title":
        # The file window's title (file_window_title, none before the start
        # loads it), and the "jackal" text's FILEWIN entry that the text
        # reader's stub gives the load (gen_overrides.TEXT_LINES): a title,
        # or the end of the file.
        from .gen_overrides import TEXT_LEFT, TEXT_LINE_AT, TEXT_LINES
        title = b"Choose a file" if ((edge == 1) if edge is not None else rng.randrange(4)) else b""
        at = lay.place(len(title) + 1, 0)
        st.write(at, title + b"\0")
        st.write(TEXT_LINES, struct.pack("<I", at))
        st.write(TEXT_LEFT, struct.pack("<I", 1 if title else 0))
        line = lay.place(0x100, 0)
        st.write(line, b"\0")
        st.write(TEXT_LINE_AT, struct.pack("<I", line))
        return 0
    if base in ("window-modal-stack", "window-modal-others"):
        from .state import Sparse
        stack = ctx.get("window-modal-windows", [])
        result = Sparse(0x20 if base == "window-modal-stack" else 0x10)
        values = stack if base == "window-modal-stack" else [0] * len(stack)
        size = 8 if base == "window-modal-stack" else 4
        result[0:4 * size] = struct.pack(f"<{size}I", *values[:size], *([0] * (size - min(size, len(values)))))
        return result
    if base in ("window-resize-target", "window-fit-target"):
        # A managed window (its clip follows): a form or a plain window,
        # drawn by itself or by another window; the fit's has scroll bars
        # (forms in it), a resize callback, and flag 0x40 that keeps them.
        obj = engine_windows.value(rng, lay, st, "window-tree", edge, places, guests, ctx)
        slots = {8: "thiscall0", 0x0c: "thiscall4", 0x54: "thiscall3", 0x58: "thiscall0", 0x5c: "thiscall2",
                 0x134: "thiscall0", 0x120: "window_is_form" if rng.randrange(2) else "window_not_form"}
        st.write(obj, struct.pack("<I", vtable_of(lay, st, slots, guests)))
        if rng.randrange(3) == 0:
            owner = lay.place(0x274, 0)
            st.write(owner, bytes(0x274))
            st.write(owner, struct.pack("<I", vtable_of(lay, st, {0x0c: "thiscall4"}, guests)))
            st.write(obj + 0xb0, struct.pack("<I", owner))
        if base == "window-fit-target":
            flags = struct.unpack("<I", st.read_written(obj + 0x9c, 4))[0] | rng.choice((0, 0, 0x40))
            st.write(obj + 0x9c, struct.pack("<I", flags))
            st.write(obj + 0x230, struct.pack("<I", guests["cdecl2"] if rng.randrange(2) else 0))
            for off in (0x26c, 0x270):
                if rng.randrange(3):
                    bar = lay.place(0x574, 0)
                    data = bytearray(0x574)
                    data[0:0x274] = st.read_written(obj, 0x274)
                    struct.pack_into("<I", data, 0, vtable_of(lay, st, {0x0c: "thiscall4"}, guests))
                    struct.pack_into("<I", data, 0x130, obj)
                    struct.pack_into("<I", data, 0x9c, 0)
                    struct.pack_into("<I", data, 0xa0, 4)
                    struct.pack_into("<I", data, 0x22c, 0)
                    struct.pack_into("<I", data, 0xb0, bar)
                    data[0x274:0x274 + 0x2b8] = _surface(rng, lay, st, guests, places, ctx)
                    st.write(bar, data)
                    st.write(obj + off, struct.pack("<I", bar))
        return obj
    if base == "window-hit-owner":
        # A window whose frame the pointer is over, with its resize width
        # and caption height (its setters'), and the caption flags.
        obj = engine_windows.value(rng, lay, st, "window-tree", edge, places, guests, ctx)
        flags = struct.unpack("<I", st.read_written(obj + 0x9c, 4))[0]
        flags |= rng.choice((0, 1, 0x10, 0x4000000))
        st.write(obj + 0x9c, struct.pack("<I", flags))
        st.write(obj + 0x1ec, struct.pack("<i", rng.choice((0, 20, 35))))
        st.write(obj + 0x1f0, struct.pack("<i", rng.choice((0, 3, 8))))
        left, top, right, bottom = struct.unpack("<4i", st.read_written(obj + 0x1bc, 16))
        ctx["window-hit-size"] = ((right - left) & 0xffffffff, (bottom - top) & 0xffffffff)
        return obj
    if base in ("window-hit-x", "window-hit-y"):
        # The pointer's point in the frame's coordinates: at its edges,
        # inside, or outside where a captured pointer is.
        size = ctx["window-hit-size"][base.endswith("-y")]
        size = size if size < 0x80000000 else 0
        choices = (0, 2, 7, size - 2, size // 2, -5)
        return (choices[edge] if edge is not None else rng.choice(choices + (rng.randrange(-8, size + 8),))) & 0xffffffff
    if base == "window-route-dispatch":
        # The window the pointer's dispatch last reached, which the press
        # bridges' dispatch reads before it sets it.
        return ctx["window-dispatch-initial"]
    if base == "engine-start-jgl":
        # jgl's object, which engine_load_jgl's stub gives the start
        # (ENGINE_START_JGL); the global itself is the loader's zero, as
        # engine_start's one caller (0x0056c31a) runs before anything
        # loads jgl.
        st.write(ENGINE_START_JGL, struct.pack("<I", value(rng, lay, st, "window-jgl-object", edge, places, guests, ctx)))
        return 0
    if base == "window-jgl-object":
        obj = lay.place(4, 0)
        st.write(obj, struct.pack("<I", vtable_of(lay, st, {4: "jgl_window_init"}, guests)))
        return obj
    if base == "engine-jgl-hook":
        # The C runtime's initializers run in their table's order
        # (0x00680368: 0x00603320, 0x00603340, 0x00603390): the jgl sink's
        # vtable is set (0x00603330) before the surfaces' initializers.
        return places["window_jgl_hook_vtable"]
    if base == "engine-static-surface":
        # A surface the initializers before this one constructed
        # (surface_construct's vtable, 0x005fc463).
        return places["surface_vtable"]
    if base == "form-background-hook":
        # The popups' background painter that title_load_art sets
        # (0x0054b1bc, in startup_init's explosion_palette_load) before
        # any form is made; only where labels_load fails does startup_init
        # return first (0x004c8da3), and 0x004c9170 then refreshes the
        # palace view's form (0x004c91ae) and the exit destroys the forms.
        if ctx["function"] in ("cursor_refresh", "popup_part_destruct") and \
                ((edge == 0) if edge is not None else rng.randrange(4) == 0):
            from . import ranges
            ranges.reached(st, "g:popup_background_hook",
                           "a failed labels_load returns from startup_init before title_load_art sets it; 0x004c91ae "
                           "then refreshes the palace view and the exit destroys the forms")
            return 0
        return guests["cdecl0"]
    if base in ("window-route-x", "window-route-y"):
        # The pointer's point over the target's regions (engine_windows'
        # window-region-x/y, made after the target here).
        return engine_windows.value(rng, lay, st, base.replace("route", "region"), edge, places, guests, ctx)
    if base == "window-pointer-coordinate":
        # A caller's local, the pointer's coordinate on the screen.
        a = lay.place(4, 0)
        st.write(a, struct.pack("<i", (0, 511, 1023)[edge] if edge is not None else rng.randrange(0, 1600)))
        return a
    if base == "window-host":
        # The host window's window: none before the main screen sets it,
        # this one, or another. The map view's start sets it (0x004e2b3f,
        # in 0x004c8da0's game start) before any of window_from_pointer's
        # callers' screens run, and its later setters pass windows
        # (0x0053f808, 0x005b1afc, 0x005b1b81, 0x004a9f7a).
        target = ctx["window-tree-targets"][0] if ctx.get("window-tree-targets") else 0
        mode = edge if edge is not None else rng.randrange(3)
        if ctx["function"] == "window_from_pointer" and mode == 0:
            mode = 2
        if mode == 1 and ctx.get("window-tree-targets"):
            return rng.choice(ctx["window-tree-targets"])
        return 0 if mode == 0 else lay.place(0x274, 0)
    if base == "window-reset-button":
        # A button as its constructor or a use leaves it: its repeat timer
        # (an engine timer at +0x57c) in any of the timer's states.
        timer = engine_windows.value(rng, lay, st, "engine-timer", edge, places, guests, ctx)
        a = lay.place(0x6d4, 0)
        data = bytearray(0x6d4)
        data[0x57c:0x57c + 0x30] = st.read_written(timer, 0x30)
        struct.pack_into("<i", data, 0x630, rng.choice((1000, 50)))
        st.write(a, data)
        return a
    if base in ("window-typed-text", "window-typed-keys", "window-typed-cursor", "window-typed-char"):
        return _typed(rng, base, edge, places, ctx)
    if base == "window-route-target":
        return _route_target(rng, lay, st, guests, edge, places, ctx)
    if base in ("window-route-held", "window-route-held2"):
        # The window that the press gave the pointer to, of either button,
        # or none (a release with no press, after a modal loop forgot it).
        target = ctx["window-route-target"]
        if base == "window-route-held2" and ctx.get("window-route-held"):
            return 0
        choice = edge if edge is not None else rng.randrange(3)
        held = (0, target, ctx["window-route-other"])[choice]
        ctx[base] = held
        from . import ranges
        if base == "window-route-held" and not held:
            ranges.reached(st, "g:engine_hovered_window",
                           "a modal loop (window_run_modal 0x0060543e), pump_discard_mouse 0x00626a62, a window's open or "
                           "close (0x0060504f, 0x00605213) or the activation (0x006305f2) forget the press before its release")
        if base == "window-route-held2" and held:
            ranges.reached(st, "g:engine_hovered_window2",
                           "the presses keep a window pressed with the alternate mode there (0x00608a69, 0x00608bf8) "
                           "until the release")
        return held
    if base == "window-input-defaults":
        from .state import Sparse
        windows = [_owned_window(rng, lay, st, guests) for _ in range(3)]
        result = Sparse(0xa4)
        result[0:0xa4] = bytes(0xa4)
        mode = edge if edge is not None else rng.randrange(4)
        # The modal stack's top, the window holding the input, the shown one.
        modal = windows[0] if mode == 0 else 0
        held = windows[1] if mode in (0, 1) else 0
        shown = windows[2] if mode in (0, 1, 2) else 0
        result[0x8c:0x90] = struct.pack("<I", modal)
        result[0x90:0x94] = struct.pack("<I", 1 if modal else 0)
        result[0x70:0x74] = struct.pack("<I", held)
        result[0x98:0x9c] = struct.pack("<I", shown)
        ctx["window-input-modal"] = modal
        return result
    if base == "window-input-popup":
        if not ctx.get("window-input-modal") or ((edge == 0) if edge is not None else rng.randrange(2)):
            return 0
        return _owned_window(rng, lay, st, guests)
    raise ValueError(base)


def _owned_window(rng, lay, st, guests):
    """A window whose drawing owner (+0xb0) is itself or another window, as
    window_construct and the owner's setters leave it."""
    a = lay.place(0x274, 0)
    st.write(a, bytes(0x274))
    owner = a if rng.randrange(2) else lay.place(0x274, 0)
    if owner != a:
        st.write(owner, bytes(0x274))
        st.write(owner + 0xb0, struct.pack("<I", owner))
    st.write(a + 0xb0, struct.pack("<I", owner))
    return a


def _typed(rng, base, edge, places, ctx):
    from .state import Sparse
    keys = places["typed_keys"]
    if "window-typed" not in ctx:
        # The ring holds the last ten characters typed; "mdebug" (its last
        # letter typed now, or already) toggles the debug window.
        ring = bytearray(rng.choice(b"abcdegmu ") for _ in range(10))
        cursor = rng.randrange(10)
        mode = rng.randrange(3)
        if mode:
            word = b"mdebug" if mode == 1 else b"mdebu"
            # window_character writes its character at the cursor, then
            # compares back from there; key_sequence_differs reads from it.
            last = cursor if mode == 1 else cursor - 1
            for k, ch in enumerate(reversed(word)):
                ring[(last - k) % 10] = ch
        ctx["window-typed"] = (bytes(ring), cursor, mode)
    ring, cursor, mode = ctx["window-typed"]
    if base == "window-typed-text":
        return places["str_mdebug"]
    if base == "window-typed-keys":
        result = Sparse(10)
        result[0:10] = ring
        return result
    if base == "window-typed-cursor":
        return keys + cursor
    # A WM_CHAR's character, any byte (the high ones sign-extend).
    return ord("g") if mode == 2 or (edge == 1) else rng.choice((*b"abgmz9 \r", rng.randrange(256)))


def _route_target(rng, lay, st, guests, edge, places, ctx):
    """A window that a button's press reaches: the pointer dispatch's
    window (engine_windows' window-pointer-input), as a form with the
    hypertext links of the text drawn last on its surface, or a plain one."""
    from . import engine_windows, engine_controls
    from .ui import vtable_of
    obj = engine_windows.value(rng, lay, st, "window-pointer-input", edge, places, guests, ctx)
    data = bytearray(st.read_written(obj, 0x274))
    slots = {slot: "window_region_handled" for slot in (0x30, 0x34, 0x38, 0x3c, 0x40, 0x44, 0x48, 0x4c)}
    slots.update({slot: "thiscall2" for slot in (0x74, 0x78, 0x7c, 0x80, 0x84, 0x88,
                                                0x98, 0x9c, 0xa4, 0xa8, 0xac, 0xb0,
                                                0xb4, 0xb8, 0xbc, 0xc0)})
    form = rng.randrange(3) != 0
    slots.update({0x120: "window_is_form" if form else "window_not_form", 0x160: "window_link_press",
                  0x164: "window_link_press", 0x50: "window_region_handled", 0x6c: "thiscall2", 0xa0: "thiscall2"})
    size = 0x574 if form else 0x274
    a = lay.place(size, 0)
    full = bytearray(size)
    full[0:0x274] = data
    struct.pack_into("<I", full, 0, vtable_of(lay, st, slots, guests))
    if form:
        links = engine_controls.value(rng, lay, st, "engine-regions", None, places, guests, ctx)
        full[0x274 + 0xb4:0x274 + 0x114] = st.read_written(links, 0x60)
        for i in range(0x28):
            # A link's target: a number, -1 for a name in a block, -2 none.
            target = rng.choice((-1, -2, rng.randrange(0, 100)))
            struct.pack_into("<i", full, 0x274 + 0x114 + 4 * i, target)
            if target == -1:
                name = lay.place(8, 0)
                st.write(name, b"Link\0")
                struct.pack_into("<I", full, 0x274 + 0x1b4 + 4 * i, name)
    if rng.randrange(2):
        parent = lay.place(0x274, 0)
        st.write(parent, bytes(0x274))
        st.write(parent, struct.pack("<I", vtable_of(lay, st, {0x130: "thiscall1"}, guests)))
        st.write(parent + 0xa0, struct.pack("<I", 5))
        struct.pack_into("<I", full, 0x130, parent)
    struct.pack_into("<I", full, 0xb0, a)
    st.write(a, full)
    other = lay.place(0x274, 0)
    st.write(other, bytes(0x274))
    ctx["window-route-target"] = a
    ctx["window-route-other"] = other
    ctx["window-dispatch-initial"] = a
    return a


def callbacks():
    from .gen_overrides import Guest, RESULT
    from . import answers
    handled = answers.one_of(0, 1, why="the link handlers return whether they took the press (base vtable 0x006713c8)")
    return {
        "window_is_form": Guest(0, ("mov eax, ecx", "ret"), this=True,
                                returns=answers.this()),
        "window_not_form": Guest(0, ("xor eax, eax", "ret"), this=True,
                                 returns=answers.one_of(0, why="the plain window's slot 0x120, 0x005f9930")),
        "window_link_press": Guest(2, RESULT + ("and eax, 1", "ret 8"), this=True, returns=handled),
        # GetWindowRect of the host window (jgl's slot 0x38): its corner
        # somewhere on the desktop.
        "window_host_rect": Guest(1, ("push edx", "mov edx, dword ptr [esp+8]") + RESULT + (
            "and eax, 0x3ff", "mov dword ptr [edx], eax", "mov dword ptr [edx+8], eax") + RESULT + (
            "and eax, 0x1ff", "mov dword ptr [edx+4], eax", "mov dword ptr [edx+12], eax", "pop edx", "mov eax, 1", "ret 4"),
            this=True, returns=answers.one_of(0, 1, why="GetWindowRect's BOOL")),
        "window_modal_poll": Guest(0, RESULT + ("and eax, 1", "ret"),
                                   returns=answers.one_of(0, 1, why="a popup's poll: whether its loop goes on")),
        "window_modal_running": Guest(0, RESULT + ("and eax, 1", "ret"), this=True,
                                      returns=answers.one_of(0, 1, why="slot 0x118: whether the window still runs")),
        "jgl_window_init": Guest(4, RESULT + ("and eax, 1", "ret 16"), this=True,
                                 returns=answers.one_of(0, 1, why="jgl's Init 0x1003b400: 0 or 1 (docs/re/jgl.md)")),
    }


def stubs():
    """The recompiled window methods these call, recorded with their arguments,
    and the subsystems that the engine's start and shutdown call, each with
    what it can return."""
    from .gen_overrides import Guest, RESULT
    from . import answers
    zero = lambda why: answers.one_of(0, why=why)
    start = {
        # The module's object, which the start's world keeps at
        # ENGINE_START_JGL, or none.
        "engine_load_jgl": Guest(1, RESULT + ("test al, 1", "jz 1f", "xor eax, eax", "ret", "1:",
                                              f"mov eax, dword ptr [{ENGINE_START_JGL:#x}]", "ret"), game=True,
                                 returns=answers.pointer("jgl's object (engine_load_jgl), or none", null=True)),
        "engine_ui_init": Guest(2, ("xor eax, eax", "ret"), game=True, returns=zero("civ3/engine/startup.cpp returns 0")),
        "palette_manager_init": Guest(1, ("ret",), game=True),
        "palette_make": Guest(0, ("ret",), this=True, game=True),
        "palette_present": Guest(0, ("ret",), this=True, game=True),
        "fonts_initialize": Guest(1, RESULT + ("and eax, 1", "imul eax, eax, 3", "ret"), game=True,
                                  returns=answers.one_of(0, 3, why="civ3/engine/fonts.cpp: 0, or 3 without the font")),
        "timer_system_init": Guest(0, ("xor eax, eax", "ret"), game=True, returns=zero("civ3/engine/timer.cpp returns 0")),
    }
    for name in ("timer_system_shutdown", "engine_radio_sprites_shutdown",
                 "text_sprites_release", "fonts_shutdown",
                 "popup_defaults_release", "engine_ui_shutdown", "palette_manager_shutdown"):
        start[name] = Guest(0, ("ret",), game=True)
    start["string_pool_clear"] = Guest(0, ("ret",), this=True, game=True)
    start["engine_release_jgl"] = Guest(0, ("xor eax, eax", "ret"), game=True,
                                        returns=zero("civ3/engine/startup.cpp returns 0"))
    return start | {
        "window_cursor_update": Guest(4, ("ret",), game=True),
        "window_present_rectangle": Guest(1, ("ret",), game=True),
        "window_draw_frame": Guest(0, ("ret",), this=True, game=True),
        "region_map_hover": Guest(3, ("ret 12",), this=True, game=True),
        "region_map_hide_tip": Guest(0, ("ret",), this=True, game=True),
        "control_reset": Guest(0, ("ret",), this=True, game=True),
        "window_resize_base": Guest(4, ("ret 16",), this=True, game=True),
        "text_field_paint": Guest(0, ("ret",), this=True, game=True),
        "text_field_make": Guest(4, RESULT + ("and eax, 3", "ret 16"), this=True, game=True,
                                   returns=answers.one_of(0, 1, 2, 3, why="the field's making: 0 or an error (3 without a parent)")),
        # The older network layer's entries behind the manager cell that is
        # never set (docs/re/engine-legacy.md): a call is an error.
        "legacy_network_key_down": Guest(1, ("ud2",), this=True, game=True),
        "legacy_network_key_up": Guest(1, ("ud2",), this=True, game=True),
        "legacy_network_key_other": Guest(0, ("ud2",), this=True, game=True),
    }


STUB_ENTRIES = {0x006343D0: "engine_load_jgl", 0x006069C0: "engine_ui_init", 0x005FC140: "palette_manager_init",
                0x005FC000: "palette_make", 0x005FC030: "palette_present",
                0x0062B920: "fonts_initialize", 
                0x00620880: "timer_system_init",
                0x00620890: "timer_system_shutdown",
                0x0061F330: "engine_radio_sprites_shutdown", 0x0061DCF0: "text_sprites_release",
                0x0062B970: "fonts_shutdown", 
                0x00613990: "popup_defaults_release", 0x00606A00: "engine_ui_shutdown",
                0x005FC160: "palette_manager_shutdown", 0x0060F640: "string_pool_clear",
                0x00634390: "engine_release_jgl",
                0x00606B70: "window_cursor_update", 0x00606780: "window_present_rectangle",
                0x00607030: "window_draw_frame", 0x0060F4A0: "region_map_hover", 0x0060F520: "region_map_hide_tip", 0x0060AF60: "control_reset", 0x00604E80: "window_resize_base", 0x0061FF50: "text_field_paint", 0x0061F610: "text_field_make",
                0x00630780: "legacy_network_key_down", 0x006307D0: "legacy_network_key_up",
                0x00630820: "legacy_network_key_other"}

GUESTS.update({k: _guests() for k in KINDS})
