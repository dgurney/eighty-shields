// The game object's queries (civ3/include/civ3/game/game.h), the same code in
// both releases.

#include "civ3/game/game.h"
#include "civ3/override.h"

namespace civ3::game {

// The original reads the array without checking the index.
int32_t wonder_city(rc::Cpu&, Game g, int32_t building) {
	return g.per_building_1()[static_cast<uint32_t>(building)];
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
