use crate::{
	art::{Art, MapColors, Picture, picture},
	world::Cell,
};
use anyhow::{Context, Result};
use civ3_game::{
	map::{Tile, map::neighbor_offset},
	random::Civ3Random,
};
use image::{Rgba, RgbaImage};
use std::{cell::RefCell, collections::HashMap, rc::Rc};

pub const SIDE: i32 = 448;
const MAX_STEP: i32 = 8;
pub const LAND: u16 = 0;
pub const WORKS: u16 = 1;
pub const GOODS: u16 = 2;
pub const TOWNS: u16 = 4;
pub const UNITS: u16 = 8;
pub const SIGNS: u16 = 16;
pub const NAMES: u16 = 32;
pub const GRID: u16 = 64;
pub const YIELDS: u16 = 128;
pub const COORDINATES: u16 = 256;
pub const TERRITORY: u16 = 512;
pub const OWNERS: u16 = 1024;
pub const COUNTS: u16 = 2048;
pub const CLEAN: u16 = 4096;
pub const FAST: u16 = 8192;
pub const BONUS: u16 = 16384;
pub const ALL: u16 = 63 | TERRITORY | COUNTS;
pub fn visible_layers(layers: u16) -> u16 {
	let mask = if layers & CLEAN == 0 {
		layers
	} else {
		layers & !(WORKS | SIGNS | TOWNS | UNITS | TERRITORY | OWNERS)
	};
	if layers & YIELDS == 0 {
		mask | BONUS
	} else {
		mask
	}
}

fn seeded(index: usize, seed: i32, factor: u32, steps: usize) -> Civ3Random {
	let mut rng = Civ3Random {
		state: (index as u32)
			.wrapping_mul(factor)
			.wrapping_add(seed as u32),
	};
	for _ in 0..steps {
		rng.step();
	}
	rng
}

#[derive(Clone)]
struct Stamp {
	x: i32,
	y: i32,
	img: Rc<RgbaImage>,
	layer: u16,
}
type Key = (i32, i32);
type Stack = HashMap<Key, Vec<Stamp>>;
#[derive(Default)]
struct Builder {
	parts: Stack,
	cuts: HashMap<(String, i32, i32, i32), Rc<RgbaImage>>,
}
impl Builder {
	fn add(&mut self, layer: u16, x: i32, y: i32, img: Rc<RgbaImage>) {
		let stamp = Stamp { x, y, img, layer };
		// Include a sample from the adjacent chunk on every side. The atlas
		// interpolates these pixels when the camera enlarges an image.
		for row in (y - MAX_STEP).div_euclid(SIDE)
			..=(y + stamp.img.height() as i32 - 1 + MAX_STEP).div_euclid(SIDE)
		{
			for col in (x - MAX_STEP).div_euclid(SIDE)
				..=(x + stamp.img.width() as i32 - 1 + MAX_STEP).div_euclid(SIDE)
			{
				self.parts
					.entry((col, row))
					.or_default()
					.push(stamp.clone());
			}
		}
	}
	fn tile(
		&mut self,
		art: &mut Art,
		layer: u16,
		name: &str,
		index: i32,
		h: i32,
		(x, y): (i32, i32),
	) -> Result<()> {
		let img = self.cut(art, name, index, h, 0)?;
		self.add(layer, x, y, img);
		Ok(())
	}
	fn cut(
		&mut self,
		art: &mut Art,
		name: &str,
		index: i32,
		h: i32,
		hidden: i32,
	) -> Result<Rc<RgbaImage>> {
		let key = (name.to_string(), index, h, hidden);
		let img = if let Some(img) = self.cuts.get(&key) {
			img.clone()
		} else {
			let sheet = art.terrain(name)?;
			let cols = if name == "landmark_terrain" {
				1
			} else {
				sheet.width() / 128
			};
			let col = (index as u32 % cols) * 128;
			let row = (index as u32 / cols) * h as u32;
			let mut img = image::imageops::crop_imm(sheet, col, row, 128, h as u32).to_image();
			if hidden != 0 {
				for (x, y, p) in img.enumerate_pixels_mut() {
					let dx = x as i32 * 2 - 127;
					let dy = y as i32 * 2 - 63;
					let corner = if dx.abs() < dy.abs() * 2 {
						if dy < 0 { 0 } else { 3 }
					} else if dx < 0 {
						1
					} else {
						2
					};
					if hidden & (1 << corner) != 0 {
						p[3] = 0;
					}
				}
			}
			let img = Rc::new(img);
			self.cuts.insert(key, img.clone());
			img
		};
		Ok(img)
	}
}
#[derive(Default)]
struct Cache {
	colors: MapColors,
	layers: u16,
	step: i32,
	images: HashMap<Key, Picture>,
}
pub struct Terrain {
	parts: Stack,
	cache: RefCell<Cache>,
	pub mini: Picture,
}
impl Terrain {
	pub fn chunk(&self, key: Key, mask: u16, zoom: f32, colors: MapColors) -> Option<Picture> {
		let stamps = self.parts.get(&key)?;
		let mut cache = self.cache.borrow_mut();
		// Fast preview samples half as many source pixels along each axis.
		let zoom = if mask & FAST != 0 {
			zoom.min(1.) * 0.5
		} else {
			zoom
		};
		let step = if zoom <= 0.125 {
			MAX_STEP
		} else if zoom <= 0.25 {
			4
		} else if zoom <= 0.5 {
			2
		} else {
			1
		};
		let layers = mask & (GOODS | WORKS | SIGNS | YIELDS | BONUS);
		if cache.step != step || cache.layers != layers || cache.colors != colors {
			cache.colors = colors;
			cache.layers = layers;
			cache.images.clear();
			cache.step = step;
		}
		if let Some(pic) = cache.images.get(&key) {
			return Some(pic.clone());
		}
		let side = (SIDE / step + 2) as u32;
		let mut img = RgbaImage::new(side, side);
		for s in stamps {
			if s.layer != LAND && mask & s.layer == 0 {
				continue;
			}
			let dx = s.x - key.0 * SIDE + step;
			let dy = s.y - key.1 * SIDE + step;
			let samples = |d: i32, len: u32| {
				let first = (step / 2 - d).rem_euclid(step).max(step / 2 - d);
				(first..(len as i32).min(SIDE + step * 2 - d)).step_by(step as usize)
			};
			for v in samples(dy, s.img.height()) {
				for u in samples(dx, s.img.width()) {
					let p = s.img.get_pixel(u as u32, v as u32);
					if p[3] != 0 {
						img.put_pixel(((dx + u) / step) as u32, ((dy + v) / step) as u32, *p);
					}
				}
			}
		}
		colors.apply(&mut img);
		let pic = picture(img);
		if cache.images.len() >= 192 * (step * step) as usize {
			cache.images.clear();
		}
		cache.images.insert(key, pic.clone());
		Some(pic)
	}
	pub fn load(art: &mut Art, cells: &mut [Cell], structures: &[Option<i32>]) -> Result<Self> {
		let scenario = &art.cx.gs.scenario;
		let (w, h) = (scenario.map.width, scenario.map.height);
		let wrap = scenario.map.wrap_flags;
		let seed = scenario.map.seed;
		let tiles: Vec<_> = (0..cells.len())
			.map(|i| art.cx.gs.tiles[scenario.map.tile_unchecked(i as i32)].clone())
			.collect();
		let at = |mut x: i32, mut y: i32| {
			if wrap & 1 != 0 {
				x = x.rem_euclid(w)
			}
			if wrap & 2 != 0 {
				y = y.rem_euclid(h)
			}
			((0..w).contains(&x) && (0..h).contains(&y)).then(|| ((y * w + x) / 2) as usize)
		};
		let get = |x, y| at(x, y).map(|i| &tiles[i]);
		let mut builder = Builder::default();
		let mut mini = RgbaImage::new(w as u32 * 8, h as u32 * 4);
		let icons: Vec<_> = scenario
			.resources
			.iter()
			.flatten()
			.map(|r| r.icon)
			.collect();
		let xy = |i: usize| {
			let y = 2 * i as i32 / w;
			(2 * i as i32 % w + y % 2, y)
		};
		// Each terrain image is centered on the *north vertex* of a
		// tile. At the edges some of the other three vertices have no
		// image in the file. Put solid terrain underneath those diamonds
		// so their outer portions remain visible and editable.
		for (i, tile) in tiles.iter().enumerate() {
			let (x, y) = xy(i);
			let side = wrap & 1 == 0 && (x == 0 || x == w - 1);
			let bottom = wrap & 2 == 0 && y >= h - 2;
			if !side && !bottom {
				continue;
			}
			let name = match tile.base_terrain() {
				Tile::DESERT => "xdgc",
				Tile::PLAINS => "xpgc",
				Tile::TUNDRA => "xtgc",
				Tile::COAST => "wCSO",
				Tile::SEA => "wSSS",
				Tile::OCEAN => "wOOO",
				_ => "xggc",
			};
			let name = if tile.is_landmark() != 0 {
				format!("l{name}")
			} else {
				name.to_owned()
			};
			builder.tile(art, LAND, &name, 0, 64, (x * 64, y * 32))?;
		}
		// Wrapped vertices can span opposite edges of the editor. A
		// vertex has four triangular quarters, one for each adjacent
		// tile. Paint only the quarters on this side of the seam.
		for y in 0..h + 2 {
			for x in (-(y & 1)..=w).step_by(2) {
				let Some(t) = get(x, y) else { continue };
				let mut hidden = 0;
				for (k, (a, b)) in [(x, y - 2), (x - 1, y - 1), (x + 1, y - 1), (x, y)]
					.into_iter()
					.enumerate()
				{
					if !(0..w).contains(&a) || !(0..h).contains(&b) {
						hidden |= 1 << k;
					}
				}
				if hidden == 15 {
					continue;
				}
				let sheet = [
					"xtgc", "xpgc", "xdgc", "xdpc", "xdgp", "xggc", "wCSO", "wSSS", "wOOO",
				]
				.get((t.art_vert >> 8) as usize)
				.context("Unknown terrain sheet")?;
				let name = if t.is_landmark() != 0 {
					format!("l{sheet}")
				} else {
					sheet.to_string()
				};
				let img = builder.cut(art, &name, t.art_vert & 255, 64, hidden)?;
				builder.add(LAND, x * 64, y * 32 - 32, img);
			}
		}
		for (i, tile) in tiles.iter().enumerate() {
			let (x, y) = xy(i);
			let color = [
				0xc3a563, 0xb4a461, 0x899957, 0xc0c5ad, 0xbbae72, 0x98835a, 0x796c59, 0x446744,
				0x365a3e, 0x697f58, 0x9b6343, 0x407c8b, 0x2d5a74, 0x213f5b,
			][tile.terrain_type() as usize];
			for dy in -4i32..4 {
				for dx in -8i32..8 {
					let (a, c) = (x * 8 + 4 + dx, y * 4 + 2 + dy);
					if dx.abs() + dy.abs() * 2 <= 8
						&& (0..w * 8).contains(&a)
						&& (0..h * 4).contains(&c)
					{
						mini.put_pixel(
							a as u32,
							c as u32,
							Rgba([color as u8, (color >> 8) as u8, (color >> 16) as u8, 255]),
						);
					}
				}
			}
		}
		for (i, tile) in tiles.iter().enumerate() {
			let (x, y) = xy(i);
			let (px, py) = (64 * x, 32 * y);
			if wrap & 6 == 4 && (y < 2 || y >= h - 2) {
				let row = if y < 2 { y } else { 2 + (h - 1 - y) };
				let picture = (seeded(i, seed, 21031, 0).draw(8) & 0xffff) + 8 * row;
				// The ice belongs to the opposite parity column of the
				// same tile index and starts half a tile to its left.
				let ice_x = ((x ^ 1) - 1).rem_euclid(w) * 64;
				builder.tile(
					art,
					LAND,
					"polarICEcaps-final",
					picture,
					64,
					(ice_x, py + if y < 2 { -32 } else { 32 }),
				)?;
			}
			let mut rivers = 0;
			let mut floods = 0;
			let mut vertex = false;
			let mut coast = false;
			for (dx, dy, a, bit_a, c, bit_c) in [
				(0, -2, 8, 2, 32, 1),
				(-1, -1, 2, 1, 8, 4),
				(1, -1, 32, 8, 128, 2),
				(0, 0, 2, 8, 128, 4),
			] {
				if let Some(n) = get(x + dx, y + dy) {
					let sides = if n.rivers() & a != 0 { bit_a } else { 0 }
						| if n.rivers() & c != 0 { bit_c } else { 0 };
					rivers |= sides;
					if n.terrain_type() == Tile::FLOOD_PLAIN {
						floods |= sides;
					}
					let corner = match (dx, dy) {
						(0, -2) => 27,
						(-1, -1) => 26,
						(1, -1) => 25,
						_ => 24,
					};
					vertex |= n.features() & (1 << corner) != 0;
					coast |= n.terrain_type() == Tile::COAST;
				}
			}
			if floods != 0 {
				builder.tile(art, LAND, "floodplains", floods, 64, (px, py - 32))?;
			}
			if rivers != 0 || vertex {
				let delta = if (rivers as u32).is_power_of_two() {
					coast
				} else {
					floods != 0 || seeded(i, seed, 0x845fed, 4).draw(2) & 1 == 0
				};
				builder.tile(
					art,
					LAND,
					if delta { "deltaRivers" } else { "mtnRivers" },
					rivers,
					64,
					(px, py - 32),
				)?;
			}
			let high = |tile: &Tile| {
				matches!(
					tile.terrain_type(),
					Tile::HILLS | Tile::MOUNTAINS | Tile::VOLCANO
				)
			};
			let corners = |pred: fn(&Tile) -> bool| {
				let mut mask = 0;
				for k in 0..4 {
					if get(x + 2 * (k & 1) - 1, y + 2 * (k >> 1) - 1).is_some_and(pred) {
						mask |= 1 << k;
					}
				}
				mask
			};
			if tile.has_irrigation(0) {
				let sheet = [
					"irrigation DESETT",
					"irrigation PLAINS",
					"irrigation",
					"irrigation TUNDRA",
				][tile.base_terrain().min(3) as usize];
				builder.tile(
					art,
					WORKS,
					sheet,
					corners(|n| n.has_irrigation(0)),
					64,
					(px, py),
				)?;
			}
			let bonus = tile.has_bonus_shield();
			let variant = seeded(i, seed, 64536, 4).draw(3) & 0xffff;
			let row = match tile.terrain_type() {
				Tile::GRASSLAND if bonus => Some(1),
				Tile::GRASSLAND => Some(0),
				Tile::PLAINS => Some(2),
				Tile::DESERT => Some(3),
				Tile::TUNDRA => Some(4),
				Tile::FLOOD_PLAIN => Some(5),
				_ => None,
			};
			if let Some(row) = row {
				builder.tile(art, YIELDS, "tnt", row * 3 + variant, 64, (px, py))?;
				if row == 1 {
					builder.tile(art, BONUS, "tnt", 9 + variant, 64, (px, py))?;
				}
			}
			if high(tile) {
				let (name, height) = match tile.terrain_type() {
					Tile::HILLS if tile.is_landmark() != 0 => ("LMHills", 72),
					Tile::MOUNTAINS if tile.is_landmark() != 0 => ("LMMountains", 88),
					Tile::HILLS => ("xhills", 72),
					Tile::VOLCANO => ("Volcanos", 88),
					_ if tile.is_snowy_mountain() => ("Mountains-snow", 88),
					_ => ("Mountains", 88),
				};
				builder.tile(
					art,
					LAND,
					name,
					corners(high),
					height,
					(px, py + 64 - height),
				)?;
			}
			let mut rng = seeded(i, seed, 1313, 4);
			if matches!(
				tile.terrain_type(),
				Tile::FOREST | Tile::JUNGLE | Tile::MARSH
			) {
				let small = (0..4).any(|k| {
					get(x + 1 - 2 * (k / 2), y - 1 + ((k + 1) & 2)).is_some_and(|n| {
						n.terrain_type() == Tile::COAST || (k == 0 || k == 3) && high(n)
					})
				});
				let (name, top) = match tile.terrain_type() {
					Tile::MARSH => ("marsh", 0),
					Tile::JUNGLE => ("grassland forests", 0),
					_ if tile.is_landmark() != 0 => ("LMForests", 0),
					_ => (
						match tile.base_terrain() {
							1 => "plains forests",
							3 => "tundra forests",
							_ => "grassland forests",
						},
						if tile.is_evergreen_forest() { 704 } else { 352 },
					),
				};
				let (cols, top) = if top == 704 {
					(6, 704)
				} else if !small {
					(4, top)
				} else if top == 352 {
					(5, 528)
				} else if tile.terrain_type() == Tile::MARSH {
					(5, 176)
				} else {
					(6, 176)
				};
				let variant = rng.draw((cols * 2) as u32) & 0xffff;
				let key = (name.into(), variant, 88, top);
				let img = if let Some(pic) = builder.cuts.get(&key) {
					pic.clone()
				} else {
					let sheet = art.terrain(name)?;
					let pic = Rc::new(
						image::imageops::crop_imm(
							sheet,
							(variant % cols * 128) as u32,
							(top + variant / cols * 88) as u32,
							128,
							88,
						)
						.to_image(),
					);
					builder.cuts.insert(key, pic.clone());
					pic
				};
				builder.add(LAND, px, py - 12, img);
			}
			if tile.is_landmark() != 0 {
				let marker = match tile.terrain_type() {
					Tile::DESERT => 3,
					Tile::PLAINS => 4,
					Tile::GRASSLAND => 5,
					Tile::HILLS => 1,
					Tile::MOUNTAINS => 2,
					Tile::SEA => 6,
					_ => 0,
				};
				builder.tile(art, LAND, "landmark_terrain", marker, 64, (px, py))?;
			}
		}
		for (i, tile) in tiles.iter().enumerate() {
			let (x, y) = xy(i);
			let (px, py) = (64 * x, 32 * y);
			let rail = tile.base_has_railroad(0);
			let road = tile.base_has_road(0) || cells[i].city.is_some();
			if road || rail {
				let (mut roads, mut rails) = (0, 0);
				for k in 1..=8 {
					let (dx, dy) = neighbor_offset(k);
					if let Some(j) = at(x + dx, y + dy) {
						let n = &tiles[j];
						if rail && n.base_has_railroad(0) {
							rails |= 1 << (k - 1);
						} else if road && (n.base_has_road(0) || cells[j].city.is_some()) {
							roads |= 1 << (k - 1);
						}
					}
				}
				if roads != 0 || road && !rail && cells[i].city.is_none() {
					builder.tile(art, WORKS, "roads", roads, 64, (px, py))?;
				}
				if rail {
					builder.tile(art, WORKS, "railroads", rails, 64, (px, py))?;
				}
			}
			if tile.has_mine(0) {
				builder.tile(art, WORKS, "TerrainBuildings", 6, 64, (px, py))?;
			}
			if tile.has_fortress(0) {
				builder.tile(art, WORKS, "TerrainBuildings", 0, 64, (px, py))?;
			}
			if tile.has_barricade(0) {
				builder.tile(art, WORKS, "TerrainBuildings", 3, 64, (px, py))?;
			}
			if tile.has_goody_hut(0) {
				builder.tile(art, SIGNS, "goodyhuts", i as i32 % 6, 64, (px, py))?;
			}
			if tile.has_barbarian_camp(0) {
				builder.tile(art, SIGNS, "TerrainBuildings", 2, 64, (px, py))?;
			}
			if tile.has_victory_location() {
				builder.tile(art, SIGNS, "x_victory", 0, 64, (px, py))?;
			}
			if tile.ruins() != 0 {
				let variant = seeded(i, seed, 0x20c7d, 4).draw(3) & 0xffff;
				let sheet = art.sheet(r"Art\Cities\DESTROY.PCX")?;
				let (w, h) = (sheet.width() / 3, sheet.height());
				let pic = builder
					.cuts
					.entry(("ruins".into(), variant, 0, 0))
					.or_insert_with(|| {
						Rc::new(
							image::imageops::crop_imm(sheet, w * variant as u32, 0, w, h)
								.to_image(),
						)
					})
					.clone();
				builder.add(WORKS, px + 64 - w as i32 / 2, py + 32 - h as i32 / 2, pic);
			}
			let mut rng = seeded(i, seed, 21030, 4);
			for (bit, sheet) in [(Tile::CRATERS, "craters"), (Tile::POLLUTION, "pollution")] {
				if tile.base_get_overlays() & bit == 0 {
					continue;
				}
				let mut joined = 0;
				for k in 0..4 {
					if get(x + ((k + 1) & 2) - 1, y + (k / 2) * 2 - 1)
						.is_some_and(|n| n.base_get_overlays() & bit != 0)
					{
						joined |= 1 << k;
					}
				}
				let variant = if joined == 0 {
					rng.draw(10) & 0xffff
				} else {
					joined + 9
				};
				builder.tile(art, WORKS, sheet, variant, 64, (px, py))?;
			}
			match structures[i] {
				Some(0) => builder.tile(art, WORKS, "TerrainBuildings", 1, 64, (px, py))?,
				Some(1) => builder.tile(art, WORKS, "x_airfields and detect", 0, 64, (px, py))?,
				Some(2 | 3) => {
					let top = if structures[i] == Some(2) { 192 } else { 64 };
					let img = image::imageops::crop_imm(
						art.terrain("x_airfields and detect")?,
						0,
						top,
						128,
						128,
					)
					.to_image();
					builder.add(WORKS, px, py - 64, Rc::new(img));
				}
				_ => {}
			}
			if let Some(&icon) = icons.get(tile.resource as usize) {
				cells[i].missing_icon = true;
				let key = ("goods".into(), icon, 49, 0);
				let img = if let Some(pic) = builder.cuts.get(&key) {
					pic.clone()
				} else {
					let Ok(sheet) = art.sheet(r"Art\resources.pcx") else {
						continue;
					};
					let cols = sheet.width() / 50;
					if icon as u32 >= cols * (sheet.height() / 50) {
						continue;
					}
					let pic = Rc::new(
						image::imageops::crop_imm(
							sheet,
							1 + icon as u32 % cols * 50,
							1 + icon as u32 / cols * 50,
							49,
							49,
						)
						.to_image(),
					);
					builder.cuts.insert(key, pic.clone());
					pic
				};
				cells[i].missing_icon = false;
				builder.add(GOODS, px + 40, py + 8, img);
			}
		}
		Ok(Self {
			parts: builder.parts,
			cache: Default::default(),
			mini: picture(mini),
		})
	}
}
