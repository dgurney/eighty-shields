//! Map generation's first steps: the world's settings, the land and the
//! water from noise maps, the continents kept apart, the coasts and the
//! landmasses, and the noise maps themselves.
//!
//! Each step seeds a random generator of its own from the map's seed, and
//! draws from it in the original's order.

use civ3_base::F64;
use civ3_base::x86::ftol;

use crate::map::Tile;
use crate::map::map::neighbor_offset;
use crate::map::{Continent, Map, TileCoords, TileRef, WorldCharacteristics};
use crate::map_generation::NoiseMap;
use crate::object_lifetimes::frame_place;
use crate::random::Random;
use crate::state::{Cx, GameState};

/// The cells of a noise map, by x then y: 129 by 65.
const CELLS_X: usize = 129;
const CELLS_Y: usize = 65;

/// The last row and column of a noise map, for the next level of its fill
/// and its reads: the first and last rows 0 (low_poles) or the last a copy of
/// the first (wraps_y), and the last column a copy of the first (wraps_x).
fn fix_edges(n: &mut NoiseMap) {
	if n.flags & NoiseMap::LOW_POLES != 0 {
		for x in 0..CELLS_X {
			n.cells[x][0] = 0;
			n.cells[x][CELLS_Y - 1] = 0;
		}
	} else if n.flags & NoiseMap::WRAPS_Y != 0 {
		for x in 0..CELLS_X {
			n.cells[x][CELLS_Y - 1] = n.cells[x][0];
		}
	}
	if n.flags & NoiseMap::WRAPS_X != 0 {
		for y in 0..CELLS_Y {
			n.cells[CELLS_X - 1][y] = n.cells[0][y];
		}
	}
}

/// A cell's x wrapped once around the 128 columns.
fn wrap_column(x: i32) -> i32 {
	if x < 0 {
		x + 128
	} else if x >= 128 {
		x - 128
	} else {
		x
	}
}

/// A tile's place, by the low word of its index: rows of width / 2 tiles,
/// whose x are even in even rows and odd in odd ones. The original divides
/// with idiv.
type Place = TileCoords;

/// The place (x + dx, y + dy), wrapped once where the map wraps that way, in
/// `to`, and whether it is on the map; the original inlines it.
fn neighbor(map: &Map, x: i32, y: i32, dx: i32, dy: i32, to: &mut Place) -> bool {
	let wraps = map.wrap_flags;
	let mut nx = x + dx;
	let mut ny = y + dy;
	if wraps & Map::WRAPS_X != 0 {
		let width = map.width;
		if nx < 0 {
			nx += width;
		} else if nx >= width {
			nx -= width;
		}
	}
	if wraps & Map::WRAPS_Y != 0 {
		let height = map.height;
		if ny < 0 {
			ny += height;
		} else if ny >= height {
			ny -= height;
		}
	}
	*to = Place { x: nx, y: ny };
	nx >= 0 && nx < map.width && ny >= 0 && ny < map.height
}

/// The offset of the n-th tile around one (neighbor_offset), through the
/// dwords at dx_at and dy_at, which it writes.
fn offset_of(n: i32, dx_at: &mut i32, dy_at: &mut i32) -> Place {
	neighbor_offset(n, dx_at, dy_at);
	Place {
		x: *dx_at,
		y: *dy_at,
	}
}

fn terrain_of(gs: &GameState, t: TileRef) -> i32 {
	gs.tiles[t].terrain_type()
}

/// The terrain set at the tile, which tells the map's display nothing (x and
/// y -1).
fn set_terrain(cx: &mut Cx<'_>, t: TileRef, terrain: i32) {
	Tile::set_terrain_at(cx, t, terrain, -1, -1);
}

// The terrain types that the generation's steps set.
const GRASSLAND: i32 = Tile::GRASSLAND;
const COAST: i32 = Tile::COAST;
const SEA: i32 = Tile::SEA;
const OCEAN: i32 = Tile::OCEAN;
/// The features' bit that keeps an ocean next to coast ocean [guess: a
/// scenario's deep water].
const FEATURE_DEEP: u32 = 1 << 22;

/// The four tiles that share an edge with a tile, (dx, dy).
const EDGE_DX: [i32; 4] = [1, 1, -1, -1];
const EDGE_DY: [i32; 4] = [-1, 1, 1, -1];

impl Map {
	/// The landmasses found again.
	///
	/// A breadth-first walk from each tile not yet in one, through a queue of
	/// tile indices (words) as long as the map's tiles. The water's tiles are
	/// joined through the four tiles that share an edge with them (dx, dy of
	/// (1, -1), (1, 1), (-1, 1), (-1, -1)), the land's through the eight. Each
	/// landmass is a local CONT record that the map's list copies, by its
	/// index in the list at the walk's start, and its count of tiles.
	pub fn find_landmasses(gs: &mut GameState) {
		let mut local = Continent::new(frame_place());
		let mut dx_at = 0;
		let mut dy_at = 0;
		let mut queue = vec![0u16; usize::from(gs.scenario.map.tile_count)];
		Map::clear_continents(gs);
		let mut i = 0u32;
		while (i as u16) < gs.scenario.map.tile_count {
			let t = gs.scenario.map.tile_unchecked((i & 0xffff) as i32);
			gs.tiles[t].set_landmass(-1);
			i += 1;
		}

		let mut i = 0u32;
		while (i as u16) < gs.scenario.map.tile_count {
			let start = (i & 0xffff) as i32;
			let start_tile = gs.scenario.map.tile_unchecked(start);
			if gs.tiles[start_tile].get_landmass() != -1 {
				i += 1;
				continue;
			}
			let water = u32::from(gs.tiles[start_tile].is_water());
			let id = gs.scenario.map.continent_count();
			local.reset(water as i32);
			gs.tiles[start_tile].set_landmass(id as i16);
			local.tile_count += 1;
			let mut head = 0u32;
			let mut tail = 1u32;
			queue[0] = i as u16;
			// The tile at q joins the landmass where it is of its kind and not
			// in it yet.
			let join = |gs: &mut GameState,
			            q: Place,
			            queue: &mut [u16],
			            tail: &mut u32,
			            local: &mut Continent| {
				let map = &gs.scenario.map;
				let t = map.tile_xy(q.x, q.y);
				if (gs.tiles[t].is_water() != 0) != (water != 0)
					|| gs.tiles[t].get_landmass() == id as i16
				{
					return;
				}
				let index =
					((map.width >> 1) as u32 * q.y as u32 + ((q.x as u32 & 0xffff) >> 1)) & 0xffff;
				queue[(*tail & 0xffff) as usize] = index as u16;
				let joined = map.tile_unchecked(index as i32);
				gs.tiles[joined].set_landmass(id as i16);
				local.tile_count += 1;
				*tail += 1;
			};
			loop {
				let at = queue[(head & 0xffff) as usize];
				let p = gs
					.scenario
					.map
					.tile_coords(i32::from(at), "map_find_landmasses");
				head += 1;
				let x = p.x & 0xffff;
				let y = p.y & 0xffff;
				let mut q = Place::default();
				if water != 0 {
					for k in 0..4 {
						if neighbor(&gs.scenario.map, x, y, EDGE_DX[k], EDGE_DY[k], &mut q) {
							join(gs, q, &mut queue, &mut tail, &mut local);
						}
					}
				} else {
					for n in 1..9 {
						let d = offset_of(n, &mut dx_at, &mut dy_at);
						if neighbor(&gs.scenario.map, x, y, d.x, d.y, &mut q) {
							join(gs, q, &mut queue, &mut tail, &mut local);
						}
					}
				}
				if (tail as u16) <= (head as u16) {
					break;
				}
			}
			Map::add_continent(gs, &local);
			i += 1;
		}
		Map::finish_sorted_continents(gs);
	}

	/// The terrains 14 to 23, a base terrain with a feature (a grassland's
	/// bit 16 [guess: a bonus grassland's shield], snow-capped mountains and a
	/// pine forest) or a landmark; then with `keep`, the landmasses found
	/// again and the terrain's fixes.
	pub fn reset_terrain(cx: &mut Cx<'_>, r#type: i32, keep: bool) {
		let mut terrain = r#type;
		let mut features = 0u32;
		let mut landmark = false;
		match terrain {
			14 => (terrain, features) = (Tile::GRASSLAND, 1 << 16),
			15 => (terrain, features) = (Tile::MOUNTAINS, 1 << 20),
			16 => (terrain, features) = (Tile::FOREST, 1 << 21),
			17 => (terrain, landmark) = (Tile::DESERT, true),
			18 => (terrain, landmark) = (Tile::PLAINS, true),
			19 => (terrain, landmark) = (Tile::GRASSLAND, true),
			20 => (terrain, landmark) = (Tile::HILLS, true),
			21 => (terrain, landmark) = (Tile::MOUNTAINS, true),
			22 => (terrain, landmark) = (Tile::FOREST, true),
			23 => (terrain, landmark) = (Tile::SEA, true),
			_ => {}
		}
		cx.gs.scenario.map.unknown_164 = 0;
		cx.gs.scenario.map.seed = 0;
		let mut i = 0u32;
		while i < u32::from(cx.gs.scenario.map.tile_count) {
			let t = cx.gs.scenario.map.tile_unchecked(i as i32);
			Tile::reset(cx, t, terrain);
			if landmark {
				cx.gs.tiles[t].set_landmark(true);
			}
			if features != 0 {
				Tile::set_flags(cx, t, Tile::FEATURES as i32, features, -1, -1);
			}
			i += 1;
		}
		if keep {
			Map::find_landmasses(cx.gs);
			Map::fix_terrain(cx);
		}
	}

	/// The world's settings as the map is made: the generator is seeded with
	/// the map's seed plus 0xcc98 and stepped three times first. The settings
	/// are drawn in the order of their fields' final values: the ocean
	/// coverage (which may be 4, 40% water, though the screen offers 0 to 2),
	/// the climate, the age, the landmass, the temperature and the barbarians
	/// (-1, none, to 3, raging).
	pub fn finalize_settings(&mut self) {
		let mut rng = Random {
			state: (self.seed as u32).wrapping_add(0xcc98),
		};
		for _ in 0..3 {
			rng.step();
		}
		let w = &mut self.world;
		let mut chosen = |v: i32| {
			if v == WorldCharacteristics::RANDOM_CHOICE {
				rng.draw(v as u32) & 0xffff
			} else {
				v
			}
		};
		let clamp = |v: i32, low: i32, high: i32| v.max(low).min(high);
		w.final_ocean_coverage = clamp(chosen(w.ocean_coverage), 0, 4);
		w.final_aridity = clamp(chosen(w.aridity), 0, 2);
		w.final_age = clamp(chosen(w.age), 0, 2);
		w.final_landmass = clamp(chosen(w.landmass), 0, 2);
		w.final_temperature = clamp(chosen(w.temperature), 0, 2);
		let barbarians = w.chosen_barbarian_activity;
		w.barbarian_activity = clamp(
			if barbarians == WorldCharacteristics::RANDOM_BARBARIANS {
				(rng.draw(5) & 0xffff) - 1
			} else {
				barbarians
			},
			-1,
			3,
		);
	}

	/// Each pass looks at the 8 neighbours until one answers, in the tiles'
	/// order, so that a tile made coast is coast to the tiles after it.
	pub fn make_coasts(cx: &mut Cx<'_>) {
		let mut dx_at = 0;
		let mut dy_at = 0;
		let mut any_neighbor =
			|gs: &GameState, index: i32, test: &dyn Fn(&GameState, TileRef) -> bool| {
				let map = &gs.scenario.map;
				let p = map.tile_coords(index, "map_make_coasts");
				let x = p.x & 0xffff;
				let y = p.y & 0xffff;
				for n in 1..9 {
					let d = offset_of(n, &mut dx_at, &mut dy_at);
					let mut q = Place::default();
					if neighbor(map, x, y, d.x, d.y, &mut q) && test(gs, map.tile_xy(q.x, q.y)) {
						return true;
					}
				}
				false
			};
		let mut i = 0u32;
		while (i as u16) < cx.gs.scenario.map.tile_count {
			let index = (i & 0xffff) as i32;
			i += 1;
			let t = cx.gs.scenario.map.tile_unchecked(index);
			if cx.gs.tiles[t].is_water() == 0 {
				continue;
			}
			if any_neighbor(cx.gs, index, &|gs, t| gs.tiles[t].is_water() == 0) {
				let t = cx.gs.scenario.map.tile_unchecked(index);
				set_terrain(cx, t, COAST);
			}
		}
		let mut i = 0u32;
		while (i as u16) < cx.gs.scenario.map.tile_count {
			let index = (i & 0xffff) as i32;
			i += 1;
			if terrain_of(cx.gs, cx.gs.scenario.map.tile_unchecked(index)) != OCEAN {
				continue;
			}
			if !any_neighbor(cx.gs, index, &|gs, t| terrain_of(gs, t) == COAST) {
				continue;
			}
			let t = cx.gs.scenario.map.tile_unchecked(index);
			if cx.gs.tiles[t].get_features() & FEATURE_DEEP == 0 {
				set_terrain(cx, t, SEA);
			}
		}
	}

	/// The land is the cells of the land's noise map above the percentile of
	/// the ocean coverage that have one of their 8 neighbours above it too,
	/// and the water below it ocean, but sea above a second percentile; one
	/// cell in 50 of the top 4% is sea too. A noise map is drawn again, with
	/// another seed, until that percentile is far enough from the middle (70
	/// to 130 of 255 is too near, 80 to 120 after ten maps, any after
	/// fifteen). Then the landmasses are found, and the land made again (up to
	/// ten times) unless the largest landmasses suit the landmass: an
	/// archipelago's third largest is more than half the largest; continents'
	/// second is more than two thirds of the largest and the third is no land
	/// or less than a quarter of the largest; a pangaea's second is no land or
	/// less than an eighth of it.
	pub fn make_land(cx: &mut Cx<'_>) {
		let mut detail = Box::<NoiseMap>::default();
		let mut seams = Box::<NoiseMap>::default();
		let mut land = Box::<NoiseMap>::default();
		let mut rng = Random::default();
		let mut dx_at = 0;
		let mut dy_at = 0;

		let w = cx.gs.scenario.map.world;
		// The percentiles of the land's and the sea's cuts: 82 and 67 for 80%
		// water and so on.
		let (land_percent, sea_percent) = match w.final_ocean_coverage {
			0 => (0x52, 0x43),
			1 => (0x48, 0x39),
			4 => (0x2a, 0x1b),
			_ => (0x3e, 0x2f),
		};
		rng.state = (cx.gs.scenario.map.seed as u32).wrapping_add(0xcc98);
		rng.step();
		rng.step();
		let wraps_y = cx.gs.scenario.map.wrap_flags & Map::WRAPS_Y;
		let mut flags = NoiseMap::WRAPS_X
			| if wraps_y != 0 {
				NoiseMap::WRAPS_Y
			} else {
				NoiseMap::LOW_POLES
			};
		if w.final_landmass == WorldCharacteristics::CONTINENTS {
			flags |= NoiseMap::TWO_SEAMS;
		}

		// The noise maps drawn so far, which offset each one's seed by 113.
		let mut maps = 0u32;
		let mut rounds = 0;
		loop {
			rounds += 1;
			let (width, height) = (cx.gs.scenario.map.width, cx.gs.scenario.map.height);
			let (mut high_cut, mut land_cut, mut sea_cut);
			loop {
				let offset = maps * 113;
				let seed = (cx.gs.scenario.map.seed as u32).wrapping_add(offset);
				let landmass = w.final_landmass;
				if landmass == WorldCharacteristics::ARCHIPELAGO {
					land.fill(width, height, 3, flags, !seed as i32, None);
				} else {
					seams.fill(
						width,
						height,
						2,
						wraps_y,
						seed.wrapping_add(0x3039) as i32,
						None,
					);
					if landmass == WorldCharacteristics::CONTINENTS {
						land.fill(width, height, 2, flags, !seed as i32, Some(&seams));
						detail.fill(width, height, 3, flags, seed as i32, Some(&seams));
						for x in 0..CELLS_X {
							for y in 0..CELLS_Y {
								land.cells[x][y] = ((i32::from(detail.cells[x][y])
									+ i32::from(land.cells[x][y]))
									/ 2) as u8;
							}
						}
					} else {
						land.fill(width, height, 2, flags, !seed as i32, Some(&seams));
					}
				}
				high_cut = land.threshold(0x60) & 0xff;
				land_cut = land.threshold(land_percent) & 0xff;
				sea_cut = land.threshold(sea_percent) & 0xff;
				maps += 1;
				let far = if offset < 10 * 113 {
					land_cut < 70 || land_cut > 130
				} else {
					offset >= 15 * 113 || land_cut < 80 || land_cut > 120
				};
				if far {
					break;
				}
			}

			let value = |x: i32, y: i32| land.at(x, y) & 0xff;
			for i in 0..i32::from(cx.gs.scenario.map.tile_count) {
				let map = &cx.gs.scenario.map;
				let p = map.tile_coords(i, "map_make_land");
				let x = p.x & 0xffff;
				let y = p.y & 0xffff;
				let mut terrain = -1;
				if value(x, y) > high_cut && (rng.draw(50) & 0xffff) == 0 {
					terrain = SEA;
				} else if value(x, y) > land_cut {
					for n in 1..9 {
						let d = offset_of(n, &mut dx_at, &mut dy_at);
						let mut q = Place::default();
						if neighbor(map, x, y, d.x, d.y, &mut q) && value(q.x, q.y) > land_cut {
							terrain = GRASSLAND;
							break;
						}
					}
				} else {
					terrain = if value(x, y) > sea_cut { SEA } else { OCEAN };
				}
				if terrain >= 0 {
					let t = map.tile_unchecked(i);
					set_terrain(cx, t, terrain);
				}
			}

			Map::find_landmasses(cx.gs);
			let gs = &*cx.gs;
			let map = &gs.scenario.map;
			let count = map.continent_count();
			let size = |k: i32| gs.continents[map.continent(k)].tile_count;
			let is_land = |k: i32| gs.continents[map.continent(k)].is_land != 0;
			let done = match w.final_landmass {
				WorldCharacteristics::ARCHIPELAGO => {
					count > 2 && is_land(2) && size(0) < size(2) * 2
				}
				WorldCharacteristics::CONTINENTS => {
					count > 2
						&& is_land(1)
						&& size(0) < size(1) * 3 / 2
						&& (!is_land(2) || size(0) > size(2) * 4)
				}
				_ => count > 1 && (!is_land(1) || size(0) > size(1) * 8),
			};
			if done || rounds >= 10 {
				break;
			}
		}
	}

	/// The reach is the tiles within 2 + k of each, (2k + 5)^2 of them less
	/// the tile, k = (width + height) / 100 and at most 4 (halved, then
	/// divided by 50, each towards zero). A tile within it of the first
	/// landmass's is set again for each such tile. Then the landmasses are
	/// found again.
	pub fn separate_continents(cx: &mut Cx<'_>) {
		let mut dx_at = 0;
		let mut dy_at = 0;
		let map = &cx.gs.scenario.map;
		let k = (map.height + map.width) / 2 / 50;
		let side = (if k > 4 { 4 } else { k }) * 2 + 5;
		let reach = side * side;
		for i in 0..i32::from(cx.gs.scenario.map.tile_count) {
			let map = &cx.gs.scenario.map;
			let p = map.tile_coords(i, "map_separate_continents");
			if cx.gs.tiles[map.tile_xy(p.x, p.y)].get_landmass() != 1 || reach <= 1 {
				continue;
			}
			let x = p.x & 0xffff;
			let y = p.y & 0xffff;
			for n in 1..reach {
				let d = offset_of(n, &mut dx_at, &mut dy_at);
				let mut q = Place::default();
				let map = &cx.gs.scenario.map;
				if neighbor(map, x, y, d.x, d.y, &mut q)
					&& cx.gs.tiles[map.tile_xy(q.x, q.y)].get_landmass() == 0
				{
					let t = map.tile_unchecked(i);
					set_terrain(cx, t, SEA);
				}
			}
		}
		Map::find_landmasses(cx.gs);
	}
}

impl NoiseMap {
	/// The coarsest level's cells are random; each finer level's are the
	/// average of the two cells of the level above beside them (in an odd row
	/// or column) or the four at their corners (in both), plus a random
	/// offset of half the range of the level above's, clamped to a byte. The
	/// draws are row by row of x, level by level. A seed of 0 is the timer's
	/// milliseconds. Returns the seed.
	pub fn fill(
		&mut self,
		width: i32,
		height: i32,
		frequency: i32,
		flags: u32,
		seed: i32,
		carve: Option<&NoiseMap>,
	) -> i32 {
		self.width = width;
		self.height = height;
		self.flags = flags;
		self.random.state = if seed != 0 {
			seed as u32
		} else {
			civ3_core::timer::milliseconds()
		};
		self.scale_x = F64::new(128.0 / f64::from(self.width));
		self.scale_y = F64::new(64.0 / f64::from(self.height));
		// The coarsest level, whose cells are 2^level apart. The original
		// tests the subtraction's sign, which wraps for a frequency near
		// INT32_MIN.
		let from = 6 - frequency;
		let coarsest = if from < 0 {
			0
		} else if from > 6 {
			6
		} else {
			from
		};
		self.random.step();
		let mut level = coarsest;
		while level >= 0 {
			fix_edges(self);
			// The last column and row are drawn too where the noise doesn't
			// wrap.
			let f = self.flags;
			let across = (0x80 >> level) + (!f & 1) as i32;
			let down = (0x40 >> level) + (!f >> 1 & 1) as i32;
			// The offset's range: 2^(8 - steps) at `steps` levels below the
			// coarsest.
			let range = level - coarsest + 8;
			for i in 0..across {
				for j in 0..down {
					let x = ((i as u32) << level) as usize;
					let y = ((j as u32) << level) as usize;
					if level == coarsest {
						self.cells[x][y] = self.random.draw(0x100) as u8;
						continue;
					}
					let x0 = (((i - 1) as u32) << level) as usize;
					let x1 = (((i + 1) as u32) << level) as usize;
					let y0 = (((j - 1) as u32) << level) as usize;
					let y1 = (((j + 1) as u32) << level) as usize;
					let cell = |cx: usize, cy: usize| i32::from(self.cells[cx][cy]);
					let mut v = if i & 1 != 0 {
						if j & 1 != 0 {
							(cell(x1, y1) + cell(x0, y1) + cell(x1, y0) + cell(x0, y0)) >> 2
						} else {
							(cell(x0, y) + cell(x1, y)) >> 1
						}
					} else if j & 1 != 0 {
						(cell(x, y0) + cell(x, y1)) >> 1
					} else {
						continue;
					};
					v += (self.random.draw(1u32 << range) & 0xffff) - (1 << (range - 1));
					self.cells[x][y] = v.clamp(0, 0xff) as u8;
				}
			}
			level -= 1;
		}
		fix_edges(self);
		if let Some(by) = carve {
			self.carve(by);
		}
		seed
	}

	/// The bands fade a cell i columns from the seam to i / 16 of it (plus 16
	/// - i, out of 16, in the second band), so that the seam's cells are 0.
	/// Each seam's column is read again for each cell of its band.
	pub fn carve(&mut self, by: &NoiseMap) {
		let two_seams = self.flags & NoiseMap::TWO_SEAMS != 0;
		let cells = &mut self.cells;
		let mut fade = |x: i32, y: usize, i: i32, bias: i32| {
			let cell = &mut cells[x as usize][y];
			*cell = ((i32::from(*cell) * i + bias) / 16) as u8;
		};
		for y in 0..CELLS_Y {
			for i in 0..16 {
				let seam = (i32::from(by.cells[96][y]) - 128) / 8;
				let east = wrap_column(seam + i);
				let west = wrap_column(seam - i);
				fade(east, y, i, 0);
				fade(west, y, i, 0);
				if two_seams {
					let middle = (i32::from(by.cells[32][y]) - 128) / 4 + 64;
					let right = wrap_column(middle + i);
					let left = wrap_column(middle - i);
					fade(right, y, i, 16 - i);
					fade(left, y, i, 16 - i);
				}
			}
		}
		for y in 0..CELLS_Y {
			self.cells[CELLS_X - 1][y] = self.cells[0][y];
		}
	}

	/// The tile's place in the grid, (x * scale_x, y * scale_y), truncated,
	/// gives the cell, and the fractions the weights of it and the three after
	/// it, summed in the original's order.
	pub fn at(&self, x: i32, y: i32) -> i32 {
		let fx = f64::from(x) * self.scale_x.get();
		let ix = ftol(fx);
		let fy = f64::from(y) * self.scale_y.get();
		let iy = ftol(fy);
		let rx = fx - f64::from(ix);
		let ry = fy - f64::from(iy);
		let sx = 1.0 - rx;
		let sy = 1.0 - ry;
		let cell = |cx: i32, cy: i32| f64::from(self.cells[cx as usize][cy as usize]);
		let term = |v: f64, a: f64, b: f64| v * a * b;
		let mut sum = term(cell(ix, iy), sx, sy);
		sum += term(cell(ix + 1, iy), sy, rx);
		sum += term(cell(ix, iy + 1), sx, ry);
		sum += term(cell(ix + 1, iy + 1), ry, rx);
		let mut v = ftol(sum).clamp(0, 0xff);
		if self.flags & NoiseMap::PERCENT != 0 {
			v = (v & 0xff) * 100 >> 8;
		}
		v
	}

	/// A bisection of the bytes from percent * 255 / 100 between 0 and 255, by
	/// the share of the cells below the guess (in whole percent, rounded
	/// down), until the guess comes back to its lower bound.
	pub fn threshold(&self, percent: u8) -> i32 {
		let want = u32::from(percent.min(100));
		let mut result = (want * 255 / 100) as i32;
		let mut guess = result as u8;
		if guess == 0 {
			return result;
		}
		let mut low = 0u8;
		let mut high = 0xffu8;
		loop {
			let mut below = 0u32;
			for x in 0..NoiseMap::COLUMNS as usize {
				for y in 0..NoiseMap::ROWS as usize {
					if self.cells[x][y] < guess {
						below += 1;
					}
				}
			}
			if (below * 100 >> 13) > want {
				high = guess;
				result = (i32::from(guess) + i32::from(low)) / 2;
			} else {
				low = guess;
				result = (i32::from(guess) + i32::from(high)) / 2;
			}
			guess = result as u8;
			if guess == low {
				break;
			}
		}
		result
	}
}
