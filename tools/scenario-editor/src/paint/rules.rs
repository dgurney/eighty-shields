//! A terrain rule can make features and objects already on the map
//! impossible to place. Only remove things the edited rule used to allow.
use super::*;
use std::collections::BTreeMap;

pub fn apply_terrain_rules(before: &Biq, draft: &mut Biq, id: usize) -> Result<String> {
	if !draft.has(b"WMAP") || before.row(b"TERR", id) == draft.row(b"TERR", id) {
		return Ok(String::new());
	}
	let catalog = Catalog {
		data: before,
		defaults: before,
	};
	let changed: Tiles = before
		.rows(b"TILE")
		.iter()
		.enumerate()
		.filter_map(|(i, r)| ((r[34] >> 4) as usize == id).then_some(i))
		.collect();
	let mut edit = Edit::new(draft);
	let mut details = Vec::new();
	remove_objects(&catalog, &mut edit, &changed, |object, tile, updated| {
		if !object.fits_terrain(updated, tile) && object.fits_terrain(&catalog, tile) {
			let (x, y) = layout::position(object.tag, before.row(object.tag, object.id));
			details.push(format!("{} at ({x}, {y})", object.name(&catalog)));
			true
		} else {
			false
		}
	})?;
	let mut counts = BTreeMap::<String, usize>::new();
	let updated = Catalog {
		data: draft,
		defaults: draft,
	};
	for i in changed {
		for feature in removed_features(&catalog, &updated, i) {
			let name = feature.name(&updated);
			match feature {
				Removed::Resource(_) => {
					put(edit.data.edit(b"TILE", i), 2, -1);
					edit.losses.resources += 1;
				}
				Removed::Overlay(overlay) => {
					set_overlay(edit.data.edit(b"TILE", i), overlay, false, 0)
				}
			}
			*counts.entry(name).or_default() += 1;
		}
	}
	if edit.losses.resources > 0 {
		layout::count_resources(&mut edit.data, draft.rows(b"GOOD").len())?;
	}
	for (name, count) in counts {
		details.push(format!("{name} × {count}"));
	}
	*draft = edit.data;
	Ok(details.join("\n"))
}

enum Removed {
	Resource(i32),
	Overlay(Overlay),
}
impl Removed {
	fn name(&self, catalog: &Catalog<'_>) -> String {
		match *self {
			Self::Resource(id) => {
				record_name(b"GOOD", id as usize, catalog.data.row(b"GOOD", id as usize))
			}
			Self::Overlay(overlay) => overlay.name().to_owned(),
		}
	}
}

fn removed_features(before: &Catalog<'_>, after: &Catalog<'_>, i: usize) -> Vec<Removed> {
	let old = before.data.row(b"TILE", i);
	let row = after.data.row(b"TILE", i);
	let terrain = (row[34] >> 4) as usize;
	let old_rule = before.data.row(b"TERR", terrain);
	let new_rule = after.data.row(b"TERR", terrain);
	let mut removed = Vec::new();
	let id = number(row, 2);
	if id >= 0 && allowed(old_rule, number(old, 2)) && !allowed(new_rule, id) {
		removed.push(Removed::Resource(id));
	}
	let previous = objects::terrain_rule(before, i);
	let next = objects::terrain_rule(after, i);
	for overlay in Overlay::ALL {
		if overlay.present(row)
			&& overlay.allowed_on(old, previous)
			&& !overlay.allowed_on(row, next)
		{
			removed.push(Removed::Overlay(overlay));
		}
	}
	removed
}

// A category import can put objects on a different map, replace their
// unit classes or change terrain restrictions independently. Accept
// exceptions from either file, but don't introduce new ones by mixing them.
pub fn check_import(
	data: &Biq,
	base: &Biq,
	source: &Biq,
	chosen: impl Fn(crate::biq::Tag) -> bool,
) -> Result<()> {
	if !data.has(b"WMAP") {
		return Ok(());
	}
	let origin = |tag| {
		let from = if chosen(tag) { source } else { base };
		Catalog {
			data: from,
			defaults: from,
		}
	};
	let after = Catalog {
		data,
		defaults: data,
	};
	for tag in layout::OBJECTS {
		if chosen(tag) == chosen(b"WMAP")
			&& chosen(tag) == chosen(b"TERR")
			&& (tag != b"UNIT" || chosen(tag) == chosen(b"CITY") && chosen(tag) == chosen(b"PRTO"))
		{
			continue;
		}
		let before = origin(tag);
		for (id, row) in data.rows(tag).iter().enumerate() {
			let object = Object { tag, id };
			if !object.fits_terrain(&after, object.tile(data))
				&& object.fits_terrain(&before, object.tile(before.data))
			{
				let (x, y) = layout::position(tag, row);
				let name = object.name(&after);
				bail!(
					"{name} cannot occupy ({x}, {y}). Import the map, objects, and related rules together, or move this object first."
				);
			}
		}
	}
	if chosen(b"WMAP") != chosen(b"TERR") || chosen(b"WMAP") != chosen(b"GOOD") {
		let map = origin(b"WMAP");
		for rows in 0..data.rows(b"TILE").len() {
			if let Some(kind) = removed_features(&map, &after, rows).first() {
				let (x, y) = Grid::from(data).coords(rows);
				let label = kind.name(&after);
				bail!(
					"The terrain at ({x}, {y}) would no longer allow {label}. Import the map and terrain rules together, or edit this tile first."
				);
			}
		}
	}
	Ok(())
}
