// A city's parts as the screens draw them (civ3/ui/city_draw.cpp): its
// citizens' heads, by mood, and the one under a point, which the city screen
// and the domestic advisor share; its shields' icons, which the city screen
// draws; and the units on its tile, which the city screen and the military
// advisor draw.
#pragma once

#include "civ3/game/city.h"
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
void city_draw_citizens(rc::Cpu& c, City self, uint32_t surface, UiRect rect, uint8_t compact);

// The index of the citizen whose head city_draw_citizens draws at (x, y) in
// `rect` (0x004bec50), or -1 for none: outside `rect`, past the heads, or
// in a gap between the moods' groups.
int32_t city_citizen_at(rc::Cpu& c, City self, int32_t x, int32_t y, UiRect rect);

// The shields' icons (0x004bfab0): a wasted shield for each the city
// wastes, then two icons' gap and a shield for each it keeps, eight pixels
// down `rect`, squeezed together where they would overflow it; where they
// fit, the kept ones end at its right.
void city_draw_production_income_icons(rc::Cpu& c, City self, uint32_t surface, UiRect rect);

// The units on the city's tile (0x004c0750), each its icon in the city
// owner's colours 0x20 pixels after the last, from the left of `rect`:
// the first `skip` of them only counted, and those past `rect`'s width
// counted but not drawn, each into `*more` and the result. Each land unit
// with an attack or a defence, up to the government's military police
// limit, has a happy face over its icon. With `compact` 1 (the military
// advisor's) the leaders are left out and the icons centred on `rect`'s
// height, else each has its health bar beside it. `*drawn_at` (where not
// null) is where the next icon would go.
bool city_draw_units(rc::Cpu& c, City self, uint32_t surface, UiRect rect, int32_t skip, gaddr<int32_t> drawn_at,
                     int32_t compact, gaddr<int32_t> more);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::city_draw_citizens, city_draw_citizens);
CIV3_NATIVE(thiscall, civ3::ui::city_citizen_at, city_citizen_at);
CIV3_NATIVE(thiscall, civ3::ui::city_draw_production_income_icons, city_draw_production_income_icons);
CIV3_NATIVE(thiscall, civ3::ui::city_draw_units, city_draw_units);
