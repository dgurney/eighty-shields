//! AI deal valuation: per-item values and trade acceptance evaluation.

use civ3_base::literals::source::marketplace_luxury_faces;
use civ3_base::x86::{bit, checked_div};

use crate::city::City;
use crate::diplomacy::attitude::by_affinity;
use crate::diplomacy::diplomacy::{cities_on, item_lasts};
use crate::map::map::neighbor_offset;
use crate::map::map_queries::nearest_city;
use crate::map::occupancy::{combat_occupier_at, count_units_at};
use crate::map::{Map, wrap_coord};
use crate::net::multiplayer::is_multiplayer;
use crate::player::{Player, TripleList};
use crate::state::game::{player_in_game, player_is_human};
use crate::state::{Cx, GameState, find_city, find_unit, map, scenario};

// The treaties' bits: a mutual protection pact, a right of passage, and the
// bit tested with the pact.
const treaty_pact: u32 = 1;
const treaty_passage: u32 = 2;
const treaty_4: u32 = 4;
// The relation field that the values of pacts and alliances read beside
// Player::Relation's named ones [what: not known].
const relation_pacts: u32 = 2;
// The power rank's top (unknown_24's), and the scale of every value.
const rank_top: i32 = 0x20;
const value_scale: i32 = 20;
// The items' kinds.
const item_treaty: i32 = 0;
const item_alliance: i32 = 1;
const item_embargo: i32 = 2;
const item_map: i32 = 3;
const item_communications: i32 = 4;
const item_strategic: i32 = 5;
const item_luxury: i32 = 6;
const item_gold: i32 = 7;
const item_tech: i32 = 8;
const item_city: i32 = 9;
const item_unit: i32 = 10;
// A treaty's sub-kinds, a map's and gold's.
const treaty_peace: i32 = 0;
const treaty_pact_item: i32 = 1;
const treaty_passage_item: i32 = 2;
const map_world: i32 = 0;
const map_territory: i32 = 1;
const gold_a_turn: i32 = 0;
const gold_lump: i32 = 1;
// consider_trade's answers.
const answer_accept: i32 = 0x24;
const answer_close: i32 = 0x25;
const answer_far: i32 = 0x26;
const answer_rejected: i32 = 0x27;
const answer_refused: i32 = 0x28;
const answer_trades: i32 = 0x2a;
const answer_passage: i32 = 0x2b;
const answer_pacts: i32 = 0x2c;
// The tiles around a city that the values look at: the 24 of the peace's
// (the 8 nearest first), the 21 of a city's.
const peace_tiles: i32 = 25;
const near_tiles: i32 = 9;
const city_tiles: i32 = 21;
// The units at a city that the peace counts (count_units_at's filter 6).
const defenders: u32 = 6;
// A city's value of its resources and improvements, and the BLDG flag of
// an improvement that counts.
const city_resource: i32 = 100;
const city_improvement: i32 = 200;
const building_flag_4: u32 = 4;
// A strategic resource's worker jobs (TFRM records the value looks at),
// and the luxuries the value counts at most.
const worker_jobs: i32 = 13;
const luxury_most: i32 = 11;
// The BLDG flag of an improvement that doubles a city's luxuries (a
// marketplace's).
const marketplace: u32 = 0x400;
// The value of gold: 18 a gold, as (gold * 180) / 10.
const gold_value: i32 = 180;
const gold_divisor: i32 = 10;

fn at(i: i32) -> usize {
	i as usize
}

fn relation(gs: &GameState, j: i32, who: i32, k: u32) -> i32 {
	gs.players[at(j)].relations[at(who)][k as usize]
}

fn pact(treaty: u32) -> bool {
	treaty & treaty_4 != 0 || treaty & treaty_pact != 0
}

fn players_in_game(gs: &GameState) -> i32 {
	gs.game.player_bits.count_ones() as i32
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
	let r = Player::compare_races(gs, p, q);
	by_affinity(gs, 100 - r, v, true)
}

/// The value multiplied by the regard of the third player j that a person's
/// deal names (relation k toward the AI), and by `strong` more where j is q.
fn by_third(gs: &GameState, p: i32, q: i32, j: i32, k: u32, v: i32, strong: u32) -> i32 {
	if j == -1 {
		return v;
	}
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
fn third_of(gs: &GameState, p: i32, other: i32, k: u32, own: i32, ties: bool) -> i32 {
	let pid = gs.players[at(p)].id;
	let mut best = 0;
	let mut found = -1;
	for j in 1..Player::count as i32 {
		if j == pid || j > gs.game.last_player {
			continue;
		}
		if gs.players[at(other)].at_war[at(j)] != 0 && in_game(gs, j) {
			continue;
		}
		if other != j && gs.players[at(other)].contact[at(j)] & Player::has_contact == 0 {
			continue;
		}
		let mut v = relation(gs, j, pid, k);
		if other == j {
			v *= own;
		}
		if v > best || (ties && v > 0 && v == best && other == j) {
			best = v;
			found = j;
		}
	}
	found
}

/// The gold a turn that p can pay: a person's income, an AI's above a gold
/// a city (computed again where there is any).
fn spare_income(gs: &mut GameState, p: i32) -> i32 {
	if player_is_human(gs, gs.players[at(p)].id) {
		return Player::compute_income(gs, p);
	}
	if Player::compute_income(gs, p) - gs.players[at(p)].city_count - 1 < 0 {
		return 0;
	}
	let cities = gs.players[at(p)].city_count;
	Player::compute_income(gs, p) - cities - 1
}

fn gold(amount: i32) -> i32 {
	(amount * gold_value) / gold_divisor
}

/// The landmass's targeted city of a player's (unknown_1608), none where
/// its array does not reach the landmass.
fn target_on(gs: &GameState, q: i32, landmass: i32) -> i32 {
	gs.players[at(q)]
		.unknown_1608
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

impl Player {
	/// Slot 0x94: evaluate a trade between `theirs` and `ours`, returning an
	/// answer code and its shortfalls and third party.
	pub fn consider_trade(
		cx: &mut Cx<'_>,
		player: i32,
		theirs: &mut TripleList,
		ours: &mut TripleList,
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
		let mut node = theirs.head;
		while let Some(n) = node {
			let [kind, sub, amount] = theirs.nodes[n].item;
			let mut v = 0;
			match kind {
				item_treaty => {
					if sub == treaty_peace {
						peace = true;
						v = Player::peace_value(gs, player, q);
					} else if sub == treaty_pact_item {
						pact_or_alliance = true;
						if !Player::can_sign_pact(gs, player, q, false)
							&& !pact(gs.players[at(player)].treaties[at(q)])
						{
							refuse = true;
						}
						v = Player::pact_value(gs, player, q);
					} else if sub == treaty_passage_item {
						passage = true;
						if !Player::can_sign_passage(gs, player, q, 0)
							&& gs.players[at(player)].treaties[at(q)] & treaty_passage == 0
						{
							refuse = true;
						}
						v = Player::passage_value(gs, player, q);
					}
				}
				item_alliance => {
					pact_or_alliance = true;
					if !Player::can_sign_alliance(gs, player, q, sub, false)
						&& gs.players[at(player)].alliances[at(sub)] & bit(q) == 0
					{
						refuse = true;
					}
					v = Player::alliance_value(gs, player, q, sub);
				}
				item_embargo => {
					if !Player::can_sign_embargo(gs, player, q, sub, false)
						&& gs.players[at(player)].embargoes[at(sub)] & bit(q) == 0
					{
						refuse = true;
					}
					v = Player::embargo_value(gs, player, q, sub);
				}
				item_map => {
					if sub == map_world {
						world_map = true;
						let without = if territory_map {
							Player::map_value(gs, player, q, true)
						} else {
							0
						};
						v = Player::map_value(gs, player, q, false) - without;
					} else if sub == map_territory {
						territory_map = true;
						if !world_map {
							v = Player::map_value(gs, player, q, true);
						}
					}
				}
				item_communications => v = Player::communications_value(gs, player, sub),
				item_strategic => v = Player::strategic_value(gs, player, sub, true, unchecked),
				item_luxury => v = Player::luxury_value(gs, player, sub, true, unchecked),
				item_gold => {
					if sub == gold_a_turn {
						gold_turn = true;
						if !unchecked && amount > spare_income(gs, other) {
							v = gold(spare_income(gs, other));
						} else {
							v = gold(amount);
						}
					} else if sub == gold_lump {
						gold_once = true;
						v = amount;
					}
				}
				item_tech => {
					if Player::would_trade_tech(gs, player, sub, q) != 0 {
						v = Player::tech_value(gs, player, sub, false, false);
					}
				}
				item_city => {
					city = true;
					v = Player::city_value(gs, player, sub);
					v += Player::city_value(gs, other, sub);
				}
				item_unit => {
					v = Player::unit_value(gs, player, sub);
					v += Player::unit_value(gs, other, sub);
				}
				_ => {}
			}
			if item_lasts(kind, sub, amount) {
				got_lasting += v;
			}
			got += v;
			node = theirs.nodes[n].next;
		}
		let mut given = 0;
		let mut given_lasting = 0;
		let mut node = ours.head;
		while let Some(n) = node {
			let [kind, sub, amount] = ours.nodes[n].item;
			let mut v = 0;
			match kind {
				item_treaty => {
					if sub == treaty_peace {
						peace = true;
						v = Player::peace_value(gs, other, pid);
					} else if sub == treaty_pact_item {
						pact_or_alliance = true;
						if !Player::can_sign_pact(gs, other, pid, false)
							&& !pact(gs.players[at(other)].treaties[at(pid)])
						{
							refuse = true;
						}
						v = Player::pact_value(gs, other, pid);
					} else if sub == treaty_passage_item {
						passage = true;
						if !Player::can_sign_passage(gs, other, pid, 0)
							&& gs.players[at(other)].treaties[at(pid)] & treaty_passage == 0
						{
							refuse = true;
						}
						v = Player::passage_value(gs, other, pid);
					}
				}
				item_alliance => {
					pact_or_alliance = true;
					if !Player::can_sign_alliance(gs, other, pid, sub, false)
						&& gs.players[at(q)].alliances[at(sub)] & bit(pid) == 0
					{
						refuse = true;
					}
					v = Player::alliance_value(gs, other, pid, sub);
				}
				item_embargo => {
					if !Player::can_sign_embargo(gs, other, pid, sub, false)
						&& gs.players[at(q)].embargoes[at(sub)] & bit(pid) == 0
					{
						refuse = true;
					}
					v = Player::embargo_value(gs, other, pid, sub);
				}
				item_map => {
					if sub == map_world {
						their_world_map = true;
						let without = if their_territory_map {
							Player::map_value(gs, other, pid, true)
						} else {
							0
						};
						v = Player::map_value(gs, other, pid, false) - without;
					} else if sub == map_territory {
						their_territory_map = true;
						if !their_world_map {
							v = Player::map_value(gs, other, pid, true);
						}
					}
				}
				item_communications => v = Player::communications_value(gs, other, sub),
				item_strategic => {
					v = Player::strategic_value(gs, other, sub, true, unchecked);
					if !unchecked && !spare(gs, player, sub) {
						refuse = true;
					}
				}
				item_luxury => {
					v = Player::luxury_value(gs, other, sub, true, unchecked);
					if !unchecked && !spare(gs, player, sub) {
						refuse = true;
					}
				}
				item_gold => {
					if sub == gold_a_turn {
						their_gold_turn = true;
						if !unchecked && amount > spare_income(gs, player) {
							refuse = true;
						}
						v = gold(amount);
					} else if sub == gold_lump {
						their_gold_once = true;
						v = amount;
					}
				}
				item_tech => v = Player::tech_value(gs, other, sub, false, false),
				item_city => {
					city = true;
					v = Player::city_value(gs, other, sub);
					v += Player::city_value(gs, player, sub);
				}
				item_unit => {
					v = Player::unit_value(gs, other, sub);
					v += Player::unit_value(gs, player, sub);
				}
				_ => {}
			}
			if item_lasts(kind, sub, amount) {
				given_lasting += v;
			}
			given += v;
			node = ours.nodes[n].next;
		}
		if !peace {
			let haggle = random_adjust & 0xFF != 0;
			let by_attitude = by_attitude_flag & 0xFF != 0;
			given = Player::ai_adjust_value(gs, player, q, given, haggle, by_attitude);
			given_lasting =
				Player::ai_adjust_value(gs, player, q, given_lasting, haggle, by_attitude);
		}
		let mut answer = answer_refused;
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
			if !peace && got_lasting > 0 && given - given_lasting > 0 {
				let j = Player::third_of_relation_1(gs, other, pid);
				if j != -1 {
					wanted *= relation(gs, j, q, Player::deals_broken) * 4 + 1;
					if j == pid {
						name_third(j, answer_trades, &mut answer);
						break 'decided;
					}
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
				answer = answer_accept;
			} else if got > (wanted * 7) / 8 {
				answer = answer_close;
			} else if got > wanted / 2 {
				answer = answer_far;
			} else {
				answer = answer_rejected;
				if pact_or_alliance {
					let j = Player::third_of_relation_2(gs, other, pid);
					if j != -1 {
						name_third(j, answer_pacts, &mut answer);
						break 'decided;
					}
				}
				if passage {
					let j = Player::third_of_relation_3(gs, other, pid);
					if j != -1 {
						name_third(j, answer_passage, &mut answer);
						break 'decided;
					}
				}
				if !peace && got_lasting > 0 && wanted - given_lasting > 0 {
					let j = Player::third_of_relation_1(gs, other, pid);
					if j != -1 {
						name_third(j, answer_trades, &mut answer);
						break 'decided;
					}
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
	pub fn peace_value(gs: &mut GameState, player: i32, q: i32) -> i32 {
		let mut dx = 0;
		let mut dy = 0;
		let p = player;
		let pid = gs.players[at(p)].id;
		let mut v = rank_top - gs.players[at(p)].unknown_24;
		if gs.players[at(p)].at_war[at(q)] == 0 {
			return v * value_scale;
		}
		let theirs = gs.players[at(q)].city_count;
		let mine = gs.players[at(p)].city_count;
		v += checked_div(
			gs.players[at(p)].relations[at(q)][Player::aggression as usize] * 8,
			mine + theirs,
			"peace_value",
		);
		let ratio = checked_div(theirs, mine.max(1), "peace_value");
		let share = ratio.min(4);
		v = v + Player::war_count(gs, p, false) + share;
		let weariness = scenario::government(gs, gs.players[at(p)].government).war_weariness;
		if weariness == 2 {
			v += 2;
		} else if weariness == 1 {
			v += 1;
		}
		let mut exposed_near = false;
		let mut exposed_far = false;
		let mut landmass = 0;
		while landmass < landmass_count(gs) {
			let lm = landmass;
			landmass += 1;
			let Some(city) = find_city(gs, target_on(gs, q, lm)) else {
				continue;
			};
			if i32::from(gs.cities[city].owner) != pid {
				continue;
			}
			let (cx_, cy) = (i32::from(gs.cities[city].x), i32::from(gs.cities[city].y));
			let mut near = false;
			let mut seen = false;
			for k in 1..peace_tiles {
				neighbor_offset(k, &mut dx, &mut dy);
				let map = &gs.scenario.map;
				let x = wrap_coord(cx_ + dx, map.width, map.wrap_flags & Map::wraps_x != 0);
				let y = wrap_coord(cy + dy, map.height, map.wrap_flags & Map::wraps_y != 0);
				if x < 0 || x >= map.width || y < 0 || y >= map.height {
					continue;
				}
				let tile = map.tile_at(gs, x, y);
				if i32::from(gs.tiles[tile].get_landmass()) != lm {
					continue;
				}
				if combat_occupier_at(gs, x, y, pid, true) != q {
					continue;
				}
				if k < near_tiles {
					near = true;
				}
				seen = true;
			}
			if seen {
				v += if near { 2 } else { 1 };
				if count_units_at(gs, cx_, cy, defenders, -1, 0, -1) == 0 {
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
		if Player::pact_count(gs, p) > 0 {
			v /= 2;
		}
		v * value_scale
	}

	pub fn pact_value(gs: &mut GameState, player: i32, q: i32) -> i32 {
		let rank = gs.players[at(q)].unknown_24;
		let mut v = players_in_game(gs) + rank - 0x1f;
		let pacts = Player::pact_count(gs, player);
		v *= pacts * pacts + 1;
		let wars = Player::war_count(gs, player, false);
		v *= wars * wars + 1;
		if !player_is_human(gs, gs.players[at(player)].id) {
			return by_attitude(gs, player, q, v) * value_scale;
		}
		let j = Player::third_of_relation_2(gs, player, q);
		v = by_third(gs, player, q, j, relation_pacts, v, 4);
		v * value_scale
	}

	pub fn passage_value(gs: &mut GameState, player: i32, q: i32) -> i32 {
		let p = player;
		let human = |gs: &GameState| player_is_human(gs, gs.players[at(p)].id);
		let mut reason = pact(gs.players[at(p)].treaties[at(q)]);
		let mut j = 1;
		while !reason && j < Player::count as i32 {
			if in_game(gs, j)
				&& gs.players[at(p)].at_war[at(j)] != 0
				&& gs.players[at(q)].at_war[at(j)] != 0
			{
				reason = true;
			}
			j += 1;
		}
		let mut v = 0;
		if !reason || (human(gs) && Player::third_of_relation_3(gs, p, q) != -1) {
			v = (players_in_game(gs) + gs.players[at(q)].unknown_24 - rank_top) / 4 + 1;
			let mine = find_city(gs, gs.players[at(p)].capital);
			let theirs = find_city(gs, gs.players[at(q)].capital);
			let mut distance = 1;
			if let (Some(mine), Some(theirs)) = (mine, theirs) {
				let map = &gs.scenario.map;
				let (a, b) = (&gs.cities[mine], &gs.cities[theirs]);
				let mut across = map.distance_x(i32::from(a.x), i32::from(b.x));
				across = if across < 0 { 0 - across } else { across };
				let mut down = map.distance_y(i32::from(a.y), i32::from(b.y));
				down = if down < 0 { 0 - down } else { down };
				let most = across.max(down);
				let least = across.min(down);
				distance = most - ((down + across) / 2 - least + 1) / 2;
			}
			v += checked_div(gs.players[at(q)].city_count * 4, distance, "passage_value");
			if human(gs) {
				let j = Player::third_of_relation_3(gs, p, q);
				v = by_third(gs, p, q, j, Player::sneak_attacks, v, 8);
			}
		}
		if !human(gs) {
			v = by_attitude(gs, p, q, v);
		}
		v * value_scale
	}

	pub fn alliance_value(gs: &mut GameState, player: i32, q: i32, e: i32) -> i32 {
		let p = player;
		let pid = gs.players[at(p)].id;
		let rank = gs.players[at(q)].unknown_24;
		let mut v = (players_in_game(gs) + rank) * 2 - 0x3f;
		if let Some(capital) = find_city(gs, gs.players[at(p)].capital) {
			let (x, y) = (gs.cities[capital].x, gs.cities[capital].y);
			let tile = map::tile_at(gs, i32::from(x), i32::from(y));
			let landmass = i32::from(gs.tiles[tile].get_landmass());
			nearest_city(gs, i32::from(x), i32::from(y), e, landmass, -1, -1, None);
			v += checked_div(0x40, gs.nearest_city_distance, "alliance_value");
		}
		match Player::mood_toward(gs, p, e, 0) {
			1 => v += 1,
			2 => v += 2,
			3 => v += 4,
			4 => v += 8,
			_ => {}
		}
		let balance = |gs: &GameState| {
			gs.players[at(p)].relations[at(e)][Player::aggression as usize]
				- relation(gs, e, pid, Player::aggression)
		};
		let cities = |gs: &GameState| gs.players[at(p)].city_count.max(1);
		if gs.players[at(p)].at_war[at(e)] != 0 {
			let d = balance(gs);
			if d > 0 {
				v += checked_div(d, cities(gs), "alliance_value");
			}
		} else {
			let mut w = v / 2;
			if Player::trades_resource_with(gs, p, e) {
				w = v / 2 / 2;
			}
			for j in 1..Player::count as i32 {
				if !in_game(gs, j)
					|| gs.players[at(p)].at_war[at(j)] == 0
					|| gs.players[at(e)].at_war[at(j)] == 0
				{
					continue;
				}
				w /= 2;
			}
			v = if Player::shares_landmass(gs, p, e) {
				w
			} else {
				w / 2
			};
			if Player::pact_count(gs, e) > 0 {
				v /= 2;
			}
			if pact(gs.players[at(p)].treaties[at(e)]) {
				v /= 2;
			}
			v = checked_div(
				v,
				Player::alliances_with_count(gs, p, e) + 1,
				"alliance_value",
			);
			let d = balance(gs);
			if d > 0 {
				let per_city = checked_div(d, cities(gs), "alliance_value");
				v = checked_div(v, per_city + 1, "alliance_value");
			}
		}
		if player_is_human(gs, pid) {
			let j = Player::third_of_relation_2(gs, p, q);
			v = by_third(gs, p, q, j, relation_pacts, v, 4);
		}
		v * value_scale
	}

	pub fn embargo_value(gs: &mut GameState, player: i32, q: i32, e: i32) -> i32 {
		let mut v = 0;
		if gs.players[at(player)].at_war[at(e)] == 0 || gs.players[at(q)].at_war[at(e)] != 0 {
			return v;
		}
		let enemy = e;
		let mut g = 0;
		while g < gs.scenario.resource_count {
			let good = g;
			g += 1;
			if !scenario::resource(gs, good).is_tradable() {
				continue;
			}
			if !Player::can_import_from(gs, enemy, q, good, true, 0, false) {
				continue;
			}
			if Player::imports_resource(gs, enemy, good) {
				continue;
			}
			if scenario::resource(gs, good).is_strategic() {
				v += Player::strategic_value(gs, enemy, good, true, false);
			} else {
				v += Player::luxury_value(gs, enemy, good, true, false);
			}
		}
		v / 4
	}

	pub fn communications_value(gs: &mut GameState, player: i32, q: i32) -> i32 {
		let p = &gs.players[at(player)];
		let cities = gs.players[at(q)].city_count;
		let more = gs.players[at(q)].tech_count - p.tech_count;
		let mut v = (cities + 2) * value_scale + more.max(0) * value_scale;
		let mut met = 0;
		for j in 1..Player::count as i32 {
			if in_game(gs, j)
				&& p.contact[at(j)] & Player::has_contact != 0
				&& gs.players[at(j)].contact[at(q)] & Player::has_contact != 0
			{
				met += 1;
			}
		}
		if met > 1 {
			v = checked_div(v, met, "communications_value");
		}
		v
	}

	pub fn strategic_value(
		gs: &mut GameState,
		player: i32,
		good: i32,
		offered: bool,
		received: bool,
	) -> i32 {
		let p = player;
		if offered {
			if received {
				if gs.players[at(p)].uses_received_resource(good) {
					return 0;
				}
			} else if Player::imports_resource(gs, p, good) {
				return 0;
			}
		}
		let mut n = 0;
		for i in 0..worker_jobs {
			// A job past an edited scenario's TFRM records needs no
			// resource.
			let Some(job) = gs
				.scenario
				.worker_jobs
				.as_deref()
				.and_then(|jobs| jobs.get(i as usize))
			else {
				continue;
			};
			if !Player::has_tech(gs, p, job.required_tech) {
				continue;
			}
			if job.required_resources.contains(&good) {
				n += 1;
			}
		}
		let own_era = gs.players[at(p)].era;
		let era_of = |gs: &GameState, t: i32| scenario::tech(gs, t).era;
		for b in 0..gs.scenario.building_count {
			if !Player::can_build_improvement(gs, p, b, true) {
				continue;
			}
			let building = scenario::building(gs, b);
			for k in 0..2 {
				if building.required_resources[k] != good {
					continue;
				}
				n += 1;
				let t = building.required_tech;
				if t != -1 {
					let era = era_of(gs, t);
					if era == own_era {
						n += era;
					}
				}
				break;
			}
		}
		for u in 0..gs.scenario.unit_type_count {
			if !Player::can_build_unit(gs, p, u, 0, false) {
				continue;
			}
			let r#type = scenario::unit_type(gs, u);
			for k in 0..3 {
				if r#type.required_resources[k] != good {
					continue;
				}
				n += 1;
				let t = r#type.required_tech;
				if t != -1 {
					let era = era_of(gs, t);
					if era == own_era {
						n += era;
						if r#type.unit_class == 0 {
							n += 1;
						}
					}
				}
				break;
			}
		}
		let mut v = (gs.players[at(p)].city_count / 3 + 1) * n;
		if v > 0 {
			let bits = gs.game.player_bits;
			let held = gs.scenario.map.resource_count(good);
			let lacking = bits.count_ones() as i32 - held - 1;
			if lacking > 0 {
				v += lacking * 2;
			}
		}
		v * value_scale
	}

	pub fn luxury_value(
		gs: &mut GameState,
		player: i32,
		good: i32,
		offered: bool,
		received: bool,
	) -> i32 {
		let p = player;
		if offered {
			if received {
				if gs.players[at(p)].uses_received_resource(good) {
					return 0;
				}
			} else if Player::imports_resource(gs, p, good) {
				return 0;
			}
		}
		let mut luxuries = i32::from(offered && !received);
		for g in 0..gs.scenario.resource_count {
			if !Player::imports_resource(gs, p, g) {
				continue;
			}
			if scenario::resource(gs, g).is_luxury() && luxuries < luxury_most {
				luxuries += 1;
			}
		}
		let pid = gs.players[at(p)].id;
		let mut markets = 0;
		let mut i = 0;
		while i <= gs.city_list.last {
			let id = i;
			i += 1;
			let Some(city) = find_city(gs, id) else {
				continue;
			};
			if i32::from(gs.cities[city].owner) != pid {
				continue;
			}
			if City::count_improvements_with_flag(gs, city, marketplace) > 0 {
				markets += 1;
			}
		}
		let mut v = 0;
		if luxuries > 0 {
			let faces = |k: i32| marketplace_luxury_faces.get()[k as usize];
			v = (faces(luxuries) - faces(luxuries - 1) - 1) * markets
				+ gs.players[at(p)].city_count;
			if v > 0 {
				let bits = gs.game.player_bits;
				let held = gs.scenario.map.resource_count(good);
				let lacking = bits.count_ones() as i32 - held - 1;
				if lacking > 0 {
					v += lacking;
				}
			}
		}
		((v + 1) / 2) * value_scale
	}

	pub fn city_value(gs: &mut GameState, player: i32, id: i32) -> i32 {
		let mut dx = 0;
		let mut dy = 0;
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
		for k in 0..city_tiles {
			neighbor_offset(k, &mut dx, &mut dy);
			let map = &gs.scenario.map;
			let x = map.wrap_x(cx_ + dx);
			let y = wrap_coord(cy + dy, map.height, map.wrap_flags & Map::wraps_y != 0);
			if x < 0 || x >= map.width || y < 0 || y >= map.height {
				continue;
			}
			let resource = gs.tiles[map.tile_at(gs, x, y)].get_resource();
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
				v += city_resource;
			}
		}
		let government = gs.players[at(p)].government;
		for b in 0..gs.scenario.building_count {
			if scenario::building(gs, b).characteristics & building_flag_4 != building_flag_4 {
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
			if t != -1 && Player::has_tech(gs, p, t) {
				continue;
			}
			v += city_improvement;
		}
		let cities = gs.players[at(p)].city_count;
		if cities < Player::optimal_city_count(gs, p) * 2 {
			v *= 2;
		}
		v
	}

	pub fn unit_value(gs: &mut GameState, player: i32, id: i32) -> i32 {
		let p = player;
		let Some(unit) = find_unit(gs, id) else {
			return 0;
		};
		let (r#type, race, owner) = {
			let u = &gs.units[unit];
			(u.r#type, u.race, u.owner)
		};
		let mut cost = Player::unit_cost(gs, p, r#type, true);
		if race == gs.players[at(p)].race {
			if Player::compute_income(gs, p) < 0
				&& {
					let government = gs.players[at(p)].government;
					Player::spare_unit_support(gs, p, government) == 0
				}
				&& gs.players[at(p)].research != gs.scenario.tech_count
				&& gs.players[at(p)].tax_rate > gs.players[at(p)].science_rate
				&& {
					let research = gs.players[at(p)].research;
					Player::turns_to_research(gs, p, research, false)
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
	pub fn tech_to_make_up(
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
		let mut found = -1;
		let other = q;
		for t in 0..gs.scenario.tech_count {
			if !Player::has_tech(gs, other, t) || !Player::can_research(gs, p, t) {
				continue;
			}
			let v = Player::tech_value(gs, p, t, false, false);
			if Player::would_trade_tech(gs, p, t, q) == 0 {
				continue;
			}
			if v > *want - *have {
				if !over || (v >= best && found != -1) {
					continue;
				}
			} else if v <= best {
				continue;
			}
			best = v;
			found = t;
		}
		if found == -1 {
			return;
		}
		*tech = found;
		*have += best;
	}

	/// Third player whose reputation record (trades, pacts, or passage)
	/// blocks deals with `other`, or -1.
	pub fn third_of_relation_1(gs: &mut GameState, player: i32, other: i32) -> i32 {
		third_of(gs, player, other, Player::deals_broken, 1, true)
	}

	pub fn third_of_relation_2(gs: &mut GameState, player: i32, other: i32) -> i32 {
		third_of(gs, player, other, relation_pacts, 4, false)
	}

	pub fn third_of_relation_3(gs: &mut GameState, player: i32, other: i32) -> i32 {
		third_of(gs, player, other, Player::sneak_attacks, 4, false)
	}
}
