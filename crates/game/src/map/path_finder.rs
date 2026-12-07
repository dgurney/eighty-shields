//! The path finder's search of the places around a tile for a target
//! (`path_finder`).
//!
//! The searches inline tile_at's index and the map's wrap of a neighbour's
//! place; neighbor_offset's offsets and the walks' next slots stay where the
//! originals' frames have them, the calls below them. The original reads the
//! searching player's sight and treaties through `players`, its wars through
//! players_at_war.

use crate::biq::unit_type::UnitType;
use crate::city::City;
use crate::game::Game;
use crate::map::map::{city_at, first_unit_at, neighbor_offset};
use crate::map::occupancy::city_owner_at;
use crate::map::{Map, TileRef, wrap_coord};
use crate::path_finder::PathFinder;
use crate::player::Player;
use crate::state::units::Stack;
use crate::state::{GameState, map, scenario};
use crate::unit::{Unit, UnitRef, find_unit};

/// The game's debug bit by which every player sees everything.
const SEES_ALL: u32 = 8;
/// Hit points are clamped to this.
const MOST_HP: i32 = 9999;

fn places(f: &PathFinder) -> i32 {
	let side = f.range + f.range + 1;
	(side as u32 * side as u32) as i32
}

fn at_war(gs: &GameState, p: i32, other: i32) -> bool {
	gs.players[p as usize].is_at_war_with(other as u32)
}

fn allied(gs: &GameState, p: i32, other: i32) -> bool {
	gs.players[p as usize].treaties[other as usize] & 4 != 0
}

fn explored(gs: &GameState, t: TileRef) -> bool {
	let f = &gs.path_finder;
	let id = gs.players[f.player as usize].id;
	gs.tiles[t].explored & 1u32 << (id as u32 & 31) != 0
}

/// Whether the owner of a unit or a city there counts by the relations: none
/// without any; the player's own only with `own`; else at war with `at_war`,
/// or at peace with `at_peace`.
fn counts(gs: &GameState, owner: i32) -> bool {
	let f = &gs.path_finder;
	let relations = f.relations;
	let p = f.player;
	if relations == 0 {
		return false;
	}
	if relations & PathFinder::OWN != 0 {
		if p == owner {
			return true;
		}
	} else if p == owner {
		return false;
	}
	if relations & PathFinder::AT_WAR != 0 && at_war(gs, p, owner) {
		return true;
	}
	relations & PathFinder::AT_PEACE != 0 && !at_war(gs, p, owner)
}

/// An ally's, which not_allied leaves out.
fn left_out_as_ally(gs: &GameState, owner: i32) -> bool {
	let f = &gs.path_finder;
	f.kinds & PathFinder::NOT_ALLIED != 0
		&& f.player != -1
		&& owner != -1
		&& allied(gs, f.player, owner)
}

/// Walks the places around the finder's (x, y) with the inlined wrap,
/// giving each on the map; the first answer but -1 is the walk's.
fn walk(
	gs: &mut GameState,
	dx: &mut i32,
	dy: &mut i32,
	mut each: impl FnMut(&mut GameState, i32, i32) -> i32,
) -> i32 {
	let mut k = 0;
	while k < places(&gs.path_finder) {
		neighbor_offset(k, dx, dy);
		let map = &gs.scenario.map;
		let (fx, fy) = (gs.path_finder.x, gs.path_finder.y);
		let x = wrap_coord(fx + *dx, map.width, map.wrap_flags & Map::WRAPS_X != 0);
		let y = wrap_coord(fy + *dy, map.height, map.wrap_flags & Map::WRAPS_Y != 0);
		k += 1;
		if x < 0 || x >= map.width || y < 0 || y >= map.height {
			continue;
		}
		let found = each(gs, x, y);
		if found != -1 {
			return found;
		}
	}
	-1
}

impl Unit {
	pub fn bombard_may_hit(
		gs: &mut GameState,
		unit: UnitRef,
		lethal_land: bool,
		lethal_sea: bool,
	) -> bool {
		if Unit::defence_strength(gs, unit) <= 0 {
			return false;
		}
		let too_weak = |gs: &GameState| {
			let hp = Unit::max_hit_points(gs, unit) - gs.units[unit].damage;
			hp < 0 || (hp <= MOST_HP && hp <= 1)
		};
		let r#type = gs.units[unit].r#type;
		let kind = scenario::unit_type(gs, r#type).unit_class;
		if kind == UnitType::LAND && !lethal_land && too_weak(gs) {
			return false;
		}
		if scenario::unit_type(gs, r#type).unit_class == UnitType::SEA
			&& !lethal_sea
			&& too_weak(gs)
		{
			return false;
		}
		true
	}
}

impl PathFinder {
	/// The game's path finder's search.
	pub fn find(
		gs: &mut GameState,
		kinds: u32,
		x: i32,
		y: i32,
		player: i32,
		unit: i32,
		range: i32,
		relations: u32,
		overlays: u32,
		known_only: bool,
	) -> i32 {
		let f = &mut gs.path_finder;
		f.unit = unit;
		f.y = y;
		f.range = range;
		f.x = x;
		f.player = player;
		f.kinds = kinds;
		f.relations = relations;
		if kinds == 0 {
			return -1;
		}
		if kinds & PathFinder::UNITS != 0 {
			let found = PathFinder::find_unit(gs);
			if found >= 0 {
				return found;
			}
		}
		if gs.path_finder.kinds & PathFinder::CITIES != 0 {
			let found = PathFinder::find_city(gs);
			if found >= 0 {
				return found;
			}
		}
		if gs.path_finder.kinds & PathFinder::TILES != 0 {
			let found = PathFinder::find_tile(gs, overlays, known_only);
			if found >= 0 {
				return found;
			}
		}
		-1
	}

	/// The offsets go to the slots of y's argument (dy) and of the range's
	/// (dx), where the original's frame has them.
	pub fn in_range(gs: &GameState, from_x: i32, from_y: i32, x: i32, y: i32, range: i32) -> bool {
		let mut dy = from_y;
		let mut dx = range;
		let side = range + range + 1;
		let all = (side as u32 * side as u32) as i32;
		for k in 0..all {
			neighbor_offset(k, &mut dx, &mut dy);
			let map = &gs.scenario.map;
			let nx = wrap_coord(dx + from_x, map.width, map.wrap_flags & Map::WRAPS_X != 0);
			let ny = wrap_coord(dy + from_y, map.height, map.wrap_flags & Map::WRAPS_Y != 0);
			if nx >= 0 && nx < map.width && ny >= 0 && ny < map.height && nx == x && ny == y {
				return true;
			}
		}
		false
	}

	/// The frame: the walk of a tile's units' next slot, 0x28 below the entry
	/// esp, the first unit's 0x1c, and the offsets 0x14 and 0x10. Neighbours
	/// wrap by the map's own wrap_x and wrap_y. With not_allied, a tile counts
	/// only where its first units have one the searching unit's bombard may
	/// hit; the units' answer is the highest of the owners seen, over all the
	/// places.
	pub fn find_unit(gs: &mut GameState) -> i32 {
		let mut next = 0;
		let mut first_next = 0;
		let mut dx = 0;
		let mut dy = 0;
		let (fx, fy) = (gs.path_finder.x, gs.path_finder.y);
		gs.tiles[map::tile_at(gs, fx, fy)].is_water();
		let Some(u) = find_unit(&gs.unit_list, gs.path_finder.unit) else {
			return -1;
		};
		let mut best = -1;
		let mut k = 0;
		while k < places(&gs.path_finder) {
			let at = k;
			k += 1;
			neighbor_offset(at, &mut dx, &mut dy);
			let map = &gs.scenario.map;
			let x = map.wrap_x(gs.path_finder.x + dx);
			let y = map.wrap_y(gs.path_finder.y + dy);
			if x < 0 || x >= map.width || y < 0 || y >= map.height {
				continue;
			}
			if !explored(gs, map::tile_at(gs, x, y)) {
				continue;
			}
			if gs.path_finder.kinds & PathFinder::NOT_ALLIED != 0 {
				let sea = Unit::has_ability(gs, u, UnitType::LETHAL_SEA as i32);
				let land = Unit::has_ability(gs, u, UnitType::LETHAL_LAND as i32);
				let mut hit = false;
				let mut id = first_unit_at(gs, x, y, &mut first_next);
				while id != -1 {
					if let Some(v) = find_unit(&gs.unit_list, id)
						&& Unit::bombard_may_hit(gs, v, land, sea)
					{
						hit = true;
						break;
					}
					let slot = first_next;
					id = gs.tile_units.get(slot, &mut first_next);
				}
				if !hit {
					continue;
				}
			}
			if !gs.scenario.map.in_bounds(x, y) {
				continue;
			}
			let t = map::tile_at(gs, x, y);
			let mut id = Stack { next: &mut next }.first(gs, t);
			while id != -1 {
				if let Some(v) = find_unit(&gs.unit_list, id)
					&& v != u
				{
					best = PathFinder::unit_counts(gs, u, v, best);
				}
				id = Stack { next: &mut next }.after(gs);
			}
		}
		best
	}

	/// The offsets are locals 8 and 4 below the entry esp.
	pub fn find_city(gs: &mut GameState) -> i32 {
		let mut dx = 0;
		let mut dy = 0;
		walk(gs, &mut dx, &mut dy, |gs, x, y| {
			if !explored(gs, map::tile_at(gs, x, y)) {
				return -1;
			}
			let owner = city_owner_at(gs, x, y);
			if owner < 0 || !counts(gs, owner) || left_out_as_ally(gs, owner) {
				return -1;
			}
			let f = &gs.path_finder;
			if f.kinds & PathFinder::WITH_IMPROVEMENT != 0 {
				let flags = f.improvement_flags;
				let city = city_at(gs, x, y).expect("the city its owner was found by");
				if City::count_improvements_with_flag(gs, city, flags) == 0 {
					return -1;
				}
			}
			owner
		})
	}

	/// The offsets are locals 8 and 4 below the entry esp.
	pub fn find_tile(gs: &mut GameState, overlays: u32, known_only: bool) -> i32 {
		let mut dx = 0;
		let mut dy = 0;
		walk(gs, &mut dx, &mut dy, |gs, x, y| {
			if !explored(gs, map::tile_at(gs, x, y)) {
				return -1;
			}
			let mut has = gs.tiles[map::tile_at(gs, x, y)].get_overlays(0) & overlays != 0;
			if !known_only && !has {
				has = gs.tiles[map::tile_at(gs, x, y)].get_features() & overlays != 0;
			}
			if !has {
				return -1;
			}
			let territory = i32::from(gs.tiles[map::tile_at(gs, x, y)].get_territory());
			if left_out_as_ally(gs, territory) {
				return -1;
			}
			if gs.path_finder.kinds & PathFinder::NO_CITY != 0
				&& gs.tiles[map::tile_at(gs, x, y)].has_city()
			{
				return -1;
			}
			territory
		})
	}

	/// What a unit `v` of a searched tile makes of the units' answer so far,
	/// `best`, for the searching unit `u`.
	fn unit_counts(gs: &mut GameState, u: UnitRef, v: UnitRef, best: i32) -> i32 {
		let kinds = gs.path_finder.kinds;
		if kinds & PathFinder::ARMED != 0 {
			let armed = Unit::attack_strength(gs, v) > 0
				|| Unit::defence_strength(gs, v) > 0
				|| scenario::unit_type(gs, gs.units[v].r#type).bombard_strength > 0
				|| Unit::has_ability(gs, v, UnitType::NUCLEAR as i32);
			// The original also asks the cruise missile's ability of a unit
			// with a bombard strength, which decides nothing.
			if !armed {
				return best;
			}
		}
		if kinds & PathFinder::CARRIERS != 0 && !Unit::can_load(gs, v, u) {
			return best;
		}
		let owner = gs.units[v].owner;
		if !counts(gs, owner) || left_out_as_ally(gs, owner) {
			return best;
		}
		if gs.path_finder.kinds & PathFinder::WITH_ABILITY != 0
			&& !Unit::has_ability(gs, v, gs.path_finder.ability)
		{
			return best;
		}
		let p = gs.path_finder.player;
		let (vx, vy) = (gs.units[v].x, gs.units[v].y);
		if !Game::has_debug_bit(gs, SEES_ALL)
			&& !Player::sees_tile(gs, p, vx, vy)
			&& !Unit::owner_on_military_map_of(gs, v, p)
		{
			return best;
		}
		if !Unit::is_visible_to(gs, v, gs.path_finder.player, 1) {
			return best;
		}
		let searcher = gs.path_finder.player;
		let hidden = Unit::has_ability(gs, v, UnitType::HIDDEN_NATIONALITY as i32)
			&& searcher != -1
			&& searcher != 0
			&& searcher != gs.units[v].owner;
		if best > (if hidden { 0 } else { gs.units[v].owner }) {
			return best;
		}
		Unit::owner_seen_by(gs, v, gs.path_finder.player)
	}
}
