//! AI attitude, mood, race affinity, demand responses, and war-target
//! selection.

use civ3_base::literals::source::{FLOAT_1, FLOAT_HALF};
use civ3_base::x86::{divide_error, ftol};

use crate::biq::flavor::GameFlavor;
use crate::game::clamp_int;
use crate::map::map_queries::nearest_city;
use crate::net::multiplayer::is_multiplayer;
use crate::player::Leader;
use crate::state::game::{player_in_game, player_is_human};
use crate::state::{GameState, find_unit, scenario};

const FLAVOR_CUBIC: f32 = f32::from_bits(0x3706_37bd);
const FLAVOR_LINEAR: f32 = f32::from_bits(0x3ca3_d70a);
const FLAVOR_SQUARE: f32 = f32::from_bits(0x39d1_b717);

// Intruder contact bits: present and threat.
const CONTACT_PRESENT: u32 = 8;
const CONTACT_THREAT: u32 = 0x10;
// The contact's bit of a war plotted, which the war's choice sets.
const CONTACT_WAR_PLOTTED: u32 = 0x20;
// The power rank of the strongest player, and the ranks' top.
const RANK_STRONGEST: i32 = 0x1f;
const RANK_TOP: i32 = 0x20;
// The waits (war_peace_cooldown) from which the AI would not meet at war.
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
	scenario::civilization(gs, race).aggression_level(gs)
}

fn draw(gs: &mut GameState, limit: i32) -> i32 {
	gs.game.random.draw(limit as u32) & 0xFFFF
}

/// Its lead in aggression suffered from other over the other's from it.
fn aggression_lead(gs: &GameState, p: i32, other: i32) -> i32 {
	let id = gs.players[at(p)].id;
	gs.players[at(p)].relations[at(other)][Leader::AGGRESSION as usize]
		- their_relation(gs, other, id, Leader::AGGRESSION)
}

/// Half of the map's height and width together, truncated.
fn half_map(gs: &GameState) -> i32 {
	let map = &gs.scenario.map;
	(map.height + map.width) / 2
}

/// A slot of the player's that answers a value of two arguments.
fn mood(gs: &mut GameState, p: i32, other: i32) -> i32 {
	Leader::ai_anger_at_level(gs, p, other, false)
}

/// The scenario's flavours, which its load always makes.
pub(crate) fn flavors(gs: &GameState) -> &GameFlavor {
	gs.scenario
		.flavors
		.as_deref()
		.expect("the scenario's flavours, made by its load")
}

impl Leader {
	/// Weighted attitude toward `other` (higher is more hostile; `alone` skips halving against stronger players).
	pub fn ai_anger_at(gs: &GameState, player: i32, other: i32, alone: bool) -> i32 {
		let p = player;
		let r = |gs: &GameState, k: u32| gs.players[at(p)].relations[at(other)][k as usize];
		let pid = gs.players[at(p)].id;
		let mut s = aggression(gs, gs.players[at(p)].race);
		s += r(gs, Leader::WARS_DECLARED_ON_US) * 4;
		s += (r(gs, Leader::DEALS_BROKEN) * 4).min(8);
		s += (r(gs, Leader::MILITARY_PACTS_BROKEN) * 8).min(16);
		s += (r(gs, Leader::PASSAGE_VIOLATIONS) * 2).min(4) + r(gs, Leader::SPIES_CAUGHT) * 4;
		let incidents = r(gs, Leader::INCIDENTS).min(10);
		s += (r(gs, Leader::TRIBUTE_DEMANDED) * 2 - r(gs, Leader::TRIBUTE_PAID)
			+ r(gs, Leader::TRIBUTE_REFUSED))
			+ incidents;
		s -= (r(gs, Leader::GIFT_VALUE) / 10).min(10);
		let trade_bonus = r(gs, Leader::TRADES).min(1);
		s += (r(gs, Leader::NUCLEAR_STRIKES_WITNESSED)
			+ r(gs, Leader::NUCLEAR_STRIKES_SUFFERED) * 2)
			* 16
			- trade_bonus;
		s += r(gs, Leader::AGGRESSION).min(10);
		s += r(gs, Leader::AGGRESSION_NOW).min(10);
		let refused_conversions = r(gs, Leader::CITY_CONVERSIONS_REFUSED).min(10);
		s += r(gs, Leader::ABANDONED_CITIES) * 16
			+ r(gs, Leader::BORDER_THREATS)
			+ r(gs, Leader::NATIONALS_LOST)
			- refused_conversions;
		// Its units of the other's race.
		let their_race = gs.players[at(other)].race;
		s += (0..=gs.unit_list.last)
			.filter_map(|i| find_unit(gs, i))
			.filter(|&u| gs.units[u].owner == pid && gs.units[u].race == their_race)
			.count() as i32;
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
		if Leader::trades_resource_with(gs, p, other) {
			s -= 5;
		}
		let treaty = gs.players[at(p)].treaties[at(other)];
		if treaty & Leader::TREATY_LOCKED_ALLIANCE != 0 || treaty & Leader::TREATY_PACT != 0 {
			s -= 10;
		}
		if treaty & Leader::TREATY_PASSAGE != 0 {
			s -= 5;
		}
		s -= Leader::num_alliances_with(gs, p, other) * 2;
		// The wars it shares with the other, by the other's aggression suffered
		// from those it fights, and the embargoes of the other's against them.
		for q in 1..Leader::COUNT as i32 {
			if !player_in_game(gs, gs.players[at(q)].id) || gs.players[at(p)].at_war[at(q)] == 0 {
				continue;
			}
			if gs.players[at(other)].at_war[at(q)] != 0 {
				s -= their_relation(gs, q, other, Leader::AGGRESSION_NOW).min(1);
				s += -3 - their_relation(gs, q, other, Leader::SPIES_CAUGHT).min(2);
				s -= their_relation(gs, q, other, Leader::INCIDENTS).min(4);
				s -= their_relation(gs, q, other, Leader::AGGRESSION).min(5);
			} else if gs.players[at(other)].embargoes[at(q)] != 0 {
				s -= 2;
			}
		}
		let affinity = Leader::ai_racial_relationship(gs, p, other);
		let mut total = apply_relation_to_value(gs, affinity, s, false);
		// What the players it has contact with think of the other, by its
		// affinity with each.
		for q in 1..Leader::COUNT as i32 {
			if q == pid || q == other || q > gs.game.last_player {
				continue;
			}
			if gs.players[at(p)].at_war[at(q)] != 0 && player_in_game(gs, gs.players[at(q)].id) {
				continue;
			}
			if gs.players[at(p)].contact[at(q)] & Leader::HAS_CONTACT == 0 {
				continue;
			}
			let mut v = their_relation(gs, q, other, Leader::WARS_DECLARED_ON_US).min(2);
			v += their_relation(gs, q, other, Leader::DEALS_BROKEN).min(2);
			v += their_relation(gs, q, other, Leader::MILITARY_PACTS_BROKEN).min(3);
			v += their_relation(gs, q, other, Leader::PASSAGE_VIOLATIONS).min(1);
			v += their_relation(gs, q, other, Leader::ABANDONED_CITIES).min(8);
			v += their_relation(gs, q, other, Leader::NATIONALS_LOST).min(1);
			let affinity = Leader::ai_racial_relationship(gs, p, q);
			total += apply_relation_to_value(gs, affinity, v, false);
		}
		if total < 0 && gs.players[at(p)].at_war[at(other)] != 0 {
			total = 0;
		}
		if !alone && total < 0 && gs.players[at(other)].power_rank > gs.players[at(p)].power_rank {
			total /= 2;
		}
		let hi = half_map(gs);
		clamp_int(total, -hi, hi)
	}

	pub fn ai_racial_relationship(gs: &GameState, player: i32, other: i32) -> i32 {
		let ours = scenario::civilization(gs, gs.players[at(player)].race).flavours;
		let theirs = scenario::civilization(gs, gs.players[at(other)].race).flavours;
		flavors(gs).affinity(ours, theirs)
	}

	/// Mood level 0..4 (gracious to furious), bucketed from attitude against map size.
	pub fn ai_anger_at_level(gs: &GameState, player: i32, other: i32, alone: bool) -> i32 {
		let attitude = Leader::ai_anger_at(gs, player, other, alone);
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

	pub fn ai_min_turns_before_peace(gs: &GameState, player: i32, other: i32) -> i32 {
		let p = &gs.players[at(player)];
		let sum = p.relations[at(other)][Leader::WARS_DECLARED_ON_US as usize]
			+ their_relation(gs, other, p.id, Leader::WARS_DECLARED_ON_US)
			+ 1;
		sum / 2 * 8
	}

	pub fn ai_is_pissed_off_at(gs: &mut GameState, player: i32, other: i32) -> bool {
		let p = player;
		let weariness = scenario::government(gs, gs.players[at(p)].government).war_weariness;
		let mut s = aggression(gs, gs.players[at(p)].race);
		if weariness == 2 {
			s -= 2;
		} else if weariness == 1 {
			s -= 1;
		}
		match mood(gs, p, other) {
			0 => s += 1 - gs.game.active_players.count_ones() as i32,
			1 => s -= 1,
			3 => s += 1,
			MOOD_HOSTILE => s += gs.game.active_players.count_ones() as i32 - 1,
			_ => {}
		}
		let lead = aggression_lead(gs, p, other);
		if lead > 0 {
			s -= lead / gs.players[at(p)].city_count.max(1);
		}
		let their_rank = gs.players[at(other)].power_rank;
		if !is_multiplayer(gs) {
			s += draw(gs, RANK_TOP - their_rank);
		} else {
			s += RANK_TOP - their_rank / 2;
		}
		s >= RANK_TOP - gs.players[at(p)].power_rank
	}

	pub fn ai_is_willing_to_talk(gs: &GameState, player: i32, other: i32) -> bool {
		let p = &gs.players[at(player)];
		if p.at_war[at(other)] == 0 {
			return true;
		}
		let wait = p.war_peace_cooldown[at(other)];
		if wait == 0 {
			return true;
		}
		if wait >= NO_MEETING_WAIT {
			return false;
		}
		let cities = p.city_count.max(1);
		aggression_lead(gs, player, other) / cities >= wait
	}

	pub fn ai_give_tribute(gs: &mut GameState, player: i32, other: i32, amount: i32) -> bool {
		if mood(gs, player, other) == MOOD_HOSTILE {
			return false;
		}
		let budget = &mut gs.players[at(player)].demand_budget[at(other)];
		if *budget <= -amount {
			return false;
		}
		*budget += amount;
		true
	}

	pub fn ai_ignore_declare_war(gs: &mut GameState, player: i32, other: i32) -> bool {
		let p = player;
		if gs.players[at(p)].war_peace_cooldown[at(other)] > 0 {
			return true;
		}
		let treaty = gs.players[at(p)].treaties[at(other)];
		if treaty & Leader::TREATY_LOCKED_ALLIANCE != 0 {
			return true;
		}
		if player_is_human(gs, gs.players[at(other)].id)
			&& gs.players[at(other)].power_rank == RANK_STRONGEST
		{
			return false;
		}
		let mut odds = 1;
		for q in 1..Leader::COUNT as i32 {
			if player_in_game(gs, gs.players[at(q)].id)
				&& gs.players[at(p)].at_war[at(q)] != 0
				&& gs.players[at(other)].at_war[at(q)] != 0
			{
				odds += 2;
			}
		}
		if treaty & Leader::TREATY_PACT != 0 {
			odds += 2;
		}
		odds += Leader::num_alliances_with(gs, p, other) * 2;
		draw(gs, odds) != 0
	}

	pub fn ai_declare_war_value(gs: &mut GameState, player: i32, other: i32) -> i32 {
		let p = player;
		let mut v = (gs.game.active_players.count_ones() as i32 + gs.players[at(other)].power_rank
			- RANK_TOP)
			* 2;
		// The other's city nearest its capital: the closer, the better.
		if let Some(capital) = gs.city_list.object(gs.players[at(p)].capital) {
			let (x, y) = (gs.cities[capital].x, gs.cities[capital].y);
			let map = &gs.scenario.map;
			let index =
				(((map.width >> 1) * i32::from(y)) as u32 + (u32::from(x as u16) >> 1)) & 0xFFFF;
			let landmass = gs.tiles[map.tile(gs, index as i32)].continent();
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
				divide_error("Leader::ai_declare_war_value");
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
		match units {
			0 => v += 4,
			1 => v += 2,
			2 => v += 1,
			_ => {}
		}
		if them.government == gs.scenario.transition_government {
			v += 1;
		}
		// The strongest, with twice the points of the second.
		if player_is_human(gs, them.id) && them.power_rank == RANK_STRONGEST {
			let second = gs.game.players_by_rank[(RANK_STRONGEST - 1) as usize];
			if them.power > gs.players[at(second)].power * 2 {
				v += v;
			}
		}
		if Leader::trades_resource_with(gs, p, other) {
			v = (v * 3) / 4;
		}
		for q in 1..Leader::COUNT as i32 {
			if player_in_game(gs, gs.players[at(q)].id)
				&& gs.players[at(p)].at_war[at(q)] != 0
				&& gs.players[at(other)].at_war[at(q)] != 0
			{
				v = (v * 2) / 3;
			}
		}
		if !Leader::shares_landmass(gs, p, other) {
			v /= 2;
		}
		if Leader::num_mutual_protection_pacts(gs, other) > 0 {
			v /= 2;
		}
		let treaty = gs.players[at(p)].treaties[at(other)];
		if treaty & Leader::TREATY_LOCKED_ALLIANCE != 0 || treaty & Leader::TREATY_PACT != 0 {
			v /= 2;
		}
		v /= Leader::num_alliances_with(gs, p, other) + 1;
		let lead = aggression_lead(gs, p, other);
		if lead <= 0 {
			return v;
		}
		let per_city = lead / gs.players[at(p)].city_count.max(1);
		v / (per_city + 1)
	}

	/// LeaderAI::AI_declareWar chooses the target now. The actual declaration
	/// waits until the AI acts on its WAR_PLOTTED flag.
	pub fn ai_declare_war(gs: &mut GameState, player: i32) {
		let p = player;
		let mut best = 0;
		let mut target = None;
		for q in 1..Leader::COUNT as i32 {
			if !player_in_game(gs, gs.players[at(q)].id)
				|| q == gs.players[at(p)].id
				|| gs.players[at(p)].at_war[at(q)] != 0
				|| gs.players[at(p)].contact[at(q)] & Leader::HAS_CONTACT == 0
			{
				continue;
			}
			if Leader::ai_ignore_declare_war(gs, p, q) {
				continue;
			}
			let v = Leader::ai_declare_war_value(gs, p, q);
			if v > best {
				best = v;
				target = Some(q);
			}
		}
		let Some(target) = target else {
			return;
		};
		gs.players[at(p)].contact[at(target)] |= CONTACT_WAR_PLOTTED;
		Leader::ai_update_strategy(gs, p, true);
	}
}

/// Blend `value` with its affinity-scaled counterpart by FlavorRelationPortion.
pub fn apply_relation_to_value(gs: &GameState, affinity: i32, value: i32, toward: bool) -> i32 {
	let f = f64::from(value) as f32;
	let portion = f64::from(gs.flavor_relation_portion.get());
	let unscaled = (f64::from(FLOAT_1) - portion) * f64::from(f);
	// High affinities weigh more where `toward` and the value's sign agree.
	let high = toward == (value > 0);
	let way = gs.flavor_relation_type;
	let scaled = if (LINEAR..=CUBIC).contains(&way) {
		let (power, factor) = match way {
			LINEAR => (affinity, FLAVOR_LINEAR),
			SQUARE => (affinity * affinity, FLAVOR_SQUARE),
			_ => (affinity * affinity * affinity, FLAVOR_CUBIC),
		};
		let t = (if high { power } else { AFFINITY_WHOLE - power }) * value;
		f64::from(t) * f64::from(factor)
	} else {
		let mut scaled = f64::from(f);
		if way == STEPS {
			// Twice, once or half the value by the affinity's step, the
			// other way round where low affinities weigh more.
			let level = if affinity > AFFINITY_HIGH {
				2
			} else {
				i32::from(affinity > AFFINITY_LOW)
			};
			let k = if high { level } else { 2 - level };
			if k == 2 {
				scaled += scaled;
			} else if k == 0 {
				scaled *= f64::from(FLOAT_HALF);
			}
		}
		scaled
	};
	ftol(scaled * portion + unscaled)
}
