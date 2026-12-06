//! Closing the window (Alt+F4 or the window's close button): on the main
//! menu, on the main map's confirmation (cancelled and confirmed), with modal
//! screens open, and during the AI's turn.

use std::path::Path;
use std::time::Duration;

use civ3_game_runs::Case;
use regex_lite::Regex;

use crate::{expect_in, expect_not_in};

const LIMIT: Duration = Duration::from_secs(120);

const LOAD_BENCH: &str = "wait idle; click 287 425; click 287 425; wait idle; click 622 557; wait idle; click 726 232; wait idle";

fn play(case: &Case, name: &str, overlay: &Path, script: &str) -> String {
	let mut command = case.command();
	command
		.env("CIV3R_OVERLAY", overlay)
		.env("CIV3R_SCRIPT", script);
	case.run_ok(name, command)
}

#[track_caller]
fn expect_match(log: &str, pattern: &str, failure: &str) {
	assert!(
		Regex::new(pattern).unwrap().is_match(log),
		"{failure}:\n{log}"
	);
}

/// The main menu closes at once, without asking.
#[test]
fn main_menu() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.scratch().join("ov_menu");
	std::fs::create_dir(&overlay).unwrap();
	let log = play(
		&case,
		"main_menu",
		&overlay,
		"wait idle; close; wait 1000; hash; quit",
	);
	expect_in(&log, "window closed; exiting");
	expect_not_in(&log, "autotest: value hash");
}

/// The main map asks REALLYQUIT and goes on at No; a close is ignored while
/// a popup, an advisor, the Civilopedia or a city screen is open; and Yes
/// exits cleanly.
#[test]
fn in_game() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("ov_game");
	let script = format!(
		"{LOAD_BENCH}; close; wait idle; close; wait 500; key RETURN; wait idle; key F1; wait idle; close; wait 500; key ESCAPE; wait idle; key ctrl+c; wait idle; close; wait 500; key ESCAPE; wait idle; click 612 330; click 612 330; wait idle; close; wait 500; key ESCAPE; wait idle; close; wait idle; key DOWN; key RETURN; wait 5000; hash"
	);
	let log = play(&case, "in_game", &overlay, &script);
	expect_not_in(&log, "window closed; exiting");
	expect_not_in(&log, "autotest: value hash");
	expect_match(
		&log,
		r"autotest: key RETURN \([^\n]*00605400 < 00611530",
		"REALLYQUIT popup was not open before key RETURN",
	);
	expect_match(
		&log,
		r"autotest: key F1 \([^\n]*in 1003d430,",
		"cancelling REALLYQUIT did not return to main screen",
	);
	expect_match(
		&log,
		r"autotest: key DOWN \([^\n]*00605400 < 00611530",
		"second close on main map did not open REALLYQUIT",
	);
}

/// A close is ignored while the AI plays its turn.
#[test]
fn ai_turn() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let overlay = case.bench_overlay("ov_ai");
	let script = format!("{LOAD_BENCH}; key shift+RETURN; wait 200; close; wait idle; quit");
	let log = play(&case, "ai_turn", &overlay, &script);
	expect_not_in(&log, "window closed; exiting");
	expect_in(&log, "autotest: quit");
}
