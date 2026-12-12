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
pub mod instance_lock;
pub mod lifetime;
pub mod log;
pub mod process;
pub mod profile;
pub mod rounds;
mod thread;
pub mod timer;
pub mod version;
