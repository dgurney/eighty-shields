#pragma once

#include "civ3/game/biq/terrain.h"
#include "civ3/guest/native.h"

namespace civ3::game {

civ3::biq::Terrain terrain_construct(rc::Cpu& c, civ3::biq::Terrain t);
gaddr<uint8_t> terrain_share_resource_count(rc::Cpu& c, civ3::biq::Terrain t, civ3::biq::Terrain other);
uint32_t terrain_default_landmark(rc::Cpu& c, civ3::biq::Terrain t, uint32_t index);

uint32_t terrain_set_resource_count(rc::Cpu& c, civ3::biq::Terrain t, int32_t count, uint32_t allocate_flag);

uint32_t terrain_destruct(rc::Cpu& c, civ3::biq::Terrain t);

uint32_t terrain_set_causes_disease(rc::Cpu& c, civ3::biq::Terrain t, uint32_t enabled);

uint32_t terrain_set_disease_cured(rc::Cpu& c, civ3::biq::Terrain t, uint32_t enabled);

uint32_t terrain_set_disease_strength(rc::Cpu& c, civ3::biq::Terrain t, uint32_t strength);

} // namespace civ3::game

CIV3_NATIVE(thiscall, civ3::game::terrain_construct, terrain_construct);
CIV3_NATIVE(thiscall, civ3::game::terrain_share_resource_count, terrain_share_resource_count);
CIV3_NATIVE(thiscall, civ3::game::terrain_default_landmark, terrain_default_landmark);
CIV3_NATIVE(thiscall, civ3::game::terrain_set_resource_count, terrain_set_resource_count);
CIV3_NATIVE(thiscall, civ3::game::terrain_destruct, terrain_destruct);
CIV3_NATIVE(thiscall, civ3::game::terrain_set_causes_disease, terrain_set_causes_disease);
CIV3_NATIVE(thiscall, civ3::game::terrain_set_disease_cured, terrain_set_disease_cured);
CIV3_NATIVE(thiscall, civ3::game::terrain_set_disease_strength, terrain_set_disease_strength);
