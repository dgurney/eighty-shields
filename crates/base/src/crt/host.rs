//! The runtime's exit, which the host owns.

use civ3_core::log::{Level, log};

/// exit: the process ends with `status`. The game's own teardown (its
/// static objects' destructors) is the host's, run before this where the
/// host has any.
pub fn exit(status: u32) -> ! {
	log(
		Level::Debug,
		format_args!("native process exit, code {status}"),
	);
	std::process::exit(status as i32)
}
