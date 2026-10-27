// The game's own random number generator (docs/re/rand.md, "The game's own
// generator"), which draws for combat, barbarians, the AI's decisions,
// cities, units and disasters: a linear congruential generator like the C
// runtime's rand, with other constants, whose step puts 15 bits of the state
// on the x87 stack as a fraction from 0 to 1.
//
// Steam's three functions are compiled without optimisation and GOG's two with
// it (its compiler inlined the constructor); they compute the same.

#include "civ3/crt/runtime.h"
#include "civ3/game/random.h"
#include "civ3/override.h"

namespace {

constexpr uint32_t multiplier = 0x41C64E6D, increment = 0x3039;

// Steps the state, and returns the 15 bits the step's fraction is made of.
uint32_t advance(const civ3::Random& rng) {
	rng.state() = rng.state() * multiplier + increment;
	return rng.state() >> 16 & 0x7FFF;
}

// The step's fraction of the bits: exact in every precision control, as are
// Steam's quotient (`fild qword`, `fdiv 32768.0`) and GOG's product (`fild
// dword`, `fmul 1 / 32768.0`).
double fraction(uint32_t bits) { return bits * 0x1p-15; }

} // namespace

namespace civ3::random {

Random init(rc::Cpu&, Random rng) {
	rng.state() = 0;
	return rng;
}

// Steam's leaves the bits in ecx, which a caller reads.
double step([[maybe_unused]] rc::Cpu& c, Random rng) {
	const uint32_t bits = advance(rng);
#ifdef CIV3_RELEASE_STEAM
	c.ecx = bits;
#endif
	return fraction(bits);
}

// 0 for a limit of 0 or a multiple of 0x10000. The product of the fraction
// and the limit has up to 31 significant bits, so it is rounded to the
// precision control as the original's `fmul` rounds it, and can carry a value
// just below an integer up to it; _ftol then truncates.
int32_t draw(rc::Cpu& c, Random rng, uint32_t limit) {
	limit &= 0xFFFF;
	rc::fpush(c, civ3::direct<step>(c, rng));
	rc::farith(c, 0, limit, '*', false);
	return static_cast<int32_t>(civ3::direct<crt::_ftol>(c));
}

} // namespace civ3::random

CIV3_ADAPTER(random_init, civ3::random::init);
CIV3_ADAPTER(random_step, civ3::random::step);
CIV3_ADAPTER(random_int, civ3::random::draw);
