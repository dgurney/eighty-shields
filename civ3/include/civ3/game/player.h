// The players: 32 of them in a static array, which the
// community calls Leader. Not to be confused with the scenario's LEAD
// records (biq::Leader, civ3/include/civ3/game/biq/leader.h), from which a
// game's players are set up.
// The constructor and the saved
// record's write, read and size are in civ3/game/player.cpp.
#pragma once

#include "civ3/guest/virtual.h"
#include "civ3/engine/dataio.h"
#include "civ3/game/city.h"
#include "civ3/guest/override.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"
#include "civ3/guest/virtual.h"

namespace civ3 {

struct Unit;
struct City;
struct TripleList;

struct TripleNode;

// A node of a TripleList: three dwords, linked both ways.
struct TripleNodeLayout {
	vptr vtable;                       // 0x00, 1 slot: its scalar deleting destructor
	int32_t item[3];                   // 0x04
	gaddr<TripleNode> next;            // 0x10
	gaddr<TripleNode> prev;            // 0x14
};
// Original TripleNodeLayout.item = 0x04.
// Original TripleNodeLayout.next = 0x10.
// Original TripleNodeLayout.prev = 0x14.
// Original TripleNodeLayout size = 0x18.
struct TripleNode : View<TripleNode, TripleNodeLayout> {
	using View::View;
	CIV3_FIELDS(vtable, item, next, prev)

	enum Slot : uint32_t { deleting_destructor_slot = 0 };
	CIV3_VIRTUAL(delete_with, deleting_destructor_slot, void(uint32_t))
};

// A list of three-dword items, of which a player has three arrays of 32, one
// list per other player; its methods are hand-written (triple_list below).
struct TripleListLayout {
	vptr vtable;                       // 0x00, 1 slot: its scalar deleting destructor
	int32_t count;                     // 0x04
	gaddr<TripleNode> head;            // 0x08
	gaddr<TripleNode> tail;            // 0x0c
};
// Original TripleListLayout.count = 0x04.
// Original TripleListLayout.head = 0x08.
// Original TripleListLayout.tail = 0x0c.
// Original TripleListLayout size = 0x10.
struct TripleList : View<TripleList, TripleListLayout> {
	using View::View;
	CIV3_FIELDS(vtable, count, head, tail)
};

// A player's culture: a record of its own, "CULT", of 0x1c to 0x2b, with
// the base DataIO's vtable methods.
struct CultureLayout {
	embed<DataIO> io;                  // 0x00
	int32_t level;                     // 0x1c, of the RULE's culture levels (culture_add_turn)
	int32_t total;                     // 0x20, the culture points, never below none
	int32_t per_turn;                  // 0x24, its cities' culture of the last turn, never below none
	int32_t owner;                     // 0x28, the player; -1 from the constructor
};
// Original CultureLayout.level = 0x1c.
// Original CultureLayout.total = 0x20.
// Original CultureLayout.per_turn = 0x24.
// Original CultureLayout.owner = 0x28.
// Original CultureLayout size = 0x2c.
struct Culture : View<Culture, CultureLayout> {
	using View::View;
	CIV3_FIELDS(io, level, total, per_turn, owner)
	CIV3_SAVE_FIELDS((level, 0x1c, 0x4), (total, 0x20, 0x4), (per_turn, 0x24, 0x4), (owner, 0x28, 0x4))
};

inline constexpr SavedRange<Culture> culture_block = CIV3_SAVED(Culture, level, owner);

// A player's espionage, of two kinds: a record of its own, "ESPN", of 0x1c
// to 0x3b, the diplomat's (kind 1) and the spy's (2), with the mission it
// runs. Its constructor is not hand-written.
struct EspionageLayout {
	embed<DataIO> io;                  // 0x00
	int32_t owner;                     // 0x1c, the player; -1 from the constructor
	uint8_t chance;                    // 0x20, of the mission's success, in percent
	uint8_t unknown_21[3];             // 0x21
	int32_t mission;                   // 0x24, an ESPN record
	int32_t kind;                      // 0x28, the constructor's argument: 1 or 2
	int32_t city;                      // 0x2c, the mission's target, an id
	int32_t city_owner;                // 0x30, its owner as the mission is set up
	int32_t unknown_34;                // 0x34, -1 from every start
	int32_t cost;                      // 0x38, in gold
};
// Original EspionageLayout.owner = 0x1c.
// Original EspionageLayout.chance = 0x20.
// Original EspionageLayout.mission = 0x24.
// Original EspionageLayout.kind = 0x28.
// Original EspionageLayout.city = 0x2c.
// Original EspionageLayout.city_owner = 0x30.
// Original EspionageLayout.unknown_34 = 0x34.
// Original EspionageLayout.cost = 0x38.
// Original EspionageLayout size = 0x3c.
struct Espionage : View<Espionage, EspionageLayout> {
	using View::View;
	CIV3_FIELDS(io, owner, chance, unknown_21, mission, kind, city, city_owner, unknown_34, cost)
	CIV3_SAVE_FIELDS((owner, 0x1c, 0x4), (chance, 0x20, 0x1), (unknown_21, 0x21, 0x3), (mission, 0x24, 0x4), (kind, 0x28, 0x4),
	                 (city, 0x2c, 0x4), (city_owner, 0x30, 0x4), (unknown_34, 0x34, 0x4), (cost, 0x38, 0x4))

	// The vtable's slot after DataIO's five: whether it can act (its
	// owner's capital and diplomacy's tech, or its intelligence agency).
	static constexpr uint32_t can_act = 0x14;
	CIV3_VIRTUAL(can_run_mission, can_act, uint8_t())
};

inline constexpr SavedRange<Espionage> espionage_block = CIV3_SAVED(Espionage, owner, cost);

// A queue of up to 256 dwords in a ring; its methods are not identified.
struct RingLayout {
	vptr vtable;                       // 0x000, 2 slots
	uint8_t changed;                   // 0x004
	uint8_t pad0[3];
	int32_t start;                     // 0x008, the first item's index
	int32_t count;                     // 0x00c
	int32_t items[256];                // 0x010, the i'th of them at (start + i) % 256
};
// Original RingLayout.changed = 0x004.
// Original RingLayout.start = 0x008.
// Original RingLayout.count = 0x00c.
// Original RingLayout.items = 0x010.
// Original RingLayout size = 0x410.
struct Ring : View<Ring, RingLayout> {
	using View::View;
	CIV3_FIELDS(vtable, changed, start, count, items)
};

// A hash table, not saved (C3X's Hash_Table): `buckets` holds {key, value}
// pairs, which a look-up probes from the slot key_index gives, one after
// another round to it. The player's holds the improvements its cities have
// without building them (C3X's Auto_Improvements): a building's index for
// all of them, (landmass + 1) * the building count + the index for those on
// a landmass.
struct PlayerHashBucketLayout {
	int32_t key;
	uint32_t value;
};
static_assert(offsetof(PlayerHashBucketLayout, value) == 4);
static_assert(sizeof(PlayerHashBucketLayout) == 8);

struct PlayerHashBucket : View<PlayerHashBucket, PlayerHashBucketLayout> {
	using View::View;
	CIV3_FIELDS(key, value)
};

struct PlayerHashLayout {
	vptr vtable;                       // 0x00, 7 slots
	gaddr<void> buckets;               // 0x04, bucket_count {key, value} pairs, or null; freed by the destructor
	int32_t count;                     // 0x08
	int32_t bucket_count;              // 0x0c
	uint32_t mask;                     // 0x10, 0x1f from the constructor
};
// Original PlayerHashLayout size = 0x14.
struct PlayerHash : View<PlayerHash, PlayerHashLayout> {
	using View::View;
	CIV3_FIELDS(vtable, buckets, count, bucket_count, mask)

	// The vtable's slots (thiscall): its first 32 buckets, empty (allocate);
	// the buckets doubled and halved, with the keys put back (grow, shrink:
	// where it has 64 or more and is half full or less); whether it is more
	// than half full, which grows it before a key goes in (too_full); and a
	// key's first bucket ((key) -> index).
	static constexpr uint32_t allocate = 0x04, grow = 0x08, shrink = 0x0c, too_full = 0x10, key_index = 0x18;
	// A bucket's bytes, its key first.
	static constexpr uint32_t bucket_size = sizeof(PlayerHashBucketLayout);

	CIV3_VIRTUAL(allocate_buckets, allocate, void())
	CIV3_VIRTUAL(grow_buckets, grow, void())
	CIV3_VIRTUAL(is_too_full, too_full, bool())
	CIV3_VIRTUAL(bucket_for, key_index, uint32_t(int32_t))
};

// A player, of a class with an abstract base: the base
// has all the fields and the record functions, the class only overrides the
// virtual methods. The record is the DataIO's block, 0x1c to 0x15b7, and raw
// data after it: the lists, the arrays the pointers at 0x15dc to 0x1618
// hold, the three records of the culture and espionage, the research goals
// and nine dwords. "Other" indexes another player.
struct PlayerLayout {
	embed<DataIO> io;                  // 0x0000, "LEAD"; its vtable is the player's
	int32_t id;                        // 0x001c, the player's own index, 0 to 31
	int32_t race;                      // 0x0020, a RACE record's index, -1 for none
	int32_t unknown_24;                // 0x0024, compared with 0x1f [guess: power rank]
	int32_t unknown_28;                // 0x0028
	int32_t capital;                   // 0x002c, a city's id, -1 for none
	int32_t difficulty;                // 0x0030, a DIFF record's index
	int32_t government_timer;          // 0x0034, the AI's: when it is not above 0, it picks a government
	int32_t next_military_leader;      // 0x0038, the RACE record's military leader the next great leader is named after
	int32_t golden_age_end;            // 0x003c, a turn, or -1 [guess]
	uint32_t flags;                    // 0x0040
	int32_t gold_key;                  // 0x0044, the treasury is gold_key + gold_rest
	int32_t gold_rest;                 // 0x0048
	float score;                       // 0x004c, the score that the Hall of Fame keeps, truncated
	uint8_t unknown_50[0x9c - 0x50];   // 0x0050, bytes set when a barbarian attack is reported [guess]
	int32_t anarchy_turns;              // 0x009c, the turns of anarchy left (DOMESTICADVICEANARCHY says them); added to government_timer
	int32_t government;                // 0x00a0, a GOVT record's index
	int32_t mobilized;                 // 0x00a4 [guess]
	int32_t tiles_discovered;          // 0x00a8 [guess]
	// The TECH_ACQUIRED popup (0x005625d0). The Great Library (0x00562380)
	// can set both civilization nouns. A deal (0x00502d90) or theft
	// (0x005a9390) sets the first and clears the second. Each writer
	// copies through the noun's NUL.
	uint8_t tech_acquired_pending;     // 0x00ac
	char tech_acquired_first_source[32];  // 0x00ad
	char tech_acquired_second_source[32]; // 0x00cd
	uint8_t pad0[3];
	int32_t acquired_tech;             // 0x00f0, -1 when clear
	int32_t era;                       // 0x00f4
	int32_t research_bulbs;            // 0x00f8
	int32_t research;                  // 0x00fc, a TECH record's index, or -1
	int32_t research_turns;            // 0x0100 [guess]
	int32_t future_techs;              // 0x0104, the future techs learned, a part of the score (score::turn_score)
	int16_t units_by_strategy[32];     // 0x0108, units by AI strategy; saves before minor 1 have 18
	int16_t units_in_production[32];   // 0x0148, the units its cities build, by AI strategy (city_set_production adds a unit order's); saves before minor 1 have 18
	int16_t army_count;                // 0x0188, its units of a type with ability 0x12 (an army's), which a spawn counts (player_spawn_unit)
	uint8_t pad_18a[2];
	int32_t unit_count;                // 0x018c
	int32_t military_unit_count;       // 0x0190
	int32_t city_count;                // 0x0194
	int32_t colony_count;              // 0x0198, which a colony's removal lowers
	int32_t landmass_count;            // 0x019c, of the arrays at 0x1600 to 0x1610
	int32_t tech_count;                // 0x01a0, the techs it knows: one more for each it is given (player_techs.cpp)
	int32_t luxury_rate;               // 0x01a4, in tenths
	int32_t science_rate;              // 0x01a8
	int32_t tax_rate;                  // 0x01ac
	int32_t relations[32][19];         // 0x01b0, by other
	int32_t unknown_b30[32];           // 0x0b30, by other
	int32_t unknown_bb0[32];           // 0x0bb0
	int32_t unknown_c30[32];           // 0x0c30
	int32_t unknown_cb0[32];           // 0x0cb0, by other: the war weariness toward it [likely: players::war_weariness averages it]
	uint8_t at_war[32];                // 0x0d30, by other: not 0 when at war
	uint8_t embassy[32];               // 0x0d50, by other: an embassy with it
	uint8_t spy[32];                   // 0x0d70, by other: a spy planted with it
	uint8_t unknown_d90[32];           // 0x0d90
	int32_t unknown_db0[32];           // 0x0db0
	int32_t unknown_e30[32];           // 0x0e30, by other: the gold it pays the other a turn [likely: deals]
	uint32_t contact[32];              // 0x0eb0, by other: Player::Contact bits
	uint32_t treaties[32];             // 0x0f30, by other: bits, 2 a right of passage [community: C3X's]
	uint32_t alliances[32];            // 0x0fb0, by enemy: bit p, an alliance with p against it
	uint32_t embargoes[32];            // 0x1030, by target: bit p, an embargo with p against it
	// The production queue the city screen copies from a city (Shift+Q)
	// and sets in another (Q): nine orders, those past the copied ones of
	// type 0 (City::nothing).
	embed<CityOrder> kept_queue[9];    // 0x10b0
	int32_t colour;                    // 0x10f8, its colours, a scheme of player_palettes
	// The new game's screen's custom leader and civilization (NewGame's
	// leader_name to unknown_198, copied as one block); a player whose
	// leader's name is set has them instead of its civilization's.
	char custom_leader_name[0x20];     // 0x10fc
	char custom_leader_title[0x18];    // 0x111c
	char custom_formal_name[0x28];     // 0x1134
	char custom_noun[0x28];            // 0x115c, the civilization's noun where it is set
	char custom_adjective[0x28];       // 0x1184, and its adjective
	int32_t custom_gender;             // 0x11ac, the leader's gender where custom_leader_name is set
	int32_t custom_198;                // 0x11b0, NewGame's unknown_198
	uint8_t arrays_allocated;         // 0x11b4, whether the arrays at 0x15dc to 0x15fc, 0x1614 and 0x1618 are
	int8_t destroyed_by;               // 0x11b5, the player that ended it (players::check_elimination); -1 from the constructor
	uint8_t pad1[2];
	float score_parts[4];              // 0x11b8, the averages of the score's parts: happy citizens, content, territory, future techs
	int32_t airbase_count;             // 0x11c8, as players_airbase_count
	int32_t victory_points[4];         // 0x11cc, [0] the victory points (the score where Game::flags has 0x26000, the Hall of Fame's), [1] flag units owed, [2] the victory locations' share of [0]
	int32_t radar_tower_count;         // 0x11dc, as players_radar_tower_count
	int32_t outpost_count;             // 0x11e0, as players_outpost_count
	uint8_t hotseat_accepted[32];      // 0x11e4, by other: it has accepted their deal in a hotseat game
	char password[0x104];              // 0x1204, a multiplayer game's [guess: its length]
	int32_t next_city_name;            // 0x1308, the index in its civilization's list of city names the next name starts from
	uint8_t repeat_unit_production;    // 0x130c
	// What an AI has for a person of a hotseat game, by the AI's id, which
	// the person meets at the start of their turn (civ3/game/ai_offers.cpp):
	// a deal to open the diplomacy screen with (its message, argument and
	// the AI's id, with its flags as the screen takes them, its two lists of
	// offers in hotseat_offers and lists_1ed0) and a greeting of a kind.
	uint8_t deal_waiting[32];          // 0x130d
	uint8_t pad2[3];
	int32_t deal_message[32];          // 0x1330, -1 from the constructor
	int32_t deal_arg[32];              // 0x13b0, -1
	int32_t deal_from[32];             // 0x1430, -1
	uint8_t deal_no_audience[32];      // 0x14b0
	uint8_t deal_meeting[32];          // 0x14d0
	uint8_t deal_their_proposal[32];   // 0x14f0
	uint8_t contact_waiting[32];       // 0x1510
	int32_t contact_kind[32];          // 0x1530, -1: 0 a meeting, 1 a threat, 2 a warning; the last field of saves before major 0x16
	int32_t record_version;            // 0x15b0, Player::current_record_version as written
	int32_t cities_lost;               // 0x15b4, the cities others took from it or razed (a capture counts them); the block's last field
	int32_t unknown_15b8[4];           // 0x15b8, saved after the block from record version 1
	int32_t capital_loss_turns;        // 0x15c8, 1 once another takes its capital, less 1 after its cities' turns; from version 2
	int32_t capital_taker;             // 0x15cc, the player that took its capital last; -1 from the constructor; from version 2
	uint32_t age_flags;                // 0x15d0, bit 0 in a scientific age (set_science_age); the constructor clears it; from version 3
	int32_t science_age_end;           // 0x15d4, the scientific age's last turn; from version 3
	int32_t next_scientific_leader;    // 0x15d8, from version 4: the RACE record's scientific leader the next is named after
	gaddr<int16_t> building_counts;    // 0x15dc, by BLDG record
	gaddr<int16_t> improvements_ordered; // 0x15e0, by BLDG record
	gaddr<int16_t> improvement_weights; // 0x15e4, by BLDG record
	gaddr<int32_t> small_wonder_cities; // 0x15e8, by BLDG record, -1 from the allocation: the id of the city that has the small wonder
	gaddr<uint8_t> small_wonders_announced; // 0x15ec, by BLDG record: 1 once one of its cities can build the small wonder (city_do_upkeep)
	gaddr<int16_t> unit_type_counts;   // 0x15f0, by PRTO record
	gaddr<int16_t> units_ordered;      // 0x15f4, by PRTO record
	gaddr<int16_t> unit_weights;       // 0x15f8, by PRTO record
	gaddr<int16_t> spaceship_parts;    // 0x15fc, its count of each spaceship part (Rules::spaceship_part_count), lost with its capital
	gaddr<int32_t> unknown_1600;       // 0x1600, by landmass
	gaddr<int32_t> unknown_1604;       // 0x1604, by landmass
	gaddr<int32_t> unknown_1608;       // 0x1608, by landmass, a city's id or -1 (a city that changes hands is cleared); -1 from the record's read
	gaddr<int32_t> unknown_160c;       // 0x160c, by landmass, as unknown_1608
	gaddr<int32_t> cities_on_landmass; // 0x1610, by landmass
	gaddr<uint8_t> unknown_1614;       // 0x1614, by GOOD record, 32 players and 3 bytes each: the resources traded
	gaddr<uint8_t> spare_resources;       // 0x1618, by GOOD record: its spare copies of the resource
	embed<TripleList> lists[32];       // 0x161c, by other: the deals with it
	embed<Culture> culture;            // 0x181c
	embed<Espionage> espionage[2];     // 0x1848, of kinds 1 and 2
	embed<Ring> research_goals;        // 0x18c0, the science advisor's queue of techs to research
	embed<TripleList> hotseat_offers[32]; // 0x1cd0, by other: what it offers it in a hotseat game's deal; saved from minor 3 on
	embed<TripleList> lists_1ed0[32];  // 0x1ed0, by other; saved from minor 6 on
	embed<PlayerHash> hash;            // 0x20d0, not saved
};
// Original PlayerLayout.id = 0x001c.
// Original PlayerLayout.race = 0x0020.
// Original PlayerLayout.unknown_24 = 0x0024.
// Original PlayerLayout.unknown_28 = 0x0028.
// Original PlayerLayout.capital = 0x002c.
// Original PlayerLayout.difficulty = 0x0030.
// Original PlayerLayout.government_timer = 0x0034.
// Original PlayerLayout.next_military_leader = 0x0038.
// Original PlayerLayout.golden_age_end = 0x003c.
// Original PlayerLayout.flags = 0x0040.
// Original PlayerLayout.gold_key = 0x0044.
// Original PlayerLayout.gold_rest = 0x0048.
// Original PlayerLayout.score = 0x004c.
// Original PlayerLayout.unknown_50 = 0x0050.
// Original PlayerLayout.anarchy_turns = 0x009c.
// Original PlayerLayout.government = 0x00a0.
// Original PlayerLayout.mobilized = 0x00a4.
// Original PlayerLayout.tiles_discovered = 0x00a8.
// Original PlayerLayout.tech_acquired_pending = 0x00ac.
// Original PlayerLayout.tech_acquired_first_source = 0x00ad.
// Original PlayerLayout.tech_acquired_second_source = 0x00cd.
// Original PlayerLayout.acquired_tech = 0x00f0.
// Original PlayerLayout.era = 0x00f4.
// Original PlayerLayout.research_bulbs = 0x00f8.
// Original PlayerLayout.research = 0x00fc.
// Original PlayerLayout.research_turns = 0x0100.
// Original PlayerLayout.future_techs = 0x0104.
// Original PlayerLayout.units_by_strategy = 0x0108.
// Original PlayerLayout.units_in_production = 0x0148.
// Original PlayerLayout.army_count = 0x0188.
// Original PlayerLayout.unit_count = 0x018c.
// Original PlayerLayout.military_unit_count = 0x0190.
// Original PlayerLayout.city_count = 0x0194.
// Original PlayerLayout.colony_count = 0x0198.
// Original PlayerLayout.landmass_count = 0x019c.
// Original PlayerLayout.tech_count = 0x01a0.
// Original PlayerLayout.luxury_rate = 0x01a4.
// Original PlayerLayout.science_rate = 0x01a8.
// Original PlayerLayout.tax_rate = 0x01ac.
// Original PlayerLayout.relations = 0x01b0.
// Original PlayerLayout.unknown_b30 = 0x0b30.
// Original PlayerLayout.unknown_bb0 = 0x0bb0.
// Original PlayerLayout.unknown_c30 = 0x0c30.
// Original PlayerLayout.unknown_cb0 = 0x0cb0.
// Original PlayerLayout.at_war = 0x0d30.
// Original PlayerLayout.embassy = 0x0d50.
// Original PlayerLayout.spy = 0x0d70.
// Original PlayerLayout.unknown_d90 = 0x0d90.
// Original PlayerLayout.unknown_db0 = 0x0db0.
// Original PlayerLayout.unknown_e30 = 0x0e30.
// Original PlayerLayout.contact = 0x0eb0.
// Original PlayerLayout.treaties = 0x0f30.
// Original PlayerLayout.alliances = 0x0fb0.
// Original PlayerLayout.embargoes = 0x1030.
// Original PlayerLayout.kept_queue = 0x10b0.
// Original PlayerLayout.colour = 0x10f8.
// Original PlayerLayout.custom_leader_name = 0x10fc.
// Original PlayerLayout.custom_leader_title = 0x111c.
// Original PlayerLayout.custom_formal_name = 0x1134.
// Original PlayerLayout.custom_noun = 0x115c.
// Original PlayerLayout.custom_adjective = 0x1184.
// Original PlayerLayout.custom_gender = 0x11ac.
// Original PlayerLayout.custom_198 = 0x11b0.
// Original PlayerLayout.arrays_allocated = 0x11b4.
// Original PlayerLayout.destroyed_by = 0x11b5.
// Original PlayerLayout.score_parts = 0x11b8.
// Original PlayerLayout.airbase_count = 0x11c8.
// Original PlayerLayout.victory_points = 0x11cc.
// Original PlayerLayout.radar_tower_count = 0x11dc.
// Original PlayerLayout.outpost_count = 0x11e0.
// Original PlayerLayout.hotseat_accepted = 0x11e4.
// Original PlayerLayout.password = 0x1204.
// Original PlayerLayout.next_city_name = 0x1308.
// Original PlayerLayout.repeat_unit_production = 0x130c.
// Original PlayerLayout.deal_waiting = 0x130d.
// Original PlayerLayout.deal_message = 0x1330.
// Original PlayerLayout.deal_arg = 0x13b0.
// Original PlayerLayout.deal_from = 0x1430.
// Original PlayerLayout.deal_no_audience = 0x14b0.
// Original PlayerLayout.deal_meeting = 0x14d0.
// Original PlayerLayout.deal_their_proposal = 0x14f0.
// Original PlayerLayout.contact_waiting = 0x1510.
// Original PlayerLayout.contact_kind = 0x1530.
// Original PlayerLayout.record_version = 0x15b0.
// Original PlayerLayout.cities_lost = 0x15b4.
// Original PlayerLayout.unknown_15b8 = 0x15b8.
// Original PlayerLayout.capital_loss_turns = 0x15c8.
// Original PlayerLayout.capital_taker = 0x15cc.
// Original PlayerLayout.age_flags = 0x15d0.
// Original PlayerLayout.science_age_end = 0x15d4.
// Original PlayerLayout.next_scientific_leader = 0x15d8.
// Original PlayerLayout.building_counts = 0x15dc.
// Original PlayerLayout.improvements_ordered = 0x15e0.
// Original PlayerLayout.improvement_weights = 0x15e4.
// Original PlayerLayout.small_wonder_cities = 0x15e8.
// Original PlayerLayout.small_wonders_announced = 0x15ec.
// Original PlayerLayout.unit_type_counts = 0x15f0.
// Original PlayerLayout.units_ordered = 0x15f4.
// Original PlayerLayout.unit_weights = 0x15f8.
// Original PlayerLayout.spaceship_parts = 0x15fc.
// Original PlayerLayout.unknown_1600 = 0x1600.
// Original PlayerLayout.unknown_1604 = 0x1604.
// Original PlayerLayout.unknown_1608 = 0x1608.
// Original PlayerLayout.unknown_160c = 0x160c.
// Original PlayerLayout.cities_on_landmass = 0x1610.
// Original PlayerLayout.unknown_1614 = 0x1614.
// Original PlayerLayout.spare_resources = 0x1618.
// Original PlayerLayout.lists = 0x161c.
// Original PlayerLayout.culture = 0x181c.
// Original PlayerLayout.espionage = 0x1848.
// Original PlayerLayout.research_goals = 0x18c0.
// Original PlayerLayout.hotseat_offers = 0x1cd0.
// Original PlayerLayout.lists_1ed0 = 0x1ed0.
// Original PlayerLayout.hash = 0x20d0.
// Original PlayerLayout size = 0x20e4.
struct Player : View<Player, PlayerLayout> {
	// A bit of `flags`: the person has seen the plague's popup (VERBOSE_PLAGUE),
	// after which a city's plague is told by a summary (cities::catch_plague).
	static constexpr uint32_t plague_popup_shown = 0x200;
	using View::View;
	CIV3_FIELDS(io, id, race, unknown_24, unknown_28, capital, difficulty, government_timer, next_military_leader,
	            golden_age_end, flags, gold_key, gold_rest, score, unknown_50, anarchy_turns, government,
	            mobilized, tiles_discovered, tech_acquired_pending, tech_acquired_first_source, tech_acquired_second_source,
	            acquired_tech, era, research_bulbs, research,
	            research_turns, future_techs, units_by_strategy, units_in_production, army_count, unit_count,
	            military_unit_count, city_count, colony_count, landmass_count, tech_count, luxury_rate,
	            science_rate, tax_rate, relations, unknown_b30, unknown_bb0, unknown_c30, unknown_cb0, at_war,
	            embassy, spy, unknown_d90, unknown_db0, unknown_e30, contact, treaties, alliances,
	            embargoes, kept_queue, colour, custom_leader_name, custom_leader_title,
	            custom_formal_name, custom_noun, custom_adjective, custom_gender, custom_198, arrays_allocated, destroyed_by,
	            score_parts, airbase_count, victory_points, radar_tower_count, outpost_count, hotseat_accepted, password,
	            next_city_name, repeat_unit_production, deal_waiting, deal_message, deal_arg, deal_from, deal_no_audience, deal_meeting,
	            deal_their_proposal, contact_waiting, contact_kind,
	            record_version, cities_lost, unknown_15b8, capital_loss_turns, capital_taker, age_flags, science_age_end,
	            next_scientific_leader, building_counts, improvements_ordered, improvement_weights, small_wonder_cities, small_wonders_announced,
	            unit_type_counts, units_ordered, unit_weights, spaceship_parts, unknown_1600, unknown_1604,
	            unknown_1608, unknown_160c, cities_on_landmass, unknown_1614, spare_resources, lists, culture,
	            espionage, research_goals, hotseat_offers, lists_1ed0, hash)
	CIV3_SAVE_FIELDS((id, 0x1c, 0x4), (race, 0x20, 0x4), (unknown_24, 0x24, 0x4), (unknown_28, 0x28, 0x4), (capital, 0x2c, 0x4),
	                 (difficulty, 0x30, 0x4), (government_timer, 0x34, 0x4), (next_military_leader, 0x38, 0x4),
	                 (golden_age_end, 0x3c, 0x4), (flags, 0x40, 0x4), (gold_key, 0x44, 0x4), (gold_rest, 0x48, 0x4),
	                 (score, 0x4c, 0x4), (unknown_50, 0x50, 0x4c), (anarchy_turns, 0x9c, 0x4), (government, 0xa0, 0x4),
	                 (mobilized, 0xa4, 0x4), (tiles_discovered, 0xa8, 0x4), (tech_acquired_pending, 0xac, 0x1),
	                 (tech_acquired_first_source, 0xad, 0x20), (tech_acquired_second_source, 0xcd, 0x20),
	                 (acquired_tech, 0xf0, 0x4), (era, 0xf4, 0x4), (research_bulbs, 0xf8, 0x4), (research, 0xfc, 0x4),
	                 (research_turns, 0x100, 0x4), (future_techs, 0x104, 0x4), (units_by_strategy, 0x108, 0x40),
	                 (units_in_production, 0x148, 0x40), (army_count, 0x188, 0x2), (unit_count, 0x18c, 0x4),
	                 (military_unit_count, 0x190, 0x4), (city_count, 0x194, 0x4), (colony_count, 0x198, 0x4),
	                 (landmass_count, 0x19c, 0x4), (tech_count, 0x1a0, 0x4), (luxury_rate, 0x1a4, 0x4),
	                 (science_rate, 0x1a8, 0x4), (tax_rate, 0x1ac, 0x4), (relations, 0x1b0, 0x980), (unknown_b30, 0xb30, 0x80),
	                 (unknown_bb0, 0xbb0, 0x80), (unknown_c30, 0xc30, 0x80), (unknown_cb0, 0xcb0, 0x80), (at_war, 0xd30, 0x20),
	                 (embassy, 0xd50, 0x20), (spy, 0xd70, 0x20), (unknown_d90, 0xd90, 0x20), (unknown_db0, 0xdb0, 0x80),
	                 (unknown_e30, 0xe30, 0x80), (contact, 0xeb0, 0x80), (treaties, 0xf30, 0x80), (alliances, 0xfb0, 0x80),
	                 (embargoes, 0x1030, 0x80), (kept_queue, 0x10b0, 0x48), (colour, 0x10f8, 0x4),
	                 (custom_leader_name, 0x10fc, 0x20), (custom_leader_title, 0x111c, 0x18),
	                 (custom_formal_name, 0x1134, 0x28), (custom_noun, 0x115c, 0x28), (custom_adjective, 0x1184, 0x28),
	                 (custom_gender, 0x11ac, 0x4), (custom_198, 0x11b0, 0x4), (arrays_allocated, 0x11b4, 0x1),
	                 (destroyed_by, 0x11b5, 0x1), (score_parts, 0x11b8, 0x10), (airbase_count, 0x11c8, 0x4),
	                 (victory_points, 0x11cc, 0x10), (radar_tower_count, 0x11dc, 0x4), (outpost_count, 0x11e0, 0x4),
	                 (hotseat_accepted, 0x11e4, 0x20), (password, 0x1204, 0x104), (next_city_name, 0x1308, 0x4),
	                 (repeat_unit_production, 0x130c, 0x1), (deal_waiting, 0x130d, 0x20), (deal_message, 0x1330, 0x80),
	                 (deal_arg, 0x13b0, 0x80), (deal_from, 0x1430, 0x80), (deal_no_audience, 0x14b0, 0x20),
	                 (deal_meeting, 0x14d0, 0x20), (deal_their_proposal, 0x14f0, 0x20), (contact_waiting, 0x1510, 0x20),
	                 (contact_kind, 0x1530, 0x80), (record_version, 0x15b0, 0x4), (cities_lost, 0x15b4, 0x4))

	// The record version the game writes; reading a record before major 0x16
	// leaves it 0. From version 1 on, the record ends with more dwords.
	static constexpr int32_t current_record_version = 4;
	static constexpr uint32_t count = 32;

	// The relations' fields toward another player, named where what writes
	// them says what they count.
	enum Relation : uint32_t {
		deals_broken = 1,    // deals with it broken (0x00500830, 0x00503a10) [guess]
		sneak_attacks = 3,   // wars it declared with units in the other's territory (Leader_declare_war) [guess]
		incidents = 5,       // its attacks in the other's territory or near it (unit_may_declare_war, unit_attack_tile) [guess]
		aggression = 13,     // attacks and captures by it (player_count_aggression), halved at peace
		aggression_now = 14, // the same this turn: cleared at peace and at each turn's start
		abandoned_cities = 16, // the other's cities it abandoned whose citizens were most of this player's race (main_screen_abandon_city)
		units_lost = 17,     // units of this race lost to it (unit_despawn) [guess]
		threats = 18,        // the AI's threats over its units in this territory (0x00438370)
	};

	// Bits of `contact`.
	enum Contact : uint32_t {
		has_contact = 1u << 0, // the AIs negotiate only with players they have it with
		war_plotted = 1u << 5, // it plots war against the other (players::choose_war)
		military_map = 1u << 6, // it sees the other's invisible units as its own do (C3X's LCF_HAVE_MILITARY_MAP)
	};

	// The vtable's slots (thiscall), named where their code says what they do.
	// The base's vtable has the first five and _purecall for the others.
	enum Slot : uint32_t {
		scalar_deleting_destructor = 0x00, // (flags)
		serialize = 0x04,                  // (write, bytes), DataIO's
		write = 0x08,                      // (bytes) -> the bytes written, or 0
		read = 0x0c,                       // (bytes) -> the bytes read, or 0
		record_size = 0x10,                // () -> the record's bytes
		accepts_converted_city_slot = 0x14,     // (city) -> bool (players::accepts_converted_city)
		razes_captured_city_slot = 0x18,        // (city) -> bool (players::razes_captured_city)
		best_government_slot = 0x1c,            // () -> the GOVT the AI would pick, of those it has the tech for
		update_government_slot = 0x20,          // (): picks one through best_government when government_timer is out
		consider_revolution_slot = 0x24,        // (): counts government_timer down, or a draw calls update_government
		consider_mobilization_slot = 0x28,      // (): mobilized where its foes on its capital's landmass are aggressive
		balance_rates_slot = 0x2c,              // (): the AI's rates, a tenth at a time (players::balance_rates)
		plan_espionage_slot = 0x30,             // (): its embassies, spies and missions (players::plan_espionage)
		unit_to_disband_slot = 0x34,            // () -> the unit it would disband first, or none (players::unit_to_disband)
		deal_ends_slot = 0x38,                  // (theirs, mine, other) -> bool: a deal's headers (players::deal_ends)
		review_units = 0x3c,               // (): its units woken, disbanded and upgraded (players::review_units)
		begin_turn = 0x40,                 // (): players::begin_turn
		recompute_landmasses_slot = 0x44,       // (targets): its landmasses' threats and targets (players::recompute_landmasses)
		cities_rush_unit_slot = 0x48,           // (): each of its cities' rush_unit (players::cities_rush_unit)
		weakest_target_city_slot = 0x4c,        // (landmass) -> the id of its foes' weakest city on it, or -1 (players::weakest_target_city)
		slot_50 = 0x50,                    // ()
		tech_value_slot = 0x54,                 // (tech, ai, noise) -> the AI's value of the tech (players::tech_value)
		choose_research_slot = 0x58,            // (a) -> the tech of the highest tech_value(tech, 1, a) it can research
		map_value_slot = 0x5c,                  // (other, own_territory) -> the value of other's map to it
		run_unit_orders = 0x60,            // (first): its units' standing orders (players::run_unit_orders)
		best_tech_from = 0x64,             // (other) -> the tech of other's it values most and can research
		slot_68 = 0x68,                    // (a)
		slot_6c = 0x6c,                    // (a)
		expire_deals_slot = 0x70,               // (): the items of its deals whose turn has come end, and are offered again
		hold_meeting_slot = 0x74,               // (other, propose): the meeting its contact's bit 2 asks for
		propose_treaties_slot = 0x78,           // (other): its treaties with other
		negotiate_with_slot = 0x7c,             // (other)
		negotiate_all = 0x80,              // (): negotiate_with each AI in contact
		attitude_toward_slot = 0x84,            // (other, alone) -> its hostility toward other (players::attitude_toward)
		mood_toward_slot = 0x88,                // (other, alone) -> 0 to 4, from attitude_toward and the map's size
		roll_to_declare_war_slot = 0x8c,        // (other) -> whether other's provocation brings war
		would_yield_to_demand = 0x90,      // (other, amount) -> bool: unknown_c30[other] += amount if it stays above 0
		consider_trade_slot = 0x94,             // (10 arguments) -> the AI's answer to a deal (players::consider_trade)
		relation_score_slot = 0x98,             // (other) -> 8 * the mean of relations' first fields both ways
		eight_slot = 0x9c,                      // () -> 8
		make_alliance_peace_slot = 0xa0,        // (other): in a scenario of alliances, peace between alliances at war
		would_trade_tech_slot = 0xa4,           // (tech, other) -> bool: player_would_trade_tech (0x00437f80)
		compare_races_slot = 0xa8,              // (other): compares the RACE records' 0x960
	};
	static constexpr uint32_t slot_count = 0xac / 4;
	static constexpr uint32_t base_slot_count = 0xa4 / 4;

	bool is_at_war_with(uint32_t other) const { return at_war()[other] != 0; }

	CIV3_VIRTUAL(accepts_converted_city, accepts_converted_city_slot, uint8_t(City))
	CIV3_VIRTUAL(attitude_toward, attitude_toward_slot, int32_t(int32_t, int32_t))
	CIV3_VIRTUAL(balance_rates, balance_rates_slot, void())
	CIV3_VIRTUAL(best_government, best_government_slot, int32_t())
	CIV3_VIRTUAL(choose_research, choose_research_slot, int32_t(uint32_t))
	CIV3_VIRTUAL(cities_rush_unit, cities_rush_unit_slot, void())
	CIV3_VIRTUAL(compare_races, compare_races_slot, int32_t(int32_t))
	CIV3_VIRTUAL(consider_mobilization, consider_mobilization_slot, void())
	CIV3_VIRTUAL(consider_revolution, consider_revolution_slot, void())
	CIV3_VIRTUAL(consider_trade, consider_trade_slot, int32_t(TripleList, TripleList, int32_t, uint32_t, uint32_t, bool, bool, gaddr<int32_t>, gaddr<int32_t>, gaddr<int32_t>))
	CIV3_VIRTUAL(deal_ends, deal_ends_slot, uint8_t(TripleNode, TripleNode, int32_t))
	CIV3_VIRTUAL(eight, eight_slot, int32_t())
	CIV3_VIRTUAL(expire_deals, expire_deals_slot, void())
	CIV3_VIRTUAL(hold_meeting, hold_meeting_slot, void(int32_t, bool))
	CIV3_VIRTUAL(make_alliance_peace, make_alliance_peace_slot, void(int32_t))
	CIV3_VIRTUAL(map_value, map_value_slot, int32_t(int32_t, bool))
	CIV3_VIRTUAL(mood_toward, mood_toward_slot, int32_t(int32_t, int32_t))
	CIV3_VIRTUAL(negotiate_with, negotiate_with_slot, void(int32_t))
	CIV3_VIRTUAL(plan_espionage, plan_espionage_slot, void())
	CIV3_VIRTUAL(propose_treaties, propose_treaties_slot, void(int32_t))
	CIV3_VIRTUAL(razes_captured_city, razes_captured_city_slot, uint8_t(City))
	CIV3_VIRTUAL(recompute_landmasses, recompute_landmasses_slot, void(bool))
	CIV3_VIRTUAL(relation_score, relation_score_slot, int32_t(int32_t))
	CIV3_VIRTUAL(roll_to_declare_war, roll_to_declare_war_slot, uint8_t(int32_t))
	CIV3_VIRTUAL(tech_value, tech_value_slot, int32_t(int32_t, bool, bool))
	CIV3_VIRTUAL(unit_to_disband, unit_to_disband_slot, Unit())
	CIV3_VIRTUAL(update_government, update_government_slot, void())
	CIV3_VIRTUAL(weakest_target_city, weakest_target_city_slot, int32_t(int32_t))
	CIV3_VIRTUAL(would_trade_tech, would_trade_tech_slot, uint8_t(int32_t, int32_t))
};

// The 32 players, constructed in place by a static initialiser.
CIV3_GLOBAL(the_players, players, embed<Player>[Player::count]);
inline Player player(const rc::Cpu& c, uint32_t i) { return the_players(c)[i]; }

// The player's queries (civ3/game/player_queries.cpp).

namespace culture {

// Its points more by n, not below 0 (a sacrifice's, civ3/game/unit_life.cpp).
// Returns them.
int32_t add(rc::Cpu& c, Culture self, int32_t n);

} // namespace culture

namespace rings {
Ring delete_with(rc::Cpu& c, Ring ring, uint32_t flags);
} // namespace rings

namespace players {

uint32_t destruct_base(rc::Cpu& c, Player self);
uint32_t destruct(rc::Cpu& c, Player self);
Player delete_base(rc::Cpu& c, Player self, uint32_t flags);
Player delete_with(rc::Cpu& c, Player self, uint32_t flags);
uint32_t find_enemy_near(rc::Cpu& c, Player p, uint32_t x, uint32_t y, bool by_sight, bool at_war_only,
                         bool at_peace_only, bool with_barbarians, bool camps_need_units, int32_t neighbours,
                         gaddr<int32_t> found);

uint32_t is_human(rc::Cpu& c, Player self);
bool in_game(rc::Cpu& c, Player self);
void set_relation(rc::Cpu& c, Player self, uint32_t other, uint32_t kind, int32_t value);

// Whether it knows a tech: -1, no tech, it does, and the tech count, none,
// it does not.
bool has_tech(rc::Cpu& c, Player p, int32_t tech);
bool viewer_has_tech(rc::Cpu& c, int32_t viewer, int32_t tech);
// Its aggression against another player, n more in the other's relations
// toward it (aggression and aggression_now), but for the barbarians and
// itself.
void count_aggression(rc::Cpu& c, Player p, int32_t other, int32_t n);
// n units of a type lost: its units by strategy of the type's strategies,
// less n and not below 0.
void unit_type_lost(rc::Cpu& c, Player p, int32_t type, int32_t n);
// A goody hut's unit (civ3/game/unit_finds.cpp): the type it gives at (x,
// y), or the scenario's count of types for none; and the depth of a tech's
// prerequisites from `depth` on, which a hut's tech is chosen by.
int32_t hut_unit_type(rc::Cpu& c, Player p, int32_t x, int32_t y);
int32_t tech_chain_depth(rc::Cpu& c, Player p, int32_t tech, int32_t depth);
// Whether it knows a tech whose flags include all of `flags`.
bool knows_tech_with_flags(rc::Cpu& c, Player p, uint32_t flags);
// How many of its cities, or `city` alone unless it is none, have a wonder
// or a small wonder whose wonder_flags (count_wonders_with_flag) or
// small_wonder_flags (count_wonders_with_small_flag) have one of `flags`,
// of the buildings its government may have; a great wonder whose
// obsolete_by tech it knows does not count in the first.
int32_t count_wonders_with_flag(rc::Cpu& c, Player p, uint32_t flags, City city);
int32_t count_wonders_with_small_flag(rc::Cpu& c, Player p, uint32_t flags, City city);
// Whether one of its cities has a great wonder, not obsolete for it and of
// a building its government may have, that doubles the happiness of
// `building`.
bool has_wonder_doubling_happiness_of(rc::Cpu& c, Player p, int32_t building);
// Whether it sees (x, y) now, on the game's map.
bool sees_tile(rc::Cpu& c, Player p, int32_t x, int32_t y);
// Whether one of its cities has the great wonder.
bool has_wonder(rc::Cpu& c, Player p, int32_t building);
// Its happiness, the history book's happiest page's measure: over its
// cities, the happy citizens less the unhappy and the resisting ones.
int32_t happiness(rc::Cpu& c, Player p);
// Its units in a state (Unit::State) at (x, y), and on a landmass.
int32_t units_in_state_at(rc::Cpu& c, Player p, int32_t state, int32_t x, int32_t y);
int32_t units_in_state_on(rc::Cpu& c, Player p, int32_t state, int32_t landmass);
// The landmass of its capital, -1 for none.
int32_t capital_landmass(rc::Cpu& c, Player p);
// The players 1 to 31 in the game, but itself, with cities on a landmass;
// the other players' cities on a sea; and its colonies, airbases and radar
// towers on a landmass.
int32_t rivals_on_landmass(rc::Cpu& c, Player p, int32_t landmass);
int32_t foreign_cities_on(rc::Cpu& c, Player p, int32_t sea);
int32_t colonies_on_landmass(rc::Cpu& c, Player p, int32_t landmass);
int32_t airbases_on_landmass(rc::Cpu& c, Player p, int32_t landmass);
int32_t radar_towers_on_landmass(rc::Cpu& c, Player p, int32_t landmass);
// Whether a unit is hostile to it: it is at war with the unit's owner as it
// sees it, or has contact bit 0x20 with them.
bool is_hostile_unit(rc::Cpu& c, Player p, Unit u);
// The number of cities its corruption counts from (civ3/game/city_yields.cpp,
// C3X's Leader_get_optimal_city_number): the world size's, with its wonders,
// civilization, government and difficulty, at least 1.
int32_t optimal_city_count(rc::Cpu& c, Player p);
// Its production phase (civ3/game/player_production.cpp, C3X's
// Leader_do_production_phase): the barbarians' new units, or the treasury,
// maintenance, government and palace of a turn.
void do_production_phase(rc::Cpu& c, Player p);

// Its money (civ3/game/player_economy.cpp): the treasury set (none for
// less), as the sum of two fields split by timeGetTime; its cities' science
// and gold of the turn collected; its cities' gold and yields[2] summed; the
// gold it pays the players in the game a turn; and the net of its next turn.
void set_treasury(rc::Cpu& c, Player p, int32_t amount);
// The treasury's split, which every change of the original's makes inline:
// `total` (none for less) into the two fields, timeGetTime called `depth`
// bytes below the entry esp (civ3::platform_at). The fields are a player's
// own or another's at the players_ globals.
void split_treasury(rc::Cpu& c, uint32_t depth, Field<int32_t> key, Field<int32_t> rest, int32_t total);
void collect_income(rc::Cpu& c, Player p);
int32_t cities_gold(rc::Cpu& c, Player p);
int32_t cities_corruption(rc::Cpu& c, Player p);
int32_t gold_paid(rc::Cpu& c, Player p);
int32_t compute_income(rc::Cpu& c, Player p);
// A government's support of `player`'s units: the gold a unit beyond it
// costs a turn into `cost`, and the units it keeps for free (its own and
// for each of the player's cities by its size, at least none) into `free`,
// each unless null.
void unit_support(rc::Cpu& c, int32_t player, int32_t gov, gaddr<int32_t> cost, gaddr<int32_t> free);
// Its units a government keeps for free, with an AI's of its difficulty;
// its units that pay no maintenance (of another race, or of a type needing
// no support); the support it has to spare (none where it needs more); the
// gold its units cost a turn beyond those; and that gold paid, a unit
// disbanded where the treasury runs short at a difficulty above the first.
int32_t free_unit_count(rc::Cpu& c, Player p, int32_t gov);
int32_t maintenance_free_units(rc::Cpu& c, Player p);
int32_t spare_unit_support(rc::Cpu& c, Player p, int32_t gov);
int32_t units_maintenance(rc::Cpu& c, Player p, int32_t gov);
void pay_unit_maintenance(rc::Cpu& c, Player p);
// Its cities' upkeep under a government that charges it; their upkeep
// recomputed; a building sold from a city the game's random number picks
// first; its rates brought under its government's cap and to the whole;
// and its cities' yields recomputed, by city_recompute_food_and_yields and
// by cities::recompute_yields_and_happiness.
int32_t improvements_maintenance(rc::Cpu& c, Player p, int32_t gov);
void recompute_maintenance(rc::Cpu& c, Player p);
bool sell_improvement(rc::Cpu& c, Player p);
void limit_rates(rc::Cpu& c, Player p);
void recompute_economy(rc::Cpu& c, Player p);
void recompute_gains(rc::Cpu& c, Player p);
// Its cities' commerce with their corruption (its GNP); its gross income of a
// turn, which compute_income nets; and what it pays a turn.
int32_t gnp(rc::Cpu& c, Player p);
int32_t total_income(rc::Cpu& c, Player p);
int32_t expenses(rc::Cpu& c, Player p);

// Its research (civ3/game/player_research.cpp): its cities' science yields;
// whether its scientific age lasts; a tech's cost (`full`: at a person's
// factor); that cost held between the RULE's least and most turns of
// research at its science; the turns to a tech (`left`: less the bulbs it
// has), 9999 without science; whether it can research a tech; the research
// of a turn; and the Great Library's techs.
int32_t cities_science(rc::Cpu& c, Player p);
bool in_science_age(rc::Cpu& c, Player p);
int32_t tech_cost(rc::Cpu& c, Player p, int32_t tech, bool full);
int32_t research_cost(rc::Cpu& c, Player p, int32_t tech, bool full);
int32_t research_turns(rc::Cpu& c, Player p, int32_t tech, bool left);
// Its science a turn (0x0055d810): its cities' specialists' and their
// science, a quarter more in a scientific age (truncated).
int32_t research_income(rc::Cpu& c, Player p);
// The turns to `tech` (research_turns) put after `text` (0x00566270): the
// number, or "--" where it has no science, and "turn" or "turns".
void research_turns_text(rc::Cpu& c, Player p, gaddr<char> text, int32_t tech, bool left);
// The name of what it researches put after `text` (0x00561350): the
// tech's, or "Future Tech" and the number of the next.
void research_name(rc::Cpu& c, Player p, gaddr<char> text);
bool can_research(rc::Cpu& c, Player p, int32_t tech);
void advance_research(rc::Cpu& c, Player p);
void update_great_library(rc::Cpu& c, Player p);
// Its next research: an AI's first goal it can still research or its
// choice, a person's choice on the popup of the techs it can research
// (`goal_reached`: after the goal it reached, which leaves the goals).
int32_t choose_research(rc::Cpu& c, Player p, uint32_t goal_reached);

// What a new tech does (civ3/game/player_techs.cpp), whose flags are tested
// by their low bytes and passed on whole as the original does: the tech
// given (`researched`: by its research; `silent`: told of only by research;
// `era_check`: then the eras it opens), with what follows from it; its
// cities' tiles and builds after a tech; whether it enters the next era,
// which it counts up; the new era's techs and messages (`local`: given here
// in a network game too); a tech it could research of its era or before
// (`this_era`: of its era), at random; and the barbarians' uprising, on the
// barbarians.
void unlock_technology(rc::Cpu& c, Player p, int32_t tech, uint32_t researched, uint32_t silent, uint32_t era_check);
void after_new_tech(rc::Cpu& c, Player p);
bool advance_era(rc::Cpu& c, Player p);
void enter_new_era(rc::Cpu& c, Player p, uint32_t silent, uint32_t local);
int32_t era_free_tech(rc::Cpu& c, Player p, bool this_era);
void barbarian_uprising(rc::Cpu& c, Player p);

// Its government (civ3/game/player_government.cpp): the turns of anarchy of
// a player's revolution, by its id (stdcall; the original's callers pass the
// governments' leader titles in ecx, which it does not read); its government
// set, with its cities' resettlement and its upkeep anew; the choice of one
// after anarchy, the AI's or the person's; a revolution into anarchy; the
// mean war weariness of its wars, and their weariness of a turn with the
// wars its alliances join; a golden age started; a scientific age started
// (`start`) or ended; and its cities' and airbases' turn with the ages'
// ends.
int32_t anarchy_length(rc::Cpu& c, int32_t id);
void set_government(rc::Cpu& c, Player p, int32_t government);
void choose_government(rc::Cpu& c, Player p);
void start_revolution(rc::Cpu& c, Player p);
int32_t war_weariness(rc::Cpu& c, Player p);
void update_war_weariness(rc::Cpu& c, Player p);
void start_golden_age(rc::Cpu& c, Player p);
// After a wonder (civ3/game/city_wonders.cpp): a golden age begun where its
// great wonders cover every trait of its civilization.
void wonder_golden_age(rc::Cpu& c, Player p);
void set_science_age(rc::Cpu& c, Player p, bool start);
void update_cities_and_units(rc::Cpu& c, Player p);

// The diplomacy's queries toward q (civ3/game/diplomacy.cpp): an embassy
// while at peace or a spy; whether a mutual protection pact, a right of
// passage, an alliance or an embargo against e may be signed, and whether
// maps or communications may be traded; a landmass with cities of both, and
// a resource traded; the players in the game it has contact with, is at war
// with, has a pact with, is allied with `ally` against, and is allied with
// against e.
bool embassy_or_spy(rc::Cpu& c, Player p, int32_t q);
bool can_sign_pact(rc::Cpu& c, Player p, int32_t q, bool ignore_alliances);
bool can_sign_passage(rc::Cpu& c, Player p, int32_t q, int32_t unread);
bool can_sign_alliance(rc::Cpu& c, Player p, int32_t q, int32_t e, bool ignore_wars);
bool can_sign_embargo(rc::Cpu& c, Player p, int32_t q, int32_t e, bool ignore_trade);
bool can_trade_maps(rc::Cpu& c, Player p, int32_t q);
bool can_trade_communications(rc::Cpu& c, Player p, int32_t q);
bool shares_landmass(rc::Cpu& c, Player p, int32_t q);
// Its treaty bits with q among `kinds` (0x0051c9a0); asked for the pact
// (1) or for bit 4 alone, bit 4 answers 1 by itself.
uint32_t has_treaty(rc::Cpu& c, Player p, int32_t q, uint32_t kinds);
// Whether it would trade `tech` with q (0x00437f80, slot 0xa4): none
// marked untradable, and only where each side that an AI plays likes the
// tech's flavours, by its civilization's, at least tech_trade_flavor_min.
bool would_trade_tech(rc::Cpu& c, Player p, int32_t tech, int32_t q);
bool trades_resource_with(rc::Cpu& c, Player p, int32_t q);
// Whether it exchanges a resource with q: as trades_resource_with, the
// second of its bytes for q set too.
bool exchanges_resource_with(rc::Cpu& c, Player p, int32_t q);
int32_t contact_count(rc::Cpu& c, Player p);
int32_t war_count(rc::Cpu& c, Player p, bool with_plotted);
int32_t pact_count(rc::Cpu& c, Player p);
int32_t alliances_with_count(rc::Cpu& c, Player p, int32_t ally);
int32_t allies_against_count(rc::Cpu& c, Player p, int32_t e);

// Contact, war and peace with q (civ3/game/diplomacy_war.cpp): whether their
// units meet, the contact that makes (unless `local`, through the network in
// a network game), war for a reason (its own, or a pact's or an alliance's
// with a third player), the end of their deals (`count`: in q's relation of
// deals broken) and peace.
void check_contact(rc::Cpu& c, Player p, int32_t q);
void make_contact(rc::Cpu& c, Player p, int32_t q, bool local);
void declare_war(rc::Cpu& c, Player p, int32_t q, int32_t reason);
void cancel_deals(rc::Cpu& c, Player p, int32_t q, bool count);
void make_peace(rc::Cpu& c, Player p, int32_t q);

// The AI's value of a deal (civ3/game/diplomacy_value.cpp): of peace with q,
// a mutual protection pact, a right of passage, an alliance or an embargo
// against e, communications with q, a strategic resource and a luxury, a
// city and a unit; the tech of q's that best makes up a difference of
// value; the third player whose regard for p in trades, pacts or passage
// a deal with other turns on; and its answer to a deal (slot 0x94).
int32_t peace_value(rc::Cpu& c, Player p, int32_t q);
int32_t pact_value(rc::Cpu& c, Player p, int32_t q);
int32_t passage_value(rc::Cpu& c, Player p, int32_t q);
int32_t alliance_value(rc::Cpu& c, Player p, int32_t q, int32_t e);
int32_t embargo_value(rc::Cpu& c, Player p, int32_t q, int32_t e);
int32_t communications_value(rc::Cpu& c, Player p, int32_t q);
int32_t strategic_value(rc::Cpu& c, Player p, int32_t good, bool offered, bool received);
int32_t luxury_value(rc::Cpu& c, Player p, int32_t good, bool offered, bool received);
int32_t city_value(rc::Cpu& c, Player p, int32_t id);
int32_t unit_value(rc::Cpu& c, Player p, int32_t id);
void tech_to_make_up(rc::Cpu& c, Player p, int32_t q, gaddr<int32_t> tech, gaddr<int32_t> have, gaddr<int32_t> want, bool over);
// The AI's offers (civ3/game/ai_diplomacy.cpp): a value marked up by
// haggling and its attitude toward other; the gold other adds to `have`
// toward `need`, at once or a turn, into `gold`; and its offer of peace to q,
// into the deal's lists, where what it asks is no more than q would give
// (by `insist`, at least as much): whether it offers it.
int32_t ai_adjust_value(rc::Cpu& c, Player p, int32_t other, int32_t value, bool haggle, bool by_attitude);
void ai_add_gold(rc::Cpu& c, Player p, int32_t other, gaddr<int32_t> gold, gaddr<int32_t> have, gaddr<int32_t> need, bool round,
                 bool a_turn);
bool ai_offer_peace(rc::Cpu& c, Player p, TripleList ask, TripleList give, int32_t q, bool insist);
int32_t third_of_relation_1(rc::Cpu& c, Player p, int32_t other);
int32_t third_of_relation_2(rc::Cpu& c, Player p, int32_t other);
int32_t third_of_relation_3(rc::Cpu& c, Player p, int32_t other);
int32_t consider_trade(rc::Cpu& c, Player p, TripleList theirs, TripleList ours, int32_t q,
                       uint32_t random_adjust, uint32_t by_attitude, bool unchecked, bool no_city_gift, gaddr<int32_t> shortfall,
                       gaddr<int32_t> lasting_shortfall, gaddr<int32_t> third);

// The review of its units at the start of its turn, slot 0x3c
// (civ3/game/player_turn.cpp).
void review_units(rc::Cpu& c, Player p);
// The start of its turn, slot 0x40 (the same file and section): the
// threat of intruders, its relations' decay, and an AI's grudges, wars and
// meetings with the people.
void begin_turn(rc::Cpu& c, Player p);

// The barbarians' new camp on a random tile, on the barbarians
// (civ3/game/world_turn.cpp).
void place_barbarian_camp(rc::Cpu& c, Player p);
// Each of its units' start of turn, but those the network holds in a
// network game [guess] (civ3/game/turn_loop.cpp).
void begin_unit_turns(rc::Cpu& c, Player p);

// What its units find (civ3/game/unit_finds.cpp): a goody hut's kind of
// outcome, by a draw of 20 against the odds of its difficulty (less one for
// a civilization of trait 2) [players::Outcome in unit_finds.cpp]; the
// outcome at (x, y), again as long as `done` stays 0; a hut taken by `u`
// (none: a city's), off its tile; a barbarian camp taken; a unit of a type
// at its capital, in a flag game.
int32_t hut_kind(rc::Cpu& c, Player p);
void hut_outcome(rc::Cpu& c, Player p, int32_t x, int32_t y, int32_t kind, gaddr<uint8_t> done, Unit u);
void take_goody_hut(rc::Cpu& c, Player p, int32_t x, int32_t y, Unit u);
void capture_camp(rc::Cpu& c, Player p, int32_t x, int32_t y);
void spawn_at_capital(rc::Cpu& c, Player p, int32_t type);
// Its new unit of `type` at (x, y) (civ3/game/unit_spawn.cpp), or none:
// none where the unit list is full, for no type, where another's unit holds
// the tile unless `occupied_ok`, or where `id` names a unit already. At `id`
// in the unit list (-1 for the first free slot); a person's takes its base
// type's first defending variant; set up (unit_init) with the barbarian
// `tribe`, of the leader kind and, other than -1, the race given; counted by
// the player and the game, its art loaded, a great leader named, and moved
// onto its tile; the wait cursor shown meanwhile.
Unit spawn_unit(rc::Cpu& c, Player p, int32_t type, int32_t x, int32_t y, int32_t tribe, int32_t id, uint8_t occupied_ok,
                int32_t leader_kind, int32_t race);
// A great leader's name for the unit: of its civilization's scientific
// leaders for a scientific leader where there are any, else of its military
// ones, the player's next of them, which moves on.
void name_leader(rc::Cpu& c, Player p, Unit u);

// Its workers' jobs (civ3/game/worker_jobs.cpp): whether it can do a job at
// (x, y), by the job's own conditions, the tech, the overlays the job needs
// and conflicts with, the territory and terrain of a job that changes it,
// and its resources; with `ask`, the screen player outside a network game
// confirms a job that replaces an improvement or builds by a colony. Whether
// a city of its connected to (x, y) has each resource the job needs.
bool can_do_worker_job(rc::Cpu& c, Player p, int32_t job, int32_t x, int32_t y, bool ask);
bool has_resources_for_job(rc::Cpu& c, Player p, int32_t job, int32_t x, int32_t y);

// Its cities' founding (civ3/game/city_founding.cpp). Its new city at (x, y)
// (C3X's Leader_create_city), at `id` in the city list or for -1 at a free
// slot: none past 512 cities, on a city or at an id in use; the units of
// others there despawned, the tile's terrain cleared of what a city clears
// and its improvements of what a city does not keep, the counts one more,
// the tile taken from the area of the city whose area it was in, and the
// city set up (cities::set_up). The name of its next city into `name`, 24
// bytes: from its civilization's list, round after round of it with "New"
// and a number, or a number for a list of none, the first that no city but
// `city` has.
City create_city(rc::Cpu& c, Player p, int32_t x, int32_t y, int32_t race, int32_t id, gaddr<const char> name,
                 bool recompute_borders);
void next_city_name(rc::Cpu& c, Player p, gaddr<char> name, City city);

// Its taking of cities (civ3/game/city_capture.cpp). A city taken by it
// (C3X's Leader_capture_city), by `u` (none for a culture flip or a
// propaganda's): the barbarians (player 0) raid it instead, its walls, gold,
// a citizen or its production, and their unit leaves; else, `involuntary`,
// its gold shared out, the city destroyed for a lone citizen of its owner's,
// or razed as the taker chooses (the AI by its razes_captured_city), else kept;
// `converted` (a culture flip), a person asked whether to take it, the AI by
// its accepts_converted_city. True for the barbarians (player 0), whether or not they
// raided it; false where it changed hands or went.
bool capture_city(rc::Cpu& c, Player p, City city, Unit u, bool involuntary, bool converted);
// The change of owner (C3X's Leader_do_capture_city): its capital's and
// spaceship's loss, buildings, units, counts and roads, its fields anew,
// its culture, its citizens' resistance, the replay, and the loser's end
// checked. False.
bool do_capture_city(rc::Cpu& c, Player p, City city, bool involuntary, bool converted);
// A city it takes razed: a count of the owner's toward it, half the city's
// citizens its slaves (RULE's captured unit of the owner's race), and the
// city razed.
void raze_captured_city(rc::Cpu& c, Player p, City city);
// Its new capital once `lost` is gone: the city of its others with the
// most citizens, units and citizens of its race, and cities of its among
// the 288 tiles around, with the palace; none without a city.
void choose_capital(rc::Cpu& c, Player p, City lost);
// Its spaceship's parts lost to `taker`, and the message of it to either of
// them on the screen.
void lose_spaceship(rc::Cpu& c, Player p, int32_t taker);

// Its turns of the loss of its capital, which make its cities' culture
// flips toward `other` likelier (civ3/game/city_flip.cpp); 0 toward itself.
int32_t capital_loss_turns(rc::Cpu& c, Player p, int32_t other);

// Its end (civ3/game/player_end.cpp), checked once it lost a city or a unit
// on `landmass` to `killer`: none for the barbarians; unless `forced`, a
// player of a city or of a unit that founds cities stays, in regicide one of
// a king. Else its contacts, cities, buildings and units go, an AI starts
// anew on the landmass once where the game's flags say so, its deals end,
// and the game ends for the person playing, won by the killer, or for the
// barbarians by the best score; another's end is a message. Whether it is
// out of the game.
bool check_elimination(rc::Cpu& c, Player p, int32_t landmass, int32_t killer, bool forced);

// The deals (civ3/game/diplomacy_deals.cpp):
// whether a deal with `other` that still runs holds an item of the kind
// and sub-kind; the tiles it explored revealed to `to`, or of those only
// its territory's; whether it may export the resource to `other` (none
// but a spare copy with `spare_only`; with `routed` along a trade route,
// `route_war` passed on), its export recorded and its end; an item of a
// deal from `other` applied, and one with other ended; a deal recorded
// with its lasting items, of which `b` is what it gives to other and is
// applied; and the deal with other that holds an item of the kind and
// sub-kind broken (`count_broken`: counted in other's relations where it
// still ran).
bool deal_holds(rc::Cpu& c, Player p, int32_t other, int32_t kind, int32_t sub);
void reveal_map(rc::Cpu& c, Player p, int32_t to, bool territory);
bool can_export(rc::Cpu& c, Player p, int32_t other, int32_t good, bool spare_only, int32_t route_war, bool routed);
bool record_export(rc::Cpu& c, Player p, int32_t to, int32_t good);
bool erase_export(rc::Cpu& c, Player p, int32_t other, int32_t good);
void apply_deal_item(rc::Cpu& c, Player p, int32_t other, int32_t kind, int32_t sub, int32_t amount);
void end_deal_item(rc::Cpu& c, Player p, int32_t other, int32_t kind, int32_t sub, int32_t amount);
void apply_trade(rc::Cpu& c, Player p, int32_t other, TripleList a, TripleList b);
void cancel_pact(rc::Cpu& c, Player p, int32_t other, int32_t kind, int32_t sub, bool count_broken);
// Its resource trades (the same file): whether it gets the resource for its
// own use; whether it gets it from a player in the game; how many players
// but itself it gets it from, and how many it trades it with without
// getting it; whether a trade route joins its capital to other's (not at war
// with it where `route_war` says so); and whether other may export the
// resource to it (as can_export).
bool uses_received_resource(rc::Cpu& c, Player p, int32_t good);
bool imports_resource(rc::Cpu& c, Player p, int32_t good);
int32_t count_resource_spare(rc::Cpu& c, Player p, int32_t good);
int32_t count_resource_offers(rc::Cpu& c, Player p, int32_t good);
bool trade_route_to(rc::Cpu& c, Player p, int32_t other, bool route_war);
bool can_import_from(rc::Cpu& c, Player p, int32_t other, int32_t good, bool spare_only, int32_t route_war, bool routed);

// The AI's evaluations (civ3/game/player_ai.cpp): a government's value
// (INT32_MIN for one of high war weariness while its own is 90 or more) and the
// best of those it has the tech for (slot 0x1c), the new government when its
// timer has run out (slot 0x20), the turn's countdown or draw of a revolution
// (slot 0x24) and its mobilization (slot 0x28); a tech's value (slot 0x54: `ai`
// its own research's, else a trade's, with a draw of `noise`), the research it
// suggests (slot 0x58) and the value of other's map to it (slot 0x5c, of
// other's territory alone with `own_territory`).
int32_t government_value(rc::Cpu& c, Player p, int32_t gov);
int32_t best_government(rc::Cpu& c, Player p);
void update_government(rc::Cpu& c, Player p);
void consider_revolution(rc::Cpu& c, Player p);
void consider_mobilization(rc::Cpu& c, Player p);
int32_t tech_value(rc::Cpu& c, Player p, int32_t tech, bool ai, bool noise);
int32_t suggest_research(rc::Cpu& c, Player p, uint32_t noise);
int32_t map_value(rc::Cpu& c, Player p, int32_t other, bool own_territory);

// The AI's choices in its vtable (civ3/game/ai_player.cpp): whether it takes
// a city whose people would go over to it (slot 0x14) and whether it razes
// one it captures (slot 0x18), and whether a deal with other whose turn has
// passed ends (slot 0x38, by the headers of both sides' records).
bool accepts_converted_city(rc::Cpu& c, Player p, City city);
bool razes_captured_city(rc::Cpu& c, Player p, City city);
bool deal_ends(rc::Cpu& c, Player p, TripleNode theirs, TripleNode mine, int32_t other);
// Its rates set toward science (slot 0x2c), its espionage toward the others
// (slot 0x30), and the unit it would disband first (slot 0x34).
void balance_rates(rc::Cpu& c, Player p);
void plan_espionage(rc::Cpu& c, Player p);
Unit unit_to_disband(rc::Cpu& c, Player p);
// The weakest city on a landmass of the players it is at war with or plots
// war against (slot 0x4c), and its units' standing orders (slot 0x60: the
// workers' jobs on the first pass, the others' orders on the second).
int32_t weakest_target_city(rc::Cpu& c, Player p, int32_t landmass);
void run_unit_orders(rc::Cpu& c, Player p, bool first);
// The city it would attack on a landmass, of the players it is at war with
// or plots war against, by its units' attack against the city's defence
// (0x00443f80), or -1; and its landmasses' bits and targets (slot 0x44).
int32_t best_target_city(rc::Cpu& c, Player p, int32_t landmass);
void recompute_landmasses(rc::Cpu& c, Player p, bool targets);

// What it can build and what it costs (civ3/game/player_builds.cpp): the
// cost factor of its difficulty (a person's, or `full`'s, 10), halved under
// accelerated production, at least 1, which food boxes take too; whether an
// improvement is plain (no palace, wonder, small wonder, wealth or spaceship
// part); an improvement's and a unit type's cost; whether its civilization
// may build a unit type (0 or 1); and whether it may build an improvement
// (`strict`: none of its cities building a one-of-a-kind improvement) or a
// unit type (`allow_kings`: a leader too).
int32_t food_cost_factor(rc::Cpu& c, Player p, bool full);
bool improvement_is_plain(rc::Cpu& c, Player unread, int32_t b);
int32_t improvement_cost(rc::Cpu& c, Player p, int32_t b, bool full);
int32_t unit_cost(rc::Cpu& c, Player p, int32_t type, bool full);
int32_t may_build_unit_type(rc::Cpu& c, Player p, int32_t type, int32_t unread);
bool can_build_improvement(rc::Cpu& c, Player p, int32_t b, bool strict);
bool can_build_unit(rc::Cpu& c, Player p, int32_t type, int32_t unread, bool allow_kings);

// What its turn asks of it (civ3/game/player_choices.cpp): whether a tech is
// reachable (known, or of an era with its prerequisites reachable); its
// research set anew (0, or the tech where it was already); its at_war byte
// toward a unit's owner (the barbarians for one of hidden nationality); its
// capital set (none for none), shown to the players with an embassy or a
// spy; its cities' slot 0x4c; the AI's best land unit type it has; its
// units of an AI strategy on a landmass; the tech of other's it values
// most; the city nearest a barbarian camp of a landmass (any for -1) within
// 10, with the camp's tribe; and the city of target's to sabotage or to win
// by propaganda, by id, -1 for none.
bool tech_reachable(rc::Cpu& c, Player p, int32_t tech);
int32_t set_research(rc::Cpu& c, Player p, int32_t tech);
uint8_t is_enemy_unit(rc::Cpu& c, Player p, Unit u);
void set_capital(rc::Cpu& c, Player p, City city);
void cities_rush_unit(rc::Cpu& c, Player p);
int32_t best_unit(rc::Cpu& c, Player p);
int32_t strategy_units_on(rc::Cpu& c, Player p, int32_t strategy, int32_t landmass);
int32_t best_tech_from(rc::Cpu& c, Player p, int32_t other);
City city_for_message(rc::Cpu& c, Player p, int32_t landmass, gaddr<int32_t> tribe);
int32_t ai_sabotage_target(rc::Cpu& c, Player unread, int32_t target);
int32_t ai_propaganda_target(rc::Cpu& c, Player p, int32_t target);
// Its table of improvements without building them anew, from its great
// wonders (civ3/game/player_hash.cpp).
void recompute_auto_improvements(rc::Cpu& c, Player p);

// Its arrays by record (civ3/game/object_lifetimes.cpp): freed, allocated
// (the resources' trades of none), cleared, and those by landmass allocated
// and freed.
void free_arrays(rc::Cpu& c, Player p);
void allocate_arrays(rc::Cpu& c, Player p);
void clear_arrays(rc::Cpu& c, Player p);
void allocate_landmass_arrays(rc::Cpu& c, Player p, int32_t count);
void free_landmass_arrays(rc::Cpu& c, Player p);

// The AI's offers at the start of its turn and what it keeps for a person of
// a hotseat game (civ3/game/ai_offers.cpp): a mutual protection pact with q,
// and an alliance and an embargo with q against a third player (into
// `third`), each put on the lists of offers where they are given; a
// greeting and a deal queued for a person by the AI `from`, and met.
bool ai_offer_pact(rc::Cpu& c, Player p, TripleList theirs, TripleList ours, int32_t q, uint32_t flag, uint32_t one);
bool ai_offer_alliance(rc::Cpu& c, Player p, TripleList theirs, TripleList ours, int32_t q, uint32_t flag, uint32_t one,
                       gaddr<int32_t> third);
bool ai_offer_embargo(rc::Cpu& c, Player p, TripleList theirs, TripleList ours, int32_t q, uint32_t flag, uint32_t one,
                      gaddr<int32_t> third);
void queue_ai_contact(rc::Cpu& c, Player p, int32_t from, int32_t kind);
void queue_ai_deal(rc::Cpu& c, Player p, int32_t message, int32_t arg, int32_t from, uint8_t no_audience, uint8_t meeting,
                   uint8_t their_proposal, TripleList ours, TripleList theirs);
void ai_greet(rc::Cpu& c, Player p, int32_t from);
void ai_propose(rc::Cpu& c, Player p, int32_t from);

// Its names (civ3/game/player_names.cpp): its custom leader's where they are
// set, else its civilization's, whose getters set the grammar's gender and
// plurality, as do the custom leader's name and title; its leader's gender;
// "he" or "she" into `out` (`size` bytes with the NUL); and its colours, as
// pixels of the screen's format.
gaddr<char> civ_adjective(rc::Cpu& c, Player p);
gaddr<char> civ_noun(rc::Cpu& c, Player p);
gaddr<char> civ_formal_name(rc::Cpu& c, Player p);
gaddr<char> leader_name(rc::Cpu& c, Player p);
gaddr<char> leader_title(rc::Cpu& c, Player p);
// The same texts for the callers that inline them (no call of the
// functions above).
gaddr<char> leader_name_text(rc::Cpu& c, Player p);
gaddr<char> leader_title_text(rc::Cpu& c, Player p);
int32_t leader_gender(rc::Cpu& c, Player p);
void leader_pronoun(rc::Cpu& c, Player p, gaddr<char> out, int32_t size);
// Its possessive, "his" or "her", in the same way (0x0055a130).
void leader_possessive(rc::Cpu& c, Player p, gaddr<char> out, int32_t size);
uint32_t civ_color(rc::Cpu& c, Player p);
uint32_t dark_color(rc::Cpu& c, Player p);
uint32_t color(rc::Cpu& c, Player p);
uint32_t text_color(rc::Cpu& c, Player p);

// Its units in production by AI strategy (units_in_production), of the
// first 20 strategies: those of a unit type added `count` to or taken from,
// at least 0 (civ3/game/city_orders.cpp).
void add_unit_strategies(rc::Cpu& c, Player p, int32_t type, int32_t count);
void remove_unit_strategies(rc::Cpu& c, Player p, int32_t type, int32_t count);

} // namespace players

// A TripleList's methods (civ3/game/diplomacy_deals.cpp): constructed
// empty, destructed and emptied, a node constructed, an item appended,
// and a node removed, which gives the one after it.
namespace triple_list {
TripleList construct(rc::Cpu& c, TripleList l);
void destruct(rc::Cpu& c, TripleList l);
void clear(rc::Cpu& c, TripleList l);
TripleNode construct_node(rc::Cpu& c, TripleNode n, int32_t a, int32_t b, int32_t item);
void append(rc::Cpu& c, TripleList l, int32_t a, int32_t b, int32_t item);
void prepend(rc::Cpu& c, TripleList l, int32_t a, int32_t b, int32_t item);
int32_t count(rc::Cpu& c, TripleList l);
TripleNode remove(rc::Cpu& c, TripleList l, TripleNode n);
} // namespace triple_list

// A PlayerHash's slots 4, 8 and 0xc (civ3/game/player_hash.cpp).
namespace player_hash {
void allocate(rc::Cpu& c, PlayerHash h);
void grow(rc::Cpu& c, PlayerHash h);
void shrink(rc::Cpu& c, PlayerHash h);
} // namespace player_hash

// The person's offer of a revolution to each government a tech allows
// (NEW_GOVERNMENT_AVAILABLE), on the main screen (civ3/game/player_techs.cpp).
namespace main_screen {
void new_government_available(rc::Cpu& c, gaddr<void> screen, int32_t tech);
// The person's request of a revolution, on the main screen
// (civ3/game/player_government.cpp).
void confirm_revolution(rc::Cpu& c, gaddr<void> screen);
} // namespace main_screen

// Whether a deal's item of `kind` and `sub_kind` lasts over turns
// (civ3/game/diplomacy.cpp); stdcall, its third argument unread.
namespace diplomacy {
bool item_lasts(rc::Cpu& c, int32_t kind, int32_t sub_kind, int32_t unread);
} // namespace diplomacy

} // namespace civ3

namespace civ3::culture {

// The culture a building earns `city` a turn by the player's reckoning
// (civ3/game/city_queries.cpp).
int32_t building_points(rc::Cpu& c, Culture self, int32_t b, City city);
// The CULT record of one culture over another's (stdcall,
// civ3/game/city_culture.cpp): the record whose ratio_percent the ratio
// in a hundred reaches.
// Citizens and espionage call 0x004f8c50 with this static receiver.
CIV3_GLOBAL(opinion_receiver, unknown_00a2a7e8, uint8_t);
int32_t opinion(rc::Cpu& c, gaddr<void> unused, int32_t mine, int32_t theirs);
// The turn's culture of its owner (civ3/game/city_culture.cpp): none under
// a government of catastrophic corruption; else its cities' income of the
// turn, never below none, added to the total, never below none, and the
// total's level.
void add_turn(rc::Cpu& c, Culture self);

} // namespace civ3::culture

namespace civ3::hash_table {

// Whether the table holds `key`, and its value into `value` unless that is
// null (civ3/game/city_queries.cpp).
bool look_up(rc::Cpu& c, PlayerHash h, int32_t key, gaddr<int32_t> value);

} // namespace civ3::hash_table

CIV3_NATIVE(thiscall, civ3::culture::building_points, culture_building_points);
CIV3_NATIVE(thiscall, civ3::culture::opinion, culture_opinion);
CIV3_NATIVE(thiscall, civ3::culture::add_turn, culture_add_turn);
CIV3_NATIVE(thiscall, civ3::hash_table::look_up, hash_table_look_up);
CIV3_NATIVE(thiscall, civ3::players::add_unit_strategies, player_add_unit_strategies);
CIV3_NATIVE(thiscall, civ3::players::remove_unit_strategies, player_remove_unit_strategies);
CIV3_NATIVE(thiscall, civ3::players::has_tech, player_has_tech);
CIV3_NATIVE(thiscall, civ3::players::count_aggression, player_count_aggression);
CIV3_NATIVE(thiscall, civ3::players::unit_type_lost, player_unit_type_lost);
CIV3_NATIVE(thiscall, civ3::players::hut_unit_type, player_hut_unit_type);
CIV3_NATIVE(thiscall, civ3::players::tech_chain_depth, player_tech_chain_depth);
CIV3_NATIVE(thiscall, civ3::players::create_city, player_create_city);
CIV3_NATIVE(thiscall, civ3::players::next_city_name, player_next_city_name);
CIV3_NATIVE(thiscall, civ3::players::capture_city, player_capture_city);
CIV3_NATIVE(thiscall, civ3::players::do_capture_city, player_do_capture_city);
CIV3_NATIVE(thiscall, civ3::players::raze_captured_city, player_raze_captured_city);
CIV3_NATIVE(thiscall, civ3::players::choose_capital, player_choose_capital);
CIV3_NATIVE(thiscall, civ3::players::lose_spaceship, player_lose_spaceship);
CIV3_NATIVE(thiscall, civ3::players::capital_loss_turns, player_capital_loss_turns);

CIV3_NATIVE(thiscall, civ3::players::check_elimination, player_check_elimination);
CIV3_NATIVE(thiscall, civ3::players::knows_tech_with_flags, player_knows_tech_with_flags);
CIV3_NATIVE(thiscall, civ3::culture::add, culture_add);
CIV3_NATIVE(thiscall, civ3::players::units_in_state_at, player_units_in_state_at);
CIV3_NATIVE(thiscall, civ3::players::is_hostile_unit, player_is_hostile_unit);
CIV3_NATIVE(thiscall, civ3::players::units_in_state_on, player_units_in_state_on);
CIV3_NATIVE(thiscall, civ3::players::capital_landmass, player_capital_landmass);
CIV3_NATIVE(thiscall, civ3::players::rivals_on_landmass, player_rivals_on_landmass);
CIV3_NATIVE(thiscall, civ3::players::foreign_cities_on, player_foreign_cities_on);
CIV3_NATIVE(thiscall, civ3::players::colonies_on_landmass, player_colonies_on_landmass);
CIV3_NATIVE(thiscall, civ3::players::airbases_on_landmass, player_airbases_on_landmass);
CIV3_NATIVE(thiscall, civ3::players::radar_towers_on_landmass, player_radar_towers_on_landmass);
CIV3_NATIVE(thiscall, civ3::players::count_wonders_with_flag, player_count_wonders_with_flag);
CIV3_NATIVE(thiscall, civ3::players::count_wonders_with_small_flag, player_count_wonders_with_small_flag);
CIV3_NATIVE(thiscall, civ3::players::has_wonder_doubling_happiness_of, player_has_wonder_doubling_happiness_of);
CIV3_NATIVE(thiscall, civ3::players::sees_tile, player_sees_tile);
CIV3_NATIVE(thiscall, civ3::players::has_wonder, player_has_wonder);
CIV3_NATIVE(thiscall, civ3::players::happiness, player_happiness);
CIV3_NATIVE(thiscall, civ3::players::optimal_city_count, player_optimal_city_count);
CIV3_NATIVE(thiscall, civ3::players::do_production_phase, player_do_production_phase);
CIV3_NATIVE(thiscall, civ3::players::set_treasury, player_set_treasury);
CIV3_NATIVE(thiscall, civ3::players::collect_income, player_collect_income);
CIV3_NATIVE(thiscall, civ3::players::cities_gold, player_cities_gold);
CIV3_NATIVE(thiscall, civ3::players::cities_corruption, player_cities_corruption);
CIV3_NATIVE(thiscall, civ3::players::gold_paid, player_gold_paid);
CIV3_NATIVE(thiscall, civ3::players::compute_income, player_compute_income);
CIV3_NATIVE(stdcall, civ3::players::unit_support, government_unit_support);
CIV3_NATIVE(thiscall, civ3::players::free_unit_count, player_free_unit_count);
CIV3_NATIVE(thiscall, civ3::players::maintenance_free_units, player_maintenance_free_units);
CIV3_NATIVE(thiscall, civ3::players::spare_unit_support, player_spare_unit_support);
CIV3_NATIVE(thiscall, civ3::players::units_maintenance, player_units_maintenance);
CIV3_NATIVE(thiscall, civ3::players::pay_unit_maintenance, player_pay_unit_maintenance);
CIV3_NATIVE(thiscall, civ3::players::improvements_maintenance, player_improvements_maintenance);
CIV3_NATIVE(thiscall, civ3::players::recompute_maintenance, player_recompute_maintenance);
CIV3_NATIVE(thiscall, civ3::players::sell_improvement, player_sell_improvement);
CIV3_NATIVE(thiscall, civ3::players::limit_rates, player_limit_rates);
CIV3_NATIVE(thiscall, civ3::players::recompute_economy, player_recompute_economy);
CIV3_NATIVE(thiscall, civ3::players::recompute_gains, player_recompute_gains);
CIV3_NATIVE(thiscall, civ3::players::gnp, player_gnp);
CIV3_NATIVE(thiscall, civ3::players::total_income, player_total_income);
CIV3_NATIVE(thiscall, civ3::players::expenses, player_expenses);
CIV3_NATIVE(thiscall, civ3::players::cities_science, player_cities_science);
CIV3_NATIVE(thiscall, civ3::players::in_science_age, player_in_science_age);
CIV3_NATIVE(thiscall, civ3::players::research_income, player_research_income);
CIV3_NATIVE(thiscall, civ3::players::research_turns_text, player_research_turns_text);
CIV3_NATIVE(thiscall, civ3::players::research_name, player_research_name);
CIV3_NATIVE(thiscall, civ3::players::tech_cost, player_tech_cost);
CIV3_NATIVE(thiscall, civ3::players::research_cost, player_research_cost);
CIV3_NATIVE(thiscall, civ3::players::research_turns, player_research_turns);
CIV3_NATIVE(thiscall, civ3::players::can_research, player_can_research);
CIV3_NATIVE(thiscall, civ3::players::advance_research, player_advance_research);
CIV3_NATIVE(thiscall, civ3::players::update_great_library, player_update_great_library);
CIV3_NATIVE(thiscall, civ3::players::choose_research, player_choose_research);
CIV3_NATIVE(thiscall, civ3::players::unlock_technology, player_unlock_technology);
CIV3_NATIVE(thiscall, civ3::players::after_new_tech, player_after_new_tech);
CIV3_NATIVE(thiscall, civ3::players::advance_era, player_advance_era);
CIV3_NATIVE(thiscall, civ3::players::enter_new_era, player_enter_new_era);
CIV3_NATIVE(thiscall, civ3::players::era_free_tech, player_era_free_tech);
CIV3_NATIVE(thiscall, civ3::players::barbarian_uprising, player_barbarian_uprising);
CIV3_NATIVE(thiscall, civ3::main_screen::new_government_available, main_screen_new_government_available);
CIV3_NATIVE(stdcall, civ3::players::anarchy_length, player_anarchy_length);
CIV3_NATIVE(thiscall, civ3::players::set_government, player_set_government);
CIV3_NATIVE(thiscall, civ3::players::choose_government, player_choose_government);
CIV3_NATIVE(thiscall, civ3::players::start_revolution, player_start_revolution);
CIV3_NATIVE(thiscall, civ3::players::war_weariness, player_war_weariness);
CIV3_NATIVE(thiscall, civ3::players::update_war_weariness, player_update_war_weariness);
CIV3_NATIVE(thiscall, civ3::players::start_golden_age, player_start_golden_age);
CIV3_NATIVE(thiscall, civ3::players::wonder_golden_age, player_wonder_golden_age);
CIV3_NATIVE(thiscall, civ3::players::set_science_age, player_set_science_age);
CIV3_NATIVE(thiscall, civ3::players::update_cities_and_units, player_update_cities_and_units);
CIV3_NATIVE(thiscall, civ3::players::place_barbarian_camp, player_place_barbarian_camp);
CIV3_NATIVE(thiscall, civ3::players::begin_unit_turns, player_begin_unit_turns);
CIV3_NATIVE(thiscall, civ3::main_screen::confirm_revolution, main_screen_confirm_revolution);
CIV3_NATIVE(thiscall, civ3::players::hut_kind, player_hut_kind);
CIV3_NATIVE(thiscall, civ3::players::hut_outcome, player_hut_outcome);
CIV3_NATIVE(thiscall, civ3::players::take_goody_hut, player_take_goody_hut);
CIV3_NATIVE(thiscall, civ3::players::capture_camp, player_capture_camp);
CIV3_NATIVE(thiscall, civ3::players::spawn_at_capital, player_spawn_at_capital);
CIV3_NATIVE(thiscall, civ3::players::spawn_unit, player_spawn_unit);
CIV3_NATIVE(thiscall, civ3::players::name_leader, player_name_leader);
CIV3_NATIVE(thiscall, civ3::players::can_do_worker_job, player_can_do_worker_job);
CIV3_NATIVE(thiscall, civ3::players::has_resources_for_job, player_has_resources_for_job);
CIV3_NATIVE(thiscall, civ3::players::embassy_or_spy, player_embassy_or_spy);
CIV3_NATIVE(thiscall, civ3::players::can_sign_pact, player_can_sign_pact);
CIV3_NATIVE(thiscall, civ3::players::can_sign_passage, player_can_sign_passage);
CIV3_NATIVE(thiscall, civ3::players::can_sign_alliance, player_can_sign_alliance);
CIV3_NATIVE(thiscall, civ3::players::can_sign_embargo, player_can_sign_embargo);
CIV3_NATIVE(thiscall, civ3::players::can_trade_maps, player_can_trade_maps);
CIV3_NATIVE(thiscall, civ3::players::can_trade_communications, player_can_trade_communications);
CIV3_NATIVE(thiscall, civ3::players::shares_landmass, player_shares_landmass);
CIV3_NATIVE(thiscall, civ3::players::trades_resource_with, player_trades_resource_with);
CIV3_NATIVE(thiscall, civ3::players::exchanges_resource_with, player_exchanges_resource_with);
CIV3_NATIVE(thiscall, civ3::players::contact_count, player_contact_count);
CIV3_NATIVE(thiscall, civ3::players::war_count, player_war_count);
CIV3_NATIVE(thiscall, civ3::players::pact_count, player_pact_count);
CIV3_NATIVE(thiscall, civ3::players::alliances_with_count, player_alliances_with_count);
CIV3_NATIVE(thiscall, civ3::players::allies_against_count, player_allies_against_count);
CIV3_NATIVE(thiscall, civ3::players::peace_value, player_peace_value);
CIV3_NATIVE(thiscall, civ3::players::ai_adjust_value, player_ai_adjust_value);
CIV3_NATIVE(thiscall, civ3::players::ai_add_gold, player_ai_add_gold);
CIV3_NATIVE(thiscall, civ3::players::ai_offer_peace, player_ai_offer_peace);
CIV3_NATIVE(thiscall, civ3::players::pact_value, player_pact_value);
CIV3_NATIVE(thiscall, civ3::players::passage_value, player_passage_value);
CIV3_NATIVE(thiscall, civ3::players::alliance_value, player_alliance_value);
CIV3_NATIVE(thiscall, civ3::players::embargo_value, player_embargo_value);
CIV3_NATIVE(thiscall, civ3::players::communications_value, player_communications_value);
CIV3_NATIVE(thiscall, civ3::players::strategic_value, player_strategic_value);
CIV3_NATIVE(thiscall, civ3::players::luxury_value, player_luxury_value);
CIV3_NATIVE(thiscall, civ3::players::city_value, player_city_value);
CIV3_NATIVE(thiscall, civ3::players::unit_value, player_unit_value);
CIV3_NATIVE(thiscall, civ3::players::tech_to_make_up, player_tech_to_make_up);
CIV3_NATIVE(thiscall, civ3::players::third_of_relation_1, player_third_of_relation_1);
CIV3_NATIVE(thiscall, civ3::players::third_of_relation_2, player_third_of_relation_2);
CIV3_NATIVE(thiscall, civ3::players::third_of_relation_3, player_third_of_relation_3);
CIV3_NATIVE(thiscall, civ3::players::consider_trade, player_consider_trade);
CIV3_NATIVE(stdcall, civ3::diplomacy::item_lasts, diplomacy_item_lasts);
CIV3_NATIVE(thiscall, civ3::players::check_contact, player_check_contact);
CIV3_NATIVE(thiscall, civ3::players::make_contact, player_make_contact);
CIV3_NATIVE(thiscall, civ3::players::declare_war, player_declare_war);
CIV3_NATIVE(thiscall, civ3::players::cancel_deals, player_cancel_deals);
CIV3_NATIVE(thiscall, civ3::players::make_peace, player_make_peace);
CIV3_NATIVE(thiscall, civ3::players::review_units, player_review_units);
CIV3_NATIVE(thiscall, civ3::players::begin_turn, player_begin_turn);
CIV3_NATIVE(thiscall, civ3::triple_list::construct, triple_list_construct);
CIV3_NATIVE(thiscall, civ3::triple_list::destruct, triple_list_destruct);
CIV3_NATIVE(thiscall, civ3::triple_list::clear, triple_list_clear);
CIV3_NATIVE(thiscall, civ3::triple_list::construct_node, triple_node_construct);
CIV3_NATIVE(thiscall, civ3::triple_list::append, triple_list_append);
CIV3_NATIVE(thiscall, civ3::triple_list::prepend, triple_list_prepend);
CIV3_NATIVE(thiscall, civ3::triple_list::count, triple_list_count);
CIV3_NATIVE(thiscall, civ3::triple_list::remove, triple_list_remove);
CIV3_NATIVE(thiscall, civ3::players::deal_holds, player_deal_holds);
CIV3_NATIVE(thiscall, civ3::players::reveal_map, player_reveal_map);
CIV3_NATIVE(thiscall, civ3::players::can_export, player_can_export);
CIV3_NATIVE(thiscall, civ3::players::record_export, player_record_export);
CIV3_NATIVE(thiscall, civ3::players::erase_export, player_erase_export);
CIV3_NATIVE(thiscall, civ3::players::apply_deal_item, player_apply_deal_item);
CIV3_NATIVE(thiscall, civ3::players::end_deal_item, player_end_deal_item);
CIV3_NATIVE(thiscall, civ3::players::apply_trade, player_apply_trade);
CIV3_NATIVE(thiscall, civ3::players::cancel_pact, player_cancel_pact);
CIV3_NATIVE(thiscall, civ3::players::uses_received_resource, player_uses_received_resource);
CIV3_NATIVE(thiscall, civ3::players::imports_resource, player_imports_resource);
CIV3_NATIVE(thiscall, civ3::players::count_resource_spare, player_count_resource_spare);
CIV3_NATIVE(thiscall, civ3::players::count_resource_offers, player_count_resource_offers);
CIV3_NATIVE(thiscall, civ3::players::trade_route_to, player_trade_route_to);
CIV3_NATIVE(thiscall, civ3::players::can_import_from, player_can_import_from);
CIV3_NATIVE(thiscall, civ3::players::has_treaty, player_has_treaty);
CIV3_NATIVE(thiscall, civ3::players::would_trade_tech, player_would_trade_tech);
CIV3_NATIVE(thiscall, civ3::players::government_value, player_ai_government_value);
CIV3_NATIVE(thiscall, civ3::players::best_government, player_best_government);
CIV3_NATIVE(thiscall, civ3::players::update_government, player_update_government);
CIV3_NATIVE(thiscall, civ3::players::consider_revolution, player_consider_revolution);
CIV3_NATIVE(thiscall, civ3::players::consider_mobilization, player_consider_mobilization);
CIV3_NATIVE(thiscall, civ3::players::tech_value, player_ai_tech_value);
CIV3_NATIVE(thiscall, civ3::players::suggest_research, player_suggest_research);
CIV3_NATIVE(thiscall, civ3::players::map_value, player_ai_map_value);
CIV3_NATIVE(thiscall, civ3::players::accepts_converted_city, player_accepts_converted_city);
CIV3_NATIVE(thiscall, civ3::players::razes_captured_city, player_razes_captured_city);
CIV3_NATIVE(thiscall, civ3::players::deal_ends, player_deal_ends);
CIV3_NATIVE(thiscall, civ3::players::balance_rates, player_balance_rates);
CIV3_NATIVE(thiscall, civ3::players::plan_espionage, player_plan_espionage);
CIV3_NATIVE(thiscall, civ3::players::unit_to_disband, player_unit_to_disband);
CIV3_NATIVE(thiscall, civ3::players::weakest_target_city, player_weakest_target_city);
CIV3_NATIVE(thiscall, civ3::players::run_unit_orders, player_run_unit_orders);
CIV3_NATIVE(thiscall, civ3::players::best_target_city, player_best_target_city);
CIV3_NATIVE(thiscall, civ3::players::recompute_landmasses, player_recompute_landmasses);
CIV3_NATIVE(thiscall, civ3::players::tech_reachable, player_tech_reachable);
CIV3_NATIVE(thiscall, civ3::players::set_research, player_set_research);
CIV3_NATIVE(thiscall, civ3::players::is_enemy_unit, player_is_enemy_unit);
CIV3_NATIVE(thiscall, civ3::players::set_capital, player_set_capital);
CIV3_NATIVE(thiscall, civ3::players::cities_rush_unit, player_cities_rush_unit);
CIV3_NATIVE(thiscall, civ3::players::best_unit, player_best_unit);
CIV3_NATIVE(thiscall, civ3::players::strategy_units_on, player_strategy_units_on);
CIV3_NATIVE(thiscall, civ3::players::best_tech_from, player_best_tech_from);
CIV3_NATIVE(thiscall, civ3::players::city_for_message, player_city_for_message);
CIV3_NATIVE(thiscall, civ3::players::ai_sabotage_target, player_ai_sabotage_target);
CIV3_NATIVE(thiscall, civ3::players::ai_propaganda_target, player_ai_propaganda_target);
CIV3_NATIVE(thiscall, civ3::players::recompute_auto_improvements, player_recompute_auto_improvements);
CIV3_NATIVE(thiscall, civ3::player_hash::allocate, player_hash_allocate);
CIV3_NATIVE(thiscall, civ3::player_hash::grow, player_hash_grow);
CIV3_NATIVE(thiscall, civ3::player_hash::shrink, player_hash_shrink);
CIV3_NATIVE(thiscall, civ3::players::free_arrays, player_free_arrays);
CIV3_NATIVE(thiscall, civ3::players::allocate_arrays, player_allocate_arrays);
CIV3_NATIVE(thiscall, civ3::players::clear_arrays, player_clear_arrays);
CIV3_NATIVE(thiscall, civ3::players::allocate_landmass_arrays, player_allocate_landmass_arrays);
CIV3_NATIVE(thiscall, civ3::players::free_landmass_arrays, player_free_landmass_arrays);
CIV3_NATIVE(thiscall, civ3::players::ai_offer_pact, player_ai_offer_pact);
CIV3_NATIVE(thiscall, civ3::players::ai_offer_alliance, player_ai_offer_alliance);
CIV3_NATIVE(thiscall, civ3::players::ai_offer_embargo, player_ai_offer_embargo);
CIV3_NATIVE(thiscall, civ3::players::queue_ai_contact, player_queue_ai_contact);
CIV3_NATIVE(thiscall, civ3::players::queue_ai_deal, player_queue_ai_deal);
CIV3_NATIVE(thiscall, civ3::players::ai_greet, player_ai_greet);
CIV3_NATIVE(thiscall, civ3::players::ai_propose, player_ai_propose);
CIV3_NATIVE(thiscall, civ3::players::food_cost_factor, player_food_cost_factor);
CIV3_NATIVE(thiscall, civ3::players::improvement_is_plain, player_improvement_is_plain);
CIV3_NATIVE(thiscall, civ3::players::improvement_cost, player_improvement_cost);
CIV3_NATIVE(thiscall, civ3::players::unit_cost, player_unit_cost);
CIV3_NATIVE(thiscall, civ3::players::may_build_unit_type, player_may_build_unit_type);
CIV3_NATIVE(thiscall, civ3::players::can_build_improvement, player_can_build_improvement);
CIV3_NATIVE(thiscall, civ3::players::can_build_unit, player_can_build_unit);
CIV3_NATIVE(thiscall, civ3::players::civ_adjective, player_civ_adjective);
CIV3_NATIVE(thiscall, civ3::players::civ_noun, player_civ_noun);
CIV3_NATIVE(thiscall, civ3::players::civ_formal_name, player_civ_formal_name);
CIV3_NATIVE(thiscall, civ3::players::leader_name, player_leader_name);
CIV3_NATIVE(thiscall, civ3::players::leader_title, player_leader_title);
CIV3_NATIVE(thiscall, civ3::players::leader_gender, player_leader_gender);
CIV3_NATIVE(thiscall, civ3::players::leader_pronoun, player_leader_pronoun);
CIV3_NATIVE(thiscall, civ3::players::leader_possessive, player_leader_possessive);
CIV3_NATIVE(thiscall, civ3::players::civ_color, player_civ_color);
CIV3_NATIVE(thiscall, civ3::players::color, player_color);
CIV3_NATIVE(thiscall, civ3::players::text_color, player_text_color);
CIV3_NATIVE(thiscall, civ3::players::dark_color, player_dark_color);

CIV3_NATIVE(thiscall, civ3::players::is_human, player_is_human);
CIV3_NATIVE(thiscall, civ3::rings::delete_with, ring_delete);
CIV3_NATIVE(thiscall, civ3::players::set_relation, player_set_relation);
CIV3_NATIVE(thiscall, civ3::players::in_game, player_in_game);
CIV3_NATIVE(thiscall, civ3::players::destruct_base, player_base_destruct);
CIV3_NATIVE(thiscall, civ3::players::destruct, player_destruct);
CIV3_NATIVE(thiscall, civ3::players::delete_base, player_base_delete);
CIV3_NATIVE(thiscall, civ3::players::delete_with, player_delete);

CIV3_NATIVE(thiscall, civ3::players::find_enemy_near, player_find_enemy_near);
