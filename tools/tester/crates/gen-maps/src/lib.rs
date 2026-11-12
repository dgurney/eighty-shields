//! The overrides suite's map generation: its kinds and worlds. `modules()` is all the top
//! crate takes of it.

pub mod map_generation;
pub mod map_placement;
pub mod map_rivers;
pub mod map_slots;
pub mod map_terrain;

use civ3_gen_core::registry::Module;

pub fn modules() -> Vec<Module> {
    vec![map_generation::module(), map_placement::module(), map_terrain::module(), map_rivers::module(), map_slots::module()]
}
