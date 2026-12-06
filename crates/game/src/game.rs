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
use crate::player::Player;
use crate::random::Random;
use crate::state::{Array, Cx, GameState, WalkCounts};

/// How one date compares with another (Date::compare_founding).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Order {
	earlier,
	same,
	later,
}

/// A date the game keeps, as the key of its DATE record's `DataIO` slots:
/// the game's, its plague's two, and a city's founding.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum DateAt {
	game,
	plague_start,
	plague_checked,
	founded(CityRef),
}

/// A date of the game's calendar, a record of its own (DATE): its record
/// is 0x1c to 0x6f.
#[derive(Clone, Default, Fields)]
pub struct Date {
	/// 0x00, "DATE"
	#[hash(custom)]
	pub io: DataIOBase,
	/// 0x1c, its text, which its format (date_format) writes and reads as a
	/// string; empty from its construction, whose bytes past the NUL are the
	/// heap's, which the hash leaves out.
	#[save(at = 0x1c)]
	#[hash(skip)]
	pub text: FixedString<0x40>,
	/// 0x5c, Date's unit: what the date counts in [likely]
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
	/// 0x6c, 1 from the construction; it carries stack or heap bytes, which
	/// the hash leaves out
	#[save(at = 0x6c)]
	#[hash(skip)]
	pub unknown_6c: i32,
}

impl Date {
	// The units of a date's time (GAME base_time_unit's [likely]): the
	// corruption's comparison of founding dates goes by them.
	pub const years: i32 = 0;
	pub const months: i32 = 1;
	pub const weeks: i32 = 2;

	/// The vtable's (date_vtable) slot after DataIO's: the read of the
	/// record of the GAME's record version 1 (0x005df7a0), which copies the
	/// 0x50 bytes from 0x1c to 0x6b whatever the record's size.
	pub const read_version_1: u32 = 0x14;

	/// How a city's founding date compares with another's, as the original's
	/// comparisons of them go (corruption's distance to the capital, the
	/// claims of territory): by this date's unit, then the year (0 counting
	/// as 1), month or week as that unit has them. For weeks the original
	/// tests the years for equality where it means less, so a date of the
	/// same year is earlier there, and any unit but the three is later.
	pub fn compare_founding(&self, b: &Date) -> Order {
		let year = |date: &Date| if date.year != 0 { date.year } else { 1 };
		let next = |v: i32| (v as u32).wrapping_add(1) as i32;
		let same_year = year(self) == year(b);
		match self.unit {
			Date::years => {
				if year(self) < year(b) {
					return Order::earlier;
				}
				if same_year { Order::same } else { Order::later }
			}
			Date::months => {
				if year(self) < year(b) || (same_year && next(self.month) < next(b.month)) {
					return Order::earlier;
				}
				if same_year && next(self.month) == next(b.month) {
					Order::same
				} else {
					Order::later
				}
			}
			Date::weeks => {
				if same_year {
					Order::earlier
				} else {
					Order::later
				}
			}
			_ => Order::later,
		}
	}
}

/// A date's record's block: all of its fields after the DataIO.
pub const date_block: SavedRange = saved!(Date, "text", "unknown_6c");

/// Its fields, its base as every record's but where it is the game's own
/// date (`visit_own`).
impl Visit for Date {
	fn visit(&self, h: &mut Hasher<'_>) {
		h.field("io", &self.io);
		h.fields(self);
	}
}

impl Date {
	/// The walk of the game's date: the climate copies a frame's date's
	/// block into it, so only its own block, from `own_first` (its text),
	/// can still name fields when the walk reads it.
	pub fn visit_own(&self, h: &mut Hasher<'_>, own_first: BlockBound) {
		h.group("io", |h| self.io.visit_own_block(h, own_first));
		h.fields(self);
	}
}

/// The game's plague of the GAME record (PLGI, PLaGue Info [likely]), with
/// two dates: records of 0x1c to 0x1f and of 0x20 to 0x27.
#[derive(Clone, Default, Fields)]
pub struct Plague {
	/// 0x000, "PLGI"
	pub io: DataIOBase,
	/// 0x01c
	#[save(at = 0x1c)]
	pub unknown_1c: i32,
	/// 0x020, 0 from the constructor: the plagues that have ended
	#[save(at = 0x20)]
	pub occurrences: i32,
	/// 0x024, 0 from the constructor
	#[save(at = 0x24)]
	pub unknown_24: i32,
	/// 0x028, the date the plague came
	pub start: Date,
	/// 0x098, the date of the last turn that looked for it
	pub checked: Date,
}

/// The game object (its GAME record), as the key of its `DataIO` slots.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct TheGame;
/// The game's plague (its PLGI record).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct ThePlague;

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
	/// 0x01c, rand() % 1024, set as each save starts
	#[save(at = 0x1c)]
	pub save_nonce: i32,
	/// 0x020, the new-game setup's are or'ed into it as the setup is read
	#[save(at = 0x20)]
	pub preferences: u32,
	/// 0x024, Game::keep_random_state; the setup's rules at a new game
	#[save(at = 0x24)]
	pub flags: u32,
	/// 0x028
	#[save(at = 0x28)]
	pub debug_bits: u32,
	/// 0x02c, a DIFF record [likely]; the setup's at a new game
	#[save(at = 0x2c)]
	pub difficulty: i32,
	/// 0x030
	#[save(at = 0x30)]
	pub unknown_030: i32,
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
	/// 0x058
	#[save(at = 0x58)]
	pub unknown_058: i32,
	/// 0x05c, the game's random number generator
	#[save(at = 0x5c)]
	pub random: Random,
	/// 0x060
	#[save(at = 0x60)]
	pub unknown_060: i32,
	/// 0x064, a bit per player played by a person
	#[save(at = 0x64)]
	pub human_players: u32,
	/// 0x068, a bit per player in the game
	#[save(at = 0x68)]
	pub player_bits: u32,
	/// 0x06c, a bit per RACE record of a player in the game
	#[save(at = 0x6c)]
	pub races: u32,
	/// 0x070, each occupied camp's tribe is marked
	#[save(at = 0x70)]
	pub barbarian_tribes_in_use: Array<u8, { 0x0bc - 0x070 }>,
	/// 0x0bc, by power rank, 31 the strongest (game_power_ranking)
	#[save(at = 0xbc)]
	pub players_by_rank: [i32; 32],
	/// 0x13c
	#[save(at = 0x13c)]
	pub unknown_13c: [u8; 0x140 - 0x13c],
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
	/// 0x158, 0 from the constructor
	#[save(at = 0x158)]
	pub unknown_158: i32,
	/// 0x15c, a play-by-email game
	#[save(at = 0x15c)]
	pub is_pbem: u8,
	/// 0x15d, the game's own password, which a player's password's prompt
	/// takes as well as the player's own (player_change_password) [what:
	/// whose; its length]; empty from the constructor.
	#[save(at = 0x15d)]
	pub password: FixedString<{ 0x264 - 0x15d }>,
	/// 0x264, a network game's time limit (mp_object's clock, in ms), 0 for
	/// none; 0 from the constructor
	#[save(at = 0x264)]
	pub time_limit: u32,
	/// 0x268, 50000 from the constructor
	#[save(at = 0x268)]
	pub victory_point_limit: i32,
	/// 0x26c, 540 from the constructor
	#[save(at = 0x26c)]
	pub turn_limit: i32,
	/// 0x270, in ms, added to as each save starts
	#[save(at = 0x270)]
	pub play_time: u32,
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
	pub unknown_33a: [u8; 2],
	/// 0x33c, of the GAME record: 5 as written
	#[save(at = 0x33c)]
	pub record_version: i32,
	/// 0x340, the setup's victory conditions at a new game, in its order
	#[save(at = 0x340)]
	pub unknown_340: [i32; 11],
	/// 0x36c, the setup's gold for capturing a flag unit; a record of its
	/// own from record version 4
	pub gold_for_capture: i32,
	/// 0x370
	pub date: Date,
	/// 0x3e0, a record of its own from record version 3
	pub plague: Plague,
	/// 0x4e8, the setup's at a new game (0x00581791); 2 from the
	/// constructor; a record of its own from record version 5
	pub aggression: i32,
	/// 0x4ec, GetTickCount at the last load or save; not saved
	pub ticks_at_save: u32,
	/// 0x4f0, continent_count of them
	#[hash(custom)]
	pub per_continent: Option<Vec<i32>>,
	/// 0x4f4, one per TECH record: a bit per player that knows the tech
	#[hash(custom)]
	pub per_tech_1: Option<Vec<i32>>,
	/// 0x4f8, one per BLDG record: the id of the city that has the wonder
	#[hash(custom)]
	pub wonder_cities: Option<Vec<i32>>,
	/// 0x4fc, one per BLDG record: whether the wonder is built
	/// (game_set_wonder_built) [likely]
	#[hash(custom)]
	pub wonders_built: Option<Vec<u8>>,
	/// 0x500, one per BLDG record: the kinds of builds of the governor's
	/// Production tab (a bit each, as City::build_never and build_often
	/// have them) that each BLDG and PRTO record is, and those its often
	/// counts for too (game::build_kinds); and each TECH record's, which its
	/// units' and buildings' often kinds add to.
	#[hash(custom)]
	pub building_kinds: Option<Vec<i32>>,
	/// 0x504, one per BLDG record
	#[hash(custom)]
	pub building_kinds_often: Option<Vec<i32>>,
	/// 0x508, one per PRTO record
	#[hash(custom)]
	pub unit_type_kinds: Option<Vec<i32>>,
	/// 0x50c, one per PRTO record
	#[hash(custom)]
	pub unit_type_kinds_often: Option<Vec<i32>>,
	/// 0x510, one per TECH record
	#[hash(custom)]
	pub tech_kinds: Option<Vec<i32>>,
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
			owner: BlockOwner::Global(civ3_base::symbols::globals::game),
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
			"per_continent",
			self.per_continent.as_deref(),
			i64::from(self.continent_count),
		);
		h.array(
			"per_tech_1",
			self.per_tech_1.as_deref(),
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
			"building_kinds",
			self.building_kinds.as_deref(),
			i64::from(counts.building_count),
		);
		h.array(
			"building_kinds_often",
			self.building_kinds_often.as_deref(),
			i64::from(counts.building_count),
		);
		h.array(
			"unit_type_kinds",
			self.unit_type_kinds.as_deref(),
			i64::from(counts.unit_type_count),
		);
		h.array(
			"unit_type_kinds_often",
			self.unit_type_kinds_often.as_deref(),
			i64::from(counts.unit_type_count),
		);
		h.array(
			"tech_kinds",
			self.tech_kinds.as_deref(),
			i64::from(counts.tech_count),
		);
	}
}

impl Game {
	/// flags: loading a saved game keeps its random state, where otherwise
	/// the generator is seeded from timeGetTime.
	pub const keep_random_state: u32 = 1 << 8;
	/// flags: cities may go over to another player by their culture (the
	/// culture flip) [community: the GAME section's rule "Allow Cultural
	/// Conversions"].
	pub const cultural_conversions: u32 = 1 << 15;
	/// Multiplayer clears these debug bits before checking map visibility.
	pub const debug_bits_cleared_in_multiplayer: u32 = 0x0c;
	/// preferences: a person's turn waits for its end once no unit is left
	/// to move, rather than ending once a unit has moved
	/// (MainScreen::end_human_turn, 0x004dfd18) [community: "Always wait at
	/// end of turn"].
	pub const wait_at_turn_end: u32 = 1 << 0;
	/// preferences: the game autosaves at the start of the player's turn,
	/// and removes the autosaves at a new game's start.
	pub const autosaves: u32 = 1 << 1;
	/// preferences: "Always Build Previously Built Unit" (0x00436fe0).
	pub const repeat_unit_production: u32 = 1 << 17;
	/// preferences: a person's new city takes its capital's governor
	/// settings (cities::set_default_governor) [likely].
	pub const capital_governor: u32 = 1 << 20;
	/// preferences: in a network game, no unit is selected once the current
	/// one has no moves left, rather than the next (mp_run_game,
	/// 0x0046962b; the bombard's handler, 0x00478250) [guess: the person's
	/// own choice].
	pub const no_unit_cycle: u32 = 1 << 30;
	/// preferences: the map shows the tiles' yields (tnt.pcx's pictures) and
	/// marks landmark terrain [community: C3X's P_SHOW_YIELDS_ON_MAP].
	pub const yields_shown: u32 = 1 << 12;
	/// The GAME record's version that the game writes.
	pub const current_record_version: i32 = 5;

	// end_kind's kinds: a score is the turn limit's or a network game's
	// time limit's.
	pub const end_none: i32 = -1;
	pub const end_domination: i32 = 0;
	pub const end_conquest: i32 = 1;
	pub const end_culture: i32 = 2;
	pub const end_diplomatic: i32 = 3;
	pub const end_space_race: i32 = 4;
	pub const end_score: i32 = 5;
	pub const end_retirement: i32 = 6;
	pub const end_wonders: i32 = 7;
	pub const end_victory_points: i32 = 8;

	/// The id of the city that has a wonder, by its BLDG record's index;
	/// the callers look it up in the city list.
	pub fn wonder_city(&self, building: i32) -> i32 {
		self.wonder_cities
			.as_ref()
			.expect("the game's wonder cities")[building as usize]
	}

	/// Its setter: the city's id.
	pub fn set_wonder_city(&mut self, building: i32, city: i32) {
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
	pub fn wonder_built(&self, building: i32) -> u8 {
		self.wonders_built
			.as_ref()
			.expect("the game's built wonders")[building as usize]
	}

	/// The kinds of game set-up (thiscall on the game, which it does not
	/// read): bit 0 a map of more than eight civilizations, bit 1 a
	/// scenario's rules of its own (not the default rules that it loaded,
	/// inlined 0x0059b680).
	pub fn has_setup_kind(gs: &GameState, kinds: u8) -> bool {
		let mut has = false;
		if kinds & 1 != 0 && gs.scenario.map.civ_count > 8 {
			has = true;
		}
		let s = &gs.scenario;
		if kinds & 2 != 0
			&& !(s.loaded != 0 && s.rules_kind != 0 && s.default_rules_kind == s.rules_kind)
		{
			has = true;
		}
		has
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
			prefs &= 0xfe7f_f80f;
		}
		prefs
	}

	/// The AI players' negotiations of a turn (thiscall on the game, which
	/// it does not read): each AI player in the game, from one that the turn
	/// moves on, negotiates with all.
	pub fn ai_diplomacy(cx: &mut Cx<'_>) {
		let mut last = cx.gs.game.last_player;
		let turn = cx.gs.game.turn;
		if last == 0 || (turn == i32::MIN && last == -1) {
			divide_error("Game::ai_diplomacy");
		}
		let start = turn % last;
		// The bound is read again each time: a negotiation can change the
		// players in the game.
		let mut i = 0;
		while i < last {
			let sum = (i as u32).wrapping_add(start as u32) as i32;
			if sum == i32::MIN && last == -1 {
				divide_error("Game::ai_diplomacy");
			}
			let p = sum % last + 1;
			// A turn below 0, which only an edited save gives, moves the
			// start before the players: those it names negotiate nothing,
			// where the original reads before the players.
			let Some(player) = cx.gs.players.get(p as u32 as usize) else {
				i += 1;
				continue;
			};
			let bit = 1u32 << (player.id as u32 & 31);
			if cx.gs.game.player_bits & bit != 0 && cx.gs.game.human_players & bit == 0 {
				Player::negotiate_all(cx, p);
				last = cx.gs.game.last_player;
			}
			i += 1;
		}
	}

	/// The AI's trade rate of the game's difficulty.
	pub fn ai_trade_margin(gs: &GameState) -> i32 {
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
	/// 0x198
	pub unknown_198: i32,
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

const rng_multiplier: u32 = 0x41C6_4E6D;
const rng_increment: u32 = 0x3039;

impl Random {
	fn advance(&mut self) -> u32 {
		self.state = self.state * rng_multiplier + rng_increment;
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
	let mut left = (year as u32).wrapping_sub(setup.start_year as u32) as i32;
	if left < 0 {
		return -1;
	}
	let mut turns = 0u32;
	for k in 0..7 {
		let part = setup.turns_per_timescale_part[k];
		let per_turn = setup.time_units_per_turn[k];
		let years = (part as u32).wrapping_mul(per_turn as u32) as i32;
		if left < years {
			if per_turn == 0 || (left == i32::MIN && per_turn == -1) {
				divide_error("year_to_turn");
			}
			return left / per_turn;
		}
		left = (left as u32).wrapping_sub(years as u32) as i32;
		turns = turns.wrapping_add(part as u32);
	}
	(left as u32).wrapping_add(turns) as i32
}

#[cfg(test)]
mod tests;
