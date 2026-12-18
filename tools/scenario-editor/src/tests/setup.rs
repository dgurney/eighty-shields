use super::*;
use crate::{
	biq::{Biq, number, put},
	forms::{self, Topic, Value},
	scenario::{self, validate_players},
};
use anyhow::Result;

pub(super) fn change(
	data: &mut Biq,
	defaults: &Biq,
	topic: Topic,
	id: usize,
	changes: &[(&str, Value)],
) -> Result<()> {
	let mut settings = topic.fields(data, defaults, id);
	for (label, value) in changes {
		let setting = settings
			.iter_mut()
			.find(|f| f.label == *label)
			.unwrap_or_else(|| panic!("Missing {topic:?} field {label}"));
		setting.value = value.clone();
	}
	*data = forms::write(data, &settings)?;
	Ok(())
}

#[test]
#[ignore = "requires Conquests rules"]
fn setup_pages_round_trip_together() {
	use Value::*;
	let root = install();
	let mut view = ScenarioView::fresh(&root, false).unwrap();
	let defaults = &view.defaults;
	let original = view.document.data().clone();
	let mut data = original.clone();
	change(
		&mut data,
		defaults,
		Topic::Scenario,
		0,
		&[
			("Title", Text("Far north".into())),
			("Description", Text("Northern Åbo".into())),
			("Search folders", Text("First\nSecond".into())),
			("Player slots", Int(4)),
			("Debug mode", Int(1)),
			("Automatically place king units", Int(0)),
			("Reveal entire map", Int(1)),
			("Retain culture on capture", Int(1)),
			("Let players choose game rules", Int(0)),
			("Scientific leaders", Int(1)),
			("Record campaign victories", Int(1)),
			("Use Fantasy artwork and music", Int(1)),
			("Cultural conversions", Int(1)),
		],
	)
	.unwrap();
	change(
		&mut data,
		defaults,
		Topic::Alliances,
		0,
		&[
			("Alliance 1", Text("Northern Union".into())),
			("Rome", Int(1)),
			("Egypt", Int(2)),
			("Alliance 1 vs. Alliance 2", Int(1)),
			("Victory type", Int(1)),
		],
	)
	.unwrap();
	change(
		&mut data,
		defaults,
		Topic::Scenario,
		0,
		&[("Playable civilizations", List(vec![2, 6, 1, 7]))],
	)
	.unwrap();
	change(
		&mut data,
		defaults,
		Topic::Calendar,
		0,
		&[
			("Start year", Int(-2300)),
			("Month", Int(2)),
			("Week", Int(7)),
			("Period 5 · units per turn", Int(14)),
			("Base time", Int(39)),
			("Per unit", Int(7)),
			("Per city", Int(2)),
		],
	)
	.unwrap();
	change(
		&mut data,
		defaults,
		Topic::Victory,
		0,
		&[
			("Let players choose victory conditions", Int(0)),
			("Cultural", Int(1)),
			("Wonder", Int(1)),
			("Victory points", Int(67000)),
			("City conquest × population", Int(221)),
			("Anyone can capture any flag", Int(1)),
			("Respawn flag units on capture", Int(0)),
			("Gold for capture", Int(39)),
		],
	)
	.unwrap();
	change(
		&mut data,
		defaults,
		Topic::Disasters,
		0,
		&[
			("Permit plagues", Int(1)),
			("Plague name", Text("Fever".into())),
			("Earliest start", Int(-105)),
			("Variance", Int(90)),
			("Strength", Int(78)),
			("Maximum eruption period", Int(1200)),
		],
	)
	.unwrap();
	change(
		&mut data,
		defaults,
		Topic::Players,
		0,
		&[
			("Civilization", Int(1)),
			("Government", Int(3)),
			("Initial era", Int(1)),
			("Treasury", Int(533)),
			("Override civilization defaults", Int(1)),
			("Leader name", Text("Livia".into())),
			("Leader gender", Int(1)),
			("Team color", Int(12)),
			("Free advances", List(vec![2, 5, 7])),
			("Settler", Int(3)),
			("Unit types", List(vec![0, 6])),
			("Start with embassies", Int(1)),
			("Skip first turn", Int(1)),
		],
	)
	.unwrap();
	change(
		&mut data,
		defaults,
		Topic::Players,
		1,
		&[("Civilization", Int(-2)), ("Initial era", Int(4))],
	)
	.unwrap();
	validate_players(&data).unwrap();
	let mut invalid = data.clone();
	change(
		&mut invalid,
		defaults,
		Topic::Players,
		1,
		&[("Civilization", Int(1))],
	)
	.unwrap();
	assert!(validate_players(&invalid).is_err());
	assert!(
		change(
			&mut invalid,
			defaults,
			Topic::Scenario,
			0,
			&[("Title", Text("✕".into()))]
		)
		.is_err()
	);
	view.apply(&root, data.clone()).unwrap();
	let dir = tempfile::tempdir().unwrap();
	let path = dir.path().join("Setup.biq");
	view.document.save(&path).unwrap();
	view.history(&root, false).unwrap();
	assert_eq!(view.document.data().bytes(), original.bytes());
	view.history(&root, true).unwrap();
	assert_eq!(view.document.data().bytes(), data.bytes());
	assert_eq!(Document::open(&path).unwrap().data().bytes(), data.bytes());
	with_game(&root, |session| {
		load_in_game(session, &path);
		let scenario = &session.gs.scenario;
		assert_eq!(scenario.version.title.view(), b"Far north");
		assert_eq!(scenario.version.description.view(), b"Northern \xc5bo");
		let game_setup = &scenario.game_setup;
		assert_eq!(game_setup.search_folders.view(), b"First;Second");
		assert_eq!((game_setup.campaign, game_setup.fantasy_mode), (1, 1));
		assert_eq!(game_setup.rules, 0x581df);
		assert_eq!(
			(
				game_setup.debug_mode,
				game_setup.auto_place_kings,
				game_setup.map_visible,
				game_setup.retain_culture
			),
			(1, 0, 1, 1)
		);
		assert_eq!(game_setup.alliance_names[1].view(), b"Northern Union");
		assert_eq!(
			(
				game_setup.civ_alliance(1),
				game_setup.civ_alliance(2),
				game_setup.alliance_victory_type
			),
			(1, 2, 1)
		);
		assert_eq!(
			(
				game_setup.alliance_wars[1][2],
				game_setup.alliance_wars[2][1]
			),
			(1, 1)
		);
		assert_eq!(
			(
				game_setup.start_year,
				game_setup.start_month,
				game_setup.start_week,
				game_setup.time_units_per_turn[4]
			),
			(-2300, 2, 7, 14)
		);
		assert_eq!(
			(
				game_setup.mp_base_time,
				game_setup.mp_unit_time,
				game_setup.mp_city_time
			),
			(39, 7, 2)
		);
		assert_eq!(
			(
				game_setup.victory_point_limit,
				game_setup.city_conquest_vp,
				game_setup.capture_any_flag,
				game_setup.respawn_flag_units,
				game_setup.gold_for_capture
			),
			(67000, 221, 1, 0, 39)
		);
		assert_eq!(game_setup.plague_name.view(), b"Fever");
		assert_eq!(
			(
				game_setup.permit_plagues,
				game_setup.plague_earliest_start,
				game_setup.plague_variation,
				game_setup.plague_strength,
				game_setup.eruption_period
			),
			(1, -105, 90, 78, 1200)
		);
		let players = scenario.leaders.as_deref().unwrap();
		assert_eq!(players.len(), 4);
		let leader = &players[0];
		assert_eq!(leader.name.view(), b"Livia");
		assert_eq!(
			(
				leader.civ,
				leader.gender,
				leader.color,
				leader.government,
				leader.initial_era,
				leader.start_cash
			),
			(1, 1, 12, 3, 1, 533)
		);
		assert_eq!(
			(
				leader.custom_civ_data,
				leader.skip_first_turn,
				leader.start_embassies
			),
			(1, 1, 1)
		);
		assert_eq!(leader.start_techs.as_deref().unwrap(), [2, 5, 7]);
		let units = leader.start_units.as_ref().unwrap();
		assert_eq!(
			(
				units[0].unit_type,
				units[0].count,
				units[1].unit_type,
				units[1].count
			),
			(0, 3, 6, 1)
		);
		assert_eq!((players[1].civ, players[2].civ), (-2, -3));
		assert_eq!(players[1].initial_era, 4);
	});
}

#[test]
#[ignore = "requires installed scenarios"]
fn older_settings_are_only_extended_on_demand() {
	let root = install();
	let view = ScenarioView::load(
		&root,
		&root.join("Conquests/Conquests/8 Napoleonic Europe.biq"),
	)
	.unwrap();
	let mut data = view.document.data().clone();
	let defaults = &view.defaults;
	let len = data.row(b"GAME", 0).len();
	for &(topic, _) in forms::SETUP {
		let settings = topic.fields(&data, defaults, 0);
		assert_eq!(
			forms::write(&data, &settings).unwrap().bytes(),
			data.bytes()
		);
	}
	change(
		&mut data,
		defaults,
		Topic::Scenario,
		0,
		&[("Title", Value::Text("Europe".into()))],
	)
	.unwrap();
	assert_eq!(number(data.row(b"VER#", 0), 12), 6);
	assert_eq!(data.row(b"GAME", 0), view.document.data().row(b"GAME", 0));
	let mut copy = data.clone();
	change(
		&mut copy,
		defaults,
		Topic::Scenario,
		0,
		&[("Scientific leaders", Value::Int(0))],
	)
	.unwrap();
	assert_eq!(number(copy.row(b"VER#", 0), 12), 8);
	assert_eq!(copy.row(b"GAME", 0).len(), len + 12);
	change(
		&mut data,
		defaults,
		Topic::Calendar,
		0,
		&[("Per unit", Value::Int(19))],
	)
	.unwrap();
	assert_eq!(number(data.row(b"VER#", 0), 12), 8);
	assert_eq!(data.row(b"GAME", 0).len(), len + 12);
	let dir = tempfile::tempdir().unwrap();
	let path = dir.path().join("Timers.biq");
	fs::write(&path, data.bytes()).unwrap();
	with_game(&root, |session| {
		load_in_game(session, &path);
		let game_setup = &session.gs.scenario.game_setup;
		assert_eq!(
			(
				game_setup.mp_base_time,
				game_setup.mp_city_time,
				game_setup.mp_unit_time
			),
			(24, 3, 19)
		);
		assert_ne!(game_setup.rules & 0x40000, 0);
	});
}
#[test]
#[ignore = "requires installed scenarios"]
fn removing_player_slots_cannot_strand_objects() {
	let root = install();
	let view = ScenarioView::load(
		&root,
		&root.join("Conquests/Conquests/8 Napoleonic Europe.biq"),
	)
	.unwrap();
	let mut data = view.document.data().clone();
	let unit = data.edit(b"UNIT", 0);
	put(unit, 32, 3);
	put(unit, 40, 11);
	let before = data.bytes();
	assert!(scenario::resize_players(&mut data, &view.defaults, 10, false).is_err());
	assert_eq!(data.bytes(), before);
}

#[test]
#[ignore = "requires installed rules"]
fn preserve_existing_manual_breaks_and_present_folders_in_search_order() {
	let root = install();
	let view = ScenarioView::fresh(&root, false).unwrap();
	let mut data = view.document.data().clone();
	data.edit(b"VER#", 0)[16..21].copy_from_slice(b"A\r\nB\0");
	let mut fields = Topic::Scenario.fields(&data, &view.defaults, 0);
	let description = fields
		.iter_mut()
		.find(|f| f.label == "Description")
		.unwrap();
	description.read_input("A\nB").unwrap();
	assert!(!description.changed());
	assert!(description.read_input("A\nB\nC").is_err());
	let folders = fields
		.iter_mut()
		.find(|f| f.label == "Search folders")
		.unwrap();
	folders
		.read_input("First Pack\n Second Pack;Third\n")
		.unwrap();
	let updated = forms::write(&data, &fields).unwrap();
	assert_eq!(updated.row(b"VER#", 0), data.row(b"VER#", 0));
	let reopened = Topic::Scenario.fields(&updated, &view.defaults, 0);
	let folders = reopened
		.iter()
		.find(|f| f.label == "Search folders")
		.unwrap();
	assert_eq!(folders.value.text(), "First Pack\nSecond Pack\nThird");
	assert_eq!(
		forms::write(&updated, &reopened).unwrap().bytes(),
		updated.bytes()
	);
}

#[test]
#[ignore = "requires Conquests rules"]
fn inherited_choices_and_empty_victory_lists_are_distinct() {
	use crate::catalog::after;
	use Value::*;
	let root = install();
	let view = ScenarioView::fresh(&root, false).unwrap();
	let defaults = &view.defaults;
	let original = view.document.data();
	let state = |data: &Biq| {
		let row = data.row(b"GAME", 0);
		(
			number(row, 0),
			number(row, 4),
			number(row, after(row, 8, 4)),
		)
	};
	assert_eq!(state(original), (1, 1, 0));
	for (page, label, expected) in [
		(
			Topic::Scenario,
			"Let players choose game rules",
			(0, 1, 0x81c0),
		),
		(
			Topic::Victory,
			"Let players choose victory conditions",
			(1, 0, 0x1f),
		),
	] {
		let mut draft = original.clone();
		change(&mut draft, defaults, page, 0, &[(label, Int(0))]).unwrap();
		assert_eq!(state(&draft), expected);
		change(&mut draft, defaults, page, 0, &[(label, Int(1))]).unwrap();
		assert_eq!(draft.bytes(), original.bytes());
	}
	let mut draft = original.clone();
	change(
		&mut draft,
		defaults,
		Topic::Victory,
		0,
		&[
			("Let players choose victory conditions", Int(0)),
			("Domination", Int(0)),
			("Space race", Int(0)),
			("Diplomatic", Int(0)),
			("Conquest", Int(0)),
			("Cultural", Int(0)),
		],
	)
	.unwrap();
	assert_eq!(state(&draft), (1, 0, 0));
	let choices = Topic::Victory.fields(&draft, defaults, 0);
	assert!(
		choices
			.iter()
			.filter(|f| f.group == "Victory conditions")
			.all(|f| f.value == Int(0))
	);
	let mut fields = Topic::Scenario.fields(&draft, defaults, 0);
	let toggle = |fields: &mut [forms::Setting], label: &str| {
		let index = fields.iter().position(|f| f.label == label).unwrap();
		fields[index].value = Int(1 - fields[index].value.int());
		forms::link_options(Topic::Scenario, fields, index)
	};
	assert!(toggle(&mut fields, "Regicide").is_some());
	assert_eq!(
		state(&forms::write(&draft, &fields).unwrap()),
		(0, 0, 0x89c0)
	);
	toggle(&mut fields, "Let players choose game rules");
	assert_eq!(
		forms::write(&draft, &fields).unwrap().bytes(),
		draft.bytes()
	);
	let edit = draft.edit(b"GAME", 0);
	let t = after(edit, 8, 4);
	put(edit, t, 0x40020);
	change(
		&mut draft,
		defaults,
		Topic::Scenario,
		0,
		&[
			("Playable civilizations", List(vec![1, 2, 3, 4])),
			("Let players choose game rules", Int(0)),
			("Accelerated production", Int(1)),
		],
	)
	.unwrap();
	assert_eq!(state(&draft), (0, 0, 0x483e0));
}
