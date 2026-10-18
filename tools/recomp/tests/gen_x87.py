"""x87 tests: loads and stores of every format, arithmetic in all operand
forms, compares feeding fnstsw/sahf/test ah, fist/frndint under every
rounding mode, constants, transcendentals and the control/environment
instructions. Unicorn runs with precision control 53 bits (Windows'
default); register-only instructions are also run on the host CPU, which is
the reference where QEMU's x87 emulation is inexact."""

from __future__ import annotations

import math
import random
import struct


from . import templates as T
from .harness import (ABS, BINUTILS, EAX, OPT_NAN_ANY, OPT_NATIVE, OPT_X87, SLOT_AX, SW_ALL_CC, SW_C2, SW_CC,
                      StateGen, Test, hb)
from .values import dbits, fprem_operands, mem_value, rand_double, rand_int, x87_operand, x87_state

M1 = ABS + 0x200  # memory operands
M2 = ABS + 0x240
AX_MASK = 0xFFFF7D00  # fnstsw ax: TOP, C0, C2, C3 (exception flags and C1 are not modelled)
# Special-value variants of a group (values.SPECIAL_DOUBLES).
SPECIALS = (("class", " special values (NaN, infinity, zero)"),
            ("range", " special values (ends of the double range)"))


def assemble_one(line: str) -> bytes:
    """Machine code of a register-only x87 instruction (for the native oracle)."""
    import os
    import subprocess
    import tempfile

    with tempfile.TemporaryDirectory() as d:
        src, obj, out = (os.path.join(d, n) for n in ("a.s", "a.o", "a.bin"))
        with open(src, "w") as f:
            f.write(".intel_syntax noprefix\n.text\n" + line + "\n")
        subprocess.run([BINUTILS + "as", "--32", "-o", obj, src], check=True)
        subprocess.run([BINUTILS + "objcopy", "-O", "binary", "-j", ".text", obj, out], check=True)
        return open(out, "rb").read()


def c_mem(addr: int, kind: str, special: str | None = None, gen=None):
    def f(rng, st):
        st.write(addr, gen(rng) if gen else mem_value(rng, kind, special))
    return f


QUIET = 1 << 51


def nan_bits(rng: random.Random) -> int:
    """A quiet double NaN: either sign, real indefinite's significand or a
    random payload (small ones often, so two operands tie)."""
    sign = rng.getrandbits(1) << 63
    frac = 0 if rng.random() < 0.25 else rng.getrandbits(51) if rng.random() < 0.5 else rng.getrandbits(3)
    return sign | (0x7FF << 52) | QUIET | frac


def nan_operand(rng: random.Random) -> int:
    """Mostly NaNs, plus the values invalid operations need (infinities,
    zeros) and small integers, whose arithmetic is exact."""
    r = rng.random()
    if r < 0.55:
        return nan_bits(rng)
    if r < 0.75:
        return dbits(rng.choice((math.inf, -math.inf)))
    if r < 0.85:
        return dbits(rng.choice((0.0, -0.0)))
    return dbits(float(rng.randint(-9, 9)))


def half_values(rng: random.Random) -> float:
    """Values that exercise rounding: ties, near-ties, integer range limits."""
    r = rng.random()
    if r < 0.4:
        return rng.randint(-100000, 100000) + rng.choice((0.5, -0.5, 0.25, 0.75, 0.4999999999999999,
                                                          0.5000000000000001))
    if r < 0.7:
        lim = rng.choice((2.0 ** 15, 2.0 ** 31, 2.0 ** 63))
        return rng.choice((1, -1)) * (lim + rng.choice((-1.5, -1.0, -0.5, 0.0, 0.5, -0.25)))
    return rand_double(rng)


def trig_operand(rng: random.Random) -> float:
    """fsin/fcos operands except exactly +-2^63, for which Unicorn computes
    the function (the host CPU, like the lifter, reports out of range)."""
    while True:
        v = rand_double(rng) if rng.random() < 0.7 else rng.uniform(-1e6, 1e6)
        if abs(v) != 2.0 ** 63:
            return v


class X87:
    def __init__(self, rng: random.Random):
        self.rng = rng
        self.tests: list[Test] = []
        self._native_cache: dict[str, bytes] = {}

    def native(self, line: str) -> bytes:
        if line not in self._native_cache:
            self._native_cache[line] = assemble_one(line)
        return self._native_cache[line]

    def add(self, group, code: list[str], cons=(), depth=(0, 8), rc=0, special=None, sw_mask=0, gpr=None,
            masks=None, native: str | None = None, nan_any=False, pc=2, x87gen=None, nstates=None, desc=None):
        opts = OPT_X87 | (OPT_NAN_ANY if nan_any else 0)
        nat = None
        if native is not None:
            opts |= OPT_NATIVE
            nat = self.native(native)
        gen = StateGen(list(cons), x87=x87gen or x87_state(depth[0], depth[1], rc=rc, special=special, pc=pc))
        desc = desc or " ; ".join(code)
        self.tests.append(Test(T.t_plain(code), "x87", group, desc, gen, dict(masks or {}), dict(gpr or {}), opts,
                               nstates, native=nat, sw_mask=sw_mask))

    def flags_add(self, group, code: list[str], cons=(), depth=(2, 8), special=None, all_cc=True):
        """Comparison idioms: the result reaches EFLAGS through fnstsw/sahf."""
        gen = StateGen(list(cons), x87=x87_state(depth[0], depth[1], special=special))
        desc = " ; ".join(code)
        snip, masks = T.t_setcc(code, set())
        self.tests.append(Test(snip, "x87", group, desc + " | setcc", gen, masks, {EAX: AX_MASK}, OPT_X87))
        for cc in (T.CCS if all_cc else ("e", "ne", "p", "np", "b", "a")):
            self.tests.append(Test(T.t_branch(code, cc), "x87", group, desc + f" | j{cc}", gen, {}, {EAX: AX_MASK},
                                   OPT_X87, 24))

    # ---------------------------------------------------------------- cases

    def loads_stores(self):
        for kind, ptr in (("f32", "dword"), ("f64", "qword"), ("f80", "tbyte")):
            for special, suffix in ((None, ""),) + SPECIALS:
                self.add(f"fld m{kind[1:]}{suffix}", [f"fld {ptr} ptr [{hb(M1)}]"], [c_mem(M1, kind, special)],
                         depth=(0, 7), special=special, nan_any=special == "class")
        for ptr, bits in (("dword", 32), ("qword", 64), ("tbyte", 80)):
            for op in ("fst", "fstp"):
                if op == "fst" and bits == 80:
                    continue
                for special, suffix in ((None, ""),) + SPECIALS:
                    self.add(f"{op} m{bits}{suffix}", [f"{op} {ptr} ptr [{hb(M1)}]"], depth=(1, 8), special=special,
                             nan_any=special == "class")
        # Stores round to the destination format by the rounding control.
        for rc in range(4):
            self.add(f"fst m32 rounding mode {rc}", [f"fst dword ptr [{hb(M1)}]"], depth=(1, 8), rc=rc)
        for ptr, bits in (("word", 16), ("dword", 32), ("qword", 64)):
            if bits == 64:
                self.add("fild m64", [f"fild {ptr} ptr [{hb(M1)}]"], [c_mem(M1, "i64s")], depth=(0, 7))
                self.add("fild m64 above 2^53", [f"fild {ptr} ptr [{hb(M1)}]"], [c_mem(M1, "i64l")], depth=(0, 7))
            else:
                self.add(f"fild m{bits}", [f"fild {ptr} ptr [{hb(M1)}]"], [c_mem(M1, f"i{bits}")], depth=(0, 7))
            for op in ("fist", "fistp"):
                if op == "fist" and bits == 64:
                    continue
                for rc in range(4):
                    self.add(f"{op} m{bits} rounding mode {rc}", [f"{op} {ptr} ptr [{hb(M1)}]"], depth=(1, 8),
                             rc=rc, x87gen=self.tos(half_values, rc))
        for rc in range(4):
            self.add(f"frndint rounding mode {rc}", ["frndint"], depth=(1, 8), x87gen=self.tos(half_values, rc),
                     native="frndint")

    @staticmethod
    def tos(valuegen, rc, depth=(1, 8)):
        """x87 state whose ST(0) comes from `valuegen`."""
        base = x87_state(depth[0], depth[1], rc=rc)

        def f(rng, st):
            base(rng, st)
            cw, sw, tag, regs = st.x87
            regs[(sw >> 11) & 7] = dbits(valuegen(rng))
        return f

    def arithmetic(self):
        ops = ("fadd", "fsub", "fsubr", "fmul", "fdiv", "fdivr")
        for op in ops:
            for kind, ptr in (("f32", "dword"), ("f64", "qword")):
                self.add(f"{op} m{kind[1:]}", [f"{op} {ptr} ptr [{hb(M1)}]"], [c_mem(M1, kind)], depth=(1, 8))
            for k in (0, 1, 3, 7):
                self.add(f"{op} st, st(i)", [f"{op} st, st({k})"], depth=(k + 1, 8), native=f"{op} st, st({k})")
                if k:
                    self.add(f"{op} st(i), st", [f"{op} st({k}), st"], depth=(k + 1, 8), native=f"{op} st({k}), st")
                    self.add(f"{op}p st(i), st", [f"{op}p st({k}), st"], depth=(k + 1, 8),
                             native=f"{op}p st({k}), st")
            self.add(f"{op}p", [f"{op}p"], depth=(2, 8), native=f"{op}p")
            for ptr, bits in (("word", 16), ("dword", 32)):
                self.add(f"fi{op[1:]} m{bits}", [f"fi{op[1:]} {ptr} ptr [{hb(M1)}]"], [c_mem(M1, f"i{bits}")],
                         depth=(1, 8))
        # The double model rounds every result to nearest; the x87 honours
        # the rounding and precision controls (and has a wider exponent).
        for op in ops:
            for rc in (1, 2, 3):
                self.add(f"arithmetic under rounding mode {rc}", [f"{op} st, st(1)"], depth=(2, 8), rc=rc,
                         native=f"{op} st, st(1)")
            self.add("arithmetic with precision control 24", [f"{op} st, st(1)"], depth=(2, 8), pc=0,
                     native=f"{op} st, st(1)")
            self.add("arithmetic with precision control 64", [f"{op} st, st(1)"], depth=(2, 8), pc=3,
                     native=f"{op} st, st(1)")
            self.add("arithmetic on NaN, infinity and zero", [f"{op} st, st(1)"], depth=(2, 8), special="class",
                     native=f"{op} st, st(1)", nan_any=True)
            self.add("arithmetic beyond the double exponent range", [f"{op} st, st(1)"], depth=(2, 8),
                     special="range", native=f"{op} st, st(1)")
        self.add("fsqrt", ["fsqrt"], depth=(1, 8), native="fsqrt", nan_any=True)
        self.add("fsqrt with precision control 24", ["fsqrt"], depth=(1, 8), pc=0, native="fsqrt", nan_any=True)
        for op in ("fchs", "fabs", "fld1", "fldz"):
            d = (0, 7) if op.startswith("fld") else (1, 8)
            self.add(op, [op], depth=d, native=op)
        for op in ("fldpi", "fldl2e", "fldl2t", "fldlg2", "fldln2"):
            self.add("x87 constants", [op], depth=(0, 7), native=op)
            # Stored to a double, the constants round like the double model.
            self.add("x87 constants stored as double", [op, f"fstp qword ptr [{hb(M1)}]"], depth=(0, 7))
        for k in (1, 2, 7):
            self.add("fxch", [f"fxch st({k})"], depth=(k + 1, 8), native=f"fxch st({k})")
            if k < 7:
                self.add("fld st(i)", [f"fld st({k})"], depth=(k + 1, 7), native=f"fld st({k})")
            self.add("fst/fstp st(i)", [f"fstp st({k})"], depth=(k + 1, 8), native=f"fstp st({k})")
            self.add("fst/fstp st(i)", [f"fst st({k})"], depth=(k + 1, 8), native=f"fst st({k})")
        self.add("fxch", ["fxch"], depth=(2, 8), native="fxch")

    def compares(self):
        cmps = [("fcom", "fcom st(1)", 2), ("fcomp", "fcomp st(2)", 3), ("fcompp", "fcompp", 2),
                ("fucom", "fucom st(1)", 2), ("fucomp", "fucomp st(1)", 2), ("fucompp", "fucompp", 2),
                ("ftst", "ftst", 1), ("fxam", "fxam", 1)]
        for name, ins, need in cmps:
            # Compares also clear C1, which QEMU leaves alone; the host CPU
            # is the reference for these.
            for special, suffix in ((None, ""),) + SPECIALS:
                self.add(f"{name}{suffix}", [ins], depth=(need, 8), sw_mask=SW_ALL_CC, special=special, native=ins,
                         nan_any=special == "class", x87gen=self.equalish(need, special))
        for name, ptr, kind in (("fcom", "dword", "f32"), ("fcom", "qword", "f64"), ("fcomp", "dword", "f32"),
                                ("fcomp", "qword", "f64"), ("ficom", "word", "i16"), ("ficom", "dword", "i32"),
                                ("ficomp", "word", "i16"), ("ficomp", "dword", "i32")):
            self.add(f"{name} m{kind[1:]}", [f"{name} {ptr} ptr [{hb(M1)}]"], [c_mem(M1, kind)], depth=(1, 8),
                     sw_mask=SW_CC)
        # The idioms compiled code uses after a compare.
        tails = [["fnstsw ax", "sahf"]] + [["fnstsw ax", f"test ah, {m:#x}"] for m in (0x01, 0x05, 0x40, 0x41, 0x44,
                                                                                        0x45)]
        tails += [["fnstsw ax", "and ah, 0x45", "cmp ah, 0x40"], ["fnstsw ax", "and ah, 0x41", "cmp ah, 1"]]
        for name, ins, need in cmps[:-1]:
            for tail in tails:
                for special, suffix in ((None, ""),) + SPECIALS:
                    self.flags_add(f"{name} + {' ; '.join(tail)}{suffix}", [ins] + tail, depth=(need, 8),
                                   special=special, all_cc=not special)
        for tail in tails:
            self.flags_add(f"fcomp m64 + {' ; '.join(tail)}", [f"fcomp qword ptr [{hb(M1)}]"] + tail,
                           [c_mem(M1, "f64", gen=self.near_tos)], depth=(1, 8))

    def equalish(self, need, special):
        """Compares need equal operands now and then."""
        base = x87_state(need, 8, special=special)

        def f(rng, st):
            base(rng, st)
            if need >= 2 and rng.random() < 0.3:
                cw, sw, tag, regs = st.x87
                top = (sw >> 11) & 7
                regs[(top + 1) & 7] = regs[top]
                if need >= 3 and rng.random() < 0.5:
                    regs[(top + 2) & 7] = regs[top]
        return f

    def near_tos(self, rng):
        return struct.pack("<d", rng.choice((0.0, 1.0, -1.0, 0.5, rand_double(rng))))

    def transcendental(self):
        """Approximated with libm (see the verification notes); the host CPU
        is the reference."""
        for op, need, push in (("fsin", 1, 0), ("fcos", 1, 0), ("fptan", 1, 1), ("fsincos", 1, 1),
                               ("fpatan", 2, 0), ("fyl2x", 2, 0), ("fyl2xp1", 2, 0), ("f2xm1", 1, 0),
                               ("fxtract", 1, 1)):
            mask = SW_C2 if op in ("fsin", "fcos", "fptan", "fsincos") else 0
            self.add(f"{op}", [op], depth=(need, 8 - push), sw_mask=mask, native=op, nan_any=True,
                     x87gen=self.trig_args(need, push, op))
        # Quotients from 2^52 have inexact quotient bits; exponents 64 and
        # more apart take the x87 several steps.
        for op in ("fprem", "fprem1"):
            for group, diff in (("large quotients", (53, 62)), ("partial remainders", (64, 200))):
                self.add(f"{op} {group}", [op], depth=(2, 8), sw_mask=SW_ALL_CC, native=op,
                         x87gen=self.fprem_args(diff))
        self.add("fscale", ["fscale"], depth=(2, 8), native="fscale", x87gen=self.scale_args)
        self.add("fscale exponent range", ["fscale"], depth=(2, 8), native="fscale", special="range")
        # Every pairing of special operands, one test each. Only a NaN from
        # two NaN operands may differ: which one propagates is the double
        # model's choice. 2^-1070 is a double subnormal that stays exact
        # scaled by 2^-2 (results beyond the double range are known
        # differences).
        specials = (0.0, -0.0, math.inf, -math.inf, math.nan, -math.nan)
        for x in specials + (1.5, -3.0, math.ldexp(1, -1070)):
            for s in specials + (2.5, -2.5, 1e300, -1e300):
                self.add("fscale", ["fscale"], native="fscale", nstates=4, nan_any=math.isnan(x) and math.isnan(s),
                         x87gen=self.operands((x, s), (2, 8)), desc=f"fscale with st0={x!r}, st1={s!r}")
        for x in specials + (-3.0, 5e-324, 1e300):
            self.add("fxtract", ["fxtract"], native="fxtract", nstates=4, x87gen=self.operands((x,), (1, 7)),
                     desc=f"fxtract with st0={x!r}")
        # The CRT's exp(): fld st; frndint; fsubr st(1),st; fxch; fchs; f2xm1; fld1; faddp; fscale; fstp st(1)
        seq = ["fld st(0)", "frndint", "fsubr st(1), st", "fxch", "fchs", "f2xm1", "fld1", "faddp", "fscale",
               "fstp st(1)"]
        self.add("CRT exp() core", seq + [f"fstp qword ptr [{hb(M1)}]"],
                 x87gen=self.tos(lambda rng: rng.uniform(-60, 60), 0, (1, 6)))
        self.add("CRT exp() core on the host CPU", seq, native="\n".join(seq),
                 x87gen=self.tos(lambda rng: rng.uniform(-60, 60), 0, (1, 6)), nstates=2000)
        # The CRT's sin()/cos() argument check: f<op>; fnstsw ax; sahf; jp reduce
        for op in ("fsin", "fcos"):
            self.flags_add(f"{op} + fnstsw ax ; sahf", [op, "fnstsw ax", "sahf"], depth=(1, 8), all_cc=False)
            self.tests[-1].gen.x87 = self.tos(trig_operand, 0)
            # (Unicorn computes the function for exactly +-2^63, which the
            # host CPU treats as out of range like any larger operand.)
            self.flags_add(f"{op} + fnstsw ax ; sahf (|x| > 2^63)", [op, "fnstsw ax", "sahf"], depth=(1, 8),
                           all_cc=False)
            self.tests[-1].gen.x87 = self.tos(lambda rng: rng.choice((1e19, -3e20, 2.0 ** 64, 1e300)), 0)
            self.add(f"{op} out of range", [op], depth=(1, 8), sw_mask=SW_C2, native=op,
                     x87gen=self.tos(lambda rng: rng.choice((2.0 ** 63, -2.0 ** 63, 2.0 ** 63 - 1024, 1e19,
                                                             -1e300)), 0))
        # A C2 left set by an earlier instruction must not leak through.
        for op in ("fsin", "fcos"):
            self.flags_add(f"fxam ; {op} + fnstsw ax ; sahf", ["fxam", op, "fnstsw ax", "sahf"], depth=(1, 8),
                           all_cc=False)
            self.tests[-1].gen.x87 = self.tos(trig_operand, 0)
        # fprem/fprem1 reduce at most 63 bits of exponent per step; the CRT
        # repeats them until C2 clears.
        for op in ("fprem", "fprem1"):
            # The quotient bits (C0, C3, C1) are exact for quotients below
            # 2^52 (see the quotient-bit tests); the CRT only tests C2.
            loop = f"1: {op}\nfnstsw ax\nsahf\njp 1b"
            self.add(f"{op} loop", [f"1: {op}", "fnstsw ax", "sahf", "jp 1b"], depth=(2, 8), sw_mask=SW_C2,
                     native=loop, gpr={EAX: 0})
            self.add(f"{op} quotient bits", [op], sw_mask=SW_ALL_CC, native=op, x87gen=self.fprem_args(None))

    @staticmethod
    def fprem_args(diff):
        base = x87_state(2, 8)

        def f(rng, st):
            base(rng, st)
            fprem_operands(rng, st, diff)
        return f

    @staticmethod
    def trig_args(need, push, op):
        base = x87_state(need, 8 - push)

        def f(rng, st):
            base(rng, st)
            cw, sw, tag, regs = st.x87
            regs[(sw >> 11) & 7] = dbits(x87_operand(op, rng))
        return f

    @staticmethod
    def operands(values, depth):
        """x87 state whose ST(0), ST(1), ... are `values`."""
        base = x87_state(*depth)

        def f(rng, st):
            base(rng, st)
            cw, sw, tag, regs = st.x87
            for k, v in enumerate(values):
                regs[((sw >> 11) + k) & 7] = dbits(v)
        return f

    def scale_args(self, rng, st):
        x87_state(2, 8)(rng, st)
        cw, sw, tag, regs = st.x87
        regs[((sw >> 11) + 1) & 7] = dbits(rng.randint(-60, 60) + rng.choice((0.0, 0.5, -0.5)))

    def control(self):
        for v in (0x027F, 0x067F, 0x0A7F, 0x0E7F, 0x007F):
            self.add("fldcw", [f"fldcw word ptr [{hb(M1)}]", "fld1", "fadd st, st(1)", f"fistp dword ptr [{hb(M2)}]"],
                     [c_mem(M1, "", gen=lambda rng, v=v: v.to_bytes(2, "little"))], depth=(1, 6))
        self.add("fnstcw", [f"fnstcw word ptr [{hb(M1)}]"], rc=None)
        self.add("fnstsw m16", ["fnstsw word ptr [%s]" % hb(SLOT_AX)], masks={SLOT_AX: AX_MASK})
        self.add("fnstsw ax", ["fnstsw ax"], gpr={EAX: AX_MASK})
        self.add("fnclex", ["fnclex", "fnstsw ax"], gpr={EAX: AX_MASK}, sw_mask=SW_ALL_CC)
        self.add("fninit", ["fninit", "fnstsw ax", f"fnstcw word ptr [{hb(M1)}]"], gpr={EAX: AX_MASK},
                 sw_mask=SW_ALL_CC)
        self.add("ffree", ["ffree st(1)"], depth=(2, 8))
        self.add("fincstp/fdecstp", ["fincstp"], depth=(1, 8))
        self.add("fincstp/fdecstp", ["fdecstp"], depth=(0, 7))
        self.add("fnstenv/fldenv round trip", [f"fnstenv [{hb(M1)}]", "fld1", "fld1", f"fldenv [{hb(M1)}]"],
                 depth=(0, 6), sw_mask=SW_ALL_CC, masks=self.env_masks(M1))
        self.add("fnsave/frstor round trip", [f"fnsave [{hb(M1)}]", "fld1", "fldpi", f"frstor [{hb(M1)}]"],
                 depth=(0, 8), sw_mask=SW_ALL_CC, masks=self.env_masks(M1))

    @staticmethod
    def env_masks(addr):
        # The stored environment: control word, status word (TOP, C0-C3)
        # and tag word; instruction/operand pointers are not modelled.
        m = {addr: 0x0000FFFF, addr + 4: AX_MASK & 0xFFFF, addr + 8: 0}
        for k in range(12, 28, 4):
            m[addr + k] = 0
        return m

    def sequences(self):
        """Compiled-code patterns."""
        a, b, c = ABS + 0x300, ABS + 0x308, ABS + 0x310
        vals = [c_mem(a, "f64"), c_mem(b, "f64"), c_mem(c, "f32")]
        self.add("expression", [f"fld qword ptr [{hb(a)}]", f"fmul qword ptr [{hb(b)}]", f"fadd dword ptr [{hb(c)}]",
                                f"fstp qword ptr [{hb(a + 0x40)}]"], vals, depth=(0, 6))
        self.add("expression", [f"fld qword ptr [{hb(a)}]", f"fld qword ptr [{hb(b)}]", "fld st(1)", "fmul st, st(1)",
                                "fsubrp st(2), st", "fdivp st(1), st", f"fstp dword ptr [{hb(a + 0x40)}]"], vals,
                 depth=(0, 5))
        self.add("expression", [f"fild dword ptr [{hb(a)}]", f"fidiv dword ptr [{hb(b)}]",
                                f"fistp dword ptr [{hb(a + 0x40)}]"],
                 [c_mem(a, "i32"), c_mem(b, "", gen=lambda rng: (rand_int(rng, 32) | 1).to_bytes(4, "little",
                                                                                                 signed=True))],
                 depth=(0, 7))
        # MSVC's _ftol: truncating conversion through the control word.
        ftol = ["fnstcw word ptr [esp-4]", "mov ax, word ptr [esp-4]", "or ah, 0x0c", "mov word ptr [esp-8], ax",
                "fldcw word ptr [esp-8]", "fistp qword ptr [esp-16]", "fldcw word ptr [esp-4]",
                "mov eax, dword ptr [esp-16]", "mov edx, dword ptr [esp-12]"]
        self.add("_ftol", ftol, depth=(1, 8), x87gen=self.tos(half_values, 0))
        # 80-bit spills of x87 temporaries.
        self.add("80-bit spill", [f"fstp tbyte ptr [{hb(a)}]", "fld1", f"fld tbyte ptr [{hb(a)}]", "fmulp"],
                 depth=(1, 7))

    @staticmethod
    def nan_stack(need, one_nan=False, values=nan_operand, push=0):
        """A stack of need..8-push registers, ST(0)..ST(need-1) from
        `values`; ST(1) is now and then ST(0) with
        the other sign (equal significands). one_nan: at least one operand
        is a NaN, so the result is a propagated NaN, not a libm value.
        Register NaNs are quiet: the model's loads quiet signalling NaNs."""
        base = x87_state(need, 8 - push)

        def f(rng, st):
            base(rng, st)
            cw, sw, tag, regs = st.x87
            top = (sw >> 11) & 7
            for k in range(need):
                regs[(top + k) & 7] = values(rng)
            if need >= 2 and rng.random() < 0.2:
                regs[(top + 1) & 7] = regs[top] ^ (1 << 63)
            if one_nan:
                regs[(top + rng.randrange(need)) & 7] = nan_bits(rng)
        return f

    def nans(self):
        """NaN bit patterns, compared exactly: the x87's propagation rules
        (the larger significand, then the positive sign), the default NaN
        (real indefinite) of invalid operations, and the sign through loads,
        stores, fchs, fabs and fxam. Signalling NaNs only reach the model's
        registers as memory operands, where QEMU quiets them before choosing
        (the x87 prefers the quiet operand) and does not quiet them on load;
        guest_test checks those cases."""
        for op in ("fadd", "fsub", "fsubr", "fmul", "fdiv", "fdivr"):
            self.add("NaN propagation: arithmetic", [f"{op} st, st(1)"], native=f"{op} st, st(1)",
                     x87gen=self.nan_stack(2))
            self.add("NaN propagation: arithmetic", [f"{op}p st(1), st"], native=f"{op}p st(1), st",
                     x87gen=self.nan_stack(2))
            for ptr, fmt in (("qword", "<Q"), ("dword", "<I")):
                def mem(rng, fmt=fmt):
                    v = nan_operand(rng)
                    if fmt == "<I":
                        v = struct.unpack("<I", struct.pack("<f", struct.unpack("<d", struct.pack("<Q", v))[0]))[0]
                    return struct.pack(fmt, v)
                self.add("NaN propagation: arithmetic with memory", [f"{op} {ptr} ptr [{hb(M1)}]"],
                         [c_mem(M1, "", gen=mem)], x87gen=self.nan_stack(1))
        for op in ("fsqrt", "fchs", "fabs", "frndint", "fxtract"):
            self.add("NaN propagation: one operand", [op], native=op,
                     x87gen=self.nan_stack(1, push=op == "fxtract"))
        for op in ("f2xm1", "fsin", "fcos", "fptan", "fsincos"):
            self.add("NaN propagation: one operand", [op], native=op,
                     x87gen=self.nan_stack(1, one_nan=True, push=op in ("fptan", "fsincos")))
        self.add("NaN propagation: fxam sign", ["fxam"], native="fxam", sw_mask=SW_ALL_CC, x87gen=self.nan_stack(1))
        for op in ("fscale", "fprem", "fprem1", "fpatan", "fyl2x", "fyl2xp1"):
            self.add("NaN propagation: two operands", [op], native=op, x87gen=self.nan_stack(2, one_nan=True))
        # Invalid operations whose operands are not NaNs.
        neg = lambda rng: dbits(rng.choice((-1.0, -2.5, -math.inf)))
        inf = lambda rng: dbits(rng.choice((math.inf, -math.inf)))
        for op in ("fsqrt", "fyl2x"):
            self.add("NaN propagation: invalid operation", [op], native=op, x87gen=self.nan_stack(2, values=neg))
        for op in ("fsin", "fcos", "fptan", "fsincos", "fprem", "fprem1"):
            self.add("NaN propagation: invalid operation", [op], native=op,
                     x87gen=self.nan_stack(2, values=inf, push=1))
        # Stores and loads keep the sign and the payload; 80-bit stores only
        # sign, exponent and the top two significand bits (the model's
        # registers hold double payloads).
        self.add("NaN propagation: stores", [f"fst qword ptr [{hb(M1)}]"], x87gen=self.nan_stack(1))
        self.add("NaN propagation: stores", [f"fst dword ptr [{hb(M1)}]"], x87gen=self.nan_stack(1))
        self.add("NaN propagation: stores", [f"fstp tbyte ptr [{hb(M1)}]"], x87gen=self.nan_stack(1),
                 masks={M1: 0, M1 + 4: 0xC0000000})
        self.add("NaN propagation: loads", [f"fld qword ptr [{hb(M1)}]", f"fstp qword ptr [{hb(M2)}]"],
                 [c_mem(M1, "", gen=lambda rng: struct.pack("<Q", nan_bits(rng)))], depth=(0, 7))
        self.add("NaN propagation: loads", [f"fld dword ptr [{hb(M1)}]"],
                 [c_mem(M1, "", gen=lambda rng: struct.pack("<I", 0x7FC00000 | rng.getrandbits(1) << 31 |
                                                            rng.getrandbits(22)))], depth=(0, 7))
        self.add("NaN propagation: loads", [f"fld tbyte ptr [{hb(M1)}]"],
                 [c_mem(M1, "", gen=lambda rng: (0xC000000000000000).to_bytes(8, "little") +
                        (0x7FFF | rng.getrandbits(1) << 15).to_bytes(2, "little"))], depth=(0, 7))

    def generate(self) -> list[Test]:
        for f in (self.loads_stores, self.arithmetic, self.compares, self.transcendental, self.control,
                  self.sequences, self.nans):
            f()
        return self.tests


def generate(rng: random.Random) -> list[Test]:
    return X87(rng).generate()
