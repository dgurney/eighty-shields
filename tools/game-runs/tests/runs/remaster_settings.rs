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

/// Every setting changed, then OK: Starting Science 70%, then Starting
/// Luxuries 60%, which lowers science to 40%.
#[test]
fn save() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let script = format!(
		"{OPEN};click 600 308;wait idle;click 580 447;wait idle;click 600 344;wait idle;click 580 466;wait idle;click 360 394;wait idle;click 685 426;wait idle;click 580 498;wait idle;click 360 458;wait idle;click 360 486;wait idle;click 663 535;wait idle"
	);
	let (saved, prefs) = play(&case, "[Debug]\nUpdateRate=90\n", &script);
	expect_in(&prefs, "WindowsFileBox=1");
	for line in [
		"[General]\n",
		"\nSkipIntro=1\n",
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
		format!("{OPEN};click 600 308;wait idle;click 580 481;wait idle;click 663 535;wait idle");
	let (saved, _) = play(&case, "[NewGame]\nScience=30\nLuxuries=40\n", &script);
	expect_in(&saved, "\nScience=90\nLuxuries=10\n");
}

/// Settings toggled, then Escape cancels.
#[test]
fn cancel() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let initial = "[General]\nSkipIntro=0\n[Display]\nFullscreen=0\nScale=1\n";
	let script = format!(
		"{OPEN};click 600 308;wait idle;click 580 447;wait idle;click 360 394;wait idle;click 360 458;wait idle;click 360 486;wait idle;key ESCAPE;wait idle"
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
		"{OPEN};click 600 423;wait idle;click 580 525;wait idle;click 360 473;wait idle;click 663 539;wait idle"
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
