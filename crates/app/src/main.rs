//! The launcher, which starts the game with the assets of the Civilization
//! III Complete install it finds (`--game-dir`, CIV3_DIR, an app bundle's,
//! or the executable's own folder), with the writes that the overlay
//! takes, the settings, the scripted session, SDL's video and the VFS,
//! then the game's process (`game_start::initialize_game_process`) and the
//! game (`game_start::start_game`).
//!
//! The process's main and, on iOS, the game's larger stack are the
//! platform's (`civ3-main`), which runs `run` with the process's
//! arguments.

use std::env;
use std::ffi::{OsStr, OsString};
use std::fs;
use std::path::{Path, PathBuf};

// Windows's canonical paths in their plain form (C:\..., not the verbatim
// \\?\C:\...), as the VFS makes its own, for messages and the logs.
#[cfg(windows)]
use dunce::canonicalize;
#[cfg(not(windows))]
use std::fs::canonicalize;

use civ3_core::log::{self, Level, log};
use civ3_core::version::{self, Stamp};
use civ3_io::{config, vfs};
use civ3_window::start;

use crate::game_start;

// A failure of the start, its message and the process's status.
struct Failure(String, u8);

fn usage_error(message: &str) -> Failure {
	Failure(
		format!(
			"{message}\nusage: Civ3Remaster [--game-dir <Civilization III Complete directory>]"
		),
		2,
	)
}

fn set_log_level_from_env() -> Result<(), Failure> {
	let Some(value) = env::var_os("CIV3R_LOG") else {
		return Ok(());
	};
	let level = value
		.to_str()
		.and_then(Level::from_name)
		.ok_or_else(|| usage_error("CIV3R_LOG must be one of trace, debug, info, warn, error"))?;
	log::set_level(level);
	Ok(())
}

fn self_dir() -> Result<PathBuf, Failure> {
	start::base_path().map_err(|error| {
		Failure(
			format!("cannot find the directory of this program: {error}"),
			1,
		)
	})
}

// A bundled install: Contents/Resources/game on macOS, game/ beside the
// executable elsewhere.
fn bundled_conquests_dir() -> Result<Option<PathBuf>, Failure> {
	let dir = self_dir()?.join("game").join("Conquests");
	Ok(dir.join("conquests.biq").exists().then_some(dir))
}

fn parse_options(args: impl IntoIterator<Item = OsString>) -> Result<Option<PathBuf>, Failure> {
	let mut game_dir = None;
	let mut args = args.into_iter().skip(1);
	while let Some(arg) = args.next() {
		if arg != "--game-dir" {
			return Err(usage_error(&format!(
				"unknown argument: {}",
				arg.to_string_lossy()
			)));
		}
		let dir = args
			.next()
			.ok_or_else(|| usage_error("--game-dir needs a directory"))?;
		game_dir = Some(PathBuf::from(dir));
	}
	Ok(game_dir)
}

// The Conquests directory: given explicitly, carried by the app bundle, or
// next to the executable (a drop-in install).
fn find_conquests_dir(
	game_dir: Option<PathBuf>,
	bundled: Option<&Path>,
) -> Result<PathBuf, Failure> {
	if let Some(dir) = game_dir {
		return Ok(dir.join("Conquests"));
	}
	if let Some(dir) = env::var_os("CIV3_DIR") {
		return Ok(Path::new(&dir).join("Conquests"));
	}
	if let Some(dir) = bundled {
		return Ok(dir.to_path_buf());
	}
	self_dir()
}

// std::filesystem::weakly_canonical's reading: the longest existing prefix
// made canonical, the rest appended.
fn weakly_canonical(path: &Path) -> PathBuf {
	let absolute = std::path::absolute(path).unwrap_or_else(|_| path.to_path_buf());
	let mut existing = absolute.as_path();
	let mut rest = Vec::new();
	loop {
		if let Ok(canonical) = canonicalize(existing) {
			return rest
				.iter()
				.rev()
				.fold(canonical, |path, part: &&OsStr| path.join(part));
		}
		match (existing.parent(), existing.file_name()) {
			(Some(parent), Some(name)) => {
				rest.push(name);
				existing = parent;
			}
			_ => return absolute,
		}
	}
}

// Where file writes go instead of the install: canonical, so that one
// directory always gets the same lock files and cache keys.
fn make_overlay(dir: &Path) -> Result<PathBuf, Failure> {
	let made = fs::create_dir_all(dir).and_then(|()| canonicalize(dir));
	match made {
		Ok(dir) if dir.is_dir() => Ok(dir),
		Ok(_) => Err(Failure(
			format!(
				"cannot use {} as the overlay: not a directory",
				dir.display()
			),
			1,
		)),
		Err(error) => Err(Failure(
			format!("cannot use {} as the overlay: {error}", dir.display()),
			1,
		)),
	}
}

// CIV3R_OVERLAY (tests).
fn overlay_from_env() -> Result<Option<PathBuf>, Failure> {
	let Some(dir) = env::var_os("CIV3R_OVERLAY") else {
		return Ok(None);
	};
	if dir.is_empty() {
		return Err(usage_error("CIV3R_OVERLAY is set but empty"));
	}
	make_overlay(Path::new(&dir)).map(Some)
}

// App bundles may be read-only: their writes go to the user's data folder,
// laid out like the install (an iOS app's Documents).
fn user_data_dir() -> Result<PathBuf, Failure> {
	let dir = if cfg!(target_os = "ios") {
		start::documents().map_err(|error| {
			Failure(
				format!("cannot find the app's Documents folder: {error}"),
				1,
			)
		})?
	} else {
		start::pref_path("", "Civ3Remaster").map_err(|error| {
			Failure(
				format!("cannot find a folder for settings and saves: {error}"),
				1,
			)
		})?
	};
	make_overlay(&dir)
}

// CIV3R_OVERLAY_HIDE (tests): folders of the install, separated by commas
// and relative to it, whose contents the overlay hides.
fn hide_from_env(overlay: bool) -> Result<(), Failure> {
	let Some(hide) = env::var_os("CIV3R_OVERLAY_HIDE").filter(|hide| !hide.is_empty()) else {
		return Ok(());
	};
	if !overlay {
		return Err(usage_error("CIV3R_OVERLAY_HIDE needs CIV3R_OVERLAY"));
	}
	let hide = hide.to_string_lossy();
	for folder in hide.split(',') {
		if folder.is_empty() {
			continue;
		}
		let mut guest = vfs::INSTALL.to_vec();
		guest.push(b'\\');
		guest.extend(
			civ3_io::cp1252::from_utf8(folder.as_bytes())
				.into_iter()
				.map(|byte| if byte == b'/' { b'\\' } else { byte }),
		);
		vfs::hide(&guest);
	}
	Ok(())
}

// The platform started for the game: the log's level, the open files'
// limit, the install and the overlay, the settings, the scripted session,
// SDL's video and the VFS.
fn start(args: impl IntoIterator<Item = OsString>) -> Result<(), Failure> {
	set_log_level_from_env()?;
	#[cfg(unix)]
	civ3_core::process::raise_open_file_limit();
	let game_dir = parse_options(args)?;
	let bundled = bundled_conquests_dir()?;
	let conquests = weakly_canonical(&find_conquests_dir(game_dir, bundled.as_deref())?);
	let in_bundle = bundled
		.as_deref()
		.is_some_and(|bundled| canonicalize(bundled).ok() == canonicalize(&conquests).ok());
	let overlay = match overlay_from_env()? {
		None if in_bundle => Some(user_data_dir()?),
		overlay => overlay,
	};
	if !conquests.join("conquests.biq").is_file() {
		return Err(Failure(
			format!(
				"conquests.biq not found in {}.\nPlace this program in the Conquests folder of Civilization III Complete,\nor pass --game-dir <install directory>.",
				conquests.display()
			),
			1,
		));
	}
	let root = conquests.parent().unwrap_or(&conquests).to_path_buf();
	log(
		Level::Info,
		format_args!("Civilization III Complete at {}", root.display()),
	);
	// The bundle's settings sit with its saves, at the top of the overlay.
	// CIV3R_SETTINGS names another file, for tests that need their own.
	let settings = match env::var_os("CIV3R_SETTINGS").filter(|path| !path.is_empty()) {
		Some(path) => PathBuf::from(path),
		None => match (&overlay, in_bundle) {
			(Some(overlay), true) => overlay.join("civ3remaster.ini"),
			_ => self_dir()?.join("civ3remaster.ini"),
		},
	};
	if !config::load_settings(settings) {
		return Err(Failure(String::new(), 1));
	}
	civ3_autotest::init();
	start::init_video(
		"Civilization III Remaster",
		env!("CARGO_PKG_VERSION"),
		"dev.gurney.civ3remaster",
	)
	.map_err(|error| Failure(format!("SDL_Init failed: {error}"), 1))?;
	vfs::init(root, vfs::GAME_FOLDER);
	if let Some(overlay) = &overlay {
		vfs::set_overlay(overlay.clone());
	}
	hide_from_env(overlay.is_some())?;
	let Stamp { commit, inputs_key } = version::stamp();
	log(
		Level::Info,
		format_args!(
			"Civ3 Remaster v{} (commit {commit}, inputs key {inputs_key})",
			version::VERSION,
		),
	);
	Ok(())
}

/// The game run with the process's arguments: it ends the process with
/// WinMain's status. What returns is a failed start's status, for the
/// process's exit.
pub fn run(args: impl IntoIterator<Item = OsString>) -> u8 {
	if let Err(Failure(message, status)) = start(args) {
		if !message.is_empty() {
			eprintln!("{message}");
		}
		return status;
	}
	game_start::start_game(game_start::initialize_game_process())
}

#[cfg(test)]
mod tests {
	use super::*;

	fn args(list: &[&str]) -> Vec<OsString> {
		list.iter().map(OsString::from).collect()
	}

	#[test]
	fn options_take_the_game_dir_and_refuse_others() {
		assert_eq!(
			parse_options(args(&["Civ3Remaster", "--game-dir", "/games/civ3"]))
				.ok()
				.flatten(),
			Some(PathBuf::from("/games/civ3"))
		);
		assert!(parse_options(args(&["Civ3Remaster"])).is_ok_and(|dir| dir.is_none()));
		let Err(Failure(message, 2)) = parse_options(args(&["Civ3Remaster", "--fast"])) else {
			panic!("an unknown argument is a usage error");
		};
		assert!(message.starts_with("unknown argument: --fast\nusage: Civ3Remaster"));
		assert!(parse_options(args(&["Civ3Remaster", "--game-dir"])).is_err());
	}

	#[test]
	fn weakly_canonical_keeps_the_missing_rest() {
		let dir = std::env::temp_dir();
		let canonical = canonicalize(&dir).unwrap();
		assert_eq!(
			weakly_canonical(&dir.join("no-such-civ3").join("Conquests")),
			canonical.join("no-such-civ3").join("Conquests")
		);
	}
}
