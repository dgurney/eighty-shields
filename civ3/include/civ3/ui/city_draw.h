// A city's parts as the screens draw them (civ3/ui/city_draw.cpp): its
// citizens' heads, by mood, and the one under a point, which the city screen
// and the domestic advisor share; its shields' icons, which the city screen
// draws; and the units on its tile, which the city screen and the military
// advisor draw.
#pragma once

#include "civ3/game/city.h"
#include "civ3/game/map.h"
#include "civ3/guest/native.h"
#include "civ3/ui/regions.h"

namespace civ3::ui {

// The citizens' heads (0x004bf660), grouped by mood from happy to the
// specialists with a head's gap between the groups, from the left of
// `rect`, each centred on its height and squeezed together where the
// citizens and the four gaps would overflow it; each in the colours of its
// race's player. With `compact` 0, a citizen that does not resist has its
// worker type's luxury, science and tax icons below it, its construction
// icons where the city builds an improvement, and its corruption icons.
void city_draw_citizens(City* self, Surface* surface, UiRect* rect, uint8_t compact);

// The index of the citizen whose head city_draw_citizens draws at (x, y) in
// `rect` (0x004bec50), or -1 for none: outside `rect`, past the heads, or
// in a gap between the moods' groups.
int32_t city_citizen_at(City* self, int32_t x, int32_t y, UiRect* rect);

// The shields' icons (0x004bfab0): a wasted shield for each the city
// wastes, then two icons' gap and a shield for each it keeps, eight pixels
// down `rect`, squeezed together where they would overflow it; where they
// fit, the kept ones end at its right.
void city_draw_production_income_icons(City* self, Surface* surface, UiRect* rect);

// The units on the city's tile (0x004c0750), each its icon in the city
// owner's colours 0x20 pixels after the last, from the left of `rect`:
// the first `skip` of them only counted, and those past `rect`'s width
// counted but not drawn, each into `*more` and the result. Each land unit
// with an attack or a defence, up to the government's military police
// limit, has a happy face over its icon. With `compact` 1 (the military
// advisor's) the leaders are left out and the icons centred on `rect`'s
// height, else each has its health bar beside it. `*drawn_at` (where not
// null) is where the next icon would go.
bool city_draw_units(City* self, Surface* surface, UiRect* rect, int32_t skip, gaddr<int32_t> drawn_at, int32_t compact, gaddr<int32_t> more);

// The city's HUD icons (the intelligence agency's, the capital's, a spy's
// and an embassy's) drawn at (x, y), each kept in the city with where it is.
void draw_hud_icon(City* city, Surface* surface, int32_t x, int32_t y);
// The kind of the icon it drew at (x, y), but the capital's, or -1; the
// third argument is unread.
int32_t hud_icon_at(City* city, int32_t x, int32_t y, uint32_t unread);
// Its picture on `surface` (0x004bfbf0), centred on (x, y), of its era,
// culture group and level: 0 to 2 by its size against the scenario's
// sizes, a level higher for its owner's capital (at most 2), and 3 for a
// level 0 city with a defence against bombards but no size level; the
// sprite drawn scaled by `shift` with its two flags. The fourth argument
// is not read.
void draw_framed(City* city, Surface* surface, int32_t x, int32_t y, uint32_t unused, uint32_t a5, uint32_t a6, int32_t shift);

// A tile's yields for `player` drawn at (sx, sy) of `surface`, highlighted or
// not (civ3/ui/city/tile_yields.cpp).
void draw_tile_yields(Map* map, Surface* surface, int32_t x, int32_t y, int32_t sx, int32_t sy, int32_t player, bool highlight);

} // namespace civ3::ui

