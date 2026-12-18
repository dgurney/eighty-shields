//! Map generation's land terrain and its fixes: hills and mountains, the
//! regions of each landmass, their climate's terrain, forests and snow-capped
//! mountains, the bonus grassland, and the map's slot 0x80, which fixes what
//! the terrain's art can't draw.
//!
//! Each step seeds a random generator of its own from the map's seed (and a
//! tile's index or a region's) and draws from it in the original's order.

use civ3_base::x86::checked_div;

use crate::map::map::neighbor_offset;
use crate::map::{Civ3World, Tile, TileCoords, TileRef};
use crate::map_generation::NoiseMap;
use crate::random::Civ3Random;
use crate::save::TempFile;
use crate::state::{Cx, GameState};

const STR_CIV3XINF_DAT: &[u8] = b"Civ3XInf.dat";
const STR_FIXED_1ST_TRY: &[u8] = b"* * * * * * * * * * * * * * * * Fixed on 1st try!\n";
const STR_FIXED_2ND_TRY: &[u8] = b"* * * * * * * * * * * * * * * * Fixed on 2nd try!\n";
const STR_FIXED_3RD_TRY: &[u8] = b"* * * * * * * * * * * * * * * * Fixed on 3rd try!\n";
const STR_JAIMO_ZIP: &[u8] = b"Extras\\Jaimo.zip";

/// A draw of `limit`, as the callers compare it: its low word.
fn draw(rng: &mut Civ3Random, limit: u32) -> u16 {
	rng.draw(limit) as u16
}

fn step(rng: &mut Civ3Random, times: i32) {
	for _ in 0..times {
		rng.step();
	}
}

/// A tile's place, by the low word of its index: rows of width / 2 tiles,
/// whose x are even in even rows and odd in odd ones. The original divides
/// with idiv.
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

/// Whether a place is on the map; some of the steps ask it of the low words
/// of its coordinates.
fn on_map(map: &Civ3World, place: Place) -> bool {
	place.x >= 0 && place.x < map.width && place.y >= 0 && place.y < map.height
}

fn on_map16(map: &Civ3World, place: Place) -> bool {
	((place.x as u32 & 0xffff) as i32) < map.width
		&& ((place.y as u32 & 0xffff) as i32) < map.height
}

/// The offset of the n-th tile around one (neighbor_offset).
fn offset_of(n: i32) -> Place {
	let (dx_at, dy_at) = neighbor_offset(n);
	Place { x: dx_at, y: dy_at }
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

fn landmass_of(gs: &GameState, tile: TileRef) -> u16 {
	gs.tiles[tile].continent() as u16
}

fn terrain_of(gs: &GameState, tile: TileRef) -> i32 {
	gs.tiles[tile].terrain_type()
}

fn base_of(gs: &GameState, tile: TileRef) -> i32 {
	gs.tiles[tile].base_terrain()
}

fn is_water(gs: &GameState, tile: TileRef) -> bool {
	gs.tiles[tile].is_water()
}

/// The terrain set at the tile, the map's display told at (x, y), or nothing
/// for -1.
fn set_terrain(cx: &mut Cx<'_>, tile: TileRef, terrain: i32, x: i32, y: i32) {
	Tile::change_terrain(cx, tile, terrain, x, y);
}

fn set_feature(cx: &mut Cx<'_>, tile: TileRef, bits: u32) {
	Tile::set_flags(cx, tile, Tile::FEATURES as i32, bits, -1, -1);
}

fn hilly(terrain: i32) -> bool {
	terrain == Tile::HILLS || terrain == Tile::MOUNTAINS || terrain == Tile::VOLCANO
}

// The features these steps set and read are snow-capped mountains, pine
// forests, and a tile that the fixes keep
// as it is, changing its neighbour instead (safe_change_terrain marks a
// changed tile's neighbours with it around its call of slot 0x80, and
// Map_impl_generate clears it after its own).
const SNOWCAP: u32 = 1 << 20;
const PINE: u32 = 1 << 21;
const KEPT: u32 = 1 << 22;

/// The tiles' indices at `order`, words, shuffled: each in turn swapped with
/// one at or after it, drawn from `rng`.
fn shuffle_words(map: &Civ3World, rng: &mut Civ3Random, order: &mut [u16]) {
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

/// The Jaimo Easter egg unlocks in 2003. The game never creates Extras,
/// so on installs without it the temporary archive has nowhere to go.
fn unpack_jaimo() {
	if civ3_core::timer::local_time().year + 1900 < 2003
		|| civ3_io::file::attributes(STR_JAIMO_ZIP).is_ok()
		|| !civ3_io::file::attributes(b"Extras").is_ok_and(|a| a.directory)
	{
		return;
	}
	let mut temp = TempFile::new();
	let file = temp.decompress_file(STR_CIV3XINF_DAT, None);
	// On failure decompress_file returns the original install file.
	if file != STR_CIV3XINF_DAT {
		let _ = civ3_io::file::rename(file, STR_JAIMO_ZIP);
	}
	temp.delete_file();
}

#[test]
fn jaimo_only_unpacks_into_an_existing_folder_once() {
	use std::fs;

	let install = tempfile::tempdir().unwrap();
	let dir = install.path().join("Conquests");
	fs::create_dir(&dir).unwrap();
	let source = dir.join("Civ3XInf.dat");
	let archive = dir.join("Extras/Jaimo.zip");
	let scratch = dir.join("save0.tmp");
	let payload = b"Jaimo test archive";
	fs::write(&source, payload).unwrap();
	let _files = crate::testing::files(install.path(), None);
	assert_eq!(TempFile::new().compress_file(STR_CIV3XINF_DAT, None), 0);

	// Opening the temporary file would truncate it even if the move failed.
	fs::write(&scratch, b"untouched").unwrap();
	unpack_jaimo();
	assert_eq!(fs::read(&scratch).unwrap(), b"untouched");
	assert!(!dir.join("Extras").exists());
	fs::remove_file(&scratch).unwrap();

	civ3_io::file::make_directory(b"Extras").unwrap();
	unpack_jaimo();
	assert_eq!(fs::read(&archive).unwrap(), payload);
	assert!(!scratch.exists());
	fs::write(&archive, b"already here").unwrap();
	unpack_jaimo();
	assert_eq!(fs::read(&archive).unwrap(), b"already here");

	// If no temporary file can be opened, the source must stay in place.
	civ3_io::file::remove(STR_JAIMO_ZIP).unwrap();
	for n in 0..TempFile::NAME_COUNT {
		civ3_io::file::make_directory(format!("save{n}.tmp").as_bytes()).unwrap();
	}
	unpack_jaimo();
	assert!(source.is_file());
	assert!(!archive.exists());
}

impl Civ3World {
	/// The order is of dwords, swapped as the shuffles of words are.
	pub fn place_bonus_grassland(cx: &mut Cx<'_>) {
		let mut rng = Civ3Random {
			state: (cx.gs.scenario.map.seed as u32).wrapping_add(0x8cf78),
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
			if base_of(cx.gs, at_index(cx.gs, index)) != Tile::GRASSLAND {
				continue;
			}
			if cx.gs.tiles[at_index(cx.gs, index)].resource() != -1 {
				continue;
			}
			if draw(&mut rng, 3) != 0 {
				continue;
			}
			set_feature(cx, at_index(cx.gs, index), Tile::BONUS_SHIELD);
		}
	}

	/// The terrain's fixes after a reset (0x005ebe80): the tundra and the
	/// coasts, the terrain's art, then the Extras chore.
	pub fn fix_world(cx: &mut Cx<'_>) {
		Civ3World::fix_tundra_and_coasts(cx);
		Civ3World::choose_terrain_art(cx);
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
		let mut rng2 = Civ3Random::default();
		let mut rng = Civ3Random::default();
		const FUNCTION: &str = "map_choose_terrain_art";
		let mut found_again = false;
		let mut i = 0u32;
		while (i as u16) < cx.gs.scenario.map.tile_count {
			let index = i & 0xffff;
			i += 1;
			let seed = cx.gs.scenario.map.seed as u32;
			let coords = cx.gs.scenario.map.tile_coords(index as i32, FUNCTION);
			rng.state = seed
				.wrapping_add(index.wrapping_mul(101))
				.wrapping_add(0x1d9d3);
			step(&mut rng, 5);
			let x16 = (coords.x as u32 & 0xffff) as i32;
			let y16 = (coords.y as u32 & 0xffff) as i32;
			let corner =
				|map: &Civ3World, k: i32| wrapped(map, x16, y16, k / 2 - (k & 1), (k + 1) / 2 - 2);
			let tile = |gs: &GameState| at_index(gs, index);

			// The counts of the 14 base terrains, then the four tiles'
			// terrains, as the original's frame has them: a base terrain of 14
			// or 15 counts in the first two tiles' terrains.
			let mut frame = [0i32; 18];
			const COUNTS: usize = 0;
			const TERRAINS: usize = 14;
			let mut kinds = 0;
			for attempt in 0..2 {
				for k in 0..4 {
					let map = &cx.gs.scenario.map;
					let q = corner(map, k);
					frame[TERRAINS + k as usize] = if on_map(map, q) {
						base_of(cx.gs, at_xy(cx.gs, q.x, q.y))
					} else {
						Tile::COAST
					};
				}
				for k in 0..14 {
					frame[COUNTS + k] = 0;
				}
				for k in 0..4 {
					let at = frame[TERRAINS + k] as usize;
					frame[at] += 1;
				}
				kinds = 0;
				for k in 0..14 {
					kinds += i32::from(frame[COUNTS + k] != 0);
				}
				if kinds < 4 {
					break;
				}
				if attempt != 0 {
					continue;
				}

				let odd = coords.y as u32 & 1 != 0;
				let own = at_xy(cx.gs, coords.x, coords.y);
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
				if take(cx, first, true, Some(STR_FIXED_1ST_TRY)) {
					continue;
				}
				let second = wrapped(&cx.gs.scenario.map, x16, y16, if odd { -1 } else { 1 }, -1);
				if take(cx, second, true, Some(STR_FIXED_2ND_TRY)) {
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
					set_terrain(cx, t, Tile::COAST, below.x, below.y);
				}
				civ3_core::process::debug_output(STR_FIXED_3RD_TRY);
			}

			// The set (-1 for none) and the picture.
			let mut set: i32 = -1;
			let mut picture: u32 = 0;
			let count = |terrain: i32| frame[COUNTS + terrain as usize];
			// The picture of the four tiles' terrains: per tile, 0 for `zero`,
			// 1 for `one`, else 2.
			let digits = |zero: i32, one: i32| {
				let mut v = 0u32;
				let mut weight = 1u32;
				for k in 0..4 {
					let terrain = frame[TERRAINS + k];
					if terrain != zero {
						v += if terrain == one { weight } else { 2 * weight };
					}
					weight *= 3;
				}
				v
			};
			let water = count(Tile::COAST) + count(Tile::SEA) + count(Tile::OCEAN);
			let pick = |rng: &mut Civ3Random, limit: u32| i32::from(draw(rng, limit));
			if kinds >= 4 {
				set = 6;
				picture = 0x50;
			} else if water >= 4 {
				// Sea 1, ocean 2, coast (or other) 0; all ocean or all sea is
				// one of 81 pictures of sets 8 and 7.
				set = 6;
				let mut weight = 1u32;
				for k in 0..4 {
					let terrain = frame[TERRAINS + k];
					picture += if terrain == Tile::SEA {
						weight
					} else if terrain == Tile::OCEAN {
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
				if count(Tile::TUNDRA) != 0 {
					set = 0;
				} else if kinds == 3 {
					set = if water <= 0 {
						4
					} else if count(Tile::GRASSLAND) == 0 {
						3
					} else if count(Tile::DESERT) != 0 {
						2
					} else {
						1
					};
				} else if kinds == 2 {
					if count(Tile::GRASSLAND) != 0 {
						if count(Tile::DESERT) != 0 {
							set = pick(&mut rng, 2) * 2 + 2;
						} else if count(Tile::PLAINS) != 0 {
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
								if frame[TERRAINS + k] >= Tile::COAST {
									rough[k] = 2;
									continue;
								}
								if hilly(terrain_of(cx.gs, at_xy(cx.gs, q.x, q.y))) {
									rough[k] = 1;
									continue;
								}
								let mut plain = 1u8;
								for n in 0..9 {
									let offset = offset_of(n);
									let r = wrapped(map, q.x, q.y, offset.x, offset.y);
									if !on_map(map, r) {
										continue;
									}
									let t = terrain_of(cx.gs, at_xy(cx.gs, r.x, r.y));
									if t == Tile::COAST {
										continue;
									}
									if base_of(cx.gs, at_xy(cx.gs, r.x, r.y)) != Tile::GRASSLAND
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
					} else if count(Tile::DESERT) != 0 {
						set = if count(Tile::PLAINS) != 0 {
							pick(&mut rng, 2) + 3
						} else {
							pick(&mut rng, 2) + 2
						};
					} else if count(Tile::PLAINS) != 0 {
						set = pick(&mut rng, 2) * 2 + 1;
					}
				} else if count(Tile::GRASSLAND) != 0 {
					set = 5;
					let mut v = 0i32;
					let mut weight = 1i32;
					for _ in 0..4 {
						v += rng.draw(2) * weight;
						weight *= 3;
					}
					picture = v as u32;
					by_digits = false;
				} else if count(Tile::DESERT) != 0 {
					set = pick(&mut rng, 3) + 2;
				} else if count(Tile::PLAINS) != 0 {
					set = pick(&mut rng, 3) + 1;
					if set >= 2 {
						set += 1;
					}
				}
				if by_digits && set < 5 {
					picture = match set {
						0 => digits(Tile::TUNDRA, Tile::GRASSLAND),
						1 => digits(Tile::PLAINS, Tile::GRASSLAND),
						3 => digits(Tile::DESERT, Tile::PLAINS),
						_ => digits(Tile::DESERT, Tile::GRASSLAND),
					};
				}
			}
			let t = tile(cx.gs);
			cx.gs.tiles[t].set_art_vert(((set as u32) << 8 | (picture & 0xffff)) as i32);
		}
		if found_again {
			Civ3World::find_continents(cx.gs);
		}
	}

	/// The first neighbour (of the eight) that is land other than tundra or
	/// grassland makes a tundra grassland, and the first that is land makes a
	/// sea or ocean coast. With bit 22 the tile stays as it is and each such
	/// neighbour changes instead: to grassland (forest again where it was
	/// forest), or to coast.
	pub fn fix_tundra_and_coasts(cx: &mut Cx<'_>) {
		const FUNCTION: &str = "map_fix_tundra_and_coasts";
		let mut i = 0u32;
		while (i as i32) < i32::from(cx.gs.scenario.map.tile_count) {
			let index = i;
			i += 1;
			let tile = |gs: &GameState| at_index(gs, index);
			let marked = |gs: &GameState| gs.tiles[tile(gs)].features() & KEPT != 0;
			let tundra = base_of(cx.gs, tile(cx.gs)) == Tile::TUNDRA;
			if !tundra
				&& base_of(cx.gs, tile(cx.gs)) != Tile::OCEAN
				&& base_of(cx.gs, tile(cx.gs)) != Tile::SEA
			{
				continue;
			}
			let coords = cx.gs.scenario.map.tile_coords(index as i32, FUNCTION);
			let x16 = (coords.x as u32 & 0xffff) as i32;
			let y16 = (coords.y as u32 & 0xffff) as i32;
			for n in 1..9 {
				let offset = offset_of(n);
				let q = wrapped(&cx.gs.scenario.map, x16, y16, offset.x, offset.y);
				if !on_map(&cx.gs.scenario.map, q) {
					continue;
				}
				let t = at_xy(cx.gs, q.x, q.y);
				if is_water(cx.gs, t) {
					continue;
				}
				if tundra {
					if base_of(cx.gs, t) == Tile::TUNDRA || base_of(cx.gs, t) == Tile::GRASSLAND {
						continue;
					}
					if marked(cx.gs) {
						let forest = terrain_of(cx.gs, t) == Tile::FOREST;
						set_terrain(cx, t, Tile::GRASSLAND, q.x, q.y);
						if forest {
							set_terrain(cx, t, Tile::FOREST, q.x, q.y);
						}
						continue;
					}
					let forest = terrain_of(cx.gs, tile(cx.gs)) == Tile::FOREST;
					set_terrain(cx, tile(cx.gs), Tile::GRASSLAND, x16, y16);
					if forest {
						set_terrain(cx, tile(cx.gs), Tile::FOREST, x16, y16);
					}
					break;
				}
				if marked(cx.gs) {
					set_terrain(cx, t, Tile::COAST, q.x, q.y);
					continue;
				}
				set_terrain(cx, tile(cx.gs), Tile::COAST, x16, y16);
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
	/// original: `around_carried`, build_regions' words, which it starts at no
	/// region before the first look instead of leaving stack garbage; none
	/// outside build_regions, where the words are the frame's own, zeros.
	pub fn grow_region(
		gs: &mut GameState,
		x: i32,
		y: i32,
		region: u16,
		around_carried: Option<&mut [u16; 4]>,
	) {
		let mut rng = Civ3Random::default();
		let mut around = [0u16; 4];
		fn region_index(map: &Civ3World, place: Place) -> usize {
			map.tile_index(place.x, place.y) as usize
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
					let to = wrapped(map, at.x, at.y, EDGE_DX[d as usize], EDGE_DY[d as usize]);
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
					let offset = offset_of(n);
					let p = wrapped(&gs.scenario.map, x, y, offset.x, offset.y);
					if !on_map(&gs.scenario.map, p)
						|| !same_land(gs, Place { x, y }, p)
						|| region_at(gs, p) != region
					{
						continue;
					}
					for q in 0..4 {
						let e = wrapped(&gs.scenario.map, p.x, p.y, EDGE_DX[q], EDGE_DY[q]);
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
					const NONE: u16 = 0xffff;
					let to = if a[0] != NONE && (a[0] == a[1] || a[0] == a[2] || a[0] == a[3]) {
						a[0]
					} else if a[1] != NONE && (a[1] == a[2] || a[1] == a[3]) {
						a[1]
					} else if a[2] != NONE && a[2] == a[3] {
						a[2]
					} else if a[3] != NONE {
						a[3]
					} else if a[2] != NONE {
						a[2]
					} else if a[1] != NONE {
						a[1]
					} else if a[0] != NONE {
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
	pub fn finalize_tiles(cx: &mut Cx<'_>) {
		let mut noise = Box::<NoiseMap>::default();
		let mut rng = Civ3Random::default();
		const FUNCTION: &str = "map_make_climate";
		let w = cx.gs.scenario.map.world;

		// The bands, by the final temperature and climate: a value outside 0
		// to 2, which pick_random_characteristics never leaves, would leave the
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
		let flags = if cx.gs.scenario.map.wrap_flags & Civ3World::WRAPS_Y != 0 {
			NoiseMap::WRAPS_X | NoiseMap::WRAPS_Y
		} else {
			NoiseMap::WRAPS_X | NoiseMap::LOW_POLES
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
			let coords = map.tile_coords(index as i32, FUNCTION);
			let x16 = (coords.x as u32 & 0xffff) as i32;
			let y16 = (coords.y as u32 & 0xffff) as i32;
			let height = map.height;
			let mut from_middle = height / 2 - y16;
			from_middle = if from_middle < 0 {
				0 - from_middle
			} else {
				from_middle
			};
			let latitude = checked_div(from_middle * 180, height, FUNCTION);
			let v = (noise.at(x16, y16) & 0xff) - 0x80;
			let mut chill = latitude + v * 30 / 256;
			if is_water(cx.gs, at_xy(cx.gs, coords.x, coords.y)) {
				continue;
			}

			// 2 next to water, 1 two tiles from it, else 0.
			let mut near = 0u8;
			let mut n = 1u32;
			while (n as u16) < 25 {
				let offset = offset_of((n & 0xffff) as i32);
				let q = wrapped(map, x16, y16, offset.x, offset.y);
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
				set_feature(cx, tile, PINE);
			} else if chill > middle && draw(&mut rng, 100) < 0x32 {
				set_feature(cx, tile, PINE);
			}
			if visited[index as usize] != 0 {
				continue;
			}

			let mut terrain = Tile::GRASSLAND;
			if chill > plains_low && chill < plains_high {
				terrain = Tile::PLAINS;
			}
			if chill > desert_low && chill < desert_high {
				terrain = Tile::DESERT;
			}
			if chill < jungle {
				terrain = Tile::JUNGLE;
			} else if chill > cold && latitude > tundra {
				terrain = Tile::TUNDRA;
			}
			if chill < marsh && (terrain == Tile::GRASSLAND || terrain == Tile::JUNGLE) {
				let base = if terrain == Tile::GRASSLAND {
					grass_marsh
				} else {
					jungle_marsh
				};
				let share = i32::from(near) * marsh_near + base;
				if i32::from(draw(&mut rng, 100)) < share {
					terrain = Tile::MARSH;
				}
			}
			Civ3World::spread_terrain(cx, x16, y16, terrain, &mut visited);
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
			if base_of(cx.gs, at_index(cx.gs, index)) == Tile::DESERT {
				continue;
			}
			let terrain = terrain_of(cx.gs, at_index(cx.gs, index));
			if terrain == Tile::JUNGLE || hilly(terrain) || terrain == Tile::MARSH {
				continue;
			}
			let coords = cx.gs.scenario.map.tile_coords(index as i32, FUNCTION);
			if is_water(cx.gs, at_xy(cx.gs, coords.x, coords.y)) {
				continue;
			}
			let mut v = noise.at(
				(coords.x as u32 & 0xffff) as i32,
				(coords.y as u32 & 0xffff) as i32,
			) & 0xff;
			if terrain == Tile::PLAINS {
				v -= 10;
			}
			if v < forest_low || v > forest_high {
				continue;
			}
			set_terrain(cx, at_index(cx.gs, index), Tile::FOREST, -1, -1);
		}

		let mut i = 0u32;
		while (i as u16) < cx.gs.scenario.map.tile_count {
			let index = i & 0xffff;
			i += 1;
			if terrain_of(cx.gs, at_index(cx.gs, index)) != Tile::MOUNTAINS {
				continue;
			}
			let coords = cx.gs.scenario.map.tile_coords(index as i32, FUNCTION);
			let x16 = (coords.x as u32 & 0xffff) as i32;
			let y16 = (coords.y as u32 & 0xffff) as i32;
			let mut chance = 0x32u8;
			let mut n = 0u32;
			while (n as u16) < 0x31 {
				let offset = offset_of((n & 0xffff) as i32);
				let ring = n as u16;
				n += 1;
				let map = &cx.gs.scenario.map;
				let q = wrapped(map, x16, y16, offset.x, offset.y);
				if !on_map16(map, q) {
					continue;
				}
				if ring == 9 || ring == 0x19 {
					chance >>= 1;
				}
				if base_of(cx.gs, at_xy(cx.gs, q.x, q.y)) != Tile::TUNDRA {
					if ring >= 0x19 {
						continue;
					}
					if !cx.gs.tiles[at_xy(cx.gs, q.x, q.y)].is_snowy_mountain() {
						continue;
					}
				}
				if draw(&mut rng, 100) < u16::from(chance) {
					set_feature(cx, at_index(cx.gs, index), SNOWCAP);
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
	pub fn build_hills(cx: &mut Cx<'_>) {
		let mut noise = Box::<NoiseMap>::default();
		let mut rng = Civ3Random::default();
		let map = &cx.gs.scenario.map;
		noise.fill(
			map.width,
			map.height,
			2,
			NoiseMap::WRAPS_X,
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
			let coords = map.tile_coords(index as i32, "map_make_hills");
			if terrain_of(cx.gs, at_xy(cx.gs, coords.x, coords.y)) != Tile::GRASSLAND {
				continue;
			}
			let v = noise.at(
				(coords.x as u32 & 0xffff) as i32,
				(coords.y as u32 & 0xffff) as i32,
			) as u8;
			if v > top {
				continue;
			}
			let terrain = if v >= mountains {
				if draw(&mut rng, 100) < u16::from(chance) {
					Tile::MOUNTAINS
				} else {
					Tile::VOLCANO
				}
			} else if v >= hills || (v <= high && v >= low) {
				Tile::HILLS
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
	pub fn build_regions(gs: &mut GameState) {
		let mut rng = Civ3Random::default();
		const FUNCTION: &str = "map_make_regions";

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
		let join = |gs: &mut GameState, rng: &mut Civ3Random, i: u32, j: u32, edges: bool| {
			if landmass_at(gs, at(j)) != landmass_at(gs, at(i)) {
				return false;
			}
			let index = at(j);
			if region_of(gs, index) < 0xffff {
				return false;
			}
			let map = &gs.scenario.map;
			let coords = map.tile_coords(index as i32, FUNCTION);
			let x = (coords.x as u32 & 0xffff) as i32;
			let y = (coords.y as u32 & 0xffff) as i32;
			let ways: u16 = if edges { 4 } else { 8 };
			let mut d = draw(rng, u32::from(ways)) as u8;
			let mut k = 0u32;
			while (k as u16) < ways {
				d = if edges { d % 4 } else { d % 8 };
				let q = if edges {
					wrapped(map, x, y, EDGE_DX[d as usize], EDGE_DY[d as usize])
				} else {
					let offset = offset_of(i32::from(d) + 1);
					wrapped(map, x, y, offset.x, offset.y)
				};
				k += 1;
				d = d.wrapping_add(1);
				if !on_map16(map, q) {
					continue;
				}
				let n = at_xy(gs, q.x, q.y);
				if landmass_of(gs, at_xy(gs, coords.x, coords.y)) != landmass_of(gs, n) {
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
				let coords = gs.scenario.map.tile_coords(index as i32, FUNCTION);
				let region = regions[landmass_at(gs, index & 0xffff) as i16 as usize];
				Civ3World::grow_region(
					gs,
					(coords.x as u32 & 0xffff) as i32,
					(coords.y as u32 & 0xffff) as i32,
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
		let here = cx.gs.scenario.map.tile_index(x, y) as u32;
		visited[here as usize] = 1;
		let stops = |gs: &GameState, tx: i32, ty: i32| hilly(terrain_of(gs, at_xy(gs, tx, ty)));
		if stops(cx.gs, x, y) {
			return;
		}
		if terrain != Tile::GRASSLAND {
			set_terrain(cx, at_xy(cx.gs, x, y), terrain, -1, -1);
		}
		for n in 1..9 {
			let offset = offset_of(n);
			let map = &cx.gs.scenario.map;
			let q = wrapped(map, x, y, offset.x, offset.y);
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
			Civ3World::spread_terrain(cx, q.x, q.y, terrain, visited);
		}
	}
}
