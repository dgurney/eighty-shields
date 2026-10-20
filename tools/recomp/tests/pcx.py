"""The overrides suite's test of the engine's PCX decoders
(civ3/engine/pcx.cpp, docs/re/engine.md, "PCX images"): the overrides that
overrides.toml marks `test = "pcx"`.

The decoders and the dotted lines work on jgl's surfaces and palettes
through their methods, and the decoders make their surfaces through the
engine's: random states of their arguments would make none of them, so the
test builds a world in the BIG region (harness.BIG): the engine's surface
with a jgl surface whose methods are guest functions (its pixels, pixel
addresses, pitch, format and clip RECT, which the world sets), palettes with
a jgl palette and its lookup tables, and stubs of the game functions that
would need the rest of the engine (the surface's creation, which sizes the
jgl surface, and the palette's constructor and destructor, the flc test's
where it has them, whose jgl palette the world picks: the game's has
none). The jgl surface's unlock, which the functions call after writing,
goes on with an FNV-1a hash of the surface's pixels in the call log, and
the jgl palette's SetRGB with one of the colours it is given, so that the
pixels and the palette are compared after every call.

Each state is a script of calls that a driver runs: the front end, the two
decoders and the four lines, and writes of dwords between them. After each
call it notes eax, ecx and edx and a hash of the jgl surface's fields. A
later call writes over an earlier one's frame, which the test compares
after the last, so each state makes one call. The states are:
- every PCX of the installs (the one tested and the checkout's game_steam/
  and game_gog/), each content once, through the front end as the game
  decodes them, into 8 bits or (as its hash picks) 16 bits, with a palette
  or without, of either format and pitch;
- PCX files made for the edge cases: runs of every count (0 among them),
  literal bytes, runs across the ends of lines and of the image, odd widths,
  the optional prefix, headers that are not 8-bit RLE PCX or of another
  version, bits and planes, palettes loaded at offsets that wrap around or
  are negative, the surface's creation or its pixels failing, and files cut
  short;
- the lines: horizontal and vertical, of both depths, either way round, out
  of the clip RECT, clipped, empty, outside the surface, of palette indices
  through each format's table or of pixels, and without a jgl surface.
"""

from __future__ import annotations

import hashlib
import os
import random
import struct
import types
from dataclasses import dataclass

from . import flc, templates as T
from .flc import hash_bytes, log_eax, with_registers
from .gen_funcs import copy_snippet, globals_init
from .harness import BIG, ESP0, M32, OPT_FUNC, OPT_NO_DEMAND, STACK, Snippet, StateGen, Test

EXE = "Civ3Conquests.exe"
NAMES = ("pcx_decode", "pcx_decode16", "pcx_decode8", "dotted_hline16", "dotted_vline16", "dotted_hline8",
         "dotted_vline8")

# The world, at the start of BIG: what the stubs and guest methods read. The
# engine surface's delegate, surface_create's result (0 for success) and
# the extra pixels of the pitch it gives. The palette's constructor and
# destructor are the flc test's stubs where it has them (stubs are shared by
# entry: the constructor, and GOG's destructor), so the world has that
# test's places for the jgl palette that the decoder's local palette gets,
# the one that the engine palettes' slot 0 makes, and the palettes'
# vtable.
W_DELEGATE, W_CREATE, W_PITCH_EXTRA = (BIG + 4 * k for k in range(3))
W_LOCAL_JGL, W_JGL_PALETTE, VT_PALETTE = flc.W_CONSTRUCTED_JGL, flc.W_JGL_PALETTE, flc.VT_PALETTE
# The objects: the engine surfaces (one without a jgl surface), the jgl
# surface (below), palettes with and without their jgl palette, and the jgl
# palette (vtable, lookup tables).
SURF_AT, SURF_NONE = BIG + 0x100, BIG + 0x120
JGL_SURF = BIG + 0x140
PALETTE_AT, PALETTE_EMPTY = BIG + 0x200, BIG + 0x260
JGL_PAL = BIG + 0x2c0
VTABLES = BIG + 0x600  # 0x100 bytes each, after the flc test's
VT_SURF, VT_JGL, VT_JGLPAL = (VTABLES + 0x100 * k for k in range(3))
SCRIPT = BIG + 0x1000
LOG_AREA, LOG_AREA_SIZE = BIG + 0x10000, 0x10000
LUTS = BIG + 0x20000  # the RGB555 table, then the RGB565 one
QUEUE = BIG + 0x21000
MALLOC_HEAP, MALLOC_HEAP_SIZE = BIG + 0x22000, 0x8000
IN = BIG + 0x100000  # the file's bytes, up to 2 MiB
PIX, PIX_SIZE = BIG + 0x300000, 0xC00000  # the jgl surface's pixels, to the end of BIG
# The jgl surface's fields that its guest methods use: the pixels, width
# and height, pitch in pixels, the pixel format (bits, then 0 for RGB555 or
# 1 for RGB565), the clip RECT, and what LockBits gives.
J_PIXELS, J_WIDTH, J_HEIGHT, J_PITCH, J_BITS, J_FORMAT, J_CLIP, J_LOCK = 4, 8, 0xc, 0x10, 0x14, 0x18, 0x1c, 0x2c
JGL_FIELDS = 0x30
# The sizes surface_create accepts: within the pixels at 16 bits.
MAX_SIDE = 0x4000

# The script: operations of OP_SIZE bytes, (op, object in ecx, five
# arguments, the object whose bytes the note hashes).
OP_END, OP_SET, OP_DECODE, OP_DECODE16, OP_DECODE8, OP_HLINE16, OP_VLINE16, OP_HLINE8, OP_VLINE8 = range(9)
CALLS = ((OP_DECODE, "pcx_decode", 5), (OP_DECODE16, "pcx_decode16", 5), (OP_DECODE8, "pcx_decode8", 5),
         (OP_HLINE16, "dotted_hline16", 4), (OP_VLINE16, "dotted_vline16", 4), (OP_HLINE8, "dotted_hline8", 4),
         (OP_VLINE8, "dotted_vline8", 4))
OP_SIZE = 32
SCRIPT_MAX = (LOG_AREA - SCRIPT) // OP_SIZE

PREFIX = b"monkey sweats on a tuesday\0"
# Unicorn's (translation blocks) and the lifted code's (seconds) limits: the
# largest files have millions of pixels.
LIMITS = (0x80000000, 120)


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


def guests():
    """The guest methods of the world's objects, by name: (Guest, the vtable
    slot it fills, the vtable). Each call is recorded, with eax and edx."""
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
    out = {
        "surface_delegate": (Guest(0, (f"mov eax, dword ptr [{W_DELEGATE:#x}]", "ret"), this=True), 0x10, VT_SURF),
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
    }
    return {n: (Guest(g.nargs, with_registers(g.body), this=g.this), slot, vt) for n, (g, slot, vt) in out.items()}


def stubs(release: str) -> dict:
    """The game functions that the test stubs, by their overrides.toml
    names: their Guests, which log eax and edx too, and the flc test's
    stubs of the palette's constructor and (GOG's) destructor. Steam's
    surface_lock16 is the original's code but for its tail jump through the
    jgl surface's vtable, which the tester cannot copy, here a call."""
    from .gen_overrides import Guest
    # create(width, height, bits): the world's error, or the jgl surface
    # sized, its pitch the width and the world's extra pixels; sizes that
    # its pixels cannot hold are refused (0x17).
    create = (f"mov eax, dword ptr [{W_CREATE:#x}]", "test eax, eax", "jnz 9f", "mov edx, dword ptr [ecx+4]",
              "test edx, edx", "jz 9f", "mov eax, dword ptr [esp+4]", f"cmp eax, {MAX_SIDE}", "ja 8f",
              f"mov dword ptr [edx+{J_WIDTH}], eax", f"add eax, dword ptr [{W_PITCH_EXTRA:#x}]",
              f"mov dword ptr [edx+{J_PITCH}], eax", "mov eax, dword ptr [esp+8]", f"cmp eax, {MAX_SIDE}", "ja 8f",
              f"mov dword ptr [edx+{J_HEIGHT}], eax", f"imul eax, dword ptr [edx+{J_PITCH}]",
              f"cmp eax, {PIX_SIZE // 2 - 0x10000:#x}", "ja 8f", "mov eax, dword ptr [esp+12]",
              f"mov dword ptr [edx+{J_BITS}], eax", "xor eax, eax", "jmp 9f", "8:", "mov eax, 0x17", "9:", "ret 12")
    out = {"surface_create": Guest(3, create, this=True)}
    if release == "steam":
        out["palette_destruct"] = Guest(0, ("ret",), this=True)
        out["surface_lock16"] = Guest(0, ("mov ecx, dword ptr [ecx+4]", "test ecx, ecx", "jne 1f", "xor eax, eax",
                                          "ret", "1:", "mov eax, dword ptr [ecx]", "call dword ptr [eax+0x20]",
                                          "ret"), this=True)
    own = {n: Guest(g.nargs, with_registers(g.body), this=g.this) for n, g in out.items()}
    shared = flc.stubs(release)
    return own | {n: shared[n] for n in ("palette_construct", "palette_destruct") if n in shared}


def driver(name: str, targets: dict[str, str]) -> Snippet:
    """The driver at label `name`: it runs the script at SCRIPT, calling
    targets[fn] for the operations, and notes each call (PCX_note) with its
    index, a hash of the operation's object (PCX_hash) and eax, ecx and edx
    on return. It returns the number of operations."""
    lines = [f"{name}:", "push ebx", "push esi", "push edi", "push ebp", f"mov esi, {SCRIPT:#x}", "xor ebp, ebp",
             "10:", "mov eax, dword ptr [esi]", f"cmp eax, {OP_SET}", "jne 11f", "mov ecx, dword ptr [esi+4]",
             "mov edx, dword ptr [esi+8]", "mov dword ptr [ecx], edx", "jmp 18f", "11:"]
    for op, fn, nargs in CALLS:
        lines += [f"cmp eax, {op}", f"jne {20 + op}f"] + \
                 [f"push dword ptr [esi+{8 + 4 * k}]" for k in reversed(range(nargs))] + \
                 ["mov ecx, dword ptr [esi+4]", f"call {targets[fn]}", "jmp 17f", f"{20 + op}:"]
    lines += ["jmp 19f",
              "17:", "push edx", "push ecx", "push eax", f"push {JGL_FIELDS:#x}", "push dword ptr [esi+28]",
              "call PCX_hash", "add esp, 8", "push eax", "push ebp", "call PCX_note", "add esp, 20",
              "18:", f"add esi, {OP_SIZE}", "inc ebp", "jmp 10b",
              "19:", "mov eax, ebp", "pop ebp", "pop edi", "pop esi", "pop ebx", "ret"]
    return Snippet(lines, name=name)


def driver_guests():
    """The driver's helpers: PCX_note records its arguments in the call log,
    and PCX_hash(address, bytes) is an FNV-1a hash of the bytes."""
    from .gen_overrides import Guest
    return {"PCX_note": Guest(5, ("ret",)),
            "PCX_hash": Guest(2, ("push esi", "push ebx", "mov ebx, dword ptr [esp+16]")
                              + tuple(hash_bytes("dword ptr [esp+12]", "ebx")) + ("pop ebx", "pop esi", "ret"),
                              recorded=False)}


# ------------------------------------------------------- the states


class Script:
    def __init__(self):
        self.ops = bytearray()

    def op(self, code: int, obj: int = SURF_AT, args=(), watch: int = JGL_SURF):
        vals = [code, obj] + list(args) + [0] * (5 - len(args)) + [watch]
        self.ops += b"".join((v & M32).to_bytes(4, "little") for v in vals)
        return self

    def set(self, addr: int, value: int):
        return self.op(OP_SET, addr, [value])

    def decode(self, size: int, palette: int = PALETTE_AT, first: int = 0, count: int = 256, op: int = OP_DECODE,
               data: int = IN, obj: int = SURF_AT):
        return self.op(op, obj, [data, size, palette, first, count])

    def line(self, op: int, a: int, b: int, across: int, colour: int, obj: int = SURF_AT):
        """A horizontal line (a, b, across) or a vertical one (across, a, b)."""
        args = [a, b, across] if op in (OP_HLINE16, OP_HLINE8) else [across, a, b]
        return self.op(op, obj, args + [colour])

    def bytes(self) -> bytes:
        if len(self.ops) // OP_SIZE >= SCRIPT_MAX:
            raise ValueError(f"pcx: a script of {len(self.ops) // OP_SIZE} operations is too long")
        return bytes(self.ops) + bytes(OP_SIZE)


@dataclass
class Case:
    """A state: the file (bytes, or the path of a file the driver reads), the
    script and the world: the delegate, the screen's bits, the format, the
    pitch's extra pixels, surface_create's result, whether LockBits gives
    the pixels, whether the decoder's local palette has a jgl palette, the
    default palette, and the jgl surface's size, bits and clip RECT before
    the script."""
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
    w32(BIG, JGL_SURF if case.delegate else 0, case.create, case.pitch_extra)
    w32(W_LOCAL_JGL, JGL_PAL if case.local_jgl else 0)
    w32(W_JGL_PALETTE, JGL_PAL)
    w32(SURF_AT, VT_SURF, JGL_SURF)
    w32(SURF_NONE, VT_SURF, 0)
    width, height, bits = case.surface
    clip = case.clip or (0, 0, width, height)
    w32(JGL_SURF, VT_JGL, PIX, width, height, width + case.pitch_extra, bits, case.rgb565, *clip,
        PIX if case.locks else 0)
    w32(PALETTE_AT, VT_PALETTE, JGL_PAL)
    w32(PALETTE_EMPTY, VT_PALETTE, 0)
    w32(JGL_PAL, VT_JGLPAL, LUTS, LUTS + 0x200)
    st.write(LUTS, rng.randbytes(0x400))
    for name, (_, slot, vtable) in guests().items():
        w32(vtable + slot, entries[name])
    w32(places["default_palette"], case.default_palette)
    w32(places["screen_bits"], case.screen_bits)
    st.write(SCRIPT, case.script.bytes())
    # The generic stubs' thread, heap, call log and queue of results.
    for a, v in ((G.TLS, 0), (G.LAST_ERROR, 0), (G.THREAD_ID, 1), (G.HEAP, MALLOC_HEAP),
                 (G.HEAP_START, MALLOC_HEAP), (G.HEAP_END, MALLOC_HEAP + MALLOC_HEAP_SIZE), (G.ALLOC_LEFT, M32),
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
    """A PCX of the installs, decoded through the front end: into 8 bits, or
    into 16 bits for one in four, with the palette or without, of either
    format and pitch, as its hash picks."""
    with open(path, "rb") as f:
        pick = hashlib.sha1(f.read()).digest()
    sixteen = pick[0] & 3 == 0
    palette = 0 if pick[1] & 3 == 0 else PALETTE_AT
    first, count = ((0, 256), (0, 256), (10, 236), (0, 128))[pick[2] & 3]
    s = Script().decode(size, palette, first, count)
    return Case(link, s, delegate=sixteen, screen_bits=16, rgb565=pick[3] & 1, pitch_extra=pick[4] % 5)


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
    # address of its call, so only without one.
    for first, count in ((0, 256), (0, 0), (5, 3), (250, 10), (0x80, 128), (-3, 5), (-300, 4), (7, -2), (255, 1),
                         (-40, 30)):
        for op in (OP_DECODE, OP_DECODE16):
            for palette in (PALETTE_AT, PALETTE_EMPTY, 0):
                if palette and (first + count > 256 and release == "gog" or first == -40):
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


def pcx_tests(game: dict, entries: dict[str, int], release: str, img, prog, prepare, data_places, check_places,
              copies: dict[int, Snippet], relocated, places: dict[str, int], hand_written: dict[str, str], guest,
              corpus: list[str], data_dir: str) -> list[Test]:
    """The PCX decoders' tests, of the hand-written functions and of the
    recompiled ones, if overrides.toml lists them for this test: `entries`
    are the entries of overrides.toml's functions, `places` the game
    addresses of the named globals, which the copies use at their relocated
    places; `corpus` the files and directories to look for PCX files in;
    `data_dir` where the links to them go (the driver cannot read paths with
    white space)."""
    from .gen_funcs import label
    by_name = {ov.name: (va, ov) for va, ov in game.items() if ov.test == "pcx"}
    if not by_name:
        return []
    if set(by_name) != set(NAMES):
        raise RuntimeError(f"pcx: overrides.toml has test = \"pcx\" for {', '.join(sorted(by_name))}, not "
                           f"{', '.join(NAMES)}")
    own = {entries[n]: (n, g) for n, g in stubs(release).items()}
    who = types.SimpleNamespace(name="pcx")
    closure, copied, infos, imports, stub_of = prepare([by_name[n][0] for n in NAMES], who, own)
    if any(infos[f][3] for f in copied):
        raise RuntimeError("pcx: the decoders use the x87, which their test does not set up")
    init = {}
    for f in copied:
        init.update(infos[f][4])
    refs = {places[n]: 4 for n in ("default_palette", "screen_bits")}
    data_places(copied, refs)
    check_places("the pcx test", refs, relocated)
    at = {n: relocated(a) for n, a in places.items()}
    from .gen_overrides import import_slots
    slots = {relocated(a): stub_of[n] for a, n in imports.items()}
    objects = {n: guest(f"PCX_{n}", g) for n, (g, _, _) in guests().items()}
    helpers = [guest(n, g) for n, g in driver_guests().items()]

    own_copies = {n: copy_snippet(EXE, by_name[n][0], infos[by_name[n][0]], prefix=f"X_{n}", callees="O")
                  for n in NAMES}
    for n, s in own_copies.items():
        hand_written[s.name] = f"civ3_tested_{n}"
    sides = [("hand-written", driver("PCX_drive_hand_written", {n: s.name for n, s in own_copies.items()}),
              list(own_copies.values())),
             ("recompiled", driver("PCX_drive_recompiled", {n: label(EXE, by_name[n][0], "O") for n in NAMES}), [])]

    os.makedirs(data_dir, exist_ok=True)
    rng = random.Random(f"pcx:{release}")
    cases: list[tuple[str, list[Case]]] = [("edge cases", [c for _, c in edge_cases(rng, release)]),
                                           ("lines", [c for _, c in line_cases()])]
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
            snip.deps = [drv] + extra + [copies[f] for f in closure] + list(stub_of.values()) + \
                list(objects.values()) + helpers

            def make(rng_, st, index, cs=cs):
                setup(rng_, st, cs[index], {n: s.entry for n, s in objects.items()}, at)
            gen = StateGen([globals_init(init), import_slots(slots)], df=False, indexed=[make])
            tests.append(Test(snip, "overrides", "pcx", f"{who_} {desc}", gen, opts=OPT_FUNC | OPT_NO_DEMAND,
                              nstates=len(cs), ret_label=ret, functions=tuple((EXE, f) for f in copied),
                              state_key=f"overrides:pcx:{desc}", dead=(STACK, ESP0 - T.ESP_SHIFT + 4), frame=True,
                              big=True, limits=LIMITS))
    return sorted(tests, key=lambda t_: -t_.nstates)
