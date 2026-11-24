#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"

namespace civ3::engine {

void form_redraw(rc::Cpu&, Window, int32_t x, int32_t y, int32_t width, int32_t height, uint32_t unused);
uint32_t window_redraw_rect(rc::Cpu&, Form, UiRect, uint32_t unused);
uint32_t window_blit(rc::Cpu&, Form);
void window_redraw_area(rc::Cpu&, Window, UiRect);
void windows_redraw(rc::Cpu&, UiRect, Window from);
void window_present(rc::Cpu& c, civ3::Form form, uint32_t unused_arg_0);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::window_present, window_present);
CIV3_NATIVE(thiscall, civ3::engine::form_redraw, form_redraw);
CIV3_NATIVE(thiscall, civ3::engine::window_redraw_rect, window_redraw_rect);
CIV3_NATIVE(thiscall, civ3::engine::window_blit, window_blit);
CIV3_NATIVE(thiscall, civ3::engine::window_redraw_area, window_redraw_area);
CIV3_NATIVE(cdecl, civ3::engine::windows_redraw, windows_redraw);
