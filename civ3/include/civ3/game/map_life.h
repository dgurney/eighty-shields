#pragma once

#include "civ3/game/map.h"
#include "civ3/guest/native.h"
#include "civ3/game/tile.h"

namespace civ3::game {

MapBuilding* colony_construct(MapBuilding* building);
MapBuilding* airfield_construct(MapBuilding* building);
MapBuilding* outpost_construct(MapBuilding* building);
MapBuilding* radar_tower_construct(MapBuilding* building);
MapBuilding* victory_location_construct(MapBuilding* building);

} // namespace civ3::game
