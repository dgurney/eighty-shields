"""Function discovery and per-function control-flow graphs.

Every function is decoded independently by recursive descent from its entry.
Code shared between functions (a jump into another function's body that is
not that function's entry) is simply duplicated into each function that
reaches it; a jump to another function's *entry* is a tail call.

Entries come from the Ghidra metadata, the PE entry point and exports, and
direct call targets in those functions. A scan of data and immediates for
code pointers adds more entries (callbacks, vtable slots, handler tables);
those only become functions for indirect calls, and never split another
function's CFG.

Some code is entered only by non-local jumps into a running function (resume
points): the return address of a setjmp call, which longjmp jumps to, and the
__except blocks and C++ catch continuations that MSVC's exception handling
jumps to. They are decoded as part of their function, which the runtime can
resume there (rc::run_resumable), and are never functions of their own.
"""

from __future__ import annotations

import functools
import re
import struct
from dataclasses import dataclass, field

import iced_x86 as ix

from .pe import Image

MNEMONIC = {getattr(ix.Mnemonic, n): n.lower() for n in dir(ix.Mnemonic) if n.isupper()}
REGISTER = {getattr(ix.Register, n): n.lower() for n in dir(ix.Register) if n.isupper()}
F = ix.FlowControl
_INFO = ix.InstructionInfoFactory()


_REG32 = {getattr(ix.Register, n): ix.RegisterInfo(getattr(ix.Register, n)).full_register32
          for n in dir(ix.Register) if n.isupper()}
_WRITE = {ix.OpAccess.WRITE, ix.OpAccess.READ_WRITE, ix.OpAccess.COND_WRITE, ix.OpAccess.READ_COND_WRITE}


def _printable(b: bytes) -> bool:
    return all(0x20 <= c < 0x7F for c in b)


def _wide_printable(b: bytes) -> bool:
    """UTF-16 text of printable ASCII, whose pairs of units can look like
    code addresses: L"me" is 0x0065006D."""
    return len(b) >= 4 and all(0x20 <= b[k] < 0x7F and not b[k + 1] for k in range(0, len(b) - 1, 2))


def _location(i: ix.Instruction, k: int):
    """Operand k as a 32-bit register or a memory operand key, or None."""
    kind = i.op_kind(k)
    if kind == ix.OpKind.REGISTER and ix.RegisterInfo(i.op_register(k)).size == 4:
        return i.op_register(k)
    if kind == ix.OpKind.MEMORY and ix.MemorySizeExt.size(i.memory_size) == 4:
        return ("mem", i.memory_base, i.memory_index, i.memory_index_scale, i.memory_displacement)
    return None

class RecompileError(Exception):
    pass


# Imports that never return to their caller.
NORETURN_IMPORTS = {"ExitProcess", "ExitThread", "FatalAppExitA", "FatalExit"}

# Functions whose return address longjmp can jump to (named in the metadata).
SETJMP_NAMES = {"__setjmp3", "_setjmp3", "__setjmp", "_setjmp"}
# FuncInfo signatures of MSVC's C++ exception handling.
FUNCINFO_MAGIC = {0x19930520, 0x19930521, 0x19930522}
# push -1; push scopetable; push handler; mov eax, fs:[0]: the prologue of an
# _except_handler3 frame.
_SEH3_PROLOGUE = re.compile(rb"\x6a\xff\x68(.{4})\x68.{4}\x64\xa1\x00\x00\x00\x00", re.S)


@dataclass
class Insn:
    ip: int
    len: int
    i: ix.Instruction
    mn: str

    @property
    def next(self) -> int:
        return self.ip + self.len

    def __str__(self) -> str:
        return f"{self.ip:08x} {self.i}"


@dataclass
class Block:
    start: int
    insns: list[Insn] = field(default_factory=list)
    # Terminator kind: fall, jmp, jcc, tail, tailcc, jmpi, ret, trap, noret
    kind: str = "fall"
    succs: list[int] = field(default_factory=list)  # internal successors
    target: int | None = None  # tail-call / branch target address
    switch: list[int] | None = None  # resolved computed-jump targets (all)

    @property
    def last(self) -> Insn:
        return self.insns[-1]


@dataclass
class Function:
    entry: int
    name: str
    blocks: dict[int, Block]
    calls: set[int]  # direct call targets inside the image
    trap_reasons: list[str] = field(default_factory=list)
    resumes: list[int] = field(default_factory=list)  # resume points (see the module docstring), sorted
    # The resume points that only exception dispatch enters (__except blocks
    # and catch continuations, not setjmp returns), and the filters of the
    # function's scope table, which only _except_handler3 calls; both sorted.
    eh_resumes: list[int] = field(default_factory=list)
    eh_filters: list[int] = field(default_factory=list)


class Program:
    def __init__(self, img: Image, metadata: dict):
        self.img = img
        self.metadata = metadata  # tools/recomp/data/*.json
        self._decoders = {}
        for s in img.code_sections():
            data = img.read(s.va, s.vsize)
            self._decoders[s.va] = (s, data, ix.Decoder(32, data, ip=s.va))
        self.cache: dict[int, Insn | None] = {}
        self.iat = {imp.iat: imp for imp in img.imports}
        self.names: dict[int, str] = {}
        self.entries: set[int] = set()
        self.noreturn: set[int] = set()
        self.switch: dict[int, list[int]] = {}
        self.functions: dict[int, Function] = {}
        self.warnings: list[str] = []
        # Entries known only from the code-pointer scan, and every address
        # the scan found (code reachable through call_indirect).
        self.scanned: set[int] = set()
        self.code_pointers: set[int] = set()
        # Flags passed across calls, see emit.analyze_flags.
        self.flag_call_sites: set[int] = set()
        self.flag_return_funcs: set[int] = set()
        self.flag_entry_funcs: dict[int, frozenset[str]] = {}
        # Returns through a stack slot other than the one the caller's call
        # wrote, as (function, ret address), and the functions such a return
        # can leave, see emit.analyze_returns. Functions share code, so the
        # address alone does not say.
        self.far_rets: set[tuple[int, int]] = set()
        self.return_frames: set[int] = set()
        self._seed()

    # -- decoding --------------------------------------------------------

    def decode(self, va: int) -> Insn | None:
        if va in self.cache:
            return self.cache[va]
        res = None
        for sva, (s, data, dec) in self._decoders.items():
            if s.va <= va < s.end:
                off = va - s.va
                dec.position = off
                dec.ip = va
                ins = dec.decode()
                if ins.code != ix.Code.INVALID and off + ins.len <= len(data):
                    res = Insn(va, ins.len, ins, MNEMONIC[ins.mnemonic])
                break
        self.cache[va] = res
        return res

    # -- seeds -----------------------------------------------------------

    def _seed(self):
        img = self.img
        self.add_entry(img.entry, "entry")
        for name, va in img.exports.items():
            if img.is_code(va):
                self.add_entry(va, name)
        for f in self.metadata["functions"]:
            va = int(f["entry"], 16)
            if not img.is_code(va):
                raise RecompileError(f"metadata function entry {va:08x} is not in a code section")
            self.add_entry(va, f.get("name"))
            if f.get("noreturn"):
                self.noreturn.add(va)
        for c in self.metadata["computed"]:
            at = int(c["at"], 16)
            targets = []
            for t in (int(t, 16) for t in c["targets"]):
                if img.is_code(t):
                    targets.append(t)
                elif not self._jumps_through(at, t):
                    raise RecompileError(f"metadata jump target {t:08x} at {at:08x} is neither code nor "
                                         f"the jump's pointer")
            if targets:
                self.switch[at] = targets

    def _jumps_through(self, at: int, slot: int) -> bool:
        """`jmp [slot]`: Ghidra lists the pointer as the target of an import
        thunk (an IAT slot) and of jumps through a function pointer the game
        fills in itself (the GOG exe's GetProcAddress results)."""
        ins = self.decode(at)
        return (ins is not None and ins.i.op0_kind == ix.OpKind.MEMORY and ins.i.memory_base == ix.Register.NONE
                and ins.i.memory_index == ix.Register.NONE and ins.i.memory_displacement == slot)

    def add_entry(self, va: int, name: str | None = None) -> bool:
        if name and (va not in self.names or self.names[va].startswith(("FUN_", "sub_"))):
            self.names[va] = name
        if va in self.entries:
            return False
        self.entries.add(va)
        return True

    def is_import_slot(self, va: int) -> bool:
        return va in self.iat

    def is_boundary(self, va: int) -> bool:
        """A branch to this address is a tail call (to another function)."""
        return va in self.entries and va not in self.scanned

    def call_target_is_noreturn(self, ins: Insn) -> bool:
        i = ins.i
        if i.op0_kind == ix.OpKind.NEAR_BRANCH32:
            return i.near_branch_target in self.noreturn
        if i.op0_kind == ix.OpKind.MEMORY and i.memory_base == ix.Register.NONE and i.memory_index == ix.Register.NONE:
            imp = self.iat.get(i.memory_displacement)
            return imp is not None and imp.name in NORETURN_IMPORTS
        return False

    # -- per-function CFG ------------------------------------------------

    def build_function(self, entry: int) -> Function:
        insns: dict[int, Insn] = {}
        leaders = {entry}
        branch_info: dict[int, tuple] = {}
        calls: set[int] = set()
        traps: list[str] = []
        switch_warnings: list[str] = []  # from the last resolution, which saw all the code
        eh_resumes, eh_filters = self._eh_resumes(entry)
        resumes = set(eh_resumes)
        leaders |= resumes
        work = [entry, *sorted(resumes)]
        seen = set()
        while work:
            va = work.pop()
            while True:
                if va in seen:
                    leaders.add(va)
                    break
                seen.add(va)
                ins = self.decode(va)
                if ins is None:
                    branch_info[va] = ("trap", None)
                    traps.append(f"undecodable at {va:08x}")
                    # Represent the failure as a block containing nothing.
                    break
                insns[va] = ins
                i = ins.i
                fc = i.flow_control
                mn = ins.mn
                if fc == F.NEXT:
                    va = ins.next
                    continue
                if fc == F.CALL:
                    if i.op0_kind == ix.OpKind.NEAR_BRANCH32:
                        t = i.near_branch_target
                        if self.img.is_code(t):
                            calls.add(t)
                        if self.names.get(t) in SETJMP_NAMES:
                            resumes.add(ins.next)
                            leaders.add(ins.next)
                    if self.call_target_is_noreturn(ins):
                        branch_info[va] = ("noret", None)
                        break
                    va = ins.next
                    continue
                if fc == F.INDIRECT_CALL:
                    if self.call_target_is_noreturn(ins):
                        branch_info[va] = ("noret", None)
                        break
                    va = ins.next
                    continue
                if fc == F.RETURN:
                    if mn == "ret":
                        branch_info[va] = ("ret", None)
                    else:  # retf/iret: never in well-formed 32-bit user code
                        branch_info[va] = ("trap", None)
                        traps.append(f"{mn} at {va:08x}")
                    break
                if fc == F.UNCONDITIONAL_BRANCH:
                    t = i.near_branch_target
                    if t != entry and self.is_boundary(t):
                        branch_info[va] = ("tail", t)
                        break
                    if not self.img.is_code(t):
                        branch_info[va] = ("trap", None)
                        traps.append(f"jmp outside code at {va:08x}")
                        break
                    branch_info[va] = ("jmp", t)
                    leaders.add(t)
                    va = t
                    continue
                if fc == F.CONDITIONAL_BRANCH:  # jcc, loop*, jecxz
                    t = i.near_branch_target
                    leaders.add(ins.next)
                    if t != entry and self.is_boundary(t):
                        branch_info[va] = ("tailcc", t)
                    elif not self.img.is_code(t):
                        branch_info[va] = ("trapcc", t)
                        traps.append(f"jcc outside code at {va:08x}")
                    else:
                        branch_info[va] = ("jcc", t)
                        leaders.add(t)
                        work.append(t)
                    va = ins.next
                    continue
                if fc == F.INDIRECT_BRANCH:
                    branch_info[va] = ("jmpi", None)  # resolved once the worklist is empty
                    break
                # INTERRUPT (int3/int n), EXCEPTION (ud2/invalid), far branches...
                branch_info[va] = ("trap", None)
                traps.append(f"{mn} at {va:08x}")
                break
            if not work:
                switch_warnings = self._resolve_switches(entry, resumes, insns, leaders, branch_info, work)

        # Functions are built twice (see discover).
        for w in switch_warnings:
            self._warn(w)

        # Instructions following a terminator start a new block.
        for va, (kind, _) in branch_info.items():
            if va in insns:
                leaders.add(insns[va].next)

        blocks: dict[int, Block] = {}
        for start in sorted(leaders):
            if start not in insns:
                if start in branch_info:  # undecodable target
                    blocks[start] = Block(start=start, kind="trap")
                continue
            b = Block(start=start)
            va = start
            while True:
                ins = insns[va]
                b.insns.append(ins)
                if va in branch_info:
                    kind, arg = branch_info[va]
                    if kind == "jmp":
                        b.kind, b.succs = "jmp", [arg]
                    elif kind == "jcc":
                        b.kind, b.succs, b.target = "jcc", [arg, ins.next], arg
                    elif kind == "tailcc":
                        b.kind, b.succs, b.target = "tailcc", [ins.next], arg
                    elif kind == "trapcc":
                        b.kind, b.succs, b.target = "trapcc", [ins.next], arg
                    elif kind == "tail":
                        b.kind, b.target = "tail", arg
                    elif kind == "jmpi":
                        b.kind = "jmpi"
                        b.switch = arg
                        if arg:
                            b.succs = [t for t in dict.fromkeys(arg) if t in insns or t in leaders]
                    else:
                        b.kind = kind  # ret, trap, noret
                    break
                nxt = ins.next
                if nxt in leaders or nxt not in insns:
                    b.kind = "fall"
                    b.succs = [nxt] if nxt in insns else []
                    if nxt not in insns:
                        b.kind = "trap"
                        traps.append(f"falls off decoded code at {nxt:08x}")
                    break
                va = nxt
            blocks[start] = b

        return Function(
            entry=entry,
            name=self.names.get(entry, f"sub_{entry:08x}"),
            blocks=blocks,
            calls=calls,
            trap_reasons=traps,
            resumes=sorted(r for r in resumes if r in insns),
            eh_resumes=sorted(r for r in eh_resumes if r in insns),
            eh_filters=sorted(set(eh_filters)),
        )

    def _warn(self, msg: str):
        if msg not in self.warnings:
            self.warnings.append(msg)

    def _code_at(self, va: int) -> bool:
        return self.img.is_code(va) and self.decode(va) is not None

    def has_frame_pointer(self, entry: int) -> bool:
        """Whether a function starts with `push ebp; mov ebp, esp`."""
        a = self.decode(entry)
        b = self.decode(a.next) if a is not None else None
        return (a is not None and b is not None and a.mn == "push" and a.i.op0_kind == ix.OpKind.REGISTER
                and a.i.op0_register == ix.Register.EBP and b.mn == "mov" and b.i.op0_kind == ix.OpKind.REGISTER
                and b.i.op0_register == ix.Register.EBP and b.i.op1_kind == ix.OpKind.REGISTER
                and b.i.op1_register == ix.Register.ESP)

    def _eh_resumes(self, entry: int) -> tuple[list[int], list[int]]:
        """The resume points of a function with an MSVC exception frame,
        found from the frame its prologue registers: `push ebp; mov ebp, esp;
        push -1`, then `push scopetable; push _except_handler3` or `push
        ehstub`, then `mov eax, fs:[0]`; and the filters of its scope table."""
        p = []
        va = entry
        for _ in range(6):
            ins = self.decode(va)
            if ins is None:
                return [], []
            p.append(ins.i)
            va = ins.next

        def push_imm(i):
            return i.mnemonic == ix.Mnemonic.PUSH and i.op0_kind == ix.OpKind.IMMEDIATE32

        def load_fs0(i):
            return (i.mnemonic == ix.Mnemonic.MOV and i.op0_kind == ix.OpKind.REGISTER
                    and i.op0_register == ix.Register.EAX and i.op1_kind == ix.OpKind.MEMORY
                    and i.memory_segment == ix.Register.FS
                    and i.memory_base == ix.Register.NONE and i.memory_index == ix.Register.NONE
                    and i.memory_displacement == 0)

        if not (self.has_frame_pointer(entry) and p[2].mnemonic == ix.Mnemonic.PUSH
                and p[2].op0_kind == ix.OpKind.IMMEDIATE8TO32 and p[2].immediate(0) & 0xFFFFFFFF == 0xFFFFFFFF):
            return [], []
        if push_imm(p[3]) and push_imm(p[4]) and load_fs0(p[5]):
            return self._except_blocks(p[3].immediate(0) & 0xFFFFFFFF)
        if push_imm(p[3]) and load_fs0(p[4]):
            return self._catch_continuations(entry, p[3].immediate(0) & 0xFFFFFFFF), []
        return [], []

    @functools.cached_property
    def _scope_tables(self) -> list[int]:
        """Every _except_handler3 scope table some prologue registers, sorted."""
        return sorted({struct.unpack("<I", m.group(1))[0] for _, data, _ in self._decoders.values()
                       for m in _SEH3_PROLOGUE.finditer(data)})

    def _except_blocks(self, table: int) -> tuple[list[int], list[int]]:
        """The __except blocks in an _except_handler3 scope table, whose
        entries are {enclosing level, filter, handler}, and their filters.
        _except_handler3 calls the filter, then calls the handler (the
        __except block), which never returns: it restores esp and continues
        in its function. An entry without a filter is a __finally block,
        which is called and returns. The table has no length; it ends at the
        first entry that is not one, or at the next table."""
        if not self.img.contains(table):
            return [], []
        out, filters = [], []
        end = next((t for t in self._scope_tables if t > table), self.img.base + self.img.size)
        k = 0
        while table + 12 * (k + 1) <= end:
            enclosing, filt, handler = struct.unpack("<iII", self.img.read(table + 12 * k, 12))
            if not (-1 <= enclosing < k and self._code_at(handler) and (filt == 0 or self._code_at(filt))):
                break
            if filt:
                out.append(handler)
                filters.append(filt)
            k += 1
        return out, filters

    def _catch_continuations(self, entry: int, stub: int) -> list[int]:
        """Where a function's C++ catch blocks continue it. The frame's
        handler stub is `mov eax, offset FuncInfo; jmp ___CxxFrameHandler`;
        FuncInfo lists the try blocks and their catch blocks, which are
        separate functions (funclets) returning the continuation address in
        eax. MSVC ends them with `mov eax, offset continuation; ret`."""
        mov = self.decode(stub)
        jmp = self.decode(mov.next) if mov is not None else None
        if not (mov is not None and jmp is not None and mov.mn == "mov" and mov.i.op0_kind == ix.OpKind.REGISTER
                and mov.i.op0_register == ix.Register.EAX and mov.i.op1_kind == ix.OpKind.IMMEDIATE32
                and jmp.i.flow_control == F.UNCONDITIONAL_BRANCH):
            return []
        fi = mov.i.immediate(1) & 0xFFFFFFFF
        if not (self.img.contains(fi) and self.img.contains(fi + 19) and self.img.u32(fi) in FUNCINFO_MAGIC):
            return []

        def u32(va: int) -> int:
            if not (self.img.contains(va) and self.img.contains(va + 3)):
                raise RecompileError(f"{entry:08x}: FuncInfo {fi:08x} points outside the image ({va:08x})")
            return self.img.u32(va)

        out = []
        ntry, trymap = u32(fi + 12), u32(fi + 16)
        for k in range(ntry):
            ncatch, handlers = u32(trymap + 20 * k + 12), u32(trymap + 20 * k + 16)
            for j in range(ncatch):
                funclet = u32(handlers + 16 * j + 12)
                if not self._code_at(funclet):
                    raise RecompileError(f"{entry:08x}: catch block {funclet:08x} in FuncInfo {fi:08x} is not code")
                for b in self.build_function(funclet).blocks.values():
                    if b.kind != "ret":
                        continue
                    i = b.insns[-2].i if len(b.insns) > 1 else None
                    if i is not None and i.mnemonic == ix.Mnemonic.MOV and i.op0_kind == ix.OpKind.REGISTER \
                            and i.op0_register == ix.Register.EAX and i.op1_kind == ix.OpKind.IMMEDIATE32 \
                            and self._code_at(i.immediate(1) & 0xFFFFFFFF):
                        out.append(i.immediate(1) & 0xFFFFFFFF)
                    else:
                        self._warn(f"catch block {funclet:08x} of {entry:08x}: return at {b.last.ip:08x} has no "
                                   f"`mov eax, offset continuation`, so the function cannot continue there")
        return out

    def _resolve_switches(self, entry: int, resumes: set[int], insns: dict[int, Insn], leaders: set[int],
                          branch_info: dict[int, tuple], work: list[int]) -> list[str]:
        """Resolve the computed jumps of a function being built, queue their
        new internal targets and return the warnings. A bound is searched for
        only back to the nearest branch target or resume point, so new branch
        targets (a switch's own too) can only shorten a search: a later call
        finds more targets for a switch, never fewer."""
        joins = {entry} | resumes
        for kind, arg in branch_info.values():
            if kind in ("jmp", "jcc"):
                joins.add(arg)
            elif kind == "jmpi" and arg:
                joins.update(arg)
        warnings = []
        for va, (kind, old) in list(branch_info.items()):
            if kind != "jmpi":
                continue
            # Ghidra's value-range analysis is sometimes too narrow (it missed
            # `sete; add edx, 2` indexing), so always add what the table
            # itself holds.
            old = old or []
            table, short = self.resolve_switch(insns[va], insns, joins)
            if short:
                warnings.append(f"switch at {va:08x}: table shorter than its bound")
            targets = list(dict.fromkeys(old + (self.switch.get(va) or []) + table))
            for t in targets[len(old):]:
                if not (t != entry and self.is_boundary(t)):
                    leaders.add(t)
                    work.append(t)
            branch_info[va] = ("jmpi", targets or None)
        return warnings

    def resolve_switch(self, ins: Insn, insns: dict[int, Insn], joins: set[int]) -> tuple[list[int], bool]:
        """Resolve a `jmp [reg*4+table]` switch dispatch Ghidra missed: its
        targets, and whether a bound was found that the table is shorter than.

        The bound comes from a `cmp x, N` in the straight-line code just
        before the jump, where x is the index register or a register or stack
        slot the index was copied from (debug builds compare the spilled
        index). The search stops at a branch target, resume point or the
        function entry (`joins`), since other paths need not pass the compare,
        and at any other write to x: for a memory x, at any memory write
        (which could alias it) or write to its address registers. Without a
        bound, entries are read for as long as they are valid code addresses,
        which is a superset of any bounded read.
        """
        i = ins.i
        if not (i.op_kind(0) == ix.OpKind.MEMORY and i.memory_index_scale == 4
                and i.memory_base == ix.Register.NONE and i.memory_index != ix.Register.NONE):
            return [], False
        table = i.memory_displacement & 0xFFFFFFFF
        if not self.img.contains(table):
            return [], False
        by_next = {p.next: p for p in insns.values()}
        loc = i.memory_index  # a 32-bit register or memory operand holding the index
        bound = None
        va = ins.ip
        for _ in range(16):
            if va in joins:
                break
            prev = by_next.get(va)
            if prev is None or prev.i.flow_control not in (F.NEXT, F.CONDITIONAL_BRANCH):
                break
            pi = prev.i
            dst = _location(pi, 0)
            if prev.mn == "cmp" and dst == loc \
                    and pi.op1_kind in (ix.OpKind.IMMEDIATE8TO32, ix.OpKind.IMMEDIATE32):
                bound = pi.immediate(1) & 0xFFFFFFFF
                break
            if prev.mn == "mov" and dst == loc and _location(pi, 1) is not None:
                loc = _location(pi, 1)
            else:
                info = _INFO.info(pi)
                written = {_REG32[r.register] for r in info.used_registers() if r.access in _WRITE}
                if isinstance(loc, tuple):
                    if any(m.access in _WRITE for m in info.used_memory()) \
                            or written & ({loc[1], loc[2]} - {ix.Register.NONE}):
                        break
                elif loc in written:
                    break  # the index is computed here (e.g. loaded from a byte table)
            va = prev.ip
        limit = bound + 1 if bound is not None and bound < 4096 else 4096
        targets = []
        for k in range(limit):
            if not self.img.contains(table + 4 * k + 3):
                break
            t = self.img.u32(table + 4 * k)
            if not self.img.is_code(t) or self.decode(t) is None:
                break
            targets.append(t)
        return targets, bound is not None and len(targets) != limit

    # -- whole-program discovery -----------------------------------------

    def discover(self):
        """Build CFGs for all entries and the functions they call, then add
        the code pointers found in data and immediates."""
        while pending := sorted(self.entries - set(self.functions)):
            for va in pending:
                fn = self.functions[va] = self.build_function(va)
                for t in fn.calls:
                    self.add_entry(t)
        starts: set[int] = set()
        covered = bytearray(self.img.size)
        for fn in self.functions.values():
            self._cover(fn, starts, covered)
        found = True
        while found:
            found = False
            # Each new entry is built before the next candidate is checked, in
            # address order, so that a value which points into the middle of an
            # instruction of a function found earlier in the same scan (a
            # function Ghidra missed) is not taken for an entry of its own. An
            # instruction start there is, as in any other function: an adjustor
            # thunk Ghidra missed jumps to the method it adjusts for, which is
            # then decoded as part of the thunk before its own vtable slot is
            # reached.
            for v in sorted(self._scan_code_pointers()):
                if v in self.entries or not self._acceptable(v, starts, covered):
                    continue
                found = True
                self.add_entry(v)
                self.scanned.add(v)
                work = [v]
                while work:
                    va = work.pop()
                    fn = self.functions[va] = self.build_function(va)
                    self._cover(fn, starts, covered)
                    # Functions called only from scan-derived code (e.g. from a
                    # vtable method or a static initializer) are scan-derived too.
                    for t in fn.calls:
                        if t not in self.entries and self._acceptable(t, starts, covered):
                            self.add_entry(t)
                            self.scanned.add(t)
                            work.append(t)
        # Whether a jump is a tail call depends on the set of known entries,
        # which grew while building; rebuild everything against the final set.
        for va in list(self.functions):
            self.functions[va] = self.build_function(va)
        # The scan finds the resume points in scope tables and catch blocks.
        # As functions of their own, their ret would return into the code
        # that jumped there; without one, a jump that resumes no running call
        # traps. Scan-derived entries never split a CFG, so nothing else changes.
        for va in self.scanned & {r for fn in self.functions.values() for r in fn.resumes}:
            del self.functions[va]
            self.entries.discard(va)
            self.scanned.discard(va)

    def _cover(self, fn: Function, starts: set[int], covered: bytearray):
        for b in fn.blocks.values():
            for ins in b.insns:
                starts.add(ins.ip)
                covered[ins.ip - self.img.base:ins.next - self.img.base] = b"\x01" * ins.len

    def _acceptable(self, va: int, starts: set[int], covered: bytearray) -> bool:
        """An instruction start in a known function (such as an exception
        handler block, or a method an adjustor thunk jumps to), or an address
        outside every function that decodes like a function head."""
        return va in starts or (not covered[va - self.img.base] and self._plausible_entry(va))

    def _scan_code_pointers(self) -> set[int]:
        """Find code addresses stored in data sections or used as immediates
        (vtables, callbacks, SEH/EH handler tables, WndProcs, ...): the
        candidates for entries."""
        img = self.img
        candidates: set[int] = set()
        text_like: set[int] = set()
        if img.relocs:
            for r in img.relocs:
                if img.contains(r) and not img.is_code(r):
                    v = img.u32(r)
                    if img.is_code(v):
                        candidates.add(v)
        else:
            for s in img.data_sections():
                data = img.read(s.va, min(s.vsize, s.raw_size))
                for off in range(0, len(data) - 3, 4):
                    v = struct.unpack_from("<I", data, off)[0]
                    if not img.is_code(v):
                        continue
                    # Text ("ORD\0" is 0x0044524f) does not make an entry, but
                    # may still be a pointer, as in a {char name[4]; fn} table.
                    if _printable(data[max(0, off - 4):off + 3]) or (_wide_printable(data[off:off + 4]) and (
                            _wide_printable(data[max(0, off - 4):off]) or _wide_printable(data[off + 4:off + 8]))):
                        text_like.add(v)
                    else:
                        candidates.add(v)
        for fn in self.functions.values():
            for b in fn.blocks.values():
                for ins in b.insns:
                    i = ins.i
                    for k in range(i.op_count):
                        kind = i.op_kind(k)
                        if kind in (ix.OpKind.IMMEDIATE32, ix.OpKind.IMMEDIATE8TO32):
                            v = i.immediate(k) & 0xFFFFFFFF
                            if img.is_code(v):
                                candidates.add(v)
        self.code_pointers |= candidates | text_like
        return candidates

    def _plausible_entry(self, va: int) -> bool:
        ins = self.decode(va)
        if ins is None:
            return False
        # Decode a few instructions; reject garbage such as int3 padding.
        for _ in range(4):
            if ins is None or ins.mn in ("int3", "hlt", "in", "out", "insb", "insd", "outsb", "outsd",
                                         "arpl", "bound", "les", "lds", "into", "aaa", "aas", "daa", "das"):
                return False
            if ins.i.flow_control in (F.RETURN, F.UNCONDITIONAL_BRANCH, F.INDIRECT_BRANCH):
                return True
            ins = self.decode(ins.next)
        return True
