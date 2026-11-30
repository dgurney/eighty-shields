#pragma once

#include "civ3/game/city.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/guest/native.h"

namespace civ3 {

namespace territory {

// Temporary feature bit marking tiles unclaimed during border recomputation.
inline constexpr uint32_t unclaimed = 1u << 18;

City* stronger_claim(Map* map, City* a, City* b);
int32_t claimant_at(Map* map, int32_t x, int32_t y);
// Owner assigned by border hole-filling; index > 0 previews a settler's borders.
int32_t hole_owner(Map* map, int32_t x, int32_t y, int32_t index, int32_t owner);
void give_tile(Map* map, int32_t x, int32_t y, int32_t player);
void recompute_borders(Map* map);

} // namespace territory

namespace players {

// Moves visible non-army units out of other's territory, or despawns them if none fits.
void bounce_trespassers(Player* p, int32_t other);

} // namespace players

} // namespace civ3
