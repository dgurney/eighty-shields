//! Which scratch registers callers read after each call (docs/ARCHITECTURE.md,
//! "Callers' reads of scratch registers").
//!
//! MSVC treats eax, ecx and edx as clobbered by a call, so a caller that reads
//! one of them after a call, before writing it, reads what the callee left
//! there: a result (eax, edx:eax), or whatever the callee's code paths happen
//! to leave, which a hand-written function must then leave too. This finds
//! those reads in the original code, for every call site and every function.
//!
//! The registers are tracked in parts, as lift.rs writes them: the low byte,
//! the high byte and the upper half of each of eax, ecx and edx, so that a
//! read of cl after a call does not count as one of ch. The analysis is a
//! liveness of those parts, backwards over each function's CFG and across
//! calls:
//!
//! - An instruction reads and writes the parts iced-x86 says it does, but for
//!   the idioms whose result does not depend on the register (`xor r, r`,
//!   `sub r, r`, `sbb r, r`, `and r, 0`, `or r, -1`) and the rep string
//!   instructions, which always leave ecx (0, or the count that is left).
//! - A `push` of the register is a read of its own kind: it puts the value on
//!   the stack, where it matters only if something reads the slot before
//!   writing it (MSVC reserves a local with `push ecx`, docs/re/stack.md).
//! - A direct call's effect is its callee's summary: what the callee reads on
//!   entry, and what it may leave as it found it (a part it does not write on
//!   some path from its entry to a return), through which a later read
//!   reaches back to the code before the call. An import is taken to read
//!   nothing and to leave nothing (Win32 functions are stdcall).
//! - A return passes on what the function's callers read after their calls of
//!   it, and a tail jump what the jumping function's callers read.
//! - An indirect call (a vtable, a function pointer) can reach any function
//!   whose address the code takes. What its callers read after it counts as
//!   unknown for every one of those functions, and what such a target may
//!   read or leave is unknown at the call: these reads are "maybe" rather
//!   than known, and are kept apart.
//! - Another module's indirect calls reach this one's functions too: the exe
//!   calls all of jgl.dll through its objects' vtables. analyze_across() takes
//!   what that module's code reads after its indirect calls as maybe for
//!   every function here that a pointer reaches (callers_reads()).
//!
//! Each part has four flags: read as a value (known, or maybe) and read by a
//! push (known, or maybe). A level vector holds them in four planes of 9 bits,
//! the known ones within their "maybe" ones, and every transfer is a clamp,
//! x -> (x & hi) | lo, bit by bit. Clamps compose and join into clamps, so a
//! function's summary, a block's effect and the dependence of a call site on
//! what its caller's callers read are each a pair (lo, hi), and the
//! interprocedural fixed points stay cheap. All of them only rise from the
//! bottom, so where they rise in which order changes nothing they reach, and
//! they rise on every thread at once.

use crate::cfg::{Block, Function, Insn, Kind, Program, unique, with_info};
use crate::map;
use crate::pe::Import;
use crate::util::{FxMap, FxSet, OrdMap, RecompileError, Res, basename};
use crate::value::Value;
use iced_x86::{
    ConditionCode, FlowControl as F, Instruction, Mnemonic as M, OpAccess as A, OpKind as OK,
    Register as R,
};
use rayon::prelude::*;
use std::collections::BTreeMap;

pub const REGS: [&str; 3] = ["eax", "ecx", "edx"];
pub const ALL: u32 = 0x1FF;
/// The planes of a level vector: read as a value, known and any; read by a
/// push, known and any.
pub const VALUE_KNOWN: u32 = 0;
pub const VALUE: u32 = 9;
pub const PUSH_KNOWN: u32 = 18;
pub const PUSH: u32 = 27;
pub const FULL: u64 = (1 << 36) - 1;
pub const MAYBE: u64 = (ALL as u64) << VALUE | (ALL as u64) << PUSH; // the "any" planes
pub const ECX_EDX: u32 = 0o770;

/// A pair (lo, hi): what it reads whatever comes after, and what of what comes
/// after passes through it.
pub type Clamp = (u64, u64);
pub const IDENTITY: Clamp = (0, FULL);
pub const DEAD: Clamp = (0, 0);

/// The parts of each register, three bits apiece: bit 0 the low byte, bit 1 the
/// high byte, bit 2 the upper half; with its number.
fn parts_of(r: R) -> Option<(u32, u32)> {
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

/// A register's parts as bits of all three registers' mask; 0 for any other register.
pub fn mask(r: R) -> u32 {
    parts_of(r).map_or(0, |(k, parts)| parts << (3 * k))
}

/// The level vector of `parts` known to be read as a value.
pub fn value(parts: u32) -> u64 {
    (parts as u64) << VALUE_KNOWN | (parts as u64) << VALUE
}

/// The level vector of `parts` known to be pushed.
pub fn pushed(parts: u32) -> u64 {
    (parts as u64) << PUSH_KNOWN | (parts as u64) << PUSH
}

/// The bits of `parts` in every plane of a level vector.
pub fn planes(parts: u32) -> u64 {
    value(parts) | pushed(parts)
}

/// The parts that a level vector reads in any way.
pub fn live(v: u64) -> u32 {
    ((v >> VALUE | v >> PUSH) as u32) & ALL
}

/// The parts that a level vector is known to read, as values or pushes.
pub fn known_parts(v: u64) -> u32 {
    ((v >> VALUE_KNOWN | v >> PUSH_KNOWN) as u32) & ALL
}

/// The clamp f applied to the result of g.
pub fn after(f: Clamp, g: Clamp) -> Clamp {
    ((g.0 & f.1) | f.0, g.1 & f.1)
}

/// The bits of a register that its parts cover (low byte, high byte and upper
/// half, as one register's three bits of `mask`).
pub fn part_bits(parts: u32) -> u32 {
    (if parts & 1 != 0 { 0xFF } else { 0 })
        | (if parts & 2 != 0 { 0xFF00 } else { 0 })
        | (if parts & 4 != 0 { 0xFFFF0000 } else { 0 })
}

/// The parts as register names: ecx for all of it, cx, cl, ch, and
/// ecx[16:31] for the upper half alone.
pub fn names(parts: u32) -> Vec<String> {
    let mut out = Vec::new();
    for (k, r) in REGS.iter().enumerate() {
        let p = parts >> (3 * k) & 7;
        if p == 7 {
            out.push(r.to_string());
            continue;
        }
        if p & 3 == 3 {
            out.push(r[1..].to_string());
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

/// The parts that `names` gives the names of; an error names one it does not.
pub fn parse<S: AsRef<str>>(text: &[S]) -> Result<u32, String> {
    let mut out = 0;
    'names: for n in text {
        let n = n.as_ref();
        for (k, r) in REGS.iter().enumerate() {
            let p = if n == *r {
                7
            } else if n == &r[1..] {
                3
            } else if n == format!("{}l", &r[1..2]) {
                1
            } else if n == format!("{}h", &r[1..2]) {
                2
            } else if n == format!("{r}[16:31]") {
                4
            } else {
                continue;
            };
            out |= p << (3 * k);
            continue 'names;
        }
        return Err(format!("{n} is not a part of eax, ecx or edx"));
    }
    Ok(out)
}

/// (parts read as values, parts pushed, parts written whatever their value
/// was) of an ordinary instruction.
pub fn instruction_masks(ins: &Insn) -> (u32, u32, u32) {
    let i = &ins.i;
    let (mut rd, mut wr) = with_info(i, |info| {
        let (mut rd, mut wr) = (0, 0);
        for u in info.used_registers() {
            let m = mask(u.register());
            if m == 0 {
                continue;
            }
            if matches!(
                u.access(),
                A::Read | A::CondRead | A::ReadWrite | A::ReadCondWrite
            ) {
                rd |= m;
            }
            if matches!(u.access(), A::Write | A::ReadWrite) {
                wr |= m;
            }
        }
        (rd, wr)
    });
    let mn = ins.mn();
    if same(i, mn) {
        return (0, 0, 0);
    }
    if matches!(mn, M::Pushad | M::Pusha) || (mn == M::Push && i.op0_kind() == OK::Register) {
        return (0, rd, wr);
    }
    if i.op_count() == 2 && i.op0_kind() == OK::Register {
        let reg0 = mask(i.op0_register());
        if reg0 != 0 {
            // The value does not depend on the register (iced already counts
            // `xor r, r` and `sub r, r` as writes alone), or on the parts of it
            // that an immediate masks off or sets: `and ecx, 0FFFFh` does not
            // read the upper half. The flags come from the result, so they do
            // not depend on them either.
            if mn == M::Sbb && i.op1_kind() == OK::Register && i.op1_register() == i.op0_register()
            {
                rd &= !reg0;
            } else if matches!(mn, M::And | M::Test | M::Or) && is_immediate(i.op1_kind()) {
                rd &= !unread(mn, i.op0_register(), i.immediate(1));
            }
        }
    }
    if (i.has_rep_prefix() || i.has_repne_prefix()) && i.is_string_instruction() {
        wr |= mask(R::ECX); // 0, or the count left by repe/repne
    }
    (rd, 0, wr)
}

fn is_immediate(k: OK) -> bool {
    matches!(
        k,
        OK::Immediate8
            | OK::Immediate16
            | OK::Immediate32
            | OK::Immediate8to16
            | OK::Immediate8to32
    )
}

/// The parts an instruction changes bit by bit (`and`, `or`, `xor`, `not`),
/// whose values stay those of what they were.
pub fn kept(ins: &Insn, rd: u32, wr: u32) -> u32 {
    if matches!(ins.mn(), M::And | M::Or | M::Xor | M::Not) {
        rd & wr
    } else {
        0
    }
}

/// A padding instruction that leaves its register as it is: `mov r, r`, `xchg
/// r, r` or `lea r, [r]` (of 32-bit registers).
fn same(i: &Instruction, mn: M) -> bool {
    if i.op_count() != 2 || i.op0_kind() != OK::Register || i.op0_register().size() != 4 {
        return false;
    }
    let r = i.op0_register();
    if matches!(mn, M::Mov | M::Xchg) {
        return i.op1_kind() == OK::Register && i.op1_register() == r;
    }
    mn == M::Lea
        && i.memory_base() == r
        && i.memory_index() == R::None
        && i.memory_displacement64() == 0
}

/// The parts of `reg` whose value `and`, `test` or `or` with `imm` does not
/// depend on: those it masks to zeros (and, test) or ones (or).
fn unread(mn: M, reg: R, imm: u64) -> u32 {
    let (k, parts) = parts_of(reg).unwrap();
    // The register's bits as bits of the full register.
    let shift = if matches!(reg, R::AH | R::CH | R::DH) {
        8
    } else {
        0
    };
    let bits = 8 * reg.size();
    let v = (imm & ((1u64 << bits) - 1)) << shift;
    let mut out = 0;
    for (part, lo, n) in [(1u32, 0u32, 8u32), (2, 8, 8), (4, 16, 16)] {
        if parts & part == 0 {
            continue;
        }
        let bits_of_part = v >> lo & ((1 << n) - 1);
        if (mn != M::Or && bits_of_part == 0) || (mn == M::Or && bits_of_part == (1 << n) - 1) {
            out |= part;
        }
    }
    out << (3 * k)
}

fn gen_kill(rd: u32, rp: u32, wr: u32) -> Clamp {
    (value(rd) | pushed(rp), FULL & !planes(wr))
}

/// The parts of `read`, what the instruction reads as values or pushes, that
/// can merge (`merged`): not of those that move a register's upper parts into
/// its low ones.
pub fn mergeable(ins: &Insn, read: u32) -> u32 {
    if matches!(
        ins.mn(),
        M::Shr | M::Sar | M::Ror | M::Rol | M::Rcr | M::Rcl | M::Shrd | M::Bswap
    ) {
        0
    } else {
        read
    }
}

/// The parts of `read` that merge a value the call left with one the code put
/// in the part below it since: an upper part that the instruction reads
/// together with a lower part the code replaced (`mov cx, [m]` before `add
/// eax, ecx`), its `merges` (mergeable). rc::audit's merged() is the same.
fn merged(read: u32, replaced: u32, merges: u32) -> u32 {
    let mut out = 0;
    for k in 0..3 {
        for part in [2u32, 4] {
            let bit = part << (3 * k);
            let below = (part - 1) << (3 * k);
            if read & merges & bit != 0 && merges & replaced & below != 0 {
                out |= bit;
            }
        }
    }
    out
}

/// How a read is read. The order is that of the names, which reports sort by.
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash, PartialOrd, Ord)]
pub enum How {
    Call,
    Indirect,
    Merge,
    Push,
    Ret,
    Store,
    Tail,
    Use,
}

impl How {
    pub fn name(self) -> &'static str {
        match self {
            How::Call => "call",
            How::Indirect => "indirect",
            How::Merge => "merge",
            How::Push => "push",
            How::Ret => "ret",
            How::Store => "store",
            How::Tail => "tail",
            How::Use => "use",
        }
    }
}

/// How an instruction reads the parts: `store` writes the register to memory,
/// otherwise `use` (pushes are told apart by instruction_masks).
fn reader_kind(ins: &Insn, parts: u32) -> How {
    let i = &ins.i;
    if i.op_count() == 2
        && i.op0_kind() == OK::Memory
        && i.op1_kind() == OK::Register
        && mask(i.op1_register()) & parts != 0
    {
        return How::Store;
    }
    How::Use
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub enum Target {
    Direct(u32),
    Import(String),
    Indirect,
}

/// A call in a function: `after` is the clamp from what the caller's callers
/// read after it returns to what is read after the call.
#[derive(Clone, Debug)]
pub struct Site {
    pub caller: u32,
    pub ip: u32,
    pub target: Target,
    pub after: Clamp,
}

impl Site {
    pub fn reads(&self, ret: u64) -> u64 {
        (ret & self.after.1) | self.after.0
    }

    pub fn kind(&self) -> &'static str {
        match self.target {
            Target::Direct(_) => "direct",
            Target::Import(_) => "import",
            Target::Indirect => "indirect",
        }
    }
}

/// What the callers of each function read after it returns (`ret`, a level
/// vector), the call sites, and what is read after indirect calls.
pub struct Analysis<'a> {
    pub prog: &'a Program,
    pub ret: FxMap<u32, u64>,
    pub sites: Vec<Site>,
    /// Function -> the functions that tail-jump to it.
    pub tails: FxMap<u32, FxSet<u32>>,
    /// Functions reachable through a pointer.
    pub indirect: FxSet<u32>,
    /// Level vector of what is read after indirect calls, as maybe.
    pub indirect_reads: u64,
    /// (caller, call site) -> what reads it.
    pub readers: FxMap<(u32, u32), Readers>,
    /// The direct call sites of each function.
    pub by_target: FxMap<u32, Vec<usize>>,
    /// Each function's entry levels as a clamp of what its callers read after it returns.
    pub summary: FxMap<u32, Clamp>,
    /// What an indirect call can do: read what any function whose address is
    /// taken reads on entry, and leave what it leaves, but as maybe.
    pub unknown: Clamp,
    elems: FxMap<u32, Elems>,
}

/// (instruction, how, target) -> parts, in the order they were found.
pub type Readers = OrdMap<(u32, How, Option<u32>), u32>;

enum Elem {
    /// A run of ordinary instructions.
    Run(Clamp),
    /// A call, and the clamp of its operands' reads.
    Call(Insn, Clamp),
}

struct Elems {
    blocks: Vec<Vec<Elem>>,
    /// The block of each call.
    call_blocks: FxMap<u32, u32>,
}

fn import_of<'p>(prog: &'p Program, i: &Instruction) -> Option<&'p Import> {
    if i.op0_kind() == OK::Memory && i.memory_base() == R::None && i.memory_index() == R::None {
        prog.import_at(i.memory_displacement64() & 0xFFFFFFFF)
    } else {
        None
    }
}

/// The trace's work: a return of, or the call site in, or the entry of a function.
#[derive(Clone, Copy, PartialEq, Eq, Hash)]
enum Item {
    Ret(u32, u32),
    Site(u32, u32, u32),
    Entry(u32, u32),
}

impl<'a> Analysis<'a> {
    fn indirect_targets(prog: &Program) -> FxSet<u32> {
        let mut roots: FxSet<u32> = prog.code_pointers.clone();
        roots.extend(prog.img.export_addresses());
        roots.insert(prog.img.entry);
        for f in prog.functions.values() {
            for b in &f.blocks {
                if b.kind == Kind::Jmpi {
                    if let Some(sw) = &b.switch {
                        roots.extend(sw.iter().copied().filter(|t| !f.has_block(*t)));
                    }
                }
            }
        }
        roots.retain(|va| prog.functions.contains_key(va));
        roots
    }

    fn elements(f: &Function) -> Elems {
        let mut blocks = Vec::with_capacity(f.blocks.len());
        let mut call_blocks = FxMap::default();
        for b in &f.blocks {
            let mut elems = Vec::new();
            let mut c: Option<Clamp> = None;
            for ins in &b.insns {
                if matches!(ins.i.flow_control(), F::Call | F::IndirectCall) {
                    if let Some(run) = c.take() {
                        elems.push(Elem::Run(run));
                    }
                    let (rd, rp, _) = instruction_masks(ins);
                    elems.push(Elem::Call(*ins, gen_kill(rd, rp, 0)));
                    call_blocks.insert(ins.ip(), b.start);
                } else {
                    let (rd, rp, wr) = instruction_masks(ins);
                    let g = gen_kill(rd, rp, wr);
                    c = Some(c.map_or(g, |c| after(c, g)));
                }
            }
            if let Some(run) = c {
                elems.push(Elem::Run(run));
            }
            blocks.push(elems);
        }
        Elems {
            blocks,
            call_blocks,
        }
    }

    /// The functions block b tail-jumps to: its target, or the switch targets
    /// that are entries of other functions.
    fn tail_targets(&self, f: &Function, b: &Block) -> Vec<u32> {
        if b.tails() {
            return vec![b.target.unwrap()];
        }
        if b.kind == Kind::Jmpi {
            if let Some(sw) = &b.switch {
                return unique(sw)
                    .into_iter()
                    .filter(|t| !f.has_block(*t) && self.summary.contains_key(t))
                    .collect();
            }
        }
        Vec::new()
    }

    /// The clamp of what a call does: from the levels after it to those before
    /// it, without its operands.
    pub fn call_effect(&self, ins: &Insn) -> Clamp {
        let i = &ins.i;
        if i.op0_kind() == OK::NearBranch32 {
            return self
                .summary
                .get(&(i.near_branch_target() as u32))
                .copied()
                .unwrap_or(DEAD); // a call outside the code traps
        }
        if import_of(self.prog, i).is_some() {
            return DEAD;
        }
        self.unknown
    }

    /// The levels at the end of block b, as a clamp of what the function's
    /// callers read after it returns; `ins` holds each block's entry levels.
    fn terminator(&self, f: &Function, b: &Block, ins: &[Clamp]) -> Clamp {
        if b.kind == Kind::Ret {
            return IDENTITY;
        }
        let (mut lo, mut hi) = (0, 0);
        for t in self.tail_targets(f, b) {
            let s = self.summary.get(&t).copied().unwrap_or(DEAD);
            lo |= s.0;
            hi |= s.1;
        }
        if self.jumps_through_pointer(b) {
            (lo, hi) = self.unknown;
        }
        for s in &b.succs {
            if let Some(k) = f.block_index(*s) {
                lo |= ins[k].0;
                hi |= ins[k].1;
            }
        }
        (lo, hi)
    }

    /// A jump through a pointer that no switch or import explains.
    fn jumps_through_pointer(&self, b: &Block) -> bool {
        b.kind == Kind::Jmpi
            && b.switch.as_ref().is_none_or(|s| s.is_empty())
            && import_of(self.prog, &b.last().i).is_none()
    }

    /// Each block's entry levels as a clamp of the function's ret.
    fn evaluate(&self, f: &Function) -> Vec<Clamp> {
        let elems = &self.elems[&f.entry].blocks;
        let clamps: Vec<Clamp> = elems
            .iter()
            .map(|es| {
                let mut c = IDENTITY;
                for e in es.iter().rev() {
                    c = match e {
                        Elem::Run(run) => after(*run, c),
                        Elem::Call(ins, operand) => {
                            after(*operand, after(self.call_effect(ins), c))
                        }
                    };
                }
                c
            })
            .collect();
        let mut ins = vec![DEAD; f.blocks.len()];
        let mut changed = true;
        while changed {
            changed = false;
            for k in (0..f.blocks.len()).rev() {
                let v = after(clamps[k], self.terminator(f, &f.blocks[k], &ins));
                if v != ins[k] {
                    ins[k] = v;
                    changed = true;
                }
            }
        }
        ins
    }

    /// Each function's entry levels as a clamp of what its callers read after
    /// it returns, to a fixed point over calls and tail jumps.
    fn summaries(&mut self) {
        let prog = self.prog;
        let mut users: FxMap<u32, Vec<u32>> = FxMap::default();
        let mut has_indirect: Vec<u32> = Vec::new();
        for f in prog.funcs() {
            let va = f.entry;
            let mut indirect = false;
            for b in &f.blocks {
                for t in self.tail_targets(f, b) {
                    users.entry(t).or_default().push(va);
                }
                if self.jumps_through_pointer(b) {
                    indirect = true;
                }
                for ins in &b.insns {
                    let fc = ins.i.flow_control();
                    if fc == F::Call && ins.i.op0_kind() == OK::NearBranch32 {
                        users
                            .entry(ins.i.near_branch_target() as u32)
                            .or_default()
                            .push(va);
                    } else if matches!(fc, F::Call | F::IndirectCall)
                        && import_of(prog, &ins.i).is_none()
                    {
                        indirect = true;
                    }
                }
            }
            if indirect {
                has_indirect.push(va);
            }
        }
        let mut dirty: Vec<u32> = prog.order.clone();
        loop {
            while !dirty.is_empty() {
                let this = &*self;
                let results: Vec<(u32, Clamp)> = dirty
                    .par_iter()
                    .map(|va| {
                        let f = &prog.functions[va];
                        (*va, this.evaluate(f)[f.block_index(f.entry).unwrap()])
                    })
                    .collect();
                let mut next: FxSet<u32> = FxSet::default();
                for (va, s) in results {
                    if s != self.summary[&va] {
                        self.summary.insert(va, s);
                        if let Some(us) = users.get(&va) {
                            next.extend(us.iter().copied());
                        }
                    }
                }
                dirty = next.into_iter().collect();
            }
            let (mut lo, mut hi) = (0, 0);
            for va in &self.indirect {
                lo |= self.summary[va].0;
                hi |= self.summary[va].1;
            }
            // Only maybe: the target is not known.
            let unknown = (lo & MAYBE, hi & MAYBE);
            if unknown == self.unknown {
                return;
            }
            self.unknown = unknown;
            dirty = has_indirect.clone();
        }
    }

    /// Every call site with the levels after the call as a clamp of its
    /// caller's ret, and the tail jumps.
    fn find_sites(&self) -> (Vec<Site>, FxMap<u32, FxSet<u32>>) {
        let prog = self.prog;
        let per_function: Vec<(Vec<Site>, Vec<u32>)> = prog
            .order
            .par_iter()
            .map(|va| {
                let f = &prog.functions[va];
                let ins = self.evaluate(f);
                let (mut sites, mut tails) = (Vec::new(), Vec::new());
                for (k, b) in f.blocks.iter().enumerate() {
                    let mut c = self.terminator(f, b, &ins);
                    tails.extend(self.tail_targets(f, b));
                    for e in self.elems[va].blocks[k].iter().rev() {
                        match e {
                            Elem::Run(run) => c = after(*run, c),
                            Elem::Call(call, operand) => {
                                let i = &call.i;
                                if i.op0_kind() == OK::NearBranch32 {
                                    if prog
                                        .functions
                                        .contains_key(&(i.near_branch_target() as u32))
                                    {
                                        sites.push(Site {
                                            caller: *va,
                                            ip: call.ip(),
                                            target: Target::Direct(i.near_branch_target() as u32),
                                            after: c,
                                        });
                                    }
                                } else if let Some(imp) = import_of(prog, i) {
                                    sites.push(Site {
                                        caller: *va,
                                        ip: call.ip(),
                                        target: Target::Import(imp.name.clone()),
                                        after: c,
                                    });
                                } else {
                                    sites.push(Site {
                                        caller: *va,
                                        ip: call.ip(),
                                        target: Target::Indirect,
                                        after: c,
                                    });
                                }
                                c = after(*operand, after(self.call_effect(call), c));
                            }
                        }
                    }
                }
                (sites, tails)
            })
            .collect();
        let mut sites = Vec::new();
        let mut tails: FxMap<u32, FxSet<u32>> = FxMap::default();
        for (va, (s, t)) in prog.order.iter().zip(per_function) {
            sites.extend(s);
            for target in t {
                tails.entry(target).or_default().insert(*va);
            }
        }
        (sites, tails)
    }

    /// What the callers of each function read after it returns: the reads
    /// after its direct call sites, its tail-jump sources' and, for a function
    /// reachable through a pointer, the reads after every indirect call, as maybe.
    fn propagate(
        &self,
        sites: &[Site],
        tails: &FxMap<u32, FxSet<u32>>,
        foreign: u64,
    ) -> (FxMap<u32, u64>, u64) {
        let prog = self.prog;
        let mut ret: FxMap<u32, u64> = prog.functions.keys().map(|va| (*va, 0)).collect();
        // What another module reads after its indirect calls, which reach every
        // function here that a pointer reaches.
        let foreign = foreign & MAYBE;
        for t in &self.indirect {
            if let Some(cur) = ret.get_mut(t) {
                *cur |= foreign;
            }
        }
        let mut by_caller: FxMap<u32, Vec<&Site>> = FxMap::default();
        for s in sites {
            by_caller.entry(s.caller).or_default().push(s);
        }
        let mut jumps: FxMap<u32, Vec<u32>> = FxMap::default(); // tail-jump source -> targets
        for (t, srcs) in tails {
            for h in srcs {
                jumps.entry(*h).or_default().push(*t);
            }
        }
        let indirect_jumpers: FxSet<u32> = prog
            .funcs()
            .filter(|f| f.blocks.iter().any(|b| self.jumps_through_pointer(b)))
            .map(|f| f.entry)
            .collect();
        let mut ind = foreign;
        let mut dirty: FxSet<u32> = prog.functions.keys().copied().collect();
        let mut stack: Vec<u32> = dirty.iter().copied().collect();
        while let Some(h) = stack.pop() {
            dirty.remove(&h);
            let r = ret[&h];
            let was = ind;
            let mut raised: Vec<u32> = Vec::new();
            let mut raise = |ret: &mut FxMap<u32, u64>, t: u32, v: u64| {
                if let Some(cur) = ret.get_mut(&t) {
                    if v & !*cur != 0 {
                        *cur |= v;
                        raised.push(t);
                    }
                }
            };
            if let Some(ss) = by_caller.get(&h) {
                for s in ss {
                    let v = s.reads(r);
                    match s.target {
                        Target::Direct(t) => raise(&mut ret, t, v),
                        Target::Indirect => ind |= v & MAYBE,
                        Target::Import(_) => {}
                    }
                }
            }
            if let Some(ts) = jumps.get(&h) {
                for t in ts {
                    raise(&mut ret, *t, r);
                }
            }
            if indirect_jumpers.contains(&h) {
                ind |= r & MAYBE;
            }
            if ind != was {
                for t in &self.indirect {
                    raise(&mut ret, *t, ind);
                }
            }
            for t in raised {
                if dirty.insert(t) {
                    stack.push(t);
                }
            }
        }
        (ret, ind)
    }

    /// `or r, eax` where eax is -1: it falls through a `jne` after `cmp eax,
    /// -1`, with nothing between them that writes eax or the flags, so the
    /// result is -1 whatever r held.
    pub fn minus_one(&self, ins: &Insn) -> bool {
        let i = &ins.i;
        if ins.mn() != M::Or || i.op1_kind() != OK::Register || i.op1_register() != R::EAX {
            return false;
        }
        let prog = self.prog;
        for a in ins.ip() as u64 - 16..ins.ip() as u64 {
            let Some(p) = prog.decode(a) else { continue };
            if p.mn() != M::Cmp
                || p.i.op0_kind() != OK::Register
                || p.i.op0_register() != R::EAX
                || !is_immediate(p.i.op1_kind())
                || p.i.immediate(1) & 0xFFFFFFFF != 0xFFFFFFFF
            {
                continue;
            }
            let mut q = prog.decode(p.next() as u64);
            while let Some(cur) = q {
                if cur.next() < ins.ip()
                    && cur.i.flow_control() == F::Next
                    && cur.i.rflags_modified() == 0
                    && instruction_masks(cur).2 & mask(R::EAX) == 0
                {
                    q = prog.decode(cur.next() as u64);
                } else {
                    break;
                }
            }
            if let Some(cur) = q {
                if cur.next() == ins.ip()
                    && cur.i.condition_code() == ConditionCode::ne
                    && cur.i.flow_control() == F::ConditionalBranch
                {
                    return true;
                }
            }
        }
        false
    }

    /// The instructions that read the parts `pending` left by the call at `ip`
    /// (or that the function finds on entry, for none) before anything writes
    /// them: (ip, how, target) -> parts. `how` is push, store or use, or merge
    /// for an upper part read whose lower part the code replaced (`merged`);
    /// `call` for a callee that reads them on entry (target: its entry, or none
    /// for an indirect call); `ret` for the function's callers and `tail` for a
    /// tail jump's target and its callers.
    pub fn find_readers(&self, f: &Function, ip: Option<u32>, pending: u32) -> Readers {
        let mut out: Readers = OrdMap::new();
        let add = |out: &mut Readers, key: (u32, How, Option<u32>), parts: u32| {
            *out.entry_or(key, || 0) |= parts;
        };
        // Along each path, besides the parts still pending: those the code
        // replaced since (merges read what is above them), and those it has
        // read (a later read of one is the same value's).
        let mut work: Vec<(u32, u32, u32, u32, Option<u32>)> = match ip {
            None => vec![(f.entry, pending, 0, 0, None)],
            Some(ip) => vec![(
                self.elems[&f.entry].call_blocks[&ip],
                pending,
                0,
                0,
                Some(ip),
            )],
        };
        let mut seen = FxSet::default();
        while let Some(item) = work.pop() {
            let (va, mut pend, mut repl, mut used, skip) = item;
            let Some(b) = f.block(va) else { continue };
            if !seen.insert(item) {
                continue;
            }
            let insns: &[Insn] = match skip {
                Some(skip) => {
                    &b.insns[b.insns.iter().position(|ins| ins.ip() == skip).unwrap() + 1..]
                }
                None => &b.insns,
            };
            for ins in insns {
                if pend == 0 {
                    break;
                }
                let i = &ins.i;
                if matches!(i.flow_control(), F::Call | F::IndirectCall) {
                    let (rd, _, _) = instruction_masks(ins);
                    if rd & pend != 0 {
                        add(&mut out, (ins.ip(), How::Use, None), rd & pend);
                    }
                    let (lo, hi) = self.call_effect(ins);
                    let target =
                        (i.op0_kind() == OK::NearBranch32).then(|| i.near_branch_target() as u32);
                    if live(lo) & pend != 0 {
                        add(&mut out, (ins.ip(), How::Call, target), live(lo) & pend);
                    }
                    pend &= live(hi);
                    continue;
                }
                let (rd, rp, wr) = instruction_masks(ins);
                let merges = mergeable(ins, rd) | mergeable(ins, rp);
                for (parts, how) in [(rd & pend, None), (rp & pend, Some(How::Push))] {
                    if parts == 0 {
                        continue;
                    }
                    let m = merged(parts & !used, repl, merges);
                    if m != 0 {
                        add(&mut out, (ins.ip(), How::Merge, None), m);
                    }
                    if parts & !m != 0 {
                        add(
                            &mut out,
                            (
                                ins.ip(),
                                how.unwrap_or_else(|| reader_kind(ins, parts & !m)),
                                None,
                            ),
                            parts & !m,
                        );
                    }
                    // A merged part stays the leftover it was: a later read
                    // merges it too.
                    used |= parts & !m;
                }
                let replaced = wr
                    & !(if self.minus_one(ins) {
                        0
                    } else {
                        kept(ins, rd, wr)
                    });
                pend &= !replaced;
                repl |= replaced;
                used &= !replaced;
            }
            if pend == 0 {
                continue;
            }
            if b.kind == Kind::Ret {
                add(&mut out, (b.last().ip(), How::Ret, None), pend);
                continue;
            }
            for t in self.tail_targets(f, b) {
                add(&mut out, (b.last().ip(), How::Tail, Some(t)), pend);
            }
            if self.jumps_through_pointer(b) {
                add(&mut out, (b.last().ip(), How::Tail, None), pend);
            }
            for s in &b.succs {
                work.push((*s, pend, repl, used, None));
            }
        }
        out
    }

    /// The instructions that read, in the end, the parts that function `fva`
    /// leaves its callers: from its call sites and those of the functions that
    /// tail-jump to it, through returns to their callers' call sites and
    /// through calls and tail jumps to their targets' entries, as (function,
    /// instruction, how) -> parts, how being use, store, push or merge, or
    /// `indirect` where a call or jump through a pointer may read them. The
    /// functions of `noreturn` never return, so what follows their calls is not
    /// reached through them. With `known`, only through the returns whose
    /// callers are known to read the parts, and not to the reads after indirect
    /// calls, which may reach any function.
    pub fn trace(
        &self,
        fva: u32,
        parts: u32,
        noreturn: &FxSet<u32>,
        known: bool,
    ) -> FxMap<(u32, u32, How), u32> {
        let prog = self.prog;
        let mut out: FxMap<(u32, u32, How), u32> = FxMap::default();
        let mut work = vec![Item::Ret(fva, parts)];
        let mut seen: FxSet<Item> = FxSet::default();
        while let Some(item) = work.pop() {
            if !seen.insert(item) {
                continue;
            }
            let (site, caller, found) = match item {
                Item::Ret(va, pend) => {
                    if noreturn.contains(&va) {
                        continue;
                    }
                    if !known
                        && self.indirect.contains(&va)
                        && live(self.indirect_reads) & pend != 0
                    {
                        *out.entry((va, va, How::Indirect)).or_default() |=
                            live(self.indirect_reads) & pend;
                    }
                    if let Some(sites) = self.by_target.get(&va) {
                        for k in sites {
                            let s = &self.sites[*k];
                            let r = s.reads(self.ret[&s.caller]);
                            let p = (if known { known_parts(r) } else { live(r) }) & pend;
                            if p != 0 {
                                work.push(Item::Site(s.caller, s.ip, p));
                            }
                        }
                    }
                    if let Some(hs) = self.tails.get(&va) {
                        for h in hs {
                            work.push(Item::Ret(*h, pend));
                        }
                    }
                    continue;
                }
                Item::Site(caller, ip, pend) => (
                    true,
                    caller,
                    self.find_readers(&prog.functions[&caller], Some(ip), pend),
                ),
                Item::Entry(va, pend) => (
                    false,
                    va,
                    self.find_readers(&prog.functions[&va], None, pend),
                ),
            };
            for ((ip, how, target), p) in found.iter().map(|(k, v)| (*k, *v)) {
                match how {
                    How::Use | How::Store | How::Push | How::Merge => {
                        *out.entry((caller, ip, how)).or_default() |= p
                    }
                    How::Call => match target {
                        None => *out.entry((caller, ip, How::Indirect)).or_default() |= p,
                        Some(t) => work.push(Item::Entry(t, p)),
                    },
                    How::Tail => {
                        let through = match target {
                            None => {
                                *out.entry((caller, ip, How::Indirect)).or_default() |= p;
                                p & live(self.unknown.1)
                            }
                            Some(t) => {
                                work.push(Item::Entry(t, p));
                                // A target outside the functions traps, and leaves nothing.
                                p & live(self.summary.get(&t).copied().unwrap_or(DEAD).1)
                            }
                        };
                        if site && through != 0 {
                            work.push(Item::Ret(caller, through));
                        }
                    }
                    How::Ret if site => work.push(Item::Ret(caller, p)),
                    _ => {}
                }
            }
        }
        out
    }

    /// `trace`, sorted by function, instruction and how.
    pub fn trace_sorted(
        &self,
        fva: u32,
        parts: u32,
        noreturn: &FxSet<u32>,
        known: bool,
    ) -> BTreeMap<(u32, u32, How), u32> {
        self.trace(fva, parts, noreturn, known)
            .into_iter()
            .collect()
    }
}

/// The analysis of a discovered program; `readers` also finds the instructions
/// that read each call's registers.
pub fn analyze(prog: &Program, readers: bool) -> Analysis<'_> {
    analyze_across(prog, readers, 0)
}

/// analyze() of a module whose functions another module's code also calls
/// through pointers: `foreign` is what that code reads after its indirect calls
/// (its Analysis::indirect_reads), which counts as maybe for every function
/// that a pointer reaches here, as this module's own indirect calls' reads do.
pub fn analyze_across(prog: &Program, readers: bool, foreign: u64) -> Analysis<'_> {
    let elems: FxMap<u32, Elems> = prog
        .functions
        .par_iter()
        .map(|(va, f)| (*va, Analysis::elements(f)))
        .collect();
    let mut a = Analysis {
        prog,
        ret: FxMap::default(),
        sites: Vec::new(),
        tails: FxMap::default(),
        indirect: Analysis::indirect_targets(prog),
        indirect_reads: 0,
        readers: FxMap::default(),
        by_target: FxMap::default(),
        summary: prog.functions.keys().map(|va| (*va, DEAD)).collect(),
        unknown: DEAD,
        elems,
    };
    a.summaries();
    let (sites, tails) = a.find_sites();
    let (ret, ind) = a.propagate(&sites, &tails, foreign);
    for (k, s) in sites.iter().enumerate() {
        if let Target::Direct(t) = s.target {
            a.by_target.entry(t).or_default().push(k);
        }
    }
    a.ret = ret;
    a.indirect_reads = ind;
    a.tails = tails;
    a.sites = sites;
    if readers {
        let this = &a;
        let found: Vec<((u32, u32), Readers)> = this
            .sites
            .par_iter()
            .filter_map(|s| {
                let v = s.reads(this.ret[&s.caller]);
                (v != 0).then(|| {
                    (
                        (s.caller, s.ip),
                        this.find_readers(&prog.functions[&s.caller], Some(s.ip), live(v)),
                    )
                })
            })
            .collect();
        a.readers.extend(found);
    }
    a
}

/// A level vector by kind of read, each part under the strongest that applies:
/// known (read as a value), maybe (perhaps read as a value, after an indirect
/// call), pushed (known to be pushed, and not read otherwise) and maybe_pushed.
pub fn levels(v: u64) -> Vec<(&'static str, Vec<String>)> {
    let plane = |shift: u32| (v >> shift) as u32 & ALL;
    let (vk, va, pk, pa) = (
        plane(VALUE_KNOWN),
        plane(VALUE),
        plane(PUSH_KNOWN),
        plane(PUSH),
    );
    let mut out = Vec::new();
    for (key, parts) in [
        ("known", vk),
        ("maybe", va & !vk),
        ("pushed", pk & !va),
        ("maybe_pushed", pa & !pk & !va),
    ] {
        if parts != 0 {
            out.push((key, names(parts)));
        }
    }
    out
}

fn levels_into(entry: &mut Vec<(String, Value)>, v: u64) {
    for (k, parts) in levels(v) {
        entry.push((k.to_string(), parts.into()));
    }
}

/// The analysis as the recompiler writes it next to the generated code
/// (<prefix>_registers.bin): for each function that some caller reads a
/// register of, or that is reachable through a pointer, what its callers read
/// after it returns (`levels`), and the call sites and tail jumps that read it;
/// for each call site with reads, the instructions that read them. A function
/// that is not listed is reached only by direct calls and tail jumps, and none
/// of them reads eax, ecx or edx after it.
pub fn to_value(prog: &Program, res: &Analysis) -> Value {
    let hex = |v: u32| format!("{v:08x}");
    let mut funcs = Vec::new();
    for va in prog.sorted_entries() {
        let v = res.ret[&va];
        if v == 0 && !res.indirect.contains(&va) {
            continue;
        }
        let mut entry = vec![(
            "name".to_string(),
            Value::from(prog.functions[&va].name.as_str()),
        )];
        levels_into(&mut entry, v);
        if res.indirect.contains(&va) {
            entry.push(("indirect".into(), true.into()));
        }
        let mut sites: Vec<u32> = res
            .by_target
            .get(&va)
            .map(|ks| {
                ks.iter()
                    .map(|k| &res.sites[*k])
                    .filter(|s| s.reads(res.ret[&s.caller]) != 0)
                    .map(|s| s.ip)
                    .collect()
            })
            .unwrap_or_default();
        sites.sort_unstable();
        sites.dedup();
        if !sites.is_empty() {
            entry.push((
                "sites".into(),
                sites.iter().map(|ip| hex(*ip)).collect::<Vec<_>>().into(),
            ));
        }
        let mut tails: Vec<u32> = res
            .tails
            .get(&va)
            .map(|hs| hs.iter().copied().filter(|h| res.ret[h] != 0).collect())
            .unwrap_or_default();
        tails.sort_unstable();
        if !tails.is_empty() {
            entry.push((
                "tails".into(),
                tails.iter().map(|h| hex(*h)).collect::<Vec<_>>().into(),
            ));
        }
        funcs.push((hex(va), Value::Map(entry)));
    }
    struct SiteEntry {
        callers: Vec<Value>,
        kind: &'static str,
        target: Option<(&'static str, String)>,
        merged: u64,
        readers: Vec<Value>,
    }
    let mut sites: OrdMap<u32, SiteEntry> = OrdMap::new();
    let mut sorted: Vec<&Site> = res.sites.iter().collect();
    sorted.sort_by_key(|s| (s.ip, s.caller));
    for s in sorted {
        let v = s.reads(res.ret[&s.caller]);
        if v == 0 {
            continue;
        }
        let e = sites.entry_or(s.ip, || SiteEntry {
            callers: Vec::new(),
            kind: s.kind(),
            target: None,
            merged: 0,
            readers: Vec::new(),
        });
        e.callers.push(hex(s.caller).into());
        match &s.target {
            Target::Direct(t) => e.target = Some(("callee", hex(*t))),
            Target::Import(n) => e.target = Some(("import", n.clone())),
            Target::Indirect => {}
        }
        e.merged |= v;
        if let Some(found) = res.readers.get(&(s.caller, s.ip)) {
            let mut items: Vec<_> = found.iter().collect();
            // Stable, by these two only: a jump's targets stay in their order.
            items.sort_by_key(|((ip, how, _), _)| (*ip, *how));
            for ((ip, how, target), parts) in items {
                let mut r = vec![
                    ("at".to_string(), Value::from(hex(*ip))),
                    ("how".to_string(), how.name().into()),
                    ("parts".to_string(), names(*parts).into()),
                ];
                if let Some(t) = target {
                    r.push(("target".to_string(), hex(*t).into()));
                }
                let r = Value::Map(r);
                if !e.readers.contains(&r) {
                    e.readers.push(r);
                }
            }
        }
    }
    let sites: Vec<(String, Value)> = sites
        .iter()
        .map(|(ip, e)| {
            let mut m = vec![
                ("callers".to_string(), Value::List(e.callers.clone())),
                ("kind".to_string(), e.kind.into()),
            ];
            if let Some((k, v)) = &e.target {
                m.push((k.to_string(), v.as_str().into()));
            }
            levels_into(&mut m, e.merged);
            m.push(("readers".to_string(), Value::List(e.readers.clone())));
            (hex(*ip), Value::Map(m))
        })
        .collect();
    let mut indirect_reads = Vec::new();
    levels_into(&mut indirect_reads, res.indirect_reads);
    map! {
        "module" => basename(&prog.img.path.replace('\\', "/")),
        "md5" => prog.img.md5.as_str(),
        "indirect_reads" => Value::Map(indirect_reads),
        "functions" => Value::Map(funcs),
        "sites" => Value::Map(sites),
    }
}

pub fn write(path: &str, prog: &Program, res: &Analysis) -> Res<()> {
    std::fs::write(path, to_value(prog, res).encode())
        .map_err(|e| RecompileError(format!("{path}: {e}")))
}

/// What the other modules' code reads after its indirect calls, which can reach
/// the functions of the module at `path` (analyze_across): for jgl.dll, the exe's
/// beside it, which calls jgl through its objects' vtables; for the exe, none,
/// as jgl's calls into the exe (its event sink, its palette holders) reach
/// hand-written functions that keep nothing for them.
pub fn callers_reads(path: &str) -> Res<u64> {
    let module = crate::module::Module::of(path)?;
    if module.is_exe() {
        return Ok(0);
    }
    let exe = std::path::Path::new(path).with_file_name(crate::module::EXE.file);
    let img = crate::pe::Image::load(&exe.to_string_lossy())?;
    let meta = crate::metadata::metadata_for(&img)?;
    let mut prog = Program::new(img, &meta)?;
    prog.discover()?;
    Ok(analyze(&prog, false).indirect_reads)
}
