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
		.env("CIV3R_SETTINGS", folder.join("eightyshields.ini"));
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
			r"(?s)Eighty Shields v{} \(commit [0-9a-z]+(?:-dirty)?, inputs key [0-9a-z]+\)\n.*starting game\n.*window 'Eighty Shields'.*autotest: quit",
			regex_lite::escape(env!("CARGO_PKG_VERSION")),
		),
	);
}

#[test]
fn austria_player_setup() {
	let Some((case, folder)) = case("austria") else {
		return;
	};
	let root = folder.join("overlay/Conquests");
	std::fs::create_dir_all(root.join("Scenarios")).unwrap();
	std::fs::write(
		root.join("Scenarios/Austria.biq"),
		include_bytes!("../../../../scenarios/Austria.biq"),
	)
	.unwrap();
	let ini = root.join("conquests.ini");
	std::fs::write(
		&ini,
		b"[Conquests]\r\nPrefs Format=2\r\nLatest Scenario=Scenarios\\Austria.biq\r\n\
		  Faction0=32\r\nActualCiv0=16\r\nCustomLeaderName=Eleanor\r\nCustomGender=1\r\n\
		  Faction1=1\r\nFaction2=29\r\n",
	)
	.unwrap();
	// Civ-Content, Austria, choose Austria over Random, go back to world
	// setup, and accept the same settings with Rome and Byzantium.
	let mut command = command(&case, &folder);
	command.env("CIV3R_VALUE_DUMP", &folder).env(
		"CIV3R_SCRIPT",
		"wait idle;click 281 510;wait idle;click 281 510;wait idle;key RETURN;wait idle;\
		 key RETURN;wait idle;click 357 430;wait idle;key ESCAPE;wait idle;\
		 key RETURN;wait idle;key RETURN;wait idle;key RETURN;wait idle;hash;quit",
	);
	case.run_ok("austria", command);
	let values = std::fs::read_to_string(folder.join("0_values.txt")).unwrap();
	for (player, race, colour) in [(1, 32, 23), (2, 1, 1), (3, 29, 11)] {
		for (field, value) in [("race", race), ("colour", colour)] {
			let expected = format!("players[{player}].{field} = {value}");
			assert!(
				values.contains(&format!("\n{expected}\n")),
				"expected {expected}"
			);
		}
	}
	assert!(values.contains("\nplayers[1].custom_leader_name = \"\"\n"));
	let settings = std::fs::read_to_string(ini).unwrap();
	for key in [
		"Faction0=32",
		"ActualCiv0=16",
		"CustomLeaderName=Eleanor",
		"CustomGender=1",
	] {
		assert!(settings.lines().any(|line| line == key), "expected {key}");
	}
}

#[test]
fn critical_mass() {
	run_critical_mass("", "db897f741374fb40", "e25232b8b441285b");
}

#[test]
fn critical_mass_after_quick_start() {
	// Leave a smaller map via Ctrl+Shift+Q. Satellites reveals the new
	// world during player setup, before the new minimap is laid out.
	run_critical_mass(
		"wait idle;click 287 383;wait idle;click 287 383;wait idle;key RETURN;wait idle;\
		 key ctrl+shift+q;wait idle;key DOWN;wait idle;key RETURN;",
		"376c01ed30ed8372",
		"86fd4987b4d0402f",
	);
}

fn run_critical_mass(before: &str, opening: &str, playable: &str) {
	let Some((case, folder)) = case("critical-mass") else {
		return;
	};
	let root = folder.join("overlay/Conquests");
	std::fs::create_dir_all(root.join("Scenarios")).unwrap();
	std::fs::write(
		root.join("Scenarios/Critical Mass.biq"),
		include_bytes!("../../../../scenarios/Critical Mass.biq"),
	)
	.unwrap();
	std::fs::write(
		root.join("conquests.ini"),
		b"[Conquests]\r\nPrefs Format=2\r\nLatest Scenario=Scenarios\\Critical Mass.biq\r\nFaction0=1\r\n",
	)
	.unwrap();
	// Rome on Sid with Most Aggressive. Hash the opening message and
	// the playable map after dismissing it, at both city and unit limits.
	let mut command =
		case.command_hiding(&["Conquests/Scenarios", "Civ3PTW/Scenarios", "Scenarios"]);
	command.env("CIV3R_OVERLAY", folder.join("overlay")).env(
		"CIV3R_SCRIPT",
		format!(
			"{before}wait idle;click 281 510;wait idle;click 281 510;wait idle;key RETURN;wait idle;\
			 click 887 731;wait idle;click 799 611;wait idle;key RETURN;wait idle;hash;\
			 key RETURN;wait idle;hash;quit"
		),
	);
	expect(
		&case,
		command,
		0,
		&format!(r"(?s)autotest: value hash {opening}.*autotest: value hash {playable}"),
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
		r"unknown argument: --fast\nusage: EightyShields \[--game-dir",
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
		r"(?s)not found in .*[/\\]install.*or pass --game-dir <install directory>",
	);
}
