"""Font objects and tables made by the engine, with jgl method contracts."""
from __future__ import annotations
import random
import struct
from . import answers, drawing, ranges

KINDS = {name: 4 for name in ("engine-font", "engine-font-memory", "engine-font-table", "engine-font-table-memory",
                              "engine-font-width", "engine-font-delete", "engine-font-delete-flags", "engine-font-or-null", "engine-font-state", "engine-font-file", "engine-font-face", "engine-font-default-face", "engine-font-text", "engine-font-text-count")}
KINDS["engine-font-query-size"] = 8
ORDER = list(KINDS)
NAMES = ("font_new", "font_destroy", "font_measure", "font_make", "font_make_file")
GUESTS = {name: tuple((g, None) for g in drawing.GUEST_NAMES + NAMES) for name in KINDS}


def callbacks():
    from .gen_overrides import Guest
    return {
        "font_new": Guest(1, ("mov eax, dword ptr [ecx+16]", "add dword ptr [ecx+16], 0x24", "push edx",
                               "mov edx, dword ptr [esp+8]", "mov dword ptr [eax+4], edx", "mov dword ptr [edx], eax",
                               "pop edx", "ret 4"), this=True, returns=answers.pointer(why="the allocated jgl font")),
        "font_destroy": Guest(1, ("push edx", "mov eax, dword ptr [esp+8]", "mov edx, dword ptr [eax+4]",
                                   "mov dword ptr [edx], 0", "pop edx", "xor eax, eax", "ret 4"), this=True,
                               returns=answers.one_of(0, why="font destruction has completed")),
        "font_measure": Guest(2, ("mov eax, dword ptr [esp+8]", "test eax, eax", "jg 1f", "xor eax, eax", "jmp 2f",
                                   "1:", "shl eax, 3", "2:", "ret 8"), this=True,
                               returns=answers.span(-(1 << 31), (1 << 31)-1,
                                                    why="jgl returns the signed accumulated glyph advances")),
        "font_make": Guest(3, make_body(3), this=True,
                            returns=answers.one_of(0, 3, 13, why="jgl font creation returns0, null-name3, orCreateFontIndirectfailure13")),
        "font_make_file": Guest(4, make_body(4), this=True,
                                 returns=answers.one_of(0, 13, 16, 28, why="jgl file font creation returns0, argument16, GDI13, orAddFontResourcefailure28")),
    }


def make_body(n):
    result = ("mov eax, dword ptr [ecx+8]",)
    if n == 3:
        result += ("test eax, eax", "jz 3f", "mov eax, 13", "3:")
    return result + ("test eax, eax", "jnz 1f", "push edx", "mov edx, dword ptr [ecx+4]",
            "mov dword ptr [edx+4], -1", "mov dword ptr [edx+8], 16", "mov dword ptr [edx+12], 12",
            "mov dword ptr [edx+16], 0", "mov dword ptr [edx+20], 12", "mov dword ptr [edx+24], 4",
            "pop edx", "1:", f"ret {n*4}")


def font(rng, lay, st, guests, font_vtable=None, owner_vtable=None, force_live=None):
    address = lay.place(0x20, 0)
    live = rng.randrange(4) != 0 if force_live is None else force_live
    obj = lay.place(0x24, 0)
    font_vtable = font_vtable or drawing.table(lay, st, guests, {4: "font_make_file", 8: "font_make", 0x10: "font_measure"})
    owner_vtable = owner_vtable or drawing.table(lay, st, guests, {0: "drawing_ok1"})
    st.write(obj, drawing.d(font_vtable)
             + drawing.d(address+4) + drawing.d(rng.choice((0, 0, 0, 13, 28))) + bytes(0x18))
    st.write(address, struct.pack("<IIiiiiii", owner_vtable, obj if live else 0,
                                   -1, 16 if live else 0, 12 if live else 0, 0, 12 if live else 0, 4 if live else 0))
    return address


def world(rng, lay, st, guests, places, ctx, pool_count=4):
    w = drawing.world(rng, lay, st, guests, places, ctx)
    if "font_pool" in w:
        return w
    pool = lay.place(0x24*pool_count, 0)
    vt = drawing.table(lay, st, guests, {4: "font_make_file", 8: "font_make", 0x10: "font_measure"})
    result = rng.choice((0, 0, 0, 13, 28))
    for i in range(pool_count):
        st.write(pool+i*0x24, drawing.d(vt)+drawing.d(0)+drawing.d(result)+bytes(0x18))
    slots = {0x74: "font_new", 0x78: "drawing_new_palette", 0x80: "drawing_new_sprite", 0x88: "font_destroy",
             0x90: "drawing_ok1", 0x94: "drawing_destroy_sprite", 0x9c: "drawing_ok3", 0xa0: "drawing_get_scale",
             0xb4: "drawing_rgb565", 0xb8: "drawing_ok0", 0xbc: "drawing_ok0"}
    st.write(w["jgl"], drawing.d(drawing.table(lay, st, guests, slots)))
    st.write(w["jgl"]+16, drawing.d(pool))
    w["font_pool"] = pool
    return w


def value(rng: random.Random, lay, st, base: str, edge: int | None, places, guests, ctx):
    if base == "engine-font-query-size":
        ranges.reached(st, "s0", "tech chooser56c82b/56c9f0 reads its font size through read_ini_int585b00 and forwards EDI unchanged at56c837/847/857 and56c9fc/ca0c/ca1c; no clamp bounds the INI integer")
        values = (-2147483648, -1, 6, 8, 16, 24, 43, 2147483647)
        return (values[edge % len(values)] if edge is not None else rng.choice(values)) & 0xffffffff
    if base in ("engine-font-table", "engine-font-delete"):
        lay.compact = True
    world(rng, lay, st, guests, places, ctx, 320 if base == "engine-font-table" else 4)
    if base == "engine-font-text":
        text = rng.choice((b"", b"one", b"one two", b"two  spaces", b"longword followed by small words"))
        a = lay.place(len(text)+1, 0)
        st.write(a, text+b"\0")
        ctx["font_text_length"] = len(text)
        return a
    if base == "engine-font-text-count":
        length = ctx["font_text_length"]
        return length if edge is not None else rng.randrange(length+1)
    if base in ("engine-font-file", "engine-font-face", "engine-font-default-face"):
        text = {"engine-font-file": b"LSANS.TTF\0", "engine-font-face": b"Lucida Sans\0",
                "engine-font-default-face": b"Times New Roman\0"}[base]
        a = lay.place(len(text), 0)
        st.write(a, text)
        return a
    if base == "engine-font-or-null":
        if edge == 0 or edge is None and rng.randrange(8) == 0:
            # The text adapters' font (their first argument): their callers
            # pass a form's font (+0x574, +0x578) or their own argument
            # unchecked, and 0x0049f39a passes none.
            from . import ranges
            ranges.reached(st, "s0", "callers pass forms' fonts (+0x574, +0x578) and their own arguments unchecked; "
                           "0x0049f39a passes none")
            return 0
        return font(rng, lay, st, guests)
    if base == "engine-font-state":
        from .state import Sparse
        a = font(rng, lay, st, guests)
        data = st.read_written(a, 0x20)
        obj = struct.unpack_from("<I", data, 4)[0]
        if obj:
            st.write(obj+4, drawing.d(places["font_global"]+4))
        result = Sparse(0x20)
        result[0:0x20] = data
        return result
    if base in ("engine-font-memory", "engine-font-table-memory"):
        n = 0x20 if base == "engine-font-memory" else 0x18
        a = lay.place(n, 0)
        st.write(a, rng.randbytes(n))
        return a
    if base == "engine-font":
        return font(rng, lay, st, guests)
    if base == "engine-font-width":
        a = lay.place(4, 0)
        st.write(a, drawing.d(rng.choice((0, 1, 7, 8, 15, 16, 24, 100, 320))))
        return a
    if base == "engine-font-table":
        minimum, maximum, step = 6, 42, 1
        count = (maximum-minimum)//step+1
        fonts = lay.place(count*8*0x20+4, 0)
        st.write(fonts, drawing.d(count*8))
        font_vtable = drawing.table(lay, st, guests, {4: "font_make_file", 8: "font_make", 0x10: "font_measure"})
        owner_vtable = drawing.table(lay, st, guests, {0: "drawing_ok1"})
        for i in range(count*8):
            a = font(rng, lay, st, guests, font_vtable, owner_vtable, True)
            data = st.read_written(a, 0x20)
            st.write(fonts+4+i*0x20, data)
            obj = struct.unpack_from("<I", data, 4)[0]
            if obj:
                st.write(obj+4, drawing.d(fonts+4+i*0x20+4))
        a = lay.place(0x18, 0)
        st.write(a, struct.pack("<IiiiiI", 0, count, step, maximum, minimum, fonts+4 if edge != 0 else 0))
        return a
    if base == "engine-font-delete":
        flag = (edge if edge is not None else rng.randrange(4)) & 3
        ctx["font_delete_flag"] = flag
        if flag & 2:
            count = 296
            lay.compact = True
            a = lay.place(count*0x20+4, 0)
            st.write(a, drawing.d(count))
            created = rng.choice((1, count, rng.randrange(1, count+1)))
            font_vtable = drawing.table(lay, st, guests, {4: "font_make_file", 8: "font_make", 0x10: "font_measure"})
            owner_vtable = drawing.table(lay, st, guests, {0: "drawing_ok1"})
            for i in range(count):
                at = font(rng, lay, st, guests, font_vtable, owner_vtable, i < created)
                data = st.read_written(at, 0x20)
                st.write(a+4+i*0x20, data)
                obj = struct.unpack_from("<I", data, 4)[0]
                if obj:
                    st.write(obj+4, drawing.d(a+8+i*0x20))
            return a+4
        return font(rng, lay, st, guests)
    if base == "engine-font-delete-flags":
        return ctx["font_delete_flag"]
    raise ValueError(base)
