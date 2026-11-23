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
#include "civ3/ui/controls.h"
#include "civ3/guest/override.h"
#include "civ3/guest/view.h"

#include <cstdint>


namespace civ3 {

// The players' side of the network game's steps (globals::mp_players_state,
// the 0x2c bytes before the network object): on the host, the gos that have
// come in this step, and in a game of kind 1 the player whose turn it is.
struct MpPlayersLayout {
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
};
static_assert(offsetof(MpPlayersLayout, unknown_04) == 0x04);
static_assert(offsetof(MpPlayersLayout, started_at) == 0x10);
static_assert(offsetof(MpPlayersLayout, turn_player) == 0x14);
static_assert(offsetof(MpPlayersLayout, turn_ended) == 0x1c);

struct MpPlayers : View<MpPlayers, MpPlayersLayout> {
	using View::View;
	CIV3_FIELDS(gos, unknown_04, unknown_08, unknown_0c, started_at, turn_player, turn_begun, turn_ended)
};

inline MpPlayers the_mp_players(const rc::Cpu& c) { return {c.mem, globals::mp_players_state}; }

// The dialog that waits for a machine that has not replied
// (globals::mp_wait_dialog), a form: its Drop Player button and the
// button's three pictures, cut from the Civilopedia's description box
// (mp_wait_dialog_build), the player it waits for, its rectangle and when it
// opened.
struct MpWaitDialogLayout {
	static constexpr bool partial = true;

	embed<Form> form;                  // 0x000
	embed<Button> drop;                // 0x574
	embed<Sprite> drop_images[3];      // 0xc48
	// The player waited for, -1 for every one (mp_wait_dialog_open), for
	// whom alone the dialog has its button.
	int32_t player;                    // 0xccc
	int32_t rect[4];                   // 0xcd0, its left, top, right and bottom
	uint32_t opened_at;                // 0xce0, timeGetTime's
	int32_t unknown_ce4;               // 0xce4, cleared as it is built [what: who reads it]
};
static_assert(offsetof(MpWaitDialogLayout, drop) == 0x574);
static_assert(offsetof(MpWaitDialogLayout, drop_images) == 0xc48);
static_assert(offsetof(MpWaitDialogLayout, player) == 0xccc);
static_assert(offsetof(MpWaitDialogLayout, rect) == 0xcd0);
static_assert(offsetof(MpWaitDialogLayout, opened_at) == 0xce0);
static_assert(offsetof(MpWaitDialogLayout, unknown_ce4) == 0xce4);

struct MpWaitDialog : View<MpWaitDialog, MpWaitDialogLayout> {
	using View::View;
	CIV3_FIELDS(form, drop, drop_images, player, rect, opened_at, unknown_ce4)
};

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
// (0x0046cf40, mp_show_deferred_popup) The popup that waits for the screens
// to be free (MpObject::deferred_popup), shown once a poll (unknown_2128)
// on a game popup of its own, by its kind's bit, the lowest first but the
// convert-city kinds' 0x1000 before 0x800: a spy's report, the choice of a
// government after a revolution, a meltdown, a wonder built elsewhere, a
// building sold for want of gold, a government made available, a city's
// disorder (DISORDER_REPORT), a city's growth that needs a building, the
// United Nations' vote, an AI's pending deal and a city that converts; and
// what the person chooses sent to the other machines. A kind whose city is
// gone shows nothing.
void show_deferred_popup(rc::Cpu& c, MpObject self);
// (0x0046e900, mp_check_replies) Whether the go replies of the step before
// last have come from every machine; on the way, each machine whose reply
// has not come for 5 s (60 s in the steps after a turn's begin) marked as
// dropped and the wait dialog opened for it, or for all where more than one
// has not replied.
bool check_replies(rc::Cpu& c, MpObject self);
// (0x0047db00, mp_wait_dialog_open) The wait dialog (globals::mp_wait_dialog)
// for the player (-1 for every one), built (0x0047d940) and opened.
void wait_dialog_open(rc::Cpu& c, MpWaitDialog self, int32_t player);
// (0x0047de70, mp_wait_dialog_close) The wait dialog's slots 0x08 and 0x114.
void wait_dialog_close(rc::Cpu& c, MpWaitDialog self);
// (0x0047d940, mp_wait_dialog_build) The wait dialog's window placed (50,
// 500 to 350, 580 on the main screen), its button's pictures cut from the
// Civilopedia's description box, and where it waits for one player its Drop
// Player button made, centred above its bottom, and drawn; then its time of
// opening.
void wait_dialog_build(rc::Cpu& c, MpWaitDialog self);
// (0x0046f020, mp_check_draws) A go reply's draw of `step` from `player`'s
// machine: the first of the step kept; each other machine's kept draw of the
// step that differs from it ends the game's run, the host saving the game to
// Saves\resynch.sav for the others first (MP_RESYNCH) and a client waiting
// for it (MP_CLIENT_RESYNCH); then the draw kept as the player's.
void check_draws(rc::Cpu& c, MpObject self, int32_t step, int32_t draw, int32_t player);
// (0x0046bd40, mp_hold_meetings) Once the screens are free, the first AI
// of the players 1 to 8 whom no person plays that asks this machine's
// person for a meeting has it (MpMeetings), its ask cleared.
void hold_meetings(rc::Cpu& c, MpObject self);
// (0x0046eb30, mp_open_pending_diplomacy) Once the screens are free and no
// deferred popup of kind 0x400 waits, an AI's pending deal opens the
// diplomacy screen (MpPendingDeal), and is cleared.
void open_pending_diplomacy(rc::Cpu& c, MpObject self);
// (0x00477740, mp_audience_received) An audience asked of this machine's
// person: refused where it was refused for twenty turns, the diplomacy
// screen is open or the screens are busy, else asked (MP_DIPLOCONTACT); the
// answer sent to the asker's machine, and where it was met the diplomacy
// screen opened with the asker.
void audience_received(rc::Cpu& c, MpObject self, AudienceMessage message);
// (0x00477a30, mp_audience_reply_received) An audience's answer: where it
// was met, the diplomacy screen opened with the asked, or where it cannot
// open the audience's end sent; else the refusal shown.
void audience_reply_received(rc::Cpu& c, MpObject self, AudienceReplyMessage message);
// (0x00478c60, mp_pause_received) A pause or its end: the clock stopped or
// started again, who did it logged (with the pauses left where two or more
// persons play), and the game's pause turned over.
void pause_received(rc::Cpu& c, MpObject self, PauseMessage message);
// (0x0056af00, player_upgrade_all) Every unit of the player's of `type`
// that can upgrade upgraded (unit_upgrade, paid), the main screen's selected
// unit selected again as the upgraded one where it is the screen player's
// and the game is not a network game: the handler of kind upgrade_all
// (0x0046f8b0's case) and the main screen's upgrade of all of a type
// (0x0056aae0) in a network game.
void player_upgrade_all(rc::Cpu& c, Player self, int32_t type);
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
CIV3_NATIVE(thiscall, civ3::net::show_deferred_popup, mp_show_deferred_popup);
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
CIV3_NATIVE(thiscall, civ3::net::wait_dialog_build, mp_wait_dialog_build);
CIV3_NATIVE(thiscall, civ3::net::hold_meetings, mp_hold_meetings);
CIV3_NATIVE(thiscall, civ3::net::check_draws, mp_check_draws);
CIV3_NATIVE(thiscall, civ3::net::open_pending_diplomacy, mp_open_pending_diplomacy);
CIV3_NATIVE(thiscall, civ3::net::audience_received, mp_audience_received);
CIV3_NATIVE(thiscall, civ3::net::audience_reply_received, mp_audience_reply_received);
CIV3_NATIVE(thiscall, civ3::net::pause_received, mp_pause_received);
CIV3_NATIVE(thiscall, civ3::net::player_upgrade_all, player_upgrade_all);
