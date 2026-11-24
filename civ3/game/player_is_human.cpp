// Whether a person plays the player: its id's bit of the game's human
// players. The AI's production and research and the sacrifice's culture ask
// it.

#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/guest/override.h"

uint32_t civ3::players::is_human(rc::Cpu& c, Player self) {
	const uint32_t id = static_cast<uint32_t>(self.id());
	return (civ3::the_game(c).human_players() & (1u << (id & 31))) != 0 ? 1u : 0u;
}

CIV3_ADAPTER(player_is_human, civ3::players::is_human);
