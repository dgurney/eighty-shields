#pragma once

#include "civ3/game/biq/government.h"
#include "civ3/guest/native.h"

namespace civ3::game {

civ3::biq::Government biq_government_construct(civ3::biq::Government g);
uint32_t biq_government_destruct(civ3::biq::Government g);

gaddr<void> biq_government_delete(civ3::biq::Government g, uint32_t flags);

uint32_t biq_government_set_relations(civ3::biq::Government g, uint32_t count, uint32_t allocate_flag);

} // namespace civ3::game

