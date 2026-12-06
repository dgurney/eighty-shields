//! Territory (`territory`), the cities' claims on tiles and the borders'
//! hole-filling pass.
//!
//! The original keeps neighbor_offset's offsets in its frame and argument
//! slots, where they stay, with the calls below them; it looks the tiles up
//! through the map's vtable each time, and its culture totals at the first
//! player's (players + 0x183c) indexed by the owner, unchecked.

use crate::biq::unit_type::UnitType;
use crate::city::CityRef;
use crate::game::Order;
use crate::map::map::{city_at, neighbor_offset};
use crate::map::map_queries::nearest_city;
use crate::map::occupancy::holder_at;
use crate::map::{Map, Tile, TileRef, wrap_coord};
use crate::net::multiplayer::is_multiplayer;
use crate::player::Player;
use crate::replay::Replay;
use crate::state::{Cx, GameState, scenario};
use crate::territory::unclaimed;
use crate::tile::MapBuilding;
use crate::trade_net::{PathFlag, TradeNet};
use crate::unit::{Unit, find_unit};

civ3_base::literal!(claim_radii: [i32; 7] = [0, 4, 10, 20, 36, 52, 82]);

/// The terrain the pass leaves alone, and whose tiles only the cities' work
/// areas claim.
const ocean: i32 = 13;
/// The neighbours the pass looks at, in pairs facing each other:
/// neighbor_offset's south-west and north-east, and south-east and
/// north-west of the first ring.
const first_pair: [i32; 2] = [7, 3];
const second_pair: [i32; 2] = [1, 5];
/// The tiles claimant_at looks at, neighbor_offset's 0 to 8.
const around: i32 = 9;

const M32: u32 = 0xffff_ffff;

fn culture_total(gs: &GameState, player: u32) -> i32 {
	gs.players[player as usize].culture.total
}

/// Asked from `depth` below the entry esp, below the caller's kept locals.
fn features_of(t: &Tile) -> u32 {
	t.get_features()
}

/// The tile `n` around (x, y) by neighbor_offset, whose offsets go to dx and
/// dy below the calls' depth, wrapped (x first, as `y_first` is not).
#[derive(Clone, Copy)]
struct Place {
	x: i32,
	y: i32,
}

fn neighbor(
	map: &Map,
	dx: &mut i32,
	dy: &mut i32,
	n: i32,
	x: i32,
	y: i32,
	_y_first: bool,
) -> Place {
	neighbor_offset(n, dx, dy);
	let wraps = map.wrap_flags;
	Place {
		x: wrap_coord(*dx + x, map.width, wraps & Map::wraps_x != 0),
		y: wrap_coord(*dy + y, map.height, wraps & Map::wraps_y != 0),
	}
}

fn on_map(map: &Map, p: Place) -> bool {
	p.x >= 0 && p.x < map.width && p.y >= 0 && p.y < map.height
}

fn tile_xy(gs: &GameState, x: i32, y: i32) -> &Tile {
	&gs.tiles[gs.scenario.map.tile_xy(x, y)]
}

/// The cities' claims' reach by cultural level, the squared distance from
/// the city (culture_level, 1 to 6, indexes it unchecked), and the levels a
/// later claim's distance is held to.
const radius_levels: i32 = 6;
/// The 169 tiles the claims look at around a tile (neighbor_offset's 0 to
/// 0xa8), the 21 of a city's area that reach an ocean.
const claim_tiles: i32 = 0xa9;
const area_tiles: i32 = 0x15;
/// Who is the first player and the last the masks of players count.
const first_player: i32 = 1;
const players_end: i32 = 32;
/// The worker job whose tech an airfield's new owner needs to keep it.
const airfield_job: i32 = 9;
/// The replay's entry of a tile that changes hands.
const replay_territory: u8 = 6;
/// The terrains that bound where a unit may be moved to, sea and ocean,
/// with the techs' flags that let the units that sink there go there (and
/// for the sea the wonders' flag 1, the lighthouse's [likely]).
const sea: i32 = 12;
const safe_coast_tech: u32 = 0x2000;
const safe_sea_tech: u32 = 0x4000;
const safe_coast_wonder: u32 = 1;

fn radius(level: i32) -> i32 {
	claim_radii.get()[level as usize]
}

/// Whether a city's culture level is one the borders' radii hold: the
/// game's are 1 to 6.
pub fn has_radius(level: i32) -> bool {
	(0..claim_radii.get().len() as i32).contains(&level)
}

// The tile's index as tile_at's, of 16-bit x, and its place from an index:
// y the index over half the width, x twice the rest, odd on odd rows. These
// and the helpers below ask from `depth` below the entry esp, below the
// caller's kept locals.
fn tile_there(gs: &GameState, x: i32, y: i32) -> TileRef {
	gs.scenario.map.tile_at(gs, x, y)
}
fn landmass_there(gs: &GameState, x: i32, y: i32) -> i16 {
	gs.tiles[tile_there(gs, x, y)].get_landmass()
}
fn terrain_there(gs: &GameState, x: i32, y: i32) -> i32 {
	gs.tiles[tile_there(gs, x, y)].terrain_type()
}
fn water_there(gs: &GameState, x: i32, y: i32) -> bool {
	u32::from(gs.tiles[tile_there(gs, x, y)].is_water()) & 0xff != 0
}
fn tile_total(map: &Map) -> i32 {
	i32::from(map.tile_count)
}
fn territory_there(gs: &GameState, x: i32, y: i32) -> u8 {
	gs.tiles[tile_there(gs, x, y)].get_territory()
}

fn in_game(gs: &GameState, p: i32) -> bool {
	gs.game.player_bits & 1u32 << (gs.players[p as usize].id as u32 & 31) != 0
}

/// The players at war with `owner`, of those in the game.
fn at_war_with(gs: &GameState, owner: u32) -> u32 {
	let mut mask = 0;
	for i in first_player..players_end {
		if in_game(gs, i) && gs.players[i as usize].is_at_war_with(owner) {
			mask |= 1u32 << i;
		}
	}
	mask
}

/// Those at war with one of `a` and `b` and not the other.
fn war_differs(gs: &GameState, a: u32, b: u32) -> u32 {
	let mut mask = 0;
	for i in first_player..players_end {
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
		let t = &gs.tiles[tile_there(gs, x, y)];
		let r = t.resource;
		if r == -1 {
			continue;
		}
		let tech = scenario::resource(gs, r).required_tech;
		if Player::has_tech(gs, o as i32, tech) && t.resource != -1 {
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
		let t = &gs.tiles[tile_there(gs, x, y)];
		if old == 0 {
			if t.has_road(gs, 0) != 0 {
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
		if gs.tiles[tile_there(gs, x, y)].has_road(gs, 0) != 0 {
			if counts_for_resources(gs, x, y, &[old, now], claims) {
				self.resources = true;
			}
			self.roads |= war_differs(gs, old, now);
		} else if u32::from(gs.tiles[tile_there(gs, x, y)].is_water()) & 0xff != 0 {
			self.waters |= war_differs(gs, old, now);
		}
	}
}

impl Player {
	/// Moves visible non-army units out of other's territory, or despawns
	/// them if none fits. The cost of a place is the trade network's path to
	/// it (the map's distance times 100 without one), a quarter of
	/// nearest_city_distance more near one of the player's cities, and 100
	/// times that on another landmass. The cost is a local 0x2c below the
	/// entry esp, at the original's place, which the path's search fills and
	/// the calls after it stay below.
	pub fn bounce_trespassers(cx: &mut Cx<'_>, player: i32, other: i32) {
		let mut cost = 0;
		let mut i = 0;
		while i <= cx.gs.unit_list.last {
			let slot = i;
			i += 1;
			let gs = &*cx.gs;
			let Some(u) = find_unit(&gs.unit_list, slot) else {
				continue;
			};
			let id = gs.players[player as usize].id;
			if gs.units[u].owner != id {
				continue;
			}
			let (ux, uy) = (gs.units[u].x, gs.units[u].y);
			if u32::from(territory_there(gs, ux, uy)) != other as u32 {
				continue;
			}
			if !Unit::is_visible_to(gs, u, other, 0)
				|| gs.units[u].container != -1
				|| Unit::has_ability(gs, u, UnitType::hidden_nationality as i32)
			{
				continue;
			}
			let net = &mut cx.gs.trade_net;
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
				let s = gs.scenario.map.tile_coords(k, "bounce_trespassers");
				let owner = territory_there(gs, s.x, s.y);
				if owner != 0 && u32::from(owner) != id as u32 {
					continue;
				}
				let x = s.x & 0xffff;
				let y = s.y & 0xffff;
				let holder = holder_at(gs, x, y, -1, true);
				if holder != -1 && holder != id {
					continue;
				}
				let terrain = || terrain_there(gs, s.x, s.y);
				let rules = scenario::terrain(gs, terrain());
				if rules.impassable != 0 {
					continue;
				}
				if Unit::has_ability(gs, u, UnitType::wheeled as i32)
					&& rules.impassable_by_wheeled != 0
				{
					continue;
				}
				let unit_owner = gs.units[u].owner;
				if Unit::has_ability(gs, u, UnitType::sinks_at_sea as i32)
					&& !Player::knows_tech_with_flags(gs, unit_owner, safe_coast_tech)
					&& Player::count_wonders_with_flag(gs, unit_owner, safe_coast_wonder, None) == 0
					&& terrain() == sea
				{
					continue;
				}
				if Unit::has_ability(gs, u, UnitType::sinks_in_ocean as i32)
					&& !Player::knows_tech_with_flags(gs, unit_owner, safe_sea_tech)
					&& terrain() == ocean
				{
					continue;
				}
				let kind = scenario::unit_type(gs, gs.units[u].r#type).unit_class;
				if kind == UnitType::land {
					if water_there(gs, s.x, s.y) {
						continue;
					}
				} else if kind == UnitType::sea {
					if !water_there(gs, s.x, s.y) {
						continue;
					}
				} else if kind == UnitType::air && !gs.tiles[tile_there(gs, s.x, s.y)].has_city() {
					continue;
				}
				if TradeNet::set_unit_path(
					cx,
					ux,
					uy,
					x,
					y,
					None,
					0,
					PathFlag::keep_arrays,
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
				let there = i32::from(landmass_there(cx.gs, s.x, s.y));
				if nearest_city(cx.gs, x, y, id, there, M32 as i32, M32 as i32, None).is_some()
					|| nearest_city(cx.gs, x, y, id, M32 as i32, M32 as i32, M32 as i32, None)
						.is_some()
				{
					cost += cx.gs.nearest_city_distance / 4;
				}
				if landmass_there(cx.gs, s.x, s.y) != landmass {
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
				Unit::r#move(cx, u, best_x, best_y);
				Unit::set_state(cx, u, 0);
			} else if is_multiplayer(cx.gs) {
				let id = cx.gs.units[u].id;
				cx.ui.despawn(cx.gs, cx.es, id, 0, 0, 0, 0, 0);
			} else {
				Unit::despawn(cx, u, 0, false, false, false, false, false, false);
			}
		}
	}
}

impl Map {
	pub fn stronger_claim(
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
			Order::earlier => return a,
			Order::later => return b,
			Order::same => {}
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

	/// dx is kept in y's argument slot and dy in a local 4 below the entry
	/// esp.
	pub fn claimant_at(gs: &GameState, x: i32, y: i32) -> i32 {
		let map = &gs.scenario.map;
		let mut y_slot_storage = y;
		let mut best = city_at(gs, x, y);
		if best.is_none() {
			let mut dy_storage = 0;
			for n in 0..around {
				let p = neighbor(map, &mut y_slot_storage, &mut dy_storage, n, x, y, false);
				if !on_map(map, p) {
					continue;
				}
				let Some(city) = city_at(gs, p.x, p.y) else {
					continue;
				};
				best = if best.is_some() {
					Map::stronger_claim(gs, best, Some(city))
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
	/// settler's borders. The offsets are locals 0xc and 8 below the entry
	/// esp.
	pub fn hole_owner(gs: &GameState, x: i32, y: i32, index: i32, owner: i32) -> i32 {
		let map = &gs.scenario.map;
		let mut dy_storage = 0;
		let mut dx_storage = 0;
		let mut previewed = false;
		if index > 0 {
			let p = neighbor(map, &mut dx_storage, &mut dy_storage, index, x, y, true);
			let claimant = Map::claimant_at(gs, p.x, p.y);
			previewed = claimant == 0 || claimant == owner;
		}
		let t = tile_xy(gs, x, y);
		if t.terrain_type() == ocean {
			return 0;
		}
		if t.get_territory() != 0 && features_of(t) & unclaimed == 0 {
			return 0;
		}
		// A neighbour's territory, or none (false) off the map or marked.
		let mut side = |n: i32, v: &mut i32| {
			let p = neighbor(map, &mut dx_storage, &mut dy_storage, n, x, y, false);
			if !on_map(map, p) {
				return false;
			}
			let there = tile_xy(gs, p.x, p.y);
			if features_of(there) & unclaimed != 0 {
				return false;
			}
			*v = if previewed && index == n {
				owner
			} else {
				i32::from(there.get_territory())
			};
			true
		};
		let mut pair = |ns: &[i32; 2]| {
			let mut a = 0;
			let mut b = 0;
			let has_a = side(ns[0], &mut a);
			let has_b = side(ns[1], &mut b);
			if has_a && has_b && a == b { a } else { 0 }
		};
		let first = pair(&first_pair);
		let second = pair(&second_pair);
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

	/// The offsets are locals 0x10 and 0xc below the entry esp; the inner
	/// loop reuses them.
	pub fn give_tile(cx: &mut Cx<'_>, x: i32, y: i32, player: i32) {
		let mut dy_storage = 0;
		let mut dx_storage = 0;
		let old = tile_xy(cx.gs, x, y).get_territory();
		if u32::from(old) == player as u32 {
			return;
		}
		let t = cx.gs.scenario.map.tile_xy(x, y);
		cx.gs.tiles[t].set_territory(player as u8);
		Replay::add(cx.gs, replay_territory, player, x, y, None, old);
		// An old territory past the players, which only an edited save
		// gives, gave no one sight to take away, where the original reads
		// the player past the players.
		if old > 0 && u32::from(old) < Player::count {
			for n in 0..around {
				let map = &cx.gs.scenario.map;
				let p = neighbor(map, &mut dx_storage, &mut dy_storage, n, x, y, false);
				if !on_map(map, p) {
					continue;
				}
				let mut kept = false;
				let mut m = 0;
				while m < around && !kept {
					let q = neighbor(map, &mut dx_storage, &mut dy_storage, m, p.x, p.y, false);
					kept = on_map(map, q) && tile_xy(cx.gs, q.x, q.y).get_territory() == old;
					m += 1;
				}
				if !kept {
					Player::unsee_by_territory(cx, i32::from(old), p.x, p.y);
				}
			}
		}
		if player <= 0 {
			return;
		}
		for n in 0..around {
			let map = &cx.gs.scenario.map;
			let p = neighbor(map, &mut dx_storage, &mut dy_storage, n, x, y, false);
			if on_map(map, p) {
				Player::see_by_territory(cx, player, p.x, p.y);
			}
		}
		let building = |gs: &GameState| i32::from(tile_xy(gs, x, y).get_building());
		if tile_xy(cx.gs, x, y).has_colony()
			&& let Some(colony) = cx.gs.colony_list.object(building(cx.gs))
		{
			MapBuilding::remove_colony(cx, colony, true);
		}
		if tile_xy(cx.gs, x, y).has_camp(0) != 0 {
			Player::capture_camp(cx, player, x, y);
		}
		if tile_xy(cx.gs, x, y).has_goody_hut(0) != 0 {
			Player::take_goody_hut(cx, player, x, y, None);
		}
		let other_owner = |gs: &GameState| gs.tiles[tile_there(gs, x, y)].building_owner(gs);
		if tile_xy(cx.gs, x, y).has_airfield(0) != 0 && other_owner(cx.gs) != player {
			let was = other_owner(cx.gs) as u32;
			let nearest = nearest_city(
				cx.gs, x, y, was as i32, M32 as i32, M32 as i32, M32 as i32, None,
			);
			let mut i = 0;
			while i <= cx.gs.unit_list.last {
				let slot = i;
				i += 1;
				let Some(u) = find_unit(&cx.gs.unit_list, slot) else {
					continue;
				};
				if cx.gs.units[u].x != x || cx.gs.units[u].y != y {
					continue;
				}
				if scenario::unit_type(cx.gs, cx.gs.units[u].r#type).unit_class != UnitType::air {
					continue;
				}
				// The original traces "setTerritory" first, through a function
				// that returns at once (debug_trace).
				if let Some(nearest) = nearest {
					let (nx, ny) = (cx.gs.cities[nearest].x, cx.gs.cities[nearest].y);
					Unit::rebase(cx, u, i32::from(nx), i32::from(ny));
				} else {
					Unit::despawn(cx, u, 0, false, false, false, false, false, false);
				}
			}
			if let Some(airfield) = cx.gs.airbase_list.object(building(cx.gs)) {
				let tech =
					scenario::record(&cx.gs.scenario.worker_jobs, airfield_job).required_tech;
				if Player::has_tech(cx.gs, player, tech) {
					MapBuilding::transfer_airbase(cx, airfield, player);
				} else {
					MapBuilding::remove_airbase(cx, airfield, true);
				}
			}
		}
		if tile_xy(cx.gs, x, y).has_radar(0) != 0
			&& other_owner(cx.gs) != player
			&& cx.gs.tiles[tile_there(cx.gs, x, y)].has_radar(0) != 0
		{
			let id = i32::from(cx.gs.tiles[tile_there(cx.gs, x, y)].get_building());
			if let Some(tower) = cx.gs.radar_tower_list.object(id) {
				MapBuilding::remove_radar_tower(cx, tower);
			}
		}
		if tile_xy(cx.gs, x, y).has_outpost(0) != 0
			&& other_owner(cx.gs) != player
			&& cx.gs.tiles[tile_there(cx.gs, x, y)].has_outpost(0) != 0
		{
			let id = i32::from(cx.gs.tiles[tile_there(cx.gs, x, y)].get_building());
			if let Some(outpost) = cx.gs.outpost_list.object(id) {
				MapBuilding::remove_outpost(cx, outpost);
			}
		}
	}

	/// neighbor_offset's offsets are locals 0x28 and 0x24 below the entry
	/// esp. The masks: the players at war with a tile's new owner, or with
	/// one of the old and new owners but not the other, are told of a tile
	/// with a road (roads) and of a water tile without one (waters); `lost`
	/// has the players that lost a tile to another owner in the first two
	/// passes.
	pub fn recompute_borders(cx: &mut Cx<'_>) {
		let mut dy_storage = 0;
		let mut dx_storage = 0;
		let mut changes = Changes::default();
		let mut offset_squared = |n: i32| {
			neighbor_offset(n, &mut dx_storage, &mut dy_storage);
			let (ox, oy) = (dx_storage, dy_storage);
			(oy as u32 * oy as u32 + ox as u32 * ox as u32) as i32
		};

		// The claims: of the cities around each tile within their reach, the
		// first found, unless a later one's claim wins and it is no farther
		// than the reach of the smallest level that holds the first.
		for k in 0..tile_total(&cx.gs.scenario.map) {
			let gs = &*cx.gs;
			let map = &gs.scenario.map;
			let s = map.tile_coords(k, "recompute_borders");
			let ocean_tile = tile_xy(gs, s.x, s.y).terrain_type() == ocean;
			let x = s.x & 0xffff;
			let y = s.y & 0xffff;
			let mut best: Option<CityRef> = None;
			let mut best_n = 0;
			let (mut ndx, mut ndy) = (0, 0);
			for n in 0..claim_tiles {
				let p = neighbor(map, &mut ndx, &mut ndy, n, x, y, false);
				if !on_map(map, p) || (ocean_tile && n >= area_tiles) {
					continue;
				}
				let Some(city) = city_at(gs, p.x, p.y) else {
					continue;
				};
				if offset_squared(n) > radius(gs.cities[city].culture_level) {
					continue;
				}
				if best.is_none() {
					best_n = n;
					best = Some(city);
					continue;
				}
				if Map::stronger_claim(gs, best, Some(city)) == best {
					continue;
				}
				let mut level = radius_levels;
				let mut i = 0;
				while i < radius_levels && level == radius_levels {
					if offset_squared(best_n) <= radius(i) {
						level = i;
					}
					i += 1;
				}
				if offset_squared(n) > radius(level) {
					continue;
				}
				best_n = n;
				best = Some(city);
			}
			let Some(best) = best else {
				if territory_there(gs, s.x, s.y) != 0 {
					let t = tile_there(gs, s.x, s.y);
					Tile::set_flags(cx, t, 2, unclaimed, M32 as i32, M32 as i32);
				}
				continue;
			};
			let old = territory_there(gs, s.x, s.y);
			let owner = gs.cities[best].owner;
			Map::give_tile(cx, x, y, i32::from(owner));
			let owner = cx.gs.cities[best].owner;
			if old != 0 && old == owner {
				continue;
			}
			changes.changed_hands(cx.gs, s.x, s.y, u32::from(old), u32::from(owner), true);
		}

		// The holes: each tile without a territory or with the mark takes
		// the owner of its neighbours, again until no tile changes.
		let mut changed = true;
		while changed {
			changed = false;
			for k in 0..tile_total(&cx.gs.scenario.map) {
				let gs = &*cx.gs;
				let s = gs.scenario.map.tile_coords(k, "recompute_borders");
				let old = territory_there(gs, s.x, s.y);
				if old != 0 && features_of(&gs.tiles[tile_there(gs, s.x, s.y)]) & unclaimed == 0 {
					continue;
				}
				let x = s.x & 0xffff;
				let y = s.y & 0xffff;
				let now = Map::hole_owner(gs, x, y, 0, 0);
				if now == 0 {
					continue;
				}
				let t = tile_there(gs, s.x, s.y);
				Tile::clear_flags(cx, t, 2, unclaimed, M32 as i32, M32 as i32);
				if now != i32::from(old) {
					Map::give_tile(cx, x, y, now);
					changes.changed_hands(cx.gs, s.x, s.y, u32::from(old), now as u32, false);
				}
				changed = true;
			}
		}

		// The tiles still marked are no one's.
		for k in 0..tile_total(&cx.gs.scenario.map) {
			let gs = &*cx.gs;
			let s = gs.scenario.map.tile_coords(k, "recompute_borders");
			if features_of(&gs.tiles[tile_there(gs, s.x, s.y)]) & unclaimed == 0 {
				continue;
			}
			let old = territory_there(gs, s.x, s.y);
			let t = tile_there(gs, s.x, s.y);
			Tile::clear_flags(cx, t, 2, unclaimed, M32 as i32, M32 as i32);
			Map::give_tile(cx, s.x & 0xffff, s.y & 0xffff, 0);
			let gs = &*cx.gs;
			let old = u32::from(old);
			if gs.tiles[tile_there(gs, s.x, s.y)].has_road(gs, 0) != 0 {
				if counts_for_resources(gs, s.x, s.y, &[old], true) {
					changes.resources = true;
				}
				changes.roads |= at_war_with(gs, old);
			} else if u32::from(gs.tiles[tile_there(gs, s.x, s.y)].is_water()) & 0xff != 0 {
				changes.waters |= at_war_with(gs, old);
			}
		}

		for i in first_player..players_end {
			if !in_game(cx.gs, i) {
				continue;
			}
			let b = 1u32 << i;
			if changes.lost & b != 0 {
				Player::refresh_unit_sight(cx, i);
			}
			if changes.roads & b == 0 && changes.waters & b == 0 {
				continue;
			}
			TradeNet::recompute_player_connections(
				cx,
				i,
				changes.roads & b != 0,
				false,
				M32 as i32,
			);
			changes.resources = true;
		}
		if changes.resources {
			TradeNet::recompute_resources(cx, false);
		}
	}
}
