//! Automated worker and AI tactical unit orders (irrigate, trade routes,
//! clear, heal, flee, raid, explore).

use civ3_base::x86::{bit, checked_div};

use crate::biq::unit_type::UnitType;
use crate::biq::worker_job::WorkerJob;
use crate::city::City;
use crate::fighter::Fighter;
use crate::map::map::{city_at, neighbor_offset};
use crate::map::map_queries::nearest_city;
use crate::map::occupancy::{
	building_owner_at, combat_occupier_at, count_at, count_units_at, holder_at,
};
use crate::map::{Map, Tile, TileRef, wrap_coord};
use crate::player::Player;
use crate::state::game::player_is_human;
use crate::state::map::tile_at;
use crate::state::{Cx, GameState, find_city, player, scenario};
use crate::trade_net::TradeNet;
use crate::unit::{Unit, UnitRef};

const M32: u32 = 0xFFFF_FFFF;
const no_orders: i32 = Unit::no_orders;
const irrigation_job: i32 = WorkerJob::irrigation;
const road_job: i32 = WorkerJob::road;
const railroad_job: i32 = WorkerJob::railroad;
const clear_forest_job: i32 = WorkerJob::clear_forest;
const clear_swamp_job: i32 = WorkerJob::clear_wetlands;
const clear_pollution_job: i32 = WorkerJob::clear_damage;
const hills: i32 = 5;
const mountains: i32 = 6;
const forest: i32 = 7;
const jungle: i32 = 8;
const marsh: i32 = 9;
const sea_terrain: i32 = 12;
const ocean_terrain: i32 = 13;
const clear_flags: u32 = 0x21;
const site_flags: u32 = 0x31;
const to_site_flags: u32 = 0x121;
const to_city_flags: u32 = 0x133;
const route_flags: u32 = 0x23;
const to_target_flags: u32 = 0x123;
const to_nearest_flags: u32 = 0x101;
const home_flags: u32 = 0x123;
const abroad_flags: u32 = 0x143;
const heal_flags: u32 = 1;
const enemy_near_flags: i32 = 0x31;
const raid_flags: u32 = 0x81;
const pillage_action: u32 = 1 << 3;
const victory_location_victory: u32 = 0x2000;
const offence_strategy: u32 = 0;
const defence_strategy: u32 = 1;
const explore_land_flags: u32 = 0x21;
const explore_flags: u32 = 1;
const camp_flags: u32 = 0xa1;
const sea_tech: u32 = 0x2000;
const ocean_tech: u32 = 0x4000;
const sea_wonder: u32 = 1;
const irrigates_anywhere: u32 = 2;
const most_points: i32 = 9999;

fn moves_left_now(gs: &GameState, u: UnitRef) -> i32 {
	let v = Unit::max_move_points(gs, u) - gs.units[u].moves_used;
	v.clamp(0, most_points)
}
fn alive_now(gs: &GameState, u: UnitRef) -> bool {
	Unit::max_hit_points(gs, u) - gs.units[u].damage > 0
}
fn give_orders(cx: &mut Cx<'_>, u: UnitRef, state: i32) {
	Unit::set_state(cx, u, state);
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
	i32::from(tile_of(gs, x, y).get_landmass())
}

fn can_do_job(cx: &mut Cx<'_>, u: UnitRef, job: i32, x: i32, y: i32) -> bool {
	let owner = cx.gs.units[u].owner;
	Player::can_do_worker_job(cx, owner, job, x, y, false)
}

fn step_on(cx: &mut Cx<'_>, u: UnitRef, step: i32) {
	if step > 0 {
		if Unit::step(cx, u, step, false) == 0 {
			return;
		}
		if !alive_now(cx.gs, u) {
			return;
		}
	}
	give_orders(cx, u, no_orders);
}

fn turns_for(gs: &GameState, u: UnitRef, length: i32) -> i32 {
	if length <= 0 {
		return 0;
	}
	let left = moves_left_now(gs, u);
	let most = Unit::max_move_points(gs, u);
	let past = length - left + most - 1;
	checked_div(past, most, "Unit::turns_for") + 1
}

fn holding_place(gs: &mut GameState, u: UnitRef, places: bool) -> bool {
	let (x, y) = (gs.units[u].x, gs.units[u].y);
	if !tile_of(gs, x, y).has_city() && !(places && tile_of(gs, x, y).has_victory_location() != 0) {
		return false;
	}
	if scenario::unit_type(gs, gs.units[u].r#type).ai_strategies & (1 << defence_strategy) != 0 {
		return count_at(gs, Some(u), 3, 1, -1, -1) <= 1;
	}
	let defenders = count_at(gs, Some(u), 3, 1, -1, -1);
	let artillery = count_at(gs, Some(u), 3, 4, -1, -1);
	(artillery as u32)
		.wrapping_add((defenders as u32).wrapping_mul(2))
		.wrapping_add(count_at(gs, Some(u), 3, 0, -1, -1) as u32) as i32
		<= 2
}

/// The trade net's path search for the unit from (x, y) to (tx, ty): its
/// first step, the path's length into `length`.
fn search_from(
	cx: &mut Cx<'_>,
	u: UnitRef,
	x: i32,
	y: i32,
	tx: i32,
	ty: i32,
	flags: u32,
	length: Option<&mut i32>,
) -> i32 {
	let owner = cx.gs.units[u].owner;
	TradeNet::set_unit_path(cx, x, y, tx, ty, Some(u), owner, flags, length)
}
/// The same from where the unit stands.
fn search(cx: &mut Cx<'_>, u: UnitRef, tx: i32, ty: i32, flags: u32, length: &mut i32) -> i32 {
	let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
	search_from(cx, u, x, y, tx, ty, flags, Some(length))
}
/// The same where the original passes no length.
fn path_to(cx: &mut Cx<'_>, u: UnitRef, x: i32, y: i32, flags: u32) -> i32 {
	let (ux, uy) = (cx.gs.units[u].x, cx.gs.units[u].y);
	search_from(cx, u, ux, uy, x, y, flags, None)
}

/// The tiles of the map in index order: (x, y) of index `i`.
fn tile_xy(map: &Map, i: i32) -> (i32, i32) {
	let half = map.width >> 1;
	let (row, column) = ((i & 0xFFFF) / half, (i & 0xFFFF) % half);
	(column * 2 + (row & 1) & 0xFFFF, row & 0xFFFF)
}

/// A landmass's entry of a player's arrays by landmass: none past them, of
/// an edited save's tile or a port without a sea.
fn by_landmass(array: &Option<Vec<i32>>, landmass: i32) -> i32 {
	array
		.as_ref()
		.and_then(|a| a.get(landmass as u32 as usize))
		.copied()
		.unwrap_or(0)
}
fn or_by_landmass(array: &mut Option<Vec<i32>>, landmass: i32, bits: i32) {
	if let Some(entry) = array
		.as_mut()
		.and_then(|a| a.get_mut(landmass as u32 as usize))
	{
		*entry |= bits;
	}
}
/// A tile's city connected for a player: none past the 32, of an edited
/// save's tile (the same).
fn connected_city(t: &Tile, p: i32) -> i16 {
	t.connected_city
		.get(p as u32 as usize)
		.copied()
		.unwrap_or(-1)
}

fn auto_clear(cx: &mut Cx<'_>, u: UnitRef, kind: impl Fn(&Tile) -> bool, job: i32) {
	let mut length = 0;
	let (ux, uy, owner) = (cx.gs.units[u].x, cx.gs.units[u].y, cx.gs.units[u].owner);
	let landmass = landmass_of(cx.gs, ux, uy);
	let owned =
		|gs: &GameState, x: i32, y: i32| i32::from(tile_of(gs, x, y).get_territory()) == owner;
	if kind(tile_of(cx.gs, ux, uy)) && owned(cx.gs, ux, uy) {
		cx.gs.units[u].goto_x = -1;
		cx.gs.units[u].goto_y = -1;
		return Unit::work_simple_job(cx, u, job);
	}
	let step = i32::from(Unit::pop_next_move(cx, u) as i8);
	if step != 0 {
		return step_on(cx, u, step);
	}
	for few_workers in [true, false] {
		let (mut best, mut bx, mut by) = (most_points, -1, -1);
		let mut i = 0;
		while i < i32::from(cx.gs.scenario.map.tile_count) {
			let (x, y) = tile_xy(&cx.gs.scenario.map, i);
			i += 1;
			if landmass_of(cx.gs, x, y) != landmass {
				continue;
			}
			if !owned(cx.gs, x, y) {
				continue;
			}
			let unit = &cx.gs.units[u];
			if few_workers
				&& !(unit.x == x && unit.y == y)
				&& !(unit.goto_x == x && unit.goto_y == y)
				&& Player::workers_at(cx.gs, owner, x, y) > 1
			{
				continue;
			}
			if !kind(tile_of(cx.gs, x, y)) {
				continue;
			}
			let (ux, uy) = (cx.gs.units[u].x, cx.gs.units[u].y);
			if search_from(cx, u, ux, uy, x, y, clear_flags, Some(&mut length)) <= 0 {
				continue;
			}
			let got = length + 1;
			let units = count_units_at(cx.gs, x, y, 2, 0xc, -1, -1);
			let score = ((units + 1) as u32).wrapping_mul(got as u32) as i32;
			length = score;
			if score >= best {
				continue;
			}
			best = score;
			bx = x;
			by = y;
		}
		let map = &cx.gs.scenario.map;
		if bx < 0 || bx >= map.width || by < 0 || by >= map.height {
			continue;
		}
		cx.gs.units[u].goto_x = bx;
		cx.gs.units[u].goto_y = by;
		let step = path_to(cx, u, bx, by, to_site_flags);
		if step != 0 {
			return step_on(cx, u, step);
		}
	}
	give_orders(cx, u, no_orders);
}

impl Unit {
	/// A worker's irrigation of its city's land: toward the nearest tile it
	/// can irrigate on its landmass, by the path from the city, then the job,
	/// by way of the city or a watered tile where it has no path.
	pub fn auto_irrigate(cx: &mut Cx<'_>, unit: UnitRef) {
		let u = unit;
		let mut length = 0;
		let (ux, uy, owner) = (cx.gs.units[u].x, cx.gs.units[u].y, cx.gs.units[u].owner);
		let landmass = i32::from(cx.gs.tiles[tile_at(cx.gs, ux, uy)].get_landmass());
		let city = find_city(cx.gs, cx.gs.units[u].ai_city);
		let Some(city) = city.filter(|&city| City::requires_improvement_to_grow(cx.gs, city) == -1)
		else {
			return give_orders(cx, u, no_orders);
		};
		let (cx_, cy_) = (
			i32::from(cx.gs.cities[city].x),
			i32::from(cx.gs.cities[city].y),
		);
		if !Player::knows_tech_with_flags(cx.gs, owner, irrigates_anywhere)
			&& !Map::near_fresh_water(cx.gs, cx_, cy_, true)
		{
			return give_orders(cx, u, no_orders);
		}
		let (gx, gy) = (cx.gs.units[u].goto_x, cx.gs.units[u].goto_y);
		if !cx.gs.scenario.map.in_bounds(gx, gy) {
			let (mut best, mut bx, mut by) = (most_points, -1, -1);
			let mut i = 0;
			while i < i32::from(cx.gs.scenario.map.tile_count) {
				let (x, y) = tile_xy(&cx.gs.scenario.map, i);
				i += 1;
				if i32::from(cx.gs.tiles[tile_at(cx.gs, x, y)].get_landmass()) != landmass {
					continue;
				}
				if !can_do_job(cx, u, irrigation_job, x, y) {
					continue;
				}
				if search_from(cx, u, cx_, cy_, x, y, site_flags, Some(&mut length)) <= 0 {
					continue;
				}
				let got = length;
				if got >= best {
					continue;
				}
				best = got;
				bx = x;
				by = y;
			}
			let map = &cx.gs.scenario.map;
			if bx < 0 || bx >= map.width || by < 0 || by >= map.height {
				return give_orders(cx, u, no_orders);
			}
			cx.gs.units[u].goto_x = bx;
			cx.gs.units[u].goto_y = by;
		}
		if can_do_job(cx, u, irrigation_job, ux, uy) || cx.gs.units[u].job == irrigation_job {
			return Unit::work_simple_job(cx, u, irrigation_job);
		}
		let mut step = i32::from(Unit::pop_next_move(cx, u) as i8);
		if step == 0 {
			let mut to_city = false;
			if ux != cx_ || uy != cy_ {
				let here = tile_of(cx.gs, ux, uy);
				to_city = here.has_irrigation(0) != 0
					|| (tile_of(cx.gs, ux, uy).has_city()
						&& Map::near_fresh_water(cx.gs, ux, uy, true));
			}
			step = if to_city {
				path_to(cx, u, cx_, cy_, to_city_flags)
			} else {
				let (gx, gy) = (cx.gs.units[u].goto_x, cx.gs.units[u].goto_y);
				path_to(cx, u, gx, gy, to_site_flags)
			};
		}
		step_on(cx, u, step);
	}

	/// A worker's trade routes: its road or railroad where it is headed, else
	/// toward a resource of its owner's land that its nearest city lacks,
	/// then another city of its owner's not connected to that one. First
	/// passes skip targets another worker is routing to (0x0046298f,
	/// 0x00462bec); fallback passes repeat without that filter (0x00462e2b,
	/// 0x0046306b).
	pub fn auto_trade_routes(cx: &mut Cx<'_>, unit: UnitRef) {
		let u = unit;
		let mut length = 0;
		let (ux, uy, owner) = (cx.gs.units[u].x, cx.gs.units[u].y, cx.gs.units[u].owner);
		let landmass = i32::from(cx.gs.tiles[tile_at(cx.gs, ux, uy)].get_landmass());
		let (gx, gy) = (cx.gs.units[u].goto_x, cx.gs.units[u].goto_y);
		if cx.gs.scenario.map.in_bounds(gx, gy) {
			if can_do_job(cx, u, road_job, ux, uy) || cx.gs.units[u].job == road_job {
				return Unit::work_simple_job(cx, u, road_job);
			}
			if can_do_job(cx, u, railroad_job, ux, uy) || cx.gs.units[u].job == railroad_job {
				return Unit::work_simple_job(cx, u, railroad_job);
			}
		}
		let city = nearest_city(cx.gs, ux, uy, owner, landmass, M32 as i32, M32 as i32, None);
		let Some(city) = city else {
			return give_orders(cx, u, no_orders);
		};
		let (cx_, cy_) = (
			i32::from(cx.gs.cities[city].x),
			i32::from(cx.gs.cities[city].y),
		);
		let connected =
			|gs: &mut GameState, x: i32, y: i32| TradeNet::tile_connected(gs, city, x, y);
		let go = |cx: &mut Cx<'_>, tx: i32, ty: i32| {
			let (ux, uy) = (cx.gs.units[u].x, cx.gs.units[u].y);
			if connected(cx.gs, ux, uy) {
				cx.gs.units[u].goto_x = tx;
				cx.gs.units[u].goto_y = ty;
				return path_to(cx, u, tx, ty, to_target_flags);
			}
			cx.gs.units[u].goto_x = -1;
			cx.gs.units[u].goto_y = -1;
			path_to(cx, u, cx_, cy_, to_nearest_flags)
		};
		let no_worker_goes =
			|gs: &mut GameState, x: i32, y: i32| Player::route_workers_to(gs, owner, x, y) == 0;
		let resource_target = |cx: &mut Cx<'_>, length: &mut i32, unrouted: bool| -> i32 {
			let (mut best, mut bx, mut by) = (most_points, -1, -1);
			let mut i = 0;
			while i < i32::from(cx.gs.scenario.map.tile_count) {
				let (x, y) = tile_xy(&cx.gs.scenario.map, i);
				i += 1;
				if i32::from(cx.gs.tiles[tile_at(cx.gs, x, y)].get_landmass()) != landmass {
					continue;
				}
				if i32::from(tile_of(cx.gs, x, y).get_territory()) != owner {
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
				if search_from(cx, u, cx_, cy_, x, y, route_flags, Some(&mut *length)) <= 0 {
					continue;
				}
				let mut got = *length;
				if !City::has_resource(cx.gs, city, resource) {
					got /= 2;
					*length = got;
				}
				if got >= best {
					continue;
				}
				best = got;
				bx = x;
				by = y;
			}
			if !cx.gs.scenario.map.in_bounds(bx, by) {
				return 0;
			}
			go(cx, bx, by)
		};
		let city_target = |cx: &mut Cx<'_>, length: &mut i32, unrouted: bool| -> i32 {
			let mut best = most_points;
			let mut found = None;
			let mut id = 0;
			while id <= cx.gs.city_list.last {
				let at = id;
				id += 1;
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
				if search_from(cx, u, cx_, cy_, ox, oy, route_flags, Some(&mut *length)) <= 0 {
					continue;
				}
				let got = *length;
				if got >= best {
					continue;
				}
				best = got;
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
		let mut step = i32::from(Unit::pop_next_move(cx, u) as i8);
		let (gx, gy) = (cx.gs.units[u].goto_x, cx.gs.units[u].goto_y);
		if step == 0 && cx.gs.scenario.map.in_bounds(gx, gy) {
			let home = i32::from(tile_of(cx.gs, gx, gy).get_territory()) == owner;
			step = path_to(cx, u, gx, gy, if home { home_flags } else { abroad_flags });
		}
		if step == 0 {
			step = resource_target(cx, &mut length, true);
		}
		if step == 0 {
			step = city_target(cx, &mut length, true);
		}
		if step == 0 {
			step = resource_target(cx, &mut length, false);
		}
		if step == 0 {
			step = city_target(cx, &mut length, false);
		}
		step_on(cx, u, step);
	}

	/// A worker's clearing of its owner's land on its landmass: the forest,
	/// the jungle and marsh, or the pollution and craters, where it stands,
	/// else toward the nearest such tile, first of those with few workers
	/// headed there.
	pub fn auto_clear_forest(cx: &mut Cx<'_>, unit: UnitRef) {
		auto_clear(cx, unit, |t| t.terrain_type() == forest, clear_forest_job);
	}

	/// The same of jungle and marsh.
	pub fn auto_clear_swamp(cx: &mut Cx<'_>, unit: UnitRef) {
		auto_clear(
			cx,
			unit,
			|t| t.terrain_type() == jungle || t.terrain_type() == marsh,
			clear_swamp_job,
		);
	}

	/// The same of pollution and craters.
	pub fn auto_clear_pollution(cx: &mut Cx<'_>, unit: UnitRef) {
		auto_clear(
			cx,
			unit,
			|t| t.has_pollution_or_craters(0) != 0,
			clear_pollution_job,
		);
	}

	/// A worker's work on its city's best tile (the city's slot of it), its
	/// job there or the way to it.
	pub fn auto_city_tiles(cx: &mut Cx<'_>, unit: UnitRef) {
		let u = unit;
		let mut dx = 0;
		let mut dy = 0;
		let Some(city) = find_city(cx.gs, cx.gs.units[u].ai_city) else {
			return give_orders(cx, u, no_orders);
		};
		let exact = |gs: &GameState| {
			let shifted = gs.units[u].status >> 4;
			(shifted & !0xff) | (!shifted & 1)
		};
		let e = exact(cx.gs);
		let slot = City::best_worker_tile(cx, city, Some(u), e);
		if slot == 0 {
			return give_orders(cx, u, no_orders);
		}
		neighbor_offset(slot, &mut dx, &mut dy);
		let map = &cx.gs.scenario.map;
		let x = map.wrap_x(i32::from(cx.gs.cities[city].x) + dx);
		let y = map.wrap_y(i32::from(cx.gs.cities[city].y) + dy);
		if x < 0 || x >= map.width || y < 0 || y >= map.height {
			return give_orders(cx, u, no_orders);
		}
		if cx.gs.units[u].x == x && cx.gs.units[u].y == y {
			cx.gs.units[u].goto_x = -1;
			cx.gs.units[u].goto_y = -1;
			let (ux, uy) = (cx.gs.units[u].x, cx.gs.units[u].y);
			let e = exact(cx.gs);
			let state = City::instruct_worker(cx, city, ux, uy, e, None);
			return Unit::work_simple_job(cx, u, state - 2);
		}
		let mut step = i32::from(Unit::pop_next_move(cx, u) as i8);
		if step == 0 {
			cx.gs.units[u].goto_x = x;
			cx.gs.units[u].goto_y = y;
			step = path_to(cx, u, x, y, to_site_flags);
		}
		step_on(cx, u, step);
	}

	/// A hurt unit's way to healing: fortified where it heals in a city, else
	/// toward its owner's nearest city it reaches in time (in the turns of its
	/// damage where an enemy is near), else fortified where it heals, else
	/// toward the nearest tile where it heals, near it and then anywhere.
	pub fn go_heal(cx: &mut Cx<'_>, unit: UnitRef) {
		let u = unit;
		let mut length = 0;
		let mut dx = 0;
		let mut dy = 0;
		let (ux, uy) = (cx.gs.units[u].x, cx.gs.units[u].y);
		tile_of(cx.gs, ux, uy).get_landmass();
		let heals = |gs: &GameState, x: i32, y: i32| Unit::can_heal_at(gs, u, x, y);
		if heals(cx.gs, ux, uy) && tile_of(cx.gs, ux, uy).has_city() {
			return give_orders(cx, u, Unit::fortified);
		}
		let step = i32::from(Unit::pop_next_move(cx, u) as i8);
		if step != 0 {
			return step_on(cx, u, step);
		}
		let owner = cx.gs.units[u].owner;
		let (ux, uy) = (cx.gs.units[u].x, cx.gs.units[u].y);
		let mut unread = 0;
		let urgent = cx.gs.units[u].damage > 1
			|| Player::find_enemy_near(
				cx.gs,
				owner,
				ux as u32,
				uy as u32,
				true,
				true,
				false,
				true,
				true,
				enemy_near_flags,
				&mut unread,
			) as u8
				!= 0;
		{
			let mut best = most_points;
			let mut found = None;
			let mut id = 0;
			while id <= cx.gs.city_list.last {
				let at = id;
				id += 1;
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
				if search(cx, u, x, y, heal_flags, &mut length) <= 0 {
					continue;
				}
				let limit = if urgent { cx.gs.units[u].damage } else { 0 };
				let got = length;
				if turns_for(cx.gs, u, got) > limit || got >= best {
					continue;
				}
				best = got;
				found = Some(city);
			}
			if let Some(found) = found {
				let (fx, fy) = (
					i32::from(cx.gs.cities[found].x),
					i32::from(cx.gs.cities[found].y),
				);
				let step = path_to(cx, u, fx, fy, to_nearest_flags);
				if step != 0 {
					return step_on(cx, u, step);
				}
			}
		}
		let (ux, uy) = (cx.gs.units[u].x, cx.gs.units[u].y);
		if heals(cx.gs, ux, uy) {
			return give_orders(cx, u, Unit::fortified);
		}
		let go_best = |cx: &mut Cx<'_>, length: &mut i32, places: &[(i32, i32)]| -> i32 {
			let (mut best, mut bx, mut by) = (most_points, -1, -1);
			for &(x, y) in places {
				if !heals(cx.gs, x, y) || search(cx, u, x, y, heal_flags, length) <= 0 {
					continue;
				}
				let got = *length;
				if got >= best {
					continue;
				}
				best = got;
				bx = x;
				by = y;
			}
			let map = &cx.gs.scenario.map;
			if bx < 0 || bx >= map.width || by < 0 || by >= map.height {
				return 0;
			}
			path_to(cx, u, bx, by, to_nearest_flags)
		};
		let mut near = Vec::new();
		for k in 1..0x51 {
			neighbor_offset(k, &mut dx, &mut dy);
			let map = &cx.gs.scenario.map;
			let x = wrap_coord(ux + dx, map.width, map.wrap_flags & Map::wraps_x != 0) & 0xFFFF;
			let y = wrap_coord(uy + dy, map.height, map.wrap_flags & Map::wraps_y != 0) & 0xFFFF;
			if x < map.width && y < map.height {
				near.push((x, y));
			}
		}
		let mut step = go_best(cx, &mut length, &near);
		if step == 0 {
			let map = &cx.gs.scenario.map;
			let everywhere: Vec<(i32, i32)> = (0..i32::from(map.tile_count))
				.map(|i| tile_xy(map, i))
				.collect();
			step = go_best(cx, &mut length, &everywhere);
		}
		step_on(cx, u, step);
	}

	/// A unit's flight from danger: fortified in a city it defends or that
	/// has defenders, else toward its owner's cities, defended ones first,
	/// within a turn and then at any distance.
	pub fn flee(cx: &mut Cx<'_>, unit: UnitRef) {
		let u = unit;
		let mut length = 0;
		let in_city = |gs: &GameState| {
			let (x, y) = (gs.units[u].x, gs.units[u].y);
			tile_of(gs, x, y).has_city()
		};
		if in_city(cx.gs)
			&& (Unit::defence_strength(cx.gs, u) > 0 || count_at(cx.gs, Some(u), 6, -1, 0, -1) > 0)
		{
			return give_orders(cx, u, Unit::fortified);
		}
		let step = i32::from(Unit::pop_next_move(cx, u) as i8);
		if step != 0 {
			return step_on(cx, u, step);
		}
		let owner = cx.gs.units[u].owner;
		let go_city = |cx: &mut Cx<'_>,
		               length: &mut i32,
		               defended: bool,
		               flags: u32,
		               within_turn: bool|
		 -> i32 {
			let (mut best, mut bx, mut by) = (most_points, -1, -1);
			let mut id = 0;
			while id <= cx.gs.city_list.last {
				let at = id;
				id += 1;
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
					&& Unit::defence_strength(cx.gs, u) == 0
					&& count_units_at(cx.gs, x, y, 6, -1, 0, -1) == 0
				{
					continue;
				}
				if search(cx, u, x, y, flags, length) <= 0 {
					continue;
				}
				let got = *length;
				if within_turn && turns_for(cx.gs, u, got) > 1 {
					continue;
				}
				if got >= best {
					continue;
				}
				best = got;
				bx = x;
				by = y;
			}
			let map = &cx.gs.scenario.map;
			let off = if within_turn {
				!map.in_bounds(bx, by)
			} else {
				bx < 0 || bx >= map.width || by < 0 || by >= map.height
			};
			if off {
				return 0;
			}
			path_to(cx, u, bx, by, flags | 0x100)
		};
		let mut step = go_city(cx, &mut length, true, 0x201, true);
		if step == 0 {
			step = go_city(cx, &mut length, true, 0x801, false);
		}
		if step == 0 {
			step = go_city(cx, &mut length, true, 0x201, false);
		}
		if step == 0 {
			if in_city(cx.gs) {
				return give_orders(cx, u, Unit::fortified);
			}
			step = go_city(cx, &mut length, false, 0x801, false);
			if step == 0 {
				step = go_city(cx, &mut length, false, 0x201, false);
			}
		}
		step_on(cx, u, step);
	}

	/// A raider's turn: holding a place it must, seeking cities, victory
	/// locations and colonies, then an enemy's weak tile near it, else the
	/// nearest enemy's connected tradable resource it also sees, which it
	/// pillages once there.
	pub fn raid(cx: &mut Cx<'_>, unit: UnitRef) {
		let u = unit;
		let mut length = 0;
		let mut dx = 0;
		let mut dy = 0;
		let (ux, uy, owner) = (cx.gs.units[u].x, cx.gs.units[u].y, cx.gs.units[u].owner);
		let landmass = landmass_of(cx.gs, ux, uy);
		let step = i32::from(Unit::pop_next_move(cx, u) as i8);
		if step != 0 {
			return step_on(cx, u, step);
		}
		let places = cx.gs.game.flags & victory_location_victory != 0;
		if holding_place(cx.gs, u, places) {
			return give_orders(cx, u, no_orders);
		}
		let step = Unit::ai_seek_city(cx, u, 0, 1);
		if step != 0 {
			return step_on(cx, u, step);
		}
		if places {
			let step = Unit::ai_seek_victory_location(cx, u, 0, 1);
			if step != 0 {
				return step_on(cx, u, step);
			}
		}
		let step = Unit::seek_colony(cx, u, 0, 1);
		if step != 0 {
			return step_on(cx, u, step);
		}
		let enemy = |gs: &mut GameState, p: i32, by_contact: bool| {
			Unit::is_enemy_of_player(gs, u, p, u32::from(by_contact)) != 0
		};
		for k in 1..0x51 {
			neighbor_offset(k, &mut dx, &mut dy);
			let (ux, uy) = (cx.gs.units[u].x, cx.gs.units[u].y);
			let map = &cx.gs.scenario.map;
			let x = map.wrap_x(ux + dx) & 0xFFFF;
			let y = map.wrap_y(uy + dy) & 0xFFFF;
			if x >= map.width || y >= map.height {
				continue;
			}
			if landmass_of(cx.gs, x, y) != landmass {
				continue;
			}
			let holder = holder_at(cx.gs, x, y, owner, true);
			if holder == -1 || !enemy(cx.gs, holder, false) {
				continue;
			}
			if Fighter::eval_tile_vulnerability(cx, u, x, y) != 0x400 {
				continue;
			}
			if search(cx, u, x, y, raid_flags, &mut length) <= 0 {
				continue;
			}
			if turns_for(cx.gs, u, length) > 1 {
				continue;
			}
			let step = path_to(cx, u, x, y, raid_flags | 0x100);
			if step != 0 {
				return step_on(cx, u, step);
			}
			break;
		}
		let (mut best, mut bx, mut by) = (most_points, -1, -1);
		let mut i = 0;
		while i < i32::from(cx.gs.scenario.map.tile_count) {
			let (x, y) = tile_xy(&cx.gs.scenario.map, i);
			i += 1;
			if landmass_of(cx.gs, x, y) != landmass {
				continue;
			}
			let mut holder = i32::from(tile_of(cx.gs, x, y).get_territory());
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
			if cx.gs.units[u].x == x && cx.gs.units[u].y == y {
				bx = x;
				by = y;
				break;
			}
			if search(cx, u, x, y, raid_flags, &mut length) <= 0 {
				continue;
			}
			let mut got = length;
			if scenario::resource(cx.gs, resource).is_luxury() {
				got = (got as u32).wrapping_mul(4) as i32;
				length = got;
			}
			if got >= best {
				continue;
			}
			best = got;
			bx = x;
			by = y;
		}
		let map = &cx.gs.scenario.map;
		if bx < 0 || bx >= map.width || by < 0 || by >= map.height {
			return give_orders(cx, u, no_orders);
		}
		let (ux, uy) = (cx.gs.units[u].x, cx.gs.units[u].y);
		if ux == bx && uy == by {
			let r#type = cx.gs.units[u].r#type;
			if scenario::unit_type(cx.gs, r#type).actions[UnitType::special_actions as usize]
				& pillage_action
				!= 0
				&& Unit::can_pillage(cx.gs, u, ux, uy)
				&& Unit::ai_pillage_value(cx.gs, u, ux, uy) > 0
			{
				Unit::set_escortee(cx, u, -1);
				return Unit::attack_tile(cx, u, ux, uy, false);
			}
			return give_orders(cx, u, no_orders);
		}
		let hp = Unit::max_hit_points(cx.gs, u) - cx.gs.units[u].damage;
		if hp <= 1 {
			return give_orders(cx, u, no_orders);
		}
		let step = path_to(cx, u, bx, by, raid_flags | 0x100);
		step_on(cx, u, step);
	}

	/// An explorer's turn: a computer's attacker first seeks cities, victory
	/// locations, colonies, escortees, weak tiles and camps near it; then any
	/// explorer the unexplored tiles near it, else the nearest tile at the
	/// frontier of what its owner has explored on its landmass; with none,
	/// the landmass marked explored for its owner (and for ships, by sea).
	pub fn explore_turn(cx: &mut Cx<'_>, unit: UnitRef) {
		let u = unit;
		let mut dx = 0;
		let mut dy = 0;
		let mut length = 0;
		let r#type = cx.gs.units[u].r#type;
		let owner = cx.gs.units[u].owner;
		let class = scenario::unit_type(cx.gs, r#type).unit_class;
		let (ux, uy) = (cx.gs.units[u].x, cx.gs.units[u].y);
		let port = if class == UnitType::sea {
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
		let strategic = s & (1 << offence_strategy | 1 << defence_strategy) != 0;
		if !person
			&& strategic
			&& by_landmass(&player(cx.gs, owner as u32).unknown_1600, landmass) & 3 != 0
		{
			return give_orders(cx, u, no_orders);
		}
		let fearless = Unit::has_ability(cx.gs, u, 0x11);
		let mut unread = 0;
		if Player::find_enemy_near(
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
			return give_orders(cx, u, no_orders);
		}
		if cx.gs.units[u].damage > 0 {
			if Unit::can_heal_at(cx.gs, u, ux, uy) {
				return Unit::skip_turn(cx.gs, u);
			}
			if !person {
				return give_orders(cx, u, no_orders);
			}
		}
		let mut step = i32::from(Unit::pop_next_move(cx, u) as i8);
		let attacker = !person && Unit::attack_strength(cx.gs, u) > 0 && class == UnitType::land;
		let explored =
			|gs: &GameState, x: i32, y: i32| tile_of(gs, x, y).explored & bit(owner_id) != 0;
		let around =
			|gs: &GameState, k: i32, from_x: i32, from_y: i32, dx: &mut i32, dy: &mut i32| {
				neighbor_offset(k, dx, dy);
				let map = &gs.scenario.map;
				(map.wrap_x(from_x + *dx), map.wrap_y(from_y + *dy))
			};
		if attacker && step == 0 {
			let places = cx.gs.game.flags & victory_location_victory != 0;
			if Unit::defence_strength(cx.gs, u) > 0 && holding_place(cx.gs, u, places) {
				return give_orders(cx, u, no_orders);
			}
			if places {
				step = Unit::ai_seek_victory_location(cx, u, 0, 0x12);
			}
			if step == 0 {
				step = Unit::ai_seek_city(cx, u, 0, 0xc);
			}
			if step == 0 {
				step = Unit::seek_colony(cx, u, 0, 6);
			}
			if step == 0 && strategic && Unit::seek_escortee(cx, u, 0xd, 0, 0, 0) {
				return;
			}
			let mut k = 1;
			while step == 0 && k < 0x51 {
				let (ux, uy) = (cx.gs.units[u].x, cx.gs.units[u].y);
				let (x, y) = around(cx.gs, k, ux, uy, &mut dx, &mut dy);
				k += 1;
				let (x, y) = (x & 0xFFFF, y & 0xFFFF);
				let map = &cx.gs.scenario.map;
				if x >= map.width || y >= map.height || landmass_of(cx.gs, x, y) != landmass {
					continue;
				}
				let holder = holder_at(cx.gs, x, y, owner, true);
				if holder == -1 || Unit::is_enemy_of_player(cx.gs, u, holder, 0) == 0 {
					continue;
				}
				if Fighter::eval_tile_vulnerability(cx, u, x, y) != 0x400 {
					continue;
				}
				if search(cx, u, x, y, raid_flags, &mut length) <= 0 {
					continue;
				}
				if turns_for(cx.gs, u, length) > 1 {
					continue;
				}
				step = path_to(cx, u, x, y, raid_flags | 0x100);
				break;
			}
			if step == 0 {
				let (mut best, mut bx, mut by) = (0, -1, -1);
				for k in 1..0x51 {
					let (ux, uy) = (cx.gs.units[u].x, cx.gs.units[u].y);
					let (x, y) = around(cx.gs, k, ux, uy, &mut dx, &mut dy);
					let (x, y) = (x & 0xFFFF, y & 0xFFFF);
					let map = &cx.gs.scenario.map;
					if x >= map.width || y >= map.height || landmass_of(cx.gs, x, y) != landmass {
						continue;
					}
					if tile_of(cx.gs, x, y).has_camp(0) == 0 {
						continue;
					}
					let value = Fighter::eval_tile_vulnerability(cx, u, x, y);
					let race = player(cx.gs, owner as u32).race;
					let aggression =
						scenario::civilization(cx.gs, race).effective_aggression(cx.gs);
					if value < ((aggression as u32).wrapping_mul(8).wrapping_add(0x100)) as i32
						|| value <= best
					{
						continue;
					}
					if search(cx, u, x, y, camp_flags, &mut length) <= 0 {
						continue;
					}
					if turns_for(cx.gs, u, length) > 4 {
						continue;
					}
					best = value;
					bx = x;
					by = y;
				}
				let map = &cx.gs.scenario.map;
				if bx >= 0 && bx < map.width && by >= 0 && by < map.height {
					step = path_to(cx, u, bx, by, camp_flags | 0x100);
				}
			}
		}
		if step != 0 {
			return step_on(cx, u, step);
		}
		let land = class == UnitType::land;
		let flags = if land {
			explore_land_flags
		} else {
			explore_flags
		};
		let may_explore = |gs: &GameState, x: i32, y: i32| {
			if holder_at(gs, x, y, -1, true) != -1 || !explored(gs, x, y) {
				return false;
			}
			let terrain = || tile_of(gs, x, y).terrain_type();
			if Unit::has_ability(gs, u, UnitType::sinks_at_sea as i32)
				&& !Player::knows_tech_with_flags(gs, owner, sea_tech)
				&& Player::count_wonders_with_flag(gs, owner, sea_wonder, None) == 0
				&& terrain() == sea_terrain
			{
				return false;
			}
			if Unit::has_ability(gs, u, UnitType::sinks_in_ocean as i32)
				&& !Player::knows_tech_with_flags(gs, owner, ocean_tech)
				&& terrain() == ocean_terrain
			{
				return false;
			}
			let territory = i32::from(tile_of(gs, x, y).get_territory());
			territory <= 0 || territory == owner
		};
		{
			let (mut best, mut bx, mut by) = (0, -1, -1);
			for k in 1..0x31 {
				let (ux, uy) = (cx.gs.units[u].x, cx.gs.units[u].y);
				let (x, y) = around(cx.gs, k, ux, uy, &mut dx, &mut dy);
				let (x, y) = (x & 0xFFFF, y & 0xFFFF);
				let map = &cx.gs.scenario.map;
				if x >= map.width
					|| y >= map.height
					|| landmass_of(cx.gs, x, y) != landmass
					|| !may_explore(cx.gs, x, y)
				{
					continue;
				}
				let mut score = 0;
				if land && tile_of(cx.gs, x, y).has_goody_hut(0) != 0 {
					score = 0x100;
				}
				for j in 1..9 {
					let (nx, ny) = around(cx.gs, j, x, y, &mut dx, &mut dy);
					let map = &cx.gs.scenario.map;
					if nx < 0 || nx >= map.width || ny < 0 || ny >= map.height {
						continue;
					}
					if land && tile_of(cx.gs, nx, ny).has_goody_hut(0) != 0 {
						score += 0x20;
					}
					if !explored(cx.gs, nx, ny) {
						score += 1;
					}
				}
				if score > 0 {
					score += cx.gs.game.random.draw(4) & 0xFFFF;
					let terrain = tile_of(cx.gs, x, y).terrain_type();
					if terrain == hills {
						score += 1;
					}
					if tile_of(cx.gs, x, y).terrain_type() == mountains {
						score += 2;
					}
					if Map::sea_direction(cx.gs, x, y, M32 as i32, None, None) {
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
				if search(cx, u, x, y, flags, &mut length) <= 0 {
					continue;
				}
				if turns_for(cx.gs, u, length) > 1 {
					continue;
				}
				best = score;
				bx = x;
				by = y;
			}
			let map = &cx.gs.scenario.map;
			if bx >= 0 && bx < map.width && by >= 0 && by < map.height {
				let next = path_to(cx, u, bx, by, flags | 0x100);
				if next != 0 {
					return step_on(cx, u, next);
				}
			}
		}
		let (mut best, mut bx, mut by) = (most_points, -1, -1);
		let mut i = 0;
		while i < i32::from(cx.gs.scenario.map.tile_count) {
			let (x, y) = tile_xy(&cx.gs.scenario.map, i);
			i += 1;
			if landmass_of(cx.gs, x, y) != landmass || !may_explore(cx.gs, x, y) {
				continue;
			}
			let mut frontier = false;
			for j in 1..0x19 {
				neighbor_offset(j, &mut dx, &mut dy);
				let map = &cx.gs.scenario.map;
				let nx = wrap_coord(x + dx, map.width, map.wrap_flags & Map::wraps_x != 0);
				let ny = wrap_coord(y + dy, map.height, map.wrap_flags & Map::wraps_y != 0);
				if nx < 0
					|| nx >= map.width
					|| ny < 0
					|| ny >= map.height
					|| explored(cx.gs, nx, ny)
				{
					continue;
				}
				if tile_of(cx.gs, x, y).sight_mask & (1u32 << j) != 0 {
					frontier = true;
				}
			}
			if !frontier {
				continue;
			}
			if search(cx, u, x, y, flags, &mut length) <= 0 {
				continue;
			}
			let got = length;
			if got >= best {
				continue;
			}
			best = got;
			bx = x;
			by = y;
		}
		let map = &cx.gs.scenario.map;
		if bx >= 0 && bx < map.width && by >= 0 && by < map.height {
			let next = path_to(cx, u, bx, by, flags | 0x100);
			return step_on(cx, u, next);
		}
		let p = &mut cx.gs.players[owner as u32 as usize];
		or_by_landmass(&mut p.unknown_1604, landmass, 1);
		if !land {
			let gs = &*cx.gs;
			if !Unit::has_ability(gs, u, UnitType::sinks_at_sea as i32)
				|| Player::knows_tech_with_flags(gs, owner, sea_tech)
				|| Player::count_wonders_with_flag(gs, owner, sea_wonder, None) != 0
			{
				let p = &mut cx.gs.players[owner as u32 as usize];
				or_by_landmass(&mut p.unknown_1604, landmass, 2);
			}
			let gs = &*cx.gs;
			if Unit::has_ability(gs, u, UnitType::sinks_in_ocean as i32)
				&& !Player::knows_tech_with_flags(gs, owner, ocean_tech)
			{
				return give_orders(cx, u, no_orders);
			}
			let p = &mut cx.gs.players[owner as u32 as usize];
			or_by_landmass(&mut p.unknown_1604, landmass, 4);
		}
		give_orders(cx, u, no_orders);
	}
}
