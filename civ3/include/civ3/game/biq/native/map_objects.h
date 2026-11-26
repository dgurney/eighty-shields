#pragma once

#include "civ3/game/biq/map_objects.h"
#include "civ3/guest/native.h"

namespace civ3::game {

uint32_t biq_city_reset(rc::Cpu& c, civ3::biq::City r);
uint32_t biq_city_set_building_count(rc::Cpu& c, civ3::biq::City r, uint32_t n);
civ3::biq::City biq_city_construct(rc::Cpu& c, civ3::biq::City r);
uint32_t biq_colony_reset(rc::Cpu& c, civ3::biq::Colony r);
civ3::biq::Colony biq_colony_construct(rc::Cpu& c, civ3::biq::Colony r);
uint32_t biq_start_location_reset(rc::Cpu& c, civ3::biq::StartLocation r);
civ3::biq::StartLocation biq_start_location_construct(rc::Cpu& c, civ3::biq::StartLocation r);
gaddr<char> biq_unit_reset(rc::Cpu& c, civ3::biq::Unit r);
civ3::biq::Unit biq_unit_construct(rc::Cpu& c, civ3::biq::Unit r);

uint32_t biq_city_destruct(rc::Cpu& c, civ3::biq::City r);

} // namespace civ3::game

CIV3_NATIVE(thiscall, civ3::game::biq_city_reset, biq_city_reset);
CIV3_NATIVE(thiscall, civ3::game::biq_city_set_building_count, biq_city_set_building_count);
CIV3_NATIVE(thiscall, civ3::game::biq_city_construct, biq_city_construct);
CIV3_NATIVE(thiscall, civ3::game::biq_colony_reset, biq_colony_reset);
CIV3_NATIVE(thiscall, civ3::game::biq_colony_construct, biq_colony_construct);
CIV3_NATIVE(thiscall, civ3::game::biq_start_location_reset, biq_start_location_reset);
CIV3_NATIVE(thiscall, civ3::game::biq_start_location_construct, biq_start_location_construct);
CIV3_NATIVE(thiscall, civ3::game::biq_unit_reset, biq_unit_reset);
CIV3_NATIVE(thiscall, civ3::game::biq_unit_construct, biq_unit_construct);
CIV3_NATIVE(thiscall, civ3::game::biq_city_destruct, biq_city_destruct);
