// The game's own random number generator, which draws for combat, barbarians,
// the AI's decisions, cities, units and disasters: a linear congruential
// generator like the C runtime's rand, with other constants, whose step puts
// 15 bits of the state on the x87 stack as a fraction from 0 to 1. The
// compiler inlined the constructor, which zeroes the state.

#include "civ3/crt/runtime.h"
#include "civ3/game/random.h"
#include "civ3/guest/override.h"

namespace {

constexpr uint32_t multiplier = 0x41C64E6D, increment = 0x3039;

// Steps the state, and returns the 15 bits the step's fraction is made of.
uint32_t advance(const civ3::Random& rng) {
	rng.state() = rng.state() * multiplier + increment;
	return rng.state() >> 16 & 0x7FFF;
}

// The step's fraction of the bits: exact in every precision control, as is
// the original's product (`fild dword`, `fmul 1 / 32768.0`).
double fraction(uint32_t bits) { return bits * 0x1p-15; }

} // namespace

namespace civ3::random {

double step(rc::Cpu&, Random rng) { return fraction(advance(rng)); }

// 0 for a limit of 0 or a multiple of 0x10000.
int32_t draw(rc::Cpu& c, Random rng, uint32_t limit) {
	limit &= 0xFFFF;
	return civ3::ftol(civ3::direct<step>(c, rng) * static_cast<double>(limit));
}

} // namespace civ3::random

CIV3_ADAPTER(random_step, civ3::random::step);
CIV3_ADAPTER(random_int, civ3::random::draw);
