use super::*;
use crate::{generation, world::with_scenario};
use civ3_game::map::{Civ3World, map::neighbor_offset};

pub const LANDMARK: u32 = 1 << 29;
pub const SNOW: u32 = 1 << 20;
pub const PINE: u32 = 1 << 21;
pub(super) const STYLE: u32 = Tile::BONUS_SHIELD | SNOW | PINE | LANDMARK;
const LANDMARKS: [i32; 7] = [
	Tile::DESERT,
	Tile::PLAINS,
	Tile::GRASSLAND,
	Tile::HILLS,
	Tile::MOUNTAINS,
	Tile::FOREST,
	Tile::SEA,
];

pub fn terrain_id(r: &[u8]) -> i32 {
	let base = (r[34] >> 4) as i32;
	if flag(r, FEATURES, LANDMARK)
		&& let Some(i) = LANDMARKS.iter().position(|t| *t == base)
	{
		return i as i32 + 17;
	}
	match base {
		Tile::GRASSLAND if flag(r, FEATURES, Tile::BONUS_SHIELD) => 14,
		Tile::MOUNTAINS if flag(r, FEATURES, SNOW) => 15,
		Tile::FOREST if flag(r, FEATURES, PINE) => 16,
		_ => base,
	}
}

pub(super) fn kind(id: i32) -> (i32, u32) {
	match id {
		14 => (Tile::GRASSLAND, Tile::BONUS_SHIELD),
		15 => (Tile::MOUNTAINS, SNOW),
		16 => (Tile::FOREST, PINE),
		17..=23 => (LANDMARKS[id as usize - 17], LANDMARK),
		_ => (id, 0),
	}
}

pub fn can_scatter_grass(id: i32) -> bool {
	let (target, style) = kind(id);
	target == Tile::GRASSLAND && style & Tile::BONUS_SHIELD == 0
}

pub fn paint(
	root: &Path,
	catalog: &Catalog<'_>,
	edit: &mut Edit,
	tiles: &Tiles,
	id: i32,
	scatter: bool,
) -> Result<()> {
	let (target, style) = kind(id);
	apply_terrain(
		root,
		catalog,
		edit,
		tiles,
		|_| (target, style, None),
		scatter && can_scatter_grass(id),
	)
}

pub(super) fn apply_terrain(
	root: &Path,
	catalog: &Catalog<'_>,
	edit: &mut Edit,
	tiles: &Tiles,
	brush: impl Fn(usize) -> (i32, u32, Option<i32>),
	scatter: bool,
) -> Result<()> {
	let grid = Grid::from(catalog.data);
	let mut changed = Tiles::new();
	let mut water = Tiles::new();
	let mut exposed = Tiles::new();
	with_scenario(root, catalog.data, Path::new(""), |mut cx, _, _| {
		// In the map routine bit 22 marks the side of a transition the
		// painter chose. Never serialize this temporary selection.
		const KEEP: u32 = 1 << 22;
		for i in 0..catalog.data.rows(b"TILE").len() {
			let t = cx.gs.scenario.map.tile_unchecked(i as i32);
			Tile::base_clear_flags(cx.gs, t, Tile::FEATURES as i32, KEEP);
		}
		for &i in tiles {
			let (target, style, base) = brush(i);
			let tile_ref = cx.gs.scenario.map.tile_unchecked(i as i32);
			let (x, y) = grid.coords(i);
			Tile::change_terrain(&mut cx, tile_ref, target, x, y);
			// A planted forest grows over the existing ground, whereas a
			// pasted forest brings the terrain that clearing it will reveal.
			if let Some(base) = base {
				Tile::set_land_base(&mut cx, tile_ref, base);
			}
			Tile::base_clear_flags(cx.gs, tile_ref, Tile::FEATURES as i32, STYLE);
			Tile::base_set_flags(cx.gs, tile_ref, Tile::FEATURES as i32, KEEP | style);
		}
		Civ3World::fix_world(&mut cx);
		if scatter {
			Civ3World::place_bonus_grassland(&mut cx);
		}
		// The engine checks its entire map. Only copy back the brush and
		// transitions that touch it, never unrelated repairs or defaults.
		let mut affected = tiles.clone();
		for &i in tiles {
			let (x, y) = grid.coords(i);
			for n in 1..=8 {
				let (dx, dy) = neighbor_offset(n);
				if let Some(j) = grid.wrapped(x + dx, y + dy) {
					affected.insert(j);
				}
			}
		}
		let mut art = Tiles::new();
		for i in affected {
			let tile_data = &cx.gs.tiles[cx.gs.scenario.map.tile_unchecked(i as i32)];
			let before = catalog.data.row(b"TILE", i);
			let new = (tile_data.terrain_bits() >> 8) as u8;
			let old = before[34];
			let previous = number(before, FEATURES) as u32 & STYLE;
			let features = if tiles.contains(&i) {
				tile_data.features() & STYLE
			} else if old != new {
				0
			} else {
				previous
			};
			if new == old && features == previous {
				continue;
			}
			changed.insert(i);
			let edit_box = edit.data.edit(b"TILE", i);
			edit_box[34] = new;
			let flags = number(edit_box, FEATURES) as u32;
			put(edit_box, FEATURES, (flags & !STYLE | features) as i32);
			if old >> 4 == Tile::VOLCANO as u8 && old != new && edit_box.len() >= 45 {
				put(edit_box, 41, 0);
			}
			let is_water = new >> 4 >= Tile::COAST as u8;
			if is_water && old >> 4 < Tile::COAST as u8 {
				water.insert(i);
			} else if !is_water && old >> 4 >= Tile::COAST as u8 {
				exposed.insert(i);
			}
			if new != old {
				// Each corner uses four base terrains. Grassland by water
				// also looks one ring farther for hills and rough ground.
				let (x, y) = grid.coords(i);
				for k in 0..=8 {
					let (u, v) = neighbor_offset(k);
					for (dx, dy) in [(0, 0), (-1, 1), (1, 1), (0, 2)] {
						if let Some(j) = grid.wrapped(x + u + dx, y + v + dy) {
							art.insert(j);
						}
					}
				}
			}
		}
		for i in art {
			let tile = &cx.gs.tiles[cx.gs.scenario.map.tile_unchecked(i as i32)];
			put(edit.data.edit(b"TILE", i), 6, tile.art_vert());
		}
		Ok(())
	})?;
	// Submerging a bank leaves fresh water on the land side of each
	// crossing. If the water recedes, the opposite banks determine which
	// edges and corner crossings to restore. River erasure is a separate tool.
	for &i in &water {
		let row = edit.data.edit(b"TILE", i);
		edit.losses.overlays += usize::from(row[0] != 0);
		row[0] = 0;
		row[40] &= !15;
	}
	for &i in &exposed {
		let (x, y) = grid.coords(i);
		let mut rivers = 0;
		for dir in 1..=8 {
			let (dx, dy) = neighbor_offset(dir);
			if let Some(j) = grid.wrapped(x + dx, y + dy)
				&& edit.data.row(b"TILE", j)[0] & (1 << ((dir % 8) ^ 4)) != 0
			{
				rivers |= 1 << (dir % 8);
			}
		}
		let row = edit.data.edit(b"TILE", i);
		row[0] = rivers;
		if rivers != 0 && row[34] >> 4 == Tile::DESERT as u8 {
			row[34] = (Tile::FLOOD_PLAIN << 4) as u8;
		}
	}
	remove_objects(catalog, edit, &changed, |object, i, updated| {
		!object.fits_terrain(updated, i)
	})?;
	for &i in &changed {
		let row_data = edit.data.row(b"TILE", i);
		let id = number(row_data, 2);
		let terrain = catalog
			.source(b"TERR")
			.row(b"TERR", (row_data[34] >> 4) as usize);
		if id >= 0 && !allowed(terrain, id) {
			edit.losses.resources += 1;
			put(edit.data.edit(b"TILE", i), 2, -1);
		}
		for overlay in Overlay::ALL {
			if (overlay.flag().is_some() || overlay == Overlay::Ruins)
				&& overlay.present(edit.data.row(b"TILE", i))
				&& validate_feature(
					&Catalog {
						data: &edit.data,
						defaults: catalog.defaults,
					},
					i,
					overlay,
				)
				.is_err()
			{
				edit.losses.overlays += 1;
				set_overlay(edit.data.edit(b"TILE", i), overlay, false, 0);
			}
		}
	}
	if !exposed.is_empty() || !water.is_empty() {
		generation::recalculate_landmasses(root, &mut edit.data)?;
		layout::refresh_territory(catalog.data, &mut edit.data);
	}
	Ok(())
}
