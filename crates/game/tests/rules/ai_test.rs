//! The rule-test groups ai, ai_players, and ai_units (split by area),
//! excluding cases that drive the real UI (`city_tile_in_radius_clicked` and
//! `Console::auto_build_trade_network`), which run in the app's rule tests.

mod cities;
mod diplomacy;
mod sites;
mod turns;
mod units;

use civ3_game::city::CityRef;
use civ3_game::player::{Leader, OfferList};
use civ3_game::state::{GameState, find_city, find_unit, scenario};
use civ3_game::unit::UnitRef;

use crate::harness::{Harness, TestEntry, rule_test};

const SEED: u32 = 0x7fed_cba9;

/// A deal's items as their words, `a,b,c/...`, or `none`
/// (OfferList::terms).
pub fn terms(offer: &OfferList) -> String {
	let mut result = Vec::new();
	let mut item = offer.head;
	while let Some(n) = item {
		let node = &offer.nodes[n];
		result.push(format!(
			"{},{},{}",
			node.item[0], node.item[1], node.item[2]
		));
		item = node.next;
	}
	if result.is_empty() {
		"none".to_owned()
	} else {
		result.join("/")
	}
}

/// A deal's list, empty, as a frame's zeroed one.
pub fn offer() -> OfferList {
	OfferList::default()
}

pub fn named(gs: &GameState, city: CityRef, name: &str) -> bool {
	gs.cities[city].name.view() == name.as_bytes()
}

pub fn city_name(gs: &GameState, city: CityRef) -> String {
	String::from_utf8_lossy(gs.cities[city].name.view()).into_owned()
}

pub fn city_xy(gs: &GameState, city: CityRef) -> (i32, i32) {
	(i32::from(gs.cities[city].x), i32::from(gs.cities[city].y))
}

pub fn owner(gs: &GameState, city: CityRef) -> i32 {
	i32::from(gs.cities[city].owner)
}

pub fn xy(gs: &GameState, unit: UnitRef) -> (i32, i32) {
	(gs.units[unit].x, gs.units[unit].y)
}

pub fn type_name_is(gs: &GameState, r#type: i32, name: &str) -> bool {
	scenario::unit_type(gs, r#type).name.view() == name.as_bytes()
}

pub fn unit_named(gs: &GameState, unit: UnitRef, name: &str) -> bool {
	type_name_is(gs, gs.units[unit].r#type, name)
}

pub fn neighbor(gs: &GameState, x: i32, y: i32, n: i32) -> (i32, i32) {
	let (dx, dy) = civ3_game::map::map::neighbor_offset(n);
	(
		gs.scenario.map.wrap_x(x + dx),
		gs.scenario.map.wrap_y(y + dy),
	)
}

/// The first unit type of `name`.
pub fn type_named(gs: &GameState, name: &str) -> Option<i32> {
	(0..gs.scenario.unit_type_count).find(|&id| type_name_is(gs, id, name))
}

/// The first building of `name`.
pub fn building_named(gs: &GameState, name: &str) -> Option<i32> {
	(0..gs.scenario.building_count)
		.find(|&id| scenario::building(gs, id).name.view() == name.as_bytes())
}

pub fn city_list(gs: &GameState) -> Vec<CityRef> {
	(0..=gs.city_list.last)
		.filter_map(|id| find_city(gs, id))
		.collect()
}

pub fn gold(gs: &GameState, player: i32) -> i32 {
	gs.players[player as usize].gold_key + gs.players[player as usize].gold_rest
}

/// A unit of the stock type `name` made in `port` for its owner, as the
/// debug unit creator does.
pub fn spawn_port_unit(h: &mut Harness, port: CityRef, name: &str) -> Option<UnitRef> {
	let (x, y) = city_xy(&h.gs, port);
	let owner_id = owner(&h.gs, port);
	let id = type_named(&h.gs, name)?;
	Leader::spawn_unit(&mut h.cx(), owner_id, id, x, y, -1, -1, 1, 0, -1)
}

pub fn is_ai(gs: &GameState, id: i32) -> bool {
	let game = &gs.game;
	id > 0 && game.active_players & (1u32 << id) != 0 && game.human_players & (1u32 << id) == 0
}

/// The first strategy bit of a unit's type, which the dispatcher follows
/// (0x004611f0), or 20 for none.
pub fn first_strategy(gs: &GameState, unit: UnitRef) -> i32 {
	let s = scenario::unit_type(gs, gs.units[unit].r#type).ai_strategies;
	(0..20).find(|&k| s & (1 << k) != 0).unwrap_or(20)
}

/// A digest of what the AI's turns change: every unit's place, orders and
/// health, every city's order and stores, and every player's treasury and
/// research. The sweeps record it after each choice.
pub fn world_digest(gs: &GameState) -> u32 {
	let mut hash = 2_166_136_261u32;
	let mut mix = |value: i32| {
		for i in 0..4 {
			hash ^= (value as u32 >> (i * 8)) & 0xff;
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
		for other in 0..Leader::COUNT as usize {
			mix(i32::from(leader.at_war[other]));
			mix(leader.treaties[other] as i32);
		}
	}
	hash
}

pub const TESTS: &[TestEntry] = &[
	rule_test!(
		"ai",
		"unit_site_unclaimed",
		"0x0044d450",
		sites::test_wrapped_site_claim
	),
	rule_test!(
		"ai",
		"game_city_site_value",
		"0x00442480",
		sites::test_site_occupancy
	),
	rule_test!(
		"ai",
		"unit_site_unclaimed",
		"0x0044d450",
		sites::test_vertical_site_claim
	),
	rule_test!(
		"ai",
		"city_sell_replaced",
		"0x00433d40",
		cities::test_power_plant_replacement
	),
	rule_test!(
		"ai",
		"unit_ai_join_army",
		"0x0044d310",
		units::test_army_boarding
	),
	rule_test!(
		"ai",
		"unit_ai_army_move",
		"0x004557d0",
		units::test_army_routes
	),
	rule_test!(
		"ai",
		"unit_capture_flag",
		"0x005c0b70",
		units::test_captive_capital
	),
	rule_test!(
		"ai",
		"player_ai_propaganda_target",
		"0x0044a630",
		units::test_espionage_targets
	),
	rule_test!(
		"ai",
		"unit_site_unclaimed",
		"0x0044d450",
		sites::test_settler_claims
	),
	rule_test!(
		"ai",
		"unit_escort_worth",
		"0x0044ad50",
		units::test_escort_scores
	),
	rule_test!(
		"ai",
		"player_find_enemy_near",
		"0x00449810",
		units::test_nearby_opponents
	),
	rule_test!(
		"ai",
		"player_best_government",
		"0x004448f0",
		units::test_government_choices
	),
	rule_test!(
		"ai",
		"player_consider_revolution",
		"0x00444a10",
		units::test_revolution_choices
	),
	rule_test!(
		"ai",
		"player_consider_mobilization",
		"0x00444b80",
		units::test_mobilization_choices
	),
	rule_test!(
		"ai",
		"player_best_target_city",
		"0x00443f80",
		units::test_city_targets
	),
	rule_test!(
		"ai",
		"city_ai_enough_defenders",
		"0x00435260",
		cities::test_garrison
	),
	rule_test!(
		"ai",
		"city_ai_base_build",
		"0x0042c8a0",
		cities::test_production_choice
	),
	rule_test!(
		"ai",
		"city_ai_unit_value",
		"0x0042c030",
		cities::test_unit_treasury_value
	),
	rule_test!(
		"ai",
		"city_ai_rush_unit",
		"0x00436a10",
		cities::test_ai_rush_unit
	),
	rule_test!(
		"ai",
		"city_ai_rush_unit",
		"0x00436a10",
		cities::test_rush_interest_reserve
	),
	rule_test!(
		"ai",
		"city_ai_take_wonder",
		"0x00436d10",
		cities::test_production_wonder
	),
	rule_test!(
		"ai",
		"game_city_site_value",
		"0x00442480",
		sites::test_city_sites
	),
	rule_test!(
		"ai",
		"game_city_site_value",
		"0x00442480",
		sites::test_site_radius
	),
	rule_test!(
		"ai",
		"game_city_site_value",
		"0x00442480",
		sites::test_site_advice_details
	),
	rule_test!(
		"ai",
		"game_city_site_value",
		"0x00442480",
		sites::test_chokepoint_score
	),
	rule_test!(
		"ai",
		"unit_ai_seek_best_tile",
		"0x0044eb10",
		units::test_telepad_positions
	),
	rule_test!(
		"ai",
		"map_city_site_value",
		"0x005d3830",
		sites::test_start_sites
	),
	rule_test!(
		"ai",
		"map_city_site_value",
		"0x005d3830",
		sites::test_irrigable_starting_terrain
	),
	rule_test!(
		"ai",
		"leader_ai_is_city_site_on_continent",
		"0x00449cf0",
		sites::test_island_without_site
	),
	rule_test!(
		"ai",
		"unit_ai_settle_move",
		"0x0045f630",
		sites::test_first_settler
	),
	rule_test!(
		"ai",
		"unit_ai_settle_move",
		"0x0045f630",
		sites::test_settler_in_full_empire
	),
	rule_test!(
		"ai",
		"unit_ai_settle_move",
		"0x0045f630",
		units::test_settler_boarding
	),
	rule_test!(
		"ai",
		"unit_ai_settle_move",
		"0x0045f630",
		units::test_settler_on_site
	),
	rule_test!(
		"ai",
		"unit_ai_naval_transport_move",
		"0x0045a170",
		units::test_settler_transport
	),
	rule_test!(
		"ai",
		"unit_ai_can_form_army",
		"0x005bc980",
		units::test_leader_choices
	),
	rule_test!(
		"ai",
		"player_ai_tech_value",
		"0x00448bf0",
		diplomacy::test_technology_choices
	),
	rule_test!(
		"ai",
		"leader_ai_diplo_factor",
		"0x00438470",
		diplomacy::test_trade_markup
	),
	rule_test!(
		"ai",
		"leader_ai_sweeten_deal_with_gold",
		"0x0043a5d0",
		diplomacy::test_trade_gold_balance
	),
	rule_test!(
		"ai",
		"leader_ai_create_mutual_protection_offer",
		"0x0043d8c0",
		diplomacy::test_pact_offer
	),
	rule_test!(
		"ai",
		"leader_ai_create_right_of_passage_offer",
		"0x0043dab0",
		diplomacy::test_passage_offer
	),
	rule_test!(
		"ai",
		"leader_ai_create_peace_treaty_offer",
		"0x0043d160",
		diplomacy::test_peace_offer
	),
	rule_test!(
		"ai",
		"leader_ai_create_tribute_demand",
		"0x0043b880",
		diplomacy::test_tribute_demands
	),
	rule_test!(
		"ai",
		"leader_ai_create_loan_offer",
		"0x0043c9b0",
		diplomacy::test_loan_offers
	),
	rule_test!(
		"ai",
		"leader_ai_create_communications_offer",
		"0x0043ceb0",
		diplomacy::test_contact_offers
	),
	rule_test!(
		"ai",
		"leader_ai_create_luxury_trade_offer",
		"0x0043c700",
		diplomacy::test_proposals
	),
	rule_test!(
		"ai",
		"player_balance_rates",
		"0x00444cc0",
		diplomacy::test_budget_rates
	),
	rule_test!(
		"ai",
		"leader_check_support",
		"0x0055dfd0",
		diplomacy::test_unit_maintenance
	),
	rule_test!(
		"ai",
		"unit_ai_enemy_interception_threat",
		"0x0044b2a0",
		units::test_air_risk
	),
	rule_test!(
		"ai",
		"player_ai_tech_value_untradeable",
		"0x00448bf0",
		diplomacy::test_untradeable_technology
	),
	rule_test!(
		"ai",
		"city_best_worker_tile",
		"0x004362d0",
		cities::test_worker_choices
	),
	rule_test!(
		"ai",
		"city_best_worker_tile",
		"0x004362d0",
		cities::test_worker_pollution
	),
	rule_test!(
		"ai",
		"unit_ai_attempt_road_rail_build",
		"0x00454700",
		cities::test_resource_roads
	),
	rule_test!(
		"ai",
		"city_ai_good_for_irrigation",
		"0x0042b820",
		cities::test_worker_terrain
	),
	rule_test!(
		"ai",
		"player_queue_ai_contact",
		"0x0056b450",
		diplomacy::test_hotseat_ai_first_meeting
	),
	rule_test!(
		"ai",
		"player_queue_ai_deal",
		"0x0056b4a0",
		diplomacy::test_hotseat_ai_offer
	),
	rule_test!(
		"ai_units",
		"unit_ai_move",
		"0x004611f0",
		turns::test_unit_turns
	),
	rule_test!(
		"ai_units",
		"player_run_unit_orders",
		"0x00449b20",
		turns::test_player_unit_orders
	),
	rule_test!(
		"ai_players",
		"perform_interturn",
		"0x004f5ef0",
		turns::test_first_turn_capitals
	),
	rule_test!(
		"ai_players",
		"city_ai_manage",
		"0x00433ee0",
		turns::test_city_turns
	),
	rule_test!(
		"ai_players",
		"player_suggest_research",
		"0x00449530",
		turns::test_player_choices
	),
	rule_test!(
		"ai_players",
		"player_update_government",
		"0x00444970",
		turns::test_player_turn_choices
	),
	rule_test!(
		"ai_players",
		"player_negotiate_all",
		"0x0043f370",
		turns::test_ai_trades
	),
	rule_test!(
		"ai_players",
		"leader_ai_create_trade_embargo_offer",
		"0x0043de10",
		turns::test_offers_to_human
	),
	rule_test!(
		"ai_players",
		"leader_ai_make_deals_with_human",
		"0x00439a10",
		turns::test_human_meetings
	),
	rule_test!(
		"ai_players",
		"leader_ai_make_deals_with_human",
		"0x00439a10",
		turns::test_hotseat_proposals
	),
	rule_test!(
		"ai_units",
		"unit_ai_move",
		"0x004611f0",
		turns::test_spawned_unit_turns
	),
	rule_test!(
		"ai_units",
		"unit_add_protector",
		"0x005b2cd0",
		turns::test_escort_lists
	),
	rule_test!(
		"ai_units",
		"unit_ai_barbarian_move",
		"0x0044fae0",
		units::test_barbarian_diagonal_attack
	),
	rule_test!(
		"ai_units",
		"unit_ai_react_to_empty_city",
		"0x0044d610",
		turns::test_unit_searches
	),
	rule_test!(
		"ai_players",
		"player_deal_ends",
		"0x004398b0",
		turns::test_deals_and_capital
	),
];
