//! The 32 live players. Each `Leader` contains the data shared by the
//! original `Leader` and `LeaderAI`. A scenario's LEAD records are
//! `biq::LeaderInfo`, the starting settings for those players.
//! Construction and save I/O live in `crate::player::player`.

pub mod palace;
pub mod player;
pub mod player_builds;
pub mod player_choices;
pub mod player_economy;
pub mod player_end;
pub mod player_government;
pub mod player_hash;
pub mod player_names;
pub mod player_production;
pub mod player_queries;
pub mod player_research;
pub mod player_start;
pub mod player_techs;
pub mod player_turn;
pub mod score;
#[cfg(test)]
mod tests;

use civ3_base::hash::{Hasher, Visit};
use civ3_base::layout::SavedRange;
use civ3_base::{F32, Fields, FixedString, Handle, Vtable, saved};

use crate::city::CityOrder;
use crate::engine::dataio::DataIOBase;
use crate::list_classes::NodeStore;
use crate::state::{Array, WalkCounts};

/// A trade item holds its kind, identifier, and amount. Active deals
/// also use an `OfferRecord` as a header before each run of items.
pub type OfferRecord = [i32; 3];
pub type OfferNodeRef = Handle<OfferNode>;

/// `CLLNode<OfferRecord>` links the records in both directions.
#[derive(Clone, Copy, Debug, Default, Fields)]
#[save(none)]
pub struct OfferNode {
	pub vtable: Vtable,
	/// 0x04
	pub item: OfferRecord,
	/// 0x10
	#[hash(skip)]
	pub next: Option<OfferNodeRef>,
	/// 0x14
	#[hash(skip)]
	pub prev: Option<OfferNodeRef>,
}

/// `CLinkList<OfferRecord>` holds one side of a negotiation or the
/// active deals with another leader.
#[derive(Clone, Debug, Default, Fields)]
#[hash(custom)]
pub struct OfferList {
	pub vtable: Vtable,
	/// 0x04
	pub count: i32,
	/// 0x08
	#[hash(skip)]
	pub head: Option<OfferNodeRef>,
	/// 0x0c
	#[hash(skip)]
	pub tail: Option<OfferNodeRef>,
	/// The list's nodes, which only it points to.
	#[hash(skip)]
	pub nodes: NodeStore<OfferNode>,
}

// OfferList::delete relinks both neighbours before deleting the node.
// Follow head/next; tail/prev are the same chain in reverse.
impl Visit for OfferList {
	fn visit(&self, h: &mut Hasher<'_>) {
		h.fields(self);
		h.group("nodes", |h| {
			if self.count == 0 {
				return h.note(if self.head.is_some() {
					"list head with zero count"
				} else {
					"empty list"
				});
			}
			let mut node = self.head;
			for i in 0..self.count {
				let Some(at) = node.and_then(|n| self.nodes.get(n)) else {
					return h.note("unreadable list node");
				};
				h.at(i64::from(i), &at.item);
				node = at.next;
			}
		});
	}
}

// The players' records, as the keys of their `DataIO` slots: the player's
// index, and an espionage record's slot.
/// A player's LEAD record.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct PlayerAt(pub i32);
/// A player's CULT record (`culture`).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct CultureOf(pub i32);
/// A player's ESPN records: the diplomat's (slot 0) and the spy's (1), as
/// `Leader::espionage_record` takes them.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct EspionageOf {
	pub player: i32,
	pub slot: i32,
}

/// A player's culture: a record of its own, "CULT", of 0x1c to 0x2b, with
/// the base DataIO's vtable methods.
#[derive(Clone, Default, Fields)]
pub struct Culture {
	/// 0x00
	pub io: DataIOBase,
	/// 0x1c, of the RULE's culture levels (culture_add_turn)
	#[save(at = 0x1c)]
	pub level: i32,
	/// 0x20, the culture points, never below none
	#[save(at = 0x20)]
	pub total: i32,
	/// 0x24, its cities' culture of the last turn, never below none
	#[save(at = 0x24)]
	pub per_turn: i32,
	/// 0x28, the player; -1 from the constructor
	#[save(at = 0x28)]
	pub owner: i32,
}

pub const CULTURE_BLOCK: SavedRange = saved!(Culture, "level", "owner");

/// A player's espionage, of two kinds: a record of its own, "ESPN", of 0x1c
/// to 0x3b, the diplomat's (kind 1) and the spy's (2), with the mission it
/// runs; the two kinds' classes (`Diplomat`, `Spy`) are one
/// here, told apart by their vtables. Its constructor is not hand-written.
#[derive(Clone, Default, Fields)]
pub struct Espionage {
	/// 0x00
	pub io: DataIOBase,
	/// 0x1c, the player; -1 from the constructor
	#[save(at = 0x1c)]
	pub owner: i32,
	/// 0x20, of the mission's success, in percent
	#[save(at = 0x20)]
	pub chance: u8,
	/// 0x21
	#[save(at = 0x21)]
	pub chance_padding: [u8; 3],
	/// 0x24, an ESPN record
	#[save(at = 0x24)]
	pub mission: i32,
	/// 0x28, the constructor's argument: 1 or 2
	#[save(at = 0x28)]
	pub kind: i32,
	/// 0x2c, the mission's target, an id
	#[save(at = 0x2c)]
	pub city: i32,
	/// 0x30, its owner as the mission is set up
	#[save(at = 0x30)]
	pub city_owner: i32,
	/// 0x34, -1 from every start
	#[save(at = 0x34)]
	pub reserved_mission_arg: i32,
	/// 0x38, in gold
	#[save(at = 0x38)]
	pub cost: i32,
}

impl Espionage {
	/// The vtable's slot after DataIO's five: whether it can act (its
	/// owner's capital and diplomacy's tech, or its intelligence agency).
	pub const IS_AVAILABLE_SLOT: u32 = 0x14;
}

pub const ESPIONAGE_BLOCK: SavedRange = saved!(Espionage, "owner", "cost");

/// The research queue, `Queue_1K<int>`. Both `TechDisplay::select` and
/// `NetTechQueueChange` take this ring of 256 technology indices.
#[derive(Clone, Default, Fields)]
pub struct TechQueue {
	pub vtable: Vtable,
	/// 0x004
	pub changed: u8,
	/// 0x008, the first item's index
	pub start: i32,
	/// 0x00c
	pub count: i32,
	/// 0x010, the i'th of them at (start + i) % 256
	pub items: Array<i32, 256>,
}

/// A bucket of the hash table: a key and its value.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, Fields)]
pub struct PlayerHashBucket {
	pub key: i32,
	pub value: u32,
}

/// A hash table, not saved (C3X's Hash_Table), its base
/// (player_hash_base_vtable, with its destructor and pure slots) and the
/// hash (player_hash_vtable) one class: `buckets` holds {key, value} pairs,
/// which a look-up probes from the key's bucket up to the first empty
/// one. The player's holds the improvements its cities have
/// without building them (C3X's Auto_Improvements): a building's index for
/// all of them, (landmass + 1) * the building count + the index for those
/// on a landmass.
#[derive(Clone, Default, Fields)]
pub struct PlayerHash {
	pub vtable: Vtable,
	/// 0x04, bucket_count {key, value} pairs, or none; freed by the
	/// destructor
	#[hash(custom)]
	pub buckets: Option<Vec<PlayerHashBucket>>,
	/// 0x08
	pub count: i32,
	/// 0x0c
	pub bucket_count: i32,
	/// 0x10, 0x1f from the constructor
	pub mask: u32,
}

// PlayerHash owns its bucket array; only its allocation was in the stream,
// after the other fields.
impl Visit for PlayerHash {
	fn visit(&self, h: &mut Hasher<'_>) {
		h.fields(self);
		h.presence("buckets", self.buckets.is_some());
	}
}

impl PlayerHash {
	/// A bucket's bytes, its key first.
	pub const BUCKET_SIZE: u32 = 8;
}

/// What copy_custom_text sets: a custom leader's text, from
/// custom_leader_name to custom_adjective.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum CustomText {
	LeaderName,
	LeaderTitle,
	FormalName,
	Noun,
	Adjective,
}

/// A player, of a class with an abstract base: the base has all the fields
/// and the record functions, the class only overrides the virtual methods;
/// one class here. The record is the DataIO's block, 0x1c to 0x15b7, and
/// raw data after it: the lists, the arrays the pointers at 0x15dc to
/// 0x1618 hold, the three records of the culture and espionage, the
/// research goals and nine dwords. "Other" indexes another player.
#[derive(Default, Fields)]
pub struct Leader {
	/// 0x0000, "LEAD"; its vtable is the player's
	pub io: DataIOBase,
	/// 0x001c, the player's own index, 0 to 31
	#[save(at = 0x1c)]
	pub id: i32,
	/// 0x0020, a RACE record's index, -1 for none
	#[save(at = 0x20)]
	pub race: i32,
	/// 0x0024, 31 for the strongest player
	#[save(at = 0x24)]
	pub power_rank: i32,
	/// 0x0028, the points used for ranking and the power graph
	#[save(at = 0x28)]
	pub power: i32,
	/// 0x002c, a city's id, -1 for none
	#[save(at = 0x2c)]
	pub capital: i32,
	/// 0x0030, a DIFF record's index
	#[save(at = 0x30)]
	pub difficulty: i32,
	/// 0x0034, the AI's: when it is not above 0, it picks a government
	#[save(at = 0x34)]
	pub government_timer: i32,
	/// 0x0038, the RACE record's military leader the next great leader is
	/// named after
	#[save(at = 0x38)]
	pub next_military_leader: i32,
	/// 0x003c, the end turn checked by `Leader::isGoldenAgeActive`, or -1
	#[save(at = 0x3c)]
	pub golden_age_end: i32,
	/// 0x0040
	#[save(at = 0x40)]
	pub flags: u32,
	/// 0x0044, the treasury is gold_key + gold_rest
	#[save(at = 0x44)]
	pub gold_key: i32,
	/// 0x0048
	#[save(at = 0x48)]
	pub gold_rest: i32,
	/// 0x004c, the score that the Hall of Fame keeps, truncated
	#[save(at = 0x4c)]
	pub score: F32,
	/// 0x0050, one first-attack notification per barbarian tribe
	#[save(at = 0x50)]
	pub barbarian_attack_reported: Array<u8, { 0x9c - 0x50 }>,
	/// 0x009c, the turns of anarchy left (DOMESTICADVICEANARCHY says them);
	/// added to government_timer
	#[save(at = 0x9c)]
	pub anarchy_turns: i32,
	/// 0x00a0, a GOVT record's index
	#[save(at = 0xa0)]
	pub government: i32,
	/// 0x00a4, mobilization status checked by `Leader::canChangeMobilization`
	#[save(at = 0xa4)]
	pub mobilized: i32,
	/// 0x00a8, incremented by `Leader::setNowHeSawTile` for newly seen tiles
	#[save(at = 0xa8)]
	pub tiles_discovered: i32,
	/// 0x00ac, the TECH_ACQUIRED popup (0x005625d0). The Great Library
	/// (0x00562380) can set both civilization nouns. A deal (0x00502d90) or
	/// theft (0x005a9390) sets the first and clears the second. Each writer
	/// copies through the noun's NUL.
	#[save(at = 0xac)]
	pub tech_acquired_pending: u8,
	/// 0x00ad
	#[save(at = 0xad)]
	pub tech_acquired_first_source: FixedString<32>,
	/// 0x00cd
	#[save(at = 0xcd)]
	pub tech_acquired_second_source: FixedString<32>,
	/// 0x00f0, -1 when clear
	#[save(at = 0xf0)]
	pub acquired_tech: i32,
	/// 0x00f4
	#[save(at = 0xf4)]
	pub era: i32,
	/// 0x00f8
	#[save(at = 0xf8)]
	pub research_bulbs: i32,
	/// 0x00fc, a TECH record's index, or -1
	#[save(at = 0xfc)]
	pub research: i32,
	/// 0x0100, reset by `Leader::setResearching` and advanced by `techUpkeep`
	#[save(at = 0x100)]
	pub research_turns: i32,
	/// 0x0104, the future techs learned, a part of the score
	/// (score::turn_score)
	#[save(at = 0x104)]
	pub future_techs: i32,
	/// 0x0108, units by AI strategy; saves before minor 1 have 18
	#[save(at = 0x108)]
	pub units_by_strategy: [i16; 32],
	/// 0x0148, the units its cities build, by AI strategy
	/// (city_set_production adds a unit order's); saves before minor 1 have
	/// 18
	#[save(at = 0x148)]
	pub units_in_production: [i16; 32],
	/// 0x0188, its units of a type with ability 0x12 (an army's), which a
	/// spawn counts (player_spawn_unit)
	#[save(at = 0x188)]
	pub army_count: i16,
	/// 0x018c
	#[save(at = 0x18c)]
	pub unit_count: i32,
	/// 0x0190
	#[save(at = 0x190)]
	pub military_unit_count: i32,
	/// 0x0194
	#[save(at = 0x194)]
	pub city_count: i32,
	/// 0x0198, which a colony's removal lowers
	#[save(at = 0x198)]
	pub colony_count: i32,
	/// 0x019c, of the arrays at 0x1600 to 0x1610
	#[save(at = 0x19c)]
	pub landmass_count: i32,
	/// 0x01a0, the techs it knows: one more for each it is given
	/// (`crate::player::player_techs`)
	#[save(at = 0x1a0)]
	pub tech_count: i32,
	/// 0x01a4, in tenths
	#[save(at = 0x1a4)]
	pub luxury_rate: i32,
	/// 0x01a8
	#[save(at = 0x1a8)]
	pub science_rate: i32,
	/// 0x01ac
	#[save(at = 0x1ac)]
	pub tax_rate: i32,
	/// 0x01b0, by other
	#[save(at = 0x1b0)]
	pub relations: [[i32; 19]; 32],
	/// 0x0b30, turns before the AI initiates contact again
	#[save(at = 0xb30)]
	pub contact_cooldown: [i32; 32],
	/// 0x0bb0, delays peace talks at war and war plans at peace
	#[save(at = 0xbb0)]
	pub war_peace_cooldown: [i32; 32],
	/// 0x0c30, how much the AI can still concede to each player's demands
	#[save(at = 0xc30)]
	pub demand_budget: [i32; 32],
	/// 0x0cb0, negative values give war happiness
	#[save(at = 0xcb0)]
	pub war_weariness_by_player: [i32; 32],
	/// 0x0d30, by other: not 0 when at war
	#[save(at = 0xd30)]
	pub at_war: [u8; 32],
	/// 0x0d50, by other: an embassy with it
	#[save(at = 0xd50)]
	pub embassy: [u8; 32],
	/// 0x0d70, by other: a spy planted with it
	#[save(at = 0xd70)]
	pub spy: [u8; 32],
	/// 0x0d90, another planting attempt fails until the flag clears
	#[save(at = 0xd90)]
	pub spy_planting_failed: [u8; 32],
	/// 0x0db0, accumulated threat from each player's units in our territory
	#[save(at = 0xdb0)]
	pub intruder_threat: [i32; 32],
	/// 0x0e30, indexed by the player receiving the payment
	#[save(at = 0xe30)]
	pub gold_per_turn_paid: [i32; 32],
	/// 0x0eb0, by other: Player's contact bits
	#[save(at = 0xeb0)]
	pub contact: [u32; 32],
	/// 0x0f30, by other: bits, 2 a right of passage [community: C3X's]
	#[save(at = 0xf30)]
	pub treaties: [u32; 32],
	/// 0x0fb0, by enemy: bit p, an alliance with p against it
	#[save(at = 0xfb0)]
	pub alliances: [u32; 32],
	/// 0x1030, by target: bit p, an embargo with p against it
	#[save(at = 0x1030)]
	pub embargoes: [u32; 32],
	/// 0x10b0, the production queue the city screen copies from a city
	/// (Shift+Q) and sets in another (Q): nine orders, those past the copied
	/// ones of type 0 (City::nothing).
	#[save(at = 0x10b0)]
	pub kept_queue: [CityOrder; 9],
	/// 0x10f8, its colours, a scheme of player_palettes
	#[save(at = 0x10f8)]
	pub colour: i32,
	/// 0x10fc, the new game's screen's custom leader and civilization
	/// (NewGame's leader_name to custom_leader_marker, copied as one block); a player
	/// whose leader's name is set has them instead of its civilization's.
	#[save(at = 0x10fc)]
	pub custom_leader_name: FixedString<0x20>,
	/// 0x111c
	#[save(at = 0x111c)]
	pub custom_leader_title: FixedString<0x18>,
	/// 0x1134
	#[save(at = 0x1134)]
	pub custom_formal_name: FixedString<0x28>,
	/// 0x115c, the civilization's noun where it is set
	#[save(at = 0x115c)]
	pub custom_noun: FixedString<0x28>,
	/// 0x1184, and its adjective
	#[save(at = 0x1184)]
	pub custom_adjective: FixedString<0x28>,
	/// 0x11ac, the leader's gender where custom_leader_name is set
	#[save(at = 0x11ac)]
	pub custom_gender: i32,
	/// 0x11b0, NewGame's custom_leader_marker
	#[save(at = 0x11b0)]
	pub custom_leader_marker: i32,
	/// 0x11b4, whether the arrays at 0x15dc to 0x15fc, 0x1614 and 0x1618 are
	#[save(at = 0x11b4)]
	pub arrays_allocated: u8,
	/// 0x11b5, the player that ended it (players::check_elimination); -1
	/// from the constructor
	#[save(at = 0x11b5)]
	pub destroyed_by: i8,
	/// 0x11b8, the averages of the score's parts: happy citizens, content,
	/// territory, future techs
	#[save(at = 0x11b8)]
	pub score_parts: [F32; 4],
	/// 0x11c8, as players_airbase_count
	#[save(at = 0x11c8)]
	pub airbase_count: i32,
	/// 0x11cc, [0] the victory points (the score where Game::flags has
	/// 0x26000, the Hall of Fame's), [1] flag units owed, [2] the victory
	/// locations' share of [0]
	#[save(at = 0x11cc)]
	pub victory_points: [i32; 4],
	/// 0x11dc, as players_radar_tower_count
	#[save(at = 0x11dc)]
	pub radar_tower_count: i32,
	/// 0x11e0, as players_outpost_count
	#[save(at = 0x11e0)]
	pub outpost_count: i32,
	/// 0x11e4, by other: it has accepted their deal in a hotseat game
	#[save(at = 0x11e4)]
	pub hotseat_accepted: [u8; 32],
	/// 0x1204, multiplayer password, occupying the 260 bytes before the city-name cursor.
	#[save(at = 0x1204)]
	pub password: FixedString<0x104>,
	/// 0x1308, the index in its civilization's list of city names the next
	/// name starts from
	#[save(at = 0x1308)]
	pub next_city_name: i32,
	/// 0x130c
	#[save(at = 0x130c)]
	pub repeat_unit_production: u8,
	/// 0x130d, what an AI has for a person of a hotseat game, by the AI's
	/// id, which the person meets at the start of their turn
	/// (`crate::ai::ai_offers`): a deal to open the diplomacy screen with
	/// (its message, argument and the AI's id, with its flags as the screen
	/// takes them, its two lists of offers in hotseat_their_offers and hotseat_our_offers)
	/// and a greeting of a kind.
	#[save(at = 0x130d)]
	pub deal_waiting: [u8; 32],
	/// 0x1330, -1 from the constructor
	#[save(at = 0x1330)]
	pub deal_message: [i32; 32],
	/// 0x13b0, -1
	#[save(at = 0x13b0)]
	pub deal_arg: [i32; 32],
	/// 0x1430, -1
	#[save(at = 0x1430)]
	pub deal_from: [i32; 32],
	/// 0x14b0
	#[save(at = 0x14b0)]
	pub deal_no_audience: [u8; 32],
	/// 0x14d0
	#[save(at = 0x14d0)]
	pub deal_meeting: [u8; 32],
	/// 0x14f0
	#[save(at = 0x14f0)]
	pub deal_their_proposal: [u8; 32],
	/// 0x1510
	#[save(at = 0x1510)]
	pub contact_waiting: [u8; 32],
	/// 0x1530, -1: 0 a meeting, 1 a threat, 2 a warning; the last field of
	/// saves before major 0x16
	#[save(at = 0x1530)]
	pub contact_kind: [i32; 32],
	/// 0x15b0, Leader::current_record_version as written
	#[save(at = 0x15b0)]
	pub record_version: i32,
	/// 0x15b4, the cities others took from it or razed (a capture counts
	/// them); the block's last field
	#[save(at = 0x15b4)]
	pub cities_lost: i32,
	/// 0x15b8, wonders, kills, advances, and conquests, saved separately since version 1
	pub victory_points_by_source: [i32; 4],
	/// 0x15c8, 1 once another takes its capital, less 1 after its cities'
	/// turns; from version 2
	pub capital_loss_turns: i32,
	/// 0x15cc, the player that took its capital last; -1 from the
	/// constructor; from version 2
	pub capital_taker: i32,
	/// 0x15d0, bit 0 in a scientific age (trigger_age_of_science); the constructor
	/// clears it; from version 3
	pub age_flags: u32,
	/// 0x15d4, the scientific age's last turn; from version 3
	pub science_age_end: i32,
	/// 0x15d8, from version 4: the RACE record's scientific leader the next
	/// is named after
	pub next_scientific_leader: i32,
	/// 0x15dc, by BLDG record
	#[hash(custom)]
	pub building_counts: Option<Vec<i16>>,
	/// 0x15e0, by BLDG record
	#[hash(custom)]
	pub improvements_ordered: Option<Vec<i16>>,
	/// 0x15e4, by BLDG record
	#[hash(custom)]
	pub improvement_weights: Option<Vec<i16>>,
	/// 0x15e8, by BLDG record, -1 from the allocation: the id of the city
	/// that has the small wonder
	#[hash(custom)]
	pub small_wonder_cities: Option<Vec<i32>>,
	/// 0x15ec, by BLDG record: 1 once one of its cities can build the small
	/// wonder (city_do_upkeep)
	#[hash(custom)]
	pub small_wonders_announced: Option<Vec<u8>>,
	/// 0x15f0, by PRTO record
	#[hash(custom)]
	pub unit_type_counts: Option<Vec<i16>>,
	/// 0x15f4, by PRTO record
	#[hash(custom)]
	pub units_ordered: Option<Vec<i16>>,
	/// 0x15f8, by PRTO record
	#[hash(custom)]
	pub unit_weights: Option<Vec<i16>>,
	/// 0x15fc, its count of each spaceship part (Rules::spaceship_part_count),
	/// lost with its capital
	#[hash(custom)]
	pub spaceship_parts: Option<Vec<i16>>,
	/// 0x1600, threats and attack targets on each landmass
	#[hash(custom)]
	pub landmass_flags: Option<Vec<i32>>,
	/// 0x1604, exploration exhausted by landmass and sea travel capability
	#[hash(custom)]
	pub exploration_flags: Option<Vec<i32>>,
	/// 0x1608, preferred target city ID or -1, cleared when the city changes hands
	#[hash(custom)]
	pub target_city_by_landmass: Option<Vec<i32>>,
	/// 0x160c, weakest enemy city ID or -1, even when another city is preferred
	#[hash(custom)]
	pub weakest_target_by_landmass: Option<Vec<i32>>,
	/// 0x1610, by landmass
	#[hash(custom)]
	pub cities_on_landmass: Option<Vec<i32>>,
	/// 0x1614, by GOOD record, 32 players and 3 bytes each: the resources
	/// traded
	#[hash(custom)]
	pub resource_trades: Option<Vec<u8>>,
	/// 0x1618, by GOOD record: its spare copies of the resource
	#[hash(custom)]
	pub spare_resources: Option<Vec<u8>>,
	/// 0x161c, by other: the deals with it
	pub active_deals: [OfferList; 32],
	/// 0x181c
	pub culture: Culture,
	/// 0x1848, kind 1: the original's array of two espionages, its slots
	/// made as the two kinds, each a class of its own.
	pub diplomat_espionage: Espionage,
	/// 0x1884, kind 2
	pub spy_espionage: Espionage,
	/// 0x18c0, the science advisor's queue of techs to research
	pub research_goals: TechQueue,
	/// 0x1cd0, the other player's side of each queued deal, saved from minor 3 on
	pub hotseat_their_offers: [OfferList; 32],
	/// 0x1ed0, this player's side of each queued deal, saved from minor 6 on
	pub hotseat_our_offers: [OfferList; 32],
	/// 0x20d0, not saved
	pub hash: PlayerHash,
}

impl Visit for Leader {
	fn visit(&self, h: &mut Hasher<'_>) {
		h.fields(self);
		let counts = *h.context::<WalkCounts>();
		// allocate_arrays/free_arrays delimit the scenario arrays. The five
		// landmass arrays have a separate allocation and release cycle.
		if self.arrays_allocated != 0 {
			let buildings = i64::from(counts.building_count);
			let unit_types = i64::from(counts.unit_type_count);
			let resources = i64::from(counts.resource_count);
			h.array(
				"building_counts",
				self.building_counts.as_deref(),
				buildings,
			);
			h.array(
				"improvements_ordered",
				self.improvements_ordered.as_deref(),
				buildings,
			);
			h.array(
				"improvement_weights",
				self.improvement_weights.as_deref(),
				buildings,
			);
			h.array(
				"small_wonder_cities",
				self.small_wonder_cities.as_deref(),
				buildings,
			);
			h.array(
				"small_wonders_announced",
				self.small_wonders_announced.as_deref(),
				buildings,
			);
			h.array(
				"unit_type_counts",
				self.unit_type_counts.as_deref(),
				unit_types,
			);
			h.array("units_ordered", self.units_ordered.as_deref(), unit_types);
			h.array("unit_weights", self.unit_weights.as_deref(), unit_types);
			h.array(
				"spaceship_parts",
				self.spaceship_parts.as_deref(),
				i64::from(counts.spaceship_part_count),
			);
			h.array(
				"resource_trades",
				self.resource_trades.as_deref(),
				resources * i64::from(Leader::COUNT) * 3,
			);
			h.array(
				"spare_resources",
				self.spare_resources.as_deref(),
				resources,
			);
		}
		let landmasses = i64::from(self.landmass_count);
		h.array("landmass_flags", self.landmass_flags.as_deref(), landmasses);
		h.array(
			"exploration_flags",
			self.exploration_flags.as_deref(),
			landmasses,
		);
		h.array(
			"target_city_by_landmass",
			self.target_city_by_landmass.as_deref(),
			landmasses,
		);
		h.array(
			"weakest_target_by_landmass",
			self.weakest_target_by_landmass.as_deref(),
			landmasses,
		);
		h.array(
			"cities_on_landmass",
			self.cities_on_landmass.as_deref(),
			landmasses,
		);
	}
}

impl Leader {
	// The scenario sets locked alliances. They also satisfy pact checks.
	pub const TREATY_PACT: u32 = 1;
	pub const TREATY_PASSAGE: u32 = 2;
	pub const TREATY_LOCKED_ALLIANCE: u32 = 4;

	// Combat achievements in `flags` that unlock small wonders.
	pub const VICTORIOUS_ARMY: u32 = 1;
	pub const VICTORIOUS_ELITE_SHIP: u32 = 0x100;
	/// A bit of `flags`: the person has seen the plague's popup
	/// (VERBOSE_PLAGUE), after which a city's plague is told by a summary
	/// (City::pop_plague).
	pub const PLAGUE_POPUP_SHOWN: u32 = 0x200;
	/// The record version the game writes; reading a record before major
	/// 0x16 leaves it 0. From version 1 on, the record ends with more dwords.
	pub const CURRENT_RECORD_VERSION: i32 = 4;
	pub const COUNT: u32 = 32;

	// Indices in relations[other], as remembered by this player. Most
	// counters decay each turn, so they are not lifetime totals.
	pub const WARS_DECLARED_ON_US: u32 = 0;
	pub const DEALS_BROKEN: u32 = 1;
	/// Military alliances and mutual protection pacts broken by a separate peace.
	pub const MILITARY_PACTS_BROKEN: u32 = 2;
	/// Wars declared with the aggressor's units already in our territory.
	pub const PASSAGE_VIOLATIONS: u32 = 3;
	pub const SPIES_CAUGHT: u32 = 4;
	/// Attacks in or near our territory.
	pub const INCIDENTS: u32 = 5;
	pub const TRIBUTE_DEMANDED: u32 = 6;
	pub const TRIBUTE_PAID: u32 = 7;
	pub const TRIBUTE_REFUSED: u32 = 8;
	pub const GIFT_VALUE: u32 = 9;
	pub const TRADES: u32 = 10;
	pub const NUCLEAR_STRIKES_SUFFERED: u32 = 11;
	pub const NUCLEAR_STRIKES_WITNESSED: u32 = 12;
	/// Attacks and captures by it (player_count_aggression), halved at
	/// peace.
	pub const AGGRESSION: u32 = 13;
	/// The same this turn: cleared at peace and at each turn's start.
	pub const AGGRESSION_NOW: u32 = 14;
	/// Our cities that wanted to join the other player and were turned away.
	pub const CITY_CONVERSIONS_REFUSED: u32 = 15;
	/// Cities the other player abandoned with a majority of our citizens.
	pub const ABANDONED_CITIES: u32 = 16;
	/// Both units and citizens of our nationality lost under the other player's control.
	pub const NATIONALS_LOST: u32 = 17;
	/// The AI's threats over its units in this territory (0x00438370).
	pub const BORDER_THREATS: u32 = 18;

	// Bits of `contact`.
	/// The AIs negotiate only with players they have it with.
	pub const HAS_CONTACT: u32 = 1 << 0;
	/// Contact with a new civilization schedules the AI's first meeting.
	pub const FIRST_MEETING_PENDING: u32 = 1 << 1;
	/// It plots war against the other (players::ai_declare_war).
	pub const WAR_PLOTTED: u32 = 1 << 5;
	/// It sees the other's invisible units as its own do (C3X's
	/// LCF_HAVE_MILITARY_MAP).
	pub const MILITARY_MAP: u32 = 1 << 6;

	// The vtable's slots (thiscall), named where their code says what they
	// do. The base's vtable has the first five and _purecall for the others.
	/// (flags)
	pub const SCALAR_DELETING_DESTRUCTOR: u32 = 0x00;
	/// (write, bytes), DataIO's
	pub const SERIALIZE: u32 = 0x04;
	/// (bytes) -> the bytes written, or 0
	pub const WRITE_SLOT: u32 = 0x08;
	/// (bytes) -> the bytes read, or 0
	pub const READ_SLOT: u32 = 0x0c;
	/// () -> the record's bytes
	pub const RECORD_SIZE_SLOT: u32 = 0x10;
	/// `LeaderAI::AI_convertCity`
	/// (city) -> bool (players::ai_convert_city)
	pub const AI_CONVERT_CITY_SLOT: u32 = 0x14;
	/// `LeaderAI::AI_razeCity`
	/// (city) -> bool (players::ai_raze_city)
	pub const AI_RAZE_CITY_SLOT: u32 = 0x18;
	/// `LeaderAI::AI_bestGov`
	/// () -> the GOVT the AI would pick, of those it has the tech for
	pub const AI_BEST_GOVERNMENT_SLOT: u32 = 0x1c;
	/// `LeaderAI::AI_revolution`
	/// (): picks one through ai_best_government when government_timer is out
	pub const AI_REVOLUTION_SLOT: u32 = 0x20;
	/// `LeaderAI::AI_revolutionUpkeep`
	/// (): counts government_timer down, or a draw calls ai_revolution
	pub const AI_REVOLUTION_UPKEEP_SLOT: u32 = 0x24;
	/// `LeaderAI::AI_mobilizationUpkeep`
	/// (): mobilized where its foes on its capital's landmass are aggressive
	pub const AI_MOBILIZATION_UPKEEP_SLOT: u32 = 0x28;
	/// `LeaderAI::AI_rateUpkeep`
	/// (): the AI's rates, a tenth at a time (players::ai_rate_upkeep)
	pub const AI_RATE_UPKEEP_SLOT: u32 = 0x2c;
	/// `LeaderAI::AI_espionageUpkeep`
	/// (): its embassies, spies and missions (players::ai_espionage_upkeep)
	pub const AI_ESPIONAGE_UPKEEP_SLOT: u32 = 0x30;
	/// `LeaderAI::AI_pickUnitToDisband`
	/// () -> the unit it would disband first, or none
	/// (players::ai_pick_unit_to_disband)
	pub const AI_PICK_UNIT_TO_DISBAND_SLOT: u32 = 0x34;
	/// `LeaderAI::AI_cancelDealWithAI`
	/// (theirs, mine, other) -> bool: a deal's headers (players::ai_cancel_deal_with_ai)
	pub const AI_CANCEL_DEAL_WITH_AI_SLOT: u32 = 0x38;
	/// `LeaderAI::AI_unitsUpkeep`
	/// (): its units woken, disbanded and upgraded (players::ai_units_upkeep)
	pub const AI_UNITS_UPKEEP_SLOT: u32 = 0x3c;
	/// `LeaderAI::AI_diploUpkeep`
	/// (): Leader::ai_diplomacy_upkeep
	pub const AI_DIPLOMACY_UPKEEP_SLOT: u32 = 0x40;
	/// `LeaderAI::AI_updateStrategy`
	/// (targets): its landmasses' threats and targets
	/// (players::ai_update_strategy)
	pub const AI_UPDATE_STRATEGY_SLOT: u32 = 0x44;
	/// `LeaderAI::AI_prepareForWar`
	/// (): each of its cities' ai_prepare_for_war (players::ai_prepare_for_war)
	pub const AI_PREPARE_FOR_WAR_SLOT: u32 = 0x48;
	/// `LeaderAI::AI_leastDefendedCity`
	/// (landmass) -> the id of its foes' weakest city on it, or -1
	/// (players::ai_least_defended_city)
	pub const AI_LEAST_DEFENDED_CITY_SLOT: u32 = 0x4c;
	/// `LeaderAI::AI_bestMilitaryLandUnit`
	/// () -> the best land unit type this player has and can build, or -1
	pub const AI_BEST_MILITARY_LAND_UNIT_SLOT: u32 = 0x50;
	/// `LeaderAI::AI_techVal`
	/// (tech, ai, noise) -> the AI's value of the tech (Leader::ai_tech_value)
	pub const AI_TECH_VALUE_SLOT: u32 = 0x54;
	/// `LeaderAI::AI_chooseNewTech`
	/// (a) -> the tech of the highest ai_tech_value(tech, 1, a) it can research
	pub const AI_CHOOSE_NEW_TECH_SLOT: u32 = 0x58;
	/// `LeaderAI::AI_mapVal`
	/// (other, own_territory) -> the value of other's map to it
	pub const AI_MAP_VALUE_SLOT: u32 = 0x5c;
	/// `LeaderAI::AI_moveUnits`
	/// (first): its units' standing orders (players::ai_move_units)
	pub const AI_MOVE_UNITS_SLOT: u32 = 0x60;
	/// `LeaderAI::AI_pickTechToSteal`
	/// (other) -> the tech of other's it values most and can research
	pub const AI_PICK_TECH_TO_STEAL_SLOT: u32 = 0x64;
	/// `LeaderAI::AI_pickCityToInitiatePropaganda`
	/// (target) -> the city to target with propaganda, or -1
	pub const AI_PICK_CITY_TO_INITIATE_PROPAGANDA_SLOT: u32 = 0x68;
	/// `LeaderAI::AI_pickCityToSabotageProduction`
	/// (target) -> the city whose production to sabotage, or -1
	pub const AI_PICK_CITY_TO_SABOTAGE_PRODUCTION_SLOT: u32 = 0x6c;
	/// `LeaderAI::AI_dealUpkeep`
	/// (): the items of its deals whose turn has come end, and are offered
	/// again
	pub const AI_DEAL_UPKEEP_SLOT: u32 = 0x70;
	/// `LeaderAI::AI_firstContact`
	/// (other, propose): the meeting its contact's bit 2 asks for
	pub const AI_FIRST_CONTACT_SLOT: u32 = 0x74;
	/// `LeaderAI::AI_makeDiploDealsWithAI`
	/// (other): its treaties with other
	pub const AI_MAKE_DIPLOMATIC_DEALS_WITH_AI_SLOT: u32 = 0x78;
	/// `LeaderAI::AI_makeTradeDealsWithAI`
	/// (other)
	pub const AI_MAKE_TRADE_DEALS_WITH_SLOT: u32 = 0x7c;
	/// `LeaderAI::AI_makeTradeDealsWithAI`
	/// (): ai_make_trade_deals_with each AI in contact
	pub const AI_MAKE_TRADE_DEALS_WITH_AI_SLOT: u32 = 0x80;
	/// `LeaderAI::AI_angerAt`
	/// (other, alone) -> its hostility toward other (Leader::ai_anger_at)
	pub const AI_ANGER_AT_SLOT: u32 = 0x84;
	/// `LeaderAI::AI_angerAtLevel`
	/// (other, alone) -> 0 to 4, from ai_anger_at and the map's size
	pub const AI_ANGER_AT_LEVEL_SLOT: u32 = 0x88;
	/// `LeaderAI::AI_isPissedOffAt`
	/// (other) -> whether other's provocation brings war
	pub const AI_IS_PISSED_OFF_AT_SLOT: u32 = 0x8c;
	/// `LeaderAI::AI_giveTribute`
	/// (other, amount) -> bool: demand_budget[other] += amount if it stays
	/// above 0
	pub const AI_GIVE_TRIBUTE_SLOT: u32 = 0x90;
	/// `LeaderAI::AI_considerOffer`
	/// (10 arguments) -> the AI's answer to a deal (players::consider_trade)
	pub const AI_CONSIDER_OFFER_SLOT: u32 = 0x94;
	/// `LeaderAI::AI_minTurnsBeforePeace`
	/// (other) -> 8 * the mean of relations' first fields both ways
	pub const AI_MIN_TURNS_BEFORE_PEACE_SLOT: u32 = 0x98;
	/// `LeaderAI::AI_minTurnsBeforeWar`
	/// () -> the wait after making peace, in turns
	pub const AI_MIN_TURNS_BEFORE_WAR_SLOT: u32 = 0x9c;
	/// `LeaderAI::AI_LockedAlliancePeace`
	/// (other): in a scenario of alliances, peace between alliances at war
	pub const AI_LOCKED_ALLIANCE_PEACE_SLOT: u32 = 0xa0;
	/// `LeaderAI::TechPermissible`
	/// (tech, other) -> bool: player_would_trade_tech (0x00437f80)
	pub const TECH_PERMISSIBLE_SLOT: u32 = 0xa4;
	/// `LeaderAI::AI_getRacialRelationship`
	/// (other): compares the RACE records' 0x960
	pub const AI_RACIAL_RELATIONSHIP_SLOT: u32 = 0xa8;
	pub const SLOT_COUNT: u32 = 0xac / 4;
	pub const BASE_SLOT_COUNT: u32 = 0xa4 / 4;

	pub fn is_at_war_with(&self, other: u32) -> bool {
		self.at_war[other as usize] != 0
	}

	/// The treasury, gold_key + gold_rest.
	pub fn treasury(&self) -> i32 {
		self.gold_key + self.gold_rest
	}

	/// An espionage record by its slot: the diplomat's (0) or the spy's
	/// (1).
	pub fn espionage_record(&mut self, k: i32) -> &mut Espionage {
		if k == 0 {
			&mut self.diplomat_espionage
		} else {
			&mut self.spy_espionage
		}
	}
}

/// A node taken out of its list's chain, as the original's code does it
/// inline wherever it removes one: its neighbours joined, or the list's
/// ends moved.
pub mod offer_list {
	use super::{OfferList, OfferNodeRef};

	pub fn unlink(list: &mut OfferList, node: OfferNodeRef) {
		let (next, prev) = (list.nodes[node].next, list.nodes[node].prev);
		if let Some(prev) = prev {
			list.nodes[prev].next = next;
			match next {
				Some(next) => list.nodes[next].prev = Some(prev),
				None => list.tail = Some(prev),
			}
		} else if let Some(next) = next {
			list.nodes[next].prev = None;
			list.head = Some(next);
		} else {
			list.head = None;
			list.tail = None;
		}
	}
}
