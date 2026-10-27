"""x86-32 -> C++ instruction lifter.

Each guest function becomes one C++ function `void <prefix>_<addr>(rc::Cpu& c)`.
Guest registers live in C++ locals inside a function and are written back to
the Cpu context (RC_SYNC_OUT) around anything that leaves the function: calls,
returns, tail calls and traps. Flags are evaluated lazily: a flag-setting
instruction records C++ expressions for each flag, and only flags that are
actually consumed (by a branch, setcc, adc, ...) or live into another block
are ever computed. Compare-and-branch pairs are fused into direct C++
comparisons.

x87 state lives in the Cpu context and is manipulated through helpers in
rc/guest.h. The direction flag lives in the context too (c.df).
"""

from __future__ import annotations

import iced_x86 as ix

from .cfg import MNEMONIC, REGISTER, Block, Function, Insn, Program, RecompileError
from .registers import MASK as REGISTER_PARTS, instruction_masks, kept, mergeable
from .stack import StackDepths

OK = ix.OpKind
R = ix.Register
RF = ix.RflagsBits

FLAGS = ("cf", "pf", "zf", "sf", "of")
FLAG_BITS = {"cf": RF.CF, "pf": RF.PF, "zf": RF.ZF, "sf": RF.SF, "of": RF.OF}

U = {8: "uint8_t", 16: "uint16_t", 32: "uint32_t", 64: "uint64_t"}
S = {8: "int8_t", 16: "int16_t", 32: "int32_t", 64: "int64_t"}
MASK = {8: 0xFF, 16: 0xFFFF, 32: 0xFFFFFFFF}
SIGN = {8: 0x80, 16: 0x8000, 32: 0x80000000}

REG32 = {R.EAX: "eax", R.ECX: "ecx", R.EDX: "edx", R.EBX: "ebx",
         R.ESP: "esp", R.EBP: "ebp", R.ESI: "esi", R.EDI: "edi"}
REG16 = {R.AX: "eax", R.CX: "ecx", R.DX: "edx", R.BX: "ebx",
         R.SP: "esp", R.BP: "ebp", R.SI: "esi", R.DI: "edi"}
REG8L = {R.AL: "eax", R.CL: "ecx", R.DL: "edx", R.BL: "ebx"}
REG8H = {R.AH: "eax", R.CH: "ecx", R.DH: "edx", R.BH: "ebx"}
SEGREG = {R.ES: 0x2B, R.CS: 0x23, R.SS: 0x2B, R.DS: 0x2B, R.FS: 0x53, R.GS: 0x2B}
ST = {getattr(R, f"ST{k}"): k for k in range(8)}

CC_NAMES = {
    ix.ConditionCode.O: "o", ix.ConditionCode.NO: "no", ix.ConditionCode.B: "b",
    ix.ConditionCode.AE: "ae", ix.ConditionCode.E: "e", ix.ConditionCode.NE: "ne",
    ix.ConditionCode.BE: "be", ix.ConditionCode.A: "a", ix.ConditionCode.S: "s",
    ix.ConditionCode.NS: "ns", ix.ConditionCode.P: "p", ix.ConditionCode.NP: "np",
    ix.ConditionCode.L: "l", ix.ConditionCode.GE: "ge", ix.ConditionCode.LE: "le",
    ix.ConditionCode.G: "g",
}
CC_FLAGS = {
    "o": ("of",), "no": ("of",), "b": ("cf",), "ae": ("cf",), "e": ("zf",), "ne": ("zf",),
    "be": ("cf", "zf"), "a": ("cf", "zf"), "s": ("sf",), "ns": ("sf",), "p": ("pf",),
    "np": ("pf",), "l": ("sf", "of"), "ge": ("sf", "of"), "le": ("zf", "sf", "of"),
    "g": ("zf", "sf", "of"),
}
CC_GENERIC = {
    "o": "{of}", "no": "!{of}", "b": "{cf}", "ae": "!{cf}", "e": "{zf}", "ne": "!{zf}",
    "be": "({cf} || {zf})", "a": "(!{cf} && !{zf})", "s": "{sf}", "ns": "!{sf}",
    "p": "{pf}", "np": "!{pf}", "l": "({sf} != {of})", "ge": "({sf} == {of})",
    "le": "({zf} || ({sf} != {of}))", "g": "(!{zf} && ({sf} == {of}))",
}

# Mnemonics that end a block with a conditional branch on a condition code.
JCC = {"jo", "jno", "jb", "jae", "je", "jne", "jbe", "ja", "js", "jns", "jp", "jnp",
       "jl", "jge", "jle", "jg"}

# The instructions that lower esp, which the stack audit need not hear of.
LOWERS_ESP = {"push", "pushad", "pushfd", "pushf", "call", "enter"}
# The stack audit's parts of eax, ecx and edx (registers.py).
AUDIT_PARTS = {r: REGISTER_PARTS[r] for r in (R.EAX, R.ECX, R.EDX)}
# The parts above each register's low byte.
POISONABLE = 0o666
_INFO = ix.InstructionInfoFactory()

TRAP_MNEMONICS = {
    "int3", "int", "int1", "into", "hlt", "ud2", "ud0", "ud1", "in", "out", "insb", "insw", "insd",
    "outsb", "outsw", "outsd", "cli", "sti", "iret", "iretd", "retf", "lds", "les", "lfs", "lgs",
    "lss", "arpl", "bound", "aaa", "aas", "daa", "das", "aam", "aad", "salc", "str", "sldt",
    "sgdt", "sidt", "lgdt", "lidt", "lldt", "ltr", "smsw", "lmsw", "verr", "verw", "lar", "lsl",
    "clts", "invd", "wbinvd", "invlpg", "rdmsr", "wrmsr", "rdpmc", "sysenter", "sysexit",
    "syscall", "sysret", "jmpe", "icebp",
}


class LiftError(Exception):
    pass


def hexu(v: int) -> str:
    return f"0x{v & 0xFFFFFFFF:x}u"


class FlagState:
    """Lazily evaluated flags for the block being emitted."""

    def __init__(self):
        self.reset()

    def reset(self):
        # flag -> (expr, provider id or None). Provider None means the
        # function-level variable of the same name holds the value.
        self.f = {k: (k, None) for k in FLAGS}
        self.providers: dict[int, tuple] = {}

    def set(self, pid: int, info: tuple, **exprs):
        self.providers[pid] = info
        for k, e in exprs.items():
            self.f[k] = (e, pid)

    def get(self, k: str) -> str:
        return self.f[k][0]


class FunctionLifter:
    def __init__(self, prog: Program, mod, fn: Function):
        self.prog = prog
        self.mod = mod  # ModuleInfo from emit.py: prefix, fname(), import index
        self.fn = fn
        self.out: list[str] = []
        self.fl = FlagState()
        self.tmp = 0
        self.warnings: list[str] = []
        self.ins: Insn | None = None
        # Flag liveness per block, computed by emit.analyze_flags.
        self.livein: dict[int, set[str]] = {}
        self.liveout: dict[int, set[str]] = {}

    # ------------------------------------------------------------------ util

    def w(self, line: str):
        self.out.append("    " + line)

    def t(self, prefix: str = "t") -> str:
        self.tmp += 1
        return f"{prefix}{self.tmp}"

    def warn(self, msg: str):
        self.warnings.append(f"{self.fn.entry:08x}: {msg}")

    # ------------------------------------------------------------- liveness

    def compute_liveness(self):
        self.livein, self.liveout = self.liveness()

    def entry_flags_read(self) -> frozenset[str]:
        """Flags the function reads before writing them; flags that only a
        pushf/pushfd saves don't count."""
        if not self.livein[self.fn.entry]:
            return frozenset()
        return frozenset(self.liveness(ignore_pushf=True)[0][self.fn.entry])

    def liveness(self, ignore_pushf: bool = False) -> tuple[dict[int, set[str]], dict[int, set[str]]]:
        blocks = self.fn.blocks
        use: dict[int, set] = {}
        defs: dict[int, set] = {}
        for va, b in blocks.items():
            u, d = set(), set()
            for ins in b.insns:
                rd, wr = self.flag_rw(ins)
                if ignore_pushf and ins.mn in ("pushf", "pushfd"):
                    rd = set()
                u |= (rd - d)
                d |= wr
            use[va], defs[va] = u, d
        livein = {va: set() for va in blocks}
        liveout: dict[int, set[str]] = {}
        changed = True
        while changed:
            changed = False
            for va in sorted(blocks, reverse=True):
                b = blocks[va]
                out = set()
                for s in b.succs:
                    if s in livein:
                        out |= livein[s]
                liveout[va] = out
                new = use[va] | (out - defs[va])
                if new != livein[va]:
                    livein[va] = new
                    changed = True
        return livein, liveout

    def flag_call_sites(self) -> list[tuple[int, int | None]]:
        """(call address, direct target) for calls followed by a flag read
        before any flag write."""
        res = []
        for va, b in self.fn.blocks.items():
            live = set(self.liveout[va])
            for ins in reversed(b.insns):
                i = ins.i
                if i.flow_control in (ix.FlowControl.CALL, ix.FlowControl.INDIRECT_CALL):
                    if live:
                        t = i.near_branch_target if i.op0_kind == OK.NEAR_BRANCH32 else None
                        res.append((ins.ip, t))
                    live = set(self.flag_rw(ins)[0])  # flags the callee reads on entry
                    continue
                rd, wr = self.flag_rw(ins)
                if ins.mn in ("pushf", "pushfd"):
                    rd = set()  # saving whatever the flags are is harmless
                live = (live - wr) | rd
        return res

    def entry_flags(self, t: int) -> set:
        """Flags a direct call or tail jump to t passes in, if t reads them on
        entry (see emit.analyze_flags)."""
        return set(self.prog.flag_entry_funcs.get(t, ()))

    def flag_rw(self, ins: Insn) -> tuple[set, set]:
        i = ins.i
        mn = ins.mn
        if i.flow_control in (ix.FlowControl.CALL, ix.FlowControl.INDIRECT_CALL):
            direct = i.op0_kind == OK.NEAR_BRANCH32
            return (self.entry_flags(i.near_branch_target) if direct else set()), set(FLAGS)
        if i.flow_control == ix.FlowControl.RETURN and self.fn.entry in self.prog.flag_return_funcs:
            return set(FLAGS), set()  # published in c.rflags
        rd = {k for k, bit in FLAG_BITS.items() if i.rflags_read & bit}
        wr = {k for k, bit in FLAG_BITS.items() if i.rflags_modified & bit}
        if i.flow_control in (ix.FlowControl.UNCONDITIONAL_BRANCH, ix.FlowControl.CONDITIONAL_BRANCH):
            t = i.near_branch_target
            if t != self.fn.entry and self.prog.is_boundary(t):  # a tail call, as in cfg.build_function
                rd |= self.entry_flags(t)
        if mn in ("shl", "sal", "shr", "sar", "rol", "ror", "rcl", "rcr", "shld", "shrd"):
            # Count may be zero at runtime, in which case flags are unchanged.
            # A conditional write neither kills nor uses the flags.
            cnt_kind = i.op_kind(i.op_count - 1)
            if cnt_kind == OK.REGISTER or (i.immediate(i.op_count - 1) & 31) == 0:
                wr = set()
        if mn in ("bsf", "bsr"):
            wr = {"zf"}  # we only model ZF; others "undefined"
        if (mn.startswith("rep") or i.has_rep_prefix or i.has_repne_prefix) and mn in (
                "scasb", "scasw", "scasd", "cmpsb", "cmpsw", "cmpsd"):
            wr = set()  # ecx == 0 leaves flags untouched
        return rd, wr

    # ------------------------------------------------------------- operands

    def reg_read(self, r: int) -> tuple[str, int]:
        if r in REG32:
            return REG32[r], 32
        if r in REG16:
            return f"(uint16_t){REG16[r]}", 16
        if r in REG8L:
            return f"(uint8_t){REG8L[r]}", 8
        if r in REG8H:
            return f"(uint8_t)({REG8H[r]} >> 8)", 8
        if r in SEGREG:
            return f"(uint16_t){hexu(SEGREG[r])}", 16
        raise LiftError(f"unsupported register {REGISTER[r]}")

    def reg_write(self, r: int, expr: str) -> str:
        if r in REG32:
            return f"{REG32[r]} = (uint32_t)({expr});"
        if r in REG16:
            n = REG16[r]
            return f"{n} = ({n} & 0xFFFF0000u) | (uint16_t)({expr});"
        if r in REG8L:
            n = REG8L[r]
            return f"{n} = ({n} & 0xFFFFFF00u) | (uint8_t)({expr});"
        if r in REG8H:
            n = REG8H[r]
            return f"{n} = ({n} & 0xFFFF00FFu) | ((uint32_t)(uint8_t)({expr}) << 8);"
        if r in SEGREG:
            return "/* segment register write ignored */"
        raise LiftError(f"unsupported register write {REGISTER[r]}")

    def reg_bits(self, r: int) -> int:
        if r in REG32:
            return 32
        if r in REG16 or r in SEGREG:
            return 16
        if r in REG8L or r in REG8H:
            return 8
        raise LiftError(f"unsupported register {REGISTER[r]}")

    def ea_expr(self, i: ix.Instruction, with_seg: bool = True) -> str:
        parts = []
        if i.memory_base != R.NONE:
            if i.memory_base not in REG32:
                raise LiftError(f"unsupported base register {REGISTER[i.memory_base]}")
            parts.append(REG32[i.memory_base])
        if i.memory_index != R.NONE:
            if i.memory_index not in REG32:
                raise LiftError(f"unsupported index register {REGISTER[i.memory_index]}")
            sc = i.memory_index_scale
            idx = REG32[i.memory_index]
            parts.append(idx if sc == 1 else f"{idx} * {sc}u")
        disp = i.memory_displacement & 0xFFFFFFFF
        if disp or not parts:
            parts.append(hexu(disp))
        e = " + ".join(parts)
        if len(parts) > 1:
            e = f"(uint32_t)({e})"
        if with_seg:
            seg = i.memory_segment
            if seg == R.FS:
                e = f"(uint32_t)(c.fs_base + {e})"
            elif seg == R.GS:
                raise LiftError("gs segment access")
        return e

    def mem_bits(self, i: ix.Instruction) -> int:
        return ix.MemorySizeExt.size(i.memory_size) * 8

    def op_bits(self, i: ix.Instruction, k: int) -> int:
        kind = i.op_kind(k)
        if kind == OK.REGISTER:
            return self.reg_bits(i.op_register(k))
        if kind == OK.MEMORY:
            return self.mem_bits(i)
        if kind in (OK.IMMEDIATE8,):
            return 8
        if kind in (OK.IMMEDIATE16, OK.IMMEDIATE8TO16):
            return 16
        if kind in (OK.IMMEDIATE32, OK.IMMEDIATE8TO32):
            return 32
        raise LiftError(f"op_bits for kind {kind}")

    def rd(self, i: ix.Instruction, k: int, bits: int, ea: str | None) -> str:
        kind = i.op_kind(k)
        if kind == OK.REGISTER:
            e, rb = self.reg_read(i.op_register(k))
            if rb != bits:
                return f"({U[bits]})({e})"
            return e
        if kind == OK.MEMORY:
            assert ea is not None
            return f"rd{bits}(m, {ea})"
        if kind in (OK.IMMEDIATE8, OK.IMMEDIATE16, OK.IMMEDIATE32, OK.IMMEDIATE8TO16,
                    OK.IMMEDIATE8TO32, OK.IMMEDIATE8_2ND):
            v = i.immediate(k) & MASK[bits]
            return f"({U[bits]}){hexu(v)}"
        raise LiftError(f"read of operand kind {kind}")

    def wr(self, i: ix.Instruction, k: int, bits: int, ea: str | None, expr: str) -> str:
        kind = i.op_kind(k)
        if kind == OK.REGISTER:
            return self.reg_write(i.op_register(k), expr)
        if kind == OK.MEMORY:
            return f"wr{bits}(m, {ea}, ({U[bits]})({expr}));"
        raise LiftError(f"write of operand kind {kind}")

    def has_mem(self, i: ix.Instruction) -> bool:
        return any(i.op_kind(k) == OK.MEMORY for k in range(i.op_count))

    def load_ea(self, i: ix.Instruction) -> str | None:
        if not self.has_mem(i):
            return None
        e = self.ea_expr(i)
        if e.startswith("0x"):
            return e
        name = self.t("ea")
        self.w(f"const uint32_t {name} = {e};")
        return name

    # ---------------------------------------------------------------- flags

    def szp(self, r: str) -> dict:
        return {"zf": f"({r} == 0)", "sf": f"rc::sgn({r})", "pf": f"rc::par({r})"}

    def set_flags(self, kind: tuple, **exprs):
        pid = self.ins.ip
        self.fl.set(pid, kind, **exprs)

    def unknown(self, k: str) -> bool:
        """Whether flag k is undefined here (after a call or div)."""
        pid = self.fl.f[k][1]
        return pid is not None and self.fl.providers[pid][0] == "unknown"

    def flag(self, k: str) -> str:
        if self.unknown(k):
            self.warn(f"{self.ins.ip:08x}: reads flag {k} after call (assumed false)")
        return self.fl.f[k][0]

    def materialize(self, flags=FLAGS, warn_unknown=False):
        for k in flags:
            e, pid = self.fl.f[k]
            if pid is not None:
                if warn_unknown and self.unknown(k):
                    self.warn(f"{self.ins.ip:08x}: flag {k} live out of block after call/div")
                self.w(f"{k} = {e};")
                self.fl.f[k] = (k, None)

    def clobber_flags(self):
        """After a call: flag values are unknown (MSVC never keeps flags live
        across calls)."""
        self.fl.set(-1, ("unknown",), **{k: "false" for k in FLAGS})

    def cond(self, cc: str) -> str:
        need = CC_FLAGS[cc]
        pids = {self.fl.f[k][1] for k in need}
        if len(pids) == 1:
            pid = next(iter(pids))
            if pid is not None:
                info = self.fl.providers[pid]
                fused = self.fused_cond(cc, info)
                if fused is not None:
                    return fused
        return CC_GENERIC[cc].format(**{k: self.flag(k) for k in need})

    def fused_cond(self, cc: str, info: tuple) -> str | None:
        if info[0] == "cmp":
            _, a, b, bits = info
            s = S[bits]
            return {
                "e": f"({a} == {b})", "ne": f"({a} != {b})", "b": f"({a} < {b})",
                "ae": f"({a} >= {b})", "be": f"({a} <= {b})", "a": f"({a} > {b})",
                "l": f"(({s}){a} < ({s}){b})", "ge": f"(({s}){a} >= ({s}){b})",
                "le": f"(({s}){a} <= ({s}){b})", "g": f"(({s}){a} > ({s}){b})",
            }.get(cc)
        if info[0] == "logic":
            _, r, bits = info
            s = S[bits]
            return {
                "e": f"({r} == 0)", "ne": f"({r} != 0)", "s": f"(({s}){r} < 0)",
                "ns": f"(({s}){r} >= 0)", "l": f"(({s}){r} < 0)", "ge": f"(({s}){r} >= 0)",
                "le": f"(({s}){r} <= 0)", "g": f"(({s}){r} > 0)", "b": "false", "ae": "true",
                "be": f"({r} == 0)", "a": f"({r} != 0)", "o": "false", "no": "true",
            }.get(cc)
        return None

    # ------------------------------------------------------------- emission

    def lift(self, name: str | None = None) -> str:
        """The function's C++, named `name` rather than its own (the
        original of a hand-written function, emit.py's `originals`)."""
        fn = self.fn
        name = name or self.mod.fname(fn.entry)
        framed = self.framed = bool(fn.resumes) or fn.entry in self.prog.return_frames
        if not framed:
            hdr = [f"// {fn.name}", f"void {name}(rc::Cpu& c) {{", "    RC_LOCALS;"]
        elif not fn.resumes:
            # Only returned from by rc::return_far.
            hdr = [f"// {fn.name}", f"void {name}_body(rc::Cpu& c, uint32_t) {{", "    RC_LOCALS;"]
        else:
            # Entered again at a resume point after a non-local jump, with the
            # registers the jumping code left in c (rc::run_resumable).
            hdr = [f"// {fn.name}", f"void {name}_body(rc::Cpu& c, uint32_t at) {{", "    RC_LOCALS;",
                   "    switch (at) { " + " ".join(f"case {hexu(r)}: goto L_{r:08x};" for r in fn.resumes) + " }"]
            for r in fn.resumes:
                if self.livein[r]:
                    self.warn(f"{r:08x}: resume point reads flags {', '.join(sorted(self.livein[r]))} (assumed false)")
        # A function of the heap is also the heap audit's (rc/audit.h).
        heap = self.mod.heap.get(fn.entry)
        audit_scope = (f"    const rc::audit::Scope audit_scope(c.esp, {hexu(fn.entry)}, true);"
                       + (f" const rc::audit::HeapScope heap_scope(c, rc::audit::HeapRole::{heap});"
                          if heap != "wrapper" else "") if heap else
                       f"    const rc::audit::Scope audit_scope(c.esp, {hexu(fn.entry)});")
        if self.mod.audit:
            # A body that a resume enters again keeps its call's scope, in
            # the wrapper below; the frames the resume left are dead. Before
            # the resume points' switch, which jumps past it.
            hdr.insert(3, "    rc::audit::freed(c.esp);" if framed else audit_scope)
        # A framed function counts its calls in its wrapper, which a resume
        # does not enter again.
        hit = self.mod.coverage_hit(fn.entry)
        if not framed:
            hdr[3:3] = hit
        if fn.entry in self.prog.flag_entry_funcs:
            # Reads flags its caller set before the call (published in c.rflags).
            hdr.append("    rc::split_eflags(c, c.rflags, cf, pf, zf, sf, of);")
        order = sorted(fn.blocks)
        body_start = len(self.out)
        for idx, va in enumerate(order):
            b = fn.blocks[va]
            nxt = order[idx + 1] if idx + 1 < len(order) else None
            self.out.append(f"L_{va:08x}: {{")
            self.fl.reset()
            self.tmp = 0
            try:
                self.lift_block(b, nxt)
            except LiftError as e:
                self.w("RC_SYNC_OUT;")
                self.w(f"rc::trap(c, {hexu(self.ins.ip if self.ins else va)}, \"lift error: {e}\");")
                self.warn(f"lift error at {self.ins.ip if self.ins else va:08x}: {e}")
            self.out.append("}")
        # Entry block is always first because it has the lowest address only
        # if nothing precedes it; jump to it explicitly to be safe.
        if order and order[0] != fn.entry:
            hdr.append(f"    goto L_{fn.entry:08x};")
        body = self.out[body_start:]
        tail = ["}", ""]
        if fn.resumes:
            frame_pointer = self.prog.has_frame_pointer(fn.entry)
            points = ", ".join(f"{{{hexu(r)}, {self.resume_depth(r, frame_pointer)}u}}" for r in fn.resumes)
            tail += [f"static const rc::ResumePoint {name}_resumes[] = {{{points}}};",
                     f"void {name}(rc::Cpu& c) {{", *hit, *([audit_scope] if self.mod.audit else []),
                     f"    rc::run_resumable(c, {name}_body, {name}_resumes, {len(fn.resumes)}u, "
                     f"{'true' if frame_pointer else 'false'});",
                     "}", ""]
        elif framed:
            tail += [f"void {name}(rc::Cpu& c) {{", *hit, *([audit_scope] if self.mod.audit else []),
                     f"    rc::run_resumable(c, {name}_body, nullptr, 0u, false);",
                     "}", ""]
        return "\n".join(hdr + body + tail)

    def resume_depth(self, va: int, frame_pointer: bool) -> int:
        """How far below the entry esp ebp (with a frame pointer) or else esp
        is at a resume point: what tells the running calls of the function
        apart (rc::ResumePoint). Without a frame pointer the point is a setjmp
        return, which longjmp enters with the esp after the call."""
        if frame_pointer:
            return 4
        depths = StackDepths(self.prog).block_depths(self.fn, va)
        if len(depths) != 1 or None in depths:
            raise RecompileError(f"{self.fn.entry:08x}: resume point {va:08x} in a function without a frame "
                                 f"pointer is at an unknown stack depth, which cannot tell its calls apart")
        return -depths.pop() & 0xFFFFFFFF

    def lift_block(self, b: Block, nxt: int | None):
        if not b.insns:
            self.w(f"rc::trap(c, {hexu(b.start)}, \"undecodable instruction\");")
            return
        last = b.insns[-1]
        for ins in b.insns[:-1]:
            self.ins = ins
            self.lift_insn(ins)
        self.ins = last
        self.lift_terminator(b, last, nxt)

    def goto(self, target: int) -> str:
        return f"goto L_{target:08x};"

    def end_block_flags(self, b: Block):
        self.materialize(sorted(self.liveout[b.start]), warn_unknown=True)

    def lift_terminator(self, b: Block, ins: Insn, nxt: int | None):
        k = b.kind
        mn = ins.mn
        i = ins.i
        if k not in ("fall", "trap", "noret"):  # those lift their last instruction with lift_insn
            self.audit_insn(ins, k in ("jmp", "jcc"))
        if k in ("fall", "trap", "noret"):
            # Last instruction is an ordinary one (or a call).
            if k == "trap" and (mn in TRAP_MNEMONICS or i.flow_control in (
                    ix.FlowControl.INTERRUPT, ix.FlowControl.EXCEPTION)):
                self.w("RC_SYNC_OUT;")
                self.w(f"rc::trap(c, {hexu(ins.ip)}, \"{mn}\");")
                return
            if k == "trap" and i.flow_control == ix.FlowControl.UNCONDITIONAL_BRANCH:
                self.w("RC_SYNC_OUT;")
                self.w(f"rc::trap(c, {hexu(ins.ip)}, \"jmp outside code\");")
                return
            self.lift_insn(ins)
            if k == "fall":
                self.end_block_flags(b)
                if b.succs and b.succs[0] != nxt:
                    self.w(self.goto(b.succs[0]))
            elif k == "trap":
                self.w("RC_SYNC_OUT;")
                self.w(f"rc::trap(c, {hexu(ins.next)}, \"execution fell off decoded code\");")
            elif k == "noret":
                self.w("RC_SYNC_OUT;")
                self.w(f"rc::trap(c, {hexu(ins.next)}, \"returned from noreturn call\");")
            return
        if k == "jmp":
            self.end_block_flags(b)
            if b.succs[0] != nxt:
                self.w(self.goto(b.succs[0]))
            return
        if k == "tail":
            self.publish_entry_flags(b.target)
            self.w("RC_SYNC_OUT;")
            self.w(f"{self.audit_calling()}{self.mod.callee(b.target)}(c);{self.audit_tail(ins, b.target)}")
            self.w("return;")
            return
        if k in ("jcc", "tailcc", "trapcc"):
            cexpr = self.branch_cond(ins)
            self.end_block_flags(b)
            if k == "jcc":
                self.w(f"if ({cexpr}) {self.goto(b.target)}")
            elif k == "tailcc":
                pub = self.publish_entry_flags(b.target, emit=False)
                self.w(f"if ({cexpr}) {{ {pub}RC_SYNC_OUT; {self.audit_calling()}{self.mod.callee(b.target)}(c);"
                       f"{self.audit_tail(ins, b.target)} return; }}")
            else:
                self.w(f"if ({cexpr}) {{ RC_SYNC_OUT; rc::trap(c, {hexu(ins.ip)}, \"branch outside code\"); }}")
            fall = ins.next
            if fall != nxt:
                self.w(self.goto(fall))
            return
        if k == "ret":
            n = i.immediate(0) if i.op_count else 0
            if self.fn.entry in self.prog.flag_return_funcs:
                self.materialize()
                self.w("c.rflags = rc::make_eflags(c, cf, pf, zf, sf, of);")
            self.w(f"esp += {4 + n}u;")
            if self.mod.audit:
                self.w("rc::audit::ret(esp);")
            self.w("RC_SYNC_OUT;")
            if (self.fn.entry, ins.ip) not in self.prog.far_rets:
                self.w("return;")
            elif self.framed:
                # c.frames is this call's own: popping its return address is
                # an ordinary return.
                self.w(f"if (esp - {4 + n}u != c.frames->entry_esp) rc::return_far(c, esp - {4 + n}u, "
                       f"{hexu(ins.ip)});")
                self.w("return;")
            else:
                self.w(f"rc::return_far(c, esp - {4 + n}u, {hexu(ins.ip)});")
            return
        if k == "jmpi":
            imp = self.import_slot(i)
            if imp is not None:
                self.w("RC_SYNC_OUT;")
                self.w(f"{self.audit_calling()}{self.audit_import(self.mod.import_call(imp))}"
                       f"{self.audit_returned(ins, True, 'c.esp')}")
                self.w("return;")
                return
            ea = self.load_ea(i)
            tv = self.t("jt")
            self.w(f"const uint32_t {tv} = {self.rd(i, 0, 32, ea)};")
            self.end_block_flags(b)
            if b.switch:
                self.w(f"switch ({tv}) {{")
                for t in dict.fromkeys(b.switch):
                    if t in self.fn.blocks:
                        self.w(f"case {hexu(t)}: {self.goto(t)}")
                self.w("default: break;")
                self.w("}")
            self.w("RC_SYNC_OUT;")
            self.w(f"{self.audit_calling()}rc::call_indirect(c, {tv});")
            self.w("return;")
            return
        raise LiftError(f"unknown terminator kind {k}")

    def publish_entry_flags(self, target: int, emit: bool = True) -> str:
        """Before entering a function that reads flags on entry: materialise
        the flags and publish them in c.rflags."""
        if target not in self.prog.flag_entry_funcs:
            return ""
        for k in sorted(self.prog.flag_entry_funcs[target]):
            if self.unknown(k):
                self.warn(f"{self.ins.ip:08x}: passes flag {k} to {target:08x} after call/div (assumed false)")
        self.materialize()
        line = "c.rflags = rc::make_eflags(c, cf, pf, zf, sf, of); "
        if emit:
            self.w(line.strip())
        return line

    def branch_cond(self, ins: Insn) -> str:
        mn = ins.mn
        if mn in JCC:
            return self.cond(CC_NAMES[ins.i.condition_code])
        if mn == "jecxz":
            return "(ecx == 0)"
        if mn == "jcxz":
            return "((uint16_t)ecx == 0)"
        if mn in ("loop", "loope", "loopne", "loopz", "loopnz"):
            self.w("ecx -= 1;")
            if mn == "loop":
                return "(ecx != 0)"
            if mn in ("loope", "loopz"):
                return f"(ecx != 0 && {self.flag('zf')})"
            return f"(ecx != 0 && !{self.flag('zf')})"
        raise LiftError(f"conditional branch {mn}")

    def import_slot(self, i: ix.Instruction):
        if i.op_kind(0) == OK.MEMORY and i.memory_base == R.NONE and i.memory_index == R.NONE \
                and i.memory_segment in (R.DS, R.NONE):
            return self.prog.iat.get(i.memory_displacement & 0xFFFFFFFF)
        return None

    # ---------------------------------------------------------- instructions

    def audit_insn(self, ins: Insn, local: bool = False):
        """The stack audit's hook before an instruction (rc/audit.h): its
        address and the register parts it reads, pushes and writes.
        `local` for one that goes on in the function, to the next or by a
        direct jump, which has no hook where it uses none of those parts, no
        memory and not esp: the hook would only note the address, which the
        audit reads only in the hooks of memory accesses, of esp's rises, of
        calls and returns and of reads of those parts, and the instruction
        of each of these has a hook of its own before it."""
        if self.mod.audit:
            rd, rp, wr = instruction_masks(ins)
            if local and not (rd | rp | wr) and ins.i.flow_control in (
                    ix.FlowControl.NEXT, ix.FlowControl.UNCONDITIONAL_BRANCH, ix.FlowControl.CONDITIONAL_BRANCH):
                info = _INFO.info(ins.i)
                if not info.used_memory() and all(u.register not in (R.ESP, R.SP) for u in info.used_registers()):
                    return
            merges = mergeable(ins, rd) | mergeable(ins, rp)
            if merges & POISONABLE:
                # The poison option's (rc/audit.h), before the instruction reads.
                self.w(f"rc::audit::poison({hexu(ins.ip)}, eax, ecx, edx, {merges:#x});")
            if not (rd | rp | wr):
                # Only the address, which is a store (rc::audit::at).
                self.w(f"rc::audit::at({hexu(ins.ip)});")
                return
            self.w(f"rc::audit::insn({hexu(ins.ip)}, {rd:#x}, {rp:#x}, {wr:#x}, {kept(ins, rd, wr):#x}, "
                   f"{merges:#x});")

    def audit_calling(self) -> str:
        return "rc::audit::calling(); " if self.mod.audit else ""

    def audit_import(self, call: str) -> str:
        """An import call, which writes guest memory past the audit's hooks
        (rc::audit::HostCall)."""
        return f"{{ const rc::audit::HostCall host(c.esp); {call}; }}" if self.mod.audit else f"{call};"

    def audit_returned(self, ins: Insn, host: bool, esp: str = "esp") -> str:
        """After a call returns: what the callee left below esp is dead, and
        `host` for a callee whose writes to the registers the audit does not
        see (an import, a hand-written function)."""
        if not self.mod.audit:
            return ""
        return f" rc::audit::returned({esp}, {hexu(ins.ip)}, {'true' if host else 'false'});"

    def audit_tail(self, ins: Insn, target: int) -> str:
        """After a tail call of a hand-written function: as audit_returned.
        A recompiled target tells the audit itself, and the caller's call site
        notes what it keeps."""
        return self.audit_returned(ins, True, "c.esp") if target in self.mod.hand_written else ""

    def lift_insn(self, ins: Insn):
        i = ins.i
        mn = ins.mn
        self.w(f"// {ins.ip:08x} {i}")
        self.audit_insn(ins, True)
        h = self.lift_insn_body(ins)
        if self.mod.audit and mn not in LOWERS_ESP and any(
                u.register == R.ESP and u.access in (ix.OpAccess.WRITE, ix.OpAccess.READ_WRITE)
                for u in _INFO.info(i).used_registers()):
            self.w("rc::audit::freed(esp);")
        return h

    def lift_insn_body(self, ins: Insn):
        i = ins.i
        mn = ins.mn
        if i.has_lock_prefix and mn not in ("xadd", "cmpxchg", "inc", "dec", "add", "sub", "or",
                                            "and", "xor", "xchg", "bts", "btr", "btc", "neg", "not"):
            raise LiftError(f"lock prefix on {mn}")
        if mn in TRAP_MNEMONICS:
            self.w("RC_SYNC_OUT;")
            self.w(f"rc::trap(c, {hexu(ins.ip)}, \"{mn}\");")
            return
        h = getattr(self, "op_" + mn, None)
        if h is None:
            if mn.startswith("f"):
                return self.x87(ins)
            if mn.startswith("set"):
                return self.op_setcc(ins)
            if mn.startswith("cmov"):
                return self.op_cmovcc(ins)
            if i.is_string_instruction:
                return self.string_op(ins)
            raise LiftError(f"unsupported instruction {mn}")
        h(ins)

    # -- data movement

    def op_mov(self, ins):
        i = ins.i
        bits = self.op_bits(i, 0)
        if i.op_kind(0) == OK.REGISTER and i.op_register(0) in SEGREG:
            return self.w("/* mov to segment register ignored */")
        ea = self.load_ea(i)
        self.w(self.wr(i, 0, bits, ea, self.rd(i, 1, bits, ea)))

    def op_movzx(self, ins):
        i = ins.i
        ea = self.load_ea(i)
        sb = self.op_bits(i, 1)
        self.w(self.wr(i, 0, self.op_bits(i, 0), ea, f"(uint32_t){self.rd(i, 1, sb, ea)}"))

    def op_movsx(self, ins):
        i = ins.i
        ea = self.load_ea(i)
        sb = self.op_bits(i, 1)
        self.w(self.wr(i, 0, self.op_bits(i, 0), ea, f"(uint32_t)(int32_t)({S[sb]}){self.rd(i, 1, sb, ea)}"))

    def op_lea(self, ins):
        i = ins.i
        e = self.ea_expr(i, with_seg=False)
        self.w(self.reg_write(i.op_register(0), e))

    def op_xchg(self, ins):
        i = ins.i
        bits = self.op_bits(i, 0)
        if i.op_kind(0) == OK.REGISTER and i.op_kind(1) == OK.REGISTER:
            if i.op_register(0) == i.op_register(1):
                return
            a, b = self.t("x"), self.t("x")
            self.w(f"const {U[bits]} {a} = {self.rd(i, 0, bits, None)};")
            self.w(f"const {U[bits]} {b} = {self.rd(i, 1, bits, None)};")
            self.w(self.wr(i, 0, bits, None, b))
            self.w(self.wr(i, 1, bits, None, a))
            return
        ea = self.load_ea(i)
        rk = 1 if i.op_kind(0) == OK.MEMORY else 0
        old = self.t("x")
        self.w(f"const {U[bits]} {old} = rc::atomic_xchg{bits}(m, {ea}, {self.rd(i, rk, bits, None)});")
        self.w(self.wr(i, rk, bits, None, old))

    def op_bswap(self, ins):
        i = ins.i
        n = REG32[i.op_register(0)]
        self.w(f"{n} = __builtin_bswap32({n});")

    def op_cbw(self, ins):
        self.w("eax = (eax & 0xFFFF0000u) | (uint16_t)(int16_t)(int8_t)eax;")

    def op_cwde(self, ins):
        self.w("eax = (uint32_t)(int32_t)(int16_t)eax;")

    def op_cwd(self, ins):
        self.w("edx = (edx & 0xFFFF0000u) | (((int16_t)eax < 0) ? 0xFFFFu : 0u);")

    def op_cdq(self, ins):
        self.w("edx = (uint32_t)((int32_t)eax >> 31);")

    def op_xlatb(self, ins):
        self.w("eax = (eax & 0xFFFFFF00u) | rd8(m, (uint32_t)(ebx + (uint8_t)eax));")

    op_xlat = op_xlatb

    def op_nop(self, ins):
        pass

    def op_wait(self, ins):
        pass

    op_fwait = op_wait
    op_pause = op_nop

    # -- stack

    def push_expr(self, val: str, bits: int = 32):
        v = self.t("p")
        self.w(f"const {U[bits]} {v} = {val};")
        self.w(f"esp -= {bits // 8}u;")
        self.w(f"wr{bits}(m, esp, {v});")

    def op_push(self, ins):
        i = ins.i
        kind = i.op_kind(0)
        if kind == OK.REGISTER and i.op_register(0) in SEGREG:
            return self.push_expr(hexu(SEGREG[i.op_register(0)]))
        if kind in (OK.IMMEDIATE8TO32, OK.IMMEDIATE32):
            return self.push_expr(hexu(i.immediate(0)))
        if kind in (OK.IMMEDIATE16, OK.IMMEDIATE8TO16):
            return self.push_expr(f"(uint16_t){hexu(i.immediate(0) & 0xFFFF)}", 16)
        bits = self.op_bits(i, 0)
        ea = self.load_ea(i)
        self.push_expr(self.rd(i, 0, bits, ea), bits)
        if self.mod.audit and kind == OK.REGISTER and i.op_register(0) in AUDIT_PARTS:
            self.w(f"rc::audit::pushed(esp, {AUDIT_PARTS[i.op_register(0)]:#x});")

    def op_pop(self, ins):
        i = ins.i
        if i.op_kind(0) == OK.REGISTER and i.op_register(0) in SEGREG:
            self.w("esp += 4u; /* pop segment register ignored */")
            return
        if self.mod.audit and i.op_kind(0) == OK.REGISTER and i.op_register(0) in AUDIT_PARTS:
            self.w(f"rc::audit::pop(esp, {AUDIT_PARTS[i.op_register(0)]:#x});")
        bits = self.op_bits(i, 0)
        v = self.t("p")
        self.w(f"const {U[bits]} {v} = rd{bits}(m, esp);")
        self.w(f"esp += {bits // 8}u;")
        # The destination address is computed after esp is incremented.
        ea = self.load_ea(i)
        self.w(self.wr(i, 0, bits, ea, v))

    def op_pushad(self, ins):
        self.w("{ const uint32_t s = esp; esp -= 32u; wr32(m, esp + 28u, eax); wr32(m, esp + 24u, ecx);"
               " wr32(m, esp + 20u, edx); wr32(m, esp + 16u, ebx); wr32(m, esp + 12u, s);"
               " wr32(m, esp + 8u, ebp); wr32(m, esp + 4u, esi); wr32(m, esp, edi); }")

    def op_popad(self, ins):
        self.w("edi = rd32(m, esp); esi = rd32(m, esp + 4u); ebp = rd32(m, esp + 8u);"
               " ebx = rd32(m, esp + 16u); edx = rd32(m, esp + 20u); ecx = rd32(m, esp + 24u);"
               " eax = rd32(m, esp + 28u); esp += 32u;")

    def op_pushfd(self, ins):
        self.materialize()
        self.push_expr("rc::make_eflags(c, cf, pf, zf, sf, of)")

    def op_pushf(self, ins):
        self.materialize()
        self.push_expr("(uint16_t)rc::make_eflags(c, cf, pf, zf, sf, of)", 16)

    def op_popfd(self, ins):
        self.w("rc::split_eflags(c, rd32(m, esp), cf, pf, zf, sf, of); esp += 4u;")
        self.fl.reset()

    def op_popf(self, ins):
        self.w("rc::split_eflags(c, (rc::make_eflags(c, cf, pf, zf, sf, of) & 0xFFFF0000u) | rd16(m, esp), cf, pf, zf, sf, of); esp += 2u;")
        self.fl.reset()

    def op_leave(self, ins):
        self.w("esp = ebp; ebp = rd32(m, esp); esp += 4u;")

    def op_enter(self, ins):
        i = ins.i
        size = i.immediate(0) & 0xFFFF
        level = i.immediate(1) & 31
        if level != 0:
            raise LiftError("enter with nesting level")
        self.w(f"esp -= 4u; wr32(m, esp, ebp); ebp = esp; esp -= {size}u;")

    # -- calls

    def op_call(self, ins):
        i = ins.i
        ret = hexu(ins.next)
        if i.op_kind(0) == OK.NEAR_BRANCH32:
            t = i.near_branch_target
            if t not in self.prog.functions:
                self.warn(f"{ins.ip:08x}: call to unknown target {t:08x}")
                self.w("RC_SYNC_OUT;")
                self.w(f"rc::trap(c, {hexu(ins.ip)}, \"call to unknown target {t:08x}\");")
                return
            self.publish_entry_flags(t)
            self.w(f"esp -= 4u; wr32(m, esp, {ret}); RC_SYNC_OUT; {self.audit_calling()}{self.mod.callee(t)}(c); "
                   f"RC_SYNC_IN;{self.audit_returned(ins, t in self.mod.hand_written)}")
            if ins.ip in self.prog.flag_call_sites:
                # The callee returns a result in the flags (hand-written CRT code).
                self.w("rc::split_eflags(c, c.rflags, cf, pf, zf, sf, of);")
                self.fl.reset()
                return
        else:
            imp = self.import_slot(i)
            if imp is not None:
                self.w(f"esp -= 4u; wr32(m, esp, {ret}); RC_SYNC_OUT; {self.audit_calling()}"
                       f"{self.audit_import(self.mod.import_call(imp))} RC_SYNC_IN;{self.audit_returned(ins, True)}")
            else:
                ea = self.load_ea(i)
                tv = self.t("ct")
                self.w(f"const uint32_t {tv} = {self.rd(i, 0, 32, ea)};")
                # A host function that the call reaches tells the audit itself
                # (rc::call_indirect).
                self.w(f"esp -= 4u; wr32(m, esp, {ret}); RC_SYNC_OUT; {self.audit_calling()}"
                       f"rc::call_indirect(c, {tv}); RC_SYNC_IN;{self.audit_returned(ins, False)}")
        self.clobber_flags()

    # -- ALU

    def binop_setup(self, ins, rmw: str | None = None):
        """Operands of a two-operand instruction. For a locked read-modify-write
        (rmw names the atomic operation) the destination value is the one
        the atomic update fetched, so the flags describe that update."""
        i = ins.i
        bits = self.op_bits(i, 0)
        ea = self.load_ea(i)
        a, b, r = self.t("a"), self.t("b"), self.t("r")
        if rmw and self.atomic_ok(ins):
            self.w(f"const {U[bits]} {b} = {self.rd(i, 1, bits, ea)};")
            self.w(f"const {U[bits]} {a} = rc::atomic_fetch_{rmw}{bits}(m, {ea}, {b});")
        else:
            self.w(f"const {U[bits]} {a} = {self.rd(i, 0, bits, ea)};")
            self.w(f"const {U[bits]} {b} = {self.rd(i, 1, bits, ea)};")
        return i, bits, ea, a, b, r

    def atomic_ok(self, ins):
        if ins.i.has_lock_prefix and ins.i.op_kind(0) == OK.MEMORY:
            return True
        return False

    def op_add(self, ins):
        i, bits, ea, a, b, r = self.binop_setup(ins, "add")
        self.w(f"const {U[bits]} {r} = ({U[bits]})({a} + {b});")
        self.store_result(ins, bits, ea, r)
        self.set_flags(("add",), cf=f"({r} < {a})", of=f"rc::ofa({a}, {b}, {r})", **self.szp(r))

    def op_sub(self, ins):
        i, bits, ea, a, b, r = self.binop_setup(ins, "sub")
        self.w(f"const {U[bits]} {r} = ({U[bits]})({a} - {b});")
        self.store_result(ins, bits, ea, r)
        self.set_flags(("cmp", a, b, bits), cf=f"({a} < {b})", of=f"rc::ofs({a}, {b}, {r})", **self.szp(r))

    def op_cmp(self, ins):
        i, bits, ea, a, b, r = self.binop_setup(ins)
        self.w(f"const {U[bits]} {r} = ({U[bits]})({a} - {b});")
        self.set_flags(("cmp", a, b, bits), cf=f"({a} < {b})", of=f"rc::ofs({a}, {b}, {r})", **self.szp(r))

    def logic(self, ins, op: str, store: bool):
        i, bits, ea, a, b, r = self.binop_setup(ins, {"&": "and", "|": "or", "^": "xor"}[op] if store else None)
        self.w(f"const {U[bits]} {r} = ({U[bits]})({a} {op} {b});")
        if store:
            self.store_result(ins, bits, ea, r)
        self.set_flags(("logic", r, bits), cf="false", of="false", **self.szp(r))

    def op_and(self, ins):
        self.logic(ins, "&", True)

    def op_or(self, ins):
        self.logic(ins, "|", True)

    def op_xor(self, ins):
        i = ins.i
        if i.op_kind(0) == OK.REGISTER and i.op_kind(1) == OK.REGISTER and i.op_register(0) == i.op_register(1):
            bits = self.op_bits(i, 0)
            self.w(self.wr(i, 0, bits, None, "0"))
            r = f"({U[bits]})0"
            self.set_flags(("logic", r, bits), cf="false", of="false", zf="true", sf="false", pf="true")
            return
        self.logic(ins, "^", True)

    def op_test(self, ins):
        self.logic(ins, "&", False)

    def store_result(self, ins, bits, ea, r):
        if not self.atomic_ok(ins):  # a locked update has already been stored
            self.w(self.wr(ins.i, 0, bits, ea, r))

    def op_adc(self, ins):
        cin = self.flag("cf")
        i, bits, ea, a, b, r = self.binop_setup(ins)
        ci = self.t("ci")
        self.w(f"const bool {ci} = {cin};")
        self.w(f"const {U[bits]} {r} = ({U[bits]})({a} + {b} + {ci});")
        self.w(self.wr(i, 0, bits, ea, r))
        self.set_flags(("add",), cf=f"rc::cf_adc({a}, {b}, {ci})", of=f"rc::ofa({a}, {b}, {r})", **self.szp(r))

    def op_sbb(self, ins):
        cin = self.flag("cf")
        i, bits, ea, a, b, r = self.binop_setup(ins)
        ci = self.t("ci")
        self.w(f"const bool {ci} = {cin};")
        self.w(f"const {U[bits]} {r} = ({U[bits]})({a} - {b} - {ci});")
        self.w(self.wr(i, 0, bits, ea, r))
        self.set_flags(("sbb",), cf=f"rc::cf_sbb({a}, {b}, {ci})", of=f"rc::ofs({a}, {b}, {r})", **self.szp(r))

    def unop_setup(self, ins, rmw: str | None = None):
        i = ins.i
        bits = self.op_bits(i, 0)
        ea = self.load_ea(i)
        a, r = self.t("a"), self.t("r")
        if rmw and self.atomic_ok(ins):
            self.w(f"const {U[bits]} {a} = rc::atomic_fetch_{rmw}{bits}(m, {ea}, 1);")
        else:
            self.w(f"const {U[bits]} {a} = {self.rd(i, 0, bits, ea)};")
        return i, bits, ea, a, r

    def op_inc(self, ins):
        i, bits, ea, a, r = self.unop_setup(ins, "add")
        self.w(f"const {U[bits]} {r} = ({U[bits]})({a} + 1);")
        self.store_result(ins, bits, ea, r)
        self.set_flags(("inc",), of=f"({r} == {hexu(SIGN[bits])})", **self.szp(r))

    def op_dec(self, ins):
        i, bits, ea, a, r = self.unop_setup(ins, "sub")
        self.w(f"const {U[bits]} {r} = ({U[bits]})({a} - 1);")
        self.store_result(ins, bits, ea, r)
        self.set_flags(("dec",), of=f"({a} == {hexu(SIGN[bits])})", **self.szp(r))

    def op_neg(self, ins):
        i, bits, ea, a, r = self.unop_setup(ins)
        if ins.i.has_lock_prefix:
            raise LiftError("lock neg")
        self.w(f"const {U[bits]} {r} = ({U[bits]})(0 - {a});")
        self.w(self.wr(i, 0, bits, ea, r))
        self.set_flags(("neg",), cf=f"({a} != 0)", of=f"({a} == {hexu(SIGN[bits])})", **self.szp(r))

    def op_not(self, ins):
        i, bits, ea, a, r = self.unop_setup(ins)
        if ins.i.has_lock_prefix:
            raise LiftError("lock not")
        self.w(self.wr(i, 0, bits, ea, f"~{a}"))

    # -- multiply / divide

    def op_mul(self, ins):
        i = ins.i
        bits = self.op_bits(i, 0)
        ea = self.load_ea(i)
        src = self.rd(i, 0, bits, ea)
        p = self.t("q")
        if bits == 8:
            self.w(f"const uint16_t {p} = (uint16_t)((uint8_t)eax * {src});")
            self.w(f"eax = (eax & 0xFFFF0000u) | {p};")
            hi = f"({p} >> 8)"
            lo = f"(uint8_t){p}"
        elif bits == 16:
            self.w(f"const uint32_t {p} = (uint32_t)(uint16_t)eax * {src};")
            self.w(f"eax = (eax & 0xFFFF0000u) | (uint16_t){p}; edx = (edx & 0xFFFF0000u) | ({p} >> 16);")
            hi = f"({p} >> 16)"
            lo = f"(uint16_t){p}"
        else:
            self.w(f"const uint64_t {p} = (uint64_t)eax * {src};")
            self.w(f"eax = (uint32_t){p}; edx = (uint32_t)({p} >> 32);")
            hi = f"(uint32_t)({p} >> 32)"
            lo = f"(uint32_t){p}"
        ov = f"({hi} != 0)"
        self.set_flags(("mul",), cf=ov, of=ov, **self.szp(lo))

    def op_imul(self, ins):
        i = ins.i
        n = i.op_count
        if n == 1:
            bits = self.op_bits(i, 0)
            ea = self.load_ea(i)
            src = self.rd(i, 0, bits, ea)
            p = self.t("q")
            if bits == 8:
                self.w(f"const int16_t {p} = (int16_t)((int8_t)eax * (int8_t){src});")
                self.w(f"eax = (eax & 0xFFFF0000u) | (uint16_t){p};")
                ov = f"({p} != (int8_t){p})"
                lo = f"(uint8_t){p}"
            elif bits == 16:
                self.w(f"const int32_t {p} = (int32_t)(int16_t)eax * (int16_t){src};")
                self.w(f"eax = (eax & 0xFFFF0000u) | (uint16_t){p}; edx = (edx & 0xFFFF0000u) | (uint16_t)((uint32_t){p} >> 16);")
                ov = f"({p} != (int16_t){p})"
                lo = f"(uint16_t){p}"
            else:
                self.w(f"const int64_t {p} = (int64_t)(int32_t)eax * (int32_t){src};")
                self.w(f"eax = (uint32_t){p}; edx = (uint32_t)((uint64_t){p} >> 32);")
                ov = f"({p} != (int32_t){p})"
                lo = f"(uint32_t){p}"
            self.set_flags(("mul",), cf=ov, of=ov, **self.szp(lo))
            return
        bits = self.op_bits(i, 0)
        ea = self.load_ea(i)
        if n == 2:
            x, y = self.rd(i, 0, bits, ea), self.rd(i, 1, bits, ea)
        else:
            x, y = self.rd(i, 1, bits, ea), self.rd(i, 2, bits, ea)
        p = self.t("q")
        self.w(f"const int64_t {p} = (int64_t)({S[bits]}){x} * (int64_t)({S[bits]}){y};")
        self.w(self.wr(i, 0, bits, ea, f"({U[bits]}){p}"))
        ov = f"({p} != ({S[bits]}){p})"
        self.set_flags(("mul",), cf=ov, of=ov, **self.szp(f"({U[bits]}){p}"))

    def op_div(self, ins):
        self.divide(ins, signed=False)

    def op_idiv(self, ins):
        self.divide(ins, signed=True)

    def divide(self, ins, signed: bool):
        i = ins.i
        bits = self.op_bits(i, 0)
        ea = self.load_ea(i)
        d = self.t("d")
        fn = f"rc::{'idiv' if signed else 'div'}{bits}"
        self.w(f"const {U[bits]} {d} = {self.rd(i, 0, bits, ea)};")
        self.w(f"if (!{fn}(eax, edx, {d})) {{ RC_SYNC_OUT; rc::trap(c, {hexu(ins.ip)}, \"divide error\"); }}")
        # Flags are undefined after div; leave them as "unknown".
        self.set_flags(("unknown",), **{k: "false" for k in FLAGS})

    # -- shifts and rotates

    def shift_count(self, i, k):
        kind = i.op_kind(k)
        if kind == OK.REGISTER:
            return None, f"((uint8_t)ecx & 31u)"
        return (i.immediate(k) & 31), None

    def op_shl(self, ins):
        self.shift(ins, "shl")

    op_sal = op_shl

    def op_shr(self, ins):
        self.shift(ins, "shr")

    def op_sar(self, ins):
        self.shift(ins, "sar")

    def shift(self, ins, op):
        i = ins.i
        bits = self.op_bits(i, 0)
        n, nexpr = self.shift_count(i, 1)
        if n == 0:
            return  # count 0: no effect on operand or flags
        ea = self.load_ea(i)
        a = self.t("a")
        self.w(f"const {U[bits]} {a} = {self.rd(i, 0, bits, ea)};")
        if n is not None:
            r = self.t("r")
            cf, of = self.shift_flags(op, bits, a, r, str(n), n)
            self.w(f"const {U[bits]} {r} = {self.shift_expr(op, bits, a, str(n))};")
            self.w(self.wr(i, 0, bits, ea, r))
            self.set_flags(("shift",), cf=cf, of=of, **self.szp(r))
            return
        # Variable count: flags only change when the count is non-zero.
        self.materialize()
        cnt, r = self.t("n"), self.t("r")
        self.w(f"const uint32_t {cnt} = {nexpr};")
        self.w(f"if ({cnt}) {{")
        cf, of = self.shift_flags(op, bits, a, r, cnt, None)
        self.w(f"    const {U[bits]} {r} = {self.shift_expr(op, bits, a, cnt)};")
        self.w("    " + self.wr(i, 0, bits, ea, r))
        self.w(f"    cf = {cf}; of = {of}; zf = ({r} == 0); sf = rc::sgn({r}); pf = rc::par({r});")
        self.w("}")
        self.fl.reset()

    def shift_expr(self, op, bits, a, n):
        if op == "shl":
            return f"({U[bits]})((uint32_t){a} << {n})"
        if op == "shr":
            return f"({U[bits]})((uint32_t){a} >> {n})"
        return f"({U[bits]})((int32_t)({S[bits]}){a} >> {n})"

    def shift_flags(self, op, bits, a, r, n, nconst):
        # Shifts by >= operand width (possible for 8/16-bit operands).
        if op == "shl":
            cf = f"rc::shl_cf<{bits}>({a}, {n})"
            of = f"(rc::sgn({r}) != rc::shl_cf<{bits}>({a}, {n}))"
            return cf, of
        if op == "shr":
            cf = f"rc::shr_cf<{bits}>({a}, {n})"
            of = f"rc::sgn({a})"
            return cf, of
        cf = f"rc::sar_cf<{bits}>({a}, {n})"
        return cf, "false"

    def op_rol(self, ins):
        self.rotate(ins, "rol")

    def op_ror(self, ins):
        self.rotate(ins, "ror")

    def op_rcl(self, ins):
        self.rotate(ins, "rcl")

    def op_rcr(self, ins):
        self.rotate(ins, "rcr")

    def rotate(self, ins, op):
        i = ins.i
        bits = self.op_bits(i, 0)
        n, nexpr = self.shift_count(i, 1)
        if n == 0:
            return
        self.materialize()
        ea = self.load_ea(i)
        a = self.t("a")
        self.w(f"{U[bits]} {a} = {self.rd(i, 0, bits, ea)};")
        cnt = str(n) if n is not None else nexpr
        self.w(f"if (rc::{op}<{bits}>({a}, {cnt}, cf, of)) {{ {self.wr(i, 0, bits, ea, a)} }}")
        self.fl.reset()

    def op_shld(self, ins):
        self.double_shift(ins, "shld")

    def op_shrd(self, ins):
        self.double_shift(ins, "shrd")

    def double_shift(self, ins, op):
        i = ins.i
        bits = self.op_bits(i, 0)
        if bits != 32:
            raise LiftError(f"{op} {bits}-bit")
        n, nexpr = self.shift_count(i, 2)
        if n == 0:
            return
        self.materialize()
        ea = self.load_ea(i)
        a = self.t("a")
        self.w(f"uint32_t {a} = {self.rd(i, 0, 32, ea)};")
        cnt = str(n) if n is not None else nexpr
        self.w(f"if (rc::{op}({a}, {self.rd(i, 1, 32, None)}, {cnt}, cf, of, zf, sf, pf)) {{ {self.wr(i, 0, 32, ea, a)} }}")
        self.fl.reset()

    # -- bit operations

    def bit_op(self, ins, op):
        i = ins.i
        bits = self.op_bits(i, 0)
        ea = self.load_ea(i)
        if ins.i.has_lock_prefix:
            raise LiftError(f"lock {op}")
        if i.op_kind(1) == OK.REGISTER and i.op_kind(0) == OK.MEMORY:
            # Bit offset may address memory outside the operand.
            off = self.t("bo")
            self.w(f"const int32_t {off} = ({S[bits]}){self.rd(i, 1, bits, None)};")
            addr = self.t("ba")
            self.w(f"const uint32_t {addr} = (uint32_t)({ea} + (uint32_t)(({off} >> {5 if bits == 32 else 4}) * {bits // 8}));")
            bit = f"((uint32_t){off} & {bits - 1}u)"
            val = f"rd{bits}(m, {addr})"
            store = lambda e: f"wr{bits}(m, {addr}, ({U[bits]})({e}));"
        else:
            if i.op_kind(1) == OK.REGISTER:
                bit = f"((uint32_t){self.rd(i, 1, bits, None)} & {bits - 1}u)"
            else:
                bit = f"{i.immediate(1) & (bits - 1)}u"
            val = self.rd(i, 0, bits, ea)
            store = lambda e: self.wr(i, 0, bits, ea, e)
        v, b = self.t("v"), self.t("bit")
        self.w(f"const {U[bits]} {v} = {val};")
        self.w(f"const uint32_t {b} = {bit};")
        if op == "bts":
            self.w(store(f"{v} | (1u << {b})"))
        elif op == "btr":
            self.w(store(f"{v} & ~(1u << {b})"))
        elif op == "btc":
            self.w(store(f"{v} ^ (1u << {b})"))
        self.set_flags(("bt",), cf=f"((({v} >> {b}) & 1u) != 0)")

    def op_bt(self, ins):
        self.bit_op(ins, "bt")

    def op_bts(self, ins):
        self.bit_op(ins, "bts")

    def op_btr(self, ins):
        self.bit_op(ins, "btr")

    def op_btc(self, ins):
        self.bit_op(ins, "btc")

    def op_bsf(self, ins):
        self.bit_scan(ins, "ctz")

    def op_bsr(self, ins):
        self.bit_scan(ins, "bsr")

    def bit_scan(self, ins, kind):
        i = ins.i
        bits = self.op_bits(i, 0)
        ea = self.load_ea(i)
        s = self.t("s")
        self.w(f"const uint32_t {s} = {self.rd(i, 1, bits, ea)};")
        e = f"__builtin_ctz({s})" if kind == "ctz" else f"(31 - __builtin_clz({s}))"
        self.w(f"if ({s}) {{ {self.wr(i, 0, bits, ea, e)} }}")
        self.set_flags(("bsf",), zf=f"({s} == 0)")

    # -- conditional data

    def op_setcc(self, ins):
        i = ins.i
        cc = CC_NAMES[i.condition_code]
        e = self.cond(cc)
        ea = self.load_ea(i)
        self.w(self.wr(i, 0, 8, ea, f"({e}) ? 1 : 0"))

    def op_cmovcc(self, ins):
        i = ins.i
        cc = CC_NAMES[i.condition_code]
        e = self.cond(cc)
        bits = self.op_bits(i, 0)
        ea = self.load_ea(i)
        v = self.t("v")
        self.w(f"const {U[bits]} {v} = {self.rd(i, 1, bits, ea)};")
        self.w(f"if ({e}) {{ {self.wr(i, 0, bits, ea, v)} }}")

    # -- atomics

    def op_xadd(self, ins):
        i = ins.i
        bits = self.op_bits(i, 0)
        ea = self.load_ea(i)
        a, b, r = self.t("a"), self.t("b"), self.t("r")
        self.w(f"const {U[bits]} {b} = {self.rd(i, 1, bits, None)};")
        if i.op_kind(0) == OK.MEMORY:
            self.w(f"const {U[bits]} {a} = rc::atomic_fetch_add{bits}(m, {ea}, {b});")
        else:
            self.w(f"const {U[bits]} {a} = {self.rd(i, 0, bits, None)};")
        self.w(f"const {U[bits]} {r} = ({U[bits]})({a} + {b});")
        # Source first: with the same register as both operands the sum wins.
        self.w(self.wr(i, 1, bits, None, a))
        if i.op_kind(0) != OK.MEMORY:
            self.w(self.wr(i, 0, bits, None, r))
        self.set_flags(("add",), cf=f"({r} < {a})", of=f"rc::ofa({a}, {b}, {r})", **self.szp(r))

    def op_cmpxchg(self, ins):
        i = ins.i
        bits = self.op_bits(i, 0)
        ea = self.load_ea(i)
        acc = {8: "(uint8_t)eax", 16: "(uint16_t)eax", 32: "eax"}[bits]
        a, b, r, old = self.t("a"), self.t("b"), self.t("r"), self.t("o")
        self.w(f"const {U[bits]} {a} = {acc};")
        self.w(f"const {U[bits]} {b} = {self.rd(i, 1, bits, None)};")
        if i.op_kind(0) == OK.MEMORY:
            self.w(f"const {U[bits]} {old} = rc::atomic_cmpxchg{bits}(m, {ea}, {a}, {b});")
        else:
            self.w(f"const {U[bits]} {old} = {self.rd(i, 0, bits, None)};")
            self.w(f"if ({old} == {a}) {{ {self.wr(i, 0, bits, None, b)} }}")
        self.w(f"if ({old} != {a}) {{ {self.reg_write({8: R.AL, 16: R.AX, 32: R.EAX}[bits], old)} }}")
        self.w(f"const {U[bits]} {r} = ({U[bits]})({a} - {old});")
        self.set_flags(("cmp", a, old, bits), cf=f"({a} < {old})", of=f"rc::ofs({a}, {old}, {r})", **self.szp(r))

    # -- flag manipulation

    def op_clc(self, ins):
        self.set_flags(("other",), cf="false")

    def op_stc(self, ins):
        self.set_flags(("other",), cf="true")

    def op_cmc(self, ins):
        v = self.t("v")
        self.w(f"const bool {v} = !{self.flag('cf')};")
        self.set_flags(("other",), cf=v)

    def op_cld(self, ins):
        self.w("c.df = 0;")

    def op_std(self, ins):
        self.w("c.df = 1;")

    def op_lahf(self, ins):
        f = {k: self.flag(k) for k in FLAGS}
        self.w(f"eax = (eax & 0xFFFF00FFu) | ((uint32_t)(({f['sf']} ? 0x80u : 0u) | ({f['zf']} ? 0x40u : 0u)"
               f" | ({f['pf']} ? 0x04u : 0u) | 0x02u | ({f['cf']} ? 0x01u : 0u)) << 8);")

    def op_sahf(self, ins):
        v = self.t("ah")
        self.w(f"const uint32_t {v} = (eax >> 8) & 0xFFu;")
        self.set_flags(("other",), sf=f"(({v} & 0x80u) != 0)", zf=f"(({v} & 0x40u) != 0)",
                       pf=f"(({v} & 0x04u) != 0)", cf=f"(({v} & 0x01u) != 0)")

    # -- misc system

    def op_cpuid(self, ins):
        self.w("rc::cpuid(eax, ebx, ecx, edx);")

    def op_rdtsc(self, ins):
        self.w("rc::rdtsc(eax, edx);")

    # -- SSE: the bitwise operations the CPU-info library probes for SSE2 support with, and movdqu

    def sse_bitwise(self, ins, op: str, invert_dst: bool = False):
        i = ins.i
        if i.op_kind(0) != OK.REGISTER:
            raise LiftError(f"{ins.mn} to memory")
        d = i.op_register(0) - R.XMM0
        if not 0 <= d < 8:
            raise LiftError(f"{ins.mn} register")
        if i.op_kind(1) == OK.REGISTER:
            s = i.op_register(1) - R.XMM0
            src = [f"c.xmm[{s}][0]", f"c.xmm[{s}][1]"]
        else:
            ea = self.load_ea(i)
            src = [f"rd64(m, {ea})", f"rd64(m, {ea} + 8u)"]
        for k in range(2):
            dst = f"c.xmm[{d}][{k}]"
            lhs = f"~{dst}" if invert_dst else dst
            self.w(f"{dst} = {lhs} {op} {src[k]};")

    def op_xorps(self, ins):
        self.sse_bitwise(ins, "^")

    op_xorpd = op_xorps

    def op_orps(self, ins):
        self.sse_bitwise(ins, "|")

    op_orpd = op_orps

    def op_andps(self, ins):
        self.sse_bitwise(ins, "&")

    op_andpd = op_andps

    def op_andnps(self, ins):
        self.sse_bitwise(ins, "&", invert_dst=True)

    op_andnpd = op_andnps

    def op_movdqu(self, ins):
        # GOG's exe copies palettes 16 bytes at a time once the CPU-info
        # library's probe finds SSE2.
        i = ins.i
        regs = [i.op_register(k) - R.XMM0 if i.op_kind(k) == OK.REGISTER else None for k in range(2)]
        if any(r is not None and not 0 <= r < 8 for r in regs):
            raise LiftError(f"{ins.mn} register")
        d, s = regs
        if d is not None and s is not None:
            self.w(f"c.xmm[{d}][0] = c.xmm[{s}][0]; c.xmm[{d}][1] = c.xmm[{s}][1];")
        elif d is not None:
            ea = self.load_ea(i)
            self.w(f"c.xmm[{d}][0] = rd64(m, {ea}); c.xmm[{d}][1] = rd64(m, {ea} + 8u);")
        else:
            ea = self.load_ea(i)
            self.w(f"wr64(m, {ea}, c.xmm[{s}][0]); wr64(m, {ea} + 8u, c.xmm[{s}][1]);")

    # -- string instructions

    def string_op(self, ins):
        i = ins.i
        mn = ins.mn
        base, size = mn[:4], {"b": 8, "w": 16, "d": 32}[mn[4]]
        rep = "rep" if i.has_rep_prefix else ("repne" if i.has_repne_prefix else "")
        if base in ("scas", "cmps"):
            if rep == "rep":
                rep = "repe"
            self.materialize()
            self.w(f"rc::{rep + '_' if rep else ''}{base}{size}(c, m, eax, ecx, esi, edi, cf, pf, zf, sf, of);")
            self.fl.reset()
            return
        if i.memory_segment not in (R.DS, R.ES, R.NONE) and base in ("movs", "lods"):
            raise LiftError("segment override on string op")
        self.w(f"rc::{'rep_' if rep else ''}{base}{size}(c, m, eax, ecx, esi, edi);")

    # ------------------------------------------------------------------ x87

    def x87(self, ins):
        i = ins.i
        mn = ins.mn
        ea = self.load_ea(i) if self.has_mem(i) else None
        mbits = self.mem_bits(i) if ea is not None else 0

        def st(k):
            return ST[i.op_register(k)]

        def memf():
            if mbits == 32:
                return f"rc::ldf32(m, {ea})"
            if mbits == 64:
                return f"rdf64(m, {ea})"
            if mbits == 80:
                return f"rc::rdf80(m, {ea})"
            raise LiftError(f"float memory size {mbits}")

        def memi():
            return f"(double)(int{mbits}_t)rd{mbits}(m, {ea})"

        arith = {"fadd": "+", "fsub": "-", "fmul": "*", "fdiv": "/", "fsubr": "r-", "fdivr": "r/"}
        base = mn[:-1] if mn.endswith("p") and mn[:-1] in arith else mn
        if mn in ("fiadd", "fisub", "fimul", "fidiv", "fisubr", "fidivr"):
            op = arith["f" + mn[2:]]
            return self.w(f"rc::farith(c, 0, {memi()}, '{op[-1]}', {str(op.startswith('r')).lower()});")
        if base in arith:
            op = arith[base]
            rev = str(op.startswith("r")).lower()
            sym = op[-1]
            pop = mn.endswith("p")
            if ea is not None:
                return self.w(f"rc::farith(c, 0, {memf()}, '{sym}', {rev});")
            if i.op_count == 2:
                d, s = st(0), st(1)
            elif i.op_count == 1:
                d, s = 0, st(0)
            else:
                d, s = 1, 0
            self.w(f"rc::farith(c, {d}, FST({s}), '{sym}', {rev});")
            if pop:
                self.w("rc::fpop(c);")
            return
        if mn == "fld":
            if ea is not None:
                src = f"rc::ldf64(m, {ea})" if mbits == 64 else memf()
                return self.w(f"rc::fpush(c, {src});")
            return self.w(f"{{ const double v = FST({st(0)}); rc::fpush(c, v); }}")
        if mn == "fild":
            return self.w(f"rc::fpush(c, {memi()});")
        if mn in ("fst", "fstp"):
            if ea is not None:
                if mbits == 32:
                    self.w(f"wrf32(m, {ea}, (float)FST(0));")
                elif mbits == 64:
                    self.w(f"wrf64(m, {ea}, FST(0));")
                elif mbits == 80:
                    self.w(f"rc::wrf80(m, {ea}, FST(0));")
                else:
                    raise LiftError("fst size")
            else:
                self.w(f"FST({st(0)}) = FST(0);")
            if mn == "fstp":
                self.w("rc::fpop(c);")
            return
        if mn in ("fist", "fistp", "fisttp"):
            fn = "rc::fist_trunc" if mn == "fisttp" else "rc::fist"
            self.w(f"wr{mbits}(m, {ea}, (uint{mbits}_t){fn}<int{mbits}_t>(c, FST(0)));")
            if mn != "fist":
                self.w("rc::fpop(c);")
            return
        if mn in ("fcom", "fcomp", "fucom", "fucomp"):
            if ea is not None:
                src = memf()
            elif i.op_count == 2:
                src = f"FST({st(1)})"
            elif i.op_count == 1:
                src = f"FST({st(0)})"
            else:
                src = "FST(1)"
            self.w(f"rc::fcom(c, FST(0), {src});")
            if mn.endswith("p"):
                self.w("rc::fpop(c);")
            return
        if mn in ("fcompp", "fucompp"):
            return self.w("rc::fcom(c, FST(0), FST(1)); rc::fpop(c); rc::fpop(c);")
        if mn in ("ficom", "ficomp"):
            self.w(f"rc::fcom(c, FST(0), {memi()});")
            if mn == "ficomp":
                self.w("rc::fpop(c);")
            return
        if mn in ("fcomi", "fcomip", "fucomi", "fucomip"):
            s = st(1) if i.op_count == 2 else 1
            self.w(f"rc::fcomi(FST(0), FST({s}), cf, pf, zf);")
            self.fl.set(ins.ip, ("other",), cf="cf", pf="pf", zf="zf", sf="false", of="false")
            self.fl.f["cf"] = ("cf", None)
            self.fl.f["pf"] = ("pf", None)
            self.fl.f["zf"] = ("zf", None)
            if mn.endswith("p"):
                self.w("rc::fpop(c);")
            return
        if mn.startswith("fcmov"):
            cc = {"fcmovb": "b", "fcmove": "e", "fcmovbe": "be", "fcmovu": "p", "fcmovnb": "ae",
                  "fcmovne": "ne", "fcmovnbe": "a", "fcmovnu": "np"}[mn]
            return self.w(f"if ({self.cond(cc)}) FST(0) = FST({st(1)});")
        if mn == "ftst":
            return self.w("rc::fcom(c, FST(0), 0.0);")
        if mn == "fxam":
            return self.w("rc::fxam(c);")
        if mn in ("fnstsw", "fstsw"):
            if ea is not None:
                return self.w(f"wr16(m, {ea}, rc::fsw(c));")
            return self.w("eax = (eax & 0xFFFF0000u) | rc::fsw(c);")
        if mn in ("fnstcw", "fstcw"):
            return self.w(f"wr16(m, {ea}, c.fpu.cw);")
        if mn == "fldcw":
            return self.w(f"rc::fldcw(c, rd16(m, {ea}));")
        if mn == "fxch":
            s = st(1) if i.op_count == 2 else (st(0) if i.op_count == 1 else 1)
            return self.w(f"{{ const double v = FST(0); FST(0) = FST({s}); FST({s}) = v; }}")
        simple = {
            "fchs": "FST(0) = -FST(0);", "fabs": "FST(0) = rc::fabs_x87(FST(0));",
            "fsqrt": "FST(0) = rc::fprec(c, std::sqrt(FST(0)));", "fsin": "rc::fsin(c);",
            "fcos": "rc::fcos(c);", "frndint": "FST(0) = rc::fround(c, FST(0));",
            "f2xm1": "rc::f2xm1(c);",
            "fld1": "rc::fpush(c, 1.0);", "fldz": "rc::fpush(c, 0.0);",
            "fldpi": "rc::fpush(c, 3.141592653589793238);",
            "fldl2e": "rc::fpush(c, 1.4426950408889634074);",
            "fldl2t": "rc::fpush(c, 3.3219280948873623479);",
            "fldlg2": "rc::fpush(c, 0.30102999566398119521);",
            "fldln2": "rc::fpush(c, 0.69314718055994530942);",
            "fyl2x": "rc::fyl2x(c);", "fyl2xp1": "rc::fyl2xp1(c);",
            "fpatan": "rc::fpatan(c);",
            "fptan": "rc::fptan(c);", "fsincos": "rc::fsincos(c);", "fscale": "rc::fscale(c);",
            "fprem": "rc::fprem(c, false);", "fprem1": "rc::fprem(c, true);",
            "fxtract": "rc::fxtract(c);",
            "fninit": "rc::fninit(c);", "finit": "rc::fninit(c);",
            "fnclex": "c.fpu.sw &= 0x7F00;", "fclex": "c.fpu.sw &= 0x7F00;",
            "fnop": "", "fincstp": "c.fpu.top = (c.fpu.top + 1) & 7;",
            "fdecstp": "c.fpu.top = (c.fpu.top - 1) & 7;",
        }
        if mn in simple:
            if simple[mn]:
                self.w(simple[mn])
            return
        if mn in ("ffree", "ffreep"):
            if mn == "ffreep":
                self.w("rc::fpop(c);")
            return
        if mn in ("fnsave", "fsave"):
            return self.w(f"rc::fnsave(c, m, {ea});")
        if mn == "frstor":
            return self.w(f"rc::frstor(c, m, {ea});")
        if mn in ("fnstenv", "fstenv"):
            return self.w(f"rc::fnstenv(c, m, {ea});")
        if mn == "fldenv":
            return self.w(f"rc::fldenv(c, m, {ea});")
        if mn == "fbld" or mn == "fbstp":
            raise LiftError(mn)
        raise LiftError(f"unsupported x87 instruction {mn}")
