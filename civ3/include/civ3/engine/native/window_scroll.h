#pragma once

#include "civ3/ui/controls.h"

namespace civ3::engine {

void window_scroll_v_to(rc::Cpu& c, Window window, int32_t position);
void window_scroll_v_range(rc::Cpu& c, Window window, int32_t minimum, int32_t maximum);
void window_scroll_h_to(rc::Cpu& c, Window window, int32_t position);
void window_scroll_h_range(rc::Cpu& c, Window window, int32_t minimum, int32_t maximum);
void window_scroll_v_page(rc::Cpu& c, Window window, int32_t page);
void window_scroll_h_page(rc::Cpu& c, Window window, int32_t page);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::window_scroll_v_to, window_scroll_v_to);
CIV3_NATIVE(thiscall, civ3::engine::window_scroll_v_range, window_scroll_v_range);
CIV3_NATIVE(thiscall, civ3::engine::window_scroll_h_to, window_scroll_h_to);
CIV3_NATIVE(thiscall, civ3::engine::window_scroll_h_range, window_scroll_h_range);
CIV3_NATIVE(thiscall, civ3::engine::window_scroll_v_page, window_scroll_v_page);
CIV3_NATIVE(thiscall, civ3::engine::window_scroll_h_page, window_scroll_h_page);
