//! The tiles' line-of-sight masks and the players' visibility and
//! exploration of them.

use civ3_base::x86::bit;

use crate::audio_policy::map_music_next_track;
use crate::interface::Screen;
use crate::map::map::neighbor_offset;
use crate::map::{Map, Tile, wrap_coord};
use crate::player::Player;
use crate::source_literals::{direction_next, direction_previous};
use crate::state::{Cx, GameState, map};
use crate::unit::{Unit, find_unit};

const mountains: i32 = 6;
const closing_counts: [i32; 3] = [35, 55, 75];
const within_1: i32 = 9;
const within_2: i32 = 25;
const within_3: i32 = 49;
const searched: i32 = 81;
const first_ring_end: i32 = 9;
const around: i32 = 25;

civ3_base::literal!(ring2_between: [i32; 32] = [
	8, 1, 0, 1, 1, 2, 2, 3, 0, 3, 3, 4, 4, 5, 0, 5, 5, 6, 6, 7, 0, 7, 7, 8, 8, 0, 2, 0, 4, 0, 6, 0
]);

fn id_of(gs: &GameState, player: i32) -> i32 {
	gs.players[player as usize].id
}

fn on_screen(cx: &Cx<'_>, player: i32) -> bool {
	id_of(cx.gs, player) == cx.ui.screen_player()
}

fn redraw(cx: &mut Cx<'_>, x: i32, y: i32) {
	cx.ui.redraw_tile(x, y);
}

fn remember(gs: &mut GameState, player: i32, x: i32, y: i32) {
	let id = id_of(gs, player);
	let t = map::tile_at(gs, x, y);
	let overlays = gs.tiles[t].get_overlays(0) as u8;
	gs.tiles[t].seen_overlays[(id as u32 & 0xff) as usize] = overlays;
}

/// A word of the tile's sight by a player's bit.
type Word = fn(&mut Tile) -> &mut u32;

fn see(cx: &mut Cx<'_>, player: i32, x: i32, y: i32, word: Word) {
	let id = id_of(cx.gs, player);
	let t = map::tile_at(cx.gs, x, y);
	*word(&mut cx.gs.tiles[t]) |= bit(id);
	Player::reveal_tile(cx, player, x, y);
}

fn unsee(cx: &mut Cx<'_>, player: i32, x: i32, y: i32, word: Word) {
	if on_screen(cx, player) {
		redraw(cx, x, y);
	}
	let id = id_of(cx.gs, player);
	let t = map::tile_at(cx.gs, x, y);
	*word(&mut cx.gs.tiles[t]) &= !bit(id);
	remember(cx.gs, player, x, y);
}

fn by_units(t: &mut Tile) -> &mut u32 {
	&mut t.visible[0]
}
fn by_buildings(t: &mut Tile) -> &mut u32 {
	&mut t.visible[1]
}
fn by_territory(t: &mut Tile) -> &mut u32 {
	&mut t.visible[2]
}
fn by_air_recon(t: &mut Tile) -> &mut u32 {
	&mut t.visible_by_recon
}

fn owns_building(gs: &GameState, player: i32, t: &Tile) -> bool {
	t.building_owner(gs) == id_of(gs, player)
}

#[derive(Clone, Copy, PartialEq, Eq)]
struct Place {
	x: i32,
	y: i32,
}

fn step(map: &Map, from: Place, d: i32) -> Place {
	let mut dy_storage = 0;
	let mut dx_storage = 0;
	neighbor_offset(d, &mut dx_storage, &mut dy_storage);
	let mut x = dx_storage + from.x;
	if map.wrap_flags & Map::wraps_x != 0 {
		if x < 0 {
			x += map.width;
		} else if x >= map.width {
			x -= map.width;
		}
	}
	let mut y = dy_storage + from.y;
	if map.wrap_flags & Map::wraps_y != 0 {
		if y < 0 {
			y += map.height;
		} else if y >= map.height {
			y -= map.height;
		}
	}
	Place { x, y }
}

fn on_map(map: &Map, p: Place) -> bool {
	p.x >= 0 && p.x < map.width && p.y >= 0 && p.y < map.height
}

fn terrain(gs: &GameState, p: Place) -> i32 {
	gs.tiles[gs.scenario.map.tile_xy(p.x, p.y)].terrain_type()
}

/// Pairs ordered by second-ring tile indices (9 to 24).
fn between(n: i32, k: u32) -> i32 {
	ring2_between.get()[((n as u32).wrapping_sub(9) * 2 + k) as usize]
}

impl Player {
	pub fn reveal_tile(cx: &mut Cx<'_>, player: i32, x: i32, y: i32) {
		if on_screen(cx, player) {
			let gs = &*cx.gs;
			let here = &gs.tiles[map::tile_at(gs, x, y)];
			let marks = here.has_city()
				|| here.has_goody_hut(0) != 0
				|| here.has_camp(0) != 0
				|| here.has_road(gs, 0) != 0
				|| here.has_railroad(gs, 0) != 0;
			if marks {
				cx.ui.redraw_map();
			}
			redraw(cx, x, y);
			cx.ui.extend_dirty(x, y);
		}
		let id = id_of(cx.gs, player);
		let t = map::tile_at(cx.gs, x, y);
		if cx.gs.tiles[t].explored & bit(id) == 0 {
			cx.gs.tiles[t].explored |= bit(id);
			cx.gs.players[player as usize].tiles_discovered += 1;
			if on_screen(cx, player) {
				cx.ui.refresh_map_view(1);
				for n in closing_counts {
					if cx.gs.players[player as usize].tiles_discovered == n {
						map_music_next_track(cx);
					}
				}
			}
		}
		remember(cx.gs, player, x, y);
	}

	pub fn see_by_units(cx: &mut Cx<'_>, player: i32, x: i32, y: i32) {
		see(cx, player, x, y, by_units);
	}

	pub fn unsee_by_units(cx: &mut Cx<'_>, player: i32, x: i32, y: i32) {
		unsee(cx, player, x, y, by_units);
	}

	pub fn see_by_buildings(cx: &mut Cx<'_>, player: i32, x: i32, y: i32) {
		see(cx, player, x, y, by_buildings);
	}

	pub fn unsee_by_buildings(cx: &mut Cx<'_>, player: i32, x: i32, y: i32) {
		unsee(cx, player, x, y, by_buildings);
	}

	pub fn see_by_territory(cx: &mut Cx<'_>, player: i32, x: i32, y: i32) {
		see(cx, player, x, y, by_territory);
	}

	pub fn unsee_by_territory(cx: &mut Cx<'_>, player: i32, x: i32, y: i32) {
		unsee(cx, player, x, y, by_territory);
	}

	pub fn see_by_air_recon(cx: &mut Cx<'_>, player: i32, x: i32, y: i32) {
		see(cx, player, x, y, by_air_recon);
	}

	pub fn unsee_by_air_recon(cx: &mut Cx<'_>, player: i32, x: i32, y: i32) {
		unsee(cx, player, x, y, by_air_recon);
	}

	pub fn set_radar_cover(gs: &mut GameState, player: i32, x: i32, y: i32) {
		let id = id_of(gs, player);
		let t = map::tile_at(gs, x, y);
		gs.tiles[t].radar_cover |= bit(id);
	}

	pub fn clear_radar_cover(gs: &mut GameState, player: i32, x: i32, y: i32) {
		let id = id_of(gs, player);
		let t = map::tile_at(gs, x, y);
		gs.tiles[t].radar_cover &= !bit(id);
	}

	pub fn building_sees_tile(
		gs: &mut GameState,
		player: i32,
		x: i32,
		y: i32,
		radar_only: bool,
	) -> bool {
		let mut dy_storage = 0;
		let mut dx_storage = 0;
		for n in 0..searched {
			neighbor_offset(n, &mut dx_storage, &mut dy_storage);
			let map = &gs.scenario.map;
			let wraps = map.wrap_flags;
			let nx = wrap_coord(dx_storage + x, map.width, wraps & Map::wraps_x != 0);
			let ny = wrap_coord(dy_storage + y, map.height, wraps & Map::wraps_y != 0);
			if nx < 0 || nx >= map.width || ny < 0 || ny >= map.height {
				continue;
			}
			let t = &gs.tiles[map::tile_at(gs, nx, ny)];
			if n < within_2 && t.has_radar(0) != 0 && owns_building(gs, player, t) {
				return true;
			}
			if radar_only {
				continue;
			}
			if n < within_1
				&& (t.has_colony() || t.has_airfield(0) != 0)
				&& owns_building(gs, player, t)
			{
				return true;
			}
			if t.has_outpost(0) != 0 && owns_building(gs, player, t) {
				if t.terrain_type() == mountains {
					if n < within_3 {
						return true;
					}
				} else if n < within_2 {
					return true;
				}
			}
		}
		false
	}

	/// Re-reads the unit list's last each time round, since update_sight can
	/// change the list.
	pub fn refresh_unit_sight(cx: &mut Cx<'_>, player: i32) {
		let mut i = 0;
		while i <= cx.gs.unit_list.last {
			if let Some(u) = find_unit(&cx.gs.unit_list, i)
				&& cx.gs.units[u].owner == id_of(cx.gs, player)
			{
				Unit::update_sight(cx, u, false, false, false);
			}
			i += 1;
		}
		if !on_screen(cx, player) {
			return;
		}
		if cx.gs.game.player_bits & bit(id_of(cx.gs, player)) != 0 {
			cx.ui.refresh(cx.gs, cx.es, Screen::main_gui);
		}
	}
}

impl Map {
	/// Recomputes the 25-tile line-of-sight mask around (x, y).
	pub fn refresh_tile(gs: &mut GameState, x: i32, y: i32) {
		let t = map::tile_at(gs, x, y);
		gs.tiles[t].sight_mask = 0;
		let centre = Place { x, y };
		for n in 0..around {
			let map = &gs.scenario.map;
			let target = step(map, centre, n);
			if !on_map(map, target) {
				continue;
			}
			if refresh_sees(gs, centre, target, n) {
				let t = map::tile_at(gs, x, y);
				gs.tiles[t].sight_mask |= 1u32 << n;
			}
		}
	}
}

/// Whether a unit at `centre` sees `target`, the n-th tile around it.
fn refresh_sees(gs: &GameState, centre: Place, target: Place, n: i32) -> bool {
	let map = &gs.scenario.map;
	let beyond = |a: Place, d: i32| {
		step(map, a, d) == target
			|| step(map, a, direction_previous.get()[d as usize]) == target
			|| step(map, a, direction_next.get()[d as usize]) == target
	};
	if n < first_ring_end {
		return true;
	}
	for d in 1..first_ring_end {
		let a = step(map, centre, d);
		if !on_map(map, a) {
			continue;
		}
		let t = &gs.tiles[map.tile_xy(a.x, a.y)];
		if t.is_water() != 0 && beyond(a, d) {
			return true;
		}
	}
	if terrain(gs, centre) == Tile::mountains || terrain(gs, centre) == Tile::volcano {
		for d in 1..first_ring_end {
			let a = step(map, centre, d);
			if !on_map(map, a)
				|| terrain(gs, a) == Tile::mountains
				|| terrain(gs, a) == Tile::volcano
			{
				continue;
			}
			if beyond(a, d) {
				return true;
			}
		}
	}
	if terrain(gs, centre) == Tile::hills {
		for d in 1..first_ring_end {
			let a = step(map, centre, d);
			if !on_map(map, a)
				|| terrain(gs, a) == Tile::mountains
				|| terrain(gs, a) == Tile::volcano
				|| terrain(gs, a) == Tile::hills
				|| terrain(gs, a) == Tile::forest
				|| terrain(gs, a) == Tile::jungle
			{
				continue;
			}
			if beyond(a, d) {
				return true;
			}
		}
	}
	if terrain(gs, target) == Tile::mountains || terrain(gs, target) == Tile::volcano {
		for k in 0..2 {
			let a = step(map, centre, between(n, k));
			if !on_map(map, a) || a == centre || terrain(gs, a) == Tile::mountains {
				continue;
			}
			if terrain(gs, a) != Tile::volcano {
				return true;
			}
		}
	}
	if terrain(gs, target) != Tile::hills {
		return false;
	}
	for k in 0..2 {
		let a = step(map, centre, between(n, k));
		if !on_map(map, a)
			|| a == centre
			|| terrain(gs, a) == Tile::mountains
			|| terrain(gs, a) == Tile::hills
			|| terrain(gs, a) == Tile::volcano
			|| terrain(gs, a) == Tile::forest
		{
			continue;
		}
		if terrain(gs, a) != Tile::jungle {
			return true;
		}
	}
	false
}
