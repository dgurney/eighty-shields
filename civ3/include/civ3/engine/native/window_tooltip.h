#pragma once

#include "civ3/ui/controls.h"

namespace civ3::engine {

uint32_t tooltip_hide(rc::Cpu& c);
void window_present_rectangle(rc::Cpu& c, civ3::UiRect rect);
void window_cursor_erase(rc::Cpu& c, uint32_t present);
void window_show_tip(rc::Cpu& c, civ3::Window window, gaddr<char> text, civ3::UiRect anchor);

CIV3_GLOBAL(tooltip_box, window_pending_rectangle, UiRect);
CIV3_GLOBAL(tooltip_text, window_tooltip_text, gaddr<uint8_t>);
CIV3_GLOBAL(cursor_sprite, window_cursor_sprite, gaddr<Sprite>);
CIV3_GLOBAL(cursor_x, window_cursor_x, int32_t);
CIV3_GLOBAL(cursor_y, window_cursor_y, int32_t);
CIV3_GLOBAL(cursor_width, window_cursor_width, uint32_t);
CIV3_GLOBAL(cursor_height, window_cursor_height, uint32_t);
CIV3_GLOBAL(cursor_dirty, window_cursor_dirty, UiRect);

} // namespace civ3::engine

CIV3_NATIVE(cdecl, civ3::engine::tooltip_hide, tooltip_hide);
CIV3_NATIVE(cdecl, civ3::engine::window_present_rectangle, window_present_rectangle);
CIV3_NATIVE(cdecl, civ3::engine::window_cursor_erase, window_cursor_erase);
CIV3_NATIVE(thiscall, civ3::engine::window_show_tip, window_show_tip);
