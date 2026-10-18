"""Hand-written functions (civ3/overrides.toml) against the original code.

Each override gets two tests from the same states: the hand-written
function, and the recompiled original, each against Unicorn running the
original's bytes (copied as in gen_funcs). When both pass, the hand-written
function does what the recompiled one does on those states, which is what
an identical golden master with overrides on and off needs.

What the calling convention makes visible is compared: eax (and edx for
64-bit results), esp after the return (`ret n`), ebx, esi, edi and ebp, and
memory, except the called function's frame below the esp it returns with,
which is dead (the original's pushes and the arguments a `ret n` pops; the
game's state hashes leave stacks out too). ecx, edx otherwise and the flags
are scratch. There are no demand pages: an access outside the fixed regions
faults, as unmapped memory does in the game, so a hand-written function that
reads past the end of the data region where the original does not fails.
States in which the original traps (#DE, a fault) must trap in the same way.

The arguments come from the kinds overrides.toml lists, stack arguments in
order and register arguments as "<register>=<kind>":

- string: a NUL-terminated string in the data region, of random bytes
  (letters, so that bytes repeat, and bytes from 0x80 up, which the CRT
  compares as unsigned);
- similar-string: a string like the previous one: equal, shorter, longer, or
  with one byte changed;
- buffer: a destination of `count` bytes;
- byte: an int whose low byte is the value: one in the string, its first,
  0 or one it lacks, with random high bytes;
- count: a byte count around the first string's length (0, 1, the length
  and one less or more, up to 200 more);
- string-or-null: a string, or 0 in some states;
- int32: a 32-bit value;
- index: a small index, from 0 to 0x7FF;
- enum:<n>: a value from 0 to n - 1 (n up to 256), or now and then one
  outside (n, -1 and each value with the high word set among the edge
  cases, which catch a dword read as a byte or a word);
- int64, divisor64: 64-bit values, divisor64 with 0, 1, -1 and INT64_MIN;
- shift64: a shift count in cl (0, 31, 32, 63, 64 and above), with random
  bits in the rest of ecx;
- pointer-or-null: 0x20 random bytes, or 0 in some states;
- array, elements, element-size: an array of `elements` elements of
  `element-size` bytes each (qsort's), random bytes whose first byte of
  each element is a key from 0 to 7, the keys random, all equal, sorted or
  reversed;
- callback:<guest>, callback-or-null:<guest>: the address of the guest
  function CALLBACKS names (or 0 in some states);
- object:<guest>@<offset>[,<guest>@<offset>...]: an object of random bytes
  whose vtable has the guest functions at those byte offsets, and random
  words elsewhere.

An entry's `globals` sets named globals ([globals] in overrides.toml) the
same way, to a value of a kind, in every state, and its `thread` sets
fields of the thread's data block (below) by byte offset. Globals have two
kinds of their own:

- table:<n>:<kind>: n entries of a one-dword kind, each of them null half
  the time if the kind can be;
- image:<lo>:<hi>: the global keeps the image's value, a pointer into the
  image's data, and the bytes from <lo> to <hi> around where it points are
  the image's (the C runtime's ctype table, through its pointer).

The first states go through each argument's edge cases: strings and
buffers start at every alignment, strings end at every alignment, half of
them with the terminator in the last dword of the data region (buffers end
there), the numeric arguments go through every combination of edge values
(up to 128 of them, or all of one enum), and callbacks return each of
RESULT_EDGES first.

The original and its callees are copies of the game's code, except for
what needs the rest of the process: the Win32 functions they import, and
the game functions of STUBS (the C runtime's allocator and _amsg_exit), are
stubs that both sides run (hand-written code calls the stub of a recompiled
function it names). Their state is one thread's (TLS below), its TLS slot
either empty, so that the C runtime allocates the thread's data block, or
holding a block of random bytes, with edge values of rand's state among
them. In some states an allocation or TlsSetValue fails, so that the C
runtime's error paths run.

The copies' globals are relocated into the ABS region, as in gen_funcs, and
so are their other references to the game's data (indexed tables and
addresses as immediates): a global at A is at ABS + (A & 0xFFFF). The
hand-written side is compiled with a civ3_names.h of those addresses, so
that civ3::globals::<name> and civ3::imports::<name> (the relocated IAT
slots, which hold the import stubs) are where the copies have them. The
import table has a place of its own (Relocation). Game data that would
overlap there without being the same memory in the game is refused
(check_places).

The stubs and callbacks are Guest functions: each call appends a tag for
the function, ecx for a thiscall one and the stack arguments to a call log
in the data region, which both sides compare as memory, so a callback
called with other arguments, another `this` or more often, an import called
with another handle, or an allocation of another size, fails the state.
Callbacks, and the stubs that need to, return the next value of a queue of
results, which wraps around.

Test-only overrides (tests/overrides/overrides.toml, sources beside it) are
tested like civ3/'s, but built into the tester only: they exercise parts of
the mechanism that no hand-written game function uses yet. A function with
a hand-written game override has no test-only one.
"""

from __future__ import annotations

import os
import random
import zlib
from dataclasses import dataclass

import iced_x86 as ix

from .. import overrides as overrides_toml
from . import templates as T
from .assumptions import Checker
from .gen_forms import game_programs, game_release
from .gen_funcs import copy_snippet, function_info, globals_init, label, targets
from .harness import (ABS, ABS_SIZE, DATA, DATA_SIZE, EAX, ECX, EDX, ESP0, M32, OPT_FP_FILL, OPT_FUNC, OPT_NAN_ANY,
                      OPT_NO_DEMAND, OPT_X87, STACK, Snippet, StateGen, Test)

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
TOML = os.path.join(ROOT, "civ3", "overrides.toml")
TEST_DIR = os.path.join(os.path.dirname(__file__), "overrides")
TEST_TOML = os.path.join(TEST_DIR, "overrides.toml")
EXE = "Civ3Conquests.exe"
M64 = (1 << 64) - 1
DATA_END = DATA + DATA_SIZE
REGS = {"eax": EAX, "ecx": ECX, "edx": EDX}
# Where the tester keeps the game's import table (Relocation).
IAT_PLACE = ABS + 0x10000

INT32_EDGES = [0, 1, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF]
INDEX_EDGES = [0, 1, 31, 32, 0x7FF]
INT64_EDGES = [0, 1, M64, 1 << 63, (1 << 63) - 1, 0xFFFFFFFF, 1 << 32, -(1 << 32) & M64]
DIVISOR64_EDGES = [0, 1, M64, 1 << 63, 2, -2 & M64, 0xFFFFFFFF, 1 << 32]
SHIFT64_EDGES = [0, 1, 31, 32, 33, 63, 64, 65, 127, 128, 255]
# Arrays (qsort's): none, one element, around qsort's cutoff of 8 below
# which it sorts by insertion, and more; elements of any size.
ELEMENTS_EDGES = [0, 1, 2, 3, 7, 8, 9, 40]
ELEMENT_SIZE_EDGES = [0, 1, 2, 3, 4, 8, 12, 0x34]
NUMERIC = {"int32": INT32_EDGES, "index": INDEX_EDGES, "int64": INT64_EDGES, "divisor64": DIVISOR64_EDGES,
           "shift64": SHIFT64_EDGES, "elements": ELEMENTS_EDGES, "element-size": ELEMENT_SIZE_EDGES}
# Edge cases of the other kinds, gone through in turn.
EDGES = {"string": 32, "similar-string": 16, "string-or-null": 32, "byte": 4, "count": 8, "buffer": 8, "array": 1,
         "pointer-or-null": 2, "callback": 1, "callback-or-null": 1, "object": 1}
STRINGS = ("string", "similar-string", "string-or-null")
# Kinds of one dword that need no other argument: what a table's entries
# can be, and with strings, a field of the thread's data block.
DWORD_KINDS = {"int32", "index", "enum", "pointer-or-null", "callback", "callback-or-null", "object"}
THREAD_KINDS = DWORD_KINDS | {"string", "string-or-null"}
ENUM_MAX, TABLE_MAX, IMAGE_MAX, VTABLE_MAX = 0x100, 0x400, 0x1000, 0x1000
# The most bytes of an array (elements times element-size), and of what
# pointer-or-null points to.
ARRAY_MAX, BLOCK_SIZE = 0x3000, 0x20
RANDOM_STATES = 64

# The stubs' thread, in the first bytes of the data region, below every
# placement (Layout): its one TLS slot (whatever the index), last error and
# id, and the heap the stub calloc and malloc allocate from (the next free
# byte and the end), with the number of allocations left before one fails
# and whether TlsSetValue fails.
TLS, LAST_ERROR, THREAD_ID, HEAP = DATA + 0x10, DATA + 0x14, DATA + 0x18, DATA + 0x1C
HEAP_END, ALLOC_LEFT, TLS_FAILS = DATA + 0x3C, DATA + 0x40, DATA + 0x44
HEAP_SIZE = 0x400
# The call log of the Guest functions (record()), next to it: the number of
# calls, an FNV-1a hash of every dword recorded, and the next free dword and
# the end of the log, which keeps the first LOG_SIZE bytes; then where the
# next result in the queue of results is, and the queue's start and end,
# where it wraps around.
LOG_COUNT, LOG_HASH, LOG_PTR, LOG_END, RESULTS = DATA + 0x20, DATA + 0x24, DATA + 0x28, DATA + 0x2C, DATA + 0x30
RESULTS_START, RESULTS_END = DATA + 0x34, DATA + 0x38
LOG_SIZE, RESULTS_SIZE = 0x400, 0x100
FNV_BASIS, FNV_PRIME = 0x811C9DC5, 0x01000193
# Results that the queue starts with in the first states, in turn.
RESULT_EDGES = [0, 1, 10, 0xFFFF, M32, 0x80000000]
# The C runtime's per-thread data block (_tiddata) and rand's state in it.
PTD_SIZE, HOLDRAND = 0x74, 0x14
# The first states of a test with the thread go through: no data block yet,
# then blocks with each of INT32_EDGES as rand's state; each with nothing
# failing, with the first allocation failing, and with TlsSetValue failing.
THREAD_EDGES = 1 + len(INT32_EDGES)
THREAD_STATES = 3 * THREAD_EDGES


@dataclass(frozen=True)
class Guest:
    """A guest function that the tester maps for the rest of the process, an
    import stub, a game function's stub or a callback: each call is recorded
    (record()), then `body` runs."""
    nargs: int  # stack arguments recorded
    body: tuple[str, ...]
    this: bool = False  # thiscall: ecx is recorded too


# The next result from the queue in eax; the queue wraps around, so that a
# function called more often than it has results (qsort's comparator) still
# gets results that both sides agree on.
RESULT = (f"mov eax, dword ptr [{RESULTS:#x}]", f"add dword ptr [{RESULTS:#x}], 4", "push edx",
          f"mov edx, dword ptr [{RESULTS:#x}]", f"cmp edx, dword ptr [{RESULTS_END:#x}]", "jb 2f",
          f"mov edx, dword ptr [{RESULTS_START:#x}]", f"mov dword ptr [{RESULTS:#x}], edx", "2:", "pop edx",
          "mov eax, dword ptr [eax]")

# Win32 functions, by name. TlsGetValue clears the last error, as Windows'
# does (the C runtime saves and restores it around the call).
IMPORT_STUBS = {
    "GetLastError": Guest(0, (f"mov eax, dword ptr [{LAST_ERROR:#x}]", "ret")),
    "SetLastError": Guest(1, ("mov eax, dword ptr [esp+4]", f"mov dword ptr [{LAST_ERROR:#x}], eax", "ret 4")),
    "TlsGetValue": Guest(1, (f"mov dword ptr [{LAST_ERROR:#x}], 0", f"mov eax, dword ptr [{TLS:#x}]", "ret 4")),
    "TlsSetValue": Guest(2, ("xor eax, eax", f"cmp dword ptr [{TLS_FAILS:#x}], eax", "jne 3f",
                             "mov eax, dword ptr [esp+8]", f"mov dword ptr [{TLS:#x}], eax", "mov eax, 1", "3:",
                             "ret 8")),
    "GetCurrentThreadId": Guest(0, (f"mov eax, dword ptr [{THREAD_ID:#x}]", "ret")),
    # Returns nothing: eax is whatever the HLE leaves, which a caller may
    # pass on as its own result.
    "InitializeCriticalSection": Guest(1, RESULT + ("ret 4",)),
}
# Imports stubbed otherwise for one override's tests, by its name. The test
# of _unlock_fhandle (test-only) compares the eax that LeaveCriticalSection
# leaves, which is the function's result.
TEST_IMPORT_STUBS = {
    "_unlock_fhandle": {"LeaveCriticalSection": Guest(1, RESULT + ("ret 4",))},
}
# Guest functions that arguments and globals point to (callback:<name>), by
# calling convention: they return the next result. compare(a, b) is a
# comparator (qsort's) that orders elements by their first byte, unsigned,
# so that sorted, reversed and equal elements behave as with a real one.
CALLBACKS = {
    "cdecl1": Guest(1, RESULT + ("ret",)),
    "stdcall3": Guest(3, RESULT + ("ret 12",)),
    "thiscall0": Guest(0, RESULT + ("ret",), this=True),
    "compare": Guest(2, ("mov eax, dword ptr [esp+4]", "mov edx, dword ptr [esp+8]", "movzx eax, byte ptr [eax]",
                         "movzx edx, byte ptr [edx]", "sub eax, edx", "ret")),
}


def alloc(zero: bool) -> tuple[str, ...]:
    """Code that allocates ecx bytes from the heap at HEAP into eax, zeroed
    if `zero`; 0 once ALLOC_LEFT allocations have been made or the heap is
    full. Each block is a new one. It keeps every register but eax, ecx, edx
    and the flags."""
    clear = ("push edi", "push eax", "mov edi, eax", "xor eax, eax", "rep stosb", "pop eax", "pop edi")
    # A size above the heap's would wrap around the end.
    return ((f"cmp dword ptr [{ALLOC_LEFT:#x}], 0", "je 3f", f"dec dword ptr [{ALLOC_LEFT:#x}]",
             f"cmp ecx, {HEAP_SIZE:#x}", "ja 3f", f"mov eax, dword ptr [{HEAP:#x}]", "lea edx, [eax+ecx+8]",
             "and edx, -8",
             f"cmp edx, dword ptr [{HEAP_END:#x}]", "ja 3f", f"mov dword ptr [{HEAP:#x}], edx")
            + (clear if zero else ()) + ("jmp 4f", "3:", "xor eax, eax", "4:"))


# Game functions that need the rest of the process, by name: the C
# runtime's allocator needs the small-block heap that startup sets up, and
# _amsg_exit(code) ends the process after a runtime error such as a failed
# allocation (here it returns, and the call log shows that it was called).
GAME_STUBS = {
    "calloc": Guest(2, ("mov ecx, dword ptr [esp+4]", "imul ecx, dword ptr [esp+8]") + alloc(True) + ("ret",)),
    "malloc": Guest(1, ("mov ecx, dword ptr [esp+4]",) + alloc(False) + ("ret",)),
    "free": Guest(1, ("ret",)),
    "_amsg_exit": Guest(1, ("ret",)),
}
# Their entries per release (variants.py).
STUBS = {
    "steam": {0x006718ac: "calloc", 0x0066885e: "malloc", 0x00668816: "free", 0x0066b1b1: "_amsg_exit"},
    "gog": {0x00653832: "calloc", 0x00649fa7: "malloc", 0x00649ebe: "free", 0x0064caf8: "_amsg_exit"},
}


def record(tag: int, g: Guest) -> list[str]:
    """Code that appends a call of `g` to the call log: `tag`, then ecx if
    it is thiscall, then its stack arguments. It keeps every register but
    the flags."""
    values = [f"mov eax, {tag:#x}"] + (["mov eax, ecx"] if g.this else [])
    # After the two pushes, the first argument is at esp + 12.
    values += [f"mov eax, dword ptr [esp+{12 + 4 * k}]" for k in range(g.nargs)]
    out = ["push eax", "push edx", f"inc dword ptr [{LOG_COUNT:#x}]"]
    for v in values:
        out += [v, f"mov edx, dword ptr [{LOG_HASH:#x}]", "xor edx, eax", f"imul edx, edx, {FNV_PRIME:#x}",
                f"mov dword ptr [{LOG_HASH:#x}], edx", f"mov edx, dword ptr [{LOG_PTR:#x}]",
                f"cmp edx, dword ptr [{LOG_END:#x}]", "jae 1f", "mov dword ptr [edx], eax",
                f"add dword ptr [{LOG_PTR:#x}], 4", "1:"]
    return out + ["pop edx", "pop eax"]


def guest_snippet(name: str, g: Guest, tag: str | None = None) -> Snippet:
    """`g` at label `name`; the CRC of `tag` (by default `name`) is its tag
    in the call log."""
    return Snippet([f"{name}:"] + record(zlib.crc32((tag or name).encode()), g) + list(g.body), name=name)


@dataclass(frozen=True)
class Kind:
    """An argument kind of overrides.toml, parsed (parse_kind)."""
    text: str
    base: str  # the kind without its parameters
    guests: tuple[tuple[str, int | None], ...] = ()  # CALLBACKS, with an object's vtable offsets
    n: int = 0  # enum:<n> values, table:<n> entries
    entry: Kind | None = None  # a table's entries
    span: tuple[int, int] = (0, 0)  # image:<lo>:<hi>

    def callbacks(self) -> set[str]:
        return {g for g, _ in self.guests} | (self.entry.callbacks() if self.entry else set())

    def edges(self) -> list[int] | None:
        """The edge values of a numeric kind, None for the others."""
        if self.base == "enum":
            # Each value again with the high word set: code that reads a
            # dword enum as a byte or a word sees a value in range there.
            return list(range(self.n)) + [self.n, M32] + [v | 0x10000 for v in range(self.n)]
        return NUMERIC.get(self.base)


def parse_kind(text: str) -> Kind:
    """The kind `text` names (README.md, "overrides"); ValueError if the
    tester does not know it."""
    base, _, param = text.partition(":")
    if base in NUMERIC or base in EDGES and base not in ("callback", "callback-or-null", "object"):
        if param:
            raise ValueError(text)
        return Kind(text, base)
    if base == "enum":
        n = int(param, 0)
        if not 1 <= n <= ENUM_MAX:
            raise ValueError(text)
        return Kind(text, base, n=n)
    if base in ("callback", "callback-or-null"):
        if param not in CALLBACKS:
            raise ValueError(text)
        return Kind(text, base, ((param, None),))
    if base == "object":
        guests = []
        for slot in param.split(","):
            g, at, off = slot.partition("@")
            o = int(off, 0)
            if g not in CALLBACKS or not at or not 0 <= o < VTABLE_MAX or o % 4 or o in {x for _, x in guests}:
                raise ValueError(text)
            guests.append((g, o))
        return Kind(text, base, tuple(guests))
    if base == "table":
        n, _, entry = param.partition(":")
        k = Kind(text, base, n=int(n, 0), entry=parse_kind(entry))
        if not 1 <= k.n <= TABLE_MAX or k.entry.base not in DWORD_KINDS:
            raise ValueError(text)
        return k
    if base == "image":
        lo, _, hi = param.partition(":")
        k = Kind(text, base, span=(int(lo, 0), int(hi, 0)))
        if not 0 < k.span[1] - k.span[0] <= IMAGE_MAX:
            raise ValueError(text)
        return k
    raise ValueError(text)


def parse_args(ov, path: str, globals_at: dict[str, int]) -> list[tuple[str | int | tuple | None, Kind]]:
    """(where, kind) per argument, global and thread field the override
    sets: where is a register, None for the next stack argument, a global's
    address, or ("thread", offset) for a field of the thread's data
    block."""
    out: list[tuple[str | int | tuple | None, str]] = []
    for a in ov.args:
        reg, _, kind = a.rpartition("=")
        if reg and reg not in ("edx:eax", "eax", "ecx", "edx"):
            raise ValueError(f"{path}: [{ov.name}] has an argument {a!r} the tester does not know")
        out.append((reg or None, kind))
    out += [(globals_at[g], kind) for g, kind in ov.globals]
    out += [(("thread", off), kind) for off, kind in ov.thread]
    parsed = []
    for where, text in out:
        try:
            k = parse_kind(text)
        except ValueError:
            raise ValueError(f"{path}: [{ov.name}] has a kind {text!r} the tester does not know") from None
        # Tables and the image's data are globals' own; thread fields are
        # dwords.
        if k.base in ("table", "image") and not isinstance(where, int):
            raise ValueError(f"{path}: [{ov.name}] has the kind {text!r}, which only a global can have")
        if isinstance(where, tuple):
            if k.base not in THREAD_KINDS:
                raise ValueError(f"{path}: [{ov.name}] has the kind {text!r}, which a thread field cannot have")
            if not 0 <= where[1] <= PTD_SIZE - 4 or where[1] % 4:
                raise ValueError(f"{path}: [{ov.name}] sets thread field {where[1]:#x}, not a dword of the block")
        parsed.append((where, k))
    bases = [k.base for _, k in parsed]
    for b in ("elements", "element-size"):
        if "array" in bases and bases.count(b) != 1:
            raise ValueError(f"{path}: [{ov.name}] has an array, which needs one {b} argument")
    return parsed


class Layout:
    """Disjoint placements in the data region."""

    def __init__(self, rng: random.Random):
        self.rng = rng
        self.used: list[tuple[int, int]] = []

    def free(self, lo: int, hi: int) -> bool:
        return all(hi + 4 <= a or b + 4 <= lo for a, b in self.used)

    def place(self, size: int, align: int, end: int | None = None) -> int:
        """Start of `size` bytes ending at `end` if that is free, else starting
        at `align` (mod 4)."""
        lo = end - size if end is not None else None
        if lo is None or not self.free(lo, lo + size):
            for _ in range(1000):
                lo = DATA + self.rng.randrange(0x100, DATA_SIZE - 0x100 - size) & ~3 | align
                if self.free(lo, lo + size):
                    break
            else:
                raise RuntimeError("no room in the data region")
        self.used.append((lo, lo + size))
        return lo


def text(rng: random.Random, n: int) -> bytearray:
    out = bytearray()
    for _ in range(n):
        r = rng.random()
        out.append(rng.choice(b"abcde") if r < 0.5 else rng.randrange(0x80, 0x100) if r < 0.75 else
                   rng.randrange(1, 0x100))
    return out


def length(rng: random.Random) -> int:
    r = rng.random()
    return 0 if r < 0.1 else rng.randrange(1, 9) if r < 0.4 else rng.randrange(9, 65) if r < 0.8 else \
        rng.randrange(65, 300)


def int64(rng: random.Random, divisor: bool) -> int:
    r = rng.random()
    if r < 0.15:
        v = rng.randint(-20, 20)
    elif r < 0.4:
        v = rng.getrandbits(32)  # high dword 0, the helpers' fast path
    elif r < 0.55:
        v = (1 << rng.randrange(64)) - rng.randrange(2)
    else:
        v = rng.getrandbits(64) >> rng.choice((0, 0, 8, 24, 40))
    if rng.random() < 0.5:
        v = -v
    v &= M64
    if divisor and not v and rng.random() < 0.9:
        v = rng.getrandbits(32) | 1  # 0 is an edge case
    return v


def numeric(rng: random.Random, k: Kind) -> int:
    """A random value of a numeric kind."""
    if k.base == "shift64":
        return rng.randrange(64) if rng.random() < 0.7 else rng.randrange(64, 256)
    if k.base == "int32":
        return rng.getrandbits(32)
    if k.base == "index":
        return rng.randrange(0x800)
    if k.base == "enum":
        r = rng.random()
        if r < 0.75:
            return rng.randrange(k.n)
        return rng.getrandbits(32) if r < 0.875 else rng.randrange(k.n) | rng.randrange(1, 0x10000) << 16
    if k.base == "elements":
        return rng.randrange(10) if rng.random() < 0.3 else rng.randrange(10, 160)
    if k.base == "element-size":
        return rng.choice((1, 2, 4, 8, 12, 16)) if rng.random() < 0.7 else rng.randrange(1, 0x40)
    return int64(rng, k.base == "divisor64")


def dword(rng: random.Random, st, lay: Layout, k: Kind, guests: dict[str, Snippet], null: bool) -> int:
    """A value of one of DWORD_KINDS, 0 if it can be null and `null`."""
    if k.edges() is not None:
        return numeric(rng, k)
    if k.base in ("pointer-or-null", "callback-or-null") and null:
        return 0
    if k.base == "pointer-or-null":
        a = lay.place(BLOCK_SIZE, 0)
        st.write(a, rng.randbytes(BLOCK_SIZE))
        return a
    if k.base in ("callback", "callback-or-null"):
        return guests[k.guests[0][0]].entry
    # An object. The vtable's other slots hold random words, so that a call
    # through another slot fails.
    table = bytearray(rng.randbytes(max(o for _, o in k.guests) + 4))
    for g, o in k.guests:
        table[o:o + 4] = guests[g].entry.to_bytes(4, "little")
    vtable = lay.place(len(table), 0)
    st.write(vtable, bytes(table))
    obj = lay.place(0x20, 0)
    st.write(obj, vtable.to_bytes(4, "little") + rng.randbytes(0x1C))
    return obj


def make_args(args: list[tuple[str | int | tuple | None, Kind]], thread: bool = False, recorded: bool = False,
              guests: dict[str, Snippet] | None = None):
    """The indexed state constraint that sets up the arguments, globals and
    thread fields `args` (parse_args), with `thread` the stubs' thread, and
    with `recorded` the call log and the queue of results. `guests` are the
    snippets of the guest functions the kinds name, whose entries are known
    when the states are made (after assembly)."""
    # Every combination of the numeric kinds' edge values, up to 128 of them
    # (any one kind's all).
    enumerated, most = 1, 128
    for _, k in args:
        if k.edges() is not None:
            enumerated *= len(k.edges())
            most = max(most, len(k.edges()))
    enumerated = max([min(enumerated, most)] + [EDGES[k.base] * 2 for _, k in args if k.base in EDGES])
    if thread:
        enumerated = max(enumerated, THREAD_STATES)
    if recorded:
        enumerated = max(enumerated, len(RESULT_EDGES))
    if any(k.base == "callback-or-null" for _, k in args):
        enumerated = max(enumerated, 2 * len(RESULT_EDGES))

    def f(rng: random.Random, st, index: int):
        edge = index < enumerated
        lay = Layout(rng)
        vals: list[int | list[int] | None] = [None] * len(args)
        strings: list[bytes] = []
        # Strings first: the other kinds depend on them.
        for j, (_, k) in enumerate(args):
            if k.base not in STRINGS:
                continue
            e = index % EDGES[k.base]
            if k.base != "similar-string" or not strings:
                s = text(rng, length(rng))
                at_end = e >= 16 if edge else rng.random() < 0.2
                start_al = e % 4 if edge else rng.randrange(4)
                if at_end:
                    # The terminator in the last dword of the region, at every alignment.
                    nul = DATA_END - 1 - (3 - (e // 4) % 4 if edge else rng.randrange(4))
                    while (nul - len(s)) % 4 != start_al:
                        s.append(rng.choice(b"xyz"))
                    a = lay.place(len(s) + 1, start_al, end=nul + 1)
                else:
                    if edge:
                        while (start_al + len(s)) % 4 != (e // 4) % 4:
                            s.append(rng.choice(b"xyz"))
                    a = lay.place(len(s) + 1, start_al)
            else:
                base = strings[0]
                rel = e % 4 if edge else rng.randrange(4)
                s = bytearray(base)
                if rel == 1 and s:
                    del s[rng.randrange(len(s)):]
                elif rel == 2:
                    s += text(rng, rng.randrange(1, 9))
                elif rel == 3 and s:
                    p = rng.randrange(len(s))
                    # Across 0x80 now and then: the bytes compare as unsigned.
                    s[p] = s[p] ^ 0x80 if rng.random() < 0.5 else (s[p] + rng.randrange(1, 255)) % 256 or 1
                a = lay.place(len(s) + 1, (e // 4) % 4 if edge else rng.randrange(4))
            st.write(a, bytes(s) + b"\0")
            strings.append(bytes(s))
            # The edge states go through the strings, then pass null.
            null = index // EDGES[k.base] % 2 == 1 if edge else rng.random() < 0.25
            vals[j] = 0 if k.base == "string-or-null" and null else a
        first = strings[0] if strings else b""
        n = len(first)
        digit = index
        for j, (_, k) in enumerate(args):
            edges = k.edges()
            if edges is not None:
                if edge:
                    vals[j] = edges[digit % len(edges)]
                    digit //= len(edges)
                else:
                    vals[j] = numeric(rng, k)
            elif k.base == "byte":
                e = index % EDGES[k.base] if edge else rng.randrange(4)
                if not first:
                    b = 0 if e == 1 else rng.randrange(256)
                elif e == 0:
                    b = rng.choice(first)
                elif e == 2:
                    b = next((x for x in rng.sample(range(1, 256), 255) if x not in first), 0)
                else:
                    b = 0 if e == 1 else first[0]
                vals[j] = rng.getrandbits(24) << 8 | b
            elif k.base == "count":
                e = index % EDGES[k.base] if edge else rng.randrange(8)
                vals[j] = max(0, [0, 1, n - 1, n, n + 1, n + rng.randrange(2, 17), rng.randrange(2 * n + 9),
                                  n + rng.randrange(17, 201)][e])
            elif k.base == "table":
                vals[j] = [dword(rng, st, lay, k.entry, guests, rng.random() < 0.5) for _ in range(k.n)]
            elif k.base in DWORD_KINDS:
                # The edge states call a callback with each first result,
                # then pass null.
                if k.base == "callback-or-null":
                    null = index // len(RESULT_EDGES) % 2 == 1 if edge else rng.random() < 0.25
                else:
                    null = index % 2 == 1 if edge else rng.random() < 0.25
                vals[j] = dword(rng, st, lay, k, guests, null)
        count = next((vals[j] for j, (_, k) in enumerate(args) if k.base == "count"), 0)
        elements = next((j for j, (_, k) in enumerate(args) if k.base == "elements"), None)
        size = next((vals[j] for j, (_, k) in enumerate(args) if k.base == "element-size"), 0)
        if elements is not None and size:
            vals[elements] = min(vals[elements], ARRAY_MAX // size)
        for j, (_, k) in enumerate(args):
            if k.base == "buffer":
                e = index % EDGES[k.base] if edge else rng.randrange(8)
                at_end = e >= 4 if edge else rng.random() < 0.2
                vals[j] = lay.place(count, e % 4 if edge else rng.randrange(4), end=DATA_END if at_end else None)
            elif k.base == "array":
                # Random bytes, ordered by the first byte of each element
                # (CALLBACKS' compare): random, all equal, sorted or reversed.
                num = vals[elements]
                data = bytearray(rng.randbytes(num * size))
                keys = [rng.randrange(8) for _ in range(num)]
                order = rng.randrange(4)
                keys = [keys[0]] * num if order == 1 and keys else sorted(keys, reverse=order == 3) if order else keys
                for i, key in enumerate(keys if size else ()):
                    data[i * size] = key
                vals[j] = lay.place(len(data), rng.randrange(4))
                st.write(vals[j], bytes(data))
        slot = 1
        fields = {}
        for j, (dest, k) in enumerate(args):
            if k.base == "image":
                continue  # the same in every state (generate)
            v = vals[j]
            words = v if isinstance(v, list) else [v & 0xFFFFFFFF, v >> 32] if k.base in ("int64", "divisor64") \
                else [v]
            if dest == "edx:eax":
                st.regs[EAX], st.regs[EDX] = v & 0xFFFFFFFF, v >> 32
            elif dest == "ecx" and k.base == "shift64":
                st.regs[ECX] = rng.getrandbits(24) << 8 | v
            elif isinstance(dest, tuple):
                fields[dest[1]] = v
            elif isinstance(dest, int):
                st.write(dest, b"".join(w.to_bytes(4, "little") for w in words))
            elif dest:
                st.regs[REGS[dest]] = v & 0xFFFFFFFF
            else:
                for w in words:
                    st.write(arg_addr(slot), w.to_bytes(4, "little"))
                    slot += 1
        if thread:
            # The first states: no block yet, then a block with each of
            # INT32_EDGES as rand's state; each with nothing failing, with
            # the first allocation failing and with TlsSetValue failing.
            e = index % THREAD_EDGES
            r = rng.random()
            fails = index // THREAD_EDGES % 3 if edge else 1 if r < 0.1 else 2 if r < 0.15 else 0
            ptd = 0
            has_block = e != 0 if edge else rng.random() < 0.75
            if has_block:
                ptd = lay.place(PTD_SIZE, 0)
                block = bytearray(rng.randbytes(PTD_SIZE))
                state = INT32_EDGES[e - 1] if edge else rng.getrandbits(32)
                block[HOLDRAND:HOLDRAND + 4] = state.to_bytes(4, "little")
                for off, v in fields.items():
                    block[off:off + 4] = v.to_bytes(4, "little")
                st.write(ptd, bytes(block))
            heap = lay.place(HEAP_SIZE, 0)
            left = (0 if edge else rng.randrange(2)) if fails == 1 else M32
            for a, v in ((TLS, ptd), (LAST_ERROR, rng.getrandbits(32)), (THREAD_ID, rng.getrandbits(32)),
                         (HEAP, heap), (HEAP_END, heap + HEAP_SIZE), (ALLOC_LEFT, left), (TLS_FAILS, fails == 2)):
                st.write(a, int(v).to_bytes(4, "little"))
        if recorded:
            log = lay.place(LOG_SIZE, 0)
            results = [result(rng) for _ in range(RESULTS_SIZE // 4)]
            if edge:
                results[0] = RESULT_EDGES[index % len(RESULT_EDGES)]
            queue = lay.place(RESULTS_SIZE, 0)
            st.write(queue, b"".join(r.to_bytes(4, "little") for r in results))
            for a, v in ((LOG_COUNT, 0), (LOG_HASH, FNV_BASIS), (LOG_PTR, log), (LOG_END, log + LOG_SIZE),
                         (RESULTS, queue), (RESULTS_START, queue), (RESULTS_END, queue + RESULTS_SIZE)):
                st.write(a, v.to_bytes(4, "little"))

    return f, enumerated


def result(rng: random.Random) -> int:
    """A guest function's result: an edge value, a small number or any."""
    r = rng.random()
    return rng.choice(RESULT_EDGES) if r < 0.3 else rng.randrange(13) if r < 0.7 else rng.getrandbits(32)


def arg_addr(k: int) -> int:
    """Stack argument k (from 1) at the called function's entry."""
    return ESP0 - T.ESP_SHIFT + 4 * k


def popped(fn) -> int:
    """The argument bytes the function's `ret` pops."""
    ns = {b.last.i.immediate(0) if b.last.i.op_count else 0 for b in fn.blocks.values() if b.kind == "ret"}
    if len(ns) != 1:
        raise RuntimeError(f"{fn.entry:08x} returns with ret {', '.join(map(str, sorted(ns)))}")
    return ns.pop()


def import_stubs(ov) -> dict[str, Guest]:
    """The import stubs of `ov`'s tests, by import name."""
    return IMPORT_STUBS | TEST_IMPORT_STUBS.get(ov.name, {})


def import_calls(prog, ov, funcs: list[int]) -> dict[int, str]:
    """The IAT slots that `funcs` read, with the imports' names: calls
    through them (`call [slot]`) and loads of an import's address to call
    it through a register (`mov esi, [slot]; call esi`). Other indirect
    calls reach what the states point them to: callbacks, or nothing.
    Indirect jumps (switch tables, tail jumps through pointers) would need
    the rest of the game."""
    out = {}
    for f in funcs:
        for b in prog.functions[f].blocks.values():
            for ins in b.insns:
                i = ins.i
                if i.flow_control == ix.FlowControl.INDIRECT_BRANCH:
                    raise RuntimeError(f"override {ov.name}: the tester cannot copy {f:08x} "
                                       f"(indirect jump at {ins.ip:08x})")
                for k in range(i.op_count):
                    if i.op_kind(k) != ix.OpKind.MEMORY or i.memory_base != ix.Register.NONE or \
                            i.memory_index != ix.Register.NONE or i.memory_segment == ix.Register.FS:
                        continue
                    imp = prog.iat.get(i.memory_displacement & M32)
                    if imp is None:
                        continue
                    if imp.name not in import_stubs(ov):
                        raise RuntimeError(f"override {ov.name}: {f:08x} calls {imp.dll}!{imp.name}, "
                                           "which has no stub")
                    out[imp.iat] = imp.name
    return out


class Relocation:
    """Where the tester keeps the game's data: data at A at ABS + (A & 0xFFFF),
    as in gen_funcs, but the import table at IAT_PLACE, above that: the
    table would share places with data elsewhere in the image (Steam's with
    __pioinfo), and every test that calls an import uses it."""

    def __init__(self, img=None):
        slots = [imp.iat for imp in img.imports] if img is not None else []
        self.iat = (min(slots), max(slots) + 4) if slots else (0, 0)
        if self.iat[1] - self.iat[0] > ABS + ABS_SIZE - IAT_PLACE:
            raise RuntimeError(f"the import table at {self.iat[0]:08x} does not fit at {IAT_PLACE:08x}")

    def __call__(self, a: int) -> int:
        lo, hi = self.iat
        return IAT_PLACE + a - lo if lo <= a < hi else ABS + (a & 0xFFFF)


def data_refs(img, i: ix.Instruction) -> tuple[list[int], list[int]]:
    """The game addresses in `i` that a copy relocates: memory displacements
    and 32-bit immediates. Absolute memory operands are relocated as in
    gen_funcs, and so is any other reference into the image's data
    (sections that are not code): a displacement next to registers (a
    table) or an immediate (an address taken)."""
    def data(a: int) -> bool:
        sec = img.section_of(a)
        return sec is not None and not sec.executable

    disps, imms = [], []
    for k in range(i.op_count):
        kind = i.op_kind(k)
        if kind == ix.OpKind.MEMORY and i.memory_segment != ix.Register.FS:
            d = i.memory_displacement & M32
            if i.memory_base == i.memory_index == ix.Register.NONE and i.mnemonic != ix.Mnemonic.LEA or data(d):
                disps.append(d)
        elif kind == ix.OpKind.IMMEDIATE32 and data(i.immediate32):
            imms.append(i.immediate32)
    return disps, imms


def relocate(img, i: ix.Instruction, raw: bytes, relocated: Relocation) -> tuple[bytes, dict[int, bytes]]:
    """function_info's relocation for the copies (data_refs): the bytes of
    `i` with its references relocated, and the game's initial values of the
    globals it reads absolutely."""
    disps, imms = data_refs(img, i)
    if not disps and not imms:
        return raw, {}
    i = ix.Decoder(32, raw, ip=i.ip).decode()  # a copy: the program's instruction stays
    init = {}
    if disps:
        d = disps[0]
        if i.memory_base == i.memory_index == ix.Register.NONE and img.contains(d):
            init[relocated(d)] = img.read(d, max(ix.MemorySizeExt.size(i.memory_size), 4))
        i.memory_displacement = relocated(d)
    if imms:
        i.immediate32 = relocated(imms[0])
    enc = ix.Encoder(32)
    enc.encode(i, i.ip)
    return bytes(enc.take_buffer()), init


def import_slots(slots: dict[int, Snippet]):
    """The import stubs' entries in the relocated IAT slots."""
    def f(rng, st):
        for a, stub in slots.items():
            st.write(a, stub.entry.to_bytes(4, "little"))
    return f


def game_names(release: str, img) -> overrides_toml.Names:
    """The named globals and imports of both overrides.toml files."""
    gl: dict[str, int] = {}
    im: dict[str, tuple[str, int]] = {}
    sizes: dict[str, int] = {}
    for path in (TOML, TEST_TOML):
        n = overrides_toml.names(path, release, img)
        for name, a in n.globals.items():
            if (gl.setdefault(name, a), sizes.setdefault(name, n.sizes.get(name, 4))) != (a, n.sizes.get(name, 4)):
                raise ValueError(f"{path}: global {name} has another address or size than in the other "
                                 "overrides.toml")
        im |= n.imports
    return overrides_toml.Names(gl, im, {g: n for g, n in sizes.items() if n != 4})


def ref_sizes(img, i: ix.Instruction) -> dict[int, int]:
    """data_refs with the bytes each reference reaches as far as the
    instruction shows: an absolute operand's size; one byte for a table
    (its extent is that of the named global it is, if any) and for an
    address taken."""
    disps, imms = data_refs(img, i)
    out = {a: 1 for a in imms}
    for a in disps:
        absolute = i.memory_base == i.memory_index == ix.Register.NONE
        size = ix.MemorySizeExt.size(i.memory_size) if absolute and i.mnemonic != ix.Mnemonic.LEA else 1
        out[a] = max(out.get(a, 1), size, 1)
    return out


def check_places(what: str, refs: dict[int, int], relocated: Relocation = Relocation()):
    """Refuses game data (address -> bytes) whose relocated places overlap
    unless they are the same memory in the game: a global read in the place
    of another would pass. Data relocated together (from the same 64 KiB of
    the game, or the import table) keeps its distances; other data must not
    overlap."""
    spans = sorted((relocated(a), relocated(a) + n, a) for a, n in refs.items())
    for k, (lo, hi, a) in enumerate(spans):
        for lo2, _, b in spans[k + 1:]:
            if lo2 >= hi:
                break
            if lo - a != lo2 - b:
                raise RuntimeError(f"{what}: the game addresses {a:08x} and {b:08x} overlap where the tester "
                                   f"relocates them ({lo:08x}, {lo2:08x})")


def check_test_only(game: dict, test_only: dict):
    """Refuses a test-only override of a function that civ3/overrides.toml
    lists: hand-written there, or recompiled there for hand-written code to
    call, whose name would then be both the lifted copy's and the test-only
    function's."""
    for va in sorted(set(game) & set(test_only)):
        g, t = game[va], test_only[va]
        if t.recompiled:
            continue
        if g.recompiled:
            raise ValueError(f"{TEST_TOML}: [{t.name}] is [{g.name}], a recompiled function that hand-written "
                             f"code calls ({TOML}); make it hand-written there instead")
        raise ValueError(f"{TEST_TOML}: [{t.name}] is the hand-written game function [{g.name}] too; remove "
                         "its test-only override")


def generate(game_dir: str, rng: random.Random, names: list[str] | None = None):
    """The tests, the hand-written functions they need and the recompiled
    functions those call (copy label -> C++ name), which resolve() turns
    into harness.Build.lift's, and the tester's civ3_names.h, with the
    relocated addresses of the named globals and imports. `names` limits
    them to those overrides."""
    release = game_release(game_dir)
    _, img, prog = next(p for p in game_programs(game_dir) if p[0] == EXE)
    ch = Checker(prog, EXE, {})
    stubs = STUBS[release]
    copies: dict[int, Snippet] = {}
    guests: dict[str, Snippet] = {}  # label -> snippet of an import stub or callback
    tests: list[Test] = []
    hand_written: dict[str, str] = {}  # override copy label -> C++ name
    named: dict[str, str] = {}  # copy label -> C++ name of a recompiled function overrides.toml names
    game, test_only = overrides_toml.load(TOML, release), overrides_toml.load(TEST_TOML, release)
    check_test_only(game, test_only)
    recompiled = {va: ov for t in (game, test_only) for va, ov in t.items() if ov.recompiled}
    gnames = game_names(release, img)
    relocated = Relocation(img)
    globals_at = {n: relocated(a) for n, a in gnames.globals.items()}
    header = overrides_toml.Names(globals_at, {n: (dll, relocated(a)) for n, (dll, a) in gnames.imports.items()})
    # The names of civ3_names.h, which every hand-written function can use,
    # must not share places.
    named_places = {a: gnames.sizes.get(n, 4) for n, a in gnames.globals.items()} | \
        {a: 4 for _, a in gnames.imports.values()}
    check_places("civ3_names.h", named_places, relocated)

    def guest(name: str, g: Guest) -> Snippet:
        if name not in guests:
            guests[name] = guest_snippet(name, g)
        return guests[name]

    for path, va, ov in [(path, va, ov) for path, t in ((TOML, game), (TEST_TOML, test_only))
                         for va, ov in sorted(t.items())
                         if not ov.recompiled and (names is None or ov.name in names)]:
        args_ = parse_args(ov, path, globals_at)
        # The original and everything it calls, copied, but for the stubs.
        closure, work = [], [va]
        while work:
            f = work.pop()
            if f not in closure:
                closure.append(f)
                if f not in stubs:
                    work += sorted(targets(prog.functions[f]))
        copied = [f for f in closure if f not in stubs]
        imports = import_calls(prog, ov, copied)
        infos = {f: function_info(img, prog.functions[f], ch, lambda *a: relocate(*a, relocated)) for f in copied}
        for f, info in infos.items():
            if info is None or info[5]:
                raise RuntimeError(f"override {ov.name}: the tester cannot copy {f:08x}"
                                   + (f" ({info[5]})" if info else ""))
            if f not in copies:
                copies[f] = copy_snippet(EXE, f, info, prefix="O", callees="O")
                if f in recompiled:
                    named[copies[f].name] = f"civ3_{recompiled[f].name}"
        for f in closure:
            if f in stubs and f not in copies:
                name = label(EXE, f, "O")
                copies[f] = guest_snippet(name, GAME_STUBS[stubs[f]], tag=stubs[f])
                # Hand-written code calls the stub where the game has the
                # recompiled function.
                if f in recompiled:
                    named[name] = f"civ3_{recompiled[f].name}"
        # Import stubs of this test's own have labels of their own.
        own_stubs = TEST_IMPORT_STUBS.get(ov.name, {})
        stub_of = {n: guest(f"I_{ov.name}_{n}" if n in own_stubs else f"I_{n}", import_stubs(ov)[n])
                   for n in sorted(set(imports.values()))}
        callbacks = {g: guest(f"C_{g}", CALLBACKS[g]) for _, k in args_ for g in sorted(k.callbacks())}
        deps = [copies[f] for f in closure] + list(stub_of.values()) + list(callbacks.values())
        has_x87 = any(infos[f][3] for f in copied)
        init = {}
        for f in copied:
            init.update(infos[f][4])
        # The calls through the IAT read its relocated slots.
        slots = {relocated(a): stub_of[n] for a, n in imports.items()}
        # Game data that relocates to the same place would share it. A table
        # reaches as far as its named global's size, or its kind's.
        refs = {gnames.globals[g]: named_places[gnames.globals[g]] for g, _ in ov.globals}
        for (where, k), (g, _) in zip(args_[len(ov.args):], ov.globals):
            a = gnames.globals[g]
            if k.base == "table":
                refs[a] = max(refs[a], 4 * k.n)
            elif k.base == "image":
                # The global points into the image's data, which the test
                # copies to its relocated place, and points there.
                v = int.from_bytes(img.read(a, 4), "little")
                lo, hi = v + k.span[0], v + k.span[1]
                sec = img.section_of(lo)
                if sec is None or sec.executable or img.section_of(hi - 1) is not sec:
                    raise RuntimeError(f"override {ov.name}: global {g} points to {v:08x}, which with "
                                       f"{k.text} is not data of the image")
                init[where] = relocated(v).to_bytes(4, "little")
                init[relocated(lo)] = img.read(lo, hi - lo)
                refs[lo] = max(refs.get(lo, 1), hi - lo)
        for f in copied:
            for b in prog.functions[f].blocks.values():
                for ins in b.insns:
                    for a, n in ref_sizes(img, ins.i).items():
                        refs[a] = max(refs.get(a, 1), n, named_places.get(a, 1))
        check_places(f"override {ov.name}", refs, relocated)
        stubbed = [f for f in closure if f in stubs]
        thread = bool(stubbed or imports)
        if ov.thread and not thread:
            raise ValueError(f"{path}: [{ov.name}] sets thread fields, but it uses no thread")
        recorded = bool(stub_of or callbacks or stubbed)
        args, enumerated = make_args(args_, thread=thread, recorded=recorded, guests=callbacks)
        # The hand-written function's test calls a copy of its own, whose
        # entry the lifted side replaces with the hand-written function.
        own = copy_snippet(EXE, va, infos[va], prefix=f"H_{ov.name}", callees="O")
        hand_written[own.name] = f"civ3_{ov.name}"
        dead = (STACK, ESP0 - T.ESP_SHIFT + 4 + popped(prog.functions[va]))
        gpr = {ECX: 0} | ({} if ov.returns == "edx:eax" else {EDX: 0})
        opts = OPT_FUNC | OPT_NO_DEMAND | (OPT_X87 | OPT_NAN_ANY | OPT_FP_FILL if has_x87 else 0)
        for who, target, extra in ((f"civ3_{ov.name}", own, [own] + deps), ("recompiled", copies[va], deps)):
            ret = f"R_{target.name}"
            snip = Snippet(["popfd"] + T.save_esp(True) + [f"call {target.name}", f"{ret}:"] + T.restore_esp(True)
                           + ["ret"])
            snip.deps = extra
            gen = StateGen([globals_init(init), import_slots(slots)], df=False, indexed=[args])
            tests.append(Test(snip, "overrides", f"override {ov.name}", f"{who} against {EXE}:{va:08x}", gen,
                              gpr_masks=dict(gpr), opts=opts, nstates=enumerated + RANDOM_STATES, ret_label=ret,
                              functions=tuple((EXE, f) for f in copied), state_key=f"overrides:{ov.name}",
                              dead=dead))
    return tests, hand_written, named, overrides_toml.header(header, f"the tester's addresses, {release} release")


def resolve(names_: dict[str, str], snippets: list[Snippet]) -> dict[int, str]:
    """generate's functions (copy label -> C++ name) by the entries of the
    assembled copies, of those the tests kept (--filter)."""
    entry = {s.name: s.entry for s in snippets if s.name}
    return {entry[n]: name for n, name in names_.items() if n in entry}
