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

pub fn test_air_risk(h: &mut Harness) {
	h.load_save("saves/rome_sam_interception.SAV");
	let washington = city_at(&h.gs, 48, 56);
	let sam = washington.is_some_and(|c| named(&h.gs, c, "Washington"))
		&& City::air_defence(&mut h.gs, washington.unwrap()) > 0;
	h.require(sam, "Washington has a SAM battery");
	let washington = washington.unwrap();
	let first_aircraft = |gs: &GameState, o: i32, name: &str| {
		(0..=gs.unit_list.last)
			.filter_map(|id| find_unit(gs, id))
			.find(|&u| gs.units[u].owner == o && unit_named(gs, u, name))
	};
	let wowner = owner(&h.gs, washington);
	let bomber = first_aircraft(&h.gs, 1, "Bomber");
	let fighter = first_aircraft(&h.gs, 1, "Fighter");
	let interceptor = first_aircraft(&h.gs, wowner, "Jet Fighter");
	h.require(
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
	let (wx, wy) = city_xy(&h.gs, washington);
	threat(h, "airfield_at_peace");
	danger(h, "peace", wx, wy);
	Leader::declare_war(&mut h.cx(), 1, wowner, 0);
	threat(h, "airfield_at_war");
	danger(h, "sam_in_war", wx, wy);
	// `civ3_ui::main::main_screen_orders` uses this state for the Air
	// Superiority order.
	Unit::set_orders(&mut h.cx(), interceptor, Unit::AIR_SUPERIORITY);
	danger(h, "sam_and_interceptor", wx, wy);
	danger(h, "interceptor_without_sam", 46, 56);
	danger(h, "beyond_interceptor_range", 38, 54);
}

pub fn test_telepad_positions(h: &mut Harness) {
	for (name, y, shares_tile) in [
		("scout_seeks_better_tile", 25, false),
		("another_telepad_reduces_value", 25, true),
		("no_better_reachable_tile", 33, false),
	] {
		h.load_save("saves/aztecs_telepads.SAV");
		const SCOUT_TYPE: i32 = 2;
		const X: i32 = 27;
		const RIVAL: i32 = 3;
		let t = scenario::unit_type(&h.gs, SCOUT_TYPE);
		h.require(
			t.name.view() == b"Scout"
				&& t.actions[UnitPrototype::SPECIAL_ACTIONS as usize] & 0x4000 != 0,
			"This scenario's Scout is a telepad",
		);
		// The explorer checks for a better tile when it carries the telepad
		// action (0x004556e6). The debug unit creator can put two of the
		// same player's Scouts on one tile (0x004e6cb0).
		let spawn_scout = |h: &mut Harness| {
			Leader::spawn_unit(&mut h.cx(), RIVAL, SCOUT_TYPE, X, y, -1, -1, 0, 0, -1)
		};
		if shares_tile {
			let first = spawn_scout(h);
			h.require(first.is_some(), "An existing telepad shares the tile");
		}
		let scout = spawn_scout(h);
		h.require(scout.is_some(), "The rival Scout exists");
		let scout = scout.unwrap();
		h.set_game_rng(SEED);
		h.set_crt_rng(SEED);
		let (sx, sy) = xy(&h.gs, scout);
		let current = Unit::ai_telepad_value(&mut h.gs, scout, sx, sy);
		let chosen = Unit::ai_seek_best_tile(&mut h.cx(), scout);
		let (gx, gy) = (h.gs.units[scout].goto_x, h.gs.units[scout].goto_y);
		let value = if chosen {
			Unit::ai_telepad_value(&mut h.gs, scout, gx, gy)
		} else {
			-1
		};
		let r = Record::new()
			.add("current_value", current)
			.add("chosen", chosen)
			.add("state", h.gs.units[scout].orders)
			.add("target_x", gx)
			.add("target_y", gy)
			.add("target_value", value)
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check(name, r);
	}
}

pub fn test_city_targets(h: &mut Harness) {
	for (name, save, wartime) in [
		("peace", "saves/benchmark_civ3complete.SAV", false),
		("war", "saves/doomstacked_gog.SAV", true),
	] {
		h.load_save(save);
		let capital = find_city(&h.gs, h.gs.players[1].capital);
		h.require(capital.is_some(), "The human ruler's capital is present");
		let (cx, cy) = city_xy(&h.gs, capital.unwrap());
		let landmass = i32::from(h.gs.tiles[tile_at(&h.gs, cx, cy)].continent());
		let human_id = h.gs.players[1].id;
		let game = &h.gs.game;
		let rival = (2..Leader::COUNT as i32).find(|&id| {
			let c = &h.gs.players[id as usize];
			game.active_players & (1 << id) != 0
				&& game.human_players & (1 << id) == 0
				&& c.city_count > 0
				&& (c.at_war[human_id as usize] != 0) == wartime
		});
		h.require(rival.is_some(), "A saved AI has the expected war relation");
		let rival = rival.unwrap();
		// Both selectors consider rivals at war or under a war plan.
		// 0x004487f0 ranks by defence, 0x00443f80 also weighs the attack.
		h.set_game_rng(SEED);
		let weakest = Leader::ai_least_defended_city(&mut h.gs, rival, landmass);
		let best = Leader::ai_calculate_offensive_target(&mut h.gs, rival, landmass);
		let r = Record::new()
			.add("rival", h.gs.players[rival as usize].id)
			.add("landmass", landmass)
			.add("weakest", weakest)
			.add("best", best)
			.hex("rng", h.game_rng());
		h.check(name, r);
	}
}

pub fn test_leader_choices(h: &mut Harness) {
	h.load_save("saves/rome_unit_actions.SAV");
	let mut leaders = 0;
	for id in 0..=h.gs.unit_list.last {
		let Some(unit) = find_unit(&h.gs, id) else {
			continue;
		};
		if h.gs.units[unit].owner != 1
			|| !Unit::has_ability(&h.gs, unit, UnitPrototype::GREAT_LEADER as i32)
		{
			continue;
		}
		// This fixture has a leader of each original kind, in a city
		// with enough cities in its empire to support an army.
		h.set_game_rng(SEED);
		let army = Unit::ai_can_form_army(&mut h.gs, unit);
		let science = Unit::ai_can_start_science_age(&mut h.gs, unit);
		let r = Record::new()
			.add("kind", h.gs.units[unit].leader_kind)
			.add("form_army", army)
			.add("start_science_age", science)
			.hex("rng", h.game_rng());
		h.check(format!("leader_{id}"), r);
		leaders += 1;
	}
	h.require(
		leaders == 3,
		"Saved military, scientific, and kindless leaders present",
	);
}

pub fn test_government_choices(h: &mut Harness) {
	h.load_save("saves/benchmark_civ3complete.SAV");
	let mut rivals = 0;
	for id in 1..Leader::COUNT as i32 {
		let game = &h.gs.game;
		if game.active_players & (1 << id) == 0 || game.human_players & (1 << id) != 0 {
			continue;
		}
		if h.gs.players[id as usize].city_count == 0 {
			continue;
		}
		// player_best_government skips anarchy and types the rival has
		// yet to research. Compare each eligible type's score as well as
		// the final choice (`civ3_game::ai::player_ai`).
		h.set_game_rng(SEED);
		let name = format!("rival_{id}");
		for i in 0..h.gs.scenario.government_count {
			let required = scenario::government(&h.gs, i).required_tech;
			if i == h.gs.scenario.transition_government || !Leader::has_tech(&h.gs, id, required) {
				continue;
			}
			let value = Leader::ai_government_value(&mut h.gs, id, i);
			let r = Record::new().add("value", value).hex("rng", h.game_rng());
			h.check_in(
				"leader_ai_government_value",
				"0x004446c0",
				format!("{name}_gov_{i}"),
				r,
			);
		}
		let selected = Leader::ai_best_government(&mut h.gs, id);
		let r = Record::new()
			.add("government", h.gs.players[id as usize].government)
			.add("selected", selected)
			.hex("rng", h.game_rng());
		h.check(&name, r);
		rivals += 1;
	}
	h.require(rivals > 1, "Several AI rivals have cities");
}

pub fn test_revolution_choices(h: &mut Harness) {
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
		h.load_save(save);
		let r = ruler as i32;
		h.require(
			h.gs.players[r as usize].city_count > 0 && h.gs.game.human_players & (1 << ruler) == 0,
			"The saved ruler is an AI with cities",
		);
		let before = h.gs.players[r as usize].government;
		let timer = h.gs.players[r as usize].government_timer;
		let best = Leader::ai_best_government(&mut h.gs, r);
		let wars = Leader::num_civs_at_war_with(&mut h.gs, r, true);
		h.set_game_rng(game_seed);
		h.set_crt_rng(SEED);
		Leader::ai_revolution_upkeep(&mut h.cx(), r);
		let p = &h.gs.players[r as usize];
		let rec = Record::new()
			.add("ruler", ruler)
			.add("wars", wars)
			.add("government_before", before)
			.add("preferred", best)
			.add("government_after", p.government)
			.add("anarchy_turns", p.anarchy_turns)
			.add("timer_before", timer)
			.add("timer_after", p.government_timer)
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check(name, rec);
	}
}

pub fn test_mobilization_choices(h: &mut Harness) {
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
		h.load_save(save);
		let (r, v) = (ruler as i32, rival as i32);
		let capital = find_city(&h.gs, h.gs.players[r as usize].capital);
		h.require(
			capital.is_some()
				&& h.gs.players[r as usize].at_war[rival as usize] != 0
				&& h.gs.players[r as usize].mobilized == 0,
			"The saved ruler has a capital and is still unmobilized at war",
		);
		// Record the history the rule reads through the same one-point
		// aggression updates that city bombardments use (0x004a278c).
		for _ in 0..bombardments {
			Leader::count_aggression(&mut h.gs, v, r, 1);
		}
		let (cx, cy) = city_xy(&h.gs, capital.unwrap());
		let land = h.gs.tiles[tile_at(&h.gs, cx, cy)].continent() as u32;
		let aggression = h.gs.players[r as usize].relations[rival as usize]
			[Leader::AGGRESSION as usize]
			- h.gs.players[v as usize].relations[ruler as usize][Leader::AGGRESSION as usize];
		let knows_mobilization = Leader::has_tech_flag(&h.gs, r, 0x20);
		h.set_game_rng(if revolution { 0 } else { SEED });
		h.set_crt_rng(SEED);
		if revolution {
			// The original AI enters its transition government at
			// 0x0055ce50 before the mobilization check excludes it.
			Leader::revolution(&mut h.cx(), r);
			h.require(
				h.gs.players[r as usize].government == h.gs.scenario.transition_government
					&& h.gs.players[r as usize].anarchy_turns > 1,
				"The original starts a lasting AI revolution",
			);
		}
		Leader::ai_mobilization_upkeep(&mut h.gs, r);
		let on_landmass = h.gs.players[v as usize]
			.cities_on_landmass
			.as_ref()
			.unwrap()[land as i32 as usize];
		let rec = Record::new()
			.add("ruler", ruler)
			.add("rival", rival)
			.add("enabled", knows_mobilization)
			.add("aggression", aggression)
			.add("rival_cities_on_landmass", on_landmass)
			.add("mobilized", h.gs.players[r as usize].mobilized)
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check(name, rec);
	}
}

pub fn test_espionage_targets(h: &mut Harness) {
	h.load_save("saves/xerxes_rich_rivals_spies_propaganda.SAV");
	const GREECE: u32 = 7;
	const PERSIA: u32 = 1;
	const RIVAL: u32 = 4;
	let actor = GREECE as i32;
	h.require(
		h.gs.players[actor as usize].city_count > 0 && h.gs.game.human_players & (1 << GREECE) == 0,
		"Greece is a surviving rival AI",
	);

	for id in [PERSIA, RIVAL] {
		let target = id as i32;
		h.require(
			h.gs.players[target as usize].city_count > 1
				&& h.gs.players[actor as usize].contact[id as usize] & Leader::HAS_CONTACT != 0,
			"The known target has several cities",
		);
		let name = format!("rival_{id}");
		h.set_game_rng(SEED);
		h.set_crt_rng(SEED);

		// The AI mission picks the city without asking for a choice
		// (espionage_start_sabotage, 0x00525ea0). Store the choice with
		// the current order, which controls the value of saved shields.
		let sabotage = Leader::ai_pick_city_to_sabotage_production(&mut h.gs, target);
		let factory = find_city(&h.gs, sabotage);
		h.require(
			factory.is_some_and(|f| owner(&h.gs, f) == target),
			"A rival city has production to sabotage",
		);
		let f = &h.gs.cities[factory.unwrap()];
		let r = Record::new()
			.add("city", sabotage)
			.add("shields", f.shields)
			.add("order_type", f.order.r#type)
			.add("order", f.order.id)
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check_in("player_ai_sabotage_target", "0x0044a800", &name, r);

		// The other choice uses population, distance and garrison
		// (player_ai_propaganda_target, 0x0044a630).
		let propaganda = Leader::ai_pick_city_to_initiate_propaganda(&mut h.gs, actor, target);
		let audience = find_city(&h.gs, propaganda);
		h.require(
			audience.is_some_and(|a| owner(&h.gs, a) == target),
			"Propaganda targets a rival city",
		);
		let r = Record::new()
			.add("city", propaganda)
			.add("population", h.gs.cities[audience.unwrap()].population.size)
			.add(
				"capital",
				h.gs.players[target as usize].capital == propaganda,
			)
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check(&name, r);
	}
}

pub fn test_nearby_opponents(h: &mut Harness) {
	h.load_save("saves/rome_borders_buildings.SAV");
	let veii = super::city_list(&h.gs)
		.into_iter()
		.find(|&c| named(&h.gs, c, "Veii"));
	h.require(veii.is_some(), "Veii is present next to Washington");
	let veii = veii.unwrap();
	let check = |h: &mut Harness, city: CityRef, wartime: bool, name: &str| {
		// The city passes a 0x31 scan bound (city_ai_enough_defenders,
		// 0x00435260). The path search also requests the matched offset.
		let mut offset = 0;
		h.set_game_rng(SEED);
		let (x, y) = city_xy(&h.gs, city);
		let o = owner(&h.gs, city);
		let found = Leader::ai_check_for_enemy(
			&mut h.gs,
			o,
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
			.add("city", h.gs.cities[city].id)
			.add("found", found)
			.add("offset", offset)
			.hex("rng", h.game_rng());
		h.check(name, r);
	};
	check(h, veii, false, "peaceful_neighbor");
	check(h, veii, true, "peaceful_neighbor_excluded");
}

pub fn test_army_boarding(h: &mut Harness) {
	h.load_save("saves/rome_multiplayer.SAV");
	let port = city_at(&h.gs, 29, 55);
	h.require(
		port.is_some_and(|c| named(&h.gs, c, "Madrid")),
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
	let attacker = spawn(h, "Modern Armor");
	spawn(h, "Carrier");
	h.set_game_rng(SEED);
	h.set_crt_rng(SEED);
	// The original ground AI can ask for a carrier at its port
	// (0x00450e20, 0x00452b41). The stock aircraft-only ship has room but
	// cannot accept land units under the original Load rules (0x005c5bd0).
	let (px, py) = city_xy(&h.gs, port);
	let a = current(&h.gs, attacker);
	let carrier = Unit::ai_find_carrier(&mut h.gs, a, px, py);
	let r = Record::new()
		.add("found", carrier.is_some())
		.hex("rng", h.game_rng())
		.hex("crt_rng", h.crt_rng());
	h.check_in(
		"unit_ai_find_carrier",
		"0x0044d1d0",
		"aircraft_carrier_refuses_ground_unit",
		r,
	);
	let board =
		|h: &mut Harness, name: &str, unit_id: i32, first: Option<i32>, second: Option<i32>| {
			h.set_game_rng(SEED);
			h.set_crt_rng(SEED);
			let unit = current(&h.gs, unit_id);
			let boarded = Unit::ai_join_army(&mut h.cx(), unit);
			let transport = h.gs.units[unit].container;
			let cargo = if boarded {
				Unit::current_cargo(&h.gs, current(&h.gs, transport))
			} else {
				0
			};
			let r = Record::new()
				.add("boarded", boarded)
				.add("first", first == Some(transport))
				.add("second", second == Some(transport))
				.add("cargo", cargo)
				.hex("rng", h.game_rng())
				.hex("crt_rng", h.crt_rng());
			h.check(name, r);
		};
	board(h, "no_army_in_city", attacker, None, None);
	let first = spawn(h, "Army");
	let second = spawn(h, "Army");
	let capacity = Unit::cargo_capacity(&h.gs, current(&h.gs, second));
	h.require(capacity > 2, "The stock Army can take at least three units");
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
	load_member(h, "Rifleman");
	h.require(
		Unit::max_move_points(&h.gs, current(&h.gs, attacker))
			>= Unit::max_move_points(&h.gs, current(&h.gs, second)),
		"The tank can keep pace with the loaded army",
	);
	board(
		h,
		"prefers_army_with_one_member",
		attacker,
		Some(first),
		Some(second),
	);
	for _ in Unit::current_cargo(&h.gs, current(&h.gs, second))..capacity {
		load_member(h, "Modern Armor");
	}
	h.require(
		Unit::current_cargo(&h.gs, current(&h.gs, second)) == capacity,
		"The second army is full",
	);
	let tank = spawn(h, "Modern Armor");
	board(h, "full_army_is_skipped", tank, Some(first), Some(second));
}

pub fn test_army_routes(h: &mut Harness) {
	for fill_army in [false, true] {
		h.load_save("saves/rome_multiplayer.SAV");
		let port = city_at(&h.gs, 29, 55);
		h.require(
			port.is_some_and(|c| {
				named(&h.gs, c, "Madrid")
					&& h.gs.game.human_players & (1u32 << h.gs.cities[c].owner) == 0
			}),
			"Madrid belongs to a saved AI rival",
		);
		let port = port.unwrap();
		// The scenario's stock army and riflemen can be placed in the
		// port using the debug creator. Load each member through 0x005c5110.
		let army = spawn_port_unit(h, port, "Army");
		h.require(army.is_some(), "The allowed Army type exists");
		let army = army.unwrap();
		let capacity = Unit::cargo_capacity(&h.gs, army);
		h.require(capacity > 1, "An army has room for multiple land units");
		let count = if fill_army { capacity } else { capacity - 1 };
		for _ in 0..count {
			let member = spawn_port_unit(h, port, "Rifleman");
			h.require(
				member.is_some_and(|m| Unit::can_carry(&h.gs, army, m)),
				"A Rifleman can join the army",
			);
			Unit::board_transport(&mut h.cx(), member.unwrap(), army);
		}
		let goal = if fill_army {
			let route = (9..25).find_map(|i| {
				let (ax, ay) = xy(&h.gs, army);
				let (x, y) = neighbor(&h.gs, ax, ay, i);
				if !h.gs.scenario.map.in_bounds(x, y) {
					return None;
				}
				let flags = PathFlag::KEEP_ARRAYS | PathFlag::MAY_ATTACK | PathFlag::NEW_PATH;
				let o = h.gs.units[army].owner;
				let step = PathManager::compute_path(
					&mut h.cx(),
					ax,
					ay,
					x,
					y,
					Some(army),
					o,
					flags,
					None,
				);
				(step > 0 && h.gs.units[army].path_length != 0).then_some((step, (x, y)))
			});
			h.require(
				route.is_some(),
				"The original path search (0x00580540) found a multi-step route",
			);
			let (step, to) = route.unwrap();
			// The search returns the first step and stores the rest. The
			// army takes that step before it can resume the stored route.
			Unit::ai_move_unit(&mut h.cx(), army, step, false);
			let (ax, ay) = xy(&h.gs, army);
			let (px, py) = city_xy(&h.gs, port);
			h.require(
				(ax != px || ay != py) && h.gs.units[army].path_length > 0,
				"The full army took a step and has a route to resume",
			);
			Unit::upkeep(&mut h.cx(), army);
			Some(to)
		} else {
			None
		};
		let (x_before, y_before) = xy(&h.gs, army);
		let path_before = h.gs.units[army].path_length;
		h.set_game_rng(SEED);
		h.set_crt_rng(SEED);
		// The original army move (0x004557d0) waits for a spare slot
		// to fill. A full army can consume the stored step.
		Unit::ai_army_move(&mut h.cx(), army);
		let a = &h.gs.units[army];
		let r = Record::new()
			.add("capacity", capacity)
			.add("carried", Unit::current_cargo(&h.gs, army))
			.add("x_before", x_before)
			.add("y_before", y_before)
			.add("path_before", path_before)
			.add("x", a.x)
			.add("y", a.y)
			.add("at_goal", goal == Some((a.x, a.y)))
			.add("state", a.orders)
			.add("path_left", a.path_length)
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check(
			if fill_army {
				"full_army_follows_its_path"
			} else {
				"army_waits_for_one_more_unit"
			},
			r,
		);
	}
}

pub fn test_captive_capital(h: &mut Harness) {
	h.load_save("saves/rome_princess_captured.SAV");
	let horse = find_unit(&h.gs, 0);
	let flag = find_unit(&h.gs, 14);
	let ok = match (horse, flag) {
		(Some(hu), Some(f)) => {
			let (a, b) = (&h.gs.units[hu], &h.gs.units[f]);
			a.owner == 3
				&& b.owner == 3
				&& a.x == b.x
				&& a.y == b.y
				&& Unit::has_ability(&h.gs, f, UnitPrototype::FLAG_UNIT as i32)
		}
		_ => false,
	};
	h.require(
		ok,
		"The Chinese Horseman shares the tile with the captured Roman Princess",
	);
	let (horse, flag) = (horse.unwrap(), flag.unwrap());
	h.require(
		h.gs.units[horse].princess_race == -1,
		"The Horseman is not already carrying a captive",
	);
	let capital = find_city(
		&h.gs,
		h.gs.players[h.gs.units[horse].owner as usize].capital,
	);
	h.require(
		capital.is_some_and(|c| named(&h.gs, c, "Beijing")),
		"The Chinese capital is available",
	);

	h.require(
		h.gs.scenario.game_setup.capture_any_flag == 0,
		"The original saved rules forbid carrying any flag",
	);
	// The game's BIQ reader accepts capture_any_flag (0x005e26e0).
	// The original capture at 0x005b6ce0 creates the same separate
	// Princess for China with either setting, since its race is Roman.
	let default_allows = Unit::can_capture_flag(&h.gs, horse);
	let rules = RuleEdits::new(h);
	rules.set(h, |gs| &mut gs.scenario.game_setup.capture_any_flag, 1);
	let custom_allows = Unit::can_capture_flag(&h.gs, horse);
	h.require(
		custom_allows,
		"The custom BIQ setting allows the Horseman to carry this flag",
	);
	let (race, r#type) = (h.gs.units[flag].race, h.gs.units[flag].r#type);

	Unit::upkeep(&mut h.cx(), horse);
	h.set_game_rng(SEED);
	h.set_crt_rng(SEED);
	Unit::capture_flag(&mut h.cx(), horse);
	let u = &h.gs.units[horse];
	let r = Record::new()
		.add("default_allows", default_allows)
		.add("custom_allows", custom_allows)
		.add("flag_removed", find_unit(&h.gs, 14).is_none())
		.add(
			"carrying_original",
			i32::from(u.princess_race) == race && i32::from(u.princess_type) == r#type,
		)
		.hex("rng", h.game_rng())
		.hex("crt_rng", h.crt_rng());
	h.check("take_captured_princess_in_custom_rules", r);
	// The original Capture the Princess path (0x0044f040) seeks the
	// captor's capital. Reverse Capture the Flag dispatches elsewhere.
	let routed = Unit::ai_handle_princess(&mut h.cx(), horse);
	let u = &h.gs.units[horse];
	let r = Record::new()
		.add("routed", routed)
		.add("x", u.x)
		.add("y", u.y)
		.add("moves_used", u.moves_used)
		.add("state", u.orders)
		.hex("rng", h.game_rng())
		.hex("crt_rng", h.crt_rng());
	h.check_in(
		"unit_ai_handle_princess",
		"0x0044f040",
		"head_for_beijing_with_the_princess",
		r,
	);
	rules.restore(h);
}

pub fn test_settler_boarding(h: &mut Harness) {
	let samples = [
		("boards_after_local_claims", true, false, false),
		("searches_landmass_without_transport", false, false, false),
		("walks_to_transport_in_madrid", true, true, false),
		("walks_to_site_without_transport", false, true, false),
		("follows_stored_site_path", false, true, true),
	];
	for (sample_name, with_ship, outside_port, follow_path) in samples {
		h.load_save("saves/rome_multiplayer.SAV");
		let edits = RuleEdits::new(h);
		if follow_path {
			h.require(
				type_name_is(&h.gs, 0, "Settler"),
				"The rules have the stock Settler",
			);
			// BIQ PRTO records can give both units four moves (0x005e54b0).
			// The settler can use its stored path while its escort keeps pace.
			edits.set(
				h,
				|gs| &mut gs.scenario.unit_types.as_mut().unwrap()[0].movement,
				4,
			);
			h.require(
				type_name_is(&h.gs, 124, "Rifleman"),
				"The rules have the stock Rifleman",
			);
			edits.set(
				h,
				|gs| &mut gs.scenario.unit_types.as_mut().unwrap()[124].movement,
				4,
			);
		}
		let port = city_at(&h.gs, 29, 55);
		h.require(
			port.is_some_and(|c| {
				named(&h.gs, c, "Madrid")
					&& h.gs.game.human_players & (1u32 << h.gs.cities[c].owner) == 0
			}),
			"Madrid belongs to a saved AI rival",
		);
		let port = port.unwrap();
		// The debug creator can place the stock units in Madrid. The first
		// three escorted settlers claim the sites within reach. The next
		// searches for a ship before looking over the whole landmass (0x0045f630).
		let ship = if with_ship {
			spawn_port_unit(h, port, "Transport")
		} else {
			None
		};
		h.require(
			!with_ship || ship.is_some(),
			"Madrid has an empty transport",
		);
		let cases = ["first_claim", "second_claim", "third_claim", sample_name];
		for (i, case) in cases.into_iter().enumerate() {
			let starts_outside = outside_port && i == 3;
			let (px, py) = city_xy(&h.gs, port);
			let (x, y) = if starts_outside { (30, 54) } else { (px, py) };
			let spawn = |h: &mut Harness, name: &str, r#type: i32| -> Option<UnitRef> {
				if !starts_outside {
					return spawn_port_unit(h, port, name);
				}
				h.require(
					type_name_is(&h.gs, r#type, name),
					"The scenario has the stock settler and rifleman",
				);
				let o = owner(&h.gs, port);
				Leader::spawn_unit(&mut h.cx(), o, r#type, x, y, -1, -1, 1, 0, -1)
			};
			if starts_outside {
				// The adjacent empty land can hold the last pair. The ship
				// search can then find Madrid as another tile (0x0045fbc0).
				let here = &h.gs.tiles[tile_at(&h.gs, x, y)];
				let harbour = &h.gs.tiles[tile_at(&h.gs, px, py)];
				h.require(
					!here.is_water()
						&& here.stack_index == -1
						&& here.continent() == harbour.continent(),
					"The settler starts on open land beside Madrid",
				);
			}
			let settler = spawn(h, "Settler", 0);
			let guard = spawn(h, "Rifleman", 124);
			let escorts = match (settler, guard) {
				(Some(s), Some(g)) => {
					Unit::ai_protect_plan(&mut h.cx(), g, 13, false, false, false)
						&& h.gs.units[g].protected_unit_id == h.gs.units[s].id
				}
				_ => false,
			};
			h.require(escorts, "A rifleman joins the settler as escort");
			let (settler, guard) = (settler.unwrap(), guard.unwrap());
			let id = h.gs.units[settler].id;
			h.set_game_rng(SEED);
			h.set_crt_rng(SEED);
			Unit::ai_settle_move(&mut h.cx(), settler);
			let after = find_unit(&h.gs, id);
			h.require(after.is_some(), "The settler survives choosing where to go");
			let after = after.unwrap();
			if i < 3 && (!with_ship || outside_port) {
				continue;
			}
			if follow_path {
				// Between dispatches the unit turn runs each escort (0x00467130).
				Unit::ai_take_turn(&mut h.cx(), guard);
				h.require(
					xy(&h.gs, guard) == xy(&h.gs, after),
					"The assigned rifleman follows the settler's first step",
				);
				h.require(
					Unit::moves_left(&h.gs, guard) > 0,
					"The escort can still move after following the first step",
				);
				let (from_x, from_y) = xy(&h.gs, after);
				let (goal_x, goal_y) =
					(h.gs.units[after].ai_target_x, h.gs.units[after].ai_target_y);
				let path = h.gs.units[after].path_length;
				h.require(
					path > 0 && Unit::moves_left(&h.gs, after) > 0,
					"The first step leaves a stored route and movement",
				);
				// 0x0045f630 uses the direction from 0x005b3290 before
				// choosing any new route. A normal turn dispatches again.
				Unit::ai_settle_move(&mut h.cx(), after);
				let a = &h.gs.units[after];
				h.require(
					a.path_length == path - 1 && (a.x != from_x || a.y != from_y),
					"The next original pass uses one stored step",
				);
				let a = &h.gs.units[after];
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
					.hex("rng", h.game_rng())
					.hex("crt_rng", h.crt_rng());
				h.check(sample_name, r);
				continue;
			}
			let a = &h.gs.units[after];
			let mut record = Record::new();
			if starts_outside {
				record = record
					.add("start_x", x)
					.add("start_y", y)
					.add("at_port", a.x == px && a.y == py);
			}
			let aboard = ship.is_some_and(|s| a.container == h.gs.units[s].id);
			let r = record
				.add("x", a.x)
				.add("y", a.y)
				.add("target_x", a.ai_target_x)
				.add("target_y", a.ai_target_y)
				.add("aboard", aboard)
				.add("state", a.orders)
				.hex("rng", h.game_rng())
				.hex("crt_rng", h.crt_rng());
			h.check(case, r);
		}
		edits.restore(h);
	}
}

pub fn test_settler_on_site(h: &mut Harness) {
	let cases = [
		("founds_at_best_local_site", 23, 57, true),
		("seeks_escort_at_best_site", 23, 57, false),
		("fortifies_without_escort", 30, 48, false),
	];
	for (name, x, y, escorted) in cases {
		h.load_save("saves/rome_multiplayer.SAV");
		let madrid = city_at(&h.gs, 29, 55);
		h.require(
			madrid.is_some_and(|c| named(&h.gs, c, "Madrid")),
			"Madrid is Spain's city in the fixture",
		);
		let spain = owner(&h.gs, madrid.unwrap());
		const SETTLER_TYPE: i32 = 0;
		const RIFLEMAN_TYPE: i32 = 124;
		h.require(
			type_name_is(&h.gs, SETTLER_TYPE, "Settler")
				&& type_name_is(&h.gs, RIFLEMAN_TYPE, "Rifleman"),
			"The scenario has both stock unit types",
		);
		// Each tile is a reachable claim of the Madrid settlers above.
		// The debug creator can place these stock units there (0x004e6cb0).
		let settler = Leader::spawn_unit(&mut h.cx(), spain, SETTLER_TYPE, x, y, -1, -1, 0, 0, -1);
		let guard = Leader::spawn_unit(&mut h.cx(), spain, RIFLEMAN_TYPE, x, y, -1, -1, 0, 0, -1);
		h.require(
			settler.is_some() && guard.is_some(),
			"The settler and rifleman start on the tile",
		);
		let (settler, guard) = (settler.unwrap(), guard.unwrap());
		if escorted {
			let joined = Unit::ai_protect_plan(&mut h.cx(), guard, 13, false, false, false)
				&& h.gs.units[guard].protected_unit_id == h.gs.units[settler].id;
			h.require(joined, "The rifleman joins as the settler's escort");
		}
		Unit::ai_exit_transport(&mut h.gs, settler, x, y);
		let id = h.gs.units[settler].id;
		let old_city_count = h.gs.players[spain as usize].city_count;
		h.set_game_rng(SEED);
		h.set_crt_rng(SEED);
		// The original scans for danger before founding at its best tile
		// (0x0045f93c), and can wait for an escort or fortify (0x0045f9d5).
		Unit::ai_settle_move(&mut h.cx(), settler);
		let after = find_unit(&h.gs, id);
		let founded = city_at(&h.gs, x, y);
		let gs = &*h.gs;
		let field = |f: fn(&Unit) -> i32| after.map_or(-1, |a| f(&gs.units[a]));
		let r = Record::new()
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
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check(name, r);
	}
}

#[derive(Clone, Copy, PartialEq, Eq)]
enum Escort {
	Absent,
	Ready,
	Spent,
}

pub fn test_settler_transport(h: &mut Harness) {
	let cases = [
		("without_naval_escort", Escort::Absent),
		("with_naval_escort", Escort::Ready),
		("waits_for_spent_naval_escort", Escort::Spent),
	];
	for (name, escort) in cases {
		h.load_save("saves/rome_multiplayer.SAV");
		let port = city_at(&h.gs, 29, 55);
		h.require(
			port.is_some_and(|c| {
				named(&h.gs, c, "Madrid")
					&& h.gs.game.human_players & (1u32 << h.gs.cities[c].owner) == 0
			}),
			"Madrid belongs to a saved AI rival",
		);
		let port = port.unwrap();
		let (px, py) = city_xy(&h.gs, port);
		let (mut direction, mut sea) = (0, 0);
		let is_port = Civ3World::sea_direction(
			&h.gs,
			px,
			py,
			owner(&h.gs, port),
			Some(&mut direction),
			Some(&mut sea),
		);
		h.require(is_port && direction > 0, "Madrid is a port");
		// Shift+F1 can place the stock transport and passengers in a
		// coastal city. The game's load order keeps them on the ship.
		let ship = spawn_port_unit(h, port, "Transport");
		let settler = spawn_port_unit(h, port, "Settler");
		h.require(
			matches!((ship, settler), (Some(s), Some(p)) if Unit::can_carry(&h.gs, s, p)),
			"The transport can take its settler",
		);
		let (ship, settler) = (ship.unwrap(), settler.unwrap());
		Unit::board_transport(&mut h.cx(), settler, ship);
		let rifleman = spawn_port_unit(h, port, "Rifleman");
		h.require(
			rifleman.is_some_and(|r| Unit::can_carry(&h.gs, ship, r)),
			"The transport has room for a defender",
		);
		Unit::board_transport(&mut h.cx(), rifleman.unwrap(), ship);
		if escort != Escort::Absent {
			let destroyer = spawn_port_unit(h, port, "Destroyer");
			// The naval combat AI's last escort search allows a
			// transport that is still at its port (ai_naval_power_move).
			let joined = destroyer.is_some_and(|d| {
				Unit::ai_protect_plan(&mut h.cx(), d, 10, false, false, false)
					&& h.gs.units[d].protected_unit_id == h.gs.units[ship].id
			});
			h.require(joined, "A destroyer joins the transport as escort");
			let destroyer = destroyer.unwrap();
			if escort == Escort::Spent {
				// Skip Turn uses the escort's movement (0x005beae0).
				// The transport checks that allowance at 0x0044e520.
				Unit::skip_turn(&mut h.gs, destroyer);
				h.require(
					Unit::moves_left(&h.gs, destroyer) == 0
						&& h.gs.units[destroyer].protected_unit_id == h.gs.units[ship].id,
					"The destroyer remains assigned after using its movement",
				);
			}
		}
		let (ship_id, settler_id) = (h.gs.units[ship].id, h.gs.units[settler].id);
		h.set_game_rng(SEED);
		h.set_crt_rng(SEED);
		// The fleet AI at 0x0045a170 chooses a landing coast only
		// after checking the settler and its military passengers.
		Unit::ai_naval_transport_move(&mut h.cx(), ship);
		let after = find_unit(&h.gs, ship_id);
		let passenger = find_unit(&h.gs, settler_id);
		h.require(
			after.is_some() && passenger.is_some(),
			"The transport and settler survive the port move",
		);
		let (after, passenger) = (after.unwrap(), passenger.unwrap());
		let a = &h.gs.units[after];
		let r = Record::new()
			.add("port", super::city_name(&h.gs, port))
			.add("x", a.x)
			.add("y", a.y)
			.add("target_x", a.ai_target_x)
			.add("target_y", a.ai_target_y)
			.add("state", a.orders)
			.add("carried", Unit::current_cargo(&h.gs, after))
			.add("settler_aboard", h.gs.units[passenger].container == ship_id)
			.add("requires_escort", Unit::has_ability(&h.gs, after, 0x1e))
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check(name, r);
		if escort == Escort::Ready {
			let (x, y) = (h.gs.units[after].ai_target_x, h.gs.units[after].ai_target_y);
			h.require(
				h.gs.scenario.map.in_bounds(x, y),
				"The escorted ship sets a landing target",
			);
			let next = spawn_port_unit(h, port, "Settler");
			h.require(next.is_some(), "The next settler can start at the port");
			// 0x0044d450 counts founding passengers when another
			// unit checks the claimed coast.
			let own = Unit::site_unclaimed(&mut h.gs, after, x, y);
			let other = Unit::site_unclaimed(&mut h.gs, next.unwrap(), x, y);
			let r = Record::new()
				.add("x", x)
				.add("y", y)
				.add("own_claim_ignored", own)
				.add("other_claim_ignored", other)
				.hex("rng", h.game_rng());
			h.check_in(
				"unit_site_unclaimed",
				"0x0044d450",
				"coast_claimed_by_transport",
				r,
			);
		}
	}
}

pub fn test_escort_scores(h: &mut Harness) {
	h.load_save("saves/rome_unit_actions.SAV");
	let check = |h: &mut Harness, unit: UnitRef, name: &str| {
		// Both methods floor weak defences. Worth also counts transport
		// capacity and passengers (`civ3_game::ai::ai_units`, slots 0x18
		// and 0x1c).
		h.set_game_rng(SEED);
		let worth = Unit::ai_required_protection_value(&mut h.gs, unit);
		let strength = Unit::ai_provided_protection_value(&mut h.gs, unit);
		let t = scenario::unit_type(&h.gs, h.gs.units[unit].r#type);
		let r = Record::new()
			.add("defence", t.defence)
			.add("air_defence", t.air_defence)
			.add("capacity", t.capacity)
			.add("worth", worth)
			.add("strength", strength)
			.hex("rng", h.game_rng());
		h.check(name, r);
	};
	let mut recorded = 0u32;
	for id in 0..=h.gs.unit_list.last {
		let Some(unit) = find_unit(&h.gs, id) else {
			continue;
		};
		let t = scenario::unit_type(&h.gs, h.gs.units[unit].r#type);
		let kind = if t.capacity > 0 {
			0
		} else if t.defence == 0 {
			1
		} else if t.air_defence >= 2 {
			2
		} else {
			3
		};
		if recorded & (1 << kind) != 0 {
			continue;
		}
		recorded |= 1 << kind;
		check(h, unit, &format!("unit_{id}"));
	}
	if recorded & (1 << 2) == 0 {
		let capital = find_city(&h.gs, h.gs.players[1].capital);
		h.require(capital.is_some(), "Rome has a capital");
		let (cx, cy) = city_xy(&h.gs, capital.unwrap());
		if let Some(id) = type_named(&h.gs, "Flak") {
			// Rome knows Flight in the save. The debug unit creator
			// (Shift+F1) can place the stock Flak at its capital.
			let flak = Leader::spawn_unit(&mut h.cx(), 1, id, cx, cy, -1, -1, 1, 0, -1);
			h.require(
				flak.is_some() && scenario::unit_type(&h.gs, id).air_defence >= 2,
				"The standard Flak has air defence",
			);
			check(h, flak.unwrap(), "flak");
			recorded |= 1 << 2;
		}
	}
	h.require(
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
pub fn test_barbarian_diagonal_attack(h: &mut Harness) {
	let save = "saves/persia_before_first_city.SAV";
	h.load_save(save);
	let human = (1..32).find(|&p| h.gs.game.human_players & (1u32 << p) != 0);
	h.require(human.is_some(), "The save has a human player");
	let human = human.unwrap();
	h.require(
		h.gs.players[0].at_war[human as usize] != 0,
		"The barbarians are at war with the human player",
	);
	h.require(
		city_list_empty(&h.gs),
		"No city stands yet, so the barbarian seeks none",
	);
	// A land tile whose eight neighbours are of its landmass, and whose
	// 168 tiles around, those the nearest-enemy search scans, hold no unit,
	// camp or goody hut.
	let gs = &*h.gs;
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
				let t = &gs.tiles[tile_at(gs, nx, ny)];
				occupier_at(gs, nx, ny, -1, false) == -1
					&& !t.has_barbarian_camp(0)
					&& !t.has_goody_hut(0)
					&& (n >= 9 || (!t.is_water() && t.continent() == land))
			})
		});
	h.require(site.is_some(), "An empty stretch of land exists");
	let (x, y) = site.unwrap();
	let barbarian_type = h.gs.scenario.rules.basic_barbarian;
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
				h.load_save(save);
				let defender_type = type_named(&h.gs, defender);
				h.require(defender_type.is_some(), "The defender's type exists");
				let defender_type = defender_type.unwrap();
				let enemy = Leader::spawn_unit(
					&mut h.cx(),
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
				let barbarian =
					Leader::spawn_unit(&mut h.cx(), 0, barbarian_type, x, y, -1, -1, 0, 0, -1);
				h.require(
					enemy.is_some() && barbarian.is_some(),
					"Both units are placed",
				);
				let (enemy, barbarian) = (enemy.unwrap(), barbarian.unwrap());
				let (enemy_id, barbarian_id) = (h.gs.units[enemy].id, h.gs.units[barbarian].id);
				odds = BattleManager::attack_odds(&mut h.cx(), barbarian, x + dx, y + dy);
				h.set_game_rng(s);
				h.set_crt_rng(s);
				Unit::ai_barbarian_move(&mut h.cx(), barbarian);
				let barbarian_left = find_unit(&h.gs, barbarian_id).is_some();
				let enemy_left = find_unit(&h.gs, enemy_id).is_some();
				attacks += i32::from(!barbarian_left || !enemy_left);
				barbarian_wins += i32::from(!enemy_left);
			}
			let r = Record::new()
				.add("dx", dx)
				.add("dy", dy)
				.add("odds", odds)
				.add("seeds", seeds.len())
				.add("attacks", attacks)
				.add("barbarian_wins", barbarian_wins);
			let offset = |v: i32| v.to_string().replace('-', "minus_");
			h.check(
				format!(
					"{}_at_{}_{}",
					defender.to_lowercase(),
					offset(dx),
					offset(dy)
				),
				r,
			);
		}
	}
}

fn city_list_empty(gs: &GameState) -> bool {
	(0..=gs.city_list.last).all(|id| find_city(gs, id).is_none())
}
