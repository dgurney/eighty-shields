#![deny(unsafe_code)]
//! The game's sound engine (in place of sound.dll), its mixer's output on
//! the host's device, and the playback streams that the movies' sound plays
//! through.

use std::sync::atomic::{AtomicBool, Ordering};

use civ3_core::log::{Level, log};

mod amb;
mod amb_file;
mod assets;
mod engine;
mod host;
mod mixer;
mod output;
#[cfg(not(test))]
#[allow(unsafe_code)]
pub mod playback;
pub mod sound;
mod wave;

/// Check a unit effect without opening an audio device. For an AMB, return
/// the named samples the mixer would silently skip.
pub fn check_unit_sound(path: &[u8], ambience: bool) -> Result<Vec<Vec<u8>>, u32> {
	let mut waves = assets::WaveCache::default();
	if !ambience {
		waves.load(path)?;
		return Ok(Vec::new());
	}
	let load = amb_file::AmbCache::default().prepare(&mut waves, path, true)?;
	Ok(load.unavailable_samples())
}

pub use sound::{
	ControlValues, Device, Kind, NO_DEVICE, OK, Sound, VERSION, advance_virtual_time, create,
	create_device, delete_device, initialize_device, shutdown_device, start_timer, stop_timer,
};

// The mixer and movie playback run on audio threads. Only the final
// output is muted, so both clocks and the player's volume controls keep working.
static FOCUS_MUTED: AtomicBool = AtomicBool::new(false);

pub fn set_focus_muted(muted: bool) {
	FOCUS_MUTED.store(muted, Ordering::Relaxed);
}

pub fn focus_muted() -> bool {
	FOCUS_MUTED.load(Ordering::Relaxed)
}

const RATE: u32 = 44_100;
const BLOCK_FRAMES: usize = 662;
const TICK_MS: f64 = 30.0;

type GamePath = [u8];

#[cfg(not(test))]
use civ3_io::vfs::{absolute as absolute_path, resolve as resolve_path};

#[cfg(test)]
fn resolve_path(_: &GamePath) -> Option<std::path::PathBuf> {
	None
}

#[cfg(test)]
fn absolute_path(path: &GamePath) -> Vec<u8> {
	path.to_vec()
}

mod result {
	pub const OK: u32 = 0;
	pub const DISABLED: u32 = 1;
	pub const NO_DEVICE: u32 = 3;
	pub const FILE_ERROR: u32 = 8;
	pub const BAD_PARAMETER: u32 = 0xa;
	pub const UNSUPPORTED: u32 = 0xb;
	pub const EXISTS: u32 = 0xc;
	pub const ALREADY_PLAYING: u32 = 0xe;
	pub const PENDING: u32 = 0xf;
	pub const BAD_WAVE: u32 = 0x12;
	pub const NOT_LOADED: u32 = 0x13;
	pub const NOT_PLAYING: u32 = 0x14;
	pub const FADE_IDLE: u32 = 0x15;
	pub const EMPTY_SLOT: u32 = 0x24;
	pub const DELETE_PENDING: u32 = 0x28;
}
