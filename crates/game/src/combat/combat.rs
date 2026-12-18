//! Defender selection, battle odds, visibility checks, and battle setup.

use civ3_base::x86::divide_error;

use crate::battle_manager::BattleManager;
use crate::biq::unit_type::UnitPrototype;
use crate::city::city_queries::building_defence_bonus_at;
use crate::game::Game;
use crate::map::map::{city_at, neighbor_offset};
use crate::map::map_queries::river_defence_bonus;
use crate::net::multiplayer::is_multiplayer;
use crate::player::Leader;
use crate::source_literals::PATH_OPPOSITE;
use crate::state::map::tile_at;
use crate::state::units::Stack;
use crate::state::{Cx, GameState, player, scenario};
use crate::unit::{Unit, UnitRef, find_unit};

const BARBARIANS: i32 = 0;
/// The wonder flag of the Great Wall, which doubles the defence against
/// barbarians.
const AGAINST_BARBARIANS: u32 = 4;
const ATTACKED: u32 = 0x04;
/// The debug bits (Game::debug_bits) that a network game clears, and the
/// one that shows everything.
const NETWORK_CLEARED: u32 = 0x0c;
const REVEAL_ALL: u32 = 0x08;
/// The contact bit that shows a player's units to another [guess].
const CONTACT_SEES_UNITS: u32 = 6;
/// The best strength the choice of the weakest defender starts from.
const WEAKEST_START: i32 = 1000;
const MOST_HIT_POINTS: i32 = 9999;

pub(crate) fn class_of(gs: &GameState, unit: UnitRef) -> i32 {
	scenario::unit_type(gs, gs.units[unit].r#type).unit_class
}

fn hit_points_left(gs: &GameState, unit: UnitRef) -> i32 {
	Unit::max_hit_points(gs, unit) - gs.units[unit].damage
}

fn is_water(gs: &GameState, x: i32, y: i32) -> bool {
	gs.tiles[tile_at(gs, x, y)].is_water()
}

/// The bonus of a player's difficulty against barbarians, and the Great
/// Wall's.
fn barbarian_bonus(gs: &GameState, player_slot: i32) -> i32 {
	let level = player(gs, player_slot as u32).difficulty;
	let mut bonus = scenario::difficulty(gs, level).barbarian_attack_bonus;
	if Leader::count_wonders_with_flag(gs, player_slot, AGAINST_BARBARIANS, None) > 0 {
		bonus += 100;
	}
	bonus
}

fn contact(gs: &GameState, player_slot: i32, other: i32) -> u32 {
	player(gs, player_slot as u32).contact[other as usize]
}

/// Whether the debug bits show everything, which a network game clears in
/// the game first, each time the original asks.
fn reveals_all(gs: &mut GameState) -> bool {
	if is_multiplayer(gs) {
		gs.game.debug_bits &= !NETWORK_CLEARED;
	}
	gs.game.debug_bits & REVEAL_ALL != 0
}

/// Whether the screen player is shown the moves of a unit of the class.
fn moves_shown(gs: &GameState, screen: i32, unit: UnitRef) -> bool {
	let enemy = Leader::at_war_with_unit(gs, screen, unit);
	let shown = if enemy != 0 {
		Game::SHOW_ENEMY_MOVES
	} else {
		Game::SHOW_FRIENDLY_MOVES
	};
	Game::preferences_for(gs, class_of(gs, unit)) & shown != 0
}

fn in_contact(gs: &GameState, screen: i32, unit: UnitRef) -> bool {
	contact(gs, screen, gs.units[unit].owner) >> CONTACT_SEES_UNITS & 1 != 0
}

fn has(gs: &GameState, unit: UnitRef, ability: u32) -> bool {
	Unit::has_ability(gs, unit, ability as i32)
}

/// Walks the defenders at (x, y) and picks the best by `prefer`.
fn walk_defenders(
	cx: &mut Cx<'_>,
	x: i32,
	y: i32,
	start: i32,
	skip_zero: bool,
	prefer: fn(&mut GameState, UnitRef, i32, Option<UnitRef>, i32, bool) -> bool,
) -> Option<UnitRef> {
	let mut best = None;
	let map = &cx.gs.scenario.map;
	if x < 0 || x >= map.width || y < 0 || y >= map.height {
		return best;
	}
	let mut s_storage = 0;
	let mut s = Stack {
		next: &mut s_storage,
	};
	let mut slot = s.first(cx.gs, tile_at(cx.gs, x, y));
	let mut best_strength = start;
	while slot != -1 {
		if let Some(unit) = find_unit(&cx.gs.unit_list, slot)
			&& BattleManager::test_defender(cx, unit, x, y)
		{
			let left = Unit::max_hit_points(cx.gs, unit) - cx.gs.units[unit].damage;
			let hit_points = left.clamp(0, MOST_HIT_POINTS);
			let fortified = Unit::fortification_bonus(cx.gs, unit);
			let strength =
				((fortified + 100) * Unit::defence_strength(cx.gs, unit) * hit_points) / 100;
			if !(skip_zero && strength == 0)
				&& prefer(cx.gs, unit, strength, best, best_strength, true)
			{
				best_strength = strength;
				best = Some(unit);
			}
		}
		slot = s.after(cx.gs);
	}
	best
}

/// Sets the retreat flags and starts the battle's display; `begin` adds
/// the network game's guard against an attack on one's own and the
/// camera's pan.
fn set_up(cx: &mut Cx<'_>, begin: bool) {
	let battle_manager = &cx.gs.scenario.battle_manager;
	let a = battle_manager
		.attacker
		.expect("a battle's attacker is set before its set-up");
	let Some(d) = battle_manager.defender else {
		return;
	};
	if begin && is_multiplayer(cx.gs) && cx.gs.units[a].owner == cx.gs.units[d].owner {
		return;
	}
	if begin && cx.gs.units[d].stack_move != 0 {
		Unit::remove_from_stack(cx, d);
	}
	let attacker_may_retreat =
		Unit::max_move_points(cx.gs, a) > cx.gs.scenario.rules.road_movement_rate;
	cx.gs.scenario.battle_manager.attacker_may_retreat = u8::from(attacker_may_retreat);
	let defender_may_retreat =
		Unit::max_move_points(cx.gs, d) > cx.gs.scenario.rules.road_movement_rate;
	let battle_manager = &mut cx.gs.scenario.battle_manager;
	battle_manager.defender_may_retreat = u8::from(defender_may_retreat);
	if battle_manager.attacker_may_retreat != 0 && battle_manager.defender_may_retreat != 0 {
		battle_manager.attacker_may_retreat = 0;
		battle_manager.defender_may_retreat = 0;
	}
	let (defender_x, defender_y) = (battle_manager.defender_x, battle_manager.defender_y);
	if battle_manager.defender_may_retreat != 0
		&& cx.gs.tiles[tile_at(cx.gs, defender_x, defender_y)].has_city()
	{
		cx.gs.scenario.battle_manager.defender_may_retreat = 0;
	}
	let shows = BattleManager::shows_battle(cx, a, d, false);
	cx.gs.scenario.battle_manager.play_animations = u8::from(shows);
	if !shows {
		return;
	}
	cx.ui.show_battle(true);
	cx.gs.units[a].animating_action = 1;
	cx.gs.units[d].animating_action = 1;
	cx.ui.collect_units(cx.gs, cx.es);
	if begin && !is_multiplayer(cx.gs) {
		let battle_manager = &cx.gs.scenario.battle_manager;
		let (x, y) = (battle_manager.defender_x, battle_manager.defender_y);
		cx.ui.show_tile(cx.gs, cx.es, x, y);
	}
	cx.ui.run_animations(cx.gs, cx.es);
}

/// The attacker, its place and the directions of a battle.
fn set_attacker(gs: &mut GameState, unit: UnitRef, direction: i32) {
	let (x, y) = (gs.units[unit].x, gs.units[unit].y);
	let battle_manager = &mut gs.scenario.battle_manager;
	battle_manager.attack_direction = direction;
	battle_manager.defence_direction = PATH_OPPOSITE[direction as u32 as usize];
	battle_manager.attacker_x = x;
	battle_manager.attacker_y = y;
}

/// The defender's place, the neighbour of the attacker in the battle's
/// direction.
fn set_defender_place(gs: &mut GameState, unit: UnitRef, direction: i32) {
	let (direction_slot_storage, dy_storage) = neighbor_offset(direction);
	let (dx, dy) = (direction_slot_storage, dy_storage);
	let (ax, ay) = (gs.units[unit].x, gs.units[unit].y);
	let x = gs.scenario.map.wrap_x(dx + ax);
	let y = gs.scenario.map.wrap_y(ay + dy);
	let battle_manager = &mut gs.scenario.battle_manager;
	battle_manager.defender_x = x;
	battle_manager.defender_y = y;
}

/// An army carries nothing of its own here: its units are in it, not
/// aboard.
fn carried(gs: &mut GameState, unit: UnitRef) -> i32 {
	if has(gs, unit, UnitPrototype::ARMY) {
		0
	} else {
		Unit::current_cargo(gs, unit)
	}
}

fn bombard_strength(gs: &GameState, unit: UnitRef) -> i32 {
	scenario::unit_type(gs, gs.units[unit].r#type).bombard_strength
}

/// The classes of the units a bombard meets, in the order it tries them,
/// by the attacker's type; none for a type of no class it knows.
fn target_classes(gs: &GameState, attacker: UnitRef, x: i32, y: i32) -> Option<[i32; 3]> {
	let prototype = scenario::unit_type(gs, gs.units[attacker].r#type);
	if prototype.ai_strategies & (1 << 5) != 0 || prototype.unit_class == UnitPrototype::SEA {
		Some([1, 2, 0])
	} else if prototype.unit_class == UnitPrototype::LAND {
		Some(if is_water(gs, x, y) {
			[1, -1, -1]
		} else {
			[0, -1, -1]
		})
	} else if prototype.unit_class == UnitPrototype::AIR {
		Some([2, 1, 0])
	} else {
		None
	}
}

impl BattleManager {
	/// Unit comparison helpers for defender/attacker/stealth-target selection.
	pub fn is_best_defensive_unit(
		gs: &mut GameState,
		unit: UnitRef,
		strength: i32,
		best: Option<UnitRef>,
		best_strength: i32,
		positive: bool,
	) -> bool {
		if let Some(b) = best
			&& strength > 0
		{
			let u_king = has(gs, unit, UnitPrototype::KING);
			let best_king = has(gs, b, UnitPrototype::KING);
			if u_king != best_king {
				return best_king;
			}
		}
		if strength > best_strength {
			return true;
		}
		if strength == best_strength && strength == 0 && has(gs, unit, UnitPrototype::KING) {
			return true;
		}
		let counts = if positive {
			best_strength > 0
		} else {
			best_strength >= 0
		};
		if !counts || strength != best_strength {
			return false;
		}
		let Some(best) = best else {
			return true;
		};
		let (u_carried, best_carried) = (carried(gs, unit), carried(gs, best));
		if u_carried != best_carried {
			return u_carried < best_carried;
		}
		let (u_attack, best_attack) = (
			Unit::attack_strength(gs, unit),
			Unit::attack_strength(gs, best),
		);
		if u_attack != best_attack {
			return u_attack < best_attack;
		}
		let (u_bombard, best_bombard) = (bombard_strength(gs, unit), bombard_strength(gs, best));
		if u_bombard != best_bombard {
			return u_bombard < best_bombard;
		}
		Unit::max_hit_points(gs, unit) < Unit::max_hit_points(gs, best)
	}

	/// The original asks the strengths of a tie again before it tests them.
	pub fn is_best_offensive_unit(
		gs: &mut GameState,
		unit: UnitRef,
		strength: i32,
		best: Option<UnitRef>,
		best_strength: i32,
		positive: bool,
	) -> bool {
		if strength > best_strength {
			return true;
		}
		let counts = if positive {
			best_strength > 0
		} else {
			best_strength >= 0
		};
		if !counts || strength != best_strength {
			return false;
		}
		let Some(best) = best else {
			return true;
		};
		if Unit::defence_strength(gs, unit) < Unit::defence_strength(gs, best) {
			return true;
		}
		if Unit::defence_strength(gs, unit) != Unit::defence_strength(gs, best) {
			return false;
		}
		let (u_bombard, best_bombard) = (bombard_strength(gs, unit), bombard_strength(gs, best));
		if u_bombard != best_bombard {
			return u_bombard < best_bombard;
		}
		Unit::max_hit_points(gs, unit) < Unit::max_hit_points(gs, best)
	}

	/// The original asks whether the unit is a king again before its second
	/// test, and the attacks of a tie again.
	pub fn is_worst_defensive_unit(
		gs: &mut GameState,
		unit: UnitRef,
		strength: i32,
		best: Option<UnitRef>,
		best_strength: i32,
		positive: bool,
	) -> bool {
		if let Some(b) = best
			&& strength > 0
		{
			if has(gs, unit, UnitPrototype::KING) && !has(gs, b, UnitPrototype::KING) {
				return true;
			}
			if !has(gs, unit, UnitPrototype::KING) && has(gs, b, UnitPrototype::KING) {
				return false;
			}
		}
		if strength < best_strength {
			return true;
		}
		if strength == best_strength && strength == 0 && has(gs, unit, UnitPrototype::KING) {
			return true;
		}
		let counts = if positive {
			best_strength > 0
		} else {
			best_strength >= 0
		};
		if !counts || strength != best_strength {
			return false;
		}
		let Some(best) = best else {
			return true;
		};
		let (u_carried, best_carried) = (carried(gs, unit), carried(gs, best));
		if u_carried != best_carried {
			return u_carried > best_carried;
		}
		if Unit::attack_strength(gs, unit) > Unit::attack_strength(gs, best) {
			return true;
		}
		if Unit::attack_strength(gs, unit) != Unit::attack_strength(gs, best) {
			return false;
		}
		let (u_bombard, best_bombard) = (bombard_strength(gs, unit), bombard_strength(gs, best));
		if u_bombard != best_bombard {
			return u_bombard > best_bombard;
		}
		Unit::max_hit_points(gs, unit) > Unit::max_hit_points(gs, best)
	}

	/// Defender's per-round win chance out of 1024 (clamped to 1..1023).
	pub fn defender_ratio(
		gs: &mut GameState,
		attacker: UnitRef,
		defender: UnitRef,
		bombarding: bool,
		ignore_bonuses: bool,
	) -> i32 {
		let attack = if bombarding {
			bombard_strength(gs, attacker)
		} else {
			Unit::attack_strength(gs, attacker)
		};
		let defence = Unit::defence_strength(gs, defender);
		let (x, y) = (gs.units[defender].x, gs.units[defender].y);
		let mut defence_bonus = 0;
		if !ignore_bonuses {
			let owner = if bombarding {
				-1
			} else {
				gs.units[defender].owner
			};
			let (from_x, from_y) = if bombarding {
				(-1, -1)
			} else {
				(gs.units[attacker].x, gs.units[attacker].y)
			};
			let river = river_defence_bonus(gs, from_x, from_y, x, y);
			defence_bonus = river + building_defence_bonus_at(gs, x, y, owner);
			let mut fortified = 0;
			if let Some(army) = Unit::containing_army(gs, defender) {
				fortified = Unit::fortification_bonus(gs, army);
			} else if class_of(gs, defender) == UnitPrototype::LAND
				&& !is_water(gs, x, y)
				&& gs.units[defender].orders == Unit::FORTIFIED
				&& Unit::moves_left(gs, defender) > 0
			{
				fortified = gs.scenario.rules.fortification_defence_bonus;
			}
			defence_bonus += fortified;
		}
		if gs.units[attacker].owner == BARBARIANS {
			defence_bonus += barbarian_bonus(gs, gs.units[defender].owner);
		}

		let seen_by = gs.units[attacker].owner as u32;
		let there = tile_at(gs, x, y);
		let mut attack_bonus = if seen_by < 32 && gs.tiles[there].radar_cover >> seen_by & 1 != 0 {
			25
		} else {
			0
		};
		if gs.units[defender].owner == BARBARIANS {
			attack_bonus += barbarian_bonus(gs, gs.units[attacker].owner);
		}
		if has(gs, attacker, UnitPrototype::AMPHIBIOUS)
			&& Unit::attack_strength(gs, attacker) > 0
			&& (gs.units[attacker].status & ATTACKED == 0
				|| has(gs, attacker, UnitPrototype::BLITZ))
		{
			let (from_x, from_y) = (gs.units[attacker].x, gs.units[attacker].y);
			if class_of(gs, attacker) == UnitPrototype::LAND
				&& !is_water(gs, x, y)
				&& is_water(gs, from_x, from_y)
			{
				attack_bonus += 25;
			}
		}

		let attacker_total = attack + Unit::army_bonus(gs, attacker, false);
		let defender_total = Unit::army_bonus(gs, defender, true) + defence;
		let defender_part = defender_total * (defence_bonus + 100);
		let total = (attack_bonus + 100) * attacker_total + defender_part;
		let scaled = ((defender_part as u32) << 10) as i32;
		if total == 0 || (scaled == i32::MIN && total == -1) {
			divide_error("BattleManager::defender_ratio");
		}
		let chance = scaled / total;
		chance.clamp(1, 0x3ff)
	}

	pub fn test_defender(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) -> bool {
		if Unit::containing_army(cx.gs, unit).is_some() {
			return false;
		}
		let unit_class = class_of(cx.gs, unit);
		if unit_class != UnitPrototype::SEA && is_water(cx.gs, x, y) {
			return false;
		}
		if unit_class == UnitPrototype::SEA && !is_water(cx.gs, x, y) {
			return false;
		}
		if unit_class == UnitPrototype::AIR {
			return false;
		}
		// The rest of the fortification bonus of the odds, whose result the
		// original drops: the moves left of a fortified land unit, which ask
		// the civilization's traits through its vtable.
		let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		if unit_class == UnitPrototype::LAND
			&& !is_water(cx.gs, ux, uy)
			&& cx.gs.units[unit].orders == Unit::FORTIFIED
		{
			Unit::moves_left(cx.gs, unit);
		}
		if Unit::defence_strength(cx.gs, unit) != 0 && hit_points_left(cx.gs, unit) <= 0 {
			let id = cx.gs.units[unit].id;
			cx.ui.send_kill_unit(cx.gs, cx.es, id, 0, 0, 0, 0, 0);
			return false;
		}
		true
	}

	pub fn best_defensive_shot_artillery(
		gs: &mut GameState,
		attacker: UnitRef,
		defender: UnitRef,
	) -> Option<UnitRef> {
		if Unit::defence_strength(gs, attacker) <= 0 {
			return None;
		}
		let unit_class = class_of(gs, attacker);
		if (unit_class == UnitPrototype::LAND || unit_class == UnitPrototype::SEA)
			&& hit_points_left(gs, attacker) <= 1
		{
			return None;
		}
		let (x, y) = (gs.units[defender].x, gs.units[defender].y);
		let mut s_storage = 0;
		let mut s = Stack {
			next: &mut s_storage,
		};
		let mut slot = if gs.scenario.map.in_bounds(x, y) {
			s.first(gs, tile_at(gs, x, y))
		} else {
			-1
		};
		let mut best = None;
		let mut strongest = 0;
		while slot != -1 {
			if let Some(unit) = find_unit(&gs.unit_list, slot)
				&& unit != defender
				&& Unit::containing_army(gs, unit) != Some(defender)
			{
				let prototype = scenario::unit_type(gs, gs.units[unit].r#type);
				let (class, strength) = (prototype.unit_class, prototype.bombard_strength);
				if class == unit_class
					&& strength > 0
					&& !(Unit::has_ability(gs, unit, UnitPrototype::CRUISE_MISSILE as i32)
						|| gs.units[unit].status & Unit::DEFENSIVE_BOMBARD_USED != 0)
					&& strength > strongest
				{
					strongest = strength;
					best = Some(unit);
				}
			}
			slot = s.after(gs);
		}
		best
	}

	pub fn shows_battle(
		cx: &mut Cx<'_>,
		attacker: UnitRef,
		defender: UnitRef,
		always: bool,
	) -> bool {
		shows_battle_of(cx, Some(attacker), Some(defender), always)
	}

	/// Defender selection and battle execution.
	pub fn best_defender(cx: &mut Cx<'_>, x: i32, y: i32) -> Option<UnitRef> {
		walk_defenders(cx, x, y, 0, false, BattleManager::is_best_defensive_unit)
	}

	pub fn best_artillery_defender(
		gs: &mut GameState,
		attacker: UnitRef,
		x: i32,
		y: i32,
		observer: i32,
		lethal_land: bool,
		lethal_sea: bool,
	) -> Option<UnitRef> {
		let city = city_at(gs, x, y);
		let classes = target_classes(gs, attacker, x, y)?;
		let mut stack_storage = 0;
		let mut stack = Stack {
			next: &mut stack_storage,
		};
		for unit_class in classes {
			if unit_class == -1 {
				return None;
			}
			let mut best = None;
			let mut best_strength = 0;
			let mut slot = if gs.scenario.map.in_bounds(x, y) {
				stack.first(gs, tile_at(gs, x, y))
			} else {
				-1
			};
			while slot != -1 {
				if let Some(unit) = find_unit(&gs.unit_list, slot)
					&& Unit::containing_army(gs, unit).is_none()
					&& Unit::defence_strength(gs, unit) > 0
				{
					let kind = class_of(gs, unit);
					let hp =
						(Unit::max_hit_points(gs, unit) - gs.units[unit].damage).clamp(0, 9999);
					let spared = (kind == UnitPrototype::LAND && !lethal_land && hp < 2)
						|| (kind == UnitPrototype::SEA && !lethal_sea && hp < 2);
					let water = is_water(gs, x, y);
					if !spared
						&& Unit::is_visible_to(gs, unit, observer, 1)
						&& kind == unit_class
						&& !((kind != UnitPrototype::SEA && water)
							|| (kind == UnitPrototype::SEA && !water && city.is_none())
							|| (kind == UnitPrototype::AIR && city.is_none()))
					{
						let mut fortified = 0;
						let (ux, uy) = (gs.units[unit].x, gs.units[unit].y);
						if let Some(army_unit) = Unit::containing_army(gs, unit) {
							fortified = Unit::fortification_bonus(gs, army_unit);
						} else if kind == UnitPrototype::LAND
							&& !is_water(gs, ux, uy)
							&& gs.units[unit].orders == Unit::FORTIFIED
							&& Unit::moves_left(gs, unit) > 0
						{
							fortified = gs.scenario.rules.fortification_defence_bonus;
						}
						let strength =
							(Unit::defence_strength(gs, unit) * (fortified + 100) * hp) / 100;
						if BattleManager::is_best_defensive_unit(
							gs,
							unit,
							strength,
							best,
							best_strength,
							true,
						) {
							best = Some(unit);
							best_strength = strength;
						}
					}
				}
				slot = stack.after(gs);
			}
			if best.is_some() {
				return best;
			}
		}
		None
	}

	/// 0x004a36ca
	pub fn num_enemies(gs: &mut GameState, attacker: UnitRef, x: i32, y: i32) -> i32 {
		let mut stack_storage = 0;
		let city = city_at(gs, x, y);
		let owner = gs.units[attacker].owner;
		let Some(classes) = target_classes(gs, attacker, x, y) else {
			return 0;
		};
		let mut stack = Stack {
			next: &mut stack_storage,
		};
		let mut count = 0;
		for unit_class in classes {
			if unit_class == -1 {
				break;
			}
			*stack.next = 0;
			let mut slot = if gs.scenario.map.in_bounds(x, y) {
				stack.first(gs, tile_at(gs, x, y))
			} else {
				-1
			};
			while slot != -1 {
				if let Some(unit) = find_unit(&gs.unit_list, slot)
					&& Unit::containing_army(gs, unit).is_none()
					&& Unit::defence_strength(gs, unit) > 0
				{
					let kind = class_of(gs, unit);
					let spared = (kind == UnitPrototype::LAND || kind == UnitPrototype::SEA)
						&& (Unit::max_hit_points(gs, unit) - gs.units[unit].damage).clamp(0, 9999)
							< 2;
					let water = is_water(gs, x, y);
					if !spared
						&& Unit::is_visible_to(gs, unit, owner, 1)
						&& kind == unit_class
						&& !((kind != UnitPrototype::SEA && water)
							|| (kind == UnitPrototype::SEA && !water && city.is_none())
							|| (kind == UnitPrototype::AIR && city.is_none()))
					{
						count += 1;
					}
				}
				slot = stack.after(gs);
			}
		}
		count
	}

	pub fn worst_defender(cx: &mut Cx<'_>, x: i32, y: i32) -> Option<UnitRef> {
		walk_defenders(
			cx,
			x,
			y,
			WEAKEST_START,
			true,
			BattleManager::is_worst_defensive_unit,
		)
	}

	pub fn initialize_battle(
		cx: &mut Cx<'_>,
		attacker: UnitRef,
		direction: i32,
		candidate: Option<UnitRef>,
	) {
		set_attacker(cx.gs, attacker, direction);
		set_defender_place(cx.gs, attacker, direction);
		cx.gs.scenario.battle_manager.attacker = Some(attacker);
		let (x, y) = (
			cx.gs.scenario.battle_manager.defender_x,
			cx.gs.scenario.battle_manager.defender_y,
		);
		let defender = if let Some(c) = candidate
			&& BattleManager::test_defender(cx, c, x, y)
		{
			Some(c)
		} else if scenario::unit_type(cx.gs, cx.gs.units[attacker].r#type).actions[1]
			& UnitPrototype::STEALTH_ATTACK_ACTION
			!= 0
			&& is_multiplayer(cx.gs)
		{
			BattleManager::worst_defender(cx, x, y)
		} else {
			BattleManager::best_defender(cx, x, y)
		};
		cx.gs.scenario.battle_manager.defender = defender;
		set_up(cx, true);
	}

	pub fn initialize_battle_mp(
		cx: &mut Cx<'_>,
		attacker: UnitRef,
		defender: UnitRef,
		direction: i32,
	) {
		set_attacker(cx.gs, attacker, direction);
		set_defender_place(cx.gs, attacker, direction);
		let battle_manager = &mut cx.gs.scenario.battle_manager;
		battle_manager.attacker = Some(attacker);
		battle_manager.defender = Some(defender);
		set_up(cx, false);
	}
}

/// shows_battle of an attacker or a defender that may be none, as the
/// original's tests of its preferences allow where `always` spares the
/// test of what the screen player sees.
pub(crate) fn shows_battle_of(
	cx: &mut Cx<'_>,
	attacker: Option<UnitRef>,
	defender: Option<UnitRef>,
	always: bool,
) -> bool {
	let screen = cx.ui.screen_player();
	if !always {
		let attacker = attacker.expect("a battle's attacker where its sight is asked");
		let defender = defender.expect("a battle's defender where its sight is asked");
		if !seen(cx.gs, screen, attacker, defender) {
			return false;
		}
	}
	let mut shown = true;
	if let Some(a) = attacker
		&& Game::preferences_for(cx.gs, class_of(cx.gs, a)) & Game::ANIMATE_BATTLES == 0
	{
		shown = false;
	}
	if let Some(d) = defender
		&& Game::preferences_for(cx.gs, class_of(cx.gs, d)) & Game::ANIMATE_BATTLES == 0
	{
		return false;
	}
	shown
}

/// Whether the screen player sees the battle of the two.
fn seen(gs: &mut GameState, screen: i32, attacker: UnitRef, defender: UnitRef) -> bool {
	if gs.units[attacker].owner == screen || gs.units[defender].owner == screen || reveals_all(gs) {
		return true;
	}
	if moves_shown(gs, screen, attacker) {
		let (ax, ay) = (gs.units[attacker].x, gs.units[attacker].y);
		if reveals_all(gs)
			|| Leader::sees_tile(gs, screen, ax, ay)
			|| in_contact(gs, screen, attacker)
		{
			return true;
		}
	}
	if !moves_shown(gs, screen, defender) {
		return false;
	}
	if reveals_all(gs) {
		return true;
	}
	let t = &gs.tiles[tile_at(gs, gs.units[defender].x, gs.units[defender].y)];
	let sight = t.visible[0] | t.visible[1] | t.visible[2] | t.visible_by_recon;
	let id = player(gs, screen as u32).id as u32;
	sight & 1 << (id & 31) != 0 || in_contact(gs, screen, defender)
}
