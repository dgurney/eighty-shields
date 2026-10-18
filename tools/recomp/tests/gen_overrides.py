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
- int64, divisor64: 64-bit values, divisor64 with 0, 1, -1 and INT64_MIN;
- shift64: a shift count in cl (0, 31, 32, 63, 64 and above), with random
  bits in the rest of ecx.

The first states go through each argument's edge cases: strings and
buffers start at every alignment, strings end at every alignment, half of
them with the terminator in the last dword of the data region (buffers end
there), and the 64-bit arguments go through every pair of edge values.
"""

from __future__ import annotations

import os
import random

from .. import overrides as overrides_toml
from . import templates as T
from .assumptions import Checker
from .gen_forms import game_programs, game_release
from .gen_funcs import copy_snippet, function_info, globals_init, targets
from .harness import (DATA, DATA_SIZE, EAX, ECX, EDX, ESP0, OPT_FP_FILL, OPT_FUNC, OPT_NAN_ANY, OPT_NO_DEMAND, OPT_X87,
                      STACK, Snippet, StateGen, Test)

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
TOML = os.path.join(ROOT, "civ3", "overrides.toml")
EXE = "Civ3Conquests.exe"
M64 = (1 << 64) - 1
DATA_END = DATA + DATA_SIZE
REGS = {"eax": EAX, "ecx": ECX, "edx": EDX}

INT64_EDGES = [0, 1, M64, 1 << 63, (1 << 63) - 1, 0xFFFFFFFF, 1 << 32, -(1 << 32) & M64]
DIVISOR64_EDGES = [0, 1, M64, 1 << 63, 2, -2 & M64, 0xFFFFFFFF, 1 << 32]
SHIFT64_EDGES = [0, 1, 31, 32, 33, 63, 64, 65, 127, 128, 255]
NUMERIC = {"int64": INT64_EDGES, "divisor64": DIVISOR64_EDGES, "shift64": SHIFT64_EDGES}
# Edge cases of the other kinds, gone through in turn.
EDGES = {"string": 32, "similar-string": 16, "byte": 4, "count": 8, "buffer": 8}
KINDS = set(NUMERIC) | set(EDGES)
RANDOM_STATES = 64


def parse_args(ov) -> list[tuple[str | None, str]]:
    """(register or None for the next stack argument, kind) per argument."""
    out = []
    for a in ov.args:
        reg, _, kind = a.rpartition("=")
        if kind not in KINDS or reg and reg not in ("edx:eax", "eax", "ecx", "edx"):
            raise ValueError(f"{TOML}: [{ov.name}] has an argument {a!r} the tester does not know")
        out.append((reg or None, kind))
    return out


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


def make_args(ov):
    """The indexed state constraint that sets up `ov`'s arguments."""
    args = parse_args(ov)
    numeric = [k for _, k in args if k in NUMERIC]
    radix = [len(NUMERIC[k]) for k in numeric]
    enumerated = 1
    for r in radix:
        enumerated *= r
    enumerated = max([min(enumerated, 128)] + [EDGES[k] * 2 for _, k in args if k in EDGES])

    def f(rng: random.Random, st, index: int):
        edge = index < enumerated
        lay = Layout(rng)
        vals: list[int | None] = [None] * len(args)
        strings: list[bytes] = []
        # Strings first: the other kinds depend on them.
        for j, (_, kind) in enumerate(args):
            if kind not in ("string", "similar-string"):
                continue
            e = index % EDGES[kind]
            if kind == "string" or not strings:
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
            vals[j] = a
        first = strings[0] if strings else b""
        n = len(first)
        digit = index
        for j, (_, kind) in enumerate(args):
            if kind in NUMERIC:
                edges = NUMERIC[kind]
                if edge:
                    v = edges[digit % len(edges)]
                    digit //= len(edges)
                elif kind == "shift64":
                    v = rng.randrange(64) if rng.random() < 0.7 else rng.randrange(64, 256)
                else:
                    v = int64(rng, kind == "divisor64")
                vals[j] = v
            elif kind == "byte":
                e = index % EDGES[kind] if edge else rng.randrange(4)
                if not first:
                    b = 0 if e == 1 else rng.randrange(256)
                elif e == 0:
                    b = rng.choice(first)
                elif e == 2:
                    b = next((x for x in rng.sample(range(1, 256), 255) if x not in first), 0)
                else:
                    b = 0 if e == 1 else first[0]
                vals[j] = rng.getrandbits(24) << 8 | b
            elif kind == "count":
                e = index % EDGES[kind] if edge else rng.randrange(8)
                vals[j] = max(0, [0, 1, n - 1, n, n + 1, n + rng.randrange(2, 17), rng.randrange(2 * n + 9),
                                  n + rng.randrange(17, 201)][e])
        count = next((vals[j] for j, (_, k) in enumerate(args) if k == "count"), 0)
        for j, (_, kind) in enumerate(args):
            if kind == "buffer":
                e = index % EDGES[kind] if edge else rng.randrange(8)
                at_end = e >= 4 if edge else rng.random() < 0.2
                vals[j] = lay.place(count, e % 4 if edge else rng.randrange(4), end=DATA_END if at_end else None)
        slot = 1
        for j, (reg, kind) in enumerate(args):
            v = vals[j]
            if reg == "edx:eax":
                st.regs[EAX], st.regs[EDX] = v & 0xFFFFFFFF, v >> 32
            elif reg == "ecx" and kind == "shift64":
                st.regs[ECX] = rng.getrandbits(24) << 8 | v
            elif reg:
                st.regs[REGS[reg]] = v & 0xFFFFFFFF
            else:
                words = [v & 0xFFFFFFFF, v >> 32] if kind in ("int64", "divisor64") else [v]
                for w in words:
                    st.write(arg_addr(slot), w.to_bytes(4, "little"))
                    slot += 1

    return f, enumerated


def arg_addr(k: int) -> int:
    """Stack argument k (from 1) at the called function's entry."""
    return ESP0 - T.ESP_SHIFT + 4 * k


def popped(fn) -> int:
    """The argument bytes the function's `ret` pops."""
    ns = {b.last.i.immediate(0) if b.last.i.op_count else 0 for b in fn.blocks.values() if b.kind == "ret"}
    if len(ns) != 1:
        raise RuntimeError(f"{fn.entry:08x} returns with ret {', '.join(map(str, sorted(ns)))}")
    return ns.pop()


def generate(game_dir: str, rng: random.Random, toml: str = TOML,
             names: list[str] | None = None) -> tuple[list[Test], dict[int, str]]:
    """The tests, and the hand-written functions they need (copy entry ->
    C++ name) for harness.Build.lift. `names` limits them to those overrides."""
    release = game_release(game_dir)
    _, img, prog = next(p for p in game_programs(game_dir) if p[0] == EXE)
    ch = Checker(prog, EXE, {})
    copies: dict[int, Snippet] = {}
    tests: list[Test] = []
    hand_written: dict[str, str] = {}  # override copy label -> C++ name
    for va, ov in sorted(overrides_toml.load(toml, release).items()):
        if names is not None and ov.name not in names:
            continue
        args, enumerated = make_args(ov)
        # The original and everything it calls, copied.
        closure, work = [], [va]
        while work:
            f = work.pop()
            if f not in closure:
                closure.append(f)
                work += sorted(targets(prog.functions[f]))
        infos = {f: function_info(img, prog.functions[f], ch) for f in closure}
        for f, info in infos.items():
            if info is None or info[5]:
                raise RuntimeError(f"override {ov.name}: the tester cannot copy {f:08x}"
                                   + (f" ({info[5]})" if info else ""))
            if f not in copies:
                copies[f] = copy_snippet(EXE, f, info, prefix="O", callees="O")
        deps = [copies[f] for f in closure]
        has_x87 = any(infos[f][3] for f in closure)
        init = {}
        for f in closure:
            init.update(infos[f][4])
        # The hand-written function's test calls a copy of its own, whose
        # entry the lifted side replaces with the hand-written function.
        own = copy_snippet(EXE, va, infos[va], prefix="H", callees="O")
        hand_written[own.name] = f"civ3_{ov.name}"
        dead = (STACK, ESP0 - T.ESP_SHIFT + 4 + popped(prog.functions[va]))
        gpr = {ECX: 0} | ({} if ov.returns == "edx:eax" else {EDX: 0})
        opts = OPT_FUNC | OPT_NO_DEMAND | (OPT_X87 | OPT_NAN_ANY | OPT_FP_FILL if has_x87 else 0)
        for who, target, extra in ((f"civ3_{ov.name}", own, [own] + deps), ("recompiled", copies[va], deps)):
            ret = f"R_{target.name}"
            snip = Snippet(["popfd"] + T.save_esp(True) + [f"call {target.name}", f"{ret}:"] + T.restore_esp(True)
                           + ["ret"])
            snip.deps = extra
            gen = StateGen([globals_init(init)], df=False, indexed=[args])
            tests.append(Test(snip, "overrides", f"override {ov.name}", f"{who} against {EXE}:{va:08x}", gen,
                              gpr_masks=dict(gpr), opts=opts, nstates=enumerated + RANDOM_STATES, ret_label=ret,
                              functions=tuple((EXE, f) for f in closure), state_key=f"overrides:{ov.name}",
                              dead=dead))
    return tests, hand_written


def resolve(hand_written: dict[str, str], snippets: list[Snippet]) -> dict[int, str]:
    """generate's hand-written functions by the entries of the assembled copies."""
    entry = {s.name: s.entry for s in snippets if s.name}
    return {entry[n]: name for n, name in hand_written.items()}
