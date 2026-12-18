use super::setup::change;
use super::*;
use crate::{
	biq::{Biq, number, put},
	catalog::{after, array, leader_tail, race_head, record_name},
	forms::{self, Topic, Value::*},
	links, records, roster, scenario,
};

fn rules(view: &ScenarioView) -> Biq {
	let mut data = view.document.data().clone();
	for tag in forms::rule_tags() {
		if !data.has(tag) {
			data.copy_section(&view.defaults, tag);
		}
	}
	data
}
#[test]
#[ignore = "requires Conquests rules"]
fn extra_world_sizes() {
	let root = install();
	let mut view = ScenarioView::fresh(&root, true).unwrap();
	let mut data = rules(&view);
	let version = |data: &Biq| {
		let row = data.row(b"VER#", 0);
		(number(row, 8), number(row, 12))
	};
	assert!(records::delete(&mut data, b"WSIZ", 4, None).is_err());
	assert_eq!(
		records::duplicate(&mut data, b"WSIZ", 4, "Giant", false).unwrap(),
		5
	);
	assert_eq!(version(&data), (13, 1));
	assert!(!data.has(b"XCIV"));
	change(
		&mut data,
		&view.defaults,
		Topic::Rule(b"WSIZ"),
		5,
		&[("Width", Int(362)), ("Height", Int(362))],
	)
	.unwrap();
	assert_eq!(
		records::create(&root, &mut data, b"WSIZ", "Seventh", false).unwrap(),
		6
	);
	let imported = crate::transfer::Import {
		source: &data,
		selected: &[b"WSIZ"],
		positions: false,
	}
	.apply(view.document.data(), &view.defaults)
	.unwrap();
	assert_eq!(version(&imported), (13, 1));
	assert_eq!(imported.rows(b"WSIZ"), data.rows(b"WSIZ"));
	let restored = crate::transfer::Change::RestoreRules
		.apply(&imported, &view.defaults)
		.unwrap();
	assert_eq!(version(&restored), (12, 8));
	view.apply(&root, data.clone()).unwrap();
	let dir = tempfile::tempdir().unwrap();
	let path = dir.path().join("Sizes.biq");
	view.save(&root, &path).unwrap();
	let saved = ScenarioView::load(&root, &path).unwrap();
	assert_eq!(saved.version, "13.01");
	assert_eq!(saved.document.data().rows(b"WSIZ"), data.rows(b"WSIZ"));
	roster::expand(&mut data).unwrap();
	assert_eq!(version(&data), (13, 0));
	roster::validate(&data).unwrap();
	roster::use_standard_roster(&mut data).unwrap();
	assert_eq!(version(&data), (13, 1));
	let mut world = vec![0; 52];
	put(&mut world, 48, 6);
	data.set_rows(b"WCHR", [world]);
	records::delete(&mut data, b"WSIZ", 5, None).unwrap();
	assert_eq!(number(data.row(b"WCHR", 0), 48), 5);
	records::delete(&mut data, b"WSIZ", 5, Some(4)).unwrap();
	assert_eq!(number(data.row(b"WCHR", 0), 48), 4);
	assert_eq!(version(&data), (12, 8));
}

fn civ(player: &[u8]) -> i32 {
	number(player, leader_tail(player) + 16)
}

#[test]
#[ignore = "requires Conquests rules"]
fn author_expanded_roster_and_shift_civilizations_across_words() {
	let root = install();
	let mut view = ScenarioView::fresh(&root, false).unwrap();
	let original = view.document.data().bytes();
	let defaults = &view.defaults;
	let mut data = rules(&view);
	let unchanged = data.bytes();
	assert!(records::duplicate(&mut data, b"RACE", 1, "Helvetia", false).is_err());
	assert_eq!(data.bytes(), unchanged);
	for id in 32..=63 {
		let label = format!("New nation {id}");
		assert_eq!(
			records::duplicate(&mut data, b"RACE", 1, &label, id == 32).unwrap(),
			id
		);
		assert!(roster::availability(&data, 0) & (1 << id) != 0);
		assert_eq!(roster::dialogue(data.row(b"RACE", id), id), 0);
	}
	let full = data.bytes();
	assert!(records::duplicate(&mut data, b"RACE", 1, "One too many", true).is_err());
	assert_eq!(data.bytes(), full);
	assert_eq!(number(data.row(b"VER#", 0), 8), 13);
	roster::validate(&data).unwrap();
	let race_edit = Topic::Rule(b"RACE");
	change(
		&mut data,
		defaults,
		race_edit,
		63,
		&[
			("Leader name", Text("Aurelia".into())),
			("City names", Text("First\nSecond".into())),
			("King unit", Int(65)),
			("Free advance 1", Int(4)),
			("Default color", Int(23)),
		],
	)
	.unwrap();
	scenario::resize_players(&mut data, defaults, 5, true).unwrap();
	for (i, key) in [31, 32, 63, -2, -3].into_iter().enumerate() {
		change(
			&mut data,
			defaults,
			Topic::Players,
			i,
			&[("Civilization", Int(key))],
		)
		.unwrap();
	}
	change(
		&mut data,
		defaults,
		Topic::Alliances,
		0,
		&[
			("Alliance 3", Text("Signatories".into())),
			("New nation 63", Int(3)),
		],
	)
	.unwrap();
	let unit = Topic::Rule(b"PRTO");
	change(
		&mut data,
		defaults,
		unit,
		16,
		&[
			("Available to", List(vec![1, 31, 32, 63])),
			("Shield cost", Int(182)),
			("AI strategies", List(vec![0, 1, 3])),
		],
	)
	.unwrap();
	let uses = links::references(&data, b"RACE", 63).unwrap();
	for (tag, id) in [(b"GAME", 0), (b"LEAD", 2), (b"PRTO", 16)] {
		assert!(uses.iter().any(|(t, ids)| *t == tag && ids.contains(&id)));
	}
	let (_, available) = uses.iter().find(|pair| pair.0 == b"PRTO").unwrap();
	assert!(
		available
			.iter()
			.all(|&id| number(data.row(b"PRTO", id), 156) < 0)
	);
	assert_eq!(records::strategies(&data, 16), 11);
	for id in std::iter::once(16).chain(records::variants(&data, 16)) {
		assert_eq!(roster::availability(&data, id), 0x8000000180000002);
		assert_eq!(number(data.row(b"PRTO", id), 80), 182);
	}
	crate::transfer::finish_draft(&mut data, view.document.data(), defaults, |_| false);
	assert!(forms::rule_tags().all(|tag| data.has(tag)));
	let saved = data.clone();
	let dir = tempfile::tempdir().unwrap();
	let path = dir.path().join("Many nations.biq");
	view.apply(&root, data.clone()).unwrap();
	view.document.save(&path).unwrap();
	view.history(&root, false).unwrap();
	assert_eq!(view.document.data().bytes(), original);
	view.history(&root, true).unwrap();
	assert_eq!(view.document.data().bytes(), saved.bytes());
	let reopened = ScenarioView::load(&root, &path).unwrap();
	assert_eq!(reopened.civs, 63);
	assert_eq!(reopened.document.data().bytes(), saved.bytes());
	with_fresh_session(&root, |session| {
		load_in_game(session, &path);
		assert!(session.gs.scenario.buildings.is_some());
		let s = &session.gs.scenario;
		assert_eq!(s.civilization_count, 64);
		assert_eq!(
			s.civilizations.as_ref().unwrap()[63].leader_name.view(),
			b"Aurelia"
		);
		assert_eq!(s.civilizations.as_ref().unwrap()[63].diplomacy_text, 0);
		assert_eq!(s.game_setup.civ_alliance(63), 3);
		assert_eq!(
			s.leaders
				.as_ref()
				.unwrap()
				.iter()
				.map(|l| l.civ)
				.collect::<Vec<_>>(),
			[31, 32, 63, -2, -3]
		);
		assert!(session.gs.unit_available_to(16, 31));
		assert!(session.gs.unit_available_to(16, 32));
		assert!(session.gs.unit_available_to(16, 63));
		assert!(!session.gs.unit_available_to(16, 62));
		assert_eq!(session.gs.civ_bit(64), 0);
	});
	let groups = data
		.rows(b"RACE")
		.iter()
		.enumerate()
		.map(|(i, r)| roster::dialogue(r, i))
		.collect::<Vec<_>>();
	records::delete(&mut data, b"RACE", 2, None).unwrap();
	for (id, row) in data.rows(b"RACE").iter().enumerate() {
		assert_eq!(roster::dialogue(row, id), groups[id + usize::from(id >= 2)]);
	}
	assert_eq!(
		data.rows(b"LEAD")
			.iter()
			.map(|r| civ(r))
			.collect::<Vec<_>>(),
		[30, 31, 62, -2, -3]
	);
	assert_eq!(roster::availability(&data, 16), 0x40000000c0000002);
	assert!(scenario::playables(data.row(b"GAME", 0)).contains(&(62, 3)));
	let last = data.row(b"RACE", 62);
	assert_eq!(number(last, race_head(last) + 2288 + 16), 62);
	assert_eq!(record_name(b"RACE", 62, last), "New nation 63");
	records::delete(&mut data, b"RACE", 31, None).unwrap();
	assert_eq!(civ(data.row(b"LEAD", 1)), -3);
	assert_eq!(roster::availability(&data, 16), 0x2000000040000002);
	view.apply(&root, data.clone()).unwrap();
	view.document.save(&path).unwrap();
	assert_eq!(Document::open(&path).unwrap().data().bytes(), data.bytes());
}

#[test]
fn existing_expanded_artwork_and_unit_variants_survive_list_edits() {
	let path = Path::new(env!("CARGO_MANIFEST_DIR")).join("../../scenarios/Austria.biq");
	let mut data = Biq::read(&fs::read(path).unwrap()).unwrap();
	let original = data.clone();
	let icons = roster::icon_text(&data).to_vec();
	let high: Vec<_> = (0..data.rows(b"PRTO").len())
		.map(|i| roster::availability(&data, i))
		.collect();
	let count = high.len();
	let id = records::duplicate(&mut data, b"PRTO", 16, "Extra defense", false).unwrap();
	assert_eq!(records::variants(&data, id).len(), 1);
	assert_eq!(data.rows(b"PRTO").len(), count + 2);
	assert_eq!(roster::icon_text(&data), icons);
	change(
		&mut data,
		&original,
		Topic::Rule(b"PRTO"),
		id,
		&[
			("Civilopedia entry", Text("PRTO_Extra".into())),
			("Animation folder", Text("Rifleman".into())),
			("Available to", List(vec![32])),
			("Air defense", Int(19)),
			("Stealth attack targets", List(vec![0, 6])),
		],
	)
	.unwrap();
	assert_eq!(roster::icon(&data, b"ANIMNAME_PRTO_Extra", 0), "Rifleman");
	assert_eq!(roster::icon(&data, b"ANIMNAME_PRTO_Hussar", 0), "Hussar");
	assert!(roster::icon_text(&data).starts_with(&icons));
	for i in std::iter::once(id).chain(records::variants(&data, id)) {
		assert_eq!(roster::availability(&data, i), 1 << 32);
		let row = data.row(b"PRTO", i);
		assert_eq!(number(row, row.len() - 4), 19);
		assert_eq!(array(row, after(row, 218, 4) + 8), [0, 6]);
	}
	change(
		&mut data,
		&original,
		Topic::Rule(b"PRTO"),
		id,
		&[("AI strategies", List(vec![1]))],
	)
	.unwrap();
	assert_eq!(data.rows(b"PRTO").len(), count + 1);
	records::delete(&mut data, b"PRTO", id, None).unwrap();
	assert_eq!(data.rows(b"PRTO"), original.rows(b"PRTO"));
	assert_eq!(data.rows(b"RACE"), original.rows(b"RACE"));
	assert_eq!(
		(0..count)
			.map(|i| roster::availability(&data, i))
			.collect::<Vec<_>>(),
		high
	);
	roster::validate(&data).unwrap();
	let old = roster::icon(&data, b"RACE_AUSTRIA", 0);
	roster::set_icon(&mut data, b"RACE_AUSTRIA", 0, "Custom image.pcx").unwrap();
	assert_eq!(roster::icon(&data, b"RACE_AUSTRIA", 0), "Custom image.pcx");
	roster::set_icon(&mut data, b"RACE_AUSTRIA", 0, &old).unwrap();
	assert!(roster::icon_text(&data).starts_with(&icons));
}

#[test]
#[ignore = "requires Conquests rules"]
fn add_and_remove_rules_with_dependencies() {
	let root = install();
	let mut view = ScenarioView::fresh(&root, true).unwrap();
	let defaults = &view.defaults;
	let mut data = rules(&view);
	scenario::resize_players(&mut data, defaults, 3, true).unwrap();
	for tag in [
		b"CTZN", b"CULT", b"TECH", b"BLDG", b"PRTO", b"GOOD", b"GOVT", b"DIFF",
	] {
		let n = data.rows(tag).len();
		let i = records::duplicate(&mut data, tag, 1, "Another", false).unwrap();
		assert_eq!(data.rows(tag).len(), n + 1);
		assert_eq!(record_name(tag, i, data.row(tag, i)), "Another");
		if records::can_delete(tag, i) {
			records::delete(&mut data, tag, i, None).unwrap();
			assert_eq!(data.rows(tag), defaults.rows(tag));
		}
	}
	let extra = records::duplicate(&mut data, b"GOVT", 2, "Principality", false).unwrap();
	change(
		&mut data,
		defaults,
		Topic::Rule(b"GOVT"),
		extra,
		&[("Resistance vs. Democracy", Int(29))],
	)
	.unwrap();
	change(
		&mut data,
		defaults,
		Topic::Players,
		2,
		&[
			("Government", Int(extra as i32)),
			("Free advances", List(vec![2, 6, 40])),
		],
	)
	.unwrap();
	records::delete(&mut data, b"GOVT", 2, Some(3)).unwrap();
	let player = data.row(b"LEAD", 2);
	assert_eq!(number(player, leader_tail(player) + 12), extra as i32 - 1);
	let row = data.row(b"GOVT", extra - 1);
	assert_eq!(number(row, 392), extra as i32);
	assert_eq!(number(row, 404 + 4 * 12), 29);
	change(
		&mut data,
		defaults,
		Topic::Rule(b"PRTO"),
		1,
		&[
			("Required resource 1", Int(4)),
			("Required resource 2", Int(7)),
			("Required advance", Int(40)),
		],
	)
	.unwrap();
	records::delete(&mut data, b"GOOD", 4, Some(2)).unwrap();
	assert_eq!(number(data.row(b"PRTO", 1), 120), 2);
	assert_eq!(number(data.row(b"PRTO", 1), 124), 6);
	records::delete(&mut data, b"TECH", 6, None).unwrap();
	let player = data.row(b"LEAD", 2);
	assert_eq!(array(player, after(player, 48, 8) + 4), [2, 39]);
	assert_eq!(number(data.row(b"PRTO", 1), 112), 39);
	let mut invalid = data.clone();
	put(invalid.edit(b"TECH", 0), 84, 1);
	put(invalid.edit(b"TECH", 1), 84, 0);
	assert!(links::check_graph(&invalid, b"TECH").is_err());
	put(invalid.edit(b"PRTO", 0), 116, 0);
	assert!(links::check_graph(&invalid, b"PRTO").is_err());
	view.apply(&root, data.clone()).unwrap();
	let dir = tempfile::tempdir().unwrap();
	let path = dir.path().join("Dependencies.biq");
	view.document.save(&path).unwrap();
	with_game(&root, |session| {
		load_in_game(session, &path);
		let scenario = &session.gs.scenario;
		assert_eq!(
			scenario.leaders.as_ref().unwrap()[2].government,
			extra as i32 - 1
		);
		assert_eq!(
			scenario.unit_types.as_ref().unwrap()[1].required_resources[..2],
			[2, 6]
		);
		assert_eq!(scenario.unit_types.as_ref().unwrap()[1].required_tech, 39);
	});
}

#[test]
#[ignore = "requires Intro3 New Alliances"]
fn renumbering_preserves_map_meaning_and_owners() {
	let root = install();
	let mut view = ScenarioView::load(
		&root,
		&root.join("Conquests/Conquests/Intro3 New Alliances.biq"),
	)
	.unwrap();
	let mut data = rules(&view);
	let mut city = data.city(CityId(0));
	city.owner = Owner { kind: 2, id: 28 };
	city.set_building(7, true);
	city.walls = true;
	*data.edit(b"CITY", 0) = city.encode(data.row(b"CITY", 0));
	put(data.edit(b"UNIT", 0), 32, 2);
	put(data.edit(b"UNIT", 0), 40, 28);
	let before = data.clone();
	let uses = links::references(&data, b"RACE", 28).unwrap();
	for tag in [b"LEAD", b"CITY", b"UNIT"] {
		assert!(uses.iter().any(|(t, ids)| *t == tag && ids.contains(&0)));
	}
	let uses = links::references(&data, b"BLDG", 7).unwrap();
	assert!(
		uses.iter()
			.any(|(t, ids)| *t == b"CITY" && ids.contains(&0))
	);
	assert_eq!(data.bytes(), before.bytes());
	records::delete(&mut data, b"RACE", 1, None).unwrap();
	assert_eq!(data.city(CityId(0)).owner, Owner { kind: 2, id: 27 });
	assert_eq!(data.city(CityId(1)).owner, before.city(CityId(1)).owner);
	assert_eq!(number(data.row(b"UNIT", 0), 40), 27);
	assert_eq!(number(data.row(b"UNIT", 1), 40), 2);
	assert_eq!(civ(data.row(b"LEAD", 0)), 27);
	assert!(records::delete(&mut data.clone(), b"RACE", 27, None).is_err());
	records::delete(&mut data, b"BLDG", 1, None).unwrap();
	let city = data.city(CityId(0));
	assert_eq!(city.buildings, [0, 2, 6]);
	assert!(city.walls);
	records::delete(&mut data, b"BLDG", 6, None).unwrap();
	assert!(!data.city(CityId(0)).walls);
	records::delete(&mut data, b"PRTO", 1, Some(2)).unwrap();
	assert_eq!(number(data.row(b"UNIT", 0), 44), 7);
	records::delete(&mut data, b"GOOD", 0, None).unwrap();
	assert_eq!(number(data.row(b"WMAP", 0), 0), 25);
	for (rows, b) in data.rows(b"TILE").iter().zip(before.rows(b"TILE")) {
		assert_eq!(number(rows, 2), (number(b, 2) - 1).max(-1));
		assert_eq!(&rows[6..], &b[6..]);
	}
	change(
		&mut data,
		&view.defaults,
		Topic::Rule(b"RULE"),
		0,
		&[("Level 1 maximum size", Int(3))],
	)
	.unwrap();
	assert_eq!(data.city(CityId(0)).city_level, 1);
	view.apply(&root, data.clone()).unwrap();
	let world = view.world.as_ref().unwrap();
	assert_eq!(
		world.cities[0].owner,
		record_name(b"RACE", 28, before.row(b"RACE", 28))
	);
	let dir = tempfile::tempdir().unwrap();
	let file = dir.path().join("Edited map.biq");
	view.document.save(&file).unwrap();
	with_game(&root, |session| {
		load_in_game(session, &file);
		let scenario = &session.gs.scenario;
		assert_eq!(scenario.cities.as_ref().unwrap()[0].owner, 27);
		assert_eq!(scenario.units.as_ref().unwrap()[0].unit_type, 7);
	});
}

#[test]
#[ignore = "requires Conquests rules"]
fn roster_length_as_random_never_becomes_a_new_civilization() {
	let view = ScenarioView::fresh(&install(), false).unwrap();
	let mut data = rules(&view);
	scenario::resize_players(&mut data, &view.defaults, 3, false).unwrap();
	for (id, civ) in [32, -2, -3].into_iter().enumerate() {
		let edit = data.edit(b"LEAD", id);
		let at = leader_tail(edit) + 16;
		put(edit, at, civ);
	}
	scenario::validate_players(&data).unwrap();
	let fields = Topic::Players.fields(&data, &view.defaults, 0);
	assert_eq!(
		fields
			.iter()
			.find(|f| f.label == "Civilization")
			.unwrap()
			.value
			.int(),
		-2
	);
	assert_eq!(forms::write(&data, &fields).unwrap().bytes(), data.bytes());
	records::duplicate(&mut data, b"RACE", 1, "Danubia", true).unwrap();
	assert_eq!(
		data.rows(b"LEAD")
			.iter()
			.map(|p| civ(p))
			.collect::<Vec<_>>(),
		[-2, -2, -3]
	);
	change(
		&mut data,
		&view.defaults,
		Topic::Players,
		2,
		&[("Civilization", Int(32))],
	)
	.unwrap();
	assert_eq!(civ(data.row(b"LEAD", 2)), 32);
	scenario::validate_players(&data).unwrap();
}

#[test]
#[ignore = "requires installed Conquests rules"]
fn new_rules_start_with_defaults_and_distinct_dependencies() {
	let root = install();
	let mut view = ScenarioView::fresh(&root, true).unwrap();
	let mut data = rules(&view);
	for (tag, label) in [
		(b"CTZN", "Guide"),
		(b"CULT", "Fascinated"),
		(b"DIFF", "Grandmaster"),
		(b"TECH", "Heraldry"),
		(b"GOVT", "Principality"),
		(b"BLDG", "Lantern"),
		(b"GOOD", "Raisins"),
		(b"PRTO", "Adventurer"),
	] {
		let i = records::create(&root, &mut data, tag, label, false).unwrap();
		let row = data.row(tag, i);
		assert_eq!(record_name(tag, i, row), label);
		match tag {
			b"BLDG" => {
				assert_eq!(number(row, 232), 0);
				assert_eq!(number(row, 260), -1);
			}
			b"CULT" => assert_eq!(number(row, 68), 100),
			b"DIFF" => assert_eq!(number(row, 100), 1),
			b"TECH" => assert_eq!(number(row, 68), -1),
			b"GOVT" => {
				for gov in data.rows(b"GOVT") {
					assert_eq!(number(gov, 392), (i + 1) as i32);
				}
			}
			b"GOOD" => assert!(
				data.rows(b"TERR")
					.iter()
					.all(|t| number(t, 0) == (i + 1) as i32 && t[4 + i / 8] & (1 << (i % 8)) == 0)
			),
			b"PRTO" => {
				assert_eq!(roster::availability(&data, i), 0);
				assert_eq!(number(row, 108), 1);
				assert_eq!(number(row, 164), 127);
				assert_eq!(number(row, 180), 0x18001);
				assert_eq!(number(row, 156), -1);
			}
			_ => assert_eq!(number(row, 100), -1),
		}
		let settings = Topic::Rule(tag).fields(&data, &view.defaults, i);
		assert_eq!(
			forms::write(&data, &settings).unwrap().bytes(),
			data.bytes()
		);
	}
	let ordinary = data.clone();
	assert!(records::create(&root, &mut data, b"RACE", "Helvetia", false).is_err());
	assert_eq!(data.bytes(), ordinary.bytes());
	let id = records::create(&root, &mut data, b"RACE", "Helvetia", true).unwrap();
	assert_eq!(id, 32);
	assert_eq!(number(data.row(b"RACE", id), 0), 1);
	for rows in 0..data.rows(b"PRTO").len() {
		assert_eq!(
			roster::availability(&data, rows),
			roster::availability(&ordinary, rows) | (1 << 32)
		);
	}
	let tmp = tempfile::tempdir().unwrap();
	let path = tmp.path().join("Defaults.biq");
	view.apply(&root, ordinary.clone()).unwrap();
	view.apply(&root, data.clone()).unwrap();
	view.save(&root, &path).unwrap();
	view.history(&root, false).unwrap();
	assert_eq!(view.document.data().bytes(), ordinary.bytes());
	let reopened = ScenarioView::load(&root, &path).unwrap();
	assert_eq!(reopened.document.data().bytes(), data.bytes());
	with_fresh_session(&root, |session| {
		load_in_game(session, &path);
		let scenario = &session.gs.scenario;
		assert_eq!(scenario.civilization_count, 33);
		assert_eq!(scenario.difficulty_count, 9);
		assert_eq!(
			scenario.civilizations.as_ref().unwrap()[32]
				.city_names
				.as_ref()
				.unwrap()[0]
				.text
				.view(),
			b"Helvetia"
		);
	});
}

#[test]
#[ignore = "requires installed Conquests rules"]
fn last_supported_improvement_is_number_256() {
	let root = install();
	let view = ScenarioView::fresh(&root, false).unwrap();
	let mut data = rules(&view);
	while data.rows(b"BLDG").len() < 256 {
		let rows = data.rows(b"BLDG").len();
		let name = format!("Workshop {rows}");
		assert_eq!(
			records::duplicate(&mut data, b"BLDG", 1, &name, false).unwrap(),
			rows
		);
	}
	let before = data.bytes();
	assert!(records::create(&root, &mut data, b"BLDG", "Another", false).is_err());
	assert!(records::duplicate(&mut data, b"BLDG", 2, "Market square", false).is_err());
	assert_eq!(data.bytes(), before);
}

#[test]
#[ignore = "requires installed Conquests rules"]
fn restrict_prerequisites_and_preview_both_sides_of_an_era_change() {
	let root = install();
	let mut view = ScenarioView::fresh(&root, true).unwrap();
	let base = rules(&view);
	let era = |i| number(base.row(b"TECH", i), 68);
	let later = (0..base.rows(b"TECH").len())
		.find(|&i| era(i) == 1)
		.unwrap();
	// Iron Working requires Bronze Working.
	let allowed = links::allowed_links(&base, b"TECH", 0);
	assert!(!allowed[0] && !allowed[7] && !allowed[later]);
	assert!(allowed[1]);
	let mut draft = base.clone();
	assert!(records::delete(&mut draft, b"TECH", 0, Some(later)).is_err());
	assert_eq!(draft.bytes(), base.bytes());
	let losses = links::move_advance(&mut draft, 0, 1);
	assert_eq!(
		losses,
		["Iron Working would no longer require Bronze Working."]
	);
	assert_eq!(number(draft.row(b"TECH", 7), 84), -1);
	links::check_graph(&draft, b"TECH").unwrap();

	let mut special = base.clone();
	assert!(links::move_advance(&mut special, 0, -1).is_empty());
	assert!(links::allowed_links(&special, b"TECH", later)[0]);
	assert_eq!(number(special.row(b"TECH", 7), 84), 0);
	let mut middle = base.clone();
	let lost = links::move_advance(&mut middle, 7, 1);
	assert!(lost.contains(&"Iron Working would no longer require Bronze Working.".to_string()));
	assert!(lost.len() > 1);
	for rows in middle.rows(b"TECH") {
		for at in (84..=96).step_by(4) {
			let p = number(rows, at);
			if p >= 0 {
				let era = number(middle.row(b"TECH", p as usize), 68);
				assert!(era < 0 || era == number(rows, 68));
			}
		}
	}
	for tag in [b"PRTO", b"BLDG"] {
		let mut sample = base.clone();
		let at = if tag == b"PRTO" { 116 } else { 140 };
		put(sample.edit(tag, 1), at, 0);
		put(sample.edit(tag, 2), at, 1);
		let choices = links::allowed_links(&sample, tag, 0);
		assert!(!choices[0] && !choices[1] && !choices[2]);
	}
	view.apply(&root, base.clone()).unwrap();
	view.apply(&root, draft.clone()).unwrap();
	view.history(&root, false).unwrap();
	assert_eq!(view.document.data().bytes(), base.bytes());
	view.history(&root, true).unwrap();
	let dir = tempfile::tempdir().unwrap();
	let file = dir.path().join("Eras.biq");
	view.save(&root, &file).unwrap();
	let reopened = ScenarioView::load(&root, &file).unwrap();
	assert_eq!(reopened.document.data().bytes(), draft.bytes());
}

#[test]
#[ignore = "requires Conquests rules"]
fn bonus_resources_cannot_supply_production_requirements() {
	use crate::{links::category::Category, transfer::Import};
	use civ3_game::biq::resource::Resource;
	let view = ScenarioView::fresh(&install(), true).unwrap();
	let original = rules(&view);
	let mut data = original.clone();
	assert!(records::delete(&mut data, b"GOOD", 1, Some(16)).is_err());
	assert_eq!(data.bytes(), original.bytes());
	let changes = Category::Resource
		.apply(&mut data, 1, Resource::BONUS)
		.unwrap();
	assert_eq!(changes.len(), 4);
	assert_eq!(number(data.row(b"GOOD", 1), 60), 0);
	assert_eq!(number(data.row(b"GOOD", 1), 64), 0);
	for (tag, id, key) in [(b"BLDG", 13, 224), (b"TFRM", 4, 72), (b"PRTO", 15, 124)] {
		assert_eq!(number(original.row(tag, id), key), 1);
		assert_eq!(number(data.row(tag, id), key), -1);
		let settings = Topic::Rule(tag).fields(&data, &view.defaults, id);
		let mut checked = false;
		for field in settings
			.iter()
			.filter(|s| s.label.starts_with("Required resource"))
		{
			let forms::Control::Pick(choices) = &field.control else {
				unreachable!()
			};
			assert!(!choices.iter().any(|(i, _)| *i == 1));
			assert!(choices.iter().any(|(i, _)| *i == 0));
			checked = true;
		}
		assert!(checked);
	}
	for positions in [true, false] {
		let partial = Import {
			source: &data,
			selected: &[b"GOOD"],
			positions,
		};
		let err = partial.apply(&original, &view.defaults).err().unwrap();
		assert!(err.to_string().contains("Iron"), "{err}");
		let all = Import {
			selected: &[b"GOOD", b"PRTO", b"BLDG", b"TFRM"],
			..partial
		};
		assert_eq!(
			all.apply(&original, &view.defaults).unwrap().bytes(),
			data.bytes()
		);
	}
}

#[test]
#[ignore = "requires Conquests rules"]
fn player_starting_units_change_types_and_counts_together() {
	let view = ScenarioView::fresh(&install(), false).unwrap();
	let mut data = rules(&view);
	scenario::resize_players(&mut data, &view.defaults, 4, false).unwrap();
	let page = Topic::Players.fields(&data, &view.defaults, 0);
	let field = page.iter().find(|f| f.label == "Unit types").unwrap();
	let forms::Control::Many(choices) = &field.control else {
		unreachable!()
	};
	assert_eq!(choices.len(), 99);
	assert!(!choices.iter().any(|(id, _)| *id == 41));
	change(
		&mut data,
		&view.defaults,
		Topic::Players,
		0,
		&[
			("Settler", Int(0)),
			("Worker", Int(2)),
			("Unit types", List(vec![0, 1, 6])),
		],
	)
	.unwrap();
	assert_eq!(
		scenario::start_units(data.row(b"LEAD", 0)),
		[(1, 2), (6, 1)]
	);
}

#[test]
#[ignore = "requires Conquests rules"]
fn spaceship_parts_keep_buildings_and_clear_obsolete_assignments() {
	use crate::transfer::Import;
	let root = install();
	let mut view = ScenarioView::fresh(&root, true).unwrap();
	let original = rules(&view);
	let defaults = &view.defaults;
	let mut draft = original.clone();
	let topic = Topic::Rule(b"RULE");
	let part = |data: &Biq, i| number(data.row(b"BLDG", i), 212);
	change(
		&mut draft,
		defaults,
		topic,
		0,
		&[
			(forms::SHIP_PARTS, Int(4)),
			("Part 2 needed", Int(3)),
			("Road movement rate", Int(5)),
		],
	)
	.unwrap();
	assert_eq!(array(draft.row(b"RULE", 0), 96), [1, 3, 1, 1]);
	assert_eq!(draft.rows(b"BLDG").len(), original.rows(b"BLDG").len());
	for id in 64..74 {
		let mut expected = original.row(b"BLDG", id).to_vec();
		if id >= 68 {
			put(&mut expected, 212, -1);
		}
		assert_eq!(draft.row(b"BLDG", id), expected);
	}
	for (source, target, tag) in [(&draft, &original, b"RULE"), (&original, &draft, b"BLDG")] {
		let selection = Import {
			source,
			selected: &[tag],
			positions: false,
		};
		let err = selection.apply(target, defaults).err().unwrap();
		assert!(err.to_string().contains("SS Fuel Cells"), "{err}");
		let with_buildings = Import {
			selected: &[b"RULE", b"BLDG"],
			..selection
		};
		assert_eq!(
			with_buildings.apply(target, defaults).unwrap().bytes(),
			source.bytes()
		);
	}
	change(
		&mut draft,
		defaults,
		topic,
		0,
		&[(forms::SHIP_PARTS, Int(8))],
	)
	.unwrap();
	let r = draft.row(b"RULE", 0);
	assert_eq!(array(r, 96), [1, 3, 1, 1, 0, 0, 0, 0]);
	assert_eq!(part(&draft, 68), -1);
	change(
		&mut draft,
		defaults,
		topic,
		0,
		&[(forms::SHIP_PARTS, Int(0))],
	)
	.unwrap();
	assert!(links::removed_parts(&draft, 0).next().is_none());
	view.apply(&root, original.clone()).unwrap();
	view.apply(&root, draft.clone()).unwrap();
	view.history(&root, false).unwrap();
	assert_eq!(view.document.data().bytes(), original.bytes());
	view.history(&root, true).unwrap();
	let dir = tempfile::tempdir().unwrap();
	let path = dir.path().join("No spacecraft.biq");
	view.save(&root, &path).unwrap();
	assert_eq!(Document::open(&path).unwrap().data().bytes(), draft.bytes());
}

#[test]
#[ignore = "requires Conquests rules"]
fn only_great_wonders_grant_buildings() {
	use links::category::Category;
	let view = ScenarioView::fresh(&install(), true).unwrap();
	let mut data = rules(&view);
	let topic = Topic::Rule(b"BLDG");
	let id = 36;
	let has_grant = |data: &Biq| {
		topic
			.fields(data, &view.defaults, id)
			.iter()
			.any(|f| f.label == "Gain in every city")
	};
	assert!(has_grant(&data));
	change(
		&mut data,
		&view.defaults,
		topic,
		id,
		&[
			("Doubles happiness of", Int(3)),
			("Gain in every city", Int(1)),
		],
	)
	.unwrap();
	let mut expected = data.row(b"BLDG", id).to_vec();
	let flags = number(&expected, 236);
	for at in [128, 132, 136] {
		assert!(number(&expected, at) >= 0);
		put(&mut expected, at, -1);
	}
	for category in [0, 2] {
		let mut other = data.clone();
		let effects = Category::Building.apply(&mut other, id, category).unwrap();
		assert_eq!(effects.len(), 3);
		assert!(!has_grant(&other));
		put(&mut expected, 236, flags & !12 | category << 2);
		assert_eq!(other.row(b"BLDG", id), expected);
	}
	let effects = Category::Part.apply(&mut data, id, 2).unwrap();
	assert_eq!(effects.len(), 4);
	assert!(!has_grant(&data));
	put(&mut expected, 236, flags & !12);
	put(&mut expected, 212, 2);
	assert_eq!(data.row(b"BLDG", id), expected);
	let effects = Category::Building.apply(&mut data, id, 1).unwrap();
	assert_eq!(effects.len(), 1);
	assert!(has_grant(&data));
	put(&mut expected, 236, flags);
	put(&mut expected, 212, -1);
	assert_eq!(data.row(b"BLDG", id), expected);
}

#[test]
#[ignore = "requires Napoleonic Europe"]
fn replacing_a_civilization_cannot_create_a_second_capital() {
	let root = install();
	let mut data = rules(
		&ScenarioView::load(
			&root,
			&root.join("Conquests/Conquests/8 Napoleonic Europe.biq"),
		)
		.unwrap(),
	);
	let before = data.bytes();
	let error = records::delete(&mut data, b"RACE", 4, Some(5))
		.unwrap_err()
		.to_string();
	assert!(
		error.contains("Paris") && error.contains("London"),
		"{error}"
	);
	assert_eq!(data.bytes(), before);
}

#[test]
#[ignore = "requires Conquests rules"]
fn only_the_bits_used_by_resources_change_when_the_list_grows_or_shrinks() {
	let root = install();
	let mut data = rules(&ScenarioView::fresh(&root, true).unwrap());
	assert_eq!(data.rows(b"GOOD").len(), 26);
	data.edit(b"TERR", 0)[7] = 0xff;
	let tail = data.row(b"TERR", 0)[8..].to_vec();
	for (i, expected) in (26..=32).zip([0xfb, 0xf3, 0xe3, 0xc3, 0x83, 3, 3]) {
		let id =
			records::create(&root, &mut data, b"GOOD", &format!("Mineral {i}"), false).unwrap();
		assert_eq!(id, i);
		let row = data.row(b"TERR", 0);
		assert_eq!(row[7], expected);
		assert_eq!(&row[4 + (i + 1).div_ceil(8)..], &tail);
	}
	for i in (26..=32).rev() {
		data.edit(b"TERR", 0)[4 + i / 8] |= 1 << (i % 8);
		records::delete(&mut data, b"GOOD", i, None).unwrap();
		let row = data.row(b"TERR", 0);
		assert_eq!(row[7], 3);
		assert_eq!(&row[4 + i.div_ceil(8)..], &tail);
	}
}

#[test]
#[ignore = "requires Conquests rules"]
fn reset_keeps_both_starting_groups_of_the_same_unit_editable() {
	let view = ScenarioView::fresh(&install(), true).unwrap();
	let mut data = rules(&view);
	change(
		&mut data,
		&view.defaults,
		Topic::Rule(b"RULE"),
		0,
		&[("Second starting unit", Int(0))],
	)
	.unwrap();
	scenario::resize_players(&mut data, &view.defaults, 4, true).unwrap();
	assert_eq!(
		scenario::start_units(data.row(b"LEAD", 0)),
		[(0, 1), (0, 1)]
	);
	let page = Topic::Players.fields(&data, &view.defaults, 0);
	let field = page.iter().find(|f| f.label == "Initial era").unwrap();
	let forms::Control::Pick(eras) = &field.control else {
		unreachable!()
	};
	assert_eq!(eras.last().unwrap(), &(4, "Future Era".to_string()));
	let types = page.iter().find(|f| f.label == "Unit types").unwrap();
	assert_eq!(types.value, List(vec![0]));
	change(
		&mut data,
		&view.defaults,
		Topic::Players,
		0,
		&[
			("Settler · group 2", Int(3)),
			("Unit types", List(vec![0, 1])),
		],
	)
	.unwrap();
	assert_eq!(
		scenario::start_units(data.row(b"LEAD", 0)),
		[(0, 1), (0, 3), (1, 1)]
	);
	let old = data.clone();
	let extra = records::duplicate(&mut data, b"PRTO", 0, "Founder", false).unwrap();
	records::delete(&mut data, b"PRTO", extra, None).unwrap();
	assert_eq!(data.rows(b"LEAD"), old.rows(b"LEAD"));
	change(
		&mut data,
		&view.defaults,
		Topic::Players,
		0,
		&[
			("Settler · group 1", Int(0)),
			("Settler · group 2", Int(4)),
			("Worker", Int(0)),
			("Unit types", List(vec![0, 1, 6])),
		],
	)
	.unwrap();
	assert_eq!(
		scenario::start_units(data.row(b"LEAD", 0)),
		[(0, 4), (6, 1)]
	);
}

#[test]
#[ignore = "requires Conquests rules"]
fn reindex_keeps_repeated_uses_and_combines_replacements() {
	let view = ScenarioView::fresh(&install(), true).unwrap();
	let mut data = rules(&view);
	scenario::resize_players(&mut data, &view.defaults, 3, true).unwrap();
	let player = data.edit(b"LEAD", 0);
	let at = after(player, 48, 8) + 4;
	crate::catalog::set_array(player, at, &[7, 7, 9, 10]);
	let uses = links::references(&data, b"TECH", 7).unwrap();
	assert!(uses.contains(&(b"LEAD", vec![0])));
	records::delete(&mut data, b"TECH", 6, None).unwrap();
	assert_eq!(array(data.row(b"LEAD", 0), at), [6, 6, 8, 9]);
	links::Reindex {
		target: b"TECH",
		ids: (0..10).map(|id| if id == 8 { 6 } else { id }).collect(),
		count: 10,
		unmatched: links::Unmatched::Reject,
	}
	.apply(&mut data, |tag| tag == b"LEAD")
	.unwrap();
	assert_eq!(array(data.row(b"LEAD", 0), at), [6, 6, 9]);
}
