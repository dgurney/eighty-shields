use crate::{
	ScenarioView,
	biq::{self, CityId, Owner},
	city::CityForm,
	document::Document,
	input::{Field, Inputs, TextField},
};
use civ3_game::{
	scenario::Scenario,
	testing::{files, load::Session},
};
use civ3_io::vfs;
use std::{fs, path::Path};

#[test]
#[cfg(target_os = "macos")]
fn editor_finds_a_renamed_bundle_but_skips_cargo_builds() {
	let app = Path::new("/Applications/Map Tools/Custom Editor.app");
	assert_eq!(
		crate::bundle_for_executable(&app.join("Contents/MacOS/scenario-editor")),
		Some(app)
	);
	assert_eq!(
		crate::bundle_for_executable(Path::new(
			"/repo/target/scenario-editor/release/scenario-editor"
		)),
		None
	);
}

impl Document {
	fn save(&mut self, path: &Path) -> anyhow::Result<()> {
		self.save_to(self.destination(path)?)
	}

	fn rename(&mut self, id: CityId, text: &str) -> anyhow::Result<()> {
		let mut props = self.data().city(id);
		props.set_name(text, false)?;
		self.edit_cities([(id, props)]);
		Ok(())
	}
}

#[test]
#[ignore = "requires a Conquests installation with Intro3 New Alliances"]
fn expanded_ownership() {
	let repo = Path::new(env!("CARGO_MANIFEST_DIR"))
		.join("../..")
		.canonicalize()
		.unwrap();
	let root = install();
	let output = tempfile::tempdir().unwrap();
	let out = output.path().join("Expanded.biq");
	with_game(&root, |session| {
		let map =
			vfs::game_path(&root.join("Conquests/Conquests/Intro3 New Alliances.biq")).unwrap();
		let austria = vfs::game_path(&repo.join("scenarios/Austria.biq")).unwrap();
		assert_eq!(
			Scenario::load_custom(&mut session.cx(), Some(&map), None, &[u32::MAX; 5], 0),
			0
		);
		// Austria supplies the expanded rules. Keep the fixed map from the tutorial.
		let mut mask = [u32::MAX; 5];
		mask[1] = 0;
		assert_eq!(
			Scenario::load_custom(&mut session.cx(), Some(&austria), None, &mask, 0),
			0
		);
		let scenario = &mut session.gs.scenario;
		let city = &mut scenario.cities.as_mut().unwrap()[0];
		city.name.assign_padded(b"Vienna");
		city.owner_type = 2;
		city.owner = 32;
		city.has_palace = 1;
		let (x, y) = (city.x, city.y);
		let unit = &mut scenario.units.as_mut().unwrap()[0];
		unit.owner_type = 2;
		unit.owner = 32;
		unit.x = x;
		unit.y = y;
		assert!(Scenario::write_file(
			&mut session.gs,
			b"Expanded.biq",
			[u32::MAX; 5]
		));
		fs::copy(vfs::resolve(b"Expanded.biq").unwrap(), &out).unwrap();
	});
	let mut expanded = ScenarioView::load(&root, &out).unwrap();
	assert_eq!(expanded.civs, 32);
	assert_eq!(expanded.version, "13.00");
	let cell = expanded
		.world
		.as_ref()
		.unwrap()
		.cells
		.iter()
		.find(|c| {
			c.city
				.as_ref()
				.is_some_and(|c| expanded.document.city_label(*c) == "Vienna")
		})
		.unwrap();
	assert_eq!(
		expanded.world.as_ref().unwrap().city(cell).unwrap().owner,
		"Austria"
	);
	assert_eq!(cell.units[0].owner, "Austria");
	assert!(cell.units[0].sprite.is_some());
	let id = cell.city.unwrap();
	let city = expanded.document.data().city(id);
	let mut inputs = Inputs::new_city(&city);
	let mut form = CityForm::new(city);
	let rules = &expanded.world.as_ref().unwrap().rules;
	let austria = rules
		.owners
		.iter()
		.find(|o| o.label == "Austria")
		.unwrap()
		.value;
	assert_eq!(austria, Owner { kind: 2, id: 32 });
	form.value.owner = Owner { kind: 3, id: 0 };
	form.automatic = true;
	apply_form(&mut expanded, id, &form, &inputs);
	expanded.document.save(&out).unwrap();
	let slot = ScenarioView::load(&root, &out)
		.unwrap()
		.document
		.data()
		.city(id);
	assert_eq!(slot.owner, Owner { kind: 3, id: 0 });
	assert!(slot.name.automatic());
	inputs.fields[Field::Name.index()] = TextField::new("Wien".into());
	form.automatic = false;
	form.value.owner = austria;
	apply_form(&mut expanded, id, &form, &inputs);
	expanded.document.save(&out).unwrap();
	with_game(&root, |session| {
		load_in_game(session, &out);
		let scenario = &session.gs.scenario;
		let city = &scenario.cities.as_ref().unwrap()[id.0];
		assert_eq!(city.name.view(), b"Wien");
		assert_eq!((city.owner_type, city.owner), (2, 32));
		let unit = &scenario.units.as_ref().unwrap()[0];
		assert_eq!((unit.owner_type, unit.owner), (2, 32));
		assert_eq!(scenario.civilization_count, 33);
		assert_eq!(session.gs.civ_bit(32), 1u64 << 32);
	});
}

fn fixture() -> Vec<u8> {
	let mut bytes = b"BICQCITY".to_vec();
	bytes.extend(2u32.to_le_bytes());
	for buildings in [0u32, 3] {
		let mut record = vec![0; 66 + buildings as usize * 4];
		record[2..8].copy_from_slice(b"Paris\0");
		record[8] = 123;
		record[30..34].copy_from_slice(&buildings.to_le_bytes());
		if buildings != 0 {
			let end = record.len();
			record[end - 4..].copy_from_slice(&1u32.to_le_bytes());
		}
		record.extend(b"extra");
		bytes.extend((record.len() as u32).to_le_bytes());
		bytes.extend(record);
	}
	bytes.extend(b"TEST\x01\0\0\0\x04\0\0\0CITY");
	bytes
}

#[test]
fn native_save_only_replaces_the_confirmed_file() {
	let folder = tempfile::tempdir().unwrap();
	let name = folder.path().join("New world");
	let biq = name.with_extension("biq");
	assert_eq!(crate::confirmed_save_path(&name), Some(biq.clone()));
	fs::write(&biq, fixture()).unwrap();
	assert_eq!(crate::confirmed_save_path(&name), None);
	assert_eq!(crate::confirmed_save_path(&biq), Some(biq));
	let uppercase = name.with_extension("BIQ");
	assert_eq!(crate::confirmed_save_path(&uppercase), Some(uppercase));
	let legacy = name.with_extension("bix");
	let doc = Document::new(biq::Biq::read(&fixture()).unwrap());
	assert!(
		doc.destination(&crate::confirmed_save_path(&legacy).unwrap())
			.is_err()
	);
}

#[test]
fn installed_picker_prefers_scenarios_over_campaigns() {
	let dir = tempfile::tempdir().unwrap();
	let root = dir.path();
	assert_eq!(crate::installed_folder(root), root);
	for folder in [
		"Scenarios",
		"civ3PTW/Scenarios",
		"Conquests/Conquests",
		"Conquests/Scenarios",
	] {
		let path = root.join(folder);
		fs::create_dir_all(&path).unwrap();
		assert_eq!(crate::installed_folder(root), path);
	}
}

#[test]
fn round_trip_city_names() {
	let dir = tempfile::tempdir().unwrap();
	let src = dir.path().join("source.biq");
	let dst = dir.path().join("edited.biq");
	let raw = fixture();
	for file in [raw.clone(), biq::compress(&raw).unwrap()] {
		fs::write(&src, &file).unwrap();
		let mut doc = Document::open(&src).unwrap();
		doc.save(&dst).unwrap();
		assert_eq!(fs::read(&dst).unwrap(), file);
		doc.rename(CityId(0), "Paris").unwrap();
		assert!(!doc.dirty());
		assert!(doc.data().name(CityId(1)).automatic());
		doc.rename(CityId(1), "Åbo").unwrap();
		assert!(doc.dirty());
		assert!(!doc.data().name(CityId(1)).automatic());
		doc.undo();
		assert_eq!(doc.data().bytes(), raw);
		assert!(!doc.dirty());
		doc.redo();
		doc.save(&dst).unwrap();
		assert_eq!(fs::read(&src).unwrap(), file);
		assert_eq!(
			fs::read(&dst).unwrap().starts_with(b"BICQ"),
			file.starts_with(b"BICQ")
		);
		let loaded = Document::open(&dst).unwrap();
		assert_eq!(loaded.city_label(CityId(1)), "Åbo");
		let mut expected = raw.clone();
		let start = 16 + 71 + 4;
		expected[start + 2..start + 26].fill(0);
		expected[start + 2..start + 5].copy_from_slice(b"\xc5bo");
		expected[start + 74] = 0;
		assert_eq!(loaded.data().bytes(), expected);
		doc.undo();
		assert!(doc.dirty());
		doc.redo();
		assert!(!doc.dirty());
		doc.undo();
		doc.rename(CityId(0), "New Paris").unwrap();
		assert!(doc.dirty());
		assert!(!doc.can_redo());
	}
}

#[test]
fn rejected_changes_leave_the_document_intact() {
	let dir = tempfile::tempdir().unwrap();
	let path = dir.path().join("source.biq");
	fs::write(&path, fixture()).unwrap();
	let mut doc = Document::open(&path).unwrap();
	for invalid in ["", " ", "A\0B", "Å\nB", "東京", &"é".repeat(24)] {
		assert!(doc.rename(CityId(0), invalid).is_err());
	}
	assert!(!doc.can_undo());
	doc.rename(CityId(0), &"é".repeat(23)).unwrap();
	assert!(doc.save(&dir.path().join("missing/other.biq")).is_err());
	assert_eq!(doc.path(), path);
	fs::write(&path, b"external change").unwrap();
	assert!(doc.save(&path).is_err());
	assert_eq!(fs::read(&path).unwrap(), b"external change");
	assert!(doc.dirty());
}

#[test]
#[cfg(unix)]
fn external_redirect_cannot_overwrite_another_scenario() {
	use std::os::unix::fs::symlink;
	let dir = tempfile::tempdir().unwrap();
	let source = dir.path().join("Source.biq");
	let other = dir.path().join("Other.biq");
	let backup = dir.path().join("Backup.biq");
	fs::write(&source, fixture()).unwrap();
	fs::write(&other, fixture()).unwrap();
	let mut doc = Document::open(&source).unwrap();
	doc.rename(CityId(0), "Victoria").unwrap();
	fs::remove_file(&source).unwrap();
	symlink(&other, &source).unwrap();
	assert!(doc.save(&source).is_err());
	assert!(doc.dirty());
	assert_eq!(fs::read(&other).unwrap(), fixture());
	fs::remove_file(&other).unwrap();
	assert!(doc.save(&source).is_err());
	assert!(source.is_symlink());
	doc.save(&backup).unwrap();
	assert_eq!(
		Document::open(&backup).unwrap().city_label(CityId(0)),
		"Victoria"
	);
}

fn unchanged_fields(data: &biq::Biq, defaults: &biq::Biq, topic: crate::forms::Topic, id: usize) {
	let mut fields = topic.fields(data, defaults, id);
	assert!(!fields.is_empty() || topic == crate::forms::Topic::Players && !data.has(b"LEAD"));
	for field in &mut fields {
		field.read_input(&field.value.field_text()).unwrap();
	}
	assert!(
		crate::forms::write(data, &fields).unwrap() == *data,
		"Changed {topic:?} entry {id}"
	);
}

#[test]
#[ignore = "requires a Conquests installation"]
fn installed_scenarios() {
	use crate::forms::Topic;
	let root = install();
	let mut opened = 0;
	let mut edited_count = 0;
	let dir = tempfile::tempdir().unwrap();
	let dst = dir.path().join("copy.biq");
	for folder in ["Conquests/Conquests", "Conquests/Scenarios"] {
		for entry in fs::read_dir(root.join(folder)).unwrap() {
			let path = entry.unwrap().path();
			if !path
				.extension()
				.is_some_and(|ext| ext.eq_ignore_ascii_case("biq"))
			{
				continue;
			}
			opened += 1;
			let mut view = ScenarioView::load(&root, &path).unwrap();
			let doc = &view.document;
			for tag in crate::forms::rule_tags() {
				let topic = Topic::Rule(tag);
				let mut book = doc.data().clone();
				if !book.has(tag) {
					book.copy_section(&view.defaults, tag);
				}
				for id in 0..book.rows(tag).len() {
					unchanged_fields(&book, &view.defaults, topic, id);
				}
			}
			// Map-only scenarios inherit GAME when the setup dialog opens.
			let mut setup = doc.data().clone();
			if !setup.has(b"GAME") {
				setup.copy_section(&view.defaults, b"GAME");
			}
			for &(topic, _) in crate::forms::SETUP {
				let count = if topic == Topic::Players {
					doc.data().rows(b"LEAD").len().max(1)
				} else {
					1
				};
				for id in 0..count {
					unchanged_fields(&setup, &view.defaults, topic, id);
				}
			}
			for (id, unit) in doc.data().rows(b"UNIT").iter().enumerate() {
				let tile = crate::layout::tile_of(doc.data(), b"UNIT", unit).unwrap();
				unchanged_fields(doc.data(), &view.defaults, Topic::Units(tile), id);
			}
			for index in 0..doc.data().city_count() {
				let id = CityId(index);
				let city = doc.data().city(id);
				let inputs = Inputs::new_city(&city);
				let edits = CityForm::new(city.clone())
					.changes(id, &inputs, &view)
					.unwrap();
				assert!(
					edits == [(id, city)],
					"Unexpected edits in {} city {index}",
					path.display()
				);
				assert_eq!(
					edits[0].1.encode(doc.data().record(id)),
					doc.data().record(id)
				);
			}
			let doc = &mut view.document;
			doc.save(&dst).unwrap();
			assert_eq!(fs::read(&path).unwrap(), fs::read(&dst).unwrap());
			if doc.data().city_count() > 0 {
				edited_count += 1;
				let id = CityId(0);
				let city = doc.data().city(id);
				let mut inputs = Inputs::new_city(&city);
				let mut form = CityForm::new(city);
				inputs.fields[Field::Name.index()] = TextField::new("Köln".into());
				inputs.fields[Field::Population.index()] = TextField::new("14".into());
				inputs.fields[Field::Culture.index()] = TextField::new("100".into());
				form.automatic = false;
				let rules = &view.world.as_ref().unwrap().rules;
				if let Some(&walls) = rules.wall_buildings.first() {
					form.toggle_building(rules, walls);
				}
				let expected = form.properties(&inputs, rules).unwrap();
				apply_form(&mut view, id, &form, &inputs);
				view.document.save(&dst).unwrap();
				let edited = ScenarioView::load(&root, &dst).unwrap();
				assert_eq!(edited.document.city_label(CityId(0)), "Köln");
				assert_eq!(edited.civs, view.civs);
				assert_eq!(edited.version, view.version);
				assert!(edited.document.data().city(id) == expected);
				assert_eq!(edited.world.as_ref().unwrap().cities[0].size, 14);
				with_game(&root, |session| {
					load_in_game(session, &dst);
					let scenario = &session.gs.scenario;
					let city = &scenario.cities.as_ref().unwrap()[0];
					assert_eq!(city.name.view(), b"K\xf6ln");
					assert_eq!(city.use_auto_name, 0);
					assert_eq!((city.size, city.culture), (14, 100));
					assert_eq!(
						(city.city_level, city.border_level),
						(expected.city_level, expected.border_level)
					);
					assert_eq!(city.has_walls != 0, expected.walls);
					assert_eq!(
						city.buildings.as_deref().unwrap_or_default(),
						expected.buildings
					);
					assert_eq!(scenario.civilization_count as usize, view.civs + 1);
					let map = view.world.as_ref().unwrap();
					assert_eq!(
						(scenario.map.width, scenario.map.height),
						(map.width, map.height)
					);
				});
			}
		}
	}
	assert!(edited_count > 0);
	eprintln!("Checked {opened} scenarios and {edited_count} edited maps");
}
pub(crate) fn install() -> std::path::PathBuf {
	std::env::var_os("CIV3_DIR")
		.map(std::path::PathBuf::from)
		.unwrap_or_else(|| Path::new(env!("CARGO_MANIFEST_DIR")).join("../../game_gog"))
		.canonicalize()
		.unwrap()
}

fn with_game(root: &Path, run: impl FnOnce(&mut Session)) {
	with_fresh_session(root, |session| {
		assert_eq!(Scenario::load_default(&mut session.cx(), true), 0);
		run(session);
	});
}

fn with_fresh_session(root: &Path, run: impl FnOnce(&mut Session)) {
	let overlay = tempfile::tempdir().unwrap();
	fs::create_dir_all(overlay.path().join("Conquests")).unwrap();
	fs::write(
		overlay.path().join("Conquests/conquests.ini"),
		b"[Conquests]\r\nNoSound=1\r\n",
	)
	.unwrap();
	let _files = files(root, Some(overlay.path()));
	run(&mut Session::start());
}
fn load_in_game(session: &mut Session, path: &Path) {
	let file = vfs::game_path(path).unwrap();
	assert_eq!(
		Scenario::load_custom(&mut session.cx(), Some(&file), None, &[u32::MAX; 5], 0),
		0
	);
}

#[test]
fn expanded_rules_copy_without_game_files() {
	let path = Path::new(env!("CARGO_MANIFEST_DIR")).join("../../scenarios/Austria.biq");
	let mut doc = Document::open(&path).unwrap();
	assert_eq!(doc.data().city_count(), 0);
	let dir = tempfile::tempdir().unwrap();
	let copy = dir.path().join("copy.biq");
	doc.save(&copy).unwrap();
	assert_eq!(fs::read(path).unwrap(), fs::read(copy).unwrap());
}

fn apply_form(view: &mut ScenarioView, id: CityId, form: &CityForm, inputs: &Inputs) {
	let edits = form.changes(id, inputs, view).unwrap();
	view.document.edit_cities(edits);
	view.refresh_cities();
}

#[test]
fn building_list_resizes_preserve_other_records_and_extensions() {
	let dir = tempfile::tempdir().unwrap();
	let path = dir.path().join("buildings.biq");
	let raw = fixture();
	fs::write(&path, &raw).unwrap();
	let mut doc = Document::open(&path).unwrap();
	let first = CityId(0);
	let second = CityId(1);
	let second_before = doc.data().record(second).to_vec();
	let mut city = doc.data().city(first);
	city.set_building(17, true);
	city.set_building(17, true);
	city.set_building(23, true);
	city.size = 12;
	city.culture = 456;
	city.owner = Owner { kind: 2, id: 32 };
	doc.edit_cities([(first, city.clone())]);
	assert_eq!(doc.data().bytes().len(), raw.len() + 8);
	assert_eq!(doc.data().record(second), second_before);
	assert_eq!(doc.data().city(first).buildings, [17, 23]);
	assert!(doc.data().record(first).ends_with(b"extra"));
	let mut other = doc.data().city(second);
	other.buildings.clear();
	city.set_building(17, false);
	doc.edit_cities([(second, other.clone()), (first, city.clone())]);
	doc.save(&path).unwrap();
	let read = Document::open(&path).unwrap();
	assert!(read.data().city(first) == city);
	assert!(read.data().city(second) == other);
	assert!(read.data().record(second).ends_with(b"extra"));
	assert!(read.data().bytes().ends_with(&raw[raw.len() - 16..]));
	doc.undo();
	assert_eq!(doc.data().record(second), second_before);
	doc.undo();
	assert_eq!(doc.data().bytes(), raw);
	doc.redo();
	doc.redo();
	assert_eq!(doc.data().bytes(), read.data().bytes());
	assert!(!doc.dirty());
}

#[test]
#[ignore = "requires Napoleonic Europe"]
fn city_properties_and_capital_transfer() {
	let root = install();
	let mut view = ScenarioView::load(
		&root,
		&root.join("Conquests/Conquests/8 Napoleonic Europe.biq"),
	)
	.unwrap();
	let original = view.document.data().bytes();
	let data = view.document.data();
	let paris = (0..data.city_count())
		.map(CityId)
		.find(|&id| view.document.city_label(id) == "Paris")
		.unwrap();
	let france = data.city(paris).owner;
	let other = (0..data.city_count())
		.map(CityId)
		.find(|&id| data.city(id).owner == france && id != paris)
		.unwrap();
	let old = data.city(other);
	let mut inputs = Inputs::new_city(&old);
	let mut form = CityForm::new(old);
	let rules = &view.world.as_ref().unwrap().rules;
	let palace = rules.palace.unwrap();
	let walls = rules.wall_buildings[0];
	assert!(!form.edited(other, &inputs, &view));
	assert!(data.city(paris).buildings.contains(&palace));
	for (field, s) in [
		(Field::Population, "0"),
		(Field::Population, "256"),
		(Field::Culture, "-1"),
		(Field::Culture, "2147483648"),
		(Field::Name, "東京"),
	] {
		let mut invalid = Inputs::new_city(&form.value);
		invalid.fields[field.index()] = TextField::new(s.to_owned());
		assert!(form.edited(other, &invalid, &view));
		assert!(form.changes(other, &invalid, &view).is_err());
	}
	assert!(!view.document.dirty());
	form.toggle_building(rules, palace);
	assert!(form.edited(other, &inputs, &view));
	assert!(form.value.capital);
	if form.value.buildings.contains(&walls) {
		form.toggle_building(rules, walls);
	}
	form.toggle_building(rules, walls);
	assert!(form.value.walls && form.value.buildings.contains(&walls));
	form.toggle_building(rules, walls);
	assert!(!form.value.walls && !form.value.buildings.contains(&walls));
	form.toggle_building(rules, walls);
	inputs.fields[Field::Population.index()] = TextField::new("3".into());
	inputs.fields[Field::Culture.index()] = TextField::new("100".into());
	form.automatic = true;
	apply_form(&mut view, other, &form, &inputs);
	let data = view.document.data();
	assert!(!data.city(paris).capital);
	assert!(!data.city(paris).buildings.contains(&palace));
	let changed = data.city(other);
	assert!(changed.capital && changed.walls && changed.name.automatic());
	assert_eq!((changed.city_level, changed.border_level), (0, 3));
	let world = view.world.as_ref().unwrap();
	assert!(world.cities[other.0].capital && !world.cities[paris.0].capital);
	assert_eq!(world.cities[other.0].size, 3);
	view.document.undo();
	view.refresh_cities();
	assert_eq!(view.document.data().bytes(), original);
	assert!(view.world.as_ref().unwrap().cities[paris.0].capital);
	assert!(!view.document.dirty());
	view.document.redo();
	let dst = tempfile::tempdir().unwrap();
	let path = dst.path().join("transfer.biq");
	view.document.save(&path).unwrap();
	with_game(&root, |session| {
		load_in_game(session, &path);
		let cities = session.gs.scenario.cities.as_ref().unwrap();
		assert_eq!(cities[paris.0].has_palace, 0);
		assert!(!cities[paris.0].has_building(palace));
		let new = &cities[other.0];
		assert_eq!(
			(new.has_palace, new.has_walls, new.use_auto_name),
			(1, 1, 1)
		);
		assert!(new.has_building(palace) && new.has_building(walls));
		assert_eq!((new.size, new.culture), (3, 100));
	});
}

#[test]
fn structural_history_preserves_unknown_and_flavor_records() {
	let dir = tempfile::tempdir().unwrap();
	let path = dir.path().join("structural.biq");
	let mut raw = fixture();
	raw.extend(b"FLAV");
	raw.extend(9u32.to_le_bytes());
	raw.extend(1u32.to_le_bytes());
	raw.extend([123; 260]);
	raw.extend(1u32.to_le_bytes());
	raw.extend(80u32.to_le_bytes());
	fs::write(&path, biq::compress(&raw).unwrap()).unwrap();
	let mut doc = Document::open(&path).unwrap();
	assert_eq!(doc.data().bytes(), raw);
	let mut draft = doc.data().clone();
	draft.rows_mut(b"CITY").remove(0);
	let duplicate = draft.rows(b"CITY")[0].clone();
	draft
		.rows_mut(b"CITY")
		.extend([duplicate.clone(), duplicate]);
	draft.edit(b"CITY", 1)[2] = b'B';
	draft.edit(b"FLAV", 0)[264] = 90;
	assert_eq!(doc.data().bytes(), raw);
	doc.commit(draft);
	let edited = doc.data().bytes();
	assert_eq!(doc.data().city_count(), 3);
	assert_eq!(doc.data().record(CityId(0))[2], b'P');
	assert_eq!(doc.data().record(CityId(1))[2], b'B');
	assert_eq!(&doc.data().rows(b"TEST")[0][..], b"CITY");
	doc.save(&path).unwrap();
	assert_eq!(Document::open(&path).unwrap().data().bytes(), edited);
	doc.undo();
	assert_eq!(doc.data().bytes(), raw);
	doc.redo();
	assert_eq!(doc.data().bytes(), edited);
	assert!(!doc.dirty());
}

#[test]
#[ignore = "requires Conquests rules"]
fn new_inherited_scenario_and_compression_history() {
	let root = install();
	let dir = tempfile::tempdir().unwrap();
	let path = dir.path().join("New.biq");
	let mut view = ScenarioView::fresh(&root, true).unwrap();
	assert!(view.world.is_none());
	assert_eq!(view.civs, 31);
	let doc = &mut view.document;
	assert!(doc.untitled());
	assert_eq!(doc.data().rows(b"RACE").len(), 0);
	doc.save(&path).unwrap();
	assert!(!doc.untitled());
	let first = fs::read(&path).unwrap();
	assert!(!biq::uncompressed(&first));
	let mut draft = doc.data().clone();
	draft.compressed = false;
	doc.commit(draft);
	doc.save(&path).unwrap();
	assert_eq!(fs::read(&path).unwrap(), biq::decompress(&first).unwrap());
	doc.undo();
	doc.save(&path).unwrap();
	assert_eq!(fs::read(&path).unwrap(), first);
	with_game(&root, |session| {
		load_in_game(session, &path);
		let scenario = &session.gs.scenario;
		assert_eq!(scenario.civilization_count, 32);
		assert_eq!(scenario.game_setup.playable_civ_count, 31);
		assert_eq!(scenario.game_setup.turn_limit, 540);
		assert_eq!(scenario.game_setup.start_year, -4000);
	});
}

mod generation;
mod objects;
mod paint;
mod records;
mod rules;
mod setup;

mod transfer;

#[test]
fn first_map_in_an_empty_document_starts_at_actual_size() {
	let camera = crate::map::Camera::default();
	assert_eq!(camera.zoom, 1.);
	assert_eq!(camera.origin(), (0., 0.));
}
mod legacy;
mod view;
