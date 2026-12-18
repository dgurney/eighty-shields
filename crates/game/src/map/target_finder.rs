//! The path finder's search of the places around a tile for a target
//! (`target_finder`).
//!
//! The searches inline tile_at's index and the map's wrap of a neighbour's
//! place; neighbor_offset's offsets and the walks' next slots stay where the
//! originals' frames have them, the calls below them. The original reads the
//! searching player's sight and treaties through `players`, its wars through
//! players_at_war.

use crate::biq::unit_type::UnitPrototype;
use crate::city::City;
use crate::game::Game;
use crate::map::map::{city_at, first_unit_at, neighbor_offset};
use crate::map::occupancy::city_owner_at;
use crate::map::{Civ3World, TileRef, wrap_coord};
use crate::player::Leader;
use crate::state::units::Stack;
use crate::state::{GameState, map, scenario};
use crate::target_finder::TargetFinder;
use crate::unit::{Unit, UnitRef, find_unit};

/// The game's debug bit by which every player sees everything.
const SEES_ALL: u32 = 8;
/// Hit points are clamped to this.
const MOST_HP: i32 = 9999;

fn places(f: &TargetFinder) -> i32 {
	let side = f.range + f.range + 1;
	(side as u32 * side as u32) as i32
}

fn at_war(gs: &GameState, player: i32, other: i32) -> bool {
	gs.players[player as usize].is_at_war_with(other as u32)
}

fn allied(gs: &GameState, player: i32, other: i32) -> bool {
	gs.players[player as usize].treaties[other as usize] & Leader::TREATY_LOCKED_ALLIANCE != 0
}

fn explored(gs: &GameState, tile: TileRef) -> bool {
	let f = &gs.target_finder;
	let id = gs.players[f.player as usize].id;
	gs.tiles[tile].explored & 1u32 << (id as u32 & 31) != 0
}

/// Whether the owner of a unit or a city there counts by the relations: none
/// without any; the player's own only with `own`; else at war with `at_war`,
/// or at peace with `at_peace`.
fn counts(gs: &GameState, owner: i32) -> bool {
	let f = &gs.target_finder;
	let relations = f.relations;
	let p = f.player;
	if relations == 0 {
		return false;
	}
	if relations & TargetFinder::OWN != 0 {
		if p == owner {
			return true;
		}
	} else if p == owner {
		return false;
	}
	if relations & TargetFinder::AT_WAR != 0 && at_war(gs, p, owner) {
		return true;
	}
	relations & TargetFinder::AT_PEACE != 0 && !at_war(gs, p, owner)
}

/// An ally's, which not_allied leaves out.
fn left_out_as_ally(gs: &GameState, owner: i32) -> bool {
	let f = &gs.target_finder;
	f.kinds & TargetFinder::NOT_ALLIED != 0
		&& f.player != -1
		&& owner != -1
		&& allied(gs, f.player, owner)
}

/// Walks the places around the finder's (x, y) with the inlined wrap,
/// giving each on the map; the first answer but -1 is the walk's.
fn walk(gs: &mut GameState, mut each: impl FnMut(&mut GameState, i32, i32) -> i32) -> i32 {
	let mut k = 0;
	while k < places(&gs.target_finder) {
		let (dx, dy) = neighbor_offset(k);
		let map = &gs.scenario.map;
		let (fx, fy) = (gs.target_finder.x, gs.target_finder.y);
		let x = wrap_coord(fx + dx, map.width, map.wrap_flags & Civ3World::WRAPS_X != 0);
		let y = wrap_coord(
			fy + dy,
			map.height,
			map.wrap_flags & Civ3World::WRAPS_Y != 0,
		);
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
		if kind == UnitPrototype::LAND && !lethal_land && too_weak(gs) {
			return false;
		}
		if scenario::unit_type(gs, r#type).unit_class == UnitPrototype::SEA
			&& !lethal_sea
			&& too_weak(gs)
		{
			return false;
		}
		true
	}
}

impl TargetFinder {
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
		let f = &mut gs.target_finder;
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
		if kinds & TargetFinder::UNITS != 0 {
			let found = TargetFinder::find_unit(gs);
			if found >= 0 {
				return found;
			}
		}
		if gs.target_finder.kinds & TargetFinder::CITIES != 0 {
			let found = TargetFinder::find_city(gs);
			if found >= 0 {
				return found;
			}
		}
		if gs.target_finder.kinds & TargetFinder::TILES != 0 {
			let found = TargetFinder::find_tile(gs, overlays, known_only);
			if found >= 0 {
				return found;
			}
		}
		-1
	}

	/// The offsets go to the slots of y's argument (dy) and of the range's
	/// (dx), where the original's frame has them.
	pub fn in_range(gs: &GameState, from_x: i32, from_y: i32, x: i32, y: i32, range: i32) -> bool {
		let side = range + range + 1;
		let all = (side as u32 * side as u32) as i32;
		for k in 0..all {
			let (dx, dy) = neighbor_offset(k);
			let map = &gs.scenario.map;
			let nx = wrap_coord(
				dx + from_x,
				map.width,
				map.wrap_flags & Civ3World::WRAPS_X != 0,
			);
			let ny = wrap_coord(
				dy + from_y,
				map.height,
				map.wrap_flags & Civ3World::WRAPS_Y != 0,
			);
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
		let (fx, fy) = (gs.target_finder.x, gs.target_finder.y);
		gs.tiles[map::tile_at(gs, fx, fy)].is_water();
		let Some(unit) = find_unit(&gs.unit_list, gs.target_finder.unit) else {
			return -1;
		};
		let mut best = -1;
		let mut k = 0;
		while k < places(&gs.target_finder) {
			let at = k;
			k += 1;
			let (dx, dy) = neighbor_offset(at);
			let map = &gs.scenario.map;
			let x = map.wrap_x(gs.target_finder.x + dx);
			let y = map.wrap_y(gs.target_finder.y + dy);
			if x < 0 || x >= map.width || y < 0 || y >= map.height {
				continue;
			}
			if !explored(gs, map::tile_at(gs, x, y)) {
				continue;
			}
			if gs.target_finder.kinds & TargetFinder::NOT_ALLIED != 0 {
				let sea = Unit::has_ability(gs, unit, UnitPrototype::LETHAL_SEA as i32);
				let land = Unit::has_ability(gs, unit, UnitPrototype::LETHAL_LAND as i32);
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
				if let Some(other_unit) = find_unit(&gs.unit_list, id)
					&& other_unit != unit
				{
					best = TargetFinder::unit_counts(gs, unit, other_unit, best);
				}
				id = Stack { next: &mut next }.after(gs);
			}
		}
		best
	}

	pub fn find_city(gs: &mut GameState) -> i32 {
		walk(gs, |gs, x, y| {
			if !explored(gs, map::tile_at(gs, x, y)) {
				return -1;
			}
			let owner = city_owner_at(gs, x, y);
			if owner < 0 || !counts(gs, owner) || left_out_as_ally(gs, owner) {
				return -1;
			}
			let f = &gs.target_finder;
			if f.kinds & TargetFinder::WITH_IMPROVEMENT != 0 {
				let flags = f.improvement_flags;
				let city = city_at(gs, x, y).expect("the city its owner was found by");
				if City::count_improvements_with_flag(gs, city, flags) == 0 {
					return -1;
				}
			}
			owner
		})
	}

	pub fn find_tile(gs: &mut GameState, overlays: u32, known_only: bool) -> i32 {
		walk(gs, |gs, x, y| {
			if !explored(gs, map::tile_at(gs, x, y)) {
				return -1;
			}
			let mut has = gs.tiles[map::tile_at(gs, x, y)].overlays(0) & overlays != 0;
			if !known_only && !has {
				has = gs.tiles[map::tile_at(gs, x, y)].features() & overlays != 0;
			}
			if !has {
				return -1;
			}
			let territory = i32::from(gs.tiles[map::tile_at(gs, x, y)].territory());
			if left_out_as_ally(gs, territory) {
				return -1;
			}
			if gs.target_finder.kinds & TargetFinder::NO_CITY != 0
				&& gs.tiles[map::tile_at(gs, x, y)].has_city()
			{
				return -1;
			}
			territory
		})
	}

	/// What a unit `other_unit` of a searched tile makes of the units' answer so far,
	/// `best`, for the searching unit `unit`.
	fn unit_counts(gs: &mut GameState, unit: UnitRef, other_unit: UnitRef, best: i32) -> i32 {
		let kinds = gs.target_finder.kinds;
		if kinds & TargetFinder::ARMED != 0 {
			let armed = Unit::attack_strength(gs, other_unit) > 0
				|| Unit::defence_strength(gs, other_unit) > 0
				|| scenario::unit_type(gs, gs.units[other_unit].r#type).bombard_strength > 0
				|| Unit::has_ability(gs, other_unit, UnitPrototype::NUCLEAR as i32);
			// The original also asks the cruise missile's ability of a unit
			// with a bombard strength, which decides nothing.
			if !armed {
				return best;
			}
		}
		if kinds & TargetFinder::CARRIERS != 0 && !Unit::can_carry(gs, other_unit, unit) {
			return best;
		}
		let owner = gs.units[other_unit].owner;
		if !counts(gs, owner) || left_out_as_ally(gs, owner) {
			return best;
		}
		if gs.target_finder.kinds & TargetFinder::WITH_ABILITY != 0
			&& !Unit::has_ability(gs, other_unit, gs.target_finder.ability)
		{
			return best;
		}
		let p = gs.target_finder.player;
		let (vx, vy) = (gs.units[other_unit].x, gs.units[other_unit].y);
		if !Game::has_debug_bit(gs, SEES_ALL)
			&& !Leader::sees_tile(gs, p, vx, vy)
			&& !Unit::owner_on_military_map_of(gs, other_unit, p)
		{
			return best;
		}
		if !Unit::is_visible_to(gs, other_unit, gs.target_finder.player, 1) {
			return best;
		}
		let searcher = gs.target_finder.player;
		let hidden = Unit::has_ability(gs, other_unit, UnitPrototype::HIDDEN_NATIONALITY as i32)
			&& searcher != -1
			&& searcher != 0
			&& searcher != gs.units[other_unit].owner;
		if best
			> (if hidden {
				0
			} else {
				gs.units[other_unit].owner
			}) {
			return best;
		}
		Unit::owner_seen_by(gs, other_unit, gs.target_finder.player)
	}
}
