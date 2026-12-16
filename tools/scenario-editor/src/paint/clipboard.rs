//! The map clipboard belongs to the editor. Text fields continue to use
//! the system clipboard, including while carrying an area to another file.
use super::*;
use crate::{biq::CityId, layout::OBJECTS, objects::Target, transfer};
use anyhow::Context;
use std::collections::{BTreeMap, BTreeSet};

pub struct MapClip {
	pub label: String,
	source: Biq,
	grid: Grid,
	origin: (i32, i32),
	tiles: Tiles,
}

impl MapClip {
	pub fn capture(catalog: &Catalog<'_>, tiles: Tiles, target: Option<Target>) -> Self {
		let original = catalog.data;
		let grid = Grid::from(original);
		let mut source = transfer::resolved(original, catalog.defaults);
		let label;
		let first;
		if let Some(target) = target {
			let mut items = target.objects(original);
			first = items[0].tile(original);
			let ships = target.docked(catalog);
			label = if ships.is_empty() {
				target.label(catalog)
			} else {
				format!("{} and docked ships", target.label(catalog))
			};
			items.extend(ships);
			for tag in OBJECTS {
				if source.has(tag) {
					*source.rows_mut(tag) = items
						.iter()
						.filter(|o| o.tag == tag)
						.map(|o| original.rows(tag)[o.id].clone())
						.collect();
				}
			}
			source.remove_section(b"TILE");
		} else {
			first = *tiles.first().unwrap();
			label = if tiles.len() == 1 {
				"1 tile".into()
			} else {
				format!("{} tiles", tiles.len())
			};
			for tag in OBJECTS {
				if source.has(tag) {
					source.rows_mut(tag).retain(|row| {
						layout::tile_of(original, tag, row).is_some_and(|i| tiles.contains(&i))
					});
				}
			}
			*source.rows_mut(b"TILE") = tiles
				.iter()
				.map(|&i| original.rows(b"TILE")[i].clone())
				.collect();
		}
		// Coordinates refer to the original grid. The compact tile list
		// must never be treated as a rectangular world during reindexing.
		for tag in [b"WMAP", b"WCHR", b"CONT"] {
			source.remove_section(tag);
		}
		Self {
			label,
			source,
			grid,
			origin: grid.coords(first),
			tiles,
		}
	}

	pub fn paste(&self, root: &Path, catalog: &Catalog<'_>, at: usize) -> Result<Edit> {
		let grid = Grid::from(catalog.data);
		let (dx, dy) = grid.coords(at);
		let destination = |i| {
			let (x, y) = self.grid.coords(i);
			grid.wrapped(dx + x - self.origin.0, dy + y - self.origin.1)
				.context(
					"The copied area extends beyond the map. Choose a tile farther from the edge.",
				)
		};
		let source = transfer::align_clipping(&self.source, catalog)?;
		let mut edit = Edit::new(catalog.data);
		edit.paste = true;
		if source.has(b"TILE") {
			// A paste at the original position must not delete and reappend
			// the same cities, which would change their IDs and start order.
			if self.grid == grid && self.origin == (dx, dy) {
				let current = Self::capture(catalog, self.tiles.clone(), None);
				if OBJECTS
					.into_iter()
					.chain([b"TILE"])
					.all(|tag| current.source.rows(tag) == source.rows(tag))
				{
					return Ok(edit);
				}
			}
			let mut cells = BTreeMap::new();
			for (row, &i) in self.tiles.iter().enumerate() {
				ensure!(
					cells.insert(destination(i)?, row).is_none(),
					"The copied area is larger than the map."
				);
			}
			replace_area(root, catalog, &mut edit, &source, &cells)?;
		}
		for tag in OBJECTS {
			objects::check_capacity(&edit.data, tag, source.rows(tag).len())?;
			for row in source.rows(tag) {
				let (x, y) = layout::position(tag, row);
				let i = destination(
					self.grid
						.index(x, y)
						.context("The original object is outside the map.")?,
				)?;
				let (x, y) = grid.coords(i);
				let current = Catalog {
					data: &edit.data,
					defaults: catalog.defaults,
				};
				let owner = layout::owner(tag, row);
				objects::ensure_owner(&current, tag, owner).with_context(|| {
					format!("Choose a valid owner for the object at ({x}, {y}) before copying it")
				})?;
				objects::check_location(&current, i, tag, row)
					.with_context(|| format!("Cannot paste at ({x}, {y})"))?;
				if tag == b"UNIT" {
					objects::validate_unit(&current, row)?;
				}
				let mut added = row.as_ref().clone();
				layout::move_to(tag, &mut added, x, y);
				if matches!(tag, b"CITY" | b"CLNY") {
					let tile = edit.data.edit(b"TILE", i);
					if number(tile, 25) != 0 {
						edit.losses.overlays += 1;
						put(tile, 25, 0);
					}
				}
				if !edit.data.has(tag) {
					edit.data.set_rows(tag, []);
				}
				let id = edit.data.rows(tag).len();
				edit.data.rows_mut(tag).push(Rc::new(added));
				if tag == b"CITY" {
					layout::put_short(edit.data.edit(b"TILE", i), 16, id as i16);
					let key = CityId(id);
					let mut city = edit.data.city(key);
					if city.capital
						&& (0..id).any(|j| {
							let other = edit.data.city(CityId(j));
							other.capital && other.owner == owner
						}) {
						city.capital = false;
						if let Some(palace) = catalog
							.source(b"BLDG")
							.rows(b"BLDG")
							.iter()
							.position(|r| number(r, 232) & 1 != 0)
						{
							let buildings = catalog.source(b"BLDG");
							let before = crate::records::walled(buildings, &city);
							city.set_building(palace as i32, false);
							if before && !crate::records::walled(buildings, &city) {
								city.walls = false;
							}
						}
						*edit.data.edit(tag, id) = city.encode(edit.data.record(key));
						edit.losses.palaces += 1;
					}
				}
			}
		}
		if source.city_count() > 0 || !source.rows(b"CLNY").is_empty() {
			layout::refresh_indices(&mut edit.data)?;
		}
		if !source.rows(b"SLOC").is_empty() {
			layout::sync_starts(&mut edit.data);
		}
		if source.city_count() > 0 {
			layout::refresh_territory(catalog.data, &mut edit.data);
		}
		edit.message = format!("Pasted {}", self.label);
		Ok(edit)
	}
}

fn replace_area(
	root: &Path,
	catalog: &Catalog<'_>,
	edit: &mut Edit,
	source: &Biq,
	cells: &BTreeMap<usize, usize>,
) -> Result<()> {
	let tiles = cells.keys().copied().collect();
	clear(catalog, edit, &tiles)?;
	let before = edit.data.clone();
	let cleared = Catalog {
		data: &before,
		defaults: catalog.defaults,
	};
	let brush = |i| {
		let row = source.row(b"TILE", cells[&i]);
		(
			(row[34] >> 4) as i32,
			number(row, FEATURES) as u32 & terrain::STYLE,
			(row[34] >> 4 == Tile::FOREST as u8).then_some((row[34] & 15) as i32),
		)
	};
	edit.losses.terrain = cells
		.iter()
		.filter(|&(&i, &j)| {
			let dest = before.row(b"TILE", i);
			let src = source.row(b"TILE", j);
			dest[34] != src[34]
				|| (number(dest, FEATURES) ^ number(src, FEATURES)) as u32 & terrain::STYLE != 0
		})
		.count();
	if edit.losses.terrain > 0 {
		terrain::apply_terrain(root, &cleared, edit, &tiles, brush, false)?;
	}
	let mut edges = BTreeSet::new();
	let works = Overlay::ALL
		.iter()
		.filter_map(|o| o.flag())
		.fold(0, |bits, mask| bits | mask);
	let grid = Grid::from(&edit.data);
	for (&i, &j) in cells {
		let src = source.row(b"TILE", j);
		let dst = edit.data.edit(b"TILE", i);
		let (x, y) = grid.coords(i);
		let resource = number(src, 2);
		let rule = catalog
			.source(b"TERR")
			.row(b"TERR", (dst[34] >> 4) as usize);
		ensure!(
			resource < 0 || allowed(rule, resource),
			"The terrain at ({x}, {y}) cannot hold the copied resource."
		);
		put(dst, 2, resource);
		let owner = territory_owner(src);
		ensure!(
			owner.kind != 3 || (owner.id as usize) < catalog.slots(),
			"The copied area needs player slot {}.",
			owner.id + 1
		);
		dst[1] = src[1];
		dst[40] = dst[40] & !15 | src[40] & 15;
		put_short(dst, 14, short(src, 14));
		put_short(dst, 23, short(src, 23));
		put(dst, 25, number(src, 25));
		let flags = number(dst, WORKS) as u32 & !works | number(src, WORKS) as u32 & works;
		put(dst, WORKS, flags as i32);
		set(
			dst,
			FEATURES,
			Tile::INITIALLY_REVEALED,
			flag(src, FEATURES, Tile::INITIALLY_REVEALED),
		);
		if src.len() >= 45 && dst.len() >= 45 && src[34] >> 4 == Tile::VOLCANO as u8 {
			put(dst, 41, number(src, 41));
		}
		for side in [1, 3, 5, 7] {
			if src[0] & (1 << side) != 0 {
				edges.insert(Hit { tile: i, side });
			}
		}
	}
	river::rivers(&mut edit.data, &edges, true)?;
	for hit in edges {
		ensure!(
			edit.data.row(b"TILE", hit.tile)[0] & (1 << hit.side) != 0,
			"A copied river would cross water or the edge of the map."
		);
	}
	let current = Catalog {
		data: &edit.data,
		defaults: catalog.defaults,
	};
	for &i in &tiles {
		for feature in Overlay::ALL {
			if feature.flag().is_some() && feature.present(edit.data.row(b"TILE", i)) {
				validate_feature(&current, i, feature)?;
			}
		}
	}
	layout::count_resources(&mut edit.data, catalog.source(b"GOOD").rows(b"GOOD").len())?;
	Ok(())
}
