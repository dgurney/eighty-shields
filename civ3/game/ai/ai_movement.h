#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"

#include <climits>

namespace civ3::units::ai_movement {

inline uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
inline int32_t quotient(int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(fn);
	return a / b;
}
inline uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }
inline int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
inline int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
inline int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
inline Player player_at(int32_t q) { return civ3::player(u32(q)); }
inline int32_t index_of(const Map map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(times(map.width() >> 1, y)) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
inline bool inside(const Map map, int32_t x, int32_t y) { return x >= 0 && x < map.width() && y >= 0 && y < map.height(); }
inline biq::UnitType type_of(int32_t t) { return civ3::the_scenario().unit_types()[u32(t)]; }
inline bool strategy(int32_t type, int32_t s) { return (type_of(type).ai_strategies() & bit(s)) != 0; }

inline int16_t landmass_of(const Tile& t) {
	return static_cast<int16_t>(t.get_landmass());
}

} // namespace civ3::units::ai_movement
