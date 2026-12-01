// A new game: the setup, which gives each player a civilization and makes
// the map, generated or the scenario's; the start, which resets the game and
// puts each player at a start location; a player's start; and the game's
// reset of its lists. Hand-written in civ3/game/new_game.cpp and
// civ3/game/player_start.cpp.
#pragma once

#include "civ3/game/player.h"
#include "civ3/by_value.h"
#include "civ3/classes.h"

namespace civ3 {

struct GameState;

// The custom leader that the setup's screens give the screen player:
// NewGame's 0xe4 to 0x19b, the conquests.ini keys from CustomLeaderName on,
// and a player's 0x10fc to 0x11b3, where the start copies it. The setup
// passes it to the start by value.
struct CustomLeader {
	FixedString<0x20> leader_name;     // 0x00
	FixedString<0x18> leader_title;    // 0x20
	FixedString<0x28> formal_name;     // 0x38
	FixedString<0x28> noun;            // 0x60
	FixedString<0x28> adjective;       // 0x88
	int32_t gender;                    // 0xb0
	int32_t unknown_b4;                // 0xb4, NewGame's unknown_198
	CIV3_FIELDS(leader_name, leader_title, formal_name, noun, adjective, gender, unknown_b4)
};
static_assert(offsetof(CustomLeader, leader_title) == 0x20);
static_assert(offsetof(CustomLeader, formal_name) == 0x38);
static_assert(offsetof(CustomLeader, noun) == 0x60);
static_assert(offsetof(CustomLeader, adjective) == 0x88);
static_assert(offsetof(CustomLeader, gender) == 0xb0);
static_assert(offsetof(CustomLeader, unknown_b4) == 0xb4);
static_assert(sizeof(CustomLeader) == 0xb8);

namespace game {

// The new game's setup (0x0054e140): `mode` 2 takes each
// player's civilization from the setup's factions, drawing the random ones
// on the C runtime's rand; the others ask the screen of the players' choices
// first (0 for a new game, 3 for a scenario's, which keeps the scenario's
// world size), which can cancel it. Then the map, generated or the
// scenario's, the start, and the setup's preferences saved. 1 where it was
// cancelled, else 0.
int32_t set_up(GameState&, int32_t mode);
// The start of a new game (0x005a0050): the game's lists reset
// (reset), the autosaves removed, every player started anew, then the
// players of `count` (the barbarians aside) matched with the map's start
// locations and their civilizations (`civs`, the screen player's own
// `screen_civ`), and each one's start (players::start). The screen player
// takes `leader`. `hotseat`: an offline multiplayer game.
void start_players(GameState&, int32_t count, int32_t* civs, int32_t screen_civ, by_value<CustomLeader> leader, bool hotseat);
// The game's lists of units, cities, colonies, airbases, victory locations,
// radar towers and outposts emptied, the palaces and the history reset, and
// the game's counts and turn cleared (0x0059fd80): at a game's
// end and a new one's start.
void reset(GameState&);

} // namespace game

} // namespace civ3

