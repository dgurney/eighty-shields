"""Synthetic sweep over the integer instructions the lifter translates, in
every operand size and operand kind, with register operands drawn to
include the same register twice and the low/high bytes of one register.
Most of these encodings never occur in the game; the sweep checks the lifter
itself, beyond the forms the game uses."""

from __future__ import annotations

import random

from . import templates as T
from .harness import CCS, CC_FLAGS, ECX, ESI, StateGen, Test
from .isa import MemOp, undefined_flags
from .values import c_div, c_ptr, c_reg_part

R8 = ["al", "cl", "dl", "bl", "ah", "ch", "dh", "bh"]
R16 = ["ax", "cx", "dx", "bx", "bp", "si", "di"]
R32 = ["eax", "ecx", "edx", "ebx", "ebp", "esi", "edi"]
REGS = {8: R8, 16: R16, 32: R32}
PTR = {8: "byte", 16: "word", 32: "dword"}
FULL = {r: k for k, rs in ((0, ("al", "ah", "ax", "eax")), (1, ("cl", "ch", "cx", "ecx")),
                           (2, ("dl", "dh", "dx", "edx")), (3, ("bl", "bh", "bx", "ebx")), (5, ("bp", "ebp")),
                           (6, ("si", "esi")), (7, ("di", "edi")))
        for r in rs}
MEM = MemOp(ESI, None, 1, 0x10, 4, "ds")


def pairs(rng: random.Random, bits: int, n: int = 4) -> list[tuple[str, str]]:
    """Register pairs: identical, sharing a full register, and random."""
    rs = REGS[bits]
    out = [(rs[0], rs[0]), (rs[1], rs[2])]
    if bits == 8:
        out += [("al", "ah"), ("ch", "cl")]
    else:
        out += [(rs[3], rs[3])]
    while len(out) < n + 2:
        out.append((rng.choice(rs), rng.choice(rs)))
    return out


class Sweep:
    def __init__(self, rng: random.Random):
        self.rng = rng
        self.tests: list[Test] = []
        self.cursor = 0

    def add(self, group: str, code: str, cons=(), undef=frozenset(), mem=False, traps=False):
        if mem:
            code = code.replace("MEM", "[esi+0x10]")
            cons = [c_ptr(MEM)] + list(cons)
        gen = StateGen(list(cons))
        undef = set(undef)
        snip, masks = T.t_setcc([code], undef)
        self.tests.append(Test(snip, "sweep", group, code + " | setcc", gen, masks, traps=traps))
        snip, masks = T.t_successor([code], undef)
        self.tests.append(Test(snip, "sweep", group, code + " | successor", gen, masks, traps=traps))
        if "cf" not in undef:
            for s in T.t_carry([code]):
                self.tests.append(Test(s, "sweep", group, code + " | carry", gen, traps=traps))
        for k in range(2):
            cc = CCS[self.cursor % 16]
            self.cursor += 1
            if not CC_FLAGS[cc] & undef:
                self.tests.append(Test(T.t_branch([code], cc), "sweep", group, code + f" | j{cc}", gen, nstates=24,
                                        traps=traps))

    def generate(self) -> list[Test]:
        rng = self.rng
        binops = ["add", "or", "adc", "sbb", "and", "sub", "xor", "cmp", "test", "mov", "xchg", "xadd", "cmpxchg"]
        for bits in (8, 16, 32):
            p = PTR[bits]
            for op in binops:
                for a, b in pairs(rng, bits):
                    self.add(f"{op} r{bits}, r{bits}", f"{op} {a}, {b}")
                self.add(f"{op} m{bits}, r{bits}", f"{op} {p} ptr MEM, {REGS[bits][1]}", mem=True)
                if op not in ("xchg", "xadd", "cmpxchg"):
                    self.add(f"{op} r{bits}, m{bits}", f"{op} {REGS[bits][2]}, {p} ptr MEM", mem=True)
                    for imm in (0, 1, -1, 0x7F, -0x80, (1 << (bits - 1)) - 1):
                        self.add(f"{op} r{bits}, imm", f"{op} {rng.choice(REGS[bits])}, {imm}")
                    self.add(f"{op} m{bits}, imm", f"{op} {p} ptr MEM, {rng.choice((1, -1, 0x55))}", mem=True)
            for op in ("inc", "dec", "neg", "not"):
                for r in REGS[bits]:
                    self.add(f"{op} r{bits}", f"{op} {r}")
                self.add(f"{op} m{bits}", f"{op} {p} ptr MEM", mem=True)
            for op in ("mul", "imul"):
                for r in REGS[bits]:
                    self.add(f"{op} r{bits}", f"{op} {r}", undef={"sf", "zf", "pf"})
                self.add(f"{op} m{bits}", f"{op} {p} ptr MEM", undef={"sf", "zf", "pf"}, mem=True)
            for op in ("div", "idiv"):
                for r in REGS[bits]:
                    fr = FULL[r]
                    # Unsigned division by the dividend's high half always overflows.
                    self.add(f"{op} r{bits}", f"{op} {r}", [c_div(bits, op == "idiv", fr, 8 if r[1] == "h" else 0,
                                                                 None)], undef={"cf", "of", "sf", "zf", "pf"},
                             traps=op == "div" and r in ("ah", "dx", "edx"))
            for op in ("rol", "ror", "rcl", "rcr", "shl", "shr", "sar"):
                for r in rng.sample(REGS[bits], 3):
                    for n in (1, 3, bits - 1, bits, bits + 1):
                        self.add(f"{op} r{bits}, imm", f"{op} {r}, {n}", undef=undefined_flags(op, bits, n & 31))
                    if r not in ("cl", "ch", "cx", "ecx"):
                        for lo, hi in ((1, 1), (2, 40)):
                            u = set()
                            for c in range(lo, hi + 1):
                                u |= undefined_flags(op, bits, c & 31)
                            self.add(f"{op} r{bits}, cl", f"{op} {r}, cl", [c_reg_part(ECX, lo, hi)], undef=u)
                    else:
                        u = set()
                        for c in range(256):
                            u |= undefined_flags(op, bits, c & 31)
                        self.add(f"{op} r{bits}, cl", f"{op} {r}, cl", undef=u)
            if bits > 8:
                for op in ("shld", "shrd"):
                    for a, b in pairs(rng, bits, 2):
                        for n in (1, 4, bits - 1):
                            if bits == 16 and n > 16:
                                continue
                            self.add(f"{op} r{bits}, r{bits}, imm", f"{op} {a}, {b}, {n}",
                                     undef=undefined_flags(op, bits, n))
                for op in ("bt", "bts", "btr", "btc"):
                    for a, b in pairs(rng, bits):
                        self.add(f"{op} r{bits}, r{bits}", f"{op} {a}, {b}", undef={"of", "sf", "pf"})
                    self.add(f"{op} r{bits}, imm", f"{op} {REGS[bits][0]}, {rng.randrange(64)}",
                             undef={"of", "sf", "pf"})
                for op in ("bsf", "bsr"):
                    for a, b in pairs(rng, bits):
                        self.add(f"{op} r{bits}, r{bits}", f"{op} {a}, {b}", undef={"cf", "of", "sf", "pf"})
                for a, b in pairs(rng, bits):
                    self.add(f"imul r{bits}, r{bits}", f"imul {a}, {b}", undef={"sf", "zf", "pf"})
                    self.add(f"imul r{bits}, r{bits}, imm", f"imul {a}, {b}, {rng.choice((3, -7, 0x7F, -1))}",
                             undef={"sf", "zf", "pf"})
                    for cc in ("e", "l", "b"):
                        self.add(f"cmov r{bits}, r{bits}", f"cmov{cc} {a}, {b}")
                for src in R8:
                    for dst in REGS[bits][:4]:
                        self.add(f"movzx/movsx r{bits}, r8", f"movzx {dst}, {src}")
                        self.add(f"movzx/movsx r{bits}, r8", f"movsx {dst}, {src}")
                for a, b in pairs(rng, bits):
                    self.add(f"lea r{bits}", f"lea {a}, [{FULL_NAME[b]}+{FULL_NAME[a]}*2+0x7ffffff0]")
            for r in R8:
                self.add("setcc r8", f"set{rng.choice(CCS)} {r}")
        for src in R16:
            for dst in R32[:4]:
                self.add("movzx/movsx r32, r16", f"movzx {dst}, {src}")
                self.add("movzx/movsx r32, r16", f"movsx {dst}, {src}")
        for r in R32:
            self.add("bswap", f"bswap {r}")
        return self.tests


FULL_NAME = {r: ["eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi"][k] for r, k in FULL.items()}


def generate(rng: random.Random) -> list[Test]:
    return Sweep(rng).generate()
