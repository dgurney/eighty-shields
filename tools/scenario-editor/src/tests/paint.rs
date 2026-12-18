use super::objects::plain;
use super::*;
use crate::{
	biq::{Biq, number, put},
	catalog::Catalog,
	forms::{
		Topic, Value,
		map::{self, Key, Outcome, Task},
	},
	layout::{self, FEATURES, Grid, WORKS},
	objects::{self, Placement, UnitSpec},
	paint::{self, Brush, Hit, Kind, Overlay, Stroke, Tiles},
};
use civ3_game::map::Tile;

fn brush(data: &Biq, defaults: &Biq, kind: Kind, i: usize, erase: bool) -> paint::Edit {
	let mut b = Brush::new(kind);
	b.owner = if kind == Kind::Overlay(Overlay::Camp) {
		Owner { kind: 1, id: 75 }
	} else {
		Owner::FIRST
	};
	b.erase = erase;
	let mut stroke = Stroke::new(b);
	stroke.add(Grid::from(data), Hit { tile: i, side: 1 });
	paint::apply(&install(), &Catalog { data, defaults }, &stroke).unwrap()
}

#[test]
fn brush_footprints_interpolation_and_selection() {
	let grid = Grid {
		width: 24,
		height: 22,
		wrap: 3,
	};
	for n in [1, 3, 5, 7] {
		let mut b = Brush::new(Kind::Fog);
		b.diameter = n;
		let mut stroke = Stroke::new(b);
		let corner = Hit { tile: 0, side: 1 };
		stroke.add(grid, corner);
		stroke.add(grid, corner);
		assert_eq!(stroke.tiles.len(), (n * n) as usize);
		if n > 1 {
			for (x, y) in [(23, 21), (0, 20), (22, 0)] {
				assert!(stroke.tiles.contains(&grid.index(x, y).unwrap()));
			}
		}
	}
	let mut s = Stroke::new(Brush::new(Kind::Resource(1)));
	s.add(grid, Hit { tile: 0, side: 1 });
	s.add(
		grid,
		Hit {
			tile: grid.index(12, 12).unwrap(),
			side: 3,
		},
	);
	assert_eq!(s.tiles.len(), 13);
	for n in 0..=12 {
		assert!(s.tiles.contains(&grid.index(n, n).unwrap()));
	}
	let (a, b) = (grid.index(6, 6).unwrap(), grid.index(10, 8).unwrap());
	assert_eq!(paint::rectangle(grid, a, b).len(), 8);
	assert_eq!(paint::rectangle(grid, a, b), paint::rectangle(grid, b, a));
}

#[test]
#[ignore = "requires Conquests rules"]
fn mirrored_edges_corners_and_flood_plains() {
	let root = install();
	let mut view = ScenarioView::fresh(&root, false).unwrap();
	let map = plain(&view);
	let grid = Grid::from(&map);
	let at = |x, y| grid.index(x, y).unwrap();
	let mut dry = brush(&map, &view.defaults, Kind::Terrain(0), at(7, 5), false).data;
	dry.edit(b"TILE", at(7, 5)).extend([29, 72, 61, 11]);
	let mut river = Stroke::new(Brush::new(Kind::Overlay(Overlay::River)));
	river.add(
		grid,
		Hit {
			tile: at(6, 6),
			side: 1,
		},
	);
	river.add(
		grid,
		Hit {
			tile: at(7, 7),
			side: 1,
		},
	);
	let wet = paint::apply(
		&root,
		&Catalog {
			data: &dry,
			defaults: &view.defaults,
		},
		&river,
	)
	.unwrap()
	.data;
	// Two contiguous edges in the original editor set four corner bits.
	for (x, y, mask) in [(7, 5, 48), (6, 6, 6), (8, 6, 96), (7, 7, 3)] {
		assert_eq!(wet.row(b"TILE", at(x, y))[0], mask);
	}
	assert_eq!(wet.row(b"TILE", at(7, 5))[34], 0x40);
	assert_eq!(wet.rows(b"TILE").iter().filter(|r| r[0] != 0).count(), 4);
	river.brush.reverse();
	let back = paint::apply(
		&root,
		&Catalog {
			data: &wet,
			defaults: &view.defaults,
		},
		&river,
	)
	.unwrap()
	.data;
	assert_eq!(back.bytes(), dry.bytes());
	let rim = brush(
		&map,
		&view.defaults,
		Kind::Overlay(Overlay::River),
		at(23, 7),
		false,
	)
	.data;
	assert_eq!(rim.row(b"TILE", at(0, 6))[0], 32);
	assert_eq!(rim.row(b"TILE", at(23, 7))[0], 2);
	let submerged = brush(&rim, &view.defaults, Kind::Terrain(11), at(0, 6), false);
	assert!(!submerged.losses.summary().is_empty());
	assert_eq!(submerged.data.row(b"TILE", at(23, 7))[0], 2);
	let restored = brush(
		&submerged.data,
		&view.defaults,
		Kind::Terrain(Tile::GRASSLAND),
		at(0, 6),
		false,
	);
	assert_eq!(restored.data.row(b"TILE", at(0, 6))[0], 32);
	let mut corner = wet.clone();
	for (x, y, bit) in [(6, 4, 8), (5, 5, 4), (7, 5, 2), (6, 6, 1)] {
		corner.edit(b"TILE", at(x, y))[40] |= bit;
	}
	let lake = brush(
		&corner,
		&view.defaults,
		Kind::Terrain(Tile::COAST),
		at(6, 6),
		false,
	);
	for (x, y, mask, bit) in [
		(6, 4, 0, 8),
		(5, 5, 0, 4),
		(7, 5, 48, 2),
		(6, 6, 0, 0),
		(8, 6, 96, 0),
		(7, 7, 3, 0),
	] {
		let row = lake.data.row(b"TILE", at(x, y));
		assert_eq!((row[0], row[40] & 15), (mask, bit));
	}
	let back = brush(
		&lake.data,
		&view.defaults,
		Kind::Terrain(Tile::GRASSLAND),
		at(6, 6),
		false,
	);
	assert_eq!(back.data.row(b"TILE", at(6, 6))[0], 6);
	view.apply(&root, wet).unwrap();
	assert!(
		view.world.as_ref().unwrap().cells[at(7, 5)]
			.items
			.iter()
			.any(|s| s == "River")
	);
}

#[test]
#[ignore = "requires Conquests rules"]
fn all_overlays_and_unknown_tile_bytes() {
	let root = install();
	let mut view = ScenarioView::fresh(&root, true).unwrap();
	let mut map = plain(&view);
	let tile = 77;
	let edit = map.edit(b"TILE", tile);
	edit.extend([50, 51, 52, 53]);
	put(edit, 10, 1024);
	let flags = number(edit, WORKS);
	put(edit, WORKS, flags | 1 << 17);
	let defaults = &view.defaults;
	for overlay in Overlay::ALL {
		let kind = Kind::Overlay(overlay);
		let placed = brush(&map, defaults, kind, tile, false).data;
		let row = placed.row(b"TILE", tile);
		if let Some(k) = overlay.structure() {
			assert_eq!(number(placed.row(b"CLNY", 0), 16), k);
			assert_eq!(layout::short(row, 18), 0);
		} else {
			assert!(overlay.present(row), "{overlay:?}");
		}
		if overlay == Overlay::Camp {
			assert_eq!(layout::short(row, 14), 75);
		}
		if overlay == Overlay::Railroad {
			assert!(Overlay::Road.present(row));
		}
		let erase = if overlay == Overlay::Railroad {
			Kind::Overlay(Overlay::Road)
		} else {
			kind
		};
		let removed = brush(&placed, defaults, erase, tile, true).data;
		assert_eq!(removed.rows(b"TILE"), map.rows(b"TILE"), "{overlay:?}");
		assert_eq!(removed.rows(b"CLNY"), map.rows(b"CLNY"));
		assert_eq!(removed.rows(b"SLOC"), map.rows(b"SLOC"));
	}
	let mut all = map.clone();
	for (i, o) in Overlay::ALL.into_iter().enumerate() {
		all = brush(&all, defaults, Kind::Overlay(o), 49 + i, false).data;
	}
	view.apply(&root, all.clone()).unwrap();
	let dir = tempfile::tempdir().unwrap();
	let file = dir.path().join("Landmarks.biq");
	view.document.save(&file).unwrap();
	let mut other = ScenarioView::load(&root, &file).unwrap();
	assert_eq!(other.document.data().bytes(), all.bytes());
	let cleaned = brush(&all, &view.defaults, Kind::Clear, 59, false);
	assert_eq!(cleaned.losses.summary(), "remove 1 structure");
	assert_eq!(layout::short(cleaned.data.row(b"TILE", 59), 18), -1);
	other.apply(&root, cleaned.data).unwrap();
	other.history(&root, false).unwrap();
	assert_eq!(other.document.data().bytes(), all.bytes());
}

#[test]
#[ignore = "requires Conquests rules"]
fn terrain_transitions_and_loss_review() {
	let root = install();
	let mut view = ScenarioView::fresh(&root, false).unwrap();
	let defaults = &view.defaults;
	let mut map = plain(&view);
	let grid = Grid::from(&map);
	let tile = grid.index(10, 12).unwrap();
	let other = grid.index(22, 4).unwrap();
	let far = map.edit(b"TILE", other);
	put(far, 6, 0x513);
	far.extend([201, 222]);
	far[1] = 7;
	let before = map.clone();
	let owner = Owner { kind: 2, id: 1 };
	for p in [
		Placement::City(0),
		Placement::Unit(UnitSpec::default()),
		Placement::Start,
	] {
		map = objects::place(
			&Catalog {
				data: &map,
				defaults,
			},
			tile,
			owner,
			p,
		)
		.unwrap();
	}
	for kind in [
		Kind::Resource(0),
		Kind::Overlay(Overlay::Irrigation),
		Kind::Fog,
	] {
		map = brush(&map, defaults, kind, tile, false).data;
	}
	let protected = map.bytes();
	let lake = brush(&map, defaults, Kind::Terrain(Tile::COAST), tile, false);
	assert_eq!(
		lake.losses.summary(),
		"remove 1 city, 1 unit, 1 starting location, 1 resource, and 1 map feature"
	);
	assert_eq!(protected, map.bytes());
	assert!(lake.data.rows(b"UNIT").is_empty());
	assert!(lake.data.rows(b"CITY").is_empty());
	assert!(lake.data.rows(b"SLOC").is_empty());
	let row = lake.data.row(b"TILE", tile);
	assert_eq!(number(row, 2), -1);
	assert!(paint::flag(row, FEATURES, Tile::INITIALLY_REVEALED));
	assert_eq!(lake.data.rows(b"CONT").len(), 2);
	assert_eq!(lake.data.row(b"TILE", other), before.row(b"TILE", other));
	let counts = crate::catalog::array(lake.data.row(b"WMAP", 0), 0);
	assert!(counts.iter().all(|n| *n == 0));
	view.apply(&root, map).unwrap();
	view.apply(&root, lake.data.clone()).unwrap();
	view.history(&root, false).unwrap();
	assert_eq!(view.document.data().bytes(), protected);
	view.history(&root, true).unwrap();
	assert_eq!(view.document.data().bytes(), lake.data.bytes());
	let mut styles = before;
	for id in 0..=23 {
		let tile = grid.index(10, 12).unwrap();
		styles = brush(&styles, &view.defaults, Kind::Terrain(id), tile, false).data;
		assert_eq!(
			paint::terrain_id(styles.row(b"TILE", tile)),
			id,
			"terrain {id}"
		);
		view.apply(&root, styles.clone()).unwrap();
	}
}

#[test]
#[ignore = "requires Conquests rules"]
fn tile_form_and_multi_tile_brush() {
	let root = install();
	let view = ScenarioView::fresh(&root, true).unwrap();
	let defaults = &view.defaults;
	let mut data = plain(&view);
	let tile = 33;
	let task = Task::Tile(tile);
	let catalog = Catalog {
		data: &data,
		defaults,
	};
	let mut fields = Topic::Map(task).fields(&data, defaults, 0);
	let Outcome::Document(initial) = task.apply(&root, &catalog, &fields).unwrap() else {
		panic!()
	};
	assert_eq!(initial.bytes(), data.bytes());
	use Key::*;
	for (key, value) in [
		(Feature(Overlay::Railroad), 1),
		(Feature(Overlay::Irrigation), 1),
		(Feature(Overlay::Mine), 1),
		(Resource, 0),
		(Holder, Owner { kind: 2, id: 1 }.key()),
		(Revealed, 1),
		(Edge(1), 1),
		(StartOwner, Owner::FIRST.key()),
		(Feature(Overlay::Victory), 1),
		(Structure, 2),
	] {
		let n = fields
			.iter()
			.position(|f| f.parameter() == Some(key))
			.unwrap();
		fields[n].value = Value::Int(value);
		map::linked(&mut fields, n, &catalog);
	}
	let Outcome::Document(draft) = task.apply(&root, &catalog, &fields).unwrap() else {
		panic!()
	};
	let row = draft.row(b"TILE", tile);
	assert!(Overlay::Railroad.present(row) && Overlay::Road.present(row));
	assert!(Overlay::Mine.present(row) && !Overlay::Irrigation.present(row));
	assert_eq!(paint::territory_owner(row), Owner { kind: 2, id: 1 });
	assert!(Overlay::Start.present(row));
	assert!(Overlay::River.present(row));
	assert!(Overlay::Victory.present(row));
	assert!(paint::flag(row, WORKS, Tile::RADAR));
	assert_eq!(number(row, 2), 0);
	assert_eq!(number(draft.row(b"WMAP", 0), 4), 1);
	assert_eq!(layout::short(row, 18), 0);
	let tiles: Tiles = (20..80).collect();
	let mut stroke = Stroke::new(Brush::new(paint::Kind::Fog));
	stroke.tiles = tiles;
	let edit = paint::apply(&root, &catalog, &stroke).unwrap();
	for (i, tile) in edit.data.rows(b"TILE").iter().enumerate() {
		assert_eq!(
			paint::flag(tile, FEATURES, Tile::INITIALLY_REVEALED),
			stroke.tiles.contains(&i)
		);
	}
	data = edit.data;
	stroke.brush.reverse();
	let back = paint::apply(
		&root,
		&Catalog {
			data: &data,
			defaults,
		},
		&stroke,
	)
	.unwrap();
	assert_eq!(back.data.bytes(), initial.bytes());
	stroke.brush = Brush::new(paint::Kind::Resource(1));
	assert!(
		paint::apply(
			&root,
			&Catalog {
				data: &data,
				defaults
			},
			&stroke
		)
		.is_err()
	);
}

#[test]
#[ignore = "requires Conquests rules"]
fn changing_a_structure_keeps_its_record_and_owners() {
	let root = install();
	let view = ScenarioView::fresh(&root, false).unwrap();
	let mut map = plain(&view);
	for (i, overlay) in [(25, Overlay::Colony), (35, Overlay::Radar)] {
		map = brush(&map, &view.defaults, Kind::Overlay(overlay), i, false).data;
	}
	map.edit(b"CLNY", 0).extend_from_slice(&[21, 88]);
	let before = map.clone();
	let c = Catalog {
		data: &map,
		defaults: &view.defaults,
	};
	let task = Task::Tile(25);
	let mut fields = task.fields(&c);
	let structure = fields
		.iter_mut()
		.find(|f| f.parameter() == Some(Key::Structure))
		.unwrap();
	structure.value = Value::Int(3);
	let Outcome::Document(changed) = task.apply(&root, &c, &fields).unwrap() else {
		panic!()
	};
	assert_eq!(changed.row(b"CLNY", 1), before.row(b"CLNY", 1));
	assert_eq!(changed.row(b"TILE", 35), before.row(b"TILE", 35));
	assert_eq!(layout::short(changed.row(b"TILE", 25), 18), 0);
	assert!(paint::flag(changed.row(b"TILE", 25), WORKS, Tile::OUTPOST));
	let mut expected = before.row(b"CLNY", 0).to_vec();
	put(&mut expected, 16, 3);
	assert_eq!(changed.row(b"CLNY", 0), expected);
}
#[test]
#[ignore = "requires Conquests rules"]
fn paste_a_selection_with_terrain_objects_and_rivers_across_maps() {
	use paint::MapClip;
	let root = install();
	let mut view = ScenarioView::fresh(&root, false).unwrap();
	let defaults = &view.defaults;
	let blank = plain(&view);
	let grid = Grid::from(&blank);
	let at = |x, y| grid.index(x, y).unwrap();
	let a = at(6, 6);
	let b = at(10, 8);
	let mut area = brush(&blank, defaults, Kind::Terrain(15), b, false).data;
	area = brush(
		&area,
		defaults,
		Kind::Overlay(Overlay::River),
		at(7, 7),
		false,
	)
	.data;
	area = brush(&area, defaults, Kind::Overlay(Overlay::Road), a, false).data;
	area = brush(&area, defaults, Kind::Fog, at(8, 8), false).data;
	let resource = paint::resources(
		&Catalog {
			data: &area,
			defaults,
		},
		Tile::GRASSLAND as usize,
	)[0]
	.0;
	area = brush(&area, defaults, Kind::Resource(resource), at(8, 8), false).data;
	for (tile, placement) in [
		(a, Placement::City(0)),
		(
			a,
			Placement::Unit(UnitSpec {
				count: 3,
				..Default::default()
			}),
		),
		(at(8, 8), Placement::Start),
		(at(10, 6), Placement::Structure(1)),
	] {
		area = objects::place(
			&Catalog {
				data: &area,
				defaults,
			},
			tile,
			Owner::FIRST,
			placement,
		)
		.unwrap();
	}
	area.edit(b"UNIT", 1).extend([11, 12, 13]);
	let clip = MapClip::capture(
		&Catalog {
			data: &area,
			defaults,
		},
		paint::rectangle(grid, a, b),
		None,
	);
	let same = clip
		.paste(
			&root,
			&Catalog {
				data: &area,
				defaults,
			},
			a,
		)
		.unwrap();
	assert!(same.losses.summary().is_empty());
	assert_eq!(same.data.bytes(), area.bytes());
	let mut target = brush(
		&blank,
		defaults,
		Kind::Overlay(Overlay::Hut),
		at(0, 12),
		false,
	)
	.data;
	put(target.edit(b"TILE", at(0, 12)), 10, 23456);
	let before = target.clone();
	let catalog = Catalog {
		data: &target,
		defaults,
	};
	assert!(clip.paste(&root, &catalog, at(7, 23)).is_err());
	let paste = clip.paste(&root, &catalog, at(22, 12)).unwrap();
	assert!(paste.losses.summary().contains("terrain tile"));
	assert!(paste.losses.summary().contains("map feature"));
	assert_eq!(target.bytes(), before.bytes());
	target = paste.data;
	assert!(crate::transfer::inherited(&target));
	assert_eq!(target.rows(b"UNIT").len(), 3);
	assert_eq!(target.row(b"UNIT", 1)[121..], [11, 12, 13]);
	assert_eq!(layout::position(b"CITY", target.row(b"CITY", 0)), (22, 12));
	assert_eq!(layout::position(b"CLNY", target.row(b"CLNY", 0)), (2, 12));
	assert_eq!(layout::position(b"SLOC", target.row(b"SLOC", 0)), (0, 14));
	assert_eq!(paint::terrain_id(target.row(b"TILE", at(2, 14))), 15);
	assert_eq!(number(target.row(b"TILE", at(0, 12)), 10), 23456);
	assert_eq!(number(target.row(b"TILE", at(0, 14)), 2), resource);
	assert!(paint::flag(
		target.row(b"TILE", at(0, 14)),
		FEATURES,
		Tile::INITIALLY_REVEALED
	));
	assert!(Overlay::Road.present(target.row(b"TILE", at(22, 12))));
	assert!(!Overlay::Hut.present(target.row(b"TILE", at(0, 12))));
	assert_ne!(target.row(b"TILE", at(23, 13))[0] & 2, 0);
	assert_ne!(target.row(b"TILE", at(0, 12))[0] & 32, 0);
	view.apply(&root, before.clone()).unwrap();
	view.apply(&root, target.clone()).unwrap();
	view.history(&root, false).unwrap();
	assert_eq!(view.document.data().bytes(), before.bytes());
	view.history(&root, true).unwrap();
	let dir = tempfile::tempdir().unwrap();
	let file = dir.path().join("Pasted.biq");
	view.save(&root, &file).unwrap();
	let loaded = ScenarioView::load(&root, &file).unwrap();
	assert_eq!(loaded.document.data().bytes(), target.bytes());
}

#[test]
#[ignore = "requires Conquests rules"]
fn copy_stack_and_cut_capital_keep_links_and_custom_data() {
	use crate::{
		objects::{Object, Target},
		paint::MapClip,
		records, transfer,
	};
	let root = install();
	let view = ScenarioView::fresh(&root, true).unwrap();
	let defaults = &view.defaults;
	let mut map = transfer::resolved(&plain(&view), defaults);
	let placement = Placement::Unit(UnitSpec {
		count: 2,
		prototype: 6,
		..Default::default()
	});
	for item in [Placement::City(0), placement] {
		map = objects::place(
			&Catalog {
				data: &map,
				defaults,
			},
			7,
			Owner::FIRST,
			item,
		)
		.unwrap();
	}
	let mut capital = map.city(CityId(0));
	capital.capital = true;
	capital.set_building(0, true);
	*map.edit(b"CITY", 0) = capital.encode(map.record(CityId(0)));
	let catalog = Catalog {
		data: &map,
		defaults,
	};
	let city = Target::One(Object {
		tag: b"CITY",
		id: 0,
	});
	let clip = MapClip::capture(&catalog, Tiles::new(), Some(city));
	assert!(clip.paste(&root, &catalog, 8).is_err());
	let copy = clip.paste(&root, &catalog, 10).unwrap();
	assert_eq!(copy.losses.summary(), "remove 1 palace from a copied city");
	assert!(copy.data.city(CityId(0)).capital);
	assert!(!copy.data.city(CityId(1)).capital);
	assert!(!copy.data.city(CityId(1)).buildings.contains(&0));
	let cut = objects::delete(&catalog, city).unwrap();
	let moved = clip
		.paste(
			&root,
			&Catalog {
				data: &cut,
				defaults,
			},
			10,
		)
		.unwrap();
	assert!(moved.losses.summary().is_empty());
	assert!(moved.data.city(CityId(0)) == capital);

	let stack = MapClip::capture(&catalog, Tiles::new(), Some(Target::Stack(7)));
	let mut other = map.clone();
	records::delete(&mut other, b"PRTO", 5, Some(4)).unwrap();
	let pasted = stack
		.paste(
			&root,
			&Catalog {
				data: &other,
				defaults,
			},
			9,
		)
		.unwrap()
		.data;
	assert_eq!(pasted.city_count(), 1);
	assert_eq!(pasted.rows(b"UNIT").len(), 4);
	assert_eq!(number(pasted.row(b"UNIT", 3), 44), 5);
	assert_eq!(layout::position(b"UNIT", pasted.row(b"UNIT", 3)), (18, 0));
	records::delete(&mut other, b"PRTO", 5, Some(4)).unwrap();
	assert!(
		stack
			.paste(
				&root,
				&Catalog {
					data: &other,
					defaults
				},
				9
			)
			.is_err()
	);
}

#[test]
#[ignore = "requires Conquests rules"]
fn land_sea_and_air_units_follow_terrain_and_ports() {
	use crate::{
		objects::{Object, Target},
		paint::MapClip,
	};
	let root = install();
	let mut view = ScenarioView::fresh(&root, true).unwrap();
	let defaults = &view.defaults;
	let unit = |prototype| {
		Placement::Unit(UnitSpec {
			prototype,
			..Default::default()
		})
	};
	let (land, port, water) = (7, 17, 47);
	let mut map = brush(
		&plain(&view),
		defaults,
		Kind::Terrain(Tile::COAST),
		water,
		false,
	)
	.data;
	let place = |map: &Biq, tile, item| {
		objects::place(
			&Catalog {
				data: map,
				defaults,
			},
			tile,
			Owner::FIRST,
			item,
		)
	};
	let galley = defaults
		.rows(b"PRTO")
		.iter()
		.position(|r| number(r, 152) == 1)
		.unwrap();
	assert!(place(&map, land, unit(galley)).is_err());
	assert!(place(&map, water, unit(6)).is_err());
	map = place(&map, port, Placement::City(0)).unwrap();
	for (i, prototype) in [
		(port, galley),
		(port, 6),
		(water, galley),
		(water, 41),
		(land, 41),
	] {
		map = place(&map, i, unit(prototype)).unwrap();
	}
	let catalog = Catalog {
		data: &map,
		defaults,
	};
	let city = Target::One(Object {
		tag: b"CITY",
		id: 0,
	});
	let here = |data: &Biq, i| {
		layout::at(data, b"UNIT", i)
			.map(|id| number(data.row(b"UNIT", id), 44) as usize)
			.collect::<Vec<_>>()
	};
	assert!(objects::relocate(&catalog, Target::Stack(water), land).is_err());
	assert!(objects::relocate(&catalog, Target::Stack(port), water).is_err());
	let moved = objects::relocate(&catalog, city, land).unwrap();
	assert_eq!(here(&moved, port), [6]);
	assert_eq!(here(&moved, land), [galley, 41]);
	let clip = MapClip::capture(&catalog, Tiles::new(), Some(city));
	let cut = paint::Edit::delete(&catalog, city).unwrap();
	assert_eq!(cut.losses.summary(), "remove 1 city and 1 unit");
	assert_eq!(here(&cut.data, port), [6]);
	let paste = clip
		.paste(
			&root,
			&Catalog {
				data: &cut.data,
				defaults,
			},
			land,
		)
		.unwrap();
	assert_eq!(here(&paste.data, land), [41, galley]);
	let flooded = brush(&map, defaults, Kind::Terrain(Tile::COAST), port, false);
	assert_eq!(here(&flooded.data, port), [galley]);
	assert_eq!(flooded.losses.summary(), "remove 1 city and 1 unit");
	let dry = brush(&map, defaults, Kind::Terrain(Tile::GRASSLAND), water, false);
	assert_eq!(here(&dry.data, water), [41]);
	assert_eq!(dry.losses.summary(), "remove 1 unit");
	view.apply(&root, map.clone()).unwrap();
	view.apply(&root, cut.data).unwrap();
	view.history(&root, false).unwrap();
	assert_eq!(view.document.data().bytes(), map.bytes());
}

#[test]
#[ignore = "requires Conquests rules"]
fn restrict_terrain_across_objects_resources_and_overlays() {
	use super::setup::change;
	use crate::transfer::{self, Import};
	use Value::*;
	let root = install();
	let mut view = ScenarioView::fresh(&root, true).unwrap();
	let defaults = &view.defaults;
	let mut map = transfer::resolved(&plain(&view), defaults);
	let ship = Placement::Unit(UnitSpec {
		prototype: 29,
		..UnitSpec::default()
	});
	let settler = Placement::Unit(UnitSpec::default());
	let rome = Owner { kind: 2, id: 1 };
	for (tile, action) in [
		(98, Placement::City(0)),
		(98, ship),
		(98, settler),
		(80, Placement::Structure(1)),
		(81, Placement::Structure(2)),
		(9, Placement::Start),
	] {
		map = objects::place(
			&Catalog {
				data: &map,
				defaults,
			},
			tile,
			rome,
			action,
		)
		.unwrap();
	}
	for (tile, kind) in [
		(87, Kind::Resource(0)),
		(87, Kind::Overlay(Overlay::Railroad)),
		(87, Kind::Overlay(Overlay::Irrigation)),
		(88, Kind::Overlay(Overlay::Mine)),
		(89, Kind::Overlay(Overlay::Ruins)),
		(90, Kind::Overlay(Overlay::Road)),
		(90, Kind::Overlay(Overlay::Barricade)),
		(91, Kind::Overlay(Overlay::Fortress)),
		(92, Kind::Overlay(Overlay::Pollution)),
		(93, Kind::Resource(20)),
	] {
		map = brush(&map, defaults, kind, tile, false).data;
	}
	let before = map.bytes();
	let mut draft = map.clone();
	let topic = Topic::Rule(b"TERR");
	let grass = Tile::GRASSLAND as usize;
	change(
		&mut draft,
		defaults,
		topic,
		grass,
		&[
			("Cities", Int(0)),
			("Airfields", Int(0)),
			("Forts", Int(0)),
			("Possible resources", List(vec![20])),
			("Mining · shields", Int(0)),
			("Irrigation · food", Int(0)),
			("Road · commerce", Int(0)),
		],
	)
	.unwrap();
	let review = paint::apply_terrain_rules(&map, &mut draft, grass).unwrap();
	for name in [
		"Rome at (4, 8)",
		"Galley at (4, 8)",
		"Airfield",
		"Road × 2",
		"Railroad",
		"Mine",
		"Fortress",
		"Barricade",
		"Horses",
		"Ruins",
		"Irrigation",
	] {
		assert!(review.contains(name), "{name} missing from {review}");
	}
	assert_eq!(map.bytes(), before);
	assert_eq!(draft.rows(b"UNIT"), &map.rows(b"UNIT")[1..]);
	assert_eq!(draft.rows(b"CLNY"), &map.rows(b"CLNY")[1..]);
	assert!(draft.rows(b"CITY").is_empty());
	assert_eq!(draft.rows(b"SLOC"), map.rows(b"SLOC"));
	assert_eq!(layout::short(draft.row(b"TILE", 81), 18), 0);
	for i in 87..=91 {
		let row = draft.row(b"TILE", i);
		assert_eq!(number(row, 2), -1);
		assert_eq!(number(row, 25), 0);
		assert_eq!(number(row, WORKS), 0);
	}
	for i in [92, 93] {
		assert_eq!(draft.row(b"TILE", i), map.row(b"TILE", i));
	}
	let counts = crate::catalog::array(draft.row(b"WMAP", 0), 0);
	assert_eq!((counts[0], counts[20]), (0, 1));
	for tags in [&[b"TERR"][..], &[b"TERR", b"CITY", b"UNIT", b"CLNY"]] {
		let partial = Import {
			source: &draft,
			selected: tags,
			positions: false,
		};
		assert!(partial.apply(&map, defaults).is_err());
	}
	let combined = Import {
		source: &draft,
		selected: &[b"TERR", b"WMAP", b"CITY", b"UNIT", b"CLNY", b"SLOC"],
		positions: false,
	};
	assert_eq!(
		combined.apply(&map, defaults).unwrap().bytes(),
		draft.bytes()
	);
	view.apply(&root, map).unwrap();
	view.apply(&root, draft.clone()).unwrap();
	assert!(view.world.as_ref().unwrap().cities.is_empty());
	view.history(&root, false).unwrap();
	assert_eq!(view.document.data().bytes(), before);
	view.history(&root, true).unwrap();
	let dir = tempfile::tempdir().unwrap();
	let path = dir.path().join("Restricted.biq");
	view.save(&root, &path).unwrap();
	assert_eq!(
		ScenarioView::load(&root, &path)
			.unwrap()
			.document
			.data()
			.bytes(),
		draft.bytes()
	);
}

#[test]
#[ignore = "requires Conquests rules"]
fn join_and_erase_river_points_and_copy_their_markers() {
	let root = install();
	let mut view = ScenarioView::fresh(&root, true).unwrap();
	let map = plain(&view);
	let grid = Grid::from(&map);
	let at = |x, y| grid.index(x, y).unwrap();
	let point = |data: &Biq, x, y, side, erase| {
		let mut stroke = Stroke::new(Brush::new(Kind::Overlay(Overlay::River)));
		stroke.brush.erase = erase;
		stroke.add(
			grid,
			Hit {
				tile: at(x, y),
				side,
			},
		);
		assert!(stroke.edges.is_empty());
		paint::apply(
			&root,
			&Catalog {
				data,
				defaults: &view.defaults,
			},
			&stroke,
		)
		.unwrap()
		.data
	};
	let markers = [(6, 4, 8), (5, 5, 4), (7, 5, 2), (6, 6, 1)];
	let start = point(&map, 6, 6, 0, false);
	for (x, y, mask) in markers {
		let row = start.row(b"TILE", at(x, y));
		assert_eq!(row[40] & 15, mask);
		assert_eq!(row[0], 0);
		assert!(Overlay::River.present(row));
	}
	let cleared = brush(&start, &view.defaults, Kind::Clear, at(6, 4), false).data;
	assert_eq!(cleared.bytes(), map.bytes());
	let single = point(&start, 6, 6, 2, false);
	let other = point(&single, 10, 6, 6, false);
	let joined = point(&other, 8, 6, 0, false);
	for (x, y, mask) in [
		(8, 4, 16),
		(7, 5, 56),
		(9, 5, 32),
		(8, 6, 131),
		(7, 7, 1),
		(6, 6, 2),
	] {
		assert_eq!(joined.row(b"TILE", at(x, y))[0], mask);
	}
	for (x, y, mask) in markers {
		assert_eq!(joined.row(b"TILE", at(x, y))[40] & 15, mask);
	}
	let split = point(&joined, 6, 6, 2, true);
	assert_eq!(split.row(b"TILE", at(8, 6))[0], 2);
	for (x, y, _) in markers {
		assert_eq!(split.row(b"TILE", at(x, y))[40] & 15, 0);
	}
	let gone = point(&split, 8, 6, 2, true);
	assert_eq!(gone.bytes(), map.bytes());
	let clip = paint::MapClip::capture(
		&Catalog {
			data: &joined,
			defaults: &view.defaults,
		},
		paint::rectangle(grid, at(4, 4), at(10, 8)),
		None,
	);
	let pasted = clip
		.paste(
			&root,
			&Catalog {
				data: &map,
				defaults: &view.defaults,
			},
			at(10, 10),
		)
		.unwrap()
		.data;
	for (x, y, mask) in markers {
		assert_eq!(pasted.row(b"TILE", at(x + 6, y + 6))[40] & 15, mask);
	}
	let wrapped = point(&map, 0, 6, 6, false);
	assert_eq!(wrapped.row(b"TILE", at(22, 6))[40] & 15, 4);
	assert_eq!(point(&wrapped, 22, 6, 2, true).bytes(), map.bytes());
	view.apply(&root, pasted.clone()).unwrap();
	let dir = tempfile::tempdir().unwrap();
	let file = dir.path().join("Rivers.biq");
	view.save(&root, &file).unwrap();
	assert_eq!(
		ScenarioView::load(&root, &file)
			.unwrap()
			.document
			.data()
			.bytes(),
		pasted.bytes()
	);
}

#[test]
#[ignore = "requires Conquests rules"]
fn remove_overlays_separately_and_retain_safe_brush_choices() {
	use crate::ui::tools::{Mode, Tools};
	let root = install();
	let view = ScenarioView::fresh(&root, true).unwrap();
	let defaults = &view.defaults;
	let tile = 77;
	let mut map = plain(&view);
	let resource = paint::resources(
		&Catalog {
			data: &map,
			defaults,
		},
		Tile::GRASSLAND as usize,
	)[0]
	.0;
	for kind in [Kind::Resource(resource), Kind::Fog, Kind::Ownership] {
		map = brush(&map, defaults, kind, tile, false).data;
	}
	map = objects::place(
		&Catalog {
			data: &map,
			defaults,
		},
		tile,
		Owner::FIRST,
		Placement::Unit(UnitSpec::default()),
	)
	.unwrap();
	let mut all = map.clone();
	for overlay in [
		Overlay::Mine,
		Overlay::Railroad,
		Overlay::River,
		Overlay::Airfield,
		Overlay::Victory,
		Overlay::Start,
	] {
		all = brush(&all, defaults, Kind::Overlay(overlay), tile, false).data;
	}
	let catalog = Catalog {
		data: &all,
		defaults,
	};
	let rail = paint::remove_overlays(&catalog, tile, Some(Overlay::Railroad)).unwrap();
	assert!(!Overlay::Railroad.present(rail.row(b"TILE", tile)));
	assert!(Overlay::Road.present(rail.row(b"TILE", tile)));
	let road = paint::remove_overlays(&catalog, tile, Some(Overlay::Road)).unwrap();
	assert!(!Overlay::Road.present(road.row(b"TILE", tile)));
	assert!(!Overlay::Railroad.present(road.row(b"TILE", tile)));
	assert!(Overlay::Mine.present(road.row(b"TILE", tile)));
	let stripped = paint::remove_overlays(&catalog, tile, None).unwrap();
	for tag in [b"UNIT", b"SLOC", b"CLNY", b"TILE"] {
		assert_eq!(stripped.rows(tag), map.rows(tag));
	}
	let mut tools = Tools::default();
	let mode = Mode::Paint(Brush::new(Kind::Resource(resource)));
	tools.mode = mode;
	tools.owner = Owner::FIRST;
	tools.reconcile(&map, &catalog);
	assert_eq!(tools.mode, mode);
	assert_eq!(tools.owner, Owner::FIRST);
	let mut reordered = crate::transfer::resolved(&all, defaults);
	reordered.rows_mut(b"GOOD").swap(1, 2);
	tools.reconcile(
		&all,
		&Catalog {
			data: &reordered,
			defaults,
		},
	);
	assert_eq!(tools.mode, Mode::Select);
	assert_eq!(tools.owner, Owner::FIRST);
}

#[test]
#[ignore = "requires Conquests rules"]
fn paste_forest_ground_and_preview_named_landmarks() {
	let root = install();
	let mut view = ScenarioView::fresh(&root, true).unwrap();
	let defaults = &view.defaults;
	let mut map = crate::transfer::resolved(&plain(&view), defaults);
	let grid = Grid::from(&map);
	let a = grid.index(6, 6).unwrap();
	let b = grid.index(10, 6).unwrap();
	super::setup::change(
		&mut map,
		defaults,
		Topic::Rule(b"TERR"),
		Tile::FOREST as usize,
		&[("Landmark name", Value::Text("Black Forest".into()))],
	)
	.unwrap();
	for (tile, id) in [(a, Tile::PLAINS), (a, 22), (b, 22)] {
		map = brush(&map, defaults, Kind::Terrain(id), tile, false).data;
	}
	let catalog = Catalog {
		data: &map,
		defaults,
	};
	assert!(
		map::terrain_choices(&catalog)
			.iter()
			.any(|(id, name)| *id == 22 && name.starts_with("Black Forest"))
	);
	assert_eq!(map.row(b"TILE", a)[34], 0x71);
	assert_eq!(map.row(b"TILE", b)[34], 0x72);
	let copy = paint::MapClip::capture(&catalog, Tiles::from([a]), None);
	let pasted = copy.paste(&root, &catalog, b).unwrap();
	assert!(pasted.losses.summary().contains("terrain tile"));
	assert_eq!(pasted.data.row(b"TILE", b)[34], 0x71);
	let expected = brush(&map, defaults, Kind::Terrain(Tile::PLAINS), b, false).data;
	let expected = brush(&expected, defaults, Kind::Terrain(22), b, false).data;
	assert_eq!(pasted.data.rows(b"TILE"), expected.rows(b"TILE"));
	view.apply(&root, map).unwrap();
	view.apply(&root, pasted.data).unwrap();
	let cell = &view.world.as_ref().unwrap().cells[b];
	assert_eq!(cell.name, "Black Forest");
	assert!(cell.items.iter().any(|s| s.contains("Plains")));
	view.history(&root, false).unwrap();
	assert!(
		view.world.as_ref().unwrap().cells[b]
			.items
			.iter()
			.any(|s| s.contains("Grassland"))
	);
}

#[test]
#[ignore = "requires Conquests rules"]
fn keep_active_owner_across_unrelated_rule_edits() {
	use crate::ui::tools::{Mode, Tools};
	let root = install();
	let view = ScenarioView::fresh(&root, true).unwrap();
	let defaults = &view.defaults;
	let map = plain(&view);
	let mut data = crate::transfer::resolved(&map, defaults);
	let mut tools = Tools::default();
	let egypt = Owner { kind: 2, id: 2 };
	tools.owner = egypt;
	tools.mode = Mode::Place(Placement::City(0));
	tools.region.extend([14, 15, 16]);
	tools.anchor = Some(14);
	crate::records::duplicate(&mut data, b"PRTO", 6, "Shore Guard", false).unwrap();
	tools.reconcile(
		&map,
		&Catalog {
			data: &data,
			defaults,
		},
	);
	assert_eq!(tools.owner, egypt);
	assert_eq!(tools.mode, Mode::Place(Placement::City(0)));
	assert_eq!(tools.region.len(), 3);
	let before = data.clone();
	crate::records::delete(&mut data, b"RACE", 1, Some(3)).unwrap();
	let cat = Catalog {
		data: &data,
		defaults,
	};
	tools.reconcile(&before, &cat);
	assert_eq!(tools.owner, Owner::ANY);
	assert_eq!(tools.mode, Mode::Select);
	tools.mode = Mode::Paint(Brush::new(Kind::Ownership));
	let tribe = Owner { kind: 1, id: 0 };
	tools.set_owner(&cat, tribe);
	assert_eq!(tools.mode, Mode::Select);
	let mut camp = Brush::new(Kind::Overlay(Overlay::Camp));
	tools.mode = Mode::Paint(camp);
	tools.set_owner(&cat, tribe);
	camp.owner = tribe;
	assert_eq!(tools.mode, Mode::Paint(camp));
	tools.set_owner(&cat, Owner::FIRST);
	assert_eq!(tools.mode, Mode::Select);
	tools.mode = Mode::Place(Placement::Unit(UnitSpec::default()));
	let before = data.clone();
	crate::scenario::resize_players(&mut data, defaults, 4, true).unwrap();
	super::setup::change(
		&mut data,
		defaults,
		Topic::Players,
		0,
		&[("Civilization", Value::Int(1))],
	)
	.unwrap();
	tools.reconcile(
		&before,
		&Catalog {
			data: &data,
			defaults,
		},
	);
	assert_eq!(tools.owner, Owner::FIRST);
	assert_eq!(
		tools.mode,
		Mode::Place(Placement::Unit(UnitSpec::default()))
	);
}
