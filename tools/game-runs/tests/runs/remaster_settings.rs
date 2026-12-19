//! The Remaster Settings popup (Preferences, then Remaster Settings): OK
//! saves its settings to eightyshields.ini and WindowsFileBox to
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

/// Plays `script` with eightyshields.ini holding `initial` and optional
/// hidden install folders (`CIV3R_OVERLAY_HIDE`), giving that file and the
/// game's conquests.ini (empty where the game wrote none) after.
fn play_with_hidden(case: &Case, initial: &str, hide: &[&str], script: &str) -> (String, String) {
	let overlay = case.scratch().join("overlay");
	std::fs::create_dir(&overlay).unwrap();
	let settings = case.scratch().join("eightyshields.ini");
	std::fs::write(&settings, initial).unwrap();
	let mut command = case.command_hiding(hide);
	command
		.env("CIV3R_OVERLAY", &overlay)
		.env("CIV3R_SETTINGS", &settings)
		.env("CIV3R_SCRIPT", format!("{script};quit"));
	case.run_ok("remaster_settings", command);
	let saved = read(&settings).unwrap_or_else(|| panic!("{} is gone", settings.display()));
	let prefs = read(&overlay.join("Conquests/conquests.ini")).unwrap_or_default();
	(saved, prefs)
}

fn play(case: &Case, initial: &str, script: &str) -> (String, String) {
	play_with_hidden(case, initial, &[], script)
}

/// Every setting changed, then OK: Starting Science 70%, then Starting
/// Luxuries 60%, which lowers science to 40%.
#[test]
fn save() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let script = format!(
		"{OPEN};click 600 243;wait idle;click 580 382;wait idle;click 600 279;wait idle;click 580 401;wait idle;click 360 329;wait idle;click 685 361;wait idle;click 580 433;wait idle;click 360 393;wait idle;click 360 421;wait idle;click 360 449;wait idle;click 360 477;wait idle;click 600 510;wait idle;click 580 554;wait idle;click 600 546;wait idle;click 580 590;wait idle;click 663 600;wait idle"
	);
	let (saved, prefs) = play(&case, "[MCP]\nPort=7304\n", &script);
	expect_in(&prefs, "WindowsFileBox=1");
	for line in [
		"[General]\n",
		"\nSkipIntro=1\n",
		"\nMuteOnFocusLoss=1\n",
		"\nSaveMessages=1\n",
		"\nMenuMusic=ptw\n",
		"\nEdgeScroll=fullscreen\n",
		"\nScience=40\nLuxuries=60\n",
		"\nFullscreen=1\n",
		"\nScale=1.5\n",
		"\nPort=7304\n",
	] {
		expect_in(&saved, line);
	}
}

/// Toggle the setting in both directions and listen to the menu music
/// before, during, and after a loss of focus.
#[test]
fn mute_on_focus_loss() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	for (initial, sounds_on) in [(0, true), (1, true), (0, false)] {
		let sounds = if sounds_on {
			""
		} else {
			// Turn off All Sounds in Preferences before losing focus.
			"click 110 561;wait idle;"
		};
		let settings = case.scratch().join("eightyshields.ini");
		std::fs::write(&settings, format!("[General]\nMuteOnFocusLoss={initial}\n")).unwrap();
		let dump = case.scratch().join("music.wav");
		let mut command = case.command();
		command
			.env("CIV3R_OVERLAY", case.scratch().join(format!("overlay-{initial}-{sounds_on}")))
			.env("CIV3R_AUDIO_DUMP", &dump)
			.env("CIV3R_SCRIPT", format!(
				"{OPEN};click 360 449;wait idle;click 663 600;wait idle;{sounds}wait 1000;focus lost;wait 1000;focus gained;wait 1000;quit"
			));
		case.run_ok("mute_on_focus_loss", command);
		let enabled = initial == 0;
		expect_in(
			&read(&settings).unwrap(),
			&format!("MuteOnFocusLoss={}", u8::from(enabled)),
		);

		// The dump ends with three one-second intervals of stereo 16-bit
		// PCM. Sample their centres to exclude blocks spanning a transition.
		let audio = std::fs::read(dump).unwrap();
		let second = 44_100 * 4;
		let audible = |back: usize| {
			let start = audio.len() - back * second + second / 4;
			audio[start..start + second / 2]
				.iter()
				.any(|&byte| byte != 0)
		};
		assert_eq!(audible(3), sounds_on);
		assert_eq!(audible(2), sounds_on && !enabled);
		assert_eq!(audible(1), sounds_on);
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
		format!("{OPEN};click 600 243;wait idle;click 580 416;wait idle;click 663 600;wait idle");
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
		"{OPEN};click 600 243;wait idle;click 580 382;wait idle;click 360 329;wait idle;click 360 393;wait idle;click 360 421;wait idle;click 360 449;wait idle;click 360 477;wait idle;click 600 510;wait idle;click 580 554;wait idle;click 600 546;wait idle;click 580 590;wait idle;key ESCAPE;wait idle"
	);
	let (saved, prefs) = play(&case, initial, &script);
	assert!(
		!prefs.contains("WindowsFileBox=1"),
		"WindowsFileBox written after cancel:\n{prefs}"
	);
	assert!(
		saved == initial,
		"eightyshields.ini changed after cancel:\n{saved}"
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
		"{OPEN};click 600 352;wait idle;click 580 376;wait idle;click 360 402;wait idle;click 663 609;wait idle"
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
		format!("{OPEN};click 600 510;wait idle;click 580 554;wait idle;click 663 600;wait idle");
	let (saved, _) = play_with_hidden(
		&case,
		"[General]\nSkipIntro=0\nMenuMusic=conquests\n",
		&["civ3PTW/Sounds/Menu"],
		&script,
	);
	expect_in(&saved, "\nMenuMusic=civ3\n");
}

/// When only one menu music track exists, the Menu Music picker is omitted
/// and eightyshields.ini's existing value is left alone.
#[test]
fn menu_music_hidden_when_only_one_track() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let script = format!("{OPEN};click 360 411;wait idle;click 663 582;wait idle");
	let (saved, _) = play_with_hidden(
		&case,
		"[General]\nSkipIntro=0\nMenuMusic=ptw\n",
		&["civ3PTW/Sounds/Menu", "Sounds/Menu"],
		&script,
	);
	expect_in(&saved, "\nSkipIntro=1\n");
	expect_in(&saved, "\nMenuMusic=ptw\n");
}
