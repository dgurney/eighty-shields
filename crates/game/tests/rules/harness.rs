//! The rule tests' front for this crate's groups: the shared harness
//! (`civ3_game::testing::rules`) with the headless interface, the start-up of
//! `testing::load::Session`, and what the harness does with the interface
//! done as the headless interface stands in for it.

use std::path::Path;

use civ3_engine::state::EngineState;
use civ3_game::new_game;
use civ3_game::state::GameState;
use civ3_game::testing::Headless;
use civ3_game::testing::load::Session;
use civ3_game::testing::rules::{self, Front};

pub use civ3_game::testing::rules::{Record, RuleEdits};

/// The headless interface's front.
pub enum HeadlessFront {}

pub type Harness = rules::Harness<HeadlessFront>;
pub type TestEntry = rules::TestEntry<HeadlessFront>;

/// `rule_test!(group, fn_name, orig_addr, func)`: a registry entry, listed
/// in each file's `TESTS` in the order its tests run.
macro_rules! rule_test {
	($group:literal, $fn_name:literal, $addr:literal, $run:path) => {
		$crate::harness::TestEntry {
			group: $group,
			fn_name: $fn_name,
			orig_addr: $addr,
			run: $run,
		}
	};
}
pub(crate) use rule_test;

impl Front for HeadlessFront {
	type Ui = Headless;
	const APP: bool = false;

	fn registry() -> Vec<&'static TestEntry> {
		[
			crate::ai_test::TESTS,
			crate::city_test::TESTS,
			crate::combat_pilot_test::TESTS,
			crate::combat_test::TESTS,
			crate::scenario_test::TESTS,
			crate::trade_test::TESTS,
		]
		.into_iter()
		.flatten()
		.collect()
	}

	fn shards(group: &str) -> usize {
		match group {
			"ai" => 30,
			"ai_players" => 8,
			"ai_units" => 5,
			"city" => 15,
			"combat" => 3,
			"scenario" => 2,
			"trade" => 10,
			_ => 1,
		}
	}

	fn start(_overlay: &Path) -> (Box<EngineState>, Box<GameState>, Box<Headless>) {
		let Session { es, gs, ui } = Session::start();
		(es, gs, Box::new(ui))
	}

	/// The real interface's harness then lays out the map view's tile records
	/// and surfaces as load_game_dialog does after a load, which are the
	/// interface's own.
	fn loaded(_h: &mut Harness) {}

	/// The world's settings from the new game's, clamped, the random world
	/// size drawn on rand, then the setup.
	fn main_menu_new_game(h: &mut Harness) -> bool {
		let gs = &mut *h.gs;
		let settings = gs.new_game.clone();
		let world = &mut gs.scenario.map.world;
		world.aridity = settings.aridity.clamp(0, 3);
		world.chosen_barbarian_activity = settings.barbarian_activity.clamp(-1, 4);
		world.landmass = settings.landmass.clamp(0, 3);
		world.ocean_coverage = settings.ocean_coverage.clamp(0, 4);
		world.temperature = settings.temperature.clamp(0, 3);
		world.age = settings.age.clamp(0, 3);
		world.world_size = if settings.world_size == 5 {
			(h.es.rand.rand() as i32 % 5).clamp(0, 4)
		} else {
			settings.world_size.clamp(0, 4)
		};
		new_game::config_game(&mut h.cx(), 2) != 0
	}

	/// The headless interface answers the steps as the interface's screens
	/// answer them.
	fn queue_input(h: &mut Harness, steps: &str) {
		h.ui.queue_input(steps);
	}

	fn discard_input(h: &mut Harness) -> bool {
		h.ui.discard_input()
	}

	fn load_failure(ui: &Headless) -> String {
		format!(
			", error boxes {:?}",
			ui.errors
				.iter()
				.map(|e| String::from_utf8_lossy(e).into_owned())
				.collect::<Vec<_>>()
		)
	}
}

pub fn run_group(group: &str) {
	rules::run_group::<HeadlessFront>(group);
}

pub fn check_groups(others: &[&str]) {
	rules::check_groups::<HeadlessFront>(others);
}
