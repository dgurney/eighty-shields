#pragma once

#include "civ3/game/biq/civilization.h"
#include "civ3/guest/native.h"

namespace civ3::game {

civ3::biq::Civilization biq_civilization_base_construct(civ3::biq::Civilization r);
civ3::biq::Civilization biq_civilization_construct(civ3::biq::Civilization r);
uint32_t biq_civilization_destruct(civ3::biq::Civilization r);
uint32_t biq_civilization_set_city_names(civ3::biq::Civilization r, uint32_t count, uint32_t allocate);
uint32_t biq_civilization_set_military_leaders(civ3::biq::Civilization r, uint32_t count, uint32_t allocate);
uint32_t biq_civilization_set_scientific_leaders(civ3::biq::Civilization r, uint32_t count, uint32_t allocate);
gaddr<char> civilization_get_name(civ3::biq::Civilization r);
gaddr<char> civilization_get_leader_name(civ3::biq::Civilization r);
gaddr<char> civilization_get_leader_title(civ3::biq::Civilization r);
gaddr<char> civilization_get_noun(civ3::biq::Civilization r);
uint32_t civilization_get_traits(civ3::biq::Civilization self);
gaddr<char> civilization_base_get_name(civ3::biq::Civilization self);
gaddr<char> civilization_base_get_leader_name(civ3::biq::Civilization self);
gaddr<char> civilization_base_get_leader_title(civ3::biq::Civilization self);
gaddr<char> civilization_base_get_noun(civ3::biq::Civilization self);

civ3::biq::Civilization biq_civilization_assign(civ3::biq::Civilization r, civ3::biq::Civilization src);

uint32_t civilization_has_trait(civ3::biq::Civilization r, uint32_t trait);

uint32_t civilization_base_has_trait(civ3::biq::Civilization r, uint32_t trait);

uint32_t civilization_effective_aggression(civ3::biq::Civilization r);

uint32_t civilization_get_free_tech(civ3::biq::Civilization r, uint32_t index);

uint32_t civilization_base_get_free_tech(civ3::biq::Civilization r, uint32_t index);

} // namespace civ3::game

