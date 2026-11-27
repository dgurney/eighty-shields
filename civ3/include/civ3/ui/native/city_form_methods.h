#pragma once

#include "civ3/game/biq/unit_type.h"
#include "civ3/guest/native.h"

namespace civ3::ui {

uint32_t luxury_list_static_initialize();
uint32_t luxury_list_static_destroy();
uint32_t luxury_list_destruct(civ3::biq::IntVector v);
LuxuryEntry luxury_list_at(civ3::biq::IntVector v, uint32_t i);

} // namespace civ3::ui

