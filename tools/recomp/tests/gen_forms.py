"""Tests for every distinct instruction form the recompiler finds in the game.

Forms are grouped by iced Code, operand classes, address shape and prefixes
(isa.form_key). For each form a few real instances (the game's own bytes)
are run from random states inside the observation templates.
"""

from __future__ import annotations

import json
import os
import pickle
import random
from collections import defaultdict
from dataclasses import dataclass

import iced_x86 as ix

from ..cfg import Program
from ..lift import TRAP_MNEMONICS
from ..pe import Image
from . import templates as T
from .harness import (ABS, EAX, EBP, ECX, ESP, ESP0, OPT_NATIVE, OPT_X87, SLOT_AX, SW_ALL_CC, SW_C2, SW_CC,
                      StateGen, Test, byte_line, rand_eflags, stack_ptr)
from .isa import (ROTATES, SHIFTS, count_ranges, form_key, form_str, full_reg, mem_op, mnemonic, op_bits,
                  shift_count, undefined_flags, undefined_for_range, x87_info)
from .values import (c_correlate, c_div, c_membytes, c_memval, c_ptr, c_reg, c_reg_part, c_stack_regs, c_string, dbits,
                     ea, fprem_operands, x87_operand, x87_state)

GAME_FILES = [("Civ3Conquests.exe", "Civ3Conquests.exe.json"), ("jgl.dll", "jgl.dll.json")]

# Not translated on purpose (see lift.py and the verification notes): these
# trap in the recompiled code, or are emulated by the runtime as a specific
# CPU (cpuid, rdtsc), or only appear in CPU-feature probes.
EXCLUDED = TRAP_MNEMONICS | {"cpuid", "rdtsc", "xorps", "xorpd", "orps", "orpd", "andps", "andpd", "andnps",
                             "andnpd", "punpckhdq", "fxsave", "fxrstor", "emms"}

# x87 status word bits defined by each instruction (C0-C3 are undefined
# after the others).
X87_CC = {"fcom": SW_CC, "fcomp": SW_CC, "fcompp": SW_CC, "fucom": SW_CC, "fucomp": SW_CC, "fucompp": SW_CC,
          "ficom": SW_CC, "ficomp": SW_CC, "ftst": SW_CC, "fxam": SW_ALL_CC, "fprem": SW_ALL_CC,
          "fprem1": SW_ALL_CC, "fsin": SW_C2, "fcos": SW_C2, "fptan": SW_C2, "fsincos": SW_C2}
# Not run natively: they depend on or produce integer state.
X87_NO_NATIVE = {"fnstsw", "fstsw", "fninit", "finit", "fnclex", "fclex", "wait", "fwait", "fcmovb", "fcmove",
                 "fcmovbe", "fcmovu", "fcmovnb", "fcmovne", "fcmovnbe", "fcmovnu", "fcomi", "fcomip", "fucomi",
                 "fucomip"}

ESP_IMPLICIT = {"push", "pop", "pushad", "popad", "pushfd", "popfd", "pushf", "popf", "call", "ret", "enter"}


@dataclass
class Form:
    key: tuple
    count: int
    instances: list[bytes]  # distinct encodings, at most MAX_KEEP
    where: list[int]  # an address per instance


MAX_KEEP = 64


def collect_forms(game_dir: str, cache_dir: str) -> dict[tuple, Form]:
    """Decodes every function the recompiler discovers in both binaries."""
    cache = os.path.join(cache_dir, "forms.pickle")
    stamp = []
    for exe, meta in GAME_FILES:
        for p in (os.path.join(game_dir, "Conquests", exe),
                  os.path.join(os.path.dirname(__file__), "..", "data", meta)):
            stamp.append((p, os.path.getmtime(p)))
    for p in ("cfg.py", "pe.py"):
        p = os.path.join(os.path.dirname(__file__), "..", p)
        stamp.append((p, os.path.getmtime(p)))
    if os.path.exists(cache):
        with open(cache, "rb") as f:
            data = pickle.load(f)
        if data["stamp"] == stamp:
            return data["forms"]
    forms: dict[tuple, Form] = {}
    for exe, meta in GAME_FILES:
        img = Image.load(os.path.join(game_dir, "Conquests", exe))
        prog = Program(img, json.load(open(os.path.join(os.path.dirname(__file__), "..", "data", meta))))
        prog.discover()
        seen = set()
        for fn in prog.functions.values():
            for b in fn.blocks.values():
                for ins in b.insns:
                    if ins.ip in seen:
                        continue
                    seen.add(ins.ip)
                    k = form_key(ins.i)
                    fm = forms.get(k)
                    if fm is None:
                        fm = forms[k] = Form(k, 0, [], [])
                    fm.count += 1
                    raw = img.read(ins.ip, ins.len)
                    if raw not in fm.instances and len(fm.instances) < MAX_KEEP:
                        fm.instances.append(raw)
                        fm.where.append(ins.ip)
    with open(cache, "wb") as f:
        pickle.dump({"stamp": stamp, "forms": forms}, f)
    return forms


def decode(raw: bytes) -> ix.Instruction:
    return ix.Decoder(32, raw, ip=0).decode()


def relocate_absolute(raw: bytes) -> bytes:
    """Moves an absolute memory operand (a global) into the ABS region."""
    i = decode(raw)
    mo = mem_op(i)
    if mo is None or mo.base is not None or mo.index is not None or mo.seg == "fs" or mnemonic(i) == "lea":
        return raw
    i.memory_displacement = ABS + (mo.disp & 0xFFFF)
    enc = ix.Encoder(32)
    enc.encode(i, 0)
    return bytes(enc.take_buffer())


def pick(rng: random.Random, items: list, k: int) -> list:
    if len(items) <= k:
        return list(items)
    return rng.sample(items, k)


def x87_mem_kind(mn: str, size: int) -> str | None:
    """Kind of value an x87 instruction reads from memory, None if it writes."""
    if mn in ("fst", "fstp", "fist", "fistp", "fisttp", "fnstsw", "fstsw", "fnstcw", "fstcw", "fnsave",
              "fsave", "fnstenv", "fstenv", "fbstp"):
        return None
    if mn in ("fldcw",):
        return "cw"
    if mn.startswith("fi"):
        # fild m64 beyond 2^53 is a known difference with its own x87 test.
        return "i64s" if size == 8 else f"i{size * 8}"
    return {4: "f32", 8: "f64", 10: "f80"}.get(size)


def scale_st1(rng: random.Random, st) -> None:
    cw, sw, tag, regs = st.x87
    top = (sw >> 11) & 7
    regs[(top + 1) & 7] = dbits(float(rng.randint(-40, 40)) + rng.choice((0.0, 0.0, 0.5, -0.75)))


def st_operand(st, v: float) -> None:
    cw, sw, tag, regs = st.x87
    regs[(sw >> 11) & 7] = dbits(v)


def cw_value(rng: random.Random) -> bytes:
    return (0x027F | rng.randrange(4) << 10).to_bytes(2, "little")


class FormTests:
    def __init__(self, rng: random.Random, instances: int = 6, branch_instances: int = 2):
        self.rng = rng
        self.k = instances
        self.kb = branch_instances
        self.tests: list[Test] = []
        self.skipped: dict[str, list] = defaultdict(list)  # reason -> [(form, count)]
        self.covered: dict[tuple, str] = {}
        self.branch_tests: dict[str, int] = defaultdict(int)  # form -> instances with jcc variants

    def add(self, snip, group, desc, gen, masks=None, opts=0, gpr=None, nstates=None):
        self.tests.append(Test(snip, "forms", group, desc, gen, dict(masks or {}), dict(gpr or {}), opts,
                               nstates))

    def form(self, fm: Form):
        key = fm.key
        group = form_str(key)
        i0 = decode(fm.instances[0])
        mn = mnemonic(i0)
        fc = i0.flow_control
        if mn in EXCLUDED:
            self.skipped["excluded (traps or HLE by design)"].append((group, fm.count))
            return
        if fc in (ix.FlowControl.CONDITIONAL_BRANCH, ix.FlowControl.UNCONDITIONAL_BRANCH,
                  ix.FlowControl.CALL, ix.FlowControl.INDIRECT_BRANCH, ix.FlowControl.INDIRECT_CALL,
                  ix.FlowControl.RETURN):
            self.covered[key] = "control flow (gen_edge)"
            self.skipped["control flow: covered by the edge-case and template tests"].append((group, fm.count))
            return
        if i0.segment_prefix in (ix.Register.GS,):
            self.skipped["gs segment"].append((group, fm.count))
            return
        if mn.startswith("f"):
            return self.x87_form(fm, group)
        if i0.is_string_instruction:
            return self.string_form(fm, group)
        for raw in pick(self.rng, fm.instances, self.k):
            self.instance(group, raw)
        self.covered[key] = "forms"

    # -- integer instructions

    def instance(self, group: str, raw: bytes):
        raw = relocate_absolute(raw)
        i = decode(raw)
        mn = mnemonic(i)
        bits = op_bits(i, 0)
        mo = mem_op(i)
        code = [byte_line(raw) + f"  # {i}"]
        info = ix.InstructionInfoFactory().info(i)
        # Instructions that load esp, or move it or write esp-relative memory,
        # run on a stack below the snippet's frame (templates.ESP_SHIFT).
        esp_write = mn == "leave" or (mn not in ESP_IMPLICIT and any(
            i.op_kind(k) == ix.OpKind.REGISTER and full_reg(i.op_register(k)) == ESP
            and info.op_access(k) in (ix.OpAccess.WRITE, ix.OpAccess.READ_WRITE, ix.OpAccess.COND_WRITE,
                                      ix.OpAccess.READ_COND_WRITE)
            for k in range(i.op_count)))
        cons = []
        if esp_write:
            cons.append(c_stack_regs())
            if mo is not None and mn != "lea":
                cons.append(c_ptr(mo, "stack"))
                cons.append(c_membytes(mo, lambda rng: stack_ptr(rng).to_bytes(4, "little")))
        elif mo is not None and mn not in ("lea",):
            cons.append(c_ptr(mo))
        if mn in ("div", "idiv"):
            r = i.op_register(0) if i.op_kind(0) == ix.OpKind.REGISTER else None
            dreg = full_reg(r) if r is not None else None
            shift = 8 if r in (ix.Register.AH, ix.Register.CH, ix.Register.DH, ix.Register.BH) else 0
            cons.append(c_div(bits, mn == "idiv", dreg, shift, mo if r is None else None))
        if mn in ("bt", "bts", "btr", "btc") and mo is not None and i.op_kind(1) == ix.OpKind.REGISTER:
            cons.append(c_reg(full_reg(i.op_register(1)), lambda rng: rng.randint(-300, 300)))
        if mn == "cmpxchg":
            cons.append(self.cmpxchg_match(i, bits, mo))
        elif (i.op_count >= 2 and i.rflags_modified and mn not in SHIFTS | ROTATES and not esp_write
              and op_bits(i, 1) == bits and mn not in ("div", "idiv", "shld", "shrd")):
            cons.append(c_correlate(i, mo, bits))
        if mn in ("xlat", "xlatb"):
            cons.append(c_ptr(mo))
        if mn == "leave":
            cons.append(c_reg(EBP, stack_ptr))
        if mn in ("popfd", "popf"):
            # The popped value: random flags, never TF.
            cons.append(lambda rng, st: st.write(ESP0 + 4 - T.ESP_SHIFT,
                                                 rand_eflags(rng, True).to_bytes(4, "little")))
        if mn in ("pushfd", "pushf"):
            # The pushed EFLAGS include AF, which is not modelled.
            masks_extra = {ESP0 + 4 - T.ESP_SHIFT - 4: ~(0x10 << (16 if mn == "pushf" else 0)) & 0xFFFFFFFF}
        else:
            masks_extra = {}
        wrap = esp_write or mn in ESP_IMPLICIT or (mo is not None and mo.base == ESP)
        if mo is not None and wrap:
            mo.esp_delta = 4 - T.ESP_SHIFT

        variants: list[tuple[list, set]] = []
        if mn in SHIFTS | ROTATES or mn in ("shld", "shrd"):
            cnt = shift_count(i)
            if cnt is None:
                for lo, hi in count_ranges(mn, bits):
                    variants.append(([c_reg_part(ECX, lo, hi)], undefined_for_range(mn, bits, lo, hi)))
            else:
                variants.append(([], undefined_flags(mn, bits, cnt)))
        else:
            variants.append(([], undefined_flags(mn, bits)))

        writes = i.rflags_modified != 0
        branches = writes and self.branch_tests[group] < self.kb
        self.branch_tests[group] += 1
        for extra, undef in variants:
            gen = StateGen(cons + extra)
            desc = f"{i}"
            snip, masks = T.t_setcc(code, undef, wrap)
            self.add(snip, group, desc + " | setcc", gen, masks | masks_extra)
            if not writes:
                continue
            snip, masks = T.t_successor(code, undef, wrap)
            self.add(snip, group, desc + " | successor", gen, masks | masks_extra)
            if "cf" not in undef:
                for snip in T.t_carry(code, wrap):
                    self.add(snip, group, desc + " | carry", gen, masks_extra)
            if branches:
                for cc in T.CCS:
                    if T.CC_FLAGS[cc] & undef:
                        continue
                    self.add(T.t_branch(code, cc, wrap), group, desc + f" | j{cc}", gen, masks_extra, nstates=24)

    @staticmethod
    def sw_mask(mn: str, native: bool) -> int:
        """Compares clear C1 too, but QEMU leaves it alone: C1 is compared only
        when the host CPU is the reference."""
        mask = X87_CC.get(mn, 0)
        return mask | 0x0200 if native and mask == SW_CC else mask

    def cmpxchg_match(self, i, bits, mo):
        def f(rng, st):
            if rng.random() < 0.5:
                return
            acc = st.regs[EAX] & ((1 << bits) - 1)
            if mo is not None:
                st.write(ea(st, mo), acc.to_bytes(bits // 8, "little"))
            else:
                r = i.op_register(0)
                fr = full_reg(r)
                sh = 8 if r in (ix.Register.AH, ix.Register.CH, ix.Register.DH, ix.Register.BH) else 0
                m = ((1 << bits) - 1) << sh
                st.regs[fr] = (st.regs[fr] & ~m) | (acc << sh)
        return f

    # -- string instructions

    def string_form(self, fm: Form, group: str):
        for raw in pick(self.rng, fm.instances, self.k):
            i = decode(raw)
            mn = mnemonic(i)
            size = {"b": 1, "w": 2, "d": 4}[mn[4]]
            rep = "rep" if i.has_rep_prefix else ("repne" if i.has_repne_prefix else "")
            code = [byte_line(raw) + f"  # {i}"]
            gen = StateGen([c_string(mn, size, rep)], df=True)
            snip, masks = T.t_setcc(code, set())
            self.add(snip, group, f"{i} | setcc", gen, masks)
            if i.rflags_modified:
                for cc in ("e", "ne", "b", "a", "l", "g"):
                    self.add(T.t_branch(code, cc), group, f"{i} | j{cc}", gen, nstates=24)
        self.covered[fm.key] = "forms"

    # -- x87

    def x87_form(self, fm: Form, group: str):
        for raw in pick(self.rng, fm.instances, self.k):
            raw = relocate_absolute(raw)
            i = decode(raw)
            mn = mnemonic(i)
            if mn in ("frstor", "fldenv", "fnsave", "fnstenv"):
                self.skipped["x87 environment: covered by gen_x87 round trips"].append((group, fm.count))
                self.covered[fm.key] = "x87 edge"
                return
            gpr = {}
            masks = {}
            if mn in ("fnstsw", "fstsw", "fnstcw", "fstcw") and mem_op(i) is not None:
                # Stored to a fixed slot so that the status word bits that
                # are not modelled (exception flags, C1) can be masked.
                i.memory_base = ix.Register.NONE
                i.memory_index = ix.Register.NONE
                i.memory_displacement = SLOT_AX
                enc = ix.Encoder(32)
                enc.encode(i, 0)
                raw = bytes(enc.take_buffer())
                i = decode(raw)
                if mn in ("fnstsw", "fstsw"):
                    masks[SLOT_AX] = 0xFFFF7D00
            elif mn in ("fnstsw", "fstsw"):
                gpr[EAX] = 0xFFFF7D00
            need, push = x87_info(i)
            mo = mem_op(i)
            wrap = mo is not None and mo.base == ESP
            if wrap:
                mo.esp_delta = 4 - T.ESP_SHIFT
            cons = []
            if mo is not None:
                cons.append(c_ptr(mo))
                kind = x87_mem_kind(mn, mo.size)
                if kind == "cw":
                    cons.append(c_membytes(mo, cw_value))
                elif kind is not None:
                    cons.append(c_memval(mo, kind))
            rounding = 0 if mn not in ("fist", "fistp", "frndint", "fldcw") else None
            if mn == "fscale":
                # Scale factors the game's exp() produces; huge ones only
                # test the exponent range (gen_x87).
                cons.append(scale_st1)
            elif mn in ("fprem", "fprem1"):
                # Quotients below 2^50: larger ones are known differences
                # with their own x87 tests.
                cons.append(fprem_operands)
            elif mn in ("fsin", "fcos", "fptan", "fsincos", "fpatan", "fyl2x", "fyl2xp1", "f2xm1"):
                cons.append(lambda rng, st, mn=mn: st_operand(st, x87_operand(mn, rng)))
            gen = StateGen(cons, x87=x87_state(need, 8 - push, rc=rounding))
            code = [byte_line(raw) + f"  # {i}"]
            opts = OPT_X87
            native = None
            if mo is None and mn not in X87_NO_NATIVE:
                opts |= OPT_NATIVE
                native = raw
            self.tests.append(Test(T.t_plain(code, wrap), "forms", group, f"{i}", gen, masks, gpr, opts,
                                   native=native, sw_mask=self.sw_mask(mn, native is not None)))
            if mn in ("fcom", "fcomp", "fcompp", "fucom", "fucomp", "fucompp", "ficom", "ficomp", "ftst",
                      "fxam"):
                # fnstsw ax + sahf / test ah: the compiled comparison idioms.
                gpr = {EAX: 0xFFFF7D00}
                snip, masks = T.t_setcc(code + ["fnstsw ax", "sahf"], set(), wrap)
                self.add(snip, group, f"{i} | fnstsw+sahf", gen, masks, opts=OPT_X87, gpr=gpr)
                for m in (0x01, 0x05, 0x40, 0x41, 0x44, 0x45):
                    snip, masks = T.t_setcc(code + ["fnstsw ax", f"test ah, {m:#x}"], set(), wrap)
                    self.add(snip, group, f"{i} | fnstsw+test ah,{m:#x}", gen, masks, opts=OPT_X87, gpr=gpr)
                    for cc in ("e", "ne", "p", "np"):
                        self.add(T.t_branch(code + ["fnstsw ax", f"test ah, {m:#x}"], cc, wrap), group,
                                 f"{i} | test ah,{m:#x} j{cc}", gen, opts=OPT_X87, gpr=gpr, nstates=24)
        self.covered[fm.key] = "forms"


def generate(game_dir: str, cache_dir: str, rng: random.Random,
             instances: int = 6) -> tuple[list[Test], FormTests, dict]:
    forms = collect_forms(game_dir, cache_dir)
    ft = FormTests(rng, instances)
    for key in sorted(forms, key=lambda k: -forms[k].count):
        ft.form(forms[key])
    return ft.tests, ft, forms
