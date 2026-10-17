"""Stack depth at each return, relative to the function's entry.

A guest `ret` pops whatever return address is at esp. When that is not the
slot the caller's call pushed, the CPU returns somewhere else than the lifted
code's C++ return would: jgl's CRT `exp` helper pops its own return address
for huge arguments and so returns to its caller's caller. emit.analyze_returns
uses the depths found here to send such returns to the right running call
(rc::return_far).

The depth is followed through pushes, pops, constant esp adjustments, frame
pointer setup and teardown, and calls whose callee pops a known number of
argument bytes. Anything else makes it unknown, and returns at an unknown
depth are taken to be ordinary. Every path is followed, so a ret reached at
more than one depth has all of them.
"""

from __future__ import annotations

import re
from collections import defaultdict

import iced_x86 as ix

from .cfg import Function, Program

OK = ix.OpKind
R = ix.Register
F = ix.FlowControl
_INFO = ix.InstructionInfoFactory()
_WRITE = {ix.OpAccess.WRITE, ix.OpAccess.READ_WRITE, ix.OpAccess.COND_WRITE, ix.OpAccess.READ_COND_WRITE}
# __chkstk starts with `push ecx; cmp eax, 1000h`.
_CHKSTK = bytes.fromhex("513d00100000")
_MAX_STATES = 8


def _full(r: int) -> int:
    return ix.RegisterInfo(r).full_register32


def _stack_bytes(i: ix.Instruction) -> int:
    """Bytes a push or pop moves esp by (segment registers take 4)."""
    kind = i.op0_kind
    if kind == OK.REGISTER:
        r = i.op0_register
        return 4 if ix.RegisterExt.is_segment_register(r) else ix.RegisterInfo(r).size
    if kind == OK.MEMORY:
        return ix.MemorySizeExt.size(i.memory_size)
    return 2 if kind in (OK.IMMEDIATE16, OK.IMMEDIATE8TO16) else 4


def _signed(v: int) -> int:
    v &= 0xFFFFFFFF
    return v - (1 << 32) if v >> 31 else v


class StackDepths:
    def __init__(self, prog: Program):
        self.prog = prog
        self._pops: dict[int, int | None] = {}

    def import_pops(self, imp) -> int | None:
        """Argument bytes an import pops: known from a stdcall-decorated name."""
        m = re.search(r"@(\d+)$", imp.name)
        return int(m.group(1)) if m else None

    def callee_pops(self, va: int) -> int | None:
        """Argument bytes a function's returns pop, if they all agree."""
        if va in self._pops:
            return self._pops[va]
        self._pops[va] = None  # recursion
        fn = self.prog.functions.get(va)
        if fn is None:
            return None
        ns = set()
        for b in fn.blocks.values():
            if b.kind == "ret":
                ns.add(b.last.i.immediate(0) if b.last.i.op_count else 0)
            elif b.kind in ("tail", "tailcc"):
                ns.add(self.callee_pops(b.target))
        self._pops[va] = ns.pop() if len(ns) == 1 else None
        return self._pops[va]

    def call_pops(self, i: ix.Instruction) -> int | None:
        if i.op0_kind == OK.NEAR_BRANCH32:
            return self.callee_pops(i.near_branch_target)
        if i.op0_kind == OK.MEMORY and i.memory_base == R.NONE and i.memory_index == R.NONE:
            imp = self.prog.iat.get(i.memory_displacement)
            if imp is not None:
                return self.import_pops(imp)
        return None

    def is_chkstk_call(self, i: ix.Instruction) -> bool:
        return i.flow_control == F.CALL and i.op0_kind == OK.NEAR_BRANCH32 \
            and self.prog.img.read(i.near_branch_target, len(_CHKSTK)) == _CHKSTK

    def step(self, i: ix.Instruction, mn: str, esp: int | None, ebp: int | None):
        """esp and ebp relative to the entry esp after `i` (None: unknown)."""
        if esp is None:
            return None, ebp
        if mn == "push":
            return esp - _stack_bytes(i), ebp
        if mn == "pop":
            if i.op0_kind == OK.REGISTER and _full(i.op0_register) == R.ESP:
                return None, ebp
            nebp = None if i.op0_kind == OK.REGISTER and _full(i.op0_register) == R.EBP else ebp
            return esp + _stack_bytes(i), nebp
        if mn in ("pushfd", "pushf"):
            return esp - (4 if mn == "pushfd" else 2), ebp
        if mn in ("popfd", "popf"):
            return esp + (4 if mn == "popfd" else 2), ebp
        if mn == "pushad":
            return esp - 32, ebp
        if mn == "popad":
            return esp + 32, None
        if mn == "leave":
            return (ebp + 4 if ebp is not None else None), None
        if mn == "enter":
            return esp - 4 - (i.immediate(0) & 0xFFFF), esp - 4
        if i.flow_control in (F.CALL, F.INDIRECT_CALL):
            n = self.call_pops(i)
            return (esp + n if n is not None else None), ebp
        writes = {_full(r.register) for r in _INFO.info(i).used_registers() if r.access in _WRITE}
        nesp, nebp = esp, ebp
        if R.EBP in writes:
            nebp = esp if mn == "mov" and i.op1_kind == OK.REGISTER and i.op1_register == R.ESP else None
        if R.ESP in writes:
            nesp = None
            if mn in ("add", "sub") and i.op0_kind == OK.REGISTER and i.op1_kind in (OK.IMMEDIATE8TO32,
                                                                                      OK.IMMEDIATE32):
                v = _signed(i.immediate(1))
                nesp = esp + v if mn == "add" else esp - v
            elif mn == "mov" and i.op1_kind == OK.REGISTER and i.op1_register == R.EBP:
                nesp = ebp
            elif mn == "lea" and i.memory_base == R.EBP and i.memory_index == R.NONE and ebp is not None:
                nesp = ebp + _signed(i.memory_displacement)
        return nesp, nebp

    def walk(self, fn: Function) -> tuple[dict[int, set[int | None]], set[tuple[int, int, int]]]:
        """({ret address: depths}, {(tail jump address, target, depth)}) over
        every path through the function. A depth is None where it is unknown
        on some path. A block reached with more than _MAX_STATES depths (a
        loop that moves esp) is taken to be at an unknown depth."""
        rets, tails, _ = self._walk(fn)
        return rets, tails

    def block_depths(self, fn: Function, va: int) -> set[int | None]:
        """The depths the function's paths reach block `va` at (as in walk)."""
        return {esp for esp, _ in self._walk(fn)[2].get(va, ())}

    def _walk(self, fn: Function):
        rets: dict[int, set[int | None]] = defaultdict(set)
        tails: set[tuple[int, int, int]] = set()
        states: dict[int, set[tuple[int | None, int | None]]] = defaultdict(set)
        states[fn.entry].add((0, None))
        work = [(fn.entry, 0, None)]
        while work:
            va, esp, ebp = work.pop()
            b = fn.blocks.get(va)
            if b is None:  # a switch target that does not decode
                continue
            chkstk_size = None  # eax, when it holds the constant __chkstk allocates
            for ins in b.insns:
                if ins is b.last and b.kind in ("ret", "tail", "tailcc"):
                    break
                i = ins.i
                if self.is_chkstk_call(i):
                    esp = esp - chkstk_size if esp is not None and chkstk_size is not None else None
                    chkstk_size = None
                    continue
                esp, ebp = self.step(i, ins.mn, esp, ebp)
                if ins.mn == "mov" and i.op0_kind == OK.REGISTER and i.op0_register == R.EAX \
                        and i.op1_kind == OK.IMMEDIATE32:
                    chkstk_size = i.immediate(1)
                elif any(_full(r.register) == R.EAX and r.access in _WRITE for r in _INFO.info(i).used_registers()):
                    chkstk_size = None
            if b.kind == "ret":
                rets[b.last.ip].add(esp)
            elif b.kind in ("tail", "tailcc") and esp is not None:
                tails.add((b.last.ip, b.target, esp))
            # Once esp is unknown, so is everything derived from ebp.
            st = (esp, ebp) if esp is not None else (None, None)
            for s in b.succs:
                seen = states[s]
                nst = st if st in seen or len(seen) < _MAX_STATES else (None, None)
                if nst not in seen:
                    seen.add(nst)
                    work.append((s, *nst))
        return dict(rets), tails, states
