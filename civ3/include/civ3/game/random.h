// The game's own random number generator (docs/re/rand.md, "The game's own
// generator"): a class whose state is one dword. The game's instance is
// Game::random; others live on the stack (terrain art, the map generator).
#pragma once

#include "civ3/view.h"

namespace civ3 {

struct RandomLayout {
	uint32_t state;                    // 0x0, 0 from the constructor
};
static_assert(offsetof(RandomLayout, state) == 0x0);
static_assert(sizeof(RandomLayout) == 0x4);

struct Random : View<Random, RandomLayout> {
	using View::View;
	CIV3_FIELD(state)
};

} // namespace civ3
