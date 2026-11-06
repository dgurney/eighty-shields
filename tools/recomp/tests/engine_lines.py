"""Line-renderer objects and the selected software graphics format."""
from __future__ import annotations
import struct
from . import drawing, answers, ranges

KINDS={n:4 for n in ("engine-line-memory", "engine-line", "engine-line-surface")}
ORDER=list(KINDS)
NAMES=("line_rgb565", "line_dc")
GUESTS={n:tuple((g,None) for g in drawing.GUEST_NAMES+NAMES) for n in KINDS}


def callbacks():
    from .gen_overrides import Guest
    return {"line_rgb565": Guest(0,("mov eax, dword ptr [ecx+20]", "ret"),this=True,
                                   returns=answers.one_of(0,1,why="jgl's selected RGB555 or RGB565 format")),
            "line_dc": Guest(0,("mov eax, dword ptr [ecx+0x24]", "ret"),this=True,
                               returns=answers.span(-(1<<31),(1<<31)-1,why="an opaque DC handle, or zero when absent"))}


def value(rng,lay,st,base,edge,places,guests,ctx):
    w=drawing.world(rng,lay,st,guests,places,ctx)
    slots={0x78:"drawing_new_palette",0x80:"drawing_new_sprite",0x90:"drawing_ok1",0x94:"drawing_destroy_sprite",
           0x9c:"drawing_ok3",0xa0:"drawing_get_scale",0xb4:"line_rgb565"}
    st.write(w["jgl"],drawing.d(drawing.table(lay,st,guests,slots)))
    st.write(w["jgl"]+20,drawing.d(rng.randrange(2)))
    if base=="engine-line-memory":
        a=lay.place(0x20,0);st.write(a,rng.randbytes(0x20));return a
    if base=="engine-line":
        if ctx.get("function")=="opengl_set_color":
            ranges.reached(st,"s0","the color caller531417 selects packed8000f800 for RGB565 or80007c00 for RGB555; the platform supports both formats")
        a=lay.place(0x20,0)
        handle=rng.choice((0,0x10000))
        st.write(a,struct.pack("<IBB2xIIffff",0,1,int(bool(handle)),handle,3,
                              rng.random(),rng.random(),rng.random(),rng.random()))
        return a
    if base=="engine-line-surface":
        a=drawing.value(rng,lay,st,"drawing-surface-live",edge,places,guests,ctx)
        old=st.read_word32(a+4)
        obj=lay.place(0x28,0)
        data=bytearray(st.read_written(old,0x24))
        struct.pack_into("<I",data,0,drawing.table(lay,st,guests,w["surface_slots"]|{0x28:"line_dc"}))
        fmt=struct.unpack_from("<I",data,0x18)[0]
        st.write(fmt,drawing.d(16)+drawing.d(0))
        dc=lay.place(4,0)
        pixel_format_set=bool(st.read_written(a+0x28,1)[0])
        st.write(dc,drawing.d(rng.randrange(2) if pixel_format_set else 0))
        st.write(obj,data+drawing.d(0 if edge==0 else dc))
        st.write(a+4,drawing.d(obj))
        return a
    raise ValueError(base)


def imports():
    from .gen_overrides import Guest,RESULT
    zero=answers.one_of(0,why="the graphics state call has no result")
    boolean=answers.one_of(0,1,why="the platform operation succeeds or fails")
    out={}
    for name,n in (("glHint",2),("glEnable",1),("glDisable",1),("glBlendFunc",2),("glLineWidth",1),
                   ("glLineStipple",2),("glColor4f",4),("glMatrixMode",1),("glLoadIdentity",0),
                   ("glOrtho",12),("glBegin",1),("glVertex2i",2),("glEnd",0),("glFlush",0)):
        out[name]=Guest(n,("xor eax, eax","ret"+(f" {n*4}" if n else "")),returns=zero)
    # The existing backend supports every valid 16-bit DIB and always binds
    # a newly created context. A resize can replace a DC while the engine's
    # pixel-format flag stays set: create then returns zero for that DC.
    out["ChoosePixelFormat"]=Guest(2,("mov eax, 1","ret 8"),returns=boolean)
    out["SetPixelFormat"]=Guest(3,("mov ecx, dword ptr [esp+4]","mov dword ptr [ecx], 1",
                                   "mov eax, 1","ret 12"),returns=boolean)
    for name in ("wglMakeCurrent", "wglDeleteContext"):
        n=2 if name=="wglMakeCurrent" else 1
        out[name]=Guest(n,("mov eax, 1",f"ret {n*4}"),returns=boolean)
    out["wglCreateContext"]=Guest(1,("mov ecx, dword ptr [esp+4]","xor eax, eax",
                                     "cmp dword ptr [ecx], 0","je 1f","mov eax, 0x10000","1:","ret 4"),
                                   returns=answers.one_of(0,0x10000,why="a DC without a pixel format fails; another gets a context"))
    # Guest(12) records all twelve dwords, including bottom/top's high words;
    # the nonzero viewport makes an inverted NT projection observable.
    assert out["glOrtho"].nargs == 12
    out["GetVersionExA"]=Guest(1,("mov eax, dword ptr [esp+4]","mov dword ptr [eax+4], 5","mov eax, 1","ret 4"),
                                   recorded=False,returns=answers.one_of(1,why="the platform uses NT's DIB convention"))
    return out
