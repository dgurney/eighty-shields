use super::*;
use crate::{
	biq::{Biq, number, put},
	catalog::{Catalog, after},
	forms::{Topic, map::Task},
	generation::{self, Distribution, Setup},
	layout::{self, FEATURES, Grid, WORKS},
};
use civ3_game::map::Tile;

fn map_hash(data: &Biq) -> u64 {
	use civ3_base::hash::{FNV_BASIS, fnv1a64};
	[b"WCHR", b"WMAP", b"TILE", b"CONT", b"SLOC"]
		.into_iter()
		.flat_map(|tag| data.rows(tag))
		.fold(FNV_BASIS, |hash, row| fnv1a64(row, hash))
}

#[test]
#[ignore = "requires Conquests rules"]
fn generated_maps_match_conquests_editor() {
	let root = install();
	let view = ScenarioView::fresh(&root, false).unwrap();
	let data = view.document.data();
	let catalog = Catalog {
		data,
		defaults: &view.defaults,
	};
	// Hash the map records saved by Civ3ConquestsEdit. The rest of the
	// document includes unused header bytes that vary between sessions.
	let temperate = [1; 6];
	for (seed, size, wrap, settings, expected) in [
		(1, 0, 5, temperate, 0x1a812874763c171a),
		(101, 0, 5, temperate, 0x05999df7500feeb2),
		(12345, 0, 5, temperate, 0x051ca4ab6a3bc21f),
		(11, 2, 5, temperate, 0x106ff0c26e62f106),
		(12345, 2, 5, temperate, 0x53e4ecb0b18aace2),
		(541, 0, 5, [1, 1, 0, 1, 1, 1], 0x2613bcaeb1ba5d13),
		(21, 0, 5, [1, 1, 2, 1, 1, 1], 0x1dc6c4f2aac806ae),
		(1700, 2, 0, [3, 4, 3, 3, 3, 3], 0xdd50c529ec821730),
		(175, 0, 1, [2, 0, 2, 2, 2, 2], 0x264dbc2fe0ef480b),
		(552713, 3, 7, [1, -1, 1, 2, 2, 0], 0x99b24e968eacc051),
		(791, 1, 5, [0, 3, 0, 0, 0, 0], 0x299efacc198912fc),
		(842614, 0, 6, [1, 2, 0, 1, 2, 2], 0x11b15f0696565ec5),
		(8874567, 4, 5, [2, 3, 2, 1, 2, 2], 0xc1b2d5b721ef60fc),
	] {
		let [width, height, distance, players] =
			crate::forms::map::preset(&catalog, size).map(|(_, v)| v);
		let [climate, barbarians, land, water, temperature, age] = settings;
		let setup = Setup {
			size,
			grid: Grid {
				width,
				height,
				wrap,
			},
			distance,
			players,
			seed,
			climate,
			barbarians,
			land,
			water,
			temperature,
			age,
			scatter_grass: false,
		};
		let map = setup.create(&root, data, None).unwrap();
		assert_eq!(map_hash(&map), expected, "size {size}, seed {seed}");
	}
}

pub(super) fn tiny(view: &ScenarioView) -> Setup {
	Setup {
		grid: Grid {
			width: 50,
			height: 40,
			wrap: 5,
		},
		size: 0,
		players: 4,
		distance: 11,
		seed: 12345,
		..Setup::from(&Catalog {
			data: view.document.data(),
			defaults: &view.defaults,
		})
	}
}

#[test]
#[ignore = "requires Conquests rules"]
fn random_resources_follow_the_map() {
	use crate::{
		forms::{
			Value,
			map::{Key, Outcome},
		},
		records, roster, scenario,
		transfer::{Change, Import},
	};
	let root = install();
	let mut view = ScenarioView::fresh(&root, true).unwrap();
	let mut map = tiny(&view)
		.create(&root, view.document.data(), None)
		.unwrap();
	map.remove_section(b"GAME");
	let toggle = |data: &Biq, defaults: &Biq, enabled: bool| {
		let catalog = Catalog { data, defaults };
		let mut fields = Task::Configure.fields(&catalog);
		let checkbox = fields
			.iter_mut()
			.find(|f| f.parameter() == Some(Key::RandomizeResources))
			.unwrap();
		assert_eq!(checkbox.value.int(), i32::from(!enabled));
		checkbox.value = Value::Int(i32::from(enabled));
		let Outcome::Document(next) = Task::Configure.apply(&root, &catalog, &fields).unwrap()
		else {
			unreachable!()
		};
		next
	};
	let randomized = toggle(&map, &view.defaults, true);
	assert!(randomized.extended_format());
	assert!(!randomized.has(b"GAME"));
	assert_eq!(randomized.rows(b"TILE"), map.rows(b"TILE"));
	view.apply(&root, randomized.clone()).unwrap();
	let dir = tempfile::tempdir().unwrap();
	let path = dir.path().join("Random.biq");
	view.save(&root, &path).unwrap();
	let saved = ScenarioView::load(&root, &path).unwrap();
	assert_eq!(saved.version, "13.02");
	assert_eq!(
		toggle(saved.document.data(), &saved.defaults, false).bytes(),
		map.bytes()
	);

	let import = |source, target| {
		Import {
			source,
			selected: &[b"WMAP"],
			positions: false,
		}
		.apply(target, &view.defaults)
		.unwrap()
	};
	let imported = import(&randomized, &map);
	assert!(scenario::randomize_resources(&imported));
	assert!(!import(&map, &imported).extended_format());
	assert!(
		!Change::RemoveMap
			.apply(&imported, &view.defaults)
			.unwrap()
			.extended_format()
	);

	let mut combined = Change::ExpandRoster
		.apply(&randomized, &view.defaults)
		.unwrap();
	records::duplicate(&mut combined, b"WSIZ", 4, "Extra", false).unwrap();
	assert!(scenario::randomize_resources(&combined));
	roster::validate(&combined).unwrap();
	view.apply(&root, combined.clone()).unwrap();
	assert_eq!(view.version, "13.02");
	scenario::set_randomize_resources(&mut combined, false);
	assert_eq!(number(combined.row(b"VER#", 0), 12), 0);
	roster::use_standard_roster(&mut combined).unwrap();
	assert_eq!(number(combined.row(b"VER#", 0), 12), 1);
}

#[test]
#[ignore = "requires Conquests rules"]
fn generated_map_and_blank_terrain() {
	let root = install();
	let mut view = ScenarioView::fresh(&root, false).unwrap();
	let setup = tiny(&view);
	let original = view.document.data().clone();
	let generated = setup.create(&root, &original, None).unwrap();
	assert_eq!(map_hash(&generated), 0x8f15212e422e401a);
	assert_eq!(generated.rows(b"TILE").len(), 1000);
	assert_eq!(generated.rows(b"SLOC").len(), 4);
	assert_eq!(generated.rows(b"GAME"), original.rows(b"GAME"));
	assert!(!generated.has(b"RULE"));
	assert_eq!(
		setup.create(&root, &original, None).unwrap().bytes(),
		generated.bytes()
	);
	view.apply(&root, generated.clone()).unwrap();
	let w = view.world.as_ref().unwrap();
	assert_eq!((w.width, w.height), (50, 40));
	let blank = setup
		.create(&root, &generated, Some(Tile::GRASSLAND))
		.unwrap();
	assert!(blank.rows(b"TILE").iter().all(|t| t[34] == 0x22));
	assert_eq!(blank.rows(b"CONT").len(), 1);
	assert!(blank.rows(b"SLOC").is_empty());
	assert_eq!(blank.rows(b"GAME"), original.rows(b"GAME"));
	view.apply(&root, blank).unwrap();
	view.history(&root, false).unwrap();
	assert_eq!(view.document.data().bytes(), generated.bytes());
	view.history(&root, false).unwrap();
	assert!(view.world.is_none());
	view.history(&root, true).unwrap();
	assert_eq!(view.document.data().bytes(), generated.bytes());
}

#[test]
#[ignore = "requires Conquests rules"]
fn distribution_only_changes_the_selected_feature() {
	let root = install();
	let mut view = ScenarioView::fresh(&root, true).unwrap();
	let mut map = tiny(&view)
		.create(&root, view.document.data(), None)
		.unwrap();
	let tile = map.edit(b"TILE", 0);
	tile[1] = 34;
	put(tile, 10, 87);
	tile.push(0x71);
	for (what, offset, mask) in [
		(Distribution::Resources, 2, u32::MAX),
		(Distribution::Huts, WORKS, Tile::GOODY_HUT),
		(Distribution::Grass, FEATURES, Tile::BONUS_SHIELD),
		(Distribution::Starts, FEATURES, Tile::START_LOCATION),
	] {
		let changed = generation::redistribute(&root, &map, what, 2468, 5).unwrap();
		assert_ne!(map.rows(b"TILE"), changed.rows(b"TILE"), "{what:?}");
		let mut control: Biq = changed.clone();
		let row_data = changed.row(b"WMAP", 0);
		let t = after(row_data, 0, 4);
		assert_eq!(number(row_data, t + 156), 12345);
		if what == Distribution::Resources {
			let mut recount = changed.clone();
			layout::count_resources(&mut recount, view.defaults.rows(b"GOOD").len()).unwrap();
			assert_eq!(recount.rows(b"WMAP"), changed.rows(b"WMAP"));
			control.copy_section(&map, b"WMAP");
		}
		if what == Distribution::Starts {
			assert_eq!(changed.rows(b"SLOC").len(), 5);
			for row in changed.rows(b"SLOC") {
				let (x, y) = layout::position(b"SLOC", row);
				let i = Grid::from(&changed).index(x, y).unwrap();
				assert_ne!(number(changed.row(b"TILE", i), FEATURES) as u32 & mask, 0);
			}
			control.copy_section(&map, b"SLOC");
			control.copy_section(&map, b"WMAP");
		}
		for (i, before) in map.rows(b"TILE").iter().enumerate() {
			let edit = control.edit(b"TILE", i);
			let restored =
				(number(edit, offset) as u32 & !mask) | (number(before, offset) as u32 & mask);
			put(edit, offset, restored as i32);
		}
		assert_eq!(control.bytes(), map.bytes());
		view.apply(&root, changed).unwrap();
	}
}

#[test]
#[ignore = "requires Conquests rules and the tutorial map"]
fn typed_map_boundaries_and_dimensions_follow_spinner_steps() {
	let root = install();
	let view = ScenarioView::load(
		&root,
		&root.join("Conquests/Conquests/Intro3 New Alliances.biq"),
	)
	.unwrap();
	let dimensions = [("Width", 17), ("Height", 17)];
	for (topic, limits) in [
		(Topic::Map(Task::Generate), dimensions.as_slice()),
		(Topic::Map(Task::Blank), &dimensions),
		(Topic::Rule(b"WSIZ"), &dimensions),
		(
			Topic::Map(Task::Crop),
			&[
				("First column (X)", 1),
				("End column", 17),
				("First row (Y)", 1),
				("End row", 17),
			],
		),
	] {
		let mut fields = topic.fields(view.document.data(), &view.defaults, 0);
		for &(label, odd) in limits {
			let field = fields.iter_mut().find(|f| f.label == label).unwrap();
			let input = odd.to_string();
			assert!(
				field
					.read_input(&input)
					.unwrap_err()
					.to_string()
					.contains("even")
			);
			for direction in [-1, 1] {
				let even = field.step(&input, direction).unwrap();
				assert_eq!(even, odd + direction);
				field.read_input(&even.to_string()).unwrap();
			}
		}
	}
}

#[test]
#[ignore = "requires Conquests rules and the tutorial map"]
fn crop_translates_objects_and_repairs_indices() {
	let root = install();
	let mut view = ScenarioView::load(
		&root,
		&root.join("Conquests/Conquests/Intro3 New Alliances.biq"),
	)
	.unwrap();
	let data = view.document.data();
	let before = Grid::from(data);
	let goods = Catalog {
		data,
		defaults: &view.defaults,
	}
	.source(b"GOOD")
	.rows(b"GOOD")
	.len();
	let (x, y) = layout::position(b"CITY", data.row(b"CITY", 0));
	let left = ((x - 12).max(0) & !1).min(before.width - 24);
	let top = ((y - 12).max(0) & !1).min(before.height - 24);
	let mut result =
		generation::crop(&root, data, goods, [left, top, left + 24, top + 24]).unwrap();
	assert_eq!(result.rows(b"TILE").len(), 288);
	assert_eq!(result.rows(b"GAME"), data.rows(b"GAME"));
	assert_eq!(result.rows(b"LEAD"), data.rows(b"LEAD"));
	let grid = Grid::from(&result);
	for tag in layout::OBJECTS {
		let mut expected = data.rows(tag).iter().filter_map(|row| {
			let (x, y) = layout::position(tag, row);
			grid.index(x - left, y - top).map(|_| (x - left, y - top))
		});
		for (rows, row) in result.rows(tag).iter().enumerate() {
			let (x, y) = layout::position(tag, row);
			assert_eq!(expected.next(), Some((x, y)));
			if matches!(tag, b"CITY" | b"CLNY") {
				let tile = result.row(b"TILE", grid.index(x, y).unwrap());
				assert_eq!(
					layout::short(tile, if tag == b"CITY" { 16 } else { 18 }),
					rows as i16
				);
			}
		}
		assert_eq!(expected.next(), None);
	}
	assert!(generation::crop(&root, data, goods, [1, 2, 35, 34]).is_err());
	let mut setup = Setup::from(&Catalog {
		data: &result,
		defaults: &view.defaults,
	});
	setup.grid.wrap = 3;
	setup.barbarians = 0;
	result = generation::configure(&root, &result, setup).unwrap();
	assert_eq!(Grid::from(&result).wrap, 3);
	assert_eq!(
		result
			.rows(b"CONT")
			.iter()
			.map(|r| number(r, 4))
			.sum::<i32>(),
		288
	);
	view.apply(&root, result).unwrap();
	let dir = tempfile::tempdir().unwrap();
	let path = dir.path().join("Cropped.biq");
	fs::write(&path, view.document.data().bytes()).unwrap();
	assert_eq!(
		ScenarioView::load(&root, &path)
			.unwrap()
			.world
			.unwrap()
			.cells
			.len(),
		288
	);
	view.history(&root, false).unwrap();
	assert_eq!(Grid::from(view.document.data()), before);
}

#[test]
#[ignore = "requires Conquests rules"]
fn generated_size_and_wrap_boundaries() {
	let root = install();
	let view = ScenarioView::fresh(&root, false).unwrap();
	let data = view.document.data();
	let mut s = tiny(&view);
	for (width, height, wrap, land, seed) in [
		(16, 16, 0, 2, 731),
		(54, 74, 2, 0, 0),
		(362, 362, 3, 3, 1205),
	] {
		s.grid = Grid {
			width,
			height,
			wrap,
		};
		s.land = land;
		s.seed = seed;
		let map = s.create(&root, data, None).unwrap();
		assert_eq!(Grid::from(&map), s.grid);
		assert_eq!(map.rows(b"TILE").len(), (width * height / 2) as usize);
		assert_eq!(
			map.rows(b"CONT").iter().map(|r| number(r, 4)).sum::<i32>(),
			width * height / 2
		);
	}
	s.grid.width = 364;
	assert!(s.create(&root, data, None).is_err());
	s.grid.width = 301;
	assert!(s.create(&root, data, None).is_err());
	s.grid = Grid {
		width: 60,
		height: 60,
		wrap: 5,
	};
	let ocean = s.create(&root, data, Some(Tile::OCEAN)).unwrap();
	assert!(generation::redistribute(&root, &ocean, Distribution::Starts, 2, 4).is_err());
	s.scatter_grass = true;
	let grass = s.create(&root, data, Some(Tile::GRASSLAND)).unwrap();
	assert!(
		grass
			.rows(b"TILE")
			.iter()
			.any(|r| number(r, FEATURES) as u32 & Tile::BONUS_SHIELD != 0)
	);
}
