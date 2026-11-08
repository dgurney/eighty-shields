//! The recompiler's function discovery in the shape the generators ask of it, from
//! `civ3_recomp` in this process or from its dump (`recomp dump-programs`), and the
//! stack depths they ask of it (stack.py, assumptions.Checker).

use crate::harness::mnemonic_name;
use iced_x86::{Decoder, DecoderOptions, Instruction, InstructionInfoFactory, OpAccess, OpKind, Register as R, FlowControl as F};
use std::collections::{HashMap, HashSet};
use std::ops::Range;

pub const NO_TARGET: u32 = u32::MAX;

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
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

const KINDS: [Kind; 10] =
    [Kind::Fall, Kind::Jmp, Kind::Jcc, Kind::Tail, Kind::Tailcc, Kind::Trapcc, Kind::Jmpi, Kind::Ret, Kind::Trap, Kind::Noret];

pub struct Block {
    pub start: u32,
    pub kind: Kind,
    pub target: u32,
    pub succs: Vec<u32>,
    /// Resolved computed-jump targets; empty: none.
    pub switch: Vec<u32>,
    /// Its instructions in `Program::insns`.
    pub insns: Range<u32>,
}

pub struct Function {
    pub entry: u32,
    /// In address order, as `fn.blocks` is.
    pub blocks: Vec<Block>,
    pub calls: Vec<u32>,
    pub trap_reasons: Vec<String>,
    pub resumes: Vec<u32>,
    pub eh_resumes: Vec<u32>,
    pub eh_filters: Vec<u32>,
}

impl Function {
    pub fn block(&self, start: u32) -> Option<&Block> {
        self.blocks.binary_search_by_key(&start, |b| b.start).ok().map(|k| &self.blocks[k])
    }
}

pub struct Section {
    pub name: String,
    pub va: u32,
    pub vsize: u32,
    pub raw_size: u32,
    pub executable: bool,
    pub writable: bool,
}

pub struct Import {
    pub dll: String,
    pub name: String,
    pub iat: u32,
}

pub struct Image {
    pub base: i64,
    pub size: i64,
    pub entry: u32,
    pub mem: Vec<u8>,
    pub sections: Vec<Section>,
    pub imports: Vec<Import>,
}

impl Image {
    pub fn contains(&self, va: i64) -> bool {
        self.base <= va && va < self.base + self.size
    }

    /// `img.read`: a slice of the memory, by Python's slice rules.
    pub fn read(&self, va: i64, n: i64) -> &[u8] {
        let (off, len) = (va - self.base, self.mem.len() as i64);
        let clamp = |v: i64| if v < 0 { (v + len).max(0) } else { v.min(len) };
        let (lo, hi) = (clamp(off), clamp(off + n));
        if hi <= lo { &[] } else { &self.mem[lo as usize..hi as usize] }
    }

    pub fn u32(&self, va: i64) -> i64 {
        let off = (va - self.base) as usize;
        u32::from_le_bytes(self.mem[off..off + 4].try_into().unwrap()) as i64
    }
}

pub struct Program {
    pub exe: &'static str,
    pub img: Image,
    pub names: HashMap<u32, String>,
    /// In the recompiler's dict order.
    pub functions: Vec<Function>,
    pub by_entry: HashMap<u32, u32>,
    pub insns: Vec<Instruction>,
    iat: HashMap<u32, u32>,
    /// cfg.Program.code_pointers, sorted: what indirect calls may reach
    /// (registers.py). Empty for a dump from before the lists that follow the
    /// programs.
    pub code_pointers: Vec<u32>,
    /// `img.exports`' addresses, sorted, with the same dumps' exception.
    pub exports: Vec<u32>,
}

struct Reader<'a> {
    data: &'a [u8],
    at: usize,
}

impl<'a> Reader<'a> {
    fn u32(&mut self) -> u32 {
        let v = u32::from_le_bytes(self.data[self.at..self.at + 4].try_into().unwrap());
        self.at += 4;
        v
    }

    fn blob(&mut self) -> &'a [u8] {
        let n = self.u32() as usize;
        let b = &self.data[self.at..self.at + n];
        self.at += n;
        b
    }

    fn text(&mut self) -> String {
        String::from_utf8(self.blob().to_vec()).unwrap()
    }

    fn many(&mut self) -> Vec<u32> {
        let n = self.u32() as usize;
        (0..n).map(|_| self.u32()).collect()
    }
}

/// The recompiler's discovery of the game's two binaries, in this process, on the
/// calling thread's rayon pool.
pub fn discover(game_dir: &std::path::Path) -> Result<Vec<Program>, String> {
    let game = game_dir.to_str().ok_or("the game's path is not UTF-8")?;
    let mut out = Vec::new();
    for exe in civ3_recomp::testlift::GAME_FILES {
        let prog = civ3_recomp::testlift::discover(game, exe).map_err(|e| e.0)?;
        out.push(from_recomp(exe, prog));
    }
    Ok(out)
}

pub fn from_recomp(exe: &'static str, p: civ3_recomp::cfg::Program) -> Program {
    let mut insns = Vec::with_capacity(1 << 20);
    let mut functions = Vec::with_capacity(p.functions.len());
    for f in p.funcs() {
        let blocks = f
            .blocks
            .iter()
            .map(|b| {
                let from = insns.len() as u32;
                insns.extend(b.insns.iter().map(|i| i.i));
                Block {
                    start: b.start,
                    kind: KINDS[b.kind.index() as usize],
                    target: b.target.unwrap_or(NO_TARGET),
                    succs: b.succs.clone(),
                    switch: b.switch.clone().unwrap_or_default(),
                    insns: from..insns.len() as u32,
                }
            })
            .collect();
        let mut calls = f.calls.clone();
        calls.sort_unstable();
        functions.push(Function {
            entry: f.entry,
            blocks,
            calls,
            trap_reasons: f.trap_reasons.clone(),
            resumes: f.resumes.clone(),
            eh_resumes: f.eh_resumes.clone(),
            eh_filters: f.eh_filters.clone(),
        });
    }
    let mut code_pointers: Vec<u32> = p.code_pointers.iter().copied().collect();
    code_pointers.sort_unstable();
    let mut exports: Vec<u32> = p.img.export_addresses().collect();
    exports.sort_unstable();
    exports.dedup();
    let names = p.names.iter().map(|(va, n)| (*va, n.clone())).collect();
    let i = p.img;
    let sections = i
        .sections
        .into_iter()
        .map(|s| Section { name: s.name, va: s.va, vsize: s.vsize, raw_size: s.raw_size, executable: s.executable, writable: s.writable })
        .collect();
    let imports = i.imports.into_iter().map(|m| Import { dll: m.dll, name: m.name, iat: m.iat }).collect();
    let img = Image { base: i.base as i64, size: i.size as i64, entry: i.entry, mem: i.mem, sections, imports };
    let by_entry = functions.iter().enumerate().map(|(k, f)| (f.entry, k as u32)).collect();
    let iat = img.imports.iter().enumerate().map(|(k, m)| (m.iat, k as u32)).collect();
    Program { exe, img, names, functions, by_entry, insns, iat, code_pointers, exports }
}

/// The two binaries' programs from a dump.
pub fn read_dump(data: &[u8]) -> Vec<Program> {
    let mut r = Reader { data, at: 0 };
    let n = r.u32();
    let mut programs: Vec<Program> = (0..n).map(|_| read_program(&mut r)).collect();
    if r.at < data.len() {
        for p in &mut programs {
            p.code_pointers = r.many();
            p.exports = r.many();
        }
    }
    programs
}

fn read_program(r: &mut Reader) -> Program {
    let exe: &'static str = Box::leak(r.text().into_boxed_str());
    let (base, size, entry) = (r.u32() as i64, r.u32() as i64, r.u32());
    let mem = r.blob().to_vec();
    let sections: Vec<Section> = (0..r.u32())
        .map(|_| Section {
            name: r.text(),
            va: r.u32(),
            vsize: r.u32(),
            raw_size: r.u32(),
            executable: r.u32() != 0,
            writable: r.u32() != 0,
        })
        .collect();
    let imports: Vec<Import> = (0..r.u32()).map(|_| Import { dll: r.text(), name: r.text(), iat: r.u32() }).collect();
    let names: HashMap<u32, String> = (0..r.u32()).map(|_| (r.u32(), r.text())).collect();
    let img = Image { base, size, entry, mem, sections, imports };
    // As cfg.Program.decode does, a decoder over each code section.
    let mut decoders: Vec<(u32, u32, Decoder)> = img
        .sections
        .iter()
        .filter(|s| s.executable)
        .map(|s| {
            let data = img.read(s.va as i64, s.vsize as i64);
            (s.va, s.vsize, Decoder::with_ip(32, data, s.va as u64, DecoderOptions::NONE))
        })
        .collect();
    let nfunctions = r.u32();
    let mut functions = Vec::with_capacity(nfunctions as usize);
    let mut insns = Vec::with_capacity(1 << 20);
    for _ in 0..nfunctions {
        let entry = r.u32();
        let nblocks = r.u32();
        let mut blocks = Vec::with_capacity(nblocks as usize);
        for _ in 0..nblocks {
            let start = r.u32();
            let kind = KINDS[r.u32() as usize];
            let target = r.u32();
            let n = r.u32();
            let succs = r.many();
            let switch = r.many();
            let from = insns.len() as u32;
            if n != 0 {
                let (va, _, dec) = decoders
                    .iter_mut()
                    .find(|(va, size, _)| *va <= start && start < *va + *size)
                    .expect("an instruction outside the code sections");
                dec.set_position((start - *va) as usize).unwrap();
                dec.set_ip(start as u64);
                for _ in 0..n {
                    insns.push(dec.decode());
                }
            }
            blocks.push(Block { start, kind, target, succs, switch, insns: from..insns.len() as u32 });
        }
        let calls = r.many();
        let trap_reasons: Vec<String> = (0..r.u32()).map(|_| r.text()).collect();
        functions.push(Function {
            entry,
            blocks,
            calls,
            trap_reasons,
            resumes: r.many(),
            eh_resumes: r.many(),
            eh_filters: r.many(),
        });
    }
    drop(decoders);
    let by_entry = functions.iter().enumerate().map(|(k, f)| (f.entry, k as u32)).collect();
    let iat = img.imports.iter().enumerate().map(|(k, i)| (i.iat, k as u32)).collect();
    Program { exe, img, names, functions, by_entry, insns, iat, code_pointers: Vec::new(), exports: Vec::new() }
}

impl Program {
    pub fn function(&self, entry: u32) -> Option<&Function> {
        self.by_entry.get(&entry).map(|k| &self.functions[*k as usize])
    }

    pub fn block_insns(&self, b: &Block) -> &[Instruction] {
        &self.insns[b.insns.start as usize..b.insns.end as usize]
    }

    /// `prog.iat.get(slot)`: the import whose IAT slot is at `slot`.
    pub fn import_at(&self, slot: u32) -> Option<&Import> {
        self.iat.get(&slot).map(|k| &self.img.imports[*k as usize])
    }

    /// `b.last`.
    pub fn last(&self, b: &Block) -> &Instruction {
        &self.insns[b.insns.end as usize - 1]
    }

    /// `prog.iat.get(slot)`, as an index in `img.imports`.
    pub fn import_index(&self, slot: u32) -> Option<u32> {
        self.iat.get(&slot).copied()
    }
}

fn is_write(a: OpAccess) -> bool {
    matches!(a, OpAccess::Write | OpAccess::ReadWrite | OpAccess::CondWrite | OpAccess::ReadCondWrite)
}

fn full(r: R) -> R {
    r.full_register32()
}

/// Bytes a push or pop moves esp by (segment registers take 4).
fn stack_bytes(i: &Instruction) -> i64 {
    match i.op0_kind() {
        OpKind::Register => {
            let r = i.op0_register();
            if r.is_segment_register() { 4 } else { r.size() as i64 }
        }
        OpKind::Memory => i.memory_size().size() as i64,
        OpKind::Immediate16 | OpKind::Immediate8to16 => 2,
        _ => 4,
    }
}

fn signed(v: u64) -> i64 {
    v as u32 as i32 as i64
}

const CHKSTK: [u8; 6] = [0x51, 0x3D, 0x00, 0x10, 0x00, 0x00];
const MAX_STATES: usize = 8;

/// assumptions.Checker: stack.StackDepths over a program, with the imports'
/// pops known only from their decorated names (the tester passes no others).
pub struct Depths<'a> {
    prog: &'a Program,
    pops: HashMap<u32, Option<i64>>,
    info: InstructionInfoFactory,
}

pub type Sp = Option<i64>;

impl<'a> Depths<'a> {
    pub fn new(prog: &'a Program) -> Self {
        Depths { prog, pops: HashMap::new(), info: InstructionInfoFactory::new() }
    }

    fn import_pops(name: &str) -> Option<i64> {
        let digits = name.rsplit_once('@')?.1;
        if digits.is_empty() || !digits.bytes().all(|b| b.is_ascii_digit()) {
            return None;
        }
        digits.parse().ok()
    }

    pub fn callee_pops(&mut self, va: u32) -> Option<i64> {
        if let Some(p) = self.pops.get(&va) {
            return *p;
        }
        self.pops.insert(va, None); // recursion
        let prog = self.prog;
        let func = prog.function(va)?;
        let mut ns: Vec<Option<i64>> = Vec::new();
        for b in &func.blocks {
            let n = match b.kind {
                Kind::Ret => {
                    let last = prog.last(b);
                    Some(if last.op_count() != 0 { last.immediate(0) as i64 } else { 0 })
                }
                Kind::Tail | Kind::Tailcc => self.callee_pops(b.target),
                _ => continue,
            };
            if !ns.contains(&n) {
                ns.push(n);
            }
        }
        let v = if ns.len() == 1 { ns[0] } else { None };
        self.pops.insert(va, v);
        v
    }

    pub fn call_pops(&mut self, i: &Instruction) -> Option<i64> {
        if i.op0_kind() == OpKind::NearBranch32 {
            return self.callee_pops(i.near_branch32());
        }
        if i.op0_kind() == OpKind::Memory && i.memory_base() == R::None && i.memory_index() == R::None {
            if let Some(k) = self.prog.iat.get(&(i.memory_displacement64() as u32)) {
                return Self::import_pops(&self.prog.img.imports[*k as usize].name);
            }
        }
        None
    }

    pub fn is_chkstk_call(&self, i: &Instruction) -> bool {
        i.flow_control() == F::Call
            && i.op0_kind() == OpKind::NearBranch32
            && self.prog.img.read(i.near_branch32() as i64, 6) == CHKSTK
    }

    /// esp and ebp relative to the entry esp after `i` (None: unknown).
    pub fn step(&mut self, i: &Instruction, esp: Sp, ebp: Sp) -> (Sp, Sp) {
        let Some(sp) = esp else { return (None, ebp) };
        let mn = mnemonic_name(i.mnemonic());
        match mn {
            "push" => return (Some(sp - stack_bytes(i)), ebp),
            "pop" => {
                if i.op0_kind() == OpKind::Register && full(i.op0_register()) == R::ESP {
                    return (None, ebp);
                }
                let nebp = if i.op0_kind() == OpKind::Register && full(i.op0_register()) == R::EBP { None } else { ebp };
                return (Some(sp + stack_bytes(i)), nebp);
            }
            "pushfd" => return (Some(sp - 4), ebp),
            "pushf" => return (Some(sp - 2), ebp),
            "popfd" => return (Some(sp + 4), ebp),
            "popf" => return (Some(sp + 2), ebp),
            "pushad" => return (Some(sp - 32), ebp),
            "popad" => return (Some(sp + 32), None),
            "leave" => return (ebp.map(|b| b + 4), None),
            "enter" => return (Some(sp - 4 - (i.immediate(0) as i64 & 0xFFFF)), Some(sp - 4)),
            _ => {}
        }
        if matches!(i.flow_control(), F::Call | F::IndirectCall) {
            return (self.call_pops(i).map(|n| sp + n), ebp);
        }
        let (mut w_esp, mut w_ebp) = (false, false);
        for u in self.info.info(i).used_registers() {
            if is_write(u.access()) {
                match full(u.register()) {
                    R::ESP => w_esp = true,
                    R::EBP => w_ebp = true,
                    _ => {}
                }
            }
        }
        let (mut nesp, mut nebp) = (esp, ebp);
        if w_ebp {
            nebp = (mn == "mov" && i.op1_kind() == OpKind::Register && i.op1_register() == R::ESP).then_some(sp);
        }
        if w_esp {
            nesp = None;
            if (mn == "add" || mn == "sub")
                && i.op0_kind() == OpKind::Register
                && matches!(i.op1_kind(), OpKind::Immediate8to32 | OpKind::Immediate32)
            {
                let v = signed(i.immediate(1));
                nesp = Some(if mn == "add" { sp + v } else { sp - v });
            } else if mn == "mov" && i.op1_kind() == OpKind::Register && i.op1_register() == R::EBP {
                nesp = ebp;
            } else if mn == "lea" && i.memory_base() == R::EBP && i.memory_index() == R::None {
                if let Some(b) = ebp {
                    nesp = Some(b + signed(i.memory_displacement64()));
                }
            }
        }
        (nesp, nebp)
    }

    /// The depths each `ret` of the function is reached at, as StackDepths.walk.
    pub fn ret_depths(&mut self, func: &Function) -> Vec<(u32, Vec<Sp>)> {
        let prog = self.prog;
        let mut rets: Vec<(u32, Vec<Sp>)> = Vec::new();
        let mut states: HashMap<u32, Vec<(Sp, Sp)>> = HashMap::new();
        states.entry(func.entry).or_default().push((Some(0), None));
        let mut work = vec![(func.entry, Some(0i64), None::<i64>)];
        while let Some((va, mut esp, mut ebp)) = work.pop() {
            let Some(b) = func.block(va) else { continue };
            let mut chkstk_size: Option<i64> = None;
            let insns = prog.block_insns(b);
            for (k, i) in insns.iter().enumerate() {
                if k + 1 == insns.len() && matches!(b.kind, Kind::Ret | Kind::Tail | Kind::Tailcc) {
                    break;
                }
                if self.is_chkstk_call(i) {
                    esp = match (esp, chkstk_size) {
                        (Some(e), Some(s)) => Some(e - s),
                        _ => None,
                    };
                    chkstk_size = None;
                    continue;
                }
                (esp, ebp) = self.step(i, esp, ebp);
                if i.mnemonic() == iced_x86::Mnemonic::Mov
                    && i.op0_kind() == OpKind::Register
                    && i.op0_register() == R::EAX
                    && i.op1_kind() == OpKind::Immediate32
                {
                    chkstk_size = Some(i.immediate(1) as i64);
                } else if self.info.info(i).used_registers().iter().any(|u| full(u.register()) == R::EAX && is_write(u.access())) {
                    chkstk_size = None;
                }
            }
            if b.kind == Kind::Ret {
                let ip = prog.last(b).ip32();
                match rets.iter_mut().find(|(at, _)| *at == ip) {
                    Some((_, ds)) => {
                        if !ds.contains(&esp) {
                            ds.push(esp);
                        }
                    }
                    None => rets.push((ip, vec![esp])),
                }
            }
            // Once esp is unknown, so is everything derived from ebp.
            let st = if esp.is_some() { (esp, ebp) } else { (None, None) };
            for s in &b.succs {
                let seen = states.entry(*s).or_default();
                let nst = if seen.contains(&st) || seen.len() < MAX_STATES { st } else { (None, None) };
                if !seen.contains(&nst) {
                    seen.push(nst);
                    work.push((*s, nst.0, nst.1));
                }
            }
        }
        rets
    }
}

/// gen_funcs.simple's and targets' question: what `f` calls or tail-jumps to.
pub fn targets(f: &Function) -> HashSet<u32> {
    let mut out: HashSet<u32> = f.calls.iter().copied().collect();
    out.extend(f.blocks.iter().filter(|b| matches!(b.kind, Kind::Tail | Kind::Tailcc)).map(|b| b.target));
    out
}
