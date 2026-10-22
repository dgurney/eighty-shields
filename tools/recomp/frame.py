"""Reads of a function's own frame that no write may reach (docs/re/stack.md):
the static candidates for the stack audit's reads of dead stack.

A function's frame is the stack below its entry esp. esp and ebp are
followed as stack.py does, `__chkstk` included, but a call whose callee's
pops are not known (one through a pointer) is taken to pop the arguments
pushed for it, unless the caller pops them itself: the pushes since the last
call, but for those that save a callee-saved register the function has not
written yet. A function whose returns are not all at its entry esp, where
that is known, is not followed further, and is counted apart.

In the blocks reached at one known depth, every read of the frame through
`[esp+x]`, `[ebp-x]`, a pop or `leave` is checked against the bytes that every
path from the entry has written by a store or a push. A push of eax, ecx or
edx that a callee left there (the function has not written the register
since its last call) does not count: it holds what the callee left, as a
local that MSVC reserves with `push ecx` does after a call. A pop that reads
such a slot back is a register's transfer, not a read of the frame, as for
the audit (rc/audit.h). A byte stops being written when esp rises above it,
and after a call everything below esp is the callee's.

Code that takes the address of a local (`lea r, [esp+x]`) may write it
through the pointer, or have a callee write it, which this does not see: a
read at or above such an address is marked as escaping. So the list is a
superset to triage, not a verdict. Indexed accesses, string instructions
and reads through a pointer to a local are not checked.
"""

from __future__ import annotations

from collections import defaultdict
from dataclasses import dataclass

import iced_x86 as ix

from .cfg import Function, Program
from .stack import StackDepths

OK = ix.OpKind
R = ix.Register
F = ix.FlowControl
A = ix.OpAccess
_INFO = ix.InstructionInfoFactory()
_SCRATCH = {R.EAX, R.ECX, R.EDX}
_SAVED = {R.EBX: 1, R.ESI: 2, R.EDI: 4, R.EBP: 8}
_READS = {A.READ, A.COND_READ, A.READ_WRITE, A.READ_COND_WRITE}
_WRITES = {A.WRITE, A.READ_WRITE}


@dataclass(frozen=True)
class Candidate:
    function: int
    ip: int
    offset: int  # from the entry esp
    size: int
    escapes: bool  # the function takes an address at or below the slot


def _full(r: int) -> int:
    return ix.RegisterInfo(r).full_register32


class _Frame:
    """The bytes of a frame, by offset from the entry esp, as bits of an int
    from the lowest offset the function reaches."""

    def __init__(self, low: int):
        self.low = low

    def mask(self, offset: int, n: int) -> int:
        lo = max(offset - self.low, 0)
        hi = max(offset + n - self.low, 0)
        return ((1 << hi) - 1) & ~((1 << lo) - 1)

    def below(self, offset: int) -> int:
        return (1 << max(offset - self.low, 0)) - 1


def _slot(i: ix.Instruction, esp: int | None, ebp: int | None) -> int | None:
    """The frame offset of a memory operand based on esp or a frame
    pointer, without an index."""
    if i.memory_index != R.NONE or i.memory_segment not in (R.SS, R.DS, R.NONE):
        return None
    disp = i.memory_displacement & 0xFFFFFFFF
    disp = disp - (1 << 32) if disp >> 31 else disp
    if i.memory_base == R.ESP and esp is not None:
        return esp + disp
    if i.memory_base == R.EBP and ebp is not None:
        return ebp + disp
    return None


@dataclass(frozen=True)
class _State:
    """At a block's start: esp and ebp from the entry esp, the argument bytes
    pushed since the last call, and the callee-saved registers the function
    has written (a mask of _SAVED)."""
    esp: int | None
    ebp: int | None
    args: int = 0
    saved: int = 0


def _run(depths: StackDepths, insns, st: _State):
    """Steps through a block's instructions from `st`: yields each with esp
    and ebp before and after it, and returns the state at the end."""
    esp, ebp, args, saved = st.esp, st.ebp, st.args, st.saved
    chkstk = None  # eax, when it holds the constant __chkstk allocates
    for k, ins in enumerate(insns):
        i = ins.i
        mn = ins.mn
        nesp, nebp = esp, ebp
        if depths.is_chkstk_call(i):
            nesp = esp - chkstk if esp is not None and chkstk is not None else None
            args = 0
        elif i.flow_control in (F.CALL, F.INDIRECT_CALL) and depths.call_pops(i) is None:
            after = insns[k + 1] if k + 1 < len(insns) else None
            caller_pops = after is not None and after.mn == "add" and after.i.op0_kind == OK.REGISTER and \
                after.i.op0_register == R.ESP
            nesp = esp + (0 if caller_pops else args) if esp is not None else None
            args = 0
        else:
            nesp, nebp = depths.step(i, mn, esp, ebp)
            if i.flow_control in (F.CALL, F.INDIRECT_CALL):
                args = 0
            elif mn == "push" and esp is not None and nesp is not None:
                save = i.op0_kind == OK.REGISTER and _SAVED.get(_full(i.op0_register), 0) & ~saved
                if not save:
                    args += esp - nesp
        yield ins, esp, ebp, nesp, nebp
        if mn == "mov" and i.op0_kind == OK.REGISTER and i.op0_register == R.EAX and i.op1_kind == OK.IMMEDIATE32:
            chkstk = i.immediate(1)
        for u in _INFO.info(i).used_registers():
            if u.access in _WRITES:
                saved |= _SAVED.get(u.register, 0)
                if u.register == R.EAX and not (mn == "mov" and i.op1_kind == OK.IMMEDIATE32):
                    chkstk = None
        esp, ebp = nesp, nebp
    return _State(esp, ebp, args, saved)


def _states(depths: StackDepths, fn: Function) -> dict[int, _State] | None:
    """The state of each block reached at one known esp (and ebp, and
    argument count), or None where a return is not at the entry esp."""
    states: dict[int, set[_State]] = defaultdict(set)
    states[fn.entry].add(_State(0, None))
    work = [(fn.entry, _State(0, None))]
    seen = set()
    while work:
        va, st = work.pop()
        b = fn.blocks.get(va)
        if b is None or (va, st) in seen:
            continue
        seen.add((va, st))
        gen = _run(depths, b.insns, st)
        try:
            while True:
                next(gen)
        except StopIteration as e:
            end = e.value
        if end.esp is None:
            continue
        for s in b.succs:
            if len(states[s]) < 4 and end not in states[s]:
                states[s].add(end)
                work.append((s, end))
    out = {}
    for va, ss in states.items():
        if len({(s.esp, s.ebp, s.args) for s in ss}) != 1:
            continue
        first = next(iter(ss))
        if first.esp is None:
            continue
        saved = 0
        for s in ss:
            saved |= s.saved
        out[va] = _State(first.esp, first.ebp, first.args, saved)
    # Each return and tail jump of a block at a known depth must be at the
    # entry esp, or the depths are wrong.
    for va, st in out.items():
        b = fn.blocks[va]
        if b.kind not in ("ret", "tail", "tailcc"):
            continue
        last_esp = None
        for ins, esp, _, _, _ in _run(depths, b.insns, st):
            last_esp = esp
        if last_esp is not None and last_esp != 0:
            return None
    return out


def candidates(prog: Program, fn: Function, depths: StackDepths | None = None) -> list[Candidate] | None:
    """The function's candidates, or None if its depths cannot be followed."""
    depths = depths or StackDepths(prog)
    single = _states(depths, fn)
    if single is None:
        return None
    low = min((s.esp for s in single.values()), default=0) - 64
    # The lowest depth reached and the addresses taken.
    escaped: list[int] = []
    for va, st in single.items():
        for ins, esp, ebp, nesp, _ in _run(depths, fn.blocks[va].insns, st):
            i = ins.i
            if ins.mn == "lea" and i.op0_kind == OK.REGISTER:
                s = _slot(i, esp, ebp)
                if s is not None:
                    escaped.append(s)
            elif ins.mn == "mov" and i.op0_kind == OK.REGISTER and i.op1_kind == OK.REGISTER and \
                    i.op1_register == R.ESP and esp is not None:
                escaped.append(esp)
            if nesp is not None:
                low = min(low, nesp - 64)
    frame = _Frame(low)
    lowest_escape = min(escaped) if escaped else None

    # Forward, the bytes every path has written, those every path has written
    # or filled with a callee's register, and the scratch registers the
    # function has written since its last call (all of them at its entry:
    # the caller's values).
    out: dict[tuple[int, int], Candidate] = {}
    preds = defaultdict(set)
    for va, b in fn.blocks.items():
        for s in b.succs:
            preds[s].add(va)
    entry = (0, 0, frozenset(_SCRATCH))
    block_out: dict[int, tuple] = {}
    changed = True
    while changed:
        changed = False
        for va in sorted(fn.blocks):
            if va == fn.entry or va in fn.resumes:
                state = entry
            else:
                known = [block_out[p] for p in preds[va] if p in block_out]
                if not known:
                    continue
                written, filled, regs = known[0]
                for w, f, r in known[1:]:
                    written &= w
                    filled &= f
                    regs &= r
                state = (written, filled, regs)
            res = _block(fn, va, state, single.get(va), frame, depths, lowest_escape, out)
            if block_out.get(va) != res:
                block_out[va] = res
                changed = True
    return sorted(out.values(), key=lambda c: c.ip)


def _block(fn, va, state, st: _State | None, frame: _Frame, depths: StackDepths, lowest_escape, out) -> tuple:
    written, filled, regs = state
    regs = set(regs)
    if st is None:
        st = _State(None, None)
    for ins, esp, ebp, nesp, _ in _run(depths, fn.blocks[va].insns, st):
        i = ins.i
        mn = ins.mn
        info = _INFO.info(i)
        if esp is not None:
            reads = []
            transfer = mn == "pop" and i.op0_kind == OK.REGISTER
            if mn in ("pop", "popad"):
                reads.append((esp, 32 if mn == "popad" else ix.MemorySizeExt.size(i.memory_size) or 4))
            elif mn == "leave" and ebp is not None:
                reads.append((ebp, 4))
            # The explicit memory operand of an instruction, not a call's
            # return address or a pop's destination.
            explicit = mn not in ("lea", "pop") and i.flow_control not in (F.CALL, F.INDIRECT_CALL) and \
                any(i.op_kind(op) == OK.MEMORY for op in range(i.op_count))
            if explicit and any(m.access in _READS for m in info.used_memory()):
                s = _slot(i, esp, ebp)
                if s is not None:
                    reads.append((s, ix.MemorySizeExt.size(i.memory_size)))
            for s, n in reads:
                if s >= 0:
                    continue
                need = frame.mask(s, min(n, -s))
                missing = need & ~(filled if transfer else written)
                if missing and (ins.ip, s) not in out:
                    out[(ins.ip, s)] = Candidate(fn.entry, ins.ip, s, n,
                                                 lowest_escape is not None and lowest_escape <= s)
            if nesp is not None:
                if mn == "push":
                    m = frame.mask(nesp, esp - nesp)
                    if i.op0_kind == OK.REGISTER and _full(i.op0_register) in _SCRATCH and \
                            _full(i.op0_register) not in regs:
                        written &= ~m
                    else:
                        written |= m
                    filled |= m
                elif mn in ("pushad", "pushfd", "pushf", "enter"):
                    written |= frame.mask(nesp, esp - nesp)
                    filled |= frame.mask(nesp, esp - nesp)
                elif (explicit or (mn == "pop" and i.op0_kind == OK.MEMORY)) and \
                        any(m.access in _WRITES for m in info.used_memory()):
                    s = _slot(i, nesp if mn == "pop" else esp, ebp)
                    if s is not None:
                        m = frame.mask(s, ix.MemorySizeExt.size(i.memory_size))
                        written |= m
                        filled |= m
        if i.flow_control in (F.CALL, F.INDIRECT_CALL):
            regs.clear()
        else:
            for u in info.used_registers():
                if u.access in _WRITES and u.register in _SCRATCH:
                    regs.add(u.register)
        if nesp is not None:
            # What is below esp is dead (a callee's, after a call).
            dead = frame.below(nesp)
            written &= ~dead
            filled &= ~dead
    return written, filled, frozenset(regs)


def arguments_end(prog: Program, fn: Function, depths: StackDepths | None = None) -> int | None:
    """Where the stack arguments that the function addresses end, from its
    entry esp (4 for none): through esp in the blocks whose depths the walk
    follows, and through ebp in a function that starts `push ebp; mov ebp,
    esp`, which keeps ebp 4 below its entry esp. None if neither applies."""
    depths = depths or StackDepths(prog)
    single = _states(depths, fn)
    entry = fn.blocks[fn.entry].insns
    ebp_frame = len(entry) > 1 and entry[0].mn == "push" and entry[0].i.op0_kind == OK.REGISTER and \
        entry[0].i.op0_register == R.EBP and entry[1].mn == "mov" and entry[1].i.op0_kind == OK.REGISTER and \
        entry[1].i.op0_register == R.EBP and entry[1].i.op1_kind == OK.REGISTER and entry[1].i.op1_register == R.ESP
    if single is None and not ebp_frame:
        return None
    end = 4

    def note(i: ix.Instruction, s: int | None):
        nonlocal end
        if s is not None and s >= 4:
            end = max(end, s + (ix.MemorySizeExt.size(i.memory_size) or 4))

    for va, st in (single or {}).items():
        for ins, esp, ebp, _, _ in _run(depths, fn.blocks[va].insns, st):
            if any(ins.i.op_kind(k) == OK.MEMORY for k in range(ins.i.op_count)):
                note(ins.i, _slot(ins.i, esp, ebp))
    if ebp_frame:
        for b in fn.blocks.values():
            for ins in b.insns:
                if any(ins.i.op_kind(k) == OK.MEMORY for k in range(ins.i.op_count)):
                    note(ins.i, _slot(ins.i, None, -4))
    return end


class Exposure:
    """The callee-saved registers (bits of _SAVED) whose values at a
    function's entry it may save where later code reads them, as the call
    log's stubs of it note them (tests/gen_overrides.py): in the bytes of its
    frame that `kept` lists (offsets from its entry esp: the bytes the stack
    audit found read, of hand-written and recompiled functions alike, which
    the tester compares), anywhere in the frame of one that `kept` lacks, or
    in its callees', where it calls them with the value still there. Calls
    through pointers are not followed: their code is not known (the
    allocator's new handler, which runs only when memory runs out, a
    virtual method; tests/README.md has why that is harmless). Nor are
    calls of `ends`, which end the process, after which nothing reads a
    frame. A save at a depth the walk cannot follow counts wherever it may
    be."""

    ALL = sum(_SAVED.values())
    # The registers by name, in _SAVED's order.
    NAMES = ("ebx", "esi", "edi", "ebp")

    def __init__(self, prog: Program, kept: dict[int, set[int]], ends: set[int]):
        self.prog = prog
        self.kept = kept
        self.ends = ends
        self.depths = StackDepths(prog)
        # Per function: what it saves itself, and its direct calls and tail
        # jumps as (target, the registers that still hold their entry values
        # there).
        self._own: dict[int, tuple[int, list[tuple[int, int]]]] = {}
        self._of: dict[int, int] = {}

    def _scan(self, va: int) -> tuple[int, list[tuple[int, int]]]:
        if va in self._own:
            return self._own[va]
        fn = self.prog.functions[va]
        kept = self.kept.get(va)
        single = _states(self.depths, fn)
        own, calls = 0, []
        # The registers that may still hold their values at the entry, at
        # each block's start (any path).
        pristine = {fn.entry: self.ALL}
        work = [fn.entry]
        while work:
            b_va = work.pop()
            b = fn.blocks.get(b_va)
            if b is None:
                continue
            p = pristine[b_va]
            st = single.get(b_va) if single is not None else None
            steps = _run(self.depths, b.insns, st) if st is not None else ((ins, None, None, None, None)
                                                                             for ins in b.insns)
            for ins, esp, ebp, nesp, _ in steps:
                i = ins.i
                saved = None
                # A save at an unknown slot (at None) may be anywhere.
                if ins.mn == "push" and i.op0_kind == OK.REGISTER and i.op0_register in _SAVED:
                    saved, at = i.op0_register, nesp
                elif ins.mn == "mov" and i.op0_kind == OK.MEMORY and i.op1_kind == OK.REGISTER and \
                        i.op1_register in _SAVED and i.memory_base in (R.ESP, R.EBP):
                    saved, at = i.op1_register, _slot(i, esp, ebp)
                if saved is not None and p & _SAVED[saved] and \
                        (kept is None or kept and (at is None or any(o in kept for o in range(at, at + 4)))):
                    own |= _SAVED[saved]
                if i.flow_control == F.CALL and i.op0_kind == OK.NEAR_BRANCH32 and \
                        i.near_branch_target not in self.ends:
                    calls.append((i.near_branch_target, p))
                for u in _INFO.info(i).used_registers():
                    if u.access in _WRITES and _full(u.register) in _SAVED:
                        p &= ~_SAVED[_full(u.register)]
            if b.kind in ("tail", "tailcc") and b.target is not None:
                calls.append((b.target, p))
            for s_va in b.succs:
                if s_va not in pristine or pristine[s_va] | p != pristine[s_va]:
                    pristine[s_va] = pristine.get(s_va, 0) | p
                    work.append(s_va)
        self._own[va] = (own, calls)
        return self._own[va]

    @staticmethod
    def names(registers: int) -> tuple[str, ...]:
        """The registers of a mask of _SAVED's bits, in its order."""
        return tuple(name for name, bit in zip(Exposure.NAMES, _SAVED.values()) if registers & bit)

    def reaches(self, va: int) -> bool:
        """Whether later code reads a frame of `va` or of a function it
        calls (as `of` follows them): one whose bytes `kept` lists, or one
        it lacks. Where it does, where `va` is called matters."""
        seen, work = set(), [va]
        while work:
            f = work.pop()
            if f in seen or f not in self.prog.functions:
                continue
            seen.add(f)
            if self.kept.get(f) != set():
                return True
            work += [t for t, _ in self._scan(f)[1]]
        return False

    def of(self, va: int) -> int:
        """The registers of `va`, computed with those of everything it calls,
        to a fixed point over recursion."""
        reached, work = [], [va]
        while work:
            f = work.pop()
            if f in self._of or f in reached or f not in self.prog.functions:
                continue
            reached.append(f)
            work += [t for t, _ in self._scan(f)[1]]
        for f in reached:
            self._of[f] = self._scan(f)[0]
        changed = True
        while changed:
            changed = False
            for f in reached:
                own, calls = self._scan(f)
                e = own
                for t, p in calls:
                    e |= p & self._of.get(t, 0)
                if e != self._of[f]:
                    self._of[f], changed = e, True
        return self._of[va]


def all_candidates(prog: Program) -> tuple[list[Candidate], list[int]]:
    """Every function's candidates, and the functions whose depths cannot be
    followed."""
    depths = StackDepths(prog)
    out, unfollowed = [], []
    for va in sorted(prog.functions):
        c = candidates(prog, prog.functions[va], depths)
        if c is None:
            unfollowed.append(va)
        else:
            out += c
    return out, unfollowed
