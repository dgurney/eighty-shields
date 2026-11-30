#pragma once

#include "civ3/engine/dataio.h"
#include "civ3/game/game.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3 {

// One turn entry in the histograph list (vtable 0x0066d4fc).
struct HistoryTurn;
struct HistoryTurn {
	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
	// Slot 0, its scalar deleting destructor.
	virtual void delete_with(uint32_t flags);
	HistoryTurn* next;           // 0x04
	int32_t turn;                      // 0x08
	int32_t year;                      // 0x0c, 1 for year 0
	int32_t count;                     // 0x10
	int32_t* players;            // 0x14
	int32_t* power;              // 0x18
	int32_t* scores;             // 0x1c
	int32_t* cultures;           // 0x20
	int32_t* victory_points;     // 0x24, null unless victory points enabled (Game::flags & 0x26000)
	CIV3_FIELDS(vtable, next, turn, year, count, players, power, scores, cultures, victory_points)
};

// Histograph and top-5 cities record ("HIST", 0x00b38c60).
struct History : DataIO {
	static constexpr bool partial = true;

	// The DataIO base: 0x00, "HIST"
	const DataIO& io() const { return *this; }
	History();
	Vtable dataio_class() const override;
	DataIO* delete_this(uint32_t) override;
	uint32_t write(void*) override;
	uint32_t read(void*) override;
	uint32_t record_size() override;
	int32_t turn_count;                // 0x1c
	uint32_t players;                  // 0x20, bit per recorded player
	HistoryTurn* first;          // 0x24
	HistoryTurn* last;           // 0x28
	int32_t top_cities[5];             // 0x2c, top 5 city ids by culture, -1 for none
	CIV3_FIELDS(io, turn_count, players, first, last, top_cities)
};

namespace score {

int32_t turn_score(int32_t player, int32_t* happy, int32_t* content, int32_t* territory, int32_t* future_techs);
void update_averages(Game* game);
int32_t culture_to_win(Game* game);

} // namespace score

namespace history {

void record_turn(History* h);
void rank_cities(History* h);
void add_turn(History* h);
HistoryTurn* construct_turn(HistoryTurn* t, int32_t turn, int32_t year, int32_t count);
int32_t write(History* h, uint8_t* bytes);
int32_t read(History* h, const uint8_t* bytes);
int32_t record_size(History* h);

} // namespace history

} // namespace civ3
