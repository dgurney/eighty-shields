// The game's integer clamp, which its callers use for amounts (0 to 9999 most
// often), percentages and counts. Some ranges start below zero (-100 to 100,
// -10000 to 10000), so the compares are signed.

#include "civ3/game/clamp.h"
#include "civ3/guest/override.h"

// clamp_int(value, low, high). Where high is below low, low wins: the
// original tests that first.
int32_t civ3::clamp_int(rc::Cpu&, int32_t value, int32_t low, int32_t high) {
	if (high < low || value < low) return low;
	if (value > high) return high;
	return value;
}

CIV3_ADAPTER(clamp_int, civ3::clamp_int);
