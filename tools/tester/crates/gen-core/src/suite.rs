//! The suite as the generators' command line runs it: core's own module, and the
//! hook into civ3-gen's run of the other suites.

use crate::generate::{copy_entries, generate, resolve, Generated, Waited};
use crate::registry::{Dedicated, KindDecl, Module, Registry, DEDICATED};
use civ3_gen::build::{Corpus, Options};
use civ3_gen::cli::OverridesSuite;
use civ3_gen::harness::{Snip, Test};
use civ3_gen::program::Program;
use civ3_gen_stubs::tables::Tables;
use civ3_gen_world::paths;
use std::collections::HashMap;
use std::path::{Path, PathBuf};
use std::sync::Mutex;

/// The kinds and dedicated tests that are core's: the module crates' are theirs.
pub fn core_module() -> Module {
    let kinds = paths::KINDS
        .iter()
        .map(|(base, edges)| {
            let d = KindDecl::new(base, *edges);
            if paths::WORLD.contains(base) { d.files() } else { d }
        })
        .collect();
    Module {
        name: "core",
        kinds,
        stubs: Some(crate::heap::contribution),
        dedicated: vec![Dedicated { group: "heap", names: &[], make: crate::heap::heap_tests }],
        ..Module::default()
    }
}

/// Builds the run's registry and stub tables from the module crates' modules.
pub struct Suite {
    pub root: PathBuf,
    reg: &'static Registry,
    tables: &'static Tables,
    masked: Mutex<Vec<i64>>,
    pub waits: Mutex<Vec<(String, Waited)>>,
    names: Mutex<Names>,
}

/// What generate() leaves for after the assembly.
#[derive(Default)]
struct Names {
    hand_written: HashMap<String, String>,
    named: HashMap<String, String>,
    header: String,
    places: Vec<(i64, i64, String)>,
    image: Vec<(i64, Vec<u8>)>,
}

impl Suite {
    pub fn new(mut modules: Vec<Module>, root: PathBuf) -> Suite {
        modules.insert(0, core_module());
        let tables = Tables::base().finish(modules.iter().filter_map(|m| m.stubs).map(|f| f()).collect());
        let reg: &'static Registry = Box::leak(Box::new(Registry::new(modules)));
        Suite { root, reg, tables: Box::leak(Box::new(tables)), masked: Mutex::new(Vec::new()), waits: Mutex::new(Vec::new()), names: Mutex::default() }
    }
}

impl OverridesSuite for Suite {
    fn generate(&self, programs: &[Program], o: &Options) -> Vec<Test> {
        let prog = programs.iter().find(|p| p.exe == crate::generate::EXE).expect("the game's program");
        std::fs::create_dir_all(&o.data).unwrap();
        let game = o.game.as_ref().expect("the overrides suite needs --game or CIV3_DIR");
        let Generated { tests, hand_written, named, header, waits, masked, places, image } = generate(self.reg, self.tables, prog, &self.root, game, &o.data, o.filter.as_deref(), &o.corpus);
        *self.masked.lock().unwrap() = masked;
        *self.waits.lock().unwrap() = waits;
        *self.names.lock().unwrap() = Names { hand_written, named, header, places, image };
        tests
    }

    fn masked(&self) -> Vec<i64> {
        self.masked.lock().unwrap().clone()
    }

    fn lift_names(&self, snippets: &[Snip]) -> (Vec<(u32, String)>, Vec<(u32, String)>) {
        let n = self.names.lock().unwrap();
        (resolve(&n.hand_written, snippets), resolve(&n.named, snippets))
    }

    fn places(&self) -> Vec<(i64, i64, String)> {
        self.names.lock().unwrap().places.clone()
    }

    fn image(&self) -> Vec<(i64, Vec<u8>)> {
        std::mem::take(&mut self.names.lock().unwrap().image)
    }

    fn sources(&self, snippets: &[Snip]) -> (String, String) {
        copy_entries(&self.names.lock().unwrap().header, snippets)
    }

    fn assembled(&self, snippets: &[Snip], dir: &Path) {
        let (header, source) = copy_entries(&self.names.lock().unwrap().header, snippets);
        std::fs::write(dir.join("civ3_names.h"), header).unwrap();
        std::fs::write(dir.join("civ3_names.cpp"), source).unwrap();
    }
}

/// The repository's root: where this crate was built from, a frozen copy's own when it
/// is built from one.
fn repo_root() -> PathBuf {
    match std::env::var_os("CIV3_REPO") {
        Some(r) => r.into(),
        None => Path::new(env!("CARGO_MANIFEST_DIR")).ancestors().nth(4).unwrap().to_owned(),
    }
}

/// `plan`: which tests can be made now and what the others wait on: the filter for an
/// oracle's run of both sides, with a line per module.
fn plan(suite: &Suite, args: &[String]) {
    let path = args.first().expect("plan <programs dump> [out file for the filter]");
    let programs = civ3_gen::program::read_dump(&std::fs::read(path).unwrap());
    let o = Options {
        suites: vec!["overrides".to_owned()],
        states: 48,
        instances: 6,
        blocks: 4000,
        funcs: 3000,
        seed: 1,
        filter: None,
        jobs: 1,
        game: std::env::var_os("CIV3_DIR").map(PathBuf::from),
        data: std::env::temp_dir(),
        corpus: Corpus::Default,
    };
    let tests = suite.generate(&programs, &o);
    let mut names: Vec<String> = Vec::new();
    for t in &tests {
        let g = t.group.strip_prefix("override ").unwrap_or(&t.group).to_owned();
        if !names.contains(&g) {
            names.push(g);
        }
    }
    let waits = suite.waits.lock().unwrap();
    let mut by_module: std::collections::BTreeMap<&str, (usize, usize)> = Default::default();
    for (_, w) in waits.iter() {
        let e = by_module.entry(w.module).or_default();
        e.0 += 1;
        e.1 += w.tests;
    }
    println!("{} tests made, of {} functions and groups; {} wait", tests.len(), names.len(), waits.len());
    let mut lines: Vec<(&str, (usize, usize))> = by_module.into_iter().collect();
    lines.sort_by_key(|l| std::cmp::Reverse(l.1));
    for (m, (n, t)) in lines {
        println!("  waits first on {m}: {n} functions, {t} tests");
    }
    if let Some(out) = args.get(1) {
        let (dedicated, overrides): (Vec<&String>, Vec<&String>) = names.iter().partition(|n| DEDICATED.contains(&n.as_str()) || n.as_str() == "sequence");
        let mut alts: Vec<String> = dedicated.iter().map(|n| format!("^{n}$")).collect();
        let list: Vec<&str> = overrides.iter().map(|n| n.as_str()).collect();
        alts.push(format!("^override ({})$", list.join("|")));
        std::fs::write(out, alts.join("|")).unwrap();
        let mut waiting = String::new();
        for (name, w) in waits.iter() {
            waiting.push_str(&format!("{name}\t{}\n", w.what));
        }
        std::fs::write(format!("{out}.waits"), waiting).unwrap();
    }
}

/// The generators' command line with these modules.
pub fn main(modules: Vec<Module>) {
    let suite = Suite::new(modules, repo_root());
    let args: Vec<String> = std::env::args().skip(1).collect();
    if args.first().map(String::as_str) == Some("plan") {
        plan(&suite, &args[1..]);
        return;
    }
    civ3_gen::cli::main(Some(&suite));
}
