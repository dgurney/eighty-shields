// The main screen's keys in a network game (civ3/net/mp_keys.cpp), which
// main_screen_key_down hands to the network object once it finds the game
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

// (0x0046a3e0, mp_key_down) The key `key` (a virtual key, with 0x10000 for
// Shift and 0x20000 for Ctrl) and its character `ch` handled, once the
// game's first steps have run but for Esc: the screens' keys and the
// arrows' and keypad's directions by the key, a unit's orders and the
// game's others by the character (the key's own where it is a letter, in
// upper case with Shift, else in lower case), and last a move in the
// direction sent as a battle.
void key_down(rc::Cpu& c, MpObject self, int32_t ch, int32_t key);
// (0x00472410, mp_chat) The network game's chat (MP_DIALOG), unless the
// game's end runs: a line asked in a game popup of the heap's, which the
// network object holds meanwhile (globals::mp_popup), sent to the machine
// of each player of 1 to 8 in the game whose mark (MpObject::player_marks,
// by its place among those in the game) is set and that a machine plays.
void chat(rc::Cpu& c, MpObject self);
// (0x0056aae0, player_upgrade_all_units) The player's units of `type` that
// can upgrade, by the unit list's ids: none or too little gold told, else
// their count and cost asked and, where the answer is yes, the upgrade sent
// to the other players in a network game (mp_send_upgrade_all), else done
// (player_upgrade_all). The `U` key's in a network game.
void player_upgrade_all_units(rc::Cpu& c, Player self, int32_t type);

} // namespace civ3::net

CIV3_NATIVE(thiscall, civ3::net::key_down, mp_key_down);
CIV3_NATIVE(thiscall, civ3::net::chat, mp_chat);
CIV3_NATIVE(thiscall, civ3::net::player_upgrade_all_units, player_upgrade_all_units);
