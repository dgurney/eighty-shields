use civ3_engine::state::EngineState;

use super::*;
use crate::state::GameState;

#[test]
fn the_generator_is_the_originals_lcg() {
	let mut rng = Civ3Random { state: 0 };
	let mut states = Vec::new();
	for _ in 0..5 {
		let step = rng.step();
		states.push((rng.state, (step * 32768.0) as u32));
	}
	assert_eq!(
		states,
		[
			(12345, 0),
			(3554416254, 21468),
			(2802067423, 9988),
			(3596950572, 22117),
			(229283573, 3498)
		]
	);
	// A draw takes the limit's low word: 0x10006 draws as 6 does, 0 gives 0.
	let mut rng = Civ3Random { state: 0x1234 };
	assert_eq!([rng.draw(6), rng.draw(0x10006), rng.draw(0)], [3, 3, 0]);
	assert_eq!(rng.state, 2547201699);
}

#[test]
fn clamp_takes_low_first() {
	assert_eq!(clamp_int(5, 0, 10), 5);
	assert_eq!(clamp_int(-1, 0, 10), 0);
	assert_eq!(clamp_int(11, 0, 10), 10);
	// high < low: low wins, as the original's branch order has it.
	assert_eq!(clamp_int(5, 10, 0), 10);
}

fn date(unit: i32, year: i32, month: i32) -> GameDate {
	GameDate {
		unit,
		year,
		month,
		..GameDate::default()
	}
}

#[test]
fn founding_dates_compare_by_their_unit() {
	assert_eq!(
		date(GameDate::YEARS, -4000, 0).compare_founding(&date(GameDate::YEARS, -3950, 0)),
		Order::Earlier
	);
	assert_eq!(
		date(GameDate::YEARS, 0, 0).compare_founding(&date(GameDate::YEARS, 1, 0)),
		Order::Same
	);
	assert_eq!(
		date(GameDate::YEARS, 2, 0).compare_founding(&date(GameDate::YEARS, 1, 0)),
		Order::Later
	);
	assert_eq!(
		date(GameDate::MONTHS, 5, 3).compare_founding(&date(GameDate::MONTHS, 5, 4)),
		Order::Earlier
	);
	assert_eq!(
		date(GameDate::MONTHS, 5, 4).compare_founding(&date(GameDate::MONTHS, 5, 4)),
		Order::Same
	);
	assert_eq!(
		date(GameDate::MONTHS, 5, 4).compare_founding(&date(GameDate::MONTHS, 5, 3)),
		Order::Later
	);
	// Weeks: the same year is earlier, as the original tests equality.
	assert_eq!(
		date(GameDate::WEEKS, 5, 0).compare_founding(&date(GameDate::WEEKS, 5, 0)),
		Order::Earlier
	);
	assert_eq!(
		date(GameDate::WEEKS, 4, 0).compare_founding(&date(GameDate::WEEKS, 5, 0)),
		Order::Later
	);
	assert_eq!(
		date(7, 4, 0).compare_founding(&date(GameDate::YEARS, 5, 0)),
		Order::Later
	);
}

#[test]
fn year_to_turn_counts_the_time_scales_parts() {
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	let setup = &mut gs.scenario.game_setup;
	setup.start_year = -4000;
	setup.turns_per_timescale_part = [50, 25, 20, 30, 40, 0, 0];
	setup.time_units_per_turn = [50, 25, 20, 10, 5, 0, 0];
	assert_eq!(year_to_turn(&gs, -4001), -1);
	assert_eq!(year_to_turn(&gs, -4000), 0);
	assert_eq!(year_to_turn(&gs, -3950), 1);
	// Within the second part: its years over its per turn, without the
	// first part's turns, as the original has it.
	assert_eq!(year_to_turn(&gs, -4000 + 2500 + 50), 2);
	gs.scenario.game_setup.base_time_unit = 1;
	assert_eq!(year_to_turn(&gs, 0), -1);
}

#[test]
fn the_games_queries() {
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	gs.game.wonder_cities = Some(vec![-1; 3]);
	gs.game.wonders_built = Some(vec![0; 3]);
	gs.game.set_wonder_location(1, 7);
	gs.game.set_wonder_built(2, 1);
	assert_eq!(gs.game.wonder_location(1), 7);
	assert_eq!(gs.game.has_wonder_been_built(2), 1);
	assert_eq!(gs.game.has_wonder_been_built(0), 0);

	gs.game.preferences = 0xffff_ffff;
	assert_eq!(Game::preferences_for(&gs, 2), 0xffff_ffff);
	gs.multiplayer_state = crate::net::multiplayer::LayerState::LayerHost;
	assert_eq!(Game::preferences_for(&gs, 2), 0xfe7f_f80f);
	assert_eq!(Game::preferences_for(&gs, 1), 0xffff_ffff);

	// A network game clears the cheats' bits before the test.
	gs.game.debug_bits = 0xf;
	assert!(Game::has_debug_bit(&mut gs, 1));
	assert!(!Game::has_debug_bit(&mut gs, 4));
	assert_eq!(gs.game.debug_bits, 0x3);

	gs.scenario.map.civ_count = 9;
	assert!(Game::is_mod(&gs, 1));
	gs.scenario.map.civ_count = 8;
	assert!(!Game::is_mod(&gs, 1));
	gs.scenario.loaded = 1;
	gs.scenario.rules_kind = 1;
	gs.scenario.default_rules_kind = 1;
	assert!(!Game::is_mod(&gs, 2));
	gs.scenario.default_rules_kind = 2;
	assert!(Game::is_mod(&gs, 2));

	let difficulty = |ai_trade_rate| crate::biq::difficulty::DifficultyLevel {
		ai_trade_rate,
		..Default::default()
	};
	gs.scenario.difficulties = Some(vec![difficulty(100), difficulty(70)]);
	gs.game.difficulty = 1;
	assert_eq!(Game::ai_to_ai_trade_rate(&gs), 70);
}

#[test]
fn the_games_date_walks_its_own_block_in_place() {
	let dump = |walk: &dyn Fn(&mut Hasher<'_>)| {
		let mut out = Vec::new();
		let mut h = Hasher::with_dump(&mut out);
		h.set_context(WalkCounts::default());
		walk(&mut h);
		drop(h);
		String::from_utf8(out).unwrap()
	};
	let own_text = BlockBound {
		owner: BlockOwner::Global(civ3_base::symbols::globals::GAME),
		offset: civ3_base::original_offset!(Game, "date.text"),
	};
	let mut game = Game::default();
	game.date.io.block_begin = Some(own_text);
	// Its own block: the declared walk, in order.
	let walked = dump(&|h| game.visit(h));
	let declared = dump(&|h| h.fields(&game));
	assert!(walked.starts_with(&declared), "{walked}");
	assert!(
		walked.contains("date.io.block_begin = Civ3Conquests.exe+"),
		"{walked}"
	);
	// A frame's block copied in: only the bounds' presence.
	game.date.io.block_begin = Some(BlockBound {
		owner: BlockOwner::Frame,
		offset: 0x1c,
	});
	let walked = dump(&|h| game.visit(h));
	assert!(
		!walked.contains("date.io.block_begin = Civ3Conquests.exe+"),
		"{walked}"
	);
	assert_eq!(
		walked.lines().position(|l| l.starts_with("date.io.vtable")),
		declared
			.lines()
			.position(|l| l.starts_with("date.io.vtable"))
	);
}
