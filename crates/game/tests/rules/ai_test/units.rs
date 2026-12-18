//! The AI's units (air danger, telepads, leaders, armies, captives,
//! settlers' boarding and transports, escorts) and players (targets,
//! governments, revolutions, mobilization, espionage, nearby enemies).

use civ3_game::battle_manager::BattleManager;
use civ3_game::biq::unit_type::UnitPrototype;
use civ3_game::city::{City, CityRef};
use civ3_game::map::Civ3World;
use civ3_game::map::map::{city_at, neighbor_offset};
use civ3_game::map::occupancy::occupier_at;
use civ3_game::path_manager::{PathFlag, PathManager};
use civ3_game::player::Leader;
use civ3_game::state::map::tile_at;
use civ3_game::state::{GameState, find_city, find_unit, scenario};
use civ3_game::unit::{Unit, UnitRef};

use super::{
	SEED, city_xy, named, neighbor, owner, spawn_port_unit, type_name_is, type_named, unit_named,
	xy,
};
use crate::harness::{Harness, Record, RuleEdits};

pub fn test_air_risk(harness: &mut Harness) {
	harness.load_save("saves/rome_sam_interception.SAV");
	let washington = city_at(&harness.gs, 48, 56);
	let sam = washington.is_some_and(|c| named(&harness.gs, c, "Washington"))
		&& City::air_defence(&mut harness.gs, washington.unwrap()) > 0;
	harness.require(sam, "Washington has a SAM battery");
	let washington = washington.unwrap();
	let first_aircraft = |gs: &GameState, owner_id: i32, name: &str| {
		(0..=gs.unit_list.last)
			.filter_map(|id| find_unit(gs, id))
			.find(|&u| gs.units[u].owner == owner_id && unit_named(gs, u, name))
	};
	let wowner = owner(&harness.gs, washington);
	let bomber = first_aircraft(&harness.gs, 1, "Bomber");
	let fighter = first_aircraft(&harness.gs, 1, "Fighter");
	let interceptor = first_aircraft(&harness.gs, wowner, "Jet Fighter");
	harness.require(
		bomber.is_some() && fighter.is_some() && interceptor.is_some(),
		"The saved Roman and American aircraft exist",
	);
	let (bomber, fighter, interceptor) = (bomber.unwrap(), fighter.unwrap(), interceptor.unwrap());
	let threat = |h: &mut Harness, name: &str| {
		h.set_game_rng(SEED);
		// AI air defence (0x004579e0) weighs threats at its own airbases.
		let (fx, fy) = xy(&h.gs, fighter);
		let value = Unit::ai_enemy_bombing_threat(&mut h.gs, fighter, fx, fy);
		let r = Record::new().add("threat", value).hex("rng", h.game_rng());
		h.check_in("unit_ai_enemy_bombing_threat", "0x0044b100", name, r);
	};
	let danger = |h: &mut Harness, name: &str, x: i32, y: i32| {
		h.set_game_rng(SEED);
		// AI bombardment (0x00456840) weighs the SAM and active
		// interceptors at targets within the bomber's range.
		let value = Unit::ai_enemy_interception_threat(&mut h.gs, bomber, x, y);
		let r = Record::new().add("danger", value).hex("rng", h.game_rng());
		h.check(name, r);
	};
	let (wx, wy) = city_xy(&harness.gs, washington);
	threat(harness, "airfield_at_peace");
	danger(harness, "peace", wx, wy);
	Leader::declare_war(&mut harness.cx(), 1, wowner, 0);
	threat(harness, "airfield_at_war");
	danger(harness, "sam_in_war", wx, wy);
	// `civ3_ui::main::main_screen_orders` uses this state for the Air
	// Superiority order.
	Unit::set_orders(&mut harness.cx(), interceptor, Unit::AIR_SUPERIORITY);
	danger(harness, "sam_and_interceptor", wx, wy);
	danger(harness, "interceptor_without_sam", 46, 56);
	danger(harness, "beyond_interceptor_range", 38, 54);
}

pub fn test_telepad_positions(harness: &mut Harness) {
	for (name, y, shares_tile) in [
		("scout_seeks_better_tile", 25, false),
		("another_telepad_reduces_value", 25, true),
		("no_better_reachable_tile", 33, false),
	] {
		harness.load_save("saves/aztecs_telepads.SAV");
		const SCOUT_TYPE: i32 = 2;
		const X: i32 = 27;
		const RIVAL: i32 = 3;
		let prototype = scenario::unit_type(&harness.gs, SCOUT_TYPE);
		harness.require(
			prototype.name.view() == b"Scout"
				&& prototype.actions[UnitPrototype::SPECIAL_ACTIONS as usize] & 0x4000 != 0,
			"This scenario's Scout is a telepad",
		);
		// The explorer checks for a better tile when it carries the telepad
		// action (0x004556e6). The debug unit creator can put two of the
		// same player's Scouts on one tile (0x004e6cb0).
		let spawn_scout = |h: &mut Harness| {
			Leader::spawn_unit(&mut h.cx(), RIVAL, SCOUT_TYPE, X, y, -1, -1, 0, 0, -1)
		};
		if shares_tile {
			let first = spawn_scout(harness);
			harness.require(first.is_some(), "An existing telepad shares the tile");
		}
		let scout = spawn_scout(harness);
		harness.require(scout.is_some(), "The rival Scout exists");
		let scout = scout.unwrap();
		harness.set_game_rng(SEED);
		harness.set_crt_rng(SEED);
		let (sx, sy) = xy(&harness.gs, scout);
		let current = Unit::ai_telepad_value(&mut harness.gs, scout, sx, sy);
		let chosen = Unit::ai_seek_best_tile(&mut harness.cx(), scout);
		let (gx, gy) = (
			harness.gs.units[scout].goto_x,
			harness.gs.units[scout].goto_y,
		);
		let value = if chosen {
			Unit::ai_telepad_value(&mut harness.gs, scout, gx, gy)
		} else {
			-1
		};
		let record = Record::new()
			.add("current_value", current)
			.add("chosen", chosen)
			.add("state", harness.gs.units[scout].orders)
			.add("target_x", gx)
			.add("target_y", gy)
			.add("target_value", value)
			.hex("rng", harness.game_rng())
			.hex("crt_rng", harness.crt_rng());
		harness.check(name, record);
	}
}

pub fn test_city_targets(harness: &mut Harness) {
	for (name, save, wartime) in [
		("peace", "saves/benchmark_civ3complete.SAV", false),
		("war", "saves/doomstacked_gog.SAV", true),
	] {
		harness.load_save(save);
		let capital = find_city(&harness.gs, harness.gs.players[1].capital);
		harness.require(capital.is_some(), "The human ruler's capital is present");
		let (cx, cy) = city_xy(&harness.gs, capital.unwrap());
		let landmass = i32::from(harness.gs.tiles[tile_at(&harness.gs, cx, cy)].continent());
		let human_id = harness.gs.players[1].id;
		let game = &harness.gs.game;
		let rival = (2..Leader::COUNT as i32).find(|&id| {
			let c = &harness.gs.players[id as usize];
			game.active_players & (1 << id) != 0
				&& game.human_players & (1 << id) == 0
				&& c.city_count > 0
				&& (c.at_war[human_id as usize] != 0) == wartime
		});
		harness.require(rival.is_some(), "A saved AI has the expected war relation");
		let rival = rival.unwrap();
		// Both selectors consider rivals at war or under a war plan.
		// 0x004487f0 ranks by defence, 0x00443f80 also weighs the attack.
		harness.set_game_rng(SEED);
		let weakest = Leader::ai_least_defended_city(&mut harness.gs, rival, landmass);
		let best = Leader::ai_calculate_offensive_target(&mut harness.gs, rival, landmass);
		let record = Record::new()
			.add("rival", harness.gs.players[rival as usize].id)
			.add("landmass", landmass)
			.add("weakest", weakest)
			.add("best", best)
			.hex("rng", harness.game_rng());
		harness.check(name, record);
	}
}

pub fn test_leader_choices(harness: &mut Harness) {
	harness.load_save("saves/rome_unit_actions.SAV");
	let mut leaders = 0;
	for id in 0..=harness.gs.unit_list.last {
		let Some(unit) = find_unit(&harness.gs, id) else {
			continue;
		};
		if harness.gs.units[unit].owner != 1
			|| !Unit::has_ability(&harness.gs, unit, UnitPrototype::GREAT_LEADER as i32)
		{
			continue;
		}
		// This fixture has a leader of each original kind, in a city
		// with enough cities in its empire to support an army.
		harness.set_game_rng(SEED);
		let army = Unit::ai_can_form_army(&mut harness.gs, unit);
		let science = Unit::ai_can_start_science_age(&mut harness.gs, unit);
		let r = Record::new()
			.add("kind", harness.gs.units[unit].leader_kind)
			.add("form_army", army)
			.add("start_science_age", science)
			.hex("rng", harness.game_rng());
		harness.check(format!("leader_{id}"), r);
		leaders += 1;
	}
	harness.require(
		leaders == 3,
		"Saved military, scientific, and kindless leaders present",
	);
}

pub fn test_government_choices(harness: &mut Harness) {
	harness.load_save("saves/benchmark_civ3complete.SAV");
	let mut rivals = 0;
	for id in 1..Leader::COUNT as i32 {
		let game = &harness.gs.game;
		if game.active_players & (1 << id) == 0 || game.human_players & (1 << id) != 0 {
			continue;
		}
		if harness.gs.players[id as usize].city_count == 0 {
			continue;
		}
		// player_best_government skips anarchy and types the rival has
		// yet to research. Compare each eligible type's score as well as
		// the final choice (`civ3_game::ai::player_ai`).
		harness.set_game_rng(SEED);
		let name = format!("rival_{id}");
		for i in 0..harness.gs.scenario.government_count {
			let required = scenario::government(&harness.gs, i).required_tech;
			if i == harness.gs.scenario.transition_government
				|| !Leader::has_tech(&harness.gs, id, required)
			{
				continue;
			}
			let value = Leader::ai_government_value(&mut harness.gs, id, i);
			let r = Record::new()
				.add("value", value)
				.hex("rng", harness.game_rng());
			harness.check_in(
				"leader_ai_government_value",
				"0x004446c0",
				format!("{name}_gov_{i}"),
				r,
			);
		}
		let selected = Leader::ai_best_government(&mut harness.gs, id);
		let r = Record::new()
			.add("government", harness.gs.players[id as usize].government)
			.add("selected", selected)
			.hex("rng", harness.game_rng());
		harness.check(&name, r);
		rivals += 1;
	}
	harness.require(rivals > 1, "Several AI rivals have cities");
}

pub fn test_revolution_choices(harness: &mut Harness) {
	// 0x00444a10 decrements an active timer before the random gate.
	// A successful roll reaches the government's original update slot.
	// The espionage save supplies both peaceful and wartime rulers.
	let cases = [
		("cooldown", "saves/rome_multiplayer.SAV", 5u32, 0u32),
		(
			"keeps_preferred_government",
			"saves/benchmark_civ3complete.SAV",
			2,
			0,
		),
		(
			"missed_roll_in_peace",
			"saves/xerxes_espionage.SAV",
			7,
			SEED,
		),
		("revolution_in_peace", "saves/xerxes_espionage.SAV", 7, 0),
		("revolution_in_war", "saves/xerxes_espionage.SAV", 4, 0),
	];
	for (name, save, ruler, game_seed) in cases {
		harness.load_save(save);
		let r = ruler as i32;
		harness.require(
			harness.gs.players[r as usize].city_count > 0
				&& harness.gs.game.human_players & (1 << ruler) == 0,
			"The saved ruler is an AI with cities",
		);
		let before = harness.gs.players[r as usize].government;
		let timer = harness.gs.players[r as usize].government_timer;
		let best = Leader::ai_best_government(&mut harness.gs, r);
		let wars = Leader::num_civs_at_war_with(&mut harness.gs, r, true);
		harness.set_game_rng(game_seed);
		harness.set_crt_rng(SEED);
		Leader::ai_revolution_upkeep(&mut harness.cx(), r);
		let leader = &harness.gs.players[r as usize];
		let rec = Record::new()
			.add("ruler", ruler)
			.add("wars", wars)
			.add("government_before", before)
			.add("preferred", best)
			.add("government_after", leader.government)
			.add("anarchy_turns", leader.anarchy_turns)
			.add("timer_before", timer)
			.add("timer_after", leader.government_timer)
			.hex("rng", harness.game_rng())
			.hex("crt_rng", harness.crt_rng());
		harness.check(name, rec);
	}
}

pub fn test_mobilization_choices(harness: &mut Harness) {
	// 0x00444b80 counts aggression by wartime rivals with cities on
	// the capital's landmass. In the Pacific save the relevant lead
	// is 11, so another 21 or 22 points straddle the threshold.
	let cases = [
		(
			"no_enabling_technology",
			"saves/iroquois_democracy_war_weary.SAV",
			4u32,
			1u32,
			0,
			false,
		),
		(
			"aggression_across_sea",
			"saves/pacific_stealth_attack.SAV",
			3,
			5,
			0,
			false,
		),
		(
			"at_aggression_threshold",
			"saves/pacific_stealth_attack.SAV",
			4,
			5,
			21,
			false,
		),
		(
			"over_aggression_threshold",
			"saves/pacific_stealth_attack.SAV",
			4,
			5,
			22,
			false,
		),
		(
			"over_threshold_during_anarchy",
			"saves/pacific_stealth_attack.SAV",
			4,
			5,
			22,
			true,
		),
	];
	for (name, save, ruler, rival, bombardments, revolution) in cases {
		harness.load_save(save);
		let (r, v) = (ruler as i32, rival as i32);
		let capital = find_city(&harness.gs, harness.gs.players[r as usize].capital);
		harness.require(
			capital.is_some()
				&& harness.gs.players[r as usize].at_war[rival as usize] != 0
				&& harness.gs.players[r as usize].mobilized == 0,
			"The saved ruler has a capital and is still unmobilized at war",
		);
		// Record the history the rule reads through the same one-point
		// aggression updates that city bombardments use (0x004a278c).
		for _ in 0..bombardments {
			Leader::count_aggression(&mut harness.gs, v, r, 1);
		}
		let (cx, cy) = city_xy(&harness.gs, capital.unwrap());
		let land = harness.gs.tiles[tile_at(&harness.gs, cx, cy)].continent() as u32;
		let aggression = harness.gs.players[r as usize].relations[rival as usize]
			[Leader::AGGRESSION as usize]
			- harness.gs.players[v as usize].relations[ruler as usize][Leader::AGGRESSION as usize];
		let knows_mobilization = Leader::has_tech_flag(&harness.gs, r, 0x20);
		harness.set_game_rng(if revolution { 0 } else { SEED });
		harness.set_crt_rng(SEED);
		if revolution {
			// The original AI enters its transition government at
			// 0x0055ce50 before the mobilization check excludes it.
			Leader::revolution(&mut harness.cx(), r);
			harness.require(
				harness.gs.players[r as usize].government
					== harness.gs.scenario.transition_government
					&& harness.gs.players[r as usize].anarchy_turns > 1,
				"The original starts a lasting AI revolution",
			);
		}
		Leader::ai_mobilization_upkeep(&mut harness.gs, r);
		let on_landmass = harness.gs.players[v as usize]
			.cities_on_landmass
			.as_ref()
			.unwrap()[land as i32 as usize];
		let rec = Record::new()
			.add("ruler", ruler)
			.add("rival", rival)
			.add("enabled", knows_mobilization)
			.add("aggression", aggression)
			.add("rival_cities_on_landmass", on_landmass)
			.add("mobilized", harness.gs.players[r as usize].mobilized)
			.hex("rng", harness.game_rng())
			.hex("crt_rng", harness.crt_rng());
		harness.check(name, rec);
	}
}

pub fn test_espionage_targets(harness: &mut Harness) {
	harness.load_save("saves/xerxes_rich_rivals_spies_propaganda.SAV");
	const GREECE: u32 = 7;
	const PERSIA: u32 = 1;
	const RIVAL: u32 = 4;
	let actor = GREECE as i32;
	harness.require(
		harness.gs.players[actor as usize].city_count > 0
			&& harness.gs.game.human_players & (1 << GREECE) == 0,
		"Greece is a surviving rival AI",
	);

	for id in [PERSIA, RIVAL] {
		let target = id as i32;
		harness.require(
			harness.gs.players[target as usize].city_count > 1
				&& harness.gs.players[actor as usize].contact[id as usize] & Leader::HAS_CONTACT
					!= 0,
			"The known target has several cities",
		);
		let name = format!("rival_{id}");
		harness.set_game_rng(SEED);
		harness.set_crt_rng(SEED);

		// The AI mission picks the city without asking for a choice
		// (espionage_start_sabotage, 0x00525ea0). Store the choice with
		// the current order, which controls the value of saved shields.
		let sabotage = Leader::ai_pick_city_to_sabotage_production(&mut harness.gs, target);
		let factory = find_city(&harness.gs, sabotage);
		harness.require(
			factory.is_some_and(|f| owner(&harness.gs, f) == target),
			"A rival city has production to sabotage",
		);
		let f = &harness.gs.cities[factory.unwrap()];
		let record = Record::new()
			.add("city", sabotage)
			.add("shields", f.shields)
			.add("order_type", f.order.r#type)
			.add("order", f.order.id)
			.hex("rng", harness.game_rng())
			.hex("crt_rng", harness.crt_rng());
		harness.check_in("player_ai_sabotage_target", "0x0044a800", &name, record);

		// The other choice uses population, distance and garrison
		// (player_ai_propaganda_target, 0x0044a630).
		let propaganda =
			Leader::ai_pick_city_to_initiate_propaganda(&mut harness.gs, actor, target);
		let audience = find_city(&harness.gs, propaganda);
		harness.require(
			audience.is_some_and(|a| owner(&harness.gs, a) == target),
			"Propaganda targets a rival city",
		);
		let record = Record::new()
			.add("city", propaganda)
			.add(
				"population",
				harness.gs.cities[audience.unwrap()].population.size,
			)
			.add(
				"capital",
				harness.gs.players[target as usize].capital == propaganda,
			)
			.hex("rng", harness.game_rng())
			.hex("crt_rng", harness.crt_rng());
		harness.check(&name, record);
	}
}

pub fn test_nearby_opponents(harness: &mut Harness) {
	harness.load_save("saves/rome_borders_buildings.SAV");
	let veii = super::city_list(&harness.gs)
		.into_iter()
		.find(|&c| named(&harness.gs, c, "Veii"));
	harness.require(veii.is_some(), "Veii is present next to Washington");
	let veii = veii.unwrap();
	let check = |harness: &mut Harness, city: CityRef, wartime: bool, name: &str| {
		// The city passes a 0x31 scan bound (city_ai_enough_defenders,
		// 0x00435260). The path search also requests the matched offset.
		let mut offset = 0;
		harness.set_game_rng(SEED);
		let (x, y) = city_xy(&harness.gs, city);
		let owner_id = owner(&harness.gs, city);
		let found = Leader::ai_check_for_enemy(
			&mut harness.gs,
			owner_id,
			x as u32,
			y as u32,
			true,
			wartime,
			false,
			false,
			false,
			0x31,
			&mut offset,
		) as u8
			!= 0;
		let r = Record::new()
			.add("city", harness.gs.cities[city].id)
			.add("found", found)
			.add("offset", offset)
			.hex("rng", harness.game_rng());
		harness.check(name, r);
	};
	check(harness, veii, false, "peaceful_neighbor");
	check(harness, veii, true, "peaceful_neighbor_excluded");
}

pub fn test_army_boarding(harness: &mut Harness) {
	harness.load_save("saves/rome_multiplayer.SAV");
	let port = city_at(&harness.gs, 29, 55);
	harness.require(
		port.is_some_and(|c| named(&harness.gs, c, "Madrid")),
		"Madrid is the saved Spanish port",
	);
	let port = port.unwrap();
	// The debug creator can place an Army and stock units in the same city
	// (0x004e6cb0). The ground AI tries to board an army before it looks
	// for a ship (0x00450af1, 0x00452941).
	let spawn = |h: &mut Harness, r#type: &str| {
		let unit = spawn_port_unit(h, port, r#type);
		h.require(unit.is_some(), "The port has the requested stock unit");
		h.gs.units[unit.unwrap()].id
	};
	let current = |gs: &GameState, id: i32| find_unit(gs, id).unwrap();
	let attacker = spawn(harness, "Modern Armor");
	spawn(harness, "Carrier");
	harness.set_game_rng(SEED);
	harness.set_crt_rng(SEED);
	// The original ground AI can ask for a carrier at its port
	// (0x00450e20, 0x00452b41). The stock aircraft-only ship has room but
	// cannot accept land units under the original Load rules (0x005c5bd0).
	let (px, py) = city_xy(&harness.gs, port);
	let a = current(&harness.gs, attacker);
	let carrier = Unit::ai_find_carrier(&mut harness.gs, a, px, py);
	let record = Record::new()
		.add("found", carrier.is_some())
		.hex("rng", harness.game_rng())
		.hex("crt_rng", harness.crt_rng());
	harness.check_in(
		"unit_ai_find_carrier",
		"0x0044d1d0",
		"aircraft_carrier_refuses_ground_unit",
		record,
	);
	let board = |harness: &mut Harness,
	             name: &str,
	             unit_id: i32,
	             first: Option<i32>,
	             second: Option<i32>| {
		harness.set_game_rng(SEED);
		harness.set_crt_rng(SEED);
		let unit = current(&harness.gs, unit_id);
		let boarded = Unit::ai_join_army(&mut harness.cx(), unit);
		let transport = harness.gs.units[unit].container;
		let cargo = if boarded {
			Unit::current_cargo(&harness.gs, current(&harness.gs, transport))
		} else {
			0
		};
		let record = Record::new()
			.add("boarded", boarded)
			.add("first", first == Some(transport))
			.add("second", second == Some(transport))
			.add("cargo", cargo)
			.hex("rng", harness.game_rng())
			.hex("crt_rng", harness.crt_rng());
		harness.check(name, record);
	};
	board(harness, "no_army_in_city", attacker, None, None);
	let first = spawn(harness, "Army");
	let second = spawn(harness, "Army");
	let capacity = Unit::cargo_capacity(&harness.gs, current(&harness.gs, second));
	harness.require(capacity > 2, "The stock Army can take at least three units");
	let load_member = |h: &mut Harness, name: &str| {
		let id = spawn(h, name);
		let (army, member) = (current(&h.gs, second), current(&h.gs, id));
		h.require(
			Unit::can_carry(&h.gs, army, member),
			"The army has room for the member",
		);
		Unit::board_transport(&mut h.cx(), member, army);
	};
	// An army's movement is its slowest member's plus a move
	// (0x005be470). The AI rejects a unit slower than the loaded army
	// (0x00466b30), so a Rifleman must join before the faster tanks.
	load_member(harness, "Rifleman");
	harness.require(
		Unit::max_move_points(&harness.gs, current(&harness.gs, attacker))
			>= Unit::max_move_points(&harness.gs, current(&harness.gs, second)),
		"The tank can keep pace with the loaded army",
	);
	board(
		harness,
		"prefers_army_with_one_member",
		attacker,
		Some(first),
		Some(second),
	);
	for _ in Unit::current_cargo(&harness.gs, current(&harness.gs, second))..capacity {
		load_member(harness, "Modern Armor");
	}
	harness.require(
		Unit::current_cargo(&harness.gs, current(&harness.gs, second)) == capacity,
		"The second army is full",
	);
	let tank = spawn(harness, "Modern Armor");
	board(
		harness,
		"full_army_is_skipped",
		tank,
		Some(first),
		Some(second),
	);
}

pub fn test_army_routes(harness: &mut Harness) {
	for fill_army in [false, true] {
		harness.load_save("saves/rome_multiplayer.SAV");
		let port = city_at(&harness.gs, 29, 55);
		harness.require(
			port.is_some_and(|c| {
				named(&harness.gs, c, "Madrid")
					&& harness.gs.game.human_players & (1u32 << harness.gs.cities[c].owner) == 0
			}),
			"Madrid belongs to a saved AI rival",
		);
		let port = port.unwrap();
		// The scenario's stock army and riflemen can be placed in the
		// port using the debug creator. Load each member through 0x005c5110.
		let army = spawn_port_unit(harness, port, "Army");
		harness.require(army.is_some(), "The allowed Army type exists");
		let army = army.unwrap();
		let capacity = Unit::cargo_capacity(&harness.gs, army);
		harness.require(capacity > 1, "An army has room for multiple land units");
		let count = if fill_army { capacity } else { capacity - 1 };
		for _ in 0..count {
			let member = spawn_port_unit(harness, port, "Rifleman");
			harness.require(
				member.is_some_and(|m| Unit::can_carry(&harness.gs, army, m)),
				"A Rifleman can join the army",
			);
			Unit::board_transport(&mut harness.cx(), member.unwrap(), army);
		}
		let goal = if fill_army {
			let route = (9..25).find_map(|i| {
				let (ax, ay) = xy(&harness.gs, army);
				let (x, y) = neighbor(&harness.gs, ax, ay, i);
				if !harness.gs.scenario.map.in_bounds(x, y) {
					return None;
				}
				let flags = PathFlag::KEEP_ARRAYS | PathFlag::MAY_ATTACK | PathFlag::NEW_PATH;
				let owner = harness.gs.units[army].owner;
				let step = PathManager::compute_path(
					&mut harness.cx(),
					ax,
					ay,
					x,
					y,
					Some(army),
					owner,
					flags,
					None,
				);
				(step > 0 && harness.gs.units[army].path_length != 0).then_some((step, (x, y)))
			});
			harness.require(
				route.is_some(),
				"The original path search (0x00580540) found a multi-step route",
			);
			let (step, to) = route.unwrap();
			// The search returns the first step and stores the rest. The
			// army takes that step before it can resume the stored route.
			Unit::ai_move_unit(&mut harness.cx(), army, step, false);
			let (ax, ay) = xy(&harness.gs, army);
			let (px, py) = city_xy(&harness.gs, port);
			harness.require(
				(ax != px || ay != py) && harness.gs.units[army].path_length > 0,
				"The full army took a step and has a route to resume",
			);
			Unit::upkeep(&mut harness.cx(), army);
			Some(to)
		} else {
			None
		};
		let (x_before, y_before) = xy(&harness.gs, army);
		let path_before = harness.gs.units[army].path_length;
		harness.set_game_rng(SEED);
		harness.set_crt_rng(SEED);
		// The original army move (0x004557d0) waits for a spare slot
		// to fill. A full army can consume the stored step.
		Unit::ai_army_move(&mut harness.cx(), army);
		let a = &harness.gs.units[army];
		let record = Record::new()
			.add("capacity", capacity)
			.add("carried", Unit::current_cargo(&harness.gs, army))
			.add("x_before", x_before)
			.add("y_before", y_before)
			.add("path_before", path_before)
			.add("x", a.x)
			.add("y", a.y)
			.add("at_goal", goal == Some((a.x, a.y)))
			.add("state", a.orders)
			.add("path_left", a.path_length)
			.hex("rng", harness.game_rng())
			.hex("crt_rng", harness.crt_rng());
		harness.check(
			if fill_army {
				"full_army_follows_its_path"
			} else {
				"army_waits_for_one_more_unit"
			},
			record,
		);
	}
}

pub fn test_captive_capital(harness: &mut Harness) {
	harness.load_save("saves/rome_princess_captured.SAV");
	let horse = find_unit(&harness.gs, 0);
	let flag = find_unit(&harness.gs, 14);
	let ok = match (horse, flag) {
		(Some(hu), Some(f)) => {
			let (a, b) = (&harness.gs.units[hu], &harness.gs.units[f]);
			a.owner == 3
				&& b.owner == 3
				&& a.x == b.x
				&& a.y == b.y
				&& Unit::has_ability(&harness.gs, f, UnitPrototype::FLAG_UNIT as i32)
		}
		_ => false,
	};
	harness.require(
		ok,
		"The Chinese Horseman shares the tile with the captured Roman Princess",
	);
	let (horse, flag) = (horse.unwrap(), flag.unwrap());
	harness.require(
		harness.gs.units[horse].princess_race == -1,
		"The Horseman is not already carrying a captive",
	);
	let capital = find_city(
		&harness.gs,
		harness.gs.players[harness.gs.units[horse].owner as usize].capital,
	);
	harness.require(
		capital.is_some_and(|c| named(&harness.gs, c, "Beijing")),
		"The Chinese capital is available",
	);

	harness.require(
		harness.gs.scenario.game_setup.capture_any_flag == 0,
		"The original saved rules forbid carrying any flag",
	);
	// The game's BIQ reader accepts capture_any_flag (0x005e26e0).
	// The original capture at 0x005b6ce0 creates the same separate
	// Princess for China with either setting, since its race is Roman.
	let default_allows = Unit::can_capture_flag(&harness.gs, horse);
	let rules = RuleEdits::new(harness);
	rules.set(
		harness,
		|gs| &mut gs.scenario.game_setup.capture_any_flag,
		1,
	);
	let custom_allows = Unit::can_capture_flag(&harness.gs, horse);
	harness.require(
		custom_allows,
		"The custom BIQ setting allows the Horseman to carry this flag",
	);
	let (race, r#type) = (harness.gs.units[flag].race, harness.gs.units[flag].r#type);

	Unit::upkeep(&mut harness.cx(), horse);
	harness.set_game_rng(SEED);
	harness.set_crt_rng(SEED);
	Unit::capture_flag(&mut harness.cx(), horse);
	let unit = &harness.gs.units[horse];
	let record = Record::new()
		.add("default_allows", default_allows)
		.add("custom_allows", custom_allows)
		.add("flag_removed", find_unit(&harness.gs, 14).is_none())
		.add(
			"carrying_original",
			i32::from(unit.princess_race) == race && i32::from(unit.princess_type) == r#type,
		)
		.hex("rng", harness.game_rng())
		.hex("crt_rng", harness.crt_rng());
	harness.check("take_captured_princess_in_custom_rules", record);
	// The original Capture the Princess path (0x0044f040) seeks the
	// captor's capital. Reverse Capture the Flag dispatches elsewhere.
	let routed = Unit::ai_handle_princess(&mut harness.cx(), horse);
	let unit = &harness.gs.units[horse];
	let record = Record::new()
		.add("routed", routed)
		.add("x", unit.x)
		.add("y", unit.y)
		.add("moves_used", unit.moves_used)
		.add("state", unit.orders)
		.hex("rng", harness.game_rng())
		.hex("crt_rng", harness.crt_rng());
	harness.check_in(
		"unit_ai_handle_princess",
		"0x0044f040",
		"head_for_beijing_with_the_princess",
		record,
	);
	rules.restore(harness);
}

pub fn test_settler_boarding(harness: &mut Harness) {
	let samples = [
		("boards_after_local_claims", true, false, false),
		("searches_landmass_without_transport", false, false, false),
		("walks_to_transport_in_madrid", true, true, false),
		("walks_to_site_without_transport", false, true, false),
		("follows_stored_site_path", false, true, true),
	];
	for (sample_name, with_ship, outside_port, follow_path) in samples {
		harness.load_save("saves/rome_multiplayer.SAV");
		let edits = RuleEdits::new(harness);
		if follow_path {
			harness.require(
				type_name_is(&harness.gs, 0, "Settler"),
				"The rules have the stock Settler",
			);
			// BIQ PRTO records can give both units four moves (0x005e54b0).
			// The settler can use its stored path while its escort keeps pace.
			edits.set(
				harness,
				|gs| &mut gs.scenario.unit_types.as_mut().unwrap()[0].movement,
				4,
			);
			harness.require(
				type_name_is(&harness.gs, 124, "Rifleman"),
				"The rules have the stock Rifleman",
			);
			edits.set(
				harness,
				|gs| &mut gs.scenario.unit_types.as_mut().unwrap()[124].movement,
				4,
			);
		}
		let port = city_at(&harness.gs, 29, 55);
		harness.require(
			port.is_some_and(|c| {
				named(&harness.gs, c, "Madrid")
					&& harness.gs.game.human_players & (1u32 << harness.gs.cities[c].owner) == 0
			}),
			"Madrid belongs to a saved AI rival",
		);
		let port = port.unwrap();
		// The debug creator can place the stock units in Madrid. The first
		// three escorted settlers claim the sites within reach. The next
		// searches for a ship before looking over the whole landmass (0x0045f630).
		let ship = if with_ship {
			spawn_port_unit(harness, port, "Transport")
		} else {
			None
		};
		harness.require(
			!with_ship || ship.is_some(),
			"Madrid has an empty transport",
		);
		let cases = ["first_claim", "second_claim", "third_claim", sample_name];
		for (i, case) in cases.into_iter().enumerate() {
			let starts_outside = outside_port && i == 3;
			let (px, py) = city_xy(&harness.gs, port);
			let (x, y) = if starts_outside { (30, 54) } else { (px, py) };
			let spawn = |h: &mut Harness, name: &str, r#type: i32| -> Option<UnitRef> {
				if !starts_outside {
					return spawn_port_unit(h, port, name);
				}
				h.require(
					type_name_is(&h.gs, r#type, name),
					"The scenario has the stock settler and rifleman",
				);
				let owner_id = owner(&h.gs, port);
				Leader::spawn_unit(&mut h.cx(), owner_id, r#type, x, y, -1, -1, 1, 0, -1)
			};
			if starts_outside {
				// The adjacent empty land can hold the last pair. The ship
				// search can then find Madrid as another tile (0x0045fbc0).
				let here = &harness.gs.tiles[tile_at(&harness.gs, x, y)];
				let harbour = &harness.gs.tiles[tile_at(&harness.gs, px, py)];
				harness.require(
					!here.is_water()
						&& here.stack_index == -1
						&& here.continent() == harbour.continent(),
					"The settler starts on open land beside Madrid",
				);
			}
			let settler = spawn(harness, "Settler", 0);
			let guard = spawn(harness, "Rifleman", 124);
			let escorts = match (settler, guard) {
				(Some(s), Some(g)) => {
					Unit::ai_protect_plan(&mut harness.cx(), g, 13, false, false, false)
						&& harness.gs.units[g].protected_unit_id == harness.gs.units[s].id
				}
				_ => false,
			};
			harness.require(escorts, "A rifleman joins the settler as escort");
			let (settler, guard) = (settler.unwrap(), guard.unwrap());
			let id = harness.gs.units[settler].id;
			harness.set_game_rng(SEED);
			harness.set_crt_rng(SEED);
			Unit::ai_settle_move(&mut harness.cx(), settler);
			let after = find_unit(&harness.gs, id);
			harness.require(after.is_some(), "The settler survives choosing where to go");
			let after = after.unwrap();
			if i < 3 && (!with_ship || outside_port) {
				continue;
			}
			if follow_path {
				// Between dispatches the unit turn runs each escort (0x00467130).
				Unit::ai_take_turn(&mut harness.cx(), guard);
				harness.require(
					xy(&harness.gs, guard) == xy(&harness.gs, after),
					"The assigned rifleman follows the settler's first step",
				);
				harness.require(
					Unit::moves_left(&harness.gs, guard) > 0,
					"The escort can still move after following the first step",
				);
				let (from_x, from_y) = xy(&harness.gs, after);
				let (goal_x, goal_y) = (
					harness.gs.units[after].ai_target_x,
					harness.gs.units[after].ai_target_y,
				);
				let path = harness.gs.units[after].path_length;
				harness.require(
					path > 0 && Unit::moves_left(&harness.gs, after) > 0,
					"The first step leaves a stored route and movement",
				);
				// 0x0045f630 uses the direction from 0x005b3290 before
				// choosing any new route. A normal turn dispatches again.
				Unit::ai_settle_move(&mut harness.cx(), after);
				let a = &harness.gs.units[after];
				harness.require(
					a.path_length == path - 1 && (a.x != from_x || a.y != from_y),
					"The next original pass uses one stored step",
				);
				let a = &harness.gs.units[after];
				let r = Record::new()
					.add("from_x", from_x)
					.add("from_y", from_y)
					.add("goal_x", goal_x)
					.add("goal_y", goal_y)
					.add("x", a.x)
					.add("y", a.y)
					.add(
						"same_target",
						a.ai_target_x == goal_x && a.ai_target_y == goal_y,
					)
					.add("path_before", path)
					.add("path_after", a.path_length)
					.hex("rng", harness.game_rng())
					.hex("crt_rng", harness.crt_rng());
				harness.check(sample_name, r);
				continue;
			}
			let a = &harness.gs.units[after];
			let mut record = Record::new();
			if starts_outside {
				record = record
					.add("start_x", x)
					.add("start_y", y)
					.add("at_port", a.x == px && a.y == py);
			}
			let aboard = ship.is_some_and(|s| a.container == harness.gs.units[s].id);
			let player_record = record
				.add("x", a.x)
				.add("y", a.y)
				.add("target_x", a.ai_target_x)
				.add("target_y", a.ai_target_y)
				.add("aboard", aboard)
				.add("state", a.orders)
				.hex("rng", harness.game_rng())
				.hex("crt_rng", harness.crt_rng());
			harness.check(case, player_record);
		}
		edits.restore(harness);
	}
}

pub fn test_settler_on_site(harness: &mut Harness) {
	let cases = [
		("founds_at_best_local_site", 23, 57, true),
		("seeks_escort_at_best_site", 23, 57, false),
		("fortifies_without_escort", 30, 48, false),
	];
	for (name, x, y, escorted) in cases {
		harness.load_save("saves/rome_multiplayer.SAV");
		let madrid = city_at(&harness.gs, 29, 55);
		harness.require(
			madrid.is_some_and(|c| named(&harness.gs, c, "Madrid")),
			"Madrid is Spain's city in the fixture",
		);
		let spain = owner(&harness.gs, madrid.unwrap());
		const SETTLER_TYPE: i32 = 0;
		const RIFLEMAN_TYPE: i32 = 124;
		harness.require(
			type_name_is(&harness.gs, SETTLER_TYPE, "Settler")
				&& type_name_is(&harness.gs, RIFLEMAN_TYPE, "Rifleman"),
			"The scenario has both stock unit types",
		);
		// Each tile is a reachable claim of the Madrid settlers above.
		// The debug creator can place these stock units there (0x004e6cb0).
		let settler = Leader::spawn_unit(
			&mut harness.cx(),
			spain,
			SETTLER_TYPE,
			x,
			y,
			-1,
			-1,
			0,
			0,
			-1,
		);
		let guard = Leader::spawn_unit(
			&mut harness.cx(),
			spain,
			RIFLEMAN_TYPE,
			x,
			y,
			-1,
			-1,
			0,
			0,
			-1,
		);
		harness.require(
			settler.is_some() && guard.is_some(),
			"The settler and rifleman start on the tile",
		);
		let (settler, guard) = (settler.unwrap(), guard.unwrap());
		if escorted {
			let joined = Unit::ai_protect_plan(&mut harness.cx(), guard, 13, false, false, false)
				&& harness.gs.units[guard].protected_unit_id == harness.gs.units[settler].id;
			harness.require(joined, "The rifleman joins as the settler's escort");
		}
		Unit::ai_exit_transport(&mut harness.gs, settler, x, y);
		let id = harness.gs.units[settler].id;
		let old_city_count = harness.gs.players[spain as usize].city_count;
		harness.set_game_rng(SEED);
		harness.set_crt_rng(SEED);
		// The original scans for danger before founding at its best tile
		// (0x0045f93c), and can wait for an escort or fortify (0x0045f9d5).
		Unit::ai_settle_move(&mut harness.cx(), settler);
		let after = find_unit(&harness.gs, id);
		let founded = city_at(&harness.gs, x, y);
		let gs = &*harness.gs;
		let field = |f: fn(&Unit) -> i32| after.map_or(-1, |a| f(&gs.units[a]));
		let record = Record::new()
			.add(
				"cities_added",
				gs.players[spain as usize].city_count - old_city_count,
			)
			.add(
				"founds_here",
				founded.is_some_and(|c| owner(gs, c) == gs.players[spain as usize].id),
			)
			.add("settler_survives", after.is_some())
			.add("x", field(|u| u.x))
			.add("y", field(|u| u.y))
			.add("state", field(|u| u.orders))
			.hex("rng", harness.game_rng())
			.hex("crt_rng", harness.crt_rng());
		harness.check(name, record);
	}
}

#[derive(Clone, Copy, PartialEq, Eq)]
enum Escort {
	Absent,
	Ready,
	Spent,
}

pub fn test_settler_transport(harness: &mut Harness) {
	let cases = [
		("without_naval_escort", Escort::Absent),
		("with_naval_escort", Escort::Ready),
		("waits_for_spent_naval_escort", Escort::Spent),
	];
	for (name, escort) in cases {
		harness.load_save("saves/rome_multiplayer.SAV");
		let port = city_at(&harness.gs, 29, 55);
		harness.require(
			port.is_some_and(|c| {
				named(&harness.gs, c, "Madrid")
					&& harness.gs.game.human_players & (1u32 << harness.gs.cities[c].owner) == 0
			}),
			"Madrid belongs to a saved AI rival",
		);
		let port = port.unwrap();
		let (px, py) = city_xy(&harness.gs, port);
		let (mut direction, mut sea) = (0, 0);
		let is_port = Civ3World::sea_direction(
			&harness.gs,
			px,
			py,
			owner(&harness.gs, port),
			Some(&mut direction),
			Some(&mut sea),
		);
		harness.require(is_port && direction > 0, "Madrid is a port");
		// Shift+F1 can place the stock transport and passengers in a
		// coastal city. The game's load order keeps them on the ship.
		let ship = spawn_port_unit(harness, port, "Transport");
		let settler = spawn_port_unit(harness, port, "Settler");
		harness.require(
			matches!((ship, settler), (Some(s), Some(p)) if Unit::can_carry(&harness.gs, s, p)),
			"The transport can take its settler",
		);
		let (ship, settler) = (ship.unwrap(), settler.unwrap());
		Unit::board_transport(&mut harness.cx(), settler, ship);
		let rifleman = spawn_port_unit(harness, port, "Rifleman");
		harness.require(
			rifleman.is_some_and(|r| Unit::can_carry(&harness.gs, ship, r)),
			"The transport has room for a defender",
		);
		Unit::board_transport(&mut harness.cx(), rifleman.unwrap(), ship);
		if escort != Escort::Absent {
			let destroyer = spawn_port_unit(harness, port, "Destroyer");
			// The naval combat AI's last escort search allows a
			// transport that is still at its port (ai_naval_power_move).
			let joined = destroyer.is_some_and(|d| {
				Unit::ai_protect_plan(&mut harness.cx(), d, 10, false, false, false)
					&& harness.gs.units[d].protected_unit_id == harness.gs.units[ship].id
			});
			harness.require(joined, "A destroyer joins the transport as escort");
			let destroyer = destroyer.unwrap();
			if escort == Escort::Spent {
				// Skip Turn uses the escort's movement (0x005beae0).
				// The transport checks that allowance at 0x0044e520.
				Unit::skip_turn(&mut harness.gs, destroyer);
				harness.require(
					Unit::moves_left(&harness.gs, destroyer) == 0
						&& harness.gs.units[destroyer].protected_unit_id
							== harness.gs.units[ship].id,
					"The destroyer remains assigned after using its movement",
				);
			}
		}
		let (ship_id, settler_id) = (harness.gs.units[ship].id, harness.gs.units[settler].id);
		harness.set_game_rng(SEED);
		harness.set_crt_rng(SEED);
		// The fleet AI at 0x0045a170 chooses a landing coast only
		// after checking the settler and its military passengers.
		Unit::ai_naval_transport_move(&mut harness.cx(), ship);
		let after = find_unit(&harness.gs, ship_id);
		let passenger = find_unit(&harness.gs, settler_id);
		harness.require(
			after.is_some() && passenger.is_some(),
			"The transport and settler survive the port move",
		);
		let (after, passenger) = (after.unwrap(), passenger.unwrap());
		let a = &harness.gs.units[after];
		let record = Record::new()
			.add("port", super::city_name(&harness.gs, port))
			.add("x", a.x)
			.add("y", a.y)
			.add("target_x", a.ai_target_x)
			.add("target_y", a.ai_target_y)
			.add("state", a.orders)
			.add("carried", Unit::current_cargo(&harness.gs, after))
			.add(
				"settler_aboard",
				harness.gs.units[passenger].container == ship_id,
			)
			.add(
				"requires_escort",
				Unit::has_ability(&harness.gs, after, 0x1e),
			)
			.hex("rng", harness.game_rng())
			.hex("crt_rng", harness.crt_rng());
		harness.check(name, record);
		if escort == Escort::Ready {
			let (x, y) = (
				harness.gs.units[after].ai_target_x,
				harness.gs.units[after].ai_target_y,
			);
			harness.require(
				harness.gs.scenario.map.in_bounds(x, y),
				"The escorted ship sets a landing target",
			);
			let next = spawn_port_unit(harness, port, "Settler");
			harness.require(next.is_some(), "The next settler can start at the port");
			// 0x0044d450 counts founding passengers when another
			// unit checks the claimed coast.
			let own = Unit::site_unclaimed(&mut harness.gs, after, x, y);
			let other = Unit::site_unclaimed(&mut harness.gs, next.unwrap(), x, y);
			let record = Record::new()
				.add("x", x)
				.add("y", y)
				.add("own_claim_ignored", own)
				.add("other_claim_ignored", other)
				.hex("rng", harness.game_rng());
			harness.check_in(
				"unit_site_unclaimed",
				"0x0044d450",
				"coast_claimed_by_transport",
				record,
			);
		}
	}
}

pub fn test_escort_scores(harness: &mut Harness) {
	harness.load_save("saves/rome_unit_actions.SAV");
	let check = |h: &mut Harness, unit: UnitRef, name: &str| {
		// Both methods floor weak defences. Worth also counts transport
		// capacity and passengers (`civ3_game::ai::ai_units`, slots 0x18
		// and 0x1c).
		h.set_game_rng(SEED);
		let worth = Unit::ai_required_protection_value(&mut h.gs, unit);
		let strength = Unit::ai_provided_protection_value(&mut h.gs, unit);
		let prototype = scenario::unit_type(&h.gs, h.gs.units[unit].r#type);
		let record = Record::new()
			.add("defence", prototype.defence)
			.add("air_defence", prototype.air_defence)
			.add("capacity", prototype.capacity)
			.add("worth", worth)
			.add("strength", strength)
			.hex("rng", h.game_rng());
		h.check(name, record);
	};
	let mut recorded = 0u32;
	for id in 0..=harness.gs.unit_list.last {
		let Some(unit) = find_unit(&harness.gs, id) else {
			continue;
		};
		let prototype = scenario::unit_type(&harness.gs, harness.gs.units[unit].r#type);
		let kind = if prototype.capacity > 0 {
			0
		} else if prototype.defence == 0 {
			1
		} else if prototype.air_defence >= 2 {
			2
		} else {
			3
		};
		if recorded & (1 << kind) != 0 {
			continue;
		}
		recorded |= 1 << kind;
		check(harness, unit, &format!("unit_{id}"));
	}
	if recorded & (1 << 2) == 0 {
		let capital = find_city(&harness.gs, harness.gs.players[1].capital);
		harness.require(capital.is_some(), "Rome has a capital");
		let (cx, cy) = city_xy(&harness.gs, capital.unwrap());
		if let Some(id) = type_named(&harness.gs, "Flak") {
			// Rome knows Flight in the save. The debug unit creator
			// (Shift+F1) can place the stock Flak at its capital.
			let flak = Leader::spawn_unit(&mut harness.cx(), 1, id, cx, cy, -1, -1, 1, 0, -1);
			harness.require(
				flak.is_some() && scenario::unit_type(&harness.gs, id).air_defence >= 2,
				"The standard Flak has air defence",
			);
			check(harness, flak.unwrap(), "flak");
			recorded |= 1 << 2;
		}
	}
	harness.require(
		recorded == 0xf,
		"The cases exercise transports, unarmed units, ordinary defenders and air defence",
	);
}

/// A barbarian Warrior beside a lone enemy unit on open land, the enemy on
/// each of its eight neighbours in turn, as Warrior and as Spearman. The
/// barbarians' move (0x0044fae0) attacks a neighbour of certain odds
/// (0x400) only; failing that its nearest-enemy search, which takes each
/// tile's y offset from its x offset, sees only the (+d, +d) and (-d, -d)
/// diagonal, so an enemy there is attacked whatever the odds.
pub fn test_barbarian_diagonal_attack(harness: &mut Harness) {
	let save = "saves/persia_before_first_city.SAV";
	harness.load_save(save);
	let human = (1..32).find(|&p| harness.gs.game.human_players & (1u32 << p) != 0);
	harness.require(human.is_some(), "The save has a human player");
	let human = human.unwrap();
	harness.require(
		harness.gs.players[0].at_war[human as usize] != 0,
		"The barbarians are at war with the human player",
	);
	harness.require(
		city_list_empty(&harness.gs),
		"No city stands yet, so the barbarian seeks none",
	);
	// A land tile whose eight neighbours are of its landmass, and whose
	// 168 tiles around, those the nearest-enemy search scans, hold no unit,
	// camp or goody hut.
	let gs = &*harness.gs;
	let map = &gs.scenario.map;
	let site = (8..map.height - 8)
		.flat_map(|y| (8..map.width - 8).map(move |x| (x, y)))
		.filter(|&(x, y)| (x + y) & 1 == 0)
		.find(|&(x, y)| {
			let here = &gs.tiles[tile_at(gs, x, y)];
			if here.is_water() {
				return false;
			}
			let land = here.continent();
			(0..0xa9).all(|n| {
				let (nx, ny) = neighbor(gs, x, y, n);
				if !map.in_bounds(nx, ny) {
					return false;
				}
				let tile = &gs.tiles[tile_at(gs, nx, ny)];
				occupier_at(gs, nx, ny, -1, false) == -1
					&& !tile.has_barbarian_camp(0)
					&& !tile.has_goody_hut(0)
					&& (n >= 9 || (!tile.is_water() && tile.continent() == land))
			})
		});
	harness.require(site.is_some(), "An empty stretch of land exists");
	let (x, y) = site.unwrap();
	let barbarian_type = harness.gs.scenario.rules.basic_barbarian;
	// The patrol that follows a failed search steps at random, into the
	// enemy where it draws its tile, so each case runs on several seeds:
	// the diagonal's attack is every seed's.
	let seeds = [SEED, 0x1234_5678, 0x0bad_f00d, 0x2468_ace0];
	for defender in ["Warrior", "Spearman"] {
		for n in 1..9 {
			let (dx, dy) = neighbor_offset(n);
			let mut odds = 0;
			let mut attacks = 0;
			let mut barbarian_wins = 0;
			for s in seeds {
				harness.load_save(save);
				let defender_type = type_named(&harness.gs, defender);
				harness.require(defender_type.is_some(), "The defender's type exists");
				let defender_type = defender_type.unwrap();
				let enemy = Leader::spawn_unit(
					&mut harness.cx(),
					human,
					defender_type,
					x + dx,
					y + dy,
					-1,
					-1,
					0,
					0,
					-1,
				);
				let barbarian = Leader::spawn_unit(
					&mut harness.cx(),
					0,
					barbarian_type,
					x,
					y,
					-1,
					-1,
					0,
					0,
					-1,
				);
				harness.require(
					enemy.is_some() && barbarian.is_some(),
					"Both units are placed",
				);
				let (enemy, barbarian) = (enemy.unwrap(), barbarian.unwrap());
				let (enemy_id, barbarian_id) =
					(harness.gs.units[enemy].id, harness.gs.units[barbarian].id);
				odds = BattleManager::attack_odds(&mut harness.cx(), barbarian, x + dx, y + dy);
				harness.set_game_rng(s);
				harness.set_crt_rng(s);
				Unit::ai_barbarian_move(&mut harness.cx(), barbarian);
				let barbarian_left = find_unit(&harness.gs, barbarian_id).is_some();
				let enemy_left = find_unit(&harness.gs, enemy_id).is_some();
				attacks += i32::from(!barbarian_left || !enemy_left);
				barbarian_wins += i32::from(!enemy_left);
			}
			let record = Record::new()
				.add("dx", dx)
				.add("dy", dy)
				.add("odds", odds)
				.add("seeds", seeds.len())
				.add("attacks", attacks)
				.add("barbarian_wins", barbarian_wins);
			let offset = |v: i32| v.to_string().replace('-', "minus_");
			harness.check(
				format!(
					"{}_at_{}_{}",
					defender.to_lowercase(),
					offset(dx),
					offset(dy)
				),
				record,
			);
		}
	}
}

fn city_list_empty(gs: &GameState) -> bool {
	(0..=gs.city_list.last).all(|id| find_city(gs, id).is_none())
}
