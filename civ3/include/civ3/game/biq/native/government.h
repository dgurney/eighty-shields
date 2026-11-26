#pragma once

#include "civ3/game/biq/government.h"
#include "civ3/guest/native.h"

namespace civ3::game {

civ3::biq::Government biq_government_construct(rc::Cpu& c, civ3::biq::Government g);
uint32_t biq_government_destruct(rc::Cpu& c, civ3::biq::Government g);

gaddr<void> biq_government_delete(rc::Cpu& c, civ3::biq::Government g, uint32_t flags);

uint32_t biq_government_set_relations(rc::Cpu& c, civ3::biq::Government g, uint32_t count, uint32_t allocate_flag);

} // namespace civ3::game

CIV3_NATIVE(thiscall, civ3::game::biq_government_construct, biq_government_construct);
CIV3_NATIVE(thiscall, civ3::game::biq_government_destruct, biq_government_destruct);
CIV3_NATIVE(thiscall, civ3::game::biq_government_delete, biq_government_delete);
CIV3_NATIVE(thiscall, civ3::game::biq_government_set_relations, biq_government_set_relations);
