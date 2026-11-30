#pragma once

#include "civ3/game/map.h"
#include "civ3/guest/native.h"
#include "civ3/game/tile.h"

namespace civ3::map {

void destruct(Map* self);
Map* scalar_deleting_destructor(Map* self, uint32_t flags);
Map* io_delete(DataIO* io, uint32_t flags);
void free_all(Map* self);

void base_destruct(Map* self);
Map* base_scalar_deleting_destructor(Map* self, uint32_t flags);
void base_free(Map* self);

} // namespace civ3::map

namespace civ3::landmass_list {

void destruct(IdList* self);
IdList* delete_with(IdList* self, uint32_t flags);

} // namespace civ3::landmass_list

namespace civ3::game {

MapBuilding* colony_construct(MapBuilding* building);
MapBuilding* airfield_construct(MapBuilding* building);
MapBuilding* outpost_construct(MapBuilding* building);
MapBuilding* radar_tower_construct(MapBuilding* building);
MapBuilding* victory_location_construct(MapBuilding* building);

} // namespace civ3::game
