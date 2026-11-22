// The network game's poll (civ3/net/poll.cpp): what mp_poll does each time
// the game polls in a network game, the host's part of it, and the per-step
// work on the network object that the messages' kinds and the steps start.
#pragma once

#include "civ3/native.h"
#include "civ3/net/message.h"
#include "civ3/net/mp_object.h"
#include "civ3/net/session_messages.h"
#include "civ3/override.h"
#include "civ3/view.h"

#include <cstdint>

CIV3_RECOMPILED(mp_message_send);
CIV3_RECOMPILED(mp_slot_of_player);
CIV3_RECOMPILED(mp_send_step);
CIV3_RECOMPILED(mp_send_step_delay);
CIV3_RECOMPILED(mp_send_unit_moved);
CIV3_RECOMPILED(mp_send_unit);
CIV3_RECOMPILED(mp_send_city);

namespace civ3 {

// The players' side of the network game's steps (globals::mp_players_state,
// the 0x2c bytes before the network object): on the host, the gos that have
// come in this step, and in a game of kind 1 the player whose turn it is.
struct MpPlayersLayout {
	static constexpr bool partial = true;

	// The gos received since the step began (0x00467f00).
	int32_t gos;                       // 0x00
	uint8_t pad0[0x14 - 0x04];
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
};
static_assert(offsetof(MpPlayersLayout, turn_player) == 0x14);
static_assert(offsetof(MpPlayersLayout, turn_ended) == 0x1c);

struct MpPlayers : View<MpPlayers, MpPlayersLayout> {
	using View::View;
	CIV3_FIELDS(gos, turn_player, turn_begun, turn_ended)
};

inline MpPlayers the_mp_players(const rc::Cpu& c) { return {c.mem, globals::mp_players_state}; }

namespace net {

// (0x00495a70, mp_poll) In a network game: the layer's receive, the host's
// part (host_poll) and the messages (session_poll), then a step of the
// message pump.
void poll(rc::Cpu& c);
// (0x00468b70, mp_game_poll) The network object's poll: each message the
// layer has received acted on by its kind, the session's at once and the
// others held until their step; then the animations and the cities' events
// that the messages queued, the AI's meetings and the pending diplomacy,
// and the players' panel; once every machine's go reply of the step has
// come, the held messages of the step handled and the step's battles
// fought; and once the step's delay has passed, the next step: this
// machine's go reply, the turn's end where it has come, the step moved on.
void game_poll(rc::Cpu& c, MpObject self);
// (0x0046e900, mp_check_replies) Whether the go replies of the step before
// last have come from every machine; on the way, each machine whose reply
// has not come for 5 s (60 s in the steps after a turn's begin) marked as
// dropped and the wait dialog opened for it, or for all where more than one
// has not replied.
bool check_replies(rc::Cpu& c, MpObject self);
// (0x0047db00, mp_wait_dialog_open) The wait dialog (globals::mp_wait_dialog)
// for the player (-1 for every one), built (0x0047d940) and opened.
void wait_dialog_open(rc::Cpu& c, uint32_t self, int32_t player);
// (0x0047de70, mp_wait_dialog_close) The wait dialog's slots 0x08 and 0x114.
void wait_dialog_close(rc::Cpu& c, uint32_t self);
// (0x0046ebf0, mp_send_latency) The host's answer to a go reply of another
// machine: the steps' delay of the machine that is ahead of the host's own
// latest reply lengthened, or of every machine shortened where one is behind;
// and every machine's shortened once more where nine steps have passed since.
void send_latency(rc::Cpu& c, MpObject self, GoReplyMessage reply);
// (0x00467d50, mp_host_poll) On the host, while the game runs: in a game of
// kind 1, the next human player's turn begun (a turn's begin to its
// machine) and past the last the step; in a game of kind 0, the step once
// every machine's turn has ended.
void host_poll(rc::Cpu& c, MpPlayers self);
// (0x00467f00, mp_host_go) A go received by the host: once every machine's
// has come, the host's own go reply, the step started and its interval
// weighed; then the animator's moves played.
void host_go(rc::Cpu& c, MpPlayers self);
// (0x00468080, mp_turn_end_received) A turn's end received: in a game of
// kind 1 the next player's turn, in one of kind 0 the player's end marked
// and its delay sent, unless a diplomacy is under way.
void turn_end_received(rc::Cpu& c, MpPlayers self, MessageHead message);
// (0x00468ad0, mp_send_to_all) The message sent to every player once the
// game's first steps have run, or at once where its kind is one of the
// session's (net::send_to_all, which the senders inline).
void send_message_to_all(rc::Cpu& c, MpObject self, MessageHead message);
// (0x0046f670, mp_weigh_players) Once a step: the most units without orders
// and the most cities that any player has, the interval's factors.
void weigh_players(rc::Cpu& c, MpObject self);
// (0x0046f7b0, mp_step_interval) The steps' interval, or -1 where the
// setup's timer (globals::mp_turn_timer) is -1. Its argument is unread.
int32_t step_interval(rc::Cpu& c, MpObject self, int32_t unused);
// (0x0046f4d0, mp_send_world) The host's go of a PBEM game (kind 2): the
// step sent unless the queue holds one, then every human player's units and
// cities.
void send_world(rc::Cpu& c, MpObject self);

} // namespace net
} // namespace civ3

CIV3_NATIVE(cdecl, civ3::net::poll, mp_poll);
CIV3_NATIVE(thiscall, civ3::net::game_poll, mp_game_poll);
CIV3_NATIVE(thiscall, civ3::net::send_latency, mp_send_latency);
CIV3_NATIVE(thiscall, civ3::net::check_replies, mp_check_replies);
CIV3_NATIVE(thiscall, civ3::net::wait_dialog_open, mp_wait_dialog_open);
CIV3_NATIVE(thiscall, civ3::net::wait_dialog_close, mp_wait_dialog_close);
CIV3_NATIVE(thiscall, civ3::net::host_poll, mp_host_poll);
CIV3_NATIVE(thiscall, civ3::net::host_go, mp_host_go);
CIV3_NATIVE(thiscall, civ3::net::turn_end_received, mp_turn_end_received);
CIV3_NATIVE(thiscall, civ3::net::send_message_to_all, mp_send_to_all);
CIV3_NATIVE(thiscall, civ3::net::weigh_players, mp_weigh_players);
CIV3_NATIVE(thiscall, civ3::net::step_interval, mp_step_interval);
CIV3_NATIVE(thiscall, civ3::net::send_world, mp_send_world);
