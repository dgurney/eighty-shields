#pragma once

#include "civ3/guest/native.h"

namespace civ3::ui {

uint32_t map_view_tile_destruct(rc::Cpu& c, uint32_t record);
uint32_t map_view_construct(rc::Cpu& c, uint32_t view);
void map_view_destruct(rc::Cpu& c, uint32_t view);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::map_view_tile_destruct, map_view_tile_destruct);
CIV3_NATIVE(thiscall, civ3::ui::map_view_construct, map_view_construct);
CIV3_NATIVE(thiscall, civ3::ui::map_view_destruct, map_view_destruct);
