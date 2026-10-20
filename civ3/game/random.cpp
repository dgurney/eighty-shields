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

CIV3_HAND_WRITTEN(random_step);
CIV3_HAND_WRITTEN(_ftol);

// The constructor; Steam's only.
CIV3_THISCALL(random_init, 0) {
	const civ3::Random rng(c, c.ecx);
	rng.state() = 0;
	return rng.addr;
}

// The next fraction, from 0 to 32767 / 32768, in ST(0).
CIV3_THISCALL_ST0(random_step, 0) {
	const civ3::Random rng(c, c.ecx);
	if constexpr (civ3::release_is_gog) {
		// `push ecx` makes the slot the bits are loaded from.
		const uint32_t bits = advance(rng);
		rc::wr32(c.mem, c.esp - 4, bits);
		c.eax = rng.state();
		c.ecx = bits;
		return fraction(bits);
	}
	const uint32_t frame = civ3::enter_frame(c, 0x4c);
	rc::wr32(c.mem, frame - 4, rng.addr);
	const uint32_t bits = advance(rng);
	// The bits as the int64 that `fild qword` loads.
	rc::wr32(c.mem, frame - 0xc, bits);
	rc::wr32(c.mem, frame - 8, 0);
	civ3::leave_frame(c);
	c.eax = c.edx = rng.addr;
	c.ecx = bits;
	return fraction(bits);
}

// rand_int(limit): from 0 to limit - 1, of the limit's low word; 0 for a
// limit of 0 or a multiple of 0x10000. The product of the fraction and the
// limit has up to 31 significant bits, so it is rounded to the precision
// control as the original's `fmul` rounds it, and can carry a value just
// below an integer up to it; _ftol then truncates.
CIV3_THISCALL(random_int, 1) {
	const uint32_t limit = A(0) & 0xFFFF;
	if constexpr (civ3::release_is_gog) {
		civ3::call(c, civ3_random_step, {}, civ3::entries::random_int + 0x5);
		// The original masks its argument in place for `fild dword`.
		rc::wr32(c.mem, c.esp + 4, limit);
		rc::farith(c, 0, limit, '*', false);
		civ3::call(c, civ3__ftol, {}, civ3::entries::random_int + 0x1d);
		return c.eax;
	}
	const uint32_t frame = civ3::enter_frame(c, 0x50);
	rc::wr32(c.mem, frame - 4, c.ecx);
	rc::wr32(c.mem, frame - 8, limit);
	rc::wrf64(c.mem, frame - 0x10, limit);
	civ3::call(c, civ3_random_step, {}, civ3::entries::random_int + 0x25);
	rc::farith(c, 0, limit, '*', false);
	civ3::call(c, civ3__ftol, {}, civ3::entries::random_int + 0x2d);
	civ3::leave_frame(c);
	return c.eax;
}
