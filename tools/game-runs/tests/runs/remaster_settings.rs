//! The Remaster Settings popup (Preferences, then Remaster Settings): OK
//! saves its settings to civ3remaster.ini and WindowsFileBox to
//! conquests.ini, a starting rate raised past the whole lowers the other,
//! Escape cancels without writing either, and UI Scale is disabled when
//! GameWidth and GameHeight are both set.

use std::path::Path;
use std::time::Duration;

use civ3_game_runs::Case;

use crate::expect_in;

const LIMIT: Duration = Duration::from_secs(120);

/// The title screen to the popup: Preferences, then Remaster Settings.
const OPEN: &str =
	"wait idle;click 287 593;wait idle;click 287 593;wait idle;click 140 738;wait idle";

/// The file's text; None where it does not exist.
fn read(path: &Path) -> Option<String> {
	match std::fs::read(path) {
		Ok(bytes) => Some(String::from_utf8_lossy(&bytes).into_owned()),
		Err(e) if e.kind() == std::io::ErrorKind::NotFound => None,
		Err(e) => panic!("{}: {e}", path.display()),
	}
}

/// Plays `script` with civ3remaster.ini holding `initial` and optional
/// hidden install folders (`CIV3R_OVERLAY_HIDE`), giving that file and the
/// game's conquests.ini (empty where the game wrote none) after.
fn play_with_hidden(
	case: &Case,
	initial: &str,
	hide: Option<&str>,
	script: &str,
) -> (String, String) {
	let overlay = case.scratch().join("overlay");
	std::fs::create_dir(&overlay).unwrap();
	let settings = case.scratch().join("civ3remaster.ini");
	std::fs::write(&settings, initial).unwrap();
	let mut command = case.command();
	command
		.env("CIV3R_OVERLAY", &overlay)
		.env("CIV3R_SETTINGS", &settings)
		.env("CIV3R_SCRIPT", format!("{script};quit"));
	if let Some(hide) = hide {
		command.env("CIV3R_OVERLAY_HIDE", hide);
	}
	case.run_ok("remaster_settings", command);
	let saved = read(&settings).unwrap_or_else(|| panic!("{} is gone", settings.display()));
	let prefs = read(&overlay.join("Conquests/conquests.ini")).unwrap_or_default();
	(saved, prefs)
}

fn play(case: &Case, initial: &str, script: &str) -> (String, String) {
	play_with_hidden(case, initial, None, script)
}

/// Every setting changed, then OK: Starting Science 70%, then Starting
/// Luxuries 60%, which lowers science to 40%.
#[test]
fn save() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let script = format!(
		"{OPEN};click 600 271;wait idle;click 580 410;wait idle;click 600 307;wait idle;click 580 429;wait idle;click 360 357;wait idle;click 685 389;wait idle;click 580 461;wait idle;click 360 421;wait idle;click 360 449;wait idle;click 600 482;wait idle;click 580 526;wait idle;click 600 518;wait idle;click 580 562;wait idle;click 663 572;wait idle"
	);
	let (saved, prefs) = play(&case, "[Debug]\nUpdateRate=90\n", &script);
	expect_in(&prefs, "WindowsFileBox=1");
	for line in [
		"[General]\n",
		"\nSkipIntro=1\n",
		"\nMenuMusic=ptw\n",
		"\nEdgeScroll=fullscreen\n",
		"\nScience=40\nLuxuries=60\n",
		"\nFullscreen=1\n",
		"\nScale=1.5\n",
		"\nUpdateRate=90\n",
	] {
		expect_in(&saved, line);
	}
}

/// Starting Science raised to 90% from 30% with Luxuries at 40%, which
/// lowers luxuries to 10%, then OK.
#[test]
fn rates_kept_whole() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let script =
		format!("{OPEN};click 600 271;wait idle;click 580 444;wait idle;click 663 572;wait idle");
	let (saved, _) = play(&case, "[NewGame]\nScience=30\nLuxuries=40\n", &script);
	expect_in(&saved, "\nScience=90\nLuxuries=10\n");
}

/// Settings toggled, then Escape cancels.
#[test]
fn cancel() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let initial = "[General]\nSkipIntro=0\nMenuMusic=conquests\nEdgeScroll=always\n[Display]\nFullscreen=0\nScale=1\n";
	let script = format!(
		"{OPEN};click 600 271;wait idle;click 580 410;wait idle;click 360 357;wait idle;click 360 421;wait idle;click 360 449;wait idle;click 600 482;wait idle;click 580 526;wait idle;click 600 518;wait idle;click 580 562;wait idle;key ESCAPE;wait idle"
	);
	let (saved, prefs) = play(&case, initial, &script);
	assert!(
		!prefs.contains("WindowsFileBox=1"),
		"WindowsFileBox written after cancel:\n{prefs}"
	);
	assert!(
		saved == initial,
		"civ3remaster.ini changed after cancel:\n{saved}"
	);
}

/// With both GameWidth and GameHeight set, Scale is disabled and kept.
#[test]
fn fixed_scale() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	// The disabled Scale picker clicked, and where its list would open over
	// its note, then SkipIntro toggled and OK.
	let script = format!(
		"{OPEN};click 600 380;wait idle;click 580 404;wait idle;click 360 430;wait idle;click 663 581;wait idle"
	);
	let (saved, _) = play(
		&case,
		"[Display]\nGameWidth=1024\nGameHeight=768\nScale=1.25\n",
		&script,
	);
	for line in [
		"\nGameWidth=1024\nGameHeight=768\n",
		"\nScale=1.25\n",
		"\nSkipIntro=1\n",
	] {
		expect_in(&saved, line);
	}
}

/// When Play the World's menu music is absent, the dropdown omits it so the
/// second choice is Civilization III.
#[test]
fn menu_music_omits_missing_track() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let script =
		format!("{OPEN};click 600 482;wait idle;click 580 526;wait idle;click 663 572;wait idle");
	let (saved, _) = play_with_hidden(
		&case,
		"[General]\nSkipIntro=0\nMenuMusic=conquests\n",
		Some("civ3PTW/Sounds/Menu"),
		&script,
	);
	expect_in(&saved, "\nMenuMusic=civ3\n");
}

/// When only one menu music track exists, the Menu Music picker is omitted
/// and civ3remaster.ini's existing value is left alone.
#[test]
fn menu_music_hidden_when_only_one_track() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let script = format!("{OPEN};click 360 439;wait idle;click 663 554;wait idle");
	let (saved, _) = play_with_hidden(
		&case,
		"[General]\nSkipIntro=0\nMenuMusic=ptw\n",
		Some("civ3PTW/Sounds/Menu,Sounds/Menu"),
		&script,
	);
	expect_in(&saved, "\nSkipIntro=1\n");
	expect_in(&saved, "\nMenuMusic=ptw\n");
}
