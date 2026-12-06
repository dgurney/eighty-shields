#![deny(unsafe_code)]
//! The game's files: the install presented as C:\Civ3 (`vfs`), files and
//! directory searches by the game's paths (`file`), the C runtime's buffered
//! streams (`stream`), INI files (`ini`), the remaster's own settings
//! (`config`) and the game's code page (`cp1252`).

pub mod config;
pub mod cp1252;
pub mod file;
pub mod ini;
mod path;
pub use path::{host_bytes, host_path};
pub mod stream;
pub mod vfs;

fn effect(operation: &'static str) {
	civ3_core::rounds::effect(operation);
}
