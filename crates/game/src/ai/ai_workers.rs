//! Worker automation, the city's choice of a worker's job on a tile (its slot
//! 0x3c) and of the tile to work (slot 0x40), whether irrigating a tile pays
//! more than mining it and whether changing its terrain pays, the player's
//! counts of workers bound for a tile, and the terraformers' move function
//! (strategy bit 12), which the AI's workers and a person's automated ones go
//! through.
//!
//! The original keeps the offsets that neighbor_offset gives and the length
//! that the path search gives in its frame; here they are locals.

use civ3_base::x86::{bit, checked_div, divide_error, ftol};

use crate::biq::unit_type::UnitType;
use crate::biq::worker_job::WorkerJob;
use crate::city::{City, CityRef};
use crate::map::map::{city_at, neighbor_offset};
use crate::map::map_queries::nearest_city;
use crate::map::occupancy::count_units_at;
use crate::map::{Map, Tile, TileRef, wrap_coord};
use crate::net::multiplayer::is_multiplayer;
use crate::player::Player;
use crate::source_literals as game_literals;
use crate::state::game::player_is_human;
use crate::state::{Cx, GameState, find_city, find_unit, scenario};
use crate::trade_net::TradeNet;
use crate::unit::{Unit, UnitRef};

use super::player_ai::landmass_count;

civ3_base::literal!(float_1_commerce: f32 = 1.0);
civ3_base::literal!(float_4_irrigation: f32 = 4.0);
civ3_base::literal!(float_4_mining: f32 = 4.0);

// The TFRM jobs (biq::WorkerJob) and the unit's state for a job.
const job_mine: i32 = WorkerJob::mine;
const job_irrigate: i32 = WorkerJob::irrigation;
const job_fortress: i32 = WorkerJob::fortress;
const job_road: i32 = WorkerJob::road;
const job_railroad: i32 = WorkerJob::railroad;
const job_clean: i32 = WorkerJob::clear_damage;
const job_radar_tower: i32 = WorkerJob::radar_tower;
const job_barricade: i32 = WorkerJob::barricade;
const fn job_state(job: i32) -> i32 {
	job + 2
}
// The unit's states that the terraformers set (Unit's states): fortified,
// on the go-to, building a road or railroad to its target, a road to a
// resource, irrigation toward fresh water [guess], waiting in the city
// [guess], and waiting.
const state_fortify: i32 = 1;
const state_goto: i32 = 0x10;
const state_road_to: i32 = 0x11;
const state_railroad_to: i32 = 0x12;
const state_road_to_strategic: i32 = 0x13;
const state_irrigate_to: i32 = 0x14;
const state_stay: i32 = 0x18;
const state_wait: i32 = 0x1d;
// The worker actions (PRTO actions[2]) by which a unit may do a job, as
// the city's instruction asks for them.
const can_road: u32 = 1 << 2;
const can_railroad: u32 = 1 << 3;
const can_mine: u32 = 1 << 5;
const can_irrigate: u32 = 1 << 6;
const can_clear_forest: u32 = 1 << 7;
const can_clear_wetlands: u32 = 1 << 8;
const can_clean: u32 = 1 << 10;
const can_radar_tower: u32 = 1 << 14;
const can_barricade: u32 = 1 << 16;
// The city's area: its 21 tiles, by map_neighbor_index.
const area: i32 = 21;
// The flags of the enemy scan of the workers.
const scan_worker: i32 = 0x31;
// The flag of a tech under which irrigation needs no fresh water
// [guess: Electricity's], and that of the city's food surplus below which
// its workers irrigate toward water.
const tech_flag_irrigation: u32 = 2;
const food_surplus_low: i32 = 2;
// The path search's flags (trade_net::set_unit_path): to go, to measure a
// road, to measure a route along roads.
const path_go: u32 = 1;
const path_road: u32 = 0x21;
const path_route: u32 = 0x41;
// The status bit of an automated worker's that it may change terrain
// [guess: the person's "don't change terrain"].
const status_keep_terrain: u32 = 1 << 4;

fn human(gs: &GameState, q: i32) -> bool {
	player_is_human(gs, gs.players[q as usize].id)
}
fn in_map(map: &Map, x: i32, y: i32) -> bool {
	x >= 0 && x < map.width && y >= 0 && y < map.height
}
// The value the original pushes for a worker's freedom to change terrain:
// the unit's status shifted right by 4 with its low byte 1 where bit 4 is
// clear, else 0; its callees test the low byte.
fn terrain_flag(gs: &GameState, u: UnitRef) -> u32 {
	let s = gs.units[u].status >> 4;
	(s & 0xffff_ff00) | (!s & 1)
}
fn terrain_kind(gs: &GameState, t: TileRef) -> i32 {
	gs.tiles[t].terrain_type()
}
fn tile_at(gs: &GameState, x: i32, y: i32) -> TileRef {
	gs.scenario.map.tile_at(gs, x, y)
}
fn city_xy(gs: &GameState, city: CityRef) -> (i32, i32) {
	let c = &gs.cities[city];
	(i32::from(c.x), i32::from(c.y))
}
fn unit_xy(gs: &GameState, u: UnitRef) -> (i32, i32) {
	(gs.units[u].x, gs.units[u].y)
}
/// The enemy scan of the workers, whose found unit no caller asks for.
fn enemy_near(gs: &mut GameState, player: i32, x: i32, y: i32, at_war_only: bool) -> bool {
	let mut found = 0;
	Player::find_enemy_near(
		gs,
		player,
		x as u32,
		y as u32,
		true,
		at_war_only,
		false,
		true,
		false,
		scan_worker,
		&mut found,
	) as u8
		!= 0
}

impl City {
	/// The tile of the city's area (its index 1 to 20) that a worker should
	/// go to (slot 0x40), or 0: one with a job (instruct_worker) that no more
	/// than one other worker of the owner works or is bound for and no enemy
	/// is near, the first with pollution at once, else the best by its
	/// irrigation, mining and road (map's values of them) and, for an
	/// airfield, the defence its terrain gives over the radar towers near
	/// it; irrigation away from fresh water counts twice where the owner may
	/// irrigate so.
	pub fn best_worker_tile(
		cx: &mut Cx<'_>,
		city: CityRef,
		unit: Option<UnitRef>,
		exact: u32,
	) -> i32 {
		let mut dx = 0;
		let mut dy = 0;
		let owner = i32::from(cx.gs.cities[city].owner);
		let mut best = 0;
		let mut choice = 0;
		for i in 1..area {
			neighbor_offset(i, &mut dx, &mut dy);
			let (cx0, cy0) = city_xy(cx.gs, city);
			let x = cx.gs.scenario.map.wrap_x(cx0 + dx);
			let y = cx.gs.scenario.map.wrap_y(cy0 + dy);
			let city_owner = i32::from(cx.gs.cities[city].owner);
			if let Some(u) = unit {
				let (ux, uy) = unit_xy(cx.gs, u);
				let (gx, gy) = (cx.gs.units[u].goto_x, cx.gs.units[u].goto_y);
				if !(ux == x && uy == y)
					&& !(gx == x && gy == y)
					&& Player::workers_at(cx.gs, city_owner, x, y) > 1
				{
					continue;
				}
			}
			if enemy_near(cx.gs, city_owner, x, y, true) {
				continue;
			}
			let job = City::instruct_worker(cx, city, x, y, exact, unit);
			if job == 0 {
				continue;
			}
			if job == job_state(job_clean) {
				return i;
			}
			let map = &cx.gs.scenario.map;
			let index = map.tile_index(x, y);
			let mut kind = terrain_kind(cx.gs, map.tile(cx.gs, index));
			let to = cx.gs.tiles[map.tile(cx.gs, index)].terrain_rule_70(cx.gs);
			if to != -1 && City::terraform_pays(cx.gs, city, x, y, kind, to, exact as u8 != 0) {
				kind = to;
			}
			let irrigate = City::prefers_irrigation(cx, city, x, y, kind, exact);
			let gs = &mut *cx.gs;
			let map = &gs.scenario.map;
			let mine = !irrigate && gs.tiles[map.tile(gs, index)].mining_bonus(gs) > 0;
			let mut v = 0;
			if job == job_state(job_radar_tower) {
				let mut defence = scenario::terrain(gs, kind).defence_bonus + 1000;
				if gs.tiles[map.tile(gs, index)].has_river() != 0 {
					defence = defence + gs.scenario.rules.river_defence_bonus;
				}
				let mut radars = 1;
				let wraps_x = map.wrap_flags & Map::wraps_x != 0;
				let wraps_y = map.wrap_flags & Map::wraps_y != 0;
				for k in 0..0x51 {
					neighbor_offset(k, &mut dx, &mut dy);
					let rx = wrap_coord(x + dx, map.width, wraps_x);
					let ry = wrap_coord(y + dy, map.height, wraps_y);
					if !in_map(map, rx, ry) {
						continue;
					}
					if gs.tiles[tile_at(gs, rx, ry)].has_radar(0) == 0 {
						continue;
					}
					if gs.tiles[tile_at(gs, rx, ry)].building_owner(gs)
						!= i32::from(gs.cities[city].owner)
					{
						continue;
					}
					radars = radars + if k < 0x31 { 4 } else { 1 };
				}
				v = checked_div(defence, radars, "City::best_worker_tile");
			}
			let weighted = |yield_: i32, first: f32, second: f32, base: i32| {
				let weight = f64::from(yield_) * f64::from(first) * f64::from(second);
				ftol(weight + f64::from(base))
			};
			let food = Map::food_yield_at(cx.gs, x, y, kind, owner, irrigate as i32, Some(city));
			v = weighted(
				food,
				*float_4_irrigation.get(),
				*game_literals::float_1_4.get(),
				v,
			);
			let shields = Map::shield_yield_at(cx.gs, x, y, kind, owner, mine as i32, Some(city));
			v = weighted(
				shields,
				*float_4_mining.get(),
				*game_literals::float_1_1.get(),
				v,
			);
			let commerce = Map::commerce_yield_at(cx.gs, x, y, kind, owner, 1, Some(city));
			v = weighted(commerce, *float_1_commerce.get(), 1.0, v);
			let (cx0, cy0) = city_xy(cx.gs, city);
			if irrigate
				&& !Map::near_fresh_water(cx.gs, cx0, cy0, true)
				&& (Map::near_fresh_water(cx.gs, x, y, true)
					|| Player::knows_tech_with_flags(
						cx.gs,
						i32::from(cx.gs.cities[city].owner),
						tech_flag_irrigation,
					)) {
				v = v + v;
			}
			if v > best {
				best = v;
				choice = i;
			}
		}
		choice
	}

	/// The job a worker should do on (x, y) in the city's area (slot 0x3c),
	/// as the unit's state (job + 2), or 0 for none: by the unit's type's
	/// worker actions (all for no unit), an AI's radar tower, the
	/// pollution's clean-up, a change of terrain that pays, a road, a
	/// railroad, and irrigation or a mine by prefers_irrigation, a draw of 1
	/// in 3 where it can do either and has neither.
	pub fn instruct_worker(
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
					[UnitType::worker_actions as usize]
			}
			None => !0,
		};
		let can = |a: u32| actions & a != 0;
		let tile = |gs: &GameState| tile_at(gs, x, y);
		if cx.gs.tiles[tile(cx.gs)].is_water() != 0 {
			return 0;
		}
		if cx.gs.tiles[tile(cx.gs)].has_city() {
			return 0;
		}
		let (cx0, cy0) = city_xy(cx.gs, city);
		if cx.gs.scenario.map.neighbor_index(cx0, cy0, x, y, area) == -1 {
			return 0;
		}
		if cx.gs.tiles[tile(cx.gs)].get_territory() != cx.gs.cities[city].owner {
			return 0;
		}
		let owner = i32::from(cx.gs.cities[city].owner);
		let job = |cx: &mut Cx<'_>, j: i32| {
			let player = i32::from(cx.gs.cities[city].owner);
			Player::can_do_worker_job(cx, player, j, x, y, false)
		};
		if !human(cx.gs, owner) && can(can_radar_tower) {
			let gs = &mut *cx.gs;
			let mut skip = false;
			if (0..32).contains(&owner)
				&& gs.tiles[tile_at(gs, cx0, cy0)].radar_cover & bit(owner) != 0
			{
				skip = true;
			} else if gs.tiles[tile(gs)].has_building() != 0 {
				skip = true;
			} else {
				let o = i32::from(gs.cities[city].owner);
				if (0..32).contains(&o) && gs.tiles[tile(gs)].radar_cover & bit(o) != 0 {
					skip = true;
				}
			}
			if !skip && job(cx, job_radar_tower) {
				return job_state(job_radar_tower);
			}
		}
		if can(can_clean)
			&& cx.gs.tiles[tile(cx.gs)].has_pollution_or_craters(0) != 0
			&& job(cx, job_clean)
		{
			return job_state(job_clean);
		}
		let kind = terrain_kind(cx.gs, tile(cx.gs));
		let to = cx.gs.tiles[tile(cx.gs)].terrain_rule_70(cx.gs);
		if to != -1 && City::terraform_pays(cx.gs, city, x, y, kind, to, exact as u8 != 0) {
			let may = if kind == Tile::forest {
				can(can_clear_forest)
			} else if (Tile::jungle..=Tile::marsh).contains(&kind) {
				can(can_clear_wetlands)
			} else {
				unit.is_none()
			};
			let change = scenario::terrain(cx.gs, kind).worker_job;
			if job(cx, change) && may {
				return job_state(change);
			}
		}
		if job(cx, job_road) && can(can_road) {
			return job_state(job_road);
		}
		if job(cx, job_railroad) && can(can_railroad) {
			return job_state(job_railroad);
		}
		let t = tile(cx.gs);
		let irrigable = job(cx, job_irrigate) && can(can_irrigate);
		let minable = job(cx, job_mine) && can(can_mine);
		let irrigated = cx.gs.tiles[t].has_irrigation(0) != 0;
		let mined = cx.gs.tiles[t].has_mine(0) != 0;
		// Without `exact` it leaves a tile irrigated or mined as it is.
		if exact as u8 == 0 && (irrigated || mined) {
			return 0;
		}
		if (irrigable || irrigated) && (minable || mined) {
			if City::prefers_irrigation(cx, city, x, y, kind, exact) {
				return if irrigated {
					0
				} else {
					job_state(job_irrigate)
				};
			}
			return if mined { 0 } else { job_state(job_mine) };
		}
		let draw = cx.gs.game.random.draw(3) & 0xffff;
		if irrigable {
			if draw & 1 != 0 || !minable {
				return job_state(job_irrigate);
			}
			return job_state(job_mine);
		}
		if minable { job_state(job_mine) } else { 0 }
	}

	/// Whether changing a tile's terrain from `kind` to `to` pays: with
	/// `exact`, where what the tile yields after it (the new terrain's food,
	/// shields, commerce, its best of irrigation and mining and its road, and
	/// grassland's extra shield from feature 16) beats what it yields now (as
	/// the tile's methods give it), or equals it with more food and
	/// irrigation; else where it doubles it.
	pub fn terraform_pays(
		gs: &mut GameState,
		city: CityRef,
		x: i32,
		y: i32,
		kind: i32,
		to: i32,
		exact: bool,
	) -> bool {
		let map = &gs.scenario.map;
		let index = map.tile_index(x, y);
		let tile = || &gs.tiles[map.tile(gs, index)];
		let t = tile();
		let mut grassland_shield =
			i32::from(kind == Tile::grassland && tile().has_feature_16() != 0);
		let mining = t.mining_bonus(gs);
		let best = if t.irrigation_bonus(gs) > mining {
			t.irrigation_bonus(gs)
		} else {
			t.mining_bonus(gs)
		};
		let mut now = t.road_bonus(gs);
		now = now + t.base_commerce(gs);
		let mut sum = t.base_shields(gs) + best;
		sum = sum + now;
		now = t.base_food(gs) + sum + grassland_shield;
		grassland_shield = i32::from(to == Tile::grassland && tile().has_feature_16() != 0);
		let r = scenario::terrain(gs, to);
		let irrigation = r.irrigation_bonus;
		let better = if irrigation > r.mining_bonus {
			irrigation
		} else {
			r.mining_bonus
		};
		let after = r.commerce + r.shields + r.road_bonus + r.food + better + grassland_shield;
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
		r.food + irrigation > was.food + was.irrigation_bonus
	}

	/// Whether irrigating (x, y) pays more than mining it, for the city's
	/// owner: the irrigation's and mining's food and shields (times the
	/// executable's 4.0, on the x87), a tile it may not irrigate counting
	/// none; where they are equal, by its mine or irrigation, the
	/// government's tile penalty, the food that a citizen eats and the
	/// tile's diagonal neighbours, whose own choice on a tile of even y it
	/// asks again. `kind` is not read.
	pub fn prefers_irrigation(
		cx: &mut Cx<'_>,
		city: CityRef,
		x: i32,
		y: i32,
		kind: i32,
		exact: u32,
	) -> bool {
		let _ = kind;
		let t = tile_at(cx.gs, x, y);
		let mut irrigation = ftol(
			f64::from(cx.gs.tiles[t].irrigation_bonus(cx.gs))
				* f64::from(*float_4_irrigation.get()),
		);
		let mut food_extra = irrigation;
		let owner = cx.gs.cities[city].owner;
		if cx.gs.tiles[t].has_irrigation(0) == 0
			&& !Player::can_do_worker_job(cx, i32::from(owner), job_irrigate, x, y, false)
		{
			food_extra = 0;
			irrigation = 0;
		}
		let gs = &mut *cx.gs;
		let mining =
			ftol(f64::from(gs.tiles[t].mining_bonus(gs)) * f64::from(*float_4_mining.get()));
		if irrigation <= 0 {
			return false;
		}
		if irrigation > mining {
			return true;
		}
		if irrigation != mining {
			return false;
		}
		if gs.tiles[t].has_mine(0) != 0 {
			return false;
		}
		if gs.tiles[t].has_irrigation(0) != 0 {
			return true;
		}
		// A resource past the GOOD records, which an edited save's or
		// scenario's tile gives, adds nothing, where the original reads
		// past them.
		let good = match gs.tiles[t].get_resource() {
			-1 => None,
			r => gs
				.scenario
				.resources
				.as_deref()
				.and_then(|goods| goods.get(r as u32 as usize)),
		};
		let mut food = gs.tiles[t].base_food(gs);
		if let Some(good) = good {
			food = food + good.food;
		}
		let mut shields = gs.tiles[t].base_shields(gs);
		if let Some(good) = good {
			shields = shields + good.shields;
		}
		if terrain_kind(gs, tile_at(gs, x, y)) == Tile::grassland
			&& gs.tiles[tile_at(gs, x, y)].has_feature_16() != 0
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
		let wraps_x = map.wrap_flags & Map::wraps_x != 0;
		let wraps_y = map.wrap_flags & Map::wraps_y != 0;
		let (width, height) = (map.width, map.height);
		let diagonal_dx = civ3_base::literals::source::diagonal_dx.get();
		let diagonal_dy = civ3_base::literals::source::diagonal_dy.get();
		for k in 0..4 {
			let nx = wrap_coord(diagonal_dx[k] + x, width, wraps_x);
			let ny = wrap_coord(diagonal_dy[k] + y, height, wraps_y);
			if !in_map(&cx.gs.scenario.map, nx, ny) {
				continue;
			}
			let mut there = terrain_kind(cx.gs, tile_at(cx.gs, nx, ny));
			let to = cx.gs.tiles[tile_at(cx.gs, nx, ny)].terrain_rule_70(cx.gs);
			if to != -1 && City::terraform_pays(cx.gs, city, nx, ny, there, to, exact as u8 != 0) {
				there = to;
			}
			if City::prefers_irrigation(cx, city, nx, ny, there, exact) {
				agree += 1;
			}
		}
		agree < 3
	}
}

impl Player {
	/// Its terraformers on (x, y) or bound for it by the go-to (states 0x10
	/// and 0x16 to 0x19).
	pub fn workers_at(gs: &mut GameState, player: i32, x: i32, y: i32) -> i32 {
		let id = gs.players[player as usize].id;
		let mut n = 0;
		let mut i = 0;
		while i <= gs.unit_list.last {
			if let Some(u) = find_unit(gs, i) {
				let unit = &gs.units[u];
				if unit.owner == id
					&& scenario::unit_type(gs, unit.r#type).ai_strategies & (1 << 12) != 0
				{
					let s = unit.state;
					if (unit.x == x && unit.y == y)
						|| ((s == state_goto || (0x16..=0x19).contains(&s))
							&& unit.goto_x == x
							&& unit.goto_y == y)
					{
						n += 1;
					}
				}
			}
			i += 1;
		}
		n
	}

	/// Its terraformers, or units of worker action 2 [guess: road], building
	/// a route to (x, y) (states 0x11 to 0x13 and 0x15).
	pub fn route_workers_to(gs: &mut GameState, player: i32, x: i32, y: i32) -> i32 {
		let id = gs.players[player as usize].id;
		let mut n = 0;
		let mut i = 0;
		while i <= gs.unit_list.last {
			if let Some(u) = find_unit(gs, i)
				&& gs.units[u].owner == id
			{
				let unit = &gs.units[u];
				let t = scenario::unit_type(gs, unit.r#type);
				if t.ai_strategies & (1 << 12) != 0 || t.actions[2] & can_road != 0 {
					let s = unit.state;
					if (s == state_road_to
						|| s == state_railroad_to
						|| s == state_road_to_strategic
						|| s == 0x15)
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
	pub fn route_workers_to_city_on(
		gs: &mut GameState,
		player: i32,
		owner: u32,
		landmass: i32,
	) -> i32 {
		let id = gs.players[player as usize].id;
		let mut n = 0;
		let mut i = 0;
		while i <= gs.unit_list.last {
			if let Some(u) = find_unit(gs, i) {
				let unit = &gs.units[u];
				if unit.owner == id
					&& scenario::unit_type(gs, unit.r#type).ai_strategies & (1 << 12) != 0
				{
					let s = unit.state;
					if (s == state_road_to || s == state_railroad_to || s == 0x15)
						&& let Some(city) = city_at(gs, unit.goto_x, unit.goto_y)
						&& u32::from(gs.cities[city].owner) == owner
					{
						let (x, y) = city_xy(gs, city);
						if i32::from(gs.tiles[tile_at(gs, x, y)].get_landmass()) == landmass {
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
	fn escortee_none(self, cx: &mut Cx<'_>) {
		Unit::set_escortee(cx, self.u, -1);
	}
	fn state(self, cx: &mut Cx<'_>, s: i32) {
		Unit::set_state(cx, self.u, s);
	}
	fn orders(self, cx: &mut Cx<'_>) -> bool {
		Unit::carry_out_orders(cx, self.u) != 0
	}
	/// Its orders carried out, or kept: whether it had its turn.
	fn kept(self, cx: &mut Cx<'_>) -> bool {
		self.orders(cx) || cx.gs.units[self.u].state != 0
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
		TradeNet::set_unit_path(cx, x0, y0, x1, y1, Some(self.u), self.owner, flags, len)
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
		u32::from(gs.tiles[tile_at(gs, x, y)].get_territory()) == gs.units[self.u].owner as u32
	}
	fn go_to(self, cx: &mut Cx<'_>, x: i32, y: i32) {
		self.escortee_none(cx);
		self.state(cx, state_goto);
		cx.gs.units[self.u].goto_x = x;
		cx.gs.units[self.u].goto_y = y;
	}
	/// Its job's state, its city's or none, toward (x, y): the go-to's
	/// target set after the state.
	fn route(self, cx: &mut Cx<'_>, ai_city: i32, s: i32, x: i32, y: i32) {
		cx.gs.units[self.u].ai_city = ai_city;
		self.escortee_none(cx);
		self.state(cx, s);
		cx.gs.units[self.u].goto_x = x;
		cx.gs.units[self.u].goto_y = y;
	}
	fn job_tech(self, gs: &GameState, job: i32) -> bool {
		Player::has_tech(
			gs,
			self.owner,
			scenario::record(&gs.scenario.worker_jobs, job).required_tech,
		)
	}
	fn job_resources(self, gs: &mut GameState, job: i32, x: i32, y: i32) -> bool {
		Player::has_resources_for_job(gs, self.owner, job, x, y)
	}
	fn job_here(self, cx: &mut Cx<'_>, job: i32, x: i32, y: i32) -> bool {
		Player::can_do_worker_job(cx, self.owner, job, x, y, false)
	}
	fn may_road(self, gs: &mut GameState, city: CityRef, rail_too: bool) -> bool {
		let (cx, cy) = city_xy(gs, city);
		if self.job_tech(gs, job_road) && self.job_resources(gs, job_road, cx, cy) {
			return true;
		}
		rail_too && self.job_tech(gs, job_railroad) && self.job_resources(gs, job_railroad, cx, cy)
	}
	fn rail_or_road(self, gs: &mut GameState, city: CityRef) -> i32 {
		let (cx, cy) = city_xy(gs, city);
		if self.job_tech(gs, job_railroad) && self.job_resources(gs, job_railroad, cx, cy) {
			state_railroad_to
		} else {
			state_road_to
		}
	}
	fn visible_resource(self, gs: &GameState, x: i32, y: i32) -> i32 {
		gs.tiles[tile_at(gs, x, y)].resource_visible_to(gs, gs.units[self.u].owner)
	}
	/// A scan of the map's tiles of its landmass, until `visit` says so.
	fn each_tile(self, cx: &mut Cx<'_>, visit: &mut dyn FnMut(&mut Cx<'_>, i32, i32) -> bool) {
		let count = i32::from(cx.gs.scenario.map.tile_count);
		for i in 0..count {
			let half = cx.gs.scenario.map.width >> 1;
			if half == 0 {
				divide_error("Unit::ai_move_terraformer");
			}
			let y = (i64::from(i) / i64::from(half)) as i32;
			let x = ((i64::from(i) % i64::from(half)) * 2 + i64::from(y & 1)) as i32;
			if cx.gs.tiles[tile_at(cx.gs, x, y)].get_landmass() != self.home {
				continue;
			}
			if visit(cx, x, y) {
				break;
			}
		}
	}
}

/// neighbor_offset's n-th tile around (x, y), wrapped as the map wraps.
fn neighbour(map: &Map, n: i32, x: i32, y: i32) -> (i32, i32) {
	let mut dx = 0;
	let mut dy = 0;
	neighbor_offset(n, &mut dx, &mut dy);
	(
		wrap_coord(dx + x, map.width, map.wrap_flags & Map::wraps_x != 0),
		wrap_coord(dy + y, map.height, map.wrap_flags & Map::wraps_y != 0),
	)
}

/// The tile of the city's offset `n`, wrapped, and its coordinates' low
/// words.
fn city_tile(map: &Map, city: (i32, i32), n: i32) -> (i32, i32, i32, i32) {
	let mut dx = 0;
	let mut dy = 0;
	neighbor_offset(n, &mut dx, &mut dy);
	let wx = map.wrap_x(city.0 + dx);
	let wy = map.wrap_y(city.1 + dy);
	(wx, wy, wx & 0xffff, wy & 0xffff)
}

impl Unit {
	/// The terraformers' move function (strategy bit 12), for the AI's
	/// workers and a person's automated ones. Its city is its `ai_city`, or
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
	pub fn ai_move_terraformer(cx: &mut Cx<'_>, unit: UnitRef) {
		let u = unit;
		let mut length = 0;
		let owner = cx.gs.units[u].owner;
		let (ux, uy) = unit_xy(cx.gs, u);
		let home = cx.gs.tiles[tile_at(cx.gs, ux, uy)].get_landmass();
		let w = Worker { u, owner, home };

		// An enemy near: an AI's worker outside its territory, far from its
		// cities, disbands; else it waits and fortifies. The original pushes
		// its `sete cl` over what has_ability left in the rest of ecx, which
		// the scan does not read.
		let defends = Unit::has_ability(cx.gs, u, UnitType::hidden_nationality as i32);
		let without = !defends;
		if enemy_near(cx.gs, owner, ux, uy, without) {
			if !human(cx.gs, owner) && !w.territory(cx.gs, ux, uy) {
				let unit_owner = cx.gs.units[u].owner;
				nearest_city(cx.gs, ux, uy, unit_owner, i32::from(home), -1, -1, None);
				let reach = if cx.gs.units[u].race != cx.gs.players[unit_owner as usize].race {
					4
				} else {
					6
				};
				if cx.gs.nearest_city_steps > reach {
					Unit::disband(cx, u);
					return;
				}
			}
			Unit::set_escortee(cx, u, -1);
			w.state(cx, state_wait);
			if w.kept(cx) {
				cx.gs.units[u].ai_city = -1;
				return;
			}
			cx.gs.units[u].ai_city = -1;
			w.escortee_none(cx);
			w.state(cx, state_fortify);
			return;
		}
		let city = match find_city(cx.gs, cx.gs.units[u].ai_city) {
			Some(city) => city,
			None => {
				let unit_owner = cx.gs.units[u].owner;
				match nearest_city(cx.gs, ux, uy, unit_owner, i32::from(home), -1, -1, None) {
					Some(city) => city,
					None => {
						cx.gs.units[u].ai_city = -1;
						if human(cx.gs, owner)
							|| cx.gs.players[cx.gs.units[u].owner as usize].city_count < 1
						{
							cx.gs.units[u].ai_city = -1;
							w.escortee_none(cx);
							w.state(cx, state_fortify);
							return;
						}
						Unit::disband(cx, u);
						return;
					}
				}
			}
		};
		let city_id = cx.gs.cities[city].id;
		let (city_x, city_y) = city_xy(cx.gs, city);
		let mut best = 9999;
		let mut bx = -1;
		let mut by = -1;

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
			if gs.tiles[tile_at(gs, x, y)].get_landmass() != home {
				continue;
			}
			if u32::from(gs.tiles[map.tile_at(gs, wx, wy)].get_territory())
				!= gs.units[u].owner as u32
			{
				continue;
			}
			if TradeNet::tile_connected(cx.gs, city, x, y) {
				continue;
			}
			let gs = &mut *cx.gs;
			let r = gs.tiles[gs.scenario.map.tile_at(gs, wx, wy)]
				.resource_visible_to(gs, gs.units[u].owner);
			if r == -1
				|| !scenario::resource(gs, r).is_tradable()
				|| City::has_resource(gs, city, r)
			{
				continue;
			}
			if Player::route_workers_to(cx.gs, owner, x, y) != 0 {
				continue;
			}
			if w.path(cx, city_x, city_y, x, y, path_road, Some(&mut length)) > 0 && length < best {
				best = length;
				bx = x;
				by = y;
			}
		}
		if cx.gs.scenario.map.in_bounds(bx, by) && w.may_road(cx.gs, city, true) {
			let gs = &mut *cx.gs;
			if w.at(gs, bx, by)
				&& ((w.job_tech(gs, job_road) && w.job_resources(gs, job_road, bx, by))
					|| (w.job_tech(gs, job_railroad) && w.job_resources(gs, job_railroad, bx, by)))
				&& w.from_unit(cx, city_x, city_y, path_route, None) > 0
			{
				let gs = &mut *cx.gs;
				let s = if w.job_tech(gs, job_railroad) && w.job_resources(gs, job_railroad, bx, by)
				{
					state_railroad_to
				} else {
					state_road_to
				};
				w.route(cx, city_id, s, city_x, city_y);
				return;
			}
			let (ux, uy) = unit_xy(cx.gs, u);
			if TradeNet::tile_connected(cx.gs, city, ux, uy)
				&& w.from_unit(cx, bx, by, path_route, None) > 0
			{
				let s = w.rail_or_road(cx.gs, city);
				w.route(cx, city_id, s, bx, by);
				return;
			}
			if !is_multiplayer(cx.gs) && w.from_unit(cx, city_x, city_y, path_go, None) > 0 {
				cx.gs.units[u].ai_city = city_id;
				w.go_to(cx, city_x, city_y);
				return;
			}
		}

		// Irrigation toward water for a city short of food, where irrigation
		// needs water and the worker may change terrain.
		if !Player::knows_tech_with_flags(cx.gs, owner, tech_flag_irrigation)
			&& cx.gs.cities[city].yields[City::food_surplus as usize] < food_surplus_low
			&& City::requires_improvement_to_grow(cx.gs, city) == -1
			&& !Map::near_fresh_water(cx.gs, city_x, city_y, true)
			&& cx.gs.units[u].status & status_keep_terrain == 0
		{
			let was = cx.gs.units[u].ai_city;
			cx.gs.units[u].ai_city = city_id;
			w.escortee_none(cx);
			w.state(cx, state_irrigate_to);
			if w.kept(cx) {
				return;
			}
			cx.gs.units[u].ai_city = was;
		}
		if City::has_polluted_tile(cx.gs, city) != 0 {
			w.escortee_none(cx);
			w.state(cx, state_stay);
			if w.kept(cx) {
				cx.gs.units[u].ai_city = -1;
				return;
			}
		}

		// The city's best tile, unless it is a free one of no pollution that
		// the city cannot work yet.
		let flag = terrain_flag(cx.gs, u);
		let mine = City::best_worker_tile(cx, city, Some(u), flag);
		let mut skip = false;
		if mine != 0 {
			let (wx, wy, x, y) = city_tile(&cx.gs.scenario.map, (city_x, city_y), mine);
			if x < cx.gs.scenario.map.width && y < cx.gs.scenario.map.height {
				let map = &cx.gs.scenario.map;
				let index = map.tile_index(wx, wy);
				let t = &cx.gs.tiles[map.tile(cx.gs, index)];
				if t.city_area == -1 && t.has_pollution_or_craters(0) == 0 {
					let size = cx.gs.cities[city].population.size;
					let capital = cx.gs.players[cx.gs.cities[city].owner as usize].capital;
					let flag = terrain_flag(cx.gs, u);
					let workable = City::tiles_without_jobs(cx, city, flag);
					if i32::from(city_id == capital) + 1 + size < workable {
						skip = true;
					}
				}
				if !skip {
					if w.at(cx.gs, x, y) {
						cx.gs.units[u].ai_city = city_id;
						w.escortee_none(cx);
						let (ux, uy) = unit_xy(cx.gs, u);
						let flag = terrain_flag(cx.gs, u);
						let s = City::instruct_worker(cx, city, ux, uy, flag, None);
						w.state(cx, s);
						return;
					}
					if w.from_unit(cx, x, y, path_go, None) > 0 {
						cx.gs.units[u].ai_city = city_id;
						w.go_to(cx, x, y);
						return;
					}
				}
			}
		}

		// A road to a tradable resource anywhere on the landmass, nearer
		// twice where the city lacks it.
		best = 9999;
		bx = -1;
		by = -1;
		w.each_tile(cx, &mut |cx, x, y| {
			if !w.territory(cx.gs, x, y) {
				return false;
			}
			let tx = x & 0xffff;
			let ty = y & 0xffff;
			if TradeNet::tile_connected(cx.gs, city, tx, ty) {
				return false;
			}
			let r = w.visible_resource(cx.gs, x, y);
			if r == -1 || !scenario::resource(cx.gs, r).is_tradable() {
				return false;
			}
			if Player::route_workers_to(cx.gs, owner, tx, ty) != 0 {
				return false;
			}
			if w.path(cx, city_x, city_y, tx, ty, path_road, Some(&mut length)) <= 0 {
				return false;
			}
			if !City::has_resource(cx.gs, city, r) {
				length /= 2;
			}
			if length < best {
				bx = tx;
				by = ty;
				best = length;
			}
			false
		});
		if in_map(&cx.gs.scenario.map, bx, by) && w.may_road(cx.gs, city, true) {
			let (ux, uy) = unit_xy(cx.gs, u);
			if TradeNet::tile_connected(cx.gs, city, ux, uy)
				&& w.from_unit(cx, bx, by, path_route, None) > 0
			{
				let gs = &mut *cx.gs;
				let s = if w.job_tech(gs, job_railroad)
					&& w.job_resources(gs, job_railroad, city_x, city_y)
				{
					state_railroad_to
				} else {
					state_road_to
				};
				w.route(cx, -1, s, bx, by);
				return;
			}
			if w.from_unit(cx, city_x, city_y, path_go, None) > 0 {
				cx.gs.units[u].ai_city = city_id;
				w.go_to(cx, city_x, city_y);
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
			i32::from(gs.tiles[tile_at(gs, x, y)].connected_city[gs.units[u].owner as usize])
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
			if gs.tiles[tile_at(gs, ox, oy)].get_landmass() != home {
				continue;
			}
			if other == city || u32::from(gs.cities[other].owner) != gs.units[u].owner as u32 {
				continue;
			}
			if connected_city(gs, city) == connected_city(gs, other) {
				continue;
			}
			if Player::route_workers_to(cx.gs, owner, ox, oy) != 0 {
				continue;
			}
			if w.path(cx, city_x, city_y, ox, oy, path_road, Some(&mut length)) > 0 && length < best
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
				if gs.tiles[tile_at(gs, ox, oy)].get_landmass() != home {
					continue;
				}
				if other == city || u32::from(gs.cities[other].owner) == gs.units[u].owner as u32 {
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
				let ours = &gs.players[gs.units[u].owner as usize];
				if ours.at_war[theirs as usize] != 0 {
					continue;
				}
				if ours.contact[theirs as usize] & 0x20 != 0 {
					continue;
				}
				let a = find_city(gs, gs.players[theirs as usize].capital);
				let b = find_city(gs, ours.capital);
				if gs.trade_net.connected(gs, b, a, -1) {
					continue;
				}
				if Player::route_workers_to_city_on(cx.gs, owner, theirs, i32::from(home)) != 0 {
					continue;
				}
				if w.path(cx, city_x, city_y, ox, oy, path_route, Some(&mut length)) > 0
					&& length < best
				{
					best = length;
					target = Some(other);
				}
			}
		}
		if let Some(target) = target
			&& w.may_road(cx.gs, city, true)
		{
			let (tx, ty) = city_xy(cx.gs, target);
			let (ux, uy) = unit_xy(cx.gs, u);
			if TradeNet::tile_connected(cx.gs, city, ux, uy)
				&& w.from_unit(cx, tx, ty, path_route, None) > 0
			{
				let gs = &mut *cx.gs;
				let s = if w.job_tech(gs, job_railroad)
					&& w.job_resources(gs, job_railroad, city_x, city_y)
				{
					state_railroad_to
				} else {
					state_road_to
				};
				w.route(cx, -1, s, tx, ty);
				return;
			}
			if w.from_unit(cx, city_x, city_y, path_go, None) > 0 {
				cx.gs.units[u].ai_city = city_id;
				w.go_to(cx, city_x, city_y);
				return;
			}
		}

		// The best tile of another of its owner's cities with fewer than
		// three units of its own.
		best = 9999;
		bx = -1;
		by = -1;
		let mut target: Option<CityRef> = None;
		let mut i = 0;
		while i <= cx.gs.city_list.last {
			let other = find_city(cx.gs, i);
			i += 1;
			let Some(other) = other else {
				continue;
			};
			if u32::from(cx.gs.cities[other].owner) != cx.gs.units[u].owner as u32 {
				continue;
			}
			let (ox, oy) = city_xy(cx.gs, other);
			if cx.gs.tiles[tile_at(cx.gs, ox, oy)].get_landmass() != home {
				continue;
			}
			if other == city {
				continue;
			}
			if City::supported_units(cx.gs, other) >= 3 {
				continue;
			}
			let flag = terrain_flag(cx.gs, u);
			let n = City::best_worker_tile(cx, other, Some(u), flag);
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
				let t = &cx.gs.tiles[map.tile(cx.gs, index)];
				if t.city_area == -1 && t.has_pollution_or_craters(0) == 0 {
					let size = cx.gs.cities[other].population.size;
					let flag = terrain_flag(cx.gs, u);
					if size <= City::tiles_without_jobs(cx, other, flag) {
						continue;
					}
				}
			}
			if w.from_unit(cx, x, y, path_road, Some(&mut length)) <= 0 {
				continue;
			}
			let len = (City::supported_units(cx.gs, other) + 1) * length;
			length = len;
			if len < best {
				bx = x;
				by = y;
				best = len;
				target = Some(other);
			}
		}
		if let Some(target) = target {
			cx.gs.units[u].ai_city = cx.gs.cities[target].id;
			w.go_to(cx, bx, by);
			return;
		}

		// For an AI with more cities on the landmass, a road to a strategic
		// resource its city lacks.
		let on_landmass = |gs: &GameState| {
			landmass_count(
				&gs.players[gs.units[u].owner as usize].cities_on_landmass,
				i32::from(home),
			)
		};
		if !human(cx.gs, owner) && on_landmass(cx.gs) > 1 && City::reaches_capital(cx.gs, city) {
			best = 9999;
			bx = -1;
			by = -1;
			w.each_tile(cx, &mut |cx, x, y| {
				if cx.gs.tiles[tile_at(cx.gs, x, y)].get_features() & (1 << 17) != 0 {
					return false;
				}
				let tx = x & 0xffff;
				let ty = y & 0xffff;
				if Map::colony_blocked(cx.gs, tx, ty, cx.gs.units[u].owner) as u32 != 0 {
					return false;
				}
				let r = w.visible_resource(cx.gs, x, y);
				if r == -1
					|| !scenario::resource(cx.gs, r).is_strategic()
					|| City::has_resource(cx.gs, city, r)
				{
					return false;
				}
				if Player::route_workers_to(cx.gs, owner, tx, ty) != 0 {
					return false;
				}
				if w.path(cx, city_x, city_y, tx, ty, path_road, Some(&mut length)) > 0
					&& length < best
				{
					best = length;
					by = ty;
					bx = tx;
				}
				false
			});
			if in_map(&cx.gs.scenario.map, bx, by)
				&& ((w.job_tech(cx.gs, job_road)
					&& w.job_resources(cx.gs, job_road, city_x, city_y))
					|| Unit::can_build_railroad_at(cx.gs, u, city_x, city_y))
			{
				let (ux, uy) = unit_xy(cx.gs, u);
				if TradeNet::tile_connected(cx.gs, city, ux, uy)
					&& w.from_unit(cx, bx, by, path_route, None) > 0
				{
					w.route(cx, city_id, state_road_to_strategic, bx, by);
					return;
				}
				if w.from_unit(cx, city_x, city_y, path_go, None) > 0 {
					cx.gs.units[u].ai_city = city_id;
					w.go_to(cx, city_x, city_y);
					return;
				}
			}
		}

		// Its city's best tile again, where its owner has one city or the
		// city few units.
		if mine != 0
			&& (cx.gs.players[cx.gs.units[u].owner as usize].city_count == 1
				|| City::supported_units(cx.gs, city)
					< i32::from(cx.gs.units[u].ai_city == city_id) + 3)
		{
			let (nx, ny) = neighbour(&cx.gs.scenario.map, mine, city_x, city_y);
			let x = nx & 0xffff;
			let y = ny & 0xffff;
			if x < cx.gs.scenario.map.width && y < cx.gs.scenario.map.height {
				if w.at(cx.gs, x, y) {
					cx.gs.units[u].ai_city = city_id;
					w.escortee_none(cx);
					let (ux, uy) = unit_xy(cx.gs, u);
					let flag = terrain_flag(cx.gs, u);
					let s = City::instruct_worker(cx, city, ux, uy, flag, None);
					w.state(cx, s);
					return;
				}
				if w.from_unit(cx, x, y, path_go, None) > 0 {
					cx.gs.units[u].ai_city = city_id;
					w.go_to(cx, x, y);
					return;
				}
			}
		}

		// For an AI, a radar tower on the best defended tile of its
		// territory, the fewer of its radar towers near the better.
		if !human(cx.gs, owner) {
			let mut value = 0;
			best = 9999;
			bx = -1;
			by = -1;
			w.each_tile(cx, &mut |cx, x, y| {
				if !w.territory(cx.gs, x, y) {
					return false;
				}
				if cx.gs.tiles[tile_at(cx.gs, x, y)].has_building() != 0 {
					return false;
				}
				let o = cx.gs.units[u].owner;
				if (0..=31).contains(&o)
					&& cx.gs.tiles[tile_at(cx.gs, x, y)].radar_cover & bit(o) != 0
				{
					return false;
				}
				let tx = x & 0xffff;
				let ty = y & 0xffff;
				if !w.job_here(cx, job_radar_tower, tx, ty) {
					return false;
				}
				if !w.at(cx.gs, tx, ty) && Player::workers_at(cx.gs, owner, tx, ty) != 0 {
					return false;
				}
				let gs = &mut *cx.gs;
				let map = &gs.scenario.map;
				let t = &gs.tiles[tile_at(gs, x, y)];
				let mut defence = t.defence_bonus(gs) + 1000;
				if t.has_river() != 0 {
					defence = defence + gs.scenario.rules.river_defence_bonus;
				}
				for k in 1..9 {
					let (nx, ny) = neighbour(map, k, tx, ty);
					if in_map(map, nx, ny) && !w.territory(gs, nx, ny) {
						defence = defence + 100;
					}
				}
				let mut radars = 1;
				for k in 0..0x51 {
					let (nx, ny) = neighbour(map, k, tx, ty);
					if !in_map(map, nx, ny) {
						continue;
					}
					if gs.tiles[tile_at(gs, nx, ny)].has_radar(0) == 0 {
						continue;
					}
					if gs.tiles[tile_at(gs, nx, ny)].building_owner(gs) == gs.units[u].owner {
						radars = radars + if k < 0x31 { 4 } else { 1 };
					}
				}
				let v = checked_div(defence, radars, "Unit::ai_move_terraformer");
				if value > v {
					return false;
				}
				if w.at(cx.gs, tx, ty) {
					bx = tx;
					by = ty;
					return true;
				}
				if w.from_unit(cx, tx, ty, path_go, Some(&mut length)) > 0
					&& (value < v || length < best)
				{
					best = length;
					bx = tx;
					by = ty;
					value = v;
				}
				false
			});
			if in_map(&cx.gs.scenario.map, bx, by) {
				cx.gs.units[u].ai_city = -1;
				if w.at(cx.gs, bx, by) {
					w.escortee_none(cx);
					w.state(cx, job_state(job_radar_tower));
					return;
				}
				w.go_to(cx, bx, by);
				return;
			}
		}

		// For an AI with more cities on the landmass, a road to a tradable
		// resource, eight times nearer where its city lacks it.
		if !human(cx.gs, owner) && on_landmass(cx.gs) > 1 && City::reaches_capital(cx.gs, city) {
			best = 9999;
			bx = -1;
			by = -1;
			w.each_tile(cx, &mut |cx, x, y| {
				if cx.gs.tiles[tile_at(cx.gs, x, y)].get_features() & (1 << 17) != 0 {
					return false;
				}
				let tx = x & 0xffff;
				let ty = y & 0xffff;
				if Map::colony_blocked(cx.gs, tx, ty, cx.gs.units[u].owner) as u32 != 0 {
					return false;
				}
				let r = w.visible_resource(cx.gs, x, y);
				if r == -1 || !scenario::resource(cx.gs, r).is_tradable() {
					return false;
				}
				if Player::route_workers_to(cx.gs, owner, tx, ty) != 0 {
					return false;
				}
				if w.path(cx, city_x, city_y, tx, ty, path_road, Some(&mut length)) <= 0 {
					return false;
				}
				if !City::has_resource(cx.gs, city, r) {
					length /= 8;
				}
				if length < best {
					by = ty;
					bx = tx;
					best = length;
				}
				false
			});
			if in_map(&cx.gs.scenario.map, bx, by) && w.may_road(cx.gs, city, true) {
				let (ux, uy) = unit_xy(cx.gs, u);
				if TradeNet::tile_connected(cx.gs, city, ux, uy)
					&& w.from_unit(cx, bx, by, path_route, None) > 0
				{
					w.route(cx, city_id, state_road_to_strategic, bx, by);
					return;
				}
				if w.from_unit(cx, city_x, city_y, path_go, None) > 0 {
					cx.gs.units[u].ai_city = city_id;
					w.go_to(cx, city_x, city_y);
					return;
				}
			}
		}

		w.escortee_none(cx);
		w.state(cx, state_stay);
		if w.kept(cx) {
			cx.gs.units[u].ai_city = -1;
			return;
		}

		// A barricade [guess] on its land of feature 23 where units stand,
		// or a fortress, the nearest, less where workers are at work
		// already.
		let worker_actions = scenario::unit_type(cx.gs, cx.gs.units[u].r#type).actions[2];
		best = 9999;
		bx = -1;
		by = -1;
		w.each_tile(cx, &mut |cx, x, y| {
			if !w.territory(cx.gs, x, y) {
				return false;
			}
			if cx.gs.tiles[tile_at(cx.gs, x, y)].is_chokepoint() == 0 {
				return false;
			}
			let tx = x & 0xffff;
			let ty = y & 0xffff;
			if count_units_at(cx.gs, tx, ty, 3, 1, -1, -1) == 0 {
				return false;
			}
			if !w.at(cx.gs, tx, ty) && Player::workers_at(cx.gs, owner, tx, ty) >= 2 {
				return false;
			}
			if !w.job_here(cx, job_fortress, tx, ty)
				&& !(w.job_here(cx, job_barricade, tx, ty) && worker_actions & can_barricade != 0)
			{
				return false;
			}
			if w.at(cx.gs, tx, ty) {
				bx = tx;
				by = ty;
				return true;
			}
			if w.from_unit(cx, tx, ty, path_go, Some(&mut length)) > 0 {
				let len = (count_units_at(cx.gs, tx, ty, 2, 0xc, -1, -1) + 1) * (length + 1);
				length = len;
				if len < best {
					by = ty;
					bx = tx;
					best = len;
				}
			}
			false
		});
		if in_map(&cx.gs.scenario.map, bx, by) {
			cx.gs.units[u].ai_city = -1;
			w.escortee_none(cx);
			if !w.at(cx.gs, bx, by) {
				w.state(cx, state_goto);
				cx.gs.units[u].goto_y = by;
				cx.gs.units[u].goto_x = bx;
				return;
			}
			if w.job_here(cx, job_barricade, bx, by)
				&& scenario::unit_type(cx.gs, cx.gs.units[u].r#type).actions[2] & can_barricade != 0
			{
				w.state(cx, job_state(job_barricade));
			} else {
				w.state(cx, job_state(job_fortress));
			}
			return;
		}

		// A road or railroad on any tile of its territory, the nearest.
		best = 9999;
		bx = -1;
		by = -1;
		let mut last_x = 0;
		let mut last_y = 0;
		w.each_tile(cx, &mut |cx, x, y| {
			last_x = x;
			last_y = y;
			if !w.territory(cx.gs, x, y) {
				return false;
			}
			let tx = x & 0xffff;
			let ty = y & 0xffff;
			if !w.at(cx.gs, tx, ty) && Player::workers_at(cx.gs, owner, tx, ty) >= 2 {
				return false;
			}
			if !w.job_here(cx, job_road, tx, ty) && !w.job_here(cx, job_railroad, tx, ty) {
				return false;
			}
			if w.at(cx.gs, tx, ty) {
				bx = tx;
				by = ty;
				return true;
			}
			if w.from_unit(cx, tx, ty, path_go, Some(&mut length)) > 0 {
				let len = (count_units_at(cx.gs, tx, ty, 2, 0xc, -1, -1) + 1) * (length + 1);
				length = len;
				if len < best {
					by = ty;
					bx = tx;
					best = len;
				}
			}
			false
		});
		if in_map(&cx.gs.scenario.map, bx, by) {
			if w.at(cx.gs, bx, by) {
				let rail = w.job_here(cx, job_railroad, last_x & 0xffff, last_y & 0xffff);
				cx.gs.units[u].ai_city = -1;
				w.escortee_none(cx);
				w.state(
					cx,
					if rail {
						job_state(job_railroad)
					} else {
						job_state(job_road)
					},
				);
				return;
			}
			cx.gs.units[u].ai_city = -1;
			w.go_to(cx, bx, by);
			return;
		}

		// Home: an AI's joins its city, a person's stays; else it goes
		// there, or waits, and fortifies.
		if w.at(cx.gs, city_x, city_y) {
			if !human(cx.gs, owner) {
				if City::not_capped_or_starving(cx.gs, city) {
					Unit::join_city(cx, u, city);
					return;
				}
				Unit::disband(cx, u);
				return;
			}
			cx.gs.units[u].ai_city = -1;
		} else {
			if w.from_unit(cx, city_x, city_y, path_go, None) > 0 {
				cx.gs.units[u].ai_city = city_id;
				w.go_to(cx, city_x, city_y);
				return;
			}
			w.escortee_none(cx);
			w.state(cx, state_wait);
			if w.kept(cx) {
				cx.gs.units[u].ai_city = -1;
				return;
			}
			cx.gs.units[u].ai_city = -1;
		}
		w.escortee_none(cx);
		w.state(cx, state_fortify);
		Unit::skip_turn(cx.gs, u);
	}
}
