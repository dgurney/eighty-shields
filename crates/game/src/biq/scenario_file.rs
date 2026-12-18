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
use civ3_base::crt::strings::same_ignoring_case;
use civ3_base::fourcc;
use civ3_base::literals::source::{STR_CIV3F_BIX, STR_CONQUESTS_BIQ, STR_RB};
use civ3_base::text::until_nul;
use civ3_core::process::debug_output;
use civ3_window::input;

use crate::biq::building::Building;
use crate::biq::citizen::CitizenType;
use crate::biq::civilization::GameRace;
use crate::biq::culture::CulturalOpinion;
use crate::biq::difficulty::DifficultyLevel;
use crate::biq::era::Era;
use crate::biq::espionage::EspionageMission;
use crate::biq::expanded::{self, ExpandedCivs};
use crate::biq::experience::ExperienceLevel;
use crate::biq::flavor::GameFlavor;
use crate::biq::game_rules::{Rules, ScenarioGameInfo};
use crate::biq::government::GovernmentType;
use crate::biq::leader::LeaderInfo;
use crate::biq::map_objects::{CityInfo, ColonyInfo, StartLocationInfo, UnitInfo};
use crate::biq::map_records::MAP_OPTIONS_VERSION;
use crate::biq::reader::{RecordReader, read_dword, read_header};
use crate::biq::records::read_record;
use crate::biq::resource::Resource;
use crate::biq::sections::count_error;
use crate::biq::tech::Tech;
use crate::biq::terrain::TerrainInfo;
use crate::biq::unit_type::UnitPrototype;
use crate::biq::version::ScenarioVersionInfo;
use crate::biq::worker_job::TerraformImprovement;
use crate::biq::world_size::WorldSize;
use crate::image_strings::STR_CONQUESTS_MB_NAME_TEXT;
use crate::interface::{Popup, PopupKind};
use crate::map::Civ3World;
use crate::net::multiplayer::is_multiplayer;
use crate::save::TempFile;
use crate::scenario::{BiqVersion, Scenario};
use crate::state::{Cx, GameState};

const STR_BIC_ERROR_ERAS: &[u8] = b"BIC_ERROR_ERAS";
const STR_BIC_ERROR_EXPR: &[u8] = b"BIC_ERROR_EXPR";
const STR_CULT_4_00: &[u8] = b"[Scenario::loadCULT()]: Setting up data removed in v4.00\n";
const STR_GAME_12_08: &[u8] = b"[Scenario::loadGAME()]: Setting up data added in v12.08\n";
const STR_LOAD_SCENARIO_ERROR: &[u8] = b"LOAD_SCENARIO_ERROR";

const STR_LOAD_SCENARIO_ERROR_NO_DEFAULT_RULES: &[u8] = b"LOAD_SCENARIO_ERROR_NO_DEFAULT_RULES";
const STR_LOAD_SCENARIO_ERROR_VERSION: &[u8] = b"LOAD_SCENARIO_ERROR_VERSION";
const STR_VERSION_FORMAT: &[u8] = b"%d.%02d";

const SEEK_SET: i32 = 0;
const SEEK_CUR: i32 = 1;
const SEEK_END: i32 = 2;
const MAX_PATH: usize = 0x104;

// ------------------------------------------------------------ VER#

impl BiqVersion {
	/// VER#'s record reset: none of it read, the version 12.8, an empty
	/// description and title (unused_word is left as it is).
	pub fn reset(&mut self) {
		self.unread = 0;
		self.reserved = 0;
		self.major = 12;
		self.minor = 8;
		self.description.assign_padded(b"");
		self.title.assign_padded(b"");
	}

	/// VER#'s record from `file`: its length, then each field while what is
	/// left of it holds the field (after the first, with exactly 4 left, the
	/// major version rather than the next field), and a seek past the rest.
	pub fn read(&mut self, file: &mut CrtFile) {
		let mut reader = RecordReader::new(file, self.unread);
		reader.read_length();
		if reader.left() >= 4 {
			reader.read_of(&mut self.unused_word);
			// The original's test of the field after it falls through to the
			// major version's with exactly 4 left.
			if reader.left() > 4 {
				reader.read_of(&mut self.reserved);
			}
			if reader.left() >= 4 {
				reader.read_of(&mut self.major);
				if reader.left() >= 4 {
					reader.read_of(&mut self.minor);
				}
			}
		}
		if reader.left() >= self.description.chars.len() as u32 {
			reader.read_of(&mut self.description);
		}
		if reader.left() >= self.title.chars.len() as u32 {
			reader.read_of(&mut self.title);
		}
		self.unread = reader.left();
		reader.finish();
	}
}

// ------------------------------------------------------------ the loader

/// The loader's results.
const LOADED: i32 = 0;
const TRUNCATED: i32 = 2;
const TOO_LARGE: i32 = 3;
const BAD_MAGIC: i32 = 4;
const CANNOT_OPEN: i32 = 6;
const BAD_VERSION: i32 = 7;
const BAD_MAP: i32 = 8;

/// The largest file the loader takes, as ftell gives its size.
const LARGEST_FILE: u32 = 0xffff_fffd;

/// The tags that only the loader knows.
const VERSION_TAG: u32 = fourcc(b"VER#");
const FLAVORS_TAG: u32 = fourcc(b"FLAV");
const CONTINENTS_TAG: u32 = fourcc(b"CONT");
const TILES_TAG: u32 = fourcc(b"TILE");
const WORLD_CHARACTERISTICS_TAG: u32 = fourcc(b"WCHR");
const WORLD_MAP_TAG: u32 = fourcc(b"WMAP");
const WORLD_MAP_BIT: u32 = 0x10;
const TILES_BIT: u32 = 0x40;
const MAP_GEOMETRY_BITS: u32 = WORLD_MAP_BIT | TILES_BIT;

/// The versions that the loader compares the scenario's with.
const OLD_FORMAT_BELOW: f32 = 12.03;
const GAME_RULES_BELOW: f32 = 12.08;
const CULTURES_PADDED_BELOW: f32 = 4.0;
/// The bytes more that a CULT section of a version before 4.00 has between
/// its tag and its count.
const CULTURES_PADDING: i32 = 8;
/// The major versions accepted by the original.
const OLDEST_MAJOR: u32 = 2;
const NEWEST_MAJOR: u32 = 12;
/// The count of EXPR and ERAS that the loader expects, and which it only
/// shows an error box for otherwise.
const EXPECTED_COUNT: u32 = 4;

/// The loader's walk of the file: the scenario's file, its request mask and
/// the map's sections that it has read.
struct Loader<'m> {
	mask: &'m [u32; 5],
	map_geometry_read: u32,
	version: (u32, u32),
	expanded_civs: Option<ExpandedCivs>,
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
	fn section(&mut self, cx: &mut Cx<'_>, file: &mut CrtFile, tag: u32, start: i32) -> i32 {
		let r = self.dispatch(cx, file, tag);
		if r == LOADED && ftell(file) == start {
			skip(&cx.gs.scenario, file, tag);
		}
		r
	}

	fn valid_map(&self, map: &Civ3World) -> bool {
		if self.map_geometry_read == 0 {
			return true;
		}
		// When reading a complete map, both dimensions and tiles must come
		// from this file.
		if self.mask[1] & MAP_GEOMETRY_BITS == MAP_GEOMETRY_BITS
			&& self.map_geometry_read != MAP_GEOMETRY_BITS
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
		file: &mut CrtFile,
		word: usize,
		bits: u32,
		read: impl FnOnce(&mut Cx<'_>, &mut CrtFile),
	) {
		if !self.wanted(word, bits) {
			return;
		}
		read(cx, file);
		Self::done(cx.gs, word, bits);
	}

	/// The section's reader, where the mask has it: LOADED, or the error
	/// that ends the load.
	fn dispatch(&mut self, cx: &mut Cx<'_>, file: &mut CrtFile, tag: u32) -> i32 {
		match tag {
			VERSION_TAG => {
				read_header(file);
				let scenario = &mut *cx.gs.scenario;
				scenario.version.reset();
				scenario.version.read(file);
				if ScenarioVersionInfo::of(scenario).unrounded_below(OLD_FORMAT_BELOW) {
					scenario.old_format = 1;
				}
				Self::done(cx.gs, 4, 1);
				let version = &cx.gs.scenario.version;
				self.version = (version.major, version.minor);
				if !matches!(
					self.version,
					expanded::BIQ_VERSION | WorldSize::BIQ_VERSION | MAP_OPTIONS_VERSION
				) && !(OLDEST_MAJOR..=NEWEST_MAJOR).contains(&version.major)
				{
					return BAD_VERSION;
				}
			}
			ScenarioGameInfo::TAG => {
				if !self.wanted(2, 1) {
					return LOADED;
				}
				read_header(file);
				let scenario = &mut *cx.gs.scenario;
				scenario.game_setup.reset();
				let version = ScenarioVersionInfo::of(scenario);
				scenario.game_setup.read(file, version.bits());
				if version.below(GAME_RULES_BELOW) {
					debug_output(STR_GAME_12_08);
					scenario.game_setup.rules |= ScenarioGameInfo::SCIENTIFIC_LEADERS;
				}
				Self::done(cx.gs, 2, 1);
			}
			LeaderInfo::TAG => self.reader(cx, file, 2, 2, |cx, f| cx.gs.scenario.read_leaders(f)),
			Building::TAG => self.reader(cx, file, 0, 1, |cx, f| cx.gs.scenario.read_buildings(f)),
			DifficultyLevel::TAG => {
				self.reader(cx, file, 0, 8, |cx, f| cx.gs.scenario.read_difficulties(f));
			}
			EspionageMission::TAG => self.reader(cx, file, 0, 0x20, Scenario::read_espionage),
			GovernmentType::TAG => {
				self.reader(cx, file, 0, 0x100, |cx, f| {
					cx.gs.scenario.read_governments(f)
				});
			}
			Rules::TAG => self.reader(cx, file, 0, 0x200, |cx, f| cx.gs.scenario.read_rules(f)),
			UnitPrototype::TAG => {
				self.reader(cx, file, 0, 0x400, |cx, f| {
					cx.gs.scenario.read_unit_types(f)
				});
			}
			expanded::TAG
				if matches!(self.version, expanded::BIQ_VERSION | MAP_OPTIONS_VERSION)
					&& self.wanted(0, 0x800) =>
			{
				let Some(extra) = ExpandedCivs::read(file, &cx.gs.scenario) else {
					return BAD_VERSION;
				};
				self.expanded_civs = Some(extra);
			}
			GameRace::TAG if self.wanted(0, 0x800) => {
				let extra = self.expanded_civs.take();
				if self.version == expanded::BIQ_VERSION && extra.is_none() {
					return BAD_VERSION;
				}
				if !cx
					.gs
					.scenario
					.read_civilizations(cx.es, file, extra.is_some())
				{
					return TOO_LARGE;
				}
				cx.gs.expanded_civs = extra;
				Self::done(cx.gs, 0, 0x800);
			}
			TerrainInfo::TAG => self.reader(cx, file, 0, 0x2000, Scenario::read_terrains),
			TerraformImprovement::TAG => {
				self.reader(cx, file, 0, 0x4000, Scenario::read_worker_jobs)
			}
			WorldSize::TAG => self.reader(cx, file, 0, 0x8000, Scenario::read_world_sizes),
			UnitInfo::TAG => self.reader(cx, file, 1, 8, |cx, f| cx.gs.scenario.read_units(f)),
			WORLD_MAP_TAG => {
				if !self.wanted(1, WORLD_MAP_BIT) {
					return LOADED;
				}
				Scenario::read_world_map(cx.gs, file, self.version == MAP_OPTIONS_VERSION);
				self.map_geometry_read |= WORLD_MAP_BIT;
				Self::done(cx.gs, 1, WORLD_MAP_BIT);
			}
			CONTINENTS_TAG => {
				self.reader(cx, file, 1, 0x20, |cx, f| {
					Scenario::read_continents(cx.gs, f)
				});
			}
			TILES_TAG => {
				if !self.wanted(1, TILES_BIT) {
					return LOADED;
				}
				if !Scenario::read_tiles(cx, file, self.map_geometry_read & WORLD_MAP_BIT != 0) {
					return BAD_MAP;
				}
				self.map_geometry_read |= TILES_BIT;
				Self::done(cx.gs, 1, TILES_BIT);
			}
			WORLD_CHARACTERISTICS_TAG => self.reader(cx, file, 1, 0x80, |cx, f| {
				Scenario::read_world_characteristics(cx.gs, f);
			}),
			FLAVORS_TAG => {
				// FLAV's reader takes the section after its tag, which the
				// loader reads.
				if !self.wanted(0, 0x10000) {
					return LOADED;
				}
				read_dword(file);
				GameFlavor::read(cx, file);
				Self::done(cx.gs, 0, 0x10000);
			}
			Resource::TAG => {
				if !self.wanted(0, 0x80) {
					return LOADED;
				}
				let scenario = &mut *cx.gs.scenario;
				scenario.resources_resize(read_header(file) as i32);
				for i in 0..scenario.resource_count {
					read_record(&mut scenario.resources, i as usize, |r| r.read(file));
				}
				Self::done(cx.gs, 0, 0x80);
			}
			Tech::TAG => {
				if !self.wanted(0, 0x1000) {
					return LOADED;
				}
				let scenario = &mut *cx.gs.scenario;
				scenario.resize_techs(read_header(file) as i32);
				scenario.dated_tech_count = 0;
				for i in 0..scenario.tech_count {
					let era = read_record(&mut scenario.techs, i as usize, |r| {
						r.read(file);
						r.era
					});
					if era != -1 {
						scenario.dated_tech_count += 1;
					}
				}
				Self::done(cx.gs, 0, 0x1000);
			}
			CitizenType::TAG => {
				if !self.wanted(0, 2) {
					return LOADED;
				}
				let scenario = &mut *cx.gs.scenario;
				scenario.resize_citizens(read_header(file) as i32);
				scenario.default_citizen = 0;
				for i in 0..scenario.citizen_count {
					let is_default = read_record(&mut scenario.citizens, i as usize, |r| {
						r.read(file);
						r.is_default
					});
					if is_default != 0 {
						scenario.default_citizen = i;
					}
				}
				Self::done(cx.gs, 0, 2);
			}
			ExperienceLevel::TAG => {
				if !self.wanted(0, 0x40) {
					return LOADED;
				}
				let count = read_header(file);
				if count != EXPECTED_COUNT {
					count_error(cx, EXPECTED_COUNT as i32, STR_BIC_ERROR_EXPR);
				}
				let scenario = &mut *cx.gs.scenario;
				scenario.resize_experience(count as i32);
				for i in 0..scenario.experience_count {
					read_record(&mut scenario.experience, i as usize, |r| r.read(file));
				}
				Self::done(cx.gs, 0, 0x40);
			}
			Era::TAG => {
				if !self.wanted(0, 0x10) {
					return LOADED;
				}
				let count = read_header(file);
				if count != EXPECTED_COUNT {
					count_error(cx, EXPECTED_COUNT as i32, STR_BIC_ERROR_ERAS);
				}
				let scenario = &mut *cx.gs.scenario;
				scenario.resize_eras(count as i32);
				for i in 0..scenario.era_count {
					read_record(&mut scenario.eras, i as usize, |r| r.read(file));
				}
				Self::done(cx.gs, 0, 0x10);
			}
			CulturalOpinion::TAG => {
				if !self.wanted(0, 4) {
					return LOADED;
				}
				read_dword(file);
				let scenario = &mut *cx.gs.scenario;
				if ScenarioVersionInfo::of(scenario).unrounded_below(CULTURES_PADDED_BELOW) {
					debug_output(STR_CULT_4_00);
					fseek(file, CULTURES_PADDING, SEEK_CUR);
				}
				let count = read_dword(file);
				scenario.resize_cultures(count as i32);
				scenario.lowest_culture_ratio = 0;
				scenario.lowest_culture_ratio_index = -1;
				for i in 0..scenario.culture_count {
					read_record(&mut scenario.cultures, i as usize, |r| r.read(file));
				}
				scenario.determine_default_culture_ratio();
				Self::done(cx.gs, 0, 4);
			}
			StartLocationInfo::TAG => {
				if !self.wanted(1, 4) {
					return LOADED;
				}
				let scenario = &mut *cx.gs.scenario;
				scenario.resize_start_locations(read_header(file) as i32);
				for i in 0..scenario.start_location_count {
					read_record(&mut scenario.start_locations, i as usize, |r| r.read(file));
				}
				Self::done(cx.gs, 1, 4);
			}
			ColonyInfo::TAG => {
				if !self.wanted(1, 2) {
					return LOADED;
				}
				let scenario = &mut *cx.gs.scenario;
				scenario.resize_colonies(read_header(file) as i32);
				for i in 0..scenario.colony_count {
					read_record(&mut scenario.colonies, i as usize, |r| r.read(file));
				}
				Self::done(cx.gs, 1, 2);
			}
			CityInfo::TAG => {
				if !self.wanted(1, 1) {
					return LOADED;
				}
				let scenario = &mut *cx.gs.scenario;
				scenario.resize_cities(read_header(file) as i32);
				for i in 0..scenario.city_count {
					read_record(&mut scenario.cities, i as usize, |r| r.read(file));
				}
				Self::done(cx.gs, 1, 1);
			}
			_ => {}
		}
		LOADED
	}
}

/// A section skipped from its start: the tag, CULT's 8 bytes more before
/// 4.00, the count and each record by its length. A count or a length that
/// the file ends inside is what the local held before: 0 for the count, the
/// record before's for a length.
fn skip(scenario: &Scenario, file: &mut CrtFile, tag: u32) {
	fseek(file, 4, SEEK_CUR);
	if tag == CulturalOpinion::TAG
		&& ScenarioVersionInfo::of(scenario).unrounded_below(CULTURES_PADDED_BELOW)
	{
		fseek(file, CULTURES_PADDING, SEEK_CUR);
	}
	let mut count = [0u8; 4];
	let mut length = [0u8; 4];
	fread(&mut count, 4, 1, file);
	for _ in 0..i32::from_le_bytes(count) {
		fread(&mut length, 4, 1, file);
		fseek(file, i32::from_le_bytes(length), SEEK_CUR);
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
	pub fn load_scenario(cx: &mut Cx<'_>, path: &[u8], mask: &[u32; 5]) -> i32 {
		let old_cursor = input::cursor();
		input::set_cursor(IDC_WAIT);
		{
			let scenario = &mut *cx.gs.scenario;
			for (loaded, &word) in scenario.sections_loaded.iter_mut().zip(mask) {
				if word != 0 {
					*loaded = 0;
				}
			}
			if mask[2] != 0 {
				scenario.resize_leaders(0);
				scenario.first_human_player = -1;
				scenario.game_setup.reset();
			}
			if mask[1] != 0 {
				scenario.resize_start_locations(0);
				scenario.resize_cities(0);
				scenario.resize_units(0);
				scenario.resize_colonies(0);
			}
		}

		let path = until_nul(path).to_vec();
		let mut temp = TempFile::new();
		let file = temp.decompress_file(&path, None).to_vec();
		let mut load_result = Scenario::load(cx, &file, mask);
		cx.gs.scenario.loaded = u8::from(load_result == 0);
		if load_result == 0 {
			if cx.gs.scenario.sections_loaded[0] == 0 {
				if same_ignoring_case(&file, &default_rules(&cx.gs.scenario)) {
					load_result = NO_DEFAULT_RULES;
					let network = is_multiplayer(cx.gs);
					let flags = if network { Popup::NONBLOCKING } else { 0 };
					set_text(cx, STR_LOAD_SCENARIO_ERROR_NO_DEFAULT_RULES, flags);
					cx.gs.scenario.loaded = 0;
				} else {
					let scenario = &cx.gs.scenario;
					let title = scenario.version.title.view().to_vec();
					let description = scenario.version.description.view().to_vec();
					if default_rules_loaded(&cx.gs.scenario) && cx.gs.scenario.rules_file[0] == 0 {
						load_result = 0;
					} else {
						let scenario = &mut *cx.gs.scenario;
						scenario.default_rules_kind = scenario.rules_kind;
						let rules_mask = [NONE, 0, 0, 0, 0];
						let rules = default_rules(scenario);
						load_result = Scenario::load_scenario(cx, &rules, &rules_mask);
						let scenario = &mut *cx.gs.scenario;
						scenario.default_rules_kind = scenario.rules_kind;
					}
					let scenario = &mut *cx.gs.scenario;
					scenario.loaded_from_stream = 0;
					let version = &mut scenario.version;
					version.title.assign_padded(&title);
					version.description.assign_padded(&description);
				}
			} else {
				// The sum that conquests.mb holds. The original opens it by
				// the file's global conquests_mb_name, which holds the
				// literal's address and which nothing writes.
				let expected =
					fopen(STR_CONQUESTS_MB_NAME_TEXT, STR_RB.get()).map_or(0, |mut mb| {
						let sum = read_dword(&mut mb);
						fclose(mb);
						sum
					});
				let scenario = &mut *cx.gs.scenario;
				if crate::map::paths::file_adler32(&file) != expected {
					scenario.rules_kind = 0;
				} else if scenario.rules_kind == 0 {
					scenario.rules_kind = 1;
				}
			}
			// The first human player moved to the first place, one place at
			// a time, outside a network game.
			let network = is_multiplayer(cx.gs);
			let scenario = &mut *cx.gs.scenario;
			if scenario.sections_loaded[2] != 0
				&& scenario.leader_count > 0
				&& scenario.first_human_player > 0
				&& !network
			{
				for i in (1..=scenario.first_human_player).rev() {
					scenario.swap_players(i, i - 1);
				}
				scenario.first_human_player = 0;
			}
		}
		cx.gs.scenario.rules_file[0] = 0;
		input::set_cursor(old_cursor);
		if load_result < 0 || (load_result > 1 && load_result != BAD_VERSION) {
			set_text(cx, STR_LOAD_SCENARIO_ERROR, 0);
		} else if load_result == BAD_VERSION {
			let mut popup = Popup::new(cx, PopupKind::Shared);
			let version = &cx.gs.scenario.version;
			let text = sprintf(
				STR_VERSION_FORMAT,
				&[Arg::Int(version.major), Arg::Int(version.minor)],
			);
			cx.es.temp_str.assign(&text);
			popup.text(cx, STR_LOAD_SCENARIO_ERROR_VERSION, -1, None, 0);
			popup.show(cx);
			popup.release(cx);
		} else if path != cx.es.bic_in_tmp_name.get() {
			// The scenario's name: the file's, without its folder and extension.
			let slash = path.iter().rposition(|&b| b == b'\\');
			let dot = path.iter().rposition(|&b| b == b'.');
			let base = slash.map_or(0, |at| at + 1);
			if let Some(dot) = dot.filter(|&dot| dot > base) {
				cx.gs
					.scenario
					.game_setup
					.scenario_name
					.assign_truncated(&path[base..dot]);
			}
		}
		drop(temp);
		load_result
	}

	/// The loader (path, mask): the file at `path` read into the scenario, the
	/// sections that the mask has (and VER#) by their readers, each other one
	/// skipped by its records' lengths. 0, or 2 for a file shorter than its
	/// magic, 3 for one too large, 4 for a bad magic, 6 where it cannot be
	/// opened, 7 for an unsupported version or missing expanded roster data,
	/// and 8 for a map whose dimensions and tiles disagree, which leaves the
	/// map as it was or without tiles.
	pub fn load(cx: &mut Cx<'_>, path: &[u8], mask: &[u32; 5]) -> i32 {
		let scenario = &mut *cx.gs.scenario;
		scenario.old_format = 0;
		scenario.load_path.assign_capped(path, MAX_PATH);
		let Some(mut file) = fopen(path, STR_RB.get()) else {
			return CANNOT_OPEN;
		};
		fseek(&mut file, 0, SEEK_END);
		scenario.biq_size = ftell(&mut file) as u32;
		fseek(&mut file, 0, SEEK_SET);
		let mut tag = [0u8; 4];
		let mut result = LOADED;
		if scenario.biq_size > LARGEST_FILE {
			result = TOO_LARGE;
		} else if fread(&mut tag, 1, 4, &mut file) != 4 {
			result = TRUNCATED;
		} else if !matches!(
			u32::from_le_bytes(tag),
			Scenario::MAGIC_BIC | Scenario::MAGIC_BICX | Scenario::MAGIC_BICQ
		) {
			result = BAD_MAGIC;
		} else {
			let map = &cx.gs.scenario.map;
			let (previous_width, previous_height) = (map.width, map.height);
			let previous_count = map.tile_count;
			if mask[1] & WORLD_MAP_BIT != 0 {
				cx.gs.map_options = 0;
			}
			let mut loader = Loader {
				mask,
				map_geometry_read: 0,
				version: (0, 0),
				expanded_civs: None,
			};
			while result == LOADED {
				let start = ftell(&mut file);
				if fread(&mut tag, 1, 4, &mut file) != 4 {
					break;
				}
				fseek(&mut file, start, SEEK_SET);
				result = loader.section(cx, &mut file, u32::from_le_bytes(tag), start);
			}
			if result == BAD_MAP || !loader.valid_map(&cx.gs.scenario.map) {
				if result == LOADED {
					result = BAD_MAP;
				}
				// A rejected load must leave dimensions that fit the tiles
				// still held.
				if cx.gs.scenario.map.tile_count == previous_count {
					let map = &mut cx.gs.scenario.map;
					map.width = previous_width;
					map.height = previous_height;
				} else {
					Civ3World::delete_tiles(cx);
					let map = &mut cx.gs.scenario.map;
					map.width = 0;
					map.height = 0;
				}
				cx.gs.scenario.sections_loaded[1] = 0;
			}
		}
		fclose(file);
		result
	}
}

// ------------------------------------------------------------ the load sequence

/// The load sequence's results besides the loader's: 5 where a file of the
/// default rules has none.
const NO_DEFAULT_RULES: i32 = 5;
/// The cursor while the scenario loads (IDC_WAIT).
const IDC_WAIT: u32 = 32514;
const NONE: u32 = 0xffff_ffff;

/// The file the default rules are taken from: the scenario's rules_file, or
/// that of its rules_kind (scenario_rules_file_name, 0x0059b650, with its
/// argument set).
fn default_rules(scenario: &Scenario) -> Vec<u8> {
	if scenario.rules_file[0] != 0 {
		return scenario.rules_file.view().to_vec();
	}
	if scenario.rules_kind == 2 {
		STR_CIV3F_BIX.to_vec()
	} else {
		STR_CONQUESTS_BIQ.to_vec()
	}
}

/// Whether the default rules that the scenario has are those it loaded last
/// (0x0059b680).
pub(crate) fn default_rules_loaded(scenario: &Scenario) -> bool {
	scenario.loaded != 0
		&& scenario.rules_kind != 0
		&& scenario.default_rules_kind == scenario.rules_kind
}

/// A popup (shared) of `key`'s text with `flags` (its vtable's slot, which
/// Popup::form_set_text calls too), shown, and its record ended.
fn set_text(cx: &mut Cx<'_>, key: &[u8], flags: u32) {
	let mut popup = Popup::new(cx, PopupKind::Shared);
	popup.text(cx, key, -1, None, flags);
	popup.show(cx);
	popup.release(cx);
}
