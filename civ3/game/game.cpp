// The game object's queries (civ3/include/civ3/game/game.h).

#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/difficulty.h"
#include "civ3/game/game.h"
#include "civ3/override.h"

#include <climits>

namespace civ3::game {

// The original reads the array without checking the index.
int32_t wonder_city(rc::Cpu&, Game g, int32_t building) {
	return g.wonder_cities()[static_cast<uint32_t>(building)];
}

int32_t year_to_turn(rc::Cpu& c, int32_t year) {
	const biq::GameSetup setup(c, globals::game_setup);
	if (setup.base_time_unit() != 0) return -1;
	auto left = static_cast<int32_t>(static_cast<uint32_t>(year) - static_cast<uint32_t>(setup.start_year().get()));
	if (left < 0) return -1;
	uint32_t turns = 0;
	for (uint32_t k = 0; k < 7; ++k) {
		const int32_t part = setup.turns_per_timescale_part()[k], per_turn = setup.time_units_per_turn()[k];
		const auto years = static_cast<int32_t>(static_cast<uint32_t>(part) * static_cast<uint32_t>(per_turn));
		if (left < years) {
			if (per_turn == 0 || (left == INT32_MIN && per_turn == -1)) divide_error(c, "year_to_turn");
			return left / per_turn;
		}
		left = static_cast<int32_t>(static_cast<uint32_t>(left) - static_cast<uint32_t>(years));
		turns += static_cast<uint32_t>(part);
	}
	return static_cast<int32_t>(static_cast<uint32_t>(left) + turns);
}

void set_wonder_city(rc::Cpu&, Game g, int32_t building, int32_t city) {
	g.wonder_cities()[static_cast<uint32_t>(building)] = city;
}

void set_wonder_built(rc::Cpu&, Game g, int32_t building, uint8_t built) {
	g.wonders_built()[static_cast<uint32_t>(building)] = built;
}

// The original reads the record without checking the index.
int32_t ai_trade_margin(rc::Cpu& c, Game g) {
	return Ptr<biq::Difficulty>(c.mem, globals::scenario_difficulties)[static_cast<uint32_t>(g.difficulty().get())].ai_trade_rate();
}

Order compare_founding(const Date& a, const Date& b) {
	const auto year = [](const Date& date) { return date.year() ? date.year().get() : 1; };
	// The months and weeks are compared one up, wrapping as the original's do.
	const auto next = [](int32_t v) { return static_cast<int32_t>(static_cast<uint32_t>(v) + 1); };
	const bool same_year = year(a) == year(b);
	switch (a.unit()) {
	case Date::years:
		if (year(a) < year(b)) return Order::earlier;
		return same_year ? Order::same : Order::later;
	case Date::months:
		if (year(a) < year(b) || (same_year && next(a.month()) < next(b.month()))) return Order::earlier;
		return same_year && next(a.month()) == next(b.month()) ? Order::same : Order::later;
	case Date::weeks: return same_year ? Order::earlier : Order::later;
	default: return Order::later;
	}
}

} // namespace civ3::game

CIV3_ADAPTER(game_wonder_city, civ3::game::wonder_city);
CIV3_ADAPTER(game_set_wonder_city, civ3::game::set_wonder_city);
CIV3_ADAPTER(year_to_turn, civ3::game::year_to_turn);
CIV3_ADAPTER(game_set_wonder_built, civ3::game::set_wonder_built);
CIV3_ADAPTER(game_ai_trade_margin, civ3::game::ai_trade_margin);
