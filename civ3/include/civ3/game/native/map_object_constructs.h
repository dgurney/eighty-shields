#pragma once

#include "civ3/game/tile.h"
#include "civ3/guest/native.h"

namespace civ3::game {

MapBuilding colony_construct(rc::Cpu& c, MapBuilding building);
MapBuilding airfield_construct(rc::Cpu& c, MapBuilding building);
MapBuilding outpost_construct(rc::Cpu& c, MapBuilding building);
MapBuilding radar_tower_construct(rc::Cpu& c, MapBuilding building);
MapBuilding victory_location_construct(rc::Cpu& c, MapBuilding building);

} // namespace civ3::game

CIV3_NATIVE(thiscall, civ3::game::colony_construct, colony_construct);
CIV3_NATIVE(thiscall, civ3::game::airfield_construct, airfield_construct);
CIV3_NATIVE(thiscall, civ3::game::outpost_construct, outpost_construct);
CIV3_NATIVE(thiscall, civ3::game::radar_tower_construct, radar_tower_construct);
CIV3_NATIVE(thiscall, civ3::game::victory_location_construct, victory_location_construct);
