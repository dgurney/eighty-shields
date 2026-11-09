//! The overrides suite's rules: the dates and their time scale, the rules a tile's methods look up,
//! and the scenario's rules and records, in memory and in BIQ files. `modules()` is all the top
//! crate takes of it.
//!
//! A draw's place decides every later state, whether or not its value is used: a change of order
//! changes the default run's recorded known-difference counts and the coverage.

pub mod biq;
pub mod dates;
pub mod rules;
pub mod sections;
pub mod tile_rules;

use civ3_gen_core::registry::Module;

pub fn modules() -> Vec<Module> {
    vec![rules::module(), tile_rules::module(), dates::module(), sections::module(), biq::module()]
}
