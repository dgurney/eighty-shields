//! A player's start of turn: its ai_diplomacy_upkeep (the vtable's slot 0x40) and the
//! review of its units (slot 0x3c), which game_upkeep calls for each
//! player before its units move.

use crate::biq::building::Building;
use civ3_base::x86::{bit, checked_div, divide_error};

use crate::biq::unit_type::UnitPrototype;
use crate::city::City;
use crate::city::city_queries::continent_tiles;
use crate::game::Game;
use crate::map::map::city_at;
use crate::map::map_queries::nearest_city;
use crate::map::occupancy::count_units_at;
use crate::net::meetings::MpMeetings;
use crate::net::multiplayer::{is_multiplayer, is_multiplayer_host};
use crate::player::player_queries::owner_seen_by;
use crate::player::{Leader, OfferList, OfferNode};
use crate::state::{Cx, GameState, find_city, find_unit, game, map, scenario};
use crate::unit::{Unit, UnitRef};

// The enemy scan's radius.
const SCAN_RADIUS: i32 = 9;
// The cities in use at most for a new city's site to be looked for, and the
// player's flag that one exists.
const SITE_CITY_LIMIT: i32 = 0x200;
const FLAG_CITY_SITE: u32 = 4;
// The draw on which ai_update_strategy chooses targets anew (1 in 6).
const LANDMASS_TARGETS_DRAW: u32 = 6;
// The third upgrade pass includes warships, transports, carriers, and missile carriers.
const STRATEGY_OFFENCE: u32 = 1 << 0;
const STRATEGY_DEFENCE: u32 = 1 << 1;
const STRATEGY_NAVAL: u32 = 1 << 8;
const STRATEGY_THIRD_PASS: u32 = 1 << 8 | 1 << 10 | 1 << 11 | 1 << 17;
// units_by_strategy's entries of offence and naval power.
const UNITS_OFFENCE: usize = 0;
const UNITS_NAVAL: usize = 8;
// A sea's tiles above which it is no lake.
const LAKE_TILES: i32 = 20;
const UPGRADE_GOLD_BY_CITY: i32 = 16;
const UPGRADE_GOLD_SHARE: i32 = 1000;
// The count of wars with the players it plots war against too
// (Leader::war_plotted).
const WARS_WITH_PLOTTED: bool = true;
// The threat a unit in its territory adds toward its owner: on water, a
// military one's and another's; on land next to its city, and further.
const THREAT_WATER_MILITARY: i32 = 0x20;
const THREAT_WATER: i32 = 4;
const THREAT_NEAR_MILITARY: i32 = 0x100;
const THREAT_NEAR: i32 = 0x20;
const THREAT_FAR_MILITARY: i32 = 0x80;
const THREAT_FAR: i32 = 0x10;
// The contact's bits of units in its territory: those that are new, those
// there, and a threat of 0x200 or more; the treaty's right of passage.
const CONTACT_INTRUDERS: u32 = 0x18;
const CONTACT_NEW: u32 = 4;
const CONTACT_PRESENT: u32 = 8;
const CONTACT_THREAT: u32 = 0x10;
const THREAT_LARGE: i32 = 0x200;
// Draws for relation decay. Gifts and current aggression have separate
// rules, so their entries never consume a random draw.
const RELATION_DRAWS: [u32; 19] = [
	0x80, 0x100, 0x200, 0x200, 0x20, 4, 0x40, 0x20, 0x20, 0, 0x10, 0x400, 0x100, 2, 0, 0x400,
	0x400, 0x80, 0x20,
];
const GIFT_DECAY: i32 = 10;
// The demand budget grows up to a limit based on the other player's cities.
const RANK_TOP: i32 = 0x20;
const DEMAND_BUDGET_PER_CITY: i32 = 10;
const CONTACT_WAIT: i32 = 0x20;
// The network's notes of a contact for the screen's person, by the AI's id
// (mp_meetings), and the kinds.
const MEETING_FIRST_CONTACT: i32 = 0;
const MEETING_THREAT: i32 = 1;
const MEETING_NEW: i32 = 2;
// The diplomacy's kinds of the AI's offers: peace, a demand of tribute, a
// mutual protection pact, an alliance and an embargo against a third
// player (ai_offers).
const OFFER_PEACE: u32 = 0x18;
const OFFER_TRIBUTE: u32 = 2;
const OFFER_PACT: u32 = 0x1a;
const OFFER_ALLIANCE: u32 = 0x1d;
const OFFER_EMBARGO: u32 = 0x1e;

fn id_of(gs: &GameState, player: i32) -> i32 {
	gs.players[player as usize].id
}

fn human(gs: &GameState, id: i32) -> bool {
	game::player_is_human(gs, id)
}

/// The units of a strategy that it has above a quarter of its cities, and
/// one.
fn above_quarter(gs: &GameState, player: i32, strategy: usize) -> bool {
	let leader = &gs.players[player as usize];
	i32::from(leader.units_by_strategy[strategy]) > leader.city_count / 4 + 1
}

fn draw(gs: &mut GameState, limit: u32) -> bool {
	(gs.game.random.draw(limit) & 0xFFFF) == 0
}

/// A list's nodes deleted (their slot 0 with 1), each one's next read
/// first, and the list emptied.
fn clear(list: &mut OfferList) {
	let mut at = list.head;
	while let Some(node) = at {
		let next = list.nodes[node].next;
		OfferNode::delete_with(&mut list.nodes, node, true);
		at = next;
	}
	list.head = None;
	list.tail = None;
	list.count = 0;
}

/// Whether the AI `id` asks for a meeting, as a byte of mp_meetings: past
/// the twelve bytes of `asked`, the original's byte goes into `kinds`, which
/// they overlap, as the network's poll reads them.
fn set_asked(meetings: &mut MpMeetings, id: i32, value: u8) {
	let at = id as u32 as usize;
	if at < meetings.asked.len() {
		meetings.asked[at] = value;
		return;
	}
	let byte = at - meetings.asked.len();
	if let Some(kind) = meetings.kinds.get_mut(byte / 4) {
		let mut bytes = kind.to_le_bytes();
		bytes[byte % 4] = value;
		*kind = i32::from_le_bytes(bytes);
	}
}

/// Whether a unit counts as military in the threat it adds: one with an
/// attack, a defence, a bombard without ability 3, or else
/// unit_has_military_ability's.
fn military(gs: &mut GameState, unit: UnitRef) -> bool {
	if Unit::attack_strength(gs, unit) > 0 || Unit::defence_strength(gs, unit) > 0 {
		return true;
	}
	if scenario::unit_type(gs, gs.units[unit].r#type).bombard_strength > 0
		&& !Unit::has_ability(gs, unit, UnitPrototype::CRUISE_MISSILE as i32)
	{
		return true;
	}
	Unit::has_military_ability(gs, unit)
}

/// The AI reserves 16 gold per city for upgrades. With interest-bearing
/// small wonders (Wall Street in the standard rules), it also keeps enough
/// gold to reach the 50-gold interest cap.
fn upgrade_gold(gs: &GameState, player: i32) -> i32 {
	let cities = gs.players[player as usize].city_count;
	let mut needed = (cities as u32).wrapping_mul(UPGRADE_GOLD_BY_CITY as u32) as i32;
	let n = Leader::count_wonders_with_small_flag(gs, player, Building::TREASURY_INTEREST, None);
	if n > 0 {
		needed = (needed as u32).wrapping_add((UPGRADE_GOLD_SHARE / n) as u32) as i32;
	}
	needed
}

impl Leader {
	/// The review of its units at the start of its turn (slot 0x3c), for all
	/// but the barbarians. Cancel orders according to the player's preferences,
	/// then wake sentries according to their status bits. Check whether a new
	/// city site remains and recompute landmass targets with a one-in-six chance.
	/// Then for an AI: in debt with no spare support while it researches at
	/// a high tax and is at war with no one, the unit its slot 0x34 names
	/// disbanded; at peace, its offensive units in cities that their type no
	/// longer suits and its old ships disbanded while it has more than a
	/// quarter of its cities of them; and its units offered an upgrade (slot
	/// 0x44), the defensive first.
	pub fn ai_units_upkeep(cx: &mut Cx<'_>, player: i32) {
		let player_index = player as usize;
		let id = id_of(cx.gs, player);
		if id == 0 {
			return;
		}
		let scan = |gs: &mut GameState,
		            unit_ref: UnitRef,
		            by_sight: bool,
		            at_war_only: bool,
		            at_peace_only: bool| {
			let (x, y) = (gs.units[unit_ref].x, gs.units[unit_ref].y);
			let mut found = 0;
			Leader::ai_check_for_enemy(
				gs,
				player,
				x as u32,
				y as u32,
				by_sight,
				at_war_only,
				at_peace_only,
				true,
				false,
				SCAN_RADIUS,
				&mut found,
			) as u8
				!= 0
		};
		let preferences = cx.gs.game.preferences;
		if id == cx.ui.screen_player()
			&& preferences & (Game::CANCEL_ORDERS_FOR_FRIENDLY | Game::CANCEL_ORDERS_FOR_ENEMY) != 0
		{
			let mut i = 0;
			while i <= cx.gs.unit_list.last {
				let unit_ref = find_unit(cx.gs, i);
				i += 1;
				let Some(unit_ref) = unit_ref else {
					continue;
				};
				let unit = &cx.gs.units[unit_ref];
				if unit.owner != id {
					continue;
				}
				let orders = unit.orders;
				if orders == Unit::NO_ORDERS
					|| orders == Unit::FORTIFIED
					|| orders == Unit::AIR_SUPERIORITY
				{
					continue;
				}
				if (Unit::FIRST_JOB..=Unit::LAST_JOB).contains(&orders) {
					continue;
				}
				let owner_id = cx.gs.players[unit.owner as usize].id;
				if !human(cx.gs, owner_id) || unit.automated != 0 {
					continue;
				}
				let stop = |cx: &mut Cx<'_>| {
					if is_multiplayer(cx.gs) {
						let unit_id = cx.gs.units[unit_ref].id;
						cx.ui
							.send_change_order(cx.gs, cx.es, unit_id, Unit::NO_ORDERS);
					} else {
						Unit::set_orders(cx, unit_ref, Unit::NO_ORDERS);
					}
				};
				if cx.gs.game.preferences & Game::CANCEL_ORDERS_FOR_FRIENDLY != 0
					&& scan(cx.gs, unit_ref, true, false, true)
				{
					stop(cx);
				}
				if cx.gs.game.preferences & Game::CANCEL_ORDERS_FOR_ENEMY != 0
					&& scan(cx.gs, unit_ref, true, true, false)
				{
					stop(cx);
				}
			}
		}
		let mut i = 0;
		while i <= cx.gs.unit_list.last {
			let unit_ref = find_unit(cx.gs, i);
			i += 1;
			let Some(unit_ref) = unit_ref else {
				continue;
			};
			let unit = &cx.gs.units[unit_ref];
			if unit.owner != id
				|| (unit.orders != Unit::FORTIFIED && unit.orders != Unit::AIR_SUPERIORITY)
			{
				continue;
			}
			let status = unit.status;
			if status & Unit::SENTRY_FLAGS == 0
				|| !scan(
					cx.gs,
					unit_ref,
					false,
					status & Unit::SENTRY_ENEMY_ONLY != 0,
					false,
				) {
				continue;
			}
			if is_multiplayer(cx.gs) && human(cx.gs, id) {
				if is_multiplayer_host(cx.gs) {
					cx.ui.send_unit_activate(cx.gs, cx.es, unit_ref);
				}
			} else {
				Unit::wake(cx, unit_ref);
			}
		}
		let mut site = false;
		let cities = &cx.gs.city_list;
		if cities.last - cities.free_count + 1 < SITE_CITY_LIMIT {
			let mut i = 0;
			while i < i32::from(cx.gs.scenario.map.tile_count) && !site {
				let half = cx.gs.scenario.map.width >> 1;
				let t = i & 0xFFFF;
				i += 1;
				if half == 0 {
					divide_error("Leader::ai_units_upkeep");
				}
				let y = t / half;
				let x = (y & 1) + t % half * 2;
				site = Game::ai_site_value(
					cx.gs,
					(x as u32 & 0xFFFF) as i32,
					(y as u32 & 0xFFFF) as i32,
					id,
					false,
					None,
				) > 0;
			}
		}
		let leader = &mut cx.gs.players[player_index];
		leader.flags = if site {
			leader.flags | FLAG_CITY_SITE
		} else {
			leader.flags & !FLAG_CITY_SITE
		};
		let chance = draw(cx.gs, LANDMASS_TARGETS_DRAW);
		Leader::ai_update_strategy(cx.gs, player, chance);
		if human(cx.gs, id) {
			return;
		}

		let gold = cx.gs.players[player_index].treasury();
		if ((0u32.wrapping_sub(Leader::net_gold_per_turn(cx.gs, player) as u32) as i32) > gold
			|| (cx.gs.game.turn & 3) == 0)
			&& Leader::net_gold_per_turn(cx.gs, player) < 0
			&& {
				let gov = cx.gs.players[player_index].government;
				Leader::extra_free_units(cx.gs, player, gov) == 0
			}
			&& cx.gs.players[player_index].research != cx.gs.scenario.tech_count
			&& cx.gs.players[player_index].tax_rate > cx.gs.players[player_index].science_rate
			&& {
				let research = cx.gs.players[player_index].research;
				Leader::tech_turns_left(cx.gs, player, research, false)
					> cx.gs.scenario.rules.min_research_turns
			}
			&& Leader::num_civs_at_war_with(cx.gs, player, WARS_WITH_PLOTTED) == 0
			&& let Some(u) = Leader::ai_pick_unit_to_disband(cx.gs, player)
		{
			Unit::disband(cx, u);
		}

		if Leader::num_civs_at_war_with(cx.gs, player, WARS_WITH_PLOTTED) == 0 {
			if above_quarter(cx.gs, player, UNITS_OFFENCE) {
				let mut i = 0;
				while i <= cx.gs.unit_list.last {
					let unit_ref = find_unit(cx.gs, i);
					i += 1;
					let Some(unit_ref) = unit_ref else {
						continue;
					};
					let unit = &cx.gs.units[unit_ref];
					if unit.owner != id
						|| scenario::unit_type(cx.gs, unit.r#type).ai_strategies & STRATEGY_OFFENCE
							== 0
					{
						continue;
					}
					if Unit::containing_army(cx.gs, unit_ref).is_some()
						|| Unit::has_ability(cx.gs, unit_ref, UnitPrototype::INVISIBLE as i32)
						|| Unit::has_ability(
							cx.gs,
							unit_ref,
							UnitPrototype::HIDDEN_NATIONALITY as i32,
						)
						|| Unit::has_ability(
							cx.gs,
							unit_ref,
							UnitPrototype::DETECTS_INVISIBLE as i32,
						) {
						continue;
					}
					if Unit::upgrade_type(cx.gs, unit_ref) != -1 {
						continue;
					}
					let (ux, uy) = (cx.gs.units[unit_ref].x, cx.gs.units[unit_ref].y);
					let Some(city) = city_at(cx.gs, ux, uy) else {
						continue;
					};
					let (cx_, cy) = (
						i32::from(cx.gs.cities[city].x),
						i32::from(cx.gs.cities[city].y),
					);
					let defenders = count_units_at(cx.gs, cx_, cy, 3, 1, -1, -1);
					if defenders < City::ai_min_defenders(cx.gs, city) {
						continue;
					}
					let best = City::ai_best_offensive_land_unit(cx.gs, city);
					if best == -1 {
						continue;
					}
					let attack =
						(Unit::attack_strength(cx.gs, unit_ref) as u32).wrapping_mul(2) as i32;
					let mut obsolete = attack < scenario::unit_type(cx.gs, best).attack;
					if !obsolete && attack == scenario::unit_type(cx.gs, best).attack {
						let own_type = cx.gs.units[unit_ref].r#type;
						let ours = scenario::unit_type(cx.gs, own_type).max_move_points(cx.gs, id);
						obsolete =
							ours < scenario::unit_type(cx.gs, best).max_move_points(cx.gs, id);
					}
					if !obsolete {
						continue;
					}
					Unit::disband(cx, unit_ref);
					if !above_quarter(cx.gs, player, UNITS_OFFENCE) {
						break;
					}
				}
			}
			if above_quarter(cx.gs, player, UNITS_NAVAL) {
				let mut best = -1;
				let mut i = 0;
				while i <= cx.gs.city_list.last {
					let city = find_city(cx.gs, i);
					i += 1;
					let Some(city) = city else {
						continue;
					};
					if i32::from(cx.gs.cities[city].owner) != id {
						continue;
					}
					let sea = City::largest_adjacent_sea(cx.gs, city);
					if sea == -1 || continent_tiles(cx.gs, sea) <= LAKE_TILES {
						continue;
					}
					if !City::reaches_capital(cx.gs, city) {
						continue;
					}
					// The original goes on to the upgrades where it finds no
					// warship, as the disbanding below needs one.
					best = City::ai_best_naval_power_unit(cx.gs, city);
					break;
				}
				if best != -1 {
					let mut i = 0;
					while i <= cx.gs.unit_list.last {
						let unit_ref = find_unit(cx.gs, i);
						i += 1;
						let Some(unit_ref) = unit_ref else {
							continue;
						};
						let unit = &cx.gs.units[unit_ref];
						if unit.owner != id
							|| scenario::unit_type(cx.gs, unit.r#type).ai_strategies
								& STRATEGY_NAVAL
								== 0
						{
							continue;
						}
						if Unit::containing_army(cx.gs, unit_ref).is_some() {
							continue;
						}
						if cx.gs.units[unit_ref].protected_unit() != -1 {
							let map = &cx.gs.scenario.map;
							let unit = &cx.gs.units[unit_ref];
							let index = ((map.width >> 1) as u32)
								.wrapping_mul(unit.y as u32)
								.wrapping_add((unit.x as u32 & 0xFFFF) / 2);
							let t = map.tile(cx.gs, (index & 0xFFFF) as i32);
							if !cx.gs.tiles[t].has_city() {
								continue;
							}
						}
						if Unit::has_ability(cx.gs, unit_ref, UnitPrototype::INVISIBLE as i32)
							|| Unit::has_ability(
								cx.gs,
								unit_ref,
								UnitPrototype::HIDDEN_NATIONALITY as i32,
							)
							|| Unit::has_ability(
								cx.gs,
								unit_ref,
								UnitPrototype::DETECTS_INVISIBLE as i32,
							) {
							continue;
						}
						let prototype = scenario::unit_type(cx.gs, best);
						let theirs =
							(prototype.attack as u32).wrapping_add(prototype.defence as u32) as i32;
						let ours = (Unit::attack_strength(cx.gs, unit_ref) as u32)
							.wrapping_add(Unit::defence_strength(cx.gs, unit_ref) as u32);
						if ours.wrapping_mul(4) as i32 >= theirs {
							continue;
						}
						Unit::disband(cx, unit_ref);
						if !above_quarter(cx.gs, player, UNITS_NAVAL) {
							break;
						}
					}
				}
			}
		}
		for strategies in [STRATEGY_DEFENCE, STRATEGY_OFFENCE, STRATEGY_THIRD_PASS] {
			let mut i = 0;
			while i <= cx.gs.unit_list.last {
				if let Some(unit_ref) = find_unit(cx.gs, i)
					&& cx.gs.units[unit_ref].owner == id
					&& scenario::unit_type(cx.gs, cx.gs.units[unit_ref].r#type).ai_strategies
						& strategies
						!= 0
				{
					Unit::ai_upgrade(cx, unit_ref);
				}
				i += 1;
			}
		}
		let mut i = 0;
		while i <= cx.gs.unit_list.last {
			if let Some(unit_ref) = find_unit(cx.gs, i)
				&& cx.gs.units[unit_ref].owner == id
			{
				let needed = upgrade_gold(cx.gs, player);
				if cx.gs.players[player_index].treasury() > needed {
					Unit::ai_upgrade(cx, unit_ref);
				}
			}
			i += 1;
		}
	}

	/// The start of its turn (slot 0x40), for all but the barbarians. The
	/// threat of the units of others in its territory that it sees, by
	/// owner; from it the contact's bits of intruders and the threat's sum
	/// (intruder_threat) toward each player it is at peace with; its relations'
	/// decay. The AI adjusts its demand budget by power rank, shared
	/// landmass, and relation 13, and decrements its diplomatic timers.
	/// Each intruder's owner receives a threat or a
	/// warning, or in a network or hotseat game the person's notes of it;
	/// now and then the war's choice; the slot 0x78 toward a quarter of the
	/// AIs it has contact with; and an eighth of the turns a meeting with
	/// each person it has contact with: peace at war, else a demand of
	/// tribute, a proposal, a trade, a demand of the offer's kind or a gift,
	/// which the person's diplomacy screen, the hotseat queue or the
	/// network's pending deal takes. Last its slot 0x70. Its two deals'
	/// lists, which the AI's offers fill and the person's screen takes, are
	/// locals of its frame.
	pub fn ai_diplomacy_upkeep(cx: &mut Cx<'_>, player: i32) {
		let player_index = player as usize;
		let mut deal_a = OfferList::new();
		let mut deal_b = OfferList::new();
		for deal in [&mut deal_b, &mut deal_a] {
			deal.count = 0;
			deal.head = None;
			deal.tail = None;
		}
		let id = id_of(cx.gs, player);
		if id != 0 {
			let mut threat = [0i32; Leader::COUNT as usize];
			let mut i = 0;
			while i <= cx.gs.unit_list.last {
				let unit = find_unit(cx.gs, i);
				i += 1;
				let Some(unit) = unit else {
					continue;
				};
				if !Unit::is_visible_to(cx.gs, unit, id, 0) {
					continue;
				}
				let owner = owner_seen_by(cx.gs, id, unit);
				if !human(cx.gs, id) && !human(cx.gs, cx.gs.players[owner as usize].id) {
					continue;
				}
				let leader = &cx.gs.players[player_index];
				if leader.at_war[owner as usize] != 0
					|| leader.contact[owner as usize] & Leader::HAS_CONTACT == 0
				{
					continue;
				}
				let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
				let tile = |gs: &GameState| gs.scenario.map.tile_at(gs, ux, uy);
				if u32::from(cx.gs.tiles[tile(cx.gs)].territory()) & 0xFF != id as u32 {
					continue;
				}
				let add = if cx.gs.tiles[tile(cx.gs)].is_water() {
					if military(cx.gs, unit) {
						THREAT_WATER_MILITARY
					} else {
						THREAT_WATER
					}
				} else {
					let landmass = cx.gs.tiles[map::tile_at(cx.gs, ux, uy)].continent();
					nearest_city(
						cx.gs,
						ux,
						uy,
						id,
						i32::from(landmass),
						0xFFFF_FFFFu32 as i32,
						0xFFFF_FFFFu32 as i32,
						None,
					);
					if cx.gs.nearest_city_steps == 1 {
						if military(cx.gs, unit) {
							THREAT_NEAR_MILITARY
						} else {
							THREAT_NEAR
						}
					} else if military(cx.gs, unit) {
						THREAT_FAR_MILITARY
					} else {
						THREAT_FAR
					}
				};
				let at = (owner as u32 & 31) as usize;
				threat[at] = (threat[at] as u32).wrapping_add(add as u32) as i32;
			}
			for other in 1..Leader::COUNT as usize {
				if game::player_in_game(cx.gs, cx.gs.players[other].id) {
					cx.gs.players[player_index].contact[other] &= !CONTACT_INTRUDERS;
				}
			}
			for other in 1..Leader::COUNT as usize {
				if !game::player_in_game(cx.gs, cx.gs.players[other].id)
					|| cx.gs.players[player_index].at_war[other] != 0
				{
					continue;
				}
				let leader = &mut cx.gs.players[player_index];
				let t = threat[other];
				if t <= 0 {
					leader.intruder_threat[other] /= 2;
					continue;
				}
				if leader.treaties[other] & Leader::TREATY_PASSAGE == 0
					&& leader.intruder_threat[other] == 0
				{
					leader.contact[other] |= CONTACT_NEW;
				}
				leader.intruder_threat[other] =
					(leader.intruder_threat[other] as u32).wrapping_add(t as u32) as i32;
				if leader.treaties[other] & Leader::TREATY_PASSAGE == 0 {
					leader.contact[other] |= CONTACT_PRESENT;
					if leader.intruder_threat[other] >= THREAT_LARGE {
						leader.contact[other] |= CONTACT_THREAT;
					}
				}
			}
			for other in 1..Leader::COUNT as usize {
				if !game::player_in_game(cx.gs, cx.gs.players[other].id) || other as i32 == id {
					continue;
				}
				for k in 0..19 {
					let r = cx.gs.players[player_index].relations[other][k];
					if k == Leader::GIFT_VALUE as usize {
						if r > GIFT_DECAY {
							cx.gs.players[player_index].relations[other][k] = r - GIFT_DECAY;
						}
					} else if k == Leader::AGGRESSION_NOW as usize {
						if r > 0 {
							cx.gs.players[player_index].relations[other][k] = 0;
						}
					} else if r > 0 && draw(cx.gs, RELATION_DRAWS[k]) {
						cx.gs.players[player_index].relations[other][k] = r - 1;
					}
				}
			}
			if !human(cx.gs, id) {
				ai_begin_turn(cx, player, &mut deal_a, &mut deal_b);
			}
			Leader::ai_deal_upkeep(cx, player);
		}
		for deal in [&mut deal_a, &mut deal_b] {
			clear(deal);
		}
		deal_b.destruct();
		deal_a.destruct();
	}
}

/// An AI's part of the start of its turn (ai_diplomacy_upkeep's, which makes its
/// deals' lists).
fn ai_begin_turn(cx: &mut Cx<'_>, player: i32, deal_a: &mut OfferList, deal_b: &mut OfferList) {
	let player_index = player as usize;
	let id = id_of(cx.gs, player);
	// A stronger rival on the same landmass can extract larger concessions.
	for other in 1..Leader::COUNT as usize {
		if !game::player_in_game(cx.gs, cx.gs.players[other].id)
			|| cx.gs.players[player_index].contact[other] & Leader::HAS_CONTACT == 0
		{
			continue;
		}
		let their_rank = cx.gs.players[other].power_rank;
		let halves = cx.gs.players[player_index].power_rank > their_rank
			|| !Leader::shares_landmass(cx.gs, player, other as i32)
			|| cx.gs.players[player_index].relations[other][Leader::AGGRESSION as usize]
				< cx.gs.players[other].relations[id as usize][Leader::AGGRESSION as usize];
		let budget = cx.gs.players[player_index].demand_budget[other];
		if halves {
			cx.gs.players[player_index].demand_budget[other] = budget / 2;
		} else if budget
			< (cx.gs.players[other].city_count as u32).wrapping_mul(DEMAND_BUDGET_PER_CITY as u32)
				as i32
		{
			let step = checked_div(
				RANK_TOP - cx.gs.players[player_index].power_rank,
				RANK_TOP + 1 - their_rank,
				"Leader::ai_diplomacy_upkeep",
			);
			cx.gs.players[player_index].demand_budget[other] =
				(step as u32).wrapping_add(budget as u32) as i32;
		}
		let leader = &mut cx.gs.players[player_index];
		if leader.contact_cooldown[other] > 0 {
			leader.contact_cooldown[other] -= 1;
		}
		if leader.war_peace_cooldown[other] > 0 {
			leader.war_peace_cooldown[other] -= 1;
		}
	}
	// First meetings take precedence over threats and warnings. Network and
	// hotseat games defer meetings involving a human to the appropriate turn.
	let mut acted = 0u32;
	for other in 1..Leader::COUNT as i32 {
		if !game::player_in_game(cx.gs, cx.gs.players[other as usize].id) {
			continue;
		}
		let contact = cx.gs.players[player_index].contact[other as usize];
		let kind = if contact & Leader::FIRST_MEETING_PENDING != 0 {
			MEETING_FIRST_CONTACT
		} else if contact & CONTACT_THREAT != 0 {
			MEETING_THREAT
		} else if contact & CONTACT_NEW != 0 {
			MEETING_NEW
		} else {
			continue;
		};
		let person = human(cx.gs, cx.gs.players[other as usize].id) || human(cx.gs, id);
		if is_multiplayer(cx.gs) && person {
			let screen = cx.ui.screen_player();
			if (other == screen || id == screen) && !human(cx.gs, cx.gs.players[id as usize].id) {
				let meetings = &mut cx.gs.mp_peer.meetings;
				set_asked(meetings, id, 1);
				meetings.kinds[id as usize] = kind;
			}
			if kind == MEETING_FIRST_CONTACT {
				cx.gs.players[player_index].contact_cooldown[other as usize] = CONTACT_WAIT;
			}
			continue;
		}
		if cx.gs.game.is_offline_mp != 0 && person {
			Leader::queue_hotseat_contact(cx.gs, other, id, kind);
			if kind == MEETING_FIRST_CONTACT {
				cx.gs.players[player_index].contact_cooldown[other as usize] = CONTACT_WAIT;
			}
			continue;
		}
		if kind == MEETING_FIRST_CONTACT {
			Leader::ai_first_contact(cx, player, other, true);
		} else if kind == MEETING_THREAT {
			Leader::ai_border_war(cx, player, other);
		} else {
			Leader::ai_border_warning(cx, player, other);
		}
		acted |= bit(other);
	}
	choose_war(cx.gs, player);
	for other in 1..Leader::COUNT as i32 {
		let q_id = cx.gs.players[other as usize].id;
		if other == id || !game::player_in_game(cx.gs, q_id) || human(cx.gs, q_id) {
			continue;
		}
		if cx.gs.players[player_index].contact[other as usize] & Leader::HAS_CONTACT != 0
			&& draw(cx.gs, 4)
		{
			Leader::ai_make_diplomatic_deals_with_ai(cx, player, other);
		}
	}
	if !draw(cx.gs, 8) {
		return;
	}

	// The meetings with the people it has contact with.
	let mut amount = 0;
	for other in 1..Leader::COUNT as i32 {
		let q_id = cx.gs.players[other as usize].id;
		if other == id
			|| !game::player_in_game(cx.gs, q_id)
			|| !human(cx.gs, q_id)
			|| cx.gs.players[player_index].contact[other as usize] & Leader::HAS_CONTACT == 0
		{
			continue;
		}
		if !is_multiplayer(cx.gs)
			&& cx.gs.players[player_index].contact_cooldown[other as usize] > 0
		{
			continue;
		}
		if acted & bit(other) != 0 || !Leader::ai_is_willing_to_talk(cx.gs, player, other) {
			continue;
		}
		let not_multiplayer = |gs: &GameState| u32::from(!is_multiplayer(gs));
		if cx.gs.players[player_index].at_war[other as usize] != 0 {
			let insist = not_multiplayer(cx.gs) != 0;
			if Leader::ai_create_peace_treaty_offer(cx.gs, player, deal_b, deal_a, other, insist) {
				offer(cx, player, other, deal_a, deal_b, OFFER_PEACE, 0, 0);
			}
			continue;
		}
		if Leader::ai_create_tribute_demand(cx.gs, player, deal_b, deal_a, other) {
			let their_rank = cx.gs.players[other as usize].power_rank;
			let own_rank = cx.gs.players[player_index].power_rank;
			if RANK_TOP - own_rank <= ((RANK_TOP - their_rank) as u32).wrapping_mul(2) as i32
				&& draw(cx.gs, (RANK_TOP - own_rank) as u32)
				&& cx.gs.players[player_index].relations[other as usize]
					[Leader::AGGRESSION as usize]
					<= cx.gs.players[other as usize].relations[id as usize]
						[Leader::AGGRESSION as usize]
			{
				let mood = |gs: &mut GameState| {
					0u32.wrapping_sub(Leader::ai_anger_at(gs, player, other, false) as u32) as i32
				};
				let limit = if mood(cx.gs) < 1 { 1 } else { mood(cx.gs) };
				if draw(cx.gs, limit as u32) {
					let race = cx.gs.players[player_index].race;
					let aggression = scenario::civilization(cx.gs, race).aggression_level(cx.gs);
					if draw(cx.gs, (2 - aggression) as u32) {
						offer(cx, player, other, deal_a, deal_b, OFFER_TRIBUTE, 0, 1);
						continue;
					}
				}
			}
		}
		if !draw(cx.gs, 2) && Leader::ai_make_deals_with_human(cx, player, other, 0) {
			continue;
		}
		let crt_rand = |cx: &mut Cx<'_>| cx.es.rand.rand() as i32;
		let flag = not_multiplayer(cx.gs);
		if Leader::ai_create_mutual_protection_offer(cx.gs, player, deal_b, deal_a, other, flag, 1)
			&& (crt_rand(cx) % 3) as i16 == 0
		{
			offer(cx, player, other, deal_a, deal_b, OFFER_PACT, 0, 0);
			continue;
		}
		let flag = not_multiplayer(cx.gs);
		if Leader::ai_create_military_alliance_offer(
			cx.gs,
			player,
			deal_b,
			deal_a,
			other,
			flag,
			1,
			&mut amount,
		) && (crt_rand(cx) % 2) as i16 == 0
		{
			offer(
				cx,
				player,
				other,
				deal_a,
				deal_b,
				OFFER_ALLIANCE,
				amount as u32,
				0,
			);
			continue;
		}
		let flag = not_multiplayer(cx.gs);
		if Leader::ai_create_trade_embargo_offer(
			cx.gs,
			player,
			deal_b,
			deal_a,
			other,
			flag,
			1,
			&mut amount,
		) {
			crt_rand(cx);
			offer(
				cx,
				player,
				other,
				deal_a,
				deal_b,
				OFFER_EMBARGO,
				amount as u32,
				0,
			);
		}
	}
}

/// The war's choice: rarer the higher its rank, at a low difficulty, for a
/// peaceful civilization, at war, in anarchy, with a site for a city left
/// on its capital's landmass while it has fewer than twice the optimal
/// cities, under a government of war weariness, with few offensive or
/// defensive units, or without the gold for upgrades.
fn choose_war(gs: &mut GameState, player: i32) {
	let player_index = player as usize;
	let id = id_of(gs, player);
	if !draw(gs, (RANK_TOP - gs.players[player_index].power_rank) as u32) {
		return;
	}
	if gs.game.difficulty <= 0 && !draw(gs, 0x20) {
		return;
	}
	let race = gs.players[player_index].race;
	let aggression = scenario::civilization(gs, race).aggression_level(gs);
	if !draw(gs, (12 - aggression * 2) as u32) {
		return;
	}
	if Leader::num_civs_at_war_with(gs, player, WARS_WITH_PLOTTED) != 0 && !draw(gs, 0x10) {
		return;
	}
	if gs.players[player_index].government == gs.scenario.transition_government && !draw(gs, 8) {
		return;
	}
	let Some(capital) = find_city(gs, gs.players[player_index].capital) else {
		return;
	};
	let city = &gs.cities[capital];
	let home = i32::from(
		gs.tiles[gs
			.scenario
			.map
			.tile_at(gs, i32::from(city.x), i32::from(city.y))]
		.continent(),
	);
	let optimal = Leader::optimal_city_count(gs, player);
	if gs.players[player_index].city_count < (optimal as u32).wrapping_mul(2) as i32 {
		for i in 0..i32::from(gs.scenario.map.tile_count) {
			let half = gs.scenario.map.width >> 1;
			if half == 0 {
				divide_error("Leader::ai_diplomacy_upkeep");
			}
			let t = i & 0xFFFF;
			let y = t / half;
			let x = (y & 1) + t % half * 2;
			let (sx, sy) = ((x as u32 & 0xFFFF) as i32, (y as u32 & 0xFFFF) as i32);
			let tile = map::tile_at(gs, sx, sy);
			if i32::from(gs.tiles[tile].continent()) != home {
				continue;
			}
			if Game::ai_site_value(gs, sx, sy, id, false, None) <= 0 {
				continue;
			}
			if !draw(gs, 2) {
				return;
			}
			break;
		}
	}
	let government = gs.players[player_index].government;
	if scenario::government(gs, government).war_weariness != 0 && !draw(gs, 2) {
		return;
	}
	let leader = &gs.players[player_index];
	let cities = leader.city_count;
	let offence = i32::from(leader.units_by_strategy[UNITS_OFFENCE]);
	let defence = i32::from(leader.units_by_strategy[1]);
	if (offence < cities / 2 || defence < cities) && !draw(gs, 2) {
		return;
	}
	if (offence < cities / 2 || defence < (cities as u32).wrapping_mul(2) as i32) && !draw(gs, 2) {
		return;
	}
	if (offence < cities || defence < (cities as u32).wrapping_mul(2) as i32) && !draw(gs, 2) {
		return;
	}
	let needed = upgrade_gold(gs, player);
	if gs.players[player_index].treasury() <= needed && !draw(gs, 2) {
		return;
	}
	Leader::ai_declare_war(gs, player);
}

/// The offer's way to the person: the hotseat queue, the network's pending
/// deal (one at a time) or the diplomacy screen for the screen's person;
/// then a wait before the next.
#[allow(clippy::too_many_arguments)]
fn offer(
	cx: &mut Cx<'_>,
	player: i32,
	other: i32,
	deal_a: &mut OfferList,
	deal_b: &mut OfferList,
	kind: u32,
	sub: u32,
	flag: u32,
) {
	let id = id_of(cx.gs, player);
	if human(cx.gs, cx.gs.players[other as usize].id) && cx.gs.game.is_offline_mp != 0 {
		cx.gs.players[other as usize].queue_hotseat_ai_diplomacy(
			kind as i32,
			sub as i32,
			id,
			flag as u8,
			0,
			0,
			deal_a,
			deal_b,
		);
	} else if other == cx.ui.screen_player() {
		if is_multiplayer(cx.gs) {
			let pending = &mut cx.gs.mp_peer.pending_deal;
			if pending.open == 0 {
				pending.open = 1;
				pending.message = kind as i32;
				pending.arg = sub as i32;
				pending.civ = id;
				pending.no_audience = flag as u8;
				pending.meeting = 0;
				pending.their_proposal = 0;
				clear(&mut pending.our_offers);
				clear(&mut pending.their_offers);
				for (from, to) in [
					(&*deal_a, &mut pending.our_offers),
					(&*deal_b, &mut pending.their_offers),
				] {
					let mut at = from.head;
					while let Some(n) = at {
						let node = from.nodes[n];
						to.insert_at_end(node.item[0], node.item[1], node.item[2]);
						at = node.next;
					}
				}
			}
		} else {
			cx.ui.diplomacy(
				cx.gs,
				cx.es,
				kind as i32,
				sub as i32,
				id,
				flag as u8,
				0,
				0,
				Some(deal_a),
				Some(deal_b),
			);
		}
	}
	cx.gs.players[player as usize].contact_cooldown[other as usize] = CONTACT_WAIT;
}
