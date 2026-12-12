//! The build's stamps: the short hash of the commit it was built from and
//! the inputs key of its source tree, which network peers compare. The
//! game's build script takes them on every build (platform/main), as Rust
//! that it writes only when they changed, so that the build of an unchanged
//! tree compiles and links nothing again.

mod key;

use std::path::{Path, PathBuf};

pub use key::{Inputs, Source};

pub type Error = Box<dyn std::error::Error + Send + Sync>;

/// A stamp that can't be taken: a tree without git of its own has no
/// commit, and civ3-net reads an unknown key as a build that can't be
/// compared with another.
pub const UNKNOWN: &str = "unknown";

/// The stamps of a source tree.
pub struct Stamps {
	pub commit: String,
	pub inputs_key: Result<String, Error>,
	/// What to watch for a change of the stamps, where the key was taken.
	pub watched: Vec<PathBuf>,
}

/// The stamps of the tree at `dir`.
pub fn stamps(dir: &Path) -> Stamps {
	let (commit, inputs) = match Source::open(dir) {
		Ok(source) => (source.commit(), source.inputs()),
		Err(e) => (None, Err(e)),
	};
	let (inputs_key, dirty, watched) = match inputs {
		Ok(inputs) => (Ok(inputs.key.to_string()), inputs.dirty, inputs.watched),
		Err(e) => (Err(e), false, Vec::new()),
	};
	let commit = match commit {
		Some(hash) if dirty => format!("{hash}-dirty"),
		Some(hash) => hash,
		None => UNKNOWN.to_owned(),
	};
	Stamps {
		commit,
		inputs_key,
		watched,
	}
}

/// The stamps as the constants that civ3-main includes. They are hex digits
/// (with an optional "-dirty" suffix on the commit) or "unknown", which
/// need no escaping.
pub fn rust(stamps: &Stamps) -> String {
	let key = stamps.inputs_key.as_deref().unwrap_or(UNKNOWN);
	format!(
		"// The build's stamps, written by civ3-stamp (tools/stamp).\n\
		 const COMMIT: &str = \"{}\";\n\
		 const INPUTS_KEY: &str = \"{key}\";\n",
		stamps.commit
	)
}

/// Writes the stamps' Rust to `out` where it changed: whether it did.
pub fn write(stamps: &Stamps, out: &Path) -> Result<bool, Error> {
	let text = rust(stamps);
	if std::fs::read(out).is_ok_and(|old| old == text.as_bytes()) {
		return Ok(false);
	}
	std::fs::write(out, text).map_err(|e| format!("{}: {e}", out.display()))?;
	Ok(true)
}

/// Why a build's key is unknown, for its build to say.
pub fn unknown_key_warning(e: &Error) -> String {
	format!(
		"the source tree's inputs key could not be taken ({e}): this build can't be compared \
		 with another, so network games refuse such builds unless both players allow them \
		 ([Network] AllowUncomparedBuilds in eightyshields.ini)"
	)
}
