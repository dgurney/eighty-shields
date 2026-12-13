//! The city rule tests, but for the cases of starvation (which toggles
//! worked tiles as the city screen does, city_tile_in_radius_clicked) and of a
//! colony's route (which the main screen orders, Console::set_road_or_colony_to),
//! which the app's rule tests hold.

use civ3_game::biq::building::Building;
use civ3_game::biq::government::GovernmentType;
use civ3_game::biq::terrain::TerrainInfo;
use civ3_game::biq::unit_type::UnitPrototype;
use civ3_game::city::city_culture::opinion;
use civ3_game::city::{Citizen, City, CityRef};
use civ3_game::interface::Interface;
use civ3_game::map::Civ3World;
use civ3_game::map::map::{city_at, neighbor_offset};
use civ3_game::player::Leader;
use civ3_game::replay::ReplaySystem;
use civ3_game::state::map::tile_at;
use civ3_game::state::{GameState, find_city, find_unit, scenario};

use crate::harness::{Harness, Record, RuleEdits, TestEntry, rule_test};

const SEED: u32 = 0x1357_9bdf;

fn named(gs: &GameState, c: CityRef, name: &str) -> bool {
	gs.cities[c].name.view() == name.as_bytes()
}

fn city_name(gs: &GameState, c: CityRef) -> String {
	String::from_utf8_lossy(gs.cities[c].name.view()).into_owned()
}

fn city_xy(gs: &GameState, c: CityRef) -> (i32, i32) {
	(i32::from(gs.cities[c].x), i32::from(gs.cities[c].y))
}

fn owner(gs: &GameState, c: CityRef) -> i32 {
	i32::from(gs.cities[c].owner)
}

fn neighbor(gs: &GameState, x: i32, y: i32, n: i32) -> (i32, i32) {
	let (dx, dy) = neighbor_offset(n);
	(
		gs.scenario.map.wrap_x(x + dx),
		gs.scenario.map.wrap_y(y + dy),
	)
}

fn terrain_at(gs: &mut GameState, at: usize) -> &mut TerrainInfo {
	&mut gs.scenario.terrains.as_mut().unwrap()[at]
}

fn building_at(gs: &mut GameState, at: usize) -> &mut Building {
	&mut gs.scenario.buildings.as_mut().unwrap()[at]
}

fn building_named(gs: &GameState, name: &str) -> i32 {
	let mut found = -1;
	for id in 0..gs.scenario.building_count {
		if scenario::building(gs, id).name.view() == name.as_bytes() {
			found = id;
		}
	}
	found
}

fn test_celebration(h: &mut Harness) {
	h.load_save("saves/benchmark_civ3complete.SAV");
	let niagara = find_city(&h.gs, 9);
	let chondote = find_city(&h.gs, 171);
	h.require(
		niagara.is_some_and(|c| named(&h.gs, c, "Niagara Falls"))
			&& chondote.is_some_and(|c| named(&h.gs, c, "New Chondote")),
		"Both saved Iroquois cities exist",
	);
	let (niagara, chondote) = (niagara.unwrap(), chondote.unwrap());
	let celebrate = |h: &mut Harness, name: &str, city: CityRef| {
		let before = h.gs.cities[city].status & City::CELEBRATING != 0;
		let unhappy = City::citizens_in_mood(&h.gs, city, Citizen::UNHAPPY);
		h.set_game_rng(SEED);
		h.set_crt_rng(SEED);
		City::handle_we_love_king(&mut h.cx(), city);
		let c = &h.gs.cities[city];
		let r = Record::new()
			.add("population", c.population.size)
			.add("unhappy", unhappy)
			.add("before", before)
			.add("after", c.status & City::CELEBRATING != 0)
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check(name, r);
	};
	celebrate(h, "starts", chondote);
	celebrate(h, "continues", niagara);
	// Negative happiness can turn a content citizen unhappy before the
	// celebration check (`civ3_game::city::city_yields`,
	// recompute_happiness, spread).
	let changed =
		City::alter_citizen_moods(&mut h.gs, niagara, 1, Citizen::CONTENT, Citizen::UNHAPPY);
	h.require(changed == 1, "One content citizen becomes unhappy");
	celebrate(h, "ends_with_an_unhappy_citizen", niagara);
}

fn test_civil_disorder(h: &mut Harness) {
	h.load_save("saves/iroquois_democracy_war_weary.SAV");
	let city = find_city(&h.gs, 3);
	h.require(
		city.is_some_and(|c| named(&h.gs, c, "Tenochtitlan")),
		"The unrest fixture has Tenochtitlan",
	);
	let city = city.unwrap();
	let unhappy = City::citizens_in_mood(&h.gs, city, Citizen::UNHAPPY);
	let disorder = |h: &mut Harness, name: &str, draw_seed: u32| {
		let before = h.gs.cities[city].status & City::CIVIL_DISORDER != 0;
		h.set_game_rng(draw_seed);
		h.set_crt_rng(SEED);
		City::handle_civil_disorder(&mut h.cx(), city);
		let r = Record::new()
			.add("before", before)
			.add(
				"after",
				h.gs.cities[city].status & City::CIVIL_DISORDER != 0,
			)
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check(name, r);
	};
	disorder(h, "unhappy_outnumber_happy", SEED);
	// 0x004bdff0 draws for damage only in ongoing disorder. This seed's
	// first draw in 100 is 61 (random_int), above this scenario's chance.
	h.require(
		h.gs.scenario.rules.riot_chance <= 61,
		"The ongoing disorder roll spares buildings",
	);
	disorder(h, "ongoing_disorder", 0x10000);
	// Positive content faces move unhappy citizens to content before the
	// upkeep checks disorder again (`civ3_game::city::city_yields`,
	// recompute_happiness).
	let changed =
		City::alter_citizen_moods(&mut h.gs, city, unhappy, Citizen::UNHAPPY, Citizen::CONTENT);
	h.require(changed == unhappy, "The unhappy citizens become content");
	disorder(h, "moods_recover", SEED);
}

fn test_disorder_damage(h: &mut Harness) {
	h.load_save("saves/benchmark_civ3complete.SAV");
	let niagara = find_city(&h.gs, 9);
	h.require(
		niagara.is_some_and(|c| named(&h.gs, c, "Niagara Falls")),
		"The rival's Niagara Falls exists",
	);
	let niagara = niagara.unwrap();
	let capital = find_city(&h.gs, h.gs.players[owner(&h.gs, niagara) as usize].capital);
	h.require(
		capital.is_some_and(|c| h.gs.cities[c].id != h.gs.cities[niagara].id),
		"The rival has a separate capital",
	);
	let capital = capital.unwrap();
	// A custom RULE record can set a 100 percent riot chance, the upper
	// bound set by biq::Rules::reset (0x005e7020).
	let rules = RuleEdits::new(h);
	rules.set(h, |gs| &mut gs.scenario.rules.riot_chance, 100);
	for city in [niagara, capital] {
		// Unhappiness can move happy citizens straight to unhappy
		// (`civ3_game::city::city_yields`, recompute_happiness, spread).
		let size = h.gs.cities[city].population.size;
		let changed =
			City::alter_citizen_moods(&mut h.gs, city, size, Citizen::HAPPY, Citizen::UNHAPPY);
		h.require(changed > 0, "The riot fixture's residents become unhappy");
		h.set_game_rng(SEED);
		City::handle_civil_disorder(&mut h.cx(), city);
		City::handle_we_love_king(&mut h.cx(), city);
		h.require(
			h.gs.cities[city].status & City::CIVIL_DISORDER != 0,
			"The city is in ongoing disorder",
		);
		let before: Vec<i32> = (0..h.gs.scenario.building_count)
			.filter(|&id| City::has_improvement(&h.gs, city, id, false))
			.collect();
		// 0x004bdff0 rolls for damage before excluding the capital. Only
		// non-capitals then draw building IDs and can lose an improvement.
		h.set_game_rng(0);
		h.set_crt_rng(SEED);
		City::handle_civil_disorder(&mut h.cx(), city);
		let lost: Vec<String> = before
			.iter()
			.filter(|&&id| !City::has_improvement(&h.gs, city, id, false))
			.map(i32::to_string)
			.collect();
		let lost = if lost.is_empty() {
			"none".to_owned()
		} else {
			lost.join(",")
		};
		let name = if h.gs.cities[city].id == h.gs.cities[capital].id {
			"capital_spared"
		} else {
			"ordinary_city_damage"
		};
		let r = Record::new()
			.add("city", city_name(&h.gs, city))
			.add("improvements_before", before.len() as u64)
			.add("lost", lost)
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check(name, r);
	}
	rules.restore(h);
}

fn test_city_disease(h: &mut Harness) {
	h.load_save("saves/benchmark_civ3complete.SAV");
	let city = find_city(&h.gs, 9);
	h.require(
		city.is_some_and(|c| {
			let city = &h.gs.cities[c];
			named(&h.gs, c, "Niagara Falls")
				&& city.owner != 1
				&& city.population.size >= 4
				&& city.diseased == 0
		}),
		"The saved rival city can lose three citizens",
	);
	let city = city.unwrap();
	City::ai_employ_citizens(&mut h.gs, city, false);
	let (cx, cy) = city_xy(&h.gs, city);
	let mut exposed = -1;
	let mut index = 0;
	while index <= 20 && exposed == -1 {
		let (x, y) = neighbor(&h.gs, cx, cy, index);
		index += 1;
		let gs = &*h.gs;
		if !gs.scenario.map.in_bounds(x, y) {
			continue;
		}
		let tile = &gs.tiles[tile_at(gs, x, y)];
		if !tile.is_water() && i32::from(tile.city_area) == gs.cities[city].id {
			exposed = tile.terrain_type();
		}
	}
	h.require(
		exposed >= 0 && exposed < h.gs.scenario.terrain_count,
		"The city is working a land tile with a terrain record",
	);
	// A scenario's TERR record supplies the flag and strength
	// (0x005e9300). Start with disease disabled on the whole map.
	let flags = RuleEdits::new(h);
	for id in 0..h.gs.scenario.terrain_count {
		let at = id as u32 as usize;
		let value = scenario::terrain(&h.gs, id).flags
			& !(TerrainInfo::CAUSES_DISEASE | TerrainInfo::DISEASE_CURED);
		flags.set(
			h,
			move |gs| &mut gs.scenario.terrains.as_mut().unwrap()[at].flags,
			value,
		);
	}
	let at = exposed as u32 as usize;
	let turn = |h: &mut Harness, name: &str, rng: u32| {
		let before = h.gs.cities[city].population.size;
		h.set_game_rng(rng);
		h.set_crt_rng(SEED);
		City::disease_check(&mut h.cx(), city);
		let c = &h.gs.cities[city];
		let r = Record::new()
			.add("population_lost", before - c.population.size)
			.add("diseased", c.diseased)
			.add("kind", c.disease_kind)
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check(name, r);
	};
	turn(h, "no_disease_terrain", 0);
	terrain_at(&mut h.gs, at).flags |= TerrainInfo::CAUSES_DISEASE | TerrainInfo::DISEASE_CURED;
	let strengths = RuleEdits::new(h);
	strengths.set(
		h,
		move |gs| &mut gs.scenario.terrains.as_mut().unwrap()[at].disease_strength,
		TerrainInfo::DEFAULT_DISEASE_STRENGTH,
	);
	h.require(
		Leader::has_tech(&h.gs, owner(&h.gs, city), 8),
		"The city has the cure read by 0x004b45a0",
	);
	turn(h, "technology_cures_terrain", 0);
	terrain_at(&mut h.gs, at).flags &= !TerrainInfo::DISEASE_CURED;
	terrain_at(&mut h.gs, at).disease_strength = 0;
	turn(h, "zero_strength", 0);
	terrain_at(&mut h.gs, at).disease_strength = TerrainInfo::DEFAULT_DISEASE_STRENGTH;
	turn(h, "exposed_roll_misses", 0x10000);
	// Zero hits the first exposure. On later turns population removal
	// takes the first draw (0x004ba230). The next draw in 128 is 1
	// from seed 66 and 83 from zero (0x0060bab0).
	turn(h, "onset_loses_citizen", 0);
	turn(h, "outbreak_persists", 66);
	turn(h, "outbreak_clears", 0);
	strengths.restore(h);
	flags.restore(h);
}

fn test_city_meltdown(h: &mut Harness) {
	let attempt = |h: &mut Harness, name: &str, disorder: bool, has_plant: bool, rng: u32| {
		h.load_save("saves/benchmark_civ3complete.SAV");
		let city = find_city(&h.gs, 9);
		h.require(
			city.is_some_and(|c| {
				let city = &h.gs.cities[c];
				named(&h.gs, c, "Niagara Falls")
					&& city.owner != 1
					&& city.population.size > 3
					&& city.status & City::CIVIL_DISORDER == 0
			}),
			"The rival city starts out of disorder",
		);
		let city = city.unwrap();
		let plant = building_named(&h.gs, "Nuclear Plant");
		h.require(plant >= 0, "The stock nuclear plant is available");
		// The City Form's debug B command adds improvements via
		// 0x0041f6d0. A negative happiness effect can change happy
		// citizens to unhappy before the civil disorder check.
		if has_plant {
			City::add_or_remove_improvement(&mut h.cx(), city, plant, 1, 1);
		}
		if disorder {
			let size = h.gs.cities[city].population.size;
			City::alter_citizen_moods(&mut h.gs, city, size, Citizen::HAPPY, Citizen::UNHAPPY);
			City::handle_civil_disorder(&mut h.cx(), city);
			h.require(
				h.gs.cities[city].status & City::CIVIL_DISORDER != 0,
				"The rival city enters civil disorder",
			);
		}
		let (cx, cy) = city_xy(&h.gs, city);
		let pollution = |gs: &GameState| {
			let mut mask = 0u32;
			for index in 1..=8 {
				let (x, y) = neighbor(gs, cx, cy, index);
				if !gs.scenario.map.in_bounds(x, y) {
					continue;
				}
				if gs.tiles[tile_at(gs, x, y)].has_pollution(0) {
					mask |= 1 << index;
				}
			}
			mask
		};
		let population = h.gs.cities[city].population.size;
		let events = h.gs.game.nuclear_events;
		let polluted = pollution(&h.gs);
		h.set_game_rng(rng);
		h.set_crt_rng(SEED);
		// The city upkeep routine reaches 0x004b4970 after considering
		// civil disorder. Its roll of 0 melts a plant and 61 spares it.
		City::meltdown_check(&mut h.cx(), city);
		let r = Record::new()
			.add(
				"population_lost",
				population - h.gs.cities[city].population.size,
			)
			.add("events", h.gs.game.nuclear_events - events)
			.hex("new_pollution", pollution(&h.gs) & !polluted)
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check(name, r);
	};
	attempt(h, "in_order", false, true, 0);
	attempt(h, "no_plant", true, false, 0);
	attempt(h, "roll_misses", true, true, 0x10000);
	attempt(h, "meltdown", true, true, 0);
}

fn test_unit_buildings(h: &mut Harness) {
	let cases = [
		("waiting_then_regular", false, false, false),
		("waiting_then_veteran", false, true, false),
		("ready_without_resource", true, true, false),
		("obsolete_manufacturer", false, true, true),
	];
	for (name, blocked, veteran, obsolete) in cases {
		h.load_save("saves/rome_multiplayer.SAV");
		let city = city_at(&h.gs, 29, 55);
		h.require(
			city.is_some_and(|c| named(&h.gs, c, "Madrid") && h.gs.cities[c].owner != 1),
			"Madrid is controlled by a rival",
		);
		let city = city.unwrap();
		let owner_id = owner(&h.gs, city);
		let factory = building_named(&h.gs, "Factory");
		let barracks = building_named(&h.gs, "Barracks");
		let gs = &*h.gs;
		let mut rifle = -1;
		for id in 0..gs.scenario.unit_type_count {
			if scenario::unit_type(gs, id).name.view() == b"Rifleman" {
				rifle = id;
			}
		}
		h.require(
			factory >= 0 && barracks >= 0 && rifle >= 0,
			"The stock buildings and unit exist",
		);
		// The BIQ's BLDG record (0x005dff40) accepts a unit type,
		// production frequency, required resources, and obsolete advance.
		let mut needed_resource = -1;
		if blocked {
			for id in 0..h.gs.scenario.resource_count {
				if City::has_resource(&mut h.gs, city, id) {
					continue;
				}
				needed_resource = id;
				break;
			}
			h.require(
				needed_resource >= 0,
				"Madrid lacks one of the scenario's resources",
			);
		}
		let mut obsolete_by = -1;
		if obsolete {
			for id in 0..h.gs.scenario.tech_count {
				if !Leader::has_tech(&h.gs, owner_id, id) {
					continue;
				}
				obsolete_by = id;
				break;
			}
			h.require(
				obsolete_by >= 0,
				"Madrid's owner has the obsoleting advance",
			);
		}
		let at = factory as u32 as usize;
		let flags = RuleEdits::new(h);
		let value = building_at(&mut h.gs, at).flags | Building::PRODUCES_UNIT;
		flags.set(h, move |gs| &mut building_at(gs, at).flags, value);
		let rules = RuleEdits::new(h);
		rules.set(h, move |gs| &mut building_at(gs, at).unit_produced, rifle);
		rules.set(h, move |gs| &mut building_at(gs, at).unit_frequency, 2);
		rules.set(
			h,
			move |gs| &mut building_at(gs, at).required_resources[0],
			needed_resource,
		);
		rules.set(
			h,
			move |gs| &mut building_at(gs, at).required_resources[1],
			-1,
		);
		rules.set(
			h,
			move |gs| &mut building_at(gs, at).obsolete_by,
			obsolete_by,
		);
		// The City Form's original B command calls 0x0041f6d0 so a
		// scenario can start with these improvements already present.
		City::add_or_remove_improvement(&mut h.cx(), city, factory, 1, 1);
		City::add_or_remove_improvement(&mut h.cx(), city, barracks, u32::from(veteran), 1);
		let timer = |gs: &GameState| gs.cities[city].timer_vector.items()[factory as usize];
		h.require(
			timer(&h.gs) == 0,
			"The new improving building's timer is zero",
		);
		let training = City::unit_experience(&mut h.gs, city, rifle);
		let existing: Vec<bool> = (0..=h.gs.unit_list.last)
			.map(|id| find_unit(&h.gs, id).is_some())
			.collect();
		h.set_game_rng(SEED);
		h.set_crt_rng(SEED);
		// Upkeep produces a unit on the second call only when the
		// building is current and Madrid has any needed resources.
		City::check_for_wonder_unit_production(&mut h.cx(), city);
		let first_timer = timer(&h.gs);
		let first_rng = h.game_rng();
		City::check_for_wonder_unit_production(&mut h.cx(), city);
		let (mut produced, mut experience) = (0, -1);
		let (cx, cy) = city_xy(&h.gs, city);
		for id in 0..=h.gs.unit_list.last {
			if (id as usize) < existing.len() && existing[id as usize] {
				continue;
			}
			let Some(unit) = find_unit(&h.gs, id) else {
				continue;
			};
			let u = &h.gs.units[unit];
			if u.owner != h.gs.players[owner_id as usize].id
				|| u.r#type != rifle
				|| u.x != cx
				|| u.y != cy
			{
				continue;
			}
			produced += 1;
			experience = u.experience;
		}
		let r = Record::new()
			.add("training", training)
			.add("first_timer", first_timer)
			.add("last_timer", timer(&h.gs))
			.add("produced", produced)
			.add("experience", experience)
			.hex("first_rng", first_rng)
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check(name, r);
		rules.restore(h);
		flags.restore(h);
	}
}

fn test_border_claims(h: &mut Harness) {
	h.load_save("saves/rome_borders_buildings.SAV");
	let veii = city_at(&h.gs, 50, 58);
	let washington = city_at(&h.gs, 48, 56);
	h.require(
		veii.is_some_and(|c| named(&h.gs, c, "Veii"))
			&& washington.is_some_and(|c| named(&h.gs, c, "Washington")),
		"The saved Veii and Washington occupy their original tiles",
	);
	let (veii, washington) = (veii.unwrap(), washington.unwrap());

	// territory_stronger_claim compares the cities' own culture before
	// consulting their founding dates and their owners' total culture.
	h.set_game_rng(SEED);
	let first = Civ3World::cultural_battle(&h.gs, Some(veii), Some(washington)).unwrap();
	let reversed = Civ3World::cultural_battle(&h.gs, Some(washington), Some(veii)).unwrap();
	let gs = &*h.gs;
	let r = Record::new()
		.add(
			"veii_culture",
			gs.cities[veii].culture[owner(gs, veii) as usize],
		)
		.add(
			"washington_culture",
			gs.cities[washington].culture[owner(gs, washington) as usize],
		)
		.add("winner", city_name(gs, first))
		.add("reversed", city_name(gs, reversed))
		.hex("rng", h.game_rng());
	h.check("rival_cities", r);

	let claimant = |h: &mut Harness, name: &str, x: i32, y: i32| {
		h.set_game_rng(SEED);
		let r = Record::new()
			.add("x", x)
			.add("y", y)
			.add("owner", Civ3World::owned_by_adjacent_city(&h.gs, x, y))
			.hex("rng", h.game_rng());
		h.check_in("territory_claimant_at", "0x005d4290", name, r);
	};
	let (vx, vy) = city_xy(&h.gs, veii);
	claimant(h, "veii_center", vx, vy);
	let (wx, wy) = city_xy(&h.gs, washington);
	claimant(h, "washington_center", wx, wy);

	// The fallback at 0x005d4290 scans the first nine offsets around
	// the queried tile. (48,58) borders both cities and holds neither.
	h.require(
		city_at(&h.gs, 48, 58).is_none(),
		"The shared neighbor has no city",
	);
	claimant(h, "shared_neighbor", 48, 58);
	claimant(h, "no_nearby_city", 0, 0);
}

fn test_culture_opinion(h: &mut Harness) {
	h.load_save("saves/rome_city_wonders.SAV");
	// City's citizens compare their owner's and their original nation's
	// culture (`civ3_game::city::citizens`, citizen_update_resistance).
	// Both can be zero before generating culture. In particular the 100:0
	// case reaches the original conversion of infinity at 0x004f8c50.
	for (name, mine, theirs) in [
		("both_zero", 0, 0),
		("no_rival_culture", 100, 0),
		("no_own_culture", 0, 100),
		("equal", 100, 100),
		("less", 20, 100),
		("more", 200, 100),
		("fraction", 199, 200),
	] {
		h.set_game_rng(SEED);
		let _receiver = civ3_base::symbols::globals::CULTURE_OPINION_RECEIVER;
		let result = opinion(&mut h.gs, mine, theirs);
		let r = Record::new()
			.add("opinion", result)
			.hex("rng", h.game_rng());
		h.check(name, r);
	}
}

fn test_growth_limit(h: &mut Harness) {
	h.load_save("saves/iroquois_growth_limit.SAV");
	let city = (0..=h.gs.city_list.last)
		.filter_map(|i| find_city(&h.gs, i))
		.find(|&c| named(&h.gs, c, "Pamplona"));
	h.require(city.is_some(), "Saved Pamplona exists");
	let city = city.unwrap();
	let required = City::requires_improvement_to_grow(&mut h.gs, city);
	h.require(required >= 0, "Pamplona has reached its Aqueduct limit");
	// City growth checks the report preference before showing the dialog
	// (`civ3_game::city::city_growth`, city_grow). This is the same setting
	// its dialog offers.
	h.gs.game.preferences |= 0x40_0000;
	h.set_game_rng(SEED);
	let initial_size = h.gs.cities[city].population.size;
	let initial_food = h.gs.cities[city].food;
	City::base_growth(&mut h.cx(), city);
	let c = &h.gs.cities[city];
	let r = Record::new()
		.add("initial_size", initial_size)
		.add("initial_food", initial_food)
		.add("needed", required)
		.add("size", c.population.size)
		.add("food", c.food)
		.hex("rng", h.game_rng());
	h.check("aqueduct_required", r);

	City::add_or_remove_improvement(&mut h.cx(), city, required, 1, 1);
	let lifted = City::requires_improvement_to_grow(&mut h.gs, city) == -1;
	h.require(lifted, "Aqueduct lifts the growth limit");
	h.set_game_rng(SEED);
	City::base_growth(&mut h.cx(), city);
	let c = &h.gs.cities[city];
	let r = Record::new()
		.add("size", c.population.size)
		.add("food", c.food)
		.hex("rng", h.game_rng());
	h.check("aqueduct_built", r);
}

fn test_city_costs(h: &mut Harness) {
	h.load_save("saves/rome_city_wonders.SAV");
	let mut count = 0;
	for i in 0..=h.gs.city_list.last {
		let Some(city) = find_city(&h.gs, i) else {
			continue;
		};
		let name = format!("city_{i}");
		h.set_game_rng(SEED);
		let population = City::population_pollution_probability(&mut h.gs, city);
		let buildings = City::building_pollution_probability(&mut h.gs, city);
		let r = Record::new()
			.add("size", h.gs.cities[city].population.size)
			.add("population_pollution", population)
			.add("building_pollution", buildings)
			.hex("rng", h.game_rng());
		h.check_in("city_pollution_from_population", "0x004b1a50", &name, r);
		// This is the AI city-turn caller's reason
		// (`civ3_game::ai::ai_city_slots`).
		h.set_game_rng(SEED);
		let citizens = City::hurry_cost_in_people(&mut h.gs, city, 0);
		let c = &h.gs.cities[city];
		let r = Record::new()
			.add("owner", c.owner)
			.add("order_type", c.order.r#type)
			.add("order_id", c.order.id)
			.add("citizens", citizens)
			.hex("rng", h.game_rng());
		h.check_in("city_hurry_citizens", "0x004b5190", &name, r);
		// The result for other cities is decided without a confirmation
		// dialog (`civ3_game::city::city_hurry`, city_can_hurry).
		if h.gs.cities[city].owner != 1 {
			h.set_game_rng(SEED);
			let can_hurry = City::check_hurry_production(&mut h.cx(), city, 0);
			let r = Record::new()
				.add("can_hurry", can_hurry)
				.hex("rng", h.game_rng());
			h.check_in("city_can_hurry", "0x004b5290", &name, r);
		}
		// This recalculates the per-turn contribution of the saved city's
		// wonders and other buildings (`civ3_game::city::city_culture`).
		h.set_game_rng(SEED);
		City::recompute_culture(&mut h.gs, city);
		let r = Record::new()
			.add("culture_income", h.gs.cities[city].culture_income)
			.hex("rng", h.game_rng());
		h.check_in("city_recompute_culture_income", "0x004b0b70", &name, r);
		count += 1;
	}
	h.require(count > 0, "Saved cities present");
}

fn test_yields_and_moods(h: &mut Harness) {
	h.load_save("saves/iroquois_growth_limit.SAV");
	let mut checked = 0;
	for id in 0..=h.gs.city_list.last {
		let Some(city) = find_city(&h.gs, id) else {
			continue;
		};
		if h.gs.cities[city].owner != 1 {
			continue;
		}
		h.set_game_rng(SEED);
		City::city_yield(&mut h.gs, city);
		// Both yields and citizen moods decide the city's next turn
		// (`civ3_game::city::city_yields`,
		// city_yield).
		let gs = &*h.gs;
		let happy = City::citizens_in_mood(gs, city, Citizen::HAPPY);
		let content = City::citizens_in_mood(gs, city, Citizen::CONTENT);
		let unhappy = City::citizens_in_mood(gs, city, Citizen::UNHAPPY);
		let name = format!("city_{id}");
		let y = &gs.cities[city].yields;
		let r = Record::new()
			.add("food", y[City::FOOD_SURPLUS as usize])
			.add("shields", y[City::SHIELDS_NET as usize])
			.add("tax", y[City::TAX as usize])
			.add("science", y[City::SCIENCE as usize])
			.add("luxury", y[City::LUXURY as usize])
			.add("happy", happy)
			.add("content", content)
			.add("unhappy", unhappy)
			.hex("rng", h.game_rng());
		h.check(&name, r);
		// The shield and commerce routines hand the gross tile yield
		// to city_calculate_corruption_and_waste with their own reduction flags.
		h.set_game_rng(SEED);
		let commerce = h.gs.cities[city].tile_yields[2];
		let normal = City::calculate_corruption_and_waste(&mut h.gs, city, commerce, false);
		let reduced = City::calculate_corruption_and_waste(&mut h.gs, city, commerce, true);
		let r = Record::new()
			.add("gross", commerce)
			.add("normal", normal)
			.add("reduced", reduced)
			.hex("rng", h.game_rng());
		h.check_in(
			"city_calculate_corruption_and_waste",
			"0x004b1190",
			&name,
			r,
		);
		checked += 1;
	}
	h.require(checked > 1, "The fixture contains several Iroquois cities");
}

#[derive(Clone, Copy, Default)]
struct Area {
	land: i32,
	polluted: i32,
	polluted_x: i32,
	polluted_y: i32,
}

fn test_pollution_placement(h: &mut Harness) {
	h.load_save("saves/benchmark_civ3complete.SAV");
	let worked_area = |gs: &GameState, city: CityRef| {
		let mut result = Area {
			polluted_x: -1,
			polluted_y: -1,
			..Area::default()
		};
		let (cx, cy) = city_xy(gs, city);
		for n in 1..=20 {
			let (x, y) = neighbor(gs, cx, cy, n);
			if !gs.scenario.map.in_bounds(x, y) {
				continue;
			}
			let tile = &gs.tiles[tile_at(gs, x, y)];
			if tile.is_water() {
				continue;
			}
			if i32::from(tile.city_area) == gs.cities[city].id {
				result.land += 1;
			}
			// Setting pollution stops the citizen from working this tile
			// and reassigns citizens (`civ3_game::map::tile_methods`,
			// tile_set_flags).
			if tile.has_pollution(0) {
				result.polluted += 1;
				result.polluted_x = x;
				result.polluted_y = y;
			}
		}
		result
	};
	for id in 0..=h.gs.city_list.last {
		let Some(city) = find_city(&h.gs, id) else {
			continue;
		};
		if h.gs.cities[city].owner <= 1 {
			continue;
		}
		let chance = City::total_pollution_probability(&h.gs, city);
		// city_spawn_pollution uses one draw in 100 and only draws a tile
		// on a hit. random_int gives 61 from 0x10000 and 0 from zero.
		if chance <= 0 || chance > 61 {
			continue;
		}
		// City upkeep assigns citizens before rolling pollution. This
		// gives its worked tiles the city ID that the original checks.
		City::ai_employ_citizens(&mut h.gs, city, false);
		let before = worked_area(&h.gs, city);
		if before.land == 0 || before.polluted != 0 {
			continue;
		}
		for (name, s) in [("roll_misses", 0x10000u32), ("roll_hits", 0)] {
			h.set_game_rng(s);
			City::pollution_check(&mut h.cx(), city);
			let after = worked_area(&h.gs, city);
			let r = Record::new()
				.add("population", h.gs.cities[city].population.size)
				.add("chance", chance)
				.add("polluted_tiles", after.polluted)
				.add("x", after.polluted_x)
				.add("y", after.polluted_y)
				.hex("rng", h.game_rng());
			h.check(name, r);
			// The automated worker checks this city slot before looking
			// for a tile to clean (city_ai_has_polluted_tile, 0x00435340).
			let needs_cleanup = City::ai_is_polluted(&mut h.gs, city);
			let r = Record::new()
				.add("needs_cleanup", needs_cleanup)
				.hex("rng", h.game_rng());
			h.check_in("city_ai_has_polluted_tile", "0x00435340", name, r);
		}
		return;
	}
	h.require(
		false,
		"A saved rival city can spawn its first pollution tile",
	);
}

fn test_citizen_nationality(h: &mut Harness) {
	h.load_save("saves/rome_city_fate.SAV");
	let (mut all_nationals, mut all_foreign) = (false, false);
	for id in 0..=h.gs.city_list.last {
		let Some(city) = find_city(&h.gs, id) else {
			continue;
		};
		let gs = &*h.gs;
		let race = gs.players[owner(gs, city) as usize].race;
		let nationals = City::count_citizens_of_race(gs, city, race);
		let population = gs.cities[city].population.size;
		let only_nationals = nationals == population && !all_nationals;
		let only_foreign = nationals == 0 && !all_foreign;
		if population < 1 || (!only_nationals && !only_foreign) {
			continue;
		}
		h.set_game_rng(SEED);
		// The original uses the actual citizen list and compares its
		// citizens' races to the current owner's race
		// (`civ3_game::city::citizens`).
		let share = City::nationals_share(&mut h.gs, city);
		let r = Record::new()
			.add("population", population)
			.add("share_bits", share.to_bits())
			.hex("rng", h.game_rng());
		h.check(
			if only_nationals {
				"all_nationals"
			} else {
				"all_foreign"
			},
			r,
		);
		if only_foreign {
			// A captured city's next natural growth adds a citizen of its
			// current owner (`civ3_game::city::city_growth`, city_grow).
			City::add_population(&mut h.gs, city, 1, -1);
			h.set_game_rng(SEED);
			let mixed = City::nationals_share(&mut h.gs, city);
			let r = Record::new()
				.add("population", h.gs.cities[city].population.size)
				.add("share_bits", mixed.to_bits())
				.hex("rng", h.game_rng());
			h.check("grow_one_national", r);
		}
		all_nationals |= only_nationals;
		all_foreign |= only_foreign;
		if all_nationals && all_foreign {
			break;
		}
	}
	h.require(
		all_nationals && all_foreign,
		"The save contains both native and transferred cities",
	);
}

fn test_production_estimates(h: &mut Harness) {
	h.load_save("saves/rome_city_fate.SAV");
	let (mut improvement, mut unit, mut no_output) = (false, false, false);
	for id in 0..=h.gs.city_list.last {
		let Some(city) = find_city(&h.gs, id) else {
			continue;
		};
		let c = &h.gs.cities[city];
		let (r#type, order) = (c.order.r#type, c.order.id);
		if r#type != City::IMPROVEMENT && r#type != City::UNIT {
			continue;
		}
		let shields = c.yields[City::SHIELDS_NET as usize];
		let name;
		if shields <= 0 && !no_output {
			name = "no_shield_income";
			no_output = true;
		} else if shields > 0 && c.shields > 0 && r#type == City::IMPROVEMENT && !improvement {
			name = "improvement_with_stored_shields";
			improvement = true;
		} else if shields > 0 && c.shields > 0 && r#type == City::UNIT && !unit {
			name = "unit_with_stored_shields";
			unit = true;
		} else {
			continue;
		}
		// The production picker asks for dates out of the same order both
		// with and without saved progress
		// (`civ3_game::city::city_production`).
		h.set_game_rng(SEED);
		let full = City::turns_to_build(&mut h.gs, city, r#type, order, false);
		let remaining = City::turns_to_build(&mut h.gs, city, r#type, order, true);
		let r = Record::new()
			.add("rate", shields)
			.add("stored", h.gs.cities[city].shields)
			.add("full", full)
			.add("remaining", remaining)
			.hex("rng", h.game_rng());
		h.check(name, r);
	}
	h.require(
		improvement && unit,
		"Saved cities have started improvements and units",
	);
}

fn test_draft(h: &mut Harness) {
	h.load_save("saves/xerxes_espionage.SAV");
	let (mut eligible, mut ineligible) = (None, None);
	for id in 0..=h.gs.city_list.last {
		let Some(city) = find_city(&h.gs, id) else {
			continue;
		};
		if h.gs.cities[city].owner != 1 {
			continue;
		}
		h.set_game_rng(SEED);
		if City::can_draft_citizen(&mut h.gs, city, None) {
			if eligible.is_none() {
				eligible = Some(city);
			}
		} else if ineligible.is_none() {
			ineligible = Some(city);
		}
		if eligible.is_some() && ineligible.is_some() {
			break;
		}
	}
	h.require(
		eligible.is_some() && ineligible.is_some(),
		"The save has cities on both sides of draft eligibility",
	);
	let (eligible, ineligible) = (eligible.unwrap(), ineligible.unwrap());
	h.set_game_rng(SEED);
	let rejected = City::draft_citizen(&mut h.cx(), ineligible);
	let c = &h.gs.cities[ineligible];
	let r = Record::new()
		.add("drafted", rejected)
		.add("size", c.population.size)
		.add("draft_count", c.draft_count)
		.hex("rng", h.game_rng());
	h.check_in("city_draft", "0x004b4f70", "ineligible_city", r);

	// The cityscreen replay drafts from this save. city_draft creates
	// an experience-zero unit before consuming a citizen of the city
	// owner's race and adding draft unhappiness (0x004b4f70).
	h.set_game_rng(SEED);
	let units = &h.gs.unit_list;
	let next_id = if units.free_count > 0 {
		units.free_head
	} else {
		units.last + 1
	};
	let c = &h.gs.cities[eligible];
	let before_size = c.population.size;
	let (before_drafts, before_unhappy) = (c.draft_count, c.draft_unhappy_turns);
	let drafted = City::draft_citizen(&mut h.cx(), eligible);
	let conscript = find_unit(&h.gs, next_id);
	h.require(
		drafted && conscript.is_some(),
		"The eligible city creates a conscript",
	);
	let conscript = conscript.unwrap();
	let (u, c) = (&h.gs.units[conscript], &h.gs.cities[eligible]);
	let r = Record::new()
		.add("unit_type", u.r#type)
		.add("experience", u.experience)
		.add("in_city", u.x == i32::from(c.x) && u.y == i32::from(c.y))
		.add("population_change", c.population.size - before_size)
		.add("draft_change", c.draft_count - before_drafts)
		.add("unhappy_change", c.draft_unhappy_turns - before_unhappy)
		.hex("rng", h.game_rng());
	h.check_in("city_draft", "0x004b4f70", "eligible_city", r);
	let eligible_now = City::can_draft_citizen(&mut h.gs, eligible, None);
	let r = Record::new()
		.add("eligible", eligible_now)
		.add("draft_count", h.gs.cities[eligible].draft_count)
		.hex("rng", h.game_rng());
	h.check("after_draft", r);
}

fn test_hurry_price(h: &mut Harness) {
	h.load_save("saves/xerxes_espionage.SAV");
	let (mut human, mut rival) = (false, false);
	for id in 0..=h.gs.city_list.last {
		let Some(city) = find_city(&h.gs, id) else {
			continue;
		};
		if h.gs.cities[city].owner == 0 {
			continue;
		}
		let person = h.gs.game.human_players & (1u32 << h.gs.cities[city].owner) != 0;
		if if person { human } else { rival } {
			continue;
		}
		// City pay-hurry computes four gold per remaining shield. The AI
		// discounts that cost by the rush reason (0x004b50a0, 0x004b5ca0).
		h.set_game_rng(SEED);
		let early = City::ai_hurry_cost(&mut h.gs, city, 24, 0, 1);
		let cheap = City::ai_hurry_cost(&mut h.gs, city, 24, 0, 2);
		let high = City::ai_hurry_cost(&mut h.gs, city, 24, 0, 5);
		let one = City::ai_hurry_cost(&mut h.gs, city, 1, 1, 2);
		let r = Record::new()
			.add("reason_1_gold", early)
			.add("reason_2_gold", cheap)
			.add("reason_5_gold", high)
			.add("single_citizen", one)
			.hex("rng", h.game_rng());
		h.check(if person { "human" } else { "ai" }, r);
		human |= person;
		rival |= !person;
		if human && rival {
			break;
		}
	}
	h.require(human && rival, "Saved cities have both human and AI owners");
}

fn test_hurry_payments(h: &mut Harness) {
	let cases = [
		(
			"government_forbids_hurry",
			GovernmentType::NO_HURRYING,
			1000,
			false,
		),
		("paid_hurry_treasury_empty", GovernmentType::PAID, 0, false),
		("paid_hurry_spends_gold", GovernmentType::PAID, 1000, false),
		(
			"forced_labor_spends_population",
			GovernmentType::FORCED_LABOR,
			1000,
			false,
		),
		(
			"disordered_city_cannot_hurry",
			GovernmentType::FORCED_LABOR,
			1000,
			true,
		),
	];
	for (name, method, treasury, disorder) in cases {
		h.load_save("saves/benchmark_civ3complete.SAV");
		let city = find_city(&h.gs, 9);
		h.require(
			city.is_some_and(|c| {
				let city = &h.gs.cities[c];
				named(&h.gs, c, "Niagara Falls")
					&& city.population.size >= 4
					&& h.gs.game.human_players & (1u32 << city.owner) == 0
					&& city.status & City::CIVIL_DISORDER == 0
			}),
			"The saved AI city is large enough and starts out of disorder",
		);
		let city = city.unwrap();
		let owner_id = owner(&h.gs, city);
		let government = h.gs.players[owner_id as usize].government as u32 as usize;
		// The GOVT record allows all three settings (0x005e3e80).
		let rules = RuleEdits::new(h);
		rules.set(
			h,
			move |gs| &mut gs.scenario.governments.as_mut().unwrap()[government].hurrying,
			method,
		);
		let mut order = -1;
		for id in 0..h.gs.scenario.unit_type_count {
			let t = scenario::unit_type(&h.gs, id);
			if t.population_cost != 0 || t.defence < 1 || t.unit_class != UnitPrototype::LAND {
				continue;
			}
			if !City::can_build_unit(&mut h.gs, city, id, true, false) {
				continue;
			}
			if Leader::unit_cost(&mut h.gs, owner_id, id, false) < 2 {
				continue;
			}
			order = id;
			break;
		}
		h.require(order >= 0, "The city has a buildable ordinary defender");
		City::set_production(&mut h.cx(), city, City::UNIT, order, 0);
		let cost = City::order_cost(&mut h.gs, city);
		// A city's stored production can reach one shield short of the
		// order. A deal can spend the owner's last gold (0x004c2350).
		City::set_shields(&mut h.gs, city, cost - 1);
		h.gs.players[owner_id as usize].set_treasury(treasury);
		if disorder {
			let size = h.gs.cities[city].population.size;
			City::alter_citizen_moods(&mut h.gs, city, size, Citizen::HAPPY, Citizen::UNHAPPY);
			City::handle_civil_disorder(&mut h.cx(), city);
			h.require(
				h.gs.cities[city].status & City::CIVIL_DISORDER != 0,
				"The city enters civil disorder",
			);
		}
		let population = h.gs.cities[city].population.size;
		let penalty = h.gs.cities[city].rush_unhappy_turns;
		h.set_game_rng(0x7fed_cba9);
		h.set_crt_rng(0x7fed_cba9);
		// The AI city-turn path uses the same check and payment as
		// city_hurry (0x004b6010), with no screen-player confirmation.
		let allowed = City::check_hurry_production(&mut h.cx(), city, 0);
		City::hurry_production(&mut h.cx(), city, 0);
		let (c, p) = (&h.gs.cities[city], &h.gs.players[owner_id as usize]);
		let r = Record::new()
			.add("eligible", allowed)
			.add("shields_left", cost - c.shields)
			.add("gold_spent", treasury - (p.gold_key + p.gold_rest))
			.add("citizens_spent", population - c.population.size)
			.add("unhappy_turns", c.rush_unhappy_turns - penalty)
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check(name, r);
		rules.restore(h);
	}
}

fn test_culture_flip(h: &mut Harness) {
	for (name, s, grace) in [
		("protected_after_capture", 0u32, 1),
		("roll_misses", 0x10000, 0),
		("roll_transfers", 0, 0),
	] {
		h.load_save("saves/rome_city_fate.SAV");
		let city = (0..=h.gs.city_list.last)
			.filter_map(|id| find_city(&h.gs, id))
			.find(|&c| named(&h.gs, c, "Antium"));
		h.require(
			city.is_some_and(|c| h.gs.cities[c].owner > 1 && h.gs.cities[c].flip_grace == 0),
			"The saved Antium has lost its conversion grace",
		);
		let city = city.unwrap();
		let owner_id = owner(&h.gs, city);
		for id in 2..Leader::COUNT as i32 {
			if id != owner_id && h.gs.game.active_players & (1 << id) != 0 {
				h.ui.set_screen_player(id);
				break;
			}
		}
		let screen = h.ui.screen_player();
		h.require(
			screen != 1 && screen != owner_id,
			"The visible player is neither party to Antium's conversion",
		);
		// A city taken by force receives one protected turn (0x00563410).
		// Antium's Roman citizens give Rome a claim after grace expires.
		City::set_flip_grace(&mut h.gs, city, grace);
		h.set_game_rng(s);
		let converted = City::conversion_check(&mut h.cx(), city);
		let c = &h.gs.cities[city];
		let r = Record::new()
			.add("converted", converted)
			.add("owner", c.owner)
			.add("grace", c.flip_grace)
			.hex("rng", h.game_rng());
		h.check(name, r);
	}
}

fn test_production_completion(h: &mut Harness) {
	for (name, kind, finish) in [
		("unit_in_progress", City::UNIT, false),
		("unit_completed", City::UNIT, true),
		("improvement_completed", City::IMPROVEMENT, true),
	] {
		h.load_save(if kind == City::UNIT {
			"saves/benchmark_civ3complete.SAV"
		} else {
			"saves/rome_borders_buildings.SAV"
		});
		let city = find_city(&h.gs, 2);
		h.require(city.is_some(), "The saved rival city is present");
		let city = city.unwrap();
		let owner_id = owner(&h.gs, city);
		let rate = h.gs.cities[city].yields[City::SHIELDS_NET as usize];
		let mut order = -1;
		if kind == City::UNIT {
			for id in 0..h.gs.scenario.unit_type_count {
				let t = scenario::unit_type(&h.gs, id);
				if t.population_cost != 0 || t.defence < 1 || t.unit_class != UnitPrototype::LAND {
					continue;
				}
				if !City::can_build_unit(&mut h.gs, city, id, true, false) {
					continue;
				}
				if Leader::unit_cost(&mut h.gs, owner_id, id, false) <= rate {
					continue;
				}
				order = id;
				break;
			}
		} else {
			for id in 0..h.gs.scenario.building_count {
				let b = scenario::building(&h.gs, id);
				if b.characteristics & (Building::WONDER | Building::SMALL_WONDER) != 0 {
					continue;
				}
				if b.spaceship_part >= 0 || City::has_improvement(&h.gs, city, id, true) {
					continue;
				}
				if !City::can_build_improvement(&mut h.gs, city, id, true) {
					continue;
				}
				order = id;
				break;
			}
		}
		h.require(order >= 0, &format!("Buildable order for {name}"));
		City::set_production(&mut h.cx(), city, kind, order, 0);
		let cost = City::order_cost(&mut h.gs, city);
		h.require(
			rate > 0 && cost > rate,
			"A single turn's shields leave the order in progress",
		);
		// city_do_production adds net shields before attempting to finish
		// the current order (0x004b9950). Start one turn short or empty.
		City::set_shields(&mut h.gs, city, if finish { cost - rate } else { 0 });
		let unit = kind == City::UNIT;
		let counts = |gs: &GameState| {
			i32::from(
				gs.players[owner_id as usize]
					.unit_type_counts
					.as_ref()
					.unwrap()[order as usize],
			)
		};
		let before = if unit { counts(&h.gs) } else { 0 };
		h.set_game_rng(SEED);
		h.set_crt_rng(SEED);
		City::base_production(&mut h.cx(), city);
		let completed = if unit {
			counts(&h.gs) - before
		} else {
			i32::from(City::has_improvement(&h.gs, city, order, true))
		};
		let c = &h.gs.cities[city];
		let r = Record::new()
			.add("order", order)
			.add("rate", rate)
			.add("cost", cost)
			.add("completed", completed)
			.add("shields", c.shields)
			.add("next_type", c.order.r#type)
			.add("next_order", c.order.id)
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check(name, r);
	}
}

fn test_recycling_sale(h: &mut Harness) {
	for nearly_complete in [false, true] {
		h.load_save("saves/rome_multiplayer.SAV");
		let city = city_at(&h.gs, 50, 58);
		h.require(
			city.is_some_and(|c| {
				named(&h.gs, c, "Veii") && h.gs.cities[c].order.r#type == City::UNIT
			}),
			"Veii is producing a unit",
		);
		let city = city.unwrap();
		let gs = &*h.gs;
		let temple = (0..gs.scenario.building_count)
			.find(|&id| scenario::building(gs, id).name.view() == b"Temple")
			.unwrap_or(-1);
		h.require(
			temple >= 0 && City::has_unprotected_improvement(&h.gs, city, temple),
			"Veii's Temple can be sold",
		);
		let order_cost = City::order_cost(&mut h.gs, city);
		let sale_shields = City::improvement_shields(&mut h.gs, city, temple);
		h.require(
			sale_shields > 1 && order_cost > sale_shields,
			"The sale adds shields to this order",
		);
		let owner_id = owner(&h.gs, city) as usize;
		let gold = |gs: &GameState| gs.players[owner_id].gold_key + gs.players[owner_id].gold_rest;
		let before_gold = gold(&h.gs);
		let before_status = h.gs.cities[city].status;
		// The original sale adds production up to the current order's
		// cost and marks the sale when it adds shields (0x004b3400).
		let before_shields = if nearly_complete { order_cost - 1 } else { 0 };
		City::set_shields(&mut h.gs, city, before_shields);
		h.set_game_rng(SEED);
		City::sell_improvement(&mut h.cx(), city, temple, 1);
		let c = &h.gs.cities[city];
		let r = Record::new()
			.add("order_cost", order_cost)
			.add("sale_shields", sale_shields)
			.add("before_shields", before_shields)
			.add("after_shields", c.shields)
			.add("gold_gain", gold(&h.gs) - before_gold)
			.hex("before_status", before_status)
			.hex("after_status", c.status)
			.add(
				"temple_remaining",
				City::has_improvement(&h.gs, city, temple, false),
			)
			.hex("rng", h.game_rng());
		h.check(
			if nearly_complete {
				"caps_sale_at_order_cost"
			} else {
				"recycles_into_current_order"
			},
			r,
		);
	}
}

fn test_wonder_golden_age(h: &mut Harness) {
	h.load_save("saves/rome_golden_ages.SAV");
	let romans = h.ui.screen_player();
	let rome = find_city(&h.gs, h.gs.players[romans as usize].capital);
	let washington = find_city(&h.gs, h.gs.players[5].capital);
	h.require(
		rome.is_some_and(|c| named(&h.gs, c, "Rome"))
			&& washington.is_some_and(|c| named(&h.gs, c, "Washington"))
			&& h.gs.players[5].golden_age_end == -1,
		"The saved Americans have never had a golden age",
	);
	let (rome, washington) = (rome.unwrap(), washington.unwrap());

	let wonder_id = |gs: &GameState, name: &str| {
		(0..gs.scenario.building_count)
			.find(|&b| {
				let building = scenario::building(gs, b);
				building.characteristics & Building::WONDER != 0
					&& building.name.view() == name.as_bytes()
			})
			.unwrap_or(-1)
	};
	let colossus = wonder_id(&h.gs, "The Colossus");
	let pyramids = wonder_id(&h.gs, "The Pyramids");
	let lighthouse = wonder_id(&h.gs, "The Great Lighthouse");
	let game = &h.gs.game;
	h.require(
		colossus >= 0
			&& pyramids >= 0
			&& lighthouse >= 0
			&& game.wonder_location(colossus) == h.gs.cities[rome].id
			&& game.wonder_location(pyramids) == -1
			&& game.wonder_location(lighthouse) == -1,
		"Rome owns the Colossus, and both American wonders are unbuilt",
	);

	h.set_game_rng(0x1357_9bdf);
	h.set_crt_rng(0x1357_9bdf);
	let wonder_name = |gs: &GameState, b: i32| {
		String::from_utf8_lossy(scenario::building(gs, b).name.view()).into_owned()
	};
	// The debug city screen adds a wonder quietly at 0x0041fd06.
	// The add checks the builder's age at 0x004ad607.
	// 0x0055c9a0 checks ownership before counting a wonder's traits.
	City::add_or_remove_improvement(&mut h.cx(), washington, pyramids, 1, 1);
	let r = Record::new()
		.add("american_wonder", wonder_name(&h.gs, pyramids))
		.add("age_ends", h.gs.players[5].golden_age_end)
		.hex("rng", h.game_rng())
		.hex("crt_rng", h.crt_rng());
	h.check("rival_wonder_does_not_complete_traits", r);

	City::add_or_remove_improvement(&mut h.cx(), washington, lighthouse, 1, 1);
	let r = Record::new()
		.add("american_wonder", wonder_name(&h.gs, lighthouse))
		.add("turn", h.gs.game.turn)
		.add("age_ends", h.gs.players[5].golden_age_end)
		.hex("rng", h.game_rng())
		.hex("crt_rng", h.crt_rng());
	h.check("owned_wonders_complete_traits", r);

	// 0x0055c9a0 returns before appending another golden-age replay event
	// if the player has already begun an age.
	let replay_size = ReplaySystem::total_data_size(&mut h.gs) as i32;
	Leader::wonder_golden_age(&mut h.cx(), 5);
	let unchanged = ReplaySystem::total_data_size(&mut h.gs) as i32 == replay_size;
	let r = Record::new()
		.add("age_ends", h.gs.players[5].golden_age_end)
		.add("replay_unchanged", unchanged)
		.hex("rng", h.game_rng())
		.hex("crt_rng", h.crt_rng());
	h.check("active_age_keeps_its_end", r);
}

pub const TESTS: &[TestEntry] = &[
	rule_test!(
		"city",
		"city_sell_improvement",
		"0x004b3400",
		test_recycling_sale
	),
	rule_test!(
		"city",
		"city_do_production",
		"0x004b9950",
		test_production_completion
	),
	rule_test!(
		"city",
		"territory_stronger_claim",
		"0x005d3850",
		test_border_claims
	),
	rule_test!("city", "city_celebration", "0x004be440", test_celebration),
	rule_test!("city", "city_disorder", "0x004bdff0", test_civil_disorder),
	rule_test!("city", "city_disorder", "0x004bdff0", test_disorder_damage),
	rule_test!("city", "city_culture_flip", "0x004b28d0", test_culture_flip),
	rule_test!("city", "city_can_draft", "0x004b4dd0", test_draft),
	rule_test!("city", "city_hurry_price", "0x004b50a0", test_hurry_price),
	rule_test!("city", "city_hurry", "0x004b6010", test_hurry_payments),
	rule_test!(
		"city",
		"city_nationals_share",
		"0x004bb340",
		test_citizen_nationality
	),
	rule_test!(
		"city",
		"city_turns_to_build",
		"0x004bfd40",
		test_production_estimates
	),
	rule_test!(
		"city",
		"city_spawn_pollution",
		"0x004b2f80",
		test_pollution_placement
	),
	rule_test!(
		"city",
		"city_recompute_yields_and_happiness",
		"0x004b0e80",
		test_yields_and_moods
	),
	rule_test!(
		"city",
		"culture_opinion",
		"0x004f8c50",
		test_culture_opinion
	),
	rule_test!("city", "city_grow", "0x004b2030", test_growth_limit),
	rule_test!(
		"city",
		"city_pollution_from_population",
		"0x004b1a50",
		test_city_costs
	),
	rule_test!("city", "city_disease", "0x004b45a0", test_city_disease),
	rule_test!("city", "city_meltdown", "0x004b4970", test_city_meltdown),
	rule_test!(
		"city",
		"city_produce_units",
		"0x004be730",
		test_unit_buildings
	),
	rule_test!(
		"city",
		"player_wonder_golden_age",
		"0x0055c9a0",
		test_wonder_golden_age
	),
];
