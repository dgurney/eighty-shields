//! The build's stamps from the command line (civ3_stamp):
//!
//!   civ3-stamp --inputs-key <dir>         prints the inputs key of dir
//!   civ3-stamp <source dir> <stamps.rs>   writes the stamps as the game's
//!                                         build script does, where they
//!                                         changed

use std::ffi::OsString;
use std::path::Path;
use std::process::ExitCode;

fn main() -> ExitCode {
	let args: Vec<OsString> = std::env::args_os().skip(1).collect();
	let result = match args.as_slice() {
		[flag, dir] if flag == "--inputs-key" => civ3_stamp::Source::open(Path::new(dir))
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

fn write_stamps(source: &Path, out: &Path) -> Result<(), civ3_stamp::Error> {
	let stamps = civ3_stamp::stamps(source);
	if !civ3_stamp::write(&stamps, out)? {
		return Ok(());
	}
	match &stamps.inputs_key {
		Ok(key) => println!("civ3-stamp: build {}, inputs key {key}", stamps.commit),
		Err(e) => eprintln!("warning: {}", civ3_stamp::unknown_key_warning(e)),
	}
	Ok(())
}
