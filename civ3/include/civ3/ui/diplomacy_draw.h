// The diplomacy screen's drawing and its answer to the mouse's moves
// (civ3/ui/diplomacy_draw.cpp, diplomacy_table.cpp, diplomacy_mouse.cpp).
#pragma once

#include "civ3/game/player.h"
#include "civ3/guest/native.h"
#include "civ3/ui/diplomacy_form.h"

namespace civ3::ui {

// The civilization record's slot that gives its name (biq::Civilization::get_name).
inline constexpr uint32_t civilization_get_name_slot = 0xc;

// The entry 0x44 of the player's colours at half its brightness, as a pixel
// of the screen's format (0x0055a460).
uint32_t player_dim_color(Player* p);

} // namespace civ3::ui

