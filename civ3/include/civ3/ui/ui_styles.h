#pragma once

#include "civ3/guest/native.h"
#include "civ3/engine/drawing.h"

namespace civ3::ui {

// At old three-argument call sites, keep the unread word above the two arguments by adding 4 to the call depth.
DrawingFont* font_get(int32_t size, int32_t style);
void ui_styles_init();

} // namespace civ3::ui
