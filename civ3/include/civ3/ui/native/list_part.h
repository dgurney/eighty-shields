#pragma once

#include "civ3/guest/native.h"

namespace civ3::ui {

uint32_t scroll_bar_width_init(rc::Cpu& c);

} // namespace civ3::ui

CIV3_NATIVE(cdecl, civ3::ui::scroll_bar_width_init, scroll_bar_width_init);
