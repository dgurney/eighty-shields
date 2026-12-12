//! The build's version: its package version, its commit and the inputs key of
//! the source tree it was built from, which the executable registers as it
//! starts (the stamps change with almost every commit, so only the
//! executable's own code holds them), and the suffix of the title screen's
//! version line.

use std::sync::OnceLock;

use crate::clock;

pub const APP_NAME: &str = "Eighty Shields";
pub const APP_ID: &str = "dev.gurney.eightyshields";
pub const VERSION: &str = env!("CARGO_PKG_VERSION");

#[derive(Clone, Copy, Debug)]
pub struct Stamp {
	// Short git commit hash (with "-dirty" when uncommitted build inputs
	// differ from HEAD), or "unknown" when built without git metadata.
	pub commit: &'static str,
	// The source tree's inputs key, or "unknown" where it could not be taken.
	pub inputs_key: &'static str,
}

static STAMP: OnceLock<Stamp> = OnceLock::new();

pub fn set_stamp(stamp: Stamp) {
	let _ = STAMP.set(stamp);
}

pub fn stamp() -> Stamp {
	STAMP.get().copied().unwrap_or(Stamp {
		commit: "unknown",
		inputs_key: "unknown",
	})
}

pub fn commit_hash() -> &'static str {
	stamp().commit
}

// Deterministic runs omit the build details so golden and benchmark screen
// hashes stay the same across commits.
pub fn title_suffix() -> &'static str {
	suffix_for(commit_hash())
}

pub(crate) fn suffix_for(commit: &str) -> &'static str {
	static SUFFIX: OnceLock<String> = OnceLock::new();
	if clock::deterministic() {
		""
	} else {
		SUFFIX.get_or_init(|| format!(" ({APP_NAME} v{VERSION}, {commit})"))
	}
}
