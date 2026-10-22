"""Which scratch registers callers read after each call (docs/ARCHITECTURE.md,
"Callers' reads of scratch registers").

MSVC treats eax, ecx and edx as clobbered by a call, so a caller that reads
one of them after a call, before writing it, reads what the callee left
there: a result (eax, edx:eax), or whatever the callee's code paths happen
to leave, which a hand-written function must then leave too. This finds
those reads in the original code, for every call site and every function.

The registers are tracked in parts, as lift.py writes them: the low byte,
the high byte and the upper half of each of eax, ecx and edx, so that a
read of cl after a call does not count as one of ch. The analysis is a
liveness of those parts, backwards over each function's CFG and across
calls:

- An instruction reads and writes the parts iced-x86 says it does, but for
  the idioms whose result does not depend on the register (`xor r, r`,
  `sub r, r`, `sbb r, r`, `and r, 0`, `or r, -1`) and the rep string
  instructions, which always leave ecx (0, or the count that is left).
- A `push` of the register is a read of its own kind: it puts the value on
  the stack, where it matters only if something reads the slot before
  writing it (MSVC reserves a local with `push ecx`, docs/re/stack.md).
- A direct call's effect is its callee's summary: what the callee reads on
  entry, and what it may leave as it found it (a part it does not write on
  some path from its entry to a return), through which a later read
  reaches back to the code before the call. An import is taken to read
  nothing and to leave nothing (Win32 functions are stdcall).
- A return passes on what the function's callers read after their calls of
  it, and a tail jump what the jumping function's callers read.
- An indirect call (a vtable, a function pointer) can reach any function
  whose address the code takes. What its callers read after it counts as
  unknown for every one of those functions, and what such a target may
  read or leave is unknown at the call: these reads are "maybe" rather
  than known, and are kept apart.

Each part has four flags: read as a value (known, or maybe) and read by a
push (known, or maybe). A level vector holds them in four planes of 9 bits,
the known ones within their "maybe" ones, and every transfer is a clamp,
x -> (x & hi) | lo, bit by bit. Clamps compose and join into clamps, so a
function's summary, a block's effect and the dependence of a call site on
what its caller's callers read are each a pair (lo, hi), and the
interprocedural fixed points stay cheap.
"""

from __future__ import annotations

import heapq
import json
from collections import defaultdict
from dataclasses import dataclass, field

import iced_x86 as ix

from .cfg import Function, Program

OK = ix.OpKind
R = ix.Register
F = ix.FlowControl
A = ix.OpAccess
_INFO = ix.InstructionInfoFactory()

REGS = ("eax", "ecx", "edx")
# The parts of each register, three bits apiece: bit 0 the low byte, bit 1
# the high byte, bit 2 the upper half.
_PARTS = {
    R.EAX: (0, 7), R.AX: (0, 3), R.AL: (0, 1), R.AH: (0, 2),
    R.ECX: (1, 7), R.CX: (1, 3), R.CL: (1, 1), R.CH: (1, 2),
    R.EDX: (2, 7), R.DX: (2, 3), R.DL: (2, 1), R.DH: (2, 2),
}
MASK = {r: parts << (3 * k) for r, (k, parts) in _PARTS.items()}
ECX_EDX = MASK[R.ECX] | MASK[R.EDX]
ALL = 0x1FF
# The planes of a level vector: read as a value, known and any; read by a
# push, known and any.
VALUE_KNOWN, VALUE, PUSH_KNOWN, PUSH = 0, 9, 18, 27
FULL = (1 << 36) - 1
MAYBE = ALL << VALUE | ALL << PUSH  # the "any" planes
_READ = {A.READ, A.COND_READ, A.READ_WRITE, A.READ_COND_WRITE}
_IMMEDIATES = (OK.IMMEDIATE8, OK.IMMEDIATE16, OK.IMMEDIATE32, OK.IMMEDIATE8TO16, OK.IMMEDIATE8TO32)
_KILL = {A.WRITE, A.READ_WRITE}
# A clamp is a pair (lo, hi): what it reads whatever comes after, and what of
# what comes after passes through it.
IDENTITY = (0, FULL)
DEAD = (0, 0)


def value(parts: int) -> int:
    """The level vector of `parts` known to be read as a value."""
    return parts << VALUE_KNOWN | parts << VALUE


def pushed(parts: int) -> int:
    """The level vector of `parts` known to be pushed."""
    return parts << PUSH_KNOWN | parts << PUSH


def planes(parts: int) -> int:
    """The bits of `parts` in every plane of a level vector."""
    return parts << VALUE_KNOWN | parts << VALUE | parts << PUSH_KNOWN | parts << PUSH


def live(v: int) -> int:
    """The parts that a level vector reads in any way."""
    return (v >> VALUE | v >> PUSH) & ALL


def known_parts(v: int) -> int:
    """The parts that a level vector is known to read, as values or pushes."""
    return (v >> VALUE_KNOWN | v >> PUSH_KNOWN) & ALL


def after(f: tuple[int, int], g: tuple[int, int]) -> tuple[int, int]:
    """The clamp f applied to the result of g."""
    return (g[0] & f[1]) | f[0], g[1] & f[1]


def part_bits(parts: int) -> int:
    """The bits of a register that its parts cover (low byte, high byte and
    upper half, as one register's three bits of MASK)."""
    return (0xFF if parts & 1 else 0) | (0xFF00 if parts & 2 else 0) | (0xFFFF0000 if parts & 4 else 0)


def names(parts: int) -> list[str]:
    """The parts as register names: ecx for all of it, cx, cl, ch, and
    ecx[16:31] for the upper half alone."""
    out = []
    for k, r in enumerate(REGS):
        p = parts >> (3 * k) & 7
        if p == 7:
            out.append(r)
            continue
        if p & 3 == 3:
            out.append(r[1:])
        else:
            if p & 1:
                out.append(r[1] + "l")
            if p & 2:
                out.append(r[1] + "h")
        if p & 4:
            out.append(f"{r}[16:31]")
    return out


def parse(text) -> int:
    """The parts that names() gives the names of."""
    out = 0
    for n in text:
        for k, r in enumerate(REGS):
            p = {r: 7, r[1:]: 3, r[1] + "l": 1, r[1] + "h": 2, f"{r}[16:31]": 4}.get(n)
            if p is not None:
                out |= p << (3 * k)
                break
        else:
            raise ValueError(f"{n} is not a part of eax, ecx or edx")
    return out


def instruction_masks(ins) -> tuple[int, int, int]:
    """(parts read as values, parts pushed, parts written whatever their
    value was) of an ordinary instruction."""
    i = ins.i
    rd = wr = 0
    for u in _INFO.info(i).used_registers():
        m = MASK.get(u.register)
        if not m:
            continue
        if u.access in _READ:
            rd |= m
        if u.access in _KILL:
            wr |= m
    mn = ins.mn
    if _same(i, mn):
        return 0, 0, 0
    if mn in ("pushad", "pusha") or (mn == "push" and i.op0_kind == OK.REGISTER):
        return 0, rd, wr
    reg0 = i.op_count == 2 and i.op0_kind == OK.REGISTER and MASK.get(i.op0_register)
    if reg0:
        # The value does not depend on the register (iced already counts
        # `xor r, r` and `sub r, r` as writes alone), or on the parts of it
        # that an immediate masks off or sets: `and ecx, 0FFFFh` does not
        # read the upper half. The flags come from the result, so they do
        # not depend on them either.
        if mn == "sbb" and i.op1_kind == OK.REGISTER and i.op1_register == i.op0_register:
            rd &= ~reg0
        elif mn in ("and", "test", "or") and i.op1_kind in _IMMEDIATES:
            rd &= ~_unread(mn, i.op0_register, i.immediate(1))
    if (i.has_rep_prefix or i.has_repne_prefix) and i.is_string_instruction:
        wr |= MASK[R.ECX]  # 0, or the count left by repe/repne
    return rd, 0, wr


# The instructions that change a register bit by bit, so that what each part
# holds afterwards comes from what it held.
BITWISE = ("and", "or", "xor", "not")


def kept(ins, rd: int, wr: int) -> int:
    """The parts an instruction changes bit by bit (BITWISE), whose values
    stay those of what they were."""
    return rd & wr if ins.mn in BITWISE else 0


def _same(i: ix.Instruction, mn: str) -> bool:
    """A padding instruction that leaves its register as it is: `mov r, r`,
    `xchg r, r` or `lea r, [r]` (of 32-bit registers)."""
    if i.op_count != 2 or i.op0_kind != OK.REGISTER or ix.RegisterInfo(i.op0_register).size != 4:
        return False
    r = i.op0_register
    if mn in ("mov", "xchg"):
        return i.op1_kind == OK.REGISTER and i.op1_register == r
    return mn == "lea" and i.memory_base == r and i.memory_index == R.NONE and i.memory_displacement == 0


def _unread(mn: str, reg: int, imm: int) -> int:
    """The parts of `reg` whose value `and`, `test` or `or` with `imm` does
    not depend on: those it masks to zeros (and, test) or ones (or)."""
    k, parts = _PARTS[reg]
    # The register's bits as bits of the full register.
    shift = 8 if reg in (R.AH, R.CH, R.DH) else 0
    bits = 8 * ix.RegisterInfo(reg).size
    v = (imm & ((1 << bits) - 1)) << shift
    out = 0
    for part, lo, n in ((1, 0, 8), (2, 8, 8), (4, 16, 16)):
        if not parts & part:
            continue
        bits_of_part = v >> lo & ((1 << n) - 1)
        if (mn != "or" and bits_of_part == 0) or (mn == "or" and bits_of_part == (1 << n) - 1):
            out |= part
    return out << (3 * k)


def _gen_kill(rd: int, rp: int, wr: int) -> tuple[int, int]:
    return value(rd) | pushed(rp), FULL & ~planes(wr)


# The instructions that move a register's upper parts into its low ones,
# whose reads of them are no merges.
DOWNWARD = ("shr", "sar", "ror", "rol", "rcr", "rcl", "shrd", "bswap")


def mergeable(ins, read: int) -> int:
    """The parts of `read`, what the instruction reads as values or pushes,
    that can merge (_merged)."""
    return 0 if ins.mn in DOWNWARD else read


def _merged(read: int, replaced: int, merges: int) -> int:
    """The parts of `read` that merge a value the call left with one the
    code put in the part below it since: an upper part that the instruction
    reads together with a lower part the code replaced (`mov cx, [m]` before
    `add eax, ecx`), its `merges` (mergeable). rc::audit's merged() is the
    same."""
    out = 0
    for k in range(3):
        for part in (2, 4):
            bit = part << (3 * k)
            below = (part - 1) << (3 * k)
            if read & merges & bit and merges & replaced & below:
                out |= bit
    return out


def _reader_kind(ins, parts: int) -> str:
    """How an instruction reads the parts: `store` writes the register to
    memory, otherwise `use` (pushes are told apart by instruction_masks)."""
    i = ins.i
    if i.op_count == 2 and i.op0_kind == OK.MEMORY and i.op1_kind == OK.REGISTER and \
            MASK.get(i.op1_register, 0) & parts:
        return "store"
    return "use"


@dataclass
class Site:
    """A call in a function: `kind` is direct, import or indirect; `after`
    is the clamp from what the caller's callers read after it returns to
    what is read after the call."""
    caller: int
    ip: int
    kind: str
    target: int | str | None  # the callee, the import's name, or None
    after: tuple[int, int] = DEAD

    def reads(self, ret: int) -> int:
        return (ret & self.after[1]) | self.after[0]


@dataclass
class Result:
    """What the callers of each function read after it returns (`ret`, a
    level vector), the call sites, and what is read after indirect calls."""
    ret: dict[int, int]
    sites: list[Site]
    tails: dict[int, set[int]]  # function -> the functions that tail-jump to it
    indirect: set[int]  # functions reachable through a pointer
    indirect_reads: int  # level vector of what is read after indirect calls, as maybe
    analysis: _Analysis
    # (caller, call site) -> {(reading instruction, how, target): parts}
    readers: dict[tuple[int, int], dict[tuple, int]] = field(default_factory=dict)
    by_target: dict[int, list[Site]] = field(default_factory=dict)  # the direct call sites of each function

    def trace(self, fva: int, parts: int, noreturn: set[int] = frozenset(),
              known: bool = False) -> dict[tuple[int, int, str], int]:
        """The instructions that read, in the end, the parts that function
        `fva` leaves its callers: from its call sites and those of the
        functions that tail-jump to it, through returns to their callers'
        call sites and through calls and tail jumps to their targets' entries,
        as (function, instruction, how) -> parts, how being use, store,
        push or merge, or `indirect` where a call or jump through a pointer
        may read them. The functions of `noreturn` never return, so what
        follows their calls is not reached through them. With `known`, only
        through the returns whose callers are known to read the parts, and
        not to the reads after indirect calls, which may reach any function."""
        a = self.analysis
        prog = a.prog
        out: dict[tuple[int, int, str], int] = defaultdict(int)
        work = [("ret", fva, parts)]
        seen = set()
        while work:
            item = work.pop()
            if item in seen:
                continue
            seen.add(item)
            what, va, pend = item
            if what == "ret":
                if va in noreturn:
                    continue
                if not known and va in self.indirect and live(self.indirect_reads) & pend:
                    out[(va, va, "indirect")] |= live(self.indirect_reads) & pend
                for s in self.by_target.get(va, ()):
                    p = (known_parts(s.reads(self.ret[s.caller])) if known else
                         live(s.reads(self.ret[s.caller]))) & pend
                    if p:
                        work.append(("site", (s.caller, s.ip), p))
                for h in self.tails.get(va, ()):
                    work.append(("ret", h, pend))
                continue
            if what == "site":
                caller, ip = va
                found = a.readers(prog.functions[caller], ip, pend)
            else:
                caller = va
                found = a.readers(prog.functions[va], None, pend)
            for (ip, how, target), p in found.items():
                if how in ("use", "store", "push", "merge"):
                    out[(caller, ip, how)] |= p
                elif how == "call":
                    if target is None:
                        out[(caller, ip, "indirect")] |= p
                    else:
                        work.append(("entry", target, p))
                elif how == "tail":
                    if target is None:
                        out[(caller, ip, "indirect")] |= p
                        through = p & live(a.unknown[1])
                    else:
                        work.append(("entry", target, p))
                        through = p & live(a.summary[target][1])
                    if what == "site" and through:
                        work.append(("ret", caller, through))
                elif how == "ret" and what == "site":
                    work.append(("ret", caller, p))
        return dict(out)


class _Analysis:
    def __init__(self, prog: Program):
        self.prog = prog
        self.masks: dict[int, tuple[int, int, int]] = {}
        self.summary: dict[int, tuple[int, int]] = {va: DEAD for va in prog.functions}
        # Per function, per block: its elements in order, each a clamp of a
        # run of ordinary instructions, or a call (its instruction and the
        # clamp of its operands' reads).
        self.elems: dict[int, dict[int, list]] = {}
        # What an indirect call can do: read what any function whose address
        # is taken reads on entry, and leave what it leaves, but as maybe.
        self.unknown = DEAD
        self.indirect = self._indirect_targets()
        self.call_blocks: dict[int, dict[int, int]] = {}

    def _indirect_targets(self) -> set[int]:
        prog = self.prog
        roots = prog.code_pointers | set(prog.img.exports.values()) | {prog.img.entry}
        for fn in prog.functions.values():
            for b in fn.blocks.values():
                if b.kind == "jmpi" and b.switch:
                    roots |= {t for t in b.switch if t not in fn.blocks}
        return roots & prog.functions.keys()

    def ins_masks(self, ins) -> tuple[int, int, int]:
        m = self.masks.get(ins.ip)
        if m is None:
            m = self.masks[ins.ip] = instruction_masks(ins)
        return m

    def _import(self, i):
        if i.op0_kind == OK.MEMORY and i.memory_base == R.NONE and i.memory_index == R.NONE:
            return self.prog.iat.get(i.memory_displacement & 0xFFFFFFFF)
        return None

    def _elements(self, fn: Function) -> dict[int, list]:
        out = {}
        for va, b in fn.blocks.items():
            elems: list = []
            c = None
            for ins in b.insns:
                if ins.i.flow_control in (F.CALL, F.INDIRECT_CALL):
                    if c is not None:
                        elems.append(c)
                        c = None
                    rd, rp, _ = self.ins_masks(ins)
                    elems.append((ins, _gen_kill(rd, rp, 0)))
                else:
                    g = _gen_kill(*self.ins_masks(ins))
                    c = g if c is None else after(c, g)
            if c is not None:
                elems.append(c)
            out[va] = elems
        return out

    def tail_targets(self, fn: Function, b) -> list[int]:
        """The functions block b tail-jumps to: its target, or the switch
        targets that are entries of other functions."""
        if b.kind in ("tail", "tailcc"):
            return [b.target]
        if b.kind == "jmpi" and b.switch:
            return [t for t in dict.fromkeys(b.switch) if t not in fn.blocks and t in self.summary]
        return []

    def call_effect(self, ins) -> tuple[int, int]:
        """The clamp of what a call does: from the levels after it to those
        before it, without its operands."""
        i = ins.i
        if i.op0_kind == OK.NEAR_BRANCH32:
            return self.summary.get(i.near_branch_target, DEAD)  # a call outside the code traps
        if self._import(i) is not None:
            return DEAD
        return self.unknown

    def terminator(self, fn: Function, b, ins: dict[int, tuple[int, int]]) -> tuple[int, int]:
        """The levels at the end of block b, as a clamp of what the
        function's callers read after it returns."""
        k = b.kind
        if k == "ret":
            return IDENTITY
        lo = hi = 0
        for t in self.tail_targets(fn, b):
            s = self.summary.get(t, DEAD)
            lo |= s[0]
            hi |= s[1]
        if k == "jmpi" and not b.switch and self._import(b.last.i) is None:
            lo, hi = self.unknown
        for s in b.succs:
            c = ins.get(s)
            if c is not None:
                lo |= c[0]
                hi |= c[1]
        return lo, hi

    def _block_clamps(self, fn: Function) -> dict[int, tuple[int, int]]:
        elems = self.elems.get(fn.entry)
        if elems is None:
            elems = self.elems[fn.entry] = self._elements(fn)
        out = {}
        for va, es in elems.items():
            c = IDENTITY
            for e in reversed(es):
                if isinstance(e[0], int):
                    c = after(e, c)
                else:
                    c = after(e[1], after(self.call_effect(e[0]), c))
            out[va] = c
        return out

    def evaluate(self, fn: Function) -> dict[int, tuple[int, int]]:
        """Each block's entry levels as a clamp of the function's ret."""
        blocks = self._block_clamps(fn)
        ins = {va: DEAD for va in fn.blocks}
        order = sorted(fn.blocks, reverse=True)
        changed = True
        while changed:
            changed = False
            for va in order:
                v = after(blocks[va], self.terminator(fn, fn.blocks[va], ins))
                if v != ins[va]:
                    ins[va] = v
                    changed = True
        return ins

    def summaries(self):
        """Each function's entry levels as a clamp of what its callers read
        after it returns, to a fixed point over calls and tail jumps."""
        prog = self.prog
        users: dict[int, set[int]] = defaultdict(set)
        has_indirect: set[int] = set()
        for va, fn in prog.functions.items():
            for b in fn.blocks.values():
                for t in self.tail_targets(fn, b):
                    users[t].add(va)
                if b.kind == "jmpi" and not b.switch and self._import(b.last.i) is None:
                    has_indirect.add(va)
                for ins in b.insns:
                    if ins.i.flow_control == F.CALL and ins.i.op0_kind == OK.NEAR_BRANCH32:
                        users[ins.i.near_branch_target].add(va)
                    elif ins.i.flow_control in (F.CALL, F.INDIRECT_CALL) and self._import(ins.i) is None:
                        has_indirect.add(va)
        dirty = set(prog.functions)
        while True:
            # Highest address first: callees tend to come after their callers
            # in the image.
            heap = [-va for va in dirty]
            heapq.heapify(heap)
            while heap:
                va = -heapq.heappop(heap)
                dirty.discard(va)
                fn = prog.functions[va]
                s = self.evaluate(fn)[fn.entry]
                if s != self.summary[va]:
                    self.summary[va] = s
                    for u in users[va] - dirty:
                        dirty.add(u)
                        heapq.heappush(heap, -u)
            lo = hi = 0
            for va in self.indirect:
                lo |= self.summary[va][0]
                hi |= self.summary[va][1]
            # Only maybe: the target is not known.
            unknown = (lo & MAYBE, hi & MAYBE)
            if unknown == self.unknown:
                return
            self.unknown = unknown
            dirty = set(has_indirect)

    def sites(self) -> tuple[list[Site], dict[int, set[int]]]:
        """Every call site with the levels after the call as a clamp of its
        caller's ret, and the tail jumps."""
        prog = self.prog
        sites, tails = [], defaultdict(set)
        for va, fn in prog.functions.items():
            ins = self.evaluate(fn)
            for bva, b in fn.blocks.items():
                c = self.terminator(fn, b, ins)
                for t in self.tail_targets(fn, b):
                    tails[t].add(va)
                for e in reversed(self.elems[va][bva]):
                    if isinstance(e[0], int):
                        c = after(e, c)
                        continue
                    call, operand = e
                    i = call.i
                    if i.op0_kind == OK.NEAR_BRANCH32:
                        if i.near_branch_target in prog.functions:
                            sites.append(Site(va, call.ip, "direct", i.near_branch_target, c))
                    elif (imp := self._import(i)) is not None:
                        sites.append(Site(va, call.ip, "import", imp.name, c))
                    else:
                        sites.append(Site(va, call.ip, "indirect", None, c))
                    c = after(operand, after(self.call_effect(call), c))
        return sites, tails

    def propagate(self, sites: list[Site], tails: dict[int, set[int]]) -> tuple[dict[int, int], int]:
        """What the callers of each function read after it returns: the
        reads after its direct call sites, its tail-jump sources' and, for a
        function reachable through a pointer, the reads after every
        indirect call, as maybe."""
        prog = self.prog
        ret = {va: 0 for va in prog.functions}
        by_caller: dict[int, list[Site]] = defaultdict(list)
        for s in sites:
            by_caller[s.caller].append(s)
        jumps: dict[int, set[int]] = defaultdict(set)  # tail-jump source -> targets
        for t, srcs in tails.items():
            for h in srcs:
                jumps[h].add(t)
        indirect_jumpers = {va for va, fn in prog.functions.items() for b in fn.blocks.values()
                            if b.kind == "jmpi" and not b.switch and self._import(b.last.i) is None}
        ind = 0
        dirty = set(prog.functions)
        while dirty:
            h = dirty.pop()
            r = ret[h]
            raised: set[int] = set()
            was = ind
            for s in by_caller.get(h, ()):
                v = s.reads(r)
                if s.kind == "direct":
                    if v & ~ret[s.target]:
                        ret[s.target] |= v
                        raised.add(s.target)
                elif s.kind == "indirect":
                    ind |= v & MAYBE
            for t in jumps.get(h, ()):
                if r & ~ret[t]:
                    ret[t] |= r
                    raised.add(t)
            if h in indirect_jumpers:
                ind |= r & MAYBE
            if ind != was:
                for t in self.indirect:
                    if ind & ~ret[t]:
                        ret[t] |= ind
                        raised.add(t)
            dirty |= raised
        return ret, ind

    def minus_one(self, ins) -> bool:
        """`or r, eax` where eax is -1: it falls through a `jne` after `cmp
        eax, -1`, with nothing between them that writes eax or the flags, so
        the result is -1 whatever r held."""
        i = ins.i
        if ins.mn != "or" or i.op1_kind != OK.REGISTER or i.op1_register != R.EAX:
            return False
        for a in range(ins.ip - 16, ins.ip):
            p = self.prog.decode(a)
            if p is None or p.mn != "cmp" or p.i.op0_kind != OK.REGISTER or p.i.op0_register != R.EAX or \
                    p.i.op1_kind not in _IMMEDIATES or p.i.immediate(1) & 0xFFFFFFFF != 0xFFFFFFFF:
                continue
            q = self.prog.decode(p.next)
            while q is not None and q.next < ins.ip and q.i.flow_control == F.NEXT and \
                    not q.i.rflags_modified and not self.ins_masks(q)[2] & MASK[R.EAX]:
                q = self.prog.decode(q.next)
            if q is not None and q.next == ins.ip and q.i.condition_code == ix.ConditionCode.NE and \
                    q.i.flow_control == F.CONDITIONAL_BRANCH:
                return True
        return False

    def _block_of(self, fn: Function) -> dict[int, int]:
        """The block of each call in the function."""
        m = self.call_blocks.get(fn.entry)
        if m is None:
            m = self.call_blocks[fn.entry] = {ins.ip: va for va, b in fn.blocks.items() for ins in b.insns
                                              if ins.i.flow_control in (F.CALL, F.INDIRECT_CALL)}
        return m

    def readers(self, fn: Function, ip: int | None, pending: int) -> dict[tuple, int]:
        """The instructions that read the parts `pending` left by the call
        at `ip` (or that the function finds on entry, for none) before
        anything writes them: (ip, how, target) -> parts.
        `how` is push, store or use, or merge for an upper part read whose
        lower part the code replaced (_merged); `call` for a callee that reads them on
        entry (target: its entry, or none for an indirect call); `ret` for
        the function's callers and `tail` for a tail jump's target and its
        callers."""
        out: dict[tuple, int] = defaultdict(int)
        # Along each path, besides the parts still pending: those the code
        # replaced since (merges read what is above them), and those it has
        # read (a later read of one is the same value's).
        if ip is None:
            work = [(fn.entry, pending, 0, 0, None)]
        else:
            work = [(self._block_of(fn)[ip], pending, 0, 0, ip)]
        seen = set()
        while work:
            item = work.pop()
            va, pend, repl, used, skip = item
            b = fn.blocks.get(va)
            if b is None or item in seen:
                continue
            seen.add(item)
            insns = b.insns
            if skip is not None:
                insns = insns[next(k for k, ins in enumerate(insns) if ins.ip == skip) + 1:]
            for ins in insns:
                if not pend:
                    break
                i = ins.i
                if i.flow_control in (F.CALL, F.INDIRECT_CALL):
                    rd, _, _ = self.ins_masks(ins)
                    if rd & pend:
                        out[(ins.ip, "use", None)] |= rd & pend
                    lo, hi = self.call_effect(ins)
                    target = i.near_branch_target if i.op0_kind == OK.NEAR_BRANCH32 else None
                    if live(lo) & pend:
                        out[(ins.ip, "call", target)] |= live(lo) & pend
                    pend &= live(hi)
                    continue
                rd, rp, wr = self.ins_masks(ins)
                merges = mergeable(ins, rd) | mergeable(ins, rp)
                for parts, how in ((rd & pend, None), (rp & pend, "push")):
                    if not parts:
                        continue
                    merged = _merged(parts & ~used, repl, merges)
                    if merged:
                        out[(ins.ip, "merge", None)] |= merged
                    if parts & ~merged:
                        out[(ins.ip, how or _reader_kind(ins, parts & ~merged), None)] |= parts & ~merged
                    # A merged part stays the leftover it was: a later read
                    # merges it too.
                    used |= parts & ~merged
                replaced = wr & ~(0 if self.minus_one(ins) else kept(ins, rd, wr))
                pend &= ~replaced
                repl |= replaced
                used &= ~replaced
            if not pend:
                continue
            if b.kind == "ret":
                out[(b.last.ip, "ret", None)] |= pend
                continue
            for t in self.tail_targets(fn, b):
                out[(b.last.ip, "tail", t)] |= pend
            if b.kind == "jmpi" and not b.switch and self._import(b.last.i) is None:
                out[(b.last.ip, "tail", None)] |= pend
            for s in b.succs:
                work.append((s, pend, repl, used, None))
        return dict(out)


def analyze(prog: Program, readers: bool = True) -> Result:
    """The analysis of a discovered program; `readers` also finds the
    instructions that read each call's registers."""
    a = _Analysis(prog)
    a.summaries()
    sites, tails = a.sites()
    ret, ind = a.propagate(sites, tails)
    res = Result(ret, sites, dict(tails), a.indirect, ind, a)
    for s in sites:
        if s.kind == "direct":
            res.by_target.setdefault(s.target, []).append(s)
    if readers:
        for s in sites:
            v = s.reads(ret[s.caller])
            if v:
                res.readers[(s.caller, s.ip)] = a.readers(prog.functions[s.caller], s.ip, live(v))
    return res


def levels(v: int) -> dict[str, list[str]]:
    """A level vector by kind of read, each part under the strongest that
    applies: known (read as a value), maybe (perhaps read as a value, after
    an indirect call), pushed (known to be pushed, and not read otherwise)
    and maybe_pushed."""
    vk, va = v >> VALUE_KNOWN & ALL, v >> VALUE & ALL
    pk, pa = v >> PUSH_KNOWN & ALL, v >> PUSH & ALL
    out = {}
    for key, parts in (("known", vk), ("maybe", va & ~vk), ("pushed", pk & ~va), ("maybe_pushed", pa & ~pk & ~va)):
        if parts:
            out[key] = names(parts)
    return out


def to_json(prog: Program, res: Result, release: str | None) -> dict:
    """The analysis as the recompiler writes it next to the generated code
    (<prefix>_registers.json): for each function that some caller reads a
    register of, or that is reachable through a pointer, what its callers
    read after it returns (levels()), and the call sites and tail jumps
    that read it; for each call site with reads, the instructions that read
    them. A function that is not listed is reached only by direct calls and
    tail jumps, and none of them reads eax, ecx or edx after it."""
    funcs = {}
    for va in sorted(prog.functions):
        v = res.ret[va]
        if not v and va not in res.indirect:
            continue
        entry = {"name": prog.functions[va].name, **levels(v)}
        if va in res.indirect:
            entry["indirect"] = True
        sites = sorted({s.ip for s in res.by_target.get(va, ()) if s.reads(res.ret[s.caller])})
        if sites:
            entry["sites"] = [f"{ip:08x}" for ip in sites]
        tails = sorted(h for h in res.tails.get(va, ()) if res.ret[h])
        if tails:
            entry["tails"] = [f"{h:08x}" for h in tails]
        funcs[f"{va:08x}"] = entry
    sites: dict[str, dict] = {}
    merged: dict[str, int] = {}
    for s in sorted(res.sites, key=lambda s: (s.ip, s.caller)):
        v = s.reads(res.ret[s.caller])
        if not v:
            continue
        key = f"{s.ip:08x}"
        e = sites.setdefault(key, {"callers": [], "kind": s.kind})
        e["callers"].append(f"{s.caller:08x}")
        if s.kind == "direct":
            e["callee"] = f"{s.target:08x}"
        elif s.kind == "import":
            e["import"] = s.target
        merged[key] = merged.get(key, 0) | v
        readers = e.setdefault("readers", [])
        for (ip, how, target), parts in sorted(res.readers.get((s.caller, s.ip), {}).items(),
                                               key=lambda kv: (kv[0][0], kv[0][1])):
            r = {"at": f"{ip:08x}", "how": how, "parts": names(parts)}
            if target is not None:
                r["target"] = f"{target:08x}"
            if r not in readers:
                readers.append(r)
    for key, e in sites.items():
        readers = e.pop("readers")
        e.update(levels(merged[key]))
        e["readers"] = readers
    return {
        "module": prog.img.path.replace("\\", "/").rsplit("/", 1)[-1],
        "release": release,
        "md5": prog.img.md5,
        "indirect_reads": levels(res.indirect_reads),
        "functions": funcs,
        "sites": sites,
    }


def write(path: str, prog: Program, res: Result, release: str | None):
    with open(path, "w") as f:
        json.dump(to_json(prog, res, release), f, indent=1)
        f.write("\n")
