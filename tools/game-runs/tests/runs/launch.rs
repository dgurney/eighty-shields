//! The game runs on the install to its first screen and leaves it on its
//! scripted session's quit (SDL's video, the settings, the scripted session,
//! the VFS running, the game's objects made and WinMain started), and the
//! launcher refuses an argument it does not know and a folder without the
//! game.

use std::path::{Path, PathBuf};
use std::process::Command;
use std::time::Duration;

use civ3_game_runs::Case;
use regex_lite::Regex;

/// The case and its folder, which holds the overlay and the settings.
fn case(name: &str) -> Option<(Case, PathBuf)> {
	let case = Case::start(Duration::from_secs(60))?;
	let folder = case.scratch().join(name);
	std::fs::create_dir(&folder).unwrap();
	Some((case, folder))
}

fn command(case: &Case, folder: &Path) -> Command {
	let mut command = case.command();
	command
		.env("CIV3R_OVERLAY", folder.join("overlay"))
		.env("CIV3R_SETTINGS", folder.join("civ3remaster.ini"));
	command
}

#[track_caller]
fn expect(case: &Case, command: Command, status: i32, pattern: &str) {
	let run = case.run(command);
	assert!(
		run.status.code() == Some(status) && Regex::new(pattern).unwrap().is_match(&run.output),
		"exit {} (wanted {status}), output:\n{}",
		run.status,
		run.output
	);
}

#[test]
fn start() {
	let Some((case, folder)) = case("start") else {
		return;
	};
	let mut command = command(&case, &folder);
	// Five seconds of game time in, past the first screen.
	command
		.env("CIV3R_SCRIPT", "5000 quit")
		.arg("--game-dir")
		.arg(case.install());
	expect(
		&case,
		command,
		0,
		&format!(
			r"(?s)Civ3 Remaster v{} \(commit [0-9a-z]+(?:-dirty)?, inputs key [0-9a-z]+\)\n.*starting game\n.*autotest: quit",
			regex_lite::escape(env!("CARGO_PKG_VERSION")),
		),
	);
}

#[test]
fn usage() {
	let Some((case, folder)) = case("usage") else {
		return;
	};
	let mut command = command(&case, &folder);
	command.arg("--fast");
	expect(
		&case,
		command,
		2,
		r"unknown argument: --fast\nusage: Civ3Remaster \[--game-dir",
	);
}

/// A folder without the game is refused before the platform starts.
#[test]
fn install() {
	let Some((case, folder)) = case("install") else {
		return;
	};
	let mut command = command(&case, &folder);
	command.arg("--game-dir").arg(&folder);
	expect(
		&case,
		command,
		1,
		r"conquests\.biq not found in [^\n]+[/\\]install[/\\]Conquests\.\n",
	);
}
