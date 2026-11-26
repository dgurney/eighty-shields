// The scenario's unit types, its PRTO section: one record per unit type,
// whose fields are the file's from the record's length on. A unit's type is
// its index in the scenario's array. The readers, the write and the
// constructor are in civ3/game/biq/unit_type.cpp.
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"
#include "civ3/guest/word.h"

namespace civ3::biq {

// MSVC 6's std::vector<int>: its allocator, which is empty and takes a byte,
// and the start, end and capacity of its block of ints, all null when it has
// none.
struct IntVectorLayout {
	uint8_t allocator;                 // 0x00
	uint8_t pad0[3];
	gaddr<int32_t> first;              // 0x04
	gaddr<int32_t> last;               // 0x08
	gaddr<int32_t> end;                // 0x0c
};
static_assert(offsetof(IntVectorLayout, first) == 0x04);
static_assert(offsetof(IntVectorLayout, last) == 0x08);
static_assert(offsetof(IntVectorLayout, end) == 0x0c);
static_assert(sizeof(IntVectorLayout) == 0x10);

struct IntVector : View<IntVector, IntVectorLayout> {
	using View::View;
	CIV3_FIELDS(allocator, first, last, end)
};

// A list of a unit type's record, as the file has it: a field of its own,
// then the count and the ints, which the vector holds.
struct IntListLayout {
	int32_t unknown_0;                 // 0x00, 1 in every record of conquests.biq
	int32_t count;                     // 0x04
	embed<IntVector> items;            // 0x08
};
static_assert(offsetof(IntListLayout, count) == 0x04);
static_assert(offsetof(IntListLayout, items) == 0x08);
static_assert(sizeof(IntListLayout) == 0x18);

struct IntList : View<IntList, IntListLayout> {
	using View::View;
	CIV3_FIELDS(unknown_0, count, items)
};

// A unit type. What the movement cost and the path search read of it:
// `movement`, `unit_class`, `abilities`, `ai_strategies` (the workers' and
// the settlers' bits) and `ignore_movement_cost`.
struct UnitTypeLayout {
	uint32_t unread;                   // 0x000, of the record's length, the bytes not read
	int32_t zone_of_control;           // 0x004, 1 for the units that exert one
	char name[32];                     // 0x008
	char civilopedia_entry[32];        // 0x028
	int32_t bombard_strength;          // 0x048
	int32_t bombard_range;             // 0x04c
	int32_t capacity;                  // 0x050, the units it carries
	int32_t shield_cost;               // 0x054
	int32_t defence;                   // 0x058
	int32_t icon;                      // 0x05c
	int32_t attack;                    // 0x060
	int32_t operational_range;         // 0x064
	int32_t population_cost;           // 0x068
	int32_t rate_of_fire;              // 0x06c
	int32_t movement;                  // 0x070, in whole moves
	int32_t required_tech;             // 0x074, a TECH record's index, or -1
	int32_t upgrade_to;                // 0x078, a PRTO record's index, or -1
	int32_t required_resources[3];     // 0x07c, GOOD records' indexes, or -1
	uint32_t abilities;                // 0x088, a bit per ability: has_ability's 0 to 31
	uint32_t ai_strategies;            // 0x08c, a bit per strategy
	uint32_t available_to;             // 0x090, a bit per civilization
	uint32_t old_orders;               // 0x094, a file's before 10.0, which the reader moves to `actions`
	uint32_t old_air_missions;         // 0x098, the same
	int32_t unit_class;                // 0x09c, UnitType::land, sea or air
	int32_t base_type;                 // 0x0a0, the PRTO record it is a strategy of, or -1 for a type of its own
	int32_t hit_point_bonus;           // 0x0a4
	uint32_t actions[5];               // 0x0a8, a bit per action, by UnitType::Actions
	int32_t bombard_effects;           // 0x0bc
	uint8_t ignore_movement_cost[14];  // 0x0c0, per TERR record
	uint8_t pad0[2];
	int32_t requires_support;          // 0x0d0
	int32_t cost_format;               // 0x0d4, UnitType::current_cost_format: older ones count in tens
	int32_t telepad_range;             // 0x0d8, the tiles, in x and y, a telepad of the type carries over
	embed<IntList> unit_telepads;      // 0x0dc
	int32_t enslave_results_in;        // 0x0f4, a PRTO record's index, or -1
	embed<IntList> stealth_targets;    // 0x0f8, PRTO records' indexes
	embed<IntList> building_telepads;  // 0x110
	uint8_t creates_craters;           // 0x128
	uint8_t pad1[3];
	float worker_strength;             // 0x12c
	uint32_t more_abilities;           // 0x130, has_ability's from 32 on
	int32_t air_defence;               // 0x134
};
static_assert(offsetof(UnitTypeLayout, zone_of_control) == 0x004);
static_assert(offsetof(UnitTypeLayout, name) == 0x008);
static_assert(offsetof(UnitTypeLayout, civilopedia_entry) == 0x028);
static_assert(offsetof(UnitTypeLayout, bombard_strength) == 0x048);
static_assert(offsetof(UnitTypeLayout, bombard_range) == 0x04c);
static_assert(offsetof(UnitTypeLayout, capacity) == 0x050);
static_assert(offsetof(UnitTypeLayout, shield_cost) == 0x054);
static_assert(offsetof(UnitTypeLayout, defence) == 0x058);
static_assert(offsetof(UnitTypeLayout, icon) == 0x05c);
static_assert(offsetof(UnitTypeLayout, attack) == 0x060);
static_assert(offsetof(UnitTypeLayout, operational_range) == 0x064);
static_assert(offsetof(UnitTypeLayout, population_cost) == 0x068);
static_assert(offsetof(UnitTypeLayout, rate_of_fire) == 0x06c);
static_assert(offsetof(UnitTypeLayout, movement) == 0x070);
static_assert(offsetof(UnitTypeLayout, required_tech) == 0x074);
static_assert(offsetof(UnitTypeLayout, upgrade_to) == 0x078);
static_assert(offsetof(UnitTypeLayout, required_resources) == 0x07c);
static_assert(offsetof(UnitTypeLayout, abilities) == 0x088);
static_assert(offsetof(UnitTypeLayout, ai_strategies) == 0x08c);
static_assert(offsetof(UnitTypeLayout, available_to) == 0x090);
static_assert(offsetof(UnitTypeLayout, old_orders) == 0x094);
static_assert(offsetof(UnitTypeLayout, old_air_missions) == 0x098);
static_assert(offsetof(UnitTypeLayout, unit_class) == 0x09c);
static_assert(offsetof(UnitTypeLayout, base_type) == 0x0a0);
static_assert(offsetof(UnitTypeLayout, hit_point_bonus) == 0x0a4);
static_assert(offsetof(UnitTypeLayout, actions) == 0x0a8);
static_assert(offsetof(UnitTypeLayout, bombard_effects) == 0x0bc);
static_assert(offsetof(UnitTypeLayout, ignore_movement_cost) == 0x0c0);
static_assert(offsetof(UnitTypeLayout, requires_support) == 0x0d0);
static_assert(offsetof(UnitTypeLayout, cost_format) == 0x0d4);
static_assert(offsetof(UnitTypeLayout, telepad_range) == 0x0d8);
static_assert(offsetof(UnitTypeLayout, unit_telepads) == 0x0dc);
static_assert(offsetof(UnitTypeLayout, enslave_results_in) == 0x0f4);
static_assert(offsetof(UnitTypeLayout, stealth_targets) == 0x0f8);
static_assert(offsetof(UnitTypeLayout, building_telepads) == 0x110);
static_assert(offsetof(UnitTypeLayout, creates_craters) == 0x128);
static_assert(offsetof(UnitTypeLayout, worker_strength) == 0x12c);
static_assert(offsetof(UnitTypeLayout, more_abilities) == 0x130);
static_assert(offsetof(UnitTypeLayout, air_defence) == 0x134);
static_assert(sizeof(UnitTypeLayout) == 0x138);

struct UnitType : View<UnitType, UnitTypeLayout> {
	using View::View;
	static constexpr uint32_t tag = fourcc("PRTO");
	CIV3_FIELDS(unread, zone_of_control, name, civilopedia_entry, bombard_strength, bombard_range, capacity,
	            shield_cost, defence, icon, attack, operational_range, population_cost, rate_of_fire, movement,
	            required_tech, upgrade_to, required_resources, abilities, ai_strategies, available_to, old_orders,
	            old_air_missions, unit_class, base_type, hit_point_bonus, actions, bombard_effects,
	            ignore_movement_cost, requires_support, cost_format, telepad_range, unit_telepads, enslave_results_in,
	            stealth_targets, building_telepads, creates_craters, worker_strength, more_abilities, air_defence)

	// unit_class.
	enum Class : int32_t { land = 0, sea = 1, air = 2 };
	// The words of `actions`. An action's id has the word in its top 4 bits
	// and the action's bit below them.
	enum Actions : uint32_t { orders = 0, special_actions = 1, worker_actions = 2, air_missions = 3, actions_mix = 4 };
	static constexpr uint32_t action_bits = 0x0fffffff;
	// Abilities, by the index has_ability takes. The cruise missile's and the
	// nuclear weapon's are those prepare_bombard sends to cruise_missile and
	// nuke (civ3/game/unit_strikes.cpp); the great leader's the one the
	// scientific leader's age asks (can_perform_command's 0x10200000); the
	// king's the one whose last unit loses a regicide game
	// (civ3/game/player_end.cpp).
	static constexpr uint32_t wheeled = 0;
	static constexpr uint32_t foot_unit = 1;
	static constexpr uint32_t blitz = 2;
	static constexpr uint32_t cruise_missile = 3;
	static constexpr uint32_t all_terrain_as_roads = 4;
	static constexpr uint32_t radar = 5;
	static constexpr uint32_t amphibious = 6;
	static constexpr uint32_t invisible = 7;
	static constexpr uint32_t carries_only_aircraft = 8;
	static constexpr uint32_t draftable = 9;
	static constexpr uint32_t immobile = 10;
	static constexpr uint32_t sinks_at_sea = 0x0b;
	static constexpr uint32_t sinks_in_ocean = 0x0c;
	static constexpr uint32_t flag_unit = 0x0d;
	static constexpr uint32_t carries_only_foot_units = 0x0e;
	static constexpr uint32_t starts_golden_age = 0x0f;
	static constexpr uint32_t nuclear = 0x10;
	static constexpr uint32_t hidden_nationality = 0x11;
	static constexpr uint32_t army = 0x12;
	static constexpr uint32_t great_leader = 0x13;
	static constexpr uint32_t stealth = 0x15;
	static constexpr uint32_t detects_invisible = 0x16;
	static constexpr uint32_t tactical_missile = 0x17;
	static constexpr uint32_t carries_only_tactical_missiles = 0x18;
	// The editor's names: a battle of two of them shows their attacks from
	// their tiles (fight_animations.cpp's animate_start), and one turns to
	// face its target first (animate_face, play_attack_animation).
	static constexpr uint32_t ranged_attack_animations = 0x19;
	static constexpr uint32_t rotate_before_attack = 0x1a;
	static constexpr uint32_t lethal_land = 0x1b;
	static constexpr uint32_t lethal_sea = 0x1c;
	static constexpr uint32_t king = 0x1d;
	// The strategy of ai_strategies that the reader gives a worker strength.
	static constexpr uint32_t terraform = 12;
	// The cost_format a record has after it is read; the reader multiplies the
	// cost of a record of an older one by 10.
	static constexpr int32_t current_cost_format = 7;
};

namespace unit_type {

int32_t read(rc::Cpu& c, UnitType t, gaddr<CrtFile> stream, uint32_t version_bits);

// Whether it has an ability: bit `ability` of `abilities`, from 32 on of
// `more_abilities`, the shift's count taken modulo 32.
bool has_ability(rc::Cpu& c, UnitType t, int32_t ability);

// write(file): the record's length and fields (writer.h), as its reader
// reads them. Returns fseek's result.
int32_t write(rc::Cpu& c, UnitType t, gaddr<CrtFile> file);
// Whether it has an action (civ3/game/unit_commands.cpp): its bit in the
// word of `actions` that the top 4 bits give, read at that index unchecked.
bool has_action(rc::Cpu& c, UnitType t, uint32_t action);

} // namespace unit_type

namespace int_list {

Word read(rc::Cpu& c, IntList list, gaddr<CrtFile> stream, gaddr<uint32_t> unread);

// Whether one of the list's ints is `v` (civ3/game/unit_commands.cpp).
bool contains(rc::Cpu& c, IntList l, int32_t v);

} // namespace int_list

} // namespace civ3::biq

CIV3_NATIVE(thiscall, civ3::biq::unit_type::has_ability, unit_type_has_ability);
CIV3_NATIVE(thiscall, civ3::biq::unit_type::write, unit_type_write);
CIV3_NATIVE(thiscall, civ3::biq::unit_type::has_action, unit_type_has_action);
CIV3_NATIVE(thiscall, civ3::biq::int_list::contains, int_list_contains);
CIV3_NATIVE(thiscall, civ3::biq::unit_type::read, unit_type_read);
CIV3_NATIVE(thiscall, civ3::biq::int_list::read, int_list_read);
