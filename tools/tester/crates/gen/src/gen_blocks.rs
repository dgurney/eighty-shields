//! gen_blocks.py: real basic blocks sampled from the game, run as
//! straight-line sequences. Calls, traps and instructions the tester cannot
//! set up end a segment; the longest remaining run of a block is used.

use crate::gen_forms::{decode, excluded, jcc_name, relocate_absolute, x87_mem_kind};
use crate::harness::*;
use crate::isa::*;
use crate::program::{Block, Kind as BlockKind, Program};
use crate::pyrandom::Random;
use crate::templates as t;
use crate::util::OrdMap;
use crate::values::{c_membytes, c_memval, c_reg_bits, x87_state, Kind, Le, X87Opts};
use iced_x86::{FlowControl as F, Instruction, InstructionInfoFactory, OpAccess, OpKind as OK, Register as R, RflagsBits};

fn is_write(a: OpAccess) -> bool {
    matches!(a, OpAccess::Write | OpAccess::ReadWrite | OpAccess::CondWrite | OpAccess::ReadCondWrite)
}

fn is_read(a: OpAccess) -> bool {
    matches!(a, OpAccess::Read | OpAccess::ReadWrite | OpAccess::CondRead | OpAccess::ReadCondWrite)
}

fn is_immediate(k: OK) -> bool {
    matches!(k, OK::Immediate8 | OK::Immediate16 | OK::Immediate32 | OK::Immediate8to16 | OK::Immediate8to32)
}

fn usable(i: &Instruction) -> bool {
    let mn = mnemonic(i);
    if excluded(mn) || i.flow_control() != F::Next {
        return false;
    }
    if i.segment_prefix() == R::GS || matches!(mn, "fnsave" | "frstor" | "fldenv" | "fnstenv" | "fxsave") {
        return false;
    }
    if mn == "popfd" || mn == "popf" {
        return false; // pops whatever a register held: TF would single-step
    }
    // Unicorn (QEMU) computes these in double precision, unlike the x87; the
    // forms and x87 suites check them against the host CPU.
    !matches!(mn, "fprem" | "fprem1" | "fyl2x" | "fyl2xp1")
}

/// A set of the eight registers, as Python's sets of their numbers are: its
/// iteration is ascending, as CPython's is for such small ints.
type Regs = u8;

fn written_regs(info: &mut InstructionInfoFactory, i: &Instruction) -> Regs {
    let mut out = 0;
    for r in info.info(i).used_registers() {
        if is_write(r.access())
            && let Some(fr) = full_reg(r.register())
        {
            out |= 1 << fr;
        }
    }
    out
}

/// The positions of the longest run of usable instructions; a rep string
/// instruction whose count register was loaded inside the run ends it.
fn segment(info: &mut InstructionInfoFactory, insns: &[Instruction]) -> Vec<usize> {
    let (mut best, mut cur): (Vec<usize>, Vec<usize>) = (Vec::new(), Vec::new());
    let mut ecx_written = false;
    for (k, i) in insns.iter().enumerate() {
        if !usable(i) || (i.has_rep_prefix() || i.has_repne_prefix()) && ecx_written {
            if cur.len() > best.len() {
                best = std::mem::take(&mut cur);
            } else {
                cur.clear();
            }
            ecx_written = false;
            continue;
        }
        cur.push(k);
        for r in info.info(i).used_registers() {
            if full_reg(r.register()) == Some(ECX) && is_write(r.access()) {
                ecx_written = true;
            }
        }
    }
    if cur.len() > best.len() { cur } else { best }
}

fn add_af_mask(masks: &mut Masks, a: i64) {
    let sh = (a & 3) * 8;
    let m = *masks.get(&(a & !3)).unwrap_or(&M32);
    masks.insert(a & !3, m & !(0x10 << sh) & M32);
}

/// Follows AF (not modelled) from `pushf; pop reg` through copies, masks with
/// immediates and pushes, so that only that bit is excluded.
#[derive(Default)]
struct AfTaint {
    regs: Regs,
    slots: Vec<i64>,
    flags_from_af: bool,
}

impl AfTaint {
    fn mask_slot(&mut self, masks: &mut Masks, a: i64) {
        self.slots.push(a);
        add_af_mask(masks, a);
    }

    /// Before the instruction; esp relative to ESP0. False: the block cannot
    /// be tested.
    fn step(&mut self, factory: &mut InstructionInfoFactory, masks: &mut Masks, i: &Instruction, mn: &str, esp: Option<i64>) -> bool {
        let first_reg = (0..i.op_count()).find(|k| i.op_kind(*k) == OK::Register).map(|k| i.op_register(k));
        for k in 0..i.op_count() {
            if i.op_kind(k) == OK::Register {
                let r = i.op_register(k);
                if matches!(r, R::AH | R::CH | R::DH | R::BH) && full_reg(r).is_some_and(|f| self.regs & 1 << f != 0) {
                    return false;
                }
            }
        }
        let mut reads: Regs = 0;
        for r in factory.info(i).used_registers() {
            if is_read(r.access())
                && let Some(fr) = full_reg(r.register())
            {
                reads |= 1 << fr;
            }
        }
        reads &= self.regs;
        self.flags_from_af = false;
        if mn == "pushf" || mn == "pushfd" {
            if let Some(e) = esp {
                self.slots.push(ESP0 + e - if mn == "pushfd" { 4 } else { 2 });
            }
            return true;
        }
        let dst = if i.op_count() > 0 && i.op_kind(0) == OK::Register { first_reg.and_then(full_reg) } else { None };
        if mn == "pop"
            && let Some(d) = dst
        {
            self.regs &= !(1 << d);
            if let Some(e) = esp
                && self.slots.contains(&(ESP0 + e))
            {
                self.regs |= 1 << d;
            }
            return true;
        }
        if reads == 0 {
            self.regs &= !written_regs(factory, i);
            return true;
        }
        if mn == "push"
            && dst.is_some()
            && let Some(e) = esp
        {
            self.mask_slot(masks, ESP0 + e - op_bits(i, 0) / 8);
            return true;
        }
        if mn == "mov"
            && i.op_count() == 2
            && i.op_kind(1) == OK::Register
            && let Some(d) = dst
        {
            self.regs |= 1 << d;
            return true;
        }
        if matches!(mn, "and" | "or" | "xor" | "test")
            && let Some(d) = dst
            && reads == 1 << d
            && is_immediate(i.op_kind(1))
        {
            self.flags_from_af = true;
            if mn == "and" && i.immediate(1) & 0x10 == 0 {
                self.regs &= !(1 << d);
            }
            return true;
        }
        false
    }
}

/// Static esp (relative to ESP0) through pushes and pops; masks AF in pushed
/// EFLAGS.
fn track_esp(factory: &mut InstructionInfoFactory, i: &Instruction, mn: &str, esp: Option<i64>, masks: &mut Masks) -> Option<i64> {
    let esp = esp?;
    if mn == "pushfd" || mn == "pushf" {
        let size = if mn == "pushfd" { 4 } else { 2 };
        add_af_mask(masks, ESP0 + esp - size);
        return Some(esp - size);
    }
    if mn == "push" || mn == "pop" {
        let size = if (i.op_kind(0) == OK::Register && op_bits(i, 0) == 16)
            || (i.op_kind(0) == OK::Memory && op_bits(i, 0) == 16)
            || matches!(i.op_kind(0), OK::Immediate16 | OK::Immediate8to16)
        {
            2
        } else {
            4
        };
        return Some(if mn == "push" { esp - size } else { esp + size });
    }
    if mn == "popfd" || mn == "popf" {
        return Some(esp + if mn == "popfd" { 4 } else { 2 });
    }
    if mn == "pushad" {
        return Some(esp - 32);
    }
    if mn == "popad" {
        return Some(esp + 32);
    }
    if written_regs(factory, i) & 1 << ESP != 0 {
        if (mn == "add" || mn == "sub")
            && i.op_kind(0) == OK::Register
            && full_reg(i.op_register(0)) == Some(ESP)
            && matches!(i.op_kind(1), OK::Immediate8to32 | OK::Immediate32)
        {
            let v = i.immediate(1) as u32 as i32 as i64;
            return Some(if mn == "add" { esp + v } else { esp - v });
        }
        return None;
    }
    Some(esp)
}

fn signed32(d: i64) -> i64 {
    if d >> 31 != 0 { d - (1i64 << 32) } else { d }
}

fn base_constraint(base_disps: Vec<(usize, Vec<(i64, i64)>)>, index_regs: Regs) -> Con {
    con(move |rng, st| {
        for r in 0..8 {
            if index_regs & 1 << r != 0 {
                let last = rng.randint(0, 16);
                st.regs[r] = rng.choice(&[0, 1, 2, last]);
            }
        }
        for (r, uses) in &base_disps {
            let lo = uses.iter().map(|(d, _)| signed32(*d)).min().unwrap();
            let hi = uses.iter().map(|(d, s)| signed32(*d) + s).max().unwrap();
            let span = hi - lo;
            let mut base;
            if span >= DATA_SIZE - 0x100 {
                base = DATA + rng.randrange_to(DATA_SIZE) - lo;
            } else {
                base = DATA + rng.randrange(0x40, DATA_SIZE - span - 0x40) - lo;
                if rng.random() < 0.8 {
                    base &= !3;
                }
            }
            st.regs[*r] = base & M32;
        }
    })
}

const FLAG_BITS: [(FlagSet, u32); 5] =
    [(U_CF, RflagsBits::CF), (U_PF, RflagsBits::PF), (U_ZF, RflagsBits::ZF), (U_SF, RflagsBits::SF), (U_OF, RflagsBits::OF)];

struct BlockTests {
    tests: Vec<Test>,
    factory: InstructionInfoFactory,
}

impl BlockTests {
    fn block(&mut self, ip: u32, raws: &[&[u8]], kind: BlockKind) {
        let insns: Vec<Instruction> = raws.iter().map(|r| decode(r)).collect();
        let last = insns[insns.len() - 1];
        let seg = segment(&mut self.factory, &insns);
        let second_last = insns.len() - 2;
        let ends_before_last = seg.last() == Some(&second_last);
        if seg.len() < 2 && !(kind == BlockKind::Jcc && ends_before_last) {
            return;
        }
        let uses_last_jcc = kind == BlockKind::Jcc && ends_before_last && jcc_name(last.condition_code()).is_some();
        let mut code: Vec<String> = Vec::with_capacity(seg.len());
        let mut cons: Vec<Con> = Vec::new();
        let mut undef: FlagSet = 0;
        let mut written: Regs = 0;
        let mut base_disps: OrdMap<usize, Vec<(i64, i64)>> = OrdMap::default();
        let mut index_regs: Regs = 0;
        let (mut x87_rel, mut x87_need, mut x87_max) = (0i64, 0i64, 0i64);
        let mut has_x87 = false;
        let mut ecx_count = false;
        let mut esp = Some(4 - t::ESP_SHIFT); // esp at the instruction relative to ESP0; None once unknown
        let mut masks = Masks::new();
        let mut af = AfTaint::default();
        let mut has_trig = false;
        for k in &seg {
            let i = &insns[*k];
            let mn = mnemonic(i);
            // insns.index(i): the first that equals it, whose bytes may be
            // this one's or an equal instruction's.
            let first = insns.iter().position(|x| x == i).unwrap();
            let raw = relocate_absolute(raws[first]);
            code.push(format!("{}  # {i}", byte_line(&raw)));
            let ri = decode(&raw);
            let mo = mem_op(&ri);
            if let Some(mo) = &mo
                && mn != "lea"
            {
                if let Some(b) = mo.base
                    && b != ESP
                    && written & 1 << b == 0
                {
                    if !base_disps.contains(&b) {
                        base_disps.insert(b, Vec::new());
                    }
                    base_disps.get_mut(&b).unwrap().push((mo.disp, mo.size));
                    if let Some(x) = mo.index
                        && written & 1 << x == 0
                    {
                        index_regs |= 1 << x;
                    }
                }
                if mn.starts_with('f') && mo.index.is_none() && mo.seg != "fs" && (mo.base.is_none() || mo.base == Some(ESP) && esp.is_some()) {
                    // x87 loads from addresses known at entry get proper
                    // values (and control words).
                    let at = if mo.base == Some(ESP) {
                        MemOp::new(None, None, 1, (ESP0 + esp.unwrap() + mo.disp) & M32, mo.size, "ds")
                    } else {
                        *mo
                    };
                    match x87_mem_kind(mn, at.size) {
                        Some(Kind::F32 | Kind::F64 | Kind::F80 | Kind::I16 | Kind::I32 | Kind::I64s) => {
                            cons.push(c_memval(at, x87_mem_kind(mn, at.size).unwrap()));
                        }
                        Some(Kind::Cw) => cons.push(c_membytes(at, |_| Le::new(0x027F, 2))),
                        _ => {}
                    }
                }
            }
            if ri.is_string_instruction() && (ri.has_rep_prefix() || ri.has_repne_prefix()) && written & 1 << ECX == 0 {
                ecx_count = true;
            }
            if mn.starts_with('f') {
                has_x87 = true;
                has_trig |= matches!(mn, "fsin" | "fcos" | "fptan" | "fsincos");
                let (need, _push) = x87_info(&ri);
                let inc = -(ri.fpu_stack_increment_info().increment() as i64);
                x87_need = x87_need.max(need - x87_rel);
                x87_rel += inc;
                x87_max = x87_max.max(x87_rel);
            }
            let shifty = is_shift(mn) || is_rotate(mn) || mn == "shld" || mn == "shrd";
            if ri.rflags_modified() != 0 {
                let bits = op_bits(&ri, 0);
                let cnt = if shifty { shift_count(&ri) } else { None };
                let u = if shifty && cnt.is_none() {
                    let mut u = 0;
                    for c in 0..32 {
                        u |= undefined_flags(mn, bits, Some(c));
                    }
                    u
                } else {
                    undefined_flags(mn, bits, cnt)
                };
                let mut modified = 0;
                for (flag, bit) in FLAG_BITS {
                    if ri.rflags_modified() & bit != 0 {
                        modified |= flag;
                    }
                }
                undef = (undef & !modified) | u;
            }
            if !af.step(&mut self.factory, &mut masks, &ri, mn, esp) {
                return;
            }
            if ri.rflags_modified() != 0 && af.flags_from_af {
                undef |= U_PF | U_ZF;
            }
            esp = track_esp(&mut self.factory, &ri, mn, esp, &mut masks);
            if esp.is_none() && (mn == "pushfd" || mn == "pushf") {
                return; // EFLAGS (with AF) pushed at an unknown address
            }
            written |= written_regs(&mut self.factory, &ri);
        }
        cons.insert(0, base_constraint(base_disps.items, index_regs));
        if ecx_count {
            cons.push(c_reg_bits(ECX, 0, 40, 0, 32));
        }
        let mut opts = 0;
        let mut x87 = None;
        if has_x87 {
            let (lo, hi) = (x87_need.max(0), 8 - x87_max.max(0));
            if lo > hi {
                return;
            }
            // QEMU's compares leave C1 set.
            x87 = Some(x87_state(lo, hi, X87Opts { c1: false, avoid_2p63: has_trig, ..X87Opts::default() }));
            opts |= OPT_X87 | OPT_NAN_ANY | OPT_NAN_MEM;
        }
        let mut gpr = Masks::new();
        for r in 0..8 {
            if af.regs & 1 << r != 0 {
                gpr.insert(r, !0x10 & M32);
            }
        }
        if seg.iter().any(|k| matches!(mnemonic(&insns[*k]), "fnstsw" | "fstsw") && insns[*k].op_kind(0) == OK::Register) {
            // Exception flags, C1 and B in the stored status word are not modelled.
            let m = *gpr.get(&(EAX as i64)).unwrap_or(&M32);
            gpr.insert(EAX as i64, m & !0x82FF & M32);
        }
        let g = StateGen::with(cons, x87, true);
        let group = format!("block {ip:08x}");
        let parts: Vec<String> = seg.iter().map(|k| insns[*k].to_string()).collect();
        let desc = parts.join(" ; ");
        let (snip, mut smasks) = t::t_setcc(&code, undef, true);
        smasks.extend(masks.iter().map(|(a, b)| (*a, *b)));
        self.tests.push(
            Test::new(snip.share(), "blocks", group.clone(), format!("{desc} | setcc"), g.clone()).masks(smasks).gpr(gpr.clone()).opts(opts).nstates(32),
        );
        if uses_last_jcc {
            let cc = jcc_name(last.condition_code()).unwrap();
            if cc_flags(cc) & undef == 0 {
                self.tests.push(
                    Test::new(t::t_branch(&code, cc, true).share(), "blocks", group, format!("{desc} | j{cc}"), g).masks(masks).gpr(gpr).opts(opts).nstates(32),
                );
            }
        }
    }
}

pub fn generate(programs: &[Program], rng: &mut Random, n: usize) -> Vec<Test> {
    let mut blocks: Vec<(&Program, &Block)> = Vec::new();
    for prog in programs {
        let mut seen = std::collections::HashSet::new();
        for func in &prog.functions {
            for b in &func.blocks {
                if b.insns.len() < 2 || !seen.insert(b.start) {
                    continue;
                }
                blocks.push((prog, b));
            }
        }
    }
    let mut bt = BlockTests { tests: Vec::new(), factory: InstructionInfoFactory::new() };
    for j in rng.sample_indices(blocks.len(), n.min(blocks.len())) {
        let (prog, b) = blocks[j];
        let raws: Vec<&[u8]> = prog.block_insns(b).iter().map(|i| prog.img.read(i.ip32() as i64, i.len() as i64)).collect();
        bt.block(b.start, &raws, b.kind);
    }
    bt.tests
}
