//! The kinds of the game's rules. A module crate: PORTING.md's addendum says what
//! one gives core, and `modules()` is all the top crate takes of it.

pub mod dates;
pub mod tile_rules;

use civ3_gen_core::registry::Module;

pub fn modules() -> Vec<Module> {
    vec![tile_rules::module(), dates::module()]
}
