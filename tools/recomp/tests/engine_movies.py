"""Short, valid Bink streams and buffers for the engine's movie loop."""
from __future__ import annotations
import struct
from . import answers, drawing
from .harness import DATA

KINDS={n:4 for n in ("engine-movie-memory","engine-movie-player","engine-movie-live")}
ORDER=list(KINDS)
GUESTS={n:drawing.GUESTS["drawing-surface"] for n in KINDS}
WORLD_MARK,WORLD_PTR=DATA+0x160,DATA+0x164
MAGIC=0x4d4f5649


def value(rng,lay,st,base,edge,places,guests,ctx):
    drawing.world(rng,lay,st,guests,places,ctx)
    if base=="engine-movie-memory":
        a=lay.place(0x1c,0);st.write(a,rng.randbytes(0x1c));return a
    if base in ("engine-movie-player","engine-movie-live"):
        m=lay.place(0x400,0)
        data=bytearray(0x400)
        frames=rng.choice((1,2,3))
        struct.pack_into("<IIII",data,0,8,8,frames,rng.randrange(1,frames+1))
        struct.pack_into("<I",data,0x1c,int(edge==2))
        st.write(m,data)
        b=lay.place(0x100,0)
        pixels=lay.place(8*8*4,0);st.write(pixels,rng.randbytes(8*8*4))
        data=bytearray(0x100)
        struct.pack_into("<IIIIIII",data,0,8,8,8,8,3,pixels,8*4)
        st.write(b,data)
        world=lay.place(28,0)
        st.write(world,struct.pack("<IIIIIII",MAGIC,m if edge!=0 else 0,b if edge!=1 else 0,
                                   rng.randrange(3),rng.randrange(2),rng.randrange(2),0))
        st.write(WORLD_MARK,struct.pack("<II",MAGIC,world))
        a=lay.place(0x1c,0)
        opened = base == "engine-movie-live" or rng.randrange(3) != 0
        buffered = base == "engine-movie-live" or opened and rng.randrange(2) != 0
        st.write(a,struct.pack("<IIIIiiI",0,m if opened else 0,b if buffered else 0,
                              0 if edge==3 and base != "engine-movie-live" else 0x100,0,0,0))
        return a
    raise ValueError(base)


def imports():
    from .gen_overrides import Guest
    zero=answers.one_of(0,why="the movie operation has no result")
    boolean=answers.one_of(0,1,why="the movie operation's success flag")
    pointer=answers.pointer(null=True,why="the opened movie or movie buffer, or failure")
    out={}
    for name,n in (("BinkSetIOSize",1),("BinkSetSoundSystem",2),("BinkOpenDirectSound",1),("BinkClose",1),
                   ("BinkBufferClose",1),("BinkDoFrame",1),("BinkCopyToBuffer",7),("BinkBufferBlit",3)):
        out[f"_{name}@{n*4}"]=Guest(n,("xor eax, eax",f"ret {n*4}"),returns=zero)
    out["_BinkOpen@8"]=Guest(2,(f"mov ecx, dword ptr [{WORLD_PTR:#x}]","mov eax, dword ptr [ecx+4]","ret 8"),returns=pointer)
    out["_BinkBufferOpen@16"]=Guest(4,(f"mov ecx, dword ptr [{WORLD_PTR:#x}]","mov eax, dword ptr [ecx+8]","ret 16"),returns=pointer)
    out["_BinkBufferLock@4"]=Guest(1,(f"mov ecx, dword ptr [{WORLD_PTR:#x}]","mov eax, dword ptr [ecx+20]","ret 4"),returns=boolean)
    for name,n in (("BinkBufferSetOffset",3),("BinkBufferUnlock",1)):
        out[f"_{name}@{n*4}"]=Guest(n,("mov eax, 1",f"ret {n*4}"),returns=boolean)
    out["_BinkWait@4"]=Guest(1,(f"mov ecx, dword ptr [{WORLD_PTR:#x}]","cmp dword ptr [ecx+12], 0","je 1f",
                                    "dec dword ptr [ecx+12]","mov eax, 1","ret 4",
                                    "1:","xor eax, eax","ret 4"),returns=boolean)
    out["_BinkNextFrame@4"]=Guest(1,("mov ecx, dword ptr [esp+4]","mov eax, dword ptr [ecx+0xc]",
                                         "cmp eax, dword ptr [ecx+8]","jb 1f","xor eax, eax","1:",
                                         "inc eax","mov dword ptr [ecx+0xc], eax","xor eax, eax","ret 4"),returns=zero)
    out["_BinkGetRects@8"]=Guest(2,("mov eax, 1","ret 8"),returns=boolean)
    out["ShowCursor"]=Guest(1,("xor eax, eax","ret 4"),returns=answers.span(-(1<<31),(1<<31)-1,
                                                                                 why="the cursor display counter"))
    return out


def stubs():
    from .gen_overrides import Guest
    keyboard=(f"cmp dword ptr [{WORLD_MARK:#x}], {MAGIC:#x}","jne 1f",
              f"mov eax, dword ptr [{WORLD_PTR:#x}]","cmp dword ptr [eax+16], 0",
              "je 1f","mov byte ptr [{key_swallowed}], 0","1:","ret")
    return {"pump_keyboard":Guest(0,keyboard,game=True),"pump_mouse":Guest(0,("ret",),game=True)}
