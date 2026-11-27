// The units of a game in progress: the objects of the
// UNIT records of a saved game, made with `new 0x404`, and the list that
// holds them by id. Not the scenario's UNIT records (biq::Unit in
// civ3/include/civ3/game/biq/map_objects.h, a section of a scenario's map),
// which share the FOURCC. The constructor and the record's methods are in
// civ3/game/unit.cpp.
#pragma once

#include "civ3/guest/virtual.h"
#include "civ3/engine/animation.h"
#include "civ3/engine/dataio.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3 {

struct City;
struct Scenario;

// The ids of the units that escort a unit, a record of its own (IDLS) inside
// the unit: a std::vector<int> that the constructor and a read reset to ten
// free slots (-1), and its count, which the record saves with the ids after
// it.
struct UnitEscortersLayout {
	embed<DataIO> io;                  // 0x00, "IDLS": its record is 0x1c to 0x23, then `count` ids
	int32_t unknown_1c;                // 0x1c, 1 from the constructor; saved
	int32_t count;                     // 0x20, the ids saved: the vector's size as reset
	embed<biq::IntVector> ids;          // 0x24, one unit id per slot, -1 for a free slot
};
// Original UnitEscortersLayout.unknown_1c = 0x1c.
// Original UnitEscortersLayout.count = 0x20.
// Original UnitEscortersLayout.ids = 0x24.
// Original UnitEscortersLayout size = 0x34.
struct UnitEscorters : View<UnitEscorters, UnitEscortersLayout> {
	using View::View;
	CIV3_FIELDS(io, unknown_1c, count, ids)
	CIV3_SAVE_FIELDS((unknown_1c, 0x1c, 0x4), (count, 0x20, 0x4))
	Field<uint8_t> allocator() const { return ids().allocator(); }
	Ptr<Field<int32_t>> first() const { return ids().first(); }
	Ptr<Field<int32_t>> last() const { return ids().last(); }
	Ptr<Field<int32_t>> end() const { return ids().end(); }
};

// A unit: a class whose base derives from DataIO, at 0, and from a class of
// one virtual method, at 0x1c, whose objects the game's lists hold (the unit
// list's items point there). Its methods take the unit itself, not the item.
// The constructor writes none of the game's fields, which the spawning code
// sets (init, 0x005bb9e0), nor clears them: a unit made in a session saves
// what its memory held before.
struct UnitLayout {
	embed<DataIO> io;                  // 0x000, "UNIT": its record is 0x20 to 0x1f7, then `escorters`
	vptr item_vtable;              // 0x01c, the list item's: the unit list points here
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
	char name[0x3c];                   // 0x074, a name of its own, or empty [guess: 0x3c bytes]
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
	embed<UnitEscorters> escorters;    // 0x1f8, "IDLS"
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
	uint8_t network_ready;             // 0x258, a network game's: it may act (unit_orders.cpp) and its attack is animated (animator_draw_units); 1 from init, cleared as its air strike is sent to the others (unit_strikes.cpp), set by unit_set_network_ready (0x005cd490)
	uint8_t spent;                     // 0x259, a cruise missile whose death has played (strike_animations.cpp, 0x005c928e), which the animator no longer gathers (animator_collect_units); 0 from init and spawn
	uint8_t pad7[0x25c - 0x25a];
	int32_t screen_rect[4];            // 0x25c, nothing of the constructor's [guess: where it was last drawn]
	int32_t unknown_26c[4];            // 0x26c, from init
	embed<Animation> animation;        // 0x27c
};
// Original UnitLayout.item_vtable = 0x01c.
// Original UnitLayout.id = 0x020.
// Original UnitLayout.x = 0x024.
// Original UnitLayout.y = 0x028.
// Original UnitLayout.previous_x = 0x02c.
// Original UnitLayout.previous_y = 0x030.
// Original UnitLayout.owner = 0x034.
// Original UnitLayout.race = 0x038.
// Original UnitLayout.barbarian_tribe = 0x03c.
// Original UnitLayout.type = 0x040.
// Original UnitLayout.experience = 0x044.
// Original UnitLayout.status = 0x048.
// Original UnitLayout.damage = 0x04c.
// Original UnitLayout.moves_used = 0x050.
// Original UnitLayout.job_progress = 0x054.
// Original UnitLayout.job = 0x058.
// Original UnitLayout.selected = 0x05c.
// Original UnitLayout.moving = 0x05d.
// Original UnitLayout.container = 0x060.
// Original UnitLayout.state = 0x064.
// Original UnitLayout.automated = 0x068.
// Original UnitLayout.recon_x = 0x06c.
// Original UnitLayout.recon_y = 0x070.
// Original UnitLayout.name = 0x074.
// Original UnitLayout.goto_x = 0x0b0.
// Original UnitLayout.goto_y = 0x0b4.
// Original UnitLayout.target_x = 0x0b8.
// Original UnitLayout.target_y = 0x0bc.
// Original UnitLayout.path = 0x0c0.
// Original UnitLayout.path_length = 0x1c0.
// Original UnitLayout.escortee = 0x1c4.
// Original UnitLayout.ai_city = 0x1c8.
// Original UnitLayout.unknown_1cc = 0x1cc.
// Original UnitLayout.army_top_defender = 0x1d0.
// Original UnitLayout.army_size = 0x1d4.
// Original UnitLayout.old_escorter = 0x1d8.
// Original UnitLayout.unknown_1dc = 0x1dc.
// Original UnitLayout.bombard_x = 0x1e0.
// Original UnitLayout.bombard_y = 0x1e4.
// Original UnitLayout.group_move = 0x1e8.
// Original UnitLayout.captive_type = 0x1ea.
// Original UnitLayout.captive_race = 0x1ec.
// Original UnitLayout.unknown_1ed = 0x1ed.
// Original UnitLayout.record_version = 0x1f0.
// Original UnitLayout.leader_kind = 0x1f4.
// Original UnitLayout.escorters = 0x1f8.
// Original UnitLayout.unknown_22c = 0x22c.
// Original UnitLayout.attack_direction = 0x230.
// Original UnitLayout.attack_target_x = 0x234.
// Original UnitLayout.attack_target_y = 0x238.
// Original UnitLayout.unknown_23c = 0x23c.
// Original UnitLayout.unknown_240 = 0x240.
// Original UnitLayout.unknown_244 = 0x244.
// Original UnitLayout.opponent = 0x248.
// Original UnitLayout.unknown_24c = 0x24c.
// Original UnitLayout.unknown_24d = 0x24d.
// Original UnitLayout.unknown_24e = 0x24e.
// Original UnitLayout.unknown_24f = 0x24f.
// Original UnitLayout.unknown_250 = 0x250.
// Original UnitLayout.attack_target_holder = 0x254.
// Original UnitLayout.network_ready = 0x258.
// Original UnitLayout.spent = 0x259.
// Original UnitLayout.screen_rect = 0x25c.
// Original UnitLayout.unknown_26c = 0x26c.
// Original UnitLayout.animation = 0x27c.
// Original UnitLayout size = 0x404.
// this pointer (0x005b2820 and 0x005b2800).
struct UnitBattleLayout {
	uint8_t other_state[0x1c];
	int32_t opponent;
};
static_assert(offsetof(UnitBattleLayout, opponent) ==
              offsetof(UnitLayout, opponent) - offsetof(UnitLayout, unknown_22c));

struct UnitBattle : View<UnitBattle, UnitBattleLayout> {
	using View::View;
	CIV3_FIELDS(opponent)
};

struct Unit : View<Unit, UnitLayout> {
	using View::View;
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

	UnitBattle battle() const { return civ3::cast<UnitBattle>(unknown_22c()); }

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
		write = 0x08,                      // (bytes) -> bytes written
		read = 0x0c,                       // (bytes) -> bytes read
		record_size = 0x10,                // () -> bytes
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
		step_slot = 0x4c,                       // (direction, fast): units::escorted_step, moves to the neighbouring tile; the go-to's
		teleport_slot = 0x50,                   // (x, y, Unit* telepad): units::escorted_teleport
		take_turn_slot = 0x54,                  // (): the unit's turn, its orders carried out
		standing_orders_slot = 0x58,            // (pass, 0 to 14): take_turn if the type's AI strategy has the pass's bit
		carry_out_orders_slot = 0x5c,           // (): what `state` asks, auto-bombardment among it
		set_target_slot = 0x60,                 // (x, y): target_x and target_y, for types with a flag
		escorter_here_slot = 0x64,              // () -> bool, an escorter of its on its tile
		clear_orders_slot = 0x68,               // (): no orders, not automated, not escorting
		ai_target_value_slot = 0x6c,            // (Unit*) -> its AI's value of a target unit
	};
	static constexpr uint32_t slot_count = 0x70 / 4;

	CIV3_VIRTUAL(ai_pillage, ai_pillage_at_slot, void(int32_t, int32_t))
	CIV3_VIRTUAL(set_target, set_target_slot, void(int32_t, int32_t))
	CIV3_VIRTUAL(adjacent_sea, adjacent_sea_slot, int32_t())
	CIV3_VIRTUAL(ai_site_value, ai_site_value_slot, int32_t(int32_t, int32_t, City))
	CIV3_VIRTUAL(ai_target_value, ai_target_value_slot, int32_t(Unit))
	CIV3_VIRTUAL(ai_tile_value, ai_tile_value_slot, int32_t(int32_t, int32_t))
	CIV3_VIRTUAL(ai_upgrade, ai_upgrade_slot, void())
	CIV3_VIRTUAL(carry_out_orders, carry_out_orders_slot, uint8_t())
	CIV3_VIRTUAL(clear_orders, clear_orders_slot, void())
	CIV3_VIRTUAL(escorter_here, escorter_here_slot, uint8_t())
	CIV3_VIRTUAL(escorts_needed, escorts_needed_slot, int32_t())
	CIV3_VIRTUAL(escorts_with_it, escorts_with_it_slot, void(gaddr<uint8_t>, gaddr<uint8_t>))
	CIV3_VIRTUAL(has_enough_escorts, has_enough_escorts_slot, uint8_t())
	CIV3_VIRTUAL(has_strong_escorts, has_strong_escorts_slot, uint8_t(Unit))
	// The AI forwards the full word from has_city (ai_units.cpp city_dword).
	CIV3_VIRTUAL(is_enemy_of_player, is_enemy_of_player_slot, uint8_t(int32_t, uint32_t))
	CIV3_VIRTUAL(is_enemy_of_unit, is_enemy_of_unit_slot, uint8_t(Unit, bool))
	CIV3_VIRTUAL(standing_orders, standing_orders_slot, void(int32_t))
	CIV3_VIRTUAL(step, step_slot, int32_t(int32_t, bool))
	CIV3_VIRTUAL(take_turn, take_turn_slot, void())
	CIV3_VIRTUAL(takes_aboard, takes_aboard_slot, uint8_t(Unit))
	CIV3_VIRTUAL(teleport, teleport_slot, int32_t(int32_t, int32_t, Unit))
};

// The unit list, a static object (`Game+0x828`),
// an IdList of the units by id, and a unit in it.
// Original UnitLayout.item_vtable = IdList::item_base.
CIV3_GLOBAL(the_unit_list, unit_list, IdList);
inline Unit find_unit(const IdList& units, int32_t id) { return units.at_address<Unit>(units.object(id)); }

// The units on each tile (C3X's TileUnits): a static list by id
// (0x00a52dd4) laid out as an IdList, but whose slots hold
// values. A tile's `unit` is the slot of its first unit, and each slot the
// next one's, so a tile's units are a chain.
struct TileUnitSlotLayout {
	int32_t next;                      // 0x0, the tile's next unit's slot, or -1
	int32_t unit;                      // 0x4, a unit's id
};
static_assert(offsetof(TileUnitSlotLayout, unit) == 0x4);
static_assert(sizeof(TileUnitSlotLayout) == 0x8);

struct TileUnitSlot : View<TileUnitSlot, TileUnitSlotLayout> {
	using View::View;
	CIV3_FIELDS(next, unit)
};

struct TileUnitsLayout {
	vptr vtable;                       // 0x00
	gaddr<TileUnitSlot> slots;         // 0x04, `capacity` of them, or null
	int32_t free_head;                 // 0x08
	int32_t free_count;                // 0x0c
	int32_t last;                      // 0x10
	int32_t capacity;                  // 0x14
	int32_t no_unit;                   // 0x18, the id a lookup outside the slots gives: -1
};
// Original TileUnitsLayout.slots = 0x04.
// Original TileUnitsLayout.free_head = 0x08.
// Original TileUnitsLayout.last = 0x10.
// Original TileUnitsLayout.no_unit = 0x18.
// Original TileUnitsLayout size = 0x1c.
struct TileUnits : View<TileUnits, TileUnitsLayout> {
	using View::View;
	CIV3_FIELDS(vtable, slots, free_head, free_count, last, capacity, no_unit)
};

CIV3_GLOBAL(the_tile_units, tile_units, TileUnits);

namespace tile_units {

// The unit in a slot, and in `next` the slot of the tile's next unit, or -1
// with no_unit for a slot outside the slots. A slot within them is taken as
// it is, in use or not.
int32_t get(rc::Cpu& c, TileUnits list, int32_t slot, gaddr<int32_t> next);
// The unit put first on the tile's chain (the tile's get_unit, then `unit`):
// in a free slot, or a new one after the last, the list grown where it is
// full; a list without slots leaves the tile with none (-1). A move's
// arrival and the save's reader inline it.
void enter(rc::Cpu& c, Unit u, Tile t);

} // namespace tile_units

// What unit_holders_at finds of a tile, in a structure its callers keep in
// their frames.
struct TileHoldersLayout {
	int32_t x;                         // 0x00
	int32_t y;                         // 0x04
	int32_t occupier;                  // 0x08, the player whose units are there, or -1
	int32_t owner;                     // 0x0c, the owner of its city, colony or barbarian camp (0), or -1
	int32_t holder;                    // 0x10, the owner if there is one, else the occupier
};
static_assert(offsetof(TileHoldersLayout, occupier) == 0x08);
static_assert(offsetof(TileHoldersLayout, owner) == 0x0c);
static_assert(offsetof(TileHoldersLayout, holder) == 0x10);
static_assert(sizeof(TileHoldersLayout) == 0x14);

struct TileHolders : View<TileHolders, TileHoldersLayout> {
	using View::View;
	CIV3_FIELDS(x, y, occupier, owner, holder)
};

// Its escorters and the unit's destructors (civ3/game/unit_escorters.cpp).
namespace units {

bool type_art_path(rc::Cpu& c, Scenario s, int32_t type, int32_t era, gaddr<char> output, int32_t player);
bool animation_path(rc::Cpu& c, Scenario s, Unit u, int32_t era, gaddr<char> output, int32_t player);

// The escorters' record of ids: an id added once, in the first free slot
// or one more (whether it was added); reset to ten free slots; the next id
// after the slot at `cursor` (from the first with `restart`), its slot left
// at `cursor`, -1 at the end; and the vtable's destructor, delete, size,
// read and write of the record (IDLS: unknown_1c and the count, then the
// ids).
bool escorters_add(rc::Cpu& c, UnitEscorters e, int32_t id);
void escorters_reset(rc::Cpu& c, UnitEscorters e);
int32_t escorters_next(rc::Cpu& c, UnitEscorters e, gaddr<int32_t> cursor, bool restart);
// Whether a slot of them holds an id.
bool escorters_any(rc::Cpu& c, UnitEscorters e);
void escorters_destruct(rc::Cpu& c, UnitEscorters e);
UnitEscorters escorters_delete(rc::Cpu& c, UnitEscorters e, int32_t flags);
uint32_t escorters_record_size(rc::Cpu& c, UnitEscorters e);
uint32_t escorters_read(rc::Cpu& c, UnitEscorters e, gaddr<uint8_t> bytes);
uint32_t escorters_write(rc::Cpu& c, UnitEscorters e, gaddr<uint8_t> bytes);
// Whether a unit escorts it.
bool has_escorters(rc::Cpu& c, Unit u);
// The unit `id` added to its escorters, where it wants more or the new one
// is nearer than its farthest, which it lets go and fortifies; whether it
// was.
bool add_escorter(rc::Cpu& c, Unit u, int32_t id);
// It escorts the unit `id` (-1 for none) where that one takes it, and
// leaves its escortee's escorters before.
void set_escortee(rc::Cpu& c, Unit u, int32_t id);
// Its escorters let go, and their record reset.
void release_escorters(rc::Cpu& c, Unit u);
// The destructors of the unit and of its base, which the animator and the
// unit's art forget and whose escorters' record goes with it, and the
// vtables' scalar deleting destructors, the base item's for its list item.
void base_destruct(rc::Cpu& c, Unit u);
Unit base_delete(rc::Cpu& c, Unit u, int32_t flags);
Unit base_delete_from_item(rc::Cpu& c, IdItem item, int32_t flags);
void destruct(rc::Cpu& c, Unit u);
Unit delete_unit(rc::Cpu& c, Unit u, int32_t flags);

// The units' static objects (civ3/game/unit_statics.cpp): an int vector made
// empty, its allocator 0 (an empty class's byte that nothing reads, which
// the original copies from the byte at `allocator`), and destroyed, its storage
// freed (the advisors' rows of units are such vectors); and the flak list of
// four slots of 0.
biq::IntVector int_vector_construct(rc::Cpu& c, biq::IntVector v, gaddr<const uint8_t> allocator);
uint32_t int_vector_destruct(rc::Cpu& c, biq::IntVector v);
void flak_units_construct(rc::Cpu& c);

} // namespace units

// The vtable's small slots (civ3/game/unit_slots.cpp), as Unit::Slot names
// them.
namespace units {

int32_t adjacent_sea(rc::Cpu& c, Unit u);
bool is_enemy_of_player(rc::Cpu& c, Unit u, int32_t player, bool by_contact);
bool is_enemy_of_unit(rc::Cpu& c, Unit u, Unit other, bool by_contact);
void ai_upgrade(rc::Cpu& c, Unit u);
void set_target(rc::Cpu& c, Unit u, int32_t x, int32_t y);
bool escorter_here(rc::Cpu& c, Unit u);
void clear_orders(rc::Cpu& c, Unit u);
int32_t ai_target_value(rc::Cpu& c, Unit u, Unit target);
int32_t ai_site_value(rc::Cpu& c, Unit u, int32_t x, int32_t y, uint32_t city);
int32_t ai_tile_value(rc::Cpu& c, Unit u, int32_t x, int32_t y);

} // namespace units

// The units' queries (civ3/game/unit_queries.cpp). An army is a unit whose
// type has the army ability, and the units whose `container` is its id, on
// its tile, are in it.
namespace units {

// Whether it has an ability: its type has it, or the type of the units in it
// if it is an army of one type (army_type), but for the army ability itself.
bool has_ability(rc::Cpu& c, Unit u, int32_t ability);
// Whether it is military by its abilities: 0x10, or 3 with a bombard
// strength (civ3/game/player_choices.cpp).
bool has_military_ability(rc::Cpu& c, Unit u);
// Whether it moves onto a terrain at the cost of a road: its type's byte of
// ignore_movement_cost for it as it is, or with the army's type 0 or 1.
uint8_t ignores_movement_cost(rc::Cpu& c, Unit u, int32_t terrain);
// The type of the units in it if it is an army on the map and they are all
// of one type, else -1.
int32_t army_type(rc::Cpu& c, Unit u);
// The army it is in, or none.
Unit containing_army(rc::Cpu& c, Unit u);
// The id of the unit it escorts, or -1.
int32_t escortee(rc::Cpu& c, Unit u);
// Its escorters: how many there are (those on its tile by `here`); the
// next one's id after the slot in `walk`, which it moves there (from the
// start by `first`), -1 with `walk` -1 after the last; and whether `id` is
// one.
int32_t escorter_count(rc::Cpu& c, Unit u, bool here);
ResultWithPointer<int32_t> next_escorter(rc::Cpu& c, Unit u, gaddr<int32_t> walk, bool first);
bool has_escorter(rc::Cpu& c, Unit u, int32_t id);
// Its type's shield cost, or a tenth of it by `tenth`.
int32_t shield_cost(rc::Cpu& c, Unit u, bool tenth);
// Whether it may teleport: in no army or transport, and its type able to.
bool may_teleport(rc::Cpu& c, Unit u);
// Whether its owner knows a tech that allows precision strikes.
bool can_precision_strike(rc::Cpu& c, Unit u);
// Its move points for a turn: its type's for its owner, or an army's, the
// fewest of its units' and a move more.
int32_t max_move_points(rc::Cpu& c, Unit u);
// Its hit points at full health: of its experience level, or an army's, the
// sum of its units', with its type's bonus, and at least 1.
int32_t max_hit_points(rc::Cpu& c, Unit u);
// Its attack and defence strengths: its type's, or an army's, the mean of
// its units' rounded; a unit's own defence is halved where unknown_1ed is set.
int32_t attack_strength(rc::Cpu& c, Unit u);
int32_t defence_strength(rc::Cpu& c, Unit u);
// Whether it sees (x, y): a sea unit in state 1 (fortified) or 0xf sees the
// water of its landmass up to 3 away; within 2 a unit with radar sees the
// tile, the others as the line of sight of their tile shows (its
// sight_mask, a bit per tile of the 25 around it).
bool can_see_tile(rc::Cpu& c, Unit u, int32_t x, int32_t y);
// Whether a player sees it: its own, the army it is in that it sees, one not
// invisible, an ally of the scenario's alliances, one with the owner's
// military map, or one with a unit near it that detects the invisible and
// sees its tile. The last argument is passed on only to the army's.
bool is_visible_to(rc::Cpu& c, Unit u, int32_t player, uint32_t unused);
// Its owner as a player sees it: the barbarians (0) for a unit of hidden
// nationality that is not the player's, unless the player is -1 or the
// barbarians themselves.
int32_t owner_seen_by(rc::Cpu& c, Unit u, int32_t player);
// What the army it is, or is in, adds to its attack or with `defending` its
// defence in a battle: a sixth of its units' sum, rounded down; 0 for one
// that is no army's, off the map or of an army without units there.
int32_t army_bonus(rc::Cpu& c, Unit u, bool defending);
// The defence bonus of a fortified land unit (the rules'
// fortification_defence_bonus): of the outermost army it is in, or its own,
// fortified (Unit::fortified) with moves left on land; else 0.
int32_t fortification_bonus(rc::Cpu& c, Unit u);
// Its moves left this turn: its move points less those used, 0 to 9999.
int32_t moves_left(rc::Cpu& c, Unit u);
// Whether it is a great leader (ability 0x13), or an army of them.
bool is_leader(rc::Cpu& c, Unit u);
// Whether it is at (x, y).
bool is_at(rc::Cpu& c, Unit u, int32_t x, int32_t y);
// Whether a player has the military map of its owner (Player::military_map).
bool owner_on_military_map_of(rc::Cpu& c, Unit u, int32_t player);
// Whether the player at the screen can still move it: a person's, not
// automated, without orders, with moves left and not in a group's move.
bool can_move(rc::Cpu& c, Unit u);
// Its turn given up: a damaged unit that has not moved rests (it heals),
// and its moves are used.
void skip_turn(rc::Cpu& c, Unit u);
// The type it upgrades to in the city on its tile (city_upgrade_type), or -1
// outside a city.
int32_t upgrade_type(rc::Cpu& c, Unit u);
// map::count_units_at on its tile, 0 for no unit.
int32_t count_at(rc::Cpu& c, Unit u, uint32_t filter, int32_t a, int32_t b, int32_t d);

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
int32_t can_pass_between(rc::Cpu& c, Unit u, int32_t x, int32_t y, int32_t to_x, int32_t to_y, bool transport);
// Why it cannot step to the neighbouring tile in a direction (neighbor_offset's
// index), 0 if it can: 2 without moves left, 3, 5, 7 and 6 against units or a
// city it cannot attack, 4 a city a sea or air unit attacks, 8 after an attack
// without blitz, 9 and 0xa into the territory of a player it is at peace with,
// 0xc, 0xd, 0xf and 0x11 for can_pass_between's 1 to 4, 0x10 off the map.
// `amphibious` lets an amphibious unit that has attacked attack from the sea.
int32_t can_move_to_adjacent_tile(rc::Cpu& c, Unit u, int32_t direction, bool amphibious);
// The same of a teleport to (x, y) (0x005c40e0): without the direction, the
// amphibious attack, a city's hidden nationality and its 0x0a.
int32_t can_teleport_to(rc::Cpu& c, Unit u, int32_t x, int32_t y);
// The units it can carry: its type's capacity, one more for an army of an
// owner with a small wonder of flag 4.
int32_t capacity(rc::Cpu& c, Unit u);
// The units it carries, and those they carry: the units on its tile whose
// container it is, each with its own; 0 off the map.
int32_t carried_count(rc::Cpu& c, Unit u);
// Who holds (x, y) for it, in `out`: the place, the player whose units are
// there (occupier_at, for its owner), the owner of the city, colony or
// barbarian camp (0) there, and the first of those that is not -1, each -1
// for none. 1 off the map, with only the place, else 0.
int32_t holders_at(rc::Cpu& c, Unit u, gaddr<TileHolders> out, int32_t x, int32_t y);
// And of the n-th tile around the unit's.
int32_t holders_toward(rc::Cpu& c, Unit u, int32_t n, gaddr<TileHolders> out);
// Whether a terrain stops it: impassable, or impassable to wheeled units and
// it, or its army's type, is one.
bool terrain_impassable(rc::Cpu& c, Unit u, int32_t terrain);
// Whether it can attack from a transport onto the land: an amphibious unit
// with an attack, that has not attacked yet, has blitz, or `again` allows it.
bool can_attack_ashore(rc::Cpu& c, Unit u, bool again);
// Whether `passenger` can board it, a transport of the same owner on the
// passenger's tile: room for it and what it carries, its class against the
// transport's restrictions (aircraft, foot units, tactical missiles), an army
// only into an army.
bool can_load(rc::Cpu& c, Unit transport, Unit passenger);
// A transport on (x, y) that it can board, or none: the first, or with `ask`
// for the player at the screen the one the player picks among several.
Unit select_transport(rc::Cpu& c, Unit u, int32_t x, int32_t y, bool ask);
// Whether one of the units it carries can go ashore at (x, y): one with moves
// left onto passable terrain, a tile no one holds or its owner's, or an
// amphibious unit's attack; a carrier of aircraft only into a city.
bool can_disembark_anything(rc::Cpu& c, Unit u, int32_t x, int32_t y);
// Adds a direction to the end of its path (civ3/game/path_search.cpp),
// dropping the first where the path is full.
void add_path_step(rc::Cpu& c, Unit u, int8_t direction);
// Its automatic bombardment of bombard_x, bombard_y (civ3/game/bombard.cpp):
// of a target it may bombard there, held by no one or by an enemy, else it
// gives up its orders.
void auto_bombard(rc::Cpu& c, Unit u);
// The unit of an army that fights its next round
// (civ3/game/combat_units.cpp): of an army that has lost `damage`
// hit points of its own and its units' in the battle, the best by attack
// (`attacking`'s low byte) or defence and hit points of those whose shares
// of the damage are spent, after the army's own; the unit itself for one
// that is no army.
Unit army_fighter(rc::Cpu& c, Unit u, int32_t damage, uint32_t attacking);
// Its retreat from a battle (civ3/game/combat_units.cpp): to the neighbour
// in a direction, or one either side of it, that is land, without a hut,
// that it may step to and no one else holds; with the move's animation where
// the screen player sees it. Whether it found one.
bool retreat(rc::Cpu& c, Unit u, int32_t direction);

// The commands (civ3/game/unit_commands.cpp).
//
// Whether it can carry out a command now (UnitType::Actions: the word in the
// top 4 bits, the action's bit below): moves left, its type's bit of the
// action, on the map, and the action's own test.
bool can_perform_command(rc::Cpu& c, Unit u, uint32_t command);
// Whether it can upgrade in the city it is in (not in an army; the type it
// upgrades to buildable there, with gold enough and the improvement its
// class needs), and what it costs: none outside such a city.
bool can_upgrade(rc::Cpu& c, Unit u);
int32_t upgrade_cost(rc::Cpu& c, Unit u);
// Whether it can free a captive on its tile (a unit of ability 0xd), being
// none itself.
bool can_rescue_captive(rc::Cpu& c, Unit u);
// Its rescue of that captive: the first in the unit list it can free,
// whose race and type it then carries, and which goes; the screen player of
// the captive's race hears of it in a capture-the-flag game.
void rescue_captive(rc::Cpu& c, Unit u);
// Whether a great leader can hurry what `city` builds (none for the city it
// is in); a strict hurry also refuses an ordinary improvement that costs
// less than the leader's least.
bool can_hurry_production(rc::Cpu& c, Unit u, City city, bool strict);
// Whether it can be airlifted, and can airdrop, from where it is.
bool can_airlift(rc::Cpu& c, Unit u);
bool can_airdrop(rc::Cpu& c, Unit u);
// Whether (x, y) is a target of its airdrop, its airlift, its precision
// strike or its rebase, and whether it is in its rebase's range.
bool check_airdrop_target(rc::Cpu& c, Unit u, int32_t x, int32_t y);
bool check_airlift_target(rc::Cpu& c, Unit u, int32_t x, int32_t y);
bool check_precision_strike_target(rc::Cpu& c, Unit u, int32_t x, int32_t y);
bool in_rebase_range(rc::Cpu& c, Unit u, int32_t x, int32_t y);
bool check_rebase_target(rc::Cpu& c, Unit u, int32_t x, int32_t y);
// The telepads: one on (x, y) that it can
// use (the unit telepad in `out`, none for a city's), with `ask` the one the
// player at the screen picks; the place of the telepad its AI likes best
// and whether it can use it; and whether `telepad` can carry `traveller`.
bool find_telepad(rc::Cpu& c, Unit u, int32_t x, int32_t y, bool ask, gaddr<gaddr<Unit>> out);
// Whether the teleport's mode may pick (x, y).
bool check_teleport_target(rc::Cpu& c, Unit u, int32_t x, int32_t y);
bool find_teleport_target(rc::Cpu& c, Unit u, gaddr<int32_t> out_x, gaddr<int32_t> out_y);
bool can_carry_by_telepad(rc::Cpu& c, Unit telepad, Unit traveller);
// Its teleport (the vtable's teleport) to (x, y) on the map, by `telepad`
// (none for a city's) where the telepad's type's range reaches it.
void teleport_by(rc::Cpu& c, Unit u, Unit telepad, int32_t x, int32_t y);
// Whether its owner can build a railroad at (x, y): the job's tech and its
// resources there.
bool can_build_railroad_at(rc::Cpu& c, Unit u, int32_t x, int32_t y);
// Whether its attack may pick `target` among the defenders: one of its
// type's stealth targets, attacked from land or by an amphibious unit.
bool can_stealth_attack(rc::Cpu& c, Unit u, Unit target);
// The target of its stealth attack on (x, y), of the player's units there
// that it may attack so, in `out`: none for a type without the stealth
// attack, a city there that stops one, or fewer than two to choose from
// (without `ask`, whether there are two); else the one the screen player
// picks by name outside a network game, or the one its AI values most
// (slot ai_target_value), a king at once. Whether it chose one.
bool choose_stealth_target(rc::Cpu& c, Unit u, int32_t player, int32_t x, int32_t y, bool ask,
                           gaddr<gaddr<Unit>> out);

// Its moves (civ3/game/unit_move.cpp).
//
// Its orders (Unit::State), the go-to's destination and path, and its job
// cleared; without moves left outside a transport, orders other than none
// and 0x1f to 0x21 become 0x22, which leaves the rest. Ending a go-to the
// screen player watches ends its group's, and runs the effects' animation.
void set_state(rc::Cpu& c, Unit u, int32_t state);
// The direction of its path's next step (neighbor_offset's), taken off the
// end of `path`, or 0 for none, and for a person's unit none where the step
// costs -1 (trade_net::movement_cost's terrain alone).
uint8_t pop_next_move(rc::Cpu& c, Unit u);
// What an attack on, or a step into, the units of another player (above
// 0) brings: its owner's declaration of war on the player, unless it has
// hidden nationality or is a person's in a network game, and in the
// player's territory the declarations of the player's allies of treaty
// bits 1 or 4 on its owner; and the player's count of its owner's
// aggressions (relations' incidents) one more but for hidden nationality.
void may_declare_war(rc::Cpu& c, Unit u, int32_t player, bool in_territory);
// Whether its owner may make war on a player: never against a treaty of bit
// 4 (an alliance [guess]; with `tell`, the screen player hears of it,
// NOALLIANCE_AGGRESSION), without asking for hidden nationality, no player,
// its own, a war already or an owner not at the screen, else as the screen
// player answers DECLARE_WAR (and a network game hears of it).
bool confirm_war(rc::Cpu& c, Unit u, int32_t player, bool tell);
bool check_bombard_target(rc::Cpu& c, Unit u, int32_t x, int32_t y);
bool prepare_bombard(rc::Cpu& c, Unit u, int32_t x, int32_t y);
int32_t bombard_direction(rc::Cpu& c, Unit u, int32_t x, int32_t y);
void bombard(rc::Cpu& c, Unit u, int32_t x, int32_t y);
void cruise_missile(rc::Cpu& c, Unit u, int32_t x, int32_t y);
bool prepare_nuke(rc::Cpu& c, Unit u, int32_t x, int32_t y);
void nuke(rc::Cpu& c, Unit u, int32_t x, int32_t y);
void nuke_intercepted(rc::Cpu& c, Unit u, int32_t x, int32_t y, int32_t sdi, gaddr<uint8_t> victims);
void nuke_blast(rc::Cpu& c, Unit u, int32_t x, int32_t y, gaddr<uint8_t> victims);
void score_kill(rc::Cpu& c, Unit u, Unit loser, bool advancing);
// The strike's unit's sight taken back from around (x, y), where no unit
// of its owner's sees the tiles any more (civ3/game/strike_animations.cpp).
void update_strike_sight(rc::Cpu& c, Unit u, int32_t x, int32_t y);
// A strike's flight's step toward `direction`, which queues the effect's hit
// on the way, and a strike's animation on (x, y): its effect, the unit's
// flight in, and its sight taken back (civ3/game/strike_animations.cpp).
void animate_strike_flight(rc::Cpu& c, Unit u, int32_t x, int32_t y, int32_t direction, Animation effect, bool follow);
void animate_strike(rc::Cpu& c, Unit u, int32_t x, int32_t y);
// A bombardment's effect on (x, y), a hit's or a miss's.
void bombard_animation(rc::Cpu& c, Unit u, int32_t x, int32_t y, bool hit);
// A nuke's blast on (x, y): its drop and death, or a strike's animation.
void animate_nuke_blast(rc::Cpu& c, Unit u, int32_t x, int32_t y);
// An interception's animation on (x, y): the SAM's effect and the unit's
// flight in to its death.
void animate_interception(rc::Cpu& c, Unit u, int32_t x, int32_t y);
// Air combat's animation on (x, y) of the unit and its interceptor, which
// won where `won`.
void animate_air_combat(rc::Cpu& c, Unit u, int32_t x, int32_t y, Unit interceptor, bool won);
void animate_nuke_launch(rc::Cpu& c, Unit u);
// A bombarder's attack facing a direction, and the unit's readiness in a
// network game, which queues a fortified unit's fortifying
// (civ3/game/fight_animations.cpp).
void play_attack_animation(rc::Cpu& c, Unit u, int32_t direction);
void set_network_ready(rc::Cpu& c, Unit u, bool ready);
void animate_cruise_missile(rc::Cpu& c, Unit u, int32_t x, int32_t y);
void animate_sdi(rc::Cpu& c, Unit u, int32_t x, int32_t y);
void animate_air_drop(rc::Cpu& c, Unit u, int32_t x, int32_t y);
void animate_paradrop(rc::Cpu& c, Unit u, int32_t x, int32_t y);
// A battle's slide to the tile (x, y) in `steps` steps of `ms` milliseconds,
// and a step's animation from (x, y) toward `direction`: the animator's
// with `follow`, else the slide's, quicker where `fast`
// (civ3/game/move_animations.cpp).
void animate_battle_move(rc::Cpu& c, Unit u, int32_t x, int32_t y, int32_t steps, int32_t ms);
void animate_move(rc::Cpu& c, Unit u, int32_t x, int32_t y, int32_t direction, uint8_t follow, uint8_t fast);
// Two units' steps together, each from its (x, y) toward its direction with
// its follow, the air combat's.
void animate_moves_together(rc::Cpu& c, Unit u, Unit other, int32_t x, int32_t y, int32_t other_x, int32_t other_y,
                            int32_t direction, int32_t other_direction, bool follow, bool other_follow);
int32_t after_win(rc::Cpu& c, Unit u, int32_t x, int32_t y, int32_t victim);
// Its owner's sight of the 49 tiles within 3 of it, by what it sees
// (can_see_tile): added around it, outside a transport, and for each tile
// its owner sees but it does not, around it or with `from_previous` around
// where it came from, taken away where no other unit of the owner's within
// 3 sees it. `hiding` takes away instead what it sees around it. `redraw`
// marks the screen player's sight as changed.
void update_sight(rc::Cpu& c, Unit u, bool hiding, bool from_previous, bool redraw);
// Its attack on (x, y), of the player holding it, in a direction: may_declare_war,
// a barbarian tribe's first attack reported to the screen player, then the
// battle (fighter::fight) against the target its stealth attack picks. 1 for
// a network game's battle, which it sends; what unit_after_win gives a won
// battle; 3 for a lost one it lives through and 0 for its death.
int32_t attack(rc::Cpu& c, Unit u, int32_t x, int32_t y, int32_t player, int32_t direction);
// Its move onto (x, y) (C3X's Unit_move): its tile's units' list, its place
// and previous place, the units it carries, its transport left, the cities
// whose areas it leaves and enters, and what it takes there: an enemy's
// colony, airfield, radar tower or outpost, a barbarian camp, a goody hut,
// a flag brought home; then its sight.
void move(rc::Cpu& c, Unit u, int32_t x, int32_t y);
// A new unit's fields (civ3/game/unit_spawn.cpp): its id, type and owner,
// the owner's race, a barbarian's tribe (0x4b where it has none), no place,
// no orders, no escorters (those it had let go), and its state 0; on a
// waiting turn the screen player's unit joins the main screen's units that
// cycle, after the one the cycle is on.
void init(rc::Cpu& c, Unit u, int32_t id, int32_t type, int32_t owner, int32_t tribe);
void set_leader_kind(rc::Cpu& c, Unit u, int32_t kind);
// Whether it is a scientific leader (its type's ability 0x13 and its kind).
bool is_scientific_leader(rc::Cpu& c, Unit u);
// Its step to the neighbouring tile in a direction (C3X's
// Unit_move_to_adjacent_tile, which slot 0x4c calls): 0 if it moved, 1 if not, 10
// against an ally of the scenario's alliances or while a network game
// holds it. Onto another's units an attack; a land unit onto water boards a
// transport (asked of the screen player unless `no_ask`), a sea unit onto
// land without a city sets down what it carries; the zone of control, the
// step's cost, the screen player's animation of it and a city taken. With
// `fast`, the step costs at least a move point, and needs the game's
// ai_patrol.
int32_t step(rc::Cpu& c, Unit u, int32_t direction, bool fast, uint32_t unused, bool no_ask);
// Its teleport to (x, y) by a telepad, or by the city there for none
// (0x005c44e0): as the step's, but onto land only, without an attack, the
// zone of control only from land, all its moves spent, the screen's start
// of a battle and no move's animation, then its turn done (0x22), and the
// telepad a hit point down or the city's teleport counted. 0 if it moved,
// 1 if not (none where the telepad or city cannot carry it), 10 while a
// network game holds it, or a ship's setting down of what it carries.
int32_t teleport(rc::Cpu& c, Unit u, int32_t x, int32_t y, Unit telepad);
// The vtable's step (slot 0x4c) and teleport (slot 0x50): for the screen
// player outside a network game, the check of the move
// (can_move_to_adjacent_tile, can_teleport_to), a war confirmed with the
// first holder there for its 9; then the first escorter on its tile that
// attacks harder, by its hit points, and has moves left goes first (for a
// teleport, where the city or telepad takes it), and the unit after it
// unless it fails. A fast step needs the game's ai_patrol.
int32_t escorted_step(rc::Cpu& c, Unit u, int32_t direction, bool fast);
int32_t escorted_teleport(rc::Cpu& c, Unit u, int32_t x, int32_t y, Unit telepad);

// What it shows (civ3/game/unit_screens.cpp): its selection by the
// screen's player, and its type's icon (cdecl: the type, the player and a
// flag of 2 for a scientific leader's).
void select(rc::Cpu& c, Unit u);
// Its waking where nothing holds it: selected for the screen's player.
void activate(rc::Cpu& c, Unit u);
int32_t icon_index(rc::Cpu& c, int32_t type, int32_t player, uint32_t flags);

// Its orders (civ3/game/unit_orders.cpp): the vtable's turn (take_turn),
// standing orders and carrying out of its orders (whether it has no hit
// points left), the orders' handlers, and the vtable's has_strong_escorts.
void take_turn(rc::Cpu& c, Unit u);
void standing_orders(rc::Cpu& c, Unit u, int32_t pass);
bool carry_out_orders(rc::Cpu& c, Unit u);
bool has_strong_escorts(rc::Cpu& c, Unit u, Unit other);
void go_to(rc::Cpu& c, Unit u);
void group_turn(rc::Cpu& c, Unit u);
void road_to_tile(rc::Cpu& c, Unit u);
void colony_turn(rc::Cpu& c, Unit u);
// A colony of its owner's built at its place, and the unit gone.
void build_colony(rc::Cpu& c, Unit u);
void auto_irrigate(rc::Cpu& c, Unit u);
void auto_trade_routes(rc::Cpu& c, Unit u);
void auto_clear_forest(rc::Cpu& c, Unit u);
void auto_clear_swamp(rc::Cpu& c, Unit u);
void auto_clear_pollution(rc::Cpu& c, Unit u);
void auto_city_tiles(rc::Cpu& c, Unit u);
void go_heal(rc::Cpu& c, Unit u);
void explore(rc::Cpu& c, Unit u);
void flee(rc::Cpu& c, Unit u);
void raid(rc::Cpu& c, Unit u);

// What it takes off a tile (civ3/game/unit_finds.cpp): whether it can
// pillage (x, y), having not attacked or with blitz, of a tile without a
// city or colony that has an improvement to take; its pillage of (x, y), or
// with `bombard` its bombard where the roll wins, of the player's: one kind
// of improvement off it; and the units of `player` on (x, y) its battle's
// win captures or destroys, whether none were.
bool can_pillage(rc::Cpu& c, Unit u, int32_t x, int32_t y);
void destroy_tile_improvements(rc::Cpu& c, Unit u, bool bombard, int32_t x, int32_t y, int32_t player);
// Its pillage of (x, y), or with `bombard` its bombard of a tile without
// units (unit_attack_tile): none of a city or colony; war on the tile's
// owner confirmed and declared, or outside anyone's territory an incident
// counted by each player whose territory is near; an aircraft's flight
// over it and its animation, or the attack's where the screen player sees
// it; the attack and its moves; then the tile's improvements destroyed (a
// network game's host sends it), or with none only the animation.
void attack_tile(rc::Cpu& c, Unit u, int32_t x, int32_t y, bool bombard);
uint8_t capture_units(rc::Cpu& c, Unit u, int32_t x, int32_t y, int32_t player);

// A worker's jobs (civ3/game/worker_jobs.cpp): its rate of work, at least 1,
// the same for every job; the turns left of a job at its tile, with the work
// of the units there on it; a turn of work, which once the units' work
// reaches the job's cost carries the job out; and the end of the airfield's,
// radar tower's and outpost's jobs, the building made and the worker gone.
int32_t job_rate(rc::Cpu& c, Unit u, int32_t job);
int32_t job_turns_left(rc::Cpu& c, Unit u, int32_t job);
void work_simple_job(rc::Cpu& c, Unit u, int32_t job);
void build_airfield(rc::Cpu& c, Unit u);
void build_radar_tower(rc::Cpu& c, Unit u);
void build_outpost(rc::Cpu& c, Unit u);

// Its transport and air missions (civ3/game/unit_air.cpp): boarding a
// transport (or an army that carries it), leaving it for (x, y), a
// transport's passengers set down there, chosen by the screen player (always
// 0); an airdrop, the drop of an aircraft's passengers and a dropped unit's
// landing; an airlift, a rebase, an air recon and its end, a precision
// strike on a city; and whether an aircraft flying over (x, y) is
// intercepted, by SAMs, flak or fighters.
void load(rc::Cpu& c, Unit u, Unit transport);
void disembark(rc::Cpu& c, Unit u, int32_t x, int32_t y);
int32_t disembark_passengers(rc::Cpu& c, Unit t, int32_t x, int32_t y);
void airdrop(rc::Cpu& c, Unit u, int32_t x, int32_t y);
void airdrop_passengers(rc::Cpu& c, Unit u, int32_t x, int32_t y);
void land_airdrop(rc::Cpu& c, Unit u, int32_t x, int32_t y);
void airlift(rc::Cpu& c, Unit u, int32_t x, int32_t y);
void rebase(rc::Cpu& c, Unit u, int32_t x, int32_t y);
void air_recon(rc::Cpu& c, Unit u, int32_t x, int32_t y);
void clear_air_recon(rc::Cpu& c, Unit u);
void precision_strike(rc::Cpu& c, Unit u, int32_t x, int32_t y);
bool try_flying_over_tile(rc::Cpu& c, Unit u, int32_t x, int32_t y);

// Its life beyond its moves (civ3/game/unit_life.cpp): its upgrade (paid but
// for a free one), the new unit or none; disbanding, joining a city, a great
// leader's hurry, golden age and army (the new unit); a unit put into an
// army; whether it heals at (x, y), its healing and its waking; the start of
// its turn; and its despawn, which takes it out of the game: by `killer`
// (0 for none), counting the loss against its race's player, with an
// aircraft's passengers, and without a landmass update (`keep_landmass`,
// `keep_landmass_too`) or that and a king's replay (`quiet`); a flag taken
// home.
Unit upgrade(rc::Cpu& c, Unit u, bool free);
void disband(rc::Cpu& c, Unit u);
// The culture its sacrifice gives the city it stands in.
int32_t sacrifice_culture(rc::Cpu& c, Unit u);
// Its sacrifice in the city it stands in (of a race not its owner's, a
// unit not a flag's, with hit points left, of an owner but the barbarians
// who knows a tech of flag 0x100000): the city's culture for its owner
// more by the unit's worth (unit_sacrifice_culture) up to the culture of
// a city's victory, its death shown (queued for a person in a
// network game, whose unit stays at full hit points; others go), the
// owner's culture more by the same and the screen player told
// SACRIFICE_REPORT. Whether it was.
bool sacrifice(rc::Cpu& c, Unit u);
void join_city(rc::Cpu& c, Unit u, City city);
void hurry_production(rc::Cpu& c, Unit u);
void start_science_age(rc::Cpu& c, Unit u);
Unit form_army(rc::Cpu& c, Unit u);
void load_into_army(rc::Cpu& c, Unit army, Unit u);
bool can_heal_at(rc::Cpu& c, Unit u, int32_t x, int32_t y);
void heal(rc::Cpu& c, Unit u);
void wake(rc::Cpu& c, Unit u);
void start_turn(rc::Cpu& c, Unit u);
// It leaves the group it moves with: its first escorter escorts its
// escortee instead, or takes over its go-to where it led; its escorters let
// go, and it stands without orders.
void leave_group(rc::Cpu& c, Unit u);
void despawn(rc::Cpu& c, Unit u, int32_t killer, bool count_loss, bool lose_aircraft_passengers, bool keep_landmass,
             bool keep_landmass_too, bool quiet, bool flag_home);
// Its founding of a city at its place (civ3/game/city_founding.cpp), named
// `name` (none for its owner's next name), at `id` (-1 for any): shown where
// the screen player sees it, a war with the territory's owner where it may
// bring one, its owner's new city, which it leaves the game for; for none,
// the message of too many cities to its owner on the screen.
City found_city(rc::Cpu& c, Unit u, gaddr<const char> name, int32_t id);

} // namespace units

namespace cities {

// Whether a city grows: it needs no improvement to (C3X's
// is_not_pop_capped_or_starving), and its field at 0x250 is not below 0
// [guess: its food].
bool not_capped_or_starving(rc::Cpu& c, City city);
// Whether a unit can teleport from it: by an improvement it has, not
// obsolete for its owner, that the unit's type lists as a telepad
// (Building::unit_telepad), once a turn (City::teleports).
bool can_teleport(rc::Cpu& c, City city, Unit u);

} // namespace cities

namespace biq::unit_type {

// A unit type's move points for a turn under an owner: its movement in move
// points, and for a sea unit of a player (not the barbarians) a move more for
// each of its wonders that add one or two, and one for a seafaring
// civilization.
int32_t max_move_points(rc::Cpu& c, UnitType t, int32_t owner);

} // namespace biq::unit_type

namespace units {

Unit construct_base(rc::Cpu& c, Unit u);
Unit construct(rc::Cpu& c, Unit u);
uint32_t record_size(rc::Cpu& c, Unit u);
uint32_t write(rc::Cpu& c, Unit u, gaddr<void> output);
uint32_t read(rc::Cpu& c, Unit u, gaddr<const void> input);

int32_t set_opponent(rc::Cpu& c, UnitBattle battle, Unit other);
Unit opponent(rc::Cpu& c, UnitBattle battle);

} // namespace units

} // namespace civ3

CIV3_NATIVE(thiscall, civ3::tile_units::get, tile_units_get);
CIV3_NATIVE(thiscall, civ3::units::adjacent_sea, unit_adjacent_sea);
CIV3_NATIVE(thiscall, civ3::units::is_enemy_of_player, unit_is_enemy_of_player);
CIV3_NATIVE(thiscall, civ3::units::is_enemy_of_unit, unit_is_enemy_of_unit);
CIV3_NATIVE(thiscall, civ3::units::ai_upgrade, unit_ai_upgrade);
CIV3_NATIVE(thiscall, civ3::units::set_target, unit_set_target);
CIV3_NATIVE(thiscall, civ3::units::escorter_here, unit_escorter_here);
CIV3_NATIVE(thiscall, civ3::units::clear_orders, unit_clear_orders);
CIV3_NATIVE(thiscall, civ3::units::ai_target_value, unit_ai_target_value);
CIV3_NATIVE(thiscall, civ3::units::ai_site_value, unit_ai_site_value);
CIV3_NATIVE(thiscall, civ3::units::ai_tile_value, unit_ai_tile_value);
CIV3_NATIVE(thiscall, civ3::units::escorters_add, unit_escorters_add);
CIV3_NATIVE(thiscall, civ3::units::escorters_reset, unit_escorters_reset);
CIV3_NATIVE(thiscall, civ3::units::escorters_next, unit_escorters_next);
CIV3_NATIVE(thiscall, civ3::units::escorters_any, unit_escorters_any);
CIV3_NATIVE(thiscall, civ3::units::escorters_destruct, unit_escorters_destruct);
CIV3_NATIVE(thiscall, civ3::units::escorters_delete, unit_escorters_delete);
CIV3_NATIVE(thiscall, civ3::units::escorters_record_size, unit_escorters_record_size);
CIV3_NATIVE(thiscall, civ3::units::escorters_read, unit_escorters_read);
CIV3_NATIVE(thiscall, civ3::units::escorters_write, unit_escorters_write);
CIV3_NATIVE(thiscall, civ3::units::has_escorters, unit_has_escorters);
CIV3_NATIVE(thiscall, civ3::units::add_escorter, unit_add_escorter);
CIV3_NATIVE(thiscall, civ3::units::set_escortee, unit_set_escortee);
CIV3_NATIVE(thiscall, civ3::units::release_escorters, unit_release_escorters);
CIV3_NATIVE(thiscall, civ3::units::base_destruct, unit_base_destruct);
CIV3_NATIVE(thiscall, civ3::units::base_delete, unit_base_delete);
CIV3_NATIVE(thiscall, civ3::units::base_delete_from_item, unit_base_delete_from_item);
CIV3_NATIVE(thiscall, civ3::units::destruct, unit_destruct);
CIV3_NATIVE(thiscall, civ3::units::delete_unit, unit_delete);
CIV3_NATIVE(thiscall, civ3::units::int_vector_construct, int_vector_construct);
CIV3_NATIVE(thiscall, civ3::units::int_vector_destruct, int_vector_destruct);
CIV3_NATIVE(thiscall, civ3::units::flak_units_construct, flak_units_construct);
CIV3_NATIVE(thiscall, civ3::units::has_ability, unit_has_ability);
CIV3_NATIVE(thiscall, civ3::units::has_military_ability, unit_has_military_ability);
CIV3_NATIVE(thiscall, civ3::units::ignores_movement_cost, unit_ignores_movement_cost);
CIV3_NATIVE(thiscall, civ3::units::army_type, unit_army_type);
CIV3_NATIVE(thiscall, civ3::units::containing_army, unit_containing_army);
CIV3_NATIVE(thiscall, civ3::units::escortee, unit_escortee);
CIV3_NATIVE(thiscall, civ3::units::escorter_count, unit_escorter_count);
CIV3_NATIVE(thiscall, civ3::units::next_escorter, unit_next_escorter);
CIV3_NATIVE(thiscall, civ3::units::has_escorter, unit_has_escorter);
CIV3_NATIVE(thiscall, civ3::units::shield_cost, unit_shield_cost);
CIV3_NATIVE(thiscall, civ3::units::may_teleport, unit_may_teleport);
CIV3_NATIVE(thiscall, civ3::units::can_precision_strike, unit_can_precision_strike);
CIV3_NATIVE(thiscall, civ3::units::max_move_points, unit_max_move_points);
CIV3_NATIVE(thiscall, civ3::units::max_hit_points, unit_max_hit_points);
CIV3_NATIVE(thiscall, civ3::units::attack_strength, unit_attack_strength);
CIV3_NATIVE(thiscall, civ3::units::defence_strength, unit_defence_strength);
CIV3_NATIVE(thiscall, civ3::units::owner_seen_by, unit_owner_seen_by);
CIV3_NATIVE(cdecl, civ3::units::count_at, count_units_at_unit);
CIV3_NATIVE(thiscall, civ3::units::can_see_tile, unit_can_see_tile);
CIV3_NATIVE(thiscall, civ3::units::army_bonus, unit_army_bonus);
CIV3_NATIVE(thiscall, civ3::units::fortification_bonus, unit_fortification_bonus);
CIV3_NATIVE(thiscall, civ3::units::moves_left, unit_moves_left);
CIV3_NATIVE(thiscall, civ3::units::is_leader, unit_is_leader);
CIV3_NATIVE(thiscall, civ3::units::is_at, unit_is_at);
CIV3_NATIVE(thiscall, civ3::units::owner_on_military_map_of, unit_owner_on_military_map_of);
CIV3_NATIVE(thiscall, civ3::units::can_move, unit_can_move);
CIV3_NATIVE(thiscall, civ3::units::skip_turn, unit_skip_turn);
CIV3_NATIVE(thiscall, civ3::units::upgrade_type, unit_upgrade_type);
CIV3_NATIVE(thiscall, civ3::units::is_visible_to, unit_is_visible_to);
CIV3_NATIVE(cdecl, civ3::biq::unit_type::max_move_points, unit_type_max_move_points);
CIV3_NATIVE(thiscall, civ3::units::can_pass_between, unit_can_pass_between);
CIV3_NATIVE(thiscall, civ3::units::can_move_to_adjacent_tile, unit_can_move_to_adjacent_tile);
CIV3_NATIVE(thiscall, civ3::units::can_teleport_to, unit_can_teleport_to);
CIV3_NATIVE(thiscall, civ3::units::teleport, unit_teleport);
CIV3_NATIVE(thiscall, civ3::units::escorted_step, unit_escorted_step);
CIV3_NATIVE(thiscall, civ3::units::select, unit_select);
CIV3_NATIVE(thiscall, civ3::units::activate, unit_activate);
CIV3_NATIVE(cdecl, civ3::units::icon_index, unit_icon_index);
CIV3_NATIVE(thiscall, civ3::units::take_turn, unit_take_turn);
CIV3_NATIVE(thiscall, civ3::units::standing_orders, unit_standing_orders);
CIV3_NATIVE(thiscall, civ3::units::go_to, unit_go_to);
CIV3_NATIVE(thiscall, civ3::units::group_turn, unit_group_turn);
CIV3_NATIVE(thiscall, civ3::units::road_to_tile, unit_road_to_tile);
CIV3_NATIVE(thiscall, civ3::units::colony_turn, unit_colony_turn);
CIV3_NATIVE(thiscall, civ3::units::build_colony, unit_build_colony);
CIV3_NATIVE(thiscall, civ3::units::auto_irrigate, unit_auto_irrigate);
CIV3_NATIVE(thiscall, civ3::units::auto_trade_routes, unit_auto_trade_routes);
CIV3_NATIVE(thiscall, civ3::units::auto_clear_forest, unit_auto_clear_forest);
CIV3_NATIVE(thiscall, civ3::units::auto_clear_swamp, unit_auto_clear_swamp);
CIV3_NATIVE(thiscall, civ3::units::auto_clear_pollution, unit_auto_clear_pollution);
CIV3_NATIVE(thiscall, civ3::units::auto_city_tiles, unit_auto_city_tiles);
CIV3_NATIVE(thiscall, civ3::units::go_heal, unit_go_heal);
CIV3_NATIVE(thiscall, civ3::units::explore, unit_explore);
CIV3_NATIVE(thiscall, civ3::units::flee, unit_flee);
CIV3_NATIVE(thiscall, civ3::units::raid, unit_raid);
CIV3_NATIVE(thiscall, civ3::units::carry_out_orders, unit_carry_out_orders);
CIV3_NATIVE(thiscall, civ3::units::has_strong_escorts, unit_has_strong_escorts);
CIV3_NATIVE(thiscall, civ3::units::escorted_teleport, unit_escorted_teleport);
CIV3_NATIVE(thiscall, civ3::units::capacity, unit_capacity);
CIV3_NATIVE(thiscall, civ3::units::carried_count, unit_carried_count);
CIV3_NATIVE(thiscall, civ3::units::holders_at, unit_holders_at);
CIV3_NATIVE(thiscall, civ3::units::holders_toward, unit_holders_toward);
CIV3_NATIVE(thiscall, civ3::units::terrain_impassable, unit_terrain_impassable);
CIV3_NATIVE(thiscall, civ3::units::can_attack_ashore, unit_can_attack_ashore);
CIV3_NATIVE(thiscall, civ3::units::can_load, unit_can_load);
CIV3_NATIVE(thiscall, civ3::units::select_transport, unit_select_transport);
CIV3_NATIVE(thiscall, civ3::units::can_disembark_anything, unit_can_disembark_anything);
CIV3_NATIVE(thiscall, civ3::units::add_path_step, unit_add_path_step);
CIV3_NATIVE(thiscall, civ3::units::auto_bombard, unit_auto_bombard);
CIV3_NATIVE(thiscall, civ3::units::army_fighter, unit_army_fighter);
CIV3_NATIVE(thiscall, civ3::units::retreat, unit_retreat);
CIV3_NATIVE(thiscall, civ3::units::can_perform_command, unit_can_perform_command);
CIV3_NATIVE(thiscall, civ3::units::can_upgrade, unit_can_upgrade);
CIV3_NATIVE(thiscall, civ3::units::upgrade_cost, unit_upgrade_cost);
CIV3_NATIVE(thiscall, civ3::units::can_rescue_captive, unit_can_rescue_captive);
CIV3_NATIVE(thiscall, civ3::units::rescue_captive, unit_rescue_captive);
CIV3_NATIVE(thiscall, civ3::units::can_hurry_production, unit_can_hurry_production);
CIV3_NATIVE(thiscall, civ3::units::can_airlift, unit_can_airlift);
CIV3_NATIVE(thiscall, civ3::units::can_airdrop, unit_can_airdrop);
CIV3_NATIVE(thiscall, civ3::units::check_airdrop_target, unit_check_airdrop_target);
CIV3_NATIVE(thiscall, civ3::units::check_airlift_target, unit_check_airlift_target);
CIV3_NATIVE(thiscall, civ3::units::check_precision_strike_target, unit_check_precision_strike_target);
CIV3_NATIVE(thiscall, civ3::units::in_rebase_range, unit_in_rebase_range);
CIV3_NATIVE(thiscall, civ3::units::check_rebase_target, unit_check_rebase_target);
CIV3_NATIVE(thiscall, civ3::units::find_telepad, unit_find_telepad);
CIV3_NATIVE(thiscall, civ3::units::check_teleport_target, unit_check_teleport_target);
CIV3_NATIVE(thiscall, civ3::units::find_teleport_target, unit_find_teleport_target);
CIV3_NATIVE(thiscall, civ3::units::can_carry_by_telepad, unit_can_carry_by_telepad);
CIV3_NATIVE(thiscall, civ3::units::teleport_by, unit_teleport_by);
CIV3_NATIVE(thiscall, civ3::units::can_build_railroad_at, unit_can_build_railroad_at);
CIV3_NATIVE(thiscall, civ3::units::can_stealth_attack, unit_can_stealth_attack);
CIV3_NATIVE(thiscall, civ3::units::choose_stealth_target, unit_choose_stealth_target);
CIV3_NATIVE(thiscall, civ3::units::set_state, unit_set_state);
CIV3_NATIVE(thiscall, civ3::units::pop_next_move, unit_pop_next_move);
CIV3_NATIVE(thiscall, civ3::units::may_declare_war, unit_may_declare_war);
CIV3_NATIVE(thiscall, civ3::units::confirm_war, unit_confirm_war);
CIV3_NATIVE(thiscall, civ3::units::check_bombard_target, unit_check_bombard_target);
CIV3_NATIVE(thiscall, civ3::units::prepare_bombard, unit_prepare_bombard);
CIV3_NATIVE(thiscall, civ3::units::bombard_direction, unit_bombard_direction);
CIV3_NATIVE(thiscall, civ3::units::bombard, unit_bombard_tile);
CIV3_NATIVE(thiscall, civ3::units::cruise_missile, unit_cruise_missile);
CIV3_NATIVE(thiscall, civ3::units::prepare_nuke, unit_prepare_nuke);
CIV3_NATIVE(thiscall, civ3::units::nuke, unit_nuke);
CIV3_NATIVE(thiscall, civ3::units::nuke_intercepted, unit_nuke_intercepted);
CIV3_NATIVE(thiscall, civ3::units::nuke_blast, unit_nuke_blast);
CIV3_NATIVE(thiscall, civ3::units::score_kill, unit_score_kill);
CIV3_NATIVE(thiscall, civ3::units::update_strike_sight, unit_update_strike_sight);
CIV3_NATIVE(thiscall, civ3::units::animate_strike_flight, unit_animate_strike_flight);
CIV3_NATIVE(thiscall, civ3::units::animate_strike, unit_animate_strike);
CIV3_NATIVE(thiscall, civ3::units::bombard_animation, unit_bombard_animation);
CIV3_NATIVE(thiscall, civ3::units::animate_nuke_blast, unit_animate_nuke_blast);
CIV3_NATIVE(thiscall, civ3::units::animate_interception, unit_animate_interception);
CIV3_NATIVE(thiscall, civ3::units::animate_air_combat, unit_animate_air_combat);
CIV3_NATIVE(thiscall, civ3::units::animate_nuke_launch, unit_animate_nuke_launch);
CIV3_NATIVE(thiscall, civ3::units::play_attack_animation, unit_play_attack_animation);
CIV3_NATIVE(thiscall, civ3::units::set_network_ready, unit_set_network_ready);
CIV3_NATIVE(thiscall, civ3::units::animate_cruise_missile, unit_animate_cruise_missile);
CIV3_NATIVE(thiscall, civ3::units::animate_sdi, unit_animate_sdi);
CIV3_NATIVE(thiscall, civ3::units::animate_air_drop, unit_animate_air_drop);
CIV3_NATIVE(thiscall, civ3::units::animate_paradrop, unit_animate_paradrop);
CIV3_NATIVE(thiscall, civ3::units::animate_battle_move, unit_animate_battle_move);
CIV3_NATIVE(thiscall, civ3::units::animate_move, unit_animate_move);
CIV3_NATIVE(thiscall, civ3::units::animate_moves_together, unit_animate_moves_together);
CIV3_NATIVE(thiscall, civ3::units::after_win, unit_after_win);
CIV3_NATIVE(thiscall, civ3::units::update_sight, unit_update_sight);
CIV3_NATIVE(thiscall, civ3::units::attack, unit_attack);
CIV3_NATIVE(thiscall, civ3::units::init, unit_init);
CIV3_NATIVE(thiscall, civ3::units::set_leader_kind, unit_set_leader_kind);
CIV3_NATIVE(thiscall, civ3::units::is_scientific_leader, unit_is_scientific_leader);
CIV3_NATIVE(thiscall, civ3::units::move, unit_move);
CIV3_NATIVE(thiscall, civ3::units::step, unit_step);
CIV3_NATIVE(thiscall, civ3::units::can_pillage, unit_can_pillage);
CIV3_NATIVE(thiscall, civ3::units::destroy_tile_improvements, unit_destroy_tile_improvements);
CIV3_NATIVE(thiscall, civ3::units::attack_tile, unit_attack_tile);
CIV3_NATIVE(thiscall, civ3::units::capture_units, unit_capture_units);
CIV3_NATIVE(thiscall, civ3::units::job_rate, unit_job_rate);
CIV3_NATIVE(thiscall, civ3::units::job_turns_left, unit_job_turns_left);
CIV3_NATIVE(thiscall, civ3::units::work_simple_job, unit_work_simple_job);
CIV3_NATIVE(thiscall, civ3::units::build_airfield, unit_build_airfield);
CIV3_NATIVE(thiscall, civ3::units::build_radar_tower, unit_build_radar_tower);
CIV3_NATIVE(thiscall, civ3::units::build_outpost, unit_build_outpost);
CIV3_NATIVE(thiscall, civ3::units::load, unit_load);
CIV3_NATIVE(thiscall, civ3::units::disembark, unit_disembark);
CIV3_NATIVE(thiscall, civ3::units::disembark_passengers, unit_disembark_passengers);
CIV3_NATIVE(thiscall, civ3::units::airdrop, unit_airdrop);
CIV3_NATIVE(thiscall, civ3::units::airdrop_passengers, unit_airdrop_passengers);
CIV3_NATIVE(thiscall, civ3::units::land_airdrop, unit_land_airdrop);
CIV3_NATIVE(thiscall, civ3::units::airlift, unit_airlift);
CIV3_NATIVE(thiscall, civ3::units::rebase, unit_rebase);
CIV3_NATIVE(thiscall, civ3::units::air_recon, unit_air_recon);
CIV3_NATIVE(thiscall, civ3::units::clear_air_recon, unit_clear_air_recon);
CIV3_NATIVE(thiscall, civ3::units::precision_strike, unit_precision_strike);
CIV3_NATIVE(thiscall, civ3::units::try_flying_over_tile, unit_try_flying_over_tile);
CIV3_NATIVE(thiscall, civ3::units::upgrade, unit_upgrade);
CIV3_NATIVE(thiscall, civ3::units::disband, unit_disband);
CIV3_NATIVE(thiscall, civ3::units::sacrifice_culture, unit_sacrifice_culture);
CIV3_NATIVE(thiscall, civ3::units::sacrifice, unit_sacrifice);
CIV3_NATIVE(thiscall, civ3::units::join_city, unit_join_city);
CIV3_NATIVE(thiscall, civ3::units::hurry_production, unit_hurry_production);
CIV3_NATIVE(thiscall, civ3::units::start_science_age, unit_start_science_age);
CIV3_NATIVE(thiscall, civ3::units::form_army, unit_form_army);
CIV3_NATIVE(thiscall, civ3::units::load_into_army, unit_add_to_army);
CIV3_NATIVE(thiscall, civ3::units::can_heal_at, unit_can_heal_at);
CIV3_NATIVE(thiscall, civ3::units::heal, unit_heal);
CIV3_NATIVE(thiscall, civ3::units::wake, unit_wake);
CIV3_NATIVE(thiscall, civ3::units::start_turn, unit_start_turn);
CIV3_NATIVE(thiscall, civ3::units::leave_group, unit_leave_group);
CIV3_NATIVE(thiscall, civ3::units::despawn, unit_despawn);
CIV3_NATIVE(thiscall, civ3::units::found_city, unit_found_city);
CIV3_NATIVE(stdcall, civ3::cities::not_capped_or_starving, city_not_capped_or_starving);
CIV3_NATIVE(thiscall, civ3::cities::can_teleport, city_can_teleport);

namespace civ3::units {

// A walk of the units on a tile as the original's: the first through the
// tile's get_unit and tile_units_get, with the walk's `next` a local of the
// frame at `next` (its address is passed), and the others as the original
// inlines tile_units_get. The calls are `depth` below the entry esp, below
// `next` where it is a local.
struct Stack {
	rc::Cpu& c;
	gaddr<int32_t> next;

	int32_t first(const Tile& t, uint32_t depth) const {
		const auto slot = t.get_unit_at(c, depth);
		return direct_at<tile_units::get>(c, depth, the_tile_units(c), slot, next);
	}
	int32_t after() const {
		return tile_units::get(c, the_tile_units(c), deref(c, next).get(), next);
	}
};

} // namespace civ3::units

CIV3_NATIVE(thiscall, civ3::units::set_opponent, unit_opponent_set);
CIV3_NATIVE(thiscall, civ3::units::opponent, unit_opponent);
CIV3_NATIVE(thiscall, civ3::units::construct_base, unit_base_construct);
CIV3_NATIVE(thiscall, civ3::units::construct, unit_construct);
CIV3_NATIVE(thiscall, civ3::units::record_size, unit_record_size);
CIV3_NATIVE(thiscall, civ3::units::write, unit_write);
CIV3_NATIVE(thiscall, civ3::units::read, unit_read);

CIV3_NATIVE(thiscall, civ3::units::type_art_path, scenario_unit_art_path);
CIV3_NATIVE(thiscall, civ3::units::animation_path, unit_animation_path);
