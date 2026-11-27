#pragma once

#include "civ3/engine/dataio.h"
#include "civ3/game/game.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3 {

// One turn entry in the histograph list (vtable 0x0066d4fc).
struct HistoryTurn;
struct HistoryTurnLayout {
	vptr vtable;                       // 0x00
	gaddr<HistoryTurn> next;           // 0x04
	int32_t turn;                      // 0x08
	int32_t year;                      // 0x0c, 1 for year 0
	int32_t count;                     // 0x10
	gaddr<int32_t> players;            // 0x14
	gaddr<int32_t> power;              // 0x18
	gaddr<int32_t> scores;             // 0x1c
	gaddr<int32_t> cultures;           // 0x20
	gaddr<int32_t> victory_points;     // 0x24, null unless victory points enabled (Game::flags & 0x26000)
};
struct HistoryTurn : View<HistoryTurn, HistoryTurnLayout> {
	using View::View;
	CIV3_FIELDS(vtable, next, turn, year, count, players, power, scores, cultures, victory_points)
	CIV3_VIRTUAL(delete_with, 0, void(uint32_t))
};

// Histograph and top-5 cities record ("HIST", 0x00b38c60).
struct HistoryLayout {
	static constexpr bool partial = true;

	embed<DataIO> io;                  // 0x00, "HIST"
	int32_t turn_count;                // 0x1c
	uint32_t players;                  // 0x20, bit per recorded player
	gaddr<HistoryTurn> first;          // 0x24
	gaddr<HistoryTurn> last;           // 0x28
	int32_t top_cities[5];             // 0x2c, top 5 city ids by culture, -1 for none
};
struct History : View<History, HistoryLayout> {
	using View::View;
	CIV3_FIELDS(io, turn_count, players, first, last, top_cities)
};

CIV3_GLOBAL(the_history, history, History);

namespace score {

int32_t turn_score(int32_t player, gaddr<int32_t> happy, gaddr<int32_t> content, gaddr<int32_t> territory, gaddr<int32_t> future_techs);
void update_averages(Game game);
int32_t culture_to_win(Game game);

} // namespace score

namespace history {

void record_turn(History h);
void rank_cities(History h);
void add_turn(History h);
HistoryTurn construct_turn(HistoryTurn t, int32_t turn, int32_t year, int32_t count);
int32_t write(History h, gaddr<uint8_t> bytes);
int32_t read(History h, gaddr<const uint8_t> bytes);
int32_t record_size(History h);

} // namespace history

} // namespace civ3
