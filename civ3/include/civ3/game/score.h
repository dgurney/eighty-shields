#pragma once

#include "civ3/engine/dataio.h"
#include "civ3/game/game.h"
#include "civ3/by_value.h"
#include "civ3/classes.h"

namespace civ3 {

struct GameState;

// One turn entry in the histograph list (vtable 0x0066d4fc).
struct HistoryTurn;
struct HistoryTurn {
	// As the save's read makes it, its fields left as the heap has them.
	HistoryTurn() = default;
	// A turn's entry of the players in the game, `player_count` of them.
	HistoryTurn(GameState&, int32_t of_turn, int32_t of_year, int32_t player_count);
	// Its five arrays freed.
	virtual ~HistoryTurn();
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
	uint32_t write(GameState&, void*) override;
	uint32_t read(GameState&, void*) override;
	uint32_t record_size(GameState&) override;
	int32_t turn_count;                // 0x1c
	uint32_t players;                  // 0x20, bit per recorded player
	HistoryTurn* first;          // 0x24
	HistoryTurn* last;           // 0x28
	int32_t top_cities[5];             // 0x2c, top 5 city ids by culture, -1 for none
	CIV3_FIELDS(io, turn_count, players, first, last, top_cities)

	void clear();
	// Its turns cleared, then its DataIO's destructor.
	~History() override;

	void record_turn(GameState&);
	void rank_cities(GameState&);
	void add_turn(GameState&);
};

namespace score {

int32_t turn_score(GameState&, int32_t player, int32_t* happy, int32_t* content, int32_t* territory, int32_t* future_techs);

} // namespace score

} // namespace civ3
