//! The overrides suite's map generation: its kinds and worlds. A module crate:
//! crates/gen-core/PORTING.md says what one gives core, and `modules()` is all the top
//! crate takes of it.

pub mod map_generation;
pub mod map_placement;
pub mod map_rivers;
pub mod map_terrain;

use civ3_gen_core::registry::Module;

pub fn modules() -> Vec<Module> {
    vec![map_generation::module(), map_placement::module(), map_terrain::module(), map_rivers::module()]
}
