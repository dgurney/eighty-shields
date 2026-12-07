//! The removals of the colonies, airbases, radar towers and outposts, an
//! airbase's change of owner and the makers of the last three.
//!
//! The original reads the owners' counts through the players_ globals,
//! indexed by the owner, where it removes a building, and through the
//! player's address where it makes one, and the owner's sight through its
//! address; here both are the player's index.

use crate::id_list::{DeferredDeletions, IdList, ListItem, deferred_delete};
use crate::map::map::neighbor_offset;
use crate::map::{Map, Tile, TileRef};
use crate::player::Player;
use crate::state::{Cx, GameState, player_mut, scenario};
use crate::tile::{MapBuilding, MapBuildingRef};
use crate::trade_net::TradeNet;

// The tile's overlay bits of the roads, the airfield, the radar tower and the
// outpost (Tile::overlays).
const ROAD_BIT: u32 = 1;
const RAILROAD_BIT: u32 = 2;
const AIRFIELD_BIT: u32 = 0x2000_0000;
const RADAR_BIT: u32 = 0x4000_0000;
const OUTPOST_BIT: u32 = 0x8000_0000;
// The worker jobs (TFRM) of the road and the railroad.
const ROAD_JOB: i32 = 3;
const RAILROAD_JOB: i32 = 4;
// The tiles around a building whose sight it gives: the 9 around a colony or
// an airfield, the 25 around a radar tower; an outpost's by its terrain.
const COLONY_TILES: i32 = 9;
const RADAR_TILES: i32 = 25;
// The terrains (Tile::terrain_type_slot) that widen an outpost's sight: the
// hills a ring, the mountains and the volcanoes two.
const HILLS: i32 = 5;
const MOUNTAINS: i32 = 6;
const VOLCANO: i32 = 0xa;

/// The neighbour k of (x, y), by the offsets at dx and dy, wrapped.
fn neighbour(gs: &GameState, dx: &mut i32, dy: &mut i32, k: i32, x: i32, y: i32) -> (i32, i32) {
	let map = &gs.scenario.map;
	neighbor_offset(k, dx, dy);
	(map.wrap_x(*dx + x), map.wrap_y(*dy + y))
}

/// The owner's sight of a tile taken away where none of its buildings sees
/// it.
fn unsee(cx: &mut Cx<'_>, owner: i32, x: i32, y: i32) {
	if !Player::building_sees_tile(cx.gs, owner, x, y, false) {
		Player::unsee_by_buildings(cx, owner, x, y);
	}
}

/// The building's slot of its list freed: its object handed to the deferred
/// deletion and the slot put first on the free list.
fn free_slot(deferred: &mut DeferredDeletions, list: &mut IdList<MapBuildingRef>, id: i32) {
	let last = list.last;
	let free_head = list.free_head;
	let Some(slots) = list.slots.as_mut() else {
		return;
	};
	if id < 0 || id > last {
		return;
	}
	let slot = &mut slots[id as usize];
	let Some(item) = slot.item else {
		return;
	};
	deferred_delete(deferred, Some(item.deferred()));
	slot.item = None;
	slot.next_free = free_head;
	list.free_head = id;
	list.free_count += 1;
}

/// The player's id, which its buildings take as their owner.
fn player_id(gs: &GameState, player: i32) -> i32 {
	crate::state::player(gs, player as u32).id
}

fn clear_overlay(cx: &mut Cx<'_>, t: TileRef, bit: u32, x: i32, y: i32) {
	Tile::clear_flags(cx, t, 0, bit, x, y);
}

fn tile_at(gs: &GameState, x: i32, y: i32) -> TileRef {
	crate::state::map::tile_at(gs, x, y)
}

/// The building's owner, place and id, as the removals read them.
fn building_fields(gs: &GameState, b: MapBuildingRef) -> (i32, i32, i32, i32) {
	let b = &gs.map_buildings[b];
	(
		i32::from(b.owner()),
		i32::from(b.x()),
		i32::from(b.y()),
		b.id,
	)
}

/// What the airbase's removal shares with its transfer to player 0.
fn airbase_gone(cx: &mut Cx<'_>, dx: &mut i32, dy: &mut i32, b: MapBuildingRef, recompute: bool) {
	let (owner, x, y, id) = building_fields(cx.gs, b);
	let t = tile_at(cx.gs, x, y);
	cx.gs.tiles[t].set_building(-1);
	player_mut(cx.gs, owner as u32).airbase_count -= 1;
	cx.gs.game.airbase_count -= 1;
	free_slot(&mut cx.gs.deferred_deletions, &mut cx.gs.airbase_list, id);
	let t = tile_at(cx.gs, x, y);
	clear_overlay(cx, t, AIRFIELD_BIT, x, y);
	if recompute {
		TradeNet::recompute_resources(cx, false);
	}
	for k in 0..COLONY_TILES {
		let (nx, ny) = neighbour(cx.gs, dx, dy, k, x, y);
		if cx.gs.scenario.map.in_bounds(nx, ny) {
			unsee(cx, owner, nx, ny);
		}
	}
	cx.ui.redraw_map();
}

/// The tile's building id of the new one.
fn set_building(gs: &mut GameState, x: i32, y: i32, id: i32) {
	let t = tile_for_building(gs, x, y);
	gs.tiles[t].set_building(id as i16);
}

fn tile_for_building(gs: &GameState, x: i32, y: i32) -> TileRef {
	let map = &gs.scenario.map;
	let index = ((map.width >> 1) as u32 * y as u32 + ((x as u32 & 0xffff) >> 1)) & 0xffff;
	map.tile(gs, index as i32)
}

/// The makers' new object in its list (id_list::insert), constructed by
/// `construct` in the arena of the map's buildings.
macro_rules! insert {
	($gs:expr, $list:ident, $id:expr, $construct:path) => {{
		let gs: &mut GameState = $gs;
		let buildings = &mut gs.map_buildings;
		gs.$list.insert(&mut gs.deferred_deletions, $id, || {
			let made = buildings.insert(MapBuilding::default());
			buildings[made] = $construct(made);
			Some(made)
		})
	}};
}

/// What the airbase's, radar tower's and outpost's placement share: the
/// building's place and owner written as dwords.
fn write_place(b: &mut MapBuilding, id: i32, x: i32, y: i32, owner: i32) {
	b.id = id;
	b.x_word = x;
	b.y_word = y;
	b.owner_word = owner;
}

/// The tile at (x, y) by the original's inlined look-up, the dummy tile off
/// the map.
fn inline_tile(gs: &GameState, x: i32, y: i32) -> TileRef {
	let map = &gs.scenario.map;
	let index = ((map.width >> 1) as u32 * y as u32 + ((x as u32 & 0xffff) >> 1)) & 0xffff;
	match &map.tiles {
		Some(tiles) if index < (u32::from(map.tile_count) & 0xffff) => tiles[index as usize],
		_ => gs.dummy_tile,
	}
}

/// Each of the first `tiles` around (x, y) on the map given to `f`, the
/// neighbours' offsets at `dx` and `dy`, the map's size read for each.
fn around(
	cx: &mut Cx<'_>,
	dx: &mut i32,
	dy: &mut i32,
	tiles: i32,
	x: i32,
	y: i32,
	mut f: impl FnMut(&mut Cx<'_>, i32, i32),
) {
	for k in 0..tiles {
		neighbor_offset(k, dx, dy);
		let map = &cx.gs.scenario.map;
		let mut nx = *dx + x;
		if map.wrap_flags & Map::WRAPS_X != 0 {
			nx = if nx < 0 {
				nx + map.width
			} else if nx >= map.width {
				nx - map.width
			} else {
				nx
			};
		}
		let mut ny = *dy + y;
		if map.wrap_flags & Map::WRAPS_Y != 0 {
			ny = if ny < 0 {
				ny + map.height
			} else if ny >= map.height {
				ny - map.height
			} else {
				ny
			};
		}
		if map.in_bounds(nx, ny) {
			f(cx, nx, ny);
		}
	}
}

/// The rings of an outpost's sight by its tile's terrain: two on a mountain
/// or a volcano, else one on hills (each asked of the terrain again).
fn outpost_rings(gs: &GameState, terrain: &dyn Fn(&GameState) -> i32) -> (i32, i32) {
	let t = terrain(gs);
	if t == MOUNTAINS || t == VOLCANO {
		return (2, 2);
	}
	let rings_y = i32::from(terrain(gs) == HILLS);
	let rings_x = i32::from(terrain(gs) == HILLS);
	(rings_x, rings_y)
}

impl Player {
	/// The player's new airbase, radar tower or outpost at (x, y): none where the
	/// tile has one already or where `id` names one of its list; else put in its
	/// list at `id`, or in a new slot for -1, the tile's building, the owner's and
	/// the game's counts one more, and the object placed (its own method: the
	/// overlay bit, the owner's sight and, for an airbase with `recompute`, the
	/// trade net's resources). The airbase's maker returns it.
	pub fn add_airbase(
		cx: &mut Cx<'_>,
		player: i32,
		x: i32,
		y: i32,
		id: i32,
		recompute: bool,
	) -> Option<MapBuildingRef> {
		let mut id = id;
		let gs = &mut *cx.gs;
		if gs.tiles[tile_for_building(gs, x, y)].has_airfield(0) != 0 {
			return None;
		}
		let obj = insert!(gs, airbase_list, &mut id, MapBuilding::new_airfield)?;
		player_mut(gs, player as u32).airbase_count += 1;
		gs.game.airbase_count += 1;
		set_building(gs, x, y, id);
		let owner = player_id(gs, player);
		MapBuilding::place_airbase(cx, obj, id, x, y, owner, recompute);
		Some(obj)
	}

	pub fn add_radar_tower(cx: &mut Cx<'_>, player: i32, x: i32, y: i32, id: i32) {
		let mut id = id;
		let gs = &mut *cx.gs;
		if gs.tiles[tile_for_building(gs, x, y)].has_radar(0) != 0 {
			return;
		}
		let Some(obj) = insert!(gs, radar_tower_list, &mut id, MapBuilding::new_radar_tower) else {
			return;
		};
		player_mut(gs, player as u32).radar_tower_count += 1;
		gs.game.radar_tower_count += 1;
		set_building(gs, x, y, id);
		let owner = player_id(gs, player);
		MapBuilding::place_radar_tower(cx, obj, id, x, y, owner);
	}

	pub fn add_outpost(cx: &mut Cx<'_>, player: i32, x: i32, y: i32, id: i32) {
		let mut id = id;
		let gs = &mut *cx.gs;
		if gs.tiles[tile_for_building(gs, x, y)].has_outpost(0) != 0 {
			return;
		}
		let Some(obj) = insert!(gs, outpost_list, &mut id, MapBuilding::new_outpost) else {
			return;
		};
		player_mut(gs, player as u32).outpost_count += 1;
		gs.game.outpost_count += 1;
		set_building(gs, x, y, id);
		let owner = player_id(gs, player);
		MapBuilding::place_outpost(cx, obj, id, x, y, owner);
	}

	/// The player's colony at (x, y) (player_add_colony), as add_airbase makes
	/// an airbase, where the tile has none: its place in its list, the counts
	/// of the owner and the game, the tile's building, and the colony placed
	/// by place_colony.
	pub fn add_colony(
		cx: &mut Cx<'_>,
		player: i32,
		x: i32,
		y: i32,
		id: i32,
		recompute: bool,
	) -> Option<MapBuildingRef> {
		let mut id = id;
		let gs = &mut *cx.gs;
		let map = &gs.scenario.map;
		let index = ((map.width >> 1) as u32 * y as u32 + ((x as u32 & 0xffff) >> 1)) & 0xffff;
		if gs.tiles[map.tile(gs, index as i32)].has_colony() {
			return None;
		}
		let obj = insert!(gs, colony_list, &mut id, MapBuilding::new_colony)?;
		player_mut(gs, player as u32).colony_count += 1;
		gs.game.colony_count += 1;
		set_building(gs, x, y, id);
		let owner = player_id(gs, player);
		MapBuilding::place_colony(cx, obj, id, x, y, owner, recompute);
		Some(obj)
	}
}

impl Map {
	/// A victory location at (x, y) of the list's slot `id` (or the first free
	/// for -1, none where `id` holds one), counted and given to the tile; it,
	/// or none.
	pub fn add_victory_location(
		gs: &mut GameState,
		x: i32,
		y: i32,
		id: i32,
	) -> Option<MapBuildingRef> {
		let mut id = id;
		let obj = insert!(
			gs,
			victory_location_list,
			&mut id,
			MapBuilding::new_victory_location
		)?;
		gs.game.victory_location_count += 1;
		let map = &gs.scenario.map;
		let index = ((map.width >> 1) as u32 * y as u32 + ((x as u32 & 0xffff) >> 1)) & 0xffff;
		let t = map.tile(gs, index as i32);
		gs.tiles[t].set_victory_location(id as i16);
		gs.map_buildings[obj].place_victory_location(id, x, y);
		Some(obj)
	}

	/// The radar tower's removal at (x, y), where the tile has one and its list
	/// the building its id names.
	pub fn remove_radar_tower(cx: &mut Cx<'_>, x: i32, y: i32) {
		let gs = &*cx.gs;
		if gs.tiles[tile_at(gs, x, y)].has_radar(0) == 0 {
			return;
		}
		let id = gs.tiles[tile_at(gs, x, y)].get_building();
		if let Some(b) = gs.radar_tower_list.object(i32::from(id)) {
			MapBuilding::remove_radar_tower(cx, b);
		}
	}

	pub fn remove_outpost(cx: &mut Cx<'_>, x: i32, y: i32) {
		let gs = &*cx.gs;
		if gs.tiles[tile_at(gs, x, y)].has_outpost(0) == 0 {
			return;
		}
		let id = gs.tiles[tile_at(gs, x, y)].get_building();
		if let Some(b) = gs.outpost_list.object(i32::from(id)) {
			MapBuilding::remove_outpost(cx, b);
		}
	}
}

impl MapBuilding {
	/// An airbase's airlift of the turn cleared, at its owner's turn.
	pub fn reset_airlift(&mut self) {
		self.airlifted = 0;
	}

	/// The tile's building and the building's overlay bit off its tile, the
	/// game's and the owner's counts one less, its slot of its list freed, and
	/// the owner's sight from it taken away where no other building of its sees
	/// the tile; the tile its road and railroad where the owner lacks their
	/// worker jobs' techs. With `recompute`, the trade net recomputes the
	/// resources.
	pub fn remove_colony(cx: &mut Cx<'_>, building: MapBuildingRef, recompute: bool) {
		let mut dy = 0;
		let mut dx = 0;
		let (owner, x, y, id) = building_fields(cx.gs, building);
		let t = tile_at(cx.gs, x, y);
		cx.gs.tiles[t].set_building(-1);
		player_mut(cx.gs, owner as u32).colony_count -= 1;
		cx.gs.game.colony_count -= 1;
		free_slot(&mut cx.gs.deferred_deletions, &mut cx.gs.colony_list, id);
		let road_tech = scenario::record(&cx.gs.scenario.worker_jobs, ROAD_JOB).required_tech;
		if !Player::has_tech(cx.gs, owner, road_tech) {
			let t = tile_at(cx.gs, x, y);
			clear_overlay(cx, t, ROAD_BIT, x, y);
		}
		let railroad_tech =
			scenario::record(&cx.gs.scenario.worker_jobs, RAILROAD_JOB).required_tech;
		if !Player::has_tech(cx.gs, owner, railroad_tech) {
			let t = tile_at(cx.gs, x, y);
			clear_overlay(cx, t, RAILROAD_BIT, x, y);
		}
		if recompute {
			TradeNet::recompute_resources(cx, false);
		}
		for k in 0..COLONY_TILES {
			let (nx, ny) = neighbour(cx.gs, &mut dx, &mut dy, k, x, y);
			if cx.gs.scenario.map.in_bounds(nx, ny) {
				unsee(cx, owner, nx, ny);
			}
		}
		cx.ui.redraw_map();
	}

	pub fn remove_airbase(cx: &mut Cx<'_>, building: MapBuildingRef, recompute: bool) {
		let mut result = 0;
		let mut result_value = 0;
		airbase_gone(cx, &mut result, &mut result_value, building, recompute);
	}

	/// The airbase given to another owner, or for player 0 removed.
	pub fn transfer_airbase(cx: &mut Cx<'_>, building: MapBuildingRef, player: i32) {
		let mut dy = 0;
		let mut dx = 0;
		if player == 0 {
			MapBuilding::remove_airbase(cx, building, true);
			return;
		}
		let (old, x, y, _) = building_fields(cx.gs, building);
		player_mut(cx.gs, old as u32).airbase_count -= 1;
		player_mut(cx.gs, player as u32).airbase_count += 1;
		// The owner's byte written as a dword.
		cx.gs.map_buildings[building].owner_word = i32::from(player as u8);
		TradeNet::recompute_resources(cx, false);
		for k in 0..COLONY_TILES {
			neighbor_offset(k, &mut dx, &mut dy);
			let map = &cx.gs.scenario.map;
			let nx = map.wrap_x(dx + x);
			let ny = map.wrap_y(dy + y);
			if !map.in_bounds(nx, ny) {
				continue;
			}
			Player::see_by_buildings(cx, player, nx, ny);
			unsee(cx, old, nx, ny);
		}
	}

	/// As remove_colony, and its tiles their radar cover where no other tower
	/// of the owner's covers them.
	pub fn remove_radar_tower(cx: &mut Cx<'_>, building: MapBuildingRef) {
		let mut dy = 0;
		let mut dx = 0;
		let (owner, x, y, id) = building_fields(cx.gs, building);
		let t = tile_at(cx.gs, x, y);
		cx.gs.tiles[t].set_building(-1);
		player_mut(cx.gs, owner as u32).radar_tower_count -= 1;
		cx.gs.game.radar_tower_count -= 1;
		free_slot(
			&mut cx.gs.deferred_deletions,
			&mut cx.gs.radar_tower_list,
			id,
		);
		let t = tile_at(cx.gs, x, y);
		clear_overlay(cx, t, RADAR_BIT, x, y);
		for k in 0..RADAR_TILES {
			let (tx, ty) = neighbour(cx.gs, &mut dx, &mut dy, k, x, y);
			if !cx.gs.scenario.map.in_bounds(tx, ty) {
				continue;
			}
			// Another radar tower of the owner's within 2 of the tile keeps
			// its cover; the tower's own row and column count for none.
			let mut covered = false;
			for n in 1..RADAR_TILES {
				let (nx, ny) = neighbour(cx.gs, &mut dx, &mut dy, n, tx, ty);
				if !cx.gs.scenario.map.in_bounds(nx, ny) || nx == x || ny == y {
					continue;
				}
				let gs = &*cx.gs;
				let t = &gs.tiles[tile_at(gs, nx, ny)];
				if t.has_radar(0) != 0 && gs.tiles[tile_at(gs, nx, ny)].building_owner(gs) == owner
				{
					covered = true;
				}
			}
			if !covered {
				Player::clear_radar_cover(cx.gs, owner, tx, ty);
			}
			unsee(cx, owner, tx, ty);
		}
		cx.ui.redraw_map();
	}

	pub fn remove_outpost(cx: &mut Cx<'_>, building: MapBuildingRef) {
		let mut dy = 0;
		let mut dx = 0;
		let (owner, x, y, id) = building_fields(cx.gs, building);
		let t = tile_at(cx.gs, x, y);
		cx.gs.tiles[t].set_building(-1);
		player_mut(cx.gs, owner as u32).outpost_count -= 1;
		cx.gs.game.outpost_count -= 1;
		free_slot(&mut cx.gs.deferred_deletions, &mut cx.gs.outpost_list, id);
		let t = tile_at(cx.gs, x, y);
		clear_overlay(cx, t, OUTPOST_BIT, x, y);
		let (rings_x, rings_y) =
			outpost_rings(cx.gs, &|gs| gs.tiles[tile_at(gs, x, y)].terrain_type());
		let tiles = (2 * rings_x + 3) * (2 * rings_y + 3);
		for k in 0..tiles {
			let (nx, ny) = neighbour(cx.gs, &mut dx, &mut dy, k, x, y);
			if cx.gs.scenario.map.in_bounds(nx, ny) {
				unsee(cx, owner, nx, ny);
			}
		}
		cx.ui.redraw_map();
	}

	/// A new colony's fields, and its tile's: roads and a railroad, no
	/// airfield, radar tower or outpost; the trade net's resources recomputed
	/// with `recompute`; the owner's sight of the 9 tiles around by its
	/// buildings. The tile's look-ups are the original's inlined ones (the
	/// dummy tile off the map), by the place's words; the neighbours' offsets
	/// go to the `id` and `owner` arguments' slots.
	pub fn place_colony(
		cx: &mut Cx<'_>,
		building: MapBuildingRef,
		id: i32,
		x: i32,
		y: i32,
		owner: i32,
		recompute: bool,
	) {
		let mut id_slot = id;
		let mut owner_slot = owner;
		write_place(&mut cx.gs.map_buildings[building], id, x, y, owner);
		let tile = |gs: &GameState, tx: i16, ty: i16| -> TileRef {
			let map = &gs.scenario.map;
			let index = ((map.width >> 1) as u32 * i32::from(ty) as u32
				+ u32::from(tx as u16 >> 1))
				& 0xffff;
			match &map.tiles {
				Some(tiles) if index < (u32::from(map.tile_count) & 0xffff) => {
					tiles[index as usize]
				}
				_ => gs.dummy_tile,
			}
		};
		let (sx, sy) = (x as i16, y as i16);
		let t = tile(cx.gs, sx, sy);
		Tile::set_flags(
			cx,
			t,
			0,
			ROAD_BIT | RAILROAD_BIT,
			i32::from(sx),
			i32::from(sy),
		);
		let (bx, by) = {
			let b = &cx.gs.map_buildings[building];
			(b.x(), b.y())
		};
		let t = tile(cx.gs, bx, by);
		Tile::clear_flags(
			cx,
			t,
			0,
			AIRFIELD_BIT | RADAR_BIT | OUTPOST_BIT,
			i32::from(bx),
			i32::from(by),
		);
		if recompute {
			TradeNet::recompute_resources(cx, false);
		}
		around(
			cx,
			&mut id_slot,
			&mut owner_slot,
			COLONY_TILES,
			x,
			y,
			|cx, nx, ny| {
				Player::see_by_buildings(cx, owner, nx, ny);
			},
		);
	}

	/// A new airbase's fields and its tile's overlay, and the owner's sight of
	/// the 9 tiles around it by its buildings (and the trade net's resources
	/// with `recompute`). Its airlift of the turn is none. The offsets go to
	/// the id and x arguments' slots.
	pub fn place_airbase(
		cx: &mut Cx<'_>,
		building: MapBuildingRef,
		id: i32,
		x: i32,
		y: i32,
		owner: i32,
		recompute: bool,
	) {
		let mut id_slot = id;
		let mut x_slot = x;
		let b = &mut cx.gs.map_buildings[building];
		write_place(b, id, x, y, owner);
		b.airlifted = 0;
		let t = inline_tile(cx.gs, x, y);
		Tile::set_flags(cx, t, 0, AIRFIELD_BIT, -1, -1);
		if recompute {
			TradeNet::recompute_resources(cx, false);
		}
		around(
			cx,
			&mut id_slot,
			&mut x_slot,
			COLONY_TILES,
			x,
			y,
			|cx, nx, ny| {
				Player::see_by_buildings(cx, owner, nx, ny);
			},
		);
	}

	/// As place_airbase, the owner's sight of 9, 25 or 49 tiles by its terrain:
	/// two rings on a mountain or a volcano, else one more on hills (each
	/// asked of the terrain again). The offsets go to the id argument's slot
	/// and the frame's top.
	pub fn place_outpost(
		cx: &mut Cx<'_>,
		building: MapBuildingRef,
		id: i32,
		x: i32,
		y: i32,
		owner: i32,
	) {
		let mut result = 0;
		let mut id_slot = id;
		write_place(&mut cx.gs.map_buildings[building], id, x, y, owner);
		let terrain = |gs: &GameState| gs.tiles[inline_tile(gs, x, y)].terrain_type();
		let t = terrain(cx.gs);
		let high = t == MOUNTAINS || t == VOLCANO;
		let at = inline_tile(cx.gs, x, y);
		Tile::set_flags(cx, at, 0, OUTPOST_BIT, -1, -1);
		let (rings_x, rings_y) = if high {
			(2, 2)
		} else {
			let rings_y = i32::from(terrain(cx.gs) == HILLS);
			let rings_x = i32::from(terrain(cx.gs) == HILLS);
			(rings_x, rings_y)
		};
		around(
			cx,
			&mut id_slot,
			&mut result,
			(2 * rings_x + 3) * (2 * rings_y + 3),
			x,
			y,
			|cx, nx, ny| Player::see_by_buildings(cx, owner, nx, ny),
		);
	}

	/// As place_airbase, the owner's sight of 25 tiles with their radar cover.
	/// The offsets go to the owner argument's slot and the frame's top.
	pub fn place_radar_tower(
		cx: &mut Cx<'_>,
		building: MapBuildingRef,
		id: i32,
		x: i32,
		y: i32,
		owner: i32,
	) {
		let mut result = 0;
		let mut owner_slot = owner;
		write_place(&mut cx.gs.map_buildings[building], id, x, y, owner);
		let t = inline_tile(cx.gs, x, y);
		Tile::set_flags(cx, t, 0, RADAR_BIT, -1, -1);
		around(
			cx,
			&mut owner_slot,
			&mut result,
			RADAR_TILES,
			x,
			y,
			|cx, nx, ny| {
				Player::set_radar_cover(cx.gs, owner, nx, ny);
				Player::see_by_buildings(cx, owner, nx, ny);
			},
		);
	}

	/// The victory location's fields alone: id, place and -1.
	pub fn place_victory_location(&mut self, id: i32, x: i32, y: i32) {
		write_place(self, id, x, y, -1);
	}
}
