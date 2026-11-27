#pragma once

#include "civ3/game/native/count_bits.h"
#include "civ3/game/city.h"
#include "civ3/guest/native.h"

namespace civ3 {

CIV3_GLOBAL(zoom_to_city, zoom_to_city, uint8_t);
CIV3_GLOBAL(city_form_open, city_form_open, uint8_t);

} // namespace civ3

namespace civ3::game {

uint32_t city_ctpg_read(civ3::CityCtpg p, gaddr<uint8_t> bytes);
uint32_t city_ctpg_write(civ3::CityCtpg p, gaddr<uint8_t> bytes);
uint32_t city_ctpg_record_size(civ3::CityCtpg p);
uint32_t city_buildings_read(civ3::CityBuildings b, gaddr<uint8_t> bytes);
uint32_t city_buildings_write(civ3::CityBuildings b, gaddr<uint8_t> bytes);
uint32_t city_buildings_record_size(civ3::CityBuildings b);
uint32_t city_is_metropolis(City city);
uint32_t city_is_city_or_larger(City city);

City city_base_construct(City city);
City city_construct(City city);
uint32_t city_record_size(City city);
uint32_t city_write(City city, gaddr<void> destination);
uint32_t city_read(City city, gaddr<void> source);
CityCtpg city_ctpg_construct(CityCtpg p);
void city_ctpg_init(CityCtpg p);
uint32_t city_population_read(CityPopulation pop, gaddr<void> bytes);
void city_buildings_resize(CityBuildings b, int32_t count);
int32_t city_building_age(CityBuildings buildings, uint32_t improvement);
void summary_open_culture_advisor(int32_t closed);
void summary_open_foreign_advisor(int32_t closed);

} // namespace civ3::game

