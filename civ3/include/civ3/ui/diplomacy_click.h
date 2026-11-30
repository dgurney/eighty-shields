// The diplomacy screen's clicks: what the player says, offers, takes back
// and scrolls on it, and the small functions that only its handler calls,
// of the screen, the players' deals and the network game's messages.
#pragma once

#include "civ3/engine/flc.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/guest/native.h"
#include "civ3/ui/diplomacy_form.h"
#include "civ3/ui/main_screen.h"

namespace civ3 {
struct MpObject;
}

namespace civ3 {

namespace ui {

// A sprite's width and height as cut (0x00510710, 0x00510720).
int32_t sprite_width(Sprite* self);
int32_t sprite_height(Sprite* self);

// Whether the game is an offline (hotseat) game of several people
// (0x0051c7f0).
uint8_t game_is_offline_mp(Game* self);

// The network game's messages of the screen, each to the other's machine
// (the connection of its record, the one past the last where it has none)
// and then to all (-2) [guess], but the last, which goes out to the host
// where the game has more than two connections.
// The deal with `other` accepted (0x00472940, message 0x23) [guess].
void mp_send_accept_deal(MpObject* self, int32_t other);
// A change of the player's offers to `other` (0x004729c0, message 0x24):
// an offer put on the table (0, index -1), taken off (1, its index
// there), or the table cleared (2).
void mp_send_offer(MpObject* self, int32_t other, int32_t kind, int32_t id, int32_t amount, int32_t change, int32_t index);
// `whose` units sent out of `from`'s territory (0x00473dd0, message 0x39),
// as territory's bounce_trespassers does it in a game of one machine.
void mp_send_bounce_trespassers(MpObject* self, int32_t whose, int32_t from);

} // namespace ui

} // namespace civ3

