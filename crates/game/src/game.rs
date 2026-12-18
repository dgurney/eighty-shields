//! The game object, the state of the game in progress that is not the
//! map's, the players' or the units' and cities'. A static object; its
//! record, GAME, is the second of a saved game. Also its dates and
//! plague, the new-game setup, and the game's queries, integer clamp and
//! generator.

use civ3_base::hash::{Fields as _, Hasher, Overrides, Visit};
use civ3_base::layout::SavedRange;
use civ3_base::x86::{divide_error, ftol};
use civ3_base::{Fields, FixedString, saved};

use crate::city::CityRef;
use crate::engine::dataio::{BlockBound, BlockOwner, DataIOBase};
use crate::net::multiplayer::{is_multiplayer, is_single_player};
use crate::player::Leader;
use crate::random::Civ3Random;
use crate::state::{Array, Cx, GameState, WalkCounts};

/// How one date compares with another (GameDate::compare_founding).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Order {
	Earlier,
	Same,
	Later,
}

/// A date the game keeps, as the key of its DATE record's `DataIO` slots:
/// the game's, its plague's two, and a city's founding.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum DateAt {
	Game,
	PlagueStart,
	PlagueChecked,
	Founded(CityRef),
}

/// The DATE record stores bytes 0x1c through 0x6f of the original FDateTime.
#[derive(Clone, Default, Fields)]
pub struct GameDate {
	/// 0x00, "DATE"
	#[hash(custom)]
	pub io: DataIOBase,
	/// 0x1c, its text, which its format (say_date) writes and reads as a
	/// string; empty from its construction, whose bytes past the NUL are the
	/// heap's, which the hash leaves out.
	#[save(at = 0x1c)]
	#[hash(skip)]
	pub text: FixedString<0x40>,
	/// 0x5c, the scenario's base time unit
	#[save(at = 0x5c)]
	pub unit: i32,
	/// 0x60
	#[save(at = 0x60)]
	pub month: i32,
	/// 0x64
	#[save(at = 0x64)]
	pub week: i32,
	/// 0x68, -4000 for 4000 BC: the set-up's (0x005ee9b6), which a city's
	/// CTPG takes
	#[save(at = 0x68)]
	pub year: i32,
	/// 0x6c, set to 1 on setup. The old 0x50-byte DATE record ends before
	/// this word, so reading one can leave uninitialized bytes here.
	#[save(at = 0x6c)]
	#[hash(skip)]
	pub date_marker: i32,
}

impl GameDate {
	// Corruption compares founding dates in the scenario's time unit.
	pub const YEARS: i32 = 0;
	pub const MONTHS: i32 = 1;
	pub const WEEKS: i32 = 2;

	/// The vtable's (game_date_vtable) slot after DataIO's: the read of the
	/// record of the GAME's record version 1 (0x005df7a0), which copies the
	/// 0x50 bytes from 0x1c to 0x6b whatever the record's size.
	pub const READ_VERSION_1: u32 = 0x14;

	/// How a city's founding date compares with another's, as the original's
	/// comparisons of them go (corruption's distance to the capital, the
	/// claims of territory): by this date's unit, then the year (0 counting
	/// as 1), month or week as that unit has them. For weeks the original
	/// tests the years for equality where it means less, so a date of the
	/// same year is earlier there, and any unit but the three is later.
	pub fn compare_founding(&self, b: &GameDate) -> Order {
		let year = |date: &GameDate| if date.year != 0 { date.year } else { 1 };
		let next = |v: i32| (v as u32).wrapping_add(1) as i32;
		let same_year = year(self) == year(b);
		match self.unit {
			GameDate::YEARS => {
				if year(self) < year(b) {
					return Order::Earlier;
				}
				if same_year { Order::Same } else { Order::Later }
			}
			GameDate::MONTHS => {
				if year(self) < year(b) || (same_year && next(self.month) < next(b.month)) {
					return Order::Earlier;
				}
				if same_year && next(self.month) == next(b.month) {
					Order::Same
				} else {
					Order::Later
				}
			}
			GameDate::WEEKS => {
				if same_year {
					Order::Earlier
				} else {
					Order::Later
				}
			}
			_ => Order::Later,
		}
	}
}

/// A date's record's block: all of its fields after the DataIO.
pub const DATE_BLOCK: SavedRange = saved!(GameDate, "text", "date_marker");

/// Its fields, its base as every record's but where it is the game's own
/// date (`visit_own`).
impl Visit for GameDate {
	fn visit(&self, h: &mut Hasher<'_>) {
		h.field("io", &self.io);
		h.fields(self);
	}
}

impl GameDate {
	/// The walk of the game's date: the climate copies a frame's date's
	/// block into it, so only its own block, from `own_first` (its text),
	/// can still name fields when the walk reads it.
	pub fn visit_own(&self, h: &mut Hasher<'_>, own_first: BlockBound) {
		h.group("io", |h| self.io.visit_own_block(h, own_first));
		h.fields(self);
	}
}

/// The game's plague of the GAME record (PLGI, `CPlagueInfo`), with
/// two dates: records of 0x1c to 0x1f and of 0x20 to 0x27.
#[derive(Clone, Default, Fields)]
pub struct PlagueInfo {
	/// 0x000, "PLGI"
	pub io: DataIOBase,
	/// 0x01c
	#[save(at = 0x1c)]
	pub record_version: i32,
	/// 0x020, 0 from the constructor: the plagues that have ended
	#[save(at = 0x20)]
	pub occurrences: i32,
	/// 0x024, saved with the occurrence count but unused by the plague rules.
	#[save(at = 0x24)]
	pub reserved: i32,
	/// 0x028, the date the plague came
	pub start: GameDate,
	/// 0x098, the date of the last turn that looked for it
	pub checked: GameDate,
}

/// The game object (its GAME record), as the key of its `DataIO` slots.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct TheGame;
/// The game's plague (its PLGI record).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct ThePlagueInfo;

/// The game object: GameBase and its derived Game, one class. Most likely
/// 0x518 bytes: nothing reads or writes it past 0x514. The GAME record
/// holds 0x1c to 0x36b, then the arrays from 0x4f0 on and the records and
/// fields after its block. The names from 0x20 to 0x339 that no other
/// source gives are C3X's.
#[derive(Clone, Default, Fields)]
#[layout(size = 0x518)]
pub struct Game {
	/// 0x000, "GAME"
	pub io: DataIOBase,
	/// 0x01c, Game::setSave_ID uses rand() % 1024 at the start of each save.
	#[save(at = 0x1c)]
	pub save_id: i32,
	/// 0x020, the new-game setup's are or'ed into it as the setup is read
	#[save(at = 0x20)]
	pub preferences: u32,
	/// 0x024, Game::keep_random_state; the setup's rules at a new game
	#[save(at = 0x24)]
	pub flags: u32,
	/// 0x028
	#[save(at = 0x28)]
	pub debug_bits: u32,
	/// 0x02c, the DIFF index used by GameAI::AI_AItoAItradeRate.
	#[save(at = 0x2c)]
	pub difficulty: i32,
	/// 0x030, The early Mac Game::swizzleData includes this word in the block from
	/// save ID through year. No setup or gameplay code reads it.
	#[save(at = 0x30)]
	pub reserved_header_word: i32,
	/// 0x034, UNIT records in a saved game
	#[save(at = 0x34)]
	pub unit_count: i32,
	/// 0x038, CITY
	#[save(at = 0x38)]
	pub city_count: i32,
	/// 0x03c, CLNY
	#[save(at = 0x3c)]
	pub colony_count: i32,
	/// 0x040, the nuclear attacks and meltdowns, squared into the world's
	/// pollution
	#[save(at = 0x40)]
	pub nuclear_events: i32,
	/// 0x044, 0 to 3 by the world's pollution against its tiles
	/// (world::climate)
	#[save(at = 0x44)]
	pub warming_level: i32,
	/// 0x048, the kind of the game's end, -1 before it (Game's end kinds)
	#[save(at = 0x48)]
	pub end_kind: i32,
	/// 0x04c, the player who won, whom the end compares with the screen
	/// player
	#[save(at = 0x4c)]
	pub winner: i32,
	/// 0x050, the turns to the United Nations' next election: from 10 down
	/// to 0
	#[save(at = 0x50)]
	pub un_countdown: i32,
	/// 0x054, from 0
	#[save(at = 0x54)]
	pub turn: i32,
	/// 0x058, the old GAME year. Conquests uses the separate DATE record.
	#[save(at = 0x58)]
	pub legacy_year: i32,
	/// 0x05c, the game's random number generator
	#[save(at = 0x5c)]
	pub random: Civ3Random,
	/// 0x060, the first of four words swapped together by
	/// Game::swizzleData, after the separate RNG state at 0x05c.
	/// Only the following three player masks are used.
	#[save(at = 0x60)]
	pub reserved_roster_word: i32,
	/// 0x064, a bit per player played by a person
	#[save(at = 0x64)]
	pub human_players: u32,
	/// 0x068, Game::getNumActiveCivs counts the set bits, one per player.
	#[save(at = 0x68)]
	pub active_players: u32,
	/// 0x06c, a bit per RACE record of a player in the game
	#[save(at = 0x6c)]
	pub active_races: u32,
	/// 0x070, each occupied camp's tribe is marked
	#[save(at = 0x70)]
	pub barbarian_tribes_in_use: Array<u8, { 0x0bc - 0x070 }>,
	/// 0x0bc, by power rank, 31 the strongest (GameAI::AI_powerRankings)
	#[save(at = 0xbc)]
	pub players_by_rank: [i32; 32],
	/// 0x13c, one little-endian word after the 32 rankings. Setup
	/// clears it separately. The state dump visits its four bytes.
	#[save(at = 0x13c)]
	pub reserved_after_rankings: [u8; 4],
	/// 0x140, of the array at 0x4f0 (as many as the CONT records)
	#[save(at = 0x140)]
	pub continent_count: i32,
	/// 0x144, the highest player index: its player bits counted less one at
	/// the start (`crate::game_start`)
	#[save(at = 0x144)]
	pub last_player: i32,
	/// 0x148, AIBS
	#[save(at = 0x148)]
	pub airbase_count: i32,
	/// 0x14c, VLOC
	#[save(at = 0x14c)]
	pub victory_location_count: i32,
	/// 0x150, RADT
	#[save(at = 0x150)]
	pub radar_tower_count: i32,
	/// 0x154, OUTP
	#[save(at = 0x154)]
	pub outpost_count: i32,
	/// 0x158, player whose turn resumes in hotseat or play by email
	#[save(at = 0x158)]
	pub offline_mp_player: i32,
	/// 0x15c, a play-by-email game
	#[save(at = 0x15c)]
	pub is_pbem: u8,
	/// 0x15d, the game's own password, which a player's password's prompt
	/// takes as well as the player's own (player_change_password) [what:
	/// whose; its length]; empty from the constructor.
	#[save(at = 0x15d)]
	pub password: FixedString<{ 0x264 - 0x15d }>,
	/// 0x264, a network game's time limit (mp_peer's clock, in ms), 0 for
	/// none; 0 from the constructor
	#[save(at = 0x264)]
	pub time_limit: u32,
	/// 0x268, 50000 from the constructor
	#[save(at = 0x268)]
	pub victory_point_limit: i32,
	/// 0x26c, 540 from the constructor
	#[save(at = 0x26c)]
	pub turn_limit: i32,
	/// 0x270, total play time from Game::updateElapsedTime.
	#[save(at = 0x270)]
	pub elapsed_time_ms: u32,
	/// 0x274, the player whose United Nations calls the last election; -1
	/// from the constructor
	#[save(at = 0x274)]
	pub un_owner: i32,
	/// 0x278, per player: a person has cast its vote of the election in a
	/// hotseat game
	#[save(at = 0x278)]
	pub un_voted: [u8; 32],
	/// 0x298, per player: a person's vote, the candidate's index or 0 to
	/// abstain
	#[save(at = 0x298)]
	pub un_votes: [i32; 32],
	/// 0x318, per player: a candidate of the election
	#[save(at = 0x318)]
	pub un_candidates: [u8; 32],
	/// 0x338, the owner has called the election
	#[save(at = 0x338)]
	pub un_accepted: u8,
	/// 0x339, an offline (hotseat) multiplayer game
	#[save(at = 0x339)]
	pub is_offline_mp: u8,
	/// 0x33a, in the record, which nothing else writes
	#[save(at = 0x33a)]
	pub offline_mp_padding: [u8; 2],
	/// 0x33c, of the GAME record: 5 as written
	#[save(at = 0x33c)]
	pub record_version: i32,
	/// 0x340, the setup's victory conditions at a new game, in its order
	#[save(at = 0x340)]
	pub victory_conditions: [i32; 11],
	/// 0x36c, the setup's gold for capturing a flag unit; a record of its
	/// own from record version 4
	pub gold_for_capture: i32,
	/// 0x370
	pub date: GameDate,
	/// 0x3e0, a record of its own from record version 3
	pub plague: PlagueInfo,
	/// 0x4e8, the setup's at a new game (0x00581791); 2 from the
	/// constructor; a record of its own from record version 5
	pub aggression: i32,
	/// 0x4ec, start of the uncounted interval since load or save, from GetTickCount.
	pub elapsed_time_start_ms: u32,
	/// 0x4f0, city counts indexed by continent, updated on founding and razing.
	#[hash(custom)]
	pub cities_per_continent: Option<Vec<i32>>,
	/// 0x4f4, one per TECH record: a bit per player that knows the tech
	#[hash(custom)]
	pub players_with_tech: Option<Vec<i32>>,
	/// 0x4f8, one per BLDG record: the id of the city that has the wonder
	#[hash(custom)]
	pub wonder_cities: Option<Vec<i32>>,
	/// 0x4fc, one per BLDG record: whether the wonder is built
	/// (Game::hasWonderBeenBuilt).
	#[hash(custom)]
	pub wonders_built: Option<Vec<u8>>,
	/// 0x500, one per BLDG record: the kinds of builds of the governor's
	/// Production tab (a bit each, as City::build_never and build_often
	/// have them) that each BLDG and PRTO record is, and those its often
	/// counts for too (game::build_kinds); and each TECH record's, which its
	/// units' and buildings' often kinds add to.
	#[hash(custom)]
	pub building_governor_flags: Option<Vec<i32>>,
	/// 0x504, one per BLDG record
	#[hash(custom)]
	pub building_governor_flags_often: Option<Vec<i32>>,
	/// 0x508, one per PRTO record
	#[hash(custom)]
	pub unit_governor_flags: Option<Vec<i32>>,
	/// 0x50c, one per PRTO record
	#[hash(custom)]
	pub unit_governor_flags_often: Option<Vec<i32>>,
	/// 0x510, one per TECH record
	#[hash(custom)]
	pub tech_governor_flags: Option<Vec<i32>>,
	/// 0x514, 1 from the constructor; the AI patrols unless the ini has
	/// NoAIPatrol
	pub ai_patrol: u8,
}

// GAME owns these allocations. Its record reader and the continent, wonder
// and kind array resizers free and replace the corresponding fields.
impl Visit for Game {
	fn visit(&self, h: &mut Hasher<'_>) {
		// The fields in order, its date by the walk of the game's own date.
		let date = Game::NAMES
			.iter()
			.position(|name| *name == "date")
			.expect("the game has a date");
		h.fields_with(
			self,
			&Overrides {
				skip: &Game::NAMES[date..],
				presence: &[],
			},
		);
		let own_first = BlockBound {
			owner: BlockOwner::Global(civ3_base::symbols::globals::GAME),
			offset: civ3_base::original_offset!(Game, "date.text"),
		};
		h.group("date", |h| self.date.visit_own(h, own_first));
		h.fields_with(
			self,
			&Overrides {
				skip: &Game::NAMES[..=date],
				presence: &[],
			},
		);
		let counts = *h.context::<WalkCounts>();
		h.array(
			"cities_per_continent",
			self.cities_per_continent.as_deref(),
			i64::from(self.continent_count),
		);
		h.array(
			"players_with_tech",
			self.players_with_tech.as_deref(),
			i64::from(counts.tech_count),
		);
		h.array(
			"wonder_cities",
			self.wonder_cities.as_deref(),
			i64::from(counts.building_count),
		);
		h.array(
			"wonders_built",
			self.wonders_built.as_deref(),
			i64::from(counts.building_count),
		);
		h.array(
			"building_governor_flags",
			self.building_governor_flags.as_deref(),
			i64::from(counts.building_count),
		);
		h.array(
			"building_governor_flags_often",
			self.building_governor_flags_often.as_deref(),
			i64::from(counts.building_count),
		);
		h.array(
			"unit_governor_flags",
			self.unit_governor_flags.as_deref(),
			i64::from(counts.unit_type_count),
		);
		h.array(
			"unit_governor_flags_often",
			self.unit_governor_flags_often.as_deref(),
			i64::from(counts.unit_type_count),
		);
		h.array(
			"tech_governor_flags",
			self.tech_governor_flags.as_deref(),
			i64::from(counts.tech_count),
		);
	}
}

impl Game {
	/// flags: loading a saved game keeps its random state, where otherwise
	/// the generator is seeded from timeGetTime.
	pub const KEEP_RANDOM_STATE: u32 = 1 << 8;
	/// flags: cities may go over to another player by their culture (the
	/// culture flip) [community: the GAME section's rule "Allow Cultural
	/// Conversions"].
	pub const CULTURAL_CONVERSIONS: u32 = 1 << 15;
	/// Multiplayer clears these debug bits before checking map visibility.
	pub const DEBUG_BITS_CLEARED_IN_MULTIPLAYER: u32 = 0x0c;
	// Game::preferences and NewGame::preferences use the same bits. The
	// preferences window groups the options by subject instead of bit order.
	/// Wait for the player even if every unit has finished moving.
	pub const WAIT_AT_TURN_END: u32 = 1 << 0;
	pub const AUTOSAVES: u32 = 1 << 1;
	pub const SOUND_FX_ON: u32 = 1 << 2;
	pub const MUSIC_ON: u32 = 1 << 3;
	pub const ANIMATE_MANUAL_MOVES: u32 = 1 << 4;
	pub const ANIMATE_AUTOMATIC_MOVES: u32 = 1 << 5;
	pub const ANIMATE_FRIENDLY_MOVES: u32 = 1 << 6;
	pub const ANIMATE_ENEMY_MOVES: u32 = 1 << 7;
	pub const SHOW_MANUAL_MOVES: u32 = 1 << 8;
	pub const SHOW_AUTOMATIC_MOVES: u32 = 1 << 9;
	pub const ANIMATE_BATTLES: u32 = 1 << 10;
	pub const SHOW_TEAM_COLOR_DISC: u32 = 1 << 11;
	/// The yield overlay also marks landmark terrain.
	pub const YIELDS_SHOWN: u32 = 1 << 12;
	pub const SHOW_UNITS_OVER_CITIES: u32 = 1 << 13;
	pub const CANCEL_ORDERS_FOR_FRIENDLY: u32 = 1 << 14;
	pub const CANCEL_ORDERS_FOR_ENEMY: u32 = 1 << 15;
	pub const ASK_FOR_BUILD_ORDERS: u32 = 1 << 16;
	pub const REPEAT_UNIT_PRODUCTION: u32 = 1 << 17;
	pub const SHOW_CIVIL_DISORDER: u32 = 1 << 18;
	/// The book cursor marks links to the Civilopedia.
	pub const CIVILOPEDIA_BOOK_CURSOR: u32 = 1 << 19;
	/// Only human players in single player inherit the capital's governor settings.
	pub const CAPITAL_GOVERNOR: u32 = 1 << 20;
	pub const COLOR_BLIND_HELP: u32 = 1 << 21;
	pub const DISABLE_POPULATION_LIMIT_WARNINGS: u32 = 1 << 22;
	pub const SHOW_FRIENDLY_MOVES: u32 = 1 << 23;
	pub const SHOW_ENEMY_MOVES: u32 = 1 << 24;
	pub const CITY_POPULATION_SHADOW: u32 = 1 << 25;
	/// Controls the travelers' report when a rival starts a wonder.
	pub const SHOW_WONDER_INITIATION: u32 = 1 << 26;
	pub const ALWAYS_RENEGOTIATE_DEALS: u32 = 1 << 27;
	pub const ADVANCED_UNIT_ACTION_BUTTONS: u32 = 1 << 28;
	pub const FEWER_MULTIPLAYER_POPUPS: u32 = 1 << 29;
	/// The multiplayer option to skip automatic unit selection.
	pub const NO_UNIT_CYCLE: u32 = 1 << 30;
	pub const ALL_SOUNDS_ON: u32 = Self::SOUND_FX_ON | Self::MUSIC_ON;

	/// The GAME record's version that the game writes.
	pub const CURRENT_RECORD_VERSION: i32 = 5;

	// end_kind's kinds: a score is the turn limit's or a network game's
	// time limit's.
	pub const END_NONE: i32 = -1;
	pub const END_DOMINATION: i32 = 0;
	pub const END_CONQUEST: i32 = 1;
	pub const END_CULTURE: i32 = 2;
	pub const END_DIPLOMATIC: i32 = 3;
	pub const END_SPACE_RACE: i32 = 4;
	pub const END_SCORE: i32 = 5;
	pub const END_RETIREMENT: i32 = 6;
	pub const END_WONDERS: i32 = 7;
	pub const END_VICTORY_POINTS: i32 = 8;

	/// The id of the city that has a wonder, by its BLDG record's index;
	/// the callers look it up in the city list.
	pub fn wonder_location(&self, building: i32) -> i32 {
		self.wonder_cities
			.as_ref()
			.expect("the game's wonder cities")[building as usize]
	}

	/// Its setter: the city's id.
	pub fn set_wonder_location(&mut self, building: i32, city: i32) {
		self.wonder_cities
			.as_mut()
			.expect("the game's wonder cities")[building as usize] = city;
	}

	/// The byte of whether a wonder is built.
	pub fn set_wonder_built(&mut self, building: i32, built: u8) {
		self.wonders_built
			.as_mut()
			.expect("the game's built wonders")[building as usize] = built;
	}

	/// Whether a wonder is built, by its BLDG record's index (the original
	/// reads the byte without checking the index).
	pub fn has_wonder_been_built(&self, building: i32) -> u8 {
		self.wonders_built
			.as_ref()
			.expect("the game's built wonders")[building as usize]
	}

	/// Game::isMod (thiscall on the game, which it does not
	/// read): bit 0 a map of more than eight civilizations, bit 1 a
	/// scenario's rules of its own (not the default rules that it loaded,
	/// inlined 0x0059b680).
	pub fn is_mod(gs: &GameState, kinds: u8) -> bool {
		let scenario = &gs.scenario;
		(kinds & 1 != 0 && scenario.map.civ_count > 8)
			|| (kinds & 2 != 0
				&& !(scenario.loaded != 0
					&& scenario.rules_kind != 0
					&& scenario.default_rules_kind == scenario.rules_kind))
	}

	/// Whether the debug bits hold all of `bits`; in a network game the
	/// cheats' bits 4 and 8 are cleared first (0x00427310).
	pub fn has_debug_bit(gs: &mut GameState, bits: u32) -> bool {
		if is_multiplayer(gs) {
			gs.game.debug_bits &= !0xc;
		}
		gs.game.debug_bits & bits == bits
	}

	/// The game's preferences for a unit of a class: without the battles'
	/// animations and the like for an air unit (class 2) in a network game.
	pub fn preferences_for(gs: &GameState, unit_class: i32) -> u32 {
		let mut prefs = gs.game.preferences;
		if !is_single_player(gs) && unit_class == 2 {
			prefs &= !(Self::ANIMATE_MANUAL_MOVES
				| Self::ANIMATE_AUTOMATIC_MOVES
				| Self::ANIMATE_FRIENDLY_MOVES
				| Self::ANIMATE_ENEMY_MOVES
				| Self::SHOW_MANUAL_MOVES
				| Self::SHOW_AUTOMATIC_MOVES
				| Self::ANIMATE_BATTLES
				| Self::SHOW_FRIENDLY_MOVES
				| Self::SHOW_ENEMY_MOVES);
		}
		prefs
	}

	/// GameAI::AI_tradeUpkeep (thiscall on the game, which
	/// it does not read): each AI player in the game, from one that the turn
	/// moves on, negotiates with all.
	pub fn ai_trade_upkeep(cx: &mut Cx<'_>) {
		let mut last = cx.gs.game.last_player;
		let turn = cx.gs.game.turn;
		if last == 0 || (turn == i32::MIN && last == -1) {
			divide_error("Game::ai_trade_upkeep");
		}
		let start = turn % last;
		// The bound is read again each time: a negotiation can change the
		// players in the game.
		let mut i = 0;
		while i < last {
			let sum = i.wrapping_add(start);
			if sum == i32::MIN && last == -1 {
				divide_error("Game::ai_trade_upkeep");
			}
			let p = sum % last + 1;
			let bit = 1u32 << (cx.gs.players[p as usize].id as u32 & 31);
			if cx.gs.game.active_players & bit != 0 && cx.gs.game.human_players & bit == 0 {
				Leader::ai_make_trade_deals_with_ai(cx, p);
				last = cx.gs.game.last_player;
			}
			i += 1;
		}
	}

	/// GameAI::AI_AItoAItradeRate uses the current difficulty's trade rate.
	pub fn ai_to_ai_trade_rate(gs: &GameState) -> i32 {
		crate::state::scenario::difficulty(gs, gs.game.difficulty).ai_trade_rate
	}
}

/// The new-game setup: the choices of the setup's screens, which the game
/// keeps in conquests.ini between games (`crate::prefs`) and a new
/// game starts from (0x0054e140 copies the rules, the difficulty, the
/// limits and the victory conditions into the game object). A static object
/// right after the game object, which the code reaches by its fields'
/// addresses only; declared up to the last field the preferences read. The
/// names after "Actual" are the map's settings as they were made, as
/// WorldCharacteristics has them.
#[derive(Clone, Default, Fields)]
pub struct NewGame {
	/// 0x000, "Top Menu"
	pub top_menu: i32,
	/// 0x004, "Preferences": bits of Game::preferences
	pub preferences: u32,
	/// 0x008, "Difficulty"
	pub difficulty: i32,
	/// 0x00c, "Rules": bits of Game::flags
	pub rules: u32,
	/// 0x010, "Faction0" to "Faction30", each player's choice; -1 by default
	pub factions: [i32; 31],
	/// 0x08c, "Turn Limit"
	pub turn_limit: i32,
	/// 0x090, "Victory Point Limit"
	pub victory_point_limit: i32,
	/// 0x094, "num cities to eliminate"
	pub cities_to_eliminate: i32,
	/// 0x098, "one city culture to win"
	pub one_city_culture: i32,
	/// 0x09c, "all cities culture to win"
	pub all_cities_culture: i32,
	/// 0x0a0, "domination pct terrain", in percent
	pub domination_terrain: i32,
	/// 0x0a4, "domination % pop", in percent
	pub domination_population: i32,
	/// 0x0a8, "building wonders": victory points
	pub points_wonders: i32,
	/// 0x0ac, "killing units"
	pub points_kills: i32,
	/// 0x0b0, "researching advances"
	pub points_advances: i32,
	/// 0x0b4, "capture cities"
	pub points_cities: i32,
	/// 0x0b8, "holding vp locations"
	pub points_locations: i32,
	/// 0x0bc, "capturing princess"
	pub points_princess: i32,
	/// 0x0c0, the game's (Game::gold_for_capture)
	pub gold_for_capture: i32,
	/// 0x0c4, "Aggression"
	pub aggression: i32,
	/// 0x0c8, "Main Volume"
	pub main_volume: i32,
	/// 0x0cc, "Sound Volume"
	pub sound_volume: i32,
	/// 0x0d0, "Music Volume"
	pub music_volume: i32,
	/// 0x0d4, "CleanMap": bits
	pub clean_map: u32,
	/// 0x0d8, "Governor": bits
	pub governor: u32,
	/// 0x0dc, "Gov Prod Never": bits
	pub governor_never: u32,
	/// 0x0e0, "Gov Prod Often": bits
	pub governor_often: u32,
	/// 0x0e4, "CustomLeaderName"
	pub leader_name: FixedString<0x20>,
	/// 0x104, "CustomLeaderTitle"
	pub leader_title: FixedString<0x18>,
	/// 0x11c, "CustomFormalName"
	pub formal_name: FixedString<0x28>,
	/// 0x144, "CustomNoun"
	pub noun: FixedString<0x28>,
	/// 0x16c, "CustomAdjective"
	pub adjective: FixedString<0x28>,
	/// 0x194, "CustomGender"
	pub gender: i32,
	/// 0x198, the last word copied with the custom leader. Reset to 1.
	pub custom_leader_marker: i32,
	/// 0x19c, "WorldAridity"
	pub aridity: i32,
	/// 0x1a0, "BarbarianActivity"
	pub barbarian_activity: i32,
	/// 0x1a4, "WorldLandmass"
	pub landmass: i32,
	/// 0x1a8, "WorldOceanCoverage"
	pub ocean_coverage: i32,
	/// 0x1ac, "WorldTemperature"
	pub temperature: i32,
	/// 0x1b0, "WorldAge"
	pub age: i32,
	/// 0x1b4, "WorldSize"
	pub world_size: i32,
	/// 0x1b8, "WorldSeed"
	pub seed: i32,
	/// 0x1bc, "WorldSeedName", without a NUL when it fills it
	pub seed_name: FixedString<10>,
	/// 0x1c8, "ActualWorldAridity"
	pub final_aridity: i32,
	/// 0x1cc, "ActualBarbarianActivity"
	pub final_barbarian_activity: i32,
	/// 0x1d0, "ActualWorldLandmass"
	pub final_landmass: i32,
	/// 0x1d4, "ActualWorldOceanCoverage"
	pub final_ocean_coverage: i32,
	/// 0x1d8, "ActualWorldTemperature"
	pub final_temperature: i32,
	/// 0x1dc, "ActualWorldAge"
	pub final_age: i32,
	/// 0x1e0, "ActualWorldSize"
	pub final_world_size: i32,
	/// 0x1e4, "ActualCiv0" to "ActualCiv30"; -1 by default
	pub final_civs: [i32; 31],
	/// 0x260, "Seafaring"
	pub seafaring: i32,
}

/// Signed clamp; when high < low, low wins to match the original's branch
/// order.
pub fn clamp_int(value: i32, low: i32, high: i32) -> i32 {
	if high < low || value < low {
		return low;
	}
	if value > high {
		return high;
	}
	value
}

const RNG_MULTIPLIER: u32 = 0x41C6_4E6D;
const RNG_INCREMENT: u32 = 0x3039;

impl Civ3Random {
	fn advance(&mut self) -> u32 {
		self.state = self.state * RNG_MULTIPLIER + RNG_INCREMENT;
		self.state >> 16 & 0x7FFF
	}

	/// The next fraction in [0, 32767/32768].
	pub fn step(&mut self) -> f64 {
		f64::from(self.advance()) * (1.0 / 32768.0)
	}

	/// An integer in [0, (limit & 0xFFFF) - 1], or 0 where the masked limit
	/// is 0.
	pub fn draw(&mut self, limit: u32) -> i32 {
		let limit = limit & 0xFFFF;
		ftol(self.step() * f64::from(limit))
	}
}

/// The turn of a year, of a game of years: -1 for one before the start or
/// a game of months or weeks; within a part of the time scale its years
/// over that part's per turn, without the turns of the parts before, as
/// the original has it (cdecl).
pub fn year_to_turn(gs: &GameState, year: i32) -> i32 {
	let setup = &gs.scenario.game_setup;
	if setup.base_time_unit != 0 {
		return -1;
	}
	let mut left = year.wrapping_sub(setup.start_year);
	if left < 0 {
		return -1;
	}
	let mut turns = 0i32;
	for (&part, &per_turn) in setup
		.turns_per_timescale_part
		.iter()
		.zip(&setup.time_units_per_turn)
	{
		let years = part.wrapping_mul(per_turn);
		if left < years {
			if per_turn == 0 || (left == i32::MIN && per_turn == -1) {
				divide_error("year_to_turn");
			}
			return left / per_turn;
		}
		left = left.wrapping_sub(years);
		turns = turns.wrapping_add(part);
	}
	left.wrapping_add(turns)
}

#[cfg(test)]
mod tests;
