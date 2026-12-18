//! Defensive bombardment, army fighter selection, and unit retreat.

use civ3_base::x86::divide_error;
use civ3_engine::animation::Animation;

use crate::battle_manager::BattleManager;
use crate::biq::unit_type::UnitPrototype;
use crate::game::clamp_int;
use crate::map::map::{first_unit_at, neighbor_direction, neighbor_offset};
use crate::map::occupancy::holder_at;
use crate::net::multiplayer::is_multiplayer;
use crate::player::Leader;
use crate::source_literals::{DIRECTION_NEXT, DIRECTION_PREVIOUS};
use crate::state::map::tile_at;
use crate::state::units::Stack;
use crate::state::{Cx, GameState, player, scenario};
use crate::target_finder::TargetFinder;
use crate::unit::animation_queue as mp;
use crate::unit::{Unit, UnitRef, find_unit, units};

const MOST_HIT_POINTS: i32 = 9999;
/// The debug bits (Game::debug_bits) that a network game clears, and the
/// one that shows everything.
const NETWORK_CLEARED: u32 = 0x0c;
const REVEAL_ALL: u32 = 0x08;
/// The path finder's flags of the retreat's check, and the neighbour
/// index's ring (map_neighbor_index's last argument) [guess: what they
/// mean].
const RETREAT_SEARCH: u32 = 0x101;
const NEIGHBOURS: i32 = 9;

/// A unit's hit points left, without the clamp.
fn hit_points_left(gs: &GameState, unit: UnitRef) -> i32 {
	Unit::max_hit_points(gs, unit) - gs.units[unit].damage
}

fn is_water(gs: &GameState, x: i32, y: i32) -> bool {
	gs.tiles[tile_at(gs, x, y)].is_water()
}

/// A unit's strength in the choice of an army's fighter: its attack times
/// its hit points (none for a unit below 0), or its defence with the
/// fortification bonus of the odds, times its hit points, over 100.
fn strength(gs: &mut GameState, unit: UnitRef, attacking: bool) -> i32 {
	let hp = hit_points_left(gs, unit);
	if attacking {
		return Unit::attack_strength(gs, unit) * clamp_int(hp, 0, MOST_HIT_POINTS);
	}
	let mut fortified = 0;
	let container = gs.units[unit].container;
	let (ux, uy) = (gs.units[unit].x, gs.units[unit].y);
	if let Some(army) = gs.unit_list.object(container)
		&& Unit::has_ability(gs, army, UnitPrototype::ARMY as i32)
	{
		fortified = Unit::fortification_bonus(gs, army);
	} else if scenario::unit_type(gs, gs.units[unit].r#type).unit_class == UnitPrototype::LAND
		&& !is_water(gs, ux, uy)
		&& gs.units[unit].orders == Unit::FORTIFIED
		&& Unit::moves_left(gs, unit) > 0
	{
		fortified = gs.scenario.rules.fortification_defence_bonus;
	}
	let defence = Unit::defence_strength(gs, unit);
	(defence * (fortified + 100) * clamp_int(hp, 0, MOST_HIT_POINTS)) / 100
}

/// Whether a unit takes the place of the best so far, by the choice of a
/// defender's rules (fighter_prefer_defender) or the attacker's.
fn prefers(
	gs: &mut GameState,
	attacking: bool,
	unit: UnitRef,
	s: i32,
	best: Option<UnitRef>,
	best_s: i32,
) -> bool {
	if attacking {
		BattleManager::is_best_offensive_unit(gs, unit, s, best, best_s, true)
	} else {
		BattleManager::is_best_defensive_unit(gs, unit, s, best, best_s, true)
	}
}

/// Whether the screen player sees a place, or the debug bits show
/// everything, which a network game clears in the game first.
fn screen_sees(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) -> bool {
	let screen = cx.ui.screen_player();
	let gs = &mut *cx.gs;
	if is_multiplayer(gs) {
		gs.game.debug_bits &= !NETWORK_CLEARED;
	}
	if gs.game.debug_bits & REVEAL_ALL != 0 {
		return true;
	}
	let (ux, uy) = (gs.units[unit].x, gs.units[unit].y);
	if Leader::sees_tile(gs, screen, ux, uy) {
		return true;
	}
	if Unit::owner_on_military_map_of(gs, unit, screen) {
		return true;
	}
	// The first of the tile's bits by its index, unchecked, the others by
	// tile_at, which gives the dummy tile off the map.
	let now = cx.ui.screen_player();
	let gs = &*cx.gs;
	let first = gs.tiles[tile_at(gs, x, y)].visible[0];
	let tile = &gs.tiles[tile_at(gs, x, y)];
	let id = player(gs, now as u32).id as u32;
	(first | tile.visible[1] | tile.visible[2] | tile.visible_by_recon) & 1 << (id & 31) != 0
}

impl BattleManager {
	pub fn defensive_artillery_attack(gs: &mut GameState, bombarder: UnitRef, attacker: UnitRef) {
		let chance = BattleManager::defender_ratio(gs, bombarder, attacker, true, true);
		if gs.game.random.draw(0x400) >= chance {
			let damage = gs.units[attacker].damage + 1;
			gs.units[attacker].damage = if damage < 0 { 0 } else { damage };
			if hit_points_left(gs, attacker) == 1 {
				let (owner, other) = (gs.units[bombarder].owner, gs.units[attacker].owner);
				Leader::count_aggression(gs, owner, other, 1);
			}
		}
		gs.units[bombarder].status |= Unit::DEFENSIVE_BOMBARD_USED;
	}
}

impl Unit {
	/// The unit of an army that fights its next round: of an army that has lost
	/// `damage` hit points of its own and its units' in the battle, the best by
	/// attack (with `attacking`) or defence and hit points of those whose
	/// shares of the damage are spent, after the army's own; the unit itself
	/// for one that is no army.
	pub fn army_fighter(
		gs: &mut GameState,
		unit: UnitRef,
		damage: i32,
		attacking: bool,
	) -> Option<UnitRef> {
		if !Unit::has_ability(gs, unit, UnitPrototype::ARMY as i32) {
			return Some(unit);
		}
		let mut count_slot = 0;
		let mut walk_slot = 0;
		let (ux, uy, uid) = (gs.units[unit].x, gs.units[unit].y, gs.units[unit].id);

		// Its units, and those they carry.
		let mut members = 0;
		let mut slot = first_unit_at(gs, ux, uy, &mut count_slot);
		while slot != -1 {
			if let Some(v) = gs.unit_list.object(slot)
				&& gs.units[v].container == uid
			{
				members = members + Unit::current_cargo(gs, v) + 1;
			}
			let at = count_slot;
			slot = gs.tile_units.get(at, &mut count_slot);
		}

		// Each fighter in turn takes a share of the damage, the first
		// `larger` one more than the others where it does not divide.
		if members == 0 || (damage == i32::MIN && members == -1) {
			divide_error("Unit::army_fighter");
		}
		let mut share = damage / members;
		let mut larger = members;
		if members * share < damage {
			larger = damage - members * share;
			share += 1;
		}
		let mut left = damage - clamp_int(units::hit_points_left(gs, unit), 0, MOST_HIT_POINTS);
		// The original's result here is the flag it was given, left in eax:
		// none for a defender's 0. A count below 0 needs a unit that carries
		// fewer than none.
		if members <= 0 {
			return None;
		}

		let mut last: Option<UnitRef> = None;
		let mut last_strength = 0;
		let mut s = Stack {
			next: &mut walk_slot,
		};
		let mut i = 0;
		loop {
			let mut best = None;
			let mut best_strength = 0;
			let mut slot = if gs.scenario.map.in_bounds(ux, uy) {
				s.first(gs, tile_at(gs, ux, uy))
			} else {
				-1
			};
			while slot != -1 {
				if let Some(other_unit) = find_unit(&gs.unit_list, slot)
					&& gs.units[other_unit].container == uid
					&& Some(other_unit) != last
				{
					let v_strength = strength(gs, other_unit, attacking);
					let spent = last.is_some()
						&& prefers(gs, attacking, other_unit, v_strength, last, last_strength);
					if !spent && prefers(gs, attacking, other_unit, v_strength, best, best_strength)
					{
						best_strength = v_strength;
						best = Some(other_unit);
					}
				}
				slot = s.after(gs);
			}
			let taken = if i < larger { share } else { share - 1 };
			if left < taken {
				return best;
			}
			last = best;
			left -= taken;
			last_strength = best_strength;
			i += 1;
			if i >= members {
				return best;
			}
		}
	}

	/// Its retreat from a battle: to the neighbour in a direction, or one
	/// either side of it, that is land, without a hut, that it may step to and
	/// no one else holds; with the move's animation where the screen player
	/// sees it. Whether it found one.
	pub fn retreat(cx: &mut Cx<'_>, unit: UnitRef, direction: i32) -> bool {
		let mut d = neighbor_direction(direction);
		let (mut to_x, mut to_y, mut x, mut y) = (-1, -1, 0, 0);
		let mut found = false;
		// The direction, the next one round and the one before it, by the
		// image's tables, which the original indexes as they are.
		let mut k = 0;
		while k < 3 && !found {
			let (dx_storage, dy_storage) = neighbor_offset(d);
			let (step_x, step_y) = (dx_storage, dy_storage);
			let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
			x = cx.gs.scenario.map.wrap_x(ux + step_x);
			y = cx.gs.scenario.map.wrap_y(uy + step_y);
			if !is_water(cx.gs, x, y)
				&& !cx.gs.tiles[tile_at(cx.gs, x, y)].has_goody_hut(0)
				&& Unit::cannot_get_to(cx, unit, ux, uy, x, y, false) == 0
			{
				let holder = holder_at(cx.gs, x, y, -1, true);
				let owner = cx.gs.units[unit].owner;
				if holder == -1 || holder == owner {
					let id = cx.gs.units[unit].id;
					let path =
						TargetFinder::find(cx.gs, RETREAT_SEARCH, x, y, owner, id, 1, 2, 0, false);
					if path < 0 {
						found = true;
						break;
					}
					if to_x == -1 {
						to_x = x;
						to_y = y;
					}
				}
			}
			let i = (d as u32) * 4;
			d = match k {
				0 => DIRECTION_NEXT[(i / 4) as usize],
				1 => DIRECTION_PREVIOUS[DIRECTION_PREVIOUS[(i / 4) as usize] as u32 as usize],
				_ => d,
			};
			k += 1;
		}
		if !found {
			if to_x < 0 {
				return false;
			}
			x = to_x;
			y = to_y;
		}

		if screen_sees(cx, unit, x, y) {
			cx.gs.units[unit]
				.animation
				.status
				.set_required_animation(Animation::IDLE);
			if Unit::has_ability(cx.gs, unit, UnitPrototype::ARMY as i32)
				&& let Some(top) = find_unit(&cx.gs.unit_list, cx.gs.units[unit].army_top_defender)
			{
				cx.gs.units[top]
					.animation
					.status
					.set_required_animation(Animation::IDLE);
			}
			let (from_x, from_y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
			let facing = cx.gs.units[unit].animation.holds_art;
			if is_multiplayer(cx.gs) {
				let now = civ3_core::timer::milliseconds();
				let step = cx
					.gs
					.scenario
					.map
					.neighbor_index(from_x, from_y, x, y, NEIGHBOURS);
				let id = cx.gs.units[unit].id;
				mp::queue_move(cx.gs, id, from_x, from_y, step, facing, now);
			} else {
				let step = cx
					.gs
					.scenario
					.map
					.neighbor_index(from_x, from_y, x, y, NEIGHBOURS);
				Unit::draw_move(cx, unit, from_x, from_y, step, u8::from(facing != 0), 0);
			}
		}
		Unit::set_orders(cx, unit, Unit::NO_ORDERS);
		Unit::r#move(cx, unit, x, y);
		true
	}
}
