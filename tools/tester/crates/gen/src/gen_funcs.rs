//! Whole game functions with their real control flow. A
//! function qualifies if it and every function it calls or tail-jumps to have
//! no switch tables or traps. They are copied byte for byte (relative
//! branches stay valid), with absolute memory operands relocated into ABS and
//! call and tail-jump targets redirected to the copies. A wrapper calls the
//! copy with random registers and pointer-rich stack arguments.

use crate::gen_forms::{excluded, relocate_absolute};
use crate::harness::*;
use crate::isa::{mem_op, mnemonic};
use crate::lines;
use crate::program::{targets, Depths, Function, Image, Kind as K, Program, Sp};
use crate::random::Random;
use crate::templates as t;
use crate::util::OrdMap;
use crate::values::{x87_state, X87Opts};
use iced_x86::{Decoder, DecoderOptions, FlowControl as F, Instruction, MemorySize, OpKind, Register as R};
use std::collections::{BTreeMap, HashMap, HashSet};

const MAX_CLOSURE: usize = 24;
const MAX_BYTES: i64 = 0x3000;
/// How many entries after a switch table's address that are not its targets
/// the copy's table reaches over.
const SWITCH_GAP: i64 = 4;

fn simple(prog: &Program, func: &Function) -> bool {
    if !func.trap_reasons.is_empty() {
        return false;
    }
    for b in &func.blocks {
        if !matches!(b.kind, K::Fall | K::Jmp | K::Jcc | K::Ret | K::Tail | K::Tailcc) {
            return false;
        }
        for i in prog.block_insns(b) {
            if i.flow_control() == F::IndirectCall {
                return false;
            }
            if i.flow_control() == F::Call && i.op0_kind() != OpKind::NearBranch32 {
                return false;
            }
            let mn = mnemonic(i);
            if excluded(mn) && mn != "int3" || i.segment_prefix() == R::GS {
                return false;
            }
            if mn == "popfd" || mn == "popf" {
                return false; // may pop TF from data
            }
        }
    }
    true
}

/// Functions that no random initial state runs to completion, so their tests
/// would compare nothing: a recursion over a table of child indices
/// (00443300), and a loop through word tables reached from its arguments
/// (00648e40).
const EXE: &str = "Civ3Conquests.exe";
const NEEDS_RELATED_INPUTS: [(&str, u32); 2] = [(EXE, 0x00443300), (EXE, 0x00648e40)];

fn arg_addr(k: i64) -> i64 {
    ESP0 - t::ESP_SHIFT + 4 * k
}

/// Arguments that delimit [first, last) and [last, end) ranges of up to 7
/// `step`-byte elements in DATA: `first` and `last` are stack arguments,
/// `end` a field of the object in ecx; `dest` a stack argument for a copy's
/// destination or a fill's value (sometimes 0, which the copies skip).
fn element_range(step: i64, first: i64, last: i64, end: Option<i64>, dest: Option<i64>) -> Con {
    con(move |rng, st| {
        let a = DATA + rng.randrange_step(0x400, 0x4000, 4);
        let b = a + step * rng.randrange(0, 8);
        // The writes in their order; keys that coincide take the place of the
        // first.
        let mut writes: [(i64, i64); 4] = [(0, 0); 4];
        let mut n = 2;
        writes[0] = (arg_addr(first), a);
        writes[1] = (arg_addr(last), b);
        if let Some(e) = end {
            st.regs[ECX] = DATA + rng.randrange_step(0xC000, DATA_SIZE - 0x400, 4);
            let v = b + step * rng.randrange(0, 8);
            writes[n] = (st.regs[ECX] + e, v);
            n += 1;
        }
        if let Some(d) = dest {
            let v = if rng.random() < 0.125 { 0 } else { DATA + rng.randrange_step(0x400, 0x4000, 4) };
            writes[n] = (arg_addr(d), v);
            n += 1;
        }
        for k in 0..n {
            if let Some(j) = (0..k).find(|j| writes[*j].0 == writes[k].0) {
                writes[j].1 = writes[k].1;
                writes[k].0 = -1;
            }
        }
        for (addr, v) in &writes[..n] {
            if *addr != -1 {
                st.write_le(*addr, *v, 4);
            }
        }
    })
}

/// Stack arguments `array` and `count` for 1 to 319 words in DATA, each below
/// `below` (Huffman code lengths, which index a table).
fn small_values(array: i64, count: i64, below: i64) -> Con {
    con(move |rng, st| {
        let a = DATA + rng.randrange_step(0x400, 0x4000, 4);
        let n = rng.randrange(1, 320);
        st.write_le(arg_addr(array), a, 4);
        st.write_le(arg_addr(count), n, 4);
        let out = st.reserve(a, 4 * n as usize);
        for w in out.chunks_exact_mut(4) {
            w.copy_from_slice(&(rng.randrange_to(below) as u32).to_le_bytes());
        }
    })
}

/// A multiple of the element sizes 1 to 8, 10, 12, 14, 16 and 0x348 (840).
const RANGE_STEP: i64 = 1680;

/// Functions whose loops end only for related arguments.
fn related_inputs(key: &(&str, u32)) -> Option<Con> {
    let dest = Some(3);
    let end = Some(8);
    if key.0 == "jgl.dll" {
        return (key.1 == 0x10065e78).then(|| small_values(1, 2, 16));
    }
    Some(match key.1 {
        0x00426990 => element_range(8, 1, 2, end, None),
        0x004ab450 | 0x004ab4c0 | 0x004ab5c0 | 0x004ab6b0 => element_range(0x348, 1, 2, None, dest),
        0x004ed380 => element_range(4, 1, 2, None, None),
        0x004edb80 => element_range(12, 1, 2, end, None),
        0x004edcc0 | 0x004eddf0 | 0x004ede30 => element_range(12, 1, 2, None, dest),
        0x004f0cd0 => element_range(4, 1, 2, end, None),
        0x004c1e90 => element_range(4, 1, 2, None, dest),
        0x0058c330 => element_range(8, 1, 2, None, dest),
        _ => return None,
    })
}

/// Why the wrapper cannot call `func`, if it cannot: case labels and
/// epilogues of other functions that the code-pointer scan found run on their
/// parent's frame, and some code leaves non-locally. With `frame_lea`, `lea
/// esp, [ebp+n]` with ebp known (an epilogue of a frame with an exception
/// registration) does not count as loading esp from memory.
pub fn entry_problem(prog: &Program, func: &Function, ch: &mut Depths, frame_lea: bool) -> Option<&'static str> {
    for (_, depths) in ch.ret_depths(func) {
        if depths.iter().flatten().any(|d| *d != 0) {
            return Some("returns through another stack slot");
        }
    }
    let mut state: HashMap<u32, (Sp, Sp)> = HashMap::new();
    state.insert(func.entry, (Some(0), None));
    let mut work = vec![func.entry];
    while let Some(va) = work.pop() {
        let Some(b) = func.block(va) else { continue };
        let (mut esp, mut ebp) = state[&b.start];
        let insns = prog.block_insns(b);
        for (k, i) in insns.iter().enumerate() {
            if k + 1 == insns.len() && matches!(b.kind, K::Ret | K::Tail | K::Tailcc) {
                break;
            }
            let mn = mnemonic(i);
            let frame = frame_lea && mn == "lea" && i.memory_base() == R::EBP && i.memory_index() == R::None && ebp.is_some();
            if i.op_count() == 2 && i.op0_kind() == OpKind::Register && i.op0_register() == R::ESP && i.op1_kind() == OpKind::Memory && !frame
                || mn == "pop" && i.op0_register() == R::ESP
            {
                return Some("loads esp from memory");
            }
            (esp, ebp) = if ch.is_chkstk_call(i) { (None, None) } else { ch.step(i, esp, ebp) };
            if esp.is_some_and(|e| e > 0) {
                return Some("pops its return address");
            }
        }
        for t in &b.succs {
            if !state.contains_key(t) {
                state.insert(*t, (esp, ebp));
                work.push(*t);
            }
        }
    }
    None
}

/// What `function_info` finds of a function.
pub struct FunctionInfo {
    pub lo: i64,
    pub raw: Vec<u8>,
    /// offset -> (opcode bytes before the 32-bit offset, target), in the order found.
    pub branches: OrdMap<i64, (Vec<u8>, i64)>,
    pub has_x87: bool,
    /// Relocated address -> the game's initial bytes there, in the order found.
    pub globals: OrdMap<i64, Vec<u8>>,
    pub problem: Option<&'static str>,
    /// Offset of the table's address in the jump -> targets (None: no target).
    pub tables: BTreeMap<i64, Vec<Option<i64>>>,
    pub starts: BTreeMap<i64, i64>,
    pub indexes: BTreeMap<i64, Vec<u8>>,
    pub code: BTreeMap<i64, i64>,
    /// A jump through a register (`jmp edx`), by its offset -> its targets, which the
    /// function's code loads as addresses (`lea edx, [target]`): those loads' fields, by
    /// offset -> the target, are the copy's own labels.
    pub reg_jumps: BTreeMap<i64, Vec<i64>>,
    pub local: BTreeMap<i64, i64>,
}

/// `function_info`'s `relocate`: an instruction's bytes in the copy and the
/// initial values of the globals it relocated.
pub type Relocate<'a> = &'a dyn Fn(&Image, &Instruction, &[u8]) -> (Vec<u8>, Vec<(i64, Vec<u8>)>);

fn offsets(img: &Image, i: &Instruction) -> iced_x86::ConstantOffsets {
    let raw = img.read(i.ip32() as i64, i.len() as i64);
    let mut dec = Decoder::with_ip(32, raw, i.ip(), DecoderOptions::NONE);
    let again = dec.decode();
    dec.get_constant_offsets(&again)
}

/// A copy of a function (one whose code is simple, or with switch tables), or
/// None if it cannot be copied.
pub fn function_info(
    prog: &Program,
    func: &Function,
    ch: &mut Depths,
    relocate: Option<Relocate>,
    max_bytes: i64,
    frame_lea: bool,
    pointers: &HashSet<u32>,
) -> Option<FunctionInfo> {
    let img = &prog.img;
    let lo = func.blocks.iter().map(|b| b.start as i64).min().unwrap();
    let hi = func.blocks.iter().filter(|b| !b.insns.is_empty()).map(|b| prog.last(b).next_ip32() as i64).max().unwrap();
    if hi - lo > max_bytes {
        return None;
    }
    let mut raw = img.read(lo, hi - lo).to_vec();
    let mut branches: OrdMap<i64, (Vec<u8>, i64)> = OrdMap::default();
    let mut tables: BTreeMap<i64, Vec<Option<i64>>> = BTreeMap::new();
    let mut starts: BTreeMap<i64, i64> = BTreeMap::new();
    let mut indexes: BTreeMap<i64, Vec<u8>> = BTreeMap::new();
    let mut code: BTreeMap<i64, i64> = BTreeMap::new();
    let mut reg_jumps: BTreeMap<i64, Vec<i64>> = BTreeMap::new();
    let mut local: BTreeMap<i64, i64> = BTreeMap::new();
    let mut has_x87 = false;
    let mut globals: OrdMap<i64, Vec<u8>> = OrdMap::default();
    for b in &func.blocks {
        let insns = prog.block_insns(b);
        // A jump through a vtable whose place the function has just written resolves to that
        // slot's function, outside this one (map_base_destruct's tail jump): it is copied as the
        // indirect jump it is.
        let outside = b.switch.iter().all(|t| !(lo..hi).contains(&(*t as i64)));
        let through_register = b.kind == K::Jmpi && prog.last(b).op0_kind() == OpKind::Register;
        if b.kind == K::Jmpi && !b.switch.is_empty() && !outside && through_register {
            // The targets the CFG resolved, each of this function; the loads of their
            // addresses are found below.
            if b.switch.iter().any(|t| !(lo..hi).contains(&(*t as i64))) {
                return None;
            }
            let last = prog.last(b);
            let mut targets: Vec<i64> = b.switch.iter().map(|t| *t as i64).collect();
            targets.sort_unstable();
            targets.dedup();
            reg_jumps.insert(last.ip32() as i64 - lo, targets);
        } else if b.kind == K::Jmpi && !b.switch.is_empty() && !outside {
            // The table's entries in order, as far as they are the switch's
            // targets (the CFG resolved them, and keeps each target once).
            let last = prog.last(b);
            let co = offsets(img, last);
            let table = last.memory_displacement64() as i64 & M32;
            let switch: HashSet<i64> = b.switch.iter().map(|v| *v as i64).collect();
            if co.displacement_size() != 4 || !(lo <= *switch.iter().min().unwrap() && *switch.iter().max().unwrap() < hi) {
                return None;
            }
            let mut entries: Vec<Option<i64>> = Vec::new();
            while img.contains(table + 4 * entries.len() as i64 + 3) && switch.contains(&img.u32(table + 4 * entries.len() as i64)) {
                entries.push(Some(img.u32(table + 4 * entries.len() as i64)));
            }
            // Some jumps index around their table's address rather than from
            // it: memcpy's go back from its end with a negated count, or skip
            // an entry that their index never is. Entries before the address
            // that the targets lack are looked for first, then those after it
            // beyond entries that are not targets (None in the copy).
            let mut found: HashSet<i64> = entries.iter().flatten().copied().collect();
            let mut before: Vec<Option<i64>> = Vec::new();
            while found != switch
                && before.len() < switch.len()
                && img.contains(table - 4 * before.len() as i64 - 4)
                && switch.contains(&img.u32(table - 4 * before.len() as i64 - 4))
            {
                let v = img.u32(table - 4 * before.len() as i64 - 4);
                before.insert(0, Some(v));
                found.insert(v);
            }
            if found != switch {
                let from = entries.len() as i64;
                for k in from..from + SWITCH_GAP {
                    if !img.contains(table + 4 * k + 3) {
                        break;
                    }
                    let v = img.u32(table + 4 * k);
                    entries.push(switch.contains(&v).then_some(v));
                    found.insert(v);
                    if found.is_superset(&switch) {
                        break;
                    }
                }
                while entries.last() == Some(&None) {
                    entries.pop();
                }
                while !entries.is_empty() && img.contains(table + 4 * entries.len() as i64 + 3) && switch.contains(&img.u32(table + 4 * entries.len() as i64)) {
                    entries.push(Some(img.u32(table + 4 * entries.len() as i64)));
                }
            }
            let at = last.ip32() as i64 - lo + co.displacement_offset() as i64;
            let total = before.len() + entries.len();
            if !before.is_empty() {
                starts.insert(at, before.len() as i64);
            }
            let mut all = before;
            all.extend(entries);
            tables.insert(at, all);
            for load in &insns[..insns.len() - 1] {
                if load.op_count() != 2
                    || load.op_kind(1) != OpKind::Memory
                    || load.memory_size() != MemorySize::UInt8
                    || load.memory_base() == R::None
                    || load.memory_index() != R::None
                {
                    continue;
                }
                let place = load.memory_displacement64() as i64 & M32;
                let lco = offsets(img, load);
                if lco.displacement_size() != 4 || !img.contains(place) {
                    continue;
                }
                let mut data = Vec::new();
                while data.len() < 0x100 && img.contains(place + data.len() as i64) && (img.read(place + data.len() as i64, 1)[0] as usize) < total {
                    data.push(img.read(place + data.len() as i64, 1)[0]);
                }
                indexes.insert(load.ip32() as i64 - lo + lco.displacement_offset() as i64, data);
            }
        }
        for (k, i) in insns.iter().enumerate() {
            let off = (i.ip32() as i64 - lo) as usize;
            let len = i.len();
            let mn = mnemonic(i);
            if mn.starts_with('f') {
                has_x87 = true;
            }
            let tail = k + 1 == insns.len() && matches!(b.kind, K::Tail | K::Tailcc);
            if i.flow_control() == F::Call || tail {
                // Short tail jumps could not reach the target's copy.
                let n = len as i64 - 4;
                if !((raw[off] == 0xE8 || raw[off] == 0xE9) && n == 1 || raw[off] == 0x0F && n == 2) {
                    return None;
                }
                branches.insert(off as i64, (raw[off..off + n as usize].to_vec(), i.near_branch32() as i64));
                continue;
            }
            let old = raw[off..off + len].to_vec();
            let new = if let Some(rel) = relocate {
                let (new, init) = rel(img, i, &old);
                for (a, data) in init {
                    globals.insert(a, data);
                }
                new
            } else {
                let new = relocate_absolute(&old);
                if new != old {
                    let mo = mem_op(i).unwrap();
                    if img.contains(mo.disp) {
                        globals.insert(game_place(mo.disp), img.read(mo.disp, mo.size.max(4)).to_vec());
                    }
                }
                new
            };
            if new.len() != len {
                return None;
            }
            raw[off..off + len].copy_from_slice(&new);
            if !pointers.is_empty()
                && i.op_count() != 0
                && (0..i.op_count()).any(|k| i.op_kind(k) == OpKind::Immediate32)
                && pointers.contains(&i.immediate32())
            {
                let co = offsets(img, i);
                code.insert(off as i64 + co.immediate_offset() as i64, i.immediate32() as i64);
            }
        }
    }
    // The loads of a register jump's targets, `lea r, [target]` and `mov r, target`: every
    // address of one of the function's blocks that it loads, which a jump through a register
    // can reach, whether or not the CFG resolved it as one.
    if !reg_jumps.is_empty() {
        let starts: HashSet<i64> = func.blocks.iter().map(|b| b.start as i64).collect();
        for b in &func.blocks {
            for i in prog.block_insns(b) {
                let co = offsets(img, i);
                let off = i.ip32() as i64 - lo;
                if i.op_count() == 2 && i.op1_kind() == OpKind::Memory && i.memory_base() == R::None && i.memory_index() == R::None
                    && co.displacement_size() == 4 && starts.contains(&(i.memory_displacement64() as i64 & M32))
                {
                    local.insert(off + co.displacement_offset() as i64, i.memory_displacement64() as i64 & M32);
                } else if i.op_count() == 2 && i.op1_kind() == OpKind::Immediate32 && starts.contains(&(i.immediate32() as i64)) {
                    local.insert(off + co.immediate_offset() as i64, i.immediate32() as i64);
                }
            }
        }
        let loaded: Vec<i64> = local.values().copied().collect();
        for targets in reg_jumps.values_mut() {
            // Each target's address is loaded somewhere, or the copy would jump to the game's.
            if !targets.iter().all(|t| loaded.contains(t)) {
                return None;
            }
            targets.extend(loaded.iter().copied());
            targets.sort_unstable();
            targets.dedup();
        }
    }
    let problem = entry_problem(prog, func, ch, frame_lea);
    Some(FunctionInfo { lo, raw, branches, has_x87, globals, problem, tables, starts, indexes, code, reg_jumps, local })
}

pub fn label(exe: &str, va: i64, prefix: &str) -> String {
    format!("{prefix}_{}_{va:08x}", exe.split('.').next().unwrap())
}

/// A copy of a game function, entered at label(exe, va, prefix); its calls
/// and tail jumps go to the copies of the targets, labelled with `callees`,
/// as do the entries it takes of function_info's `pointers`, and its switch
/// tables follow it, of its own case labels, with their byte tables of
/// indexes.
pub fn copy_snippet(exe: &str, va: i64, info: &FunctionInfo, prefix: &str, callees: &str) -> Snippet {
    let (lo, raw) = (info.lo, &info.raw);
    let name = label(exe, va, prefix);
    let mut cases: HashSet<i64> = info.tables.values().flatten().flatten().map(|t| t - lo).collect();
    cases.extend(info.local.values().map(|t| t - lo));
    let mut lines = Vec::new();
    let mut pos = 0i64;
    let entry_off = va - lo;
    // A switch's `jmp [reg*4+table]` starts 3 bytes before the table's address; a jump
    // through a register is labelled by its own offset.
    let mut jumps: HashMap<i64, i64> = info.tables.keys().map(|off| (off - 3, *off)).collect();
    jumps.extend(info.reg_jumps.keys().map(|off| (*off, *off)));
    let mut marks: Vec<i64> = info.branches.iter().map(|(o, _)| *o).collect();
    marks.extend(info.tables.keys());
    marks.extend(info.indexes.keys());
    marks.extend(info.code.keys());
    marks.extend(info.local.keys());
    marks.extend(cases.iter());
    marks.extend(jumps.keys());
    marks.push(entry_off);
    marks.sort_unstable();
    marks.dedup();
    for off in marks {
        if off > pos {
            lines.push(byte_line(&raw[pos as usize..off as usize]));
            pos = off;
        }
        if off == entry_off {
            lines.push(format!("{name}:"));
        }
        if let Some(j) = jumps.get(&off) {
            lines.push(format!("{name}_j{j:x}:"));
        }
        if cases.contains(&off) {
            lines.push(format!("{name}_c{off:x}:"));
        }
        if let Some((op, target)) = info.branches.get(&off) {
            lines.push(byte_line(op));
            lines.push(format!(".long {} - . - 4", label(exe, *target, callees)));
            pos = off + op.len() as i64 + 4;
        } else if info.tables.contains_key(&off) {
            lines.push(format!(".long {name}_t{off:x}"));
            pos = off + 4;
        } else if info.indexes.contains_key(&off) {
            lines.push(format!(".long {name}_b{off:x}"));
            pos = off + 4;
        } else if let Some(target) = info.code.get(&off) {
            lines.push(format!(".long {}", label(exe, *target, callees)));
            pos = off + 4;
        } else if let Some(target) = info.local.get(&off) {
            lines.push(format!(".long {name}_c{:x}", target - lo));
            pos = off + 4;
        }
    }
    if (pos as usize) < raw.len() {
        lines.push(byte_line(&raw[pos as usize..]));
    }
    for (off, entries) in &info.tables {
        lines.push(".p2align 2, 0xcc".to_owned());
        let start = *info.starts.get(off).unwrap_or(&0);
        for (k, target) in entries.iter().enumerate() {
            if k as i64 == start {
                lines.push(format!("{name}_t{off:x}:"));
            }
            lines.push(match target {
                Some(t) => format!(".long {name}_c{:x}", t - lo),
                None => ".long 0".to_owned(),
            });
        }
        if start == entries.len() as i64 {
            lines.push(format!("{name}_t{off:x}:"));
        }
    }
    for (off, data) in &info.indexes {
        lines.push(format!("{name}_b{off:x}:"));
        if !data.is_empty() {
            lines.push(byte_line(data));
        }
    }
    let mut switches = Vec::new();
    for (off, targets) in &info.reg_jumps {
        switches.push((format!("{name}_j{off:x}"), targets.iter().map(|t| format!("{name}_c{:x}", t - lo)).collect()));
    }
    for (off, entries) in &info.tables {
        let mut seen = HashSet::new();
        let targets: Vec<String> = entries.iter().flatten().filter(|t| seen.insert(**t)).map(|t| format!("{name}_c{:x}", t - lo)).collect();
        switches.push((format!("{name}_j{off:x}"), targets));
    }
    Snippet { lines, name, switches, copy_of: Some((lo, entry_off, raw.len() as i64)), ..Snippet::default() }
}

/// The game's initial values of the globals a function reads (constants such
/// as 2.0 or pi in CRT code).
pub fn globals_init(init: Vec<(i64, Vec<u8>)>) -> Con {
    con(move |_, st| {
        for (a, data) in &init {
            st.write(*a, data);
        }
    })
}

fn pointer_regs(rng: &mut Random, st: &mut crate::state::State) {
    for r in 0..8 {
        if r != ESP && rng.random() < 0.5 {
            st.regs[r] = DATA + rng.randrange(0x400, DATA_SIZE - 0x400) & !3;
        }
    }
}

pub type Key = (&'static str, u32);

/// {(module, entry): function_info(...)} for every function whose closure of
/// callees and tail-jump targets is simple.
fn collect(programs: &[Program]) -> HashMap<Key, FunctionInfo> {
    let mut out = HashMap::new();
    for prog in programs {
        let mut ok: HashSet<u32> = prog.functions.iter().filter(|f| simple(prog, f)).map(|f| f.entry).collect();
        loop {
            // Drop functions that call or tail-jump to unqualified ones.
            let before = ok.len();
            let snapshot: Vec<u32> = ok.iter().copied().collect();
            for va in snapshot {
                if targets(prog.function(va).unwrap()).iter().any(|t| !ok.contains(t)) {
                    ok.remove(&va);
                }
            }
            if ok.len() == before {
                break;
            }
        }
        let mut ch = Depths::new(prog);
        for va in ok {
            if let Some(info) = function_info(prog, prog.function(va).unwrap(), &mut ch, None, MAX_BYTES, false, &HashSet::new()) {
                out.insert((prog.exe, va), info);
            }
        }
    }
    out
}

/// The tests, and why each sampled function without a test of its own has none (it
/// may still be in the call tree of a tested one).
pub fn generate(programs: &[Program], rng: &mut Random, n: usize) -> (Vec<Test>, Vec<(Key, String)>) {
    let funcs = collect(programs);
    let mut copies: HashMap<Key, Snip> = HashMap::new();
    let closure = |key: Key| -> Vec<Key> {
        let mut seen: Vec<Key> = Vec::new();
        let mut work = vec![key];
        while let Some(k) = work.pop() {
            if seen.contains(&k) {
                continue;
            }
            seen.push(k);
            work.extend(funcs[&k].branches.iter().map(|(_, (_, t))| (k.0, *t as u32)));
        }
        seen
    };
    let mut tests = Vec::new();
    let mut untested = Vec::new();
    let mut keys: Vec<Key> = funcs.keys().copied().collect();
    keys.sort_unstable();
    for j in rng.sample_indices(keys.len(), n.min(keys.len())) {
        let key = keys[j];
        if let Some(why) = funcs[&key].problem {
            untested.push((key, why.to_owned()));
            continue;
        }
        if NEEDS_RELATED_INPUTS.contains(&key) {
            untested.push((key, "needs related inputs".to_owned()));
            continue;
        }
        let cl = closure(key);
        if cl.len() > MAX_CLOSURE {
            untested.push((key, format!("calls more than {MAX_CLOSURE} functions")));
            continue;
        }
        let mut deps = Vec::with_capacity(cl.len());
        for k in &cl {
            deps.push(copies.entry(*k).or_insert_with(|| copy_snippet(k.0, k.1 as i64, &funcs[k], "G", "G").share()).clone());
        }
        let has_x87 = cl.iter().any(|k| funcs[k].has_x87);
        let (exe, va) = key;
        let target = label(exe, va as i64, "G");
        let ret = format!("R_{target}");
        let mut lines = lines!["popfd"];
        lines.extend(t::save_esp(true));
        lines.push(format!("call {target}"));
        lines.push(format!("{ret}:"));
        lines.extend(t::restore_esp(true));
        lines.push("ret".to_owned());
        let snip = Snippet { lines, deps, ..Snippet::default() }.share();
        let opts = OPT_FUNC | OPT_SMALL_FILL | if has_x87 { OPT_X87 | OPT_NAN_ANY | OPT_FP_FILL } else { 0 };
        let mut init: OrdMap<i64, Vec<u8>> = OrdMap::default();
        for k in &cl {
            for (a, data) in funcs[k].globals.iter() {
                init.insert(*a, data.clone());
            }
        }
        let init = globals_init(init.items);
        // x87 arguments: a few registers may be in use on entry. C1 starts
        // clear.
        let x87 = has_x87.then(|| x87_state(0, 3, X87Opts { c1: false, ..X87Opts::default() }));
        let related = related_inputs(&key);
        let mut cons = vec![con(pointer_regs), init.clone()];
        cons.extend(related.iter().cloned());
        let g = StateGen::with(cons, x87.clone(), false);
        // Most functions that random states do not end loop over element
        // ranges like those of RELATED_INPUTS, which the reserve states make
        // for any element size that divides RANGE_STEP.
        let reserve = if related.is_some() {
            g.clone()
        } else {
            StateGen::with(vec![con(pointer_regs), init, element_range(RANGE_STEP, 1, 2, Some(8), Some(3))], x87, false)
        };
        let mut test = Test::new(snip, "funcs", format!("function {exe}:{va:08x}"), format!("call {exe}:{va:08x} ({} functions)", cl.len()), g)
            .opts(opts)
            .nstates(24);
        test.reserve = 72;
        test.reserve_gen = Some(reserve);
        test.ret_label = ret;
        test.functions = cl;
        tests.push(test);
    }
    (tests, untested)
}
