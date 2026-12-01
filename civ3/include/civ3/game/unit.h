#pragma once

#include "civ3/engine/animation.h"
#include "civ3/engine/dataio.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/globals.h"
#include "civ3/exe_names.h"
#include "civ3/by_value.h"
#include "civ3/classes.h"

// The units of a game in progress: the objects of the
// UNIT records of a saved game, made with `new 0x404`, and the list that
// holds them by id. Not the scenario's UNIT records (biq::Unit in
// civ3/include/civ3/game/biq/map_objects.h, a section of a scenario's map),
// which share the FOURCC. The constructor and the record's methods are in
// civ3/game/unit.cpp.
namespace civ3 {

struct GameState;

struct City;
struct Scenario;

// The ids of the units that escort a unit, a record of its own (IDLS) inside
// the unit: a std::vector<int> that the constructor and a read reset to ten
// free slots (-1), and its count, which the record saves with the ids after
// it.
struct UnitEscorters : DataIO {
	// The DataIO base: 0x00, "IDLS": its record is 0x1c to 0x23, then `count` ids
	const DataIO& io() const { return *this; }
	UnitEscorters();
	Vtable dataio_class() const override;
	DataIO* delete_this(uint32_t) override;
	uint32_t write(GameState&, void*) override;
	uint32_t read(GameState&, void*) override;
	uint32_t record_size(GameState&) override;
	int32_t unknown_1c;                // 0x1c, 1 from the constructor; saved
	int32_t count;                     // 0x20, the ids saved: the vector's size as reset
	biq::IntVector ids;                // 0x24, one unit id per slot, -1 for a free slot
	CIV3_FIELDS(io, unknown_1c, count, ids)
	CIV3_SAVE_FIELDS((unknown_1c, 0x1c, 0x4), (count, 0x20, 0x4))
	uint8_t& allocator() { return ids.allocator; }
	int32_t*& first() { return ids.first; }
	int32_t*& last() { return ids.last; }
	int32_t*& end() { return ids.end; }

	// The escorters' record of ids: an id added once, in the first free slot
	// or one more (whether it was added); reset to ten free slots; the next id
	// after the slot at `cursor` (from the first with `restart`), its slot left
	// at `cursor`, -1 at the end; and the vtable's destructor, delete, size,
	// read and write of the record (IDLS: unknown_1c and the count, then the
	// ids).
	bool add(int32_t id);
	void reset();
	int32_t next(int32_t* cursor, bool restart);
	// Whether a slot of them holds an id.
	bool any();
};

// A unit: a class whose base derives from DataIO, at 0, and from a class of
// one virtual method, at 0x1c, whose objects the game's lists hold (the unit
// list's items point there). Its methods take the unit itself, not the item.
// The constructor writes none of the game's fields, which the spawning code
// sets (init, 0x005bb9e0), nor clears them: a unit made in a session saves
// what its memory held before.
struct MapBuilding;
struct TileHolders;

struct UnitBase : DataIO, IdItem {
	// The DataIO base: 0x000, "UNIT": its record is 0x20 to 0x1f7, then `escorters`
	const DataIO& io() const { return *this; }
	UnitBase();
	// The animator and the unit's art forget it, and its escorters' record
	// goes with it.
	~UnitBase() override;
	Vtable dataio_class() const override;
	Vtable item_class() const override;
	void delete_with(uint32_t flags) override;
	DataIO* delete_this(uint32_t) override;
	uint32_t write(GameState&, void*) override;
	uint32_t read(GameState&, void*) override;
	uint32_t record_size(GameState&) override;
	// The vtable's small slots (civ3/game/unit_slots.cpp), as Unit::Slot names
	// them.
	virtual void ai_pillage(GameState&, int32_t, int32_t);
	virtual void set_target(GameState&, int32_t, int32_t);
	virtual int32_t adjacent_sea(GameState&);
	virtual int32_t ai_site_value(GameState&, int32_t, int32_t, City*);
	virtual int32_t ai_target_value(GameState&, Unit*);
	virtual int32_t ai_tile_value(GameState&, int32_t, int32_t);
	virtual void ai_upgrade(GameState&);
	virtual uint8_t carry_out_orders(GameState&);
	virtual void clear_orders(GameState&);
	virtual uint8_t escorter_here(GameState&);
	virtual int32_t escorts_needed(GameState&);
	virtual void escorts_with_it(GameState&, uint8_t*, uint8_t*);
	virtual uint8_t has_enough_escorts(GameState&);
	virtual uint8_t has_strong_escorts(GameState&, Unit*);
	// The AI forwards the full word from has_city (ai_units.cpp city_dword).
	virtual uint8_t is_enemy_of_player(GameState&, int32_t, uint32_t);
	virtual uint8_t is_enemy_of_unit(GameState&, Unit*, bool);
	virtual void standing_orders(GameState&, int32_t);
	virtual int32_t step(GameState&, int32_t, bool);
	virtual void take_turn(GameState&);
	virtual uint8_t takes_aboard(GameState&, Unit*);
	virtual int32_t teleport(GameState&, int32_t, int32_t, Unit*);
	// The list-item base: 0x01c, where the unit list points
	Vtable item_vtable() const { return item_class(); }
	int32_t id;                        // 0x020, its index in the unit list
	int32_t x;                         // 0x024
	int32_t y;                         // 0x028
	int32_t previous_x;                // 0x02c, where it moved from, -1 for nowhere
	int32_t previous_y;                // 0x030
	int32_t owner;                     // 0x034, the player, 0 to 31
	int32_t race;                      // 0x038, a RACE record's index, the owner's unless spawned otherwise
	int32_t barbarian_tribe;           // 0x03c, -1, or 0x4b for a barbarian's spawned without one
	int32_t type;                      // 0x040, a PRTO record's index
	int32_t experience;                // 0x044, an EXPR record's index
	uint32_t status;                   // 0x048, flags
	int32_t damage;                    // 0x04c, hit points lost
	int32_t moves_used;                // 0x050, in thirds of a move
	int32_t job_progress;              // 0x054, a worker's turns of work on its job
	int32_t job;                       // 0x058, a worker's job, the map's index of it, or -1
	uint8_t selected;                  // 0x05c, the unit the player has selected
	uint8_t moving;                    // 0x05d, in the animator's list of units whose moves it animates (unit_set_moving)
	uint8_t pad0[0x60 - 0x5e];
	int32_t container;                 // 0x060, the id of the army or transport it is in, or -1
	int32_t state;                     // 0x064, its orders: Unit::State
	uint8_t automated;                 // 0x068
	uint8_t pad1[0x6c - 0x69];
	int32_t recon_x;                   // 0x06c, the tile of its last air recon, -1 for none
	int32_t recon_y;                   // 0x070
	FixedString<0x3c> name;            // 0x074, a name of its own, or empty [guess: 0x3c bytes]
	int32_t goto_x;                    // 0x0b0, the go-to's destination, -1 for none
	int32_t goto_y;                    // 0x0b4
	int32_t target_x;                  // 0x0b8, a tile slot 0x60 gives it, -1 for none [guess: what for]
	int32_t target_y;                  // 0x0bc
	int8_t path[0x100];                // 0x0c0, the go-to's directions, taken from the end
	int32_t path_length;               // 0x1c0
	int32_t escortee;                  // 0x1c4, the id of the unit it escorts, or -1
	int32_t ai_city;                   // 0x1c8, a city's id, or -1 [guess: an AI worker's city]
	int32_t unknown_1cc;               // 0x1cc, nothing of the unit's writes it; saved
	int32_t army_top_defender;         // 0x1d0, an army's: the id of its best defender, or -1
	int32_t army_size;                 // 0x1d4, an army's: the units added to it
	int32_t old_escorter;              // 0x1d8, the escorter of a record before the save format 0x18, or -1
	uint8_t unknown_1dc;               // 0x1dc, set while some of the unit's methods run [guess]
	uint8_t pad2[0x1e0 - 0x1dd];
	int32_t bombard_x;                 // 0x1e0, the tile its automatic bombardment aims at, -1 for none
	int32_t bombard_y;                 // 0x1e4
	uint8_t group_move;                // 0x1e8, it moves with the units it escorts [guess]
	uint8_t pad3;
	int16_t captive_type;              // 0x1ea, a PRTO index of a unit it carries, or -1 [guess: princesses]
	int8_t captive_race;               // 0x1ec, that unit's race, or -1
	uint8_t unknown_1ed;               // 0x1ed, cleared as its turn starts [guess]; halves its defence
	uint8_t pad4[0x1f0 - 0x1ee];
	int32_t record_version;            // 0x1f0, the UNIT record's: Unit::current_record_version
	int32_t leader_kind;               // 0x1f4, a great leader's kind: Unit::LeaderKind, 0 for none
	UnitEscorters escorters;    // 0x1f8, "IDLS"
	int32_t unknown_22c;               // 0x22c, 0 from the constructor; not saved
	int32_t attack_direction;          // 0x230, set when an attack is queued (0x005b62d3, 0x0047a498)
	int32_t attack_target_x;           // 0x234, the queued attack's target (0x005b62df)
	int32_t attack_target_y;           // 0x238, the queued attack's target (0x005b62d9)
	int32_t unknown_23c;               // 0x23c, 0
	int32_t unknown_240;               // 0x240, 0
	uint8_t unknown_244;               // 0x244, 0
	uint8_t pad5[0x248 - 0x245];
	int32_t opponent;                  // 0x248, a network game's battle's other unit's id, or -1
	uint8_t unknown_24c;               // 0x24c, 0
	uint8_t unknown_24d;               // 0x24d, 0; set_state picks an animation by it
	uint8_t unknown_24e;               // 0x24e, 0
	uint8_t unknown_24f;               // 0x24f, 0
	uint8_t unknown_250;               // 0x250, 0
	uint8_t pad6[0x254 - 0x251];
	int32_t attack_target_holder;      // 0x254, the target tile's holder (0x005b92e5, 0x004a55eb)
	uint8_t network_ready;             // 0x258, a network game's: it may act (unit_orders.cpp) and its attack is animated (Animator::draw_units); 1 from init, cleared as its air strike is sent to the others (unit_strikes.cpp), set by unit_set_network_ready (0x005cd490)
	uint8_t spent;                     // 0x259, a cruise missile whose death has played (strike_animations.cpp, 0x005c928e), which the animator no longer gathers (Animator::collect_units); 0 from init and spawn
	uint8_t pad7[0x25c - 0x25a];
	int32_t screen_rect[4];            // 0x25c, nothing of the constructor's [guess: where it was last drawn]
	int32_t unknown_26c[4];            // 0x26c, from init
	Animation animation;        // 0x27c
	CIV3_FIELDS(io, item_vtable, id, x, y, previous_x, previous_y, owner, race, barbarian_tribe, type, experience,
	            status, damage, moves_used, job_progress, job, selected, moving, container, state, automated,
	            recon_x, recon_y, name, goto_x, goto_y, target_x, target_y, path, path_length, escortee, ai_city,
	            unknown_1cc, army_top_defender, army_size, old_escorter, unknown_1dc, bombard_x, bombard_y,
	            group_move, captive_type, captive_race, unknown_1ed, record_version, leader_kind, escorters,
	            unknown_22c, attack_direction, attack_target_x, attack_target_y, unknown_23c, unknown_240, unknown_244,
	            opponent, unknown_24c, unknown_24d, unknown_24e, unknown_24f, unknown_250, attack_target_holder,
	            network_ready, spent, screen_rect, unknown_26c, animation)
	CIV3_SAVE_FIELDS((id, 0x20, 0x4), (x, 0x24, 0x4), (y, 0x28, 0x4), (previous_x, 0x2c, 0x4), (previous_y, 0x30, 0x4),
	                 (owner, 0x34, 0x4), (race, 0x38, 0x4), (barbarian_tribe, 0x3c, 0x4), (type, 0x40, 0x4),
	                 (experience, 0x44, 0x4), (status, 0x48, 0x4), (damage, 0x4c, 0x4), (moves_used, 0x50, 0x4),
	                 (job_progress, 0x54, 0x4), (job, 0x58, 0x4), (selected, 0x5c, 0x1), (moving, 0x5d, 0x1),
	                 (container, 0x60, 0x4), (state, 0x64, 0x4), (automated, 0x68, 0x1), (recon_x, 0x6c, 0x4),
	                 (recon_y, 0x70, 0x4), (name, 0x74, 0x3c), (goto_x, 0xb0, 0x4), (goto_y, 0xb4, 0x4), (target_x, 0xb8, 0x4),
	                 (target_y, 0xbc, 0x4), (path, 0xc0, 0x100), (path_length, 0x1c0, 0x4), (escortee, 0x1c4, 0x4),
	                 (ai_city, 0x1c8, 0x4), (unknown_1cc, 0x1cc, 0x4), (army_top_defender, 0x1d0, 0x4), (army_size, 0x1d4, 0x4),
	                 (old_escorter, 0x1d8, 0x4), (unknown_1dc, 0x1dc, 0x1), (bombard_x, 0x1e0, 0x4), (bombard_y, 0x1e4, 0x4),
	                 (group_move, 0x1e8, 0x1), (captive_type, 0x1ea, 0x2), (captive_race, 0x1ec, 0x1),
	                 (unknown_1ed, 0x1ed, 0x1), (record_version, 0x1f0, 0x4), (leader_kind, 0x1f4, 0x4))

	// The UNIT record's format that the game writes: from 2 on, the escorters
	// follow it.
	static constexpr int32_t current_record_version = 2;
	// The flag of `status` that a unit which made a great military leader
	// has (combat_credit.cpp), which keeps it from making another.
	static constexpr uint32_t made_leader = 0x20;
	// The flag of `status` that mp_send_build_city (0x00470fd6) sets once
	// it sends the unit's founding of a city, and sends none while it is set.
	static constexpr uint32_t founding_sent = 0x200;

	// The orders in `state` that the code compares with. Its other values
	// are workers' jobs, automation and the like.
	enum State : int32_t {
		no_orders = 0x00,  // what set_state(0) gives, as clear_orders does
		fortified = 0x01,  // [guess]
		first_job = 0x02,  // a worker's job from here to last_job, of the standing orders' first pass
		last_job = 0x0e,
		sentry = 0x0f,
		go_to = 0x10,
		// The orders that the carrying out of its orders handles (C3X's
		// names but for the raid's [guess]): civ3/game/unit_orders.cpp.
		road_to = 0x11,
		railroad_to = 0x12,
		colony = 0x13,
		irrigate = 0x14,
		trade_routes = 0x15,
		clear_forest = 0x16,
		clear_swamp = 0x17,
		clear_pollution = 0x18,
		city_tiles = 0x19,
		explore = 0x1a,
		heal = 0x1b,
		fleeing = 0x1c,    // from an enemy near
		fleeing_1d = 0x1d, // C3X's: of a person's automated workers
		raiding = 0x1e,
		auto_bombard = 0x1f,
		auto_air_bombard = 0x20,
		auto_precision_strike = 0x21,
		exhausted = 0x22,  // what set_state gives a unit without moves left
	};
	// Bits of `leader_kind`.
	enum LeaderKind : int32_t {
		military_leader = 1,
		scientific_leader = 2,
	};

	// The vtable's slots (thiscall). 0 to 0x10 are DataIO's (DataIO::Slot).
	// The base's are pure from 0x14 on.
	enum Slot : uint32_t {
		scalar_deleting_destructor = 0x00, // (flags)
		serialize = 0x04,                  // (write, bytes)
		write_slot = 0x08,                      // (bytes) -> bytes written
		read_slot = 0x0c,                       // (bytes) -> bytes read
		record_size_slot = 0x10,                // () -> bytes
		escorts_needed_slot = 0x14,             // () -> how many escorters it wants
		escort_worth = 0x18,               // () -> its worth to escort: cost and passengers over defence
		escort_strength = 0x1c,            // () -> its strength as an escort: defence and air defence
		has_enough_escorts_slot = 0x20,         // () -> bool, against escorts_needed
		escorts_with_it_slot = 0x24,            // (any*, moving*): whether an escorter is with it, and one may move
		ai_pillage_at_slot = 0x28,              // (x, y): an AI's pillage of a tile of a player at war
		ai_site_value_slot = 0x2c,              // (x, y, City* or 0) -> its AI's value of a telepad's site
		ai_tile_value_slot = 0x30,              // (x, y) -> its AI's value of a tile, from ai_site_value
		adjacent_sea_slot = 0x34,               // () -> the landmass of its city's sea or its tile's water, or -1
		takes_aboard_slot = 0x38,               // (unit) -> bool, whether the transport takes the unit
		is_enemy_of_player_slot = 0x3c,         // (player, by_contact) -> bool
		is_enemy_of_unit_slot = 0x40,           // (Unit*, by_contact) -> bool, through is_enemy_of_player
		ai_upgrade_slot = 0x44,                 // (): its AI's upgrade where it may
		has_strong_escorts_slot = 0x48,         // (Unit* other) -> bool, units::has_strong_escorts
		step_slot = 0x4c,                       // (direction, fast): Unit::step, moves to the neighbouring tile; the go-to's
		teleport_slot = 0x50,                   // (x, y, Unit* telepad): Unit::teleport
		take_turn_slot = 0x54,                  // (): the unit's turn, its orders carried out
		standing_orders_slot = 0x58,            // (pass, 0 to 14): take_turn if the type's AI strategy has the pass's bit
		carry_out_orders_slot = 0x5c,           // (): what `state` asks, auto-bombardment among it
		set_target_slot = 0x60,                 // (x, y): target_x and target_y, for types with a flag
		escorter_here_slot = 0x64,              // () -> bool, an escorter of its on its tile
		clear_orders_slot = 0x68,               // (): no orders, not automated, not escorting
		ai_target_value_slot = 0x6c,            // (Unit*) -> its AI's value of a target unit
	};
	static constexpr uint32_t slot_count = 0x70 / 4;

};

struct Unit : UnitBase {
	Vtable item_class() const override;
	void delete_with(uint32_t flags) override;
	Unit();
	Vtable dataio_class() const override;
	DataIO* delete_this(uint32_t) override;
	void ai_pillage(GameState&, int32_t, int32_t) override;
	void set_target(GameState&, int32_t, int32_t) override;
	int32_t adjacent_sea(GameState&) override;
	int32_t ai_site_value(GameState&, int32_t, int32_t, City*) override;
	int32_t ai_target_value(GameState&, Unit*) override;
	int32_t ai_tile_value(GameState&, int32_t, int32_t) override;
	void ai_upgrade(GameState&) override;
	uint8_t carry_out_orders(GameState&) override;
	void clear_orders(GameState&) override;
	uint8_t escorter_here(GameState&) override;
	int32_t escorts_needed(GameState&) override;
	void escorts_with_it(GameState&, uint8_t*, uint8_t*) override;
	uint8_t has_enough_escorts(GameState&) override;
	uint8_t has_strong_escorts(GameState&, Unit*) override;
	uint8_t is_enemy_of_player(GameState&, int32_t, uint32_t) override;
	uint8_t is_enemy_of_unit(GameState&, Unit*, bool) override;
	void standing_orders(GameState&, int32_t) override;
	// Network battle opponent reference (0x005b2820, 0x005b2800).
	int32_t set_opponent(Unit* other);
	Unit* get_opponent(GameState&);
	// The vtable's step (slot 0x4c) and teleport (slot 0x50): for the screen
	// player outside a network game, the check of the move
	// (can_move_to_adjacent_tile, can_teleport_to), a war confirmed with the
	// first holder there for its 9; then the first escorter on its tile that
	// attacks harder, by its hit points, and has moves left goes first (for a
	// teleport, where the city or telepad takes it), and the unit after it
	// unless it fails. A fast step needs the game's ai_patrol.
	int32_t step(GameState&, int32_t, bool) override;
	// Its orders (civ3/game/unit_orders.cpp): the vtable's turn (take_turn),
	// standing orders and carrying out of its orders (whether it has no hit
	// points left), the orders' handlers, and the vtable's has_strong_escorts.
	void take_turn(GameState&) override;
	uint8_t takes_aboard(GameState&, Unit*) override;
	int32_t teleport(GameState&, int32_t, int32_t, Unit*) override;

	// Whether no other friendly settler or settler-carrying transport targets within 5 tiles of (x, y).
	bool site_unclaimed(GameState&, int32_t x, int32_t y);
	void ai_move_settler(GameState&);
	void ai_move_terraformer(GameState&);
	bool bombard_may_hit(GameState&, bool lethal_land, bool lethal_sea);
	// Unit turn dispatch (returns true if the unit died) and order execution.
	bool ai_dispatch(GameState&);
	bool take_order(GameState&, int32_t state);
	// Nearest undefended friendly airbase / radar tower on the landmass within `turns` (first-step direction or 0).
	int32_t ai_seek_airbase(GameState&, int32_t turns);
	int32_t ai_seek_radar_tower(GameState&, int32_t turns);
	// Friendly unhurt air transport on (x, y) carrying the most, and boarding the fullest army on the tile.
	Unit* ai_find_carrier(GameState&, int32_t x, int32_t y);
	bool ai_board_here(GameState&);
	// Fortifying to wait for ready/healing escorts, and moving to the highest-valued reachable tile within 4.
	bool ai_wait_for_ready_escorts(GameState&);
	bool ai_wait_for_escorts(GameState&);
	bool ai_seek_best_tile(GameState&);
	bool ai_can_form_army(GameState&);
	bool ai_can_start_science_age(GameState&);
	void wake_passengers(GameState&);
	// Escort logic, sacrifice check, pillaging, and transport boarding.
	bool ai_escort(GameState&);
	bool ai_can_sacrifice(GameState&, uint32_t in_city);
	bool escort_released(GameState&, int32_t x, int32_t y);
	int32_t escort_worth(GameState&);
	int32_t escort_strength(GameState&);
	Unit* find_transport(GameState&, int32_t x, int32_t y);
	int32_t ai_pillage_value(GameState&, int32_t x, int32_t y);
	int32_t ai_bombard_value(GameState&, int32_t x, int32_t y, uint32_t unread);
	// Landmass searches within `turns` for a city, victory location, or colony (direction or 0).
	int32_t ai_seek_city(GameState&, uint32_t own, int32_t turns);
	int32_t ai_seek_victory_location(GameState&, uint32_t own, int32_t turns);
	int32_t seek_colony(GameState&, uint32_t own, int32_t turns);
	bool ai_go_to_capital(GameState&);
	bool ai_take_captive_home(GameState&);
	bool seek_escortee(GameState&, int32_t s, uint32_t slower, uint32_t away, uint32_t loaded);
	// Worker jobs taken on by non-worker units.
	bool ai_work(GameState&, uint32_t unread);
	bool ai_work_order(GameState&, int32_t state, City** shared);
	bool ai_work_city_tile(GameState&, City** shared);
	bool ai_work_resource_route(GameState&, City** shared);
	bool ai_work_fortress(GameState&, City** shared);
	// Land unit strategy move functions.
	void ai_barbarian(GameState&);
	void ai_offence(GameState&);
	void ai_defence(GameState&);
	void ai_army(GameState&);
	void ai_move_artillery(GameState&);
	void ai_explore(GameState&);
	void ai_move_leader(GameState&);
	void ai_king(GameState&);
	// Missile, nuclear, and airdrop evaluations and move functions.
	int32_t ai_nuke_value(GameState&, City* city, uint32_t checked);
	void ai_cruise_missile(GameState&);
	void ai_nuke(GameState&);
	void ai_icbm(GameState&);
	int32_t ai_airdrop_value(GameState&, int32_t x, int32_t y);
	// Naval and air evaluations and move functions.
	int32_t ai_air_threat_at(GameState&, int32_t x, int32_t y);
	int32_t ai_air_danger_at(GameState&, int32_t x, int32_t y);
	bool ai_holds_near_city(GameState&, City* city);
	bool ai_can_drop_at(GameState&, int32_t x, int32_t y, bool passengers);
	int32_t ai_strike_value(GameState&, int32_t x, int32_t y);
	void ai_air_transport(GameState&);
	civ3::MapBuilding* ai_captive_home(GameState&);
	void ai_air_defence(GameState&);
	void ai_air_bombard(GameState&);
	void ai_carrier(GameState&);
	void ai_naval_missile(GameState&);
	void ai_naval_power(GameState&);
	void ai_naval_transport(GameState&);
	// Defender strength as weighed by the AI (HP, fortification, and defence).
	int32_t defender_strength(GameState&);
	// Whether a unit escorts it.
	bool has_escorters();
	// The unit `id` added to its escorters, where it wants more or the new one
	// is nearer than its farthest, which it lets go and fortifies; whether it
	// was.
	bool add_escorter(GameState&, int32_t id);
	// It escorts the unit `id` (-1 for none) where that one takes it, and
	// leaves its escortee's escorters before.
	void set_escortee(GameState&, int32_t id);
	// Its escorters let go, and their record reset.
	void release_escorters(GameState&);
	// Whether it has an ability: its type has it, or the type of the units in it
	// if it is an army of one type (army_type), but for the army ability itself.
	bool has_ability(GameState&, int32_t ability);
	// Whether it is military by its abilities: 0x10, or 3 with a bombard
	// strength (civ3/game/player_choices.cpp).
	bool has_military_ability(GameState&);
	// Whether it moves onto a terrain at the cost of a road: its type's byte of
	// ignore_movement_cost for it as it is, or with the army's type 0 or 1.
	uint8_t ignores_movement_cost(GameState&, int32_t terrain);
	// The type of the units in it if it is an army on the map and they are all
	// of one type, else -1.
	int32_t army_type(GameState&);
	// The army it is in, or none.
	Unit* containing_army(GameState&);
	// The id of the unit it escorts, or -1.
	int32_t escorted_unit();
	// Its escorters: how many there are (those on its tile by `here`); the
	// next one's id after the slot in `walk`, which it moves there (from the
	// start by `first`), -1 with `walk` -1 after the last; and whether `id` is
	// one.
	int32_t escorter_count(GameState&, bool here);
	int32_t next_escorter(int32_t* walk, bool first);
	bool has_escorter(int32_t id);
	// Its type's shield cost, or a tenth of it by `tenth`.
	int32_t shield_cost(GameState&, bool tenth);
	// Whether it may teleport: in no army or transport, and its type able to.
	bool may_teleport(GameState&);
	// Whether its owner knows a tech that allows precision strikes.
	bool can_precision_strike(GameState&);
	// Its move points for a turn: its type's for its owner, or an army's, the
	// fewest of its units' and a move more.
	int32_t max_move_points(GameState&);
	// Its hit points at full health: of its experience level, or an army's, the
	// sum of its units', with its type's bonus, and at least 1.
	int32_t max_hit_points(GameState&);
	// Its attack and defence strengths: its type's, or an army's, the mean of
	// its units' rounded; a unit's own defence is halved where unknown_1ed is set.
	int32_t attack_strength(GameState&);
	int32_t defence_strength(GameState&);
	// Whether it sees (x, y): a sea unit in state 1 (fortified) or 0xf sees the
	// water of its landmass up to 3 away; within 2 a unit with radar sees the
	// tile, the others as the line of sight of their tile shows (its
	// sight_mask, a bit per tile of the 25 around it).
	bool can_see_tile(GameState&, int32_t x, int32_t y);
	// Whether a player sees it: its own, the army it is in that it sees, one not
	// invisible, an ally of the scenario's alliances, one with the owner's
	// military map, or one with a unit near it that detects the invisible and
	// sees its tile. The last argument is passed on only to the army's.
	bool is_visible_to(GameState&, int32_t player, uint32_t unused);
	// Its owner as a player sees it: the barbarians (0) for a unit of hidden
	// nationality that is not the player's, unless the player is -1 or the
	// barbarians themselves.
	int32_t owner_seen_by(GameState&, int32_t player);
	// What the army it is, or is in, adds to its attack or with `defending` its
	// defence in a battle: a sixth of its units' sum, rounded down; 0 for one
	// that is no army's, off the map or of an army without units there.
	int32_t army_bonus(GameState&, bool defending);
	// The defence bonus of a fortified land unit (the rules'
	// fortification_defence_bonus): of the outermost army it is in, or its own,
	// fortified (Unit::fortified) with moves left on land; else 0.
	int32_t fortification_bonus(GameState&);
	// Its moves left this turn: its move points less those used, 0 to 9999.
	int32_t moves_left(GameState&);
	// Whether it is a great leader (ability 0x13), or an army of them.
	bool is_leader(GameState&);
	// Whether it is at (x, y).
	bool is_at(int32_t x, int32_t y);
	// Whether a player has the military map of its owner (Player::military_map).
	bool owner_on_military_map_of(GameState&, int32_t player);
	// Whether the player at the screen can still move it: a person's, not
	// automated, without orders, with moves left and not in a group's move.
	bool can_move(GameState&);
	// Its turn given up: a damaged unit that has not moved rests (it heals),
	// and its moves are used.
	void skip_turn(GameState&);
	// The type it upgrades to in the city on its tile (city_upgrade_type), or -1
	// outside a city.
	int32_t upgrade_type(GameState&);
	// Moving between tiles and transport (civ3/game/unit_moves.cpp).
	//
	// What stops it moving from (x, y) to the neighbouring (to_x, to_y): 0 for
	// nothing (a city of its own there, an air unit, or the terrain lets it), 1
	// for a land unit's terrain that it may cross only from road to road, 2 for
	// a sea unit's land, or the land of both corners a diagonal step passes
	// between, 3 for a land unit's water without a transport there, 4 for a sea
	// unit's terrain it cannot land on. With `transport`, a land unit may board
	// a transport on the water and a sea unit go where what it carries can
	// disembark.
	int32_t can_pass_between(GameState&, int32_t x, int32_t y, int32_t to_x, int32_t to_y, bool transport);
	// Why it cannot step to the neighbouring tile in a direction (neighbor_offset's
	// index), 0 if it can: 2 without moves left, 3, 5, 7 and 6 against units or a
	// city it cannot attack, 4 a city a sea or air unit attacks, 8 after an attack
	// without blitz, 9 and 0xa into the territory of a player it is at peace with,
	// 0xc, 0xd, 0xf and 0x11 for can_pass_between's 1 to 4, 0x10 off the map.
	// `amphibious` lets an amphibious unit that has attacked attack from the sea.
	int32_t can_move_to_adjacent_tile(GameState&, int32_t direction, bool amphibious);
	// The same of a teleport to (x, y) (0x005c40e0): without the direction, the
	// amphibious attack, a city's hidden nationality and its 0x0a.
	int32_t can_teleport_to(GameState&, int32_t x, int32_t y);
	// The units it can carry: its type's capacity, one more for an army of an
	// owner with a small wonder of flag 4.
	int32_t capacity(GameState&);
	// The units it carries, and those they carry: the units on its tile whose
	// container it is, each with its own; 0 off the map.
	int32_t carried_count(GameState&);
	// Who holds (x, y) for it, in `out`: the place, the player whose units are
	// there (occupier_at, for its owner), the owner of the city, colony or
	// barbarian camp (0) there, and the first of those that is not -1, each -1
	// for none. 1 off the map, with only the place, else 0.
	int32_t holders_at(GameState&, TileHolders* out, int32_t x, int32_t y);
	// And of the n-th tile around the unit's.
	int32_t holders_toward(GameState&, int32_t n, TileHolders* out);
	// Whether a terrain stops it: impassable, or impassable to wheeled units and
	// it, or its army's type, is one.
	bool terrain_impassable(GameState&, int32_t terrain);
	// Whether it can attack from a transport onto the land: an amphibious unit
	// with an attack, that has not attacked yet, has blitz, or `again` allows it.
	bool can_attack_ashore(GameState&, bool again);
	// Whether `passenger` can board it, a transport of the same owner on the
	// passenger's tile: room for it and what it carries, its class against the
	// transport's restrictions (aircraft, foot units, tactical missiles), an army
	// only into an army.
	bool can_load(GameState&, Unit* passenger);
	// A transport on (x, y) that it can board, or none: the first, or with `ask`
	// for the player at the screen the one the player picks among several.
	Unit* select_transport(GameState&, int32_t x, int32_t y, bool ask);
	// Whether one of the units it carries can go ashore at (x, y): one with moves
	// left onto passable terrain, a tile no one holds or its owner's, or an
	// amphibious unit's attack; a carrier of aircraft only into a city.
	bool can_disembark_anything(GameState&, int32_t x, int32_t y);
	// Adds a direction to the end of its path (civ3/game/path_search.cpp),
	// dropping the first where the path is full.
	void add_path_step(int8_t direction);
	// Its automatic bombardment of bombard_x, bombard_y (civ3/game/bombard.cpp):
	// of a target it may bombard there, held by no one or by an enemy, else it
	// gives up its orders.
	void auto_bombard_turn(GameState&);
	// The unit of an army that fights its next round
	// (civ3/game/combat_units.cpp): of an army that has lost `damage`
	// hit points of its own and its units' in the battle, the best by attack
	// (`attacking`'s low byte) or defence and hit points of those whose shares
	// of the damage are spent, after the army's own; the unit itself for one
	// that is no army.
	Unit* army_fighter(GameState&, int32_t damage, uint32_t attacking);
	// Its retreat from a battle (civ3/game/combat_units.cpp): to the neighbour
	// in a direction, or one either side of it, that is land, without a hut,
	// that it may step to and no one else holds; with the move's animation where
	// the screen player sees it. Whether it found one.
	bool retreat(GameState&, int32_t direction);
	// The commands (civ3/game/unit_commands.cpp).
	//
	// Whether it can carry out a command now (UnitType::Actions: the word in the
	// top 4 bits, the action's bit below): moves left, its type's bit of the
	// action, on the map, and the action's own test.
	bool can_perform_command(GameState&, uint32_t command);
	// Whether it can upgrade in the city it is in (not in an army; the type it
	// upgrades to buildable there, with gold enough and the improvement its
	// class needs), and what it costs: none outside such a city.
	bool can_upgrade(GameState&);
	int32_t upgrade_cost(GameState&);
	// Whether it can free a captive on its tile (a unit of ability 0xd), being
	// none itself.
	bool can_rescue_captive(GameState&);
	// Its rescue of that captive: the first in the unit list it can free,
	// whose race and type it then carries, and which goes; the screen player of
	// the captive's race hears of it in a capture-the-flag game.
	void rescue_captive(GameState&);
	// Whether a great leader can hurry what `city` builds (none for the city it
	// is in); a strict hurry also refuses an ordinary improvement that costs
	// less than the leader's least.
	bool can_hurry_production(GameState&, City* city, bool strict);
	// Whether it can be airlifted, and can airdrop, from where it is.
	bool can_airlift(GameState&);
	bool can_airdrop(GameState&);
	// Whether (x, y) is a target of its airdrop, its airlift, its precision
	// strike or its rebase, and whether it is in its rebase's range.
	bool check_airdrop_target(GameState&, int32_t x, int32_t y);
	bool check_airlift_target(GameState&, int32_t x, int32_t y);
	bool check_precision_strike_target(GameState&, int32_t x, int32_t y);
	bool in_rebase_range(GameState&, int32_t x, int32_t y);
	bool check_rebase_target(GameState&, int32_t x, int32_t y);
	// The telepads: one on (x, y) that it can
	// use (the unit telepad in `out`, none for a city's), with `ask` the one the
	// player at the screen picks; the place of the telepad its AI likes best
	// and whether it can use it; and whether `telepad` can carry `traveller`.
	bool find_telepad(GameState&, int32_t x, int32_t y, bool ask, Unit** out);
	// Whether the teleport's mode may pick (x, y).
	bool check_teleport_target(GameState&, int32_t x, int32_t y);
	bool find_teleport_target(GameState&, int32_t* out_x, int32_t* out_y);
	bool can_carry_by_telepad(GameState&, Unit* traveller);
	// Its teleport (the vtable's teleport) to (x, y) on the map, by `telepad`
	// (none for a city's) where the telepad's type's range reaches it.
	void teleport_by(GameState&, Unit* telepad, int32_t x, int32_t y);
	// Whether its owner can build a railroad at (x, y): the job's tech and its
	// resources there.
	bool can_build_railroad_at(GameState&, int32_t x, int32_t y);
	// Whether its attack may pick `target` among the defenders: one of its
	// type's stealth targets, attacked from land or by an amphibious unit.
	bool can_stealth_attack(GameState&, Unit* target);
	// The target of its stealth attack on (x, y), of the player's units there
	// that it may attack so, in `out`: none for a type without the stealth
	// attack, a city there that stops one, or fewer than two to choose from
	// (without `ask`, whether there are two); else the one the screen player
	// picks by name outside a network game, or the one its AI values most
	// (slot ai_target_value), a king at once. Whether it chose one.
	bool choose_stealth_target(GameState&, int32_t player, int32_t x, int32_t y, bool ask, Unit** out);
	// Its moves (civ3/game/unit_move.cpp).
	//
	// Its orders (Unit::State), the go-to's destination and path, and its job
	// cleared; without moves left outside a transport, orders other than none
	// and 0x1f to 0x21 become 0x22, which leaves the rest. Ending a go-to the
	// screen player watches ends its group's, and runs the effects' animation.
	void set_state(GameState&, int32_t state);
	// The direction of its path's next step (neighbor_offset's), taken off the
	// end of `path`, or 0 for none, and for a person's unit none where the step
	// costs -1 (trade_net::movement_cost's terrain alone).
	uint8_t pop_next_move(GameState&);
	// What an attack on, or a step into, the units of another player (above
	// 0) brings: its owner's declaration of war on the player, unless it has
	// hidden nationality or is a person's in a network game, and in the
	// player's territory the declarations of the player's allies of treaty
	// bits 1 or 4 on its owner; and the player's count of its owner's
	// aggressions (relations' incidents) one more but for hidden nationality.
	void may_declare_war(GameState&, int32_t player, bool in_territory);
	// Whether its owner may make war on a player: never against a treaty of bit
	// 4 (an alliance [guess]; with `tell`, the screen player hears of it,
	// NOALLIANCE_AGGRESSION), without asking for hidden nationality, no player,
	// its own, a war already or an owner not at the screen, else as the screen
	// player answers DECLARE_WAR (and a network game hears of it).
	bool confirm_war(GameState&, int32_t player, bool tell);
	bool check_bombard_target(GameState&, int32_t x, int32_t y);
	bool prepare_bombard(GameState&, int32_t x, int32_t y);
	int32_t bombard_direction(GameState&, int32_t x, int32_t y);
	void bombard(GameState&, int32_t x, int32_t y);
	void cruise_missile(GameState&, int32_t x, int32_t y);
	bool prepare_nuke(GameState&, int32_t x, int32_t y);
	void nuke(GameState&, int32_t x, int32_t y);
	void nuke_intercepted(GameState&, int32_t x, int32_t y, int32_t sdi, uint8_t* victims);
	void nuke_blast(GameState&, int32_t x, int32_t y, uint8_t* victims);
	void score_kill(GameState&, Unit* loser, bool advancing);
	// The strike's unit's sight taken back from around (x, y), where no unit
	// of its owner's sees the tiles any more (civ3/game/strike_animations.cpp).
	void update_strike_sight(GameState&, int32_t x, int32_t y);
	// A strike's flight's step toward `direction`, which queues the effect's hit
	// on the way, and a strike's animation on (x, y): its effect, the unit's
	// flight in, and its sight taken back (civ3/game/strike_animations.cpp).
	void animate_strike_flight(GameState&, int32_t x, int32_t y, int32_t direction, Animation* effect, bool follow);
	void animate_strike(GameState&, int32_t x, int32_t y);
	// A bombardment's effect on (x, y), a hit's or a miss's.
	void bombard_animation(GameState&, int32_t x, int32_t y, bool hit);
	// A nuke's blast on (x, y): its drop and death, or a strike's animation.
	void animate_nuke_blast(GameState&, int32_t x, int32_t y);
	// An interception's animation on (x, y): the SAM's effect and the unit's
	// flight in to its death.
	void animate_interception(GameState&, int32_t x, int32_t y);
	// Air combat's animation on (x, y) of the unit and its interceptor, which
	// won where `won`.
	void animate_air_combat(GameState&, int32_t x, int32_t y, Unit* interceptor, bool won);
	void animate_nuke_launch(GameState&);
	// A bombarder's attack facing a direction, and the unit's readiness in a
	// network game, which queues a fortified unit's fortifying
	// (civ3/game/fight_animations.cpp).
	void play_attack_animation(GameState&, int32_t direction);
	void set_network_ready(bool ready);
	void animate_cruise_missile(GameState&, int32_t x, int32_t y);
	void animate_sdi(GameState&, int32_t x, int32_t y);
	void animate_air_drop(GameState&, int32_t x, int32_t y);
	void animate_paradrop(GameState&, int32_t x, int32_t y);
	// A battle's slide to the tile (x, y) in `steps` steps of `ms` milliseconds,
	// and a step's animation from (x, y) toward `direction`: the animator's
	// with `follow`, else the slide's, quicker where `fast`
	// (civ3/game/move_animations.cpp).
	void animate_battle_move(GameState&, int32_t x, int32_t y, int32_t steps, int32_t ms);
	void animate_move(GameState&, int32_t x, int32_t y, int32_t direction, uint8_t follow, uint8_t fast);
	// Two units' steps together, each from its (x, y) toward its direction with
	// its follow, the air combat's.
	void animate_moves_together(GameState&, Unit* other, int32_t x, int32_t y, int32_t other_x, int32_t other_y, int32_t direction, int32_t other_direction, bool follow, bool other_follow);
	int32_t after_win(GameState&, int32_t x, int32_t y, int32_t victim);
	// Its owner's sight of the 49 tiles within 3 of it, by what it sees
	// (can_see_tile): added around it, outside a transport, and for each tile
	// its owner sees but it does not, around it or with `from_previous` around
	// where it came from, taken away where no other unit of the owner's within
	// 3 sees it. `hiding` takes away instead what it sees around it. `redraw`
	// marks the screen player's sight as changed.
	void update_sight(GameState&, bool hiding, bool from_previous, bool redraw);
	// Its attack on (x, y), of the player holding it, in a direction: may_declare_war,
	// a barbarian tribe's first attack reported to the screen player, then the
	// battle (fighter::fight) against the target its stealth attack picks. 1 for
	// a network game's battle, which it sends; what unit_after_win gives a won
	// battle; 3 for a lost one it lives through and 0 for its death.
	int32_t attack(GameState&, int32_t x, int32_t y, int32_t player, int32_t direction);
	// Its move onto (x, y) (C3X's Unit_move): its tile's units' list, its place
	// and previous place, the units it carries, its transport left, the cities
	// whose areas it leaves and enters, and what it takes there: an enemy's
	// colony, airfield, radar tower or outpost, a barbarian camp, a goody hut,
	// a flag brought home; then its sight.
	void move(GameState&, int32_t x, int32_t y);
	// A new unit's fields (civ3/game/unit_spawn.cpp): its id, type and owner,
	// the owner's race, a barbarian's tribe (0x4b where it has none), no place,
	// no orders, no escorters (those it had let go), and its state 0; on a
	// waiting turn the screen player's unit joins the main screen's units that
	// cycle, after the one the cycle is on.
	void init(GameState&, int32_t id, int32_t type, int32_t owner, int32_t tribe);
	void set_leader_kind(int32_t kind);
	// Whether it is a scientific leader (its type's ability 0x13 and its kind).
	bool is_scientific_leader(GameState&);
	// Its step to the neighbouring tile in a direction (C3X's
	// Unit_move_to_adjacent_tile, which slot 0x4c calls): 0 if it moved, 1 if not, 10
	// against an ally of the scenario's alliances or while a network game
	// holds it. Onto another's units an attack; a land unit onto water boards a
	// transport (asked of the screen player unless `no_ask`), a sea unit onto
	// land without a city sets down what it carries; the zone of control, the
	// step's cost, the screen player's animation of it and a city taken. With
	// `fast`, the step costs at least a move point, and needs the game's
	// ai_patrol.
	int32_t step_toward(GameState&, int32_t direction, bool fast, uint32_t unused, bool no_ask);
	// Its teleport to (x, y) by a telepad, or by the city there for none
	// (0x005c44e0): as the step's, but onto land only, without an attack, the
	// zone of control only from land, all its moves spent, the screen's start
	// of a battle and no move's animation, then its turn done (0x22), and the
	// telepad a hit point down or the city's teleport counted. 0 if it moved,
	// 1 if not (none where the telepad or city cannot carry it), 10 while a
	// network game holds it, or a ship's setting down of what it carries.
	int32_t teleport_to(GameState&, int32_t x, int32_t y, Unit* telepad);
	// What it shows (civ3/game/unit_screens.cpp): its selection by the
	// screen's player, and its type's icon (cdecl: the type, the player and a
	// flag of 2 for a scientific leader's).
	void select(GameState&);
	// Its waking where nothing holds it: selected for the screen's player.
	void activate(GameState&);
	void go_to_turn(GameState&);
	void group_turn(GameState&);
	void road_to_tile(GameState&);
	void colony_turn(GameState&);
	// A colony of its owner's built at its place, and the unit gone.
	void build_colony(GameState&);
	void auto_irrigate(GameState&);
	void auto_trade_routes(GameState&);
	void auto_clear_forest(GameState&);
	void auto_clear_swamp(GameState&);
	void auto_clear_pollution(GameState&);
	void auto_city_tiles(GameState&);
	void go_heal(GameState&);
	void explore_turn(GameState&);
	void flee(GameState&);
	void raid(GameState&);
	// What it takes off a tile (civ3/game/unit_finds.cpp): whether it can
	// pillage (x, y), having not attacked or with blitz, of a tile without a
	// city or colony that has an improvement to take; its pillage of (x, y), or
	// with `bombard` its bombard where the roll wins, of the player's: one kind
	// of improvement off it; and the units of `player` on (x, y) its battle's
	// win captures or destroys, whether none were.
	bool can_pillage(GameState&, int32_t x, int32_t y);
	void destroy_tile_improvements(GameState&, bool bombard, int32_t x, int32_t y, int32_t player);
	// Its pillage of (x, y), or with `bombard` its bombard of a tile without
	// units (unit_attack_tile): none of a city or colony; war on the tile's
	// owner confirmed and declared, or outside anyone's territory an incident
	// counted by each player whose territory is near; an aircraft's flight
	// over it and its animation, or the attack's where the screen player sees
	// it; the attack and its moves; then the tile's improvements destroyed (a
	// network game's host sends it), or with none only the animation.
	void attack_tile(GameState&, int32_t x, int32_t y, bool bombard);
	uint8_t capture_units(GameState&, int32_t x, int32_t y, int32_t player);
	// A worker's jobs (civ3/game/worker_jobs.cpp): its rate of work, at least 1,
	// the same for every job; the turns left of a job at its tile, with the work
	// of the units there on it; a turn of work, which once the units' work
	// reaches the job's cost carries the job out; and the end of the airfield's,
	// radar tower's and outpost's jobs, the building made and the worker gone.
	int32_t job_rate(GameState&, int32_t job);
	int32_t job_turns_left(GameState&, int32_t job);
	void work_simple_job(GameState&, int32_t job);
	void build_airfield(GameState&);
	void build_radar_tower(GameState&);
	void build_outpost(GameState&);
	// Its transport and air missions (civ3/game/unit_air.cpp): boarding a
	// transport (or an army that carries it), leaving it for (x, y), a
	// transport's passengers set down there, chosen by the screen player (always
	// 0); an airdrop, the drop of an aircraft's passengers and a dropped unit's
	// landing; an airlift, a rebase, an air recon and its end, a precision
	// strike on a city; and whether an aircraft flying over (x, y) is
	// intercepted, by SAMs, flak or fighters.
	void load(GameState&, Unit* transport);
	void disembark(GameState&, int32_t x, int32_t y);
	int32_t disembark_passengers(GameState&, int32_t x, int32_t y);
	void airdrop(GameState&, int32_t x, int32_t y);
	void airdrop_passengers(GameState&, int32_t x, int32_t y);
	void land_airdrop(GameState&, int32_t x, int32_t y);
	void airlift(GameState&, int32_t x, int32_t y);
	void rebase(GameState&, int32_t x, int32_t y);
	void air_recon(GameState&, int32_t x, int32_t y);
	void clear_air_recon(GameState&);
	void precision_strike(GameState&, int32_t x, int32_t y);
	bool try_flying_over_tile(GameState&, int32_t x, int32_t y);
	// Its life beyond its moves (civ3/game/unit_life.cpp): its upgrade (paid but
	// for a free one), the new unit or none; disbanding, joining a city, a great
	// leader's hurry, golden age and army (the new unit); a unit put into an
	// army; whether it heals at (x, y), its healing and its waking; the start of
	// its turn; and its despawn, which takes it out of the game: by `killer`
	// (0 for none), counting the loss against its race's player, with an
	// aircraft's passengers, and without a landmass update (`keep_landmass`,
	// `keep_landmass_too`) or that and a king's replay (`quiet`); a flag taken
	// home.
	Unit* upgrade(GameState&, bool free);
	void disband(GameState&);
	// The culture its sacrifice gives the city it stands in.
	int32_t sacrifice_culture(GameState&);
	// Its sacrifice in the city it stands in (of a race not its owner's, a
	// unit not a flag's, with hit points left, of an owner but the barbarians
	// who knows a tech of flag 0x100000): the city's culture for its owner
	// more by the unit's worth (unit_sacrifice_culture) up to the culture of
	// a city's victory, its death shown (queued for a person in a
	// network game, whose unit stays at full hit points; others go), the
	// owner's culture more by the same and the screen player told
	// SACRIFICE_REPORT. Whether it was.
	bool sacrifice(GameState&);
	void join_city(GameState&, City* city);
	void hurry_production(GameState&);
	void start_science_age(GameState&);
	Unit* form_army(GameState&);
	void load_into_army(GameState&, Unit* u);
	bool can_heal_at(GameState&, int32_t x, int32_t y);
	void heal_turn(GameState&);
	void wake(GameState&);
	void start_turn(GameState&);
	// It leaves the group it moves with: its first escorter escorts its
	// escortee instead, or takes over its go-to where it led; its escorters let
	// go, and it stands without orders.
	void leave_group(GameState&);
	void despawn(GameState&, int32_t killer, bool count_loss, bool lose_aircraft_passengers, bool keep_landmass, bool keep_landmass_too, bool quiet, bool flag_home);
	// Its founding of a city at its place (civ3/game/city_founding.cpp), named
	// `name` (none for its owner's next name), at `id` (-1 for any): shown where
	// the screen player sees it, a war with the territory's owner where it may
	// bring one, its owner's new city, which it leaves the game for; for none,
	// the message of too many cities to its owner on the screen.
	City* found_city(GameState&, const char* name, int32_t id);

	// The unit put first on the tile's chain (the tile's get_unit, then `unit`):
	// in a free slot, or a new one after the last, the list grown where it is
	// full; a list without slots leaves the tile with none (-1). A move's
	// arrival and the save's reader inline it.
	void enter(GameState&, Tile* t);
};

// Original Unit.item_vtable = IdList::item_base.
inline Unit* find_unit(IdList* units, int32_t id) { return static_cast<Unit*>(units->object(id)); }

// The units on each tile (C3X's TileUnits): a static list by id
// (0x00a52dd4) laid out as an IdList, but whose slots hold
// values. A tile's `unit` is the slot of its first unit, and each slot the
// next one's, so a tile's units are a chain.
struct TileUnitSlot {
	int32_t next;                      // 0x0, the tile's next unit's slot, or -1
	int32_t unit;                      // 0x4, a unit's id
	CIV3_FIELDS(next, unit)
};
static_assert(offsetof(TileUnitSlot, unit) == 0x4);
static_assert(sizeof(TileUnitSlot) == 0x8);

struct TileUnits {
	// Empty, with no slots, and a lookup outside them 0 until the game's
	// start sets it to -1.
	TileUnits();
	// Its slots freed.
	virtual ~TileUnits();
	// Its vtable's one slot, its scalar deleting destructor, is called by
	// nothing.
	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
	TileUnitSlot* slots;         // 0x04, `capacity` of them, or null
	int32_t free_head;                 // 0x08
	int32_t free_count;                // 0x0c
	int32_t last;                      // 0x10
	int32_t capacity;                  // 0x14
	int32_t no_unit;                   // 0x18, the id a lookup outside the slots gives: -1
	CIV3_FIELDS(vtable, slots, free_head, free_count, last, capacity, no_unit)

	// The tiles' units emptied (0x004c9290): no free slot and none in use, each
	// slot with no next and no unit, to its capacity.
	void reset();
	TileUnits* delete_with(uint32_t flags);

	// The unit in a slot, and in `next` the slot of the tile's next unit, or -1
	// with no_unit for a slot outside the slots. A slot within them is taken as
	// it is, in use or not.
	int32_t get(int32_t slot, int32_t* next);
};

// What unit_holders_at finds of a tile, in a structure its callers keep in
// their frames.
struct TileHolders {
	int32_t x;                         // 0x00
	int32_t y;                         // 0x04
	int32_t occupier;                  // 0x08, the player whose units are there, or -1
	int32_t owner;                     // 0x0c, the owner of its city, colony or barbarian camp (0), or -1
	int32_t holder;                    // 0x10, the owner if there is one, else the occupier
	CIV3_FIELDS(x, y, occupier, owner, holder)
};
static_assert(offsetof(TileHolders, occupier) == 0x08);
static_assert(offsetof(TileHolders, owner) == 0x0c);
static_assert(offsetof(TileHolders, holder) == 0x10);
static_assert(sizeof(TileHolders) == 0x14);

// Its escorters and the unit's destructors (civ3/game/unit_escorters.cpp).
namespace units {

// The units' static objects (civ3/game/unit_statics.cpp): an int vector made
// empty, its allocator 0 (an empty class's byte that nothing reads, which
// the original copies from the byte at `allocator`), and destroyed, its storage
// freed (the advisors' rows of units are such vectors); and the flak list of
// four slots of 0.
void flak_units_clear(GameState&);

} // namespace units

// The units' queries (civ3/game/unit_queries.cpp). An army is a unit whose
// type has the army ability, and the units whose `container` is its id, on
// its tile, are in it.
namespace units {

inline int32_t hit_points_left(GameState& rules_state, Unit* u) {
	return clamp_int(
		static_cast<int32_t>(static_cast<uint32_t>(u->max_hit_points(rules_state)) - static_cast<uint32_t>(u->damage)),
		0, 9999);
}

int32_t icon_index(GameState&, int32_t type, int32_t player, uint32_t flags);
// map::count_units_at on its tile, 0 for no unit.
int32_t count_at(GameState&, Unit* u, uint32_t filter, int32_t a, int32_t b, int32_t d);

} // namespace units

} // namespace civ3

namespace civ3::game {

void unit_set_moving(civ3::Unit* u, uint8_t moving);

uint32_t flak_units_destroy();
uint32_t stealth_target_candidates_destroy();

} // namespace civ3::game
