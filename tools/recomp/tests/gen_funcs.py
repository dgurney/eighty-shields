"""Whole game functions with their real control flow: loops, branches on
flags computed in other blocks, and calls between game functions.

A function qualifies if it and every function it calls (directly, without
imports or indirect calls) have no switch tables, tail calls or traps. The
functions are copied byte for byte (relative branches stay valid), with
absolute memory operands relocated into the ABS region and call targets
redirected to the copies. A wrapper snippet calls the copy with random
registers (half of them pointers into DATA) and random, pointer-rich stack
arguments; registers, memory and the x87 state are compared afterwards.
"""

from __future__ import annotations

import json
import os
import pickle
import random
from collections import Counter

import iced_x86 as ix

from ..cfg import Program
from ..pe import Image
from . import templates as T
from .assumptions import Checker
from .gen_forms import EXCLUDED, GAME_FILES, relocate_absolute
from .harness import (ABS, DATA, DATA_SIZE, ESP, OPT_FP_FILL, OPT_LIMIT, OPT_NAN_ANY, OPT_SMALL_FILL, OPT_X87, Snippet,
                      StateGen, Test, byte_line)
from .isa import mem_op, mnemonic
from .values import x87_state

F = ix.FlowControl
MAX_CLOSURE = 24
MAX_BYTES = 0x3000


def simple(fn) -> bool:
    if fn.trap_reasons:
        return False
    for b in fn.blocks.values():
        if b.kind not in ("fall", "jmp", "jcc", "ret"):
            return False
        for ins in b.insns:
            i = ins.i
            if i.flow_control == F.INDIRECT_CALL:
                return False
            if i.flow_control == F.CALL and i.op0_kind != ix.OpKind.NEAR_BRANCH32:
                return False
            mn = mnemonic(i)
            if mn in EXCLUDED and mn not in ("int3",) or i.segment_prefix == ix.Register.GS:
                return False
            if mn in ("popfd", "popf"):
                return False  # may pop TF from data
    return True


# Functions that no random initial state runs to completion, so their tests
# would compare nothing: loops over [begin, end) ranges of 0x348-byte
# (004b2300 and the copies 004b2370, 004b2480, 004b25c0), 12-byte (004f6d40)
# or 4-byte (004f9e40) elements whose bounds are arguments, a recursion over a
# table of child indices (004450d0), and a loop through word tables reached
# from its arguments (00667790).
NEEDS_RELATED_INPUTS = {("Civ3Conquests.exe", va) for va in (
    0x004450d0, 0x004b2300, 0x004b2370, 0x004b2480, 0x004b25c0, 0x004f6d40, 0x004f9e40, 0x00667790)}


def entry_problem(fn, ch: Checker) -> str | None:
    """Why the wrapper cannot call `fn`, if it cannot: case labels and
    epilogues of other functions that the code-pointer scan found run on
    their parent's frame, and some code leaves non-locally."""
    ch.stack(fn)
    if any(d != 0 for d, _ in ch.ret_deltas.get(fn.entry, ())):
        return "returns through another stack slot"
    state = {fn.entry: (0, None)}
    work = [fn.entry]
    while work:
        b = fn.blocks.get(work.pop())
        if b is None:
            continue
        esp, ebp = state[b.start]
        for ins in b.insns:
            if ins is b.last and b.kind in ("ret", "tail", "tailcc"):
                break
            i = ins.i
            if i.op_count == 2 and i.op0_kind == ix.OpKind.REGISTER and i.op0_register == ix.Register.ESP \
                    and i.op1_kind == ix.OpKind.MEMORY or ins.mn == "pop" and i.op0_register == ix.Register.ESP:
                return "loads esp from memory"
            esp, ebp = (None, None) if ch.is_chkstk_call(i) else ch.step(i, esp, ebp)
            if esp is not None and esp > 0:
                return "pops its return address"
        for t in b.succs:
            if t not in state:
                state[t] = (esp, ebp)
                work.append(t)
    return None


def collect(game_dir: str, cache_dir: str):
    """{(module, entry): (lo, bytes, calls{offset: callee}, has_x87, globals,
    entry problem or None)} for every function whose call closure is simple."""
    cache = os.path.join(cache_dir, "funcs.pickle")
    stamp = []
    for exe, meta in GAME_FILES:
        for p in (os.path.join(game_dir, "Conquests", exe),
                  os.path.join(os.path.dirname(__file__), "..", "data", meta)):
            stamp.append((p, os.path.getmtime(p)))
    for p in ("cfg.py", "pe.py", "tests/gen_funcs.py", "tests/assumptions.py"):
        p = os.path.join(os.path.dirname(__file__), "..", p)
        stamp.append((p, os.path.getmtime(p)))
    if os.path.exists(cache):
        with open(cache, "rb") as f:
            data = pickle.load(f)
        if data.get("stamp") == stamp:  # caches from before the stamp are keyed by function
            return data["funcs"]
    out = {}
    for exe, meta in GAME_FILES:
        img = Image.load(os.path.join(game_dir, "Conquests", exe))
        prog = Program(img, json.load(open(os.path.join(os.path.dirname(__file__), "..", "data", meta))))
        prog.discover()
        ok = {va for va, fn in prog.functions.items() if simple(fn)}
        changed = True
        while changed:  # drop functions that call unqualified ones
            changed = False
            for va in list(ok):
                if any(t not in ok for t in prog.functions[va].calls):
                    ok.discard(va)
                    changed = True
        ch = Checker(prog, exe, {})
        for va in ok:
            fn = prog.functions[va]
            lo = min(fn.blocks)
            hi = max(b.insns[-1].next for b in fn.blocks.values() if b.insns)
            if hi - lo > MAX_BYTES:
                continue
            raw = bytearray(img.read(lo, hi - lo))
            calls = {}
            has_x87 = False
            good = True
            globals_ = {}  # relocated address -> the game's initial bytes there
            for b in fn.blocks.values():
                for ins in b.insns:
                    off = ins.ip - lo
                    if ins.mn.startswith("f"):
                        has_x87 = True
                    if ins.i.flow_control == F.CALL:
                        if raw[off] != 0xE8:
                            good = False
                        calls[off] = ins.i.near_branch_target
                        continue
                    old = bytes(raw[off:off + ins.len])
                    new = relocate_absolute(old)
                    if len(new) != ins.len:
                        good = False
                    if new != old:
                        mo = mem_op(ins.i)
                        if img.contains(mo.disp):
                            globals_[ABS + (mo.disp & 0xFFFF)] = img.read(mo.disp, max(mo.size, 4))
                    raw[off:off + ins.len] = new
            if good:
                out[(exe, va)] = (lo, bytes(raw), calls, has_x87, globals_, entry_problem(fn, ch))
    with open(cache, "wb") as f:
        pickle.dump({"stamp": stamp, "funcs": out}, f)
    return out


def label(exe: str, va: int) -> str:
    return f"G_{exe.split('.')[0]}_{va:08x}"


def copy_snippet(exe: str, va: int, info) -> Snippet:
    lo, raw, calls = info[:3]
    lines = []
    pos = 0
    entry_off = va - lo
    marks = sorted(set(calls) | {entry_off})
    for off in marks:
        if off > pos:
            lines.append(byte_line(raw[pos:off]))
            pos = off
        if off == entry_off:
            lines.append(f"{label(exe, va)}:")
        if off in calls:
            lines += [".byte 0xe8", f".long {label(exe, calls[off])} - . - 4"]
            pos = off + 5
    if pos < len(raw):
        lines.append(byte_line(raw[pos:]))
    s = Snippet(lines)
    s.name = label(exe, va)
    return s


def globals_init(init: dict[int, bytes]):
    """The game's initial values of the globals a function reads (constants
    such as 2.0 or pi in CRT code)."""
    def f(rng, st):
        for a, data in init.items():
            st.write(a, data)
    return f


def pointer_regs(rng, st):
    for r in range(8):
        if r != ESP and rng.random() < 0.5:
            st.regs[r] = DATA + rng.randrange(0x400, DATA_SIZE - 0x400) & ~3


def generate(game_dir: str, cache_dir: str, rng: random.Random, n: int) -> tuple[list[Test], Counter]:
    """The tests, and how many sampled functions were not called because of
    each entry problem."""
    funcs = collect(game_dir, cache_dir)
    copies: dict[tuple, Snippet] = {}

    def closure(key):
        seen, work = [], [key]
        while work:
            k = work.pop()
            if k in seen:
                continue
            seen.append(k)
            work += [(k[0], t) for t in funcs[k][2].values()]
        return seen

    tests = []
    skipped: Counter = Counter()
    keys = sorted(funcs)
    for key in rng.sample(keys, min(n, len(keys))):
        why = funcs[key][5] or ("needs related inputs" if key in NEEDS_RELATED_INPUTS else None)
        if why:
            skipped[why] += 1  # still tested as a callee
            continue
        cl = closure(key)
        if len(cl) > MAX_CLOSURE:
            continue
        deps = []
        for k in cl:
            if k not in copies:
                copies[k] = copy_snippet(k[0], k[1], funcs[k])
            deps.append(copies[k])
        has_x87 = any(funcs[k][3] for k in cl)
        exe, va = key
        lines = ["popfd"] + T.save_esp(True) + [f"call {label(exe, va)}"] + T.restore_esp(True) + ["ret"]
        snip = Snippet(lines)
        snip.deps = deps
        opts = OPT_LIMIT | OPT_SMALL_FILL | (OPT_X87 | OPT_NAN_ANY | OPT_FP_FILL if has_x87 else 0)
        init = {}
        for k in cl:
            init.update(funcs[k][4])
        # x87 arguments: a few registers may be in use on entry.
        # C1 starts clear: QEMU's compares leave it alone, the x87's clear it.
        x87 = x87_state(0, 3, c1=False) if has_x87 else None
        gen = StateGen([pointer_regs, globals_init(init)], x87=x87, df=False)
        tests.append(Test(snip, "funcs", f"function {exe}:{va:08x}", f"call {exe}:{va:08x} ({len(cl)} functions)",
                          gen, {}, {}, opts, 24, reserve=72))
    return tests, skipped
