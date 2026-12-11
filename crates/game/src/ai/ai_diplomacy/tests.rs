//! Expected-output tests for AI gold makeweights and markup over a grid of
//! treasuries, values, difficulties, and flags. Markup output includes the game
//! RNG state after each call.

use civ3_engine::state::EngineState;

use crate::player::Player;
use crate::state::{GameState, player_mut};

const EXPECTED_GOLD: &str = include_str!("expected_gold.txt");
const EXPECTED_MARKUP: &str = include_str!("expected_markup.txt");

fn put(s: &mut String, text: std::fmt::Arguments<'_>) {
	use std::fmt::Write;
	s.write_fmt(text).unwrap();
}

/// Player 1's makeweight of gold from player 2's treasury, toward `need`
/// from `have`, rounded or not.
#[test]
fn gold_makeweights_match_expected() {
	let mut es = EngineState::new();
	let mut gs = GameState::new(&mut es);
	let mut s = String::new();
	let treasuries = [-5, 0, 7, 19, 26, 33, 99, 250, 1234, 0x7fff_ffff];
	let haves = [0, 13, 90, -40];
	let needs = [0, 5, 21, 30, 57, 150, 1000];
	for treasury in treasuries {
		for have in haves {
			for need in needs {
				for round in 0..2 {
					let q = player_mut(&mut gs, 2);
					q.gold_key = treasury / 3;
					q.gold_rest = treasury - treasury / 3;
					let (mut g, mut h, mut n) = (-1, have, need);
					Player::ai_add_gold(&mut gs, 2, &mut g, &mut h, &mut n, round != 0, false);
					put(
						&mut s,
						format_args!(
							"treasury={treasury} have={have} need={need} round={round} gold={g} have_after={h} need_after={n}\n"
						),
					);
				}
			}
		}
	}
	for (line, (got, want)) in s.lines().zip(EXPECTED_GOLD.lines()).enumerate() {
		assert_eq!(got, want, "line {}", line + 1);
	}
	assert_eq!(s.lines().count(), EXPECTED_GOLD.lines().count());
}

/// Player 1's markup of values to player 2 without its attitude, haggling
/// or not, over the difficulties, and the game's random state after each.
#[test]
fn markups_match_expected() {
	let mut es = EngineState::new();
	let mut gs = GameState::new(&mut es);
	let mut s = String::new();
	gs.game.random.state = 0x2545_f491;
	let values = [0, 1, 7, 50, 137, 999, -20, 0x100_0000];
	for difficulty in 0..8 {
		for value in values {
			for haggle in 0..2 {
				gs.game.difficulty = difficulty;
				let v = Player::ai_adjust_value(&mut gs, 1, 2, value, haggle != 0, false);
				put(
					&mut s,
					format_args!(
						"difficulty={difficulty} value={value} haggle={haggle} adjusted={v} rng={}\n",
						gs.game.random.state
					),
				);
			}
		}
	}
	for (line, (got, want)) in s.lines().zip(EXPECTED_MARKUP.lines()).enumerate() {
		assert_eq!(got, want, "line {}", line + 1);
	}
	assert_eq!(s.lines().count(), EXPECTED_MARKUP.lines().count());
}
