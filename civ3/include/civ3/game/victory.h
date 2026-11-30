#pragma once

#include "civ3/game/player.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3::victory {

// Checks victory conditions after each turn; returns true if the game ends without continuing.
bool check(bool from_network);
void hotseat_vote(int32_t player);
bool accepts_election(Player* p);
void vote(Player* p, gaddr<uint8_t> candidates, gaddr<int32_t> votes);
void end(int32_t kind, int32_t winner);
// The game ended in a retirement that the player agreed to: won by the
// player of the best score, and where others play at this machine, the
// game goes on for them.
void retire();

} // namespace civ3::victory
