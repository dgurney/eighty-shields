"""Value distributions and state constraints shared by the generators."""

from __future__ import annotations

import math
import random
import struct

from .harness import (DATA, DATA_SIZE, EAX, ECX, EDX, ESP, FS_BASE, M32, State, data_target, stack_ptr)
from .isa import MemOp

# ----------------------------------------------------------------- floats

EDGE_DOUBLES = [0.0, -0.0, 1.0, -1.0, 0.5, -0.5, 1.5, -1.5, 2.5, -2.5, 3.5, 0.1, 1 / 3, 2 / 3, 1e-5,
                2.0 ** 31 - 1, 2.0 ** 31 - 0.5, 2.0 ** 31, 2.0 ** 31 + 0.5, -2.0 ** 31, -2.0 ** 31 - 0.5,
                -2.0 ** 31 - 1, 32767.0, 32767.5, 32768.0, -32768.0, -32768.5, -32769.0, 2.0 ** 52 + 0.5,
                2.0 ** 53, 2.0 ** 53 + 2, 2.0 ** 62, 2.0 ** 63, -2.0 ** 63, 1e15 + 0.5, 4503599627370495.5,
                65535.0, 255.5, 1e10, -1e10, 100.0, 1000.0]
# Special values, by what the double model does with them: NaN, infinities and
# zeros behave exactly as on the x87; values near the ends of the double
# range give results the x87 holds in its wider exponent range.
SPECIAL_DOUBLES = {
    "class": [math.inf, -math.inf, math.nan, -math.nan, 0.0, -0.0],
    "range": [1e300, -1e300, 1e-300, -1e-300, 5e-324, -5e-324, 2.2250738585072014e-308, 2.2250738585072009e-308,
              1.7976931348623157e308, -1.7976931348623157e308, 1e-310],
}


def rand_double(rng: random.Random, special: str | None = None) -> float:
    """special: None, "class" or "range" (SPECIAL_DOUBLES), drawn in about
    a third of the values."""
    r = rng.random()
    if special and r < 0.3:
        return rng.choice(SPECIAL_DOUBLES[special])
    r = rng.random()
    if r < 0.15:
        return float(rng.randint(-100, 100))
    if r < 0.27:
        return rng.randint(-1000, 1000) + rng.choice((0.5, 0.25, 0.75, -0.5))
    if r < 0.40:
        return rng.choice(EDGE_DOUBLES)
    if r < 0.85:
        m = 1.0 + rng.random()
        e = rng.randint(-40, 40)
        return math.ldexp(m, e) * rng.choice((1, -1))
    return rng.uniform(-1e4, 1e4)


def f32(v: float) -> float:
    try:
        return struct.unpack("<f", struct.pack("<f", v))[0]
    except OverflowError:
        return math.copysign(math.inf, v)


def dbits(v: float) -> int:
    return struct.unpack("<Q", struct.pack("<d", v))[0]


def f80_bytes(v: float) -> bytes:
    """Exact 80-bit extended encoding of a double."""
    b = dbits(v)
    sign = 0x8000 if b >> 63 else 0
    exp = (b >> 52) & 0x7FF
    frac = b & ((1 << 52) - 1)
    if exp == 0x7FF:
        mant, se = (1 << 63) | (frac << 11), sign | 0x7FFF
    elif exp == 0:
        if frac == 0:
            mant, se = 0, sign
        else:
            sh = 64 - frac.bit_length()
            mant, se = frac << sh, sign | (15372 - sh)
    else:
        mant, se = (1 << 63) | (frac << 11), sign | (exp - 1023 + 16383)
    return struct.pack("<QH", mant, se)


EDGE_INTS = {
    16: [0, 1, -1, 2, -2, 0x7FFF, -0x8000, 0x7FFE, -0x7FFF, 100, -100, 255, 256],
    32: [0, 1, -1, 2, 0x7FFFFFFF, -0x80000000, 0x7FFFFFFE, -0x7FFFFFFF, 1 << 24, (1 << 24) + 1, 1000000, -1000000],
    64: [0, 1, -1, (1 << 53), (1 << 53) + 1, -(1 << 53) - 1, (1 << 62) + 1, (1 << 63) - 1, -(1 << 63),
         0x7FFFFFFF, -0x80000000, 1 << 32, (1 << 32) + 1, 1234567890123456789],
}


def rand_int64(rng: random.Random, large: bool) -> int:
    """fild m64 operands: exact in a double (|v| <= 2^53) or not (above)."""
    while True:
        v = rand_int(rng, 64)
        if large and rng.random() < 0.6:
            v = rng.choice((1, -1)) * rng.randrange((1 << 53) + 1, 1 << 63)
        if (abs(v) > 1 << 53) == large:
            return v


def rand_int(rng: random.Random, bits: int) -> int:
    r = rng.random()
    if r < 0.3:
        return rng.choice(EDGE_INTS[bits])
    if r < 0.6:
        return rng.randint(-1000, 1000)
    return rng.randint(-(1 << (bits - 1)), (1 << (bits - 1)) - 1) >> rng.randint(0, bits - 2)


def mem_value(rng: random.Random, kind: str, special: str | None = None) -> bytes:
    if kind == "f32":
        return struct.pack("<f", f32(rand_double(rng, special)))
    if kind == "f64":
        return struct.pack("<d", rand_double(rng, special))
    if kind == "f80":
        return f80_bytes(rand_double(rng, special))
    if kind in ("i64s", "i64l"):
        return (rand_int64(rng, kind == "i64l") & ((1 << 64) - 1)).to_bytes(8, "little")
    if kind in ("i16", "i32", "i64"):
        bits = int(kind[1:])
        return (rand_int(rng, bits) & ((1 << bits) - 1)).to_bytes(bits // 8, "little")
    raise ValueError(kind)


# ------------------------------------------------------------ x87 state


def x87_state(min_depth: int, max_depth: int, rc=0, special: str | None = None, pc: int = 2, c1: bool = True,
              avoid_2p63: bool = False, exceptions: bool = False):
    """Random x87 stack of min_depth..max_depth valid registers. rc: rounding
    control (0..3) or None for random; special: see rand_double. c1: whether
    C1 may start set. avoid_2p63: no +-2^63, which QEMU's fsin/fcos/fptan/
    fsincos take as in range. exceptions: whether the exception flags (IE to
    PE, all masked) may start set."""

    def f(rng: random.Random, st: State):
        depth = rng.randint(min_depth, max_depth)
        top = rng.randrange(8)
        mode = rng.randrange(4) if rc is None else rc
        cw = 0x007F | (pc << 8) | (mode << 10)
        sw = top << 11
        for bit in (0x100, 0x200, 0x400, 0x4000):  # C0, C1, C2, C3
            if rng.random() < 0.5 and (c1 or bit != 0x200):
                sw |= bit
        if exceptions:
            sw |= rng.getrandbits(6)
        tag = 0
        regs = []
        for p in range(8):
            rel = (p - top) & 7
            if rel >= depth:
                tag |= 3 << (2 * p)
            v = rand_double(rng, special)
            regs.append(dbits(v / 2 if avoid_2p63 and abs(v) == 2.0 ** 63 else v))
        st.x87 = (cw, sw, tag, regs)

    return f


# ------------------------------------------------------------ constraints


def ea(st: State, mo: MemOp) -> int:
    a = mo.disp
    if mo.base == ESP:
        a += st.regs[ESP] + mo.esp_delta
    elif mo.base is not None:
        a += st.regs[mo.base]
    if mo.index is not None:
        a += st.regs[mo.index] * mo.scale
    if mo.seg == "fs":
        a += FS_BASE
    return a & M32


def c_ptr(mo: MemOp, region: str = "data"):
    """Point the memory operand into DATA (or the stack)."""

    def f(rng: random.Random, st: State):
        size = max(mo.size, 1)
        if mo.base == ESP:
            if mo.index is not None and mo.index != ESP:
                st.regs[mo.index] = rng.randint(0, 8)
            return
        if mo.base is None and mo.index is None:
            return
        t = data_target(rng, size) if region == "data" else stack_ptr(rng)
        if mo.index is None:
            st.regs[mo.base] = (t - mo.disp) & M32
        elif mo.base is None:
            st.regs[mo.index] = ((t - mo.disp) // mo.scale) & M32
        elif mo.base == mo.index:
            st.regs[mo.base] = ((t - mo.disp) // (mo.scale + 1)) & M32
        else:
            iv = rng.choice((0, 1, 2, 3, rng.randint(-8, 64)))
            st.regs[mo.index] = iv & M32
            st.regs[mo.base] = (t - mo.disp - iv * mo.scale) & M32

    return f


def c_memval(mo: MemOp, kind: str, special: str | None = None):
    def f(rng: random.Random, st: State):
        st.write(ea(st, mo), mem_value(rng, kind, special))

    return f


def c_membytes(mo: MemOp, gen):
    def f(rng: random.Random, st: State):
        st.write(ea(st, mo), gen(rng))

    return f


def c_reg(r: int, gen):
    def f(rng: random.Random, st: State):
        st.regs[r] = gen(rng) & M32

    return f


def c_reg_part(r: int, lo: int, hi: int, shift: int = 0, width: int = 8):
    """Set a byte (or word) of a register to a value in [lo, hi]."""

    def f(rng: random.Random, st: State):
        m = ((1 << width) - 1) << shift
        st.regs[r] = (st.regs[r] & ~m | (rng.randint(lo, hi) << shift) & m) & M32

    return f


def c_stack_regs(except_regs=(ESP,)):
    """All registers point into the stack (instructions that load ESP)."""

    def f(rng: random.Random, st: State):
        for r in range(8):
            if r not in except_regs:
                st.regs[r] = stack_ptr(rng)

    return f


def c_eflags(set_bits: int = 0, clear_bits: int = 0):
    def f(rng: random.Random, st: State):
        st.eflags = (st.eflags | set_bits) & ~clear_bits

    return f


def rand_divisor(rng: random.Random, bits: int, signed: bool) -> int:
    r = rng.random()
    if r < 0.3:
        d = rng.choice((1, 2, 3, 7, 10, 16, 100, 1000, -1, -2, -3, -10))
    elif r < 0.4:
        d = rng.choice(((1 << (bits - 1)) - 1, -(1 << (bits - 1)), (1 << bits) - 1))
    else:
        d = rng.getrandbits(bits) >> rng.randint(0, bits - 1)
        if signed and rng.random() < 0.5:
            d = -d
    d &= (1 << bits) - 1
    return d or 1


def tdiv(n: int, d: int) -> int:
    """Integer division truncating toward zero, like idiv."""
    q = abs(n) // abs(d)
    return q if (n < 0) == (d < 0) else -q


def c_div(bits: int, signed: bool, divisor_reg: int | None, divisor_shift: int, mo: MemOp | None):
    """Dividend/divisor pairs that do not overflow (most of the time)."""
    mask = (1 << bits) - 1

    def sx(v):
        return v - (1 << bits) if v >> (bits - 1) else v

    # The divisor is the dividend's high half (ah, dx, edx).
    high_half = divisor_reg == EDX if bits > 8 else divisor_reg == EAX and divisor_shift == 8

    def put(st: State, n: int):
        lo, hi = n & mask, (n >> bits) & mask
        if bits == 8:
            st.regs[EAX] = (st.regs[EAX] & ~0xFFFF) | (hi << 8) | lo
        elif bits == 16:
            st.regs[EAX] = (st.regs[EAX] & ~0xFFFF) | lo
            st.regs[EDX] = (st.regs[EDX] & ~0xFFFF) | hi
        else:
            st.regs[EAX], st.regs[EDX] = lo, hi

    def f(rng: random.Random, st: State):
        if rng.random() < 0.08:
            return  # leave random: usually #DE, which both sides must raise
        if high_half:
            # Unsigned, the quotient never fits. Signed, only -1 into a
            # dividend in [-2^(bits-1)+1, -1] does.
            if signed:
                put(st, mask << bits | rng.randrange((1 << (bits - 1)) + 1, 1 << bits))
            return
        if divisor_reg == EAX:
            return  # the divisor is the dividend's low half: random
        d = rand_divisor(rng, bits, signed)
        if mo is not None:
            st.write(ea(st, mo), d.to_bytes(bits // 8, "little"))
        else:
            m = mask << divisor_shift
            st.regs[divisor_reg] = (st.regs[divisor_reg] & ~m | d << divisor_shift) & M32
        for _ in range(20):
            if signed:
                ds = sx(d)
                q = rng.choice((0, 1, -1, rng.randint(-(1 << (bits - 1)), (1 << (bits - 1)) - 1),
                                rng.randint(-100, 100)))
                r = rng.randrange(abs(ds))
                n = q * ds
                if n < 0 or (n == 0 and rng.random() < 0.5):
                    r = -r
                n += r
                if not (-(1 << (2 * bits - 1)) <= n < (1 << (2 * bits - 1))):
                    continue
                if tdiv(n, ds) != q:
                    continue
                n &= (1 << (2 * bits)) - 1
            else:
                q = rng.choice((0, 1, rng.getrandbits(bits), rng.randint(0, 1000)))
                n = q * d + rng.randrange(d)
            break
        else:
            return
        put(st, n)

    return f


def c_string(mn: str, size: int, rep: str):
    """esi/edi into DATA, small counts, and matching data for scas/cmps."""
    base = mn[:4]

    def f(rng: random.Random, st: State):
        from .harness import EDI, ESI

        def ptr():
            p = DATA + rng.randrange(0x3000, DATA_SIZE - 0x3000)
            return p & ~(size - 1) if rng.random() < 0.8 else p

        st.regs[ESI] = ptr()
        st.regs[EDI] = ptr()
        if base == "movs" and rng.random() < 0.3:
            st.regs[EDI] = (st.regs[ESI] + rng.randint(-24, 24)) & M32  # overlapping copies
        n = rng.choice((0, 1, 2, 3, rng.randint(0, 40))) if rep else rng.randint(0, 40)
        if rep:
            st.regs[ECX] = n
        step = -size if st.eflags & 0x400 else size
        if base == "scas":
            acc = rng.choice((0, rng.getrandbits(8 * size)))
            st.regs[EAX] = (st.regs[EAX] & ~((1 << (8 * size)) - 1) | acc) & M32
            j = rng.randint(0, max(n, 1))
            for k in range(j):
                v = rng.getrandbits(8 * size)
                if v == acc:
                    v ^= 1
                st.write(st.regs[EDI] + k * step, v.to_bytes(size, "little"))
            st.write(st.regs[EDI] + j * step, acc.to_bytes(size, "little"))
        elif base == "cmps":
            j = rng.randint(0, max(n, 1))
            for k in range(j + 1):
                v = rng.getrandbits(8 * size)
                w = v if k < j or rng.random() < 0.3 else v ^ (1 << rng.randrange(8 * size))
                st.write(st.regs[ESI] + k * step, v.to_bytes(size, "little"))
                st.write(st.regs[EDI] + k * step, w.to_bytes(size, "little"))

    return f


def c_correlate(i, mo: MemOp | None, bits: int, p: float = 0.3):
    """Make the first two operands equal or adjacent now and then, so that
    equality and borrow edges of compares are exercised."""
    import iced_x86 as ix

    from .isa import full_reg

    OK = ix.OpKind
    mask = (1 << bits) - 1
    high = (ix.Register.AH, ix.Register.CH, ix.Register.DH, ix.Register.BH)

    def get(st, k):
        kind = i.op_kind(k)
        if kind == OK.REGISTER:
            r = i.op_register(k)
            return (st.regs[full_reg(r)] >> (8 if r in high else 0)) & mask
        if kind in (OK.IMMEDIATE8, OK.IMMEDIATE16, OK.IMMEDIATE32, OK.IMMEDIATE8TO16, OK.IMMEDIATE8TO32):
            return i.immediate(k) & mask
        return None

    def put(st, k, v):
        v &= mask
        kind = i.op_kind(k)
        if kind == OK.REGISTER:
            r = i.op_register(k)
            fr = full_reg(r)
            sh = 8 if r in high else 0
            st.regs[fr] = (st.regs[fr] & ~(mask << sh) | v << sh) & M32
            return True
        if kind == OK.MEMORY:
            st.write(ea(st, mo), v.to_bytes(bits // 8, "little"))
            return True
        return False

    def f(rng, st):
        if rng.random() >= p:
            return
        delta = rng.choice((0, 0, 1, -1))
        a = get(st, 1)
        if a is not None and put(st, 0, a + delta):
            return
        b = get(st, 0)
        if b is not None:
            put(st, 1, b + delta)

    return f


# ------------------------------------------------------- x87 operands


def x87_operand(op: str, rng: random.Random) -> float:
    """ST(0) for a transcendental instruction, in the range the x87 defines
    it for (f2xm1: |x| <= 1; fyl2x: x > 0; fyl2xp1: |x| < 1 - sqrt(2)/2)."""
    if op == "f2xm1":
        return rng.uniform(-1, 1) * rng.choice((1, 1e-3, 1e-9))
    if op == "fyl2xp1":
        return rng.uniform(-0.29, 0.29)
    if op == "fyl2x":
        return abs(rand_double(rng)) or 1.0
    if op in ("fsin", "fcos", "fptan", "fsincos"):
        return rng.choice((rng.uniform(-7, 7), rng.uniform(-1e6, 1e6), rand_double(rng)))
    return rand_double(rng)


def fprem_operands(rng: random.Random, st: State, exp_diff: tuple[int, int] | None = None):
    """ST(0) and ST(1) for fprem/fprem1. exp_diff None: quotients below 2^50,
    sometimes 1.0 / 0.1, where a/b rounds up to 10 but the truncated quotient
    is 9; otherwise the exponents differ by exp_diff[0]..exp_diff[1] (one
    x87 step completes below 64)."""
    cw, sw, tag, regs = st.x87
    top = (sw >> 11) & 7
    b = rand_double(rng) or 1.0
    if exp_diff is not None:
        a = math.ldexp(b, rng.randint(*exp_diff)) * (1 + rng.random())
    elif rng.random() < 0.1:
        a, b = 1.0, 0.1
    else:
        a = b * (rng.randrange(1 << rng.randint(1, 50)) + rng.random())
    regs[top], regs[(top + 1) & 7] = dbits(a * rng.choice((1, -1))), dbits(b)
