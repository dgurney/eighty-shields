#pragma once

#include "civ3/guest/native.h"

namespace civ3::game {

uint32_t flak_units_destroy(rc::Cpu& c);
uint32_t stealth_target_candidates_destroy(rc::Cpu& c);
void stealth_target_popup_destroy(rc::Cpu& c);
void telepad_popup_destroy(rc::Cpu& c);
void popup_destroy(rc::Cpu& c);

} // namespace civ3::game

CIV3_NATIVE(cdecl, civ3::game::flak_units_destroy, flak_units_destroy);
CIV3_NATIVE(cdecl, civ3::game::stealth_target_candidates_destroy, stealth_target_candidates_destroy);
CIV3_NATIVE(cdecl, civ3::game::stealth_target_popup_destroy, stealth_target_popup_destroy);
CIV3_NATIVE(cdecl, civ3::game::telepad_popup_destroy, telepad_popup_destroy);
CIV3_NATIVE(cdecl, civ3::game::popup_destroy, popup_destroy);
