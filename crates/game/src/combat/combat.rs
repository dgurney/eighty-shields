//! Defender selection, battle odds, visibility checks, and battle setup.

use civ3_base::x86::divide_error;

use crate::biq::unit_type::UnitType;
use crate::city::city_queries::building_defence_bonus_at;
use crate::fighter::Fighter;
use crate::game::Game;
use crate::map::map::{city_at, neighbor_offset};
use crate::map::map_queries::river_defence_bonus;
use crate::net::multiplayer::is_multiplayer;
use crate::player::Player;
use crate::source_literals::path_opposite;
use crate::state::map::tile_at;
use crate::state::units::Stack;
use crate::state::{Cx, GameState, player, scenario};
use crate::unit::{Unit, UnitRef, find_unit};

const barbarians: i32 = 0;
/// The wonder flag of the Great Wall, which doubles the defence against
/// barbarians.
const against_barbarians: u32 = 4;
/// The unit's status bits: its attack this turn, and one that keeps a
/// bombarder from the defensive bombard [what: not known].
const attacked: u32 = 0x04;
const status_40: u32 = 0x40;
/// The game's preferences: the battles of a unit class shown, and those of
/// the moves of the other players' units, friends' and enemies'.
const show_battles: u32 = 0x400;
const show_friendly_moves: u32 = 0x800000;
const show_enemy_moves: u32 = 0x1000000;
/// The debug bits (Game::debug_bits) that a network game clears, and the
/// one that shows everything.
const network_cleared: u32 = 0x0c;
const reveal_all: u32 = 0x08;
/// The contact bit that shows a player's units to another [guess].
const contact_sees_units: u32 = 6;
/// The special action of a stealth attack (UnitType::actions[1], C3X's
/// UCV_Stealth_Attack), which picks the weakest defender in a network game.
const stealth_attack: u32 = 0x10010000;
/// The best strength the choice of the weakest defender starts from.
const weakest_start: i32 = 1000;
const most_hit_points: i32 = 9999;

pub(crate) fn class_of(gs: &GameState, u: UnitRef) -> i32 {
	scenario::unit_type(gs, gs.units[u].r#type).unit_class
}

fn hit_points_left(gs: &GameState, u: UnitRef) -> i32 {
	Unit::max_hit_points(gs, u) - gs.units[u].damage
}

fn is_water(gs: &GameState, x: i32, y: i32) -> bool {
	gs.tiles[tile_at(gs, x, y)].is_water() != 0
}

/// The bonus of a player's difficulty against barbarians, and the Great
/// Wall's.
fn barbarian_bonus(gs: &GameState, p: i32) -> i32 {
	let level = player(gs, p as u32).difficulty;
	let mut bonus = scenario::difficulty(gs, level).barbarian_attack_bonus;
	if Player::count_wonders_with_flag(gs, p, against_barbarians, None) > 0 {
		bonus += 100;
	}
	bonus
}

fn contact(gs: &GameState, p: i32, other: i32) -> u32 {
	player(gs, p as u32).contact[other as usize]
}

/// Whether the debug bits show everything, which a network game clears in
/// the game first, each time the original asks.
fn reveals_all(gs: &mut GameState) -> bool {
	if is_multiplayer(gs) {
		gs.game.debug_bits &= !network_cleared;
	}
	gs.game.debug_bits & reveal_all != 0
}

/// Whether the screen player is shown the moves of a unit of the class.
fn moves_shown(gs: &GameState, screen: i32, u: UnitRef) -> bool {
	let enemy = Player::is_enemy_unit(gs, screen, u);
	let shown = if enemy != 0 {
		show_enemy_moves
	} else {
		show_friendly_moves
	};
	Game::preferences_for(gs, class_of(gs, u)) & shown != 0
}

fn in_contact(gs: &GameState, screen: i32, u: UnitRef) -> bool {
	contact(gs, screen, gs.units[u].owner) >> contact_sees_units & 1 != 0
}

fn has(gs: &GameState, u: UnitRef, ability: u32) -> bool {
	Unit::has_ability(gs, u, ability as i32)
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
		if let Some(u) = find_unit(&cx.gs.unit_list, slot)
			&& Fighter::can_defend(cx, u, x, y)
		{
			let left = Unit::max_hit_points(cx.gs, u) - cx.gs.units[u].damage;
			let hit_points = left.clamp(0, most_hit_points);
			let fortified = Unit::fortification_bonus(cx.gs, u);
			let strength =
				((fortified + 100) * Unit::defence_strength(cx.gs, u) * hit_points) / 100;
			if !(skip_zero && strength == 0)
				&& prefer(cx.gs, u, strength, best, best_strength, true)
			{
				best_strength = strength;
				best = Some(u);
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
	let f = &cx.gs.scenario.fighter;
	let a = f
		.attacker
		.expect("a battle's attacker is set before its set-up");
	let Some(d) = f.defender else {
		return;
	};
	if begin && is_multiplayer(cx.gs) && cx.gs.units[a].owner == cx.gs.units[d].owner {
		return;
	}
	if begin && cx.gs.units[d].group_move != 0 {
		Unit::leave_group(cx, d);
	}
	let attacker_may_retreat =
		Unit::max_move_points(cx.gs, a) > cx.gs.scenario.rules.road_movement_rate;
	cx.gs.scenario.fighter.attacker_may_retreat = u8::from(attacker_may_retreat);
	let defender_may_retreat =
		Unit::max_move_points(cx.gs, d) > cx.gs.scenario.rules.road_movement_rate;
	let f = &mut cx.gs.scenario.fighter;
	f.defender_may_retreat = u8::from(defender_may_retreat);
	if f.attacker_may_retreat != 0 && f.defender_may_retreat != 0 {
		f.attacker_may_retreat = 0;
		f.defender_may_retreat = 0;
	}
	let (defender_x, defender_y) = (f.defender_x, f.defender_y);
	if f.defender_may_retreat != 0 && cx.gs.tiles[tile_at(cx.gs, defender_x, defender_y)].has_city()
	{
		cx.gs.scenario.fighter.defender_may_retreat = 0;
	}
	let shows = Fighter::shows_battle(cx, a, d, false);
	cx.gs.scenario.fighter.play_animations = u8::from(shows);
	if !shows {
		return;
	}
	cx.ui.show_battle(true);
	cx.gs.units[a].unknown_1dc = 1;
	cx.gs.units[d].unknown_1dc = 1;
	cx.ui.collect_units(cx.gs, cx.es);
	if begin && !is_multiplayer(cx.gs) {
		let f = &cx.gs.scenario.fighter;
		let (x, y) = (f.defender_x, f.defender_y);
		cx.ui.show_tile(cx.gs, cx.es, x, y);
	}
	cx.ui.run_animations(cx.gs, cx.es);
}

/// The attacker, its place and the directions of a battle.
fn set_attacker(gs: &mut GameState, a: UnitRef, direction: i32) {
	let (x, y) = (gs.units[a].x, gs.units[a].y);
	let f = &mut gs.scenario.fighter;
	f.attack_direction = direction;
	f.defence_direction = path_opposite.get()[direction as u32 as usize];
	f.attacker_x = x;
	f.attacker_y = y;
}

/// The defender's place, the neighbour of the attacker in the battle's
/// direction.
fn set_defender_place(gs: &mut GameState, a: UnitRef, direction: i32) {
	let mut dy_storage = 0;
	let mut direction_slot_storage = direction;
	neighbor_offset(direction, &mut direction_slot_storage, &mut dy_storage);
	let (dx, dy) = (direction_slot_storage, dy_storage);
	let (ax, ay) = (gs.units[a].x, gs.units[a].y);
	let x = gs.scenario.map.wrap_x(dx + ax);
	let y = gs.scenario.map.wrap_y(ay + dy);
	let f = &mut gs.scenario.fighter;
	f.defender_x = x;
	f.defender_y = y;
}

/// An army carries nothing of its own here: its units are in it, not
/// aboard.
fn carried(gs: &mut GameState, u: UnitRef) -> i32 {
	if has(gs, u, UnitType::army) {
		0
	} else {
		Unit::carried_count(gs, u)
	}
}

fn bombard_strength(gs: &GameState, u: UnitRef) -> i32 {
	scenario::unit_type(gs, gs.units[u].r#type).bombard_strength
}

/// The classes of the units a bombard meets, in the order it tries them,
/// by the attacker's type; none for a type of no class it knows.
fn target_classes(gs: &GameState, attacker: UnitRef, x: i32, y: i32) -> Option<[i32; 3]> {
	let t = scenario::unit_type(gs, gs.units[attacker].r#type);
	if t.ai_strategies & (1 << 5) != 0 || t.unit_class == UnitType::sea {
		Some([1, 2, 0])
	} else if t.unit_class == UnitType::land {
		Some(if is_water(gs, x, y) {
			[1, -1, -1]
		} else {
			[0, -1, -1]
		})
	} else if t.unit_class == UnitType::air {
		Some([2, 1, 0])
	} else {
		None
	}
}

impl Fighter {
	/// Unit comparison helpers for defender/attacker/stealth-target selection.
	pub fn prefer_defender(
		gs: &mut GameState,
		u: UnitRef,
		strength: i32,
		best: Option<UnitRef>,
		best_strength: i32,
		positive: bool,
	) -> bool {
		if let Some(b) = best
			&& strength > 0
		{
			let u_king = has(gs, u, UnitType::king);
			let best_king = has(gs, b, UnitType::king);
			if u_king != best_king {
				return best_king;
			}
		}
		if strength > best_strength {
			return true;
		}
		if strength == best_strength && strength == 0 && has(gs, u, UnitType::king) {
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
		let (u_carried, best_carried) = (carried(gs, u), carried(gs, best));
		if u_carried != best_carried {
			return u_carried < best_carried;
		}
		let (u_attack, best_attack) = (
			Unit::attack_strength(gs, u),
			Unit::attack_strength(gs, best),
		);
		if u_attack != best_attack {
			return u_attack < best_attack;
		}
		let (u_bombard, best_bombard) = (bombard_strength(gs, u), bombard_strength(gs, best));
		if u_bombard != best_bombard {
			return u_bombard < best_bombard;
		}
		Unit::max_hit_points(gs, u) < Unit::max_hit_points(gs, best)
	}

	/// The original asks the strengths of a tie again before it tests them.
	pub fn prefer_attacker(
		gs: &mut GameState,
		u: UnitRef,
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
		if Unit::defence_strength(gs, u) < Unit::defence_strength(gs, best) {
			return true;
		}
		if Unit::defence_strength(gs, u) != Unit::defence_strength(gs, best) {
			return false;
		}
		let (u_bombard, best_bombard) = (bombard_strength(gs, u), bombard_strength(gs, best));
		if u_bombard != best_bombard {
			return u_bombard < best_bombard;
		}
		Unit::max_hit_points(gs, u) < Unit::max_hit_points(gs, best)
	}

	/// The original asks whether the unit is a king again before its second
	/// test, and the attacks of a tie again.
	pub fn prefer_weaker_defender(
		gs: &mut GameState,
		u: UnitRef,
		strength: i32,
		best: Option<UnitRef>,
		best_strength: i32,
		positive: bool,
	) -> bool {
		if let Some(b) = best
			&& strength > 0
		{
			if has(gs, u, UnitType::king) && !has(gs, b, UnitType::king) {
				return true;
			}
			if !has(gs, u, UnitType::king) && has(gs, b, UnitType::king) {
				return false;
			}
		}
		if strength < best_strength {
			return true;
		}
		if strength == best_strength && strength == 0 && has(gs, u, UnitType::king) {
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
		let (u_carried, best_carried) = (carried(gs, u), carried(gs, best));
		if u_carried != best_carried {
			return u_carried > best_carried;
		}
		if Unit::attack_strength(gs, u) > Unit::attack_strength(gs, best) {
			return true;
		}
		if Unit::attack_strength(gs, u) != Unit::attack_strength(gs, best) {
			return false;
		}
		let (u_bombard, best_bombard) = (bombard_strength(gs, u), bombard_strength(gs, best));
		if u_bombard != best_bombard {
			return u_bombard > best_bombard;
		}
		Unit::max_hit_points(gs, u) > Unit::max_hit_points(gs, best)
	}

	/// Defender's per-round win chance out of 1024 (clamped to 1..1023).
	pub fn odds(
		gs: &mut GameState,
		attacker: UnitRef,
		defender: UnitRef,
		bombarding: bool,
		ignore_bonuses: bool,
	) -> i32 {
		Fighter::odds_of(gs, attacker, defender, bombarding, ignore_bonuses)
			.unwrap_or_else(|| divide_error("Fighter::odds"))
	}

	/// The odds, or none where the original's division faults: where
	/// neither side has strength, or its quotient overflows.
	pub fn odds_of(
		gs: &mut GameState,
		attacker: UnitRef,
		defender: UnitRef,
		bombarding: bool,
		ignore_bonuses: bool,
	) -> Option<i32> {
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
			} else if class_of(gs, defender) == UnitType::land
				&& !is_water(gs, x, y)
				&& gs.units[defender].state == Unit::fortified
				&& Unit::moves_left(gs, defender) > 0
			{
				fortified = gs.scenario.rules.fortification_defence_bonus;
			}
			defence_bonus += fortified;
		}
		if gs.units[attacker].owner == barbarians {
			defence_bonus += barbarian_bonus(gs, gs.units[defender].owner);
		}

		let seen_by = gs.units[attacker].owner as u32;
		let there = tile_at(gs, x, y);
		let mut attack_bonus = if seen_by < 32 && gs.tiles[there].radar_cover >> seen_by & 1 != 0 {
			25
		} else {
			0
		};
		if gs.units[defender].owner == barbarians {
			attack_bonus += barbarian_bonus(gs, gs.units[attacker].owner);
		}
		if has(gs, attacker, UnitType::amphibious)
			&& Unit::attack_strength(gs, attacker) > 0
			&& (gs.units[attacker].status & attacked == 0 || has(gs, attacker, UnitType::blitz))
		{
			let (from_x, from_y) = (gs.units[attacker].x, gs.units[attacker].y);
			if class_of(gs, attacker) == UnitType::land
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
			return None;
		}
		let chance = scaled / total;
		Some(chance.clamp(1, 0x3ff))
	}

	pub fn can_defend(cx: &mut Cx<'_>, u: UnitRef, x: i32, y: i32) -> bool {
		if Unit::containing_army(cx.gs, u).is_some() {
			return false;
		}
		let unit_class = class_of(cx.gs, u);
		if unit_class != UnitType::sea && is_water(cx.gs, x, y) {
			return false;
		}
		if unit_class == UnitType::sea && !is_water(cx.gs, x, y) {
			return false;
		}
		if unit_class == UnitType::air {
			return false;
		}
		// The rest of the fortification bonus of the odds, whose result the
		// original drops: the moves left of a fortified land unit, which ask
		// the civilization's traits through its vtable.
		let (ux, uy) = (cx.gs.units[u].x, cx.gs.units[u].y);
		if unit_class == UnitType::land
			&& !is_water(cx.gs, ux, uy)
			&& cx.gs.units[u].state == Unit::fortified
		{
			Unit::moves_left(cx.gs, u);
		}
		if Unit::defence_strength(cx.gs, u) != 0 && hit_points_left(cx.gs, u) <= 0 {
			let id = cx.gs.units[u].id;
			cx.ui.despawn(cx.gs, cx.es, id, 0, 0, 0, 0, 0);
			return false;
		}
		true
	}

	pub fn defensive_bombarder(
		gs: &mut GameState,
		attacker: UnitRef,
		defender: UnitRef,
	) -> Option<UnitRef> {
		if Unit::defence_strength(gs, attacker) <= 0 {
			return None;
		}
		let unit_class = class_of(gs, attacker);
		if (unit_class == UnitType::land || unit_class == UnitType::sea)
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
			if let Some(u) = find_unit(&gs.unit_list, slot)
				&& u != defender
				&& Unit::containing_army(gs, u) != Some(defender)
			{
				let t = scenario::unit_type(gs, gs.units[u].r#type);
				let (class, strength) = (t.unit_class, t.bombard_strength);
				if class == unit_class
					&& strength > 0 && !(Unit::has_ability(gs, u, UnitType::cruise_missile as i32)
					|| gs.units[u].status & status_40 != 0)
					&& strength > strongest
				{
					strongest = strength;
					best = Some(u);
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
	pub fn choose_defender(cx: &mut Cx<'_>, x: i32, y: i32) -> Option<UnitRef> {
		walk_defenders(cx, x, y, 0, false, Fighter::prefer_defender)
	}

	pub fn bombard_defender(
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
				if let Some(u) = find_unit(&gs.unit_list, slot)
					&& Unit::containing_army(gs, u).is_none()
					&& Unit::defence_strength(gs, u) > 0
				{
					let kind = class_of(gs, u);
					let hp = (Unit::max_hit_points(gs, u) - gs.units[u].damage).clamp(0, 9999);
					let spared = (kind == UnitType::land && !lethal_land && hp < 2)
						|| (kind == UnitType::sea && !lethal_sea && hp < 2);
					let water = is_water(gs, x, y);
					if !spared
						&& Unit::is_visible_to(gs, u, observer, 1)
						&& kind == unit_class
						&& !((kind != UnitType::sea && water)
							|| (kind == UnitType::sea && !water && city.is_none())
							|| (kind == UnitType::air && city.is_none()))
					{
						let mut fortified = 0;
						let (ux, uy) = (gs.units[u].x, gs.units[u].y);
						if let Some(army_unit) = Unit::containing_army(gs, u) {
							fortified = Unit::fortification_bonus(gs, army_unit);
						} else if kind == UnitType::land
							&& !is_water(gs, ux, uy)
							&& gs.units[u].state == Unit::fortified
							&& Unit::moves_left(gs, u) > 0
						{
							fortified = gs.scenario.rules.fortification_defence_bonus;
						}
						let strength =
							(Unit::defence_strength(gs, u) * (fortified + 100) * hp) / 100;
						if Fighter::prefer_defender(gs, u, strength, best, best_strength, true) {
							best = Some(u);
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
	pub fn air_bombard_targets(gs: &mut GameState, attacker: UnitRef, x: i32, y: i32) -> i32 {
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
				if let Some(u) = find_unit(&gs.unit_list, slot)
					&& Unit::containing_army(gs, u).is_none()
					&& Unit::defence_strength(gs, u) > 0
				{
					let kind = class_of(gs, u);
					let spared = (kind == UnitType::land || kind == UnitType::sea)
						&& (Unit::max_hit_points(gs, u) - gs.units[u].damage).clamp(0, 9999) < 2;
					let water = is_water(gs, x, y);
					if !spared
						&& Unit::is_visible_to(gs, u, owner, 1)
						&& kind == unit_class
						&& !((kind != UnitType::sea && water)
							|| (kind == UnitType::sea && !water && city.is_none())
							|| (kind == UnitType::air && city.is_none()))
					{
						count += 1;
					}
				}
				slot = stack.after(gs);
			}
		}
		count
	}

	pub fn choose_weakest_defender(cx: &mut Cx<'_>, x: i32, y: i32) -> Option<UnitRef> {
		walk_defenders(
			cx,
			x,
			y,
			weakest_start,
			true,
			Fighter::prefer_weaker_defender,
		)
	}

	pub fn begin(cx: &mut Cx<'_>, attacker: UnitRef, direction: i32, candidate: Option<UnitRef>) {
		set_attacker(cx.gs, attacker, direction);
		set_defender_place(cx.gs, attacker, direction);
		cx.gs.scenario.fighter.attacker = Some(attacker);
		let (x, y) = (
			cx.gs.scenario.fighter.defender_x,
			cx.gs.scenario.fighter.defender_y,
		);
		let defender = if let Some(c) = candidate
			&& Fighter::can_defend(cx, c, x, y)
		{
			Some(c)
		} else if scenario::unit_type(cx.gs, cx.gs.units[attacker].r#type).actions[1]
			& stealth_attack
			!= 0 && is_multiplayer(cx.gs)
		{
			Fighter::choose_weakest_defender(cx, x, y)
		} else {
			Fighter::choose_defender(cx, x, y)
		};
		cx.gs.scenario.fighter.defender = defender;
		set_up(cx, true);
	}

	pub fn begin_against(cx: &mut Cx<'_>, attacker: UnitRef, defender: UnitRef, direction: i32) {
		set_attacker(cx.gs, attacker, direction);
		set_defender_place(cx.gs, attacker, direction);
		let f = &mut cx.gs.scenario.fighter;
		f.attacker = Some(attacker);
		f.defender = Some(defender);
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
		&& Game::preferences_for(cx.gs, class_of(cx.gs, a)) & show_battles == 0
	{
		shown = false;
	}
	if let Some(d) = defender
		&& Game::preferences_for(cx.gs, class_of(cx.gs, d)) & show_battles == 0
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
			|| Player::sees_tile(gs, screen, ax, ay)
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
