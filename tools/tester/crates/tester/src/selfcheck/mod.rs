//! Checks the tester itself: that the overrides suite fails hand-written functions with
//! planted bugs and passes harmless changes (`plants`), and the bookkeeping on tests with
//! known outcomes (`cases`).
//!
//!     civ3-tester selfcheck
//!
//! on a build of its functions' tests, with the dedicated tests' edge cases only.
//!
//! A round is the bugs that can be on together. Its runs of its functions' tests go
//! through the run's workers, each with the round's object written over the common build
//! (`patch`), so that a round takes no link and no worker waits for one. Nothing of them
//! is kept between runs.

pub mod cases;
pub mod patch;
pub mod plants;

use crate::work::{PlantedRun, Shared};
use civ3_gen::harness::Test;
use civ3_gen_core::generate::Waited;
use civ3_gen_core::registry::Module;
use plants::{Plant, PLANTS};
use std::collections::{HashMap, HashSet};
use std::path::{Path, PathBuf};

/// One line of the self-check's results, as it goes.
pub fn report(ok: bool, what: &str, detail: impl std::fmt::Display) -> usize {
    let detail = detail.to_string();
    println!("{} {what}{}", if ok { "ok  " } else { "FAIL" }, if detail.is_empty() { String::new() } else { format!(": {detail}") });
    usize::from(!ok)
}

/// The functions of each dedicated test, whose bugs its tests catch rather than an
/// override's own, and the heap's, which overrides.toml lists.
struct Groups {
    dedicated: Vec<(&'static str, &'static [&'static str])>,
    heap: HashSet<String>,
}

impl Groups {
    fn new(root: &Path, modules: &[Module]) -> Groups {
        let dedicated = modules.iter().flat_map(|m| m.dedicated.iter()).map(|d| (d.group, d.names)).collect();
        let game = civ3_gen_config::overrides::load(&civ3_gen_config::overrides::game_toml(root));
        let heap = game.items.iter().filter(|ov| ov.test == "heap").map(|ov| ov.name.clone()).collect();
        Groups { dedicated, heap }
    }

    /// The group of the tests that a planted function fails.
    fn of(&self, name: &str) -> String {
        if self.heap.contains(name) {
            return "heap".to_owned();
        }
        match self.dedicated.iter().find(|(_, names)| names.contains(&name)) {
            Some((group, _)) => (*group).to_owned(),
            None => format!("override {name}"),
        }
    }
}

/// What `civ3-tester selfcheck` runs: the planted functions' tests.
pub fn options(mut a: crate::Args, root: &Path, modules: &[Module]) -> crate::Args {
    let groups = Groups::new(root, modules);
    let mut dedicated = Vec::new();
    let mut overrides = Vec::new();
    for p in PLANTS {
        let group = groups.of(p.name);
        match group.strip_prefix("override ") {
            Some(name) => overrides.push(name.to_owned()),
            None => dedicated.push(group),
        }
    }
    dedicated.sort();
    dedicated.dedup();
    overrides.sort();
    overrides.dedup();
    let mut alts: Vec<String> = dedicated.iter().map(|g| format!("^{g}$")).collect();
    alts.push(format!("^override ({})$", overrides.join("|")));
    a.filter = Some(alts.join("|"));
    a.suites = vec!["overrides".to_owned()];
    a.states = 4;
    a.build_dir = a.build_dir.join("selfcheck");
    a
}

struct Bug {
    plant: &'static Plant,
    code: String,
    group: String,
    /// What it waits on: no test of its function can be made yet.
    waits: String,
}

/// The C++ spellings of native functions, for calls in planted code.
fn native_names(root: &Path) -> HashMap<String, String> {
    fn walk(dir: &Path, found: &mut Vec<PathBuf>) {
        for e in std::fs::read_dir(dir).unwrap() {
            let p = e.unwrap().path();
            if p.is_dir() {
                walk(&p, found);
            } else if p.extension().is_some_and(|x| x == "h") {
                found.push(p);
            }
        }
    }
    let mut files = Vec::new();
    walk(&root.join("civ3/include"), &mut files);
    files.sort();
    let pattern = regex::Regex::new(r"CIV3_NATIVE\(\w+,\s*([\w:]+),\s*(\w+)\)").unwrap();
    let mut names = HashMap::new();
    for f in files {
        let text = std::fs::read_to_string(&f).unwrap();
        for m in pattern.captures_iter(&text) {
            names.insert(m[2].to_owned(), m[1].to_owned());
        }
    }
    names
}

/// Neither calls the other, whose bug would show in its test too, nor defines it (a
/// planted copy of a whole file, CIV3_*(name) or CIV3_*(name, nargs)); nor are both whole
/// files, whose own names may be the same.
fn apart(a: &Bug, b: &Bug, native: &HashMap<String, String>) -> bool {
    let whole = usize::from(a.code.contains("namespace {")) + usize::from(b.code.contains("namespace {"));
    let names = |x: &Bug, y: &Bug| {
        let name = x.plant.name;
        native.get(name).is_some_and(|cpp| y.code.contains(cpp.as_str())) || [format!("civ3_{name}"), format!("({name})"), format!("({name},")].iter().any(|text| y.code.contains(text.as_str()))
    };
    a.plant.name != b.plant.name && whole < 2 && !names(a, b) && !names(b, a)
}

/// The planted bugs of a run, in rounds.
pub struct Rounds {
    bugs: Vec<Bug>,
    rounds: Vec<Vec<usize>>,
}

impl Rounds {
    /// For a run with no planted bugs.
    pub fn none() -> Rounds {
        Rounds { bugs: Vec::new(), rounds: Vec::new() }
    }

    pub fn new(root: &Path, modules: &[Module], tests: &[Test], waits: &[(String, Waited)]) -> Rounds {
        let groups = Groups::new(root, modules);
        let made: HashSet<&str> = tests.iter().map(|t| t.group.as_str()).collect();
        let bugs: Vec<Bug> = PLANTS
            .iter()
            .map(|plant| {
                let group = groups.of(plant.name);
                let waited = group.strip_prefix("override ").unwrap_or(&group);
                let waits = match waits.iter().find(|(name, _)| name == waited) {
                    Some((_, w)) if !made.contains(group.as_str()) => w.what.clone(),
                    _ => String::new(),
                };
                Bug { plant, code: plant.source(root), group, waits }
            })
            .collect();
        let native = native_names(root);
        let mut rounds: Vec<Vec<usize>> = Vec::new();
        for k in 0..bugs.len() {
            match rounds.iter_mut().find(|r| r.iter().all(|j| apart(&bugs[k], &bugs[*j], &native))) {
                Some(r) => r.push(k),
                None => rounds.push(vec![k]),
            }
        }
        // A round with none of its tests made has nothing to run. One with some has all
        // its bugs on, waiting or not, so that what it shows does not change as
        // modules land.
        rounds.retain(|r| r.iter().any(|k| bugs[*k].waits.is_empty()));
        eprintln!("{} planted bugs in {} rounds that can run", bugs.len(), rounds.len());
        Rounds { bugs, rounds }
    }

    /// The source of each round, in the order of `runs`' plant numbers.
    pub fn sources(&self) -> Vec<String> {
        self.rounds
            .iter()
            .map(|r| {
                let code: Vec<&str> = r.iter().map(|k| self.bugs[*k].code.as_str()).collect();
                format!("#include \"civ3/override.h\"\n\n#include <cstring>\n\n{}\n", code.join("\n\n"))
            })
            .collect()
    }

    /// Each round's runs of its functions' tests. Their results' slots follow the tests'.
    pub fn runs(&self, tests: &[Test]) -> Vec<PlantedRun> {
        let mut out = Vec::new();
        let mut first_slot = tests.len();
        for (plant, r) in self.rounds.iter().enumerate() {
            let groups: HashSet<&str> = r.iter().map(|k| self.bugs[*k].group.as_str()).collect();
            for (test, t) in tests.iter().enumerate() {
                if t.variant_of.is_none() && groups.contains(t.group.as_str()) {
                    out.push(PlantedRun { plant, test, first_slot });
                    first_slot += 1 + t.variants.len();
                }
            }
        }
        out
    }

    /// Prints each bug's outcome; the number of those not as they must be.
    pub fn report(&self, runs: &[PlantedRun], shared: &Shared, tests: &[Test]) -> usize {
        let mut failing = vec![[0u32; 2]; self.bugs.len()];
        for run in runs {
            let t = &tests[run.test];
            let bug = self.rounds[run.plant].iter().copied().find(|k| self.bugs[*k].group == t.group).unwrap();
            for (v, test) in std::iter::once(run.test).chain(t.variants.iter().copied()).enumerate() {
                let side = usize::from(tests[test].desc.starts_with("recompiled"));
                failing[bug][side] += shared.slot(run.first_slot + v).counts.fail;
            }
        }
        let (mut bad, mut waiting) = (0, 0);
        for (k, b) in self.bugs.iter().enumerate() {
            let what = format!("overrides suite, {} {}", b.plant.name, b.plant.bug);
            if !b.waits.is_empty() {
                println!("wait {what}: its tests wait on {}", b.waits);
                waiting += 1;
                continue;
            }
            let [hand, recompiled] = failing[k];
            bad += report((hand > 0) == b.plant.fails && recompiled == 0, &what, format!("failing states: hand-written {hand}, recompiled {recompiled}"));
        }
        eprintln!("planted bugs: {} run, {waiting} waiting on modules not ported, {bad} not as they must be", self.bugs.len() - waiting);
        bad
    }
}

/// The checks on tests with known outcomes. Failures, as `report` counts them.
pub fn bookkeeping(a: &crate::Args, root: &Path, build_dir: &Path, phases: &mut crate::Phases) -> usize {
    let bad = cases::run_all(a, root, &build_dir.join("self"), phases);
    phases.done("the bookkeeping checks");
    bad
}
