//! Automated worker and AI tactical unit orders (irrigate, trade routes,
//! clear, heal, flee, raid, explore).

use crate::biq::tech::Tech;
use civ3_base::x86::{bit, checked_div};

use crate::battle_manager::BattleManager;
use crate::biq::unit_type::UnitPrototype;
use crate::biq::worker_job::TerraformImprovement;
use crate::city::City;
use crate::map::map::{city_at, neighbor_offset};
use crate::map::map_queries::nearest_city;
use crate::map::occupancy::{
	building_owner_at, combat_occupier_at, count_units_at, count_units_in_stack, holder_at,
};
use crate::map::{Civ3World, Tile, TileRef, wrap_coord};
use crate::path_manager::PathManager;
use crate::player::Leader;
use crate::state::game::player_is_human;
use crate::state::map::tile_at;
use crate::state::{Cx, GameState, find_city, player, scenario};
use crate::unit::{Unit, UnitRef};

const M32: u32 = 0xFFFF_FFFF;
const NO_ORDERS: i32 = Unit::NO_ORDERS;
const IRRIGATION_JOB: i32 = TerraformImprovement::IRRIGATION;
const ROAD_JOB: i32 = TerraformImprovement::ROAD;
const RAILROAD_JOB: i32 = TerraformImprovement::RAILROAD;
const CLEAR_FOREST_JOB: i32 = TerraformImprovement::CLEAR_FOREST;
const CLEAR_WETLANDS_JOB: i32 = TerraformImprovement::CLEAR_WETLANDS;
const CLEAR_POLLUTION_JOB: i32 = TerraformImprovement::CLEAR_DAMAGE;
const HILLS: i32 = 5;
const MOUNTAINS: i32 = 6;
const FOREST: i32 = 7;
const JUNGLE: i32 = 8;
const MARSH: i32 = 9;
const SEA_TERRAIN: i32 = 12;
const OCEAN_TERRAIN: i32 = 13;
const CLEAR_FLAGS: u32 = 0x21;
const SITE_FLAGS: u32 = 0x31;
const TO_SITE_FLAGS: u32 = 0x121;
const TO_CITY_FLAGS: u32 = 0x133;
const ROUTE_FLAGS: u32 = 0x23;
const TO_TARGET_FLAGS: u32 = 0x123;
const TO_NEAREST_FLAGS: u32 = 0x101;
const HOME_FLAGS: u32 = 0x123;
const ABROAD_FLAGS: u32 = 0x143;
const HEAL_FLAGS: u32 = 1;
const ENEMY_NEAR_FLAGS: i32 = 0x31;
const RAID_FLAGS: u32 = 0x81;
const PILLAGE_ACTION: u32 = 1 << 3;
const VICTORY_LOCATION_VICTORY: u32 = 0x2000;
const OFFENCE_STRATEGY: u32 = 0;
const DEFENCE_STRATEGY: u32 = 1;
const EXPLORE_LAND_FLAGS: u32 = 0x21;
const EXPLORE_FLAGS: u32 = 1;
const CAMP_FLAGS: u32 = 0xa1;
const SEA_WONDER: u32 = 1;
const IRRIGATES_ANYWHERE: u32 = 2;
const MOST_POINTS: i32 = 9999;

fn moves_left_now(gs: &GameState, unit: UnitRef) -> i32 {
	let v = Unit::max_move_points(gs, unit) - gs.units[unit].moves_used;
	v.clamp(0, MOST_POINTS)
}
fn alive_now(gs: &GameState, unit: UnitRef) -> bool {
	Unit::max_hit_points(gs, unit) - gs.units[unit].damage > 0
}
fn give_orders(cx: &mut Cx<'_>, unit: UnitRef, orders: i32) {
	Unit::set_orders(cx, unit, orders);
}

/// The tile at (x, y) as the original inlines tile_at's index: unchecked,
/// the map's dummy tile past its tiles.
fn tile_there_unchecked(gs: &GameState, x: i32, y: i32) -> TileRef {
	let map = &gs.scenario.map;
	let index = ((((map.width >> 1) as u32).wrapping_mul(y as u32) + (((x as u32) & 0xFFFF) >> 1))
		& 0xFFFF) as i32;
	map.tile(gs, index)
}
fn tile_of(gs: &GameState, x: i32, y: i32) -> &Tile {
	&gs.tiles[tile_there_unchecked(gs, x, y)]
}
fn landmass_of(gs: &GameState, x: i32, y: i32) -> i32 {
	i32::from(tile_of(gs, x, y).continent())
}

fn can_do_job(cx: &mut Cx<'_>, unit: UnitRef, job: i32, x: i32, y: i32) -> bool {
	let owner = cx.gs.units[unit].owner;
	Leader::can_terraform(cx, owner, job, x, y, false)
}

fn step_on(cx: &mut Cx<'_>, unit: UnitRef, step: i32) {
	if step > 0 {
		if Unit::ai_move_unit(cx, unit, step, false) == 0 {
			return;
		}
		if !alive_now(cx.gs, unit) {
			return;
		}
	}
	give_orders(cx, unit, NO_ORDERS);
}

fn turns_for(gs: &GameState, unit: UnitRef, length: i32) -> i32 {
	if length <= 0 {
		return 0;
	}
	let left = moves_left_now(gs, unit);
	let most = Unit::max_move_points(gs, unit);
	let past = length - left + most - 1;
	checked_div(past, most, "Unit::turns_for") + 1
}

fn holding_place(gs: &mut GameState, unit: UnitRef, places: bool) -> bool {
	let (x, y) = (gs.units[unit].x, gs.units[unit].y);
	if !(tile_of(gs, x, y).has_city() || (places && tile_of(gs, x, y).has_victory_location())) {
		return false;
	}
	if scenario::unit_type(gs, gs.units[unit].r#type).ai_strategies & (1 << DEFENCE_STRATEGY) != 0 {
		return count_units_in_stack(gs, Some(unit), 3, 1, -1, -1) <= 1;
	}
	let defenders = count_units_in_stack(gs, Some(unit), 3, 1, -1, -1);
	let artillery = count_units_in_stack(gs, Some(unit), 3, 4, -1, -1);
	(artillery as u32)
		.wrapping_add((defenders as u32).wrapping_mul(2))
		.wrapping_add(count_units_in_stack(gs, Some(unit), 3, 0, -1, -1) as u32) as i32
		<= 2
}

/// The trade net's path search for the unit from (x, y) to (tx, ty): its
/// first step, and the path's length.
fn search_from(
	cx: &mut Cx<'_>,
	unit: UnitRef,
	x: i32,
	y: i32,
	tx: i32,
	ty: i32,
	flags: u32,
) -> (i32, i32) {
	let owner = cx.gs.units[unit].owner;
	let mut length = 0;
	let step = PathManager::compute_path(
		cx,
		x,
		y,
		tx,
		ty,
		Some(unit),
		owner,
		flags,
		Some(&mut length),
	);
	(step, length)
}
/// The same from where the unit stands.
fn search(cx: &mut Cx<'_>, unit: UnitRef, tx: i32, ty: i32, flags: u32) -> (i32, i32) {
	let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
	search_from(cx, unit, x, y, tx, ty, flags)
}
/// The first step from where the unit stands, where the original asks no
/// length.
fn path_to(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32, flags: u32) -> i32 {
	let (ux, uy, owner) = (
		cx.gs.units[unit].x,
		cx.gs.units[unit].y,
		cx.gs.units[unit].owner,
	);
	PathManager::compute_path(cx, ux, uy, x, y, Some(unit), owner, flags, None)
}

/// A search's best place, where it found one on the map.
fn on_map(gs: &GameState, place: Option<(i32, i32)>) -> Option<(i32, i32)> {
	place.filter(|&(x, y)| gs.scenario.map.in_bounds(x, y))
}

/// The tiles of the map in index order: (x, y) of index `i`.
fn tile_xy(map: &Civ3World, i: i32) -> (i32, i32) {
	let half = map.width >> 1;
	let (row, column) = ((i & 0xFFFF) / half, (i & 0xFFFF) % half);
	((column * 2 + (row & 1)) & 0xFFFF, row & 0xFFFF)
}

/// A landmass's entry of a player's arrays by landmass: none past them, of
/// an edited save's tile or a port without a sea.
fn by_landmass(array: Option<&[i32]>, landmass: i32) -> i32 {
	array
		.and_then(|a| a.get(landmass as u32 as usize))
		.copied()
		.unwrap_or(0)
}
fn or_by_landmass(array: Option<&mut [i32]>, landmass: i32, bits: i32) {
	if let Some(entry) = array.and_then(|a| a.get_mut(landmass as u32 as usize)) {
		*entry |= bits;
	}
}
/// A tile's city connected for a player: none past the 32, of an edited
/// save's tile (the same).
fn connected_city(tile: &Tile, player: i32) -> i16 {
	tile.connected_city
		.get(player as u32 as usize)
		.copied()
		.unwrap_or(-1)
}

fn auto_clear(cx: &mut Cx<'_>, unit_ref: UnitRef, kind: impl Fn(&Tile) -> bool, job: i32) {
	let (ux, uy, owner) = (
		cx.gs.units[unit_ref].x,
		cx.gs.units[unit_ref].y,
		cx.gs.units[unit_ref].owner,
	);
	let landmass = landmass_of(cx.gs, ux, uy);
	let owned = |gs: &GameState, x: i32, y: i32| i32::from(tile_of(gs, x, y).territory()) == owner;
	if kind(tile_of(cx.gs, ux, uy)) && owned(cx.gs, ux, uy) {
		cx.gs.units[unit_ref].goto_x = -1;
		cx.gs.units[unit_ref].goto_y = -1;
		return Unit::ai_do_terraform(cx, unit_ref, job);
	}
	let step = i32::from(Unit::pop_next_move(cx, unit_ref) as i8);
	if step != 0 {
		return step_on(cx, unit_ref, step);
	}
	for few_workers in [true, false] {
		let (mut best, mut target) = (MOST_POINTS, None);
		for i in 0..i32::from(cx.gs.scenario.map.tile_count) {
			let (x, y) = tile_xy(&cx.gs.scenario.map, i);
			if landmass_of(cx.gs, x, y) != landmass {
				continue;
			}
			if !owned(cx.gs, x, y) || !kind(tile_of(cx.gs, x, y)) {
				continue;
			}
			let unit = &cx.gs.units[unit_ref];
			if few_workers
				&& !(unit.x == x && unit.y == y)
				&& !(unit.goto_x == x && unit.goto_y == y)
				&& Leader::ai_num_workers_at_or_going_to(cx.gs, owner, x, y) > 1
			{
				continue;
			}
			let (step, length) = search(cx, unit_ref, x, y, CLEAR_FLAGS);
			if step <= 0 {
				continue;
			}
			let units = count_units_at(cx.gs, x, y, 2, 0xc, -1, -1);
			let score = ((units + 1) as u32).wrapping_mul((length + 1) as u32) as i32;
			if score >= best {
				continue;
			}
			best = score;
			target = Some((x, y));
		}
		let Some((bx, by)) = on_map(cx.gs, target) else {
			continue;
		};
		cx.gs.units[unit_ref].goto_x = bx;
		cx.gs.units[unit_ref].goto_y = by;
		let step = path_to(cx, unit_ref, bx, by, TO_SITE_FLAGS);
		if step != 0 {
			return step_on(cx, unit_ref, step);
		}
	}
	give_orders(cx, unit_ref, NO_ORDERS);
}

impl Unit {
	/// A worker's irrigation of its city's land: toward the nearest tile it
	/// can irrigate on its landmass, by the path from the city, then the job,
	/// by way of the city or a watered tile where it has no path.
	pub fn ai_do_irrigate_city(cx: &mut Cx<'_>, unit: UnitRef) {
		let (ux, uy, owner) = (
			cx.gs.units[unit].x,
			cx.gs.units[unit].y,
			cx.gs.units[unit].owner,
		);
		let landmass = i32::from(cx.gs.tiles[tile_at(cx.gs, ux, uy)].continent());
		let city = find_city(cx.gs, cx.gs.units[unit].worker_city_id);
		let Some(city) = city.filter(|&city| City::requires_improvement_to_grow(cx.gs, city) == -1)
		else {
			return give_orders(cx, unit, NO_ORDERS);
		};
		let (cx_, cy_) = (
			i32::from(cx.gs.cities[city].x),
			i32::from(cx.gs.cities[city].y),
		);
		if !Leader::has_tech_flag(cx.gs, owner, IRRIGATES_ANYWHERE)
			&& !Civ3World::adjacent_to_fresh_water(cx.gs, cx_, cy_, true)
		{
			return give_orders(cx, unit, NO_ORDERS);
		}
		let (gx, gy) = (cx.gs.units[unit].goto_x, cx.gs.units[unit].goto_y);
		if !cx.gs.scenario.map.in_bounds(gx, gy) {
			let (mut best, mut target) = (MOST_POINTS, None);
			for i in 0..i32::from(cx.gs.scenario.map.tile_count) {
				let (x, y) = tile_xy(&cx.gs.scenario.map, i);
				if i32::from(cx.gs.tiles[tile_at(cx.gs, x, y)].continent()) != landmass {
					continue;
				}
				if !can_do_job(cx, unit, IRRIGATION_JOB, x, y) {
					continue;
				}
				let (step, length) = search_from(cx, unit, cx_, cy_, x, y, SITE_FLAGS);
				if step <= 0 || length >= best {
					continue;
				}
				best = length;
				target = Some((x, y));
			}
			let Some((bx, by)) = on_map(cx.gs, target) else {
				return give_orders(cx, unit, NO_ORDERS);
			};
			cx.gs.units[unit].goto_x = bx;
			cx.gs.units[unit].goto_y = by;
		}
		if can_do_job(cx, unit, IRRIGATION_JOB, ux, uy) || cx.gs.units[unit].job == IRRIGATION_JOB {
			return Unit::ai_do_terraform(cx, unit, IRRIGATION_JOB);
		}
		let mut step = i32::from(Unit::pop_next_move(cx, unit) as i8);
		if step == 0 {
			let here = tile_of(cx.gs, ux, uy);
			let to_city = (ux != cx_ || uy != cy_)
				&& (here.has_irrigation(0)
					|| (here.has_city()
						&& Civ3World::adjacent_to_fresh_water(cx.gs, ux, uy, true)));
			step = if to_city {
				path_to(cx, unit, cx_, cy_, TO_CITY_FLAGS)
			} else {
				let (gx, gy) = (cx.gs.units[unit].goto_x, cx.gs.units[unit].goto_y);
				path_to(cx, unit, gx, gy, TO_SITE_FLAGS)
			};
		}
		step_on(cx, unit, step);
	}

	/// A worker's trade routes: its road or railroad where it is headed, else
	/// toward a resource of its owner's land that its nearest city lacks,
	/// then another city of its owner's not connected to that one. First
	/// passes skip targets another worker is routing to (0x0046298f,
	/// 0x00462bec); fallback passes repeat without that filter (0x00462e2b,
	/// 0x0046306b).
	pub fn ai_do_build_trade_network(cx: &mut Cx<'_>, unit: UnitRef) {
		let (ux, uy, owner) = (
			cx.gs.units[unit].x,
			cx.gs.units[unit].y,
			cx.gs.units[unit].owner,
		);
		let landmass = i32::from(cx.gs.tiles[tile_at(cx.gs, ux, uy)].continent());
		let (gx, gy) = (cx.gs.units[unit].goto_x, cx.gs.units[unit].goto_y);
		if cx.gs.scenario.map.in_bounds(gx, gy) {
			if can_do_job(cx, unit, ROAD_JOB, ux, uy) || cx.gs.units[unit].job == ROAD_JOB {
				return Unit::ai_do_terraform(cx, unit, ROAD_JOB);
			}
			if can_do_job(cx, unit, RAILROAD_JOB, ux, uy) || cx.gs.units[unit].job == RAILROAD_JOB {
				return Unit::ai_do_terraform(cx, unit, RAILROAD_JOB);
			}
		}
		let city = nearest_city(cx.gs, ux, uy, owner, landmass, M32 as i32, M32 as i32, None);
		let Some(city) = city else {
			return give_orders(cx, unit, NO_ORDERS);
		};
		let (cx_, cy_) = (
			i32::from(cx.gs.cities[city].x),
			i32::from(cx.gs.cities[city].y),
		);
		let connected =
			|gs: &mut GameState, x: i32, y: i32| PathManager::is_city_connected_to(gs, city, x, y);
		let go = |cx: &mut Cx<'_>, tx: i32, ty: i32| {
			let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
			if connected(cx.gs, ux, uy) {
				cx.gs.units[unit].goto_x = tx;
				cx.gs.units[unit].goto_y = ty;
				return path_to(cx, unit, tx, ty, TO_TARGET_FLAGS);
			}
			cx.gs.units[unit].goto_x = -1;
			cx.gs.units[unit].goto_y = -1;
			path_to(cx, unit, cx_, cy_, TO_NEAREST_FLAGS)
		};
		let no_worker_goes = |gs: &mut GameState, x: i32, y: i32| {
			Leader::ai_num_workers_road_rail_colony_to(gs, owner, x, y) == 0
		};
		let resource_target = |cx: &mut Cx<'_>, unrouted: bool| -> i32 {
			let (mut best, mut target) = (MOST_POINTS, None);
			for i in 0..i32::from(cx.gs.scenario.map.tile_count) {
				let (x, y) = tile_xy(&cx.gs.scenario.map, i);
				if i32::from(cx.gs.tiles[tile_at(cx.gs, x, y)].continent()) != landmass {
					continue;
				}
				if i32::from(tile_of(cx.gs, x, y).territory()) != owner {
					continue;
				}
				if connected(cx.gs, x, y) {
					continue;
				}
				let resource = tile_of(cx.gs, x, y).resource_visible_to(cx.gs, owner);
				if resource == -1 {
					continue;
				}
				if !scenario::resource(cx.gs, resource).is_tradable() {
					continue;
				}
				if unrouted && !no_worker_goes(cx.gs, x, y) {
					continue;
				}
				let (step, mut length) = search_from(cx, unit, cx_, cy_, x, y, ROUTE_FLAGS);
				if step <= 0 {
					continue;
				}
				if !City::has_resource(cx.gs, city, resource) {
					length /= 2;
				}
				if length >= best {
					continue;
				}
				best = length;
				target = Some((x, y));
			}
			match on_map(cx.gs, target) {
				Some((bx, by)) => go(cx, bx, by),
				None => 0,
			}
		};
		let city_target = |cx: &mut Cx<'_>, unrouted: bool| -> i32 {
			let mut best = MOST_POINTS;
			let mut found = None;
			for at in 0..=cx.gs.city_list.last {
				let Some(other) = find_city(cx.gs, at) else {
					continue;
				};
				let (ox, oy) = (
					i32::from(cx.gs.cities[other].x),
					i32::from(cx.gs.cities[other].y),
				);
				if landmass_of(cx.gs, ox, oy) != landmass {
					continue;
				}
				if other == city || i32::from(cx.gs.cities[other].owner) != owner {
					continue;
				}
				let here = connected_city(tile_of(cx.gs, cx_, cy_), owner);
				if here == connected_city(tile_of(cx.gs, ox, oy), owner) {
					continue;
				}
				if unrouted && !no_worker_goes(cx.gs, ox, oy) {
					continue;
				}
				let (step, length) = search_from(cx, unit, cx_, cy_, ox, oy, ROUTE_FLAGS);
				if step <= 0 || length >= best {
					continue;
				}
				best = length;
				found = Some(other);
			}
			let Some(found) = found else {
				return 0;
			};
			let (fx, fy) = (
				i32::from(cx.gs.cities[found].x),
				i32::from(cx.gs.cities[found].y),
			);
			go(cx, fx, fy)
		};
		let mut step = i32::from(Unit::pop_next_move(cx, unit) as i8);
		let (gx, gy) = (cx.gs.units[unit].goto_x, cx.gs.units[unit].goto_y);
		if step == 0 && cx.gs.scenario.map.in_bounds(gx, gy) {
			let home = i32::from(tile_of(cx.gs, gx, gy).territory()) == owner;
			step = path_to(
				cx,
				unit,
				gx,
				gy,
				if home { HOME_FLAGS } else { ABROAD_FLAGS },
			);
		}
		if step == 0 {
			step = resource_target(cx, true);
		}
		if step == 0 {
			step = city_target(cx, true);
		}
		if step == 0 {
			step = resource_target(cx, false);
		}
		if step == 0 {
			step = city_target(cx, false);
		}
		step_on(cx, unit, step);
	}

	/// A worker's clearing of its owner's land on its landmass: the forest,
	/// the jungle and marsh, or the pollution and craters, where it stands,
	/// else toward the nearest such tile, first of those with few workers
	/// headed there.
	pub fn ai_do_clear_forest(cx: &mut Cx<'_>, unit: UnitRef) {
		auto_clear(cx, unit, |t| t.terrain_type() == FOREST, CLEAR_FOREST_JOB);
	}

	/// The Clear Wetlands order covers both jungle and marsh.
	pub fn ai_do_clear_jungle(cx: &mut Cx<'_>, unit: UnitRef) {
		auto_clear(
			cx,
			unit,
			|t| t.terrain_type() == JUNGLE || t.terrain_type() == MARSH,
			CLEAR_WETLANDS_JOB,
		);
	}

	/// The same of pollution and craters.
	pub fn ai_do_cleanup_pollution(cx: &mut Cx<'_>, unit: UnitRef) {
		auto_clear(cx, unit, |t| t.can_be_cleaned_up(0), CLEAR_POLLUTION_JOB);
	}

	/// A worker's work on its city's best tile (the city's slot of it), its
	/// job there or the way to it.
	pub fn ai_do_improve_city(cx: &mut Cx<'_>, unit: UnitRef) {
		let Some(city) = find_city(cx.gs, cx.gs.units[unit].worker_city_id) else {
			return give_orders(cx, unit, NO_ORDERS);
		};
		let exact = |gs: &GameState| {
			let shifted = gs.units[unit].status >> 4;
			(shifted & !0xff) | (!shifted & 1)
		};
		let e = exact(cx.gs);
		let slot = City::ai_base_terraform(cx, city, Some(unit), e);
		if slot == 0 {
			return give_orders(cx, unit, NO_ORDERS);
		}
		let (dx, dy) = neighbor_offset(slot);
		let map = &cx.gs.scenario.map;
		let x = map.wrap_x(i32::from(cx.gs.cities[city].x) + dx);
		let y = map.wrap_y(i32::from(cx.gs.cities[city].y) + dy);
		if !map.in_bounds(x, y) {
			return give_orders(cx, unit, NO_ORDERS);
		}
		if cx.gs.units[unit].x == x && cx.gs.units[unit].y == y {
			cx.gs.units[unit].goto_x = -1;
			cx.gs.units[unit].goto_y = -1;
			let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
			let e = exact(cx.gs);
			let orders = City::ai_terraform_mission(cx, city, ux, uy, e, None);
			return Unit::ai_do_terraform(cx, unit, orders - Unit::FIRST_JOB);
		}
		let mut step = i32::from(Unit::pop_next_move(cx, unit) as i8);
		if step == 0 {
			cx.gs.units[unit].goto_x = x;
			cx.gs.units[unit].goto_y = y;
			step = path_to(cx, unit, x, y, TO_SITE_FLAGS);
		}
		step_on(cx, unit, step);
	}

	/// A hurt unit's way to healing: fortified where it heals in a city, else
	/// toward its owner's nearest city it reaches in time (in the turns of its
	/// damage where an enemy is near), else fortified where it heals, else
	/// toward the nearest tile where it heals, near it and then anywhere.
	pub fn ai_do_heal(cx: &mut Cx<'_>, unit: UnitRef) {
		let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		let heals = |gs: &GameState, x: i32, y: i32| Unit::can_heal_at(gs, unit, x, y);
		if heals(cx.gs, ux, uy) && tile_of(cx.gs, ux, uy).has_city() {
			return give_orders(cx, unit, Unit::FORTIFIED);
		}
		let step = i32::from(Unit::pop_next_move(cx, unit) as i8);
		if step != 0 {
			return step_on(cx, unit, step);
		}
		let owner = cx.gs.units[unit].owner;
		let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		let mut unread = 0;
		let urgent = cx.gs.units[unit].damage > 1
			|| Leader::ai_check_for_enemy(
				cx.gs,
				owner,
				ux as u32,
				uy as u32,
				true,
				true,
				false,
				true,
				true,
				ENEMY_NEAR_FLAGS,
				&mut unread,
			) as u8
				!= 0;
		{
			let mut best = MOST_POINTS;
			let mut found = None;
			for at in 0..=cx.gs.city_list.last {
				let Some(city) = find_city(cx.gs, at) else {
					continue;
				};
				if i32::from(cx.gs.cities[city].owner) != owner {
					continue;
				}
				let (x, y) = (
					i32::from(cx.gs.cities[city].x),
					i32::from(cx.gs.cities[city].y),
				);
				let (step, length) = search(cx, unit, x, y, HEAL_FLAGS);
				if step <= 0 {
					continue;
				}
				let limit = if urgent { cx.gs.units[unit].damage } else { 0 };
				if turns_for(cx.gs, unit, length) > limit || length >= best {
					continue;
				}
				best = length;
				found = Some(city);
			}
			if let Some(found) = found {
				let (fx, fy) = (
					i32::from(cx.gs.cities[found].x),
					i32::from(cx.gs.cities[found].y),
				);
				let step = path_to(cx, unit, fx, fy, TO_NEAREST_FLAGS);
				if step != 0 {
					return step_on(cx, unit, step);
				}
			}
		}
		let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		if heals(cx.gs, ux, uy) {
			return give_orders(cx, unit, Unit::FORTIFIED);
		}
		let go_best = |cx: &mut Cx<'_>, places: &[(i32, i32)]| -> i32 {
			let (mut best, mut target) = (MOST_POINTS, None);
			for &(x, y) in places {
				if !heals(cx.gs, x, y) {
					continue;
				}
				let (step, length) = search(cx, unit, x, y, HEAL_FLAGS);
				if step <= 0 || length >= best {
					continue;
				}
				best = length;
				target = Some((x, y));
			}
			match on_map(cx.gs, target) {
				Some((bx, by)) => path_to(cx, unit, bx, by, TO_NEAREST_FLAGS),
				None => 0,
			}
		};
		let mut near = Vec::new();
		for k in 1..0x51 {
			let (dx, dy) = neighbor_offset(k);
			let map = &cx.gs.scenario.map;
			let x =
				wrap_coord(ux + dx, map.width, map.wrap_flags & Civ3World::WRAPS_X != 0) & 0xFFFF;
			let y = wrap_coord(
				uy + dy,
				map.height,
				map.wrap_flags & Civ3World::WRAPS_Y != 0,
			) & 0xFFFF;
			if map.in_bounds(x, y) {
				near.push((x, y));
			}
		}
		let mut step = go_best(cx, &near);
		if step == 0 {
			let map = &cx.gs.scenario.map;
			let everywhere: Vec<(i32, i32)> = (0..i32::from(map.tile_count))
				.map(|i| tile_xy(map, i))
				.collect();
			step = go_best(cx, &everywhere);
		}
		step_on(cx, unit, step);
	}

	/// A unit's flight from danger: fortified in a city it defends or that
	/// has defenders, else toward its owner's cities, defended ones first,
	/// within a turn and then at any distance.
	pub fn ai_do_go_to_nearest_city(cx: &mut Cx<'_>, unit: UnitRef) {
		let in_city = |gs: &GameState| {
			let (x, y) = (gs.units[unit].x, gs.units[unit].y);
			tile_of(gs, x, y).has_city()
		};
		if in_city(cx.gs)
			&& (Unit::defence_strength(cx.gs, unit) > 0
				|| count_units_in_stack(cx.gs, Some(unit), 6, -1, 0, -1) > 0)
		{
			return give_orders(cx, unit, Unit::FORTIFIED);
		}
		let step = i32::from(Unit::pop_next_move(cx, unit) as i8);
		if step != 0 {
			return step_on(cx, unit, step);
		}
		let owner = cx.gs.units[unit].owner;
		let go_city = |cx: &mut Cx<'_>, defended: bool, flags: u32, within_turn: bool| -> i32 {
			let (mut best, mut target) = (MOST_POINTS, None);
			for at in 0..=cx.gs.city_list.last {
				let Some(city) = find_city(cx.gs, at) else {
					continue;
				};
				if i32::from(cx.gs.cities[city].owner) != owner {
					continue;
				}
				let (x, y) = (
					i32::from(cx.gs.cities[city].x),
					i32::from(cx.gs.cities[city].y),
				);
				if defended
					&& Unit::defence_strength(cx.gs, unit) == 0
					&& count_units_at(cx.gs, x, y, 6, -1, 0, -1) == 0
				{
					continue;
				}
				let (step, length) = search(cx, unit, x, y, flags);
				if step <= 0 {
					continue;
				}
				if within_turn && turns_for(cx.gs, unit, length) > 1 {
					continue;
				}
				if length >= best {
					continue;
				}
				best = length;
				target = Some((x, y));
			}
			match on_map(cx.gs, target) {
				Some((bx, by)) => path_to(cx, unit, bx, by, flags | 0x100),
				None => 0,
			}
		};
		let mut step = go_city(cx, true, 0x201, true);
		if step == 0 {
			step = go_city(cx, true, 0x801, false);
		}
		if step == 0 {
			step = go_city(cx, true, 0x201, false);
		}
		if step == 0 {
			if in_city(cx.gs) {
				return give_orders(cx, unit, Unit::FORTIFIED);
			}
			step = go_city(cx, false, 0x801, false);
			if step == 0 {
				step = go_city(cx, false, 0x201, false);
			}
		}
		step_on(cx, unit, step);
	}

	/// A raider's turn: holding a place it must, seeking cities, victory
	/// locations and colonies, then an enemy's weak tile near it, else the
	/// nearest enemy's connected tradable resource it also sees, which it
	/// pillages once there.
	pub fn ai_do_pillage_goods(cx: &mut Cx<'_>, unit: UnitRef) {
		let (ux, uy, owner) = (
			cx.gs.units[unit].x,
			cx.gs.units[unit].y,
			cx.gs.units[unit].owner,
		);
		let landmass = landmass_of(cx.gs, ux, uy);
		let step = i32::from(Unit::pop_next_move(cx, unit) as i8);
		if step != 0 {
			return step_on(cx, unit, step);
		}
		let places = cx.gs.game.flags & VICTORY_LOCATION_VICTORY != 0;
		if holding_place(cx.gs, unit, places) {
			return give_orders(cx, unit, NO_ORDERS);
		}
		let step = Unit::ai_react_to_empty_city(cx, unit, false, 1);
		if step != 0 {
			return step_on(cx, unit, step);
		}
		if places {
			let step = Unit::ai_react_to_empty_victory_location(cx, unit, false, 1);
			if step != 0 {
				return step_on(cx, unit, step);
			}
		}
		let step = Unit::ai_react_to_empty_colony(cx, unit, false, 1);
		if step != 0 {
			return step_on(cx, unit, step);
		}
		let enemy = |gs: &mut GameState, player: i32, by_contact: bool| {
			Unit::ai_attack_whom(gs, unit, player, by_contact)
		};
		for k in 1..0x51 {
			let (dx, dy) = neighbor_offset(k);
			let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
			let map = &cx.gs.scenario.map;
			let x = map.wrap_x(ux + dx) & 0xFFFF;
			let y = map.wrap_y(uy + dy) & 0xFFFF;
			if !map.in_bounds(x, y) {
				continue;
			}
			if landmass_of(cx.gs, x, y) != landmass {
				continue;
			}
			let holder = holder_at(cx.gs, x, y, owner, true);
			if holder == -1 || !enemy(cx.gs, holder, false) {
				continue;
			}
			if BattleManager::attack_odds(cx, unit, x, y) != 0x400 {
				continue;
			}
			let (step, length) = search(cx, unit, x, y, RAID_FLAGS);
			if step <= 0 || turns_for(cx.gs, unit, length) > 1 {
				continue;
			}
			let step = path_to(cx, unit, x, y, RAID_FLAGS | 0x100);
			if step != 0 {
				return step_on(cx, unit, step);
			}
			break;
		}
		let (mut best, mut target) = (MOST_POINTS, None);
		for i in 0..i32::from(cx.gs.scenario.map.tile_count) {
			let (x, y) = tile_xy(&cx.gs.scenario.map, i);
			if landmass_of(cx.gs, x, y) != landmass {
				continue;
			}
			let mut holder = i32::from(tile_of(cx.gs, x, y).territory());
			if holder == 0 {
				if !tile_of(cx.gs, x, y).has_colony() {
					continue;
				}
				holder = building_owner_at(cx.gs, x, y);
			}
			if holder == -1 || !enemy(cx.gs, holder, true) {
				continue;
			}
			let resource = tile_of(cx.gs, x, y).resource_visible_to(cx.gs, holder);
			if resource == -1 {
				continue;
			}
			if resource != tile_of(cx.gs, x, y).resource_visible_to(cx.gs, owner) {
				continue;
			}
			if !scenario::resource(cx.gs, resource).is_tradable() {
				continue;
			}
			if connected_city(tile_of(cx.gs, x, y), holder) == -1 {
				continue;
			}
			let occupier = combat_occupier_at(cx.gs, x, y, owner, true);
			if occupier != -1 && occupier != owner {
				continue;
			}
			if cx.gs.units[unit].is_at(x, y) {
				target = Some((x, y));
				break;
			}
			let (step, mut length) = search(cx, unit, x, y, RAID_FLAGS);
			if step <= 0 {
				continue;
			}
			if scenario::resource(cx.gs, resource).is_luxury() {
				length = (length as u32).wrapping_mul(4) as i32;
			}
			if length >= best {
				continue;
			}
			best = length;
			target = Some((x, y));
		}
		let Some((bx, by)) = on_map(cx.gs, target) else {
			return give_orders(cx, unit, NO_ORDERS);
		};
		let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		if ux == bx && uy == by {
			let r#type = cx.gs.units[unit].r#type;
			if scenario::unit_type(cx.gs, r#type).actions[UnitPrototype::SPECIAL_ACTIONS as usize]
				& PILLAGE_ACTION
				!= 0
				&& Unit::can_pillage(cx.gs, unit, ux, uy)
				&& Unit::ai_pillage_value(cx.gs, unit, ux, uy) > 0
			{
				Unit::set_protected_unit(cx, unit, -1);
				return Unit::attack_tile(cx, unit, ux, uy, false);
			}
			return give_orders(cx, unit, NO_ORDERS);
		}
		let hp = Unit::max_hit_points(cx.gs, unit) - cx.gs.units[unit].damage;
		if hp <= 1 {
			return give_orders(cx, unit, NO_ORDERS);
		}
		let step = path_to(cx, unit, bx, by, RAID_FLAGS | 0x100);
		step_on(cx, unit, step);
	}

	/// An explorer's turn: a computer's attacker first seeks cities, victory
	/// locations, colonies, units to protect, weak tiles, and camps. Then any
	/// explorer the unexplored tiles near it, else the nearest tile at the
	/// frontier of what its owner has explored on its landmass; with none,
	/// the landmass marked explored for its owner (and for ships, by sea).
	pub fn ai_do_explore(cx: &mut Cx<'_>, unit: UnitRef) {
		let mut dx = 0;
		let mut dy = 0;
		let r#type = cx.gs.units[unit].r#type;
		let owner = cx.gs.units[unit].owner;
		let class = scenario::unit_type(cx.gs, r#type).unit_class;
		let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		let port = if class == UnitPrototype::SEA {
			city_at(cx.gs, ux, uy)
		} else {
			None
		};
		let landmass = match port {
			Some(port) => City::largest_adjacent_sea(cx.gs, port),
			None => landmass_of(cx.gs, ux, uy),
		};
		let owner_id = player(cx.gs, owner as u32).id;
		let person = player_is_human(cx.gs, owner_id);
		let s = scenario::unit_type(cx.gs, r#type).ai_strategies;
		let strategic = s & (1 << OFFENCE_STRATEGY | 1 << DEFENCE_STRATEGY) != 0;
		if !person
			&& strategic
			&& by_landmass(
				player(cx.gs, owner as u32).landmass_flags.as_deref(),
				landmass,
			) & 3
				!= 0
		{
			return give_orders(cx, unit, NO_ORDERS);
		}
		let fearless = Unit::has_ability(cx.gs, unit, 0x11);
		let mut unread = 0;
		if Leader::ai_check_for_enemy(
			cx.gs,
			owner,
			ux as u32,
			uy as u32,
			false,
			!fearless,
			false,
			false,
			person,
			9,
			&mut unread,
		) as u8
			!= 0
		{
			return give_orders(cx, unit, NO_ORDERS);
		}
		if cx.gs.units[unit].damage > 0 {
			if Unit::can_heal_at(cx.gs, unit, ux, uy) {
				return Unit::skip_turn(cx.gs, unit);
			}
			if !person {
				return give_orders(cx, unit, NO_ORDERS);
			}
		}
		let mut step = i32::from(Unit::pop_next_move(cx, unit) as i8);
		let attacker =
			!person && Unit::attack_strength(cx.gs, unit) > 0 && class == UnitPrototype::LAND;
		let explored =
			|gs: &GameState, x: i32, y: i32| tile_of(gs, x, y).explored & bit(owner_id) != 0;
		let around =
			|gs: &GameState, k: i32, from_x: i32, from_y: i32, dx: &mut i32, dy: &mut i32| {
				(*dx, *dy) = neighbor_offset(k);
				let map = &gs.scenario.map;
				(map.wrap_x(from_x + *dx), map.wrap_y(from_y + *dy))
			};
		if attacker && step == 0 {
			let places = cx.gs.game.flags & VICTORY_LOCATION_VICTORY != 0;
			if Unit::defence_strength(cx.gs, unit) > 0 && holding_place(cx.gs, unit, places) {
				return give_orders(cx, unit, NO_ORDERS);
			}
			if places {
				step = Unit::ai_react_to_empty_victory_location(cx, unit, false, 0x12);
			}
			if step == 0 {
				step = Unit::ai_react_to_empty_city(cx, unit, false, 0xc);
			}
			if step == 0 {
				step = Unit::ai_react_to_empty_colony(cx, unit, false, 6);
			}
			if step == 0 && strategic && Unit::ai_protect_plan(cx, unit, 0xd, false, false, false) {
				return;
			}
			if step == 0 {
				for k in 1..0x51 {
					let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
					let (x, y) = around(cx.gs, k, ux, uy, &mut dx, &mut dy);
					let (x, y) = (x & 0xFFFF, y & 0xFFFF);
					if !cx.gs.scenario.map.in_bounds(x, y) || landmass_of(cx.gs, x, y) != landmass {
						continue;
					}
					let holder = holder_at(cx.gs, x, y, owner, true);
					if holder == -1 || !Unit::ai_attack_whom(cx.gs, unit, holder, false) {
						continue;
					}
					if BattleManager::attack_odds(cx, unit, x, y) != 0x400 {
						continue;
					}
					let (found, length) = search(cx, unit, x, y, RAID_FLAGS);
					if found <= 0 || turns_for(cx.gs, unit, length) > 1 {
						continue;
					}
					step = path_to(cx, unit, x, y, RAID_FLAGS | 0x100);
					break;
				}
			}
			if step == 0 {
				let (mut best, mut target) = (0, None);
				for k in 1..0x51 {
					let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
					let (x, y) = around(cx.gs, k, ux, uy, &mut dx, &mut dy);
					let (x, y) = (x & 0xFFFF, y & 0xFFFF);
					if !cx.gs.scenario.map.in_bounds(x, y) || landmass_of(cx.gs, x, y) != landmass {
						continue;
					}
					if !tile_of(cx.gs, x, y).has_barbarian_camp(0) {
						continue;
					}
					let value = BattleManager::attack_odds(cx, unit, x, y);
					let race = player(cx.gs, owner as u32).race;
					let aggression = scenario::civilization(cx.gs, race).aggression_level(cx.gs);
					if value < ((aggression as u32).wrapping_mul(8).wrapping_add(0x100)) as i32
						|| value <= best
					{
						continue;
					}
					let (found, length) = search(cx, unit, x, y, CAMP_FLAGS);
					if found <= 0 || turns_for(cx.gs, unit, length) > 4 {
						continue;
					}
					best = value;
					target = Some((x, y));
				}
				if let Some((bx, by)) = on_map(cx.gs, target) {
					step = path_to(cx, unit, bx, by, CAMP_FLAGS | 0x100);
				}
			}
		}
		if step != 0 {
			return step_on(cx, unit, step);
		}
		let land = class == UnitPrototype::LAND;
		let flags = if land {
			EXPLORE_LAND_FLAGS
		} else {
			EXPLORE_FLAGS
		};
		let may_explore = |gs: &GameState, x: i32, y: i32| {
			if holder_at(gs, x, y, -1, true) != -1 || !explored(gs, x, y) {
				return false;
			}
			let terrain = || tile_of(gs, x, y).terrain_type();
			if Unit::has_ability(gs, unit, UnitPrototype::SINKS_AT_SEA as i32)
				&& !Leader::has_tech_flag(gs, owner, Tech::SEA_TRADE)
				&& Leader::count_wonders_with_flag(gs, owner, SEA_WONDER, None) == 0
				&& terrain() == SEA_TERRAIN
			{
				return false;
			}
			if Unit::has_ability(gs, unit, UnitPrototype::SINKS_IN_OCEAN as i32)
				&& !Leader::has_tech_flag(gs, owner, Tech::OCEAN_TRADE)
				&& terrain() == OCEAN_TERRAIN
			{
				return false;
			}
			let territory = i32::from(tile_of(gs, x, y).territory());
			territory <= 0 || territory == owner
		};
		{
			let (mut best, mut target) = (0, None);
			for k in 1..0x31 {
				let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
				let (x, y) = around(cx.gs, k, ux, uy, &mut dx, &mut dy);
				let (x, y) = (x & 0xFFFF, y & 0xFFFF);
				if !cx.gs.scenario.map.in_bounds(x, y)
					|| landmass_of(cx.gs, x, y) != landmass
					|| !may_explore(cx.gs, x, y)
				{
					continue;
				}
				let mut score = if land && tile_of(cx.gs, x, y).has_goody_hut(0) {
					0x100
				} else {
					0
				};
				for j in 1..9 {
					let (nx, ny) = around(cx.gs, j, x, y, &mut dx, &mut dy);
					if !cx.gs.scenario.map.in_bounds(nx, ny) {
						continue;
					}
					if land && tile_of(cx.gs, nx, ny).has_goody_hut(0) {
						score += 0x20;
					}
					if !explored(cx.gs, nx, ny) {
						score += 1;
					}
				}
				if score > 0 {
					score += cx.gs.game.random.draw(4) & 0xFFFF;
					let terrain = tile_of(cx.gs, x, y).terrain_type();
					if terrain == HILLS {
						score += 1;
					}
					if tile_of(cx.gs, x, y).terrain_type() == MOUNTAINS {
						score += 2;
					}
					if Civ3World::sea_direction(cx.gs, x, y, M32 as i32, None, None) {
						score += 4;
					}
					if k < 9 {
						score += 0x10;
					} else if k < 0x19 {
						score += 8;
					}
				}
				if score <= best {
					continue;
				}
				let (found, length) = search(cx, unit, x, y, flags);
				if found <= 0 || turns_for(cx.gs, unit, length) > 1 {
					continue;
				}
				best = score;
				target = Some((x, y));
			}
			if let Some((bx, by)) = on_map(cx.gs, target) {
				let next = path_to(cx, unit, bx, by, flags | 0x100);
				if next != 0 {
					return step_on(cx, unit, next);
				}
			}
		}
		let (mut best, mut target) = (MOST_POINTS, None);
		for i in 0..i32::from(cx.gs.scenario.map.tile_count) {
			let (x, y) = tile_xy(&cx.gs.scenario.map, i);
			if landmass_of(cx.gs, x, y) != landmass || !may_explore(cx.gs, x, y) {
				continue;
			}
			let mut frontier = false;
			for j in 1..0x19 {
				(dx, dy) = neighbor_offset(j);
				let map = &cx.gs.scenario.map;
				let nx = wrap_coord(x + dx, map.width, map.wrap_flags & Civ3World::WRAPS_X != 0);
				let ny = wrap_coord(y + dy, map.height, map.wrap_flags & Civ3World::WRAPS_Y != 0);
				if !map.in_bounds(nx, ny) || explored(cx.gs, nx, ny) {
					continue;
				}
				if tile_of(cx.gs, x, y).sight_mask & (1u32 << j) != 0 {
					frontier = true;
				}
			}
			if !frontier {
				continue;
			}
			let (found, length) = search(cx, unit, x, y, flags);
			if found <= 0 || length >= best {
				continue;
			}
			best = length;
			target = Some((x, y));
		}
		if let Some((bx, by)) = on_map(cx.gs, target) {
			let next = path_to(cx, unit, bx, by, flags | 0x100);
			return step_on(cx, unit, next);
		}
		let leader = &mut cx.gs.players[owner as u32 as usize];
		or_by_landmass(leader.exploration_flags.as_deref_mut(), landmass, 1);
		if !land {
			let gs = &*cx.gs;
			if !Unit::has_ability(gs, unit, UnitPrototype::SINKS_AT_SEA as i32)
				|| Leader::has_tech_flag(gs, owner, Tech::SEA_TRADE)
				|| Leader::count_wonders_with_flag(gs, owner, SEA_WONDER, None) != 0
			{
				let leader = &mut cx.gs.players[owner as u32 as usize];
				or_by_landmass(leader.exploration_flags.as_deref_mut(), landmass, 2);
			}
			let gs = &*cx.gs;
			if Unit::has_ability(gs, unit, UnitPrototype::SINKS_IN_OCEAN as i32)
				&& !Leader::has_tech_flag(gs, owner, Tech::OCEAN_TRADE)
			{
				return give_orders(cx, unit, NO_ORDERS);
			}
			let leader = &mut cx.gs.players[owner as u32 as usize];
			or_by_landmass(leader.exploration_flags.as_deref_mut(), landmass, 4);
		}
		give_orders(cx, unit, NO_ORDERS);
	}
}
