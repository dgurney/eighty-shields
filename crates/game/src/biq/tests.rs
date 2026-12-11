//! Tests the scenario loader and writer on every `.biq`, `.bix`, and `.bic`
//! file shipped in `CIV3_DIR` against expected digests in `tests/expected.txt`:
//! the scenario's value-hash dump after loading, the rewritten scenario file,
//! the saved game's `"BIC "` record (including its BIQ payload), and the
//! loader's return code. Without `CIV3_DIR` the test does nothing.
//!
//! Each file is exploded as during a normal load, then loaded into a scenario
//! cleared by the BIQ resets for the requested mask. Sections that reach beyond
//! `Scenario` are excluded: map sections (`WCHR`, `WMAP`, `TILE`, `CONT`),
//! `FLAV` (cut out of the input because its reset touches the engine text
//! buffer and it cannot be skipped by record length), and `TFRM` in pre-11.15
//! files (whose fix-up reads labels). The dump omits scenario fields not set by
//! BIQ sections (the record base, paths and folders, battle, map, and
//! post-BIQ game fields).

use std::path::{Path, PathBuf};

use civ3_base::dcl;
use civ3_base::hash::{FNV_BASIS, Hasher, fnv1a64};
use civ3_engine::state::EngineState;

use crate::biq::game_rules::{GameSetup, Rules};
use crate::scenario::Scenario;
use crate::state::{Cx, GameState};

use crate::testing::headless::Headless;
use crate::testing::{files, game_path};

/// Expected digests per scenario file: dump, written file, saved record,
/// loader result, and relative path, one entry per line.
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
	"unknown_331",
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
	"fighter",
	"map",
];

/// The install's scenario files, by their path from the install, in byte
/// order.
fn scenario_files(install: &Path) -> Vec<String> {
	fn walk(dir: &Path, base: &Path, out: &mut Vec<String>) {
		let Ok(entries) = std::fs::read_dir(dir) else {
			return;
		};
		for entry in entries.flatten() {
			let path = entry.path();
			if path.is_dir() {
				walk(&path, base, out);
				continue;
			}
			let extension = path
				.extension()
				.map(|e| e.to_string_lossy().to_ascii_lowercase());
			if matches!(extension.as_deref(), Some("biq" | "bix" | "bic")) {
				let relative = path.strip_prefix(base).unwrap();
				out.push(relative.to_string_lossy().replace('\\', "/"));
			}
		}
	}
	let mut files = Vec::new();
	walk(install, install, &mut files);
	files.sort();
	files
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

/// Resets every BIQ section before loading the next scenario file.
fn empty(s: &mut Scenario) {
	s.sections_loaded = [0; 5];
	s.version.reset();
	s.version.unknown_4 = 0;
	s.old_format = 0;
	s.resize_buildings(0);
	s.resize_citizens(0);
	s.resize_cities(0);
	s.resize_colonies(0);
	s.resize_cultures(0);
	s.resize_difficulties(0);
	s.resize_eras(0);
	s.resize_espionage(0);
	s.resize_experience(0);
	s.resources_resize(0);
	s.resize_governments(0);
	s.resize_leaders(0);
	s.unit_types_resize(0);
	s.resize_civilizations(0);
	s.resize_start_locations(0);
	s.resize_techs(0);
	s.resize_worker_jobs(0);
	s.terrains_resize(0);
	s.resize_units(0);
	s.resize_world_sizes(0);
	s.default_citizen = 0;
	s.lowest_culture_ratio = 0;
	s.lowest_culture_ratio_index = 0;
	s.default_government = 0;
	s.first_human_player = 0;
	s.dated_tech_count = 0;
	s.base_unit_type_count = 0;
	s.transition_government = 0;
	s.game_setup.reset();
	s.game_setup.fantasy_mode = 0;
	s.game_setup.search_path.chars.fill(0);
	s.rules.reset();
	s.rules.unknown_90 = 0;
	s.rules.unknown_94 = 0;
	s.rules.unknown_cc = 0;
	s.biq_size = 0;
}

/// The load sequence's clearing for `mask` (Scenario::load_sequence).
fn clear(s: &mut Scenario, mask: &[u32; 5]) {
	for (loaded, &word) in s.sections_loaded.iter_mut().zip(mask) {
		if word != 0 {
			*loaded = 0;
		}
	}
	if mask[2] != 0 {
		s.resize_leaders(0);
		s.first_human_player = -1;
		s.game_setup.reset();
	}
	if mask[1] != 0 {
		s.resize_start_locations(0);
		s.resize_cities(0);
		s.resize_units(0);
		s.resize_colonies(0);
	}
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

/// A scratch folder of the test's own, removed when it ends.
struct Scratch(PathBuf);

impl Drop for Scratch {
	fn drop(&mut self) {
		let _ = std::fs::remove_dir_all(&self.0);
	}
}

#[test]
fn the_installs_scenarios() {
	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	let install = std::fs::canonicalize(install).unwrap();
	let scratch = Scratch(std::env::temp_dir().join(format!("civ3-biq-{}", std::process::id())));
	let overlay = scratch.0.join("overlay");
	std::fs::create_dir_all(&overlay).unwrap();
	let _files = files(&install, Some(&overlay));

	let mut es = EngineState::new();
	let mut gs = GameState::new(&mut es);
	let mut ui = Headless::default();
	// What the scenario's constructor sets that the checks read: the
	// record's FOURCC and the GAME and RULE objects.
	gs.scenario.io.fourcc = civ3_base::fourcc(b"BIC ");
	gs.scenario.game_setup = GameSetup::new();
	gs.scenario.rules = Rules::new();

	let files = scenario_files(&install);
	let expected_lines: Vec<&str> = EXPECTED.lines().collect();
	assert_eq!(
		files.len(),
		expected_lines.len(),
		"the install's scenario files"
	);
	let mut failures = Vec::new();
	for (index, (relative, line)) in files.iter().zip(&expected_lines).enumerate() {
		let name = line.splitn(5, ' ').nth(4).unwrap();
		assert_eq!(name, relative, "the install's scenario files");

		let bytes = exploded(&std::fs::read(install.join(relative)).unwrap());
		let file_version = version(&bytes);
		let file_version = crate::biq::version::Version::of(&file_version);
		let mut rules = RULES_BITS;
		if file_version.unrounded_below(11.15) {
			rules &= !WORKER_JOBS_BIT;
		}
		let bytes = without_flavors(bytes, file_version.unrounded_below(4.0));
		let input = scratch.0.join("in.biq");
		std::fs::write(&input, &bytes).unwrap();

		let mask = [rules, OBJECTS_BITS, SETUP_BITS, u32::MAX, u32::MAX];
		empty(&mut gs.scenario);
		clear(&mut gs.scenario, &mask);
		let mut cx = Cx {
			gs: &mut gs,
			es: &mut es,
			ui: &mut ui,
		};
		let r = Scenario::load_file(&mut cx, &game_path(&input), &mask);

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
		let n = Scenario::write(&mut cx, &mut record);
		record.truncate(n as usize);
		gs.scenario.loaded = 0;
		gs.scenario.rules_kind = 0;
		gs.scenario.default_rules_kind = 0;
		let record_digest = fnv1a64(&record, FNV_BASIS);

		let got =
			format!("{digest:016x} {written_digest:016x} {record_digest:016x} {r} {relative}");
		if got != *line || !w {
			// What differs, kept for inspection.
			let kept_dir = std::env::temp_dir().join("civ3-biq-differences");
			std::fs::create_dir_all(&kept_dir).unwrap();
			std::fs::write(kept_dir.join(format!("{index}.dump")), &kept).unwrap();
			std::fs::write(kept_dir.join(format!("{index}.biq")), &written).unwrap();
			std::fs::write(kept_dir.join(format!("{index}.bic")), &record).unwrap();
			failures.push(format!(
				"{got} (expected {line}; write {w}; kept in {})",
				kept_dir.display()
			));
		}
	}
	assert!(ui.errors.is_empty(), "error boxes shown: {:?}", ui.errors);
	assert!(
		failures.is_empty(),
		"{} files differ:\n{}",
		failures.len(),
		failures.join("\n")
	);
}

const AUSTRIA: &[u8] = include_bytes!("../../../../scenarios/Austria.biq");

#[test]
fn austria_regicide_save() {
	use crate::biq::unit_type::UnitType;
	use crate::interface::Interface;
	use crate::player::Player;
	use crate::state::{find_unit, scenario};
	use crate::testing::load::Session;
	use crate::testing::rules::TempOverlay;

	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	let scratch = TempOverlay::new("expanded-civs");
	let overlay = scratch.path();
	let _files = files(&std::fs::canonicalize(install).unwrap(), Some(overlay));
	let mut s = Session::start();
	let path = overlay.join("Conquests/Austria.biq");
	std::fs::write(path, AUSTRIA).unwrap();
	let all = [u32::MAX; 5];
	assert_eq!(Scenario::load_default(&mut s.cx(), true), 0);
	let original = s.gs.scenario.civilizations.clone().unwrap();
	assert_eq!(original.len(), 32);
	assert_eq!(
		Scenario::load(&mut s.cx(), Some(b"Austria.biq"), None, &all, 0),
		0
	);
	let rules = &s.gs.scenario;
	assert_eq!((rules.version.major, rules.version.minor), (13, 0));
	assert_eq!(rules.civilization_count, 33);
	assert!(rules.civilizations.as_ref().unwrap().starts_with(&original));
	assert!((1..33).all(|civ| rules.game_setup.is_playable(civ)));
	let at = scenario::civilization(&s.gs, 32);
	assert_eq!(at.name.view(), b"Austria");
	assert_eq!(at.leader_name.view(), b"Charles V");
	assert_eq!(at.traits, 33);
	assert_eq!(at.free_techs, [1, 5, -1, -1]);
	assert_eq!(at.diplomacy_text, 26);
	assert_eq!(at.city_name_count, 25);
	assert_eq!(at.city_names.as_ref().unwrap()[0].text.view(), b"Vienna");
	assert_eq!(at.scientific_leader_count, 5);
	let king = at.king_unit;
	assert_eq!(scenario::unit_type(&s.gs, king).name.view(), b"Charles V");
	assert!(scenario::unit_type(&s.gs, king).has_ability(UnitType::KING as i32));
	let cavalry = 17;
	let hussar = scenario::unit_type(&s.gs, cavalry).upgrade_to;
	let unit = scenario::unit_type(&s.gs, hussar);
	assert_eq!(unit.name.view(), b"Hussar");
	assert_eq!(
		(unit.attack, unit.defence, unit.movement, unit.shield_cost),
		(7, 3, 3, 80)
	);
	assert!(unit.has_ability(UnitType::STARTS_GOLDEN_AGE as i32));
	assert!((0..32).all(|id| !s.gs.unit_available_to(hussar, id)));

	// Use the automatic setup with the loaded scenario and fixed opponents.
	s.ui.set_screen_player(1);
	s.gs.scenario.map.world.world_size = 0;
	s.gs.new_game.seed = 584;
	s.gs.new_game.rules |= 0x800; // Regicide
	s.gs.new_game.factions = [0; 31];
	s.gs.new_game.factions[..4].copy_from_slice(&[32, 1, 31, 33]);
	assert_eq!(crate::new_game::set_up(&mut s.cx(), 2), 0);
	assert!(Player::has_tech(&s.gs, 1, 1) && Player::has_tech(&s.gs, 1, 5));
	assert!(
		(0..=s.gs.unit_list.last)
			.filter_map(|i| find_unit(&s.gs, i))
			.any(|u| s.gs.units[u].owner == 1 && s.gs.units[u].r#type == king)
	);
	assert!(s.save(b"Austria.SAV") > 0);
	let save = std::fs::read(overlay.join("Conquests/Austria.SAV")).unwrap();
	assert_eq!(&save[..6], b"CIVR\0\x1a");
	assert!(crate::save::save::save_present_with_guid(
		b"Austria.SAV",
		save[14..30].try_into().unwrap()
	));
	assert_eq!(Scenario::load_default(&mut s.cx(), true), 0);
	assert_eq!(s.gs.scenario.civilization_count, 32);
	assert!(s.gs.expanded_civs.is_none());
	assert_eq!(s.load(b"Austria.SAV"), crate::save::load::LOADED);
	assert_eq!(s.gs.players[1].race, 32);
	assert_eq!(s.gs.players[2].race, 1);
	assert_eq!(s.gs.players[3].race, 31);
	assert!(Player::may_build_unit_type(&s.gs, 1, hussar));
	assert!(!Player::may_build_unit_type(&s.gs, 1, cavalry));
	assert!(Player::may_build_unit_type(&s.gs, 2, cavalry));
	assert!(Player::may_build_unit_type(&s.gs, 1, 0));
	assert!(!Player::may_build_unit_type(&s.gs, 0, 0));
	let mut art = [0; 260];
	Scenario::type_art_path(&mut s.cx(), hussar, 0, &mut art);
	assert_eq!(
		civ3_base::text::until_nul(&art),
		br"Art\Units\Hussar\Hussar.INI"
	);
	assert_ne!(scenario::civilization(&s.gs, 32).in_play(&s.gs), 0);
	s.gs.set_civ_in_play(32, false);
	assert_eq!(scenario::civilization(&s.gs, 32).in_play(&s.gs), 0);
	assert_ne!(scenario::civilization(&s.gs, 0).in_play(&s.gs), 0);
	assert!(s.ui.errors.is_empty());
}

#[test]
fn expanded_civ_limit_requires_opt_in() {
	use crate::state::scenario;
	use crate::testing::load::Scratch;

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
	assert_eq!(Scenario::load_file(&mut cx, &name, &mask), 0);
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
	assert_eq!(Scenario::load_file(&mut cx, &name, &mask), 0);
	assert_eq!(cx.gs.scenario.civilization_count, 64);
	assert_ne!(scenario::civilization(cx.gs, 63).in_play(cx.gs), 0);
	assert_eq!(scenario::civilization(cx.gs, 31).in_play(cx.gs), 0);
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
	assert_ne!(Scenario::load_file(&mut cx, &name, &mask), 0);
	bytes[count..count + 4].copy_from_slice(&64u32.to_le_bytes());

	// Both markers are required. A missing high word must not silently
	// truncate the roster, and legacy readers skip unknown sections.
	bytes[marker..marker + 4].copy_from_slice(b"SKIP");
	std::fs::write(&path, &bytes).unwrap();
	assert_eq!(Scenario::load_file(&mut cx, &name, &mask), 7);
	bytes[marker..marker + 4].copy_from_slice(b"XCIV");
	bytes[24..28].copy_from_slice(&12u32.to_le_bytes());
	bytes[28..32].copy_from_slice(&8u32.to_le_bytes());
	std::fs::write(&path, bytes).unwrap();
	assert_eq!(Scenario::load_file(&mut cx, &name, &mask), 0);
	assert_eq!(cx.gs.scenario.civilization_count, 32);
	assert!(cx.gs.expanded_civs.is_none());
	assert!(Scenario::write_file(cx.gs, &name, mask));
	let bytes = std::fs::read(path).unwrap();
	assert_eq!((dword(&bytes, 24), dword(&bytes, 28)), (12, 8));
	assert!(!bytes.windows(4).any(|w| w == b"XCIV"));
}
