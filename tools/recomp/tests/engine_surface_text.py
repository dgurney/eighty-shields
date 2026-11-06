"""Fonts and bounded text spans passed to the surface adapters."""
from __future__ import annotations
import struct
from . import answers, drawing, engine_fonts

KINDS = {n: 4 for n in ("drawing-text-surface", "drawing-scan-text", "drawing-scan-count", "drawing-markup-surface",
                       "drawing-markup-text", "drawing-markup-length", "drawing-text-available", "drawing-text-lines",
                       "drawing-text-line-count", "drawing-flow-surface", "drawing-flow-state", "drawing-flow-buffer",
                       "drawing-flow-rect")}
ORDER = list(KINDS)
KINDS["drawing-scan-text"] = 16
GUESTS = {n: tuple((g, None) for g in drawing.GUEST_NAMES + engine_fonts.NAMES) for n in KINDS}


def value(rng, lay, st, base, edge, places, guests, ctx):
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
        return a
    if base == "drawing-text-surface":
        engine_fonts.world(rng, lay, st, guests, places, ctx)
        a = drawing.value(rng, lay, st, "drawing-surface-live", edge, places, guests, ctx)
        for i in range(4):
            font = engine_fonts.font(rng, lay, st, guests, force_live=True) if edge != 0 else 0
            st.write(a+0x5c+i*4, drawing.d(font))
        return a
    if base == "drawing-markup-text":
        texts = (b"", b"ordinary words and spaces", b"{bold} [italic]", b"$LINK<label=target>",
                 b"$DROPDOWN0choice~", b"$DROPLINK1choice~", b"literal $$ {{ [[ ]] }} ~~ end",
                 b"$DROPLINK1choice=target>~", b"$DROPLINK1choice=target>~long initialized tail",
                 b"{first [second] third} and last", b"dollar $unknown command", b"\tcolumn one\tcolumn two")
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


def stubs():
    from .gen_overrides import Guest, RESULT, LOG_HASH
    # The adapter must select the requested font before reaching the renderer.
    # The log also observes these fields, which the renderer reads indirectly.
    fonts = ("push eax", "push edx", f"mov edx, dword ptr [{LOG_HASH:#x}]")
    for i in range(3):
        fonts += (f"mov eax, dword ptr [ecx+{0x5c+i*4}]", "xor edx, eax", "imul edx, edx, 0x1000193")
    fonts += (f"mov dword ptr [{LOG_HASH:#x}], edx", "pop edx", "pop eax")
    out = {}
    for name, n in (("surface_render_text_run", 4), ("surface_text_width_n", 2),
                    ("surface_draw_text_in_rect", 3), ("surface_draw_wrapped_text", 4),
                    ("surface_draw_text_fit", 4), ("surface_draw_text_fit_in_rect", 2)):
        rectangles = drawing.observe_rectangles(1) if name.endswith("in_rect") else ()
        out[name] = Guest(n, fonts+rectangles+RESULT+(f"ret {4*n}",), this=True, game=True,
            returns=answers.span(-(1<<31), (1<<31)-1, why="the resulting signed drawing position or width"))
    return out


STUB_ENTRIES = {0x005fe8d0: "surface_render_text_run", 0x005fe590: "surface_text_width_n",
                0x005ff1f0: "surface_draw_text_in_rect", 0x005ff610: "surface_draw_wrapped_text",
                0x005ff840: "surface_draw_text_fit", 0x005ff8f0: "surface_draw_text_fit_in_rect"}
