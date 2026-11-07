"""Engine timers and window geometry, as their constructors and setters
leave them. The timer's API handles are opaque; its object and intervals
come from timer_configure_callback/method and start/stop (0x00620500 onward).
"""

from __future__ import annotations

import random
import struct

KINDS = {"engine-timer": 8, "engine-timer-configured": 8, "timer-tick-object": 8, "engine-jgl": 2,
         "window-tree": 4, "window-tree-target": 3, "window-array": 6, "window-array-full": 3,
         "window-array-shrink": 6, "window-array-target": 3, "window-new-child": 1, "window-with-scrollbars": 6, "window-scroll-position": 6, "window-key-input": 4, "window-pointer-input": 8, "window-region-x": 1, "window-region-y": 1, "window-title": 4, "window-capture": 4, "window-capture-rect": 2, "window-captured": 2, "window-raw-key-input": 4, "engine-form": 4, "engine-form-surface": 4, "engine-form-frame": 6, "window-focus-ring": 5, "window-show-target": 4, "engine-jgl-loader": 4,
         "engine-jgl-name": 1, "engine-jgl-release": 2, "engine-jgl-module": 2, "window-pixel": 8, "window-extent": 6, "window-rectangle": 8, "window-control-list": 5, "window-control-member": 5, "window-focus-member": 4, "window-lifetime": 6,
         "window-hover-primary": 2, "window-hover-secondary": 2, "window-input-primary": 2,
         "window-input-secondary": 2, "window-lifetime-reference": 3, "window-tooltip-owner": 3, "window-resource-defaults": 2, "window-scroll-width": 2}
ORDER = [
    "engine-timer",
    "engine-timer-configured",
    "timer-tick-object",
    "engine-jgl",
    "window-tree",
    "window-tree-target",
    "window-array",
    "window-array-full",
    "window-array-shrink",
    "window-array-target",
    "window-new-child",
    "window-with-scrollbars",
    "window-scroll-position",
    "window-key-input",
    "window-pointer-input",
    "window-region-x",
    "window-region-y",
    "window-title",
    "window-capture",
    "window-capture-rect",
    "window-captured",
    "window-raw-key-input",
    "engine-form",
    "engine-form-surface",
    "engine-form-frame",
    "window-focus-ring",
    "window-show-target",
    "engine-jgl-loader",
    "engine-jgl-name",
    "engine-jgl-release",
    "engine-jgl-module",
    "window-pixel",
    "window-extent",
    "window-rectangle",
    "window-control-list",
    "window-control-member",
    "window-focus-member",
    "window-lifetime",
    "window-hover-primary",
    "window-hover-secondary",
    "window-input-primary",
    "window-input-secondary",
    "window-lifetime-reference",
    "window-tooltip-owner",
    "window-resource-defaults",
    "window-scroll-width",
]
GUESTS = {k: (("cdecl0", None), ("cdecl1", None), ("thiscall0", None)) for k in KINDS}
for _kind in ("engine-timer", "engine-timer-configured", "timer-tick-object"):
    GUESTS[_kind] += (("cdecl2", None),)
for _kind in ("engine-timer-caret", "engine-timer-plain", "engine-timer-method",
              "timer-start-periodic", "timer-start-window"):
    KINDS[_kind] = 8
    ORDER.insert(3, _kind)
    GUESTS[_kind] = GUESTS["engine-timer"]
GUESTS["engine-jgl-loader"] = (("thiscall0", None), ("engine_jgl_factory", None))
GUESTS["engine-jgl-release"] = (("thiscall0", None),)
GUESTS["window-show-target"] = (("thiscall0", None), ("thiscall4", None), ("drawing_height", None))
GUESTS["engine-jgl"] = (("thiscall0", None), ("jgl_hwnd", None), ("engine_pump", None))
GUESTS["window-focus-ring"] = (("thiscall1", None),)
GUESTS["window-control-list"] = GUESTS["window-focus-ring"]
GUESTS["window-control-member"] = GUESTS["window-focus-ring"]
GUESTS["window-focus-member"] = GUESTS["window-focus-ring"]
GUESTS["window-lifetime"] = (("thiscall0", None), ("thiscall1", None), ("window_detach_bar", None))
GUESTS["engine-form"] = (("thiscall0", None), ("thiscall1", None), ("window_detach_bar", None))
GUESTS["engine-form-surface"] = GUESTS["engine-form"]
GUESTS["engine-form-frame"] = GUESTS["engine-form"]
GUESTS["window-raw-key-input"] = (("thiscall0", None), ("window_key_one", None), ("window_key_two", None), ("window_hook_one", None), ("window_hook_two", None))
GUESTS["window-pointer-input"] = (("thiscall0", None), ("thiscall2", None), ("window_region_handled", None), ("cdecl2", None))
GUESTS["window-key-input"] = (("thiscall0", None), ("window_key_one", None), ("window_key_two", None), ("window_hook_one", None), ("window_hook_two", None))
GUESTS["window-capture"] = (("thiscall0", None), ("thiscall4", None), ("drawing_height", None))
GUESTS["window-title"] = (("thiscall0", None), ("thiscall1", None), ("thiscall2", None), ("thiscall4", None), ("drawing_height", None))
GUESTS["window-tree"] = (("thiscall0", None), ("thiscall4", None), ("drawing_height", None))
for _kind in ("window-array", "window-array-full", "window-array-shrink", "window-array-target", "window-new-child"):
    GUESTS[_kind] = (("thiscall0", None),)


for _kind, _edges in (("window-drawing-start", 4), ("window-manager-roots", 5), ("window-manager-count", 1),
                      ("window-manager-order", 1), ("window-manager-draw-count", 1),
                      ("window-manager-top", 1), ("window-new-root", 4),
                      ("window-manager-target", 4), ("window-manager-self", 4),
                      ("window-position", 4), ("window-position-x", 5),
                      ("window-position-y", 5), ("window-parent-clip", 3),
                      ("window-screen-jgl", 2)):
    KINDS[_kind] = _edges
    ORDER.insert(0, _kind) if _kind == "window-drawing-start" else ORDER.append(_kind)
    GUESTS[_kind] = (("thiscall0", None), ("thiscall4", None), ("drawing_height", None),
                     ("drawing_get_clip", None), ("drawing_clip", None))

ORDER.remove("window-manager-self")
ORDER.insert(0, "window-manager-self")
ORDER.remove("window-scroll-width")
ORDER.append("window-scroll-width")

for _kind, _edges in (("timer-method-user", 4), ("timer-window-user", 2),
                      ("timer-repeat-user", 2), ("timer-method-argument", 1),
                      ("timer-method-interval", 4),
                      ("timer-plain-user", 1), ("timer-plain-interval", 5), ("timer-message-window", 1),
                      ("timer-clock", 1)):
    KINDS[_kind] = _edges
    ORDER.append(_kind)
    GUESTS[_kind] = ()

KINDS["engine-frame-defaults"] = 1
ORDER.append("engine-frame-defaults")
GUESTS["engine-frame-defaults"] = ()

for _kind, _edges in (("window-dispatch-initial", 1), ("window-pump-hover-primary", 3),
                      ("window-pump-hover-secondary", 1), ("window-pointer-alternate", 2), ("window-scroll-limit", 5),
                      ("window-scroll-h-position", 6), ("window-scroll-page", 3)):
    KINDS[_kind] = _edges
    ORDER.append(_kind)
    GUESTS[_kind] = GUESTS["window-tree"] if "hover" in _kind else ()
ORDER.remove("window-scroll-width")
ORDER.append("window-scroll-width")

# The presses' bridges, whose point follows the pressed buttons' flag.
POINT_AFTER_BUTTONS = frozenset({"window_route_left_down", "window_route_right_down"})
# The manager's functions that the exit's destruction of open roots reaches
# after engine_shutdown has released jgl's screen surface.
SHUTDOWN_REACHED = frozenset({"window_unregister_root", "windows_update", "windows_refresh_clips"})


def _window(rng, lay, st, guests, edge, ctx):
    from .ui import vtable_of
    bar_width = ctx.setdefault("window-scroll-width", rng.choice((10, 20)))
    count = (0, 1, 2, 3)[edge] if edge is not None else rng.randrange(4)
    addresses = [lay.place(0x274, 0) for _ in range(count + 1)]
    vtable = vtable_of(lay, st, {0x0c: "thiscall4"}, guests)
    hook = lay.place(20, 0)
    st.write(hook, bytes(20))
    st.write(hook, struct.pack("<I", vtable_of(lay, st, {0x174: "drawing_height"}, guests)))
    st.write(hook + 16, struct.pack("<I", rng.choice((0, 8, 16, 20, 32))))
    for k, a in enumerate(addresses):
        fields = bytearray(0x274)
        def put(offset, value):
            struct.pack_into("<I", fields, offset, value & 0xffffffff)
        put(0, vtable)
        # Creation flags and frame settings are supplied by the caller;
        # the geometry methods only interpret these named bits.
        flags = rng.choice((0, 0x20, 0x8020, 0x1000, 0x11, 0x401, 4, 8, 12,
                            0x411, 0x8000, 0x40000020, 0x20000011))
        # A child in its parent's control ring was registered through
        # creation's flag0x100000 path; ordinary owned children needn't be.
        if k and not struct.unpack("<I", st.read_written(addresses[k - 1] + 0x9c, 4))[0] & 0x1000:
            flags |= 0x100000
        put(0x9c, flags)
        # Creation0x00603e20 derives style bit2 from flags0x1d. The bit
        # describes a frame; it does not require a parent window.
        put(0xa0, 4 | (2 if flags & 0x1d else 0) | rng.randrange(2))
        put(0x130, addresses[k - 1] if k else 0)
        put(0x15c, hook if rng.randrange(2) else 0)
        # Image defaults(24,8,-1), then startup54d3e0's(35,3,3).
        # Setter callers subsequently use border0/1 and bottom0.
        title, border, bottom = rng.choice(((24, 8, -1), (35, 3, 3), (35, 0, 0),
                                            (35, 1, 3), (35, 0, 3)))
        put(0x180, title)
        put(0x184, border)
        put(0x188, bottom)
        put(0xb0, a)
        border = struct.unpack_from("<I", fields, 0x184)[0]
        title = struct.unpack_from("<I", fields, 0x180)[0]
        bottom = struct.unpack_from("<i", fields, 0x188)[0]
        x, y = rng.randrange(-1024, 2049), rng.randrange(-1024, 2049)
        width, height = rng.randrange(128, 2049), rng.randrange(128, 2049)
        if flags & 0x1d:
            # Creation60416... stores the requested outer rectangle, then
            # derives client coordinates with window_inner_rect666b0.
            pad_x = border if flags & 0x411 else 0
            pad_top = (title if flags & 0x10 else pad_x)
            if struct.unpack_from("<I", fields, 0x15c)[0] and not flags & 0x20000000:
                pad_top += struct.unpack("<I", st.read_written(hook + 16, 4))[0]
            pad_bottom = (bottom if bottom != -1 else border) if flags & 0x411 else 0
            for off, value in zip((0x1bc, 0x1c0, 0x1c4, 0x1c8), (x, y, x + width, y + height)):
                put(off, value)
            client = (pad_x, pad_top, width - pad_x - (bar_width if flags & 8 else 0),
                      height - pad_bottom - (bar_width if flags & 4 else 0))
        else:
            # Unframed creation leaves its outer rectangle at ctor zero.
            client = (x, y, x + width, y + height)
        for off, value in zip((0x1ac, 0x1b0, 0x1b4, 0x1b8), client):
            put(off, value)
        for off, value in zip((0x1cc, 0x1d0, 0x1d4, 0x1d8), client):
            put(off, value)
        for off, value in zip((0x1dc, 0x1e0, 0x1e4, 0x1e8), (0, 0, 1024, 768)):
            put(off, value)
        if k < count:
            children = lay.place(40, 0)
            st.write(children, struct.pack("<10I", addresses[k + 1], *([0] * 9)))
            put(0x224, children)
            put(0x228, 10)
            put(0x22c, 1)
            if not struct.unpack_from("<I", fields, 0x9c)[0] & 0x1000:
                node = lay.place(0x1c, 0)
                st.write(node, struct.pack("<7I", 0, addresses[k + 1], 0, node, node, 0, 0))
                put(0x138, node)
                put(0x13c, node)
                put(0x140, 1)
        st.write(a, fields)
    if ctx is not None:
        ctx["window-tree-targets"] = addresses
    # Geometry follows parents; contains follows children. Starting in the
    # middle exercises both without a cycle that a real window tree lacks.
    return addresses[rng.randrange(len(addresses))]


def _manager(rng, lay, st, guests, edge, places, ctx):
    from .ui import vtable_of
    if "window-manager-roots" in ctx:
        return
    ctx.setdefault("window-scroll-width", rng.choice((10, 20)))
    count = edge if edge is not None else rng.randrange(5)
    roots, all_windows = [], []
    for _ in range(count):
        _window(rng, lay, st, guests, rng.randrange(4), ctx)
        chain = ctx["window-tree-targets"]
        roots.append(chain[0])
        all_windows.extend(chain)
        for a in chain:
            st.write(a, struct.pack("<I", vtable_of(lay, st, {8: "thiscall0", 0x0c: "thiscall4"}, guests)))
    spare = lay.place(0x274, 0)
    st.write(spare, bytes(0x274))
    st.write(spare, struct.pack("<I", vtable_of(lay, st, {8: "thiscall0"}, guests)))
    st.write(spare + 0x9c, struct.pack("<I", rng.choice((0, 0x2000000))))
    st.write(spare + 0xa0, struct.pack("<I", 4))
    st.write(spare + 0xb0, struct.pack("<I", spare))
    top = 0
    drawing = []
    def shown(a):
        while a:
            if not struct.unpack("<I", st.read_written(a + 0xa0, 4))[0] & 1:
                return False
            a = struct.unpack("<I", st.read_written(a + 0x130, 4))[0]
        return True
    def append(a):
        count = struct.unpack("<I", st.read_written(a + 0x22c, 4))[0]
        array = struct.unpack("<I", st.read_written(a + 0x224, 4))[0]
        children = [struct.unpack("<I", st.read_written(array + i * 4, 4))[0] for i in range(count)]
        hit = False
        for child in children:
            if struct.unpack("<I", st.read_written(child + 0x9c, 4))[0] & 0x20:
                continue
            if top and child == top:
                drawing.clear()
                hit = True
            if shown(child):
                append(child)
            if top and hit:
                break
        if not top or not hit:
            for child in children:
                if top and child == top:
                    drawing.clear()
                    hit = True
                if struct.unpack("<I", st.read_written(child + 0x9c, 4))[0] & 0x20 and shown(child):
                    append(child)
                if top and hit:
                    break
        if shown(a):
            drawing.append(a)
    for a in roots:
        if top and a == top:
            drawing.clear()
        if shown(a):
            append(a)
    clip = lay.place(16, 0)
    st.write(clip, struct.pack("<4i", 0, 0, 1024, 768))
    screen = lay.place(0x24, 0)
    st.write(screen, bytes(0x24))
    st.write(screen, struct.pack("<I", vtable_of(lay, st, {0xd0: "drawing_get_clip", 0xd4: "drawing_clip"}, guests)))
    st.write(screen + 8, struct.pack("<I", clip))
    ctx.update({"window-manager-roots": roots, "window-manager-all": all_windows,
                "window-manager-spare": spare, "window-manager-top": top,
                "window-manager-order": drawing, "window-screen-jgl": screen})

def _pointer_input(rng, lay, st, guests, edge, places, ctx):
    from .ui import vtable_of
    from . import engine_controls
    region_map = engine_controls.value(rng, lay, st, "engine-regions", edge, places, guests, ctx)
    obj = lay.place(0x274, 0)
    data = bytearray(0x274)
    slots = {slot: "window_region_handled" for slot in (0x30, 0x34, 0x38, 0x3c, 0x40, 0x44, 0x48, 0x4c)}
    slots.update({slot: "thiscall2" for slot in (0x74, 0x78, 0x7c, 0x80, 0x84, 0x88,
                                                0x98, 0x9c, 0xa4, 0xa8, 0xac, 0xb0,
                                                0xb4, 0xb8, 0xbc, 0xc0)})
    struct.pack_into("<I", data, 0, vtable_of(lay, st, slots, guests))
    struct.pack_into("<I", data, 0x9c, rng.choice((0, 0, 0x200000)))
    struct.pack_into("<I", data, 0xa0, rng.choice((5, 5, 13)))
    data[0xbc:0x11c] = st.read_written(region_map, 0x60)
    hook = lay.place(4, 0)
    st.write(hook, struct.pack("<I", vtable_of(lay, st, {0x1c: "thiscall0"}, guests)))
    for offset in range(0x14, 0x9c, 4):
        struct.pack_into("<I", data, offset, hook if rng.randrange(2) else 0)
    for offset in range(0x23c, 0x25c, 4):
        struct.pack_into("<I", data, offset, guests["cdecl2"] if rng.randrange(2) else 0)
    st.write(obj, data)
    ctx["window-dispatch-initial"] = obj
    return obj


def _key_input(rng, lay, st, guests, edge, ctx=None, raw=False):
    from .ui import vtable_of
    depth = edge if edge is not None else rng.randrange(4)
    windows = [lay.place(0x274, 0) for _ in range(depth + 1)]
    vt = vtable_of(lay, st, {0x8c: "window_key_two", 0x90: "window_key_one", 0x94: "window_key_one", 0xd4: "window_key_one", 0x12c: "thiscall0"}, guests)
    hook = lay.place(4, 0)
    st.write(hook, struct.pack("<I", vtable_of(lay, st, {0x1c: "thiscall0"}, guests)))
    for i, obj in enumerate(windows):
        data = bytearray(0x274)
        struct.pack_into("<I", data, 0, vt)
        # Modal input routing reaches disabled controls as well; dispatch
        # rejects disabled flag 0x200000 and transient style bit 8 itself.
        struct.pack_into("<I", data, 0x9c, rng.choice((0, 0, 0x200000)))
        struct.pack_into("<I", data, 0xa0, rng.choice((5, 5, 13)))
        struct.pack_into("<I", data, 0x130, windows[i - 1] if i else 0)
        if i < depth:
            node = lay.place(0x1c, 0)
            values = [0, windows[i + 1], 0, node, node, 0, 0]
            st.write(node, struct.pack("<7I", *values))
            struct.pack_into("<5I", data, 0x134, 0, node, node, 1, 0)
        if raw:
            for offset in (0x26c, 0x270):
                if rng.randrange(2):
                    bar = lay.place(0x13c0, 0)
                    st.write(bar, bytes(0x13c0))
                    st.write(bar, struct.pack("<I", vt))
                    struct.pack_into("<I", data, offset, bar)
            struct.pack_into("<I", data, 0x260, guests["window_hook_one"] if rng.randrange(2) else 0)
        for offset in (0x38, 0x3c, 0x40):
            struct.pack_into("<I", data, offset, hook if rng.randrange(2) else 0)
        struct.pack_into("<I", data, 0x25c, guests["window_hook_two"] if rng.randrange(2) else 0)
        struct.pack_into("<I", data, 0x264, guests["window_hook_one"] if rng.randrange(2) else 0)
        st.write(obj, data)
    if ctx is not None:
        ctx["window-dispatch-initial"] = windows[0]
    return windows[0]


def _lifetime(rng, lay, st, guests, edge, places, ctx):
    from .ui import vtable_of
    # A constructed window, optionally made with controls/scrollbars and
    # owned frame surfaces. Failed frame allocation leaves a prefix of the
    # four surfaces; successful creation leaves all four.
    value(rng, lay, st, "window-focus-ring", (edge % 5) if edge is not None else None, places, guests, ctx)
    obj = ctx["window-control-parent"]
    children = ctx["window-control-members"]
    vt = vtable_of(lay, st, {0: "thiscall1", 8: "thiscall0", 0x10: "thiscall0", 0x1c: "window_detach_bar"}, guests)
    st.write(obj, struct.pack("<I", vt))
    st.write(obj + 0x134, struct.pack("<I", places["control_list_vtable"]))
    st.write(obj + 0xb0, struct.pack("<I", obj))
    st.write(obj + 0xa0, struct.pack("<I", 4 | rng.randrange(2)))
    st.write(obj + 0x220, struct.pack("<I", 2))
    region = bytearray(0x60)
    struct.pack_into("<Iii", region, 0, places["region_map_vtable"], -1, -1)
    struct.pack_into("<i", region, 0x18, -1)
    struct.pack_into("<I", region, 0x20, places["timer_vtable"])
    struct.pack_into("<I", region, 0x48, 5)
    struct.pack_into("<I", region, 0x5c, 1000)
    st.write(obj + 0xbc, region)
    for child in children:
        st.write(child, struct.pack("<I", vt))
        st.write(child + 0xbc, region)
        st.write(child + 0x134, struct.pack("<I", places["control_list_vtable"]))
        st.write(child + 0xb0, struct.pack("<I", child))
        st.write(child + 0x220, struct.pack("<I", 2))
    if children:
        array = lay.place(40, 0)
        st.write(array, struct.pack("<10I", *(children + [0] * (10 - len(children)))))
        st.write(obj + 0x224, struct.pack("<III", array, 10, len(children)))
    refs = [0, obj] + children
    flags = 0
    if edge in (1, 3, 5) or edge is None and rng.randrange(2):
        parent = lay.place(0x274, 0)
        st.write(parent, bytes(0x274))
        st.write(parent, struct.pack("<I", vt))
        st.write(parent + 0xa0, struct.pack("<I", 5))
        array = lay.place(40, 0)
        st.write(array, struct.pack("<10I", obj, *([0] * 9)))
        st.write(parent + 0x224, struct.pack("<III", array, 10, 1))
        st.write(obj + 0x130, struct.pack("<I", parent))
        node, payload = lay.place(0x1c, 0), lay.place(4, 0)
        st.write(payload, bytes(4))
        st.write(node, struct.pack("<7I", 0, obj, payload, node, node, 0, 0))
        st.write(parent + 0x134, struct.pack("<6I", places["control_list_vtable"], node, node, 1, 0, 0))
        flags |= 0x100000
        refs.append(parent)
    owned_vt = vtable_of(lay, st, {0: "thiscall1", 0xc: "thiscall1"}, guests)
    def owned(size):
        a = lay.place(size, 0)
        st.write(a, bytes(size))
        st.write(a, struct.pack("<I", owned_vt))
        return a
    frames = edge if edge is not None and edge < 5 else rng.randrange(5)
    for i in range(frames):
        st.write(obj + 0x11c + 4 * i, struct.pack("<I", owned(0x2b8)))
    for i in range(3):
        if rng.randrange(2):
            st.write(obj + 0x150 + 4 * i, struct.pack("<I", owned(0x6d4)))
    for offset, bit in ((0x26c, 8), (0x270, 4)):
        if rng.randrange(2):
            st.write(obj + offset, struct.pack("<I", owned(0x13c0)))
            flags |= bit
    if flags & 12:
        flags |= 0x40 if rng.randrange(2) else 0
        st.write(obj + 0xa0, struct.pack("<I", 6 | rng.randrange(2)))
    st.write(obj + 0x9c, struct.pack("<I", flags))
    if rng.randrange(2):
        title = lay.place(6, 0)
        st.write(title, b"Title\0")
        st.write(obj + 0x14c, struct.pack("<I", title))
    hovered = rng.choice(refs)
    ctx["window-lifetime-hover"] = (hovered, 0) if rng.randrange(2) else (0, hovered)
    captured = rng.choice(refs)
    ctx["window-lifetime-input"] = rng.choice(((0, 0), (captured, 0), (0, captured), (captured, captured)))
    ctx["window-lifetime-references"] = refs
    return obj


def _array(rng, lay, st, guests, edge, ctx, shrink, full=False):
    from .ui import vtable_of
    # Window creation inserts its owned window once; reordering only moves
    # that existing entry. Capacities come from +/-10 grow/shrink methods.
    count = (0, 1, 2, 9, 10, 11)[edge] if edge is not None else rng.randrange(21)
    if full:
        count = (0, 10, 20)[edge] if edge is not None else rng.randrange(4) * 10
    if shrink:
        capacity = ((count + 9) // 10 + 1) * 10
    else:
        capacity = (count + 9) // 10 * 10
    addresses = [lay.place(0x274, 0) for _ in range(count + 2)]
    vtable = vtable_of(lay, st, {0x08: "thiscall0"}, guests)
    for a in addresses:
        fields = bytearray(0x274)
        struct.pack_into("<I", fields, 0, vtable)
        struct.pack_into("<I", fields, 0x9c, rng.choice((0x20, 0x2000020)))
        struct.pack_into("<I", fields, 0x130, addresses[0] if a != addresses[0] else 0)
        st.write(a, fields)
    children = lay.place(capacity * 4, 0) if capacity else 0
    if capacity:
        st.write(children, struct.pack("<" + "I" * capacity, *(addresses[1:count + 1] + [0] * (capacity - count))))
    st.write(addresses[0] + 0x224, struct.pack("<III", children, capacity, count))
    ctx["window-array-targets"] = addresses[1:count + 2]
    # Growth uses an unchecked allocation. A failure crashes the original
    # before returning to any game caller (0x006034a0, 0x00603510).
    ctx["allocations-hold"] = True
    return addresses[0]


def value(rng: random.Random, lay, st, base: str, edge: int | None, places: dict[str, int],
          guests: dict[str, int], ctx: dict | None = None) -> int:
    if base in ("timer-method-user", "timer-window-user", "timer-repeat-user"):
        from . import ranges
        mode = edge if edge is not None else rng.randrange(KINDS[base])
        if base == "timer-window-user":
            mode = 1 if mode == 0 else 3
        elif base == "timer-repeat-user":
            mode += 1
        ctx["timer-method-mode"] = mode
        ctx["timer-method-user-base"] = base
        argument = lay.place(4, 0)
        st.write(argument, bytes(4))
        ctx["timer-method-argument"] = argument
        if mode == 3:
            user = lay.place(4, 0)
            st.write(user, bytes(4))
            ctx["timer-method-argument"] = 37
            ranges.reached(st, "s1", "map delayed selection4eb469/4eb6d7 forwards its MainScreen context to timer_set_window and timer_configure_method")
        else:
            user = mode
        if mode and mode != 3:
            ranges.reached(st, "s1", "region_map_hover60f4fb forwards any matched index below count; button repeat60b48e/60b508/60b777/60b9ea forwards1/2")
        intervals = (250, 500) if mode == 3 else (50,) if base != "timer-method-user" else (
            (500, 1000) if mode == 0 else (50, 500, 1000))
        configured_interval = rng.choice(intervals)
        ctx["timer-method-interval"] = configured_interval
        obj = ctx["timer-configuring-object"]
        if struct.unpack("<I", st.read_written(obj + 0x14, 4))[0]:
            # A configured timer is reused by the same owner. Region indices
            # and repeat phases may change, but the owning context does not.
            st.write(obj + 0x18, struct.pack("<II", ctx["timer-method-argument"], user))
            st.write(obj + 0x20, struct.pack("<I", configured_interval))
            if configured_interval != 50:
                st.write(obj + 8, struct.pack("<I", 1))
        return user
    if base == "timer-method-argument":
        from . import ranges
        ranges.reached(st, "s2", "map delayed selection4eb469/4eb6d7 pass a16-bit linear tile index; button repeat60b48e/60b508 instead passes its Control pointer and region hover60f4fb passes its Map pointer")
        return ctx["timer-method-argument"]
    if base == "timer-plain-interval":
        from . import ranges
        obj = ctx["timer-configuring-object"]
        previous = struct.unpack("<I", st.read_written(obj + 0x20, 4))[0]
        intervals = (66,) if previous == 66 else (1000, 4000) if previous in (1000, 4000) else (
            (30000, 59999) if previous >= 30000 else (66, 1000, 4000, 30000, 59999))
        interval = intervals[edge % len(intervals)] if edge is not None else rng.choice(intervals)
        if interval > 59081:
            ranges.reached(st, "s2", "ambience4d7f60 computes rand()%30000+30000; rand's0..32767 domain permits every30000..59999 interval")
        return interval
    if base == "timer-plain-user":
        obj = ctx["timer-configuring-object"]
        user = struct.unpack("<I", st.read_written(obj + 0x1c, 4))[0]
        if not user:
            user = lay.place(4, 0)
            st.write(user, bytes(4))
        return user
    if base == "timer-method-interval":
        from . import ranges
        interval = ctx["timer-method-interval"]
        if interval == 50:
            ranges.reached(st, "s3", "scrollbar_create60d03a/60d1a7 sets its buttons' repeat interval50; button60b48e/60b508 forwards it through timer_set_window into timer_configure_method")
        return interval
    if base == "timer-message-window":
        from . import ranges
        ranges.reached(st, "s0", "the platform's jgl window handle is1; timer dispatch user32.cpp forwards that opaque HWND to the callback")
        return 1
    if base == "timer-clock":
        from . import ranges
        ranges.reached(st, "s3", "DispatchMessage forwards the WM_TIMER message timestamp from tick_count; elapsed milliseconds are not bounded by recorded session durations")
        return 100000
    if base == "window-dispatch-initial":
        return ctx["window-dispatch-initial"]
    if base == "window-pointer-alternate":
        from . import ranges
        mode = edge if edge is not None else rng.randrange(2)
        if mode:
            ranges.reached(st, "s3" if ctx["function"] in POINT_AFTER_BUTTONS else "s2", "window_at_pointer609110 sets mode1 for captured secondary input or a frame hit selected by608d50; it forwards that mode through608a40..608c50")
        return mode
    if base == "window-pump-hover-primary":
        from . import ranges
        obj = _window(rng, lay, st, guests, None, ctx)
        for a in ctx["window-tree-targets"]:
            style = struct.unpack("<I", st.read_written(a + 0xa0, 4))[0]
            st.write(a + 0xa0, struct.pack("<I", style | 1))
        which = edge if edge is not None else rng.randrange(3)
        ctx["window-pump-hover-secondary"] = obj if which == 2 else 0
        if which == 1:
            ranges.reached(st, "g:engine_hovered_window", "raw button down608a40/608bd0 stores the shown window until button up; a held mouse button leaves it nonnull between pump iterations")
        return obj if which == 1 else 0
    if base == "window-pump-hover-secondary":
        from . import ranges
        obj = ctx["window-pump-hover-secondary"]
        if obj:
            ranges.reached(st, "g:engine_hovered_window2", "raw button down608a40/608bd0 stores the shown window for secondary/frame input until button up; this excludes the primary hovered window")
        return obj
    if base == "engine-frame-defaults":
        return places["window_frame_initial"]
    if base == "window-drawing-start":
        _manager(rng, lay, st, guests, edge + 1 if edge is not None else rng.randrange(1, 5), places, ctx)
        obj = ctx["window-manager-roots"][0]
        style = struct.unpack("<I", st.read_written(obj + 0xa0, 4))[0]
        st.write(obj + 0xa0, struct.pack("<I", style | 1))
        # windows_update cleared the order immediately before invoking its
        # first open root. The old unused entries remain irrelevant.
        ctx["window-manager-order"] = []
        return obj
    if base.startswith("window-manager-") or base in ("window-new-root", "window-position", "window-screen-jgl"):
        from .state import Sparse
        # A window of the manager's needs at least one root.
        _manager(rng, lay, st, guests, edge if base == "window-manager-roots" else
                 ((edge + 1 if edge is not None else rng.randrange(1, 5))
                  if base in ("window-manager-self", "window-position") else None), places, ctx)
        roots = ctx["window-manager-roots"]
        if base == "window-manager-roots":
            result = Sparse(512)
            result[0:512] = struct.pack("<128I", *roots, *([0] * (128 - len(roots))))
            return result
        if base == "window-manager-count":
            return len(roots)
        if base == "window-manager-order":
            order = ctx["window-manager-order"]
            result = Sparse(2048)
            result[0:2048] = struct.pack("<512I", *order, *([0] * (512 - len(order))))
            return result
        if base == "window-manager-draw-count":
            return len(ctx["window-manager-order"])
        if base == "window-manager-top":
            return ctx["window-manager-top"]
        if base == "window-screen-jgl":
            # jgl's screen surface, from engine_start (0x0056c31a passes
            # flag 0x8000) before any window until engine_shutdown releases
            # it (0x006204e7); after that only the exit's destruction of open
            # roots reaches the manager (docs/re/engine-windows.md, "The
            # window manager").
            if ctx["function"] not in SHUTDOWN_REACHED or roots or edge != 0:
                return ctx["window-screen-jgl"]
            from . import ranges
            ranges.reached(st, "g:window_screen_surface+4",
                           "engine_shutdown 0x006204b0 releases jgl's screen surface at the program's end, and the exit's "
                           "destruction of a form still open reaches window_reset's 0x006039d8, then windows_update and "
                           "windows_refresh_clips")
            return 0
        if base == "window-new-root":
            return ctx["window-manager-spare"]
        if base == "window-manager-target":
            return rng.choice([ctx["window-manager-spare"], *roots])
        if base in ("window-manager-self", "window-position"):
            obj = rng.choice(ctx["window-manager-all"])
            ctx["window-position-object"] = obj
            return obj
    if base in ("window-position-x", "window-position-y"):
        from . import ranges
        # The callers compute the place (window_fit's 0x00606fcd..0x00607018,
        # the scroll bars' 0x0060ddad..0x0060de0f, the context menu's
        # 0x0061a789, the list's 0x00613c22) without bounding it.
        ranges.reached(st, "s1" if base.endswith("-y") else "s0",
                       "window_move's callers compute the place (0x00606fcd, 0x0060ddad, 0x0061a789, 0x00613c22) with no clamp")
        return ((-1, 0, 1, 100, 400)[edge] if edge is not None else rng.randrange(-1024, 2049)) & 0xffffffff
    if base == "window-parent-clip":
        obj = ctx["window-position-object"]
        if edge == 0:
            return obj + 0x1dc
        rect = lay.place(16, 0)
        st.write(rect, struct.pack("<4i", *(rng.choice(((0, 0, 1024, 768), (0, 0, 0, 0), (10, 20, 500, 400))))))
        return rect
    if base == "window-resource-defaults":
        from .state import Sparse
        font = lay.place(0x20, 0)
        st.write(font, bytes(0x20))
        result = Sparse(16)
        # Startup0x54d3e0 installs its24px title font atcad3d8; before
        # font setup the resource block is BSS zero.
        result[0:16] = struct.pack("<4I", 0, font if edge == 1 or edge is None and rng.randrange(2) else 0, 0, 0)
        return result
    if base == "window-focus-member":
        return value(rng, lay, st, "window-focus-ring", edge + 1 if edge is not None else rng.randrange(1, 5), places, guests, ctx)
    if base == "window-lifetime":
        return _lifetime(rng, lay, st, guests, edge, places, ctx)
    if base in ("window-hover-primary", "window-hover-secondary"):
        held = ctx["window-lifetime-hover"][base.endswith("secondary")]
        if held:
            from . import ranges
            ranges.reached(st, "g:engine_hovered_window2" if base.endswith("secondary") else "g:engine_hovered_window",
                           "the presses (0x00608a69..0x00608a7d, 0x00608bf8..0x00608c0c) keep the pressed window until the "
                           "release (0x00608b3a, 0x00608c6a); a press that closes its window (a button's) destroys it first")
        return held
    if base in ("window-input-primary", "window-input-secondary"):
        held = ctx["window-lifetime-input"][base.endswith("secondary")]
        if held:
            from . import ranges
            ranges.reached(st, "g:ui_defaults+0x6c" if base.endswith("secondary") else "g:ui_defaults+0x68",
                           "the pointer's capture: window_at_pointer (0x00609188, 0x006091a3), button_press 0x0060b40c, "
                           "scroll_bar_press 0x0060d88d, edit_field_press 0x0062590c and context_menu_open 0x0061a7a2 keep "
                           "the window until the release; a press that closes its window destroys it first")
        return held
    if base == "window-lifetime-reference":
        return rng.choice(ctx["window-lifetime-references"])
    if base == "window-tooltip-owner":
        owner = rng.choice(ctx["window-lifetime-references"])
        if owner:
            from . import ranges
            ranges.reached(st, "g:tooltip_owner",
                           "window_show_tip 0x00609c22 keeps the window whose tip is shown until tooltip_hide 0x00609d72; "
                           "closing or remaking the window while its tip shows reaches window_reset")
        return owner
    if base in ("window-control-list", "window-control-member"):
        obj = value(rng, lay, st, "window-focus-ring", edge, places, guests, ctx)
        parent = ctx["window-control-parent"]
        if base == "window-control-list":
            st.write(parent + 0x134, struct.pack("<I", places["control_list_vtable"]))
            return parent + 0x134
        if ctx["window-control-members"] and rng.randrange(2):
            return rng.choice(ctx["window-control-members"])
        # Disabled input skips registration in0x604590; reset can still
        # search for such a window among its parent's other controls.
        obj = lay.place(0x274, 0)
        st.write(obj, bytes(0x274))
        st.write(obj + 0x130, struct.pack("<I", parent))
        st.write(obj + 0x9c, struct.pack("<I", 0x300000))
        return obj
    if base in ("window-pixel", "window-extent"):
        values = (0, 1, -1, 768, 1024, 1280, -1024, 2048) if base == "window-pixel" else (0, 1, 2, 10, 20, 1024)
        v = values[edge] if edge is not None else rng.randrange(-1024 if base == "window-pixel" else 0, 2049)
        at = lay.place(4, 0)
        st.write(at, struct.pack("<I", v & 0xffffffff))
        return at
    if base == "window-rectangle":
        from . import engine_controls
        return engine_controls.value(rng, lay, st, "engine-rect", edge, places, guests, ctx)
    if base in ("window-region-x", "window-region-y"):
        from . import ranges
        # The point is the first two arguments, or the next two after the
        # pressed buttons' flag of the presses (window_route_*_down).
        first = 1 if ctx["function"] in POINT_AFTER_BUTTONS else 0
        ranges.reached(st, f"s{first + base.endswith('-y')}",
                       "window_at_pointer609110 keeps captured input routed to the window outside its bounds;604ba0/604c70 translate signed screen coordinates without clamping")
        return ctx["engine-region-query"][base.endswith("-y")] & 0xffffffff
    if base in ("window-scroll-position", "window-scroll-h-position"):
        from . import ranges
        low, high = ctx["window-scroll-v-bounds" if base == "window-scroll-position" else "window-scroll-h-bounds"]
        values = (-1 if base == "window-scroll-position" else 0, 0, high // 2,
                  high, max(0, high - 1), 1 if high else 0)
        position = values[edge] if edge is not None else rng.choice(values)
        if position >= 0:
            ranges.reached(st, "s0", "listbox_select615fa0 and listbox_wheel618f10 compute a top item from runtime list/file counts; they do not impose the recorded86-item bound")
        return position & 0xffffffff
    if base == "window-scroll-limit":
        from . import ranges
        maximum = (-1, 0, 1, 4, 127)[edge] if edge is not None else rng.randrange(-1, 128)
        ranges.reached(st, "s1", "listbox_initialize616720/refresh618af0 pass itemcount-1 (or itemcount/rows-1); file/list enumeration is not bounded by the recorded123 items")
        return maximum & 0xffffffff
    if base == "window-scroll-page":
        from . import ranges
        page = (1, 4, 10)[edge] if edge is not None else rng.choice((1, 4, 10))
        if page == 1:
            ranges.reached(st, "s0", "listbox_initialize616720/refresh618af0 pass visibleRows-1; visibleRows comes from widget geometry/font height, and two visible rows are permitted")
        return page
    if base == "window-show-target":
        return _window(rng, lay, st, guests, edge, ctx)
    if base == "engine-jgl-name":
        # Startup0x56c... passes this literal through0x620310 to the loader.
        name = lay.place(8, 0)
        st.write(name, b"jgl.dll\0")
        return name
    if base in ("engine-jgl-loader", "engine-jgl-release"):
        from .ui import vtable_of
        from .harness import DATA
        obj = lay.place(4, 0)
        st.write(obj, struct.pack("<I", vtable_of(lay, st, {0xc: "thiscall0"}, guests)))
        if base == "engine-jgl-release":
            released = obj if edge == 1 or edge is None and rng.randrange(2) else 0
            ctx["engine-jgl-module"] = 0x10000 if released or rng.randrange(2) else 0
            return released
        which = edge if edge is not None else rng.randrange(4)
        # Slots0x178/17c are the last two reserved tester dwords, after
        # BATTLE_PREFS_MARK0x174 and before Layout's allocation region0x180.
        st.write(DATA + 0x178, struct.pack("<I", 0 if which == 1 else guests["engine_jgl_factory"]))
        st.write(DATA + 0x17c, struct.pack("<I", 0 if which == 2 else obj))
        return 0
    if base == "engine-jgl-module":
        return ctx["engine-jgl-module"]
    if base == "window-scroll-width":
        from . import ranges
        # The width the worlds' windows share; one whose windows are made
        # after the globals (engine_window_parts) takes it from here.
        value_width = ctx.setdefault("window-scroll-width", rng.choice((10, 20)))
        if value_width == 10:
            ranges.reached(st, "g:scroll_bar_width", "ui_styles_init54d3e0 copies the loaded scrollbar Sprite's width fromb3ef20/b3eef4; PCX input dimensions are not bounded by the recorded20 pixels")
        return value_width
    if base == "window-captured":
        return ctx.get("window-captured", 0)
    if base == "engine-jgl":
        if edge == 0 or edge is None and rng.randrange(2):
            return 0
        from .ui import vtable_of
        obj = lay.place(4, 0)
        st.write(obj, struct.pack("<I", vtable_of(lay, st, {8: "thiscall0", 0x20: "jgl_hwnd", 0x150: "engine_pump"}, guests)))
        return obj
    if base == "window-focus-ring":
        from .ui import vtable_of
        count = edge if edge is not None else rng.randrange(5)
        parent = lay.place(0x274, 0)
        st.write(parent, bytes(0x274))
        st.write(parent + 0xa0, struct.pack("<I", 5))
        controls = [lay.place(0x274, 0) for _ in range(max(1, count))]
        nodes = [lay.place(0x1c, 0) for _ in range(count)]
        vt = vtable_of(lay, st, {0xf0: "thiscall1"}, guests)
        for obj in controls:
            data = bytearray(0x274)
            struct.pack_into("<I", data, 0, vt)
            struct.pack_into("<I", data, 0x130, parent)
            struct.pack_into("<I", data, 0x9c, 0x100000)
            struct.pack_into("<I", data, 0xa0, rng.choice((4, 5)))
            st.write(obj, data)
        index = rng.randrange(count) if count else 0
        for i, node in enumerate(nodes):
            allocation = lay.place(4, 0)
            st.write(allocation, bytes(4))
            st.write(node, struct.pack("<7I", 0, controls[i], allocation, nodes[(i + 1) % count], nodes[(i - 1) % count], 0, 0))
        st.write(parent + 0x138, struct.pack("<4I", nodes[0] if count else 0, nodes[index] if count else 0, count, index))
        ctx["window-control-parent"] = parent
        ctx["window-control-members"] = controls[:count]
        return controls[index]
    if base == "engine-form-frame":
        obj = value(rng, lay, st, "engine-form", None, places, guests, ctx)
        title = bool(edge == 1) if edge is not None else bool(rng.randrange(2))
        st.write(obj + 0x9c, struct.pack("<I", 0x10 if title else 0))
        corners = (0, 2, 1, 3) if title else (8, 9, 1, 3)
        missing = corners[edge - 2] if edge is not None and edge >= 2 else rng.choice((-1,) + corners) if edge is None else -1
        for index in (0, 1, 2, 3, 8, 9):
            if index == missing:
                continue
            sprite = lay.place(0x2c, 0)
            data = bytearray(0x2c)
            struct.pack_into("<ii", data, 0x18, rng.randrange(1, 257), rng.randrange(1, 257))
            st.write(sprite, data)
            st.write(obj + 0x52c + index * 4, struct.pack("<I", sprite))
        return obj
    if base in ("engine-form", "engine-form-surface"):
        from .ui import vtable_of
        obj = lay.place(0x574, 0)
        data = bytearray(0x574)
        struct.pack_into("<I", data, 0, places["form_vtable"])
        struct.pack_into("<I", data, 0x274, places["form_surface_vtable"])
        if edge in (1, 3) or edge is None and rng.randrange(2):
            background = lay.place(0x2b8, 0)
            st.write(background, bytes(0x2b8))
            st.write(background, struct.pack("<I", vtable_of(lay, st, {0x0c: "thiscall1"}, guests)))
            struct.pack_into("<I", data, 0x568, background)
        st.write(obj, data)
        return obj + (0x274 if base == "engine-form-surface" else 0)
    if base == "window-capture":
        obj = _window(rng, lay, st, guests, edge, ctx)
        ctx["window-captured"] = rng.choice((0, obj))
        return obj
    if base == "window-capture-rect":
        if edge == 0 or edge is None and rng.randrange(2):
            return 0
        from . import engine_controls
        return engine_controls.value(rng, lay, st, "engine-rect", None, places, guests, ctx)
    if base == "window-title":
        from .ui import vtable_of
        obj = _window(rng, lay, st, guests, edge, ctx)
        vt = vtable_of(lay, st, {0x138: "thiscall1", 0x140: "thiscall2"}, guests)
        st.write(obj, struct.pack("<I", vt))
        if rng.randrange(2):
            previous = lay.place(8, 0)
            st.write(previous, b"Old\0" + bytes(4))
            st.write(obj + 0x14c, struct.pack("<I", previous))
        ctx["allocations-hold"] = False
        return obj
    if base == "window-pointer-input":
        return _pointer_input(rng, lay, st, guests, edge, places, ctx)
    if base == "window-raw-key-input":
        return _key_input(rng, lay, st, guests, edge, ctx, True)
    if base == "window-key-input":
        return _key_input(rng, lay, st, guests, edge, ctx)
    if base == "window-with-scrollbars":
        from . import engine_controls
        bars = [engine_controls.value(rng, lay, st, "engine-scrollbar", edge, places, guests, ctx)
                for _ in range(2)]
        for axis, bar in zip(("v", "h"), bars):
            ctx[f"window-scroll-{axis}-bounds"] = struct.unpack("<2i", st.read_written(bar + 0x580, 8))
        obj = lay.place(0x274, 0)
        st.write(obj, bytes(0x274))
        st.write(obj + 0x26c, struct.pack("<II", *(bar if rng.randrange(2) else 0 for bar in bars)))
        return obj
    if base in ("window-array", "window-array-full", "window-array-shrink"):
        return _array(rng, lay, st, guests, edge, ctx, base.endswith("-shrink"), base.endswith("-full"))
    if base == "window-new-child":
        return ctx["window-array-targets"][-1]
    if base == "window-array-target":
        return rng.choice(ctx["window-array-targets"])
    if base == "window-tree":
        return _window(rng, lay, st, guests, edge, ctx)
    if base == "window-tree-target":
        return rng.choice([0] + ctx["window-tree-targets"])
    a = lay.place(0x30, 0)
    # 0x006238b0 configures a text caret before 0x00625890 starts it;
    # the other starts are called by the configuring wrappers. Reset and
    # newly constructed timers occur in stop/destruction, but not start.
    kind = 1 if base in ("engine-timer-caret", "engine-timer-plain") else 2 if base in (
        "engine-timer-method", "timer-start-window") else rng.randrange(1, 3)
    intervals = (66, 500, 1000, 4000, 30000, 59999, 500, 66) if kind == 1 else (
        50, 250, 500, 1000, 50, 250, 500, 1000)
    interval = intervals[edge] if edge is not None else rng.choice(intervals)
    if base == "engine-timer-caret":
        interval = 500
    elif base == "engine-timer-plain" and interval == 500:
        interval = 66
    elif base == "timer-start-periodic" and kind == 2:
        interval = 50
    if base in ("engine-timer", "engine-timer-caret", "engine-timer-plain", "engine-timer-method") and rng.randrange(4) == 0:
        kind = 0
        interval = 0
    running = rng.randrange(2) if kind else 0
    flags = (rng.choice((1, 3)) if running and interval != 50 else rng.choice((0, 1, 3))) if kind == 2 else 0
    if base == "timer-start-window" or base == "timer-start-periodic" and (kind == 2 or interval != 500):
        running = 0
    if base in ("timer-start-periodic", "timer-start-window"):
        flags = 0
    callback = guests["cdecl1"] if kind == 1 else 0
    method = guests["cdecl2"] if kind == 2 else 0
    receiver = lay.place(4, 0)
    st.write(receiver, bytes(4))
    user = receiver if kind == 1 else rng.choice((1, 2)) if interval == 50 else rng.randrange(3) if kind == 2 else 0
    if base == "timer-start-window" and interval == 50:
        user = 1
    if kind == 2 and (interval == 250 or interval == 500 and rng.randrange(2)):
        user, receiver = receiver, 37
    fields = [places["timer_vtable"], 0, flags, a if running else 0,
              callback, method, receiver if method else 0, user,
              interval, rng.randrange(2) if running else 0, 5, 0]
    st.write(a, struct.pack("<12I", *fields))
    if base in ("engine-timer-caret", "engine-timer-plain", "engine-timer-method"):
        ctx["timer-configuring-object"] = a
    return a


def imports():
    from .gen_overrides import Guest
    from . import answers
    # The host's US virtual-key contract (user32.cpp). Engine raw-key
    # dispatch only asks MAPVK_VK_TO_CHAR, type 2, with modifier bits masked.
    body = ["cmp dword ptr [esp+8], 2", "jne 9f", "mov eax, dword ptr [esp+4]",
            "cmp eax, 65", "jb 1f", "cmp eax, 90", "jbe 8f", "1:",
            "cmp eax, 48", "jb 2f", "cmp eax, 57", "jbe 8f", "2:"]
    mapping = {0x20: 32, 0xba: 59, 0xbb: 61, 0xbc: 44, 0xbd: 45, 0xbe: 46,
               0xbf: 47, 0xc0: 96, 0xdb: 91, 0xdc: 92, 0xdd: 93, 0xde: 39,
               0x08: 8, 0x09: 9, 0x0d: 13, 0x1b: 27}
    for code, character in mapping.items():
        body += [f"cmp eax, {code}", "jne 3f", f"mov eax, {character}", "jmp 8f", "3:"]
    body += ["9:", "xor eax, eax", "8:", "ret 8"]
    return {"MapVirtualKeyA": Guest(2, tuple(body),
                                    returns=answers.span(0, 127, why="the platform's US key-to-character mapping"))}


def callbacks():
    from .gen_overrides import Guest, RESULT
    from .harness import DATA
    from . import answers
    handled = answers.one_of(0, 1, why="window and control input methods return whether they handled the event; base vtable0x6713c8 returns zero, main_screen_key_down0x4e05f0 returns0/1")
    out = {"engine_jgl_factory": Guest(0, (f"mov eax, dword ptr [{DATA + 0x17c:#x}]", "ret"),
                                         returns=answers.pointer("jgl's singleton object or initialization failure", null=True))}
    out["window_detach_bar"] = Guest(1, ("mov eax, dword ptr [esp+4]", "ret 4"), this=True,
                                     returns=answers.pointer("base vtable slot0x1c points to0x4115f0, which returns its argument", null=True))
    for name, n in (("window_key_one", 1), ("window_key_two", 2), ("window_region_handled", 3)):
        out[name] = Guest(n, RESULT + ("and eax, 1", f"ret {n*4}"), this=True, returns=handled)
    for name, n in (("window_hook_one", 1), ("window_hook_two", 2)):
        out[name] = Guest(n, RESULT + ("and eax, 1", "ret"), returns=handled)
    return out


def loader_imports():
    from .gen_overrides import Guest, RESULT
    from .harness import DATA
    from . import answers
    return {"engine_load_jgl": {
        "LoadLibraryA": Guest(1, RESULT + ("and eax, 1", "shl eax, 16", "ret 4"),
                              returns=answers.one_of(0, 0x10000, why="module loading fails or returns an opaque module handle")),
        "GetProcAddress": Guest(2, (f"mov eax, dword ptr [{DATA + 0x178:#x}]", "ret 8"),
                                returns=answers.span(0, 0x3fffffff, why="the marker is zero or the registered factory callback code address at CODE_BASE; assigned only by engine-jgl-loader"))}}
