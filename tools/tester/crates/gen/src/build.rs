//! Build.assemble, and making a run's tests: what __main__.py does before it
//! compiles anything.

use crate::harness::*;
use crate::program::Program;
use crate::pyrandom::Random;
use crate::regex::Regex;
use crate::{gen_blocks, gen_edge, gen_forms, gen_funcs, gen_sweep, gen_x87, known};
use std::collections::{HashMap, HashSet};
use std::path::{Path, PathBuf};
use std::process::Command;
use std::sync::atomic::{AtomicUsize, Ordering};
use std::sync::Mutex;

/// `f(k)` for each k below `n` on `jobs` threads, the results in order. A
/// test's states are all its own stream's, so tests make them independently.
pub fn par_map<T: Send>(n: usize, jobs: usize, f: impl Fn(usize) -> T + Sync) -> Vec<T> {
    let next = AtomicUsize::new(0);
    let slots: Vec<Mutex<Option<T>>> = (0..n).map(|_| Mutex::new(None)).collect();
    std::thread::scope(|s| {
        for _ in 0..jobs.max(1) {
            s.spawn(|| {
                loop {
                    let k = next.fetch_add(1, Ordering::Relaxed);
                    if k >= n {
                        break;
                    }
                    *slots[k].lock().unwrap() = Some(f(k));
                }
            });
        }
    });
    slots.into_iter().map(|m| m.into_inner().unwrap().unwrap()).collect()
}

/// The files of the dedicated tests.
#[derive(Clone)]
pub enum Corpus {
    /// The game's folders and the saved games beside the checkout.
    Default,
    /// These paths: none for the edge cases alone, as the self-check runs them.
    Paths(Vec<String>),
}

pub struct Options {
    pub suites: Vec<String>,
    pub states: usize,
    pub instances: usize,
    pub blocks: usize,
    pub funcs: usize,
    pub seed: i64,
    pub filter: Option<String>,
    pub jobs: usize,
    /// The game's directory, for the overrides suite's reads of its files.
    pub game: Option<PathBuf>,
    /// Where the overrides suite keeps its larger inputs.
    pub data: PathBuf,
    pub corpus: Corpus,
}

/// The overrides suite, which lives in crates above this one.
pub trait OverridesSuite: Sync {
    /// The tests that `filter` can pick (and maybe more).
    fn generate(&self, programs: &[Program], o: &Options) -> Vec<Test>;
    /// The game addresses of the readers the heap audit masks.
    fn masked(&self) -> Vec<i64>;
    /// (entry, C++ name), by the entries of the assembled copies, of the hand-written
    /// functions and the recompiled ones overrides.toml names.
    fn lift_names(&self, snippets: &[Snip]) -> (Vec<(u32, String)>, Vec<(u32, String)>);
    /// Where each named global is: (start, size, name), for the report.
    fn places(&self) -> Vec<(i64, i64, String)>;
    /// The image's initialised data at its places in the tester, once.
    fn image(&self) -> Vec<(i64, Vec<u8>)>;
    /// What the assembled tests decide of the tester's sources: civ3_names.h, and
    /// the source that goes with it.
    fn sources(&self, snippets: &[Snip]) -> (String, String);
}

/// A run's tests, and what the report says of the code they don't test.
pub struct Made {
    pub tests: Vec<Test>,
    pub forms: Option<gen_forms::FormsInfo>,
    /// Why each sampled function without a test of its own has none.
    pub untested: Vec<((&'static str, u32), String)>,
}

/// The run's tests: as __main__.py makes them, one suite after the other from
/// one stream, filtered and numbered.
pub fn make_tests(o: &Options, programs: &[Program], suite: Option<&dyn OverridesSuite>) -> Made {
    let mut forms = None;
    let mut untested = Vec::new();
    let mut rng = Random::from_int(o.seed as i128);
    let mut tests: Vec<Test> = Vec::new();
    // A generator's `variant_of`s are indices into its own list.
    let mut add = |made: Vec<Test>| {
        let base = tests.len();
        tests.extend(made.into_iter().map(|mut t| {
            t.variant_of = t.variant_of.map(|k| k + base);
            t
        }));
    };
    let on = |s: &str| o.suites.iter().any(|x| x == s);
    if on("forms") {
        let (made, info) = gen_forms::generate(programs, &mut rng, o.instances);
        forms = Some(info);
        add(made);
    }
    if on("edge") {
        add(gen_edge::generate());
    }
    if on("sweep") {
        add(gen_sweep::generate(&mut rng));
    }
    if on("x87") {
        add(gen_x87::generate());
    }
    if on("blocks") {
        add(gen_blocks::generate(programs, &mut rng, o.blocks));
    }
    if on("funcs") {
        let (made, none) = gen_funcs::generate(programs, &mut rng, o.funcs);
        untested = none;
        add(made);
    }
    if on("overrides") {
        let s = suite.expect("the overrides suite");
        add(s.generate(programs, o));
    }
    let mut keep = vec![true; tests.len()];
    if let Some(p) = &o.filter {
        let re = Regex::new(p);
        keep = par_map(tests.len(), o.jobs, |k| re.search(&tests[k].group) || re.search(&tests[k].desc));
    }
    if !HOST_X86 {
        // No host CPU to run x87 code on: Unicorn is the reference, and the
        // tests where it is inexact are skipped.
        for (k, t) in tests.iter_mut().enumerate() {
            if !t.native.is_empty() {
                if known::needs_host_x87(&t.group, &t.desc) {
                    keep[k] = false;
                }
                t.native.clear();
                t.opts &= !OPT_NATIVE;
            }
        }
    }
    let mut tests = link_variants(tests, &keep);
    let found = par_map(tests.len(), o.jobs, |k| known::match_(&tests[k].group, &tests[k].desc));
    for (k, t) in tests.iter_mut().enumerate() {
        t.tid = k;
        t.known = found[k];
    }
    Made { tests, forms, untested }
}

/// The kept tests, each with its variants among them, and the tests that a
/// variant among them runs in, which must run for it.
pub fn link_variants(tests: Vec<Test>, keep: &[bool]) -> Vec<Test> {
    let mut order = Vec::new();
    let mut seen = vec![false; tests.len()];
    for (k, t) in tests.iter().enumerate() {
        if keep[k] {
            for v in t.variant_of.into_iter().chain([k]) {
                if !std::mem::replace(&mut seen[v], true) {
                    order.push(v);
                }
            }
        }
    }
    let mut place = vec![usize::MAX; tests.len()];
    for (at, k) in order.iter().enumerate() {
        place[*k] = at;
    }
    let mut slots: Vec<Option<Test>> = tests.into_iter().map(Some).collect();
    let mut out: Vec<Test> = order.iter().map(|k| slots[*k].take().unwrap()).collect();
    for at in 0..out.len() {
        if let Some(base) = out[at].variant_of {
            out[at].variant_of = Some(place[base]);
            out[place[base]].variants.push(at);
        }
    }
    out
}

/// __main__.py's order of assembly: the overrides suite's tests over files
/// first, then the others as they came.
pub fn assembly_order(tests: &[Test]) -> Vec<usize> {
    let rank = |t: &Test| -> usize {
        if t.suite != "overrides" {
            return 6;
        }
        ["dcl", "text", "flc", "pcx", "heap", "sequence"].iter().position(|g| *g == t.group).unwrap_or(6)
    };
    let mut order: Vec<usize> = (0..tests.len()).collect();
    order.sort_by_key(|k| rank(&tests[*k]));
    order
}

pub const HOST_X86: bool = cfg!(target_arch = "x86_64");

/// A binutils program: the host's assembles 32-bit x86 on x86-64, elsewhere a
/// cross toolchain does.
pub fn tool(name: &str) -> String {
    let prefix = std::env::var("DIFFTEST_BINUTILS").unwrap_or_else(|_| if HOST_X86 { String::new() } else { "x86_64-linux-gnu-".to_owned() });
    format!("{prefix}{name}")
}

pub struct Assembled {
    pub code: Vec<u8>,
    pub symbols: HashMap<String, u32>,
    pub code_path: PathBuf,
}

fn sh(cmd: &mut Command) -> String {
    let out = cmd.output().unwrap_or_else(|e| panic!("{cmd:?}: {e}"));
    assert!(out.status.success(), "command failed: {cmd:?}\n{}", String::from_utf8_lossy(&out.stderr));
    String::from_utf8(out.stdout).unwrap()
}

/// Build.assemble: all snippets in one fake code section, with GNU as, linked
/// at CODE_BASE so that absolute references are final.
pub fn assemble(snippets: &[Snip], dir: &Path) -> Assembled {
    std::fs::create_dir_all(dir).unwrap();
    let total: usize = snippets.iter().map(|s| s.lines.iter().map(|l| l.len() + 1).sum::<usize>() + 32).sum();
    let mut text = String::with_capacity(total + 64);
    text.push_str(".intel_syntax noprefix\n.text\n");
    for (k, s) in snippets.iter().enumerate() {
        text.push_str(".p2align 4, 0xcc\n");
        text.push_str(&format!("S{k}:\n"));
        for line in &s.lines {
            text.push_str(line);
            text.push('\n');
        }
    }
    text.push_str(".p2align 4, 0xcc\n");
    let (src, obj, elf, bin) = (dir.join("snippets.s"), dir.join("snippets.o"), dir.join("snippets.elf"), dir.join("code.bin"));
    std::fs::write(&src, &text).unwrap();
    drop(text);
    sh(Command::new(tool("as")).arg("--32").arg("-o").arg(&obj).arg(&src));
    // Linked at CODE_BASE so that absolute references (call targets in
    // registers, switch tables) are final.
    sh(Command::new(tool("ld")).args(["-m", "elf_i386", &format!("-Ttext={CODE_BASE:#x}"), "-e", "0", "-o"]).arg(&elf).arg(&obj));
    sh(Command::new(tool("objcopy")).args(["-O", "binary", "-j", ".text"]).arg(&elf).arg(&bin));
    let mut symbols = HashMap::new();
    for line in sh(Command::new(tool("nm")).arg(&elf)).lines() {
        let mut parts = line.split_whitespace();
        if let (Some(a), Some(_), Some(name), None) = (parts.next(), parts.next(), parts.next(), parts.next()) {
            symbols.insert(name.to_owned(), u32::from_str_radix(a, 16).unwrap());
        }
    }
    let code = std::fs::read(&bin).unwrap();
    let end = CODE_BASE as u32 + code.len() as u32;
    for (k, s) in snippets.iter().enumerate() {
        // A callee snippet's entry is its named label (which need not be its
        // first byte).
        let start = symbols[&format!("S{k}")];
        let entry = if s.name.is_empty() { start } else { symbols[&s.name] };
        let stop = if k + 1 < snippets.len() { symbols[&format!("S{}", k + 1)] } else { end };
        s.placed(k as u32, entry, (start, stop));
    }
    Assembled { code, symbols, code_path: bin }
}

/// What Build.lift is given, from assembled snippets.
pub fn lift_request(snippets: &[Snip], symbols: &HashMap<String, u32>) -> crate::lift::Request {
    let mut r = crate::lift::Request::default();
    let mut seen = HashSet::new();
    for s in snippets {
        for (jump, cases) in &s.switches {
            let at = symbols[jump];
            let targets: Vec<u32> = cases.iter().map(|c| symbols[c]).collect();
            if seen.insert(at) {
                r.switches.push((at, targets));
            } else {
                // A later snippet's takes the place of an earlier one's.
                r.switches.iter_mut().find(|(a, _)| *a == at).unwrap().1 = targets;
            }
        }
    }
    r.snippets = snippets.iter().map(|s| (s.entry() as u32, s.symbol.clone())).collect();
    r
}
