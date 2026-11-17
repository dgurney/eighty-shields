//! Globals that code uses as locals: jgl.dll's blit kernels keep their loop
//! counters, row skips and fixed-point steps in statics of .data (around
//! 0x10070da0) rather than on the stack. A hand-written function need not write
//! such bytes when nothing reads them after it returns (AGENTS.md, "The game,
//! not its memory"), which this shows of the original code: every read of a
//! byte in a range, by an instruction whose operand is that absolute address,
//! must come after a write of the byte on every path from its function's entry
//! (a must-written dataflow over the function's CFG), and nothing may hold the
//! range's address, as an immediate or a dword of data, where code could read
//! the bytes through it. A direct call of a function that writes the range, or
//! calls one that does, takes back what the writes before it covered, as the
//! read after it would read what the callee left. An indirect call cannot be
//! followed: the output lists the slots (`call [reg+slot]`) of those in the
//! functions that use the range, for the evidence to say what they reach.
//!
//! ```text
//! recomp scratch <pe> <start> <end>
//! ```
//!
//! prints, by byte, the functions that write and read it, then every read
//! that no write covers and every place that holds an address in the range.
//! It fails if there is one.

use crate::cfg::{Program, with_info};
use crate::metadata::metadata_for;
use crate::pe::Image;
use crate::util::{FxMap, FxSet, OrdMap, Res};
use iced_x86::{OpAccess as A, OpKind as OK, Register as R};

/// A read of the range that no write of its function covers on every path.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Uncovered {
    pub function: u32,
    pub ip: u32,
    pub address: u32,
    pub size: u32,
}

/// Where the image holds an address in the range: an instruction's immediate
/// or displacement other than its own memory operand's, or a dword of data.
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum Pointer {
    Code { function: u32, ip: u32, value: u32 },
    Data { at: u32, value: u32 },
}

#[derive(Clone, Debug, Default)]
pub struct Scratch {
    /// By byte: the functions that write it, and those that read it.
    pub writers: OrdMap<u32, Vec<u32>>,
    pub readers: OrdMap<u32, Vec<u32>>,
    pub uncovered: Vec<Uncovered>,
    pub pointers: Vec<Pointer>,
    /// The displacements of the indirect calls of the functions that use the
    /// range, by function (none for `call reg`).
    pub indirect: OrdMap<u32, Vec<Option<u32>>>,
}

/// A function's accesses of the range, in its instructions' order, by block.
struct Access {
    address: u32,
    size: u32,
    read: bool,
    write: bool,
}

fn accesses(i: &iced_x86::Instruction, lo: u32, hi: u32) -> Vec<Access> {
    with_info(i, |info| {
        info.used_memory()
            .iter()
            .filter(|m| m.base() == R::None && m.index() == R::None)
            .filter_map(|m| {
                let address = m.displacement() as u32;
                let size = m.memory_size().size() as u32;
                (address < hi && address.wrapping_add(size) > lo).then(|| Access {
                    address,
                    size,
                    read: matches!(m.access(), A::Read | A::CondRead | A::ReadWrite | A::ReadCondWrite),
                    // Only a write that always happens covers a later read.
                    write: matches!(m.access(), A::Write | A::ReadWrite),
                })
            })
            .collect()
    })
}

/// The scratch use of [lo, hi) in `prog` (the module's docs).
pub fn scratch(prog: &Program, lo: u32, hi: u32) -> Scratch {
    let n = (hi - lo) as usize;
    let mut out = Scratch::default();
    let mut entries: Vec<u32> = prog.functions.keys().copied().collect();
    entries.sort_unstable();
    // The functions that write the range, or call (directly) one that does.
    let mut writes: FxSet<u32> = prog
        .funcs()
        .filter(|f| f.insns().any(|ins| accesses(&ins.i, lo, hi).iter().any(|a| a.write)))
        .map(|f| f.entry)
        .collect();
    loop {
        let more: Vec<u32> = prog
            .funcs()
            .filter(|f| !writes.contains(&f.entry) && f.calls.iter().any(|t| writes.contains(t)))
            .map(|f| f.entry)
            .collect();
        if more.is_empty() {
            break;
        }
        writes.extend(more);
    }
    let kills = |i: &iced_x86::Instruction| -> bool {
        i.flow_control() == iced_x86::FlowControl::Call && writes.contains(&(i.near_branch32()))
    };
    for va in entries {
        let f = &prog.functions[&va];
        let uses: Vec<Vec<(u32, Vec<Access>)>> = f
            .blocks
            .iter()
            .map(|b| b.insns.iter().map(|ins| (ins.ip(), accesses(&ins.i, lo, hi))).collect())
            .collect();
        if uses.iter().all(|b| b.iter().all(|(_, a)| a.is_empty())) {
            continue;
        }
        // Must-written bytes at each block's start: the entry's none, the others'
        // the meet of their predecessors', from all of them written.
        let index: FxMap<u32, usize> = f.blocks.iter().enumerate().map(|(k, b)| (b.start, k)).collect();
        let mut preds: Vec<Vec<usize>> = vec![Vec::new(); f.blocks.len()];
        for (k, b) in f.blocks.iter().enumerate() {
            for s in &b.succs {
                if let Some(&t) = index.get(s) {
                    preds[t].push(k);
                }
            }
        }
        let entry = index.get(&f.entry).copied();
        let transfer = |k: usize, state: &mut Vec<bool>| {
            for (j, (_, acc)) in uses[k].iter().enumerate() {
                if kills(&f.blocks[k].insns[j].i) {
                    state.iter_mut().for_each(|b| *b = false);
                }
                for a in acc.iter().filter(|a| a.write) {
                    for b in a.address..a.address + a.size {
                        if (lo..hi).contains(&b) {
                            state[(b - lo) as usize] = true;
                        }
                    }
                }
            }
        };
        let mut outs: Vec<Vec<bool>> = vec![vec![true; n]; f.blocks.len()];
        let mut ins_: Vec<Vec<bool>> = vec![vec![true; n]; f.blocks.len()];
        let mut changed = true;
        while changed {
            changed = false;
            for k in 0..f.blocks.len() {
                let mut state = if Some(k) == entry || preds[k].is_empty() {
                    vec![false; n]
                } else {
                    let mut s = vec![true; n];
                    for p in &preds[k] {
                        for (x, y) in s.iter_mut().zip(&outs[*p]) {
                            *x &= *y;
                        }
                    }
                    s
                };
                ins_[k] = state.clone();
                transfer(k, &mut state);
                if state != outs[k] {
                    outs[k] = state;
                    changed = true;
                }
            }
        }
        let calls: Vec<Option<u32>> = f
            .insns()
            .filter(|ins| ins.i.flow_control() == iced_x86::FlowControl::IndirectCall)
            // An import's call (its IAT slot) is the HLE's, which writes no guest
            // global of jgl's.
            .filter(|ins| {
                !(ins.i.op0_kind() == OK::Memory
                    && ins.i.memory_base() == R::None
                    && ins.i.memory_index() == R::None
                    && prog.is_import_slot(ins.i.memory_displacement64()))
            })
            .map(|ins| (ins.i.op0_kind() == OK::Memory).then(|| ins.i.memory_displacement64() as u32))
            .collect();
        let mut slots = calls;
        slots.sort_unstable();
        slots.dedup();
        out.indirect.insert(va, slots);
        for (k, block) in uses.iter().enumerate() {
            let mut state = ins_[k].clone();
            for (j, (ip, acc)) in block.iter().enumerate() {
                if kills(&f.blocks[k].insns[j].i) {
                    state.iter_mut().for_each(|b| *b = false);
                }
                for a in acc {
                    for b in a.address..a.address + a.size {
                        if !(lo..hi).contains(&b) {
                            continue;
                        }
                        let list = if a.read { &mut out.readers } else { &mut out.writers };
                        let fs = list.entry_or(b, Vec::new);
                        if !fs.contains(&va) {
                            fs.push(va);
                        }
                        if a.write && a.read {
                            let fs = out.writers.entry_or(b, Vec::new);
                            if !fs.contains(&va) {
                                fs.push(va);
                            }
                        }
                    }
                    let covered = (a.address..a.address + a.size)
                        .filter(|b| (lo..hi).contains(b))
                        .all(|b| state[(b - lo) as usize]);
                    if a.read && !covered {
                        out.uncovered.push(Uncovered { function: va, ip: *ip, address: a.address, size: a.size });
                    }
                }
                for a in acc.iter().filter(|a| a.write) {
                    for b in a.address..a.address + a.size {
                        if (lo..hi).contains(&b) {
                            state[(b - lo) as usize] = true;
                        }
                    }
                }
            }
        }
    }
    // Addresses of the range that code or data holds, but for an instruction's
    // own absolute memory operand.
    for f in prog.funcs() {
        for ins in f.insns() {
            let i = &ins.i;
            for k in 0..i.op_count() {
                let value = match i.op_kind(k) {
                    OK::Immediate32 | OK::Immediate32to64 | OK::Immediate8to32 => i.immediate(k) as u32,
                    OK::Memory if i.memory_base() != R::None || i.memory_index() != R::None => {
                        i.memory_displacement64() as u32
                    }
                    _ => continue,
                };
                if (lo..hi).contains(&value) {
                    out.pointers.push(Pointer::Code { function: f.entry, ip: ins.ip(), value });
                }
            }
        }
    }
    for s in prog.img.data_sections() {
        let data = prog.img.read(s.va as u64, s.vsize.min(s.raw_size) as u64);
        for (k, w) in data.chunks_exact(4).enumerate() {
            let value = u32::from_le_bytes(w.try_into().unwrap());
            if (lo..hi).contains(&value) {
                out.pointers.push(Pointer::Data { at: s.va + 4 * k as u32, value });
            }
        }
    }
    out
}

fn hexes(v: &[u32]) -> String {
    v.iter().map(|a| format!("{a:08x}")).collect::<Vec<_>>().join(", ")
}

/// `recomp scratch`.
pub fn main(argv: &[String]) -> i32 {
    let [path, lo, hi] = argv else {
        eprintln!("usage: recomp scratch <pe> <start> <end>");
        return 2;
    };
    let parse = |s: &str| u32::from_str_radix(s.trim_start_matches("0x"), 16);
    let (Ok(lo), Ok(hi)) = (parse(lo), parse(hi)) else {
        eprintln!("error: <start> and <end> are hexadecimal addresses");
        return 2;
    };
    let run = || -> Res<Scratch> {
        let img = Image::load(path)?;
        let meta = metadata_for(&img)?;
        let mut prog = Program::new(img, &meta)?;
        prog.discover()?;
        Ok(scratch(&prog, lo, hi))
    };
    let s = match run() {
        Ok(s) => s,
        Err(e) => {
            eprintln!("error: {e}");
            return 1;
        }
    };
    // Runs of bytes with the same writers and readers, a line each.
    let mut bytes: Vec<u32> = s.writers.keys().chain(s.readers.keys()).copied().collect();
    bytes.sort_unstable();
    bytes.dedup();
    let empty = Vec::new();
    let mut k = 0;
    while k < bytes.len() {
        let key = |b: u32| (s.writers.get(&b).unwrap_or(&empty), s.readers.get(&b).unwrap_or(&empty));
        let mut j = k;
        while j + 1 < bytes.len() && bytes[j + 1] == bytes[j] + 1 && key(bytes[j + 1]) == key(bytes[k]) {
            j += 1;
        }
        let (w, r) = key(bytes[k]);
        println!(
            "{:08x}+{}: written by {}; read by {}",
            bytes[k],
            bytes[j] - bytes[k] + 1,
            if w.is_empty() { "none".into() } else { hexes(w) },
            if r.is_empty() { "none".into() } else { hexes(r) }
        );
        k = j + 1;
    }
    for u in &s.uncovered {
        println!(
            "uncovered: {:08x} reads {:08x}+{} before its function {:08x} writes it on every path",
            u.ip, u.address, u.size, u.function
        );
    }
    for (f, slots) in s.indirect.iter() {
        if slots.is_empty() {
            continue;
        }
        let list: Vec<String> = slots
            .iter()
            .map(|d| d.map_or("a register".to_string(), |d| format!("{d:#x}")))
            .collect();
        println!("indirect calls of {f:08x}: [reg+{}]", list.join("], [reg+"));
    }
    for p in &s.pointers {
        match p {
            Pointer::Code { function, ip, value } => {
                println!("pointer: {ip:08x} (in {function:08x}) holds {value:08x}")
            }
            Pointer::Data { at, value } => println!("pointer: data {at:08x} holds {value:08x}"),
        }
    }
    i32::from(!s.uncovered.is_empty() || !s.pointers.is_empty())
}
