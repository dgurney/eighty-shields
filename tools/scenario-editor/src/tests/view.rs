use super::*;
use crate::{
	catalog::Catalog,
	objects::{self, Placement},
	preferences::{Options, Preferences},
	terrain::*,
	territory::Overview,
};

#[test]
fn editor_options_and_temporary_map_filters() {
	let mut prefs = Preferences::parse("compress=false\nrecent=/a=b.biq\nrandom_grass=false\n");
	assert!(!prefs.options.compress_new && !prefs.options.random_grass);
	assert_eq!(prefs.recent[0].to_str(), Some("/a=b.biq"));
	let o = &mut prefs.options;
	o.toggle(COORDINATES);
	assert_eq!(o.layers & (COORDINATES | GRID), COORDINATES | GRID);
	o.toggle(GRID);
	assert_eq!(o.layers & (COORDINATES | GRID), 0);
	o.toggle(OWNERS);
	o.toggle(CLEAN);
	let mask = visible_layers(o.layers);
	assert_eq!(
		mask & (WORKS | TOWNS | UNITS | SIGNS | OWNERS | TERRITORY),
		0
	);
	assert_ne!(mask & GOODS, 0);
	o.toggle(CLEAN);
	assert_ne!(visible_layers(o.layers) & OWNERS, 0);
	o.toggle(YIELDS);
	assert_eq!(visible_layers(o.layers) & BONUS, 0);
	o.toggle(FAST);
	o.minimap = false;
	o.status = false;
	o.panel = false;
	let mut bytes = Vec::new();
	prefs.write(&mut bytes).unwrap();
	let copy = Preferences::parse(std::str::from_utf8(&bytes).unwrap());
	assert_eq!(copy.options, prefs.options);
	assert_ne!(copy.options, Options::default());
	assert_eq!(prefs.recent, copy.recent);
}

#[test]
#[ignore = "requires Conquests rules and map artwork"]
fn preview_rebuilds_borders_and_filters_after_city_edits() {
	let root = install();
	let mut view = ScenarioView::fresh(&root, true).unwrap();
	let map = super::objects::plain(&view);
	let grid = crate::layout::Grid::from(&map);
	let tile = grid.index(0, 6).unwrap();
	let rome = Owner { kind: 2, id: 1 };
	let egypt = Owner { kind: 2, id: 2 };
	let city = objects::place(
		&Catalog {
			data: &map,
			defaults: &view.defaults,
		},
		tile,
		rome,
		Placement::City(0),
	)
	.unwrap();
	view.apply(&root, city).unwrap();
	let check = |view: &ScenarioView, owner: Owner| {
		let world = view.world.as_ref().unwrap();
		let territory = &world.territory;
		assert_eq!(territory.edges[tile], (0, world.rules.owner(owner).color));
		assert_ne!(territory.edges[grid.index(22, 6).unwrap()].0, 0);
		assert_eq!(
			territory
				.highlights(Overview::Owner(owner))
				.collect::<Vec<_>>(),
			[tile]
		);
		assert_eq!(
			territory.highlights(Overview::Owner(Owner::FIRST)).count(),
			0
		);
		assert!(territory.overlay(world, Overview::Terrain).is_none());
		let a = territory.overlay(world, Overview::Owner(owner)).unwrap();
		let b = territory
			.overlay(world, Overview::Owner(Owner::FIRST))
			.unwrap();
		assert_ne!(a.as_bytes(0), b.as_bytes(0));
	};
	check(&view, rome);
	let mut props = view.document.data().city(CityId(0));
	props.owner = egypt;
	view.document.edit_cities([(CityId(0), props)]);
	view.refresh_cities();
	check(&view, egypt);
	view.history(&root, false).unwrap();
	check(&view, rome);
	view.history(&root, true).unwrap();
	check(&view, egypt);
	let art = &view.world.as_ref().unwrap().terrain;
	for (mask, zoom) in [(ALL, 1.), (ALL | FAST, 1.), (ALL | YIELDS, 0.12), (ALL, 5.)] {
		let a = art
			.chunk(
				(0, 0),
				visible_layers(mask),
				zoom,
				crate::art::MapColors::Full,
			)
			.unwrap();
		let b = art
			.chunk(
				(1, 0),
				visible_layers(mask),
				zoom,
				crate::art::MapColors::Full,
			)
			.unwrap();
		let stride = a.size(0).width.0 as usize * 4;
		let a = a.as_bytes(0).unwrap();
		let b = b.as_bytes(0).unwrap();
		for (left, right) in a.chunks_exact(stride).zip(b.chunks_exact(stride)) {
			assert_eq!(&left[stride - 8..], &right[..8]);
		}
	}
}
#[test]
#[ignore = "requires Conquests art and rules"]
fn scenario_gallery_and_leader_names() {
	use crate::forms::{self, Topic, Value};
	let root = install();
	let view = ScenarioView::fresh(&root, false).unwrap();
	let gallery = view.gallery(&root);
	assert_eq!(gallery.colors.len(), 32);
	assert_eq!(gallery.icons(b"GOOD").len(), 36);
	assert_eq!(gallery.icons(b"PRTO").len(), 350);
	let lookup = view.catalog();
	for (tag, id) in [
		(b"TECH", 0),
		(b"RACE", 1),
		(b"BLDG", 0),
		(b"GOOD", 3),
		(b"PRTO", 2),
	] {
		assert!(
			gallery.record(&lookup, tag, id).is_some(),
			"{}",
			std::str::from_utf8(tag).unwrap()
		);
	}
	for tag in [b"PRTO", b"GOOD"] {
		let first = lookup.choices(tag)[0].1.clone();
		assert!(
			gallery
				.labels(&lookup, tag)
				.iter()
				.any(|entry| entry.1.contains(&first))
		);
		assert!(gallery.icon(tag, 65535).is_none());
	}
	let map = super::objects::plain(&view);
	let rome = Owner { kind: 2, id: 1 };
	let leader = Placement::Unit(objects::UnitSpec {
		prototype: 47,
		..Default::default()
	});
	let data = objects::place(
		&Catalog {
			data: &map,
			defaults: &view.defaults,
		},
		55,
		rome,
		leader,
	)
	.unwrap();
	let catalog = Catalog {
		data: &data,
		defaults: &view.defaults,
	};
	let mut fields = Topic::Units(55).fields(&data, &view.defaults, 0);
	let names = forms::placed::leader_names(&fields, &catalog);
	assert_eq!(names[0].1, "Trajan");
	fields
		.iter_mut()
		.find(|f| f.label == "Owner")
		.unwrap()
		.value = Value::Int(Owner::FIRST.key());
	assert!(forms::placed::leader_names(&fields, &catalog).is_empty());
	fields
		.iter_mut()
		.find(|f| f.label == "Owner")
		.unwrap()
		.value = Value::Int(rome.key());
	fields
		.iter_mut()
		.find(|f| f.label == "Unit type")
		.unwrap()
		.value = Value::Int(0);
	assert!(forms::placed::leader_names(&fields, &catalog).is_empty());
}

#[test]
#[ignore = "requires Conquests rules and map artwork"]
fn minimap_starts_and_player_filters_follow_history() {
	let root = install();
	let mut view = ScenarioView::fresh(&root, true).unwrap();
	let map = super::objects::plain(&view);
	view.apply(&root, map).unwrap();
	let fourth = Owner { kind: 3, id: 3 };
	view.overview = Overview::Owner(fourth);
	let placed = objects::place(&view.catalog(), 30, Owner::FIRST, Placement::Start).unwrap();
	view.apply(&root, placed).unwrap();
	assert_eq!(view.world.as_ref().unwrap().territory.starts, [30]);
	assert_eq!(view.overview, Overview::Owner(fourth));
	let mut fewer = view.document.data().clone();
	crate::scenario::resize_players(&mut fewer, &view.defaults, 3, false).unwrap();
	view.apply(&root, fewer).unwrap();
	assert_eq!(view.overview, Overview::Territory);
	view.history(&root, false).unwrap();
	view.overview = Overview::Owner(fourth);
	view.history(&root, true).unwrap();
	assert_eq!(view.overview, Overview::Territory);
	view.history(&root, false).unwrap();
	view.history(&root, false).unwrap();
	assert!(view.world.as_ref().unwrap().territory.starts.is_empty());
}

#[test]
#[ignore = "requires installed Conquests rules"]
fn save_and_update_in_installed_scenarios() {
	let dir = tempfile::tempdir().unwrap();
	let root = dir.path().canonicalize().unwrap();
	let scenarios = root.join("Conquests/Scenarios");
	fs::create_dir_all(&scenarios).unwrap();
	let rules = "Conquests/conquests.biq";
	fs::copy(install().join(rules), root.join(rules)).unwrap();

	let path = scenarios.join("Island.biq");
	let mut view = ScenarioView::fresh(&root, true).unwrap();
	view.save(&root, &path).unwrap();
	assert_eq!(view.document.path(), path);
	let mut data = view.document.data().clone();
	data.compressed = false;
	view.document.commit(data);
	view.save(&root, &path).unwrap();
	assert_eq!(fs::read(path).unwrap(), view.document.data().bytes());
}

#[test]
#[ignore = "requires Conquests rules and artwork"]
fn preview_searches_beside_an_external_scenario_and_follows_save_as() {
	use crate::forms::{Topic, Value::Text};
	let root = install();
	let mut view = ScenarioView::fresh(&root, true).unwrap();
	let dir = tempfile::tempdir().unwrap();
	for (folder, name) in [
		("Island", "From map"),
		("Common", "Shared"),
		("North", "Northern"),
	] {
		let text = dir.path().join(folder).join("Text");
		fs::create_dir_all(&text).unwrap();
		fs::write(
			text.join("PediaIcons.txt"),
			format!("#ANIMNAME_PRTO_Test\r\n{name}\r\n"),
		)
		.unwrap();
	}
	let visible = |view: &ScenarioView| {
		view.gallery(&root)
			.file("ANIMNAME_PRTO_Test", 0)
			.unwrap()
			.to_string()
	};
	let source = dir.path().join("Island.biq");
	view.save(&root, &source).unwrap();
	assert_eq!(visible(&view), "From map");
	let mut data = view.document.data().clone();
	super::setup::change(
		&mut data,
		&view.defaults,
		Topic::Scenario,
		0,
		&[("Search folders", Text("Missing\nCommon\nNorth".into()))],
	)
	.unwrap();
	view.apply(&root, data).unwrap();
	assert_eq!(visible(&view), "Shared");
	view.history(&root, false).unwrap();
	assert_eq!(visible(&view), "From map");
	let path = dir.path().join("North.biq");
	view.save(&root, &path).unwrap();
	assert_eq!(visible(&view), "Northern");
	let reopened = ScenarioView::load(&root, &path).unwrap();
	assert_eq!(visible(&reopened), "Northern");
	view.history(&root, true).unwrap();
	assert_eq!(visible(&view), "Shared");
	assert_eq!(fs::read(&source).unwrap(), fs::read(&path).unwrap());
}

#[test]
#[ignore = "requires Conquests rules and artwork"]
fn asset_check_uses_installed_and_embedded_files() {
	let root = install();
	let repo = Path::new(env!("CARGO_MANIFEST_DIR")).join("../..");
	for (mut view, expected) in [
		(
			ScenarioView::load(
				&root,
				&root.join("Conquests/Conquests/8 Napoleonic Europe.biq"),
			)
			.unwrap(),
			&["HussarVictory.wav"][..],
		),
		(
			ScenarioView::fresh(&root, true).unwrap(),
			&["ArmyMiddleRunMove.wav"][..],
		),
		(
			ScenarioView::load(&root, &repo.join("scenarios/Austria.biq")).unwrap(),
			&["ArmyMiddleRunMove.wav"][..],
		),
	] {
		let original = view.document.data().bytes();
		let findings = view.check_assets(&root).unwrap();
		// The Army AMB names a missing sample. Only Austria overrides
		// the stock Hussar WAV with its zero-length format chunk.
		assert!(
			findings.len() == expected.len()
				&& findings
					.iter()
					.zip(expected)
					.all(|(f, name)| f.message.ends_with(name)),
			"{:?}",
			findings
				.iter()
				.map(|f| (&f.name, &f.message))
				.collect::<Vec<_>>()
		);
		assert_eq!(view.document.data().bytes(), original);
	}
}

#[test]
#[ignore = "requires Conquests rules and artwork"]
fn asset_check_links_to_missing_files_in_expanded_rules() {
	use super::setup::change;
	use crate::{
		forms::{Preview, Topic, Value::*},
		roster,
	};
	let root = install();
	let repo = Path::new(env!("CARGO_MANIFEST_DIR")).join("../..");
	let mut view = ScenarioView::load(&root, &repo.join("scenarios/Austria.biq")).unwrap();
	let mut data = view.document.data().clone();
	roster::set_icon(&mut data, b"RACE_AUSTRIA", 1, "Missing.pcx").unwrap();
	roster::set_icon(&mut data, b"ANIMNAME_PRTO_Hussar", 0, "Absent").unwrap();
	change(
		&mut data,
		&view.defaults,
		Topic::Rule(b"RACE"),
		1,
		&[("Ancient Times · reverse", Text("Unknown.flc".into()))],
	)
	.unwrap();
	change(
		&mut data,
		&view.defaults,
		Topic::Rule(b"GOOD"),
		0,
		&[("Icon", Int(87))],
	)
	.unwrap();
	view.apply(&root, data.clone()).unwrap();
	let findings = view.check_assets(&root).unwrap();
	assert_eq!(
		findings.len(),
		5,
		"{:?}",
		findings
			.iter()
			.map(|f| (&f.name, &f.message))
			.collect::<Vec<_>>()
	);
	for f in &findings {
		assert!(
			Topic::Rule(f.tag)
				.fields(&data, &view.defaults, f.id)
				.iter()
				.any(|s| s.preview == f.field)
		);
	}
	assert!(
		findings[0].field == Preview::Animation(4) && findings[0].message.contains("Unknown.flc")
	);
	assert!(findings[1].field == Preview::Embedded("", 1) && findings[1].name == "Austria");
	assert!(
		findings[3].field == Preview::Embedded("ANIMNAME_", 0)
			&& findings[3].message.contains("Absent")
	);
	assert!(findings[4].field == Preview::Icon(b"GOOD"));
	assert_eq!(view.document.data().bytes(), data.bytes());
	view.history(&root, false).unwrap();
	let restored = view.check_assets(&root).unwrap();
	assert_eq!(restored.len(), 1);
	assert!(restored[0].message.ends_with("ArmyMiddleRunMove.wav"));
}

#[test]
#[ignore = "requires installed Conquests assets"]
fn asset_check_reads_every_action_and_rechecks_scenario_overrides() {
	let root = install();
	let mut view = ScenarioView::fresh(&root, true).unwrap();
	let dir = tempfile::tempdir().unwrap();
	view.save(&root, &dir.path().join("Island.biq")).unwrap();
	let assets = dir.path().join("Island");
	let warrior = assets.join("Art/Units/Warrior");
	fs::create_dir_all(&warrior).unwrap();
	let ini = warrior.join("Warrior.INI");
	fs::write(
		&ini,
		b"[Animations]\r\nDEFAULT=WarriorDefault.flc\r\nRUN=Broken.flc\r\n\
		  ATTACK1=Absent.flc\r\nPLANT=\r\n[Timing]\r\nRUN=0.5\r\n\
		  [Sound Effects]\r\nRUN=Missing.amb\r\nATTACK1=Silent.wav\r\nPLANT=Bad.wav\r\n\
		  [Palette]\r\nPALETTE=Lost.pal\r\n",
	)
	.unwrap();
	fs::write(warrior.join("Broken.flc"), b"broken").unwrap();
	fs::write(warrior.join("Bad.wav"), b"bad").unwrap();
	let issues = |view: &mut ScenarioView| {
		view.check_assets(&root)
			.unwrap()
			.into_iter()
			.filter(|f| f.name == "Warrior")
			.map(|f| f.message)
			.collect::<Vec<_>>()
	};
	let messages = issues(&mut view);
	assert_eq!(messages.len(), 6, "{messages:?}");
	for (action, file) in [
		("Palette", "Lost.pal"),
		("RUN animation", "Broken.flc"),
		("ATTACK1 animation", "Absent.flc"),
		("RUN sound", "Missing.amb"),
		("ATTACK1 sound", "Silent.wav"),
		("PLANT sound", "Bad.wav"),
	] {
		assert!(
			messages
				.iter()
				.any(|m| m.contains(action) && m.ends_with(file)),
			"{messages:?}"
		);
	}
	fs::write(
		&ini,
		b"[Animations]\nDEFAULT=\n[Sound Effects]\nDEFAULT=WarriorDeath.wav\n",
	)
	.unwrap();
	let messages = issues(&mut view);
	assert_eq!(messages.len(), 1);
	assert!(messages[0].contains("no default animation"));
	fs::remove_file(ini).unwrap();
	assert!(issues(&mut view).is_empty());
}

#[test]
#[ignore = "requires installed Conquests assets"]
fn asset_check_follows_era_and_variant_folders_and_building_pictures() {
	let root = install();
	let mut view = ScenarioView::fresh(&root, true).unwrap();
	let dir = tempfile::tempdir().unwrap();
	view.save(&root, &dir.path().join("Island.biq")).unwrap();
	let text = dir.path().join("Island/Text");
	fs::create_dir_all(&text).unwrap();
	let mut icons = fs::read(root.join("Conquests/Text/PediaIcons.txt")).unwrap();
	for (old, new) in [
		("Worker Modern Times", "Missing worker"),
		("Enslaved Worker", "Missing captive"),
		("SciLeader", "Missing scientist"),
		("barracksindmodsmall.pcx", "missing.pcx"),
		("pyramid.pcx", "missing-splash.pcx"),
	] {
		let pos = icons
			.windows(old.len())
			.position(|v| v == old.as_bytes())
			.unwrap();
		icons.splice(pos..pos + old.len(), new.bytes());
	}
	fs::write(text.join("PediaIcons.txt"), icons).unwrap();
	let messages = view
		.check_assets(&root)
		.unwrap()
		.into_iter()
		.map(|f| f.message)
		.collect::<Vec<_>>();
	for (label, file) in [
		("Industrial", "Missing worker"),
		("Captured", "Missing captive"),
		("Scientific leader", "Missing scientist"),
		("Small building icon", "missing.pcx"),
		("Wonder splash", "missing-splash.pcx"),
	] {
		assert!(
			messages
				.iter()
				.any(|m| m.contains(label) && m.contains(file)),
			"{messages:?}"
		);
	}
}

#[test]
fn map_sprites_have_a_transparent_border_in_every_color_mode() {
	use crate::art::{MapColors, Sprite};
	let mut original = image::RgbaImage::new(2, 1);
	original.put_pixel(1, 0, image::Rgba([82, 181, 181, 255]));
	let sprite = Sprite::new(original.clone(), 0, 0);
	let mut colors = MapColors::Full;
	for expected in [
		0xb5b552, 0x4a4aad, 0x7a7a7a, 0x7a0000, 0x007a00, 0x00007a, 0x7a7a00, 0x7a007a, 0x007a7a,
	] {
		let pic = sprite.map_picture(colors);
		assert!(std::sync::Arc::ptr_eq(
			&pic,
			&sprite.clone().map_picture(colors)
		));
		assert_eq!(colors.rgb(0xb5b552), expected);
		let mut padded = image::RgbaImage::new(4, 3);
		padded.put_pixel(2, 1, image::Rgba((expected | 0xff000000).to_le_bytes()));
		assert_eq!(pic.as_bytes(0).unwrap(), padded.as_raw());
		assert_eq!(sprite.img.as_bytes(0).unwrap(), original.as_raw());
		colors = colors.next();
	}
	assert_eq!(colors, MapColors::Full);
}

#[test]
#[ignore = "requires Conquests rules and map artwork"]
fn whole_edge_tiles_are_visible_and_reachable() {
	use crate::{art::MapColors, map::Camera};
	let root = install();
	let mut view = ScenarioView::fresh(&root, true).unwrap();
	let map = super::objects::plain(&view);
	view.apply(&root, map).unwrap();
	for wrap in [1, 0, 2, 3, 5] {
		let mut setup = crate::generation::Setup::from(&view.catalog());
		setup.grid.wrap = wrap;
		let draft = crate::generation::configure(&root, view.document.data(), setup).unwrap();
		view.apply(&root, draft).unwrap();
		let world = view.world.as_ref().unwrap();
		for i in 0..world.cells.len() {
			let (x, y) = world.coords(i);
			if x > 0 && x < world.width - 1 && y > 0 && y < world.height - 2 {
				continue;
			}
			let center = world.center(i);
			for zoom in [0.125, 1., 5.] {
				let mut camera = Camera {
					width: 566.,
					height: 482.,
					zoom,
					..Camera::default()
				};
				camera.reveal(center);
				camera.constrain(world);
				let (a, b) = camera.visible(center).unwrap();
				assert!(a >= 64. && a <= camera.width - 64., "{x} {y} {zoom} {a}");
				assert!(b >= 50. && b <= camera.height - 50., "{x} {y} {zoom} {b}");
			}
			for (u, v) in [(0, 0), (-48, 0), (48, 0), (0, 24), (0, -24)] {
				let a = center.0 as i32 + u;
				let b = center.1 as i32 + v;
				let pic = world
					.terrain
					.chunk((a / SIDE, b / SIDE), LAND, 1., MapColors::Full)
					.unwrap();
				let at = (1 + b % SIDE) * pic.size(0).width.0 + 1 + a % SIDE;
				let alpha = pic.as_bytes(0).unwrap()[at as usize * 4 + 3];
				assert_eq!(alpha, 255, "wrap {wrap}, ({x},{y}) + ({u},{v})");
			}
		}
	}
}
