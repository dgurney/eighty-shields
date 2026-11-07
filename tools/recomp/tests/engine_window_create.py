"""A form made (issue #296): window_create and window_create_base
(docs/re/engine-windows.md, "Making a window"), on a form as its
constructor or an earlier making leaves it, with the arguments that the
callers pass and the window manager's roots.
"""

from __future__ import annotations

import random
import struct

KINDS = {"create-refreshed": 2, "create-root-count": 2, "create-host": 2, "form-creating": 4, "create-x": 5, "create-y": 5, "create-size": 3, "create-title": 3,
         "create-flags": 8, "create-parent": 1, "create-frame": 2, "create-frame-defaults": 2}
ORDER = list(KINDS)


def _guests():
    from . import engine_window_drawing
    return engine_window_drawing._guests() + (("window_detach_bar", None), ("create_refreshed_told", None))


GUESTS = {k: _guests() for k in KINDS}


def _d(v: int) -> bytes:
    return struct.pack("<I", v & 0xffffffff)


def _form(rng, lay, st, guests, edge, places, ctx):
    """A form as form_construct leaves it, or as an earlier making does
    (made, maybe open, with its frame surfaces, caption buttons and scroll
    bars, which the making releases first)."""
    from . import engine_window_drawing
    from .ui import vtable_of
    engine_window_drawing.value(rng, lay, st, "window-jgl-surfaces", None, places, guests, ctx)
    a = lay.place(0x574, 0)
    data = bytearray(0x574)
    slots = {0: "thiscall1", 8: "thiscall0", 0x10: "thiscall0", 0x1c: "window_detach_bar", 0x120: "window_is_form",
             0x134: "thiscall0", 0x18: "window_is_form"}
    struct.pack_into("<I", data, 0, vtable_of(lay, st, slots, guests))
    struct.pack_into("<I", data, 0x134, places["control_list_vtable"])
    struct.pack_into("<I", data, 0xb0, a)
    made = (edge != 0) if edge is not None else rng.randrange(2)
    struct.pack_into("<I", data, 0xa0, (4 | rng.randrange(2)) if made else 0)
    struct.pack_into("<I", data, 0x220, 2 if made else 0)
    region = bytearray(0x60)
    struct.pack_into("<Iii", region, 0, places["region_map_vtable"], -1, -1)
    struct.pack_into("<i", region, 0x18, -1)
    struct.pack_into("<I", region, 0x20, places["timer_vtable"])
    struct.pack_into("<I", region, 0x48, 5)
    struct.pack_into("<I", region, 0x5c, 1000)
    data[0xbc:0xbc + 0x60] = region
    struct.pack_into("<I", data, 0x274, places["form_surface_vtable"])
    if made:
        owned_vt = vtable_of(lay, st, {0: "thiscall1", 0xc: "thiscall1"}, guests)
        for i in range(4):
            o = lay.place(0x2b8, 0)
            st.write(o, bytes(0x2b8))
            st.write(o, _d(owned_vt))
            struct.pack_into("<I", data, 0x11c + 4 * i, o)
    st.write(a, bytes(data))
    ctx["window-lifetime-hover"] = (0, 0)
    ctx["window-lifetime-input"] = (0, 0)
    ctx["window-lifetime-references"] = [0, a]
    # In some states the heap runs out at one of the making's allocations
    # (its four frame surfaces and a form's background surface), which it
    # answers with 4.
    from .gen_overrides import M32
    ctx["allocation-limit"] = rng.choice((0, 1, 2, 3, 4, 5) + (M32,) * 10)
    ctx["form-creating"] = a
    return a


def _parent(rng, lay, st, guests, places, ctx):
    """A made window with its array of children and its ring of controls
    (engine_windows' focus ring), which the new window joins
    (window_add_child, flag 0x100000's window_register_control)."""
    from . import engine_windows
    from .ui import vtable_of
    engine_windows.value(rng, lay, st, "window-focus-ring", None, places, guests, ctx)
    a = ctx["window-control-parent"]
    st.write(a, _d(vtable_of(lay, st, {8: "thiscall0", 0x0c: "thiscall4"}, guests)))
    st.write(a + 0x9c, _d(0))
    st.write(a + 0xa0, _d(5 | (2 if rng.randrange(2) else 0)))
    st.write(a + 0xb0, _d(a))
    st.write(a + 0x1ac, struct.pack("<4i", 8, 24, 632, 472))
    st.write(a + 0x1bc, struct.pack("<4i", 0, 0, 640, 480))
    count = struct.unpack("<i", st.read_written(a + 0x22c, 4))[0]
    if not struct.unpack("<I", st.read_written(a + 0x224, 4))[0]:
        array = lay.place(40, 0)
        st.write(array, bytes(40))
        st.write(a + 0x224, struct.pack("<III", array, 10, 0))
    return a


def value(rng: random.Random, lay, st, base: str, edge: int | None, places: dict[str, int],
          guests: dict[str, int], ctx: dict | None = None) -> int:
    from .state import Sparse
    pick = lambda options: options[edge if edge is not None and edge < len(options) else rng.randrange(len(options))]
    if base == "create-refreshed":
        # The window refreshed with the new one (+0x15c), whose height
        # (slot 0x174) the client area leaves room for and which is told
        # of the making (slot 0x170), or none.
        # Every caller of window_create passes none: a 0 or a register it
        # cleared (0x0047b858, 0x0047e6c9, 0x00486734, 0x004971c8, 0x004fd0f8,
        # 0x005230b4, 0x0053ac0d, 0x005574d1, 0x0058c91f, 0x005cf66d), and
        # window_set_rect (0x0060221e) forwards its sixth, which its callers
        # all pass 0; window_create_base has only window_create's.
        if ctx["function"] in ("window_create", "window_create_base") or pick((0, 0, 1)) == 0:
            return 0
        from .ui import vtable_of
        hook = lay.place(20, 0)
        st.write(hook, bytes(20))
        st.write(hook, _d(vtable_of(lay, st, {0x170: "create_refreshed_told", 0x174: "drawing_height"}, guests)))
        st.write(hook + 16, _d(rng.choice((0, 8, 20))))
        return hook
    if base == "create-root-count":
        # The roots' count, the manager's. At the most there can be
        # (MAX_PARENTS) the making ends the program, which the tester's exit
        # stub cannot: the original would go on past it.
        from . import engine_windows
        count = engine_windows.value(rng, lay, st, "window-manager-count", None, places, guests, ctx)
        return count
    if base == "create-host":
        # The window the host window takes its frame from (window_set_host):
        # none before the main screen sets it, then the main screen's.
        if pick((0, 1)) == 0:
            return 0
        return _parent(rng, lay, st, guests, places, ctx)
    if base == "form-creating":
        return _form(rng, lay, st, guests, edge, places, ctx)
    if base in ("create-x", "create-y"):
        # A place on the screen or in the parent, or from its far side.
        place = pick((0, 40, 300, -1, -200))
        if place < 0:
            from . import ranges
            ranges.reached(st, "s1" if base == "create-y" else "s0",
                           "the controls' makings forward their callers' place (0x00614ac4, 0x00616862, 0x0061c9a1, "
                           "0x0061e04d, 0x0061f6b7), and window_set_rect its rectangle's (0x0060221e), with no check; "
                           "window_create_base counts a negative one from the far side")
        return place & 0xffffffff
    if base == "create-size":
        return pick((1, 120, 640))
    if base == "create-title":
        choice = pick((0, 1, 2))
        if choice == 0:
            return 0
        text = (b"", b"Title")[choice - 1]
        t = lay.place(len(text) + 1, 0)
        st.write(t, text + b"\0")
        return t
    if base == "create-flags":
        # Creation flags that the callers pass: framed (0x11, 0x411, a
        # title's 0x10), drawn in their parent (0x20, 0x8020), unframed
        # (0x80), a client size (0x800), scroll bars (4, 8, their own 0x40),
        # a control (0x100000), sprites' frames (0x30000000), a background
        # surface (0x40000000), 16 bits (0x80000000), at the back
        # (0x2000000), through the parent (0x80000).
        base_flags = pick((0x11, 0x411, 0x10, 0x20, 0x80, 0x8020, 0x80000, 0))
        # Scroll bars are the window's own (0x40): the tester cannot follow
        # a bar that scroll_bar_construct makes into its vtable's methods.
        extra = rng.choice((0, 0, 0x44, 0x48, 0x4c, 0x800, 0x84c, 0x100000, 0x30000000, 0x40000000, 0x80000000,
                            0x2000000))
        flags = base_flags | extra
        if extra & 0xf2000000:
            from . import ranges
            ranges.reached(st, "s5", "the controls' makings forward their callers' flags with 0x100000 (0x00614a88, "
                                     "0x00616821, 0x0061c965, 0x0061e011, 0x0061f67a) and the popups' runs theirs with "
                                     "0x10000000 and 0x800 (0x00611684, 0x00611738), unchecked")
        # The parent, which the next argument gives: controls have one.
        ctx["create-parent"] = 0 if rng.randrange(3) == 0 else _parent(rng, lay, st, guests, places, ctx)
        if flags & 0x100000 and not ctx["create-parent"]:
            flags &= ~0x100000
        return flags & 0xffffffff
    if base == "create-parent":
        return ctx["create-parent"]
    if base == "create-frame":
        # The frame's sizes a caller passes (title, border, bottom), or none.
        if pick((0, 1)) == 0:
            return 0
        a = lay.place(12, 0)
        st.write(a, struct.pack("<3i", *rng.choice(((24, 8, -1), (35, 3, 3), (35, 0, 0), (35, 1, 3)))))
        return a
    if base == "create-frame-defaults":
        # The frame sprites that start-up loads (0x0054d3e0), or none yet.
        from . import drawing
        result = Sparse(0x2c)
        loaded = pick((0, 1)) == 1
        result[0:0x2c] = b"".join(_d(drawing.value(rng, lay, st, "drawing-sprite", 2, places, guests, ctx)
                                     if loaded else 0) for _ in range(11))
        return result
    raise ValueError(base)


def callbacks():
    from .gen_overrides import Guest
    from . import answers
    return {
        # refreshed_with's slot 0x170 (the new window): 0, as the made
        # windows the fixture passes answer; an error would be returned.
        "create_refreshed_told": Guest(1, ("xor eax, eax", "ret 4"), this=True,
                                       returns=answers.one_of(0, why="the fixture's refreshed window accepts the new one")),
    }
