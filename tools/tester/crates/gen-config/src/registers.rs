//! Which scratch registers callers read after each call (registers.py).
//!
//! MSVC treats eax, ecx and edx as clobbered by a call, so a caller that reads
//! one of them after a call, before writing it, reads what the callee left
//! there: a result, or whatever the callee's paths happen to leave.
//!
//! The registers are tracked in parts: the low byte, the high byte and the
//! upper half of each. The analysis is a liveness of those parts, backwards
//! over each function's CFG and across calls:
//!
//! - An instruction reads and writes the parts iced says it does, but for the
//!   idioms whose result does not depend on the register (`xor r, r`, `sub r,
//!   r`, `sbb r, r`, `and r, 0`, `or r, -1`) and the rep string instructions,
//!   which always leave ecx (0, or the count that is left).
//! - A `push` of the register is a read of its own kind: it matters only if
//!   something reads the slot before writing it (MSVC reserves a local with
//!   `push ecx`).
//! - A direct call's effect is its callee's summary: what the callee reads on
//!   entry, and what it may leave as it found it. An import reads nothing and
//!   leaves nothing (Win32 functions are stdcall).
//! - A return passes on what the function's callers read after their calls of
//!   it, and a tail jump what the jumping function's callers read.
//! - An indirect call can reach any function whose address the code takes:
//!   what its callers read counts as unknown for each of them, and what such
//!   a target may read or leave is unknown at the call. These reads are
//!   "maybe" rather than known, and are kept apart.
//!
//! Each part has four flags: read as a value (known, or maybe) and read by a
//! push (known, or maybe), in four planes of 9 bits, the known ones within
//! their "maybe" ones. Every transfer is a clamp, x -> (x & hi) | lo, bit by
//! bit; clamps compose and join into clamps, so a function's summary, a
//! block's effect and the dependence of a call site on what its caller's
//! callers read are each a pair (lo, hi). Everything is a least fixed point of
//! monotone clamps, so the order of the work lists doesn't reach the results:
//! they differ from Python's for speed. Only the sites' order does, and that
//! is Python's.

use civ3_gen::program::{Function, Kind, Program};
use civ3_gen::util::OrdMap;
use iced_x86::{FlowControl as F, Instruction, InstructionInfoFactory, Mnemonic, OpAccess, OpKind, Register as R};
use std::collections::{BinaryHeap, HashMap};
use std::ops::Range;

pub const REGS: [&str; 3] = ["eax", "ecx", "edx"];
pub const ALL: u64 = 0x1FF;
/// The planes of a level vector: read as a value, known and any; read by a
/// push, known and any.
pub const VALUE_KNOWN: u32 = 0;
pub const VALUE: u32 = 9;
pub const PUSH_KNOWN: u32 = 18;
pub const PUSH: u32 = 27;
pub const FULL: u64 = (1 << 36) - 1;
/// The "any" planes.
pub const MAYBE: u64 = ALL << VALUE | ALL << PUSH;

/// The parts of ecx and edx.
pub const ECX_EDX: u64 = 7 << 3 | 7 << 6;

/// (what it reads whatever comes after, what of what comes after passes
/// through it).
pub type Clamp = (u64, u64);
const IDENTITY: Clamp = (0, FULL);
const DEAD: Clamp = (0, 0);

fn value(parts: u64) -> u64 {
    parts << VALUE_KNOWN | parts << VALUE
}

fn pushed(parts: u64) -> u64 {
    parts << PUSH_KNOWN | parts << PUSH
}

fn planes(parts: u64) -> u64 {
    value(parts) | pushed(parts)
}

/// The clamp f applied to the result of g.
#[inline]
fn after(f: Clamp, g: Clamp) -> Clamp {
    ((g.0 & f.1) | f.0, g.1 & f.1)
}

/// The bits of a register that its parts cover (low byte, high byte and upper
/// half, as one register's three bits).
pub fn part_bits(parts: u64) -> u64 {
    (if parts & 1 != 0 { 0xFF } else { 0 })
        | (if parts & 2 != 0 { 0xFF00 } else { 0 })
        | (if parts & 4 != 0 { 0xFFFF0000 } else { 0 })
}

/// The parts as register names: ecx for all of it, cx, cl, ch, and ecx[16:31]
/// for the upper half alone.
pub fn names(parts: u64) -> Vec<String> {
    let mut out = Vec::new();
    for (k, r) in REGS.iter().enumerate() {
        let p = parts >> (3 * k) & 7;
        if p == 7 {
            out.push((*r).to_owned());
            continue;
        }
        if p & 3 == 3 {
            out.push(r[1..].to_owned());
        } else {
            if p & 1 != 0 {
                out.push(format!("{}l", &r[1..2]));
            }
            if p & 2 != 0 {
                out.push(format!("{}h", &r[1..2]));
            }
        }
        if p & 4 != 0 {
            out.push(format!("{r}[16:31]"));
        }
    }
    out
}

/// One name of `names`' as its parts, None for what is no part.
fn parse_one(n: &str) -> Option<u64> {
    for (k, r) in REGS.iter().enumerate() {
        let c = &r[1..2];
        let p = if n == *r {
            7
        } else if n == &r[1..] {
            3
        } else if n.len() == 2 && n.starts_with(c) && n.ends_with('l') {
            1
        } else if n.len() == 2 && n.starts_with(c) && n.ends_with('h') {
            2
        } else if n.strip_prefix(r) == Some("[16:31]") {
            4
        } else {
            continue;
        };
        return Some(p << (3 * k));
    }
    None
}

/// `parse`, with None where Python raises ValueError.
pub fn try_parse(text: &[String]) -> Option<u64> {
    text.iter().try_fold(0, |out, n| Some(out | parse_one(n)?))
}

/// The parts that `names` gives the names of. The names come from data that
/// `overrides::load` or the audit checked.
pub fn parse(text: &[String]) -> u64 {
    try_parse(text).unwrap_or_else(|| panic!("{text:?} has what is not a part of eax, ecx or edx"))
}

/// (register index, parts); None for one that isn't of eax, ecx or edx.
fn parts_of(r: R) -> Option<(u32, u64)> {
    Some(match r {
        R::EAX => (0, 7),
        R::AX => (0, 3),
        R::AL => (0, 1),
        R::AH => (0, 2),
        R::ECX => (1, 7),
        R::CX => (1, 3),
        R::CL => (1, 1),
        R::CH => (1, 2),
        R::EDX => (2, 7),
        R::DX => (2, 3),
        R::DL => (2, 1),
        R::DH => (2, 2),
        _ => return None,
    })
}

fn mask(r: R) -> u64 {
    parts_of(r).map_or(0, |(k, parts)| parts << (3 * k))
}

fn is_immediate(k: OpKind) -> bool {
    matches!(k, OpKind::Immediate8 | OpKind::Immediate16 | OpKind::Immediate32 | OpKind::Immediate8to16 | OpKind::Immediate8to32)
}

/// A padding instruction that leaves its register as it is: `mov r, r`, `xchg
/// r, r` or `lea r, [r]` (of 32-bit registers).
fn same(i: &Instruction, mn: Mnemonic) -> bool {
    if i.op_count() != 2 || i.op0_kind() != OpKind::Register || i.op0_register().size() != 4 {
        return false;
    }
    let r = i.op0_register();
    match mn {
        Mnemonic::Mov | Mnemonic::Xchg => i.op1_kind() == OpKind::Register && i.op1_register() == r,
        Mnemonic::Lea => i.memory_base() == r && i.memory_index() == R::None && i.memory_displacement64() == 0,
        _ => false,
    }
}

/// The parts of `reg` whose value `and`, `test` or `or` with `imm` does not
/// depend on: those it masks to zeros (and, test) or ones (or).
fn unread(mn: Mnemonic, reg: R, imm: u64) -> u64 {
    let (k, parts) = parts_of(reg).unwrap();
    // The register's bits as bits of the full register.
    let shift = if matches!(reg, R::AH | R::CH | R::DH) { 8 } else { 0 };
    let bits = 8 * reg.size() as u32;
    let v = (imm & ((1u64 << bits) - 1)) << shift;
    let mut out = 0;
    for (part, lo, n) in [(1, 0, 8), (2, 8, 8), (4, 16, 16)] {
        if parts & part == 0 {
            continue;
        }
        let of_part = v >> lo & ((1u64 << n) - 1);
        if (mn != Mnemonic::Or && of_part == 0) || (mn == Mnemonic::Or && of_part == (1u64 << n) - 1) {
            out |= part;
        }
    }
    out << (3 * k)
}

/// (parts read as values, parts pushed, parts written whatever their value
/// was) of an ordinary instruction.
fn instruction_masks(info: &mut InstructionInfoFactory, i: &Instruction) -> (u64, u64, u64) {
    let (mut rd, mut wr) = (0, 0);
    for u in info.info(i).used_registers() {
        let m = mask(u.register());
        if m == 0 {
            continue;
        }
        if matches!(u.access(), OpAccess::Read | OpAccess::CondRead | OpAccess::ReadWrite | OpAccess::ReadCondWrite) {
            rd |= m;
        }
        if matches!(u.access(), OpAccess::Write | OpAccess::ReadWrite) {
            wr |= m;
        }
    }
    let mn = i.mnemonic();
    if same(i, mn) {
        return (0, 0, 0);
    }
    if matches!(mn, Mnemonic::Pushad | Mnemonic::Pusha) || (mn == Mnemonic::Push && i.op0_kind() == OpKind::Register) {
        return (0, rd, wr);
    }
    if i.op_count() == 2 && i.op0_kind() == OpKind::Register {
        let reg0 = mask(i.op0_register());
        if reg0 != 0 {
            // The value does not depend on the register (iced already counts
            // `xor r, r` and `sub r, r` as writes alone), or on the parts of it
            // that an immediate masks off or sets: `and ecx, 0FFFFh` does not
            // read the upper half. The flags come from the result, so they do
            // not depend on them either.
            if mn == Mnemonic::Sbb && i.op1_kind() == OpKind::Register && i.op1_register() == i.op0_register() {
                rd &= !reg0;
            } else if matches!(mn, Mnemonic::And | Mnemonic::Test | Mnemonic::Or) && is_immediate(i.op1_kind()) {
                rd &= !unread(mn, i.op0_register(), i.immediate(1));
            }
        }
    }
    if (i.has_rep_prefix() || i.has_repne_prefix()) && i.is_string_instruction() {
        wr |= mask(R::ECX); // 0, or the count left by repe/repne
    }
    (rd, 0, wr)
}

fn gen_kill(rd: u64, rp: u64, wr: u64) -> Clamp {
    (value(rd) | pushed(rp), FULL & !planes(wr))
}

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum SiteKind {
    Direct,
    Import,
    Indirect,
}

/// A call in a function. `after` is the clamp from what the caller's callers
/// read after it returns to what is read after the call.
pub struct Site {
    pub caller: u32,
    pub ip: u32,
    /// The address after the call: `ins.next`, which Python searches for.
    pub next: u32,
    pub kind: SiteKind,
    /// The callee, or the import's index in `img.imports`; unset for an
    /// indirect call.
    pub target: u32,
    pub after: Clamp,
}

impl Site {
    pub fn reads(&self, ret: u64) -> u64 {
        (ret & self.after.1) | self.after.0
    }
}

/// What the callers of each function read after it returns (`ret`, a level
/// vector), and the call sites, in Python's order.
pub struct Analysis {
    pub ret: HashMap<u32, u64>,
    pub sites: Vec<Site>,
    /// What is read after indirect calls, as maybe.
    pub indirect_reads: u64,
}

// What a call element does beyond its operands' reads.
const NO_CALL: i32 = -1;
const EFFECT_DEAD: i32 = -2;
const EFFECT_UNKNOWN: i32 = -3;

/// A run of ordinary instructions (`effect` NO_CALL), or a call: its operands'
/// clamp, and the index of the function it reaches (or EFFECT_*).
struct Elem {
    clamp: Clamp,
    effect: i32,
    insn: u32,
}

struct BlockInfo {
    elems: Range<u32>,
    ret: bool,
    /// A computed jump with no known targets, not to an import.
    jumps_unknown: bool,
    tails: Range<u32>,
    succs: Range<u32>,
}

struct FuncInfo {
    blocks: Range<u32>,
    entry_block: u32,
}

/// The program flattened, every address resolved to an index, so that the
/// fixed points touch no map.
struct Solver<'a> {
    prog: &'a Program,
    funcs: Vec<FuncInfo>,
    blocks: Vec<BlockInfo>,
    elems: Vec<Elem>,
    tails: Vec<u32>,
    succs: Vec<u32>,
    summary: Vec<Clamp>,
    unknown: Clamp,
    /// Per block: its effect, and its entry levels; both as clamps of the ret.
    effect: Vec<Clamp>,
    entry: Vec<Clamp>,
    indirect: Vec<u32>,
}

fn import_of(prog: &Program, i: &Instruction) -> Option<u32> {
    if i.op0_kind() == OpKind::Memory && i.memory_base() == R::None && i.memory_index() == R::None {
        prog.import_index(i.memory_displacement64() as u32)
    } else {
        None
    }
}

fn unknown_jump(prog: &Program, b: &civ3_gen::program::Block) -> bool {
    b.kind == Kind::Jmpi && b.switch.is_empty() && import_of(prog, prog.last(b)).is_none()
}

/// The functions an indirect call can reach (by index): those the code points
/// at, the exports, the entry, and switch targets outside their functions.
fn indirect_targets(prog: &Program) -> Vec<u32> {
    assert!(!prog.code_pointers.is_empty(), "the programs' dump has no code pointers: rerun `python -m recomp dump-programs`");
    let mut out: Vec<u32> = prog.code_pointers.iter().chain(&prog.exports).copied().collect();
    out.push(prog.img.entry);
    for f in &prog.functions {
        for b in &f.blocks {
            if b.kind == Kind::Jmpi {
                out.extend(b.switch.iter().filter(|t| f.block(**t).is_none()));
            }
        }
    }
    let mut out: Vec<u32> = out.iter().filter_map(|va| prog.by_entry.get(va).copied()).collect();
    out.sort_unstable();
    out.dedup();
    out
}

impl<'a> Solver<'a> {
    fn new(prog: &'a Program) -> Self {
        let mut info = InstructionInfoFactory::new();
        let nblocks: usize = prog.functions.iter().map(|f| f.blocks.len()).sum();
        let mut s = Solver {
            prog,
            funcs: Vec::with_capacity(prog.functions.len()),
            blocks: Vec::with_capacity(nblocks),
            elems: Vec::with_capacity(nblocks * 2),
            tails: Vec::new(),
            succs: Vec::with_capacity(nblocks * 2),
            summary: vec![DEAD; prog.functions.len()],
            unknown: DEAD,
            effect: vec![DEAD; nblocks],
            entry: vec![DEAD; nblocks],
            indirect: indirect_targets(prog),
        };
        for f in &prog.functions {
            s.add_function(f, &mut info);
        }
        s
    }

    fn add_function(&mut self, f: &Function, info: &mut InstructionInfoFactory) {
        let prog = self.prog;
        let first = self.blocks.len() as u32;
        for b in &f.blocks {
            let from = self.elems.len() as u32;
            let mut run: Option<Clamp> = None;
            for at in b.insns.clone() {
                let i = &prog.insns[at as usize];
                let (rd, rp, wr) = instruction_masks(info, i);
                if matches!(i.flow_control(), F::Call | F::IndirectCall) {
                    if let Some(clamp) = run.take() {
                        self.elems.push(Elem { clamp, effect: NO_CALL, insn: 0 });
                    }
                    let effect = if i.op0_kind() == OpKind::NearBranch32 {
                        // A call outside the code traps.
                        prog.by_entry.get(&i.near_branch32()).map_or(EFFECT_DEAD, |k| *k as i32)
                    } else if import_of(prog, i).is_some() {
                        EFFECT_DEAD
                    } else {
                        EFFECT_UNKNOWN
                    };
                    self.elems.push(Elem { clamp: gen_kill(rd, rp, 0), effect, insn: at });
                } else {
                    let g = gen_kill(rd, rp, wr);
                    run = Some(run.map_or(g, |c| after(c, g)));
                }
            }
            if let Some(clamp) = run {
                self.elems.push(Elem { clamp, effect: NO_CALL, insn: 0 });
            }
            let elems = from..self.elems.len() as u32;

            let from = self.tails.len() as u32;
            match b.kind {
                Kind::Tail | Kind::Tailcc => {
                    // Python's propagate() takes every such target for a function.
                    let k = prog.by_entry.get(&b.target).unwrap_or_else(|| panic!("{:08x} tail-jumps to {:08x}, no function", f.entry, b.target));
                    self.tails.push(*k);
                }
                Kind::Jmpi => {
                    let mut ts: Vec<u32> = b.switch.iter().filter(|t| f.block(**t).is_none()).filter_map(|t| prog.by_entry.get(t).copied()).collect();
                    ts.sort_unstable();
                    ts.dedup();
                    self.tails.extend(ts);
                }
                _ => {}
            }
            let tails = from..self.tails.len() as u32;

            let from = self.succs.len() as u32;
            for s in &b.succs {
                if let Ok(k) = f.blocks.binary_search_by_key(s, |b| b.start) {
                    self.succs.push(first + k as u32);
                }
            }
            let succs = from..self.succs.len() as u32;
            self.blocks.push(BlockInfo { elems, ret: b.kind == Kind::Ret, jumps_unknown: unknown_jump(prog, b), tails, succs });
        }
        let entry = f.blocks.binary_search_by_key(&f.entry, |b| b.start).unwrap_or_else(|_| panic!("{:08x} has no entry block", f.entry));
        self.funcs.push(FuncInfo { blocks: first..self.blocks.len() as u32, entry_block: first + entry as u32 });
    }

    /// The levels at the end of a block, as a clamp of the ret.
    #[inline]
    fn terminator(&self, b: usize) -> Clamp {
        let info = &self.blocks[b];
        if info.ret {
            return IDENTITY;
        }
        let (mut lo, mut hi) = (0, 0);
        for t in &self.tails[info.tails.start as usize..info.tails.end as usize] {
            let s = self.summary[*t as usize];
            lo |= s.0;
            hi |= s.1;
        }
        if info.jumps_unknown {
            (lo, hi) = self.unknown;
        }
        for s in &self.succs[info.succs.start as usize..info.succs.end as usize] {
            let c = self.entry[*s as usize];
            lo |= c.0;
            hi |= c.1;
        }
        (lo, hi)
    }

    #[inline]
    fn call_effect(&self, effect: i32) -> Clamp {
        match effect {
            NO_CALL => IDENTITY,
            EFFECT_DEAD => DEAD,
            EFFECT_UNKNOWN => self.unknown,
            k => self.summary[k as usize],
        }
    }

    /// Each block's entry levels as a clamp of the function's ret.
    fn evaluate(&mut self, f: usize) {
        let range = self.funcs[f].blocks.start as usize..self.funcs[f].blocks.end as usize;
        for b in range.clone() {
            let es = &self.elems[self.blocks[b].elems.start as usize..self.blocks[b].elems.end as usize];
            let mut c = IDENTITY;
            for e in es.iter().rev() {
                c = after(e.clamp, after(self.call_effect(e.effect), c));
            }
            self.effect[b] = c;
            self.entry[b] = DEAD;
        }
        loop {
            let mut changed = false;
            for b in range.clone().rev() {
                let v = after(self.effect[b], self.terminator(b));
                if v != self.entry[b] {
                    self.entry[b] = v;
                    changed = true;
                }
            }
            if !changed {
                return;
            }
        }
    }

    /// Each function's entry levels as a clamp of what its callers read after
    /// it returns, to a fixed point over calls and tail jumps.
    fn summaries(&mut self) {
        let n = self.funcs.len();
        let mut users: Vec<Vec<u32>> = vec![Vec::new(); n];
        let mut has_indirect = vec![false; n];
        for f in 0..n {
            let range = self.funcs[f].blocks.clone();
            for b in &self.blocks[range.start as usize..range.end as usize] {
                for t in &self.tails[b.tails.start as usize..b.tails.end as usize] {
                    users[*t as usize].push(f as u32);
                }
                has_indirect[f] |= b.jumps_unknown;
                for e in &self.elems[b.elems.start as usize..b.elems.end as usize] {
                    if e.effect >= 0 {
                        users[e.effect as usize].push(f as u32);
                    } else if e.effect == EFFECT_UNKNOWN {
                        has_indirect[f] = true;
                    }
                }
            }
        }
        for u in &mut users {
            u.sort_unstable();
            u.dedup();
        }
        let mut dirty = vec![true; n];
        let mut heap = BinaryHeap::with_capacity(n);
        let prog = self.prog;
        // Highest address first: callees tend to come after their callers in
        // the image.
        let key = |f: usize| (prog.functions[f].entry, f as u32);
        heap.extend((0..n).map(key));
        loop {
            while let Some((_, f)) = heap.pop() {
                let f = f as usize;
                dirty[f] = false;
                self.evaluate(f);
                let s = self.entry[self.funcs[f].entry_block as usize];
                if s != self.summary[f] {
                    self.summary[f] = s;
                    for u in &users[f] {
                        if !dirty[*u as usize] {
                            dirty[*u as usize] = true;
                            heap.push(key(*u as usize));
                        }
                    }
                }
            }
            let (mut lo, mut hi) = (0, 0);
            for f in &self.indirect {
                lo |= self.summary[*f as usize].0;
                hi |= self.summary[*f as usize].1;
            }
            // Only maybe: the target is not known.
            let unknown = (lo & MAYBE, hi & MAYBE);
            if unknown == self.unknown {
                return;
            }
            self.unknown = unknown;
            for f in 0..n {
                if has_indirect[f] {
                    dirty[f] = true;
                    heap.push(key(f));
                }
            }
        }
    }

    /// Every call site, with the levels after the call as a clamp of its
    /// caller's ret; and per function, where its sites are.
    fn sites(&mut self) -> (Vec<Site>, Vec<Range<u32>>) {
        let prog = self.prog;
        let mut sites = Vec::with_capacity(self.elems.len() / 2);
        let mut by_caller = Vec::with_capacity(self.funcs.len());
        for f in 0..self.funcs.len() {
            self.evaluate(f);
            let from = sites.len() as u32;
            let caller = prog.functions[f].entry;
            for b in self.funcs[f].blocks.start as usize..self.funcs[f].blocks.end as usize {
                let mut c = self.terminator(b);
                let es = &self.elems[self.blocks[b].elems.start as usize..self.blocks[b].elems.end as usize];
                for e in es.iter().rev() {
                    if e.effect == NO_CALL {
                        c = after(e.clamp, c);
                        continue;
                    }
                    let i = &prog.insns[e.insn as usize];
                    let (ip, next) = (i.ip32(), i.next_ip32());
                    let site = if i.op0_kind() == OpKind::NearBranch32 {
                        (e.effect >= 0).then(|| (SiteKind::Direct, i.near_branch32()))
                    } else if let Some(k) = import_of(prog, i) {
                        Some((SiteKind::Import, k))
                    } else {
                        Some((SiteKind::Indirect, 0))
                    };
                    if let Some((kind, target)) = site {
                        sites.push(Site { caller, ip, next, kind, target, after: c });
                    }
                    c = after(e.clamp, after(self.call_effect(e.effect), c));
                }
            }
            by_caller.push(from..sites.len() as u32);
        }
        (sites, by_caller)
    }

    /// What the callers of each function read after it returns: the reads
    /// after its direct call sites, its tail-jump sources' and, for a function
    /// reachable through a pointer, the reads after every indirect call, as
    /// maybe.
    fn propagate(&self, sites: &[Site], by_caller: &[Range<u32>]) -> (Vec<u64>, u64) {
        let n = self.funcs.len();
        let targets: Vec<u32> = sites.iter().map(|s| if s.kind == SiteKind::Direct { self.prog.by_entry[&s.target] } else { 0 }).collect();
        let mut ret = vec![0u64; n];
        let mut ind = 0u64;
        let mut dirty = vec![true; n];
        let mut work: Vec<u32> = (0..n as u32).collect();
        while let Some(h) = work.pop() {
            let h = h as usize;
            dirty[h] = false;
            let r = ret[h];
            let was = ind;
            let mut raise = |t: usize, v: u64, ret: &mut Vec<u64>| {
                if v & !ret[t] != 0 {
                    ret[t] |= v;
                    if !dirty[t] {
                        dirty[t] = true;
                        work.push(t as u32);
                    }
                }
            };
            for k in by_caller[h].start as usize..by_caller[h].end as usize {
                let s = &sites[k];
                let v = s.reads(r);
                match s.kind {
                    SiteKind::Direct => raise(targets[k] as usize, v, &mut ret),
                    SiteKind::Indirect => ind |= v & MAYBE,
                    SiteKind::Import => {}
                }
            }
            for b in &self.blocks[self.funcs[h].blocks.start as usize..self.funcs[h].blocks.end as usize] {
                for t in &self.tails[b.tails.start as usize..b.tails.end as usize] {
                    raise(*t as usize, r, &mut ret);
                }
                if b.jumps_unknown {
                    ind |= r & MAYBE;
                }
            }
            if ind != was {
                for t in &self.indirect {
                    raise(*t as usize, ind, &mut ret);
                }
            }
        }
        (ret, ind)
    }
}

/// `registers.analyze(prog, readers=False)`.
pub fn analyze(prog: &Program) -> Analysis {
    let mut s = Solver::new(prog);
    s.summaries();
    let (sites, by_caller) = s.sites();
    let (ret, indirect_reads) = s.propagate(&sites, &by_caller);
    let ret = prog.functions.iter().zip(ret).map(|(f, v)| (f.entry, v)).collect();
    Analysis { ret, sites, indirect_reads }
}

/// The indirect calls whose callers read the result's low byte, by function
/// (generate's `read_sites`): the offsets of their return addresses from its
/// entry and whether they read al alone (a bool), but in the C runtime
/// `crt`, whose callbacks (atexit's, qsort's) its own tests stand for.
pub fn read_sites(res: &Analysis, crt: (u32, u32)) -> OrdMap<u32, Vec<(i64, bool)>> {
    let mut out: OrdMap<u32, Vec<(i64, bool)>> = OrdMap::default();
    for site in &res.sites {
        if site.kind != SiteKind::Indirect || (crt.0 <= site.caller && site.caller < crt.1) {
            continue;
        }
        let v = site.reads(res.ret[&site.caller]);
        let read = (v >> VALUE_KNOWN | v >> PUSH_KNOWN) & 7;
        if read & 1 != 0 {
            // Negative in a function that shares code below its entry.
            let entry = (site.next as i64 - site.caller as i64, read == 1);
            match out.get_mut(&site.caller) {
                Some(list) => list.push(entry),
                None => out.insert(site.caller, vec![entry]),
            }
        }
    }
    out
}
