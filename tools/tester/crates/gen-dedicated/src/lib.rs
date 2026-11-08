//! The overrides suite's dedicated tests over the install's files: dcl, text, flc and pcx.
//! crates/gen-core/PORTING.md says what a module crate gives core.

pub mod common;
pub mod corpus;
pub mod dcl;
pub mod flc;
pub mod pcx;
pub mod text;

use civ3_gen_core::registry::Module;

pub fn modules() -> Vec<Module> {
    vec![dcl::module(), flc::module(), text::module(), pcx::module()]
}
