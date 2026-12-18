//! Checks the scenario loader and writer against known inputs in the game's
//! rules and scenario folders. Each row maps a file's digest to digests of
//! the loaded state, rewritten scenario, and saved game's "BIC " record.
//! Without `CIV3_DIR` the test does nothing.
//!
//! Each file is exploded as during a normal load, then loaded into a fresh
//! scenario. The comparison excludes sections that need more than the
//! scenario itself, including the map (WCHR, WMAP, TILE, CONT),
//! `FLAV` (cut out of the input because its reset touches the engine text
//! buffer and it cannot be skipped by record length), and `TFRM` in pre-11.15
//! files (whose fix-up reads labels). The dump omits scenario fields not set by
//! BIQ sections (the record base, paths and folders, battle, map, and
//! post-BIQ game fields).

use std::collections::BTreeMap;

use civ3_base::dcl;
use civ3_base::hash::{FNV_BASIS, Hasher, fnv1a64};
use civ3_engine::state::EngineState;

use crate::biq::game_rules::{Rules, ScenarioGameInfo};
use crate::scenario::Scenario;
use crate::state::{Cx, GameState};

use crate::testing::headless::Headless;
use crate::testing::load::Scratch;
use crate::testing::{files, game_path, scenario_inputs};

const EXPECTED: &str = include_str!("tests/expected.txt");

/// The rules' sections but FLAV, the map's objects (SLOC, CITY, UNIT and
/// CLNY), GAME and LEAD.
const RULES_BITS: u32 = 0xffff;
const WORKER_JOBS_BIT: u32 = 0x4000;
const OBJECTS_BITS: u32 = 0xf;
const SETUP_BITS: u32 = 3;

/// The scenario's fields the comparison leaves out.
const UNSET_FIELDS: [&str; 21] = [
	"io",
	"rules_kind",
	"default_rules_kind",
	"loaded",
	"rules_file",
	"path",
	"file",
	"path_changed",
	"loaded_from_stream",
	"from_saved_game",
	"civ3_folder",
	"ptw_folder",
	"load_path",
	"found",
	"flavors",
	"screen_width",
	"screen_height",
	"map_zoomed",
	"explosion_palette",
	"battle_manager",
	"map",
];

#[test]
fn scenario_dump_exclusions_name_existing_fields() {
	use civ3_base::hash::{Fields as _, Overrides};

	Overrides {
		skip: &UNSET_FIELDS,
		..Overrides::NONE
	}
	.check(Scenario::NAMES);
}

/// The DCL's callbacks on a file in memory.
struct Memory<'a> {
	input: &'a [u8],
	output: Vec<u8>,
}

impl dcl::Io for Memory<'_> {
	fn read(&mut self, buffer: &mut [u8]) -> u32 {
		let n = buffer.len().min(self.input.len());
		buffer[..n].copy_from_slice(&self.input[..n]);
		self.input = &self.input[n..];
		n as u32
	}
	fn write(&mut self, buffer: &[u8]) {
		self.output.extend_from_slice(buffer);
	}
}

/// The file exploded, or as it is where it can't be (decompress_file).
pub(crate) fn exploded(bytes: &[u8]) -> Vec<u8> {
	let mut io = Memory {
		input: bytes,
		output: Vec::new(),
	};
	let mut work = dcl::ExplodeWork::new();
	if dcl::explode(&mut io, &mut work) == dcl::OK {
		io.output
	} else {
		bytes.to_vec()
	}
}

fn dword(bytes: &[u8], at: usize) -> u32 {
	bytes
		.get(at..at + 4)
		.map_or(0, |b| u32::from_le_bytes(b.try_into().unwrap()))
}

/// The file's version as the loader compares it (version.rs): its VER#
/// record's major and minor.
fn version(bytes: &[u8]) -> Scenario {
	let mut s = Scenario::default();
	s.version.major = dword(bytes, 24);
	s.version.minor = dword(bytes, 28);
	s
}

/// The file without its FLAV section: its tag, version, count and each
/// flavour's version, name, count and relations. The other sections are
/// their tag, count and records of a length each (CULT's 8 bytes more
/// before 4.00).
pub(crate) fn without_flavors(mut b: Vec<u8>, old_cultures: bool) -> Vec<u8> {
	let mut pos = 4;
	while pos + 4 <= b.len() {
		let tag = dword(&b, pos);
		if tag == civ3_base::fourcc(b"FLAV") {
			let count = dword(&b, pos + 8);
			let mut end = pos + 12;
			for _ in 0..count {
				if end >= b.len() {
					break;
				}
				end += 4 + 256;
				end += 4 + 4 * dword(&b, end) as usize;
			}
			b.drain(pos..end.min(b.len()));
			continue;
		}
		pos += 4;
		if tag == civ3_base::fourcc(b"CULT") && old_cultures {
			pos += 8;
		}
		let count = dword(&b, pos) as i32;
		pos += 4;
		for _ in 0..count {
			if pos >= b.len() {
				break;
			}
			pos += 4 + dword(&b, pos) as i32 as isize as usize;
		}
	}
	b
}

/// The dump's lines of the scenario's compared fields, and their digest.
fn compared(dump: &[u8]) -> (Vec<u8>, u64) {
	let mut kept = Vec::new();
	for line in dump.split_inclusive(|&b| b == b'\n') {
		let Some(rest) = line.strip_prefix(b"scenario.") else {
			continue;
		};
		let end = rest
			.iter()
			.position(|&b| matches!(b, b'.' | b'[' | b' '))
			.unwrap_or(rest.len());
		if UNSET_FIELDS.iter().any(|f| f.as_bytes() == &rest[..end]) {
			continue;
		}
		kept.extend_from_slice(line);
	}
	let digest = fnv1a64(&kept, FNV_BASIS);
	(kept, digest)
}

#[test]
fn scenario_load_and_write_match_expected() {
	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	let install = std::fs::canonicalize(install).unwrap();
	let scratch = Scratch::new("biq");
	let overlay = scratch.0.join("overlay");
	std::fs::create_dir_all(&overlay).unwrap();
	let _files = files(&install, Some(&overlay));

	let mut expected: BTreeMap<_, _> = EXPECTED
		.lines()
		.map(|line| {
			let (hash, outputs) = line.split_once(' ').unwrap();
			(u64::from_str_radix(hash, 16).unwrap(), outputs)
		})
		.collect();
	let total = expected.len();
	let mut failures = Vec::new();
	for (path, source, input_hash) in scenario_inputs() {
		let Some(line) = expected.remove(&input_hash) else {
			continue;
		};
		let bytes = exploded(&source);
		let file_version = version(&bytes);
		let file_version = crate::biq::version::ScenarioVersionInfo::of(&file_version);
		let mut rules = RULES_BITS;
		if file_version.unrounded_below(11.15) {
			rules &= !WORKER_JOBS_BIT;
		}
		let bytes = without_flavors(bytes, file_version.unrounded_below(4.0));
		let input = scratch.0.join("in.biq");
		std::fs::write(&input, &bytes).unwrap();

		let mask = [rules, OBJECTS_BITS, SETUP_BITS, u32::MAX, u32::MAX];
		// Reset leaves bytes after the scenario name's NUL. The writer
		// includes those bytes, so each input needs a fresh scenario.
		let mut es = EngineState::new();
		let mut gs = GameState::new(&mut es);
		let mut ui = Headless::default();
		gs.scenario.io.fourcc = civ3_base::fourcc(b"BIC ");
		gs.scenario.game_setup = ScenarioGameInfo::new();
		gs.scenario.rules = Rules::new();
		gs.scenario.version.reset();
		gs.scenario.first_human_player = -1;
		let mut cx = Cx {
			gs: &mut gs,
			es: &mut es,
			ui: &mut ui,
		};
		assert_eq!(
			Scenario::load(&mut cx, &game_path(&input), &mask),
			0,
			"{}",
			path.display()
		);

		let mut dump = Vec::new();
		{
			let mut h = Hasher::with_dump(&mut dump);
			h.group("scenario", |h| gs.scenario.visit_in(h, &gs.tiles));
		}
		let (kept, digest) = compared(&dump);

		let output = scratch.0.join("out.biq");
		let write_mask = [rules, OBJECTS_BITS, SETUP_BITS, 0, 0];
		let w = Scenario::write_file(&mut gs, &game_path(&output), write_mask);
		let written = std::fs::read(&output).unwrap_or_default();
		let written_digest = fnv1a64(&written, FNV_BASIS);

		// The saved game's record of the scenario, with the default rules its
		// own: GAME and LEAD after VER#.
		gs.scenario.loaded = 1;
		gs.scenario.rules_kind = 1;
		gs.scenario.default_rules_kind = 1;
		let mut record = vec![0; 0x40_0000];
		let mut cx = Cx {
			gs: &mut gs,
			es: &mut es,
			ui: &mut ui,
		};
		let n = Scenario::write_data(&mut cx, &mut record);
		record.truncate(n as usize);
		assert!(ui.errors.is_empty(), "{}: {:?}", path.display(), ui.errors);
		let record_digest = fnv1a64(&record, FNV_BASIS);

		let got = format!("{digest:016x} {written_digest:016x} {record_digest:016x}");
		if got != line || !w {
			// What differs, kept for inspection.
			let kept_dir = std::env::temp_dir().join("civ3-biq-differences");
			std::fs::create_dir_all(&kept_dir).unwrap();
			std::fs::write(kept_dir.join(format!("{input_hash:016x}.dump")), &kept).unwrap();
			std::fs::write(kept_dir.join(format!("{input_hash:016x}.biq")), &written).unwrap();
			std::fs::write(kept_dir.join(format!("{input_hash:016x}.bic")), &record).unwrap();
			failures.push(format!(
				"{}: {got} (expected {line}; write {w}; kept in {})",
				path.display(),
				kept_dir.display()
			));
		}
	}
	let checked = total - expected.len();
	assert!(
		checked > 0,
		"no known scenario inputs in {}",
		install.display()
	);
	eprintln!("checked {checked} of {total} distinct scenario inputs");
	assert!(
		failures.is_empty(),
		"{} files differ:\n{}",
		failures.len(),
		failures.join("\n")
	);
}

#[test]
fn earth_randomizes_resources_only_at_game_start() {
	use crate::biq::map_records::RANDOMIZE_RESOURCES;
	use crate::interface::Interface;
	use crate::map::Civ3World;
	use crate::testing::load::Session;
	use crate::testing::rules::TempOverlay;

	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	let scratch = TempOverlay::new("earth-resources");
	let overlay = scratch.path();
	let _files = files(&std::fs::canonicalize(install).unwrap(), Some(overlay));
	let path = overlay.join("Conquests/World.biq");
	let earth = include_bytes!("../../../../scenarios/Earth - Random Resources.biq");
	let layout = |gs: &GameState| {
		gs.scenario
			.map
			.tiles
			.as_ref()
			.unwrap()
			.iter()
			.map(|&tile| gs.tiles[tile].resource())
			.collect::<Vec<_>>()
	};
	let start = |players: usize, seed: u32, iron_and_horses: i32| {
		let mut session = Session::start();
		std::fs::write(&path, earth).unwrap();
		assert_eq!(Scenario::load_default(&mut session.cx(), true), 0);
		assert_eq!(
			Scenario::load_custom(&mut session.cx(), Some(b"World.biq"), None, &[!0; 5], 0),
			0
		);
		assert_eq!(session.gs.map_options, RANDOMIZE_RESOURCES);
		let stored = layout(&session.gs);
		let world_seed = session.gs.scenario.map.seed;
		session.ui.set_screen_player(1);
		let mut cx = session.cx();
		cx.gs.scenario.game_setup.is_scenario = 1;
		cx.gs.game.difficulty = 2;
		cx.gs.game.random.state = 9876;
		let mut expected = cx.gs.game.random;
		expected.draw(0xffff); // The starting site search draws once.
		cx.gs.scenario.map.civ_count = players as i32;
		let mut civs: [i32; 32] = std::array::from_fn(|i| i as i32 + 1);
		Civ3World::config_loaded_world(&mut cx, players as i32, &mut civs, Some(seed));
		assert_eq!(cx.gs.map_options, 0);
		assert_eq!(cx.gs.game.random, expected);
		let map = &cx.gs.scenario.map;
		assert_eq!(map.seed, world_seed);
		assert!(map.start_locations[1..=players].iter().all(|&s| s >= 0));
		let placed = layout(cx.gs);
		assert!(stored != placed);
		let mut counts = vec![0; cx.gs.scenario.resource_count as usize];
		for (&tile, &resource) in map.tiles.as_ref().unwrap().iter().zip(&placed) {
			if resource >= 0 {
				assert!(!cx.gs.tiles[tile].has_goody_hut(0));
				counts[resource as usize] += 1;
			}
		}
		assert_eq!(map.resource_counts.as_ref().unwrap(), &counts);
		assert_eq!(&counts[..2], &[iron_and_horses; 2]);
		(session, placed, civs)
	};
	let first = start(8, 0, 9).1;
	assert!(first == start(8, 0, 9).1);
	assert!(first != start(8, 1, 9).1);
	let (mut session, placed, civs) = start(31, 12345, 36);
	let mut opponents = [-1; 32];
	opponents[..30].copy_from_slice(&civs[1..31]);
	crate::game_start::setup_game(
		&mut session.cx(),
		31,
		&mut opponents,
		civs[0],
		Default::default(),
		false,
	);
	Civ3World::place_map_objects(&mut session.cx());
	let starts = session.gs.scenario.map.start_locations;
	let counts = session.gs.scenario.map.resource_counts.clone();
	assert!(session.save(b"World.SAV") > 0);
	assert_eq!(
		&std::fs::read(overlay.join("Conquests/World.SAV")).unwrap()[..6],
		b"CIV3\0\x1a"
	);
	std::fs::remove_file(path).unwrap();
	assert_eq!(Scenario::load_default(&mut session.cx(), true), 0);
	assert_eq!(session.load(b"World.SAV"), crate::save::load::LOADED);
	assert!(layout(&session.gs) == placed);
	assert_eq!(session.gs.scenario.map.start_locations, starts);
	assert_eq!(session.gs.scenario.map.resource_counts, counts);
	assert!(session.ui.errors.is_empty());
}

#[test]
fn giant_world_saves_use_conquests_sizes() {
	use crate::interface::Interface;
	use crate::testing::load::Session;
	use crate::testing::rules::TempOverlay;

	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	let scratch = TempOverlay::new("world-sizes");
	let overlay = scratch.path();
	let _files = files(&std::fs::canonicalize(install).unwrap(), Some(overlay));
	for (index, name, side, count) in [(4, "Huge", 160, 12800), (5, "Giant", 362, 65522)] {
		let mut session = Session::start();
		let path = overlay.join("Conquests/Giant World.biq");
		std::fs::write(
			&path,
			include_bytes!("../../../../scenarios/Giant World.biq"),
		)
		.unwrap();
		assert_eq!(Scenario::load_default(&mut session.cx(), true), 0);
		let stock = session.gs.scenario.world_sizes.clone().unwrap();
		assert_eq!(
			Scenario::load_custom(
				&mut session.cx(),
				Some(b"Giant World.biq"),
				None,
				&[!0; 5],
				0
			),
			0
		);
		let rules = &session.gs.scenario;
		assert_eq!((rules.version.major, rules.version.minor), (13, 1));
		assert_eq!(rules.size_choices(), 6);
		assert!(rules.world_sizes.as_ref().unwrap().starts_with(&stock));
		assert!(session.gs.expanded_civs.is_none());
		assert!(session.ui.errors.is_empty());
		session.ui.set_screen_player(1);
		session.gs.scenario.map.world.world_size = index;
		session.gs.new_game.seed = 1205;
		session.gs.new_game.factions = [0; 31];
		for (i, faction) in session.gs.new_game.factions[..16].iter_mut().enumerate() {
			*faction = (i + 1) as i32;
		}
		assert_eq!(crate::new_game::config_game(&mut session.cx(), 2), 0);
		let check = |session: &Session| {
			let rules = &session.gs.scenario;
			assert_eq!((rules.version.major, rules.version.minor), (12, 8));
			assert_eq!(rules.world_size_count, 5);
			let map = &rules.map;
			assert_eq!((map.width, map.height, map.tile_count), (side, side, count));
			assert_eq!(map.world.world_size, 4);
			assert_eq!(
				rules.world_sizes.as_ref().unwrap()[4].name.view(),
				name.as_bytes()
			);
		};
		check(&session);
		assert!(session.save(b"World.SAV") > 0);
		let save = std::fs::read(overlay.join("Conquests/World.SAV")).unwrap();
		assert_eq!(&save[..6], b"CIV3\0\x1a");
		std::fs::remove_file(path).unwrap();
		assert_eq!(Scenario::load_default(&mut session.cx(), true), 0);
		assert_eq!(session.load(b"World.SAV"), crate::save::load::LOADED);
		check(&session);
		assert!(session.ui.errors.is_empty());
	}
}

const AUSTRIA: &[u8] = include_bytes!("../../../../scenarios/Austria.biq");

#[test]
fn austria_regicide_save() {
	use crate::biq::unit_type::UnitPrototype;
	use crate::engine::graphics::unit_art::{AnimationAt, UnitArtRules};
	use crate::interface::Interface;
	use crate::player::Leader;
	use crate::state::{find_unit, scenario};
	use crate::testing::load::Session;
	use crate::testing::rules::TempOverlay;
	use civ3_engine::animation::Animation;
	use civ3_engine::unit_art::UnitArt;

	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	let scratch = TempOverlay::new("expanded-civs");
	let overlay = scratch.path();
	let _files = files(&std::fs::canonicalize(install).unwrap(), Some(overlay));
	let mut session = Session::start();
	let path = overlay.join("Conquests/Austria.biq");
	std::fs::write(path, AUSTRIA).unwrap();
	let all = [u32::MAX; 5];
	assert_eq!(Scenario::load_default(&mut session.cx(), true), 0);
	let original = session.gs.scenario.civilizations.clone().unwrap();
	assert_eq!(original.len(), 32);
	assert_eq!(
		Scenario::load_custom(&mut session.cx(), Some(b"Austria.biq"), None, &all, 0),
		0
	);
	let rules = &session.gs.scenario;
	assert_eq!((rules.version.major, rules.version.minor), (13, 0));
	assert_eq!(rules.civilization_count, 33);
	assert!(rules.civilizations.as_ref().unwrap().starts_with(&original));
	assert!((1..33).all(|civ| rules.game_setup.is_playable(civ)));
	let at = scenario::civilization(&session.gs, 32);
	assert_eq!(at.name.view(), b"Austria");
	assert_eq!(at.leader_name.view(), b"Charles V");
	assert_eq!(at.traits, 33);
	assert_eq!(at.free_techs, [1, 5, -1, -1]);
	assert_eq!(at.diplomacy_text, 26);
	assert_eq!(at.city_name_count, 25);
	assert_eq!(at.city_names.as_ref().unwrap()[0].text.view(), b"Vienna");
	assert_eq!(at.scientific_leader_count, 5);
	let king = at.king_unit;
	assert_eq!(
		scenario::unit_type(&session.gs, king).name.view(),
		b"Charles V"
	);
	assert!(scenario::unit_type(&session.gs, king).has_ability(UnitPrototype::KING as i32));
	let cavalry = 17;
	let hussar = scenario::unit_type(&session.gs, cavalry).upgrade_to;
	let unit = scenario::unit_type(&session.gs, hussar);
	assert_eq!(unit.name.view(), b"Hussar");
	assert_eq!(
		(unit.attack, unit.defence, unit.movement, unit.shield_cost),
		(7, 3, 3, 80)
	);
	assert!(unit.has_ability(UnitPrototype::STARTS_GOLDEN_AGE as i32));
	assert!((0..32).all(|id| !session.gs.unit_available_to(hussar, id)));

	// Use the automatic setup with the loaded scenario and fixed opponents.
	session.ui.set_screen_player(1);
	session.gs.scenario.map.world.world_size = 0;
	session.gs.new_game.seed = 584;
	session.gs.new_game.rules |= 0x800; // Regicide
	session.gs.new_game.factions = [0; 31];
	session.gs.new_game.factions[..4].copy_from_slice(&[32, 1, 31, 33]);
	assert_eq!(crate::new_game::config_game(&mut session.cx(), 2), 0);
	assert!(Leader::has_tech(&session.gs, 1, 1) && Leader::has_tech(&session.gs, 1, 5));
	assert!(
		(0..=session.gs.unit_list.last)
			.filter_map(|i| find_unit(&session.gs, i))
			.any(|u| session.gs.units[u].owner == 1 && session.gs.units[u].r#type == king)
	);
	assert!(session.save(b"Austria.SAV") > 0);
	let save = std::fs::read(overlay.join("Conquests/Austria.SAV")).unwrap();
	assert_eq!(&save[..6], b"CIVR\0\x1a");
	assert!(crate::save::save::save_present_with_guid(
		b"Austria.SAV",
		save[14..30].try_into().unwrap()
	));
	assert_eq!(Scenario::load_default(&mut session.cx(), true), 0);
	assert_eq!(session.gs.scenario.civilization_count, 32);
	assert!(session.gs.expanded_civs.is_none());
	assert_eq!(session.load(b"Austria.SAV"), crate::save::load::LOADED);
	assert_eq!(session.gs.players[1].race, 32);
	assert_eq!(session.gs.players[2].race, 1);
	assert_eq!(session.gs.players[3].race, 31);
	assert!(Leader::may_build_unit_type(&session.gs, 1, hussar));
	assert!(!Leader::may_build_unit_type(&session.gs, 1, cavalry));
	assert!(Leader::may_build_unit_type(&session.gs, 2, cavalry));
	assert!(Leader::may_build_unit_type(&session.gs, 1, 0));
	assert!(!Leader::may_build_unit_type(&session.gs, 0, 0));
	let mut art = [0; 260];
	Scenario::type_art_path(&mut session.cx(), hussar, 0, &mut art);
	let animation = session.es.animations.insert(Animation::default());
	UnitArt::load_animation(
		&mut session.cx(),
		civ3_base::text::until_nul(&art),
		AnimationAt::Engine(animation),
		1,
		u32::MAX,
		1,
		false,
	);
	let art = &session.es.unit_type_arts[session.es.animations[animation].art().unwrap()];
	for kind in [Animation::IDLE, Animation::RUN, Animation::ATTACK] {
		assert_ne!(art.anim_exists(kind as u32), 0);
	}
	assert_ne!(
		scenario::civilization(&session.gs, 32).is_active_race(&session.gs),
		0
	);
	session.gs.set_civ_in_play(32, false);
	assert_eq!(
		scenario::civilization(&session.gs, 32).is_active_race(&session.gs),
		0
	);
	assert_ne!(
		scenario::civilization(&session.gs, 0).is_active_race(&session.gs),
		0
	);
	assert!(session.ui.errors.is_empty());
}

#[test]
fn expanded_civ_limit_requires_opt_in() {
	use crate::state::scenario;

	let scratch = Scratch::new("roster");
	let _files = files(scratch.path(), None);
	let path = scratch.path().join("rules.biq");
	let name = game_path(&path);
	let mask = [0xc00, 0, 0, 0, 0]; // PRTO and RACE
	let mut es = EngineState::new();
	let mut gs = GameState::new(&mut es);
	let mut ui = Headless::default();
	let mut cx = Cx {
		gs: &mut gs,
		es: &mut es,
		ui: &mut ui,
	};
	std::fs::write(&path, without_flavors(exploded(AUSTRIA), false)).unwrap();
	assert_eq!(Scenario::load(&mut cx, &name, &mask), 0);
	assert_eq!(cx.gs.scenario.civilization_count, 33);
	assert_ne!(cx.gs.civ_bit(0), cx.gs.civ_bit(32));

	// Check the last bit of the high word independently of the low one.
	let hussar = scenario::unit_type(cx.gs, 17).upgrade_to;
	let rules = &mut cx.gs.scenario;
	let civs = rules.civilizations.as_mut().unwrap();
	for id in 33..64 {
		let mut next = civs[32].clone();
		next.id = id;
		civs.push(next);
	}
	rules.civilization_count = 64;
	cx.gs.expanded_civs.as_mut().unwrap().unit_masks[hussar as usize] |= 1 << 31;
	cx.gs.set_civ_in_play(63, true);
	assert!(Scenario::write_file(cx.gs, &name, mask));
	cx.gs.expanded_civs = None;
	assert_eq!(Scenario::load(&mut cx, &name, &mask), 0);
	assert_eq!(cx.gs.scenario.civilization_count, 64);
	assert_ne!(scenario::civilization(cx.gs, 63).is_active_race(cx.gs), 0);
	assert_eq!(scenario::civilization(cx.gs, 31).is_active_race(cx.gs), 0);
	assert!(cx.gs.unit_available_to(hussar, 63));
	assert!(!cx.gs.unit_available_to(hussar, 31));
	assert_eq!(cx.gs.civ_bit(64), 0);

	// Version 1 has no space for a 65th record.
	let mut bytes = std::fs::read(&path).unwrap();
	assert_eq!((dword(&bytes, 24), dword(&bytes, 28)), (13, 0));
	let marker = bytes.windows(4).position(|w| w == b"XCIV").unwrap();
	let count = marker + 12 + dword(&bytes, marker + 8) as usize + 4;
	bytes[count..count + 4].copy_from_slice(&65u32.to_le_bytes());
	std::fs::write(&path, &bytes).unwrap();
	assert_ne!(Scenario::load(&mut cx, &name, &mask), 0);
	bytes[count..count + 4].copy_from_slice(&64u32.to_le_bytes());

	// Both markers are required. A missing high word must not silently
	// truncate the roster, and legacy readers skip unknown sections.
	bytes[marker..marker + 4].copy_from_slice(b"SKIP");
	std::fs::write(&path, &bytes).unwrap();
	assert_eq!(Scenario::load(&mut cx, &name, &mask), 7);
	// A 13.02 map can use either roster, but 64 records still need XCIV.
	bytes[28..32].copy_from_slice(&2u32.to_le_bytes());
	std::fs::write(&path, &bytes).unwrap();
	assert_ne!(Scenario::load(&mut cx, &name, &mask), 0);
	bytes[marker..marker + 4].copy_from_slice(b"XCIV");
	std::fs::write(&path, &bytes).unwrap();
	assert_eq!(Scenario::load(&mut cx, &name, &mask), 0);
	assert!(cx.gs.unit_available_to(hussar, 63));
	bytes[24..28].copy_from_slice(&12u32.to_le_bytes());
	bytes[28..32].copy_from_slice(&8u32.to_le_bytes());
	std::fs::write(&path, bytes).unwrap();
	assert_eq!(Scenario::load(&mut cx, &name, &mask), 0);
	assert_eq!(cx.gs.scenario.civilization_count, 32);
	assert!(cx.gs.expanded_civs.is_none());
	assert!(Scenario::write_file(cx.gs, &name, mask));
	let bytes = std::fs::read(path).unwrap();
	assert_eq!((dword(&bytes, 24), dword(&bytes, 28)), (12, 8));
	assert!(!bytes.windows(4).any(|w| w == b"XCIV"));
}
