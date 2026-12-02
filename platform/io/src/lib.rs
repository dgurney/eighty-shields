#![deny(unsafe_code)]
#![cfg_attr(not(feature = "bridge"), allow(dead_code))]

#[cfg(feature = "bridge")]
#[allow(unsafe_code)]
mod bridge;
mod config;
pub mod cp1252;
mod file;
mod ini;
mod path;
pub use path::{host_bytes, host_path};
mod stream;
pub mod vfs;

fn effect(_operation: &'static std::ffi::CStr) {
	#[cfg(all(feature = "bridge", not(test)))]
	bridge::ffi::io_effect(_operation.to_bytes_with_nul());
}
