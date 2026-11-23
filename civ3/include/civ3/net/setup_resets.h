// The network game's resets as a new game's setup begins
// (civ3/net/setup_resets.cpp): the setup's choices, the players' records and
// the players' side of the steps, which the main menu's network and hotseat
// games and 0x00484dc0 reset before they fill them.
#pragma once

#include "civ3/guest/native.h"
#include "civ3/net/mp_session.h"
#include "civ3/net/mp_setup.h"
#include "civ3/net/poll.h"
#include "civ3/guest/override.h"
#include "civ3/guest/view.h"

#include <cstdint>

namespace civ3 {

namespace net {

// (0x00467d20, mp_reset_players) No gos, no turn begun (turn_player -1 and
// turn_begun -2, so that the first player's is begun) and none ended.
void reset_players(rc::Cpu& c, MpPlayers self);
// (0x00485870, mp_player_records_clear) Every one of the 32 players' records
// (globals::mp_player_records) as its constructor leaves it. A method of the
// staging screen that reads nothing of it.
void player_records_clear(rc::Cpu& c, MpSession self);
// (0x004848a0, mp_game_type_reset) The setup's choices as a new setup begins:
// no type nor kind, the rules' flags 0x481df, the Normal speed, no
// saved game, the version's and the standard rules' file, and the victory
// conditions and limits at the game's own. A `fresh` one (the main menu's
// passes 1; 0x00484dc0's three pass 0 or 1) also takes the map's world
// choices as the map holds them (Map::world, the final ones), a new seed,
// difficulty 2 and no machines nor address.
void game_type_reset(rc::Cpu& c, mp_setup::MpSetup self, bool fresh);

} // namespace net

} // namespace civ3

CIV3_NATIVE(thiscall, civ3::net::reset_players, mp_reset_players);
CIV3_NATIVE(thiscall, civ3::net::player_records_clear, mp_player_records_clear);
CIV3_NATIVE(thiscall, civ3::net::game_type_reset, mp_game_type_reset);
