#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"

namespace civ3::engine {

void form_redraw(Window, int32_t x, int32_t y, int32_t width, int32_t height, uint32_t unused);
uint32_t window_redraw_rect(Form, UiRect, uint32_t unused);
uint32_t window_blit(Form);
void window_redraw_area(Window, UiRect);
void windows_redraw(UiRect, Window from);
void window_present(civ3::Form form, uint32_t unused_arg_0);

} // namespace civ3::engine

