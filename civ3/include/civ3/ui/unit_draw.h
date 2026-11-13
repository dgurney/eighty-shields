// A unit's drawing on the map (civ3/ui/unit_draw.cpp).

#pragma once

#include "civ3/game/unit.h"
#include "civ3/native.h"

namespace civ3::ui {

// The unit's rectangle on the screen, less the view's (dx, dy): its
// screen_rect, which it returns, joined with the rectangles around it.
uint32_t unit_frame_rect(rc::Cpu& c, Unit self, int32_t dx, int32_t dy, int32_t rest);

// The unit drawn on `surface`, less the view's (dx, dy), with its marks.
void unit_draw(rc::Cpu& c, Unit self, uint32_t surface, int32_t dx, int32_t dy, uint32_t rest);

// An army drawn with its top defender, in the army's palette.
void unit_draw_army(rc::Cpu& c, Unit self, uint32_t surface, int32_t dx, int32_t dy, uint32_t palette, uint32_t rest);

// The unit drawn still, centred in `box`.
void unit_draw_still(rc::Cpu& c, Unit self, uint32_t surface, gaddr<int32_t> box);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::unit_frame_rect, unit_frame_rect);
CIV3_NATIVE(thiscall, civ3::ui::unit_draw, unit_draw);
CIV3_NATIVE(thiscall, civ3::ui::unit_draw_army, unit_draw_army);
CIV3_NATIVE(thiscall, civ3::ui::unit_draw_still, unit_draw_still);
