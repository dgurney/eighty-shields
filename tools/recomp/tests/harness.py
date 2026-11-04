"""Differential test harness: lifts x86 snippets with the real recompiler and
runs them against Unicorn (see driver.cpp).

A test is a snippet of 32-bit code (GNU as Intel syntax, game instructions
embedded as `.byte`) plus a state generator. Every snippet starts with
`popfd`, which loads random initial flags from [esp], and ends with `ret` to
a magic address. The harness assembles all snippets into one fake code
section, lifts each snippet as a function with `cfg.Program.build_function`
and `lift.FunctionLifter`, compiles the generated C++ together with the
driver, and runs every test from many random initial states.
"""

from __future__ import annotations

import contextlib
import faulthandler
import gc
import hashlib
import json
import multiprocessing
import os
import platform
import random
import re
import signal
import struct
import subprocess
import sys
import threading
import time
from collections import Counter, defaultdict
from concurrent.futures import ProcessPoolExecutor, ThreadPoolExecutor, as_completed
from dataclasses import dataclass, field
from typing import TYPE_CHECKING

import iced_x86 as ix

from .. import overrides
from ..cfg import Program
from ..emit import ModuleInfo, analyze_flags, analyze_returns
from ..pe import Image, Section

if TYPE_CHECKING:
    from .known import Known

M32 = 0xFFFFFFFF

# Only an x86-64 host can run the native x87 reference (README.md). Its own
# binutils assemble 32-bit x86; elsewhere a cross toolchain does (Fedora's
# binutils-x86_64-linux-gnu, Debian's binutils-x86-64-linux-gnu).
HOST_X86 = platform.machine() in ("x86_64", "AMD64")
BINUTILS = os.environ.get("DIFFTEST_BINUTILS", "" if HOST_X86 else "x86_64-linux-gnu-")

# Guest memory layout shared with driver.cpp (sent in the spec's L line).
CODE_BASE = 0x30000000
DATA, DATA_SIZE = 0x20000000, 0x10000  # pointer-rich random data; memory operands point here
# The overrides suite's fixed slots, the first bytes of the data region
# (DATA + 0x00 to 0x17F: the tester's dwords and the stubs' worlds' slots),
# which its states' placements start above.
FIXED_SLOTS_END = 0x180
# Absolute memory operands and the game's other data are relocated here
# (game_place), the whole image at a fixed distance from the game's, so that
# every address keeps its distance from every other. Pages are filled as
# code touches them, so the room costs only what a test uses.
ABS, ABS_SIZE = 0x21000000, 0x900000
# The game's image base.
IMAGE_BASE = 0x400000
OUT, OUT_SIZE = 0x22000000, 0x1000  # observation slots written by the snippet scaffolding
# The stack, from 0x8000 above ESP0 down to room for the frames of 0x2700
# bytes (the city's completion of a building) below the snippets' shift.
STACK, STACK_SIZE = 0x2EFF8000, 0x18000
ESP0 = 0x2F008000
FS_BASE = OUT + 0x800  # fs: segment base (the TEB)
REGIONS = [(DATA, DATA_SIZE), (ABS, ABS_SIZE), (OUT, OUT_SIZE), (STACK, STACK_SIZE)]
# A large region for the tests that need one (Test.big: the DCL's, over whole
# saved games), which run in driver processes of their own whose layout has
# it, so that the others neither fill and compare it nor find it mapped.
BIG, BIG_SIZE = 0x24000000, 0x1000000
# Below the stack, for the same tests, room for the frames of the functions
# high in the call graph whose frames are larger than the stack holds (the
# new game's setup's, 0x6cc20 bytes, with the screen of the players'
# choices in it), so that its _chkstk's touches reach memory.
DEEP_STACK, DEEP_STACK_SIZE = STACK - 0xF8000, 0xF8000

EAX, ECX, EDX, EBX, ESP, EBP, ESI, EDI = range(8)
REG_NAMES = ["eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi"]

# Driver options (driver.cpp: enum Opt).
OPT_X87 = 1
OPT_NAN_ANY = 4
OPT_NATIVE = 32
OPT_FUNC = 64  # whole functions, whose random states may not end (driver.cpp: what is inconclusive)
OPT_FP_FILL = 128
OPT_SMALL_FILL = 256
OPT_TRAPS = 512  # set from Test.traps
OPT_NAN_MEM = 1024  # a NaN that Unicorn stored with fst/fstp m32/m64 equals any NaN of that size (driver.cpp)
OPT_NO_DEMAND = 2048  # no demand pages: accesses outside the fixed regions fault (driver.cpp)
# Note the blocks Unicorn runs, kept with each state's reference (driver.cpp):
# the overrides suite's, for its coverage of the originals (report.function_coverage).
OPT_COVER = 4096
# The region pages start with the image's initialised data (Build.image)
# where they hold it, the fill elsewhere (driver.cpp): the overrides suite's.
OPT_IMAGE = 8192

# x87 status word bits each instruction defines (compared); C0-C3 are
# undefined after the others.
SW_CC = 0x4500  # C3, C2, C0: compares
SW_ALL_CC = 0x4700
SW_C2 = 0x0400

# EFLAGS bits.
CF, PF, AF, ZF, SF, DF, OF = 0x1, 0x4, 0x10, 0x40, 0x80, 0x400, 0x800
FLAG_BIT = {"cf": CF, "pf": PF, "zf": ZF, "sf": SF, "of": OF}
IF, IOPL, NT, AC, ID = 0x200, 0x3000, 0x4000, 0x40000, 0x200000
# Bits compared after pushfd: all but AF, which is not modelled. Both sides
# run in user mode, where popfd changes NT, AC and ID (the CPU probes toggle
# ID and AC) but neither IF nor IOPL.
EFLAGS_COMPARED = M32 & ~AF

CCS = ["o", "no", "b", "ae", "e", "ne", "be", "a", "s", "ns", "p", "np", "l", "ge", "le", "g"]
CC_FLAGS = {
    "o": {"of"}, "no": {"of"}, "b": {"cf"}, "ae": {"cf"}, "e": {"zf"}, "ne": {"zf"},
    "be": {"cf", "zf"}, "a": {"cf", "zf"}, "s": {"sf"}, "ns": {"sf"}, "p": {"pf"}, "np": {"pf"},
    "l": {"sf", "of"}, "ge": {"sf", "of"}, "le": {"zf", "sf", "of"}, "g": {"zf", "sf", "of"},
}

# Observation slots in OUT.
SLOT_SETCC = OUT + 0x00  # 16 bytes, setcc after the tested code
SLOT_FLAGS = OUT + 0x10  # pushfd after the tested code
SLOT_FLAGS2 = OUT + 0x14  # pushfd in the successor block
SLOT_BRANCH = OUT + 0x20  # 1 = fell through, 2 = branch taken
SLOT_ADC = OUT + 0x24
SLOT_SBB = OUT + 0x28
SLOT_RCR = OUT + 0x2C
SLOT_SETCC2 = OUT + 0x30  # 16 bytes, setcc in the successor block
SLOT_ESP_SAVE = OUT + 0x40
SLOT_ESP = OUT + 0x44
SLOT_AX = OUT + 0x48
# The function a whole function's test calls, through this slot, so that a
# variant of the test can call another in its place (Test.redirect).
SLOT_CALL = OUT + 0x4C
# The vbtables that the stub of the popup's constructor gives its list of
# choices, the class's five (gen_overrides.GAME_STUBS, popup_construct).
SLOT_CHOICES_VBTABLES = OUT + 0x50
# The values of the choices that the stub of the popup's add_choice has
# been given since the popup's construction (a count, then up to 32), of
# which the stub of its showing returns the one the player picks.
SLOT_POPUP_CHOICES, POPUP_CHOICES_MAX = OUT + 0x100, 32
# The vtable that the stub of the popup's constructor gives the popup, whose
# slot 0x170 (the text's) is a callback (gen_overrides.GAME_STUBS).
SLOT_POPUP_VTABLE = OUT + 0x200
# The scenario's resource records of the units' move worlds (unit_move.py),
# in a place of their own, so that the world's other places stay as they
# were: up to 0x400 bytes.
SLOT_GOODS = OUT + 0x380


def game_place(a: int) -> int:
    """Where the tester keeps the game's address `a` (gen_overrides.Relocation):
    an address of the image at its distance from IMAGE_BASE in ABS; any
    other folded into ABS's first 64 KiB."""
    return ABS + a - IMAGE_BASE if IMAGE_BASE <= a < IMAGE_BASE + ABS_SIZE else ABS + (a & 0xFFFF)


def hb(v: int) -> str:
    return f"0x{v & M32:x}"


# ----------------------------------------------------------------- states


class Sparse:
    """An object of `size` bytes of which a state sets some: State.write
    writes only those, and the driver fills the others with random words,
    as it does every byte that a state does not write (driver.cpp:
    fill_regions). It reads as a bytearray, but a byte it does not set has
    no value here: reading one is an error, so that a state maker cannot
    take a decision from a byte that the driver gives another value."""

    __slots__ = ("data", "set")

    def __init__(self, size: int):
        self.data = bytearray(size)
        self.set = bytearray(size)

    def __len__(self) -> int:
        return len(self.data)

    def _span(self, key) -> tuple[int, int]:
        if isinstance(key, slice):
            lo, hi, step = key.indices(len(self.data))
            if step != 1:
                raise ValueError("a Sparse takes only contiguous slices")
            return lo, max(lo, hi)
        k = key + len(self.data) if key < 0 else key
        if not 0 <= k < len(self.data):
            raise IndexError(key)
        return k, k + 1

    def __setitem__(self, key, value):
        lo, hi = self._span(key)
        if isinstance(key, slice):
            value = bytes(value)
            if len(value) != hi - lo:
                raise ValueError("a Sparse does not change size")
            self.data[lo:hi] = value
        else:
            self.data[lo] = value
        self.set[lo:hi] = b"\1" * (hi - lo)

    def __getitem__(self, key):
        lo, hi = self._span(key)
        if self.set.find(0, lo, hi) >= 0:
            raise KeyError(f"bytes {lo:#x}..{hi:#x} of a Sparse are not all set: the driver fills them")
        return self.data[key]

    def pack_into(self, fmt: str, offset: int, *values):
        """struct.pack_into into this object."""
        data = struct.pack(fmt, *values)
        self[offset:offset + len(data)] = data

    def unpack_from(self, fmt: str, offset: int = 0) -> tuple:
        return struct.unpack(fmt, self[offset:offset + struct.calcsize(fmt)])

    def runs(self) -> list[tuple[int, bytes]]:
        """The set bytes: (offset, bytes) of each run of them."""
        out, at, n = [], 0, len(self.set)
        while at < n:
            lo = self.set.find(1, at)
            if lo < 0:
                break
            hi = self.set.find(0, lo)
            hi = n if hi < 0 else hi
            out.append((lo, bytes(self.data[lo:hi])))
            at = hi
        return out


@dataclass
class State:
    seed: int
    regs: list[int]
    eflags: int
    writes: list[tuple[int, bytes]] = field(default_factory=list)
    x87: tuple | None = None  # (cw, sw, tag, [8 x double bits]) in physical order
    files: list[tuple[int, str]] = field(default_factory=list)  # (address, path): written before `writes`
    zeros: list[tuple[int, int]] = field(default_factory=list)  # (address, size): after `files`, before `writes`
    # The values that ranges.reached marks as edge cases the game reaches,
    # and what ranges.check found outside the real games' values.
    reached: list[tuple[int | str, int, str]] = field(default_factory=list)
    ranges: list[tuple[str, str, bool]] = field(default_factory=list)
    # The parts of records of which the code reads those alone, placed apart
    # (unit_queries.place_strided), (lo, hi) or (lo, hi, the record's start):
    # the range check takes a record that has any as those parts, the bytes
    # between them other objects'.
    parts: list[tuple[int, ...]] = field(default_factory=list)
    # A partial record's nominal base can coincide with another's. Where
    # known, keep its kind too so the range walk cannot merge their fields.
    typed_parts: dict[tuple[str, int], list[tuple[int, int]]] = field(default_factory=dict)

    def read_written(self, addr: int, size: int) -> bytes:
        """The latest write containing the whole span, as generators read it.

        Writes only append during construction. Index new ones by page so a
        world's repeated lookups do not scan all its earlier objects.
        Partial later writes are deliberately not combined with that write.
        """
        if not hasattr(self, "_write_pages"):
            self._write_pages = {}
            self._indexed_writes = 0
        for k in range(self._indexed_writes, len(self.writes)):
            at, data = self.writes[k]
            for page in range(at >> 12, ((at + len(data) - 1) >> 12) + 1):
                self._write_pages.setdefault(page, []).append(self.writes[k])
        self._indexed_writes = len(self.writes)
        candidates = self._write_pages.get(addr >> 12, ()) if size else self.writes
        for at, data in reversed(candidates):
            if at <= addr and addr + size <= at + len(data):
                return data[addr - at:addr - at + size]
        raise KeyError(f"the state writes no {size} bytes at {addr:08x}")

    def write(self, addr: int, data: bytes | Sparse):
        """Writes `data` at `addr`, of a Sparse the bytes it sets. A byte
        that no state writes is the driver's random fill: write only those
        that the state sets."""
        if isinstance(data, Sparse):
            for off, run in data.runs():
                self.writes.append(((addr + off) & M32, run))
            return
        self.writes.append((addr & M32, bytes(data)))

    def write_file(self, addr: int, path: str):
        """The bytes of the file at `path`, which the driver reads, at `addr`:
        for data too large to pass in the spec."""
        if any(c.isspace() for c in path):
            raise ValueError(f"the driver cannot read a path with white space: {path!r}")
        self.files.append((addr & M32, path))

    def write_zeros(self, addr: int, size: int):
        """`size` zero bytes at `addr`, before the writes: for a large
        buffer that the game's memory holds cleared."""
        self.zeros.append((addr & M32, size))


EDGE32 = [0, 1, 2, 3, 7, 8, 0x1F, 0x20, 0x21, 0x7F, 0x80, 0x81, 0xFF, 0x100, 0x7FFF, 0x8000, 0x8001, 0xFFFF,
          0x10000, 0x7FFFFFFF, 0x80000000, 0x80000001, 0xFFFFFFFF, 0xFFFFFFFE, 0xFFFFFF80, 0xFFFFFF7F,
          0xFFFF8000, 0xFFFF7FFF, 0x55555555, 0xAAAAAAAA, 0x00FF00FF, 0xFF00FF00]


def rand32(rng: random.Random) -> int:
    r = rng.random()
    if r < 0.22:
        v = rng.choice(EDGE32)
    elif r < 0.37:
        v = rng.randint(-20, 20)
    elif r < 0.5:
        bits = rng.choice((8, 16))
        v = rng.getrandbits(bits)
        if rng.random() < 0.5 and v >> (bits - 1):
            v -= 1 << bits
    elif r < 0.6:
        v = DATA + rng.randrange(0, DATA_SIZE, 4)
    else:
        v = rng.getrandbits(32) >> rng.choice((0, 0, 0, 4, 12, 20, 28))
        if rng.random() < 0.2:
            v = -v
    if rng.random() < 0.08:
        # Random high byte patterns for ah/bh/ch/dh.
        v = (v & ~0xFF00) | (rng.choice((0, 0x80, 0x7F, 0xFF, rng.getrandbits(8))) << 8)
    return v & M32


def rand_eflags(rng: random.Random, df: bool = False) -> int:
    v = 0x202
    for bit in (CF, PF, AF, ZF, SF, OF):
        if rng.random() < 0.5:
            v |= bit
    if df and rng.random() < 0.5:
        v |= DF
    return v


def stack_ptr(rng: random.Random) -> int:
    """A stack address well below the snippet's own frame."""
    return ESP0 - 0x800 + rng.randrange(-0x200, 0x200, 4)


def data_target(rng: random.Random, size: int, margin: int = 0x400) -> int:
    t = DATA + rng.randrange(margin, DATA_SIZE - margin - size)
    if rng.random() < 0.8:
        t &= ~(min(size, 8) - 1) if size > 0 else ~0
    return t


class NoRoom(RuntimeError):
    """A state's placements fragmented its region past fitting one more."""


MAKE_TRIES = 8


class StateGen:
    """Random initial state plus constraints (callables applied in order).
    Indexed constraints also get the state's index in its test, so that the
    first states can go through a list of edge cases."""

    def __init__(self, cons=(), x87=None, df: bool = False, indexed=()):
        self.cons = list(cons)
        self.x87 = x87
        self.df = df
        self.indexed = list(indexed)

    def make(self, rng: random.Random, index: int = 0) -> State:
        # A state whose random placements left no room for one of them is made
        # again from the numbers drawn after it, so that the states that fit,
        # and the tests whose states all do, stay what they were.
        for _ in range(MAKE_TRIES - 1):
            try:
                return self.make_once(rng, index)
            except NoRoom:
                pass
        return self.make_once(rng, index)

    def make_once(self, rng: random.Random, index: int) -> State:
        st = State(seed=rng.getrandbits(64), regs=[rand32(rng) for _ in range(8)],
                   eflags=rand_eflags(rng, self.df))
        st.regs[ESP] = ESP0
        if self.x87 is not None:
            self.x87(rng, st)
        for c in self.cons:
            c(rng, st)
        for c in self.indexed:
            c(rng, st, index)
        return st


# -------------------------------------------------------------- snippets


@dataclass(eq=False)
class Snippet:
    lines: list[str]
    label: str = ""
    entry: int = 0
    name: str = ""  # assembler label of a callee snippet
    symbol: str = ""  # function name the recompiler sees (as from the Ghidra metadata)
    deps: list["Snippet"] = field(default_factory=list)  # callees assembled and lifted with this one
    # The targets of its switch jumps, by label (a game function's copy):
    # what the game's metadata says of the original, which the CFG may not
    # find in the copy's tables (jumps that index back from a table's
    # address, or skip its first entry).
    switches: dict[str, list[str]] = field(default_factory=dict)
    # A copy of a game function (gen_funcs.copy_snippet): the game address of
    # its first byte, the offset of its entry from there and the size of the
    # copied bytes, which keep their game offsets.
    copy_of: tuple[int, int, int] | None = None
    # A guest whose traps (ud2) are the checks of its answers
    # (gen_overrides.guest_snippet), which the lifter warns of.
    answers: bool = False
    # Where it was assembled: [start, end) (Build.assemble).
    span: tuple[int, int] = (0, 0)


@dataclass(eq=False)
class Test:
    snip: Snippet
    suite: str
    group: str  # aggregation key: instruction form or category
    desc: str
    gen: StateGen
    masks: dict[int, int] = field(default_factory=dict)  # memory dword -> compared bits
    gpr_masks: dict[int, int] = field(default_factory=dict)
    opts: int = 0
    nstates: int | None = None
    native: bytes | None = None  # x87 instruction bytes for the native oracle (OPT_NATIVE)
    sw_mask: int = 0  # x87 status word bits compared
    traps: bool = False  # every state traps (#DE): states that trap the same way on both sides count as compared
    reserve: int = 0  # further states, run only while no state has been compared
    reserve_gen: StateGen | None = None  # makes the reserve states instead of `gen`
    known: "Known | None" = None  # the known difference this test may show (known.match)
    # The named globals' places in the tester, for a known difference's
    # calls (known.Call).
    places: dict[str, int] = field(default_factory=dict)
    # Whole functions: the label of the return address the function must
    # return to (a state that returns elsewhere in Unicorn is inconclusive).
    ret_label: str = ""
    # Whole functions: (module, entry) of every game function the test's code
    # contains, the called one and its callees and tail-jump targets.
    functions: tuple[tuple[str, int], ...] = ()
    # Tests with the same key get the same states (by default each test its own).
    state_key: str = ""
    # [lo, hi) of memory not compared: the called function's stack frame,
    # which is dead after it returns. With `keeps`, it is compared where its
    # last writer in Unicorn's run keeps it: a copy of a game function whose
    # entry `keeps` has keeps the bytes at its (offset from its entry esp,
    # length) ranges and those from where its arguments end on (the first of
    # the pair), any other copy or code all it writes; return addresses in
    # copies as the game's (gen_overrides).
    dead: tuple[int, int] | None = None
    keeps: dict[int, tuple[int, tuple[tuple[int, int], ...]]] | None = None
    # Whether the test uses the BIG region, and its own limits (Unicorn's
    # translation blocks, the lifted code's CPU seconds) instead of the
    # driver's.
    big: bool = False
    limits: tuple[int, int] | None = None
    # A variant of another test, which runs in its place, from its states
    # and Unicorn's runs of them, with the lifted code's calls of each first
    # snippet of `redirect` going to the second (driver.cpp, D lines): the
    # hand-written function and the recompiled one, both against one run of
    # the original. The variant reports apart, with its own known
    # differences; the rest of what it compares is the other's.
    variant_of: "Test | None" = None
    redirect: tuple[tuple[Snippet, Snippet], ...] = ()
    variants: list["Test"] = field(default_factory=list)  # set by link_variants
    tid: int = -1

    def state_rng(self, seed: int) -> random.Random:
        return random.Random(f"{seed}:{self.state_key or f'{self.suite}:{self.group}:{self.desc}'}")


def link_variants(tests: list[Test]) -> list[Test]:
    """Each test's variants among `tests` (Test.variants), with the tests
    that a variant among them runs in, which must run for it."""
    out = list(dict.fromkeys(v for t in tests for v in ([t.variant_of] if t.variant_of else []) + [t]))
    for t in out:
        t.variants = [v for v in out if v.variant_of is t]
    return out


def own_pages(t: Test) -> list[int]:
    """The pages of the code that the test's snippet and its callees were
    assembled to (Build.assemble): all that Unicorn's runs of it may reach
    of the code and still be kept (driver.cpp)."""
    pages, seen, work = set(), set(), [t.snip]
    while work:
        s = work.pop()
        if id(s) in seen:
            continue
        seen.add(id(s))
        lo, hi = s.span
        pages.update(range(lo & ~0xFFF, hi, 0x1000))
        work += s.deps
    return sorted(pages)


def copies_of(snip: Snippet) -> list[Snippet]:
    """The copies of game functions among `snip` and its callees, each once."""
    out, seen, work = [], set(), [snip]
    while work:
        s = work.pop()
        if id(s) in seen:
            continue
        seen.add(id(s))
        if s.copy_of:
            out.append(s)
        work += s.deps
    return sorted(out, key=lambda s: s.entry)


def byte_line(data: bytes) -> str:
    return ".byte " + ", ".join(f"0x{b:02x}" for b in data)


def mask_byte(masks: dict[int, int], addr: int, keep: bool):
    """Exclude (keep=False) one byte of the OUT area from the comparison."""
    w = addr & ~3
    sh = (addr & 3) * 8
    m = masks.get(w, M32)
    if not keep:
        m &= ~(0xFF << sh)
    masks[w] = m & M32


def flags_mask(undef: set[str]) -> int:
    m = EFLAGS_COMPARED
    for f in undef:
        m &= ~FLAG_BIT[f]
    return m


# --------------------------------------------------------- build and run


def default_build_dir(root: str, name: str) -> str:
    """Where a checkout's tester builds by default: in the user's cache
    directory, outside the checkout (whose build/ is CMake's), one per
    checkout so that worktrees do not share objects or specs."""
    cache = os.environ.get("XDG_CACHE_HOME") or os.path.join(os.path.expanduser("~"), ".cache")
    root = os.path.realpath(root)
    tag = hashlib.sha256(root.encode()).hexdigest()[:8]
    return os.path.join(cache, "civ3-difftest", f"{os.path.basename(root)}-{tag}", name)


class Build:
    def __init__(self, root: str, build_dir: str, jobs: int, verbose: bool = False, defines: list[str] = (),
                 fresh: bool = False, keep_specs: str | None = None, fill_check: bool = False):
        self.root = root
        self._masked: list[int] | None = None
        self.dir = build_dir
        self.jobs = jobs
        self.verbose = verbose
        os.makedirs(build_dir, exist_ok=True)
        import unicorn

        ucdir = os.path.dirname(unicorn.__file__)
        self.uc_include = os.path.join(ucdir, "include")
        self.uc_lib = os.path.join(ucdir, "lib")
        self.cxx = os.environ.get("CXX", "g++")
        # Same code generation flags as the game build (CMakeLists.txt).
        self.gen_flags = ["-std=c++20", "-O2", "-ffp-contract=off", "-fno-tree-slp-vectorize",
                          "-fno-strict-aliasing", "-w"]
        # For every translation unit, e.g. guest.h's host knobs.
        self.defines = [f"-D{d}" for d in defines]
        self.hand_written: dict[int, str] = {}  # set by lift
        self.named: dict[int, str] = {}  # set by lift
        # Keep a copy of each spec that the drivers read (_run_spec), for
        # debugging (README.md, "Debugging a failure").
        self.keep_specs = keep_specs
        # Run every state's reference anew instead of taking it from the
        # cache of earlier runs' (run).
        self.fresh = fresh
        self.long_ok = False  # --long (check_cost)
        # The blocks of each overrides test's code that Unicorn ran, in its
        # states' runs and kept references (driver.cpp, opt_cover): (start,
        # size) by test id, set by run.
        self.coverage: dict[int, set[tuple[int, int]]] = defaultdict(set)
        # Run each overrides test's original again on its states with another
        # fill of the bytes they do not write (driver.cpp: check_fill). Not
        # part of the tests' keys: Unicorn's runs do not change with it.
        self.fill_check = fill_check
        # The image's initialised data, as (address, bytes) spans, that the
        # tests with OPT_IMAGE start from (gen_overrides.image_data): the
        # spec's R lines, from files written once per run.
        self.image: list[tuple[int, bytes]] = []
        self.reference_inputs: dict[str, list[str]] = {}

    def log(self, msg: str):
        print(msg, file=sys.stderr, flush=True)

    def sh(self, cmd: list[str]):
        if self.verbose:
            self.log(" ".join(cmd))
        r = subprocess.run(cmd, capture_output=True, text=True)
        if r.returncode != 0:
            raise RuntimeError(f"command failed: {' '.join(cmd)}\n{r.stdout}\n{r.stderr}")
        return r.stdout

    # -- assembly

    def assemble(self, snippets: list[Snippet]) -> bytes:
        lines = [".intel_syntax noprefix", ".text"]
        for k, s in enumerate(snippets):
            s.label = f"S{k}"
            lines.append(".p2align 4, 0xcc")
            lines.append(f"{s.label}:")
            lines.extend(s.lines)
        lines.append(".p2align 4, 0xcc")
        src = os.path.join(self.dir, "snippets.s")
        obj = os.path.join(self.dir, "snippets.o")
        elf = os.path.join(self.dir, "snippets.elf")
        binf = os.path.join(self.dir, "code.bin")
        with open(src, "w") as f:
            f.write("\n".join(lines) + "\n")
        self.sh([BINUTILS + "as", "--32", "-o", obj, src])
        # Linked at CODE_BASE so that absolute references (call targets in
        # registers, switch tables) are final.
        self.sh([BINUTILS + "ld", "-m", "elf_i386", f"-Ttext={CODE_BASE:#x}", "-e", "0", "-o", elf, obj])
        self.sh([BINUTILS + "objcopy", "-O", "binary", "-j", ".text", elf, binf])
        addr = {}
        for line in self.sh([BINUTILS + "nm", elf]).splitlines():
            parts = line.split()
            if len(parts) == 3:
                addr[parts[2]] = int(parts[0], 16)
        code = open(binf, "rb").read()
        for k, s in enumerate(snippets):
            # A callee snippet's entry is its named label (which need not be
            # its first byte).
            s.entry = addr[s.name] if s.name else addr[s.label]
            s.span = (addr[s.label], addr[snippets[k + 1].label] if k + 1 < len(snippets) else CODE_BASE + len(code))
        self.symbols = addr
        self.code = code
        return code

    # -- lifting

    def lift(self, code: bytes, snippets: list[Snippet], hand_written: dict[int, str] | None = None,
             named: dict[int, str] | None = None) -> dict[int, str]:
        """The lifted code of each snippet entry but those in `hand_written`
        (entry -> C++ name), which hand-written functions take the place of,
        as in the game build (emit.emit_module). The entries in `named` are
        lifted under that name: the recompiled functions hand-written code
        calls."""
        size = (len(code) + 0xFFF) & ~0xFFF
        mem = bytearray(code) + bytearray(size - len(code))
        img = Image(path="difftest", md5="", file_size=len(code), fnv1a=0, base=CODE_BASE, size=size,
                    entry=snippets[0].entry, is_dll=False, mem=mem,
                    sections=[Section(".text", CODE_BASE, size, size, True, False)],
                    imports=[], exports={})
        prog = Program(img, {"functions": [], "computed": []})
        for s in snippets:
            for jump, cases in s.switches.items():
                prog.switch[self.symbols[jump]] = [self.symbols[t] for t in cases]
        entries = sorted({s.entry for s in snippets})
        for s in snippets:
            prog.add_entry(s.entry, s.symbol or None)
        for e in entries:
            prog.functions[e] = prog.build_function(e)
        self.hand_written = dict(hand_written or {})
        self.named = dict(named or {})
        mod = ModuleInfo(prog, "dt", self.named | self.hand_written)
        # The same diagnostics the game build writes to *_warnings.txt.
        warnings = list(prog.warnings) + [f"{fn.entry:08x}: {r}" for fn in prog.functions.values()
                                          for r in fn.trap_reasons]
        lifters = analyze_flags(prog, mod, warnings)
        analyze_returns(prog, warnings)
        out = {}
        for e in entries:
            if e in self.hand_written:
                continue
            fl = lifters[e]
            out[e] = fl.lift()
            warnings += fl.warnings
        self.lift_warnings = warnings
        self.lifters = lifters
        self.prog = prog
        self.img = img
        return out

    # -- compilation

    def compile(self, code_bin: bytes, funcs: dict[int, str], planted: list[str] | None = None,
                names_header: str = "", names_source: str = "") -> str:
        """Compiles the lifted functions and the driver, and with hand-written
        functions (lift) the sources that define them, all of civ3/ and the
        test-only ones (tests/overrides), with `names_header` as their
        civ3_names.h (gen_overrides.generate); returns the executable.
        `planted` are sources of hand-written functions with planted bugs
        (selfcheck.py), which take the place of the others'. All are weak, so
        that the functions those need from other files are still there, and
        so that the stub of a hand-written function (gen_overrides.STUBS)
        takes its place for its callers, a planted file's too; each
        hand-written function's tests call it as `civ3_tested_<name>`
        (CIV3_TESTER in civ3/include/civ3/override.h), which only a planted
        bug's takes the place of: the linker keeps the first of weak
        definitions, and the planted objects come before the archive of the
        others."""
        entries = sorted(funcs)
        hand = sorted(self.hand_written.items())
        lifted = {e: self.named.get(e, f"dt_{e:08x}") for e in entries}
        self.write_if_changed(os.path.join(self.dir, "dt_funcs.h"), "#pragma once\n#include \"rc/guest.h\"\n\n" +
                              "".join(f"void {lifted[e]}(rc::Cpu& c);\n" for e in entries) +
                              "".join(f"void {name}(rc::Cpu& c);\n" for _, name in hand))
        nparts = max(1, min(64, len(entries) // 400))
        parts: list[list[int]] = [[] for _ in range(nparts)]
        for k, e in enumerate(entries):
            parts[k * nparts // len(entries)].append(e)
        srcs = []
        for k, part in enumerate(parts):
            text = "#include \"dt_funcs.h\"\n\nusing namespace rc;\n\n" + "\n".join(funcs[e] for e in part)
            srcs.append(self.write_if_changed(os.path.join(self.dir, f"dt_part_{k:03d}.cpp"), text))
        table = ["#include \"dt_funcs.h\"", "", "struct DifftestFn { uint32_t addr; rc::HostFn fn; };",
                 "extern const DifftestFn difftest_functions[] = {"]
        table += [f"    {{0x{e:08x}u, {name}}}," for e, name in sorted(list(lifted.items()) + hand)]
        table += ["};", f"extern const uint32_t difftest_function_count = {len(entries) + len(hand)}u;", ""]
        srcs.append(self.write_if_changed(os.path.join(self.dir, "dt_table.cpp"), "\n".join(table)))

        rt = os.path.join(self.root, "runtime")
        inc = ["-I", os.path.join(rt, "include"), "-I", self.dir] + self.defines
        jobs = []
        for s in srcs:
            jobs.append((s, self.gen_flags + inc))
        drv_flags = ["-std=c++20", "-O2", "-ffp-contract=off", "-Wall", "-Wextra", "-I", self.uc_include] + inc
        jobs.append((os.path.join(os.path.dirname(__file__), "driver.cpp"), drv_flags))
        for name in ("cpu.cpp", "log.cpp"):
            jobs.append((os.path.join(rt, "src", name), ["-std=c++20", "-O2", "-ffp-contract=off"] + inc))
        hw_jobs = []
        planted = planted or []
        if hand:
            from . import files
            from .gen_overrides import LAST_ERROR

            # The test-only overrides, and the tester's definitions of the
            # platform's file API, over files.py's file system.
            here = os.path.dirname(__file__)
            sources = overrides.sources(self.root) + sorted(
                os.path.join(d, f) for tests in ("overrides", "platform")
                for d, _, fs in os.walk(os.path.join(here, tests)) for f in fs if f.endswith(".cpp"))
            self.write_if_changed(os.path.join(self.dir, "civ3_names.h"), names_header)
            self.write_if_changed(os.path.join(self.dir, "tester_files.h"), files.header(LAST_ERROR))
            # As the game builds them (CMakeLists.txt), but each function in
            # a section of its own (below).
            hw_flags = ["-std=c++20", "-O2", "-ffp-contract=off", "-Wall", "-Wextra", "-ffunction-sections",
                        "-DCIV3_TESTER", "-I",
                        os.path.join(self.root, "civ3", "include"), "-I",
                        os.path.join(self.root, "platform", "include")] + inc
            weak = hw_flags + ["-DCIV3_DEFINE=__attribute__((weak))"]
            self.planted_flags = weak
            if names_source:
                jobs.append((self.write_if_changed(os.path.join(self.dir, "civ3_entry_copies.cpp"), names_source),
                             hw_flags))
            hw_jobs = [(src, weak) for src in sources]
            jobs += [(src, weak) for src in planted]
            # A hand-written source is linked whole where a test needs one
            # of its functions, and its others call recompiled functions
            # that a filtered run lifts none of: a definition of each that
            # traps, which a lifted one takes the place of.
            from .gen_overrides import TEST_TOML, TOML
            lifted_names = set(self.named.values())
            recompiled = sorted({ov.name for path in (TOML, TEST_TOML)
                                 for ov in overrides.load(path).values()
                                 if ov.recompiled and f"civ3_{ov.name}" not in lifted_names})
            fallbacks = self.write_if_changed(
                os.path.join(self.dir, "recompiled_fallbacks.cpp"), "#include \"civ3/override.h\"\n\n" +
                "".join(f"__attribute__((weak)) void civ3_{n}(rc::Cpu& c) "
                        f"{{ rc::trap(c, rc::rd32(c.mem, c.esp), \"{n} not lifted\"); }}\n" for n in recompiled))
            jobs.append((fallbacks, hw_flags))
        with ThreadPoolExecutor(self.jobs) as ex:
            objs = [obj for obj, _ in ex.map(lambda job: self.compile_object(*job), jobs + hw_jobs)]
        # The hand-written objects in an archive: the linker takes the ones
        # the table names, and drops the functions in them that nothing
        # calls (--gc-sections), so a run that tests some of them (--filter)
        # does not need the recompiled functions the others call, even those
        # in the same source file.
        archive = []
        if hw_jobs:
            archive = [os.path.join(self.dir, "handwritten.a")]
            if os.path.exists(archive[0]):
                os.unlink(archive[0])
            self.sh(["ar", "rcs", archive[0]] + objs[len(jobs):])
            objs = objs[:len(jobs)]
        exe = os.path.join(self.dir, "difftest")
        self.link_objects = objs + archive
        self.link(exe)
        with open(os.path.join(self.dir, "code.bin"), "wb") as f:
            f.write(code_bin)
        return exe

    def link(self, exe: str, planted: list[str] = ()):
        """Links against the common build, with a round's planted bugs
        before its weak definitions. Workers can share the read-only
        objects while keeping their sources and executables separate."""
        self.sh([self.cxx, "-o", exe] + list(planted) + self.link_objects +
                ["-Wl,--gc-sections", "-L", self.uc_lib, "-l:libunicorn.so.2", f"-Wl,-rpath,{self.uc_lib}",
                 "-lnettle", "-lpthread", "-lm"])

    def compile_object(self, src: str, flags: list[str]) -> tuple[str, bool]:
        """Compiles `src` unless its object is newer than it and every header
        it included (the compiler's dependency file), with the same flags.
        Returns the object and whether it was compiled."""
        obj = os.path.join(self.dir, os.path.basename(src) + ".o")
        stamp, depfile = obj + ".flags", obj + ".d"
        key = " ".join([self.cxx] + flags)
        if os.path.exists(obj) and os.path.exists(stamp) and os.path.exists(depfile) and open(stamp).read() == key:
            deps = open(depfile).read().replace("\\\n", " ").split(":", 1)[1].split()
            if all(os.path.exists(d) and os.path.getmtime(d) <= os.path.getmtime(obj) for d in deps):
                return obj, False
        self.sh([self.cxx] + flags + ["-MMD", "-MF", depfile, "-c", src, "-o", obj])
        with open(stamp, "w") as f:
            f.write(key)
        return obj, True

    @staticmethod
    def write_if_changed(path: str, text: str) -> str:
        if os.path.exists(path) and open(path).read() == text:
            return path
        with open(path, "w") as f:
            f.write(text)
        return path

    # -- specs

    def layout_line(self, big: bool = False, path: bool = True) -> str:
        """The spec's L line; without `path` as the reference keys have it,
        which other checkouts share."""
        parts = ["L", f"{CODE_BASE:x}", os.path.join(self.dir, "code.bin") if path else "-", f"{FS_BASE:x}"]
        for base, size in REGIONS + ([(BIG, BIG_SIZE), (DEEP_STACK, DEEP_STACK_SIZE)] if big else []):
            parts += [f"{base:x}", f"{size:x}"]
        return " ".join(parts)

    def head(self, t: Test) -> list[str]:
        """The spec lines of a test before its states, its T line without
        its id and first state, and without the U line."""
        from . import templates as T  # these import this module
        from .known import spec_lines

        opts = t.opts | (OPT_TRAPS if t.traps else 0) | (OPT_COVER if t.suite == "overrides" else 0)
        head = [f"T {t.snip.entry:x} {opts:x}"]
        head += [f"K {a:x} {m:x}" for a, m in sorted(t.masks.items()) if m != M32]
        head += [f"G {r:x} {m & M32:x}" for r, m in sorted(t.gpr_masks.items())]
        if t.native:
            head.append(f"N {t.native.hex()}")
        if t.sw_mask:
            head.append(f"C {t.sw_mask:x}")
        if t.ret_label:
            # After popfd and the shifted stack (templates.save_esp), the
            # call pushes the return address at ESP0 - ESP_SHIFT.
            head.append(f"Y {self.symbols[t.ret_label]:x} {ESP0 - T.ESP_SHIFT:x}")
        if t.dead:
            head.append(f"B {t.dead[0]:x} {t.dead[1]:x}{' writers' if t.keeps is not None else ''}")
        if t.keeps is not None:
            for s in copies_of(t.snip):
                lo, entry_off, size = s.copy_of
                end, keeps = t.keeps.get(lo + entry_off, (0, None))
                kept = " all" if keeps is None else " keep" + "".join(f" {o & M32:x} {n:x}" for o, n in keeps)
                head.append(f"O {s.entry - entry_off:x} {size:x} {lo:x} {s.entry:x} {end:x}{kept}")
        if t.known:
            head += spec_lines(t.known.allow, t.places)
        if t.limits:
            head.append(f"M {t.limits[0]:x} {t.limits[1]:x}")
        head.append("I " + " ".join(f"{p:x}" for p in own_pages(t)))
        return head

    def masked_readers(self, t: Test) -> list[int]:
        """Where the test's copies have the readers of new heap memory that
        the heap audit lists as masked (data/heap-reads.toml, docs/re/heap.md,
        "Classes"), whose fields keep some of the heap's bits, which the game
        masks out of every decision: the fill check counts the states that
        differ only in what they read apart (driver.cpp, traced_masked)."""
        from .. import heap_audit
        if self._masked is None:
            import tomllib
            self._masked = [ip for ip, c in heap_audit.classes().items() if c == "masked"]
            # And the readers of the stack's unset bytes whose copies nothing
            # reads (data/stack-reads.toml, each with its evidence).
            with open(os.path.join(os.path.dirname(__file__), "..", "data", "stack-reads.toml"), "rb") as f:
                self._masked = sorted(set(self._masked) | set(tomllib.load(f).get("copy", [])))
        out = []
        for s in copies_of(t.snip):
            lo, entry_off, size = s.copy_of
            out += [s.entry - entry_off + g - lo for g in self._masked if lo <= g < lo + size]
        return sorted(set(out))

    def reference_key(self, t: Test, head: list[str]) -> str:
        """What Unicorn's runs of the test depend on but its states
        (driver.cpp: state_key), which its references are kept by: of the
        code, the pages of its own (the I line of `head`, own_pages), which
        a run that reaches other code is not kept without (driver.cpp)."""
        h = hashlib.sha256(b"\n".join([self.reference_salt, self.layout_line(t.big, path=False).encode()] +
                                      [line.encode() for line in head]))
        for p in own_pages(t):
            h.update(self.code[p - CODE_BASE:p - CODE_BASE + 0x1000].ljust(0x1000, b"\0"))
        return h.hexdigest()

    def write_spec(self, f, units: list[Unit], nstates: int, seed: int) -> dict[int, float]:
        """Writes a spec of `units` to the binary stream `f`: tests, each
        with the range of its states to run, each state as soon as it is
        made, for the driver to run it while the next one is made. Returns
        how long making each test's states took."""
        from .known import spec_lines  # known imports this module

        big = {t.big for t, _, _ in units}
        if len(big) > 1:
            raise ValueError("a spec's tests all use the BIG region or none does")
        seconds = {}
        f.write((self.layout_line(big == {True}) + "\n").encode())
        for a, path in self.image_files:
            f.write(f"R {a:x} {path}\n".encode())
        for t, first, end in units:
            rng = t.state_rng(seed)
            head = self.head(t)
            saved = os.path.join(self.reference_dir, self.reference_keys[t.tid])
            head[0] = f"T {t.tid:x} " + head[0][2:] + (f" {first:x}" if first else "")
            inputs = [] if self.fresh else self.reference_inputs.get(self.reference_keys[t.tid], [])
            for path in inputs or ["-"]:
                head.append(f"U {self.reference_keys[t.tid]} {path} "
                            f"{saved}.{self.run_tag}.{t.tid:x}.{first:x}.part")
            # Only where the test's own lifted code is the original's: a
            # dedicated test of the hand-written side (gen_overrides.SIDES)
            # runs the hand-written functions themselves.
            if self.fill_check and t.suite == "overrides" and not t.desc.startswith("hand-written "):
                head.append(" ".join(["Z"] + [f"{a:x}" for a in self.masked_readers(t)]))
            for v in t.variants:
                head.append(f"D {v.tid:x} " + " ".join(f"{a.entry:x} {b.entry:x}" for a, b in v.redirect))
                if v.known:
                    head += spec_lines(v.known.allow, v.places)
            f.write("".join(line + "\n" for line in head).encode())
            n = t.nstates or nstates
            # Each state goes to the driver as soon as it is made, as the
            # driver runs it as soon as it is read: a part of a test can have
            # thousands of states of a world each, which neither side holds.
            # The states before `first` are made too, as each state is made
            # from the ones before it (their random numbers).
            seconds[t.tid] = 0.0
            rf = None
            # The why of an input only the first time (ranges.read_findings).
            said: set[str] = set()
            for k in range(end):
                start = time.perf_counter()
                try:
                    st = (t.reserve_gen if k >= n and t.reserve_gen else t.gen).make(rng, k)
                except NoRoom as e:
                    raise NoRoom(f"{t.group} | {t.desc}, state {k}: {e}") from e
                except ValueError as e:
                    # An invariant the state breaks (invariants.InvalidState),
                    # named with its test and state.
                    raise RuntimeError(f"{t.group} | {t.desc}, state {k}: {e}") from e
                if k < first:
                    continue
                # The time of the states it runs, without the writing's, which
                # waits while the driver runs the states before.
                seconds[t.tid] += time.perf_counter() - start
                if st.ranges and rf is None:
                    os.makedirs(os.path.join(self.dir, "ranges"), exist_ok=True)
                    rf = open(os.path.join(self.dir, "ranges", f"{t.tid:x}.{first:x}.tsv"), "w")
                for input_, why, edge in st.ranges:
                    rf.write(f"{t.tid:x}\t{k:x}\t{int(edge)}\t{input_}\t"
                             f"{'' if input_ in said else why}\t{t.group}\n")
                    said.add(input_)
                if k == n:
                    f.write(b"V\n")
                vals = [st.seed] + st.regs + [st.eflags]
                f.write(("S " + " ".join(f"{v & 0xFFFFFFFFFFFFFFFF:x}" for v in vals) + "\n").encode())
                if st.x87 is not None:
                    cw, sw, tag, regs = st.x87
                    f.write((f"X {cw:x} {sw:x} {tag:x} " + " ".join(f"{v:x}" for v in regs) + "\n").encode())
                for a, p in st.files:
                    f.write(f"F {a:x} {p}\n".encode())
                for a, size in st.zeros:
                    f.write(f"0 {a:x} {size:x}\n".encode())
                for a, data in st.writes:
                    f.write(b"W %x %x\n" % (a, len(data)))
                    f.write(data)
            if rf:
                rf.close()
            f.write(b"E\n")
            f.flush()
        return seconds

    def check_cost(self, tests: list[Test], costs: list[float], measured_costs: list[float]):
        """Guesses warn; measured work exceeding the budget needs --long,
        even when other parts of the run have no timings yet."""
        check_tracing(self.long_ok)
        kept = set() if self.fresh or any(name in os.environ for name in ("DIFFTEST_TRACE", "DIFFTEST_REACHES")) \
            else set(reference_inputs(self.reference_dir))
        tests = [t for t in tests if not t.variant_of]
        anew = sum(1 for t in tests if self.reference_keys[t.tid] not in kept)
        minutes = max(sum(costs) / max(self.jobs, 1), max(costs, default=0)) / 60
        measured_minutes = max(sum(measured_costs) / max(self.jobs, 1), max(measured_costs, default=0)) / 60
        print(f"estimated {minutes:.0f} min on {self.jobs} CPUs; {anew} of {len(tests)} tests without "
              f"Unicorn's kept results run every state under Unicorn", file=sys.stderr)
        if measured_minutes > LONG_RUN_MINUTES and not self.long_ok:
            raise SystemExit(f"measured work would take about {measured_minutes:.0f} min (over {LONG_RUN_MINUTES}): "
                             "pick the tests you need with --filter, or pass --long to run it anyway")
        if minutes > LONG_RUN_MINUTES and measured_minutes <= LONG_RUN_MINUTES:
            print("warning: the long estimate includes guesses; continuing without requiring --long", file=sys.stderr)

    def plan(self, tests: list[Test], nstates: int) -> tuple[list[list[Unit]], list[float], list[float]]:
        """The specs to run the tests in: so that `jobs` drivers taking them
        longest first finish together, the tests that take long have their
        states split over several, and the others share them. A test's times
        are from earlier runs (times.json), as long as it keeps its suite,
        group and description, else guesses: making a state, and running
        one, with Unicorn or with its result kept, as this run will. Returns
        the specs, their estimated times and the portions measured before."""
        timings = self.load_timings()
        kept = set() if self.fresh or any(name in os.environ for name in ("DIFFTEST_TRACE", "DIFFTEST_REACHES")) \
            else set(reference_inputs(self.reference_dir))
        make, run, measured_make = {}, {}, set()
        measured_run = {}
        tests = [t for t in tests if not t.variant_of]  # they run in theirs
        for t in tests:
            times = timings.get(timing_key(t), {})
            if "make" in times:
                measured_make.add(t.tid)
            n = state_count(t, nstates)
            # A test with limits of its own runs long by design.
            guess = 0.5 if t.limits else 2e-3 if t.big else 2e-4
            make[t.tid] = times.get("make", 0.0) * n
            mode = "kept" if self.reference_keys[t.tid] in kept else "unicorn"
            run[t.tid] = times.get(mode, times.get("unicorn", guess)) * n
            measured_run[t.tid] = times.get(mode, 0.0) * n
        target = max((sum(make.values()) + sum(run.values())) / (4 * self.jobs), 0.25)
        specs: list[list[Unit]] = []
        costs: list[float] = []
        measured_costs: list[float] = []
        for big in (False, True):
            spec, spec_cost, spec_measured = [], 0.0, 0.0
            for t in (t for t in tests if t.big == big):
                n = state_count(t, nstates)
                cost = make[t.tid] + run[t.tid]
                # The reserve states run only while no state was compared,
                # which a spec cannot know of the others. A part of a test
                # makes the states before it too.
                # With no generation timing, splitting can multiply an
                # expensive prefix's work across every cold worker.
                pieces = 1 if t.reserve or t.tid not in measured_make else max(
                    1, min(n, round(run[t.tid] / target)))
                if pieces > 1:
                    for k in range(pieces):
                        end = n * (k + 1) // pieces
                        specs.append([(t, n * k // pieces, end)])
                        costs.append(run[t.tid] / pieces + make[t.tid] * end / n)
                        measured_costs.append(measured_run[t.tid] / pieces + make[t.tid] * end / n)
                    continue
                if spec and spec_cost + cost > target:
                    specs.append(spec)
                    costs.append(spec_cost)
                    measured_costs.append(spec_measured)
                    spec, spec_cost, spec_measured = [], 0.0, 0.0
                spec.append((t, 0, n))
                spec_cost += cost
                spec_measured += make[t.tid] + measured_run[t.tid]
            if spec:
                specs.append(spec)
                costs.append(spec_cost)
                measured_costs.append(spec_measured)
        return specs, costs, measured_costs

    def run(self, exe: str, tests: list[Test], nstates: int, seed: int, max_print: int = 4) -> list[str]:
        """Runs the tests in specs (plan) of `jobs` driver processes at a
        time, each in a process of its own that writes its spec (making the
        states takes long too); returns the driver output lines, as one
        spec of all tests would give them."""
        global _RUN
        # Unicorn's run of a state depends on the driver, Unicorn and the C
        # library (libm's functions for x87 ones, picked for the CPU), the
        # test's own code (reference_key) and on the test and the state.
        salt = hashlib.sha256(b"reference cache 4")
        for p in [os.path.join(self.dir, "driver.cpp.o"), os.path.join(self.uc_lib, "libunicorn.so.2")] + \
                host_libraries():
            data = open(p, "rb").read()
            salt.update(len(data).to_bytes(8, "little") + data)
        salt.update(next(line for line in open("/proc/cpuinfo") if line.startswith(("flags", "Features"))).encode())
        # The image's data, which the states with OPT_IMAGE start from.
        if any(t.opts & OPT_IMAGE for t in tests) and not self.image:
            raise ValueError("tests start from the image's data, which the build has none of (Build.image)")
        self.image_files = []
        for a, data in self.image:
            path = os.path.join(self.dir, f"image-{a:08x}.bin")
            with open(path, "wb") as f:
                f.write(data)
            self.image_files.append((a, path))
            salt.update(a.to_bytes(4, "little") + len(data).to_bytes(8, "little") + data)
        self.reference_salt = salt.digest()
        saved = self.reference_dir = os.path.join(reference_root(), salt.hexdigest()[:16])
        os.makedirs(saved, exist_ok=True)
        self.reference_keys = {t.tid: self.reference_key(t, self.head(t)) for t in tests if not t.variant_of}
        self.coverage = defaultdict(set)
        # Other runs, of other checkouts too, may save to the same place at
        # the same time: this run's parts have its own tag.
        self.run_tag = f"{os.getpid():x}{time.time_ns():x}"
        # A file another run renames or drops between the listing and its
        # use is no longer there to sweep. The parts of a run that failed are
        # swept in every set, not just this run's: a change to the driver
        # starts a new set, and the old sets' parts would stay for good.
        for d in os.scandir(reference_root()):
            with contextlib.suppress(FileNotFoundError, NotADirectoryError):
                if not d.is_dir():
                    continue
                for e in os.scandir(d.path):
                    with contextlib.suppress(FileNotFoundError):
                        if e.name.endswith((".part", ".tmp")) and time.time() - e.stat().st_mtime > 86400:
                            os.unlink(e.path)  # from a run that failed
        prune_references(reference_root())
        self.reference_inputs = reference_inputs(saved)
        specs, costs, measured_costs = self.plan(tests, nstates)
        self.check_cost(tests, costs, measured_costs)
        # The copies of an earlier run's specs (keep_specs), and the spec
        # files that runs before the specs were streamed left.
        for f in os.listdir(self.dir):
            if re.fullmatch(r"spec_\d+\.(txt|bin)", f):
                os.unlink(os.path.join(self.dir, f))
        out: list[list[str]] = [[] for _ in specs]
        make: dict[int, float] = defaultdict(float)
        # The workers are forked (with the tests and their state makers,
        # which are not picklable), and from a process without other threads.
        # Frozen, the objects they inherit are not copied by their garbage
        # collection.
        _RUN = (self, exe, specs, nstates, seed, max_print)
        # A worker that hangs prints where on SIGUSR1 (kill -USR1 <pid>).
        faulthandler.register(signal.SIGUSR1, all_threads=True)
        gc.freeze()
        ex = ProcessPoolExecutor(self.jobs, mp_context=multiprocessing.get_context("fork"))
        try:
            order = sorted(range(len(specs)), key=lambda k: -costs[k])
            futures = {ex.submit(_run_spec, k): k for k in order}
            for f in as_completed(futures):
                out[futures[f]], spec_seconds = f.result()
                for tid, sec in spec_seconds.items():
                    make[tid] += sec
        finally:
            ex.shutdown(cancel_futures=True)
            gc.unfreeze()
            _RUN = None

        # Each spec printed up to max_print states of each kind for its part
        # of a test, in the order of the test's states.
        lines: dict[int, dict[str, list[str]]] = defaultdict(lambda: defaultdict(list))
        res: dict[int, list[int]] = {}
        run: dict[int, float] = defaultdict(float)
        cached: dict[int, int] = defaultdict(int)
        rerun = foreign = 0
        for line in (line for o in out for line in o):
            tag, tid, rest = (line.split(" ", 2) + [""])[:3]
            tid = int(tid, 16)
            if tag == "R":
                r = res.setdefault(tid, [0] * 6)
                for k, v in enumerate(rest.split()):
                    r[k] += int(v, 16)
            elif tag == "C":
                for b in rest.split():
                    a, n = b.split(":")
                    self.coverage[tid].add((int(a, 16), int(n, 16)))
            elif tag == "P":
                micros, n, again, other = (int(v, 16) for v in rest.split())
                run[tid] += micros * 1e-6
                cached[tid] += n
                rerun += again
                foreign += other
            else:
                lines[tid][tag].append(line)
        merged = []
        for t in tests:
            if t.tid not in res:
                continue
            p, f, z, _, _, k = r = res[t.tid]
            for tag, ls in lines[t.tid].items():
                # Every state not compared, which the report sums up by
                # where the original stopped.
                merged += ls if tag in "ZGW" else ls[:max_print]
            merged.append(f"R {t.tid:x} " + " ".join(f"{v:x}" for v in r))
        timings = self.load_timings()
        for t in tests:
            if t.tid not in res or t.variant_of:
                continue
            p, f, z, i, _, k = res[t.tid]
            n = state_count(t, nstates)
            times = timings.setdefault(timing_key(t), {})
            times["make"] = make[t.tid] / n
            if cached[t.tid] in (0, p + f + z + i + k):
                times["kept" if cached[t.tid] else "unicorn"] = run[t.tid] / n
        self.save_timings(timings)
        self.run_states = sum(p + f + z + i + k for p, f, z, i, _, k in res.values())
        self.cached_states, self.rerun_states, self.foreign_states = sum(cached.values()), rerun, foreign

        # Each spec saved the references of its part of a test.
        parts = defaultdict(list)
        for f in os.listdir(saved):
            if f.endswith(".ready") and f.split(".")[1] == self.run_tag:
                parts[f.split(".")[0]].append(os.path.join(saved, f))
        for key, paths in parts.items():
            path = os.path.join(saved, key + ".bin")
            with open(f"{path}.{self.run_tag}.tmp", "wb") as f:
                for p in paths:
                    with open(p, "rb") as part:
                        f.write(part.read())
            os.replace(f"{path}.{self.run_tag}.tmp", path)
            for p in paths:
                os.unlink(p)
            # A successful run compacts the sealed inputs it reused too.
            # They stay available if the coordinator dies before publishing.
            for p in self.reference_inputs.get(key, []):
                if p.endswith(".ready"):
                    os.unlink(p)
        # The tests' results are kept by their own code, so a change to the
        # code leaves most of them: those used last are kept, of every set
        # (a change to the driver makes a set anew), up to REFERENCE_BYTES.
        now = time.time()
        for t in (t for t in tests if not t.variant_of):
            try:
                os.utime(os.path.join(saved, self.reference_keys[t.tid] + ".bin"), (now, now))
            except FileNotFoundError:
                pass
        os.utime(saved)
        prune_references(reference_root())
        for d in os.scandir(reference_root()):
            with contextlib.suppress(FileNotFoundError, OSError):
                if d.is_dir() and d.path != saved and not any(os.scandir(d.path)):
                    os.rmdir(d.path)
        return merged

    def seal_references(self, units: list[Unit], complete: bool):
        """Publish only files the driver finished writing before it exited."""
        paths = []
        for t, first, _ in units:
            path = os.path.join(self.reference_dir,
                                f"{self.reference_keys[t.tid]}.{self.run_tag}.{t.tid:x}.{first:x}.part")
            if os.path.exists(path):
                paths.append(path)
        # On an abnormal exit the last file may have been cut short. Every
        # preceding file was closed and checked before the next was opened.
        for path in paths if complete else paths[:-1]:
            os.replace(path, path.removesuffix(".part") + ".ready")

    # The tests' times are kept with Unicorn's results, which they follow
    # (a kept result's state takes the lifted run's time), for every
    # checkout: a new one's first run plans its specs as a warm one does.
    def load_timings(self) -> dict[str, dict[str, float]]:
        try:
            with open(os.path.join(reference_root(), "times.json")) as f:
                return json.load(f)
        except FileNotFoundError:
            return {}

    def save_timings(self, timings: dict[str, dict[str, float]]):
        path = os.path.join(reference_root(), "times.json")
        os.makedirs(os.path.dirname(path), exist_ok=True)
        tmp = f"{path}.{os.getpid():x}.tmp"
        with open(tmp, "w") as f:
            json.dump(timings, f)
        os.replace(tmp, path)


# A test and the range of its states that a spec runs.
Unit = tuple[Test, int, int]

# The most that Unicorn's kept results take (Build.run): the whole suite
# keeps about 2 GiB, so this holds a few checkouts' and drivers' sets at
# once. DIFFTEST_CACHE_GIB sets another.
REFERENCE_BYTES = int(os.environ.get("DIFFTEST_CACHE_GIB") or 16) << 30
# Measured work estimated beyond this many minutes needs --long;
# guesses alone only warn (Build.check_cost).
LONG_RUN_MINUTES = 20


def check_tracing(long_ok: bool):
    """Called by the CLIs before costly preparation, and by Build.run for
    callers that use the harness directly."""
    if long_ok:
        return
    if "DIFFTEST_TRACE" in os.environ:
        raise SystemExit("instruction tracing (DIFFTEST_TRACE) requires --long")
    try:
        fill_traces = int(os.environ.get("DIFFTEST_FILL_TRACES") or "0")
    except ValueError:
        raise SystemExit("DIFFTEST_FILL_TRACES must be an integer") from None
    if fill_traces > 0:
        raise SystemExit("fill tracing (DIFFTEST_FILL_TRACES > 0) requires --long")


def reference_root() -> str:
    """Where Unicorn's results are kept (Build.run): shared by every
    checkout, as their keys cover all they depend on."""
    cache = os.environ.get("XDG_CACHE_HOME") or os.path.join(os.path.expanduser("~"), ".cache")
    return os.path.join(cache, "civ3-difftest", "reference")


def reference_inputs(directory: str) -> dict[str, list[str]]:
    """Compacted references and sealed shards left by interrupted runs."""
    found = defaultdict(list)
    for e in os.scandir(directory):
        if e.name.endswith((".bin", ".ready")):
            with contextlib.suppress(FileNotFoundError):
                found[e.name.split(".")[0]].append((e.stat().st_mtime_ns, e.path))
    return {key: [path for _, path in sorted(paths)] for key, paths in found.items()}


def prune_references(root: str):
    """Sealed shards count toward the same budget as compacted files."""
    kept = []
    for d in os.scandir(root):
        with contextlib.suppress(FileNotFoundError):
            if d.is_dir():
                for e in os.scandir(d.path):
                    if e.name.endswith((".bin", ".ready")):
                        with contextlib.suppress(FileNotFoundError):
                            st = e.stat()
                            kept.append((st.st_mtime_ns, st.st_size, e.path))
    total = 0
    for _, size, path in sorted(kept, reverse=True):
        total += size
        if total > REFERENCE_BYTES:
            with contextlib.suppress(FileNotFoundError):
                os.unlink(path)


def host_libraries() -> list[str]:
    """The C library and libm that this process runs with, as the driver
    does."""
    libs = sorted({line.split()[-1] for line in open("/proc/self/maps")
                   if re.search(r"/lib[cm]\.so\.\d+$", line.rstrip())})
    if [os.path.basename(p)[:4] for p in libs] != ["libc", "libm"]:
        raise RuntimeError(f"expected one C library and one libm loaded, not {libs}")
    return libs

# What the forked workers of Build.run run.
_RUN = None


class _Tee:
    """Writes to a stream and to a file."""

    def __init__(self, f, copy):
        self.f, self.copy = f, copy

    def write(self, data: bytes):
        self.f.write(data)
        self.copy.write(data)

    def flush(self):
        self.f.flush()


def _run_spec(k: int) -> tuple[list[str], dict[int, float]]:
    """Runs a driver on spec k, which it reads from a pipe as it is made: a
    full run's specs take tens of gigabytes, which no file holds."""
    b, exe, specs, nstates, seed, max_print = _RUN
    p = subprocess.Popen([exe, "-", str(max_print)], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                         stderr=subprocess.PIPE, bufsize=1 << 20)
    # The driver prints as it runs the tests, while they are written.
    out: dict[str, bytes] = {}
    readers = [threading.Thread(target=lambda name, f: out.__setitem__(name, f.read()), args=(name, f))
               for name, f in (("stdout", p.stdout), ("stderr", p.stderr))]
    for r in readers:
        r.start()
    keep = b.keep_specs is not None and (not b.keep_specs or any(
        re.search(b.keep_specs, t.group) or re.search(b.keep_specs, t.desc) for t, _, _ in specs[k]))
    copy = open(os.path.join(b.dir, f"spec_{k}.bin"), "wb") if keep else None
    seconds: dict[int, float] = {}
    try:
        seconds = b.write_spec(_Tee(p.stdin, copy) if copy else p.stdin, specs[k], nstates, seed)
    except BrokenPipeError:
        pass  # the driver failed, which its status shows
    finally:
        # Also where making a state failed: the driver waits for the rest
        # of its spec until its input ends.
        try:
            p.stdin.close()
        except BrokenPipeError:
            pass
        if copy:
            copy.close()
        code = p.wait()
        for r in readers:
            r.join()
        b.seal_references(specs[k], complete=code == 0)
    lines = out["stdout"].decode(errors="replace").splitlines()
    if code != 0:
        # The test it failed in: the first without its results.
        done = {int(line.split()[1], 16) for line in lines if line.startswith("R ")}
        t, first, end = next(((t, a, b) for t, a, b in specs[k] if t.tid not in done), (None, 0, 0))
        at = f" in {t.group} | {t.desc}, states {first} to {end - 1}" if t else ""
        raise RuntimeError(f"driver failed on spec {k}{at} ({code}):\n{out['stderr'].decode(errors='replace')[-4000:]}")
    return lines, seconds


def state_count(t: Test, nstates: int) -> int:
    return (t.nstates or nstates) + t.reserve


def timing_key(t: Test) -> str:
    return f"{t.suite}:{t.group}:{t.desc}"


# ------------------------------------------------------- lifter warnings

_FLAG_WARNING = re.compile(r"^([0-9a-f]{8}): ([0-9a-f]{8}): (?:reads flag (\w+) after call \(assumed false\)|"
                           r"flag (\w+) live out of block after call/div)$")
_LIFT_ERROR = re.compile(r"^([0-9a-f]{8}): lift error at [0-9a-f]{8}: ")


def check_warnings(prog: Program, warnings: list[str],
                   tests: list[Test]) -> tuple[Counter, list[tuple[str, list[Test]]]]:
    """Splits the lifter's warnings into expected ones (counted by kind) and
    the others, each with the tests whose code it is in. Expected are flags
    read after a `div`, which leaves them undefined (the tests mask them, and
    the lifter's choice is free), lift errors in tests whose known
    difference allows the trap they cause, and the traps of the guests'
    checks of their answers (Snippet.answers). Anything else (flags read after a
    call, traps, CFG warnings) means the lifted code is not what the test
    meant to check."""
    from .known import STATUS  # known imports this module

    by_entry: dict[int, list[Test]] = defaultdict(list)
    checking: set[int] = set()
    for t in tests:
        for s in dict.fromkeys([t.snip] + t.snip.deps):
            by_entry[s.entry].append(t)
            if s.answers:
                checking.add(s.entry)
    expected: Counter = Counter()
    unexpected = []
    for w in warnings:
        m = _FLAG_WARNING.match(w)
        if m and _flag_provider(prog, int(m.group(1), 16), int(m.group(2), 16), m.group(3) or m.group(4),
                                m.group(4) is not None) in ("div", "idiv"):
            expected["flag read after div (undefined)"] += 1
            continue
        m = _LIFT_ERROR.match(w)
        users = by_entry.get(int(w[:8], 16), []) if re.match(r"^[0-9a-f]{8}:", w) else []
        if users and int(w[:8], 16) in checking and re.match(r"^[0-9a-f]{8}: ud2 at ", w):
            expected["a stub's check of its answer (ud2)"] += 1
            continue
        if m and users and all(t.known and t.known.allow.kinds & STATUS for t in users):
            expected["lift error, allowed as a known difference"] += 1
            continue
        unexpected.append((w, users))
    return expected, unexpected


def _flag_provider(prog: Program, entry: int, ip: int, flag: str, inclusive: bool) -> str | None:
    """Mnemonic of the instruction that last set `flag` (or was a call)
    before `ip` (up to and including it if `inclusive`) in its block: the
    lifter tracks flag providers per block."""
    bit = getattr(ix.RflagsBits, flag.upper())
    for b in prog.functions[entry].blocks.values():
        if not any(ins.ip == ip for ins in b.insns):
            continue
        provider = None
        for ins in b.insns:
            if ins.ip == ip and not inclusive:
                break
            if ins.i.flow_control in (ix.FlowControl.CALL, ix.FlowControl.INDIRECT_CALL) or ins.i.rflags_modified & bit:
                provider = ins.mn
            if ins.ip == ip:
                break
        return provider
    return None
