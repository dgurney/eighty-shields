//! The Remaster Settings popup (Preferences, then Remaster Settings): OK
//! saves all three of its settings to civ3remaster.ini and WindowsFileBox to
//! conquests.ini, Escape cancels without writing either, and UI Scale is
//! disabled when GameWidth and GameHeight are both set.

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

/// Plays `script` with civ3remaster.ini holding `initial`, giving that file
/// and the game's conquests.ini (empty where the game wrote none) after.
fn play(case: &Case, initial: &str, script: &str) -> (String, String) {
	let overlay = case.scratch().join("overlay");
	std::fs::create_dir(&overlay).unwrap();
	let settings = case.scratch().join("civ3remaster.ini");
	std::fs::write(&settings, initial).unwrap();
	let mut command = case.command();
	command
		.env("CIV3R_OVERLAY", &overlay)
		.env("CIV3R_SETTINGS", &settings)
		.env("CIV3R_SCRIPT", format!("{script};quit"));
	case.run_ok("remaster_settings", command);
	let saved = read(&settings).unwrap_or_else(|| panic!("{} is gone", settings.display()));
	let prefs = read(&overlay.join("Conquests/conquests.ini")).unwrap_or_default();
	(saved, prefs)
}

/// All four settings changed, then OK.
#[test]
fn save() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let script = format!(
		"{OPEN};click 360 354;wait idle;click 685 387;wait idle;click 580 458;wait idle;click 360 418;wait idle;click 360 446;wait idle;click 663 487;wait idle"
	);
	let (saved, prefs) = play(&case, "[Debug]\nUpdateRate=90\n", &script);
	expect_in(&prefs, "WindowsFileBox=1");
	for line in [
		"[General]\n",
		"\nSkipIntro=1\n",
		"\nFullscreen=1\n",
		"\nScale=1.5\n",
		"\nUpdateRate=90\n",
	] {
		expect_in(&saved, line);
	}
}

/// Settings toggled, then Escape cancels.
#[test]
fn cancel() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let initial = "[General]\nSkipIntro=0\n[Display]\nFullscreen=0\nScale=1\n";
	let script = format!(
		"{OPEN};click 360 354;wait idle;click 360 418;wait idle;click 360 446;wait idle;key ESCAPE;wait idle"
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
	// The disabled Scale picker clicked, and where its list would open below
	// the last row, then SkipIntro toggled and OK.
	let script = format!(
		"{OPEN};click 600 378;wait idle;click 580 475;wait idle;click 360 427;wait idle;click 663 496;wait idle"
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
