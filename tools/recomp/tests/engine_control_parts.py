"""States of the engine's first controls (0x0060a0f0..0x00616000) for the
overrides suite: region maps with tooltips and their hover timer.

A region map's tooltips are the copies region_map_add makes; its owner is
the window that the pointer hover (0x00608a30's dispatch) passes, and its
timer is the embedded engine timer, stopped or running its hover.
"""

from __future__ import annotations

import struct

from . import drawing, engine_controls, engine_list_controls, engine_windows
from .state import Sparse

KINDS = {"engine-regions-tip": 6, "engine-regions-tip-shown": 6, "engine-regions-hover": 6, "engine-region-index": 3,
         "engine-region-owner": 4, "control-list-part-full": 6, "control-list-live-defaults": 3,
         "control-list-text": 4, "control-list-rect": 3, "engine-control": 8, "engine-control-input": 8, "engine-control-styled": 4, "engine-control-part": 2, "engine-control-pointer": 6,
         "engine-control-ui-pointer": 4, "engine-control-ui-pressed": 3, "engine-control-ui-hook": 2,
         "engine-control-ui-input": 3, "engine-control-state": 3, "engine-control-event": 3,
         "control-scroll-bar": 8, "control-scroll-parent": 2, "control-scroll-key": 6, "control-scroll-step": 3,
         "control-scroll-point": 6, "control-scroll-length": 4, "control-scroll-thickness": 2, "control-scroll-style": 4,
         "control-scroll-id": 3, "control-scroll-rect": 1,
         "control-popup": 4, "control-popup-label": 2, "control-script-path": 4, "control-heap-text": 4}
ORDER = list(KINDS)
_TIP_GUESTS = engine_windows.GUESTS["window-tree"] + engine_windows.GUESTS["engine-timer"]
GUESTS = {"engine-regions-tip": _TIP_GUESTS, "engine-regions-tip-shown": _TIP_GUESTS, "engine-regions-hover": _TIP_GUESTS,
          "engine-region-owner": engine_windows.GUESTS["window-tree"],
          "control-list-part-full": engine_list_controls.GUESTS["control-list-part"],
          "control-list-live-defaults": drawing.GUESTS["drawing-font"]}
_CONTROL_GUESTS = engine_windows.GUESTS["engine-form"] + engine_windows.GUESTS["engine-timer"] + (
    ("thiscall2", None), ("cdecl1", None), ("control_surface_rect", None), ("control_parent_pressed", None))
GUESTS["engine-control-styled"] = _CONTROL_GUESTS + drawing.GUESTS["drawing-surface"]
GUESTS["engine-control"] = GUESTS["engine-control-input"] = GUESTS["engine-control-part"] = _CONTROL_GUESTS
GUESTS["engine-control-ui-hook"] = (("cdecl0", None),)
GUESTS["control-scroll-bar"] = _CONTROL_GUESTS + (("thiscall4", None), ("control_surface_width", None),
                                                  ("control_surface_height", None), ("control_surface_area", None))
GUESTS["control-popup"] = (("thiscall0", None), ("thiscall1", None))
GUESTS["control-scroll-parent"] = engine_windows.GUESTS["window-tree"]

# The startup's (0x0054cc30) colours of the defaults: of the two outcomes of
# its theme test.
_LIST_B0 = (0x8000DC71, 0x80006E31)


def _timer(rng, lay, st, edge, places, guests, ctx, kind="engine-timer") -> bytes:
    """An engine timer's 0x30 bytes, as engine_windows makes one."""
    at = engine_windows.value(rng, lay, st, kind, edge, places, guests, ctx)
    return st.read_written(at, 0x30)


def callbacks():
    from .gen_overrides import Guest, RESULT
    from . import answers
    # A jgl surface's rectangle (its slot 0xd0), which the tester's surface
    # holds at +4: copied to the address given.
    return {"control_surface_rect": Guest(1, ("push esi", "push edi", "lea esi, [ecx+4]", "mov edi, dword ptr [esp+12]",
                                              "mov ecx, 4", "cld", "rep movsd", "pop edi", "pop esi", "ret 4"), this=True),
            # Its width, height and rectangle's address (slots 0xd8, 0xdc, 0xd4).
            "control_surface_width": Guest(0, ("mov eax, dword ptr [ecx+12]", "sub eax, dword ptr [ecx+4]", "ret"),
                                           this=True, returns=answers.span(0, 1024, why="a window's width on the screen")),
            "control_surface_height": Guest(0, ("mov eax, dword ptr [ecx+16]", "sub eax, dword ptr [ecx+8]", "ret"),
                                            this=True, returns=answers.span(0, 768, why="a window's height on the screen")),
            "control_surface_area": Guest(0, ("lea eax, [ecx+4]", "ret"), this=True,
                                          returns=answers.pointer("the jgl surface's rectangle")),
            # A parent's press again (its slot 0xc8): the button tests only
            # zero against non-zero (0x0060b4e8); the base window's
            # (0x00402000) returns 0.
            "control_parent_pressed": Guest(1, RESULT + ("and eax, 1", "ret 4"), this=True,
                                            returns=answers.boolean(why="the button tests it only for zero"))}


def _scroll_bar(rng, lay, st, edge, places, guests, ctx) -> int:
    """A scroll bar (0x13c0 bytes) as scroll_bar_create leaves it and its
    input changes it: across or up and down, with its arrows or without,
    bounds as its owners set them (a list's rows, the preferences' 0 to
    127), the thumb where its last draw put it."""
    from .ui import vtable_of
    ctx.setdefault("window-scroll-width", rng.choice((10, 20)))
    obj = lay.place(0x13c0, 0)
    data = bytearray(0x13c0)
    struct.pack_into("<I", data, 0, vtable_of(lay, st, {0x4: "thiscall1", 0x8: "thiscall0", 0x10: "thiscall0",
                                                         0x6c: "thiscall2", 0x124: "thiscall0"}, guests))
    struct.pack_into("<I", data, 0x274, places["scroll_bar_part_vtable"])
    across = (edge % 2 == 0) if edge is not None else rng.randrange(2) == 0
    # A track longer than its arrows and thumb: the drag divides by what is
    # left (0x0060d4bf).
    thickness = rng.choice((10, 16, 20))
    length = rng.choice((120, 300, 480))
    w, h = (length, thickness) if across else (thickness, length)
    x, y = rng.randrange(0, 600), rng.randrange(0, 400)
    surface = lay.place(0x14, 0)
    st.write(surface, struct.pack("<I4i", vtable_of(lay, st, {0xd4: "control_surface_area", 0xd8: "control_surface_width",
                                                              0xdc: "control_surface_height"}, guests),
                                  x, y, x + w, y + h))
    struct.pack_into("<I", data, 0x278, surface)
    parent = lay.place(0x274, 0)
    pdata = bytearray(0x274)
    struct.pack_into("<I", pdata, 0, vtable_of(lay, st, {0xe4: "thiscall2", 0xe8: "thiscall2"}, guests))
    for k in (28, 29):
        if rng.random() < 0.6:
            hook = lay.place(4, 0)
            st.write(hook, struct.pack("<I", vtable_of(lay, st, {0x1c: "thiscall0"}, guests)))
            struct.pack_into("<I", pdata, 0x14 + 4 * k, hook)
    st.write(parent, pdata)
    struct.pack_into("<I", data, 0x130, parent)
    bare = edge in (6, 7) if edge is not None else rng.random() < 0.2
    border = rng.choice((-1, -1, 1))
    low, high = rng.choice(((0, 127), (0, 0), (0, 1), (0, 4), (0, 40), (-1, 0)))
    reversed_ = rng.random() < 0.2
    position = rng.randint(low, high)
    bs = thickness
    t = bs - 2 if border != -1 else bs
    along = rng.randrange(0, max(1, length - t))
    thumb = (along, 0, along + t, t) if across else (0, along, t, along + t)
    track_delay, rate = rng.choice((50, 100)), rng.choice((8, 20))
    # The repeat's start (timeGetTime's when it began) or none, and the
    # times the next reads give: around the delays the repeats compare with.
    since = rng.choice((0, rng.getrandbits(31)))
    if since:
        steps = (0, 1, track_delay - 1, track_delay, 2 * track_delay - 1, 2 * track_delay, 2 * rate, 1000 // rate, 5000)
        ctx["first-results"] = [(since + rng.choice(steps)) & 0xffffffff for _ in range(3)]
    struct.pack_into("<IiiiiiiIIiiiii", data, 0x574, 2 if bare else 0, rng.choice((0, 3, 7)), border, low, high,
                     int(reversed_), position, track_delay, rate,
                     since, rng.choice((-1, -1, rng.randrange(0, length), -5, length + 5)),
                     rng.choice((1, 4, 10)), rng.choice((-1, 0, 1)), rng.choice((250, 500)))
    struct.pack_into("<4i", data, 0x5ac, *thumb)
    struct.pack_into("<ii4I", data, 0x5bc, rng.choice((250, 500)), bs, rng.getrandbits(8), rng.choice((0, 1, 2)),
                     rng.getrandbits(32), rng.getrandbits(32))
    data[0x5d4] = rng.randrange(2)
    for at in (0x610, 0xce4):
        struct.pack_into("<I", data, at, vtable_of(lay, st, {0x4: "thiscall1", 0x8: "thiscall0", 0xc: "thiscall4",
                                                              0x124: "thiscall0", 0x170: "thiscall0"}, guests))
    struct.pack_into("<II", data, 0x13b8, rng.choice((0, guests["cdecl2"])), rng.choice((0, guests["cdecl2"])))
    st.write(obj, data)
    _pointer_state(rng, st, edge, places, obj)
    ctx["control-scroll-bar"] = (obj, x, y, w, h, thumb, across)
    return obj


def _control(rng, lay, st, edge, places, guests, ctx, needs_parent: bool) -> int:
    """A control (a button, 0x6d4 bytes) in a parent window, as button_create
    leaves it and its input changes it."""
    from .ui import vtable_of
    # The windows' scroll bars' width, which window_to_screen reads.
    ctx.setdefault("window-scroll-width", rng.choice((10, 20)))
    obj = lay.place(0x6d4, 0)
    data = bytearray(0x6d4)
    struct.pack_into("<I", data, 0, vtable_of(lay, st, {0x4: "thiscall1", 0x8: "thiscall0", 0x10: "thiscall0",
                                                         0x6c: "thiscall2", 0x78: "thiscall2", 0x124: "thiscall0"},
                                              guests))
    struct.pack_into("<I", data, 0x274, places["control_part_vtable"])
    # Its jgl surface, whose rectangle is its area on the screen.
    surface = lay.place(0x14, 0)
    x, y = rng.randrange(0, 900), rng.randrange(0, 700)
    w, h = rng.choice((20, 80, 148)), rng.choice((6, 20, 95))
    st.write(surface, struct.pack("<I4i", vtable_of(lay, st, {0xd0: "control_surface_rect"}, guests), x, y, x + w,
                                  y + h))
    struct.pack_into("<I", data, 0x278, surface)
    struct.pack_into("<4i", data, 0x1ac, x, y, x + w, y + h)
    parent = 0
    if needs_parent or edge != 0 and rng.random() < 0.9:
        parent = lay.place(0x274, 0)
        pdata = bytearray(0x274)
        struct.pack_into("<I", pdata, 0, vtable_of(lay, st, {0xc4: "thiscall2", 0xc8: "control_parent_pressed", 0xcc: "thiscall1",
                                                              0xd0: "thiscall1", 0xd4: "thiscall1",
                                                              0xd8: "thiscall2"}, guests))
        for k in (14, 24, 25, 26, 27):
            if rng.random() < 0.6:
                hook = lay.place(4, 0)
                st.write(hook, struct.pack("<I", vtable_of(lay, st, {0x1c: "thiscall0"}, guests)))
                struct.pack_into("<I", pdata, 0x14 + 4 * k, hook)
        st.write(parent, pdata)
    struct.pack_into("<I", data, 0x130, parent)
    timers = [_timer(rng, lay, st, None, places, guests, ctx, "timer-start-window") for _ in range(2)]
    data[0x57c:0x5ac] = timers[0]
    data[0x5b4:0x5e4] = timers[1]
    delay = rng.choice((-1, -1, 250, 500))
    struct.pack_into("<ii", data, 0x5ac, delay, rng.choice((-1, 0, 50, 100)) if delay != -1 else -1)
    hovered = (0, 1)[edge % 2] if edge is not None else rng.randrange(2)
    struct.pack_into("<ii", data, 0x5e4, hovered, rng.choice((-2, -1, 0, 1, 7, 60)))

    def text(chance, words):
        if rng.random() >= chance:
            return 0
        at = lay.place(len(words) + 1, 0)
        st.write(at, words + b"\0")
        return at
    struct.pack_into("<II", data, 0x5f4, text(0.7, b"Button"), text(0.6 if edge != 2 else 1, b"Tooltip"))
    from .ui import button_settings
    data[0x5fc:0x614] = button_settings(rng)
    pressed = (edge // 2) % 2 if edge is not None else rng.randrange(2)
    struct.pack_into("<iIIIIII", data, 0x614, pressed, rng.choice((0, 0, 100)), rng.getrandbits(32),
                     rng.choice((0, 0, 0, lay.place(4, 0))), rng.choice((0, 0, 0, 1)),
                     rng.choice((0, guests["cdecl1"])), rng.choice((0, guests["cdecl1"])))
    struct.pack_into("<iI", data, 0x630, rng.choice((0, 1000)), text(0.8, b"MouseOverLeft"))
    struct.pack_into("<i", data, 0x578, rng.randrange(2))
    st.write(obj, data)
    ctx["engine-control"] = obj
    _pointer_state(rng, st, edge, places, obj)
    return obj


def _pointer_state(rng, st, edge, places, own: int):
    """The windows' state of the pointer (ui_defaults): the window under it
    and its second, the window that holds the input and its second: the
    control, another or none."""
    other = 4
    def pick(choices, k):
        return choices[(edge + k) % len(choices)] if edge is not None else rng.choice(choices)
    words = (pick((own, 0, own, other), 0), pick((own, 0, other), 1), pick((own, 0, 0, other), 2),
             pick((own, 0, other), 3))
    for at, v in zip((0x78, 0x7c, 0x68, 0x6c), words):
        st.write(places["ui_defaults"] + at, struct.pack("<I", v))


def _popup(rng, lay, st, edge, places, guests) -> int:
    """A popup (0x2134 bytes) as its constructor and setters leave it: its
    choices' vbtables (their list part at +0x1bec), the check box's form's
    vtable, its owner or none, its flags, its texts or none, its empty list
    of lines at +0x13e8."""
    from .ui import vtable_of
    obj = lay.place(0x2134, 0)
    data = bytearray(0x2134)
    struct.pack_into("<I", data, 0x590, rng.choice((0, 0, lay.place(4, 0))))
    struct.pack_into("<I", data, 0x146c, places["popup_choices_vbtable"])
    struct.pack_into("<I", data, 0x14ec, places["popup_check_vbtable"])
    struct.pack_into("<I", data, 0x1674, vtable_of(lay, st, {0x124: "thiscall0"}, guests))
    struct.pack_into("<I", data, 0x1f80, rng.choice((0, 0x400, 0x1, 0x401, 0x4000, 0x2000000)))
    struct.pack_into("<I", data, 0x1cdc, rng.choice((0, 1, 0xffffffff)))
    struct.pack_into("<II", data, 0x13e8, vtable_of(lay, st, {0x0: "thiscall1", 0x4: "thiscall1"}, guests),
                     places["name_list_vbtable"])
    struct.pack_into("<i", data, 0x1384, rng.randrange(3))

    def text(words):
        return _place(lay, st, words + b"\0") if rng.random() < 0.6 else 0
    struct.pack_into("<I", data, 0x5c8, text(b"Title"))
    struct.pack_into("<4I", data, 0x2120, text(b"OK"), text(b"Cancel"), text(b"No"), text(b"Yes"))
    st.write(obj, data)
    return obj


def _place(lay, st, data) -> int:
    at = lay.place(len(data), 0)
    st.write(at, data)
    return at


def value(rng, lay, st, base, edge, places, guests, ctx):
    if base in ("engine-regions-tip", "engine-regions-tip-shown", "engine-regions-hover"):
        # The table's entries with tooltips (or some without), the hover
        # noted or none, an owner or none yet, and its font or the default.
        # The timer shows the tooltip of an entry the hover found: the
        # table has one then.
        shown = base == "engine-regions-tip-shown"
        while True:
            address = engine_controls.value(rng, lay, st, "engine-regions",
                                            None if edge is None else (1, 2, 6, 7, 3, 1 if shown else 0)[edge],
                                            places, guests, ctx)
            count = struct.unpack("<i", st.read_written(address + 0x58, 4))[0]
            if count or not shown:
                break
        entries = struct.unpack("<I", st.read_written(address + 0x50, 4))[0]
        tips = []
        for i in range(count):
            text = rng.choice((b"Tooltip\0", b"\0", b"A longer tooltip of a link\0"))
            tip = lay.place(len(text), 0) if edge == 1 or rng.random() < 0.8 else 0
            if tip:
                st.write(tip, text)
            st.write(entries + 0x20 * i + 0x1c, struct.pack("<I", tip))
            tips.append(tip)
        owner = engine_windows.value(rng, lay, st, "window-tree", None, places, guests, ctx) \
            if edge != 5 and (edge is not None or rng.random() < 0.9) else 0
        font = lay.place(0x40, 0) if rng.random() < 0.5 else 0
        if font:
            st.write(font, rng.randbytes(0x40))
        hover = (-1, -1) if edge in (0, 3) or edge is None and rng.random() < 0.4 else \
            struct.unpack("<ii", st.read_written(entries + 0x14, 8))[::-1] if count else (-1, -1)
        st.write(address + 4, struct.pack("<iiIIIiI", hover[0], hover[1], owner, font, rng.getrandbits(32),
                                          rng.choice((-1, 0, 0x00ffffff)), rng.choice((0, 0x00c0c0c0))))
        kind = "timer-start-window" if base == "engine-regions-hover" else "engine-timer"
        st.write(address + 0x20, _timer(rng, lay, st, None, places, guests, ctx, kind))
        ctx["engine-regions-count"] = count
        return address
    if base == "engine-region-index":
        # The hover's timer passes the index hover found.
        count = ctx["engine-regions-count"]
        if not count:
            return 0
        return (0, count - 1, count // 2)[edge] if edge is not None else rng.randrange(count)
    if base == "control-list-part-full":
        # A list part as a box or a popup's choices leave it: its rows,
        # their arena (its own of allocation_bytes, an owner's, or the
        # heap's), its bounds set or not.
        address = engine_list_controls.value(rng, lay, st, "control-list-part", None if edge is None else edge % 4, places, guests, ctx)
        arena_at = engine_list_controls.value(rng, lay, st, "control-arena", None if edge is None else edge % 4,
                                              places, guests, ctx)
        arena = st.read_written(arena_at, 0x18)
        size = struct.unpack("<i", arena[0x10:0x14])[0]
        mode = edge % 3 if edge is not None else rng.randrange(3)
        external = engine_list_controls.value(rng, lay, st, "control-arena", None, places, guests, ctx) \
            if mode == 2 else 0
        allocation = (size if size else rng.choice((0, -1))) if mode == 0 else 0 if mode == 1 else -1
        if allocation > 0 and (edge == 5 or edge is None and rng.random() < 0.1):
            # The heap without room for the rows' arena.
            ctx["allocation-limit"] = 0
        flags = rng.choice((0, 3, 4, 7))
        st.write(address + 4, arena + struct.pack("<IiI", external, allocation, flags))
        st.write(address + 0xc0 + 0x18, struct.pack("<I", external))
        return address
    if base == "control-list-live-defaults":
        # Before the startup's setters (zeros), and after them.
        data = Sparse(0x28)
        if edge == 0:
            data[0:0x28] = bytes(0x28)
            return data
        fonts = [drawing.value(rng, lay, st, "drawing-font-or-null" if k else "drawing-font", None, places, guests,
                               ctx) for k in range(3)]
        b0 = _LIST_B0[edge - 1] if edge is not None else rng.choice(_LIST_B0)
        data[0:0x28] = struct.pack("<iiI3I4I", 0, 0, 0, *fonts, b0, b0, 0, 0xffffffff)
        return data
    if base == "control-list-text":
        # popup_add_choice passes its callers' text, which the code does
        # not test for none.
        if edge == 3 or edge is None and rng.random() < 0.1:
            return 0
        text = (b"", b"Choice", b"A choice of a popup, longer")[edge] if edge is not None else \
            rng.choice((b"Yes", b"No", b"Choice text", b""))
        return _place(lay, st, text + b"\0")
    if base == "control-list-rect":
        # The callers pass their own arguments' rectangle (0x00423660,
        # 0x004256c0, 0x00628db0), not tested for none.
        if edge == 0 or edge is None and rng.random() < 0.1:
            return 0
        return engine_controls.value(rng, lay, st, "engine-rect", None, places, guests, ctx)
    if base == "control-popup":
        return _popup(rng, lay, st, edge, places, guests)
    if base == "control-heap-text":
        # A text its callers pass, which the setters test for none and copy
        # to the heap, which may have no room.
        if edge == 0 or edge is None and rng.random() < 0.1:
            return 0
        if edge == 1 or edge is None and rng.random() < 0.05:
            ctx["allocation-limit"] = 0
        text = (b"", b"", b"OK", b"A longer text of a popup")[edge] if edge is not None else \
            rng.choice((b"Yes", b"No", b"Cancel", b""))
        return _place(lay, st, text + b"\0")
    if base == "control-script-path":
        # Its callers' folders (0x0054d380, 0x0054d3e0): built from the
        # install's paths, not bounded; none, and as long as it allows.
        if edge == 0:
            return 0
        path = (b"", b"Text\\", b"x" * 0x4f, b"x" * 0x50)[edge] if edge is not None else \
            rng.choice((b"Conquests\\Text\\", b"Text\\", b"C:\\Civ3\\Conquests\\Text\\"))
        return _place(lay, st, path + b"\0")
    if base == "control-popup-label":
        # The default label, a copy of the heap (startup_init's), or none yet.
        data = Sparse(4)
        data[0:4] = struct.pack("<I", 0 if edge == 0 or edge is None and rng.random() < 0.3
                                else _place(lay, st, b"OK\0"))
        return data
    if base == "control-scroll-bar":
        return _scroll_bar(rng, lay, st, edge, places, guests, ctx)
    if base == "control-scroll-parent":
        return engine_windows.value(rng, lay, st, "window-tree", edge, places, guests, ctx)
    if base == "control-scroll-key":
        # The keys the list boxes pass on: the pages, End, Home and others.
        keys = (0x21, 0x22, 0x23, 0x24, 0x26, 0x0d)
        return keys[edge] if edge is not None else rng.choice(keys)
    if base == "control-scroll-step":
        # The arrows' ids, 1 and 2, and the repeat's other directions none.
        return (1, 2, 0)[edge] if edge is not None else rng.choice((1, 2))
    if base == "control-scroll-point":
        # A point in the bar's own coordinates: before, on and after the
        # thumb, and off the bar during a drag.
        _, _, _, w, h, thumb, across = ctx["control-scroll-bar"]
        near, far = (thumb[0], thumb[2]) if across else (thumb[1], thumb[3])
        points = (near - 1, near, (near + far) // 2, far, far + 1, -5)
        return (points[edge] if edge is not None else rng.choice(points)) & 0xffffffff
    if base == "control-scroll-length":
        return (60, 120, 300, 480)[edge] if edge is not None else rng.randrange(20, 600)
    if base == "control-scroll-thickness":
        return (10, 20)[edge] if edge is not None else rng.choice((10, 16, 20))
    if base == "control-scroll-style":
        return (0, 1, 2, 3)[edge] if edge is not None else rng.choice((0, 1, 2, 3))
    if base == "control-scroll-id":
        return (0, 1, 7)[edge] if edge is not None else rng.randrange(8)
    if base == "engine-control-part":
        return _control(rng, lay, st, edge, places, guests, ctx, False) + 0x274
    if base == "engine-control-styled":
        # Its surface a drawing surface, whose palette and styles the
        # setters change.
        obj = _control(rng, lay, st, edge, places, guests, ctx, False)
        surface = drawing.value(rng, lay, st, "drawing-surface", edge, places, guests, ctx)
        st.write(obj + 0x278, st.read_written(surface + 4, 0x2b8 - 4))
        return obj
    if base in ("engine-control", "engine-control-input"):
        return _control(rng, lay, st, edge, places, guests, ctx, base == "engine-control-input")
    if base == "engine-control-pointer":
        # A point over the control or off it, in its own coordinates.
        return (rng.choice((0, 5, 19, 20, -1, 300)) if edge is None else (0, 5, 19, 20, -1, 300)[edge]) & 0xffffffff
    if base == "engine-control-ui-pointer":
        # The window under the mouse: the control, another or none.
        own = ctx.get("engine-control") or ctx.get("control-scroll-bar", (0,))[0]
        return (own, 0, own, 4)[edge] if edge is not None else rng.choice((own, own, 0, 4))
    if base == "engine-control-ui-pressed":
        return edge if edge is not None else rng.randrange(3) % 2
    if base == "engine-control-ui-hook":
        return (0, guests["cdecl0"])[edge] if edge is not None else rng.choice((0, guests["cdecl0"]))
    if base == "engine-control-ui-input":
        own = ctx.get("engine-control") or ctx.get("control-scroll-bar", (0,))[0]
        return (own, 0, 4)[edge] if edge is not None else rng.choice((own, 0, 0, 4))
    if base == "engine-control-state":
        return (0, 1, 2)[edge] if edge is not None else rng.randrange(3)
    if base == "engine-control-event":
        return (0, 1, 2)[edge] if edge is not None else rng.randrange(3)
    if base == "engine-region-owner":
        return engine_windows.value(rng, lay, st, "window-tree", edge, places, guests, ctx)
    raise AssertionError(base)
