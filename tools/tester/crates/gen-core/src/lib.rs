//! The overrides suite (gen_overrides.py): an override's arguments become states,
//! and the states with the copies of the original become tests. PORTING.md's
//! addendum in crates/gen says how module crates add to it.

pub mod generate;
pub mod heap;
pub mod kinds;
pub mod make_args;
pub mod owners;
pub mod reached;
pub mod registry;
pub mod relocation;
pub mod sequence;
pub mod suite;
pub mod ui_order;
