#pragma once

#include "civ3/game/city.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/guest/native.h"

namespace civ3 {

namespace territory {

// Temporary feature bit marking tiles unclaimed during border recomputation.
inline constexpr uint32_t unclaimed = 1u << 18;

} // namespace territory

} // namespace civ3
