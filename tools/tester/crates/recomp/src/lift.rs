//! x86-32 -> C++ instruction lifter.
//!
//! Each guest function becomes one C++ function `void <prefix>_<addr>(rc::Cpu& c)`.
//! Guest registers live in C++ locals inside a function and are written back to
//! the Cpu context around anything that leaves the function: calls, returns,
//! tail calls and traps. Only the registers the function writes are stored there
//! (crate::sync); the others still hold what the context does.
//!
//! Flags are evaluated lazily: a flag-setting instruction records C++
//! expressions for each flag, and only flags that are actually consumed (by a
//! branch, setcc, adc, ...) or live into another block are ever computed.
//! Compare-and-branch pairs are fused into direct C++ comparisons.
//!
//! x87 state lives in the Cpu context and is manipulated through helpers in
//! rc/guest.h. The direction flag lives in the context too (c.df).

use crate::bail;
use crate::cfg::{Block, FlagBug, Function, Insn, Kind, Program, register_name, unique, with_info};
use crate::emit::ModuleInfo;
use crate::pe::Import;
use crate::registers::{instruction_masks, kept, mask as register_mask, mergeable};
use crate::stack::StackDepths;
use crate::util::Res;
use iced_x86::{
    ConditionCode as CC, FlowControl as F, Formatter, Instruction, MasmFormatter, Mnemonic as M,
    OpAccess as A, OpKind as OK, Register as R, RflagsBits as RF,
};
use std::cell::RefCell;

/// The most that the stack audit's rc::audit::freed_by takes esp to rise by
/// (rc::audit::max_freed_by).
const MAX_FREED_BY: u32 = 32;

/// Flags as bits, in the order `FLAGS` lists their names.
pub const CF: u8 = 1;
pub const PF: u8 = 2;
pub const ZF: u8 = 4;
pub const SF: u8 = 8;
pub const OF: u8 = 16;
pub const ALL_FLAGS: u8 = 31;
pub const FLAGS: [&str; 5] = ["cf", "pf", "zf", "sf", "of"];
const FLAG_BITS: [u32; 5] = [RF::CF, RF::PF, RF::ZF, RF::SF, RF::OF];

/// The flags of a mask, their names in sorted order.
pub fn flag_names(flags: u8) -> Vec<&'static str> {
    [(CF, "cf"), (OF, "of"), (PF, "pf"), (SF, "sf"), (ZF, "zf")]
        .into_iter()
        .filter(|(bit, _)| flags & bit != 0)
        .map(|(_, n)| n)
        .collect()
}

/// A flag's bit by its name.
pub fn flag_bit(name: &str) -> Option<u8> {
    FLAGS.iter().position(|f| *f == name).map(|k| 1u8 << k)
}

/// iced's bit of a flag of `FLAGS`.
pub fn iced_flag(k: usize) -> u32 {
    FLAG_BITS[k]
}

fn from_iced(bits: u32) -> u8 {
    let mut out = 0;
    for (k, b) in FLAG_BITS.iter().enumerate() {
        if bits & b != 0 {
            out |= 1 << k;
        }
    }
    out
}

fn u_type(bits: u32) -> &'static str {
    match bits {
        8 => "uint8_t",
        16 => "uint16_t",
        32 => "uint32_t",
        64 => "uint64_t",
        _ => panic!("no integer of {bits} bits"),
    }
}

fn s_type(bits: u32) -> &'static str {
    match bits {
        8 => "int8_t",
        16 => "int16_t",
        32 => "int32_t",
        64 => "int64_t",
        _ => panic!("no integer of {bits} bits"),
    }
}

fn value_mask(bits: u32) -> u64 {
    match bits {
        8 => 0xFF,
        16 => 0xFFFF,
        32 => 0xFFFFFFFF,
        _ => panic!("no mask of {bits} bits"),
    }
}

fn sign_bit(bits: u32) -> u64 {
    match bits {
        8 => 0x80,
        16 => 0x8000,
        32 => 0x80000000,
        _ => panic!("no sign of {bits} bits"),
    }
}

fn reg32(r: R) -> Option<&'static str> {
    Some(match r {
        R::EAX => "eax",
        R::ECX => "ecx",
        R::EDX => "edx",
        R::EBX => "ebx",
        R::ESP => "esp",
        R::EBP => "ebp",
        R::ESI => "esi",
        R::EDI => "edi",
        _ => return None,
    })
}

fn reg16(r: R) -> Option<&'static str> {
    Some(match r {
        R::AX => "eax",
        R::CX => "ecx",
        R::DX => "edx",
        R::BX => "ebx",
        R::SP => "esp",
        R::BP => "ebp",
        R::SI => "esi",
        R::DI => "edi",
        _ => return None,
    })
}

fn reg8l(r: R) -> Option<&'static str> {
    Some(match r {
        R::AL => "eax",
        R::CL => "ecx",
        R::DL => "edx",
        R::BL => "ebx",
        _ => return None,
    })
}

fn reg8h(r: R) -> Option<&'static str> {
    Some(match r {
        R::AH => "eax",
        R::CH => "ecx",
        R::DH => "edx",
        R::BH => "ebx",
        _ => return None,
    })
}

fn segreg(r: R) -> Option<u64> {
    Some(match r {
        R::ES | R::SS | R::DS | R::GS => 0x2B,
        R::CS => 0x23,
        R::FS => 0x53,
        _ => return None,
    })
}

fn st_index(r: R) -> u32 {
    let k = (r as u32).wrapping_sub(R::ST0 as u32);
    assert!(k < 8, "{r:?} is not an x87 register");
    k
}

fn cc_name(c: CC) -> &'static str {
    match c {
        CC::o => "o",
        CC::no => "no",
        CC::b => "b",
        CC::ae => "ae",
        CC::e => "e",
        CC::ne => "ne",
        CC::be => "be",
        CC::a => "a",
        CC::s => "s",
        CC::ns => "ns",
        CC::p => "p",
        CC::np => "np",
        CC::l => "l",
        CC::ge => "ge",
        CC::le => "le",
        CC::g => "g",
        CC::None => panic!("no condition code"),
    }
}

/// The flags a condition needs, in the order its generic form asks for them.
fn cc_flags(cc: &str) -> &'static [usize] {
    const C: usize = 0;
    const P: usize = 1;
    const Z: usize = 2;
    const S: usize = 3;
    const O: usize = 4;
    match cc {
        "o" | "no" => &[O],
        "b" | "ae" => &[C],
        "e" | "ne" => &[Z],
        "be" | "a" => &[C, Z],
        "s" | "ns" => &[S],
        "p" | "np" => &[P],
        "l" | "ge" => &[S, O],
        "le" | "g" => &[Z, S, O],
        _ => panic!("no condition {cc}"),
    }
}

fn cc_generic(cc: &str, f: &[String; 5]) -> String {
    let (cf, pf, zf, sf, of) = (&f[0], &f[1], &f[2], &f[3], &f[4]);
    match cc {
        "o" => of.clone(),
        "no" => format!("!{of}"),
        "b" => cf.clone(),
        "ae" => format!("!{cf}"),
        "e" => zf.clone(),
        "ne" => format!("!{zf}"),
        "be" => format!("({cf} || {zf})"),
        "a" => format!("(!{cf} && !{zf})"),
        "s" => sf.clone(),
        "ns" => format!("!{sf}"),
        "p" => pf.clone(),
        "np" => format!("!{pf}"),
        "l" => format!("({sf} != {of})"),
        "ge" => format!("({sf} == {of})"),
        "le" => format!("({zf} || ({sf} != {of}))"),
        "g" => format!("(!{zf} && ({sf} == {of}))"),
        _ => panic!("no condition {cc}"),
    }
}

fn is_jcc(m: M) -> bool {
    matches!(
        m,
        M::Jo
            | M::Jno
            | M::Jb
            | M::Jae
            | M::Je
            | M::Jne
            | M::Jbe
            | M::Ja
            | M::Js
            | M::Jns
            | M::Jp
            | M::Jnp
            | M::Jl
            | M::Jge
            | M::Jle
            | M::Jg
    )
}

pub fn is_trap_mnemonic(mn: &str) -> bool {
    matches!(
        mn,
        "int3"
            | "int"
            | "int1"
            | "into"
            | "hlt"
            | "ud2"
            | "ud0"
            | "ud1"
            | "in"
            | "out"
            | "insb"
            | "insw"
            | "insd"
            | "outsb"
            | "outsw"
            | "outsd"
            | "cli"
            | "sti"
            | "iret"
            | "iretd"
            | "retf"
            | "lds"
            | "les"
            | "lfs"
            | "lgs"
            | "lss"
            | "arpl"
            | "bound"
            | "aaa"
            | "aas"
            | "daa"
            | "das"
            | "aam"
            | "aad"
            | "salc"
            | "str"
            | "sldt"
            | "sgdt"
            | "sidt"
            | "lgdt"
            | "lidt"
            | "lldt"
            | "ltr"
            | "smsw"
            | "lmsw"
            | "verr"
            | "verw"
            | "lar"
            | "lsl"
            | "clts"
            | "invd"
            | "wbinvd"
            | "invlpg"
            | "rdmsr"
            | "wrmsr"
            | "rdpmc"
            | "sysenter"
            | "sysexit"
            | "syscall"
            | "sysret"
            | "jmpe"
            | "icebp"
    )
}

/// The low 32 bits as an unsigned C++ literal in hexadecimal.
pub fn hexu(v: u64) -> String {
    format!("0x{:x}u", v & 0xFFFFFFFF)
}

/// An instruction as iced's MASM formatter prints it.
pub fn instruction_text(i: &Instruction) -> String {
    thread_local! {
        static FORMATTER: RefCell<MasmFormatter> = RefCell::new(MasmFormatter::new());
    }
    let mut s = String::with_capacity(32);
    FORMATTER.with(|f| f.borrow_mut().format(i, &mut s));
    s
}

/// A failure to lift one instruction, which becomes a trap in its place.
#[derive(Debug)]
pub struct LiftError(String);

type Lifted<T = ()> = Result<T, LiftError>;

macro_rules! lift_err {
    ($($t:tt)*) => { return Err(LiftError(format!($($t)*))) };
}

/// What a flag's value came from.
#[derive(Clone, Debug)]
enum Provider {
    Cmp(String, String, u32),
    Logic(String, u32),
    Unknown,
    Other,
}

const CALL_PROVIDER: i64 = -1;

/// Lazily evaluated flags for the block being emitted: per flag its expression
/// and provider, none meaning the function-level variable of the same name.
struct FlagState {
    f: [(String, Option<i64>); 5],
    providers: Vec<(i64, Provider)>,
}

impl FlagState {
    fn new() -> FlagState {
        FlagState {
            f: FLAGS.map(|k| (k.to_string(), None)),
            providers: Vec::new(),
        }
    }

    fn reset(&mut self) {
        for (k, name) in FLAGS.iter().enumerate() {
            if self.f[k].1.is_some() {
                self.f[k] = (name.to_string(), None);
            }
        }
        self.providers.clear();
    }

    fn provider(&self, pid: i64) -> &Provider {
        &self
            .providers
            .iter()
            .rev()
            .find(|(p, _)| *p == pid)
            .unwrap()
            .1
    }

    fn add_provider(&mut self, pid: i64, info: Provider) {
        self.providers.push((pid, info));
    }
}

/// A function's flag liveness per block, in block order.
#[derive(Clone, Default, Debug)]
pub struct Liveness {
    pub livein: Vec<u8>,
    pub liveout: Vec<u8>,
}

/// (rd, wr) of `ins` in `f`, given what the program knows of flags passed.
pub fn flag_rw(prog: &Program, f: &Function, ins: &Insn) -> (u8, u8) {
    let i = &ins.i;
    let mn = ins.mn();
    let fc = i.flow_control();
    if prog.flag_bug == FlagBug::CallsReadNoFlags && fc == F::Call {
        return (0, ALL_FLAGS);
    }
    if matches!(fc, F::Call | F::IndirectCall) {
        let rd = if i.op0_kind() == OK::NearBranch32 {
            entry_flags(prog, i.near_branch_target() as u32)
        } else {
            0
        };
        return (rd, ALL_FLAGS);
    }
    if fc == F::Return && prog.flag_return_funcs.contains(&f.entry) {
        return (ALL_FLAGS, 0); // published in c.rflags
    }
    let mut rd = from_iced(i.rflags_read());
    let mut wr = from_iced(i.rflags_modified());
    if matches!(fc, F::UnconditionalBranch | F::ConditionalBranch) {
        let t = i.near_branch_target() as u32;
        if t != f.entry && prog.is_boundary(t) {
            // A tail call, as in cfg::build_function.
            rd |= entry_flags(prog, t);
        }
    }
    if matches!(
        mn,
        M::Shl | M::Sal | M::Shr | M::Sar | M::Rol | M::Ror | M::Rcl | M::Rcr | M::Shld | M::Shrd
    ) {
        // Count may be zero at runtime, in which case flags are unchanged.
        // A conditional write neither kills nor uses the flags.
        let last = i.op_count() - 1;
        if i.op_kind(last) == OK::Register || i.immediate(last) & 31 == 0 {
            wr = 0;
        }
    }
    if matches!(mn, M::Bsf | M::Bsr) {
        wr = ZF; // we only model ZF; others "undefined"
    }
    if (i.has_rep_prefix() || i.has_repne_prefix())
        && matches!(
            mn,
            M::Scasb | M::Scasw | M::Scasd | M::Cmpsb | M::Cmpsw | M::Cmpsd
        )
    {
        wr = 0; // ecx == 0 leaves flags untouched
    }
    (rd, wr)
}

/// Flags a direct call or tail jump to t passes in, if t reads them on entry
/// (see emit::analyze_flags).
fn entry_flags(prog: &Program, t: u32) -> u8 {
    prog.flag_entry_funcs.get(&t).copied().unwrap_or(0)
}

pub fn liveness(prog: &Program, f: &Function, ignore_pushf: bool) -> Liveness {
    let n = f.blocks.len();
    let mut uses = vec![0u8; n];
    let mut defs = vec![0u8; n];
    for (k, b) in f.blocks.iter().enumerate() {
        let (mut u, mut d) = (0u8, 0u8);
        for ins in &b.insns {
            let (mut rd, wr) = flag_rw(prog, f, ins);
            if ignore_pushf && matches!(ins.mn(), M::Pushf | M::Pushfd) {
                rd = 0;
            }
            u |= rd & !d;
            d |= wr;
        }
        uses[k] = u;
        defs[k] = d;
    }
    let succs: Vec<Vec<usize>> = f
        .blocks
        .iter()
        .map(|b| b.succs.iter().filter_map(|s| f.block_index(*s)).collect())
        .collect();
    let mut livein = vec![0u8; n];
    let mut liveout = vec![0u8; n];
    let mut changed = true;
    while changed {
        changed = false;
        for k in (0..n).rev() {
            let out = succs[k].iter().fold(0u8, |m, s| m | livein[*s]);
            liveout[k] = out;
            let new = uses[k] | (out & !defs[k]);
            if new != livein[k] {
                livein[k] = new;
                changed = true;
            }
        }
    }
    Liveness { livein, liveout }
}

/// Flags the function reads before writing them; flags that only a pushf/pushfd
/// saves don't count.
pub fn entry_flags_read(prog: &Program, f: &Function, live: &Liveness) -> u8 {
    let k = f.block_index(f.entry).unwrap();
    if live.livein[k] == 0 {
        return 0;
    }
    liveness(prog, f, true).livein[k]
}

/// (call address, direct target) for calls followed by a flag read before any
/// flag write.
pub fn flag_call_sites(prog: &Program, f: &Function, live: &Liveness) -> Vec<(u32, Option<u32>)> {
    let mut res = Vec::new();
    for (k, b) in f.blocks.iter().enumerate() {
        let mut flags = live.liveout[k];
        for ins in b.insns.iter().rev() {
            let i = &ins.i;
            if matches!(i.flow_control(), F::Call | F::IndirectCall) {
                if flags != 0 {
                    let t =
                        (i.op0_kind() == OK::NearBranch32).then(|| i.near_branch_target() as u32);
                    res.push((ins.ip(), t));
                }
                flags = flag_rw(prog, f, ins).0; // flags the callee reads on entry
                continue;
            }
            let (mut rd, wr) = flag_rw(prog, f, ins);
            if matches!(ins.mn(), M::Pushf | M::Pushfd) {
                rd = 0; // saving whatever the flags are is harmless
            }
            flags = (flags & !wr) | rd;
        }
    }
    res
}

pub struct FunctionLifter<'a> {
    prog: &'a Program,
    module: &'a ModuleInfo,
    f: &'a Function,
    live: &'a Liveness,
    out: String,
    fl: FlagState,
    tmp: u32,
    pub warnings: Vec<String>,
    ip: u32,
    framed: bool,
    /// The stack audit's register parts that are surely in the body's
    /// `apend` (audit_insn): those the block has written since the last
    /// flush; and whether apend is surely 0, after a flush in the block.
    pending: u32,
    flushed: bool,
}

impl<'a> FunctionLifter<'a> {
    pub fn new(
        prog: &'a Program,
        module: &'a ModuleInfo,
        f: &'a Function,
        live: &'a Liveness,
    ) -> Self {
        FunctionLifter {
            prog,
            module,
            f,
            live,
            out: String::new(),
            fl: FlagState::new(),
            tmp: 0,
            warnings: Vec::new(),
            ip: 0,
            framed: false,
            pending: 0,
            flushed: false,
        }
    }

    fn w(&mut self, line: &str) {
        self.out.push_str("    ");
        if self.module.audit && self.ip != 0 {
            let line = self.audit_accesses(line);
            self.out.push_str(&line);
        } else {
            self.out.push_str(line);
        }
        self.out.push('\n');
    }

    /// In the stack audit's code, the accessors of guest memory in `line` of
    /// the instruction at self.ip as those that give the audit their
    /// instruction (rd32_at, rc/guest.h).
    fn audit_accesses(&self, line: &str) -> String {
        const ACCESSORS: [&str; 14] = [
            "rd8", "rd16", "rd32", "rd64", "rdf32", "rdf64", "ldf32", "ldf64", "wr8", "wr16",
            "wr32", "wr64", "wrf32", "wrf64",
        ];
        let ip = hexu(self.ip as u64);
        let mut out = line.to_string();
        for a in ACCESSORS {
            let from = format!("{a}(m, ");
            if out.contains(&from) {
                out = out.replace(&from, &format!("{a}_at({ip}, m, "));
            }
        }
        out
    }

    /// After the stack audit's code of an instruction from `start` in
    /// self.out: rc::audit::at before it where it passes guest memory to a
    /// helper (`rep movs`, an atomic, an 80-bit load), whose accesses go by
    /// rc::audit::insn_ip, as audit_accesses leaves no other `(m, `.
    fn audit_at(&mut self, start: usize) {
        if !self.module.audit {
            return;
        }
        let body = &self.out[start..];
        if body.contains("(m, ") || body.contains("(c, m, ") || body.contains("(c, m)") {
            let line = format!("    rc::audit::at({});\n", hexu(self.ip as u64));
            self.out.insert_str(start, &line);
        }
    }

    fn t(&mut self, prefix: &str) -> String {
        self.tmp += 1;
        format!("{prefix}{}", self.tmp)
    }

    fn warn(&mut self, msg: String) {
        self.warnings.push(format!("{:08x}: {msg}", self.f.entry));
    }

    fn reg_read(&self, r: R) -> Lifted<(String, u32)> {
        if let Some(n) = reg32(r) {
            return Ok((n.to_string(), 32));
        }
        if let Some(n) = reg16(r) {
            return Ok((format!("(uint16_t){n}"), 16));
        }
        if let Some(n) = reg8l(r) {
            return Ok((format!("(uint8_t){n}"), 8));
        }
        if let Some(n) = reg8h(r) {
            return Ok((format!("(uint8_t)({n} >> 8)"), 8));
        }
        if let Some(v) = segreg(r) {
            return Ok((format!("(uint16_t){}", hexu(v)), 16));
        }
        lift_err!("unsupported register {}", register_name(r))
    }

    fn reg_write(&self, r: R, expr: &str) -> Lifted<String> {
        if let Some(n) = reg32(r) {
            return Ok(format!("{n} = (uint32_t)({expr});"));
        }
        if let Some(n) = reg16(r) {
            return Ok(format!("{n} = ({n} & 0xFFFF0000u) | (uint16_t)({expr});"));
        }
        if let Some(n) = reg8l(r) {
            return Ok(format!("{n} = ({n} & 0xFFFFFF00u) | (uint8_t)({expr});"));
        }
        if let Some(n) = reg8h(r) {
            return Ok(format!(
                "{n} = ({n} & 0xFFFF00FFu) | ((uint32_t)(uint8_t)({expr}) << 8);"
            ));
        }
        if segreg(r).is_some() {
            return Ok("/* segment register write ignored */".to_string());
        }
        lift_err!("unsupported register write {}", register_name(r))
    }

    fn reg_bits(&self, r: R) -> Lifted<u32> {
        if reg32(r).is_some() {
            return Ok(32);
        }
        if reg16(r).is_some() || segreg(r).is_some() {
            return Ok(16);
        }
        if reg8l(r).is_some() || reg8h(r).is_some() {
            return Ok(8);
        }
        lift_err!("unsupported register {}", register_name(r))
    }

    fn ea_expr(&self, i: &Instruction, with_seg: bool) -> Lifted<String> {
        let mut parts: Vec<String> = Vec::with_capacity(3);
        if i.memory_base() != R::None {
            let Some(n) = reg32(i.memory_base()) else {
                lift_err!(
                    "unsupported base register {}",
                    register_name(i.memory_base())
                )
            };
            parts.push(n.to_string());
        }
        if i.memory_index() != R::None {
            let Some(idx) = reg32(i.memory_index()) else {
                lift_err!(
                    "unsupported index register {}",
                    register_name(i.memory_index())
                )
            };
            let sc = i.memory_index_scale();
            parts.push(if sc == 1 {
                idx.to_string()
            } else {
                format!("{idx} * {sc}u")
            });
        }
        let disp = i.memory_displacement64() & 0xFFFFFFFF;
        if disp != 0 || parts.is_empty() {
            parts.push(hexu(disp));
        }
        let mut e = parts.join(" + ");
        if parts.len() > 1 {
            e = format!("(uint32_t)({e})");
        }
        if with_seg {
            let seg = i.memory_segment();
            if seg == R::FS {
                e = format!("(uint32_t)(c.fs_base + {e})");
            } else if seg == R::GS {
                lift_err!("gs segment access");
            }
        }
        Ok(e)
    }

    fn mem_bits(&self, i: &Instruction) -> u32 {
        i.memory_size().size() as u32 * 8
    }

    fn op_bits(&self, i: &Instruction, k: u32) -> Lifted<u32> {
        match i.op_kind(k) {
            OK::Register => self.reg_bits(i.op_register(k)),
            OK::Memory => Ok(self.mem_bits(i)),
            OK::Immediate8 => Ok(8),
            OK::Immediate16 | OK::Immediate8to16 => Ok(16),
            OK::Immediate32 | OK::Immediate8to32 => Ok(32),
            kind => lift_err!("op_bits for kind {}", kind as u32),
        }
    }

    fn rd(&self, i: &Instruction, k: u32, bits: u32, ea: Option<&str>) -> Lifted<String> {
        match i.op_kind(k) {
            OK::Register => {
                let (e, rb) = self.reg_read(i.op_register(k))?;
                Ok(if rb != bits {
                    format!("({})({e})", u_type(bits))
                } else {
                    e
                })
            }
            OK::Memory => Ok(format!(
                "rd{bits}(m, {})",
                ea.expect("a memory operand's address")
            )),
            OK::Immediate8
            | OK::Immediate16
            | OK::Immediate32
            | OK::Immediate8to16
            | OK::Immediate8to32
            | OK::Immediate8_2nd => Ok(format!(
                "({}){}",
                u_type(bits),
                hexu(i.immediate(k) & value_mask(bits))
            )),
            kind => lift_err!("read of operand kind {}", kind as u32),
        }
    }

    fn wr(
        &self,
        i: &Instruction,
        k: u32,
        bits: u32,
        ea: Option<&str>,
        expr: &str,
    ) -> Lifted<String> {
        match i.op_kind(k) {
            OK::Register => self.reg_write(i.op_register(k), expr),
            OK::Memory => Ok(format!(
                "wr{bits}(m, {}, ({})({expr}));",
                ea.unwrap_or("None"),
                u_type(bits)
            )),
            kind => lift_err!("write of operand kind {}", kind as u32),
        }
    }

    fn has_mem(&self, i: &Instruction) -> bool {
        (0..i.op_count()).any(|k| i.op_kind(k) == OK::Memory)
    }

    fn load_ea(&mut self, i: &Instruction) -> Lifted<Option<String>> {
        if !self.has_mem(i) {
            return Ok(None);
        }
        let e = self.ea_expr(i, true)?;
        if e.starts_with("0x") {
            return Ok(Some(e));
        }
        let name = self.t("ea");
        self.w(&format!("const uint32_t {name} = {e};"));
        Ok(Some(name))
    }

    /// Flags' expressions of the zero, sign and parity of `r`.
    fn set_szp(&mut self, r: &str) {
        self.set_flag(ZF, format!("({r} == 0)"));
        self.set_flag(SF, format!("rc::sgn({r})"));
        self.set_flag(PF, format!("rc::par({r})"));
    }

    fn set_flag(&mut self, bit: u8, expr: String) {
        let k = bit.trailing_zeros() as usize;
        self.fl.f[k] = (expr, Some(self.ip as i64));
    }

    fn set_provider(&mut self, info: Provider) {
        self.fl.add_provider(self.ip as i64, info);
    }

    fn unknown(&self, k: usize) -> bool {
        self.fl.f[k]
            .1
            .is_some_and(|pid| matches!(self.fl.provider(pid), Provider::Unknown))
    }

    fn flag(&mut self, k: usize) -> String {
        if self.unknown(k) {
            self.warn(format!(
                "{:08x}: reads flag {} after call (assumed false)",
                self.ip, FLAGS[k]
            ));
        }
        self.fl.f[k].0.clone()
    }

    fn materialize_one(&mut self, k: usize, warn_unknown: bool) {
        if self.fl.f[k].1.is_some() {
            if warn_unknown && self.unknown(k) {
                self.warn(format!(
                    "{:08x}: flag {} live out of block after call/div",
                    self.ip, FLAGS[k]
                ));
            }
            let line = format!("{} = {};", FLAGS[k], self.fl.f[k].0);
            self.w(&line);
            self.fl.f[k] = (FLAGS[k].to_string(), None);
        }
    }

    fn materialize(&mut self) {
        for k in 0..5 {
            self.materialize_one(k, false);
        }
    }

    /// After a call: flag values are unknown (MSVC never keeps flags live across calls).
    fn clobber_flags(&mut self) {
        self.fl.add_provider(CALL_PROVIDER, Provider::Unknown);
        for k in 0..5 {
            self.fl.f[k] = ("false".to_string(), Some(CALL_PROVIDER));
        }
    }

    fn set_unknown(&mut self) {
        self.set_provider(Provider::Unknown);
        let pid = self.ip as i64;
        for k in 0..5 {
            self.fl.f[k] = ("false".to_string(), Some(pid));
        }
    }

    fn cond(&mut self, cc: &str) -> String {
        let need = cc_flags(cc);
        let first = self.fl.f[need[0]].1;
        if need.iter().all(|k| self.fl.f[*k].1 == first) {
            if let Some(pid) = first {
                if let Some(fused) = fused_cond(cc, self.fl.provider(pid)) {
                    return fused;
                }
            }
        }
        let mut exprs: [String; 5] = Default::default();
        for k in need {
            exprs[*k] = self.flag(*k);
        }
        cc_generic(cc, &exprs)
    }

    /// The function's C++, named `name` rather than its own (the original of a
    /// hand-written function, emit's `originals`).
    pub fn lift(&mut self, name: Option<&str>) -> Res<String> {
        let f = self.f;
        let own = self.module.fname(f.entry);
        let name = name.unwrap_or(&own);
        let framed = !f.resumes.is_empty() || self.prog.return_frames.contains(&f.entry);
        self.framed = framed;
        let comment = format!("// {}", f.name);
        let mut hdr: Vec<String> = if !framed {
            vec![
                comment,
                format!("void {name}(rc::Cpu& c) {{"),
                "    RC_LOCALS;".to_string(),
            ]
        } else if f.resumes.is_empty() {
            // Only returned from by rc::return_far.
            vec![
                comment,
                format!("void {name}_body(rc::Cpu& c, uint32_t) {{"),
                "    RC_LOCALS;".to_string(),
            ]
        } else {
            // Entered again at a resume point after a non-local jump, with the
            // registers the jumping code left in c (rc::run_resumable).
            let cases: Vec<String> = f
                .resumes
                .iter()
                .map(|r| format!("case {}: goto L_{r:08x};", hexu(*r as u64)))
                .collect();
            let hdr = vec![
                comment,
                format!("void {name}_body(rc::Cpu& c, uint32_t at) {{"),
                "    RC_LOCALS;".to_string(),
                format!("    switch (at) {{ {} }}", cases.join(" ")),
            ];
            for r in &f.resumes {
                if let Some(k) = f.block_index(*r) {
                    let live = self.live.livein[k];
                    if live != 0 {
                        self.warn(format!(
                            "{r:08x}: resume point reads flags {} (assumed false)",
                            flag_names(live).join(", ")
                        ));
                    }
                }
            }
            hdr
        };
        // A function of the heap is also the heap audit's (rc/audit.h).
        let heap = self.module.heap.get(&f.entry);
        let entry = hexu(f.entry as u64);
        let audit_scope = match heap {
            Some(role) => {
                let scope = if *role != "wrapper" {
                    format!(
                        " const rc::audit::HeapScope heap_scope(c, rc::audit::HeapRole::{role});"
                    )
                } else {
                    String::new()
                };
                format!("    const rc::audit::Scope audit_scope(c.esp, {entry}, true);{scope}")
            }
            None => format!("    const rc::audit::Scope audit_scope(c.esp, {entry});"),
        };
        if self.module.audit {
            // A body that a resume enters again keeps its call's scope, in the
            // wrapper below; the frames the resume left are dead. Before the
            // resume points' switch, which jumps past it.
            // The audit's register state that the body holds (audit_insn), after
            // the scope, which changes it, and before the resume points' switch:
            // a resume enters with nothing pending.
            let locals = "    rc::audit::Thread* const ats = rc::audit::reg_thread(); \
                          uint32_t asus = rc::audit::suspect_of(ats), apend = 0; \
                          uint32_t aw[9] = {}; (void)asus; (void)aw;";
            hdr.insert(
                3,
                format!(
                    "{}\n{locals}",
                    if framed {
                        "    rc::audit::freed(c.esp);".to_string()
                    } else {
                        audit_scope.clone()
                    }
                ),
            );
        }
        // A framed function counts its calls in its wrapper, which a resume
        // does not enter again.
        let hit = self.module.coverage_hit(f.entry);
        if !framed {
            if let Some(h) = &hit {
                hdr.insert(3, h.clone());
            }
        }
        if self.prog.flag_entry_funcs.contains_key(&f.entry) {
            // Reads flags its caller set before the call (published in c.rflags).
            hdr.push("    rc::split_eflags(c, c.rflags, cf, pf, zf, sf, of);".to_string());
        }
        let endless = f.endless();
        for (idx, b) in f.blocks.iter().enumerate() {
            let va = b.start;
            let next = f.blocks.get(idx + 1).map(|n| n.start);
            self.out.push_str(&format!("L_{va:08x}: {{\n"));
            self.fl.reset();
            self.tmp = 0;
            self.pending = 0;
            self.flushed = false;
            if endless.contains(&va) {
                self.w("rc::spin();");
            }
            if let Err(LiftError(msg)) = self.lift_block(idx, b, next) {
                let at = if self.ip != 0 { self.ip } else { va };
                self.w("RC_SYNC_OUT;");
                self.w(&format!(
                    "rc::trap(c, {}, \"lift error: {msg}\");",
                    hexu(at as u64)
                ));
                self.warn(format!("lift error at {at:08x}: {msg}"));
            }
            self.out.push_str("}\n");
        }
        // Entry block is always first because it has the lowest address only
        // if nothing precedes it; jump to it explicitly to be safe.
        if f.blocks.first().is_some_and(|b| b.start != f.entry) {
            hdr.push(format!("    goto L_{:08x};", f.entry));
        }
        let mut tail: Vec<String> = vec!["}".to_string(), String::new()];
        let scope = if self.module.audit {
            Some(audit_scope)
        } else {
            None
        };
        if !f.resumes.is_empty() {
            let frame_pointer = self.prog.has_frame_pointer(f.entry);
            let mut points = Vec::with_capacity(f.resumes.len());
            for r in &f.resumes {
                points.push(format!(
                    "{{{}, {}u}}",
                    hexu(*r as u64),
                    self.resume_depth(*r, frame_pointer)?
                ));
            }
            tail.push(format!(
                "static const rc::ResumePoint {name}_resumes[] = {{{}}};",
                points.join(", ")
            ));
            tail.push(format!("void {name}(rc::Cpu& c) {{"));
            tail.extend(hit);
            tail.extend(scope);
            tail.push(format!(
                "    rc::run_resumable(c, {name}_body, {name}_resumes, {}u, {});",
                f.resumes.len(),
                if frame_pointer { "true" } else { "false" }
            ));
            tail.extend(["}".to_string(), String::new()]);
        } else if framed {
            tail.push(format!("void {name}(rc::Cpu& c) {{"));
            tail.extend(hit);
            tail.extend(scope);
            tail.push(format!(
                "    rc::run_resumable(c, {name}_body, nullptr, 0u, false);"
            ));
            tail.extend(["}".to_string(), String::new()]);
        }
        let mut text = hdr.join("\n");
        text.push('\n');
        text.push_str(&self.out);
        // The stores where control leaves: of the registers the function writes.
        let mut text = crate::sync::resolve(&text);
        text.push_str(&tail.join("\n"));
        Ok(text)
    }

    /// How far below the entry esp ebp (with a frame pointer) or else esp is at
    /// a resume point: what tells the running calls of the function apart
    /// (rc::ResumePoint). Without a frame pointer the point is a setjmp return,
    /// which longjmp enters with the esp after the call.
    fn resume_depth(&self, va: u32, frame_pointer: bool) -> Res<u32> {
        if frame_pointer {
            return Ok(4);
        }
        let depths = StackDepths::new(self.prog).block_depths(self.f, va);
        match depths.iter().next() {
            Some(Some(d)) if depths.len() == 1 => Ok((-*d) as u32),
            _ => bail!(
                "{:08x}: resume point {va:08x} in a function without a frame pointer is at an unknown stack depth, which cannot tell its calls apart",
                self.f.entry
            ),
        }
    }

    fn lift_block(&mut self, idx: usize, b: &Block, next: Option<u32>) -> Lifted {
        if b.insns.is_empty() {
            self.w(&format!(
                "rc::trap(c, {}, \"undecodable instruction\");",
                hexu(b.start as u64)
            ));
            return Ok(());
        }
        let (last, rest) = b.insns.split_last().unwrap();
        for ins in rest {
            self.ip = ins.ip();
            self.lift_insn(ins)?;
        }
        self.ip = last.ip();
        self.lift_terminator(idx, b, last, next)
    }

    fn goto(target: u32) -> String {
        format!("goto L_{target:08x};")
    }

    fn end_block_flags(&mut self, idx: usize) {
        for name in flag_names(self.live.liveout[idx]) {
            let k = FLAGS.iter().position(|f| *f == name).unwrap();
            self.materialize_one(k, true);
        }
    }

    fn lift_terminator(&mut self, idx: usize, b: &Block, ins: &Insn, next: Option<u32>) -> Lifted {
        if matches!(b.kind, Kind::Fall | Kind::Trap | Kind::Noret) {
            // Those lift their last instruction with lift_insn.
            return self.lift_terminator_body(idx, b, ins, next);
        }
        let local = matches!(b.kind, Kind::Jmp | Kind::Jcc);
        self.audit_insn(ins, local);
        if !local {
            // A return, or a jump out of the function: what the body holds
            // goes to the thread first (audit_insn).
            self.audit_flush();
        }
        let start = self.out.len();
        let r = self.lift_terminator_body(idx, b, ins, next);
        self.audit_at(start);
        r
    }

    fn lift_terminator_body(&mut self, idx: usize, b: &Block, ins: &Insn, next: Option<u32>) -> Lifted {
        let k = b.kind;
        let i = &ins.i;
        let mn = ins.mn_name();
        match k {
            Kind::Fall | Kind::Trap | Kind::Noret => {
                // Last instruction is an ordinary one (or a call).
                if k == Kind::Trap
                    && (is_trap_mnemonic(mn)
                        || matches!(i.flow_control(), F::Interrupt | F::Exception))
                {
                    self.audit_flush();
                    self.w("RC_SYNC_OUT;");
                    self.w(&format!(
                        "rc::trap(c, {}, \"{mn}\");",
                        hexu(ins.ip() as u64)
                    ));
                    return Ok(());
                }
                if k == Kind::Trap && i.flow_control() == F::UnconditionalBranch {
                    self.audit_flush();
                    self.w("RC_SYNC_OUT;");
                    self.w(&format!(
                        "rc::trap(c, {}, \"jmp outside code\");",
                        hexu(ins.ip() as u64)
                    ));
                    return Ok(());
                }
                self.lift_insn(ins)?;
                if k != Kind::Fall {
                    self.audit_flush();
                }
                match k {
                    Kind::Fall => {
                        self.end_block_flags(idx);
                        if let Some(s) = b.succs.first() {
                            if Some(*s) != next {
                                self.w(&Self::goto(*s));
                            }
                        }
                    }
                    Kind::Trap => {
                        self.w("RC_SYNC_OUT;");
                        self.w(&format!(
                            "rc::trap(c, {}, \"execution fell off decoded code\");",
                            hexu(ins.next() as u64)
                        ));
                    }
                    _ => {
                        self.w("RC_SYNC_OUT;");
                        self.w(&format!(
                            "rc::trap(c, {}, \"returned from noreturn call\");",
                            hexu(ins.next() as u64)
                        ));
                    }
                }
                Ok(())
            }
            Kind::Jmp => {
                self.end_block_flags(idx);
                if Some(b.succs[0]) != next {
                    self.w(&Self::goto(b.succs[0]));
                }
                Ok(())
            }
            Kind::Tail => {
                let target = b.target.unwrap();
                if self.prog.flag_bug != FlagBug::TailsKeepFlags {
                    self.publish_entry_flags(target, true);
                }
                self.w("RC_SYNC_OUT;");
                let call = format!(
                    "{}{}(c);{}",
                    self.audit_calling(),
                    self.module.callee(target),
                    self.audit_tail(ins, target)
                );
                self.w(&call);
                self.w("return;");
                Ok(())
            }
            Kind::Jcc | Kind::Tailcc | Kind::Trapcc => {
                let cexpr = self.branch_cond(ins)?;
                self.end_block_flags(idx);
                let target = b.target.unwrap();
                match k {
                    Kind::Jcc => self.w(&format!("if ({cexpr}) {}", Self::goto(target))),
                    Kind::Tailcc => {
                        let publish = if matches!(self.prog.flag_bug, FlagBug::TailsKeepFlags | FlagBug::ConditionalTailsKeepFlags) {
                            String::new()
                        } else {
                            self.publish_entry_flags(target, false)
                        };
                        let line = format!(
                            "if ({cexpr}) {{ {publish}RC_SYNC_OUT; {}{}(c);{} return; }}",
                            self.audit_calling(),
                            self.module.callee(target),
                            self.audit_tail(ins, target)
                        );
                        self.w(&line);
                    }
                    _ => self.w(&format!(
                        "if ({cexpr}) {{ RC_SYNC_OUT; rc::trap(c, {}, \"branch outside code\"); }}",
                        hexu(ins.ip() as u64)
                    )),
                }
                if Some(ins.next()) != next {
                    self.w(&Self::goto(ins.next()));
                }
                Ok(())
            }
            Kind::Ret => {
                let n = if i.op_count() != 0 { i.immediate(0) } else { 0 };
                let bytes = 4 + n;
                if self.prog.flag_return_funcs.contains(&self.f.entry) {
                    self.materialize();
                    self.w("c.rflags = rc::make_eflags(c, cf, pf, zf, sf, of);");
                }
                self.w(&format!("esp += {bytes}u;"));
                if self.module.audit {
                    let ip = hexu(ins.ip() as u64);
                    if bytes <= MAX_FREED_BY as u64 {
                        self.w(&format!("rc::audit::ret_by<{bytes}>(esp, {ip});"));
                    } else {
                        self.w(&format!("rc::audit::ret(esp, {ip});"));
                    }
                }
                self.w("RC_SYNC_OUT;");
                if !self.prog.far_rets.contains(&(self.f.entry, ins.ip())) {
                    self.w("return;");
                } else if self.framed {
                    // c.frames is this call's own: popping its return address is
                    // an ordinary return.
                    self.w(&format!("if (esp - {bytes}u != c.frames->entry_esp) rc::return_far(c, esp - {bytes}u, {});", hexu(ins.ip() as u64)));
                    self.w("return;");
                } else {
                    self.w(&format!(
                        "rc::return_far(c, esp - {bytes}u, {});",
                        hexu(ins.ip() as u64)
                    ));
                }
                Ok(())
            }
            Kind::Jmpi => {
                if let Some(imp) = self.import_slot(i) {
                    self.w("RC_SYNC_OUT;");
                    let line = format!(
                        "{}{}{}",
                        self.audit_calling(),
                        self.audit_import(&self.import_call(imp)),
                        self.audit_returned(ins, true, "c.esp")
                    );
                    self.w(&line);
                    self.w("return;");
                    return Ok(());
                }
                let ea = self.load_ea(i)?;
                let tv = self.t("jt");
                let value = self.rd(i, 0, 32, ea.as_deref())?;
                self.w(&format!("const uint32_t {tv} = {value};"));
                self.end_block_flags(idx);
                if let Some(sw) = b.switch.as_ref().filter(|s| !s.is_empty()) {
                    self.w(&format!("switch ({tv}) {{"));
                    for t in unique(sw) {
                        if self.f.has_block(t) {
                            self.w(&format!("case {}: {}", hexu(t as u64), Self::goto(t)));
                        }
                    }
                    self.w("default: break;");
                    self.w("}");
                }
                self.w("RC_SYNC_OUT;");
                let line = format!("{}rc::call_indirect(c, {tv});", self.audit_calling());
                self.w(&line);
                self.w("return;");
                Ok(())
            }
        }
    }

    fn import_call(&self, imp: &Import) -> String {
        self.module.import_call(imp)
    }

    /// Before entering a function that reads flags on entry: materialise the
    /// flags and publish them in c.rflags.
    fn publish_entry_flags(&mut self, target: u32, emit: bool) -> String {
        let Some(&flags) = self.prog.flag_entry_funcs.get(&target) else {
            return String::new();
        };
        for name in flag_names(flags) {
            let k = FLAGS.iter().position(|f| *f == name).unwrap();
            if self.unknown(k) {
                self.warn(format!(
                    "{:08x}: passes flag {name} to {target:08x} after call/div (assumed false)",
                    self.ip
                ));
            }
        }
        self.materialize();
        let line = "c.rflags = rc::make_eflags(c, cf, pf, zf, sf, of); ";
        if emit {
            self.w(line.trim());
        }
        line.to_string()
    }

    fn branch_cond(&mut self, ins: &Insn) -> Lifted<String> {
        let mn = ins.mn();
        if is_jcc(mn) {
            return Ok(self.cond(cc_name(ins.i.condition_code())));
        }
        match mn {
            M::Jecxz => Ok("(ecx == 0)".to_string()),
            M::Jcxz => Ok("((uint16_t)ecx == 0)".to_string()),
            M::Loop | M::Loope | M::Loopne => {
                self.w("ecx -= 1;");
                if mn == M::Loop {
                    return Ok("(ecx != 0)".to_string());
                }
                let z = self.flag(2);
                Ok(if mn == M::Loope {
                    format!("(ecx != 0 && {z})")
                } else {
                    format!("(ecx != 0 && !{z})")
                })
            }
            _ => lift_err!("conditional branch {}", ins.mn_name()),
        }
    }

    fn import_slot(&self, i: &Instruction) -> Option<&'a Import> {
        if i.op_kind(0) == OK::Memory
            && i.memory_base() == R::None
            && i.memory_index() == R::None
            && matches!(i.memory_segment(), R::DS | R::None)
        {
            return self.prog.import_at(i.memory_displacement64() & 0xFFFFFFFF);
        }
        None
    }

    /// The stack audit's hook before an instruction (rc/audit.h): the register
    /// parts it reads, pushes and writes. `local` for one that goes on in the
    /// function, to the next or by a direct jump, which has no hook where it
    /// uses none of those parts, no memory and not esp. Its address goes with
    /// each hook that needs it, the accesses too (audit_accesses), but for
    /// those of guest.h's helpers (audit_at).
    ///
    /// The audit's register state that changes only at the hooks of calls,
    /// returns, pops of eax, ecx and edx and the slow paths stays in the
    /// body's locals in between (rc::audit::reads_in): `asus`, the thread's
    /// suspect, loaded at the body's entry and after each of those; `apend`,
    /// the parts the body has written since it last told the thread
    /// (audit_flush); and `aw`, the last writer of each of those. A part in
    /// apend is the frame's own, which only the frame's writes change: an
    /// instruction tests only its reads of the other parts, and the thread
    /// learns the writes before the hooks that look at them (a call's, a
    /// return's and Scope's), which are the only ways out of the body but
    /// traps, as a callee's exception or longjmp unwinds the body only from
    /// a call. A resume enters the body again with nothing pending.
    /// `pending` is what the lifter knows apend holds, which spares the tests
    /// it would fold.
    ///
    /// A change bit by bit (`keep`) leaves a part that another frame wrote as
    /// it was, which needs the thread's state: where a part of it may be such,
    /// it is told with insn.
    fn audit_insn(&mut self, ins: &Insn, local: bool) {
        if !self.module.audit {
            return;
        }
        let (rd, rp, wr) = instruction_masks(ins);
        let next = matches!(
            ins.i.flow_control(),
            F::Next | F::UnconditionalBranch | F::ConditionalBranch
        );
        let quiet = local
            && next
            && with_info(&ins.i, |info| {
                info.used_memory().is_empty()
                    && info
                        .used_registers()
                        .iter()
                        .all(|u| !matches!(u.register(), R::ESP | R::SP))
            });
        if quiet && rd | rp | wr == 0 {
            return;
        }
        let ip = hexu(ins.ip() as u64);
        let merges = mergeable(ins, rd) | mergeable(ins, rp);
        let keep = kept(ins, rd, wr) & !self.pending;
        // The parts above each register's low byte. One in apend is the
        // frame's own, which rc::audit::poison passes over.
        const POISONABLE: u32 = 0o666;
        if merges & POISONABLE & !self.pending != 0 {
            // The poison option's (rc/audit.h), before the instruction reads.
            self.w(&format!(
                "rc::audit::poison({ip}, eax, ecx, edx, {merges:#x}, apend);"
            ));
        }
        let (r, p) = (rd & !self.pending, rp & !self.pending);
        let mut fast = String::new();
        if r | p != 0 {
            fast.push_str(&format!(
                "rc::audit::reads_in(ats, asus, apend, {ip}, {r:#x}, {p:#x}, {merges:#x});"
            ));
        }
        if wr != 0 {
            fast.push_str(&format!(" apend |= {wr:#x};"));
            for k in 0..9 {
                if wr >> k & 1 != 0 {
                    fast.push_str(&format!(" aw[{k}] = {ip};"));
                }
            }
        }
        let fast = fast.trim().to_string();
        if keep != 0 {
            // Where none of `keep` is another frame's, a write as any other.
            let line = format!(
                "if ({keep:#x} & ~apend & asus) [[unlikely]] {{ rc::audit::flush(ats, apend, asus, aw); \
                 rc::audit::insn({ip}, {rd:#x}, {rp:#x}, {wr:#x}, {keep:#x}, {merges:#x}); \
                 asus = rc::audit::suspect_of(ats); }} else {{ {fast} }}"
            );
            self.w(&line);
        } else if !fast.is_empty() {
            self.w(&fast);
        }
        if wr != 0 {
            self.flushed = false;
            if keep == 0 {
                self.pending |= wr;
            }
        }
        if !next {
            // A call, a return or a jump out of the function.
            self.audit_flush();
        }
    }

    /// What the body holds of the registers' writers goes to the thread
    /// (audit_insn).
    fn audit_flush(&mut self) {
        if !self.module.audit || self.flushed {
            return;
        }
        self.w("rc::audit::flush(ats, apend, asus, aw);");
        self.pending = 0;
        self.flushed = true;
    }

    /// Before the call at self.ip.
    fn audit_calling(&self) -> String {
        if self.module.audit {
            format!("rc::audit::calling({}); ", hexu(self.ip as u64))
        } else {
            String::new()
        }
    }

    /// An import call, which writes guest memory past the audit's hooks
    /// (rc::audit::HostCall).
    fn audit_import(&self, call: &str) -> String {
        if self.module.audit {
            format!("{{ const rc::audit::HostCall host(c.esp); {call}; }}")
        } else {
            format!("{call};")
        }
    }

    /// After a call returns: what the callee left below esp is dead, and `host`
    /// for a callee whose writes to the registers the audit does not see (an
    /// import, a hand-written function).
    fn audit_returned(&self, ins: &Insn, host: bool, esp: &str) -> String {
        if !self.module.audit {
            return String::new();
        }
        // The callee changed the thread's suspect (audit_insn).
        format!(
            " rc::audit::returned({esp}, {}, {}); asus = rc::audit::suspect_of(ats);",
            hexu(ins.ip() as u64),
            if host { "true" } else { "false" }
        )
    }

    /// After a tail call of a hand-written function: as audit_returned. A
    /// recompiled target tells the audit itself, and the caller's call site
    /// notes what it keeps.
    fn audit_tail(&self, ins: &Insn, target: u32) -> String {
        if self.module.hand_written.contains(&target) {
            self.audit_returned(ins, true, "c.esp")
        } else {
            String::new()
        }
    }

    fn lift_insn(&mut self, ins: &Insn) -> Lifted {
        let i = &ins.i;
        self.w(&format!("// {:08x} {}", ins.ip(), instruction_text(i)));
        self.audit_insn(ins, true);
        let start = self.out.len();
        self.lift_insn_body(ins)?;
        self.audit_at(start);
        if let Some(&(from, size)) = self.module.dead_copies.get(&ins.ip()) {
            let whole = i.memory_size().size() as u32;
            if ins.mn() != M::Mov || i.op0_kind() != OK::Memory || from + size > whole {
                lift_err!("{:08x}: a dead copy that is no mov to memory of those bytes", ins.ip());
            }
            let at = self.ea_expr(i, true)?;
            let (at, size) = if size == 0 { (at, whole) } else { (format!("(uint32_t)({at} + {from}u)"), size) };
            self.w(&format!("rc::shadow_dead_copy(m, {at}, {size}u);"));
        }
        if self.module.audit
            && !matches!(
                ins.mn(),
                M::Push | M::Pushad | M::Pushfd | M::Pushf | M::Call | M::Enter
            )
        {
            let frees = with_info(i, |info| {
                info.used_registers().iter().any(|u| {
                    u.register() == R::ESP && matches!(u.access(), A::Write | A::ReadWrite)
                })
            });
            if frees {
                // By how much the instruction raises esp, where it is a
                // constant that rc::audit::freed_by takes.
                let by = match ins.mn() {
                    M::Pop if !(i.op0_kind() == OK::Register && matches!(i.op0_register(), R::ESP | R::SP)) => {
                        i.stack_pointer_increment() as u32
                    }
                    M::Add
                        if i.op0_kind() == OK::Register
                            && i.op0_register() == R::ESP
                            && matches!(i.op1_kind(), OK::Immediate8to32 | OK::Immediate32) =>
                    {
                        i.immediate(1) as u32
                    }
                    _ => 0,
                };
                let ip = hexu(ins.ip() as u64);
                if (1..=MAX_FREED_BY).contains(&by) {
                    self.w(&format!("rc::audit::freed_by<{by}>(esp, {ip});"));
                } else {
                    self.w(&format!("rc::audit::freed(esp, {ip});"));
                }
            }
        }
        Ok(())
    }

    fn lift_insn_body(&mut self, ins: &Insn) -> Lifted {
        let i = &ins.i;
        let mn = ins.mn_name();
        if i.has_lock_prefix()
            && !matches!(
                mn,
                "xadd"
                    | "cmpxchg"
                    | "inc"
                    | "dec"
                    | "add"
                    | "sub"
                    | "or"
                    | "and"
                    | "xor"
                    | "xchg"
                    | "bts"
                    | "btr"
                    | "btc"
                    | "neg"
                    | "not"
            )
        {
            lift_err!("lock prefix on {mn}");
        }
        if is_trap_mnemonic(mn) {
            self.w("RC_SYNC_OUT;");
            self.w(&format!(
                "rc::trap(c, {}, \"{mn}\");",
                hexu(ins.ip() as u64)
            ));
            return Ok(());
        }
        match mn {
            "mov" => self.op_mov(ins),
            "movzx" => self.op_movzx(ins),
            "movsx" => self.op_movsx(ins),
            "lea" => self.op_lea(ins),
            "xchg" => self.op_xchg(ins),
            "bswap" => {
                let n = reg32(i.op_register(0)).expect("bswap of a 32-bit register");
                self.w(&format!("{n} = __builtin_bswap32({n});"));
                Ok(())
            }
            "cbw" => {
                self.w("eax = (eax & 0xFFFF0000u) | (uint16_t)(int16_t)(int8_t)eax;");
                Ok(())
            }
            "cwde" => {
                self.w("eax = (uint32_t)(int32_t)(int16_t)eax;");
                Ok(())
            }
            "cwd" => {
                self.w("edx = (edx & 0xFFFF0000u) | (((int16_t)eax < 0) ? 0xFFFFu : 0u);");
                Ok(())
            }
            "cdq" => {
                self.w("edx = (uint32_t)((int32_t)eax >> 31);");
                Ok(())
            }
            "xlatb" | "xlat" => {
                self.w("eax = (eax & 0xFFFFFF00u) | rd8(m, (uint32_t)(ebx + (uint8_t)eax));");
                Ok(())
            }
            "nop" | "wait" | "fwait" | "pause" => Ok(()),
            "push" => self.op_push(ins),
            "pop" => self.op_pop(ins),
            "pushad" => {
                self.w(
                    "{ const uint32_t s = esp; esp -= 32u; wr32(m, esp + 28u, eax); wr32(m, esp + 24u, ecx); wr32(m, esp + 20u, edx); wr32(m, esp + 16u, ebx); wr32(m, esp + 12u, s); wr32(m, esp + 8u, ebp); wr32(m, esp + 4u, esi); wr32(m, esp, edi); }",
                );
                Ok(())
            }
            "popad" => {
                self.w(
                    "edi = rd32(m, esp); esi = rd32(m, esp + 4u); ebp = rd32(m, esp + 8u); ebx = rd32(m, esp + 16u); edx = rd32(m, esp + 20u); ecx = rd32(m, esp + 24u); eax = rd32(m, esp + 28u); esp += 32u;",
                );
                Ok(())
            }
            "pushfd" => {
                self.materialize();
                self.push_expr("rc::make_eflags(c, cf, pf, zf, sf, of)", 32);
                Ok(())
            }
            "pushf" => {
                self.materialize();
                self.push_expr("(uint16_t)rc::make_eflags(c, cf, pf, zf, sf, of)", 16);
                Ok(())
            }
            "popfd" => {
                self.w("rc::split_eflags(c, rd32(m, esp), cf, pf, zf, sf, of); esp += 4u;");
                self.fl.reset();
                Ok(())
            }
            "popf" => {
                self.w("rc::split_eflags(c, (rc::make_eflags(c, cf, pf, zf, sf, of) & 0xFFFF0000u) | rd16(m, esp), cf, pf, zf, sf, of); esp += 2u;");
                self.fl.reset();
                Ok(())
            }
            "leave" => {
                self.w("esp = ebp; ebp = rd32(m, esp); esp += 4u;");
                Ok(())
            }
            "enter" => {
                if i.immediate(1) & 31 != 0 {
                    lift_err!("enter with nesting level");
                }
                self.w(&format!(
                    "esp -= 4u; wr32(m, esp, ebp); ebp = esp; esp -= {}u;",
                    i.immediate(0) & 0xFFFF
                ));
                Ok(())
            }
            "call" => self.op_call(ins),
            "add" => self.op_add(ins),
            "sub" => self.op_sub(ins),
            "cmp" => self.op_cmp(ins),
            "and" => self.logic(ins, "&", true),
            "or" => self.logic(ins, "|", true),
            "xor" => self.op_xor(ins),
            "test" => self.logic(ins, "&", false),
            "adc" => self.op_adc(ins),
            "sbb" => self.op_sbb(ins),
            "inc" => self.op_inc(ins),
            "dec" => self.op_dec(ins),
            "neg" => self.op_neg(ins),
            "not" => self.op_not(ins),
            "mul" => self.op_mul(ins),
            "imul" => self.op_imul(ins),
            "div" => self.divide(ins, false),
            "idiv" => self.divide(ins, true),
            "shl" | "sal" => self.shift(ins, "shl"),
            "shr" => self.shift(ins, "shr"),
            "sar" => self.shift(ins, "sar"),
            "rol" | "ror" | "rcl" | "rcr" => self.rotate(ins, mn),
            "shld" | "shrd" => self.double_shift(ins, mn),
            "bt" | "bts" | "btr" | "btc" => self.bit_op(ins, mn),
            "bsf" => self.bit_scan(ins, true),
            "bsr" => self.bit_scan(ins, false),
            "xadd" => self.op_xadd(ins),
            "cmpxchg" => self.op_cmpxchg(ins),
            "clc" | "stc" => {
                self.set_provider(Provider::Other);
                self.set_flag(CF, (if mn == "stc" { "true" } else { "false" }).to_string());
                Ok(())
            }
            "cmc" => {
                let v = self.t("v");
                let cf = self.flag(0);
                self.w(&format!("const bool {v} = !{cf};"));
                self.set_provider(Provider::Other);
                self.set_flag(CF, v);
                Ok(())
            }
            "cld" => {
                self.w("c.df = 0;");
                Ok(())
            }
            "std" => {
                self.w("c.df = 1;");
                Ok(())
            }
            "lahf" => {
                let f: Vec<String> = (0..5).map(|k| self.flag(k)).collect();
                let (cf, pf, zf, sf) = (&f[0], &f[1], &f[2], &f[3]);
                self.w(&format!(
                    "eax = (eax & 0xFFFF00FFu) | ((uint32_t)(({sf} ? 0x80u : 0u) | ({zf} ? 0x40u : 0u) | ({pf} ? 0x04u : 0u) | 0x02u | ({cf} ? 0x01u : 0u)) << 8);"
                ));
                Ok(())
            }
            "sahf" => {
                let v = self.t("ah");
                self.w(&format!("const uint32_t {v} = (eax >> 8) & 0xFFu;"));
                self.set_provider(Provider::Other);
                self.set_flag(SF, format!("(({v} & 0x80u) != 0)"));
                self.set_flag(ZF, format!("(({v} & 0x40u) != 0)"));
                self.set_flag(PF, format!("(({v} & 0x04u) != 0)"));
                self.set_flag(CF, format!("(({v} & 0x01u) != 0)"));
                Ok(())
            }
            "cpuid" => {
                self.w("rc::cpuid(eax, ebx, ecx, edx);");
                Ok(())
            }
            "rdtsc" => {
                self.w("rc::rdtsc(eax, edx);");
                Ok(())
            }
            "xorps" | "xorpd" => self.sse_bitwise(ins, "^", false),
            "orps" | "orpd" => self.sse_bitwise(ins, "|", false),
            "andps" | "andpd" => self.sse_bitwise(ins, "&", false),
            "andnps" | "andnpd" => self.sse_bitwise(ins, "&", true),
            "movdqu" => self.op_movdqu(ins),
            _ if mn.starts_with('f') => self.x87(ins),
            _ if mn.starts_with("set") => self.op_setcc(ins),
            _ if mn.starts_with("cmov") => self.op_cmovcc(ins),
            _ if i.is_string_instruction() => self.string_op(ins),
            _ => lift_err!("unsupported instruction {mn}"),
        }
    }

    // -- data movement

    fn op_mov(&mut self, ins: &Insn) -> Lifted {
        let i = &ins.i;
        let bits = self.op_bits(i, 0)?;
        if i.op_kind(0) == OK::Register && segreg(i.op_register(0)).is_some() {
            self.w("/* mov to segment register ignored */");
            return Ok(());
        }
        let ea = self.load_ea(i)?;
        let value = self.rd(i, 1, bits, ea.as_deref())?;
        let line = self.wr(i, 0, bits, ea.as_deref(), &value)?;
        self.w(&line);
        Ok(())
    }

    fn op_movzx(&mut self, ins: &Insn) -> Lifted {
        let i = &ins.i;
        let ea = self.load_ea(i)?;
        let sb = self.op_bits(i, 1)?;
        let value = format!("(uint32_t){}", self.rd(i, 1, sb, ea.as_deref())?);
        let line = self.wr(i, 0, self.op_bits(i, 0)?, ea.as_deref(), &value)?;
        self.w(&line);
        Ok(())
    }

    fn op_movsx(&mut self, ins: &Insn) -> Lifted {
        let i = &ins.i;
        let ea = self.load_ea(i)?;
        let sb = self.op_bits(i, 1)?;
        let value = format!(
            "(uint32_t)(int32_t)({}){}",
            s_type(sb),
            self.rd(i, 1, sb, ea.as_deref())?
        );
        let line = self.wr(i, 0, self.op_bits(i, 0)?, ea.as_deref(), &value)?;
        self.w(&line);
        Ok(())
    }

    fn op_lea(&mut self, ins: &Insn) -> Lifted {
        let i = &ins.i;
        let e = self.ea_expr(i, false)?;
        let line = self.reg_write(i.op_register(0), &e)?;
        self.w(&line);
        Ok(())
    }

    fn op_xchg(&mut self, ins: &Insn) -> Lifted {
        let i = &ins.i;
        let bits = self.op_bits(i, 0)?;
        let u = u_type(bits);
        if i.op_kind(0) == OK::Register && i.op_kind(1) == OK::Register {
            if i.op_register(0) == i.op_register(1) {
                return Ok(());
            }
            let (a, b) = (self.t("x"), self.t("x"));
            let (ra, rb) = (self.rd(i, 0, bits, None)?, self.rd(i, 1, bits, None)?);
            self.w(&format!("const {u} {a} = {ra};"));
            self.w(&format!("const {u} {b} = {rb};"));
            let (la, lb) = (
                self.wr(i, 0, bits, None, &b)?,
                self.wr(i, 1, bits, None, &a)?,
            );
            self.w(&la);
            self.w(&lb);
            return Ok(());
        }
        let ea = self.load_ea(i)?;
        let rk = if i.op_kind(0) == OK::Memory { 1 } else { 0 };
        let old = self.t("x");
        let value = self.rd(i, rk, bits, None)?;
        self.w(&format!(
            "const {u} {old} = rc::atomic_xchg{bits}(m, {}, {value});",
            ea.as_deref().unwrap_or("None")
        ));
        let line = self.wr(i, rk, bits, None, &old)?;
        self.w(&line);
        Ok(())
    }

    // -- stack

    fn push_expr(&mut self, val: &str, bits: u32) {
        let v = self.t("p");
        self.w(&format!("const {} {v} = {val};", u_type(bits)));
        self.w(&format!("esp -= {}u;", bits / 8));
        self.w(&format!("wr{bits}(m, esp, {v});"));
    }

    fn op_push(&mut self, ins: &Insn) -> Lifted {
        let i = &ins.i;
        let kind = i.op_kind(0);
        if kind == OK::Register {
            if let Some(v) = segreg(i.op_register(0)) {
                self.push_expr(&hexu(v), 32);
                return Ok(());
            }
        }
        if matches!(kind, OK::Immediate8to32 | OK::Immediate32) {
            self.push_expr(&hexu(i.immediate(0)), 32);
            return Ok(());
        }
        if matches!(kind, OK::Immediate16 | OK::Immediate8to16) {
            self.push_expr(&format!("(uint16_t){}", hexu(i.immediate(0) & 0xFFFF)), 16);
            return Ok(());
        }
        let bits = self.op_bits(i, 0)?;
        let ea = self.load_ea(i)?;
        let value = self.rd(i, 0, bits, ea.as_deref())?;
        self.push_expr(&value, bits);
        // The parts in apend are the frame's own, which rc::audit::pushed
        // passes over (audit_insn).
        let parts = register_mask(i.op_register(0)) & !self.pending;
        if self.module.audit
            && kind == OK::Register
            && matches!(i.op_register(0), R::EAX | R::ECX | R::EDX)
            && parts != 0
        {
            self.w(&format!("rc::audit::push_in(asus, apend, esp, {parts:#x});"));
        }
        Ok(())
    }

    fn op_pop(&mut self, ins: &Insn) -> Lifted {
        let i = &ins.i;
        if i.op_kind(0) == OK::Register && segreg(i.op_register(0)).is_some() {
            self.w("esp += 4u; /* pop segment register ignored */");
            return Ok(());
        }
        if self.module.audit
            && i.op_kind(0) == OK::Register
            && matches!(i.op_register(0), R::EAX | R::ECX | R::EDX)
        {
            // After audit_insn has put the pop's write in apend.
            self.w(&format!(
                "rc::audit::pop_in(ats, apend, asus, esp, {:#x}, {});",
                register_mask(i.op_register(0)),
                hexu(ins.ip() as u64)
            ));
            // pop_in takes from apend what the slot leaves to another writer.
            self.pending &= !register_mask(i.op_register(0));
        }
        let bits = self.op_bits(i, 0)?;
        let v = self.t("p");
        self.w(&format!("const {} {v} = rd{bits}(m, esp);", u_type(bits)));
        self.w(&format!("esp += {}u;", bits / 8));
        // The destination address is computed after esp is incremented.
        let ea = self.load_ea(i)?;
        let line = self.wr(i, 0, bits, ea.as_deref(), &v)?;
        self.w(&line);
        Ok(())
    }

    // -- calls

    fn op_call(&mut self, ins: &Insn) -> Lifted {
        let i = &ins.i;
        let ret = hexu(ins.next() as u64);
        if i.op_kind(0) == OK::NearBranch32 {
            let t = i.near_branch_target() as u32;
            if !self.prog.functions.contains_key(&t) {
                self.warn(format!("{:08x}: call to unknown target {t:08x}", ins.ip()));
                self.w("RC_SYNC_OUT;");
                self.w(&format!(
                    "rc::trap(c, {}, \"call to unknown target {t:08x}\");",
                    hexu(ins.ip() as u64)
                ));
                return Ok(());
            }
            self.publish_entry_flags(t, true);
            let line = format!(
                "esp -= 4u; wr32(m, esp, {ret}); RC_SYNC_OUT; {}{}(c); RC_SYNC_IN;{}",
                self.audit_calling(),
                self.module.callee(t),
                self.audit_returned(ins, self.module.hand_written.contains(&t), "esp")
            );
            self.w(&line);
            if self.prog.flag_call_sites.contains(&ins.ip()) {
                // The callee returns a result in the flags (hand-written CRT code).
                self.w("rc::split_eflags(c, c.rflags, cf, pf, zf, sf, of);");
                self.fl.reset();
                return Ok(());
            }
        } else if let Some(imp) = self.import_slot(i) {
            let line = format!(
                "esp -= 4u; wr32(m, esp, {ret}); RC_SYNC_OUT; {}{} RC_SYNC_IN;{}",
                self.audit_calling(),
                self.audit_import(&self.import_call(imp)),
                self.audit_returned(ins, true, "esp")
            );
            self.w(&line);
        } else {
            let ea = self.load_ea(i)?;
            let tv = self.t("ct");
            let value = self.rd(i, 0, 32, ea.as_deref())?;
            self.w(&format!("const uint32_t {tv} = {value};"));
            // A host function that the call reaches tells the audit itself
            // (rc::call_indirect).
            let line = format!(
                "esp -= 4u; wr32(m, esp, {ret}); RC_SYNC_OUT; {}rc::call_indirect(c, {tv}); RC_SYNC_IN;{}",
                self.audit_calling(),
                self.audit_returned(ins, false, "esp")
            );
            self.w(&line);
        }
        self.clobber_flags();
        Ok(())
    }

    // -- ALU

    /// Operands of a two-operand instruction. For a locked read-modify-write
    /// (rmw names the atomic operation) the destination value is the one the
    /// atomic update fetched, so the flags describe that update.
    fn binop_setup(
        &mut self,
        ins: &Insn,
        rmw: Option<&str>,
    ) -> Lifted<(u32, Option<String>, String, String, String)> {
        let i = &ins.i;
        let bits = self.op_bits(i, 0)?;
        let u = u_type(bits);
        let ea = self.load_ea(i)?;
        let (a, b, r) = (self.t("a"), self.t("b"), self.t("r"));
        match rmw.filter(|_| atomic_ok(ins)) {
            Some(rmw) => {
                let value = self.rd(i, 1, bits, ea.as_deref())?;
                self.w(&format!("const {u} {b} = {value};"));
                self.w(&format!(
                    "const {u} {a} = rc::atomic_fetch_{rmw}{bits}(m, {}, {b});",
                    ea.as_deref().unwrap()
                ));
            }
            None => {
                let value = self.rd(i, 0, bits, ea.as_deref())?;
                self.w(&format!("const {u} {a} = {value};"));
                let value = self.rd(i, 1, bits, ea.as_deref())?;
                self.w(&format!("const {u} {b} = {value};"));
            }
        }
        Ok((bits, ea, a, b, r))
    }

    fn store_result(&mut self, ins: &Insn, bits: u32, ea: Option<&str>, r: &str) -> Lifted {
        // A locked update has already been stored.
        if !atomic_ok(ins) {
            let line = self.wr(&ins.i, 0, bits, ea, r)?;
            self.w(&line);
        }
        Ok(())
    }

    fn op_add(&mut self, ins: &Insn) -> Lifted {
        let (bits, ea, a, b, r) = self.binop_setup(ins, Some("add"))?;
        let u = u_type(bits);
        self.w(&format!("const {u} {r} = ({u})({a} + {b});"));
        self.store_result(ins, bits, ea.as_deref(), &r)?;
        self.set_provider(Provider::Other);
        self.set_flag(CF, format!("({r} < {a})"));
        self.set_flag(OF, format!("rc::ofa({a}, {b}, {r})"));
        self.set_szp(&r);
        Ok(())
    }

    fn compare_flags(&mut self, a: String, b: String, r: &str, bits: u32) {
        self.set_flag(CF, format!("({a} < {b})"));
        self.set_flag(OF, format!("rc::ofs({a}, {b}, {r})"));
        self.set_szp(r);
        self.set_provider(Provider::Cmp(a, b, bits));
    }

    fn op_sub(&mut self, ins: &Insn) -> Lifted {
        let (bits, ea, a, b, r) = self.binop_setup(ins, Some("sub"))?;
        let u = u_type(bits);
        self.w(&format!("const {u} {r} = ({u})({a} - {b});"));
        self.store_result(ins, bits, ea.as_deref(), &r)?;
        self.compare_flags(a, b, &r, bits);
        Ok(())
    }

    fn op_cmp(&mut self, ins: &Insn) -> Lifted {
        let (bits, _, a, b, r) = self.binop_setup(ins, None)?;
        let u = u_type(bits);
        self.w(&format!("const {u} {r} = ({u})({a} - {b});"));
        self.compare_flags(a, b, &r, bits);
        Ok(())
    }

    fn logic_flags(&mut self, r: &str, bits: u32) {
        self.set_provider(Provider::Logic(r.to_string(), bits));
        self.set_flag(CF, "false".to_string());
        self.set_flag(OF, "false".to_string());
        self.set_szp(r);
    }

    fn logic(&mut self, ins: &Insn, op: &str, store: bool) -> Lifted {
        let rmw = store.then_some(match op {
            "&" => "and",
            "|" => "or",
            _ => "xor",
        });
        let (bits, ea, a, b, r) = self.binop_setup(ins, rmw)?;
        let u = u_type(bits);
        self.w(&format!("const {u} {r} = ({u})({a} {op} {b});"));
        if store {
            self.store_result(ins, bits, ea.as_deref(), &r)?;
        }
        self.logic_flags(&r, bits);
        Ok(())
    }

    fn op_xor(&mut self, ins: &Insn) -> Lifted {
        let i = &ins.i;
        if i.op_kind(0) == OK::Register
            && i.op_kind(1) == OK::Register
            && i.op_register(0) == i.op_register(1)
        {
            let bits = self.op_bits(i, 0)?;
            let line = self.wr(i, 0, bits, None, "0")?;
            self.w(&line);
            let r = format!("({})0", u_type(bits));
            self.set_provider(Provider::Logic(r, bits));
            self.set_flag(CF, "false".to_string());
            self.set_flag(OF, "false".to_string());
            self.set_flag(ZF, "true".to_string());
            self.set_flag(SF, "false".to_string());
            self.set_flag(PF, "true".to_string());
            return Ok(());
        }
        self.logic(ins, "^", true)
    }

    fn op_adc(&mut self, ins: &Insn) -> Lifted {
        let cin = self.flag(0);
        let (bits, ea, a, b, r) = self.binop_setup(ins, None)?;
        let u = u_type(bits);
        let ci = self.t("ci");
        self.w(&format!("const bool {ci} = {cin};"));
        self.w(&format!("const {u} {r} = ({u})({a} + {b} + {ci});"));
        let line = self.wr(&ins.i, 0, bits, ea.as_deref(), &r)?;
        self.w(&line);
        self.set_provider(Provider::Other);
        self.set_flag(CF, format!("rc::cf_adc({a}, {b}, {ci})"));
        self.set_flag(OF, format!("rc::ofa({a}, {b}, {r})"));
        self.set_szp(&r);
        Ok(())
    }

    fn op_sbb(&mut self, ins: &Insn) -> Lifted {
        let cin = self.flag(0);
        let (bits, ea, a, b, r) = self.binop_setup(ins, None)?;
        let u = u_type(bits);
        let ci = self.t("ci");
        self.w(&format!("const bool {ci} = {cin};"));
        self.w(&format!("const {u} {r} = ({u})({a} - {b} - {ci});"));
        let line = self.wr(&ins.i, 0, bits, ea.as_deref(), &r)?;
        self.w(&line);
        self.set_provider(Provider::Other);
        self.set_flag(CF, format!("rc::cf_sbb({a}, {b}, {ci})"));
        self.set_flag(OF, format!("rc::ofs({a}, {b}, {r})"));
        self.set_szp(&r);
        Ok(())
    }

    fn unop_setup(
        &mut self,
        ins: &Insn,
        rmw: Option<&str>,
    ) -> Lifted<(u32, Option<String>, String, String)> {
        let i = &ins.i;
        let bits = self.op_bits(i, 0)?;
        let u = u_type(bits);
        let ea = self.load_ea(i)?;
        let (a, r) = (self.t("a"), self.t("r"));
        match rmw.filter(|_| atomic_ok(ins)) {
            Some(rmw) => self.w(&format!(
                "const {u} {a} = rc::atomic_fetch_{rmw}{bits}(m, {}, 1);",
                ea.as_deref().unwrap()
            )),
            None => {
                let value = self.rd(i, 0, bits, ea.as_deref())?;
                self.w(&format!("const {u} {a} = {value};"));
            }
        }
        Ok((bits, ea, a, r))
    }

    fn op_inc(&mut self, ins: &Insn) -> Lifted {
        let (bits, ea, a, r) = self.unop_setup(ins, Some("add"))?;
        let u = u_type(bits);
        self.w(&format!("const {u} {r} = ({u})({a} + 1);"));
        self.store_result(ins, bits, ea.as_deref(), &r)?;
        self.set_provider(Provider::Other);
        self.set_flag(OF, format!("({r} == {})", hexu(sign_bit(bits))));
        self.set_szp(&r);
        Ok(())
    }

    fn op_dec(&mut self, ins: &Insn) -> Lifted {
        let (bits, ea, a, r) = self.unop_setup(ins, Some("sub"))?;
        let u = u_type(bits);
        self.w(&format!("const {u} {r} = ({u})({a} - 1);"));
        self.store_result(ins, bits, ea.as_deref(), &r)?;
        self.set_provider(Provider::Other);
        self.set_flag(OF, format!("({a} == {})", hexu(sign_bit(bits))));
        self.set_szp(&r);
        Ok(())
    }

    fn op_neg(&mut self, ins: &Insn) -> Lifted {
        let (bits, ea, a, r) = self.unop_setup(ins, None)?;
        if ins.i.has_lock_prefix() {
            lift_err!("lock neg");
        }
        let u = u_type(bits);
        self.w(&format!("const {u} {r} = ({u})(0 - {a});"));
        let line = self.wr(&ins.i, 0, bits, ea.as_deref(), &r)?;
        self.w(&line);
        self.set_provider(Provider::Other);
        self.set_flag(CF, format!("({a} != 0)"));
        self.set_flag(OF, format!("({a} == {})", hexu(sign_bit(bits))));
        self.set_szp(&r);
        Ok(())
    }

    fn op_not(&mut self, ins: &Insn) -> Lifted {
        let (bits, ea, a, _) = self.unop_setup(ins, None)?;
        if ins.i.has_lock_prefix() {
            lift_err!("lock not");
        }
        let line = self.wr(&ins.i, 0, bits, ea.as_deref(), &format!("~{a}"))?;
        self.w(&line);
        Ok(())
    }

    // -- multiply / divide

    fn mul_flags(&mut self, ov: String, lo: String) {
        self.set_provider(Provider::Other);
        self.set_flag(CF, ov.clone());
        self.set_flag(OF, ov);
        self.set_szp(&lo);
    }

    fn op_mul(&mut self, ins: &Insn) -> Lifted {
        let i = &ins.i;
        let bits = self.op_bits(i, 0)?;
        let ea = self.load_ea(i)?;
        let src = self.rd(i, 0, bits, ea.as_deref())?;
        let p = self.t("q");
        let (hi, lo) = match bits {
            8 => {
                self.w(&format!(
                    "const uint16_t {p} = (uint16_t)((uint8_t)eax * {src});"
                ));
                self.w(&format!("eax = (eax & 0xFFFF0000u) | {p};"));
                (format!("({p} >> 8)"), format!("(uint8_t){p}"))
            }
            16 => {
                self.w(&format!(
                    "const uint32_t {p} = (uint32_t)(uint16_t)eax * {src};"
                ));
                self.w(&format!("eax = (eax & 0xFFFF0000u) | (uint16_t){p}; edx = (edx & 0xFFFF0000u) | ({p} >> 16);"));
                (format!("({p} >> 16)"), format!("(uint16_t){p}"))
            }
            _ => {
                self.w(&format!("const uint64_t {p} = (uint64_t)eax * {src};"));
                self.w(&format!(
                    "eax = (uint32_t){p}; edx = (uint32_t)({p} >> 32);"
                ));
                (format!("(uint32_t)({p} >> 32)"), format!("(uint32_t){p}"))
            }
        };
        self.mul_flags(format!("({hi} != 0)"), lo);
        Ok(())
    }

    fn op_imul(&mut self, ins: &Insn) -> Lifted {
        let i = &ins.i;
        let n = i.op_count();
        if n == 1 {
            let bits = self.op_bits(i, 0)?;
            let ea = self.load_ea(i)?;
            let src = self.rd(i, 0, bits, ea.as_deref())?;
            let p = self.t("q");
            let (ov, lo) = match bits {
                8 => {
                    self.w(&format!(
                        "const int16_t {p} = (int16_t)((int8_t)eax * (int8_t){src});"
                    ));
                    self.w(&format!("eax = (eax & 0xFFFF0000u) | (uint16_t){p};"));
                    (format!("({p} != (int8_t){p})"), format!("(uint8_t){p}"))
                }
                16 => {
                    self.w(&format!(
                        "const int32_t {p} = (int32_t)(int16_t)eax * (int16_t){src};"
                    ));
                    self.w(&format!("eax = (eax & 0xFFFF0000u) | (uint16_t){p}; edx = (edx & 0xFFFF0000u) | (uint16_t)((uint32_t){p} >> 16);"));
                    (format!("({p} != (int16_t){p})"), format!("(uint16_t){p}"))
                }
                _ => {
                    self.w(&format!(
                        "const int64_t {p} = (int64_t)(int32_t)eax * (int32_t){src};"
                    ));
                    self.w(&format!(
                        "eax = (uint32_t){p}; edx = (uint32_t)((uint64_t){p} >> 32);"
                    ));
                    (format!("({p} != (int32_t){p})"), format!("(uint32_t){p}"))
                }
            };
            self.mul_flags(ov, lo);
            return Ok(());
        }
        let bits = self.op_bits(i, 0)?;
        let ea = self.load_ea(i)?;
        let (x, y) = if n == 2 {
            (
                self.rd(i, 0, bits, ea.as_deref())?,
                self.rd(i, 1, bits, ea.as_deref())?,
            )
        } else {
            (
                self.rd(i, 1, bits, ea.as_deref())?,
                self.rd(i, 2, bits, ea.as_deref())?,
            )
        };
        let p = self.t("q");
        let (s, u) = (s_type(bits), u_type(bits));
        self.w(&format!(
            "const int64_t {p} = (int64_t)({s}){x} * (int64_t)({s}){y};"
        ));
        let line = self.wr(i, 0, bits, ea.as_deref(), &format!("({u}){p}"))?;
        self.w(&line);
        self.mul_flags(format!("({p} != ({s}){p})"), format!("({u}){p}"));
        Ok(())
    }

    fn divide(&mut self, ins: &Insn, signed: bool) -> Lifted {
        let i = &ins.i;
        let bits = self.op_bits(i, 0)?;
        let ea = self.load_ea(i)?;
        let d = self.t("d");
        let name = format!("rc::{}{bits}", if signed { "idiv" } else { "div" });
        let value = self.rd(i, 0, bits, ea.as_deref())?;
        self.w(&format!("const {} {d} = {value};", u_type(bits)));
        self.w(&format!(
            "if (!{name}(eax, edx, {d})) {{ RC_SYNC_OUT; rc::trap(c, {}, \"divide error\"); }}",
            hexu(ins.ip() as u64)
        ));
        // Flags are undefined after div; leave them as "unknown".
        self.set_unknown();
        Ok(())
    }

    // -- shifts and rotates

    /// The count of a shift: a constant, or the expression of cl.
    fn shift_count(i: &Instruction, k: u32) -> (Option<u64>, &'static str) {
        if i.op_kind(k) == OK::Register {
            return (None, "((uint8_t)ecx & 31u)");
        }
        (Some(i.immediate(k) & 31), "")
    }

    fn shift(&mut self, ins: &Insn, op: &str) -> Lifted {
        let i = &ins.i;
        let bits = self.op_bits(i, 0)?;
        let u = u_type(bits);
        let (n, nexpr) = Self::shift_count(i, 1);
        if n == Some(0) {
            return Ok(()); // count 0: no effect on operand or flags
        }
        let ea = self.load_ea(i)?;
        let a = self.t("a");
        let value = self.rd(i, 0, bits, ea.as_deref())?;
        self.w(&format!("const {u} {a} = {value};"));
        if let Some(n) = n {
            let r = self.t("r");
            let count = n.to_string();
            let (cf, of) = shift_flags(op, bits, &a, &r, &count);
            self.w(&format!(
                "const {u} {r} = {};",
                shift_expr(op, bits, &a, &count)
            ));
            let line = self.wr(i, 0, bits, ea.as_deref(), &r)?;
            self.w(&line);
            self.set_provider(Provider::Other);
            self.set_flag(CF, cf);
            self.set_flag(OF, of);
            self.set_szp(&r);
            return Ok(());
        }
        // Variable count: flags only change when the count is non-zero.
        self.materialize();
        let (cnt, r) = (self.t("n"), self.t("r"));
        self.w(&format!("const uint32_t {cnt} = {nexpr};"));
        self.w(&format!("if ({cnt}) {{"));
        let (cf, of) = shift_flags(op, bits, &a, &r, &cnt);
        self.w(&format!(
            "    const {u} {r} = {};",
            shift_expr(op, bits, &a, &cnt)
        ));
        let line = self.wr(i, 0, bits, ea.as_deref(), &r)?;
        self.w(&format!("    {line}"));
        self.w(&format!(
            "    cf = {cf}; of = {of}; zf = ({r} == 0); sf = rc::sgn({r}); pf = rc::par({r});"
        ));
        self.w("}");
        self.fl.reset();
        Ok(())
    }

    fn rotate(&mut self, ins: &Insn, op: &str) -> Lifted {
        let i = &ins.i;
        let bits = self.op_bits(i, 0)?;
        let (n, nexpr) = Self::shift_count(i, 1);
        if n == Some(0) {
            return Ok(());
        }
        self.materialize();
        let ea = self.load_ea(i)?;
        let a = self.t("a");
        let value = self.rd(i, 0, bits, ea.as_deref())?;
        self.w(&format!("{} {a} = {value};", u_type(bits)));
        let cnt = n.map_or(nexpr.to_string(), |n| n.to_string());
        let store = self.wr(i, 0, bits, ea.as_deref(), &a)?;
        self.w(&format!(
            "if (rc::{op}<{bits}>({a}, {cnt}, cf, of)) {{ {store} }}"
        ));
        self.fl.reset();
        Ok(())
    }

    fn double_shift(&mut self, ins: &Insn, op: &str) -> Lifted {
        let i = &ins.i;
        let bits = self.op_bits(i, 0)?;
        if bits != 32 {
            lift_err!("{op} {bits}-bit");
        }
        let (n, nexpr) = Self::shift_count(i, 2);
        if n == Some(0) {
            return Ok(());
        }
        self.materialize();
        let ea = self.load_ea(i)?;
        let a = self.t("a");
        let value = self.rd(i, 0, 32, ea.as_deref())?;
        self.w(&format!("uint32_t {a} = {value};"));
        let cnt = n.map_or(nexpr.to_string(), |n| n.to_string());
        let (other, store) = (
            self.rd(i, 1, 32, None)?,
            self.wr(i, 0, 32, ea.as_deref(), &a)?,
        );
        self.w(&format!(
            "if (rc::{op}({a}, {other}, {cnt}, cf, of, zf, sf, pf)) {{ {store} }}"
        ));
        self.fl.reset();
        Ok(())
    }

    // -- bit operations

    fn bit_op(&mut self, ins: &Insn, op: &str) -> Lifted {
        let i = &ins.i;
        let bits = self.op_bits(i, 0)?;
        let u = u_type(bits);
        let ea = self.load_ea(i)?;
        if i.has_lock_prefix() {
            lift_err!("lock {op}");
        }
        let bit;
        let val;
        // Where the store goes: a computed address, or the operand.
        let addr: Option<String>;
        if i.op_kind(1) == OK::Register && i.op_kind(0) == OK::Memory {
            // Bit offset may address memory outside the operand.
            let off = self.t("bo");
            let value = self.rd(i, 1, bits, None)?;
            self.w(&format!("const int32_t {off} = ({}){value};", s_type(bits)));
            let at = self.t("ba");
            self.w(&format!(
                "const uint32_t {at} = (uint32_t)({} + (uint32_t)(({off} >> {}) * {}));",
                ea.as_deref().unwrap(),
                if bits == 32 { 5 } else { 4 },
                bits / 8
            ));
            bit = format!("((uint32_t){off} & {}u)", bits - 1);
            val = format!("rd{bits}(m, {at})");
            addr = Some(at);
        } else {
            bit = if i.op_kind(1) == OK::Register {
                format!("((uint32_t){} & {}u)", self.rd(i, 1, bits, None)?, bits - 1)
            } else {
                format!("{}u", i.immediate(1) & (bits as u64 - 1))
            };
            val = self.rd(i, 0, bits, ea.as_deref())?;
            addr = None;
        }
        let (v, b) = (self.t("v"), self.t("bit"));
        self.w(&format!("const {u} {v} = {val};"));
        self.w(&format!("const uint32_t {b} = {bit};"));
        let expr = match op {
            "bts" => Some(format!("{v} | (1u << {b})")),
            "btr" => Some(format!("{v} & ~(1u << {b})")),
            "btc" => Some(format!("{v} ^ (1u << {b})")),
            _ => None,
        };
        if let Some(e) = expr {
            let line = match &addr {
                Some(at) => format!("wr{bits}(m, {at}, ({u})({e}));"),
                None => self.wr(i, 0, bits, ea.as_deref(), &e)?,
            };
            self.w(&line);
        }
        self.set_provider(Provider::Other);
        self.set_flag(CF, format!("((({v} >> {b}) & 1u) != 0)"));
        Ok(())
    }

    fn bit_scan(&mut self, ins: &Insn, ctz: bool) -> Lifted {
        let i = &ins.i;
        let bits = self.op_bits(i, 0)?;
        let ea = self.load_ea(i)?;
        let s = self.t("s");
        let value = self.rd(i, 1, bits, ea.as_deref())?;
        self.w(&format!("const uint32_t {s} = {value};"));
        let e = if ctz {
            format!("__builtin_ctz({s})")
        } else {
            format!("(31 - __builtin_clz({s}))")
        };
        let store = self.wr(i, 0, bits, ea.as_deref(), &e)?;
        self.w(&format!("if ({s}) {{ {store} }}"));
        self.set_provider(Provider::Other);
        self.set_flag(ZF, format!("({s} == 0)"));
        Ok(())
    }

    // -- conditional data

    fn op_setcc(&mut self, ins: &Insn) -> Lifted {
        let i = &ins.i;
        let e = self.cond(cc_name(i.condition_code()));
        let ea = self.load_ea(i)?;
        let line = self.wr(i, 0, 8, ea.as_deref(), &format!("({e}) ? 1 : 0"))?;
        self.w(&line);
        Ok(())
    }

    fn op_cmovcc(&mut self, ins: &Insn) -> Lifted {
        let i = &ins.i;
        let e = self.cond(cc_name(i.condition_code()));
        let bits = self.op_bits(i, 0)?;
        let ea = self.load_ea(i)?;
        let v = self.t("v");
        let value = self.rd(i, 1, bits, ea.as_deref())?;
        self.w(&format!("const {} {v} = {value};", u_type(bits)));
        let store = self.wr(i, 0, bits, ea.as_deref(), &v)?;
        self.w(&format!("if ({e}) {{ {store} }}"));
        Ok(())
    }

    // -- atomics

    fn op_xadd(&mut self, ins: &Insn) -> Lifted {
        let i = &ins.i;
        let bits = self.op_bits(i, 0)?;
        let u = u_type(bits);
        let ea = self.load_ea(i)?;
        let (a, b, r) = (self.t("a"), self.t("b"), self.t("r"));
        let value = self.rd(i, 1, bits, None)?;
        self.w(&format!("const {u} {b} = {value};"));
        if i.op_kind(0) == OK::Memory {
            self.w(&format!(
                "const {u} {a} = rc::atomic_fetch_add{bits}(m, {}, {b});",
                ea.as_deref().unwrap()
            ));
        } else {
            let value = self.rd(i, 0, bits, None)?;
            self.w(&format!("const {u} {a} = {value};"));
        }
        self.w(&format!("const {u} {r} = ({u})({a} + {b});"));
        // Source first: with the same register as both operands the sum wins.
        let line = self.wr(i, 1, bits, None, &a)?;
        self.w(&line);
        if i.op_kind(0) != OK::Memory {
            let line = self.wr(i, 0, bits, None, &r)?;
            self.w(&line);
        }
        self.set_provider(Provider::Other);
        self.set_flag(CF, format!("({r} < {a})"));
        self.set_flag(OF, format!("rc::ofa({a}, {b}, {r})"));
        self.set_szp(&r);
        Ok(())
    }

    fn op_cmpxchg(&mut self, ins: &Insn) -> Lifted {
        let i = &ins.i;
        let bits = self.op_bits(i, 0)?;
        let u = u_type(bits);
        let ea = self.load_ea(i)?;
        let acc = match bits {
            8 => "(uint8_t)eax",
            16 => "(uint16_t)eax",
            _ => "eax",
        };
        let (a, b, r, old) = (self.t("a"), self.t("b"), self.t("r"), self.t("o"));
        self.w(&format!("const {u} {a} = {acc};"));
        let value = self.rd(i, 1, bits, None)?;
        self.w(&format!("const {u} {b} = {value};"));
        if i.op_kind(0) == OK::Memory {
            self.w(&format!(
                "const {u} {old} = rc::atomic_cmpxchg{bits}(m, {}, {a}, {b});",
                ea.as_deref().unwrap()
            ));
        } else {
            let value = self.rd(i, 0, bits, None)?;
            self.w(&format!("const {u} {old} = {value};"));
            let store = self.wr(i, 0, bits, None, &b)?;
            self.w(&format!("if ({old} == {a}) {{ {store} }}"));
        }
        let accumulator = match bits {
            8 => R::AL,
            16 => R::AX,
            _ => R::EAX,
        };
        let store = self.reg_write(accumulator, &old)?;
        self.w(&format!("if ({old} != {a}) {{ {store} }}"));
        self.w(&format!("const {u} {r} = ({u})({a} - {old});"));
        self.compare_flags(a, old, &r, bits);
        Ok(())
    }

    // -- SSE: the bitwise operations the CPU-info library probes for SSE2 support with, and movdqu

    fn sse_bitwise(&mut self, ins: &Insn, op: &str, invert_dst: bool) -> Lifted {
        let i = &ins.i;
        let mn = ins.mn_name();
        if i.op_kind(0) != OK::Register {
            lift_err!("{mn} to memory");
        }
        let Some(d) = xmm_index(i.op_register(0)) else {
            lift_err!("{mn} register")
        };
        let src: [String; 2] = if i.op_kind(1) == OK::Register {
            let s = (i.op_register(1) as i64) - (R::XMM0 as i64);
            [format!("c.xmm[{s}][0]"), format!("c.xmm[{s}][1]")]
        } else {
            let ea = self.load_ea(i)?;
            let ea = ea.as_deref().unwrap_or("None");
            [format!("rd64(m, {ea})"), format!("rd64(m, {ea} + 8u)")]
        };
        for (k, s) in src.iter().enumerate() {
            let dst = format!("c.xmm[{d}][{k}]");
            let lhs = if invert_dst {
                format!("~{dst}")
            } else {
                dst.clone()
            };
            self.w(&format!("{dst} = {lhs} {op} {s};"));
        }
        Ok(())
    }

    fn op_movdqu(&mut self, ins: &Insn) -> Lifted {
        // The exe copies palettes 16 bytes at a time once the CPU-info
        // library's probe finds SSE2.
        let i = &ins.i;
        let mn = ins.mn_name();
        let operand = |k: u32| {
            (i.op_kind(k) == OK::Register).then(|| (i.op_register(k) as i64) - (R::XMM0 as i64))
        };
        let (d, s) = (operand(0), operand(1));
        if [d, s].iter().flatten().any(|r| !(0..8).contains(r)) {
            lift_err!("{mn} register");
        }
        match (d, s) {
            (Some(d), Some(s)) => self.w(&format!(
                "c.xmm[{d}][0] = c.xmm[{s}][0]; c.xmm[{d}][1] = c.xmm[{s}][1];"
            )),
            (Some(d), None) => {
                let ea = self.load_ea(i)?;
                let ea = ea.as_deref().unwrap_or("None");
                self.w(&format!(
                    "c.xmm[{d}][0] = rd64(m, {ea}); c.xmm[{d}][1] = rd64(m, {ea} + 8u);"
                ));
            }
            (None, s) => {
                let ea = self.load_ea(i)?;
                let ea = ea.as_deref().unwrap_or("None");
                let s = s.map_or("None".to_string(), |s| s.to_string());
                self.w(&format!(
                    "wr64(m, {ea}, c.xmm[{s}][0]); wr64(m, {ea} + 8u, c.xmm[{s}][1]);"
                ));
            }
        }
        Ok(())
    }

    // -- string instructions

    fn string_op(&mut self, ins: &Insn) -> Lifted {
        let i = &ins.i;
        let mn = ins.mn_name();
        let base = &mn[..4];
        let size = match &mn[4..5] {
            "b" => 8,
            "w" => 16,
            "d" => 32,
            other => panic!("a string instruction of size {other}"),
        };
        let rep = if i.has_rep_prefix() {
            "rep"
        } else if i.has_repne_prefix() {
            "repne"
        } else {
            ""
        };
        if base == "scas" || base == "cmps" {
            let rep = if rep == "rep" { "repe" } else { rep };
            self.materialize();
            let prefix = if rep.is_empty() {
                String::new()
            } else {
                format!("{rep}_")
            };
            self.w(&format!(
                "rc::{prefix}{base}{size}(c, m, eax, ecx, esi, edi, cf, pf, zf, sf, of);"
            ));
            self.fl.reset();
            return Ok(());
        }
        if (base == "movs" || base == "lods")
            && !matches!(i.memory_segment(), R::DS | R::ES | R::None)
        {
            lift_err!("segment override on string op");
        }
        self.w(&format!(
            "rc::{}{base}{size}(c, m, eax, ecx, esi, edi);",
            if rep.is_empty() { "" } else { "rep_" }
        ));
        Ok(())
    }

    // -- x87

    fn x87(&mut self, ins: &Insn) -> Lifted {
        let i = &ins.i;
        let mn = ins.mn_name();
        let ea = if self.has_mem(i) {
            self.load_ea(i)?
        } else {
            None
        };
        let mbits = if ea.is_some() { self.mem_bits(i) } else { 0 };
        let st = |k: u32| st_index(i.op_register(k));
        let at = ea.as_deref().unwrap_or("None");
        let memf = || -> Lifted<String> {
            match mbits {
                32 => Ok(format!("rc::ldf32(m, {at})")),
                64 => Ok(format!("rdf64(m, {at})")),
                80 => Ok(format!("rc::rdf80(m, {at})")),
                _ => lift_err!("float memory size {mbits}"),
            }
        };
        let memi = || format!("(double)(int{mbits}_t)rd{mbits}(m, {at})");
        // The arithmetic's operator, and whether it is the reversed form.
        let arith = |name: &str| -> Option<(char, bool)> {
            Some(match name {
                "fadd" => ('+', false),
                "fsub" => ('-', false),
                "fmul" => ('*', false),
                "fdiv" => ('/', false),
                "fsubr" => ('-', true),
                "fdivr" => ('/', true),
                _ => return None,
            })
        };
        let stripped = mn.strip_suffix('p').filter(|b| arith(b).is_some());
        let base = stripped.unwrap_or(mn);
        if matches!(
            mn,
            "fiadd" | "fisub" | "fimul" | "fidiv" | "fisubr" | "fidivr"
        ) {
            let (sym, rev) = arith(&format!("f{}", &mn[2..])).unwrap();
            self.w(&format!("rc::farith(c, 0, {}, '{sym}', {rev});", memi()));
            return Ok(());
        }
        if let Some((sym, rev)) = arith(base) {
            let pop = mn.ends_with('p');
            if ea.is_some() {
                self.w(&format!("rc::farith(c, 0, {}, '{sym}', {rev});", memf()?));
                return Ok(());
            }
            let (d, s) = match i.op_count() {
                2 => (st(0), st(1)),
                1 => (0, st(0)),
                _ => (1, 0),
            };
            self.w(&format!("rc::farith(c, {d}, FST({s}), '{sym}', {rev});"));
            if pop {
                self.w("rc::fpop(c);");
            }
            return Ok(());
        }
        match mn {
            "fld" => {
                if ea.is_some() {
                    let src = if mbits == 64 {
                        format!("rc::ldf64(m, {at})")
                    } else {
                        memf()?
                    };
                    self.w(&format!("rc::fpush(c, {src});"));
                } else {
                    self.w(&format!(
                        "{{ const double v = FST({}); rc::fpush(c, v); }}",
                        st(0)
                    ));
                }
            }
            "fild" => self.w(&format!("rc::fpush(c, {});", memi())),
            "fst" | "fstp" => {
                if ea.is_some() {
                    match mbits {
                        32 => self.w(&format!("wrf32(m, {at}, (float)FST(0));")),
                        64 => self.w(&format!("wrf64(m, {at}, FST(0));")),
                        80 => self.w(&format!("rc::wrf80(m, {at}, FST(0));")),
                        _ => lift_err!("fst size"),
                    }
                } else {
                    self.w(&format!("FST({}) = FST(0);", st(0)));
                }
                if mn == "fstp" {
                    self.w("rc::fpop(c);");
                }
            }
            "fist" | "fistp" | "fisttp" => {
                let name = if mn == "fisttp" {
                    "rc::fist_trunc"
                } else {
                    "rc::fist"
                };
                self.w(&format!(
                    "wr{mbits}(m, {at}, (uint{mbits}_t){name}<int{mbits}_t>(c, FST(0)));"
                ));
                if mn != "fist" {
                    self.w("rc::fpop(c);");
                }
            }
            "fcom" | "fcomp" | "fucom" | "fucomp" => {
                let src = if ea.is_some() {
                    memf()?
                } else {
                    match i.op_count() {
                        2 => format!("FST({})", st(1)),
                        1 => format!("FST({})", st(0)),
                        _ => "FST(1)".to_string(),
                    }
                };
                self.w(&format!("rc::fcom(c, FST(0), {src});"));
                if mn.ends_with('p') {
                    self.w("rc::fpop(c);");
                }
            }
            "fcompp" | "fucompp" => {
                self.w("rc::fcom(c, FST(0), FST(1)); rc::fpop(c); rc::fpop(c);")
            }
            "ficom" | "ficomp" => {
                self.w(&format!("rc::fcom(c, FST(0), {});", memi()));
                if mn == "ficomp" {
                    self.w("rc::fpop(c);");
                }
            }
            "fcomi" | "fcomip" | "fucomi" | "fucomip" => {
                let s = if i.op_count() == 2 { st(1) } else { 1 };
                self.w(&format!("rc::fcomi(FST(0), FST({s}), cf, pf, zf);"));
                self.set_provider(Provider::Other);
                self.fl.f[0] = ("cf".to_string(), None);
                self.fl.f[1] = ("pf".to_string(), None);
                self.fl.f[2] = ("zf".to_string(), None);
                self.set_flag(SF, "false".to_string());
                self.set_flag(OF, "false".to_string());
                if mn.ends_with('p') {
                    self.w("rc::fpop(c);");
                }
            }
            _ if mn.starts_with("fcmov") => {
                let cc = match mn {
                    "fcmovb" => "b",
                    "fcmove" => "e",
                    "fcmovbe" => "be",
                    "fcmovu" => "p",
                    "fcmovnb" => "ae",
                    "fcmovne" => "ne",
                    "fcmovnbe" => "a",
                    "fcmovnu" => "np",
                    other => panic!("no condition of {other}"),
                };
                let e = self.cond(cc);
                self.w(&format!("if ({e}) FST(0) = FST({});", st(1)));
            }
            "ftst" => self.w("rc::fcom(c, FST(0), 0.0);"),
            "fxam" => self.w("rc::fxam(c);"),
            "fnstsw" | "fstsw" => {
                if ea.is_some() {
                    self.w(&format!("wr16(m, {at}, rc::fsw(c));"));
                } else {
                    self.w("eax = (eax & 0xFFFF0000u) | rc::fsw(c);");
                }
            }
            "fnstcw" | "fstcw" => self.w(&format!("wr16(m, {at}, c.fpu.cw);")),
            "fldcw" => self.w(&format!("rc::fldcw(c, rd16(m, {at}));")),
            "fxch" => {
                let s = match i.op_count() {
                    2 => st(1),
                    1 => st(0),
                    _ => 1,
                };
                self.w(&format!(
                    "{{ const double v = FST(0); FST(0) = FST({s}); FST({s}) = v; }}"
                ));
            }
            "fchs" => self.w("FST(0) = -FST(0);"),
            "fabs" => self.w("FST(0) = rc::fabs_x87(FST(0));"),
            "fsqrt" => self.w("FST(0) = rc::fprec(c, std::sqrt(FST(0)));"),
            "fsin" => self.w("rc::fsin(c);"),
            "fcos" => self.w("rc::fcos(c);"),
            "frndint" => self.w("FST(0) = rc::fround(c, FST(0));"),
            "f2xm1" => self.w("rc::f2xm1(c);"),
            "fld1" => self.w("rc::fpush(c, 1.0);"),
            "fldz" => self.w("rc::fpush(c, 0.0);"),
            "fldpi" => self.w("rc::fpush(c, 3.141592653589793238);"),
            "fldl2e" => self.w("rc::fpush(c, 1.4426950408889634074);"),
            "fldl2t" => self.w("rc::fpush(c, 3.3219280948873623479);"),
            "fldlg2" => self.w("rc::fpush(c, 0.30102999566398119521);"),
            "fldln2" => self.w("rc::fpush(c, 0.69314718055994530942);"),
            "fyl2x" => self.w("rc::fyl2x(c);"),
            "fyl2xp1" => self.w("rc::fyl2xp1(c);"),
            "fpatan" => self.w("rc::fpatan(c);"),
            "fptan" => self.w("rc::fptan(c);"),
            "fsincos" => self.w("rc::fsincos(c);"),
            "fscale" => self.w("rc::fscale(c);"),
            "fprem" => self.w("rc::fprem(c, false);"),
            "fprem1" => self.w("rc::fprem(c, true);"),
            "fxtract" => self.w("rc::fxtract(c);"),
            "fninit" | "finit" => self.w("rc::fninit(c);"),
            "fnclex" | "fclex" => self.w("c.fpu.sw &= 0x7F00;"),
            "fnop" => {}
            "fincstp" => self.w("c.fpu.top = (c.fpu.top + 1) & 7;"),
            "fdecstp" => self.w("c.fpu.top = (c.fpu.top - 1) & 7;"),
            "ffree" => {}
            "ffreep" => self.w("rc::fpop(c);"),
            "fnsave" | "fsave" => self.w(&format!("rc::fnsave(c, m, {at});")),
            "frstor" => self.w(&format!("rc::frstor(c, m, {at});")),
            "fnstenv" | "fstenv" => self.w(&format!("rc::fnstenv(c, m, {at});")),
            "fldenv" => self.w(&format!("rc::fldenv(c, m, {at});")),
            "fbld" | "fbstp" => lift_err!("{mn}"),
            _ => lift_err!("unsupported x87 instruction {mn}"),
        }
        Ok(())
    }
}

fn atomic_ok(ins: &Insn) -> bool {
    ins.i.has_lock_prefix() && ins.i.op_kind(0) == OK::Memory
}

fn xmm_index(r: R) -> Option<i64> {
    let d = (r as i64) - (R::XMM0 as i64);
    (0..8).contains(&d).then_some(d)
}

fn shift_expr(op: &str, bits: u32, a: &str, n: &str) -> String {
    let u = u_type(bits);
    match op {
        "shl" => format!("({u})((uint32_t){a} << {n})"),
        "shr" => format!("({u})((uint32_t){a} >> {n})"),
        _ => format!("({u})((int32_t)({}){a} >> {n})", s_type(bits)),
    }
}

fn shift_flags(op: &str, bits: u32, a: &str, r: &str, n: &str) -> (String, String) {
    // Shifts by >= operand width (possible for 8/16-bit operands).
    match op {
        "shl" => (
            format!("rc::shl_cf<{bits}>({a}, {n})"),
            format!("(rc::sgn({r}) != rc::shl_cf<{bits}>({a}, {n}))"),
        ),
        "shr" => (
            format!("rc::shr_cf<{bits}>({a}, {n})"),
            format!("rc::sgn({a})"),
        ),
        _ => (format!("rc::sar_cf<{bits}>({a}, {n})"), "false".to_string()),
    }
}

fn fused_cond(cc: &str, info: &Provider) -> Option<String> {
    match info {
        Provider::Cmp(a, b, bits) => {
            let s = s_type(*bits);
            Some(match cc {
                "e" => format!("({a} == {b})"),
                "ne" => format!("({a} != {b})"),
                "b" => format!("({a} < {b})"),
                "ae" => format!("({a} >= {b})"),
                "be" => format!("({a} <= {b})"),
                "a" => format!("({a} > {b})"),
                "l" => format!("(({s}){a} < ({s}){b})"),
                "ge" => format!("(({s}){a} >= ({s}){b})"),
                "le" => format!("(({s}){a} <= ({s}){b})"),
                "g" => format!("(({s}){a} > ({s}){b})"),
                _ => return None,
            })
        }
        Provider::Logic(r, bits) => {
            let s = s_type(*bits);
            Some(match cc {
                "e" | "be" => format!("({r} == 0)"),
                "ne" | "a" => format!("({r} != 0)"),
                "s" | "l" => format!("(({s}){r} < 0)"),
                "ns" | "ge" => format!("(({s}){r} >= 0)"),
                "le" => format!("(({s}){r} <= 0)"),
                "g" => format!("(({s}){r} > 0)"),
                "b" | "o" => "false".to_string(),
                "ae" | "no" => "true".to_string(),
                _ => return None,
            })
        }
        _ => None,
    }
}
