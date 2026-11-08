//! The lifted code's final state against the reference's.

use std::borrow::Cow;

use crate::folds::{Folds, FpStore};
use crate::lifted;
use crate::memory::{GDT, MAGIC, OPT_NAN_ANY, OPT_X87, PAGE, Side};
use crate::spec::{Allow, Calls, KIND_FP_RANGE, KIND_MEM, KIND_REGS, KIND_ST, KIND_X87CTL, MemRange, MemTol, REG_NAMES, RangeBase, State, Test};

pub type F80 = (u64, u16);

/// How a run ended. Unicorn-only fields of the old driver are the reference's
/// here, whatever runs it.
#[derive(Clone)]
pub struct Final {
    pub status: Cow<'static, str>, // "ok", "fault", "de" (divide error), "trap:<what>", ...
    pub regs: [u32; 8],
    pub cw: u16,
    pub sw: u16,
    pub tag: u16,
    pub st: [F80; 8],
    pub fault: u64,
    pub fault_read: bool, // reference only: the fault was a data read
    pub eip: u32,         // reference only: where it stopped
    pub bad_return: bool, // reference only (Y line): the function returned elsewhere
    pub fp_stores: Vec<FpStore>, // reference only: float stores no later write overlapped
}

impl Default for Final {
    fn default() -> Self {
        Self {
            status: Cow::Borrowed("ok"),
            regs: [0; 8],
            cw: 0,
            sw: 0,
            tag: 0,
            st: [(0, 0); 8],
            fault: 0,
            fault_read: false,
            eip: 0,
            bad_return: false,
            fp_stores: Vec::new(),
        }
    }
}

/// Double to x87 80-bit extended (exact).
pub fn to_f80(bits: u64) -> F80 {
    let sign = if bits >> 63 != 0 { 0x8000u16 } else { 0 };
    let exp = ((bits >> 52) & 0x7FF) as i32;
    let frac = bits & ((1 << 52) - 1);
    if exp == 0x7FF {
        return (0x8000_0000_0000_0000 | (frac << 11), sign | 0x7FFF);
    }
    if exp == 0 {
        if frac == 0 {
            return (0, sign);
        }
        let sh = frac.leading_zeros() as i32;
        return (frac << sh, sign | (15372 - sh) as u16);
    }
    (0x8000_0000_0000_0000 | (frac << 11), sign | (exp - 1023 + 16383) as u16)
}

pub fn is_nan(v: F80) -> bool {
    v.1 & 0x7FFF == 0x7FFF && (v.0 << 1) != 0
}

/// The call log at the J lines' header without the calls they allow, and the
/// number of those left out; none where the log is not whole (it ran out of
/// room, or its pointers are not the log's).
fn log_without(m: &Side, c: &Calls) -> Option<(Vec<u32>, u32)> {
    let ptr = m.rd32(c.header.wrapping_add(8));
    let end = m.rd32(c.header.wrapping_add(12));
    let start = end.wrapping_sub(c.size);
    if ptr < start || ptr >= end || (ptr - start) % 4 != 0 {
        return None;
    }
    let mut out = Vec::new();
    let mut left_out = 0;
    let mut a = start;
    while a < ptr {
        let at = |r: &Vec<u32>| {
            if r.len() as u32 > (ptr - a) / 4 {
                return false;
            }
            r.iter().enumerate().all(|(k, w)| m.rd32(a + 4 * k as u32) == *w)
        };
        match c.records.iter().find(|r| at(r)) {
            Some(r) => {
                left_out += 1;
                a += 4 * r.len() as u32;
            }
            None => {
                out.push(m.rd32(a));
                a += 4;
            }
        }
    }
    Some((out, left_out))
}

/// Whether a dword of a dead frame that differs holds the same return address
/// on both sides: in the reference the address in a copy of a game function
/// (O lines), in the lifted code the game's address that it stands for, which
/// a hand-written function pushes (override.h, civ3::call). Byte writes may
/// have overwritten some of its bytes on both sides since, so only the bytes
/// that differ have to be the address's, and of those only the `kept` ones
/// (B ... writers); the top one always differs where it is kept, as the copies
/// are at CODE_BASE and the game's code below 0x01000000. A return address
/// can be one past a copy's last byte (a call that never returns).
fn same_return_address(t: &Test, lv: u32, uv: u32, kept: u32) -> bool {
    let mut differ = 0u32;
    for k in 0..4 {
        if (lv ^ uv) >> (8 * k) & 0xFF != 0 {
            differ |= 0xFF << (8 * k);
        }
    }
    differ &= kept;
    if kept >> 24 == 0xFF && differ & 0xFF00_0000 == 0 {
        return false;
    }
    for c in &t.copies {
        if uv.wrapping_sub(c.base) <= c.size && c.game.wrapping_add(uv.wrapping_sub(c.base)) == lv {
            return true;
        }
        if differ == !0 {
            continue;
        }
        let mut a = c.base;
        while a.wrapping_sub(c.base) <= c.size {
            if (a ^ uv) & differ == 0 && (c.game.wrapping_add(a.wrapping_sub(c.base)) ^ lv) & differ == 0 {
                return true;
            }
            a = a.wrapping_add(1);
        }
    }
    false
}

/// What a comparison needs of the driver's memory.
pub struct Sides<'a> {
    pub lifted: &'a mut Side,
    pub reference: &'a mut Side,
    pub fill: &'a crate::memory::Fill,
    pub regions: &'a [crate::memory::Region],
    pub show: i32,
}

fn hex(v: u64) -> String {
    format!("{v:x}")
}

fn in_mem_tol(a: &Allow, addr: u32) -> bool {
    a.mem.iter().any(|m: &MemTol| addr.wrapping_add(3) >= m.addr && addr < m.addr.wrapping_add(4))
}

/// The bytes of the word at w in reference float stores that are a NaN on
/// both sides (they compare equal), and in ones a KIND_FP_RANGE allowance
/// covers (they are a known difference).
fn store_bytes(a: &Allow, u: &Final, lm: &Side, um: &Side, w: u32) -> (u32, u32) {
    let (mut nan, mut range) = (0u32, 0u32);
    for f in &u.fp_stores {
        let mut bytes = 0u32;
        for b in 0..4 {
            if w.wrapping_add(b).wrapping_sub(f.addr) < f.size {
                bytes |= 0xFF << (8 * b);
            }
        }
        if bytes == 0 {
            continue;
        }
        let rd = |m: &Side| {
            m.rd32(f.addr) as u64 | if f.size == 8 { (m.rd32(f.addr + 4) as u64) << 32 } else { 0 }
        };
        let (lv, uv) = (rd(lm), rd(um));
        let (sign, inf, min_normal): (u64, u64, u64) = if f.size == 4 {
            (0x8000_0000, 0x7F80_0000, 0x80_0000)
        } else {
            (0x8000_0000_0000_0000, 0x7FF0_0000_0000_0000, 0x10_0000_0000_0000)
        };
        if (lv & !sign) > inf && (uv & !sign) > inf {
            nan |= bytes;
        } else if a.kinds & KIND_FP_RANGE != 0
            && (lv ^ uv) & sign == 0
            && (lv.max(uv) & !sign) <= min_normal
            && lv.max(uv) - lv.min(uv) == 1
        {
            range |= bytes;
        }
    }
    (nan, range)
}

/// The bytes of the word at w that the m lines allow to differ.
fn range_bytes(a: &Allow, s: &State, lm: &Side, um: &Side, w: u32) -> u32 {
    let mut bytes = 0u32;
    for r in &a.ranges {
        if r.base == RangeBase::Object {
            bytes |= object_bytes(r, lm, um, w);
            continue;
        }
        let base = match r.base {
            RangeBase::Reg => s.regs[r.at as usize] as u32,
            RangeBase::Ptr => um.rd32(r.at),
            RangeBase::RegPtr => um.rd32((s.regs[r.at as usize] as u32).wrapping_add(r.at_off)),
            _ => 0,
        };
        for b in 0..4 {
            if w.wrapping_add(b).wrapping_sub(base.wrapping_add(r.offset)) < r.size {
                bytes |= 0xFF << (8 * b);
            }
        }
    }
    bytes
}

/// The byte's object starts `offset` (to `offset + size`) below it, on pages
/// both sides have (the rest of the space is not mapped).
fn object_bytes(r: &MemRange, lm: &Side, um: &Side, w: u32) -> u32 {
    let both = |page: u32| (lm.has_demand(page) || lm.has_region(page)) && (um.has_demand(page) || um.has_region(page));
    let readable = |a: u32| both(a & !(PAGE - 1)) && both(a.wrapping_add(3) & !(PAGE - 1));
    let mut bytes = 0u32;
    for b in 0..4u32 {
        for k in 0..r.size {
            let base = w.wrapping_add(b).wrapping_sub(r.offset).wrapping_sub(k);
            if readable(base) && lm.rd32(base) == r.at && um.rd32(base) == r.at {
                bytes |= 0xFF << (8 * b);
            }
        }
    }
    bytes
}

/// Appends the differences between the lifted (l) and the reference (u) final
/// state to `out`; returns whether any of them is not allowed by `a`.
pub fn diff(t: &Test, s: &State, l: &Final, u: &Final, folds: &Folds, a: &Allow, sides: &mut Sides, out: &mut String) -> bool {
    let mut bad = false;
    let add = |out: &mut String, bad: &mut bool, field: &str, lv: &str, rv: &str, ok: bool| {
        out.push(' ');
        out.push_str(field);
        out.push('=');
        out.push_str(lv);
        out.push('/');
        out.push_str(rv);
        *bad |= !ok;
    };
    for k in 0..8 {
        if (l.regs[k] ^ u.regs[k]) & t.gpr_mask[k] != 0 {
            let ok = a.kinds & KIND_REGS != 0 || (a.regs >> k) & 1 != 0 || (l.regs[k] ^ u.regs[k]) & t.gpr_mask[k] & !a.reg_bits[k] == 0;
            add(out, &mut bad, REG_NAMES[k], &hex(l.regs[k] as u64), &hex(u.regs[k] as u64), ok);
        }
    }
    // The call log, where it differs only in the calls the J lines allow:
    // then its words and its header's count, hash and pointer are not
    // compared word by word.
    let (mut log_lo, mut log_hi, mut log_header) = (0u32, 0u32, 0u32);
    if !a.calls.records.is_empty() {
        let c = &a.calls;
        let end = sides.reference.rd32(c.header.wrapping_add(12));
        if sides.lifted.rd32(c.header.wrapping_add(12)) == end
            && let Some((lw, ln)) = log_without(sides.lifted, c)
            && let Some((uw, un)) = log_without(sides.reference, c)
            && lw == uw
            && sides.lifted.rd32(c.header).wrapping_sub(ln) == sides.reference.rd32(c.header).wrapping_sub(un)
        {
            log_lo = end.wrapping_sub(c.size);
            log_hi = end;
            log_header = c.header;
            if sides.lifted.bytes(c.header, 12) != sides.reference.bytes(c.header, 12)
                || sides.lifted.bytes(log_lo, c.size as usize) != sides.reference.bytes(log_lo, c.size as usize)
            {
                add(out, &mut bad, "allowed-calls", &ln.to_string(), &un.to_string(), true);
            }
        }
    }
    let in_log = |w: u32| log_hi != 0 && ((w >= log_lo && w < log_hi) || (w >= log_header && w < log_header + 12));

    let fill = sides.fill;
    // A page only one side touched holds its initial contents on the other
    // (the compiled code may drop a load that the CPU performs).
    for k in 0..sides.lifted.demand_pages.len() {
        sides.reference.demand(fill, sides.lifted.demand_pages[k], usize::MAX);
    }
    for k in 0..sides.reference.demand_pages.len() {
        sides.lifted.demand(fill, sides.reference.demand_pages[k], usize::MAX);
    }
    // So does a region page; one that neither side touched holds the same
    // words on both.
    for k in 0..sides.lifted.region_pages.len() {
        sides.reference.fill_range(fill, sides.lifted.region_pages[k], PAGE as usize, false);
    }
    for k in 0..sides.reference.region_pages.len() {
        sides.lifted.fill_range(fill, sides.reference.region_pages[k], PAGE as usize, false);
    }
    sides.lifted.region_pages.sort_unstable();

    let (lm, um) = (&*sides.lifted, &*sides.reference);
    let mut shown = 0i32;
    let mut words_ok = true; // every differing memory word is allowed
    let mut compare = |out: &mut String, bad: &mut bool, base: u32, size: u32| {
        if lm.bytes(base, size as usize) == um.bytes(base, size as usize) {
            return;
        }
        let mut w = base;
        while w < base + size {
            let word = w;
            w += 4;
            let (mut lv, mut uv) = (lm.rd32(word), um.rd32(word));
            if lv == uv || in_mem_tol(a, word) || in_log(word) {
                continue;
            }
            if word >= t.dead_lo && word < t.dead_hi {
                // The bytes whose last writers keep them.
                let mut kept = 0u32;
                if t.dead_writers {
                    for b in 0..4 {
                        let byte = word + b;
                        if !(byte < t.dead_hi && folds.unkept(byte)) {
                            kept |= 0xFF << (8 * b);
                        }
                    }
                }
                if (lv ^ uv) & kept == 0 || same_return_address(t, lv, uv, kept) {
                    continue;
                }
                lv &= kept;
                uv &= kept;
            }
            for (ma, mask) in &t.masks {
                if *ma == word {
                    lv &= mask;
                    uv &= mask;
                }
            }
            let (nan, range) = store_bytes(a, u, lm, um, word);
            lv &= !nan;
            uv &= !nan;
            if lv == uv {
                continue;
            }
            let ok = a.kinds & KIND_MEM != 0 || (lv ^ uv) & !(range | range_bytes(a, s, lm, um, word)) == 0;
            words_ok &= ok;
            if shown < sides.show {
                add(out, bad, &format!("[{:x}]", word), &hex(lv as u64), &hex(uv as u64), ok);
            }
            shown += 1;
        }
    };
    // Both mappings reject stores into code. Comparing it for every state
    // only rereads the same immutable bytes.
    let filled = &lm.region_pages;
    for r in sides.regions {
        if r.code {
            continue;
        }
        let mut k = filled.partition_point(|p| *p < r.base);
        while k < filled.len() && filled[k] - r.base < r.size {
            compare(out, &mut bad, filled[k], PAGE);
            k += 1;
        }
    }
    compare(out, &mut bad, MAGIC, PAGE);
    compare(out, &mut bad, GDT, PAGE);
    for k in 0..lm.demand_pages.len() {
        compare(out, &mut bad, lm.demand_pages[k], PAGE);
    }
    if shown > 4 {
        add(out, &mut bad, "mem-words", &shown.to_string(), "", words_ok);
    }
    for m in &a.mem {
        let (lv, uv) = (lm.rd32(m.addr), um.rd32(m.addr));
        if lv != uv {
            add(out, &mut bad, &format!("m32[{:x}]", m.addr), &hex(lv as u64), &hex(uv as u64), lifted::mem_within(m.n, lv, uv));
        }
    }
    if t.opts & OPT_X87 != 0 {
        let (ltop, utop) = (((l.sw >> 11) & 7) as u32, ((u.sw >> 11) & 7) as u32);
        if ltop != utop {
            add(out, &mut bad, "top", &hex(ltop as u64), &hex(utop as u64), a.kinds & KIND_X87CTL != 0);
        }
        let d = (l.sw ^ u.sw) & t.sw_mask;
        if d != 0 {
            add(out, &mut bad, "fsw", &hex(l.sw as u64), &hex(u.sw as u64), d & !a.fsw == 0);
        }
        if l.cw != u.cw {
            add(out, &mut bad, "fcw", &hex(l.cw as u64), &hex(u.cw as u64), a.kinds & KIND_X87CTL != 0);
        }
        let x = s.x87_or_empty();
        let x0 = f64::from_bits(x.regs[((x.sw >> 11) & 7) as usize]);
        for k in 0..8u32 {
            if (u.tag >> (2 * k)) & 3 == 3 {
                continue; // empty in the reference
            }
            let (lk, uk) = (l.st[k as usize], u.st[k as usize]);
            if lk == uk || (t.opts & OPT_NAN_ANY != 0 && is_nan(lk) && is_nan(uk)) {
                continue;
            }
            let rel = k.wrapping_sub(utop) & 7;
            let mut ok = a.kinds & KIND_ST != 0;
            for tol in &a.st {
                ok |= tol.st == rel && lifted::within(tol.mode, tol.n, lk, uk, x0);
            }
            add(out, &mut bad, &format!("st{rel}(p{k})"), &lifted::f80_str(lk.0, lk.1), &lifted::f80_str(uk.0, uk.1), ok);
        }
    }
    bad
}
