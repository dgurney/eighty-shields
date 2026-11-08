//! isa.py: instruction facts the test generators need: form keys, memory
//! operands, undefined flags, x87 stack effects.

use crate::harness::*;
use iced_x86::{Code, Instruction, OpKind, Register as R};

/// Keeps the enum's values comparable as Python compares its ints.
fn between(r: R, lo: R, hi: R) -> bool {
    (lo as u32..=hi as u32).contains(&(r as u32))
}

pub fn reg_class(r: R) -> &'static str {
    if between(r, R::EAX, R::EDI) {
        "r32"
    } else if between(r, R::AX, R::DI) {
        "r16"
    } else if matches!(r, R::AL | R::CL | R::DL | R::BL) {
        "r8l"
    } else if matches!(r, R::AH | R::CH | R::DH | R::BH) {
        "r8h"
    } else if between(r, R::ES, R::GS) {
        "seg"
    } else if between(r, R::ST0, R::ST7) {
        "st"
    } else if between(r, R::XMM0, R::XMM7) {
        "xmm"
    } else if between(r, R::MM0, R::MM7) {
        "mm"
    } else {
        register_name(r)
    }
}

/// Index (0..7) of the 32-bit register containing r.
pub fn full_reg(r: R) -> Option<usize> {
    let v = r as usize;
    if between(r, R::EAX, R::EDI) {
        Some(v - R::EAX as usize)
    } else if between(r, R::AX, R::DI) {
        Some(v - R::AX as usize)
    } else if between(r, R::AL, R::BL) {
        Some(v - R::AL as usize)
    } else if between(r, R::AH, R::BH) {
        Some(v - R::AH as usize)
    } else {
        None
    }
}

fn op_kind_name(k: OpKind) -> &'static str {
    match k {
        OpKind::Register => "register",
        OpKind::NearBranch16 => "near_branch16",
        OpKind::NearBranch32 => "near_branch32",
        OpKind::NearBranch64 => "near_branch64",
        OpKind::FarBranch16 => "far_branch16",
        OpKind::FarBranch32 => "far_branch32",
        OpKind::Immediate8 => "immediate8",
        OpKind::Immediate8_2nd => "immediate8_2nd",
        OpKind::Immediate16 => "immediate16",
        OpKind::Immediate32 => "immediate32",
        OpKind::Immediate64 => "immediate64",
        OpKind::Immediate8to16 => "immediate8to16",
        OpKind::Immediate8to32 => "immediate8to32",
        OpKind::Immediate8to64 => "immediate8to64",
        OpKind::Immediate32to64 => "immediate32to64",
        OpKind::MemorySegSI => "memory_seg_si",
        OpKind::MemorySegESI => "memory_seg_esi",
        OpKind::MemorySegRSI => "memory_seg_rsi",
        OpKind::MemorySegDI => "memory_seg_di",
        OpKind::MemorySegEDI => "memory_seg_edi",
        OpKind::MemorySegRDI => "memory_seg_rdi",
        OpKind::MemoryESDI => "memory_esdi",
        OpKind::MemoryESEDI => "memory_esedi",
        OpKind::MemoryESRDI => "memory_esrdi",
        OpKind::Memory => "memory",
    }
}

/// Groups instructions by encoding (iced Code), operand classes, address
/// shape and prefixes.
#[derive(Clone, Copy, PartialEq, Eq, Hash)]
pub struct FormKey {
    pub code: Code,
    pub ops: [&'static str; 5],
    pub nops: u8,
    pub same: bool,
    pub pre: &'static str,
    pub seg: R,
}

fn memory_shape(i: &Instruction) -> &'static str {
    match (i.memory_base() != R::None, i.memory_index() != R::None, i.memory_base() == R::ESP) {
        (true, true, true) => "mbis",
        (true, true, false) => "mbi",
        (true, false, true) => "mbs",
        (true, false, false) => "mb",
        (false, true, _) => "mi",
        (false, false, _) => "ma",
    }
}

pub fn form_key(i: &Instruction) -> FormKey {
    let mut ops = [""; 5];
    let mut regs = [R::None; 2];
    let mut nregs = 0;
    let n = i.op_count();
    for k in 0..n {
        let kind = i.op_kind(k);
        ops[k as usize] = match kind {
            OpKind::Register => {
                let r = i.op_register(k);
                if nregs < 2 {
                    regs[nregs] = r;
                }
                nregs += 1;
                reg_class(r)
            }
            OpKind::Memory => memory_shape(i),
            other => op_kind_name(other),
        };
    }
    let pre = match (i.has_rep_prefix(), i.has_repne_prefix(), i.has_lock_prefix()) {
        (false, false, false) => "",
        (true, false, false) => "rep",
        (false, true, false) => "repne",
        (false, false, true) => "lock",
        (true, true, false) => "rep repne",
        (true, false, true) => "rep lock",
        (false, true, true) => "repne lock",
        (true, true, true) => "rep repne lock",
    };
    FormKey { code: i.code(), ops, nops: n as u8, same: nregs >= 2 && regs[0] == regs[1], pre, seg: i.segment_prefix() }
}

pub fn form_str(key: &FormKey) -> String {
    let mut s = format!("{:?}", key.code).to_lowercase();
    if key.nops != 0 {
        s.push(' ');
        s += &key.ops[..key.nops as usize].join(",");
    }
    if key.same {
        s += " (same reg)";
    }
    if !key.pre.is_empty() {
        s = format!("{} {s}", key.pre);
    }
    if key.seg != R::None {
        s += &format!(" [{}]", register_name(key.seg));
    }
    s
}

#[derive(Clone, Copy)]
pub struct MemOp {
    pub base: Option<usize>,
    pub index: Option<usize>,
    pub scale: i64,
    pub disp: i64,
    /// Bytes accessed.
    pub size: i64,
    pub seg: &'static str,
    /// esp at the instruction minus esp on snippet entry (popfd pops 4).
    pub esp_delta: i64,
}

impl MemOp {
    pub fn new(base: Option<usize>, index: Option<usize>, scale: i64, disp: i64, size: i64, seg: &'static str) -> MemOp {
        MemOp { base, index, scale, disp, size, seg, esp_delta: 4 }
    }
}

fn reg_index(r: R) -> Option<usize> {
    between(r, R::EAX, R::EDI).then(|| r as usize - R::EAX as usize)
}

pub fn mem_op(i: &Instruction) -> Option<MemOp> {
    for k in 0..i.op_count() {
        if i.op_kind(k) == OpKind::Memory {
            return Some(MemOp::new(
                reg_index(i.memory_base()),
                reg_index(i.memory_index()),
                i.memory_index_scale() as i64,
                i.memory_displacement64() as i64 & M32,
                i.memory_size().size() as i64,
                register_name(i.memory_segment()),
            ));
        }
    }
    None
}

pub fn op_bits(i: &Instruction, k: u32) -> i64 {
    match i.op_kind(k) {
        OpKind::Register => match reg_class(i.op_register(k)) {
            "r32" => 32,
            "r16" => 16,
            "r8l" | "r8h" => 8,
            _ => 32,
        },
        OpKind::Memory => i.memory_size().size() as i64 * 8,
        _ => 32,
    }
}

#[inline]
pub fn mnemonic(i: &Instruction) -> &'static str {
    mnemonic_name(i.mnemonic())
}

pub fn is_shift(mn: &str) -> bool {
    matches!(mn, "shl" | "sal" | "shr" | "sar")
}

pub fn is_rotate(mn: &str) -> bool {
    matches!(mn, "rol" | "ror" | "rcl" | "rcr")
}

/// Masked immediate count of a shift/rotate, or None for a CL count.
pub fn shift_count(i: &Instruction) -> Option<i64> {
    let k = i.op_count() - 1;
    if i.op_kind(k) == OpKind::Register {
        return None;
    }
    Some(i.immediate(k) as i64 & 31)
}

/// Flags architecturally undefined after the instruction (AF is never
/// compared). `count` is the masked shift count, if relevant.
pub fn undefined_flags(mn: &str, bits: i64, count: Option<i64>) -> FlagSet {
    match mn {
        "mul" | "imul" => return U_SF | U_ZF | U_PF,
        "div" | "idiv" => return U_CF | U_OF | U_SF | U_ZF | U_PF,
        "bt" | "bts" | "btr" | "btc" => return U_OF | U_SF | U_PF,
        "bsf" | "bsr" => return U_CF | U_OF | U_SF | U_PF,
        _ => {}
    }
    if is_shift(mn) {
        return match count {
            None => U_OF | U_CF,
            Some(0) => 0,
            Some(c) => {
                let mut u = 0;
                if c != 1 {
                    u |= U_OF;
                }
                if matches!(mn, "shl" | "sal" | "shr") && c >= bits {
                    u |= U_CF;
                }
                u
            }
        };
    }
    if is_rotate(mn) || mn == "shld" || mn == "shrd" {
        if count == Some(0) {
            return 0;
        }
        let mut u = if count == Some(1) { 0 } else { U_OF };
        if (mn == "shld" || mn == "shrd") && count.is_none_or(|c| c > bits) {
            u |= U_CF | U_OF | U_SF | U_ZF | U_PF;
        }
        return u;
    }
    0
}

/// CL value classes for variable-count shifts/rotates.
pub fn count_ranges(mn: &str, bits: i64) -> Vec<(i64, i64)> {
    let mut r = vec![(0, 0), (1, 1), (2, bits - 1)];
    if bits < 32 {
        r.push((bits, bits));
        r.push((bits + 1, 31));
    }
    if (mn == "rcl" || mn == "rcr") && bits < 32 {
        r.push((bits + 1, bits + 1));
    }
    r.push((32, 255));
    r
}

pub fn undefined_for_range(mn: &str, bits: i64, lo: i64, hi: i64) -> FlagSet {
    let mut u = 0;
    for c in lo..=hi {
        u |= undefined_flags(mn, bits, Some(c & 31));
    }
    u
}

/// (stack registers that must be valid on entry, net pushes).
pub fn x87_info(i: &Instruction) -> (i64, i64) {
    let inc = -(i.fpu_stack_increment_info().increment() as i64);
    let mut need = 0;
    for k in 0..i.op_count() {
        if i.op_kind(k) == OpKind::Register && between(i.op_register(k), R::ST0, R::ST7) {
            need = need.max(i.op_register(k) as i64 - R::ST0 as i64 + 1);
        }
    }
    let mn = mnemonic(i);
    let implicit = matches!(
        mn,
        "fcompp" | "fucompp" | "fxch" | "fscale" | "fprem" | "fprem1" | "fpatan" | "fyl2x" | "fyl2xp1" | "faddp"
            | "fsubp" | "fsubrp" | "fmulp" | "fdivp" | "fdivrp" | "fcom" | "fcomp" | "fucom" | "fucomp"
    );
    if i.op_count() == 0 && implicit {
        need = need.max(2);
    }
    let pushes = matches!(mn, "fld" | "fild" | "fld1" | "fldz" | "fldpi" | "fldl2e" | "fldl2t" | "fldlg2" | "fldln2" | "fbld");
    let reads_st0 = !pushes
        && !matches!(
            mn,
            "fninit" | "finit" | "fnclex" | "fclex" | "fldcw" | "fnstcw" | "fstcw" | "fnstsw" | "fstsw" | "fnop"
                | "fwait" | "wait" | "ffree" | "ffreep" | "fincstp" | "fdecstp" | "fnstenv" | "fstenv" | "fldenv"
                | "fnsave" | "fsave" | "frstor" | "fxsave" | "fxrstor"
        );
    if reads_st0 {
        need = need.max(1);
    }
    (need, inc.max(0))
}
