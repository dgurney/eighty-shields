#pragma once

#include "civ3/guest/native.h"

namespace civ3::ui {

uint32_t tech_tree_static_init(rc::Cpu& c);

} // namespace civ3::ui

CIV3_NATIVE(cdecl, civ3::ui::tech_tree_static_init, tech_tree_static_init);
