//! Function discovery and per-function control-flow graphs.
//!
//! Every function is decoded independently by recursive descent from its entry.
//! Code shared between functions (a jump into another function's body that is
//! not that function's entry) is simply duplicated into each function that
//! reaches it; a jump to another function's *entry* is a tail call.
//!
//! Entries come from the Ghidra metadata, the PE entry point and exports, and
//! direct call targets in those functions. A scan of data and immediates for
//! code pointers adds more entries (callbacks, vtable slots, handler tables);
//! those only become functions for indirect calls, and never split another
//! function's CFG.
//!
//! Some code is entered only by non-local jumps into a running function (resume
//! points): the return address of a setjmp call, which longjmp jumps to, and the
//! __except blocks and C++ catch continuations that MSVC's exception handling
//! jumps to. They are decoded as part of their function, which the runtime can
//! resume there (rc::run_resumable), and are never functions of their own.

use crate::bail;
use crate::metadata::Metadata;
use crate::pe::{Image, Import};
use crate::util::{FxMap, FxSet, OrdMap, Res, open_addressing_order};
use iced_x86::{
    Decoder, DecoderOptions, FlowControl as F, Instruction, InstructionInfoFactory, Mnemonic,
    OpAccess, OpKind, Register as R,
};
use rayon::prelude::*;
use std::cell::RefCell;
use std::sync::OnceLock;

pub const NORETURN_IMPORTS: [&str; 4] = ["ExitProcess", "ExitThread", "FatalAppExitA", "FatalExit"];
/// Functions whose return address longjmp can jump to (named in the metadata).
pub const SETJMP_NAMES: [&str; 4] = ["__setjmp3", "_setjmp3", "__setjmp", "_setjmp"];
/// FuncInfo signatures of MSVC's C++ exception handling.
pub const FUNCINFO_MAGIC: [u32; 3] = [0x19930520, 0x19930521, 0x19930522];

/// iced's name of a mnemonic, in lower case.
pub fn mnemonic_name(m: Mnemonic) -> &'static str {
    static NAMES: OnceLock<Vec<&'static str>> = OnceLock::new();
    NAMES.get_or_init(|| {
        Mnemonic::values()
            .map(|v| &*Box::leak(format!("{v:?}").to_lowercase().into_boxed_str()))
            .collect()
    })[m as usize]
}

/// iced's name of a register, in lower case.
pub fn register_name(r: R) -> &'static str {
    static NAMES: OnceLock<Vec<&'static str>> = OnceLock::new();
    NAMES.get_or_init(|| {
        R::values()
            .map(|v| &*Box::leak(format!("{v:?}").to_lowercase().into_boxed_str()))
            .collect()
    })[r as usize]
}

/// Runs `f` on iced's register and memory uses of `i`. The factory's buffers
/// are kept per thread: the analyses ask for every instruction.
pub fn with_info<T>(i: &Instruction, f: impl FnOnce(&iced_x86::InstructionInfo) -> T) -> T {
    thread_local! {
        static FACTORY: RefCell<InstructionInfoFactory> = RefCell::new(InstructionInfoFactory::new());
    }
    FACTORY.with(|factory| f(factory.borrow_mut().info(i)))
}

pub fn is_write_access(a: OpAccess) -> bool {
    matches!(
        a,
        OpAccess::Write | OpAccess::ReadWrite | OpAccess::CondWrite | OpAccess::ReadCondWrite
    )
}

pub fn full32(r: R) -> R {
    r.full_register32()
}

#[derive(Clone, Copy)]
pub struct Insn {
    pub i: Instruction,
}

impl Insn {
    pub fn ip(&self) -> u32 {
        self.i.ip32()
    }

    #[allow(clippy::len_without_is_empty)]
    pub fn len(&self) -> u32 {
        self.i.len() as u32
    }

    pub fn next(&self) -> u32 {
        self.i.ip32().wrapping_add(self.len())
    }

    pub fn mn(&self) -> Mnemonic {
        self.i.mnemonic()
    }

    pub fn mn_name(&self) -> &'static str {
        mnemonic_name(self.i.mnemonic())
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Kind {
    Fall,
    Jmp,
    Jcc,
    Tail,
    Tailcc,
    Trapcc,
    Jmpi,
    Ret,
    Trap,
    Noret,
}

impl Kind {
    /// Its place in `civ3_gen::program`'s table of kinds.
    pub fn index(self) -> u32 {
        self as u32
    }
}

#[derive(Clone, Debug)]
pub struct Block {
    pub start: u32,
    pub insns: Vec<Insn>,
    pub kind: Kind,
    /// Internal successors.
    pub succs: Vec<u32>,
    /// A tail call's or branch's target.
    pub target: Option<u32>,
    /// A computed jump's resolved targets, all of them.
    pub switch: Option<Vec<u32>>,
}

impl Block {
    pub fn last(&self) -> &Insn {
        self.insns.last().unwrap()
    }

    /// Whether it ends in a tail jump: its `target` is then a function's entry.
    pub fn tails(&self) -> bool {
        matches!(self.kind, Kind::Tail | Kind::Tailcc)
    }

    fn new(start: u32) -> Block {
        Block {
            start,
            insns: Vec::new(),
            kind: Kind::Fall,
            succs: Vec::new(),
            target: None,
            switch: None,
        }
    }
}

impl std::fmt::Debug for Insn {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        write!(f, "{:08x} {}", self.ip(), self.i)
    }
}

#[derive(Clone, Debug)]
pub struct Function {
    pub entry: u32,
    pub name: String,
    /// In address order.
    pub blocks: Vec<Block>,
    /// Direct call targets in the code, in the order they were found.
    pub calls: Vec<u32>,
    pub trap_reasons: Vec<String>,
    /// Resume points (see the module's docs), sorted.
    pub resumes: Vec<u32>,
    /// The resume points that only exception dispatch enters (__except blocks
    /// and catch continuations, not setjmp returns), and the filters of the
    /// function's scope table, which only _except_handler3 calls; both sorted.
    pub eh_resumes: Vec<u32>,
    pub eh_filters: Vec<u32>,
}

impl Function {
    pub fn block_index(&self, va: u32) -> Option<usize> {
        self.blocks.binary_search_by_key(&va, |b| b.start).ok()
    }

    pub fn block(&self, va: u32) -> Option<&Block> {
        self.block_index(va).map(|k| &self.blocks[k])
    }

    pub fn has_block(&self, va: u32) -> bool {
        self.block_index(va).is_some()
    }

    pub fn insns(&self) -> impl Iterator<Item = &Insn> {
        self.blocks.iter().flat_map(|b| b.insns.iter())
    }

    /// The blocks from which no path leaves the function (a `jmp $`, or a loop with no exit): only
    /// a call that does not return or a non-local jump gets out of them.
    pub fn endless(&self) -> FxSet<u32> {
        let leaves = |b: &Block| {
            !matches!(b.kind, Kind::Fall | Kind::Jmp | Kind::Jcc) || b.succs.iter().any(|s| !self.has_block(*s))
        };
        let mut preds: FxMap<u32, Vec<u32>> = FxMap::default();
        for b in &self.blocks {
            for s in &b.succs {
                preds.entry(*s).or_default().push(b.start);
            }
        }
        let mut out: FxSet<u32> = self.blocks.iter().map(|b| b.start).collect();
        let mut todo: Vec<u32> = self.blocks.iter().filter(|b| leaves(b)).map(|b| b.start).collect();
        while let Some(va) = todo.pop() {
            if out.remove(&va) {
                todo.extend(preds.get(&va).into_iter().flatten());
            }
        }
        out
    }
}

/// A table of a code section's instructions, decoded at every byte: the CFGs
/// read it from every thread, and every byte costs less than a look-up.
struct CodeTable {
    va: u32,
    end: u64,
    insns: Vec<Insn>,
}

fn decode_table(img: &Image, va: u32, vsize: u32) -> CodeTable {
    let data = img.read(va as u64, vsize as u64);
    let insns = (0..data.len())
        .into_par_iter()
        .map_init(
            || Decoder::with_ip(32, data, va as u64, DecoderOptions::NONE),
            |dec, off| {
                dec.set_position(off).unwrap();
                dec.set_ip(va as u64 + off as u64);
                let i = dec.decode();
                // Past the end, as the original's bytes end there.
                if off + i.len() > data.len() {
                    Insn {
                        i: Instruction::default(),
                    }
                } else {
                    Insn { i }
                }
            },
        )
        .collect();
    CodeTable {
        va,
        end: va as u64 + vsize as u64,
        insns,
    }
}

/// A bug in passing flags between functions, planted by the self-check to see
/// its flag-passing tests catch it: the game's build never sets one.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub enum FlagBug {
    #[default]
    None,
    /// Tail jumps do not publish the flags their target reads on entry.
    TailsKeepFlags,
    /// Only conditional tail jumps do not.
    ConditionalTailsKeepFlags,
    /// Flag returns are not passed on to tail-jump targets.
    ReturnsStopAtTails,
    /// Calls take no flags to their callee.
    CallsReadNoFlags,
}

pub struct Program {
    pub img: Image,
    tables: Vec<CodeTable>,
    /// Import slot -> its index in `img.imports`.
    pub iat: FxMap<u32, usize>,
    pub names: OrdMap<u32, String>,
    pub entries: FxSet<u32>,
    pub noreturn: FxSet<u32>,
    pub switch: FxMap<u32, Vec<u32>>,
    pub functions: FxMap<u32, Function>,
    /// The functions in the order they were first built.
    pub order: Vec<u32>,
    pub warnings: Vec<String>,
    /// Entries known only from the code-pointer scan, and every address the
    /// scan found (code reachable through call_indirect).
    pub scanned: FxSet<u32>,
    pub code_pointers: FxSet<u32>,
    /// Flags passed across calls, see emit::analyze_flags.
    pub flag_call_sites: FxSet<u32>,
    pub flag_return_funcs: FxSet<u32>,
    pub flag_bug: FlagBug,
    pub flag_entry_funcs: FxMap<u32, u8>,
    /// Returns through a stack slot other than the one the caller's call
    /// wrote, as (function, ret address), and the functions such a return can
    /// leave, see emit::analyze_returns. Functions share code, so the address
    /// alone does not say.
    pub far_rets: FxSet<(u32, u32)>,
    pub return_frames: FxSet<u32>,
    scope_tables: OnceLock<Vec<u32>>,
}

/// What a built function asked of the entries and got `false` for: a later
/// entry among these means that it must be built again.
#[derive(Default)]
struct Queries(Vec<u32>);

#[derive(Clone)]
enum Branch {
    Trap,
    Noret,
    Ret,
    Tail(u32),
    Jmp(u32),
    Tailcc(u32),
    Trapcc(u32),
    Jcc(u32),
    Jmpi(Option<Vec<u32>>),
}

/// A 32-bit register or memory operand, as resolve_switch follows the index.
#[derive(Clone, Copy, PartialEq, Eq)]
enum Location {
    Reg(R),
    Mem(R, R, u32, u64),
}

fn location(i: &Instruction, k: u32) -> Option<Location> {
    let kind = i.op_kind(k);
    if kind == OpKind::Register && i.op_register(k).size() == 4 {
        return Some(Location::Reg(i.op_register(k)));
    }
    if kind == OpKind::Memory && i.memory_size().size() == 4 {
        return Some(Location::Mem(
            i.memory_base(),
            i.memory_index(),
            i.memory_index_scale(),
            i.memory_displacement64(),
        ));
    }
    None
}

fn printable(b: &[u8]) -> bool {
    b.iter().all(|c| (0x20..0x7F).contains(c))
}

/// UTF-16 text of printable ASCII, whose pairs of units can look like code
/// addresses: L"me" is 0x0065006D.
fn wide_printable(b: &[u8]) -> bool {
    b.len() >= 4
        && (0..b.len() - 1)
            .step_by(2)
            .all(|k| (0x20..0x7F).contains(&b[k]) && b[k + 1] == 0)
}

/// `push -1; push scopetable; push handler; mov eax, fs:[0]`, the prologue of
/// an _except_handler3 frame: `f` gets each one's two pushed dwords.
pub fn seh_prologues(data: &[u8], mut f: impl FnMut(u32, u32)) {
    const SIZE: usize = 18;
    let mut k = 0;
    while k + SIZE <= data.len() {
        let p = &data[k..k + SIZE];
        if p[..3] == [0x6A, 0xFF, 0x68] && p[7] == 0x68 && p[12..] == [0x64, 0xA1, 0, 0, 0, 0] {
            f(
                u32::from_le_bytes(p[3..7].try_into().unwrap()),
                u32::from_le_bytes(p[8..12].try_into().unwrap()),
            );
            k += SIZE;
        } else {
            k += 1;
        }
    }
}

fn is_push_imm(i: &Instruction) -> bool {
    i.mnemonic() == Mnemonic::Push && i.op0_kind() == OpKind::Immediate32
}

fn loads_fs0(i: &Instruction) -> bool {
    i.mnemonic() == Mnemonic::Mov
        && i.op0_kind() == OpKind::Register
        && i.op0_register() == R::EAX
        && i.op1_kind() == OpKind::Memory
        && i.memory_segment() == R::FS
        && i.memory_base() == R::None
        && i.memory_index() == R::None
        && i.memory_displacement64() == 0
}

impl Program {
    pub fn new(img: Image, metadata: &Metadata) -> Res<Program> {
        let tables: Vec<CodeTable> = img
            .code_sections()
            .map(|s| (s.va, s.vsize))
            .collect::<Vec<_>>()
            .into_iter()
            .map(|(va, n)| decode_table(&img, va, n))
            .collect();
        let mut iat = FxMap::default();
        for (k, imp) in img.imports.iter().enumerate() {
            iat.insert(imp.iat, k);
        }
        let mut prog = Program {
            img,
            tables,
            iat,
            names: OrdMap::new(),
            entries: FxSet::default(),
            noreturn: FxSet::default(),
            switch: FxMap::default(),
            functions: FxMap::default(),
            order: Vec::new(),
            warnings: Vec::new(),
            scanned: FxSet::default(),
            code_pointers: FxSet::default(),
            flag_call_sites: FxSet::default(),
            flag_return_funcs: FxSet::default(),
            flag_bug: FlagBug::None,
            flag_entry_funcs: FxMap::default(),
            far_rets: FxSet::default(),
            return_frames: FxSet::default(),
            scope_tables: OnceLock::new(),
        };
        prog.seed(metadata)?;
        Ok(prog)
    }

    pub fn import_at(&self, slot: u64) -> Option<&Import> {
        u32::try_from(slot)
            .ok()
            .and_then(|s| self.iat.get(&s))
            .map(|k| &self.img.imports[*k])
    }

    /// The functions in the order they were first built.
    pub fn funcs(&self) -> impl Iterator<Item = &Function> {
        self.order.iter().map(|va| &self.functions[va])
    }

    /// The entries of the functions, sorted.
    pub fn sorted_entries(&self) -> Vec<u32> {
        let mut v: Vec<u32> = self.functions.keys().copied().collect();
        v.sort_unstable();
        v
    }

    pub fn decode(&self, va: u64) -> Option<&Insn> {
        for t in &self.tables {
            if t.va as u64 <= va && va < t.end {
                let off = (va - t.va as u64) as usize;
                return t
                    .insns
                    .get(off)
                    .filter(|ins| ins.i.code() != iced_x86::Code::INVALID);
            }
        }
        None
    }

    fn seed(&mut self, metadata: &Metadata) -> Res<()> {
        self.add_entry(self.img.entry, Some("entry"));
        let exports = self.img.exports.clone();
        for (name, va) in &exports {
            if self.img.is_code(*va as u64) {
                self.add_entry(*va, Some(name));
            }
        }
        for f in &metadata.functions {
            if !self.img.is_code(f.entry as u64) {
                bail!(
                    "metadata function entry {:08x} is not in a code section",
                    f.entry
                );
            }
            self.add_entry(f.entry, f.name.as_deref());
            if f.noreturn {
                self.noreturn.insert(f.entry);
            }
        }
        for c in &metadata.computed {
            let mut targets = Vec::new();
            for &t in &c.targets {
                if self.img.is_code(t as u64) {
                    targets.push(t);
                } else if !self.jumps_through(c.at, t) {
                    bail!(
                        "metadata jump target {t:08x} at {:08x} is neither code nor the jump's pointer",
                        c.at
                    );
                }
            }
            if !targets.is_empty() {
                self.switch.insert(c.at, targets);
            }
        }
        Ok(())
    }

    /// `jmp [slot]`: Ghidra lists the pointer as the target of an import thunk
    /// (an IAT slot) and of jumps through a function pointer the game fills in
    /// itself (the exe's GetProcAddress results).
    fn jumps_through(&self, at: u32, slot: u32) -> bool {
        self.decode(at as u64).is_some_and(|ins| {
            ins.i.op0_kind() == OpKind::Memory
                && ins.i.memory_base() == R::None
                && ins.i.memory_index() == R::None
                && ins.i.memory_displacement64() == slot as u64
        })
    }

    pub fn add_entry(&mut self, va: u32, name: Option<&str>) -> bool {
        if let Some(name) = name.filter(|n| !n.is_empty()) {
            let replace = self
                .names
                .get(&va)
                .is_none_or(|n| n.starts_with("FUN_") || n.starts_with("sub_"));
            if replace {
                self.names.insert(va, name.to_string());
            }
        }
        self.entries.insert(va)
    }

    pub fn is_import_slot(&self, va: u64) -> bool {
        u32::try_from(va).is_ok_and(|v| self.iat.contains_key(&v))
    }

    /// A branch to this address is a tail call (to another function).
    pub fn is_boundary(&self, va: u32) -> bool {
        self.entries.contains(&va) && !self.scanned.contains(&va)
    }

    pub fn call_target_is_noreturn(&self, ins: &Insn) -> bool {
        let i = &ins.i;
        if i.op0_kind() == OpKind::NearBranch32 {
            return u32::try_from(i.near_branch_target()).is_ok_and(|t| self.noreturn.contains(&t));
        }
        if i.op0_kind() == OpKind::Memory
            && i.memory_base() == R::None
            && i.memory_index() == R::None
        {
            return self
                .import_at(i.memory_displacement64())
                .is_some_and(|imp| NORETURN_IMPORTS.contains(&imp.name.as_str()));
        }
        false
    }

    /// The function's CFG against the entries known now, recording its
    /// warnings in the program as discovery does. Discovery builds functions
    /// more than once, and a warning is kept once.
    pub fn build_function(&mut self, entry: u32) -> Res<Function> {
        let (f, warnings) = self.build(entry)?;
        self.commit_warnings(warnings);
        Ok(f)
    }

    /// The function's CFG and the warnings it gives, leaving the program as it is.
    pub fn build(&self, entry: u32) -> Res<(Function, Vec<String>)> {
        let mut warnings = Vec::new();
        let f = self.build_inner(entry, &mut warnings, &mut Queries::default())?;
        Ok((f, warnings))
    }

    fn commit_warnings(&mut self, warnings: Vec<String>) {
        for w in warnings {
            if !self.warnings.contains(&w) {
                self.warnings.push(w);
            }
        }
    }

    fn build_inner(
        &self,
        entry: u32,
        warns: &mut Vec<String>,
        queries: &mut Queries,
    ) -> Res<Function> {
        let code = |va: u32| self.img.is_code(va as u64);
        let boundary = |t: u32, queries: &mut Queries| {
            let b = self.is_boundary(t);
            if !b {
                queries.0.push(t);
            }
            b
        };
        // The instructions in the order they were found: where two end at
        // one place, the later is what a switch's search walks back through.
        let mut insns: FxMap<u32, Insn> = FxMap::default();
        let mut found: Vec<u32> = Vec::new();
        let mut leaders: FxSet<u32> = FxSet::default();
        leaders.insert(entry);
        let mut branches: OrdMap<u32, Branch> = OrdMap::new();
        let mut calls: Vec<u32> = Vec::new();
        let mut called: FxSet<u32> = FxSet::default();
        let mut traps: Vec<String> = Vec::new();
        // From the last resolution, which saw all the code.
        let mut switch_warnings: Vec<String> = Vec::new();
        let (eh_resumes, eh_filters) = self.eh_resumes(entry, warns, queries)?;
        let mut resumes: FxSet<u32> = eh_resumes.iter().copied().collect();
        leaders.extend(resumes.iter().copied());
        let mut work: Vec<u32> = vec![entry];
        let mut sorted_resumes: Vec<u32> = resumes.iter().copied().collect();
        sorted_resumes.sort_unstable();
        work.extend(sorted_resumes);
        let mut seen: FxSet<u32> = FxSet::default();
        while let Some(mut va) = work.pop() {
            loop {
                if !seen.insert(va) {
                    leaders.insert(va);
                    break;
                }
                let Some(ins) = self.decode(va as u64) else {
                    branches.insert(va, Branch::Trap);
                    traps.push(format!("undecodable at {va:08x}"));
                    // Represent the failure as a block containing nothing.
                    break;
                };
                insns.insert(va, *ins);
                found.push(va);
                let i = &ins.i;
                match i.flow_control() {
                    F::Next => {
                        va = ins.next();
                        continue;
                    }
                    F::Call => {
                        if i.op0_kind() == OpKind::NearBranch32 {
                            let t = i.near_branch_target() as u32;
                            if code(t) && called.insert(t) {
                                calls.push(t);
                            }
                            if self
                                .names
                                .get(&t)
                                .is_some_and(|n| SETJMP_NAMES.contains(&n.as_str()))
                            {
                                resumes.insert(ins.next());
                                leaders.insert(ins.next());
                            }
                        }
                        if self.call_target_is_noreturn(ins) {
                            branches.insert(va, Branch::Noret);
                            break;
                        }
                        va = ins.next();
                        continue;
                    }
                    F::IndirectCall => {
                        if self.call_target_is_noreturn(ins) {
                            branches.insert(va, Branch::Noret);
                            break;
                        }
                        va = ins.next();
                        continue;
                    }
                    F::Return => {
                        if ins.mn() == Mnemonic::Ret {
                            branches.insert(va, Branch::Ret);
                        } else {
                            // retf/iret: never in well-formed 32-bit user code.
                            branches.insert(va, Branch::Trap);
                            traps.push(format!("{} at {va:08x}", ins.mn_name()));
                        }
                        break;
                    }
                    F::UnconditionalBranch => {
                        let t = i.near_branch_target() as u32;
                        if t != entry && boundary(t, queries) {
                            branches.insert(va, Branch::Tail(t));
                            break;
                        }
                        if !code(t) {
                            branches.insert(va, Branch::Trap);
                            traps.push(format!("jmp outside code at {va:08x}"));
                            break;
                        }
                        branches.insert(va, Branch::Jmp(t));
                        leaders.insert(t);
                        va = t;
                        continue;
                    }
                    F::ConditionalBranch => {
                        // jcc, loop*, jecxz
                        let t = i.near_branch_target() as u32;
                        leaders.insert(ins.next());
                        if t != entry && boundary(t, queries) {
                            branches.insert(va, Branch::Tailcc(t));
                        } else if !code(t) {
                            branches.insert(va, Branch::Trapcc(t));
                            traps.push(format!("jcc outside code at {va:08x}"));
                        } else {
                            branches.insert(va, Branch::Jcc(t));
                            leaders.insert(t);
                            work.push(t);
                        }
                        va = ins.next();
                        continue;
                    }
                    F::IndirectBranch => {
                        // Resolved once the worklist is empty.
                        branches.insert(va, Branch::Jmpi(None));
                        break;
                    }
                    _ => {
                        // INTERRUPT (int3/int n), EXCEPTION (ud2/invalid), far branches...
                        branches.insert(va, Branch::Trap);
                        traps.push(format!("{} at {va:08x}", ins.mn_name()));
                        break;
                    }
                }
            }
            if work.is_empty() {
                switch_warnings = self.resolve_switches(
                    entry,
                    &resumes,
                    &insns,
                    &found,
                    &mut leaders,
                    &mut branches,
                    &mut work,
                    queries,
                );
            }
        }

        warns.append(&mut switch_warnings);

        // Instructions following a terminator start a new block.
        for va in branches.keys() {
            if let Some(ins) = insns.get(va) {
                leaders.insert(ins.next());
            }
        }

        let mut starts: Vec<u32> = leaders.iter().copied().collect();
        starts.sort_unstable();
        let mut blocks: Vec<Block> = Vec::with_capacity(starts.len());
        for &start in &starts {
            if !insns.contains_key(&start) {
                if branches.contains_key(&start) {
                    // An undecodable target.
                    let mut b = Block::new(start);
                    b.kind = Kind::Trap;
                    blocks.push(b);
                }
                continue;
            }
            let mut b = Block::new(start);
            let mut va = start;
            loop {
                let ins = insns[&va];
                b.insns.push(ins);
                if let Some(branch) = branches.get(&va) {
                    match branch {
                        Branch::Jmp(t) => {
                            b.kind = Kind::Jmp;
                            b.succs = vec![*t];
                        }
                        Branch::Jcc(t) => {
                            b.kind = Kind::Jcc;
                            b.succs = vec![*t, ins.next()];
                            b.target = Some(*t);
                        }
                        Branch::Tailcc(t) => {
                            b.kind = Kind::Tailcc;
                            b.succs = vec![ins.next()];
                            b.target = Some(*t);
                        }
                        Branch::Trapcc(t) => {
                            b.kind = Kind::Trapcc;
                            b.succs = vec![ins.next()];
                            b.target = Some(*t);
                        }
                        Branch::Tail(t) => {
                            b.kind = Kind::Tail;
                            b.target = Some(*t);
                        }
                        Branch::Jmpi(arg) => {
                            b.kind = Kind::Jmpi;
                            b.switch = arg.clone();
                            if let Some(arg) = arg {
                                b.succs = unique(arg)
                                    .into_iter()
                                    .filter(|t| insns.contains_key(t) || leaders.contains(t))
                                    .collect();
                            }
                        }
                        Branch::Ret => b.kind = Kind::Ret,
                        Branch::Trap => b.kind = Kind::Trap,
                        Branch::Noret => b.kind = Kind::Noret,
                    }
                    break;
                }
                let next = ins.next();
                if leaders.contains(&next) || !insns.contains_key(&next) {
                    if insns.contains_key(&next) {
                        b.kind = Kind::Fall;
                        b.succs = vec![next];
                    } else {
                        b.kind = Kind::Trap;
                        traps.push(format!("falls off decoded code at {next:08x}"));
                    }
                    break;
                }
                va = next;
            }
            blocks.push(b);
        }

        let mut resumes: Vec<u32> = resumes
            .into_iter()
            .filter(|r| insns.contains_key(r))
            .collect();
        resumes.sort_unstable();
        let mut eh: Vec<u32> = eh_resumes
            .into_iter()
            .filter(|r| insns.contains_key(r))
            .collect();
        eh.sort_unstable();
        let mut filters = eh_filters;
        filters.sort_unstable();
        filters.dedup();
        Ok(Function {
            entry,
            name: self
                .names
                .get(&entry)
                .cloned()
                .unwrap_or_else(|| format!("sub_{entry:08x}")),
            blocks,
            calls,
            trap_reasons: traps,
            resumes,
            eh_resumes: eh,
            eh_filters: filters,
        })
    }

    fn code_at(&self, va: u64) -> bool {
        self.img.is_code(va) && self.decode(va).is_some()
    }

    /// Whether a function starts with `push ebp; mov ebp, esp`.
    pub fn has_frame_pointer(&self, entry: u32) -> bool {
        let Some(a) = self.decode(entry as u64) else {
            return false;
        };
        let Some(b) = self.decode(a.next() as u64) else {
            return false;
        };
        a.mn() == Mnemonic::Push
            && a.i.op0_kind() == OpKind::Register
            && a.i.op0_register() == R::EBP
            && b.mn() == Mnemonic::Mov
            && b.i.op0_kind() == OpKind::Register
            && b.i.op0_register() == R::EBP
            && b.i.op1_kind() == OpKind::Register
            && b.i.op1_register() == R::ESP
    }

    /// The resume points of a function with an MSVC exception frame, found
    /// from the frame its prologue registers: `push ebp; mov ebp, esp; push
    /// -1`, then `push scopetable; push _except_handler3` or `push ehstub`,
    /// then `mov eax, fs:[0]`; and the filters of its scope table.
    fn eh_resumes(
        &self,
        entry: u32,
        warns: &mut Vec<String>,
        queries: &mut Queries,
    ) -> Res<(Vec<u32>, Vec<u32>)> {
        let mut p: Vec<Instruction> = Vec::with_capacity(6);
        let mut va = entry;
        for _ in 0..6 {
            let Some(ins) = self.decode(va as u64) else {
                return Ok((Vec::new(), Vec::new()));
            };
            p.push(ins.i);
            va = ins.next();
        }
        if !(self.has_frame_pointer(entry)
            && p[2].mnemonic() == Mnemonic::Push
            && p[2].op0_kind() == OpKind::Immediate8to32
            && p[2].immediate(0) & 0xFFFFFFFF == 0xFFFFFFFF)
        {
            return Ok((Vec::new(), Vec::new()));
        }
        if is_push_imm(&p[3]) && is_push_imm(&p[4]) && loads_fs0(&p[5]) {
            return Ok(self.except_blocks(p[3].immediate(0) & 0xFFFFFFFF));
        }
        if is_push_imm(&p[3]) && loads_fs0(&p[4]) {
            let out =
                self.catch_continuations(entry, p[3].immediate(0) & 0xFFFFFFFF, warns, queries)?;
            return Ok((out, Vec::new()));
        }
        Ok((Vec::new(), Vec::new()))
    }

    /// Every _except_handler3 scope table some prologue registers, sorted.
    fn scope_tables(&self) -> &[u32] {
        self.scope_tables.get_or_init(|| {
            let mut found = Vec::new();
            for t in &self.tables {
                let data = self.img.read(t.va as u64, t.end - t.va as u64);
                seh_prologues(data, |table, _| found.push(table));
            }
            found.sort_unstable();
            found.dedup();
            found
        })
    }

    /// The __except blocks in an _except_handler3 scope table, whose entries
    /// are {enclosing level, filter, handler}, and their filters.
    /// _except_handler3 calls the filter, then calls the handler (the __except
    /// block), which never returns: it restores esp and continues in its
    /// function. An entry without a filter is a __finally block, which is
    /// called and returns. The table has no length; it ends at the first entry
    /// that is not one, or at the next table.
    fn except_blocks(&self, table: u64) -> (Vec<u32>, Vec<u32>) {
        let (mut out, mut filters) = (Vec::new(), Vec::new());
        if !self.img.contains(table) {
            return (out, filters);
        }
        let tables = self.scope_tables();
        let at = tables.partition_point(|t| *t as u64 <= table);
        let end = tables
            .get(at)
            .map_or(self.img.base as u64 + self.img.size as u64, |t| *t as u64);
        let mut k = 0i64;
        while table + 12 * (k as u64 + 1) <= end {
            let e = self.img.read(table + 12 * k as u64, 12);
            let enclosing = i32::from_le_bytes(e[0..4].try_into().unwrap()) as i64;
            let filter = u32::from_le_bytes(e[4..8].try_into().unwrap());
            let handler = u32::from_le_bytes(e[8..12].try_into().unwrap());
            if !(-1 <= enclosing
                && enclosing < k
                && self.code_at(handler as u64)
                && (filter == 0 || self.code_at(filter as u64)))
            {
                break;
            }
            if filter != 0 {
                out.push(handler);
                filters.push(filter);
            }
            k += 1;
        }
        (out, filters)
    }

    /// Where a function's C++ catch blocks continue it. The frame's handler
    /// stub is `mov eax, offset FuncInfo; jmp ___CxxFrameHandler`; FuncInfo
    /// lists the try blocks and their catch blocks, which are separate
    /// functions (funclets) returning the continuation address in eax. MSVC
    /// ends them with `mov eax, offset continuation; ret`.
    fn catch_continuations(
        &self,
        entry: u32,
        stub: u64,
        warns: &mut Vec<String>,
        queries: &mut Queries,
    ) -> Res<Vec<u32>> {
        let Some(mov) = self.decode(stub) else {
            return Ok(Vec::new());
        };
        let Some(jmp) = self.decode(mov.next() as u64) else {
            return Ok(Vec::new());
        };
        if !(mov.mn() == Mnemonic::Mov
            && mov.i.op0_kind() == OpKind::Register
            && mov.i.op0_register() == R::EAX
            && mov.i.op1_kind() == OpKind::Immediate32
            && jmp.i.flow_control() == F::UnconditionalBranch)
        {
            return Ok(Vec::new());
        }
        let fi = mov.i.immediate(1) & 0xFFFFFFFF;
        if !(self.img.contains(fi)
            && self.img.contains(fi + 19)
            && FUNCINFO_MAGIC.contains(&self.img.u32(fi)))
        {
            return Ok(Vec::new());
        }
        let u32_at = |va: u64| -> Res<u64> {
            if !(self.img.contains(va) && self.img.contains(va + 3)) {
                bail!("{entry:08x}: FuncInfo {fi:08x} points outside the image ({va:08x})");
            }
            Ok(self.img.u32(va) as u64)
        };
        let mut out = Vec::new();
        let (ntry, trymap) = (u32_at(fi + 12)?, u32_at(fi + 16)?);
        for k in 0..ntry {
            let (ncatch, handlers) = (u32_at(trymap + 20 * k + 12)?, u32_at(trymap + 20 * k + 16)?);
            for j in 0..ncatch {
                let funclet = u32_at(handlers + 16 * j + 12)?;
                if !self.code_at(funclet) {
                    bail!(
                        "{entry:08x}: catch block {funclet:08x} in FuncInfo {fi:08x} is not code"
                    );
                }
                let built = self.build_inner(funclet as u32, warns, queries)?;
                for b in &built.blocks {
                    if b.kind != Kind::Ret {
                        continue;
                    }
                    let i = (b.insns.len() > 1).then(|| &b.insns[b.insns.len() - 2].i);
                    match i {
                        Some(i)
                            if i.mnemonic() == Mnemonic::Mov
                                && i.op0_kind() == OpKind::Register
                                && i.op0_register() == R::EAX
                                && i.op1_kind() == OpKind::Immediate32
                                && self.code_at(i.immediate(1) & 0xFFFFFFFF) =>
                        {
                            out.push((i.immediate(1) & 0xFFFFFFFF) as u32);
                        }
                        _ => warns.push(format!(
                            "catch block {funclet:08x} of {entry:08x}: return at {:08x} has no `mov eax, offset continuation`, so the function cannot continue there",
                            b.last().ip()
                        )),
                    }
                }
            }
        }
        Ok(out)
    }

    /// Resolve the computed jumps of a function being built, queue their new
    /// internal targets and return the warnings. A bound is searched for only
    /// back to the nearest branch target or resume point, so new branch
    /// targets (a switch's own too) can only shorten a search: a later call
    /// finds more targets for a switch, never fewer.
    #[allow(clippy::too_many_arguments)]
    fn resolve_switches(
        &self,
        entry: u32,
        resumes: &FxSet<u32>,
        insns: &FxMap<u32, Insn>,
        found: &[u32],
        leaders: &mut FxSet<u32>,
        branches: &mut OrdMap<u32, Branch>,
        work: &mut Vec<u32>,
        queries: &mut Queries,
    ) -> Vec<String> {
        let jumps: Vec<(u32, Option<Vec<u32>>)> = branches
            .iter()
            .filter_map(|(va, b)| match b {
                Branch::Jmpi(arg) => Some((*va, arg.clone())),
                _ => None,
            })
            .collect();
        let mut warnings = Vec::new();
        if jumps.is_empty() {
            return warnings;
        }
        let mut joins: FxSet<u32> = resumes.clone();
        joins.insert(entry);
        for b in branches.values() {
            match b {
                Branch::Jmp(t) | Branch::Jcc(t) => {
                    joins.insert(*t);
                }
                Branch::Jmpi(Some(arg)) => joins.extend(arg.iter().copied()),
                _ => {}
            }
        }
        // Where several instructions end at one place, the last found.
        let mut by_next: FxMap<u32, Insn> = FxMap::default();
        for va in found {
            let p = insns[va];
            by_next.insert(p.next(), p);
        }
        for (va, old) in jumps {
            // Ghidra's value-range analysis is sometimes too narrow (it missed
            // `sete; add edx, 2` indexing), so always add what the table
            // itself holds.
            let old = old.unwrap_or_default();
            let (table, short) = self.resolve_switch(&insns[&va], &by_next, &joins);
            if short {
                warnings.push(format!("switch at {va:08x}: table shorter than its bound"));
            }
            let mut all = old.clone();
            if let Some(known) = self.switch.get(&va) {
                all.extend_from_slice(known);
            }
            all.extend_from_slice(&table);
            let targets = unique(&all);
            for &t in &targets[old.len()..] {
                let is_tail = t != entry && {
                    let b = self.is_boundary(t);
                    if !b {
                        queries.0.push(t);
                    }
                    b
                };
                if !is_tail {
                    leaders.insert(t);
                    work.push(t);
                }
            }
            branches.insert(
                va,
                Branch::Jmpi(if targets.is_empty() {
                    None
                } else {
                    Some(targets)
                }),
            );
        }
        warnings
    }

    /// Resolve a `jmp [reg*4+table]` switch dispatch Ghidra missed: its
    /// targets, and whether a bound was found that the table is shorter than.
    ///
    /// The bound comes from a `cmp x, N` in the straight-line code just before
    /// the jump, where x is the index register or a register or stack slot the
    /// index was copied from (debug builds compare the spilled index). The
    /// search stops at a branch target, resume point or the function entry
    /// (`joins`), since other paths need not pass the compare, and at any other
    /// write to x: for a memory x, at any memory write (which could alias it)
    /// or write to its address registers. Without a bound, entries are read for
    /// as long as they are valid code addresses, which is a superset of any
    /// bounded read.
    fn resolve_switch(
        &self,
        ins: &Insn,
        by_next: &FxMap<u32, Insn>,
        joins: &FxSet<u32>,
    ) -> (Vec<u32>, bool) {
        let i = &ins.i;
        if !(i.op_kind(0) == OpKind::Memory
            && i.memory_index_scale() == 4
            && i.memory_base() == R::None
            && i.memory_index() != R::None)
        {
            return (Vec::new(), false);
        }
        let table = i.memory_displacement64() & 0xFFFFFFFF;
        if !self.img.contains(table) {
            return (Vec::new(), false);
        }
        // A 32-bit register or memory operand holding the index.
        let mut loc = Location::Reg(i.memory_index());
        let mut bound: Option<u64> = None;
        let mut va = ins.ip();
        for _ in 0..16 {
            if joins.contains(&va) {
                break;
            }
            let Some(prev) = by_next.get(&va) else { break };
            let pi = &prev.i;
            if !matches!(pi.flow_control(), F::Next | F::ConditionalBranch) {
                break;
            }
            let dst = location(pi, 0);
            if prev.mn() == Mnemonic::Cmp
                && dst == Some(loc)
                && matches!(pi.op1_kind(), OpKind::Immediate8to32 | OpKind::Immediate32)
            {
                bound = Some(pi.immediate(1) & 0xFFFFFFFF);
                break;
            }
            let source = if prev.mn() == Mnemonic::Mov && dst == Some(loc) {
                location(pi, 1)
            } else {
                None
            };
            if let Some(source) = source {
                loc = source;
            } else {
                let stop = with_info(pi, |info| {
                    let written = |r: R| {
                        info.used_registers()
                            .iter()
                            .any(|u| is_write_access(u.access()) && full32(u.register()) == r)
                    };
                    match loc {
                        Location::Mem(base, index, _, _) => {
                            info.used_memory()
                                .iter()
                                .any(|m| is_write_access(m.access()))
                                || (base != R::None && written(base))
                                || (index != R::None && written(index))
                        }
                        // The index is computed here (e.g. loaded from a byte table).
                        Location::Reg(r) => written(r),
                    }
                });
                if stop {
                    break;
                }
            }
            va = prev.ip();
        }
        let limit = match bound {
            Some(b) if b < 4096 => b + 1,
            _ => 4096,
        };
        let mut targets = Vec::new();
        for k in 0..limit {
            if !self.img.contains(table + 4 * k + 3) {
                break;
            }
            let t = self.img.u32(table + 4 * k);
            if !self.img.is_code(t as u64) || self.decode(t as u64).is_none() {
                break;
            }
            targets.push(t);
        }
        let short = bound.is_some() && targets.len() as u64 != limit;
        (targets, short)
    }

    fn insert_function(&mut self, f: Function) {
        let va = f.entry;
        if self.functions.insert(va, f).is_none() {
            self.order.push(va);
        }
    }

    /// Build CFGs for all entries and the functions they call, then add the
    /// code pointers found in data and immediates.
    ///
    /// Each pass builds its functions at once and then takes them in address
    /// order, as one at a time would: one built against entries that the
    /// functions before it have added since is built again. Few are.
    pub fn discover(&mut self) -> Res<()> {
        loop {
            let mut pending: Vec<u32> = self
                .entries
                .iter()
                .filter(|e| !self.functions.contains_key(e))
                .copied()
                .collect();
            if pending.is_empty() {
                break;
            }
            pending.sort_unstable();
            let this = &*self;
            let built: Vec<Res<(Function, Vec<String>, Queries)>> = pending
                .par_iter()
                .map(|va| {
                    let (mut warns, mut queries) = (Vec::new(), Queries::default());
                    let f = this.build_inner(*va, &mut warns, &mut queries)?;
                    Ok((f, warns, queries))
                })
                .collect();
            let mut added: FxSet<u32> = FxSet::default();
            for (&va, result) in pending.iter().zip(built) {
                let stale = match &result {
                    Ok((_, _, queries)) => {
                        !added.is_empty() && queries.0.iter().any(|t| added.contains(t))
                    }
                    Err(_) => !added.is_empty(),
                };
                let (f, warns) = if stale {
                    self.build(va)?
                } else {
                    let (f, warns, _) = result?;
                    (f, warns)
                };
                self.commit_warnings(warns);
                let calls = f.calls.clone();
                self.insert_function(f);
                for t in calls {
                    if self.add_entry(t, None) {
                        added.insert(t);
                    }
                }
            }
        }
        // Per byte of the image: bit 0 an instruction covers it, bit 1 one starts there.
        let mut covered = vec![0u8; self.img.size as usize];
        for va in self.order.clone() {
            self.cover(va, &mut covered);
        }
        let mut found = true;
        while found {
            found = false;
            // Each new entry is built before the next candidate is checked, in
            // address order, so that a value which points into the middle of an
            // instruction of a function found earlier in the same scan (a
            // function Ghidra missed) is not taken for an entry of its own. An
            // instruction start there is, as in any other function: an adjustor
            // thunk Ghidra missed jumps to the method it adjusts for, which is
            // then decoded as part of the thunk before its own vtable slot is
            // reached.
            for v in self.scan_code_pointers() {
                if self.entries.contains(&v) || !self.acceptable(v, &covered) {
                    continue;
                }
                found = true;
                self.add_entry(v, None);
                self.scanned.insert(v);
                let mut work = vec![v];
                while let Some(va) = work.pop() {
                    let f = self.build_function(va)?;
                    let calls = open_addressing_order(&f.calls);
                    self.insert_function(f);
                    self.cover(va, &mut covered);
                    // Functions called only from scan-derived code (e.g. from a
                    // vtable method or a static initializer) are scan-derived too.
                    for t in calls {
                        if !self.entries.contains(&t) && self.acceptable(t, &covered) {
                            self.add_entry(t, None);
                            self.scanned.insert(t);
                            work.push(t);
                        }
                    }
                }
            }
        }
        // Whether a jump is a tail call depends on the set of known entries,
        // which grew while building; rebuild everything against the final set.
        let this = &*self;
        let built: Vec<Res<(Function, Vec<String>)>> =
            this.order.par_iter().map(|va| this.build(*va)).collect();
        for result in built {
            let (f, warns) = result?;
            self.commit_warnings(warns);
            self.insert_function(f);
        }
        // The scan finds the resume points in scope tables and catch blocks.
        // As functions of their own, their ret would return into the code
        // that jumped there; without one, a jump that resumes no running call
        // traps. Scan-derived entries never split a CFG, so nothing else changes.
        let resumes: FxSet<u32> = self
            .functions
            .values()
            .flat_map(|f| f.resumes.iter().copied())
            .collect();
        let gone: Vec<u32> = self.scanned.intersection(&resumes).copied().collect();
        for va in &gone {
            self.functions.remove(va);
            self.entries.remove(va);
            self.scanned.remove(va);
        }
        if !gone.is_empty() {
            self.order.retain(|va| self.functions.contains_key(va));
        }
        // rc::call_indirect calls a target that has a function without
        // looking for a running call it resumes: only an address that is no
        // function's entry may be a resume point.
        let mut both: Vec<u32> = resumes
            .into_iter()
            .filter(|va| self.functions.contains_key(va))
            .collect();
        if !both.is_empty() {
            both.sort_unstable();
            let both: Vec<String> = both.iter().map(|va| format!("{va:08x}")).collect();
            bail!(
                "resume points that are also functions' entries: {}",
                both.join(", ")
            );
        }
        Ok(())
    }

    fn cover(&self, va: u32, covered: &mut [u8]) {
        let base = self.img.base;
        for ins in self.functions[&va].insns() {
            let from = (ins.ip() - base) as usize;
            let to = ((ins.next() - base) as usize).min(covered.len());
            for c in &mut covered[from..to] {
                *c |= 1;
            }
            covered[from] |= 2;
        }
    }

    /// An instruction start in a known function (such as an exception handler
    /// block, or a method an adjustor thunk jumps to), or an address outside
    /// every function that decodes like a function head.
    fn acceptable(&self, va: u32, covered: &[u8]) -> bool {
        let c = covered[(va - self.img.base) as usize];
        c & 2 != 0 || (c & 1 == 0 && self.plausible_entry(va))
    }

    /// Find code addresses stored in data sections or used as immediates
    /// (vtables, callbacks, SEH/EH handler tables, WndProcs, ...): the
    /// candidates for entries, sorted.
    fn scan_code_pointers(&mut self) -> Vec<u32> {
        let img = &self.img;
        let mut candidates: FxSet<u32> = FxSet::default();
        let mut text_like: Vec<u32> = Vec::new();
        if !img.relocs.is_empty() {
            for &r in &img.relocs {
                if img.contains(r as u64) && !img.is_code(r as u64) {
                    let v = img.u32(r as u64);
                    if img.is_code(v as u64) {
                        candidates.insert(v);
                    }
                }
            }
        } else {
            for s in img.data_sections() {
                let data = img.read(s.va as u64, s.vsize.min(s.raw_size) as u64);
                let mut off = 0;
                while off + 3 < data.len() {
                    let v = u32::from_le_bytes(data[off..off + 4].try_into().unwrap());
                    if img.is_code(v as u64) {
                        let piece =
                            |a: usize, b: usize| &data[a.min(data.len())..b.min(data.len())];
                        // Text ("ORD\0" is 0x0044524f) does not make an entry, but
                        // may still be a pointer, as in a {char name[4]; fn} table.
                        if printable(piece(off.saturating_sub(4), off + 3))
                            || (wide_printable(piece(off, off + 4))
                                && (wide_printable(piece(off.saturating_sub(4), off))
                                    || wide_printable(piece(off + 4, off + 8))))
                        {
                            text_like.push(v);
                        } else {
                            candidates.insert(v);
                        }
                    }
                    off += 4;
                }
            }
        }
        let this = &*self;
        let taken: Vec<Vec<u32>> = this
            .order
            .par_iter()
            .map(|va| {
                let mut out = Vec::new();
                for ins in this.functions[va].insns() {
                    let i = &ins.i;
                    for k in 0..i.op_count() {
                        if matches!(i.op_kind(k), OpKind::Immediate32 | OpKind::Immediate8to32) {
                            let v = i.immediate(k) & 0xFFFFFFFF;
                            if this.img.is_code(v) {
                                out.push(v as u32);
                            }
                        }
                    }
                }
                out
            })
            .collect();
        for vs in taken {
            candidates.extend(vs);
        }
        self.code_pointers.extend(candidates.iter().copied());
        self.code_pointers.extend(text_like);
        let mut sorted: Vec<u32> = candidates.into_iter().collect();
        sorted.sort_unstable();
        sorted
    }

    fn plausible_entry(&self, va: u32) -> bool {
        let Some(first) = self.decode(va as u64) else {
            return false;
        };
        let mut ins = Some(first);
        // Decode a few instructions; reject garbage such as int3 padding.
        for _ in 0..4 {
            let Some(cur) = ins else { return false };
            if matches!(
                cur.mn(),
                Mnemonic::Int3
                    | Mnemonic::Hlt
                    | Mnemonic::In
                    | Mnemonic::Out
                    | Mnemonic::Insb
                    | Mnemonic::Insd
                    | Mnemonic::Outsb
                    | Mnemonic::Outsd
                    | Mnemonic::Arpl
                    | Mnemonic::Bound
                    | Mnemonic::Les
                    | Mnemonic::Lds
                    | Mnemonic::Into
                    | Mnemonic::Aaa
                    | Mnemonic::Aas
                    | Mnemonic::Daa
                    | Mnemonic::Das
            ) {
                return false;
            }
            if matches!(
                cur.i.flow_control(),
                F::Return | F::UnconditionalBranch | F::IndirectBranch
            ) {
                return true;
            }
            ins = self.decode(cur.next() as u64);
        }
        true
    }
}

/// `xs` without its repeats, each in the place of its first.
pub fn unique(xs: &[u32]) -> Vec<u32> {
    let mut seen: FxSet<u32> = FxSet::default();
    xs.iter().copied().filter(|x| seen.insert(*x)).collect()
}
