// Linear congruential RNG used by gameplay, terrain art, and map generation.
#pragma once

#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3 {

struct RandomLayout {
	uint32_t state;                    // 0x0
};
static_assert(offsetof(RandomLayout, state) == 0x0);
static_assert(sizeof(RandomLayout) == 0x4);

struct Random : View<Random, RandomLayout> {
	using View::View;
	CIV3_FIELDS(state)
};

namespace random {

// Returns the next fraction in [0, 32767/32768].
double step(Random rng);
// Returns an integer in [0, (limit & 0xFFFF) - 1], or 0 when masked limit is 0.
int32_t draw(Random rng, uint32_t limit);

} // namespace random

} // namespace civ3
