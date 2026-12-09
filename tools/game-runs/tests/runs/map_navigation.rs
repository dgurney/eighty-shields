//! Modern map navigation on the main screen: middle-mouse drag panning,
//! two-finger touch panning and pinch zoom, and the [General] EdgeScroll
//! setting in windowed mode.

use std::time::Duration;

use civ3_game_runs::Case;
use regex_lite::Regex;

use crate::expect_in;

const LIMIT: Duration = Duration::from_secs(120);

/// Load the benchmark save from the title screen.
const LOAD: &str = "wait idle;click 287 425;click 287 425;wait idle;click 622 557;wait idle;click 726 232;wait idle";

fn play(case: &Case, name: &str, settings_ini: &str, script: &str) -> (String, String) {
	let overlay = case.bench_overlay(name);
	let settings = case.scratch().join(format!("{name}.ini"));
	std::fs::write(&settings, settings_ini).unwrap();
	let mut command = case.command();
	command
		.env("CIV3R_OVERLAY", &overlay)
		.env("CIV3R_SETTINGS", &settings)
		.env("CIV3R_SCRIPT", format!("{script};quit"));
	let log = case.run_ok(name, command);
	let prefs =
		std::fs::read_to_string(overlay.join("Conquests/conquests.ini")).unwrap_or_default();
	(log, prefs)
}

fn hashes<'a>(log: &'a str, kind: &str) -> Vec<&'a str> {
	Regex::new(&format!("autotest: {kind} hash [0-9a-f]+"))
		.unwrap()
		.find_iter(log)
		.map(|found| found.as_str())
		.collect()
}

/// Middle-mouse drag pans the map on the main screen, while middle-dragging
/// over a modal popup does not pan the map behind it.
#[test]
fn middle_drag_pans_map() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let (base_log, _) = play(
		&case,
		"middle_base",
		"[General]\nEdgeScroll=off\n",
		&format!("{LOAD};move 500 350;move 620 430;wait idle;hash"),
	);
	let (pan_log, _) = play(
		&case,
		"middle_pan",
		"[General]\nEdgeScroll=off\n",
		&format!(
			"{LOAD};mouse down 500 350 middle;move 620 430;mouse up 620 430 middle;wait idle;hash"
		),
	);
	let base_screens = hashes(&base_log, "screen");
	let pan_screens = hashes(&pan_log, "screen");
	assert_eq!(base_screens.len(), 1);
	assert_eq!(pan_screens.len(), 1);
	assert_ne!(
		base_screens[0], pan_screens[0],
		"middle-drag did not pan the map"
	);

	// Middle-dragging while Preferences is open must not pan the map behind it.
	let modal_base = format!(
		"{LOAD};key ctrl+p;wait idle;move 500 350;move 620 430;wait idle;key ESCAPE;wait idle;hash"
	);
	let modal_drag = format!(
		"{LOAD};key ctrl+p;wait idle;\
		 mouse down 500 350 middle;move 620 430;mouse up 620 430 middle;wait idle;\
		 key ESCAPE;wait idle;hash"
	);
	let (m_base_log, _) = play(
		&case,
		"modal_base",
		"[General]\nEdgeScroll=off\n",
		&modal_base,
	);
	let (m_drag_log, _) = play(
		&case,
		"modal_drag",
		"[General]\nEdgeScroll=off\n",
		&modal_drag,
	);
	assert_eq!(
		hashes(&m_base_log, "screen"),
		hashes(&m_drag_log, "screen"),
		"middle-drag panned the map while Preferences was open"
	);
}

/// Two-finger drag pans the map (matching a middle-mouse drag of the same
/// pixel delta), and pinch inward/outward zooms out and back in.
#[test]
fn two_finger_touch_pans_and_pinch_zooms() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let (base_log, _) = play(
		&case,
		"touch_base",
		"[General]\nEdgeScroll=off\n",
		&format!("{LOAD};wait idle;hash"),
	);
	let (pan_log, pan_prefs) = play(
		&case,
		"touch_pan",
		"[General]\nEdgeScroll=off\n",
		&format!(
			"{LOAD};\
			 touch down 1 400 350;touch down 2 600 350;\
			 touch move 1 520 430;touch move 2 720 430;\
			 touch up 1 520 430;touch up 2 720 430;wait idle;hash"
		),
	);
	assert_ne!(
		hashes(&base_log, "screen"),
		hashes(&pan_log, "screen"),
		"two-finger drag did not pan the map"
	);
	assert!(
		!pan_prefs.contains("MapZoom=1"),
		"two-finger pan unexpectedly zoomed out:\n{pan_prefs}"
	);

	// Pinch inward zooms out (MapZoom=1); spreading outward zooms back in (MapZoom=0).
	let (_, zoom_out_prefs) = play(
		&case,
		"touch_zoom_out",
		"[General]\nEdgeScroll=off\n",
		&format!(
			"{LOAD};\
			 touch down 1 350 350;touch down 2 650 350;\
			 touch move 1 460 350;touch move 2 540 350;\
			 touch up 1 460 350;touch up 2 540 350;wait idle"
		),
	);
	expect_in(&zoom_out_prefs, "MapZoom=1");

	let (_, zoom_back_prefs) = play(
		&case,
		"touch_zoom_in",
		"[General]\nEdgeScroll=off\n",
		&format!(
			"{LOAD};\
			 touch down 1 350 350;touch down 2 650 350;\
			 touch move 1 460 350;touch move 2 540 350;\
			 touch up 1 460 350;touch up 2 540 350;wait idle;\
			 touch down 3 460 350;touch down 4 540 350;\
			 touch move 3 350 350;touch move 4 650 350;\
			 touch up 3 350 350;touch up 4 650 350;wait idle"
		),
	);
	expect_in(&zoom_back_prefs, "MapZoom=0");
}

/// In windowed mode, EdgeScroll=always scrolls at the screen edge while
/// EdgeScroll=fullscreen and EdgeScroll=off stay identical to a centered pointer.
#[test]
fn edge_scroll_modes_in_windowed_mode() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let center = format!("{LOAD};move 512 384;wait 400;hash");
	let edge = format!("{LOAD};move 2 384;wait 400;hash");

	let (center_log, _) = play(
		&case,
		"edge_center",
		"[General]\nEdgeScroll=always\n",
		&center,
	);
	let center_screens = hashes(&center_log, "screen");
	assert_eq!(center_screens.len(), 1);

	let (always_log, _) = play(
		&case,
		"edge_always",
		"[General]\nEdgeScroll=always\n",
		&edge,
	);
	assert_ne!(
		center_screens,
		hashes(&always_log, "screen"),
		"EdgeScroll=always should scroll at the edge"
	);

	for (name, mode) in [("edge_fullscreen", "fullscreen"), ("edge_off", "off")] {
		let (log, _) = play(
			&case,
			name,
			&format!("[General]\nEdgeScroll={mode}\n"),
			&edge,
		);
		assert_eq!(
			center_screens,
			hashes(&log, "screen"),
			"EdgeScroll={mode} should not scroll in windowed mode"
		);
	}
}
