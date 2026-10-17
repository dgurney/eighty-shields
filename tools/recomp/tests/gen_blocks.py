"""Real basic blocks sampled from the game, run as straight-line sequences.

Calls, traps and instructions the tester cannot set up end a segment; the
longest remaining run of a block is used. Absolute memory operands are
relocated into the ABS region; base registers that are not written earlier
in the segment point into DATA (memory is filled with a mix of pointers into
DATA and random values, so loaded pointers are often valid as well). The
block's own conditional branch, if it has one, ends the snippet.
"""

from __future__ import annotations

import json
import os
import pickle
import random

import iced_x86 as ix

from ..cfg import Program
from ..lift import FLAG_BITS
from ..pe import Image
from . import templates as T
from .gen_forms import EXCLUDED, GAME_FILES, decode, relocate_absolute, x87_mem_kind
from .harness import (CCS, CC_FLAGS, DATA, DATA_SIZE, EAX, ECX, ESP, ESP0, OPT_NAN_ANY, OPT_NAN_MEM, OPT_X87,
                      StateGen, Test, byte_line)
from .isa import (ROTATES, SHIFTS, MemOp, full_reg, mem_op, mnemonic, op_bits, shift_count, undefined_flags,
                  x87_info)
from .values import c_memval, c_membytes, c_reg_part, x87_state

OK = ix.OpKind
JCC_CC = {getattr(ix.ConditionCode, n.upper()): n for n in CCS}
HIGH8 = (ix.Register.AH, ix.Register.CH, ix.Register.DH, ix.Register.BH)
IMMEDIATES = (OK.IMMEDIATE8, OK.IMMEDIATE16, OK.IMMEDIATE32, OK.IMMEDIATE8TO16, OK.IMMEDIATE8TO32)
QEMU_INEXACT = {"fprem", "fprem1", "fyl2x", "fyl2xp1"}
# QEMU computes these for exactly +-2^63, where the x87 reports out of range.
QEMU_TRIG = {"fsin", "fcos", "fptan", "fsincos"}


def collect_blocks(game_dir: str, cache_dir: str) -> list[tuple[int, list[bytes], str]]:
    cache = os.path.join(cache_dir, "blocks.pickle")
    if os.path.exists(cache):
        with open(cache, "rb") as f:
            return pickle.load(f)
    blocks = []
    for exe, meta in GAME_FILES:
        img = Image.load(os.path.join(game_dir, "Conquests", exe))
        prog = Program(img, json.load(open(os.path.join(os.path.dirname(__file__), "..", "data", meta))))
        prog.discover()
        seen = set()
        for fn in prog.functions.values():
            for b in fn.blocks.values():
                if b.start in seen or len(b.insns) < 2:
                    continue
                seen.add(b.start)
                blocks.append((b.start, [img.read(i.ip, i.len) for i in b.insns], b.kind))
    with open(cache, "wb") as f:
        pickle.dump(blocks, f)
    return blocks


def usable(i: ix.Instruction) -> bool:
    mn = mnemonic(i)
    if mn in EXCLUDED or i.flow_control != ix.FlowControl.NEXT:
        return False
    if i.segment_prefix == ix.Register.GS or mn in ("fnsave", "frstor", "fldenv", "fnstenv", "fxsave"):
        return False
    if mn in ("popfd", "popf"):
        return False  # pops whatever a register held: TF would single-step
    # Unicorn (QEMU) computes these in double precision, unlike the x87;
    # the forms and x87 suites check them against the host CPU.
    return mn not in QEMU_INEXACT


def segment(insns: list[ix.Instruction]) -> list[ix.Instruction]:
    """Longest run of usable instructions; a rep string instruction whose
    count register was loaded inside the run ends it."""
    best, cur = [], []
    ecx_written = False
    for i in insns:
        info = ix.InstructionInfoFactory().info(i)
        if not usable(i) or (i.has_rep_prefix or i.has_repne_prefix) and ecx_written:
            if len(cur) > len(best):
                best = cur
            cur, ecx_written = [], False
            continue
        cur.append(i)
        for r in info.used_registers():
            if full_reg(r.register) == ECX and r.access in (ix.OpAccess.WRITE, ix.OpAccess.READ_WRITE,
                                                           ix.OpAccess.COND_WRITE, ix.OpAccess.READ_COND_WRITE):
                ecx_written = True
    return cur if len(cur) > len(best) else best


def written_regs(i: ix.Instruction) -> set[int]:
    out = set()
    for r in ix.InstructionInfoFactory().info(i).used_registers():
        if r.access in (ix.OpAccess.WRITE, ix.OpAccess.READ_WRITE, ix.OpAccess.COND_WRITE,
                        ix.OpAccess.READ_COND_WRITE):
            fr = full_reg(r.register)
            if fr is not None:
                out.add(fr)
    return out


class AfTaint:
    """Follows AF (not modelled) from `pushf; pop reg` through copies, masks
    with immediates and pushes, so that only that bit is excluded: from the
    registers that hold it at the end (`regs`), from the stack slots it is
    pushed to, and from PF and ZF of an instruction that reads it. Blocks
    that use it otherwise are not tested."""

    def __init__(self, masks: dict[int, int]):
        self.masks = masks
        self.regs: set[int] = set()
        self.slots: set[int] = set()  # stack addresses whose bit 4 holds AF
        self.flags_from_af = False

    def mask_slot(self, a: int):
        self.slots.add(a)
        sh = (a & 3) * 8
        self.masks[a & ~3] = self.masks.get(a & ~3, 0xFFFFFFFF) & ~(0x10 << sh) & 0xFFFFFFFF

    def step(self, i: ix.Instruction, mn: str, esp: int | None) -> bool:
        """Before the instruction; esp relative to ESP0. False: the block
        cannot be tested."""
        regs = [i.op_register(k) for k in range(i.op_count) if i.op_kind(k) == OK.REGISTER]
        if any(r in HIGH8 and full_reg(r) in self.regs for r in regs):
            return False
        reads = {full_reg(r.register) for r in ix.InstructionInfoFactory().info(i).used_registers()
                 if r.access in (ix.OpAccess.READ, ix.OpAccess.READ_WRITE, ix.OpAccess.COND_READ,
                                 ix.OpAccess.READ_COND_WRITE)} & self.regs
        self.flags_from_af = False
        if mn in ("pushf", "pushfd"):
            if esp is not None:
                self.slots.add(ESP0 + esp - (4 if mn == "pushfd" else 2))
            return True
        dst = full_reg(regs[0]) if regs and i.op_kind(0) == OK.REGISTER else None
        if mn == "pop" and dst is not None:
            self.regs.discard(dst)
            if esp is not None and ESP0 + esp in self.slots:
                self.regs.add(dst)
            return True
        if not reads:
            self.regs -= written_regs(i)
            return True
        if mn == "push" and dst is not None and esp is not None:
            self.mask_slot(ESP0 + esp - op_bits(i, 0) // 8)
            return True
        if mn == "mov" and i.op_count == 2 and i.op_kind(1) == OK.REGISTER and dst is not None:
            self.regs.add(dst)
            return True
        if mn in ("and", "or", "xor", "test") and dst in reads and reads == {dst} and i.op_kind(1) in IMMEDIATES:
            self.flags_from_af = True
            if mn == "and" and not i.immediate(1) & 0x10:
                self.regs.discard(dst)
            return True
        return False


class BlockTests:
    def __init__(self, rng: random.Random):
        self.rng = rng
        self.tests: list[Test] = []

    def block(self, ip: int, raws: list[bytes], kind: str):
        insns = [decode(r) for r in raws]
        last = insns[-1]
        seg = segment(insns)
        if len(seg) < 2 and not (kind == "jcc" and seg and seg[-1] is insns[-2]):
            return
        uses_last_jcc = kind == "jcc" and seg and seg[-1] is insns[-2] and last.condition_code in JCC_CC
        code, cons, undef = [], [], set()
        written: set[int] = set()
        base_disps: dict[int, list[tuple[int, int]]] = {}
        index_regs: set[int] = set()
        x87_rel, x87_need, x87_max = 0, 0, 0
        has_x87 = False
        ecx_count = False
        esp = 4 - T.ESP_SHIFT  # esp at the instruction relative to ESP0; None once unknown
        masks: dict[int, int] = {}
        af = AfTaint(masks)
        has_trig = False
        for i in seg:
            mn = mnemonic(i)
            raw = relocate_absolute(bytes(raws[insns.index(i)]))
            code.append(byte_line(raw) + f"  # {i}")
            ri = decode(raw)
            mo = mem_op(ri)
            if mo is not None and mn != "lea":
                if mo.base is not None and mo.base != ESP and mo.base not in written:
                    base_disps.setdefault(mo.base, []).append((mo.disp, mo.size))
                    if mo.index is not None and mo.index not in written:
                        index_regs.add(mo.index)
                if mn.startswith("f") and mo.index is None and mo.seg != "fs" and (
                        mo.base is None or mo.base == ESP and esp is not None):
                    # x87 loads from addresses known at entry get proper
                    # values (and control words).
                    if mo.base == ESP:
                        mo = MemOp(None, None, 1, (ESP0 + esp + mo.disp) & 0xFFFFFFFF, mo.size, "ds")
                    k = x87_mem_kind(mn, mo.size)
                    if k in ("f32", "f64", "f80", "i16", "i32", "i64s"):
                        cons.append(c_memval(mo, k))
                    elif k == "cw":
                        cons.append(c_membytes(mo, lambda rng: (0x027F).to_bytes(2, "little")))
            if ri.is_string_instruction and (ri.has_rep_prefix or ri.has_repne_prefix) and ECX not in written:
                ecx_count = True
            if mn.startswith("f"):
                has_x87 = True
                has_trig |= mn in QEMU_TRIG
                need, push = x87_info(ri)
                inc = -ri.fpu_stack_increment_info().increment
                x87_need = max(x87_need, need - x87_rel)
                x87_rel += inc
                x87_max = max(x87_max, x87_rel)
            if ri.rflags_modified:
                bits = op_bits(ri, 0)
                cnt = shift_count(ri) if mn in SHIFTS | ROTATES | {"shld", "shrd"} else None
                if mn in SHIFTS | ROTATES | {"shld", "shrd"} and cnt is None:
                    u = set()
                    for c in range(32):
                        u |= undefined_flags(mn, bits, c)
                else:
                    u = undefined_flags(mn, bits, cnt)
                mod = {k for k, bit in FLAG_BITS.items() if ri.rflags_modified & bit}
                undef = (undef - mod) | u
            if not af.step(ri, mn, esp):
                return
            if ri.rflags_modified and af.flags_from_af:
                undef |= {"pf", "zf"}
            esp = self.track_esp(ri, mn, esp, masks)
            if esp is None and mn in ("pushfd", "pushf"):
                return  # EFLAGS (with AF) pushed at an unknown address
            written |= written_regs(ri)
        cons[:0] = [self.base_constraint(base_disps, index_regs)]
        if ecx_count:
            cons.append(c_reg_part(ECX, 0, 40, 0, 32))
        opts = 0
        x87 = None
        if has_x87:
            lo, hi = max(0, x87_need), 8 - max(0, x87_max)
            if lo > hi:
                return
            x87 = x87_state(lo, hi, c1=False, avoid_2p63=has_trig)  # QEMU's compares leave C1 set
            opts |= OPT_X87 | OPT_NAN_ANY | OPT_NAN_MEM
        gpr = {r: ~0x10 & 0xFFFFFFFF for r in af.regs}
        if any(mnemonic(i) in ("fnstsw", "fstsw") and i.op_kind(0) == OK.REGISTER for i in seg):
            # Exception flags, C1 and B in the stored status word are not modelled.
            gpr[EAX] = gpr.get(EAX, 0xFFFFFFFF) & ~0x82FF & 0xFFFFFFFF
        gen = StateGen(cons, x87=x87, df=True)
        group = f"block {ip:08x}"
        desc = " ; ".join(str(i) for i in seg)
        snip, smasks = T.t_setcc(code, undef, True)
        self.tests.append(Test(snip, "blocks", group, desc + " | setcc", gen, smasks | masks, gpr, opts, 32))
        if uses_last_jcc:
            cc = JCC_CC[last.condition_code]
            if not (CC_FLAGS[cc] & undef):
                self.tests.append(Test(T.t_branch(code, cc, True), "blocks", group, desc + f" | j{cc}", gen, masks,
                                       gpr, opts, 32))

    @staticmethod
    def track_esp(i, mn, esp, masks):
        """Static esp (relative to ESP0) through pushes and pops; masks AF
        in pushed EFLAGS."""
        from .harness import ESP0

        if esp is None:
            return None
        if mn in ("pushfd", "pushf"):
            size = 4 if mn == "pushfd" else 2
            a = ESP0 + esp - size
            sh = (a & 3) * 8
            masks[a & ~3] = masks.get(a & ~3, 0xFFFFFFFF) & ~(0x10 << sh) & 0xFFFFFFFF
            return esp - size
        if mn in ("push", "pop"):
            size = 2 if (i.op_kind(0) == OK.REGISTER and op_bits(i, 0) == 16) or (
                i.op_kind(0) == OK.MEMORY and op_bits(i, 0) == 16) or i.op_kind(0) in (OK.IMMEDIATE16,
                                                                                      OK.IMMEDIATE8TO16) else 4
            return esp - size if mn == "push" else esp + size
        if mn in ("popfd", "popf"):
            return esp + (4 if mn == "popfd" else 2)
        if mn in ("pushad", "popad"):
            return esp - 32 if mn == "pushad" else esp + 32
        if ESP in written_regs(i):
            if mn in ("add", "sub") and i.op_kind(0) == OK.REGISTER and full_reg(i.op_register(0)) == ESP \
                    and i.op_kind(1) in (OK.IMMEDIATE8TO32, OK.IMMEDIATE32):
                v = i.immediate(1) & 0xFFFFFFFF
                v = v - (1 << 32) if v >> 31 else v
                return esp + v if mn == "add" else esp - v
            return None
        return esp

    def base_constraint(self, base_disps, index_regs):
        def f(rng, st):
            for r in index_regs:
                st.regs[r] = rng.choice((0, 1, 2, rng.randint(0, 16)))
            for r, uses in base_disps.items():
                lo = min(d - (1 << 32) if d >> 31 else d for d, _ in uses)
                hi = max((d - (1 << 32) if d >> 31 else d) + s for d, s in uses)
                span = hi - lo
                if span >= DATA_SIZE - 0x100:
                    base = DATA + rng.randrange(0, DATA_SIZE) - lo
                else:
                    base = DATA + rng.randrange(0x40, DATA_SIZE - span - 0x40) - lo
                    if rng.random() < 0.8:
                        base &= ~3
                st.regs[r] = base & 0xFFFFFFFF
        return f


def generate(game_dir: str, cache_dir: str, rng: random.Random, n: int) -> list[Test]:
    blocks = collect_blocks(game_dir, cache_dir)
    bt = BlockTests(rng)
    for ip, raws, kind in rng.sample(blocks, min(n, len(blocks))):
        bt.block(ip, raws, kind)
    return bt.tests
