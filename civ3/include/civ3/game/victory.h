// The victory conditions (civ3/game/victory.cpp, docs/re/players.md, "What
// ends a game"): the check after each turn that ends the game with a kind
// of victory (Game::end_kind) and its winner, the United Nations' election
// with an AI's acceptance and vote, and its vote in a hotseat game; and
// the end of the game that follows, and retirement ("The end of the
// game"), the same in both releases.
#pragma once

#include "civ3/game/player.h"
#include "civ3/native.h"
#include "civ3/view.h"

namespace civ3::victory {

// The victory check (cdecl), which the turn loop calls after each turn:
// true where the game ends and the player does not play on. Each kind that
// Game::flags allows is tried in turn while none is set; a kind set, the end
// of the game (game_end) and a popup that asks whether to play on.
// `from_network`: the network game's call once its end is agreed, which
// goes on while the network's vote of the United Nations is under way.
bool check(rc::Cpu& c, bool from_network);

// The United Nations' vote of a hotseat game (cdecl): the person `player`'s
// ballot once its owner has called the election, and when every person has
// voted the AIs' votes, the results and a winner's end of the game.
void hotseat_vote(rc::Cpu& c, int32_t player);

// Whether an AI that owns the United Nations calls its election (thiscall
// on the player): when more than half of the other players in the game,
// itself counted, have a mood of 0 toward it.
bool accepts_election(rc::Cpu& c, Player p);

// An AI's vote of the election (thiscall on the player, `candidates` a byte
// per player, `votes` a dword per player): itself where it is a candidate,
// else the candidate it is most friendly with (the lowest attitude_toward,
// below 0), else 0, to abstain; in votes[its id].
void vote(rc::Cpu& c, Player p, gaddr<uint8_t> candidates, gaddr<int32_t> votes);

// The end of the game (cdecl), `kind` a Game::EndKind: in a hotseat game the
// winner, a person, takes the screen; then, where the history has counted
// two players or more, the winner's score bonus for the turns left (but at
// the turn limit and on retirement), the popup of the victory or the
// defeat, the end's screens and the high scores, and a campaign's win.
void end(rc::Cpu& c, int32_t kind, int32_t winner);

} // namespace civ3::victory

namespace civ3::main_screen {

// Retirement (thiscall on the main screen), on the popup's answer but the
// first: the highest score wins, the game's end with kind 6; in a hotseat
// game with another person in the game the screen player alone leaves it
// and the game goes on.
void retire(rc::Cpu& c, gaddr<void> screen);

} // namespace civ3::main_screen

CIV3_NATIVE(cdecl, civ3::victory::check, game_check_victory);
CIV3_NATIVE(cdecl, civ3::victory::hotseat_vote, game_united_nations_vote);
CIV3_NATIVE(thiscall, civ3::victory::accepts_election, player_accepts_un_election);
CIV3_NATIVE(thiscall, civ3::victory::vote, player_un_vote);
CIV3_NATIVE(cdecl, civ3::victory::end, game_end);
CIV3_NATIVE(thiscall, civ3::main_screen::retire, main_screen_retire);
