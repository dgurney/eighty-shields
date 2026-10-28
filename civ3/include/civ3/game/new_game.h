// A new game (docs/re/players.md, "A new game's start"; docs/re/map.md,
// "Generation"): the setup, which gives each player a civilization and makes
// the map, generated or the scenario's; the start, which resets the game and
// puts each player at a start location; a player's start; and the game's
// reset of its lists. Hand-written in civ3/game/new_game.cpp and
// civ3/game/player_start.cpp.
#pragma once

#include "civ3/game/player.h"
#include "civ3/native.h"
#include "civ3/view.h"

namespace civ3 {

// The custom leader that the setup's screens give the screen player:
// NewGame's 0xe4 to 0x19b, the conquests.ini keys from CustomLeaderName on,
// and a player's 0x10fc to 0x11b3, where the start copies it. The setup
// passes it to the start by value.
struct CustomLeaderLayout {
	char leader_name[0x20];            // 0x00
	char leader_title[0x18];           // 0x20
	char formal_name[0x28];            // 0x38
	char noun[0x28];                   // 0x60
	char adjective[0x28];              // 0x88
	int32_t gender;                    // 0xb0
	int32_t unknown_b4;                // 0xb4, NewGame's unknown_198
};
static_assert(offsetof(CustomLeaderLayout, leader_title) == 0x20);
static_assert(offsetof(CustomLeaderLayout, formal_name) == 0x38);
static_assert(offsetof(CustomLeaderLayout, noun) == 0x60);
static_assert(offsetof(CustomLeaderLayout, adjective) == 0x88);
static_assert(offsetof(CustomLeaderLayout, gender) == 0xb0);
static_assert(offsetof(CustomLeaderLayout, unknown_b4) == 0xb4);
static_assert(sizeof(CustomLeaderLayout) == 0xb8);

struct CustomLeader : View<CustomLeader, CustomLeaderLayout> {
	using View::View;
	CIV3_FIELDS(leader_name, leader_title, formal_name, noun, adjective, gender, unknown_b4)
};

namespace game {

// The new game's setup (0x005590c0 / 0x0054e140): `mode` 2 takes each
// player's civilization from the setup's factions, drawing the random ones
// on the C runtime's rand; the others ask the screen of the players' choices
// first (0 for a new game, 3 for a scenario's, which keeps the scenario's
// world size), which can cancel it. Then the map, generated or the
// scenario's, the start, and the setup's preferences saved. 1 where it was
// cancelled, else 0.
int32_t set_up(rc::Cpu& c, int32_t mode);
// The start of a new game (0x005ade30 / 0x005a0050): the game's lists reset
// (reset), the autosaves removed, every player started anew, then the
// players of `count` (the barbarians aside) matched with the map's start
// locations and their civilizations (`civs`, the screen player's own
// `screen_civ`), and each one's start (players::start). The screen player
// takes `leader`. `hotseat`: an offline multiplayer game.
void start_players(rc::Cpu& c, int32_t count, gaddr<int32_t> civs, int32_t screen_civ, by_value<CustomLeader> leader,
                   bool hotseat);
// The game's lists of units, cities, colonies, airbases, victory locations,
// radar towers and outposts emptied, the palaces and the history reset, and
// the game's counts and turn cleared (0x005adb60 / 0x0059fd80): at a game's
// end and a new one's start.
void reset(rc::Cpu& c);

} // namespace game

namespace players {

// A player's start (0x00574080 / 0x00567c80): its arrays freed, its fields
// reset, its units, cities and colonies removed, then, for a civilization
// (`race` not -1), its government, techs, treasury and first units.
void start(rc::Cpu& c, Player p, int32_t race);

} // namespace players

namespace map {

// The map's slot 0x74 (0x005fadd0 / 0x005eb580, C3X's Map_impl_generate):
// the generation's steps in order (docs/re/map.md, "Generation"), each
// followed by a step of the progress dialog. `several_people`: a
// multiplayer or hotseat game, whose start locations are spread out;
// `seafaring`: the players whose civilization is seafaring, whose start
// locations are on the coast.
void generate(rc::Cpu& c, Map map, int32_t seed, bool several_people, int32_t seafaring);
// A generated map (0x005e0950 / 0x005d16f0): under the busy cursor, the map
// generated from `seed` (timeGetTime() for 0), its chokepoints marked, the
// tiles refreshed and the game's array per landmass sized.
void generate_world(rc::Cpu& c, Map map, int32_t seed, int32_t seafaring);
// The chokepoints (0x005e2420 / 0x005d3100): bit 23 of the features
// (Tile::chokepoint) of each tile without which its landmass would fall
// apart into parts of more than 25 tiles.
void mark_chokepoints(rc::Cpu& c, Map map);

} // namespace map

} // namespace civ3

CIV3_NATIVE(cdecl, civ3::game::set_up, game_set_up);
CIV3_NATIVE(cdecl, civ3::game::start_players, game_start_players);
CIV3_NATIVE(cdecl, civ3::game::reset, game_reset);
CIV3_NATIVE(thiscall, civ3::players::start, player_start);
CIV3_NATIVE(thiscall, civ3::map::generate, map_generate);
CIV3_NATIVE(thiscall, civ3::map::generate_world, map_generate_world);
CIV3_NATIVE(thiscall, civ3::map::mark_chokepoints, map_mark_chokepoints);
