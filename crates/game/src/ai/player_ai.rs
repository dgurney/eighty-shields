//! The AI's evaluations of a player (`crate::player`): a government's value
//! and the best government, the government's update when its timer runs out
//! and the turn's revolution and mobilization, a tech's value and the
//! research it suggests, and the value of another player's map. The person's
//! players go through them too where the person asks the advisors.

use crate::biq::civilization::GameRace;
use civ3_base::x86::{bit, checked_div, ftol};

use crate::net::multiplayer::is_multiplayer;
use crate::player::Leader;
use crate::source_literals as game_literals;
use crate::state::game::{player_in_game, player_is_human};
use crate::state::{Cx, GameState, find_city, scenario};
use civ3_base::literals::source as base_literals;

const FLOAT_0_0001: f32 = f32::from_bits(0x38d1_b717);
const FLOAT_1_5_B: f32 = f32::from_bits(0x3fc0_0000);

// The government's kinds of war weariness: none, and high.
const WEARINESS_NONE: i32 = 0;
const WEARINESS_HIGH: i32 = 2;
// The war weariness above which a government of high weariness is out.
const WEARINESS_TOO_HIGH: i32 = 90;
// The war weariness toward one player of each of the three levels.
const WEARY_LOW: i32 = 30;
const WEARY_MEDIUM: i32 = 60;
const WEARY_HIGH: i32 = 120;
// The turns until the next change of government, and the chance of a
// revolution at a turn's start, by its 1 in n.
const GOVERNMENT_WAIT: i32 = 16;
const REVOLUTION_CHANCE: i32 = 0x40;
// The tech's flag of mobilization's, and the aggression above which an AI
// mobilizes.
const TECH_FLAG_MOBILIZE: u32 = 0x20;
const MOBILIZE_ABOVE: i32 = 0x20;
// The TECH flags that the value reads, by what they add.
const TECH_FLAG_NO_ERA: u32 = 0x20000;
const TECH_FLAG_UNTRADEABLE: u32 = 0x80000;
// The game's flag of the spaceship's victory [guess], under which the
// spaceship's parts count.
const GAME_FLAG_SPACESHIP: u32 = 2;
// The BLDG characteristic of a wonder, and the flags that count more.
const BUILDING_WONDER: u32 = 4;
const BUILDING_FLAGS_EXTRA: u32 = 0x1800;
// The PRTO strategies of offence and defence, and of the naval transport.
const STRATEGY_OFFENCE: u32 = 1;
const STRATEGY_DEFENCE: u32 = 2;
const STRATEGY_NAVAL_TRANSPORT: u32 = 0x400;
// The worker jobs: the TFRM records, always 13.
const WORKER_JOBS: i32 = 13;
// The affinity above which the tech's value is half again as much, and
// from which its flag of no era halves it no more.
const AFFINITY_WHOLE: i32 = 100;
const AFFINITY_HIGH: i32 = 90;
// The most players a tech's value is shared among.
const MOST_RESEARCHERS: i32 = 4;
// The value's least.
const LEAST_VALUE: i32 = 10;

fn has_civ_bonus(gs: &GameState, player: i32, t: i32) -> bool {
	scenario::civilization(gs, gs.players[player as usize].race).has_civ_bonus(t)
}

/// The affinity of two sets of flavours, by the scenario's flavours, which
/// the scenario's load makes (`Scenario::init_flavors`) before any player
/// plays.
fn affinity(gs: &GameState, ours: u32, theirs: u32) -> i32 {
	match gs.scenario.flavors.as_deref() {
		Some(flavors) => flavors.affinity(ours, theirs),
		None => civ3_core::log::fatal(format_args!(
			"the flavours read before the scenario makes them"
		)),
	}
}

// The war weariness toward one player's divisor of a change of
// government's chance, or the factor of the government's value, by the
// level of weariness and the government's kind.
fn weariness_step(weariness: i32, low: i32, medium: i32, high: i32) -> i32 {
	if weariness > WEARY_HIGH {
		return high;
	}
	if weariness > WEARY_MEDIUM {
		return medium;
	}
	if weariness > WEARY_LOW {
		return low;
	}
	0
}

/// A player's count on a landmass (`cities_on_landmass`): 0 for a landmass
/// past the player's array, or a player without it.
pub(crate) fn landmass_count(counts: Option<&[i32]>, landmass: i32) -> i32 {
	counts
		.and_then(|c| c.get(landmass as u32 as usize))
		.copied()
		.unwrap_or(0)
}

impl Leader {
	/// The value of a government for the AI: its tile penalty and trade
	/// bonus, corruption and police by its cities, less its upkeep of units
	/// and improvements and the war weariness it would suffer, scaled by the
	/// civilization's favourite and shunned governments.
	pub fn ai_government_value(gs: &mut GameState, player: i32, gov: i32) -> i32 {
		let player_index = player as usize;
		let g = scenario::government(gs, gov);
		let (kind, tile_penalty, trade_bonus, corruption, police) = (
			g.war_weariness,
			g.tile_penalty,
			g.trade_bonus,
			g.corruption,
			g.military_police_limit,
		);
		if kind == WEARINESS_HIGH
			&& Leader::average_at_war_counter(gs, player) >= WEARINESS_TOO_HIGH
		{
			return i32::MIN;
		}
		let cities = |gs: &GameState, k: i32| gs.players[player_index].city_count * k;
		let mut v = 0;
		if tile_penalty == 0 {
			v = cities(gs, 8);
		}
		if trade_bonus != 0 {
			v += cities(gs, 8);
		}
		match corruption {
			0 => v += cities(gs, 12),
			1 => v += cities(gs, 8),
			2 => v += cities(gs, 4),
			3 => v += cities(gs, 2),
			5 => v += cities(gs, 4),
			_ => {}
		}
		let count = gs.players[player_index].city_count;
		let units = Leader::unit_support_cost(gs, player, gov);
		let improvements = Leader::city_maintenance_cost(gs, player, gov);
		v = v + police * count - units - improvements;
		if kind != WEARINESS_NONE {
			let high = kind == WEARINESS_HIGH;
			for other in 1..Leader::COUNT as usize {
				if !player_in_game(gs, gs.players[other].id)
					|| gs.players[player_index].at_war[other] == 0
				{
					continue;
				}
				let step = weariness_step(
					gs.players[player_index].war_weariness_by_player[other],
					if high { 4 } else { 2 },
					if high { 8 } else { 4 },
					if high { 16 } else { 8 },
				);
				v -= step * gs.players[player_index].city_count;
			}
		}
		let civ = scenario::civilization(gs, gs.players[player_index].race);
		if civ.favourite_government == gov {
			v = (if v > 0 { v * 9 } else { v * 7 }) / 8;
		}
		if civ.shunned_government == gov {
			v = (if v > 0 { v * 7 } else { v * 9 }) / 8;
		}
		v
	}

	/// The best of the governments it has the tech for (slot 0x1c), -1 for
	/// none. The original keeps the best government in the slot that
	/// `push ecx` reserves.
	pub fn ai_best_government(gs: &mut GameState, player: i32) -> i32 {
		let mut best = -1;
		let mut value = i32::MIN;
		for gov in 0..gs.scenario.government_count {
			if gov != gs.scenario.transition_government
				&& Leader::has_tech(gs, player, scenario::government(gs, gov).required_tech)
			{
				let v = Leader::ai_government_value(gs, player, gov);
				if v > value {
					value = v;
					best = gov;
				}
			}
		}
		best
	}

	/// A new government where the timer has run out, then the timer again
	/// (slot 0x20): the civilization's trait is asked twice, the second time
	/// only where the first said no, so its 8 turns never apply.
	pub fn ai_revolution(cx: &mut Cx<'_>, player: i32) {
		let player_index = player as usize;
		if cx.gs.players[player_index].government_timer >= 1
			|| cx.gs.players[player_index].government == cx.gs.scenario.transition_government
		{
			return;
		}
		let best = Leader::ai_best_government(cx.gs, player);
		if best == -1 || best == cx.gs.players[player_index].government {
			return;
		}
		Leader::revolution(cx, player);
		if has_civ_bonus(cx.gs, player, GameRace::RELIGIOUS) {
			return;
		}
		let wait = cx.gs.players[player_index].anarchy_turns;
		cx.gs.players[player_index].government_timer =
			(if has_civ_bonus(cx.gs, player, GameRace::RELIGIOUS) {
				GOVERNMENT_WAIT / 2
			} else {
				GOVERNMENT_WAIT
			}) + wait;
	}

	/// At a turn's start (slot 0x24): the timer counts down, or a draw of 1
	/// in a chance that a golden age doubles, peace and the trait halve and
	/// war weariness divides, calls ai_revolution.
	pub fn ai_revolution_upkeep(cx: &mut Cx<'_>, player: i32) {
		let player_index = player as usize;
		if cx.gs.players[player_index].government_timer > 0 {
			cx.gs.players[player_index].government_timer -= 1;
			return;
		}
		let kind =
			scenario::government(cx.gs, cx.gs.players[player_index].government).war_weariness;
		let mut chance = if cx.gs.game.turn < cx.gs.players[player_index].golden_age_end {
			REVOLUTION_CHANCE * 2
		} else {
			REVOLUTION_CHANCE
		};
		if Leader::num_civs_at_war_with(cx.gs, player, true) == 0 {
			chance /= 2;
		}
		if has_civ_bonus(cx.gs, player, GameRace::RELIGIOUS) {
			chance /= 2;
		}
		if kind != WEARINESS_NONE {
			let high = kind == WEARINESS_HIGH;
			for other in 1..Leader::COUNT as usize {
				let gs = &*cx.gs;
				if !player_in_game(gs, gs.players[other].id)
					|| gs.players[player_index].at_war[other] == 0
				{
					continue;
				}
				let step = weariness_step(
					gs.players[player_index].war_weariness_by_player[other],
					if high { 2 } else { 1 },
					if high { 4 } else { 2 },
					if high { 8 } else { 4 },
				);
				if step != 0 {
					chance /= step;
				}
			}
		} else {
			chance *= Leader::num_civs_at_war_with(cx.gs, player, false) + 1;
		}
		if chance < 1 {
			chance = 1;
		}
		if cx.gs.game.random.draw(chance as u32) & 0xffff == 0 {
			Leader::ai_revolution(cx, player);
		}
	}

	/// Mobilizes (slot 0x28) where it knows the tech for it, outside
	/// anarchy, and the aggression it suffered from the players at war with
	/// it that have cities on its capital's landmass exceeds theirs from it
	/// by more than 32.
	pub fn ai_mobilization_upkeep(gs: &mut GameState, player: i32) {
		let player_index = player as usize;
		if gs.players[player_index].government == gs.scenario.transition_government
			|| gs.players[player_index].mobilized == 1
		{
			return;
		}
		if !Leader::has_tech_flag(gs, player, TECH_FLAG_MOBILIZE) {
			return;
		}
		let Some(capital) = find_city(gs, gs.players[player_index].capital) else {
			return;
		};
		let map = &gs.scenario.map;
		let (cx, cy) = (gs.cities[capital].x, gs.cities[capital].y);
		let index =
			(((map.width >> 1) * i32::from(cy)) as u32 + (u32::from(cx as u16) >> 1)) & 0xffff;
		let landmass = i32::from(gs.tiles[map.tile(gs, index as i32)].continent());
		let id = gs.players[player_index].id as u32 as usize;
		let mut lead = 0;
		for other_player in 1..Leader::COUNT as usize {
			if !player_in_game(gs, gs.players[other_player].id)
				|| gs.players[player_index].at_war[other_player] == 0
			{
				continue;
			}
			let other = &gs.players[other_player];
			if landmass_count(other.cities_on_landmass.as_deref(), landmass) <= 0 {
				continue;
			}
			// An id past the 32 players, which an edited save's LEAD record
			// gives, has suffered no aggression, where the original reads
			// past the other's relations.
			let theirs = other
				.relations
				.get(id)
				.map_or(0, |r| r[Leader::AGGRESSION as usize]);
			lead = lead
				+ gs.players[player_index].relations[other_player][Leader::AGGRESSION as usize]
				- theirs;
		}
		if lead <= MOBILIZE_ABOVE {
			return;
		}
		gs.players[player_index].mobilized = 1;
		Leader::all_city_yield(gs, player);
	}

	/// A tech's value for the AI (slot 0x54): by its flags, what it leads to
	/// and makes available, scaled by its cost or research, the players who
	/// research or know it, the civilization's flavours and the game's
	/// per-tech masks. `ai` is the AI's own value (its research), else the
	/// trade's; `noise` adds a draw to an AI's own value outside a network
	/// game. The original keeps the value in a local of its frame and three
	/// flags in its bytes.
	pub fn ai_tech_value(gs: &mut GameState, player: i32, tech: i32, ai: bool, noise: bool) -> i32 {
		let player_index = player as usize;
		let flags = scenario::tech(gs, tech).flags;
		let either = |big: i32, small: i32| if ai { big } else { small };
		let mut value = 40;
		let mut doubled = false;
		let mut spaceship = false;
		let mut no_era = false;
		if flags & 1 != 0 {
			value = either(48, 42);
		}
		if flags & 2 != 0 {
			value += 4;
		}
		if flags & 4 != 0 {
			value += 2;
		}
		if flags & 8 != 0 {
			value += 4;
		}
		if flags & 0x10 != 0 {
			value += 1;
			doubled = true;
		}
		if flags & 0x20 != 0 {
			value += 1;
			doubled = true;
		}
		if flags & 0x40 != 0 {
			value += 1;
		}
		if flags & 0x80 != 0 {
			value += 1;
		}
		let mut f = 0x100u32;
		while f <= 0x800 {
			if flags & f != 0 {
				value += either(8, 2);
			}
			f <<= 1;
		}
		if flags & 0x1000 != 0 {
			value += 2;
		}
		if flags & 0x2000 != 0 {
			value += 4;
		}
		if flags & 0x4000 != 0 {
			value += 8;
		}
		if flags & 0x8000 != 0 {
			value += 2;
		}
		if flags & 0x10000 != 0 {
			value += 2;
		}
		if flags & TECH_FLAG_NO_ERA != 0 {
			no_era = true;
		} else {
			value += 1;
		}
		if flags & 0x40000 != 0 {
			value += 8;
		}
		for j in 0..WORKER_JOBS {
			if scenario::record(gs.scenario.worker_jobs.as_deref(), j).required_tech == tech {
				value += 1;
			}
		}
		for g in 0..gs.scenario.resource_count {
			if scenario::resource(gs, g).required_tech == tech {
				value += 0x10;
			}
		}
		// The techs it leads to, and under the spaceship's flag their parts.
		let counts = |gs: &GameState, b: i32| {
			scenario::building(gs, b).characteristics & BUILDING_WONDER == 0
				|| gs.game.has_wonder_been_built(b) == 0
		};
		for tech_id in 0..gs.scenario.tech_count {
			for k in 0..4 {
				if scenario::tech(gs, tech_id).prerequisites[k] != tech {
					continue;
				}
				value += 1;
				if gs.game.flags & GAME_FLAG_SPACESHIP == 0 {
					continue;
				}
				for building_id in 0..gs.scenario.building_count {
					let building = scenario::building(gs, building_id);
					if building.required_tech != tech_id
						|| !counts(gs, building_id)
						|| building.spaceship_part == -1
					{
						continue;
					}
					value += 1;
					spaceship = true;
				}
			}
		}
		// The unit types it makes available to the civilization.
		for i in 0..gs.scenario.unit_type_count {
			let r#type = scenario::unit_type(gs, i);
			if !gs.unit_available_to(i, gs.players[player_index].race)
				|| r#type.required_tech != tech
			{
				continue;
			}
			value += 2;
			let strategies = r#type.ai_strategies;
			if strategies & (STRATEGY_OFFENCE | STRATEGY_DEFENCE) != 0 {
				value += 4;
				no_era = false;
				let mut free = true;
				for r in 0..3 {
					if r#type.required_resources[r] != -1 {
						free = false;
					}
				}
				let mut military = if has_civ_bonus(gs, player, GameRace::MILITARISTIC) {
					0x80
				} else {
					0x40
				};
				if free {
					if !ai {
						military = 4;
					}
					value += military;
				}
			}
			let owner = &gs.players[player_index];
			if r#type.ai_strategies & STRATEGY_DEFENCE != 0
				&& i32::from(owner.units_in_production[1]) + i32::from(owner.units_by_strategy[1])
					== 0
			{
				value += either(0x40, 4);
			}
			if r#type.ai_strategies & STRATEGY_NAVAL_TRANSPORT != 0
				&& owner.units_by_strategy[10] == 0
			{
				value += either(0x20, 4);
			}
		}
		for gov in 0..gs.scenario.government_count {
			if scenario::government(gs, gov).required_tech == tech {
				value += 1;
				doubled = true;
			}
		}
		for building_id in 0..gs.scenario.building_count {
			let building = scenario::building(gs, building_id);
			if building.required_tech != tech || !counts(gs, building_id) {
				continue;
			}
			value += 2;
			if building.characteristics & BUILDING_WONDER != 0 {
				value += 4;
			}
			if building.flags & BUILDING_FLAGS_EXTRA != 0 {
				value += either(16, 4);
			}
			if gs.game.flags & GAME_FLAG_SPACESHIP != 0 && building.spaceship_part != -1 {
				value += 1;
				spaceship = true;
			}
			let theirs = scenario::civilization(gs, gs.players[player_index].race).flavours;
			let a = affinity(gs, building.flavours, theirs);
			value = value + (a * 100) / 100 - 50;
		}
		for k in 0..gs.scenario.citizen_count {
			if scenario::record(gs.scenario.citizens.as_deref(), k).required_tech == tech {
				value += 2;
			}
		}
		if value > 0 {
			if !ai {
				value += Leader::tech_cost(gs, player, tech, true);
			} else {
				value += checked_div(
					0x100,
					Leader::tech_turns_left(gs, player, tech, true),
					"Leader::ai_tech_value",
				);
				// A network game draws no noise: the original's draw of the
				// network's own noise (the C runtime's rand) follows a test of
				// a network game that the test before it has ruled out.
				if noise && !is_multiplayer(gs) {
					value += gs.game.random.draw(0x20) & 0xffff;
					value += gs.game.random.draw(0x20) & 0xffff;
				}
			}
		}
		if doubled {
			value = value + value;
		}
		if spaceship {
			value = value + value;
		}
		let mut result = value;
		if ai {
			if !player_is_human(gs, gs.players[player_index].id) {
				let often = scenario::civilization(gs, gs.players[player_index].race).build_often;
				if game_entry(gs.game.tech_governor_flags.as_deref(), tech) as u32 & often != 0 {
					value = (value * 3) / 2;
				}
				// Shared among the players in contact that research it.
				let mut researchers = 0;
				for other in 1..Leader::COUNT as usize {
					if player_in_game(gs, gs.players[other].id)
						&& gs.players[player_index].contact[other] & 1 != 0
						&& gs.players[other].research == tech
					{
						researchers += 1;
					}
				}
				result = value
					/ if researchers < 1 {
						1
					} else if researchers > MOST_RESEARCHERS {
						MOST_RESEARCHERS
					} else {
						researchers
					};
			}
		} else {
			let mut knowers = 0;
			for other in 1..Leader::COUNT as i32 {
				if player_in_game(gs, gs.players[other as usize].id)
					&& gs.players[player_index].contact[other as usize] & 1 != 0
					&& Leader::has_tech(gs, other, tech)
				{
					knowers += 1;
				}
			}
			if knowers < 2 {
				value = value + value;
			}
			if gs.players[player_index].research == tech {
				let bulbs = gs.players[player_index].research_bulbs;
				let mut left = 0;
				if Leader::tech_cost(gs, player, tech, true) - bulbs >= 0 {
					let now = gs.players[player_index].research_bulbs;
					left = Leader::tech_cost(gs, player, tech, true) - now;
				}
				value = checked_div(
					left * value,
					Leader::tech_cost(gs, player, tech, true),
					"Leader::ai_tech_value",
				);
			}
			result = (value * 2) / 3;
		}
		// The civilization's flavours: half again as much at the most
		// affinity, else by its square, where the tech has flavours.
		let tech_flavours = scenario::tech(gs, tech).flavours;
		let theirs = scenario::civilization(gs, gs.players[player_index].race).flavours;
		let a = affinity(gs, tech_flavours, theirs);
		let factor = if a >= AFFINITY_WHOLE {
			f64::from(game_literals::FLOAT_1_5)
		} else if tech_flavours == 0 {
			f64::from(base_literals::FLOAT_1)
		} else {
			f64::from(a * a) * f64::from(FLOAT_0_0001)
		};
		result = ftol((f64::from(gs.flavor_tech_base_portion.get()) + factor) * f64::from(result));
		if a >= AFFINITY_HIGH {
			no_era = false;
		}
		if result > 0 && scenario::tech(gs, tech).flags & TECH_FLAG_UNTRADEABLE != 0 {
			result = ftol(f64::from(result) * f64::from(FLOAT_1_5_B));
		}
		if no_era {
			result = (result * 2) / 3;
		}
		if result < LEAST_VALUE {
			LEAST_VALUE
		} else {
			result
		}
	}

	/// Of the techs it can research (slot 0x58), the first of the best value
	/// above 0 (ai_tech_value(tech, true, noise)), else the tech count.
	pub fn ai_choose_new_tech(gs: &mut GameState, player: i32, noise: bool) -> i32 {
		let mut best = 0;
		let mut choice = -1;
		let count = gs.scenario.tech_count;
		if count <= 0 {
			return count;
		}
		for tech in 0..gs.scenario.tech_count {
			// The original tests all of eax, which the real function leaves
			// 0 or 1.
			if Leader::tech_available(gs, player, tech) {
				let v = Leader::ai_tech_value(gs, player, tech, true, noise);
				if v > best {
					best = v;
					choice = tech;
				}
			}
		}
		if choice != -1 {
			choice
		} else {
			gs.scenario.tech_count
		}
	}

	/// The value of other's map to it (slot 0x5c), in sixteenths, at least 1
	/// where it is worth anything: of the tiles that other has explored (in
	/// other's territory alone, with `own_territory`), 4 for land it has not
	/// explored, 8 more for a person where at most one player in the game
	/// has, 1 for water, and 2 where other's view of the tile is up to date
	/// and its own is not.
	pub fn ai_map_value(gs: &GameState, player: i32, other: i32, own_territory: bool) -> i32 {
		let map = &gs.scenario.map;
		let id = gs.players[player as usize].id;
		let ours = bit(id);
		let theirs = bit(gs.players[other as usize].id);
		let human = player_is_human(gs, id);
		let mut value = 0;
		for i in 0..i32::from(map.tile_count) {
			let tile = &gs.tiles[map.tile_unchecked(i)];
			if tile.explored & theirs == 0
				|| (own_territory && i32::from(tile.territory()) != other)
			{
				continue;
			}
			if tile.explored & ours == 0 {
				if tile.is_water() {
					value += 1;
					continue;
				}
				value += 4;
				if human {
					let mut explorers = gs.players[1..]
						.iter()
						.filter(|p| player_in_game(gs, p.id) && tile.explored & bit(p.id) != 0);
					if explorers.nth(1).is_none() {
						value += 8;
					}
				}
			} else {
				let truth = tile.overlays(0);
				if tile.overlays(other as u32) == truth && tile.overlays(id as u32) != truth {
					value += 2;
				}
			}
		}
		if value == 0 { 0 } else { (value / 16).max(1) }
	}
}

/// An entry of the game's arrays by tech, building or unit type, which
/// the game's start makes of the scenario's counts; 0 where it has none.
pub(crate) fn game_entry(array: Option<&[i32]>, i: i32) -> i32 {
	array
		.and_then(|a| a.get(i as u32 as usize))
		.copied()
		.unwrap_or(0)
}

#[cfg(test)]
mod tests {
	use super::*;

	/// The war weariness's steps start past 30, 60 and 120.
	#[test]
	fn weariness_steps_at_the_original_thresholds() {
		for (w, step) in [
			(-5, 0),
			(0, 0),
			(30, 0),
			(31, 1),
			(60, 1),
			(61, 2),
			(120, 2),
			(121, 3),
		] {
			assert_eq!(weariness_step(w, 1, 2, 3), step, "weariness {w}");
		}
	}
}
