// The setup screen's message of the game's start that net/setup_messages.h
// has not: one layout a kind (civ3/include/civ3/net/message.h's MessageKind).
#pragma once

#include "civ3/net/message.h"
#include "civ3/net/mp_player.h"
#include "civ3/guest/view.h"

namespace civ3::net {

// go (0x09): the game starts, sent by a client as it waits and by the host
// as every client has (mp_setup_screen, 0x0049519a and 0x00495271), with
// the sender's player.
struct GoMessage {
	MessageHead head;           // 0x00
	int32_t player;                    // 0x30
	CIV3_FIELDS(head, player)
};
static_assert(offsetof(GoMessage, player) == 0x30);
static_assert(sizeof(GoMessage) == 0x34);

} // namespace civ3::net
