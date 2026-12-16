use super::setup::change;
use super::*;
use crate::{
	biq::{Biq, number, put},
	catalog::Catalog,
	forms::{Topic, Value::*},
	generation::Setup,
	layout::{self, FEATURES, Grid, WORKS},
	objects::{self, Object, Placement, Target, UnitSpec},
	transfer::{self, Import},
};
use civ3_game::map::Tile;

pub(super) fn plain(view: &ScenarioView) -> Biq {
	Setup {
		grid: Grid {
			width: 24,
			height: 24,
			wrap: 1,
		},
		players: 4,
		size: 0,
		seed: 825,
		..Setup::from(&view.catalog())
	}
	.create(&install(), view.document.data(), Some(Tile::GRASSLAND))
	.unwrap()
}

fn catalog<'a>(data: &'a Biq, view: &'a ScenarioView) -> Catalog<'a> {
	Catalog {
		data,
		defaults: &view.defaults,
	}
}

const ROME: Owner = Owner { kind: 2, id: 1 };
const FIRST: Owner = Owner::FIRST;
const CITY: Target = Target::One(Object {
	tag: b"CITY",
	id: 0,
});

#[test]
#[ignore = "requires Conquests rules"]
fn local_placement_choices_follow_terrain_and_occupants() {
	let view = ScenarioView::fresh(&install(), true).unwrap();
	let mut data = plain(&view);
	let tile = 131;
	let pick = |map: &Biq| objects::structure_choices(&catalog(map, &view), Some(tile));
	assert_eq!(pick(&data).len(), 4);
	put(data.edit(b"TILE", tile), WORKS, Tile::FORTRESS as i32);
	assert_eq!(pick(&data), [(0, "Colony".to_string())]);
	put(data.edit(b"TILE", tile), WORKS, Tile::GOODY_HUT as i32);
	assert!(pick(&data).is_empty());
	assert!(objects::check_city_site(&catalog(&data, &view), tile).is_err());
	assert!(objects::check_start_site(&data, tile).is_err());
	put(data.edit(b"TILE", tile), WORKS, 0);
	data.copy_section(&view.defaults, b"TERR");
	let grass = data.edit(b"TERR", Tile::GRASSLAND as usize);
	let start = crate::catalog::names(b"TERR", grass).0;
	grass[start + 105] = 0;
	let choices = pick(&data);
	assert_eq!(choices.len(), 3);
	let cat = catalog(&data, &view);
	let task = crate::forms::map::Task::Place(Placement::Structure(0), ROME, Some(tile));
	let fields = task.fields(&cat);
	assert_eq!(fields[0].value.int(), 1);
	let crate::forms::map::Outcome::Document(next) = task.apply(&install(), &cat, &fields).unwrap()
	else {
		panic!()
	};
	assert_eq!(number(next.row(b"CLNY", 0), 16), 1);
	assert!(pick(&next).is_empty());
	assert!(objects::check_city_site(&catalog(&next, &view), tile).is_err());
	assert_eq!(objects::structure_choices(&cat, None).len(), 4);
}

#[test]
#[ignore = "requires Conquests rules"]
fn place_move_and_remove_map_objects() {
	let root = install();
	let mut view = ScenarioView::fresh(&root, false).unwrap();
	let mut data = plain(&view);
	let grid = Grid::from(&data);
	let at = |x, y| grid.index(x, y).unwrap();
	let a = at(0, 6);
	let b = at(14, 12);
	let c = at(8, 4);
	put(data.edit(b"TILE", c), 10, 0x4050);
	let before = data.clone();
	data = objects::place(&catalog(&data, &view), a, ROME, Placement::City(1)).unwrap();
	assert_eq!(data.city(CityId(0)).size, 7);
	assert_eq!(data.name(CityId(0)).text(), "Rome");
	assert_eq!(data.row(b"TILE", at(22, 6))[1], 34);
	assert!(objects::place(&catalog(&data, &view), at(22, 6), FIRST, Placement::City(0)).is_err());
	data = objects::place(&catalog(&data, &view), b, FIRST, Placement::City(2)).unwrap();
	assert_eq!(data.city(CityId(1)).size, 13);
	assert!(data.name(CityId(1)).automatic());
	assert_eq!(layout::short(data.row(b"TILE", b), 16), 1);
	assert!(objects::relocate(&catalog(&data, &view), CITY, b).is_err());
	data = objects::relocate(&catalog(&data, &view), CITY, at(2, 6)).unwrap();
	data = objects::relocate(&catalog(&data, &view), CITY, c).unwrap();
	assert_eq!(layout::short(data.row(b"TILE", a), 16), -1);
	assert_eq!(data.row(b"TILE", a)[1], 0);
	assert_eq!(data.row(b"TILE", c)[1], 34);
	assert_eq!(number(data.row(b"TILE", c), 10), 0x4050);
	data = objects::reassign(&catalog(&data, &view), CITY, FIRST).unwrap();
	assert_eq!(data.row(b"TILE", c)[1], 1);
	let start = Target::One(Object {
		tag: b"SLOC",
		id: 0,
	});
	data = objects::place(&catalog(&data, &view), a, Owner::ANY, Placement::Start).unwrap();
	assert!(objects::place(&catalog(&data, &view), a, FIRST, Placement::Start).is_err());
	data = objects::reassign(&catalog(&data, &view), start, ROME).unwrap();
	data = objects::relocate(&catalog(&data, &view), start, b).unwrap();
	assert_eq!(
		number(data.row(b"TILE", a), FEATURES) as u32 & Tile::START_LOCATION,
		0
	);
	assert_ne!(
		number(data.row(b"TILE", b), FEATURES) as u32 & Tile::START_LOCATION,
		0
	);
	for kind in 0..4 {
		let tile = at(2 + kind * 4, 20);
		data = objects::place(
			&catalog(&data, &view),
			tile,
			ROME,
			Placement::Structure(kind),
		)
		.unwrap();
		assert_eq!(layout::short(data.row(b"TILE", tile), 18), kind as i16);
		assert_eq!(
			number(data.row(b"TILE", tile), WORKS) as u32 & layout::SATELLITES,
			if kind == 0 { 0 } else { 1 << (28 + kind) }
		);
	}
	data = objects::delete(&catalog(&data, &view), CITY).unwrap();
	assert_eq!(layout::short(data.row(b"TILE", b), 16), 0);
	assert_eq!(data.city_count(), 1);
	assert_eq!(data.row(b"TILE", c), before.row(b"TILE", c));
	view.apply(&root, data.clone()).unwrap();
	let temp = tempfile::tempdir().unwrap();
	let path = temp.path().join("Objects.biq");
	view.document.save(&path).unwrap();
	with_game(&root, |s| {
		load_in_game(s, &path);
		let game = &s.gs.scenario;
		assert_eq!(game.cities.as_ref().unwrap()[0].owner_type, 3);
		assert_eq!(game.start_locations.as_ref().unwrap()[0].owner_type, 2);
		assert_eq!(game.start_locations.as_ref().unwrap()[0].owner, 1);
		let colonies = game.colonies.as_ref().unwrap();
		for (i, c) in colonies.iter().enumerate() {
			assert_eq!(c.improvement, i as i32);
		}
	});
	let mut removed = objects::delete(&catalog(&data, &view), Target::Contents(b)).unwrap();
	assert_eq!(removed.city_count(), 0);
	assert!(removed.rows(b"SLOC").is_empty());
	for kind in 0..4 {
		let tile = at(2 + kind * 4, 20);
		removed = objects::delete(&catalog(&removed, &view), Target::Contents(tile)).unwrap();
		assert_eq!(removed.row(b"TILE", tile), before.row(b"TILE", tile));
	}
	view.apply(&root, removed.clone()).unwrap();
	view.history(&root, false).unwrap();
	assert_eq!(view.document.data().bytes(), data.bytes());
	view.history(&root, true).unwrap();
	assert_eq!(view.document.data().bytes(), removed.bytes());
}

#[test]
#[ignore = "requires Conquests rules"]
fn disjoint_stack_and_expanded_owners() {
	let root = install();
	let mut view = ScenarioView::load(
		&root,
		&Path::new(env!("CARGO_MANIFEST_DIR")).join("../../scenarios/Austria.biq"),
	)
	.unwrap();
	let mut data = plain(&view);
	let austria = Owner { kind: 2, id: 32 };
	let tribe = Owner { kind: 1, id: 2 };
	let soldier = Placement::Unit(UnitSpec {
		count: 2,
		..UnitSpec::default()
	});
	let king = Placement::Unit(UnitSpec {
		king: true,
		strategy: 5,
		..UnitSpec::default()
	});
	for (tile, owner, placement) in [
		(7, austria, Placement::City(0)),
		(7, austria, soldier),
		(9, FIRST, king),
		(7, tribe, soldier),
	] {
		let first = placement.first_new_object(&data);
		data = objects::place(&catalog(&data, &view), tile, owner, placement).unwrap();
		assert_eq!(first.tile(&data), tile);
		assert_eq!(first.owner(&data), owner);
		if owner == tribe {
			assert_eq!(
				first,
				Object {
					tag: b"UNIT",
					id: 3
				}
			);
		}
	}
	assert_eq!(data.row(b"TILE", 7)[1], 65);
	assert_eq!(number(data.row(b"UNIT", 2), 48), -1);
	data.edit(b"UNIT", 1).extend([11, 13, 17]);
	let topic = Topic::Units(7);
	assert_eq!(
		topic
			.records(&catalog(&data, &view))
			.iter()
			.map(|p| p.0)
			.collect::<Vec<_>>(),
		[0, 1, 3, 4]
	);
	change(
		&mut data,
		&view.defaults,
		topic,
		1,
		&[
			("Custom name", Text("Royal Guard".into())),
			("Experience", Int(3)),
		],
	)
	.unwrap();
	assert_eq!(&data.row(b"UNIT", 1)[121..], &[11, 13, 17]);
	let stack = Target::Stack(7);
	let focus = stack.first_object(&data).unwrap();
	assert_eq!(
		focus,
		Object {
			tag: b"UNIT",
			id: 0
		}
	);
	let original = data.clone();
	assert!(objects::reassign(&catalog(&data, &view), Target::Contents(7), tribe).is_err());
	data = objects::reassign(&catalog(&data, &view), stack, austria).unwrap();
	data = objects::relocate(&catalog(&data, &view), stack, 30).unwrap();
	assert_eq!(focus.tile(&data), 30);
	assert_eq!(focus.owner(&data), austria);
	assert_eq!(data.row(b"UNIT", 2), original.row(b"UNIT", 2));
	assert_eq!(data.rows(b"CITY"), original.rows(b"CITY"));
	view.apply(&root, data.clone()).unwrap();
	let cells = &view.world.as_ref().unwrap().cells;
	assert_eq!(cells[30].units.len(), 4);
	assert_eq!(cells[30].units[1].owner, "Austria");
	assert!(cells[30].units[1].name.contains("Royal Guard"));
	assert_eq!(cells[30].units[1].experience, "Elite");
	let dir = tempfile::tempdir().unwrap();
	let path = dir.path().join("Expanded map.biq");
	view.document.save(&path).unwrap();
	let reopened = ScenarioView::load(&root, &path).unwrap();
	assert_eq!(reopened.document.data().bytes(), data.bytes());
	with_game(&root, |s| {
		load_in_game(s, &path);
		let units = s.gs.scenario.units.as_ref().unwrap();
		assert_eq!((units[1].owner_type, units[1].owner), (2, 32));
		assert_eq!(units[2].use_civ_king, 1);
		assert_eq!(units[1].experience, 3);
	});
	let left = objects::delete(&catalog(&data, &view), Target::Stack(30)).unwrap();
	assert_eq!(left.rows(b"UNIT").len(), 1);
	assert_eq!(left.row(b"UNIT", 0), data.row(b"UNIT", 2));
}

#[test]
#[ignore = "requires Conquests rules"]
fn partial_import_reconciles_territory() {
	let root = install();
	let view = ScenarioView::fresh(&root, false).unwrap();
	let mut map = plain(&view);
	map.edit(b"TILE", 180)[1] = 37;
	let city = objects::place(&catalog(&map, &view), 4, ROME, Placement::City(0)).unwrap();
	let source = transfer::resolved(&city, &view.defaults);
	for tags in [&[b"CITY"] as &[_], &[b"WMAP"]] {
		let result = Import {
			source: &source,
			selected: tags,
			positions: false,
		}
		.apply(&map, &view.defaults)
		.unwrap();
		assert_eq!(
			result.rows(b"TILE"),
			if tags == [b"CITY"] {
				city.rows(b"TILE")
			} else {
				map.rows(b"TILE")
			}
		);
	}
}
#[test]
#[ignore = "requires Conquests rules"]
fn city_name_suggestions_and_keyboard_controls() {
	use crate::city::{Button, List};
	let root = install();
	let mut view = ScenarioView::fresh(&root, false).unwrap();
	let map = plain(&view);
	let data = objects::place(&catalog(&map, &view), 32, ROME, Placement::City(0)).unwrap();
	view.apply(&root, data).unwrap();
	let names = objects::available_city_names(&view.catalog(), ROME);
	assert_eq!(names[0], "Veii");
	assert!(!names.contains(&"Rome".to_string()));
	assert!(objects::available_city_names(&view.catalog(), FIRST).is_empty());
	let city = view.document.data().city(CityId(0));
	let mut inputs = Inputs::new_city(&city);
	let mut form = CityForm::new(city);
	for button in [Button::Names, Button::Automatic, Button::Owner] {
		form.tab(CityId(0), &mut inputs, &view, false);
		assert!(inputs.active == Field::Button(button));
	}
	form.show_list(List::Names, &mut inputs);
	assert!(inputs.active == Field::Search);
	form.tab(CityId(0), &mut inputs, &view, false);
	assert!(inputs.active == Field::Button(Button::Item));
	form.tab(CityId(0), &mut inputs, &view, false);
	assert!(inputs.active == Field::Button(Button::Cancel));
	form.show_list(List::Buildings, &mut inputs);
	assert!(inputs.field(Field::Search).text.is_empty());
	let rules = &view.world.as_ref().unwrap().rules;
	form.toggle_building(rules, rules.palace.unwrap());
	form.toggle_building(rules, rules.wall_buildings[0]);
	inputs.fields[Field::Name.index()] = TextField::new(names[0].clone());
	view.document
		.edit_cities(form.changes(CityId(0), &inputs, &view).unwrap());
	view.refresh_cities();
	let city = view.document.data().city(CityId(0));
	assert!(city.capital && city.walls);
	assert_eq!(city.name.text(), "Veii");
	assert_eq!(
		objects::available_city_names(&view.catalog(), ROME)[0],
		"Rome"
	);
	view.history(&root, false).unwrap();
	assert_eq!(objects::available_city_names(&view.catalog(), ROME), names);
}

#[test]
#[ignore = "requires Conquests rules"]
fn removed_slots_cannot_keep_objects_or_painted_territory() {
	use crate::scenario::{self, resize_players};
	let root = install();
	let view = ScenarioView::fresh(&root, false).unwrap();
	let mut data = plain(&view);
	let fourth = Owner { kind: 3, id: 3 };
	assert!(!data.has(b"LEAD"));
	let mut occupied = objects::place(&catalog(&data, &view), 7, fourth, Placement::Start).unwrap();
	assert!(resize_players(&mut occupied, &view.defaults, 3, false).is_err());
	assert!(!occupied.has(b"LEAD"));
	resize_players(&mut occupied, &view.defaults, 4, false).unwrap();
	assert!(resize_players(&mut occupied, &view.defaults, 3, false).is_err());
	data.edit(b"TILE", 7)[1] = layout::territory(fourth);
	assert!(resize_players(&mut data, &view.defaults, 3, false).is_err());
	data.edit(b"TILE", 7)[1] = layout::territory(ROME);
	resize_players(&mut data, &view.defaults, 3, false).unwrap();
	let imported = Import {
		source: &data,
		selected: &[b"WMAP"],
		positions: false,
	}
	.apply(&occupied, &view.defaults)
	.unwrap();
	assert_eq!(Setup::from(&catalog(&imported, &view)).players, 4);
	assert_eq!(layout::owner(b"SLOC", imported.row(b"SLOC", 0)), fourth);
	let mut short = occupied.clone();
	short.remove_section(b"LEAD");
	scenario::set_playables(short.edit(b"GAME", 0), &[(1, 0), (2, 0), (3, 0)]);
	assert!(scenario::validate_players(&short).is_err());
}

#[test]
#[ignore = "requires Conquests rules"]
fn replace_a_unit_with_one_after_its_extra_strategies() {
	let root = install();
	let mut view = ScenarioView::load(
		&root,
		&Path::new(env!("CARGO_MANIFEST_DIR")).join("../../scenarios/Austria.biq"),
	)
	.unwrap();
	let mut data = plain(&view);
	let defense = Placement::Unit(UnitSpec {
		prototype: 16,
		strategy: 1,
		..Default::default()
	});
	data = objects::place(
		&catalog(&data, &view),
		7,
		Owner { kind: 2, id: 32 },
		defense,
	)
	.unwrap();
	let original = data.clone();
	crate::records::delete(&mut data, b"PRTO", 16, Some(142)).unwrap();
	let unit = data.row(b"UNIT", 0);
	objects::validate_unit(&catalog(&data, &view), unit).unwrap();
	let new = number(unit, 44) as usize;
	assert_eq!(
		crate::catalog::record_name(b"PRTO", new, data.row(b"PRTO", new)),
		"Charles V"
	);
	assert_eq!(number(unit, 48), 19);
	assert_eq!(
		crate::roster::availability(&data, new),
		crate::roster::availability(&original, 142)
	);
	crate::roster::validate(&data).unwrap();
	view.apply(&root, original.clone()).unwrap();
	view.apply(&root, data.clone()).unwrap();
	view.history(&root, false).unwrap();
	assert_eq!(view.document.data().bytes(), original.bytes());
	view.history(&root, true).unwrap();
	assert_eq!(view.document.data().bytes(), data.bytes());
}

#[test]
#[ignore = "requires Conquests rules"]
fn import_checks_the_effects_of_new_rules_on_placed_objects() {
	use crate::records;
	let root = install();
	let view = ScenarioView::fresh(&root, true).unwrap();
	let defaults = &view.defaults;
	let mut map = transfer::resolved(&plain(&view), defaults);
	let defense = Placement::Unit(UnitSpec {
		prototype: 16,
		strategy: 1,
		..Default::default()
	});
	map = objects::place(&catalog(&map, &view), 7, FIRST, defense).unwrap();
	map = objects::place(&catalog(&map, &view), 7, FIRST, Placement::City(0)).unwrap();
	let mut other = map.clone();
	records::set_strategies(&mut other, 16, 1).unwrap();
	let import = |source: &Biq, target: &Biq, selected: &[biq::Tag]| {
		Import {
			source,
			selected,
			positions: false,
		}
		.apply(target, defaults)
	};
	for result in [
		import(&other, &map, &[b"PRTO"]),
		import(&map, &other, &[b"UNIT"]),
	] {
		let message = format!("{:#}", result.err().unwrap());
		assert!(
			message.contains("AI strategy") && message.contains("(14, 0)"),
			"{message}"
		);
	}
	let result = import(&other, &map, &[b"UNIT", b"PRTO"]).unwrap();
	assert_eq!(number(result.row(b"UNIT", 0), 48), 0);

	let mut buildings = map.clone();
	records::set_palace(&mut buildings, 4).unwrap();
	let key = CityId(0);
	let mut city = map.city(key);
	city.set_building(4, true);
	*map.edit(b"CITY", 0) = city.encode(map.record(key));
	assert!(import(&buildings, &map, &[b"BLDG"]).is_err());
	city.set_building(4, false);
	city.set_building(0, true);
	city.capital = true;
	*map.edit(b"CITY", 0) = city.encode(map.record(key));
	let imported = import(&buildings, &map, &[b"BLDG"]).unwrap();
	assert!(imported.city(key).capital);
	assert!(imported.city(key).buildings.contains(&4));
	assert!(imported.city(key).buildings.contains(&0));
}
#[test]
#[ignore = "requires Conquests rules"]
fn walls_follow_every_improvement_and_wonder_with_bombard_defense() {
	let root = install();
	let mut view = ScenarioView::fresh(&root, false).unwrap();
	let mut map = transfer::resolved(&plain(&view), &view.defaults);
	map = objects::place(&catalog(&map, &view), 7, FIRST, Placement::City(0)).unwrap();
	let key = CityId(0);
	let mut city = map.city(key);
	city.set_building(1, true);
	city.set_building(30, true);
	*map.edit(b"CITY", 0) = city.encode(map.record(key));
	let before = map.clone();
	let set = |map: &mut Biq, id, n| {
		change(
			map,
			&view.defaults,
			Topic::Rule(b"BLDG"),
			id,
			&[("Bombard defense", Int(n))],
		)
		.unwrap()
	};
	assert!(!map.city(key).walls);
	set(&mut map, 1, 6);
	assert!(map.city(key).walls);
	set(&mut map, 30, 8);
	set(&mut map, 1, 0);
	assert!(map.city(key).walls);
	set(&mut map, 30, 0);
	assert_eq!(map.bytes(), before.bytes());
	set(&mut map, 7, 0);
	set(&mut map, 1, 6);
	set(&mut map, 30, 8);
	view.apply(&root, map.clone()).unwrap();
	let rules = &view.world.as_ref().unwrap().rules;
	assert_eq!(rules.wall_buildings, [1, 30]);
	let mut form = CityForm::new(map.city(key));
	form.toggle_building(rules, 1);
	assert!(form.value.walls);
	form.toggle_building(rules, 7);
	form.toggle_building(rules, 30);
	assert!(!form.value.walls && form.value.buildings.contains(&7));

	let mut rules = map.clone();
	crate::records::delete(&mut rules, b"BLDG", 1, None).unwrap();
	assert!(rules.city(key).walls);
	crate::records::delete(&mut rules, b"BLDG", 29, None).unwrap();
	assert!(!rules.city(key).walls);
	let imported = Import {
		source: &map,
		selected: &[b"BLDG"],
		positions: false,
	}
	.apply(&before, &view.defaults)
	.unwrap();
	assert_eq!(imported.bytes(), map.bytes());
	let dir = tempfile::tempdir().unwrap();
	let file = dir.path().join("Town.biq");
	view.save(&root, &file).unwrap();
	with_fresh_session(&root, |session| {
		load_in_game(session, &file);
		let c = &session.gs.scenario.cities.as_ref().unwrap()[0];
		assert!(c.has_walls != 0 && c.has_building(1) && c.has_building(30));
	});
}

#[test]
#[ignore = "requires Conquests rules and map artwork"]
fn start_colors_follow_civilizations_and_player_overrides() {
	let root = install();
	let mut view = ScenarioView::fresh(&root, false).unwrap();
	let mut data = plain(&view);
	crate::scenario::resize_players(&mut data, &view.defaults, 4, false).unwrap();
	let second = Owner { kind: 3, id: 1 };
	for (tile, owner) in [(7, ROME), (33, second), (63, FIRST), (82, Owner::ANY)] {
		data = objects::place(&catalog(&data, &view), tile, owner, Placement::Start).unwrap();
	}
	view.apply(&root, data.clone()).unwrap();
	let world = view.world.as_ref().unwrap();
	let default_color = world.rules.owner(ROME).color;
	assert_eq!(
		world.cells[7].start.as_ref().unwrap().color,
		Some(default_color)
	);
	assert_eq!(world.cells[33].start.as_ref().unwrap().color, None);

	change(
		&mut data,
		&view.defaults,
		Topic::Players,
		1,
		&[
			("Civilization", Int(1)),
			("Override civilization defaults", Int(1)),
			("Team color", Int(12)),
		],
	)
	.unwrap();
	view.apply(&root, data).unwrap();
	let world = view.world.as_ref().unwrap();
	let custom_color = world.rules.owner(second).color;
	assert_ne!(custom_color, default_color);
	for tile in [7, 33] {
		let cell = &world.cells[tile];
		assert_eq!(
			cell.selected_start_color(cell.start_object()),
			Some(custom_color)
		);
		assert_eq!(cell.selected_start_color(None), None);
	}
	for tile in [63, 82] {
		assert_eq!(world.cells[tile].start.as_ref().unwrap().color, None);
	}
}

#[test]
#[ignore = "requires Conquests rules"]
fn names_and_kings_follow_the_civilization_assigned_to_a_slot() {
	use crate::{
		catalog::leader_tail,
		forms::{Control, placed},
		scenario,
	};
	let root = install();
	let mut view = ScenarioView::fresh(&root, false).unwrap();
	let mut data = plain(&view);
	scenario::resize_players(&mut data, &view.defaults, 4, false).unwrap();
	change(
		&mut data,
		&view.defaults,
		Topic::Players,
		0,
		&[("Civilization", Int(1))],
	)
	.unwrap();
	for (tile, owner) in [(7, ROME), (33, FIRST)] {
		data = objects::place(&catalog(&data, &view), tile, owner, Placement::City(0)).unwrap();
	}
	assert_eq!(data.name(CityId(1)).text(), "Veii");
	assert!(!data.name(CityId(1)).automatic());
	let leader = view
		.catalog()
		.choices(b"PRTO")
		.into_iter()
		.find(|(_, name)| name == "Leader")
		.unwrap()
		.0;
	for spec in [
		UnitSpec {
			prototype: leader as usize,
			..UnitSpec::default()
		},
		UnitSpec {
			king: true,
			..UnitSpec::default()
		},
	] {
		data = objects::place(&catalog(&data, &view), 33, FIRST, Placement::Unit(spec)).unwrap();
	}
	let fields = Topic::Units(33).fields(&data, &view.defaults, 0);
	assert!(!placed::leader_names(&fields, &catalog(&data, &view)).is_empty());
	let king = Topic::Units(33).fields(&data, &view.defaults, 1);
	let roles = king.iter().find(|f| f.label == "AI strategy").unwrap();
	assert!(matches!(&roles.control, Control::Pick(list) if list.len()==1 && list[0].0 == -1));
	assert!(placed::leader_names(&king, &catalog(&data, &view)).is_empty());
	view.apply(&root, data.clone()).unwrap();
	let name = objects::unit_name(&view.catalog(), 1);
	assert!(name.contains("Caesar"), "{name}");
	assert_eq!(view.world.as_ref().unwrap().cells[33].units[1].name, name);
	let offset = leader_tail(data.row(b"LEAD", 0)) + 16;
	for code in [-3, -2, 32] {
		put(data.edit(b"LEAD", 0), offset, code);
		let catalog = catalog(&data, &view);
		assert!(objects::city_names(&catalog, FIRST).is_empty());
		assert!(placed::leader_names(&fields, &catalog).is_empty());
		assert_eq!(
			objects::unit_name(&catalog, 1),
			"Civilization-specific king"
		);
		let auto = objects::place(&catalog, 81, FIRST, Placement::City(0)).unwrap();
		assert!(auto.name(CityId(2)).automatic());
	}
}

#[test]
#[ignore = "requires Conquests rules"]
fn overlapping_borders_follow_the_tile_search_order() {
	let view = ScenarioView::fresh(&install(), false).unwrap();
	let map = plain(&view);
	let grid = Grid::from(&map);
	let at = |x, y| grid.index(x, y).unwrap();
	let cities = [
		(8, 10, ROME),
		(12, 8, FIRST),
		(6, 8, Owner { kind: 3, id: 1 }),
		(10, 6, Owner { kind: 3, id: 2 }),
		(6, 12, Owner { kind: 3, id: 3 }),
	];
	for reverse in [false, true] {
		let mut data = map.clone();
		let mut order = cities;
		if reverse {
			order.reverse();
		}
		for (x, y, owner) in order {
			data = objects::place(&catalog(&data, &view), at(x, y), owner, Placement::City(0))
				.unwrap();
		}
		for (x, y, owner) in [
			(8, 8, 2),
			(7, 9, 2),
			(6, 10, 2),
			(10, 8, 3),
			(12, 6, 3),
			(11, 7, 3),
			(7, 11, 4),
			(8, 12, 34),
		] {
			assert_eq!(data.row(b"TILE", at(x, y))[1], owner, "({x}, {y})");
		}
		let mut culture = data.clone();
		put(culture.edit(b"CITY", if reverse { 4 } else { 0 }), 34, 9);
		layout::refresh_territory(&data, &mut culture);
		for (x, y) in [(8, 8), (7, 9), (6, 10), (7, 11), (8, 12)] {
			assert_eq!(culture.row(b"TILE", at(x, y))[1], 34);
		}
	}
}

#[test]
#[ignore = "requires Conquests rules"]
fn class_change_preserves_port_units_and_updates_linked_rules() {
	use crate::{links::category::Category, records, roster, scenario};
	use civ3_game::biq::unit_type::UnitPrototype as Unit;

	let root = install();
	let mut view = ScenarioView::fresh(&root, true).unwrap();
	let mut data = transfer::resolved(&plain(&view), &view.defaults);
	records::duplicate(&mut data, b"RACE", 1, "Helvetia", true).unwrap();
	scenario::resize_players(&mut data, &view.defaults, 4, false).unwrap();
	let settler = Placement::Unit(UnitSpec::default());
	for (tile, placement) in [(7, Placement::City(0)), (7, settler), (10, settler)] {
		data = objects::place(&catalog(&data, &view), tile, FIRST, placement).unwrap();
	}
	let original = data.clone();
	assert!(records::delete(&mut data, b"PRTO", 0, Some(41)).is_err());
	assert_eq!(data.bytes(), original.bytes());
	let effects = Category::Unit.apply(&mut data, 0, Unit::SEA).unwrap();
	assert!(effects.iter().any(|e| e.contains("(20, 0)")));
	assert_eq!(data.rows(b"UNIT").len(), 1);
	let placed = data.row(b"UNIT", 0);
	assert_eq!(layout::tile_of(&data, b"UNIT", placed), Some(7));
	assert_eq!(number(placed, 48), -1);
	assert_eq!(records::strategies(&data, 0), 0);
	let rule = data.row(b"RULE", 0);
	assert_eq!(number(rule, scenario::rules_tail(rule) + 120), -1);
	for r in data.rows(b"LEAD") {
		assert_eq!(scenario::start_units(r), [(1, 1)]);
	}
	let partial = Import {
		source: &data,
		selected: &[b"PRTO", b"LEAD", b"RULE"],
		positions: false,
	};
	let err = partial.apply(&original, &view.defaults).err().unwrap();
	assert!(err.to_string().contains("(20, 0)"), "{err}");
	let partial = Import {
		source: &original,
		selected: &[b"LEAD"],
		positions: false,
	};
	let err = partial.apply(&data, &view.defaults).err().unwrap();
	assert!(err.to_string().contains("Player 1"), "{err}");
	let no_city = objects::delete(&catalog(&data, &view), CITY).unwrap();
	let partial = Import {
		source: &no_city,
		selected: &[b"CITY"],
		positions: false,
	};
	assert!(partial.apply(&data, &view.defaults).is_err());
	let count = data.rows(b"PRTO").len();
	assert_eq!(records::variants(&data, 16).len(), 1);
	Category::Unit.apply(&mut data, 16, Unit::SEA).unwrap();
	assert_eq!(data.rows(b"PRTO").len(), count - 1);
	assert_eq!(records::strategies(&data, 16), 0);
	assert_eq!(number(data.row(b"PRTO", 16), 116), -1);
	assert_eq!(
		roster::availability(&data, 16),
		roster::availability(&original, 16)
	);
	roster::validate(&data).unwrap();
	view.apply(&root, original.clone()).unwrap();
	view.apply(&root, data.clone()).unwrap();
	view.history(&root, false).unwrap();
	assert_eq!(view.document.data().bytes(), original.bytes());
	view.history(&root, true).unwrap();
	let dir = tempfile::tempdir().unwrap();
	let path = dir.path().join("Class change.biq");
	view.save(&root, &path).unwrap();
	let loaded = ScenarioView::load(&root, &path).unwrap();
	assert_eq!(loaded.document.data().bytes(), data.bytes());
}

#[test]
#[ignore = "requires Conquests rules"]
fn keep_or_consolidate_possible_capitals() {
	use crate::city::Button;
	let root = install();
	let mut view = ScenarioView::fresh(&root, true).unwrap();
	let mut data = plain(&view);
	for tile in [32, 122] {
		data = objects::place(&catalog(&data, &view), tile, ROME, Placement::City(0)).unwrap();
	}
	view.apply(&root, data).unwrap();
	let palace = view.world.as_ref().unwrap().rules.palace.unwrap();
	for id in [CityId(0), CityId(1)] {
		let mut form = CityForm::new(view.document.data().city(id));
		let mut inputs = Inputs::new_city(&form.value);
		form.toggle_building(&view.world.as_ref().unwrap().rules, palace);
		if id == CityId(1) {
			assert_eq!(form.other_capitals(id, &view), [CityId(0)]);
			assert!(!form.keeps_other_capitals(id, &view));
			inputs.focus(Field::Button(Button::Item));
			form.tab(id, &mut inputs, &view, false);
			assert!(inputs.active == Field::Button(Button::Revert));
			form.tab(id, &mut inputs, &view, false);
			assert!(inputs.active == Field::Button(Button::KeepCapitals));
			form.keep_capitals = Some(true);
		}
		apply_form(&mut view, id, &form, &inputs);
	}
	let dir = tempfile::tempdir().unwrap();
	let path = dir.path().join("Capital choices.biq");
	view.document.save(&path).unwrap();
	let mut reopened = ScenarioView::load(&root, &path).unwrap();
	let before = reopened.document.data().bytes();
	let id = CityId(1);
	let mut form = CityForm::new(reopened.document.data().city(id));
	let inputs = Inputs::new_city(&form.value);
	assert!(form.keeps_other_capitals(id, &reopened));
	assert!(!form.edited(id, &inputs, &reopened));
	apply_form(&mut reopened, id, &form, &inputs);
	assert_eq!(before, reopened.document.data().bytes());
	form.keep_capitals = Some(false);
	assert!(form.edited(id, &inputs, &reopened));
	apply_form(&mut reopened, id, &form, &inputs);
	assert!(
		!reopened
			.document
			.data()
			.city(CityId(0))
			.buildings
			.contains(&palace)
	);
	assert!(reopened.document.data().city(id).capital);
	reopened.history(&root, false).unwrap();
	assert_eq!(before, reopened.document.data().bytes());
}

#[test]
#[ignore = "requires Conquests rules"]
fn unit_capacity_applies_to_groups_and_stack_pastes() {
	use crate::paint::{MapClip, Tiles};
	let root = install();
	let mut view = ScenarioView::fresh(&root, true).unwrap();
	let mut data = plain(&view);
	let soldiers = |count| {
		Placement::Unit(UnitSpec {
			count,
			..Default::default()
		})
	};
	data = objects::place(&catalog(&data, &view), 7, ROME, soldiers(2)).unwrap();
	let stack = MapClip::capture(&catalog(&data, &view), Tiles::new(), Some(Target::Stack(7)));
	data = objects::place(&catalog(&data, &view), 9, ROME, soldiers(8188)).unwrap();
	let last = stack.paste(&root, &catalog(&data, &view), 11).unwrap();
	assert_eq!(last.data.rows(b"UNIT").len(), 8192);
	assert!(stack.paste(&root, &catalog(&last.data, &view), 13).is_err());
	assert!(objects::place(&catalog(&last.data, &view), 15, ROME, soldiers(1)).is_err());
	assert!(objects::place(&catalog(&data, &view), 11, ROME, soldiers(3)).is_err());
	view.apply(&root, last.data).unwrap();
	let dir = tempfile::tempdir().unwrap();
	let path = dir.path().join("Full map.biq");
	view.document.save(&path).unwrap();
	let reopened = ScenarioView::load(&root, &path).unwrap();
	assert_eq!(reopened.world.as_ref().unwrap().cells[9].units.len(), 8188);
	with_fresh_session(&root, |session| {
		load_in_game(session, &path);
		assert_eq!(session.gs.scenario.unit_count, 8192);
	});
}
