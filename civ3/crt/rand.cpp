// The C runtime's random number generator (MSVC 6, multithreaded): a linear
// congruential generator with its state in the calling thread's data block.
//
// The sequence affects game setup (civ3/ui/front_end.cpp and player_setup.cpp),
// city upkeep (civ3/game/city_upkeep.cpp) and save_nonce (save_body.cpp).
// Host rand has a different sequence. While the CRT's startup and srand
// remain recompiled, they and this adapter share the original TLS state;
// the multiplication and extraction themselves need no original code.

#include "civ3/override.h"

// The calling thread's data block (_tiddata), allocated by its first call.
CIV3_RECOMPILED(_getptd);

namespace {

constexpr uint32_t holdrand = 0x14; // offset in the thread's data block

} // namespace

CIV3_CDECL(rand) {
	const uint32_t ptd = civ3::call(c, civ3__getptd);
	const uint32_t state = rc::rd32(c.mem, ptd + holdrand) * 214013u + 2531011u;
	rc::wr32(c.mem, ptd + holdrand, state);
	return state >> 16 & 0x7FFF;
}
