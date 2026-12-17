//! The map's queries of the tiles around a place: the direction of an
//! offset, fresh water, rivers, lakes and seas near a tile, a colony's site,
//! another player's territory, the largest sea beside a tile and the
//! direction toward one; and the queries of what holds a place: the nearest
//! city, the owner of the military units on a tile, whether a tile is
//! defended, and a river's defence bonus.
//!
//! Most search the 8 neighbours (neighbor_offset's 1 to 8) or a ring of them,
//! each wrapped once where the map wraps and skipped off the map.

use civ3_base::x86::wrapping_abs;

use crate::biq::resource::Resource;
use crate::biq::terrain::TerrainInfo;
use crate::biq::unit_type::UnitPrototype;
use crate::city::{City, CityRef};
use crate::map::map::{direction_of_offset, neighbor_offset};
use crate::map::occupancy::occupier_at;
use crate::map::{Civ3World, TileRef};
use crate::map_queries::{LAKE_TILES, colony_block};
use crate::net::multiplayer::is_multiplayer;
use crate::player::Leader;
use crate::state::{GameState, find_unit, player, scenario};
use crate::unit::{Unit, UnitRef};

#[derive(Clone, Copy, Default)]
struct Place {
	x: i32,
	y: i32,
}

/// The n-th neighbour's offset.
fn offset_of(n: i32) -> Place {
	let (dx, dy) = neighbor_offset(n);
	Place { x: dx, y: dy }
}

/// A coordinate wrapped once, where the map wraps that way.
fn wrap_once(wraps: bool, size: i32, v: i32) -> i32 {
	if !wraps {
		return v;
	}
	if v < 0 {
		size + v
	} else if v >= size {
		v - size
	} else {
		v
	}
}

/// (x, y) plus the offset, wrapped.
fn wrapped(map: &Civ3World, x: i32, y: i32, d: Place) -> Place {
	let wraps = map.wrap_flags;
	Place {
		x: wrap_once(wraps & Civ3World::WRAPS_X != 0, map.width, x + d.x),
		y: wrap_once(wraps & Civ3World::WRAPS_Y != 0, map.height, y + d.y),
	}
}

fn on(map: &Civ3World, q: Place) -> bool {
	q.x >= 0 && q.x < map.width && q.y >= 0 && q.y < map.height
}

/// The same, false off the map.
fn neighbor(map: &Civ3World, x: i32, y: i32, d: Place, out: &mut Place) -> bool {
	*out = wrapped(map, x, y, d);
	on(map, *out)
}

fn landmass_of(gs: &GameState, t: TileRef) -> i32 {
	i32::from(gs.tiles[t].continent())
}

fn is_water(gs: &GameState, t: TileRef) -> bool {
	gs.tiles[t].is_water()
}

fn tile_xy(gs: &GameState, x: i32, y: i32) -> TileRef {
	gs.scenario.map.tile_xy(x, y)
}

/// The game's map's tile at (x, y) by tile_at's index: through map_tile, or
/// its inlined lookup, which give the same (the dummy tile out of the
/// tiles).
fn game_tile(gs: &GameState, x: i32, y: i32) -> TileRef {
	let map = &gs.scenario.map;
	let index = ((map.width >> 1) as u32 * y as u32 + ((x as u32 & 0xffff) >> 1)) & 0xffff;
	map.tile(gs, index as i32)
}

fn tile_count_of(gs: &GameState, landmass: i32) -> i32 {
	gs.continents[gs.scenario.map.continent(landmass)].tile_count
}

/// A search of the first `count` tiles around (x, y), from the tile itself,
/// for one on the map that passes `test`.
fn any_within(gs: &GameState, x: i32, y: i32, count: i32, test: impl Fn(TileRef) -> bool) -> bool {
	let map = &gs.scenario.map;
	for n in 0..count {
		let mut q = Place::default();
		if neighbor(map, x, y, offset_of(n), &mut q) && test(tile_xy(gs, q.x, q.y)) {
			return true;
		}
	}
	false
}

// The slope that parts a direction from its diagonals (0.41421, about tan
// 22.5 degrees).
const DIRECTION_OCTANT: f64 = 0.41421;

/// The direction of (dx, dy2 / 2) where both are positive: east-ish (2), its
/// diagonal (3) or south-ish (4) for dx and dy2 = 2 dy.
fn octant_of(dx: i32, dy2: i32, steep: i32, flat: i32, diagonal: i32) -> i32 {
	let octant = DIRECTION_OCTANT;
	if f64::from(dy2) * octant > f64::from(dx) {
		return steep;
	}
	if octant * f64::from(dx) > f64::from(dy2) {
		flat
	} else {
		diagonal
	}
}

/// The shorter way round of an offset on a map `size` across.
fn around(d: i32, size: i32) -> i32 {
	if d > size / 2 {
		return d - size;
	}
	if d < -(size / 2) {
		return d + size;
	}
	d
}

impl Civ3World {
	/// What keeps a colony off the tile. The resource's GOOD record and the
	/// terrain's TERR record are looked up through the map's lookup.
	pub fn colony_block(gs: &GameState, tile: TileRef, colonies: bool) -> i32 {
		let t = &gs.tiles[tile];
		let resource = t.resource();
		let mut good_at = None;
		Civ3World::query_scenario_data(gs, Resource::TAG, resource, Some(&mut good_at));
		let tradable = good_at.is_some_and(|good| scenario::resource(gs, good).is_tradable());
		if !tradable {
			return colony_block::COLONY_NO_RESOURCE;
		}
		if t.has_city() {
			return colony_block::COLONY_TAKEN;
		}
		if colonies && t.has_colony() {
			return colony_block::COLONY_TAKEN;
		}
		if t.has_barbarian_camp(0) {
			return colony_block::COLONY_TAKEN;
		}
		let r#type = t.terrain_type();
		let mut terrain_at = None;
		Civ3World::query_scenario_data(gs, TerrainInfo::TAG, r#type, Some(&mut terrain_at));
		let terrain = terrain_at.expect("a TERR record of a tile's terrain");
		if scenario::terrain(gs, terrain).allow_colonies != 0 {
			return colony_block::COLONY_OK;
		}
		if t.is_water() {
			colony_block::COLONY_WATER
		} else {
			colony_block::COLONY_TERRAIN
		}
	}

	/// Fresh water at or near (x, y): a lake among the 9, or a river there.
	pub fn on_lake_or_river(gs: &GameState, x: i32, y: i32) -> bool {
		Civ3World::is_lake_in_radius(gs, x, y, 9) || gs.tiles[tile_xy(gs, x, y)].has_river()
	}

	/// A lake among the first `count` tiles around (x, y): water of a
	/// landmass of 20 tiles or fewer.
	pub fn is_lake_in_radius(gs: &GameState, x: i32, y: i32, count: i32) -> bool {
		let map = &gs.scenario.map;
		for n in 0..count {
			let mut q = Place::default();
			if !neighbor(map, x, y, offset_of(n), &mut q) || !is_water(gs, tile_xy(gs, q.x, q.y)) {
				continue;
			}
			if tile_count_of(gs, landmass_of(gs, tile_xy(gs, q.x, q.y))) <= LAKE_TILES {
				return true;
			}
		}
		false
	}

	/// The site check of the tile at (x, y) (slot 0x68).
	pub fn colony_block_at(gs: &GameState, x: i32, y: i32, colonies: u32) -> i32 {
		let t = tile_xy(gs, x, y);
		Civ3World::colony_block(gs, t, colonies != 0)
	}

	/// What colony_block_at says, but for a site it allows: none for a
	/// resource the player cannot see or trade, and another player's
	/// territory's at x of (x, y).
	pub fn colony_blocked(gs: &GameState, x: i32, y: i32, player: i32) -> i32 {
		let site = Civ3World::colony_block_at(gs, x, y, 1);
		if site != 0 {
			return site;
		}
		let t = &gs.tiles[game_tile(gs, x, y)];
		if t.resource == -1 {
			return colony_block::COLONY_NO_RESOURCE;
		}
		if !Leader::has_tech(gs, player, scenario::resource(gs, t.resource).required_tech) {
			return colony_block::COLONY_NO_RESOURCE;
		}
		if t.resource == -1 {
			return colony_block::COLONY_NO_RESOURCE;
		}
		if !scenario::resource(gs, t.resource).is_tradable() {
			return colony_block::COLONY_NO_RESOURCE;
		}
		if gs.tiles[tile_xy(gs, x, y)].territory() != 0 {
			return colony_block::COLONY_TERRITORY;
		}
		site
	}

	/// Of the sea beside (x, y), the largest by its tiles, the first of
	/// equals, or -1.
	pub fn largest_adjacent_sea(gs: &GameState, x: i32, y: i32) -> i32 {
		let map = &gs.scenario.map;
		let mut best = -1;
		for n in 1..9 {
			let mut q = Place::default();
			if !neighbor(map, x, y, offset_of(n), &mut q) || !is_water(gs, tile_xy(gs, q.x, q.y)) {
				continue;
			}
			let sea = landmass_of(gs, tile_xy(gs, q.x, q.y));
			if sea == best {
				continue;
			}
			if best == -1 {
				best = sea;
				continue;
			}
			if tile_count_of(gs, sea) > tile_count_of(gs, best) {
				best = sea;
			}
		}
		best
	}

	/// Fresh water there, or irrigation beside it, or with `through_cities` a
	/// city beside it with fresh water near it (asked without cities).
	pub fn adjacent_to_fresh_water(gs: &GameState, x: i32, y: i32, through_cities: bool) -> bool {
		if Civ3World::on_lake_or_river(gs, x, y) {
			return true;
		}
		for n in 1..9 {
			let mut q = Place::default();
			if !neighbor(&gs.scenario.map, x, y, offset_of(n), &mut q) {
				continue;
			}
			let t = &gs.tiles[tile_xy(gs, q.x, q.y)];
			if t.has_irrigation(0) {
				return true;
			}
			if through_cities
				&& t.has_city()
				&& Civ3World::adjacent_to_fresh_water(gs, q.x, q.y, false)
			{
				return true;
			}
		}
		false
	}

	pub fn is_river_in_radius(gs: &GameState, x: i32, y: i32, count: i32) -> bool {
		any_within(gs, x, y, count, |t| gs.tiles[t].has_river())
	}

	/// Of the sea tiles beside (x, y), a land tile (none for a sea tile), that
	/// no other player than `player` occupies, where it is not -1: whether one
	/// is there, and in `out_direction` the direction of the first of the
	/// largest sea, in `out_landmass` the largest sea. The original reads the
	/// sea's place again from the direction it found, by the game's map.
	pub fn sea_direction(
		gs: &GameState,
		x: i32,
		y: i32,
		player: i32,
		mut out_direction: Option<&mut i32>,
		mut out_landmass: Option<&mut i32>,
	) -> bool {
		if let Some(direction) = out_direction.as_deref_mut() {
			*direction = 0;
		}
		if let Some(landmass) = out_landmass.as_deref_mut() {
			*landmass = -1;
		}
		let map = &gs.scenario.map;
		if is_water(gs, tile_xy(gs, x, y)) {
			return false;
		}
		let mut found = false;
		for n in 1..9 {
			let mut q = Place::default();
			if !neighbor(map, x, y, offset_of(n), &mut q) || !is_water(gs, tile_xy(gs, q.x, q.y)) {
				continue;
			}
			found = true;
			if player != -1 {
				let holder = occupier_at(gs, q.x, q.y, -1, true);
				if holder != -1 && holder != player {
					continue;
				}
			}
			if let Some(direction) = out_direction.as_deref_mut() {
				let best = *direction;
				if best == 0 {
					*direction = n;
				} else {
					let d = offset_of(best);
					let here = tile_count_of(gs, landmass_of(gs, game_tile(gs, q.x, q.y)));
					let wraps = map.wrap_flags;
					let by = wrap_once(wraps & Civ3World::WRAPS_Y != 0, map.height, d.y + y);
					let bx = wrap_once(wraps & Civ3World::WRAPS_X != 0, map.width, d.x + x);
					if here > tile_count_of(gs, landmass_of(gs, game_tile(gs, bx, by))) {
						*direction = n;
					}
				}
			}
			if let Some(landmass) = out_landmass.as_deref_mut() {
				let best = *landmass;
				if best == -1 {
					*landmass = landmass_of(gs, game_tile(gs, q.x, q.y));
				} else {
					let tiles = tile_count_of(gs, landmass_of(gs, game_tile(gs, q.x, q.y)));
					if tiles > tile_count_of(gs, best) {
						*landmass = landmass_of(gs, game_tile(gs, q.x, q.y));
					}
				}
			}
		}
		found
	}

	/// The tile and its 8 neighbours, by the game's map's size and tiles (the
	/// lookup inlined, which gives the dummy tile out of the tiles).
	pub fn on_or_adjacent_to_territory(gs: &GameState, x: i32, y: i32, player: i32) -> bool {
		let map = &gs.scenario.map;
		let game_map = &gs.scenario.map;
		for n in 0..9 {
			let q = wrapped(map, x, y, offset_of(n));
			if !on(game_map, q) {
				continue;
			}
			let index =
				((game_map.width >> 1) as u32 * q.y as u32 + ((q.x as u32 & 0xffff) >> 1)) & 0xffff;
			if u32::from(gs.tiles[game_map.tile(gs, index as i32)].territory()) == player as u32 {
				return true;
			}
		}
		false
	}

	pub fn is_water_in_radius(gs: &GameState, x: i32, y: i32, count: i32) -> bool {
		any_within(gs, x, y, count, |t| gs.tiles[t].is_water())
	}
}

/// An offset of x taken the shorter way round on a map that wraps east to
/// west, and of y on one that wraps north to south; then by the octant of
/// (dx, 2 dy), of which the tiles' diamond makes y count twice, the
/// direction (neighbor_offset's 1 to 8): north-east 1, east 2, south-east 3,
/// south 4, south-west 5, west 6, north-west 7, north 8.
pub fn direction(gs: &GameState, dx: i32, dy: i32) -> i32 {
	let map = &gs.scenario.map;
	let wraps = map.wrap_flags;
	let mut dx = dx;
	let mut dy = dy;
	if wraps & Civ3World::WRAPS_X != 0 {
		dx = around(dx, map.width);
	}
	if wraps & Civ3World::WRAPS_Y != 0 {
		dy = around(dy, map.height);
	}
	let dy2 = dy + dy;
	if dx > 0 {
		if dy2 > 0 {
			return octant_of(dx, dy2, 4, 2, 3);
		}
		return octant_of(dx, 0 - dy2, 8, 2, 1);
	}
	let west = 0 - dx;
	if dy2 > 0 {
		return octant_of(west, dy2, 4, 6, 5);
	}
	octant_of(west, 0 - dy2, 8, 6, 7)
}

/// The nearest city matching the filters (-1 for any); its distance and steps
/// to the game's state.
///
/// The city nearest (x, y) by Civ3World::distance of those the filters leave
/// (each for -1 none): of `owner`, on `landmass` or, for a sea (from the
/// map's largest_sea on), beside it, not of `not_owner`, on a tile `seen_by`
/// has explored (all in a network game whose debug bits show the map), and
/// not `exclude`; the first of the nearest, of those nearer than 9999. Its
/// distance in nearest_city_distance and half the sum of the two distances
/// in nearest_city_steps, both the most int for none.
pub fn nearest_city(
	gs: &mut GameState,
	x: i32,
	y: i32,
	owner: i32,
	landmass: i32,
	not_owner: i32,
	seen_by: i32,
	exclude: Option<CityRef>,
) -> Option<CityRef> {
	const NETWORK_CLEARED: u32 = 0x0c;
	const REVEAL_ALL: u32 = 0x08;
	let mut slots = 0..=gs.city_list.last;
	nearest_from(gs, x, y, |gs| {
		slots.find_map(|id| {
			let city = gs.city_list.object(id)?;
			let (city_owner, city_x, city_y) = {
				let c = &gs.cities[city];
				(i32::from(c.owner), i32::from(c.x), i32::from(c.y))
			};
			if owner >= 0 && city_owner != owner {
				return None;
			}
			if landmass >= 0 {
				let seas_from = gs.scenario.map.largest_sea;
				if landmass >= seas_from && seas_from != -1 {
					if !City::on_sea(gs, city, landmass) {
						return None;
					}
				} else if landmass_of(gs, game_tile(gs, city_x, city_y)) != landmass {
					return None;
				}
			}
			if not_owner >= 0 && city_owner == not_owner {
				return None;
			}
			if seen_by >= 0 {
				if is_multiplayer(gs) {
					gs.game.debug_bits &= !NETWORK_CLEARED;
				}
				if gs.game.debug_bits & REVEAL_ALL != REVEAL_ALL {
					let t = crate::state::map::tile_at(gs, city_x, city_y);
					let seer = player(gs, seen_by as u32 & 0xff).id as u32;
					if gs.tiles[t].explored & 1u32 << (seer & 31) == 0 {
						return None;
					}
				}
			}
			if exclude == Some(city) {
				return None;
			}
			Some(city)
		})
	})
}

/// Search in slot order so ties and the two distances left in game
/// state agree with a full search even for a prefiltered list.
pub(crate) fn nearest_from(
	gs: &mut GameState,
	x: i32,
	y: i32,
	mut next: impl FnMut(&mut GameState) -> Option<CityRef>,
) -> Option<CityRef> {
	const NONE: i32 = 0x7fff_ffff;
	const FARTHEST: i32 = 9999;
	gs.nearest_city_distance = NONE;
	gs.nearest_city_steps = NONE;
	let mut best_distance = FARTHEST;
	let mut best = None;
	while let Some(city) = next(gs) {
		let c = &gs.cities[city];
		let (city_x, city_y) = (i32::from(c.x), i32::from(c.y));
		let map = &gs.scenario.map;
		let dx = wrapping_abs(map.distance_x(x, city_x));
		let dy = wrapping_abs(map.distance_y(y, city_y));
		let longer = if dx > dy { dx } else { dy };
		let shorter = if dx > dy { dy } else { dx };
		let d = longer - ((dx + dy) / 2 - shorter + 1) / 2;
		if d < best_distance {
			best_distance = d;
			best = Some(city);
		}
	}
	let best_city = best?;
	gs.nearest_city_distance = best_distance;
	let map = &gs.scenario.map;
	let wraps = map.wrap_flags;
	let span = |wrapped: bool, size: i32, a: i32, b: i32| {
		let d = wrapping_abs(a - b);
		if wrapped && d > size / 2 { size - d } else { d }
	};
	let c = &gs.cities[best_city];
	gs.nearest_city_steps = (span(
		wraps & Civ3World::WRAPS_X != 0,
		map.width,
		x,
		i32::from(c.x),
	) + span(
		wraps & Civ3World::WRAPS_Y != 0,
		map.height,
		y,
		i32::from(c.y),
	)) / 2;
	best
}

/// The units on (x, y) of the game's map, walked by the tile units' list with
/// the next's slot in the x argument's slot, as the original keeps it; until
/// `visit` answers true.
fn walk_units(
	gs: &mut GameState,
	x: i32,
	y: i32,
	next_at: &mut i32,
	mut visit: impl FnMut(&mut GameState, UnitRef) -> bool,
) {
	let t = game_tile(gs, x, y);
	let first = gs.tiles[t].stack_index();
	let mut id = gs.tile_units.get(first, next_at);
	while id != -1 {
		if let Some(u) = find_unit(gs, id)
			&& visit(gs, u)
		{
			return;
		}
		let next = *next_at;
		id = gs.tile_units.get(next, next_at);
	}
}

/// The owner of the first unit of combat on (x, y): one with an attack, a
/// defence or a bombardment, or of ability 0x10, seen by `player` where
/// `by_sight`; one of hidden nationality (0x11) that is not the player's
/// counts as the barbarians' (0), and the barbarians' only where no other's
/// is there; -1 for none or off the map.
pub fn military_owner_at(gs: &mut GameState, x: i32, y: i32, player: i32, by_sight: bool) -> i32 {
	let mut x_slot = x;
	let map = &gs.scenario.map;
	if x < 0 || x >= map.width || y < 0 || y >= map.height {
		return -1;
	}
	let mut owner = -1;
	walk_units(gs, x, y, &mut x_slot, |gs, u| {
		// The type's bombardment is asked before and after a nuclear
		// weapon's ability, a cruise missile's or not.
		let bombards = |gs: &GameState, missile: bool| {
			scenario::unit_type(gs, gs.units[u].r#type).bombard_strength > 0
				&& Unit::has_ability(gs, u, UnitPrototype::CRUISE_MISSILE as i32) == missile
		};
		let military = Unit::attack_strength(gs, u) > 0
			|| Unit::defence_strength(gs, u) > 0
			|| bombards(gs, false)
			|| Unit::has_ability(gs, u, UnitPrototype::NUCLEAR as i32)
			|| bombards(gs, true);
		if !military {
			return false;
		}
		if by_sight && player != -1 && !Unit::is_visible_to(gs, u, player, 1) {
			return false;
		}
		let unit_owner = gs.units[u].owner;
		if Unit::has_ability(gs, u, UnitPrototype::HIDDEN_NATIONALITY as i32)
			&& player != -1
			&& player != 0
			&& player != unit_owner
		{
			owner = 0;
			return false;
		}
		owner = unit_owner;
		owner != 0
	});
	owner
}

/// A unit on (x, y) with a defence, but of the land a unit of 1 hit point or
/// less unless `weak_land`, and of the sea unless `weak_sea`.
pub fn tile_defended(gs: &mut GameState, x: i32, y: i32, weak_land: bool, weak_sea: bool) -> bool {
	let map = &gs.scenario.map;
	if x < 0 || x >= map.width || y < 0 || y >= map.height {
		return false;
	}
	let t = game_tile(gs, x, y);
	let mut next = 0;
	let first = |gs: &GameState, slot: i32, next: &mut i32| {
		let list = &gs.tile_units;
		if let Some(slots) = &list.slots
			&& slot >= 0
			&& slot <= list.last
		{
			let s = &slots[slot as usize];
			*next = s.next;
			return s.unit;
		}
		*next = -1;
		list.no_unit
	};
	// Of more than 1 hit point left (the original's test above 9999 too
	// changes nothing).
	let strong = |gs: &GameState, u: UnitRef| Unit::max_hit_points(gs, u) - gs.units[u].damage > 1;
	let mut id = first(gs, gs.tiles[t].stack_index(), &mut next);
	while id != -1 {
		let unit = find_unit(gs, id);
		let after = next;
		let defends = match unit {
			Some(u) => Unit::defence_strength(gs, u) > 0,
			None => false,
		};
		if let Some(u) = unit
			&& defends
		{
			let class = scenario::unit_type(gs, gs.units[u].r#type).unit_class;
			let skip = (class == UnitPrototype::LAND && !weak_land && !strong(gs, u))
				|| (scenario::unit_type(gs, gs.units[u].r#type).unit_class == UnitPrototype::SEA
					&& !weak_sea
					&& !strong(gs, u));
			if !skip {
				return true;
			}
		}
		id = first(gs, after, &mut next);
	}
	false
}

/// The defence bonus of (x, y)'s terrain, and the river bonus where a river
/// lies on its side toward (from_x, from_y): the side of the direction from
/// it there, or where (from_x, from_y) is not beside it, of the offset's
/// direction (8, north, as 0). Off the map, the terrain's alone.
pub fn river_defence_bonus(gs: &GameState, from_x: i32, from_y: i32, x: i32, y: i32) -> i32 {
	let map = &gs.scenario.map;
	let bonus = gs.tiles[game_tile(gs, x, y)].defence_bonus(gs);
	if from_x < 0 || from_x >= map.width || from_y < 0 || from_y >= map.height {
		return bonus;
	}
	let mut side = map.neighbor_index(x, y, from_x, from_y, 9);
	if side == -1 {
		let dy = around(from_y - y, map.height);
		let dx = around(from_x - x, map.width);
		side = direction_of_offset(dx, dy);
	}
	if side == 8 {
		side = 0;
	}
	let rivers = gs.tiles[game_tile(gs, x, y)].rivers();
	// The original's shl takes the count modulo 32, and its test the low
	// byte.
	if (1u32 << (side as u32 & 31)) as u8 & rivers == 0 {
		return bonus;
	}
	bonus + gs.scenario.rules.river_defence_bonus
}
