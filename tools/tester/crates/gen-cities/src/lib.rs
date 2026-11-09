//! The overrides suite's city turns, players' phases and territory: city_turn, territory and
//! city_sites. A module crate: crates/gen-core/PORTING.md says what one gives core.

pub mod city_sites;
pub mod city_turn;
pub mod territory;

use civ3_gen_core::registry::Module;

pub fn modules() -> Vec<Module> {
    vec![city_turn::module(), territory::module(), city_sites::module()]
}
