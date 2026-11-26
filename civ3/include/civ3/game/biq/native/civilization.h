#pragma once

#include "civ3/game/biq/civilization.h"
#include "civ3/guest/native.h"

namespace civ3::game {

civ3::biq::Civilization biq_civilization_base_construct(rc::Cpu& c, civ3::biq::Civilization r);
civ3::biq::Civilization biq_civilization_construct(rc::Cpu& c, civ3::biq::Civilization r);
uint32_t biq_civilization_destruct(rc::Cpu& c, civ3::biq::Civilization r);
uint32_t biq_civilization_set_city_names(rc::Cpu& c, civ3::biq::Civilization r, uint32_t count, uint32_t allocate);
uint32_t biq_civilization_set_military_leaders(rc::Cpu& c, civ3::biq::Civilization r, uint32_t count, uint32_t allocate);
uint32_t biq_civilization_set_scientific_leaders(rc::Cpu& c, civ3::biq::Civilization r, uint32_t count, uint32_t allocate);
gaddr<char> civilization_get_name(rc::Cpu& c, civ3::biq::Civilization r);
gaddr<char> civilization_get_leader_name(rc::Cpu& c, civ3::biq::Civilization r);
gaddr<char> civilization_get_leader_title(rc::Cpu& c, civ3::biq::Civilization r);
gaddr<char> civilization_get_noun(rc::Cpu& c, civ3::biq::Civilization r);
uint32_t civilization_get_traits(rc::Cpu& c, civ3::biq::Civilization self);
gaddr<char> civilization_base_get_name(rc::Cpu& c, civ3::biq::Civilization self);
gaddr<char> civilization_base_get_leader_name(rc::Cpu& c, civ3::biq::Civilization self);
gaddr<char> civilization_base_get_leader_title(rc::Cpu& c, civ3::biq::Civilization self);
gaddr<char> civilization_base_get_noun(rc::Cpu& c, civ3::biq::Civilization self);

civ3::biq::Civilization biq_civilization_assign(rc::Cpu& c, civ3::biq::Civilization r, civ3::biq::Civilization src);

uint32_t civilization_has_trait(rc::Cpu& c, civ3::biq::Civilization r, uint32_t trait);

uint32_t civilization_base_has_trait(rc::Cpu& c, civ3::biq::Civilization r, uint32_t trait);

uint32_t civilization_effective_aggression(rc::Cpu& c, civ3::biq::Civilization r);

uint32_t civilization_get_free_tech(rc::Cpu& c, civ3::biq::Civilization r, uint32_t index);

uint32_t civilization_base_get_free_tech(rc::Cpu& c, civ3::biq::Civilization r, uint32_t index);

} // namespace civ3::game

CIV3_NATIVE(thiscall, civ3::game::biq_civilization_base_construct, biq_civilization_base_construct);
CIV3_NATIVE(thiscall, civ3::game::biq_civilization_construct, biq_civilization_construct);
CIV3_NATIVE(thiscall, civ3::game::biq_civilization_destruct, biq_civilization_destruct);
CIV3_NATIVE(thiscall, civ3::game::biq_civilization_set_city_names, biq_civilization_set_city_names);
CIV3_NATIVE(thiscall, civ3::game::biq_civilization_set_military_leaders, biq_civilization_set_military_leaders);
CIV3_NATIVE(thiscall, civ3::game::biq_civilization_set_scientific_leaders, biq_civilization_set_scientific_leaders);
CIV3_NATIVE(thiscall, civ3::game::civilization_get_name, civilization_get_name);
CIV3_NATIVE(thiscall, civ3::game::civilization_get_leader_name, civilization_get_leader_name);
CIV3_NATIVE(thiscall, civ3::game::civilization_get_leader_title, civilization_get_leader_title);
CIV3_NATIVE(thiscall, civ3::game::civilization_get_noun, civilization_get_noun);
CIV3_NATIVE(thiscall, civ3::game::civilization_get_traits, civilization_get_traits);
CIV3_NATIVE(thiscall, civ3::game::civilization_base_get_name, civilization_base_get_name);
CIV3_NATIVE(thiscall, civ3::game::civilization_base_get_leader_name, civilization_base_get_leader_name);
CIV3_NATIVE(thiscall, civ3::game::civilization_base_get_leader_title, civilization_base_get_leader_title);
CIV3_NATIVE(thiscall, civ3::game::civilization_base_get_noun, civilization_base_get_noun);
CIV3_NATIVE(thiscall, civ3::game::biq_civilization_assign, biq_civilization_assign);
CIV3_NATIVE(thiscall, civ3::game::civilization_has_trait, civilization_has_trait);
CIV3_NATIVE(thiscall, civ3::game::civilization_base_has_trait, civilization_base_has_trait);
CIV3_NATIVE(thiscall, civ3::game::civilization_effective_aggression, civilization_effective_aggression);
CIV3_NATIVE(thiscall, civ3::game::civilization_get_free_tech, civilization_get_free_tech);
CIV3_NATIVE(thiscall, civ3::game::civilization_base_get_free_tech, civilization_base_get_free_tech);
