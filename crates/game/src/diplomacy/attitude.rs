//! AI attitude, mood, race affinity, demand responses, and war-target
//! selection.

use civ3_base::literals::source::{FLOAT_1, FLOAT_HALF};
use civ3_base::x86::{divide_error, ftol};

use crate::biq::flavor::Flavors;
use crate::map::map_queries::nearest_city;
use crate::net::multiplayer::is_multiplayer;
use crate::player::Player;
use crate::state::game::{player_in_game, player_is_human};
use crate::state::{GameState, find_unit, scenario};

const FLAVOR_CUBIC: f32 = f32::from_bits(0x3706_37bd);
const FLAVOR_LINEAR: f32 = f32::from_bits(0x3ca3_d70a);
const FLAVOR_SQUARE: f32 = f32::from_bits(0x39d1_b717);

// The relations' fields (Player::Relation) that these read by name.
const R_DEALS_BROKEN: u32 = Player::DEALS_BROKEN;
const R_SNEAK_ATTACKS: u32 = Player::SNEAK_ATTACKS;
const R_AGGRESSION: u32 = Player::AGGRESSION;
const R_AGGRESSION_NOW: u32 = Player::AGGRESSION_NOW;
const R_UNITS_LOST: u32 = Player::UNITS_LOST;
const R_THREATS: u32 = Player::THREATS;
// Intruder contact bits: present and threat.
const CONTACT_PRESENT: u32 = 8;
const CONTACT_THREAT: u32 = 0x10;
// The contact's bit of a war plotted, which the war's choice sets.
const CONTACT_WAR_PLOTTED: u32 = 0x20;
// The treaties' bits: a mutual protection pact, a right of passage, and the
// bit tested with the pact that no code sets.
const TREATY_PACT: u32 = 1;
const TREATY_PASSAGE: u32 = 2;
const TREATY_4: u32 = 4;
// The power rank of the strongest player, and the ranks' top.
const RANK_STRONGEST: i32 = 0x1f;
const RANK_TOP: i32 = 0x20;
// The waits (unknown_bb0) from which the AI would not meet at war.
const NO_MEETING_WAIT: i32 = 5;
// The mood of the most hostile.
const MOOD_HOSTILE: i32 = 4;
// The factors of the affinity, its square and its cube that make 50, 2500
// and 125000 one (the floats' constants), and the steps of the fourth way.
const AFFINITY_WHOLE: i32 = 100;
const AFFINITY_HIGH: i32 = 60;
const AFFINITY_LOW: i32 = 30;
const LINEAR: i32 = 0;
const SQUARE: i32 = 1;
const CUBIC: i32 = 2;
const STEPS: i32 = 3;

fn at(i: i32) -> usize {
	i as usize
}

/// Another player's relation of index k toward `toward`.
fn their_relation(gs: &GameState, q: i32, toward: i32, k: u32) -> i32 {
	gs.players[at(q)].relations[at(toward)][k as usize]
}

fn aggression(gs: &GameState, race: i32) -> i32 {
	scenario::civilization(gs, race).effective_aggression(gs)
}

fn draw(gs: &mut GameState, limit: i32) -> i32 {
	gs.game.random.draw(limit as u32) & 0xFFFF
}

/// Its lead in aggression suffered from other over the other's from it.
fn aggression_lead(gs: &GameState, p: i32, other: i32) -> i32 {
	let id = gs.players[at(p)].id;
	gs.players[at(p)].relations[at(other)][R_AGGRESSION as usize]
		- their_relation(gs, other, id, R_AGGRESSION)
}

/// Half of the map's height and width together, truncated.
fn half_map(gs: &GameState) -> i32 {
	let map = &gs.scenario.map;
	(map.height + map.width) / 2
}

/// A slot of the player's that answers a value of two arguments.
fn mood(gs: &mut GameState, p: i32, other: i32) -> i32 {
	Player::mood_toward(gs, p, other, 0)
}

/// The scenario's flavours, which its load always makes.
pub(crate) fn flavors(gs: &GameState) -> &Flavors {
	gs.scenario
		.flavors
		.as_deref()
		.expect("the scenario's flavours, made by its load")
}

impl Player {
	/// Weighted attitude toward `other` (higher is more hostile; `alone` skips halving against stronger players).
	pub fn attitude_toward(gs: &mut GameState, player: i32, other: i32, alone_flag: i32) -> i32 {
		let p = player;
		// The flag's low byte, as the slot's caller passes it.
		let alone = alone_flag as u8 != 0;
		let r = |gs: &GameState, k: u32| gs.players[at(p)].relations[at(other)][k as usize];
		let pid = gs.players[at(p)].id;
		let mut s = aggression(gs, gs.players[at(p)].race);
		s += r(gs, 0) * 4;
		s += (r(gs, R_DEALS_BROKEN) * 4).min(8);
		s += (r(gs, 2) * 8).min(16);
		s += (r(gs, R_SNEAK_ATTACKS) * 2).min(4) + r(gs, 4) * 4;
		let f5 = r(gs, 5).min(10);
		s += (r(gs, 6) * 2 - r(gs, 7) + r(gs, 8)) + f5;
		s -= (r(gs, 9) / 10).min(10);
		let f10 = r(gs, 10).min(1);
		s += (r(gs, 12) + r(gs, 11) * 2) * 16 - f10;
		s += r(gs, R_AGGRESSION).min(10);
		s += r(gs, R_AGGRESSION_NOW).min(10);
		let f15 = r(gs, 15).min(10);
		s += r(gs, 16) * 16 + r(gs, R_THREATS) + r(gs, R_UNITS_LOST) - f15;
		// Its units of the other's race.
		let their_race = gs.players[at(other)].race;
		for i in 0..=gs.unit_list.last {
			if let Some(u) = find_unit(gs, i) {
				let unit = &gs.units[u];
				if unit.owner == pid && unit.race == their_race {
					s += 1;
				}
			}
		}
		// The other's alliances and embargoes against it.
		if gs.players[at(other)].alliances[at(pid)] != 0 {
			s += 10;
		}
		if gs.players[at(other)].embargoes[at(pid)] != 0 {
			s += if gs.players[at(p)].at_war[at(other)] != 0 {
				2
			} else {
				10
			};
		}
		let war = gs.players[at(p)].at_war[at(other)] != 0;
		let contact = gs.players[at(p)].contact[at(other)];
		if war || contact & CONTACT_THREAT != 0 {
			s += 5;
		} else if contact & CONTACT_PRESENT != 0 {
			s += 1;
		}
		// Their governments, against its own and its race's favourite and
		// shunned.
		let government = gs.players[at(other)].government;
		let civ = scenario::civilization(gs, gs.players[at(p)].race);
		let (shunned, favourite, group) = (
			civ.shunned_government,
			civ.favourite_government,
			civ.culture_group,
		);
		if government != gs.players[at(p)].government {
			s += if government == shunned { 5 } else { 1 };
		} else if government == favourite {
			s -= 5;
		}
		// Their culture: far below its own half, or above twice its own.
		let theirs = gs.players[at(other)].culture.total;
		let own = gs.players[at(p)].culture.total;
		if theirs < own / 2 {
			s += 1;
		} else if theirs > own * 2 {
			s -= 1;
		}
		if gs.players[at(p)].embassy[at(other)] != 0 {
			s += if war { 1 } else { -2 };
		}
		if scenario::civilization(gs, gs.players[at(other)].race).culture_group == group {
			s -= 1;
		}
		if Player::trades_resource_with(gs, p, other) {
			s -= 5;
		}
		let treaty = gs.players[at(p)].treaties[at(other)];
		if treaty & TREATY_4 != 0 || treaty & TREATY_PACT != 0 {
			s -= 10;
		}
		if treaty & TREATY_PASSAGE != 0 {
			s -= 5;
		}
		s -= Player::alliances_with_count(gs, p, other) * 2;
		// The wars it shares with the other, by the other's aggression suffered
		// from those it fights, and the embargoes of the other's against them.
		for q in 1..Player::COUNT as i32 {
			if !player_in_game(gs, gs.players[at(q)].id) || gs.players[at(p)].at_war[at(q)] == 0 {
				continue;
			}
			if gs.players[at(other)].at_war[at(q)] != 0 {
				s -= their_relation(gs, q, other, R_AGGRESSION_NOW).min(1);
				s += -3 - their_relation(gs, q, other, 4).min(2);
				s -= their_relation(gs, q, other, 5).min(4);
				s -= their_relation(gs, q, other, R_AGGRESSION).min(5);
			} else if gs.players[at(other)].embargoes[at(q)] != 0 {
				s -= 2;
			}
		}
		let affinity = Player::compare_races(gs, p, other);
		let mut total = by_affinity(gs, affinity, s, false);
		// What the players it has contact with think of the other, by its
		// affinity with each.
		for q in 1..Player::COUNT as i32 {
			if q == pid || q == other || q > gs.game.last_player {
				continue;
			}
			if gs.players[at(p)].at_war[at(q)] != 0 && player_in_game(gs, gs.players[at(q)].id) {
				continue;
			}
			if gs.players[at(p)].contact[at(q)] & Player::HAS_CONTACT == 0 {
				continue;
			}
			let mut v = their_relation(gs, q, other, 0).min(2);
			v += their_relation(gs, q, other, R_DEALS_BROKEN).min(2);
			v += their_relation(gs, q, other, 2).min(3);
			v += their_relation(gs, q, other, R_SNEAK_ATTACKS).min(1);
			v += their_relation(gs, q, other, 16).min(8);
			v += their_relation(gs, q, other, R_UNITS_LOST).min(1);
			let affinity = Player::compare_races(gs, p, q);
			total += by_affinity(gs, affinity, v, false);
		}
		if total < 0 && gs.players[at(p)].at_war[at(other)] != 0 {
			total = 0;
		}
		if !alone && total < 0 && gs.players[at(other)].unknown_24 > gs.players[at(p)].unknown_24 {
			total /= 2;
		}
		let hi = half_map(gs);
		let lo = -hi;
		if hi < lo || total < lo {
			return lo;
		}
		if total > hi { hi } else { total }
	}

	pub fn compare_races(gs: &mut GameState, player: i32, other: i32) -> i32 {
		let ours = scenario::civilization(gs, gs.players[at(player)].race).flavours;
		let theirs = scenario::civilization(gs, gs.players[at(other)].race).flavours;
		flavors(gs).affinity(ours, theirs)
	}

	pub fn eight(&mut self) -> i32 {
		8
	}

	/// Mood level 0..4 (gracious to furious), bucketed from attitude against map size.
	pub fn mood_toward(gs: &mut GameState, player: i32, other: i32, alone: i32) -> i32 {
		let attitude = Player::attitude_toward(gs, player, other, alone);
		let half = half_map(gs);
		if attitude < -half / 10 {
			return 0;
		}
		if attitude > half / 10 {
			return MOOD_HOSTILE;
		}
		if attitude < 0 {
			return 1;
		}
		if attitude > 0 { 3 } else { 2 }
	}

	pub fn relation_score(gs: &mut GameState, player: i32, other: i32) -> i32 {
		let p = &gs.players[at(player)];
		let sum = p.relations[at(other)][0] + their_relation(gs, other, p.id, 0) + 1;
		sum / 2 * 8
	}

	pub fn roll_to_declare_war(gs: &mut GameState, player: i32, other: i32) -> u8 {
		let p = player;
		let weariness = scenario::government(gs, gs.players[at(p)].government).war_weariness;
		let mut s = aggression(gs, gs.players[at(p)].race);
		if weariness == 2 {
			s -= 2;
		} else if weariness == 1 {
			s -= 1;
		}
		match mood(gs, p, other) {
			0 => s += 1 - gs.game.player_bits.count_ones() as i32,
			1 => s -= 1,
			3 => s += 1,
			MOOD_HOSTILE => s += gs.game.player_bits.count_ones() as i32 - 1,
			_ => {}
		}
		let lead = aggression_lead(gs, p, other);
		if lead > 0 {
			s -= lead / gs.players[at(p)].city_count.max(1);
		}
		let their_rank = gs.players[at(other)].unknown_24;
		if !is_multiplayer(gs) {
			s += draw(gs, RANK_TOP - their_rank);
		} else {
			s += RANK_TOP - their_rank / 2;
		}
		u8::from(s >= RANK_TOP - gs.players[at(p)].unknown_24)
	}

	pub fn would_meet_with(gs: &mut GameState, player: i32, other: i32) -> bool {
		let p = &gs.players[at(player)];
		if p.at_war[at(other)] == 0 {
			return true;
		}
		let wait = p.unknown_bb0[at(other)];
		if wait == 0 {
			return true;
		}
		if wait >= NO_MEETING_WAIT {
			return false;
		}
		let cities = p.city_count.max(1);
		aggression_lead(gs, player, other) / cities >= wait
	}

	pub fn would_yield_to_demand(gs: &mut GameState, player: i32, other: i32, amount: i32) -> bool {
		if mood(gs, player, other) == MOOD_HOSTILE {
			return false;
		}
		let grudge = &mut gs.players[at(player)].unknown_c30[at(other)];
		if *grudge <= 0 - amount {
			return false;
		}
		*grudge += amount;
		true
	}

	pub fn cannot_plot_war_against(gs: &mut GameState, player: i32, other: i32) -> bool {
		let p = player;
		if gs.players[at(p)].unknown_bb0[at(other)] > 0 {
			return true;
		}
		let treaty = gs.players[at(p)].treaties[at(other)];
		if treaty & TREATY_4 != 0 {
			return true;
		}
		if player_is_human(gs, gs.players[at(other)].id)
			&& gs.players[at(other)].unknown_24 == RANK_STRONGEST
		{
			return false;
		}
		let mut odds = 1;
		for q in 1..Player::COUNT as i32 {
			if player_in_game(gs, gs.players[at(q)].id)
				&& gs.players[at(p)].at_war[at(q)] != 0
				&& gs.players[at(other)].at_war[at(q)] != 0
			{
				odds += 2;
			}
		}
		if treaty & TREATY_PACT != 0 {
			odds += 2;
		}
		odds += Player::alliances_with_count(gs, p, other) * 2;
		draw(gs, odds) != 0
	}

	pub fn war_target_value(gs: &mut GameState, player: i32, other: i32) -> i32 {
		let p = player;
		let mut v = (gs.game.player_bits.count_ones() as i32 + gs.players[at(other)].unknown_24
			- RANK_TOP)
			* 2;
		// The other's city nearest its capital: the closer, the better.
		if let Some(capital) = gs.city_list.object(gs.players[at(p)].capital) {
			let (x, y) = (gs.cities[capital].x, gs.cities[capital].y);
			let map = &gs.scenario.map;
			let index =
				(((map.width >> 1) * i32::from(y)) as u32 + (u32::from(x as u16) >> 1)) & 0xFFFF;
			let landmass = gs.tiles[map.tile(gs, index as i32)].get_landmass();
			nearest_city(
				gs,
				i32::from(x),
				i32::from(y),
				other,
				i32::from(landmass),
				-1,
				-1,
				None,
			);
			// The value find_nearest_city leaves.
			let found = gs.nearest_city_distance;
			if found == 0 {
				divide_error("Player::war_target_value");
			}
			v += 0x40 / found;
		}
		match mood(gs, p, other) {
			1 => v += 1,
			2 => v += 2,
			3 => v += 4,
			MOOD_HOSTILE => v += 8,
			_ => {}
		}
		// Its military units per city: the fewer, the better.
		let them = &gs.players[at(other)];
		let cities = them.city_count;
		let units = (i32::from(them.units_by_strategy[1]) + i32::from(them.units_by_strategy[0]))
			/ cities.max(1);
		if units == 0 {
			v += 4;
		} else if units == 1 {
			v += 2;
		} else if units == 2 {
			v += 1;
		}
		if them.government == gs.scenario.transition_government {
			v += 1;
		}
		// The strongest, with twice the points of the second.
		if player_is_human(gs, them.id) && them.unknown_24 == RANK_STRONGEST {
			let second = gs.game.players_by_rank[(RANK_STRONGEST - 1) as usize];
			if them.unknown_28 > gs.players[at(second)].unknown_28 * 2 {
				v += v;
			}
		}
		if Player::trades_resource_with(gs, p, other) {
			v = (v * 3) / 4;
		}
		for q in 1..Player::COUNT as i32 {
			if player_in_game(gs, gs.players[at(q)].id)
				&& gs.players[at(p)].at_war[at(q)] != 0
				&& gs.players[at(other)].at_war[at(q)] != 0
			{
				v = (v * 2) / 3;
			}
		}
		if !Player::shares_landmass(gs, p, other) {
			v /= 2;
		}
		if Player::pact_count(gs, other) > 0 {
			v /= 2;
		}
		let treaty = gs.players[at(p)].treaties[at(other)];
		if treaty & TREATY_4 != 0 || treaty & TREATY_PACT != 0 {
			v /= 2;
		}
		v /= Player::alliances_with_count(gs, p, other) + 1;
		let lead = aggression_lead(gs, p, other);
		if lead <= 0 {
			return v;
		}
		let per_city = lead / gs.players[at(p)].city_count.max(1);
		v / (per_city + 1)
	}

	pub fn choose_war(gs: &mut GameState, player: i32) {
		let p = player;
		let mut best = 0;
		let mut target = -1;
		for q in 1..Player::COUNT as i32 {
			if !player_in_game(gs, gs.players[at(q)].id)
				|| q == gs.players[at(p)].id
				|| gs.players[at(p)].at_war[at(q)] != 0
				|| gs.players[at(p)].contact[at(q)] & Player::HAS_CONTACT == 0
			{
				continue;
			}
			if Player::cannot_plot_war_against(gs, p, q) {
				continue;
			}
			let v = Player::war_target_value(gs, p, q);
			if v > best {
				best = v;
				target = q;
			}
		}
		if target == -1 {
			return;
		}
		gs.players[at(p)].contact[at(target)] |= CONTACT_WAR_PLOTTED;
		Player::recompute_landmasses(gs, p, true);
	}
}

/// Blend `value` with its affinity-scaled counterpart by FlavorRelationPortion.
pub fn by_affinity(gs: &mut GameState, affinity: i32, value: i32, toward: bool) -> i32 {
	let f = f64::from(value) as f32;
	let portion = f64::from(gs.flavor_relation_portion.get());
	let unscaled = (f64::from(FLOAT_1) - portion) * f64::from(f);
	// High affinities weigh more where `toward` and the value's sign agree.
	let high = toward == (value > 0);
	let way = gs.flavor_relation_type;
	let mut scaled;
	if (LINEAR..=CUBIC).contains(&way) {
		let mut power = affinity;
		let mut factor = FLAVOR_LINEAR;
		if way >= SQUARE {
			power *= affinity;
			factor = FLAVOR_SQUARE;
		}
		if way == CUBIC {
			power *= affinity;
			factor = FLAVOR_CUBIC;
		}
		let t = (if high { power } else { AFFINITY_WHOLE - power }) * value;
		scaled = f64::from(t) * f64::from(factor);
	} else {
		scaled = f64::from(f);
		if way == STEPS {
			// Twice, once or half the value by the affinity's step, the
			// other way round where low affinities weigh more.
			let level = if affinity > AFFINITY_HIGH {
				2
			} else if affinity > AFFINITY_LOW {
				1
			} else {
				0
			};
			let k = if high { level } else { 2 - level };
			if k == 2 {
				scaled += scaled;
			} else if k == 0 {
				scaled *= f64::from(FLOAT_HALF);
			}
		}
	}
	ftol(scaled * portion + unscaled)
}
