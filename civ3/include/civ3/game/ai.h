// The AI's choices (docs/re/players.md, "The AI's city sites"; #211): the
// value of a city's site, its settlers and the rest of the units' and
// cities' AI as they are hand-written. The player's evaluations are in
// player.h.
#pragma once

#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/native.h"

namespace civ3::ai {

// A tile's value as a site for the player's city (-1 for none), above 0
// for a site; `fussy` for a new game's and a start's sites [guess].
// `details`, where not null, takes the eleven dwords of the last tile's
// yields and the counts (civ3/game/ai_city_sites.cpp).
int32_t city_site_value(rc::Cpu& c, Game game, int32_t x, int32_t y, int32_t player, bool fussy, gaddr<int32_t> details);

} // namespace civ3::ai

namespace civ3::players {

// Whether a tile of the landmass is a site for the player's city.
bool landmass_has_site(rc::Cpu& c, Player p, int32_t landmass);

} // namespace civ3::players

namespace civ3::units {

// Whether no other unit of its owner that founds cities, or carries one,
// has a target within 5 tiles of (x, y); and the settlers' move function
// (strategy bit 13).
bool site_unclaimed(rc::Cpu& c, Unit u, int32_t x, int32_t y);
void ai_move_settler(rc::Cpu& c, Unit u);

} // namespace civ3::units

CIV3_NATIVE(thiscall, civ3::ai::city_site_value, game_city_site_ok);
CIV3_NATIVE(thiscall, civ3::players::landmass_has_site, player_landmass_has_site);
CIV3_NATIVE(thiscall, civ3::units::site_unclaimed, unit_site_unclaimed);
CIV3_NATIVE(thiscall, civ3::units::ai_move_settler, unit_ai_move_settler);
