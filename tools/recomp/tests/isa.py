"""Instruction facts the test generators need: form keys, memory operands,
undefined flags, x87 stack effects."""

from __future__ import annotations

from dataclasses import dataclass

import iced_x86 as ix

from ..cfg import MNEMONIC, REGISTER

R = ix.Register
OK = ix.OpKind
CODE_NAME = {getattr(ix.Code, n): n for n in dir(ix.Code) if n.isupper()}
OPKIND_NAME = {getattr(OK, n): n.lower() for n in dir(OK) if n.isupper()}

REG_INDEX = {R.EAX: 0, R.ECX: 1, R.EDX: 2, R.EBX: 3, R.ESP: 4, R.EBP: 5, R.ESI: 6, R.EDI: 7}

SHIFTS = {"shl", "sal", "shr", "sar"}
ROTATES = {"rol", "ror", "rcl", "rcr"}


def reg_class(r: int) -> str:
    if R.EAX <= r <= R.EDI:
        return "r32"
    if R.AX <= r <= R.DI:
        return "r16"
    if r in (R.AL, R.CL, R.DL, R.BL):
        return "r8l"
    if r in (R.AH, R.CH, R.DH, R.BH):
        return "r8h"
    if R.ES <= r <= R.GS:
        return "seg"
    if R.ST0 <= r <= R.ST7:
        return "st"
    if R.XMM0 <= r <= R.XMM7:
        return "xmm"
    if R.MM0 <= r <= R.MM7:
        return "mm"
    return REGISTER.get(r, "?")


def full_reg(r: int) -> int | None:
    """Index (0..7) of the 32-bit register containing r."""
    if R.EAX <= r <= R.EDI:
        return r - R.EAX
    if R.AX <= r <= R.DI:
        return r - R.AX
    if R.AL <= r <= R.BL:
        return r - R.AL
    if R.AH <= r <= R.BH:
        return r - R.AH
    return None


def form_key(i: ix.Instruction) -> tuple:
    """Groups instructions by encoding (iced Code), operand classes, address
    shape and prefixes."""
    ops = []
    regs = []
    for k in range(i.op_count):
        kind = i.op_kind(k)
        if kind == OK.REGISTER:
            ops.append(reg_class(i.op_register(k)))
            regs.append(i.op_register(k))
        elif kind == OK.MEMORY:
            shape = ("b" if i.memory_base != R.NONE else "") + ("i" if i.memory_index != R.NONE else "")
            if i.memory_base == R.ESP:
                shape += "s"
            ops.append("m" + (shape or "a"))
        else:
            ops.append(OPKIND_NAME[kind])
    same = len(regs) >= 2 and regs[0] == regs[1]
    pre = "".join(p + " " for p, c in (("rep", i.has_rep_prefix), ("repne", i.has_repne_prefix),
                                        ("lock", i.has_lock_prefix)) if c).strip()
    seg = REGISTER[i.segment_prefix] if i.segment_prefix != R.NONE else ""
    return (CODE_NAME[i.code], tuple(ops), same, pre, seg)


def form_str(key: tuple) -> str:
    code, ops, same, pre, seg = key
    s = code.lower()
    if ops:
        s += " " + ",".join(ops)
    if same:
        s += " (same reg)"
    if pre:
        s = pre + " " + s
    if seg:
        s += f" [{seg}]"
    return s


@dataclass
class MemOp:
    base: int | None  # register index
    index: int | None
    scale: int
    disp: int
    size: int  # bytes accessed
    seg: str
    esp_delta: int = 4  # esp at the instruction minus esp on snippet entry (popfd pops 4)


def mem_op(i: ix.Instruction) -> MemOp | None:
    for k in range(i.op_count):
        if i.op_kind(k) == OK.MEMORY:
            size = ix.MemorySizeExt.size(i.memory_size)
            seg = REGISTER.get(i.memory_segment, "")
            return MemOp(REG_INDEX.get(i.memory_base), REG_INDEX.get(i.memory_index), i.memory_index_scale,
                         i.memory_displacement & 0xFFFFFFFF, size, seg)
    return None


def op_bits(i: ix.Instruction, k: int = 0) -> int:
    kind = i.op_kind(k)
    if kind == OK.REGISTER:
        c = reg_class(i.op_register(k))
        return {"r32": 32, "r16": 16, "r8l": 8, "r8h": 8}.get(c, 32)
    if kind == OK.MEMORY:
        return ix.MemorySizeExt.size(i.memory_size) * 8
    return 32


def mnemonic(i: ix.Instruction) -> str:
    return MNEMONIC.get(i.mnemonic, "?")


def shift_count(i: ix.Instruction) -> int | None:
    """Masked immediate count of a shift/rotate, or None for a CL count."""
    k = i.op_count - 1
    if i.op_kind(k) == OK.REGISTER:
        return None
    return i.immediate(k) & 31


def undefined_flags(mn: str, bits: int, count: int | None = None) -> set[str]:
    """Flags architecturally undefined after the instruction (AF is never
    compared). `count` is the masked shift count, if relevant."""
    if mn in ("mul", "imul"):
        return {"sf", "zf", "pf"}
    if mn in ("div", "idiv"):
        return {"cf", "of", "sf", "zf", "pf"}
    if mn in ("bt", "bts", "btr", "btc"):
        return {"of", "sf", "pf"}
    if mn in ("bsf", "bsr"):
        return {"cf", "of", "sf", "pf"}
    if mn in SHIFTS:
        u = set()
        if count is None or count == 0:
            return u if count == 0 else {"of", "cf"}
        if count != 1:
            u.add("of")
        if mn in ("shl", "sal", "shr") and count >= bits:
            u.add("cf")
        return u
    if mn in ROTATES or mn in ("shld", "shrd"):
        if count == 0:
            return set()
        u = set() if count == 1 else {"of"}
        if mn in ("shld", "shrd") and (count is None or count > bits):
            u |= {"cf", "of", "sf", "zf", "pf"}
        return u
    return set()


def count_ranges(mn: str, bits: int) -> list[tuple[int, int]]:
    """CL value classes for variable-count shifts/rotates."""
    r = [(0, 0), (1, 1), (2, bits - 1)]
    if bits < 32:
        r += [(bits, bits), (bits + 1, 31)]
    if mn in ("rcl", "rcr") and bits < 32:
        r += [(bits + 1, bits + 1)]
    r += [(32, 255)]
    return r


def undefined_for_range(mn: str, bits: int, lo: int, hi: int) -> set[str]:
    u = set()
    for c in range(lo, hi + 1):
        u |= undefined_flags(mn, bits, c & 31)
    return u


def writes_flags(i: ix.Instruction) -> bool:
    return i.rflags_modified != 0


# -- x87


X87_PUSH = {"fld", "fild", "fld1", "fldz", "fldpi", "fldl2e", "fldl2t", "fldlg2", "fldln2", "fbld"}


def x87_info(i: ix.Instruction) -> tuple[int, int]:
    """(stack registers that must be valid on entry, net pushes)."""
    info = i.fpu_stack_increment_info()
    inc = -info.increment  # iced: increment of TOP; a push decrements TOP
    need = 0
    for k in range(i.op_count):
        if i.op_kind(k) == OK.REGISTER and R.ST0 <= i.op_register(k) <= R.ST7:
            need = max(need, i.op_register(k) - R.ST0 + 1)
    mn = mnemonic(i)
    implicit = {
        "fcompp": 2, "fucompp": 2, "fxch": 2, "fscale": 2, "fprem": 2, "fprem1": 2, "fpatan": 2,
        "fyl2x": 2, "fyl2xp1": 2, "faddp": 2, "fsubp": 2, "fsubrp": 2, "fmulp": 2, "fdivp": 2, "fdivrp": 2,
        "fcom": 2, "fcomp": 2, "fucom": 2, "fucomp": 2,
    }
    if i.op_count == 0 and mn in implicit:
        need = max(need, implicit[mn])
    reads_st0 = mn not in X87_PUSH and mn not in (
        "fninit", "finit", "fnclex", "fclex", "fldcw", "fnstcw", "fstcw", "fnstsw", "fstsw", "fnop", "fwait",
        "wait", "ffree", "ffreep", "fincstp", "fdecstp", "fnstenv", "fstenv", "fldenv", "fnsave", "fsave",
        "frstor", "fxsave", "fxrstor")
    if reads_st0:
        need = max(need, 1)
    return need, max(0, inc)
