// The network game's poll (civ3/net/poll.cpp): what mp_poll does each time
// the game polls in a network game, the host's part of it, and the per-step
// work on the network object that the messages' kinds and the steps start.
#pragma once

#include "civ3/guest/native.h"
#include "civ3/net/layer.h"
#include "civ3/net/message.h"
#include "civ3/net/mp_object.h"
#include "civ3/engine/flc.h"
#include "civ3/game/player.h"
#include "civ3/net/session_messages.h"
#include "civ3/guest/override.h"
#include "civ3/guest/view.h"

#include <cstdint>

namespace civ3 {

// The players' side of the network game's steps (globals::mp_players_state,
// the 0x2c bytes before the network object): on the host, the gos that have
// come in this step, and in a game of kind 1 the player whose turn it is.
struct MpPlayers {
	static constexpr bool partial = true;

	// The gos received since the step began (0x00467f00).
	int32_t gos;                       // 0x00
	// Set by the reset alone (-1, -1, 0), which no code reads.
	int32_t unknown_04;                // 0x04
	int32_t unknown_08;                // 0x08
	int32_t unknown_0c;                // 0x0c
	// timeGetTime's as the host's start of the game sends its first step
	// (0x00495292).
	uint32_t started_at;               // 0x10
	// In a game of kind 1 (globals::mp_game_type), the player whose turn the
	// host has begun (0x00467e54), and the one it began last (0x00467e57):
	// the host's poll begins the next player's once the turn's end has moved
	// the first on (0x00468093). Past the last player, the step's message
	// sets it back to 0 (0x00467e87).
	int32_t turn_player;               // 0x14
	int32_t turn_begun;                // 0x18
	// In a game of kind 0, by player (0 to 8): whether its turn's end has
	// come (0x004680ad), which the host's poll clears once all have
	// (0x00467ee8).
	uint8_t turn_ended[9];             // 0x1c
	CIV3_FIELDS(gos, unknown_04, unknown_08, unknown_0c, started_at, turn_player, turn_begun, turn_ended)

	// (0x00467d50, mp_host_poll) On the host, while the game runs: in a game of
	// kind 1, the next human player's turn begun (a turn's begin to its
	// machine) and past the last the step; in a game of kind 0, the step once
	// every machine's turn has ended.
	void host_poll();
	// (0x00467f00, mp_host_go) A go received by the host: once every machine's
	// has come, the host's own go reply, the step started and its interval
	// weighed; then the animator's moves played.
	void host_go();
	// (0x00468080, mp_turn_end_received) A turn's end received: in a game of
	// kind 1 the next player's turn, in one of kind 0 the player's end marked
	// and its delay sent, unless a diplomacy is under way.
	void turn_end_received(net::MessageHead* message);

	// (0x00467d20, mp_reset_players) No gos, no turn begun (turn_player -1 and
	// turn_begun -2, so that the first player's is begun) and none ended.
	void reset();
};
static_assert(offsetof(MpPlayers, unknown_04) == 0x04);
static_assert(offsetof(MpPlayers, started_at) == 0x10);
static_assert(offsetof(MpPlayers, turn_player) == 0x14);
static_assert(offsetof(MpPlayers, turn_ended) == 0x1c);

// The dialog that waits for a machine that has not replied
// (civ3/include/civ3/ui/mp_waiting.h).
struct MpWaitDialog;

namespace net {

// (0x00495a70, mp_poll) In a network game: the layer's receive, the host's
// part (host_poll) and the messages (MpSession::poll), then a step of the
// message pump.
void poll();
// (0x0047db00, mp_wait_dialog_open) The wait dialog (globals::mp_wait_dialog)
// for the player (-1 for every one), built (0x0047d940) and opened.
void wait_dialog_open(MpWaitDialog* self, int32_t player);
// (0x0047de70, mp_wait_dialog_close) The wait dialog's slots 0x08 and 0x114.
void wait_dialog_close(MpWaitDialog* self);
// (0x0047d940, mp_wait_dialog_build) The wait dialog's window placed (50,
// 500 to 350, 580 on the main screen), its button's pictures cut from the
// Civilopedia's description box, and where it waits for one player its Drop
// Player button made, centred above its bottom, and drawn; then its time of
// opening.
void wait_dialog_build(MpWaitDialog* self);
// (0x0056af00, player_upgrade_all) Every unit of the player's of `type`
// that can upgrade upgraded (unit_upgrade, paid), the main screen's selected
// unit selected again as the upgraded one where it is the screen player's
// and the game is not a network game: the handler of kind upgrade_all
// (0x0046f8b0's case) and the main screen's upgrade of all of a type
// (0x0056aae0) in a network game.
void player_upgrade_all(Player* self, int32_t type);

} // namespace net
} // namespace civ3

