//! The cities, the city object, its parts that are records of their own,
//! its citizens and the list of the game's cities. Not to be confused with
//! biq::City (a scenario's CITY section record), from which a scenario's
//! cities are made. The constructor and the CITY record's functions are
//! `crate::city::city`'s.

pub mod build_kinds;
pub mod citizens;
pub mod city;
pub mod city_capture;
pub mod city_culture;
pub mod city_disasters;
pub mod city_disorder;
pub mod city_flip;
pub mod city_founding;
pub mod city_growth;
pub mod city_hurry;
pub mod city_moods;
pub mod city_orders;
pub mod city_pollution;
pub mod city_production;
pub mod city_queries;
pub mod city_raze;
pub mod city_tiles;
pub mod city_upkeep;
pub mod city_wonders;
pub mod city_yields;

#[cfg(test)]
mod tests;

use civ3_base::hash::{Hasher, Visit};
use civ3_base::layout::SavedRange;
use civ3_base::{Arena, Fields, FixedString, Handle, Vtable, saved};
use civ3_engine::animation::Animation;

use crate::biq::unit_type::IntVector;
use crate::engine::dataio::DataIOBase;
use crate::game::GameDate;
use crate::trash_array::{CitizensList, TrashArray, TrashItem};

pub type CityRef = Handle<City>;
pub type CitizenRef = Handle<Citizen>;

// The records a city holds, each of a class of its own, as the keys of
// their `DataIO` slots: the city that holds the record.
/// A city's CITY record's buildings (`buildings`).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct BuildingInfoOf(pub CityRef);
/// A city's POPD record (`population`).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct PopulationDataOf(pub CityRef);
/// A city's CTPG record (`plague`).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct CityPlagueOf(pub CityRef);
/// A city's BITM records: its improvements, and the copy of them.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum BitmapAt {
	Improvements(CityRef),
	ImprovementsToo(CityRef),
}

/// What a city has of each improvement, one per BLDG record ("BINF"): its
/// record is the count, and the array follows it raw.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, Fields)]
pub struct BuildingEntry {
	/// 0x0, the year it was built in (a DATE's year), 0 if not
	pub year: i32,
	/// 0x4, the player who built it, -1 if none
	pub civ: i32,
	/// 0x8, accumulated by City::culture_upkeep for this building
	pub culture: i32,
}

/// The city's improvements' entries, a record ("BINF") of `count`, then
/// the entries.
#[derive(Clone, Default, Fields)]
pub struct BuildingInfo {
	/// 0x00, "BINF"
	pub io: DataIOBase,
	/// 0x1c, `count` of them, or none
	#[hash(custom)]
	pub entries: Option<Vec<BuildingEntry>>,
	/// 0x20, the scenario's building count
	#[save(at = 0x20)]
	pub count: i32,
}

// BuildingInfo::read and resize replace the entries together with count.
impl Visit for BuildingInfo {
	fn visit(&self, h: &mut Hasher<'_>) {
		h.fields(self);
		h.array("entries", self.entries.as_deref(), i64::from(self.count));
	}
}

pub const CITY_BUILDINGS_BLOCK: SavedRange = saved!(BuildingInfo, "count", "count");

/// The city's size ("POPD"): its record is both fields; saved games before
/// major 0x0b have them as two bytes.
#[derive(Clone, Default, Fields)]
pub struct PopulationData {
	/// 0x00, "POPD"
	pub io: DataIOBase,
	/// 0x1c, citizens whose worker type differs from the scenario default
	#[save(at = 0x1c)]
	pub specialists: i32,
	/// 0x20, the number of citizens
	#[save(at = 0x20)]
	pub size: i32,
}

/// Its record's block, both counts as dwords (PopulationData's read reads
/// the older saves' two bytes).
pub const CITY_POPULATION_BLOCK: SavedRange = saved!(PopulationData, "specialists", "size");

/// A set of up to 256 bits ("BITM"), one per improvement in a city's: its
/// record is 0x1c to 0x43.
#[derive(Clone, Default, Fields)]
pub struct Bitmap {
	/// 0x00, "BITM"
	pub io: DataIOBase,
	/// 0x1c, bit i in bits[i / 8]
	#[save(at = 0x1c)]
	pub bits: [u8; 32],
	/// 0x3c
	#[save(at = 0x3c)]
	pub bit_count: i32,
	/// 0x40, (bit_count + 7) / 8
	#[save(at = 0x40)]
	pub byte_count: i32,
}

pub const BITMAP_BLOCK: SavedRange = saved!(Bitmap, "bits", "byte_count");

/// A city's plague ("CTPG", `cCityPlague`, two records: 0x1c, and
/// 0x20 to 0x2f): whether it has it, since when and what it lost to it.
#[derive(Clone, Default, Fields)]
pub struct CityPlague {
	/// 0x00, "CTPG"
	pub io: DataIOBase,
	/// 0x1c, 1 when set up
	#[save(at = 0x1c)]
	pub record_version: i32,
	/// 0x20, kept in CTPG but ignored by the plague rules.
	#[save(at = 0x20)]
	pub reserved: i32,
	/// 0x24, a new DATE's year (1 for 0) when set up; the year it caught
	/// the plague
	#[save(at = 0x24)]
	pub year: i32,
	/// 0x28, 0 when set up: it has the plague (City::plague_check)
	#[save(at = 0x28)]
	pub infected: u8,
	/// 0x2c, 0 when set up: its turns of the plague and the units it lost
	/// to it
	#[save(at = 0x2c)]
	pub losses: i32,
}

/// One of a city's citizens (`new 0x14c`, "CTZN"), in its city's citizens
/// list at `index`. The saved record starts after the list item and
/// covers offsets 0x20 through 0x14b.
#[derive(Clone, Default, Fields)]
pub struct Citizen {
	/// 0x000, "CTZN"
	pub io: DataIOBase,
	/// 0x01c, the list-item base, what its city's TrashArray points to
	pub list_item: TrashItem,
	/// 0x020, not 0 for one that resists its city's owner, and neither works
	/// nor eats; 0 when made
	#[save(at = 0x20)]
	pub status: u8,
	/// 0x021, the tile of its city's area it works, by its index among the
	/// 21 (0 for none, a specialist's), which the city screen's toggles and
	/// the citizens' menu set and the city's capture stops working; 0 when
	/// made
	#[save(at = 0x21)]
	pub tile: u8,
	/// 0x022, its tip, which the city screen shows as the mouse is over it
	/// and citizen_set_description (0x004abce0) writes; empty when made
	#[save(at = 0x22)]
	pub tip: FixedString<0x106>,
	/// 0x128, Citizen's mood; 1 when made
	#[save(at = 0x128)]
	pub mood: i32,
	/// 0x12c, one of two head sprites chosen when the citizen is created
	#[save(at = 0x12c)]
	pub head_variant: i32,
	/// 0x130, the turn it took its city's owner's race as its own; 0 when
	/// made
	#[save(at = 0x130)]
	pub race_turn: i32,
	/// 0x134, its city's id; -1 when made
	#[save(at = 0x134)]
	pub city_id: i32,
	/// 0x138, its slot in the city's citizens; -1 when made
	#[save(at = 0x138)]
	pub index: i32,
	/// 0x13c, a CTZN record's index (biq::Citizen); 0 when made
	#[save(at = 0x13c)]
	pub worker_type: i32,
	/// 0x140, the citizen's nationality, independent of the current owner
	#[save(at = 0x140)]
	pub race: i32,
	/// 0x144, the race of its city's owner where it is not its own, else -1;
	/// -1 when made
	#[save(at = 0x144)]
	pub owner_race: i32,
	/// 0x148, the turn that owner took the city, else -1; -1 when made
	#[save(at = 0x148)]
	pub owner_turn: i32,
}

impl Citizen {
	// Its moods, as the happiness changes them (city_change_moods), and as
	// its resistance sets them: resisting, and once that ends content, or
	// a specialist when the worker type differs from the default.
	pub const HAPPY: i32 = 0;
	pub const CONTENT: i32 = 1;
	pub const UNHAPPY: i32 = 2;
	pub const RESISTING: i32 = 3;
	pub const SPECIALIST: i32 = 4;
}

pub const CITIZEN_BLOCK: SavedRange = saved!(Citizen, "status", "owner_turn");

/// The original TradeBenefits indices apply to both the rate and specialist
/// groups in the city's yields. Each group starts with luxuries.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
#[repr(i32)]
pub enum TradeBenefit {
	Luxury = 0,
	Science = 1,
	Tax = 2,
}

/// What a city builds, or has queued.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, Fields)]
pub struct CityOrder {
	/// 0x0, an improvement's or a unit type's index
	pub id: i32,
	/// 0x4, City's order type
	pub r#type: i32,
}

/// A city: a class derived from an abstract base, laid out flat; one class
/// here. The base holds every field; the derived class gives the base's
/// pure methods (the AI's) and the two vptrs. The constructor writes the
/// parts' vtables and FOURCCs and few fields, the new-city setup
/// (0x004ae2a0) the others; the CITY record saves 0x20 to 0x273 but for the
/// parts in it, which are records of their own, and then the parts, 0x36c
/// to 0x377, the timers and extra_shields (not the timers' vector itself,
/// 0x378 to 0x387).
#[derive(Default, Fields)]
pub struct City {
	/// 0x000, "CITY": several records
	pub io: DataIOBase,
	/// 0x01c, the list-item base, whose address the city list holds
	pub item_vtable: Vtable,
	/// 0x020, its slot in the city list
	#[save(at = 0x20)]
	pub id: i32,
	/// 0x024
	#[save(at = 0x24)]
	pub x: i16,
	/// 0x026
	#[save(at = 0x26)]
	pub y: i16,
	/// 0x028, a player
	#[save(at = 0x28)]
	pub owner: u8,
	/// 0x029, saved; nothing of the city's writes it
	#[save(at = 0x29)]
	#[hash(skip)]
	pub owner_padding: [u8; 3],
	/// 0x02c, the improvements' maintenance, added to as they are
	#[save(at = 0x2c)]
	pub upkeep: i32,
	/// 0x030, the city's status flags
	#[save(at = 0x30)]
	pub status: u32,
	/// 0x034, the governor's settings, a bit each
	#[save(at = 0x34)]
	pub governor: u32,
	/// 0x038, the governor's Never settings, read by `City::getGovProdNever`
	#[save(at = 0x38)]
	pub build_never: u32,
	/// 0x03c, governor production preferences from `City::getGovProdOften`
	#[save(at = 0x3c)]
	pub build_often: u32,
	/// 0x040, food stored toward growth
	#[save(at = 0x40)]
	pub food: i32,
	/// 0x044, stored toward the order
	#[save(at = 0x44)]
	pub shields: i32,
	/// 0x048, building pollution before reductions
	#[save(at = 0x48)]
	pub pollution: i32,
	/// 0x04c, what it builds
	#[save(at = 0x4c)]
	pub order: CityOrder,
	/// 0x054, the founding year used by saves before minor version 4
	#[save(at = 0x54)]
	#[hash(skip)]
	pub old_founding_year: i32,
	/// 0x058, the turns before its people may go over to another player by
	/// culture
	#[save(at = 0x58)]
	pub flip_grace: i32,
	/// 0x05c, 1 to 6, its borders' radius (City::recompute_borders);
	/// 1 in a new city
	#[save(at = 0x5c)]
	pub culture_level: i32,
	/// 0x060, the original saves these bytes without initializing them.
	#[save(at = 0x60)]
	#[hash(skip)]
	pub unused_saved_bytes: [u8; 8],
	/// 0x068, it loses a citizen a turn until it recovers (city_disease); 0
	/// in a new city
	#[save(at = 0x68)]
	pub diseased: u8,
	/// 0x069
	#[save(at = 0x69)]
	#[hash(skip)]
	pub disease_padding: [u8; 3],
	/// 0x06c, counted up by city_draft, which city_can_draft holds below the
	/// government's draft_limit
	#[save(at = 0x6c)]
	pub draft_count: i32,
	/// 0x070, 0 in a new city: the happiness counts a face per
	/// draft_turn_penalty
	#[save(at = 0x70)]
	pub draft_unhappy_turns: i32,
	/// 0x074, six distinct low tower designs for the aerial view.
	#[save(at = 0x74)]
	pub low_tower_variants: [i32; 6],
	/// 0x08c, high towers reuse the first four low tower designs.
	#[save(at = 0x8c)]
	pub high_tower_variants: [i32; 4],
	/// 0x09c, a bit per GOOD record it has
	#[save(at = 0x9c)]
	pub resources: u32,
	/// 0x0a0, set where draw_espionage_icons drew an icon; 0 in a new city
	#[save(at = 0xa0)]
	pub hud_drawn: u8,
	/// 0x0a1
	#[save(at = 0xa1)]
	#[hash(skip)]
	pub hud_padding: [u8; 3],
	/// 0x0a4, its animation's id in the map's animations; reading the
	/// record sets it up
	#[save(at = 0xa4)]
	pub animation_id: i32,
	/// 0x0a8
	pub buildings: BuildingInfo,
	/// 0x0cc, the unhappy faces by cause (City's unhappiness causes), as
	/// percentages once recomputed
	#[save(at = 0xcc)]
	pub unhappiness: [u8; 9],
	/// 0x0d5
	#[save(at = 0xd5)]
	#[hash(skip)]
	pub unhappiness_padding: [u8; 3],
	/// 0x0d8, the disease's cause, which its popup names: 0 not known, 1
	/// jungle, 2 a terrain or flood plain, 3 a terrain or none named; 3 as a
	/// terrain's disease starts, 0 as it ends and in a new city.
	#[save(at = 0xd8)]
	pub disease_kind: i32,
	/// 0x0dc, of Citizen
	pub citizens: CitizensList,
	/// 0x0f4, the HUD's icons draw_espionage_icons drew: three of a
	/// espionage_icons index, x and y; -1 in a new city
	#[save(at = 0xf4)]
	pub hud_icons: [i32; 9],
	/// 0x118
	pub population: PopulationData,
	/// 0x13c, culture earned from buildings each turn
	#[save(at = 0x13c)]
	pub culture_income: i32,
	/// 0x140, accumulated culture for each player
	#[save(at = 0x140)]
	pub culture: [i32; 32],
	/// 0x1c0, unhappy faces of propaganda [community: C3X's]; 0 in a new
	/// city
	#[save(at = 0x1c0)]
	pub propaganda_unhappy: i32,
	/// 0x1c4, 0 in a new city: the happiness counts a face per RULE's 0xd8
	/// [community: C3X's, of rushing by population]
	#[save(at = 0x1c4)]
	pub rush_unhappy_turns: i32,
	/// 0x1c8, food, shields, and commerce from worked tiles
	#[save(at = 0x1c8)]
	pub tile_yields: [i32; 3],
	/// 0x1d4, 0 from the constructor; the production queue's row chosen on
	/// the city screen
	#[save(at = 0x1d4)]
	pub queue_row: i32,
	/// 0x1d8, where its new units go [community: C3X's rally point]; -1 in
	/// a new city and for none
	#[save(at = 0x1d8)]
	pub rally_x: i32,
	/// 0x1dc, read as words
	#[save(at = 0x1dc)]
	pub rally_y: i32,
	/// 0x1e0
	#[save(at = 0x1e0)]
	pub name: FixedString<24>,
	/// 0x1f8, 0 to 9
	#[save(at = 0x1f8)]
	pub queue_count: i32,
	/// 0x1fc
	#[save(at = 0x1fc)]
	pub queue: [CityOrder; 9],
	/// 0x244, what it makes a turn, recomputed; the first is the food it
	/// eats
	#[save(at = 0x244)]
	pub yields: [i32; 12],
	/// 0x274, the improvements it has
	pub improvements: Bitmap,
	/// 0x2b8, set with `improvements`; not saved, a copy of it when read
	pub improvements_too: Bitmap,
	/// 0x2fc
	pub founded: GameDate,
	/// 0x36c, its teleports this turn: city_can_teleport (0x004c0f00) wants
	/// none, 0x004c0ff0 adds one, the upkeep (0x004be999) clears it
	#[save(at = 0x36c)]
	#[hash(skip)]
	pub teleports: i32,
	/// 0x370, the CITY record's: City::current_record_version as written
	#[save(at = 0x370)]
	pub record_version: i32,
	/// 0x374, the timers' when written
	#[save(at = 0x374)]
	pub timer_count: i32,
	/// 0x378, one timer per improvement
	#[hash(custom)]
	pub timer_vector: IntVector,
	/// 0x388
	pub plague: CityPlague,
	/// 0x3b8, added to the shields for improvements by `City::getProductionLevel`
	#[save(at = 0x3b8)]
	pub extra_shields: i32,
	/// 0x3bc, its animation on the map, as a unit's
	pub animation: Animation,
}

impl City {
	/// The CITY record's version the game writes. Reads skip the timers
	/// before version 2 (and give one per improvement, 0), set CTPG up
	/// before 3 and clear extra_shields before 4.
	pub const CURRENT_RECORD_VERSION: i32 = 4;

	// Bits of `status`: civil disorder (set by 0x004bdff0 with
	// CIVIL_DISORDER, cleared with CIVIL_DISORDER_OVER; C3X's
	// CSF_Civil_Disorder) and We Love the King Day (set by 0x004be440 with
	// WELOVEKING, cleared with WELOVEKINGOVER).
	pub const CIVIL_DISORDER: u32 = 1;
	pub const CELEBRATING: u32 = 2;
	/// An airlift consumes the origin city's allowance until upkeep.
	pub const AIRLIFTED: u32 = 4;
	/// Rushes, sales, disbanded units, and forest harvests can contribute
	/// shields that strict production checks exclude from wonders.
	pub const OUTSIDE_SHIELDS: u32 = 0x10;
	pub const CAPITALIZING: u32 = 0x20;

	/// `governor` bit that delegates the next production choice.
	pub const MANAGE_PRODUCTION: u32 = 0x10;

	// What `order` and the queue's entries are.
	pub const NOTHING: i32 = 0;
	pub const IMPROVEMENT: i32 = 1;
	pub const UNIT: i32 = 2;
	/// The orders its production queue holds (`queue`).
	pub const QUEUE_CAPACITY: i32 = 9;

	// The vtable's slots (thiscall). The base's are pure from 0x14 on; the
	// derived class gives them, mostly the AI's. Arguments are by the `ret`.
	/// (flags)
	pub const SCALAR_DELETING_DESTRUCTOR: u32 = 0x00;
	/// (write, bytes): DataIO's
	pub const SERIALIZE: u32 = 0x04;
	/// (bytes) -> bytes written, 0 on a failure
	pub const WRITE_SLOT: u32 = 0x08;
	/// (bytes) -> bytes read, 0 on a failure
	pub const READ_SLOT: u32 = 0x0c;
	/// () -> the records' bytes
	pub const RECORD_SIZE_SLOT: u32 = 0x10;
	/// `CityAI::AI_baseScrap`
	/// (): sells the improvements that a better one replaces
	pub const AI_BASE_SCRAP_SLOT: u32 = 0x14;
	/// `CityAI::AI_baseManage`
	/// (): the AI's defence, drafts, rushes and upgrades
	pub const AI_BASE_MANAGE_SLOT: u32 = 0x18;
	/// `CityAI::AI_bestOffensiveLandUnit`
	/// () -> the cheapest of the best attackers (strategy 0) it can build,
	/// or -1
	pub const AI_BEST_OFFENSIVE_LAND_UNIT_SLOT: u32 = 0x1c;
	/// `CityAI::AI_bestDefensiveLandUnit`
	/// (draftable, offence) -> the cheapest of the best defenders, or -1
	pub const AI_BEST_DEFENSIVE_LAND_UNIT_SLOT: u32 = 0x20;
	/// `CityAI::AI_bestNavalPowerUnit`
	/// () -> the cheapest of the best of strategy 8, or -1
	pub const AI_BEST_NAVAL_POWER_UNIT_SLOT: u32 = 0x24;
	/// `CityAI::AI_guard`
	/// (unit type) -> bool, whether a defender of the type stays in it
	pub const AI_GUARD_SLOT: u32 = 0x28;
	/// `CityAI::AI_safeForAircraft`
	/// () -> bool: as many defenders as it wants, fewer with no enemy near
	/// (`crate::ai::ai_city_slots`)
	pub const AI_SAFE_FOR_AIRCRAFT_SLOT: u32 = 0x2c;
	/// `CityAI::AI_isPolluted`
	/// () -> bool: a tile of its area it controls has pollution or craters
	pub const AI_IS_POLLUTED_SLOT: u32 = 0x30;
	/// `CityAI::AI_worstWorkingTile`
	/// () -> the tile of its area that it works (1 to 20) that 0x0042b670
	/// values least of its yield there, or 0: the one it gives up first.
	pub const AI_WORST_WORKING_TILE_SLOT: u32 = 0x34;
	/// `CityAI::AI_employCitizens`
	/// (a): its citizens put to work anew: its specialists reset, its tiles'
	/// work started and stopped (city_reset_specialists,
	/// city_start_working_tile, city_stop_working_tile).
	pub const AI_EMPLOY_CITIZENS_SLOT: u32 = 0x38;
	/// `CityAI::AI_terraformMission`
	/// (x, y, exact, unit) -> a worker's state for its job on (x, y), or 0
	pub const AI_TERRAFORM_MISSION_SLOT: u32 = 0x3c;
	/// `CityAI::AI_baseTerraform`
	/// (unit, exact) -> the tile of its area a worker should work, 1 to 20,
	/// or 0
	pub const AI_BASE_TERRAFORM_SLOT: u32 = 0x40;
	/// `CityAI::AI_getTerraformedSquares`
	/// (exact) -> the tiles of its area, landmass and territory with no
	/// worker's job
	pub const AI_TERRAFORMED_SQUARES_SLOT: u32 = 0x44;
	/// `CityAI::AI_getNumWorkers`
	/// Counts units of this owner assigned to this city through `worker_city_id`.
	pub const AI_NUM_WORKERS_SLOT: u32 = 0x48;
	/// `CityAI::AI_prepareForWar`
	/// (): its production chosen anew if need be, a unit of offence or
	/// defence rushed
	pub const AI_PREPARE_FOR_WAR_SLOT: u32 = 0x4c;
	/// `CityAI::AI_baseChangeLongest`
	/// (): sets its production to the costliest it can build
	pub const AI_BASE_CHANGE_LONGEST_SLOT: u32 = 0x50;
	/// `CityAI::AI_baseSwitchLongest`
	/// (): another city's wonder taken over, or its production chosen anew
	pub const AI_BASE_SWITCH_LONGEST_SLOT: u32 = 0x54;
	/// `CityAI::AI_baseReset`
	/// (ask): the AI's choice of its production
	pub const AI_BASE_RESET_SLOT: u32 = 0x58;
	/// `CityAI::AI_minDefenders`
	/// () -> the defenders the AI wants in it
	pub const AI_MIN_DEFENDERS_SLOT: u32 = 0x5c;
	/// `CityAI::AI_minArty`
	/// One artillery unit for a metropolis, zero for a town or city.
	pub const AI_MIN_ARTILLERY_SLOT: u32 = 0x60;
	/// `CityAI::AI_minAirDefense`
	/// One air-defense unit for a city or metropolis, zero for a town.
	pub const AI_MIN_AIR_DEFENSE_SLOT: u32 = 0x64;
	/// `CityAI::AI_needTreasureBoys`
	/// (flags, holds, ships) -> bool: in a capture-the-flag game, its flags
	/// and ships
	pub const AI_NEEDS_TREASURE_GUARDS_SLOT: u32 = 0x68;
	/// `CityAI::AI_goodForTreasureWatch`
	/// (unit, type) -> bool: a land defender, or a ship or aircraft with
	/// room
	pub const AI_GOOD_FOR_TREASURE_WATCH_SLOT: u32 = 0x6c;
	pub const SLOT_COUNT: u32 = 0x70 / 4;

	// What `yields` holds, recomputed each turn: the food its citizens eat,
	// the shields wasted and the commerce lost to corruption, the food over,
	// the shields and commerce left, the commerce's luxury, science and tax,
	// and the luxury, science and tax its specialists add.
	pub const FOOD_EATEN: u32 = 0;
	pub const SHIELD_WASTE: u32 = 1;
	pub const CORRUPTION: u32 = 2;
	pub const FOOD_SURPLUS: u32 = 3;
	pub const SHIELDS_NET: u32 = 4;
	pub const COMMERCE_NET: u32 = 5;
	pub const LUXURY: u32 = 6;
	pub const SCIENCE: u32 = 7;
	pub const TAX: u32 = 8;
	pub const SPECIALIST_LUXURY: u32 = 9;
	pub const SPECIALIST_SCIENCE: u32 = 10;
	pub const SPECIALIST_TAX: u32 = 11;

	// The causes of `unhappiness` (C3X's names).
	pub const UNHAPPY_NO_REASON: u32 = 0;
	pub const UNHAPPY_CROWDING: u32 = 1;
	pub const UNHAPPY_WAR_WEARINESS: u32 = 2;
	pub const UNHAPPY_AGGRESSION: u32 = 3;
	pub const UNHAPPY_PROPAGANDA: u32 = 4;
	pub const UNHAPPY_DRAFT: u32 = 5;
	pub const UNHAPPY_OPPRESSION: u32 = 6;
	pub const UNHAPPY_THIS_CITY_IMPROVEMENTS: u32 = 7;
	pub const UNHAPPY_OTHER_CITY_IMPROVEMENTS: u32 = 8;
	pub const UNHAPPY_CAUSES: u32 = 9;
}

/// A city's walk for the value hash: its fields but the vector, the bytes
/// nothing writes and the teleports, then its timers and its citizens'
/// objects. Occupied slots retain the list-item base until unlink, so the
/// citizens walked are those its list holds, in slot order; they live in
/// the game's arena, which the walk is given.
pub struct CityWalk<'a> {
	pub city: &'a City,
	pub citizens: &'a Arena<Citizen>,
}

impl Visit for CityWalk<'_> {
	fn visit(&self, h: &mut Hasher<'_>) {
		let city = self.city;
		h.fields(city);
		h.vector("timers", city.timer_vector.items_or_none());
		h.group("citizen_objects", |h| {
			for id in 0..=city.citizens.last {
				if let Some(citizen) = city.citizens.object(id) {
					h.at(i64::from(id), &self.citizens[citizen]);
				}
			}
		});
	}
}

/// A city by id in a list of cities.
pub fn find_city(cities: &TrashArray<CityRef>, id: i32) -> Option<CityRef> {
	cities.object(id)
}

/// An entry of one of a player's or the game's arrays by a landmass, a
/// building or a unit type that a save gives (a city's tile's landmass, its
/// order's id): none where the array is absent or does not reach it, where
/// the original reads and writes past it.
pub(crate) fn entry_at<T>(array: &mut Option<Vec<T>>, i: i32) -> Option<&mut T> {
	array.as_mut()?.get_mut(i as u32 as usize)
}

/// Whether `player` knows the tech of worker job `job` (the road's 3, the
/// railroad's 4), as a city's tile's roads ask it. A scenario without the
/// job's TFRM record (an edited one of fewer records, or none) asks no tech
/// for it, where the original reads past its records or through null.
pub(crate) fn knows_job_tech(gs: &crate::state::GameState, player: i32, job: i32) -> bool {
	gs.scenario
		.worker_jobs
		.as_deref()
		.and_then(|jobs| jobs.get(job as u32 as usize))
		.is_none_or(|job| crate::player::Leader::has_tech(gs, player, job.required_tech))
}

/// The CTZN record of a citizen's kind; none for a kind past the
/// scenario's, an edited save's citizen, whose yields, corruption and
/// construction are then none, where the original reads past the records.
pub(crate) fn citizen_kind(
	gs: &crate::state::GameState,
	citizen: CitizenRef,
) -> Option<&crate::biq::citizen::CitizenType> {
	gs.scenario
		.citizens
		.as_deref()
		.and_then(|kinds| kinds.get(gs.citizens[citizen].worker_type as u32 as usize))
}

/// The player of a citizen's nation (GameRace::player), none where no
/// player plays it; a race past the scenario's civilizations, an edited
/// save's citizen, is no player's, where the original reads past the
/// records.
pub(crate) fn nation_of(gs: &crate::state::GameState, race: i32) -> Option<i32> {
	gs.scenario
		.civilizations
		.as_deref()
		.and_then(|civs| civs.get(race as u32 as usize))
		.map(|civ| civ.player(gs))
		.filter(|&p| p != -1)
}

/// A citizen by id in a city's list of citizens.
pub fn find_citizen(citizens: &TrashArray<CitizenRef>, id: i32) -> Option<CitizenRef> {
	citizens.object(id)
}

/// The cities' production queues' operations: an entry set (op 1, the
/// count grown where it is at or past it) or removed (op 0).
pub mod cities {
	pub const QUEUE_REMOVE: i32 = 0;
	pub const QUEUE_PUT: i32 = 1;
}
