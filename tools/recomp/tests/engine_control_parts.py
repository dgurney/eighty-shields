"""States of the engine's first controls (0x0060a0f0..0x00616000) for the
overrides suite: region maps with tooltips and their hover timer.

A region map's tooltips are the copies region_map_add makes; its owner is
the window that the pointer hover (0x00608a30's dispatch) passes, and its
timer is the embedded engine timer, stopped or running its hover.
"""

from __future__ import annotations

import struct

from . import drawing, engine_controls, engine_fonts, engine_list_controls, engine_surface_text, engine_windows
from .state import Sparse

KINDS = {"engine-regions-tip": 6, "engine-regions-tip-shown": 6, "engine-regions-hover": 6, "engine-region-index": 3,
         "engine-region-owner": 4, "control-list-part-full": 6, "control-list-live-defaults": 3,
         "control-list-text": 4, "control-list-rect": 3, "engine-control": 8, "engine-control-input": 8, "engine-control-styled": 4, "engine-control-drawn": 8, "engine-control-part": 2, "engine-control-pointer": 6,
         "engine-control-ui-pointer": 4, "engine-control-ui-pressed": 2, "engine-control-ui-hook": 2,
         "engine-control-ui-input": 3, "engine-control-state": 3, "engine-control-event": 3,
         "control-scroll-bar": 8, "control-scroll-bar-drawn": 6, "control-scroll-parent": 2, "control-scroll-key": 6, "control-scroll-step": 3,
         "control-scroll-point": 6, "control-scroll-length": 4, "control-scroll-thickness": 2, "control-scroll-style": 4,
         "control-scroll-id": 3, "control-scroll-rect": 1,
         "control-popup": 4, "control-popup-or-null": 3, "control-popup-drawn": 4, "control-popup-label": 2, "control-script-path": 4, "control-heap-text": 4, "control-heap-text-set": 3,
         "control-grid": 6, "control-grid-form": 4, "control-grid-part": 4, "control-grid-surface": 2,
         "control-grid-names": 3, "control-grid-picture": 2, "control-grid-vpart": 4, "control-grid-parent": 3, "control-list-box-shell": 2,
         "control-list-box-form": 4, "control-list-box-complete": 1, "control-grid-index": 5, "control-grid-id": 3,
         "control-popup-full": 8, "control-popup-flags": 12,
         "control-popup-laid": 8, "control-popup-script": 8, "control-script-file": 1, "control-script-key": 13,
         "control-script-choice": 4, "control-script-text": 2, "control-script-flags": 10, "control-script-frame": 2}
ORDER = list(KINDS)
_TIP_GUESTS = engine_windows.GUESTS["window-tree"] + engine_windows.GUESTS["engine-timer"]
GUESTS = {"engine-regions-tip": _TIP_GUESTS, "engine-regions-tip-shown": _TIP_GUESTS, "engine-regions-hover": _TIP_GUESTS,
          "engine-region-owner": engine_windows.GUESTS["window-tree"],
          "control-list-part-full": engine_list_controls.GUESTS["control-list-part"],
          "control-list-live-defaults": drawing.GUESTS["drawing-font"]}
_CONTROL_GUESTS = engine_windows.GUESTS["engine-form"] + engine_windows.GUESTS["engine-timer"] + (
    ("thiscall2", None), ("cdecl1", None), ("control_surface_rect", None), ("control_parent_pressed", None))
GUESTS["engine-control-styled"] = _CONTROL_GUESTS + drawing.GUESTS["drawing-surface"]
GUESTS["engine-control-drawn"] = _CONTROL_GUESTS + drawing.GUESTS["drawing-surface"] + drawing.GUESTS["drawing-sprite"] + (
    ("control_parent_draws_text", None), ("control_rect_8x8", None), ("control_surface_state", None))
GUESTS["engine-control"] = GUESTS["engine-control-input"] = GUESTS["engine-control-part"] = _CONTROL_GUESTS
GUESTS["engine-control-ui-hook"] = (("cdecl0", None),)
GUESTS["control-scroll-bar-drawn"] = _CONTROL_GUESTS + drawing.GUESTS["drawing-surface"] + drawing.GUESTS["drawing-sprite"] + (
    ("thiscall4", None), ("control_surface_width", None), ("control_surface_height", None), ("control_surface_area", None))
GUESTS["control-scroll-bar"] = _CONTROL_GUESTS + (("thiscall4", None), ("control_surface_width", None),
                                                  ("control_surface_height", None), ("control_surface_area", None))
GUESTS["control-popup"] = GUESTS["control-popup-or-null"] = engine_list_controls.GUESTS["control-list-part"]
GUESTS["control-popup-drawn"] = engine_list_controls.GUESTS["control-list-part"] + drawing.GUESTS["drawing-surface"] + \
    drawing.GUESTS["drawing-sprite"] + (("control_rect_8x8", None),)
_GRID_GUESTS = engine_list_controls.GUESTS["control-list-part"] + drawing.GUESTS["drawing-surface"] + \
    drawing.GUESTS["drawing-sprite"] + engine_windows.GUESTS["window-tree"] + (("thiscall1", None),
                                                                              ("control_grid_draw_hook", None))
for _k in ("control-grid", "control-grid-form", "control-grid-part", "control-grid-surface", "control-grid-names",
           "control-grid-picture", "control-grid-vpart", "control-grid-parent"):
    GUESTS[_k] = _GRID_GUESTS
GUESTS["control-list-box-shell"] = GUESTS["control-list-box-form"] = (("thiscall0", None), ("thiscall1", None),
                                                                      ("thiscall2", None), ("cdecl1", None))
GUESTS["control-scroll-parent"] = engine_windows.GUESTS["window-tree"]
GUESTS["control-popup-full"] = engine_list_controls.GUESTS["control-list-part"] + (("window_detach_bar", None),)
GUESTS["control-popup-script"] = GUESTS["control-popup-full"] + (("popup_script_word", None),)
GUESTS["control-script-frame"] = engine_windows.GUESTS["window-tree"]
GUESTS["control-popup-laid"] = engine_list_controls.GUESTS["control-list-part"] + \
    engine_surface_text.GUESTS["drawing-text-surface"] + (("popup_own_background", None),)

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
            # A jgl surface's rectangle (its slot 0xd0) of 8 by 8 pixels, the
            # drawing worlds' surfaces' size.
            "control_rect_8x8": Guest(1, ("push eax", "mov eax, dword ptr [esp+8]", "mov dword ptr [eax], 0",
                                          "mov dword ptr [eax+4], 0", "mov dword ptr [eax+8], 8",
                                          "mov dword ptr [eax+12], 8", "pop eax", "ret 4"), this=True),
            # A jgl surface's state (its slot 0xc0), which the button passes to
            # form_clear: the tester's surfaces are in state 0.
            "control_surface_state": Guest(0, ("xor eax, eax", "ret"), this=True,
                                           returns=answers.one_of(0, why="the tester's surfaces are in state 0")),
            # A parent's draw of a button's text (its slot 0x14): non-zero if
            # it drew it; the button tests only for zero (0x0060a988).
            "control_parent_draws_text": Guest(3, RESULT + ("and eax, 1", "ret 12"), this=True,
                                               returns=answers.boolean(why="the button tests it only for zero")),
            # The grid's draw hook (picture, surface, id, x, y).
            "control_grid_draw_hook": Guest(5, RESULT + ("ret",)),
            "control_surface_area": Guest(0, ("lea eax, [ecx+4]", "ret"), this=True,
                                          returns=answers.pointer("the jgl surface's rectangle")),
            # A popup's word of its script that the reader does not know
            # (its slot 0x1ac): the game's popup form's eight (its
            # advisor's, 0x0049f8e0) are taken (non-zero al), others end
            # the section, as the base class's 0x00425eb0 (xor al, al).
            "popup_script_word": Guest(1, RESULT + ("and eax, 1", "ret 4"), this=True,
                                       returns=answers.boolean(why="the reader tests al for zero (0x00610fdb)")),
            # Every popup class's slot 0x1a0 (0x005f9930, xor eax, eax).
            "popup_own_background": Guest(0, ("xor eax, eax", "ret"), this=True,
                                          returns=answers.one_of(0, why="0x005f9930 returns 0")),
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
                     0, rng.choice((0, 0, 0, 1)),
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


def _popup(rng, lay, st, edge, places, guests, ctx, slots=None) -> int:
    """A popup (0x2134 bytes) as its constructor and setters leave it: its
    choices' vbtables (their list part at +0x1bec), the check box's form's
    vtable, its owner or none, its flags, its texts or none, its empty list
    of lines at +0x13e8."""
    from .ui import vtable_of
    obj = lay.place(0x2134, 0)
    data = bytearray(0x2134)
    struct.pack_into("<I", data, 0, vtable_of(lay, st, {0x8: "thiscall0", 0xd4: "thiscall1", 0x114: "thiscall0",
                                                         0x174: "thiscall0"} | (slots or {}), guests))
    owner = 0
    if rng.random() < 0.3:
        owner = lay.place(4, 0)
        st.write(owner, struct.pack("<I", vtable_of(lay, st, {0x114: "thiscall0"}, guests)))
    struct.pack_into("<I", data, 0x590, owner)
    # Its choices' kind (none, a check box, a list box or others) and the
    # word the choices' readiness reads for the others.
    struct.pack_into("<i", data, 0x166c, rng.choice((-1, 1, 2, 4, 8)))
    struct.pack_into("<I", data, 0x1468 + 0x128, rng.randrange(2))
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
    # The choices' list part (+0x1bec), with its rows.
    from .ui import LIST_BOX_BASE, list_box_bytes
    box = list_box_bytes(rng, lay, st, None if edge is None else edge % 4, places, guests)
    whole = Sparse(0x2134)
    whole[0:0x1bec] = data[0:0x1bec]
    whole[0x1ce8:0x2134] = data[0x1ce8:0x2134]
    for k in range(0xfc):
        if box.set[LIST_BOX_BASE + k]:
            whole[0x1bec + k] = box.data[LIST_BOX_BASE + k]
    st.write(obj, whole)
    # Its region table, of its text's links and dropdowns.
    regions = engine_controls.value(rng, lay, st, "engine-regions", edge, places, guests, ctx)
    st.write(obj + 0x1f1c, st.read_written(regions, 0x60))
    return obj


# The grid's place in the popup's choices (0x00619150, which makes it at
# +0xa0 with the vbtable 0x00671a78) and its virtual bases' from it. Its
# destructor's callers pass the grid's address plus 0xe0, whatever the
# layout (0x00425850 and the others).
GRID_AT, GRID_FORM, GRID_PART = 0xa0, 0x16c, 0x6e4


def _grid(rng, lay, st, edge, places, guests, ctx) -> int:
    """A picture grid as the popup's choices make and fill it: its form (a
    drawing surface, its parent a window with one), its list part (the
    captions), its region table and its pictures (drawing sprites), one per
    caption, their ids the captions' ids."""
    from .ui import LIST_BOX_BASE, list_box_bytes, vtable_of
    ctx.setdefault("window-scroll-width", rng.choice((10, 20)))
    choices = lay.place(0x880, 0)
    obj = choices + GRID_AT
    size = 0x880 - GRID_AT
    data = bytearray(size)
    struct.pack_into("<I", data, 0, places["choice_grid_choices_vbtable"])
    # The frame's colour, of the default that the startup sets (ui_styles_init,
    # 0x0054d34a: 128, 128, 0 by jgl's pixel format, 555 or 565).
    struct.pack_into("<IIi", data, 4, rng.randrange(2), rng.choice((0x80004200, 0x80008400)), 0)
    regions = engine_controls.value(rng, lay, st, "engine-regions", None if edge is None else edge % 8, places,
                                    guests, ctx)
    data[0x10:0x70] = st.read_written(regions, 0x60)
    struct.pack_into("<ii", data, 0x70, 1, 1)
    # The vtordisps of the virtual bases (the grid's constructor's).
    struct.pack_into("<i", data, GRID_FORM - 4, GRID_FORM - 0xe0)
    struct.pack_into("<i", data, GRID_PART - 4, GRID_PART - 0x658)
    # The form: its vtable's refreshes, its parent and its surface.
    struct.pack_into("<I", data, GRID_FORM, vtable_of(lay, st, {0x8: "thiscall0", 0x10: "thiscall0",
                                                                0x1c: "thiscall1", 0x124: "thiscall0",
                                                                0x128: "thiscall0"}, guests))
    surface = drawing.value(rng, lay, st, "drawing-surface", None, places, guests, ctx)
    data[GRID_FORM + 0x278:GRID_FORM + 0x274 + 0x2b8] = st.read_written(surface + 4, 0x2b8 - 4)
    struct.pack_into("<I", data, GRID_FORM + 0x274, places["choice_grid_surface_vtable"])
    parent = 0
    if edge != 1:
        parent = lay.place(0x574, 0)
        psurface = drawing.value(rng, lay, st, "drawing-surface", None, places, guests, ctx)
        st.write(parent, bytes(0x274) + st.read_written(psurface, 0x2b8))
    struct.pack_into("<I", data, GRID_FORM + 0x130, parent)
    # The list part, its captions, its layout from the defaults' (rows of
    # at most 0x12, a spacing of 6) and its arena.
    # A picture popup has pictures.
    box = list_box_bytes(rng, lay, st, 1 + (edge % 3 if edge is not None else rng.randrange(3)), places, guests)
    first, _, count = struct.unpack("<IIi", bytes(box[LIST_BOX_BASE + 0xc8:LIST_BOX_BASE + 0xd4]))
    ids = []
    node = first
    for _ in range(count):
        ids.append(struct.unpack("<i", st.read_written(node + 4, 4))[0])
        node = struct.unpack("<I", st.read_written(node + 12, 4))[0]
    arena_at = engine_list_controls.value(rng, lay, st, "control-arena", rng.choice((0, 2)), places, guests, ctx)
    # The pictures: a name list of the grid's class, each node's id and its
    # item's sprite.
    nodes = [lay.place(0x1c, 0) for _ in ids]
    for k, ident in enumerate(ids):
        sprite = drawing.value(rng, lay, st, "drawing-sprite", None, places, guests, ctx)
        # Pictures of different sizes, within the sprite's pixels.
        st.write(sprite + 0x18, struct.pack("<ii", rng.randrange(1, 9), rng.randrange(1, 9)))
        item = lay.place(0x18, 0)
        st.write(item, struct.pack("<6I", places["name_item_vbtable"], sprite, 0, 0, places["name_item_vtable"], 0))
        st.write(nodes[k], struct.pack("<7I", places["name_node_vbtable"], ident & 0xffffffff, item,
                                       nodes[(k + 1) % len(nodes)], nodes[k - 1], places["name_node_vtable"], 0))
    cursor = rng.randrange(len(ids)) if ids else 0
    struct.pack_into("<IIIIiiI", data, 0x78, vtable_of(lay, st, {0x0: "thiscall1", 0x4: "thiscall1"}, guests),
                     places["choice_grid_names_vbtable"], nodes[0] if ids else 0, nodes[cursor] if ids else 0,
                     len(ids), cursor, 0)
    struct.pack_into("<II", data, 0xa0, places["arena_object_vtable"], 0)
    struct.pack_into("<4i", data, 0xa8, rng.choice((16, 32, 48)), rng.choice((16, 32, 48)), rng.choice((0, 40)), 12)
    struct.pack_into("<I", data, 0xb8, rng.choice((0, 0, guests["control_grid_draw_hook"])))
    whole = Sparse(size)
    whole[0:GRID_PART] = data[0:GRID_PART]
    for k in range(0xfc):
        if box.set[LIST_BOX_BASE + k]:
            whole[GRID_PART + k] = box.data[LIST_BOX_BASE + k]
    p = GRID_PART
    rows = rng.choice((1, 3, 18))
    whole[p:p + 4] = struct.pack("<I", places["choice_grid_part_vtable"])
    whole[p + 4:p + 0x24] = st.read_written(arena_at, 0x18) + struct.pack("<iI", 0, -1 & 0xffffffff)
    whole[p + 0x24:p + 0x28] = struct.pack("<I", rng.choice((0, 1, 2, 3)))
    whole[p + 0x30:p + 0x38] = struct.pack("<ii", rng.choice((0, 0x140)), rng.choice((0, 200)))
    whole[p + 0x40:p + 0x58] = struct.pack("<6i", 0, 2, 6, 0, 1, 0x12)
    whole[p + 0x58:p + 0x70] = struct.pack("<6i", max(1, (len(ids) + rows - 1) // rows), rows, 200, 200,
                                           rng.choice((60, 80)), rng.choice((20, 40)))
    whole[p + 0xf0:p + 0xf4] = struct.pack("<i", rng.randrange(max(1, len(ids))))
    st.write(obj, whole)
    st.write(choices, rng.randbytes(GRID_AT))
    ctx["control-grid"] = (obj, len(ids), ids)
    return obj


def _name_rows(rng, lay, st, places, count, kinds=(0,)) -> tuple[int, int]:
    """A name list's rows as name_list_add makes them: nodes and their items
    of the name list's classes, the items' names the popup's lines and
    their words +8 one of `kinds`. (first, count)."""
    nodes = [lay.place(0x1c, 0) for _ in range(count)]
    for k, node in enumerate(nodes):
        name = _place(lay, st, rng.choice((b"A line of the popup", b"", b"Line")) + b"\0")
        item = lay.place(0x18, 0)
        st.write(item, struct.pack("<6I", places["name_item_vbtable"], name, rng.choice(kinds), 1,
                                   places["name_item_vtable"], 0))
        st.write(node, struct.pack("<7I", places["name_node_vbtable"], k, item, nodes[(k + 1) % count],
                                   nodes[k - 1], places["name_node_vtable"], 0))
    return (nodes[0] if nodes else 0), count


def _popup_full(rng, lay, st, edge, places, guests, ctx, slots=None) -> int:
    """A popup as the game's code leaves it between showings, for its reset:
    its form (popup_part_construct's, its window's methods), its buttons, its
    sprite and arena, its lists of lines with their rows, the buttons
    popup_show made, and its choices' members as popup_choices_construct
    makes them (a list box at +0, a list at +0x60, a check box at +0x84, the
    picture grid at +0xa0 and a text field at +0x17c, their form at +0x20c
    and list part at +0x784), with what their fillings leave."""
    from .ui import vtable_of
    window_slots = {0x0: "thiscall1", 0x10: "thiscall0", 0x1c: "window_detach_bar"}
    obj = _popup(rng, lay, st, edge, places, guests, ctx,
                 window_slots | {0x1a4: "thiscall0", 0x1a8: "thiscall0"} | (slots or {}))
    d = lambda v: struct.pack("<I", v & 0xffffffff)
    st.write(obj + 0x274, d(places["form_surface_vtable"]))
    # Its byte 0x574, set by the popups that keep their look (0x0049f090's).
    keep = (edge is not None and edge % 4 == 3) or (edge is None and rng.random() < 0.25)
    st.write(obj + 0x574, bytes([1 if keep else 0]))
    button = vtable_of(lay, st, {0x170: "thiscall0"}, guests)
    st.write(obj + 0x5dc, d(button))
    st.write(obj + 0xcb0, d(button))
    # The buttons of its choices that popup_show made, of operator new.
    for k in range(8):
        made = 0
        if k < (edge % 3 if edge is not None else rng.randrange(4)) * 2:
            made = lay.place(4, 0)
            st.write(made, d(vtable_of(lay, st, {0x0: "thiscall1"}, guests)))
        st.write(obj + 0x1388 + 4 * k, d(made))
    st.write(obj + 0x13a8, bytes(0x2c))
    st.write(obj + 0x13d4, d(rng.choice((0, lay.place(4, 0)))) + d(rng.randrange(2)))
    # Its arena, as its constructor leaves it: only the start of a filling
    # given bytes would make it a buffer, and none is (0x00610ead).
    arena = engine_list_controls.value(rng, lay, st, "control-arena", 0, places, guests, ctx)
    st.write(obj + 0x5a4, st.read_written(arena, 0x18))
    # Its lists of lines (popup_add_line's), in the heap: their arena is
    # the constructor's none, and the start of a filling's only where it
    # is given bytes, which no caller gives (0x00610ead).
    for at in (0x13e8, 0x1418):
        first, count = _name_rows(rng, lay, st, places, 0 if edge == 0 else rng.choice((0, 1, 3)))
        st.write(obj + at, struct.pack("<12I", vtable_of(lay, st, {0x0: "thiscall1", 0x4: "thiscall1"}, guests),
                                       places["name_list_vbtable"], first, first, count, 0,
                                       0, 0, 0, 1, places["arena_object_vtable"], 0))
    choices = obj + 0x1468
    form = choices + 0x20c
    # The members' vbtables, which lead to the shared form and list part.
    st.write(choices, d(places["popup_1468_vtable"]) + d(places["popup_choices_vbtable"]))
    st.write(choices + 0x60, d(places["popup_14c8_vbtable"]))
    st.write(choices + 0x84, d(places["popup_check_vbtable"]))
    st.write(choices + 0x17c, d(places["text_field_vbtable"]))
    # The text field's ten buttons and texts (0x0061f460's).
    for k in range(10):
        made = text = 0
        if rng.random() < 0.3:
            made = lay.place(4, 0)
            st.write(made, d(vtable_of(lay, st, {0x0: "thiscall1"}, guests)))
        if rng.random() < 0.3:
            text = _place(lay, st, b"Text\0")
        st.write(choices + 0x180 + 4 * k, d(made))
        st.write(choices + 0x1a8 + 4 * k, d(text))
    # The grid: its vbtable, its names (empty or a few), its regions.
    grid = choices + GRID_AT
    st.write(grid, d(places["choice_grid_choices_vbtable"]))
    regions = engine_controls.value(rng, lay, st, "engine-regions", None, places, guests, ctx)
    st.write(grid + 0x10, st.read_written(regions, 0x60))
    st.write(grid + 0x78, struct.pack("<7I", vtable_of(lay, st, {0x0: "thiscall1", 0x4: "thiscall1"}, guests),
                                      places["choice_grid_names_vbtable"], 0, 0, 0, 0, 0))
    st.write(grid + 0xa0, struct.pack("<II", places["arena_object_vtable"], 0))
    # The form: its window's methods and a surface without a jgl surface.
    st.write(form - 4, d(0))
    st.write(form, d(vtable_of(lay, st, window_slots | {0x8: "thiscall0", 0x124: "thiscall0", 0x128: "thiscall0"},
                               guests)) + bytes(0x270))
    st.write(form + 0x274, d(places["form_surface_vtable"]) + bytes(0x2b4))
    # The list part's flags, its bounds set (3) by a popup in its owner.
    st.write(choices + 0x784 + 0x24, d(rng.choice((0, 3))))
    # The size the choices want, which their layout leaves, or none.
    for at in (0x60, 0x64):
        if rng.random() < 0.3:
            st.write(choices + 0x784 + at, d(0))
    return obj


def _copy_set(st, src: Sparse, at: int, size: int, dst: int) -> None:
    """The bytes of `src` from `at` that are set, written at `dst`."""
    k = 0
    while k < size:
        if not src.set[at + k]:
            k += 1
            continue
        j = k
        while j < size and src.set[at + j]:
            j += 1
        st.write(dst + k, bytes(src.data[at + k:at + j]))
        k = j


def _popup_laid(rng, lay, st, edge, places, guests, ctx) -> int:
    """A popup as popup_show has it when it lays out and draws its text
    (slots 0x184 and 0x58): its text's styles and fonts, margins and
    lines (some to wrap, some blank), its picture beside the text or none,
    its background, its title and its title's font or none, its owner or
    none, its frame (itself, or a form the script reader gave it), its
    choices of a kind with their list box and list part, and the sizes
    its layout leaves for its draw."""
    from .ui import LIST_BOX_BASE, LIST_BOX_FORM, list_box_bytes
    d = lambda v: struct.pack("<I", v & 0xffffffff)
    obj = _popup(rng, lay, st, edge, places, guests, ctx,
                 {0x194: "thiscall0", 0x188: "thiscall0", 0x1a0: "popup_own_background"})

    def surface_at(at):
        surface = engine_surface_text.value(rng, lay, st, "drawing-text-surface", None, places, guests, ctx)
        st.write(at + 0x274, d(places["form_surface_vtable"]) + st.read_written(surface + 4, 0x2b4))
    surface_at(obj)
    framed = edge == 1 or edge is None and rng.random() < 0.25
    frame = obj
    if framed:
        frame = lay.place(0x574, 0)
        st.write(frame, bytes(0x274))
        surface_at(frame)
    st.write(obj + 0x5bc, d(frame))
    owned = edge == 2 or edge is None and rng.random() < 0.25
    owner = 0
    if owned:
        owner = lay.place(4, 0)
        st.write(owner, d(0))
    st.write(obj + 0x590, d(owner) + d(rng.randrange(0, 400)) + d(rng.randrange(0, 300))
             + d(rng.choice((100, 300, 500))) + d(rng.choice((100, 200, 400))))
    flags = rng.choice((0, 0x40, 0x100, 0x400, 0x10000, 0x40 | 0x400, 2, 0x42, 0x10040, 0x1000000, 0x10100, 0x10002))
    st.write(obj + 0x1f80, d(flags))
    st.write(obj + 0x1384, d(rng.randrange(3)))
    # The text's lines (popup_add_text's): plain, after "^" (1), "^^" (2) or a
    # lone "^" (3).
    first, count = _name_rows(rng, lay, st, places, 0 if edge == 0 else rng.choice((0, 1, 2, 4, 6)), (0, 0, 1, 2, 3))
    st.write(obj + 0x1418 + 8, struct.pack("<IIii", first, first, count, rng.randrange(max(count, 1))))
    # The margins and the text's flags (popup_text_margins, popup_text_flags).
    st.write(obj + 0x1448, b"".join(d(rng.choice((0, 4, 8, 16))) for _ in range(4)) + d(10) + d(4)
             + d(rng.choice((0, 0, 8))) + d(rng.choice((-1, -1, 0, 24))))
    # The picture beside the text, its scale (popup_defaults' 1 and 1) and
    # the background (popup_13dc's surface, set at startup).
    picture = 0
    if edge == 3 or edge is None and rng.random() < 0.4:
        picture = drawing.value(rng, lay, st, "drawing-sprite", None, places, guests, ctx)
        st.write(picture + 0x10, struct.pack("<ii", rng.randrange(8, 129), rng.randrange(8, 129)))
        st.write(picture + 0x20, struct.pack("<ii", rng.randrange(-4, 5), rng.randrange(-4, 5)))
    background = drawing.value(rng, lay, st, "drawing-surface", None, places, guests, ctx) \
        if rng.random() < 0.7 else 0
    st.write(obj + 0x13d4, d(0) + d(picture) + d(background) + d(0) + d(0))
    st.write(obj + 0x1fdc, d(1) + d(1) + d(0xff))
    # Its fonts, its text's styles and its buttons' fonts.
    font = lambda: engine_fonts.font(rng, lay, st, guests, force_live=True)
    fonts = [font() for _ in range(4)]
    st.write(obj + 0x1fe8, b"".join(d(f) for f in fonts))
    st.write(obj + 0x1ff8, b"".join(d(rng.choice((0, -1, 0x80000000, 0x8000ffff))) for _ in range(8))
             + b"".join(d(rng.choice((0, 1, 2))) for _ in range(8)))
    st.write(obj + 0x2038, bytes(12) + d(font()))
    # Its title's font (the form's +0x164) or none.
    st.write(obj + 0x164, d(font() if rng.random() < 0.5 else 0))
    # What its layout leaves for its draw.
    st.write(obj + 0x1f8c, d(rng.randrange(0, 400)) + d(rng.randrange(0, 300)) + d(rng.randrange(100, 800))
             + d(rng.randrange(80, 600)))
    st.write(obj + 0x1fac, d(rng.choice((0, 0, 40, 300))) + d(rng.choice((0, 40, 130))) + d(rng.choice((0, 40, 128)))
             + d(rng.choice((10, 15))) + d(rng.choice((4, 6))))
    st.write(obj + 0x1fc0, b"".join(d(rng.choice((0, 4, 8, 16))) for _ in range(4)))
    # The choices, of a kind, and their default (-1 for none, else an id).
    kind = rng.choice((-1, 1, 2, 4, 8, 0x10))
    st.write(obj + 0x166c, d(kind))
    st.write(obj + 0x5c4, d(rng.choice((-1, -1, 0, 1, 3))))
    box = list_box_bytes(rng, lay, st, None if edge is None else edge % 4, places, guests)
    choices = obj + 0x1468
    st.write(choices, d(places["popup_1468_vtable"]))
    _copy_set(st, box, 8, 0x58, choices + 8)
    st.write(choices + 0x208, d(0))
    _copy_set(st, box, LIST_BOX_FORM, 0x574, choices + 0x20c)
    _copy_set(st, box, LIST_BOX_BASE, 0xfc, choices + 0x784)
    st.write(choices + 0x784 + 0x24, d(rng.choice((0, 3))))
    # The size the choices want, which their layout leaves, or none.
    for at in (0x60, 0x64):
        if rng.random() < 0.3:
            st.write(choices + 0x784 + at, d(0))
    # A picker's choice in the text (text_param_list's), or none.
    from .engine_text import PICKER_ANSWER
    picker = lay.place(4, 0) if rng.random() < 0.3 else 0
    if picker:
        st.write(picker, d(0))
    st.write(places["text_param_lists"], d(picker) + d(0))
    st.write(PICKER_ANSWER, d(_place(lay, st, rng.choice((b"Bronze Working (4 turns)", b"")) + b"\0")
                              if rng.random() < 0.8 else 0))
    return obj


# The install's script's sections that the reader's states read
# (script_text), by key, each with the next section's key line after it.
SCRIPT_KEYS = (b"REALLYQUIT", b"DISORDER_REPORT", b"MOVE_AHEAD_PONY", b"END_GAME_LIMITS", b"CUSTOMNAMES", b"PREFS",
               b"CONFIRM_ABANDON_CITY", b"MYSTERIOUS", b"END_GAME_WIN_TT", b"UNITJUNGLEDISEASE")
SCRIPT: dict[bytes, bytes] = {}
# The mark before the reader's line that has the text parameters' stub
# copy a line (gen_overrides' process_text_snippet).
SCRIPT_LINE_MARK = 0x50435253
# A section with every word the reader knows, as a scenario's script may
# have them: its own lines, not the install's.
ALL_WORDS = (b"#ALL_WORDS\r\n#caption A caption\r\n#xs 300\r\n#ys 200\r\n#x 10\r\n#y 20\r\n#col 2\r\n"
             b"#checkbox 16\r\n#listbox 0\r\n#editbox\r\n#active 1\r\n#text\r\nA line of $LINK<text=x>\r\n"
             b"\r\n#itemlist\r\nChoice one\r\n#itemindex 7\r\nChoice seven\r\n#button A button\r\n#extra 3\r\n"
             b"#wave sound.wav\r\n#wave 2 12\r\n#wave 2other.wav\r\n#vol 80\r\n#vol 2 60\r\n#pitch -3\r\n"
             b"#fade 10\r\n#fade 2 4\r\n#pan -5\r\n#pitch 2 1\r\n#pan 2 9\r\n#sprite Art\\none.pcx\r\n"
             b"#comment x\r\n#ok_text Yes\r\n#cancel_text No\r\n#advisor 2\r\n##not a word\r\n"
             b"#unknown word\r\nAfter\r\n#NEXT\r\n")


def script_text(game_dir: str):
    """Reads the install's Text\\script.txt for the reader's states: its
    sections of SCRIPT_KEYS."""
    import os
    path = os.path.join(game_dir, "Conquests", "Text", "script.txt")
    if not os.path.isfile(path):
        return
    data = open(path, "rb").read()
    lines = data.split(b"\n")
    for key in SCRIPT_KEYS:
        head = b"#" + key
        for k, line in enumerate(lines):
            if line.rstrip(b"\r") == head:
                end = k + 1
                while end < len(lines) and not (lines[end][:1] == b"#" and lines[end][1:2].isupper()):
                    end += 1
                SCRIPT[key] = b"\n".join(lines[k:end + 1]) + b"\n"
                break


def _script_lines(rng, lay, st, key: bytes | None) -> None:
    """The lines of the section `key` names that the global text reader's
    stub gives (gen_overrides.TEXT_LINES), after the section's key line:
    the install's script's or ALL_WORDS', through the next section's key
    line, or now and then cut short where the file ends."""
    from .gen_overrides import TEXT_LEFT, TEXT_LINE_AT, TEXT_LINES
    text = ALL_WORDS if key == b"ALL_WORDS" else SCRIPT.get(key or b"", b"")
    lines = [line.rstrip(b"\r") for line in text.split(b"\n")[1:-1]]
    if lines and rng.random() < 0.1:
        lines = lines[:rng.randrange(len(lines))]
    data = b"".join(x + b"\0" for x in lines) or b"\0"
    st.write(TEXT_LINES, struct.pack("<I", _place(lay, st, data) if lines else 0))
    st.write(TEXT_LEFT, struct.pack("<I", len(lines)))
    line = lay.place(0x204, 0) + 4
    st.write(line - 4, struct.pack("<I", SCRIPT_LINE_MARK) + b"\0")
    st.write(TEXT_LINE_AT, struct.pack("<I", line))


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
    if base in ("control-grid", "control-grid-form", "control-grid-part", "control-grid-surface",
                "control-grid-names", "control-grid-vpart"):
        obj = _grid(rng, lay, st, edge, places, guests, ctx)
        # The part as its methods take it (the grid plus 0x658, what the
        # thunks leave) and as its vtable's thunk is entered (its place).
        return obj + {"control-grid": 0, "control-grid-form": 0xe0, "control-grid-part": 0x658,
                      "control-grid-vpart": GRID_PART,
                      "control-grid-surface": GRID_FORM + 0x274, "control-grid-names": 0x78 + 0x28}[base]
    if base == "control-list-box-shell":
        # A box as its class's constructor finds it: of operator new's for a
        # complete one, or inside the choices, its vbtable the choices' and
        # its bases made.
        from .ui import list_box
        complete = edge == 0 or edge is None and rng.random() < 0.5
        ctx["control-list-box-complete"] = int(complete)
        if complete:
            obj = lay.place(0x6d8, 0)
            st.write(obj, rng.randbytes(0x6d8))
            return obj
        return list_box(rng, lay, st, None, places, guests)
    if base == "control-list-box-complete":
        return ctx["control-list-box-complete"]
    if base == "control-list-box-form":
        # The destructor's body is entered at the form (+0x64).
        from .ui import list_box
        return list_box(rng, lay, st, edge, places, guests) + 0x64
    if base == "control-grid-parent":
        # The window the choices are attached in; its callers' (the list
        # part's attach slot) are not tested for none.
        if edge == 0 or edge is None and rng.random() < 0.1:
            return 0
        return engine_windows.value(rng, lay, st, "window-tree", None, places, guests, ctx)
    if base == "control-grid-picture":
        if edge == 0:
            return 0
        return drawing.value(rng, lay, st, "drawing-sprite", None, places, guests, ctx)
    if base == "control-grid-index":
        # A picture's index, as the grid's own code passes them (0 to the
        # count less one; the arrows' and the clicks' results), and its seek's
        # from the end.
        _, n, _ = ctx["control-grid"]
        choices = (0, n - 1, n // 2, -1, n)
        return (choices[edge] if edge is not None else rng.choice(choices)) & 0xffffffff
    if base == "control-grid-id":
        _, n, ids = ctx["control-grid"]
        choices = ids + [max(ids, default=0) + 1]
        return (choices[edge % len(choices)] if edge is not None else rng.choice(choices)) & 0xffffffff
    if base == "control-popup-drawn":
        # A popup with its window's drawing surface (+0x11c), whose jgl
        # surface's rectangle is 8 by 8, its border and its picture or none.
        obj = _popup(rng, lay, st, edge, places, guests, ctx)
        surface = drawing.value(rng, lay, st, "drawing-surface-live", None, places, guests, ctx)
        jgl = struct.unpack("<I", st.read_written(surface + 4, 4))[0]
        table = struct.unpack("<I", st.read_written(jgl, 4))[0]
        st.write(table + 0xd0, struct.pack("<I", guests["control_rect_8x8"]))
        picture = 0 if edge == 0 or edge is None and rng.random() < 0.2 else \
            drawing.value(rng, lay, st, "drawing-sprite", None, places, guests, ctx)
        st.write(obj + 0x11c, struct.pack("<I", surface))
        st.write(obj + 0x13d4, struct.pack("<I", picture))
        st.write(obj + 0x194, struct.pack("<i", rng.choice((0, 1, 2))))
        return obj
    if base == "control-popup-or-null":
        data = Sparse(4)
        none = edge == 0 or edge is None and rng.random() < 0.1
        data[0:4] = struct.pack("<I", 0 if none else _popup(rng, lay, st, edge, places, guests, ctx))
        return data
    if base == "control-popup":
        return _popup(rng, lay, st, edge, places, guests, ctx)
    if base == "control-popup-full":
        return _popup_full(rng, lay, st, edge, places, guests, ctx)
    if base == "control-popup-laid":
        return _popup_laid(rng, lay, st, edge, places, guests, ctx)
    if base == "control-popup-flags":
        # popup_begin's flags: its callers' (0, 2, 0x40, 0x42) and those the
        # popup's script reader (0x00610df0) passes on from the callers of
        # the popup's slot 0x170 where they lack 0x80 (Popup's flags;
        # popup_set_text_key's 0, 0x40, 0x44, popup_form_set_text's 0x41,
        # 0x4000, 0x1200000), with the bits begin tests.
        choices = (0, 2, 0x40, 0x42, 0x44, 0x41, 0x4000, 0x1200000, 0x100000, 0x1000, 0x40000, 0x100004)
        return choices[edge] if edge is not None else rng.choice(choices) | rng.choice((0, 0, 1, 4, 0x1000,
                                                                                       0x40000, 0x100000))
    if base == "control-popup-script":
        # A popup as the game has it before it reads a script into it, and
        # the text parameters that the script's lines take.
        from . import engine_text
        engine_text.parameters(rng, lay, st, places, ctx)
        return _popup_full(rng, lay, st, edge, places, guests, ctx, {0x1ac: "popup_script_word"})
    if base == "control-script-file":
        # The script: the game's (script_path, which script_set_path fills
        # with Text\\script.txt along the search path).
        return _place(lay, st, b"text\\script.txt\0")
    if base == "control-script-key":
        # Sections of the install's script, with the words the reader knows
        # (REALLYQUIT's #wave, DISORDER_REPORT's #itemindex, MOVE_AHEAD_PONY's
        # #listbox and #button, END_GAME_LIMITS' #ok_text and #cancel_text,
        # CUSTOMNAMES' #x, #xs and #caption, PREFS' #y and #itemlist,
        # CONFIRM_ABANDON_CITY's #active, MYSTERIOUS' #advisor), one that
        # the script does not have, and none.
        keys = SCRIPT_KEYS + (b"ALL_WORDS", b"NO_SUCH_SECTION", None)
        key = keys[edge % len(keys)] if edge is not None else rng.choice(keys[:-1] + (b"ALL_WORDS",) * 4)
        _script_lines(rng, lay, st, key)
        return 0 if key is None else _place(lay, st, key + b"\0")
    if base == "control-script-choice":
        # The default choice: none (-1) from most callers, or an id.
        return (-1, 0, 1, 5)[edge] & 0xffffffff if edge is not None else rng.choice((-1, -1, 0, 1, 2, 5)) & 0xffffffff
    if base == "control-script-text":
        # A text field's default text, or none.
        return 0 if edge == 0 or edge is None and rng.random() < 0.6 else _place(lay, st, b"Default\0")
    if base == "control-script-flags":
        # Popup's flags as the callers of the slot pass them (0, 0x40, 0x44,
        # 0x41, 0x4000, 0x1200000), with the kinds' 1, 2 and 4, owner's
        # 0x100000 and keep's 0x80.
        # Where it keeps what the popup has (0x80), the global text reader's
        # open (a stub) is the first call whose result the state's queue
        # gives: the section is there (0) mostly.
        choices = (0, 0x40, 0x44, 0x41, 0x4000, 0x1200000, 0x80, 0xc0, 0x100000, 0x42)
        flags = choices[edge] if edge is not None else rng.choice(choices) | rng.choice((0, 0, 1, 2, 4, 0x80, 0x80))
        if flags & 0x80 and rng.random() < 0.9:
            ctx["first-results"] = [0]
        return flags
    if base == "control-script-frame":
        # The frame: none, or a screen's window (0x00507600 passes its own).
        if edge == 0 or edge is None and rng.random() < 0.7:
            return 0
        return engine_windows.value(rng, lay, st, "window-tree", None, places, guests, ctx)
    if base in ("control-heap-text", "control-heap-text-set"):
        # A text its callers pass, which the setters test for none and copy
        # to the heap, which may have no room; none where a caller may pass
        # none (the label lookup's 0 past its table), and the -set texts of
        # callers that pass a buffer of their own.
        if base == "control-heap-text-set":
            edge = None if edge is None else edge + 1
        elif edge == 0 or edge is None and rng.random() < 0.1:
            return 0
        if edge == 1 or edge is None and rng.random() < 0.05:
            ctx["allocation-limit"] = 0
        text = (b"", b"", b"OK", b"A longer text of a popup")[edge] if edge is not None else \
            rng.choice((b"Yes", b"No", b"Cancel", b""))
        return _place(lay, st, text + b"\0")
    if base == "control-script-path":
        # Its callers' folders (0x0054d3c9, 0x0054d42b): what the scenario's
        # resolver gives, its own buffer (civ3/game/paths.cpp), never none;
        # built from the install's paths, not bounded, as long as it allows.
        path = (b"", b"Text\\", b"x" * 0x4f, b"x" * 0x50)[edge] if edge is not None else \
            rng.choice((b"Conquests\\Text\\", b"Text\\", b"C:\\Civ3\\Conquests\\Text\\"))
        return _place(lay, st, path + b"\0")
    if base == "control-popup-label":
        # The default label, a copy of the heap (startup_init's), or none yet.
        data = Sparse(4)
        data[0:4] = struct.pack("<I", 0 if edge == 0 or edge is None and rng.random() < 0.3
                                else _place(lay, st, b"OK\0"))
        return data
    if base == "control-scroll-bar-drawn":
        # A bar whose form surface is a drawing surface (8 by 8), with its
        # thumb's and track's pictures or none, and its frames.
        obj = _scroll_bar(rng, lay, st, edge, places, guests, ctx)
        surface = drawing.value(rng, lay, st, "drawing-surface-live", None, places, guests, ctx)
        st.write(obj + 0x278, st.read_written(surface + 4, 0x2b8 - 4))
        pictures = [0 if rng.random() < 0.3 else drawing.value(rng, lay, st, "drawing-sprite", None, places, guests,
                                                                  ctx) for _ in range(2)]
        st.write(obj + 0x5d8, struct.pack("<II", *pictures))
        st.write(obj + 0x5c4, struct.pack("<IIII", rng.getrandbits(32), rng.choice((0, 1, 2)),
                                          rng.choice((0x80000000, 0x80007bff)), rng.choice((0x80000000, 0x80007bff))))
        st.write(obj + 0x9c, struct.pack("<I", 0))
        return obj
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
    if base == "engine-control-drawn":
        # A button whose surface is a drawing surface (8 by 8), drawn by one
        # of its ways: pictures of its states (blended through an alpha
        # sprite over a canvas, or not), fills of its states' colours, the
        # nine pieces of a frame, or frame lines; its text or none.
        from .ui import vtable_of
        obj = _control(rng, lay, st, edge, places, guests, ctx, True)
        surface = drawing.value(rng, lay, st, "drawing-surface-live", None, places, guests, ctx)
        st.write(obj + 0x278, st.read_written(surface + 4, 0x2b8 - 4))
        # Its jgl surface's rectangle (8 by 8), its state and its clip's
        # restore (slots 0xd0, 0xc0, 0xc4).
        jgl = struct.unpack("<I", st.read_written(surface + 4, 4))[0]
        table = struct.unpack("<I", st.read_written(jgl, 4))[0]
        st.write(table + 0xc0, struct.pack("<II", guests["control_surface_state"], guests["thiscall0"]))
        st.write(table + 0xd0, struct.pack("<I", guests["control_rect_8x8"]))
        st.write(obj + 0x9c, struct.pack("<I", 0))
        parent = struct.unpack("<I", st.read_written(obj + 0x130, 4))[0]
        st.write(parent, struct.pack("<I", vtable_of(lay, st, {0x14: "control_parent_draws_text", 0xc4: "thiscall2"},
                                                     guests)))
        st.write(parent + 0x9c, struct.pack("<I", rng.choice((0, 0x1000))))
        way = edge % 4 if edge is not None else rng.randrange(4)
        def sprite():
            return drawing.value(rng, lay, st, "drawing-sprite", None, places, guests, ctx)
        tables = bytearray(0x6d4 - 0x63c)
        def put(at, k, v):
            struct.pack_into("<I", tables, at - 0x63c + 4 * k, v)
        for k in range(3):
            put(0x63c, k, rng.choice((0xffffffff, rng.randrange(256))))
            put(0x654, k, sprite() if way == 0 and rng.random() < 0.9 else 0)
            # A state's fill (0x00600640 reads it as a description of
            # pieces): one without any.
            fill = 0
            if way == 1:
                fill = lay.place(0x40, 0)
                st.write(fill, bytes(0x40))
            put(0x648, k, fill)
            for at in (0x668, 0x674, 0x680, 0x68c, 0x698, 0x6a4, 0x6b0, 0x6bc, 0x6c8):
                put(at, k, sprite() if way == 2 and (at == 0x698 or rng.random() < 0.85) else 0)
        alpha = sprite() if way == 0 and rng.random() < 0.5 else 0
        canvas = drawing.value(rng, lay, st, "drawing-surface", None, places, guests, ctx) if alpha else 0
        struct.pack_into("<II", tables, 0x660 - 0x63c, alpha, canvas)
        st.write(obj + 0x63c, bytes(tables))
        st.write(obj + 0x5ec, struct.pack("<ii", 1, 1))
        st.write(obj + 0x600, struct.pack("<IIiI", rng.choice((0x80000000, 0x80007bff)),
                                          rng.choice((0x80000000, 0x80007bff)), rng.choice((0, 1, 2)),
                                          rng.choice((0xffffffff, 0x80000000))))
        st.write(obj + 0x634, struct.pack("<i", rng.choice((-1, -1, 0, 1, 2))))
        text = rng.choice((b"", b"OK", b"A rather longer button text"))
        at = lay.place(len(text) + 1, 0) if rng.random() < 0.8 else 0
        if at:
            st.write(at, text + b"\0")
        st.write(obj + 0x5f4, struct.pack("<I", at))
        return obj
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
        # Its only writers: the left press's routing sets 1 (0x00608a91),
        # the right press's 0 (0x00608c1a).
        return edge if edge is not None else rng.randrange(2)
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
