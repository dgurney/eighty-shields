//! Strike orders and the advance after a battle.

use crate::biq::unit_type::UnitType;
use crate::fighter::Fighter;
use crate::game::Game;
use crate::map::map::city_at;
use crate::map::map_queries::{self, tile_defended};
use crate::map::occupancy::{city_owner_at, count_units_at, occupier_at};
use crate::net::multiplayer::{is_multiplayer, is_multiplayer_host};
use crate::path_finder::PathFinder;
use crate::player::Player;
use crate::source_literals::str_noalliance_aggression;
use crate::state::units::Stack;
use crate::state::{Cx, GameState, find_unit, map, player, scenario};
use crate::unit::{Unit, UnitRef};

fn allied(gs: &GameState, owner: i32, other: i32) -> bool {
	other != -1 && player(gs, owner as u32).treaties[other as usize] & 4 != 0
}
fn human(gs: &GameState, owner: i32) -> bool {
	let id = player(gs, owner as u32).id as u32;
	gs.game.human_players & 1u32 << (id & 31) != 0
}
fn target_player(gs: &GameState, u: UnitRef, x: i32, y: i32) -> i32 {
	let owner = city_owner_at(gs, x, y);
	if owner == -1 {
		return occupier_at(gs, x, y, gs.units[u].owner, false);
	}
	owner
}
fn territory(gs: &GameState, x: i32, y: i32) -> i32 {
	i32::from(gs.tiles[map::tile_at(gs, x, y)].get_territory())
}
/// The neighbour index of (x, y) from the unit, within its type's range:
/// its operational range for an aircraft, else its bombard range.
fn strike_direction(gs: &GameState, u: UnitRef, x: i32, y: i32) -> i32 {
	let unit = &gs.units[u];
	let r#type = scenario::unit_type(gs, unit.r#type);
	let range = if r#type.unit_class == UnitType::air {
		r#type.operational_range
	} else {
		r#type.bombard_range
	};
	let diameter = (range as u32).wrapping_mul(2).wrapping_add(1);
	gs.scenario
		.map
		.neighbor_index(unit.x, unit.y, x, y, diameter.wrapping_mul(diameter) as i32)
}

impl Unit {
	pub fn check_bombard_target(gs: &mut GameState, unit: UnitRef, x: i32, y: i32) -> bool {
		let cruise = Unit::has_ability(gs, unit, 3);
		if Unit::has_ability(gs, unit, 0x10) {
			let owner = gs.units[unit].owner;
			if let Some(city) = city_at(gs, x, y) {
				let city_owner = i32::from(gs.cities[city].owner);
				if city_owner == owner || allied(gs, owner, city_owner) {
					return false;
				}
			}
			// The original checks only the first unit on the tile.
			let mut next = y;
			let first = if gs.scenario.map.in_bounds(x, y) {
				Stack { next: &mut next }.first(gs, map::tile_at(gs, x, y))
			} else {
				-1
			};
			return match find_unit(gs, first) {
				None => true,
				Some(first) => {
					let first_owner = gs.units[first].owner;
					first_owner != owner && !allied(gs, owner, first_owner)
				}
			};
		}
		let (owner, id) = (gs.units[unit].owner, gs.units[unit].id);
		let kinds = if cruise { 0x2007 } else { 0x2207 };
		PathFinder::find(gs, kinds, x, y, owner, id, 0, 0xfffe, 0xf000_001f, true) >= 0
	}

	pub fn prepare_bombard(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) -> bool {
		if cx.gs.units[unit].status & 4 != 0 && !Unit::has_ability(cx.gs, unit, 2) {
			return false;
		}
		if Unit::has_ability(cx.gs, unit, 0x10) {
			Unit::nuke(cx, unit, x, y);
			return false;
		}
		if Unit::has_ability(cx.gs, unit, 3) {
			Unit::cruise_missile(cx, unit, x, y);
			return false;
		}
		let owner = cx.gs.units[unit].owner;
		let victim = target_player(cx.gs, unit, x, y);
		if victim == -1 || victim == owner {
			Unit::attack_tile(cx, unit, x, y, true);
			return false;
		}
		let lethal_land = Unit::has_ability(cx.gs, unit, 0x1b);
		let lethal_sea = Unit::has_ability(cx.gs, unit, 0x1c);
		if !tile_defended(cx.gs, x, y, lethal_land, lethal_sea)
			&& !cx.gs.tiles[map::tile_at(cx.gs, x, y)].has_city()
		{
			Unit::attack_tile(cx, unit, x, y, true);
			return false;
		}
		if allied(cx.gs, owner, victim) {
			let screen = cx.ui.screen_player();
			if screen == owner || screen == victim {
				let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
				cx.ui.redraw_explored_tile(cx.gs, cx.es, ux, uy);
				cx.ui
					.map_message(cx.gs, cx.es, ux, uy, str_noalliance_aggression.get(), 0);
			}
			return false;
		}
		if !is_multiplayer(cx.gs) || !human(cx.gs, owner) {
			if !Unit::confirm_war(cx, unit, victim, true) {
				return false;
			}
			let in_territory = territory(cx.gs, x, y) == victim;
			Unit::may_declare_war(cx, unit, victim, in_territory);
		} else if !player(cx.gs, owner as u32).is_at_war_with(victim as u32) {
			Player::declare_war(cx, owner, victim, 0);
		}
		scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).unit_class != UnitType::air
			|| !Unit::try_flying_over_tile(cx, unit, x, y)
	}

	pub fn bombard_direction(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) -> i32 {
		let class = scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).unit_class;
		let direction = strike_direction(cx.gs, unit, x, y);
		let screen = cx.ui.screen_player();
		if class == UnitType::air {
			if cx.ui.watches(cx.gs, x, y, unit) {
				Unit::animate_strike(cx, unit, x, y);
			}
			if is_multiplayer(cx.gs) {
				if is_multiplayer_host(cx.gs) {
					let id = cx.gs.units[unit].id;
					cx.ui.send_air_bombard(cx.gs, cx.es, id, x, y, direction);
				}
				cx.gs.units[unit].network_ready = 0;
				return -1;
			}
		} else {
			if is_multiplayer(cx.gs) {
				cx.gs.game.debug_bits &= !0x0c;
			}
			let (ux, uy, owner) = (
				cx.gs.units[unit].x,
				cx.gs.units[unit].y,
				cx.gs.units[unit].owner,
			);
			let seen = cx.gs.game.debug_bits & 8 != 0
				|| u8::from(Player::sees_tile(cx.gs, screen, ux, uy)) != 0
				|| player(cx.gs, screen as u32).contact[owner as usize] & 0x40 != 0;
			if seen && Game::preferences_for(cx.gs, class) & 0x400 != 0 && !is_multiplayer(cx.gs) {
				cx.ui.show_tile(cx.gs, cx.es, x, y);
				cx.gs.units[unit].unknown_1dc = 1;
				let u = &cx.gs.units[unit];
				let facing = map_queries::direction(
					cx.gs,
					(x as u32).wrapping_sub(u.x as u32) as i32,
					(y as u32).wrapping_sub(u.y as u32) as i32,
				) as u32;
				Unit::play_attack_animation(cx, unit, facing as i32);
				cx.gs.units[unit].unknown_1dc = 0;
			}
		}
		direction
	}

	pub fn bombard(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) {
		if !Unit::prepare_bombard(cx, unit, x, y) {
			return;
		}
		if is_multiplayer(cx.gs) {
			cx.gs.units[unit].status |= 4;
		}
		let direction = Unit::bombard_direction(cx, unit, x, y);
		if direction == -1 {
			return;
		}
		if scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).actions[1] & 0x1002_0000 != 0 {
			Fighter::special_bombard(cx, unit, direction);
		} else {
			Fighter::bombard_tile(cx, unit, direction, -500, -500);
		}
		let road = cx.gs.scenario.rules.road_movement_rate;
		let u = &mut cx.gs.units[unit];
		u.status |= 4;
		u.moves_used = (u.moves_used as u32).wrapping_add(road as u32) as i32;
	}

	pub fn cruise_missile(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) {
		let direction = strike_direction(cx.gs, unit, x, y);
		if direction < 0 {
			return;
		}
		let owner = cx.gs.units[unit].owner;
		let victim = target_player(cx.gs, unit, x, y);
		let empty = victim == -1 || victim == owner;
		if !empty {
			if !is_multiplayer(cx.gs) && !Unit::confirm_war(cx, unit, victim, true) {
				return;
			}
			if is_multiplayer(cx.gs) {
				Player::declare_war(cx, owner, victim, 0);
			}
			let in_territory = territory(cx.gs, x, y) == victim;
			Unit::may_declare_war(cx, unit, victim, in_territory);
		}
		if cx.gs.units[unit].container != -1 {
			Unit::disembark(cx, unit, -1, -1);
		}
		if cx.ui.watches(cx.gs, x, y, unit) && (empty || !is_multiplayer(cx.gs)) {
			Unit::animate_cruise_missile(cx, unit, x, y);
		}
		let id = cx.gs.units[unit].id;
		if is_multiplayer(cx.gs) {
			if empty {
				cx.ui.send_missile_tile(cx.gs, cx.es, id, x, y);
			} else {
				cx.ui.send_missile_bombard(cx.gs, cx.es, id, direction);
			}
		} else if empty {
			Unit::attack_tile(cx, unit, x, y, true);
			Unit::despawn(cx, unit, 0, false, false, false, false, false, false);
		} else {
			Fighter::missile_bombard(cx, unit, direction);
		}
	}

	pub fn after_win(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32, victim: i32) -> i32 {
		if !is_multiplayer(cx.gs) {
			let gs = &mut *cx.gs;
			let city = city_at(gs, x, y);
			let water = gs.tiles[map::tile_at(gs, x, y)].is_water() != 0;
			let count = count_units_at(gs, x, y, 6, -1, i32::from(water), -1);
			let owner = gs.units[unit].owner;
			if count == 0
				&& city.is_none_or(|c| {
					player(gs, owner as u32).is_at_war_with(u32::from(gs.cities[c].owner))
				}) {
				Unit::capture_units(cx, unit, x, y, victim);
				return 2;
			}
			return 3;
		}
		let gs = &*cx.gs;
		let mut next = 0;
		let mut stack = Stack { next: &mut next };
		let mut slot = if gs.scenario.map.in_bounds(x, y) {
			stack.first(gs, map::tile_at(gs, x, y))
		} else {
			-1
		};
		while slot != -1 {
			if let Some(defender) = find_unit(gs, slot)
				&& Some(defender) != find_unit(gs, gs.units[unit].opponent)
				&& Unit::defence_strength(gs, defender) > 0
			{
				let d = &gs.units[defender];
				let hp = (Unit::max_hit_points(gs, defender) as u32).wrapping_sub(d.damage as u32)
					as i32;
				let kind = scenario::unit_type(gs, d.r#type).unit_class;
				let on_water = gs.tiles[map::tile_at(gs, d.x, d.y)].is_water() != 0;
				if hp.clamp(0, 9999) != 0
					&& kind != UnitType::air
					&& !(kind == UnitType::sea && !on_water)
				{
					return 3;
				}
			}
			slot = stack.after(gs);
		}
		if Unit::capture_units(cx, unit, x, y, victim) != 0 {
			2
		} else {
			4
		}
	}
}
