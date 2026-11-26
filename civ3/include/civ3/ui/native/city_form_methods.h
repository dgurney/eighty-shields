#pragma once

#include "civ3/game/biq/unit_type.h"
#include "civ3/guest/native.h"

namespace civ3::ui {

uint32_t luxury_list_static_initialize(rc::Cpu& c);
uint32_t luxury_list_static_destroy(rc::Cpu& c);
uint32_t luxury_list_destruct(rc::Cpu& c, civ3::biq::IntVector v);
LuxuryEntry luxury_list_at(rc::Cpu& c, civ3::biq::IntVector v, uint32_t i);

} // namespace civ3::ui

CIV3_NATIVE(cdecl, civ3::ui::luxury_list_static_initialize, luxury_list_static_initialize);
CIV3_NATIVE(cdecl, civ3::ui::luxury_list_static_destroy, luxury_list_static_destroy);
CIV3_NATIVE(thiscall, civ3::ui::luxury_list_destruct, luxury_list_destruct);
CIV3_NATIVE(thiscall, civ3::ui::luxury_list_at, luxury_list_at);
