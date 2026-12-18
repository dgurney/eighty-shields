//! Behavior tests for turn dates, tutorial lessons, culture leaders, power
//! rankings, victory conditions, and `conquests.ini` preferences.

use std::fmt::Write as _;
use std::panic::{AssertUnwindSafe, catch_unwind};

use civ3_base::text::cstr;
use civ3_engine::state::EngineState;
use civ3_engine::text::text_fields::{prefs_line_cursor_init, text_reader_global_construct};

use crate::biq::building::Building;
use crate::biq::unit_type::UnitPrototype;
use crate::city::{City, CityRef};
use crate::engine::dataio::BlockOwner;
use crate::game::{Game, GameDate};
use crate::map::Tile;
use crate::player::Leader;
use crate::prefs;
use crate::state::{Cx, GameState, find_city};
use crate::testing::{Headless, Lcg, files};
use crate::trash_array::{ListItem, TrashArray};
use crate::turn_loop::{CULTURAL_CENTER, cultural_center_upkeep};
use crate::tutorial::Civ3Tutorial;
use crate::unit::Unit;

const EXPECTED_PREFERENCE_READS: &str = include_str!("expected_preferences.txt");
const EXPECTED_WRITTEN_SETUP: &str = include_str!("expected_conquests.ini");
const EXPECTED_WRITTEN_HELPERS: &str = include_str!("expected_conquests_helpers.ini");

fn add_city(gs: &mut GameState, id: i32, owner: u8) -> CityRef {
	let city = gs.cities.insert(City::default());
	gs.cities[city].owner = owner;
	gs.city_list.put(&mut gs.deferred_deletions, id, city);
	city
}

fn quoted(bytes: &[u8]) -> String {
	format!("{:?}", std::str::from_utf8(bytes).unwrap())
}

fn append_setup_snapshot(out: &mut String, label: &str, gs: &GameState) {
	let n = &gs.new_game;
	writeln!(out, "\n== {label} ==").unwrap();
	macro_rules! field {
		($name:literal, $value:expr) => {
			writeln!(out, concat!($name, " = {:?}"), $value).unwrap();
		};
	}
	macro_rules! text_field {
		($name:literal, $value:expr) => {
			writeln!(out, concat!($name, " = {}"), $value).unwrap();
		};
	}
	field!("top_menu", n.top_menu);
	writeln!(out, "preferences = {:#010x}", n.preferences).unwrap();
	field!("difficulty", n.difficulty);
	writeln!(out, "rules = {:#010x}", n.rules).unwrap();
	field!("factions", n.factions);
	field!("turn_limit", n.turn_limit);
	field!("victory_point_limit", n.victory_point_limit);
	field!("cities_to_eliminate", n.cities_to_eliminate);
	field!("one_city_culture", n.one_city_culture);
	field!("all_cities_culture", n.all_cities_culture);
	field!("domination_terrain", n.domination_terrain);
	field!("domination_population", n.domination_population);
	field!("points_wonders", n.points_wonders);
	field!("points_kills", n.points_kills);
	field!("points_advances", n.points_advances);
	field!("points_cities", n.points_cities);
	field!("points_locations", n.points_locations);
	field!("points_princess", n.points_princess);
	field!("gold_for_capture", n.gold_for_capture);
	field!("aggression", n.aggression);
	field!("main_volume", n.main_volume);
	field!("sound_volume", n.sound_volume);
	field!("music_volume", n.music_volume);
	writeln!(out, "clean_map = {:#010x}", n.clean_map).unwrap();
	writeln!(out, "governor = {:#010x}", n.governor).unwrap();
	writeln!(out, "governor_never = {:#010x}", n.governor_never).unwrap();
	writeln!(out, "governor_often = {:#010x}", n.governor_often).unwrap();
	text_field!("leader_name", quoted(n.leader_name.view()));
	text_field!("leader_title", quoted(n.leader_title.view()));
	text_field!("formal_name", quoted(n.formal_name.view()));
	text_field!("noun", quoted(n.noun.view()));
	text_field!("adjective", quoted(n.adjective.view()));
	field!("gender", n.gender);
	field!("custom_leader_marker", n.custom_leader_marker);
	field!("aridity", n.aridity);
	field!("barbarian_activity", n.barbarian_activity);
	field!("landmass", n.landmass);
	field!("ocean_coverage", n.ocean_coverage);
	field!("temperature", n.temperature);
	field!("age", n.age);
	field!("world_size", n.world_size);
	field!("seed", n.seed);
	text_field!("seed_name_bytes", quoted(n.seed_name.data()));
	field!("final_aridity", n.final_aridity);
	field!("final_barbarian_activity", n.final_barbarian_activity);
	field!("final_landmass", n.final_landmass);
	field!("final_ocean_coverage", n.final_ocean_coverage);
	field!("final_temperature", n.final_temperature);
	field!("final_age", n.final_age);
	field!("final_world_size", n.final_world_size);
	field!("final_civs", n.final_civs);
	field!("seafaring", n.seafaring);
	writeln!(out, "game_preferences = {:#010x}", gs.game.preferences).unwrap();
}

#[test]
fn upkeep_finds_new_camps_and_skips_captured_ones() {
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	let tiles: Vec<_> = (0..128).map(|_| gs.tiles.insert(Tile::default())).collect();
	let (first, last) = (tiles[1], tiles[127]);
	let map = &mut gs.scenario.map;
	map.width = 16;
	map.height = 16;
	map.tile_count = 128;
	map.tiles = Some(tiles);
	gs.upkeep_camps = Some(Default::default());
	let overlays = Tile::OVERLAYS as i32;
	assert!(Leader::camp_tiles(&gs).is_empty());
	Tile::base_set_flags(&mut gs, last, overlays, Tile::CAMP);
	assert_eq!(Leader::camp_tiles(&gs), [127]);
	Tile::base_set_flags(&mut gs, first, overlays, Tile::CAMP);
	assert_eq!(Leader::camp_tiles(&gs), [1, 127]);
	Tile::base_clear_flags(&mut gs, first, overlays, Tile::CAMP);
	Tile::base_clear_flags(&mut gs, last, overlays, Tile::CAMP);
	// Searching even one stale location would replace these distances.
	gs.nearest_city_distance = 5;
	gs.nearest_city_steps = 3;
	assert_eq!(Leader::city_for_message(&mut gs, 1, -1), None);
	assert_eq!((gs.nearest_city_distance, gs.nearest_city_steps), (5, 3));
}

#[test]
fn turn_dates_follow_each_timescale_part() {
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	let setup = &mut gs.scenario.game_setup;
	setup.start_year = -4000;
	setup.start_month = 1;
	setup.start_week = 1;
	setup.turns_per_timescale_part = [2, 3, 1, 0, 0, 0, 0];
	setup.time_units_per_turn = [50, 20, 5, 0, 0, 0, 0];

	let cases = [
		("years at the start", GameDate::YEARS, 0, (-4000, 0, 0)),
		(
			"years within the first part",
			GameDate::YEARS,
			1,
			(-3950, 0, 0),
		),
		(
			"years within the second part",
			GameDate::YEARS,
			4,
			(-3860, 0, 0),
		),
		(
			"years within the last part",
			GameDate::YEARS,
			5,
			(-3840, 0, 0),
		),
		("years after all parts", GameDate::YEARS, 7, (-3834, 0, 0)),
		("months at the start", GameDate::MONTHS, 0, (-4000, 0, 0)),
		("months cross a year", GameDate::MONTHS, 1, (-3996, 2, 0)),
		("weeks cross a year", GameDate::WEEKS, 2, (-3999, 0, 48)),
		("an unknown unit leaves the date", 3, 7, (-4000, 0, 0)),
	];
	for (name, unit, turn, expected) in cases {
		let mut date = GameDate::new(&gs, BlockOwner::Frame, 0);
		date.unit = unit;
		date.set_turn(&gs, turn);
		assert_eq!((date.year, date.month, date.week), expected, "{name}");
	}
}

#[test]
fn city_site_lessons_cover_each_choice() {
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	let cases = [
		(
			"too little value",
			0,
			[0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0],
			(22, None),
		),
		(
			"resources lead",
			0,
			[4, 0, 0, 0, 0, 1, 3, 2, 0, 0, 0],
			(2, Some(1)),
		),
		(
			"food needs fresh water",
			0,
			[0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0],
			(22, Some(0)),
		),
		(
			"food has fresh water",
			0,
			[0, 4, 0, 0, 0, 1, 0, 0, 0, 0, 0],
			(1, Some(0)),
		),
		(
			"commerce leads",
			0,
			[0, 0, 4, 0, 0, 0, 2, 1, 0, 0, 0],
			(3, Some(1)),
		),
		(
			"fresh water leads",
			0,
			[0, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0],
			(4, Some(0)),
		),
		(
			"coast leads",
			0,
			[0, 0, 0, 0, 4, 0, 0, 0, 0, 0, 0],
			(5, Some(0)),
		),
		(
			"strong fresh water overrides resources",
			0,
			[4, 0, 0, 0, 0, 4, 0, 0, 0, 0, 0],
			(1, Some(0)),
		),
		(
			"one prior lesson does not suppress a resource lesson",
			1,
			[4, 0, 0, 0, 0, 0, 1, 0, 0, 1, 1],
			(2, Some(1)),
		),
		(
			"multiple prior lessons recommend fresh water instead",
			2,
			[4, 0, 0, 0, 0, 0, 1, 0, 0, 1, 1],
			(22, Some(4)),
		),
	];
	for (name, given_count, site, expected) in cases {
		gs.tutorial.given.fill(0);
		gs.tutorial
			.given
			.iter_mut()
			.take(given_count)
			.for_each(|given| *given = 1);
		assert_eq!(gs.tutorial.best_build_conditions(&site), expected, "{name}");
	}
}

#[test]
fn resource_lessons_choose_the_first_matching_unit_type() {
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	gs.scenario.unit_types_resize(3);
	let types = gs.scenario.unit_types.as_mut().unwrap();
	types[0].required_resources = [-1, -1, -1];
	types[1].required_resources = [2, -1, 5];
	types[2].required_resources = [2, 7, -1];

	let cases = [
		(
			"no resource matches the first type's empty slots",
			-1,
			Some(0),
		),
		("first of two types needing a resource", 2, Some(1)),
		("third required-resource slot", 5, Some(1)),
		("resource unique to the last type", 7, Some(2)),
		("resource no type needs", 8, None),
		("invalid resource has no match", -2, None),
	];
	for (name, resource, expected) in cases {
		assert_eq!(
			Civ3Tutorial::first_proto_needing_resource(&gs, resource),
			expected,
			"{name}"
		);
	}
}

#[test]
fn culture_leaders_are_the_best_two_cities_of_different_owners() {
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	let cities = [
		(1, 3, 50, 0x104),
		(1, 4, 100, 0x108),
		(2, 3, 75, 0x204),
		(3, 2, 1000, 0x308),
		(2, 5, 25, 0x400),
	];
	for (id, (owner, income, culture, status)) in cities.into_iter().enumerate() {
		let city = add_city(&mut gs, id as i32, owner);
		let city = &mut gs.cities[city];
		city.culture_income = income;
		city.culture[usize::from(owner)] = culture;
		city.status = status;
	}

	cultural_center_upkeep(&mut gs);
	let statuses: Vec<u32> = (0..5)
		.map(|id| {
			let city = gs.city_list.object(id).unwrap();
			gs.cities[city].status
		})
		.collect();
	assert_eq!(
		statuses,
		[0x104, 0x108, 0x20c, 0x300, 0x400],
		"only the highest city and the highest of another owner keep bit 8"
	);
}

#[test]
fn a_new_culture_leader_promotes_the_previous_leader() {
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	for (id, (owner, culture)) in [(1, 100), (2, 90), (3, 110)].into_iter().enumerate() {
		let city = add_city(&mut gs, id as i32, owner);
		let city = &mut gs.cities[city];
		city.culture_income = 3;
		city.culture[usize::from(owner)] = culture;
		city.status = CULTURAL_CENTER;
	}

	cultural_center_upkeep(&mut gs);
	let leaders: Vec<bool> = (0..3)
		.map(|id| {
			let city = gs.city_list.object(id).unwrap();
			gs.cities[city].status & CULTURAL_CENTER != 0
		})
		.collect();
	assert_eq!(
		leaders,
		[true, false, true],
		"the former first city displaces the former second"
	);
}

#[test]
fn power_ranking_scores_units_culture_and_treasury() {
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	gs.scenario.unit_types_resize(3);
	let types = gs.scenario.unit_types.as_mut().unwrap();
	types[0].unit_class = 0;
	types[0].attack = 10;
	types[0].defence = 20;
	types[1].unit_class = 0;
	types[1].attack = 20;
	types[1].defence = 10;
	types[1].bombard_strength = 10;
	types[1].abilities = 1u32 << UnitPrototype::NUCLEAR;
	types[2].unit_class = 1;
	types[2].attack = 8;
	types[2].defence = 8;
	types[2].bombard_strength = 4;

	gs.game.active_players = 0b1110;
	for (p, player) in gs.players.iter_mut().enumerate() {
		player.id = p as i32;
	}
	gs.players[1].unit_type_counts = Some(vec![1, 0, 0]);
	gs.players[2].unit_type_counts = Some(vec![0, 2, 1]);
	gs.players[3].unit_type_counts = Some(vec![0, 0, 0]);

	let leader = &mut gs.players[1];
	leader.city_count = 1;
	leader.gold_key = 99;
	leader.gold_rest = 1;
	leader.culture.per_turn = -5;
	leader.tech_count = 2;
	let leader = &mut gs.players[2];
	leader.city_count = 2;
	leader.gold_key = -100;
	leader.gold_rest = 50;
	leader.culture.per_turn = 10;
	leader.tech_count = 1;
	gs.players[3].gold_key = 7;

	let nuclear = gs.units.insert(Unit::default());
	gs.units[nuclear].owner = 1;
	gs.units[nuclear].r#type = 1;
	gs.unit_list.put(&mut gs.deferred_deletions, 0, nuclear);

	Game::ai_power_rankings(&mut gs);
	let actual: Vec<(i32, i32, i32)> = (1..=3)
		.map(|p| {
			(
				gs.players[p].power_rank,
				gs.players[p].power,
				gs.game.players_by_rank[gs.players[p].power_rank as usize],
			)
		})
		.collect();
	assert_eq!(
		actual,
		[(30, 431, 1), (31, 675, 2), (29, 8, 3)],
		"(rank, points, player at that rank) for players 1, 2, and 3"
	);
	assert_eq!(
		(gs.players[4].power_rank, gs.players[4].power),
		(0, 0),
		"inactive player"
	);
}

#[test]
fn power_ranking_breaks_point_ties_by_player_order() {
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	gs.game.active_players = 0b110;
	for (p, player) in gs.players.iter_mut().enumerate() {
		player.id = p as i32;
	}

	Game::ai_power_rankings(&mut gs);
	assert_eq!(
		(gs.players[1].power_rank, gs.players[1].power),
		(31, 1),
		"first tied player"
	);
	assert_eq!(
		(gs.players[2].power_rank, gs.players[2].power),
		(30, 1),
		"second tied player"
	);
	assert_eq!(
		(gs.game.players_by_rank[31], gs.game.players_by_rank[30]),
		(1, 2)
	);
}

/// The list's objects left out of it, as though it never held them.
fn forget<H: ListItem>(list: &mut TrashArray<H>) {
	let capacity = list.capacity as usize;
	if let Some(slots) = list.slots.as_mut() {
		for slot in slots.iter_mut().take(capacity) {
			slot.item = None;
			slot.next_free = -1;
		}
	}
	list.last = -1;
	list.free_head = -1;
	list.free_count = 0;
}

#[test]
fn generated_dates() {
	let mut es = Box::new(EngineState::new());
	let gs = &mut GameState::new(&mut es);
	let mut rng = Lcg::new(0x1357_9bdf);
	let mut actual = String::new();
	for case in 0..300 {
		let setup = &mut gs.scenario.game_setup;
		setup.start_year = (rng.next() % 8000) as i32 - 4000;
		setup.start_month = (rng.next() % 14) as i32;
		setup.start_week = (rng.next() % 54) as i32;
		setup.base_time_unit = (rng.next() % 4) as i32;
		for (turns, units) in setup
			.turns_per_timescale_part
			.iter_mut()
			.zip(&mut setup.time_units_per_turn)
		{
			*turns = (rng.next() % 120) as i32;
			*units = (rng.next() % 60) as i32;
		}
		let mut date = GameDate::new(gs, BlockOwner::Frame, 0);
		date.unit = (rng.next() % 4) as i32;
		let turn = (rng.next() % 1200) as i32 - 100;
		date.set_turn(gs, turn);
		writeln!(
			actual,
			"case={case} unit={} turn={turn} year={} month={} week={}",
			date.unit, date.year, date.month, date.week
		)
		.unwrap();
	}
	crate::testing::assert_expected(
		"expected_dates.txt",
		&actual,
		include_str!("expected_dates.txt"),
	);
}

#[test]
fn generated_lessons() {
	let mut es = Box::new(EngineState::new());
	let gs = &mut GameState::new(&mut es);
	let mut rng = Lcg::new(0x9bb5_d96f);
	let mut actual = String::new();
	for case in 0..400 {
		for given in &mut gs.tutorial.given {
			*given = i32::from(rng.next().is_multiple_of(5));
		}
		let mut site = [0i32; 11];
		for v in &mut site {
			*v = (rng.next() % 7) as i32;
		}
		let (lesson, other) = gs.tutorial.best_build_conditions(&site);
		writeln!(
			actual,
			"case={case} site={site:?} lesson={lesson} other={other:?}"
		)
		.unwrap();
	}
	gs.scenario.unit_types_resize(25);
	for t in gs.scenario.unit_types.as_mut().unwrap() {
		for required in &mut t.required_resources {
			*required = (rng.next() % 12) as i32 - 1;
		}
	}
	for g in -2..13 {
		writeln!(
			actual,
			"resource={g} first_unit={:?}",
			Civ3Tutorial::first_proto_needing_resource(gs, g)
		)
		.unwrap();
	}
	crate::testing::assert_expected(
		"expected_lessons.txt",
		&actual,
		include_str!("expected_lessons.txt"),
	);
}

#[test]
fn generated_rankings() {
	let mut es = Box::new(EngineState::new());
	let gs = &mut GameState::new(&mut es);
	let mut rng = Lcg::new(0x2242_1ea2);
	let mut actual = String::new();
	gs.scenario.resource_count = 0;
	gs.scenario.building_count = 0;
	let types = 18;
	gs.scenario.unit_types_resize(types);
	for u in gs.scenario.unit_types.as_mut().unwrap() {
		u.unit_class = (rng.next() % 5) as i32 - 1;
		u.attack = (rng.next() % 30) as i32;
		u.defence = (rng.next() % 30) as i32;
		u.bombard_strength = (rng.next() % 20) as i32;
		u.abilities = rng.next() & 0x10;
	}
	for case in 0..6 {
		gs.game.active_players = (rng.next() << 8 ^ rng.next()) | 1;
		for (p, pl) in gs.players.iter_mut().enumerate() {
			pl.id = p as i32;
			pl.city_count = (rng.next() % 12) as i32;
			pl.gold_key = (rng.next() % 2000) as i32 - 100;
			pl.gold_rest = (rng.next() % 50) as i32;
			pl.culture.per_turn = (rng.next() % 200) as i32 - 20;
			pl.tech_count = (rng.next() % 60) as i32;
			pl.power_rank = rng.next() as i32;
			pl.power = rng.next() as i32;
			let counts = pl
				.unit_type_counts
				.get_or_insert_with(|| vec![0; types as usize]);
			for c in counts.iter_mut() {
				*c = (rng.next() % 4) as i16;
			}
		}
		let cities = (rng.next() % 40) as i32;
		for i in 0..cities {
			if rng.next().is_multiple_of(5) {
				continue;
			}
			let city = gs.cities.insert(City::default());
			let city_data = &mut gs.cities[city];
			city_data.owner = (rng.next() % 32) as u8;
			city_data.status = rng.next();
			city_data.culture_income = (rng.next() % 6) as i32;
			for culture in &mut city_data.culture {
				*culture = (rng.next() % 50) as i32;
			}
			gs.city_list.put(&mut gs.deferred_deletions, i, city);
		}
		let units = (rng.next() % 60) as i32;
		for i in 0..units {
			if rng.next().is_multiple_of(6) {
				continue;
			}
			let unit = gs.units.insert(Unit::default());
			let unit_data = &mut gs.units[unit];
			unit_data.owner = (rng.next() % 32) as i32;
			unit_data.r#type = (rng.next() % types as u32) as i32;
			unit_data.x = -1;
			unit_data.y = -1;
			gs.unit_list.put(&mut gs.deferred_deletions, i, unit);
		}
		cultural_center_upkeep(gs);
		for i in 0..=gs.city_list.last {
			let status = find_city(gs, i).map(|c| gs.cities[c].status);
			writeln!(actual, "case={case} city={i} status={status:?}").unwrap();
		}
		Game::ai_power_rankings(gs);
		for (p, player) in gs.players.iter().enumerate() {
			writeln!(
				actual,
				"case={case} player={p} rank={} points={}",
				player.power_rank, player.power
			)
			.unwrap();
		}
		writeln!(
			actual,
			"case={case} players_by_rank={:?}",
			gs.game.players_by_rank
		)
		.unwrap();
		forget(&mut gs.city_list);
		forget(&mut gs.unit_list);
	}
	crate::testing::assert_expected(
		"expected_rankings.txt",
		&actual,
		include_str!("expected_rankings.txt"),
	);
}

/// The public victory entry point hands a finished game to the interface.
/// Headless deliberately has no end screens, so its known boundary confirms
/// that the condition fired; the assertions then check the recorded result.
fn assert_victory(
	name: &str,
	flags: u32,
	prepare: impl FnOnce(&mut GameState),
	expected: (i32, i32),
) {
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	let mut ui = Headless::default();
	gs.game.end_kind = Game::END_NONE;
	gs.game.winner = -1;
	gs.game.flags = flags;
	gs.game.active_players = 0b111;
	gs.game.turn_limit = 100;
	for (p, player) in gs.players.iter_mut().enumerate() {
		player.id = p as i32;
	}
	prepare(&mut gs);
	let mut cx = Cx {
		gs: &mut gs,
		es: &mut es,
		ui: &mut ui,
	};
	let result = catch_unwind(AssertUnwindSafe(|| crate::victory::check(&mut cx, false)));
	let Err(payload) = result else {
		panic!("{name}: the condition did not reach the end screens");
	};
	let message = payload
		.downcast_ref::<String>()
		.map(String::as_str)
		.or_else(|| payload.downcast_ref::<&str>().copied());
	assert_eq!(
		message,
		Some("the tests ask nothing of the interface: close_popups"),
		"{name}: the condition reached the expected headless boundary"
	);
	assert_eq!((cx.gs.game.end_kind, cx.gs.game.winner), expected, "{name}");
}

#[test]
fn victory_points_award_the_first_player_at_the_limit() {
	assert_victory(
		"victory points",
		0x26000,
		|gs| {
			gs.game.victory_point_limit = 100;
			gs.players[1].victory_points[0] = 99;
			gs.players[2].victory_points[0] = 100;
		},
		(Game::END_VICTORY_POINTS, 2),
	);
}

#[test]
fn conquest_awards_the_last_remaining_player() {
	assert_victory(
		"conquest",
		0x8,
		|gs| gs.game.active_players = 0b11,
		(Game::END_CONQUEST, 1),
	);
}

#[test]
fn space_race_requires_every_spaceship_part() {
	assert_victory(
		"space race",
		0x2,
		|gs| {
			gs.scenario.rules.spaceship_part_count = 2;
			gs.scenario.rules.spaceship_parts = Some(vec![1, 2]);
			for player in gs.players.iter_mut() {
				player.spaceship_parts = Some(vec![0; 2]);
			}
			// The incomplete ship is checked first so ignoring its last
			// missing part would award the wrong player.
			gs.players[1].spaceship_parts = Some(vec![1, 1]);
			gs.players[2].spaceship_parts = Some(vec![1, 2]);
		},
		(Game::END_SPACE_RACE, 2),
	);
}

#[test]
fn wonders_award_the_highest_scoring_player_once_all_are_built() {
	assert_victory(
		"wonders",
		0x10000,
		|gs| {
			gs.scenario.resize_buildings(2);
			let buildings = gs.scenario.buildings.as_mut().unwrap();
			buildings[0].characteristics = Building::WONDER;
			buildings[1].characteristics = 0;
			gs.game.wonders_built = Some(vec![1, 0]);
			gs.players[1].score.set(10.0);
			gs.players[2].score.set(20.0);
		},
		(Game::END_WONDERS, 2),
	);
}

#[test]
fn domination_requires_both_land_and_population_thresholds() {
	assert_victory(
		"domination",
		0x1,
		|gs| {
			let tiles = [1, 1, 1, 2]
				.into_iter()
				.map(|territory| {
					gs.tiles.insert(Tile {
						territory,
						..Tile::default()
					})
				})
				.collect();
			gs.scenario.map.tile_count = 4;
			gs.scenario.map.tiles = Some(tiles);
			let first = add_city(gs, 0, 1);
			gs.cities[first].population.size = 6;
			let second = add_city(gs, 1, 2);
			gs.cities[second].population.size = 4;
			gs.game.victory_conditions[3] = 50;
			gs.game.victory_conditions[4] = 50;
		},
		(Game::END_DOMINATION, 1),
	);
}

#[test]
fn turn_limit_awards_the_highest_score() {
	assert_victory(
		"score at the turn limit",
		0,
		|gs| {
			gs.game.turn = gs.game.turn_limit;
			gs.players[1].score.set(10.0);
			gs.players[2].score.set(20.0);
		},
		(Game::END_SCORE, 2),
	);
}

#[test]
fn preferences_read_write_and_helpers_match_expected_values() {
	let mut es = Box::new(EngineState::new());
	text_reader_global_construct(&mut es);
	prefs_line_cursor_init(&mut es);
	let mut gs = GameState::new(&mut es);
	let mut ui = Headless::default();

	let root = std::env::temp_dir().join(format!("civ3-prefs-{}", std::process::id()));
	let install = root.join("install");
	let overlay = root.join("overlay");
	std::fs::create_dir_all(install.join("Conquests")).unwrap();
	std::fs::create_dir_all(overlay.join("Conquests")).unwrap();
	let ini = overlay.join("Conquests").join("conquests.ini");
	let _files = files(&install, Some(&overlay));
	let mut cx = Cx {
		gs: &mut gs,
		es: &mut es,
		ui: &mut ui,
	};
	let world = &mut cx.gs.scenario.map.world;
	world.aridity = 2;
	world.chosen_barbarian_activity = 3;
	world.landmass = 1;
	world.ocean_coverage = 4;
	world.temperature = 0;
	world.age = 2;
	world.world_size = 3;
	world.final_aridity = 7;
	world.barbarian_activity = 6;
	world.final_landmass = 5;
	world.final_ocean_coverage = 9;
	world.final_temperature = 8;
	world.final_age = 11;
	cx.gs.game.preferences = 0x4000_0001;

	let mut snapshots = String::new();
	std::fs::write(
		&ini,
		b"[Conquests]\r\nDifficulty=3\r\nAggression=  4  \r\nPrefs Format=1\r\nFaction0=5\r\nFaction3=0x10\r\n\
Faction7=0b101\r\nFaction30=-3\r\nPreferences=1010\r\nRules=0d77\r\n\
CustomLeaderName=Some Very Long Leader Name That Exceeds Thirty Two Bytes\r\n\
CustomLeaderTitle=Title, with comma\r\nWorldSeedName=ABCDEFGHIJKLMNOP\r\nSeafaring=-7\r\n\
WorldSize=  -2\r\nTurn Limit=abc\r\nActualCiv4=12,13\r\nCleanMap=   \r\n",
	)
	.unwrap();
	prefs::read_setup(&mut cx, 0);
	append_setup_snapshot(&mut snapshots, "format 1", cx.gs);
	writeln!(
		snapshots,
		"temporary_text = {}",
		quoted(cx.es.temp_str.view())
	)
	.unwrap();

	std::fs::write(
		&ini,
		b"[Conquests]\r\nPrefs Format=2\r\nTop Menu=7\r\nGovernor=0x7\r\n\
CustomLeaderName=Some Very Long Leader Name That Exceeds Thirty Two Bytes   \r\n\
CustomLeaderTitle=Title, with comma\r\nCustomFormalName=  Formal  \r\nCustomNoun=Noun\r\n\
CustomAdjective=Adj,ective\r\nWorldSeedName=ABCDEFGHIJKLMNOP\r\nWorldSeed=-123456\r\n\
Gov Prod Often=11110000111100001111000011110000111\r\nCustomGender=1\r\n",
	)
	.unwrap();
	prefs::read_setup(&mut cx, 0);
	append_setup_snapshot(&mut snapshots, "format 2", cx.gs);
	writeln!(
		snapshots,
		"temporary_text = {}",
		quoted(cx.es.temp_str.view())
	)
	.unwrap();
	prefs::read_setup(&mut cx, 1);
	append_setup_snapshot(&mut snapshots, "format 2 with reset", cx.gs);
	writeln!(
		snapshots,
		"temporary_text = {}",
		quoted(cx.es.temp_str.view())
	)
	.unwrap();

	prefs::read_setup(&mut cx, 0);
	cx.gs.game.preferences = 0x00f0_f00f;
	cx.gs.new_game.seed_name.assign_n(b"0123456789", 10);
	prefs::write_setup(&mut cx);
	let written_setup = std::fs::read_to_string(&ini).unwrap();
	assert_eq!(
		cx.es.temp_str.view(),
		b"0",
		"last value written by write_setup"
	);

	assert_eq!(
		prefs::read_int(&mut cx, b"Missing Key", 42, 0),
		42,
		"missing integer"
	);
	assert_eq!(
		cx.es.temp_str.view(),
		b"42",
		"missing integer's temporary text"
	);
	assert_eq!(
		prefs::read_int(&mut cx, b"Faction5", 9, 1),
		9,
		"flagged integer read"
	);
	assert_eq!(
		cx.es.temp_str.view(),
		b"9",
		"flagged integer's temporary text"
	);
	assert_eq!(
		prefs::read_string(&mut cx, b"CustomNoun", b"Fallback  ", 0),
		b"Noun",
		"format 2 string from the file"
	);
	assert_eq!(
		prefs::read_string(&mut cx, b"Not There", b"Fallback  ", 0),
		b"Fallback",
		"missing string trims its fallback"
	);
	assert_eq!(
		prefs::read_string(&mut cx, b"CustomNoun", b"Flagged", 1),
		b"Flagged",
		"flagged string read ignores the file"
	);
	assert_eq!(
		prefs::write_int(&mut cx, b"Bits Key", 0xdead_beef, 1),
		1,
		"write bits"
	);
	assert_eq!(
		cx.es.temp_str.view(),
		b"11011110101011011011111011101111",
		"bits are written most-significant first"
	);
	assert_eq!(
		prefs::write_int(&mut cx, b"Number Key", 0xffff_fff6, 0),
		1,
		"write integer"
	);
	assert_eq!(cx.es.temp_str.view(), b"-10", "signed decimal output");
	assert_eq!(
		prefs::write_string(cx.gs, b"Text Key", b"hello world"),
		1,
		"write string"
	);
	assert_eq!(
		prefs::read_and_write_int(&mut cx, b"Number Key", 5),
		-10,
		"existing number is read and written back"
	);
	assert_eq!(
		prefs::read_and_write_int(&mut cx, b"Fresh Key", -77),
		-77,
		"missing number writes its default"
	);
	assert_eq!(
		prefs::peek_int(cx.gs, b"Bits Key", 3),
		-53_335_625,
		"peek parses decimal text"
	);
	assert_eq!(
		prefs::peek_int(cx.gs, b"Peek Missing", 3),
		3,
		"peek missing key"
	);
	assert!(prefs::put_int(cx.gs, b"Put Key", i32::MIN), "put integer");
	assert_eq!(
		prefs::peek_int(cx.gs, b"Put Key", 3),
		i32::MIN,
		"peek put integer"
	);
	assert_eq!(
		cx.es.temp_str.view(),
		b"-77",
		"peek and put leave temporary text alone"
	);
	assert_eq!(
		cstr::view(cx.es.text_reader.line.as_deref().unwrap()),
		b"-77",
		"peek and put leave the reader's line alone"
	);

	crate::testing::assert_expected(
		"preference setup reads",
		&snapshots,
		EXPECTED_PREFERENCE_READS,
	);
	// The INI writer must preserve the game's CRLF even on Unix.
	for (name, actual, expected) in [
		("write_setup", written_setup, EXPECTED_WRITTEN_SETUP),
		(
			"preference helpers",
			std::fs::read_to_string(&ini).unwrap(),
			EXPECTED_WRITTEN_HELPERS,
		),
	] {
		crate::testing::assert_lines(
			name,
			actual.split_inclusive('\n'),
			expected.split_inclusive('\n'),
		);
	}
	drop(_files);
	std::fs::remove_dir_all(&root).unwrap();
}
