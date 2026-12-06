//! The rules' tests that run against the real interface: the rule-test
//! groups engine, files, jgl, network, remaining, ui_lists,
//! ui_misc and ui_screens, and the cases of the game's groups that drive a
//! screen (`civ3_game::testing::rules::app_cases`), each checked against
//! the committed expected outputs
//! (`crates/game/tests/rules/expected/<group>.txt`), with the harness that
//! the game's rule tests share (`civ3_game::testing::rules`, which
//! describes the shards and the variables that select and repeat tests).
//! Each shard starts the game with the interface installed (`harness`).
#![forbid(unsafe_code)]
// Names keep the original symbols' spelling.
#![allow(non_camel_case_types, non_upper_case_globals, non_snake_case)]
// Functions keep the original parameters.
#![allow(clippy::too_many_arguments)]

mod harness;

mod ai_test;
mod city_test;
mod engine_test;
mod files_test;
mod jgl_test;
mod network_test;
mod remaining_test;
mod scenario_test;
mod ui_lists_test;
mod ui_misc_test;
mod ui_screens_test;

use harness::{check_groups, check_jgl_exit, run_group};

/// Each registered group has its test here, and each group's shards run
/// each of its tests once.
#[test]
fn groups() {
	check_groups(&["groups", "jgl_exit_status"]);
}

#[test]
fn ai() {
	run_group("ai");
}

#[test]
fn ai_players() {
	run_group("ai_players");
}

#[test]
fn city() {
	run_group("city");
}

#[test]
fn engine() {
	run_group("engine");
}

#[test]
fn files() {
	run_group("files");
}

#[test]
fn jgl() {
	run_group("jgl");
}

#[test]
fn network() {
	run_group("network");
}

#[test]
fn remaining() {
	run_group("remaining");
}

#[test]
fn scenario() {
	run_group("scenario");
}

#[test]
fn ui_lists() {
	run_group("ui_lists");
}

#[test]
fn ui_misc() {
	run_group("ui_misc");
}

#[test]
fn ui_screens() {
	run_group("ui_screens");
}

#[test]
fn jgl_exit_status() {
	check_jgl_exit();
}
