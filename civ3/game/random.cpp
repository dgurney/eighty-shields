// The game's own random number generator (docs/re/rand.md, "The game's own
// generator"), which draws for combat, barbarians, the AI's decisions,
// cities, units and disasters: a linear congruential generator like the C
// runtime's rand, with other constants, whose step puts 15 bits of the state
// on the x87 stack as a fraction from 0 to 1.
//
// Steam's three functions are compiled without optimisation and GOG's two with
// it (its compiler inlined the constructor): the frames and scratch registers
// they leave differ, and the step and the draw keep each release's
// (override.h, civ3::push): later code reads Steam's saved registers, and
// the draw's locals and the return address of its call of the step
// (tools/recomp/data/kept.json). GOG's keep nothing that is read.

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

double step(rc::Cpu& c, Random rng) {
	if constexpr (release_is_gog) {
		// `push ecx` makes the slot the bits are loaded from.
		const uint32_t bits = advance(rng);
		rc::wr32(c.mem, c.esp - 4, bits);
		c.eax = rng.state();
		c.ecx = bits;
		return fraction(bits);
	}
	const uint32_t frame = enter_frame(c, 0x4c);
	rc::wr32(c.mem, frame - 4, rng.addr);
	const uint32_t bits = advance(rng);
	// The bits as the int64 that `fild qword` loads.
	rc::wr32(c.mem, frame - 0xc, bits);
	rc::wr32(c.mem, frame - 8, 0);
	leave_frame(c);
	c.eax = c.edx = rng.addr;
	c.ecx = bits;
	return fraction(bits);
}

// 0 for a limit of 0 or a multiple of 0x10000. The product of the fraction
// and the limit has up to 31 significant bits, so it is rounded to the
// precision control as the original's `fmul` rounds it, and can carry a value
// just below an integer up to it; _ftol then truncates.
int32_t draw(rc::Cpu& c, Random rng, uint32_t limit) {
	limit &= 0xFFFF;
	if constexpr (release_is_gog) {
		rc::fpush(c, direct_at<step>(c, {0, entries::random_int + 0x5}, rng));
		// The original masks its argument in place for `fild dword`.
		rc::wr32(c.mem, c.esp + 4, limit);
		rc::farith(c, 0, limit, '*', false);
		return static_cast<int32_t>(direct_at<crt::_ftol>(c, {0, entries::random_int + 0x1d}));
	}
	const uint32_t frame = enter_frame(c, 0x50);
	rc::wr32(c.mem, frame - 4, rng.addr);
	rc::wr32(c.mem, frame - 8, limit);
	rc::wrf64(c.mem, frame - 0x10, limit);
	rc::fpush(c, direct_at<step>(c, {0, entries::random_int + 0x25}, rng));
	rc::farith(c, 0, limit, '*', false);
	const auto r = static_cast<int32_t>(direct_at<crt::_ftol>(c, {0, entries::random_int + 0x2d}));
	leave_frame(c);
	return r;
}

} // namespace civ3::random

CIV3_ADAPTER(random_init, civ3::random::init);
CIV3_ADAPTER(random_step, civ3::random::step);
CIV3_ADAPTER(random_int, civ3::random::draw);
