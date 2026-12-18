//! Strike orders and the advance after a battle.

use crate::battle_manager::BattleManager;
use crate::biq::unit_type::UnitPrototype;
use crate::game::Game;
use crate::map::map::city_at;
use crate::map::map_queries::{self, tile_defended};
use crate::map::occupancy::{city_owner_at, count_units_at, occupier_at};
use crate::net::multiplayer::{is_multiplayer, is_multiplayer_host};
use crate::player::Leader;
use crate::source_literals::STR_NOALLIANCE_AGGRESSION;
use crate::state::units::Stack;
use crate::state::{Cx, GameState, find_unit, map, player, scenario};
use crate::target_finder::TargetFinder;
use crate::unit::{Unit, UnitRef};

fn allied(gs: &GameState, owner: i32, other: i32) -> bool {
	other != -1
		&& player(gs, owner as u32).treaties[other as usize] & Leader::TREATY_LOCKED_ALLIANCE != 0
}
fn human(gs: &GameState, owner: i32) -> bool {
	let id = player(gs, owner as u32).id as u32;
	gs.game.human_players & 1u32 << (id & 31) != 0
}
fn target_player(gs: &GameState, unit: UnitRef, x: i32, y: i32) -> i32 {
	let owner = city_owner_at(gs, x, y);
	if owner == -1 {
		return occupier_at(gs, x, y, gs.units[unit].owner, false);
	}
	owner
}
fn territory(gs: &GameState, x: i32, y: i32) -> i32 {
	i32::from(gs.tiles[map::tile_at(gs, x, y)].territory())
}
/// The neighbour index of (x, y) from the unit, within its type's range:
/// its operational range for an aircraft, else its bombard range.
fn strike_direction(gs: &GameState, unit_ref: UnitRef, x: i32, y: i32) -> i32 {
	let unit = &gs.units[unit_ref];
	let r#type = scenario::unit_type(gs, unit.r#type);
	let range = if r#type.unit_class == UnitPrototype::AIR {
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
	pub fn valid_artillery_target(gs: &mut GameState, unit: UnitRef, x: i32, y: i32) -> bool {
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
		TargetFinder::find(gs, kinds, x, y, owner, id, 0, 0xfffe, 0xf000_001f, true) >= 0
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
					.map_message(cx.gs, cx.es, ux, uy, STR_NOALLIANCE_AGGRESSION, 0);
			}
			return false;
		}
		if !is_multiplayer(cx.gs) || !human(cx.gs, owner) {
			if !Unit::act_of_aggression(cx, unit, victim, true) {
				return false;
			}
			let in_territory = territory(cx.gs, x, y) == victim;
			Unit::do_act_of_aggression(cx, unit, victim, in_territory);
		} else if !player(cx.gs, owner as u32).is_at_war_with(victim as u32) {
			Leader::declare_war(cx, owner, victim, 0);
		}
		scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).unit_class != UnitPrototype::AIR
			|| !Unit::try_flying_over_tile(cx, unit, x, y)
	}

	pub fn bombard_direction(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) -> i32 {
		let class = scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).unit_class;
		let direction = strike_direction(cx.gs, unit, x, y);
		let screen = cx.ui.screen_player();
		if class == UnitPrototype::AIR {
			if cx.ui.watches(cx.gs, x, y, unit) {
				Unit::draw_bombing_run(cx, unit, x, y);
			}
			if is_multiplayer(cx.gs) {
				if is_multiplayer_host(cx.gs) {
					let id = cx.gs.units[unit].id;
					cx.ui.send_bombing_run(cx.gs, cx.es, id, x, y, direction);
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
				|| u8::from(Leader::sees_tile(cx.gs, screen, ux, uy)) != 0
				|| player(cx.gs, screen as u32).contact[owner as usize] & 0x40 != 0;
			if seen
				&& Game::preferences_for(cx.gs, class) & Game::ANIMATE_BATTLES != 0
				&& !is_multiplayer(cx.gs)
			{
				cx.ui.show_tile(cx.gs, cx.es, x, y);
				cx.gs.units[unit].animating_action = 1;
				let unit_data = &cx.gs.units[unit];
				let facing = map_queries::direction(
					cx.gs,
					(x as u32).wrapping_sub(unit_data.x as u32) as i32,
					(y as u32).wrapping_sub(unit_data.y as u32) as i32,
				) as u32;
				Unit::draw_artillery_attack(cx, unit, facing as i32);
				cx.gs.units[unit].animating_action = 0;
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
		if scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).actions
			[UnitPrototype::SPECIAL_ACTIONS as usize]
			& UnitPrototype::CHARM_ACTION
			!= 0
		{
			BattleManager::charm_attack(cx, unit, direction);
		} else {
			BattleManager::artillery_attack(cx, unit, direction, -500, -500);
		}
		let road = cx.gs.scenario.rules.road_movement_rate;
		let unit_data = &mut cx.gs.units[unit];
		unit_data.status |= 4;
		unit_data.moves_used = (unit_data.moves_used as u32).wrapping_add(road as u32) as i32;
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
			if !is_multiplayer(cx.gs) && !Unit::act_of_aggression(cx, unit, victim, true) {
				return;
			}
			if is_multiplayer(cx.gs) {
				Leader::declare_war(cx, owner, victim, 0);
			}
			let in_territory = territory(cx.gs, x, y) == victim;
			Unit::do_act_of_aggression(cx, unit, victim, in_territory);
		}
		if cx.gs.units[unit].container != -1 {
			Unit::exit_transport(cx, unit, -1, -1);
		}
		if cx.ui.watches(cx.gs, x, y, unit) && (empty || !is_multiplayer(cx.gs)) {
			Unit::animate_cruise_missile(cx, unit, x, y);
		}
		let id = cx.gs.units[unit].id;
		if is_multiplayer(cx.gs) {
			if empty {
				cx.ui.send_cruise_cleanup(cx.gs, cx.es, id, x, y);
			} else {
				cx.ui.send_cruise_detonate(cx.gs, cx.es, id, direction);
			}
		} else if empty {
			Unit::attack_tile(cx, unit, x, y, true);
			Unit::kill(cx, unit, 0, false, false, false, false, false, false);
		} else {
			BattleManager::cruise_attack(cx, unit, direction);
		}
	}

	pub fn after_win(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32, victim: i32) -> i32 {
		if !is_multiplayer(cx.gs) {
			let gs = &mut *cx.gs;
			let city = city_at(gs, x, y);
			let water = gs.tiles[map::tile_at(gs, x, y)].is_water();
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
				&& Some(defender) != find_unit(gs, gs.units[unit].battle.enemy_id)
				&& Unit::defence_strength(gs, defender) > 0
			{
				let d = &gs.units[defender];
				let hp = (Unit::max_hit_points(gs, defender) as u32).wrapping_sub(d.damage as u32)
					as i32;
				let kind = scenario::unit_type(gs, d.r#type).unit_class;
				let on_water = gs.tiles[map::tile_at(gs, d.x, d.y)].is_water();
				if hp.clamp(0, 9999) != 0
					&& kind != UnitPrototype::AIR
					&& !(kind == UnitPrototype::SEA && !on_water)
				{
					return 3;
				}
			}
			slot = stack.after(gs);
		}
		if Unit::capture_units(cx, unit, x, y, victim) {
			2
		} else {
			4
		}
	}
}
