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

pub fn test_garrison(harness: &mut Harness) {
	harness.load_save("saves/rome_city_wonders.SAV");
	let washington = city_at(&harness.gs, 48, 56);
	harness.require(
		washington
			.is_some_and(|c| named(&harness.gs, c, "Washington") && owner(&harness.gs, c) == 5),
		"Washington belongs to the saved AI",
	);
	let washington = washington.unwrap();
	let america = owner(&harness.gs, washington);
	harness.require(
		harness.gs.players[america as usize].at_war[1] == 0,
		"The two capitals' rulers are at peace",
	);
	let (wx, wy) = city_xy(&harness.gs, washington);
	let count = |gs: &mut GameState| count_units_at(gs, wx, wy, 3, 1, -1, -1);
	let defender_type = (0..harness.gs.scenario.unit_type_count).find(|&i| {
		let prototype = scenario::unit_type(&harness.gs, i);
		prototype.name.view() == b"Infantry" && prototype.ai_strategies & 2 != 0
	});
	harness.require(
		defender_type.is_some(),
		"The saved rules contain defensive Infantry",
	);
	let defender_type = defender_type.unwrap();
	let wanted = City::ai_min_defenders(&mut harness.gs, washington);
	let present = count(&mut harness.gs);
	harness.require(
		wanted > 2 && present < wanted - 1,
		"Washington has room to build to the peacetime garrison threshold",
	);

	// City production reads the shortfall at 0x0042bd50. The fleet
	// uses 0x00435260 to decide whether to leave its harbour guarded.
	let check = |harness: &mut Harness, name: &str| {
		harness.set_game_rng(SEED);
		harness.set_crt_rng(SEED);
		let any = City::defenders_short(&mut harness.gs, washington, -1);
		let strong = City::defenders_short(&mut harness.gs, washington, defender_type);
		let enough = City::ai_safe_for_aircraft(&mut harness.gs, washington);
		let present = count(&mut harness.gs);
		let wanted = City::ai_min_defenders(&mut harness.gs, washington);
		let record = Record::new()
			.add("at_war", harness.gs.players[america as usize].at_war[1])
			.add("present", present)
			.add("wanted", wanted)
			.add("short_any", any)
			.add("short_inf", strong)
			.add("enough", enough)
			.hex("rng", harness.game_rng())
			.hex("crt_rng", harness.crt_rng());
		harness.check(name, record);
	};
	let add = |h: &mut Harness, owner_id: i32, x: i32, y: i32| {
		let unit = Leader::spawn_unit(&mut h.cx(), owner_id, defender_type, x, y, -1, -1, 1, 0, -1);
		h.require(
			unit.is_some(),
			"The debug creator at 0x004e6cb0 can add Infantry in the saved world",
		);
	};
	check(harness, "peacetime_short");
	for _ in count(&mut harness.gs)..wanted - 1 {
		add(harness, america, wx, wy);
	}
	let present = count(&mut harness.gs);
	harness.require(
		present == wanted - 1,
		"The garrison has one less than the requested wartime number",
	);
	check(harness, "peacetime_one_fewer");
	Leader::declare_war(&mut harness.cx(), 1, 5, 0);
	add(harness, 1, 46, 54);
	let mut found = 0;
	let near = Leader::ai_check_for_enemy(
		&mut harness.gs,
		america,
		wx as u32,
		wy as u32,
		true,
		true,
		false,
		false,
		false,
		0x31,
		&mut found,
	);
	harness.require(
		harness.gs.players[america as usize].at_war[1] != 0 && near != 0,
		"A visible enemy is in range of the wartime garrison check",
	);
	check(harness, "war_with_same_garrison");
	add(harness, america, wx, wy);
	let present = count(&mut harness.gs);
	harness.require(
		present == wanted,
		"The added Infantry brings the garrison to its threshold",
	);
	check(harness, "war_at_threshold");
}

pub fn test_worker_choices(harness: &mut Harness) {
	harness.load_save("saves/rome_worker_jobs.SAV");
	let worker = (0..=harness.gs.unit_list.last)
		.filter_map(|id| find_unit(&harness.gs, id))
		.find(|&u| harness.gs.units[u].owner == 1 && super::unit_named(&harness.gs, u, "Worker"));
	harness.require(worker.is_some(), "Roman worker in the worker jobs save");
	let worker = worker.unwrap();
	let mut choices = 0;
	for id in 0..=harness.gs.city_list.last {
		let Some(city) = find_city(&harness.gs, id) else {
			continue;
		};
		if owner(&harness.gs, city) != harness.gs.units[worker].owner {
			continue;
		}
		for exact in [0u32, 1] {
			// Both passes compare weighted food, shields, and commerce via
			// ftol at city_best_worker_tile (0x004362d0,
			// `civ3_game::ai::ai_workers`).
			harness.set_game_rng(SEED);
			harness.set_crt_rng(SEED);
			let slot = City::ai_base_terraform(&mut harness.cx(), city, Some(worker), exact);
			if slot > 0 {
				choices += 1;
			}
			let r = Record::new()
				.add("slot", slot)
				.hex("rng", harness.game_rng())
				.hex("crt_rng", harness.crt_rng());
			harness.check(format!("city_{id}_exact_{exact}"), r);
		}
	}
	harness.require(choices > 0, "Worker can improve at least one city tile");
}

pub fn test_worker_pollution(harness: &mut Harness) {
	harness.load_save("saves/benchmark_civ3complete.SAV");
	const X: i32 = 25;
	const Y: i32 = 123;
	let target = tile_at(&harness.gs, X, Y);
	let city = city_at(&harness.gs, 26, 120);
	harness.require(
		city.is_some_and(|c| named(&harness.gs, c, "Washington") && owner(&harness.gs, c) > 1),
		"The pollution fixture contains Washington",
	);
	let city = city.unwrap();
	// City upkeep assigns workers before its pollution roll (0x004b2f80).
	// Washington's roll at seed zero picks the worked tile at (25,123).
	City::ai_employ_citizens(&mut harness.gs, city, false);
	harness.require(
		i32::from(harness.gs.tiles[target].city_area) == harness.gs.cities[city].id
			&& City::total_pollution_probability(&harness.gs, city) == 7,
		"Washington works the pollution target and can pollute",
	);
	harness.require(
		!harness.gs.tiles[target].has_pollution(0),
		"The target starts clean",
	);
	harness.set_game_rng(0);
	City::pollution_check(&mut harness.cx(), city);
	harness.require(
		harness.gs.tiles[target].has_pollution(0),
		"The normal pollution roll hits the worked tile",
	);

	let ruler = owner(&harness.gs, city);
	let worker_type = type_named(&harness.gs, "Worker");
	harness.require(worker_type.is_some(), "The stock rules include Worker");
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
	let (cx, cy) = city_xy(&harness.gs, city);
	let worker = spawn(harness, cx, cy);
	harness.require(
		worker.is_some(),
		"The debug creator can place a worker in Washington",
	);
	let worker = worker.unwrap();
	let none_there = Leader::ai_num_workers_at_or_going_to(&mut harness.gs, ruler, X, Y) == 0;
	harness.require(none_there, "No worker starts on the affected tile");
	let pollution_slot = harness.gs.scenario.map.neighbor_index(cx, cy, X, Y, 21);
	let order = City::ai_terraform_mission(&mut harness.cx(), city, X, Y, 1, Some(worker));
	harness.require(
		order == TerraformImprovement::CLEAR_DAMAGE + 2,
		"The tile's original worker order is Clean Up Pollution",
	);
	let check = |harness: &mut Harness, name: &str, candidate, expected_here: i32| {
		let present = Leader::ai_num_workers_at_or_going_to(&mut harness.gs, ruler, X, Y);
		harness.require(
			present == expected_here,
			"The original worker count includes those on the tile",
		);
		harness.set_game_rng(SEED);
		harness.set_crt_rng(SEED);
		let selected = City::ai_base_terraform(&mut harness.cx(), city, Some(candidate), 1);
		let city_data = &harness.gs.cities[city];
		let record = Record::new()
			.add("city", city_name(&harness.gs, city))
			.add("x", city_data.x)
			.add("y", city_data.y)
			.add("workers_here", present)
			.add("pollution_slot", pollution_slot)
			.add("selected", selected)
			.hex("rng", harness.game_rng())
			.hex("crt_rng", harness.crt_rng());
		harness.check(name, record);
	};
	// The original skips a tile claimed by two workers unless the calling
	// worker is already there or bound for it (0x004362d0, 0x0044a1c0).
	check(harness, "pollution_unclaimed", worker, 0);
	let already_here = spawn(harness, X, Y);
	harness.require(
		already_here.is_some(),
		"A worker can move to the polluted tile",
	);
	let already_here = already_here.unwrap();
	check(harness, "pollution_one_worker", worker, 1);
	let third = spawn(harness, X, Y);
	harness.require(third.is_some(), "Two workers can share the same tile");
	check(harness, "pollution_two_workers", worker, 2);
	check(harness, "pollution_worker_already_there", already_here, 2);
}

pub fn test_resource_roads(harness: &mut Harness) {
	const SAVE: &str = "saves/rome_multiplayer.SAV";
	harness.load_save(SAVE);
	let city = city_at(&harness.gs, 48, 56);
	harness.require(
		city.is_some_and(|c| named(&harness.gs, c, "Washington")),
		"The saved map contains Washington",
	);
	let city = city.unwrap();
	let owner_id = owner(&harness.gs, city);
	const X: i32 = 47;
	const Y: i32 = 57;
	let target = tile_at(&harness.gs, X, Y);
	let resource = harness.gs.tiles[target]
		.resource_visible_to(&harness.gs, harness.gs.players[owner_id as usize].id);
	let ok = resource >= 0
		&& scenario::resource(&harness.gs, resource).is_tradable()
		&& !City::has_resource(&mut harness.gs, city, resource)
		&& !PathManager::is_city_connected_to(&mut harness.gs, city, X, Y);
	harness.require(
		ok,
		"The American resource is visible, tradable and unconnected",
	);
	let worker_type = type_named(&harness.gs, "Worker");
	harness.require(worker_type.is_some(), "The scenario has a Worker type");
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
	let (cx, cy) = city_xy(&harness.gs, city);
	let worker = spawn(harness, cx, cy);
	let mut work = Some(city);
	harness.set_game_rng(SEED);
	harness.set_crt_rng(SEED);
	let found = Unit::ai_attempt_road_rail_build(&mut harness.cx(), worker, &mut work);
	harness.require(found, "The city worker finds the road job");
	let w = &harness.gs.units[worker];
	harness.require(
		w.goto_x == X && w.goto_y == Y,
		"The road order leads to the unconnected resource",
	);
	let city_data = &harness.gs.cities[city];
	let record = Record::new()
		.add("save", SAVE)
		.add("city", city_name(&harness.gs, city))
		.add("cx", city_data.x)
		.add("cy", city_data.y)
		.add("resource", resource)
		.add("x", w.goto_x)
		.add("y", w.goto_y)
		.add("state", w.orders)
		.hex("rng", harness.game_rng())
		.hex("crt_rng", harness.crt_rng());
	harness.check("roads_from_the_city", record);

	let at_resource = spawn(harness, X, Y);
	harness.set_game_rng(SEED);
	harness.set_crt_rng(SEED);
	let duplicate = Unit::ai_attempt_road_rail_build(&mut harness.cx(), at_resource, &mut work);
	let unit = &harness.gs.units[at_resource];
	let record = Record::new()
		.add("ordered", duplicate)
		.add("x", unit.goto_x)
		.add("y", unit.goto_y)
		.add("state", unit.orders)
		.hex("rng", harness.game_rng())
		.hex("crt_rng", harness.crt_rng());
	harness.check("worker_already_assigned", record);
}

pub fn test_worker_terrain(harness: &mut Harness) {
	harness.load_save("saves/rome_worker_jobs.SAV");
	let (rome, veii, nearby) = (
		find_city(&harness.gs, 0),
		find_city(&harness.gs, 7),
		find_city(&harness.gs, 8),
	);
	harness.require(
		rome.is_some() && veii.is_some() && nearby.is_some(),
		"The worker jobs save contains the three Roman cities",
	);
	let (rome, veii, nearby) = (rome.unwrap(), veii.unwrap(), nearby.unwrap());
	for (name, city, x, y) in [
		("irrigation_preferred", nearby, 53, 43),
		("mining_preferred", nearby, 52, 42),
		("irrigate_plains", rome, 46, 34),
	] {
		let kind = harness.gs.tiles[tile_at(&harness.gs, x, y)].terrain_type();
		// The two passes of city_best_worker_tile use this comparison
		// to choose between irrigation and mining (0x004362d0).
		harness.set_game_rng(SEED);
		let fast = City::ai_good_for_irrigation(&mut harness.cx(), city, x, y, 0);
		let exact = City::ai_good_for_irrigation(&mut harness.cx(), city, x, y, 1);
		let r = Record::new()
			.add("terrain", kind)
			.add("fast", fast)
			.add("exact", exact)
			.hex("rng", harness.game_rng());
		harness.check(name, r);
	}
	for (name, _city, x, y) in [
		("forest_to_grassland", rome, 50, 36),
		("marsh_to_grassland", veii, 50, 56),
		("grassland_to_forest", rome, 49, 37),
	] {
		let tile = &harness.gs.tiles[tile_at(&harness.gs, x, y)];
		let (kind, to) = (
			tile.terrain_type(),
			tile.terrain_after_worker_job(&harness.gs),
		);
		harness.require(to >= 0, "The tile's TFRM rule supplies a terrain change");
		// city_instruct_worker (0x00435ba0) tests this comparison
		// before choosing a job that changes the terrain.
		harness.set_game_rng(SEED);
		let fast = City::ai_change_terrain(&mut harness.gs, x, y, kind, to, false);
		let exact = City::ai_change_terrain(&mut harness.gs, x, y, kind, to, true);
		let record = Record::new()
			.add("from", kind)
			.add("to", to)
			.add("fast", fast)
			.add("exact", exact)
			.hex("rng", harness.game_rng());
		harness.check_in("city_ai_change_terrain", "0x0042bbb0", name, record);
	}
}

pub fn test_production_choice(harness: &mut Harness) {
	harness.load_save("saves/rome_city_wonders.SAV");
	let mut choices = 0;
	for id in 0..=harness.gs.city_list.last {
		let Some(city) = find_city(&harness.gs, id) else {
			continue;
		};
		if harness.gs.cities[city].owner <= 1 {
			continue;
		}
		// Each rival uses the city's actual improvements, strategic resources,
		// and buildable types (`civ3_game::ai::ai_production`,
		// city_ai_base_build).
		harness.set_game_rng(SEED);
		harness.set_crt_rng(SEED);
		let mut order = CityOrder::default();
		City::ai_base_build(&mut harness.cx(), city, &mut order);
		let r#type = order.r#type;
		let choice = if r#type == City::NOTHING {
			-1
		} else {
			order.id
		};
		let record = Record::new()
			.add("owner", harness.gs.cities[city].owner)
			.add("type", r#type)
			.add("choice", choice)
			.hex("rng", harness.game_rng())
			.hex("crt_rng", harness.crt_rng());
		harness.check(format!("rival_city_{id}"), record);

		harness.set_game_rng(SEED);
		let attacker = City::ai_best_offensive_land_unit(&mut harness.gs, city);
		let defender = City::ai_best_defensive_land_unit(&mut harness.gs, city, false, false);
		let ship = City::ai_best_naval_power_unit(&mut harness.gs, city);
		let shortfall = City::defenders_short(&mut harness.gs, city, -1);
		let record = Record::new()
			.add("attacker", attacker)
			.add("defender", defender)
			.add("warship", ship)
			.add("defenders_short", shortfall)
			.hex("rng", harness.game_rng());
		harness.check_in(
			"city_best_defender",
			"0x00434d50",
			format!("rival_city_{id}"),
			record,
		);
		choices += 1;
	}
	harness.require(choices > 0, "Saved rival cities present");
}

pub fn test_power_plant_replacement(harness: &mut Harness) {
	for grant_hydro in [false, true] {
		harness.load_save("saves/rome_multiplayer.SAV");
		let city = city_at(&harness.gs, 29, 55);
		harness.require(
			city.is_some_and(|c| {
				named(&harness.gs, c, "Madrid")
					&& harness.gs.game.human_players & (1u32 << harness.gs.cities[c].owner) == 0
			}),
			"Madrid is an AI city",
		);
		let city = city.unwrap();
		let owner_id = owner(&harness.gs, city);
		let factory = building_named(&harness.gs, "Factory");
		let coal = building_named(&harness.gs, "Coal Plant");
		let hydro = building_named(&harness.gs, "Hydro Plant");
		let hoover = building_named(&harness.gs, "Hoover Dam");
		harness.require(
			factory.is_some()
				&& coal.is_some()
				&& hydro.is_some()
				&& hoover.is_some_and(|dam| harness.gs.game.wonder_location(dam) == -1),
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
		City::add_or_remove_improvement(&mut harness.cx(), city, factory, 1, 1);
		City::add_or_remove_improvement(&mut harness.cx(), city, coal, 1, 1);
		if grant_hydro {
			City::add_or_remove_improvement(&mut harness.cx(), city, hoover, 1, 1);
		}
		let free_hydro = City::has_improvement(&harness.gs, city, hydro, true);
		harness.require(
			free_hydro == grant_hydro
				&& !City::has_improvement(&harness.gs, city, hydro, false)
				&& City::has_improvement(&harness.gs, city, coal, false),
			"Coal is owned and the grant supplies Hydro",
		);
		let treasury = |gs: &GameState| {
			i64::from(gs.players[owner_id as usize].gold_key)
				+ i64::from(gs.players[owner_id as usize].gold_rest)
		};
		let before = treasury(&harness.gs);
		harness.set_game_rng(SEED);
		harness.set_crt_rng(SEED);
		// The AI's city upkeep calls the replacement-sale slot (0x00433d40).
		City::ai_base_scrap(&mut harness.cx(), city);
		let record = Record::new()
			.add("paid", treasury(&harness.gs) - before)
			.add(
				"owns_coal",
				City::has_improvement(&harness.gs, city, coal, false),
			)
			.add(
				"has_hydro",
				City::has_improvement(&harness.gs, city, hydro, true),
			)
			.add(
				"net_shields",
				harness.gs.cities[city].yields[City::SHIELDS_NET as usize],
			)
			.hex("rng", harness.game_rng())
			.hex("crt_rng", harness.crt_rng());
		harness.check(
			if grant_hydro {
				"wonder_replaces_owned_plant"
			} else {
				"keeps_plant_without_wonder"
			},
			record,
		);
	}
}

pub fn test_unit_treasury_value(harness: &mut Harness) {
	harness.load_save("saves/benchmark_civ3complete.SAV");
	let city = find_city(&harness.gs, 2);
	harness.require(city.is_some(), "Saved rival city present");
	let city = city.unwrap();
	let owner_id = owner(&harness.gs, city);
	let mut order = CityOrder::default();
	City::ai_base_build_cheapest_defender(&mut harness.gs, city, &mut order);
	harness.require(
		order.r#type == City::UNIT,
		"Saved city can build a defender",
	);
	let choice = order.id;
	let cost = scenario::unit_type(&harness.gs, choice).shield_cost / 10;
	harness.require(cost > 0, "Chosen unit has a positive shield cost");
	let record = Record::new()
		.add("city", harness.gs.cities[city].id)
		.add("unit", choice)
		.add("cost", cost);
	harness.check_in(
		"city_ai_base_build_cheapest_defender",
		"0x0042bee0",
		"rival_city",
		record,
	);
	// city_ai_unit_value (0x0042c030) changes its weighting at cost
	// divided by treasury of 1.0 and 0.3. Set treasury by the game's
	// setter to the three reachable bands using the same buildable unit.
	for g in [cost, 2 * cost, 4 * cost] {
		harness.gs.players[owner_id as usize].set_treasury(g);
		harness.set_game_rng(SEED);
		let value = City::base_build_value_for_unit(&mut harness.gs, city, choice);
		let r = Record::new()
			.add("unit", choice)
			.add("gold", g)
			.add("value", value)
			.hex("rng", harness.game_rng());
		harness.check(format!("gold_{g}"), r);
	}
}

pub fn test_ai_rush_unit(harness: &mut Harness) {
	const SAVE: &str = "saves/xerxes_espionage.SAV";
	harness.load_save(SAVE);
	const ID: i32 = 39;
	let city = find_city(&harness.gs, ID);
	harness.require(
		city.is_some_and(|c| {
			named(&harness.gs, c, "Tsingtao")
				&& harness.gs.game.human_players & (1u32 << harness.gs.cities[c].owner) == 0
		}),
		"The saved AI controls Tsingtao",
	);
	let city = city.unwrap();
	let ruler = owner(&harness.gs, city);
	let government = harness.gs.players[ruler as usize].government;
	harness.require(
		scenario::government(&harness.gs, government).hurrying == GovernmentType::PAID,
		"The government hurries with gold",
	);
	let before = harness.gs.cities[city].shields;
	harness.require(
		before > 0 && harness.gs.cities[city].order.r#type == City::UNIT,
		"Tsingtao already has shields toward a unit",
	);
	// The trade transfer (0x004c2350) can fund the AI's treasury.
	// When an AI declares war (0x00448790), its cities use the
	// production-and-hurry slot (0x00436a10).
	const STANDING_GOLD: i32 = 3000;
	harness.gs.players[ruler as usize].set_treasury(STANDING_GOLD);
	harness.set_game_rng(SEED);
	harness.set_crt_rng(SEED);
	City::ai_prepare_for_war(&mut harness.cx(), city);
	let spent = STANDING_GOLD - gold(&harness.gs, ruler);
	let leader = &harness.gs.players[ruler as usize];
	let city_data = &harness.gs.cities[city];
	let record = Record::new()
		.add("save", SAVE)
		.add("city", city_name(&harness.gs, city))
		.add("id", ID)
		.add("owner", leader.id)
		.add("cities", leader.city_count)
		.add("unit_type", city_data.order.id)
		.add("before", before)
		.add("shields", city_data.shields)
		.add("gold_spent", spent)
		.hex("rng", harness.game_rng())
		.hex("crt_rng", harness.crt_rng());
	harness.check("paid_rush_unit", record);
}

pub fn test_rush_interest_reserve(harness: &mut Harness) {
	for extra_gold in [0, 1] {
		harness.load_save("saves/xerxes_espionage.SAV");
		let city = find_city(&harness.gs, 39);
		harness.require(
			city.is_some_and(|c| {
				let city = &harness.gs.cities[c];
				named(&harness.gs, c, "Tsingtao")
					&& city.shields > 0
					&& city.order.r#type == City::UNIT
			}),
			"Tsingtao starts producing a unit",
		);
		let city = city.unwrap();
		let ruler = owner(&harness.gs, city);
		let capital = find_city(&harness.gs, harness.gs.players[ruler as usize].capital);
		let government = harness.gs.players[ruler as usize].government;
		harness.require(
			capital.is_some()
				&& scenario::government(&harness.gs, government).hurrying == GovernmentType::PAID,
			"The ruler has a capital and pays gold to hurry",
		);
		let capital = capital.unwrap();
		let building = building_named(&harness.gs, "Wall Street");
		harness.require(building.is_some(), "The standard rules contain Wall Street");
		let building = building.unwrap();
		let interest_wonders = |gs: &GameState| {
			Leader::count_wonders_with_small_flag(gs, ruler, Building::TREASURY_INTEREST, None)
		};
		// The debug City Form's B command adds the improvement at 0x0041fd06.
		if interest_wonders(&harness.gs) == 0 {
			City::add_or_remove_improvement(&mut harness.cx(), capital, building, 1, 1);
		}
		harness.require(
			interest_wonders(&harness.gs) == 1,
			"Wall Street is the ruler's only interest wonder",
		);

		// For one interest wonder, 0x00436b86 requires more than 16 gold per city plus 1000.
		let reserve = harness.gs.players[ruler as usize].city_count * 16 + 1000;
		let balance = reserve + extra_gold;
		harness.gs.players[ruler as usize].set_treasury(balance);
		harness.set_game_rng(SEED);
		harness.set_crt_rng(SEED);
		City::ai_prepare_for_war(&mut harness.cx(), city);
		let spent = balance - gold(&harness.gs, ruler);
		let city_data = &harness.gs.cities[city];
		let record = Record::new()
			.add("reserve", reserve)
			.add("balance", balance)
			.add("gold_spent", spent)
			.add("shields", city_data.shields)
			.add("unit_type", city_data.order.id)
			.hex("rng", harness.game_rng())
			.hex("crt_rng", harness.crt_rng());
		harness.check(
			if extra_gold != 0 {
				"one_gold_above_interest_reserve"
			} else {
				"exact_interest_reserve"
			},
			record,
		);
	}
}

pub fn test_production_wonder(harness: &mut Harness) {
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
		harness.load_save(save);
		let city = find_city(&harness.gs, city_id);
		harness.require(
			city.is_some_and(|c| {
				harness.gs.game.human_players & (1u32 << harness.gs.cities[c].owner) == 0
			}),
			"The saved city belongs to an AI player",
		);
		let city = city.unwrap();
		let other = other_id.and_then(|id| find_city(&harness.gs, id));
		harness.require(
			other_id.is_none()
				|| other
					.is_some_and(|o| harness.gs.cities[o].owner == harness.gs.cities[city].owner),
			"Both cities have the same owner",
		);
		let shields = harness.gs.cities[city].shields_toward_order();
		let city_data = &harness.gs.cities[city];
		let mut result = Record::new()
			.add("city", city_id)
			.add("shields", shields)
			.add(
				"shields_per_turn",
				city_data.yields[City::SHIELDS_NET as usize],
			)
			.add("before_type", city_data.order.r#type)
			.add("before_order", city_data.order.id);
		if let (Some(other_id), Some(other)) = (other_id, other) {
			let other_shields = harness.gs.cities[other].shields_toward_order();
			result = result
				.add("other_city", other_id)
				.add("other_shields", other_shields)
				.add("other_before", harness.gs.cities[other].order.id);
		}
		harness.set_game_rng(SEED);
		harness.set_crt_rng(SEED);
		City::ai_base_switch_longest(&mut harness.cx(), city);
		let city_data = &harness.gs.cities[city];
		result = result
			.add("after_type", city_data.order.r#type)
			.add("after_order", city_data.order.id);
		if let Some(other) = other {
			let other_city = &harness.gs.cities[other];
			result = result
				.add("other_after_type", other_city.order.r#type)
				.add("other_after", other_city.order.id);
		}
		let r = result
			.hex("rng", harness.game_rng())
			.hex("crt_rng", harness.crt_rng());
		harness.check(name, r);
	}
}
