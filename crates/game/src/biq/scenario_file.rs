//! The scenario file read. The loader reads the file with the C runtime's
//! streams, a section at a time: it notes where the section starts, reads
//! its tag and seeks back, and gives it to its reader where the mask has it.
//! The rules' sections of GOOD, TECH, CTZN, EXPR, ERAS and CULT, the map's
//! SLOC, CLNY and CITY, and VER# and GAME it reads itself, as the original
//! inlines them: the tag, the count, the array resized to it, each record by
//! its reader; the others go to their section's reader, which reads the tag
//! and count again. Where the stream has not moved, as for a section the
//! mask does not have, it skips the section by its records' lengths.
//!
//! The tags, counts and lengths that fread reads go to locals of 0: a file
//! that ends inside a count leaves 0, which the loader then takes for the
//! count. The version is computed and compared as the original's are
//! (version.rs), with 12.03 (the old format), 12.08 (GAME's rules bit) and
//! 4.00 (CULT's 8 bytes more).
//!
//! The load sequence keeps the temporary file that decompress writes, and
//! its copies of the title, the path, the scenario's name and the
//! description, which the original's frame has one after another below the
//! temporary file: a string without a NUL in its buffer goes on into the
//! next, so a title of 0x40 bytes or more gives the path's copy, and the
//! scenario's name, the bytes after it, and a long description the
//! temporary file its name, which is then left behind.
//!
//! The original's debug output of the loader and the sequence is to the
//! empty logger (0x005f9920), which is not called.

use civ3_base::crt::CrtFile;
use civ3_base::crt::format::{Arg, sprintf};
use civ3_base::crt::streams::{fclose, fopen, fread, fseek, ftell};
use civ3_base::crt::string::strncpy_within;
use civ3_base::crt::strings::same_ignoring_case;
use civ3_base::literals::source::{str_civ3f_bix, str_conquests_biq, str_rb};
use civ3_base::text::{TextRead, until_nul};
use civ3_base::{FixedString, fourcc};
use civ3_core::process::debug_output;
use civ3_window::input;

use crate::biq::building::Building;
use crate::biq::citizen::Citizen;
use crate::biq::civilization::Civilization;
use crate::biq::culture::Culture;
use crate::biq::difficulty::Difficulty;
use crate::biq::era::Era;
use crate::biq::espionage::Espionage;
use crate::biq::experience::Experience;
use crate::biq::flavor::Flavors;
use crate::biq::game_rules::{GameSetup, Rules};
use crate::biq::government::Government;
use crate::biq::leader::Leader;
use crate::biq::map_objects::{City, Colony, StartLocation, Unit};
use crate::biq::reader::RecordReader;
use crate::biq::records::read_record;
use crate::biq::resource::Resource;
use crate::biq::sections::count_error;
use crate::biq::tech::Tech;
use crate::biq::terrain::Terrain;
use crate::biq::unit_type::{IntList, UnitType};
use crate::biq::version::Version;
use crate::biq::worker_job::WorkerJob;
use crate::biq::world_size::WorldSize;
use crate::image_strings::str_conquests_mb_name_text;
use crate::interface::{Popup, PopupKind};
use crate::map::Map;
use crate::net::multiplayer::is_multiplayer;
use crate::save::TempFile;
use crate::scenario::{BiqVersion, Scenario};
use crate::state::{Cx, GameState};

civ3_base::string!(str_bic_error_eras = b"BIC_ERROR_ERAS");
civ3_base::string!(str_bic_error_expr = b"BIC_ERROR_EXPR");
civ3_base::string!(str_cult_4_00 = b"[Scenario::loadCULT()]: Setting up data removed in v4.00\n");
civ3_base::string!(str_game_12_08 = b"[Scenario::loadGAME()]: Setting up data added in v12.08\n");
civ3_base::string!(str_load_scenario_error = b"LOAD_SCENARIO_ERROR");
civ3_base::string!(
	str_load_scenario_error_no_default_rules = b"LOAD_SCENARIO_ERROR_NO_DEFAULT_RULES"
);
civ3_base::string!(str_load_scenario_error_version = b"LOAD_SCENARIO_ERROR_VERSION");
civ3_base::string!(str_version_format = b"%d.%02d");

const seek_set: i32 = 0;
const seek_cur: i32 = 1;
const seek_end: i32 = 2;
const max_path: usize = 0x104;

// ------------------------------------------------------------ VER#

impl BiqVersion {
	/// VER#'s record reset: none of it read, the version 12.8, an empty
	/// description and title (unknown_4 is left as it is).
	pub fn reset(&mut self) {
		self.unread = 0;
		self.unknown_8 = 0;
		self.major = 12;
		self.minor = 8;
		self.description.assign_padded(b"");
		self.title.assign_padded(b"");
	}

	/// VER#'s record from `file`: its length, then each field while what is
	/// left of it holds the field (after the first, with exactly 4 left, the
	/// major version rather than the next field), and a seek past the rest.
	pub fn read(&mut self, file: &mut CrtFile) {
		let mut r = RecordReader::new(file, self.unread);
		r.read_length();
		if r.left() >= 4 {
			r.read_of(&mut self.unknown_4);
			// The original's test of the field after it falls through to the
			// major version's with exactly 4 left.
			if r.left() > 4 {
				r.read_of(&mut self.unknown_8);
			}
			if r.left() >= 4 {
				r.read_of(&mut self.major);
				if r.left() >= 4 {
					r.read_of(&mut self.minor);
				}
			}
		}
		if r.left() >= self.description.chars.len() as u32 {
			r.read_of(&mut self.description);
		}
		if r.left() >= self.title.chars.len() as u32 {
			r.read_of(&mut self.title);
		}
		self.unread = r.left();
		r.finish();
	}
}

// ------------------------------------------------------------ the loader

/// The loader's results.
const loaded: i32 = 0;
const truncated: i32 = 2;
const too_large: i32 = 3;
const bad_magic: i32 = 4;
const cannot_open: i32 = 6;
const bad_version: i32 = 7;
const bad_map: i32 = 8;

/// The largest file the loader takes, as ftell gives its size.
const largest_file: u32 = 0xffff_fffd;

/// The tags that only the loader knows.
const version_tag: u32 = fourcc(b"VER#");
const flavors_tag: u32 = fourcc(b"FLAV");
const continents_tag: u32 = fourcc(b"CONT");
const tiles_tag: u32 = fourcc(b"TILE");
const world_characteristics_tag: u32 = fourcc(b"WCHR");
const world_map_tag: u32 = fourcc(b"WMAP");
const world_map_bit: u32 = 0x10;
const tiles_bit: u32 = 0x40;
const map_geometry_bits: u32 = world_map_bit | tiles_bit;

/// The versions that the loader compares the scenario's with.
const old_format_below: f32 = 12.03;
const game_rules_below: f32 = 12.08;
const cultures_padded_below: f32 = 4.0;
/// The bytes more that a CULT section of a version before 4.00 has between
/// its tag and its count.
const cultures_padding: i32 = 8;
/// The major versions the loader takes.
const oldest_major: u32 = 2;
const newest_major: u32 = 12;
/// The count of EXPR and ERAS that the loader expects, and which it only
/// shows an error box for otherwise.
const expected_count: u32 = 4;

/// A dword read with `fread(&x, 4, 1, f)` into a local of 0.
fn read_dword(f: &mut CrtFile) -> u32 {
	let mut bytes = [0u8; 4];
	fread(&mut bytes, 4, 1, f);
	u32::from_le_bytes(bytes)
}

/// The tag and count of a section the loader reads itself, `fread(&x, 4,
/// 1, f)` each; the count.
fn header(f: &mut CrtFile) -> u32 {
	read_dword(f);
	read_dword(f)
}

/// The loader's walk of the file: the scenario's file, its request mask and
/// the map's sections that it has read.
struct Loader<'m> {
	mask: &'m [u32; 5],
	map_geometry_read: u32,
}

impl Loader<'_> {
	fn wanted(&self, word: usize, bits: u32) -> bool {
		self.mask[word] & bits != 0
	}

	fn done(gs: &mut GameState, word: usize, bits: u32) {
		gs.scenario.sections_loaded[word] |= bits;
	}

	/// The section at the stream's position, whose tag is `tag`: read where
	/// the mask has it, or skipped.
	fn section(&mut self, cx: &mut Cx<'_>, f: &mut CrtFile, tag: u32, start: i32) -> i32 {
		let mut r = loaded;
		self.dispatch(cx, f, tag, &mut r);
		if r == loaded && ftell(f) == start {
			skip(&cx.gs.scenario, f, tag);
		}
		r
	}

	fn valid_map(&self, map: &Map) -> bool {
		if self.map_geometry_read == 0 {
			return true;
		}
		// When reading a complete map, both dimensions and tiles must come
		// from this file.
		if self.mask[1] & map_geometry_bits == map_geometry_bits
			&& self.map_geometry_read != map_geometry_bits
		{
			return false;
		}
		let count = map.tile_count_for_dimensions();
		count != 0 && count == map.tile_count
	}

	/// A section's reader, where the mask has its bits.
	fn reader(
		&self,
		cx: &mut Cx<'_>,
		f: &mut CrtFile,
		word: usize,
		bits: u32,
		read: impl FnOnce(&mut Cx<'_>, &mut CrtFile),
	) {
		if !self.wanted(word, bits) {
			return;
		}
		read(cx, f);
		Self::done(cx.gs, word, bits);
	}

	fn dispatch(&mut self, cx: &mut Cx<'_>, f: &mut CrtFile, tag: u32, r: &mut i32) {
		match tag {
			version_tag => {
				header(f);
				let s = &mut *cx.gs.scenario;
				s.version.reset();
				s.version.read(f);
				if Version::of(s).unrounded_below(old_format_below) {
					s.old_format = 1;
				}
				Self::done(cx.gs, 4, 1);
				let major = cx.gs.scenario.version.major;
				if !(oldest_major..=newest_major).contains(&major) {
					*r = bad_version;
				}
			}
			GameSetup::tag => {
				if !self.wanted(2, 1) {
					return;
				}
				header(f);
				let s = &mut *cx.gs.scenario;
				s.game_setup.reset();
				let version = Version::of(s);
				s.game_setup.read(f, version.bits());
				if version.below(game_rules_below) {
					debug_output(str_game_12_08.get());
					s.game_setup.rules |= GameSetup::added_in_12_08;
				}
				Self::done(cx.gs, 2, 1);
			}
			Leader::tag => self.reader(cx, f, 2, 2, |cx, f| cx.gs.scenario.read_leaders(f)),
			Building::tag => self.reader(cx, f, 0, 1, |cx, f| cx.gs.scenario.read_buildings(f)),
			Difficulty::tag => {
				self.reader(cx, f, 0, 8, |cx, f| cx.gs.scenario.read_difficulties(f));
			}
			Espionage::tag => self.reader(cx, f, 0, 0x20, Scenario::read_espionage),
			Government::tag => {
				self.reader(cx, f, 0, 0x100, |cx, f| cx.gs.scenario.read_governments(f));
			}
			Rules::tag => self.reader(cx, f, 0, 0x200, |cx, f| cx.gs.scenario.read_rules(f)),
			UnitType::tag => {
				self.reader(cx, f, 0, 0x400, |cx, f| cx.gs.scenario.read_unit_types(f));
			}
			Civilization::tag => self.reader(cx, f, 0, 0x800, |cx, f| {
				cx.gs.scenario.read_civilizations(cx.es, f);
			}),
			Terrain::tag => self.reader(cx, f, 0, 0x2000, Scenario::read_terrains),
			WorkerJob::tag => self.reader(cx, f, 0, 0x4000, Scenario::read_worker_jobs),
			WorldSize::tag => self.reader(cx, f, 0, 0x8000, Scenario::read_world_sizes),
			Unit::tag => self.reader(cx, f, 1, 8, |cx, f| cx.gs.scenario.read_units(f)),
			world_map_tag => {
				if !self.wanted(1, world_map_bit) {
					return;
				}
				Scenario::read_world_map(cx.gs, f);
				self.map_geometry_read |= world_map_bit;
				Self::done(cx.gs, 1, world_map_bit);
			}
			continents_tag => {
				self.reader(cx, f, 1, 0x20, |cx, f| Scenario::read_continents(cx.gs, f));
			}
			tiles_tag => {
				if !self.wanted(1, tiles_bit) {
					return;
				}
				if !Scenario::read_tiles(cx, f, self.map_geometry_read & world_map_bit != 0) {
					*r = bad_map;
					return;
				}
				self.map_geometry_read |= tiles_bit;
				Self::done(cx.gs, 1, tiles_bit);
			}
			world_characteristics_tag => self.reader(cx, f, 1, 0x80, |cx, f| {
				Scenario::read_world_characteristics(cx.gs, f);
			}),
			flavors_tag => {
				// FLAV's reader takes the section after its tag, which the
				// loader reads.
				if !self.wanted(0, 0x10000) {
					return;
				}
				read_dword(f);
				Flavors::read(cx, f);
				Self::done(cx.gs, 0, 0x10000);
			}
			Resource::tag => {
				if !self.wanted(0, 0x80) {
					return;
				}
				let s = &mut *cx.gs.scenario;
				s.resources_resize(header(f) as i32);
				for i in 0..s.resource_count {
					if !read_record(&mut s.resources, i as u32 as usize, f, |r, f| {
						r.read(f);
					}) {
						break;
					}
				}
				Self::done(cx.gs, 0, 0x80);
			}
			Tech::tag => {
				if !self.wanted(0, 0x1000) {
					return;
				}
				let s = &mut *cx.gs.scenario;
				s.resize_techs(header(f) as i32);
				s.dated_tech_count = 0;
				for i in 0..s.tech_count {
					let mut era = -1;
					if !read_record(&mut s.techs, i as u32 as usize, f, |r, f| {
						r.read(f);
						era = r.era;
					}) {
						break;
					}
					if era != -1 {
						s.dated_tech_count += 1;
					}
				}
				Self::done(cx.gs, 0, 0x1000);
			}
			Citizen::tag => {
				if !self.wanted(0, 2) {
					return;
				}
				let s = &mut *cx.gs.scenario;
				s.resize_citizens(header(f) as i32);
				s.default_citizen = 0;
				for i in 0..s.citizen_count {
					let mut is_default = 0;
					if !read_record(&mut s.citizens, i as u32 as usize, f, |r, f| {
						r.read(f);
						is_default = r.is_default;
					}) {
						break;
					}
					if is_default != 0 {
						s.default_citizen = i;
					}
				}
				Self::done(cx.gs, 0, 2);
			}
			Experience::tag => {
				if !self.wanted(0, 0x40) {
					return;
				}
				let count = header(f);
				if count != expected_count {
					count_error(cx, expected_count as i32, str_bic_error_expr.get());
				}
				let s = &mut *cx.gs.scenario;
				s.resize_experience(count as i32);
				for i in 0..s.experience_count {
					if !read_record(&mut s.experience, i as u32 as usize, f, |r, f| {
						r.read(f);
					}) {
						break;
					}
				}
				Self::done(cx.gs, 0, 0x40);
			}
			Era::tag => {
				if !self.wanted(0, 0x10) {
					return;
				}
				let count = header(f);
				if count != expected_count {
					count_error(cx, expected_count as i32, str_bic_error_eras.get());
				}
				let s = &mut *cx.gs.scenario;
				s.resize_eras(count as i32);
				for i in 0..s.era_count {
					if !read_record(&mut s.eras, i as u32 as usize, f, |r, f| {
						r.read(f);
					}) {
						break;
					}
				}
				Self::done(cx.gs, 0, 0x10);
			}
			Culture::tag => {
				if !self.wanted(0, 4) {
					return;
				}
				read_dword(f);
				let s = &mut *cx.gs.scenario;
				if Version::of(s).unrounded_below(cultures_padded_below) {
					debug_output(str_cult_4_00.get());
					fseek(f, cultures_padding, seek_cur);
				}
				let count = read_dword(f);
				s.resize_cultures(count as i32);
				s.lowest_culture_ratio = 0;
				s.lowest_culture_ratio_index = -1;
				for i in 0..s.culture_count {
					if !read_record(&mut s.cultures, i as u32 as usize, f, |r, f| {
						r.read(f);
					}) {
						break;
					}
				}
				s.find_lowest_culture_ratio();
				Self::done(cx.gs, 0, 4);
			}
			StartLocation::tag => {
				if !self.wanted(1, 4) {
					return;
				}
				let s = &mut *cx.gs.scenario;
				s.resize_start_locations(header(f) as i32);
				for i in 0..s.start_location_count {
					if !read_record(&mut s.start_locations, i as u32 as usize, f, |r, f| {
						r.read(f);
					}) {
						break;
					}
				}
				Self::done(cx.gs, 1, 4);
			}
			Colony::tag => {
				if !self.wanted(1, 2) {
					return;
				}
				let s = &mut *cx.gs.scenario;
				s.resize_colonies(header(f) as i32);
				for i in 0..s.colony_count {
					if !read_record(&mut s.colonies, i as u32 as usize, f, |r, f| {
						r.read(f);
					}) {
						break;
					}
				}
				Self::done(cx.gs, 1, 2);
			}
			City::tag => {
				if !self.wanted(1, 1) {
					return;
				}
				let s = &mut *cx.gs.scenario;
				s.resize_cities(header(f) as i32);
				for i in 0..s.city_count {
					if !read_record(&mut s.cities, i as u32 as usize, f, |r, f| {
						r.read(f);
					}) {
						break;
					}
				}
				Self::done(cx.gs, 1, 1);
			}
			_ => {}
		}
	}
}

/// Whether a section's count names records its array lacks: more than the
/// heap gave it (its array absent, its count kept), or a count below 0. The
/// original's records then are a null array, which its first read faults
/// on; such a file is refused as too large, where the rules would read the
/// absent records by the count, all two billion of them.
fn refused_records(s: &Scenario) -> bool {
	fn refused<T>(array: &Option<Vec<T>>, count: i32) -> bool {
		array.is_none() && count != 0
	}
	// A unit type's list whose ints the heap refused keeps its count past
	// its vector's.
	let list_refused = |l: &IntList| l.count > 0 && l.count as u32 > l.items.size();
	let lists_refused = s.unit_types.as_deref().unwrap_or_default().iter().any(|t| {
		list_refused(&t.unit_telepads)
			|| list_refused(&t.stealth_targets)
			|| list_refused(&t.building_telepads)
	});
	lists_refused
		|| refused(&s.buildings, s.building_count)
		|| refused(&s.citizens, s.citizen_count)
		|| refused(&s.cities, s.city_count)
		|| refused(&s.colonies, s.colony_count)
		|| refused(&s.cultures, s.culture_count)
		|| refused(&s.difficulties, s.difficulty_count)
		|| refused(&s.eras, s.era_count)
		|| refused(&s.espionage, s.espionage_count)
		|| refused(&s.experience, s.experience_count)
		|| refused(&s.civilizations, s.civilization_count)
		|| refused(&s.resources, s.resource_count)
		|| refused(&s.governments, s.government_count)
		|| refused(&s.leaders, s.leader_count)
		|| refused(&s.unit_types, s.unit_type_count)
		|| refused(&s.start_locations, s.start_location_count)
		|| refused(&s.techs, s.tech_count)
		|| refused(&s.worker_jobs, s.worker_job_count)
		|| refused(&s.terrains, s.terrain_count)
		|| refused(&s.units, s.unit_count)
		|| refused(&s.world_sizes, s.world_size_count)
		|| refused(&s.rules.spaceship_parts, s.rules.spaceship_part_count)
		|| refused(&s.rules.culture_level_names, s.rules.culture_level_count)
		|| refused(&s.game_setup.playable_civs, s.game_setup.playable_civ_count)
}

/// A section skipped from its start: the tag, CULT's 8 bytes more before
/// 4.00, the count and each record by its length. A count or a length that
/// the file ends inside is what the local held before: 0 for the count, the
/// record before's for a length.
fn skip(s: &Scenario, f: &mut CrtFile, tag: u32) {
	fseek(f, 4, seek_cur);
	if tag == Culture::tag && Version::of(s).unrounded_below(cultures_padded_below) {
		fseek(f, cultures_padding, seek_cur);
	}
	let mut count = [0u8; 4];
	let mut length = [0u8; 4];
	fread(&mut count, 4, 1, f);
	for _ in 0..i32::from_le_bytes(count) {
		// Once a length cannot be read and the one kept is not negative,
		// the rest of the loop only seeks on past the file's end, where no
		// read takes anything: it ends there, where the original reads the
		// file's end once a record, up to two billion times.
		if fread(&mut length, 4, 1, f) == 0 && i32::from_le_bytes(length) >= 0 {
			break;
		}
		fseek(f, i32::from_le_bytes(length), seek_cur);
	}
}

impl Scenario {
	/// The load sequence (path, mask): the words of sections_loaded that the
	/// mask has cleared, and with word 2 the players and the GAME section
	/// reset, with word 1 the map's records; the file exploded, as a BIQ file
	/// is, and loaded; then, for a scenario without rules, the default rules
	/// loaded (but where the scenario is their file), or its file's sum
	/// compared with conquests.mb's, and the first human player moved to the
	/// first place. An error box for each result but 0 and 1; the scenario's
	/// GAME name from the file's name for those. The loader's result, or 5
	/// where a file of default rules has none.
	pub fn load_sequence(cx: &mut Cx<'_>, path: &[u8], mask: &[u32; 5]) -> i32 {
		let old_cursor = input::cursor();
		input::set_cursor(idc_wait);
		{
			let s = &mut *cx.gs.scenario;
			for k in 0..mask_words {
				if mask[k] != 0 {
					s.sections_loaded[k] = 0;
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

		let mut copies = LoadText::new();
		copies.put_below(LoadText::path_at, path, LoadText::size - LoadText::path_at);
		copies.bytes[LoadText::temporary_at] = 0;
		let mut temp = copies.temporary();
		let file = temp.decompress_file(path, None).to_vec();
		copies.set_temporary(&temp);
		// The frame's temporary file is the copies' bytes, whose destructor
		// runs once, at the end, with the name they then hold: a full
		// description's copy runs on over it.
		std::mem::forget(temp);
		let mut r = Scenario::load_file(cx, &file, mask);
		cx.gs.scenario.loaded = u8::from(r == 0);
		if r == 0 {
			if cx.gs.scenario.sections_loaded[0] == 0 {
				if same_ignoring_case(&file, &default_rules(&cx.gs.scenario)) {
					r = no_default_rules;
					let network = is_multiplayer(cx.gs);
					let flags = if network { Popup::not_now } else { 0 };
					set_text(cx, str_load_scenario_error_no_default_rules.get(), flags);
					cx.gs.scenario.loaded = 0;
				} else {
					// The game's scenario's title and description, as the
					// original copies them: the scenario it loads. Its
					// strlen of a text without its NUL goes on into the
					// fields after it, the description into the title and
					// the title into old_format, after which the padding ends
					// it: the scenario is a static object whose storage
					// starts zeroed, and nothing writes its padding.
					let s = &cx.gs.scenario;
					let mut title = TextRead::new();
					title.from_text(&s.version.title).from_value(s.old_format);
					let title = title.take();
					let mut description = TextRead::new();
					description
						.from_text(&s.version.description)
						.from_text(&s.version.title)
						.from_value(s.old_format);
					let description = description.take();
					copies.put_below(LoadText::title_at, &title, LoadText::size);
					copies.put_below(
						LoadText::description_at,
						&description,
						LoadText::size - LoadText::description_at,
					);
					if default_rules_loaded(&cx.gs.scenario) && cx.gs.scenario.rules_file[0] == 0 {
						r = 0;
					} else {
						let s = &mut *cx.gs.scenario;
						s.default_rules_kind = s.rules_kind;
						let rules_mask = [none, 0, 0, 0, 0];
						let rules = default_rules(s);
						r = Scenario::load_sequence(cx, &rules, &rules_mask);
						let s = &mut *cx.gs.scenario;
						s.default_rules_kind = s.rules_kind;
					}
					let s = &mut *cx.gs.scenario;
					s.unknown_331 = 0;
					let version = &mut s.version;
					version
						.title
						.assign_padded(&copies.text(LoadText::title_at));
					version
						.description
						.assign_padded(&copies.text(LoadText::description_at));
				}
			} else {
				// The sum that conquests.mb holds. The original opens it by
				// the file's global conquests_mb_name, which holds the
				// literal's address and which nothing writes.
				let mut expected = 0u32;
				if let Some(mut mb) = fopen(str_conquests_mb_name_text.get(), str_rb.get()) {
					let mut bytes = expected.to_le_bytes();
					fread(&mut bytes, 4, 1, &mut mb);
					expected = u32::from_le_bytes(bytes);
					fclose(mb);
				}
				let s = &mut *cx.gs.scenario;
				if s.file_adler32(&file) != expected {
					s.rules_kind = 0;
				} else if s.rules_kind == 0 {
					s.rules_kind = 1;
				}
			}
			// The first human player moved to the first place, one place at
			// a time, outside a network game.
			let network = is_multiplayer(cx.gs);
			let s = &mut *cx.gs.scenario;
			if s.sections_loaded[2] != 0
				&& s.leader_count > 0
				&& s.first_human_player > -1
				&& !network && s.leader_count != 0
				&& s.first_human_player != 0
			{
				let mut i = s.first_human_player;
				while i > 0 {
					s.swap_players(i, i - 1);
					i -= 1;
				}
				s.first_human_player = 0;
			}
		}
		cx.gs.scenario.rules_file[0] = 0;
		input::set_cursor(old_cursor);
		if r < 0 || (r > 1 && r != bad_version) {
			set_text(cx, str_load_scenario_error.get(), 0);
		} else if r == bad_version {
			let mut popup = Popup::new(cx, PopupKind::shared);
			let version = &cx.gs.scenario.version;
			let text = sprintf(
				str_version_format.get(),
				&[Arg::Int(version.major), Arg::Int(version.minor)],
			);
			let scratch = &mut *cx.es.temp_str;
			scratch[0] = 0;
			scratch.assign(&text);
			popup.text(cx, str_load_scenario_error_version.get(), -1, None, 0);
			popup.show(cx);
			popup.release(cx);
		} else if copies.text(LoadText::path_at) != cx.es.bic_in_tmp_name.get() {
			// The scenario's name: the file's, without its folder and
			// extension, through the name's buffer, with the C runtime's
			// strncpy, as the path's copy can go on into it.
			let copied_path = copies.text(LoadText::path_at);
			let slash = copied_path.iter().rposition(|&b| b == b'\\');
			let dot = copied_path.iter().rposition(|&b| b == b'.');
			let base = slash.map_or(0, |at| at + 1);
			if let Some(dot) = dot.filter(|&dot| dot > base) {
				let name_at = LoadText::name_at;
				copies.bytes[name_at..name_at + max_path].fill(0);
				// A name of 0x104 bytes or more runs on over the buffers
				// after the name's, and past the frame's copies, where the
				// original's strncpy goes on; here it stops at their end.
				// strncpy's dword steps take the copies' start as a dword's,
				// which only such a name, whose copy overlaps the path's,
				// shows.
				let n = (dot - base).min(LoadText::size - name_at);
				strncpy_within(
					&mut copies.bytes,
					0,
					name_at,
					LoadText::path_at + base,
					n as u32,
				);
				let name = copies.text(name_at);
				// A name longer than the field the original strcpys on into
				// GAME's fields after it; here the name is cut to the field.
				cx.gs
					.scenario
					.game_setup
					.scenario_name
					.assign_truncated(&name);
			}
		}
		// The temporary file's destructor, the last of the frame's, deletes
		// it.
		drop(copies.temporary());
		r
	}

	/// The loader (path, mask): the file at `path` read into the scenario, the
	/// sections that the mask has (and VER#) by their readers, each other one
	/// skipped by its records' lengths. 0, or 2 for a file shorter than its
	/// magic, 3 for one too large, 4 for a bad magic, 6 where it cannot be
	/// opened, 7 for a major version outside 2 to 12, which ends the reading,
	/// and 8 for a map whose dimensions and tiles disagree, which leaves the
	/// map as it was or without tiles.
	pub fn load_file(cx: &mut Cx<'_>, path: &[u8], mask: &[u32; 5]) -> i32 {
		let s = &mut *cx.gs.scenario;
		s.old_format = 0;
		s.load_path.assign_capped(path, max_path);
		let Some(mut f) = fopen(path, str_rb.get()) else {
			return cannot_open;
		};
		fseek(&mut f, 0, seek_end);
		s.biq_size = ftell(&mut f) as u32;
		fseek(&mut f, 0, seek_set);
		let mut tag = [0u8; 4];
		let mut r = loaded;
		if s.biq_size > largest_file {
			r = too_large;
		} else if fread(&mut tag, 1, 4, &mut f) != 4 {
			r = truncated;
		} else if !matches!(
			u32::from_le_bytes(tag),
			Scenario::magic_bic | Scenario::magic_bicx | Scenario::magic_bicq
		) {
			r = bad_magic;
		} else {
			let map = &cx.gs.scenario.map;
			let (previous_width, previous_height) = (map.width, map.height);
			let previous_count = map.tile_count;
			let mut loader = Loader {
				mask,
				map_geometry_read: 0,
			};
			loop {
				let start = ftell(&mut f);
				if fread(&mut tag, 1, 4, &mut f) != 4 {
					break;
				}
				fseek(&mut f, start, seek_set);
				r = loader.section(cx, &mut f, u32::from_le_bytes(tag), start);
				if r != loaded {
					break;
				}
			}
			if r == loaded && refused_records(&cx.gs.scenario) {
				r = too_large;
			}
			if r == bad_map || !loader.valid_map(&cx.gs.scenario.map) {
				if r == loaded {
					r = bad_map;
				}
				// A rejected load must leave dimensions that fit the tiles
				// still held.
				if cx.gs.scenario.map.tile_count == previous_count {
					let map = &mut cx.gs.scenario.map;
					map.width = previous_width;
					map.height = previous_height;
				} else {
					Map::free_tiles(cx);
					let map = &mut cx.gs.scenario.map;
					map.width = 0;
					map.height = 0;
				}
				cx.gs.scenario.sections_loaded[1] = 0;
			}
		}
		fclose(f);
		r
	}

	/// The Adler-32 of the file at `path` (paths::file_adler32), which the load
	/// sequence compares with conquests.mb's.
	pub fn file_adler32(&self, path: &[u8]) -> u32 {
		crate::map::paths::file_adler32(path)
	}
}

// ------------------------------------------------------------ the load sequence

/// The load sequence's results besides the loader's: 5 where a file of the
/// default rules has none.
const no_default_rules: i32 = 5;
/// The mask's words.
const mask_words: usize = 5;
/// The cursor while the scenario loads (IDC_WAIT).
const idc_wait: u32 = 32514;
const none: u32 = 0xffff_ffff;

/// The load sequence's copies of the title, the path, the scenario's name
/// and the description, one after another in its frame (0x0059ad0d copies
/// through the NUL), and below them the temporary file, whose name a
/// description of its buffer's length or more reaches, and which its
/// destructor later uses; a full title similarly reaches the path's copy,
/// which the scenario's name is taken from.
struct LoadText {
	bytes: Vec<u8>,
}

impl LoadText {
	const title_at: usize = 0;
	const path_at: usize = Self::title_at + 0x40;
	const name_at: usize = Self::path_at + max_path;
	const description_at: usize = Self::name_at + max_path;
	const temporary_at: usize = Self::description_at + 0x280;
	const size: usize = Self::temporary_at + 0x400;

	fn new() -> Self {
		Self {
			bytes: vec![0; Self::size],
		}
	}

	/// The original's strcpy, which can run past its buffer into the next
	/// one: the text cut to `size - 1` bytes, and a NUL.
	fn put_below(&mut self, at: usize, text: &[u8], size: usize) {
		let text = until_nul(text);
		let n = text.len().min(size - 1);
		self.bytes[at..at + n].copy_from_slice(&text[..n]);
		self.bytes[at + n] = 0;
	}

	/// The text at `at`, to its NUL, across the buffers after it.
	fn text(&self, at: usize) -> Vec<u8> {
		until_nul(&self.bytes[at..]).to_vec()
	}

	/// The temporary file of the frame's bytes.
	fn temporary(&self) -> TempFile {
		let mut name = FixedString::new();
		name.chars
			.copy_from_slice(&self.bytes[Self::temporary_at..]);
		TempFile { name }
	}

	fn set_temporary(&mut self, temp: &TempFile) {
		self.bytes[Self::temporary_at..].copy_from_slice(&temp.name.chars);
	}
}

/// The file the default rules are taken from: the scenario's rules_file, or
/// that of its rules_kind (scenario_rules_file_name, 0x0059b650, with its
/// argument set).
fn default_rules(s: &Scenario) -> Vec<u8> {
	if s.rules_file[0] != 0 {
		return s.rules_file.view().to_vec();
	}
	if s.rules_kind == 2 {
		str_civ3f_bix.get().to_vec()
	} else {
		str_conquests_biq.get().to_vec()
	}
}

/// Whether the default rules that the scenario has are those it loaded last
/// (0x0059b680).
pub(crate) fn default_rules_loaded(s: &Scenario) -> bool {
	s.loaded != 0 && s.rules_kind != 0 && s.default_rules_kind == s.rules_kind
}

/// A popup (shared) of `key`'s text with `flags` (its vtable's slot, which
/// Popup::form_set_text calls too), shown, and its record ended.
fn set_text(cx: &mut Cx<'_>, key: &[u8], flags: u32) {
	let mut popup = Popup::new(cx, PopupKind::shared);
	popup.text(cx, key, -1, None, flags);
	popup.show(cx);
	popup.release(cx);
}
