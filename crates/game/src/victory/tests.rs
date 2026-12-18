//! Generated victory checks cover both winners and games that continue,
//! including the separate return value of the turn-limit check.

use std::fmt::Write as _;

use civ3_engine::state::EngineState;

use super::{Check, Counts};
use crate::state::{Cx, GameState};
use crate::testing::{Headless, Lcg};

#[test]
fn generated_victory_outcomes() {
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	let mut ui = Headless::default();
	let cx = &mut Cx {
		gs: &mut gs,
		es: &mut es,
		ui: &mut ui,
	};
	let mut rng = Lcg::new(0x0b1d_b133);
	let mut actual = String::new();
	let gs = &mut *cx.gs;
	gs.scenario.resize_buildings(12);
	for b in gs.scenario.buildings.as_mut().unwrap() {
		b.characteristics = rng.next() & 4;
	}
	gs.game.wonders_built = Some(vec![0; 12]);
	gs.scenario.rules.spaceship_part_count = 3;
	gs.scenario.rules.spaceship_parts = Some(vec![0; 3]);
	for p in gs.players.iter_mut() {
		p.spaceship_parts = Some(vec![0; 3]);
	}
	for case in 0..600 {
		let gs = &mut *cx.gs;
		let game = &mut gs.game;
		game.active_players = (rng.next() << 8 ^ rng.next()) | 1;
		if rng.next().is_multiple_of(3) {
			game.active_players &= 0x0000_0105;
		}
		game.flags = if !rng.next().is_multiple_of(2) {
			0x26000
		} else {
			0
		};
		game.victory_point_limit = (rng.next() % 500) as i32;
		game.victory_conditions[3] = (rng.next() % 100) as i32;
		game.victory_conditions[4] = (rng.next() % 100) as i32;
		game.turn = (rng.next() % 3) as i32;
		game.turn_limit = (rng.next() % 3) as i32;
		game.end_kind = -1;
		game.winner = -1;
		for (p, pl) in gs.players.iter_mut().enumerate() {
			pl.id = p as i32;
			pl.victory_points[0] = (rng.next() % 600) as i32 - 50;
			pl.score
				.set(((rng.next() % 2000) as i32 - 100) as f32 * 0.25);
			for part in pl.spaceship_parts.as_mut().unwrap() {
				*part = (rng.next() % 4) as i16;
			}
		}
		for part in gs.scenario.rules.spaceship_parts.as_mut().unwrap() {
			*part = (rng.next() % 4) as i32;
		}
		for built in gs.game.wonders_built.as_mut().unwrap() {
			*built = u8::from(!rng.next().is_multiple_of(4));
		}
		let mut counts = Counts {
			counts: [0; 0x40 + 0x100],
		};
		let (mut total_land, mut total_people) = (0, 0);
		for player in 0..32 {
			counts.counts[player] = (rng.next() % 40) as i32;
			counts.counts[0x40 + player] = (rng.next() % 300) as i32;
			total_people += counts.counts[player];
			total_land += counts.counts[0x40 + player];
		}
		total_land += (rng.next() % 500) as i32;
		let k = Check {
			alliances: false,
			counts,
			total_land,
			total_people,
		};
		let kind = rng.next() % 6;
		let mut result = 0;
		match kind {
			0 => k.victory_points(cx),
			1 => k.conquest(cx),
			2 => k.space_race(cx.gs),
			3 => k.wonders(cx),
			4 => k.domination(cx),
			_ => result = i32::from(k.score(cx)),
		}
		let condition = [
			"points",
			"conquest",
			"space",
			"wonders",
			"domination",
			"score",
		][kind as usize];
		writeln!(
			actual,
			"case={case} check={condition} end_kind={} winner={} score_return={result}",
			cx.gs.game.end_kind, cx.gs.game.winner
		)
		.unwrap();
	}
	crate::testing::assert_expected(
		"expected_victories.txt",
		&actual,
		include_str!("expected_victories.txt"),
	);
}
