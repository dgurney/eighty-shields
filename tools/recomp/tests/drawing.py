"""Reachable engine drawing objects for the overrides suite.

jgl's methods have the same interface as the real objects; their callbacks
log every argument and return the success code or geometry of that object.
The word after an engine palette's allocation is fixture bookkeeping for
its make callback, as ui.py's main-screen fixture keeps a stub's unit.
"""

from __future__ import annotations

import random
import struct

from . import answers, ranges
from .state import Sparse

KINDS = {name: 4 for name in ("drawing-surface", "drawing-surface-live", "drawing-font", "drawing-palette",
                                  "drawing-palette-memory", "drawing-jgl", "drawing-font-or-null",
                                  "drawing-palette-or-null", "drawing-quads", "drawing-rect-or-null", "drawing-line-start", "drawing-line-end", "drawing-line-across", "drawing-surface-or-null", "drawing-surface-pixels", "drawing-frame-rect", "drawing-sprite", "drawing-sprite-memory", "drawing-player", "drawing-player-memory", "drawing-flc", "drawing-flc-or-null", "drawing-list-memory", "drawing-node-memory", "drawing-item-memory", "drawing-list", "drawing-list-base", "drawing-item", "drawing-list-state", "drawing-palette-state", "drawing-sprite-state")}
KINDS["drawing-rect"] = 4
KINDS["drawing-frame-area"] = 4
KINDS["drawing-decode-target"] = 1
KINDS["drawing-lut-handle"] = 1
KINDS["drawing-alloc-list"] = 4
KINDS["drawing-surface-pixels-live"] = 4
KINDS["drawing-palette-first"] = 4
KINDS["drawing-palette-count"] = 4
ORDER = ["drawing-jgl", "drawing-palette-memory", "drawing-palette", "drawing-font", "drawing-surface",
         "drawing-surface-live", "drawing-font-or-null", "drawing-palette-or-null", "drawing-quads", "drawing-rect-or-null", "drawing-line-start", "drawing-line-end", "drawing-line-across", "drawing-surface-or-null", "drawing-surface-pixels", "drawing-frame-rect", "drawing-sprite", "drawing-sprite-memory", "drawing-player", "drawing-player-memory", "drawing-flc", "drawing-flc-or-null", "drawing-list-memory", "drawing-node-memory", "drawing-item-memory", "drawing-list", "drawing-list-base", "drawing-item", "drawing-list-state", "drawing-palette-state", "drawing-sprite-state"]
ORDER.append("drawing-rect")
ORDER.append("drawing-frame-area")
ORDER.append("drawing-decode-target")
ORDER.append("drawing-lut-handle")
ORDER.append("drawing-alloc-list")
ORDER.append("drawing-surface-pixels-live")
ORDER.extend(("drawing-palette-first", "drawing-palette-count"))

CALLBACKS = {}


def observe_rectangles(*arguments):
    """Observe the RECT payloads that jgl reads through stack arguments."""
    from .gen_overrides import LOG_HASH
    body = ("push eax", "push ecx", "push edx", "push esi", f"mov edx, dword ptr [{LOG_HASH:#x}]")
    for arg in arguments:
        body += (f"mov esi, dword ptr [esp+{20+arg*4}]", "test esi, esi", "jz 2f", "mov ecx, 4",
                 "1:", "mov eax, dword ptr [esi]", "xor edx, eax", "imul edx, edx, 0x1000193",
                 "add esi, 4", "dec ecx", "jnz 1b", "2:")
    return body + (f"mov dword ptr [{LOG_HASH:#x}], edx", "pop esi", "pop edx", "pop ecx", "pop eax")


def callbacks():
    from .gen_overrides import Guest, LOG_HASH

    zero = answers.one_of(0, why="jgl succeeds on the live fixture's objects")
    ptr = answers.pointer(why="the live jgl object or the geometry stored in the fixture")
    out = {f"drawing_ok{n}": Guest(n, ("xor eax, eax", "ret" + (f" {n * 4}" if n else "")),
                                    this=True, returns=zero) for n in range(10)}
    for name, n, args in (("clip_rect", 1, (0,)), ("stretch_rects", 3, (1, 2)),
                           ("fill_rect", 2, (0,)), ("tint_rect", 3, (0,)), ("shade_rect", 4, (0,))):
        out[f"drawing_{name}"] = Guest(n, observe_rectangles(*args) + ("xor eax, eax", f"ret {4*n}"),
                                         this=True, returns=zero)
    for name, offset in (("width", 0xc), ("height", 0x10), ("pitch", 0x14), ("ascent", 8),
                         ("font_height", 0xc), ("descent", 0x10)):
        out[f"drawing_{name}"] = Guest(0, (f"mov eax, dword ptr [ecx+{offset}]", "ret"), this=True,
                                                returns=answers.span(-(1 << 31), (1 << 31) - 1, why="jgl geometry getters return their signed object field without clamping"))
    for name, offset in (("new_palette", 4), ("format", 0x18), ("clip", 8), ("pixels", 0x20),
                         ("lut555", 4), ("lut565", 8)):
        out[f"drawing_{name}"] = Guest(1 if name == "new_palette" else 0,
                                           (f"mov eax, dword ptr [ecx+{offset}]", "ret 4" if name == "new_palette" else "ret"),
                                           this=True, returns=ptr)
    out["drawing_palette_make"] = Guest(0, ("mov eax, dword ptr [ecx+0x58]", "mov dword ptr [ecx+4], eax",
                                              "xor eax, eax", "ret"), this=True, returns=zero)
    out["drawing_get_clip"] = Guest(1, ("push esi", "push edi", "mov esi, dword ptr [ecx+8]",
                                           "mov edi, dword ptr [esp+12]", "mov eax, dword ptr [esi]",
                                           "mov dword ptr [edi], eax", "mov eax, dword ptr [esi+4]",
                                           "mov dword ptr [edi+4], eax", "mov eax, dword ptr [esi+8]",
                                           "mov dword ptr [edi+8], eax", "mov eax, dword ptr [esi+12]",
                                           "mov dword ptr [edi+12], eax", "pop edi", "pop esi", "xor eax, eax", "ret 4"),
                                       this=True, returns=zero)
    for name, shift in (("pixel8", 0), ("pixel16", 1)):
        out[f"drawing_{name}"] = Guest(2, ("mov eax, dword ptr [esp+8]", "imul eax, dword ptr [ecx+0x14]",
                                           "add eax, dword ptr [esp+4]", f"shl eax, {shift}",
                                           "add eax, dword ptr [ecx+0x20]", "ret 8"), this=True, returns=ptr)
    out["drawing_new_sprite"] = Guest(2, ("mov eax, dword ptr [ecx+8]", "add dword ptr [ecx+8], 0x24", "push edx", "mov edx, dword ptr [esp+8]",
                                          "mov dword ptr [eax+4], edx", "mov dword ptr [edx], eax", "pop edx", "ret 8"), this=True, returns=ptr)
    out["drawing_destroy_sprite"] = Guest(1, ("push edx", "mov eax, dword ptr [esp+8]", "mov edx, dword ptr [eax+4]",
                                               "mov dword ptr [edx], 0", "pop edx", "xor eax, eax", "ret 4"), this=True, returns=zero)
    out["drawing_sprite_create"] = Guest(6, ("mov eax, dword ptr [ecx+8]", "ret 24"), this=True,
                                            returns=answers.one_of(0, 3, 7, why="jgl sprite creation succeeds or fails allocation/arguments"))
    out["drawing_get_scale"] = Guest(3, ("push edx", "mov eax, dword ptr [esp+8]", "mov dword ptr [eax], 1",
                                          "mov eax, dword ptr [esp+12]", "mov dword ptr [eax], 1",
                                          "mov eax, dword ptr [esp+16]", "mov dword ptr [eax], 1",
                                          "pop edx", "xor eax, eax", "ret 12"), this=True, returns=zero)
    # Keep the transferred RGB bytes observable: the argument is a temporary
    # stack buffer, whose address alone cannot check BGR-to-RGB conversion.
    out["drawing_set_rgb"] = Guest(3, ("push esi", "push edi", "mov edi, dword ptr [ecx+12]",
                                         "mov eax, dword ptr [esp+16]", "lea eax, [eax+eax*2]", "add edi, eax",
                                         "mov esi, dword ptr [esp+12]", "mov ecx, dword ptr [esp+20]",
                                         "lea ecx, [ecx+ecx*2]", "rep movsb", "pop edi", "pop esi",
                                         "xor eax, eax", "ret 12"), this=True, returns=zero)
    out["drawing_free_palette_item"] = Guest(1, ("mov eax, dword ptr [esp+4]", "mov dword ptr [eax+4], 0", "ret 4"),
                                              this=True)
    # TextOutA (a jgl surface's slot 0xb8: x, y, text, length): the text's
    # bytes go into the log too, as a piece's address alone cannot check
    # what was drawn.
    out["drawing_text_out"] = Guest(4, ("push eax", "push ecx", "push edx", "push esi", f"mov edx, dword ptr [{LOG_HASH:#x}]",
                                        "mov esi, dword ptr [esp+28]", "mov ecx, dword ptr [esp+32]", "test ecx, ecx",
                                        "jle 2f", "1:", "movzx eax, byte ptr [esi]", "xor edx, eax",
                                        "imul edx, edx, 0x1000193", "inc esi", "dec ecx", "jnz 1b", "2:",
                                        f"mov dword ptr [{LOG_HASH:#x}], edx", "pop esi", "pop edx", "pop ecx", "pop eax",
                                        "xor eax, eax", "ret 16"), this=True, returns=zero)
    # A jgl font's width of text (its slot 0x10: text, count), as
    # engine_fonts' font_measure.
    out["drawing_font_measure"] = Guest(2, ("mov eax, dword ptr [esp+8]", "test eax, eax", "jg 1f", "xor eax, eax",
                                            "jmp 2f", "1:", "shl eax, 3", "2:", "ret 8"), this=True,
                                        returns=answers.span(-(1 << 31), (1 << 31) - 1,
                                                             why="jgl returns the signed accumulated glyph advances"))
    # jgl's IsRGB565 (its object's slot 0xb4): the screen format's flag.
    out["drawing_rgb565"] = Guest(0, ("mov eax, dword ptr [ecx+12]", "mov eax, dword ptr [eax+4]", "ret"), this=True,
                                  returns=answers.one_of(0, 1, why="jgl's screen is RGB565 (1) or RGB555 (0)"))
    return out


GUEST_NAMES = tuple([f"drawing_ok{n}" for n in range(10)] + ["drawing_width", "drawing_height", "drawing_pitch",
                      "drawing_ascent", "drawing_font_height", "drawing_descent", "drawing_new_palette",
                      "drawing_format", "drawing_clip", "drawing_pixels", "drawing_palette_make", "drawing_get_clip",
                      "drawing_lut555", "drawing_lut565", "drawing_pixel8", "drawing_pixel16", "drawing_new_sprite", "drawing_destroy_sprite", "drawing_sprite_create", "drawing_get_scale", "drawing_set_rgb",
                      "drawing_clip_rect", "drawing_stretch_rects", "drawing_fill_rect", "drawing_tint_rect", "drawing_shade_rect", "drawing_free_palette_item",
                      "drawing_text_out", "drawing_rgb565", "drawing_font_measure"])
GUESTS = {name: tuple((g, None) for g in GUEST_NAMES) for name in KINDS}


def d(value: int) -> bytes:
    return struct.pack("<I", value & 0xffffffff)


def table(lay, st, guests, slots: dict[int, str]):
    data = Sparse(max(slots) + 4)
    for offset, name in slots.items():
        data[offset:offset + 4] = d(guests[name])
    address = lay.place(len(data), 0)
    st.write(address, data)
    return address


def font(rng, lay, st, guests):
    # Its jgl font, whose slot 0x10 measures text (font_text_width_n).
    jgl = lay.place(0x24, 0)
    st.write(jgl, d(table(lay, st, guests, {0x10: "drawing_font_measure"})) + bytes(0x20))
    data = bytearray(0x20)
    live = rng.random() < .8
    struct.pack_into("<Iiiiiii", data, 4, jgl if live else 0, -1, 16 if live else 0,
                     12 if live else 0, 0, 12 if live else 0, 4 if live else 0)
    address = lay.place(len(data), 0)
    st.write(address, data)
    return address


def world(rng, lay, st, guests, places, ctx):
    if {"engine-font-table", "engine-font-delete"} & ctx.get("unit-kinds", set()):
        lay.compact = True
    if "drawing" in ctx:
        return ctx["drawing"]
    palette = lay.place(0x24, 0)
    rgb = lay.place(0x300, 0)
    st.write(rgb, rng.randbytes(0x300))
    luts = []
    for _ in range(2):
        a = lay.place(0x200, 0)
        st.write(a, b"".join(struct.pack("<H", rng.randrange(0x10000)) for _ in range(256)))
        luts.append(a)
    st.write(palette, d(table(lay, st, guests, {4: "drawing_ok0", 0xc: "drawing_ok0", 0x10: "drawing_ok3",
                                                  0x14: "drawing_set_rgb", 0x18: "drawing_lut555", 0x1c: "drawing_lut565"}))
             + d(luts[0]) + d(luts[1]) + d(rgb) + bytes(0x14))
    sprite = lay.place(0x24 * 18, 0)
    sprite_slots = {4: "drawing_sprite_create", 0xc: "drawing_ok1", 0x10: "drawing_ok1", 0x18: "drawing_ok1",
                    0x44: "drawing_ok4", 0x50: "drawing_ok6", 0x58: "drawing_ok5", 0x5c: "drawing_ok4",
                    0x74: "drawing_ok5", 0x7c: "drawing_ok5", 0x84: "drawing_ok5", 0x88: "drawing_ok9",
                    0x8c: "drawing_ok6", 0x94: "drawing_ok6"}
    sprite_vtable = table(lay, st, guests, sprite_slots)
    for i in range(18):
        st.write(sprite + i * 0x24, d(sprite_vtable) + d(0) + d(rng.choice((0, 0, 0, 3, 7))) + bytes(0x18))
    fmt = lay.place(8, 0)
    st.write(fmt, d(16) + d(1))
    jgl = lay.place(24, 0)
    st.write(jgl, d(table(lay, st, guests, {0x78: "drawing_new_palette", 0x80: "drawing_new_sprite",
                                          0x90: "drawing_ok1", 0x94: "drawing_destroy_sprite",
                                          0x9c: "drawing_ok3", 0xa0: "drawing_get_scale", 0xb4: "drawing_rgb565", 0xb8: "drawing_ok0",
                                          0xbc: "drawing_ok0", 0xc0: "drawing_ok2", 0xc4: "drawing_ok0"})) + d(palette) + d(sprite) + d(fmt))
    for name in ("palette_list_vtable", "palette_list_base_vtable"):
        st.write(places[name]+4, d(guests["drawing_free_palette_item"]))
    # CRT static constructors precede the engine's backend creation.
    startup = {"font_global_initialize", "font_global_construct", "font_global_register", "font_table_construct",
               "opengl_construct", "palette_list_construct", "palette_list_global_initialize",
               "palette_list_global_construct", "palette_list_global_register", "palette_primary_initialize",
               "palette_primary_construct", "palette_primary_register", "palette_secondary_initialize",
               "palette_secondary_construct", "palette_secondary_register", "sprite_global_initialize",
               "sprite_global_construct", "sprite_global_register"}
    st.write(places["jgl"], d(0 if ctx.get("function") in startup else jgl))
    result = {"jgl": jgl, "palette": palette, "new_sprite": sprite, "sprite_slots": sprite_slots, "format": fmt}
    ctx["drawing"] = result
    return result


def value(rng: random.Random, lay, st, base: str, edge: int | None, places: dict[str, int],
          guests: dict[str, int], ctx: dict | None = None) -> int:
    ctx = {} if ctx is None else ctx
    w = world(rng, lay, st, guests, places, ctx)
    if base == "drawing-frame-area":
        if edge == 0:
            st.write(ctx["drawing_frame_surface"] + 4, d(0))
            ranges.reached(st, "s0", "list Draw60dc05 supplies NULL instead of GetBounds when its owned Surface has no inner;60dc14 forwards that rectangle")
            return 0
        return value(rng, lay, st, "drawing-frame-rect", 2, places, guests, ctx)
    if base == "drawing-decode-target":
        return 0
    if base == "drawing-rect":
        return value(rng, lay, st, "drawing-rect-or-null", 2, places, guests, ctx)
    if base == "drawing-lut-handle":
        # The adapter forwards this backend-owned table without inspecting
        # entries; its stub observes its identity, not a pixel conversion.
        a = lay.place(4, 0)
        st.write(a, d(0))
        return a
    if base == "drawing-palette-first":
        first, count = rng.choice(((0, 255), (0, 256)))
        ctx["palette_upload_count"] = count
        return first
    if base == "drawing-palette-count":
        return ctx["palette_upload_count"]
    if base == "drawing-surface-pixels-live":
        return value(rng, lay, st, "drawing-surface-pixels", 2, places, guests, ctx)
    if base == "drawing-alloc-list":
        ctx["allocation-limit"] = 0 if edge == 0 else 0xffffffff
        return value(rng, lay, st, "drawing-list", edge, places, guests, ctx)
    if base == "drawing-flc-or-null":
        # Edge 0 is no FLC; edge 1 the FLC without frame data that
        # drawing-flc's edge 0 makes, which the null leaves no edge for.
        if edge == 0 or edge is None and rng.random() < .125:
            ranges.reached(st, "s0", "the unit art's callers of flc_player_attach (0x0040265a, 0x00402677, 0x00403023, "
                           "0x005cca26) push an entry of the art's FLC table (+0x13c) with no null check, and the "
                           "attach itself refuses a null FLC (0x005f7b7d)")
            return 0
        return value(rng, lay, st, "drawing-flc", 0 if edge == 1 else edge, places, guests, ctx)
    if base in ("drawing-font-or-null", "drawing-palette-or-null", "drawing-surface-or-null"):
        if edge == 0 or edge is None and rng.random() < .125:
            return 0
        return value(rng, lay, st, base.removesuffix("-or-null"), edge, places, guests, ctx)
    if base == "drawing-palette-state":
        data = Sparse(0x58)
        data[0:0x58] = bytes(0x58)
        data[0:4] = d(table(lay, st, guests, {0: "drawing_ok0"}))
        data[4:8] = d(w["palette"] if rng.randrange(2) else 0)
        for k in range(5):
            data[8+k*16:12+k*16] = d(-1)
        return data
    if base == "drawing-sprite-state":
        address = value(rng, lay, st, "drawing-sprite", edge, places, guests, ctx)
        data = Sparse(0x2c)
        data[0:0x2c] = st.read_written(address, 0x2c)
        return data
    if base in ("drawing-list-memory", "drawing-node-memory", "drawing-item-memory"):
        size, offset, vb = {"drawing-list-memory": (0x28, 4, "palette_list_vbtable"),
                            "drawing-node-memory": (0x1c, 0, "palette_node_vbtable"),
                            "drawing-item-memory": (0x10, 0, "palette_item_vbtable")}[base]
        address = lay.place(size, 0)
        data = bytearray(rng.randbytes(size))
        struct.pack_into("<I", data, offset, places[vb])
        st.write(address, data)
        return address
    if base == "drawing-item":
        address = lay.place(0x10, 0)
        pal = value(rng, lay, st, "drawing-palette", edge, places, guests, ctx) if rng.randrange(2) else 0
        st.write(address, d(places["palette_item_vbtable"]) + d(pal)
                 + d(table(lay, st, guests, {0: "drawing_ok1"})) + d(0))
        return address
    if base in ("drawing-list", "drawing-list-base", "drawing-list-state"):
        data = bytearray(0x28)
        struct.pack_into("<II", data, 0, table(lay, st, guests, {4: "drawing_ok1"}), places["palette_list_vbtable"])
        struct.pack_into("<I", data, 0x20, table(lay, st, guests, {0: "drawing_ok1"}))
        if base != "drawing-list-memory":
            nodes = [lay.place(0x1c, 0) for _ in range(rng.randrange(4))]
            for i, node in enumerate(nodes):
                item = value(rng, lay, st, "drawing-item", edge, places, guests, ctx)
                st.write(node, d(places["palette_node_vbtable"]) + d(0) + d(item) + d(nodes[(i+1)%len(nodes)])
                         + d(nodes[i-1]) + d(table(lay, st, guests, {0: "drawing_ok1"})) + d(0))
            struct.pack_into("<IIiii", data, 8, nodes[0] if nodes else 0, nodes[0] if nodes else 0,
                             len(nodes), 0, 0)
        if base == "drawing-list-state":
            result = Sparse(0x28)
            result[0:0x28] = data
            return result
        address = lay.place(0x28, 0)
        st.write(address, data)
        return address + 0x20 if base == "drawing-list-base" else address
    if base in ("drawing-sprite-memory", "drawing-player-memory"):
        size = 0x2c if base == "drawing-sprite-memory" else 0x44
        a = lay.place(size, 0)
        st.write(a, rng.randbytes(size))
        return a
    if base == "drawing-sprite":
        a = lay.place(0x2c, 0)
        obj = lay.place(0x24, 0)
        st.write(obj, d(table(lay, st, guests, w["sprite_slots"])) + d(a+4) + d(0) + bytes(0x18))
        name = lay.place(24, 0)
        st.write(name, b"Art\\Fixture.pcx\0" + bytes(8))
        path = name if rng.randrange(4) == 0 and edge != 2 else 0
        live = edge not in (0, 1) and not path
        size = 8 if live or path else 0
        own_palette = value(rng, lay, st, "drawing-palette", edge, places, guests, ctx) if live and rng.randrange(3) == 0 else 0
        data = struct.pack("<IIIIiiiiiiI", table(lay, st, guests, {0: "drawing_ok1"}), obj if live else 0, path, own_palette,
                           size, size, size, size, rng.randrange(2) if size else 0,
                           rng.randrange(2) if size else 0, 1)
        st.write(a, data)
        return a
    if base == "drawing-player":
        sprite = value(rng, lay, st, "drawing-sprite", edge, places, guests, ctx)
        a = lay.place(0x44, 0)
        flc = value(rng, lay, st, "drawing-flc", edge, places, guests, ctx)
        sprite_data = bytearray(st.read_written(sprite, 0x2c))
        struct.pack_into("<II", sprite_data, 8, 0, 0)
        live = bool(struct.unpack_from("<I", sprite_data, 4)[0])
        if not live:
            struct.pack_into("<iiiiii", sprite_data, 0x10, 0, 0, 0, 0, 0, 0)
        else:
            struct.pack_into("<ii", sprite_data, 0x20, 0, 0)
        cache = 0
        st.write(a, d(0) + d(flc if live else 0) + sprite_data + d(cache) + d(0) + d(0) + d(-1))
        obj = st.read_word32(sprite + 4)
        if obj:
            st.write(obj + 4, d(a + 12))
        return a
    if base == "drawing-flc":
        h = lay.place(0x80, 0)
        header = bytearray(0x80)
        struct.pack_into("<IHH", header, 0, 0x80, 0xaf12, 1)
        struct.pack_into("<HH", header, 8, 8, 8)
        struct.pack_into("<H", header, 0xc, 8)
        struct.pack_into("<I", header, 0x1a, 0xf1f1f2f2)
        struct.pack_into("<HHHHHH", header, 0x60, rng.choice((1, 8)), 1, 0, 0, 8, 8)
        st.write(h, header)
        a = lay.place(0x84, 0)
        data = bytearray(0x84)
        struct.pack_into("<I", data, 0x44, h if edge != 0 else 0)
        struct.pack_into("<I", data, 0x58, h)
        st.write(a, data)
        return a
    if base == "drawing-frame-rect":
        if edge == 0:
            return 0
        address = lay.place(16, 0)
        st.write(address, struct.pack("<iiii", 0, 0, 8, 8))
        return address
    if base == "drawing-line-start":
        return 0
    if base == "drawing-line-end":
        return 7
    if base == "drawing-line-across":
        return rng.randrange(8)
    if base == "drawing-rect-or-null":
        if edge == 0 or edge is None and rng.random() < .125:
            return 0
        address = lay.place(16, 0)
        st.write(address, struct.pack("<iiii", rng.randrange(-16, 8), rng.randrange(-16, 8),
                                      rng.randrange(8, 32), rng.randrange(8, 32)))
        return address
    if base == "drawing-quads":
        address = lay.place(0x428, 0)
        data = bytearray(rng.randbytes(0x428))
        struct.pack_into("<IiiHH", data, 0, 0x28, 8, 8, 1, 8)
        st.write(address, data)
        return address
    if base == "drawing-jgl":
        return w["jgl"]
    if base == "drawing-font":
        return font(rng, lay, st, guests)
    if base == "drawing-palette-memory":
        address = lay.place(0x58, 0)
        st.write(address, rng.randbytes(0x58))
        return address
    if base == "drawing-palette":
        data = bytearray(0x5c)
        struct.pack_into("<II", data, 0, table(lay, st, guests, {0: "drawing_palette_make"}),
                         w["palette"] if rng.random() < .75 else 0)
        for k in range(5):
            struct.pack_into("<i", data, 8 + k * 16, -1)
        struct.pack_into("<I", data, 0x58, w["palette"])
        address = lay.place(len(data), 0)
        st.write(address, data)
        return address
    if base in ("drawing-surface", "drawing-surface-live", "drawing-surface-pixels"):
        clip = lay.place(16, 0)
        st.write(clip, struct.pack("<iiii", 0, 0, 8, 8))
        fmt = lay.place(8, 0)
        st.write(fmt, d(rng.choice((8, 16, 24, 32)) if base == "drawing-surface-pixels" else rng.choice((8, 16))) + d(rng.randrange(2)))
        pixels = lay.place(0x100, 0)
        st.write(pixels, rng.randbytes(0x100))
        slots = {0x24: "drawing_ok1", 0x34: "drawing_clip_rect", 0x38: "drawing_ok8", 0x40: "drawing_stretch_rects", 0x44: "drawing_fill_rect",
                 0x48: "drawing_tint_rect", 0x54: "drawing_shade_rect", 0x58: "drawing_tint_rect", 0x5c: "drawing_fill_rect",
                 0x64: "drawing_ok6", 0x84: "drawing_ok3", 0x88: "drawing_ok4", 0x90: "drawing_ok4",
                 0xa0: "drawing_ok4", 0xa4: "drawing_ok4", 0xc8: "drawing_get_clip", 0xcc: "drawing_clip",
                 0xd4: "drawing_clip", 0xd8: "drawing_width", 0xdc: "drawing_height", 0xe0: "drawing_pitch",
                 0xe4: "drawing_format", 0xec: "drawing_ok1"}
        # The text's: its font, the system font back, its colour by index
        # and by RGB, and TextOutA.
        slots |= {0xa8: "drawing_ok1", 0xac: "drawing_ok0", 0xb0: "drawing_ok1", 0xb4: "drawing_ok3", 0xb8: "drawing_text_out"}
        slots |= {0x10: "drawing_pixels", 0x14: "drawing_pixel8", 0x1c: "drawing_pixel16"}
        w["surface_slots"] = slots
        jgl = lay.place(0x24, 0)
        st.write(jgl, d(table(lay, st, guests, slots)) + d(0) + d(clip) + d(8) + d(8) + d(8)
                 + d(fmt) + d(w["palette"]) + d(pixels))
        data = bytearray(0x2b8)
        struct.pack_into("<I", data, 4, jgl if base == "drawing-surface-live" or edge not in (0, 1) else 0)
        data[0x28] = rng.randrange(2)
        for k in range(4):
            struct.pack_into("<I", data, 0x5c + k * 4, font(rng, lay, st, guests) if k == 0 else 0)
            struct.pack_into("<i", data, 0x6c + k * 4, 0 if k == 0 else -1)
            struct.pack_into("<i", data, 0x7c + k * 4, -1)
            struct.pack_into("<i", data, 0x8c + k * 4, 2)
            struct.pack_into("<i", data, 0x9c + k * 4, 2)
        address = lay.place(len(data), 0)
        st.write(address, data)
        if ctx.get("function") == "surface_draw_frame_rect":
            ctx["drawing_frame_surface"] = address
        return address
    raise ValueError(base)


def stubs():
    """Contracts of engine helpers below the surface/sprite adapter roots."""
    from .gen_overrides import Guest, RESULT
    status = answers.one_of(0, 3, 7, 9,
        why="capture0x0062ee60/0x0062e950 succeeds, rejects arguments3 or dimensions9, or has no source pixels7")
    capture = RESULT + ("and eax, 3", "test eax, eax", "jz 1f", "cmp eax, 1", "je 2f",
                        "cmp eax, 2", "je 3f", "mov eax, 9", "jmp 1f", "2:", "mov eax, 3", "jmp 1f",
                        "3:", "mov eax, 7", "1:")
    out = {
        "sprite_capture8": Guest(7, capture + ("ret 28",), this=True, game=True, returns=status),
        "sprite_capture_scaled8": Guest(10, capture + ("ret 40",), this=True, game=True, returns=status),
        "screen_pixel_format": Guest(0, ("mov eax, dword ptr [{jgl}]", "mov eax, dword ptr [eax+12]", "ret"),
                                     game=True, returns=answers.pointer(why="jgl's selected screen format")),
        "flc_player_release": Guest(0, ("mov dword ptr [ecx+4], 0", "mov dword ptr [ecx+0x38], 0",
                                         "mov dword ptr [ecx+0x3c], 0", "mov dword ptr [ecx+0x40], -1",
                                         "mov dword ptr [ecx+0x34], 0", "mov dword ptr [ecx+0xc], 0",
                                         "mov dword ptr [ecx+0x10], 0", "mov dword ptr [ecx+0x14], 0",
                                         "mov dword ptr [ecx+0x18], 0", "mov dword ptr [ecx+0x1c], 0",
                                         "mov dword ptr [ecx+0x20], 0", "mov dword ptr [ecx+0x24], 0",
                                         "mov dword ptr [ecx+0x28], 0", "mov dword ptr [ecx+0x2c], 0", "ret"), this=True, game=True),
        "flc_player_decode": Guest(3, RESULT + ("and eax, 1", "ret 12"), this=True, game=True,
                                      returns=answers.one_of(0, 1, why="FLC frame decode success as a full-width boolean")),
        "flc_decode_frame": Guest(4, RESULT + ("and eax, 1", "ret 16"), this=True, game=True,
                                      returns=answers.one_of(0, 1, why="FLC frame decode success as a full-width boolean")),
    }
    create = ("push edx", "mov eax, dword ptr [{jgl}]", "mov edx, dword ptr [eax+8]",
              "add dword ptr [eax+8], 0x24", "mov eax, edx",
              "mov dword ptr [ecx+4], eax", "lea edx, [ecx+4]", "mov dword ptr [eax+4], edx", "cmp dword ptr [eax+8], 0", "jne 1f",
              "mov edx, dword ptr [esp+8]", "mov dword ptr [ecx+0x10], edx", "mov dword ptr [ecx+0x18], edx",
              "mov edx, dword ptr [esp+12]", "mov dword ptr [ecx+0x14], edx", "mov dword ptr [ecx+0x1c], edx",
              "mov dword ptr [ecx+0x20], 0", "mov dword ptr [ecx+0x24], 0", "1:", "mov eax, dword ptr [eax+8]", "pop edx", "ret 8")
    out["sprite_create8"] = Guest(2, create, this=True, game=True,
                                  returns=answers.one_of(0, 3, 7, why="jgl sprite creation's result"))
    construct = ("mov dword ptr [ecx], {sprite_vtable}",) + tuple(
        f"mov dword ptr [ecx+{off}], 0" for off in range(4, 0x28, 4)) + ("mov eax, ecx", "ret")
    release = ("cmp dword ptr [{jgl}], 0", "je 1f") + tuple(
        f"mov dword ptr [ecx+{off}], 0" for off in range(4, 0x28, 4)) + ("1:", "ret")
    out["sprite_construct"] = Guest(0, construct, this=True, game=True, returns=answers.this())
    out["sprite_release"] = Guest(0, release, this=True, game=True, recorded=False)
    out["palette_list_free_item"] = Guest(1, ("push edx", "mov edx, dword ptr [esp+8]",
                                              "mov dword ptr [edx+4], 0", "pop edx", "ret 4"), this=True, game=True)
    return out


def imports():
    from .gen_overrides import Guest, LOG_HASH
    body = ["push esi", "push edi", "push ebx", "mov edi, dword ptr [esp+16]",
            "mov edx, dword ptr [esp+20]", "mov ebx, dword ptr [esp+24]"]
    for offset, condition in ((0, "l"), (4, "l"), (8, "g"), (12, "g")):
        body += [f"mov eax, dword ptr [edx+{offset}]", f"mov ecx, dword ptr [ebx+{offset}]",
                 "cmp eax, ecx", f"cmov{condition} eax, ecx", f"mov dword ptr [edi+{offset}], eax"]
    body += ["mov eax, dword ptr [edi]", "cmp eax, dword ptr [edi+8]", "jge 1f",
             "mov eax, dword ptr [edi+4]", "cmp eax, dword ptr [edi+12]", "jge 1f", "mov eax, 1", "jmp 2f",
             "1:", "xor eax, eax", "mov dword ptr [edi], eax", "mov dword ptr [edi+4], eax",
             "mov dword ptr [edi+8], eax", "mov dword ptr [edi+12], eax", "2:",
             "pop ebx", "pop edi", "pop esi", "ret 12"]
    return {"IntersectRect": Guest(3, tuple(body), recorded=False,
                                    returns=answers.one_of(0, 1, why="Win32 reports a nonempty intersection"))}
