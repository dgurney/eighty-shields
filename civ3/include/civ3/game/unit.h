// The units of a game in progress (docs/re/units.md): the objects of the
// UNIT records of a saved game, made with `new 0x404`, and the list that
// holds them by id. Not the scenario's UNIT records (biq::Unit in
// civ3/game/scenario.h, a section of a scenario's map), which share
// the FOURCC. The constructor and the record's methods are in
// civ3/game/unit.cpp.
#pragma once

#include "civ3/engine/dataio.h"
#include "civ3/view.h"

namespace civ3 {

// The ids of the units that escort a unit, a record of its own (IDLS) inside
// the unit: a std::vector<int> that the constructor and a read reset to ten
// free slots (-1), and its count, which the record saves with the ids after
// it.
struct UnitEscortersLayout {
	embed<DataIO> io;                  // 0x00, "IDLS": its record is 0x1c to 0x23, then `count` ids
	int32_t unknown_1c;                // 0x1c, 1 from the constructor; saved
	int32_t count;                     // 0x20, the ids saved: the vector's size as reset
	uint8_t allocator;                 // 0x24, the vector's allocator: a byte the constructor copies from its stack
	uint8_t pad0[0x28 - 0x25];
	gaddr<int32_t> first;              // 0x28, the vector's elements: unit ids, -1 for a free slot
	gaddr<int32_t> last;               // 0x2c, past the last element
	gaddr<int32_t> end;                // 0x30, past the storage
};
static_assert(offsetof(UnitEscortersLayout, unknown_1c) == 0x1c);
static_assert(offsetof(UnitEscortersLayout, count) == 0x20);
static_assert(offsetof(UnitEscortersLayout, allocator) == 0x24);
static_assert(offsetof(UnitEscortersLayout, first) == 0x28);
static_assert(offsetof(UnitEscortersLayout, last) == 0x2c);
static_assert(offsetof(UnitEscortersLayout, end) == 0x30);
static_assert(sizeof(UnitEscortersLayout) == 0x34);

struct UnitEscorters : View<UnitEscorters, UnitEscortersLayout> {
	using View::View;
	CIV3_FIELD(io) CIV3_FIELD(unknown_1c) CIV3_FIELD(count) CIV3_FIELD(allocator) CIV3_FIELD(first)
	CIV3_FIELD(last) CIV3_FIELD(end)

	// The slots that a reset gives.
	static constexpr int32_t capacity = 10;
};

// The unit's animation, an object of the engine's whose fields are not
// declared yet (docs/re/units.md).
struct UnitAnimationLayout {
	uint32_t vtable;                   // 0x000
	uint8_t pad0[0x188 - 0x004];
};
static_assert(sizeof(UnitAnimationLayout) == 0x188);

struct UnitAnimation : View<UnitAnimation, UnitAnimationLayout> {
	using View::View;
	CIV3_FIELD(vtable)
};

// A unit, the same in both releases (docs/re/units.md): a class whose base
// derives from DataIO, at 0, and from a class of one virtual method, at 0x1c,
// whose objects the game's lists hold (the unit list's items point there).
// Its methods take the unit itself, not the item. The constructor writes
// none of the game's fields, which the spawning code sets (init, 0x005ca540 /
// 0x005bb9e0), nor clears them: a unit made in a session saves what its
// memory held before.
struct UnitLayout {
	embed<DataIO> io;                  // 0x000, "UNIT": its record is 0x20 to 0x1f7, then `escorters`
	uint32_t item_vtable;              // 0x01c, the list item's: the unit list points here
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
	uint32_t status;                   // 0x048, flags (docs/re/units.md)
	int32_t damage;                    // 0x04c, hit points lost
	int32_t moves_used;                // 0x050, in thirds of a move
	int32_t job_progress;              // 0x054, a worker's turns of work on its job
	int32_t job;                       // 0x058, a worker's job, the map's index of it, or -1
	uint8_t selected;                  // 0x05c, the unit the player has selected
	uint8_t unknown_5d;                // 0x05d
	uint8_t pad0[0x60 - 0x5e];
	int32_t container;                 // 0x060, the id of the army it is in, or -1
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
	uint8_t unknown_1ed;               // 0x1ed, cleared as its turn starts [guess]
	uint8_t pad4[0x1f0 - 0x1ee];
	int32_t record_version;            // 0x1f0, the UNIT record's: Unit::current_record_version
	int32_t leader_kind;               // 0x1f4, a great leader's kind: Unit::LeaderKind, 0 for none
	embed<UnitEscorters> escorters;    // 0x1f8, "IDLS"
	int32_t unknown_22c;               // 0x22c, 0 from the constructor; not saved
	int32_t unknown_230;               // 0x230, -1 from the constructor
	int32_t unknown_234;               // 0x234, 0
	int32_t unknown_238;               // 0x238, 0
	int32_t unknown_23c;               // 0x23c, 0
	int32_t unknown_240;               // 0x240, 0
	uint8_t unknown_244;               // 0x244, 0
	uint8_t pad5[0x248 - 0x245];
	int32_t unknown_248;               // 0x248, -1
	uint8_t unknown_24c;               // 0x24c, 0
	uint8_t unknown_24d;               // 0x24d, 0; set_state picks an animation by it
	uint8_t unknown_24e;               // 0x24e, 0
	uint8_t unknown_24f;               // 0x24f, 0
	uint8_t unknown_250;               // 0x250, 0
	uint8_t pad6[0x254 - 0x251];
	int32_t unknown_254;               // 0x254, -1
	uint8_t unknown_258;               // 0x258, 1
	uint8_t unknown_259;               // 0x259, 0
	uint8_t pad7[0x25c - 0x25a];
	int32_t screen_rect[4];            // 0x25c, nothing of the constructor's [guess: where it was last drawn]
	int32_t unknown_26c[4];            // 0x26c, from init
	embed<UnitAnimation> animation;    // 0x27c
};
static_assert(offsetof(UnitLayout, item_vtable) == 0x01c);
static_assert(offsetof(UnitLayout, id) == 0x020);
static_assert(offsetof(UnitLayout, x) == 0x024);
static_assert(offsetof(UnitLayout, y) == 0x028);
static_assert(offsetof(UnitLayout, previous_x) == 0x02c);
static_assert(offsetof(UnitLayout, previous_y) == 0x030);
static_assert(offsetof(UnitLayout, owner) == 0x034);
static_assert(offsetof(UnitLayout, race) == 0x038);
static_assert(offsetof(UnitLayout, barbarian_tribe) == 0x03c);
static_assert(offsetof(UnitLayout, type) == 0x040);
static_assert(offsetof(UnitLayout, experience) == 0x044);
static_assert(offsetof(UnitLayout, status) == 0x048);
static_assert(offsetof(UnitLayout, damage) == 0x04c);
static_assert(offsetof(UnitLayout, moves_used) == 0x050);
static_assert(offsetof(UnitLayout, job_progress) == 0x054);
static_assert(offsetof(UnitLayout, job) == 0x058);
static_assert(offsetof(UnitLayout, selected) == 0x05c);
static_assert(offsetof(UnitLayout, unknown_5d) == 0x05d);
static_assert(offsetof(UnitLayout, container) == 0x060);
static_assert(offsetof(UnitLayout, state) == 0x064);
static_assert(offsetof(UnitLayout, automated) == 0x068);
static_assert(offsetof(UnitLayout, recon_x) == 0x06c);
static_assert(offsetof(UnitLayout, recon_y) == 0x070);
static_assert(offsetof(UnitLayout, name) == 0x074);
static_assert(offsetof(UnitLayout, goto_x) == 0x0b0);
static_assert(offsetof(UnitLayout, goto_y) == 0x0b4);
static_assert(offsetof(UnitLayout, target_x) == 0x0b8);
static_assert(offsetof(UnitLayout, target_y) == 0x0bc);
static_assert(offsetof(UnitLayout, path) == 0x0c0);
static_assert(offsetof(UnitLayout, path_length) == 0x1c0);
static_assert(offsetof(UnitLayout, escortee) == 0x1c4);
static_assert(offsetof(UnitLayout, ai_city) == 0x1c8);
static_assert(offsetof(UnitLayout, unknown_1cc) == 0x1cc);
static_assert(offsetof(UnitLayout, army_top_defender) == 0x1d0);
static_assert(offsetof(UnitLayout, army_size) == 0x1d4);
static_assert(offsetof(UnitLayout, old_escorter) == 0x1d8);
static_assert(offsetof(UnitLayout, unknown_1dc) == 0x1dc);
static_assert(offsetof(UnitLayout, bombard_x) == 0x1e0);
static_assert(offsetof(UnitLayout, bombard_y) == 0x1e4);
static_assert(offsetof(UnitLayout, group_move) == 0x1e8);
static_assert(offsetof(UnitLayout, captive_type) == 0x1ea);
static_assert(offsetof(UnitLayout, captive_race) == 0x1ec);
static_assert(offsetof(UnitLayout, unknown_1ed) == 0x1ed);
static_assert(offsetof(UnitLayout, record_version) == 0x1f0);
static_assert(offsetof(UnitLayout, leader_kind) == 0x1f4);
static_assert(offsetof(UnitLayout, escorters) == 0x1f8);
static_assert(offsetof(UnitLayout, unknown_22c) == 0x22c);
static_assert(offsetof(UnitLayout, unknown_230) == 0x230);
static_assert(offsetof(UnitLayout, unknown_234) == 0x234);
static_assert(offsetof(UnitLayout, unknown_238) == 0x238);
static_assert(offsetof(UnitLayout, unknown_23c) == 0x23c);
static_assert(offsetof(UnitLayout, unknown_240) == 0x240);
static_assert(offsetof(UnitLayout, unknown_244) == 0x244);
static_assert(offsetof(UnitLayout, unknown_248) == 0x248);
static_assert(offsetof(UnitLayout, unknown_24c) == 0x24c);
static_assert(offsetof(UnitLayout, unknown_24d) == 0x24d);
static_assert(offsetof(UnitLayout, unknown_24e) == 0x24e);
static_assert(offsetof(UnitLayout, unknown_24f) == 0x24f);
static_assert(offsetof(UnitLayout, unknown_250) == 0x250);
static_assert(offsetof(UnitLayout, unknown_254) == 0x254);
static_assert(offsetof(UnitLayout, unknown_258) == 0x258);
static_assert(offsetof(UnitLayout, unknown_259) == 0x259);
static_assert(offsetof(UnitLayout, screen_rect) == 0x25c);
static_assert(offsetof(UnitLayout, unknown_26c) == 0x26c);
static_assert(offsetof(UnitLayout, animation) == 0x27c);
static_assert(sizeof(UnitLayout) == 0x404);

struct Unit : View<Unit, UnitLayout> {
	using View::View;
	CIV3_FIELD(io) CIV3_FIELD(item_vtable) CIV3_FIELD(id) CIV3_FIELD(x) CIV3_FIELD(y) CIV3_FIELD(previous_x)
	CIV3_FIELD(previous_y) CIV3_FIELD(owner) CIV3_FIELD(race) CIV3_FIELD(barbarian_tribe) CIV3_FIELD(type)
	CIV3_FIELD(experience) CIV3_FIELD(status) CIV3_FIELD(damage) CIV3_FIELD(moves_used) CIV3_FIELD(job_progress)
	CIV3_FIELD(job) CIV3_FIELD(selected) CIV3_FIELD(unknown_5d) CIV3_FIELD(container) CIV3_FIELD(state)
	CIV3_FIELD(automated) CIV3_FIELD(recon_x) CIV3_FIELD(recon_y) CIV3_FIELD(name) CIV3_FIELD(goto_x)
	CIV3_FIELD(goto_y) CIV3_FIELD(target_x) CIV3_FIELD(target_y) CIV3_FIELD(path) CIV3_FIELD(path_length)
	CIV3_FIELD(escortee) CIV3_FIELD(ai_city) CIV3_FIELD(unknown_1cc) CIV3_FIELD(army_top_defender)
	CIV3_FIELD(army_size) CIV3_FIELD(old_escorter) CIV3_FIELD(unknown_1dc) CIV3_FIELD(bombard_x)
	CIV3_FIELD(bombard_y) CIV3_FIELD(group_move) CIV3_FIELD(captive_type) CIV3_FIELD(captive_race)
	CIV3_FIELD(unknown_1ed) CIV3_FIELD(record_version) CIV3_FIELD(leader_kind) CIV3_FIELD(escorters)
	CIV3_FIELD(unknown_22c) CIV3_FIELD(unknown_230) CIV3_FIELD(unknown_234) CIV3_FIELD(unknown_238)
	CIV3_FIELD(unknown_23c) CIV3_FIELD(unknown_240) CIV3_FIELD(unknown_244) CIV3_FIELD(unknown_248)
	CIV3_FIELD(unknown_24c) CIV3_FIELD(unknown_24d) CIV3_FIELD(unknown_24e) CIV3_FIELD(unknown_24f)
	CIV3_FIELD(unknown_250) CIV3_FIELD(unknown_254) CIV3_FIELD(unknown_258) CIV3_FIELD(unknown_259)
	CIV3_FIELD(screen_rect) CIV3_FIELD(unknown_26c) CIV3_FIELD(animation)

	// The UNIT record's format that the game writes: from 2 on, the escorters
	// follow it.
	static constexpr int32_t current_record_version = 2;
	// Where the list's items point.
	static constexpr uint32_t item_offset = 0x1c;

	// The orders in `state` that the code compares with. Its other values
	// are workers' jobs, automation and the like (docs/re/units.md).
	enum State : int32_t {
		no_orders = 0x00,  // what set_state(0) gives, as clear_orders does
		fortified = 0x01,  // [guess]
		first_job = 0x02,  // a worker's job from here to last_job, of the standing orders' first pass
		last_job = 0x0e,
		go_to = 0x10,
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
		escorts_needed = 0x14,             // () -> how many escorters it wants
		unknown_18 = 0x18,                 // ()
		unknown_1c = 0x1c,                 // ()
		has_enough_escorts = 0x20,         // () -> bool, against escorts_needed
		unknown_24 = 0x24,                 // (a, b)
		unknown_28 = 0x28,                 // (a, b)
		unknown_2c = 0x2c,                 // (a, b, c)
		unknown_30 = 0x30,                 // (a, b)
		unknown_34 = 0x34,                 // ()
		unknown_38 = 0x38,                 // (a)
		is_enemy_of_player = 0x3c,         // (player, bool) -> bool [guess]
		is_enemy_of_unit = 0x40,           // (Unit*, bool) -> bool, through is_enemy_of_player [guess]
		unknown_44 = 0x44,                 // (), may upgrade the unit
		unknown_48 = 0x48,                 // (a)
		step = 0x4c,                       // (direction, flag): moves to the neighbouring tile; the go-to's
		teleport = 0x50,                   // (x, y, Unit*) [guess]
		take_turn = 0x54,                  // (): the unit's turn, its orders carried out
		standing_orders = 0x58,            // (pass, 0 to 14): take_turn if the type's AI strategy has the pass's bit
		carry_out_orders = 0x5c,           // (): what `state` asks, auto-bombardment among it
		set_target = 0x60,                 // (x, y): target_x and target_y, for types with a flag
		unknown_64 = 0x64,                 // ()
		clear_orders = 0x68,               // (): no orders, not automated, not escorting
		unknown_6c = 0x6c,                 // (Unit*): compares the two units' types
	};
	static constexpr uint32_t slot_count = 0x70 / 4;

	// The unit's turn (#63), and the standing orders' pass `pass`.
	uint32_t take_turn_now(rc::Cpu& c) const { return call_virtual(c, take_turn); }
	uint32_t run_standing_orders(rc::Cpu& c, uint32_t pass) const { return call_virtual(c, standing_orders, {pass}); }
};

// The unit list, a static object (`Game+0x830` in Steam, `+0x828` in GOG):
// an array of entries indexed by the units' ids, whose free ones are linked.
struct UnitListEntryLayout {
	int32_t next_free;                 // 0x0, the next free entry, -1 for the last or a used one
	uint32_t item;                     // 0x4, the unit + Unit::item_offset, or 0
};
static_assert(offsetof(UnitListEntryLayout, item) == 0x4);
static_assert(sizeof(UnitListEntryLayout) == 0x8);

struct UnitListEntry : View<UnitListEntry, UnitListEntryLayout> {
	using View::View;
	CIV3_FIELD(next_free) CIV3_FIELD(item)
};

struct UnitListLayout {
	uint32_t vtable;                   // 0x00
	gaddr<UnitListEntry> entries;      // 0x04, `capacity` of them, or null before the first unit
	int32_t free_head;                 // 0x08, the first free entry, -1 for none
	int32_t free_count;                // 0x0c
	int32_t last;                      // 0x10, the highest id in use, -1 for none
	int32_t capacity;                  // 0x14
};
static_assert(offsetof(UnitListLayout, entries) == 0x04);
static_assert(offsetof(UnitListLayout, free_head) == 0x08);
static_assert(offsetof(UnitListLayout, free_count) == 0x0c);
static_assert(offsetof(UnitListLayout, last) == 0x10);
static_assert(offsetof(UnitListLayout, capacity) == 0x14);
static_assert(sizeof(UnitListLayout) == 0x18);

struct UnitList : View<UnitList, UnitListLayout> {
	using View::View;
	CIV3_FIELD(vtable) CIV3_FIELD(entries) CIV3_FIELD(free_head) CIV3_FIELD(free_count) CIV3_FIELD(last)
	CIV3_FIELD(capacity)

	// The unit of an id, or a null view, as the game's code finds it: the id
	// is compared with `last` (signed), not with `capacity`.
	Unit find(int32_t id) const {
		if (!entries() || id < 0 || id > last()) return {mem, 0};
		const uint32_t item = entries()[static_cast<uint32_t>(id)].item();
		return {mem, item ? item - Unit::item_offset : 0};
	}
};

inline UnitList the_units(const rc::Cpu& c) { return {c, globals::units}; }

} // namespace civ3
