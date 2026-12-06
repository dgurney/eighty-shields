//! The build's stamps: the short hash of the commit it was built from and
//! the inputs key of its source tree, which network peers compare. CMake's
//! build runs it on every build (CMakeLists.txt, "The build's stamps").
//!
//!   civ3-stamp <source dir> <stamps.rs>   writes the stamps as Rust, which
//!                                         the build compiles into an object
//!                                         of their own
//!   civ3-stamp --inputs-key <dir>         prints the inputs key of dir
//!
//! The stamps' file is written only when they change, so that the build of
//! an unchanged tree compiles and links nothing again.

mod key;

use std::ffi::OsString;
use std::path::Path;
use std::process::ExitCode;

type Error = Box<dyn std::error::Error + Send + Sync>;

const UNKNOWN: &str = "unknown";

fn main() -> ExitCode {
	let args: Vec<OsString> = std::env::args_os().skip(1).collect();
	let result = match args.as_slice() {
		[flag, dir] if flag == "--inputs-key" => key::Source::open(Path::new(dir))
			.and_then(|source| source.inputs_key())
			.map(|key| println!("{key}")),
		[source, out] if !source.to_string_lossy().starts_with('-') => {
			write_stamps(Path::new(source), Path::new(out))
		}
		_ => {
			eprintln!("usage: civ3-stamp <source dir> <stamps.rs> | --inputs-key <dir>");
			return ExitCode::from(2);
		}
	};
	match result {
		Ok(()) => ExitCode::SUCCESS,
		Err(e) => {
			eprintln!("civ3-stamp: {e}");
			ExitCode::FAILURE
		}
	}
}

/// Writes the stamps of the tree at `source` to `out` where they changed.
/// A key that can't be taken is "unknown", which civ3-net reads as a build
/// that can't be compared with another.
fn write_stamps(source: &Path, out: &Path) -> Result<(), Error> {
	let (commit, key) = match key::Source::open(source) {
		Ok(source) => (source.commit(), source.inputs_key()),
		Err(e) => (None, Err(e)),
	};
	let commit = commit.as_deref().unwrap_or(UNKNOWN);
	let key_text = key.as_ref().map_or(UNKNOWN.to_owned(), ToString::to_string);
	let text = stamps_source(commit, &key_text);
	if std::fs::read(out).is_ok_and(|old| old == text.as_bytes()) {
		return Ok(());
	}
	std::fs::write(out, text).map_err(|e| format!("{}: {e}", out.display()))?;
	match key {
		Ok(key) => println!("civ3-stamp: build {commit}, inputs key {key}"),
		Err(e) => eprintln!(
			"warning: the source tree's inputs key could not be taken ({e}): this build can't be \
			 compared with another, so network games refuse such builds unless both players allow \
			 them ([Network] AllowUncomparedBuilds in civ3remaster.ini)"
		),
	}
	Ok(())
}

/// The stamps as a crate of their own: functions, as civ3-main calls them,
/// that return NUL-terminated strings. The stamps are hex digits or
/// "unknown", which need no escaping.
fn stamps_source(commit: &str, key: &str) -> String {
	format!(
		"// The build's stamps, written by civ3-stamp (tools/stamp).\n\
		 #![no_std]\n\
		 \n\
		 #[unsafe(no_mangle)]\n\
		 pub extern \"C\" fn civ3_build_commit() -> *const core::ffi::c_char {{\n\
		 \tc\"{commit}\".as_ptr()\n\
		 }}\n\
		 \n\
		 #[unsafe(no_mangle)]\n\
		 pub extern \"C\" fn civ3_inputs_key() -> *const core::ffi::c_char {{\n\
		 \tc\"{key}\".as_ptr()\n\
		 }}\n"
	)
}
