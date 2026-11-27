// MSVC 6 thread-local LCG (rand 0x0064a20e, srand 0x0064a201), seeded with 1.

#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"

namespace {

thread_local uint32_t holdrand = 1;

} // namespace

uint32_t civ3::crt::rand_state() { return holdrand; }

void civ3::crt::srand(uint32_t seed) { holdrand = seed; }

uint32_t civ3::crt::rand() {
	holdrand = holdrand * 214013u + 2531011u;
	return holdrand >> 16 & 0x7FFF;
}

