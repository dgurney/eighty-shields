#pragma once

#include "civ3/game/player.h"
#include "civ3/guest/native.h"
#include "civ3/ui/end_screens.h"
#include "civ3/guest/view.h"
#include "civ3/ui/victory_status.h"

namespace civ3::victory {

// Checks victory conditions after each turn; returns true if the game ends without continuing.
bool check(bool from_network);
void hotseat_vote(int32_t player);
bool accepts_election(Player p);
void vote(Player p, gaddr<uint8_t> candidates, gaddr<int32_t> votes);
void end(int32_t kind, int32_t winner);

void screen_mouse_move(VictoryScreen self, int32_t x, int32_t y);
void screen_click(VictoryScreen self, int32_t x, int32_t y);
int32_t screen_key_down(VictoryScreen self, uint32_t character, uint32_t key);

} // namespace civ3::victory

namespace civ3 {
struct MainScreen;
}

namespace civ3::main_screen {

void retire(MainScreen screen);
void victory_movie(MainScreen screen, uint8_t race);

} // namespace civ3::main_screen

namespace civ3::game {

void victory_screen_destruct(VictoryScreen self);
VictoryScreen victory_screen_delete(VictoryScreen self, uint32_t flags);
VictoryScreen victory_screen_part_delete(Surface surface, uint32_t flags);
void victory_status_reset(VictoryStatus self);

} // namespace civ3::game
