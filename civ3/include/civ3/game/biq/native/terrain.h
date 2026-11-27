#pragma once

#include "civ3/game/biq/terrain.h"
#include "civ3/guest/native.h"

namespace civ3::game {

civ3::biq::Terrain terrain_construct(civ3::biq::Terrain t);
gaddr<uint8_t> terrain_share_resource_count(civ3::biq::Terrain t, civ3::biq::Terrain other);
uint32_t terrain_default_landmark(civ3::biq::Terrain t, uint32_t index);

uint32_t terrain_set_resource_count(civ3::biq::Terrain t, int32_t count, uint32_t allocate_flag);

uint32_t terrain_destruct(civ3::biq::Terrain t);

uint32_t terrain_set_causes_disease(civ3::biq::Terrain t, uint32_t enabled);

uint32_t terrain_set_disease_cured(civ3::biq::Terrain t, uint32_t enabled);

uint32_t terrain_set_disease_strength(civ3::biq::Terrain t, uint32_t strength);

} // namespace civ3::game

