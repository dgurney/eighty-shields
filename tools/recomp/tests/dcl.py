"""The overrides suite's test of PKWARE's Data Compression Library
(civ3/dcl/dcl.cpp, docs/re/dcl.md): implode, explode and the CRC-32 that
their callbacks run, the overrides that overrides.toml marks `test = "dcl"`.

They stream their data through the caller's callbacks, which random states
of their arguments would not feed with anything a decompressor can decode,
so the test runs them over data instead: every compressed saved game and
scenario of the installs (the one tested and the checkout's game_gog/) and
their Civ3XInf.dat, and the checkout's saves, explode over
each and implode over what it decompresses to; data made for their
edge cases, among them empty and one-byte inputs, incompressible data, long
runs, repetitions at the largest distance of each dictionary and of the
longest length; streams encoded from random literals and repetitions in
every mode and dictionary size, through every code; and corrupt ones:
truncated, with bad headers, with random bytes after a valid header. Each
is a state of a pair of tests, the hand-written functions and the
recompiled ones, each against the original under Unicorn, as the rest of
the suite (gen_overrides): the output, the return codes, the work buffer
and the frames are compared.

The data is in the BIG region (harness.BIG), whose tests run in driver
processes of their own: the stream (STREAM), the call log (LOG), the work
buffer (WORK, of the random bytes operator new leaves, which the state
writes as the original reads them, at alignments
of 0 to 3), the input (IN) and the output after it. Inputs too large for
the spec are files in the build directory that the driver reads.

The callbacks are guest functions like the game's (saves.md, 0x00607250):
cdecl (buffer, &size, param), where param is the stream, and like the
game's they keep the count of bytes in their param's argument slot and
run the CRC-32 over the buffer with it, which they keep in the stream. The
read callback copies at most `chunk` bytes a call (0: as many as asked), so
that the reads come in every size; the write callback keeps what fits in
the output and counts all. Each call appends to the call log the
callback's tag and the arguments with *size, and goes on with an FNV-1a
hash of them, so that a call with another argument, or one more or less,
fails the state. A local of the library's is logged as a stack address,
not where it is (heap.stack_masked). The hand-written tests'
callbacks call the hand-written crc32, the recompiled tests' the
recompiled one.
"""

from __future__ import annotations

import hashlib
import os
import random
import struct
import sys
from dataclasses import dataclass

from .. import registers
from . import heap
from . import templates as T
from .gen_funcs import copy_snippet, globals_init, label
from .harness import BIG, BIG_SIZE, ECX, EDX, ESP0, M32, OPT_FUNC, OPT_NO_DEMAND, STACK, Snippet, StateGen, Test

EXE = "Civ3Conquests.exe"
NAMES = ("crc32", "implode", "explode")

# The library's codes and results (civ3/include/civ3/dcl/dcl.h).
BINARY, ASCII = 0, 1
DICT_SIZES = {4: 0x400, 5: 0x800, 6: 0x1000}
END_LENGTH = 519  # the length that ends the data
MAX_LENGTH = 518

# The stream's fields, which the callbacks keep: the next input byte and
# how many are left, the most a read gives (0: as many as asked), the next
# output byte and the room left, every byte written, the numbers of reads
# and writes, the CRCs of the bytes read and written, implode's mode and
# dictionary size (the arguments point to them), and the call log's count,
# hash, next entry and end.
S_IN, S_IN_LEFT, S_CHUNK, S_OUT, S_OUT_LEFT, S_OUT_TOTAL, S_READS, S_WRITES = range(0, 0x20, 4)
S_CRC_IN, S_CRC_OUT, S_MODE, S_DICT, S_LOG_COUNT, S_LOG_HASH, S_LOG_PTR, S_LOG_END = range(0x20, 0x40, 4)
STREAM = BIG
LOG, LOG_SIZE = BIG + 0x100, 0x4000
WORK = BIG + 0x8000
WORK_SIZE = {"implode": 0x8DD8, "explode": 0x3134}
IN = BIG + 0x20000
FNV_BASIS, FNV_PRIME = 0x811C9DC5, 0x01000193
# Callback tags in the call log.
TAG_READ, TAG_WRITE = 0xD1, 0xD2

# The edge cases' read sizes: as asked, and some that split the library's
# reads (explode's first read must give more than its 4-byte header).
EDGE_CHUNKS = [0, 1, 5, 0x7FF, 0x801, 0xFFF]
# implode's arguments that are not valid: modes, and dictionary sizes.
BAD_MODES = [2, 0xFF, 0x100, M32]
BAD_DICTS = [0, 0x200, 0x401, 0xFFF, 0x2000, M32]
RANDOM_STATES = 64
# Unicorn's (translation blocks) and the lifted code's (seconds) limits:
# implode runs about a second a megabyte under Unicorn, a few hundred
# million blocks for the largest save.
LIMITS = (0x80000000, 600)


@dataclass(frozen=True)
class Tables:
    """The codes, from the image's tables (explode's copies; implode's are
    the same): each code's bits go least significant first."""
    ascii_bits: bytes
    ascii_codes: tuple[int, ...]
    len_bits: bytes
    len_codes: bytes
    ex_len_bits: bytes
    len_base: tuple[int, ...]
    dist_bits: bytes
    dist_codes: bytes

    @staticmethod
    def of(read) -> "Tables":
        """`read(name)`: the bytes of the named global."""
        return Tables(read("explode_ascii_bits"), struct.unpack("<256H", read("explode_ascii_codes")),
                      read("explode_len_bits"), read("explode_len_codes"), read("explode_ex_len_bits"),
                      struct.unpack("<16H", read("explode_len_base")), read("explode_dist_bits"),
                      read("explode_dist_codes"))

    def length_group(self, length: int) -> int:
        return max(k for k in range(16) if self.len_base[k] <= length - 2)


class BitWriter:
    def __init__(self):
        self.out, self.acc, self.n = bytearray(), 0, 0

    def put(self, value: int, bits: int):
        self.acc |= (value & ((1 << bits) - 1)) << self.n
        self.n += bits
        while self.n >= 8:
            self.out.append(self.acc & 0xFF)
            self.acc >>= 8
            self.n -= 8

    def bytes(self) -> bytes:
        return bytes(self.out) + (bytes([self.acc]) if self.n else b"")


def encode(t: Tables, mode: int, dict_bits: int, ops) -> bytes:
    """A compressed stream: the header, then the ops, ("lit", byte) or
    ("rep", length, distance), a length of END_LENGTH (no distance) ending
    the data; no op ends it otherwise. Encodes what implode's codes allow
    (a distance up to 0x100 after a length of 2, up to 64 << dict_bits after
    the others), whatever the data before it."""
    w = BitWriter()
    for op in ops:
        if op[0] == "lit":
            w.put(0, 1)
            if mode == ASCII:
                w.put(t.ascii_codes[op[1]], t.ascii_bits[op[1]])
            else:
                w.put(op[1], 8)
            continue
        length = op[1]
        k = t.length_group(length)
        w.put(1, 1)
        w.put(t.len_codes[k], t.len_bits[k])
        w.put(length - 2 - t.len_base[k], t.ex_len_bits[k])
        if length == END_LENGTH:
            continue
        shift = 2 if length == 2 else dict_bits
        d = op[2] - 1
        w.put(t.dist_codes[d >> shift], t.dist_bits[d >> shift])
        w.put(d, shift)
    return bytes([mode, dict_bits]) + w.bytes()


def decode(t: Tables, data: bytes) -> bytes | None:
    """What explode makes of a valid stream, or None if it is not one (it
    ends early, or a repetition reaches before the start)."""
    if len(data) < 3 or data[0] not in (BINARY, ASCII) or data[1] not in DICT_SIZES:
        return None
    mode, dict_bits = data[0], data[1]
    lengths = {(t.len_bits[k], t.len_codes[k]): k for k in range(16)}
    dists = {(t.dist_bits[k], t.dist_codes[k]): k for k in range(64)}
    asciis = {(t.ascii_bits[b], t.ascii_codes[b] & ((1 << t.ascii_bits[b]) - 1)): b for b in range(256)}
    pos, acc, n = 2, 0, 0
    out = bytearray()

    def get(bits: int) -> int:
        nonlocal pos, acc, n
        while n < bits:
            if pos == len(data):
                raise EOFError
            acc |= data[pos] << n
            pos += 1
            n += 8
        v = acc & ((1 << bits) - 1)
        acc >>= bits
        n -= bits
        return v

    def prefix(table: dict) -> int:
        v = 0
        for bits in range(1, 17):
            v |= get(1) << (bits - 1)
            if (bits, v) in table:
                return table[bits, v]
        raise ValueError("no code")

    try:
        while True:
            if not get(1):
                out.append(get(8) if mode == BINARY else prefix(asciis))
                continue
            k = prefix(lengths)
            length = t.len_base[k] + get(t.ex_len_bits[k]) + 2
            if length == END_LENGTH:
                return bytes(out)
            shift = 2 if length == 2 else dict_bits
            dist = (prefix(dists) << shift | get(shift)) + 1
            if dist > len(out):
                return None
            start = len(out) - dist
            if length <= dist:
                out += out[start:start + length]
            else:
                out += (out[start:] * ((length + dist - 1) // dist))[:length]
    except (EOFError, ValueError):
        return None


# ------------------------------------------------------- the data


def text(rng: random.Random, n: int) -> bytes:
    """Words of a small vocabulary, now and then with bytes from 0x80 up:
    repetitions of every length, and the ASCII mode's short codes."""
    words = [bytes(rng.choice(b"etaoinshrdlucmfwyp") for _ in range(rng.randrange(1, 9))) for _ in range(40)]
    out = bytearray()
    while len(out) < n:
        out += rng.choice(words) + rng.choice((b" ", b" ", b"\r\n", b", ", bytes([rng.randrange(0x80, 0x100)])))
    return bytes(out[:n])


def mixed(rng: random.Random, n: int) -> bytes:
    """Random bytes, runs and copies of what came before at every distance
    up to beyond the largest dictionary, of every length up to beyond the
    longest repetition."""
    out = bytearray(rng.randbytes(rng.randrange(1, 8)))
    while len(out) < n:
        r = rng.random()
        if r < 0.3:
            out += rng.randbytes(rng.randrange(1, 40))
        elif r < 0.4:
            out += bytes([rng.randrange(256)]) * rng.choice((2, 3, rng.randrange(4, 0x300)))
        else:
            dist = min(len(out), rng.choice((1, 2, 3, 4, 0x80, 0x81, 0xFF, 0x100, 0x101, rng.randrange(1, 0x80),
                                             rng.randrange(1, 0x1200), 0x400, 0x401, 0x800, 0x801, 0x1000, 0x1001)))
            length = rng.choice((2, 3, 4, 7, 8, 9, 10, 11, 12, 0x203, 0x204, 0x205, rng.randrange(2, 0x40),
                                 rng.randrange(2, 0x300)))
            for _ in range(length):
                out.append(out[-dist])
    return bytes(out[:n])


def far_repeats(rng: random.Random, dist: int, n: int) -> bytes:
    """Random blocks of `dist` bytes, each followed by pieces of itself at
    exactly that distance: the largest distance a dictionary of that size
    reaches (and one beyond, with dist + 1)."""
    out = bytearray()
    while len(out) < n:
        block = rng.randbytes(dist)
        out += block
        for _ in range(4):
            length = min(dist, rng.choice((2, 3, 8, 11, 0x204)))
            k = rng.randrange(0, dist - length + 1)
            out += block[k:k + length]
            out += rng.randbytes(rng.randrange(1, 4))
    return bytes(out[:n])


def implode_edges(rng: random.Random) -> list[tuple[bytes, int, int, int]]:
    """The edge cases of implode: (data, mode, dictionary size, chunk)."""
    cases = []
    datas = [b"", b"\x00", b"\xff", b"ab", b"aaa", b"abcabcab", text(rng, 0xFFF), text(rng, 0x1000), text(rng, 0x1001),
             text(rng, 0x3205), bytes(0x3000), b"ab" * 0x1801, rng.randbytes(0x3000), mixed(rng, 0x5000),
             bytes(range(256)) * 0x30, b"\x00" * 0x204 + b"\x01" + b"\x00" * 0x205]
    for dict_bits, size in DICT_SIZES.items():
        for mode in (BINARY, ASCII):
            for k, data in enumerate(datas):
                cases.append((data, mode, size, EDGE_CHUNKS[k % len(EDGE_CHUNKS)] if k > 5 else 0))
            cases.append((far_repeats(rng, size, 0x4000), mode, size, 0))
            cases.append((far_repeats(rng, size + 1, 0x4000), mode, size, 0))
            cases.append((far_repeats(rng, 0x100, 0x2000), mode, size, 0))
    for mode in BAD_MODES:
        cases.append((b"abc", mode, 0x1000, 0))
    for size in BAD_DICTS:
        cases += [(b"abc", BINARY, size, 0), (b"abc", BAD_MODES[0], size, 0)]
    return cases


def random_ops(rng: random.Random, t: Tables, mode: int, dict_bits: int, n: int, far: bool) -> list[tuple]:
    """n random ops through every code: literals of every byte, lengths of
    every group with their extra bits' extremes, distances of every code,
    within the output so far unless `far`."""
    ops, out = [], 0
    for _ in range(n):
        if rng.random() < 0.4 or not out and not far:
            ops.append(("lit", rng.randrange(256)))
            out += 1
            continue
        k = rng.randrange(16)
        extra = rng.choice((0, (1 << t.ex_len_bits[k]) - 1, rng.randrange(1 << t.ex_len_bits[k])))
        length = min(t.len_base[k] + extra + 2, MAX_LENGTH)
        most = 0x100 if length == 2 else 64 << dict_bits
        reach = most if far else min(most, out)
        dist = rng.choice((1, reach, rng.randrange(1, reach + 1), rng.randrange(1, min(reach, 0x40) + 1)))
        ops.append(("rep", length, dist))
        out += length
    return ops


def explode_edges(rng: random.Random, t: Tables) -> list[tuple[bytes, int]]:
    """The edge cases of explode: (data, chunk)."""
    end = [("rep", END_LENGTH)]
    cases: list[tuple[bytes, int]] = []
    for dict_bits in DICT_SIZES:
        for mode in (BINARY, ASCII):
            stream = encode(t, mode, dict_bits, random_ops(rng, t, mode, dict_bits, 300, False) + end)
            every = [("lit", b) for b in range(256)]
            every += [("rep", t.len_base[k] + e + 2, 1 + (k * 37 + e) % 0x100)
                      for k in range(16) for e in {0, (1 << t.ex_len_bits[k]) - 1} if t.len_base[k] + e + 2 <= 518]
            every += [("rep", 3, (k << dict_bits) + 1) for k in range(64)]
            every += [("rep", 2, (k << 2) + 4) for k in range(64)]
            cases += [(encode(t, mode, dict_bits, end), 0),
                      (encode(t, mode, dict_bits, every + end), 0),
                      (stream, 0), (stream, 5), (stream, 7), (stream, 0x7FF), (stream, 1),
                      (stream[:-1], 0), (stream[:-2], 0), (stream[:-3], 0), (stream[:len(stream) // 2], 0),
                      (stream + rng.randbytes(8), 0),
                      (stream[:3] + rng.randbytes(0x400), 0),
                      # A long output: several of the 0x1000-byte writes.
                      (encode(t, mode, dict_bits, [("lit", 1)] + [("rep", MAX_LENGTH, 1)] * 200 + end), 0),
                      # Repetitions from before the start, in the dictionary
                      # the work buffer holds.
                      (encode(t, mode, dict_bits, random_ops(rng, t, mode, dict_bits, 100, True) + end), 0)]
    cases += [(b"", 0), (b"\x00", 0), (b"\x00\x06", 0), (b"\x00\x06\x00\x00", 0), (b"\x00\x06\x00\x00\x00", 0)]
    good = encode(t, BINARY, 6, random_ops(rng, t, BINARY, 6, 50, False) + end)
    for mode in (2, 0x80, 0xFF):
        cases.append((bytes([mode]) + good[1:], 0))
    for dict_bits in (0, 3, 7, 0xFF):
        cases += [(good[:1] + bytes([dict_bits]) + good[2:], 0), (bytes([2, dict_bits]) + good[2:], 0)]
    return cases


def random_implode(rng: random.Random) -> tuple[bytes, int, int, int]:
    n = rng.choice((rng.randrange(0x10), rng.randrange(0x2000), rng.randrange(0x8000)))
    data = rng.choice((text, mixed))(rng, n) if rng.random() < 0.9 else rng.randbytes(n)
    return (data, rng.choice((BINARY, ASCII)), rng.choice(list(DICT_SIZES.values())),
            rng.choice((0, 0, 0, rng.randrange(1, 0x1800))))


def random_explode(rng: random.Random, t: Tables) -> tuple[bytes, int]:
    mode, dict_bits = rng.choice((BINARY, ASCII)), rng.choice(list(DICT_SIZES))
    ops = random_ops(rng, t, mode, dict_bits, rng.randrange(1, 2000), rng.random() < 0.1)
    data = encode(t, mode, dict_bits, ops + ([("rep", END_LENGTH)] if rng.random() < 0.9 else []))
    r = rng.random()
    if r < 0.1:
        data = data[:rng.randrange(len(data) + 1)]
    elif r < 0.2:
        k = rng.randrange(2, len(data))
        data = data[:k] + bytes([data[k] ^ 1 << rng.randrange(8)]) + data[k + 1:]
    return data, rng.choice((0, 0, 0, rng.randrange(5, 0x1000)))


# ------------------------------------------------------- the corpus


# The saves and scenarios, and Civ3XInf.dat, the one other compressed file,
# which the game decompresses to Extras\Jaimo.zip (docs/re/dcl.md).
DCL_EXTENSIONS = (".sav", ".bic", ".biq", ".bix", "civ3xinf.dat")


def corpus_files(roots: list[str]) -> list[str]:
    """The saves, scenarios and Civ3XInf.dat under `roots` (files or
    directories) that are compressed (a DCL header: binary or ASCII, a
    dictionary of 4 to 6 bits), each content once, smallest first."""
    found: dict[str, tuple[int, str]] = {}
    for root in roots:
        paths = [root] if os.path.isfile(root) else \
            [os.path.join(d, f) for d, _, fs in os.walk(root, followlinks=True) for f in fs]
        for p in sorted(paths):
            if not p.lower().endswith(DCL_EXTENSIONS):
                continue
            try:
                with open(p, "rb") as f:
                    data = f.read()
            except FileNotFoundError:
                continue  # an autosave the game has just replaced
            if len(data) > 2 and data[0] in (BINARY, ASCII) and data[1] in DICT_SIZES:
                found.setdefault(hashlib.sha1(data).hexdigest(), (len(data), p))
    return [p for _, p in sorted(found.values())]


# ------------------------------------------------------- guest code


def log_value(value: str) -> list[str]:
    """Code that appends the dword `value` (an operand) to the call log of
    the stream in ecx and goes on with its hash; it keeps every register but
    eax and edx."""
    return log_eax([f"mov eax, {value}"])


def log_eax(load: list[str]) -> list[str]:
    """log_value of what `load` leaves in eax."""
    return load + [f"inc dword ptr [ecx+{S_LOG_COUNT}]", f"mov edx, dword ptr [ecx+{S_LOG_HASH}]",
            "xor edx, eax", f"imul edx, edx, {FNV_PRIME:#x}", f"mov dword ptr [ecx+{S_LOG_HASH}], edx",
            f"mov edx, dword ptr [ecx+{S_LOG_PTR}]", f"cmp edx, dword ptr [ecx+{S_LOG_END}]", "jae 9f",
            "mov dword ptr [edx], eax", f"add dword ptr [ecx+{S_LOG_PTR}], 4", "9:"]


def log_call(tag: int) -> list[str]:
    """After the callback's four pushes: logs its tag, the buffer, &size
    (heap.STACK_ARGUMENT for a local of the library's) and size."""
    out = ["mov ecx, dword ptr [esp+28]"] + log_value(f"{tag:#x}") + log_value("dword ptr [esp+20]")
    out += log_eax(heap.stack_masked("mov eax, dword ptr [esp+24]"))
    return out + ["mov eax, dword ptr [esp+24]"] + log_value("dword ptr [eax]")


def read_callback(name: str, crc: str) -> Snippet:
    return Snippet([f"{name}:", "push ebx", "push esi", "push edi", "push ebp"] + log_call(TAG_READ) + [
        "mov ebx, dword ptr [esp+28]", "mov ecx, dword ptr [esp+24]", "mov ecx, dword ptr [ecx]",
        f"mov eax, dword ptr [ebx+{S_CHUNK}]", "test eax, eax", "jz 1f", "cmp ecx, eax", "jbe 1f", "mov ecx, eax",
        "1:", f"mov eax, dword ptr [ebx+{S_IN_LEFT}]", "cmp ecx, eax", "jbe 2f", "mov ecx, eax",
        "2:", f"mov esi, dword ptr [ebx+{S_IN}]", "mov edi, dword ptr [esp+20]", f"add dword ptr [ebx+{S_IN}], ecx",
        f"sub dword ptr [ebx+{S_IN_LEFT}], ecx", f"inc dword ptr [ebx+{S_READS}]",
        # The count in the param's slot, as the game's callback keeps it.
        "mov dword ptr [esp+28], ecx", "rep movsb",
        f"lea eax, [ebx+{S_CRC_IN}]", "push eax", "lea eax, [esp+32]", "push eax", "push dword ptr [esp+28]",
        f"call {crc}", "add esp, 12", f"mov dword ptr [ebx+{S_CRC_IN}], eax", "mov eax, dword ptr [esp+28]",
        "pop ebp", "pop edi", "pop esi", "pop ebx", "ret"], name=name)


def write_callback(name: str, crc: str) -> Snippet:
    return Snippet([f"{name}:", "push ebx", "push esi", "push edi", "push ebp"] + log_call(TAG_WRITE) + [
        "mov ebx, dword ptr [esp+28]", f"inc dword ptr [ebx+{S_WRITES}]",
        "mov ecx, dword ptr [esp+24]", "mov ecx, dword ptr [ecx]", f"add dword ptr [ebx+{S_OUT_TOTAL}], ecx",
        # The count in the param's slot, as the game's callback keeps it.
        "mov dword ptr [esp+28], ecx",
        f"mov eax, dword ptr [ebx+{S_OUT_LEFT}]", "cmp ecx, eax", "jbe 1f", "mov ecx, eax",
        "1:", "mov esi, dword ptr [esp+20]", f"mov edi, dword ptr [ebx+{S_OUT}]", f"add dword ptr [ebx+{S_OUT}], ecx",
        f"sub dword ptr [ebx+{S_OUT_LEFT}], ecx", "rep movsb",
        f"lea eax, [ebx+{S_CRC_OUT}]", "push eax", "lea eax, [esp+32]", "push eax", "push dword ptr [esp+28]",
        f"call {crc}", "add esp, 12", f"mov dword ptr [ebx+{S_CRC_OUT}], eax", "mov eax, dword ptr [esp+28]",
        "pop ebp", "pop edi", "pop esi", "pop ebx", "ret"], name=name)


# ------------------------------------------------------- the states


def arg_addr(k: int) -> int:
    """Stack argument k (from 1) at the called function's entry."""
    return ESP0 - T.ESP_SHIFT + 4 * k


def setup(rng: random.Random, st, fn: str, data: bytes | str, size: int, chunk: int, callbacks: dict[str, int],
          mode: int = BINARY, dict_size: int = 0x1000):
    """A state that calls `fn` over `data` (bytes, or the path of a file of
    `size` bytes)."""
    work = WORK + rng.randrange(4)
    # The stale bytes operator new leaves in the work buffer are the state's,
    # not the fill's: the original reads them where the game's does, past the
    # input in implode's window and before the output in explode's
    # (docs/re/dcl.md, "Behaviour that the code keeps"), and its outcome
    # depends on them as the game's does.
    st.write(work, rng.randbytes(WORK_SIZE[fn]) if fn in WORK_SIZE else b"")
    out = IN + size + 0x1000 & ~0xFFF
    if out + 0x1000 > BIG + BIG_SIZE:
        raise RuntimeError(f"dcl: {size:#x} bytes of input leave no room for the output")
    if isinstance(data, str):
        st.write_file(IN, data)
    elif data:
        st.write(IN, data)
    fields = {S_IN: IN, S_IN_LEFT: size, S_CHUNK: chunk, S_OUT: out, S_OUT_LEFT: BIG + BIG_SIZE - out,
              S_OUT_TOTAL: 0, S_READS: 0, S_WRITES: 0, S_CRC_IN: rng.getrandbits(32), S_CRC_OUT: rng.getrandbits(32),
              S_MODE: mode, S_DICT: dict_size, S_LOG_COUNT: 0, S_LOG_HASH: FNV_BASIS, S_LOG_PTR: LOG,
              S_LOG_END: LOG + LOG_SIZE}
    st.write(STREAM, b"".join(fields[k].to_bytes(4, "little") for k in sorted(fields)))
    args = [callbacks["read"], callbacks["write"], work, STREAM]
    if fn == "implode":
        args += [STREAM + S_MODE, STREAM + S_DICT]
    st.write(arg_addr(1), b"".join(a.to_bytes(4, "little") for a in args))


def dcl_tests(game: dict, img, places: dict[str, int], sizes: dict[str, int], prepare, copies: dict[int, Snippet],
              relocated, hand_written: dict[str, str], corpus: list[str], data_dir: str, keeps: dict) -> list[Test]:
    """The DCL's tests, of the hand-written functions and of the recompiled
    ones, if overrides.toml lists them for this test: the game's `places`
    and `sizes` of the named globals give the tables, which the copies read
    at their relocated places; `corpus` the files and directories to look
    for compressed data in; `data_dir` where the inputs too large for the
    spec go."""
    by_name = {ov.name: (va, ov) for va, ov in game.items() if ov.test == "dcl"}
    if not by_name:
        return []
    if set(by_name) != set(NAMES):
        raise RuntimeError(f"dcl: overrides.toml has test = \"dcl\" for {', '.join(sorted(by_name))}, not "
                           f"{', '.join(NAMES)}")
    vas = [by_name[n][0] for n in NAMES]
    closure, copied, infos, imports, stub_of = prepare(vas, by_name["implode"][1])
    if imports or any(infos[f][3] for f in copied):
        raise RuntimeError("dcl: the library calls imports or uses the x87, which its test does not set up")
    tables = {n: places[n] for n in places if n.startswith(("dcl_", "implode_", "explode_"))}
    init = {relocated(a): img.read(a, sizes[n]) for n, a in tables.items()}
    for f in copied:
        init.update(infos[f][4])
    t = Tables.of(lambda n: img.read(places[n], sizes[n]))

    # The hand-written functions' copies, whose entries the lifted side
    # replaces with them, and the callbacks of each side.
    own = {}
    for n, va in zip(NAMES, vas):
        own[n] = copy_snippet(EXE, va, infos[va], prefix=f"D_{n}", callees="O")
        hand_written[own[n].name] = f"civ3_tested_{n}"
    sides = []
    for who, crc in (("hand-written", own["crc32"].name), ("recompiled", label(EXE, vas[0], "O"))):
        tag = who.replace("-", "_")
        cbs = {"read": read_callback(f"DCL_read_{tag}", crc), "write": write_callback(f"DCL_write_{tag}", crc)}
        targets = {n: own[n] if who == "hand-written" else copies[va] for n, va in zip(NAMES, vas)}
        sides.append((who, targets, cbs, list(own.values()) if who == "hand-written" else []))

    os.makedirs(data_dir, exist_ok=True)
    rng = random.Random("dcl")
    cases: list[tuple[str, str, list]] = []  # (function, description, [state makers])

    def case(fn: str, desc: str, makers: list):
        cases.append((fn, desc, makers))

    def inline(fn: str, data: bytes, chunk: int, mode: int = BINARY, dict_size: int = 0x1000):
        return lambda rng_, st, cbs: setup(rng_, st, fn, data, len(data), chunk, cbs, mode, dict_size)

    edges = implode_edges(rng)
    case("implode", "edge cases", [inline("implode", d, ch, m, s) for d, m, s, ch in edges] +
         [inline("implode", *_reorder(random_implode(rng))) for _ in range(RANDOM_STATES)])
    case("explode", "edge cases", [inline("explode", d, ch) for d, ch in explode_edges(rng, t)] +
         [inline("explode", *random_explode(rng, t)) for _ in range(RANDOM_STATES)])
    for path in corpus_files(corpus):
        with open(path, "rb") as f:
            data = f.read()
        key = hashlib.sha1(data).hexdigest()
        packed = os.path.join(data_dir, key + ".dcl")
        if not os.path.exists(packed):
            with open(packed + ".tmp", "wb") as f:
                f.write(data)
            os.replace(packed + ".tmp", packed)
        case("explode", os.path.basename(path), [
            lambda rng_, st, cbs, p=packed, n=len(data): setup(rng_, st, "explode", p, n, 0, cbs)])
        raw = os.path.join(data_dir, key + ".raw")
        if not os.path.exists(raw):
            plain = decode(t, data)
            if plain is None:
                print(f"dcl: {path} does not decompress, so only explode runs over it", file=sys.stderr)
                continue
            with open(raw + ".tmp", "wb") as f:
                f.write(plain)
            os.replace(raw + ".tmp", raw)
        case("implode", os.path.basename(path), [
            lambda rng_, st, cbs, p=raw, n=os.path.getsize(raw), m=data[0], s=DICT_SIZES[data[1]]:
            setup(rng_, st, "implode", p, n, 0, cbs, m, s)])

    # ecx and edx as gen_overrides compares them: all of them with `frame`,
    # else the parts each function's `keeps` lists.
    gprs = {}
    for fn, (_, ov) in by_name.items():
        parts = registers.ALL if ov.frame else registers.parse(ov.keeps_registers)
        gprs[fn] = {r: registers.part_bits(p) for r, p in ((ECX, parts >> 3 & 7), (EDX, parts >> 6 & 7)) if p != 7}

    tests = []
    for fn, desc, makers in cases:
        va = by_name[fn][0]
        for who, targets, cbs, extra in sides:
            target = targets[fn]
            ret = f"R_DCL_{fn}_{len(tests)}"
            snip = Snippet(["popfd"] + T.save_esp(True) + [f"call {target.name}", f"{ret}:"] + T.restore_esp(True)
                           + ["ret"])
            snip.deps = [target] + extra + [copies[f] for f in closure] + list(cbs.values())

            def make(rng_, st, index, makers=makers, cbs=cbs):
                makers[index](rng_, st, {k: s.entry for k, s in cbs.items()})
            gen = StateGen([globals_init(init)], df=False, indexed=[make])
            tests.append(Test(snip, "overrides", "dcl", f"{who} {fn} {desc}", gen, opts=OPT_FUNC | OPT_NO_DEMAND,
                              nstates=len(makers), ret_label=ret, functions=tuple((EXE, f) for f in copied),
                              state_key=f"overrides:dcl:{fn}:{desc}", dead=(STACK, ESP0 - T.ESP_SHIFT + 4),
                              keeps=keeps, gpr_masks=dict(gprs[fn]), big=True, limits=LIMITS))
    # The longest first, so that the driver processes share them out evenly.
    return sorted(tests, key=lambda t_: -t_.nstates if "edge cases" in t_.desc else 0)


def _reorder(c: tuple[bytes, int, int, int]) -> tuple[bytes, int, int, int]:
    """random_implode's (data, mode, dictionary size, chunk) as inline's
    (data, chunk, mode, dictionary size)."""
    data, mode, size, chunk = c
    return data, chunk, mode, size
