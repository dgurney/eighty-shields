//! A player's start of turn: its begin_turn (the vtable's slot 0x40) and the
//! review of its units (slot 0x3c), which perform_interturn calls for each
//! player before its units move.

use civ3_base::x86::{bit, checked_div, divide_error};

use crate::biq::unit_type::UnitType;
use crate::city::City;
use crate::city::city_queries::continent_tiles;
use crate::game::Game;
use crate::map::map::city_at;
use crate::map::map_queries::nearest_city;
use crate::map::occupancy::count_units_at;
use crate::net::meetings::MpMeetings;
use crate::net::multiplayer::{is_multiplayer, is_multiplayer_host};
use crate::player::player_queries::owner_seen_by;
use crate::player::{Player, TripleList, TripleNode};
use crate::state::{Cx, GameState, find_city, find_unit, game, map, scenario};
use crate::unit::{Unit, UnitRef};

// The preferences that wake a person's sentries [guess: one where an enemy
// comes near, one where it comes into sight], with their scans' flags.
const WAKE_ON_ENEMY_NEAR: u32 = 0x4000;
const WAKE_ON_ENEMY_SEEN: u32 = 0x8000;
// A unit's states: none, fortified and sentried [guess].
const STATE_NONE: i32 = 0;
const STATE_FORTIFIED: i32 = 1;
const STATE_SENTRY: i32 = 0xf;
// The states 2 to 14, which a person's sentries' wake leaves alone.
const STATE_ORDERS_LOW: i32 = 2;
const STATE_ORDERS_HIGH: i32 = 0xf;
// A fortified unit's status bits that wake it [guess: on the watch].
const STATUS_WATCH: u32 = 0x180;
const STATUS_WATCH_NEAR: u32 = 0x100;
// The enemy scan's radius.
const SCAN_RADIUS: i32 = 9;
// The cities in use at most for a new city's site to be looked for, and the
// player's flag that one exists.
const SITE_CITY_LIMIT: i32 = 0x200;
const FLAG_CITY_SITE: u32 = 4;
// The draw on which recompute_landmasses chooses targets anew (1 in 6).
const LANDMASS_TARGETS_DRAW: u32 = 6;
// The AI's strategies (PRTO ai_strategies): offence, defence, naval power,
// and those of the upgrade's third pass: naval, [guess: transport,
// carrier] and [guess: explore by sea].
const STRATEGY_OFFENCE: u32 = 1 << 0;
const STRATEGY_DEFENCE: u32 = 1 << 1;
const STRATEGY_NAVAL: u32 = 1 << 8;
const STRATEGY_THIRD_PASS: u32 = 1 << 8 | 1 << 10 | 1 << 11 | 1 << 17;
// units_by_strategy's entries of offence and naval power.
const UNITS_OFFENCE: usize = 0;
const UNITS_NAVAL: usize = 8;
// A sea's tiles above which it is no lake.
const LAKE_TILES: i32 = 20;
// The small wonder flag whose count cuts the gold an upgrade needs [guess:
// Leonardo's Workshop], and the gold by city and the share.
const SMALL_WONDER_UPGRADES: u32 = 8;
const UPGRADE_GOLD_BY_CITY: i32 = 16;
const UPGRADE_GOLD_SHARE: i32 = 1000;
// The count of wars with the players it plots war against too
// (Player::war_plotted).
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
const CONTACT_SLOT_74: u32 = 2;
const TREATY_PASSAGE: u32 = 2;
const THREAT_LARGE: i32 = 0x200;
// The relations' decay: the draw of each of the 19 fields that takes one
// off it, but the tenth, which falls by ten above ten, and the fifteenth,
// which goes to 0.
const RELATION_DRAWS: [u32; 19] = [
	0x80, 0x100, 0x200, 0x200, 0x20, 4, 0x40, 0x20, 0x20, 0, 0x10, 0x400, 0x100, 2, 0, 0x400,
	0x400, 0x80, 0x20,
];
const RELATION_BY_TEN: usize = 9;
const RELATION_CLEARED: usize = 14;
const RELATION_RANK: usize = 13;
const RELATION_TEN: i32 = 10;
// The power rank's top (unknown_24's), the grudge's growth bound by city,
// and the waits that a contact and a meeting set (unknown_b30).
const RANK_TOP: i32 = 0x20;
const GRUDGE_BY_CITY: i32 = 10;
const CONTACT_WAIT: i32 = 0x20;
// The network's notes of a contact for the screen's person, by the AI's id
// (mp_meetings), and the kinds.
const MEETING_SLOT_74: i32 = 0;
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
	let p = &gs.players[player as usize];
	i32::from(p.units_by_strategy[strategy]) > p.city_count / 4 + 1
}

fn draw(gs: &mut GameState, limit: u32) -> bool {
	(gs.game.random.draw(limit) & 0xFFFF) == 0
}

/// A list's nodes deleted (their slot 0 with 1), each one's next read
/// first, and the list emptied.
fn clear(list: &mut TripleList) {
	let mut at = list.head;
	while let Some(node) = at {
		let next = list.nodes[node].next;
		TripleNode::delete_with(&mut list.nodes, node, 1);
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
fn military(gs: &mut GameState, u: UnitRef) -> bool {
	if Unit::attack_strength(gs, u) > 0 || Unit::defence_strength(gs, u) > 0 {
		return true;
	}
	if scenario::unit_type(gs, gs.units[u].r#type).bombard_strength > 0
		&& !Unit::has_ability(gs, u, UnitType::CRUISE_MISSILE as i32)
	{
		return true;
	}
	Unit::has_military_ability(gs, u) as u8 != 0
}

/// The gold an AI wants in its treasury for its upgrades: 16 by city, and
/// a share of 1000 over its wonders of the upgrades' flag.
fn upgrade_gold(gs: &GameState, player: i32) -> i32 {
	let cities = gs.players[player as usize].city_count;
	let mut needed = (cities as u32).wrapping_mul(UPGRADE_GOLD_BY_CITY as u32) as i32;
	let n = Player::count_wonders_with_small_flag(gs, player, SMALL_WONDER_UPGRADES, None);
	if n > 0 {
		needed = (needed as u32).wrapping_add((UPGRADE_GOLD_SHARE / n) as u32) as i32;
	}
	needed
}

impl Player {
	/// The review of its units at the start of its turn (slot 0x3c), for all
	/// but the barbarians: a person's sentries woken where an enemy is near
	/// and its fortified units on the watch where one is; whether a new
	/// city's site is left (flag 4); the slot 0x44 with a chance of a sixth.
	/// Then for an AI: in debt with no spare support while it researches at
	/// a high tax and is at war with no one, the unit its slot 0x34 names
	/// disbanded; at peace, its offensive units in cities that their type no
	/// longer suits and its old ships disbanded while it has more than a
	/// quarter of its cities of them; and its units offered an upgrade (slot
	/// 0x44), the defensive first.
	pub fn review_units(cx: &mut Cx<'_>, player: i32) {
		let pl = player as usize;
		let id = id_of(cx.gs, player);
		if id == 0 {
			return;
		}
		let scan = |gs: &mut GameState, u: UnitRef, a: bool, b: bool, d: bool| {
			let (x, y) = (gs.units[u].x, gs.units[u].y);
			let mut found = 0;
			Player::find_enemy_near(
				gs,
				player,
				x as u32,
				y as u32,
				a,
				b,
				d,
				true,
				false,
				SCAN_RADIUS,
				&mut found,
			) as u8
				!= 0
		};
		let preferences = cx.gs.game.preferences;
		if id == cx.ui.screen_player()
			&& preferences & (WAKE_ON_ENEMY_NEAR | WAKE_ON_ENEMY_SEEN) != 0
		{
			let mut i = 0;
			while i <= cx.gs.unit_list.last {
				let u = find_unit(cx.gs, i);
				i += 1;
				let Some(u) = u else {
					continue;
				};
				let unit = &cx.gs.units[u];
				if unit.owner != id {
					continue;
				}
				let state = unit.state;
				if state == STATE_NONE || state == STATE_FORTIFIED || state == STATE_SENTRY {
					continue;
				}
				if (STATE_ORDERS_LOW..STATE_ORDERS_HIGH).contains(&state) {
					continue;
				}
				let owner_id = cx.gs.players[unit.owner as usize].id;
				if !human(cx.gs, owner_id) || unit.automated != 0 {
					continue;
				}
				let stop = |cx: &mut Cx<'_>| {
					if is_multiplayer(cx.gs) {
						let unit_id = cx.gs.units[u].id;
						cx.ui.unit_set_state(cx.gs, cx.es, unit_id, 0);
					} else {
						Unit::set_state(cx, u, STATE_NONE);
					}
				};
				if cx.gs.game.preferences & WAKE_ON_ENEMY_NEAR != 0
					&& scan(cx.gs, u, true, false, true)
				{
					stop(cx);
				}
				if cx.gs.game.preferences & WAKE_ON_ENEMY_SEEN != 0
					&& scan(cx.gs, u, true, true, false)
				{
					stop(cx);
				}
			}
		}
		let mut i = 0;
		while i <= cx.gs.unit_list.last {
			let u = find_unit(cx.gs, i);
			i += 1;
			let Some(u) = u else {
				continue;
			};
			let unit = &cx.gs.units[u];
			if unit.owner != id || (unit.state != STATE_FORTIFIED && unit.state != STATE_SENTRY) {
				continue;
			}
			let status = unit.status;
			if status & STATUS_WATCH == 0
				|| !scan(cx.gs, u, false, status & STATUS_WATCH_NEAR != 0, false)
			{
				continue;
			}
			if is_multiplayer(cx.gs) && human(cx.gs, id) {
				if is_multiplayer_host(cx.gs) {
					cx.ui.unit_wake(cx.gs, cx.es, u);
				}
			} else {
				Unit::wake(cx, u);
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
					divide_error("Player::review_units");
				}
				let y = t / half;
				let x = (y & 1) + t % half * 2;
				site = Game::city_site_value(
					cx.gs,
					(x as u32 & 0xFFFF) as i32,
					(y as u32 & 0xFFFF) as i32,
					id,
					false,
					None,
				) > 0;
			}
		}
		let p = &mut cx.gs.players[pl];
		p.flags = if site {
			p.flags | FLAG_CITY_SITE
		} else {
			p.flags & !FLAG_CITY_SITE
		};
		let chance = draw(cx.gs, LANDMASS_TARGETS_DRAW);
		Player::recompute_landmasses(cx.gs, player, chance);
		if human(cx.gs, id) {
			return;
		}

		let gold = cx.gs.players[pl].treasury();
		if ((0u32.wrapping_sub(Player::compute_income(cx.gs, player) as u32) as i32) > gold
			|| (cx.gs.game.turn & 3) == 0)
			&& Player::compute_income(cx.gs, player) < 0
			&& {
				let gov = cx.gs.players[pl].government;
				Player::spare_unit_support(cx.gs, player, gov) == 0
			}
			&& cx.gs.players[pl].research != cx.gs.scenario.tech_count
			&& cx.gs.players[pl].tax_rate > cx.gs.players[pl].science_rate
			&& {
				let research = cx.gs.players[pl].research;
				Player::turns_to_research(cx.gs, player, research, false)
					> cx.gs.scenario.rules.min_research_turns
			}
			&& Player::war_count(cx.gs, player, WARS_WITH_PLOTTED) == 0
			&& let Some(u) = Player::unit_to_disband(cx.gs, player)
		{
			Unit::disband(cx, u);
		}

		if Player::war_count(cx.gs, player, WARS_WITH_PLOTTED) == 0 {
			if above_quarter(cx.gs, player, UNITS_OFFENCE) {
				let mut i = 0;
				while i <= cx.gs.unit_list.last {
					let u = find_unit(cx.gs, i);
					i += 1;
					let Some(u) = u else {
						continue;
					};
					let unit = &cx.gs.units[u];
					if unit.owner != id
						|| scenario::unit_type(cx.gs, unit.r#type).ai_strategies & STRATEGY_OFFENCE
							== 0
					{
						continue;
					}
					if Unit::containing_army(cx.gs, u).is_some()
						|| Unit::has_ability(cx.gs, u, UnitType::INVISIBLE as i32)
						|| Unit::has_ability(cx.gs, u, UnitType::HIDDEN_NATIONALITY as i32)
						|| Unit::has_ability(cx.gs, u, UnitType::DETECTS_INVISIBLE as i32)
					{
						continue;
					}
					if Unit::upgrade_type(cx.gs, u) != -1 {
						continue;
					}
					let (ux, uy) = (cx.gs.units[u].x, cx.gs.units[u].y);
					let Some(city) = city_at(cx.gs, ux, uy) else {
						continue;
					};
					let (cx_, cy) = (
						i32::from(cx.gs.cities[city].x),
						i32::from(cx.gs.cities[city].y),
					);
					let defenders = count_units_at(cx.gs, cx_, cy, 3, 1, -1, -1);
					if defenders < City::defenders_wanted(cx.gs, city) {
						continue;
					}
					let best = City::best_attacker(cx.gs, city);
					if best == -1 {
						continue;
					}
					let attack = (Unit::attack_strength(cx.gs, u) as u32).wrapping_mul(2) as i32;
					let mut obsolete = attack < scenario::unit_type(cx.gs, best).attack;
					if !obsolete && attack == scenario::unit_type(cx.gs, best).attack {
						let own_type = cx.gs.units[u].r#type;
						let ours = scenario::unit_type(cx.gs, own_type).max_move_points(cx.gs, id);
						obsolete =
							ours < scenario::unit_type(cx.gs, best).max_move_points(cx.gs, id);
					}
					if !obsolete {
						continue;
					}
					Unit::disband(cx, u);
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
					best = City::best_warship(cx.gs, city);
					break;
				}
				if best != -1 {
					let mut i = 0;
					while i <= cx.gs.unit_list.last {
						let u = find_unit(cx.gs, i);
						i += 1;
						let Some(u) = u else {
							continue;
						};
						let unit = &cx.gs.units[u];
						if unit.owner != id
							|| scenario::unit_type(cx.gs, unit.r#type).ai_strategies
								& STRATEGY_NAVAL
								== 0
						{
							continue;
						}
						if Unit::containing_army(cx.gs, u).is_some() {
							continue;
						}
						if cx.gs.units[u].escorted_unit() != -1 {
							let map = &cx.gs.scenario.map;
							let unit = &cx.gs.units[u];
							let index = ((map.width >> 1) as u32)
								.wrapping_mul(unit.y as u32)
								.wrapping_add((unit.x as u32 & 0xFFFF) / 2);
							let t = map.tile(cx.gs, (index & 0xFFFF) as i32);
							if !cx.gs.tiles[t].has_city() {
								continue;
							}
						}
						if Unit::has_ability(cx.gs, u, UnitType::INVISIBLE as i32)
							|| Unit::has_ability(cx.gs, u, UnitType::HIDDEN_NATIONALITY as i32)
							|| Unit::has_ability(cx.gs, u, UnitType::DETECTS_INVISIBLE as i32)
						{
							continue;
						}
						let b = scenario::unit_type(cx.gs, best);
						let theirs = (b.attack as u32).wrapping_add(b.defence as u32) as i32;
						let ours = (Unit::attack_strength(cx.gs, u) as u32)
							.wrapping_add(Unit::defence_strength(cx.gs, u) as u32);
						if ours.wrapping_mul(4) as i32 >= theirs {
							continue;
						}
						Unit::disband(cx, u);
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
				if let Some(u) = find_unit(cx.gs, i)
					&& cx.gs.units[u].owner == id
					&& scenario::unit_type(cx.gs, cx.gs.units[u].r#type).ai_strategies & strategies
						!= 0
				{
					Unit::ai_upgrade(cx, u);
				}
				i += 1;
			}
		}
		let mut i = 0;
		while i <= cx.gs.unit_list.last {
			if let Some(u) = find_unit(cx.gs, i)
				&& cx.gs.units[u].owner == id
			{
				let needed = upgrade_gold(cx.gs, player);
				if cx.gs.players[pl].treasury() > needed {
					Unit::ai_upgrade(cx, u);
				}
			}
			i += 1;
		}
	}

	/// The start of its turn (slot 0x40), for all but the barbarians. The
	/// threat of the units of others in its territory that it sees, by
	/// owner; from it the contact's bits of intruders and the threat's sum
	/// (unknown_db0) toward each player it is at peace with; its relations'
	/// decay. Then for an AI: its grudges (unknown_c30) by the power rank,
	/// landmass and relation 13, and the waits (unknown_b30, unknown_bb0)
	/// less one; to each player of intruders the slot 0x74, a threat or a
	/// warning, or in a network or hotseat game the person's notes of it;
	/// now and then the war's choice; the slot 0x78 toward a quarter of the
	/// AIs it has contact with; and an eighth of the turns a meeting with
	/// each person it has contact with: peace at war, else a demand of
	/// tribute, a proposal, a trade, a demand of the offer's kind or a gift,
	/// which the person's diplomacy screen, the hotseat queue or the
	/// network's pending deal takes. Last its slot 0x70. Its two deals'
	/// lists, which the AI's offers fill and the person's screen takes, are
	/// locals of its frame.
	pub fn begin_turn(cx: &mut Cx<'_>, player: i32) {
		let pl = player as usize;
		let mut deal_a = TripleList::new();
		let mut deal_b = TripleList::new();
		for deal in [&mut deal_b, &mut deal_a] {
			deal.count = 0;
			deal.head = None;
			deal.tail = None;
		}
		let id = id_of(cx.gs, player);
		if id != 0 {
			let mut threat = [0i32; Player::COUNT as usize];
			let mut i = 0;
			while i <= cx.gs.unit_list.last {
				let u = find_unit(cx.gs, i);
				i += 1;
				let Some(u) = u else {
					continue;
				};
				if !Unit::is_visible_to(cx.gs, u, id, 0) {
					continue;
				}
				let owner = owner_seen_by(cx.gs, id, u);
				if !human(cx.gs, id) && !human(cx.gs, cx.gs.players[owner as usize].id) {
					continue;
				}
				let p = &cx.gs.players[pl];
				if p.at_war[owner as usize] != 0
					|| p.contact[owner as usize] & Player::HAS_CONTACT == 0
				{
					continue;
				}
				let (ux, uy) = (cx.gs.units[u].x, cx.gs.units[u].y);
				let tile = |gs: &GameState| gs.scenario.map.tile_at(gs, ux, uy);
				if u32::from(cx.gs.tiles[tile(cx.gs)].get_territory()) & 0xFF != id as u32 {
					continue;
				}
				let add = if cx.gs.tiles[tile(cx.gs)].is_water() != 0 {
					if military(cx.gs, u) {
						THREAT_WATER_MILITARY
					} else {
						THREAT_WATER
					}
				} else {
					let landmass = cx.gs.tiles[map::tile_at(cx.gs, ux, uy)].get_landmass();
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
						if military(cx.gs, u) {
							THREAT_NEAR_MILITARY
						} else {
							THREAT_NEAR
						}
					} else if military(cx.gs, u) {
						THREAT_FAR_MILITARY
					} else {
						THREAT_FAR
					}
				};
				let at = (owner as u32 & 31) as usize;
				threat[at] = (threat[at] as u32).wrapping_add(add as u32) as i32;
			}
			for q in 1..Player::COUNT as usize {
				if game::player_in_game(cx.gs, cx.gs.players[q].id) {
					cx.gs.players[pl].contact[q] &= !CONTACT_INTRUDERS;
				}
			}
			for q in 1..Player::COUNT as usize {
				if !game::player_in_game(cx.gs, cx.gs.players[q].id)
					|| cx.gs.players[pl].at_war[q] != 0
				{
					continue;
				}
				let p = &mut cx.gs.players[pl];
				let t = threat[q];
				if t <= 0 {
					p.unknown_db0[q] /= 2;
					continue;
				}
				if p.treaties[q] & TREATY_PASSAGE == 0 && p.unknown_db0[q] == 0 {
					p.contact[q] |= CONTACT_NEW;
				}
				p.unknown_db0[q] = (p.unknown_db0[q] as u32).wrapping_add(t as u32) as i32;
				if p.treaties[q] & TREATY_PASSAGE == 0 {
					p.contact[q] |= CONTACT_PRESENT;
					if p.unknown_db0[q] >= THREAT_LARGE {
						p.contact[q] |= CONTACT_THREAT;
					}
				}
			}
			for q in 1..Player::COUNT as usize {
				if !game::player_in_game(cx.gs, cx.gs.players[q].id) || q as i32 == id {
					continue;
				}
				for k in 0..19 {
					let r = cx.gs.players[pl].relations[q][k];
					if k == RELATION_BY_TEN {
						if r > RELATION_TEN {
							cx.gs.players[pl].relations[q][k] = r - RELATION_TEN;
						}
					} else if k == RELATION_CLEARED {
						if r > 0 {
							cx.gs.players[pl].relations[q][k] = 0;
						}
					} else if r > 0 && draw(cx.gs, RELATION_DRAWS[k]) {
						cx.gs.players[pl].relations[q][k] = r - 1;
					}
				}
			}
			if !human(cx.gs, id) {
				ai_begin_turn(cx, player, &mut deal_a, &mut deal_b);
			}
			Player::expire_deals(cx, player);
		}
		for deal in [&mut deal_a, &mut deal_b] {
			clear(deal);
		}
		deal_b.destruct();
		deal_a.destruct();
	}
}

/// An AI's part of the start of its turn (begin_turn's, which makes its
/// deals' lists).
fn ai_begin_turn(cx: &mut Cx<'_>, player: i32, deal_a: &mut TripleList, deal_b: &mut TripleList) {
	let pl = player as usize;
	let id = id_of(cx.gs, player);
	// Its grudges and waits.
	for q in 1..Player::COUNT as usize {
		if !game::player_in_game(cx.gs, cx.gs.players[q].id)
			|| cx.gs.players[pl].contact[q] & Player::HAS_CONTACT == 0
		{
			continue;
		}
		let their_rank = cx.gs.players[q].unknown_24;
		let halves = cx.gs.players[pl].unknown_24 > their_rank
			|| !Player::shares_landmass(cx.gs, player, q as i32)
			|| cx.gs.players[pl].relations[q][RELATION_RANK]
				< cx.gs.players[q].relations[id as usize][Player::AGGRESSION as usize];
		let grudge = cx.gs.players[pl].unknown_c30[q];
		if halves {
			cx.gs.players[pl].unknown_c30[q] = grudge / 2;
		} else if grudge
			< (cx.gs.players[q].city_count as u32).wrapping_mul(GRUDGE_BY_CITY as u32) as i32
		{
			let step = checked_div(
				RANK_TOP - cx.gs.players[pl].unknown_24,
				RANK_TOP + 1 - their_rank,
				"Player::begin_turn",
			);
			cx.gs.players[pl].unknown_c30[q] = (step as u32).wrapping_add(grudge as u32) as i32;
		}
		let p = &mut cx.gs.players[pl];
		if p.unknown_b30[q] > 0 {
			p.unknown_b30[q] -= 1;
		}
		if p.unknown_bb0[q] > 0 {
			p.unknown_bb0[q] -= 1;
		}
	}
	// The intruders' consequences. A network game with a person in it notes
	// them for the screen's person (but its own of the slot 0x74's, which
	// waits), a hotseat game with one queues them for the person, else the
	// AI acts and meets no one it acted toward this turn.
	let mut acted = 0u32;
	for q in 1..Player::COUNT as i32 {
		if !game::player_in_game(cx.gs, cx.gs.players[q as usize].id) {
			continue;
		}
		let contact = cx.gs.players[pl].contact[q as usize];
		let kind = if contact & CONTACT_SLOT_74 != 0 {
			MEETING_SLOT_74
		} else if contact & CONTACT_THREAT != 0 {
			MEETING_THREAT
		} else if contact & CONTACT_NEW != 0 {
			MEETING_NEW
		} else {
			continue;
		};
		let person = human(cx.gs, cx.gs.players[q as usize].id) || human(cx.gs, id);
		if is_multiplayer(cx.gs) && person {
			let screen = cx.ui.screen_player();
			if (q == screen || id == screen) && !human(cx.gs, cx.gs.players[id as usize].id) {
				let meetings = &mut cx.gs.mp_object.meetings;
				set_asked(meetings, id, 1);
				meetings.kinds[id as usize] = kind;
			}
			if kind == MEETING_SLOT_74 {
				cx.gs.players[pl].unknown_b30[q as usize] = CONTACT_WAIT;
			}
			continue;
		}
		if cx.gs.game.is_offline_mp != 0 && person {
			Player::queue_ai_contact(cx.gs, q, id, kind);
			if kind == MEETING_SLOT_74 {
				cx.gs.players[pl].unknown_b30[q as usize] = CONTACT_WAIT;
			}
			continue;
		}
		if kind == MEETING_SLOT_74 {
			Player::hold_meeting(cx, player, q, true);
		} else if kind == MEETING_THREAT {
			Player::threaten_intruder(cx, player, q);
		} else {
			Player::warn_intruder(cx, player, q);
		}
		acted |= bit(q);
	}
	choose_war(cx.gs, player);
	for q in 1..Player::COUNT as i32 {
		let q_id = cx.gs.players[q as usize].id;
		if q == id || !game::player_in_game(cx.gs, q_id) || human(cx.gs, q_id) {
			continue;
		}
		if cx.gs.players[pl].contact[q as usize] & Player::HAS_CONTACT != 0 && draw(cx.gs, 4) {
			Player::propose_treaties(cx, player, q);
		}
	}
	if !draw(cx.gs, 8) {
		return;
	}

	// The meetings with the people it has contact with.
	let mut amount = 0;
	for q in 1..Player::COUNT as i32 {
		let q_id = cx.gs.players[q as usize].id;
		if q == id
			|| !game::player_in_game(cx.gs, q_id)
			|| !human(cx.gs, q_id)
			|| cx.gs.players[pl].contact[q as usize] & Player::HAS_CONTACT == 0
		{
			continue;
		}
		if !is_multiplayer(cx.gs) && cx.gs.players[pl].unknown_b30[q as usize] > 0 {
			continue;
		}
		if acted & bit(q) != 0 || !Player::would_meet_with(cx.gs, player, q) {
			continue;
		}
		let not_multiplayer = |gs: &GameState| u32::from(!is_multiplayer(gs));
		if cx.gs.players[pl].at_war[q as usize] != 0 {
			let insist = not_multiplayer(cx.gs) != 0;
			if Player::ai_offer_peace(cx.gs, player, deal_b, deal_a, q, insist) {
				offer(cx, player, q, deal_a, deal_b, OFFER_PEACE, 0, 0);
			}
			continue;
		}
		if Player::demand_tribute(cx.gs, player, deal_b, deal_a, q) {
			let their_rank = cx.gs.players[q as usize].unknown_24;
			let own_rank = cx.gs.players[pl].unknown_24;
			if RANK_TOP - own_rank <= ((RANK_TOP - their_rank) as u32).wrapping_mul(2) as i32
				&& draw(cx.gs, (RANK_TOP - own_rank) as u32)
				&& cx.gs.players[pl].relations[q as usize][RELATION_RANK]
					<= cx.gs.players[q as usize].relations[id as usize][Player::AGGRESSION as usize]
			{
				let mood = |gs: &mut GameState| {
					0u32.wrapping_sub(Player::attitude_toward(gs, player, q, 0) as u32) as i32
				};
				let limit = if mood(cx.gs) < 1 { 1 } else { mood(cx.gs) };
				if draw(cx.gs, limit as u32) {
					let race = cx.gs.players[pl].race;
					let aggression =
						scenario::civilization(cx.gs, race).effective_aggression(cx.gs);
					if draw(cx.gs, (2 - aggression) as u32) {
						offer(cx, player, q, deal_a, deal_b, OFFER_TRIBUTE, 0, 1);
						continue;
					}
				}
			}
		}
		if !draw(cx.gs, 2) && Player::propose(cx, player, q, 0) {
			continue;
		}
		let crt_rand = |cx: &mut Cx<'_>| cx.es.rand.rand() as i32;
		let flag = not_multiplayer(cx.gs);
		if Player::ai_offer_pact(cx.gs, player, deal_b, deal_a, q, flag, 1) as u8 != 0
			&& (crt_rand(cx) % 3) as i16 == 0
		{
			offer(cx, player, q, deal_a, deal_b, OFFER_PACT, 0, 0);
			continue;
		}
		let flag = not_multiplayer(cx.gs);
		if Player::ai_offer_alliance(cx.gs, player, deal_b, deal_a, q, flag, 1, &mut amount) as u8
			!= 0
			&& (crt_rand(cx) % 2) as i16 == 0
		{
			offer(
				cx,
				player,
				q,
				deal_a,
				deal_b,
				OFFER_ALLIANCE,
				amount as u32,
				0,
			);
			continue;
		}
		let flag = not_multiplayer(cx.gs);
		if Player::ai_offer_embargo(cx.gs, player, deal_b, deal_a, q, flag, 1, &mut amount) as u8
			!= 0
		{
			crt_rand(cx);
			offer(
				cx,
				player,
				q,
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
	let pl = player as usize;
	let id = id_of(gs, player);
	if !draw(gs, (RANK_TOP - gs.players[pl].unknown_24) as u32) {
		return;
	}
	if gs.game.difficulty <= 0 && !draw(gs, 0x20) {
		return;
	}
	let race = gs.players[pl].race;
	let aggression = scenario::civilization(gs, race).effective_aggression(gs);
	if !draw(gs, (12 - aggression * 2) as u32) {
		return;
	}
	if Player::war_count(gs, player, WARS_WITH_PLOTTED) != 0 && !draw(gs, 0x10) {
		return;
	}
	if gs.players[pl].government == gs.scenario.transition_government && !draw(gs, 8) {
		return;
	}
	let Some(capital) = find_city(gs, gs.players[pl].capital) else {
		return;
	};
	let c = &gs.cities[capital];
	let home = i32::from(
		gs.tiles[gs.scenario.map.tile_at(gs, i32::from(c.x), i32::from(c.y))].get_landmass(),
	);
	let optimal = Player::optimal_city_count(gs, player);
	if gs.players[pl].city_count < (optimal as u32).wrapping_mul(2) as i32 {
		let mut i = 0;
		while i < i32::from(gs.scenario.map.tile_count) {
			let half = gs.scenario.map.width >> 1;
			if half == 0 {
				divide_error("Player::begin_turn");
			}
			let t = i & 0xFFFF;
			i += 1;
			let y = t / half;
			let x = (y & 1) + t % half * 2;
			let (sx, sy) = ((x as u32 & 0xFFFF) as i32, (y as u32 & 0xFFFF) as i32);
			let tile = map::tile_at(gs, sx, sy);
			if i32::from(gs.tiles[tile].get_landmass()) != home {
				continue;
			}
			if Game::city_site_value(gs, sx, sy, id, false, None) <= 0 {
				continue;
			}
			if !draw(gs, 2) {
				return;
			}
			break;
		}
	}
	let government = gs.players[pl].government;
	if scenario::government(gs, government).war_weariness != 0 && !draw(gs, 2) {
		return;
	}
	let p = &gs.players[pl];
	let cities = p.city_count;
	let offence = i32::from(p.units_by_strategy[UNITS_OFFENCE]);
	let defence = i32::from(p.units_by_strategy[1]);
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
	if gs.players[pl].treasury() <= needed && !draw(gs, 2) {
		return;
	}
	Player::choose_war(gs, player);
}

/// The offer's way to the person: the hotseat queue, the network's pending
/// deal (one at a time) or the diplomacy screen for the screen's person;
/// then a wait before the next.
#[allow(clippy::too_many_arguments)]
fn offer(
	cx: &mut Cx<'_>,
	player: i32,
	q: i32,
	deal_a: &mut TripleList,
	deal_b: &mut TripleList,
	kind: u32,
	sub: u32,
	flag: u32,
) {
	let id = id_of(cx.gs, player);
	if human(cx.gs, cx.gs.players[q as usize].id) && cx.gs.game.is_offline_mp != 0 {
		cx.gs.players[q as usize].queue_ai_deal(
			kind as i32,
			sub as i32,
			id,
			flag as u8,
			0,
			0,
			deal_a,
			deal_b,
		);
	} else if q == cx.ui.screen_player() {
		if is_multiplayer(cx.gs) {
			let pending = &mut cx.gs.mp_object.pending_deal;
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
						to.append(node.item[0], node.item[1], node.item[2]);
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
	cx.gs.players[player as usize].unknown_b30[q as usize] = CONTACT_WAIT;
}
