//! Static check of the game code against the recompiler's design assumptions:
//! code that returns through a stack slot other than the one its caller's call
//! wrote (the recompiler finds these too, stack.rs), reads flags at function entry,
//! consumes a flag its producer leaves undefined (the lifter's choice for those is
//! its own), or sets the x87 precision control to something other than 53 bits, or
//! where that is not known statically.

use civ3_engine::dbt::{Engine, Mode, Watch, X87};
use civ3_engine::driver::{self, Layout};
use civ3_engine::results::TextSink;
use civ3_gen::harness::{CODE_BASE, Snippet};
use civ3_gen::isa::{self, MemOp};
use civ3_gen::pyrandom::Random;
use civ3_recomp::cfg::{Block, Function, Insn, Program};
use civ3_recomp::emit::analyze_flags;
use civ3_recomp::lift::{FLAGS, Liveness, entry_flags_read, flag_names, flag_rw, iced_flag, instruction_text};
use civ3_recomp::metadata::{Metadata, metadata_for};
use civ3_recomp::pe::{Image, Section};
use civ3_recomp::stack::StackDepths;
use civ3_recomp::testlift::{GAME_FILES, discover};
use civ3_recomp::util::{FxMap, Res};
use iced_x86::{FlowControl as F, Mnemonic as M, OpKind, Register as R};
use std::collections::{BTreeMap, BTreeSet};
use std::io::{Read, Write};
use std::os::fd::FromRawFd;
use std::path::Path;

/// Category -> what it found, as both checks leave it.
pub type Issues = BTreeMap<String, Vec<String>>;

const THREADS: usize = 8;
const SETS: &str = "sets x87 precision control other than 53 bits";
const UNKNOWN: &str = "x87 precision control not known statically";

/// Stack bytes popped by each HLE import (stdcall argument counts).
fn hle_arg_bytes(root: &Path) -> FxMap<String, i64> {
    let api = regex::Regex::new(r#"HLE_API\("[^"]*",\s*(\w+),\s*(\d+)\)"#).unwrap();
    let api_as = regex::Regex::new(r#"HLE_API_AS\("[^"]*",\s*"([^"]*)",\s*\w+,\s*(\d+)\)"#).unwrap();
    let cdecl = regex::Regex::new(r#"HLE_CDECL(?:_AS)?\("[^"]*",\s*"?(\w+)"?"#).unwrap();
    let mut out = FxMap::default();
    let dir = root.join("hle").join("src");
    for entry in std::fs::read_dir(&dir).unwrap_or_else(|e| crate::die(&format!("{}: {e}", dir.display()))) {
        let path = entry.unwrap().path();
        if path.extension().is_none_or(|e| e != "cpp") {
            continue;
        }
        let text = std::fs::read_to_string(&path).unwrap_or_else(|e| crate::die(&format!("{}: {e}", path.display())));
        for c in api.captures_iter(&text).chain(api_as.captures_iter(&text)) {
            out.insert(c[1].to_owned(), 4 * c[2].parse::<i64>().unwrap());
        }
        for c in cdecl.captures_iter(&text) {
            out.insert(c[1].to_owned(), 0);
        }
    }
    out
}

pub struct Checker<'a> {
    prog: &'a Program,
    exe: &'a str,
    depths: StackDepths<'a>,
    pub issues: Issues,
    ret_deltas: FxMap<u32, BTreeSet<(i64, u32)>>,
    tail_deltas: Vec<(u32, u32, u32, i64)>,
}

impl<'a> Checker<'a> {
    pub fn new(prog: &'a Program, exe: &'a str, imports: FxMap<String, i64>) -> Self {
        let mut depths = StackDepths::new(prog);
        depths.import_bytes = imports;
        Checker { prog, exe, depths, issues: Issues::new(), ret_deltas: FxMap::default(), tail_deltas: Vec::new() }
    }

    fn issue(&mut self, category: &str, line: String) {
        self.issues.entry(category.to_owned()).or_default().push(line);
    }

    /// Takes the function's depths at its returns and tail jumps.
    pub fn stack(&mut self, f: &Function) {
        let (rets, tails) = self.depths.walk(f);
        let deltas = self.ret_deltas.entry(f.entry).or_default();
        for (ip, depths) in rets.iter() {
            deltas.extend(depths.iter().flatten().map(|d| (*d, *ip)));
        }
        let mut tails: Vec<(u32, u32, i64)> = tails.into_iter().collect();
        tails.sort_unstable();
        self.tail_deltas.extend(tails.into_iter().map(|(ip, target, d)| (f.entry, ip, target, d)));
    }

    /// A ret must find the return address its caller's call pushed: at esp +0 for
    /// a called function, at the jumper's depth for a function entered by a tail
    /// jump. Otherwise the CPU returns elsewhere (to the caller's caller,
    /// typically) while the lifted ret returns to its C++ caller.
    pub fn returns(&mut self, called: &BTreeSet<u32>) {
        let exe = self.exe;
        let mut slots = Vec::new();
        let mut tails = Vec::new();
        for va in called {
            for (d, ip) in self.ret_deltas.get(va).into_iter().flatten() {
                if *d != 0 {
                    slots.push(format!("{exe}:{va:08x}: {ip:08x} ret with esp {d:+}"));
                }
            }
        }
        for (src, ip, target, d) in &self.tail_deltas {
            for (r, rip) in self.ret_deltas.get(target).into_iter().flatten() {
                if d + r != 0 {
                    tails.push(format!("{exe}:{src:08x}: {ip:08x} jumps to {target:08x} with esp {d:+}; its ret at {rip:08x} has esp {r:+}"));
                }
            }
        }
        for line in slots {
            self.issue("called function returns through another stack slot", line);
        }
        for line in tails {
            self.issue("tail-called function returns through another stack slot", line);
        }
    }

    /// `live` is the function's final flag liveness (`flag_lifters`), which counts
    /// flags read on entry by callees, also transitively.
    pub fn flags(&mut self, f: &Function, live: &Liveness) {
        let (prog, exe) = (self.prog, self.exe);
        let read = entry_flags_read(prog, f, live);
        if read != 0 {
            let names = flag_names(read).join(", ");
            self.issue("reads flags at function entry (passed in c.rflags for direct calls)", format!("{exe}:{:08x}: {names}", f.entry));
        }
        // Forward: which producers may have left each flag undefined, by address.
        type State = [BTreeSet<u32>; 5];
        let mut producers: FxMap<u32, &Insn> = FxMap::default();
        let mut state_in: FxMap<u32, State> = FxMap::default();
        state_in.insert(f.entry, State::default());
        let mut work = vec![f.entry];
        let mut done: FxMap<u32, State> = FxMap::default();
        while let Some(va) = work.pop() {
            let mut st = state_in[&va].clone();
            if done.get(&va) == Some(&st) {
                continue;
            }
            done.insert(va, st.clone());
            // A switch target that does not decode.
            let Some(b) = f.block(va) else { continue };
            for ins in &b.insns {
                let i = &ins.i;
                let mn = ins.mn_name();
                let (rd, _) = flag_rw(prog, f, ins);
                if !matches!(ins.mn(), M::Pushfd | M::Pushf) {
                    for (k, name) in FLAGS.iter().enumerate() {
                        if rd & (1 << k) == 0 {
                            continue;
                        }
                        for p in &st[k] {
                            let line = format!(
                                "{exe}:{:08x}: {:08x} {} reads {} left undefined by {p:08x} {}",
                                f.entry,
                                ins.ip(),
                                instruction_text(i),
                                name.to_uppercase(),
                                instruction_text(&producers[p].i)
                            );
                            self.issues.entry("consumes an undefined flag".to_owned()).or_default().push(line);
                        }
                    }
                }
                if matches!(i.flow_control(), F::Call | F::IndirectCall) {
                    st = State::default();
                    continue;
                }
                if i.rflags_modified() == 0 {
                    continue;
                }
                let bits = isa::op_bits(i, 0);
                let counted = isa::is_shift(mn) || isa::is_rotate(mn) || matches!(mn, "shld" | "shrd");
                let cond = counted && isa::shift_count(i).is_none();
                let undefined = if cond {
                    (1..32).fold(0, |u, c| u | isa::undefined_flags(mn, bits, Some(c)))
                } else {
                    isa::undefined_flags(mn, bits, if counted { isa::shift_count(i) } else { None })
                };
                for k in 0..FLAGS.len() {
                    if i.rflags_modified() & iced_flag(k) == 0 {
                        continue;
                    }
                    if undefined & (1 << k) != 0 {
                        if !cond {
                            st[k].clear();
                        }
                        st[k].insert(ins.ip());
                        producers.insert(ins.ip(), ins);
                    } else if !cond {
                        st[k].clear();
                    }
                }
            }
            for s in &b.succs {
                let merged = match state_in.get(s) {
                    None => st.clone(),
                    Some(prev) => std::array::from_fn(|k| prev[k].union(&st[k]).copied().collect()),
                };
                if state_in.get(s) != Some(&merged) {
                    state_in.insert(*s, merged);
                    work.push(*s);
                }
            }
        }
    }
}

const RUNS: u32 = 12;
/// Runs that must reach a site for what it loads to count as known.
const MIN_HITS: usize = 4;
const MAX_DEPTH: u32 = 3;
const STACK: u32 = 0x7F00_0000;
const STACK_SIZE: u32 = 0x10000;
/// Return addresses (random within, as code entered by a jump finds its caller's
/// data at [esp]): nothing here is code, so reaching one stops the run.
const MAGIC: u32 = 0x7FFE_0000;
const MAGIC_SIZE: u32 = 0x20000;
/// Precision 53, 64 and 24 bits, also with other rounding modes, so that code that
/// keeps the caller's precision shows.
const INITIAL_CW: [u16; 6] = [0x027F, 0x037F, 0x007F, 0x0E7F, 0x0F7F, 0x087F];
const PC_NAMES: [&str; 4] = ["24", "reserved", "53", "64"];
/// Blocks, where Python's Unicorn counted 200000 instructions: a block has at least
/// one, so no run stops sooner than there. On the game no run comes near either.
const LIMIT: u64 = 200_000;

/// (run, initial control word, loaded control word) of one time a site ran.
type Hit = (u32, u16, u16);

/// Random, a pointer into the stack, so that most dereferences work, or the high
/// half of a double that is NaN, infinite, huge, tiny or near 1. No small constants:
/// a value repeated across runs would look like a constant control word.
fn rand_word(rng: &mut Random, esp: u32) -> u32 {
    let r = rng.random();
    if r < 0.3 {
        return (esp as i64 + rng.randrange_step(-0x400, 0x400, 4)) as u32;
    }
    if r < 0.45 {
        let exp = rng.choice(&[0x7FFu32, 0x7FE, 0x43E, 0x3FF, 0x001]);
        let sign = rng.getrandbits_u64(1) as u32;
        return sign << 31 | exp << 20 | rng.getrandbits_u64(20) as u32;
    }
    rng.getrandbits_u64(32) as u32
}

/// (mantissa, sign and exponent) of a random x87 register value.
fn rand_f80(rng: &mut Random) -> (u64, u16) {
    let sign = (rng.getrandbits_u64(1) as u16) << 15;
    if rng.randrange_to(4) == 0 {
        return (rng.choice(&[1u64 << 63, 3u64 << 62]), sign | 0x7FFF); // infinity or NaN
    }
    let exp = rng.choice(&[0x3FFFu16 - 20, 0x3FFF, 0x3FFF + 20, 0x3FFF + 63, 0x3FFF + 1000]);
    (1 << 63 | rng.getrandbits_u64(63), sign | exp)
}

/// What the watch's hook keeps of the runs.
struct Recorder {
    operands: FxMap<u32, MemOp>,
    mem: *const u8,
    mapped: [(u32, u32); 3],
    run: u32,
    cw0: u16,
    hits: FxMap<u32, Vec<Hit>>,
}

impl Recorder {
    fn is_mapped(&self, a: u32) -> bool {
        self.mapped.iter().any(|(base, size)| a.wrapping_sub(*base) < *size)
    }

    fn at_site(&mut self, site: u32, regs: &[u32; 8]) {
        let m = &self.operands[&site];
        let mut ea = m.disp as u32;
        if let Some(b) = m.base {
            ea = ea.wrapping_add(regs[b]);
        }
        if let Some(x) = m.index {
            ea = ea.wrapping_add(regs[x].wrapping_mul(m.scale as u32));
        }
        // Otherwise the instruction faults, and has loaded nothing.
        if self.is_mapped(ea) && self.is_mapped(ea.wrapping_add(1)) {
            let cw = unsafe { self.mem.add(ea as usize).cast::<u16>().read_unaligned() };
            self.hits.entry(site).or_default().push((self.run, self.cw0, cw));
        }
    }
}

/// Runs game code on the native engine, in a process of its own: its translations,
/// signals and guest memory are per process. Each run starts with the program's
/// image, a stack of random words and no other memory.
struct Runner {
    recorder: Box<Recorder>,
    code_fd: i32,
    base: u32,
    size: u32,
    /// What each function's runs found, by site: every site runs under watch, and
    /// a run depends only on the function and the seed.
    done: FxMap<(u32, u32), FxMap<u32, Vec<Hit>>>,
}

impl Runner {
    /// On the thread that will run them.
    fn new(prog: &Program, sites: impl Iterator<Item = u32>) -> Runner {
        let (code_fd, size) = driver::code_file(&prog.img.mem);
        let base = prog.img.base;
        let layout = Layout { code_base: base, code_fd, code_size: size, fs_base: 0, regions: [Vec::new(), Vec::new()], image: Vec::new() };
        driver::setup(layout, Box::new(TextSink::new()));
        let gl = driver::g();
        // A wild pointer stops a run, as it does on a map of only these regions.
        gl.fill.no_demand = true;
        let pages: Vec<u32> = [(STACK, STACK_SIZE), (MAGIC, MAGIC_SIZE)].iter().flat_map(|(b, n)| (*b..*b + *n).step_by(0x1000)).collect();
        gl.reference.keep_pages(&pages);
        let mut operands = FxMap::default();
        let mut watched = std::collections::HashSet::new();
        for site in sites {
            let i = &prog.decode(site as u64).expect("a site's instruction").i;
            operands.insert(site, isa::mem_op(i).expect("a site's memory operand"));
            watched.insert(site);
        }
        let mut recorder = Box::new(Recorder {
            operands,
            mem: gl.reference.mem,
            mapped: [(base, size), (STACK, STACK_SIZE), (MAGIC, MAGIC_SIZE)],
            run: 0,
            cw0: 0,
            hits: FxMap::default(),
        });
        let at: *mut Recorder = &mut *recorder;
        gl.engine.watch = Watch { sites: watched, hook: Box::new(move |site, regs| unsafe { (*at).at_site(site, regs) }) };
        Runner { recorder, code_fd, base, size, done: FxMap::default() }
    }

    /// Puts back what a run may have changed, and writes the state of a new one.
    fn prepare(&self, rng: &mut Random) -> ([u32; 8], u64, [(u64, u16); 3]) {
        let side = &driver::g().reference;
        // Private, so that the guest's writes leave the code the translator reads,
        // and mapped anew, as most runs touch few of the image's pages.
        let at = unsafe {
            libc::mmap(side.at(self.base).cast(), self.size as usize, libc::PROT_READ | libc::PROT_WRITE, libc::MAP_PRIVATE | libc::MAP_FIXED, self.code_fd, 0)
        };
        assert!(at != libc::MAP_FAILED, "cannot map the image");
        unsafe {
            std::ptr::write_bytes(side.at(MAGIC), 0, MAGIC_SIZE as usize);
            std::ptr::write_bytes(side.at(STACK), 0, STACK_SIZE as usize / 2);
        }
        let ret = MAGIC + rng.randrange_to(MAGIC_SIZE as i64) as u32;
        let esp = STACK + STACK_SIZE / 2;
        for k in 0..STACK_SIZE / 8 {
            let word = rand_word(rng, esp);
            let word = if k == 0 { ret } else { word };
            unsafe { side.at(esp + 4 * k).cast::<u32>().write_unaligned(word) };
        }
        // In the context's order, in which Python drew them too.
        let regs: [u32; 8] = std::array::from_fn(|k| if k == 4 { esp } else { rand_word(rng, esp) });
        let zf = rng.choice(&[0u64, 0x40]);
        let cf = rng.choice(&[0u64, 1]);
        // Math helpers take operands on the x87 stack; NaN, infinities and huge
        // values reach their error paths.
        let st: [(u64, u16); 3] = std::array::from_fn(|_| rand_f80(rng));
        (regs, 0x202 | zf | cf, st)
    }

    fn run(&mut self, entry: u32, seed: u32) {
        self.recorder.hits = FxMap::default();
        for k in 0..RUNS {
            let mut rng = Random::from_str(&format!("{seed}:{entry}:{k}"));
            let cw0 = INITIAL_CW[k as usize % INITIAL_CW.len()];
            let (regs, flags, st) = self.prepare(&mut rng);
            let mut x87 = X87 { cw: cw0, sw: 0, tag: 0xFFC0, st: [(0, 0); 8] };
            x87.st[..3].copy_from_slice(&st);
            self.recorder.run = k;
            self.recorder.cw0 = cw0;
            let gl = driver::g();
            gl.engine.entry_flags = flags;
            let folds: *mut _ = &mut *gl.folds;
            // Random states fault sooner or later; what ran until then counts.
            Engine::run(Mode::default(), entry, regs, &x87, 0x1F80, LIMIT, folds);
        }
        self.done.insert((entry, seed), std::mem::take(&mut self.recorder.hits));
    }

    /// Every time the site ran, of the 12 runs from `entry` with `seed`.
    fn hits(&mut self, entry: u32, site: u32, seed: u32) -> &[Hit] {
        if !self.done.contains_key(&(entry, seed)) {
            self.run(entry, seed);
        }
        self.done[&(entry, seed)].get(&site).map_or(&[], Vec::as_slice)
    }
}

/// Finds the x87 precision control each fldcw/fldenv/frstor loads, by running game
/// code: the control word is often computed (from arguments, from the saved one),
/// which no pattern over the instructions follows. Each function with such an
/// instruction runs from its entry in several random states with different initial
/// precisions; where what it loads depends on the inputs (or the instruction is not
/// reached), its direct callers run instead, up to MAX_DEPTH levels up.
pub struct Precision<'a> {
    prog: &'a Program,
    exe: &'a str,
    /// Address -> (function, block, index in the block).
    sites: BTreeMap<u32, (u32, &'a Block, usize)>,
    /// Direct callers and tail-jump sources.
    callers: FxMap<u32, BTreeSet<u32>>,
}

impl<'a> Precision<'a> {
    pub fn new(prog: &'a Program, exe: &'a str) -> Self {
        let mut sites = BTreeMap::new();
        let mut callers: FxMap<u32, BTreeSet<u32>> = FxMap::default();
        for f in prog.funcs() {
            for b in &f.blocks {
                for (k, ins) in b.insns.iter().enumerate() {
                    if matches!(ins.mn(), M::Fldcw | M::Fldenv | M::Frstor) {
                        sites.insert(ins.ip(), (f.entry, b, k));
                    }
                }
                if b.tails() {
                    callers.entry(b.target.unwrap()).or_default().insert(f.entry);
                }
            }
            for t in &f.calls {
                callers.entry(*t).or_default().insert(f.entry);
            }
        }
        Precision { prog, exe, sites, callers }
    }

    /// Adds what it finds to `issues`. The runs take a child process, whose lines
    /// come back through a pipe, so a caller can check any number of programs.
    pub fn check(&self, issues: &mut Issues) {
        let mut fds = [0; 2];
        assert!(unsafe { libc::pipe(fds.as_mut_ptr()) } == 0, "cannot make a pipe");
        let pid = unsafe { libc::fork() };
        assert!(pid >= 0, "cannot fork");
        if pid == 0 {
            unsafe { libc::close(fds[0]) };
            let mut out = unsafe { std::fs::File::from_raw_fd(fds[1]) };
            driver::on_test_thread(|| {
                let mut found = Issues::new();
                self.check_here(&mut found);
                let mut text = String::new();
                for (category, lines) in &found {
                    for line in lines {
                        text += &format!("{category}\t{line}\n");
                    }
                }
                out.write_all(text.as_bytes()).expect("the parent reads the child's findings");
            });
            unsafe { libc::_exit(0) };
        }
        unsafe { libc::close(fds[1]) };
        let mut text = String::new();
        unsafe { std::fs::File::from_raw_fd(fds[0]) }.read_to_string(&mut text).expect("the child's findings");
        let mut status = 0;
        unsafe { libc::waitpid(pid, &mut status, 0) };
        assert!(status == 0, "the precision check's process failed (wait status {status:#x})");
        for line in text.lines() {
            let (category, line) = line.split_once('\t').expect("a category and a finding");
            issues.entry(category.to_owned()).or_default().push(line.to_owned());
        }
    }

    fn check_here(&self, issues: &mut Issues) {
        let mut runner = Runner::new(self.prog, self.sites.keys().copied());
        for (site, (func, blk, idx)) in &self.sites {
            let text = instruction_text(&blk.insns[*idx].i);
            let place = format!("{}:{func:08x}: {site:08x} {text}", self.exe);
            // Verdict -> functions run from.
            let mut unknown: BTreeMap<String, Vec<u32>> = BTreeMap::new();
            let mut level = BTreeSet::from([*func]);
            let mut seen = BTreeSet::new();
            for depth in 0..=MAX_DEPTH {
                let mut up = BTreeSet::new();
                for c in level.difference(&seen).copied().collect::<Vec<u32>>() {
                    seen.insert(c);
                    let verdict = classify(runner.hits(c, *site, depth));
                    if verdict == "53" {
                        continue;
                    }
                    if !matches!(verdict.as_str(), "depends" | "rarely reached" | "not reached") {
                        let from = if c == *func { String::new() } else { format!(" (run from {c:08x})") };
                        issues.entry(SETS.to_owned()).or_default().push(format!("{place} loads {verdict}{from}"));
                        continue;
                    }
                    match self.callers.get(&c) {
                        Some(callers) if depth < MAX_DEPTH => up.extend(callers.iter().copied()),
                        _ => unknown.entry(verdict).or_default().push(c),
                    }
                }
                level = up;
            }
            if unknown.is_empty() {
                continue;
            }
            let verdicts: Vec<String> = unknown.iter().map(|(v, cs)| format!("{v} when run from {}", names(cs))).collect();
            let verdicts = verdicts.join("; ");
            match self.static_hint(blk, *idx) {
                Some(hint) => issues.entry(SETS.to_owned()).or_default().push(format!("{place} {hint} ({verdicts})")),
                None => issues.entry(UNKNOWN.to_owned()).or_default().push(format!("{place}: {verdicts}")),
            }
        }
    }

    /// A precision other than 53 bits that the instructions show: a constant
    /// control word, or an `or` that sets the precision bits just before.
    fn static_hint(&self, blk: &Block, idx: usize) -> Option<String> {
        let ins = &blk.insns[idx];
        let i = &ins.i;
        if ins.mn() == M::Fldcw && i.memory_base() == R::None && i.memory_index() == R::None {
            let bytes = self.prog.img.read(i.memory_displacement64(), 2);
            let cw = bytes.iter().rev().fold(0u32, |v, b| v << 8 | *b as u32);
            let pc = (cw >> 8) & 3;
            if pc != 2 {
                return Some(format!("loads cw={cw:04x} ({}-bit precision)", PC_NAMES[pc as usize]));
            }
        }
        for prev in &blk.insns[idx.saturating_sub(4)..idx] {
            let p = &prev.i;
            if prev.mn() == M::Or
                && matches!(p.op_kind(1), OpKind::Immediate32 | OpKind::Immediate8to32 | OpKind::Immediate16)
                && (p.immediate(1) >> 8) & 3 == 3
            {
                return Some(format!("sets 64-bit precision (after {})", instruction_text(p)));
            }
        }
        None
    }
}

fn names(funcs: &[u32]) -> String {
    const LIMIT: usize = 6;
    let mut sorted = funcs.to_vec();
    sorted.sort_unstable();
    let shown: Vec<String> = sorted.iter().take(LIMIT).map(|c| format!("{c:08x}")).collect();
    let more = if funcs.len() > LIMIT { format!(" and {} more", funcs.len() - LIMIT) } else { String::new() };
    shown.join(", ") + &more
}

/// "53", a control word with another precision, "depends" (on the inputs), "rarely
/// reached" or "not reached". Hits are taken in the order each run reached the site
/// (floor() loads a constant, then restores the saved control word): the k-th hits
/// of the runs must agree, and come from enough runs to tell a constant from a
/// random input.
fn classify(hits: &[Hit]) -> String {
    if hits.is_empty() {
        return "not reached".to_owned();
    }
    let mut by_order: BTreeMap<usize, Vec<(u16, u16)>> = BTreeMap::new();
    let mut n = 0;
    for (k, (run, cw0, cw)) in hits.iter().enumerate() {
        n = if k != 0 && hits[k - 1].0 == *run { n + 1 } else { 0 };
        by_order.entry(n).or_default().push((*cw0, *cw));
    }
    let pc = |cw: u16| (cw >> 8) & 3;
    let mut out = Vec::new();
    for h in by_order.values() {
        let loaded: BTreeSet<u16> = h.iter().map(|(_, cw)| pc(*cw)).collect();
        let started: BTreeSet<u16> = h.iter().map(|(cw0, _)| pc(*cw0)).collect();
        if h.iter().all(|(cw0, cw)| pc(*cw) == pc(*cw0)) && started.len() > 1 {
            continue; // keeps the caller's precision
        }
        if h.len() < MIN_HITS {
            return "rarely reached".to_owned();
        }
        if loaded.len() > 1 {
            return "depends".to_owned();
        }
        let only = *loaded.first().unwrap();
        if only != 2 {
            let words: BTreeSet<u16> = h.iter().map(|(_, cw)| *cw).collect();
            let words: Vec<String> = words.iter().map(|cw| format!("{cw:04x}")).collect();
            out.push(format!("cw={} ({}-bit precision)", words.join("/"), PC_NAMES[only as usize]));
        }
    }
    if out.is_empty() { "53".to_owned() } else { out.join(", then ") }
}

/// Each function's final flag liveness: the recompiler's own fixed point of flags
/// read on entry and returned in flags, through any number of calls and tail jumps
/// (an error where they cannot be passed). It marks `prog` with what it finds, which
/// `Checker::flags` reads. Here a function's liveness stands for Python's lifter.
pub fn flag_lifters(prog: &mut Program) -> Res<FxMap<u32, Liveness>> {
    analyze_flags(prog)
}

fn report(ok: bool, what: &str, detail: &[String]) -> usize {
    println!("{} {what}: {detail:?}", if ok { "ok  " } else { "FAIL" });
    !ok as usize
}

/// A program as discovery leaves it, of assembled code at CODE_BASE.
fn program_of(code: &[u8], entries: &[u32]) -> Res<Program> {
    let size = (code.len() as u32 + 0xFFF) & !0xFFF;
    let mut mem = code.to_vec();
    mem.resize(size as usize, 0);
    let base = CODE_BASE as u32;
    let img = Image {
        path: "self".into(),
        file_size: code.len() as u64,
        base,
        size,
        entry: entries[0],
        mem,
        sections: vec![Section::new(".text", base, size, size, true, false)],
        ..Image::default()
    };
    let mut prog = Program::new(img, &Metadata::default())?;
    for e in entries {
        prog.add_entry(*e, None);
    }
    for e in entries {
        let f = prog.build_function(*e)?;
        prog.order.push(*e);
        prog.functions.insert(*e, f);
    }
    Ok(prog)
}

/// Flags read on entry through a callee (the recompiler's fixed point), and the
/// precision control loaded by computed, constant, saved and argument-dependent
/// control words. Assembles in `dir`. Prints a line per check, and returns how many
/// failed.
pub fn self_check(dir: &Path, jobs: usize) -> usize {
    let lines = |ls: &[&str]| -> Vec<String> { ls.iter().map(|l| (*l).to_owned()).collect() };
    let reader = Snippet::named(lines(&["rd:", "jz 2f", "mov eax, 1", "2:", "ret"]), "rd").share();
    let middle = Snippet::named(lines(&["mid:", "call rd", "ret"]), "mid").share();
    let top = Snippet::new(lines(&["popfd", "cmp eax, ebx", "call mid", "ret"])).share();
    // _control87(new, mask): the control word is computed from the arguments.
    let ctl = Snippet::named(
        lines(&[
            "ctl:",
            "push ebp",
            "mov ebp, esp",
            "push eax",
            "fnstcw word ptr [ebp-4]",
            "mov eax, dword ptr [ebp+8]",
            "and eax, dword ptr [ebp+12]",
            "mov ecx, dword ptr [ebp+12]",
            "not ecx",
            "and ecx, dword ptr [ebp-4]",
            "or eax, ecx",
            "mov dword ptr [ebp-4], eax",
            "fldcw word ptr [ebp-4]",
            "leave",
            "ret",
        ]),
        "ctl",
    )
    .share();
    let c64 = Snippet::named(lines(&["c64:", "push 0xffff", "push 0x137f", "call ctl", "add esp, 8", "ret"]), "c64").share();
    let c53 = Snippet::named(lines(&["c53:", "push 0x300", "push 0x200", "call ctl", "add esp, 8", "ret"]), "c53").share();
    let keep = Snippet::named(lines(&["keep:", "push eax", "fnstcw word ptr [esp]", "fldcw word ptr [esp]", "pop eax", "ret"]), "keep").share();
    let cst = Snippet::named(lines(&["cst:", "fldcw word ptr [3f]", "ret", "3:", ".word 0x007f"]), "cst").share();
    let arg = Snippet::named(lines(&["arg:", "fldcw word ptr [esp+4]", "ret"]), "arg").share();
    let snippets = [top.clone(), middle.clone(), reader.clone(), ctl, c64.clone(), c53, keep, cst, arg.clone()];
    let assembled = civ3_gen::build::assemble(&snippets, dir);
    let entries: Vec<u32> = snippets.iter().map(|s| s.entry() as u32).collect();
    let mut prog = program_of(&assembled.code, &entries).unwrap_or_else(|e| crate::die(&e.0));
    let lifters = crate::pool(jobs).install(|| flag_lifters(&mut prog)).unwrap_or_else(|e| crate::die(&e.0));
    let mut ch = Checker::new(&prog, "self", FxMap::default());
    for s in [&top, &middle, &reader] {
        let entry = s.entry() as u32;
        ch.flags(&prog.functions[&entry], &lifters[&entry]);
    }
    let mut issues = Issues::new();
    Precision::new(&prog, "self").check(&mut issues);
    let mut entry_flags: Vec<String> =
        ch.issues.iter().filter(|(k, _)| k.starts_with("reads flags at function entry")).flat_map(|(_, v)| v.iter().cloned()).collect();
    entry_flags.sort();
    let want_flags = [format!("self:{:08x}: zf", middle.entry()), format!("self:{:08x}: zf", reader.entry())];
    let mut bad = report(entry_flags == want_flags, "flags read on entry through a callee", &entry_flags);
    let mut sets = issues.remove(SETS).unwrap_or_default();
    sets.sort();
    let mut unknown = issues.remove(UNKNOWN).unwrap_or_default();
    unknown.sort();
    bad += report(
        sets.len() == 2
            && sets[0].contains("cw=137f (64-bit precision)")
            && sets[0].contains(&format!("run from {:08x}", c64.entry()))
            && sets[1].contains("cw=007f (24-bit precision)"),
        "precision control from arguments and a constant",
        &sets,
    );
    bad += report(
        unknown.len() == 1 && unknown[0].contains(&format!("self:{:08x}:", arg.entry())) && unknown[0].contains("depends"),
        "precision control from the arguments of a function nothing calls",
        &unknown,
    );
    bad
}

fn usage() -> ! {
    crate::die("usage: civ3-tester assumptions [--game DIR] [--limit N] [--self-check DIR]")
}

/// `civ3-tester assumptions`: reports on the game's two binaries.
pub fn main(argv: &[String], root: &Path) -> i32 {
    let mut game = std::env::var_os("CIV3_DIR").map_or_else(|| root.join("game_gog"), Into::into);
    let mut limit = 40usize;
    let mut args = argv.iter();
    while let Some(arg) = args.next() {
        let (name, inline) = match arg.split_once('=') {
            Some((n, v)) if n.starts_with("--") => (n, Some(v.to_owned())),
            _ => (arg.as_str(), None),
        };
        let mut value = || inline.clone().or_else(|| args.next().cloned()).unwrap_or_else(|| usage());
        match name {
            "--game" => game = value().into(),
            "--limit" => limit = value().parse().unwrap_or_else(|_| usage()),
            // The selfcheck's check by itself.
            "--self-check" => return (self_check(Path::new(&value()), THREADS) != 0) as i32,
            _ => usage(),
        }
    }
    let imports = hle_arg_bytes(root);
    let game = game.to_str().unwrap_or_else(|| crate::die("the game's path is not UTF-8")).to_owned();
    let mut total = Issues::new();
    for exe in GAME_FILES {
        // Forked below: nothing of the recompiler's threads runs by then.
        let (prog, lifters) = crate::pool(THREADS).install(|| {
            let mut prog = discover(&game, exe)?;
            let lifters = flag_lifters(&mut prog)?;
            Ok::<_, civ3_recomp::util::RecompileError>((prog, lifters))
        })
        .unwrap_or_else(|e| crate::die(&e.0));
        let mut ch = Checker::new(&prog, exe, imports.clone());
        // Only functions something calls, or that Ghidra knows: entries found by
        // scanning data for code pointers include case labels and other addresses
        // inside functions, whose stack accounting is meaningless.
        let called: BTreeSet<u32> = prog.funcs().flat_map(|f| f.calls.iter().copied()).collect();
        let mut real = called.clone();
        real.extend(metadata_for(&prog.img).unwrap_or_else(|e| crate::die(&e.0)).functions.iter().map(|f| f.entry));
        real.insert(prog.img.entry);
        real.extend(prog.img.export_addresses());
        for f in prog.funcs() {
            ch.stack(f);
            if real.contains(&f.entry) {
                ch.flags(f, &lifters[&f.entry]);
            }
        }
        ch.returns(&called);
        Precision::new(&prog, exe).check(&mut ch.issues);
        for (k, v) in ch.issues {
            total.entry(k).or_default().extend(v);
        }
    }
    for (k, v) in &total {
        let unique: BTreeSet<&String> = v.iter().collect();
        println!("{k}: {}", unique.len());
        for line in unique.iter().take(limit) {
            println!("    {line}");
        }
        if unique.len() > limit {
            println!("    ... {} more", unique.len() - limit);
        }
    }
    0
}
