#pragma once

#include "civ3/game/city.h"
#include "civ3/guest/native.h"

namespace civ3::game {

uint32_t city_set_governor(City city, uint32_t settings);
uint32_t city_get_governor(City city);
uint32_t city_set_build_never(City city, uint32_t settings);
uint32_t city_get_build_never(City city);
uint32_t city_set_build_often(City city, uint32_t settings);
uint32_t city_get_build_often(City city);

} // namespace civ3::game

