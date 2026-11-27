// The game object: the state of the game in progress that is not the map's,
// the players' or the units' and cities'. A static object; its record, GAME,
// is the second of a saved game.
#pragma once

#include "civ3/engine/dataio.h"
#include "civ3/game/random.h"
#include "civ3/guest/override.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3 {

// A date of the game's calendar, a record of its own (DATE).
struct DateLayout {
	embed<DataIO> io;                  // 0x00, "DATE": its record is 0x1c to 0x6f
	// Its text, which its format (date_format) writes and reads as a string;
	// empty from its construction, whose bytes past the NUL are the heap's.
	char text[0x40];                   // 0x1c
	int32_t unit;                      // 0x5c, Date::Unit: what the date counts in [likely]
	int32_t month;                     // 0x60
	int32_t week;                      // 0x64
	int32_t year;                      // 0x68, -4000 for 4000 BC: the set-up's (0x005ee9b6), which a city's CTPG takes
	int32_t unknown_6c;                // 0x6c, 1 from the construction
};
// Original DateLayout.text = 0x1c.
// Original DateLayout.unit = 0x5c.
// Original DateLayout.month = 0x60.
// Original DateLayout.week = 0x64.
// Original DateLayout.year = 0x68.
// Original DateLayout.unknown_6c = 0x6c.
// Original DateLayout size = 0x70.
struct Date : View<Date, DateLayout> {
	using View::View;
	CIV3_FIELDS(io, text, unit, month, week, year, unknown_6c)
	CIV3_SAVE_FIELDS((text, 0x1c, 0x40), (unit, 0x5c, 0x4), (month, 0x60, 0x4), (week, 0x64, 0x4), (year, 0x68, 0x4),
	                 (unknown_6c, 0x6c, 0x4))

	// The units of a date's time (GAME base_time_unit's [likely]): the
	// corruption's comparison of founding dates goes by them.
	enum Unit : int32_t { years = 0, months = 1, weeks = 2 };

	// The vtable's (date_vtable) slot after DataIO's: the read of the
	// record of the GAME's record version 1 (0x005df7a0), which copies the
	// 0x50 bytes from 0x1c to 0x6b whatever the record's size.
	static constexpr uint32_t read_version_1 = 0x14;
	CIV3_VIRTUAL(read_old_record, read_version_1, uint32_t(gaddr<const void>))
};

// A date's record's block: all of its fields after the DataIO.
inline constexpr SavedRange<Date> date_block = CIV3_SAVED(Date, text, unknown_6c);

// The game's plague of the GAME record (PLGI, PLaGue Info [likely]), with
// two dates (civ3/game/world_turn.cpp).
struct PlagueLayout {
	embed<DataIO> io;                  // 0x000, "PLGI": records of 0x1c to 0x1f and of 0x20 to 0x27
	int32_t unknown_1c;                // 0x01c
	int32_t occurrences;               // 0x020, 0 from the constructor: the plagues that have ended
	int32_t unknown_24;                // 0x024, 0 from the constructor
	embed<Date> start;                 // 0x028, the date the plague came
	embed<Date> checked;               // 0x098, the date of the last turn that looked for it
};
// Original PlagueLayout.unknown_1c = 0x01c.
// Original PlagueLayout.occurrences = 0x020.
// Original PlagueLayout.start = 0x028.
// Original PlagueLayout.checked = 0x098.
// Original PlagueLayout size = 0x108.
struct Plague : View<Plague, PlagueLayout> {
	using View::View;
	CIV3_FIELDS(io, unknown_1c, occurrences, unknown_24, start, checked)
	CIV3_SAVE_FIELDS((unknown_1c, 0x1c, 0x4), (occurrences, 0x20, 0x4), (unknown_24, 0x24, 0x4))
};

// Most likely 0x518 bytes: nothing reads or writes it past 0x514. The GAME
// record holds 0x1c to 0x36b, then the arrays from 0x4f0 on and the records
// and fields after its block. The names from 0x20 to 0x339 that no other
// source gives are C3X's.
struct GameLayout {
	embed<DataIO> io;                  // 0x000, "GAME"
	int32_t save_nonce;                // 0x01c, rand() % 1024, set as each save starts
	uint32_t preferences;              // 0x020, the new-game setup's are or'ed into it as the setup is read
	uint32_t flags;                    // 0x024, Game::keep_random_state; the setup's rules at a new game
	uint32_t debug_bits;               // 0x028
	int32_t difficulty;                // 0x02c, a DIFF record [likely]; the setup's at a new game
	int32_t unknown_030;               // 0x030
	int32_t unit_count;                // 0x034, UNIT records in a saved game
	int32_t city_count;                // 0x038, CITY
	int32_t colony_count;              // 0x03c, CLNY
	int32_t nuclear_events;               // 0x040, the nuclear attacks and meltdowns, squared into the world's pollution
	int32_t warming_level;             // 0x044, 0 to 3 by the world's pollution against its tiles (world::climate)
	int32_t end_kind;                  // 0x048, the kind of the game's end, -1 before it (Game::EndKind)
	int32_t winner;                    // 0x04c, the player who won, whom the end compares with the screen player
	int32_t un_countdown;              // 0x050, the turns to the United Nations' next election: from 10 down to 0
	int32_t turn;                      // 0x054, from 0
	int32_t unknown_058;               // 0x058
	embed<Random> random;              // 0x05c, the game's random number generator
	int32_t unknown_060;               // 0x060
	uint32_t human_players;            // 0x064, a bit per player played by a person
	uint32_t player_bits;              // 0x068, a bit per player in the game
	uint32_t races;                    // 0x06c, a bit per RACE record of a player in the game
	uint8_t barbarian_tribes_in_use[0x0bc - 0x070]; // 0x070, each occupied camp's tribe is marked
	int32_t players_by_rank[32];       // 0x0bc, by power rank, 31 the strongest (game_power_ranking)
	uint8_t unknown_13c[0x140 - 0x13c]; // 0x13c
	int32_t continent_count;           // 0x140, of the array at 0x4f0 (as many as the CONT records)
	int32_t last_player;               // 0x144, the highest player index: its player bits counted less one at the start (game_start.cpp)
	int32_t airbase_count;             // 0x148, AIBS
	int32_t victory_location_count;    // 0x14c, VLOC
	int32_t radar_tower_count;         // 0x150, RADT
	int32_t outpost_count;             // 0x154, OUTP
	int32_t unknown_158;               // 0x158, 0 from the constructor
	uint8_t is_pbem;                   // 0x15c, a play-by-email game
	// The game's own password, which a player's password's prompt takes as
	// well as the player's own (player_change_password) [what: whose; its
	// length]; empty from the constructor.
	char password[0x264 - 0x15d];      // 0x15d
	uint32_t time_limit;               // 0x264, a network game's time limit (mp_object's clock, in ms), 0 for none; 0 from the constructor
	int32_t victory_point_limit;       // 0x268, 50000 from the constructor
	int32_t turn_limit;                // 0x26c, 540 from the constructor
	uint32_t play_time;                // 0x270, in ms, added to as each save starts
	int32_t un_owner;                  // 0x274, the player whose United Nations calls the last election; -1 from the constructor
	uint8_t un_voted[32];              // 0x278, per player: a person has cast its vote of the election in a hotseat game
	int32_t un_votes[32];              // 0x298, per player: a person's vote, the candidate's index or 0 to abstain
	uint8_t un_candidates[32];         // 0x318, per player: a candidate of the election
	uint8_t un_accepted;               // 0x338, the owner has called the election
	uint8_t is_offline_mp;             // 0x339, an offline (hotseat) multiplayer game
	uint8_t unknown_33a[2];            // 0x33a, in the record, which nothing else writes
	int32_t record_version;            // 0x33c, of the GAME record: 5 as written
	int32_t unknown_340[11];           // 0x340, the setup's victory conditions at a new game, in its order
	int32_t gold_for_capture;          // 0x36c, the setup's gold for capturing a flag unit; a record of its own from record version 4
	embed<Date> date;                  // 0x370
	embed<Plague> plague;              // 0x3e0, a record of its own from record version 3
	int32_t aggression;                // 0x4e8, the setup's at a new game (0x00581791); 2 from the constructor; a record of its own from record version 5
	uint32_t ticks_at_save;            // 0x4ec, GetTickCount at the last load or save; not saved
	gaddr<int32_t> per_continent;      // 0x4f0, continent_count of them
	gaddr<int32_t> per_tech_1;         // 0x4f4, one per TECH record: a bit per player that knows the tech
	gaddr<int32_t> wonder_cities;      // 0x4f8, one per BLDG record: the id of the city that has the wonder
	gaddr<uint8_t> wonders_built;      // 0x4fc, one per BLDG record: whether the wonder is built (game_set_wonder_built) [likely]
	// The kinds of builds of the governor's Production tab (a bit each, as
	// City::build_never and build_often have them) that each BLDG and PRTO
	// record is, and those its often counts for too (game::build_kinds);
	// and each TECH record's, which its units' and buildings' often kinds
	// add to.
	gaddr<int32_t> building_kinds;     // 0x500, one per BLDG record
	gaddr<int32_t> building_kinds_often; // 0x504, one per BLDG record
	gaddr<int32_t> unit_type_kinds;    // 0x508, one per PRTO record
	gaddr<int32_t> unit_type_kinds_often; // 0x50c, one per PRTO record
	gaddr<int32_t> tech_kinds;         // 0x510, one per TECH record
	uint8_t ai_patrol;                 // 0x514, 1 from the constructor; the AI patrols unless the ini has NoAIPatrol
	uint8_t pad0[0x518 - 0x515];
};
// Original GameLayout.save_nonce = 0x01c.
// Original GameLayout.preferences = 0x020.
// Original GameLayout.flags = 0x024.
// Original GameLayout.debug_bits = 0x028.
// Original GameLayout.difficulty = 0x02c.
// Original GameLayout.unknown_030 = 0x030.
// Original GameLayout.unit_count = 0x034.
// Original GameLayout.city_count = 0x038.
// Original GameLayout.colony_count = 0x03c.
// Original GameLayout.nuclear_events = 0x040.
// Original GameLayout.warming_level = 0x044.
// Original GameLayout.end_kind = 0x048.
// Original GameLayout.winner = 0x04c.
// Original GameLayout.un_countdown = 0x050.
// Original GameLayout.turn = 0x054.
// Original GameLayout.unknown_058 = 0x058.
// Original GameLayout.random = 0x05c.
// Original GameLayout.unknown_060 = 0x060.
// Original GameLayout.human_players = 0x064.
// Original GameLayout.player_bits = 0x068.
// Original GameLayout.races = 0x06c.
// Original GameLayout.barbarian_tribes_in_use = 0x070.
// Original GameLayout.players_by_rank = 0x0bc.
// Original GameLayout.unknown_13c = 0x13c.
// Original GameLayout.continent_count = 0x140.
// Original GameLayout.last_player = 0x144.
// Original GameLayout.airbase_count = 0x148.
// Original GameLayout.victory_location_count = 0x14c.
// Original GameLayout.radar_tower_count = 0x150.
// Original GameLayout.outpost_count = 0x154.
// Original GameLayout.unknown_158 = 0x158.
// Original GameLayout.is_pbem = 0x15c.
// Original GameLayout.password = 0x15d.
// Original GameLayout.time_limit = 0x264.
// Original GameLayout.victory_point_limit = 0x268.
// Original GameLayout.turn_limit = 0x26c.
// Original GameLayout.play_time = 0x270.
// Original GameLayout.un_owner = 0x274.
// Original GameLayout.un_voted = 0x278.
// Original GameLayout.un_votes = 0x298.
// Original GameLayout.un_candidates = 0x318.
// Original GameLayout.un_accepted = 0x338.
// Original GameLayout.is_offline_mp = 0x339.
// Original GameLayout.unknown_33a = 0x33a.
// Original GameLayout.record_version = 0x33c.
// Original GameLayout.unknown_340 = 0x340.
// Original GameLayout.gold_for_capture = 0x36c.
// Original GameLayout.date = 0x370.
// Original GameLayout.plague = 0x3e0.
// Original GameLayout.aggression = 0x4e8.
// Original GameLayout.ticks_at_save = 0x4ec.
// Original GameLayout.per_continent = 0x4f0.
// Original GameLayout.per_tech_1 = 0x4f4.
// Original GameLayout.wonder_cities = 0x4f8.
// Original GameLayout.wonders_built = 0x4fc.
// Original GameLayout.building_kinds = 0x500.
// Original GameLayout.building_kinds_often = 0x504.
// Original GameLayout.unit_type_kinds = 0x508.
// Original GameLayout.unit_type_kinds_often = 0x50c.
// Original GameLayout.tech_kinds = 0x510.
// Original GameLayout.ai_patrol = 0x514.
// Original GameLayout size = 0x518.
struct Game : View<Game, GameLayout> {
	using View::View;
	CIV3_FIELDS(io, save_nonce, preferences, flags, debug_bits, difficulty, unknown_030, unit_count, city_count,
	            colony_count, nuclear_events, warming_level, end_kind, winner, un_countdown, turn, unknown_058, random, unknown_060,
	            human_players, player_bits, races, barbarian_tribes_in_use, players_by_rank, unknown_13c, continent_count, last_player,
	            airbase_count, victory_location_count,
	            radar_tower_count, outpost_count, unknown_158, is_pbem, password, time_limit, victory_point_limit,
	            turn_limit, play_time, un_owner, un_voted, un_votes, un_candidates, un_accepted,
	            is_offline_mp, unknown_33a, record_version, unknown_340, gold_for_capture, date, plague,
	            aggression, ticks_at_save, per_continent, per_tech_1, wonder_cities, wonders_built,
	            building_kinds, building_kinds_often, unit_type_kinds, unit_type_kinds_often, tech_kinds, ai_patrol)
	CIV3_SAVE_FIELDS((save_nonce, 0x1c, 0x4), (preferences, 0x20, 0x4), (flags, 0x24, 0x4), (debug_bits, 0x28, 0x4),
	                 (difficulty, 0x2c, 0x4), (unknown_030, 0x30, 0x4), (unit_count, 0x34, 0x4), (city_count, 0x38, 0x4),
	                 (colony_count, 0x3c, 0x4), (nuclear_events, 0x40, 0x4), (warming_level, 0x44, 0x4), (end_kind, 0x48, 0x4),
	                 (winner, 0x4c, 0x4), (un_countdown, 0x50, 0x4), (turn, 0x54, 0x4), (unknown_058, 0x58, 0x4),
	                 (random, 0x5c, 0x4), (unknown_060, 0x60, 0x4), (human_players, 0x64, 0x4), (player_bits, 0x68, 0x4),
	                 (races, 0x6c, 0x4), (barbarian_tribes_in_use, 0x70, 0x4c), (players_by_rank, 0xbc, 0x80),
	                 (unknown_13c, 0x13c, 0x4), (continent_count, 0x140, 0x4), (last_player, 0x144, 0x4),
	                 (airbase_count, 0x148, 0x4), (victory_location_count, 0x14c, 0x4), (radar_tower_count, 0x150, 0x4),
	                 (outpost_count, 0x154, 0x4), (unknown_158, 0x158, 0x4), (is_pbem, 0x15c, 0x1), (password, 0x15d, 0x107),
	                 (time_limit, 0x264, 0x4), (victory_point_limit, 0x268, 0x4), (turn_limit, 0x26c, 0x4),
	                 (play_time, 0x270, 0x4), (un_owner, 0x274, 0x4), (un_voted, 0x278, 0x20), (un_votes, 0x298, 0x80),
	                 (un_candidates, 0x318, 0x20), (un_accepted, 0x338, 0x1), (is_offline_mp, 0x339, 0x1),
	                 (unknown_33a, 0x33a, 0x2), (record_version, 0x33c, 0x4), (unknown_340, 0x340, 0x2c))

	// flags: loading a saved game keeps its random state, where otherwise the
	// generator is seeded from timeGetTime.
	static constexpr uint32_t keep_random_state = 1u << 8;
	// flags: cities may go over to another player by their culture (the
	// culture flip) [community: the GAME section's rule
	// "Allow Cultural Conversions"].
	static constexpr uint32_t cultural_conversions = 1u << 15;
	// preferences: a person's turn waits for its end once no unit is left to
	// move, rather than ending once a unit has moved
	// (ui::main_screen_end_human_turn, 0x004dfd18) [community: "Always wait
	// at end of turn"].
	static constexpr uint32_t wait_at_turn_end = 1u << 0;
	// preferences: the game autosaves at the start of the player's turn, and
	// removes the autosaves at a new game's start.
	static constexpr uint32_t autosaves = 1u << 1;
	// preferences: "Always Build Previously Built Unit" (0x00436fe0).
	static constexpr uint32_t repeat_unit_production = 1u << 17;
	// preferences: a person's new city takes its capital's governor settings
	// (cities::set_default_governor) [likely].
	static constexpr uint32_t capital_governor = 1u << 20;
	// preferences: in a network game, no unit is selected once the current
	// one has no moves left, rather than the next (mp_run_game, 0x0046962b;
	// the bombard's handler, 0x00478250) [guess: the person's own choice].
	static constexpr uint32_t no_unit_cycle = 1u << 30;
	// preferences: the map shows the tiles' yields (tnt.pcx's pictures) and
	// marks landmark terrain [community: C3X's P_SHOW_YIELDS_ON_MAP].
	static constexpr uint32_t yields_shown = 1u << 12;
	// The GAME record's version that the game writes.
	static constexpr int32_t current_record_version = 5;
	// end_kind's kinds: a score is the turn limit's or a network game's time
	// limit's.
	enum EndKind : int32_t {
		end_none = -1,
		end_domination = 0,
		end_conquest = 1,
		end_culture = 2,
		end_diplomatic = 3,
		end_space_race = 4,
		end_score = 5,
		end_retirement = 6,
		end_wonders = 7,
		end_victory_points = 8,
	};
};

CIV3_GLOBAL(the_game, game, Game);
CIV3_GLOBAL_ALIAS(ai_patrol, game, the_game(::civ3::GlobalMemory{}).native().ai_patrol);

// The new-game setup: the choices of the setup's screens, which the game
// keeps in conquests.ini between games (civ3/game/prefs.cpp) and a new game
// starts from (0x0054e140 copies the rules, the difficulty, the limits and
// the victory conditions into the game object). A static object right after
// the game object, which the code reaches by its fields' addresses only;
// declared up to the last field the preferences read. The names after
// "Actual" are the map's settings as they were made, as WorldCharacteristics
// has them.
struct NewGameLayout {
	int32_t top_menu;                  // 0x000, "Top Menu"
	uint32_t preferences;              // 0x004, "Preferences": bits of Game::preferences
	int32_t difficulty;                // 0x008, "Difficulty"
	uint32_t rules;                    // 0x00c, "Rules": bits of Game::flags
	int32_t factions[31];              // 0x010, "Faction0" to "Faction30", each player's choice; -1 by default
	int32_t turn_limit;                // 0x08c, "Turn Limit"
	int32_t victory_point_limit;       // 0x090, "Victory Point Limit"
	int32_t cities_to_eliminate;       // 0x094, "num cities to eliminate"
	int32_t one_city_culture;          // 0x098, "one city culture to win"
	int32_t all_cities_culture;        // 0x09c, "all cities culture to win"
	int32_t domination_terrain;        // 0x0a0, "domination pct terrain", in percent
	int32_t domination_population;     // 0x0a4, "domination % pop", in percent
	int32_t points_wonders;            // 0x0a8, "building wonders": victory points
	int32_t points_kills;              // 0x0ac, "killing units"
	int32_t points_advances;           // 0x0b0, "researching advances"
	int32_t points_cities;             // 0x0b4, "capture cities"
	int32_t points_locations;          // 0x0b8, "holding vp locations"
	int32_t points_princess;           // 0x0bc, "capturing princess"
	int32_t gold_for_capture;          // 0x0c0, the game's (Game::gold_for_capture)
	int32_t aggression;                // 0x0c4, "Aggression"
	int32_t main_volume;               // 0x0c8, "Main Volume"
	int32_t sound_volume;              // 0x0cc, "Sound Volume"
	int32_t music_volume;              // 0x0d0, "Music Volume"
	uint32_t clean_map;                // 0x0d4, "CleanMap": bits
	uint32_t governor;                 // 0x0d8, "Governor": bits
	uint32_t governor_never;           // 0x0dc, "Gov Prod Never": bits
	uint32_t governor_often;           // 0x0e0, "Gov Prod Often": bits
	char leader_name[0x20];            // 0x0e4, "CustomLeaderName"
	char leader_title[0x18];           // 0x104, "CustomLeaderTitle"
	char formal_name[0x28];            // 0x11c, "CustomFormalName"
	char noun[0x28];                   // 0x144, "CustomNoun"
	char adjective[0x28];              // 0x16c, "CustomAdjective"
	int32_t gender;                    // 0x194, "CustomGender"
	int32_t unknown_198;               // 0x198
	int32_t aridity;                   // 0x19c, "WorldAridity"
	int32_t barbarian_activity;        // 0x1a0, "BarbarianActivity"
	int32_t landmass;                  // 0x1a4, "WorldLandmass"
	int32_t ocean_coverage;            // 0x1a8, "WorldOceanCoverage"
	int32_t temperature;               // 0x1ac, "WorldTemperature"
	int32_t age;                       // 0x1b0, "WorldAge"
	int32_t world_size;                // 0x1b4, "WorldSize"
	int32_t seed;                      // 0x1b8, "WorldSeed"
	char seed_name[10];                // 0x1bc, "WorldSeedName", without a NUL when it fills it
	uint8_t pad0[0x1c8 - 0x1c6];
	int32_t final_aridity;             // 0x1c8, "ActualWorldAridity"
	int32_t final_barbarian_activity;  // 0x1cc, "ActualBarbarianActivity"
	int32_t final_landmass;            // 0x1d0, "ActualWorldLandmass"
	int32_t final_ocean_coverage;      // 0x1d4, "ActualWorldOceanCoverage"
	int32_t final_temperature;         // 0x1d8, "ActualWorldTemperature"
	int32_t final_age;                 // 0x1dc, "ActualWorldAge"
	int32_t final_world_size;          // 0x1e0, "ActualWorldSize"
	int32_t final_civs[31];            // 0x1e4, "ActualCiv0" to "ActualCiv30"; -1 by default
	int32_t seafaring;                 // 0x260, "Seafaring"

	static constexpr bool partial = true;
};
static_assert(offsetof(NewGameLayout, preferences) == 0x004);
static_assert(offsetof(NewGameLayout, difficulty) == 0x008);
static_assert(offsetof(NewGameLayout, rules) == 0x00c);
static_assert(offsetof(NewGameLayout, factions) == 0x010);
static_assert(offsetof(NewGameLayout, turn_limit) == 0x08c);
static_assert(offsetof(NewGameLayout, victory_point_limit) == 0x090);
static_assert(offsetof(NewGameLayout, cities_to_eliminate) == 0x094);
static_assert(offsetof(NewGameLayout, one_city_culture) == 0x098);
static_assert(offsetof(NewGameLayout, all_cities_culture) == 0x09c);
static_assert(offsetof(NewGameLayout, domination_terrain) == 0x0a0);
static_assert(offsetof(NewGameLayout, domination_population) == 0x0a4);
static_assert(offsetof(NewGameLayout, points_wonders) == 0x0a8);
static_assert(offsetof(NewGameLayout, points_kills) == 0x0ac);
static_assert(offsetof(NewGameLayout, points_advances) == 0x0b0);
static_assert(offsetof(NewGameLayout, points_cities) == 0x0b4);
static_assert(offsetof(NewGameLayout, points_locations) == 0x0b8);
static_assert(offsetof(NewGameLayout, points_princess) == 0x0bc);
static_assert(offsetof(NewGameLayout, gold_for_capture) == 0x0c0);
static_assert(offsetof(NewGameLayout, aggression) == 0x0c4);
static_assert(offsetof(NewGameLayout, main_volume) == 0x0c8);
static_assert(offsetof(NewGameLayout, sound_volume) == 0x0cc);
static_assert(offsetof(NewGameLayout, music_volume) == 0x0d0);
static_assert(offsetof(NewGameLayout, clean_map) == 0x0d4);
static_assert(offsetof(NewGameLayout, governor) == 0x0d8);
static_assert(offsetof(NewGameLayout, governor_never) == 0x0dc);
static_assert(offsetof(NewGameLayout, governor_often) == 0x0e0);
static_assert(offsetof(NewGameLayout, leader_name) == 0x0e4);
static_assert(offsetof(NewGameLayout, leader_title) == 0x104);
static_assert(offsetof(NewGameLayout, formal_name) == 0x11c);
static_assert(offsetof(NewGameLayout, noun) == 0x144);
static_assert(offsetof(NewGameLayout, adjective) == 0x16c);
static_assert(offsetof(NewGameLayout, gender) == 0x194);
static_assert(offsetof(NewGameLayout, unknown_198) == 0x198);
static_assert(offsetof(NewGameLayout, aridity) == 0x19c);
static_assert(offsetof(NewGameLayout, barbarian_activity) == 0x1a0);
static_assert(offsetof(NewGameLayout, landmass) == 0x1a4);
static_assert(offsetof(NewGameLayout, ocean_coverage) == 0x1a8);
static_assert(offsetof(NewGameLayout, temperature) == 0x1ac);
static_assert(offsetof(NewGameLayout, age) == 0x1b0);
static_assert(offsetof(NewGameLayout, world_size) == 0x1b4);
static_assert(offsetof(NewGameLayout, seed) == 0x1b8);
static_assert(offsetof(NewGameLayout, seed_name) == 0x1bc);
static_assert(offsetof(NewGameLayout, final_aridity) == 0x1c8);
static_assert(offsetof(NewGameLayout, final_barbarian_activity) == 0x1cc);
static_assert(offsetof(NewGameLayout, final_landmass) == 0x1d0);
static_assert(offsetof(NewGameLayout, final_ocean_coverage) == 0x1d4);
static_assert(offsetof(NewGameLayout, final_temperature) == 0x1d8);
static_assert(offsetof(NewGameLayout, final_age) == 0x1dc);
static_assert(offsetof(NewGameLayout, final_world_size) == 0x1e0);
static_assert(offsetof(NewGameLayout, final_civs) == 0x1e4);
static_assert(offsetof(NewGameLayout, seafaring) == 0x260);
static_assert(sizeof(NewGameLayout) == 0x264);

struct NewGame : View<NewGame, NewGameLayout> {
	using View::View;
	CIV3_FIELDS(top_menu, preferences, difficulty, rules, factions, turn_limit, victory_point_limit,
	            cities_to_eliminate, one_city_culture, all_cities_culture, domination_terrain,
	            domination_population, points_wonders, points_kills, points_advances, points_cities,
	            points_locations, points_princess, gold_for_capture, aggression, main_volume, sound_volume,
	            music_volume, clean_map, governor, governor_never, governor_often, leader_name, leader_title,
	            formal_name, noun, adjective, gender, unknown_198, aridity, barbarian_activity, landmass,
	            ocean_coverage, temperature, age, world_size, seed, seed_name, final_aridity,
	            final_barbarian_activity, final_landmass, final_ocean_coverage, final_temperature, final_age,
	            final_world_size, final_civs, seafaring)
};

CIV3_GLOBAL(the_new_game, new_game, NewGame);
CIV3_GLOBAL_ALIAS(clean_map, new_game, the_new_game(::civ3::GlobalMemory{}).native().clean_map);
CIV3_GLOBAL_ALIAS(main_volume, new_game, the_new_game(::civ3::GlobalMemory{}).native().main_volume);
CIV3_GLOBAL_ALIAS(music_volume, new_game, the_new_game(::civ3::GlobalMemory{}).native().music_volume);
CIV3_GLOBAL_ALIAS(sound_volume, new_game, the_new_game(::civ3::GlobalMemory{}).native().sound_volume);

namespace game {

// The id of the city that has a wonder, by its BLDG record's index; the
// callers look it up in the city list.
int32_t wonder_city(rc::Cpu& c, Game g, int32_t building);
// The turn of a year, of a game of years: -1 for one before the start or a
// game of months or weeks; within a part of the time scale its years over
// that part's per turn, without the turns of the parts before, as the
// original has it (cdecl).
int32_t year_to_turn(rc::Cpu& c, int32_t year);
// Their setters: the city's id, and the byte of whether it is built.
void set_wonder_city(rc::Cpu& c, Game g, int32_t building, int32_t city);
void set_wonder_built(rc::Cpu& c, Game g, int32_t building, uint8_t built);
// Whether a wonder is built, by its BLDG record's index (the original reads
// the byte without checking the index).
uint8_t wonder_built(rc::Cpu& c, Game g, int32_t building);
// The kinds of game set-up (thiscall on the game, which it does not read):
// bit 0 a map of more than eight civilizations, bit 1 a scenario's rules of
// its own (not the default rules that it loaded).
bool has_setup_kind(rc::Cpu& c, Game unread, uint8_t kinds);

// Whether the debug bits hold all of `bits`; in a network game the cheats'
// bits 4 and 8 are cleared first (0x00427310).
bool has_debug_bit(rc::Cpu& c, Game self, uint32_t bits);
// The game's preferences for a unit of a class: without the battles'
// animations and the like for an air unit (class 2) in a network game.
uint32_t preferences_for(rc::Cpu& c, Game g, int32_t unit_class);
// The AI players' negotiations of a turn (thiscall on the game, which it
// does not read): each AI player in the game, from one that the turn moves
// on, negotiates with all.
void ai_diplomacy(rc::Cpu& c, Game unread);
// The AI's trade rate of the game's difficulty.
int32_t ai_trade_margin(rc::Cpu& c, Game g);

// The GAME record (civ3/game/game_record.cpp): the game's DataIO slots
// (vtable 0x0066cb04), its write, read and size, which return the record's
// bytes; and the allocations of its arrays that the read makes after
// freeing them, of `count` continents (which it sets) and of the TECH and
// BLDG records' counts, unfilled.
int32_t write(rc::Cpu& c, Game g, gaddr<uint8_t> bytes);
int32_t read(rc::Cpu& c, Game g, gaddr<const uint8_t> bytes);
int32_t record_size(rc::Cpu& c, Game g);
void allocate_continents(rc::Cpu& c, Game g, int32_t count);
void allocate_tech_array(rc::Cpu& c, Game g);
void allocate_wonder_arrays(rc::Cpu& c, Game g);
// The arrays freed and made anew for the scenario's counts: by tech, the
// wonders' (as none), the kinds of builds' (with their kinds filled), and
// the allocation and the free of those.
void reset_tech_array(rc::Cpu& c, Game g);
void reset_wonder_arrays(rc::Cpu& c, Game g);
void reset_building_arrays(rc::Cpu& c, Game g);
void allocate_kind_arrays(rc::Cpu& c, Game g);
void free_kind_arrays(rc::Cpu& c, Game g);
// The kinds of builds that a BLDG, a PRTO or a TECH record is
// (civ3/game/build_kinds.cpp), those its often counts for with `often`.
int32_t building_kinds(rc::Cpu& c, Game g, int32_t building, bool often);
int32_t unit_type_kinds(rc::Cpu& c, Game g, int32_t type, bool often);
int32_t tech_kinds(rc::Cpu& c, Game g, int32_t tech);

// How a city's founding date compares with another's, as the original's
// comparisons of them go (corruption's distance to the capital, the claims of
// territory): by a's unit, then the year (0 counting as 1), month or week as
// that unit has them. For weeks the original tests the years for equality
// where it means less, so a date of the same year is earlier there, and any
// unit but the three is later.
enum class Order { earlier, same, later };
Order compare_founding(const Date& a, const Date& b);

} // namespace game

// A turn's date: its year, and its month or week, by the GAME section's
// time scale (civ3/game/turn_loop.cpp).
namespace date {
void set_turn(rc::Cpu& c, Date d, int32_t turn);
// A date reset to the time scale's start (its year in eax), and the time
// units `turn` turns come to (civ3/game/dates.cpp).
uint32_t construct(rc::Cpu& c, Date d);
int32_t units_at_turn(rc::Cpu& c, Date unread, uint32_t turn);
// The date at `turn` of a scale of weeks: its week and year; the week from 1.
uint32_t set_turn_weeks(rc::Cpu& c, Date d, uint32_t turn);
} // namespace date

// The history book's years since its last showing (thiscall on the book,
// civ3/game/turn_loop.cpp).
namespace history {
int32_t years_since(rc::Cpu& c, gaddr<void> book);
} // namespace history

// The world's turn (civ3/game/world_turn.cpp), cdecl: the plague, the
// resources that run out every fifth turn, and the volcanoes and global
// warming.
namespace world {
void plague(rc::Cpu& c);
void resource_upkeep(rc::Cpu& c);
void climate(rc::Cpu& c);
// Lava over (x, y), as an eruption sends it (civ3/game/world_turn.cpp).
void volcano_lava(rc::Cpu& c, int32_t x, int32_t y);
// The turn loop's (civ3/game/turn_loop.cpp): the turn between the players'
// (perform_interturn), and the two most cultured cities marked.
void interturn(rc::Cpu& c);
void mark_culture_leaders(rc::Cpu& c);
// The players' power ranking [guess: its use] (thiscall on the game).
void power_ranking(rc::Cpu& c, Game game);
// The people's turns (hotseat and play by email's too), and the game's loop
// of starts and turns (`mode` 0 a new game, else a loaded one's, 0x521 for
// none [guess]).
void people_turns(rc::Cpu& c);
void game_loop(rc::Cpu& c, int32_t mode);
} // namespace world

} // namespace civ3

CIV3_NATIVE(thiscall, civ3::game::wonder_city, game_wonder_city);
CIV3_NATIVE(thiscall, civ3::game::set_wonder_city, game_set_wonder_city);
CIV3_NATIVE(cdecl, civ3::game::year_to_turn, year_to_turn);
CIV3_NATIVE(thiscall, civ3::game::set_wonder_built, game_set_wonder_built);
CIV3_NATIVE(thiscall, civ3::game::ai_trade_margin, game_ai_trade_margin);
CIV3_NATIVE(thiscall, civ3::game::write, game_write);
CIV3_NATIVE(thiscall, civ3::game::read, game_read);
CIV3_NATIVE(thiscall, civ3::game::record_size, game_record_size);
CIV3_NATIVE(thiscall, civ3::game::allocate_continents, game_allocate_continents);
CIV3_NATIVE(thiscall, civ3::game::allocate_tech_array, game_allocate_tech_array);
CIV3_NATIVE(thiscall, civ3::game::allocate_wonder_arrays, game_allocate_wonder_arrays);
CIV3_NATIVE(thiscall, civ3::game::reset_tech_array, game_reset_tech_array);
CIV3_NATIVE(thiscall, civ3::game::reset_wonder_arrays, game_reset_wonder_arrays);
CIV3_NATIVE(thiscall, civ3::game::reset_building_arrays, game_reset_building_arrays);
CIV3_NATIVE(thiscall, civ3::game::allocate_kind_arrays, game_allocate_kind_arrays);
CIV3_NATIVE(thiscall, civ3::game::free_kind_arrays, game_free_kind_arrays);
CIV3_NATIVE(thiscall, civ3::game::building_kinds, game_building_kinds);
CIV3_NATIVE(thiscall, civ3::game::unit_type_kinds, game_unit_type_kinds);
CIV3_NATIVE(thiscall, civ3::game::tech_kinds, game_tech_kinds);
CIV3_NATIVE(thiscall, civ3::game::wonder_built, game_wonder_built);
CIV3_NATIVE(thiscall, civ3::game::has_setup_kind, game_has_setup_kind);
CIV3_NATIVE(thiscall, civ3::game::has_debug_bit, game_has_debug_bit);
CIV3_NATIVE(thiscall, civ3::game::preferences_for, game_preferences_for);
CIV3_NATIVE(thiscall, civ3::game::ai_diplomacy, game_ai_diplomacy);
CIV3_NATIVE(cdecl, civ3::world::plague, world_plague);
CIV3_NATIVE(cdecl, civ3::world::resource_upkeep, world_resource_upkeep);
CIV3_NATIVE(cdecl, civ3::world::climate, world_climate);
CIV3_NATIVE(cdecl, civ3::world::volcano_lava, volcano_lava);
CIV3_NATIVE(cdecl, civ3::world::interturn, perform_interturn);
CIV3_NATIVE(cdecl, civ3::world::mark_culture_leaders, world_mark_culture_leaders);
CIV3_NATIVE(thiscall, civ3::world::power_ranking, game_power_ranking);
CIV3_NATIVE(thiscall, civ3::date::set_turn, date_set_turn);
CIV3_NATIVE(thiscall, civ3::date::construct, date_construct);
CIV3_NATIVE(thiscall, civ3::date::units_at_turn, date_units_at_turn);
CIV3_NATIVE(thiscall, civ3::date::set_turn_weeks, date_set_turn_weeks);
CIV3_NATIVE(thiscall, civ3::history::years_since, history_years_since);
CIV3_NATIVE(cdecl, civ3::world::people_turns, game_people_turns);
CIV3_NATIVE(cdecl, civ3::world::game_loop, game_loop);
