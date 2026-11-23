// The exe's float constants that more than one file of the game reads
// (civ3/guest/literal.h). A constant that one file reads is defined there.
#pragma once

#include "civ3/guest/override.h"

namespace civ3 {

// A quarter more: the science age's factor of science (city_queries.cpp,
// player_research.cpp).
CIV3_LITERAL(float_1_25, float, 1.25f);

} // namespace civ3
