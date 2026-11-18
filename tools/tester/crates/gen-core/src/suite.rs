//! The overrides suite as the tester runs it: core's own module, and the hook into
//! the run's other suites (`civ3_gen::build`).

use crate::generate::{copy_entries, generate, resolve, Generated};
use crate::registry::{KindDecl, Module, Registry};
use civ3_gen::build::{Options, OverridesSuite};
use civ3_gen::harness::{Snip, Test};
use civ3_gen::program::Program;
use civ3_gen_stubs::tables::Tables;
use civ3_gen_world::paths;
use std::collections::HashMap;
use std::path::PathBuf;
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
        ..Module::default()
    }
}

/// The stub tables of core's module and `modules`, as a run builds them.
pub fn stub_tables(modules: &[Module]) -> Tables {
    let core = core_module();
    Tables::base().finish(std::iter::once(&core).chain(modules).filter_map(|m| m.stubs).map(|f| f()).collect())
}

/// Builds the run's registry and stub tables from the module crates' modules.
pub struct Suite {
    pub root: PathBuf,
    reg: &'static Registry,
    tables: &'static Tables,
    masked: Mutex<Vec<i64>>,
    names: Mutex<Names>,
}

/// What generate() leaves for after the assembly.
#[derive(Default)]
struct Names {
    hand_written: HashMap<String, String>,
    named: HashMap<String, String>,
    header: String,
    jgl_header: String,
    untested: Vec<(String, String)>,
    places: Vec<(i64, i64, String)>,
    image: Vec<(i64, Vec<u8>)>,
}

impl Suite {
    pub fn tables(&self) -> &'static Tables {
        self.tables
    }

    pub fn new(mut modules: Vec<Module>, root: PathBuf) -> Suite {
        let tables = stub_tables(&modules);
        modules.insert(0, core_module());
        let reg: &'static Registry = Box::leak(Box::new(Registry::new(modules)));
        Suite { root, reg, tables: Box::leak(Box::new(tables)), masked: Mutex::new(Vec::new()), names: Mutex::default() }
    }
}

impl OverridesSuite for Suite {
    fn generate(&self, programs: &[Program], o: &Options) -> Vec<Test> {
        std::fs::create_dir_all(&o.data).unwrap();
        let game = o.game.as_ref().expect("the overrides suite needs --game or CIV3_DIR");
        let Generated { tests, hand_written, named, header, jgl_header, untested, masked, places, image } =
            generate(self.reg, self.tables, programs, &self.root, game, &o.data, o.filter.as_deref(), &o.corpus);
        *self.masked.lock().unwrap() = masked;
        *self.names.lock().unwrap() = Names { hand_written, named, header, jgl_header, untested, places, image };
        tests
    }

    fn masked(&self) -> Vec<i64> {
        self.masked.lock().unwrap().clone()
    }

    fn lift_names(&self, snippets: &[Snip]) -> (Vec<(u32, String)>, Vec<(u32, String)>) {
        let n = self.names.lock().unwrap();
        (resolve(&n.hand_written, snippets), resolve(&n.named, snippets))
    }

    fn untested(&self) -> Vec<(String, String)> {
        self.names.lock().unwrap().untested.clone()
    }

    fn places(&self) -> Vec<(i64, i64, String)> {
        self.names.lock().unwrap().places.clone()
    }

    fn image(&self) -> Vec<(i64, Vec<u8>)> {
        std::mem::take(&mut self.names.lock().unwrap().image)
    }

    fn sources(&self, snippets: &[Snip]) -> (Vec<(String, String)>, String) {
        let n = self.names.lock().unwrap();
        let (header, source) = copy_entries(&n.header, snippets);
        (vec![("civ3_names.h".to_owned(), header), ("jgl_names.h".to_owned(), n.jgl_header.clone())], source)
    }
}
