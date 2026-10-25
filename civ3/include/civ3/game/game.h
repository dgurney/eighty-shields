// The game object: the state of the game in progress that is not the map's,
// the players' or the units' and cities' (docs/re/saves.md, "The game
// object"). A static object, at the same offsets in both releases; its
// record, GAME, is the second of a saved game.
#pragma once

#include "civ3/engine/dataio.h"
#include "civ3/game/random.h"
#include "civ3/native.h"
#include "civ3/view.h"

namespace civ3 {

// A date of the game's calendar, a record of its own (DATE). Its fields are
// not declared yet but for the year.
struct DateLayout {
	embed<DataIO> io;                  // 0x00, "DATE": its record is 0x1c to 0x6f
	uint8_t pad0[0x5c - 0x1c];
	int32_t unit;                      // 0x5c, Date::Unit: what the date counts in [likely]
	int32_t month;                     // 0x60
	int32_t week;                      // 0x64
	int32_t year;                      // 0x68, -4000 for 4000 BC: the set-up's (0x005ee9b6), which a city's CTPG takes
	uint8_t pad1[0x70 - 0x6c];
};
static_assert(offsetof(DateLayout, unit) == 0x5c);
static_assert(offsetof(DateLayout, month) == 0x60);
static_assert(offsetof(DateLayout, week) == 0x64);
static_assert(offsetof(DateLayout, year) == 0x68);
static_assert(sizeof(DateLayout) == 0x70);

struct Date : View<Date, DateLayout> {
	using View::View;
	CIV3_FIELDS(io, unit, month, week, year)

	// The units of a date's time (GAME base_time_unit's [likely]): the
	// corruption's comparison of founding dates goes by them.
	enum Unit : int32_t { years = 0, months = 1, weeks = 2 };
};

// A game's player data of the GAME record (PLGI), with two dates.
struct PlayerInfoLayout {
	embed<DataIO> io;                  // 0x000, "PLGI": records of 0x1c to 0x1f and of 0x20 to 0x27
	int32_t unknown_1c;                // 0x01c
	int32_t unknown_20;                // 0x020, 0 from the constructor
	int32_t unknown_24;                // 0x024, 0 from the constructor
	embed<Date> date_1;                // 0x028
	embed<Date> date_2;                // 0x098
};
static_assert(offsetof(PlayerInfoLayout, unknown_1c) == 0x01c);
static_assert(offsetof(PlayerInfoLayout, date_1) == 0x028);
static_assert(offsetof(PlayerInfoLayout, date_2) == 0x098);
static_assert(sizeof(PlayerInfoLayout) == 0x108);

struct PlayerInfo : View<PlayerInfo, PlayerInfoLayout> {
	using View::View;
	CIV3_FIELDS(io, unknown_1c, unknown_20, unknown_24, date_1, date_2)
};

// Most likely 0x518 bytes: nothing reads or writes it past 0x514. The GAME
// record holds 0x1c to 0x36b, then the arrays from 0x4f0 on and the records
// and fields after its block (docs/re/saves.md). The names from 0x20 to
// 0x339 that no other source gives are C3X's (docs/research/community-re.md).
struct GameLayout {
	embed<DataIO> io;                  // 0x000, "GAME"
	int32_t save_nonce;                // 0x01c, rand() % 1024, set as each save starts
	uint32_t preferences;              // 0x020, from 0x00a75370 at a new game, as 0x2c is
	uint32_t flags;                    // 0x024, Game::keep_random_state; from 0x00a75374 at a new game
	uint32_t debug_bits;               // 0x028
	int32_t difficulty;                // 0x02c, a DIFF record [likely]
	int32_t unknown_030;               // 0x030
	int32_t unit_count;                // 0x034, UNIT records in a saved game
	int32_t city_count;                // 0x038, CITY
	int32_t colony_count;              // 0x03c, CLNY
	int32_t unknown_040[5];            // 0x040
	int32_t turn;                      // 0x054, from 0
	int32_t unknown_058;               // 0x058
	embed<Random> random;              // 0x05c, the game's random number generator
	int32_t unknown_060;               // 0x060
	uint32_t human_players;            // 0x064, a bit per player played by a person
	uint32_t player_bits;              // 0x068, a bit per player in the game
	uint8_t unknown_06c[0x140 - 0x06c]; // 0x06c
	int32_t continent_count;           // 0x140, of the array at 0x4f0 (as many as the CONT records)
	int32_t unknown_144;               // 0x144
	int32_t airbase_count;             // 0x148, AIBS
	int32_t victory_location_count;    // 0x14c, VLOC
	int32_t radar_tower_count;         // 0x150, RADT
	int32_t outpost_count;             // 0x154, OUTP
	int32_t unknown_158;               // 0x158, 0 from the constructor
	uint8_t is_pbem;                   // 0x15c, a play-by-email game
	uint8_t unknown_15d[0x264 - 0x15d]; // 0x15d
	int32_t unknown_264;               // 0x264, 0 from the constructor
	int32_t unknown_268;               // 0x268, 50000 from the constructor [guess: the victory point limit]
	int32_t turn_limit;                // 0x26c, 540 from the constructor
	uint32_t play_time;                // 0x270, in ms, added to as each save starts
	int32_t unknown_274;               // 0x274, -1 from the constructor
	uint8_t unknown_278[32];           // 0x278, per player
	int32_t unknown_298[32];           // 0x298, per player
	uint8_t unknown_318[32];           // 0x318, per player
	uint8_t unknown_338;               // 0x338
	uint8_t is_offline_mp;             // 0x339, an offline (hotseat) multiplayer game
	uint8_t unknown_33a[2];            // 0x33a, in the record, which nothing else writes
	int32_t record_version;            // 0x33c, of the GAME record: 5 as written
	int32_t unknown_340[11];           // 0x340, from 0x00a753fc at a new game [guess: the victory conditions]
	int32_t unknown_36c;               // 0x36c, a record of its own from record version 4
	embed<Date> date;                  // 0x370
	embed<PlayerInfo> player_info;     // 0x3e0, a record of its own from record version 3
	int32_t unknown_4e8;               // 0x4e8, 2 from the constructor; a record of its own from record version 5
	uint32_t ticks_at_save;            // 0x4ec, GetTickCount at the last load or save; not saved
	gaddr<int32_t> per_continent;      // 0x4f0, continent_count of them
	gaddr<int32_t> per_tech_1;         // 0x4f4, one per TECH record: a bit per player that knows the tech
	gaddr<int32_t> per_building_1;     // 0x4f8, one per BLDG record: the id of the city that has the wonder
	gaddr<uint8_t> per_building_2;     // 0x4fc, one per BLDG record
	gaddr<int32_t> per_building_3;     // 0x500, one per BLDG record
	gaddr<int32_t> per_building_4;     // 0x504, one per BLDG record
	gaddr<int32_t> per_unit_type_1;    // 0x508, one per PRTO record
	gaddr<int32_t> per_unit_type_2;    // 0x50c, one per PRTO record
	gaddr<int32_t> per_tech_2;         // 0x510, one per TECH record
	uint8_t unknown_514;               // 0x514, 1 from the constructor
	uint8_t pad0[0x518 - 0x515];
};
static_assert(offsetof(GameLayout, save_nonce) == 0x01c);
static_assert(offsetof(GameLayout, preferences) == 0x020);
static_assert(offsetof(GameLayout, flags) == 0x024);
static_assert(offsetof(GameLayout, debug_bits) == 0x028);
static_assert(offsetof(GameLayout, difficulty) == 0x02c);
static_assert(offsetof(GameLayout, unknown_030) == 0x030);
static_assert(offsetof(GameLayout, unit_count) == 0x034);
static_assert(offsetof(GameLayout, city_count) == 0x038);
static_assert(offsetof(GameLayout, colony_count) == 0x03c);
static_assert(offsetof(GameLayout, unknown_040) == 0x040);
static_assert(offsetof(GameLayout, turn) == 0x054);
static_assert(offsetof(GameLayout, unknown_058) == 0x058);
static_assert(offsetof(GameLayout, random) == 0x05c);
static_assert(offsetof(GameLayout, unknown_060) == 0x060);
static_assert(offsetof(GameLayout, human_players) == 0x064);
static_assert(offsetof(GameLayout, player_bits) == 0x068);
static_assert(offsetof(GameLayout, unknown_06c) == 0x06c);
static_assert(offsetof(GameLayout, continent_count) == 0x140);
static_assert(offsetof(GameLayout, unknown_144) == 0x144);
static_assert(offsetof(GameLayout, airbase_count) == 0x148);
static_assert(offsetof(GameLayout, victory_location_count) == 0x14c);
static_assert(offsetof(GameLayout, radar_tower_count) == 0x150);
static_assert(offsetof(GameLayout, outpost_count) == 0x154);
static_assert(offsetof(GameLayout, unknown_158) == 0x158);
static_assert(offsetof(GameLayout, is_pbem) == 0x15c);
static_assert(offsetof(GameLayout, unknown_15d) == 0x15d);
static_assert(offsetof(GameLayout, unknown_264) == 0x264);
static_assert(offsetof(GameLayout, unknown_268) == 0x268);
static_assert(offsetof(GameLayout, turn_limit) == 0x26c);
static_assert(offsetof(GameLayout, play_time) == 0x270);
static_assert(offsetof(GameLayout, unknown_274) == 0x274);
static_assert(offsetof(GameLayout, unknown_278) == 0x278);
static_assert(offsetof(GameLayout, unknown_298) == 0x298);
static_assert(offsetof(GameLayout, unknown_318) == 0x318);
static_assert(offsetof(GameLayout, unknown_338) == 0x338);
static_assert(offsetof(GameLayout, is_offline_mp) == 0x339);
static_assert(offsetof(GameLayout, unknown_33a) == 0x33a);
static_assert(offsetof(GameLayout, record_version) == 0x33c);
static_assert(offsetof(GameLayout, unknown_340) == 0x340);
static_assert(offsetof(GameLayout, unknown_36c) == 0x36c);
static_assert(offsetof(GameLayout, date) == 0x370);
static_assert(offsetof(GameLayout, player_info) == 0x3e0);
static_assert(offsetof(GameLayout, unknown_4e8) == 0x4e8);
static_assert(offsetof(GameLayout, ticks_at_save) == 0x4ec);
static_assert(offsetof(GameLayout, per_continent) == 0x4f0);
static_assert(offsetof(GameLayout, per_tech_1) == 0x4f4);
static_assert(offsetof(GameLayout, per_building_1) == 0x4f8);
static_assert(offsetof(GameLayout, per_building_2) == 0x4fc);
static_assert(offsetof(GameLayout, per_building_3) == 0x500);
static_assert(offsetof(GameLayout, per_building_4) == 0x504);
static_assert(offsetof(GameLayout, per_unit_type_1) == 0x508);
static_assert(offsetof(GameLayout, per_unit_type_2) == 0x50c);
static_assert(offsetof(GameLayout, per_tech_2) == 0x510);
static_assert(offsetof(GameLayout, unknown_514) == 0x514);
static_assert(sizeof(GameLayout) == 0x518);

struct Game : View<Game, GameLayout> {
	using View::View;
	CIV3_FIELDS(io, save_nonce, preferences, flags, debug_bits, difficulty, unknown_030, unit_count, city_count,
	            colony_count, unknown_040, turn, unknown_058, random, unknown_060, human_players, player_bits,
	            unknown_06c, continent_count, unknown_144, airbase_count, victory_location_count,
	            radar_tower_count, outpost_count, unknown_158, is_pbem, unknown_15d, unknown_264, unknown_268,
	            turn_limit, play_time, unknown_274, unknown_278, unknown_298, unknown_318, unknown_338,
	            is_offline_mp, unknown_33a, record_version, unknown_340, unknown_36c, date, player_info,
	            unknown_4e8, ticks_at_save, per_continent, per_tech_1, per_building_1, per_building_2,
	            per_building_3, per_building_4, per_unit_type_1, per_unit_type_2, per_tech_2, unknown_514)

	// flags: loading a saved game keeps its random state, where otherwise the
	// generator is seeded from timeGetTime.
	static constexpr uint32_t keep_random_state = 1u << 8;
	// preferences: the game autosaves at the start of the player's turn, and
	// removes the autosaves at a new game's start.
	static constexpr uint32_t autosaves = 1u << 1;
	// The GAME record's version that the game writes.
	static constexpr int32_t current_record_version = 5;
};

inline Game the_game(const rc::Cpu& c) { return {c, globals::game}; }

namespace game {

// The id of the city that has a wonder, by its BLDG record's index; the
// callers look it up in the city list.
int32_t wonder_city(rc::Cpu& c, Game g, int32_t building);

} // namespace game

} // namespace civ3

CIV3_NATIVE(thiscall, civ3::game::wonder_city, game_wonder_city);
