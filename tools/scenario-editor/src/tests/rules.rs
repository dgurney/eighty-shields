use super::setup::change;
use super::*;
use crate::{
	biq::{Biq, number},
	catalog::after,
	forms::{self, Topic, Value::*},
};

#[test]
#[ignore = "requires Conquests rules"]
fn edit_all_rules_and_load_them_in_game() {
	let root = install();
	let mut view = ScenarioView::fresh(&root, true).unwrap();
	let original = view.document.data().clone();
	let defaults = &view.defaults;
	let mut data = original.clone();
	for tag in forms::rule_tags() {
		data.copy_section(defaults, tag);
	}
	let mut set = |tag, id, fields: &[(&str, forms::Value)]| {
		change(&mut data, defaults, Topic::Rule(tag), id, fields).unwrap()
	};
	set(
		b"RULE",
		0,
		&[
			("Road movement rate", Int(9)),
			("Part 2 needed", Int(3)),
			("Upgrade cost per shield", Int(12)),
			("Number of different parts", Int(12)),
			("Cultural levels", Text("First\nSecond\nThird".into())),
		],
	);
	set(
		b"CTZN",
		1,
		&[("Taxes", Int(4)), ("Plural name", Text("Makers".into()))],
	);
	set(
		b"CULT",
		0,
		&[
			("Culture ratio · numerator", Int(7)),
			("Culture ratio · denominator", Int(2)),
		],
	);
	set(
		b"DIFF",
		1,
		&[
			("Extra support per city", Int(7)),
			("AI to AI trade rate (%)", Int(173)),
		],
	);
	set(b"ERAS", 0, &[("Researcher 4", Text("Inventors".into()))]);
	set(b"ESPN", 1, &[("Spies", Int(0)), ("Base cost", Int(718))]);
	set(b"EXPR", 2, &[("Base hit points", Int(6))]);
	set(
		b"FLAV",
		0,
		&[("Name", Text("Militant".into())), ("Flavor2 (%)", Int(81))],
	);
	set(
		b"GOOD",
		0,
		&[("Resource type", Int(1)), ("Commerce", Int(5))],
	);
	set(
		b"GOVT",
		2,
		&[
			("Worker rate", Int(5)),
			("Resistance vs. Republic", Int(19)),
			("Feminine form 1", Text("Lady".into())),
			("Forced resettlement", Int(1)),
		],
	);
	set(
		b"RACE",
		1,
		&[
			("City names", Text("Åbo\nBorgå".into())),
			("Military leaders", Text("Marcus".into())),
			("Diplomacy text", Int(1)),
			("Scientific leaders", Text("One\nTwo".into())),
			("Default color", Int(24)),
			("King unit", Int(79)),
			("Agricultural", Int(1)),
			("Build often", List(vec![1, 14])),
			("Leader name", Text("Octavian".into())),
			("Flavors", List(vec![6])),
		],
	);
	set(
		b"TECH",
		0,
		&[
			("Cost", Int(49)),
			("Enables bridges", Int(1)),
			("Prerequisite 1", Int(2)),
			("Flavors", List(vec![4, 5])),
		],
	);
	set(
		b"BLDG",
		2,
		&[
			("Cost (tens of shields)", Int(55)),
			("Required resource 1", Int(4)),
			("Tourist attraction", Int(1)),
			("Produces units", Int(1)),
			("Unit produced", Int(6)),
			("Turns between units", Int(9)),
		],
	);
	set(
		b"TERR",
		0,
		&[
			("Food", Int(4)),
			("Landmark mining · shields", Int(7)),
			("Impassable by wheeled units", Int(1)),
			("Causes disease", Int(1)),
			("Possible resources", List(vec![1, 4, 13])),
		],
	);
	set(
		b"PRTO",
		1,
		&[
			("Shield cost", Int(27)),
			("Worker strength (%)", Int(155)),
			("Air defense", Int(12)),
			("Stealth attack targets", List(vec![1, 3, 7])),
			("Enslave results in", Int(6)),
			("Legal building telepads", List(vec![1, 2])),
			("Legal unit telepads", List(vec![7])),
			("Available to", List(vec![1, 12, 31])),
			("Ignore movement cost", List(vec![5, 7])),
		],
	);
	set(
		b"TFRM",
		0,
		&[
			("Turns to complete", Int(8)),
			("Required resource 2", Int(5)),
		],
	);
	set(b"WSIZ", 0, &[("Width", Int(86)), ("Height", Int(82))]);
	let dir = tempfile::tempdir().unwrap();
	let path = dir.path().join("Custom rules.biq");
	view.apply(&root, data.clone()).unwrap();
	view.document.save(&path).unwrap();
	view.history(&root, false).unwrap();
	assert_eq!(view.document.data().bytes(), original.bytes());
	view.history(&root, true).unwrap();
	let saved = Biq::read(&fs::read(&path).unwrap()).unwrap();
	assert_eq!(saved.bytes(), data.bytes());
	let rule = saved.row(b"RULE", 0);
	assert_eq!(number(rule, 104), 3);
	assert_eq!(
		number(rule, after(rule, after(rule, 96, 4) + 160, 64) + 28),
		12
	);
	with_game(&root, |session| {
		load_in_game(session, &path);
		let scenario = &session.gs.scenario;
		assert_eq!(scenario.rules.road_movement_rate, 9);
		assert_eq!(scenario.rules.spaceship_part_count, 12);
		assert_eq!(scenario.citizens.as_ref().unwrap()[1].tax, 4);
		assert_eq!(scenario.cultures.as_ref().unwrap()[0].ratio_percent, 350);
		let d = &scenario.difficulties.as_ref().unwrap()[1];
		assert_eq!((d.bonus_per_city, d.ai_trade_rate), (7, 173));
		assert_eq!(scenario.eras.as_ref().unwrap()[0].wise_men_name_count, 4);
		let mission = &scenario.espionage.as_ref().unwrap()[1];
		assert_eq!((mission.performed_by, mission.base_cost), (1, 718));
		assert_eq!(scenario.experience.as_ref().unwrap()[2].base_hit_points, 6);
		let flavor = &scenario.flavors.as_ref().unwrap().flavors.first[0];
		assert_eq!(flavor.name.view(), b"Militant");
		assert_eq!(flavor.relations.first.as_ref().unwrap()[1], 81);
		let resource = &scenario.resources.as_ref().unwrap()[0];
		assert_eq!((resource.r#type, resource.commerce), (1, 5));
		let g = &scenario.governments.as_ref().unwrap()[2];
		assert_eq!((g.worker_rate, g.force_resettlement), (5, 1));
		assert_eq!(g.relations.as_ref().unwrap()[4].resistance_modifier, 19);
		assert_eq!(g.ruler_titles[0][1].view(), b"Lady");
		let race = &scenario.civilizations.as_ref().unwrap()[1];
		assert_eq!(
			(
				race.city_name_count,
				race.military_leader_count,
				race.scientific_leader_count
			),
			(2, 1, 2)
		);
		assert_eq!(race.leader_name.view(), b"Octavian");
		assert_eq!(race.diplomacy_text, 1);
		assert_eq!(
			(
				race.default_colour,
				race.king_unit,
				race.traits,
				race.build_often,
				race.flavours
			),
			(24, 79, 67, 16386, 64)
		);
		let tech = &scenario.techs.as_ref().unwrap()[0];
		assert_eq!(
			(tech.cost, tech.flags, tech.prerequisites[0], tech.flavours),
			(49, 4, 2, 48)
		);
		let building = &scenario.buildings.as_ref().unwrap()[2];
		assert_eq!(
			(
				building.cost,
				building.required_resources[0],
				building.unit_produced,
				building.unit_frequency
			),
			(55, 4, 6, 9)
		);
		assert_ne!(building.wonder_flags & (1 << 17), 0);
		let t = &scenario.terrains.as_ref().unwrap()[0];
		assert_eq!(
			(
				t.food,
				t.landmark_mining_bonus,
				t.impassable_by_wheeled,
				t.causes_disease()
			),
			(4, 7, 1, true)
		);
		assert_eq!(t.resource_bits.as_ref().unwrap()[..2], [18, 32]);
		let u = &scenario.unit_types.as_ref().unwrap()[1];
		assert_eq!(
			(
				u.shield_cost,
				u.worker_strength.get(),
				u.air_defence,
				u.enslave_results_in
			),
			(27, 1.55, 12, 6)
		);
		assert_eq!(
			(
				u.stealth_targets.count,
				u.building_telepads.count,
				u.unit_telepads.count
			),
			(3, 2, 1)
		);
		assert_eq!(u.available_to, 0x80001002);
		assert_eq!(u.ignore_movement_cost[7], 1);
		let job = &scenario.worker_jobs.as_ref().unwrap()[0];
		assert_eq!((job.turns, job.required_resources[1]), (8, 5));
		let world = &scenario.world_sizes.as_ref().unwrap()[0];
		assert_eq!((world.width, world.height), (86, 82));
	});
}

#[test]
#[ignore = "requires Conquests rules"]
fn related_orders_follow_actions_and_strategy() {
	use crate::{biq::put, records, strategy};
	let root = install();
	let view = ScenarioView::fresh(&root, false).unwrap();
	let defaults = &view.defaults;
	let mut edited = defaults.clone();
	let tag = b"PRTO";
	let units = Topic::Rule(tag);
	for (i, row) in defaults.rows(tag).iter().enumerate() {
		for role in 0..strategy::NAMES.len() {
			if number(row, 136) & (1 << role) != 0 {
				assert!(
					strategy::missing(row, role).is_empty(),
					"Unit {i}, strategy {role}"
				);
			}
		}
	}
	change(
		&mut edited,
		defaults,
		units,
		0,
		&[
			("Go to", Int(0)),
			("Sentry", Int(0)),
			("Load", Int(0)),
			("Build road", Int(1)),
		],
	)
	.unwrap();
	assert!(
		strategy::conflict(defaults, &edited, 0)
			.unwrap()
			.contains("Load")
	);
	change(
		&mut edited,
		defaults,
		units,
		0,
		&[("AI strategies", List(vec![]))],
	)
	.unwrap();
	assert!(strategy::conflict(defaults, &edited, 0).is_none());
	assert_eq!(number(edited.row(tag, 0), 180), 0x10028);
	change(&mut edited, defaults, units, 0, &[("Build colony", Int(1))]).unwrap();
	assert_eq!(number(edited.row(tag, 0), 180), 0x1002c);
	change(
		&mut edited,
		defaults,
		units,
		1,
		&[("Automate", Int(0)), ("AI strategies", List(vec![]))],
	)
	.unwrap();
	assert_eq!(number(edited.row(tag, 1), 180), 0x183fd);
	for (id, order, expected) in [
		(2, "Build colony", 0x18001),
		(3, "Build railroad", 0x18011),
		(4, "Clear forest", 0x18081),
		(5, "Clear jungle", 0x18101),
		(6, "Clear pollution", 0x18201),
		(7, "Automate", 0x1c001),
		(8, "Irrigate", 0x18041),
		(9, "Bombard", 0x18003),
		(10, "Precision bombing", 0x1a001),
		(11, "Bombing", 0x19001),
	] {
		change(&mut edited, defaults, units, id, &[(order, Int(1))]).unwrap();
		assert_eq!(number(edited.row(tag, id), 180), expected, "{order}");
	}
	let mut actions: Vec<_> = strategy::WORKER_ACTIONS
		.iter()
		.map(|name| (*name, Int(1)))
		.collect();
	actions.push(("AI strategies", List(vec![0, 1, 12])));
	change(&mut edited, defaults, units, 16, &actions).unwrap();
	let copies = records::variants(&edited, 16);
	assert_eq!(copies.len(), 2);
	for unit in std::iter::once(16).chain(copies) {
		assert_eq!(number(edited.row(tag, unit), 180), 0x1cffd);
	}
	// Editing one order must not normalize other authored command bits.
	put(edited.edit(tag, 2), 180, 0x48000000);
	change(
		&mut edited,
		defaults,
		units,
		2,
		&[("Go to", Int(0)), ("Rebase", Int(1))],
	)
	.unwrap();
	assert_eq!(number(edited.row(tag, 2), 180), 0x48000000);
}

#[test]
#[ignore = "requires Conquests rules"]
fn edit_signed_values_and_enforce_editor_limits() {
	let view = ScenarioView::fresh(&install(), true).unwrap();
	let mut data = crate::transfer::resolved(view.document.data(), &view.defaults);
	for (topic, label, min, max) in [
		(Topic::Rule(b"CTZN"), "Construction", -10, 10),
		(Topic::Rule(b"GOOD"), "Food", -25, 25),
		(Topic::Rule(b"TECH"), "X position", -5000, 5000),
		(Topic::Rule(b"RULE"), "Golden age duration", 0, 100),
		(Topic::Rule(b"RULE"), "Future tech cost", 0, 1000),
		(Topic::Rule(b"RULE"), "Border factor", 1, 100),
		(Topic::Rule(b"WSIZ"), "Technology rate", 0, 1000),
		(Topic::Rule(b"GOVT"), "Free units per town", -100, 100),
		(Topic::Rule(b"TERR"), "Movement cost", 0, 1000),
		(Topic::Rule(b"TERR"), "Defense bonus (%)", -100, 1000),
		(
			Topic::Rule(b"TERR"),
			"Landmark defense bonus (%)",
			-100,
			1000,
		),
		(Topic::Victory, "Population for domination (%)", 15, 100),
		(Topic::Victory, "Victory points", 1000, 1000000),
		(Topic::Calendar, "Base time", 0, 100),
		(Topic::Disasters, "Grace period", 1, 1000),
	] {
		let mut fields = topic.fields(&data, &view.defaults, 0);
		let field = fields.iter_mut().find(|f| f.label == label).unwrap();
		assert!(field.read_input(&(min - 1).to_string()).is_err(), "{label}");
		assert!(field.read_input(&(max + 1).to_string()).is_err(), "{label}");
		for v in [max, min] {
			field.read_input(&v.to_string()).unwrap();
			assert_eq!(field.value, Int(v));
		}
		data = forms::write(&data, &fields).unwrap();
		let fields = topic.fields(&data, &view.defaults, 0);
		assert_eq!(
			fields.iter().find(|f| f.label == label).unwrap().value,
			Int(min)
		);
	}
	let fields = Topic::Rule(b"WSIZ").fields(&data, &view.defaults, 0);
	let width = fields.iter().find(|f| f.label == "Width").unwrap();
	for (old, step, expected) in [
		(16, -1, 16),
		(50, 1, 52),
		(49, 1, 50),
		(49, -1, 48),
		(100, -10, 80),
		(360, 10, 362),
	] {
		assert_eq!(width.step(&old.to_string(), step).unwrap(), expected);
	}
	// A value already present in an imported file must survive edits
	// to other fields, even if it's outside the normal authoring range.
	crate::biq::put(data.edit(b"CTZN", 0), 120, 25);
	let mut fields = Topic::Rule(b"CTZN").fields(&data, &view.defaults, 0);
	for field in &mut fields {
		field.read_input(&field.value.field_text()).unwrap();
	}
	assert_eq!(forms::write(&data, &fields).unwrap().bytes(), data.bytes());
}
