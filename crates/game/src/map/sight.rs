//! The tiles' line-of-sight masks and the players' visibility and
//! exploration of them.

use civ3_base::x86::bit;

use crate::audio_policy::update_build_music;
use crate::interface::Screen;
use crate::map::map::neighbor_offset;
use crate::map::{Civ3World, Tile, TileRef, wrap_coord};
use crate::player::Leader;
use crate::source_literals::{DIRECTION_NEXT, DIRECTION_PREVIOUS};
use crate::state::{Cx, GameState, map};
use crate::unit::{Unit, find_unit};

const MOUNTAINS: i32 = 6;
const CLOSING_COUNTS: [i32; 3] = [35, 55, 75];
const WITHIN_1: i32 = 9;
const WITHIN_2: i32 = 25;
const WITHIN_3: i32 = 49;
const SEARCHED: i32 = 81;

// First-ring directions leading to each second-ring tile (9..25). Zero
// pads a single path, since direction zero is the centre itself.
const RING2_BETWEEN: [[i32; 2]; 16] = [
	[8, 1],
	[0, 1],
	[1, 2],
	[2, 3],
	[0, 3],
	[3, 4],
	[4, 5],
	[0, 5],
	[5, 6],
	[6, 7],
	[0, 7],
	[7, 8],
	[8, 0],
	[2, 0],
	[4, 0],
	[6, 0],
];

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
	remember_overlays(gs, id, t);
}

fn remember_overlays(gs: &mut GameState, id: i32, tile: TileRef) {
	let overlays = gs.tiles[tile].overlays(0) as u8;
	gs.tiles[tile].seen_overlays[(id as u32 & 0xff) as usize] = overlays;
}

fn discover(gs: &mut GameState, player: i32, tile: TileRef) -> bool {
	let mask = bit(id_of(gs, player));
	if gs.tiles[tile].explored & mask != 0 {
		return false;
	}
	gs.tiles[tile].explored |= mask;
	gs.players[player as usize].tiles_discovered += 1;
	true
}

/// A word of the tile's sight by a player's bit.
type Word = fn(&mut Tile) -> &mut u32;

fn see(cx: &mut Cx<'_>, player: i32, x: i32, y: i32, word: Word) {
	let id = id_of(cx.gs, player);
	let t = map::tile_at(cx.gs, x, y);
	*word(&mut cx.gs.tiles[t]) |= bit(id);
	Leader::reveal_tile(cx, player, x, y);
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

fn by_units(tile: &mut Tile) -> &mut u32 {
	&mut tile.visible[0]
}
fn by_buildings(tile: &mut Tile) -> &mut u32 {
	&mut tile.visible[1]
}
fn by_territory(tile: &mut Tile) -> &mut u32 {
	&mut tile.visible[2]
}
fn by_air_recon(tile: &mut Tile) -> &mut u32 {
	&mut tile.visible_by_recon
}

fn owns_building(gs: &GameState, player: i32, tile: &Tile) -> bool {
	tile.satellite_owner(gs) == id_of(gs, player)
}

#[derive(Clone, Copy, PartialEq, Eq)]
struct Place {
	x: i32,
	y: i32,
}

fn step(map: &Civ3World, from: Place, d: i32) -> Place {
	let (dx_storage, dy_storage) = neighbor_offset(d);
	let mut x = dx_storage + from.x;
	if map.wrap_flags & Civ3World::WRAPS_X != 0 {
		if x < 0 {
			x += map.width;
		} else if x >= map.width {
			x -= map.width;
		}
	}
	let mut y = dy_storage + from.y;
	if map.wrap_flags & Civ3World::WRAPS_Y != 0 {
		if y < 0 {
			y += map.height;
		} else if y >= map.height {
			y -= map.height;
		}
	}
	Place { x, y }
}

fn on_map(map: &Civ3World, place: Place) -> bool {
	place.x >= 0 && place.x < map.width && place.y >= 0 && place.y < map.height
}

fn terrain(gs: &GameState, place: Place) -> i32 {
	gs.tiles[gs.scenario.map.tile_xy(place.x, place.y)].terrain_type()
}

impl Leader {
	pub fn reveal_tile(cx: &mut Cx<'_>, player: i32, x: i32, y: i32) {
		if on_screen(cx, player) {
			let gs = &*cx.gs;
			let here = &gs.tiles[map::tile_at(gs, x, y)];
			let marks = here.has_city()
				|| here.has_goody_hut(0)
				|| here.has_barbarian_camp(0)
				|| here.has_road(gs, 0)
				|| here.has_railroad(gs, 0);
			if marks {
				cx.ui.redraw_map();
			}
			redraw(cx, x, y);
			cx.ui.extend_dirty(x, y);
		}
		let t = map::tile_at(cx.gs, x, y);
		if discover(cx.gs, player, t) && on_screen(cx, player) {
			cx.ui.refresh_minimap(1);
			for n in CLOSING_COUNTS {
				if cx.gs.players[player as usize].tiles_discovered == n {
					update_build_music(cx);
				}
			}
		}
		remember(cx.gs, player, x, y);
	}

	/// An off-screen map exchange has no redraws or discovery music,
	/// but it updates the improvements even on previously explored tiles.
	pub(crate) fn reveal_off_screen(gs: &mut GameState, player: i32, tile: TileRef) {
		discover(gs, player, tile);
		remember_overlays(gs, id_of(gs, player), tile);
	}

	/// When both writes would be redundant and there is no redraw,
	/// losing this unit's sight cannot depend on other nearby units.
	pub(crate) fn already_unseen_by_units(cx: &Cx<'_>, player: i32, x: i32, y: i32) -> bool {
		let id = id_of(cx.gs, player);
		let tile = &cx.gs.tiles[map::tile_at(cx.gs, x, y)];
		id != cx.ui.screen_player()
			&& tile.visible[0] & bit(id) == 0
			&& tile.seen_overlays[(id as u32 & 0xff) as usize] == tile.overlays(0) as u8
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

	pub fn set_tower_combat_bonus(gs: &mut GameState, player: i32, x: i32, y: i32) {
		let id = id_of(gs, player);
		let t = map::tile_at(gs, x, y);
		gs.tiles[t].radar_cover |= bit(id);
	}

	pub fn clear_tower_combat_bonus(gs: &mut GameState, player: i32, x: i32, y: i32) {
		let id = id_of(gs, player);
		let t = map::tile_at(gs, x, y);
		gs.tiles[t].radar_cover &= !bit(id);
	}

	pub fn satellite_spot_check(
		gs: &mut GameState,
		player: i32,
		x: i32,
		y: i32,
		radar_only: bool,
	) -> bool {
		for n in 0..SEARCHED {
			let (dx_storage, dy_storage) = neighbor_offset(n);
			let map = &gs.scenario.map;
			let wraps = map.wrap_flags;
			let nx = wrap_coord(dx_storage + x, map.width, wraps & Civ3World::WRAPS_X != 0);
			let ny = wrap_coord(dy_storage + y, map.height, wraps & Civ3World::WRAPS_Y != 0);
			if nx < 0 || nx >= map.width || ny < 0 || ny >= map.height {
				continue;
			}
			let tile = &gs.tiles[map::tile_at(gs, nx, ny)];
			if n < WITHIN_2 && tile.has_radar(0) && owns_building(gs, player, tile) {
				return true;
			}
			if radar_only {
				continue;
			}
			if n < WITHIN_1
				&& (tile.has_colony() || tile.has_airfield(0))
				&& owns_building(gs, player, tile)
			{
				return true;
			}
			if tile.has_outpost(0) && owns_building(gs, player, tile) {
				if tile.terrain_type() == MOUNTAINS {
					if n < WITHIN_3 {
						return true;
					}
				} else if n < WITHIN_2 {
					return true;
				}
			}
		}
		false
	}

	/// Re-reads the unit list's last each time round, since spot_all can
	/// change the list.
	pub fn spot_all_units(cx: &mut Cx<'_>, player: i32) {
		let mut i = 0;
		while i <= cx.gs.unit_list.last {
			if let Some(unit) = find_unit(&cx.gs.unit_list, i)
				&& cx.gs.units[unit].owner == id_of(cx.gs, player)
			{
				Unit::spot_all(cx, unit, false, false, false);
			}
			i += 1;
		}
		if !on_screen(cx, player) {
			return;
		}
		if cx.gs.game.active_players & bit(id_of(cx.gs, player)) != 0 {
			cx.ui.refresh(cx.gs, cx.es, Screen::GameInterface);
		}
	}
}

impl Civ3World {
	/// Recomputes the 25-tile line-of-sight mask around (x, y).
	pub fn refresh_tile(gs: &mut GameState, x: i32, y: i32) {
		let t = map::tile_at(gs, x, y);
		let map = &gs.scenario.map;
		let centre = Place { x, y };
		let mut mask = 0;
		for n in 0..WITHIN_2 {
			let target = step(map, centre, n);
			if on_map(map, target) && (n < WITHIN_1 || refresh_sees(gs, centre, target, n)) {
				mask |= 1u32 << n;
			}
		}
		gs.tiles[t].sight_mask = mask;
	}
}

fn sees_over(endpoint: i32, middle: i32) -> bool {
	match middle {
		Tile::MOUNTAINS | Tile::VOLCANO => false,
		Tile::HILLS | Tile::FOREST | Tile::JUNGLE => {
			matches!(endpoint, Tile::MOUNTAINS | Tile::VOLCANO)
		}
		_ => matches!(endpoint, Tile::MOUNTAINS | Tile::VOLCANO | Tile::HILLS),
	}
}

/// The original searches outward from the centre but uses the direction
/// table looking back from the target. Both find the same paths unless
/// wrapping makes distinct second-ring offsets coincide.
fn refresh_sees(gs: &GameState, centre: Place, target: Place, n: i32) -> bool {
	let map = &gs.scenario.map;
	let from = terrain(gs, centre);
	let to = terrain(gs, target);
	for d in RING2_BETWEEN[(n - WITHIN_1) as usize] {
		if d == 0 {
			continue;
		}
		let a = step(map, centre, d);
		if !on_map(map, a) || a == centre {
			continue;
		}
		let tile = &gs.tiles[map.tile_xy(a.x, a.y)];
		let middle = tile.terrain_type();
		if tile.is_water() || sees_over(from, middle) || sees_over(to, middle) {
			return true;
		}
	}
	// The second ring spans offsets -4..=4 along either axis.
	if map.width <= 8 || map.height <= 8 {
		for d in 1..WITHIN_1 {
			let a = step(map, centre, d);
			if !on_map(map, a) {
				continue;
			}
			let tile = &gs.tiles[map.tile_xy(a.x, a.y)];
			if (tile.is_water() || sees_over(from, tile.terrain_type()))
				&& (step(map, a, d) == target
					|| step(map, a, DIRECTION_PREVIOUS[d as usize]) == target
					|| step(map, a, DIRECTION_NEXT[d as usize]) == target)
			{
				return true;
			}
		}
	}
	false
}

#[test]
fn second_ring_paths_match_outward_steps() {
	for (i, paths) in RING2_BETWEEN.iter().enumerate() {
		let target = neighbor_offset(WITHIN_1 + i as i32);
		for d in 1..WITHIN_1 {
			let (x, y) = neighbor_offset(d);
			let reaches = [
				d,
				DIRECTION_PREVIOUS[d as usize],
				DIRECTION_NEXT[d as usize],
			]
			.into_iter()
			.any(|next| {
				let (dx, dy) = neighbor_offset(next);
				(x + dx, y + dy) == target
			});
			assert_eq!(paths.contains(&d), reaches, "target {target:?} via {d}");
		}
	}
}
