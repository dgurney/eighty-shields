// Territory (docs/re/map.md, "Territory"): which city's claim on a tile wins,
// and the owner the borders' hole-filling pass gives a tile, native
// functions (civ3/native.h) in civ3/game/territory.cpp. Thiscall on the map.
#pragma once

#include "civ3/game/city.h"
#include "civ3/game/map.h"
#include "civ3/native.h"

namespace civ3 {

namespace territory {

// The mark the borders' recomputation leaves on a tile that no city claims
// any more, bit 18 of its features: the hole-filling pass may give it to a
// player, and the tiles still marked after it lose their territory.
inline constexpr uint32_t unclaimed = 1u << 18;

// Of two cities' claims on a tile, the one that wins: the city with more of
// its own owner's culture, then the one founded earlier, then the one whose
// owner has more culture in all, then the one of the lower owner.
City stronger_claim(rc::Cpu& c, Map map, City a, City b);
// The owner of the city at (x, y), or else of the city whose claim wins among
// those of the 9 tiles around it and itself, or 0 for none.
int32_t claimant_at(rc::Cpu& c, Map map, int32_t x, int32_t y);
// The owner the hole-filling pass gives (x, y): 0 for an ocean and for a tile
// with a territory but no mark; else the owner of the territory of the
// neighbours 7 and 3 where both have it, or of 1 and 5 where both have it, or
// of both pairs the one whose owner has more culture in all, 7 and 3's on a
// tie; a neighbour off the map or marked has none. With an index above 0
// (the map view's preview of a settler's new borders), the neighbour of that
// index counts as `owner`'s where claimant_at finds no city around it or one
// of `owner`'s.
int32_t hole_owner(rc::Cpu& c, Map map, int32_t x, int32_t y, int32_t index, int32_t owner);

} // namespace territory

} // namespace civ3

CIV3_NATIVE(thiscall, civ3::territory::stronger_claim, map_stronger_claim);
CIV3_NATIVE(thiscall, civ3::territory::claimant_at, map_claimant_at);
CIV3_NATIVE(thiscall, civ3::territory::hole_owner, map_hole_owner);
