//! The AI's city choices: garrisons, workers' tiles and jobs, production,
//! rushes, wonders and power plants.

use civ3_game::biq::building::Building;
use civ3_game::biq::government::GovernmentType;
use civ3_game::biq::worker_job::TerraformImprovement;
use civ3_game::city::{City, CityOrder};
use civ3_game::map::map::city_at;
use civ3_game::map::occupancy::count_units_at;
use civ3_game::path_manager::PathManager;
use civ3_game::player::Leader;
use civ3_game::state::map::tile_at;
use civ3_game::state::{GameState, find_city, find_unit, scenario};
use civ3_game::unit::Unit;

use super::{SEED, building_named, city_name, city_xy, gold, named, owner, type_named};
use crate::harness::{Harness, Record};

pub fn test_garrison(h: &mut Harness) {
	h.load_save("saves/rome_city_wonders.SAV");
	let washington = city_at(&h.gs, 48, 56);
	h.require(
		washington.is_some_and(|c| named(&h.gs, c, "Washington") && owner(&h.gs, c) == 5),
		"Washington belongs to the saved AI",
	);
	let washington = washington.unwrap();
	let america = owner(&h.gs, washington);
	h.require(
		h.gs.players[america as usize].at_war[1] == 0,
		"The two capitals' rulers are at peace",
	);
	let (wx, wy) = city_xy(&h.gs, washington);
	let count = |gs: &mut GameState| count_units_at(gs, wx, wy, 3, 1, -1, -1);
	let defender_type = (0..h.gs.scenario.unit_type_count).find(|&i| {
		let t = scenario::unit_type(&h.gs, i);
		t.name.view() == b"Infantry" && t.ai_strategies & 2 != 0
	});
	h.require(
		defender_type.is_some(),
		"The saved rules contain defensive Infantry",
	);
	let defender_type = defender_type.unwrap();
	let wanted = City::ai_min_defenders(&mut h.gs, washington);
	let present = count(&mut h.gs);
	h.require(
		wanted > 2 && present < wanted - 1,
		"Washington has room to build to the peacetime garrison threshold",
	);

	// City production reads the shortfall at 0x0042bd50. The fleet
	// uses 0x00435260 to decide whether to leave its harbour guarded.
	let check = |h: &mut Harness, name: &str| {
		h.set_game_rng(SEED);
		h.set_crt_rng(SEED);
		let any = City::defenders_short(&mut h.gs, washington, -1);
		let strong = City::defenders_short(&mut h.gs, washington, defender_type);
		let enough = City::ai_safe_for_aircraft(&mut h.gs, washington);
		let present = count(&mut h.gs);
		let wanted = City::ai_min_defenders(&mut h.gs, washington);
		let r = Record::new()
			.add("at_war", h.gs.players[america as usize].at_war[1])
			.add("present", present)
			.add("wanted", wanted)
			.add("short_any", any)
			.add("short_inf", strong)
			.add("enough", enough)
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check(name, r);
	};
	let add = |h: &mut Harness, owner_id: i32, x: i32, y: i32| {
		let unit = Leader::spawn_unit(&mut h.cx(), owner_id, defender_type, x, y, -1, -1, 1, 0, -1);
		h.require(
			unit.is_some(),
			"The debug creator at 0x004e6cb0 can add Infantry in the saved world",
		);
	};
	check(h, "peacetime_short");
	for _ in count(&mut h.gs)..wanted - 1 {
		add(h, america, wx, wy);
	}
	let present = count(&mut h.gs);
	h.require(
		present == wanted - 1,
		"The garrison has one less than the requested wartime number",
	);
	check(h, "peacetime_one_fewer");
	Leader::declare_war(&mut h.cx(), 1, 5, 0);
	add(h, 1, 46, 54);
	let mut found = 0;
	let near = Leader::ai_check_for_enemy(
		&mut h.gs, america, wx as u32, wy as u32, true, true, false, false, false, 0x31, &mut found,
	);
	h.require(
		h.gs.players[america as usize].at_war[1] != 0 && near != 0,
		"A visible enemy is in range of the wartime garrison check",
	);
	check(h, "war_with_same_garrison");
	add(h, america, wx, wy);
	let present = count(&mut h.gs);
	h.require(
		present == wanted,
		"The added Infantry brings the garrison to its threshold",
	);
	check(h, "war_at_threshold");
}

pub fn test_worker_choices(h: &mut Harness) {
	h.load_save("saves/rome_worker_jobs.SAV");
	let worker = (0..=h.gs.unit_list.last)
		.filter_map(|id| find_unit(&h.gs, id))
		.find(|&u| h.gs.units[u].owner == 1 && super::unit_named(&h.gs, u, "Worker"));
	h.require(worker.is_some(), "Roman worker in the worker jobs save");
	let worker = worker.unwrap();
	let mut choices = 0;
	for id in 0..=h.gs.city_list.last {
		let Some(city) = find_city(&h.gs, id) else {
			continue;
		};
		if owner(&h.gs, city) != h.gs.units[worker].owner {
			continue;
		}
		for exact in [0u32, 1] {
			// Both passes compare weighted food, shields, and commerce via
			// ftol at city_best_worker_tile (0x004362d0,
			// `civ3_game::ai::ai_workers`).
			h.set_game_rng(SEED);
			h.set_crt_rng(SEED);
			let slot = City::ai_base_terraform(&mut h.cx(), city, Some(worker), exact);
			if slot > 0 {
				choices += 1;
			}
			let r = Record::new()
				.add("slot", slot)
				.hex("rng", h.game_rng())
				.hex("crt_rng", h.crt_rng());
			h.check(format!("city_{id}_exact_{exact}"), r);
		}
	}
	h.require(choices > 0, "Worker can improve at least one city tile");
}

pub fn test_worker_pollution(h: &mut Harness) {
	h.load_save("saves/benchmark_civ3complete.SAV");
	const X: i32 = 25;
	const Y: i32 = 123;
	let target = tile_at(&h.gs, X, Y);
	let city = city_at(&h.gs, 26, 120);
	h.require(
		city.is_some_and(|c| named(&h.gs, c, "Washington") && owner(&h.gs, c) > 1),
		"The pollution fixture contains Washington",
	);
	let city = city.unwrap();
	// City upkeep assigns workers before its pollution roll (0x004b2f80).
	// Washington's roll at seed zero picks the worked tile at (25,123).
	City::ai_employ_citizens(&mut h.gs, city, false);
	h.require(
		i32::from(h.gs.tiles[target].city_area) == h.gs.cities[city].id
			&& City::total_pollution_probability(&h.gs, city) == 7,
		"Washington works the pollution target and can pollute",
	);
	h.require(
		!h.gs.tiles[target].has_pollution(0),
		"The target starts clean",
	);
	h.set_game_rng(0);
	City::pollution_check(&mut h.cx(), city);
	h.require(
		h.gs.tiles[target].has_pollution(0),
		"The normal pollution roll hits the worked tile",
	);

	let ruler = owner(&h.gs, city);
	let worker_type = type_named(&h.gs, "Worker");
	h.require(worker_type.is_some(), "The stock rules include Worker");
	let worker_type = worker_type.unwrap();
	// The debug creator (0x004e6cb0) can stack workers in friendly territory.
	let spawn = |h: &mut Harness, at_x: i32, at_y: i32| {
		Leader::spawn_unit(
			&mut h.cx(),
			ruler,
			worker_type,
			at_x,
			at_y,
			-1,
			-1,
			1,
			0,
			-1,
		)
	};
	let (cx, cy) = city_xy(&h.gs, city);
	let worker = spawn(h, cx, cy);
	h.require(
		worker.is_some(),
		"The debug creator can place a worker in Washington",
	);
	let worker = worker.unwrap();
	let none_there = Leader::ai_num_workers_at_or_going_to(&mut h.gs, ruler, X, Y) == 0;
	h.require(none_there, "No worker starts on the affected tile");
	let pollution_slot = h.gs.scenario.map.neighbor_index(cx, cy, X, Y, 21);
	let order = City::ai_terraform_mission(&mut h.cx(), city, X, Y, 1, Some(worker));
	h.require(
		order == TerraformImprovement::CLEAR_DAMAGE + 2,
		"The tile's original worker order is Clean Up Pollution",
	);
	let check = |h: &mut Harness, name: &str, candidate, expected_here: i32| {
		let present = Leader::ai_num_workers_at_or_going_to(&mut h.gs, ruler, X, Y);
		h.require(
			present == expected_here,
			"The original worker count includes those on the tile",
		);
		h.set_game_rng(SEED);
		h.set_crt_rng(SEED);
		let selected = City::ai_base_terraform(&mut h.cx(), city, Some(candidate), 1);
		let c = &h.gs.cities[city];
		let r = Record::new()
			.add("city", city_name(&h.gs, city))
			.add("x", c.x)
			.add("y", c.y)
			.add("workers_here", present)
			.add("pollution_slot", pollution_slot)
			.add("selected", selected)
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check(name, r);
	};
	// The original skips a tile claimed by two workers unless the calling
	// worker is already there or bound for it (0x004362d0, 0x0044a1c0).
	check(h, "pollution_unclaimed", worker, 0);
	let already_here = spawn(h, X, Y);
	h.require(
		already_here.is_some(),
		"A worker can move to the polluted tile",
	);
	let already_here = already_here.unwrap();
	check(h, "pollution_one_worker", worker, 1);
	let third = spawn(h, X, Y);
	h.require(third.is_some(), "Two workers can share the same tile");
	check(h, "pollution_two_workers", worker, 2);
	check(h, "pollution_worker_already_there", already_here, 2);
}

pub fn test_resource_roads(h: &mut Harness) {
	const SAVE: &str = "saves/rome_multiplayer.SAV";
	h.load_save(SAVE);
	let city = city_at(&h.gs, 48, 56);
	h.require(
		city.is_some_and(|c| named(&h.gs, c, "Washington")),
		"The saved map contains Washington",
	);
	let city = city.unwrap();
	let owner_id = owner(&h.gs, city);
	const X: i32 = 47;
	const Y: i32 = 57;
	let target = tile_at(&h.gs, X, Y);
	let resource =
		h.gs.tiles[target].resource_visible_to(&h.gs, h.gs.players[owner_id as usize].id);
	let ok = resource >= 0
		&& scenario::resource(&h.gs, resource).is_tradable()
		&& !City::has_resource(&mut h.gs, city, resource)
		&& !PathManager::is_city_connected_to(&mut h.gs, city, X, Y);
	h.require(
		ok,
		"The American resource is visible, tradable and unconnected",
	);
	let worker_type = type_named(&h.gs, "Worker");
	h.require(worker_type.is_some(), "The scenario has a Worker type");
	let worker_type = worker_type.unwrap();
	// The debug unit creator (0x004e6cb0) can place a Worker in
	// friendly territory. The worker-order caller supplies the city
	// (0x00454270) and the route picker excludes resources with an
	// assigned worker (0x00454700).
	let spawn = |h: &mut Harness, at_x: i32, at_y: i32| {
		let worker = Leader::spawn_unit(
			&mut h.cx(),
			owner_id,
			worker_type,
			at_x,
			at_y,
			-1,
			-1,
			1,
			0,
			-1,
		);
		h.require(
			worker.is_some(),
			"A Worker can be placed on American territory",
		);
		worker.unwrap()
	};
	let (cx, cy) = city_xy(&h.gs, city);
	let worker = spawn(h, cx, cy);
	let mut work = Some(city);
	h.set_game_rng(SEED);
	h.set_crt_rng(SEED);
	let found = Unit::ai_attempt_road_rail_build(&mut h.cx(), worker, &mut work);
	h.require(found, "The city worker finds the road job");
	let w = &h.gs.units[worker];
	h.require(
		w.goto_x == X && w.goto_y == Y,
		"The road order leads to the unconnected resource",
	);
	let c = &h.gs.cities[city];
	let r = Record::new()
		.add("save", SAVE)
		.add("city", city_name(&h.gs, city))
		.add("cx", c.x)
		.add("cy", c.y)
		.add("resource", resource)
		.add("x", w.goto_x)
		.add("y", w.goto_y)
		.add("state", w.orders)
		.hex("rng", h.game_rng())
		.hex("crt_rng", h.crt_rng());
	h.check("roads_from_the_city", r);

	let at_resource = spawn(h, X, Y);
	h.set_game_rng(SEED);
	h.set_crt_rng(SEED);
	let duplicate = Unit::ai_attempt_road_rail_build(&mut h.cx(), at_resource, &mut work);
	let u = &h.gs.units[at_resource];
	let r = Record::new()
		.add("ordered", duplicate)
		.add("x", u.goto_x)
		.add("y", u.goto_y)
		.add("state", u.orders)
		.hex("rng", h.game_rng())
		.hex("crt_rng", h.crt_rng());
	h.check("worker_already_assigned", r);
}

pub fn test_worker_terrain(h: &mut Harness) {
	h.load_save("saves/rome_worker_jobs.SAV");
	let (rome, veii, nearby) = (
		find_city(&h.gs, 0),
		find_city(&h.gs, 7),
		find_city(&h.gs, 8),
	);
	h.require(
		rome.is_some() && veii.is_some() && nearby.is_some(),
		"The worker jobs save contains the three Roman cities",
	);
	let (rome, veii, nearby) = (rome.unwrap(), veii.unwrap(), nearby.unwrap());
	for (name, city, x, y) in [
		("irrigation_preferred", nearby, 53, 43),
		("mining_preferred", nearby, 52, 42),
		("irrigate_plains", rome, 46, 34),
	] {
		let kind = h.gs.tiles[tile_at(&h.gs, x, y)].terrain_type();
		// The two passes of city_best_worker_tile use this comparison
		// to choose between irrigation and mining (0x004362d0).
		h.set_game_rng(SEED);
		let fast = City::ai_good_for_irrigation(&mut h.cx(), city, x, y, 0);
		let exact = City::ai_good_for_irrigation(&mut h.cx(), city, x, y, 1);
		let r = Record::new()
			.add("terrain", kind)
			.add("fast", fast)
			.add("exact", exact)
			.hex("rng", h.game_rng());
		h.check(name, r);
	}
	for (name, _city, x, y) in [
		("forest_to_grassland", rome, 50, 36),
		("marsh_to_grassland", veii, 50, 56),
		("grassland_to_forest", rome, 49, 37),
	] {
		let tile = &h.gs.tiles[tile_at(&h.gs, x, y)];
		let (kind, to) = (tile.terrain_type(), tile.terrain_after_worker_job(&h.gs));
		h.require(to >= 0, "The tile's TFRM rule supplies a terrain change");
		// city_instruct_worker (0x00435ba0) tests this comparison
		// before choosing a job that changes the terrain.
		h.set_game_rng(SEED);
		let fast = City::ai_change_terrain(&mut h.gs, x, y, kind, to, false);
		let exact = City::ai_change_terrain(&mut h.gs, x, y, kind, to, true);
		let r = Record::new()
			.add("from", kind)
			.add("to", to)
			.add("fast", fast)
			.add("exact", exact)
			.hex("rng", h.game_rng());
		h.check_in("city_ai_change_terrain", "0x0042bbb0", name, r);
	}
}

pub fn test_production_choice(h: &mut Harness) {
	h.load_save("saves/rome_city_wonders.SAV");
	let mut choices = 0;
	for id in 0..=h.gs.city_list.last {
		let Some(city) = find_city(&h.gs, id) else {
			continue;
		};
		if h.gs.cities[city].owner <= 1 {
			continue;
		}
		// Each rival uses the city's actual improvements, strategic resources,
		// and buildable types (`civ3_game::ai::ai_production`,
		// city_ai_base_build).
		h.set_game_rng(SEED);
		h.set_crt_rng(SEED);
		let mut order = CityOrder::default();
		City::ai_base_build(&mut h.cx(), city, &mut order);
		let r#type = order.r#type;
		let choice = if r#type == City::NOTHING {
			-1
		} else {
			order.id
		};
		let r = Record::new()
			.add("owner", h.gs.cities[city].owner)
			.add("type", r#type)
			.add("choice", choice)
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check(format!("rival_city_{id}"), r);

		h.set_game_rng(SEED);
		let attacker = City::ai_best_offensive_land_unit(&mut h.gs, city);
		let defender = City::ai_best_defensive_land_unit(&mut h.gs, city, false, false);
		let ship = City::ai_best_naval_power_unit(&mut h.gs, city);
		let shortfall = City::defenders_short(&mut h.gs, city, -1);
		let r = Record::new()
			.add("attacker", attacker)
			.add("defender", defender)
			.add("warship", ship)
			.add("defenders_short", shortfall)
			.hex("rng", h.game_rng());
		h.check_in(
			"city_best_defender",
			"0x00434d50",
			format!("rival_city_{id}"),
			r,
		);
		choices += 1;
	}
	h.require(choices > 0, "Saved rival cities present");
}

pub fn test_power_plant_replacement(h: &mut Harness) {
	for grant_hydro in [false, true] {
		h.load_save("saves/rome_multiplayer.SAV");
		let city = city_at(&h.gs, 29, 55);
		h.require(
			city.is_some_and(|c| {
				named(&h.gs, c, "Madrid")
					&& h.gs.game.human_players & (1u32 << h.gs.cities[c].owner) == 0
			}),
			"Madrid is an AI city",
		);
		let city = city.unwrap();
		let owner_id = owner(&h.gs, city);
		let factory = building_named(&h.gs, "Factory");
		let coal = building_named(&h.gs, "Coal Plant");
		let hydro = building_named(&h.gs, "Hydro Plant");
		let hoover = building_named(&h.gs, "Hoover Dam");
		h.require(
			factory.is_some()
				&& coal.is_some()
				&& hydro.is_some()
				&& hoover.is_some_and(|dam| h.gs.game.wonder_location(dam) == -1),
			"The game has the stock power plants and the dam is unbuilt",
		);
		let (factory, coal, hydro, hoover) = (
			factory.unwrap(),
			coal.unwrap(),
			hydro.unwrap(),
			hoover.unwrap(),
		);
		// City Form's debug B command adds these buildings through the same
		// quiet call (0x0041f6d0). Hoover Dam grants Hydro Plants in its area.
		City::add_or_remove_improvement(&mut h.cx(), city, factory, 1, 1);
		City::add_or_remove_improvement(&mut h.cx(), city, coal, 1, 1);
		if grant_hydro {
			City::add_or_remove_improvement(&mut h.cx(), city, hoover, 1, 1);
		}
		let free_hydro = City::has_improvement(&h.gs, city, hydro, true);
		h.require(
			free_hydro == grant_hydro
				&& !City::has_improvement(&h.gs, city, hydro, false)
				&& City::has_improvement(&h.gs, city, coal, false),
			"Coal is owned and the grant supplies Hydro",
		);
		let treasury = |gs: &GameState| {
			i64::from(gs.players[owner_id as usize].gold_key)
				+ i64::from(gs.players[owner_id as usize].gold_rest)
		};
		let before = treasury(&h.gs);
		h.set_game_rng(SEED);
		h.set_crt_rng(SEED);
		// The AI's city upkeep calls the replacement-sale slot (0x00433d40).
		City::ai_base_scrap(&mut h.cx(), city);
		let r = Record::new()
			.add("paid", treasury(&h.gs) - before)
			.add("owns_coal", City::has_improvement(&h.gs, city, coal, false))
			.add("has_hydro", City::has_improvement(&h.gs, city, hydro, true))
			.add(
				"net_shields",
				h.gs.cities[city].yields[City::SHIELDS_NET as usize],
			)
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check(
			if grant_hydro {
				"wonder_replaces_owned_plant"
			} else {
				"keeps_plant_without_wonder"
			},
			r,
		);
	}
}

pub fn test_unit_treasury_value(h: &mut Harness) {
	h.load_save("saves/benchmark_civ3complete.SAV");
	let city = find_city(&h.gs, 2);
	h.require(city.is_some(), "Saved rival city present");
	let city = city.unwrap();
	let owner_id = owner(&h.gs, city);
	let mut order = CityOrder::default();
	City::ai_base_build_cheapest_defender(&mut h.gs, city, &mut order);
	h.require(
		order.r#type == City::UNIT,
		"Saved city can build a defender",
	);
	let choice = order.id;
	let cost = scenario::unit_type(&h.gs, choice).shield_cost / 10;
	h.require(cost > 0, "Chosen unit has a positive shield cost");
	let r = Record::new()
		.add("city", h.gs.cities[city].id)
		.add("unit", choice)
		.add("cost", cost);
	h.check_in(
		"city_ai_base_build_cheapest_defender",
		"0x0042bee0",
		"rival_city",
		r,
	);
	// city_ai_unit_value (0x0042c030) changes its weighting at cost
	// divided by treasury of 1.0 and 0.3. Set treasury by the game's
	// setter to the three reachable bands using the same buildable unit.
	for g in [cost, 2 * cost, 4 * cost] {
		h.gs.players[owner_id as usize].set_treasury(g);
		h.set_game_rng(SEED);
		let value = City::base_build_value_for_unit(&mut h.gs, city, choice);
		let r = Record::new()
			.add("unit", choice)
			.add("gold", g)
			.add("value", value)
			.hex("rng", h.game_rng());
		h.check(format!("gold_{g}"), r);
	}
}

pub fn test_ai_rush_unit(h: &mut Harness) {
	const SAVE: &str = "saves/xerxes_espionage.SAV";
	h.load_save(SAVE);
	const ID: i32 = 39;
	let city = find_city(&h.gs, ID);
	h.require(
		city.is_some_and(|c| {
			named(&h.gs, c, "Tsingtao")
				&& h.gs.game.human_players & (1u32 << h.gs.cities[c].owner) == 0
		}),
		"The saved AI controls Tsingtao",
	);
	let city = city.unwrap();
	let ruler = owner(&h.gs, city);
	let government = h.gs.players[ruler as usize].government;
	h.require(
		scenario::government(&h.gs, government).hurrying == GovernmentType::PAID,
		"The government hurries with gold",
	);
	let before = h.gs.cities[city].shields;
	h.require(
		before > 0 && h.gs.cities[city].order.r#type == City::UNIT,
		"Tsingtao already has shields toward a unit",
	);
	// The trade transfer (0x004c2350) can fund the AI's treasury.
	// When an AI declares war (0x00448790), its cities use the
	// production-and-hurry slot (0x00436a10).
	const STANDING_GOLD: i32 = 3000;
	h.gs.players[ruler as usize].set_treasury(STANDING_GOLD);
	h.set_game_rng(SEED);
	h.set_crt_rng(SEED);
	City::ai_prepare_for_war(&mut h.cx(), city);
	let spent = STANDING_GOLD - gold(&h.gs, ruler);
	let p = &h.gs.players[ruler as usize];
	let c = &h.gs.cities[city];
	let r = Record::new()
		.add("save", SAVE)
		.add("city", city_name(&h.gs, city))
		.add("id", ID)
		.add("owner", p.id)
		.add("cities", p.city_count)
		.add("unit_type", c.order.id)
		.add("before", before)
		.add("shields", c.shields)
		.add("gold_spent", spent)
		.hex("rng", h.game_rng())
		.hex("crt_rng", h.crt_rng());
	h.check("paid_rush_unit", r);
}

pub fn test_rush_interest_reserve(h: &mut Harness) {
	for extra_gold in [0, 1] {
		h.load_save("saves/xerxes_espionage.SAV");
		let city = find_city(&h.gs, 39);
		h.require(
			city.is_some_and(|c| {
				let city = &h.gs.cities[c];
				named(&h.gs, c, "Tsingtao") && city.shields > 0 && city.order.r#type == City::UNIT
			}),
			"Tsingtao starts producing a unit",
		);
		let city = city.unwrap();
		let ruler = owner(&h.gs, city);
		let capital = find_city(&h.gs, h.gs.players[ruler as usize].capital);
		let government = h.gs.players[ruler as usize].government;
		h.require(
			capital.is_some()
				&& scenario::government(&h.gs, government).hurrying == GovernmentType::PAID,
			"The ruler has a capital and pays gold to hurry",
		);
		let capital = capital.unwrap();
		let building = building_named(&h.gs, "Wall Street");
		h.require(building.is_some(), "The standard rules contain Wall Street");
		let building = building.unwrap();
		let interest_wonders = |gs: &GameState| {
			Leader::count_wonders_with_small_flag(gs, ruler, Building::TREASURY_INTEREST, None)
		};
		// The debug City Form's B command adds the improvement at 0x0041fd06.
		if interest_wonders(&h.gs) == 0 {
			City::add_or_remove_improvement(&mut h.cx(), capital, building, 1, 1);
		}
		h.require(
			interest_wonders(&h.gs) == 1,
			"Wall Street is the ruler's only interest wonder",
		);

		// For one interest wonder, 0x00436b86 requires more than 16 gold per city plus 1000.
		let reserve = h.gs.players[ruler as usize].city_count * 16 + 1000;
		let balance = reserve + extra_gold;
		h.gs.players[ruler as usize].set_treasury(balance);
		h.set_game_rng(SEED);
		h.set_crt_rng(SEED);
		City::ai_prepare_for_war(&mut h.cx(), city);
		let spent = balance - gold(&h.gs, ruler);
		let c = &h.gs.cities[city];
		let r = Record::new()
			.add("reserve", reserve)
			.add("balance", balance)
			.add("gold_spent", spent)
			.add("shields", c.shields)
			.add("unit_type", c.order.id)
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check(
			if extra_gold != 0 {
				"one_gold_above_interest_reserve"
			} else {
				"exact_interest_reserve"
			},
			r,
		);
	}
}

pub fn test_production_wonder(h: &mut Harness) {
	// The benchmark save has rival cities already building wonders.
	// 0x00436d10 can transfer an eligible wonder to a city with more
	// shields. With no transfer it uses the eight-turn shield threshold.
	let cases = [
		(
			"takes_wonder_and_reassigns_donor",
			"saves/benchmark_civ3complete.SAV",
			11,
			Some(6),
		),
		(
			"takes_wonder_and_draws_for_donor",
			"saves/benchmark_civ3complete.SAV",
			40,
			Some(3),
		),
		(
			"keeps_wonder_in_other_city",
			"saves/benchmark_civ3complete.SAV",
			20,
			Some(6),
		),
		("at_eight_turns", "saves/rome_multiplayer.SAV", 3, None),
		("below_eight_turns", "saves/rome_multiplayer.SAV", 2, None),
	];
	for (name, save, city_id, other_id) in cases {
		h.load_save(save);
		let city = find_city(&h.gs, city_id);
		h.require(
			city.is_some_and(|c| h.gs.game.human_players & (1u32 << h.gs.cities[c].owner) == 0),
			"The saved city belongs to an AI player",
		);
		let city = city.unwrap();
		let other = other_id.and_then(|id| find_city(&h.gs, id));
		h.require(
			other_id.is_none()
				|| other.is_some_and(|o| h.gs.cities[o].owner == h.gs.cities[city].owner),
			"Both cities have the same owner",
		);
		let shields = h.gs.cities[city].shields_toward_order();
		let c = &h.gs.cities[city];
		let mut result = Record::new()
			.add("city", city_id)
			.add("shields", shields)
			.add("shields_per_turn", c.yields[City::SHIELDS_NET as usize])
			.add("before_type", c.order.r#type)
			.add("before_order", c.order.id);
		if let (Some(other_id), Some(other)) = (other_id, other) {
			let other_shields = h.gs.cities[other].shields_toward_order();
			result = result
				.add("other_city", other_id)
				.add("other_shields", other_shields)
				.add("other_before", h.gs.cities[other].order.id);
		}
		h.set_game_rng(SEED);
		h.set_crt_rng(SEED);
		City::ai_base_switch_longest(&mut h.cx(), city);
		let c = &h.gs.cities[city];
		result = result
			.add("after_type", c.order.r#type)
			.add("after_order", c.order.id);
		if let Some(other) = other {
			let o = &h.gs.cities[other];
			result = result
				.add("other_after_type", o.order.r#type)
				.add("other_after", o.order.id);
		}
		let r = result.hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng());
		h.check(name, r);
	}
}
