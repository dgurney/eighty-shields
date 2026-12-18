//! A brush stroke, selection fill and Tile properties all edit the same
//! authored tile records. Validate the whole change before swapping it in.
mod clipboard;
pub use clipboard::MapClip;
mod river;
mod stroke;
mod terrain;
use crate::{
	biq::{Biq, Owner, number, put},
	catalog::{Catalog, Choices, record_name, string},
	layout::{self, FEATURES, Grid, WORKS, put_short, short},
	objects::{self, Object},
};
use anyhow::{Result, bail, ensure};
use civ3_game::map::Tile;
use std::{path::Path, rc::Rc};
pub use stroke::{Hit, Stroke, Tiles, rectangle};
pub use terrain::{LANDMARK, can_scatter_grass, terrain_id};
mod rules;
pub use rules::{apply_terrain_rules, check_import};

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Kind {
	Terrain(i32),
	Resource(i32),
	Overlay(Overlay),
	Fog,
	Ownership,
	Clear,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Brush {
	pub kind: Kind,
	pub diameter: i32,
	pub erase: bool,
	pub owner: Owner,
	pub scatter: bool,
}
impl Brush {
	pub fn new(kind: Kind) -> Self {
		Self {
			kind,
			diameter: 1,
			erase: false,
			owner: Owner::ANY,
			scatter: false,
		}
	}
	pub fn uses_owner(self) -> bool {
		match self.kind {
			Kind::Ownership | Kind::Overlay(Overlay::Camp | Overlay::Start) => true,
			Kind::Overlay(overlay) => overlay.structure().is_some(),
			_ => false,
		}
	}
	pub fn label(self, catalog: &Catalog<'_>) -> String {
		let name = match self.kind {
			Kind::Terrain(id) => {
				crate::forms::map::terrain_choices(catalog)
					.into_iter()
					.find(|p| p.0 == id)
					.unwrap()
					.1
			}
			Kind::Resource(_) if self.erase => "Resource".to_string(),
			Kind::Resource(id) => record_name(
				b"GOOD",
				id as usize,
				catalog.source(b"GOOD").row(b"GOOD", id as usize),
			),
			Kind::Overlay(overlay) => overlay.name().into(),
			Kind::Fog => if self.erase { "Restore fog" } else { "Reveal" }.into(),
			Kind::Ownership => {
				if self.erase {
					"Unclaimed".into()
				} else {
					"Tile owner".into()
				}
			}
			Kind::Clear => "Clear tile".into(),
		};
		let erase = if self.erase && matches!(self.kind, Kind::Resource(_) | Kind::Overlay(_)) {
			"Erase "
		} else {
			""
		};
		let d = self.diameter;
		if self.kind == Kind::Overlay(Overlay::River) {
			format!("{erase}{name}")
		} else {
			format!("{erase}{name} · {d}×{d}")
		}
	}
	pub fn reverse(&mut self) {
		if !matches!(self.kind, Kind::Terrain(_) | Kind::Clear) {
			self.erase = !self.erase;
		}
	}
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Overlay {
	River,
	Hut,
	Camp,
	Fortress,
	Irrigation,
	Mine,
	Railroad,
	Road,
	Pollution,
	Start,
	Colony,
	Airfield,
	Radar,
	Outpost,
	Barricade,
	Victory,
	Ruins,
	Craters,
}
impl Overlay {
	pub const ALL: [Self; 18] = {
		use Overlay::*;
		[
			River, Hut, Camp, Fortress, Irrigation, Mine, Railroad, Road, Pollution, Start, Colony,
			Airfield, Radar, Outpost, Barricade, Victory, Ruins, Craters,
		]
	};
	pub fn choices() -> Choices {
		Self::ALL
			.into_iter()
			.map(|o| (o as i32, o.name().into()))
			.collect()
	}
	pub fn name(self) -> &'static str {
		use Overlay::*;
		match self {
			River => "River",
			Hut => "Goody hut",
			Camp => "Barbarian camp",
			Fortress => "Fortress",
			Irrigation => "Irrigation",
			Mine => "Mine",
			Railroad => "Railroad",
			Road => "Road",
			Pollution => "Pollution",
			Start => "Starting location",
			Colony => "Colony",
			Airfield => "Airfield",
			Radar => "Radar tower",
			Outpost => "Outpost",
			Barricade => "Barricade",
			Victory => "Victory point location",
			Ruins => "Ruins",
			Craters => "Craters",
		}
	}
	pub fn structure(self) -> Option<i32> {
		match self {
			Self::Colony | Self::Airfield | Self::Radar | Self::Outpost => {
				Some(self as i32 - Self::Colony as i32)
			}
			_ => None,
		}
	}
	pub fn flag(self) -> Option<u32> {
		use Overlay::*;
		Some(match self {
			Hut => Tile::GOODY_HUT,
			Camp => Tile::CAMP,
			Fortress => Tile::FORTRESS,
			Irrigation => Tile::IRRIGATION,
			Mine => Tile::MINE,
			Railroad => Tile::RAILROAD,
			Road => Tile::ROAD,
			Pollution => Tile::POLLUTION,
			Barricade => Tile::BARRICADE,
			Craters => Tile::CRATERS,
			_ => return None,
		})
	}
	fn allowed_on(self, r: &[u8], rule: &[u8]) -> bool {
		use Overlay::*;
		let offset = if flag(r, FEATURES, LANDMARK) { 129 } else { 64 };
		match self {
			Irrigation => number(rule, offset) > 0,
			Mine => number(rule, offset + 4) > 0,
			Road | Railroad => number(rule, offset + 8) > 0,
			Fortress | Barricade => rule[109] != 0,
			Ruins => rule[104] != 0,
			Victory | Pollution => true,
			_ => r[34] >> 4 < Tile::COAST as u8,
		}
	}
	pub fn present(self, r: &[u8]) -> bool {
		match self {
			Self::River => r[0] != 0 || r[40] & 15 != 0,
			Self::Start => flag(r, FEATURES, Tile::START_LOCATION),
			Self::Ruins => number(r, 25) != 0,
			Self::Victory => short(r, 23) >= 0,
			_ => self.flag().is_some_and(|mask| flag(r, WORKS, mask)),
		}
	}
}

pub fn flag(r: &[u8], at: usize, mask: u32) -> bool {
	number(r, at) as u32 & mask != 0
}
pub fn set(r: &mut [u8], at: usize, mask: u32, value: bool) {
	let old = number(r, at) as u32;
	put(r, at, if value { old | mask } else { old & !mask } as i32);
}
pub fn territory_owner(r: &[u8]) -> Owner {
	match r[1] {
		0 => Owner::ANY,
		1..=32 => Owner {
			kind: 3,
			id: r[1] as i32 - 1,
		},
		_ => Owner {
			kind: 2,
			id: r[1] as i32 - 33,
		},
	}
}
pub fn base_id(id: i32) -> usize {
	terrain::kind(id).0 as usize
}
pub fn resources(catalog: &Catalog<'_>, terrain: usize) -> Choices {
	let r = catalog.source(b"TERR").row(b"TERR", terrain);
	catalog
		.choices(b"GOOD")
		.into_iter()
		.filter(|(id, _)| allowed(r, *id))
		.collect()
}
fn allowed(terrain: &[u8], id: i32) -> bool {
	(0..number(terrain, 0)).contains(&id) && terrain[4 + id as usize / 8] & (1 << (id % 8)) != 0
}
fn validate_feature(catalog: &Catalog<'_>, i: usize, overlay: Overlay) -> Result<()> {
	use Overlay::*;
	let row = catalog.data.row(b"TILE", i);
	let rule = objects::terrain_rule(catalog, i);
	let terrain = string(rule, 0, 32);
	let occupied = short(row, 16) >= 0 || short(row, 18) >= 0;
	let accepts = overlay.allowed_on(row, rule);
	ensure!(accepts, "{} is unavailable on {terrain}.", overlay.name());
	match overlay {
		Hut | Camp | Start => {
			let other = [Hut, Camp, Start]
				.into_iter()
				.find(|&v| v != overlay && v.present(row));
			if let Some(other) = other {
				bail!("Remove the {} first.", other.name().to_lowercase());
			}
			if overlay != Start {
				ensure!(!occupied, "A city or structure already occupies this tile.");
			}
		}
		Ruins => ensure!(
			!occupied && !Hut.present(row) && !Camp.present(row),
			"Ruins need a tile without a city, structure, hut, or camp."
		),
		Fortress | Barricade => ensure!(
			!flag(row, WORKS, layout::SATELLITES),
			"Remove the structure before adding a fort or barricade."
		),
		_ => {}
	}
	Ok(())
}

fn set_overlay(r: &mut [u8], overlay: Overlay, on: bool, tribe: i16) {
	use Overlay::*;
	if let Some(mask) = overlay.flag() {
		set(r, WORKS, mask, on);
	}
	match overlay {
		Road if !on => set(r, WORKS, Tile::RAILROAD, false),
		Railroad if on => set(r, WORKS, Tile::ROAD, true),
		Irrigation if on => set(r, WORKS, Tile::MINE, false),
		Mine if on => set(r, WORKS, Tile::IRRIGATION, false),
		Hut | Camp => {
			if on {
				put(r, 25, 0);
			}
			if overlay == Camp {
				put_short(r, 14, if on { tribe } else { -1 });
			}
		}
		Ruins => put(r, 25, i32::from(on)),
		Victory => put_short(r, 23, if on { 0 } else { -1 }),
		_ => {}
	}
}

#[derive(Default)]
pub struct Losses {
	cities: usize,
	structures: usize,
	units: usize,
	starts: usize,
	resources: usize,
	overlays: usize,
	palaces: usize,
	terrain: usize,
}
impl Losses {
	pub fn summary(&self) -> String {
		let parts: Vec<_> = [
			(self.cities, "city", "cities"),
			(self.units, "unit", "units"),
			(self.starts, "starting location", "starting locations"),
			(self.structures, "structure", "structures"),
			(self.resources, "resource", "resources"),
			(self.overlays, "map feature", "map features"),
			(
				self.palaces,
				"palace from a copied city",
				"palaces from copied cities",
			),
		]
		.into_iter()
		.filter(|p| p.0 > 0)
		.map(|(n, one, many)| format!("{n} {}", if n == 1 { one } else { many }))
		.collect();
		let removed = match parts.as_slice() {
			[] => String::new(),
			[only] => only.clone(),
			[first, last] => format!("{first} and {last}"),
			[rest @ .., last] => format!("{}, and {last}", rest.join(", ")),
		};
		let mut changes = match self.terrain {
			0 => String::new(),
			1 => "replace 1 terrain tile".to_owned(),
			n => format!("replace {n} terrain tiles"),
		};
		if !removed.is_empty() {
			if !changes.is_empty() {
				changes.push_str(" and ");
			}
			changes.push_str("remove ");
			changes.push_str(&removed);
		}
		changes
	}
}
pub struct Edit {
	pub paste: bool,
	pub data: Biq,
	pub losses: Losses,
	pub message: String,
}
impl Edit {
	pub fn delete(catalog: &Catalog<'_>, target: objects::Target) -> Result<Self> {
		let mut edit = Self::new(catalog.data);
		edit.data = objects::delete(catalog, target)?;
		let ships = target.docked(catalog);
		if !ships.is_empty() {
			edit.losses.cities = 1;
			edit.losses.units = ships.len();
		}
		edit.message = format!("Deleted {}", target.label(catalog));
		Ok(edit)
	}
	fn new(data: &Biq) -> Self {
		Self {
			paste: false,
			data: data.clone(),
			losses: Losses::default(),
			message: String::new(),
		}
	}
}

pub fn apply(root: &Path, catalog: &Catalog<'_>, stroke: &Stroke) -> Result<Edit> {
	let brush = stroke.brush;
	let tiles = &stroke.tiles;
	let mut edit = Edit::new(catalog.data);
	if let Kind::Terrain(id) = brush.kind {
		terrain::paint(root, catalog, &mut edit, tiles, id, brush.scatter)?;
	} else if brush.kind == Kind::Overlay(Overlay::River) {
		if let Some(hit) = stroke.point {
			river::edit_point(&mut edit.data, hit, !brush.erase)?;
		} else {
			river::rivers(&mut edit.data, &stroke.edges, !brush.erase)?;
		}
	} else if brush.kind == Kind::Clear {
		clear(catalog, &mut edit, tiles)?;
	} else if let Kind::Overlay(o) = brush.kind
		&& (o.structure().is_some() || o == Overlay::Start)
	{
		place_overlays(catalog, &mut edit, tiles, o, brush)?;
	} else {
		let mut skipped = 0;
		let mut why = String::new();
		for &i in tiles {
			if let Err(error) = paint_tile(catalog, &mut edit, i, brush) {
				why = error.to_string();
				skipped += 1;
			}
		}
		if skipped > 0 {
			ensure!(skipped < tiles.len(), "{why}");
			edit.message = format!("Skipped {skipped} of {} tiles. {why}", tiles.len());
		}
	}
	if matches!(brush.kind, Kind::Resource(_)) || edit.losses.resources > 0 {
		layout::count_resources(&mut edit.data, catalog.source(b"GOOD").rows(b"GOOD").len())?;
	}
	if edit.message.is_empty() {
		edit.message = brush.label(catalog);
	}
	Ok(edit)
}

fn paint_tile(catalog: &Catalog<'_>, edit: &mut Edit, i: usize, brush: Brush) -> Result<()> {
	let on = !brush.erase;
	let edit_box = edit.data.edit(b"TILE", i);
	match brush.kind {
		Kind::Fog => set(edit_box, FEATURES, Tile::INITIALLY_REVEALED, on),
		Kind::Resource(id) => {
			if on {
				let t = catalog
					.source(b"TERR")
					.row(b"TERR", (edit_box[34] >> 4) as usize);
				ensure!(
					allowed(t, id),
					"{} is unavailable on {}.",
					record_name(
						b"GOOD",
						id as usize,
						catalog.source(b"GOOD").row(b"GOOD", id as usize)
					),
					record_name(b"TERR", (edit_box[34] >> 4) as usize, t)
				);
			}
			put(edit_box, 2, if on { id } else { -1 });
		}
		Kind::Overlay(overlay) => {
			if on {
				validate_feature(catalog, i, overlay)?;
			}
			if on
				&& matches!(overlay, Overlay::Hut | Overlay::Camp)
				&& Overlay::Ruins.present(edit_box)
			{
				edit.losses.overlays += 1;
			}
			set_overlay(edit_box, overlay, on, brush.owner.id as i16);
		}
		Kind::Ownership => {
			edit_box[1] = if on {
				layout::territory(brush.owner)
			} else {
				0
			}
		}
		_ => unreachable!(),
	}
	Ok(())
}

fn place_overlays(
	catalog: &Catalog<'_>,
	edit: &mut Edit,
	tiles: &Tiles,
	overlay: Overlay,
	brush: Brush,
) -> Result<()> {
	let structure = overlay.structure();
	let tag = if structure.is_some() {
		b"CLNY"
	} else {
		b"SLOC"
	};
	let grid = Grid::from(catalog.data);
	if brush.erase {
		if !edit.data.has(tag) {
			return Ok(());
		}
		edit.data.rows_mut(tag).retain(|row| {
			let (x, y) = layout::position(tag, row);
			!grid.index(x, y).is_some_and(|tile| tiles.contains(&tile))
				|| structure.is_some_and(|k| k != number(row, 16))
		});
	} else {
		objects::ensure_owner(catalog, tag, brush.owner)?;
		let mut row = vec![0; if structure.is_some() { 20 } else { 16 }];
		if let Some(k) = structure {
			put(&mut row, 16, k);
		}
		layout::set_owner(tag, &mut row, brush.owner);
		let mut added = Vec::new();
		let mut why = String::new();
		for &i in tiles {
			if let Err(error) = objects::check_location(catalog, i, tag, &row) {
				why = error.to_string();
				continue;
			}
			let (x, y) = grid.coords(i);
			layout::move_to(tag, &mut row, x, y);
			if structure.is_some() && Overlay::Ruins.present(edit.data.row(b"TILE", i)) {
				edit.losses.overlays += 1;
				put(edit.data.edit(b"TILE", i), 25, 0);
			}
			added.push(Rc::new(row.clone()));
		}
		ensure!(!added.is_empty(), "{why}");
		if !why.is_empty() {
			edit.message = format!(
				"Skipped {} of {} tiles. {why}",
				tiles.len() - added.len(),
				tiles.len()
			);
		}
		if !edit.data.has(tag) {
			edit.data.set_rows(tag, []);
		}
		edit.data.rows_mut(tag).extend(added);
	}
	if structure.is_some() {
		layout::refresh_indices(&mut edit.data)?;
	} else {
		layout::sync_starts(&mut edit.data);
	}
	Ok(())
}

fn remove_objects(
	catalog: &Catalog<'_>,
	edit: &mut Edit,
	tiles: &Tiles,
	mut remove: impl FnMut(Object, usize, &Catalog<'_>) -> bool,
) -> Result<()> {
	let grid = Grid::from(catalog.data);
	let mut removed = Vec::new();
	let updated = Catalog {
		data: &edit.data,
		defaults: catalog.defaults,
	};
	for tag in layout::OBJECTS {
		for (id, row) in catalog.data.rows(tag).iter().enumerate() {
			let (x, y) = layout::position(tag, row);
			let Some(i) = grid.index(x, y) else { continue };
			let object = Object { tag, id };
			if !tiles.contains(&i) || !remove(object, i, &updated) {
				continue;
			}
			match tag {
				b"CITY" => edit.losses.cities += 1,
				b"CLNY" => edit.losses.structures += 1,
				b"SLOC" => edit.losses.starts += 1,
				b"UNIT" => edit.losses.units += 1,
				_ => unreachable!(),
			}
			removed.push(object);
		}
	}
	for object in removed.into_iter().rev() {
		edit.data.rows_mut(object.tag).remove(object.id);
	}
	if edit.losses.cities + edit.losses.structures > 0 {
		layout::refresh_indices(&mut edit.data)?;
	}
	if edit.losses.starts > 0 {
		layout::sync_starts(&mut edit.data);
	}
	if edit.losses.cities > 0 {
		layout::refresh_territory(catalog.data, &mut edit.data);
	}
	Ok(())
}
/// An overlay includes starts and structures. Resources, cities, units,
/// ownership, and visibility have independent commands.
pub fn remove_overlays(catalog: &Catalog<'_>, tile: usize, which: Option<Overlay>) -> Result<Biq> {
	let mut edit = Edit::new(catalog.data);
	let tiles = Tiles::from([tile]);
	if which.is_none() {
		remove_objects(catalog, &mut edit, &tiles, |o, _, _| {
			matches!(o.tag, b"CLNY" | b"SLOC")
		})?;
	}
	for overlay in Overlay::ALL {
		if which.is_some_and(|choice| choice != overlay)
			|| !overlay.present(edit.data.row(b"TILE", tile))
		{
			continue;
		}
		if overlay == Overlay::River {
			river::clear_rivers(&mut edit.data, &tiles)?;
		} else {
			set_overlay(edit.data.edit(b"TILE", tile), overlay, false, 0);
		}
	}
	Ok(edit.data)
}

fn clear(catalog: &Catalog<'_>, edit: &mut Edit, tiles: &Tiles) -> Result<()> {
	remove_objects(catalog, edit, tiles, |_, _, _| true)?;
	edit.losses.overlays += tiles
		.iter()
		.filter(|&&i| Overlay::River.present(edit.data.row(b"TILE", i)))
		.count();
	river::clear_rivers(&mut edit.data, tiles)?;
	for &i in tiles {
		let edit_box = edit.data.edit(b"TILE", i);
		if number(edit_box, 2) >= 0 {
			edit.losses.resources += 1;
			put(edit_box, 2, -1);
		}
		for overlay in Overlay::ALL {
			if overlay != Overlay::Start && overlay.present(edit_box) {
				edit.losses.overlays += 1;
				set_overlay(edit_box, overlay, false, 0);
			}
		}
		if flag(edit_box, FEATURES, Tile::INITIALLY_REVEALED) {
			edit.losses.overlays += 1;
		}
		if edit_box[1] != 0 {
			edit.losses.overlays += 1;
		}
		set(edit_box, FEATURES, Tile::INITIALLY_REVEALED, false);
		edit_box[1] = 0;
	}
	Ok(())
}
