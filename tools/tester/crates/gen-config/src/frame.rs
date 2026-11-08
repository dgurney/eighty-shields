//! The part of frame.py the overrides suite reads: a function's depths as the
//! walk follows them (`_run`, `_states`) and `Exposure`.
//!
//! esp and ebp are followed as stack.py does, `__chkstk` included, but a call
//! whose callee's pops are not known (one through a pointer) is taken to pop
//! the arguments pushed for it, unless the caller pops them itself: the pushes
//! since the last call, but for those that save a callee-saved register the
//! function has not written yet. A function whose returns are not all at its
//! entry esp, where that is known, is not followed further.

use crate::overrides::Overrides;
use civ3_gen::program::{Depths, Function, Kind, Program, Sp};
use iced_x86::{FlowControl as F, Instruction, InstructionInfoFactory, Mnemonic, OpAccess, OpKind, Register as R};
use std::collections::{HashMap, HashSet};

/// The functions that end the process besides those overrides.toml calls
/// noreturn, whose tests' stubs end the state (EXIT): nothing reads a frame
/// after them.
pub const ENDS: [&str; 1] = ["_amsg_exit"];

/// generate's `ends` of the Exposure: `noreturn` and those of `ENDS` in the
/// game's overrides.
pub fn ends(noreturn: &HashSet<u32>, game: &Overrides) -> HashSet<u32> {
    let mut out = noreturn.clone();
    out.extend(game.items.iter().filter(|ov| ENDS.contains(&ov.name.as_str())).map(|ov| ov.entry));
    out
}

/// The callee-saved registers, as bits, in `Exposure::NAMES`' order.
fn saved_bit(r: R) -> u8 {
    match r {
        R::EBX => 1,
        R::ESI => 2,
        R::EDI => 4,
        R::EBP => 8,
        _ => 0,
    }
}

fn writes(a: OpAccess) -> bool {
    matches!(a, OpAccess::Write | OpAccess::ReadWrite)
}

/// The frame offset of a memory operand based on esp or a frame pointer,
/// without an index.
fn slot(i: &Instruction, esp: Sp, ebp: Sp) -> Sp {
    if i.memory_index() != R::None || !matches!(i.memory_segment(), R::SS | R::DS | R::None) {
        return None;
    }
    let disp = i.memory_displacement64() as u32 as i32 as i64;
    match i.memory_base() {
        R::ESP => esp.map(|e| e + disp),
        R::EBP => ebp.map(|e| e + disp),
        _ => None,
    }
}

/// At a block's start: esp and ebp from the entry esp, the argument bytes
/// pushed since the last call, and the callee-saved registers the function has
/// written (a mask of saved_bit).
#[derive(Clone, Copy, PartialEq, Eq)]
struct State {
    esp: Sp,
    ebp: Sp,
    args: i64,
    saved: u8,
}

/// `_run`: steps through a block's instructions from a state.
struct Run {
    st: State,
    chkstk: Sp, // eax, when it holds the constant __chkstk allocates
}

/// An instruction's esp and ebp before and after it.
struct Step {
    esp: Sp,
    ebp: Sp,
    nesp: Sp,
}

impl Run {
    fn new(st: State) -> Self {
        Run { st, chkstk: None }
    }

    fn step(&mut self, depths: &mut Depths, info: &mut InstructionInfoFactory, insns: &[Instruction], k: usize) -> Step {
        let i = &insns[k];
        let mn = i.mnemonic();
        let (esp, ebp) = (self.st.esp, self.st.ebp);
        let is_call = matches!(i.flow_control(), F::Call | F::IndirectCall);
        let (nesp, nebp);
        if depths.is_chkstk_call(i) {
            nebp = ebp;
            nesp = match (esp, self.chkstk) {
                (Some(e), Some(c)) => Some(e - c),
                _ => None,
            };
            self.st.args = 0;
        } else if is_call && depths.call_pops(i).is_none() {
            let caller_pops = insns
                .get(k + 1)
                .is_some_and(|a| a.mnemonic() == Mnemonic::Add && a.op0_kind() == OpKind::Register && a.op0_register() == R::ESP);
            nebp = ebp;
            nesp = esp.map(|e| e + if caller_pops { 0 } else { self.st.args });
            self.st.args = 0;
        } else {
            (nesp, nebp) = depths.step(i, esp, ebp);
            if is_call {
                self.st.args = 0;
            } else if let (Mnemonic::Push, Some(e), Some(n)) = (mn, esp, nesp) {
                let save = i.op0_kind() == OpKind::Register && saved_bit(i.op0_register().full_register32()) & !self.st.saved != 0;
                if !save {
                    self.st.args += e - n;
                }
            }
        }
        let loads_size = mn == Mnemonic::Mov && i.op1_kind() == OpKind::Immediate32;
        if loads_size && i.op0_kind() == OpKind::Register && i.op0_register() == R::EAX {
            self.chkstk = Some(i.immediate(1) as i64);
        }
        for u in info.info(i).used_registers() {
            if writes(u.access()) {
                self.st.saved |= saved_bit(u.register());
                if u.register() == R::EAX && !loads_size {
                    self.chkstk = None;
                }
            }
        }
        self.st.esp = nesp;
        self.st.ebp = nebp;
        Step { esp, ebp, nesp }
    }
}

/// The block's index by its start.
fn block_index(func: &Function, va: u32) -> Option<usize> {
    func.blocks.binary_search_by_key(&va, |b| b.start).ok()
}

/// `_states`: the state of each block (by index) reached at one known esp (and
/// ebp, and argument count), or None where a return is not at the entry esp.
fn states(depths: &mut Depths, info: &mut InstructionInfoFactory, prog: &Program, func: &Function) -> Option<Vec<Option<State>>> {
    let n = func.blocks.len();
    let first = State { esp: Some(0), ebp: None, args: 0, saved: 0 };
    let mut seen: Vec<Vec<State>> = vec![Vec::new(); n];
    let entry = block_index(func, func.entry).unwrap();
    seen[entry].push(first);
    let mut work = vec![(entry, first)];
    // Python's list of work and the cap of 4 decide which states count, so
    // this visits in its order.
    while let Some((k, st)) = work.pop() {
        let b = &func.blocks[k];
        let insns = prog.block_insns(b);
        let mut run = Run::new(st);
        for at in 0..insns.len() {
            run.step(depths, info, insns, at);
        }
        let end = run.st;
        if end.esp.is_none() {
            continue;
        }
        for s in &b.succs {
            let t = block_index(func, *s).expect("a successor outside its function");
            if seen[t].len() < 4 && !seen[t].contains(&end) {
                seen[t].push(end);
                work.push((t, end));
            }
        }
    }
    let mut out: Vec<Option<State>> = vec![None; n];
    for (k, ss) in seen.iter().enumerate() {
        let Some(a) = ss.first() else { continue };
        if ss.iter().any(|s| (s.esp, s.ebp, s.args) != (a.esp, a.ebp, a.args)) || a.esp.is_none() {
            continue;
        }
        let saved = ss.iter().fold(0, |m, s| m | s.saved);
        out[k] = Some(State { saved, ..*a });
    }
    // Each return and tail jump of a block at a known depth must be at the
    // entry esp, or the depths are wrong.
    for (k, st) in out.iter().enumerate() {
        let Some(st) = st else { continue };
        let b = &func.blocks[k];
        if !matches!(b.kind, Kind::Ret | Kind::Tail | Kind::Tailcc) {
            continue;
        }
        let insns = prog.block_insns(b);
        let mut run = Run::new(*st);
        let mut last = None;
        for at in 0..insns.len() {
            last = run.step(depths, info, insns, at).esp;
        }
        if last.is_some_and(|e| e != 0) {
            return None;
        }
    }
    Some(out)
}

struct Scan {
    own: u8,
    calls: Vec<(u32, u8)>,
}

/// The callee-saved registers (bits of saved_bit) whose values at a function's
/// entry it may save where later code reads them, as the call log's stubs of
/// it note them: in the bytes of its frame that `kept` lists (offsets from its
/// entry esp: the bytes the stack audit found read, of hand-written and
/// recompiled functions alike, which the tester compares), anywhere in the
/// frame of one that `kept` lacks, or in its callees', where it calls them
/// with the value still there. Calls through pointers are not followed: their
/// code is not known (the allocator's new handler, which runs only when memory
/// runs out, a virtual method; tests/README.md has why that is harmless). Nor
/// are calls of `ends`, which end the process, after which nothing reads a
/// frame. A save at a depth the walk cannot follow counts wherever it may be.
pub struct Exposure<'a> {
    prog: &'a Program,
    /// Sorted bytes.
    kept: HashMap<u32, Vec<i64>>,
    ends: HashSet<u32>,
    depths: Depths<'a>,
    info: InstructionInfoFactory,
    scans: HashMap<u32, Scan>,
    of: HashMap<u32, u8>,
    // generate asks of each stub per test, and the walk is long.
    reached: HashMap<u32, bool>,
}

impl<'a> Exposure<'a> {
    const ALL: u8 = 15;
    /// The registers by name, in saved_bit's order.
    const NAMES: [&'static str; 4] = ["ebx", "esi", "edi", "ebp"];

    /// `kept`: each function's bytes, as (offset, length) ranges.
    pub fn new(prog: &'a Program, kept: &HashMap<u32, Vec<(i64, i64)>>, ends: HashSet<u32>) -> Self {
        let kept = kept
            .iter()
            .map(|(va, ranges)| {
                let mut bytes: Vec<i64> = ranges.iter().flat_map(|(o, n)| *o..*o + *n).collect();
                bytes.sort_unstable();
                bytes.dedup();
                (*va, bytes)
            })
            .collect();
        Exposure { prog, kept, ends, depths: Depths::new(prog), info: InstructionInfoFactory::new(), scans: HashMap::new(), of: HashMap::new(), reached: HashMap::new() }
    }

    fn scan(&mut self, va: u32) {
        if self.scans.contains_key(&va) {
            return;
        }
        let prog = self.prog;
        let func = prog.function(va).unwrap();
        let kept = self.kept.get(&va);
        let single = states(&mut self.depths, &mut self.info, prog, func);
        let (mut own, mut calls) = (0u8, Vec::new());
        // The registers that may still hold their values at the entry, at each
        // block's start (any path).
        let mut pristine: Vec<Option<u8>> = vec![None; func.blocks.len()];
        let entry = block_index(func, func.entry).unwrap();
        pristine[entry] = Some(Self::ALL);
        let mut work = vec![entry];
        while let Some(k) = work.pop() {
            let b = &func.blocks[k];
            let mut p = pristine[k].unwrap();
            let insns = prog.block_insns(b);
            let mut run = single.as_ref().and_then(|s| s[k]).map(Run::new);
            for at in 0..insns.len() {
                let i = &insns[at];
                let (esp, ebp, nesp) = match &mut run {
                    Some(r) => {
                        let s = r.step(&mut self.depths, &mut self.info, insns, at);
                        (s.esp, s.ebp, s.nesp)
                    }
                    None => (None, None, None),
                };
                // A save at an unknown slot (at None) may be anywhere.
                let saved = if i.mnemonic() == Mnemonic::Push && i.op0_kind() == OpKind::Register && saved_bit(i.op0_register()) != 0 {
                    Some((i.op0_register(), nesp))
                } else if i.mnemonic() == Mnemonic::Mov
                    && i.op0_kind() == OpKind::Memory
                    && i.op1_kind() == OpKind::Register
                    && saved_bit(i.op1_register()) != 0
                    && matches!(i.memory_base(), R::ESP | R::EBP)
                {
                    Some((i.op1_register(), slot(i, esp, ebp)))
                } else {
                    None
                };
                if let Some((r, at)) = saved {
                    let bit = saved_bit(r);
                    let read = match kept {
                        None => true,
                        Some(bytes) if bytes.is_empty() => false,
                        Some(bytes) => at.is_none_or(|o| (o..o + 4).any(|x| bytes.binary_search(&x).is_ok())),
                    };
                    if p & bit != 0 && read {
                        own |= bit;
                    }
                }
                if i.flow_control() == F::Call && i.op0_kind() == OpKind::NearBranch32 && !self.ends.contains(&i.near_branch32()) {
                    calls.push((i.near_branch32(), p));
                }
                for u in self.info.info(i).used_registers() {
                    if writes(u.access()) {
                        p &= !saved_bit(u.register().full_register32());
                    }
                }
            }
            if matches!(b.kind, Kind::Tail | Kind::Tailcc) {
                calls.push((b.target, p));
            }
            for s in &b.succs {
                let t = block_index(func, *s).expect("a successor outside its function");
                if pristine[t].is_none_or(|have| have | p != have) {
                    pristine[t] = Some(pristine[t].unwrap_or(0) | p);
                    work.push(t);
                }
            }
        }
        self.scans.insert(va, Scan { own, calls });
    }

    /// The registers of a mask of saved_bit's bits, in its order.
    pub fn names(registers: u8) -> Vec<&'static str> {
        Self::NAMES.iter().enumerate().filter(|(k, _)| registers >> k & 1 != 0).map(|(_, n)| *n).collect()
    }

    /// Whether later code reads a frame of `va` or of a function it calls (as
    /// `of` follows them): one whose bytes `kept` lists, or one it lacks. Where
    /// it does, where `va` is called matters.
    pub fn reaches(&mut self, va: u32) -> bool {
        if let Some(r) = self.reached.get(&va) {
            return *r;
        }
        let r = self.walk(va);
        self.reached.insert(va, r);
        r
    }

    fn walk(&mut self, va: u32) -> bool {
        let (mut seen, mut work) = (HashSet::new(), vec![va]);
        while let Some(f) = work.pop() {
            if self.prog.function(f).is_none() || !seen.insert(f) {
                continue;
            }
            if self.kept.get(&f).is_none_or(|bytes| !bytes.is_empty()) {
                return true;
            }
            self.scan(f);
            work.extend(self.scans[&f].calls.iter().map(|(t, _)| *t));
        }
        false
    }

    /// The registers of `va`, computed with those of everything it calls, to a
    /// fixed point over recursion.
    pub fn of(&mut self, va: u32) -> u8 {
        let (mut reached, mut seen, mut work) = (Vec::new(), HashSet::new(), vec![va]);
        while let Some(f) = work.pop() {
            if self.of.contains_key(&f) || self.prog.function(f).is_none() || !seen.insert(f) {
                continue;
            }
            reached.push(f);
            self.scan(f);
            work.extend(self.scans[&f].calls.iter().map(|(t, _)| *t));
        }
        for f in &reached {
            self.of.insert(*f, self.scans[f].own);
        }
        loop {
            let mut changed = false;
            for f in &reached {
                let scan = &self.scans[f];
                let mut e = scan.own;
                for (t, p) in &scan.calls {
                    e |= p & self.of.get(t).copied().unwrap_or(0);
                }
                if e != self.of[f] {
                    self.of.insert(*f, e);
                    changed = true;
                }
            }
            if !changed {
                break;
            }
        }
        self.of[&va]
    }
}
