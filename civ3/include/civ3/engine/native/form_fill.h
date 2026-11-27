#pragma once

#include "civ3/ui/controls.h"
#include "civ3/guest/native.h"

namespace civ3::engine {
uint32_t form_fill_area(Form form, UiRect area, uint32_t colour);
uint32_t form_clear(Form form, uint32_t colour);
} // namespace civ3::engine

