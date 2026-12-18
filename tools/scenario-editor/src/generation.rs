//! The game generates a fresh map in a private overlay. Existing maps only
//! receive the fields touched by the selected operation, since the game
//! discards several editor-only fields while loading a scenario.
mod sites;
use crate::{
	biq::{Biq, number, put},
	catalog::{Catalog, after},
	layout::{self, FEATURES, Grid, WORKS},
	world::with_scenario,
};
use anyhow::{Context, Result, ensure};
use civ3_game::{
	map::{Civ3World, Tile},
	scenario::Scenario,
	state::Cx,
};
use std::{fs, path::Path};

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Distribution {
	Starts,
	Resources,
	Huts,
	Grass,
}

#[derive(Clone, Copy)]
pub struct Setup {
	pub size: i32,
	pub grid: Grid,
	pub distance: i32,
	pub players: i32,
	pub seed: i32,
	pub climate: i32,
	pub barbarians: i32,
	pub land: i32,
	pub water: i32,
	pub temperature: i32,
	pub age: i32,
	pub scatter_grass: bool,
}
impl Setup {
	pub fn from(catalog: &Catalog<'_>) -> Self {
		let data = catalog.data;
		let size = data.rows(b"WCHR").first().map_or(2, |r| number(r, 48));
		let sizes = catalog.source(b"WSIZ").rows(b"WSIZ");
		let size = size.clamp(0, sizes.len() as i32 - 1);
		let preset = &sizes[size as usize];
		let mut s = Self {
			size,
			grid: Grid {
				width: number(preset, 76),
				height: number(preset, 64),
				wrap: Civ3World::DEFAULT_WRAP_FLAGS as i32,
			},
			distance: number(preset, 68),
			players: number(preset, 72),
			scatter_grass: false,
			seed: 0,
			climate: 1,
			barbarians: 1,
			land: 1,
			water: 1,
			temperature: 1,
			age: 1,
		};
		if let Some(rows) = data.rows(b"WMAP").first() {
			s.grid = Grid::from(data);
			let t = after(rows, 0, 4);
			s.distance = number(rows, t + 8);
			s.players = number(rows, t + 12);
			s.seed = number(rows, t + 156);
		}
		if let Some(w) = data.rows(b"WCHR").first() {
			s.climate = number(w, 0);
			s.barbarians = number(w, 8);
			s.land = number(w, 16);
			s.water = number(w, 24);
			s.temperature = number(w, 32);
			s.age = number(w, 40);
		}
		s
	}
	pub fn create(self, root: &Path, original: &Biq, base: Option<i32>) -> Result<Biq> {
		self.grid.validate_size()?;
		ensure!(
			(1..=31).contains(&self.players),
			"Choose between 1 and 31 players."
		);
		let mut draft = original.clone();
		layout::drop_map(&mut draft);
		let generated = with_scenario(root, &draft, Path::new(""), |mut cx, _, dir| {
			let map = &mut cx.gs.scenario.map;
			map.width = self.grid.width;
			map.height = self.grid.height;
			map.civ_count = self.players;
			map.civ_distance = self.distance;
			map.world.world_size = self.size;
			map.world.aridity = self.climate;
			map.world.chosen_barbarian_activity = self.barbarians;
			map.world.temperature = self.temperature;
			map.world.age = self.age;
			map.world.landmass = self.land;
			map.world.ocean_coverage = self.water;
			ensure!(
				Civ3World::init_world(&mut cx),
				"Cannot create a map this size."
			);
			cx.gs.scenario.map.wrap_flags = self.grid.wrap as u32;
			if let Some(terrain) = base {
				Civ3World::clear_all(&mut cx, terrain, true);
				let m = &mut cx.gs.scenario.map;
				m.seed = self.seed;
				m.start_locations.fill(-1);
				m.pick_random_characteristics();
				if self.scatter_grass && crate::paint::can_scatter_grass(terrain) {
					Civ3World::place_bonus_grassland(&mut cx);
				}
			} else {
				Civ3World::build_landscape(&mut cx, self.seed, sites::lakes);
				Civ3World::find_starting_locations_by(&mut cx, true, 0, 1, true, 0, sites::value);
			}
			let mut result = save_world(&mut cx, dir)?;
			for tag in layout::OBJECTS {
				result.set_rows(tag, []);
			}
			if base.is_none() {
				starts(&mut result, &cx)?;
			}
			Ok(result)
		})?;
		for tag in layout::WORLD.into_iter().chain(layout::OBJECTS) {
			draft.copy_section(&generated, tag);
		}
		Ok(draft)
	}
}

fn save_world(cx: &mut Cx<'_>, dir: &Path) -> Result<Biq> {
	ensure!(
		Scenario::write_file(cx.gs, b"world.biq", [0, 0xf0, 0, 0, 0]),
		"Cannot write the generated map."
	);
	Biq::read(&fs::read(dir.join("world.biq"))?)
}

fn starts(data: &mut Biq, cx: &Cx<'_>) -> Result<()> {
	let map = &cx.gs.scenario.map;
	let grid = Grid::from(data);
	let mut indices: Vec<_> = map
		.start_locations
		.iter()
		.copied()
		.filter(|i| *i >= 0)
		.collect();
	indices.sort_unstable();
	indices.dedup();
	ensure!(
		!indices.is_empty(),
		"No starting locations fit. Add land where settlers can build cities."
	);
	let edit = data.edit(b"WMAP", 0);
	let t = after(edit, 0, 4);
	for (i, &at) in map.start_locations.iter().enumerate() {
		put(edit, t + 28 + i * 4, at);
	}
	data.set_rows(
		b"SLOC",
		indices.iter().map(|&i| {
			let (x, y) = grid.coords(i as usize);
			let mut r = vec![0; 16];
			put(&mut r, 8, x);
			put(&mut r, 12, y);
			r
		}),
	);
	layout::mark_starts(data);
	Ok(())
}

pub fn redistribute(
	root: &Path,
	data: &Biq,
	what: Distribution,
	seed: i32,
	count: i32,
) -> Result<Biq> {
	let mut draft = data.clone();
	let (offset, mask) = match what {
		Distribution::Resources => (2, u32::MAX),
		Distribution::Grass => (FEATURES, Tile::BONUS_SHIELD),
		Distribution::Huts => (WORKS, Tile::GOODY_HUT),
		Distribution::Starts => (FEATURES, Tile::START_LOCATION),
	};
	for tile in draft.rows_mut(b"TILE") {
		let old = number(tile, offset);
		let value = if what == Distribution::Resources {
			-1
		} else {
			old & !(mask as i32)
		};
		if value != old {
			put(std::rc::Rc::make_mut(tile).as_mut_slice(), offset, value);
		}
	}
	with_scenario(root, &draft, Path::new(""), |mut cx, _, _| {
		let mut result = draft.clone();
		cx.gs.scenario.map.seed = seed;
		if matches!(what, Distribution::Huts | Distribution::Starts) {
			mark_occupied(&mut cx, data);
		}
		match what {
			Distribution::Starts => {
				ensure!(
					(1..=31).contains(&count),
					"Choose between 1 and 31 starting locations."
				);
				cx.gs.scenario.map.civ_count = count;
				Civ3World::find_starting_locations_by(&mut cx, true, 0, 1, true, 0, sites::value);
				starts(&mut result, &cx)?;
				return Ok(result);
			}
			Distribution::Resources => {
				cx.gs.scenario.map.resource_counts =
					Some(vec![0; cx.gs.scenario.resource_count as usize]);
				Civ3World::place_resources(&mut cx);
			}
			Distribution::Huts => {
				ensure!(
					cx.gs.scenario.map.world.barbarian_activity != -1,
					"Choose a barbarian activity other than None in Map settings first."
				);
				Civ3World::place_goody_huts(&mut cx);
			}
			Distribution::Grass => Civ3World::place_bonus_grassland(&mut cx),
		}
		for (i, r) in result.rows_mut(b"TILE").iter_mut().enumerate() {
			let tile = &cx.gs.tiles[cx.gs.scenario.map.tile_unchecked(i as i32)];
			let v = match what {
				Distribution::Grass => tile.features(),
				Distribution::Huts => tile.base_get_overlays(),
				Distribution::Resources => tile.resource() as u32,
				Distribution::Starts => unreachable!(),
			};
			let old = number(r, offset) as u32;
			let new = old & !mask | v & mask;
			if old != new {
				put(std::rc::Rc::make_mut(r).as_mut_slice(), offset, new as i32);
			}
		}
		if what == Distribution::Resources {
			layout::count_resources(&mut result, cx.gs.scenario.resource_count as usize)?;
		}
		Ok(result)
	})
	.context("Could not redistribute map features")
}

/// The game clears authored occupants on load. The placement predicates
/// only need to know where a city, satellite or unit stands.
fn mark_occupied(cx: &mut Cx<'_>, data: &Biq) {
	let grid = Grid::from(data);
	for tag in [b"CITY", b"CLNY", b"UNIT"] {
		for r in data.rows(tag) {
			let (x, y) = layout::position(tag, r);
			if let Some(i) = grid.index(x, y) {
				let tile = cx.gs.scenario.map.tile_unchecked(i as i32);
				match tag {
					b"CITY" => cx.gs.tiles[tile].city_index = 0,
					b"CLNY" => cx.gs.tiles[tile].satellite_index = 0,
					_ => cx.gs.tiles[tile].stack_index = 0,
				}
			}
		}
	}
}

/// A map edge changes which tiles meet at each corner. Keep art chosen for
/// the interior intact, and keep the terrain itself as the author drew it.
fn rebuild_edges(root: &Path, data: &mut Biq) -> Result<()> {
	let grid = Grid::from(data);
	let edge = with_scenario(root, data, Path::new(""), |mut cx, _, dir| {
		Civ3World::choose_terrain_art(&mut cx);
		save_world(&mut cx, dir)
	})?;
	for (i, tile) in data.rows_mut(b"TILE").iter_mut().enumerate() {
		let (x, y) = grid.coords(i);
		if (y < 2 || x == 0 || x == grid.width - 1) && tile[6..10] != edge.row(b"TILE", i)[6..10] {
			std::rc::Rc::make_mut(tile)[6..10].copy_from_slice(&edge.row(b"TILE", i)[6..10]);
		}
	}
	recalculate_landmasses(root, data)
}

pub fn recalculate_landmasses(root: &Path, data: &mut Biq) -> Result<()> {
	let world = with_scenario(root, data, Path::new(""), |mut cx, _, dir| {
		Civ3World::find_continents(cx.gs);
		save_world(&mut cx, dir)
	})?;
	let sea = world.row(b"WMAP", 0);
	let edit = data.edit(b"WMAP", 0);
	let t = after(edit, 0, 4);
	put(edit, t, number(sea, after(sea, 0, 4)));
	for (tile, other) in data.rows_mut(b"TILE").iter_mut().zip(world.rows(b"TILE")) {
		if tile[20..22] != other[20..22] {
			std::rc::Rc::make_mut(tile)[20..22].copy_from_slice(&other[20..22]);
		}
	}
	data.copy_section(&world, b"CONT");
	Ok(())
}

pub fn configure(root: &Path, data: &Biq, setup: Setup) -> Result<Biq> {
	let mut next = data.clone();
	let map = next.edit(b"WMAP", 0);
	let t = after(map, 0, 4);
	let wrap_changed = (number(map, t + 160) ^ setup.grid.wrap) & 3 != 0;
	put(map, t + 160, setup.grid.wrap);
	put(map, t + 8, setup.distance);
	put(map, t + 12, setup.players);
	put(map, t + 156, setup.seed);
	if next.has(b"WCHR") {
		let world = next.edit(b"WCHR", 0);
		put(world, 48, setup.size);
		if number(world, 8) != setup.barbarians {
			put(world, 8, setup.barbarians);
			put(world, 12, setup.barbarians);
		}
	}
	if wrap_changed {
		rebuild_edges(root, &mut next)?;
		layout::refresh_territory(data, &mut next);
	}
	Ok(next)
}

pub fn crop(root: &Path, data: &Biq, goods: usize, rect: [i32; 4]) -> Result<Biq> {
	let [left, top, right, bottom] = rect;
	let old = Grid::from(data);
	ensure!(
		left >= 0
			&& top >= 0
			&& right <= old.width
			&& bottom <= old.height
			&& left < right
			&& top < bottom,
		"Choose a rectangle inside the map."
	);
	ensure!(
		left % 2 == 0 && top % 2 == 0,
		"Start on an even column and row to preserve tile alignment."
	);
	let grid = Grid {
		width: right - left,
		height: bottom - top,
		..old
	};
	grid.validate_size()?;
	if grid == old {
		return Ok(data.clone());
	}
	let mut draft = data.clone();
	let n = grid.width * grid.height / 2;
	*draft.rows_mut(b"TILE") = (0..n as usize)
		.map(|i| {
			let (x, y) = grid.coords(i);
			data.rows(b"TILE")[old.index(x + left, y + top).unwrap()].clone()
		})
		.collect();
	for tag in layout::OBJECTS {
		if draft.has(tag) {
			draft.rows_mut(tag).retain_mut(|r| {
				let (x, y) = layout::position(tag, r);
				if grid.index(x - left, y - top).is_none() {
					return false;
				}
				layout::move_to(
					tag,
					std::rc::Rc::make_mut(r).as_mut_slice(),
					x - left,
					y - top,
				);
				true
			});
		}
	}
	let map = draft.edit(b"WMAP", 0);
	let t = after(map, 0, 4);
	put(map, t + 4, grid.height);
	put(map, t + 24, grid.width);
	put(map, t + 16, n.isqrt());
	for i in 1..32 {
		let at = t + 28 + i * 4;
		if let Ok(index) = usize::try_from(number(map, at)) {
			let (x, y) = old.coords(index);
			put(
				map,
				at,
				grid.index(x - left, y - top).map_or(-1, |i| i as i32),
			);
		}
	}
	layout::sync_starts(&mut draft);
	layout::count_resources(&mut draft, goods)?;
	layout::refresh_indices(&mut draft)?;
	rebuild_edges(root, &mut draft)?;
	layout::refresh_territory(data, &mut draft);
	Ok(draft)
}
