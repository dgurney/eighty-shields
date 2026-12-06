//! The rules' tests that run against the headless interface: the rule-test
//! groups ai, ai_players, ai_units, city, combat, combat_pilot,
//! scenario and trade, each case checked against the same committed expected
//! outputs (`expected/<group>.txt` beside this file), with the harness that
//! the application's rule tests share (`civ3_game::testing::rules`, which
//! describes the shards and the variables that select and repeat tests). The
//! cases of a screen the tests drive (the city screen, the main screen's
//! trade routes and targets, the diplomacy screen, the file dialog, the
//! Civilopedia, the scroll bar) are the application's
//! (`testing::rules::app_cases`): a run here that checks one fails.
#![forbid(unsafe_code)]
// Names keep the original binary's symbol spellings.
#![allow(non_camel_case_types, non_upper_case_globals, non_snake_case)]
// Test helpers match the original binary's parameter lists.
#![allow(clippy::too_many_arguments)]

mod harness;

mod ai_test;
mod city_test;
mod combat_pilot_test;
mod combat_test;
mod scenario_test;
mod trade_test;

use harness::{check_groups, run_group};

/// Each registered group has its test here, and each group's shards run
/// each of its tests once.
#[test]
fn groups() {
	check_groups(&["groups"]);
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
fn ai_units() {
	run_group("ai_units");
}

#[test]
fn city() {
	run_group("city");
}

#[test]
fn combat() {
	run_group("combat");
}

#[test]
fn combat_pilot() {
	run_group("combat_pilot");
}

#[test]
fn scenario() {
	run_group("scenario");
}

#[test]
fn trade() {
	run_group("trade");
}
