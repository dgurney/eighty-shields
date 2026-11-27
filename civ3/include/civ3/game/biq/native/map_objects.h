#pragma once

#include "civ3/game/biq/map_objects.h"
#include "civ3/guest/native.h"

namespace civ3::game {

uint32_t biq_city_reset(civ3::biq::City r);
uint32_t biq_city_set_building_count(civ3::biq::City r, uint32_t n);
civ3::biq::City biq_city_construct(civ3::biq::City r);
uint32_t biq_colony_reset(civ3::biq::Colony r);
civ3::biq::Colony biq_colony_construct(civ3::biq::Colony r);
uint32_t biq_start_location_reset(civ3::biq::StartLocation r);
civ3::biq::StartLocation biq_start_location_construct(civ3::biq::StartLocation r);
gaddr<char> biq_unit_reset(civ3::biq::Unit r);
civ3::biq::Unit biq_unit_construct(civ3::biq::Unit r);

uint32_t biq_city_destruct(civ3::biq::City r);

} // namespace civ3::game

