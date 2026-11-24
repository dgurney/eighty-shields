#pragma once

#include "civ3/game/city.h"
#include "civ3/guest/native.h"

namespace civ3::game {

uint32_t city_set_governor(rc::Cpu& c, City city, uint32_t settings);
uint32_t city_get_governor(rc::Cpu& c, City city);
uint32_t city_set_build_never(rc::Cpu& c, City city, uint32_t settings);
uint32_t city_get_build_never(rc::Cpu& c, City city);
uint32_t city_set_build_often(rc::Cpu& c, City city, uint32_t settings);
uint32_t city_get_build_often(rc::Cpu& c, City city);

} // namespace civ3::game

CIV3_NATIVE(thiscall, civ3::game::city_set_governor, city_set_governor);
CIV3_NATIVE(thiscall, civ3::game::city_get_governor, city_get_governor);
CIV3_NATIVE(thiscall, civ3::game::city_set_build_never, city_set_build_never);
CIV3_NATIVE(thiscall, civ3::game::city_get_build_never, city_get_build_never);
CIV3_NATIVE(thiscall, civ3::game::city_set_build_often, city_set_build_often);
CIV3_NATIVE(thiscall, civ3::game::city_get_build_often, city_get_build_often);
