//! The AI's evaluations of a player (`crate::player`): a government's value
//! and the best government, the government's update when its timer runs out
//! and the turn's revolution and mobilization, a tech's value and the
//! research it suggests, and the value of another player's map. The person's
//! players go through them too where the person asks the advisors.

use civ3_base::x86::{bit, checked_div, divide_error, ftol};

use crate::net::multiplayer::is_multiplayer;
use crate::player::Player;
use crate::source_literals as game_literals;
use crate::state::game::{player_in_game, player_is_human};
use crate::state::{Cx, GameState, find_city, scenario};
use civ3_base::literals::source as base_literals;

civ3_base::literal!(float_0_0001: f32 = f32::from_bits(0x38d1_b717));
civ3_base::literal!(float_1_5_b: f32 = f32::from_bits(0x3fc0_0000));

// The government's kinds of war weariness: none, and high.
const weariness_none: i32 = 0;
const weariness_high: i32 = 2;
// The war weariness above which a government of high weariness is out.
const weariness_too_high: i32 = 90;
// The war weariness toward one player of each of the three levels.
const weary_low: i32 = 30;
const weary_medium: i32 = 60;
const weary_high: i32 = 120;
// The civilizations' trait of short anarchy [guess: religious] (as
// `crate::player::player_government`), and the one that a unit's value asks
// for [guess: militaristic].
const trait_short_anarchy: i32 = 4;
const trait_military: i32 = 0;
// The turns until the next change of government, and the chance of a
// revolution at a turn's start, by its 1 in n.
const government_wait: i32 = 16;
const revolution_chance: i32 = 0x40;
// The tech's flag of mobilization's, and the aggression above which an AI
// mobilizes.
const tech_flag_mobilize: u32 = 0x20;
const mobilize_above: i32 = 0x20;
// The TECH flags that the value reads, by what they add.
const tech_flag_no_era: u32 = 0x20000;
const tech_flag_untradeable: u32 = 0x80000;
// The game's flag of the spaceship's victory [guess], under which the
// spaceship's parts count.
const game_flag_spaceship: u32 = 2;
// The BLDG characteristic of a wonder, and the flags that count more.
const building_wonder: u32 = 4;
const building_flags_extra: u32 = 0x1800;
// The PRTO strategies of offence and defence, and of the naval transport.
const strategy_offence: u32 = 1;
const strategy_defence: u32 = 2;
const strategy_naval_transport: u32 = 0x400;
// The worker jobs: the TFRM records, always 13.
const worker_jobs: i32 = 13;
// The affinity above which the tech's value is half again as much, and
// from which its flag of no era halves it no more.
const affinity_whole: i32 = 100;
const affinity_high: i32 = 90;
// The most players a tech's value is shared among.
const most_researchers: i32 = 4;
// The value's least.
const least_value: i32 = 10;

fn has_trait(gs: &GameState, p: i32, t: i32) -> bool {
	scenario::civilization(gs, gs.players[p as usize].race).has_trait(t) as u8 != 0
}

/// The affinity of two sets of flavours, by the scenario's flavours, which
/// the scenario's load makes (`Scenario::renew_flavors`) before any player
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
	if weariness > weary_high {
		return high;
	}
	if weariness > weary_medium {
		return medium;
	}
	if weariness > weary_low {
		return low;
	}
	0
}

/// A player's count on a landmass (`cities_on_landmass`): 0 for a landmass
/// past the player's array, or a player without it.
pub(crate) fn landmass_count(counts: &Option<Vec<i32>>, landmass: i32) -> i32 {
	counts
		.as_deref()
		.and_then(|c| c.get(landmass as u32 as usize))
		.copied()
		.unwrap_or(0)
}

impl Player {
	/// The value of a government for the AI: its tile penalty and trade
	/// bonus, corruption and police by its cities, less its upkeep of units
	/// and improvements and the war weariness it would suffer, scaled by the
	/// civilization's favourite and shunned governments.
	pub fn government_value(gs: &mut GameState, player: i32, gov: i32) -> i32 {
		let p = player as usize;
		let g = scenario::government(gs, gov);
		let (kind, tile_penalty, trade_bonus, corruption, police) = (
			g.war_weariness,
			g.tile_penalty,
			g.trade_bonus,
			g.corruption,
			g.military_police_limit,
		);
		if kind == weariness_high && Player::war_weariness(gs, player) >= weariness_too_high {
			return i32::MIN;
		}
		let cities = |gs: &GameState, k: i32| gs.players[p].city_count * k;
		let mut v = 0;
		if tile_penalty == 0 {
			v = cities(gs, 8);
		}
		if trade_bonus != 0 {
			v = v + cities(gs, 8);
		}
		match corruption {
			0 => v = v + cities(gs, 12),
			1 => v = v + cities(gs, 8),
			2 => v = v + cities(gs, 4),
			3 => v = v + cities(gs, 2),
			5 => v = v + cities(gs, 4),
			_ => {}
		}
		let count = gs.players[p].city_count;
		let units = Player::units_maintenance(gs, player, gov);
		let improvements = Player::improvements_maintenance(gs, player, gov);
		v = v + police * count - units - improvements;
		if kind != weariness_none {
			let high = kind == weariness_high;
			for q in 1..Player::count as usize {
				if !player_in_game(gs, gs.players[q].id) || gs.players[p].at_war[q] == 0 {
					continue;
				}
				let step = weariness_step(
					gs.players[p].unknown_cb0[q],
					if high { 4 } else { 2 },
					if high { 8 } else { 4 },
					if high { 16 } else { 8 },
				);
				v = v - step * gs.players[p].city_count;
			}
		}
		let civ = scenario::civilization(gs, gs.players[p].race);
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
	pub fn best_government(gs: &mut GameState, player: i32) -> i32 {
		let mut best = -1;
		let mut value = i32::MIN;
		let mut gov = 0;
		while gov < gs.scenario.government_count {
			if gov != gs.scenario.transition_government
				&& Player::has_tech(gs, player, scenario::government(gs, gov).required_tech)
			{
				let v = Player::government_value(gs, player, gov);
				if v > value {
					value = v;
					best = gov;
				}
			}
			gov += 1;
		}
		best
	}

	/// A new government where the timer has run out, then the timer again
	/// (slot 0x20): the civilization's trait is asked twice, the second time
	/// only where the first said no, so its 8 turns never apply.
	pub fn update_government(cx: &mut Cx<'_>, player: i32) {
		let p = player as usize;
		if cx.gs.players[p].government_timer >= 1
			|| cx.gs.players[p].government == cx.gs.scenario.transition_government
		{
			return;
		}
		let best = Player::best_government(cx.gs, player);
		if best == -1 || best == cx.gs.players[p].government {
			return;
		}
		Player::start_revolution(cx, player);
		if has_trait(cx.gs, player, trait_short_anarchy) {
			return;
		}
		let wait = cx.gs.players[p].anarchy_turns;
		cx.gs.players[p].government_timer = (if has_trait(cx.gs, player, trait_short_anarchy) {
			government_wait / 2
		} else {
			government_wait
		}) + wait;
	}

	/// At a turn's start (slot 0x24): the timer counts down, or a draw of 1
	/// in a chance that a golden age doubles, peace and the trait halve and
	/// war weariness divides, calls update_government.
	pub fn consider_revolution(cx: &mut Cx<'_>, player: i32) {
		let p = player as usize;
		if cx.gs.players[p].government_timer > 0 {
			cx.gs.players[p].government_timer -= 1;
			return;
		}
		let kind = scenario::government(cx.gs, cx.gs.players[p].government).war_weariness;
		let mut chance = if cx.gs.game.turn < cx.gs.players[p].golden_age_end {
			revolution_chance * 2
		} else {
			revolution_chance
		};
		if Player::war_count(cx.gs, player, true) == 0 {
			chance /= 2;
		}
		if has_trait(cx.gs, player, trait_short_anarchy) {
			chance /= 2;
		}
		if kind != weariness_none {
			let high = kind == weariness_high;
			for q in 1..Player::count as usize {
				let gs = &*cx.gs;
				if !player_in_game(gs, gs.players[q].id) || gs.players[p].at_war[q] == 0 {
					continue;
				}
				let step = weariness_step(
					gs.players[p].unknown_cb0[q],
					if high { 2 } else { 1 },
					if high { 4 } else { 2 },
					if high { 8 } else { 4 },
				);
				if step != 0 {
					chance /= step;
				}
			}
		} else {
			chance = chance * (Player::war_count(cx.gs, player, false) + 1);
		}
		if chance < 1 {
			chance = 1;
		}
		if cx.gs.game.random.draw(chance as u32) & 0xffff == 0 {
			Player::update_government(cx, player);
		}
	}

	/// Mobilizes (slot 0x28) where it knows the tech for it, outside
	/// anarchy, and the aggression it suffered from the players at war with
	/// it that have cities on its capital's landmass exceeds theirs from it
	/// by more than 32.
	pub fn consider_mobilization(gs: &mut GameState, player: i32) {
		let p = player as usize;
		if gs.players[p].government == gs.scenario.transition_government
			|| gs.players[p].mobilized == 1
		{
			return;
		}
		if !Player::knows_tech_with_flags(gs, player, tech_flag_mobilize) {
			return;
		}
		let Some(capital) = find_city(gs, gs.players[p].capital) else {
			return;
		};
		let map = &gs.scenario.map;
		let (cx, cy) = (gs.cities[capital].x, gs.cities[capital].y);
		let index =
			(((map.width >> 1) * i32::from(cy)) as u32 + (u32::from(cx as u16) >> 1)) & 0xffff;
		let landmass = i32::from(gs.tiles[map.tile(gs, index as i32)].get_landmass());
		let id = gs.players[p].id as u32 as usize;
		let mut lead = 0;
		for q in 1..Player::count as usize {
			if !player_in_game(gs, gs.players[q].id) || gs.players[p].at_war[q] == 0 {
				continue;
			}
			let other = &gs.players[q];
			if landmass_count(&other.cities_on_landmass, landmass) <= 0 {
				continue;
			}
			// An id past the 32 players, which an edited save's LEAD record
			// gives, has suffered no aggression, where the original reads
			// past the other's relations.
			let theirs = other
				.relations
				.get(id)
				.map_or(0, |r| r[Player::aggression as usize]);
			lead = lead + gs.players[p].relations[q][Player::aggression as usize] - theirs;
		}
		if lead <= mobilize_above {
			return;
		}
		gs.players[p].mobilized = 1;
		Player::recompute_gains(gs, player);
	}

	/// A tech's value for the AI (slot 0x54): by its flags, what it leads to
	/// and makes available, scaled by its cost or research, the players who
	/// research or know it, the civilization's flavours and the game's
	/// per-tech masks. `ai` is the AI's own value (its research), else the
	/// trade's; `noise` adds a draw to an AI's own value outside a network
	/// game. The original keeps the value in a local of its frame and three
	/// flags in its bytes.
	pub fn tech_value(gs: &mut GameState, player: i32, tech: i32, ai: bool, noise: bool) -> i32 {
		let p = player as usize;
		let flags = scenario::tech(gs, tech).flags;
		let either = |big: i32, small: i32| if ai { big } else { small };
		let mut v = 40;
		let mut doubled = false;
		let mut spaceship = false;
		let mut no_era = false;
		if flags & 1 != 0 {
			v = either(48, 42);
		}
		if flags & 2 != 0 {
			v = v + 4;
		}
		if flags & 4 != 0 {
			v = v + 2;
		}
		if flags & 8 != 0 {
			v = v + 4;
		}
		if flags & 0x10 != 0 {
			v = v + 1;
			doubled = true;
		}
		if flags & 0x20 != 0 {
			v = v + 1;
			doubled = true;
		}
		if flags & 0x40 != 0 {
			v = v + 1;
		}
		if flags & 0x80 != 0 {
			v = v + 1;
		}
		let mut f = 0x100u32;
		while f <= 0x800 {
			if flags & f != 0 {
				v = v + either(8, 2);
			}
			f <<= 1;
		}
		if flags & 0x1000 != 0 {
			v = v + 2;
		}
		if flags & 0x2000 != 0 {
			v = v + 4;
		}
		if flags & 0x4000 != 0 {
			v = v + 8;
		}
		if flags & 0x8000 != 0 {
			v = v + 2;
		}
		if flags & 0x10000 != 0 {
			v = v + 2;
		}
		if flags & tech_flag_no_era != 0 {
			no_era = true;
		} else {
			v = v + 1;
		}
		if flags & 0x40000 != 0 {
			v = v + 8;
		}
		for j in 0..worker_jobs {
			if scenario::record(&gs.scenario.worker_jobs, j).required_tech == tech {
				v = v + 1;
			}
		}
		for g in 0..gs.scenario.resource_count {
			if scenario::resource(gs, g).required_tech == tech {
				v = v + 0x10;
			}
		}
		// The techs it leads to, and under the spaceship's flag their parts.
		let counts = |gs: &GameState, b: i32| {
			scenario::building(gs, b).characteristics & building_wonder == 0
				|| gs.game.wonder_built(b) == 0
		};
		for t in 0..gs.scenario.tech_count {
			for k in 0..4 {
				if scenario::tech(gs, t).prerequisites[k] != tech {
					continue;
				}
				v = v + 1;
				if gs.game.flags & game_flag_spaceship == 0 {
					continue;
				}
				for b in 0..gs.scenario.building_count {
					let building = scenario::building(gs, b);
					if building.required_tech != t
						|| !counts(gs, b)
						|| building.spaceship_part == -1
					{
						continue;
					}
					v = v + 1;
					spaceship = true;
				}
			}
		}
		// The unit types it makes available to the civilization.
		for i in 0..gs.scenario.unit_type_count {
			let r#type = scenario::unit_type(gs, i);
			if r#type.available_to & bit(gs.players[p].race) == 0 || r#type.required_tech != tech {
				continue;
			}
			v = v + 2;
			let strategies = r#type.ai_strategies;
			if strategies & (strategy_offence | strategy_defence) != 0 {
				v = v + 4;
				no_era = false;
				let mut free = true;
				for r in 0..3 {
					if r#type.required_resources[r] != -1 {
						free = false;
					}
				}
				let mut military = if has_trait(gs, player, trait_military) {
					0x80
				} else {
					0x40
				};
				if free {
					if !ai {
						military = 4;
					}
					v = v + military;
				}
			}
			let owner = &gs.players[p];
			if r#type.ai_strategies & strategy_defence != 0
				&& i32::from(owner.units_in_production[1]) + i32::from(owner.units_by_strategy[1])
					== 0
			{
				v = v + either(0x40, 4);
			}
			if r#type.ai_strategies & strategy_naval_transport != 0
				&& owner.units_by_strategy[10] == 0
			{
				v = v + either(0x20, 4);
			}
		}
		for gov in 0..gs.scenario.government_count {
			if scenario::government(gs, gov).required_tech == tech {
				v = v + 1;
				doubled = true;
			}
		}
		for b in 0..gs.scenario.building_count {
			let building = scenario::building(gs, b);
			if building.required_tech != tech || !counts(gs, b) {
				continue;
			}
			v = v + 2;
			if building.characteristics & building_wonder != 0 {
				v = v + 4;
			}
			if building.flags & building_flags_extra != 0 {
				v = v + either(16, 4);
			}
			if gs.game.flags & game_flag_spaceship != 0 && building.spaceship_part != -1 {
				v = v + 1;
				spaceship = true;
			}
			let theirs = scenario::civilization(gs, gs.players[p].race).flavours;
			let a = affinity(gs, building.flavours, theirs);
			v = v + (a * 100) / 100 - 50;
		}
		for k in 0..gs.scenario.citizen_count {
			if scenario::record(&gs.scenario.citizens, k).required_tech == tech {
				v = v + 2;
			}
		}
		if v > 0 {
			if !ai {
				v = v + Player::tech_cost(gs, player, tech, true);
			} else {
				v = v + checked_div(
					0x100,
					Player::turns_to_research(gs, player, tech, true),
					"Player::tech_value",
				);
				// A network game draws no noise: the original's draw of the
				// network's own noise (the C runtime's rand) follows a test of
				// a network game that the test before it has ruled out.
				if noise && !is_multiplayer(gs) {
					v = v + (gs.game.random.draw(0x20) & 0xffff);
					v = v + (gs.game.random.draw(0x20) & 0xffff);
				}
			}
		}
		if doubled {
			v = v + v;
		}
		if spaceship {
			v = v + v;
		}
		let mut result = v;
		if ai {
			if !player_is_human(gs, gs.players[p].id) {
				let often = scenario::civilization(gs, gs.players[p].race).build_often;
				if game_entry(&gs.game.tech_kinds, tech) as u32 & often != 0 {
					v = (v * 3) / 2;
				}
				// Shared among the players in contact that research it.
				let mut researchers = 0;
				for q in 1..Player::count as usize {
					if player_in_game(gs, gs.players[q].id)
						&& gs.players[p].contact[q] & 1 != 0
						&& gs.players[q].research == tech
					{
						researchers += 1;
					}
				}
				result = v / if researchers < 1 {
					1
				} else if researchers > most_researchers {
					most_researchers
				} else {
					researchers
				};
			}
		} else {
			let mut knowers = 0;
			for q in 1..Player::count as i32 {
				if player_in_game(gs, gs.players[q as usize].id)
					&& gs.players[p].contact[q as usize] & 1 != 0
					&& Player::has_tech(gs, q, tech)
				{
					knowers += 1;
				}
			}
			if knowers < 2 {
				v = v + v;
			}
			if gs.players[p].research == tech {
				let bulbs = gs.players[p].research_bulbs;
				let mut left = 0;
				if Player::tech_cost(gs, player, tech, true) - bulbs >= 0 {
					let now = gs.players[p].research_bulbs;
					left = Player::tech_cost(gs, player, tech, true) - now;
				}
				v = checked_div(
					left * v,
					Player::tech_cost(gs, player, tech, true),
					"Player::tech_value",
				);
			}
			result = (v * 2) / 3;
		}
		// The civilization's flavours: half again as much at the most
		// affinity, else by its square, where the tech has flavours.
		let tech_flavours = scenario::tech(gs, tech).flavours;
		let theirs = scenario::civilization(gs, gs.players[p].race).flavours;
		let a = affinity(gs, tech_flavours, theirs);
		let factor = if a >= affinity_whole {
			f64::from(*game_literals::float_1_5.get())
		} else if tech_flavours == 0 {
			f64::from(*base_literals::float_1.get())
		} else {
			f64::from(a * a) * f64::from(*float_0_0001.get())
		};
		result = ftol((f64::from(gs.flavor_tech_base_portion.get()) + factor) * f64::from(result));
		if a >= affinity_high {
			no_era = false;
		}
		if result > 0 && scenario::tech(gs, tech).flags & tech_flag_untradeable != 0 {
			result = ftol(f64::from(result) * f64::from(*float_1_5_b.get()));
		}
		if no_era {
			result = (result * 2) / 3;
		}
		if result < least_value {
			least_value
		} else {
			result
		}
	}

	/// Of the techs it can research (slot 0x58), the first of the best value
	/// above 0 (tech_value(tech, true, noise)), else the tech count.
	pub fn choose_research(gs: &mut GameState, player: i32, noise: u32) -> i32 {
		let mut best = 0;
		let mut choice = -1;
		let count = gs.scenario.tech_count;
		if count <= 0 {
			return count;
		}
		let mut t = 0;
		while t < gs.scenario.tech_count {
			// The original tests all of eax, which the real function leaves
			// 0 or 1.
			if Player::can_research(gs, player, t) {
				let v = Player::tech_value(gs, player, t, true, noise as u8 != 0);
				if v > best {
					best = v;
					choice = t;
				}
			}
			t += 1;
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
	pub fn map_value(gs: &mut GameState, player: i32, other: i32, own_territory: bool) -> i32 {
		let p = player as usize;
		let map = &gs.scenario.map;
		let count = i32::from(map.tile_count);
		let mut v = 0;
		if count == 0 {
			return 0;
		}
		for i in 0..count {
			let half = map.width >> 1;
			if half == 0 {
				divide_error("Player::map_value");
			}
			let y = (i64::from(i) / i64::from(half)) as i32;
			let x = ((i64::from(i) % i64::from(half)) * 2 + i64::from(y & 1)) as i32;
			let at = || {
				let index = (((map.width >> 1) * y) as u32 + ((x as u32 >> 1) & 0x7fff)) & 0xffff;
				&gs.tiles[map.tile(gs, index as i32)]
			};
			if own_territory {
				let index = ((half * y) as u32 + ((x as u32 >> 1) & 0x7fff)) & 0xffff;
				let t = &gs.tiles[map.tile(gs, index as i32)];
				if u32::from(t.get_territory()) != other as u32 {
					continue;
				}
			}
			if at().explored & bit(gs.players[other as usize].id) == 0 {
				continue;
			}
			if at().explored & bit(gs.players[p].id) == 0 {
				if gs.tiles[map.tile(gs, i)].is_water() != 0 {
					v = v + 1;
					continue;
				}
				if player_is_human(gs, gs.players[p].id) {
					let mut explorers = 0;
					for q in 1..Player::count as usize {
						if player_in_game(gs, gs.players[q].id)
							&& at().explored & bit(gs.players[q].id) != 0
						{
							explorers += 1;
						}
					}
					if explorers < 2 {
						v = v + 8;
					}
				}
				v = v + 4;
				continue;
			}
			let truth = at().get_overlays(0) as i32;
			if at().get_overlays(other as u32) as i32 != truth {
				continue;
			}
			if at().get_overlays(gs.players[p].id as u32) as i32 != truth {
				v = v + 2;
			}
		}
		if v <= 0 {
			return v;
		}
		v /= 16;
		if v < 1 { 1 } else { v }
	}
}

/// An entry of the game's arrays by tech, building or unit type, which
/// the game's start makes of the scenario's counts; 0 where it has none.
pub(crate) fn game_entry(array: &Option<Vec<i32>>, i: i32) -> i32 {
	array
		.as_deref()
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

	/// A landmass or an index past an array, or no array, counts none.
	#[test]
	fn counts_past_the_arrays_are_none() {
		let counts = Some(vec![2, 9]);
		assert_eq!(landmass_count(&counts, 1), 9);
		assert_eq!(landmass_count(&counts, 2), 0);
		assert_eq!(landmass_count(&counts, -1), 0);
		assert_eq!(landmass_count(&None, 0), 0);
		assert_eq!(game_entry(&Some(vec![5]), 0), 5);
		assert_eq!(game_entry(&Some(vec![5]), 1), 0);
	}
}
