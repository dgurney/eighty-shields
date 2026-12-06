//! Map generation's land terrain and its fixes: hills and mountains, the
//! regions of each landmass, their climate's terrain, forests and snow-capped
//! mountains, the bonus grassland, and the map's slot 0x80, which fixes what
//! the terrain's art can't draw.
//!
//! Each step seeds a random generator of its own from the map's seed (and a
//! tile's index or a region's) and draws from it in the original's order.

use civ3_base::crt::fileops::access;
use civ3_base::x86::checked_div;

use crate::map::map::neighbor_offset;
use crate::map::{Map, Tile, TileCoords, TileRef};
use crate::map_generation::NoiseMap;
use crate::random::Random;
use crate::save::TempFile;
use crate::state::{Cx, GameState};

civ3_base::string!(str_civ3xinf_dat = b"Civ3XInf.dat");
civ3_base::string!(str_fixed_1st_try = b"* * * * * * * * * * * * * * * * Fixed on 1st try!\n");
civ3_base::string!(str_fixed_2nd_try = b"* * * * * * * * * * * * * * * * Fixed on 2nd try!\n");
civ3_base::string!(str_fixed_3rd_try = b"* * * * * * * * * * * * * * * * Fixed on 3rd try!\n");
civ3_base::string!(str_jaimo_zip = b"Extras\\Jaimo.zip");

/// A draw of `limit`, as the callers compare it: its low word.
fn draw(rng: &mut Random, limit: u32) -> u16 {
	rng.draw(limit) as u16
}

fn step(rng: &mut Random, times: i32) {
	for _ in 0..times {
		rng.step();
	}
}

/// A tile's place, by the low word of its index: rows of width / 2 tiles,
/// whose x are even in even rows and odd in odd ones. The original divides
/// with idiv.
type Place = TileCoords;

/// x + dx and y + dy, wrapped once where the map wraps that way.
fn wrapped(map: &Map, x: i32, y: i32, dx: i32, dy: i32) -> Place {
	let wraps = map.wrap_flags;
	let mut nx = x + dx;
	let mut ny = y + dy;
	if wraps & Map::wraps_x != 0 {
		let width = map.width;
		if nx < 0 {
			nx += width;
		} else if nx >= width {
			nx -= width;
		}
	}
	if wraps & Map::wraps_y != 0 {
		let height = map.height;
		if ny < 0 {
			ny += height;
		} else if ny >= height {
			ny -= height;
		}
	}
	Place { x: nx, y: ny }
}

/// Whether a place is on the map; some of the steps ask it of the low words
/// of its coordinates.
fn on_map(map: &Map, p: Place) -> bool {
	p.x >= 0 && p.x < map.width && p.y >= 0 && p.y < map.height
}

fn on_map16(map: &Map, p: Place) -> bool {
	((p.x as u32 & 0xffff) as i32) < map.width && ((p.y as u32 & 0xffff) as i32) < map.height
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

/// The four tiles that share an edge with a tile, (dx, dy), as the table at
/// 0x0067055c has them.
const edge_dx: [i32; 4] = [1, 1, -1, -1];
const edge_dy: [i32; 4] = [-1, 1, 1, -1];

fn at_xy(gs: &GameState, x: i32, y: i32) -> TileRef {
	gs.scenario.map.tile_xy(x, y)
}

fn at_index(gs: &GameState, index: u32) -> TileRef {
	gs.scenario.map.tile_unchecked(index as i32)
}

fn landmass_of(gs: &GameState, t: TileRef) -> u16 {
	gs.tiles[t].get_landmass() as u16
}

fn terrain_of(gs: &GameState, t: TileRef) -> i32 {
	gs.tiles[t].terrain_type()
}

fn base_of(gs: &GameState, t: TileRef) -> i32 {
	gs.tiles[t].base_terrain()
}

fn is_water(gs: &GameState, t: TileRef) -> bool {
	gs.tiles[t].is_water() != 0
}

/// The terrain set at the tile, the map's display told at (x, y), or nothing
/// for -1.
fn set_terrain(cx: &mut Cx<'_>, t: TileRef, terrain: i32, x: i32, y: i32) {
	Tile::set_terrain_at(cx, t, terrain, x, y);
}

fn set_feature(cx: &mut Cx<'_>, t: TileRef, bits: u32) {
	Tile::set_flags(cx, t, Tile::features as i32, bits, -1, -1);
}

fn hilly(terrain: i32) -> bool {
	terrain == Tile::hills || terrain == Tile::mountains || terrain == Tile::volcano
}

// The features' bits that these steps set and read: the bonus shield of a
// grassland (map_shield_yield_at adds one to grassland with it); the
// snow-capped mountains and the pine forests; and a tile that the fixes keep
// as it is, changing its neighbour instead (change_tile_terrain marks a
// changed tile's neighbours with it around its call of slot 0x80, and
// Map_impl_generate clears it after its own).
const bonus_shield: u32 = 1 << 16;
const snowcap: u32 = 1 << 20;
const pine: u32 = 1 << 21;
const kept: u32 = 1 << 22;

/// The tiles' indices at `order`, words, shuffled: each in turn swapped with
/// one at or after it, drawn from `rng`.
fn shuffle_words(map: &Map, rng: &mut Random, order: &mut [u16]) {
	if map.tile_count == 0 {
		return;
	}
	let mut i = 0u32;
	loop {
		let j = u32::from(draw(rng, u32::from(map.tile_count) - i)) + i;
		if j as u16 != i as u16 {
			order.swap((j & 0xffff) as usize, (i & 0xffff) as usize);
		}
		i += 1;
		if (i as u16) >= map.tile_count {
			break;
		}
	}
}

/// Slot 0x80's chore: from the year 2003 on (GetLocalTime) and where
/// Extras\Jaimo.zip can't be read, Civ3XInf.dat decompressed (a temporary
/// file) and moved there; the move fails where there is no Extras folder,
/// as in the GOG install. It is no generation: it changes no game state.
/// The temporary file goes as slot 0x80's frame ends.
fn unpack_jaimo() {
	let mut temp = TempFile::new();
	unpack_jaimo_through(&mut temp);
	temp.delete_file();
}

fn unpack_jaimo_through(temp: &mut TempFile) {
	if civ3_core::timer::local_time().year + 1900 < 2003 {
		return;
	}
	if access(str_jaimo_zip.get(), 4) != -1 {
		return;
	}
	temp.name.data_mut()[0] = 0;
	let file = temp.decompress_file(str_civ3xinf_dat.get(), None);
	let _ = civ3_io::file::rename(civ3_base::text::until_nul(file), str_jaimo_zip.get());
}

impl Map {
	/// The generator is the argument's slot, as in the original. The order is
	/// of dwords, swapped as the shuffles of words are.
	pub fn add_bonus_grassland(cx: &mut Cx<'_>, factor: i32) {
		let mut rng = Random {
			state: (cx.gs.scenario.map.seed as u32)
				.wrapping_add(0x8cf78)
				.wrapping_mul(factor as u32),
		};
		let count = i32::from(cx.gs.scenario.map.tile_count);
		let mut order: Vec<u32> = (0..(count as u32 & 0xffff)).collect();
		if count != 0 {
			let mut i = 0u32;
			loop {
				let j = (u32::from(draw(&mut rng, count as u32 - i)) & 0xffff) + i;
				if j != i {
					order.swap(j as usize, i as usize);
				}
				i += 1;
				if (i as i32) >= count {
					break;
				}
			}
		}
		for i in 0..count {
			let index = order[i as usize];
			if base_of(cx.gs, at_index(cx.gs, index)) != Tile::grassland {
				continue;
			}
			if cx.gs.tiles[at_index(cx.gs, index)].get_resource() != -1 {
				continue;
			}
			if draw(&mut rng, 3) != 0 {
				continue;
			}
			set_feature(cx, at_index(cx.gs, index), bonus_shield);
		}
	}

	/// The terrain's fixes after a reset (0x005ebe80): the tundra and the
	/// coasts, the terrain's art, then the Extras chore.
	pub fn fix_terrain(cx: &mut Cx<'_>) {
		Map::fix_tundra_and_coasts(cx);
		Map::choose_terrain_art(cx);
		unpack_jaimo();
	}

	/// A tile's art shows the four tiles around its north corner: (x, y - 2),
	/// (x - 1, y - 1), (x + 1, y - 1) and (x, y), each off the map as coast. A
	/// set of pictures shows two or three base terrains in 81 pictures, one of
	/// three for each of the four tiles (1, 3, 9 and 27 times it): the set by
	/// the terrains that meet (a draw where two sets would do), from a
	/// generator seeded with the seed plus 101 times the tile's index plus
	/// 0x1d9d3 and stepped five times. Where four base terrains meet, the tile
	/// takes one from above it: of the tile up and away from its row's side,
	/// else up and toward it, where it is land or water as the tile is, else
	/// of the tile two rows up, then making the tile two rows down coast where
	/// that is water; and where four still meet, set 6, picture 80.
	pub fn choose_terrain_art(cx: &mut Cx<'_>) {
		let mut rng2 = Random::default();
		let mut rng = Random::default();
		let mut dx_at = 0;
		let mut dy_at = 0;
		const function: &str = "map_choose_terrain_art";
		let mut found_again = false;
		let mut i = 0u32;
		while (i as u16) < cx.gs.scenario.map.tile_count {
			let index = i & 0xffff;
			i += 1;
			let seed = cx.gs.scenario.map.seed as u32;
			let p = cx.gs.scenario.map.tile_coords(index as i32, function);
			rng.state = seed
				.wrapping_add(index.wrapping_mul(101))
				.wrapping_add(0x1d9d3);
			step(&mut rng, 5);
			let x16 = (p.x as u32 & 0xffff) as i32;
			let y16 = (p.y as u32 & 0xffff) as i32;
			let corner =
				|map: &Map, k: i32| wrapped(map, x16, y16, k / 2 - (k & 1), (k + 1) / 2 - 2);
			let tile = |gs: &GameState| at_index(gs, index);

			// The counts of the 14 base terrains, then the four tiles'
			// terrains, as the original's frame has them: a base terrain of 14
			// or 15 counts in the first two tiles' terrains.
			let mut frame = [0i32; 18];
			const counts: usize = 0;
			const terrains: usize = 14;
			let mut kinds = 0;
			for attempt in 0..2 {
				for k in 0..4 {
					let map = &cx.gs.scenario.map;
					let q = corner(map, k);
					frame[terrains + k as usize] = if on_map(map, q) {
						base_of(cx.gs, at_xy(cx.gs, q.x, q.y))
					} else {
						Tile::coast
					};
				}
				for k in 0..14 {
					frame[counts + k] = 0;
				}
				for k in 0..4 {
					let at = frame[terrains + k] as usize;
					frame[at] += 1;
				}
				kinds = 0;
				for k in 0..14 {
					kinds += i32::from(frame[counts + k] != 0);
				}
				if kinds < 4 {
					break;
				}
				if attempt != 0 {
					continue;
				}

				let odd = p.y as u32 & 1 != 0;
				let own = at_xy(cx.gs, p.x, p.y);
				let take = |cx: &mut Cx<'_>, q: Place, matched: bool, message: Option<&[u8]>| {
					let gs = &*cx.gs;
					if !on_map(&gs.scenario.map, q) {
						return false;
					}
					if matched && is_water(gs, at_xy(gs, q.x, q.y)) != is_water(gs, own) {
						return false;
					}
					let from = at_xy(gs, q.x, q.y);
					let base = base_of(gs, from);
					let t = tile(gs);
					set_terrain(cx, t, base, x16, y16);
					if let Some(message) = message {
						civ3_core::process::debug_output(message);
					}
					true
				};
				let first = wrapped(&cx.gs.scenario.map, x16, y16, if odd { 1 } else { -1 }, -1);
				if take(cx, first, true, Some(str_fixed_1st_try.get())) {
					continue;
				}
				let second = wrapped(&cx.gs.scenario.map, x16, y16, if odd { -1 } else { 1 }, -1);
				if take(cx, second, true, Some(str_fixed_2nd_try.get())) {
					continue;
				}
				let above = wrapped(&cx.gs.scenario.map, x16, y16, 0, -2);
				if !take(cx, above, false, None) {
					continue;
				}
				found_again = true;
				let below = wrapped(&cx.gs.scenario.map, x16, y16, 0, 2);
				if on_map(&cx.gs.scenario.map, below)
					&& is_water(cx.gs, at_xy(cx.gs, below.x, below.y))
				{
					let t = at_xy(cx.gs, below.x, below.y);
					set_terrain(cx, t, Tile::coast, below.x, below.y);
				}
				civ3_core::process::debug_output(str_fixed_3rd_try.get());
			}

			// The set (-1 for none) and the picture.
			let mut set: i32 = -1;
			let mut picture: u32 = 0;
			let count = |terrain: i32| frame[counts + terrain as usize];
			// The picture of the four tiles' terrains: per tile, 0 for `zero`,
			// 1 for `one`, else 2.
			let digits = |zero: i32, one: i32| {
				let mut v = 0u32;
				let mut weight = 1u32;
				for k in 0..4 {
					let terrain = frame[terrains + k];
					if terrain != zero {
						v += if terrain == one { weight } else { 2 * weight };
					}
					weight *= 3;
				}
				v
			};
			let water = count(Tile::coast) + count(Tile::sea) + count(Tile::ocean);
			let pick = |rng: &mut Random, limit: u32| i32::from(draw(rng, limit));
			if kinds >= 4 {
				set = 6;
				picture = 0x50;
			} else if water >= 4 {
				// Sea 1, ocean 2, coast (or other) 0; all ocean or all sea is
				// one of 81 pictures of sets 8 and 7.
				set = 6;
				let mut weight = 1u32;
				for k in 0..4 {
					let terrain = frame[terrains + k];
					picture += if terrain == Tile::sea {
						weight
					} else if terrain == Tile::ocean {
						2 * weight
					} else {
						0
					};
					weight *= 3;
				}
				if picture as u16 == 0x50 {
					set = 8;
					picture = i32::from(draw(&mut rng, 0x51)) as u32;
				} else if picture as u16 == 0x28 {
					set = 7;
					picture = i32::from(draw(&mut rng, 0x51)) as u32;
				}
			} else {
				let mut by_digits = true;
				if count(Tile::tundra) != 0 {
					set = 0;
				} else if kinds == 3 {
					set = if water <= 0 {
						4
					} else if count(Tile::grassland) == 0 {
						3
					} else if count(Tile::desert) != 0 {
						2
					} else {
						1
					};
				} else if kinds == 2 {
					if count(Tile::grassland) != 0 {
						if count(Tile::desert) != 0 {
							set = pick(&mut rng, 2) * 2 + 2;
						} else if count(Tile::plains) != 0 {
							set = pick(&mut rng, 2) * 3 + 1;
						} else {
							// Grassland and one other: of the four tiles,
							// water is 2, and hills, mountains or a volcano 1;
							// any other is 1 where one of the nine around it
							// (itself among them) is neither coast nor
							// grassland, which are 0 else, but for one time in
							// four (a generator of the tile's own). Where one
							// stayed 0, set 5, else a set drawn of three.
							let mut smooth = 0u8;
							let drawn = pick(&mut rng, 3);
							let mut rough = [0i32; 4];
							for k in 0..4 {
								let map = &cx.gs.scenario.map;
								let q = corner(map, k as i32);
								if !on_map(map, q) {
									continue;
								}
								if frame[terrains + k] >= Tile::coast {
									rough[k] = 2;
									continue;
								}
								if hilly(terrain_of(cx.gs, at_xy(cx.gs, q.x, q.y))) {
									rough[k] = 1;
									continue;
								}
								let mut plain = 1u8;
								for n in 0..9 {
									let o = offset_of(n, &mut dx_at, &mut dy_at);
									let r = wrapped(map, q.x, q.y, o.x, o.y);
									if !on_map(map, r) {
										continue;
									}
									let t = terrain_of(cx.gs, at_xy(cx.gs, r.x, r.y));
									if t == Tile::coast {
										continue;
									}
									if base_of(cx.gs, at_xy(cx.gs, r.x, r.y)) != Tile::grassland
										|| hilly(t)
									{
										plain = 0;
										rough[k] = 1;
									}
								}
								rng2.state = seed
									.wrapping_add(
										(map.tile_index(q.x, q.y) as u32).wrapping_mul(101),
									)
									.wrapping_add(0x1d9d3);
								step(&mut rng2, 5);
								if plain != 0 && draw(&mut rng2, 4) == 0 {
									rough[k] = 1;
									plain = 0;
								}
								smooth |= plain;
							}
							if smooth != 0 {
								set = 5;
								picture =
									(rough[0] + rough[1] * 3 + rough[2] * 9 + rough[3] * 27) as u32;
								by_digits = false;
							} else {
								set = drawn;
							}
						}
					} else if count(Tile::desert) != 0 {
						set = if count(Tile::plains) != 0 {
							pick(&mut rng, 2) + 3
						} else {
							pick(&mut rng, 2) + 2
						};
					} else if count(Tile::plains) != 0 {
						set = pick(&mut rng, 2) * 2 + 1;
					}
				} else if count(Tile::grassland) != 0 {
					set = 5;
					let mut v = 0i32;
					let mut weight = 1i32;
					for _ in 0..4 {
						v += rng.draw(2) * weight;
						weight *= 3;
					}
					picture = v as u32;
					by_digits = false;
				} else if count(Tile::desert) != 0 {
					set = pick(&mut rng, 3) + 2;
				} else if count(Tile::plains) != 0 {
					set = pick(&mut rng, 3) + 1;
					if set >= 2 {
						set += 1;
					}
				}
				if by_digits && set < 5 {
					picture = match set {
						0 => digits(Tile::tundra, Tile::grassland),
						1 => digits(Tile::plains, Tile::grassland),
						3 => digits(Tile::desert, Tile::plains),
						_ => digits(Tile::desert, Tile::grassland),
					};
				}
			}
			let t = tile(cx.gs);
			cx.gs.tiles[t].set_art(((set as u32) << 8 | (picture & 0xffff)) as i32);
		}
		if found_again {
			Map::find_landmasses(cx.gs);
		}
	}

	/// The first neighbour (of the eight) that is land other than tundra or
	/// grassland makes a tundra grassland, and the first that is land makes a
	/// sea or ocean coast. With bit 22 the tile stays as it is and each such
	/// neighbour changes instead: to grassland (forest again where it was
	/// forest), or to coast.
	pub fn fix_tundra_and_coasts(cx: &mut Cx<'_>) {
		let mut dx_at = 0;
		let mut dy_at = 0;
		const function: &str = "map_fix_tundra_and_coasts";
		let mut i = 0u32;
		while (i as i32) < i32::from(cx.gs.scenario.map.tile_count) {
			let index = i;
			i += 1;
			let tile = |gs: &GameState| at_index(gs, index);
			let marked = |gs: &GameState| gs.tiles[tile(gs)].get_features() & kept != 0;
			let tundra = base_of(cx.gs, tile(cx.gs)) == Tile::tundra;
			if !tundra
				&& base_of(cx.gs, tile(cx.gs)) != Tile::ocean
				&& base_of(cx.gs, tile(cx.gs)) != Tile::sea
			{
				continue;
			}
			let p = cx.gs.scenario.map.tile_coords(index as i32, function);
			let x16 = (p.x as u32 & 0xffff) as i32;
			let y16 = (p.y as u32 & 0xffff) as i32;
			for n in 1..9 {
				let o = offset_of(n, &mut dx_at, &mut dy_at);
				let q = wrapped(&cx.gs.scenario.map, x16, y16, o.x, o.y);
				if !on_map(&cx.gs.scenario.map, q) {
					continue;
				}
				let t = at_xy(cx.gs, q.x, q.y);
				if is_water(cx.gs, t) {
					continue;
				}
				if tundra {
					if base_of(cx.gs, t) == Tile::tundra || base_of(cx.gs, t) == Tile::grassland {
						continue;
					}
					if marked(cx.gs) {
						let forest = terrain_of(cx.gs, t) == Tile::forest;
						set_terrain(cx, t, Tile::grassland, q.x, q.y);
						if forest {
							set_terrain(cx, t, Tile::forest, q.x, q.y);
						}
						continue;
					}
					let forest = terrain_of(cx.gs, tile(cx.gs)) == Tile::forest;
					set_terrain(cx, tile(cx.gs), Tile::grassland, x16, y16);
					if forest {
						set_terrain(cx, tile(cx.gs), Tile::forest, x16, y16);
					}
					break;
				}
				if marked(cx.gs) {
					set_terrain(cx, t, Tile::coast, q.x, q.y);
					continue;
				}
				set_terrain(cx, tile(cx.gs), Tile::coast, x16, y16);
				break;
			}
		}
	}

	/// The generator is seeded with the seed plus 29 times the region,
	/// stepped four times. Each of the sixteen walks starts at (x, y),
	/// wrapped, and steps from a random one of the four tiles that share an
	/// edge with the tile, trying them in turn; where none will do, the walks
	/// end. Where fewer than four tiles joined, it gives tiles away again
	/// (below): the four words at the end of the frame hold the regions of the
	/// tiles around one, set only for those on the map, so that one off the
	/// map keeps the last value there, of an earlier look or call, as in the
	/// original: `around_carried`, make_regions' words, which it starts at no
	/// region before the first look instead of leaving stack garbage; none
	/// outside make_regions, where the words are the frame's own, zeros.
	pub fn grow_region(
		gs: &mut GameState,
		x: i32,
		y: i32,
		region: u16,
		around_carried: Option<&mut [u16; 4]>,
	) {
		let mut rng = Random::default();
		let mut dx_at = 0;
		let mut dy_at = 0;
		let mut around = [0u16; 4];
		fn region_index(map: &Map, p: Place) -> usize {
			map.tile_index(p.x, p.y) as usize
		}
		let region_at = |gs: &GameState, p: Place| -> u16 {
			let map = &gs.scenario.map;
			map.tile_regions.as_ref().expect("the generation's regions")[region_index(map, p)]
		};
		let set_region = |gs: &mut GameState, p: Place, v: u16| {
			let map = &mut gs.scenario.map;
			let index = region_index(map, p);
			map.tile_regions.as_mut().expect("the generation's regions")[index] = v;
		};
		let same_land = |gs: &GameState, a: Place, b: Place| {
			let tb = at_xy(gs, b.x, b.y);
			landmass_of(gs, at_xy(gs, a.x, a.y)) == landmass_of(gs, tb)
		};
		let kind_at =
			|gs: &GameState, p: Place| gs.tiles[at_xy(gs, p.x, p.y)].is_hills_or_mountains();

		if let Some(carried) = &around_carried {
			around = **carried;
		}
		let mut placed = 0u8;
		let mut before = 0u8;
		rng.state = (gs.scenario.map.seed as u32).wrapping_add(u32::from(region) * 29);
		step(&mut rng, 4);
		let mut walk = 0u32;
		while (walk as u16) < 16 {
			walk += 1;
			let mut at = wrapped(&gs.scenario.map, x, y, 0, 0);
			let mut steps = 0u8;
			let kind = kind_at(gs, Place { x, y });
			let mut stuck = false;
			while region_at(gs, at) != 0xffff {
				let mut d = draw(&mut rng, 4) as u8;
				let mut moved = false;
				for _ in 0..4 {
					d %= 4;
					let map = &gs.scenario.map;
					let to = wrapped(map, at.x, at.y, edge_dx[d as usize], edge_dy[d as usize]);
					if !on_map(map, to) || !same_land(gs, at, to) || kind_at(gs, to) != kind {
						d = d.wrapping_add(1);
						continue;
					}
					let r = region_at(gs, to);
					if r < 0xffff && r != region {
						d = d.wrapping_add(1);
						continue;
					}
					moved = true;
					at = to;
					break;
				}
				if !moved {
					stuck = true;
					break;
				}
				steps += 1;
				if steps >= 3 {
					break;
				}
			}
			if stuck {
				break;
			}
			if steps >= 3 {
				continue;
			}
			set_region(gs, at, region);
			placed = placed.wrapping_add(1);
		}

		// The tiles at neighbour 1 and 0 of (x, y) (its first neighbour, then
		// itself) that are in the region leave it for the region that the
		// most of the four around them are in, or else the last of them in
		// one, while that keeps changing the count and it is under four.
		if placed < 4 {
			loop {
				if placed == before {
					break;
				}
				before = placed;
				for n in (0..=1).rev() {
					let o = offset_of(n, &mut dx_at, &mut dy_at);
					let p = wrapped(&gs.scenario.map, x, y, o.x, o.y);
					if !on_map(&gs.scenario.map, p)
						|| !same_land(gs, Place { x, y }, p)
						|| region_at(gs, p) != region
					{
						continue;
					}
					for q in 0..4 {
						let e = wrapped(&gs.scenario.map, p.x, p.y, edge_dx[q], edge_dy[q]);
						if !on_map(&gs.scenario.map, e) {
							continue;
						}
						around[q] = 0xffff;
						if !same_land(gs, Place { x, y }, e) {
							continue;
						}
						let r = region_at(gs, e);
						if r != region {
							around[q] = r;
						}
					}
					let a = around;
					const none: u16 = 0xffff;
					let to = if a[0] != none && (a[0] == a[1] || a[0] == a[2] || a[0] == a[3]) {
						a[0]
					} else if a[1] != none && (a[1] == a[2] || a[1] == a[3]) {
						a[1]
					} else if a[2] != none && a[2] == a[3] {
						a[2]
					} else if a[3] != none {
						a[3]
					} else if a[2] != none {
						a[2]
					} else if a[1] != none {
						a[1]
					} else if a[0] != none {
						a[0]
					} else {
						continue;
					};
					set_region(gs, p, to);
					placed = placed.wrapping_sub(1);
				}
				if placed >= 4 {
					break;
				}
			}
		}
		if placed != 0 {
			let land = landmass_of(gs, at_xy(gs, x, y)) as i16;
			let regions = gs
				.scenario
				.map
				.landmass_regions
				.as_mut()
				.expect("the generation's regions");
			regions[land as usize] = regions[land as usize].wrapping_add(1);
		}
		if let Some(carried) = around_carried {
			*carried = around;
		}
	}

	/// A tile's chill is its latitude, 0 at the middle row and 90 at the
	/// edges (180 * |height / 2 - y| / height), plus a noise map's value less
	/// 128, times 30 / 256; within two tiles of water it changes: in the band
	/// from 23 to 47 two more per step nearer, else one less. The final
	/// temperature and climate set the bands: of jungle below `jungle`, of
	/// desert and of plains between their bounds, and grassland else; above
	/// `cold` the features' pine forest, and tundra where the latitude is
	/// above `tundra`; between the middle of `jungle` and `cold` a pine forest
	/// one time in two; below `marsh`, grassland and jungle become marsh by a
	/// draw of 100, more likely near water. The tiles go in a shuffled order
	/// (a generator seeded with the seed plus 0xf0ff3), and each terrain
	/// spreads over the tile's region. Then forests where a second noise map
	/// is between its 70th and 100th percentiles (10 lower for plains), but
	/// not on desert, hills, mountains, volcanoes, jungle or marsh; and a
	/// mountain gets snow where a draw of 100 is under a chance of 50 that
	/// halves at each ring, for each tile within three of it that is tundra
	/// or (within two) snow-capped.
	pub fn make_climate(cx: &mut Cx<'_>) {
		let mut noise = Box::<NoiseMap>::default();
		let mut rng = Random::default();
		let mut dx_at = 0;
		let mut dy_at = 0;
		const function: &str = "map_make_climate";
		let w = cx.gs.scenario.map.world;

		// The bands, by the final temperature and climate: a value outside 0
		// to 2, which finalize_settings never leaves, would leave the
		// original's locals unset.
		let (mut jungle, cold, tundra, marsh, marsh_near) = match w.final_temperature {
			0 => (3, 0x23, 0x2d, 10, 3),
			1 => (4, 0x32, 0x3c, 12, 5),
			2 => (5, 0x37, 0x41, 0x10, 7),
			_ => (0, 0, 0, 0, 0),
		};
		let (jungle_marsh, grass_marsh, plains_low, plains_high, desert_low, desert_high) =
			match w.final_aridity {
				0 => {
					jungle -= 1;
					(7, 2, 12, 0x2c, 0xd, 0x22)
				}
				1 => (10, 5, 0xe, 0x2a, 0x11, 0x1e),
				2 => {
					jungle += 2;
					(0xf, 8, 0x10, 0x28, 0x14, 0x1b)
				}
				_ => (0, 0, 0, 0, 0, 0),
			};
		let middle = (cold + jungle) / 2;

		let count = u32::from(cx.gs.scenario.map.tile_count);
		let mut order = vec![0u16; (count & 0xffff) as usize];
		let mut visited = vec![0u8; (u32::from(cx.gs.scenario.map.tile_count) & 0xffff) as usize];
		let seed = cx.gs.scenario.map.seed as u32;
		rng.state = seed.wrapping_add(0xf0ff3);
		let mut i = 0u32;
		while (i as u16) < cx.gs.scenario.map.tile_count {
			order[(i & 0xffff) as usize] = i as u16;
			visited[(i & 0xffff) as usize] = 0;
			i += 1;
		}
		let flags = if cx.gs.scenario.map.wrap_flags & Map::wraps_y != 0 {
			NoiseMap::wraps_x | NoiseMap::wraps_y
		} else {
			NoiseMap::wraps_x | NoiseMap::low_poles
		};
		let (width, height) = (cx.gs.scenario.map.width, cx.gs.scenario.map.height);
		noise.fill(
			width,
			height,
			3,
			flags,
			seed.wrapping_add(0x1e1735) as i32,
			None,
		);
		shuffle_words(&cx.gs.scenario.map, &mut rng, &mut order);

		let mut i = 0u32;
		while (i as u16) < cx.gs.scenario.map.tile_count {
			let index = u32::from(order[(i & 0xffff) as usize]);
			i += 1;
			let map = &cx.gs.scenario.map;
			let p = map.tile_coords(index as i32, function);
			let x16 = (p.x as u32 & 0xffff) as i32;
			let y16 = (p.y as u32 & 0xffff) as i32;
			let height = map.height;
			let mut from_middle = height / 2 - y16;
			from_middle = if from_middle < 0 {
				0 - from_middle
			} else {
				from_middle
			};
			let latitude = checked_div(from_middle * 180, height, function);
			let v = (noise.at(x16, y16) & 0xff) - 0x80;
			let mut chill = latitude + v * 30 / 256;
			if is_water(cx.gs, at_xy(cx.gs, p.x, p.y)) {
				continue;
			}

			// 2 next to water, 1 two tiles from it, else 0.
			let mut near = 0u8;
			let mut n = 1u32;
			while (n as u16) < 25 {
				let o = offset_of((n & 0xffff) as i32, &mut dx_at, &mut dy_at);
				let q = wrapped(map, x16, y16, o.x, o.y);
				if on_map16(map, q) && is_water(cx.gs, at_xy(cx.gs, q.x, q.y)) {
					near = if (n as u16) < 9 { 2 } else { 1 };
					break;
				}
				n += 1;
			}
			chill = if (0x17..0x30).contains(&chill) {
				chill + i32::from(near) * 2
			} else {
				chill - i32::from(near)
			};

			let tile = at_index(cx.gs, index);
			if chill > cold {
				set_feature(cx, tile, pine);
			} else if chill > middle && draw(&mut rng, 100) < 0x32 {
				set_feature(cx, tile, pine);
			}
			if visited[index as usize] != 0 {
				continue;
			}

			let mut terrain = Tile::grassland;
			if chill > plains_low && chill < plains_high {
				terrain = Tile::plains;
			}
			if chill > desert_low && chill < desert_high {
				terrain = Tile::desert;
			}
			if chill < jungle {
				terrain = Tile::jungle;
			} else if chill > cold && latitude > tundra {
				terrain = Tile::tundra;
			}
			if chill < marsh && (terrain == Tile::grassland || terrain == Tile::jungle) {
				let base = if terrain == Tile::grassland {
					grass_marsh
				} else {
					jungle_marsh
				};
				let share = i32::from(near) * marsh_near + base;
				if i32::from(draw(&mut rng, 100)) < share {
					terrain = Tile::marsh;
				}
			}
			Map::spread_terrain(cx, x16, y16, terrain, &mut visited);
		}

		noise.fill(
			width,
			height,
			5,
			flags,
			seed.wrapping_add(0x34b59e) as i32,
			None,
		);
		let forest_low = noise.threshold(0x46) & 0xff;
		let forest_high = noise.threshold(0x64) & 0xff;
		let mut i = 0u32;
		while (i as u16) < cx.gs.scenario.map.tile_count {
			let index = i & 0xffff;
			i += 1;
			if base_of(cx.gs, at_index(cx.gs, index)) == Tile::desert {
				continue;
			}
			let terrain = terrain_of(cx.gs, at_index(cx.gs, index));
			if terrain == Tile::jungle || hilly(terrain) || terrain == Tile::marsh {
				continue;
			}
			let p = cx.gs.scenario.map.tile_coords(index as i32, function);
			if is_water(cx.gs, at_xy(cx.gs, p.x, p.y)) {
				continue;
			}
			let mut v = noise.at((p.x as u32 & 0xffff) as i32, (p.y as u32 & 0xffff) as i32) & 0xff;
			if terrain == Tile::plains {
				v -= 10;
			}
			if v < forest_low || v > forest_high {
				continue;
			}
			set_terrain(cx, at_index(cx.gs, index), Tile::forest, -1, -1);
		}

		let mut i = 0u32;
		while (i as u16) < cx.gs.scenario.map.tile_count {
			let index = i & 0xffff;
			i += 1;
			if terrain_of(cx.gs, at_index(cx.gs, index)) != Tile::mountains {
				continue;
			}
			let p = cx.gs.scenario.map.tile_coords(index as i32, function);
			let x16 = (p.x as u32 & 0xffff) as i32;
			let y16 = (p.y as u32 & 0xffff) as i32;
			let mut chance = 0x32u8;
			let mut n = 0u32;
			while (n as u16) < 0x31 {
				let o = offset_of((n & 0xffff) as i32, &mut dx_at, &mut dy_at);
				let ring = n as u16;
				n += 1;
				let map = &cx.gs.scenario.map;
				let q = wrapped(map, x16, y16, o.x, o.y);
				if !on_map16(map, q) {
					continue;
				}
				if ring == 9 || ring == 0x19 {
					chance >>= 1;
				}
				if base_of(cx.gs, at_xy(cx.gs, q.x, q.y)) != Tile::tundra {
					if ring >= 0x19 {
						continue;
					}
					if cx.gs.tiles[at_xy(cx.gs, q.x, q.y)].is_snowcapped() == 0 {
						continue;
					}
				}
				if draw(&mut rng, 100) < u16::from(chance) {
					set_feature(cx, at_index(cx.gs, index), snowcap);
					break;
				}
			}
		}
	}

	/// The noise map's thresholds cut it into bands, by the final age: the
	/// tiles in the band from `low` to `high` and in that from `hills` to
	/// `mountains` become hills, those from `mountains` to `top` mountains,
	/// or volcanoes for a draw of 100 at or above `chance`. The draws before
	/// them, one per tile, are of a shuffle whose order nothing reads.
	pub fn make_hills(cx: &mut Cx<'_>) {
		let mut noise = Box::<NoiseMap>::default();
		let mut rng = Random::default();
		let map = &cx.gs.scenario.map;
		noise.fill(
			map.width,
			map.height,
			2,
			NoiseMap::wraps_x,
			map.seed.wrapping_add(0x9a2112),
			None,
		);
		rng.state = (map.seed as u32).wrapping_add(0xd431);
		if map.tile_count != 0 {
			let mut i = 0u32;
			loop {
				draw(&mut rng, u32::from(map.tile_count) - i);
				i += 1;
				if (i as u16) >= map.tile_count {
					break;
				}
			}
		}
		let cut = |percent: u8| noise.threshold(percent) as u8;
		let (low, high, hills, mountains, top, chance);
		match map.world.final_age {
			0 => {
				(low, high, hills, mountains, top, chance) = (
					cut(0x12),
					cut(0x1c),
					cut(0x37),
					cut(0x41),
					cut(0x4d),
					0x5eu8,
				);
			}
			1 => {
				(low, high, hills, mountains) = (cut(0x14), cut(0x19), cut(0x3f), cut(0x46));
				(chance, top) = (0x60, cut(0x4d));
			}
			_ => {
				(low, high, hills, mountains) = (cut(0x15), cut(0x18), cut(0x42), cut(0x46));
				(chance, top) = (0x62, cut(0x4a));
			}
		}
		let mut i = 0u32;
		while (i as u16) < cx.gs.scenario.map.tile_count {
			let index = i;
			i += 1;
			let map = &cx.gs.scenario.map;
			let p = map.tile_coords(index as i32, "map_make_hills");
			if terrain_of(cx.gs, at_xy(cx.gs, p.x, p.y)) != Tile::grassland {
				continue;
			}
			let v = noise.at((p.x as u32 & 0xffff) as i32, (p.y as u32 & 0xffff) as i32) as u8;
			if v > top {
				continue;
			}
			let terrain = if v >= mountains {
				if draw(&mut rng, 100) < u16::from(chance) {
					Tile::mountains
				} else {
					Tile::volcano
				}
			} else if v >= hills || (v <= high && v >= low) {
				Tile::hills
			} else {
				continue;
			};
			set_terrain(cx, at_index(cx.gs, index & 0xffff), terrain, -1, -1);
		}
	}

	/// The tiles in a shuffled order (a generator seeded with the seed plus
	/// 0xd431); each land tile in no region yet starts one of its landmass,
	/// the next of its count. Where a landmass already has 0xffff regions,
	/// which takes as many calls, a tile joins the region of a tile that
	/// shares an edge with one of the same landmass after it in the order
	/// (from a random one of the four), else of any neighbour (from a random
	/// one of the eight), until it has one. grow_region is called where the
	/// original calls it, and the words it leaves at its frame's end, which
	/// its next call reads again as the original's does, are carried from
	/// one call to the next.
	pub fn make_regions(gs: &mut GameState) {
		let mut rng = Random::default();
		let mut dx_at = 0;
		let mut dy_at = 0;
		const function: &str = "map_make_regions";

		let mut order = vec![0u16; (u32::from(gs.scenario.map.tile_count) & 0xffff) as usize];
		{
			let map = &mut gs.scenario.map;
			let tile_count = map.tile_count;
			let tile_regions = map.tile_regions.as_mut().expect("the generation's regions");
			let mut i = 0u32;
			while (i as u16) < tile_count {
				tile_regions[(i & 0xffff) as usize] = 0xffff;
				order[(i & 0xffff) as usize] = i as u16;
				i += 1;
			}
		}
		let mut k = 0u32;
		while ((k & 0xffff) as i32) < gs.scenario.map.continent_count() {
			gs.scenario
				.map
				.landmass_regions
				.as_mut()
				.expect("the generation's regions")[(k & 0xffff) as usize] = 0;
			k += 1;
		}
		rng.state = (gs.scenario.map.seed as u32).wrapping_add(0xd431);
		shuffle_words(&gs.scenario.map, &mut rng, &mut order);
		// The four neighbour-region words grow_region carries across calls:
		// start at no region (0xffff) before the map's first look instead of
		// reading whatever shuffle_words left on the original's stack.
		let mut around = [0xffffu16; 4];

		let at = |j: u32| u32::from(order[(j & 0xffff) as usize]);
		let region_of = |gs: &GameState, index: u32| {
			gs.scenario
				.map
				.tile_regions
				.as_ref()
				.expect("the generation's regions")[(index & 0xffff) as usize]
		};
		let landmass_at = |gs: &GameState, index: u32| landmass_of(gs, at_index(gs, index));
		// Tile j joins the region of a neighbour of its landmass that has
		// one: of the four that share an edge with it (`edges`), or of the
		// eight.
		let mut join = |gs: &mut GameState, rng: &mut Random, i: u32, j: u32, edges: bool| {
			if landmass_at(gs, at(j)) != landmass_at(gs, at(i)) {
				return false;
			}
			let index = at(j);
			if region_of(gs, index) < 0xffff {
				return false;
			}
			let map = &gs.scenario.map;
			let p = map.tile_coords(index as i32, function);
			let x = (p.x as u32 & 0xffff) as i32;
			let y = (p.y as u32 & 0xffff) as i32;
			let ways: u16 = if edges { 4 } else { 8 };
			let mut d = draw(rng, u32::from(ways)) as u8;
			let mut k = 0u32;
			while (k as u16) < ways {
				d = if edges { d % 4 } else { d % 8 };
				let q = if edges {
					wrapped(map, x, y, edge_dx[d as usize], edge_dy[d as usize])
				} else {
					let o = offset_of(i32::from(d) + 1, &mut dx_at, &mut dy_at);
					wrapped(map, x, y, o.x, o.y)
				};
				k += 1;
				d = d.wrapping_add(1);
				if !on_map16(map, q) {
					continue;
				}
				let n = at_xy(gs, q.x, q.y);
				if landmass_of(gs, at_xy(gs, p.x, p.y)) != landmass_of(gs, n) {
					continue;
				}
				let r = region_of(gs, map.tile_index(q.x, q.y) as u32);
				if r < 0xffff {
					gs.scenario
						.map
						.tile_regions
						.as_mut()
						.expect("the generation's regions")[at(j) as usize] = r;
					return true;
				}
			}
			false
		};

		let mut i = 0u32;
		while (i as u16) < gs.scenario.map.tile_count {
			if region_of(gs, at(i)) < 0xffff {
				i += 1;
				continue;
			}
			if is_water(gs, at_index(gs, at(i))) {
				i += 1;
				continue;
			}
			let land = landmass_at(gs, at(i)) as i16;
			let regions = gs
				.scenario
				.map
				.landmass_regions
				.as_ref()
				.expect("the generation's regions");
			if regions[land as usize] < 0xffff {
				let index = at(i);
				let p = gs.scenario.map.tile_coords(index as i32, function);
				let region = regions[landmass_at(gs, index & 0xffff) as i16 as usize];
				Map::grow_region(
					gs,
					(p.x as u32 & 0xffff) as i32,
					(p.y as u32 & 0xffff) as i32,
					region,
					Some(&mut around),
				);
				i += 1;
				continue;
			}
			if region_of(gs, at(i)) < 0xffff {
				i += 1;
				continue;
			}
			loop {
				let mut joined = false;
				let mut j = i;
				while (j as u16) < gs.scenario.map.tile_count {
					joined |= join(gs, &mut rng, i, j, true);
					j += 1;
				}
				if !joined {
					let mut j = i;
					while (j as u16) < gs.scenario.map.tile_count {
						if join(gs, &mut rng, i, j, false) {
							break;
						}
						j += 1;
					}
				}
				if region_of(gs, at(i)) < 0xffff {
					break;
				}
			}
			i += 1;
		}
	}

	/// Recursive, depth first, in neighbor_offset's order of the eight.
	pub fn spread_terrain(cx: &mut Cx<'_>, x: i32, y: i32, terrain: i32, visited: &mut [u8]) {
		let mut dx_at = 0;
		let mut dy_at = 0;
		let here = cx.gs.scenario.map.tile_index(x, y) as u32;
		visited[here as usize] = 1;
		let stops = |gs: &GameState, tx: i32, ty: i32| hilly(terrain_of(gs, at_xy(gs, tx, ty)));
		if stops(cx.gs, x, y) {
			return;
		}
		if terrain != Tile::grassland {
			set_terrain(cx, at_xy(cx.gs, x, y), terrain, -1, -1);
		}
		for n in 1..9 {
			let o = offset_of(n, &mut dx_at, &mut dy_at);
			let map = &cx.gs.scenario.map;
			let q = wrapped(map, x, y, o.x, o.y);
			if !on_map(map, q) {
				continue;
			}
			let t = at_xy(cx.gs, x, y);
			if landmass_of(cx.gs, at_xy(cx.gs, q.x, q.y)) != landmass_of(cx.gs, t) {
				continue;
			}
			let there = map.tile_index(q.x, q.y) as u32;
			let regions = map.tile_regions.as_ref().expect("the generation's regions");
			if regions[here as usize] != regions[there as usize] {
				continue;
			}
			if stops(cx.gs, q.x, q.y) {
				continue;
			}
			if visited[there as usize] != 0 {
				continue;
			}
			Map::spread_terrain(cx, q.x, q.y, terrain, visited);
		}
	}
}
