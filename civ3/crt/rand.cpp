// The C runtime's random number generator (MSVC 6, multithreaded): a linear
// congruential generator with its state in the calling thread's data block
// (docs/re/rand.md).
//
// The state stays where the original keeps it, in guest memory: a thread's
// first call allocates the block, and other threads, the deterministic mode
// and the state hashes see it as they see the original's.

#include "civ3/override.h"

// The calling thread's data block (_tiddata), allocated by its first call.
CIV3_HAND_WRITTEN(_getptd);

namespace {

constexpr uint32_t holdrand = 0x14; // offset in the thread's data block

} // namespace

// Both leave in their frame what the original does, the return address of
// its call to _getptd (override.h, civ3::push), and in ecx the new state.

// srand returns nothing, but leaves the block in eax, as the original does.
CIV3_CDECL(srand) {
	const uint32_t seed = A(0);
	const uint32_t ptd = civ3::call(c, civ3__getptd, {}, civ3::entries::srand + 5);
	rc::wr32(c.mem, ptd + holdrand, seed);
	c.ecx = seed;
	return ptd;
}

CIV3_CDECL(rand) {
	const uint32_t ptd = civ3::call(c, civ3__getptd, {}, civ3::entries::rand + 5);
	const uint32_t state = rc::rd32(c.mem, ptd + holdrand) * 214013u + 2531011u;
	rc::wr32(c.mem, ptd + holdrand, state);
	c.ecx = state;
	return state >> 16 & 0x7FFF;
}
