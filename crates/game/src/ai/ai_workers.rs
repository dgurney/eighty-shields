//! Worker automation, the city's choice of a worker's job on a tile (its slot
//! 0x3c) and of the tile to work (slot 0x40), whether irrigating a tile pays
//! more than mining it and whether changing its terrain pays, the player's
//! counts of workers bound for a tile, and the terraformers' move function
//! (strategy bit 12), which the AI's workers and a person's automated ones go
//! through.
//!
//! The original keeps the offsets that neighbor_offset gives and the length
//! that the path search gives in its frame; here they are locals.

use crate::biq::tech::Tech;
use std::collections::HashMap;

use civ3_base::x86::{bit, checked_div, ftol};

use crate::biq::unit_type::UnitPrototype;
use crate::biq::worker_job::TerraformImprovement;
use crate::city::{City, CityRef};
use crate::map::map::{city_at, neighbor_offset};
use crate::map::map_queries::nearest_city;
use crate::map::occupancy::count_units_at;
use crate::map::{Civ3World, Tile, TileRef, wrap_coord};
use crate::net::multiplayer::is_multiplayer;
use crate::path_manager::PathManager;
use crate::player::Leader;
use crate::source_literals as game_literals;
use crate::state::game::player_is_human;
use crate::state::{Cx, GameState, find_city, find_unit, scenario};
use crate::unit::{Unit, UnitRef};

use super::ai_units::landmass_tiles;
use super::player_ai::landmass_count;

const FLOAT_1_COMMERCE: f32 = 1.0;
const FLOAT_4_IRRIGATION: f32 = 4.0;
const FLOAT_4_MINING: f32 = 4.0;

// The TFRM jobs (biq::TerraformImprovement) and their unit orders.
const JOB_MINE: i32 = TerraformImprovement::MINE;
const JOB_IRRIGATE: i32 = TerraformImprovement::IRRIGATION;
const JOB_FORTRESS: i32 = TerraformImprovement::FORTRESS;
const JOB_ROAD: i32 = TerraformImprovement::ROAD;
const JOB_RAILROAD: i32 = TerraformImprovement::RAILROAD;
const JOB_CLEAN: i32 = TerraformImprovement::CLEAR_DAMAGE;
const JOB_RADAR_TOWER: i32 = TerraformImprovement::RADAR_TOWER;
const JOB_BARRICADE: i32 = TerraformImprovement::BARRICADE;
// The worker actions (PRTO actions[2]) by which a unit may do a job, as
// the city's instruction asks for them.
const CAN_ROAD: u32 = 1 << 2;
const CAN_RAILROAD: u32 = 1 << 3;
const CAN_MINE: u32 = 1 << 5;
const CAN_IRRIGATE: u32 = 1 << 6;
const CAN_CLEAR_FOREST: u32 = 1 << 7;
const CAN_CLEAR_WETLANDS: u32 = 1 << 8;
const CAN_CLEAN: u32 = 1 << 10;
const CAN_RADAR_TOWER: u32 = 1 << 14;
const CAN_BARRICADE: u32 = 1 << 16;
// The city's area: its 21 tiles, by map_neighbor_index.
const AREA: i32 = 21;
// The flags of the enemy scan of the workers.
const SCAN_WORKER: i32 = 0x31;
// Below this food surplus workers irrigate toward water.
const FOOD_SURPLUS_LOW: i32 = 2;
// The path search's flags (PathManager::compute_path): to go, to measure a
// road, to measure a route along roads.
const PATH_GO: u32 = 1;
const PATH_ROAD: u32 = 0x21;
const PATH_ROUTE: u32 = 0x41;

fn human(gs: &GameState, player: i32) -> bool {
	player_is_human(gs, gs.players[player as usize].id)
}
fn in_map(map: &Civ3World, x: i32, y: i32) -> bool {
	x >= 0 && x < map.width && y >= 0 && y < map.height
}
// The value the original pushes for a worker's freedom to change terrain:
// the unit's status shifted right by 4 with its low byte 1 where bit 4 is
// clear, else 0; its callees test the low byte.
fn terrain_flag(gs: &GameState, unit: UnitRef) -> u32 {
	let s = gs.units[unit].status >> 4;
	(s & 0xffff_ff00) | (!s & 1)
}
fn terrain_kind(gs: &GameState, tile: TileRef) -> i32 {
	gs.tiles[tile].terrain_type()
}
fn tile_at(gs: &GameState, x: i32, y: i32) -> TileRef {
	gs.scenario.map.tile_at(gs, x, y)
}
fn city_xy(gs: &GameState, city: CityRef) -> (i32, i32) {
	let city_data = &gs.cities[city];
	(i32::from(city_data.x), i32::from(city_data.y))
}
fn unit_xy(gs: &GameState, unit: UnitRef) -> (i32, i32) {
	(gs.units[unit].x, gs.units[unit].y)
}
/// The enemy scan of the workers, whose found unit no caller asks for.
fn enemy_near(gs: &mut GameState, player: i32, x: i32, y: i32, at_war_only: bool) -> bool {
	let mut found = 0;
	Leader::ai_check_for_enemy(
		gs,
		player,
		x as u32,
		y as u32,
		true,
		at_war_only,
		false,
		true,
		false,
		SCAN_WORKER,
		&mut found,
	) as u8
		!= 0
}

impl City {
	/// The tile of the city's area (its index 1 to 20) that a worker should
	/// go to (slot 0x40), or 0: one with a job (ai_terraform_mission) that no more
	/// than one other worker of the owner works or is bound for and no enemy
	/// is near, the first with pollution at once, else the best by its
	/// irrigation, mining and road (map's values of them) and, for an
	/// airfield, the defence its terrain gives over the radar towers near
	/// it; irrigation away from fresh water counts twice where the owner may
	/// irrigate so.
	pub fn ai_base_terraform(
		cx: &mut Cx<'_>,
		city: CityRef,
		unit: Option<UnitRef>,
		exact: u32,
	) -> i32 {
		let owner = i32::from(cx.gs.cities[city].owner);
		let mut best = 0;
		let mut choice = 0;
		let mut workers_at = Leader::worker_counts(owner);
		for i in 1..AREA {
			let (mut dx, mut dy) = neighbor_offset(i);
			let (cx0, cy0) = city_xy(cx.gs, city);
			let x = cx.gs.scenario.map.wrap_x(cx0 + dx);
			let y = cx.gs.scenario.map.wrap_y(cy0 + dy);
			let city_owner = i32::from(cx.gs.cities[city].owner);
			if let Some(unit_ref) = unit {
				let (ux, uy) = unit_xy(cx.gs, unit_ref);
				let (gx, gy) = (cx.gs.units[unit_ref].goto_x, cx.gs.units[unit_ref].goto_y);
				if !(ux == x && uy == y) && !(gx == x && gy == y) && workers_at(cx.gs, x, y) > 1 {
					continue;
				}
			}
			if enemy_near(cx.gs, city_owner, x, y, true) {
				continue;
			}
			let job = City::ai_terraform_mission(cx, city, x, y, exact, unit);
			if job == 0 {
				continue;
			}
			if job == Unit::orders_for_job(JOB_CLEAN) {
				return i;
			}
			let map = &cx.gs.scenario.map;
			let index = map.tile_index(x, y);
			let mut kind = terrain_kind(cx.gs, map.tile(cx.gs, index));
			let to = cx.gs.tiles[map.tile(cx.gs, index)].terrain_after_worker_job(cx.gs);
			if to != -1 && City::ai_change_terrain(cx.gs, x, y, kind, to, exact as u8 != 0) {
				kind = to;
			}
			let irrigate = City::ai_good_for_irrigation(cx, city, x, y, exact);
			let gs = &mut *cx.gs;
			let map = &gs.scenario.map;
			let mine = !irrigate && gs.tiles[map.tile(gs, index)].mining_bonus(gs) > 0;
			let mut score = 0;
			if job == Unit::orders_for_job(JOB_RADAR_TOWER) {
				let mut defence = scenario::terrain(gs, kind).defence_bonus + 1000;
				if gs.tiles[map.tile(gs, index)].has_river() {
					defence += gs.scenario.rules.river_defence_bonus;
				}
				let mut radars = 1;
				let wraps_x = map.wrap_flags & Civ3World::WRAPS_X != 0;
				let wraps_y = map.wrap_flags & Civ3World::WRAPS_Y != 0;
				for k in 0..0x51 {
					(dx, dy) = neighbor_offset(k);
					let rx = wrap_coord(x + dx, map.width, wraps_x);
					let ry = wrap_coord(y + dy, map.height, wraps_y);
					if !in_map(map, rx, ry) {
						continue;
					}
					if !gs.tiles[tile_at(gs, rx, ry)].has_radar(0) {
						continue;
					}
					if gs.tiles[tile_at(gs, rx, ry)].satellite_owner(gs)
						!= i32::from(gs.cities[city].owner)
					{
						continue;
					}
					radars += if k < 0x31 { 4 } else { 1 };
				}
				score = checked_div(defence, radars, "City::ai_base_terraform");
			}
			let weighted = |yield_: i32, first: f32, second: f32, base: i32| {
				let weight = f64::from(yield_) * f64::from(first) * f64::from(second);
				ftol(weight + f64::from(base))
			};
			let food =
				Civ3World::food_yield_at(cx.gs, x, y, owner, i32::from(irrigate), Some(city));
			score = weighted(food, FLOAT_4_IRRIGATION, game_literals::FLOAT_1_4, score);
			let shields =
				Civ3World::shield_yield_at(cx.gs, x, y, kind, owner, i32::from(mine), Some(city));
			score = weighted(shields, FLOAT_4_MINING, game_literals::FLOAT_1_1, score);
			let commerce = Civ3World::commerce_yield_at(cx.gs, x, y, owner, 1, Some(city));
			score = weighted(commerce, FLOAT_1_COMMERCE, 1.0, score);
			let (cx0, cy0) = city_xy(cx.gs, city);
			if irrigate
				&& !Civ3World::adjacent_to_fresh_water(cx.gs, cx0, cy0, true)
				&& (Civ3World::adjacent_to_fresh_water(cx.gs, x, y, true)
					|| Leader::has_tech_flag(
						cx.gs,
						i32::from(cx.gs.cities[city].owner),
						Tech::IRRIGATION_ANYWHERE,
					)) {
				score = score + score;
			}
			if score > best {
				best = score;
				choice = i;
			}
		}
		choice
	}

	/// The job a worker should do on (x, y) in the city's area (slot 0x3c),
	/// as the unit's state (job + 2), or 0 for none: by the unit's type's
	/// worker actions (all for no unit), an AI's radar tower, the
	/// pollution's clean-up, a change of terrain that pays, a road, a
	/// railroad, and irrigation or a mine by ai_good_for_irrigation, a draw of 1
	/// in 3 where it can do either and has neither.
	pub fn ai_terraform_mission(
		cx: &mut Cx<'_>,
		city: CityRef,
		x: i32,
		y: i32,
		exact: u32,
		unit: Option<UnitRef>,
	) -> i32 {
		let actions = match unit {
			Some(u) => {
				scenario::unit_type(cx.gs, cx.gs.units[u].r#type).actions
					[UnitPrototype::WORKER_ACTIONS as usize]
			}
			None => !0,
		};
		let can = |a: u32| actions & a != 0;
		let tile = |gs: &GameState| tile_at(gs, x, y);
		if cx.gs.tiles[tile(cx.gs)].is_water() {
			return 0;
		}
		if cx.gs.tiles[tile(cx.gs)].has_city() {
			return 0;
		}
		let (cx0, cy0) = city_xy(cx.gs, city);
		if cx.gs.scenario.map.neighbor_index(cx0, cy0, x, y, AREA) == -1 {
			return 0;
		}
		if cx.gs.tiles[tile(cx.gs)].territory() != cx.gs.cities[city].owner {
			return 0;
		}
		let owner = i32::from(cx.gs.cities[city].owner);
		let job = |cx: &mut Cx<'_>, j: i32| {
			let player = i32::from(cx.gs.cities[city].owner);
			Leader::can_terraform(cx, player, j, x, y, false)
		};
		if !human(cx.gs, owner) && can(CAN_RADAR_TOWER) {
			let gs = &mut *cx.gs;
			let mut skip = false;
			if (0..32).contains(&owner)
				&& gs.tiles[tile_at(gs, cx0, cy0)].radar_cover & bit(owner) != 0
			{
				skip = true;
			} else if gs.tiles[tile(gs)].has_satellite() {
				skip = true;
			} else {
				let city_owner = i32::from(gs.cities[city].owner);
				if (0..32).contains(&city_owner)
					&& gs.tiles[tile(gs)].radar_cover & bit(city_owner) != 0
				{
					skip = true;
				}
			}
			if !skip && job(cx, JOB_RADAR_TOWER) {
				return Unit::orders_for_job(JOB_RADAR_TOWER);
			}
		}
		if can(CAN_CLEAN) && cx.gs.tiles[tile(cx.gs)].can_be_cleaned_up(0) && job(cx, JOB_CLEAN) {
			return Unit::orders_for_job(JOB_CLEAN);
		}
		let kind = terrain_kind(cx.gs, tile(cx.gs));
		let to = cx.gs.tiles[tile(cx.gs)].terrain_after_worker_job(cx.gs);
		if to != -1 && City::ai_change_terrain(cx.gs, x, y, kind, to, exact as u8 != 0) {
			let may = if kind == Tile::FOREST {
				can(CAN_CLEAR_FOREST)
			} else if (Tile::JUNGLE..=Tile::MARSH).contains(&kind) {
				can(CAN_CLEAR_WETLANDS)
			} else {
				unit.is_none()
			};
			let change = scenario::terrain(cx.gs, kind).worker_job;
			if job(cx, change) && may {
				return Unit::orders_for_job(change);
			}
		}
		if job(cx, JOB_ROAD) && can(CAN_ROAD) {
			return Unit::orders_for_job(JOB_ROAD);
		}
		if job(cx, JOB_RAILROAD) && can(CAN_RAILROAD) {
			return Unit::orders_for_job(JOB_RAILROAD);
		}
		let tile_ref = tile(cx.gs);
		let irrigable = job(cx, JOB_IRRIGATE) && can(CAN_IRRIGATE);
		let minable = job(cx, JOB_MINE) && can(CAN_MINE);
		let irrigated = cx.gs.tiles[tile_ref].has_irrigation(0);
		let mined = cx.gs.tiles[tile_ref].has_mine(0);
		// Without `exact` it leaves a tile irrigated or mined as it is.
		if exact as u8 == 0 && (irrigated || mined) {
			return 0;
		}
		if (irrigable || irrigated) && (minable || mined) {
			if City::ai_good_for_irrigation(cx, city, x, y, exact) {
				return if irrigated {
					0
				} else {
					Unit::orders_for_job(JOB_IRRIGATE)
				};
			}
			return if mined {
				0
			} else {
				Unit::orders_for_job(JOB_MINE)
			};
		}
		let draw = cx.gs.game.random.draw(3) & 0xffff;
		if irrigable {
			if draw & 1 != 0 || !minable {
				return Unit::orders_for_job(JOB_IRRIGATE);
			}
			return Unit::orders_for_job(JOB_MINE);
		}
		if minable {
			Unit::orders_for_job(JOB_MINE)
		} else {
			0
		}
	}

	/// Whether changing a tile's terrain from `kind` to `to` pays: with
	/// `exact`, where what the tile yields after it (the new terrain's food,
	/// shields, commerce, its best of irrigation and mining and its road, and
	/// grassland's extra shield from feature 16) beats what it yields now (as
	/// the tile's methods give it), or equals it with more food and
	/// irrigation; else where it doubles it.
	pub fn ai_change_terrain(
		gs: &mut GameState,
		x: i32,
		y: i32,
		kind: i32,
		to: i32,
		exact: bool,
	) -> bool {
		let map = &gs.scenario.map;
		let index = map.tile_index(x, y);
		let tile = || &gs.tiles[map.tile(gs, index)];
		let tile_ref = tile();
		let mut grassland_shield = i32::from(kind == Tile::GRASSLAND && tile().has_bonus_shield());
		let mining = tile_ref.mining_bonus(gs);
		let best = if tile_ref.irrigation_bonus(gs) > mining {
			tile_ref.irrigation_bonus(gs)
		} else {
			tile_ref.mining_bonus(gs)
		};
		let mut now = tile_ref.road_bonus(gs);
		now += tile_ref.base_commerce(gs);
		let mut sum = tile_ref.base_shields(gs) + best;
		sum += now;
		now = tile_ref.base_food(gs) + sum + grassland_shield;
		grassland_shield = i32::from(to == Tile::GRASSLAND && tile().has_bonus_shield());
		let terrain = scenario::terrain(gs, to);
		let irrigation = terrain.irrigation_bonus;
		let better = if irrigation > terrain.mining_bonus {
			irrigation
		} else {
			terrain.mining_bonus
		};
		let after = terrain.commerce
			+ terrain.shields
			+ terrain.road_bonus
			+ terrain.food
			+ better
			+ grassland_shield;
		if !exact {
			return after >= now * 2;
		}
		if after > now {
			return true;
		}
		if after != now {
			return false;
		}
		let was = scenario::terrain(gs, kind);
		terrain.food + irrigation > was.food + was.irrigation_bonus
	}

	/// Whether irrigating (x, y) pays more than mining it, for the city's
	/// owner: the irrigation's and mining's food and shields (times the
	/// executable's 4.0, on the x87), a tile it may not irrigate counting
	/// none; where they are equal, by its mine or irrigation, the
	/// government's tile penalty, the food that a citizen eats and the
	/// tile's diagonal neighbours, whose own choice on a tile of even y it
	/// asks again. `kind` is not read.
	pub fn ai_good_for_irrigation(
		cx: &mut Cx<'_>,
		city: CityRef,
		x: i32,
		y: i32,
		exact: u32,
	) -> bool {
		let tile = tile_at(cx.gs, x, y);
		let mut irrigation = ftol(
			f64::from(cx.gs.tiles[tile].irrigation_bonus(cx.gs)) * f64::from(FLOAT_4_IRRIGATION),
		);
		let mut food_extra = irrigation;
		let owner = cx.gs.cities[city].owner;
		if !cx.gs.tiles[tile].has_irrigation(0)
			&& !Leader::can_terraform(cx, i32::from(owner), JOB_IRRIGATE, x, y, false)
		{
			food_extra = 0;
			irrigation = 0;
		}
		let gs = &mut *cx.gs;
		let mining = ftol(f64::from(gs.tiles[tile].mining_bonus(gs)) * f64::from(FLOAT_4_MINING));
		if irrigation <= 0 {
			return false;
		}
		if irrigation > mining {
			return true;
		}
		if irrigation != mining {
			return false;
		}
		if gs.tiles[tile].has_mine(0) {
			return false;
		}
		if gs.tiles[tile].has_irrigation(0) {
			return true;
		}
		// A resource past the GOOD records, which an edited save's or
		// scenario's tile gives, adds nothing, where the original reads
		// past them.
		let good = match gs.tiles[tile].resource() {
			-1 => None,
			r => gs
				.scenario
				.resources
				.as_deref()
				.and_then(|goods| goods.get(r as u32 as usize)),
		};
		let mut food = gs.tiles[tile].base_food(gs);
		if let Some(good) = good {
			food += good.food;
		}
		let mut shields = gs.tiles[tile].base_shields(gs);
		if let Some(good) = good {
			shields += good.shields;
		}
		if terrain_kind(gs, tile_at(gs, x, y)) == Tile::GRASSLAND
			&& gs.tiles[tile_at(gs, x, y)].has_bonus_shield()
		{
			shields += 1;
		}
		let government = gs.players[gs.cities[city].owner as usize].government;
		if scenario::government(gs, government).tile_penalty != 0
			&& food <= 2
			&& food + food_extra > 2
		{
			if shields > 2 {
				return false;
			}
			if shields + mining <= 2 {
				return false;
			}
		}
		let eaten = gs.scenario.rules.food_per_citizen;
		if food > eaten {
			return false;
		}
		if food < eaten {
			return true;
		}
		if shields > 1 || y & 1 != 0 {
			return true;
		}
		let mut agree = 0;
		let map = &gs.scenario.map;
		let wraps_x = map.wrap_flags & Civ3World::WRAPS_X != 0;
		let wraps_y = map.wrap_flags & Civ3World::WRAPS_Y != 0;
		let (width, height) = (map.width, map.height);
		let diagonal_dx = civ3_base::literals::source::DIAGONAL_DX.get();
		let diagonal_dy = civ3_base::literals::source::DIAGONAL_DY.get();
		for k in 0..4 {
			let nx = wrap_coord(diagonal_dx[k] + x, width, wraps_x);
			let ny = wrap_coord(diagonal_dy[k] + y, height, wraps_y);
			if !in_map(&cx.gs.scenario.map, nx, ny) {
				continue;
			}
			let mut there = terrain_kind(cx.gs, tile_at(cx.gs, nx, ny));
			let to = cx.gs.tiles[tile_at(cx.gs, nx, ny)].terrain_after_worker_job(cx.gs);
			if to != -1 && City::ai_change_terrain(cx.gs, nx, ny, there, to, exact as u8 != 0) {
				there = to;
			}
			if City::ai_good_for_irrigation(cx, city, nx, ny, exact) {
				agree += 1;
			}
		}
		agree < 3
	}
}

/// A terraformer counts at both its current tile and its destination,
/// but only once where they coincide.
fn worker_tiles(gs: &GameState, player: i32) -> impl Iterator<Item = (i32, i32)> {
	let id = gs.players[player as usize].id;
	(0..=gs.unit_list.last)
		.filter_map(|i| find_unit(gs, i))
		.map(|u| &gs.units[u])
		.filter(move |u| {
			u.owner == id && scenario::unit_type(gs, u.r#type).ai_strategies & (1 << 12) != 0
		})
		.flat_map(|u| {
			let here = (u.x, u.y);
			let goal = (u.goto_x, u.goto_y);
			let going = u.orders == Unit::GO_TO || (0x16..=0x19).contains(&u.orders);
			std::iter::once(here).chain((going && goal != here).then_some(goal))
		})
}

impl Leader {
	/// Its terraformers on (x, y) or bound for it by the go-to.
	pub fn ai_num_workers_at_or_going_to(gs: &GameState, player: i32, x: i32, y: i32) -> i32 {
		worker_tiles(gs, player).filter(|&p| p == (x, y)).count() as i32
	}

	/// While choosing a job no worker moves or changes orders. Walk the
	/// units once, and only if a candidate needs the count.
	pub(crate) fn worker_counts(player: i32) -> impl FnMut(&GameState, i32, i32) -> i32 {
		let mut counts = None;
		move |gs, x, y| {
			let counts = counts.get_or_insert_with(|| {
				let mut counts = HashMap::new();
				for tile in worker_tiles(gs, player) {
					*counts.entry(tile).or_insert(0) += 1;
				}
				counts
			});
			counts.get(&(x, y)).copied().unwrap_or(0)
		}
	}

	/// Its terraformers, or units of worker action 2 [guess: road], building
	/// a route to (x, y) (states 0x11 to 0x13 and 0x15).
	pub fn ai_num_workers_road_rail_colony_to(
		gs: &mut GameState,
		player: i32,
		x: i32,
		y: i32,
	) -> i32 {
		let id = gs.players[player as usize].id;
		let mut n = 0;
		let mut i = 0;
		while i <= gs.unit_list.last {
			if let Some(unit_ref) = find_unit(gs, i)
				&& gs.units[unit_ref].owner == id
			{
				let unit = &gs.units[unit_ref];
				let prototype = scenario::unit_type(gs, unit.r#type);
				if prototype.ai_strategies & (1 << 12) != 0 || prototype.actions[2] & CAN_ROAD != 0
				{
					let orders = unit.orders;
					if (orders == Unit::ROAD_TO
						|| orders == Unit::RAILROAD_TO
						|| orders == Unit::COLONY
						|| orders == 0x15)
						&& unit.goto_x == x
						&& unit.goto_y == y
					{
						n += 1;
					}
				}
			}
			i += 1;
		}
		n
	}

	/// Its terraformers building a road or railroad (states 0x11, 0x12,
	/// 0x15) to a city of `owner` on the landmass.
	pub fn ai_num_workers_road_rail_to_whom(
		gs: &mut GameState,
		player: i32,
		owner: u32,
		landmass: i32,
	) -> i32 {
		let id = gs.players[player as usize].id;
		let mut n = 0;
		let mut i = 0;
		while i <= gs.unit_list.last {
			if let Some(unit_ref) = find_unit(gs, i) {
				let unit = &gs.units[unit_ref];
				if unit.owner == id
					&& scenario::unit_type(gs, unit.r#type).ai_strategies & (1 << 12) != 0
				{
					let orders = unit.orders;
					if (orders == Unit::ROAD_TO || orders == Unit::RAILROAD_TO || orders == 0x15)
						&& let Some(city) = city_at(gs, unit.goto_x, unit.goto_y)
						&& u32::from(gs.cities[city].owner) == owner
					{
						let (x, y) = city_xy(gs, city);
						if i32::from(gs.tiles[tile_at(gs, x, y)].continent()) == landmass {
							n += 1;
						}
					}
				}
			}
			i += 1;
		}
		n
	}
}

/// What the terraformer's move function holds: the unit, its owner as it
/// started, and its landmass.
#[derive(Clone, Copy)]
struct Worker {
	u: UnitRef,
	owner: i32,
	home: i16,
}

impl Worker {
	fn no_protected_unit(self, cx: &mut Cx<'_>) {
		Unit::set_protected_unit(cx, self.u, -1);
	}
	fn set_orders(self, cx: &mut Cx<'_>, orders: i32) {
		Unit::set_orders(cx, self.u, orders);
	}
	fn orders(self, cx: &mut Cx<'_>) -> bool {
		Unit::ai_action(cx, self.u)
	}
	/// Its orders carried out, or kept: whether it had its turn.
	fn kept(self, cx: &mut Cx<'_>) -> bool {
		self.orders(cx) || cx.gs.units[self.u].orders != Unit::NO_ORDERS
	}
	fn path(
		self,
		cx: &mut Cx<'_>,
		x0: i32,
		y0: i32,
		x1: i32,
		y1: i32,
		flags: u32,
		len: Option<&mut i32>,
	) -> i32 {
		PathManager::compute_path(cx, x0, y0, x1, y1, Some(self.u), self.owner, flags, len)
	}
	fn from_unit(
		self,
		cx: &mut Cx<'_>,
		x1: i32,
		y1: i32,
		flags: u32,
		len: Option<&mut i32>,
	) -> i32 {
		let (x, y) = unit_xy(cx.gs, self.u);
		self.path(cx, x, y, x1, y1, flags, len)
	}
	fn at(self, gs: &GameState, x: i32, y: i32) -> bool {
		gs.units[self.u].x == x && gs.units[self.u].y == y
	}
	fn territory(self, gs: &GameState, x: i32, y: i32) -> bool {
		u32::from(gs.tiles[tile_at(gs, x, y)].territory()) == gs.units[self.u].owner as u32
	}
	fn go_to(self, cx: &mut Cx<'_>, x: i32, y: i32) {
		self.no_protected_unit(cx);
		self.set_orders(cx, Unit::GO_TO);
		cx.gs.units[self.u].goto_x = x;
		cx.gs.units[self.u].goto_y = y;
	}
	/// Its job's state, its city's or none, toward (x, y): the go-to's
	/// target set after the state.
	fn route(self, cx: &mut Cx<'_>, ai_city: i32, s: i32, x: i32, y: i32) {
		cx.gs.units[self.u].worker_city_id = ai_city;
		self.no_protected_unit(cx);
		self.set_orders(cx, s);
		cx.gs.units[self.u].goto_x = x;
		cx.gs.units[self.u].goto_y = y;
	}
	fn job_tech(self, gs: &GameState, job: i32) -> bool {
		Leader::has_tech(
			gs,
			self.owner,
			scenario::record(gs.scenario.worker_jobs.as_deref(), job).required_tech,
		)
	}
	fn job_resources(self, gs: &mut GameState, job: i32, x: i32, y: i32) -> bool {
		Leader::has_terraforming_resources_at(gs, self.owner, job, x, y)
	}
	fn job_here(self, cx: &mut Cx<'_>, job: i32, x: i32, y: i32) -> bool {
		Leader::can_terraform(cx, self.owner, job, x, y, false)
	}
	fn may_road(self, gs: &mut GameState, city: CityRef, rail_too: bool) -> bool {
		let (cx, cy) = city_xy(gs, city);
		if self.job_tech(gs, JOB_ROAD) && self.job_resources(gs, JOB_ROAD, cx, cy) {
			return true;
		}
		rail_too && self.job_tech(gs, JOB_RAILROAD) && self.job_resources(gs, JOB_RAILROAD, cx, cy)
	}
	fn rail_or_road(self, gs: &mut GameState, city: CityRef) -> i32 {
		let (cx, cy) = city_xy(gs, city);
		if self.job_tech(gs, JOB_RAILROAD) && self.job_resources(gs, JOB_RAILROAD, cx, cy) {
			Unit::RAILROAD_TO
		} else {
			Unit::ROAD_TO
		}
	}
	fn visible_resource(self, gs: &GameState, x: i32, y: i32) -> i32 {
		gs.tiles[tile_at(gs, x, y)].resource_visible_to(gs, gs.units[self.u].owner)
	}
	/// A scan of the map's tiles of its landmass, until `visit` says so.
	fn each_tile(self, cx: &mut Cx<'_>, visit: &mut dyn FnMut(&mut Cx<'_>, i32, i32) -> bool) {
		for &(_, p) in landmass_tiles(cx.gs, i32::from(self.home)).iter() {
			if visit(cx, p.x, p.y) {
				break;
			}
		}
	}
}

/// neighbor_offset's n-th tile around (x, y), wrapped as the map wraps.
fn neighbour(map: &Civ3World, n: i32, x: i32, y: i32) -> (i32, i32) {
	let (dx, dy) = neighbor_offset(n);
	(
		wrap_coord(dx + x, map.width, map.wrap_flags & Civ3World::WRAPS_X != 0),
		wrap_coord(dy + y, map.height, map.wrap_flags & Civ3World::WRAPS_Y != 0),
	)
}

/// The tile of the city's offset `n`, wrapped, and its coordinates' low
/// words.
fn city_tile(map: &Civ3World, city: (i32, i32), n: i32) -> (i32, i32, i32, i32) {
	let (dx, dy) = neighbor_offset(n);
	let wx = map.wrap_x(city.0 + dx);
	let wy = map.wrap_y(city.1 + dy);
	(wx, wy, wx & 0xffff, wy & 0xffff)
}

impl Unit {
	/// The terraformers' move function (strategy bit 12), for the AI's
	/// workers and a person's automated ones. Its city is its `worker_city_id`, or
	/// the nearest of its owner's on its landmass. In turn it tries: to flee
	/// an enemy near (or, an AI's far from its cities, to disband); a road
	/// from its city to a tradable resource the city lacks in the city's
	/// reach; to irrigate toward water for a starving city [guess]; to stay
	/// where the city's slot 0x30 says so; the city's best tile (slot 0x40),
	/// unless the city cannot work it yet; a road to a tradable resource
	/// anywhere on the landmass; a road to another of its owner's cities,
	/// then to a foreign city of a player at peace whose capital is not
	/// connected; the best tile of another city of its owner short of
	/// workers; for an AI with more cities on the landmass, a road to a
	/// strategic resource; its city's best tile again; for an AI, a radar
	/// tower on the best defended tile with the fewest radar towers near; a
	/// road to a tradable resource; staying; a barricade [guess] where the
	/// land has feature 23 and units; a road or railroad on any tile; and
	/// last to go to its city and join it (an AI's), or to fortify.
	pub fn ai_terraform_move(cx: &mut Cx<'_>, unit: UnitRef) {
		let mut length = 0;
		let owner = cx.gs.units[unit].owner;
		let (ux, uy) = unit_xy(cx.gs, unit);
		let home = cx.gs.tiles[tile_at(cx.gs, ux, uy)].continent();
		let worker = Worker {
			u: unit,
			owner,
			home,
		};

		// An enemy near: an AI's worker outside its territory, far from its
		// cities, disbands; else it waits and fortifies. The original pushes
		// its `sete cl` over what has_ability left in the rest of ecx, which
		// the scan does not read.
		let defends = Unit::has_ability(cx.gs, unit, UnitPrototype::HIDDEN_NATIONALITY as i32);
		let without = !defends;
		if enemy_near(cx.gs, owner, ux, uy, without) {
			if !human(cx.gs, owner) && !worker.territory(cx.gs, ux, uy) {
				let unit_owner = cx.gs.units[unit].owner;
				nearest_city(cx.gs, ux, uy, unit_owner, i32::from(home), -1, -1, None);
				let reach = if cx.gs.units[unit].race != cx.gs.players[unit_owner as usize].race {
					4
				} else {
					6
				};
				if cx.gs.nearest_city_steps > reach {
					Unit::disband(cx, unit);
					return;
				}
			}
			Unit::set_protected_unit(cx, unit, -1);
			worker.set_orders(cx, Unit::GO_TO_NEAREST_CITY);
			if worker.kept(cx) {
				cx.gs.units[unit].worker_city_id = -1;
				return;
			}
			cx.gs.units[unit].worker_city_id = -1;
			worker.no_protected_unit(cx);
			worker.set_orders(cx, Unit::FORTIFIED);
			return;
		}
		let city = match find_city(cx.gs, cx.gs.units[unit].worker_city_id) {
			Some(city) => city,
			None => {
				let unit_owner = cx.gs.units[unit].owner;
				match nearest_city(cx.gs, ux, uy, unit_owner, i32::from(home), -1, -1, None) {
					Some(city) => city,
					None => {
						cx.gs.units[unit].worker_city_id = -1;
						if human(cx.gs, owner)
							|| cx.gs.players[cx.gs.units[unit].owner as usize].city_count < 1
						{
							cx.gs.units[unit].worker_city_id = -1;
							worker.no_protected_unit(cx);
							worker.set_orders(cx, Unit::FORTIFIED);
							return;
						}
						Unit::disband(cx, unit);
						return;
					}
				}
			}
		};
		let city_id = cx.gs.cities[city].id;
		let (city_x, city_y) = city_xy(cx.gs, city);
		let mut best = 9999;
		let mut best_x = -1;
		let mut best_y = -1;

		// A road from the city to a tradable resource it lacks in its reach.
		let reach = |gs: &GameState| {
			let side = gs.cities[city].culture_level * 2 + 1;
			side * side
		};
		let mut i = 1;
		while i < reach(cx.gs) {
			let (wx, wy, x, y) = city_tile(&cx.gs.scenario.map, (city_x, city_y), i);
			i += 1;
			let gs = &mut *cx.gs;
			let map = &gs.scenario.map;
			if !map.in_bounds(x, y) {
				continue;
			}
			if gs.tiles[tile_at(gs, x, y)].continent() != home {
				continue;
			}
			if u32::from(gs.tiles[map.tile_at(gs, wx, wy)].territory())
				!= gs.units[unit].owner as u32
			{
				continue;
			}
			if PathManager::is_city_connected_to(cx.gs, city, x, y) {
				continue;
			}
			let gs = &mut *cx.gs;
			let r = gs.tiles[gs.scenario.map.tile_at(gs, wx, wy)]
				.resource_visible_to(gs, gs.units[unit].owner);
			if r == -1
				|| !scenario::resource(gs, r).is_tradable()
				|| City::has_resource(gs, city, r)
			{
				continue;
			}
			if Leader::ai_num_workers_road_rail_colony_to(cx.gs, owner, x, y) != 0 {
				continue;
			}
			if worker.path(cx, city_x, city_y, x, y, PATH_ROAD, Some(&mut length)) > 0
				&& length < best
			{
				best = length;
				best_x = x;
				best_y = y;
			}
		}
		if cx.gs.scenario.map.in_bounds(best_x, best_y) && worker.may_road(cx.gs, city, true) {
			let gs = &mut *cx.gs;
			if worker.at(gs, best_x, best_y)
				&& ((worker.job_tech(gs, JOB_ROAD)
					&& worker.job_resources(gs, JOB_ROAD, best_x, best_y))
					|| (worker.job_tech(gs, JOB_RAILROAD)
						&& worker.job_resources(gs, JOB_RAILROAD, best_x, best_y)))
				&& worker.from_unit(cx, city_x, city_y, PATH_ROUTE, None) > 0
			{
				let gs = &mut *cx.gs;
				let route_orders = if worker.job_tech(gs, JOB_RAILROAD)
					&& worker.job_resources(gs, JOB_RAILROAD, best_x, best_y)
				{
					Unit::RAILROAD_TO
				} else {
					Unit::ROAD_TO
				};
				worker.route(cx, city_id, route_orders, city_x, city_y);
				return;
			}
			let (ux, uy) = unit_xy(cx.gs, unit);
			if PathManager::is_city_connected_to(cx.gs, city, ux, uy)
				&& worker.from_unit(cx, best_x, best_y, PATH_ROUTE, None) > 0
			{
				let route_orders = worker.rail_or_road(cx.gs, city);
				worker.route(cx, city_id, route_orders, best_x, best_y);
				return;
			}
			if !is_multiplayer(cx.gs) && worker.from_unit(cx, city_x, city_y, PATH_GO, None) > 0 {
				cx.gs.units[unit].worker_city_id = city_id;
				worker.go_to(cx, city_x, city_y);
				return;
			}
		}

		// Irrigation toward water for a city short of food, where irrigation
		// needs water and the worker may change terrain.
		if !Leader::has_tech_flag(cx.gs, owner, Tech::IRRIGATION_ANYWHERE)
			&& cx.gs.cities[city].yields[City::FOOD_SURPLUS as usize] < FOOD_SURPLUS_LOW
			&& City::requires_improvement_to_grow(cx.gs, city) == -1
			&& !Civ3World::adjacent_to_fresh_water(cx.gs, city_x, city_y, true)
			&& cx.gs.units[unit].status & Unit::NO_ALTERING == 0
		{
			let was = cx.gs.units[unit].worker_city_id;
			cx.gs.units[unit].worker_city_id = city_id;
			worker.no_protected_unit(cx);
			worker.set_orders(cx, Unit::IRRIGATE);
			if worker.kept(cx) {
				return;
			}
			cx.gs.units[unit].worker_city_id = was;
		}
		if City::ai_is_polluted(cx.gs, city) {
			worker.no_protected_unit(cx);
			worker.set_orders(cx, Unit::CLEAR_POLLUTION);
			if worker.kept(cx) {
				cx.gs.units[unit].worker_city_id = -1;
				return;
			}
		}

		// The city's best tile, unless it is a free one of no pollution that
		// the city cannot work yet.
		let flag = terrain_flag(cx.gs, unit);
		let mine = City::ai_base_terraform(cx, city, Some(unit), flag);
		let mut skip = false;
		if mine != 0 {
			let (wx, wy, x, y) = city_tile(&cx.gs.scenario.map, (city_x, city_y), mine);
			if x < cx.gs.scenario.map.width && y < cx.gs.scenario.map.height {
				let map = &cx.gs.scenario.map;
				let index = map.tile_index(wx, wy);
				let tile = &cx.gs.tiles[map.tile(cx.gs, index)];
				if tile.city_area == -1 && !tile.can_be_cleaned_up(0) {
					let size = cx.gs.cities[city].population.size;
					let capital = cx.gs.players[cx.gs.cities[city].owner as usize].capital;
					let flag = terrain_flag(cx.gs, unit);
					let workable = City::ai_terraformed_squares(cx, city, flag);
					if i32::from(city_id == capital) + 1 + size < workable {
						skip = true;
					}
				}
				if !skip {
					if worker.at(cx.gs, x, y) {
						cx.gs.units[unit].worker_city_id = city_id;
						worker.no_protected_unit(cx);
						let (ux, uy) = unit_xy(cx.gs, unit);
						let flag = terrain_flag(cx.gs, unit);
						let job_orders = City::ai_terraform_mission(cx, city, ux, uy, flag, None);
						worker.set_orders(cx, job_orders);
						return;
					}
					if worker.from_unit(cx, x, y, PATH_GO, None) > 0 {
						cx.gs.units[unit].worker_city_id = city_id;
						worker.go_to(cx, x, y);
						return;
					}
				}
			}
		}

		// A road to a tradable resource anywhere on the landmass, nearer
		// twice where the city lacks it.
		best = 9999;
		best_x = -1;
		best_y = -1;
		worker.each_tile(cx, &mut |cx, x, y| {
			if !worker.territory(cx.gs, x, y) {
				return false;
			}
			let tx = x & 0xffff;
			let ty = y & 0xffff;
			if PathManager::is_city_connected_to(cx.gs, city, tx, ty) {
				return false;
			}
			let r = worker.visible_resource(cx.gs, x, y);
			if r == -1 || !scenario::resource(cx.gs, r).is_tradable() {
				return false;
			}
			if Leader::ai_num_workers_road_rail_colony_to(cx.gs, owner, tx, ty) != 0 {
				return false;
			}
			if worker.path(cx, city_x, city_y, tx, ty, PATH_ROAD, Some(&mut length)) <= 0 {
				return false;
			}
			if !City::has_resource(cx.gs, city, r) {
				length /= 2;
			}
			if length < best {
				best_x = tx;
				best_y = ty;
				best = length;
			}
			false
		});
		if in_map(&cx.gs.scenario.map, best_x, best_y) && worker.may_road(cx.gs, city, true) {
			let (ux, uy) = unit_xy(cx.gs, unit);
			if PathManager::is_city_connected_to(cx.gs, city, ux, uy)
				&& worker.from_unit(cx, best_x, best_y, PATH_ROUTE, None) > 0
			{
				let gs = &mut *cx.gs;
				let route_orders = if worker.job_tech(gs, JOB_RAILROAD)
					&& worker.job_resources(gs, JOB_RAILROAD, city_x, city_y)
				{
					Unit::RAILROAD_TO
				} else {
					Unit::ROAD_TO
				};
				worker.route(cx, -1, route_orders, best_x, best_y);
				return;
			}
			if worker.from_unit(cx, city_x, city_y, PATH_GO, None) > 0 {
				cx.gs.units[unit].worker_city_id = city_id;
				worker.go_to(cx, city_x, city_y);
				return;
			}
		}

		// A road to another of its owner's cities on the landmass that is
		// not connected to its own, else to a foreign one at peace whose
		// capital is not connected to its owner's.
		best = 9999;
		let mut target: Option<CityRef> = None;
		let connected_city = |gs: &GameState, a: CityRef| {
			let (x, y) = city_xy(gs, a);
			i32::from(gs.tiles[tile_at(gs, x, y)].connected_city[gs.units[unit].owner as usize])
		};
		let mut i = 0;
		while i <= cx.gs.city_list.last {
			let other = find_city(cx.gs, i);
			i += 1;
			let Some(other) = other else {
				continue;
			};
			let gs = &mut *cx.gs;
			let (ox, oy) = city_xy(gs, other);
			if gs.tiles[tile_at(gs, ox, oy)].continent() != home {
				continue;
			}
			if other == city || u32::from(gs.cities[other].owner) != gs.units[unit].owner as u32 {
				continue;
			}
			if connected_city(gs, city) == connected_city(gs, other) {
				continue;
			}
			if Leader::ai_num_workers_road_rail_colony_to(cx.gs, owner, ox, oy) != 0 {
				continue;
			}
			if worker.path(cx, city_x, city_y, ox, oy, PATH_ROAD, Some(&mut length)) > 0
				&& length < best
			{
				best = length;
				target = Some(other);
			}
		}
		if target.is_none() {
			let mut i = 0;
			while i <= cx.gs.city_list.last {
				let other = find_city(cx.gs, i);
				i += 1;
				let Some(other) = other else {
					continue;
				};
				let gs = &mut *cx.gs;
				let (ox, oy) = city_xy(gs, other);
				if gs.tiles[tile_at(gs, ox, oy)].continent() != home {
					continue;
				}
				if other == city || u32::from(gs.cities[other].owner) == gs.units[unit].owner as u32
				{
					continue;
				}
				if connected_city(gs, city) == connected_city(gs, other) {
					continue;
				}
				if !City::reaches_capital(gs, city) {
					continue;
				}
				if !City::reaches_capital(gs, other) {
					continue;
				}
				let theirs = u32::from(gs.cities[other].owner);
				let ours = &gs.players[gs.units[unit].owner as usize];
				if ours.at_war[theirs as usize] != 0 {
					continue;
				}
				if ours.contact[theirs as usize] & 0x20 != 0 {
					continue;
				}
				let a = find_city(gs, gs.players[theirs as usize].capital);
				let b = find_city(gs, ours.capital);
				if gs.path_manager.are_cities_connected(gs, b, a, -1) {
					continue;
				}
				if Leader::ai_num_workers_road_rail_to_whom(cx.gs, owner, theirs, i32::from(home))
					!= 0
				{
					continue;
				}
				if worker.path(cx, city_x, city_y, ox, oy, PATH_ROUTE, Some(&mut length)) > 0
					&& length < best
				{
					best = length;
					target = Some(other);
				}
			}
		}
		if let Some(target) = target
			&& worker.may_road(cx.gs, city, true)
		{
			let (tx, ty) = city_xy(cx.gs, target);
			let (ux, uy) = unit_xy(cx.gs, unit);
			if PathManager::is_city_connected_to(cx.gs, city, ux, uy)
				&& worker.from_unit(cx, tx, ty, PATH_ROUTE, None) > 0
			{
				let gs = &mut *cx.gs;
				let route_orders = if worker.job_tech(gs, JOB_RAILROAD)
					&& worker.job_resources(gs, JOB_RAILROAD, city_x, city_y)
				{
					Unit::RAILROAD_TO
				} else {
					Unit::ROAD_TO
				};
				worker.route(cx, -1, route_orders, tx, ty);
				return;
			}
			if worker.from_unit(cx, city_x, city_y, PATH_GO, None) > 0 {
				cx.gs.units[unit].worker_city_id = city_id;
				worker.go_to(cx, city_x, city_y);
				return;
			}
		}

		// The best tile of another of its owner's cities with fewer than
		// three units of its own.
		best = 9999;
		best_x = -1;
		best_y = -1;
		let mut target: Option<CityRef> = None;
		let mut i = 0;
		while i <= cx.gs.city_list.last {
			let other = find_city(cx.gs, i);
			i += 1;
			let Some(other) = other else {
				continue;
			};
			if u32::from(cx.gs.cities[other].owner) != cx.gs.units[unit].owner as u32 {
				continue;
			}
			let (ox, oy) = city_xy(cx.gs, other);
			if cx.gs.tiles[tile_at(cx.gs, ox, oy)].continent() != home {
				continue;
			}
			if other == city {
				continue;
			}
			if City::ai_num_workers(cx.gs, other) >= 3 {
				continue;
			}
			let flag = terrain_flag(cx.gs, unit);
			let n = City::ai_base_terraform(cx, other, Some(unit), flag);
			if n == 0 {
				continue;
			}
			let (wx, wy, x, y) = city_tile(&cx.gs.scenario.map, (ox, oy), n);
			if x >= cx.gs.scenario.map.width || y >= cx.gs.scenario.map.height {
				continue;
			}
			if mine != 0 {
				let map = &cx.gs.scenario.map;
				let index = map.tile_index(wx, wy);
				let tile = &cx.gs.tiles[map.tile(cx.gs, index)];
				if tile.city_area == -1 && !tile.can_be_cleaned_up(0) {
					let size = cx.gs.cities[other].population.size;
					let flag = terrain_flag(cx.gs, unit);
					if size <= City::ai_terraformed_squares(cx, other, flag) {
						continue;
					}
				}
			}
			if worker.from_unit(cx, x, y, PATH_ROAD, Some(&mut length)) <= 0 {
				continue;
			}
			let len = (City::ai_num_workers(cx.gs, other) + 1) * length;
			length = len;
			if len < best {
				best_x = x;
				best_y = y;
				best = len;
				target = Some(other);
			}
		}
		if let Some(target) = target {
			cx.gs.units[unit].worker_city_id = cx.gs.cities[target].id;
			worker.go_to(cx, best_x, best_y);
			return;
		}

		// For an AI with more cities on the landmass, a road to a strategic
		// resource its city lacks.
		let on_landmass = |gs: &GameState| {
			landmass_count(
				gs.players[gs.units[unit].owner as usize]
					.cities_on_landmass
					.as_deref(),
				i32::from(home),
			)
		};
		if !human(cx.gs, owner) && on_landmass(cx.gs) > 1 && City::reaches_capital(cx.gs, city) {
			best = 9999;
			best_x = -1;
			best_y = -1;
			worker.each_tile(cx, &mut |cx, x, y| {
				if cx.gs.tiles[tile_at(cx.gs, x, y)].features() & (1 << 17) != 0 {
					return false;
				}
				let tx = x & 0xffff;
				let ty = y & 0xffff;
				if Civ3World::colony_blocked(cx.gs, tx, ty, cx.gs.units[unit].owner) as u32 != 0 {
					return false;
				}
				let r = worker.visible_resource(cx.gs, x, y);
				if r == -1
					|| !scenario::resource(cx.gs, r).is_strategic()
					|| City::has_resource(cx.gs, city, r)
				{
					return false;
				}
				if Leader::ai_num_workers_road_rail_colony_to(cx.gs, owner, tx, ty) != 0 {
					return false;
				}
				if worker.path(cx, city_x, city_y, tx, ty, PATH_ROAD, Some(&mut length)) > 0
					&& length < best
				{
					best = length;
					best_y = ty;
					best_x = tx;
				}
				false
			});
			if in_map(&cx.gs.scenario.map, best_x, best_y)
				&& ((worker.job_tech(cx.gs, JOB_ROAD)
					&& worker.job_resources(cx.gs, JOB_ROAD, city_x, city_y))
					|| Unit::can_build_railroad_at(cx.gs, unit, city_x, city_y))
			{
				let (ux, uy) = unit_xy(cx.gs, unit);
				if PathManager::is_city_connected_to(cx.gs, city, ux, uy)
					&& worker.from_unit(cx, best_x, best_y, PATH_ROUTE, None) > 0
				{
					worker.route(cx, city_id, Unit::COLONY, best_x, best_y);
					return;
				}
				if worker.from_unit(cx, city_x, city_y, PATH_GO, None) > 0 {
					cx.gs.units[unit].worker_city_id = city_id;
					worker.go_to(cx, city_x, city_y);
					return;
				}
			}
		}

		// Its city's best tile again, where its owner has one city or the
		// city few units.
		if mine != 0
			&& (cx.gs.players[cx.gs.units[unit].owner as usize].city_count == 1
				|| City::ai_num_workers(cx.gs, city)
					< i32::from(cx.gs.units[unit].worker_city_id == city_id) + 3)
		{
			let (nx, ny) = neighbour(&cx.gs.scenario.map, mine, city_x, city_y);
			let x = nx & 0xffff;
			let y = ny & 0xffff;
			if x < cx.gs.scenario.map.width && y < cx.gs.scenario.map.height {
				if worker.at(cx.gs, x, y) {
					cx.gs.units[unit].worker_city_id = city_id;
					worker.no_protected_unit(cx);
					let (ux, uy) = unit_xy(cx.gs, unit);
					let flag = terrain_flag(cx.gs, unit);
					let job_orders = City::ai_terraform_mission(cx, city, ux, uy, flag, None);
					worker.set_orders(cx, job_orders);
					return;
				}
				if worker.from_unit(cx, x, y, PATH_GO, None) > 0 {
					cx.gs.units[unit].worker_city_id = city_id;
					worker.go_to(cx, x, y);
					return;
				}
			}
		}

		// For an AI, a radar tower on the best defended tile of its
		// territory, the fewer of its radar towers near the better.
		if !human(cx.gs, owner) {
			let mut value = 0;
			best = 9999;
			best_x = -1;
			best_y = -1;
			let mut workers_at = Leader::worker_counts(owner);
			worker.each_tile(cx, &mut |cx, x, y| {
				if !worker.territory(cx.gs, x, y) {
					return false;
				}
				if cx.gs.tiles[tile_at(cx.gs, x, y)].has_satellite() {
					return false;
				}
				let owner_id = cx.gs.units[unit].owner;
				if (0..=31).contains(&owner_id)
					&& cx.gs.tiles[tile_at(cx.gs, x, y)].radar_cover & bit(owner_id) != 0
				{
					return false;
				}
				let tx = x & 0xffff;
				let ty = y & 0xffff;
				if !worker.job_here(cx, JOB_RADAR_TOWER, tx, ty) {
					return false;
				}
				if !worker.at(cx.gs, tx, ty) && workers_at(cx.gs, tx, ty) != 0 {
					return false;
				}
				let gs = &mut *cx.gs;
				let map = &gs.scenario.map;
				let tile = &gs.tiles[tile_at(gs, x, y)];
				let mut defence = tile.defence_bonus(gs) + 1000;
				if tile.has_river() {
					defence += gs.scenario.rules.river_defence_bonus;
				}
				for k in 1..9 {
					let (nx, ny) = neighbour(map, k, tx, ty);
					if in_map(map, nx, ny) && !worker.territory(gs, nx, ny) {
						defence += 100;
					}
				}
				let mut radars = 1;
				for k in 0..0x51 {
					let (nx, ny) = neighbour(map, k, tx, ty);
					if !in_map(map, nx, ny) {
						continue;
					}
					if !gs.tiles[tile_at(gs, nx, ny)].has_radar(0) {
						continue;
					}
					if gs.tiles[tile_at(gs, nx, ny)].satellite_owner(gs) == gs.units[unit].owner {
						radars += if k < 0x31 { 4 } else { 1 };
					}
				}
				let defence_score = checked_div(defence, radars, "Unit::ai_terraform_move");
				if value > defence_score {
					return false;
				}
				if worker.at(cx.gs, tx, ty) {
					best_x = tx;
					best_y = ty;
					return true;
				}
				if worker.from_unit(cx, tx, ty, PATH_GO, Some(&mut length)) > 0
					&& (value < defence_score || length < best)
				{
					best = length;
					best_x = tx;
					best_y = ty;
					value = defence_score;
				}
				false
			});
			if in_map(&cx.gs.scenario.map, best_x, best_y) {
				cx.gs.units[unit].worker_city_id = -1;
				if worker.at(cx.gs, best_x, best_y) {
					worker.no_protected_unit(cx);
					worker.set_orders(cx, Unit::orders_for_job(JOB_RADAR_TOWER));
					return;
				}
				worker.go_to(cx, best_x, best_y);
				return;
			}
		}

		// For an AI with more cities on the landmass, a road to a tradable
		// resource, eight times nearer where its city lacks it.
		if !human(cx.gs, owner) && on_landmass(cx.gs) > 1 && City::reaches_capital(cx.gs, city) {
			best = 9999;
			best_x = -1;
			best_y = -1;
			worker.each_tile(cx, &mut |cx, x, y| {
				if cx.gs.tiles[tile_at(cx.gs, x, y)].features() & (1 << 17) != 0 {
					return false;
				}
				let tx = x & 0xffff;
				let ty = y & 0xffff;
				if Civ3World::colony_blocked(cx.gs, tx, ty, cx.gs.units[unit].owner) as u32 != 0 {
					return false;
				}
				let r = worker.visible_resource(cx.gs, x, y);
				if r == -1 || !scenario::resource(cx.gs, r).is_tradable() {
					return false;
				}
				if Leader::ai_num_workers_road_rail_colony_to(cx.gs, owner, tx, ty) != 0 {
					return false;
				}
				if worker.path(cx, city_x, city_y, tx, ty, PATH_ROAD, Some(&mut length)) <= 0 {
					return false;
				}
				if !City::has_resource(cx.gs, city, r) {
					length /= 8;
				}
				if length < best {
					best_y = ty;
					best_x = tx;
					best = length;
				}
				false
			});
			if in_map(&cx.gs.scenario.map, best_x, best_y) && worker.may_road(cx.gs, city, true) {
				let (ux, uy) = unit_xy(cx.gs, unit);
				if PathManager::is_city_connected_to(cx.gs, city, ux, uy)
					&& worker.from_unit(cx, best_x, best_y, PATH_ROUTE, None) > 0
				{
					worker.route(cx, city_id, Unit::COLONY, best_x, best_y);
					return;
				}
				if worker.from_unit(cx, city_x, city_y, PATH_GO, None) > 0 {
					cx.gs.units[unit].worker_city_id = city_id;
					worker.go_to(cx, city_x, city_y);
					return;
				}
			}
		}

		worker.no_protected_unit(cx);
		worker.set_orders(cx, Unit::CLEAR_POLLUTION);
		if worker.kept(cx) {
			cx.gs.units[unit].worker_city_id = -1;
			return;
		}

		// A barricade [guess] on its land of feature 23 where units stand,
		// or a fortress, the nearest, less where workers are at work
		// already.
		let worker_actions = scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).actions[2];
		let mut workers_at = Leader::worker_counts(owner);
		best = 9999;
		best_x = -1;
		best_y = -1;
		worker.each_tile(cx, &mut |cx, x, y| {
			if !worker.territory(cx.gs, x, y) {
				return false;
			}
			if !cx.gs.tiles[tile_at(cx.gs, x, y)].is_chokepoint() {
				return false;
			}
			let tx = x & 0xffff;
			let ty = y & 0xffff;
			if count_units_at(cx.gs, tx, ty, 3, 1, -1, -1) == 0 {
				return false;
			}
			if !worker.at(cx.gs, tx, ty) && workers_at(cx.gs, tx, ty) >= 2 {
				return false;
			}
			if !worker.job_here(cx, JOB_FORTRESS, tx, ty)
				&& !(worker.job_here(cx, JOB_BARRICADE, tx, ty)
					&& worker_actions & CAN_BARRICADE != 0)
			{
				return false;
			}
			if worker.at(cx.gs, tx, ty) {
				best_x = tx;
				best_y = ty;
				return true;
			}
			if worker.from_unit(cx, tx, ty, PATH_GO, Some(&mut length)) > 0 {
				let len = (count_units_at(cx.gs, tx, ty, 2, 0xc, -1, -1) + 1) * (length + 1);
				length = len;
				if len < best {
					best_y = ty;
					best_x = tx;
					best = len;
				}
			}
			false
		});
		if in_map(&cx.gs.scenario.map, best_x, best_y) {
			cx.gs.units[unit].worker_city_id = -1;
			worker.no_protected_unit(cx);
			if !worker.at(cx.gs, best_x, best_y) {
				worker.set_orders(cx, Unit::GO_TO);
				cx.gs.units[unit].goto_y = best_y;
				cx.gs.units[unit].goto_x = best_x;
				return;
			}
			if worker.job_here(cx, JOB_BARRICADE, best_x, best_y)
				&& scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).actions[2] & CAN_BARRICADE
					!= 0
			{
				worker.set_orders(cx, Unit::orders_for_job(JOB_BARRICADE));
			} else {
				worker.set_orders(cx, Unit::orders_for_job(JOB_FORTRESS));
			}
			return;
		}

		// A road or railroad on any tile of its territory, the nearest.
		best = 9999;
		best_x = -1;
		best_y = -1;
		let mut last_x = 0;
		let mut last_y = 0;
		worker.each_tile(cx, &mut |cx, x, y| {
			last_x = x;
			last_y = y;
			if !worker.territory(cx.gs, x, y) {
				return false;
			}
			let tx = x & 0xffff;
			let ty = y & 0xffff;
			if !worker.at(cx.gs, tx, ty) && workers_at(cx.gs, tx, ty) >= 2 {
				return false;
			}
			if !worker.job_here(cx, JOB_ROAD, tx, ty) && !worker.job_here(cx, JOB_RAILROAD, tx, ty)
			{
				return false;
			}
			if worker.at(cx.gs, tx, ty) {
				best_x = tx;
				best_y = ty;
				return true;
			}
			if worker.from_unit(cx, tx, ty, PATH_GO, Some(&mut length)) > 0 {
				let len = (count_units_at(cx.gs, tx, ty, 2, 0xc, -1, -1) + 1) * (length + 1);
				length = len;
				if len < best {
					best_y = ty;
					best_x = tx;
					best = len;
				}
			}
			false
		});
		if in_map(&cx.gs.scenario.map, best_x, best_y) {
			if worker.at(cx.gs, best_x, best_y) {
				let rail = worker.job_here(cx, JOB_RAILROAD, last_x & 0xffff, last_y & 0xffff);
				cx.gs.units[unit].worker_city_id = -1;
				worker.no_protected_unit(cx);
				worker.set_orders(
					cx,
					if rail {
						Unit::orders_for_job(JOB_RAILROAD)
					} else {
						Unit::orders_for_job(JOB_ROAD)
					},
				);
				return;
			}
			cx.gs.units[unit].worker_city_id = -1;
			worker.go_to(cx, best_x, best_y);
			return;
		}

		// Home: an AI's joins its city, a person's stays; else it goes
		// there, or waits, and fortifies.
		if worker.at(cx.gs, city_x, city_y) {
			if !human(cx.gs, owner) {
				if City::not_capped_or_starving(cx.gs, city) {
					Unit::join_city(cx, unit, city);
					return;
				}
				Unit::disband(cx, unit);
				return;
			}
			cx.gs.units[unit].worker_city_id = -1;
		} else {
			if worker.from_unit(cx, city_x, city_y, PATH_GO, None) > 0 {
				cx.gs.units[unit].worker_city_id = city_id;
				worker.go_to(cx, city_x, city_y);
				return;
			}
			worker.no_protected_unit(cx);
			worker.set_orders(cx, Unit::GO_TO_NEAREST_CITY);
			if worker.kept(cx) {
				cx.gs.units[unit].worker_city_id = -1;
				return;
			}
			cx.gs.units[unit].worker_city_id = -1;
		}
		worker.no_protected_unit(cx);
		worker.set_orders(cx, Unit::FORTIFIED);
		Unit::skip_turn(cx.gs, unit);
	}
}
