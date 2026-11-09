//! The overrides suite's moves, bombardments and scenarios: unit_move, bombard, map_scenario and
//! scenario_file. A module crate: crates/gen-core/PORTING.md says what one gives core.

pub mod bombard;
pub mod map_scenario;
pub mod scenario_file;
pub mod unit_move;

use civ3_gen_core::registry::Module;

pub fn modules() -> Vec<Module> {
    vec![bombard::module(), unit_move::module(), map_scenario::module(), scenario_file::module()]
}
