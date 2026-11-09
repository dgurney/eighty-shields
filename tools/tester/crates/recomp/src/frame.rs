//! Reads of a function's own frame that no write may reach (docs/re/stack.md):
//! the static candidates for the stack audit's reads of dead stack.
//!
//! A function's frame is the stack below its entry esp. esp and ebp are
//! followed as stack.rs does, `__chkstk` included, but a call whose callee's
//! pops are not known (one through a pointer) is taken to pop the arguments
//! pushed for it, unless the caller pops them itself: the pushes since the last
//! call, but for those that save a callee-saved register the function has not
//! written yet. A function whose returns are not all at its entry esp, where
//! that is known, is not followed further, and is counted apart.
//!
//! In the blocks reached at one known depth, every read of the frame through
//! `[esp+x]`, `[ebp-x]`, a pop or `leave` is checked against the bytes that every
//! path from the entry has written by a store or a push. A push of eax, ecx or
//! edx that a callee left there (the function has not written the register
//! since its last call) does not count: it holds what the callee left, as a
//! local that MSVC reserves with `push ecx` does after a call. A pop that reads
//! such a slot back is a register's transfer, not a read of the frame, as for
//! the audit (rc/audit.h). A byte stops being written when esp rises above it,
//! and after a call everything below esp is the callee's.
//!
//! Code that takes the address of a local (`lea r, [esp+x]`) may write it
//! through the pointer, or have a callee write it, which this does not see: a
//! read at or above such an address is marked as escaping. So the list is a
//! superset to triage, not a verdict. Indexed accesses, string instructions
//! and reads through a pointer to a local are not checked.

use crate::cfg::{Function, Insn, Kind, Program, full32, with_info};
use crate::stack::{Depth, StackDepths, signed32};
use crate::util::{FxMap, FxSet, OrdMap};
use iced_x86::{
    FlowControl as F, Instruction, Mnemonic as M, OpAccess as A, OpKind as OK, Register as R,
};

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Candidate {
    pub function: u32,
    pub ip: u32,
    /// From the entry esp.
    pub offset: i64,
    pub size: i64,
    /// The function takes an address at or below the slot.
    pub escapes: bool,
}

/// The bytes of a frame, by offset from the entry esp, as bits from the lowest
/// offset the function reaches.
#[derive(Clone, Default, Debug)]
struct Bits(Vec<u64>);

impl PartialEq for Bits {
    fn eq(&self, other: &Bits) -> bool {
        let n = self.0.len().max(other.0.len());
        (0..n).all(|k| self.word(k) == other.word(k))
    }
}

impl Bits {
    fn word(&self, k: usize) -> u64 {
        self.0.get(k).copied().unwrap_or(0)
    }

    fn set_range(&mut self, lo: usize, hi: usize) {
        if hi <= lo {
            return;
        }
        if self.0.len() < hi.div_ceil(64) {
            self.0.resize(hi.div_ceil(64), 0);
        }
        for bit in lo..hi {
            self.0[bit / 64] |= 1 << (bit % 64);
        }
    }

    fn clear_range(&mut self, lo: usize, hi: usize) {
        for bit in lo..hi.min(self.0.len() * 64) {
            self.0[bit / 64] &= !(1 << (bit % 64));
        }
    }

    fn clear_below(&mut self, n: usize) {
        let whole = (n / 64).min(self.0.len());
        self.0[..whole].fill(0);
        if whole < self.0.len() && n % 64 != 0 {
            self.0[whole] &= !0u64 << (n % 64);
        }
    }

    fn and(&mut self, other: &Bits) {
        for (k, w) in self.0.iter_mut().enumerate() {
            *w &= other.word(k);
        }
    }

    /// Whether any byte from `lo` to `hi` is not set.
    fn missing(&self, lo: usize, hi: usize) -> bool {
        (lo..hi).any(|bit| self.word(bit / 64) >> (bit % 64) & 1 == 0)
    }
}

struct FrameShape {
    low: i64,
}

impl FrameShape {
    fn range(&self, offset: i64, n: i64) -> (usize, usize) {
        (
            (offset - self.low).max(0) as usize,
            (offset + n - self.low).max(0) as usize,
        )
    }

    fn below(&self, offset: i64) -> usize {
        (offset - self.low).max(0) as usize
    }
}

/// The frame offset of a memory operand based on esp or a frame pointer,
/// without an index.
fn slot(i: &Instruction, esp: Depth, ebp: Depth) -> Depth {
    if i.memory_index() != R::None || !matches!(i.memory_segment(), R::SS | R::DS | R::None) {
        return None;
    }
    let disp = signed32(i.memory_displacement64());
    if i.memory_base() == R::ESP {
        if let Some(sp) = esp {
            return Some(sp + disp);
        }
    }
    if i.memory_base() == R::EBP {
        if let Some(bp) = ebp {
            return Some(bp + disp);
        }
    }
    None
}

/// At a block's start: esp and ebp from the entry esp, the argument bytes
/// pushed since the last call, and the callee-saved registers the function has
/// written (a mask of `saved_bit`).
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
pub struct State {
    esp: Depth,
    ebp: Depth,
    args: i64,
    saved: u8,
}

fn saved_bit(r: R) -> u8 {
    match r {
        R::EBX => 1,
        R::ESI => 2,
        R::EDI => 4,
        R::EBP => 8,
        _ => 0,
    }
}

const fn scratch_bit(r: R) -> u8 {
    match r {
        R::EAX => 1,
        R::ECX => 2,
        R::EDX => 4,
        _ => 0,
    }
}

const ALL_SCRATCH: u8 = 7;

/// A write that replaces the register: not a conditional one.
fn writes(a: A) -> bool {
    matches!(a, A::Write | A::ReadWrite)
}

/// Steps through a block's instructions from `st`: `each` gets each with esp
/// and ebp before and after it. Returns the state at the end.
fn run(
    depths: &mut StackDepths,
    insns: &[Insn],
    st: State,
    mut each: impl FnMut(&Insn, Depth, Depth, Depth, Depth),
) -> State {
    let (mut esp, mut ebp, mut args, mut saved) = (st.esp, st.ebp, st.args, st.saved);
    // eax, when it holds the constant __chkstk allocates.
    let mut chkstk: Option<i64> = None;
    for (k, ins) in insns.iter().enumerate() {
        let i = &ins.i;
        let mn = ins.mn();
        let (nesp, nebp);
        let is_call = matches!(i.flow_control(), F::Call | F::IndirectCall);
        if depths.is_chkstk_call(i) {
            nesp = match (esp, chkstk) {
                (Some(sp), Some(size)) => Some(sp - size),
                _ => None,
            };
            nebp = ebp;
            args = 0;
        } else if is_call && depths.call_pops(i).is_none() {
            let caller_pops = insns.get(k + 1).is_some_and(|a| {
                a.mn() == M::Add && a.i.op0_kind() == OK::Register && a.i.op0_register() == R::ESP
            });
            nesp = esp.map(|sp| sp + if caller_pops { 0 } else { args });
            nebp = ebp;
            args = 0;
        } else {
            (nesp, nebp) = depths.step(i, esp, ebp);
            if is_call {
                args = 0;
            } else if mn == M::Push {
                if let (Some(sp), Some(nsp)) = (esp, nesp) {
                    let save = i.op0_kind() == OK::Register
                        && saved_bit(full32(i.op0_register())) & !saved != 0;
                    if !save {
                        args += sp - nsp;
                    }
                }
            }
        }
        each(ins, esp, ebp, nesp, nebp);
        let loads_size = mn == M::Mov && i.op1_kind() == OK::Immediate32;
        if loads_size && i.op0_kind() == OK::Register && i.op0_register() == R::EAX {
            chkstk = Some(i.immediate(1) as i64);
        }
        with_info(i, |info| {
            for u in info.used_registers() {
                if writes(u.access()) {
                    saved |= saved_bit(u.register());
                    if u.register() == R::EAX && !loads_size {
                        chkstk = None;
                    }
                }
            }
        });
        (esp, ebp) = (nesp, nebp);
    }
    State {
        esp,
        ebp,
        args,
        saved,
    }
}

/// The state of each block reached at one known esp (and ebp, and argument
/// count), in the order first reached, or None where a return is not at the
/// entry esp.
fn states(depths: &mut StackDepths, f: &Function) -> Option<OrdMap<u32, State>> {
    let start = State {
        esp: Some(0),
        ebp: None,
        args: 0,
        saved: 0,
    };
    let mut found: OrdMap<u32, Vec<State>> = OrdMap::new();
    found.insert(f.entry, vec![start]);
    let mut work = vec![(f.entry, start)];
    let mut seen = FxSet::default();
    while let Some((va, st)) = work.pop() {
        let Some(b) = f.block(va) else { continue };
        if !seen.insert((va, st)) {
            continue;
        }
        let end = run(depths, &b.insns, st, |_, _, _, _, _| {});
        if end.esp.is_none() {
            continue;
        }
        for s in &b.succs {
            let at = found.entry_or(*s, Vec::new);
            if at.len() < 4 && !at.contains(&end) {
                at.push(end);
                work.push((*s, end));
            }
        }
    }
    let mut out: OrdMap<u32, State> = OrdMap::new();
    for (va, ss) in found.iter() {
        let first = ss[0];
        if ss
            .iter()
            .any(|s| (s.esp, s.ebp, s.args) != (first.esp, first.ebp, first.args))
            || first.esp.is_none()
        {
            continue;
        }
        let saved = ss.iter().fold(0, |m, s| m | s.saved);
        out.insert(*va, State { saved, ..first });
    }
    // Each return and tail jump of a block at a known depth must be at the
    // entry esp, or the depths are wrong.
    for (va, st) in out.iter() {
        let b = f.block(*va).unwrap();
        if !matches!(b.kind, Kind::Ret | Kind::Tail | Kind::Tailcc) {
            continue;
        }
        let mut last_esp = None;
        run(depths, &b.insns, *st, |_, esp, _, _, _| last_esp = esp);
        if last_esp.is_some_and(|sp: i64| sp != 0) {
            return None;
        }
    }
    Some(out)
}

/// The block's state at its start: the bytes every path has written, those
/// every path has written or filled with a callee's register, and the scratch
/// registers the function has written since its last call.
#[derive(Clone, PartialEq, Debug)]
struct Written {
    written: Bits,
    filled: Bits,
    regs: u8,
}

/// The function's candidates, or None if its depths cannot be followed.
pub fn candidates(f: &Function, depths: &mut StackDepths) -> Option<Vec<Candidate>> {
    let single = states(depths, f)?;
    let mut low = single.values().map(|s| s.esp.unwrap()).min().unwrap_or(0) - 64;
    // The lowest depth reached and the addresses taken.
    let mut escaped: Vec<i64> = Vec::new();
    for (va, st) in single.iter() {
        run(
            depths,
            &f.block(*va).unwrap().insns,
            *st,
            |ins, esp, ebp, nesp, _| {
                let i = &ins.i;
                if ins.mn() == M::Lea && i.op0_kind() == OK::Register {
                    if let Some(s) = slot(i, esp, ebp) {
                        escaped.push(s);
                    }
                } else if ins.mn() == M::Mov
                    && i.op0_kind() == OK::Register
                    && i.op1_kind() == OK::Register
                    && i.op1_register() == R::ESP
                {
                    if let Some(sp) = esp {
                        escaped.push(sp);
                    }
                }
                if let Some(n) = nesp {
                    low = low.min(n - 64);
                }
            },
        );
    }
    let frame = FrameShape { low };
    let lowest_escape = escaped.iter().copied().min();

    // Forward, the bytes every path has written, those every path has written
    // or filled with a callee's register, and the scratch registers the
    // function has written since its last call (all of them at its entry: the
    // caller's values).
    let mut out: OrdMap<(u32, i64), Candidate> = OrdMap::new();
    let mut preds: FxMap<u32, Vec<u32>> = FxMap::default();
    for b in &f.blocks {
        for s in &b.succs {
            preds.entry(*s).or_default().push(b.start);
        }
    }
    let entry = Written {
        written: Bits::default(),
        filled: Bits::default(),
        regs: ALL_SCRATCH,
    };
    let mut block_out: FxMap<u32, Written> = FxMap::default();
    let mut changed = true;
    while changed {
        changed = false;
        for b in &f.blocks {
            let va = b.start;
            let state = if va == f.entry || f.resumes.contains(&va) {
                entry.clone()
            } else {
                let mut known = preds
                    .get(&va)
                    .into_iter()
                    .flatten()
                    .filter_map(|p| block_out.get(p));
                let Some(first) = known.next() else { continue };
                let mut state = first.clone();
                for w in known {
                    state.written.and(&w.written);
                    state.filled.and(&w.filled);
                    state.regs &= w.regs;
                }
                state
            };
            let res = block(
                f,
                va,
                state,
                single.get(&va).copied(),
                &frame,
                depths,
                lowest_escape,
                &mut out,
            );
            if block_out.get(&va) != Some(&res) {
                block_out.insert(va, res);
                changed = true;
            }
        }
    }
    let mut result: Vec<Candidate> = out.values().copied().collect();
    result.sort_by_key(|c| c.ip);
    Some(result)
}

#[allow(clippy::too_many_arguments)]
fn block(
    f: &Function,
    va: u32,
    state: Written,
    st: Option<State>,
    frame: &FrameShape,
    depths: &mut StackDepths,
    lowest_escape: Option<i64>,
    out: &mut OrdMap<(u32, i64), Candidate>,
) -> Written {
    let Written {
        mut written,
        mut filled,
        mut regs,
    } = state;
    let st = st.unwrap_or(State {
        esp: None,
        ebp: None,
        args: 0,
        saved: 0,
    });
    run(
        depths,
        &f.block(va).unwrap().insns,
        st,
        |ins, esp, ebp, nesp, _| {
            let i = &ins.i;
            let mn = ins.mn();
            let is_call = matches!(i.flow_control(), F::Call | F::IndirectCall);
            let (mem_reads, mem_writes) = with_info(i, |info| {
                (
                    info.used_memory().iter().any(|m| {
                        matches!(
                            m.access(),
                            A::Read | A::CondRead | A::ReadWrite | A::ReadCondWrite
                        )
                    }),
                    info.used_memory().iter().any(|m| writes(m.access())),
                )
            });
            if let Some(sp) = esp {
                let mut reads: Vec<(i64, i64)> = Vec::new();
                let transfer = mn == M::Pop && i.op0_kind() == OK::Register;
                if matches!(mn, M::Pop | M::Popad) {
                    let size = i.memory_size().size() as i64;
                    reads.push((
                        sp,
                        if mn == M::Popad {
                            32
                        } else if size != 0 {
                            size
                        } else {
                            4
                        },
                    ));
                } else if mn == M::Leave {
                    if let Some(bp) = ebp {
                        reads.push((bp, 4));
                    }
                }
                // The explicit memory operand of an instruction, not a call's
                // return address or a pop's destination.
                let explicit = !matches!(mn, M::Lea | M::Pop)
                    && !is_call
                    && (0..i.op_count()).any(|op| i.op_kind(op) == OK::Memory);
                if explicit && mem_reads {
                    if let Some(s) = slot(i, esp, ebp) {
                        reads.push((s, i.memory_size().size() as i64));
                    }
                }
                for (s, n) in reads {
                    if s >= 0 {
                        continue;
                    }
                    let (lo, hi) = frame.range(s, n.min(-s));
                    let have = if transfer { &filled } else { &written };
                    if have.missing(lo, hi) && !out.contains_key(&(ins.ip(), s)) {
                        out.insert(
                            (ins.ip(), s),
                            Candidate {
                                function: f.entry,
                                ip: ins.ip(),
                                offset: s,
                                size: n,
                                escapes: lowest_escape.is_some_and(|e| e <= s),
                            },
                        );
                    }
                }
                if let Some(nsp) = nesp {
                    if mn == M::Push {
                        let (lo, hi) = frame.range(nsp, sp - nsp);
                        let r = full32(i.op0_register());
                        if i.op0_kind() == OK::Register
                            && scratch_bit(r) != 0
                            && regs & scratch_bit(r) == 0
                        {
                            written.clear_range(lo, hi);
                        } else {
                            written.set_range(lo, hi);
                        }
                        filled.set_range(lo, hi);
                    } else if matches!(mn, M::Pushad | M::Pushfd | M::Pushf | M::Enter) {
                        let (lo, hi) = frame.range(nsp, sp - nsp);
                        written.set_range(lo, hi);
                        filled.set_range(lo, hi);
                    } else if (explicit || (mn == M::Pop && i.op0_kind() == OK::Memory))
                        && mem_writes
                    {
                        if let Some(s) = slot(i, if mn == M::Pop { nesp } else { esp }, ebp) {
                            let (lo, hi) = frame.range(s, i.memory_size().size() as i64);
                            written.set_range(lo, hi);
                            filled.set_range(lo, hi);
                        }
                    }
                }
            }
            if is_call {
                regs = 0;
            } else {
                with_info(i, |info| {
                    for u in info.used_registers() {
                        if writes(u.access()) {
                            regs |= scratch_bit(u.register());
                        }
                    }
                });
            }
            if let Some(nsp) = nesp {
                // What is below esp is dead (a callee's, after a call).
                let dead = frame.below(nsp);
                written.clear_below(dead);
                filled.clear_below(dead);
            }
        },
    );
    Written {
        written,
        filled,
        regs,
    }
}

/// Where the stack arguments that the function addresses end, from its entry
/// esp (4 for none): through esp in the blocks whose depths the walk follows,
/// and through ebp in a function that starts `push ebp; mov ebp, esp`, which
/// keeps ebp 4 below its entry esp. None if neither applies.
pub fn arguments_end(f: &Function, depths: &mut StackDepths) -> Option<i64> {
    let single = states(depths, f);
    let entry = &f.block(f.entry).unwrap().insns;
    let ebp_frame = entry.len() > 1
        && entry[0].mn() == M::Push
        && entry[0].i.op0_kind() == OK::Register
        && entry[0].i.op0_register() == R::EBP
        && entry[1].mn() == M::Mov
        && entry[1].i.op0_kind() == OK::Register
        && entry[1].i.op0_register() == R::EBP
        && entry[1].i.op1_kind() == OK::Register
        && entry[1].i.op1_register() == R::ESP;
    if single.is_none() && !ebp_frame {
        return None;
    }
    let mut end = 4;
    let mut note = |i: &Instruction, s: Depth| {
        if let Some(s) = s.filter(|s| *s >= 4) {
            let size = i.memory_size().size() as i64;
            end = end.max(s + if size != 0 { size } else { 4 });
        }
    };
    let has_memory = |i: &Instruction| (0..i.op_count()).any(|k| i.op_kind(k) == OK::Memory);
    if let Some(single) = &single {
        for (va, st) in single.iter() {
            run(
                depths,
                &f.block(*va).unwrap().insns,
                *st,
                |ins, esp, ebp, _, _| {
                    if has_memory(&ins.i) {
                        note(&ins.i, slot(&ins.i, esp, ebp));
                    }
                },
            );
        }
    }
    if ebp_frame {
        for ins in f.insns() {
            if has_memory(&ins.i) {
                note(&ins.i, slot(&ins.i, None, Some(-4)));
            }
        }
    }
    Some(end)
}

/// The callee-saved registers (bits of `saved_bit`) whose values at a
/// function's entry it may save where later code reads them, as the call log's
/// stubs of it note them: in the bytes of its frame that `kept` lists (offsets
/// from its entry esp: the bytes the stack audit found read, of hand-written
/// and recompiled functions alike, which the tester compares), anywhere in the
/// frame of one that `kept` lacks, or in its callees', where it calls them with
/// the value still there. Calls through pointers are not followed: their code
/// is not known (the allocator's new handler, which runs only when memory runs
/// out, a virtual method; tools/tester/README.md has why that is harmless). Nor are
/// calls of `ends`, which end the process, after which nothing reads a frame. A
/// save at a depth the walk cannot follow counts wherever it may be.
pub struct Exposure<'a> {
    prog: &'a Program,
    kept: FxMap<u32, FxSet<i64>>,
    ends: FxSet<u32>,
    depths: StackDepths<'a>,
    /// Per function: what it saves itself, and its direct calls and tail jumps
    /// as (target, the registers that still hold their entry values there).
    own: FxMap<u32, (u8, Vec<(u32, u8)>)>,
    of: FxMap<u32, u8>,
}

impl<'a> Exposure<'a> {
    pub const ALL: u8 = 15;
    /// The registers by name, in the bits' order.
    pub const NAMES: [&'static str; 4] = ["ebx", "esi", "edi", "ebp"];

    pub fn new(prog: &'a Program, kept: FxMap<u32, FxSet<i64>>, ends: FxSet<u32>) -> Self {
        Exposure {
            prog,
            kept,
            ends,
            depths: StackDepths::new(prog),
            own: FxMap::default(),
            of: FxMap::default(),
        }
    }

    fn scan(&mut self, va: u32) -> (u8, Vec<(u32, u8)>) {
        if let Some(r) = self.own.get(&va) {
            return r.clone();
        }
        let f = &self.prog.functions[&va];
        let kept = self.kept.get(&va);
        let single = states(&mut self.depths, f);
        let (mut own, mut calls) = (0u8, Vec::new());
        // The registers that may still hold their values at the entry, at
        // each block's start (any path).
        let mut pristine: FxMap<u32, u8> = FxMap::default();
        pristine.insert(f.entry, Self::ALL);
        let mut work = vec![f.entry];
        while let Some(b_va) = work.pop() {
            let Some(b) = f.block(b_va) else { continue };
            let mut p = pristine[&b_va];
            let ends = &self.ends;
            let mut step = |ins: &Insn, esp: Depth, ebp: Depth, nesp: Depth| {
                let i = &ins.i;
                let mut saved: Option<(R, Depth)> = None;
                // A save at an unknown slot (at None) may be anywhere.
                if ins.mn() == M::Push
                    && i.op0_kind() == OK::Register
                    && saved_bit(i.op0_register()) != 0
                {
                    saved = Some((i.op0_register(), nesp));
                } else if ins.mn() == M::Mov
                    && i.op0_kind() == OK::Memory
                    && i.op1_kind() == OK::Register
                    && saved_bit(i.op1_register()) != 0
                    && matches!(i.memory_base(), R::ESP | R::EBP)
                {
                    saved = Some((i.op1_register(), slot(i, esp, ebp)));
                }
                if let Some((r, at)) = saved {
                    let listed = kept.is_none_or(|k| {
                        !k.is_empty() && at.is_none_or(|at| (at..at + 4).any(|o| k.contains(&o)))
                    });
                    if p & saved_bit(r) != 0 && listed {
                        own |= saved_bit(r);
                    }
                }
                if i.flow_control() == F::Call
                    && i.op0_kind() == OK::NearBranch32
                    && !ends.contains(&(i.near_branch_target() as u32))
                {
                    calls.push((i.near_branch_target() as u32, p));
                }
                with_info(i, |info| {
                    for u in info.used_registers() {
                        if writes(u.access()) && saved_bit(full32(u.register())) != 0 {
                            p &= !saved_bit(full32(u.register()));
                        }
                    }
                });
            };
            match single.as_ref().and_then(|s| s.get(&b_va)) {
                Some(st) => {
                    run(&mut self.depths, &b.insns, *st, |ins, esp, ebp, nesp, _| {
                        step(ins, esp, ebp, nesp)
                    });
                }
                None => b.insns.iter().for_each(|ins| step(ins, None, None, None)),
            }
            if b.tails() {
                calls.push((b.target.unwrap(), p));
            }
            for s in &b.succs {
                let known = pristine.get(s).copied();
                if known.is_none_or(|k| k | p != k) {
                    pristine.insert(*s, known.unwrap_or(0) | p);
                    work.push(*s);
                }
            }
        }
        self.own.insert(va, (own, calls.clone()));
        (own, calls)
    }

    /// The registers of a mask of the bits, in their order.
    pub fn names(registers: u8) -> Vec<&'static str> {
        Self::NAMES
            .iter()
            .enumerate()
            .filter(|(k, _)| registers >> k & 1 != 0)
            .map(|(_, n)| *n)
            .collect()
    }

    /// Whether later code reads a frame of `va` or of a function it calls (as
    /// `of` follows them): one whose bytes `kept` lists, or one it lacks. Where
    /// it does, where `va` is called matters.
    pub fn reaches(&mut self, va: u32) -> bool {
        let (mut seen, mut work) = (FxSet::default(), vec![va]);
        while let Some(f) = work.pop() {
            if !self.prog.functions.contains_key(&f) || !seen.insert(f) {
                continue;
            }
            if self.kept.get(&f).is_none_or(|k| !k.is_empty()) {
                return true;
            }
            work.extend(self.scan(f).1.iter().map(|(t, _)| *t));
        }
        false
    }

    /// The registers of `va`, computed with those of everything it calls, to a
    /// fixed point over recursion.
    pub fn of(&mut self, va: u32) -> u8 {
        let (mut reached, mut work): (Vec<u32>, Vec<u32>) = (Vec::new(), vec![va]);
        while let Some(f) = work.pop() {
            if self.of.contains_key(&f)
                || reached.contains(&f)
                || !self.prog.functions.contains_key(&f)
            {
                continue;
            }
            reached.push(f);
            work.extend(self.scan(f).1.iter().map(|(t, _)| *t));
        }
        for f in &reached {
            let own = self.scan(*f).0;
            self.of.insert(*f, own);
        }
        let mut changed = true;
        while changed {
            changed = false;
            for f in &reached {
                let (own, calls) = self.scan(*f);
                let mut e = own;
                for (t, p) in calls {
                    e |= p & self.of.get(&t).copied().unwrap_or(0);
                }
                if e != self.of[f] {
                    self.of.insert(*f, e);
                    changed = true;
                }
            }
        }
        self.of.get(&va).copied().unwrap_or(0)
    }
}

/// Every function's candidates, and the functions whose depths cannot be followed.
pub fn all_candidates(prog: &Program) -> (Vec<Candidate>, Vec<u32>) {
    let mut depths = StackDepths::new(prog);
    let (mut out, mut unfollowed) = (Vec::new(), Vec::new());
    for va in prog.sorted_entries() {
        match candidates(&prog.functions[&va], &mut depths) {
            Some(c) => out.extend(c),
            None => unfollowed.push(va),
        }
    }
    (out, unfollowed)
}
