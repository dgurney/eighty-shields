// The game object: the state of the game in progress that is not the map's,
// the players' or the units' and cities' (docs/re/saves.md, "The game
// object"). A static object, at the same offsets in both releases; its
// record, GAME, is the second of a saved game.
#pragma once

#include "civ3/engine/dataio.h"
#include "civ3/game/random.h"
#include "civ3/view.h"

namespace civ3 {

// A date of the game's calendar, a record of its own (DATE). Its fields are
// not declared yet but for the year.
struct DateLayout {
	embed<DataIO> io;                  // 0x00, "DATE": its record is 0x1c to 0x6f
	uint8_t pad0[0x68 - 0x1c];
	int32_t year;                      // 0x68, -4000 for 4000 BC: the set-up's (0x005ee9b6), which a city's CTPG takes
	uint8_t pad1[0x70 - 0x6c];
};
static_assert(offsetof(DateLayout, year) == 0x68);
static_assert(sizeof(DateLayout) == 0x70);

struct Date : View<Date, DateLayout> {
	using View::View;
	CIV3_FIELD(io) CIV3_FIELD(year)
};

// Most likely 0x518 bytes: nothing reads or writes it past 0x514. The GAME
// record holds 0x1c to 0x36b, then the arrays from 0x4f0 on and the records
// and fields after its block (docs/re/saves.md).
struct GameLayout {
	static constexpr bool partial = true;

	embed<DataIO> io;                  // 0x000, "GAME"
	int32_t save_nonce;                // 0x01c, rand() % 1024, set as each save starts
	uint8_t pad0[0x024 - 0x020];
	uint32_t flags;                    // 0x024, Game::keep_random_state
	uint8_t pad1[0x034 - 0x028];
	int32_t unit_count;                // 0x034, UNIT records in a saved game
	int32_t city_count;                // 0x038, CITY
	int32_t colony_count;              // 0x03c, CLNY
	uint8_t pad2[0x05c - 0x040];
	embed<Random> random;              // 0x05c, the game's random number generator
	uint8_t pad3[0x064 - 0x060];
	uint32_t human_players;            // 0x064, a bit per player played by a person
	uint8_t pad4[0x148 - 0x068];
	int32_t airbase_count;             // 0x148, AIBS
	int32_t victory_location_count;    // 0x14c, VLOC
	int32_t radar_tower_count;         // 0x150, RADT
	int32_t outpost_count;             // 0x154, OUTP
	uint8_t pad5[0x270 - 0x158];
	uint32_t play_time;                // 0x270, in ms, added to as each save starts
	uint8_t pad6[0x33c - 0x274];
	int32_t record_version;            // 0x33c, of the GAME record: 5 as written
	uint8_t pad7[0x370 - 0x340];
	embed<Date> date;                  // 0x370
	uint8_t pad8[0x4ec - 0x3e0];       // 0x3e0: a PLGI record, with two dates
	uint32_t ticks_at_save;            // 0x4ec, GetTickCount at the last load or save; not saved
};
static_assert(offsetof(GameLayout, save_nonce) == 0x01c);
static_assert(offsetof(GameLayout, flags) == 0x024);
static_assert(offsetof(GameLayout, unit_count) == 0x034);
static_assert(offsetof(GameLayout, city_count) == 0x038);
static_assert(offsetof(GameLayout, colony_count) == 0x03c);
static_assert(offsetof(GameLayout, random) == 0x05c);
static_assert(offsetof(GameLayout, human_players) == 0x064);
static_assert(offsetof(GameLayout, airbase_count) == 0x148);
static_assert(offsetof(GameLayout, victory_location_count) == 0x14c);
static_assert(offsetof(GameLayout, radar_tower_count) == 0x150);
static_assert(offsetof(GameLayout, outpost_count) == 0x154);
static_assert(offsetof(GameLayout, play_time) == 0x270);
static_assert(offsetof(GameLayout, record_version) == 0x33c);
static_assert(offsetof(GameLayout, date) == 0x370);
static_assert(offsetof(GameLayout, ticks_at_save) == 0x4ec);
static_assert(sizeof(GameLayout) <= 0x518);

struct Game : View<Game, GameLayout> {
	using View::View;
	CIV3_FIELD(io) CIV3_FIELD(save_nonce) CIV3_FIELD(flags) CIV3_FIELD(unit_count) CIV3_FIELD(city_count)
	CIV3_FIELD(colony_count) CIV3_FIELD(random) CIV3_FIELD(human_players) CIV3_FIELD(airbase_count)
	CIV3_FIELD(victory_location_count) CIV3_FIELD(radar_tower_count) CIV3_FIELD(outpost_count)
	CIV3_FIELD(play_time) CIV3_FIELD(record_version) CIV3_FIELD(date) CIV3_FIELD(ticks_at_save)

	// flags: loading a saved game keeps its random state, where otherwise the
	// generator is seeded from timeGetTime.
	static constexpr uint32_t keep_random_state = 1u << 8;
	// The GAME record's version that the game writes.
	static constexpr int32_t current_record_version = 5;
};

inline Game the_game(const rc::Cpu& c) { return {c, globals::game}; }

} // namespace civ3
