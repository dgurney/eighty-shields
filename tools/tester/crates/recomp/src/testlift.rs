//! What the Rust tester asks of the recompiler: the discovery of both binaries,
//! and the lifting of assembled snippets. In-process through `dump_programs` and
//! `lift_tests`, or by file:
//!
//! ```text
//! recomp dump-programs <game dir> <out>
//! recomp lift-tests <request> <response> [-j N]
//! ```
//!
//! Both file formats are little-endian: u32 counts and addresses, and strings
//! and blobs as a u32 length and their bytes.

use crate::bail;
use crate::cfg::{FlagBug, Program};
use crate::emit::{ModuleInfo, analyze_flags, analyze_returns};
use crate::lift::{FLAGS, FunctionLifter, flag_call_sites, iced_flag};
use crate::metadata::{Metadata, metadata_for};
use crate::pe::{Image, Section};
use crate::util::{FxMap, FxSet, RecompileError, Res, read_file};
use iced_x86::FlowControl as F;
use rayon::prelude::*;

pub const GAME_FILES: [&str; 2] = ["Civ3Conquests.exe", "jgl.dll"];
const NONE: u32 = 0xFFFFFFFF;
/// Where assembled test code is mapped.
pub const TEST_BASE: u32 = 0x30000000;

/// The dump and response format's writer.
#[derive(Default)]
pub struct Out(pub Vec<u8>);

impl Out {
    pub fn u32(&mut self, v: u32) {
        self.0.extend_from_slice(&v.to_le_bytes());
    }

    pub fn many(&mut self, vs: &[u32]) {
        self.u32(vs.len() as u32);
        for v in vs {
            self.u32(*v);
        }
    }

    pub fn bytes(&mut self, b: &[u8]) {
        self.u32(b.len() as u32);
        self.0.extend_from_slice(b);
    }

    pub fn text(&mut self, s: &str) {
        self.bytes(s.as_bytes());
    }
}

fn dump_program(o: &mut Out, name: &str, prog: &Program) {
    let img = &prog.img;
    o.text(name);
    for v in [img.base, img.size, img.entry] {
        o.u32(v);
    }
    o.bytes(&img.mem);
    o.u32(img.sections.len() as u32);
    for s in &img.sections {
        o.text(&s.name);
        for v in [
            s.va,
            s.vsize,
            s.raw_size,
            s.executable as u32,
            s.writable as u32,
        ] {
            o.u32(v);
        }
    }
    o.u32(img.imports.len() as u32);
    for imp in &img.imports {
        o.text(&imp.dll);
        o.text(&imp.name);
        o.u32(imp.iat);
    }
    o.u32(prog.names.len() as u32);
    for (va, n) in prog.names.iter() {
        o.u32(*va);
        o.text(n);
    }
    o.u32(prog.functions.len() as u32);
    for f in prog.funcs() {
        o.u32(f.entry);
        o.u32(f.blocks.len() as u32);
        for b in &f.blocks {
            o.u32(b.start);
            o.u32(b.kind.index());
            o.u32(b.target.unwrap_or(NONE));
            o.u32(b.insns.len() as u32);
            o.many(&b.succs);
            // None and an empty list read alike: nothing tests for the difference.
            o.many(b.switch.as_deref().unwrap_or(&[]));
        }
        let mut calls = f.calls.clone();
        calls.sort_unstable();
        o.many(&calls);
        o.u32(f.trap_reasons.len() as u32);
        for r in &f.trap_reasons {
            o.text(r);
        }
        o.many(&f.resumes);
        o.many(&f.eh_resumes);
        o.many(&f.eh_filters);
    }
}

/// A game binary's discovery.
pub fn discover(game_dir: &str, exe: &str) -> Res<Program> {
    let path = std::path::Path::new(game_dir).join("Conquests").join(exe);
    let img = Image::load(&path.to_string_lossy())?;
    let meta = metadata_for(&img)?;
    let mut prog = Program::new(img, &meta)?;
    prog.discover()?;
    Ok(prog)
}

/// The discovery of both binaries, followed by each one's code pointers and
/// exports, which only the register analysis reads. What `recomp dump-programs`
/// writes; the reader decodes the instructions itself.
pub fn dump_programs(game_dir: &str) -> Res<Vec<u8>> {
    let mut o = Out::default();
    o.u32(GAME_FILES.len() as u32);
    let mut progs = Vec::new();
    for exe in GAME_FILES {
        let prog = discover(game_dir, exe)?;
        dump_program(&mut o, exe, &prog);
        progs.push(prog);
    }
    for prog in &progs {
        let mut pointers: Vec<u32> = prog.code_pointers.iter().copied().collect();
        pointers.sort_unstable();
        o.many(&pointers);
        let mut exports: Vec<u32> = prog.img.export_addresses().collect();
        exports.sort_unstable();
        exports.dedup();
        o.many(&exports);
    }
    Ok(o.0)
}

/// The request's reader.
struct In<'a> {
    data: &'a [u8],
    at: usize,
}

impl In<'_> {
    fn u32(&mut self) -> u32 {
        let v = u32::from_le_bytes(self.data[self.at..self.at + 4].try_into().unwrap());
        self.at += 4;
        v
    }

    fn many(&mut self) -> Vec<u32> {
        let n = self.u32();
        (0..n).map(|_| self.u32()).collect()
    }

    fn text(&mut self) -> String {
        let n = self.u32() as usize;
        let s = String::from_utf8(self.data[self.at..self.at + n].to_vec())
            .expect("a string that is not UTF-8");
        self.at += n;
        s
    }
}

/// `harness.check_warnings`' question of a warning of a flag's read, which only
/// the lifter's blocks can answer: the mnemonic of what last set the flag (or
/// was a call) before the read, in its block.
fn flag_provider(prog: &Program, warning: &str) -> String {
    fn hex8(s: &str) -> Option<u32> {
        if s.len() != 8
            || !s
                .bytes()
                .all(|c| c.is_ascii_digit() || (b'a'..=b'f').contains(&c))
        {
            return None;
        }
        u32::from_str_radix(s, 16).ok()
    }
    let parse = || -> Option<(u32, u32, &str, bool)> {
        let entry = hex8(warning.get(..8)?)?;
        let rest = warning.get(8..)?.strip_prefix(": ")?;
        let ip = hex8(rest.get(..8)?)?;
        let rest = rest.get(8..)?.strip_prefix(": ")?;
        let word = |w: &str| !w.is_empty() && w.chars().all(|c| c.is_alphanumeric() || c == '_');
        if let Some(f) = rest
            .strip_prefix("reads flag ")
            .and_then(|r| r.strip_suffix(" after call (assumed false)"))
        {
            return word(f).then_some((entry, ip, f, false));
        }
        if let Some(f) = rest
            .strip_prefix("flag ")
            .and_then(|r| r.strip_suffix(" live out of block after call/div"))
        {
            return word(f).then_some((entry, ip, f, true));
        }
        None
    };
    let Some((entry, ip, flag, inclusive)) = parse() else {
        return String::new();
    };
    let k = FLAGS
        .iter()
        .position(|f| *f == flag)
        .expect("a flag's name");
    let bit = iced_flag(k);
    for b in &prog.functions[&entry].blocks {
        if !b.insns.iter().any(|ins| ins.ip() == ip) {
            continue;
        }
        let mut provider = "";
        for ins in &b.insns {
            if ins.ip() == ip && !inclusive {
                break;
            }
            if matches!(ins.i.flow_control(), F::Call | F::IndirectCall)
                || ins.i.rflags_modified() & bit != 0
            {
                provider = ins.mn_name();
            }
            if ins.ip() == ip {
                break;
            }
        }
        return provider.to_string();
    }
    String::new()
}

/// What a test run wants lifted: entries in the assembled code.
#[derive(Clone, Debug, Default)]
pub struct LiftRequest {
    /// (entry, symbol) of each snippet.
    pub snippets: Vec<(u32, String)>,
    /// The resolved switches of the snippets: jump -> targets.
    pub switches: Vec<(u32, Vec<u32>)>,
    pub hand_written: Vec<(u32, String)>,
    pub named: Vec<(u32, String)>,
    pub flag_bug: FlagBug,
}

/// What Build.lift gives: the warnings, each with the mnemonic that
/// `harness.check_warnings` asks of its flag read ("" for others), and the lifted
/// functions by entry, in address order.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Lifted {
    pub warnings: Vec<(String, String)>,
    pub funcs: Vec<(u32, String)>,
}

/// Lifts assembled snippets: the same functions, in the same order, with the same
/// warnings, as Build.lift. On the calling thread's rayon pool.
pub fn lift_tests(code: &[u8], request: &LiftRequest) -> Res<(Lifted, Program)> {
    let size = (code.len() as u32 + 0xFFF) & !0xFFF;
    let mut mem = code.to_vec();
    mem.resize(size as usize, 0);
    let img = Image {
        path: "difftest".into(),
        file_size: code.len() as u64,
        base: TEST_BASE,
        size,
        entry: request.snippets.first().map_or(TEST_BASE, |s| s.0),
        mem,
        sections: vec![Section::new(".text", TEST_BASE, size, size, true, false)],
        ..Image::default()
    };
    let mut prog = Program::new(img, &Metadata::default())?;
    prog.flag_bug = request.flag_bug;
    prog.switch.extend(request.switches.iter().cloned());
    let mut entries: Vec<u32> = request.snippets.iter().map(|s| s.0).collect();
    entries.sort_unstable();
    entries.dedup();
    for (e, symbol) in &request.snippets {
        prog.add_entry(*e, Some(symbol));
    }
    {
        let this = &prog;
        let built: Vec<_> = entries.par_iter().map(|e| this.build(*e)).collect();
        for result in built {
            let (f, warns) = result?;
            for w in warns {
                if !prog.warnings.contains(&w) {
                    prog.warnings.push(w);
                }
            }
            prog.order.push(f.entry);
            prog.functions.insert(f.entry, f);
        }
    }
    let mut names: FxMap<u32, String> = FxMap::default();
    names.extend(request.named.iter().cloned());
    names.extend(request.hand_written.iter().cloned());
    let module = ModuleInfo::new(&prog, "dt", names);
    let mut warnings = prog.warnings.clone();
    for f in prog.funcs() {
        warnings.extend(
            f.trap_reasons
                .iter()
                .map(|r| format!("{:08x}: {r}", f.entry)),
        );
    }
    let live = analyze_flags(&mut prog)?;
    if prog.flag_bug == FlagBug::ReturnsStopAtTails {
        let called: FxSet<u32> = prog.funcs().flat_map(|f| flag_call_sites(&prog, f, &live[&f.entry])).filter_map(|s| s.1).collect();
        prog.flag_return_funcs.retain(|f| called.contains(f));
    }
    analyze_returns(&mut prog, &mut warnings)?;
    let hand: rustc_hash::FxHashSet<u32> = request.hand_written.iter().map(|h| h.0).collect();
    let todo: Vec<u32> = entries
        .iter()
        .copied()
        .filter(|e| !hand.contains(e))
        .collect();
    let this = &prog;
    let results: Vec<Res<(u32, String, Vec<String>)>> = todo
        .par_iter()
        .map(|e| {
            let mut fl = FunctionLifter::new(this, &module, &this.functions[e], &live[e]);
            let text = fl.lift(None)?;
            Ok((*e, text, fl.warnings))
        })
        .collect();
    let mut funcs = Vec::with_capacity(results.len());
    for r in results {
        let (e, text, w) = r?;
        funcs.push((e, text));
        warnings.extend(w);
    }
    let warnings = warnings
        .into_iter()
        .map(|w| {
            let p = flag_provider(&prog, &w);
            (w, p)
        })
        .collect();
    Ok((Lifted { warnings, funcs }, prog))
}

/// The response's bytes.
pub fn encode_lifted(lifted: &Lifted) -> Vec<u8> {
    let mut o = Out::default();
    o.u32(lifted.warnings.len() as u32);
    for (w, provider) in &lifted.warnings {
        o.text(w);
        o.text(provider);
    }
    o.u32(lifted.funcs.len() as u32);
    for (e, text) in &lifted.funcs {
        o.u32(*e);
        o.text(text);
    }
    o.0
}

/// The path of the code and the request, from `recomp lift-tests`' file.
pub fn decode_request(data: &[u8]) -> (String, LiftRequest) {
    let mut r = In { data, at: 0 };
    let path = r.text();
    let mut req = LiftRequest::default();
    for _ in 0..r.u32() {
        let e = r.u32();
        req.snippets.push((e, r.text()));
    }
    for _ in 0..r.u32() {
        let at = r.u32();
        req.switches.push((at, r.many()));
    }
    for _ in 0..r.u32() {
        let e = r.u32();
        req.hand_written.push((e, r.text()));
    }
    for _ in 0..r.u32() {
        let e = r.u32();
        req.named.push((e, r.text()));
    }
    (path, req)
}

fn write(path: &str, data: &[u8]) -> Res<()> {
    std::fs::write(path, data).map_err(|e| RecompileError(format!("{path}: {e}")))
}

pub fn run_dump_programs(game_dir: &str, out: &str) -> Res<()> {
    write(out, &dump_programs(game_dir)?)
}

pub fn run_lift_tests(request: &str, response: &str, jobs: usize) -> Res<()> {
    let pool = rayon::ThreadPoolBuilder::new()
        .num_threads(jobs)
        .build()
        .map_err(|e| RecompileError(e.to_string()))?;
    pool.install(|| {
        let (code_path, req) = decode_request(&read_file(request)?);
        if req.snippets.is_empty() {
            bail!("{request} has no snippets");
        }
        let code = read_file(&code_path)?;
        let (lifted, _) = lift_tests(&code, &req)?;
        write(response, &encode_lifted(&lifted))
    })
}
