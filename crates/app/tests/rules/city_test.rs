//! The city cases that drive the interface, which the game's rule tests
//! leave to these: starvation, whose worked tiles the case toggles as the
//! city screen does (city_tile_in_radius_clicked), and a colony's route, which the
//! main screen orders (Console::set_road_or_colony_to).

use civ3_game::city::{City, CityRef, find_citizen};
use civ3_game::map::Civ3World;
use civ3_game::player::Leader;
use civ3_game::state::map::tile_at;
use civ3_game::state::{GameState, find_city, find_unit, scenario};
use civ3_game::unit::Unit;
use civ3_ui::city::city_citizens::city_tile_in_radius_clicked;
use civ3_ui::main_screen::Console;

use crate::harness::{Harness, Record, TestEntry, UiHarness, rule_test};

const SEED: u32 = 0x1357_9bdf;

fn named(gs: &GameState, city: CityRef, name: &str) -> bool {
	gs.cities[city].name.view() == name.as_bytes()
}

fn city_name(gs: &GameState, city: CityRef) -> String {
	String::from_utf8_lossy(gs.cities[city].name.view()).into_owned()
}

/// Two saved Iroquois cities made to work fewer tiles until their stored
/// food runs out: growth adds the turn's deficit, and the city loses a
/// citizen where the store goes below zero.
fn test_starvation(harness: &mut Harness) {
	harness.load_save("saves/iroquois_growth_limit.SAV");
	for name in ["Carthage", "Oea"] {
		let city = (0..=harness.gs.city_list.last)
			.filter_map(|id| find_city(&harness.gs, id))
			.find(|&candidate| named(&harness.gs, candidate, name));
		harness.require(
			city.is_some_and(|c| {
				harness.gs.cities[c].owner == 1 && harness.gs.cities[c].population.size > 1
			}),
			"The saved Iroquois city can lose a citizen",
		);
		let city = city.unwrap();
		// Clicking a worked tile while the governor is disabled creates a
		// specialist and recomputes food (city_tile_in_radius_clicked, 0x004bb950).
		let governor = harness.gs.cities[city].governor & !1u32;
		harness.gs.cities[city].set_governor(governor);
		let stored = harness.gs.cities[city].food;
		let mut index = 0;
		while index <= harness.gs.cities[city].citizens.last {
			let tile = find_citizen(&harness.gs.cities[city].citizens, index)
				.map(|c| harness.gs.citizens[c].tile)
				.filter(|&tile| tile > 0);
			index += 1;
			let Some(tile) = tile else {
				continue;
			};
			city_tile_in_radius_clicked(&mut harness.ui_cx(), city, i32::from(tile));
			let surplus = harness.gs.cities[city].yields[City::FOOD_SURPLUS as usize];
			if surplus < 0 && stored + surplus <= 0 {
				break;
			}
		}
		let surplus = harness.gs.cities[city].yields[City::FOOD_SURPLUS as usize];
		let loses_citizen = stored + surplus < 0;
		harness.require(
			surplus < 0 && stored + surplus <= 0,
			"Working fewer tiles depletes the stored food",
		);
		let size = harness.gs.cities[city].population.size;
		harness.set_game_rng(SEED);
		harness.set_crt_rng(SEED);
		// Growth adds this turn's surplus before testing for starvation
		// (city_grow, 0x004b2030).
		City::base_growth(&mut harness.cx(), city);
		let city_data = &harness.gs.cities[city];
		let record = Record::new()
			.add("city", city_name(&harness.gs, city))
			.add("before", size)
			.add("stored", stored)
			.add("surplus", surplus)
			.add("after", city_data.population.size)
			.add("food", city_data.food)
			.hex("rng", harness.game_rng())
			.hex("crt_rng", harness.crt_rng());
		harness.check(
			if loses_citizen {
				"loses_citizen"
			} else {
				"uses_last_stored_food"
			},
			record,
		);
	}
}

/// A second worker given the route to a colony site (the main screen's
/// order), whose turn walks it there, or ends its order where the first
/// worker builds the colony there first.
fn test_colony_orders(harness: &mut Harness) {
	let (from_x, from_y, to_x, to_y) = (51, 51, 50, 50);
	for blocked in [false, true] {
		harness.load_save("saves/rome_worker_jobs.SAV");
		let rome = harness.gs.players[1].id;
		let target = tile_at(&harness.gs, to_x, to_y);
		let builder = (0..=harness.gs.unit_list.last)
			.filter_map(|id| find_unit(&harness.gs, id))
			.find(|&unit| {
				let unit_data = &harness.gs.units[unit];
				unit_data.owner == rome
					&& unit_data.x == to_x
					&& unit_data.y == to_y
					&& scenario::unit_type(&harness.gs, unit_data.r#type)
						.name
						.view()
						== b"Worker"
			});
		harness.require(
			builder.is_some() && Civ3World::colony_blocked(&harness.gs, to_x, to_y, rome) == 0,
			"Rome has a worker on a legal colony site",
		);
		let builder = builder.unwrap();
		// The debug unit creator uses this spawn (0x004e6cb0).
		let r#type = harness.gs.units[builder].r#type;
		let worker = Leader::spawn_unit(
			&mut harness.cx(),
			rome,
			r#type,
			from_x,
			from_y,
			-1,
			-1,
			0,
			0,
			-1,
		);
		harness.require(
			worker.is_some(),
			"Another worker starts next to the resource",
		);
		let worker = worker.unwrap();
		// The main screen sets a colony route to another tile (0x004e3100).
		let _main = harness.ui.console.id;
		Console::set_road_or_colony_to(&mut harness.ui_cx(), worker, to_x, to_y, Unit::COLONY);
		harness.require(
			harness.gs.units[worker].orders == Unit::COLONY,
			"The second worker has the colony route order",
		);
		if blocked {
			Unit::build_colony(&mut harness.cx(), builder);
		}
		harness.set_game_rng(SEED);
		harness.set_crt_rng(SEED);
		Unit::ai_do_colony_to(&mut harness.cx(), worker);
		let w = &harness.gs.units[worker];
		let record = Record::new()
			.add("from_x", from_x)
			.add("from_y", from_y)
			.add("to_x", to_x)
			.add("to_y", to_y)
			.add("x", w.x)
			.add("y", w.y)
			.add("state", w.orders)
			.add("job", w.job)
			.add("colony", harness.gs.tiles[target].has_colony())
			.hex("rng", harness.game_rng())
			.hex("crt_rng", harness.crt_rng());
		harness.check(
			if blocked {
				"target_colonized_first"
			} else {
				"route_to_open_site"
			},
			record,
		);
	}
}

pub const TESTS: &[TestEntry] = &[
	rule_test!(
		"city",
		"unit_ai_do_colony_to",
		"0x004620d0",
		test_colony_orders
	),
	rule_test!("city", "city_grow", "0x004b2030", test_starvation),
];
