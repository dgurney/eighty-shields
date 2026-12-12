#![deny(unsafe_code)]
//! The process's host services: the clocks, the timers and the waits in
//! place of the original's spins, logging and fatal errors, the end of the
//! process, the single-instance lock, GUIDs and the build's version. `rounds`
//! is what the repeated-rounds check sees of a redrawing loop's round.

#[cfg(not(target_has_atomic = "64"))]
compile_error!("the game clocks and timers require 64-bit atomics");

pub mod clock;
pub mod guid;
pub mod hash;
#[cfg(not(target_os = "emscripten"))]
pub mod instance_lock;
#[cfg(target_os = "emscripten")]
pub mod instance_lock {
	// Each page has its own file system. The browser guards the persistent
	// storage before the game starts.
	pub fn acquire(_: &str, _: &std::path::Path) -> bool {
		true
	}
	pub fn release() {}
}
pub mod lifetime;
pub mod log;
pub mod process;
pub mod profile;
pub mod rounds;
mod thread;
pub mod timer;
pub mod version;
