#pragma once

#include "civ3/game/native/count_bits.h"
#include "civ3/game/city.h"
#include "civ3/guest/native.h"

namespace civ3 {

CIV3_GLOBAL(zoom_to_city, zoom_to_city, uint8_t);
CIV3_GLOBAL(city_form_open, city_form_open, uint8_t);

} // namespace civ3

namespace civ3::game {

uint32_t city_ctpg_read(rc::Cpu& c, civ3::CityCtpg p, gaddr<uint8_t> bytes);
uint32_t city_ctpg_write(rc::Cpu& c, civ3::CityCtpg p, gaddr<uint8_t> bytes);
uint32_t city_ctpg_record_size(rc::Cpu& c, civ3::CityCtpg p);
uint32_t city_buildings_read(rc::Cpu& c, civ3::CityBuildings b, gaddr<uint8_t> bytes);
uint32_t city_buildings_write(rc::Cpu& c, civ3::CityBuildings b, gaddr<uint8_t> bytes);
uint32_t city_buildings_record_size(rc::Cpu& c, civ3::CityBuildings b);
uint32_t city_is_metropolis(rc::Cpu& c, City city);
uint32_t city_is_city_or_larger(rc::Cpu& c, City city);

City city_base_construct(rc::Cpu& c, City city);
City city_construct(rc::Cpu& c, City city);
uint32_t city_record_size(rc::Cpu& c, City city);
uint32_t city_write(rc::Cpu& c, City city, gaddr<void> destination);
uint32_t city_read(rc::Cpu& c, City city, gaddr<void> source);
CityCtpg city_ctpg_construct(rc::Cpu& c, CityCtpg p);
void city_ctpg_init(rc::Cpu& c, CityCtpg p);
uint32_t city_population_read(rc::Cpu& c, CityPopulation pop, gaddr<void> bytes);
void city_buildings_resize(rc::Cpu& c, CityBuildings b, int32_t count);
int32_t city_building_age(rc::Cpu& c, CityBuildings buildings, uint32_t improvement);
void summary_open_culture_advisor(rc::Cpu& c, int32_t closed);
void summary_open_foreign_advisor(rc::Cpu& c, int32_t closed);

} // namespace civ3::game

CIV3_NATIVE(thiscall, civ3::game::city_ctpg_read, city_ctpg_read);
CIV3_NATIVE(thiscall, civ3::game::city_ctpg_write, city_ctpg_write);
CIV3_NATIVE(thiscall, civ3::game::city_ctpg_record_size, city_ctpg_record_size);
CIV3_NATIVE(thiscall, civ3::game::city_buildings_read, city_buildings_read);
CIV3_NATIVE(thiscall, civ3::game::city_buildings_write, city_buildings_write);
CIV3_NATIVE(thiscall, civ3::game::city_buildings_record_size, city_buildings_record_size);
CIV3_NATIVE(thiscall, civ3::game::city_is_metropolis, city_is_metropolis);
CIV3_NATIVE(thiscall, civ3::game::city_is_city_or_larger, city_is_city_or_larger);
CIV3_NATIVE(thiscall, civ3::game::city_base_construct, city_base_construct);
CIV3_NATIVE(thiscall, civ3::game::city_construct, city_construct);
CIV3_NATIVE(thiscall, civ3::game::city_record_size, city_record_size);
CIV3_NATIVE(thiscall, civ3::game::city_write, city_write);
CIV3_NATIVE(thiscall, civ3::game::city_read, city_read);
CIV3_NATIVE(thiscall, civ3::game::city_ctpg_construct, city_ctpg_construct);
CIV3_NATIVE(thiscall, civ3::game::city_ctpg_init, city_ctpg_init);
CIV3_NATIVE(thiscall, civ3::game::city_population_read, city_population_read);
CIV3_NATIVE(thiscall, civ3::game::city_buildings_resize, city_buildings_resize);
CIV3_NATIVE(thiscall, civ3::game::city_building_age, city_building_age);
CIV3_NATIVE(cdecl, civ3::game::summary_open_culture_advisor, summary_open_culture_advisor);
CIV3_NATIVE(cdecl, civ3::game::summary_open_foreign_advisor, summary_open_foreign_advisor);
