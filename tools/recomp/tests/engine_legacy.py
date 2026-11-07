"""Kinds for the engine's leftovers that its other modules do not cover: the
debug window (civ3/engine/debug_window.cpp, docs/re/engine-legacy.md).

- debug-window: the static debug window (0x00cccbd8) as the process's exit
  finds it: its form as engine-form's (engine_windows.py), its font made or
  not (a jgl font of `jgl`'s), the dword its reset clears, and its timer
  stopped, as closing the window leaves it.
- debug-window-surface: the same, by its surface's place (+0x274), which
  the surface's deleting destructor is called with.
- debug-window-in-place (a global): the same, at the static's own address.
- file-window-title (a global): the file window's title, a heap block or
  none, and jackal.txt's #FILEWIN section that the global text reader's
  stub reads (gen_overrides.TEXT_LINES): a title, an empty line, a long
  one, or no line.
- paragraph-list: a name list of paragraphs as the popups' script leaves
  them: none to six nodes, each item's name a text of the markup's and its
  unknown_8 a kind of 0 to 3, the cursor on any.
- dropdown-surface: a surface (0x2b8 bytes) as the text drawing adds its
  drop-downs' spots: none to 21 added since its spots were reset, the
  first 20 of them in its region map (+0x254, as engine-regions' maps), the
  count (+0x2b4) going on past them.
- frame-parts: a frame's ten parts (civ3/engine/frame_draw.cpp): each
  corner and edge a drawing sprite or none, the pattern a drawing surface
  or none, and its mask argument.
- frame-rect: the rectangle a frame is drawn around, of 0 to 64 pixels
  each way (a frame's own parts are 8 by 8).
- mapped-file-closed: a heap mapped file as it is deleted: closed, its view
  and mapping none and its handle INVALID_HANDLE_VALUE, its size the last
  file's or 0.
- progress-window: the map generation's progress window as it is opened
  and stepped (civ3/engine/progress_window.cpp): its form's window bytes
  (none of its flags), a text surface's in place of its own, a frame of
  sprites or none, a label or none, 1 to 8 steps of up to that many done,
  the scale of its bar's area over them, and colours.
- progress-window-surface: the same, by its surface's place (+0x274).
- capture-surface: an 8-bit surface of 128 by 160 pixels for the sprite
  captures, its jgl surface's slots drawing.py's: its pixels transparent
  (0xff, or of the ranged capture's 239 to 255) all over, none, at bordered
  edges of any width around an opaque middle, or scattered; or without a
  jgl surface. (A jgl surface always has its pixels: drawing.py's lock.)
- menu-bar-window: the menu bar's window: its close and redraw slots
  callbacks, a callback for its choices or none, a menu of its up to four
  open or none (-1), its flags, and its parent with a sound hook, without
  one, or none.
- sink-screen, sink-window, sink-captured (globals): what the event sink's
  globals point to: the screen object (its slot 0xc), the window that
  takes input (its key and character slots), the window that holds the
  mouse (window_capture is a stub); or none.
- paragraph-surface: a text-flow surface (engine_surface_text.py's) whose
  paragraph hook is none or a callback of (id, kind).
"""


from __future__ import annotations

import random
import struct

from . import ranges

PARAGRAPHS = (b"", b"ordinary words and spaces", b"{bold} [italic]", b"$LINK<label=target>",
              b"a longer paragraph of several words that wraps across more than one line", b"x")
TITLES = [b"Select a File", b"", b"T" * 0x1FE]
KINDS = {"debug-window": 4, "debug-window-surface": 4, "debug-window-in-place": 4, "file-window-title": 4,
         "paragraph-list": 6, "paragraph-surface": 4, "dropdown-surface": 6, "frame-parts": 6, "frame-rect": 4,
         "mapped-file-closed": 2, "progress-window": 6, "progress-window-surface": 2,
         "capture-surface": 6, "menu-bar-window": 6, "sink-screen": 2, "sink-window": 2, "sink-captured": 2,
         "sink-root": 2, "sink-after-key-hook": 2, "sink-hovered": 2, "sink-hovered2": 2, "file-window-title-held": 2,
         "sink-paint-rect": 1}
ORDER = list(KINDS)
GUESTS = {k: (("thiscall0", None), ("thiscall1", None), ("window_detach_bar", None)) for k in KINDS if k.startswith("debug")}
from . import engine_surface_text as _surface_text  # noqa: E402
GUESTS["paragraph-surface"] = _surface_text.GUESTS["drawing-flow-surface"] + (("cdecl2", None),)
GUESTS["frame-parts"] = _surface_text.GUESTS["drawing-flow-surface"]
GUESTS["capture-surface"] = _surface_text.GUESTS["drawing-flow-surface"]
GUESTS["menu-bar-window"] = (("thiscall0", None), ("cdecl1", None))
GUESTS["sink-screen"] = (("thiscall4", None),)
GUESTS["sink-window"] = GUESTS["sink-root"] = (("thiscall1", None), ("thiscall2", None))
GUESTS["sink-after-key-hook"] = (("cdecl0", None),)
GUESTS["progress-window"] = GUESTS["progress-window-surface"] = (_surface_text.GUESTS["drawing-flow-surface"]
                                                                   + (("thiscall0", None), ("thiscall1", None)))

SIZE, FONT, PENDING, TIMER = 0x5C8, 0x574, 0x594, 0x598


def value(rng: random.Random, lay, st, base: str, edge: int | None, places: dict[str, int], guests: dict[str, int],
          ctx: dict):
    from .ui import vtable_of
    if base == "paragraph-list":
        from . import scenario_list
        n = [0, 1, 2, 3, 5, 6][edge] if edge is not None else rng.randrange(7)
        b = scenario_list.constructed(rng, places)
        if n:
            at = [lay.place(scenario_list.NODE_SIZE, 0) for _ in range(n)]
            for k in range(n):
                item = lay.place(scenario_list.ITEM_SIZE, 0)
                text = scenario_list.string(rng, lay, st, rng.choice(PARAGRAPHS))
                st.write(item, struct.pack("<6I", places["name_item_vbtable"], text, rng.randrange(4),
                                           rng.getrandbits(32), places["name_item_vtable"], 0))
                st.write(at[k], struct.pack("<7I", places["name_node_vbtable"], rng.randrange(100), item,
                                            at[(k + 1) % n], at[k - 1], places["name_node_vtable"], 0))
            k = rng.randrange(n)
            struct.pack_into("<IIii", b, scenario_list.L_FIRST, at[0], at[k], n, k)
        else:
            struct.pack_into("<I", b, scenario_list.L_CURSOR, 0)
        a = lay.place(len(b), 0)
        st.write(a, bytes(b))
        return a
    if base in ("progress-window", "progress-window-surface"):
        from . import engine_surface_text
        e = edge if edge is not None else rng.randrange(6)
        surface = engine_surface_text.value(rng, lay, st, "drawing-text-surface", None, places, guests, ctx)
        data = bytearray(0x628)
        struct.pack_into("<I", data, 0, places["progress_window_vtable"])
        data[0x274:0x274 + 0x2B8] = st.read_written(surface, 0x2B8)
        # Its hooks none, as the surface's own code leaves them, and its
        # fonts, which the text surface's writes after the surface's own.
        data[0x274 + 0x0C:0x274 + 0x14] = bytes(8)
        from . import engine_fonts
        for i in range(4):
            struct.pack_into("<I", data, 0x274 + 0x5C + 4 * i,
                             engine_fonts.font(rng, lay, st, guests, force_live=True))
        if e in (1, 3):
            data[0x574:0x578] = struct.pack("<I", value(rng, lay, st, "frame-parts", None, places, guests, ctx))
        label = b"" if e in (0, 1, 4) else rng.choice((b"Generating map", b"Placing civilizations"))
        data[0x578:0x578 + len(label)] = label
        steps = rng.randrange(1, 9)
        done = rng.randrange(steps + 1)
        left, top = rng.randrange(0, 8), rng.randrange(0, 8)
        width = rng.randrange(8, 300)
        scale = width / steps
        struct.pack_into("<d", data, 0x5F8, scale)
        struct.pack_into("<iIiIIi", data, 0x600, done, rng.getrandbits(32), int(done * scale), rng.getrandbits(32),
                         rng.getrandbits(32), steps)
        struct.pack_into("<4i", data, 0x618, left, top, left + width, top + rng.randrange(8, 30))
        a = lay.place(0x628, 0)
        st.write(a, bytes(data))
        return a + (0x274 if base == "progress-window-surface" else 0)
    if base in ("sink-screen", "sink-window", "sink-captured"):
        if (edge if edge is not None else rng.randrange(4)) == 0:
            if base == "sink-window" and ctx["function"] == "engine_sink_char":
                ranges.reached(st, "g:engine_input_last", "the key before the character found no window to take "
                               "it (engine_input_target, as engine_sink_key's games have it none)")
            return 0
        if base == "sink-captured":
            ranges.reached(st, "g:window_captured", "window_capture (0x006033e0) holds a window while a button is "
                           "down, when the game can lose or regain the focus (WM_ACTIVATE, hle/src/user32.cpp)")
        if base == "sink-screen":
            ranges.reached(st, "g:engine_screen", "window_set_host (0x00609d90) sets it and then resizes the window "
                           "to the host's rectangle (SetWindowPos), whose WM_SIZE comes after")
        slots = {"sink-screen": {0x0C: "thiscall4"}, "sink-window": {0x148: "thiscall2", 0x14C: "thiscall1"},
                 "sink-captured": {}}[base]
        a = lay.place(0x274, 0)
        st.write(a, struct.pack("<I", vtable_of(lay, st, slots, guests) if slots else 0))
        if base == "sink-window":
            # The focused window's input target (+0xb0), which takes the
            # input where it is shown (window_shown, a stub): itself, another
            # window or none.
            target = rng.choice((a, a, 0))
            if target and rng.randrange(2):
                target = lay.place(0x274, 0)
                st.write(target, struct.pack("<I", vtable_of(lay, st, slots, guests)))
            st.write(a + 0xB0, struct.pack("<I", target))
        return a
    if base == "menu-bar-window":
        e = edge if edge is not None else rng.randrange(6)
        data = bytearray(0x650)
        struct.pack_into("<I", data, 0, vtable_of(lay, st, {0x08: "thiscall0", 0x124: "thiscall0"}, guests))
        menus = rng.randrange(1, 3)
        for k in range(menus):
            struct.pack_into("<I", data, 0x5FC + 0x14 * k, lay.place(4, 0))
            st.write(struct.unpack_from("<I", data, 0x5FC + 0x14 * k)[0],
                     struct.pack("<I", vtable_of(lay, st, {0x08: "thiscall0"}, guests)))
        struct.pack_into("<i", data, 0x584, -1 if e == 0 else rng.randrange(menus))
        struct.pack_into("<I", data, 0x588, rng.choice((0, 4, rng.getrandbits(32))))
        struct.pack_into("<I", data, 0x574, 0 if e == 1 else guests["cdecl1"])
        parent = 0
        if e != 2:
            parent = lay.place(0x274, 0)
            hook = 0
            if e != 3:
                hook = lay.place(4, 0)
                st.write(hook, struct.pack("<I", vtable_of(lay, st, {0x1C: "thiscall0"}, guests)))
            st.write(parent + 0x8C, struct.pack("<I", hook))
        struct.pack_into("<I", data, 0x130, parent)
        a = lay.place(0x650, 0)
        st.write(a, bytes(data))
        return a
    if base == "capture-surface":
        from . import drawing
        e = edge if edge is not None else rng.randrange(6)
        width, height = 128, 160
        # 0xff, and in the scattered variant now and then another of the
        # ranged capture's.
        transparent = lambda: rng.choice((0xFF, rng.randrange(239, 256))) if e == 3 else 0xFF
        opaque = lambda: rng.randrange(0, 239)
        pixels = bytearray(opaque() for _ in range(width * height))
        if e == 0:
            pixels = bytearray(transparent() for _ in range(width * height))
        elif e in (2, 5):
            left, right, top, bottom = (rng.choice((0, 1, 3, 8, 40)) for _ in range(4))
            for y in range(height):
                for x in range(width):
                    if x < left or x >= width - right or y < top or y >= height - bottom:
                        pixels[y * width + x] = transparent()
        elif e == 3:
            for k in range(width * height):
                if rng.randrange(4):
                    pixels[k] = transparent()
        at = lay.place(width * height, 0)
        st.write(at, bytes(pixels))
        slots = {0x10: "drawing_pixels", 0x14: "drawing_pixel8", 0x24: "drawing_ok1", 0xd8: "drawing_width",
                 0xdc: "drawing_height", 0xe0: "drawing_pitch", 0xe4: "drawing_format", 0xe8: "drawing_ok0"}
        fmt = lay.place(8, 0)
        st.write(fmt, struct.pack("<II", 8, 0))
        jgl = lay.place(0x24, 0)
        st.write(jgl, struct.pack("<9I", drawing.table(lay, st, guests, slots), 0, 0, width, height, width, fmt, 0, at))
        data = bytearray(0x2B8)
        struct.pack_into("<I", data, 4, 0 if e == 4 else jgl)
        a = lay.place(0x2B8, 0)
        st.write(a, bytes(data))
        return a
    if base == "mapped-file-closed":
        a = lay.place(0x14, 0)
        st.write(a, struct.pack("<5I", places["mapped_file_vtable"], 0, 0xFFFFFFFF, 0,
                                rng.choice((0, 0x80, 0x12345)) if edge != 0 else 0))
        return a
    if base == "frame-parts":
        from . import drawing
        e = edge if edge is not None else rng.randrange(6)
        parts = []
        for k in range(8):
            whole = e == 0 or e == 1 and k < 4 or e == 2 and k >= 4 or e >= 3 and rng.randrange(2)
            parts.append(drawing.value(rng, lay, st, "drawing-sprite", 2, places, guests, ctx) if whole else 0)
        pattern = drawing.value(rng, lay, st, "drawing-surface", None, places, guests, ctx) \
            if e in (0, 4) or e == 5 and rng.randrange(2) else 0
        a = lay.place(0x28, 0)
        st.write(a, struct.pack("<10I", *parts, pattern, rng.randrange(9)))
        return a
    if base == "frame-rect":
        left, top = rng.randrange(-8, 40), rng.randrange(-8, 40)
        a = lay.place(16, 0)
        st.write(a, struct.pack("<4i", left, top, left + rng.randrange(65), top + rng.randrange(65)))
        return a
    if base == "dropdown-surface":
        added = [0, 1, 9, 10, 20, 21][edge] if edge is not None else rng.choice((0, 1, 3, 9, 10, 15, 20, 21))
        spots = min(added, 20)
        capacity = (spots + 9) // 10 * 10
        entries = 0
        if capacity:
            block = lay.place(4 + 0x20 * capacity, 0)
            entries = block + 4
            st.write(block, struct.pack("<I", capacity))
            data = bytearray(0x20 * capacity)
            for i in range(capacity):
                struct.pack_into("<I", data, 0x20 * i, places["region_entry_vtable"])
            for i in range(spots):
                x, y = rng.randrange(-256, 1025), rng.randrange(-256, 769)
                struct.pack_into("<4iIi", data, 0x20 * i + 4, x, y, x + rng.randrange(257), y + rng.randrange(257),
                                 rng.randrange(2), rng.randrange(-1, 40))
            st.write(entries, bytes(data))
        surface = bytearray(rng.randbytes(0x2B8))
        regions = bytearray(0x60)
        struct.pack_into("<Iii", regions, 0, places["region_map_vtable"], -1, -1)
        struct.pack_into("<i", regions, 0x18, -1)
        struct.pack_into("<I", regions, 0x48, 5)
        struct.pack_into("<IiiI", regions, 0x50, entries, capacity, spots, 1000)
        surface[0x254:0x2B4] = regions
        struct.pack_into("<I", surface, 0x2B4, added)
        a = lay.place(0x2B8, 0)
        st.write(a, bytes(surface))
        return a
    if base == "paragraph-surface":
        from . import engine_surface_text
        a = engine_surface_text.value(rng, lay, st, "drawing-flow-surface", edge, places, guests, ctx)
        st.write(a + 0x10, struct.pack("<I", guests["cdecl2"] if rng.randrange(2) else 0))
        return a
    if base == "file-window-title":
        from .gen_overrides import TEXT_LEFT, TEXT_LINE_AT, TEXT_LINES
        e = edge if edge is not None else rng.randrange(4)
        lines = [] if e == 3 else [TITLES[e]]
        data = b"".join(x + b"\0" for x in lines) or b"\0"
        at = lay.place(len(data), 0)
        st.write(at, data)
        st.write(TEXT_LINES, struct.pack("<I", at))
        st.write(TEXT_LEFT, struct.pack("<I", len(lines)))
        line = lay.place(0x200, 0)
        st.write(line, b"\0")
        st.write(TEXT_LINE_AT, struct.pack("<I", line))
        # The title before: none, as engine_start's load (0x00620440, its
        # one call) runs once, before anything else sets it.
        return 0
    if base == "file-window-title-held":
        # The title engine_shutdown frees (0x006204d8): the one the start's
        # load kept, where jackal.txt has a FILEWIN line, or none.
        if (edge if edge is not None else rng.randrange(2)) == 0:
            return 0
        ranges.reached(st, "g:file_window_title", "engine_start's load (0x00620440) keeps the title of jackal.txt's "
                       "FILEWIN section, which engine_shutdown frees (0x006204d8)")
        old = lay.place(16, 0)
        st.write(old, b"Old title\0")
        return old
    if base == "sink-root":
        # The window that takes input without a focus (ui_defaults+0x98): the
        # main screen or a form (0x00607260's callers), none before the
        # first sets it, while engine_start's window (0x0056c31a) already
        # takes keys.
        if (edge if edge is not None else rng.randrange(8)) == 0:
            ranges.reached(st, "g:engine_input_root", "keys reach the sink from engine_start's window (0x0056c31a) "
                           "before the first form sets the root (0x00607260)")
            return 0
        return value(rng, lay, st, "sink-window", 1, places, guests, ctx)
    if base == "sink-after-key-hook":
        # sound_set_up's debug_trace (0x00537560), none before it runs, after
        # engine_start's window (0x0056c31a) takes keys.
        if (edge if edge is not None else rng.randrange(8)) == 0:
            ranges.reached(st, "g:engine_after_key_hook", "keys reach the sink from engine_start's window "
                           "(0x0056c31a) before sound_set_up sets the hook (0x00537560)")
            return 0
        return guests["cdecl0"]
    if base == "sink-paint-rect":
        # WM_PAINT's update rectangle: jgl's window procedure passes its
        # PAINTSTRUCT's rcPaint (docs/re/jgl.md, the event sink), never none.
        from . import engine_window_parts
        return engine_window_parts._rect(lay, st, rng.choice(engine_window_parts.SCREEN_RECTS))
    if base in ("sink-hovered", "sink-hovered2"):
        # The windows the pointer is over (0x00608a40, 0x00608bd0): none, or
        # a window when the game loses the focus (WM_ACTIVATE 0, which the
        # platform sends, hle/src/user32.cpp) with the pointer on one.
        if (edge if edge is not None else rng.randrange(2)) == 0:
            return 0
        name = "engine_hovered_window" + ("2" if base == "sink-hovered2" else "")
        ranges.reached(st, f"g:{name}", "the pointer was over a window (0x00608a40) when the game lost the focus")
        window = lay.place(0x274, 0)
        st.write(window, bytes(0x274))
        return window
    if base in GUESTS:
        e = edge if edge is not None else rng.randrange(4)
        data = bytearray(SIZE)
        # The form, as engine-form's (engine_windows.py): its two vtables and
        # its background surface or none.
        struct.pack_into("<I", data, 0, places["form_vtable"])
        struct.pack_into("<I", data, 0x274, places["form_surface_vtable"])
        if e & 1:
            background = lay.place(0x2B8, 0)
            st.write(background, bytes(0x2B8))
            st.write(background, struct.pack("<I", vtable_of(lay, st, {0x0C: "thiscall1"}, guests)))
            struct.pack_into("<I", data, 0x568, background)
        struct.pack_into("<II6i", data, FONT, places["font_vtable"], rng.getrandbits(32) | 1 if e & 2 else 0,
                         0, 0, 0, 0, 0, -1)
        struct.pack_into("<I", data, PENDING, rng.choice((0, 1)))
        struct.pack_into("<12I", data, TIMER, places["timer_vtable"], 0, 0, 0, 0, 0, 0, 0, 0, 0, 5, 0)
        if base == "debug-window-in-place":
            return [int.from_bytes(data[k:k + 4], "little") for k in range(0, SIZE, 4)]
        obj = lay.place(SIZE, 0)
        st.write(obj, bytes(data))
        return obj + (0x274 if base == "debug-window-surface" else 0)
    raise RuntimeError(base)
