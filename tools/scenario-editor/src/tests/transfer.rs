use super::*;
use crate::{
	biq::{Biq, number, put},
	catalog::{after, record_name},
	forms::rule_tags,
	layout::{self, OBJECTS, WORLD},
	roster,
	scenario::playables,
	transfer::{self, Change, Import},
};

#[test]
#[ignore = "requires Conquests scenarios"]
fn import_every_installed_scenario_into_a_blank_document() {
	let root = install();
	let blank = ScenarioView::fresh(&root, false).unwrap();
	let dir = tempfile::tempdir().unwrap();
	let path = dir.path().join("Import.biq");
	let mut count = 0;
	for folder in ["Conquests/Conquests", "Conquests/Scenarios"] {
		for entry in fs::read_dir(root.join(folder)).unwrap() {
			let file = entry.unwrap().path();
			if !file
				.extension()
				.is_some_and(|p| p.eq_ignore_ascii_case("biq"))
			{
				continue;
			}
			let source = Biq::read(&fs::read(&file).unwrap()).unwrap();
			let selected: Vec<_> = rule_tags()
				.chain(OBJECTS)
				.chain([b"WMAP", b"GAME", b"LEAD"])
				.filter(|&t| source.has(t))
				.collect();
			let plan = Import {
				source: &source,
				selected: &selected,
				positions: false,
			};
			let data = plan
				.apply(blank.document.data(), &blank.defaults)
				.unwrap_or_else(|e| panic!("{} {e:#}", file.display()));
			for tag in rule_tags().chain(OBJECTS).chain([b"LEAD", b"XCIV"]) {
				assert!(
					source.rows(tag) == data.rows(tag),
					"{} {tag:?}",
					file.display()
				);
			}
			assert_eq!(source.rows(b"TILE").len(), data.rows(b"TILE").len());
			fs::write(&path, data.bytes()).unwrap();
			let loaded = ScenarioView::load(&root, &path).unwrap();
			assert_eq!(loaded.document.data().bytes(), data.bytes());
			count += 1;
		}
	}
	assert!(count > 0);
}

#[test]
#[ignore = "requires Conquests rules and Intro3 New Alliances"]
fn import_parts_and_restore_defaults_without_leaving_references() {
	let root = install();
	let mut view = ScenarioView::fresh(&root, false).unwrap();
	let original = view.document.data().clone();
	let source =
		Biq::read(&fs::read(root.join("Conquests/Conquests/Intro3 New Alliances.biq")).unwrap())
			.unwrap();
	let defaults = &view.defaults;
	let apply = |t: &Biq, tags: &[biq::Tag]| {
		Import {
			source: &source,
			selected: tags,
			positions: false,
		}
		.apply(t, defaults)
	};
	assert!(apply(&original, &[b"CITY"]).is_err());
	let mut map = apply(&original, &[b"WMAP"]).unwrap();
	assert_eq!(map.city_count(), 0);
	assert!(map.rows(b"TILE").iter().all(|r| layout::short(r, 16) == -1));
	assert!(transfer::inherited(&map));
	map = apply(&map, &[b"CITY", b"UNIT", b"LEAD", b"GAME"]).unwrap();
	assert_eq!(map.city_count(), source.city_count());
	let source = transfer::resolved(&map, defaults);
	let mut other = Change::RemoveMap.apply(&source, defaults).unwrap();
	other.rows_mut(b"GOOD").swap(1, 2);
	let import = Import {
		source: &source,
		selected: &[b"WMAP"],
		positions: false,
	};
	// Swapping Iron and Saltpeter without changing terrain rules would
	// prevent the imported desert tiles from holding Saltpeter.
	let err = import.apply(&other, defaults).err().unwrap();
	assert!(err.to_string().contains("Saltpeter"), "{err}");
	let count = other.rows(b"GOOD").len();
	let mut ids: Vec<_> = (0..count as i32).collect();
	ids.swap(1, 2);
	crate::links::Reindex {
		target: b"GOOD",
		ids,
		count,
		unmatched: crate::links::Unmatched::Reject,
	}
	.apply(&mut other, |_| true)
	.unwrap();
	let reordered = import.apply(&other, defaults).unwrap();
	let iron = source
		.rows(b"TILE")
		.iter()
		.position(|r| number(r, 2) == 1)
		.unwrap();
	assert_eq!(number(reordered.row(b"TILE", iron), 2), 2);
	let n = number(source.row(b"WMAP", 0), 8);
	assert_eq!(number(reordered.row(b"WMAP", 0), 12), n);
	assert_eq!(
		record_name(b"GOOD", 2, reordered.row(b"GOOD", 2)),
		record_name(b"GOOD", 1, source.row(b"GOOD", 1))
	);
	let mut smaller = map.clone();
	let world = smaller.edit(b"WMAP", 0);
	let t = after(world, 0, 4);
	put(world, t + 4, 16);
	assert!(apply(&smaller, &[b"CITY"]).is_err());
	let mut custom = Change::CustomizeRules.apply(&map, defaults).unwrap();
	for tag in rule_tags() {
		assert!(custom.has(tag));
	}
	put(custom.edit(b"PRTO", 1), 80, 36);
	let restored = Change::RestoreRules.apply(&custom, defaults).unwrap();
	assert_eq!(number(restored.row(b"PRTO", 1), 80), 10);
	let simple = Change::ClearRules.apply(&restored, defaults).unwrap();
	assert!(transfer::inherited(&simple));
	assert!(map.bytes() == simple.bytes());
	let rules_only = Change::RemoveMap.apply(&restored, defaults).unwrap();
	for tag in WORLD.into_iter().chain(OBJECTS) {
		assert!(!rules_only.has(tag));
	}
	let no_players = Change::ClearPlayers.apply(&rules_only, defaults).unwrap();
	assert!(!no_players.has(b"LEAD"));
	view.apply(&root, no_players).unwrap();
	assert!(view.world.is_none());
	view.history(&root, false).unwrap();
	assert_eq!(view.document.data().bytes(), original.bytes());
}

#[test]
#[ignore = "requires Conquests rules"]
fn import_expanded_roster_requires_matching_units_and_art() {
	let root = install();
	let blank = ScenarioView::fresh(&root, true).unwrap();
	let path = Path::new(env!("CARGO_MANIFEST_DIR")).join("../../scenarios/Austria.biq");
	let source = Biq::read(&fs::read(path).unwrap()).unwrap();
	let target = blank.document.data();
	let defaults = &blank.defaults;
	let plan = Import {
		source: &source,
		selected: &[b"RACE"],
		positions: false,
	};
	assert!(plan.expands(target));
	assert!(plan.apply(target, defaults).is_err());
	let expanded = Import {
		source: &source,
		selected: &[b"RACE", b"PRTO"],
		positions: false,
	}
	.apply(target, defaults)
	.unwrap();
	assert_eq!(expanded.rows(b"XCIV"), source.rows(b"XCIV"));
	assert_eq!(playables(expanded.row(b"GAME", 0)).len(), 32);
	roster::validate(&expanded).unwrap();
	let inherited = Change::ClearRules.apply(&expanded, defaults).unwrap();
	assert!(!inherited.has(b"XCIV"));
	assert_eq!(number(inherited.row(b"VER#", 0), 8), 12);
	assert_eq!(playables(inherited.row(b"GAME", 0)).len(), 31);
}

#[test]
#[ignore = "requires installed rules"]
fn customize_one_category_without_preloading_defaults_at_game_start() {
	use crate::forms::{Topic, Value};
	let root = install();
	let mut view = ScenarioView::fresh(&root, true).unwrap();
	let base = view.document.data().clone();
	let defaults = &view.defaults;
	let mut draft = transfer::resolved(&base, defaults);
	transfer::finish_draft(&mut draft, &base, defaults, |_| false);
	assert_eq!(draft.bytes(), base.bytes());

	let mut edited = transfer::resolved(&base, defaults);
	super::setup::change(
		&mut edited,
		defaults,
		Topic::Rule(b"RULE"),
		0,
		&[("Road movement rate", Value::Int(7))],
	)
	.unwrap();
	transfer::finish_draft(&mut edited, &base, defaults, |_| false);
	assert!(rule_tags().all(|tag| edited.has(tag)));
	assert!(!edited.has(b"XCIV"));
	for tag in rule_tags().filter(|&t| t != b"RULE") {
		assert!(edited.rows(tag) == defaults.rows(tag));
	}
	let imported = Import {
		source: &edited,
		selected: &[b"RULE"],
		positions: false,
	}
	.apply(&base, defaults)
	.unwrap();
	assert_eq!(imported.bytes(), edited.bytes());

	let temp = tempfile::tempdir().unwrap();
	let path = temp.path().join("Custom.biq");
	view.apply(&root, edited.clone()).unwrap();
	view.save(&root, &path).unwrap();
	with_fresh_session(&root, |session| {
		load_in_game(session, &path);
		let scenario = &session.gs.scenario;
		assert_eq!(scenario.rules.road_movement_rate, 7);
		assert!(
			scenario.world_sizes.is_some()
				&& scenario.buildings.is_some()
				&& scenario.terrains.is_some()
		);
		assert_eq!(scenario.civilization_count, 32);
	});
	view.history(&root, false).unwrap();
	assert_eq!(view.document.data().bytes(), base.bytes());
	view.history(&root, true).unwrap();
	assert_eq!(view.document.data().bytes(), edited.bytes());

	let mut partial = base.clone();
	partial.copy_section(&edited, b"RULE");
	view.apply(&root, partial.clone()).unwrap();
	assert!(view.save(&root, &path).is_err());
	let mut complete = transfer::resolved(&partial, &view.defaults);
	transfer::finish_draft(&mut complete, &partial, &view.defaults, |_| false);
	assert_eq!(complete.bytes(), edited.bytes());
}

#[test]
#[ignore = "requires installed Conquests rules"]
fn convert_an_extra_civilization_from_conquests_without_overwriting_its_file() {
	let root = install();
	let blank = ScenarioView::fresh(&root, false).unwrap();
	let defaults = &blank.defaults;
	let regular = resolved_copy(&blank);
	let mut old = regular.clone();
	crate::records::create(&root, &mut old, b"RACE", "Helvetia", true).unwrap();
	old.remove_section(b"XCIV");
	put(old.edit(b"VER#", 0), 8, 12);
	put(old.edit(b"VER#", 0), 12, 8);
	for id in 0..old.rows(b"PRTO").len() {
		let row = old.edit(b"PRTO", id);
		let low = number(row, 140) & !1;
		put(row, 140, low | (id % 2) as i32);
	}
	let dir = tempfile::tempdir().unwrap();
	let path = dir.path().join("Alps.biq");
	fs::write(&path, old.bytes()).unwrap();
	let mut view = ScenarioView::load(&root, &path).unwrap();
	assert!(roster::needs_expansion(view.document.data()));
	assert_eq!(view.civs, 31);
	assert!(!view.document.dirty());
	assert_eq!(view.document.data().bytes(), old.bytes());
	let expanded = Change::ExpandRoster.apply(&old, defaults).unwrap();
	assert!(!roster::needs_expansion(&expanded));
	for rows in 0..old.rows(b"PRTO").len() {
		assert_eq!(
			roster::availability(&expanded, rows) >> 32,
			(rows % 2) as u64
		);
		assert_eq!(expanded.row(b"PRTO", rows), old.row(b"PRTO", rows));
	}
	let plan = Import {
		source: &old,
		selected: &[b"RACE", b"PRTO"],
		positions: false,
	};
	assert!(plan.expands(&regular));
	let imported = plan.apply(&regular, defaults).unwrap();
	assert_eq!(imported.rows(b"XCIV"), expanded.rows(b"XCIV"));
	assert!(Change::StandardRoster.apply(&expanded, defaults).is_err());
	view.apply(&root, expanded.clone()).unwrap();
	assert_eq!(view.civs, 32);
	assert!(view.document.format_changed());
	assert_eq!(view.document.save_name(), "Alps - Expanded.biq");
	view.history(&root, false).unwrap();
	assert_eq!(view.document.data().bytes(), old.bytes());
	assert!(!view.document.format_changed());
	view.history(&root, true).unwrap();
	let output = dir.path().join(view.document.save_name());
	view.save(&root, &output).unwrap();
	assert_eq!(fs::read(path).unwrap(), old.bytes());
	assert!(!view.document.format_changed());
	view.history(&root, false).unwrap();
	assert!(view.document.format_changed());
	with_fresh_session(&root, |session| {
		load_in_game(session, &output);
		assert_eq!(session.gs.scenario.civilization_count, 33);
		assert!(!session.gs.unit_available_to(0, 32));
		assert!(session.gs.unit_available_to(1, 32));
	});
}

#[test]
#[ignore = "requires installed Conquests rules"]
fn convert_back_only_when_no_extended_data_would_be_lost() {
	let root = install();
	let view = ScenarioView::fresh(&root, true).unwrap();
	let base = resolved_copy(&view);
	let defaults = &view.defaults;
	let expanded = Change::ExpandRoster.apply(&base, defaults).unwrap();
	let standard = Change::StandardRoster.apply(&expanded, defaults).unwrap();
	assert_eq!(standard.bytes(), base.bytes());
	let mut artwork = expanded.clone();
	roster::set_icon(&mut artwork, b"ANIMNAME_PRTO_Courier", 0, "Worker").unwrap();
	assert!(Change::StandardRoster.apply(&artwork, defaults).is_err());
	let mut units = expanded;
	roster::set_availability(&mut units, 0, 1 << 63);
	assert!(Change::StandardRoster.apply(&units, defaults).is_err());
}

fn resolved_copy(view: &ScenarioView) -> Biq {
	transfer::resolved(view.document.data(), &view.defaults)
}

#[test]
fn artwork_merges_blocks_without_rewriting_unrelated_bytes() {
	let a = b"; Original\r\n#ICON_RACE_Danube\r\nPortrait A\r\n#x\r\nKeep me";
	let b = b"; Import\n#icon_race_danube\nPortrait B\n#X\nkeep me\n#NEW\nOne\n#new\nTwo\n";
	let merged = roster::merge_artwork(a, b, false);
	assert_eq!(merged.conflicts, ["icon_race_danube"]);
	assert_eq!(merged.text, b"; Original\r\n; Import\n#ICON_RACE_Danube\r\nPortrait A\r\n#x\r\nKeep me\n#NEW\nOne\n#new\nTwo\n");
	let selected = roster::merge_artwork(a, b, true);
	assert_eq!(selected.text, b"; Original\r\n; Import\n#icon_race_danube\nPortrait B\n#x\r\nKeep me\n#NEW\nOne\n#new\nTwo\n");
	assert_eq!(
		roster::merge_artwork(&merged.text, b, false).text,
		merged.text
	);
	let repeated = roster::merge_artwork(&selected.text, b, true);
	assert!(repeated.conflicts.is_empty());
	assert_eq!(repeated.text, selected.text);
	assert_eq!(roster::merge_artwork(b"", b, false).text, b);
}

#[test]
#[ignore = "requires installed Conquests rules"]
fn imported_unit_access_uses_both_rosters_and_resolves_artwork() {
	let root = install();
	let view = ScenarioView::fresh(&root, true).unwrap();
	let base = resolved_copy(&view);
	let defaults = &view.defaults;
	let mut source = base.clone();
	crate::records::duplicate(&mut source, b"RACE", 1, "Helvetia", true).unwrap();
	let settler = roster::availability(&source, 0) & !(1 << 32);
	roster::set_availability(&mut source, 0, settler);
	roster::set_icon(&mut source, b"RACE_Alps", 0, "Original").unwrap();
	let plan = Import {
		source: &source,
		selected: &[b"RACE"],
		positions: false,
	};
	let extended = plan.apply(&base, defaults).unwrap();
	assert_eq!(extended.rows(b"XCIV"), source.rows(b"XCIV"));
	let mut regular = base.clone();
	put(regular.edit(b"PRTO", 1), 80, 36);
	let import = Import {
		source: &regular,
		selected: &[b"PRTO"],
		positions: false,
	};
	let mut target = import.apply(&extended, defaults).unwrap();
	assert_eq!(number(target.row(b"PRTO", 1), 80), 36);
	assert_eq!(target.rows(b"XCIV"), source.rows(b"XCIV"));
	assert!(roster::availability(&target, 1) & (1 << 32) != 0);

	roster::set_icon(&mut target, b"RACE_Alps", 0, "Replacement").unwrap();
	roster::set_icon(&mut target, b"RACE_B", 0, "Custom").unwrap();
	assert!(plan.apply(&target, defaults).is_err());
	for (use_source, expected) in [(true, "Original"), (false, "Replacement")] {
		let combined = plan
			.apply_with_artwork(&target, defaults, Some(use_source))
			.unwrap();
		assert_eq!(roster::icon(&combined, b"RACE_Alps", 0), expected);
		assert_eq!(roster::icon(&combined, b"RACE_B", 0), "Custom");
		assert_eq!(number(combined.row(b"PRTO", 1), 80), 36);
	}
}

#[test]
#[ignore = "requires installed Conquests rules"]
fn importing_players_does_not_substitute_the_template_of_a_copy() {
	use crate::{
		forms::{Topic, Value},
		records, scenario,
	};
	let root = install();
	let view = ScenarioView::fresh(&root, true).unwrap();
	let base = resolved_copy(&view);
	let defaults = &view.defaults;
	let fails = |source: &Biq, name: &str| {
		for positions in [true, false] {
			let plan = Import {
				source,
				selected: &[b"LEAD"],
				positions,
			};
			let error = plan.apply(&base, defaults).err().unwrap();
			assert!(format!("{error:#}").contains(name), "{error:#}");
		}
	};
	let mut source = base.clone();
	records::duplicate(&mut source, b"RACE", 1, "Helvetia", true).unwrap();
	scenario::resize_players(&mut source, defaults, 4, true).unwrap();
	super::setup::change(
		&mut source,
		defaults,
		Topic::Players,
		0,
		&[("Civilization", Value::Int(32))],
	)
	.unwrap();
	fails(&source, "Helvetia");

	let mut source = base.clone();
	let id = records::duplicate(&mut source, b"PRTO", 6, "Dawn Guard", false).unwrap();
	assert!(number(base.row(b"PRTO", id), 156) >= 0);
	scenario::resize_players(&mut source, defaults, 4, true).unwrap();
	scenario::set_start_units(source.edit(b"LEAD", 0), &[(id as i32, 1)]);
	fails(&source, "Dawn Guard");
}

#[test]
#[ignore = "requires installed Conquests rules"]
fn open_each_combination_of_map_rules_and_players_in_a_fresh_game() {
	use super::setup::change;
	use crate::forms::{Topic, Value};

	let root = install();
	let dir = tempfile::tempdir().unwrap();
	let mut view = ScenarioView::fresh(&root, false).unwrap();
	let defaults = view.defaults.clone();
	let inherited = super::generation::tiny(&view)
		.create(&root, view.document.data(), None)
		.unwrap();
	let mut custom = Change::CustomizeRules.apply(&inherited, &defaults).unwrap();
	change(
		&mut custom,
		&defaults,
		Topic::Rule(b"RULE"),
		0,
		&[("Road movement rate", Value::Int(7))],
	)
	.unwrap();
	let mut expanded = custom.clone();
	crate::records::duplicate(&mut expanded, b"RACE", 1, "Helvetia", true).unwrap();

	for world in [inherited, custom, expanded] {
		let high = world.has(b"XCIV");
		let movement = if transfer::inherited(&world) { 3 } else { 7 };
		let owner = if high { 32 } else { 1 };
		let mut setup = Change::CustomizePlayers.apply(&world, &defaults).unwrap();
		for (i, civ) in [owner, -2, -3, 31].into_iter().enumerate() {
			change(
				&mut setup,
				&defaults,
				Topic::Players,
				i,
				&[("Civilization", Value::Int(civ))],
			)
			.unwrap();
		}
		for (map, players) in [(true, true), (true, false), (false, true), (false, false)] {
			let mut combination = setup.clone();
			if !players {
				combination = Change::ClearPlayers.apply(&combination, &defaults).unwrap();
			}
			if !map {
				combination = Change::RemoveMap.apply(&combination, &defaults).unwrap();
			}
			for compressed in [true, false] {
				let path = dir.path().join(format!(
					"Map{map}-Players{players}-{movement}-{high}-{compressed}.biq"
				));
				combination.compressed = compressed;
				let before = view.document.data().clone();
				view.apply(&root, combination.clone()).unwrap();
				view.save(&root, &path).unwrap();
				assert_eq!(biq::uncompressed(&fs::read(&path).unwrap()), !compressed);
				view.history(&root, false).unwrap();
				assert!(*view.document.data() == before);
				view.history(&root, true).unwrap();
				assert!(!view.document.dirty());
				let reopened = ScenarioView::load(&root, &path).unwrap();
				assert!(reopened.document.data() == &combination);
				assert_eq!(reopened.world.is_some(), map);
				with_fresh_session(&root, |session| {
					load_in_game(session, &path);
					let scenario = &session.gs.scenario;
					assert_eq!(scenario.rules.road_movement_rate, movement);
					assert_eq!(scenario.civilization_count, if high { 33 } else { 32 });
					assert_eq!(
						scenario.game_setup.playable_civ_count,
						scenario.civilization_count - 1
					);
					assert_eq!(session.gs.civ_bit(32) == 1 << 32, high);
					assert!(session.gs.unit_available_to(0, owner));
					assert_eq!(scenario.start_location_count, if map { 4 } else { 0 });
					if map {
						assert_eq!(
							(
								scenario.map.width,
								scenario.map.height,
								scenario.map.civ_count
							),
							(50, 40, 4)
						);
					}
					assert_eq!(scenario.leader_count, if players { 4 } else { 0 });
					if players {
						let leaders = scenario.leaders.as_deref().unwrap();
						assert_eq!(
							leaders.iter().map(|p| p.civ).collect::<Vec<_>>(),
							[owner, -2, -3, 31]
						);
					}
				});
			}
		}
	}
}
