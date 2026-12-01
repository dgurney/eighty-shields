#pragma once

#include <new>

#include "civ3/engine/dataio.h"
#include "civ3/game/city.h"
#include "civ3/exe_names.h"
#include "civ3/by_value.h"
#include "civ3/classes.h"

// The players: 32 of them in a static array, which the
// community calls Leader. Not to be confused with the scenario's LEAD
// records (biq::Leader, civ3/include/civ3/game/biq/leader.h), from which a
// game's players are set up.
// The constructor and the saved
// record's write, read and size are in civ3/game/player.cpp.
namespace civ3 {

struct GameState;

struct Unit;
struct City;
struct TripleList;

struct TripleNode;
struct EspionageChoice;
struct MapBuilding;

// A node of a TripleList: three dwords, linked both ways.
struct TripleNode {
	// Its vtable alone; its makers fill it in.
	TripleNode() = default;
	// A node of the item, linked to none.
	TripleNode(int32_t a, int32_t b, int32_t item);
	virtual ~TripleNode() = default;
	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
	// Slot 0, its scalar deleting destructor.
	virtual void delete_with(uint32_t flags);
	int32_t item[3];                   // 0x04
	TripleNode* next;            // 0x10
	TripleNode* prev;            // 0x14
	CIV3_FIELDS(vtable, item, next, prev)
};

// A list of three-dword items, of which a player has three arrays of 32, one
// list per other player; its methods are hand-written (triple_list below).
struct TripleList {
	// Empty.
	TripleList();
	// Its nodes deleted, and it emptied.
	virtual ~TripleList();
	// Its vtable's one slot, its scalar deleting destructor, is called by
	// nothing.
	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
	int32_t count;                     // 0x04
	TripleNode* head;            // 0x08
	TripleNode* tail;            // 0x0c
	CIV3_FIELDS(vtable, count, head, tail)

	TripleList* delete_with(uint32_t flags);

	void clear();
	void append(int32_t a, int32_t b, int32_t item);
	void prepend(int32_t a, int32_t b, int32_t item);
	int32_t get_count();
	TripleNode* remove(TripleNode* n);
};

// A player's culture: a record of its own, "CULT", of 0x1c to 0x2b, with
// the base DataIO's vtable methods.
struct Culture : DataIO {
	// The DataIO base: 0x00
	const DataIO& io() const { return *this; }
	Culture();
	Vtable dataio_class() const override;
	DataIO* delete_this(uint32_t) override;
	uint32_t record_size(GameState&) override;
	int32_t level;                     // 0x1c, of the RULE's culture levels (culture_add_turn)
	int32_t total;                     // 0x20, the culture points, never below none
	int32_t per_turn;                  // 0x24, its cities' culture of the last turn, never below none
	int32_t owner;                     // 0x28, the player; -1 from the constructor
	CIV3_FIELDS(io, level, total, per_turn, owner)
	CIV3_SAVE_FIELDS((level, 0x1c, 0x4), (total, 0x20, 0x4), (per_turn, 0x24, 0x4), (owner, 0x28, 0x4))

	// Its points more by n, not below 0 (a sacrifice's, civ3/game/unit_life.cpp).
	// Returns them.
	int32_t add(int32_t n);
	// The culture a building earns `city` a turn by the player's reckoning
	// (civ3/game/city_queries.cpp).
	int32_t building_points(GameState&, int32_t b, City* city);
	// The turn's culture of its owner (civ3/game/city_culture.cpp): none under
	// a government of catastrophic corruption; else its cities' income of the
	// turn, never below none, added to the total, never below none, and the
	// total's level.
	void add_turn(GameState&);
};

inline constexpr SavedRange<Culture> culture_block = CIV3_SAVED(Culture, level, owner);

// A player's espionage, of two kinds: a record of its own, "ESPN", of 0x1c
// to 0x3b, the diplomat's (kind 1) and the spy's (2), with the mission it
// runs. Its constructor is not hand-written.
struct Espionage : DataIO {
	// The DataIO base: 0x00
	const DataIO& io() const { return *this; }
	explicit Espionage(int32_t kind);
	Vtable dataio_class() const override;
	DataIO* delete_this(uint32_t) override;
	uint32_t record_size(GameState&) override;
	virtual uint8_t can_run_mission(GameState&);
	int32_t owner;                     // 0x1c, the player; -1 from the constructor
	uint8_t chance;                    // 0x20, of the mission's success, in percent
	uint8_t unknown_21[3];             // 0x21
	int32_t mission;                   // 0x24, an ESPN record
	int32_t kind;                      // 0x28, the constructor's argument: 1 or 2
	int32_t city;                      // 0x2c, the mission's target, an id
	int32_t city_owner;                // 0x30, its owner as the mission is set up
	int32_t unknown_34;                // 0x34, -1 from every start
	int32_t cost;                      // 0x38, in gold
	CIV3_FIELDS(io, owner, chance, unknown_21, mission, kind, city, city_owner, unknown_34, cost)
	CIV3_SAVE_FIELDS((owner, 0x1c, 0x4), (chance, 0x20, 0x1), (unknown_21, 0x21, 0x3), (mission, 0x24, 0x4), (kind, 0x28, 0x4),
	                 (city, 0x2c, 0x4), (city_owner, 0x30, 0x4), (unknown_34, 0x34, 0x4), (cost, 0x38, 0x4))

	// The vtable's slot after DataIO's five: whether it can act (its
	// owner's capital and diplomacy's tech, or its intelligence agency).
	static constexpr uint32_t can_act = 0x14;

	int32_t mission_cost(GameState&, int32_t mission, int32_t city);
	// Choose cost/safety level (0..2, or -1 if cancelled) and write resulting cost and chance.
	int32_t choose_level(GameState&, int32_t mission, int32_t city, int32_t* cost, int32_t* chance, EspionageChoice* choice);
	void set_up(GameState&, int32_t chance, int32_t city, int32_t unknown_34, int32_t cost, int32_t mission);
	void carry_out(GameState&);
	// Mission starters (return whether the mission proceeded).
	bool start(GameState&, int32_t mission, int32_t target, EspionageChoice* choice);
	bool start_embassy(GameState&, int32_t target, EspionageChoice* choice);
	bool start_investigation(GameState&, int32_t target, EspionageChoice* choice);
	bool start_tech_theft(GameState&, int32_t target, EspionageChoice* choice);
	bool start_map_theft(GameState&, int32_t target, EspionageChoice* choice);
	bool start_planting(GameState&, int32_t target, EspionageChoice* choice);
	bool start_plans_theft(GameState&, int32_t target, EspionageChoice* choice);
	bool start_propaganda(GameState&, int32_t target, EspionageChoice* choice);
	bool start_sabotage(GameState&, int32_t target, EspionageChoice* choice);
	bool start_exposure(GameState&, int32_t target, EspionageChoice* choice);
	// Mission outcomes invoked by carry_out.
	void establish_embassy(GameState&);
	void investigate_city(GameState&);
	void steal_tech(GameState&);
	void steal_world_map(GameState&);
	void plant_spy(GameState&);
	void steal_plans(GameState&);
	void spread_propaganda(GameState&);
	void sabotage_production(GameState&);
	void expose_spy(GameState&);
	bool can_run(GameState&, int32_t m, int32_t q);
};

struct SpyEspionage : Espionage {
	SpyEspionage();
	Vtable dataio_class() const override;
	uint8_t can_run_mission(GameState&) override;
};

struct DiplomatEspionage : Espionage {
	DiplomatEspionage();
	Vtable dataio_class() const override;
	uint8_t can_run_mission(GameState&) override;
};

inline constexpr SavedRange<Espionage> espionage_block = CIV3_SAVED(Espionage, owner, cost);

// A queue of up to 256 dwords in a ring; its methods are not identified.
struct Ring {
	// Empty and unchanged.
	Ring();
	// Its fields cleared as at its construction.
	virtual ~Ring();
	// Its vtable's slots are called by nothing.
	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
	uint8_t changed;                   // 0x004
	uint8_t pad0[3];
	int32_t start;                     // 0x008, the first item's index
	int32_t count;                     // 0x00c
	int32_t items[256];                // 0x010, the i'th of them at (start + i) % 256
	CIV3_FIELDS(vtable, changed, start, count, items)

	Ring* delete_with(uint32_t flags);
};

// A hash table, not saved (C3X's Hash_Table): `buckets` holds {key, value}
// pairs, which a look-up probes from the slot key_index gives, one after
// another round to it. The player's holds the improvements its cities have
// without building them (C3X's Auto_Improvements): a building's index for
// all of them, (landmass + 1) * the building count + the index for those on
// a landmass.
struct PlayerHashBucket {
	int32_t key;
	uint32_t value;
	CIV3_FIELDS(key, value)
};
static_assert(offsetof(PlayerHashBucket, value) == 4);
static_assert(sizeof(PlayerHashBucket) == 8);

// The hash's base, whose vtable (player_hash_base_vtable) has its
// destructor and pure slots, and the hash (player_hash_vtable).
struct PlayerHashBase {
	// No buckets, and the mask of the first 32.
	PlayerHashBase();
	// Its buckets freed.
	virtual ~PlayerHashBase();
	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
	virtual void allocate_buckets();
	virtual void grow_buckets();
	virtual bool is_too_full();
	virtual uint32_t bucket_for(int32_t key);
	PlayerHashBucket* buckets;   // 0x04, bucket_count {key, value} pairs, or null; freed by the destructor
	int32_t count;                     // 0x08
	int32_t bucket_count;              // 0x0c
	uint32_t mask;                     // 0x10, 0x1f from the constructor
	CIV3_FIELDS(vtable, buckets, count, bucket_count, mask)

	// A bucket's bytes, its key first.
	static constexpr uint32_t bucket_size = sizeof(PlayerHashBucket);
};

// The hash's slots that are called through it (thiscall,
// civ3/game/player_hash.cpp): its first 32 buckets, empty (allocate); the
// buckets doubled, with the keys put back (grow); whether it is more than
// half full, which grows it before a key goes in (too_full); and a key's
// first bucket ((key) -> index).
struct PlayerHash : PlayerHashBase {
	Vtable class_vtable() const override;
	void allocate_buckets() override;
	void grow_buckets() override;
	bool is_too_full() override;
	uint32_t bucket_for(int32_t key) override;

	PlayerHash* delete_with(uint32_t flags);
	uint32_t too_sparse();

	void shrink();

	// Whether the table holds `key`, and its value into `value` unless that is
	// null (civ3/game/city_queries.cpp).
	bool look_up(int32_t key, int32_t* value);

	uint32_t too_full();
};

// A player, of a class with an abstract base: the base
// has all the fields and the record functions, the class only overrides the
// virtual methods. The record is the DataIO's block, 0x1c to 0x15b7, and raw
// data after it: the lists, the arrays the pointers at 0x15dc to 0x1618
// hold, the three records of the culture and espionage, the research goals
// and nine dwords. "Other" indexes another player.
struct PlayerBase : DataIO {
	// The DataIO base: 0x0000, "LEAD"; its vtable is the player's
	const DataIO& io() const { return *this; }
	PlayerBase();
	// Its arrays freed, then its members' destructors: the table's buckets,
	// its lists' nodes, the ring cleared, its records'. The player's own
	// destructor (0x005399b0) is the same code.
	~PlayerBase() override;
	// Its arrays by record and by landmass freed.
	void free_arrays();
	void free_landmass_arrays();
	Vtable dataio_class() const override;
	DataIO* delete_this(uint32_t) override;
	uint32_t write(GameState&, void*) override;
	uint32_t read(GameState&, void*) override;
	uint32_t record_size(GameState&) override;
	virtual uint8_t accepts_converted_city(GameState&, City*);
	virtual int32_t attitude_toward(GameState&, int32_t, int32_t);
	virtual void balance_rates(GameState&);
	virtual int32_t best_government(GameState&);
	virtual int32_t choose_research(GameState&, uint32_t);
	virtual void cities_rush_unit(GameState&);
	virtual void consider_mobilization(GameState&);
	virtual void consider_revolution(GameState&);
	virtual int32_t consider_trade(GameState&, TripleList*, TripleList*, int32_t, uint32_t, uint32_t, bool, bool, int32_t*, int32_t*, int32_t*);
	virtual uint8_t deal_ends(GameState&, TripleNode*, TripleNode*, int32_t);
	virtual int32_t eight();
	virtual void expire_deals(GameState&);
	virtual void hold_meeting(GameState&, int32_t, bool);
	virtual void make_alliance_peace(GameState&, int32_t);
	virtual int32_t map_value(GameState&, int32_t, bool);
	virtual int32_t mood_toward(GameState&, int32_t, int32_t);
	virtual void negotiate_with(GameState&, int32_t);
	virtual void plan_espionage(GameState&);
	virtual void propose_treaties(GameState&, int32_t);
	virtual uint8_t razes_captured_city(GameState&, City*);
	virtual void recompute_landmasses(GameState&, bool);
	virtual int32_t relation_score(GameState&, int32_t);
	virtual uint8_t roll_to_declare_war(GameState&, int32_t);
	virtual int32_t tech_value(GameState&, int32_t, bool, bool);
	virtual Unit* unit_to_disband(GameState&);
	virtual void update_government(GameState&);
	virtual int32_t weakest_target_city(GameState&, int32_t);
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
	Float<float> score;                // 0x004c, the score that the Hall of Fame keeps, truncated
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
	FixedString<32> tech_acquired_first_source; // 0x00ad
	FixedString<32> tech_acquired_second_source; // 0x00cd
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
	CityOrder kept_queue[9];    // 0x10b0
	int32_t colour;                    // 0x10f8, its colours, a scheme of player_palettes
	// The new game's screen's custom leader and civilization (NewGame's
	// leader_name to unknown_198, copied as one block); a player whose
	// leader's name is set has them instead of its civilization's.
	FixedString<0x20> custom_leader_name; // 0x10fc
	FixedString<0x18> custom_leader_title; // 0x111c
	FixedString<0x28> custom_formal_name; // 0x1134
	FixedString<0x28> custom_noun;     // 0x115c, the civilization's noun where it is set
	FixedString<0x28> custom_adjective; // 0x1184, and its adjective
	int32_t custom_gender;             // 0x11ac, the leader's gender where custom_leader_name is set
	int32_t custom_198;                // 0x11b0, NewGame's unknown_198
	uint8_t arrays_allocated;         // 0x11b4, whether the arrays at 0x15dc to 0x15fc, 0x1614 and 0x1618 are
	int8_t destroyed_by;               // 0x11b5, the player that ended it (players::check_elimination); -1 from the constructor
	uint8_t pad1[2];
	Float<float> score_parts[4];       // 0x11b8, the averages of the score's parts: happy citizens, content, territory, future techs
	int32_t airbase_count;             // 0x11c8, as players_airbase_count
	int32_t victory_points[4];         // 0x11cc, [0] the victory points (the score where Game::flags has 0x26000, the Hall of Fame's), [1] flag units owed, [2] the victory locations' share of [0]
	int32_t radar_tower_count;         // 0x11dc, as players_radar_tower_count
	int32_t outpost_count;             // 0x11e0, as players_outpost_count
	uint8_t hotseat_accepted[32];      // 0x11e4, by other: it has accepted their deal in a hotseat game
	FixedString<0x104> password;       // 0x1204, a multiplayer game's [guess: its length]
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
	int16_t* building_counts;    // 0x15dc, by BLDG record
	int16_t* improvements_ordered; // 0x15e0, by BLDG record
	int16_t* improvement_weights; // 0x15e4, by BLDG record
	int32_t* small_wonder_cities; // 0x15e8, by BLDG record, -1 from the allocation: the id of the city that has the small wonder
	uint8_t* small_wonders_announced; // 0x15ec, by BLDG record: 1 once one of its cities can build the small wonder (city_do_upkeep)
	int16_t* unit_type_counts;   // 0x15f0, by PRTO record
	int16_t* units_ordered;      // 0x15f4, by PRTO record
	int16_t* unit_weights;       // 0x15f8, by PRTO record
	int16_t* spaceship_parts;    // 0x15fc, its count of each spaceship part (Rules::spaceship_part_count), lost with its capital
	int32_t* unknown_1600;       // 0x1600, by landmass
	int32_t* unknown_1604;       // 0x1604, by landmass
	int32_t* unknown_1608;       // 0x1608, by landmass, a city's id or -1 (a city that changes hands is cleared); -1 from the record's read
	int32_t* unknown_160c;       // 0x160c, by landmass, as unknown_1608
	int32_t* cities_on_landmass; // 0x1610, by landmass
	uint8_t* unknown_1614;       // 0x1614, by GOOD record, 32 players and 3 bytes each: the resources traded
	uint8_t* spare_resources;       // 0x1618, by GOOD record: its spare copies of the resource
	TripleList lists[32];       // 0x161c, by other: the deals with it
	Culture culture;            // 0x181c
	// The original's array of two espionages, its slots made as the two
	// kinds, each a class of its own.
	DiplomatEspionage diplomat_espionage; // 0x1848, kind 1
	SpyEspionage spy_espionage;     // 0x1884, kind 2
	// An espionage record by its slot: the diplomat's (0) or the spy's (1).
	Espionage* espionage_record(int32_t k) {
		return k == 0 ? static_cast<Espionage*>(&diplomat_espionage) : &spy_espionage;
	}
	Ring research_goals;        // 0x18c0, the science advisor's queue of techs to research
	TripleList hotseat_offers[32]; // 0x1cd0, by other: what it offers it in a hotseat game's deal; saved from minor 3 on
	TripleList lists_1ed0[32];  // 0x1ed0, by other; saved from minor 6 on
	PlayerHash hash;            // 0x20d0, not saved
	// A bit of `flags`: the person has seen the plague's popup (VERBOSE_PLAGUE),
	// after which a city's plague is told by a summary (cities::catch_plague).
	static constexpr uint32_t plague_popup_shown = 0x200;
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
	            diplomat_espionage, spy_espionage, research_goals, hotseat_offers, lists_1ed0, hash)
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
		abandoned_cities = 16, // the other's cities it abandoned whose citizens were most of this player's race (MainScreen::abandon_city)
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
		write_slot = 0x08,                      // (bytes) -> the bytes written, or 0
		read_slot = 0x0c,                       // (bytes) -> the bytes read, or 0
		record_size_slot = 0x10,                // () -> the record's bytes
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

	bool is_at_war_with(uint32_t other) const { return at_war[static_cast<int32_t>(other)] != 0; }
	// The treasury, gold_key + gold_rest.
	int32_t treasury() const { return static_cast<int32_t>(static_cast<uint32_t>(gold_key) + static_cast<uint32_t>(gold_rest)); }

};

struct Player : PlayerBase {
	Vtable dataio_class() const override;
	DataIO* delete_this(uint32_t) override;
	// The AI's choices in its vtable (civ3/game/ai_player.cpp): whether it takes
	// a city whose people would go over to it (slot 0x14) and whether it razes
	// one it captures (slot 0x18), and whether a deal with other whose turn has
	// passed ends (slot 0x38, by the headers of both sides' records).
	uint8_t accepts_converted_city(GameState&, City*) override;
	// Weighted attitude toward `other` (higher is more hostile; `alone` skips halving against stronger players).
	int32_t attitude_toward(GameState&, int32_t, int32_t) override;
	// Its rates set toward science (slot 0x2c), its espionage toward the others
	// (slot 0x30), and the unit it would disband first (slot 0x34).
	void balance_rates(GameState&) override;
	int32_t best_government(GameState&) override;
	int32_t choose_research(GameState&, uint32_t) override;
	void cities_rush_unit(GameState&) override;
	virtual int32_t compare_races(GameState&, int32_t);
	void consider_mobilization(GameState&) override;
	void consider_revolution(GameState&) override;
	int32_t consider_trade(GameState&, TripleList*, TripleList*, int32_t, uint32_t, uint32_t, bool, bool, int32_t*, int32_t*, int32_t*) override;
	uint8_t deal_ends(GameState&, TripleNode*, TripleNode*, int32_t) override;
	int32_t eight() override;
	// Player vtable slots 0x70..0x80 and 0xa0.
	void expire_deals(GameState&) override;
	void hold_meeting(GameState&, int32_t, bool) override;
	void make_alliance_peace(GameState&, int32_t) override;
	int32_t map_value(GameState&, int32_t, bool) override;
	// Mood level 0..4 (gracious to furious), bucketed from attitude against map size.
	int32_t mood_toward(GameState&, int32_t, int32_t) override;
	void negotiate_with(GameState&, int32_t) override;
	void plan_espionage(GameState&) override;
	void propose_treaties(GameState&, int32_t) override;
	uint8_t razes_captured_city(GameState&, City*) override;
	void recompute_landmasses(GameState&, bool) override;
	int32_t relation_score(GameState&, int32_t) override;
	uint8_t roll_to_declare_war(GameState&, int32_t) override;
	int32_t tech_value(GameState&, int32_t, bool, bool) override;
	Unit* unit_to_disband(GameState&) override;
	void update_government(GameState&) override;
	// The weakest city on a landmass of the players it is at war with or plots
	// war against (slot 0x4c), and its units' standing orders (slot 0x60: the
	// workers' jobs on the first pass, the others' orders on the second).
	int32_t weakest_target_city(GameState&, int32_t) override;
	// Whether it would trade `tech` with q (0x00437f80, slot 0xa4): none
	// marked untradable, and only where each side that an AI plays likes the
	// tech's flavours, by its civilization's, at least tech_trade_flavor_min.
	virtual uint8_t would_trade_tech(GameState&, int32_t, int32_t);

	void reveal_tile(GameState&, int32_t x, int32_t y);
	void see_by_units(GameState&, int32_t x, int32_t y);
	void unsee_by_units(GameState&, int32_t x, int32_t y);
	void see_by_buildings(GameState&, int32_t x, int32_t y);
	void unsee_by_buildings(GameState&, int32_t x, int32_t y);
	void see_by_territory(GameState&, int32_t x, int32_t y);
	void unsee_by_territory(GameState&, int32_t x, int32_t y);
	void negotiate_all(GameState&);
	void see_by_air_recon(GameState&, int32_t x, int32_t y);
	bool would_meet_with(GameState&, int32_t other);
	void unsee_by_air_recon(GameState&, int32_t x, int32_t y);
	bool would_yield_to_demand(GameState&, int32_t other, int32_t amount);
	void set_radar_cover(GameState&, int32_t x, int32_t y);
	// Trade proposals and tribute demands (fill two deal lists; return whether a deal was formed).
	bool propose(GameState&, int32_t q, uint32_t forced);
	void clear_radar_cover(GameState&, int32_t x, int32_t y);
	bool propose_luxury(GameState&, TripleList* first, TripleList* second, int32_t q, bool haggle, bool by_attitude);
	bool cannot_plot_war_against(GameState&, int32_t other);
	bool building_sees_tile(GameState&, int32_t x, int32_t y, bool radar_only);
	int32_t war_target_value(GameState&, int32_t other);
	void refresh_unit_sight(GameState&);
	bool propose_tech(GameState&, TripleList* first, TripleList* second, int32_t q, bool haggle, bool by_attitude);
	bool propose_map_0(GameState&, TripleList* first, TripleList* second, int32_t q, bool haggle, bool by_attitude);
	void choose_war(GameState&);
	bool propose_map_1(GameState&, TripleList* first, TripleList* second, int32_t q, bool haggle, bool by_attitude);
	bool propose_communications(GameState&, TripleList* first, TripleList* second, int32_t q, bool haggle, bool by_attitude, int32_t* third);
	bool demand_tribute(GameState&, TripleList* demands, TripleList* cleared, int32_t q);
	void warn_intruder(GameState&, int32_t q);
	void threaten_intruder(GameState&, int32_t q);
	// Moves visible non-army units out of other's territory, or despawns them if none fits.
	void bounce_trespassers(GameState&, int32_t other);
	// Diplomacy screen queries: loan, right of passage, peace terms, and balancing a deal.
	bool propose_loan(GameState&, TripleList* first, TripleList* second, int32_t other, bool haggle, bool by_attitude);
	bool propose_passage(GameState&, TripleList* first, TripleList* second, int32_t other, bool haggle, bool by_attitude);
	bool peace_terms(GameState&, TripleList* first, TripleList* second, int32_t q);
	bool make_up_deal(GameState&, TripleList* first, TripleList* second, int32_t other, uint32_t random_adjust, uint32_t by_attitude, bool demanding);
	bool crowded_by(GameState&, int32_t q);
	// 0x0055f990
	void place_camp_units(GameState&, int32_t tribe, int32_t x, int32_t y);
	bool landmass_has_site(GameState&, int32_t landmass);
	int32_t workers_at(GameState&, int32_t x, int32_t y);
	int32_t route_workers_to(GameState&, int32_t x, int32_t y);
	int32_t route_workers_to_city_on(GameState&, uint32_t owner, int32_t landmass);
	// Visible enemy bombers whose range reaches this player's nearest city.
	int32_t raiders_in_range(GameState&);
	int32_t units_of_strategy_on(GameState&, int32_t strategy, int32_t landmass);
	// Highest naval ship count (ability 0x10; armed = ability 0x14) among human rivals.
	int32_t rivals_navy(GameState&, uint32_t armed);
	// A player's start (0x00567c80): its arrays freed, its fields
	// reset, its units, cities and colonies removed, then, for a civilization
	// (`race` not -1), its government, techs, treasury and first units.
	void start(GameState&, int32_t race);
	void choose_espionage(GameState&, Espionage* e, int32_t q);
	bool establish_embassy(GameState&, int32_t q);
	void spy_caught(GameState&, int32_t spy, bool by_spy);
	// find_enemy_near, through the installed memo where there is one.
	uint32_t find_enemy_near_memo(GameState&, uint32_t x, uint32_t y, bool by_sight, bool at_war_only, bool at_peace_only, bool with_barbarians, bool camps_need_units, int32_t neighbours, int32_t* found);
	uint32_t find_enemy_near(GameState&, uint32_t x, uint32_t y, bool by_sight, bool at_war_only, bool at_peace_only, bool with_barbarians, bool camps_need_units, int32_t neighbours, int32_t* found);
	uint32_t is_human(GameState&);
	void set_relation(uint32_t other, uint32_t kind, int32_t value);
	// Whether it knows a tech: -1, no tech, it does, and the tech count, none,
	// it does not.
	bool has_tech(GameState&, int32_t tech);
	// Its aggression against another player, n more in the other's relations
	// toward it (aggression and aggression_now), but for the barbarians and
	// itself.
	void count_aggression(GameState&, int32_t other, int32_t n);
	// n units of a type lost: its units by strategy of the type's strategies,
	// less n and not below 0.
	void unit_type_lost(GameState&, int32_t type, int32_t n);
	// A goody hut's unit (civ3/game/unit_finds.cpp): the type it gives at (x,
	// y), or the scenario's count of types for none; and the depth of a tech's
	// prerequisites from `depth` on, which a hut's tech is chosen by.
	int32_t hut_unit_type(GameState&, int32_t x, int32_t y);
	int32_t tech_chain_depth(GameState&, int32_t tech, int32_t depth);
	// Whether it knows a tech whose flags include all of `flags`.
	bool knows_tech_with_flags(GameState&, uint32_t flags);
	// How many of its cities, or `city` alone unless it is none, have a wonder
	// or a small wonder whose wonder_flags (count_wonders_with_flag) or
	// small_wonder_flags (count_wonders_with_small_flag) have one of `flags`,
	// of the buildings its government may have; a great wonder whose
	// obsolete_by tech it knows does not count in the first.
	int32_t count_wonders_with_flag(GameState&, uint32_t flags, City* city);
	int32_t count_wonders_with_small_flag(GameState&, uint32_t flags, City* city);
	// Whether one of its cities has a great wonder, not obsolete for it and of
	// a building its government may have, that doubles the happiness of
	// `building`.
	bool has_wonder_doubling_happiness_of(GameState&, int32_t building);
	// Whether it sees (x, y) now, on the game's map.
	bool sees_tile(GameState&, int32_t x, int32_t y);
	// Whether one of its cities has the great wonder.
	bool has_wonder(GameState&, int32_t building);
	// Its happiness, the history book's happiest page's measure: over its
	// cities, the happy citizens less the unhappy and the resisting ones.
	int32_t happiness(GameState&);
	// Its units in a state (Unit::State) at (x, y), and on a landmass.
	int32_t units_in_state_at(GameState&, int32_t state, int32_t x, int32_t y);
	int32_t units_in_state_on(GameState&, int32_t state, int32_t landmass);
	// The landmass of its capital, -1 for none.
	int32_t capital_landmass(GameState&);
	// The players 1 to 31 in the game, but itself, with cities on a landmass;
	// the other players' cities on a sea; and its colonies, airbases and radar
	// towers on a landmass.
	int32_t rivals_on_landmass(GameState&, int32_t landmass);
	int32_t foreign_cities_on(GameState&, int32_t sea);
	int32_t colonies_on_landmass(GameState&, int32_t landmass);
	int32_t airbases_on_landmass(GameState&, int32_t landmass);
	int32_t radar_towers_on_landmass(GameState&, int32_t landmass);
	// Whether a unit is hostile to it: it is at war with the unit's owner as it
	// sees it, or has contact bit 0x20 with them.
	bool is_hostile_unit(GameState&, Unit* u);
	// The number of cities its corruption counts from (civ3/game/city_yields.cpp,
	// C3X's Leader_get_optimal_city_number): the world size's, with its wonders,
	// civilization, government and difficulty, at least 1.
	int32_t optimal_city_count(GameState&);
	// Its production phase (civ3/game/player_production.cpp, C3X's
	// Leader_do_production_phase): the barbarians' new units, or the treasury,
	// maintenance, government and palace of a turn.
	void do_production_phase(GameState&);
	// Its money (civ3/game/player_economy.cpp): the treasury set (none for
	// less), as the sum of two fields split by timeGetTime; its cities' science
	// and gold of the turn collected; its cities' gold and yields[2] summed; the
	// gold it pays the players in the game a turn; and the net of its next turn.
	void set_treasury(int32_t amount);
	void collect_income(GameState&);
	int32_t cities_gold(GameState&);
	int32_t cities_corruption(GameState&);
	int32_t gold_paid(GameState&);
	int32_t compute_income(GameState&);
	// Its units a government keeps for free, with an AI's of its difficulty;
	// its units that pay no maintenance (of another race, or of a type needing
	// no support); the support it has to spare (none where it needs more); the
	// gold its units cost a turn beyond those; and that gold paid, a unit
	// disbanded where the treasury runs short at a difficulty above the first.
	int32_t free_unit_count(GameState&, int32_t gov);
	int32_t maintenance_free_units(GameState&);
	int32_t spare_unit_support(GameState&, int32_t gov);
	int32_t units_maintenance(GameState&, int32_t gov);
	void pay_unit_maintenance(GameState&);
	// Its cities' upkeep under a government that charges it; their upkeep
	// recomputed; a building sold from a city the game's random number picks
	// first; its rates brought under its government's cap and to the whole;
	// and its cities' yields recomputed, by city_recompute_food_and_yields and
	// by cities::recompute_yields_and_happiness.
	int32_t improvements_maintenance(GameState&, int32_t gov);
	void recompute_maintenance(GameState&);
	bool sell_improvement(GameState&);
	void limit_rates(GameState&);
	void recompute_economy(GameState&);
	void recompute_gains(GameState&);
	// Its cities' commerce with their corruption (its GNP); its gross income of a
	// turn, which compute_income nets; and what it pays a turn.
	int32_t gnp(GameState&);
	int32_t total_income(GameState&);
	int32_t expenses(GameState&);
	// Its research (civ3/game/player_research.cpp): its cities' science yields;
	// whether its scientific age lasts; a tech's cost (`full`: at a person's
	// factor); that cost held between the RULE's least and most turns of
	// research at its science; the turns to a tech (`left`: less the bulbs it
	// has), 9999 without science; whether it can research a tech; the research
	// of a turn; and the Great Library's techs.
	int32_t cities_science(GameState&);
	bool in_science_age(GameState&);
	int32_t tech_cost(GameState&, int32_t tech, bool full);
	int32_t research_cost(GameState&, int32_t tech, bool full);
	int32_t turns_to_research(GameState&, int32_t tech, bool left);
	// Its science a turn (0x0055d810): its cities' specialists' and their
	// science, a quarter more in a scientific age (truncated).
	int32_t research_income(GameState&);
	// The turns to `tech` (research_turns) put after `text` (0x00566270): the
	// number, or "--" where it has no science, and "turn" or "turns".
	void research_turns_text(GameState&, char* text, int32_t tech, bool left);
	// The name of what it researches put after `text` (0x00561350): the
	// tech's, or "Future Tech" and the number of the next.
	void research_name(GameState&, char* text);
	bool can_research(GameState&, int32_t tech);
	void advance_research(GameState&);
	void update_great_library(GameState&);
	// Its next research: an AI's first goal it can still research or its
	// choice, a person's choice on the popup of the techs it can research
	// (`goal_reached`: after the goal it reached, which leaves the goals).
	int32_t choose_next_research(GameState&, uint32_t goal_reached);
	// What a new tech does (civ3/game/player_techs.cpp), whose flags are tested
	// by their low bytes and passed on whole as the original does: the tech
	// given (`researched`: by its research; `silent`: told of only by research;
	// `era_check`: then the eras it opens), with what follows from it; its
	// cities' tiles and builds after a tech; whether it enters the next era,
	// which it counts up; the new era's techs and messages (`local`: given here
	// in a network game too); a tech it could research of its era or before
	// (`this_era`: of its era), at random; and the barbarians' uprising, on the
	// barbarians.
	void unlock_technology(GameState&, int32_t tech, uint32_t researched, uint32_t silent, uint32_t era_check);
	void after_new_tech(GameState&);
	bool advance_era(GameState&);
	void enter_new_era(GameState&, uint32_t silent, uint32_t local);
	int32_t era_free_tech(GameState&, bool this_era);
	void barbarian_uprising(GameState&);
	void set_government(GameState&, int32_t government);
	void choose_government(GameState&);
	void start_revolution(GameState&);
	int32_t war_weariness(GameState&);
	void update_war_weariness(GameState&);
	void start_golden_age(GameState&);
	// After a wonder (civ3/game/city_wonders.cpp): a golden age begun where its
	// great wonders cover every trait of its civilization.
	void wonder_golden_age(GameState&);
	void set_science_age(GameState&, bool start);
	void update_cities_and_units(GameState&);
	// The diplomacy's queries toward q (civ3/game/diplomacy.cpp): an embassy
	// while at peace or a spy; whether a mutual protection pact, a right of
	// passage, an alliance or an embargo against e may be signed, and whether
	// maps or communications may be traded; a landmass with cities of both, and
	// a resource traded; the players in the game it has contact with, is at war
	// with, has a pact with, is allied with `ally` against, and is allied with
	// against e.
	bool embassy_or_spy(int32_t q);
	bool can_sign_pact(GameState&, int32_t q, bool ignore_alliances);
	bool can_sign_passage(GameState&, int32_t q, int32_t unread);
	bool can_sign_alliance(GameState&, int32_t q, int32_t e, bool ignore_wars);
	bool can_sign_embargo(GameState&, int32_t q, int32_t e, bool ignore_trade);
	bool can_trade_maps(GameState&, int32_t q);
	bool can_trade_communications(GameState&, int32_t q);
	bool shares_landmass(GameState&, int32_t q);
	// Its treaty bits with q among `kinds` (0x0051c9a0); asked for the pact
	// (1) or for bit 4 alone, bit 4 answers 1 by itself.
	uint32_t has_treaty(int32_t q, uint32_t kinds);
	bool trades_resource_with(GameState&, int32_t q);
	// Whether it exchanges a resource with q: as trades_resource_with, the
	// second of its bytes for q set too.
	bool exchanges_resource_with(GameState&, int32_t q);
	int32_t contact_count(GameState&);
	int32_t war_count(GameState&, bool with_plotted);
	int32_t pact_count(GameState&);
	int32_t alliances_with_count(GameState&, int32_t ally);
	int32_t allies_against_count(GameState&, int32_t e);
	// Contact, war and peace with q (civ3/game/diplomacy_war.cpp): whether their
	// units meet, the contact that makes (unless `local`, through the network in
	// a network game), war for a reason (its own, or a pact's or an alliance's
	// with a third player), the end of their deals (`count`: in q's relation of
	// deals broken) and peace.
	void check_contact(GameState&, int32_t q);
	void make_contact(GameState&, int32_t q, bool local);
	void declare_war(GameState&, int32_t q, int32_t reason);
	void cancel_deals(GameState&, int32_t q, bool count);
	void make_peace(GameState&, int32_t q);
	// The AI's value of a deal (civ3/game/diplomacy_value.cpp): of peace with q,
	// a mutual protection pact, a right of passage, an alliance or an embargo
	// against e, communications with q, a strategic resource and a luxury, a
	// city and a unit; the tech of q's that best makes up a difference of
	// value; the third player whose regard for p in trades, pacts or passage
	// a deal with other turns on; and its answer to a deal (slot 0x94).
	int32_t peace_value(GameState&, int32_t q);
	int32_t pact_value(GameState&, int32_t q);
	int32_t passage_value(GameState&, int32_t q);
	int32_t alliance_value(GameState&, int32_t q, int32_t e);
	int32_t embargo_value(GameState&, int32_t q, int32_t e);
	int32_t communications_value(GameState&, int32_t q);
	int32_t strategic_value(GameState&, int32_t good, bool offered, bool received);
	int32_t luxury_value(GameState&, int32_t good, bool offered, bool received);
	int32_t city_value(GameState&, int32_t id);
	int32_t unit_value(GameState&, int32_t id);
	void tech_to_make_up(GameState&, int32_t q, int32_t* tech, int32_t* have, int32_t* want, bool over);
	// The AI's offers (civ3/game/ai_diplomacy.cpp): a value marked up by
	// haggling and its attitude toward other; the gold other adds to `have`
	// toward `need`, at once or a turn, into `gold`; and its offer of peace to q,
	// into the deal's lists, where what it asks is no more than q would give
	// (by `insist`, at least as much): whether it offers it.
	int32_t ai_adjust_value(GameState&, int32_t other, int32_t value, bool haggle, bool by_attitude);
	void ai_add_gold(GameState&, int32_t other, int32_t* gold, int32_t* have, int32_t* need, bool round, bool a_turn);
	bool ai_offer_peace(GameState&, TripleList* ask, TripleList* give, int32_t q, bool insist);
	int32_t third_of_relation_1(GameState&, int32_t other);
	int32_t third_of_relation_2(GameState&, int32_t other);
	int32_t third_of_relation_3(GameState&, int32_t other);
	// The review of its units at the start of its turn, slot 0x3c
	// (civ3/game/player_turn.cpp).
	void review_units(GameState&);
	// The start of its turn, slot 0x40 (the same file and section): the
	// threat of intruders, its relations' decay, and an AI's grudges, wars and
	// meetings with the people.
	void begin_turn(GameState&);
	// The barbarians' new camp on a random tile, on the barbarians
	// (civ3/game/world_turn.cpp).
	void place_barbarian_camp(GameState&);
	// Each of its units' start of turn, but those the network holds in a
	// network game [guess] (civ3/game/turn_loop.cpp).
	void begin_unit_turns(GameState&);
	// What its units find (civ3/game/unit_finds.cpp): a goody hut's kind of
	// outcome, by a draw of 20 against the odds of its difficulty (less one for
	// a civilization of trait 2) [players::Outcome in unit_finds.cpp]; the
	// outcome at (x, y), again as long as `done` stays 0; a hut taken by `u`
	// (none: a city's), off its tile; a barbarian camp taken; a unit of a type
	// at its capital, in a flag game.
	int32_t hut_kind(GameState&);
	void hut_outcome(GameState&, int32_t x, int32_t y, int32_t kind, uint8_t* done, Unit* u);
	void take_goody_hut(GameState&, int32_t x, int32_t y, Unit* u);
	void capture_camp(GameState&, int32_t x, int32_t y);
	void spawn_at_capital(GameState&, int32_t type);
	// Its new unit of `type` at (x, y) (civ3/game/unit_spawn.cpp), or none:
	// none where the unit list is full, for no type, where another's unit holds
	// the tile unless `occupied_ok`, or where `id` names a unit already. At `id`
	// in the unit list (-1 for the first free slot); a person's takes its base
	// type's first defending variant; set up (unit_init) with the barbarian
	// `tribe`, of the leader kind and, other than -1, the race given; counted by
	// the player and the game, its art loaded, a great leader named, and moved
	// onto its tile; the wait cursor shown meanwhile.
	Unit* spawn_unit(GameState&, int32_t type, int32_t x, int32_t y, int32_t tribe, int32_t id, uint8_t occupied_ok, int32_t leader_kind, int32_t race);
	// A great leader's name for the unit: of its civilization's scientific
	// leaders for a scientific leader where there are any, else of its military
	// ones, the player's next of them, which moves on.
	void name_leader(GameState&, Unit* u);
	// Its workers' jobs (civ3/game/worker_jobs.cpp): whether it can do a job at
	// (x, y), by the job's own conditions, the tech, the overlays the job needs
	// and conflicts with, the territory and terrain of a job that changes it,
	// and its resources; with `ask`, the screen player outside a network game
	// confirms a job that replaces an improvement or builds by a colony. Whether
	// a city of its connected to (x, y) has each resource the job needs.
	bool can_do_worker_job(GameState&, int32_t job, int32_t x, int32_t y, bool ask);
	bool has_resources_for_job(GameState&, int32_t job, int32_t x, int32_t y);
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
	City* create_city(GameState&, int32_t x, int32_t y, int32_t race, int32_t id, const char* name, bool recompute_borders);
	void name_next_city(GameState&, char* name, City* city);
	// Its taking of cities (civ3/game/city_capture.cpp). A city taken by it
	// (C3X's Leader_capture_city), by `u` (none for a culture flip or a
	// propaganda's): the barbarians (player 0) raid it instead, its walls, gold,
	// a citizen or its production, and their unit leaves; else, `involuntary`,
	// its gold shared out, the city destroyed for a lone citizen of its owner's,
	// or razed as the taker chooses (the AI by its razes_captured_city), else kept;
	// `converted` (a culture flip), a person asked whether to take it, the AI by
	// its accepts_converted_city. True for the barbarians (player 0), whether or not they
	// raided it; false where it changed hands or went.
	bool capture_city(GameState&, City* city, Unit* u, bool involuntary, bool converted);
	// The change of owner (C3X's Leader_do_capture_city): its capital's and
	// spaceship's loss, buildings, units, counts and roads, its fields anew,
	// its culture, its citizens' resistance, the replay, and the loser's end
	// checked. False.
	bool do_capture_city(GameState&, City* city, bool involuntary, bool converted);
	// A city it takes razed: a count of the owner's toward it, half the city's
	// citizens its slaves (RULE's captured unit of the owner's race), and the
	// city razed.
	void raze_captured_city(GameState&, City* city);
	// Its new capital once `lost` is gone: the city of its others with the
	// most citizens, units and citizens of its race, and cities of its among
	// the 288 tiles around, with the palace; none without a city.
	void choose_capital(GameState&, City* lost);
	// Its spaceship's parts lost to `taker`, and the message of it to either of
	// them on the screen.
	void lose_spaceship(GameState&, int32_t taker);
	// Its turns of the loss of its capital, which make its cities' culture
	// flips toward `other` likelier (civ3/game/city_flip.cpp); 0 toward itself.
	int32_t capital_loss_turns_toward(int32_t other);
	// Its end (civ3/game/player_end.cpp), checked once it lost a city or a unit
	// on `landmass` to `killer`: none for the barbarians; unless `forced`, a
	// player of a city or of a unit that founds cities stays, in regicide one of
	// a king. Else its contacts, cities, buildings and units go, an AI starts
	// anew on the landmass once where the game's flags say so, its deals end,
	// and the game ends for the person playing, won by the killer, or for the
	// barbarians by the best score; another's end is a message. Whether it is
	// out of the game.
	bool check_elimination(GameState&, int32_t landmass, int32_t killer, bool forced);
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
	bool deal_holds(GameState&, int32_t other, int32_t kind, int32_t sub);
	void reveal_map(GameState&, int32_t to, bool territory);
	bool can_export(GameState&, int32_t other, int32_t good, bool spare_only, int32_t route_war, bool routed);
	bool record_export(GameState&, int32_t to, int32_t good);
	bool erase_export(GameState&, int32_t other, int32_t good);
	void apply_deal_item(GameState&, int32_t other, int32_t kind, int32_t sub, int32_t amount);
	void end_deal_item(GameState&, int32_t other, int32_t kind, int32_t sub, int32_t amount);
	void apply_trade(GameState&, int32_t other, TripleList* a, TripleList* b);
	void cancel_pact(GameState&, int32_t other, int32_t kind, int32_t sub, bool count_broken);
	// Its resource trades (the same file): whether it gets the resource for its
	// own use; whether it gets it from a player in the game; how many players
	// but itself it gets it from, and how many it trades it with without
	// getting it; whether a trade route joins its capital to other's (not at war
	// with it where `route_war` says so); and whether other may export the
	// resource to it (as can_export).
	bool uses_received_resource(int32_t good);
	bool imports_resource(GameState&, int32_t good);
	int32_t count_resource_spare(GameState&, int32_t good);
	int32_t count_resource_offers(GameState&, int32_t good);
	bool trade_route_to(GameState&, int32_t other, bool route_war);
	bool can_import_from(GameState&, int32_t other, int32_t good, bool spare_only, int32_t route_war, bool routed);
	// The AI's evaluations (civ3/game/player_ai.cpp): a government's value
	// (INT32_MIN for one of high war weariness while its own is 90 or more) and the
	// best of those it has the tech for (slot 0x1c), the new government when its
	// timer has run out (slot 0x20), the turn's countdown or draw of a revolution
	// (slot 0x24) and its mobilization (slot 0x28); a tech's value (slot 0x54: `ai`
	// its own research's, else a trade's, with a draw of `noise`), the research it
	// suggests (slot 0x58) and the value of other's map to it (slot 0x5c, of
	// other's territory alone with `own_territory`).
	int32_t government_value(GameState&, int32_t gov);
	void run_unit_orders(GameState&, bool first);
	// The city it would attack on a landmass, of the players it is at war with
	// or plots war against, by its units' attack against the city's defence
	// (0x00443f80), or -1; and its landmasses' bits and targets (slot 0x44).
	int32_t best_target_city(GameState&, int32_t landmass);
	// What it can build and what it costs (civ3/game/player_builds.cpp): the
	// cost factor of its difficulty (a person's, or `full`'s, 10), halved under
	// accelerated production, at least 1, which food boxes take too; whether an
	// improvement is plain (no palace, wonder, small wonder, wealth or spaceship
	// part); an improvement's and a unit type's cost; whether its civilization
	// may build a unit type (0 or 1); and whether it may build an improvement
	// (`strict`: none of its cities building a one-of-a-kind improvement) or a
	// unit type (`allow_kings`: a leader too).
	int32_t food_cost_factor(GameState&, bool full);
	bool improvement_is_plain(GameState&, int32_t b);
	int32_t improvement_cost(GameState&, int32_t b, bool full);
	int32_t unit_cost(GameState&, int32_t type, bool full);
	int32_t may_build_unit_type(GameState&, int32_t type, int32_t unread);
	bool can_build_improvement(GameState&, int32_t b, bool strict);
	bool can_build_unit(GameState&, int32_t type, int32_t unread, bool allow_kings);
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
	bool tech_reachable(GameState&, int32_t tech);
	int32_t set_research(int32_t tech);
	uint8_t is_enemy_unit(GameState&, Unit* u);
	void set_capital(GameState&, City* city);
	int32_t best_unit(GameState&);
	int32_t strategy_units_on(GameState&, int32_t strategy, int32_t landmass);
	int32_t best_tech_from(GameState&, int32_t other);
	City* city_for_message(GameState&, int32_t landmass, int32_t* tribe);
	int32_t ai_sabotage_target(GameState&, int32_t target);
	int32_t ai_propaganda_target(GameState&, int32_t target);
	// Its table of improvements without building them anew, from its great
	// wonders (civ3/game/player_hash.cpp).
	void recompute_auto_improvements(GameState&);
	// Its arrays by record (civ3/game/object_lifetimes.cpp): allocated (the
	// resources' trades of none) and cleared, and those by landmass
	// allocated; the base frees them.
	void allocate_arrays(GameState&);
	void clear_arrays(GameState&);
	void allocate_landmass_arrays(int32_t count);
	// The AI's offers at the start of its turn and what it keeps for a person of
	// a hotseat game (civ3/game/ai_offers.cpp): a mutual protection pact with q,
	// and an alliance and an embargo with q against a third player (into
	// `third`), each put on the lists of offers where they are given; a
	// greeting and a deal queued for a person by the AI `from`, and met.
	bool ai_offer_pact(GameState&, TripleList* theirs, TripleList* ours, int32_t q, uint32_t flag, uint32_t one);
	bool ai_offer_alliance(GameState&, TripleList* theirs, TripleList* ours, int32_t q, uint32_t flag, uint32_t one, int32_t* third);
	bool ai_offer_embargo(GameState&, TripleList* theirs, TripleList* ours, int32_t q, uint32_t flag, uint32_t one, int32_t* third);
	void queue_ai_contact(GameState&, int32_t from, int32_t kind);
	void queue_ai_deal(int32_t message, int32_t arg, int32_t from, uint8_t no_audience, uint8_t meeting, uint8_t their_proposal, TripleList* ours, TripleList* theirs);
	void ai_greet(GameState&, int32_t from);
	void ai_propose(GameState&, int32_t from);
	// Its names (civ3/game/player_names.cpp): its custom leader's where they are
	// set, else its civilization's, whose getters set the grammar's gender and
	// plurality, as do the custom leader's name and title; its leader's gender;
	// "he" or "she" into `out` (`size` bytes with the NUL); and its colours, as
	// pixels of the screen's format.
	char* civ_adjective(GameState&);
	char* civ_noun(GameState&);
	// A TECH_ACQUIRED source (the second, or the first) set to a noun as the
	// original's strcpy does, running on past the field (civ3/game/player_research.cpp).
	void copy_tech_source(bool second, const char* noun);
	// A custom leader's text (from custom_leader_name to custom_adjective) set
	// as the original's strcpy does, running on past the field into the
	// player's fields after it (civ3/game/player_names.cpp).
	enum class CustomText { leader_name, leader_title, formal_name, noun, adjective };
	void copy_custom_text(CustomText field, std::string_view text);
	char* civ_formal_name(GameState&);
	char* leader_name(GameState&);
	char* leader_title(GameState&);
	// The same texts for the callers that inline them (no call of the
	// functions above).
	char* leader_name_text(GameState&);
	char* leader_title_text(GameState&);
	int32_t leader_gender(GameState&);
	void leader_pronoun(GameState&, char* out, int32_t size);
	// Its possessive, "his" or "her", in the same way (0x0055a130).
	void leader_possessive(GameState&, char* out, int32_t size);
	uint32_t civ_color(GameState&);
	uint32_t dark_color(GameState&);
	uint32_t color(GameState&);
	uint32_t text_color(GameState&);
	// Its units in production by AI strategy (units_in_production), of the
	// first 20 strategies: those of a unit type added `count` to or taken from,
	// at least 0 (civ3/game/city_orders.cpp).
	void add_unit_strategies(GameState&, int32_t type, int32_t count);
	void remove_unit_strategies(GameState&, int32_t type, int32_t count);

	// A hotseat game's deal between two people: what each offers the other,
	// kept from one's turn to the other's, and whether each has accepted it.
	// Its acceptance of `other`'s turned over (0x0051c940), and asked
	// (0x0051c960).
	void toggle_hotseat_accepted(int32_t other);
	uint8_t is_hotseat_accepted(int32_t other);
	// Its offers to `other` (0x0051c970).
	TripleList* hotseat_offers_to(int32_t other);
	// An offer to `other` put first (0x0056b2b0) or last (0x0056b320) of them,
	// or the first like it taken off (0x0056b390); each takes back the
	// acceptance of the screen's player and of `other`.
	void hotseat_offer_first(GameState&, int32_t kind, int32_t id, int32_t amount, int32_t other);
	void hotseat_offer(GameState&, int32_t kind, int32_t id, int32_t amount, int32_t other);
	void hotseat_withdraw(GameState&, int32_t kind, int32_t id, int32_t amount, int32_t other);
	// The deals in force with `other` (Player::lists), each a head node (its
	// count of items, the turn it ends) and its items: the first node
	// (0x0051c9e0), the one after `node` or none after none (0x0051ca00, which
	// reads neither the player nor `other`), and `node` taken off the list and
	// deleted, what followed it or none (0x0051ca20).
	TripleNode* first_deal_node(int32_t other);
	TripleNode* next_deal_node(int32_t other, TripleNode* node);
	TripleNode* remove_deal_node(int32_t other, TripleNode* node);

	bool accepts_election(GameState&);
	void vote(GameState&, uint8_t* candidates, int32_t* votes);

	// The player's new airbase, radar tower or outpost at (x, y): none where the
	// tile has one already or where `id` names one of its list; else put in its
	// list at `id`, or in a new slot for -1, the tile's building, the owner's and
	// the game's counts one more, and the object placed (its own method: the
	// overlay bit, the owner's sight and, for an airbase with `recompute`, the
	// trade net's resources). The airbase's maker returns it.
	MapBuilding* add_airbase(GameState&, int32_t x, int32_t y, int32_t id, bool recompute);
	void add_radar_tower(GameState&, int32_t x, int32_t y, int32_t id);
	void add_outpost(GameState&, int32_t x, int32_t y, int32_t id);
	// The player's colony at (x, y) (player_add_colony), as add_airbase makes
	// an airbase, where the tile has none; the colony placed by place_colony.
	MapBuilding* add_colony(GameState&, int32_t x, int32_t y, int32_t id, bool recompute);
};

// The player's queries (civ3/game/player_queries.cpp).

namespace players {

bool in_game(GameState&, Player* self);

bool viewer_has_tech(GameState&, int32_t viewer, int32_t tech);

// The treasury's split, which every change of the original's makes inline:
// `total` (none for less) into the two fields, timeGetTime called `depth`
// The fields are a player's
// own or another's at the players_ globals.
void split_treasury(int32_t& key, int32_t& rest, int32_t total);
// A government's support of `player`'s units: the gold a unit beyond it
// costs a turn into `cost`, and the units it keeps for free (its own and
// for each of the player's cities by its size, at least none) into `free`,
// each unless null.
void unit_support(GameState&, int32_t player, int32_t gov, int32_t* cost, int32_t* free);

// Its government (civ3/game/player_government.cpp): the turns of anarchy of
// a player's revolution, by its id (stdcall; the original's callers pass the
// governments' leader titles in ecx, which it does not read); its government
// set, with its cities' resettlement and its upkeep anew; the choice of one
// after anarchy, the AI's or the person's; a revolution into anarchy; the
// mean war weariness of its wars, and their weariness of a turn with the
// wars its alliances join; a golden age started; a scientific age started
// (`start`) or ended; and its cities' and airbases' turn with the ages'
// ends.
int32_t anarchy_length(GameState&, int32_t id);

} // namespace players

// A node taken out of its list's chain, as the original's code does it
// inline wherever it removes one: its neighbours joined, or the list's ends
// moved.
namespace triple_list {
inline void unlink(TripleList* list, TripleNode* node) {
	TripleNode *next = node->next, *prev = node->prev;
	if (prev) {
		static_cast<TripleNode*>(prev)->next = next;
		if (next) static_cast<TripleNode*>(next)->prev = prev;
		else list->tail = prev;
	} else if (next) {
		static_cast<TripleNode*>(next)->prev = nullptr;
		list->head = next;
	} else {
		list->head = 0;
		list->tail = 0;
	}
}
} // namespace triple_list

// Whether a deal's item of `kind` and `sub_kind` lasts over turns
// (civ3/game/diplomacy.cpp); stdcall, its third argument unread.
namespace diplomacy {
bool item_lasts(int32_t kind, int32_t sub_kind, int32_t unread);
} // namespace diplomacy

} // namespace civ3

namespace civ3::culture {

// The CULT record of one culture over another's (stdcall,
// civ3/game/city_culture.cpp): the record whose ratio_percent the ratio
// in a hundred reaches.
int32_t opinion(GameState&, void* unused, int32_t mine, int32_t theirs);

} // namespace civ3::culture

