// The game's own random number generator (docs/re/rand.md, "The game's own
// generator"): a class whose state is one dword. The game's instance is
// Game::random; others live on the stack (terrain art, the map generator).
#pragma once

#include "civ3/native.h"
#include "civ3/view.h"

namespace civ3 {

struct RandomLayout {
	uint32_t state;                    // 0x0, 0 from the constructor
};
static_assert(offsetof(RandomLayout, state) == 0x0);
static_assert(sizeof(RandomLayout) == 0x4);

struct Random : View<Random, RandomLayout> {
	using View::View;
	CIV3_FIELDS(state)
};

// Its methods (civ3/game/random.cpp), native functions (civ3/native.h).
namespace random {

// The constructor; Steam's only, as GOG's compiler inlined it.
Random init(rc::Cpu& c, Random rng);
// Steps the state: the next fraction, from 0 to 32767 / 32768.
double step(rc::Cpu& c, Random rng);
// A number from 0 to limit - 1, of the limit's low word.
int32_t draw(rc::Cpu& c, Random rng, uint32_t limit);

} // namespace random

} // namespace civ3

CIV3_NATIVE(thiscall, civ3::random::init, random_init);
CIV3_NATIVE(thiscall, civ3::random::step, random_step);
CIV3_NATIVE(thiscall, civ3::random::draw, random_int);
