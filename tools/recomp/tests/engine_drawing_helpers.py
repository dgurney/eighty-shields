"""Bounded buffers for drawing helpers; the signed counts include no-write cases."""
from __future__ import annotations
import struct
KINDS={n:4 for n in ("drawing-number", "drawing-swap-first", "drawing-swap-second", "drawing-search-first",
                    "drawing-search-last", "drawing-fill-destination", "drawing-fill-count", "drawing-hook-defaults")}
ORDER=list(KINDS)
GUESTS={n:() for n in KINDS}


def value(rng,lay,st,base,edge,places,guests,ctx):
    if base=="drawing-hook-defaults":
        from .state import Sparse
        result=Sparse(0x98)
        # The defaults are borrowed notification objects; this copy never calls them.
        obj=lay.place(4,0);st.write(obj,bytes(4))
        result[0:0x98]=b"".join(struct.pack("<I",rng.choice((0,obj))) for _ in range(38))
        return result
    if base=="drawing-number":
        texts=[b"",b"0",b"1",b"-1",b"0B101010",b"0b1111111111111111111111111111111111111",b"0Xff42",
               b"0x123456789ABCDEF0",b"0D-123",b"0d9999999999999999999999999",b"0-42",b"0+42",b"  -24tail",
               b"0q15",b"012345",b"0x",b"0B12",b"abc",b"abcdef",b"101010",b"12345",b"\xe9"]
        text=texts[(edge or 0)%len(texts)] if edge is not None else rng.choice(texts)
        a=lay.place(len(text)+1,0);st.write(a,text+b"\0");return a
    if base=="drawing-swap-first":
        # The sole caller swaps its two distinct adjacent argument slots.
        a=lay.place(8,0);st.write(a,rng.randbytes(8));ctx["drawing_swap"]=(a,a+4);return a
    if base=="drawing-swap-second":return ctx["drawing_swap"][1]
    if base=="drawing-search-first":
        text=rng.choice((b"a",b"abc",b"a b c",b"[[tag]]",b"a====b",b" a "))
        a=lay.place(len(text)+1,0);st.write(a,text+b"\0")
        ctx["drawing_search"]=(a,a+len(text));return 0 if edge==0 else a
    if base=="drawing-search-last":return 0 if edge==0 else ctx["drawing_search"][1]
    if base=="drawing-fill-destination":
        a=lay.place(256,0);st.write(a,rng.randbytes(256))
        ctx["drawing_fill_count"]=rng.choice((0,1,2,3,4,7,8,31,32,63,64,0x80000000,0x80000001,0xffffffff))
        return a
    if base=="drawing-fill-count":return ctx["drawing_fill_count"]
    raise ValueError(base)
