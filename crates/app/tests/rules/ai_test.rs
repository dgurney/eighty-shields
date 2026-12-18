//! The AI cases that drive a screen, which the game's rule tests leave to
//! these (`APP_CASES`): the governor's assignment after a worked tile's
//! toggle on the city screen (city_tile_in_radius_clicked), the automated trade
//! routes that the main screen orders (Console::auto_build_trade_network), and
//! the AI's meetings with the single player that open the diplomacy screen.

use civ3_game::city::City;
use civ3_game::map::map::neighbor_offset;
use civ3_game::player::{Leader, OfferList};
use civ3_game::state::map::tile_at;
use civ3_game::state::{GameState, find_city, find_unit, scenario};
use civ3_game::unit::Unit;
use civ3_ui::city::city_citizens::city_tile_in_radius_clicked;
use civ3_ui::main_screen::Console;

use crate::harness::{Harness, Record, TestEntry, UiHarness, rule_test};

const SEED: u32 = 0x7fed_cba9;

fn is_ai(gs: &GameState, id: i32) -> bool {
	let game = &gs.game;
	id > 0 && game.active_players & (1u32 << id) != 0 && game.human_players & (1u32 << id) == 0
}

fn type_named(gs: &GameState, name: &str) -> Option<i32> {
	(0..gs.scenario.unit_type_count)
		.find(|&id| scenario::unit_type(gs, id).name.view() == name.as_bytes())
}

/// A digest of what the AI's turns change: every unit's place, orders and
/// health, every city's order and stores, and every player's treasury and
/// research.
fn world_digest(gs: &GameState) -> u32 {
	let mut hash = 2_166_136_261u32;
	let mut mix = |value: i32| {
		for byte in value.to_le_bytes() {
			hash ^= u32::from(byte);
			hash = hash.wrapping_mul(16_777_619);
		}
	};
	for id in 0..=gs.unit_list.last {
		let Some(unit) = find_unit(gs, id) else {
			continue;
		};
		let unit = &gs.units[unit];
		for v in [
			id,
			unit.owner,
			unit.r#type,
			unit.x,
			unit.y,
			unit.orders,
			unit.damage,
			unit.moves_used,
			unit.container,
			unit.goto_x,
			unit.goto_y,
			unit.ai_target_x,
			unit.ai_target_y,
			unit.protected_unit_id,
			unit.job,
		] {
			mix(v);
		}
	}
	for id in 0..=gs.city_list.last {
		let Some(c) = find_city(gs, id) else {
			continue;
		};
		let city = &gs.cities[c];
		for v in [
			id,
			i32::from(city.owner),
			city.order.r#type,
			city.order.id,
			city.shields,
			city.food,
			city.population.size,
			city.population.specialists,
		] {
			mix(v);
		}
	}
	for id in 0..Leader::COUNT {
		if gs.game.active_players & (1 << id) == 0 {
			continue;
		}
		let leader = &gs.players[id as usize];
		mix(leader.gold_key + leader.gold_rest);
		mix(leader.research);
		mix(leader.government);
		mix(leader.tax_rate);
		mix(leader.science_rate);
		mix(leader.luxury_rate);
		for (&war, &treaties) in leader.at_war.iter().zip(&leader.treaties) {
			mix(i32::from(war));
			mix(treaties as i32);
		}
	}
	hash
}

/// The original debug unit creator can place a Worker in a city
/// (0x004e6cb0). Issue the original trade route order (0x004d9810) and let
/// the worker choose a destination as in its turn (0x00462670).
fn test_automated_route_fallback(harness: &mut Harness) {
	let save = "saves/rome_multiplayer.SAV";
	harness.load_save(save);
	let main = harness.ui.console.id;
	let capital = find_city(&harness.gs, harness.gs.players[1].capital);
	harness.require(
		capital.is_some_and(|c| harness.gs.cities[c].name.view() == b"Rome")
			&& harness.gs.game.human_players & 2 != 0,
		"The saved player controls Rome and its workers",
	);
	let capital = capital.unwrap();
	let r#type = type_named(&harness.gs, "Worker");
	harness.require(r#type.is_some(), "The scenario has a Worker type");
	let r#type = r#type.unwrap();
	let (home_x, home_y) = (
		i32::from(harness.gs.cities[capital].x),
		i32::from(harness.gs.cities[capital].y),
	);
	let assign_worker = |harness: &mut Harness| {
		let worker = Leader::spawn_unit(
			&mut harness.cx(),
			1,
			r#type,
			home_x,
			home_y,
			-1,
			-1,
			1,
			0,
			-1,
		);
		harness.require(worker.is_some(), "The capital can hold a worker");
		let worker = worker.unwrap();
		Console::auto_build_trade_network(&mut harness.ui_cx(), main, worker);
		harness.require(
			harness.gs.units[worker].orders == Unit::BUILD_TRADE_NETWORK,
			"The Worker accepted the trade route order",
		);
		harness.set_game_rng(SEED);
		harness.set_crt_rng(SEED);
		Unit::ai_do_build_trade_network(&mut harness.cx(), worker);
		worker
	};
	let (first_worker, new_worker) = (1, 5);
	let first = assign_worker(harness);
	for _ in first_worker + 1..new_worker {
		assign_worker(harness);
	}
	let last = assign_worker(harness);
	let (x, y) = (harness.gs.units[last].goto_x, harness.gs.units[last].goto_y);
	// With the four routes assigned, the original searches again without
	// rejecting assigned targets (0x00462e5f and 0x004630a6).
	harness.require(
		harness.gs.scenario.map.in_bounds(x, y)
			&& x == harness.gs.units[first].goto_x
			&& y == harness.gs.units[first].goto_y,
		"The fifth worker follows the first worker's assigned route",
	);
	let workers = Leader::ai_num_workers_road_rail_colony_to(&mut harness.gs, 1, x, y);
	let l = &harness.gs.units[last];
	let record = Record::new()
		.add("save", save)
		.add("capital", "Rome")
		.add("first_worker", first_worker)
		.add("new_worker", new_worker)
		.add("workers", workers)
		.add("x", l.x)
		.add("y", l.y)
		.add("target_x", x)
		.add("target_y", y)
		.add("state", l.orders)
		.hex("rng", harness.game_rng())
		.hex("crt_rng", harness.crt_rng());
	harness.check("falls_back_to_assigned_route", record);
}

/// The governor's assignment (0x00435520) after the player turns a worked
/// tile's worker into a specialist on the city screen, at each of the
/// governor's settings.
fn test_governor_assignment(harness: &mut Harness) {
	const MANAGES_CITIZENS: u32 = 1;
	const EMPHASISES_FOOD: u32 = 2;
	const EMPHASISES_SHIELDS: u32 = 4;
	for (name, governor, reassign) in [
		("keep_manual", 0u32, false),
		("reassign_from_city_centre", 0, true),
		("manage_food", MANAGES_CITIZENS | EMPHASISES_FOOD, false),
		(
			"manage_shields",
			MANAGES_CITIZENS | EMPHASISES_SHIELDS,
			false,
		),
	] {
		harness.load_save("saves/iroquois_growth_limit.SAV");
		let city = find_city(&harness.gs, harness.gs.players[1].capital);
		harness.require(
			city.is_some_and(|c| harness.gs.cities[c].name.view() == b"Salamanca"),
			"The saved capital is Salamanca",
		);
		let city = city.unwrap();
		let location = |gs: &GameState, index: i32| {
			let (dx, dy) = neighbor_offset(index);
			let city_data = &gs.cities[city];
			(
				gs.scenario.map.wrap_x(i32::from(city_data.x) + dx),
				gs.scenario.map.wrap_y(i32::from(city_data.y) + dy),
			)
		};
		harness.gs.cities[city].set_governor(0);
		let worst = City::ai_worst_working_tile(&mut harness.gs, city);
		harness.require(worst > 0, "The saved city is already working tiles");
		let specialists = harness.gs.cities[city].population.specialists;
		// Clicking a worked tile (city_tile_in_radius_clicked, 0x004bb950) turns its
		// worker into a specialist when the governor is disabled.
		city_tile_in_radius_clicked(&mut harness.ui_cx(), city, worst);
		harness.require(
			harness.gs.cities[city].population.specialists == specialists + 1,
			"The click adds a specialist",
		);
		// The governor's settings (Governor::apply) use the same bits the
		// assignment reads. The city-centre click passes 1.
		harness.gs.cities[city].set_governor(governor);
		harness.set_game_rng(SEED);
		harness.set_crt_rng(SEED);
		let (candidate_x, candidate_y) = location(&harness.gs, worst);
		let free_value = City::ai_tile_value(&mut harness.gs, city, candidate_x, candidate_y, 0);
		let r = Record::new()
			.add("tile", worst)
			.add("free_value", free_value)
			.hex("rng", harness.game_rng());
		harness.check_in("city_ai_tile_value", "0x0042b670", name, r);
		City::ai_employ_citizens(&mut harness.gs, city, reassign);
		let mut worked = 0u32;
		for index in 1..21 {
			let (x, y) = location(&harness.gs, index);
			if !harness.gs.scenario.map.in_bounds(x, y) {
				continue;
			}
			if i32::from(harness.gs.tiles[tile_at(&harness.gs, x, y)].city_area)
				== harness.gs.cities[city].id
			{
				worked |= 1 << index;
			}
		}
		let city_data = &harness.gs.cities[city];
		let record = Record::new()
			.add("specialists", city_data.population.specialists)
			.hex("worked", worked)
			.add("food", city_data.yields[City::FOOD_SURPLUS as usize])
			.add("shields", city_data.yields[City::SHIELDS_NET as usize])
			.hex("rng", harness.game_rng())
			.hex("crt_rng", harness.crt_rng());
		harness.check(name, record);
	}
}

/// Whether the AI has a proposal for `player` that its forced meeting makes
/// (0x00439a10's makers, by attitude).
fn has_forced_proposal(gs: &mut GameState, ai: i32, player: i32) -> bool {
	type Maker = fn(&mut GameState, i32, &mut OfferList, &mut OfferList, i32, bool, bool) -> bool;
	let makers: [Maker; 4] = [
		Leader::ai_create_luxury_trade_offer,
		Leader::ai_create_tech_trade_offer,
		Leader::ai_create_territory_map_trade_offer,
		Leader::ai_create_world_map_trade_offer,
	];
	makers.into_iter().any(|make| {
		let (mut first, mut second) = (OfferList::default(), OfferList::default());
		make(gs, ai, &mut first, &mut second, player, false, true)
	}) || {
		let (mut first, mut second) = (OfferList::default(), OfferList::default());
		let mut third = -1;
		Leader::ai_create_communications_offer(
			gs,
			ai,
			&mut first,
			&mut second,
			player,
			false,
			true,
			&mut third,
		)
	}
}

/// The human's units the AI sees in its territory, which its warning names
/// the nearest city for (0x004380f0's search).
fn visible_intruders(gs: &GameState, ai: i32) -> i32 {
	let ai_id = gs.players[ai as usize].id;
	(0..=gs.unit_list.last)
		.filter_map(|id| find_unit(gs, id))
		.filter(|&u| {
			let (x, y) = (gs.units[u].x, gs.units[u].y);
			gs.units[u].owner == 1
				&& Unit::is_visible_to(gs, u, ai_id, 0)
				&& i32::from(gs.tiles[tile_at(gs, x, y)].territory()) == ai_id
		})
		.count() as i32
}

/// The AI's meetings with the human of a single-player game, which open the
/// diplomacy screen; the human leaves each with Escape (the threat after its
/// first answer). The turn's start holds the meeting its contact asks for
/// (0x0043dfd0): the greeting, or with `propose` a forced proposal
/// (0x00439a10) else the warning; it warns (0x004380f0) and threatens
/// (0x00438370) intruders. A warning with no intruder to name opens
/// nothing, and the game's rule tests check it; its load and call still
/// run here, so that each meeting finds the clock as the case left it when
/// the expected outputs were recorded.
fn test_human_meetings(harness: &mut Harness) {
	const CONTACT_NEW: u32 = 0x40;
	for (save, ai) in [
		("saves/persia_cultures_industrial.SAV", 2i32),
		("saves/benchmark_civ3complete.SAV", 3),
		("saves/iroquois_growth_limit.SAV", 6),
	] {
		let name = format!("{}_{ai}", &save[6..save.len() - 4]);
		let record = |h: &Harness| {
			let (leader, human) = (&h.gs.players[ai as usize], &h.gs.players[1]);
			Record::new()
				.add("contact", leader.contact[1])
				.add("wait", leader.contact_cooldown[1])
				.add(
					"threats",
					human.relations[ai as usize][Leader::BORDER_THREATS as usize],
				)
				.add("war", leader.at_war[1] != 0)
				.add("treaties", leader.treaties[1])
				.add("ai_gold", leader.gold_key + leader.gold_rest)
				.add("human_gold", human.gold_key + human.gold_rest)
				.hex("world", world_digest(&h.gs))
				.hex("rng", h.game_rng())
				.hex("crt_rng", h.crt_rng())
		};
		let fresh = |harness: &mut Harness| {
			harness.load_save(save);
			let main = harness.ui.console.id;
			let screen_player = harness.ui.windows.part::<Console>(main).screen_player;
			let knows = is_ai(&harness.gs, ai)
				&& harness.gs.players[ai as usize].contact[1] & Leader::HAS_CONTACT != 0
				&& screen_player == 1
				&& harness.gs.game.is_offline_mp == 0;
			harness.require(knows, "The AI knows the single player");
			harness.set_game_rng(SEED);
			harness.set_crt_rng(SEED);
		};

		fresh(harness);
		harness.queue_input("key ESCAPE");
		Leader::ai_first_contact(&mut harness.cx(), ai, 1, false);
		let player_record = record(harness);
		harness.check_in(
			"player_hold_meeting",
			"0x0043dfd0",
			format!("{name}_greeting"),
			player_record,
		);

		fresh(harness);
		// The start of the turn's intruder count sets the contact's
		// new-units bit (0x00446840) before it warns.
		harness.gs.players[ai as usize].contact[1] |= CONTACT_NEW;
		let proposal = has_forced_proposal(&mut harness.gs, ai, 1);
		let intruders = visible_intruders(&harness.gs, ai);
		if proposal || intruders > 0 {
			harness.queue_input("key ESCAPE");
		}
		Leader::ai_first_contact(&mut harness.cx(), ai, 1, true);
		let player_record = record(harness)
			.add("proposal", proposal)
			.add("intruders", intruders);
		harness.check_in(
			"player_hold_meeting",
			"0x0043dfd0",
			format!("{name}_proposal_or_warning"),
			player_record,
		);

		fresh(harness);
		let intruders = visible_intruders(&harness.gs, ai);
		if intruders > 0 {
			harness.queue_input("key ESCAPE");
		}
		Leader::ai_border_warning(&mut harness.cx(), ai, 1);
		if intruders > 0 {
			let player_record = record(harness).add("intruders", intruders);
			harness.check_in(
				"leader_ai_border_warning",
				"0x004380f0",
				&name,
				player_record,
			);
		}

		fresh(harness);
		// The threat's first answer, "Our mistake", sends the troops home;
		// Escape then leaves.
		harness.queue_input("click 480 492; wait idle; key ESCAPE");
		Leader::ai_border_war(&mut harness.cx(), ai, 1);
		let player_record = record(harness);
		harness.check_in("leader_ai_border_war", "0x00438370", &name, player_record);
	}
}

pub const TESTS: &[TestEntry] = &[
	rule_test!(
		"ai",
		"unit_ai_do_build_trade_network",
		"0x00462670",
		test_automated_route_fallback
	),
	rule_test!(
		"ai",
		"city_assign_citizens",
		"0x00435520",
		test_governor_assignment
	),
	rule_test!(
		"ai_players",
		"leader_ai_make_deals_with_human",
		"0x00439a10",
		test_human_meetings
	),
];
