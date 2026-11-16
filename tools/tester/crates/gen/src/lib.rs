//! Makes the tester's tests and the states they start from. Adding a kind or a test
//! module: crates/gen-core/ADDING.md.

pub mod args;
pub mod build;
pub mod gen_blocks;
pub mod gen_edge;
pub mod gen_forms;
pub mod gen_funcs;
pub mod gen_sweep;
pub mod gen_x87;
pub mod harness;
pub mod isa;
pub mod known;
pub mod layout;
pub mod lift;
pub mod pack;
pub mod program;
pub mod profile;
mod proof;
pub mod random;
pub mod regex;
pub mod state;
pub mod templates;
pub mod toml;
pub mod util;
pub mod values;
