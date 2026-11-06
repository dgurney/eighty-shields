"""The pointer's window and cursor (issue #296): the window under the pointer
found from the windows that hold it, the modal window or the roots, by a
hit test of each window's tree, and the cursor it shows
(docs/re/engine-windows.md, "The pointer").

The worlds are window trees as creation leaves them: roots and children,
plain windows and forms (whose surfaces' pixels the hit test reads, some of
them the colour key), framed (style 2) or not, drawn in their parent (flag
0x20) and clipped by its frame (0x8000), letting the pointer through (2) or
testing their pixels (0x1000000, not 0x100), of a frame of sprites
(0x10000000).
"""

from __future__ import annotations

import random
import struct

KINDS = {"pointer-world": 4, "pointer-x": 4, "pointer-y": 4, "pointer-screen": 1, "pointer-defaults": 4,
         "pointer-roots": 1, "pointer-root-count": 1, "pointer-window": 4, "pointer-window-or-null": 3,
         "pointer-coordinate": 3, "pointer-cursor-sprite": 2, "pointer-cursor-size": 1, "pointer-jgl": 1}
ORDER = list(KINDS)

KEY16 = 0xF81F  # the RGB565 colour key's pixel (color_key 0x8000f81f)


def _guests():
    from . import engine_window_parts
    return engine_window_parts._guests() + (("window_color_key", None), ("pointer_part", None), ("pointer_cursor_pos", None))


GUESTS = {k: _guests() for k in KINDS}


def _surface(rng, lay, st, guests, places, ctx):
    """One of a few surfaces of 8 by 8 pixels of 16 bits, some of them the
    colour key and some 0, which the world's windows share (the hit test
    only reads them)."""
    pool = ctx.setdefault("pointer-surfaces", [])
    if len(pool) >= 3:
        return rng.choice(pool)
    pool.append(_new_surface(rng, lay, st, guests, places, ctx))
    return pool[-1]


def _new_surface(rng, lay, st, guests, places, ctx):
    from . import drawing, engine_window_parts
    engine_window_parts.value(rng, lay, st, "window-jgl", None, places, guests, ctx)
    a = drawing.value(rng, lay, st, "drawing-surface-pixels", 3, places, guests, ctx)
    jgl = struct.unpack("<I", st.read_written(a + 4, 4))[0]
    fmt = struct.unpack("<I", st.read_written(jgl + 0x18, 4))[0]
    st.write(fmt, struct.pack("<I", 16))
    pixels = struct.unpack("<I", st.read_written(jgl + 0x20, 4))[0]
    data = bytearray(st.read_written(pixels, 0x100))
    for i in range(0, 0x80, 2):
        r = rng.randrange(4)
        if r == 0:
            struct.pack_into("<H", data, i, KEY16)
        elif r == 1:
            struct.pack_into("<H", data, i, 0)
    st.write(pixels, bytes(data))
    return a


def _cursor(rng, lay, st, guests, places, ctx):
    """One of two cursor sprites (ui_styles_init loads them, 32 by 32)."""
    from . import drawing
    pool = ctx.setdefault("pointer-cursors", [])
    if len(pool) < 2:
        sprite = drawing.value(rng, lay, st, "drawing-sprite", 2, places, guests, ctx)
        st.write(sprite + 0x18, struct.pack("<ii", 32, 32))
        pool.append(sprite)
    return rng.choice(pool)


def _window(rng, lay, st, guests, places, ctx, parent, depth):
    """A window of the tree under `parent` (none: a root) and its children."""
    from .ui import vtable_of
    form = rng.randrange(2) == 0
    size = 0x574 if form else 0x274
    a = lay.place(size, 0)
    data = bytearray(size)
    flags = rng.choice((0, 0x11, 0x411, 0x10, 0x1000000, 0x1000100, 0x10000011, 0x10000411, 2, 0x4000000))
    if parent:
        flags |= rng.choice((0, 0x20, 0x8020))
    framed = bool(flags & 0x1d)
    style = 4 | (2 if framed else 0) | (1 if rng.randrange(5) else 0)
    slots = {0x120: "window_is_form" if form else "window_not_form", 0x144: "pointer_part"}
    struct.pack_into("<I", data, 0, vtable_of(lay, st, slots, guests))
    struct.pack_into("<III", data, 0x9c, flags, style, rng.choice((0, 0, 1)))
    struct.pack_into("<I", data, 0x130, parent)
    border, title, bottom = rng.choice(((8, 24, -1), (3, 35, 3), (0, 35, 0), (1, 35, 3)))
    struct.pack_into("<iii", data, 0x180, title, border, bottom)
    x, y = rng.randrange(-16, 600), rng.randrange(-16, 500)
    w, h = rng.randrange(16, 400), rng.randrange(16, 300)
    if framed:
        top = title if flags & 0x10 else border
        bb = border if bottom == -1 else bottom
        struct.pack_into("<4i", data, 0x1bc, x, y, x + w, y + h)
        struct.pack_into("<4i", data, 0x1ac, border, top, w - border, h - bb)
    else:
        struct.pack_into("<4i", data, 0x1ac, x, y, x + w, y + h)
    for i in range(4):
        struct.pack_into("<I", data, 0x11c + 4 * i, _surface(rng, lay, st, guests, places, ctx))
    if form:
        data[0x274:0x274 + 0x2b8] = st.read_written(_surface(rng, lay, st, guests, places, ctx), 0x2b8)
        ctx["pointer-forms"] = ctx.get("pointer-forms", 0) + 1
    # Its cursor: a sprite of the cursors' array, a system cursor, or the
    # loaded cursor object at 0x214 (window_set_cursor's).
    choice = rng.randrange(4)
    if choice == 0:
        struct.pack_into("<Iii", data, 0x208, _cursor(rng, lay, st, guests, places, ctx), rng.randrange(32), rng.randrange(32))
    elif choice == 1:
        struct.pack_into("<I", data, 0x218, rng.choice((0x7f00, 0x7f01, 0x7f02, 0x7f89)))
    st.write(a, bytes(data))
    owner = a
    if parent and rng.randrange(4) == 0:
        owner = parent
    st.write(a + 0xb0, struct.pack("<I", owner))
    ctx.setdefault("pointer-windows", []).append(a)
    children = []
    if depth < 2 and len(ctx.get("pointer-windows", ())) < 8:
        for _ in range(rng.choice((0, 0, 1, 2))):
            children.append(_window(rng, lay, st, guests, places, ctx, a, depth + 1))
    if children:
        array = lay.place(40, 0)
        st.write(array, struct.pack("<10I", *children, *([0] * (10 - len(children)))))
        st.write(a + 0x224, struct.pack("<III", array, 10, len(children)))
    return a


def _point(rng, st, ctx, vertical):
    """A coordinate on the screen: anywhere, or in a root's rectangle (its
    outer one where it is framed), by its edges, in its frame or within."""
    roots = ctx.get("pointer-roots") or []
    if not roots or rng.randrange(4) == 0:
        return rng.randrange(-8, 768 if vertical else 1024)
    root = rng.choice(roots)
    framed = struct.unpack("<I", st.read_written(root + 0xa0, 4))[0] & 2
    rect = root + (0x1bc if framed else 0x1ac) + (4 if vertical else 0)
    lo, hi = struct.unpack("<ii", st.read_written(rect, 4) + st.read_written(rect + 8, 4))
    return rng.choice((lo, lo + 1, lo + 4, lo + 30, (lo + hi) // 2, hi - 2, hi - 1, rng.randrange(lo, max(hi, lo + 1))))


def _world(rng, lay, st, guests, edge, places, ctx):
    if "pointer-roots" in ctx:
        return
    # The hit test is asked of a window, so a world has one root at least.
    count = (1, 1, 2, 3)[edge] if edge is not None else rng.randrange(1, 4)
    roots = [_window(rng, lay, st, guests, places, ctx, 0, 0) for _ in range(count)]
    ctx["pointer-roots"] = roots
    ctx.setdefault("pointer-windows", [])


def value(rng: random.Random, lay, st, base: str, edge: int | None, places: dict[str, int],
          guests: dict[str, int], ctx: dict | None = None) -> int:
    from .state import Sparse
    _world(rng, lay, st, guests, edge if base == "pointer-world" else None, places, ctx)
    windows = ctx["pointer-windows"]
    if base == "pointer-world":
        return 0
    if base in ("pointer-x", "pointer-y"):
        # A caller's local: the pointer's place on the screen, often over a
        # window's frame or client area.
        a = lay.place(4, 0)
        st.write(a, struct.pack("<i", _point(rng, st, ctx, base == "pointer-y")))
        return a
    if base == "pointer-jgl":
        # jgl, whose slot 0x2c (the pointer's place, GetCursorPos and
        # ScreenToClient) writes a point on the screen.
        from . import drawing, engine_window_parts
        jgl = engine_window_parts.value(rng, lay, st, "window-jgl", None, places, guests, ctx)
        table = struct.unpack("<I", st.read_written(jgl, 4))[0]
        slots = dict(engine_window_parts.JGL_SLOTS) | {0x2c: "pointer_cursor_pos"}
        st.write(jgl, struct.pack("<I", drawing.table(lay, st, guests, slots)))
        return jgl
    if base == "pointer-coordinate":
        # The cursor update's point: jgl's (-1), or a place on the screen.
        mode = edge if edge is not None else rng.randrange(3)
        return 0xffffffff if mode == 0 else rng.randrange(-8, 1024) & 0xffffffff
    if base == "pointer-screen":
        result = Sparse(8)
        result[0:8] = struct.pack("<ii", _point(rng, st, ctx, False), _point(rng, st, ctx, True))
        return result
    if base in ("pointer-window", "pointer-window-or-null"):
        if not windows or base.endswith("null") and ((edge == 0) if edge is not None else rng.randrange(3) == 0):
            return 0
        return rng.choice(windows)
    if base == "pointer-defaults":
        # ui_defaults' windows of the pointer: the hovered ones, those that
        # hold the input (none, a window of the trees, closed or open), the
        # modal window and its companion, the frame cell.
        from . import engine_window_parts
        # The tooltips' font and colour at its start, which the cursor's
        # presentation draws a shown tooltip with.
        result = engine_window_parts.value(rng, lay, st, "window-tooltip-defaults", None, places, guests, ctx)
        mode = edge if edge is not None else rng.randrange(4)
        def pick():
            return rng.choice(windows) if windows and rng.randrange(2) else 0
        if mode == 1:
            for off in (0x78, 0x7c, 0x68, 0x6c):
                result[off:off + 4] = struct.pack("<I", pick())
        if mode == 2 and windows:
            modal = rng.choice(windows)
            result[0x8c:0x90] = struct.pack("<I", modal)
            result[0x88:0x8c] = struct.pack("<I", pick())
            result[0x90:0x94] = struct.pack("<I", 1)
        result[0x50:0x54] = struct.pack("<I", rng.randrange(2))
        result[0x84:0x88] = struct.pack("<I", 0)
        return result
    if base == "pointer-roots":
        roots = ctx["pointer-roots"]
        result = Sparse(0x200)
        result[0:0x200] = struct.pack("<128I", *roots, *([0] * (128 - len(roots))))
        return result
    if base == "pointer-root-count":
        return len(ctx["pointer-roots"])
    if base == "pointer-cursor-sprite":
        # The software cursor shown (a sprite of the cursors' array), or none.
        if (edge == 0) if edge is not None else rng.randrange(2):
            return 0
        return _cursor(rng, lay, st, guests, places, ctx)
    if base == "pointer-cursor-size":
        return 32
    raise ValueError(base)


def callbacks():
    from .gen_overrides import Guest, RESULT
    from . import answers
    parts = (0, 2, 10, 11, 12, 13, 14, 15, 16, 17)
    body = RESULT + ("test eax, 0x10", "jz 1f", "and eax, 2", "ret 8", "1:", "and eax, 7", "add eax, 10", "ret 8")
    pos = ("push edx", "mov edx, dword ptr [esp+8]") + RESULT + ("and eax, 0x3ff", "mov dword ptr [edx], eax",
                                                                 "mov edx, dword ptr [esp+12]") + RESULT + (
        "and eax, 0x2ff", "mov dword ptr [edx], eax", "pop edx", "mov eax, 1", "ret 8")
    return {
        "pointer_cursor_pos": Guest(2, pos, this=True, returns=answers.one_of(1, why="jgl's pointer place: GetCursorPos's BOOL")),
        # A window's slot 0x144 (x, y): the part of its frame at the point
        # (window_hit_frame's answers, a control's -2 and -1).
        "pointer_part": Guest(2, body, this=True,
                              returns=answers.one_of(*parts, why="slot 0x144: window_hit_frame (0x00608770) and its wrapper 0x00613860, which answers 0 or calls it")),
    }


def imports():
    from .gen_overrides import Guest
    # ShowCursor(show): the display count from 0, one step: -1 hidden, 1
    # shown, which ends the cursor update's loops after one call.
    return {"ShowCursor": Guest(1, ("mov eax, dword ptr [esp+4]", "test eax, eax", "jz 1f", "mov eax, 1", "ret 4",
                                    "1:", "or eax, -1", "ret 4"))}
