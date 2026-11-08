//! values.py: value distributions and state constraints shared by the
//! generators. The order of the draws in an expression is Python's left to
//! right: a tuple's elements are all drawn before `choice` picks among them.

use crate::harness::*;
use crate::isa::{full_reg, MemOp};
use crate::pyrandom::Random;
use crate::state::{State, X87};
use crate::util::ldexp;
use iced_x86::{Instruction, OpKind, Register};
use std::sync::Arc;

pub const EDGE_DOUBLES: [f64; 42] = [
    0.0, -0.0, 1.0, -1.0, 0.5, -0.5, 1.5, -1.5, 2.5, -2.5, 3.5, 0.1, 1.0 / 3.0, 2.0 / 3.0, 1e-5,
    2147483647.0, 2147483647.5, 2147483648.0, 2147483648.5, -2147483648.0, -2147483648.5, -2147483649.0,
    32767.0, 32767.5, 32768.0, -32768.0, -32768.5, -32769.0, 4503599627370496.5, 9007199254740992.0,
    9007199254740994.0, 4611686018427387904.0, 9223372036854775808.0, -9223372036854775808.0, 1e15 + 0.5,
    4503599627370495.5, 65535.0, 255.5, 1e10, -1e10, 100.0, 1000.0,
];

/// Special values, by what the double model does with them.
#[derive(Clone, Copy, PartialEq)]
pub enum Special {
    Class,
    Range,
}

pub const NAN: f64 = f64::from_bits(0x7FF8000000000000);
pub const NEG_NAN: f64 = f64::from_bits(0xFFF8000000000000);

const SPECIAL_CLASS: [f64; 6] = [f64::INFINITY, f64::NEG_INFINITY, NAN, NEG_NAN, 0.0, -0.0];
const SPECIAL_RANGE: [f64; 11] = [
    1e300, -1e300, 1e-300, -1e-300, 5e-324, -5e-324, 2.2250738585072014e-308, 2.2250738585072009e-308,
    1.7976931348623157e308, -1.7976931348623157e308, 1e-310,
];

pub fn rand_double(rng: &mut Random, special: Option<Special>) -> f64 {
    let r = rng.random();
    if let Some(s) = special
        && r < 0.3
    {
        return match s {
            Special::Class => rng.choice(&SPECIAL_CLASS),
            Special::Range => rng.choice(&SPECIAL_RANGE),
        };
    }
    let r = rng.random();
    if r < 0.15 {
        return rng.randint(-100, 100) as f64;
    }
    if r < 0.27 {
        let a = rng.randint(-1000, 1000) as f64;
        return a + rng.choice(&[0.5, 0.25, 0.75, -0.5]);
    }
    if r < 0.40 {
        return rng.choice(&EDGE_DOUBLES);
    }
    if r < 0.85 {
        let m = 1.0 + rng.random();
        let e = rng.randint(-40, 40);
        return ldexp(m, e) * rng.choice(&[1.0, -1.0]);
    }
    rng.uniform(-1e4, 1e4)
}

/// `struct.pack("<f", ...)` of a double: the C cast, with Python's
/// OverflowError an infinity, as `f32` makes it.
#[inline]
pub fn f32_bits(v: f64) -> u32 {
    (v as f32).to_bits()
}

#[inline]
pub fn dbits(v: f64) -> u64 {
    v.to_bits()
}

/// Up to 16 bytes, for what Python packs into a small bytes object.
#[derive(Clone, Copy)]
pub struct Le {
    b: [u8; 16],
    n: u8,
}

impl Le {
    pub fn new(v: u128, n: usize) -> Le {
        Le { b: v.to_le_bytes(), n: n as u8 }
    }
}

impl std::ops::Deref for Le {
    type Target = [u8];
    fn deref(&self) -> &[u8] {
        &self.b[..self.n as usize]
    }
}

/// Exact 80-bit extended encoding of a double.
pub fn f80_bytes(v: f64) -> Le {
    let b = dbits(v);
    let sign: u64 = if b >> 63 != 0 { 0x8000 } else { 0 };
    let exp = (b >> 52) & 0x7FF;
    let frac = b & ((1 << 52) - 1);
    let (mant, se) = if exp == 0x7FF {
        ((1u64 << 63) | (frac << 11), sign | 0x7FFF)
    } else if exp == 0 {
        if frac == 0 {
            (0, sign)
        } else {
            let sh = frac.leading_zeros() as u64;
            (frac << sh, sign | (15372 - sh))
        }
    } else {
        ((1u64 << 63) | (frac << 11), sign | (exp - 1023 + 16383))
    };
    Le::new(mant as u128 | (se as u128) << 64, 10)
}

const EDGE_INTS16: [i64; 13] = [0, 1, -1, 2, -2, 0x7FFF, -0x8000, 0x7FFE, -0x7FFF, 100, -100, 255, 256];
const EDGE_INTS32: [i64; 12] = [0, 1, -1, 2, 0x7FFFFFFF, -0x80000000, 0x7FFFFFFE, -0x7FFFFFFF, 1 << 24, (1 << 24) + 1, 1000000, -1000000];
const EDGE_INTS64: [i64; 14] = [
    0, 1, -1, 1 << 53, (1 << 53) + 1, -(1 << 53) - 1, (1 << 62) + 1, i64::MAX, i64::MIN, 0x7FFFFFFF, -0x80000000,
    1 << 32, (1 << 32) + 1, 1234567890123456789,
];

/// fild m64 operands: exact in a double (|v| <= 2^53) or not (above).
pub fn rand_int64(rng: &mut Random, large: bool) -> i64 {
    loop {
        let mut v = rand_int(rng, 64);
        if large && rng.random() < 0.6 {
            let sign = rng.choice(&[1i64, -1]);
            let lo = (1i64 << 53) + 1;
            v = sign * (lo + rng.randbelow((1u64 << 63) - lo as u64) as i64);
        }
        if (v.unsigned_abs() > 1 << 53) == large {
            return v;
        }
    }
}

pub fn rand_int(rng: &mut Random, bits: u32) -> i64 {
    let r = rng.random();
    if r < 0.3 {
        return match bits {
            16 => rng.choice(&EDGE_INTS16),
            32 => rng.choice(&EDGE_INTS32),
            _ => rng.choice(&EDGE_INTS64),
        };
    }
    if r < 0.6 {
        return rng.randint(-1000, 1000);
    }
    let lo = -(1i128 << (bits - 1));
    let hi = (1i128 << (bits - 1)) - 1;
    let v = lo + rng.randbelow_u128((hi - lo + 1) as u128) as i128;
    (v >> rng.randint(0, bits as i64 - 2)) as i64
}

/// What an operand holds, by values.mem_value's names (and "cw").
#[derive(Clone, Copy, PartialEq)]
pub enum Kind {
    F32,
    F64,
    F80,
    I16,
    I32,
    I64,
    I64s,
    I64l,
    Cw,
}

pub fn mem_value(rng: &mut Random, kind: Kind, special: Option<Special>) -> Le {
    match kind {
        Kind::F32 => Le::new(f32_bits(rand_double(rng, special)) as u128, 4),
        Kind::F64 => Le::new(dbits(rand_double(rng, special)) as u128, 8),
        Kind::F80 => f80_bytes(rand_double(rng, special)),
        Kind::I64s | Kind::I64l => Le::new(rand_int64(rng, kind == Kind::I64l) as u64 as u128, 8),
        Kind::I16 => Le::new((rand_int(rng, 16) & 0xFFFF) as u128, 2),
        Kind::I32 => Le::new((rand_int(rng, 32) & M32) as u128, 4),
        Kind::I64 => Le::new(rand_int(rng, 64) as u64 as u128, 8),
        Kind::Cw => panic!("no value of the kind cw"),
    }
}

#[derive(Clone, Copy)]
pub struct X87Opts {
    /// Rounding control (0..3), or None for random.
    pub rc: Option<i64>,
    pub special: Option<Special>,
    pub pc: i64,
    /// Whether C1 may start set.
    pub c1: bool,
    /// No +-2^63, which QEMU's fsin/fcos/fptan/fsincos take as in range.
    pub avoid_2p63: bool,
    /// Whether the exception flags (IE to PE, all masked) may start set.
    pub exceptions: bool,
}

impl Default for X87Opts {
    fn default() -> Self {
        X87Opts { rc: Some(0), special: None, pc: 2, c1: true, avoid_2p63: false, exceptions: false }
    }
}

pub fn make_x87(rng: &mut Random, st: &mut State, min_depth: i64, max_depth: i64, o: X87Opts) {
    let depth = rng.randint(min_depth, max_depth);
    let top = rng.randrange_to(8);
    let mode = match o.rc {
        None => rng.randrange_to(4),
        Some(rc) => rc,
    };
    let cw = 0x007F | (o.pc << 8) | (mode << 10);
    let mut sw = top << 11;
    for bit in [0x100, 0x200, 0x400, 0x4000] {
        if rng.random() < 0.5 && (o.c1 || bit != 0x200) {
            sw |= bit;
        }
    }
    if o.exceptions {
        sw |= rng.getrandbits(6);
    }
    let mut tag = 0;
    let mut regs = [0u64; 8];
    for p in 0..8 {
        let rel = (p - top) & 7;
        if rel >= depth {
            tag |= 3 << (2 * p);
        }
        let v = rand_double(rng, o.special);
        regs[p as usize] = dbits(if o.avoid_2p63 && v.abs() == 9223372036854775808.0 { v / 2.0 } else { v });
    }
    st.x87 = Some(X87 { cw, sw, tag, regs });
}

/// Random x87 stack of min_depth..max_depth valid registers.
pub fn x87_state(min_depth: i64, max_depth: i64, o: X87Opts) -> Con {
    con(move |rng, st| make_x87(rng, st, min_depth, max_depth, o))
}

pub fn ea(st: &State, mo: &MemOp) -> i64 {
    let mut a = mo.disp;
    if mo.base == Some(ESP) {
        a += st.regs[ESP] + mo.esp_delta;
    } else if let Some(b) = mo.base {
        a += st.regs[b];
    }
    if let Some(x) = mo.index {
        a += st.regs[x] * mo.scale;
    }
    if mo.seg == "fs" {
        a += FS_BASE;
    }
    a & M32
}

fn point(rng: &mut Random, st: &mut State, mo: &MemOp, data: bool) {
    let size = mo.size.max(1);
    if mo.base == Some(ESP) {
        if let Some(x) = mo.index
            && x != ESP
        {
            st.regs[x] = rng.randint(0, 8);
        }
        return;
    }
    if mo.base.is_none() && mo.index.is_none() {
        return;
    }
    let t = if data { data_target(rng, size) } else { stack_ptr(rng) };
    match (mo.base, mo.index) {
        (Some(b), None) => st.regs[b] = (t - mo.disp) & M32,
        (None, Some(x)) => st.regs[x] = (t - mo.disp).div_euclid(mo.scale) & M32,
        (Some(b), Some(x)) if b == x => st.regs[b] = (t - mo.disp).div_euclid(mo.scale + 1) & M32,
        (Some(b), Some(x)) => {
            let last = rng.randint(-8, 64);
            let iv = rng.choice(&[0, 1, 2, 3, last]);
            st.regs[x] = iv & M32;
            st.regs[b] = (t - mo.disp - iv * mo.scale) & M32;
        }
        (None, None) => unreachable!(),
    }
}

/// Point the memory operand into DATA.
pub fn c_ptr(mo: MemOp) -> Con {
    con(move |rng, st| point(rng, st, &mo, true))
}

/// Point the memory operand into the stack.
pub fn c_ptr_stack(mo: MemOp) -> Con {
    con(move |rng, st| point(rng, st, &mo, false))
}

pub fn c_memval(mo: MemOp, kind: Kind) -> Con {
    con(move |rng, st| {
        let a = ea(st, &mo);
        let v = mem_value(rng, kind, None);
        st.write(a, &v);
    })
}

pub fn c_membytes<F: Fn(&mut Random) -> Le + Send + Sync + 'static>(mo: MemOp, gen_: F) -> Con {
    con(move |rng, st| {
        let a = ea(st, &mo);
        let v = gen_(rng);
        st.write(a, &v);
    })
}

pub fn c_reg<F: Fn(&mut Random) -> i64 + Send + Sync + 'static>(r: usize, gen_: F) -> Con {
    con(move |rng, st| st.regs[r] = gen_(rng) & M32)
}

/// Set a byte of a register to a value in [lo, hi].
pub fn c_reg_part(r: usize, lo: i64, hi: i64) -> Con {
    c_reg_bits(r, lo, hi, 0, 8)
}

pub fn c_reg_bits(r: usize, lo: i64, hi: i64, shift: i64, width: i64) -> Con {
    con(move |rng, st| {
        let m = ((1i64 << width) - 1) << shift;
        st.regs[r] = (st.regs[r] & !m | (rng.randint(lo, hi) << shift) & m) & M32;
    })
}

/// All registers but esp point into the stack (instructions that load ESP).
pub fn c_stack_regs() -> Con {
    con(|rng, st| {
        for r in 0..8 {
            if r != ESP {
                st.regs[r] = stack_ptr(rng);
            }
        }
    })
}

pub fn rand_divisor(rng: &mut Random, bits: i64, signed: bool) -> i64 {
    let r = rng.random();
    let mut d = if r < 0.3 {
        rng.choice(&[1, 2, 3, 7, 10, 16, 100, 1000, -1, -2, -3, -10])
    } else if r < 0.4 {
        rng.choice(&[(1i64 << (bits - 1)) - 1, -(1i64 << (bits - 1)), (1i64 << bits) - 1])
    } else {
        let v = rng.getrandbits(bits as u32);
        let mut d = v >> rng.randint(0, bits - 1);
        if signed && rng.random() < 0.5 {
            d = -d;
        }
        d
    };
    d &= (1i64 << bits) - 1;
    if d == 0 { 1 } else { d }
}

fn tdiv(n: i128, d: i128) -> i128 {
    n / d
}

/// Dividend/divisor pairs that do not overflow (most of the time).
pub fn c_div(bits: i64, signed: bool, divisor_reg: Option<usize>, divisor_shift: i64, mo: Option<MemOp>) -> Con {
    let mask = (1i64 << bits) - 1;
    let sx = move |v: i64| if v >> (bits - 1) != 0 { v - (1i64 << bits) } else { v };
    // The divisor is the dividend's high half (ah, dx, edx).
    let high_half = if bits > 8 { divisor_reg == Some(EDX) } else { divisor_reg == Some(EAX) && divisor_shift == 8 };
    let put = move |st: &mut State, n: i128| {
        let (lo, hi) = ((n & mask as i128) as i64, ((n >> bits) & mask as i128) as i64);
        if bits == 8 {
            st.regs[EAX] = (st.regs[EAX] & !0xFFFF) | (hi << 8) | lo;
        } else if bits == 16 {
            st.regs[EAX] = (st.regs[EAX] & !0xFFFF) | lo;
            st.regs[EDX] = (st.regs[EDX] & !0xFFFF) | hi;
        } else {
            st.regs[EAX] = lo;
            st.regs[EDX] = hi;
        }
    };
    con(move |rng, st| {
        if rng.random() < 0.08 {
            return; // leave random: usually #DE, which both sides must raise
        }
        if high_half {
            // Unsigned, the quotient never fits. Signed, only -1 into a
            // dividend in [-2^(bits-1)+1, -1] does.
            if signed {
                let low = rng.randrange((1i64 << (bits - 1)) + 1, 1i64 << bits);
                put(st, (mask as i128) << bits | low as i128);
            }
            return;
        }
        if divisor_reg == Some(EAX) {
            return; // the divisor is the dividend's low half: random
        }
        let d = rand_divisor(rng, bits, signed);
        if let Some(mo) = &mo {
            let a = ea(st, mo);
            st.write_le(a, d, (bits / 8) as usize);
        } else {
            let m = mask << divisor_shift;
            let r = divisor_reg.unwrap();
            st.regs[r] = (st.regs[r] & !m | d << divisor_shift) & M32;
        }
        let mut found = None;
        for _ in 0..20 {
            if signed {
                let ds = sx(d);
                let a = rng.randint(-(1i64 << (bits - 1)), (1i64 << (bits - 1)) - 1);
                let b = rng.randint(-100, 100);
                let q = rng.choice(&[0, 1, -1, a, b]) as i128;
                let mut r = rng.randrange_to(ds.abs()) as i128;
                let mut n = q * ds as i128;
                if n < 0 || (n == 0 && rng.random() < 0.5) {
                    r = -r;
                }
                n += r;
                if !(-(1i128 << (2 * bits - 1)) <= n && n < (1i128 << (2 * bits - 1))) {
                    continue;
                }
                if tdiv(n, ds as i128) != q {
                    continue;
                }
                found = Some(n & ((1i128 << (2 * bits)) - 1));
            } else {
                let a = rng.getrandbits(bits as u32);
                let b = rng.randint(0, 1000);
                let q = rng.choice(&[0, 1, a, b]) as i128;
                found = Some(q * d as i128 + rng.randrange_to(d) as i128);
            }
            break;
        }
        if let Some(n) = found {
            put(st, n);
        }
    })
}

/// esi/edi into DATA, small counts, and matching data for scas/cmps.
pub fn c_string(mn: &str, size: i64, rep: bool) -> Con {
    #[derive(Clone, Copy, PartialEq)]
    enum Base {
        Movs,
        Scas,
        Cmps,
        Other,
    }
    let base = match &mn[..4] {
        "movs" => Base::Movs,
        "scas" => Base::Scas,
        "cmps" => Base::Cmps,
        _ => Base::Other,
    };
    con(move |rng, st| {
        let ptr = |rng: &mut Random| {
            let p = DATA + rng.randrange(0x3000, DATA_SIZE - 0x3000);
            if rng.random() < 0.8 { p & !(size - 1) } else { p }
        };
        st.regs[ESI] = ptr(rng);
        st.regs[EDI] = ptr(rng);
        if base == Base::Movs && rng.random() < 0.3 {
            st.regs[EDI] = (st.regs[ESI] + rng.randint(-24, 24)) & M32; // overlapping copies
        }
        let n = if rep {
            let last = rng.randint(0, 40);
            rng.choice(&[0, 1, 2, 3, last])
        } else {
            rng.randint(0, 40)
        };
        if rep {
            st.regs[ECX] = n;
        }
        let step = if st.eflags & 0x400 != 0 { -size } else { size };
        let n_bytes = size as usize;
        if base == Base::Scas {
            let last = rng.getrandbits(8 * size as u32);
            let acc = rng.choice(&[0, last]);
            st.regs[EAX] = (st.regs[EAX] & !((1i64 << (8 * size)) - 1) | acc) & M32;
            let j = rng.randint(0, n.max(1));
            for k in 0..j {
                let mut v = rng.getrandbits(8 * size as u32);
                if v == acc {
                    v ^= 1;
                }
                st.write_le(st.regs[EDI] + k * step, v, n_bytes);
            }
            st.write_le(st.regs[EDI] + j * step, acc, n_bytes);
        } else if base == Base::Cmps {
            let j = rng.randint(0, n.max(1));
            for k in 0..=j {
                let v = rng.getrandbits(8 * size as u32);
                let w = if k < j || rng.random() < 0.3 { v } else { v ^ (1i64 << rng.randrange_to(8 * size)) };
                st.write_le(st.regs[ESI] + k * step, v, n_bytes);
                st.write_le(st.regs[EDI] + k * step, w, n_bytes);
            }
        }
    })
}

fn is_high(r: Register) -> bool {
    matches!(r, Register::AH | Register::CH | Register::DH | Register::BH)
}

/// Make the first two operands equal or adjacent now and then, so that
/// equality and borrow edges of compares are exercised.
pub fn c_correlate(i: Instruction, mo: Option<MemOp>, bits: i64) -> Con {
    let p = 0.3;
    let mask = (1i64 << bits) - 1;
    let get = move |st: &State, k: u32| -> Option<i64> {
        match i.op_kind(k) {
            OpKind::Register => {
                let r = i.op_register(k);
                Some((st.regs[full_reg(r).unwrap()] >> if is_high(r) { 8 } else { 0 }) & mask)
            }
            OpKind::Immediate8 | OpKind::Immediate16 | OpKind::Immediate32 | OpKind::Immediate8to16 | OpKind::Immediate8to32 => {
                Some(i.immediate(k) as i64 & mask)
            }
            _ => None,
        }
    };
    let put = move |st: &mut State, k: u32, v: i64| -> bool {
        let v = v & mask;
        match i.op_kind(k) {
            OpKind::Register => {
                let r = i.op_register(k);
                let fr = full_reg(r).unwrap();
                let sh = if is_high(r) { 8 } else { 0 };
                st.regs[fr] = (st.regs[fr] & !(mask << sh) | v << sh) & M32;
                true
            }
            OpKind::Memory => {
                let a = ea(st, mo.as_ref().unwrap());
                st.write_le(a, v, (bits / 8) as usize);
                true
            }
            _ => false,
        }
    };
    con(move |rng, st| {
        if rng.random() >= p {
            return;
        }
        let delta = rng.choice(&[0, 0, 1, -1]);
        if let Some(a) = get(st, 1)
            && put(st, 0, a + delta)
        {
            return;
        }
        if let Some(b) = get(st, 0) {
            put(st, 1, b + delta);
        }
    })
}

/// ST(0) for a transcendental instruction, in the range the x87 defines it for.
pub fn x87_operand(op: &str, rng: &mut Random) -> f64 {
    match op {
        "f2xm1" => {
            let a = rng.uniform(-1.0, 1.0);
            a * rng.choice(&[1.0, 1e-3, 1e-9])
        }
        "fyl2xp1" => rng.uniform(-0.29, 0.29),
        "fyl2x" => {
            let v = rand_double(rng, None).abs();
            if v == 0.0 { 1.0 } else { v }
        }
        "fsin" | "fcos" | "fptan" | "fsincos" => {
            let a = rng.uniform(-7.0, 7.0);
            let b = rng.uniform(-1e6, 1e6);
            let c = rand_double(rng, None);
            rng.choice(&[a, b, c])
        }
        _ => rand_double(rng, None),
    }
}

/// ST(0) and ST(1) for fprem/fprem1.
pub fn fprem_operands(rng: &mut Random, st: &mut State, exp_diff: Option<(i64, i64)>) {
    let x = st.x87.as_mut().unwrap();
    let top = ((x.sw >> 11) & 7) as usize;
    let mut b = rand_double(rng, None);
    if b == 0.0 {
        b = 1.0;
    }
    let a = if let Some((lo, hi)) = exp_diff {
        let e = rng.randint(lo, hi);
        ldexp(b, e) * (1.0 + rng.random())
    } else if rng.random() < 0.1 {
        b = 0.1;
        1.0
    } else {
        let bound = rng.randint(1, 50);
        let v = rng.randrange_to(1i64 << bound) as f64;
        b * (v + rng.random())
    };
    let s = rng.choice(&[1.0, -1.0]);
    x.regs[top] = dbits(a * s);
    x.regs[(top + 1) & 7] = dbits(b);
}

pub fn shared<F: Fn(&mut Random) -> f64 + Send + Sync + 'static>(f: F) -> Arc<dyn Fn(&mut Random) -> f64 + Send + Sync> {
    Arc::new(f)
}
