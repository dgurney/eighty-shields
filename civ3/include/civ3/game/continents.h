// Continents (CONT records) and landmass lists.
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/guest/override.h"
#include "civ3/guest/native.h"

namespace civ3::continent {

Continent* construct(Continent* self);

} // namespace civ3::continent

// Shared teardown and record-size helpers for continents, map buildings, and victory locations.
namespace civ3::map_object {

void destruct(Continent* self);
Continent* scalar_deleting_destructor(Continent* self, uint32_t flags);
Continent* vector_deleting_destructor(Continent* self, uint32_t flags);
Continent* continent_item_delete(IdItem* item, uint32_t flags);
Continent* item_delete(IdItem* item, uint32_t flags);
int32_t record_size(Continent* self);

} // namespace civ3::map_object

