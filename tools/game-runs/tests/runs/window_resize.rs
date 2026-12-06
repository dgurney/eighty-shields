//! A run whose game resolution changes (the `resize` step, as a window
//! resize does) shows every screen as a run started at that size does: their
//! screen hashes must be equal, and their value hashes where the map has
//! shown the same tiles all along. The run started at the size takes a
//! `resize` to its own size at the same step, which changes nothing but keeps
//! the two runs' steps, and so their times, alike.
//!
//! The map's units and cities animate by what was shown and when, and the
//! resize's own drawing takes game time: after a resize on the map, the
//! screens compared show the sea, or tiles that neither run showed before the
//! resize, and only the screen hashes are compared.

use std::time::Duration;

use civ3_game_runs::Case;
use regex_lite::Regex;

const LIMIT: Duration = Duration::from_secs(120);

/// A game resolution, width by height.
type Size = (i32, i32);

/// Plays `script` from a start at `size` (pinned by GameWidth and
/// GameHeight, as golden's watch mode pins them), the benchmark save ready to
/// load, giving its log.
fn play(case: &Case, name: &str, (width, height): Size, script: &str) -> String {
	let overlay = case.bench_overlay(name);
	let settings = case.scratch().join(format!("{name}.ini"));
	std::fs::write(
		&settings,
		format!("[Display]\nGameWidth={width}\nGameHeight={height}\n"),
	)
	.unwrap();
	let mut command = case.command();
	command
		.env("CIV3R_OVERLAY", &overlay)
		.env("CIV3R_SETTINGS", &settings)
		.env("CIV3R_SCRIPT", format!("{script};quit"));
	case.run_ok(name, command)
}

/// The hashes of `kind` (screen or value) that the log's `hash` steps gave.
fn hashes<'a>(log: &'a str, kind: &str) -> Vec<&'a str> {
	Regex::new(&format!("autotest: {kind} hash [0-9a-f]+"))
		.unwrap()
		.find_iter(log)
		.map(|found| found.as_str())
		.collect()
}

/// Fails unless the runs gave hashes of `kind`, and the same ones.
#[track_caller]
fn expect_same_hashes(name: &str, kind: &str, resized: &str, fresh: &str) {
	let resized_hashes = hashes(resized, kind);
	let fresh_hashes = hashes(fresh, kind);
	assert!(
		!fresh_hashes.is_empty(),
		"{name}: no {kind} hash in the log:\n{fresh}"
	);
	assert!(
		resized_hashes == fresh_hashes,
		"{name}: {kind} hashes differ\n  resized: {resized_hashes:?}\n  fresh:   {fresh_hashes:?}"
	);
}

/// Fails unless `first` comes before `second` in the log.
#[track_caller]
fn expect_order(name: &str, log: &str, first: &str, second: &str) {
	assert!(
		matches!((log.find(first), log.find(second)), (Some(a), Some(b)) if a < b),
		"{name}: expected {first:?} before {second:?} in the log:\n{log}"
	);
}

/// The width the game takes for `width`: rounded down to even.
fn game_width(width: i32) -> i32 {
	width / 2 * 2
}

/// Plays `script` started at `from` and resized to `to`, and started at `to`
/// with a resize to its own size there; their screen hashes (and value hashes
/// with `values`) must be equal. `script` holds @RESIZE@ where the resize is
/// asked for.
fn compare(case: &Case, name: &str, from: Size, to: Size, script: &str, values: bool) {
	let script = script.replace("@RESIZE@", &format!("resize {} {}", to.0, to.1));
	let resized = play(case, &format!("{name}_resized"), from, &script);
	let fresh = play(case, &format!("{name}_fresh"), to, &script);
	expect_same_hashes(name, "screen", &resized, &fresh);
	if values {
		expect_same_hashes(name, "value", &resized, &fresh);
	}
	let resolution = format!("game resolution -> {}x{}", game_width(to.0), to.1);
	assert!(
		resized.contains(&resolution),
		"{name}: the resolution never changed:\n{resized}"
	);
}

/// The benchmark save loaded at a screen of `size`, whose menu and Load
/// dialog sit in its middle and whose summary popup's OK is 232 down;
/// `under_popup` runs while the summary is shown. The mouse rests where the
/// map neither scrolls nor shows a tip.
fn load_steps((width, height): Size, under_popup: &str) -> String {
	let (mx, my) = ((width - 1024) / 2, (height - 768) / 2);
	let (menu_x, menu_y) = (287 + mx, 425 + my);
	let (ok_x, ok_y) = (622 + mx, 557 + my);
	let summary_x = 726 + mx;
	let mut steps = format!(
		"click {menu_x} {menu_y};click {menu_x} {menu_y};wait idle;click {ok_x} {ok_y};wait idle"
	);
	if !under_popup.is_empty() {
		steps += &format!(";{under_popup}");
	}
	steps += &format!(";click {summary_x} 232;move 400 300;wait idle");
	steps
}

/// On the map of a game at `size`: the map centred on open sea through the
/// mini-map, the domestic advisor, a far city's screen from its list, the
/// Civilopedia, the diplomacy screen's choice and the Inca's, and the command
/// buttons' other layout (Backspace), each hashed with the mouse at rest. The
/// city screen's production queue is left out: the city's units keep
/// animating while it is open, and the resize's own drawing takes game time,
/// so the two runs show different frames there.
fn game_steps((width, height): Size) -> String {
	let sea_y = height - 35;
	let (city_x, city_y) = (420 + (width - 1600) / 2, 390 + (height - 900) / 2);
	let (diplomacy_x, diplomacy_y) = (width - 22, height - 100);
	let rest = "move 400 300;wait idle;hash";
	[
		format!("click 130 {sea_y};wait idle;{rest}"),
		format!("key F1;wait idle;{rest}"),
		format!("click {city_x} {city_y};wait idle;{rest}"),
		format!("key ESCAPE;wait idle;key ESCAPE;wait idle;click 130 {sea_y};wait idle"),
		format!("click 75 27;wait idle;{rest};key ESCAPE;wait idle"),
		format!("click {diplomacy_x} {diplomacy_y};wait idle;{rest}"),
		format!("key RETURN;wait idle;{rest};key ESCAPE;wait idle"),
		format!("key BACKSPACE;wait idle;{rest}"),
	]
	.join(";")
}

/// The main menu, growing, shrinking and to an odd width (taken as 1280).
const MENU_SCRIPT: &str = "wait idle;@RESIZE@;wait idle;move 5 5;wait idle;hash";

#[test]
fn menu_grow() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	compare(
		&case,
		"menu_grow",
		(1024, 768),
		(1600, 900),
		MENU_SCRIPT,
		true,
	);
}

#[test]
fn menu_shrink() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	compare(
		&case,
		"menu_shrink",
		(1600, 900),
		(1024, 768),
		MENU_SCRIPT,
		true,
	);
}

#[test]
fn menu_odd() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	compare(
		&case,
		"menu_odd",
		(1024, 768),
		(1281, 801),
		MENU_SCRIPT,
		true,
	);
}

/// A resize at the menu, then the save loaded: the map has shown the same
/// tiles in both runs, so their values are equal too.
#[test]
fn menu_load() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let load = load_steps((1600, 900), "");
	let script = format!("wait idle;@RESIZE@;wait idle;{load};hash");
	compare(&case, "menu_load", (1024, 768), (1600, 900), &script, true);
}

/// A resize asked for while the loaded game's summary popup is shown, taken
/// on the map once it closes: the popup's OK comes before the new resolution.
fn popup(from: Size, to: Size) {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let resize = format!("resize {} {}", to.0, to.1);
	let game = game_steps(to);
	let (name, run) = (
		format!("popup {}x{} to {}x{}", from.0, from.1, to.0, to.1),
		format!("popup_{}x{}", to.0, to.1),
	);
	let resized = play(
		&case,
		&format!("{run}_resized"),
		from,
		&format!("wait idle;{};{game}", load_steps(from, &resize)),
	);
	let fresh = play(
		&case,
		&format!("{run}_fresh"),
		to,
		&format!("wait idle;{};{game}", load_steps(to, &resize)),
	);
	expect_same_hashes(&name, "screen", &resized, &fresh);
	expect_order(
		&name,
		&resized,
		&format!("autotest: click {} 232", 726 + (from.0 - 1024) / 2),
		&format!("game resolution -> {}x{}", game_width(to.0), to.1),
	);
}

#[test]
fn popup_1600x900() {
	popup((1024, 768), (1600, 900));
}

#[test]
fn popup_1024x768() {
	popup((1600, 900), (1024, 768));
}

#[test]
fn popup_1281x801() {
	popup((1024, 768), (1281, 801));
}

/// The save loaded, the map centred on the sea at the old size, then a resize
/// on the map.
fn map(from: Size, to: Size) {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let game = game_steps(to);
	let after = |sea_y: i32| {
		format!(
			"click 130 {sea_y};wait idle;move 400 300;wait idle;resize {} {};wait idle;{game}",
			to.0, to.1
		)
	};
	let (name, run) = (
		format!("map {}x{} to {}x{}", from.0, from.1, to.0, to.1),
		format!("map_{}x{}", to.0, to.1),
	);
	let resized = play(
		&case,
		&format!("{run}_resized"),
		from,
		&format!("wait idle;{};{}", load_steps(from, ""), after(from.1 - 35)),
	);
	let fresh = play(
		&case,
		&format!("{run}_fresh"),
		to,
		&format!("wait idle;{};{}", load_steps(to, ""), after(to.1 - 35)),
	);
	expect_same_hashes(&name, "screen", &resized, &fresh);
}

#[test]
fn map_1600x900() {
	map((1024, 768), (1600, 900));
}

#[test]
fn map_1024x768() {
	map((1600, 900), (1024, 768));
}

/// Resizes away and back leave the map where it was: the picture over the
/// sea is the same after them.
#[test]
fn map_stays() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let load = load_steps((1024, 768), "");
	let there_and_back =
		"resize 1600 900;wait idle;resize 1281 801;wait idle;resize 1024 768;wait idle";
	let log = play(
		&case,
		"map_stays",
		(1024, 768),
		&format!(
			"wait idle;{load};click 130 733;wait idle;move 400 300;wait idle;hash;{there_and_back};{there_and_back};move 400 300;wait idle;hash"
		),
	);
	let screens = hashes(&log, "screen");
	assert!(
		screens.len() >= 2,
		"map_stays: fewer than two screen hashes in the log:\n{log}"
	);
	assert!(
		screens[0] == screens[1],
		"map_stays: the map moved over resizes away and back\n  before: {}\n  after:  {}",
		screens[0],
		screens[1]
	);
}

/// A resize asked for while the city screen is open is taken once it closes.
#[test]
fn city_open() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let load = load_steps((1024, 768), "");
	let log = play(
		&case,
		"city_open",
		(1024, 768),
		&format!(
			"wait idle;{load};key F1;wait idle;click 132 324;wait idle;resize 1600 900;wait idle;key ESCAPE;wait idle"
		),
	);
	expect_order(
		"city_open",
		&log,
		"autotest: resize 1600 900",
		"autotest: key ESCAPE",
	);
	expect_order(
		"city_open",
		&log,
		"autotest: key ESCAPE",
		"game resolution -> 1600x900",
	);
}
