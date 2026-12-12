//! The build's version (`version`): its stamp, and the title screen's
//! suffix with the commit, which deterministic mode leaves out so that
//! screen hashes stay the same across commits. Deterministic mode is the
//! process's from its start, so each mode runs in a child process of the
//! test binary.

use std::env;
use std::process::Command;

use civ3_core::version::{self, Stamp};

/// The child's CIV3R_DETERMINISTIC.
const MODE: &str = "CIV3_VERSION_TEST_MODE";

#[test]
fn title_suffix() {
	if let Ok(mode) = env::var(MODE) {
		return check(mode == "1");
	}
	for mode in ["0", "1"] {
		let status = Command::new(env::current_exe().unwrap())
			.args(["--exact", "title_suffix", "--nocapture", "--test-threads=1"])
			.env(MODE, mode)
			.env("CIV3R_DETERMINISTIC", mode)
			.status()
			.unwrap();
		assert!(status.success(), "CIV3R_DETERMINISTIC={mode}: {status}");
	}
}

fn check(deterministic: bool) {
	assert_eq!(civ3_core::clock::deterministic(), deterministic);
	// Before the executable registers its stamp, or without one.
	assert_eq!(version::commit_hash(), "unknown");
	assert_eq!(version::stamp().inputs_key, "unknown");
	version::set_stamp(Stamp {
		commit: "0123abcd",
		inputs_key: "0123456789abcdef0123456789abcdef01234567",
	});
	// The first stamp stays.
	version::set_stamp(Stamp {
		commit: "ffffffff",
		inputs_key: "unknown",
	});
	assert_eq!(version::commit_hash(), "0123abcd");
	assert_eq!(
		version::stamp().inputs_key,
		"0123456789abcdef0123456789abcdef01234567"
	);
	let expected = if deterministic {
		String::new()
	} else {
		format!(" (Eighty Shields v{}, 0123abcd)", version::VERSION)
	};
	assert_eq!(version::VERSION, env!("CARGO_PKG_VERSION"));
	assert_eq!(version::title_suffix(), expected);
}
