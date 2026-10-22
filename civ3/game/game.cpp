// The game object's queries (civ3/include/civ3/game/game.h), the same code in
// both releases.

#include "civ3/game/game.h"
#include "civ3/override.h"

namespace civ3::game {

// The original reads the array without checking the index.
int32_t wonder_city(rc::Cpu&, Game g, int32_t building) {
	return g.per_building_1()[static_cast<uint32_t>(building)];
}

} // namespace civ3::game

CIV3_ADAPTER(game_wonder_city, civ3::game::wonder_city);
