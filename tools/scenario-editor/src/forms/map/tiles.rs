use super::*;
use crate::{
	objects::Object,
	paint::{self, Brush, Hit, Kind, Stroke},
};
use civ3_game::map::Tile;

pub(super) fn title(kind: Kind) -> &'static str {
	match kind {
		Kind::Terrain(_) => "Paint terrain",
		Kind::Resource(_) => "Paint resources",
		Kind::Overlay(_) => "Paint overlays",
		Kind::Fog => "Fog of war",
		Kind::Ownership => "Paint tile ownership",
		Kind::Clear => "Clear tiles",
	}
}
fn tribes(catalog: &Catalog<'_>) -> Choices {
	objects::owners(catalog, false, true)
		.into_iter()
		.filter_map(|(key, name)| {
			let owner = Owner::from_key(key);
			(owner.kind == 1).then_some((owner.id, name.trim_start_matches("Barbarians · ").into()))
		})
		.collect()
}
fn territory(catalog: &Catalog<'_>) -> Choices {
	let mut owners = objects::owners(catalog, true, false);
	owners[0].1 = "Unclaimed".into();
	owners
}

pub(super) fn brush_fields(fields: &mut Parameters, catalog: &Catalog<'_>, brush: Brush) {
	let owner = brush.owner;
	fields.group("Brush");
	match brush.kind {
		Kind::Terrain(id) => {
			fields.choose(Key::Base, "Terrain", id, terrain_choices(catalog));
			fields.toggle(Key::Scatter, "Randomize bonus grassland", brush.scatter);
			fields.hint("Choose Bonus grassland for a guaranteed shield.");
		}
		Kind::Resource(id) => {
			fields.choose(
				Key::Resource,
				"Natural resource",
				id,
				catalog.choices(b"GOOD"),
			);
			fields.hint("Only terrain that allows this resource will change.");
			fields.toggle(Key::Erase, "Remove resources instead", brush.erase);
		}
		Kind::Overlay(overlay) => {
			fields.choose(Key::Kind, "Overlay", overlay as i32, Overlay::choices());
			fields.toggle(Key::Erase, "Remove this overlay instead", brush.erase);
			let default = if owner.kind == 1 { Owner::ANY } else { owner };
			fields.choose(
				Key::Holder,
				"Owner",
				default.key(),
				objects::owners(catalog, true, false),
			);
			if overlay == Overlay::Start {
				fields.hint(START_HINT);
			}
			let items = tribes(catalog);
			fields.choose(
				Key::Tribe,
				"Barbarian tribe",
				if owner.kind == 1 {
					owner.id
				} else {
					items.first().map_or(75, |p| p.0)
				},
				items,
			);
		}
		Kind::Fog => {
			fields.choose(
				Key::Erase,
				"Fog of war",
				brush.erase as i32,
				options(0, &["Reveal tiles", "Restore fog"]),
			);
			fields.hint("While this brush is active, dark tiles start hidden. Revealing a tile makes it visible to every player.");
		}
		Kind::Ownership => {
			fields.choose(
				Key::Holder,
				"Tile owner",
				if owner.kind == 1 { 0 } else { owner.key() },
				territory(catalog),
			);
			fields.hint(
				"This marks the scenario map. At game start, cities and culture determine territory.",
			);
		}
		Kind::Clear => {}
	}
	fields.choose(
		Key::Diameter,
		"Brush size",
		brush.diameter,
		[1, 3, 5, 7]
			.into_iter()
			.map(|n| (n, format!("{n} × {n}")))
			.collect(),
	);
	if matches!(
		brush.kind,
		Kind::Overlay(_) | Kind::Resource(_) | Kind::Fog | Kind::Ownership
	) {
		fields.hint("Hold Shift to reverse the brush.");
	}
}

pub(super) fn brush(old: Brush, answers: &Answers<'_>) -> Result<Brush> {
	let mut brush = Brush {
		diameter: answers.int(Key::Diameter),
		..old
	};
	brush.erase = answers.get(Key::Erase).is_some_and(|v| v.int() != 0);
	brush.kind = match old.kind {
		Kind::Terrain(_) => {
			brush.scatter = answers.on(Key::Scatter);
			Kind::Terrain(answers.int(Key::Base))
		}
		Kind::Resource(_) => Kind::Resource(answers.int(Key::Resource)),
		Kind::Overlay(_) => {
			let overlay = Overlay::ALL[answers.int(Key::Kind) as usize];
			brush.owner = if overlay == Overlay::Camp {
				Owner {
					kind: 1,
					id: answers.int(Key::Tribe),
				}
			} else {
				Owner::from_key(answers.int(Key::Holder))
			};
			ensure!(
				brush.erase || overlay.structure().is_none() || brush.owner.kind > 1,
				"Choose a civilization or player slot to own this structure."
			);
			Kind::Overlay(overlay)
		}
		Kind::Ownership => {
			brush.owner = Owner::from_key(answers.int(Key::Holder));
			Kind::Ownership
		}
		kind => kind,
	};
	Ok(brush)
}

pub(super) fn fields(fields: &mut Parameters, catalog: &Catalog<'_>, i: usize) {
	let data = catalog.data;
	let row = data.row(b"TILE", i);
	fields.group("Tile");
	fields.choose(
		Key::Base,
		"Terrain",
		paint::terrain_id(row),
		terrain_choices(catalog),
	);
	let mut goods = options(-1, &["None"]);
	goods.extend(paint::resources(catalog, (row[34] >> 4) as usize));
	let resource = number(row, 2);
	if !goods.iter().any(|g| g.0 == resource)
		&& let Some(item) = catalog
			.choices(b"GOOD")
			.into_iter()
			.find(|p| p.0 == resource)
	{
		goods.push(item);
	}
	fields.choose(Key::Resource, "Resource", resource, goods);
	fields.choose(
		Key::Holder,
		"Tile owner",
		paint::territory_owner(row).key(),
		territory(catalog),
	);
	fields.toggle(
		Key::Revealed,
		"Reveal to all civilizations at game start",
		paint::flag(row, layout::FEATURES, Tile::INITIALLY_REVEALED),
	);
	fields.group("Improvements");
	let mut toggles = |features: &[Overlay]| {
		for &o in features {
			fields.toggle(Key::Feature(o), o.name(), o.present(row));
		}
	};
	use Overlay::*;
	toggles(&[Road, Railroad, Irrigation, Mine, Fortress, Barricade]);
	fields.group("Sites and damage");
	for o in [Hut, Camp, Victory, Ruins, Pollution, Craters] {
		fields.toggle(Key::Feature(o), o.name(), o.present(row));
	}
	let tribe = layout::short(row, 14) as i32;
	let items = tribes(catalog);
	fields.choose(
		Key::Tribe,
		"Barbarian tribe",
		if tribe >= 0 {
			tribe
		} else {
			items.first().map_or(75, |p| p.0)
		},
		items,
	);
	fields.group("Starting location");
	let mut owners = options(-1, &["No start"]);
	owners.extend(objects::owners(catalog, true, false));
	let start = layout::at(data, b"SLOC", i)
		.next()
		.map_or(-1, |id| layout::owner(b"SLOC", data.row(b"SLOC", id)).key());
	fields.choose(Key::StartOwner, "Starting location for", start, owners);
	fields.hint(START_HINT);
	fields.group("Structure");
	let mut buildings = options(-1, &["None"]);
	buildings.extend((0..4).map(|k| (k, objects::structure_name(k).into())));
	let building = layout::at(data, b"CLNY", i)
		.next()
		.map(|id| data.row(b"CLNY", id));
	fields.choose(
		Key::Structure,
		"Structure",
		building.map_or(-1, |r| number(r, 16)),
		buildings,
	);
	fields.choose(
		Key::BuildingOwner,
		"Structure owner",
		building
			.map_or(Owner::FIRST, |r| layout::owner(b"CLNY", r))
			.key(),
		objects::owners(catalog, false, false),
	);
	fields.group("River edges");
	for (edge, name) in [
		(1, "Northeast"),
		(3, "Southeast"),
		(5, "Southwest"),
		(7, "Northwest"),
	] {
		fields.toggle(Key::Edge(edge), name, row[0] & (1 << edge) != 0);
	}
}

pub fn linked(fields: &mut [Setting], at: usize, catalog: &Catalog<'_>) {
	use Key::{Feature, StartOwner};
	use Overlay::*;
	let Some(key) = fields[at].parameter() else {
		return;
	};
	let state = fields[at].value.int();
	if key == Key::Kind {
		let owner = fields
			.iter_mut()
			.find(|f| f.parameter() == Some(Key::Holder))
			.unwrap();
		owner.hint = if state == Start as i32 {
			START_HINT.into()
		} else {
			String::new()
		};
	}
	if key == Key::Base
		&& let Some(field) = fields
			.iter_mut()
			.find(|f| f.parameter() == Some(Key::Resource))
	{
		let mut goods = options(-1, &["None"]);
		goods.extend(paint::resources(catalog, paint::base_id(state)));
		if !goods.iter().any(|g| g.0 == field.value.int()) {
			field.hint="The new terrain does not allow the previous resource. Choose another or cancel to keep it.".into();
			field.value = Value::Int(-1);
		}
		field.control = Control::Pick(goods);
	}
	let mut set = |key, value| {
		if let Some(f) = fields.iter_mut().find(|f| f.parameter() == Some(key)) {
			f.value = Value::Int(value);
		}
	};
	match key {
		Feature(Mine) if state != 0 => set(Feature(Irrigation), 0),
		Feature(Irrigation) if state != 0 => set(Feature(Mine), 0),
		Feature(Railroad) if state != 0 => set(Feature(Road), 1),
		Feature(Road) if state == 0 => set(Feature(Railroad), 0),
		Feature(Hut | Camp | Ruins) if state != 0 => {
			for o in [Hut, Camp, Ruins] {
				if key != Feature(o) {
					set(Feature(o), 0);
				}
			}
			if key != Feature(Ruins) {
				set(StartOwner, -1);
			}
		}
		StartOwner if state >= 0 => {
			set(Feature(Hut), 0);
			set(Feature(Camp), 0);
		}
		_ => {}
	}
}

pub(super) fn apply(
	root: &Path,
	catalog: &Catalog<'_>,
	i: usize,
	answers: &Answers<'_>,
) -> Result<Biq> {
	let changed = |k| {
		answers
			.0
			.iter()
			.any(|f| f.parameter() == Some(k) && f.changed())
	};
	let int = |k| answers.int(k);
	let mut data = catalog.data.clone();
	let defaults = catalog.defaults;
	let apply = |data: &mut Biq, kind, erase| {
		let mut brush = Brush::new(kind);
		brush.erase = erase;
		if kind == Kind::Overlay(Overlay::Camp) {
			brush.owner = Owner {
				kind: 1,
				id: int(Key::Tribe),
			};
		}
		let mut stroke = Stroke::new(brush);
		stroke.tiles.insert(i);
		if let Kind::Overlay(Overlay::River) = kind {
			for side in [1, 3, 5, 7] {
				if changed(Key::Edge(side)) && answers.on(Key::Edge(side)) != erase {
					stroke.edges.insert(Hit { tile: i, side });
				}
			}
		}
		let edit = paint::apply(root, &Catalog { data, defaults }, &stroke)?;
		let changes = edit.losses.summary();
		ensure!(
			changes.is_empty(),
			"This would {changes}. Clear the conflicting features first, or use the brush to review the change."
		);
		*data = edit.data;
		Ok::<_, anyhow::Error>(())
	};
	// Deletions precede additions, so a hut can become a start and a
	// barricade can become an airfield in a single transaction.
	let structure = int(Key::Structure);
	let start = int(Key::StartOwner);
	for (tag, key) in [(b"CLNY", Key::Structure), (b"SLOC", Key::StartOwner)] {
		if !changed(key) {
			continue;
		}
		let old = layout::at(&data, tag, i).next();
		if let Some(id) = old
			&& (int(key) < 0 || tag == b"CLNY")
		{
			data = objects::delete(
				&Catalog {
					data: &data,
					defaults,
				},
				Target::One(Object { tag, id }),
			)?;
		}
	}
	for overlay in Overlay::ALL {
		let key = Key::Feature(overlay);
		if changed(key) && !answers.on(key) {
			apply(&mut data, Kind::Overlay(overlay), true)?;
		}
	}
	if changed(Key::Resource) {
		apply(&mut data, Kind::Resource(0), true)?;
	}
	if (1..=7)
		.step_by(2)
		.any(|s| changed(Key::Edge(s)) && !answers.on(Key::Edge(s)))
	{
		apply(&mut data, Kind::Overlay(Overlay::River), true)?;
	}
	if changed(Key::Base) {
		apply(&mut data, Kind::Terrain(int(Key::Base)), false)?;
	}
	if (1..=7)
		.step_by(2)
		.any(|s| changed(Key::Edge(s)) && answers.on(Key::Edge(s)))
	{
		apply(&mut data, Kind::Overlay(Overlay::River), false)?;
	}
	if changed(Key::Resource) && int(Key::Resource) >= 0 {
		apply(&mut data, Kind::Resource(int(Key::Resource)), false)?;
	}
	for overlay in Overlay::ALL {
		let key = Key::Feature(overlay);
		if (changed(key) || overlay == Overlay::Camp && changed(Key::Tribe)) && answers.on(key) {
			apply(&mut data, Kind::Overlay(overlay), false)?;
		}
	}
	let assign = |data: &mut Biq, tag, owner, what| {
		let old = layout::at(data, tag, i).next();
		let c = Catalog { data, defaults };
		*data = if let Some(id) = old {
			objects::reassign(&c, Target::One(Object { tag, id }), owner)?
		} else {
			objects::place(&c, i, owner, what)?
		};
		Ok::<_, anyhow::Error>(())
	};
	if changed(Key::StartOwner) && start >= 0 {
		assign(&mut data, b"SLOC", Owner::from_key(start), Placement::Start)?;
	}
	if (changed(Key::Structure) || changed(Key::BuildingOwner)) && structure >= 0 {
		assign(
			&mut data,
			b"CLNY",
			Owner::from_key(int(Key::BuildingOwner)),
			Placement::Structure(structure),
		)?;
	}
	if changed(Key::Structure)
		&& structure >= 0
		&& let Some(id) = layout::at(catalog.data, b"CLNY", i).next()
	{
		// During validation we vacate the old site before placing its
		// replacement. Preserve the authored position in the list and any
		// trailing data from this structure when committing the new type.
		let mut original = catalog.data.row(b"CLNY", id).to_vec();
		let rows = data.rows_mut(b"CLNY");
		let updated = rows.pop().unwrap();
		original[..20].copy_from_slice(&updated[..20]);
		rows.insert(id, std::rc::Rc::new(original));
		layout::refresh_indices(&mut data)?;
	}
	if changed(Key::Revealed) {
		apply(&mut data, Kind::Fog, !answers.on(Key::Revealed))?;
	}
	if changed(Key::Holder) {
		data.edit(b"TILE", i)[1] = layout::territory(Owner::from_key(int(Key::Holder)));
	}
	Ok(data)
}
