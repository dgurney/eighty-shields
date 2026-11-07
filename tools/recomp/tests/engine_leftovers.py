"""Worlds of the engine's last functions: the progress window's paint and
step (civ3/engine/progress_window.cpp, docs/re/engine-windows.md, "The
progress window"), over engine_legacy's progress window, and the menu
bar's hover (civ3/ui/menu_bar.cpp).

- progress-window-painted: the progress window as the map generation's
  opener (0x005584f0) leaves it: its colours of the text (+0x60c), the bar
  (+0x604) and the fill (+0x610) the opener's two choices, by the screen's
  pixel format, and its surface's jgl surface with the end of a drawing
  (slot 0xc4) too; the window system's jgl at the global.
- progress-jgl: the jgl object with the message pump's slot (0x130) over
  the drawing world's, at the global, for the step's paint messages.
- menu-bar-hovered: engine_legacy's menu bar with whole context menus, a
  text surface and its titles' regions (ids the menus' indices, side by side along its top),
  its slots of a redraw (0x124) and of the screen's coordinates (0x180).
- menu-bar-hover-x, menu-bar-hover-y: the pointer, on a title, between or
  past them; menu-bar-last-x, menu-bar-last-y: the point the hover saw
  last, now and then the same.
- sink-defaults: ui_defaults as the pointer's world has it
  (engine_window_pointer), its windows answering the mouse slots too
  (the wheel 0x64, a move 0x68, leaving 0x70, presses and releases
  0x150 to 0x15c), with the mouse's cells: the window last moved over, the
  after-key hook, the left and right presses' callbacks and a drag under
  way (mostly none).
- sink-move-defaults: sink-defaults, with the window last moved over
  (+0x28) and the one holding the input (+0x68) often set, and a drag
  under way in most states: a pointer window of its frame's minimums
  (+0x1a4, +0x1a8), its routing root resizing (slot 0xc), dragged by its
  caption (2) or, framed (style 2) and resizable (flag 0x400, which gives
  the frame hit test its edges), an edge or corner (10 to 17), from a
  point in it; a framed window that is not resizable now and then with a
  companion window (+0x12c), as the picture popup's (0x0049f8e0), whose
  window takes no flag 0x400. sink-drag-defaults: the same, always with
  a drag under way, and sink-drag-window its window, as the move passes it
  to the drag.
- sink-x, sink-y: the pointer, on the screen, often over a window.
- sink-host: the game's window (window_host) for the hit test: none, or a
  window with or without its frame (style 2), fixed or resizable (flag
  0x400), its caption +0x180's height (flag 0x10) or +0x184's.
- sink-hit-x, sink-hit-y: a screen point by the host's corner, which jgl's
  GetWindowRect (window_host_rect) answers from the state's first results:
  by its edges and corners, in its caption and within.
- row-icon-folder, row-icon-file, row-icon-up: the file browser's icons,
  static sprites of 16 by 16 pixels (jackal.pcx's, 0x006290d0) with their
  jgl sprites; row-icon-form: the form a list box draws its rows in, with
  its surface, or none.
- shade-tables-out: the explosion palette's global (0x009c7344), as its
  callers pass it: no tables yet (they free and clear it first), now and
  then made already.
- shade-jgl: jgl with its pixel format (slot 0xb4, shade_format: 1 for
  RGB565, 2 for 555, the same for the whole run) and, through the FLC
  world's mark that palette_construct's stub reads (flc.py), the palette's
  jgl palette, whose entries (slot 0x10, shade_entries) are a palette of
  the PCX's transparent blue (0, 0, 255) with some colours among it: none,
  a few, and more than the 16 the tables take.
- browser-layout: what the file window passes the file browser's open: the
  settings word 0x80020 and its list box's, text field's, OK's and
  Cancel's rectangles, the buttons' by their images' widths; the stubs'
  first results none now and then, so that its parts are made (the
  buttons', the list's bounds').
- browser-jgl: jgl (drawing-jgl's) with its instance's slot (0x24) too,
  which the file browser's open makes its LISTBOX with.
- control-grid-input: a picture grid as engine_control_parts makes it,
  entered at its body's `this` (the grid plus 0xe0), with the mouse slots'
  callbacks (+0xbc to +0xd8, each none or a cdecl one) and its region table
  as its attach leaves it: a region per picture of its id, down each
  column, the cells' width by the part's row height. control-grid-input-v
  and control-grid-input-vpart: the same grid entered at its form and its
  list part, as the thunks are.
- control-grid-x, control-grid-y: the pointer, in a picture's cell or off
  every one.
- control-grid-key: the keys the window passes on: the arrows, the
  keypad's 8, 2, 4 and 6, others, and an arrow with a modifier's bit.
"""

from __future__ import annotations

import struct

KINDS = {"progress-window-painted": 6, "progress-jgl": 1, "menu-bar-hovered": 6, "menu-bar-hover-x": 1,
         "menu-bar-hover-y": 1, "menu-bar-last-x": 1, "menu-bar-last-y": 1, "sink-defaults": 4, "sink-move-defaults": 4, "sink-drag-defaults": 4, "sink-drag-window": 1, "sink-x": 1,
         "sink-y": 1, "sink-host": 5, "sink-hit-x": 1, "sink-hit-y": 1,
         "row-icon-folder": 1, "row-icon-file": 1, "row-icon-up": 1, "row-icon-form": 2,
         "shade-tables-out": 4, "shade-jgl": 5, "shade-path": 3, "file-window-open": 2, "control-grid-input": 6, "control-grid-input-v": 3,
         "control-grid-input-vpart": 3, "control-grid-x": 1, "control-grid-y": 1, "control-grid-key": 12, "browser-jgl": 1, "browser-layout": 1}
ORDER = list(KINDS)

# The opener's colours for a jgl format of 1 and otherwise (0x005584f0).
COLOURS = ((0x8000FFFF, 0x8000B676, 0x8000FFBB), (0x80007FFF, 0x80005B36, 0x80007FDB))


def _guests():
    from . import engine_legacy, engine_window_pointer
    return tuple(dict.fromkeys(engine_legacy.GUESTS["progress-window"] + engine_window_pointer._guests()
                               + (("engine_pump", None), ("thiscall2", None), ("shade_format", None),
                                  ("shade_entries", None), ("browser_instance", None))))


GUESTS = {k: _guests() for k in KINDS}


def _grid_guests():
    from . import engine_control_parts
    return tuple(dict.fromkeys(engine_control_parts.GUESTS["control-grid"] + (("cdecl1", None),)))


for _k in ("control-grid-input", "control-grid-input-v", "control-grid-input-vpart"):
    GUESTS[_k] = _grid_guests()

# The keys of the grid's key slot: the arrows, the keypad's 2, 4, 6 and 8,
# others (Enter, Escape, a letter, the keypad's 5), and an arrow with the
# Shift bit, as the window's key slot passes them.
GRID_KEYS = (0x25, 0x26, 0x27, 0x28, 0x62, 0x64, 0x66, 0x68, 0x0D, 0x1B, 0x41, 0x10026)


def _grid_input(rng, lay, st, edge, places, guests, ctx) -> int:
    from . import engine_control_parts as parts
    obj = parts.value(rng, lay, st, "control-grid", edge, places, guests, ctx)
    _, n, ids = ctx["control-grid"]
    p = obj + parts.GRID_PART
    cols, rows = struct.unpack("<ii", st.read_written(p + 0x58, 8))
    spacing = struct.unpack("<i", st.read_written(p + 0x48, 4))[0]
    width, height = struct.unpack("<ii", st.read_written(p + 0x68, 8))
    cell = struct.unpack("<i", st.read_written(obj + 0xA8, 4))[0]
    hooks = [guests["cdecl1"] if rng.randrange(3) else 0 for _ in range(8)]
    st.write(obj + 0xBC, struct.pack("<8I", *hooks))
    # The regions of the attach: a picture's cell by row and column.
    cells = []
    for k in range(n):
        col, row = divmod(k, rows)
        x, y = col * (width + spacing), row * height
        cells.append((x, y, x + cell, y + height))
    block = lay.place(4 + 0x20 * max(n, 1), 0)
    entries = bytearray(4 + 0x20 * max(n, 1))
    struct.pack_into("<I", entries, 0, max(n, 1))
    for i in range(max(n, 1)):
        struct.pack_into("<I", entries, 4 + 0x20 * i, places["region_entry_vtable"])
    for i, rect in enumerate(cells):
        struct.pack_into("<4iiI", entries, 4 + 0x20 * i + 4, *rect, 0, ids[i] & 0xFFFFFFFF)
    st.write(block, bytes(entries))
    regions = bytearray(0x60)
    struct.pack_into("<Iii", regions, 0, places["region_map_vtable"], -1, -1)
    struct.pack_into("<i", regions, 0x18, -1)
    struct.pack_into("<I", regions, 0x48, 5)
    struct.pack_into("<IiiI", regions, 0x50, block + 4, max(n, 1), n, 1000)
    st.write(obj + 0x10, bytes(regions))
    if cells and rng.randrange(4):
        x0, y0, x1, y1 = rng.choice(cells)
        point = (rng.randrange(x0, x1), rng.randrange(y0, y1))
    else:
        point = (rng.choice((-3, cols * (width + spacing) + 4)), rng.choice((-2, 5, rows * height + 3)))
    ctx["control-grid-point"] = point
    return obj


def value(rng, lay, st, base: str, edge, places: dict, guests: dict, ctx: dict):
    from . import drawing, engine_legacy, engine_window_parts
    if base == "progress-window-painted":
        a = engine_legacy.value(rng, lay, st, "progress-window", edge, places, guests, ctx)
        text, bar, fill = COLOURS[rng.randrange(2)]
        st.write(a + 0x604, struct.pack("<I", bar))
        st.write(a + 0x60C, struct.pack("<I", text))
        st.write(a + 0x610, struct.pack("<I", fill))
        jgl = struct.unpack("<I", st.read_written(a + 0x274 + 4, 4))[0]
        if jgl:
            slots = dict(ctx["drawing"]["surface_slots"]) | {0xC4: "thiscall0"}
            st.write(jgl, struct.pack("<I", drawing.table(lay, st, guests, slots)))
        engine_window_parts.value(rng, lay, st, "window-jgl", None, places, guests, ctx)
        return a
    if base == "progress-jgl":
        drawing.value(rng, lay, st, "drawing-jgl", None, places, guests, ctx)
        old = ctx["drawing"]["jgl"]
        data = bytearray(st.read_written(old, 16)) + bytes(8)
        slots = dict(engine_window_parts.JGL_SLOTS) | {0x130: "engine_pump"}
        struct.pack_into("<I", data, 0, drawing.table(lay, st, guests, slots))
        jgl = lay.place(24, 0)
        st.write(jgl, bytes(data))
        st.write(places["jgl"], struct.pack("<I", jgl))
        return jgl
    if base == "menu-bar-hovered":
        from . import engine_surface_text, engine_fonts
        from .ui import vtable_of
        e = edge if edge is not None else rng.randrange(6)
        # Its two menus take 0x4328 bytes together, which the scattered
        # layout leaves no room for.
        lay.compact = True
        a = engine_legacy.value(rng, lay, st, "menu-bar-window", e, places, guests, ctx)
        st.write(a, struct.pack("<I", vtable_of(lay, st, {0x08: "thiscall0", 0x124: "thiscall0",
                                                          0x180: "thiscall2"}, guests)))
        surface = engine_surface_text.value(rng, lay, st, "drawing-text-surface", None, places, guests, ctx)
        data = bytearray(st.read_written(surface, 0x2B8))
        data[0x0C:0x14] = bytes(8)
        for i in range(4):
            struct.pack_into("<I", data, 0x5C + 4 * i, engine_fonts.font(rng, lay, st, guests, force_live=True))
        st.write(a + 0x274, bytes(data))
        menus = sum(1 for k in range(2) if struct.unpack("<I", st.read_written(a + 0x5FC + 0x14 * k, 4))[0])
        # Its menus whole (0x2194 bytes, as context_menu_open reads them),
        # with their items' count.
        for k in range(menus):
            menu = lay.place(0x2194, 0)
            body = bytearray(0x2194)
            struct.pack_into("<I", body, 0, vtable_of(lay, st, {0x08: "thiscall0"}, guests))
            struct.pack_into("<i", body, 0x2184, rng.randrange(1, 12))
            struct.pack_into("<i", body, 0x2190, -1)
            st.write(menu, bytes(body))
            st.write(a + 0x5FC + 0x14 * k, struct.pack("<I", menu))
        # Its titles' regions, side by side from x 8 along its top.
        titles, x = [], 8
        for k in range(menus):
            w = rng.randrange(30, 90)
            titles.append((x, 0, x + w, 20))
            x += w + rng.randrange(0, 12)
        block = lay.place(4 + 0x20 * 10, 0)
        entries = bytearray(4 + 0x20 * 10)
        struct.pack_into("<I", entries, 0, 10)
        for i in range(10):
            struct.pack_into("<I", entries, 4 + 0x20 * i, places["region_entry_vtable"])
        for i, rect in enumerate(titles):
            struct.pack_into("<4iii", entries, 4 + 0x20 * i + 4, *rect, 0, i)
        st.write(block, bytes(entries))
        regions = bytearray(0x60)
        struct.pack_into("<Iii", regions, 0, places["region_map_vtable"], -1, -1)
        struct.pack_into("<i", regions, 0x18, -1)
        struct.pack_into("<I", regions, 0x48, 5)
        struct.pack_into("<IiiI", regions, 0x50, block + 4, 10, len(titles), 1000)
        st.write(a + 0x58C, bytes(regions))
        if rng.randrange(4):
            t = rng.choice(titles)
            point = (rng.randrange(t[0], t[2]), rng.randrange(0, 20))
        else:
            point = (rng.choice((0, 3, x + 5, 900)), rng.choice((5, 30)))
        ctx["menu-hover"] = point
        ctx["menu-last"] = point if rng.randrange(6) == 0 else (rng.randrange(1024), rng.randrange(768))
        return a
    if base in ("menu-bar-hover-x", "menu-bar-hover-y"):
        return ctx["menu-hover"][base.endswith("y")]
    if base in ("menu-bar-last-x", "menu-bar-last-y"):
        return ctx["menu-last"][base.endswith("y")]
    if base == "sink-defaults":
        from . import engine_window_pointer
        from .ui import vtable_of
        result = engine_window_pointer.value(rng, lay, st, "pointer-defaults", edge, places, guests, ctx)
        windows = ctx["pointer-windows"]
        for w in windows:
            old = struct.unpack("<I", st.read_written(w, 4))[0]
            form = struct.unpack("<I", st.read_written(old + 0x120, 4))[0] == guests["window_is_form"]
            slots = {0x120: "window_is_form" if form else "window_not_form", 0x144: "pointer_part",
                     0x64: "thiscall3", 0x68: "thiscall3", 0x70: "thiscall2", 0x150: "thiscall4",
                     0x154: "thiscall3", 0x158: "thiscall4", 0x15C: "thiscall3"}
            st.write(w, struct.pack("<I", vtable_of(lay, st, slots, guests)))
        pick = lambda: rng.choice(windows) if windows and rng.randrange(2) else 0
        result[0x28:0x2C] = struct.pack("<I", pick())
        result[0x34:0x38] = struct.pack("<I", guests["cdecl0"] if rng.randrange(2) else 0)
        result[0x3C:0x40] = struct.pack("<I", guests["cdecl2"] if rng.randrange(2) else 0)
        result[0x40:0x44] = struct.pack("<I", guests["cdecl2"] if rng.randrange(2) else 0)
        dragged = pick() if rng.randrange(4) == 0 else 0
        result[0x54:0x58] = struct.pack("<I", rng.choice((2, 10, 13, 17)) if dragged else 0)
        result[0x58:0x5C] = struct.pack("<I", dragged)
        result[0x5C:0x64] = struct.pack("<ii", rng.randrange(0, 1024), rng.randrange(0, 768))
        return result
    if base == "sink-drag-window":
        if "sink-dragged" not in ctx:
            ctx["sink-drag-result"] = value(rng, lay, st, "sink-drag-defaults", None, places, guests, ctx)
        return ctx["sink-dragged"]
    if base in ("sink-move-defaults", "sink-drag-defaults"):
        from .ui import vtable_of
        if "sink-drag-result" in ctx:
            return ctx["sink-drag-result"]
        result = value(rng, lay, st, "sink-defaults", edge, places, guests, ctx)
        windows = ctx["pointer-windows"]
        pick = lambda: rng.choice(windows) if windows and rng.randrange(2) else 0
        result[0x28:0x2C] = struct.pack("<I", pick())
        result[0x68:0x6C] = struct.pack("<I", pick())
        always = base == "sink-drag-defaults"
        dragged = rng.choice(windows) if windows and (always or rng.randrange(4)) else 0
        hit = 0
        if dragged:
            flags, style = struct.unpack("<II", st.read_written(dragged + 0x9C, 8))
            framed = bool(style & 2)
            hit = rng.choice((2, 10, 11, 12, 13, 14, 15, 16, 17)) if framed and flags & 0x400 else 2
            st.write(dragged + 0x1A4, struct.pack("<ii", rng.randrange(0, 40), rng.randrange(0, 40)))
            companion = 0
            if framed and not flags & 0x400 and rng.randrange(3) == 0:
                companion = rng.choice([w for w in windows if w != dragged] or [0])
            st.write(dragged + 0x12C, struct.pack("<I", companion))
            root = struct.unpack("<I", st.read_written(dragged + 0xB0, 4))[0]
            old = struct.unpack("<I", st.read_written(root, 4))[0]
            form = struct.unpack("<I", st.read_written(old + 0x120, 4))[0] == guests["window_is_form"]
            slots = {0x0C: "thiscall4", 0x120: "window_is_form" if form else "window_not_form",
                     0x144: "pointer_part", 0x64: "thiscall3", 0x68: "thiscall3", 0x70: "thiscall2",
                     0x150: "thiscall4", 0x154: "thiscall3", 0x158: "thiscall4", 0x15C: "thiscall3"}
            st.write(root, struct.pack("<I", vtable_of(lay, st, slots, guests)))
        result[0x54:0x58] = struct.pack("<I", hit)
        result[0x58:0x5C] = struct.pack("<I", dragged)
        result[0x5C:0x64] = struct.pack("<ii", rng.randrange(-4, 200), rng.randrange(-4, 200))
        ctx["sink-dragged"] = dragged
        ctx["sink-drag-result"] = result
        return result
    if base in ("sink-x", "sink-y"):
        from . import engine_window_pointer
        engine_window_pointer.value(rng, lay, st, "pointer-world", None, places, guests, ctx)
        return engine_window_pointer._point(rng, st, ctx, base == "sink-y") & 0xFFFFFFFF
    if base == "sink-host":
        e = edge if edge is not None else rng.randrange(5)
        if e == 0:
            if ctx["function"] == "engine_sink_left_down":
                from . import ranges
                ranges.reached(st, "g:window_host", "a click reaches the sink from engine_start's window "
                               "(0x0056c31a) before window_set_host first sets the host (0x00609d90)")
            return 0
        data = bytearray(0x274)
        flags = (0, 0x10, 0x400, 0x410, 0x410)[e]
        border, title = rng.choice(((8, 24), (3, 35), (4, 20)))
        struct.pack_into("<II", data, 0x9C, flags, 7 if e != 1 or rng.randrange(2) else 5)
        struct.pack_into("<ii", data, 0x180, title, border)
        x, y = rng.randrange(-8, 200), rng.randrange(-8, 200)
        w, h = rng.randrange(64, 1024), rng.randrange(64, 768)
        struct.pack_into("<4i", data, 0x1BC, x, y, x + w, y + h)
        a = lay.place(0x274, 0)
        st.write(a, bytes(data))
        ctx["sink-host"] = (w, h, title, border, flags)
        return a
    if base in ("sink-hit-x", "sink-hit-y"):
        w, h, title, border, flags = ctx.get("sink-host") or (640, 480, 24, 8, 0)
        if "sink-corner" not in ctx:
            ctx["sink-corner"] = (rng.randrange(0x400), rng.randrange(0x200))
            ctx["first-results"] = list(ctx["sink-corner"])
        # The hit test's edge is half of +0x184, its caption +0x180 with
        # flag 0x10 and +0x184 otherwise.
        edge = border // 2
        caption = title if flags & 0x10 else border
        size = h if base.endswith("y") else w
        offsets = (-3, 0, 1, edge - 1, edge, size // 2, size - edge - 1, size - edge, size - 1, size + 2)
        if base.endswith("y"):
            offsets += (caption - 1, caption, caption + 1)
        return (ctx["sink-corner"][base.endswith("y")] + rng.choice(offsets)) & 0xFFFFFFFF
    if base in ("row-icon-folder", "row-icon-file", "row-icon-up"):
        from .state import Sparse
        at = places["file_browser_" + base[len("row-icon-"):] + "_icon"]
        a = drawing.value(rng, lay, st, "drawing-sprite", 2, places, guests, ctx)
        data = bytearray(st.read_written(a, 0x2C))
        obj = struct.unpack_from("<I", data, 4)[0]
        st.write(obj + 4, struct.pack("<I", at + 4))
        struct.pack_into("<iiii", data, 0x10, 16, 16, 16, 16)
        result = Sparse(0x2C)
        result[0:0x2C] = bytes(data)
        return result
    if base == "row-icon-form":
        # The list box's form, which its row draw passes (list_box_draw.cpp,
        # the row's callback): never none.
        surface = drawing.value(rng, lay, st, "drawing-surface", None, places, guests, ctx)
        a = lay.place(0x574, 0)
        data = bytearray(0x574)
        data[0x274:0x274 + 0x2B8] = st.read_written(surface, 0x2B8)
        st.write(a, bytes(data))
        return a
    if base == "file-window-open":
        # The open file window: none after its close clears it (0x004a07ce)
        # while its redraw (0x004a0690) redraws its controls (slot 0x124,
        # 0x004a0724 to 0x004a0779) before it sets it again (0x004a077f).
        if (edge if edge is not None else rng.randrange(4)) == 0:
            from . import ranges
            ranges.reached(st, "g:file_window_open", "the file window's redraw (0x004a0690) redraws its controls "
                           "before it sets it (0x004a077f), after its close cleared it (0x004a07ce)")
            return 0
        a = lay.place(4, 0)
        st.write(a, bytes(4))
        return a
    if base == "shade-path":
        # scenario_resolve's path, which both calls pass: its buffer in the
        # scenario (+0x743), in a block of its own so that the bytes around
        # it are no other object's.
        from .gen_overrides import text
        e = edge if edge is not None else rng.randrange(4)
        s = (b"Art\\Units\\Palettes\\ntp00.pcx", b"", b"C:\\Civ3\\Conquests\\Art\\x.pcx")[e] if e < 3 else \
            bytes(text(rng, rng.randrange(1, 80))).replace(b"\0", b"x")
        # The rest of the scenario's 0x4098 bytes after it, unwritten too.
        block = lay.place(0x4098 + len(s) + 1, 0)
        st.write(block + 0x743, s + b"\0")
        return block + 0x743
    if base == "shade-tables-out":
        a = lay.place(4, 0)
        made = (edge == 0) if edge is not None else rng.randrange(8) == 0
        st.write(a, struct.pack("<I", 0x20000400 if made else 0))
        return a
    if base == "shade-jgl":
        from . import flc
        from .ui import vtable_of
        e = edge if edge is not None else rng.randrange(5)
        rgb = bytearray(b"\0\0\xff" * 256)
        count = (0, 1, 7, 16, 40)[e]
        for i in rng.sample(range(256), count):
            colour = (rng.randrange(256), rng.randrange(256), rng.randrange(256))
            rgb[3 * i:3 * i + 3] = bytes(colour if colour != (0, 0, 255) else (0, 0, 0))
        table = lay.place(0x300, 0)
        st.write(table, bytes(rgb))
        palette = lay.place(12, 0)
        st.write(palette, struct.pack("<III", vtable_of(lay, st, {0x10: "shade_entries"}, guests), 0, table))
        st.write(flc.FLC_WORLD_MARK, struct.pack("<II", flc.FLC_WORLD_MAGIC, palette))
        jgl = lay.place(8, 0)
        st.write(jgl, struct.pack("<II", vtable_of(lay, st, {0xB4: "shade_format"}, guests), rng.choice((1, 2))))
        return jgl
    if base in ("control-grid-input", "control-grid-input-v", "control-grid-input-vpart"):
        from . import engine_control_parts as parts
        obj = _grid_input(rng, lay, st, edge, places, guests, ctx)
        return obj + {"control-grid-input": 0xE0, "control-grid-input-v": parts.GRID_FORM,
                      "control-grid-input-vpart": parts.GRID_PART}[base]
    if base in ("control-grid-x", "control-grid-y"):
        return ctx["control-grid-point"][base.endswith("y")] & 0xFFFFFFFF
    if base == "browser-layout":
        # The file window's (0x004a0246..0x004a0348), its buttons laid out
        # by the widths of their images (0x00b3e220, 0x00b3e8f0).
        ok, cancel = rng.randrange(40, 121), rng.randrange(40, 121)
        a = lay.place(0x44, 0)
        st.write(a, struct.pack("<17I", 0x80020, 0xE, 0x2A, 0x13F, 0x14A, 0x11, 0x14C, 0x13D, 0x160,
                                0x110, 0x16A, ok + 0x110, 0x184, ok + 0x116, 0x16A, cancel + ok + 0x116, 0x184))
        if rng.randrange(2):
            ctx["first-results"] = [0] * rng.randrange(2, 14)
        return a
    if base == "browser-jgl":
        drawing.value(rng, lay, st, "drawing-jgl", None, places, guests, ctx)
        data = bytearray(st.read_written(ctx["drawing"]["jgl"], 16)) + bytes(8)
        slots = {0x24: "browser_instance", 0x78: "drawing_new_palette", 0x80: "drawing_new_sprite", 0x90: "drawing_ok1",
                 0x94: "drawing_destroy_sprite", 0x9C: "drawing_ok3", 0xA0: "drawing_get_scale", 0xB8: "drawing_ok0",
                 0xBC: "drawing_ok0", 0xC0: "drawing_ok2", 0xC4: "drawing_ok0"}
        struct.pack_into("<I", data, 0, drawing.table(lay, st, guests, slots))
        jgl = lay.place(24, 0)
        st.write(jgl, bytes(data))
        return jgl
    if base == "control-grid-key":
        return GRID_KEYS[edge] if edge is not None else rng.choice(GRID_KEYS)
    raise ValueError(base)


def callbacks():
    from .gen_overrides import Guest
    from . import answers
    return {
        # jgl's module instance (slot 0x24), the game's, which it holds as
        # it is made.
        "browser_instance": Guest(0, ("mov eax, 0x400000", "ret"), this=True),
        # jgl's pixel format (slot 0xb4): the run's, which the jgl object of
        # shade-jgl holds at +4.
        "shade_format": Guest(0, ("mov eax, dword ptr [ecx+4]", "ret"), this=True,
                              returns=answers.one_of(1, 2, why="jgl's pixel format: 1 for RGB565, 2 for 555")),
        # A jgl palette's entries (slot 0x10: buffer, first, count): `count`
        # of its RGB triples from `first`, which the palette holds at +8.
        "shade_entries": Guest(3, ("push esi", "push edi", "mov esi, dword ptr [ecx+8]", "mov eax, dword ptr [esp+16]",
                                   "lea eax, [eax+eax*2]", "add esi, eax", "mov edi, dword ptr [esp+12]",
                                   "mov ecx, dword ptr [esp+20]", "lea ecx, [ecx+ecx*2]", "rep movsb", "pop edi",
                                   "pop esi", "ret 12"), this=True),
    }
