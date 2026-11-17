//! How module crates reach the overrides suite: a module crate depends on this one, and
//! hands it a `Module` that the top crate registers. Nothing depends on the order of
//! registration: where order decides the bytes (draws, tables) core names it, in `SLOTS`.

use civ3_gen::args::{Kind, Val, Where};
use civ3_gen::harness::{GenError, GenResult, Test};
use civ3_gen::util::OrdMap;
use civ3_gen_stubs::tables::Contribution;
use civ3_gen_world::cx::Cx;
use std::collections::HashMap;

pub use crate::generate::Gen;

/// What a kind's maker gets: the state, and the edge case of this kind in an
/// edge state (`picks[j]`).
pub type ValueFn = fn(&mut Cx, &Kind, Option<usize>) -> Result<Val, GenError>;

/// One of a module's kinds.
#[derive(Clone, Copy)]
pub struct KindDecl {
    pub base: &'static str,
    /// Its edge cases: 0 for a kind of none.
    pub edges: i64,
    /// The guests it needs.
    pub guests: &'static [(&'static str, Option<i64>)],
    /// Its tests take the wide layout: the deep stack, the BIG region and roomy files.
    pub wide: bool,
    /// Needs the stdio world.
    pub files: bool,
    /// Takes a parameter (`section-file:...`), as biq's and sections' do.
    pub param: bool,
}

impl KindDecl {
    pub const fn new(base: &'static str, edges: i64) -> KindDecl {
        KindDecl { base, edges, guests: &[], wide: false, files: false, param: false }
    }
    pub const fn guests(mut self, g: &'static [(&'static str, Option<i64>)]) -> KindDecl {
        self.guests = g;
        self
    }
    pub const fn wide(mut self) -> KindDecl {
        self.wide = true;
        self
    }
    pub const fn files(mut self) -> KindDecl {
        self.files = true;
        self
    }
    pub const fn param(mut self) -> KindDecl {
        self.param = true;
        self
    }
}

/// How make_args goes through a module's kinds in its slot.
#[derive(Clone, Copy)]
pub enum Loop {
    /// The arguments in order, those of the kinds in `first` before the others, each of
    /// this module's kinds made in its turn. `first` empty: just in order.
    First(&'static [&'static str]),
    /// Kind by kind in `order`, each kind's arguments in order.
    Order(&'static [&'static str]),
    /// The module's hook does it (path_search, which threads a value through).
    None,
}

/// What make_args gives a hook: the whole of a state in the making.
pub struct Phase<'a, 'b> {
    pub cx: &'a mut Cx<'b>,
    pub args: &'a [(Where, Kind)],
    pub vals: &'a mut [Val],
    pub picks: &'a [Option<usize>],
    pub index: i64,
    pub edge: bool,
    pub name: &'a str,
}

/// Code of a module at a slot of make_args (`SLOTS`) that is no kind's maker.
#[derive(Clone, Copy)]
pub struct Hook {
    pub slot: &'static str,
    /// Whether the test needs it: (function's name, args' bases). Decided once.
    pub when: fn(&str, &[&'static str]) -> bool,
    pub run: fn(&mut Phase) -> GenResult,
}

/// The copies of game methods a kind's objects call through their vtables:
/// generate()'s `*_methods` lists. Slots in `COPY_SLOTS`' order.
#[derive(Clone, Copy)]
pub struct CopyRule {
    pub slot: &'static str,
    /// Names of hand-written functions, in the order their copies join. An empty
    /// list adds only `bases` to a slot another module named.
    pub names: &'static [&'static str],
    /// The kinds that need them.
    pub bases: &'static [&'static str],
}

/// A dedicated test group's builder (dcl::dcl_tests and so on): it uses `Gen`'s
/// `prepare`, `copies`, `relocated`, `guest`.
#[derive(Clone, Copy)]
pub struct Dedicated {
    /// One of `DEDICATED`.
    pub group: &'static str,
    /// The function names it covers, as `names` selects it.
    pub names: &'static [&'static str],
    pub make: fn(&mut Gen) -> Vec<Test>,
}

/// All a module crate gives core.
#[derive(Default)]
pub struct Module {
    /// The module's name; also the slot its `value` runs at unless
    /// `slot` says otherwise.
    pub name: &'static str,
    pub slot: Option<&'static str>,
    /// Its kinds.
    pub kinds: Vec<KindDecl>,
    /// Kinds with edge values, and the random draw of each.
    pub numeric: Vec<(&'static str, &'static [i64])>,
    pub numeric_fn: Option<fn(&mut civ3_gen::random::Random, &str) -> i64>,
    /// A kind's guests by its whole text (biq::guests), over `kinds`' `guests`.
    pub kind_guests: Option<fn(&str) -> Vec<(&'static str, Option<i64>)>>,
    pub looping: Option<Loop>,
    pub value: Option<ValueFn>,
    pub hooks: Vec<Hook>,
    pub copies: Vec<CopyRule>,
    pub dedicated: Vec<Dedicated>,
    /// Its guests (stubs, callbacks, imports), by their stage.
    pub stubs: Option<fn() -> Contribution>,
    /// The reached arguments it owns (reached.rs has the others).
    pub reached_args: Vec<ReachedArg>,
    /// What generate() does first: (game directory, a directory for its data).
    pub init: Option<fn(&std::path::Path, &std::path::Path)>,
}

/// One function's arguments of which some values are of games that the real
/// games' sessions do not play: which values, and the caller that passes them.
#[derive(Clone, Copy)]
pub struct ReachedArg {
    pub function: &'static str,
    pub input: &'static str,
    pub test: fn(i64) -> bool,
    pub why: &'static str,
}

/// make_args' order of the modules' work. It decides each state's draws and writes: a
/// change of order changes every later state, and so the default run's recorded
/// known-difference counts and the coverage.
pub const SLOTS: &[&str] = &[
    "rules",
    "player_queries",
    "path_search",
    "unit_queries",
    "city_queries",
    "city_world",
    "city_turn",
    "bombard",
    "territory",
    "palaces",
    "map_generation",
    "map_placement",
    "map_terrain",
    "map_rivers",
    "map_slots",
    "tile_rules",
    "command_world",
    "unit_commands",
    "main_gui_world",
    "unit_move",
    "city_sites",
    "sell_replaced",
    "map_scenario",
    "sections",
    "biq",
    "saves",
    "autosaves",
    "scenario_file",
    "hall_of_fame",
    "replay",
    "game_record",
    "scenario_list",
    "ui",
    "file_browser",
    "startup",
    "scenario_life",
    "win_main",
    "ini_file",
    "save_dialogs",
    "jgl",
    "map_cities",
    "settle",
];

/// The slots of generate()'s `*_methods`, in the order their copies join a
/// test's roots.
pub const COPY_SLOTS: &[&str] = &[
    "scenario_list",
    "territory",
    "map_generation",
    "map_placement",
    "map_terrain",
    "map_rivers",
    "map_slots",
    "map_scenario",
    "civ",
    "audio",
    "hash",
    "jgl_graphsy",
    "jgl_font",
    "jgl_object",
    "jgl_palette",
    "jgl_sprite",
    "jgl_surface",
    "jgl_sprite_draw",
];

/// The dedicated tests, in the order generate() makes them.
pub const DEDICATED: [&str; 4] = ["dcl", "flc", "text", "pcx"];

/// What core knows of the modules registered: lookups resolved once.
#[derive(Default)]
pub struct Registry {
    pub modules: Vec<Module>,
    /// Base -> (its module's index, its declaration).
    pub kinds: HashMap<&'static str, (usize, KindDecl)>,
    pub numeric: HashMap<&'static str, (usize, &'static [i64])>,
    pub copies: OrdMap<&'static str, (Vec<&'static str>, Vec<&'static str>)>,
}

impl Registry {
    /// `crate::core_module()` and the module crates' modules.
    pub fn new(modules: Vec<Module>) -> Registry {
        let mut r = Registry::default();
        for slot in COPY_SLOTS {
            r.copies.insert(*slot, (Vec::new(), Vec::new()));
        }
        for (k, m) in modules.iter().enumerate() {
            for d in &m.kinds {
                let dup = r.kinds.insert(d.base, (k, *d));
                assert!(dup.is_none(), "kind {} registered twice", d.base);
            }
            for (base, edges) in &m.numeric {
                r.numeric.insert(base, (k, *edges));
            }
            for c in &m.copies {
                let slot = r.copies.get_mut(&c.slot).unwrap_or_else(|| panic!("no copy slot {}", c.slot));
                if !c.names.is_empty() {
                    assert!(slot.0.is_empty(), "two modules name the copies of {}", c.slot);
                    slot.0 = c.names.to_vec();
                }
                slot.1.extend_from_slice(c.bases);
            }
            for h in &m.hooks {
                assert!(SLOTS.contains(&h.slot), "no slot {}", h.slot);
            }
            if let Some(s) = m.slot {
                assert!(SLOTS.contains(&s), "no slot {s}");
            }
        }
        r.modules = modules;
        r
    }

    pub fn module(&self, name: &str) -> Option<&Module> {
        self.modules.iter().find(|m| m.name == name)
    }

    pub fn dedicated(&self, group: &str) -> Option<Dedicated> {
        self.modules.iter().flat_map(|m| m.dedicated.iter()).find(|d| d.group == group).copied()
    }
}
