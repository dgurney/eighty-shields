"""The overrides suite's test of the engine's FLC decoder
(civ3/engine/flc.cpp, docs/re/engine.md, "FLC animations"): the overrides
that overrides.toml marks `test = "flc"`.

The decoder works on objects of the rest of the engine through their
methods: the mapped file that holds the FLC, jgl's sprites that the frames
decode into, the palettes that the colour chunks load, and the player that
the FLC sets up after open. Random states of the functions' arguments would
make none of them, so the test builds a world in the BIG region
(harness.BIG): the FLC, its file's bytes, guest objects whose vtables hold
guest functions for those methods, and the stubs of the game functions the
decoder calls that would need the rest of the engine (the mapped file's
constructor, operator new and delete, the palette's constructor and
destructor, the player's constructor and its setup after open, which here
gives the player the world's sprite and cache, and the sprite's copy from
the cache). The mapped file's open, which is hand-written too, maps the
world's bytes through stubs of the Win32 functions it calls
(import_stub_bodies). The jgl sprite's `written`, which the handlers call after
writing the pixels, goes on with an FNV-1a hash of the sprite's pixels in
the call log, and the jgl palette's SetRGB with one of the entries, so that
the pixels and the palette are compared after every chunk.

Each state is a script of calls that a driver runs: the FLC's constructor,
open, decode_frame and close, and writes of dwords between them (the
objects the FLC owns for close, another player). After each call it notes
the result and a hash of the FLC or of the player the call played, and
keeps of ecx and edx what the function keeps (all of them with
`frame = true`, else the parts its `keeps` lists). The states are:
- every FLC of the installs (the one tested and the checkout's game_steam/
  and game_gog/), each content once, opened and decoded frame by frame,
  every direction through its ring frame back to its first, each a test of
  its own;
- FLCs made for the edge cases: every chunk type (DELTA_FLC's line skips,
  last bytes, copies and fills, also of -128 words, BYTE_RUN's copies,
  repeats and empty packets, COLOR_256 and COLOR_64 packets of 256 entries
  and with skips, BLACK, FLI_COPY, DELTA_FLI and unknown types, frames
  inside frames), Civ3's files and others, which get a header of the
  decoder's own, odd widths, direction masks, open's flags and palette modes
  (the palette list empty or not, with an arena or its virtual
  base's), its failures (the file not found, not FLC, not 8 bits, each
  allocation failing), open without a path, decode_frame's directions and
  frames out of range and -1, a target sprite, another player, the
  player's cache, close with the objects the FLC owns, and a header without
  directions or frames, which divides by zero;
- corrupt FLCs: chunk sizes and counts that are wrong, lines and packets
  that run past the frame, and files cut short, which the index and the
  decoder read past (empty frames follow the cut, so that they end).

The comparisons are those of the rest of the suite (gen_overrides): the
hand-written functions and the recompiled ones, each against the originals
under Unicorn from the same states; the memory, which holds the call log,
and the frames below the driver. GOG's palette loader copies with SSE2 when
the CPU-info code has set its flag, which it does on every host, and the
hand-written loader leaves the frame that path leaves (docs/re/gog.md,
3.3): the states set the flag.
"""

from __future__ import annotations

import hashlib
import os
import random
import struct
import types
from dataclasses import dataclass

from .. import registers
from . import templates as T
from .gen_funcs import copy_snippet, globals_init
from .harness import BIG, ESP0, M32, OPT_FUNC, OPT_NO_DEMAND, STACK, Snippet, StateGen, Test

EXE = "Civ3Conquests.exe"
NAMES = ("flc_construct", "flc_close", "flc_load", "flc_index", "flc_open", "flc_next_frame", "flc_decode_frame",
         "flc_chunk", "flc_color", "flc_delta_flc", "flc_black", "flc_byte_run", "flc_fli_copy", "flc_delta_fli")
# The functions the driver calls; it reaches the others through them.
DRIVEN = ("flc_construct", "flc_open", "flc_decode_frame", "flc_close")

# The world, at the start of BIG: the fields the stubs and guest objects
# read. The file's bytes and size, whether the mapped file opens and the
# handle it gets, operator new's heap (the next free byte and the end) and
# how many blocks it gives before one fails, the next palette of the pool
# that the palette list makes, the jgl palette that the palettes'
# slot 0 makes, and the jgl sprite and the cache that the player gets.
W_DATA, W_SIZE, W_OPEN, W_HANDLE, W_HEAP, W_HEAP_END, W_NEWS_LEFT, W_POOL = (BIG + 4 * k for k in range(8))
W_JGL_PALETTE, W_SPRITE, W_CACHE = BIG + 0x20, BIG + 0x24, BIG + 0x28
# The jgl palette that the palette's constructor gives a palette: none, as
# the game's does. The pcx test, which shares the stub, sets one (pcx.py).
W_CONSTRUCTED_JGL = BIG + 0x2c
# The objects: the FLC, another player, a target sprite, the jgl sprites
# (vtable, pixels, width, height), the jgl palette (vtable, entries), a
# palette with its jgl palette made, the objects the FLC can own, the
# vtables, the palettes' pool, the cache's sprites, the list's vbtable and
# virtual base, an arena and its buffer.
FLC_AT, PLAYER_AT, TARGET_AT = BIG + 0x100, BIG + 0x200, BIG + 0x280
JGL_MAIN, JGL_TARGET, JGL_PAL = BIG + 0x300, BIG + 0x320, BIG + 0x340
PALETTE_AT = BIG + 0x360
OWNED_AT = BIG + 0x3c0  # four objects of a vtable each
VTABLES = BIG + 0x400  # 0x40 bytes each
POOL = BIG + 0x800  # palettes of 0x58 bytes
POOL_COUNT = 16
CACHE = BIG + 0x1000  # 32 sprites of 0x2c bytes
LIST_BASE = BIG + 0x1600  # the vbtable, and the virtual base (its vtable and arena)
ARENA_AT, ARENA_BUFFER, ARENA_SIZE = BIG + 0x1700, BIG + 0x1800, 0x800
NODES = BIG + 0x2000  # the list's nodes and items, when it has some
PATH = BIG + 0x3000
SCRIPT = BIG + 0x4000
LOG_AREA, LOG_AREA_SIZE = BIG + 0x10000, 0x10000
PAL_STORE = BIG + 0x20000  # the jgl palette's entries
PIX_MAIN, PIX_TARGET = BIG + 0x21000, BIG + 0x41000  # 0x20000 bytes each, past the largest frame
QUEUE = BIG + 0x61000  # the queue of results of the generic stubs (MessageBoxA)
MALLOC_HEAP, MALLOC_HEAP_SIZE = BIG + 0x70000, 0x8000  # the generic malloc's (the palette list's nodes)
IN = BIG + 0x80000  # the file's bytes
HEAP, HEAP_END = BIG + 0x600000, BIG + 0x1000000
# The vtables' places, by object.
VT_SPRITE, VT_PAL, VT_PALETTE, VT_FILE, VT_OWNED, VT_LIST = (VTABLES + 0x40 * k for k in range(6))

# The script: operations of OP_SIZE bytes, (op, object in ecx, four
# arguments, the object whose bytes the note hashes).
OP_END, OP_SET, OP_CONSTRUCT, OP_OPEN, OP_DECODE, OP_CLOSE = range(6)
OP_SIZE = 28
SCRIPT_MAX = (LOG_AREA - SCRIPT) // OP_SIZE

FNV_PRIME = 0x01000193
FLC_SIZE, PALETTE_SIZE, SPRITE_SIZE = 0x84, 0x58, 0x2c
FRAME, CIV3, MAGIC = 0xF1FA, 0xF1F1F2F2, 0xAF12
COLOR_256, DELTA_FLC, COLOR_64, DELTA_FLI, BLACK, BYTE_RUN, FLI_COPY = 4, 7, 11, 12, 13, 15, 16
# open's flags and palette modes (civ3/include/civ3/engine/flc.h).
COPY, CACHED = 4, 2
OWN_PALETTE, FROM_LIST = 1, 2
# Unicorn's (translation blocks) and the lifted code's (seconds) limits: the
# largest FLCs have hundreds of frames.
LIMITS = (0x80000000, 60)


# ------------------------------------------------------- the files


def chunk(typ: int, data: bytes, size_delta: int = 0) -> bytes:
    return struct.pack("<IH", 6 + len(data) + size_delta & M32, typ) + data


def frame(chunks: list[bytes], count: int | None = None, size_delta: int = 0) -> bytes:
    body = b"".join(chunks)
    return struct.pack("<IHH8x", 16 + len(body) + size_delta & M32, FRAME,
                       len(chunks) if count is None else count) + body


def flc_file(width: int, height: int, frames: list[bytes], directions: int, per_direction: int, creator: int = CIV3,
             mask: int = 0, magic: int = MAGIC, depth: int = 8, left: int = 0, top: int = 0) -> bytes:
    h = bytearray(0x80)
    struct.pack_into("<IHHHHHH", h, 0, 0, magic, len(frames) - 1, width, height, depth, 0)
    struct.pack_into("<I", h, 0x1a, creator)
    struct.pack_into("<II", h, 0x50, 0x80, 0x80 + len(frames[0]) if frames else 0)
    struct.pack_into("<IIHHHHHH", h, 0x58, 0x1c, 0, directions, per_direction, left, top, width, height)
    struct.pack_into("<I", h, 0x70, mask)
    data = bytes(h) + b"".join(frames)
    return struct.pack("<I", len(data)) + data[4:]


def color(packets: list[tuple[int, bytes]], typ: int = COLOR_256, count: int | None = None) -> bytes:
    """A palette chunk: packets of (entries to skip, their RGB bytes, of up
    to 256 entries, 256 written as 0)."""
    out = struct.pack("<H", len(packets) if count is None else count)
    for skip, rgb in packets:
        out += bytes([skip, len(rgb) // 3 & 0xFF]) + rgb
    return chunk(typ, out)


def delta_flc(lines: list[tuple], count: int | None = None) -> bytes:
    """A DELTA_FLC chunk: lines of (lines to skip before it, its last byte or
    None, packets of (pixels to skip, ("copy", words) or ("fill", word, n)))."""
    out = struct.pack("<H", len(lines) if count is None else count)
    for skip, last, packets in lines:
        if skip:
            out += struct.pack("<H", -skip & 0xFFFF)
        if last is not None:
            out += struct.pack("<H", 0x8000 | last)
        out += struct.pack("<H", len(packets))
        for px, p in packets:
            if p[0] == "copy":
                out += bytes([px, len(p[1])]) + struct.pack(f"<{len(p[1])}H", *p[1])
            else:
                out += bytes([px, -p[2] & 0xFF]) + struct.pack("<H", p[1])
    return chunk(DELTA_FLC, out)


def byte_run(rows: list[list[tuple]]) -> bytes:
    """A BYTE_RUN chunk: rows of packets, (n, byte) repeated or ("copy",
    bytes)."""
    out = b""
    for row in rows:
        out += bytes([len(row) & 0xFF])
        for p in row:
            out += bytes([-len(p[1]) & 0xFF]) + p[1] if p[0] == "copy" else bytes([p[0], p[1]])
    return chunk(BYTE_RUN, out)


def rand_color(rng: random.Random, typ: int = COLOR_256, wrap: bool = False) -> bytes:
    """Packets within the 256 entries (`wrap`: past them, which Steam's loader
    wraps around and GOG's writes past its buffer)."""
    packets, at = [], 0
    while at < 256 and len(packets) < 6:
        skip = rng.randrange(0, 256 - at) if rng.random() < 0.3 else rng.randrange(0, 4)
        if at + skip >= 256 and not wrap:
            break
        n = rng.randrange(1, 257 - min(at + skip, 255)) if not wrap else rng.randrange(1, 257)
        packets.append((skip, rng.randbytes(3 * n)))
        at += skip + n
    return color(packets or [(0, rng.randbytes(3 * 256))], typ)


def rand_delta(rng: random.Random, w: int, h: int, overrun: bool = False) -> bytes:
    """Lines within the frame: skips, the last byte of odd widths, copies and
    fills of words (`overrun`: packets that run past the line)."""
    lines, y = [], 0
    while y < h and len(lines) < 8:
        skip = rng.choice((0, 0, 1, rng.randrange(0, h - y)))
        if y + skip >= h:
            break
        y += skip
        last = rng.randrange(256) if w & 1 and rng.random() < 0.5 else None
        packets, x = [], 0
        while len(packets) < 6:
            px = rng.randrange(0, 4)
            room = (w - x - px) // 2
            if room <= 0 and not overrun:
                break
            n = rng.randrange(1, max(2, min(room, 127) + 1)) if room > 0 else rng.randrange(1, 8)
            if rng.random() < 0.5:
                packets.append((px, ("copy", [rng.randrange(0x10000) for _ in range(n)])))
            else:
                packets.append((px, ("fill", rng.randrange(0x10000), n)))
            x += px + 2 * n
        lines.append((skip, last, packets))
        y += 1
    return delta_flc(lines)


def rand_byte_run(rng: random.Random, w: int, h: int) -> bytes:
    rows = []
    for _ in range(h):
        row, x = [], 0
        while x < w:
            n = min(w - x, rng.randrange(1, 128))
            if rng.random() < 0.1:
                row.append((0, rng.randrange(256)))  # an empty packet
            if rng.random() < 0.5:
                row.append((n, rng.randrange(256)))
            else:
                row.append(("copy", rng.randbytes(n)))
            x += n
        rows.append(row)
    return byte_run(rows)


def edge_chunks(rng: random.Random, w: int, h: int) -> list[bytes]:
    """One of each chunk the decoder knows, and others."""
    return [rand_color(rng, COLOR_256), rand_color(rng, COLOR_64), color([(0, rng.randbytes(768))]),
            color([(5, rng.randbytes(9)), (0, rng.randbytes(3))], COLOR_64),
            rand_delta(rng, w, h), byte_run([[(w, rng.randrange(256))]] * h), rand_byte_run(rng, w, h),
            chunk(FLI_COPY, rng.randbytes(w * h)), chunk(BLACK, b""), chunk(DELTA_FLI, rng.randbytes(40)),
            chunk(0x12, rng.randbytes(20)), chunk(3, b""), chunk(0xCDCD, rng.randbytes(8)),
            delta_flc([(0, None, [(0, ("fill", 0x1234, 128)), (1, ("fill", 0xABCD, 3)), (0, ("copy", [1, 2]))]),
                       (min(3, h - 2), 0x77 if w & 1 else None, []),
                       (0, None, [(255, ("copy", [7])), (0, ("fill", 9, 1))])][:max(1, min(3, h - 1))])]


def edge_flc(rng: random.Random, w: int, h: int, directions: int, per: int, creator: int = CIV3, mask: int = 0,
             nested: bool = False) -> bytes:
    """A file of every chunk spread over its frames, each direction with its
    ring frame."""
    pool = edge_chunks(rng, w, h)
    frames = []
    for d in range(directions):
        for f in range(per + 1):
            k = rng.randrange(0, 4)
            chunks = [pool[(d * 7 + f * 3 + j) % len(pool)] for j in range(k)]
            if f == 0:
                chunks = [byte_run([[(w, d * 16 + 1)]] * h)] + chunks
            if nested and rng.random() < 0.3:
                chunks.append(frame([rand_delta(rng, w, h), chunk(BLACK, b"")]))
            frames.append(frame(chunks))
    return flc_file(w, h, frames, directions, per, creator, mask)


def corrupt_flc(rng: random.Random, w: int, h: int, kind: str) -> bytes:
    """An FLC with a corrupt chunk or count in its second direction's second
    frame: a frame that claims two chunks more than it has (`frame-count`),
    a chunk 8 bytes longer than its size (`chunk-size`), DELTA_FLC packets
    that run past their lines (`overrun`) or a line cut short
    (`delta-lines`), a palette chunk of three packets that has one
    (`color-count`) and an FLI_COPY of half the frame (`copy-short`)."""
    frames = []
    for d in range(2):
        for f in range(4):
            chunks = [byte_run([[(w, d + 1)]] * h)] if f == 0 else [rand_delta(rng, w, h)]
            if (d, f) == (1, 1):
                if kind == "frame-count":
                    frames.append(frame(chunks, count=len(chunks) + 2))
                    continue
                if kind == "chunk-size":
                    chunks.append(chunk(DELTA_FLI, rng.randbytes(16), size_delta=-8))
                if kind == "overrun":
                    chunks = [rand_delta(rng, w, h, overrun=True)]
                if kind == "delta-lines":
                    chunks = [rand_delta(rng, w, h)[:-4] + struct.pack("<HH", 2, 0)]
                if kind == "color-count":
                    chunks = [color([(0, rng.randbytes(6))], count=3)]
                if kind == "copy-short":
                    chunks = [chunk(FLI_COPY, rng.randbytes(w * h // 2))]
            frames.append(frame(chunks))
    return flc_file(w, h, frames, 2, 3)


# ------------------------------------------------------- guest code


def log_eax() -> list[str]:
    """Code that appends eax to the call log and goes on with its hash; it
    keeps every register but edx."""
    from .gen_overrides import LOG_COUNT, LOG_END, LOG_HASH, LOG_PTR
    return [f"inc dword ptr [{LOG_COUNT:#x}]", f"mov edx, dword ptr [{LOG_HASH:#x}]", "xor edx, eax",
            f"imul edx, edx, {FNV_PRIME:#x}", f"mov dword ptr [{LOG_HASH:#x}], edx",
            f"mov edx, dword ptr [{LOG_PTR:#x}]", f"cmp edx, dword ptr [{LOG_END:#x}]", "jae 9f",
            "mov dword ptr [edx], eax", f"add dword ptr [{LOG_PTR:#x}], 4", "9:"]


def with_registers(body: tuple[str, ...]) -> tuple[str, ...]:
    """`body` after code that also logs eax and edx, which the call log does
    not record (only ecx and the arguments), so that the registers at each
    call to the world are compared (the pcx test's)."""
    return ("push edx", "push eax", *log_eax(), "mov eax, dword ptr [esp+4]", *log_eax(), "pop eax", "pop edx",
            *body)


def hash_bytes(address: str, count: str) -> list[str]:
    """Code that leaves in eax an FNV-1a hash of `count` bytes (a register
    other than eax, ecx and esi, which it clears) at `address`, by dwords
    and then bytes. It uses ecx and esi."""
    return [f"mov esi, {address}", f"mov ecx, {count}", "shr ecx, 2", "mov eax, 0x811C9DC5", "jz 2f",
            "1:", "xor eax, dword ptr [esi]", f"imul eax, eax, {FNV_PRIME:#x}", "add esi, 4", "dec ecx", "jnz 1b",
            "2:", f"and {count}, 3", "jz 4f", "3:", "xor al, byte ptr [esi]", f"imul eax, eax, {FNV_PRIME:#x}",
            "inc esi", f"dec {count}", "jnz 3b", "4:"]


def guests():
    """The guest functions of the world's objects, by name: (Guest, the
    vtable slot it fills, the vtable). Each call is recorded, but not eax
    and edx, which are scratch at a call."""
    from .gen_overrides import Guest
    sprite_written = ("push esi", "push ebx", "mov ebx, dword ptr [ecx+8]", "imul ebx, dword ptr [ecx+12]",
                      "push dword ptr [ecx+4]", "pop edx") + tuple(hash_bytes("edx", "ebx")) + tuple(log_eax()) + (
        "pop ebx", "pop esi", "ret 4")
    pal_get = ("push esi", "push edi", "mov esi, dword ptr [ecx+4]", "mov edi, dword ptr [esp+12]", "mov ecx, 0xc0",
               "rep movsd", "pop edi", "pop esi", "ret 12")
    pal_set = ("push esi", "push edi", "push ebx", "mov edi, dword ptr [ecx+4]", "mov esi, dword ptr [esp+16]",
               "mov ecx, 0xc0", "rep movsd", "mov ebx, 0x300", "mov edx, edi", "sub edx, 0x300") + \
        tuple(hash_bytes("edx", "ebx")) + tuple(log_eax()) + ("pop ebx", "pop edi", "pop esi", "ret 12")
    deleting = ("mov eax, ecx", "ret 4")
    out = {
        "sprite_pixels": (Guest(0, ("mov eax, dword ptr [ecx+4]", "ret"), this=True), 0x20, VT_SPRITE),
        "sprite_written": (Guest(1, sprite_written, this=True), 0x24, VT_SPRITE),
        "sprite_width": (Guest(0, ("mov eax, dword ptr [ecx+8]", "ret"), this=True), 0x30, VT_SPRITE),
        "sprite_height": (Guest(0, ("mov eax, dword ptr [ecx+12]", "ret"), this=True), 0x34, VT_SPRITE),
        "pal_get": (Guest(3, pal_get, this=True), 0x10, VT_PAL),
        "pal_set": (Guest(3, pal_set, this=True), 0x14, VT_PAL),
        "palette_make": (Guest(0, ("cmp dword ptr [ecx+4], 0", "jne 1f", f"mov eax, dword ptr [{W_JGL_PALETTE:#x}]",
                                   "mov dword ptr [ecx+4], eax", "1:", "ret"), this=True), 0x00, VT_PALETTE),
        "file_delete": (Guest(1, deleting, this=True), 0x00, VT_FILE),
        "owned_delete": (Guest(1, deleting, this=True), 0x00, VT_OWNED),
        "owned_delete3": (Guest(1, deleting, this=True), 0x0c, VT_OWNED),
        "list_fill": (Guest(1, (f"mov eax, dword ptr [{W_POOL:#x}]", f"add dword ptr [{W_POOL:#x}], {PALETTE_SIZE}",
                                "mov dword ptr [ecx+0x1c], eax", "ret 4"), this=True), 0x00, VT_LIST),
    }
    return out


def stubs(release: str) -> dict:
    """The game functions that the test stubs, by their overrides.toml
    names: their Guests."""
    from .gen_overrides import Guest
    attach = ("mov eax, dword ptr [esp+4]", "mov dword ptr [ecx+4], eax", f"mov eax, dword ptr [{W_SPRITE:#x}]",
              "mov dword ptr [ecx+12], eax", "xor eax, eax", "cmp dword ptr [esp+8], 0", "je 1f",
              f"mov eax, dword ptr [{W_CACHE:#x}]", "1:", "mov dword ptr [ecx+0x34], eax", "xor eax, eax",
              "mov dword ptr [ecx+0x38], eax", "mov dword ptr [ecx+0x3c], eax", "mov dword ptr [ecx+0x40], -1",
              "ret 8")
    # The allocation after W_NEWS_LEFT others fails, and only that one.
    new = ("mov ecx, dword ptr [esp+4]", f"mov eax, dword ptr [{W_NEWS_LEFT:#x}]",
           f"dec dword ptr [{W_NEWS_LEFT:#x}]", "test eax, eax", "jz 2f", f"mov eax, dword ptr [{W_HEAP:#x}]",
           "lea edx, [eax+ecx+7]", "and edx, -8", f"cmp edx, dword ptr [{W_HEAP_END:#x}]", "ja 2f",
           f"mov dword ptr [{W_HEAP:#x}], edx", "jmp 1f", "2:", "xor eax, eax", "1:", "ret")
    out = {
        "operator_new": Guest(1, new),
        "operator_delete": Guest(1, ("ret",)),
        "mapped_file_construct": Guest(0, (f"mov dword ptr [ecx], {VT_FILE:#x}", "mov dword ptr [ecx+4], 0",
                                           "mov dword ptr [ecx+8], -1", "mov dword ptr [ecx+12], 0", "mov eax, ecx",
                                           "ret"), this=True),
        "palette_construct": Guest(0, (f"mov dword ptr [ecx], {VT_PALETTE:#x}",
                                       f"mov eax, dword ptr [{W_CONSTRUCTED_JGL:#x}]", "mov dword ptr [ecx+4], eax",
                                       "mov eax, ecx", "ret"), this=True),
        "flc_player_construct": Guest(0, ("mov eax, ecx", "ret"), this=True),
        "flc_player_attach": Guest(2, attach, this=True),
        "sprite_copy": Guest(1, ("mov eax, ecx", "ret 4"), this=True),
    }
    if release == "steam":
        out["palette_delete"] = Guest(1, ("mov eax, ecx", "ret 4"), this=True)
    else:
        out["palette_destruct"] = Guest(0, ("ret",), this=True)
    return out


def import_stub_bodies(last_error: int) -> dict[str, tuple[tuple[str, ...], int]]:
    """The test's stubs of the Win32 functions that the mapped file opens the
    world's file with, as (body, stack arguments) by name: FindFirstFileA
    and CreateFileA find it if the world says it opens, CreateFileMappingA
    and MapViewOfFile map it, at the world's bytes, and GetFileSize gives its
    size; `last_error` is the stubs' last error."""
    missing = (f"mov dword ptr [{last_error:#x}], 2", "or eax, -1")
    opens = ("xor eax, eax", f"cmp dword ptr [{W_OPEN:#x}], eax", "je 1f", f"mov eax, dword ptr [{W_HANDLE:#x}]")
    return {"FindFirstFileA": (opens + ("xor eax, 0x5a5a", "ret 8", "1:") + missing + ("ret 8",), 2),
            "FindClose": (("mov eax, 1", "ret 4"), 1),
            "CreateFileA": (opens + ("ret 28", "1:") + missing + ("ret 28",), 7),
            "CreateFileMappingA": (("mov eax, dword ptr [esp+4]", "xor eax, 0x1234", "ret 24"), 6),
            "MapViewOfFile": ((f"mov eax, dword ptr [{W_DATA:#x}]", "ret 20"), 5),
            "UnmapViewOfFile": (("mov eax, 1", "ret 4"), 1),
            "CloseHandle": (("mov eax, 1", "ret 4"), 1),
            # GetFileSize(handle, &high): the world's file size.
            "GetFileSize": ((f"mov eax, dword ptr [{W_SIZE:#x}]", "ret 8"), 2)}


def driver(name: str, targets: dict[str, str], kept: dict[str, tuple[int, int]]) -> Snippet:
    """The driver at label `name`: it runs the script at SCRIPT, calling
    targets[fn] for the operations, and notes each call (FLC_note) with its
    index, its result and a hash of the operation's object (FLC_hash). Of
    ecx and edx, which the last call's go on to the end, it keeps the bits
    kept[fn]. It returns the number of operations."""
    calls = ((OP_CONSTRUCT, "flc_construct", 0), (OP_OPEN, "flc_open", 4), (OP_DECODE, "flc_decode_frame", 4),
             (OP_CLOSE, "flc_close", 0))
    lines = [f"{name}:", "push ebx", "push esi", "push edi", "push ebp", f"mov esi, {SCRIPT:#x}", "xor ebp, ebp",
             "10:", "mov eax, dword ptr [esi]", f"cmp eax, {OP_SET}", "jne 11f", "mov ecx, dword ptr [esi+4]",
             "mov edx, dword ptr [esi+8]", "mov dword ptr [ecx], edx", "jmp 18f", "11:"]
    for op, fn, nargs in calls:
        lines += [f"cmp eax, {op}", f"jne {20 + op}f"] + \
                 [f"push dword ptr [esi+{8 + 4 * k}]" for k in reversed(range(nargs))] + \
                 ["mov ecx, dword ptr [esi+4]", f"call {targets[fn]}"] + \
                 [f"and {r}, {m:#x}" for r, m in zip(("ecx", "edx"), kept[fn]) if m != M32] + \
                 ["jmp 17f", f"{20 + op}:"]
    lines += ["jmp 19f",
              "17:", "push eax", f"push {FLC_SIZE:#x}", "push dword ptr [esi+24]", "call FLC_hash", "add esp, 8",
              "pop ecx", "push eax", "push ecx", "push ebp", "call FLC_note", "add esp, 12",
              "18:", f"add esi, {OP_SIZE}", "inc ebp", "jmp 10b",
              "19:", "mov eax, ebp", "pop ebp", "pop edi", "pop esi", "pop ebx", "ret"]
    return Snippet(lines, name=name)


def driver_guests():
    """The driver's helpers: FLC_note records its arguments in the call log,
    and FLC_hash(address, bytes) is an FNV-1a hash of the bytes."""
    from .gen_overrides import Guest
    return {"FLC_note": Guest(3, ("ret",)),
            "FLC_hash": Guest(2, ("push esi", "push ebx", "mov ebx, dword ptr [esp+16]")
                              + tuple(hash_bytes("dword ptr [esp+12]", "ebx")) + ("pop ebx", "pop esi", "ret"),
                              recorded=False)}


# ------------------------------------------------------- the states


class Script:
    def __init__(self):
        self.ops = bytearray()

    def op(self, code: int, obj: int = FLC_AT, args=(), watch: int = FLC_AT):
        vals = [code, obj] + list(args) + [0] * (4 - len(args)) + [watch]
        self.ops += b"".join((v & M32).to_bytes(4, "little") for v in vals)
        return self

    def set(self, addr: int, value: int):
        return self.op(OP_SET, addr, [value])

    def construct(self):
        return self.op(OP_CONSTRUCT)

    def open(self, path: int = PATH, flags: int = 0, palette: int = PALETTE_AT, mode: int = 0):
        return self.op(OP_OPEN, args=[path, flags, palette, mode])

    def decode(self, direction: int, frame_: int, player: int = FLC_AT, target: int = 0):
        return self.op(OP_DECODE, args=[direction, frame_, player, target], watch=player)

    def close(self):
        return self.op(OP_CLOSE)

    def play(self, directions: int, per: int, mask: int = 0, player: int = FLC_AT, target: int = 0):
        """Every direction's frames, then its first again through the ring
        frame."""
        ds = [d for d in range(32) if mask >> d & 1][:directions] if mask else range(directions)
        for d in ds:
            for f in range(per):
                self.decode(d, f, player, target if f == 0 else 0)
            self.decode(d, 0, player)
        return self

    def bytes(self) -> bytes:
        if len(self.ops) // OP_SIZE >= SCRIPT_MAX:
            raise ValueError(f"flc: a script of {len(self.ops) // OP_SIZE} operations is too long")
        return bytes(self.ops) + bytes(OP_SIZE)



@dataclass
class Case:
    """A state: the file (bytes, or the path of a file the driver reads) and
    its size, the script, the sprites' sizes and the world's settings: whether
    the file opens, how many blocks operator new gives, the palette
    list (its nodes and whether it has an arena), and the bytes after the
    file."""
    data: bytes | str
    size: int
    script: Script
    width: int
    height: int
    target: tuple[int, int] = (8, 8)
    opens: bool = True
    news_left: int = M32
    list_nodes: int = 0
    list_arena: bool = False
    after: bytes = b""


def setup(rng: random.Random, st, case: Case, entries: dict[str, int], places: dict[str, int], release: str):
    """Writes `case`'s world into the state `st`; `entries` are the guest
    functions' entries, `places` the relocated places of the named globals."""
    from . import gen_overrides as G

    def w32(a: int, *vals: int):
        st.write(a, b"".join((v & M32).to_bytes(4, "little") for v in vals))

    if isinstance(case.data, str):
        st.write_file(IN, case.data)
    else:
        st.write(IN, case.data)
    if case.after:
        st.write(IN + case.size, case.after)
    w32(BIG, IN, case.size, case.opens, rng.getrandbits(32), HEAP, HEAP_END, case.news_left, POOL)
    w32(W_JGL_PALETTE, JGL_PAL, JGL_MAIN, CACHE, 0)
    tw, th = case.target
    w32(JGL_MAIN, VT_SPRITE, PIX_MAIN, case.width, case.height)
    w32(JGL_TARGET, VT_SPRITE, PIX_TARGET, tw, th)
    w32(JGL_PAL, VT_PAL, PAL_STORE)
    w32(PALETTE_AT, VT_PALETTE, JGL_PAL)
    w32(OWNED_AT, VT_OWNED, VT_OWNED, VT_OWNED, VT_OWNED)
    w32(TARGET_AT + 4, JGL_TARGET)
    # Another player of the FLC, which decodes into the target's jgl sprite.
    w32(PLAYER_AT + 4, FLC_AT)
    w32(PLAYER_AT + 0xc, JGL_TARGET)
    w32(PLAYER_AT + 0x34, 0, 0, 0, M32)
    for k in range(32):
        w32(CACHE + k * SPRITE_SIZE + 4, JGL_TARGET)
    for k in range(POOL_COUNT):
        w32(POOL + k * PALETTE_SIZE, VT_PALETTE, 0)
    for name, (_, slot, vtable) in guests().items():
        w32(vtable + slot, entries[name])
    # The palette list: its virtual base after its vbtable, whose
    # second entry is the base's offset from the list's vbptr.
    lst = places["palette_list"]
    base = LIST_BASE + 0x10
    w32(LIST_BASE, 0, base - (lst + 4))
    w32(base, rng.getrandbits(32), ARENA_AT if case.list_arena and rng.random() < 0.5 else 0)
    w32(ARENA_AT, rng.getrandbits(32), 0, ARENA_BUFFER, ARENA_BUFFER, ARENA_SIZE, ARENA_SIZE)
    nodes = [NODES + 0x40 * k for k in range(case.list_nodes)]
    for k, n in enumerate(nodes):
        w32(n, rng.getrandbits(32), k, NODES + 0x40 * k + 0x20, nodes[(k + 1) % len(nodes)], nodes[k - 1])
    w32(lst, VT_LIST, LIST_BASE, nodes[0] if nodes else rng.getrandbits(32), nodes[-1] if nodes else 0,
        len(nodes), len(nodes) - 1, ARENA_AT if case.list_arena else 0, rng.getrandbits(32))
    w32(places["flc_list_palette"], rng.choice((POOL, rng.getrandbits(32))))
    if release == "gog":
        w32(places["cpu_sse2"], 1)
    path = b"Art\\Units\\Test\\Test.flc\0"
    st.write(PATH, path)
    st.write(SCRIPT, case.script.bytes())
    # The generic stubs' thread, heap, call log and queue of results.
    for a, v in ((G.TLS, 0), (G.LAST_ERROR, 0), (G.THREAD_ID, 1), (G.HEAP, MALLOC_HEAP),
                 (G.HEAP_START, MALLOC_HEAP), (G.HEAP_END, MALLOC_HEAP + MALLOC_HEAP_SIZE), (G.ALLOC_LEFT, M32),
                 (G.TLS_FAILS, 0), (G.LOG_COUNT, 0), (G.LOG_HASH, G.FNV_BASIS), (G.LOG_PTR, LOG_AREA),
                 (G.LOG_END, LOG_AREA + LOG_AREA_SIZE), (G.RESULTS, QUEUE), (G.RESULTS_START, QUEUE),
                 (G.RESULTS_END, QUEUE + 0x40)):
        w32(a, v)
    st.write(QUEUE, bytes(0x40))


def header_of(data: bytes) -> tuple[int, int, int, int, int]:
    """(width, height, directions, frames a direction, mask) as the decoder
    has them after load: a file of another creator than Civ3 gets one
    direction of all its frames."""
    width, height = struct.unpack_from("<HH", data, 8)
    if struct.unpack_from("<I", data, 0x1a)[0] != CIV3:
        return width, height, 1, struct.unpack_from("<H", data, 6)[0], 0
    directions, per = struct.unpack_from("<HH", data, 0x60)
    return width, height, directions, per, struct.unpack_from("<I", data, 0x70)[0]


def corpus_files(roots: list[str]) -> list[tuple[str, int]]:
    """The FLC files under `roots` (files or directories), each content once,
    smallest first: (path, size)."""
    found: dict[str, tuple[int, str]] = {}
    for root in roots:
        paths = [root] if os.path.isfile(root) else \
            [os.path.join(d, f) for d, _, fs in os.walk(root, followlinks=True) for f in fs]
        for p in sorted(paths):
            if not p.lower().endswith(".flc"):
                continue
            with open(p, "rb") as f:
                data = f.read()
            if len(data) >= 0x80 and struct.unpack_from("<H", data, 4)[0] == MAGIC:
                found.setdefault(hashlib.sha1(data).hexdigest(), (len(data), p))
    return [(p, n) for n, p in sorted(found.values())]


def corpus_case(path: str, size: int, link: str) -> Case:
    """An FLC of the installs, decoded frame by frame: with a copy of its
    bytes or its view, now and then with the player's cache, as its hash
    picks."""
    with open(path, "rb") as f:
        data = f.read()
    width, height, directions, per, mask = header_of(data)
    pick = hashlib.sha1(data).digest()[0]
    s = Script().construct().open(flags=(COPY if pick & 1 else 0) | (CACHED if pick & 6 == 6 else 0))
    s.decode(0, -1)
    s.play(directions, per, mask)
    s.close().decode(0, 1)
    return Case(link, size, s, width, height)


def edge_cases(rng: random.Random, release: str) -> list[tuple[str, Case]]:
    """The edge cases, by name."""
    cases = []

    def add(name: str, data: bytes, script: Script, w: int, h: int, **kw):
        cases.append((name, Case(data, len(data), script, w, h, **kw)))

    def standard(directions, per, mask=0, flags=0, target=0, player=FLC_AT, mode=0, palette=PALETTE_AT):
        s = Script().construct().open(flags=flags, palette=palette, mode=mode).decode(0, -1, player)
        s.play(directions, per, mask, player, target)
        # Out of range: past the directions and frames, which wrap around;
        # a negative direction only with a mask, as without one it wraps to
        # a negative index, before the directions' table.
        # Frame -1 does not wrap the direction around.
        for d, f in ((directions + 1, 7), (-1, 2), (0, per + 3), (directions - 1, -1), (5, 1), (0, per - 1),
                     (0, 0)):
            if d >= 0 or mask:
                s.decode(d, f, player, target if f < 0 else 0)
        return s.close().decode(0, 0, player)

    # Every chunk, over sizes and creators, with and without a mask, and
    # open's flags.
    for w, h in ((16, 8), (13, 7), (2, 1), (40, 3)):
        for creator, mask, directions in ((CIV3, 0, 3), (CIV3, 0b1011, 3), (CIV3, 0x80000001, 2), (0, 0, 1),
                                          (0x30314C46, 0, 1)):
            per = 4
            data = edge_flc(rng, w, h, directions, per, creator, mask, nested=w == 16)
            if creator != CIV3:
                directions, per = 1, struct.unpack_from("<H", data, 6)[0]
            for flags in (0, COPY, CACHED, COPY | CACHED):
                add(f"{w}x{h} creator {creator:#x} mask {mask:#x} flags {flags}", data,
                    standard(directions, per, mask, flags), w, h)
            add(f"{w}x{h} creator {creator:#x} mask {mask:#x} target", data,
                standard(directions, per, mask, target=TARGET_AT), w, h, target=(w, h))
            add(f"{w}x{h} creator {creator:#x} mask {mask:#x} another player", data,
                standard(directions, per, mask, CACHED, player=PLAYER_AT), w, h, target=(w, h))
    data = edge_flc(rng, 16, 8, 2, 3)
    # The palette modes.
    for mode in (0, 1, 2, 3):
        for palette in (PALETTE_AT, 0):
            for nodes, arena in ((0, False), (0, True), (2, False), (3, True)) if mode == 2 else ((0, False),):
                add(f"palette mode {mode} {'with' if palette else 'without'} a palette, list of {nodes} "
                    f"{'in an arena' if arena else ''}", data, standard(2, 3, mode=mode, palette=palette), 16, 8,
                    list_nodes=nodes, list_arena=arena)
    s = Script().construct().open(mode=OWN_PALETTE, palette=0).open(mode=OWN_PALETTE, palette=0)
    s.open(mode=FROM_LIST, palette=0).open(mode=FROM_LIST, palette=0).play(2, 3).close()
    add("palette modes in turn", data, s, 16, 8, list_nodes=1)
    # open's failures, and open without a path.
    add("not found", data, Script().construct().open().decode(0, 0).close(), 16, 8, opens=False)
    for k in range(6):
        for mode in (0, 1):
            add(f"allocation {k} fails, palette mode {mode}", data,
                Script().construct().open(flags=COPY, mode=mode, palette=0 if mode else PALETTE_AT)
                .decode(0, 0).close(), 16, 8, news_left=k)
    bad = bytearray(data)
    bad[4:6] = b"\x13\xaf"
    add("not FLC", bytes(bad), Script().construct().open().decode(0, 0).close(), 16, 8)
    bad = bytearray(data)
    bad[0xc:0xe] = b"\x10\x00"
    add("not 8 bits", bytes(bad), Script().construct().open().decode(0, 0).close(), 16, 8)
    add("no path", data, Script().construct().open(path=0).open().open(path=0, flags=CACHED).play(2, 3).close()
        .open(path=0), 16, 8)
    add("open twice", data, Script().construct().open().play(2, 3).open(flags=COPY).play(2, 3).close(), 16, 8)
    # close with the objects the FLC owns.
    s = Script().construct().open(mode=OWN_PALETTE, palette=0)
    for off, obj in ((0x5c, OWNED_AT), (0x60, OWNED_AT + 4), (0x64, POOL + 8 * PALETTE_SIZE),
                     (0x68, POOL + 9 * PALETTE_SIZE), (0x6c, OWNED_AT + 8), (0x70, OWNED_AT + 12)):
        s.set(FLC_AT + off, obj)
    add("close with owned objects", data, s.close().close(), 16, 8)
    # A header without directions or frames: decode_frame divides by zero.
    for directions, per, mask in ((0, 3, 0), (2, 0, 0), (2, 0, 1)):
        zero = flc_file(8, 4, [frame([chunk(BLACK, b"")])] * 4, directions, per, mask=mask)
        add(f"{directions} directions of {per} frames, mask {mask}", zero,
            Script().construct().open().decode(0, 0).close(), 8, 4)
    # Corrupt chunks and counts, and files cut short.
    for kind in ("frame-count", "chunk-size", "overrun", "delta-lines", "copy-short") + \
            (("color-count",) if release == "steam" else ()):
        bad = corrupt_flc(rng, 16, 8, kind)
        add(f"corrupt {kind}", bad, standard(2, 3), 16, 8)
    if release == "steam":
        wrap = flc_file(4, 2, [frame([rand_color(rng, wrap=True), chunk(BLACK, b"")])] * 3, 1, 2)
        add("palette packets past 256 entries", wrap, standard(1, 2), 4, 2)
    # Files cut short after a frame: the index and the decoder go on into
    # empty frames. (Cut inside a frame, the chunk sizes lead anywhere.)
    ends = [0x80]
    while ends[-1] < len(data):
        ends.append(ends[-1] + struct.unpack_from("<I", data, ends[-1])[0])
    for k in (1, 3, 5, 7):
        add(f"cut after frame {k}", data[:ends[k]], standard(2, 3), 16, 8, after=frame([]) * 64)
    return cases


def flc_tests(game: dict, entries: dict[str, int], release: str, img, prog, prepare, data_places, check_places,
              copies: dict[int, Snippet], relocated, places: dict[str, int], hand_written: dict[str, str], guest,
              corpus: list[str], data_dir: str, keeps: dict) -> list[Test]:
    """The FLC decoder's tests, of the hand-written functions and of the
    recompiled ones, if overrides.toml lists them for this test: `entries`
    are the entries of overrides.toml's functions, `places` the game
    addresses of the named globals, which the copies use at their relocated
    places; `corpus` the files and directories to look for FLC files in;
    `data_dir` where the links to them go (the driver cannot read paths with
    white space)."""
    from .gen_funcs import label
    by_name = {ov.name: (va, ov) for va, ov in game.items() if ov.test == "flc"}
    if not by_name:
        return []
    if set(by_name) != set(NAMES):
        raise RuntimeError(f"flc: overrides.toml has test = \"flc\" for {', '.join(sorted(by_name))}, not "
                           f"{', '.join(NAMES)}")
    own = {entries[n]: (n, g) for n, g in stubs(release).items()}
    who = types.SimpleNamespace(name="flc")
    closure, copied, infos, imports, stub_of = prepare([by_name[n][0] for n in DRIVEN], who, own)
    if any(infos[f][3] for f in copied):
        raise RuntimeError("flc: the decoder uses the x87, which its test does not set up")
    init = {}
    for f in copied:
        init.update(infos[f][4])
    refs = {places[n]: 4 for n in ("palette_list", "flc_list_palette") + (("cpu_sse2",) if release == "gog" else ())}
    refs[places["palette_list"]] = 0x20
    # The list's constructors inlined in its add take their vbtables'
    # addresses as immediates and read the virtual base's offset through
    # them: the image's bytes of what an address taken points to.
    from .gen_overrides import data_refs
    for f in copied:
        for b in prog.functions[f].blocks.values():
            for ins in b.insns:
                for a in data_refs(img, ins.i)[1]:
                    init[relocated(a)] = img.read(a, 8)
                    refs[a] = max(refs.get(a, 1), 8)
    data_places(copied, refs)
    check_places("the flc test", refs, relocated)
    at = {n: relocated(a) for n, a in places.items()}
    from .gen_overrides import import_slots
    slots = {relocated(a): stub_of[n] for a, n in imports.items()}
    objects = {n: guest(f"FLC_{n}", g) for n, (g, _, _) in guests().items()}
    helpers = [guest(n, g) for n, g in driver_guests().items()]

    # The bits of ecx and edx that each driven function keeps.
    kept = {}
    for n in DRIVEN:
        ov = by_name[n][1]
        parts = registers.ALL if ov.frame else registers.parse(ov.keeps_registers)
        kept[n] = (registers.part_bits(parts >> 3 & 7), registers.part_bits(parts >> 6 & 7))
    own_copies = {n: copy_snippet(EXE, by_name[n][0], infos[by_name[n][0]], prefix=f"F_{n}", callees="O")
                  for n in DRIVEN}
    for n, s in own_copies.items():
        hand_written[s.name] = f"civ3_tested_{n}"
    sides = [("hand-written", driver("FLC_drive_hand_written", {n: s.name for n, s in own_copies.items()}, kept),
              list(own_copies.values())),
             ("recompiled", driver("FLC_drive_recompiled", {n: label(EXE, by_name[n][0], "O") for n in DRIVEN}, kept), [])]

    os.makedirs(data_dir, exist_ok=True)
    rng = random.Random(f"flc:{release}")
    cases: list[tuple[str, list[Case]]] = [("edge cases", [c for _, c in edge_cases(rng, release)])]
    for path, size in corpus_files(corpus):
        key = hashlib.sha1(open(path, "rb").read()).hexdigest()
        link = os.path.join(data_dir, key + ".flc")
        if not os.path.islink(link) or os.readlink(link) != os.path.abspath(path):
            if os.path.lexists(link):
                os.unlink(link)
            os.symlink(os.path.abspath(path), link)
        cases.append((os.path.basename(path), [corpus_case(path, size, link)]))

    tests = []
    for desc, cs in cases:
        for who_, drv, extra in sides:
            ret = f"R_FLC_{len(tests)}"
            snip = Snippet(["popfd"] + T.save_esp(True) + [f"call {drv.name}", f"{ret}:"] + T.restore_esp(True)
                           + ["ret"])
            snip.deps = [drv] + extra + [copies[f] for f in closure] + list(stub_of.values()) + \
                list(objects.values()) + helpers

            def make(rng_, st, index, cs=cs):
                setup(rng_, st, cs[index], {n: s.entry for n, s in objects.items()}, at, release)
            gen = StateGen([globals_init(init), import_slots(slots)], df=False, indexed=[make])
            tests.append(Test(snip, "overrides", "flc", f"{who_} {desc}", gen, opts=OPT_FUNC | OPT_NO_DEMAND,
                              nstates=len(cs), ret_label=ret, functions=tuple((EXE, f) for f in copied),
                              state_key=f"overrides:flc:{desc}", dead=(STACK, ESP0 - T.ESP_SHIFT + 4), keeps=keeps,
                              big=True, limits=LIMITS))
    # The longest first, so that the driver processes share them out evenly.
    return sorted(tests, key=lambda t_: -t_.nstates)
