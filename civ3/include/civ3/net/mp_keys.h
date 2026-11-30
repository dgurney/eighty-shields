// The main screen's keys in a network game (civ3/net/mp_keys.cpp), which
// MainScreen::on_key hands to the network object once it finds the game
// is one: most of a unit's orders sent as commands to the other players
// rather than issued, the turn's end sent to the host, and the network
// game's own keys (the chat, the pause, the save and the run of the orders).
#pragma once

#include "civ3/game/player.h"
#include "civ3/guest/native.h"
#include "civ3/net/mp_object.h"
#include "civ3/guest/override.h"
#include "civ3/guest/view.h"

#include <cstdint>

namespace civ3::net {

// (0x0056aae0, player_upgrade_all_units) The player's units of `type` that
// can upgrade, by the unit list's ids: none or too little gold told, else
// their count and cost asked and, where the answer is yes, the upgrade sent
// to the other players in a network game (mp_send_upgrade_all), else done
// (player_upgrade_all). The `U` key's in a network game.
void player_upgrade_all_units(Player* self, int32_t type);

} // namespace civ3::net

