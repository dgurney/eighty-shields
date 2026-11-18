//! `civ3-tester draws [--game DIR] [--all] [--paths] [--tree] [--why] [--without NAME,...]` (#401): the stubs that may leave a generator of
//! random numbers where a game would not, for a later draw of the test to see. A stub
//! whose function's original can draw (step a generator's state, or seed it) changes
//! nothing a test compares unless the tested function's original can draw from the same
//! generator after a call of the stub: then the later draw sees another state than in a
//! game, unless the stub makes the draws itself (helpers.rs's `game_draws`, `rand_draw`).
//!
//! The generators are the game's (`random_step`, which `random_int` calls, on the game's
//! state or on a map noise's own), the C runtime's `rand` (with `srand`) and jgl.dll's
//! (`random_below`, the palette's serial number's). A function draws where it calls or
//! tail-jumps to one of those, inlines a step (an `imul` by the generator's multiplier), or
//! calls a function that does; the stubs' own bodies draw where they have the step's
//! multiplier, but those draws only step the generator: the draws after a stub that see its
//! state are the copies' own. All of it is the recompiler's call graph (libraries.rs's `edges`) and its
//! blocks, as the evidence check reads them.
//!
//! For each stub: whether its function's original reaches a draw at all, through every
//! function it calls (the stub stands for all of it); and for each test group, whether
//! the tested function's copies, which stop at the stubs, can draw after a call of the
//! stub: a call of a function whose copies reach the stub, then either a draw after it in
//! that function after the call, in the call's block or a block it can reach (its own
//! block again in a loop), or a draw in the callee after its own call of the stub, and so
//! on down. A test's roots are its tested function and the methods its kinds copy
//! (generate.rs's `copied_methods`), which its indirect calls reach: an indirect call
//! counts as a call of each of them. The draws of callbacks (`player_tech_value`'s) and of
//! the copies that the stubs of the array iterators call are not followed. Conditions are
//! not read: a pair says that some path draws after the stub, and the stub's function's
//! own code says whether a test's states take it.
//!
//! It prints one line a stub and generator: the stub's reason, entry and name, whether
//! its function is hand-written or recompiled, the generator, whether the stub's body
//! draws from it, and the tested functions that draw after it (`--all` also those with
//! none; `--paths` a shortest chain of calls from each to a draw, `--tree` each function
//! of its call tree that draws with its callees that do), then the counts of
//! stubs and of (stub, generator, tested function) pairs. `--without` leaves functions out
//! of the graph (by name or entry), as if nothing called them: what is left once a path
//! is accounted for.

use civ3_gen_config::overrides as ov_toml;
use civ3_gen_core::generate::copied_methods;
use civ3_gen_core::registry::Registry;
use civ3_gen_stubs::tables::Tables;
use civ3_recomp::cfg::{Function, Program};
use civ3_recomp::libraries::edges;
use civ3_recomp::module::Module;
use civ3_recomp::testlift::{discover, GAME_FILES};
use iced_x86::{FlowControl as F, Mnemonic, OpKind as OK};
use std::collections::{BTreeMap, BTreeSet, HashMap, HashSet};
use std::path::Path;

/// A generator: its name, the module whose code has it, the functions that step or seed
/// it, and its step's multiplier, which an inlined step has.
struct Generator {
    name: &'static str,
    file: &'static str,
    entries: &'static [&'static str],
    multiplier: u32,
}

const GENERATORS: [Generator; 3] = [
    Generator { name: "game", file: "Civ3Conquests.exe", entries: &["random_step"], multiplier: 0x41C6_4E6D },
    Generator { name: "rand", file: "Civ3Conquests.exe", entries: &["rand", "srand"], multiplier: 0x0003_43FD },
    Generator { name: "jgl", file: "jgl.dll", entries: &["random_below"], multiplier: 0x41C6_4E6D },
];

/// What a call or jump of a function's code reaches: a function's entry, or whatever its
/// indirect call is pointed to.
#[derive(Clone, Copy, PartialEq, Eq)]
enum Callee {
    Direct(u32),
    Indirect,
}

/// The calls of one function's blocks, in order, and each block's successors.
struct Body {
    /// By block: the block's calls and tail jumps, in order, and whether an instruction
    /// steps a generator inline (by its multiplier).
    calls: Vec<Vec<(Callee, Option<u32>)>>,
    succs: Vec<Vec<usize>>,
}

/// The multiplier of an `imul` by an immediate.
fn multiplier(i: &iced_x86::Instruction) -> Option<u32> {
    if i.mnemonic() != Mnemonic::Imul {
        return None;
    }
    (0..i.op_count()).find_map(|k| matches!(i.op_kind(k), OK::Immediate32 | OK::Immediate8to32).then(|| i.immediate(k) as u32))
}

fn body_of(prog: &Program, f: &Function) -> Body {
    let index: HashMap<u32, usize> = f.blocks.iter().enumerate().map(|(k, b)| (b.start, k)).collect();
    let mut calls = Vec::with_capacity(f.blocks.len());
    let mut succs = Vec::with_capacity(f.blocks.len());
    for b in &f.blocks {
        let mut list = Vec::new();
        for ins in &b.insns {
            let i = &ins.i;
            // An inlined step: no call, which entry 0 is.
            if let Some(m) = multiplier(i) {
                list.push((Callee::Direct(0), Some(m)));
                continue;
            }
            match i.flow_control() {
                F::Call if i.op0_kind() == OK::NearBranch32 => list.push((Callee::Direct(i.near_branch32()), None)),
                F::IndirectCall if !(i.op0_kind() == OK::Memory && prog.is_import_slot(i.memory_displacement64())) => {
                    list.push((Callee::Indirect, None))
                }
                F::IndirectBranch
                    if b.switch.is_none() && !(i.op0_kind() == OK::Memory && prog.is_import_slot(i.memory_displacement64())) =>
                {
                    list.push((Callee::Indirect, None))
                }
                _ => {}
            }
        }
        if b.tails()
            && let Some(t) = b.target
        {
            list.push((Callee::Direct(t), None));
        }
        calls.push(list);
        succs.push(b.succs.iter().filter_map(|s| index.get(s).copied()).collect());
    }
    Body { calls, succs }
}

/// One module's graph: each function's callees and callers, and its body.
struct Graph {
    callees: HashMap<u32, Vec<u32>>,
    callers: HashMap<u32, Vec<u32>>,
    bodies: HashMap<u32, Body>,
}

impl Graph {
    /// `without` are functions left out, as if nothing called them.
    fn new(prog: &Program, without: &HashSet<u32>) -> Graph {
        let (mut callees, mut callers): (HashMap<u32, Vec<u32>>, HashMap<u32, Vec<u32>>) = (HashMap::new(), HashMap::new());
        let mut bodies = HashMap::new();
        for f in prog.funcs() {
            let mut out: Vec<u32> = edges(f).into_iter().filter(|t| !without.contains(t)).collect();
            out.sort_unstable();
            for t in &out {
                callers.entry(*t).or_default().push(f.entry);
            }
            callees.insert(f.entry, out);
            let mut body = body_of(prog, f);
            for calls in &mut body.calls {
                calls.retain(|c| !matches!(c.0, Callee::Direct(t) if without.contains(&t)));
            }
            bodies.insert(f.entry, body);
        }
        Graph { callees, callers, bodies }
    }

    /// The functions from which `from` is reached, through callers that `through` lets
    /// pass on (`from` itself included).
    fn reaching(&self, from: &HashSet<u32>, through: &dyn Fn(u32) -> bool) -> HashSet<u32> {
        let mut out: HashSet<u32> = from.clone();
        let mut work: Vec<u32> = from.iter().copied().collect();
        while let Some(f) = work.pop() {
            for c in self.callers.get(&f).into_iter().flatten() {
                if through(*c) && out.insert(*c) {
                    work.push(*c);
                }
            }
        }
        out
    }

    /// A shortest chain of calls from `from` to one of `to`.
    fn path(&self, from: u32, to: &HashSet<u32>) -> Vec<u32> {
        let mut back: HashMap<u32, u32> = HashMap::from([(from, from)]);
        let mut queue = std::collections::VecDeque::from([from]);
        while let Some(f) = queue.pop_front() {
            if to.contains(&f) {
                let mut out = vec![f];
                let mut at = f;
                while at != from {
                    at = back[&at];
                    out.push(at);
                }
                out.reverse();
                return out;
            }
            for t in self.callees.get(&f).into_iter().flatten() {
                if !back.contains_key(t) {
                    back.insert(*t, f);
                    queue.push_back(*t);
                }
            }
        }
        Vec::new()
    }
}

/// One generator's draws in one module's tests.
struct Draws<'g> {
    graph: &'g Graph,
    /// The functions whose copies draw in a test (the stubs that draw included).
    draws: HashSet<u32>,
    multiplier: u32,
}

impl Draws<'_> {
    fn draws_at(&self, c: &(Callee, Option<u32>), indirect_draws: bool) -> bool {
        c.1 == Some(self.multiplier)
            || match c.0 {
                Callee::Direct(t) => self.draws.contains(&t),
                Callee::Indirect => indirect_draws,
            }
    }

    /// Whether `f`'s code can draw after a call that reaches the stub (`reaches`), in it
    /// or in the callee after its own call of the stub. `memo` holds the answers by
    /// function. A function being worked out answers no for now, in a loop of calls, so
    /// that a no that rests on one is kept only for the loop's first function, which has
    /// then looked at all of it.
    fn after(&self, f: u32, reaches: &dyn Fn(&Callee) -> bool, indirect_draws: bool, memo: &mut HashMap<u32, Option<bool>>) -> (bool, bool) {
        match memo.get(&f) {
            Some(Some(v)) => return (*v, false),
            Some(None) => return (false, true),
            None => {}
        }
        memo.insert(f, None);
        let Some(body) = self.graph.bodies.get(&f) else {
            memo.insert(f, Some(false));
            return (false, false);
        };
        let (mut found, mut looped) = (false, false);
        'blocks: for (k, calls) in body.calls.iter().enumerate() {
            for (n, c) in calls.iter().enumerate() {
                if !reaches(&c.0) {
                    continue;
                }
                if let Callee::Direct(t) = c.0
                    && t != f
                {
                    let (v, l) = self.after(t, reaches, indirect_draws, memo);
                    looped |= l;
                    if v {
                        found = true;
                        break 'blocks;
                    }
                }
                if calls[n + 1..].iter().any(|d| self.draws_at(d, indirect_draws)) {
                    found = true;
                    break 'blocks;
                }
                let mut seen = vec![false; body.calls.len()];
                let mut work: Vec<usize> = body.succs[k].clone();
                while let Some(b) = work.pop() {
                    if std::mem::replace(&mut seen[b], true) {
                        continue;
                    }
                    if body.calls[b].iter().any(|d| self.draws_at(d, indirect_draws)) {
                        found = true;
                        break 'blocks;
                    }
                    work.extend(body.succs[b].iter().copied());
                }
            }
        }
        if found || !looped {
            memo.insert(f, Some(found));
        } else {
            memo.remove(&f);
        }
        (found, looped && !found)
    }
}

/// A test group: its tested function and the other roots its kinds copy.
struct Group {
    name: String,
    entry: u32,
    methods: Vec<u32>,
}

/// The module's test groups, as generate.rs's `module_tests` makes them: its hand-written
/// functions' and its test-only ones', but those that a dedicated test covers or that
/// have no tests.
fn groups(root: &Path, module: &Module, reg: &Registry, names: &HashMap<String, u32>) -> Vec<Group> {
    let mut out = Vec::new();
    for path in [ov_toml::module_toml(root, module), ov_toml::test_toml_of(root, module)] {
        if !path.exists() {
            continue;
        }
        for ov in ov_toml::load(&path).sorted() {
            if ov.recompiled || !ov.test.is_empty() || ov.dropped || !ov.untested.is_empty() {
                continue;
            }
            let bases: HashSet<&str> = ov
                .args
                .iter()
                .map(|a| a.rsplit_once('=').map_or(a.as_str(), |(_, k)| k))
                .chain(ov.globals.iter().map(|(_, k)| k.as_str()))
                .chain(ov.thread.iter().map(|(_, k)| k.as_str()))
                .map(|k| k.split_once(':').map_or(k, |(b, _)| b))
                .collect();
            let (table, tiles, slots) = copied_methods(reg, &|b| bases.contains(b));
            let mut methods: Vec<u32> = table
                .iter()
                .chain(&tiles)
                .copied()
                .chain(slots.iter().filter(|s| s.2).flat_map(|s| s.1.iter().copied()))
                .filter_map(|n| names.get(n).copied())
                .filter(|e| *e != ov.entry)
                .collect();
            methods.sort_unstable();
            methods.dedup();
            out.push(Group { name: ov.name.clone(), entry: ov.entry, methods });
        }
    }
    out
}

/// A stub that may skip a generator's draws, and the groups whose tested function draws
/// from it after a call of the stub.
pub struct Finding {
    pub entry: u32,
    pub name: String,
    pub generator: &'static str,
    pub stub_draws: bool,
    pub after: BTreeSet<String>,
    /// A shortest chain of calls from the stub's function to a draw.
    pub path: Vec<u32>,
    /// The functions of its call tree that draw, with those of their callees that do.
    pub tree: Vec<(u32, Vec<u32>)>,
}

/// The findings of one module, of every stub whose function's original reaches a draw.
fn module_findings(root: &Path, module: &Module, prog: &Program, tables: &Tables, reg: &Registry, without: &[String]) -> Vec<Finding> {
    let mut names: HashMap<String, u32> = HashMap::new();
    for path in [ov_toml::module_toml(root, module), ov_toml::test_toml_of(root, module)] {
        if path.exists() {
            names.extend(ov_toml::load(&path).sorted().map(|ov| (ov.name.clone(), ov.entry)));
        }
    }
    let without: HashSet<u32> = without
        .iter()
        .filter_map(|n| names.get(n).copied().or_else(|| u32::from_str_radix(n.trim_start_matches("0x"), 16).ok()))
        .collect();
    let graph = Graph::new(prog, &without);
    let groups = groups(root, module, reg, &names);
    let stubs: BTreeMap<u32, &String> = tables
        .stubs
        .iter()
        .filter_map(|(e, n)| u32::try_from(*e).ok().filter(|e| prog.functions.contains_key(e)).map(|e| (e, n)))
        .collect();
    let is_stub = |f: u32| stubs.contains_key(&f);
    let mut out = Vec::new();
    for g in GENERATORS.iter().filter(|g| g.file == module.file) {
        let entries: HashSet<u32> = g.entries.iter().map(|n| *names.get(*n).unwrap_or_else(|| panic!("no function {n} in {}", module.file))).collect();
        let inline: HashSet<u32> = graph
            .bodies
            .iter()
            .filter(|(_, b)| b.calls.iter().flatten().any(|c| c.1 == Some(g.multiplier)))
            .map(|(f, _)| *f)
            .collect();
        let sources: HashSet<u32> = entries.union(&inline).copied().collect();
        // The originals that draw, through every function they call.
        let anywhere = graph.reaching(&sources, &|_| true);
        // In a test, the copies stop at the stubs. A stub's own draws (draws.rs) only step the
        // generator, whose values nothing reads, so the draws after a stub that matter are
        // the copies'.
        let step = format!("{:#x}", g.multiplier);
        let stub_draws = |name: &String| tables.game_stubs.get(name).is_some_and(|s| s.body.iter().any(|l| l.contains(&step)));
        let drawing: HashSet<u32> = sources.iter().copied().filter(|f| !is_stub(*f)).collect();
        let draws = Draws { graph: &graph, draws: graph.reaching(&drawing, &|f| !is_stub(f)), multiplier: g.multiplier };
        for (&s, name) in &stubs {
            if !anywhere.contains(&s) {
                continue;
            }
            let reach = graph.reaching(&HashSet::from([s]), &|f| !is_stub(f));
            let mut after = BTreeSet::new();
            // The answers by function, for each way an indirect call can go: whether it
            // reaches the stub, and whether it draws.
            let mut memos: HashMap<(bool, bool), HashMap<u32, Option<bool>>> = HashMap::new();
            for t in groups.iter().filter(|t| t.entry != s) {
                let method_reaches = t.methods.iter().any(|m| reach.contains(m));
                let indirect_draws = t.methods.iter().any(|m| draws.draws.contains(m));
                let reaches = |c: &Callee| match c {
                    Callee::Direct(f) => reach.contains(f),
                    Callee::Indirect => method_reaches,
                };
                let memo = memos.entry((method_reaches, indirect_draws)).or_default();
                let mut hit = false;
                for r in std::iter::once(t.entry).chain(t.methods.iter().copied()) {
                    // A root is copied even where the tables stub it, so a stubbed one's
                    // answer is its own.
                    let mut own = HashMap::new();
                    let memo = if is_stub(r) { &mut own } else { &mut *memo };
                    if draws.after(r, &reaches, indirect_draws, memo).0 {
                        hit = true;
                        break;
                    }
                }
                if hit {
                    after.insert(t.name.clone());
                }
            }
            let path = graph.path(s, &sources);
            let mut tree = Vec::new();
            let mut seen = HashSet::from([s]);
            let mut work = vec![s];
            while let Some(f) = work.pop() {
                let next: Vec<u32> = graph.callees.get(&f).into_iter().flatten().copied().filter(|t| anywhere.contains(t)).collect();
                work.extend(next.iter().copied().filter(|t| seen.insert(*t)));
                tree.push((f, next));
            }
            tree.sort_unstable();
            out.push(Finding { entry: s, name: (*name).clone(), generator: g.name, stub_draws: stub_draws(name), after, path, tree });
        }
    }
    out
}

/// The findings of both modules.
pub fn findings(root: &Path, game: &str, modules: Vec<civ3_gen_core::registry::Module>, without: &[String]) -> Result<(Vec<Finding>, HashMap<u32, String>), String> {
    let tables = civ3_gen_core::suite::stub_tables(&modules);
    let mut all = modules;
    all.insert(0, civ3_gen_core::suite::core_module());
    let reg = Registry::new(all);
    let (mut out, mut names) = (Vec::new(), HashMap::new());
    for exe in GAME_FILES {
        let module = Module::of(exe).map_err(|e| e.0)?;
        let prog = crate::pool(8).install(|| discover(game, exe)).map_err(|e| e.0)?;
        out.extend(module_findings(root, module, &prog, &tables, &reg, without));
        names.extend(prog.names.iter().map(|(a, n)| (*a, n.clone())));
        for path in [ov_toml::module_toml(root, module), ov_toml::test_toml_of(root, module)] {
            if path.exists() {
                names.extend(ov_toml::load(&path).sorted().map(|ov| (ov.entry, ov.name.clone())));
            }
        }
    }
    Ok((out, names))
}

/// What is wrong between the findings and gen-stubs' draws.rs: a stub that skips a
/// draw a tested function's later draw sees with no entry saying what it does about
/// it, and an entry that no finding has (its stub's function no longer draws from
/// the generator, or the table names it wrongly).
fn problems(found: &[Finding]) -> Vec<String> {
    let mut out: Vec<String> = found
        .iter()
        .filter(|f| !f.after.is_empty() && civ3_gen_stubs::draws::of(&f.name, f.generator).is_none())
        .map(|f| format!("{}'s stub skips a draw of {} that {} tested functions draw after, with no entry in gen-stubs' draws.rs", f.name, f.generator, f.after.len()))
        .collect();
    out.extend(
        civ3_gen_stubs::draws::DRAWS
            .iter()
            .filter(|e| !found.iter().any(|f| f.name == e.stub && f.generator == e.generator))
            .map(|e| format!("gen-stubs' draws.rs has {} ({}), whose function makes no such draw", e.stub, e.generator)),
    );
    out
}

/// Every overrides run's check: fails on a stub that `civ3-tester draws` would list
/// as unaccounted, and on a stale entry.
pub fn check(root: &Path, game: &Path) -> Result<(), String> {
    let game = game.to_str().ok_or("the game's path is not UTF-8")?;
    let (found, _) = findings(root, game, crate::modules(), &[])?;
    let wrong = problems(&found);
    if wrong.is_empty() { Ok(()) } else { Err(format!("the stubs' draws (civ3-tester draws):\n{}", wrong.join("\n"))) }
}

fn usage() -> ! {
    eprintln!("usage: civ3-tester draws [--game DIR] [--all] [--paths] [--tree] [--why] [--without NAME,...]");
    std::process::exit(2)
}

pub fn main(argv: &[String], root: &Path) -> i32 {
    let mut game = std::env::var_os("CIV3_DIR").map_or_else(|| root.join("game_gog"), Into::into);
    let (mut all, mut paths, mut trees, mut reasons, mut without) = (false, false, false, false, Vec::new());
    let mut args = argv.iter();
    while let Some(a) = args.next() {
        match a.as_str() {
            "--game" => game = args.next().unwrap_or_else(|| usage()).into(),
            "--all" => all = true,
            "--paths" => paths = true,
            "--tree" => trees = true,
            "--why" => reasons = true,
            "--without" => without.extend(args.next().unwrap_or_else(|| usage()).split(',').map(str::to_owned)),
            _ => usage(),
        }
    }
    let Some(game) = game.to_str().map(str::to_owned) else { crate::die("the game's path is not UTF-8") };
    let (found, names) = match findings(root, &game, crate::modules(), &without) {
        Ok(f) => f,
        Err(e) => {
            eprintln!("{e}");
            return 1;
        }
    };
    let hand_written = crate::stubs::hand_written().unwrap_or_else(|e| crate::die(&e));
    let tables = civ3_gen_core::suite::stub_tables(&crate::modules());
    let (mut stubs, mut pairs, mut unaccounted) = (BTreeSet::new(), 0, 0);
    for f in &found {
        if f.after.is_empty() && !all {
            continue;
        }
        if !f.after.is_empty() {
            stubs.insert(f.entry);
            pairs += f.after.len();
        }
        let account = civ3_gen_stubs::draws::of(&f.name, f.generator);
        if !f.after.is_empty() && account.is_none() {
            unaccounted += 1;
        }
        let why = tables.reasons.get(&(f.entry as i64)).map_or("none", |w| w.label());
        let kind = if hand_written.contains(&f.entry) { "hand-written" } else { "recompiled" };
        let draws = if f.stub_draws { "stub draws" } else { "-" };
        let after: Vec<&str> = f.after.iter().map(String::as_str).collect();
        let how = account.map_or("unaccounted", |a| a.how.label());
        println!("{why}\t{:#010x}\t{}\t{kind}\t{}\t{draws}\t{how}\t{}\t{}", f.entry, f.name, f.generator, after.len(), after.join(","));
        if reasons && let Some(a) = account {
            println!("    {}", a.why);
        }
        if paths {
            let chain: Vec<String> = f.path.iter().map(|a| names.get(a).cloned().unwrap_or_else(|| format!("{a:#010x}"))).collect();
            println!("    {}", chain.join(" > "));
        }
        if trees {
            let name = |a: &u32| names.get(a).cloned().unwrap_or_else(|| format!("{a:#010x}"));
            for (f, next) in &f.tree {
                let next: Vec<String> = next.iter().map(name).collect();
                println!("    {}: {}", name(f), next.join(", "));
            }
        }
    }
    println!("{} stubs, {pairs} (stub, generator, tested function) pairs, {unaccounted} unaccounted", stubs.len());
    if !without.is_empty() {
        return i32::from(unaccounted != 0);
    }
    let wrong = problems(&found);
    for w in &wrong {
        println!("{w}");
    }
    i32::from(!wrong.is_empty())
}
