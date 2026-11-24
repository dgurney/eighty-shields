// The scenario's GAME and RULE sections: one record each, which the loader
// reads into two objects of the scenario rather than into an array. GAME is
// the scenario's setup and victory conditions, RULE the general rules. Their
// readers, resets and writes are in civ3/game/biq/game_rules.cpp.
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3::biq {

// The GAME section's object, the scenario's at 0xbc8: no vtable. Its fields
// are as in the file but for search_path, which the resolver fills, and
// the order: the reader reads gold_for_capture, the flags at 0x1a70 to
// 0x1a72, unknown_1b90 and eruption_period late, and a format before 11.19
// stops after search_folders. The playable civilizations' two arrays are the
// count's, through set_playable_civ_count.
struct GameSetupLayout {
	int32_t use_default_rules;         // 0x0000, 1 from reset
	int32_t default_victory_conditions; // 0x0004, 1 from reset
	gaddr<int32_t> playable_civs;      // 0x0008, RACE indices: new int[playable_civ_count], -1 at first
	gaddr<int32_t> civ_alliances;      // 0x000c, the alliance of each: new int[playable_civ_count], 0 at first
	int32_t playable_civ_count;        // 0x0010
	uint32_t rules;                    // 0x0014, bits; the loader sets added_in_12_08 for older files
	int32_t place_captured_units;      // 0x0018, 1 from reset
	int32_t auto_place_kings;          // 0x001c, 1 from reset
	int32_t auto_place_victory_locations; // 0x0020, 1 from reset
	int32_t debug_mode;                // 0x0024
	int32_t use_time_limit;            // 0x0028
	int32_t base_time_unit;            // 0x002c
	int32_t start_month;               // 0x0030, 1 to 12
	int32_t start_week;                // 0x0034, 1 to 52
	int32_t start_year;                // 0x0038, -4000 from reset
	int32_t minute_time_limit;         // 0x003c
	int32_t turn_limit;                // 0x0040, 540 from reset
	int32_t turns_per_timescale_part[7]; // 0x0044
	int32_t time_units_per_turn[7];    // 0x0060
	int32_t victory_point_limit;       // 0x007c
	int32_t city_elimination_count;    // 0x0080
	int32_t one_city_culture_win_limit; // 0x0084
	int32_t all_cities_culture_win_limit; // 0x0088
	int32_t domination_terrain_percent; // 0x008c
	int32_t domination_population_percent; // 0x0090
	int32_t wonder_vp;                 // 0x0094
	int32_t defeating_unit_vp;         // 0x0098
	int32_t advancement_vp;            // 0x009c
	int32_t city_conquest_vp;          // 0x00a0
	int32_t victory_location_vp;       // 0x00a4
	int32_t capture_special_unit_vp;   // 0x00a8
	int32_t gold_for_capture;          // 0x00ac
	int32_t unknown_b0;                // 0x00b0, the constructor's 0, not reset's; 1 makes "Fantasy" a search folder
	char search_folders[0x1450];       // 0x00b4, the scenario's folders, separated by ';'
	char alliance_names[5][256];       // 0x1504
	int32_t alliance_wars[5][5];       // 0x1a04, 1 where the alliances are at war
	int32_t alliance_victory_type;     // 0x1a68
	int32_t respawn_flag_units;        // 0x1a6c, 1 from reset
	uint8_t capture_any_flag;          // 0x1a70
	uint8_t map_visible;               // 0x1a71, from a dword in the older format
	uint8_t unknown_1a72;              // 0x1a72, 0 for the older format and where the record ends before it
	char plague_name[260];             // 0x1a73, "Black Death" from reset
	uint8_t permit_plagues;            // 0x1b77
	int32_t plague_earliest_start;     // 0x1b78
	int32_t plague_variation;          // 0x1b7c
	int32_t plague_duration;           // 0x1b80
	int32_t plague_strength;           // 0x1b84
	int32_t plague_grace_period;       // 0x1b88, 1 from reset
	int32_t plague_max_occurrences;    // 0x1b8c, 1 from reset
	int32_t unknown_1b90;              // 0x1b90, -1 from reset
	int32_t unknown_1b94;              // 0x1b94
	char unknown_name[260];            // 0x1b98, the scenario's name: "Unknown" from reset, its file's from the load sequence
	uint8_t retain_culture;            // 0x1c9c
	uint8_t pad0[0x1ca0 - 0x1c9d];
	int32_t eruption_period;           // 0x1ca0, 5000 for the older format and where the record ends before it
	char search_path[0x1450];          // 0x1ca4, not in the file: the resolver's fantasy folder
	int32_t mp_base_time;              // 0x30f4, 24 from reset
	int32_t mp_city_time;              // 0x30f8, 3 from reset
	int32_t mp_unit_time;              // 0x30fc, 1 from reset
};
static_assert(offsetof(GameSetupLayout, default_victory_conditions) == 0x0004);
static_assert(offsetof(GameSetupLayout, playable_civs) == 0x0008);
static_assert(offsetof(GameSetupLayout, civ_alliances) == 0x000c);
static_assert(offsetof(GameSetupLayout, playable_civ_count) == 0x0010);
static_assert(offsetof(GameSetupLayout, rules) == 0x0014);
static_assert(offsetof(GameSetupLayout, place_captured_units) == 0x0018);
static_assert(offsetof(GameSetupLayout, auto_place_kings) == 0x001c);
static_assert(offsetof(GameSetupLayout, auto_place_victory_locations) == 0x0020);
static_assert(offsetof(GameSetupLayout, debug_mode) == 0x0024);
static_assert(offsetof(GameSetupLayout, use_time_limit) == 0x0028);
static_assert(offsetof(GameSetupLayout, base_time_unit) == 0x002c);
static_assert(offsetof(GameSetupLayout, start_month) == 0x0030);
static_assert(offsetof(GameSetupLayout, start_week) == 0x0034);
static_assert(offsetof(GameSetupLayout, start_year) == 0x0038);
static_assert(offsetof(GameSetupLayout, minute_time_limit) == 0x003c);
static_assert(offsetof(GameSetupLayout, turn_limit) == 0x0040);
static_assert(offsetof(GameSetupLayout, turns_per_timescale_part) == 0x0044);
static_assert(offsetof(GameSetupLayout, time_units_per_turn) == 0x0060);
static_assert(offsetof(GameSetupLayout, victory_point_limit) == 0x007c);
static_assert(offsetof(GameSetupLayout, city_elimination_count) == 0x0080);
static_assert(offsetof(GameSetupLayout, one_city_culture_win_limit) == 0x0084);
static_assert(offsetof(GameSetupLayout, all_cities_culture_win_limit) == 0x0088);
static_assert(offsetof(GameSetupLayout, domination_terrain_percent) == 0x008c);
static_assert(offsetof(GameSetupLayout, domination_population_percent) == 0x0090);
static_assert(offsetof(GameSetupLayout, wonder_vp) == 0x0094);
static_assert(offsetof(GameSetupLayout, defeating_unit_vp) == 0x0098);
static_assert(offsetof(GameSetupLayout, advancement_vp) == 0x009c);
static_assert(offsetof(GameSetupLayout, city_conquest_vp) == 0x00a0);
static_assert(offsetof(GameSetupLayout, victory_location_vp) == 0x00a4);
static_assert(offsetof(GameSetupLayout, capture_special_unit_vp) == 0x00a8);
static_assert(offsetof(GameSetupLayout, gold_for_capture) == 0x00ac);
static_assert(offsetof(GameSetupLayout, unknown_b0) == 0x00b0);
static_assert(offsetof(GameSetupLayout, search_folders) == 0x00b4);
static_assert(offsetof(GameSetupLayout, alliance_names) == 0x1504);
static_assert(offsetof(GameSetupLayout, alliance_wars) == 0x1a04);
static_assert(offsetof(GameSetupLayout, alliance_victory_type) == 0x1a68);
static_assert(offsetof(GameSetupLayout, respawn_flag_units) == 0x1a6c);
static_assert(offsetof(GameSetupLayout, capture_any_flag) == 0x1a70);
static_assert(offsetof(GameSetupLayout, map_visible) == 0x1a71);
static_assert(offsetof(GameSetupLayout, unknown_1a72) == 0x1a72);
static_assert(offsetof(GameSetupLayout, plague_name) == 0x1a73);
static_assert(offsetof(GameSetupLayout, permit_plagues) == 0x1b77);
static_assert(offsetof(GameSetupLayout, plague_earliest_start) == 0x1b78);
static_assert(offsetof(GameSetupLayout, plague_variation) == 0x1b7c);
static_assert(offsetof(GameSetupLayout, plague_duration) == 0x1b80);
static_assert(offsetof(GameSetupLayout, plague_strength) == 0x1b84);
static_assert(offsetof(GameSetupLayout, plague_grace_period) == 0x1b88);
static_assert(offsetof(GameSetupLayout, plague_max_occurrences) == 0x1b8c);
static_assert(offsetof(GameSetupLayout, unknown_1b90) == 0x1b90);
static_assert(offsetof(GameSetupLayout, unknown_1b94) == 0x1b94);
static_assert(offsetof(GameSetupLayout, unknown_name) == 0x1b98);
static_assert(offsetof(GameSetupLayout, retain_culture) == 0x1c9c);
static_assert(offsetof(GameSetupLayout, eruption_period) == 0x1ca0);
static_assert(offsetof(GameSetupLayout, search_path) == 0x1ca4);
static_assert(offsetof(GameSetupLayout, mp_base_time) == 0x30f4);
static_assert(offsetof(GameSetupLayout, mp_city_time) == 0x30f8);
static_assert(offsetof(GameSetupLayout, mp_unit_time) == 0x30fc);
static_assert(sizeof(GameSetupLayout) == 0x3100);

struct GameSetup : View<GameSetup, GameSetupLayout> {
	using View::View;
	static constexpr uint32_t tag = fourcc("GAME");
	CIV3_FIELDS(use_default_rules, default_victory_conditions, playable_civs, civ_alliances, playable_civ_count,
	            rules, place_captured_units, auto_place_kings, auto_place_victory_locations, debug_mode,
	            use_time_limit, base_time_unit, start_month, start_week, start_year, minute_time_limit, turn_limit,
	            turns_per_timescale_part, time_units_per_turn, victory_point_limit, city_elimination_count,
	            one_city_culture_win_limit, all_cities_culture_win_limit, domination_terrain_percent,
	            domination_population_percent, wonder_vp, defeating_unit_vp, advancement_vp, city_conquest_vp,
	            victory_location_vp, capture_special_unit_vp, gold_for_capture, unknown_b0, search_folders,
	            alliance_names, alliance_wars, alliance_victory_type, respawn_flag_units, capture_any_flag,
	            map_visible, unknown_1a72, plague_name, permit_plagues, plague_earliest_start, plague_variation,
	            plague_duration, plague_strength, plague_grace_period, plague_max_occurrences, unknown_1b90,
	            unknown_1b94, unknown_name, retain_culture, eruption_period, search_path, mp_base_time,
	            mp_city_time, mp_unit_time)

	// The bit of `rules` that the loader sets for a scenario before 12.08
	// [what it enables: not known].
	static constexpr uint32_t added_in_12_08 = 0x40000;
};

namespace game_setup {

uint32_t set_playable_civ_count(rc::Cpu& c, GameSetup g, uint32_t count);
uint32_t destruct(rc::Cpu& c, GameSetup g);
uint32_t reset(rc::Cpu& c, GameSetup g);
int32_t read(rc::Cpu& c, GameSetup g, gaddr<CrtFile> file, uint32_t version_bits);

// The alliance of a playable civilization (a RACE record's index): its
// entry in civ_alliances, 0 for one that is not playable.
int32_t civ_alliance(rc::Cpu& c, GameSetup g, int32_t civ);

// Whether any playable civilization is in an alliance (an entry of
// civ_alliances not 0).
bool has_alliances(rc::Cpu& c, GameSetup g);

// Whether a civilization (a RACE record's index) may be played: one of the
// playable civilizations, or any where the list is empty.
bool is_playable(rc::Cpu& c, GameSetup g, int32_t civ);

// write(file): the record's length and fields (writer.h), as the reader
// reads the newer format. Returns fseek's result.
int32_t write(rc::Cpu& c, GameSetup g, gaddr<CrtFile> file);

} // namespace game_setup

// A culture level's name in the RULE record, 64 bytes each.
struct CultureLevelNameLayout {
	char text[64];
};
static_assert(sizeof(CultureLevelNameLayout) == 0x40);

struct CultureLevelName : View<CultureLevelName, CultureLevelNameLayout> {
	using View::View;
	CIV3_FIELDS(text)
};

// The RULE section's object, the scenario's at 0x3cdc: a class with a
// one-slot vtable, the scalar deleting destructor. Its fields are as in the
// file but for spaceship_part_count, which the reader reads before
// spaceship_parts, and culture_level_count, before culture_level_names.
// Reset clamps most counts and percentages to ranges, which the editor's
// setters use [guess]; the reader does not.
struct RulesLayout {
	vptr vtable;                   // 0x000
	uint32_t unread;                   // 0x004, of the record's length, the bytes not read
	char city_level_names[3][32];      // 0x008, town, city and metropolis
	gaddr<int32_t> spaceship_parts;    // 0x068, the parts needed of each kind: new int[spaceship_part_count]
	int32_t advanced_barbarian;        // 0x06c, a PRTO index, -1 from reset
	int32_t basic_barbarian;           // 0x070
	int32_t barbarian_sea_unit;        // 0x074
	int32_t cities_per_army;           // 0x078
	int32_t riot_chance;               // 0x07c, in 100: the riot's chance in a city in disorder (city_disorder.cpp)
	int32_t draft_turn_penalty;        // 0x080
	int32_t shield_cost_in_gold;       // 0x084
	int32_t fortress_defence_bonus;    // 0x088
	int32_t citizens_per_happy_face;   // 0x08c
	int32_t unknown_90;                // 0x090, nothing resets it
	int32_t unknown_94;                // 0x094, nothing resets it
	int32_t forest_shields;            // 0x098
	int32_t shield_value_in_gold;      // 0x09c
	int32_t citizen_value_in_shields;  // 0x0a0
	int32_t default_difficulty;        // 0x0a4, a DIFF index
	int32_t battle_created_unit;       // 0x0a8, a PRTO index
	int32_t build_army_unit;           // 0x0ac, a PRTO index
	int32_t building_defence_bonus;    // 0x0b0
	int32_t citizen_defence_bonus;     // 0x0b4
	int32_t default_money_resource;    // 0x0b8, a GOOD index or -1
	int32_t air_intercept_chance;      // 0x0bc
	int32_t stealth_intercept_chance;  // 0x0c0
	int32_t spaceship_part_count;      // 0x0c4, 0 to 100
	int32_t starting_treasury;         // 0x0c8
	int32_t unknown_cc;                // 0x0cc, nothing resets it
	int32_t food_per_citizen;          // 0x0d0
	int32_t river_defence_bonus;       // 0x0d4
	int32_t hurry_turn_penalty;        // 0x0d8, a rush's turns of unhappiness per citizen it takes
	int32_t scout_unit;                // 0x0dc, a PRTO index
	int32_t captured_unit;             // 0x0e0, a PRTO index
	int32_t road_movement_rate;        // 0x0e4
	int32_t start_unit_1;              // 0x0e8, a PRTO index
	int32_t start_unit_2;              // 0x0ec, a PRTO index
	int32_t love_king_min_population;  // 0x0f0
	int32_t city_level_defence_bonus[3]; // 0x0f4
	int32_t city_level_max_size[3];    // 0x100, the metropolis's 1000 in conquests.biq
	int32_t fortification_defence_bonus; // 0x10c
	gaddr<CultureLevelName> culture_level_names; // 0x110, new char[culture_level_count * 64]
	int32_t border_expansion_multiplier; // 0x114
	int32_t culture_level_count;       // 0x118
	int32_t border_factor;             // 0x11c
	int32_t future_tech_cost;          // 0x120
	int32_t golden_age_turns;          // 0x124
	int32_t max_research_turns;        // 0x128
	int32_t min_research_turns;        // 0x12c
	int32_t flag_unit;                 // 0x130, a PRTO index
	int32_t upgrade_cost;              // 0x134
};
static_assert(offsetof(RulesLayout, unread) == 0x004);
static_assert(offsetof(RulesLayout, city_level_names) == 0x008);
static_assert(offsetof(RulesLayout, spaceship_parts) == 0x068);
static_assert(offsetof(RulesLayout, advanced_barbarian) == 0x06c);
static_assert(offsetof(RulesLayout, basic_barbarian) == 0x070);
static_assert(offsetof(RulesLayout, barbarian_sea_unit) == 0x074);
static_assert(offsetof(RulesLayout, cities_per_army) == 0x078);
static_assert(offsetof(RulesLayout, riot_chance) == 0x07c);
static_assert(offsetof(RulesLayout, draft_turn_penalty) == 0x080);
static_assert(offsetof(RulesLayout, shield_cost_in_gold) == 0x084);
static_assert(offsetof(RulesLayout, fortress_defence_bonus) == 0x088);
static_assert(offsetof(RulesLayout, citizens_per_happy_face) == 0x08c);
static_assert(offsetof(RulesLayout, unknown_90) == 0x090);
static_assert(offsetof(RulesLayout, unknown_94) == 0x094);
static_assert(offsetof(RulesLayout, forest_shields) == 0x098);
static_assert(offsetof(RulesLayout, shield_value_in_gold) == 0x09c);
static_assert(offsetof(RulesLayout, citizen_value_in_shields) == 0x0a0);
static_assert(offsetof(RulesLayout, default_difficulty) == 0x0a4);
static_assert(offsetof(RulesLayout, battle_created_unit) == 0x0a8);
static_assert(offsetof(RulesLayout, build_army_unit) == 0x0ac);
static_assert(offsetof(RulesLayout, building_defence_bonus) == 0x0b0);
static_assert(offsetof(RulesLayout, citizen_defence_bonus) == 0x0b4);
static_assert(offsetof(RulesLayout, default_money_resource) == 0x0b8);
static_assert(offsetof(RulesLayout, air_intercept_chance) == 0x0bc);
static_assert(offsetof(RulesLayout, stealth_intercept_chance) == 0x0c0);
static_assert(offsetof(RulesLayout, spaceship_part_count) == 0x0c4);
static_assert(offsetof(RulesLayout, starting_treasury) == 0x0c8);
static_assert(offsetof(RulesLayout, unknown_cc) == 0x0cc);
static_assert(offsetof(RulesLayout, food_per_citizen) == 0x0d0);
static_assert(offsetof(RulesLayout, river_defence_bonus) == 0x0d4);
static_assert(offsetof(RulesLayout, hurry_turn_penalty) == 0x0d8);
static_assert(offsetof(RulesLayout, scout_unit) == 0x0dc);
static_assert(offsetof(RulesLayout, captured_unit) == 0x0e0);
static_assert(offsetof(RulesLayout, road_movement_rate) == 0x0e4);
static_assert(offsetof(RulesLayout, start_unit_1) == 0x0e8);
static_assert(offsetof(RulesLayout, start_unit_2) == 0x0ec);
static_assert(offsetof(RulesLayout, love_king_min_population) == 0x0f0);
static_assert(offsetof(RulesLayout, city_level_defence_bonus) == 0x0f4);
static_assert(offsetof(RulesLayout, city_level_max_size) == 0x100);
static_assert(offsetof(RulesLayout, fortification_defence_bonus) == 0x10c);
static_assert(offsetof(RulesLayout, culture_level_names) == 0x110);
static_assert(offsetof(RulesLayout, border_expansion_multiplier) == 0x114);
static_assert(offsetof(RulesLayout, culture_level_count) == 0x118);
static_assert(offsetof(RulesLayout, border_factor) == 0x11c);
static_assert(offsetof(RulesLayout, future_tech_cost) == 0x120);
static_assert(offsetof(RulesLayout, golden_age_turns) == 0x124);
static_assert(offsetof(RulesLayout, max_research_turns) == 0x128);
static_assert(offsetof(RulesLayout, min_research_turns) == 0x12c);
static_assert(offsetof(RulesLayout, flag_unit) == 0x130);
static_assert(offsetof(RulesLayout, upgrade_cost) == 0x134);
static_assert(sizeof(RulesLayout) == 0x138);

struct Rules : View<Rules, RulesLayout> {
	using View::View;
	static constexpr uint32_t tag = fourcc("RULE");
	CIV3_FIELDS(vtable, unread, city_level_names, spaceship_parts, advanced_barbarian, basic_barbarian,
	            barbarian_sea_unit, cities_per_army, riot_chance, draft_turn_penalty, shield_cost_in_gold,
	            fortress_defence_bonus, citizens_per_happy_face, unknown_90, unknown_94, forest_shields,
	            shield_value_in_gold, citizen_value_in_shields, default_difficulty, battle_created_unit,
	            build_army_unit, building_defence_bonus, citizen_defence_bonus, default_money_resource,
	            air_intercept_chance, stealth_intercept_chance, spaceship_part_count, starting_treasury, unknown_cc,
	            food_per_citizen, river_defence_bonus, hurry_turn_penalty, scout_unit, captured_unit, road_movement_rate,
	            start_unit_1, start_unit_2, love_king_min_population, city_level_defence_bonus, city_level_max_size,
	            fortification_defence_bonus, culture_level_names, border_expansion_multiplier, culture_level_count,
	            border_factor, future_tech_cost, golden_age_turns, max_research_turns, min_research_turns,
	            flag_unit, upgrade_cost)

	// The vtable's one slot (thiscall).
	enum Slot : uint32_t {
		scalar_deleting_destructor = 0x0, // (flags): bit 0 deletes the object
	};
	// The most spaceship parts the reader allocates for.
	static constexpr int32_t max_spaceship_part_count = 100;
};

namespace rules {

int32_t read(rc::Cpu& c, Rules r, gaddr<CrtFile> f);

// write(file): the record's length and fields (writer.h), as its reader
// reads them. Returns fseek's result.
int32_t write(rc::Cpu& c, Rules r, gaddr<CrtFile> file);
// The culture level of a total of culture points: the first level i whose
// border_expansion_multiplier << i is not below it, else the last
// (culture_level_count - 1, 0 for none).
int32_t culture_level(rc::Cpu& c, Rules r, int32_t points);

} // namespace rules

} // namespace civ3::biq

CIV3_NATIVE(thiscall, civ3::biq::game_setup::civ_alliance, biq_game_setup_civ_alliance);
CIV3_NATIVE(thiscall, civ3::biq::game_setup::has_alliances, game_setup_has_alliances);
CIV3_NATIVE(thiscall, civ3::biq::game_setup::is_playable, game_setup_is_playable);
CIV3_NATIVE(thiscall, civ3::biq::game_setup::write, biq_game_setup_write);
CIV3_NATIVE(thiscall, civ3::biq::rules::write, biq_rules_write);
CIV3_NATIVE(thiscall, civ3::biq::rules::culture_level, rules_culture_level);
CIV3_NATIVE(thiscall, civ3::biq::game_setup::set_playable_civ_count, biq_game_setup_set_playable_civ_count);
CIV3_NATIVE(thiscall, civ3::biq::game_setup::destruct, biq_game_setup_destruct);
CIV3_NATIVE(thiscall, civ3::biq::game_setup::reset, biq_game_setup_reset);
CIV3_NATIVE(thiscall, civ3::biq::game_setup::read, biq_game_setup_read);
CIV3_NATIVE(thiscall, civ3::biq::rules::read, biq_rules_read);
