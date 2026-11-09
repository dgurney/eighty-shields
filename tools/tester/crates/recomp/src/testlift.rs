//! What the tester asks of the recompiler: the discovery of the game's binaries, and
//! the lifting of assembled snippets.

use crate::cfg::{FlagBug, Program};
use crate::emit::{ModuleInfo, analyze_flags, analyze_returns};
use crate::lift::{FLAGS, FunctionLifter, flag_call_sites, iced_flag};
use crate::metadata::{Metadata, metadata_for};
use crate::pe::{Image, Section};
use crate::util::{FxMap, FxSet, Res};
use iced_x86::FlowControl as F;
use rayon::prelude::*;

pub const GAME_FILES: [&str; 2] = ["Civ3Conquests.exe", "jgl.dll"];
/// Where assembled test code is mapped.
pub const TEST_BASE: u32 = 0x30000000;

/// A game binary's discovery.
pub fn discover(game_dir: &str, exe: &str) -> Res<Program> {
    let path = std::path::Path::new(game_dir).join("Conquests").join(exe);
    let img = Image::load(&path.to_string_lossy())?;
    let meta = metadata_for(&img)?;
    let mut prog = Program::new(img, &meta)?;
    prog.discover()?;
    Ok(prog)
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
