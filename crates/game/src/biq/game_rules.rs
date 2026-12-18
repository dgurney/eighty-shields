//! The scenario's GAME and RULE sections: one record each, which the loader
//! reads into two objects of the scenario rather than into an array. GAME
//! is the scenario's setup and victory conditions, RULE the general rules.

use civ3_base::crt::CrtFile;
use civ3_base::hash::{Hasher, Visit};
use civ3_base::{Fields, FixedString, Vtable, fourcc, vtable};

use crate::biq::reader::RecordReader;
use crate::biq::records::new_block;
use crate::biq::version::ScenarioVersionInfo;
use crate::biq::writer::RecordWriter;
use crate::game::clamp_int;

const STR_BLACK_DEATH: &[u8] = b"Black Death";
const STR_UNKNOWN: &[u8] = b"Unknown";

/// The GAME object's timescale, as reset sets it: the turns of each of its
/// seven parts, and the years (base time units) of each turn in them.
const TIMESCALE_TURNS: [i32; 7] = [25, 25, 40, 50, 100, 100, 100];
const TIMESCALE_UNITS: [i32; 7] = [50, 40, 25, 20, 10, 5, 2];

/// The entry `i` of one of the playable civilizations' arrays, where the
/// array has it.
fn entry(array: Option<&[i32]>, i: i32) -> Option<i32> {
	array?.get(i as u32 as usize).copied()
}

/// The GAME section's object, the scenario's at 0xbc8: no vtable. Its
/// fields are as in the file but for search_path, which the resolver fills,
/// and the order: the reader reads gold_for_capture, the flags at 0x1a70 to
/// 0x1a72, the plague variation roll, and the eruption period late. Older
/// formats stop after search_folders. The playable civilization count
/// determines the length of both arrays.
#[derive(Fields, Clone, Default, PartialEq)]
pub struct ScenarioGameInfo {
	/// 0x0000, 1 from reset
	pub use_default_rules: i32,
	/// 0x0004, 1 from reset
	pub default_victory_conditions: i32,
	/// 0x0008, RACE indices: new int[playable_civ_count], -1 at first
	#[hash(custom)]
	pub playable_civs: Option<Vec<i32>>,
	/// 0x000c, the alliance of each: new int[playable_civ_count], 0 at first
	#[hash(custom)]
	pub civ_alliances: Option<Vec<i32>>,
	/// 0x0010
	pub playable_civ_count: i32,
	/// 0x0014, bits; the loader sets added_in_12_08 for older files
	pub rules: u32,
	/// 0x0018, 1 from reset
	pub place_captured_units: i32,
	/// 0x001c, 1 from reset
	pub auto_place_kings: i32,
	/// 0x0020, 1 from reset
	pub auto_place_victory_locations: i32,
	/// 0x0024
	pub debug_mode: i32,
	/// 0x0028
	pub use_time_limit: i32,
	/// 0x002c
	pub base_time_unit: i32,
	/// 0x0030, 1 to 12
	pub start_month: i32,
	/// 0x0034, 1 to 52
	pub start_week: i32,
	/// 0x0038, -4000 from reset
	pub start_year: i32,
	/// 0x003c
	pub minute_time_limit: i32,
	/// 0x0040, 540 from reset
	pub turn_limit: i32,
	/// 0x0044
	pub turns_per_timescale_part: [i32; 7],
	/// 0x0060
	pub time_units_per_turn: [i32; 7],
	/// 0x007c
	pub victory_point_limit: i32,
	/// 0x0080
	pub city_elimination_count: i32,
	/// 0x0084
	pub one_city_culture_win_limit: i32,
	/// 0x0088
	pub all_cities_culture_win_limit: i32,
	/// 0x008c
	pub domination_terrain_percent: i32,
	/// 0x0090
	pub domination_population_percent: i32,
	/// 0x0094
	pub wonder_vp: i32,
	/// 0x0098
	pub defeating_unit_vp: i32,
	/// 0x009c
	pub advancement_vp: i32,
	/// 0x00a0
	pub city_conquest_vp: i32,
	/// 0x00a4
	pub victory_location_vp: i32,
	/// 0x00a8
	pub capture_special_unit_vp: i32,
	/// 0x00ac
	pub gold_for_capture: i32,
	/// 0x00b0, 1 selects Fantasy assets and music (0x005987b4, 0x00536268)
	pub fantasy_mode: i32,
	/// 0x00b4, the scenario's folders, separated by ';'
	pub search_folders: FixedString<0x1450>,
	/// 0x1504
	pub alliance_names: [FixedString<256>; 5],
	/// 0x1a04, 1 where the alliances are at war
	pub alliance_wars: [[i32; 5]; 5],
	/// 0x1a68
	pub alliance_victory_type: i32,
	/// 0x1a6c, 1 from reset
	pub respawn_flag_units: i32,
	/// 0x1a70
	pub capture_any_flag: u8,
	/// 0x1a71, from a dword in the older format
	pub map_visible: u8,
	/// 0x1a72, 0 for the older format and where the record ends before it
	pub is_scenario: u8,
	/// 0x1a73, "Black Death" from reset
	pub plague_name: FixedString<260>,
	/// 0x1b77
	pub permit_plagues: u8,
	/// 0x1b78
	pub plague_earliest_start: i32,
	/// 0x1b7c
	pub plague_variation: i32,
	/// 0x1b80
	pub plague_duration: i32,
	/// 0x1b84
	pub plague_strength: i32,
	/// 0x1b88, 1 from reset
	pub plague_grace_period: i32,
	/// 0x1b8c, 1 from reset
	pub plague_max_occurrences: i32,
	/// 0x1b90, -1 until the first plague check. The start date uses a separate draw.
	pub plague_variation_roll: i32,
	/// 0x1b94, 0 excludes the scenario from the campaign record
	pub campaign: i32,
	/// 0x1b98, its file's stem from the load sequence at 0x0059afa2
	pub scenario_name: FixedString<260>,
	/// 0x1c9c
	pub retain_culture: u8,
	/// 0x1ca0, 5000 for the older format and where the record ends before it
	#[layout(offset = 0x1ca0)]
	pub eruption_period: i32,
	/// 0x1ca4, not in the file: the resolver's fantasy folder
	pub search_path: FixedString<0x1450>,
	/// 0x30f4, 24 from reset
	pub mp_base_time: i32,
	/// 0x30f8, 3 from reset
	pub mp_city_time: i32,
	/// 0x30fc, 1 from reset
	pub mp_unit_time: i32,
}

/// The playable civilizations' and their alliances' arrays after the
/// record's other fields, as many as the count.
impl Visit for ScenarioGameInfo {
	fn visit(&self, h: &mut Hasher<'_>) {
		h.fields(self);
		h.array(
			"playable_civs",
			self.playable_civs.as_deref(),
			i64::from(self.playable_civ_count),
		);
		h.array(
			"civ_alliances",
			self.civ_alliances.as_deref(),
			i64::from(self.playable_civ_count),
		);
	}
}

impl ScenarioGameInfo {
	pub const TAG: u32 = fourcc(b"GAME");

	/// Scenarios from before 12.08 allow scientific leaders by default.
	pub const SCIENTIFIC_LEADERS: u32 = 0x40000;

	/// The constructor: no arrays, not in fantasy mode, then the reset.
	pub fn new() -> Self {
		let mut setup = Self::default();
		setup.reset();
		setup
	}

	/// set_playable_civ_count(n): both arrays freed, and n of each
	/// allocated, the civilizations -1 and the alliances 0. The destructor
	/// is the count's 0.
	pub fn set_playable_civ_count(&mut self, count: u32) {
		self.playable_civs = None;
		self.civ_alliances = None;
		self.playable_civ_count = count as i32;
		if count != 0 {
			self.playable_civs = new_block(count, -1);
			self.civ_alliances = new_block(count, 0);
		}
	}

	/// reset(): the defaults of a new scenario, as the editor's [guess]:
	/// every civilization's alliances and arrays gone, the standard timescale
	/// from 4000 BC, the victory points, no folders, alliances or plague but
	/// its name, and the multiplayer times. Leaves fantasy_mode and
	/// search_path. It calls the clamp once for equal values and copies
	/// "Unknown" a byte at a time; the clamps of constants to the fields'
	/// ranges are the editor's setters' [guess], so the results are
	/// constants.
	pub fn reset(&mut self) {
		self.use_default_rules = 1;
		self.default_victory_conditions = 1;
		self.set_playable_civ_count(0);
		self.rules = 0;
		self.place_captured_units = 1;
		self.auto_place_kings = 1;
		self.auto_place_victory_locations = 1;
		self.debug_mode = 0;
		self.use_time_limit = 0;
		self.base_time_unit = 0;
		self.start_month = clamp_int(1, 1, 12);
		self.start_week = clamp_int(1, 1, 52);
		self.start_year = clamp_int(-4000, -10000, 10000);
		if self.start_year == 0 {
			self.start_year = 1;
		}
		self.minute_time_limit = clamp_int(0, 0, 1440);
		self.turn_limit = clamp_int(540, 1, 1000);
		self.turns_per_timescale_part = TIMESCALE_TURNS.map(|turns| clamp_int(turns, 0, 1000));
		self.time_units_per_turn = TIMESCALE_UNITS.map(|units| clamp_int(units, 0, 1000));
		self.victory_point_limit = 50000;
		self.city_elimination_count = 1;
		self.one_city_culture_win_limit = 20000;
		self.all_cities_culture_win_limit = 100000;
		self.domination_terrain_percent = 66;
		self.domination_population_percent = 66;
		self.wonder_vp = 10;
		self.defeating_unit_vp = 10;
		self.advancement_vp = 5;
		self.city_conquest_vp = 100;
		self.victory_location_vp = 25;
		self.capture_special_unit_vp = 1000;
		self.is_scenario = 0;
		self.gold_for_capture = 0;
		self.search_folders.assign_padded(b"");
		self.alliance_names = Default::default();
		self.alliance_wars = [[0; 5]; 5];
		self.map_visible = 0;
		self.respawn_flag_units = 1;
		self.capture_any_flag = 0;
		self.alliance_victory_type = 0;
		self.permit_plagues = 0;
		self.plague_earliest_start = 0;
		self.plague_variation = 0;
		self.plague_duration = 0;
		self.plague_strength = 0;
		self.plague_name.assign_n(STR_BLACK_DEATH, 0x103);
		self.plague_grace_period = 1;
		self.plague_max_occurrences = 1;
		self.plague_variation_roll = -1;
		self.campaign = 0;
		// An inlined strcpy: the string and its NUL, and nothing after them.
		self.scenario_name.assign(STR_UNKNOWN);
		self.retain_culture = 0;
		self.eruption_period = 5000;
		self.mp_base_time = 24;
		self.mp_city_time = 3;
		self.mp_unit_time = 1;
	}

	/// The GAME record's reader (reader.rs), given the version as a float:
	/// the playable civilizations reallocated by the setter from the count
	/// in the file, the timescale and the folders, then for a version above
	/// 11.19 the rest of Conquests' fields, mostly alone, in the file's
	/// order, else one dword for map_visible. A missing scenario flag defaults
	/// to zero. A missing eruption period or plague variation roll makes the
	/// eruption period default to 5000.
	pub fn read(&mut self, file: &mut CrtFile, version_bits: u32) {
		let mut reader = RecordReader::new(file, 0);
		reader.read_length();
		if reader.field_of(&mut self.use_default_rules)
			&& reader.field_of(&mut self.default_victory_conditions)
			&& reader.left() >= 4
		{
			reader.field_of(&mut self.playable_civ_count);
			self.set_playable_civ_count(self.playable_civ_count as u32);
		}
		if self.playable_civ_count != 0
			&& let Some(civs) = self.playable_civs.as_mut()
		{
			reader.items(&mut civs[..]);
		}
		let _ = reader.field_of(&mut self.rules)
			&& reader.field_of(&mut self.place_captured_units)
			&& reader.field_of(&mut self.auto_place_kings)
			&& reader.field_of(&mut self.auto_place_victory_locations)
			&& reader.field_of(&mut self.debug_mode)
			&& reader.field_of(&mut self.use_time_limit)
			&& reader.field_of(&mut self.base_time_unit)
			&& reader.field_of(&mut self.start_month)
			&& reader.field_of(&mut self.start_week)
			&& reader.field_of(&mut self.start_year)
			&& reader.field_of(&mut self.minute_time_limit)
			&& reader.field_of(&mut self.turn_limit);
		let _ = reader.field_of(&mut self.turns_per_timescale_part)
			&& reader.field_of(&mut self.time_units_per_turn);
		reader.field_of(&mut self.search_folders);
		// The newer format for a greater version, and for a NaN too.
		if ScenarioVersionInfo::from_float(f32::from_bits(version_bits)).at_most(11.19) {
			if reader.left() >= 4 {
				// The older format's dword is read into the version's
				// argument slot: a file that ends inside it leaves the
				// version's bytes.
				let mut visible = version_bits;
				reader.field_of(&mut visible);
				self.map_visible = u8::from(visible != 0);
			}
			self.is_scenario = 0;
			self.eruption_period = 5000;
			reader.finish();
			return;
		}
		if self.playable_civ_count != 0
			&& let Some(alliances) = self.civ_alliances.as_mut()
		{
			reader.items(&mut alliances[..]);
		}
		let _ = reader.field_of(&mut self.victory_point_limit)
			&& reader.field_of(&mut self.city_elimination_count)
			&& reader.field_of(&mut self.one_city_culture_win_limit)
			&& reader.field_of(&mut self.all_cities_culture_win_limit)
			&& reader.field_of(&mut self.domination_terrain_percent)
			&& reader.field_of(&mut self.domination_population_percent)
			&& reader.field_of(&mut self.wonder_vp)
			&& reader.field_of(&mut self.defeating_unit_vp)
			&& reader.field_of(&mut self.advancement_vp)
			&& reader.field_of(&mut self.city_conquest_vp)
			&& reader.field_of(&mut self.victory_location_vp)
			&& reader.field_of(&mut self.capture_special_unit_vp)
			&& reader.field_of(&mut self.fantasy_mode);
		if !reader.field_of(&mut self.is_scenario) {
			self.is_scenario = 0;
		}
		reader.field_of(&mut self.alliance_names);
		reader.field_of(&mut self.alliance_wars);
		reader.field_of(&mut self.alliance_victory_type);
		reader.field_of(&mut self.plague_name);
		reader.field_of(&mut self.permit_plagues);
		let _ = reader.field_of(&mut self.plague_earliest_start)
			&& reader.field_of(&mut self.plague_variation)
			&& reader.field_of(&mut self.plague_duration)
			&& reader.field_of(&mut self.plague_strength)
			&& reader.field_of(&mut self.plague_grace_period)
			&& reader.field_of(&mut self.plague_max_occurrences)
			&& reader.field_of(&mut self.campaign);
		reader.field_of(&mut self.scenario_name);
		reader.field_of(&mut self.respawn_flag_units);
		reader.field_of(&mut self.capture_any_flag);
		reader.field_of(&mut self.gold_for_capture);
		let _ = reader.field_of(&mut self.map_visible) && reader.field_of(&mut self.retain_culture);
		if !(reader.field_of(&mut self.plague_variation_roll)
			&& reader.field_of(&mut self.eruption_period))
		{
			self.eruption_period = 5000;
		}
		let _ = reader.field_of(&mut self.mp_base_time)
			&& reader.field_of(&mut self.mp_city_time)
			&& reader.field_of(&mut self.mp_unit_time);
		reader.finish();
	}

	/// The alliance of a playable civilization (a RACE record's index): its
	/// entry in civ_alliances, 0 for one that is not playable. The original
	/// looks for the civilization twice, the second time for its index: the
	/// first's test of the count is the only one.
	pub fn civ_alliance(&self, civ: i32) -> i32 {
		let n = self.playable_civ_count;
		if n == 0 {
			return 0;
		}
		(0..n)
			.find(|&i| entry(self.playable_civs.as_deref(), i) == Some(civ))
			.and_then(|i| entry(self.civ_alliances.as_deref(), i))
			.unwrap_or(0)
	}

	/// Whether any playable civilization is in an alliance (an entry of
	/// civ_alliances not 0).
	pub fn has_alliances(&self) -> bool {
		(0..self.playable_civ_count)
			.any(|i| entry(self.civ_alliances.as_deref(), i).is_some_and(|a| a != 0))
	}

	/// Whether a civilization (a RACE record's index) may be played: one of
	/// the playable civilizations, or any where the list is empty.
	pub fn is_playable(&self, civ: i32) -> bool {
		let n = self.playable_civ_count;
		if n == 0 {
			return true;
		}
		(0..n).any(|i| entry(self.playable_civs.as_deref(), i) == Some(civ))
	}

	/// write(file): the GAME record (writer.rs), always of the newer format:
	/// the reader's fields in its order, those it reads out of order where it
	/// reads them, and map_visible as its byte rather than the older format's
	/// dword. Each array goes as one after the count where the object has
	/// both a count that is not 0 and the array, whatever the count. The
	/// strings and the alliances' names go whole, past their NULs, as the
	/// object holds them.
	pub fn write(&self, file: &mut CrtFile) {
		let mut writer = RecordWriter::new(file);
		writer.one_field(&self.use_default_rules);
		writer.one_field(&self.default_victory_conditions);
		writer.one_field(&self.playable_civ_count);
		if self.playable_civ_count != 0
			&& let Some(civs) = &self.playable_civs
		{
			writer.items(civs);
		}
		writer.one_field(&self.rules);
		writer.one_field(&self.place_captured_units);
		writer.one_field(&self.auto_place_kings);
		writer.one_field(&self.auto_place_victory_locations);
		writer.one_field(&self.debug_mode);
		writer.one_field(&self.use_time_limit);
		writer.one_field(&self.base_time_unit);
		writer.one_field(&self.start_month);
		writer.one_field(&self.start_week);
		writer.one_field(&self.start_year);
		writer.one_field(&self.minute_time_limit);
		writer.one_field(&self.turn_limit);
		writer.one_field(&self.turns_per_timescale_part);
		writer.one_field(&self.time_units_per_turn);
		writer.one_field(&self.search_folders);
		if self.playable_civ_count != 0
			&& let Some(alliances) = &self.civ_alliances
		{
			writer.items(alliances);
		}
		writer.one_field(&self.victory_point_limit);
		writer.one_field(&self.city_elimination_count);
		writer.one_field(&self.one_city_culture_win_limit);
		writer.one_field(&self.all_cities_culture_win_limit);
		writer.one_field(&self.domination_terrain_percent);
		writer.one_field(&self.domination_population_percent);
		writer.one_field(&self.wonder_vp);
		writer.one_field(&self.defeating_unit_vp);
		writer.one_field(&self.advancement_vp);
		writer.one_field(&self.city_conquest_vp);
		writer.one_field(&self.victory_location_vp);
		writer.one_field(&self.capture_special_unit_vp);
		writer.one_field(&self.fantasy_mode);
		writer.one_field(&self.is_scenario);
		writer.one_field(&self.alliance_names);
		writer.one_field(&self.alliance_wars);
		writer.one_field(&self.alliance_victory_type);
		writer.one_field(&self.plague_name);
		writer.one_field(&self.permit_plagues);
		writer.one_field(&self.plague_earliest_start);
		writer.one_field(&self.plague_variation);
		writer.one_field(&self.plague_duration);
		writer.one_field(&self.plague_strength);
		writer.one_field(&self.plague_grace_period);
		writer.one_field(&self.plague_max_occurrences);
		writer.one_field(&self.campaign);
		writer.one_field(&self.scenario_name);
		writer.one_field(&self.respawn_flag_units);
		writer.one_field(&self.capture_any_flag);
		writer.one_field(&self.gold_for_capture);
		writer.one_field(&self.map_visible);
		writer.one_field(&self.retain_culture);
		writer.one_field(&self.plague_variation_roll);
		writer.one_field(&self.eruption_period);
		writer.one_field(&self.mp_base_time);
		writer.one_field(&self.mp_city_time);
		writer.one_field(&self.mp_unit_time);
		writer.finish();
	}
}

/// A culture level's name in the RULE record, 64 bytes each.
#[derive(Fields, Clone, Copy, Default, PartialEq)]
pub struct CultureLevelName {
	pub text: FixedString<64>,
}

/// The RULE section's object, the scenario's at 0x3cdc: a class with a
/// one-slot vtable, the scalar deleting destructor. Its fields are as in the
/// file but for spaceship_part_count, which the reader reads before
/// spaceship_parts, and culture_level_count, before culture_level_names.
/// Reset clamps most counts and percentages to ranges, which the editor's
/// setters use [guess]; the reader does not.
#[derive(Fields, Clone, Default, PartialEq)]
pub struct Rules {
	pub vtable: Vtable,
	/// 0x004, of the record's length, the bytes not read
	pub unread: u32,
	/// 0x008, town, city and metropolis
	pub city_level_names: [FixedString<32>; 3],
	/// 0x068, the parts needed of each kind: new int[spaceship_part_count]
	#[hash(custom)]
	pub spaceship_parts: Option<Vec<i32>>,
	/// 0x06c, a PRTO index, -1 from reset
	pub advanced_barbarian: i32,
	/// 0x070
	pub basic_barbarian: i32,
	/// 0x074
	pub barbarian_sea_unit: i32,
	/// 0x078
	pub cities_per_army: i32,
	/// 0x07c, in 100: the riot's chance in a city in disorder
	/// (`crate::city::city_disorder`)
	pub riot_chance: i32,
	/// 0x080
	pub draft_turn_penalty: i32,
	/// 0x084
	pub shield_cost_in_gold: i32,
	/// 0x088
	pub fortress_defence_bonus: i32,
	/// 0x08c
	pub citizens_per_happy_face: i32,
	/// 0x090 and 0x094. The original BIC has 50 and 2. Rules::load
	/// reads two separate words, so a short record can contain just one.
	/// No game rule uses them and Rules::init leaves both intact.
	pub legacy_after_happy_faces: [i32; 2],
	/// 0x098
	pub forest_shields: i32,
	/// 0x09c
	pub shield_value_in_gold: i32,
	/// 0x0a0
	pub citizen_value_in_shields: i32,
	/// 0x0a4, a DIFF index
	pub default_difficulty: i32,
	/// 0x0a8, a PRTO index
	pub battle_created_unit: i32,
	/// 0x0ac, a PRTO index
	pub build_army_unit: i32,
	/// 0x0b0
	pub building_defence_bonus: i32,
	/// 0x0b4
	pub citizen_defence_bonus: i32,
	/// 0x0b8, a GOOD index or -1
	pub default_money_resource: i32,
	/// 0x0bc
	pub air_intercept_chance: i32,
	/// 0x0c0
	pub stealth_intercept_chance: i32,
	/// 0x0c4, 0 to 100
	pub spaceship_part_count: i32,
	/// 0x0c8
	pub starting_treasury: i32,
	/// 0x0cc, 16 in the original BIC. Like the two words at 0x090,
	/// this survives a rules reset and is only passed through the file.
	pub legacy_after_treasury: i32,
	/// 0x0d0
	pub food_per_citizen: i32,
	/// 0x0d4
	pub river_defence_bonus: i32,
	/// 0x0d8, a rush's turns of unhappiness per citizen it takes
	pub hurry_turn_penalty: i32,
	/// 0x0dc, a PRTO index
	pub scout_unit: i32,
	/// 0x0e0, a PRTO index
	pub captured_unit: i32,
	/// 0x0e4
	pub road_movement_rate: i32,
	/// 0x0e8, a PRTO index
	pub start_unit_1: i32,
	/// 0x0ec, a PRTO index
	pub start_unit_2: i32,
	/// 0x0f0
	pub love_king_min_population: i32,
	/// 0x0f4
	pub city_level_defence_bonus: [i32; 3],
	/// 0x100, the metropolis's 1000 in conquests.biq
	pub city_level_max_size: [i32; 3],
	/// 0x10c
	pub fortification_defence_bonus: i32,
	/// 0x110, new char[culture_level_count * 64]
	#[hash(custom)]
	pub culture_level_names: Option<Vec<CultureLevelName>>,
	/// 0x114
	pub border_expansion_multiplier: i32,
	/// 0x118
	pub culture_level_count: i32,
	/// 0x11c
	pub border_factor: i32,
	/// 0x120
	pub future_tech_cost: i32,
	/// 0x124
	pub golden_age_turns: i32,
	/// 0x128
	pub max_research_turns: i32,
	/// 0x12c
	pub min_research_turns: i32,
	/// 0x130, a PRTO index
	pub flag_unit: i32,
	/// 0x134
	pub upgrade_cost: i32,
}

/// The spaceship's parts and the culture levels' names after the record's
/// other fields, as many as their counts.
impl Visit for Rules {
	fn visit(&self, h: &mut Hasher<'_>) {
		h.fields(self);
		h.array(
			"spaceship_parts",
			self.spaceship_parts.as_deref(),
			i64::from(self.spaceship_part_count),
		);
		h.array(
			"culture_level_names",
			self.culture_level_names.as_deref(),
			i64::from(self.culture_level_count),
		);
	}
}

impl Rules {
	pub const TAG: u32 = fourcc(b"RULE");

	/// The vtable's one slot (thiscall): (flags): bit 0 deletes the object.
	pub const SCALAR_DELETING_DESTRUCTOR: u32 = 0x0;
	/// The most spaceship parts the reader allocates for.
	pub const MAX_SPACESHIP_PART_COUNT: i32 = 100;

	/// The constructor: no arrays, then the reset.
	pub fn new() -> Self {
		let mut r = Self {
			vtable: vtable!(RULES_VTABLE),
			..Self::default()
		};
		r.reset();
		r
	}

	/// Reset the active rules without overwriting the three legacy words.
	pub fn reset(&mut self) {
		self.unread = 0;
		self.default_difficulty = 0;
		self.air_intercept_chance = clamp_int(0, 0, 100);
		self.stealth_intercept_chance = clamp_int(0, 0, 100);
		self.road_movement_rate = clamp_int(1, 1, 1000);
		self.advanced_barbarian = -1;
		self.basic_barbarian = -1;
		self.barbarian_sea_unit = -1;
		self.build_army_unit = -1;
		self.battle_created_unit = -1;
		self.scout_unit = -1;
		self.captured_unit = -1;
		self.start_unit_1 = -1;
		self.start_unit_2 = -1;
		self.flag_unit = -1;
		self.cities_per_army = clamp_int(1, 1, 1000);
		self.riot_chance = clamp_int(0, 0, 100);
		self.draft_turn_penalty = clamp_int(0, 0, 1000);
		self.citizens_per_happy_face = clamp_int(1, 1, 1000);
		self.hurry_turn_penalty = clamp_int(0, 0, 1000);
		self.love_king_min_population = clamp_int(0, 0, 1000);
		self.border_expansion_multiplier = clamp_int(1, 1, 1000000);
		self.culture_level_names = None;
		self.culture_level_count = 0;
		self.forest_shields = clamp_int(0, 0, 1000);
		self.starting_treasury = clamp_int(0, 0, 1000000);
		self.food_per_citizen = clamp_int(1, 1, 100);
		self.building_defence_bonus = clamp_int(0, 0, 1000);
		self.citizen_defence_bonus = clamp_int(0, 0, 1000);
		self.fortress_defence_bonus = clamp_int(0, 0, 1000);
		self.fortification_defence_bonus = clamp_int(0, 0, 1000);
		self.river_defence_bonus = clamp_int(0, 0, 1000);
		self.city_level_defence_bonus = [clamp_int(0, 0, 1000); 3];
		self.city_level_max_size = [clamp_int(0, 0, 1000); 3];
		for name in &mut self.city_level_names {
			name.assign_padded(b"");
		}
		self.default_money_resource = -1;
		self.shield_value_in_gold = clamp_int(1, 1, 1000);
		self.citizen_value_in_shields = 1;
		self.spaceship_parts = None;
		self.spaceship_part_count = clamp_int(0, 0, Self::MAX_SPACESHIP_PART_COUNT);
		let n = self.spaceship_part_count as u32;
		if n != 0 {
			self.spaceship_parts = new_block(n, 0);
		}
		self.upgrade_cost = 1;
		self.border_factor = 1;
		self.max_research_turns = 1;
		self.min_research_turns = 1;
		self.shield_cost_in_gold = clamp_int(1, 1, 1000);
		self.future_tech_cost = 0;
		self.golden_age_turns = 0;
	}

	/// The vtable's scalar deleting destructor(flags): the destructor, both
	/// arrays freed and their counts 0, the vtable the class's own. Bit 0
	/// deletes the object, which here is the scenario's field, not a block
	/// of its own.
	pub fn delete_with(&mut self) {
		self.vtable = vtable!(RULES_VTABLE);
		self.culture_level_names = None;
		self.culture_level_count = 0;
		self.spaceship_parts = None;
		self.spaceship_part_count = 0;
	}

	/// The RULE record's reader (reader.rs), which keeps what is left of the
	/// length in `unread`: the spaceship parts and the culture levels' names
	/// reallocated from their counts in the file (the parts' clamped to 0 to
	/// 100), the rest in groups in the file's order.
	pub fn read(&mut self, file: &mut CrtFile) {
		let mut reader = RecordReader::new(file, self.unread);
		reader.read_length();
		reader.field_of(&mut self.city_level_names);
		if reader.left() >= 4 {
			reader.field_of(&mut self.spaceship_part_count);
			self.spaceship_parts = None;
			self.spaceship_part_count = self
				.spaceship_part_count
				.clamp(0, Self::MAX_SPACESHIP_PART_COUNT);
			let n = self.spaceship_part_count as u32;
			if n != 0 {
				self.spaceship_parts = new_block(n, 0);
			}
		}
		if self.spaceship_part_count != 0
			&& let Some(parts) = self.spaceship_parts.as_mut()
		{
			reader.items(&mut parts[..]);
		}
		let _ = reader.field_of(&mut self.advanced_barbarian)
			&& reader.field_of(&mut self.basic_barbarian)
			&& reader.field_of(&mut self.barbarian_sea_unit)
			&& reader.field_of(&mut self.cities_per_army)
			&& reader.field_of(&mut self.riot_chance)
			&& reader.field_of(&mut self.draft_turn_penalty)
			&& reader.field_of(&mut self.shield_cost_in_gold)
			&& reader.field_of(&mut self.fortress_defence_bonus)
			&& reader.field_of(&mut self.citizens_per_happy_face)
			&& reader.field_of(&mut self.legacy_after_happy_faces[0])
			&& reader.field_of(&mut self.legacy_after_happy_faces[1])
			&& reader.field_of(&mut self.forest_shields)
			&& reader.field_of(&mut self.shield_value_in_gold)
			&& reader.field_of(&mut self.citizen_value_in_shields)
			&& reader.field_of(&mut self.default_difficulty)
			&& reader.field_of(&mut self.battle_created_unit)
			&& reader.field_of(&mut self.build_army_unit)
			&& reader.field_of(&mut self.building_defence_bonus)
			&& reader.field_of(&mut self.citizen_defence_bonus)
			&& reader.field_of(&mut self.default_money_resource)
			&& reader.field_of(&mut self.air_intercept_chance)
			&& reader.field_of(&mut self.stealth_intercept_chance)
			&& reader.field_of(&mut self.starting_treasury)
			&& reader.field_of(&mut self.legacy_after_treasury)
			&& reader.field_of(&mut self.food_per_citizen)
			&& reader.field_of(&mut self.river_defence_bonus)
			&& reader.field_of(&mut self.hurry_turn_penalty)
			&& reader.field_of(&mut self.scout_unit)
			&& reader.field_of(&mut self.captured_unit)
			&& reader.field_of(&mut self.road_movement_rate)
			&& reader.field_of(&mut self.start_unit_1)
			&& reader.field_of(&mut self.start_unit_2)
			&& reader.field_of(&mut self.love_king_min_population);
		let _ = reader.field_of(&mut self.city_level_defence_bonus)
			&& reader.field_of(&mut self.city_level_max_size);
		if reader.field_of(&mut self.fortification_defence_bonus) && reader.left() >= 4 {
			reader.field_of(&mut self.culture_level_count);
			let n = self.culture_level_count as u32;
			self.culture_level_names = None;
			if n != 0 {
				self.culture_level_names = new_block(n, CultureLevelName::default());
			}
		}
		if self.culture_level_count != 0
			&& let Some(names) = self.culture_level_names.as_mut()
		{
			reader.items(&mut names[..]);
		}
		let _ = reader.field_of(&mut self.border_expansion_multiplier)
			&& reader.field_of(&mut self.border_factor)
			&& reader.field_of(&mut self.future_tech_cost)
			&& reader.field_of(&mut self.golden_age_turns)
			&& reader.field_of(&mut self.max_research_turns)
			&& reader.field_of(&mut self.min_research_turns)
			&& reader.field_of(&mut self.flag_unit)
			&& reader.field_of(&mut self.upgrade_cost);
		self.unread = reader.left();
		reader.finish();
	}

	/// write(file): the RULE record (writer.rs), its fields in the reader's
	/// order, each array as one after its count where the record has both a
	/// count and the array. The counts are written as they are: the reader
	/// clamps the parts' to 0 to 100 and allocates for the names'.
	pub fn write(&self, file: &mut CrtFile) {
		let mut writer = RecordWriter::new(file);
		writer.one_field(&self.city_level_names);
		writer.one_field(&self.spaceship_part_count);
		if self.spaceship_part_count != 0
			&& let Some(parts) = &self.spaceship_parts
		{
			writer.items(parts);
		}
		writer.one_field(&self.advanced_barbarian);
		writer.one_field(&self.basic_barbarian);
		writer.one_field(&self.barbarian_sea_unit);
		writer.one_field(&self.cities_per_army);
		writer.one_field(&self.riot_chance);
		writer.one_field(&self.draft_turn_penalty);
		writer.one_field(&self.shield_cost_in_gold);
		writer.one_field(&self.fortress_defence_bonus);
		writer.one_field(&self.citizens_per_happy_face);
		writer.one_field(&self.legacy_after_happy_faces[0]);
		writer.one_field(&self.legacy_after_happy_faces[1]);
		writer.one_field(&self.forest_shields);
		writer.one_field(&self.shield_value_in_gold);
		writer.one_field(&self.citizen_value_in_shields);
		writer.one_field(&self.default_difficulty);
		writer.one_field(&self.battle_created_unit);
		writer.one_field(&self.build_army_unit);
		writer.one_field(&self.building_defence_bonus);
		writer.one_field(&self.citizen_defence_bonus);
		writer.one_field(&self.default_money_resource);
		writer.one_field(&self.air_intercept_chance);
		writer.one_field(&self.stealth_intercept_chance);
		writer.one_field(&self.starting_treasury);
		writer.one_field(&self.legacy_after_treasury);
		writer.one_field(&self.food_per_citizen);
		writer.one_field(&self.river_defence_bonus);
		writer.one_field(&self.hurry_turn_penalty);
		writer.one_field(&self.scout_unit);
		writer.one_field(&self.captured_unit);
		writer.one_field(&self.road_movement_rate);
		writer.one_field(&self.start_unit_1);
		writer.one_field(&self.start_unit_2);
		writer.one_field(&self.love_king_min_population);
		writer.one_field(&self.city_level_defence_bonus);
		writer.one_field(&self.city_level_max_size);
		writer.one_field(&self.fortification_defence_bonus);
		writer.one_field(&self.culture_level_count);
		if self.culture_level_count != 0
			&& let Some(names) = &self.culture_level_names
		{
			writer.items(names);
		}
		writer.one_field(&self.border_expansion_multiplier);
		writer.one_field(&self.border_factor);
		writer.one_field(&self.future_tech_cost);
		writer.one_field(&self.golden_age_turns);
		writer.one_field(&self.max_research_turns);
		writer.one_field(&self.min_research_turns);
		writer.one_field(&self.flag_unit);
		writer.one_field(&self.upgrade_cost);
		writer.finish();
	}

	/// The culture level of a total of culture points: the first level i
	/// whose border_expansion_multiplier << i is not below it, else the last
	/// (culture_level_count - 1, 0 for none).
	pub fn culture_level(&self, points: i32) -> i32 {
		let count = self.culture_level_count;
		for i in 0..count {
			let bound = (1u32 << (i as u32 & 31)) * self.border_expansion_multiplier as u32;
			if points <= bound as i32 {
				return i;
			}
		}
		if count == 0 { 0 } else { count - 1 }
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn culture_levels() {
		let mut r = Rules::new();
		assert_eq!(r.vtable, vtable!(RULES_VTABLE));
		assert_eq!(r.culture_level(5), 0);
		r.culture_level_count = 3;
		r.border_expansion_multiplier = 10;
		assert_eq!(r.culture_level(10), 0);
		assert_eq!(r.culture_level(11), 1);
		assert_eq!(r.culture_level(40), 2);
		assert_eq!(r.culture_level(41), 2);
	}

	#[test]
	fn playable_civilizations() {
		let mut g = ScenarioGameInfo::new();
		assert!(g.is_playable(3) && !g.has_alliances());
		assert_eq!(g.scenario_name.view(), b"Unknown");
		g.set_playable_civ_count(2);
		assert_eq!(g.playable_civ_count, 2);
		g.playable_civs = Some(vec![4, 6]);
		g.civ_alliances = Some(vec![0, 2]);
		assert!(g.is_playable(6) && !g.is_playable(3));
		assert_eq!((g.civ_alliance(6), g.civ_alliance(3)), (2, 0));
		assert!(g.has_alliances());
	}
}
