// The game's integer clamp, which its callers use for amounts (0 to 9999 most
// often), percentages and counts. Some ranges start below zero (-100 to 100,
// -10000 to 10000), so the compares are signed.

#include "civ3/override.h"

// clamp_int(value, low, high). Where high is below low, low wins: the
// original tests that first. It leaves high in edx and, once it has read
// it, the value in ecx (override.h, civ3::push).
CIV3_CDECL(clamp_int) {
	const auto value = static_cast<int32_t>(A(0)), low = static_cast<int32_t>(A(1)),
	           high = static_cast<int32_t>(A(2));
	c.edx = A(2);
	if (high < low) return static_cast<uint32_t>(low);
	c.ecx = A(0);
	if (value < low) return static_cast<uint32_t>(low);
	if (value > high) return static_cast<uint32_t>(high);
	return static_cast<uint32_t>(value);
}
