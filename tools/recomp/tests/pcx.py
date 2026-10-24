"""The overrides suite's test of the engine's PCX decoders and of its surface
(civ3/engine/pcx.cpp and surface.cpp, docs/re/engine.md, "PCX images" and
"The engine's surface"): the overrides that overrides.toml marks
`test = "pcx"`.

The decoders, the dotted lines and the surface's methods work on jgl's
object, surfaces and palettes through their methods, the PCX reader maps its
file and loads palettes of the engine's: random states of their arguments
would make none of them, so the test builds a world in the BIG region
(harness.BIG): the engine's surfaces, jgl's object, which makes and destroys
the jgl surface, and the jgl surface, whose methods are guest functions (its
creation, which sizes it, its pixels, pixel addresses, pitch, format and clip
RECT, which the world sets), a delegate of the engine's surface, palettes
with a jgl palette and its lookup tables, the engine's palette list, the
file's bytes, and stubs of the game functions that would need the rest of
the engine: the tables the surface holds, and the flc test's stubs where it
has them (shared by entry: the mapped file's constructor, the palette's
constructor and destructor), with that test's places for what they read;
operator new and delete are the other tests' stubs, which allocate from the
world's heap. The mapped file's open, hand-written, runs on the
test's own stubs of the Win32 functions it calls (import_stub_bodies), which
find the world's file by its whole name and map its bytes, or fail as the
state says. The jgl surface's unlock, which the decoders call after writing,
goes on with an FNV-1a hash of the surface's pixels in the call log, and the
jgl palette's SetRGB with one of the colours it is given, so that the pixels
and the palette are compared after every call.

Each state is a script of calls that a driver runs: the front end, the two
decoders and the four lines, the surface's constructor, destructors,
release, init and create, and the reader, and writes of dwords between
them. After each call it notes eax, of ecx and edx what the function keeps
(all of them with `frame = true`, else the parts its `keeps` lists), and
hashes of two areas, the jgl surface's fields and the engine's surface by
default. A later call
writes over an earlier one's frame, which the test compares after the last,
so most states make one call. The states are:
- every PCX of the installs (the one tested and the checkout's game_steam/
  and game_gog/), each content once, read through the reader as the game
  reads them, with each of its palette modes, into 8 bits or (as its hash
  picks) 16 bits through a delegate, of either format and pitch;
- PCX files made for the edge cases: runs of every count (0 among them),
  literal bytes, runs across the ends of lines and of the image, odd widths,
  the optional prefix, headers that are not 8-bit RLE PCX or of another
  version, bits and planes, palettes loaded at offsets that wrap around or
  are negative, the surface's creation or its pixels failing, and files cut
  short;
- the lines: horizontal and vertical, of both depths, either way round, out
  of the clip RECT, clipped, empty, outside the surface, of palette indices
  through each format's table or of pixels, and without a jgl surface;
- the surface: constructed over random bytes, destroyed and deleted with and
  without a jgl surface, its own palette and blocks of the heap, while
  surface_create is making a jgl surface or not; init's flags, kinds and
  failures; create through init or a delegate;
- the reader: each palette mode and flags beyond them, with a palette given
  or not, the surface's own palette made, kept or deleted, its allocation
  failing, the palette list empty or not; names with and without a dot, a
  dot first or in a folder, none; the file missing, its mapping or view
  failing, the decoder failing; files read one after another into the same
  surface, and into one without a jgl surface.
"""

from __future__ import annotations

import hashlib
import os
import random
import struct
import types
from dataclasses import dataclass, field

from .. import registers
from . import flc, templates as T
from .flc import W_DATA, W_HANDLE, W_OPEN, W_SIZE, hash_bytes, log_eax
from .gen_funcs import copy_snippet, globals_init
from .harness import BIG, ESP0, M32, OPT_FUNC, OPT_NO_DEMAND, STACK, Snippet, StateGen, Test

EXE = "Civ3Conquests.exe"
NAMES = ("pcx_decode", "pcx_decode16", "pcx_decode8", "dotted_hline16", "dotted_vline16", "dotted_hline8",
         "dotted_vline8", "surface_construct", "surface_delete", "surface_destruct", "surface_release",
         "surface_init", "surface_create", "pcx_read")

# The world, at the start of BIG: what the stubs and guest methods read. The
# flc test's stubs, which this test shares (the mapped file's constructor,
# the palette's constructor and destructor), and this test's own Win32
# stubs read that test's places (flc.W_*): the file's bytes and size,
# whether it opens and its handle, the next palette of the pool that the
# palette list makes, the jgl palette that the palettes' slot 0 makes, and the one
# the palette's constructor gives (the decoder's local palette's, which the
# game's has none of). After them this test's: the engine surface's
# delegate, what the jgl surface's creation returns and the extra pixels of
# the pitch it gives, whether the file's mapping and view fail, and the name
# the file is found by.
W_LOCAL_JGL, W_JGL_PALETTE, VT_PALETTE = flc.W_CONSTRUCTED_JGL, flc.W_JGL_PALETTE, flc.VT_PALETTE
W_DELEGATE, W_CREATE, W_PITCH_EXTRA, W_MAP_FAIL, W_VIEW_FAIL = (BIG + 0x30 + 4 * k for k in range(5))
W_NAME = BIG + 0x80
# The objects: the jgl surface (below), palettes with and without their jgl
# palette, the jgl palette (vtable, lookup tables), jgl's object, the
# delegate and the default font, which surface_set_font takes if its second
# dword is set; the flc test's vtables (flc.VTABLES, 0x400 to 0x600), this
# test's; the engine surfaces (one with the jgl surface, one without, and one
# for the constructor); the palette list's virtual base, arena, nodes and
# pool of palettes.
JGL_SURF = BIG + 0x100
PALETTE_AT, PALETTE_EMPTY = BIG + 0x200, BIG + 0x260
JGL_PAL = BIG + 0x2c0
JGL_OBJECT, DELEGATE_AT, FONT_AT = BIG + 0x300, BIG + 0x310, BIG + 0x320
VTABLES = BIG + 0x600  # 0x100 bytes each, after the flc test's
VT_SURF, VT_JGL, VT_JGLPAL, VT_JGL_OBJECT, VT_DELEGATE, VT_LIST = (VTABLES + 0x100 * k for k in range(6))
SURFACE_SIZE = 0x2b8
SURF_AT, SURF_NONE, SURF_B = BIG + 0x1000, BIG + 0x1300, BIG + 0x1600
LIST_BASE, ARENA_AT, NODES = BIG + 0x1900, BIG + 0x1980, BIG + 0x1a00  # nodes of 0x40 bytes
ARENA_BUFFER, ARENA_SIZE = BIG + 0x2000, 0x800
POOL, POOL_COUNT, PALETTE_SIZE = BIG + 0x2800, 16, 0x58
STRINGS, STRINGS_END = BIG + 0x3000, BIG + 0x4000
SCRIPT = BIG + 0x4000
LOG_AREA, LOG_AREA_SIZE = BIG + 0x10000, 0x10000
LUTS = BIG + 0x20000  # the RGB555 table, then the RGB565 one
QUEUE = BIG + 0x21000
HEAP, HEAP_END = BIG + 0x30000, BIG + 0xc0000  # the generic stubs' of operator new and malloc
IN2 = BIG + 0xc0000  # a second file's bytes, made for the edge cases
IN = BIG + 0x100000  # the file's bytes, up to 2 MiB
PIX, PIX_SIZE = BIG + 0x300000, 0xC00000  # the jgl surface's pixels, to the end of BIG
# The jgl surface's fields that its guest methods use: the pixels, width
# and height, pitch in pixels, the pixel format (bits, then 0 for RGB555 or
# 1 for RGB565), the clip RECT, what LockBits gives, and its owner.
(J_PIXELS, J_WIDTH, J_HEIGHT, J_PITCH, J_BITS, J_FORMAT, J_CLIP, J_LOCK,
 J_OWNER) = 4, 8, 0xc, 0x10, 0x14, 0x18, 0x1c, 0x2c, 0x30
JGL_FIELDS = 0x34
# The sizes the jgl surface's creation accepts: within the pixels at 16
# bits.
MAX_SIDE = 0x4000

# The script: operations of OP_SIZE bytes, (op, object in ecx, six
# arguments, two areas whose bytes the note hashes, as address and size).
(OP_END, OP_SET, OP_DECODE, OP_DECODE16, OP_DECODE8, OP_HLINE16, OP_VLINE16, OP_HLINE8, OP_VLINE8, OP_CONSTRUCT,
 OP_DELETE, OP_DESTRUCT, OP_RELEASE, OP_INIT, OP_CREATE, OP_READ) = range(16)
CALLS = ((OP_DECODE, "pcx_decode", 5), (OP_DECODE16, "pcx_decode16", 5), (OP_DECODE8, "pcx_decode8", 5),
         (OP_HLINE16, "dotted_hline16", 4), (OP_VLINE16, "dotted_vline16", 4), (OP_HLINE8, "dotted_hline8", 4),
         (OP_VLINE8, "dotted_vline8", 4), (OP_CONSTRUCT, "surface_construct", 0), (OP_DELETE, "surface_delete", 1),
         (OP_DESTRUCT, "surface_destruct", 0), (OP_RELEASE, "surface_release", 0), (OP_INIT, "surface_init", 6),
         (OP_CREATE, "surface_create", 3), (OP_READ, "pcx_read", 5))
OP_SIZE = 48
SCRIPT_MAX = (LOG_AREA - SCRIPT) // OP_SIZE

PREFIX = b"monkey sweats on a tuesday\0"
# Unicorn's (translation blocks) and the lifted code's (seconds) limits: the
# largest files have millions of pixels.
LIMITS = (0x80000000, 120)
# The reader's flags: the surface's own palette, or one of the palette list.
OWN, FROM_LIST = 1, 2
NAME = b"Art\\Test.pcx"


# ------------------------------------------------------- the files


def encode(rows: list[bytes], rng: random.Random | None = None, across: bool = False) -> bytes:
    """Run-length coded `rows` (each already the line's bytes): runs of up
    to 63 bytes, single bytes below 0xc0 as themselves; with `rng`, also
    runs of 1 and runs of 0 (which write nothing) now and then, and with
    `across` runs that go on into the next line."""
    data = b"".join(rows) if across else None
    out = bytearray()
    for row in ([data] if across else rows):
        i = 0
        while i < len(row):
            b = row[i]
            n = 1
            while i + n < len(row) and row[i + n] == b and n < 63:
                n += 1
            if rng and rng.random() < 0.05:
                out += bytes([0xC0, rng.randrange(256)])
            if n == 1 and b < 0xC0 and not (rng and rng.random() < 0.2):
                out.append(b)
            else:
                out += bytes([0xC0 | n, b])
            i += n
    return bytes(out)


def pcx(width: int, height: int, body: bytes, palette: bytes = b"", bpl: int | None = None, version: int = 5,
        bits: int = 8, planes: int = 1, manufacturer: int = 10, encoding: int = 1, xmin: int = 0,
        ymin: int = 0) -> bytes:
    """A PCX file: its header, the coded pixels and the 256-colour palette
    (a 0x0c byte and 0x300 bytes) if given."""
    h = bytearray(0x80)
    struct.pack_into("<BBBBHHHH", h, 0, manufacturer, version, encoding, bits, xmin, ymin,
                     (xmin + width - 1) & 0xFFFF, (ymin + height - 1) & 0xFFFF)
    h[0x41] = planes
    struct.pack_into("<H", h, 0x42, width + (width & 1) if bpl is None else bpl)
    return bytes(h) + body + (b"\x0c" + palette if palette else b"")


def image(rng: random.Random, width: int, height: int, bpl: int) -> list[bytes]:
    """Lines of `bpl` bytes: flat stretches, noise and bytes from 0xc0 up."""
    rows = []
    for _ in range(height):
        row = bytearray()
        while len(row) < bpl:
            k = rng.random()
            n = rng.randrange(1, 90)
            if k < 0.4:
                row += bytes([rng.randrange(256)]) * n
            elif k < 0.7:
                row += rng.randbytes(n)
            else:
                row += bytes(rng.randrange(0xC0, 0x100) for _ in range(n))
        rows.append(bytes(row[:bpl]))
    return rows


def made(rng: random.Random, width: int, height: int, **kw) -> bytes:
    bpl = width + (width & 1)
    across = kw.pop("across", False)
    return pcx(width, height, encode(image(rng, width, height, bpl), rng, across), rng.randbytes(0x300), **kw)


# ------------------------------------------------------- guest code


def sizing(jgl: str, bits: int) -> tuple[str, ...]:
    """The jgl surface's creation (width, height, ..., at [esp+bits]) in
    the world: the world's error, or the surface at `jgl` sized, its pitch
    the width and the world's extra pixels; sizes that its pixels cannot hold
    are refused (0x17)."""
    return (f"mov eax, dword ptr [{W_CREATE:#x}]", "test eax, eax", "jnz 9f", f"mov edx, {jgl}",
            "mov eax, dword ptr [esp+4]", f"cmp eax, {MAX_SIDE}", "ja 8f", f"mov dword ptr [edx+{J_WIDTH}], eax",
            f"add eax, dword ptr [{W_PITCH_EXTRA:#x}]", f"mov dword ptr [edx+{J_PITCH}], eax",
            "mov eax, dword ptr [esp+8]", f"cmp eax, {MAX_SIDE}", "ja 8f", f"mov dword ptr [edx+{J_HEIGHT}], eax",
            f"imul eax, dword ptr [edx+{J_PITCH}]", f"cmp eax, {PIX_SIZE // 2 - 0x10000:#x}", "ja 8f",
            f"mov eax, dword ptr [esp+{bits}]", f"mov dword ptr [edx+{J_BITS}], eax", "xor eax, eax", "jmp 9f",
            "8:", "mov eax, 0x17", "9:", "ret 16")


def guests():
    """The guest methods of the world's objects, by name: (Guest, the vtable
    slot it fills, the vtable). Each call is recorded, but not eax and edx,
    which are scratch at a call."""
    from .gen_overrides import Guest

    def pixel(shift: int) -> tuple[str, ...]:
        return ("mov eax, dword ptr [esp+4]", f"cmp eax, dword ptr [ecx+{J_WIDTH}]", "jae 1f",
                "mov edx, dword ptr [esp+8]", f"cmp edx, dword ptr [ecx+{J_HEIGHT}]", "jae 1f",
                f"imul edx, dword ptr [ecx+{J_PITCH}]", "add eax, edx", f"shl eax, {shift}",
                f"add eax, dword ptr [ecx+{J_PIXELS}]", "ret 8", "1:", "xor eax, eax", "ret 8")
    unlock = ("push esi", "push ebx", f"mov ebx, dword ptr [ecx+{J_PITCH}]", f"imul ebx, dword ptr [ecx+{J_HEIGHT}]",
              f"cmp dword ptr [ecx+{J_BITS}], 16", "jne 5f", "add ebx, ebx", "5:",
              f"push dword ptr [ecx+{J_PIXELS}]", "pop edx") + tuple(hash_bytes("edx", "ebx")) + tuple(log_eax()) + (
        "pop ebx", "pop esi", "ret 4")
    # SetRGB(colours, first, n): a hash of the colours, of at most 256.
    set_rgb = ("push esi", "push ebx", "mov ebx, dword ptr [esp+20]", "cmp ebx, 256", "jbe 5f", "mov ebx, 256",
               "5:", "lea ebx, [ebx+ebx*2]", "mov edx, dword ptr [esp+12]") + tuple(hash_bytes("edx", "ebx")) + \
        tuple(log_eax()) + ("pop ebx", "pop esi", "ret 12")
    # jgl's object: a new surface of an owner is the world's jgl surface,
    # whose owner it becomes, and the destruction of one clears its owner's
    # pointer to it, as jgl's destructor does (docs/re/jgl.md, 2.3).
    new_surface = ("mov eax, dword ptr [esp+4]", f"mov dword ptr [{JGL_SURF + J_OWNER:#x}], eax",
                   f"mov eax, {JGL_SURF:#x}", "ret 8")
    destroy_surface = ("mov eax, dword ptr [esp+4]", "test eax, eax", "jz 1f", f"mov edx, dword ptr [eax+{J_OWNER}]",
                       "test edx, edx", "jz 1f", "mov dword ptr [edx+4], 0", "1:", "ret 4")
    out = {
        "surface_delegate": (Guest(0, (f"mov eax, dword ptr [{W_DELEGATE:#x}]", "ret"), this=True), 0x10, VT_SURF),
        "jgl_new_surface": (Guest(2, new_surface, this=True), 0x7c, VT_JGL_OBJECT),
        "jgl_destroy_surface": (Guest(1, destroy_surface, this=True), 0x8c, VT_JGL_OBJECT),
        "jgl_create": (Guest(4, sizing("ecx", 12), this=True), 0x04, VT_JGL),
        # The delegate's slot 3 (width, height, 1, bits) sizes the jgl
        # surface that the engine's surface holds, as if it made it.
        "delegate_create": (Guest(4, sizing(f"{JGL_SURF:#x}", 16), this=True), 0x0c, VT_DELEGATE),
        "jgl_pixel8": (Guest(2, pixel(0), this=True), 0x14, VT_JGL),
        "jgl_pixel16": (Guest(2, pixel(1), this=True), 0x1c, VT_JGL),
        "jgl_bits8": (Guest(0, (f"mov eax, dword ptr [ecx+{J_LOCK}]", "ret"), this=True), 0x18, VT_JGL),
        "jgl_bits16": (Guest(0, (f"mov eax, dword ptr [ecx+{J_LOCK}]", "ret"), this=True), 0x20, VT_JGL),
        "jgl_unlock": (Guest(1, unlock, this=True), 0x24, VT_JGL),
        "jgl_clip": (Guest(0, (f"lea eax, [ecx+{J_CLIP}]", "ret"), this=True), 0xcc, VT_JGL),
        "jgl_pitch": (Guest(0, (f"mov eax, dword ptr [ecx+{J_PITCH}]", "ret"), this=True), 0xe0, VT_JGL),
        "jgl_format": (Guest(0, (f"lea eax, [ecx+{J_BITS}]", "ret"), this=True), 0xe4, VT_JGL),
        "jgl_set_palette": (Guest(1, ("ret 4",), this=True), 0xec, VT_JGL),
        "palette_make": (Guest(0, ("cmp dword ptr [ecx+4], 0", "jne 1f", f"mov eax, dword ptr [{W_JGL_PALETTE:#x}]",
                                   "mov dword ptr [ecx+4], eax", "1:", "ret"), this=True), 0x00, VT_PALETTE),
        "jgl_set_rgb": (Guest(3, set_rgb, this=True), 0x14, VT_JGLPAL),
        "jgl_lut555": (Guest(0, ("mov eax, dword ptr [ecx+4]", "ret"), this=True), 0x18, VT_JGLPAL),
        "jgl_lut565": (Guest(0, ("mov eax, dword ptr [ecx+8]", "ret"), this=True), 0x1c, VT_JGLPAL),
        # The palette list's slot 0 fills an item with the pool's next
        # palette, which it leaves in the list's `made`.
        "list_fill": (Guest(1, (f"mov eax, dword ptr [{flc.W_POOL:#x}]",
                                f"add dword ptr [{flc.W_POOL:#x}], {PALETTE_SIZE}", "mov dword ptr [ecx+0x1c], eax",
                                "ret 4"), this=True), 0x00, VT_LIST),
    }
    return out


def stubs(release: str) -> dict:
    """The game functions that the test stubs, by their overrides.toml
    names: their Guests, and the flc test's
    stubs of the mapped file's constructor and the palette's constructor and
    destructors. The tables that the surface holds
    are left as they are. Steam's surface_lock16 is the original's code but
    for its tail jump through the jgl surface's vtable, which the tester
    cannot copy, here a call."""
    from .gen_overrides import Guest
    out = {"table_construct": Guest(0, ("mov eax, ecx", "ret"), this=True, game=True),
           "table_destruct": Guest(0, ("ret",), this=True, game=True),
           "surface_reset_links": Guest(0, ("ret",), this=True, game=True),
           "surface_reset_dropdowns": Guest(0, ("ret",), this=True, game=True)}
    if release == "steam":
        out["palette_destruct"] = Guest(0, ("ret",), this=True, game=True)
        out["surface_lock16"] = Guest(0, ("mov ecx, dword ptr [ecx+4]", "test ecx, ecx", "jne 1f", "xor eax, eax",
                                          "ret", "1:", "mov eax, dword ptr [ecx]", "call dword ptr [eax+0x20]",
                                          "ret"), this=True, game=True)
    shared = flc.stubs(release)
    return out | {n: shared[n] for n in ("palette_construct", "palette_destruct", "palette_delete",
                                         "mapped_file_construct") if n in shared}


def import_stub_bodies(last_error: int) -> dict[str, tuple[tuple[str, ...], int]]:
    """The test's stubs of the Win32 functions that the mapped file opens the
    world's file with, as (body, stack arguments) by name: FindFirstFileA
    and CreateFileA find it by its whole name, which the world gives, if the
    world says it opens; CreateFileMappingA and MapViewOfFile map its bytes,
    unless the world says they fail; and GetFileSize gives its size.
    `last_error` is the stubs' last error."""
    def err(code: int) -> str:
        return f"mov dword ptr [{last_error:#x}], {code}"

    def find(nargs: int, handle: tuple[str, ...]) -> tuple[str, ...]:
        """The world's file found if the path is its name and it opens:
        its handle (`handle` may change it in eax), else -1, the file not
        found."""
        return ("push esi", "push edi", "mov esi, dword ptr [esp+12]", f"mov edi, {W_NAME:#x}",
                "1:", "mov al, byte ptr [esi]", "cmp al, byte ptr [edi]", "jne 8f", "inc esi", "inc edi",
                "test al, al", "jnz 1b", f"cmp dword ptr [{W_OPEN:#x}], 0", "je 8f",
                f"mov eax, dword ptr [{W_HANDLE:#x}]", *handle, "pop edi", "pop esi", f"ret {4 * nargs}",
                "8:", "pop edi", "pop esi", err(2), "or eax, -1", f"ret {4 * nargs}")
    return {"FindFirstFileA": (find(2, ("xor eax, 0x5a5a",)), 2),
            "FindClose": (("mov eax, 1", "ret 4"), 1),
            "CreateFileA": (find(7, ()), 7),
            "CreateFileMappingA": ((f"cmp dword ptr [{W_MAP_FAIL:#x}], 0", "je 1f", err(8), "xor eax, eax", "ret 24",
                                    "1:", "mov eax, dword ptr [esp+4]", "xor eax, 0x1234", "ret 24"), 6),
            "MapViewOfFile": ((f"cmp dword ptr [{W_VIEW_FAIL:#x}], 0", "je 1f", err(8), "xor eax, eax", "ret 20",
                               "1:", f"mov eax, dword ptr [{W_DATA:#x}]", "ret 20"), 5),
            "UnmapViewOfFile": (("mov eax, 1", "ret 4"), 1),
            "CloseHandle": (("mov eax, 1", "ret 4"), 1),
            # GetFileSize(handle, &high): the world's file size.
            "GetFileSize": ((f"mov eax, dword ptr [{W_SIZE:#x}]", "ret 8"), 2)}


def driver(name: str, targets: dict[str, str], kept: dict[str, tuple[int, int]]) -> Snippet:
    """The driver at label `name`: it runs the script at SCRIPT, calling
    targets[fn] for the operations, and notes each call (PCX_note) with its
    index, hashes of the operation's two areas (PCX_hash) and eax, ecx and
    edx on return, of ecx and edx the bits kept[fn]. It returns the number
    of operations."""
    lines = [f"{name}:", "push ebx", "push esi", "push edi", "push ebp", f"mov esi, {SCRIPT:#x}", "xor ebp, ebp",
             "10:", "mov eax, dword ptr [esi]", f"cmp eax, {OP_SET}", "jne 11f", "mov ecx, dword ptr [esi+4]",
             "mov edx, dword ptr [esi+8]", "mov dword ptr [ecx], edx", "jmp 18f", "11:"]
    for op, fn, nargs in CALLS:
        lines += [f"cmp eax, {op}", f"jne {20 + op}f"] + \
                 [f"push dword ptr [esi+{8 + 4 * k}]" for k in reversed(range(nargs))] + \
                 ["mov ecx, dword ptr [esi+4]", f"call {targets[fn]}"] + \
                 [f"and {r}, {m:#x}" for r, m in zip(("ecx", "edx"), kept[fn]) if m != M32] + \
                 ["jmp 17f", f"{20 + op}:"]
    lines += ["jmp 19f",
              "17:", "push edx", "push ecx", "push eax", "push dword ptr [esi+44]", "push dword ptr [esi+40]",
              "call PCX_hash", "add esp, 8", "mov edi, eax", "push dword ptr [esi+36]", "push dword ptr [esi+32]",
              "call PCX_hash", "add esp, 8", "push edi", "push eax", "push ebp", "call PCX_note", "add esp, 24",
              "18:", f"add esi, {OP_SIZE}", "inc ebp", "jmp 10b",
              "19:", "mov eax, ebp", "pop ebp", "pop edi", "pop esi", "pop ebx", "ret"]
    return Snippet(lines, name=name)


def driver_guests():
    """The driver's helpers: PCX_note records its arguments in the call log,
    and PCX_hash(address, bytes) is an FNV-1a hash of the bytes."""
    from .gen_overrides import Guest
    return {"PCX_note": Guest(6, ("ret",)),
            "PCX_hash": Guest(2, ("push esi", "push ebx", "mov ebx, dword ptr [esp+16]")
                              + tuple(hash_bytes("dword ptr [esp+12]", "ebx")) + ("pop ebx", "pop esi", "ret"),
                              recorded=False)}


# ------------------------------------------------------- the states


class Script:
    def __init__(self):
        self.ops = bytearray()
        self.strings = bytearray()

    def op(self, code: int, obj: int = SURF_AT, args=(), watch=(JGL_SURF, JGL_FIELDS), watch_b=None):
        watch_b = (obj, SURFACE_SIZE) if watch_b is None else watch_b
        vals = [code, obj] + list(args) + [0] * (6 - len(args)) + list(watch) + list(watch_b)
        self.ops += b"".join((v & M32).to_bytes(4, "little") for v in vals)
        return self

    def s(self, text: bytes | None) -> int:
        """A string's address in the world, placed, or 0 for None."""
        if text is None:
            return 0
        at = STRINGS + len(self.strings)
        self.strings += text + b"\0"
        if STRINGS + len(self.strings) > STRINGS_END:
            raise ValueError("pcx: the script's strings do not fit")
        return at

    def set(self, addr: int, value: int):
        return self.op(OP_SET, addr, [value])

    def decode(self, size: int, palette: int = PALETTE_AT, first: int = 0, count: int = 256, op: int = OP_DECODE,
               data: int = IN, obj: int = SURF_AT):
        return self.op(op, obj, [data, size, palette, first, count])

    def line(self, op: int, a: int, b: int, across: int, colour: int, obj: int = SURF_AT):
        """A horizontal line (a, b, across) or a vertical one (across, a, b)."""
        args = [a, b, across] if op in (OP_HLINE16, OP_HLINE8) else [across, a, b]
        return self.op(op, obj, args + [colour])

    def construct(self, obj: int = SURF_B):
        return self.op(OP_CONSTRUCT, obj)

    def delete(self, flags: int, obj: int = SURF_AT):
        return self.op(OP_DELETE, obj, [flags])

    def destruct(self, obj: int = SURF_AT):
        return self.op(OP_DESTRUCT, obj)

    def release(self, obj: int = SURF_AT):
        return self.op(OP_RELEASE, obj)

    def init(self, width: int, height: int, bits: int, flags: int, kind: int, obj: int = SURF_AT):
        return self.op(OP_INIT, obj, [width, height, bits, flags, kind, 0x5a5a5a5a])

    def create(self, width: int, height: int, bits: int, obj: int = SURF_AT):
        return self.op(OP_CREATE, obj, [width, height, bits])

    def read(self, path: bytes | None, flags: int, palette: int = 0, first: int = 0, count: int = 256,
             obj: int = SURF_AT):
        return self.op(OP_READ, obj, [self.s(path), palette, first, count, flags])

    def bytes(self) -> bytes:
        if len(self.ops) // OP_SIZE >= SCRIPT_MAX:
            raise ValueError(f"pcx: a script of {len(self.ops) // OP_SIZE} operations is too long")
        return bytes(self.ops) + bytes(OP_SIZE)


@dataclass
class Case:
    """A state: the file (bytes, or the path of a file the driver reads), the
    script and the world: the delegate, the screen's bits, the format, the
    pitch's extra pixels, the jgl surface's creation's result, whether
    LockBits gives the pixels, whether the decoder's local palette has a jgl
    palette, the default palette, the jgl surface's size, bits and clip RECT
    before the script, and the bytes after the file; the name the file is
    found by, whether it opens, its mapping or view fails, a second file (at
    IN2), how many blocks the heap gives (operator new's and malloc's, the
    generic stubs') before they fail, the palette list's nodes and
    whether it has an arena; whether surface_create is making a jgl surface,
    and the engine surface's own palette, jgl flags, kind and blocks."""
    data: bytes | str
    script: Script
    delegate: bool = False
    screen_bits: int = 16
    rgb565: int = 0
    pitch_extra: int = 0
    create: int = 0
    locks: bool = True
    local_jgl: bool = True
    default_palette: int = PALETTE_AT
    surface: tuple[int, int, int] = (64, 32, 8)  # width, height, bits
    clip: tuple[int, int, int, int] | None = None
    after: bytes = b""
    name: bytes = NAME
    opens: bool = True
    map_fails: bool = False
    view_fails: bool = False
    data2: bytes = b""
    news_left: int = M32
    list_nodes: int = 0
    list_arena: bool = False
    creating: int = 0
    own_palette: int = 0
    jgl_flags: int = 0
    kind: int = 0
    blocks: dict[int, int] = field(default_factory=dict)


def setup(rng: random.Random, st, case: Case, entries: dict[str, int], places: dict[str, int]):
    """Writes `case`'s world into the state `st`; `entries` are the guest
    functions' entries, `places` the relocated places of the named globals."""
    from . import gen_overrides as G

    def w32(a: int, *vals: int):
        st.write(a, b"".join((v & M32).to_bytes(4, "little") for v in vals))

    if isinstance(case.data, str):
        st.write_file(IN, case.data)
        size = os.path.getsize(case.data)
    else:
        st.write(IN, case.data)
        size = len(case.data)
    if case.after:
        st.write(IN + size, case.after)
    st.write(IN2, case.data2)
    # The flc test's places, then this test's.
    w32(BIG, IN, size, case.opens, rng.getrandbits(32))
    w32(flc.W_POOL, POOL)
    w32(W_JGL_PALETTE, JGL_PAL)
    w32(W_LOCAL_JGL, JGL_PAL if case.local_jgl else 0)
    w32(W_DELEGATE, DELEGATE_AT if case.delegate else 0, case.create, case.pitch_extra, case.map_fails,
        case.view_fails)
    st.write(W_NAME, case.name + b"\0")
    # The engine's surfaces as their constructor leaves them, but for their
    # jgl surface and what the case says; the one for the constructor of
    # random bytes.
    for at, jgl in ((SURF_AT, JGL_SURF), (SURF_NONE, 0)):
        fields = bytearray(SURFACE_SIZE)
        struct.pack_into("<IIII", fields, 0, VT_SURF, jgl, case.jgl_flags, 0)
        struct.pack_into("<I", fields, 0x20, case.kind)
        struct.pack_into("<i", fields, 0x2c, -1)
        struct.pack_into("<I", fields, 0x40, rng.getrandbits(32))
        struct.pack_into("<i", fields, 0x44, -1)
        struct.pack_into("<I", fields, 0xac, case.own_palette)
        for k in range(0x28):
            struct.pack_into("<i", fields, 0x114 + 4 * k, -2)
            struct.pack_into("<I", fields, 0x1b4 + 4 * k, case.blocks.get(k, 0))
        st.write(at, bytes(fields))
    st.write(SURF_B, rng.randbytes(SURFACE_SIZE))
    width, height, bits = case.surface
    clip = case.clip or (0, 0, width, height)
    w32(JGL_SURF, VT_JGL, PIX, width, height, width + case.pitch_extra, bits, case.rgb565, *clip,
        PIX if case.locks else 0, SURF_AT)
    w32(PALETTE_AT, VT_PALETTE, JGL_PAL)
    w32(PALETTE_EMPTY, VT_PALETTE, 0)
    w32(JGL_PAL, VT_JGLPAL, LUTS, LUTS + 0x200)
    w32(JGL_OBJECT, VT_JGL_OBJECT)
    w32(DELEGATE_AT, VT_DELEGATE)
    st.write(LUTS, rng.randbytes(0x400))
    for name, (_, slot, vtable) in guests().items():
        w32(vtable + slot, entries[name])
    for k in range(POOL_COUNT):
        w32(POOL + k * PALETTE_SIZE, VT_PALETTE, 0)
    # The palette list, as the flc test's: its virtual base after its
    # vbtable, whose second entry is the base's offset from the list's
    # vbptr.
    lst = places["palette_list"]
    base = LIST_BASE + 0x10
    w32(LIST_BASE, 0, base - (lst + 4))
    w32(base, rng.getrandbits(32), ARENA_AT if case.list_arena and rng.random() < 0.5 else 0)
    w32(ARENA_AT, rng.getrandbits(32), 0, ARENA_BUFFER, ARENA_BUFFER, ARENA_SIZE, ARENA_SIZE)
    nodes = [NODES + 0x40 * k for k in range(case.list_nodes)]
    for k, n in enumerate(nodes):
        w32(n, rng.getrandbits(32), k, n + 0x20, nodes[(k + 1) % len(nodes)], nodes[k - 1])
    w32(lst, VT_LIST, LIST_BASE, nodes[0] if nodes else rng.getrandbits(32), nodes[-1] if nodes else 0,
        len(nodes), len(nodes) - 1, ARENA_AT if case.list_arena else 0, rng.getrandbits(32))
    w32(places["pcx_list_palette"], rng.choice((PALETTE_AT, POOL)))
    w32(places["jgl"], JGL_OBJECT)
    w32(places["surface_creating"], case.creating)
    w32(FONT_AT, rng.getrandbits(32), rng.choice((0, 1, rng.getrandbits(32))))
    w32(places["default_font"], FONT_AT)
    w32(places["surface_markup"], rng.getrandbits(32))
    for g in ("search_path_folder", "search_path_base", "search_path_last"):
        st.write(places[g], b"\0")
    w32(places["default_palette"], case.default_palette)
    w32(places["screen_bits"], case.screen_bits)
    st.write(STRINGS, bytes(case.script.strings))
    st.write(SCRIPT, case.script.bytes())
    # The generic stubs' thread, heap, call log and queue of results.
    for a, v in ((G.TLS, 0), (G.LAST_ERROR, 0), (G.THREAD_ID, 1), (G.HEAP, HEAP), (G.HEAP_START, HEAP),
                 (G.HEAP_END, HEAP_END), (G.ALLOC_LEFT, case.news_left),
                 (G.TLS_FAILS, 0), (G.LOG_COUNT, 0), (G.LOG_HASH, G.FNV_BASIS), (G.LOG_PTR, LOG_AREA),
                 (G.LOG_END, LOG_AREA + LOG_AREA_SIZE), (G.RESULTS, QUEUE), (G.RESULTS_START, QUEUE),
                 (G.RESULTS_END, QUEUE + 0x40)):
        w32(a, v)
    st.write(QUEUE, bytes(0x40))


def corpus_files(roots: list[str]) -> list[tuple[str, int]]:
    """The PCX files under `roots` (files or directories), each content once,
    smallest first: (path, size)."""
    found: dict[str, tuple[int, str]] = {}
    for root in roots:
        paths = [root] if os.path.isfile(root) else \
            [os.path.join(d, f) for d, _, fs in os.walk(root, followlinks=True) for f in fs]
        for p in sorted(paths):
            if not p.lower().endswith(".pcx"):
                continue
            with open(p, "rb") as f:
                data = f.read()
            if 0x80 <= len(data) <= PIX - IN:
                found.setdefault(hashlib.sha1(data).hexdigest(), (len(data), p))
    return [(p, n) for n, p in sorted(found.values())]


def corpus_case(path: str, size: int, link: str) -> Case:
    """A PCX of the installs, read through the reader: with the surface's own
    palette, a new one of the palette list or the palette given (or none),
    into 8 bits, or into 16 bits through a delegate for one in four, of
    either format and pitch, by a name with or without its extension, as its
    hash picks."""
    with open(path, "rb") as f:
        pick = hashlib.sha1(f.read()).digest()
    sixteen = pick[0] & 3 == 0
    flags, palette = ((OWN, 0), (FROM_LIST, 0), (0, PALETTE_AT), (0, 0))[pick[1] & 3]
    first, count = ((0, 256), (0, 256), (10, 236), (0, 128))[pick[2] & 3]
    s = Script().read(NAME if pick[5] & 1 else NAME[:-4], flags, palette, first, count)
    return Case(link, s, delegate=sixteen, screen_bits=16, rgb565=pick[3] & 1, pitch_extra=pick[4] % 5,
                list_nodes=pick[6] % 3, list_arena=bool(pick[7] & 1))


def edge_cases(rng: random.Random, release: str) -> list[tuple[str, Case]]:
    """The edge cases, by name."""
    cases = []

    def add(name: str, data: bytes, script: Script, **kw):
        cases.append((name, Case(data, script, **kw)))

    # Sizes, runs and the palette, into 8 bits and 16, through the front end
    # and each decoder.
    for w, h in ((1, 1), (2, 3), (13, 7), (64, 32), (333, 5)):
        for across in (False, True):
            data = made(rng, w, h, across=across)
            for op, delegate in ((OP_DECODE, False), (OP_DECODE, True), (OP_DECODE8, False), (OP_DECODE16, False)):
                for extra in (0, 3):
                    for rgb565 in ((0, 1) if op == OP_DECODE16 or delegate else (0,)):
                        add(f"{w}x{h} across {across} op {op} delegate {delegate} pitch +{extra} "
                            f"format {rgb565}", data, Script().decode(len(data), op=op), delegate=delegate,
                            pitch_extra=extra, rgb565=rgb565)
    data = made(rng, 20, 6)
    # The screen's bits pick the decoder only with a delegate.
    for bits in (0, 8, 16, 32):
        add(f"screen of {bits} bits", data, Script().decode(len(data)), delegate=True, screen_bits=bits)
    # The palette's entries: offsets that wrap around or are negative, none,
    # and no palette; the offset is added to every pixel. Entries past 255
    # with a palette only in Steam: the palette's load reads them past the
    # table, which in GOG's frame reaches the return address, the copy's in
    # the test, not the game's.
    # Entries -40 to -11 reach Steam's saved registers (which the decoder
    # returns with), and with a palette its load would read the return
    # address of its call, so only without one. So would a negative count:
    # the load hands jgl's palette its buffer of colours unfilled, which holds
    # what the calls before it left on the stack, surface_create's return
    # addresses among it; and entries below -255, which the decoder writes
    # at their index modulo 256 and the load reads at the index itself, in
    # the stack below, which holds what earlier code left there.
    for first, count in ((0, 256), (0, 0), (5, 3), (250, 10), (0x80, 128), (-3, 5), (-300, 4), (7, -2), (255, 1),
                         (-40, 30)):
        for op in (OP_DECODE, OP_DECODE16):
            for palette in (PALETTE_AT, PALETTE_EMPTY, 0):
                if palette and (first + count > 256 and release == "gog" or first == -40 or first < -255 or
                                count < 0):
                    continue
                add(f"palette {palette:#x} first {first} count {count} op {op}", data,
                    Script().decode(len(data), palette, first, count, op=op))
    # The prefix, and a string that is not it.
    for prefix in (PREFIX, PREFIX[:-2] + b"X\0", PREFIX[:-1]):
        d = prefix + data
        for op in (OP_DECODE, OP_DECODE8, OP_DECODE16):
            add(f"prefix {prefix[-3:]!r} op {op}", d, Script().decode(len(d), op=op))
    # Headers that the decoders refuse, or take otherwise.
    for kw in ({"manufacturer": 11}, {"encoding": 0}, {"encoding": 2}, {"bits": 4, "planes": 16},
               {"bits": 40, "planes": 1}, {"bits": 1, "planes": 4}, {"planes": 3}, {"version": 3},
               {"version": 0}, {"version": 4}, {"xmin": 3, "ymin": 9}, {"bpl": 40}, {"bpl": 0}, {"bpl": 1}):
        d = made(rng, 20, 6, **kw)
        for op in (OP_DECODE, OP_DECODE8, OP_DECODE16):
            for palette in (PALETTE_AT, 0):
                add(f"header {kw} op {op} palette {palette:#x}", d, Script().decode(len(d), palette, op=op))
    # No data, the surface not made, no pixels, each also with the game's
    # local palette, which has no jgl palette and so no lookup table: these
    # end before the 16-bit decoder would read it, as does a header of lines
    # of no bytes.
    no_lines = made(rng, 20, 6, bits=40, planes=1)
    for op in (OP_DECODE, OP_DECODE8, OP_DECODE16):
        for local_jgl in (True, False):
            kw = {"local_jgl": local_jgl, "delegate": op == OP_DECODE}
            add(f"no data op {op} {local_jgl}", data, Script().decode(len(data), data=0, op=op), **kw)
            add(f"surface not made op {op} {local_jgl}", data, Script().decode(len(data), op=op), create=6, **kw)
            add(f"no pixels op {op} {local_jgl}", data, Script().decode(len(data), op=op), locks=False, **kw)
            add(f"lines of no bytes op {op} {local_jgl}", no_lines, Script().decode(len(no_lines), op=op), **kw)
    # Files cut short: the decoder reads on into what follows, here runs
    # that end the image. Runs past the image's end, and of every count.
    rows = [bytes([k]) * 64 for k in range(4)]
    every = bytes(b for n in range(64) for b in (0xC0 | n, n))
    for op in (OP_DECODE, OP_DECODE16):
        for cut in (0x80, 0x90, 0xc0):
            d = data[:cut]
            add(f"cut at {cut:#x} op {op}", d, Script().decode(len(d), op=op), after=bytes([0xFF, 0x12]) * 64)
        add(f"runs of every count op {op}", pcx(64, 34, every + encode(rows), rng.randbytes(0x300)),
            Script().decode(0x2000, op=op))
        add(f"a run past the end op {op}", pcx(5, 2, bytes([0xC0 | 63, 7]), rng.randbytes(0x300)),
            Script().decode(0x400, op=op))
    return cases


def line_cases() -> list[tuple[str, Case]]:
    """The lines, by name, a state each, so that every line's frame is
    compared."""
    cases = []

    # The lines, on surfaces of 8 and 16 bits, with clip RECTs inside and
    # beyond the surface.
    # A line whose clipped ends are one pixel draws on until it faults, as
    # the original does: those are left out.
    def lines(op: int, w: int, h: int, clip: tuple[int, int, int, int], colours) -> list[tuple[str, Script]]:
        horizontal = op in (OP_HLINE16, OP_HLINE8)
        lo, hi = (clip[0], clip[2]) if horizontal else (clip[1], clip[3])
        out = []
        for a, b in ((2, 9), (9, 2), (0, w - 1), (-5, w + 5), (3, 4), (5, 5), (w - 2, w + 20), (-10, -1),
                     (w, w + 9), (1, 3), (0, 2), (4, 1)):
            if a != b and min(a, b) < hi and max(a, b) >= lo and max(min(a, b), lo) == min(max(a, b), hi - 1):
                continue
            for across in (0, 3, h - 1, h, -1):
                for colour in colours:
                    out.append((f"{a} {b} {across} {colour:#x}", Script().line(op, a, b, across, colour)))
        return out

    colours16 = (0x12, 0x80001234, 0x7FFF0081)
    for w, h, clip in ((16, 12, (0, 0, 16, 12)), (16, 12, (2, 1, 13, 10)), (16, 12, (-4, -4, 30, 30))):
        for op, horizontal in ((OP_HLINE16, True), (OP_VLINE16, False), (OP_HLINE8, True), (OP_VLINE8, False)):
            ww, hh = (w, h) if horizontal else (h, w)
            sixteen = op in (OP_HLINE16, OP_VLINE16)
            for rgb565 in ((0, 1, 2) if sixteen else (0,)):
                for default in ((PALETTE_AT, 0) if sixteen else (PALETTE_AT,)):
                    for name, script in lines(op, ww, hh, clip, colours16 if sixteen else (0x12, 0x1FE)):
                        cases.append((f"line op {op} clip {clip} format {rgb565} default palette {default:#x} "
                                      f"{name}", Case(b"", script, surface=(w, h, 16 if sixteen else 8), clip=clip,
                                                      rgb565=rgb565, default_palette=default, pitch_extra=3)))
    for op in (OP_HLINE16, OP_VLINE16, OP_HLINE8, OP_VLINE8):
        cases.append((f"line op {op} without a jgl surface", Case(b"", Script().line(op, 1, 5, 2, 0x12,
                                                                                          obj=SURF_NONE))))
    return cases


def surface_cases(rng: random.Random) -> list[tuple[str, Case]]:
    """The surface's methods, by name: the constructor over random bytes,
    release, the destructor and delete with and without the jgl surface, the
    own palette and blocks of the heap, while surface_create is making a jgl
    surface or not; init's flags, kinds and failures; create through init or
    the delegate."""
    cases = []

    def add(name: str, script: Script, **kw):
        cases.append((name, Case(b"", script, **kw)))

    add("construct", Script().construct())
    add("construct, destruct", Script().construct().destruct(SURF_B))
    add("construct, init, delete", Script().construct().init(20, 10, 8, 0, 3, obj=SURF_B).delete(1, obj=SURF_B))
    blocks = {0: 0x1234, 7: 0x5678, 0x27: 0x9abc}
    for creating in (0, 1):
        for own in (0, PALETTE_AT):
            for b in ({}, blocks):
                kw = {"creating": creating, "own_palette": own, "blocks": b, "jgl_flags": 5}
                what = f"creating {creating} own palette {own:#x} blocks {len(b)}"
                add(f"release, {what}", Script().release(), **kw)
                add(f"release without a jgl surface, {what}", Script().release(SURF_NONE), **kw)
                add(f"destruct, {what}", Script().destruct(), **kw)
                for flags in (0, 1, 0xff):
                    add(f"delete {flags:#x}, {what}", Script().delete(flags), **kw)
    for jgl_flags in (0, 6):
        for flags in (0, 1, 0x80000002):
            for create in (0, 4, 0x17):
                for bits in (8, 16):
                    add(f"init flags {flags:#x} of {jgl_flags} create {create:#x} bits {bits}",
                        Script().init(33, 17, bits, flags, rng.getrandbits(32)), jgl_flags=jgl_flags, create=create,
                        own_palette=PALETTE_AT, blocks={3: 0x4444})
    add("init without a jgl surface", Script().init(9, 4, 8, 0, 2, obj=SURF_NONE))
    add("init too large", Script().init(MAX_SIDE + 1, 4, 8, 0, 2))
    for delegate in (False, True):
        for create in (0, 6):
            for bits in (8, 16):
                add(f"create delegate {delegate} create {create} bits {bits}", Script().create(40, 30, bits),
                    delegate=delegate, create=create, kind=rng.getrandbits(32), own_palette=PALETTE_AT)
    add("init, init, release, create", Script().init(10, 10, 8, 0, 1).init(300, 200, 16, 0, 2).release()
        .create(5, 5, 8))
    return cases


def read_cases(rng: random.Random) -> list[tuple[str, Case]]:
    """The reader, by name: each palette mode and flags beyond them, with a
    palette given or not, the own palette there or not, its allocation
    failing, the palette list empty or not; names with and without a dot, a
    dot first or in a folder, none, the file missing, its mapping or view
    failing, the decoder failing; files one after another into the same
    surface, into 16 bits through the delegate, and into a surface without a
    jgl surface."""
    cases = []
    data, other, bad = made(rng, 20, 6), made(rng, 37, 3), made(rng, 20, 6, manufacturer=11)

    def add(what: str, script: Script, **kw):
        cases.append((what, Case(kw.pop("data", data), script, **kw)))

    own_palette = POOL + 3 * PALETTE_SIZE
    # Entries within the 256 (GOG's load of those past them reads its return
    # address: edge_cases).
    for flags in (0, OWN, FROM_LIST, OWN | FROM_LIST, 4, 0x10 | FROM_LIST):
        for palette in (0, PALETTE_AT, PALETTE_EMPTY):
            for own in (0, own_palette):
                first, count = rng.choice(((0, 256), (3, 253), (3, 9), (0, 9)))
                add(f"flags {flags:#x} palette {palette:#x} own palette {own:#x}",
                    Script().read(NAME, flags, palette, first, count), own_palette=own, list_nodes=rng.randrange(3))
    add("own palette not made", Script().read(NAME, OWN), news_left=0)
    for nodes in (0, 1, 3):
        for arena in (False, True):
            add(f"palette list of {nodes} nodes arena {arena}", Script().read(NAME, FROM_LIST), list_nodes=nodes,
                list_arena=arena, own_palette=PALETTE_AT)
    for path, name in ((b"Art\\Test", NAME), (b"Art\\Test.pcx", NAME), (b"Art\\Test.PCX", NAME),
                       (b".pcx", b".pcx.pcx"), (b"", b".pcx"), (b"Art.d\\Test", b"Art.d\\Test.pcx"),
                       (b"Art.d\\Test", b"Art.d\\Test"), (b"Test.", b"Test."), (b"a", b"a.pcx"),
                       (b"x" * 0x70, b"x" * 0x70 + b".pcx"), (b"x" * 0x70 + b".", b"x" * 0x70 + b".")):
        for flags in (0, OWN):
            add(f"name {path!r} found as {name!r} flags {flags}", Script().read(path, flags, PALETTE_AT * (1 - flags)),
                name=name)
    for flags in (0, OWN, FROM_LIST):
        add(f"no path flags {flags}", Script().read(None, flags, PALETTE_AT))
        add(f"missing flags {flags}", Script().read(NAME, flags), opens=False)
        add(f"mapping fails flags {flags}", Script().read(NAME, flags), map_fails=True)
        add(f"view fails flags {flags}", Script().read(NAME, flags), view_fails=True)
        add(f"not a PCX flags {flags}", Script().read(NAME, flags), data=bad)
        add(f"surface not made flags {flags}", Script().read(NAME, flags), create=0x17)
        add(f"no pixels flags {flags}", Script().read(NAME, flags), locks=False)
    s = Script().read(NAME, OWN).set(W_DATA, IN2).set(W_SIZE, len(other)).read(NAME, FROM_LIST)
    s.read(NAME, OWN, first=5, count=7).set(W_DATA, IN).set(W_SIZE, len(data)).read(NAME, 0, PALETTE_AT).destruct()
    add("files one after another", s, data2=other, list_nodes=1)
    for rgb565 in (0, 1):
        for flags in (0, OWN, FROM_LIST):
            add(f"into 16 bits format {rgb565} flags {flags}", Script().read(NAME, flags), delegate=True,
                rgb565=rgb565)
    add("into a surface without a jgl surface", Script().read(NAME, OWN, obj=SURF_NONE))
    add("cut short", Script().read(NAME, FROM_LIST), data=data[:0x90], after=bytes([0xFF, 0x12]) * 64)
    return cases


def pcx_tests(game: dict, entries: dict[str, int], release: str, img, prog, prepare, data_places, check_places,
              copies: dict[int, Snippet], relocated, places: dict[str, int], hand_written: dict[str, str], guest,
              corpus: list[str], data_dir: str, keeps: dict) -> list[Test]:
    """The PCX decoders' and the engine surface's tests, of the hand-written
    functions and of the recompiled ones, if overrides.toml lists them for this test: `entries`
    are the entries of overrides.toml's functions, `places` the game
    addresses of the named globals, which the copies use at their relocated
    places; `corpus` the files and directories to look for PCX files in;
    `data_dir` where the links to them go (the driver cannot read paths with
    white space)."""
    by_name = {ov.name: (va, ov) for va, ov in game.items() if ov.test == "pcx"}
    if not by_name:
        return []
    if set(by_name) != set(NAMES):
        raise RuntimeError(f"pcx: overrides.toml has test = \"pcx\" for {', '.join(sorted(by_name))}, not "
                           f"{', '.join(NAMES)}")
    own = {entries[n]: (n, g) for n, g in stubs(release).items()}
    who = types.SimpleNamespace(name="pcx")
    closure, copied, infos, imports, stub_of = prepare([by_name[n][0] for n in NAMES], who, own)
    roots = {by_name[n][0] for n in NAMES}
    from .gen_overrides import closure_copies
    deps = closure_copies(copies, closure, roots)
    if any(infos[f][3] for f in copied):
        raise RuntimeError("pcx: the decoders use the x87, which their test does not set up")
    init = {}
    for f in copied:
        init.update(infos[f][4])
    refs = {places[n]: 4 for n in ("default_palette", "screen_bits", "jgl", "surface_creating", "pcx_list_palette",
                                   "default_font", "surface_markup")}
    refs[places["palette_list"]] = 0x20
    for n in ("search_path_folder", "search_path_base", "search_path_last"):
        refs[places[n]] = 0x100
    # The reader's extension, whose address Steam's takes as an immediate,
    # with its bytes.
    refs[places["str_pcx"]] = 5
    init[relocated(places["str_pcx"])] = img.read(places["str_pcx"], 5)
    # GOG's add of the palette list's template takes its vbtables' addresses
    # as immediates and reads the virtual base's offset through them, as the
    # flc test's open does: the image's bytes of what an address taken
    # points to.
    from .gen_overrides import data_refs
    for f in copied:
        for b in prog.functions[f].blocks.values():
            for ins in b.insns:
                for a in data_refs(img, ins.i)[1]:
                    init[relocated(a)] = img.read(a, 8)
                    refs[a] = max(refs.get(a, 1), 8)
    data_places(copied, refs)
    check_places("the pcx test", refs, relocated)
    at = {n: relocated(a) for n, a in places.items()}
    from .gen_overrides import import_slots, root_copy
    slots = {relocated(a): stub_of[n] for a, n in imports.items()}
    objects = {n: guest(f"PCX_{n}", g) for n, (g, _, _) in guests().items()}
    helpers = [guest(n, g) for n, g in driver_guests().items()]

    own_copies = {n: copy_snippet(EXE, by_name[n][0], infos[by_name[n][0]], prefix=f"X_{n}", callees="O")
                  for n in NAMES}
    for n, s in own_copies.items():
        hand_written[s.name] = f"civ3_tested_{n}"
    # The bits of ecx and edx that each function keeps.
    kept = {}
    for n in NAMES:
        ov = by_name[n][1]
        parts = registers.ALL if ov.frame else registers.parse(ov.keeps_registers)
        kept[n] = (registers.part_bits(parts >> 3 & 7), registers.part_bits(parts >> 6 & 7))
    sides = [("hand-written", driver("PCX_drive_hand_written", {n: s.name for n, s in own_copies.items()}, kept),
              list(own_copies.values())),
             ("recompiled", driver("PCX_drive_recompiled", {n: root_copy(copies, by_name[n][0]).name for n in NAMES},
                                  kept),
              [])]

    os.makedirs(data_dir, exist_ok=True)
    rng = random.Random(f"pcx:{release}")
    cases: list[tuple[str, list[Case]]] = [("edge cases", [c for _, c in edge_cases(rng, release)]),
                                           ("lines", [c for _, c in line_cases()]),
                                           ("surface", [c for _, c in surface_cases(rng)]),
                                           ("reader", [c for _, c in read_cases(rng)])]
    corpus_cases = []
    for path, size in corpus_files(corpus):
        key = hashlib.sha1(open(path, "rb").read()).hexdigest()
        link = os.path.join(data_dir, key + ".pcx")
        if not os.path.islink(link) or os.readlink(link) != os.path.abspath(path):
            if os.path.lexists(link):
                os.unlink(link)
            os.symlink(os.path.abspath(path), link)
        corpus_cases.append((size, corpus_case(path, size, link)))
    # The files in tests of about the same bytes each, so that the driver
    # processes share them out evenly.
    batch, total = [], 0
    for size, c in corpus_cases:
        batch.append(c)
        total += size
        if total >= 0x400000:
            cases.append((f"files {len(cases)}", batch))
            batch, total = [], 0
    if batch:
        cases.append((f"files {len(cases)}", batch))

    tests = []
    for desc, cs in cases:
        for who_, drv, extra in sides:
            ret = f"R_PCX_{len(tests)}"
            snip = Snippet(["popfd"] + T.save_esp(True) + [f"call {drv.name}", f"{ret}:"] + T.restore_esp(True)
                           + ["ret"])
            snip.deps = [drv] + extra + deps + list(stub_of.values()) + \
                list(objects.values()) + helpers

            def make(rng_, st, index, cs=cs):
                setup(rng_, st, cs[index], {n: s.entry for n, s in objects.items()}, at)
            gen = StateGen([globals_init(init), import_slots(slots)], df=False, indexed=[make])
            tests.append(Test(snip, "overrides", "pcx", f"{who_} {desc}", gen, opts=OPT_FUNC | OPT_NO_DEMAND,
                              nstates=len(cs), ret_label=ret, functions=tuple((EXE, f) for f in copied),
                              state_key=f"overrides:pcx:{desc}", dead=(STACK, ESP0 - T.ESP_SHIFT + 4), keeps=keeps,
                              big=True, limits=LIMITS))
    return sorted(tests, key=lambda t_: -t_.nstates)
