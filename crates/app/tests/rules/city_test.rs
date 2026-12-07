//! The city cases that drive the interface, which the game's rule tests
//! leave to these: starvation, whose worked tiles the case toggles as the
//! city screen does (ui::city_toggle_tile), and a colony's route, which the
//! main screen orders (MainScreen::unit_target).

use civ3_game::city::{City, CityRef, find_citizen};
use civ3_game::map::Map;
use civ3_game::player::Player;
use civ3_game::state::map::tile_at;
use civ3_game::state::{GameState, find_city, find_unit, scenario};
use civ3_game::unit::Unit;
use civ3_ui::city::city_citizens::city_toggle_tile;
use civ3_ui::main_screen::MainScreen;

use crate::harness::{Harness, Record, TestEntry, UiHarness, rule_test};

const SEED: u32 = 0x1357_9bdf;

fn named(gs: &GameState, c: CityRef, name: &str) -> bool {
	gs.cities[c].name.view() == name.as_bytes()
}

fn city_name(gs: &GameState, c: CityRef) -> String {
	String::from_utf8_lossy(gs.cities[c].name.view()).into_owned()
}

/// Two saved Iroquois cities made to work fewer tiles until their stored
/// food runs out: growth adds the turn's deficit, and the city loses a
/// citizen where the store goes below zero.
fn test_starvation(h: &mut Harness) {
	h.load_save("saves/iroquois_growth_limit.SAV");
	for name in ["Carthage", "Oea"] {
		let mut city = None;
		for id in 0..=h.gs.city_list.last {
			if let Some(candidate) = find_city(&h.gs, id)
				&& named(&h.gs, candidate, name)
			{
				city = Some(candidate);
				break;
			}
		}
		h.require(
			city.is_some_and(|c| h.gs.cities[c].owner == 1 && h.gs.cities[c].population.size > 1),
			"The saved Iroquois city can lose a citizen",
		);
		let city = city.unwrap();
		// Clicking a worked tile while the governor is disabled creates a
		// specialist and recomputes food (city_toggle_tile, 0x004bb950).
		let governor = h.gs.cities[city].governor & !1u32;
		h.gs.cities[city].set_governor(governor);
		let stored = h.gs.cities[city].food;
		let mut index = 0;
		while index <= h.gs.cities[city].citizens.last {
			let tile = find_citizen(&h.gs.cities[city].citizens, index)
				.map(|c| h.gs.citizens[c].tile)
				.filter(|&tile| tile > 0);
			index += 1;
			let Some(tile) = tile else {
				continue;
			};
			city_toggle_tile(&mut h.ui_cx(), city, i32::from(tile));
			let surplus = h.gs.cities[city].yields[City::FOOD_SURPLUS as usize];
			if surplus < 0 && stored + surplus <= 0 {
				break;
			}
		}
		let surplus = h.gs.cities[city].yields[City::FOOD_SURPLUS as usize];
		let loses_citizen = stored + surplus < 0;
		h.require(
			surplus < 0 && stored + surplus <= 0,
			"Working fewer tiles depletes the stored food",
		);
		let size = h.gs.cities[city].population.size;
		h.set_game_rng(SEED);
		h.set_crt_rng(SEED);
		// Growth adds this turn's surplus before testing for starvation
		// (city_grow, 0x004b2030).
		City::grow(&mut h.cx(), city);
		let c = &h.gs.cities[city];
		let r = Record::new()
			.add("city", city_name(&h.gs, city))
			.add("before", size)
			.add("stored", stored)
			.add("surplus", surplus)
			.add("after", c.population.size)
			.add("food", c.food)
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check(
			if loses_citizen {
				"loses_citizen"
			} else {
				"uses_last_stored_food"
			},
			r,
		);
	}
}

/// A second worker given the route to a colony site (the main screen's
/// order), whose turn walks it there, or ends its order where the first
/// worker builds the colony there first.
fn test_colony_orders(h: &mut Harness) {
	let (from_x, from_y, to_x, to_y) = (51, 51, 50, 50);
	for blocked in [false, true] {
		h.load_save("saves/rome_worker_jobs.SAV");
		let rome = h.gs.players[1].id;
		let target = tile_at(&h.gs, to_x, to_y);
		let mut builder = None;
		for id in 0..=h.gs.unit_list.last {
			let Some(unit) = find_unit(&h.gs, id) else {
				continue;
			};
			let u = &h.gs.units[unit];
			if u.owner != rome || u.x != to_x || u.y != to_y {
				continue;
			}
			if scenario::unit_type(&h.gs, u.r#type).name.view() != b"Worker" {
				continue;
			}
			builder = Some(unit);
			break;
		}
		h.require(
			builder.is_some() && Map::colony_blocked(&h.gs, to_x, to_y, rome) == 0,
			"Rome has a worker on a legal colony site",
		);
		let builder = builder.unwrap();
		// The debug unit creator uses this spawn (0x004e6cb0).
		let r#type = h.gs.units[builder].r#type;
		let worker =
			Player::spawn_unit(&mut h.cx(), rome, r#type, from_x, from_y, -1, -1, 0, 0, -1);
		h.require(
			worker.is_some(),
			"Another worker starts next to the resource",
		);
		let worker = worker.unwrap();
		// The main screen sets a colony route to another tile (0x004e3100).
		let main = h.ui.main_screen.id;
		MainScreen::unit_target(&mut h.ui_cx(), main, worker, to_x, to_y, Unit::COLONY);
		h.require(
			h.gs.units[worker].state == Unit::COLONY,
			"The second worker has the colony route order",
		);
		if blocked {
			Unit::build_colony(&mut h.cx(), builder);
		}
		h.set_game_rng(SEED);
		h.set_crt_rng(SEED);
		Unit::colony_turn(&mut h.cx(), worker);
		let w = &h.gs.units[worker];
		let r = Record::new()
			.add("from_x", from_x)
			.add("from_y", from_y)
			.add("to_x", to_x)
			.add("to_y", to_y)
			.add("x", w.x)
			.add("y", w.y)
			.add("state", w.state)
			.add("job", w.job)
			.add("colony", h.gs.tiles[target].has_colony())
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check(
			if blocked {
				"target_colonized_first"
			} else {
				"route_to_open_site"
			},
			r,
		);
	}
}

pub const TESTS: &[TestEntry] = &[
	rule_test!("city", "unit_colony_turn", "0x004620d0", test_colony_orders),
	rule_test!("city", "city_grow", "0x004b2030", test_starvation),
];
