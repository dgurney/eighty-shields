//! The players, 32 of them in a static array, which the community calls
//! Leader. Not to be confused with the scenario's LEAD records
//! (biq::Leader), from which a game's players are set up. The constructor
//! and the saved record's write, read and size are
//! `crate::player::player`'s.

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

pub type TripleNodeRef = Handle<TripleNode>;

/// A node of a TripleList: three dwords, linked both ways. The list keeps
/// its nodes (`TripleList::nodes`), and the links are handles into them.
#[derive(Clone, Copy, Debug, Default, Fields)]
#[save(none)]
pub struct TripleNode {
	pub vtable: Vtable,
	/// 0x04
	pub item: [i32; 3],
	/// 0x10
	#[hash(skip)]
	pub next: Option<TripleNodeRef>,
	/// 0x14
	#[hash(skip)]
	pub prev: Option<TripleNodeRef>,
}

/// A list of three-dword items, of which a player has three arrays of 32,
/// one list per other player; its methods are hand-written (triple_list
/// below).
#[derive(Clone, Debug, Default, Fields)]
#[hash(custom)]
pub struct TripleList {
	pub vtable: Vtable,
	/// 0x04
	pub count: i32,
	/// 0x08
	#[hash(skip)]
	pub head: Option<TripleNodeRef>,
	/// 0x0c
	#[hash(skip)]
	pub tail: Option<TripleNodeRef>,
	/// The list's nodes, which only it points to.
	#[hash(skip)]
	pub nodes: NodeStore<TripleNode>,
}

// TripleList::remove relinks both neighbours before deleting the node.
// Follow head/next; tail/prev are the same chain in reverse.
impl Visit for TripleList {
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
/// `Player::espionage_record` takes them.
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

pub const culture_block: SavedRange = saved!(Culture, "level", "owner");

/// A player's espionage, of two kinds: a record of its own, "ESPN", of 0x1c
/// to 0x3b, the diplomat's (kind 1) and the spy's (2), with the mission it
/// runs; the two kinds' classes (DiplomatEspionage, SpyEspionage) are one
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
	pub unknown_21: [u8; 3],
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
	pub unknown_34: i32,
	/// 0x38, in gold
	#[save(at = 0x38)]
	pub cost: i32,
}

impl Espionage {
	/// The vtable's slot after DataIO's five: whether it can act (its
	/// owner's capital and diplomacy's tech, or its intelligence agency).
	pub const can_act: u32 = 0x14;
}

pub const espionage_block: SavedRange = saved!(Espionage, "owner", "cost");

/// A queue of up to 256 dwords in a ring; its methods are not identified.
#[derive(Clone, Default, Fields)]
pub struct Ring {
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
/// which a look-up probes from the slot key_index gives, one after another
/// round to it. The player's holds the improvements its cities have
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
	pub const bucket_size: u32 = 8;
}

/// What copy_custom_text sets: a custom leader's text, from
/// custom_leader_name to custom_adjective.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum CustomText {
	leader_name,
	leader_title,
	formal_name,
	noun,
	adjective,
}

/// A player, of a class with an abstract base: the base has all the fields
/// and the record functions, the class only overrides the virtual methods;
/// one class here. The record is the DataIO's block, 0x1c to 0x15b7, and
/// raw data after it: the lists, the arrays the pointers at 0x15dc to
/// 0x1618 hold, the three records of the culture and espionage, the
/// research goals and nine dwords. "Other" indexes another player.
#[derive(Default, Fields)]
pub struct Player {
	/// 0x0000, "LEAD"; its vtable is the player's
	pub io: DataIOBase,
	/// 0x001c, the player's own index, 0 to 31
	#[save(at = 0x1c)]
	pub id: i32,
	/// 0x0020, a RACE record's index, -1 for none
	#[save(at = 0x20)]
	pub race: i32,
	/// 0x0024, compared with 0x1f [guess: power rank]
	#[save(at = 0x24)]
	pub unknown_24: i32,
	/// 0x0028
	#[save(at = 0x28)]
	pub unknown_28: i32,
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
	/// 0x003c, a turn, or -1 [guess]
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
	/// 0x0050, bytes set when a barbarian attack is reported [guess]
	#[save(at = 0x50)]
	pub unknown_50: Array<u8, { 0x9c - 0x50 }>,
	/// 0x009c, the turns of anarchy left (DOMESTICADVICEANARCHY says them);
	/// added to government_timer
	#[save(at = 0x9c)]
	pub anarchy_turns: i32,
	/// 0x00a0, a GOVT record's index
	#[save(at = 0xa0)]
	pub government: i32,
	/// 0x00a4 [guess]
	#[save(at = 0xa4)]
	pub mobilized: i32,
	/// 0x00a8 [guess]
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
	/// 0x0100 [guess]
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
	/// 0x0b30, by other
	#[save(at = 0xb30)]
	pub unknown_b30: [i32; 32],
	/// 0x0bb0
	#[save(at = 0xbb0)]
	pub unknown_bb0: [i32; 32],
	/// 0x0c30
	#[save(at = 0xc30)]
	pub unknown_c30: [i32; 32],
	/// 0x0cb0, by other: the war weariness toward it [likely:
	/// players::war_weariness averages it]
	#[save(at = 0xcb0)]
	pub unknown_cb0: [i32; 32],
	/// 0x0d30, by other: not 0 when at war
	#[save(at = 0xd30)]
	pub at_war: [u8; 32],
	/// 0x0d50, by other: an embassy with it
	#[save(at = 0xd50)]
	pub embassy: [u8; 32],
	/// 0x0d70, by other: a spy planted with it
	#[save(at = 0xd70)]
	pub spy: [u8; 32],
	/// 0x0d90
	#[save(at = 0xd90)]
	pub unknown_d90: [u8; 32],
	/// 0x0db0
	#[save(at = 0xdb0)]
	pub unknown_db0: [i32; 32],
	/// 0x0e30, by other: the gold it pays the other a turn [likely: deals]
	#[save(at = 0xe30)]
	pub unknown_e30: [i32; 32],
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
	/// (NewGame's leader_name to unknown_198, copied as one block); a player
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
	/// 0x11b0, NewGame's unknown_198
	#[save(at = 0x11b0)]
	pub custom_198: i32,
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
	/// 0x1204, a multiplayer game's [guess: its length]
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
	/// takes them, its two lists of offers in hotseat_offers and lists_1ed0)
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
	/// 0x15b0, Player::current_record_version as written
	#[save(at = 0x15b0)]
	pub record_version: i32,
	/// 0x15b4, the cities others took from it or razed (a capture counts
	/// them); the block's last field
	#[save(at = 0x15b4)]
	pub cities_lost: i32,
	/// 0x15b8, saved after the block from record version 1
	pub unknown_15b8: [i32; 4],
	/// 0x15c8, 1 once another takes its capital, less 1 after its cities'
	/// turns; from version 2
	pub capital_loss_turns: i32,
	/// 0x15cc, the player that took its capital last; -1 from the
	/// constructor; from version 2
	pub capital_taker: i32,
	/// 0x15d0, bit 0 in a scientific age (set_science_age); the constructor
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
	/// 0x1600, by landmass
	#[hash(custom)]
	pub unknown_1600: Option<Vec<i32>>,
	/// 0x1604, by landmass
	#[hash(custom)]
	pub unknown_1604: Option<Vec<i32>>,
	/// 0x1608, by landmass, a city's id or -1 (a city that changes hands is
	/// cleared); -1 from the record's read
	#[hash(custom)]
	pub unknown_1608: Option<Vec<i32>>,
	/// 0x160c, by landmass, as unknown_1608
	#[hash(custom)]
	pub unknown_160c: Option<Vec<i32>>,
	/// 0x1610, by landmass
	#[hash(custom)]
	pub cities_on_landmass: Option<Vec<i32>>,
	/// 0x1614, by GOOD record, 32 players and 3 bytes each: the resources
	/// traded
	#[hash(custom)]
	pub unknown_1614: Option<Vec<u8>>,
	/// 0x1618, by GOOD record: its spare copies of the resource
	#[hash(custom)]
	pub spare_resources: Option<Vec<u8>>,
	/// 0x161c, by other: the deals with it
	pub lists: [TripleList; 32],
	/// 0x181c
	pub culture: Culture,
	/// 0x1848, kind 1: the original's array of two espionages, its slots
	/// made as the two kinds, each a class of its own.
	pub diplomat_espionage: Espionage,
	/// 0x1884, kind 2
	pub spy_espionage: Espionage,
	/// 0x18c0, the science advisor's queue of techs to research
	pub research_goals: Ring,
	/// 0x1cd0, by other: what it offers it in a hotseat game's deal; saved
	/// from minor 3 on
	pub hotseat_offers: [TripleList; 32],
	/// 0x1ed0, by other; saved from minor 6 on
	pub lists_1ed0: [TripleList; 32],
	/// 0x20d0, not saved
	pub hash: PlayerHash,
}

impl Visit for Player {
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
				"unknown_1614",
				self.unknown_1614.as_deref(),
				resources * i64::from(Player::count) * 3,
			);
			h.array(
				"spare_resources",
				self.spare_resources.as_deref(),
				resources,
			);
		}
		let landmasses = i64::from(self.landmass_count);
		h.array("unknown_1600", self.unknown_1600.as_deref(), landmasses);
		h.array("unknown_1604", self.unknown_1604.as_deref(), landmasses);
		h.array("unknown_1608", self.unknown_1608.as_deref(), landmasses);
		h.array("unknown_160c", self.unknown_160c.as_deref(), landmasses);
		h.array(
			"cities_on_landmass",
			self.cities_on_landmass.as_deref(),
			landmasses,
		);
	}
}

impl Player {
	/// A bit of `flags`: the person has seen the plague's popup
	/// (VERBOSE_PLAGUE), after which a city's plague is told by a summary
	/// (cities::catch_plague).
	pub const plague_popup_shown: u32 = 0x200;
	/// The record version the game writes; reading a record before major
	/// 0x16 leaves it 0. From version 1 on, the record ends with more dwords.
	pub const current_record_version: i32 = 4;
	pub const count: u32 = 32;

	// The relations' fields toward another player, named where what writes
	// them says what they count.
	/// Deals with it broken (0x00500830, 0x00503a10) [guess].
	pub const deals_broken: u32 = 1;
	/// Wars it declared with units in the other's territory
	/// (Leader_declare_war) [guess].
	pub const sneak_attacks: u32 = 3;
	/// Its attacks in the other's territory or near it
	/// (unit_may_declare_war, unit_attack_tile) [guess].
	pub const incidents: u32 = 5;
	/// Attacks and captures by it (player_count_aggression), halved at
	/// peace.
	pub const aggression: u32 = 13;
	/// The same this turn: cleared at peace and at each turn's start.
	pub const aggression_now: u32 = 14;
	/// The other's cities it abandoned whose citizens were most of this
	/// player's race (MainScreen::abandon_city).
	pub const abandoned_cities: u32 = 16;
	/// Units of this race lost to it (unit_despawn) [guess].
	pub const units_lost: u32 = 17;
	/// The AI's threats over its units in this territory (0x00438370).
	pub const threats: u32 = 18;

	// Bits of `contact`.
	/// The AIs negotiate only with players they have it with.
	pub const has_contact: u32 = 1 << 0;
	/// It plots war against the other (players::choose_war).
	pub const war_plotted: u32 = 1 << 5;
	/// It sees the other's invisible units as its own do (C3X's
	/// LCF_HAVE_MILITARY_MAP).
	pub const military_map: u32 = 1 << 6;

	// The vtable's slots (thiscall), named where their code says what they
	// do. The base's vtable has the first five and _purecall for the others.
	/// (flags)
	pub const scalar_deleting_destructor: u32 = 0x00;
	/// (write, bytes), DataIO's
	pub const serialize: u32 = 0x04;
	/// (bytes) -> the bytes written, or 0
	pub const write_slot: u32 = 0x08;
	/// (bytes) -> the bytes read, or 0
	pub const read_slot: u32 = 0x0c;
	/// () -> the record's bytes
	pub const record_size_slot: u32 = 0x10;
	/// (city) -> bool (players::accepts_converted_city)
	pub const accepts_converted_city_slot: u32 = 0x14;
	/// (city) -> bool (players::razes_captured_city)
	pub const razes_captured_city_slot: u32 = 0x18;
	/// () -> the GOVT the AI would pick, of those it has the tech for
	pub const best_government_slot: u32 = 0x1c;
	/// (): picks one through best_government when government_timer is out
	pub const update_government_slot: u32 = 0x20;
	/// (): counts government_timer down, or a draw calls update_government
	pub const consider_revolution_slot: u32 = 0x24;
	/// (): mobilized where its foes on its capital's landmass are aggressive
	pub const consider_mobilization_slot: u32 = 0x28;
	/// (): the AI's rates, a tenth at a time (players::balance_rates)
	pub const balance_rates_slot: u32 = 0x2c;
	/// (): its embassies, spies and missions (players::plan_espionage)
	pub const plan_espionage_slot: u32 = 0x30;
	/// () -> the unit it would disband first, or none
	/// (players::unit_to_disband)
	pub const unit_to_disband_slot: u32 = 0x34;
	/// (theirs, mine, other) -> bool: a deal's headers (players::deal_ends)
	pub const deal_ends_slot: u32 = 0x38;
	/// (): its units woken, disbanded and upgraded (players::review_units)
	pub const review_units_slot: u32 = 0x3c;
	/// (): players::begin_turn
	pub const begin_turn_slot: u32 = 0x40;
	/// (targets): its landmasses' threats and targets
	/// (players::recompute_landmasses)
	pub const recompute_landmasses_slot: u32 = 0x44;
	/// (): each of its cities' rush_unit (players::cities_rush_unit)
	pub const cities_rush_unit_slot: u32 = 0x48;
	/// (landmass) -> the id of its foes' weakest city on it, or -1
	/// (players::weakest_target_city)
	pub const weakest_target_city_slot: u32 = 0x4c;
	/// ()
	pub const slot_50: u32 = 0x50;
	/// (tech, ai, noise) -> the AI's value of the tech (players::tech_value)
	pub const tech_value_slot: u32 = 0x54;
	/// (a) -> the tech of the highest tech_value(tech, 1, a) it can research
	pub const choose_research_slot: u32 = 0x58;
	/// (other, own_territory) -> the value of other's map to it
	pub const map_value_slot: u32 = 0x5c;
	/// (first): its units' standing orders (players::run_unit_orders)
	pub const run_unit_orders_slot: u32 = 0x60;
	/// (other) -> the tech of other's it values most and can research
	pub const best_tech_from_slot: u32 = 0x64;
	/// (a)
	pub const slot_68: u32 = 0x68;
	/// (a)
	pub const slot_6c: u32 = 0x6c;
	/// (): the items of its deals whose turn has come end, and are offered
	/// again
	pub const expire_deals_slot: u32 = 0x70;
	/// (other, propose): the meeting its contact's bit 2 asks for
	pub const hold_meeting_slot: u32 = 0x74;
	/// (other): its treaties with other
	pub const propose_treaties_slot: u32 = 0x78;
	/// (other)
	pub const negotiate_with_slot: u32 = 0x7c;
	/// (): negotiate_with each AI in contact
	pub const negotiate_all_slot: u32 = 0x80;
	/// (other, alone) -> its hostility toward other (players::attitude_toward)
	pub const attitude_toward_slot: u32 = 0x84;
	/// (other, alone) -> 0 to 4, from attitude_toward and the map's size
	pub const mood_toward_slot: u32 = 0x88;
	/// (other) -> whether other's provocation brings war
	pub const roll_to_declare_war_slot: u32 = 0x8c;
	/// (other, amount) -> bool: unknown_c30[other] += amount if it stays
	/// above 0
	pub const would_yield_to_demand_slot: u32 = 0x90;
	/// (10 arguments) -> the AI's answer to a deal (players::consider_trade)
	pub const consider_trade_slot: u32 = 0x94;
	/// (other) -> 8 * the mean of relations' first fields both ways
	pub const relation_score_slot: u32 = 0x98;
	/// () -> 8
	pub const eight_slot: u32 = 0x9c;
	/// (other): in a scenario of alliances, peace between alliances at war
	pub const make_alliance_peace_slot: u32 = 0xa0;
	/// (tech, other) -> bool: player_would_trade_tech (0x00437f80)
	pub const would_trade_tech_slot: u32 = 0xa4;
	/// (other): compares the RACE records' 0x960
	pub const compare_races_slot: u32 = 0xa8;
	pub const slot_count: u32 = 0xac / 4;
	pub const base_slot_count: u32 = 0xa4 / 4;

	/// Whether it is at war with another player: none past the players,
	/// which only an edited save gives a tile's territory or holder, where
	/// the original reads past the array.
	pub fn is_at_war_with(&self, other: u32) -> bool {
		self.at_war
			.get(other as i32 as usize)
			.is_some_and(|&w| w != 0)
	}

	/// The treasury, gold_key + gold_rest.
	pub fn treasury(&self) -> i32 {
		(self.gold_key as u32).wrapping_add(self.gold_rest as u32) as i32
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
pub mod triple_list {
	use super::{TripleList, TripleNodeRef};

	pub fn unlink(list: &mut TripleList, node: TripleNodeRef) {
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
