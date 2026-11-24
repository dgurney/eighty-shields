// The score and its history (civ3/game/score.cpp): a player's score of the
// turn and its parts, their averages over the turns with the victory
// locations' points, the culture a civilization
// needs to win, and the history of the turns' scores that the game keeps
// (the HIST record).
#pragma once

#include "civ3/engine/dataio.h"
#include "civ3/game/game.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3 {

// A turn of the history (`new 0x28`, vtable 0x0066d4fc), in a list
// through `next`: per player that the turn counts (an alliance's first
// player, its members summed into its entry where the victories go to
// alliances), its arrays of `count` dwords.
struct HistoryTurn;
struct HistoryTurnLayout {
	vptr vtable;                       // 0x00
	gaddr<HistoryTurn> next;           // 0x04, the next turn's, or 0
	int32_t turn;                      // 0x08, Game::turn
	int32_t year;                      // 0x0c, its date's year, 1 for 0
	int32_t count;                     // 0x10, of the arrays
	gaddr<int32_t> players;            // 0x14, each entry's player index
	gaddr<int32_t> power;              // 0x18, the players' power (Player::unknown_28, game_power_ranking's points), the histograph's Power page
	gaddr<int32_t> scores;             // 0x1c, the players' scores, truncated
	gaddr<int32_t> cultures;           // 0x20, the players' culture
	gaddr<int32_t> victory_points;     // 0x24, the players' victory points where Game::flags has 0x26000, else 0
};
static_assert(offsetof(HistoryTurnLayout, next) == 0x04);
static_assert(offsetof(HistoryTurnLayout, turn) == 0x08);
static_assert(offsetof(HistoryTurnLayout, year) == 0x0c);
static_assert(offsetof(HistoryTurnLayout, count) == 0x10);
static_assert(offsetof(HistoryTurnLayout, players) == 0x14);
static_assert(offsetof(HistoryTurnLayout, power) == 0x18);
static_assert(offsetof(HistoryTurnLayout, scores) == 0x1c);
static_assert(offsetof(HistoryTurnLayout, cultures) == 0x20);
static_assert(offsetof(HistoryTurnLayout, victory_points) == 0x24);
static_assert(sizeof(HistoryTurnLayout) == 0x28);

struct HistoryTurn : View<HistoryTurn, HistoryTurnLayout> {
	using View::View;
	CIV3_FIELDS(vtable, next, turn, year, count, players, power, scores, cultures, victory_points)
	CIV3_VIRTUAL(delete_with, 0, void(uint32_t))
};

// The history (0x00b38c60), the saved game's HIST
// record, which the end of the game's screens show [guess: the histograph
// and the Historical Ranking]: its turns, the players they have counted,
// and the five cities of the most culture of their owners.
struct HistoryLayout {
	static constexpr bool partial = true;

	embed<DataIO> io;                  // 0x00, "HIST"
	int32_t turn_count;                // 0x1c
	uint32_t players;                  // 0x20, a bit per player index that a turn has counted
	gaddr<HistoryTurn> first;          // 0x24
	gaddr<HistoryTurn> last;           // 0x28
	int32_t top_cities[5];             // 0x2c, city ids by culture, the most first, -1 for none
};
static_assert(offsetof(HistoryLayout, turn_count) == 0x1c);
static_assert(offsetof(HistoryLayout, players) == 0x20);
static_assert(offsetof(HistoryLayout, first) == 0x24);
static_assert(offsetof(HistoryLayout, last) == 0x28);
static_assert(offsetof(HistoryLayout, top_cities) == 0x2c);
static_assert(sizeof(HistoryLayout) == 0x40);

struct History : View<History, HistoryLayout> {
	using View::View;
	CIV3_FIELDS(io, turn_count, players, first, last, top_cities)
};

CIV3_GLOBAL(the_history, history, History);

namespace score {

// A player's score of the turn (stdcall; the callers' ecx, the game, is not
// read): (difficulty + 1) times the citizens of its cities (city+0x138)
// that are neither unhappy nor resisting, with the happy ones counted
// twice, plus the land tiles of its territory and its future techs. Each
// part that is asked for is stored: the happy citizens, the content and
// specialists, the territory and the future techs.
int32_t turn_score(rc::Cpu& c, int32_t player, gaddr<int32_t> happy, gaddr<int32_t> content,
                   gaddr<int32_t> territory, gaddr<int32_t> future_techs);
// Each player's averages of its score and its parts over the turns, up to
// Game::last_player; then, with Game::flags 0x2000, the victory locations'
// holders and their points (thiscall on the game).
void update_averages(rc::Cpu& c, Game game);
// The culture a civilization needs to win (thiscall on the game).
int32_t culture_to_win(rc::Cpu& c, Game game);

} // namespace score

namespace history {

// The turn's record: the most cultured cities, then the turn added (thiscall
// on the history).
void record_turn(rc::Cpu& c, History h);
void rank_cities(rc::Cpu& c, History h);
void add_turn(rc::Cpu& c, History h);
// A turn's constructor (thiscall): its arrays of `count`, filled from the
// players in the game; returns the turn.
HistoryTurn construct_turn(rc::Cpu& c, HistoryTurn t, int32_t turn, int32_t year, int32_t count);
// The HIST record (civ3/game/history_record.cpp), the history's DataIO
// slots (vtable 0x0066d500), which serialize_game_data calls directly:
// its write, its read (of the turns appended to the list, which the save's
// read has the history's clear empty first) and its size, each the
// record's bytes.
int32_t write(rc::Cpu& c, History h, gaddr<uint8_t> bytes);
int32_t read(rc::Cpu& c, History h, gaddr<const uint8_t> bytes);
int32_t record_size(rc::Cpu& c, History h);

} // namespace history

} // namespace civ3

CIV3_NATIVE(stdcall, civ3::score::turn_score, game_turn_score);
CIV3_NATIVE(thiscall, civ3::score::update_averages, game_update_score_averages);
CIV3_NATIVE(thiscall, civ3::score::culture_to_win, game_culture_to_win);
CIV3_NATIVE(thiscall, civ3::history::record_turn, history_record_turn);
CIV3_NATIVE(thiscall, civ3::history::rank_cities, history_rank_cities);
CIV3_NATIVE(thiscall, civ3::history::add_turn, history_add_turn);
CIV3_NATIVE(thiscall, civ3::history::construct_turn, history_construct_turn);
CIV3_NATIVE(thiscall, civ3::history::write, history_write);
CIV3_NATIVE(thiscall, civ3::history::read, history_read);
CIV3_NATIVE(thiscall, civ3::history::record_size, history_record_size);
