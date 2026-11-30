// The network game's senders (civ3/net/senders.cpp): each makes a message of
// its kind (net/message.h) in its frame, or a block of the heap, writes its
// fields (net/messages.h) and sends it.
#pragma once

#include "civ3/net/state.h"
#include "civ3/net/mp_setup.h"
#include "civ3/guest/global.h"
#include "civ3/guest/native.h"
#include "civ3/net/layer.h"
#include "civ3/game/city.h"
#include "civ3/game/unit.h"
#include "civ3/net/message.h"
#include "civ3/net/messages.h"
#include "civ3/net/mp_object.h"
#include "civ3/guest/view.h"

namespace civ3::net {

template <class M> M* make_message(M& storage, MessageKind kind = M::kind) {
	constexpr uint32_t size = sizeof storage;
	M* message = &storage;
	message->head.MessageHead::make(kind, size, 0u, int32_t{to_all});
	return message;
}

// The message, `depth` deep in the frame, sent to every player once the
// game's first steps have run, or at once where its kind is one of the
// session's: the test that every sender inlines after making its message.
inline void send_to_all(MpObject* self, MessageHead* message) {
	if (self->started() || sent_before_start(message->kind))
		civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(to_all)), message, static_cast<uint32_t>(guaranteed));
}

// The network game's type (globals::mp_game_type), as the setup chooses it
// (mp_object+0x28, copied at 0x00486722) or the main menu sets it: 3 for
// hot seat, 4 for play by e-mail (civ3/ui/front_end.cpp), and the setup's
// others below them [guess: 1 a game played turn by turn].
inline int32_t game_type() { return mp_setup::the_mp_setup().game_type; }
inline constexpr int32_t game_type_1 = 1, game_type_2 = 2;

// Whether this machine's player acts now: always, but in a game of type 1
// only in its turn (MpObject::turn_begun), the test of the senders of a
// unit's orders (mp_unit_wake's at 0x00471a24).
inline bool may_act(MpObject* self) { return game_type() != game_type_1 || self->turn_begun; }

// The setup's turn timer (globals::mp_turn_timer), -1 for none.
inline int32_t setup_timer() { return mp_setup::the_mp_setup().turn_timer; }

// The steps after the network object's at which the heap's messages are due:
// its interval, or -1 without the setup's timer (mp_send_unit_moved's at
// 0x00470789).
inline int32_t due_after(MpObject* self) { return setup_timer() == -1 ? -1 : self->interval; }

// The message made in the frame and sent to every player, as send_to_all.
template <class M> void send(MpObject* self, M* message) {
	send_to_all(self, &message->head);
}

// The senders of one message each, made in the frame and sent to every
// player as send_to_all, unless they say otherwise. Their arguments are the
// message's fields (net/messages.h), and their callers are named there.

// The builders of a message that they are given (`this`), which the network
// object's queue of animations makes on its stack and plays (0x0046bf10 and
// 0x0046cf40), and mp_fight and mp_send_unit_command: each makes its head
// and writes its fields, and returns it.

// Whether this machine tells the others of what `player` does: its own
// player's, and on the host the computer's players' (no person's in
// Game::human_players), the test of mp_despawn (0x00474184..0x004741c3).
bool speaks_for(int32_t player);

// The senders of a message in a block of the heap, in a game of type 2
// alone, due as due_after gives it and timed by their own reckoning; a
// message not sent stays in the heap, as the original's does.

// (0x005b5c20, unit_needs_war) Whether the unit's move into what `player`
// holds starts a war: never for a unit of hidden nationality (by its type,
// or its army's) unless `hidden_too`, and else where the player is another
// civilization's than the unit's owner, which is not at war with it
// (Player::at_war). Its first `false` leaves the upper bytes of eax as the
// ability's test left them, which no caller reads.
bool unit_needs_war(Unit* unit, int32_t player, bool hidden_too);

} // namespace civ3::net

