#pragma once

#include "civ3/ui/controls.h"
#include "civ3/guest/native.h"

namespace civ3::engine {
uint32_t form_fill_area(rc::Cpu& c, Form form, UiRect area, uint32_t colour);
uint32_t form_clear(rc::Cpu& c, Form form, uint32_t colour);
} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::form_clear, form_clear);

CIV3_NATIVE(thiscall, civ3::engine::form_fill_area, form_fill_area);
