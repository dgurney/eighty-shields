#pragma once

#include "civ3/guest/native.h"

namespace civ3 {
struct Form;
}

namespace civ3::ui {

void improvements_list_click(rc::Cpu& c, Form form, uint32_t unused_arg_0, uint32_t unused_arg_1);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::improvements_list_click, improvements_list_click);
