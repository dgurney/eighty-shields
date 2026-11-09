//! The overrides suite's moves, bombardments and scenarios: unit_move, bombard, map_scenario and
//! scenario_file. A module crate: crates/gen-core/PORTING.md says what one gives core.

pub mod scenario_file;

use civ3_gen_core::registry::Module;

pub fn modules() -> Vec<Module> {
    vec![scenario_file::module()]
}
