#pragma once

#include "civ3/game/player.h"
#include "civ3/by_value.h"
#include "civ3/classes.h"

namespace civ3 { struct GameState; }

namespace civ3::victory {

// Checks victory conditions after each turn; returns true if the game ends without continuing.
bool check(GameState&, bool from_network);
void hotseat_vote(GameState&, int32_t player);
void end(GameState&, int32_t kind, int32_t winner);
// The game ended in a retirement that the player agreed to: won by the
// player of the best score, and where others play at this machine, the
// game goes on for them.
void retire(GameState&);

} // namespace civ3::victory
