//! The overrides suite's city turns, players' phases, territory and open city sites.

pub mod city_sites;
pub mod city_turn;
pub mod territory;

use civ3_gen_core::registry::Module;

pub fn modules() -> Vec<Module> {
    vec![city_turn::module(), territory::module(), city_sites::module()]
}
