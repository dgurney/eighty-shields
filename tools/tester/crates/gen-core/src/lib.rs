//! The overrides suite: an override's arguments become states, and the states with the
//! copies of the original become tests. ADDING.md says how module crates add to it.

pub mod generate;
pub mod heap;
pub mod kinds;
pub mod make_args;
pub mod reached;
pub mod registry;
pub mod relocation;
pub mod sequence;
pub mod suite;
pub mod ui_order;
