#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/map_view.h"

namespace civ3::ui {

uint32_t map_view_tile_destruct(MapViewTile record);
MapView map_view_construct(MapView view);
void map_view_destruct(MapView view);

} // namespace civ3::ui

