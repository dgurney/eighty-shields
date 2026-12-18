//! The scenario rule tests, but for the cases of the interface's screens
//! (the victory status's scroll bar, the file dialog, the Civilopedia's
//! terrain entry), which the app's rule tests hold.

use civ3_base::FixedString;
use civ3_base::crt::streams::{fclose, fopen, fseek, fwrite};
use civ3_game::biq::terrain::TerrainInfo;
use civ3_game::biq::unit_type::UnitPrototype;
use civ3_game::biq::worker_job::TerraformImprovement;
use civ3_game::engine::dataio::BlockOwner;
use civ3_game::game::GameDate;
use civ3_game::map::{Civ3World, Tile};
use civ3_game::player::Leader;
use civ3_game::random::Civ3Random;
use civ3_game::save::load;
use civ3_game::save::save::load_game;
use civ3_game::scenario::{BiqVersion, Scenario};
use civ3_game::state::map::tile_at;
use civ3_game::state::{find_unit, scenario};
use civ3_game::testing::LegacyRules;
use civ3_game::unit::Unit;

use crate::harness::{Harness, Record, RuleEdits, TestEntry, rule_test};

fn nonzero_bytes<const N: usize>(text: &FixedString<N>) -> u32 {
	(0..N).filter(|&i| text[i] != 0).count() as u32
}

fn test_write_reset_version(harness: &mut Harness) {
	harness.load_save("saves/rome_multiplayer.SAV");
	// The VER# reader (0x005e8180) accepts the full fixed-width fields.
	// Reset a ruleset that used the last character of each C string before
	// writing a new VER#. The original writer (0x005e8080) copies both
	// complete fields, including the bytes cleared by setup (0x005940f0).
	let previous = &mut harness.gs.scenario.version;
	let title = vec![b'T'; FixedString::<64>::CAPACITY - 1];
	previous.title.assign_padded(&title);
	let description = vec![b'D'; FixedString::<640>::CAPACITY - 1];
	previous.description.assign_padded(&description);
	Scenario::reset(&mut harness.cx());

	let file = fopen(br"C:\Civ3\Conquests\rule-version.biq", b"w+b");
	harness.require(
		file.is_some(),
		"The test overlay accepts a scenario version file",
	);
	let mut file = file.unwrap();
	harness.gs.scenario.version.write(&mut file);
	let rewound = fseek(&mut file, 0, 0);
	let mut saved = BiqVersion::default();
	saved.read(&mut file);
	let closed = fclose(file);
	harness.require(
		rewound == 0 && closed == 0,
		"The version record was written and read",
	);
	harness.check(
		"writes-cleared-title-and-description",
		Record::new()
			.add("major", saved.major)
			.add("minor", saved.minor)
			.add("title_nonzero", nonzero_bytes(&saved.title))
			.add("description_nonzero", nonzero_bytes(&saved.description)),
	);
}

fn test_legacy_terrains(harness: &mut Harness) {
	harness.load_save("saves/rome_multiplayer.SAV");
	// The TERR reader supplies two later terrains and the missing fields.
	let indices = [
		TerrainInfo::DESERT,
		TerrainInfo::FLOOD_PLAIN,
		TerrainInfo::JUNGLE,
		TerrainInfo::MARSH,
		TerrainInfo::VOLCANO,
		TerrainInfo::COAST,
		TerrainInfo::OCEAN,
	];
	for (name, rules) in [("civ3", LegacyRules::Civ3), ("ptw", LegacyRules::Ptw)] {
		rules.preview(&mut harness.cx());
		let scenario = &harness.gs.scenario;
		harness.require(
			scenario.terrain_count == TerrainInfo::COUNT as i32 && scenario.old_format != 0,
			"Twelve legacy records expand to fourteen",
		);
		for index in indices {
			let scenario = &harness.gs.scenario;
			let version = &scenario.version;
			let terrain = &scenario.terrains.as_ref().unwrap()[index as usize];
			let rec = Record::new()
				.add("major", version.major)
				.add("minor", version.minor)
				.add("resources", terrain.resource_count)
				.add("has_resource_mask", terrain.has_resource_bits())
				.add("causes_disease", i32::from(terrain.causes_disease()))
				.add("disease_strength", terrain.disease_strength())
				.add("disease_cured", i32::from(terrain.disease_cured()))
				.add("impassable", terrain.impassable)
				.add("wheeled_impassable", terrain.impassable_by_wheeled)
				.add("landmark", terrain.landmark_enabled)
				.add(
					"landmark_matches_name",
					terrain.landmark_name.view() == terrain.name.view(),
				)
				.add("landmark_food", terrain.landmark_food)
				.add("landmark_movement", terrain.landmark_movement_cost)
				.add("landmark_defence", terrain.landmark_defence_bonus);
			harness.check(format!("{name}_{index}"), rec);
		}
	}
}

fn test_legacy_unit_actions(harness: &mut Harness) {
	harness.load_save("saves/rome_multiplayer.SAV");
	// The PRTO reader calls the original action translation at
	// 0x00595d2b for the orders and air missions of formats before 10.0.
	LegacyRules::Civ3.preview(&mut harness.cx());
	harness.require(
		harness.gs.scenario.version.major < 10,
		"The rules use the old action words",
	);
	for name in ["Settler", "Worker", "Fighter"] {
		let gs = &*harness.gs;
		let index = (0..gs.scenario.unit_type_count)
			.find(|&i| scenario::unit_type(gs, i).name.view() == name.as_bytes())
			.unwrap_or(gs.scenario.unit_type_count);
		harness.require(
			index < harness.gs.scenario.unit_type_count,
			"The original rule table has the required unit",
		);
		let prototype = scenario::unit_type(&harness.gs, index);
		let rec = Record::new()
			.hex("orders", prototype.actions[UnitPrototype::ORDERS as usize])
			.hex(
				"special",
				prototype.actions[UnitPrototype::SPECIAL_ACTIONS as usize],
			)
			.hex(
				"worker",
				prototype.actions[UnitPrototype::WORKER_ACTIONS as usize],
			)
			.hex(
				"air",
				prototype.actions[UnitPrototype::AIR_MISSIONS as usize],
			)
			.hex(
				"mixed",
				prototype.actions[UnitPrototype::ACTIONS_MIX as usize],
			)
			.hex("old_orders", prototype.old_orders)
			.hex("old_air", prototype.old_air_missions);
		harness.check(name, rec);
	}
}

fn test_weekly_calendar(harness: &mut Harness) {
	harness.load_save("saves/rome_multiplayer.SAV");
	// The original GAME reader accepts a time unit, starting date and
	// seven pairs of turn counts and intervals (0x005e26e0). Use the
	// Weeks unit and start in the last week of 1939.
	let rules = RuleEdits::new(harness);
	rules.set(
		harness,
		|gs| &mut gs.scenario.game_setup.base_time_unit,
		GameDate::WEEKS,
	);
	rules.set(harness, |gs| &mut gs.scenario.game_setup.start_year, 1939);
	rules.set(harness, |gs| &mut gs.scenario.game_setup.start_week, 52);
	let turns = [1, 2, 1, 1, 1, 1, 1];
	let weeks = [1, 3, 2, 2, 2, 2, 2];
	let parts = harness
		.gs
		.scenario
		.game_setup
		.turns_per_timescale_part
		.len();
	for part in 0..parts {
		rules.set(
			harness,
			move |gs| &mut gs.scenario.game_setup.turns_per_timescale_part[part],
			turns[part],
		);
		rules.set(
			harness,
			move |gs| &mut gs.scenario.game_setup.time_units_per_turn[part],
			weeks[part],
		);
	}
	// The current-date formatter calls 0x005df080 at 0x005df67b.
	// At the end of the seventh interval, 0x005df030 continues at
	// one week per turn.
	for (name, turn) in [
		("last_week_of_year", 0u32),
		("rollover", 1),
		("within_second_interval", 2),
		("end_of_schedule", 8),
		("after_schedule", 9),
	] {
		let mut date = GameDate::new(&harness.gs, BlockOwner::Frame, 0);
		let week_number = date.week_at_turn(&harness.gs, turn);
		harness.check(
			name,
			Record::new()
				.add("turn", turn)
				.add("year", date.year)
				.add("week", date.week)
				.add("week_number", week_number),
		);
	}
	rules.restore(harness);
}

fn test_failed_load(harness: &mut Harness) {
	for (name, path, outcome) in [
		(
			"missing_file",
			&br"Saves\RuleTest\rule-test-missing.SAV"[..],
			load::CANNOT_OPEN,
		),
		(
			"wrong_magic",
			&br"Saves\RuleTest\rule-test-bad-magic.SAV"[..],
			load::BAD_MAGIC,
		),
	] {
		harness.load_save("saves/rome_multiplayer.SAV");
		let tiles = harness.gs.scenario.map.tile_count;
		harness.require(
			harness.gs.scenario.loaded != 0 && tiles > 0,
			"Rome begins with its loaded scenario and map",
		);
		if outcome == load::BAD_MAGIC {
			// A non-save selected with a.SAV extension reaches the original
			// magic check at 0x005921b9.
			let contents = b"This file has a save extension and contains no game data.\n";
			let file = fopen(path, b"wb");
			harness.require(
				file.is_some(),
				"The test overlay accepts the non-save fixture",
			);
			let mut file = file.unwrap();
			let written = fwrite(contents, 1, contents.len() as u32, &mut file);
			let closed = fclose(file);
			harness.require(
				written == contents.len() as u32 && closed == 0,
				"The non-save fixture was written",
			);
		}
		let result = load_game(&mut harness.cx(), path);
		harness.require(
			result == outcome,
			"The original loader reaches the intended failure",
		);
		let loaded_after_read = harness.gs.scenario.loaded != 0;
		// The original dialog clears the loaded flag at 0x005932d9
		// when the read fails, before showing the error
		// (Scenario::clear_loaded).
		harness.gs.scenario.loaded = 0;
		let rec = Record::new()
			.add("load_result", result)
			.add("loaded_before_recovery", loaded_after_read)
			.add("loaded_after_recovery", harness.gs.scenario.loaded != 0)
			.add("map_unchanged", harness.gs.scenario.map.tile_count == tiles);
		harness.check(name, rec);
	}
}

fn test_continent_order(harness: &mut Harness) {
	for (name, file) in [
		("iroquois", "saves/iroquois_growth_limit.SAV"),
		("pacific", "saves/pacific_victory_points.SAV"),
	] {
		harness.load_save(file);
		// The original map generator (0x005eb7d0) discovers landmasses
		// from terrain, then 0x005d8ea0 and 0x005ebc40 sort their IDs.
		// Each landmass's first tile identifies it even when two records
		// have the same kind and size and compare equal at 0x005ebd20.
		harness.set_game_rng(0x1357_9bdf);
		harness.set_crt_rng(0x1357_9bdf);
		Civ3World::find_continents(&mut harness.gs);
		let map = &harness.gs.scenario.map;
		let count = map.continent_count();
		harness.require(
			count > 0 && count <= i32::from(map.tile_count),
			"The discovered landmasses have valid IDs",
		);
		let mut first_tile = vec![-1i32; count as usize];
		for index in 0..i32::from(map.tile_count) {
			let tile = &harness.gs.tiles[map.tile_unchecked(index)];
			let number = i32::from(tile.continent());
			harness.require(
				number >= 0 && number < count,
				"The tile belongs to a discovered landmass",
			);
			if first_tile[number as usize] == -1 {
				first_tile[number as usize] = index;
			}
		}
		let first = first_tile
			.iter()
			.map(i32::to_string)
			.collect::<Vec<_>>()
			.join(",");
		let rec = Record::new()
			.add("count", count)
			.add("largest_sea", map.largest_sea)
			.add("first_tiles", first)
			.hex("rng", harness.game_rng())
			.hex("crt_rng", harness.crt_rng());
		harness.check(name, rec);
	}
}

fn test_random_draw(harness: &mut Harness) {
	harness.load_save("saves/persia_before_first_city.SAV");
	let tiles = u32::from(harness.gs.scenario.map.tile_count);
	harness.require(tiles == 5000, "Persia's map has 5000 tiles");
	// Grassland placement seeds its local generator from the map seed
	// (0x005f2095) and draws against the tile count on the first shuffle
	// step (0x005f20e8). The map seed 0x7fadadd5 gives a product just
	// below 4431, which a float would round up before truncation.
	let mut map_rng = Civ3Random {
		state: 0x7fad_add5u32.wrapping_add(0x8cf78),
	};
	let shuffle = map_rng.draw(tiles);
	harness.check(
		"map_shuffle_precision",
		Record::new()
			.add("limit", tiles)
			.add("draw", shuffle)
			.hex("rng", map_rng.state),
	);

	// The GOOD reader (0x005e3860) accepts a four-byte disappearance
	// probability. Resource upkeep passes the whole field when nonzero
	// (0x004f4e31), but the draw masks it to one word (0x0060bab9).
	const LIMIT: u32 = 0x10001;
	// WinMain starts the game generator from an unrestricted tick count
	// (0x0056c1f2). This state advances to one with nonzero draw bits.
	harness.set_game_rng(0x55f4_a683);
	let upkeep = harness.gs.game.random.draw(LIMIT);
	let rec = Record::new()
		.add("limit", LIMIT)
		.add("draw", upkeep)
		.hex("rng", harness.game_rng());
	harness.check("resource_upkeep_low_word", rec);
}

fn test_map_coordinates(harness: &mut Harness) {
	harness.load_save("saves/persia_before_first_city.SAV");
	let gs = &*harness.gs;
	let map = &gs.scenario.map;
	let (width, height, count) = (map.width, map.height, i32::from(map.tile_count));
	harness.require(
		width == 100 && height == 100 && count == 5000,
		"The saved map has a hundred rows of fifty tiles",
	);
	let table = map.tiles.as_ref().unwrap();
	let (first, last) = (table[0], table[count as usize - 1]);
	harness.require(first != last, "The saved first and last tiles are distinct");
	// A legal tile index starts at zero. The original accessor
	// (0x005d16a0) returns the shared dummy for an out-of-range index.
	let dummy = gs.dummy_tile;
	let rec = Record::new()
		.add("first_matches", map.tile(gs, 0) == first)
		.add("last_matches", map.tile(gs, count - 1) == last)
		.add("next_is_dummy", map.tile(gs, count) == dummy);
	harness.check("first_and_last_indices", rec);
	// The original steps by half the screen x and half the map's
	// width for each row (0x00437a70). Choose coordinates whose
	// corresponding array slots differ if either halving is skipped.
	let gs = &*harness.gs;
	let table = gs.scenario.map.tiles.as_ref().unwrap();
	let rec = Record::new()
		.add("second_tile", tile_at(gs, 2, 0) == table[1])
		.add("next_row", tile_at(gs, 1, 1) == table[(width / 2) as usize])
		.add("last_tile", tile_at(gs, width - 1, height - 1) == last);
	harness.check_in("tile_at", "0x00437a70", "adjacent_tiles_and_next_row", rec);
	// Neighbour searches such as 0x00442480 check the first off-map
	// coordinate when a regular search crosses a flat edge.
	let map = &harness.gs.scenario.map;
	let rec = Record::new()
		.add("first", map.in_bounds(0, 0))
		.add("last", map.in_bounds(width - 1, height - 1))
		.add("past_east", map.in_bounds(width, 0))
		.add("past_south", map.in_bounds(0, height))
		.add("past_west", map.in_bounds(-2, 0))
		.add("past_north", map.in_bounds(0, -2));
	harness.check_in("map_in_bounds", "0x00426bd0", "near_each_edge", rec);
	// The WMAP reader (0x005d9580) accepts independent east-west and
	// north-south wrap flags. Rule searches wrap a coordinate one
	// tile beyond either end before checking bounds (0x00442480).
	let flags_without_wrap =
		harness.gs.scenario.map.wrap_flags & !(Civ3World::WRAPS_X | Civ3World::WRAPS_Y);
	let wrap = RuleEdits::new(harness);
	wrap.set(
		harness,
		|gs| &mut gs.scenario.map.wrap_flags,
		flags_without_wrap | Civ3World::WRAPS_X,
	);
	let map = &harness.gs.scenario.map;
	let rec = Record::new()
		.add("west", map.wrap_x(-2))
		.add("east", map.wrap_x(width))
		.add("south_stays", map.wrap_y(height));
	harness.check_in("map_wrap_x", "0x00426c00", "east_west_seam", rec);
	harness.gs.scenario.map.wrap_flags = flags_without_wrap | Civ3World::WRAPS_Y;
	let map = &harness.gs.scenario.map;
	let rec = Record::new()
		.add("north", map.wrap_y(-2))
		.add("south", map.wrap_y(height))
		.add("east_stays", map.wrap_x(width));
	harness.check_in("map_wrap_y", "0x00426c40", "north_south_seam", rec);
	wrap.restore(harness);
}

fn test_legacy_date_wrong_record(h: &mut Harness) {
	h.load_save("saves/benchmark_civ3complete.SAV");
	h.require(
		h.gs.game.date.io.size > 0,
		"The loaded game has a date with a saved block",
	);
	let date = &mut h.gs.game.date;
	let year = date.year;
	// The version-one GAME reader calls the DATE slot at 0x00538cb4.
	// A corrupt save can put another record
	// there. The original passes this failure to DataIO at 0x005df7cf.
	let wrong_record = [b'T', b'U', b'R', b'N', 4, 0, 0, 0, 0, 0, 0, 0];
	let consumed = date.read_old_record(&wrong_record);
	let rec = Record::new()
		.add("consumed", consumed)
		.add("error", date.io.last_error)
		.add("year_unchanged", date.year == year);
	h.check("wrong_tag_keeps_date", rec);
}

fn test_plant_forest_clears_landmark(harness: &mut Harness) {
	harness.load_save("saves/rome_borders_buildings.SAV");
	let romans = harness.gs.players[1].id;
	const PLANT_FOREST_COMMAND: u32 = 0x2000_0200;
	let job = TerraformImprovement::PLANT_FOREST;
	let mut worker = None;
	for id in 0..=harness.gs.unit_list.last {
		let Some(unit) = find_unit(&harness.gs, id) else {
			continue;
		};
		let gs = &*harness.gs;
		let unit_data = &gs.units[unit];
		if unit_data.owner != romans
			|| scenario::unit_type(gs, unit_data.r#type).name.view() != b"Worker"
		{
			continue;
		}
		let (x, y) = (unit_data.x, unit_data.y);
		let ground = &gs.tiles[tile_at(gs, x, y)];
		if ground.terrain_type() == Tile::GRASSLAND
			&& Unit::can_perform_action(&mut harness.cx(), unit, PLANT_FOREST_COMMAND)
			&& Leader::can_terraform(&mut harness.cx(), romans, job, x, y, false)
		{
			worker = Some(unit);
			break;
		}
	}
	harness.require(
		worker.is_some(),
		"A saved Roman Worker can plant forest on its tile",
	);
	let worker = worker.unwrap();
	let (wx, wy) = (harness.gs.units[worker].x, harness.gs.units[worker].y);
	let tile = tile_at(&harness.gs, wx, wy);
	harness.require(
		harness.gs.tiles[tile].terrain_type() == Tile::GRASSLAND
			&& harness.gs.tiles[tile].is_landmark() == 0,
		"The Worker starts on ordinary grassland",
	);
	// The current TILE record reads the feature word at 0x005ea1f0,
	// so a scenario can mark this same grassland as landmark terrain.
	harness.gs.tiles[tile].flags[Tile::FEATURES] |= 1 << 29;
	harness.require(
		harness.gs.tiles[tile].is_landmark() != 0,
		"The scenario's tile is landmark grassland",
	);
	harness.set_game_rng(0x1357_9bdf);
	harness.set_crt_rng(0x1357_9bdf);
	// The Plant Forest command sets the job state. The state's turn
	// dispatch at 0x004677e0 calls unit_ai_do_terraform (0x00461470).
	Unit::set_orders(&mut harness.cx(), worker, Unit::FIRST_JOB + job);
	let mut worked = 0;
	while harness.gs.units[worker].orders != Unit::NO_ORDERS && worked < 12 {
		Unit::upkeep(&mut harness.cx(), worker);
		Unit::ai_action(&mut harness.cx(), worker);
		worked += 1;
	}
	// The finished job clears the landmark at the original 0x00461907.
	harness.require(
		harness.gs.units[worker].orders == Unit::NO_ORDERS
			&& harness.gs.tiles[tile].terrain_type() == Tile::FOREST,
		"The legal worker order finishes and creates a forest",
	);
	harness.require(
		harness.gs.tiles[tile].is_landmark() == 0,
		"The completed order clears the landmark",
	);
	let (w, tile_data) = (&harness.gs.units[worker], &harness.gs.tiles[tile]);
	let rec = Record::new()
		.add("turns", worked)
		.add("job_complete", w.job == -1 && w.orders == Unit::NO_ORDERS)
		.add("forest", tile_data.terrain_type() == Tile::FOREST)
		.add("landmark", tile_data.is_landmark() != 0)
		.hex("rng", harness.game_rng())
		.hex("crt_rng", harness.crt_rng());
	harness.check("planting_forest_clears_landmark", rec);
}

pub const TESTS: &[TestEntry] = &[
	rule_test!(
		"scenario",
		"scenario_set_up",
		"0x005940f0",
		test_write_reset_version
	),
	rule_test!(
		"scenario",
		"terrains_read",
		"0x00596490",
		test_legacy_terrains
	),
	rule_test!(
		"scenario",
		"unit_type_upgrade_actions",
		"0x005e5ab0",
		test_legacy_unit_actions
	),
	rule_test!(
		"scenario",
		"date_set_turn_weeks",
		"0x005df080",
		test_weekly_calendar
	),
	rule_test!(
		"scenario",
		"scenario_clear_loaded",
		"0x0059a260",
		test_failed_load
	),
	rule_test!(
		"scenario",
		"map_find_landmasses",
		"0x005eb7d0",
		test_continent_order
	),
	rule_test!("scenario", "random_int", "0x0060bab0", test_random_draw),
	rule_test!("scenario", "map_tile", "0x005d16a0", test_map_coordinates),
	rule_test!(
		"scenario",
		"date_copy_record",
		"0x005df7a0",
		test_legacy_date_wrong_record
	),
	rule_test!(
		"scenario",
		"tile_set_landmark",
		"0x005ea990",
		test_plant_forest_clears_landmark
	),
];
