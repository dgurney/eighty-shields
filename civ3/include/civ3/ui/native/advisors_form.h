#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/map_view.h"

namespace civ3::ui {

uint32_t map_view_tile_destruct(rc::Cpu& c, MapViewTile record);
MapView map_view_construct(rc::Cpu& c, MapView view);
void map_view_destruct(rc::Cpu& c, MapView view);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::map_view_tile_destruct, map_view_tile_destruct);
CIV3_NATIVE(thiscall, civ3::ui::map_view_construct, map_view_construct);
CIV3_NATIVE(thiscall, civ3::ui::map_view_destruct, map_view_destruct);
