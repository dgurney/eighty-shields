//! Territory (`territory`), the cities' claims on tiles and the borders'
//! hole-filling pass.
//!
//! The original keeps neighbor_offset's offsets in its frame and argument
//! slots, where they stay, with the calls below them; it looks the tiles up
//! through the map's vtable each time, and its culture totals at the first
//! player's (players + 0x183c) indexed by the owner, unchecked.

use crate::biq::tech::Tech;
use crate::biq::unit_type::UnitPrototype;
use crate::city::CityRef;
use crate::game::Order;
use crate::map::map::{city_at, neighbor_offset};
use crate::map::map_queries::nearest_city;
use crate::map::occupancy::holder_at;
use crate::map::{Civ3World, Tile, TileRef, wrap_coord};
use crate::net::multiplayer::is_multiplayer;
use crate::path_manager::{PathFlag, PathManager};
use crate::player::Leader;
use crate::replay::ReplaySystem;
use crate::state::{Cx, GameState, scenario};
use crate::territory::UNCLAIMED;
use crate::tile::MapBuilding;
use crate::unit::{Unit, find_unit};

const CLAIM_RADII: [i32; 7] = [0, 4, 10, 20, 36, 52, 82];

/// The terrain the pass leaves alone, and whose tiles only the cities' work
/// areas claim.
const OCEAN: i32 = 13;
/// The neighbours the pass looks at, in pairs facing each other:
/// neighbor_offset's south-west and north-east, and south-east and
/// north-west of the first ring.
const FIRST_PAIR: [i32; 2] = [7, 3];
const SECOND_PAIR: [i32; 2] = [1, 5];
/// The tiles owned_by_adjacent_city looks at, neighbor_offset's 0 to 8.
const AROUND: i32 = 9;

const M32: u32 = 0xffff_ffff;

fn culture_total(gs: &GameState, player: u32) -> i32 {
	gs.players[player as usize].culture.total
}

/// Asked from `depth` below the entry esp, below the caller's kept locals.
fn features_of(tile: &Tile) -> u32 {
	tile.features()
}

/// The tile `n` around (x, y) by neighbor_offset, wrapped (x first, as
/// `y_first` is not).
#[derive(Clone, Copy)]
struct Place {
	x: i32,
	y: i32,
}

fn neighbor(map: &Civ3World, n: i32, x: i32, y: i32) -> Place {
	let (dx, dy) = neighbor_offset(n);
	let wraps = map.wrap_flags;
	Place {
		x: wrap_coord(dx + x, map.width, wraps & Civ3World::WRAPS_X != 0),
		y: wrap_coord(dy + y, map.height, wraps & Civ3World::WRAPS_Y != 0),
	}
}

fn on_map(map: &Civ3World, place: Place) -> bool {
	place.x >= 0 && place.x < map.width && place.y >= 0 && place.y < map.height
}

fn tile_xy(gs: &GameState, x: i32, y: i32) -> &Tile {
	&gs.tiles[gs.scenario.map.tile_xy(x, y)]
}

/// The cities' claims' reach by cultural level, the squared distance from
/// the city (culture_level, 1 to 6, indexes it unchecked), and the levels a
/// later claim's distance is held to.
const RADIUS_LEVELS: i32 = 6;
/// The 169 tiles the claims look at around a tile (neighbor_offset's 0 to
/// 0xa8), the 21 of a city's area that reach an ocean.
const CLAIM_TILES: i32 = 0xa9;
const AREA_TILES: i32 = 0x15;
/// Who is the first player and the last the masks of players count.
const FIRST_PLAYER: i32 = 1;
const PLAYERS_END: i32 = 32;
/// The worker job whose tech an airfield's new owner needs to keep it.
const AIRFIELD_JOB: i32 = 9;
/// The replay's entry of a tile that changes hands.
const REPLAY_TERRITORY: u8 = 6;
/// The terrains that bound where a unit may be moved to, sea and ocean,
/// with the techs' flags that let the units that sink there go there (and
/// for the sea the wonders' flag 1, the Great Lighthouse's).
const SEA: i32 = 12;
const SAFE_COAST_WONDER: u32 = 1;

fn radius(level: i32) -> i32 {
	CLAIM_RADII[level as usize]
}

/// Invert each offset from tile to city. Appending in offset order keeps
/// the order of competing claims, including across a wrapping edge. Only
/// cache where cities are, since the battle reads their current culture.
fn nearby_cities(gs: &GameState) -> Vec<Vec<u8>> {
	let map = &gs.scenario.map;
	let cities: Vec<_> = (0..tile_total(map))
		.filter(|&i| gs.tiles[map.tile_unchecked(i)].has_city())
		.map(|i| map.tile_coords(i, "recompute_borders"))
		.collect();
	let mut offsets = vec![Vec::new(); usize::from(map.tile_count)];
	for n in 0..CLAIM_TILES {
		let (dx, dy) = neighbor_offset(n);
		if dx * dx + dy * dy > radius(RADIUS_LEVELS) {
			continue;
		}
		for city in &cities {
			let x = map.wrap_x(city.x - dx);
			let y = map.wrap_y(city.y - dy);
			if map.in_bounds(x, y) {
				offsets[map.tile_index(x, y) as usize].push(n as u8);
			}
		}
	}
	offsets
}

// The tile's index as tile_at's, of 16-bit x, and its place from an index:
// y the index over half the width, x twice the rest, odd on odd rows. These
// and the helpers below ask from `depth` below the entry esp, below the
// caller's kept locals.
fn tile_there(gs: &GameState, x: i32, y: i32) -> TileRef {
	gs.scenario.map.tile_at(gs, x, y)
}
fn landmass_there(gs: &GameState, x: i32, y: i32) -> i16 {
	gs.tiles[tile_there(gs, x, y)].continent()
}
fn terrain_there(gs: &GameState, x: i32, y: i32) -> i32 {
	gs.tiles[tile_there(gs, x, y)].terrain_type()
}
fn water_there(gs: &GameState, x: i32, y: i32) -> bool {
	u32::from(gs.tiles[tile_there(gs, x, y)].is_water()) & 0xff != 0
}
fn tile_total(map: &Civ3World) -> i32 {
	i32::from(map.tile_count)
}
fn territory_there(gs: &GameState, x: i32, y: i32) -> u8 {
	gs.tiles[tile_there(gs, x, y)].territory()
}

fn in_game(gs: &GameState, player: i32) -> bool {
	gs.game.active_players & 1u32 << (gs.players[player as usize].id as u32 & 31) != 0
}

/// The players at war with `owner`, of those in the game.
fn at_war_with(gs: &GameState, owner: u32) -> u32 {
	let mut mask = 0;
	for i in FIRST_PLAYER..PLAYERS_END {
		if in_game(gs, i) && gs.players[i as usize].at_war[owner as i32 as usize] != 0 {
			mask |= 1u32 << i;
		}
	}
	mask
}

/// Those at war with one of `a` and `b` and not the other.
fn war_differs(gs: &GameState, a: u32, b: u32) -> u32 {
	let mut mask = 0;
	for i in FIRST_PLAYER..PLAYERS_END {
		if !in_game(gs, i) {
			continue;
		}
		let q = &gs.players[i as usize];
		let with_a = q.at_war[a as i32 as usize] != 0;
		let with_b = q.at_war[b as i32 as usize] != 0;
		if with_a != with_b {
			mask |= 1u32 << i;
		}
	}
	mask
}

/// Whether a road's tile that changes hands changes the resources a player
/// has: a city on it, unless `cities` is false, or a resource whose tech one
/// of the owners knows, asked in the order given, the resource read again
/// after each.
fn counts_for_resources(gs: &GameState, x: i32, y: i32, owners: &[u32], cities: bool) -> bool {
	if cities && gs.tiles[tile_there(gs, x, y)].has_city() {
		return true;
	}
	for &o in owners {
		let tile = &gs.tiles[tile_there(gs, x, y)];
		let r = tile.resource;
		if r == -1 {
			continue;
		}
		let tech = scenario::resource(gs, r).required_tech;
		if Leader::has_tech(gs, o as i32, tech) && tile.resource != -1 {
			return true;
		}
	}
	false
}

/// What recompute_borders learns of the tiles that change hands: whether
/// the resources change, the players told of a tile with a road (roads) and
/// of a water tile without one (waters), and those that lost a tile to
/// another owner in the first two passes.
#[derive(Default)]
struct Changes {
	resources: bool,
	roads: u32,
	waters: u32,
	lost: u32,
}

impl Changes {
	/// What changes for the players when (x, y) goes from `old` to `now`.
	/// The holes' pass doesn't ask whether a tile that had an owner holds a
	/// city (0x005d53de to 0x005d5457, where the claims' pass does at
	/// 0x005d4d2d).
	fn changed_hands(&mut self, gs: &GameState, x: i32, y: i32, old: u32, now: u32, claims: bool) {
		let tile = &gs.tiles[tile_there(gs, x, y)];
		if old == 0 {
			if tile.has_road(gs, 0) {
				if counts_for_resources(gs, x, y, &[now], true) {
					self.resources = true;
				}
				self.roads |= at_war_with(gs, now);
			} else if u32::from(gs.tiles[tile_there(gs, x, y)].is_water()) & 0xff != 0 {
				self.waters |= at_war_with(gs, now);
			}
			return;
		}
		self.lost |= 1u32 << (old & 31);
		if gs.tiles[tile_there(gs, x, y)].has_road(gs, 0) {
			if counts_for_resources(gs, x, y, &[old, now], claims) {
				self.resources = true;
			}
			self.roads |= war_differs(gs, old, now);
		} else if u32::from(gs.tiles[tile_there(gs, x, y)].is_water()) & 0xff != 0 {
			self.waters |= war_differs(gs, old, now);
		}
	}
}

impl Leader {
	/// Moves visible non-army units out of other's territory, or despawns
	/// them if none fits. The cost of a place is the trade network's path to
	/// it (the map's distance times 100 without one), a quarter of
	/// nearest_city_distance more near one of the player's cities, and 100
	/// times that on another landmass. The cost is a local 0x2c below the
	/// entry esp, at the original's place, which the path's search fills and
	/// the calls after it stay below.
	pub fn return_units_home_from(cx: &mut Cx<'_>, player: i32, other: i32) {
		let mut cost = 0;
		let mut i = 0;
		while i <= cx.gs.unit_list.last {
			let slot = i;
			i += 1;
			let gs = &*cx.gs;
			let Some(unit) = find_unit(&gs.unit_list, slot) else {
				continue;
			};
			let id = gs.players[player as usize].id;
			if gs.units[unit].owner != id {
				continue;
			}
			let (ux, uy) = (gs.units[unit].x, gs.units[unit].y);
			if u32::from(territory_there(gs, ux, uy)) != other as u32 {
				continue;
			}
			if !Unit::is_visible_to(gs, unit, other, 0)
				|| gs.units[unit].container != -1
				|| Unit::has_ability(gs, unit, UnitPrototype::HIDDEN_NATIONALITY as i32)
			{
				continue;
			}
			let net = &mut cx.gs.path_manager;
			net.key_x = -1;
			net.key_y = -1;
			net.key_unit = None;
			net.key_player = -1;
			net.key_flags = 0;
			let landmass = landmass_there(cx.gs, ux, uy);
			let mut best = 0x7fff_ffff;
			let mut best_x = -1;
			let mut best_y = -1;
			for k in 0..tile_total(&cx.gs.scenario.map) {
				let gs = &*cx.gs;
				let coords = gs.scenario.map.tile_coords(k, "return_units_home_from");
				let owner = territory_there(gs, coords.x, coords.y);
				if owner != 0 && u32::from(owner) != id as u32 {
					continue;
				}
				let x = coords.x & 0xffff;
				let y = coords.y & 0xffff;
				let holder = holder_at(gs, x, y, -1, true);
				if holder != -1 && holder != id {
					continue;
				}
				let terrain = || terrain_there(gs, coords.x, coords.y);
				let rules = scenario::terrain(gs, terrain());
				if rules.impassable != 0 {
					continue;
				}
				if Unit::has_ability(gs, unit, UnitPrototype::WHEELED as i32)
					&& rules.impassable_by_wheeled != 0
				{
					continue;
				}
				let unit_owner = gs.units[unit].owner;
				if Unit::has_ability(gs, unit, UnitPrototype::SINKS_AT_SEA as i32)
					&& !Leader::has_tech_flag(gs, unit_owner, Tech::SEA_TRADE)
					&& Leader::count_wonders_with_flag(gs, unit_owner, SAFE_COAST_WONDER, None) == 0
					&& terrain() == SEA
				{
					continue;
				}
				if Unit::has_ability(gs, unit, UnitPrototype::SINKS_IN_OCEAN as i32)
					&& !Leader::has_tech_flag(gs, unit_owner, Tech::OCEAN_TRADE)
					&& terrain() == OCEAN
				{
					continue;
				}
				let kind = scenario::unit_type(gs, gs.units[unit].r#type).unit_class;
				if kind == UnitPrototype::LAND {
					if water_there(gs, coords.x, coords.y) {
						continue;
					}
				} else if kind == UnitPrototype::SEA {
					if !water_there(gs, coords.x, coords.y) {
						continue;
					}
				} else if kind == UnitPrototype::AIR
					&& !gs.tiles[tile_there(gs, coords.x, coords.y)].has_city()
				{
					continue;
				}
				if PathManager::compute_path(
					cx,
					ux,
					uy,
					x,
					y,
					None,
					0,
					PathFlag::KEEP_ARRAYS,
					Some(&mut cost),
				) == 0
				{
					let map = &cx.gs.scenario.map;
					let ddx = map.distance_x(ux, x);
					let ax = if ddx < 0 { -ddx } else { ddx };
					let ddy = map.distance_y(uy, y);
					let ay = if ddy < 0 { -ddy } else { ddy };
					let larger = if ax > ay { ax } else { ay };
					let smaller = if ax < ay { ax } else { ay };
					cost = (larger - ((ax + ay) / 2 - smaller + 1) / 2) * 100;
				}
				let there = i32::from(landmass_there(cx.gs, coords.x, coords.y));
				if nearest_city(cx.gs, x, y, id, there, M32 as i32, M32 as i32, None).is_some()
					|| nearest_city(cx.gs, x, y, id, M32 as i32, M32 as i32, M32 as i32, None)
						.is_some()
				{
					cost += cx.gs.nearest_city_distance / 4;
				}
				if landmass_there(cx.gs, coords.x, coords.y) != landmass {
					cost *= 100;
				}
				if cost < best {
					best = cost;
					best_x = x;
					best_y = y;
				}
			}
			let map = &cx.gs.scenario.map;
			if best_x >= 0 && best_x < map.width && best_y >= 0 && best_y < map.height {
				Unit::r#move(cx, unit, best_x, best_y);
				Unit::set_orders(cx, unit, Unit::NO_ORDERS);
			} else if is_multiplayer(cx.gs) {
				let id = cx.gs.units[unit].id;
				cx.ui.send_kill_unit(cx.gs, cx.es, id, 0, 0, 0, 0, 0);
			} else {
				Unit::kill(cx, unit, 0, false, false, false, false, false, false);
			}
		}
	}
}

impl Civ3World {
	pub fn cultural_battle(
		gs: &GameState,
		a: Option<CityRef>,
		b: Option<CityRef>,
	) -> Option<CityRef> {
		let (Some(ca), Some(cb)) = (a, b) else {
			unreachable!("claims are compared between two cities");
		};
		let (owner_a, owner_b) = (gs.cities[ca].owner, gs.cities[cb].owner);
		let culture_a = gs.cities[ca].culture[usize::from(owner_a)];
		let culture_b = gs.cities[cb].culture[usize::from(owner_b)];
		if culture_b < culture_a {
			return a;
		}
		if culture_a != culture_b {
			return b;
		}
		match gs.cities[ca]
			.founded
			.compare_founding(&gs.cities[cb].founded)
		{
			Order::Earlier => return a,
			Order::Later => return b,
			Order::Same => {}
		}
		let total_a = culture_total(gs, u32::from(owner_a));
		let total_b = culture_total(gs, u32::from(owner_b));
		if total_b < total_a {
			return a;
		}
		if total_a == total_b && owner_a < owner_b {
			a
		} else {
			b
		}
	}

	pub fn owned_by_adjacent_city(gs: &GameState, x: i32, y: i32) -> i32 {
		let map = &gs.scenario.map;
		let mut best = city_at(gs, x, y);
		if best.is_none() {
			for n in 0..AROUND {
				let p = neighbor(map, n, x, y);
				if !on_map(map, p) {
					continue;
				}
				let Some(city) = city_at(gs, p.x, p.y) else {
					continue;
				};
				best = if best.is_some() {
					Civ3World::cultural_battle(gs, best, Some(city))
				} else {
					Some(city)
				};
			}
			if best.is_none() {
				return 0;
			}
		}
		best.map_or(0, |best| i32::from(gs.cities[best].owner))
	}

	/// The owner border hole-filling assigns; an index above 0 previews a
	/// settler's borders.
	pub fn calculate_fuzzy_territory(
		gs: &GameState,
		x: i32,
		y: i32,
		index: i32,
		owner: i32,
	) -> i32 {
		let map = &gs.scenario.map;
		let mut previewed = false;
		if index > 0 {
			let p = neighbor(map, index, x, y);
			let claimant = Civ3World::owned_by_adjacent_city(gs, p.x, p.y);
			previewed = claimant == 0 || claimant == owner;
		}
		let t = tile_xy(gs, x, y);
		if t.terrain_type() == OCEAN {
			return 0;
		}
		if t.territory() != 0 && features_of(t) & UNCLAIMED == 0 {
			return 0;
		}
		// A neighbour's territory, or none (false) off the map or marked.
		let side = |n: i32, v: &mut i32| {
			let p = neighbor(map, n, x, y);
			if !on_map(map, p) {
				return false;
			}
			let there = tile_xy(gs, p.x, p.y);
			if features_of(there) & UNCLAIMED != 0 {
				return false;
			}
			*v = if previewed && index == n {
				owner
			} else {
				i32::from(there.territory())
			};
			true
		};
		let pair = |ns: &[i32; 2]| {
			let mut a = 0;
			let mut b = 0;
			let has_a = side(ns[0], &mut a);
			let has_b = side(ns[1], &mut b);
			if has_a && has_b && a == b { a } else { 0 }
		};
		let first = pair(&FIRST_PAIR);
		let second = pair(&SECOND_PAIR);
		if first <= 0 {
			return if second > 0 { second } else { 0 };
		}
		if second > 0
			&& first != second
			&& culture_total(gs, first as u32) < culture_total(gs, second as u32)
		{
			return second;
		}
		first
	}

	pub fn set_territory(cx: &mut Cx<'_>, x: i32, y: i32, player: i32) {
		let old = tile_xy(cx.gs, x, y).territory();
		if u32::from(old) == player as u32 {
			return;
		}
		let t = cx.gs.scenario.map.tile_xy(x, y);
		cx.gs.tiles[t].set_territory(player as u8);
		ReplaySystem::log_replay_event(cx.gs, REPLAY_TERRITORY, player, x, y, None, old);
		if old > 0 {
			for n in 0..AROUND {
				let map = &cx.gs.scenario.map;
				let p = neighbor(map, n, x, y);
				if !on_map(map, p) {
					continue;
				}
				let mut kept = false;
				let mut m = 0;
				while m < AROUND && !kept {
					let q = neighbor(map, m, p.x, p.y);
					kept = on_map(map, q) && tile_xy(cx.gs, q.x, q.y).territory() == old;
					m += 1;
				}
				if !kept {
					Leader::unsee_by_territory(cx, i32::from(old), p.x, p.y);
				}
			}
		}
		if player <= 0 {
			return;
		}
		for n in 0..AROUND {
			let map = &cx.gs.scenario.map;
			let p = neighbor(map, n, x, y);
			if on_map(map, p) {
				Leader::see_by_territory(cx, player, p.x, p.y);
			}
		}
		let building = |gs: &GameState| i32::from(tile_xy(gs, x, y).satellite_index());
		if tile_xy(cx.gs, x, y).has_colony()
			&& let Some(colony) = cx.gs.colony_list.object(building(cx.gs))
		{
			MapBuilding::remove_colony(cx, colony, true);
		}
		if tile_xy(cx.gs, x, y).has_barbarian_camp(0) {
			Leader::capture_barbarian_camp(cx, player, x, y);
		}
		if tile_xy(cx.gs, x, y).has_goody_hut(0) {
			Leader::goody_hut(cx, player, x, y, None);
		}
		let other_owner = |gs: &GameState| gs.tiles[tile_there(gs, x, y)].satellite_owner(gs);
		if tile_xy(cx.gs, x, y).has_airfield(0) && other_owner(cx.gs) != player {
			let was = other_owner(cx.gs) as u32;
			let nearest = nearest_city(
				cx.gs, x, y, was as i32, M32 as i32, M32 as i32, M32 as i32, None,
			);
			let mut i = 0;
			while i <= cx.gs.unit_list.last {
				let slot = i;
				i += 1;
				let Some(unit) = find_unit(&cx.gs.unit_list, slot) else {
					continue;
				};
				if cx.gs.units[unit].x != x || cx.gs.units[unit].y != y {
					continue;
				}
				if scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).unit_class
					!= UnitPrototype::AIR
				{
					continue;
				}
				// The original traces "setTerritory" first, through a function
				// that returns at once (debug_trace).
				if let Some(nearest) = nearest {
					let (nx, ny) = (cx.gs.cities[nearest].x, cx.gs.cities[nearest].y);
					Unit::rebase(cx, unit, i32::from(nx), i32::from(ny));
				} else {
					Unit::kill(cx, unit, 0, false, false, false, false, false, false);
				}
			}
			if let Some(airfield) = cx.gs.airbase_list.object(building(cx.gs)) {
				let tech = scenario::record(cx.gs.scenario.worker_jobs.as_deref(), AIRFIELD_JOB)
					.required_tech;
				if Leader::has_tech(cx.gs, player, tech) {
					MapBuilding::transfer_airbase(cx, airfield, player);
				} else {
					MapBuilding::remove_airbase(cx, airfield, true);
				}
			}
		}
		if tile_xy(cx.gs, x, y).has_radar(0)
			&& other_owner(cx.gs) != player
			&& cx.gs.tiles[tile_there(cx.gs, x, y)].has_radar(0)
		{
			let id = i32::from(cx.gs.tiles[tile_there(cx.gs, x, y)].satellite_index());
			if let Some(tower) = cx.gs.radar_tower_list.object(id) {
				MapBuilding::remove_radar_tower(cx, tower);
			}
		}
		if tile_xy(cx.gs, x, y).has_outpost(0)
			&& other_owner(cx.gs) != player
			&& cx.gs.tiles[tile_there(cx.gs, x, y)].has_outpost(0)
		{
			let id = i32::from(cx.gs.tiles[tile_there(cx.gs, x, y)].satellite_index());
			if let Some(outpost) = cx.gs.outpost_list.object(id) {
				MapBuilding::remove_outpost(cx, outpost);
			}
		}
	}

	/// The masks: the players at war with a tile's new owner, or with
	/// one of the old and new owners but not the other, are told of a tile
	/// with a road (roads) and of a water tile without one (waters); `lost`
	/// has the players that lost a tile to another owner in the first two
	/// passes.
	pub fn do_city_territory(cx: &mut Cx<'_>) {
		let mut changes = Changes::default();

		// The claims: of the cities around each tile within their reach, the
		// first found, unless a later one's claim wins and it is no farther
		// than the reach of the smallest level that holds the first.
		let mut nearby = nearby_cities(cx.gs);
		for k in 0..tile_total(&cx.gs.scenario.map) {
			let gs = &*cx.gs;
			let map = &gs.scenario.map;
			let coords = map.tile_coords(k, "recompute_borders");
			let ocean_tile = tile_xy(gs, coords.x, coords.y).terrain_type() == OCEAN;
			let x = coords.x & 0xffff;
			let y = coords.y & 0xffff;
			let mut best: Option<CityRef> = None;
			let mut reach = radius(RADIUS_LEVELS);
			let count = if ocean_tile { AREA_TILES } else { CLAIM_TILES };
			for &offset in &nearby[k as usize] {
				let n = i32::from(offset);
				if n >= count {
					break;
				}
				let (dx, dy) = neighbor_offset(n);
				let distance = dx * dx + dy * dy;
				if distance > reach {
					continue;
				}
				let Some(city) = city_at(gs, map.wrap_x(x + dx), map.wrap_y(y + dy)) else {
					continue;
				};
				if distance > radius(gs.cities[city].culture_level) {
					continue;
				}
				if best.is_some() && Civ3World::cultural_battle(gs, best, Some(city)) == best {
					continue;
				}
				best = Some(city);
				reach = *CLAIM_RADII.iter().find(|&&r| r >= distance).unwrap();
			}
			let Some(best) = best else {
				if territory_there(gs, coords.x, coords.y) != 0 {
					let t = tile_there(gs, coords.x, coords.y);
					Tile::set_flags(cx, t, 2, UNCLAIMED, M32 as i32, M32 as i32);
				}
				continue;
			};
			let old = territory_there(gs, coords.x, coords.y);
			let owner = gs.cities[best].owner;
			let cities = gs.game.city_count;
			Civ3World::set_territory(cx, x, y, i32::from(owner));
			// Claiming a goody hut can found a city mid-pass.
			if cities != cx.gs.game.city_count {
				nearby = nearby_cities(cx.gs);
			}
			let owner = cx.gs.cities[best].owner;
			if old != 0 && old == owner {
				continue;
			}
			changes.changed_hands(
				cx.gs,
				coords.x,
				coords.y,
				u32::from(old),
				u32::from(owner),
				true,
			);
		}

		// The holes: each tile without a territory or with the mark takes
		// the owner of its neighbours, again until no tile changes.
		let mut changed = true;
		while changed {
			changed = false;
			for k in 0..tile_total(&cx.gs.scenario.map) {
				let gs = &*cx.gs;
				let coords = gs.scenario.map.tile_coords(k, "recompute_borders");
				let old = territory_there(gs, coords.x, coords.y);
				if old != 0
					&& features_of(&gs.tiles[tile_there(gs, coords.x, coords.y)]) & UNCLAIMED == 0
				{
					continue;
				}
				let x = coords.x & 0xffff;
				let y = coords.y & 0xffff;
				let now = Civ3World::calculate_fuzzy_territory(gs, x, y, 0, 0);
				if now == 0 {
					continue;
				}
				let t = tile_there(gs, coords.x, coords.y);
				Tile::clear_flags(cx, t, 2, UNCLAIMED, M32 as i32, M32 as i32);
				if now != i32::from(old) {
					Civ3World::set_territory(cx, x, y, now);
					changes.changed_hands(
						cx.gs,
						coords.x,
						coords.y,
						u32::from(old),
						now as u32,
						false,
					);
				}
				changed = true;
			}
		}

		// The tiles still marked are no one's.
		for k in 0..tile_total(&cx.gs.scenario.map) {
			let gs = &*cx.gs;
			let coords = gs.scenario.map.tile_coords(k, "recompute_borders");
			if features_of(&gs.tiles[tile_there(gs, coords.x, coords.y)]) & UNCLAIMED == 0 {
				continue;
			}
			let old = territory_there(gs, coords.x, coords.y);
			let t = tile_there(gs, coords.x, coords.y);
			Tile::clear_flags(cx, t, 2, UNCLAIMED, M32 as i32, M32 as i32);
			Civ3World::set_territory(cx, coords.x & 0xffff, coords.y & 0xffff, 0);
			let gs = &*cx.gs;
			let old = u32::from(old);
			if gs.tiles[tile_there(gs, coords.x, coords.y)].has_road(gs, 0) {
				if counts_for_resources(gs, coords.x, coords.y, &[old], true) {
					changes.resources = true;
				}
				changes.roads |= at_war_with(gs, old);
			} else if u32::from(gs.tiles[tile_there(gs, coords.x, coords.y)].is_water()) & 0xff != 0
			{
				changes.waters |= at_war_with(gs, old);
			}
		}

		for i in FIRST_PLAYER..PLAYERS_END {
			if !in_game(cx.gs, i) {
				continue;
			}
			let b = 1u32 << i;
			if changes.lost & b != 0 {
				Leader::spot_all_units(cx, i);
			}
			if changes.roads & b == 0 && changes.waters & b == 0 {
				continue;
			}
			PathManager::compute_city_net(cx, i, changes.roads & b != 0, false, M32 as i32);
			changes.resources = true;
		}
		if changes.resources {
			PathManager::recompute_all_trade(cx, false);
		}
	}
}

#[cfg(test)]
mod tests {
	use civ3_engine::state::EngineState;

	use super::*;

	#[test]
	fn city_offsets_match_the_order_of_the_full_border_scan() {
		let mut es = Box::new(EngineState::new());
		let mut gs = GameState::new(&mut es);
		let map = &mut gs.scenario.map;
		map.width = 20;
		map.height = 16;
		map.tile_count = 160;
		map.tiles = Some(
			(0..160)
				.map(|i| {
					gs.tiles.insert(Tile {
						city_index: if [0, 9, 62, 84, 150, 159].contains(&i) {
							i
						} else {
							-1
						},
						..Tile::default()
					})
				})
				.collect(),
		);
		let (east, north) = (Civ3World::WRAPS_X, Civ3World::WRAPS_Y);
		for flags in [0, east, north, east | north] {
			gs.scenario.map.wrap_flags = flags;
			let map = &gs.scenario.map;
			for (i, offsets) in nearby_cities(&gs).iter().enumerate() {
				let tile = map.tile_coords(i as i32, "test");
				let expected: Vec<_> = (0..CLAIM_TILES)
					.filter(|&n| {
						let (dx, dy) = neighbor_offset(n);
						let x = map.wrap_x(tile.x + dx);
						let y = map.wrap_y(tile.y + dy);
						dx * dx + dy * dy <= radius(RADIUS_LEVELS)
							&& map.in_bounds(x, y)
							&& gs.tiles[map.tile_xy(x, y)].has_city()
					})
					.map(|n| n as u8)
					.collect();
				assert_eq!(offsets, &expected, "tile {tile:?}, wraps {flags}");
			}
		}
	}
}
