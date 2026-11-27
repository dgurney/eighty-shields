#pragma once

#include "civ3/game/biq/unit_type.h"
#include "civ3/ui/popup.h"

namespace civ3 {

inline constexpr uint32_t flak_slots = 4;
CIV3_GLOBAL(flak_candidates, flak_units, gaddr<struct Unit>[flak_slots]);
CIV3_GLOBAL(stealth_target_candidates, stealth_target_candidates, biq::IntVector);
CIV3_GLOBAL(stealth_target_popup, stealth_target_popup, GamePopup);
CIV3_GLOBAL(telepad_popup, telepad_popup, GamePopup);
CIV3_GLOBAL(unit_selection_popup, popup, GamePopup);
CIV3_GLOBAL(teleport_x, teleport_x, int32_t);
CIV3_GLOBAL(teleport_y, teleport_y, int32_t);
CIV3_GLOBAL(captured_city_flags, mp_city_flags, uint8_t[0x200]);
CIV3_GLOBAL(loading_game, loading, uint8_t);
CIV3_GLOBAL(leader_titles, leader_titles, uint32_t);

} // namespace civ3
