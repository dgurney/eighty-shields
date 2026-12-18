//! A generated map: the map's slot 0x74, which calls the generation's steps
//! in order, the new game's call of it under the busy cursor, and the
//! chokepoints marked on the result.
//!
//! The steps are hand-written (map_generation, map_terrain, map_rivers,
//! map_placement) and called directly, as are the two the original calls
//! through the map's vtable (the reset, slot 0x78, and the terrain's fixes,
//! slot 0x80), whose only functions are the base map's, and the progress
//! dialog's step (slot 0xc), the interface's.

use civ3_window::input;

use crate::map::map::neighbor_offset;
use crate::map::{Civ3World, Tile, TileCoords, TileRef, WorldCharacteristics};
use crate::net::multiplayer::is_multiplayer;
use crate::state::{Cx, GameState};

/// The features' bit of a chokepoint, which find_choke_points sets, and bit
/// 22, of a tile that the terrain's fixes keep, which the generation clears
/// after them.
const CHOKEPOINT: u32 = 1 << 23;
const KEPT: u32 = 1 << 22;
/// A part of a landmass that a chokepoint parts from the rest has more than
/// this many tiles, and the rest too.
const PART_MIN: i32 = 25;
/// The progress dialog's steps of a generated map.
const GENERATION_STEPS: u32 = 0x16;

/// A tile's place by its index (the index's low word): its row by `idiv` of
/// the half width, and twice the remainder plus the row's parity.
type Place = TileCoords;

/// x + dx and y + dy, wrapped once where the map wraps that way.
fn wrapped(map: &Civ3World, x: i32, y: i32, dx: i32, dy: i32) -> Place {
	let wraps = map.wrap_flags;
	let mut nx = x + dx;
	let mut ny = y + dy;
	if wraps & Civ3World::WRAPS_X != 0 {
		let width = map.width;
		if nx < 0 {
			nx += width;
		} else if nx >= width {
			nx -= width;
		}
	}
	if wraps & Civ3World::WRAPS_Y != 0 {
		let height = map.height;
		if ny < 0 {
			ny += height;
		} else if ny >= height {
			ny -= height;
		}
	}
	Place { x: nx, y: ny }
}

/// The four tiles that share an edge with a tile, (dx, dy), as the table at
/// 0x0067055c has them.
const EDGE_DX: [i32; 4] = [1, 1, -1, -1];
const EDGE_DY: [i32; 4] = [-1, 1, 1, -1];

fn at_xy(gs: &GameState, x: i32, y: i32) -> TileRef {
	gs.scenario.map.tile_xy(x, y)
}

fn at_index(gs: &GameState, index: u32) -> TileRef {
	gs.scenario.map.tile_unchecked(index as i32)
}

fn landmass_at(gs: &GameState, tile: TileRef) -> i32 {
	i32::from(gs.tiles[tile].continent())
}

fn is_water(gs: &GameState, tile: TileRef) -> bool {
	gs.tiles[tile].is_water()
}

/// A chokepoint's walk of the tiles of a kind: those seen, the queue of
/// their indices, its end and the tiles taken.
struct Walk<'a> {
	seen: &'a mut [bool],
	queued: &'a mut [u16],
	tail: i32,
	size: i32,
}

impl Walk<'_> {
	/// The tile at (qx, qy) taken where it is on the map, of the kind and not
	/// seen.
	fn take(&mut self, gs: &GameState, qx: i32, qy: i32, want_water: bool) {
		let map = &gs.scenario.map;
		if !map.in_bounds(qx, qy) {
			return;
		}
		if is_water(gs, at_xy(gs, qx, qy)) != want_water {
			return;
		}
		let at = map.tile_index(qx, qy);
		if self.seen[at as usize] {
			return;
		}
		self.queued[self.tail as usize] = at as u16;
		self.seen[at as usize] = true;
		self.size += 1;
		self.tail += 1;
	}
}

impl Civ3World {
	/// The map's slot 0x74 (0x005eb580, C3X's Map_impl_generate): the
	/// generation's steps in order, each followed by a step of the progress
	/// dialog. `several_people`: a multiplayer or hotseat game, whose start
	/// locations are spread out; `seafaring`: the players whose civilization is
	/// seafaring, whose start locations are on the coast.
	///
	/// The arrays per landmass and per tile that the regions use are the
	/// map's own, made here and freed after the climate's step; the seed is
	/// stored after the reset, which clears it.
	/// `WorldMap::buildWorld` runs before the Civ3World-specific placement pass.
	pub fn build_base_world(cx: &mut Cx<'_>, seed: i32, several_people: bool, seafaring: i32) {
		Self::build_landscape(cx, seed, Self::build_fresh_water);
		Civ3World::find_starting_locations(
			cx,
			true,
			0,
			if several_people { -1 } else { 1 },
			!several_people,
			seafaring,
		);
		Civ3World::on_progress_change(cx);
	}

	/// Lake placement needs the climate and terrain, and precedes rivers,
	/// resources, and the choice of starting locations.
	pub fn build_landscape(cx: &mut Cx<'_>, seed: i32, make_lakes: impl FnOnce(&mut Cx<'_>)) {
		Civ3World::clear_all(cx, Tile::OCEAN, false);
		cx.gs.scenario.map.seed = seed;
		cx.gs.scenario.map.pick_random_characteristics();
		Civ3World::on_progress_change(cx);
		Civ3World::build_continents(cx);
		if cx.gs.scenario.map.world.final_landmass == WorldCharacteristics::CONTINENTS {
			Civ3World::build_continent_gap(cx);
		}
		Civ3World::on_progress_change(cx);
		Civ3World::build_oceans(cx);
		Civ3World::on_progress_change(cx);
		Civ3World::build_hills(cx);
		Civ3World::on_progress_change(cx);
		let map = &mut cx.gs.scenario.map;
		if map.continent_count() != 0 {
			map.landmass_regions = Some(vec![0; map.continent_count() as u32 as usize]);
		}
		if map.tile_count != 0 {
			map.tile_regions = Some(vec![0xffff; usize::from(map.tile_count)]);
		}
		Civ3World::on_progress_change(cx);
		Civ3World::build_regions(cx.gs);
		Civ3World::on_progress_change(cx);
		Civ3World::finalize_tiles(cx);
		Civ3World::on_progress_change(cx);
		cx.gs.scenario.map.landmass_regions = None;
		cx.gs.scenario.map.tile_regions = None;
		Civ3World::on_progress_change(cx);
		make_lakes(cx);
		Civ3World::on_progress_change(cx);
		Civ3World::build_rivers(cx);
		Civ3World::on_progress_change(cx);
		// Deserts with a river become flood plains.
		for i in 0..i32::from(cx.gs.scenario.map.tile_count) {
			let tile = cx.gs.scenario.map.tile_unchecked(i);
			if cx.gs.tiles[tile].has_river() && cx.gs.tiles[tile].terrain_type() == Tile::DESERT {
				Tile::change_terrain(cx, tile, Tile::FLOOD_PLAIN, -1, -1);
			}
		}
		Civ3World::on_progress_change(cx);
		Civ3World::fix_world(cx);
		for i in 0..i32::from(cx.gs.scenario.map.tile_count) {
			let t = cx.gs.scenario.map.tile_unchecked(i);
			Tile::clear_flags(cx, t, Tile::FEATURES as i32, KEPT, -1, -1);
		}
		Civ3World::on_progress_change(cx);
		Civ3World::place_resources(cx);
		Civ3World::on_progress_change(cx);
		Civ3World::place_goody_huts(cx);
		Civ3World::on_progress_change(cx);
		Civ3World::place_bonus_grassland(cx);
		Civ3World::on_progress_change(cx);
	}

	/// A generated map (0x005d16f0): under the busy cursor, the map generated
	/// from `seed` (timeGetTime() for 0), its chokepoints marked, the tiles
	/// refreshed and the game's array per landmass sized. The progress dialog
	/// of its steps starts where no busy cursor was up, as the scenario's map
	/// (Civ3World::config_loaded_world) has them. A game of several people is a
	/// multiplayer game or a hotseat one.
	pub fn build_world(cx: &mut Cx<'_>, seed: i32, seafaring: i32) {
		let saved = input::cursor();
		input::set_cursor(input::cursor::WAIT);
		let started = !cx.ui.busy();
		if started {
			cx.ui.progress_begin(cx.gs, cx.es, GENERATION_STEPS);
		}
		let several_people = is_multiplayer(cx.gs) || cx.gs.game.is_offline_mp != 0;
		let seed = if seed == 0 {
			civ3_core::timer::milliseconds() as i32
		} else {
			seed
		};
		Civ3World::build_base_world(cx, seed, several_people, seafaring);
		Civ3World::find_choke_points(cx);
		Civ3World::on_progress_change(cx);
		for i in 0..i32::from(cx.gs.scenario.map.tile_count) {
			let coords = cx.gs.scenario.map.tile_coords(i, "map_generate_world");
			Civ3World::refresh_tile(cx.gs, coords.x & 0xffff, coords.y & 0xffff);
		}
		Civ3World::on_progress_change(cx);
		cx.ui.redraw_screen();
		let landmasses = cx.gs.scenario.map.continent_count();
		cx.gs.game.init_continents(landmasses);
		Civ3World::on_progress_change(cx);
		if started {
			cx.ui.end_busy(cx.gs, cx.es);
		}
		input::set_cursor(saved);
	}

	/// The chokepoints (0x005d3100): bit 23 of the features of each tile
	/// without which its landmass would fall apart into parts of more than 25
	/// tiles.
	///
	/// For each tile whose landmass differs on two or more of the four tiles
	/// that share an edge with it (or they are off the map), but for pairs of
	/// them whose corner tile between is of its landmass: from each of its
	/// eight neighbours of its landmass in turn, the tiles of its kind (land
	/// by the eight neighbours, water by the four) reached without it, which
	/// the tiles reached from the neighbours before it have no part in. Where
	/// that part has more than 25 tiles and fewer than the landmass's less 25,
	/// the tile is a chokepoint.
	pub fn find_choke_points(cx: &mut Cx<'_>) {
		let tile_count = u32::from(cx.gs.scenario.map.tile_count);
		let mut seen = vec![false; tile_count as usize];
		let mut queued = vec![0u16; tile_count as usize];
		for index in 0..tile_count {
			let gs = &*cx.gs;
			let map = &gs.scenario.map;
			let coords = map.tile_coords(index as i32, "map_mark_chokepoints");
			let landmass = landmass_at(gs, at_index(gs, index));
			let x = coords.x & 0xffff;
			let y = coords.y & 0xffff;
			// The edges whose tile is off the map or of another landmass, the
			// places compared by their low words.
			let apart: [bool; 4] = std::array::from_fn(|k| {
				let n = wrapped(map, x, y, EDGE_DX[k], EDGE_DY[k]);
				let (nx, ny) = (n.x & 0xffff, n.y & 0xffff);
				!(nx < map.width
					&& ny < map.height
					&& landmass_at(gs, at_xy(gs, nx, ny)) == landmass)
			});
			let mut edges = apart.iter().filter(|&&edge| edge).count();
			if edges < 2 {
				continue;
			}
			// Two such edges meet at a corner: east, south, west and north.
			let corner_apart = |px: i32, py: i32| {
				!map.in_bounds(px, py) || landmass_at(gs, at_xy(gs, px, py)) != landmass
			};
			if apart[0] && apart[1] && corner_apart(x + 2, y) {
				edges -= 1;
			}
			if apart[1] && apart[2] && corner_apart(x, y + 2) {
				edges -= 1;
			}
			if apart[2] && apart[3] && corner_apart(x - 2, y) {
				edges -= 1;
			}
			if apart[3] && apart[0] && corner_apart(x, y - 2) {
				edges -= 1;
			}
			if edges < 2 {
				continue;
			}
			seen.fill(false);
			seen[index as usize] = true;
			let water = is_water(gs, at_index(gs, index));
			for n in 1..9 {
				let gs = &*cx.gs;
				let map = &gs.scenario.map;
				let (dx, dy) = neighbor_offset(n);
				let start = wrapped(map, x, y, dx, dy);
				if !map.in_bounds(start.x, start.y) {
					continue;
				}
				if landmass_at(gs, at_xy(gs, start.x, start.y)) != landmass {
					continue;
				}
				// A walk, breadth first, through a queue of tile indices from
				// the neighbour, which it takes whether it is visited or not.
				let first = map.tile_index(start.x, start.y);
				queued[0] = first as u16;
				seen[first as usize] = true;
				let mut head = 0i32;
				let mut walk = Walk {
					seen: &mut seen,
					queued: &mut queued,
					tail: 1,
					size: 1,
				};
				loop {
					let q = map.tile_coords(
						i32::from(walk.queued[head as usize]),
						"map_mark_chokepoints",
					);
					head += 1;
					let qx = q.x & 0xffff;
					let qy = q.y & 0xffff;
					if water {
						for (&ex, &ey) in EDGE_DX.iter().zip(&EDGE_DY) {
							let e = wrapped(map, qx, qy, ex, ey);
							walk.take(gs, e.x, e.y, true);
						}
					} else {
						for m in 1..9 {
							let (ox, oy) = neighbor_offset(m);
							let e = wrapped(map, qx, qy, ox, oy);
							walk.take(gs, e.x, e.y, false);
						}
					}
					if walk.tail <= head {
						break;
					}
				}
				let size = walk.size;
				if size <= PART_MIN {
					continue;
				}
				let whole = gs.continents[map.continent(landmass)].tile_count;
				if size < whole - PART_MIN {
					let t = at_index(gs, index);
					Tile::set_flags(cx, t, Tile::FEATURES as i32, CHOKEPOINT, -1, -1);
					break;
				}
			}
		}
	}
}

#[cfg(test)]
pub(crate) mod tests;
