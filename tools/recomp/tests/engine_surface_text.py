"""Fonts and bounded text spans passed to the surface adapters."""
from __future__ import annotations
import struct
from . import answers, drawing, engine_fonts

SURFACE_NAMES = ("surface_no_delegate", "form_surface_delegate", "surface_text_hook")
# A drawn text's x, y, width or height (drawing-coordinate): what the text
# drawing's callers compute from a form's or window's place and size, offsets
# and measured widths, unchecked, or the constants they pass (0 to 0x400).
COORDINATE_EDGES = (0, 1, -1, 0x400, 1023, 767, -0x80000000, 0x7fffffff)
# Where a text's pointer is in what the games pass, before it: a city's name
# (cities[]+0x1e0) is the farthest in; and after it, the rest of a city
# (0x544 bytes): unwritten, no other object's.
TEXT_PAD = 0x200
TEXT_TAIL = 0x400
# The adapters the text flows call with a line's count, less than the
# text's strlen (text_flow.cpp, wrapped).
PARTIAL_COUNTS = frozenset({"surface_draw_text", "surface_draw_text_centered", "surface_draw_text_right"})


def _count_slot(function):
    """The stack input (s<n>) that takes the text's count."""
    import os
    import tomllib
    global _COUNT_SLOTS
    if _COUNT_SLOTS is None:
        path = os.path.join(os.path.dirname(__file__), "..", "..", "..", "civ3", "overrides.toml")
        with open(path, "rb") as f:
            entries = tomllib.load(f)
        _COUNT_SLOTS = {}
        for name, e in entries.items():
            args = [a for a in e.get("args", []) if not a.startswith(("ecx=", "edx=", "eax="))] \
                if isinstance(e, dict) else []
            if "drawing-text-count" in args:
                _COUNT_SLOTS[name] = f"s{args.index('drawing-text-count')}"
    return _COUNT_SLOTS.get(function)


_COUNT_SLOTS = None

KINDS = {n: 4 for n in ("drawing-text-surface", "drawing-scan-text", "drawing-scan-count", "drawing-markup-surface",
                       "drawing-markup-text", "drawing-markup-length", "drawing-text-available", "drawing-text-lines",
                       "drawing-text-line-count", "drawing-flow-surface", "drawing-flow-state", "drawing-flow-buffer",
                       "drawing-flow-rect")}
KINDS |= {"drawing-run-surface": 8, "drawing-run-lists": 4, "drawing-plain-length": 4, "drawing-run-text": 4}
# The text adapters' arguments as their callers pass them (value() below).
KINDS |= {"drawing-text": 4, "drawing-text-count": 1, "drawing-label-or-null": 2, "drawing-text-rect": 1,
          "drawing-coordinate": len(COORDINATE_EDGES)}
ORDER = list(KINDS)
# The texts before their lengths.
ORDER.remove("drawing-run-text")
ORDER.insert(ORDER.index("drawing-markup-text") + 1, "drawing-run-text")
KINDS["drawing-scan-text"] = 16
GUESTS = {n: tuple((g, None) for g in drawing.GUEST_NAMES + engine_fonts.NAMES + SURFACE_NAMES) for n in KINDS}
from . import engine_picker as _picker  # noqa: E402
GUESTS["drawing-run-lists"] = GUESTS["drawing-run-lists"] + _picker._GUESTS


def callbacks():
    from .gen_overrides import Guest, RESULT
    return {
        # The surface's slot 4, the surface it stands for: none for the
        # engine's own (0x005f9930), the form for a form's (0x00416080).
        "surface_no_delegate": Guest(0, ("xor eax, eax", "ret"), this=True,
                                     returns=answers.one_of(0, why="the engine's surface stands for no other")),
        "form_surface_delegate": Guest(0, ("lea eax, [ecx-0x274]", "ret"), this=True,
                                       returns=answers.pointer(why="a form's surface stands for its form")),
        # The surface's text hook (+0x0c), cdecl (text, x, y, length): what it
        # returns other than 0 the text drawing returns instead of drawing.
        "surface_text_hook": Guest(4, RESULT + ("ret",),
                                   returns=answers.span(-(1 << 31), (1 << 31) - 1, why="the drawn text's x, or 0 to draw it")),
    }


def spots(rng, lay, st, places, added, most, reset):
    """A surface's links' or drop-downs' spots (a table at 0x0b4 or 0x254)
    as its reset (to `reset` entries, surface_reset_links' 0x50 and
    surface_reset_dropdowns' 10) and adds leave them: up to `most` of the
    `added`, the table grown by tens past its reset's."""
    count = min(added, most)
    capacity = max(reset, (count + 9) // 10 * 10)
    entries = 0
    if capacity:
        block = lay.place(4 + 0x20 * capacity, 0)
        entries = block + 4
        st.write(block, struct.pack("<I", capacity))
        data = bytearray(0x20 * capacity)
        for i in range(capacity):
            struct.pack_into("<I", data, 0x20 * i, places["region_entry_vtable"])
        for i in range(count):
            x, y = rng.randrange(-256, 1025), rng.randrange(-256, 769)
            struct.pack_into("<4iIi", data, 0x20 * i + 4, x, y, x + rng.randrange(257), y + rng.randrange(257),
                             rng.randrange(2), rng.randrange(-1, 40))
        st.write(entries, bytes(data))
    regions = bytearray(0x60)
    struct.pack_into("<Iii", regions, 0, places["region_map_vtable"], -1, -1)
    struct.pack_into("<i", regions, 0x18, -1)
    struct.pack_into("<I", regions, 0x48, 5)
    struct.pack_into("<IiiI", regions, 0x50, entries, capacity, count, 1000)
    return bytes(regions)


def text_value(rng, lay, st, edge, ctx):
    """A text the text adapters' callers pass with its strlen, never none:
    every direct call measures it first (repne scasb), and the others pass
    a buffer or a local. It goes at the end of a block of its own, as a
    name in a record would (TEXT_PAD), so the bytes before it are no other
    object's."""
    from .gen_overrides import text
    e = edge if edge is not None else rng.randrange(6)
    s = (b"", b"Rome", bytes(text(rng, 0x100)), b"Monarchy {Bronze Working}")[e] if e < 4 else \
        bytes(text(rng, rng.randrange(1, 65))).replace(b"\0", b"x")
    s = s.replace(b"\0", b"x")
    block = lay.place(TEXT_PAD + len(s) + 1 + TEXT_TAIL, 0)
    st.write(block + TEXT_PAD, s + b"\0")
    if s:
        # The games' were all a city's or a difficulty's name; the callers'
        # others are the text buffer's (0x00cab2d8) and their own, longer
        # than a name's field.
        from . import ranges
        ranges.reached(st, block + TEXT_PAD, "the callers' texts are their buffers' (0x00cab2d8), not only names",
                       len(s) + 1)
    ctx["drawing_text_length"] = len(s)
    return block + TEXT_PAD


def value(rng, lay, st, base, edge, places, guests, ctx):
    if base == "drawing-text":
        return text_value(rng, lay, st, edge, ctx)
    if base == "drawing-text-count":
        # strlen of the text, which every caller passes (or its own count,
        # which its callers gave as strlen), or a wrapped line's count, less.
        n = ctx["drawing_text_length"]
        if n and edge is None and ctx["function"] in PARTIAL_COUNTS and rng.randrange(4) == 0:
            return rng.randrange(1, n)
        if not n and (slot := _count_slot(ctx["function"])):
            from . import ranges
            ranges.reached(st, slot, "the callers measure texts the game's files and formats give, an empty label "
                           "among them")
        return n
    if base == "drawing-label-or-null":
        # A label text_buffer_check_ptr gives: none for a pointer past the
        # text buffer.
        if edge == 0 or edge is None and rng.randrange(8) == 0:
            from . import ranges
            ranges.reached(st, "s1", "text_buffer_check_ptr (0x0060f6a0), whose result all eight callers pass, "
                           "gives none for a label past the text buffer")
            return 0
        return text_value(rng, lay, st, None, ctx)
    if base == "drawing-text-rect":
        # The callers pass a local's or an object's rectangle (lea), never
        # none.
        return drawing.value(rng, lay, st, "drawing-rect-or-null", 2, places, guests, ctx)
    if base == "drawing-coordinate":
        if edge is not None:
            return COORDINATE_EDGES[edge] & 0xffffffff
        r = rng.random()
        return (rng.randrange(-64, 1100) if r < 0.85 else rng.getrandbits(32) - (1 << 31)) & 0xffffffff
    if base in ("drawing-flow-state", "drawing-flow-buffer"):
        from .state import Sparse
        if "text_flow" not in ctx:
            used = rng.choice((0, 32))
            ctx["text_flow"] = (rng.randrange(-16, 17), rng.randrange(-16, 17), 0 if edge == 0 else rng.choice((12, 40, 64, 300)),
                                used, b"held\0" if used and edge != 0 else b"\0")
        x, y, width, used, text = ctx["text_flow"]
        if base == "drawing-flow-state":
            result = Sparse(16)
            result[0:16] = struct.pack("<iiii", x, y, width, used)
        else:
            result = Sparse(0x43c)
            result[0:len(text)] = text
        return result
    if base == "drawing-flow-rect":
        # A rectangle narrow enough for some texts to wrap, or wide.
        a = lay.place(16, 0)
        left, top = rng.randrange(-8, 200), rng.randrange(-8, 200)
        width = rng.choice((12, 40, 64, 300))
        st.write(a, struct.pack("<iiii", left, top, left + width, top + rng.choice((16, 64, 200))))
        return a
    if base == "drawing-flow-surface":
        a = value(rng, lay, st, "drawing-markup-surface", edge, places, guests, ctx)
        indent = rng.choice((0, 8))
        st.write(a+0x14, drawing.d(indent)+drawing.d(indent))
        return a
    if base == "drawing-markup-surface":
        a = value(rng, lay, st, "drawing-text-surface", edge, places, guests, ctx)
        st.write(a+0x40, drawing.d(rng.randrange(2)))
        if rng.randrange(2):
            arrow = drawing.value(rng, lay, st, "drawing-sprite", 2, places, guests, ctx)
            st.write(a+0x54, drawing.d(arrow))
        # The engine's surface's vtable as far as the drawing reads it, and
        # its spots as surface_init's reset leaves them, none added yet
        # (run_surface adds some).
        st.write(a, drawing.d(drawing.table(lay, st, guests, {0x10: "surface_no_delegate"})))
        if not ctx.pop("run-surface", False):
            st.write(a+0xb4, spots(rng, lay, st, places, 0, 0x28, 0x50))
            st.write(a+0x254, spots(rng, lay, st, places, 0, 20, 10))
        return a
    if base == "drawing-run-surface":
        return run_surface(rng, lay, st, edge, places, guests, ctx)
    if base == "drawing-run-lists":
        from .state import Sparse
        # The text's drop-down lists (text_param_lists): mostly none, or a
        # picker at the index the texts' drop-downs name (0 and 1).
        lay.compact = True
        lists = Sparse(0x50)
        lists[0:0x50] = bytes(0x50)
        for k in (0, 1):
            if rng.random() < 0.4:
                lists[8*k:8*k+4] = drawing.d(_picker.picker(rng, lay, st, None, places, guests, ctx, True))
                # Its choice's name, which picker_selected_text's stub gives.
                from .engine_text import PICKER_ANSWER
                name = lay.place(8, 0)
                st.write(name, rng.choice((b"Rome\0", b"x\0", b"Regent\0")))
                st.write(PICKER_ANSWER, drawing.d(name))
        return lists
    if base == "drawing-plain-length":
        n = ctx["markup_length"]
        return n if edge == 0 else rng.randrange(n + 1)
    if base == "drawing-text-surface":
        engine_fonts.world(rng, lay, st, guests, places, ctx)
        a = drawing.value(rng, lay, st, "drawing-surface-live", edge, places, guests, ctx)
        for i in range(4):
            font = engine_fonts.font(rng, lay, st, guests, force_live=True) if edge != 0 else 0
            st.write(a+0x5c+i*4, drawing.d(font))
        return a
    if base in ("drawing-markup-text", "drawing-run-text"):
        texts = (b"", b"ordinary words and spaces", b"{bold} [italic]", b"$LINK<label=target>",
                 b"$DROPDOWN0choice~", b"$DROPLINK1choice~", b"literal $$ {{ [[ ]] }} ~~ end",
                 b"$DROPLINK1choice=target>~", b"$DROPLINK1choice=target>~long initialized tail",
                 b"{first [second] third} and last", b"dollar $unknown command", b"\tcolumn one\tcolumn two")
        if base == "drawing-run-text":
            # Not the label whose skip at its `=` passes the text's end: the
            # original then reads on past it (docs/re/departures.md,
            # "Drop-down labels that run past the text"), and stops where the bytes after it give a
            # mark, or faults.
            texts = tuple(t for t in texts if t != b"$DROPLINK1choice=target>~")
            # Nor none: every caller draws a run of one byte or more (the
            # adapters return before a count of 0).
            texts = tuple(t for t in texts if t)
            # A link to a numbered target, as $LINKn expands one
            # (process_text_snippet).
            texts += (b"see $LINK<Bronze Working=17> first",)
        text = rng.choice(texts)
        a = lay.place(len(text)+1, 0)
        st.write(a, text+b"\0")
        ctx["markup_length"] = len(text)
        return a
    if base == "drawing-markup-length":
        return ctx["markup_length"]
    if base == "drawing-text-available":
        a = lay.place(4, 0)
        st.write(a, drawing.d(rng.choice((-1, 0, 1, 7, 8, 16, 24, 64, 320))))
        return a
    if base == "drawing-text-lines":
        a = lay.place(4*(ctx["markup_length"]+1), 0)
        st.write(a, bytes(4*(ctx["markup_length"]+1)))
        return 0 if edge == 0 else a
    if base == "drawing-text-line-count":
        a = lay.place(4, 0)
        st.write(a, drawing.d(0))
        return 0 if edge == 0 else a
    if base == "drawing-scan-text":
        texts = (b"", b"ordinary text", b"{bold} [italic]", b"$LINK<target>", b"~choice=label", b"}}]]{{[[",
                 b"[italic]", b"]closed", b"}closed", b"=link", b"a{", b"a}", b"a[", b"a]", b"a$", b"a~=")
        text = texts[edge % len(texts)] if edge is not None else rng.choice(texts)
        a = lay.place(len(text)+1, 0)
        st.write(a, text+b"\0")
        ctx["scan_length"] = len(text)
        return a
    if base == "drawing-scan-count":
        n = ctx["scan_length"]
        a = lay.place(4, 0)
        st.write(a, drawing.d(n if edge is not None else rng.randrange(n+1)))
        return a
    raise ValueError(base)


def run_surface(rng, lay, st, edge, places, guests, ctx):
    """A text surface as the text's drawing finds it: the markup surface's,
    or one of a form (its surface at 0x274, which stands for the form); the
    state the last run left (a style, a drop-down it ended at the end of,
    the drop-down's index or the constructor's -1; none in a link's tag or
    a drop-down's label, which a line's run can end in too, but whose next
    marks the texts here skip past their end), the links and drop-downs drawn since their reset, its
    styles' fonts, colours (by index, or RGB with bit 31; -1 for the first
    style's), shadows (none, 0xff, by index or RGB) and offsets, and its text
    hook or none."""
    e = edge if edge is not None else rng.randrange(8)
    lay.compact = True
    ctx["run-surface"] = True
    a = value(rng, lay, st, "drawing-markup-surface", None, places, guests, ctx)
    if e & 1:
        form = lay.place(0x274 + 0x2b8, 0)
        # The surface's bytes, with the fields the kinds under it wrote after
        # them (read_written takes a single write).
        surface = bytearray(st.read_written(a, 0x2b8))
        for k in (0x40, 0x54, 0x5c, 0x60, 0x64, 0x68):
            surface[k:k + 4] = st.read_written(a + k, 4)
        st.write(form + 0x274, bytes(surface))
        a = form + 0x274
        st.write(a, drawing.d(drawing.table(lay, st, guests, {0x10: "form_surface_delegate"})))
    st.write(a + 0x40, drawing.d(0 if e == 6 else 1))
    st.write(a + 0x30, drawing.d(rng.choice((0, 0, 1, 2, 3))))
    # A drop-down left at its end has the index of the digit its text gave
    # (the texts' are 0 and 1).
    ended = rng.randrange(4) == 0
    st.write(a + 0x50, drawing.d(2 if ended else 0))
    st.write(a + 0x44, drawing.d(rng.randrange(2) if ended else rng.choice((-1, 0, 1, rng.randrange(10)))))
    links = rng.choice((0, 0, 1, 3, 39, 40, 41))
    st.write(a + 0xb0, drawing.d(links))
    st.write(a + 0xb4, spots(rng, lay, st, places, links if rng.randrange(2) else rng.randrange(links + 1), 0x28, 0x50))
    added = rng.choice((0, 1, 9, 19, 20, 21))
    st.write(a + 0x254, spots(rng, lay, st, places, added, 20, 10))
    st.write(a + 0x2b4, drawing.d(added))
    for i in range(1, 4):
        font = engine_fonts.font(rng, lay, st, guests, force_live=True) if rng.randrange(3) else 0
        if font:
            # Its metrics, the font table's sizes': its extra height (-1
            # for its line height) and its baseline.
            st.write(font + 8, struct.pack("<ii", rng.choice((-1, -1, 0, 3)), rng.choice((16, 20, 28)))
                     + drawing.d(rng.choice((10, 12, 14, 22))))
        st.write(a + 0x5c + 4 * i, drawing.d(font))

    def colour(shadow):
        r = rng.random()
        if shadow and r < 0.3:
            return -1
        if shadow and r < 0.4:
            return 0xff
        if r < 0.7:
            return rng.choice((0, 1, 0x50, 0xff))
        return 0x80000000 | rng.randrange(0x10000)

    for i in range(4):
        st.write(a + 0x6c + 4 * i, drawing.d(-1 if i and rng.randrange(2) else colour(False)))
        st.write(a + 0x7c + 4 * i, drawing.d(colour(True)))
        st.write(a + 0x8c + 4 * i, drawing.d(rng.choice((2, 2, 1, -1, 0))))
        st.write(a + 0x9c + 4 * i, drawing.d(rng.choice((2, 2, 1, -1, 0))))
    st.write(a + 0x0c, drawing.d(guests["surface_text_hook"] if rng.random() < 0.15 else 0))
    # The jgl surface's bits, which decide whether 0xff is a shadow, and
    # jgl's screen format, by which an RGB colour is converted.
    jgl = int.from_bytes(st.read_written(a + 4, 4), "little")
    if jgl:
        fmt = int.from_bytes(st.read_written(jgl + 0x18, 4), "little")
        st.write(fmt, drawing.d(rng.choice((8, 16, 16))) + drawing.d(rng.randrange(2)))
    st.write(drawing.world(rng, lay, st, guests, places, ctx)["format"] + 4, drawing.d(rng.randrange(2)))
    return a


def stubs():
    from .gen_overrides import Guest, RESULT, LOG_HASH
    # The adapter must select the requested font before reaching the renderer.
    # The log also observes these fields, which the renderer reads indirectly.
    fonts = ("push eax", "push edx", f"mov edx, dword ptr [{LOG_HASH:#x}]")
    for i in range(3):
        fonts += (f"mov eax, dword ptr [ecx+{0x5c+i*4}]", "xor edx, eax", "imul edx, edx, 0x1000193")
    fonts += (f"mov dword ptr [{LOG_HASH:#x}], edx", "pop edx", "pop eax")
    out = {}
    for name, n in (("surface_text_width_n", 2),
                    ("surface_draw_text_in_rect", 3), ("surface_draw_wrapped_text", 4),
                    ("surface_draw_text_fit", 4), ("surface_draw_text_fit_in_rect", 2)):
        rectangles = drawing.observe_rectangles(1) if name.endswith("in_rect") else ()
        out[name] = Guest(n, fonts+rectangles+RESULT+(f"ret {4*n}",), this=True, game=True,
            returns=answers.span(-(1<<31), (1<<31)-1, why="the resulting signed drawing position or width"))
    return out


STUB_ENTRIES = {0x005fe590: "surface_text_width_n",
                0x005ff1f0: "surface_draw_text_in_rect", 0x005ff610: "surface_draw_wrapped_text",
                0x005ff840: "surface_draw_text_fit", 0x005ff8f0: "surface_draw_text_fit_in_rect"}
