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
		let Some(u) = find_unit(gs, id) else {
			continue;
		};
		let u = &gs.units[u];
		for v in [
			id,
			u.owner,
			u.r#type,
			u.x,
			u.y,
			u.orders,
			u.damage,
			u.moves_used,
			u.container,
			u.goto_x,
			u.goto_y,
			u.ai_target_x,
			u.ai_target_y,
			u.protected_unit_id,
			u.job,
		] {
			mix(v);
		}
	}
	for id in 0..=gs.city_list.last {
		let Some(c) = find_city(gs, id) else {
			continue;
		};
		let c = &gs.cities[c];
		for v in [
			id,
			i32::from(c.owner),
			c.order.r#type,
			c.order.id,
			c.shields,
			c.food,
			c.population.size,
			c.population.specialists,
		] {
			mix(v);
		}
	}
	for id in 0..Leader::COUNT {
		if gs.game.active_players & (1 << id) == 0 {
			continue;
		}
		let p = &gs.players[id as usize];
		mix(p.gold_key + p.gold_rest);
		mix(p.research);
		mix(p.government);
		mix(p.tax_rate);
		mix(p.science_rate);
		mix(p.luxury_rate);
		for (&war, &treaties) in p.at_war.iter().zip(&p.treaties) {
			mix(i32::from(war));
			mix(treaties as i32);
		}
	}
	hash
}

/// The original debug unit creator can place a Worker in a city
/// (0x004e6cb0). Issue the original trade route order (0x004d9810) and let
/// the worker choose a destination as in its turn (0x00462670).
fn test_automated_route_fallback(h: &mut Harness) {
	let save = "saves/rome_multiplayer.SAV";
	h.load_save(save);
	let main = h.ui.console.id;
	let capital = find_city(&h.gs, h.gs.players[1].capital);
	h.require(
		capital.is_some_and(|c| h.gs.cities[c].name.view() == b"Rome")
			&& h.gs.game.human_players & 2 != 0,
		"The saved player controls Rome and its workers",
	);
	let capital = capital.unwrap();
	let r#type = type_named(&h.gs, "Worker");
	h.require(r#type.is_some(), "The scenario has a Worker type");
	let r#type = r#type.unwrap();
	let (home_x, home_y) = (
		i32::from(h.gs.cities[capital].x),
		i32::from(h.gs.cities[capital].y),
	);
	let assign_worker = |h: &mut Harness| {
		let worker = Leader::spawn_unit(&mut h.cx(), 1, r#type, home_x, home_y, -1, -1, 1, 0, -1);
		h.require(worker.is_some(), "The capital can hold a worker");
		let worker = worker.unwrap();
		Console::auto_build_trade_network(&mut h.ui_cx(), main, worker);
		h.require(
			h.gs.units[worker].orders == Unit::BUILD_TRADE_NETWORK,
			"The Worker accepted the trade route order",
		);
		h.set_game_rng(SEED);
		h.set_crt_rng(SEED);
		Unit::ai_do_build_trade_network(&mut h.cx(), worker);
		worker
	};
	let (first_worker, new_worker) = (1, 5);
	let first = assign_worker(h);
	for _ in first_worker + 1..new_worker {
		assign_worker(h);
	}
	let last = assign_worker(h);
	let (x, y) = (h.gs.units[last].goto_x, h.gs.units[last].goto_y);
	// With the four routes assigned, the original searches again without
	// rejecting assigned targets (0x00462e5f and 0x004630a6).
	h.require(
		h.gs.scenario.map.in_bounds(x, y)
			&& x == h.gs.units[first].goto_x
			&& y == h.gs.units[first].goto_y,
		"The fifth worker follows the first worker's assigned route",
	);
	let workers = Leader::ai_num_workers_road_rail_colony_to(&mut h.gs, 1, x, y);
	let l = &h.gs.units[last];
	let r = Record::new()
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
		.hex("rng", h.game_rng())
		.hex("crt_rng", h.crt_rng());
	h.check("falls_back_to_assigned_route", r);
}

/// The governor's assignment (0x00435520) after the player turns a worked
/// tile's worker into a specialist on the city screen, at each of the
/// governor's settings.
fn test_governor_assignment(h: &mut Harness) {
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
		h.load_save("saves/iroquois_growth_limit.SAV");
		let city = find_city(&h.gs, h.gs.players[1].capital);
		h.require(
			city.is_some_and(|c| h.gs.cities[c].name.view() == b"Salamanca"),
			"The saved capital is Salamanca",
		);
		let city = city.unwrap();
		let location = |gs: &GameState, index: i32| {
			let (dx, dy) = neighbor_offset(index);
			let c = &gs.cities[city];
			(
				gs.scenario.map.wrap_x(i32::from(c.x) + dx),
				gs.scenario.map.wrap_y(i32::from(c.y) + dy),
			)
		};
		h.gs.cities[city].set_governor(0);
		let worst = City::ai_worst_working_tile(&mut h.gs, city);
		h.require(worst > 0, "The saved city is already working tiles");
		let specialists = h.gs.cities[city].population.specialists;
		// Clicking a worked tile (city_tile_in_radius_clicked, 0x004bb950) turns its
		// worker into a specialist when the governor is disabled.
		city_tile_in_radius_clicked(&mut h.ui_cx(), city, worst);
		h.require(
			h.gs.cities[city].population.specialists == specialists + 1,
			"The click adds a specialist",
		);
		// The governor's settings (Governor::apply) use the same bits the
		// assignment reads. The city-centre click passes 1.
		h.gs.cities[city].set_governor(governor);
		h.set_game_rng(SEED);
		h.set_crt_rng(SEED);
		let (candidate_x, candidate_y) = location(&h.gs, worst);
		let free_value = City::ai_tile_value(&mut h.gs, city, candidate_x, candidate_y, 0);
		let r = Record::new()
			.add("tile", worst)
			.add("free_value", free_value)
			.hex("rng", h.game_rng());
		h.check_in("city_ai_tile_value", "0x0042b670", name, r);
		City::ai_employ_citizens(&mut h.gs, city, reassign);
		let mut worked = 0u32;
		for index in 1..21 {
			let (x, y) = location(&h.gs, index);
			if !h.gs.scenario.map.in_bounds(x, y) {
				continue;
			}
			if i32::from(h.gs.tiles[tile_at(&h.gs, x, y)].city_area) == h.gs.cities[city].id {
				worked |= 1 << index;
			}
		}
		let c = &h.gs.cities[city];
		let r = Record::new()
			.add("specialists", c.population.specialists)
			.hex("worked", worked)
			.add("food", c.yields[City::FOOD_SURPLUS as usize])
			.add("shields", c.yields[City::SHIELDS_NET as usize])
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check(name, r);
	}
}

/// Whether the AI has a proposal for `q` that its forced meeting makes
/// (0x00439a10's makers, by attitude).
fn has_forced_proposal(gs: &mut GameState, ai: i32, q: i32) -> bool {
	type Maker = fn(&mut GameState, i32, &mut OfferList, &mut OfferList, i32, bool, bool) -> bool;
	let makers: [Maker; 4] = [
		Leader::ai_create_luxury_trade_offer,
		Leader::ai_create_tech_trade_offer,
		Leader::ai_create_territory_map_trade_offer,
		Leader::ai_create_world_map_trade_offer,
	];
	makers.into_iter().any(|make| {
		let (mut first, mut second) = (OfferList::default(), OfferList::default());
		make(gs, ai, &mut first, &mut second, q, false, true)
	}) || {
		let (mut first, mut second) = (OfferList::default(), OfferList::default());
		let mut third = -1;
		Leader::ai_create_communications_offer(
			gs,
			ai,
			&mut first,
			&mut second,
			q,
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
fn test_human_meetings(h: &mut Harness) {
	const CONTACT_NEW: u32 = 0x40;
	for (save, ai) in [
		("saves/persia_cultures_industrial.SAV", 2i32),
		("saves/benchmark_civ3complete.SAV", 3),
		("saves/iroquois_growth_limit.SAV", 6),
	] {
		let name = format!("{}_{ai}", &save[6..save.len() - 4]);
		let record = |h: &Harness| {
			let (p, human) = (&h.gs.players[ai as usize], &h.gs.players[1]);
			Record::new()
				.add("contact", p.contact[1])
				.add("wait", p.contact_cooldown[1])
				.add(
					"threats",
					human.relations[ai as usize][Leader::BORDER_THREATS as usize],
				)
				.add("war", p.at_war[1] != 0)
				.add("treaties", p.treaties[1])
				.add("ai_gold", p.gold_key + p.gold_rest)
				.add("human_gold", human.gold_key + human.gold_rest)
				.hex("world", world_digest(&h.gs))
				.hex("rng", h.game_rng())
				.hex("crt_rng", h.crt_rng())
		};
		let fresh = |h: &mut Harness| {
			h.load_save(save);
			let main = h.ui.console.id;
			let screen_player = h.ui.windows.part::<Console>(main).screen_player;
			let knows = is_ai(&h.gs, ai)
				&& h.gs.players[ai as usize].contact[1] & Leader::HAS_CONTACT != 0
				&& screen_player == 1
				&& h.gs.game.is_offline_mp == 0;
			h.require(knows, "The AI knows the single player");
			h.set_game_rng(SEED);
			h.set_crt_rng(SEED);
		};

		fresh(h);
		h.queue_input("key ESCAPE");
		Leader::ai_first_contact(&mut h.cx(), ai, 1, false);
		let r = record(h);
		h.check_in(
			"player_hold_meeting",
			"0x0043dfd0",
			format!("{name}_greeting"),
			r,
		);

		fresh(h);
		// The start of the turn's intruder count sets the contact's
		// new-units bit (0x00446840) before it warns.
		h.gs.players[ai as usize].contact[1] |= CONTACT_NEW;
		let proposal = has_forced_proposal(&mut h.gs, ai, 1);
		let intruders = visible_intruders(&h.gs, ai);
		if proposal || intruders > 0 {
			h.queue_input("key ESCAPE");
		}
		Leader::ai_first_contact(&mut h.cx(), ai, 1, true);
		let r = record(h)
			.add("proposal", proposal)
			.add("intruders", intruders);
		h.check_in(
			"player_hold_meeting",
			"0x0043dfd0",
			format!("{name}_proposal_or_warning"),
			r,
		);

		fresh(h);
		let intruders = visible_intruders(&h.gs, ai);
		if intruders > 0 {
			h.queue_input("key ESCAPE");
		}
		Leader::ai_border_warning(&mut h.cx(), ai, 1);
		if intruders > 0 {
			let r = record(h).add("intruders", intruders);
			h.check_in("leader_ai_border_warning", "0x004380f0", &name, r);
		}

		fresh(h);
		// The threat's first answer, "Our mistake", sends the troops home;
		// Escape then leaves.
		h.queue_input("click 480 492; wait idle; key ESCAPE");
		Leader::ai_border_war(&mut h.cx(), ai, 1);
		let r = record(h);
		h.check_in("leader_ai_border_war", "0x00438370", &name, r);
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
