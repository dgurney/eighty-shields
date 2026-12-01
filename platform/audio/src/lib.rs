#![deny(unsafe_code)]

mod amb;
mod amb_file;
mod assets;
#[allow(unsafe_code)]
mod bridge;
mod engine;
mod mixer;
mod output;
mod wave;

const RATE: u32 = 44_100;
const BLOCK_FRAMES: usize = 662;
const TICK_MS: f64 = 30.0;

type GuestPath = [u8];

#[cfg(not(test))]
use bridge::{absolute_path, log, resolve_path};

#[cfg(test)]
fn log(_: Level, _: std::fmt::Arguments<'_>) {}

#[cfg(test)]
fn resolve_path(_: &GuestPath) -> Option<std::path::PathBuf> {
	None
}

#[cfg(test)]
fn absolute_path(path: &GuestPath) -> Vec<u8> {
	path.to_vec()
}

#[allow(dead_code)]
#[derive(Clone, Copy)]
enum Level {
	Trace,
	Debug,
	Info,
	Warn,
	Error,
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
