#pragma once

#include "civ3/guest/native.h"

namespace civ3::ui {

uint32_t font_table_static_initialize(rc::Cpu& c);
void font_table_static_destroy(rc::Cpu& c);

} // namespace civ3::ui

CIV3_NATIVE(cdecl, civ3::ui::font_table_static_initialize, font_table_static_initialize);
CIV3_NATIVE(cdecl, civ3::ui::font_table_static_destroy, font_table_static_destroy);
