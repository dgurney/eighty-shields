//! The scenario's GAME and RULE sections: one record each, which the loader
//! reads into two objects of the scenario rather than into an array. GAME
//! is the scenario's setup and victory conditions, RULE the general rules.

use civ3_base::crt::CrtFile;
use civ3_base::hash::{Hasher, Visit};
use civ3_base::{Fields, FixedString, Vtable, fourcc, string, vtable};

use crate::biq::reader::RecordReader;
use crate::biq::records::new_block;
use crate::biq::version::Version;
use crate::biq::writer::RecordWriter;
use crate::game::clamp_int;

string!(str_black_death = b"Black Death");
string!(str_unknown = b"Unknown");

/// The GAME object's timescale, as reset sets it: the turns of each of its
/// seven parts, and the years (base time units) of each turn in them.
const timescale_turns: [i32; 7] = [25, 25, 40, 50, 100, 100, 100];
const timescale_units: [i32; 7] = [50, 40, 25, 20, 10, 5, 2];

/// The entry `i` of one of the playable civilizations' arrays, where the
/// array has it.
fn entry(array: &Option<Vec<i32>>, i: i32) -> Option<i32> {
	array.as_ref()?.get(i as u32 as usize).copied()
}

/// The GAME section's object, the scenario's at 0xbc8: no vtable. Its
/// fields are as in the file but for search_path, which the resolver fills,
/// and the order: the reader reads gold_for_capture, the flags at 0x1a70 to
/// 0x1a72, unknown_1b90 and eruption_period late, and a format before 11.19
/// stops after search_folders. The playable civilizations' two arrays are
/// the count's, through set_playable_civ_count.
#[derive(Fields, Clone, Default, PartialEq)]
pub struct GameSetup {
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
	pub unknown_1a72: u8,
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
	/// 0x1b90, -1 from reset
	pub unknown_1b90: i32,
	/// 0x1b94
	pub unknown_1b94: i32,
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
impl Visit for GameSetup {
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

impl GameSetup {
	pub const tag: u32 = fourcc(b"GAME");

	/// The bit of `rules` that the loader sets for a scenario before 12.08
	/// [what it enables: not known].
	pub const added_in_12_08: u32 = 0x40000;

	/// The constructor: no arrays, not in fantasy mode, then the reset.
	pub fn new() -> Self {
		let mut g = Self::default();
		g.playable_civs = None;
		g.civ_alliances = None;
		g.fantasy_mode = 0;
		g.reset();
		g
	}

	/// set_playable_civ_count(n): both arrays freed, and n of each
	/// allocated, the civilizations -1 and the alliances 0. Returns what the
	/// original leaves: n for a positive n, else 0. The destructor is the
	/// count's 0.
	pub fn set_playable_civ_count(&mut self, count: u32) -> u32 {
		self.playable_civs = None;
		self.civ_alliances = None;
		self.playable_civ_count = count as i32;
		if count == 0 {
			return 0;
		}
		self.playable_civs = new_block(count, -1);
		self.civ_alliances = new_block(self.playable_civ_count as u32, 0);
		if self.playable_civ_count > 0 {
			count
		} else {
			0
		}
	}

	/// reset(): the defaults of a new scenario, as the editor's [guess]:
	/// every civilization's alliances and arrays gone, the standard timescale
	/// from 4000 BC, the victory points, no folders, alliances or plague but
	/// its name, and the multiplayer times. Leaves fantasy_mode and
	/// search_path. Returns nothing (0). It calls the clamp once for equal
	/// values and copies "Unknown" a byte at a time; the clamps of constants
	/// to the fields' ranges are the editor's setters' [guess], so the
	/// results are constants.
	pub fn reset(&mut self) -> u32 {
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
		for k in 0..7 {
			self.turns_per_timescale_part[k] = clamp_int(timescale_turns[k], 0, 1000);
		}
		for k in 0..7 {
			self.time_units_per_turn[k] = clamp_int(timescale_units[k], 0, 1000);
		}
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
		self.unknown_1a72 = 0;
		self.gold_for_capture = 0;
		self.search_folders.assign_padded(b"");
		for name in &mut self.alliance_names {
			name.chars.fill(0);
		}
		for wars in &mut self.alliance_wars {
			wars.fill(0);
		}
		self.map_visible = 0;
		self.respawn_flag_units = 1;
		self.capture_any_flag = 0;
		self.alliance_victory_type = 0;
		self.permit_plagues = 0;
		self.plague_earliest_start = 0;
		self.plague_variation = 0;
		self.plague_duration = 0;
		self.plague_strength = 0;
		self.plague_name.assign_n(str_black_death.get(), 0x103);
		self.plague_grace_period = 1;
		self.plague_max_occurrences = 1;
		self.unknown_1b90 = -1;
		self.unknown_1b94 = 0;
		// An inlined strcpy: the string and its NUL, and nothing after them.
		self.scenario_name.assign(str_unknown.get());
		self.retain_culture = 0;
		self.eruption_period = 5000;
		self.mp_base_time = 24;
		self.mp_city_time = 3;
		self.mp_unit_time = 1;
		0
	}

	/// The GAME record's reader (reader.rs), given the version as a float:
	/// the playable civilizations reallocated by the setter from the count
	/// in the file, the timescale and the folders, then for a version above
	/// 11.19 the rest of Conquests' fields, mostly alone, in the file's
	/// order, else one dword for map_visible. unknown_1a72 is cleared where
	/// the record ends before it, eruption_period 5000 where it or
	/// unknown_1b90 is missing. What is left of the length is kept in the
	/// file's argument slot, which the length is read into. Returns fseek's
	/// result.
	pub fn read(&mut self, file: &mut CrtFile, version_bits: u32) -> i32 {
		let mut visible = version_bits;
		let mut r = RecordReader::new(file, 0);
		r.read_length();
		if r.field_of(&mut self.use_default_rules)
			&& r.field_of(&mut self.default_victory_conditions)
			&& r.left() >= 4
		{
			r.field_of(&mut self.playable_civ_count);
			self.set_playable_civ_count(self.playable_civ_count as u32);
		}
		if self.playable_civ_count != 0 {
			if let Some(civs) = self.playable_civs.as_mut() {
				r.items(&mut civs[..]);
			}
		}
		let _ = r.field_of(&mut self.rules)
			&& r.field_of(&mut self.place_captured_units)
			&& r.field_of(&mut self.auto_place_kings)
			&& r.field_of(&mut self.auto_place_victory_locations)
			&& r.field_of(&mut self.debug_mode)
			&& r.field_of(&mut self.use_time_limit)
			&& r.field_of(&mut self.base_time_unit)
			&& r.field_of(&mut self.start_month)
			&& r.field_of(&mut self.start_week)
			&& r.field_of(&mut self.start_year)
			&& r.field_of(&mut self.minute_time_limit)
			&& r.field_of(&mut self.turn_limit);
		let _ = r.field_of(&mut self.turns_per_timescale_part)
			&& r.field_of(&mut self.time_units_per_turn);
		r.field_of(&mut self.search_folders);
		// The newer format for a greater version, and for a NaN too.
		if Version::from_float(f32::from_bits(version_bits)).at_most(11.19) {
			if r.left() >= 4 {
				r.field_of(&mut visible);
				self.map_visible = u8::from(visible != 0);
			}
			self.unknown_1a72 = 0;
			self.eruption_period = 5000;
			return r.finish() as i32;
		}
		if self.playable_civ_count != 0 {
			if let Some(alliances) = self.civ_alliances.as_mut() {
				r.items(&mut alliances[..]);
			}
		}
		let _ = r.field_of(&mut self.victory_point_limit)
			&& r.field_of(&mut self.city_elimination_count)
			&& r.field_of(&mut self.one_city_culture_win_limit)
			&& r.field_of(&mut self.all_cities_culture_win_limit)
			&& r.field_of(&mut self.domination_terrain_percent)
			&& r.field_of(&mut self.domination_population_percent)
			&& r.field_of(&mut self.wonder_vp)
			&& r.field_of(&mut self.defeating_unit_vp)
			&& r.field_of(&mut self.advancement_vp)
			&& r.field_of(&mut self.city_conquest_vp)
			&& r.field_of(&mut self.victory_location_vp)
			&& r.field_of(&mut self.capture_special_unit_vp)
			&& r.field_of(&mut self.fantasy_mode);
		if !r.field_of(&mut self.unknown_1a72) {
			self.unknown_1a72 = 0;
		}
		r.field_of(&mut self.alliance_names);
		r.field_of(&mut self.alliance_wars);
		r.field_of(&mut self.alliance_victory_type);
		r.field_of(&mut self.plague_name);
		r.field_of(&mut self.permit_plagues);
		let _ = r.field_of(&mut self.plague_earliest_start)
			&& r.field_of(&mut self.plague_variation)
			&& r.field_of(&mut self.plague_duration)
			&& r.field_of(&mut self.plague_strength)
			&& r.field_of(&mut self.plague_grace_period)
			&& r.field_of(&mut self.plague_max_occurrences)
			&& r.field_of(&mut self.unknown_1b94);
		r.field_of(&mut self.scenario_name);
		r.field_of(&mut self.respawn_flag_units);
		r.field_of(&mut self.capture_any_flag);
		r.field_of(&mut self.gold_for_capture);
		let _ = r.field_of(&mut self.map_visible) && r.field_of(&mut self.retain_culture);
		if !(r.field_of(&mut self.unknown_1b90) && r.field_of(&mut self.eruption_period)) {
			self.eruption_period = 5000;
		}
		let _ = r.field_of(&mut self.mp_base_time)
			&& r.field_of(&mut self.mp_city_time)
			&& r.field_of(&mut self.mp_unit_time);
		r.finish() as i32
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
		for i in 0..n {
			if entry(&self.playable_civs, i) == Some(civ) {
				return entry(&self.civ_alliances, i).unwrap_or(0);
			}
		}
		0
	}

	/// Whether any playable civilization is in an alliance (an entry of
	/// civ_alliances not 0).
	pub fn has_alliances(&self) -> bool {
		(0..self.playable_civ_count).any(|i| entry(&self.civ_alliances, i).is_some_and(|a| a != 0))
	}

	/// Whether a civilization (a RACE record's index) may be played: one of
	/// the playable civilizations, or any where the list is empty.
	pub fn is_playable(&self, civ: i32) -> bool {
		let n = self.playable_civ_count;
		if n == 0 {
			return true;
		}
		(0..n).any(|i| entry(&self.playable_civs, i) == Some(civ))
	}

	/// write(file): the GAME record (writer.rs), always of the newer format:
	/// the reader's fields in its order, those it reads out of order where it
	/// reads them, and map_visible as its byte rather than the older format's
	/// dword. Each array goes as one after the count where the object has
	/// both a count that is not 0 and the array, whatever the count. The
	/// strings and the alliances' names go whole, past their NULs, as the
	/// object holds them. Returns fseek's result.
	pub fn write(&mut self, file: &mut CrtFile) -> i32 {
		let mut w = RecordWriter::new(file);
		w.one_field(&self.use_default_rules);
		w.one_field(&self.default_victory_conditions);
		w.one_field(&self.playable_civ_count);
		if self.playable_civ_count != 0 {
			if let Some(civs) = &self.playable_civs {
				w.items(&civs[..]);
			}
		}
		w.one_field(&self.rules);
		w.one_field(&self.place_captured_units);
		w.one_field(&self.auto_place_kings);
		w.one_field(&self.auto_place_victory_locations);
		w.one_field(&self.debug_mode);
		w.one_field(&self.use_time_limit);
		w.one_field(&self.base_time_unit);
		w.one_field(&self.start_month);
		w.one_field(&self.start_week);
		w.one_field(&self.start_year);
		w.one_field(&self.minute_time_limit);
		w.one_field(&self.turn_limit);
		w.one_field(&self.turns_per_timescale_part);
		w.one_field(&self.time_units_per_turn);
		w.one_field(&self.search_folders);
		if self.playable_civ_count != 0 {
			if let Some(alliances) = &self.civ_alliances {
				w.items(&alliances[..]);
			}
		}
		w.one_field(&self.victory_point_limit);
		w.one_field(&self.city_elimination_count);
		w.one_field(&self.one_city_culture_win_limit);
		w.one_field(&self.all_cities_culture_win_limit);
		w.one_field(&self.domination_terrain_percent);
		w.one_field(&self.domination_population_percent);
		w.one_field(&self.wonder_vp);
		w.one_field(&self.defeating_unit_vp);
		w.one_field(&self.advancement_vp);
		w.one_field(&self.city_conquest_vp);
		w.one_field(&self.victory_location_vp);
		w.one_field(&self.capture_special_unit_vp);
		w.one_field(&self.fantasy_mode);
		w.one_field(&self.unknown_1a72);
		w.one_field(&self.alliance_names);
		w.one_field(&self.alliance_wars);
		w.one_field(&self.alliance_victory_type);
		w.one_field(&self.plague_name);
		w.one_field(&self.permit_plagues);
		w.one_field(&self.plague_earliest_start);
		w.one_field(&self.plague_variation);
		w.one_field(&self.plague_duration);
		w.one_field(&self.plague_strength);
		w.one_field(&self.plague_grace_period);
		w.one_field(&self.plague_max_occurrences);
		w.one_field(&self.unknown_1b94);
		w.one_field(&self.scenario_name);
		w.one_field(&self.respawn_flag_units);
		w.one_field(&self.capture_any_flag);
		w.one_field(&self.gold_for_capture);
		w.one_field(&self.map_visible);
		w.one_field(&self.retain_culture);
		w.one_field(&self.unknown_1b90);
		w.one_field(&self.eruption_period);
		w.one_field(&self.mp_base_time);
		w.one_field(&self.mp_city_time);
		w.one_field(&self.mp_unit_time);
		w.finish()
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
	/// 0x090, nothing resets it
	pub unknown_90: i32,
	/// 0x094, nothing resets it
	pub unknown_94: i32,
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
	/// 0x0cc, nothing resets it
	pub unknown_cc: i32,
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
	pub const tag: u32 = fourcc(b"RULE");

	/// The vtable's one slot (thiscall): (flags): bit 0 deletes the object.
	pub const scalar_deleting_destructor: u32 = 0x0;
	/// The most spaceship parts the reader allocates for.
	pub const max_spaceship_part_count: i32 = 100;

	/// The constructor: no arrays, then the reset.
	pub fn new() -> Self {
		let mut r = Self::default();
		r.vtable = vtable!(rules_vtable);
		r.spaceship_parts = None;
		r.culture_level_names = None;
		r.reset();
		r
	}

	/// reset(): the defaults of the rules, nothing allocated. Leaves
	/// unknown_90, unknown_94 and unknown_cc. Returns shield_cost_in_gold,
	/// the last clamp's.
	pub fn reset(&mut self) -> u32 {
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
		for k in 0..3 {
			self.city_level_defence_bonus[k] = clamp_int(0, 0, 1000);
			self.city_level_max_size[k] = clamp_int(0, 0, 1000);
			self.city_level_names[k].assign_padded(b"");
		}
		self.default_money_resource = -1;
		self.shield_value_in_gold = clamp_int(1, 1, 1000);
		self.citizen_value_in_shields = 1;
		self.spaceship_parts = None;
		self.spaceship_part_count = clamp_int(0, 0, Self::max_spaceship_part_count);
		let n = self.spaceship_part_count as u32;
		if n != 0 {
			self.spaceship_parts = new_block(n, 0);
		}
		let cost = clamp_int(1, 1, 1000);
		self.upgrade_cost = 1;
		self.border_factor = 1;
		self.max_research_turns = 1;
		self.min_research_turns = 1;
		self.shield_cost_in_gold = cost;
		self.future_tech_cost = 0;
		self.golden_age_turns = 0;
		cost as u32
	}

	/// The vtable's scalar deleting destructor(flags): the destructor, both
	/// arrays freed and their counts 0, the vtable the class's own. Bit 0
	/// deletes the object, which here is the scenario's field, not a block
	/// of its own.
	pub fn delete_with(&mut self, flags: u32) {
		self.vtable = vtable!(rules_vtable);
		self.culture_level_names = None;
		self.culture_level_count = 0;
		self.spaceship_parts = None;
		self.spaceship_part_count = 0;
	}

	/// The RULE record's reader (reader.rs), which keeps what is left of the
	/// length in `unread`: the spaceship parts and the culture levels' names
	/// reallocated from their counts in the file (the parts' clamped to 0 to
	/// 100), the rest in groups in the file's order. Returns fseek's result.
	pub fn read(&mut self, file: &mut CrtFile) -> i32 {
		let mut r = RecordReader::new(file, self.unread);
		r.read_length();
		r.field_of(&mut self.city_level_names);
		if r.left() >= 4 {
			r.field_of(&mut self.spaceship_part_count);
			let n = self.spaceship_part_count;
			self.spaceship_parts = None;
			let most = Self::max_spaceship_part_count;
			self.spaceship_part_count = if n < 0 {
				0
			} else if n > most {
				most
			} else {
				n
			};
			let m = self.spaceship_part_count as u32;
			if m != 0 {
				self.spaceship_parts = new_block(m, 0);
			}
		}
		if self.spaceship_part_count != 0 {
			if let Some(parts) = self.spaceship_parts.as_mut() {
				r.items(&mut parts[..]);
			}
		}
		let _ = r.field_of(&mut self.advanced_barbarian)
			&& r.field_of(&mut self.basic_barbarian)
			&& r.field_of(&mut self.barbarian_sea_unit)
			&& r.field_of(&mut self.cities_per_army)
			&& r.field_of(&mut self.riot_chance)
			&& r.field_of(&mut self.draft_turn_penalty)
			&& r.field_of(&mut self.shield_cost_in_gold)
			&& r.field_of(&mut self.fortress_defence_bonus)
			&& r.field_of(&mut self.citizens_per_happy_face)
			&& r.field_of(&mut self.unknown_90)
			&& r.field_of(&mut self.unknown_94)
			&& r.field_of(&mut self.forest_shields)
			&& r.field_of(&mut self.shield_value_in_gold)
			&& r.field_of(&mut self.citizen_value_in_shields)
			&& r.field_of(&mut self.default_difficulty)
			&& r.field_of(&mut self.battle_created_unit)
			&& r.field_of(&mut self.build_army_unit)
			&& r.field_of(&mut self.building_defence_bonus)
			&& r.field_of(&mut self.citizen_defence_bonus)
			&& r.field_of(&mut self.default_money_resource)
			&& r.field_of(&mut self.air_intercept_chance)
			&& r.field_of(&mut self.stealth_intercept_chance)
			&& r.field_of(&mut self.starting_treasury)
			&& r.field_of(&mut self.unknown_cc)
			&& r.field_of(&mut self.food_per_citizen)
			&& r.field_of(&mut self.river_defence_bonus)
			&& r.field_of(&mut self.hurry_turn_penalty)
			&& r.field_of(&mut self.scout_unit)
			&& r.field_of(&mut self.captured_unit)
			&& r.field_of(&mut self.road_movement_rate)
			&& r.field_of(&mut self.start_unit_1)
			&& r.field_of(&mut self.start_unit_2)
			&& r.field_of(&mut self.love_king_min_population);
		let _ = r.field_of(&mut self.city_level_defence_bonus)
			&& r.field_of(&mut self.city_level_max_size);
		if r.field_of(&mut self.fortification_defence_bonus) && r.left() >= 4 {
			r.field_of(&mut self.culture_level_count);
			let n = self.culture_level_count as u32;
			self.culture_level_names = None;
			self.culture_level_count = n as i32;
			if n != 0 {
				self.culture_level_names = new_block(n, CultureLevelName::default());
			}
		}
		if self.culture_level_count != 0 {
			if let Some(names) = self.culture_level_names.as_mut() {
				r.items(&mut names[..]);
			}
		}
		let _ = r.field_of(&mut self.border_expansion_multiplier)
			&& r.field_of(&mut self.border_factor)
			&& r.field_of(&mut self.future_tech_cost)
			&& r.field_of(&mut self.golden_age_turns)
			&& r.field_of(&mut self.max_research_turns)
			&& r.field_of(&mut self.min_research_turns)
			&& r.field_of(&mut self.flag_unit)
			&& r.field_of(&mut self.upgrade_cost);
		self.unread = r.left();
		r.finish() as i32
	}

	/// write(file): the RULE record (writer.rs), its fields in the reader's
	/// order, each array as one after its count where the record has both a
	/// count and the array. The counts are written as they are: the reader
	/// clamps the parts' to 0 to 100 and allocates for the names'. Returns
	/// fseek's result.
	pub fn write(&mut self, file: &mut CrtFile) -> i32 {
		let mut w = RecordWriter::new(file);
		w.one_field(&self.city_level_names);
		w.one_field(&self.spaceship_part_count);
		if self.spaceship_part_count != 0 {
			if let Some(parts) = &self.spaceship_parts {
				w.items(&parts[..]);
			}
		}
		w.one_field(&self.advanced_barbarian);
		w.one_field(&self.basic_barbarian);
		w.one_field(&self.barbarian_sea_unit);
		w.one_field(&self.cities_per_army);
		w.one_field(&self.riot_chance);
		w.one_field(&self.draft_turn_penalty);
		w.one_field(&self.shield_cost_in_gold);
		w.one_field(&self.fortress_defence_bonus);
		w.one_field(&self.citizens_per_happy_face);
		w.one_field(&self.unknown_90);
		w.one_field(&self.unknown_94);
		w.one_field(&self.forest_shields);
		w.one_field(&self.shield_value_in_gold);
		w.one_field(&self.citizen_value_in_shields);
		w.one_field(&self.default_difficulty);
		w.one_field(&self.battle_created_unit);
		w.one_field(&self.build_army_unit);
		w.one_field(&self.building_defence_bonus);
		w.one_field(&self.citizen_defence_bonus);
		w.one_field(&self.default_money_resource);
		w.one_field(&self.air_intercept_chance);
		w.one_field(&self.stealth_intercept_chance);
		w.one_field(&self.starting_treasury);
		w.one_field(&self.unknown_cc);
		w.one_field(&self.food_per_citizen);
		w.one_field(&self.river_defence_bonus);
		w.one_field(&self.hurry_turn_penalty);
		w.one_field(&self.scout_unit);
		w.one_field(&self.captured_unit);
		w.one_field(&self.road_movement_rate);
		w.one_field(&self.start_unit_1);
		w.one_field(&self.start_unit_2);
		w.one_field(&self.love_king_min_population);
		w.one_field(&self.city_level_defence_bonus);
		w.one_field(&self.city_level_max_size);
		w.one_field(&self.fortification_defence_bonus);
		w.one_field(&self.culture_level_count);
		if self.culture_level_count != 0 {
			if let Some(names) = &self.culture_level_names {
				w.items(&names[..]);
			}
		}
		w.one_field(&self.border_expansion_multiplier);
		w.one_field(&self.border_factor);
		w.one_field(&self.future_tech_cost);
		w.one_field(&self.golden_age_turns);
		w.one_field(&self.max_research_turns);
		w.one_field(&self.min_research_turns);
		w.one_field(&self.flag_unit);
		w.one_field(&self.upgrade_cost);
		w.finish()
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
	fn layout() {
		crate::engine::check_layout::<GameSetup>(
			0x3100,
			&[
				("use_default_rules", 0x0000),
				("default_victory_conditions", 0x0004),
				("playable_civs", 0x0008),
				("civ_alliances", 0x000c),
				("playable_civ_count", 0x0010),
				("rules", 0x0014),
				("place_captured_units", 0x0018),
				("auto_place_kings", 0x001c),
				("auto_place_victory_locations", 0x0020),
				("debug_mode", 0x0024),
				("use_time_limit", 0x0028),
				("base_time_unit", 0x002c),
				("start_month", 0x0030),
				("start_week", 0x0034),
				("start_year", 0x0038),
				("minute_time_limit", 0x003c),
				("turn_limit", 0x0040),
				("turns_per_timescale_part", 0x0044),
				("time_units_per_turn", 0x0060),
				("victory_point_limit", 0x007c),
				("city_elimination_count", 0x0080),
				("one_city_culture_win_limit", 0x0084),
				("all_cities_culture_win_limit", 0x0088),
				("domination_terrain_percent", 0x008c),
				("domination_population_percent", 0x0090),
				("wonder_vp", 0x0094),
				("defeating_unit_vp", 0x0098),
				("advancement_vp", 0x009c),
				("city_conquest_vp", 0x00a0),
				("victory_location_vp", 0x00a4),
				("capture_special_unit_vp", 0x00a8),
				("gold_for_capture", 0x00ac),
				("fantasy_mode", 0x00b0),
				("search_folders", 0x00b4),
				("alliance_names", 0x1504),
				("alliance_wars", 0x1a04),
				("alliance_victory_type", 0x1a68),
				("respawn_flag_units", 0x1a6c),
				("capture_any_flag", 0x1a70),
				("map_visible", 0x1a71),
				("unknown_1a72", 0x1a72),
				("plague_name", 0x1a73),
				("permit_plagues", 0x1b77),
				("plague_earliest_start", 0x1b78),
				("plague_variation", 0x1b7c),
				("plague_duration", 0x1b80),
				("plague_strength", 0x1b84),
				("plague_grace_period", 0x1b88),
				("plague_max_occurrences", 0x1b8c),
				("unknown_1b90", 0x1b90),
				("unknown_1b94", 0x1b94),
				("scenario_name", 0x1b98),
				("retain_culture", 0x1c9c),
				("eruption_period", 0x1ca0),
				("search_path", 0x1ca4),
				("mp_base_time", 0x30f4),
				("mp_city_time", 0x30f8),
				("mp_unit_time", 0x30fc),
			],
		);
		crate::engine::check_layout::<CultureLevelName>(0x40, &[("text", 0)]);
		crate::engine::check_layout::<Rules>(
			0x138,
			&[
				("vtable", 0x0),
				("unread", 0x004),
				("city_level_names", 0x008),
				("spaceship_parts", 0x068),
				("advanced_barbarian", 0x06c),
				("basic_barbarian", 0x070),
				("barbarian_sea_unit", 0x074),
				("cities_per_army", 0x078),
				("riot_chance", 0x07c),
				("draft_turn_penalty", 0x080),
				("shield_cost_in_gold", 0x084),
				("fortress_defence_bonus", 0x088),
				("citizens_per_happy_face", 0x08c),
				("unknown_90", 0x090),
				("unknown_94", 0x094),
				("forest_shields", 0x098),
				("shield_value_in_gold", 0x09c),
				("citizen_value_in_shields", 0x0a0),
				("default_difficulty", 0x0a4),
				("battle_created_unit", 0x0a8),
				("build_army_unit", 0x0ac),
				("building_defence_bonus", 0x0b0),
				("citizen_defence_bonus", 0x0b4),
				("default_money_resource", 0x0b8),
				("air_intercept_chance", 0x0bc),
				("stealth_intercept_chance", 0x0c0),
				("spaceship_part_count", 0x0c4),
				("starting_treasury", 0x0c8),
				("unknown_cc", 0x0cc),
				("food_per_citizen", 0x0d0),
				("river_defence_bonus", 0x0d4),
				("hurry_turn_penalty", 0x0d8),
				("scout_unit", 0x0dc),
				("captured_unit", 0x0e0),
				("road_movement_rate", 0x0e4),
				("start_unit_1", 0x0e8),
				("start_unit_2", 0x0ec),
				("love_king_min_population", 0x0f0),
				("city_level_defence_bonus", 0x0f4),
				("city_level_max_size", 0x100),
				("fortification_defence_bonus", 0x10c),
				("culture_level_names", 0x110),
				("border_expansion_multiplier", 0x114),
				("culture_level_count", 0x118),
				("border_factor", 0x11c),
				("future_tech_cost", 0x120),
				("golden_age_turns", 0x124),
				("max_research_turns", 0x128),
				("min_research_turns", 0x12c),
				("flag_unit", 0x130),
				("upgrade_cost", 0x134),
			],
		);
	}

	#[test]
	fn culture_levels() {
		let mut r = Rules::new();
		assert_eq!(r.vtable, vtable!(rules_vtable));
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
		let mut g = GameSetup::new();
		assert!(g.is_playable(3) && !g.has_alliances());
		assert_eq!(g.scenario_name.view(), b"Unknown");
		assert_eq!(g.set_playable_civ_count(2), 2);
		g.playable_civs = Some(vec![4, 6]);
		g.civ_alliances = Some(vec![0, 2]);
		assert!(g.is_playable(6) && !g.is_playable(3));
		assert_eq!((g.civ_alliance(6), g.civ_alliance(3)), (2, 0));
		assert!(g.has_alliances());
	}
}
