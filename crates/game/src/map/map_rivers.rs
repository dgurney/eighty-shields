//! Map generation's lakes and rivers: a lake on each large landmass without
//! fresh water, then the rivers, traced from the coast inland edge by edge,
//! and the bits of the tiles' corners that they cross.
//!
//! Each step seeds a random generator from the map's seed, and so do the
//! river's appeal of a tile and its forks, each from the map's seed and the
//! tile's index, so that a tile or a corner draws the same wherever a course
//! asks for it. Rivers trace edges on a grid of half tiles: tile (x, y) is at
//! (2x, 2y), its corners at (2x +- 2, 2y) and (2x, 2y +- 2), its edges'
//! middles at (2x +- 1, 2y +- 1).

use civ3_base::x86::{divide_error, wrapping_abs};

use crate::biq::terrain::TerrainInfo;
use crate::map::map::neighbor_offset;
use crate::map::{Civ3World, Tile, TileCoords, TileRef};
use crate::random::Civ3Random;
use crate::state::{Cx, GameState};

/// The steps along the four directions of a river's course on the grid of
/// half tiles: north-east, south-east, south-west and north-west. They are
/// the landmasses' search's steps to the four tiles that share an edge with
/// a tile (the image's 0x0067055c and its dy at +0x10), which the original
/// reads here too.
const STEP_X: [i32; 4] = [1, 1, -1, -1];
const STEP_Y: [i32; 4] = [-1, 1, 1, -1];

/// The direction a quarter turn to the left and to the right, as the
/// original's signed remainders give them.
fn left_of(d: i32) -> i32 {
	(d + 3) % 4
}
fn right_of(d: i32) -> i32 {
	(d + 1) % 4
}

type Place = TileCoords;

/// The index of the tile at a place, as a word: of the low word of x.
fn index_of(map: &Civ3World, x: i32, y: i32) -> u16 {
	((map.width >> 1) as u32 * y as u32 + ((x as u32 & 0xffff) >> 1)) as u16
}

/// (x, y) wrapped once where the map wraps that way.
fn wrapped(map: &Civ3World, mut x: i32, mut y: i32) -> Place {
	let wraps = map.wrap_flags;
	if wraps & Civ3World::WRAPS_X != 0 {
		let width = map.width;
		if x < 0 {
			x += width;
		} else if x >= width {
			x -= width;
		}
	}
	if wraps & Civ3World::WRAPS_Y != 0 {
		let height = map.height;
		if y < 0 {
			y += height;
		} else if y >= height {
			y -= height;
		}
	}
	Place { x, y }
}

fn on_map(map: &Civ3World, place: Place) -> bool {
	map.in_bounds(place.x, place.y)
}

/// The same of the low words of a place, which the rivers' step compares.
fn low_words_on_map(map: &Civ3World, place: Place) -> bool {
	((place.x as u32 & 0xffff) as i32) < map.width
		&& ((place.y as u32 & 0xffff) as i32) < map.height
}

/// The offset of the n-th tile around one (neighbor_offset).
fn offset_of(n: i32) -> Place {
	let (dx_at, dy_at) = neighbor_offset(n);
	Place { x: dx_at, y: dy_at }
}

fn tile_xy_of(gs: &GameState, place: Place) -> TileRef {
	gs.scenario.map.tile_xy(place.x, place.y)
}

fn tile_by_index(gs: &GameState, index: u32) -> TileRef {
	gs.scenario.map.tile_unchecked(index as i32)
}

fn has_river(gs: &GameState, tile: TileRef) -> bool {
	gs.tiles[tile].has_river()
}

fn rivers_of(gs: &GameState, tile: TileRef) -> u8 {
	gs.tiles[tile].rivers()
}

fn is_water(gs: &GameState, tile: TileRef) -> bool {
	gs.tiles[tile].is_water()
}

fn terrain_of(gs: &GameState, tile: TileRef) -> i32 {
	gs.tiles[tile].terrain_type()
}

/// The terrain set at the tile, which tells the map's display nothing (x and
/// y -1).
fn set_terrain(cx: &mut Cx<'_>, tile: TileRef, terrain: i32) {
	Tile::change_terrain(cx, tile, terrain, -1, -1);
}

fn draw(rng: &mut Civ3Random, limit: u32) -> i32 {
	rng.draw(limit) & 0xffff
}

fn steps(rng: &mut Civ3Random, n: i32) {
	for _ in 0..n {
		rng.step();
	}
}

/// A tile's generator: the map's seed plus the tile's index times `factor`,
/// stepped four times.
fn seed_at(rng: &mut Civ3Random, map: &Civ3World, x: i32, y: i32, factor: u32) {
	rng.state = (map.seed as u32).wrapping_add(u32::from(index_of(map, x, y)).wrapping_mul(factor));
	steps(rng, 4);
}

/// The tile beside the place (x, y) on the grid of half tiles, `steps` steps
/// of `direction` from it: the half of each coordinate, towards zero.
fn beside(x: i32, y: i32, direction: i32, steps: i32) -> Place {
	Place {
		x: (x + STEP_X[direction as usize] * steps) / 2,
		y: (y + STEP_Y[direction as usize] * steps) / 2,
	}
}

/// The tile north of the corner (x, y) of the grid, where a river that ends
/// there has its source: mountains, set without the map's check of the
/// place. A river's corner touches the land tiles of its edge, which are
/// never on the first row: the generation's land leaves it water.
fn make_source(cx: &mut Cx<'_>, x: i32, y: i32) {
	let p = wrapped(&cx.gs.scenario.map, x / 2, y / 2 - 1);
	let t = tile_xy_of(cx.gs, p);
	set_terrain(cx, t, Tile::MOUNTAINS);
}

/// The four tiles around the corner south of the tile (x, y): it, the tiles
/// south-west and south-east of it and the tile south of it.
fn around_corner(map: &Civ3World, x: i32, y: i32, k: u32) -> Place {
	wrapped(
		map,
		x + ((k >> 1) as i32 - (k & 1) as i32),
		y + ((k + 1) >> 1) as i32,
	)
}

/// The TERR record of a tile's terrain (the map's query_scenario_data), of its
/// base where its terrain_after_worker_job is not -1. The lakes' step looks it up for
/// each tile it tests, and reads nothing of it: the irrigation bonus that it
/// tests looks the terrain up itself.
fn look_up_terrain(gs: &GameState, place: Place, record_at: &mut Option<i32>) {
	let by_base = gs.tiles[tile_xy_of(gs, place)].terrain_after_worker_job(gs) != -1;
	let tile = &gs.tiles[tile_xy_of(gs, place)];
	let terrain = if by_base {
		tile.base_terrain()
	} else {
		tile.terrain_type()
	};
	Civ3World::query_scenario_data(gs, TerrainInfo::TAG, terrain, Some(record_at));
}

fn irrigation_bonus(gs: &GameState, tile: TileRef) -> i32 {
	gs.tiles[tile].irrigation_bonus(gs)
}

impl Civ3World {
	pub fn add_river(cx: &mut Cx<'_>, x: i32, y: i32, ne_sw: bool) {
		let side = i32::from(ne_sw);
		let a = beside(x, y, side, 1);
		let b = beside(x, y, side + 2, 1);
		if on_map(&cx.gs.scenario.map, a) {
			let t = tile_xy_of(cx.gs, a);
			Tile::add_rivers(cx, t, if ne_sw { 0x80 } else { 0x20 });
		}
		if on_map(&cx.gs.scenario.map, b) {
			let t = tile_xy_of(cx.gs, b);
			Tile::add_rivers(cx, t, if ne_sw { 0x08 } else { 0x02 });
		}
	}

	pub fn delete_river(cx: &mut Cx<'_>, x: i32, y: i32, ne_sw: bool) {
		let side = i32::from(ne_sw);
		let a = beside(x, y, side, 1);
		let b = beside(x, y, side + 2, 1);
		if on_map(&cx.gs.scenario.map, a) {
			let t = tile_xy_of(cx.gs, a);
			Tile::clear_rivers(cx, t, if ne_sw { 0x80 } else { 0x20 });
		}
		if on_map(&cx.gs.scenario.map, b) {
			let t = tile_xy_of(cx.gs, b);
			Tile::clear_rivers(cx, t, if ne_sw { 0x08 } else { 0x02 });
		}
	}

	/// Phase one asks the landmass's tiles in their order whether they have
	/// fresh water; phases two and three take its tiles in a shuffled order
	/// (drawn once for the whole map) and stop at the first that suits.
	pub fn build_fresh_water(cx: &mut Cx<'_>) {
		let mut rng = Civ3Random::default();
		let mut record_at: Option<i32> = None;
		let count = i32::from(cx.gs.scenario.map.tile_count);
		let mut order: Vec<u32> = vec![0; count as usize];
		rng.state = (cx.gs.scenario.map.seed as u32).wrapping_add(0x7c0);
		steps(&mut rng, 3);
		for i in 0..count {
			order[i as usize] = i as u32;
		}
		for i in 0..count as u32 {
			let j = draw(&mut rng, count as u32 - i) as u32 + i;
			if j == i {
				continue;
			}
			order.swap(i as usize, j as usize);
		}

		// Whether every tile around the tile at the place (the tile and its
		// eight neighbours), of those on the map, passes.
		let all_around = |gs: &GameState, p: Place, passes: &dyn Fn(&GameState, Place) -> bool| {
			let x = p.x & 0xffff;
			let y = p.y & 0xffff;
			for n in 0..9 {
				let offset = offset_of(n);
				let q = wrapped(&gs.scenario.map, x + offset.x, y + offset.y);
				if on_map(&gs.scenario.map, q) && !passes(gs, q) {
					return false;
				}
			}
			true
		};
		// A lake at the first tile of the landmass in the shuffled order
		// without rivers whose tiles around pass.
		let lake = |cx: &mut Cx<'_>, landmass: i32, passes: &dyn Fn(&GameState, Place) -> bool| {
			for i in 0..i32::from(cx.gs.scenario.map.tile_count) {
				let gs = &*cx.gs;
				let p = gs
					.scenario
					.map
					.tile_coords(order[i as usize] as i32, "map_make_lakes");
				if i32::from(gs.tiles[tile_xy_of(gs, p)].continent()) != landmass {
					continue;
				}
				if rivers_of(gs, tile_xy_of(gs, p)) != 0 {
					continue;
				}
				if !all_around(gs, p, passes) {
					continue;
				}
				let t = tile_xy_of(gs, p);
				set_terrain(cx, t, Tile::COAST);
				return true;
			}
			false
		};

		let mut k = 0;
		while k < cx.gs.scenario.map.continent_count() {
			let size = cx.gs.continents[cx.gs.scenario.map.continent(k)].tile_count;
			if size < 75 {
				k += 1;
				continue;
			}
			let mut watered = false;
			for i in 0..i32::from(cx.gs.scenario.map.tile_count) {
				let coords = cx.gs.scenario.map.tile_coords(i, "map_make_lakes");
				if i32::from(cx.gs.tiles[tile_xy_of(cx.gs, coords)].continent()) != k {
					continue;
				}
				if !Civ3World::on_lake_or_river(
					cx.gs,
					(coords.x as u32 & 0xffff) as i32,
					(coords.y as u32 & 0xffff) as i32,
				) {
					continue;
				}
				look_up_terrain(cx.gs, coords, &mut record_at);
				if irrigation_bonus(cx.gs, tile_xy_of(cx.gs, coords)) > 0 {
					watered = true;
					break;
				}
			}
			if !watered {
				let made = lake(cx, k, &|gs, q| {
					let mut record_at = None;
					look_up_terrain(gs, q, &mut record_at);
					!is_water(gs, tile_xy_of(gs, q)) && irrigation_bonus(gs, tile_xy_of(gs, q)) != 0
				});
				if !made {
					lake(cx, k, &|gs, q| !is_water(gs, tile_xy_of(gs, q)));
				}
			}
			k += 1;
		}
		Civ3World::find_continents(cx.gs);
	}

	/// The starts are kept in 256 slots, a run of them for each landmass (by
	/// its share, the runs in the landmasses' order) with their scores, the
	/// best first. A start takes the place after the first of its landmass's
	/// whose score is below its own, the slots after it moving down one and
	/// the last dropped: the original's search leaves its index one past the
	/// slot it found. A slot without a start holds tile 0, which the test of
	/// the starts' distance takes as one.
	pub fn build_rivers(cx: &mut Cx<'_>) {
		let mut rng = Civ3Random::default();
		let landmasses = cx.gs.scenario.map.continent_count();
		let mut shares = vec![0u8; landmasses.max(0) as usize];
		let mut order = vec![0u16; usize::from(cx.gs.scenario.map.tile_count)];
		let tiles = u32::from(cx.gs.scenario.map.tile_count);
		let rivers = (tiles * 75) as i32 / 5000;
		let mut budget = rivers.clamp(0, 256);
		rng.state = (cx.gs.scenario.map.seed as u32).wrapping_add(0x87b01);
		let mut i = 0u32;
		while (i as u16) < cx.gs.scenario.map.tile_count {
			order[(i & 0xffff) as usize] = i as u16;
			i += 1;
		}
		let mut scores = [0u16; 256];
		let mut starts = [0u16; 256];
		let mut i = 0u32;
		while (i as u16) < cx.gs.scenario.map.tile_count {
			let at = i & 0xffff;
			let j = draw(&mut rng, u32::from(cx.gs.scenario.map.tile_count) - i) as u32 + at;
			i += 1;
			if j == at {
				continue;
			}
			order.swap(at as usize, j as usize);
		}

		// The shares: one river for each landmass of 37 tiles or more, the
		// rest of the budget by the landmasses' sizes from the last but the
		// first, which gets what is left; then the end of each landmass's run
		// of slots, up to the first landmass without one.
		let size_of =
			|gs: &GameState, k: u32| gs.continents[gs.scenario.map.continent(k as i32)].tile_count;
		let mut total = 0i32;
		let mut k = 0u32;
		while ((k & 0xffff) as i32) < cx.gs.scenario.map.continent_count() {
			let size = size_of(cx.gs, k & 0xffff);
			shares[(k & 0xffff) as usize] = u8::from(size >= 37);
			total += size;
			budget -= i32::from(shares[(k & 0xffff) as usize]);
			k += 1;
		}
		let last = cx.gs.scenario.map.continent_count() - 1;
		if last as u16 >= 1 {
			let mut k = last as u32 & 0xffff;
			while k != 0 {
				let size = size_of(cx.gs, k);
				let divisor = (total as u32 & 0xffff) as i32;
				if divisor == 0 {
					divide_error("Civ3World::build_rivers");
				}
				let part = size * budget / divisor;
				shares[k as usize] =
					(u32::from(shares[k as usize]).wrapping_add(part as u32)) as u8;
				budget -= part;
				total -= size;
				k -= 1;
			}
		}
		shares[0] = (u32::from(shares[0]).wrapping_add(budget as u32)) as u8;
		let mut k = 1u32;
		while ((k & 0xffff) as i32) < cx.gs.scenario.map.continent_count() {
			let v = u32::from(shares[(k & 0xffff) as usize]);
			if v == 0 {
				break;
			}
			shares[(k & 0xffff) as usize] =
				(u32::from(shares[((k & 0xffff) - 1) as usize]) + v) as u8;
			k += 1;
		}
		let share = |k: u32| u32::from(shares[k as usize]);

		// The starts: corners where the coast meets the land (two of the four
		// tiles around it water, on one side), scored by the land of the
		// tile's landmass within 5 tiles of it, more for the nearer and for
		// jungles and marshes.
		let mut i = 0u32;
		while (i as u16) < cx.gs.scenario.map.tile_count {
			let slot = order[(i & 0xffff) as usize];
			i += 1;
			let map = &cx.gs.scenario.map;
			let landmass =
				|gs: &GameState| gs.tiles[tile_by_index(gs, u32::from(slot))].continent();
			if share(i32::from(landmass(cx.gs)) as u32) == 0 {
				continue;
			}
			let here = map.tile_coords(i32::from(slot), "map_make_rivers");
			let x = here.x & 0xffff;
			let y = here.y & 0xffff;
			let mut water = [false; 4];
			let mut waters = 0;
			let mut k = 0;
			while k < 4 {
				let q = around_corner(map, x, y, k as u32);
				if !low_words_on_map(map, q) {
					break;
				}
				if is_water(cx.gs, tile_xy_of(cx.gs, q)) {
					water[k] = true;
					waters += 1;
				}
				k += 1;
			}
			if k < 4 || waters != 2 || water[0] == water[3] {
				continue;
			}

			let mut score = 0i32;
			for n in 0..121 {
				let offset = offset_of(n);
				let q = wrapped(map, x + offset.x, y + offset.y);
				if !low_words_on_map(map, q) {
					continue;
				}
				if cx.gs.tiles[tile_xy_of(cx.gs, q)].continent() as u16 != landmass(cx.gs) as u16 {
					continue;
				}
				score += 8;
				let terrain = terrain_of(cx.gs, tile_xy_of(cx.gs, q)) as u32;
				if terrain > Tile::VOLCANO as u32 {
					continue;
				}
				// Each ring nearer adds more: 25, 9 and 1 tiles are the rings
				// within 2 and 1 and the tile itself.
				let (mut near, mut nearer, mut at) = (8, 16, 32);
				if terrain == Tile::JUNGLE as u32 {
					(near, nearer, at) = (16, 32, 64);
				} else if terrain == Tile::MARSH as u32 {
					(near, nearer, at) = (32, 64, 64);
				} else if terrain == Tile::FLOOD_PLAIN as u32 {
					continue;
				}
				if n < 25 {
					score += near;
				}
				if n < 9 {
					score += nearer;
				}
				if n < 1 {
					score += at;
				}
			}

			let lm = landmass(cx.gs);
			let low = if lm != 0 { share((lm - 1) as u32) } else { 0 };
			let high = share(i32::from(lm) as u32);
			let mine = score as u16;
			let mut s = low;
			let mut better = false;
			while s < high {
				better = mine > scores[s as usize];
				s += 1;
				if better {
					break;
				}
			}
			if !better {
				continue;
			}
			let mut apart = true;
			let mut m = low;
			while m < high && apart {
				let coords = map.tile_coords(i32::from(starts[m as usize]), "map_make_rivers");
				let gap_x = wrapping_abs(x - (coords.x & 0xffff));
				let gap_y = wrapping_abs(y - (coords.y & 0xffff));
				let (mut dx, mut dy) = (gap_x, gap_y);
				if map.wrap_flags & Civ3World::WRAPS_X != 0 && dx > map.width / 2 {
					dx = map.width - dx;
				}
				if map.wrap_flags & Civ3World::WRAPS_Y != 0 && dy > map.height / 2 {
					dy = map.height - dy;
				}
				apart = (dx + dy) / 2 > 3;
				m += 1;
			}
			if !apart {
				continue;
			}
			let mut carried_at = here;
			let mut carried = mine;
			while s < high {
				let q = map.tile_coords(i32::from(starts[s as usize]), "map_make_rivers");
				starts[s as usize] = index_of(map, carried_at.x, carried_at.y);
				std::mem::swap(&mut scores[s as usize], &mut carried);
				carried_at = q;
				s += 1;
			}
		}

		// Each river from its start: from the middle of the edge between the
		// corner's two land tiles, away from the corner.
		for start in starts {
			if start == 0 {
				continue;
			}
			let map = &cx.gs.scenario.map;
			let p = map.tile_coords(i32::from(start), "map_make_rivers");
			let x = p.x & 0xffff;
			let y = p.y & 0xffff;
			let mut sum_x = 0;
			let mut sum_y = 0;
			let mut water = [false; 2];
			for k in 0..4u32 {
				let q = around_corner(map, x, y, k);
				if !low_words_on_map(map, q) {
					continue;
				}
				if !is_water(cx.gs, tile_xy_of(cx.gs, q)) {
					sum_x += q.x & 0xffff;
					sum_y += q.y & 0xffff;
				} else if k < 2 {
					water[k as usize] = true;
				}
			}
			let direction = if water[0] {
				if water[1] { 1 } else { 2 }
			} else if water[1] {
				0
			} else {
				3
			};
			Civ3World::one_step_of_a_river(cx, sum_x, sum_y, direction, 0, 0, 0, 0);
		}

		// The corners' bits: north, east, south and west (neighbor_offset's
		// 8, 2, 4 and 6).
		let mut i = 0u32;
		while (i as u16) < cx.gs.scenario.map.tile_count {
			let index = i;
			i += 1;
			let p = cx
				.gs
				.scenario
				.map
				.tile_coords(index as i32, "map_make_rivers");
			let x = p.x & 0xffff;
			let y = p.y & 0xffff;
			for corner in (0..8).step_by(2) {
				let offset = offset_of(if corner != 0 { corner } else { 8 });
				let q = wrapped(&cx.gs.scenario.map, x + offset.x, y + offset.y);
				if !low_words_on_map(&cx.gs.scenario.map, q) {
					continue;
				}
				if Civ3World::crossing_river(cx.gs, x, y, q.x & 0xffff, q.y & 0xffff) {
					let t = tile_by_index(cx.gs, index & 0xffff);
					Tile::add_rivers(cx, t, (1u32 << corner) as u8);
				}
			}
		}
	}

	pub fn one_step_of_a_river(
		cx: &mut Cx<'_>,
		x: i32,
		y: i32,
		direction: i32,
		length: i32,
		since_fork: i32,
		turn: i32,
		straight: i32,
	) -> bool {
		let mut scores = [0i32; 3];
		let d = direction as usize;
		if length > 20 {
			make_source(cx, x - STEP_X[d], y - STEP_Y[d]);
			return true;
		}
		let ne_sw = direction & 1 == 0;
		Civ3World::add_river(cx, x, y, ne_sw);
		let next_x = x + STEP_X[d];
		let next_y = y + STEP_Y[d];
		let appeal = |gs: &GameState, to: i32, divisor: i32| {
			Civ3World::search_direction_value(
				gs,
				next_x + STEP_X[to as usize],
				next_y + STEP_Y[to as usize],
				to,
				length,
				divisor,
			)
		};
		let left = if turn < -1 {
			-1
		} else {
			appeal(cx.gs, left_of(direction), if turn >= 0 { 0 } else { 2 })
		};
		scores[0] = left;
		let ahead = appeal(
			cx.gs,
			direction,
			if straight >= 2 {
				(1u32 << ((straight as u32 - 1) & 31)) as i32
			} else {
				0
			},
		);
		scores[1] = ahead;
		let right = if turn > 1 {
			-1
		} else {
			appeal(cx.gs, right_of(direction), if turn <= 0 { 0 } else { 2 })
		};
		scores[2] = right;
		if left < 0 && ahead < 0 && right < 0 {
			if length >= 4 && since_fork >= 2 {
				let back = ((direction + 2) % 4) as usize;
				make_source(cx, x - STEP_X[back], y - STEP_Y[back]);
				return true;
			}
		} else if Civ3World::continue_river(
			cx,
			next_x,
			next_y,
			direction,
			length,
			since_fork,
			turn,
			straight,
			&mut scores,
		) {
			return true;
		}
		Civ3World::delete_river(cx, x, y, ne_sw);
		false
	}

	/// The order of the three by their scores, the first of the comparisons
	/// that holds (ties keep the earlier first): left, ahead, right or the
	/// others. A fork when the best is no more than an eighth above the
	/// second.
	pub fn continue_river(
		cx: &mut Cx<'_>,
		x: i32,
		y: i32,
		direction: i32,
		length: i32,
		since_fork: i32,
		turn: i32,
		straight: i32,
		scores: &mut [i32],
	) -> bool {
		let mut rng = Civ3Random::default();
		seed_at(&mut rng, &cx.gs.scenario.map, x, y, 42);
		let score = |k: usize| scores[k];
		let (s0, s1, s2) = (score(0), score(1), score(2));
		let order: [usize; 3] = if s0 >= s1 && s1 >= s2 {
			[0, 1, 2]
		} else if s0 >= s2 && s2 >= s1 {
			[0, 2, 1]
		} else if s1 >= s0 && s0 >= s2 {
			[1, 0, 2]
		} else if s1 >= s2 && s2 >= s0 {
			[1, 2, 0]
		} else if s2 >= s0 && s0 >= s1 {
			[2, 0, 1]
		} else {
			[2, 1, 0]
		};
		let mut ways = 1;
		if since_fork >= 2 {
			let best = score(order[0]);
			let next = score(order[1]);
			if best - next > best >> 3 {
				if next >= 0 {
					ways = draw(&mut rng, 2) + 1;
				}
			} else {
				ways = 2;
				if score(order[2]) >= 0 {
					ways = draw(&mut rng, 2) + 2;
				}
			}
		}
		let mut sourced = false;
		for j in 0..ways {
			let (mut d, mut t, mut s) = (direction, turn, 0);
			match order[j as usize] {
				0 => (d, t) = (left_of(direction), turn - 1),
				1 => s = straight + 1,
				_ => (d, t) = (right_of(direction), turn + 1),
			}
			let since = if ways == 2 { 0 } else { since_fork + 1 };
			let (nx, ny) = (x + STEP_X[d as usize], y + STEP_Y[d as usize]);
			if Civ3World::one_step_of_a_river(cx, nx, ny, d, length + 1, since, t, s) {
				sourced = true;
			}
		}
		sourced
	}

	pub fn search_direction_value(
		gs: &GameState,
		x: i32,
		y: i32,
		direction: i32,
		length: i32,
		divisor: i32,
	) -> i32 {
		let map = &gs.scenario.map;
		// The sides of the edge: the directions to the tiles beside its
		// middle.
		let side = !direction & 1;
		let other = side + 2;
		let land = |p: Place| on_map(map, p) && !is_water(gs, tile_xy_of(gs, p));
		let dry = |p: Place| on_map(map, p) && !has_river(gs, tile_xy_of(gs, p));
		if !land(beside(x, y, side, 1)) || !land(beside(x, y, other, 1)) {
			return -1;
		}
		// The next edges ahead, whose tiles beside and beyond may have no
		// river.
		let d = direction as usize;
		for ahead in [2, 4] {
			let ax = x + STEP_X[d] * ahead;
			let ay = y + STEP_Y[d] * ahead;
			let near = ahead == 2;
			if near && !land(beside(ax, ay, side, 1)) {
				return -1;
			}
			if !dry(beside(ax, ay, side, 1)) {
				return -1;
			}
			if !dry(beside(ax, ay, side, 3)) {
				return -1;
			}
			if near && !land(beside(ax, ay, other, 1)) {
				return -1;
			}
			if !dry(beside(ax, ay, other, 1)) {
				return -1;
			}
			if !dry(beside(ax, ay, other, 3)) {
				return -1;
			}
		}
		let fx = x + STEP_X[d] * 6;
		let fy = y + STEP_Y[d] * 6;
		let left = beside(fx, fy, side, 1);
		let right = beside(fx, fy, other, 1);
		if !on_map(map, left) || !on_map(map, right) {
			return -1;
		}
		let mut sum = 0;
		for n in 0..49 {
			let offset = offset_of(n);
			for p in [left, right] {
				let tx = p.x + offset.x;
				let ty = p.y + offset.y;
				if map.in_bounds(tx, ty) {
					sum += Civ3World::river_tile_value(gs, tx, ty, length, n + 1);
				}
			}
		}
		if divisor > 0 { sum / divisor } else { sum }
	}

	pub fn river_tile_value(gs: &GameState, x: i32, y: i32, length: i32, rank: i32) -> i32 {
		let mut rng = Civ3Random::default();
		let map = &gs.scenario.map;
		seed_at(&mut rng, map, x, y, 666);
		if !map.in_bounds(x, y) || is_water(gs, map.tile_xy(x, y)) {
			return -10;
		}
		let early = length < 4;
		let late = length >= 8;
		let mut value = match terrain_of(gs, map.tile_xy(x, y)) {
			Tile::DESERT => {
				if early {
					2
				} else if late {
					-1
				} else {
					0
				}
			}
			Tile::PLAINS | Tile::FOREST | Tile::JUNGLE | Tile::MARSH => {
				if early {
					4
				} else if late {
					-1
				} else {
					2
				}
			}
			Tile::GRASSLAND => {
				if early {
					5
				} else if late {
					-1
				} else {
					2
				}
			}
			Tile::HILLS => {
				if early {
					-3
				} else {
					5
				}
			}
			Tile::MOUNTAINS => {
				if early {
					-3
				} else if late {
					15
				} else {
					10
				}
			}
			Tile::VOLCANO => -5,
			_ => {
				if early {
					0
				} else if late {
					-1
				} else {
					0
				}
			}
		};
		value = value + draw(&mut rng, 11) - 5;
		if rank <= 2 {
			value *= 2;
		}
		if rank <= 1 {
			value *= 2;
		}
		value + draw(&mut rng, 11) - 5
	}

	/// The corner is between the directions before and after it round the
	/// tile (neighbor_offset's numbers modulo 8, the bits of `rivers`): on
	/// each side of it, the tile's edge there or the edge of the tile beside
	/// it that meets the corner.
	pub fn crossing_river(gs: &GameState, x: i32, y: i32, x2: i32, y2: i32) -> bool {
		let map = &gs.scenario.map;
		let n = map.neighbor_index(x, y, x2, y2, 9);
		let before = (n + 7) % 8;
		let after = (n + 1) % 8;
		let bit = |i: i32| (1u32 << (i as u32 & 31)) as u8;
		let neighbor = |k: i32| {
			let offset = offset_of(k);
			wrapped(map, x + offset.x, y + offset.y)
		};
		let p1 = neighbor(before);
		let p2 = neighbor(after);
		let side = |p: Place, mine: i32, theirs: i32| {
			on_map(map, p)
				&& (bit(mine) & rivers_of(gs, map.tile_xy(x, y)) != 0
					|| bit(theirs) & rivers_of(gs, tile_xy_of(gs, p)) != 0)
		};
		let first = side(p1, before, after);
		let second = side(p2, after, before);
		first && second
	}
}
