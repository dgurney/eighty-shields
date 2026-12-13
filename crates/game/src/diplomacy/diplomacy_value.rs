//! AI deal valuation: per-item values and trade acceptance evaluation.

use civ3_base::literals::source::MARKETPLACE_LUXURY_FACES;
use civ3_base::x86::{bit, checked_div};

use crate::biq::building::Building;
use crate::city::City;
use crate::diplomacy::attitude::apply_relation_to_value;
use crate::diplomacy::diplomacy::{cities_on, is_annual_offer};
use crate::map::map::neighbor_offset;
use crate::map::map_queries::nearest_city;
use crate::map::occupancy::{combat_occupier_at, count_units_at};
use crate::map::{Civ3World, wrap_coord};
use crate::net::multiplayer::is_multiplayer;
use crate::player::{Leader, OfferList};
use crate::state::game::{player_in_game, player_is_human};
use crate::state::{Cx, GameState, find_city, find_unit, map, scenario};

// The highest power rank and the scale of every value.
const RANK_TOP: i32 = 0x20;
const VALUE_SCALE: i32 = 20;
// The items' kinds.
const ITEM_TREATY: i32 = 0;
const ITEM_ALLIANCE: i32 = 1;
const ITEM_EMBARGO: i32 = 2;
const ITEM_MAP: i32 = 3;
const ITEM_COMMUNICATIONS: i32 = 4;
const ITEM_STRATEGIC: i32 = 5;
const ITEM_LUXURY: i32 = 6;
const ITEM_GOLD: i32 = 7;
const ITEM_TECH: i32 = 8;
const ITEM_CITY: i32 = 9;
const ITEM_UNIT: i32 = 10;
// A treaty's sub-kinds, a map's and gold's.
const TREATY_PEACE: i32 = 0;
const TREATY_PACT_ITEM: i32 = 1;
const TREATY_PASSAGE_ITEM: i32 = 2;
const MAP_WORLD: i32 = 0;
const MAP_TERRITORY: i32 = 1;
const GOLD_A_TURN: i32 = 0;
const GOLD_LUMP: i32 = 1;
// consider_trade's answers.
const ANSWER_ACCEPT: i32 = 0x24;
const ANSWER_CLOSE: i32 = 0x25;
const ANSWER_FAR: i32 = 0x26;
const ANSWER_REJECTED: i32 = 0x27;
const ANSWER_REFUSED: i32 = 0x28;
const ANSWER_TRADES: i32 = 0x2a;
const ANSWER_PASSAGE: i32 = 0x2b;
const ANSWER_PACTS: i32 = 0x2c;
// The tiles around a city that the values look at: the 24 of the peace's
// (the 8 nearest first), the 21 of a city's.
const PEACE_TILES: i32 = 25;
const NEAR_TILES: i32 = 9;
const CITY_TILES: i32 = 21;
// The units at a city that the peace counts (count_units_at's filter 6).
const DEFENDERS: u32 = 6;
// The resources and great wonders counted in a city's value.
const CITY_RESOURCE: i32 = 100;
const CITY_WONDER: i32 = 200;
// A strategic resource's worker jobs (TFRM records the value looks at),
// and the luxuries the value counts at most.
const WORKER_JOBS: i32 = 13;
const LUXURY_MOST: i32 = 11;
// The BLDG flag of an improvement that doubles a city's luxuries (a
// marketplace's).
const MARKETPLACE: u32 = 0x400;
// The value of gold: 18 a gold, as (gold * 180) / 10.
const GOLD_VALUE: i32 = 180;
const GOLD_DIVISOR: i32 = 10;

fn at(i: i32) -> usize {
	i as usize
}

fn relation(gs: &GameState, j: i32, who: i32, k: u32) -> i32 {
	gs.players[at(j)].relations[at(who)][k as usize]
}

fn pact(treaty: u32) -> bool {
	treaty & Leader::TREATY_LOCKED_ALLIANCE != 0 || treaty & Leader::TREATY_PACT != 0
}

fn players_in_game(gs: &GameState) -> i32 {
	gs.game.active_players.count_ones() as i32
}

/// The map's count of landmasses, as map::continent_count gives it.
fn landmass_count(gs: &GameState) -> i32 {
	gs.scenario.map.continent_count()
}

fn in_game(gs: &GameState, j: i32) -> bool {
	player_in_game(gs, gs.players[at(j)].id)
}

/// The value scaled by the AI's attitude toward q for an AI (the compared
/// races' difference from 100), as the treaties' values do it.
fn by_attitude(gs: &mut GameState, p: i32, q: i32, v: i32) -> i32 {
	let r = Leader::ai_racial_relationship(gs, p, q);
	apply_relation_to_value(gs, 100 - r, v, true)
}

/// The value multiplied by the regard of the third player j that a person's
/// deal names (relation k toward the AI), and by `strong` more where j is q.
fn by_third(gs: &GameState, p: i32, q: i32, j: Option<i32>, k: u32, v: i32, strong: u32) -> i32 {
	let Some(j) = j else {
		return v;
	};
	let v = v * (relation(gs, j, gs.players[at(p)].id, k) * 4 + 1);
	if j == q {
		((v as u32) << strong) as i32
	} else {
		v
	}
}

/// Of the players other has contact with and is not at war with (or that
/// are out of the game), the one whose relation k toward p is the largest,
/// other's own counting `own` times; with `ties`, other wins a tie.
fn third_of(gs: &GameState, p: i32, other: i32, k: u32, own: i32, ties: bool) -> Option<i32> {
	let pid = gs.players[at(p)].id;
	let mut best = 0;
	let mut found = None;
	for j in 1..Leader::COUNT as i32 {
		if j == pid || j > gs.game.last_player {
			continue;
		}
		if gs.players[at(other)].at_war[at(j)] != 0 && in_game(gs, j) {
			continue;
		}
		if other != j && gs.players[at(other)].contact[at(j)] & Leader::HAS_CONTACT == 0 {
			continue;
		}
		let mut v = relation(gs, j, pid, k);
		if other == j {
			v *= own;
		}
		if v > best || (ties && v > 0 && v == best && other == j) {
			best = v;
			found = Some(j);
		}
	}
	found
}

/// The third player whose regard for p in trades, pacts or passage a deal
/// with other turns on.
fn most_deals_broken_with(gs: &GameState, p: i32, other: i32) -> Option<i32> {
	third_of(gs, p, other, Leader::DEALS_BROKEN, 1, true)
}

fn most_military_retractions_with(gs: &GameState, p: i32, other: i32) -> Option<i32> {
	third_of(gs, p, other, Leader::MILITARY_PACTS_BROKEN, 4, false)
}

fn most_passage_violations_with(gs: &GameState, p: i32, other: i32) -> Option<i32> {
	third_of(gs, p, other, Leader::PASSAGE_VIOLATIONS, 4, false)
}

/// The gold a turn that p can pay: a person's income, an AI's above a gold
/// a city (computed again where there is any).
fn spare_income(gs: &mut GameState, p: i32) -> i32 {
	if player_is_human(gs, gs.players[at(p)].id) {
		return Leader::net_gold_per_turn(gs, p);
	}
	if Leader::net_gold_per_turn(gs, p) - gs.players[at(p)].city_count - 1 < 0 {
		return 0;
	}
	let cities = gs.players[at(p)].city_count;
	Leader::net_gold_per_turn(gs, p) - cities - 1
}

fn gold(amount: i32) -> i32 {
	(amount * GOLD_VALUE) / GOLD_DIVISOR
}

/// The landmass's targeted city of a player's (target_city_by_landmass), none where
/// its array does not reach the landmass.
fn target_on(gs: &GameState, q: i32, landmass: i32) -> i32 {
	gs.players[at(q)]
		.target_city_by_landmass
		.as_deref()
		.and_then(|targets| targets.get(landmass as u32 as usize))
		.copied()
		.unwrap_or(-1)
}

/// A spare copy of the resource of its own.
fn spare(gs: &GameState, p: i32, good: i32) -> bool {
	gs.players[at(p)]
		.spare_resources
		.as_deref()
		.expect("a player's spare resources")[good as u32 as usize]
		!= 0
}

impl Leader {
	/// Slot 0x94: evaluate a trade between `theirs` and `ours`, returning an
	/// answer code and its shortfalls and third party.
	pub fn ai_consider_offer(
		cx: &mut Cx<'_>,
		player: i32,
		theirs: &OfferList,
		ours: &OfferList,
		q: i32,
		random_adjust: u32,
		by_attitude_flag: u32,
		unchecked: bool,
		no_city_gift: bool,
		shortfall: &mut i32,
		lasting_shortfall: &mut i32,
		third: &mut i32,
	) -> i32 {
		*shortfall = 0;
		*lasting_shortfall = 0;
		*third = 0;
		let gs = &mut *cx.gs;
		let pid = gs.players[at(player)].id;
		let mut refuse = false;
		let mut peace = false;
		let mut pact_or_alliance = false;
		let mut city = false;
		let mut passage = false;
		let mut world_map = false;
		let mut territory_map = false;
		let mut their_world_map = false;
		let mut their_territory_map = false;
		let mut gold_turn = false;
		let mut their_gold_turn = false;
		let mut gold_once = false;
		let mut their_gold_once = false;
		let mut got = 0;
		let mut got_lasting = 0;
		let other = q;
		for [kind, sub, amount] in theirs.items() {
			let v = match kind {
				ITEM_TREATY => match sub {
					TREATY_PEACE => {
						peace = true;
						Leader::ai_peace_treaty_value(gs, player, q)
					}
					TREATY_PACT_ITEM => {
						pact_or_alliance = true;
						if !Leader::can_sign_mutual_protection_pact(gs, player, q, false)
							&& !pact(gs.players[at(player)].treaties[at(q)])
						{
							refuse = true;
						}
						Leader::ai_mutual_protection_pact_value(gs, player, q)
					}
					TREATY_PASSAGE_ITEM => {
						passage = true;
						if !Leader::can_sign_right_of_passage_treaty(gs, player, q)
							&& gs.players[at(player)].treaties[at(q)] & Leader::TREATY_PASSAGE == 0
						{
							refuse = true;
						}
						Leader::ai_right_of_passage_value(gs, player, q)
					}
					_ => 0,
				},
				ITEM_ALLIANCE => {
					pact_or_alliance = true;
					if !Leader::can_sign_military_alliance(gs, player, q, sub, false)
						&& gs.players[at(player)].alliances[at(sub)] & bit(q) == 0
					{
						refuse = true;
					}
					Leader::ai_military_alliance_against_value(gs, player, q, sub)
				}
				ITEM_EMBARGO => {
					if !Leader::can_sign_trade_embargo(gs, player, q, sub, false)
						&& gs.players[at(player)].embargoes[at(sub)] & bit(q) == 0
					{
						refuse = true;
					}
					Leader::ai_trade_embargo_against_value(gs, player, q, sub)
				}
				ITEM_MAP => match sub {
					MAP_WORLD => {
						world_map = true;
						let without = if territory_map {
							Leader::ai_map_value(gs, player, q, true)
						} else {
							0
						};
						Leader::ai_map_value(gs, player, q, false) - without
					}
					MAP_TERRITORY => {
						territory_map = true;
						if world_map {
							0
						} else {
							Leader::ai_map_value(gs, player, q, true)
						}
					}
					_ => 0,
				},
				ITEM_COMMUNICATIONS => Leader::ai_communications_value(gs, player, sub),
				ITEM_STRATEGIC => Leader::ai_resource_value(gs, player, sub, true, unchecked),
				ITEM_LUXURY => Leader::ai_luxury_value(gs, player, sub, true, unchecked),
				ITEM_GOLD => match sub {
					GOLD_A_TURN => {
						gold_turn = true;
						if !unchecked && amount > spare_income(gs, other) {
							gold(spare_income(gs, other))
						} else {
							gold(amount)
						}
					}
					GOLD_LUMP => {
						gold_once = true;
						amount
					}
					_ => 0,
				},
				ITEM_TECH => {
					if Leader::tech_permissible(gs, player, sub, q) {
						Leader::ai_tech_value(gs, player, sub, false, false)
					} else {
						0
					}
				}
				ITEM_CITY => {
					city = true;
					Leader::ai_city_value(gs, player, sub) + Leader::ai_city_value(gs, other, sub)
				}
				ITEM_UNIT => {
					Leader::ai_unit_value(gs, player, sub) + Leader::ai_unit_value(gs, other, sub)
				}
				_ => 0,
			};
			if is_annual_offer(kind, sub) {
				got_lasting += v;
			}
			got += v;
		}
		let mut given = 0;
		let mut given_lasting = 0;
		for [kind, sub, amount] in ours.items() {
			let v = match kind {
				ITEM_TREATY => match sub {
					TREATY_PEACE => {
						peace = true;
						Leader::ai_peace_treaty_value(gs, other, pid)
					}
					TREATY_PACT_ITEM => {
						pact_or_alliance = true;
						if !Leader::can_sign_mutual_protection_pact(gs, other, pid, false)
							&& !pact(gs.players[at(other)].treaties[at(pid)])
						{
							refuse = true;
						}
						Leader::ai_mutual_protection_pact_value(gs, other, pid)
					}
					TREATY_PASSAGE_ITEM => {
						passage = true;
						if !Leader::can_sign_right_of_passage_treaty(gs, other, pid)
							&& gs.players[at(other)].treaties[at(pid)] & Leader::TREATY_PASSAGE == 0
						{
							refuse = true;
						}
						Leader::ai_right_of_passage_value(gs, other, pid)
					}
					_ => 0,
				},
				ITEM_ALLIANCE => {
					pact_or_alliance = true;
					if !Leader::can_sign_military_alliance(gs, other, pid, sub, false)
						&& gs.players[at(q)].alliances[at(sub)] & bit(pid) == 0
					{
						refuse = true;
					}
					Leader::ai_military_alliance_against_value(gs, other, pid, sub)
				}
				ITEM_EMBARGO => {
					if !Leader::can_sign_trade_embargo(gs, other, pid, sub, false)
						&& gs.players[at(q)].embargoes[at(sub)] & bit(pid) == 0
					{
						refuse = true;
					}
					Leader::ai_trade_embargo_against_value(gs, other, pid, sub)
				}
				ITEM_MAP => match sub {
					MAP_WORLD => {
						their_world_map = true;
						let without = if their_territory_map {
							Leader::ai_map_value(gs, other, pid, true)
						} else {
							0
						};
						Leader::ai_map_value(gs, other, pid, false) - without
					}
					MAP_TERRITORY => {
						their_territory_map = true;
						if their_world_map {
							0
						} else {
							Leader::ai_map_value(gs, other, pid, true)
						}
					}
					_ => 0,
				},
				ITEM_COMMUNICATIONS => Leader::ai_communications_value(gs, other, sub),
				ITEM_STRATEGIC => {
					let v = Leader::ai_resource_value(gs, other, sub, true, unchecked);
					if !unchecked && !spare(gs, player, sub) {
						refuse = true;
					}
					v
				}
				ITEM_LUXURY => {
					let v = Leader::ai_luxury_value(gs, other, sub, true, unchecked);
					if !unchecked && !spare(gs, player, sub) {
						refuse = true;
					}
					v
				}
				ITEM_GOLD => match sub {
					GOLD_A_TURN => {
						their_gold_turn = true;
						if !unchecked && amount > spare_income(gs, player) {
							refuse = true;
						}
						gold(amount)
					}
					GOLD_LUMP => {
						their_gold_once = true;
						amount
					}
					_ => 0,
				},
				ITEM_TECH => Leader::ai_tech_value(gs, other, sub, false, false),
				ITEM_CITY => {
					city = true;
					Leader::ai_city_value(gs, other, sub) + Leader::ai_city_value(gs, player, sub)
				}
				ITEM_UNIT => {
					Leader::ai_unit_value(gs, other, sub) + Leader::ai_unit_value(gs, player, sub)
				}
				_ => 0,
			};
			if is_annual_offer(kind, sub) {
				given_lasting += v;
			}
			given += v;
		}
		if !peace {
			let haggle = random_adjust & 0xFF != 0;
			let by_attitude = by_attitude_flag & 0xFF != 0;
			given = Leader::ai_diplo_factor(gs, player, q, given, haggle, by_attitude);
			given_lasting =
				Leader::ai_diplo_factor(gs, player, q, given_lasting, haggle, by_attitude);
		}
		let mut answer = ANSWER_REFUSED;
		let mut wanted = given;
		let mut name_third = |j: i32, a: i32, answer: &mut i32| {
			*third = j;
			*answer = a;
		};
		'decided: {
			if refuse {
				break 'decided;
			}
			if (gold_turn && their_gold_turn) || (gold_once && their_gold_once) {
				let screen = cx.ui.screen_player();
				if is_multiplayer(cx.gs) || q != screen || pid == screen {
					break 'decided;
				}
			}
			let gs = &mut *cx.gs;
			if !peace
				&& got_lasting > 0
				&& given - given_lasting > 0
				&& let Some(j) = most_deals_broken_with(gs, other, pid)
			{
				wanted *= relation(gs, j, q, Leader::DEALS_BROKEN) * 4 + 1;
				if j == pid {
					name_third(j, ANSWER_TRADES, &mut answer);
					break 'decided;
				}
			}
			if city {
				if peace {
					let many = theirs.count as u32 > 1 && ours.count as u32 > 1;
					if many || gs.players[at(player)].at_war[at(q)] == 0 {
						break 'decided;
					}
				} else if wanted > 0 || no_city_gift {
					break 'decided;
				}
			}
			if got >= wanted {
				answer = ANSWER_ACCEPT;
			} else if got > (wanted * 7) / 8 {
				answer = ANSWER_CLOSE;
			} else if got > wanted / 2 {
				answer = ANSWER_FAR;
			} else {
				answer = ANSWER_REJECTED;
				if pact_or_alliance && let Some(j) = most_military_retractions_with(gs, other, pid)
				{
					name_third(j, ANSWER_PACTS, &mut answer);
					break 'decided;
				}
				if passage && let Some(j) = most_passage_violations_with(gs, other, pid) {
					name_third(j, ANSWER_PASSAGE, &mut answer);
					break 'decided;
				}
				if !peace
					&& got_lasting > 0
					&& wanted - given_lasting > 0
					&& let Some(j) = most_deals_broken_with(gs, other, pid)
				{
					name_third(j, ANSWER_TRADES, &mut answer);
					break 'decided;
				}
			}
		}
		*shortfall = got - wanted;
		*lasting_shortfall = got_lasting - given_lasting;
		answer
	}

	/// The AI's value of a deal: of peace with q, a mutual protection pact, a
	/// right of passage, an alliance or an embargo against e, communications
	/// with q, a strategic resource and a luxury, a city and a unit; the tech
	/// of q's that best makes up a difference of value; the third player whose
	/// regard for p in trades, pacts or passage a deal with other turns on; and
	/// its answer to a deal (slot 0x94).
	pub fn ai_peace_treaty_value(gs: &mut GameState, player: i32, q: i32) -> i32 {
		let p = player;
		let pid = gs.players[at(p)].id;
		let mut v = RANK_TOP - gs.players[at(p)].power_rank;
		if gs.players[at(p)].at_war[at(q)] == 0 {
			return v * VALUE_SCALE;
		}
		let theirs = gs.players[at(q)].city_count;
		let mine = gs.players[at(p)].city_count;
		v += checked_div(
			gs.players[at(p)].relations[at(q)][Leader::AGGRESSION as usize] * 8,
			mine + theirs,
			"peace_value",
		);
		let ratio = checked_div(theirs, mine.max(1), "peace_value");
		let share = ratio.min(4);
		v += Leader::num_civs_at_war_with(gs, p, false) + share;
		match scenario::government(gs, gs.players[at(p)].government).war_weariness {
			2 => v += 2,
			1 => v += 1,
			_ => {}
		}
		let mut exposed_near = false;
		let mut exposed_far = false;
		for lm in 0..landmass_count(gs) {
			let Some(city) = find_city(gs, target_on(gs, q, lm)) else {
				continue;
			};
			if i32::from(gs.cities[city].owner) != pid {
				continue;
			}
			let (cx_, cy) = (i32::from(gs.cities[city].x), i32::from(gs.cities[city].y));
			let mut near = false;
			let mut seen = false;
			for k in 1..PEACE_TILES {
				let (dx, dy) = neighbor_offset(k);
				let map = &gs.scenario.map;
				let x = wrap_coord(
					cx_ + dx,
					map.width,
					map.wrap_flags & Civ3World::WRAPS_X != 0,
				);
				let y = wrap_coord(
					cy + dy,
					map.height,
					map.wrap_flags & Civ3World::WRAPS_Y != 0,
				);
				if x < 0 || x >= map.width || y < 0 || y >= map.height {
					continue;
				}
				let tile = map.tile_at(gs, x, y);
				if i32::from(gs.tiles[tile].continent()) != lm {
					continue;
				}
				if combat_occupier_at(gs, x, y, pid, true) != q {
					continue;
				}
				if k < NEAR_TILES {
					near = true;
				}
				seen = true;
			}
			if seen {
				v += if near { 2 } else { 1 };
				if count_units_at(gs, cx_, cy, DEFENDERS, -1, 0, -1) == 0 {
					if near {
						exposed_near = true;
					} else {
						exposed_far = true;
					}
				}
			} else if cities_on(gs, q, lm) > 0 {
				v += 1;
			}
		}
		if exposed_near {
			v *= 2;
		} else if exposed_far {
			v = (v * 3) / 2;
		}
		if gs.players[at(p)].alliances[at(q)] != 0 {
			v /= 2;
		}
		if Leader::num_mutual_protection_pacts(gs, p) > 0 {
			v /= 2;
		}
		v * VALUE_SCALE
	}

	pub fn ai_mutual_protection_pact_value(gs: &mut GameState, player: i32, q: i32) -> i32 {
		let rank = gs.players[at(q)].power_rank;
		let mut v = players_in_game(gs) + rank - 0x1f;
		let pacts = Leader::num_mutual_protection_pacts(gs, player);
		v *= pacts * pacts + 1;
		let wars = Leader::num_civs_at_war_with(gs, player, false);
		v *= wars * wars + 1;
		if !player_is_human(gs, gs.players[at(player)].id) {
			return by_attitude(gs, player, q, v) * VALUE_SCALE;
		}
		let j = most_military_retractions_with(gs, player, q);
		by_third(gs, player, q, j, Leader::MILITARY_PACTS_BROKEN, v, 4) * VALUE_SCALE
	}

	pub fn ai_right_of_passage_value(gs: &mut GameState, player: i32, q: i32) -> i32 {
		let p = player;
		let human = |gs: &GameState| player_is_human(gs, gs.players[at(p)].id);
		let reason = pact(gs.players[at(p)].treaties[at(q)])
			|| (1..Leader::COUNT as i32).any(|j| {
				in_game(gs, j)
					&& gs.players[at(p)].at_war[at(j)] != 0
					&& gs.players[at(q)].at_war[at(j)] != 0
			});
		let mut v = 0;
		if !reason || (human(gs) && most_passage_violations_with(gs, p, q).is_some()) {
			v = (players_in_game(gs) + gs.players[at(q)].power_rank - RANK_TOP) / 4 + 1;
			let mine = find_city(gs, gs.players[at(p)].capital);
			let theirs = find_city(gs, gs.players[at(q)].capital);
			let distance = if let (Some(mine), Some(theirs)) = (mine, theirs) {
				let map = &gs.scenario.map;
				let (a, b) = (&gs.cities[mine], &gs.cities[theirs]);
				let across = map
					.distance_x(i32::from(a.x), i32::from(b.x))
					.wrapping_abs();
				let down = map
					.distance_y(i32::from(a.y), i32::from(b.y))
					.wrapping_abs();
				let most = across.max(down);
				let least = across.min(down);
				most - ((down + across) / 2 - least + 1) / 2
			} else {
				1
			};
			v += checked_div(gs.players[at(q)].city_count * 4, distance, "passage_value");
			if human(gs) {
				let j = most_passage_violations_with(gs, p, q);
				v = by_third(gs, p, q, j, Leader::PASSAGE_VIOLATIONS, v, 8);
			}
		}
		if !human(gs) {
			v = by_attitude(gs, p, q, v);
		}
		v * VALUE_SCALE
	}

	pub fn ai_military_alliance_against_value(
		gs: &mut GameState,
		player: i32,
		q: i32,
		e: i32,
	) -> i32 {
		let p = player;
		let pid = gs.players[at(p)].id;
		let rank = gs.players[at(q)].power_rank;
		let mut v = (players_in_game(gs) + rank) * 2 - 0x3f;
		if let Some(capital) = find_city(gs, gs.players[at(p)].capital) {
			let (x, y) = (gs.cities[capital].x, gs.cities[capital].y);
			let tile = map::tile_at(gs, i32::from(x), i32::from(y));
			let landmass = i32::from(gs.tiles[tile].continent());
			nearest_city(gs, i32::from(x), i32::from(y), e, landmass, -1, -1, None);
			v += checked_div(0x40, gs.nearest_city_distance, "alliance_value");
		}
		match Leader::ai_anger_at_level(gs, p, e, false) {
			1 => v += 1,
			2 => v += 2,
			3 => v += 4,
			4 => v += 8,
			_ => {}
		}
		let balance = |gs: &GameState| {
			gs.players[at(p)].relations[at(e)][Leader::AGGRESSION as usize]
				- relation(gs, e, pid, Leader::AGGRESSION)
		};
		let cities = |gs: &GameState| gs.players[at(p)].city_count.max(1);
		if gs.players[at(p)].at_war[at(e)] != 0 {
			let d = balance(gs);
			if d > 0 {
				v += checked_div(d, cities(gs), "alliance_value");
			}
		} else {
			let mut w = if Leader::trades_resource_with(gs, p, e) {
				v / 2 / 2
			} else {
				v / 2
			};
			for j in 1..Leader::COUNT as i32 {
				if !in_game(gs, j)
					|| gs.players[at(p)].at_war[at(j)] == 0
					|| gs.players[at(e)].at_war[at(j)] == 0
				{
					continue;
				}
				w /= 2;
			}
			v = if Leader::shares_landmass(gs, p, e) {
				w
			} else {
				w / 2
			};
			if Leader::num_mutual_protection_pacts(gs, e) > 0 {
				v /= 2;
			}
			if pact(gs.players[at(p)].treaties[at(e)]) {
				v /= 2;
			}
			v = checked_div(
				v,
				Leader::num_alliances_with(gs, p, e) + 1,
				"alliance_value",
			);
			let d = balance(gs);
			if d > 0 {
				let per_city = checked_div(d, cities(gs), "alliance_value");
				v = checked_div(v, per_city + 1, "alliance_value");
			}
		}
		if player_is_human(gs, pid) {
			let j = most_military_retractions_with(gs, p, q);
			v = by_third(gs, p, q, j, Leader::MILITARY_PACTS_BROKEN, v, 4);
		}
		v * VALUE_SCALE
	}

	pub fn ai_trade_embargo_against_value(gs: &mut GameState, player: i32, q: i32, e: i32) -> i32 {
		if gs.players[at(player)].at_war[at(e)] == 0 || gs.players[at(q)].at_war[at(e)] != 0 {
			return 0;
		}
		let enemy = e;
		let mut v = 0;
		for good in 0..gs.scenario.resource_count {
			if !scenario::resource(gs, good).is_tradable()
				|| !Leader::can_import_resource_from(gs, enemy, q, good, true, false, false)
				|| Leader::has_resource(gs, enemy, good)
			{
				continue;
			}
			v += if scenario::resource(gs, good).is_strategic() {
				Leader::ai_resource_value(gs, enemy, good, true, false)
			} else {
				Leader::ai_luxury_value(gs, enemy, good, true, false)
			};
		}
		v / 4
	}

	pub fn ai_communications_value(gs: &GameState, player: i32, q: i32) -> i32 {
		let p = &gs.players[at(player)];
		let cities = gs.players[at(q)].city_count;
		let more = gs.players[at(q)].tech_count - p.tech_count;
		let mut v = (cities + 2) * VALUE_SCALE + more.max(0) * VALUE_SCALE;
		let met = (1..Leader::COUNT as i32)
			.filter(|&j| {
				in_game(gs, j)
					&& p.contact[at(j)] & Leader::HAS_CONTACT != 0
					&& gs.players[at(j)].contact[at(q)] & Leader::HAS_CONTACT != 0
			})
			.count() as i32;
		if met > 1 {
			v = checked_div(v, met, "communications_value");
		}
		v
	}

	pub fn ai_resource_value(
		gs: &mut GameState,
		player: i32,
		good: i32,
		offered: bool,
		received: bool,
	) -> i32 {
		let p = player;
		if offered {
			if received {
				if gs.players[at(p)].has_local_resource(good) {
					return 0;
				}
			} else if Leader::has_resource(gs, p, good) {
				return 0;
			}
		}
		// The jobs of the first WORKER_JOBS TFRM records; one past an edited
		// scenario's records needs no resource.
		let jobs = gs.scenario.worker_jobs.as_deref().unwrap_or(&[]);
		let mut n = jobs
			.iter()
			.take(WORKER_JOBS as usize)
			.filter(|job| {
				Leader::has_tech(gs, p, job.required_tech) && job.required_resources.contains(&good)
			})
			.count() as i32;
		let own_era = gs.players[at(p)].era;
		let era_of = |gs: &GameState, t: i32| scenario::tech(gs, t).era;
		for b in 0..gs.scenario.building_count {
			if !Leader::can_build_improvement(gs, p, b, true) {
				continue;
			}
			let building = scenario::building(gs, b);
			if building.required_resources.contains(&good) {
				n += 1;
				let t = building.required_tech;
				if t != -1 && era_of(gs, t) == own_era {
					n += own_era;
				}
			}
		}
		for u in 0..gs.scenario.unit_type_count {
			if !Leader::can_build_unit(gs, p, u, false) {
				continue;
			}
			let r#type = scenario::unit_type(gs, u);
			if r#type.required_resources.contains(&good) {
				n += 1;
				let t = r#type.required_tech;
				if t != -1 && era_of(gs, t) == own_era {
					n += own_era;
					if r#type.unit_class == 0 {
						n += 1;
					}
				}
			}
		}
		let mut v = (gs.players[at(p)].city_count / 3 + 1) * n;
		if v > 0 {
			let bits = gs.game.active_players;
			let held = gs.scenario.map.resource_count(good);
			let lacking = bits.count_ones() as i32 - held - 1;
			if lacking > 0 {
				v += lacking * 2;
			}
		}
		v * VALUE_SCALE
	}

	pub fn ai_luxury_value(
		gs: &mut GameState,
		player: i32,
		good: i32,
		offered: bool,
		received: bool,
	) -> i32 {
		let p = player;
		if offered {
			if received {
				if gs.players[at(p)].has_local_resource(good) {
					return 0;
				}
			} else if Leader::has_resource(gs, p, good) {
				return 0;
			}
		}
		let mut luxuries = i32::from(offered && !received);
		for g in 0..gs.scenario.resource_count {
			if !Leader::has_resource(gs, p, g) {
				continue;
			}
			if scenario::resource(gs, g).is_luxury() && luxuries < LUXURY_MOST {
				luxuries += 1;
			}
		}
		let pid = gs.players[at(p)].id;
		let markets = (0..=gs.city_list.last)
			.filter_map(|id| find_city(gs, id))
			.filter(|&city| {
				i32::from(gs.cities[city].owner) == pid
					&& City::count_improvements_with_flag(gs, city, MARKETPLACE) > 0
			})
			.count() as i32;
		let v = if luxuries > 0 {
			let faces = |k: i32| MARKETPLACE_LUXURY_FACES[k as usize];
			let mut v = (faces(luxuries) - faces(luxuries - 1) - 1) * markets
				+ gs.players[at(p)].city_count;
			if v > 0 {
				let bits = gs.game.active_players;
				let held = gs.scenario.map.resource_count(good);
				let lacking = bits.count_ones() as i32 - held - 1;
				if lacking > 0 {
					v += lacking;
				}
			}
			v
		} else {
			0
		};
		((v + 1) / 2) * VALUE_SCALE
	}

	pub fn ai_city_value(gs: &mut GameState, player: i32, id: i32) -> i32 {
		let p = player;
		let Some(city) = find_city(gs, id) else {
			return 0;
		};
		let size = gs.cities[city].population.size;
		let race = gs.players[at(p)].race;
		let own = City::count_citizens_of_race(gs, city, race);
		let again = City::count_citizens_of_race(gs, city, race);
		let mut v = (own * again + size * size) * 10;
		let (cx_, cy) = (i32::from(gs.cities[city].x), i32::from(gs.cities[city].y));
		for k in 0..CITY_TILES {
			let (dx, dy) = neighbor_offset(k);
			let map = &gs.scenario.map;
			let x = map.wrap_x(cx_ + dx);
			let y = wrap_coord(
				cy + dy,
				map.height,
				map.wrap_flags & Civ3World::WRAPS_Y != 0,
			);
			if x < 0 || x >= map.width || y < 0 || y >= map.height {
				continue;
			}
			let resource = gs.tiles[map.tile_at(gs, x, y)].resource();
			if resource == -1 {
				continue;
			}
			// A resource of no GOOD record, which only an edited save or
			// scenario gives, is not tradable.
			let tradable = gs
				.scenario
				.resources
				.as_deref()
				.and_then(|records| records.get(resource as u32 as usize))
				.is_some_and(|record| record.is_tradable());
			if tradable {
				v += CITY_RESOURCE;
			}
		}
		let government = gs.players[at(p)].government;
		for b in 0..gs.scenario.building_count {
			if scenario::building(gs, b).characteristics & Building::WONDER != Building::WONDER {
				continue;
			}
			if !City::has_improvement(gs, city, b, false) {
				continue;
			}
			let building = scenario::building(gs, b);
			let g = building.required_government;
			if g != -1 && g != government {
				continue;
			}
			let t = building.obsolete_by;
			if t != -1 && Leader::has_tech(gs, p, t) {
				continue;
			}
			v += CITY_WONDER;
		}
		let cities = gs.players[at(p)].city_count;
		if cities < Leader::optimal_city_count(gs, p) * 2 {
			v *= 2;
		}
		v
	}

	pub fn ai_unit_value(gs: &mut GameState, player: i32, id: i32) -> i32 {
		let p = player;
		let Some(unit) = find_unit(gs, id) else {
			return 0;
		};
		let (r#type, race, owner) = {
			let u = &gs.units[unit];
			(u.r#type, u.race, u.owner)
		};
		let mut cost = Leader::unit_cost(gs, p, r#type, true);
		if race == gs.players[at(p)].race {
			if Leader::net_gold_per_turn(gs, p) < 0
				&& {
					let government = gs.players[at(p)].government;
					Leader::extra_free_units(gs, p, government) == 0
				}
				&& gs.players[at(p)].research != gs.scenario.tech_count
				&& gs.players[at(p)].tax_rate > gs.players[at(p)].science_rate
				&& {
					let research = gs.players[at(p)].research;
					Leader::tech_turns_left(gs, p, research, false)
						> gs.scenario.rules.min_research_turns
				} {
				cost = (cost * 2) / 3;
			}
		} else {
			cost = (cost * 3) / 2;
		}
		if player_is_human(gs, gs.players[at(owner)].id) {
			cost
		} else {
			cost * 4
		}
	}

	/// Pick a tradeable tech from q that best bridges *have toward *want,
	/// updating *tech and *have.
	pub fn ai_sweeten_deal_with_tech(
		gs: &mut GameState,
		player: i32,
		q: i32,
		tech: &mut i32,
		have: &mut i32,
		want: &mut i32,
		over: bool,
	) {
		let p = player;
		if *have >= *want {
			return;
		}
		let mut best = 0;
		let mut found = None;
		let other = q;
		for t in 0..gs.scenario.tech_count {
			if !Leader::has_tech(gs, other, t) || !Leader::tech_available(gs, p, t) {
				continue;
			}
			let v = Leader::ai_tech_value(gs, p, t, false, false);
			if !Leader::tech_permissible(gs, p, t, q) {
				continue;
			}
			if v > *want - *have {
				if !over || (v >= best && found.is_some()) {
					continue;
				}
			} else if v <= best {
				continue;
			}
			best = v;
			found = Some(t);
		}
		let Some(found) = found else {
			return;
		};
		*tech = found;
		*have += best;
	}

	/// Leader::getMostDealsBrokenWithKnownBy returns the known leader with
	/// the most deals broken by this player. The other party wins a tie.
	pub fn most_broken_deals_known_by(gs: &GameState, player: i32, other: i32) -> i32 {
		most_deals_broken_with(gs, player, other).unwrap_or(-1)
	}

	/// Leader::getMostMilitaryRetractWithKnownBy gives the other party's
	/// own broken military agreements four times the usual weight.
	pub fn most_military_retractions_known_by(gs: &GameState, player: i32, other: i32) -> i32 {
		most_military_retractions_with(gs, player, other).unwrap_or(-1)
	}

	/// Leader::getMostPassageViolationWithKnownBy uses the same weighting
	/// for wars declared with troops already in the victim's territory.
	pub fn most_passage_violations_known_by(gs: &GameState, player: i32, other: i32) -> i32 {
		most_passage_violations_with(gs, player, other).unwrap_or(-1)
	}
}
