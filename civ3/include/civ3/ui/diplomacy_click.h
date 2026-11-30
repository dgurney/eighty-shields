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

// A click on the screen (0x00507600, its slot 0x74; C3X's
// DiploForm_handle_left_click), at (x, y) of its 1024 by 768:
// - on one of the player's choices of what to say, with an AI: what the
//   choice does (the AI's answer and proposals, the deal made, war, the
//   screen left), with the popups that ask before a war;
// - on a row of a side's list of what can be traded, while a deal is being
//   made: a category opened or shut, or an item put on the table (gold
//   after the popup that asks how much; a treaty, an alliance or an
//   embargo on both sides);
// - on one of the screen's 16 boxes: the table cleared, the new deal or
//   the deals in force shown, the lists and the table scrolled, an offer
//   taken off the table, a deal in force ended to be made anew, the
//   advisor asked, and in a game of several people the deal accepted and
//   the screen left.
// Then, in a network game with a person, a click on the three radio
// buttons sends the expression chosen [guess]; and the screen is painted.
void diplomacy_form_handle_left_click(DiplomacyForm* self, int32_t x, int32_t y);

// The screen's window run (0x0050d810): its slot 0x110 with `flags`, 0
// and `a`; its result.
uint32_t diplomacy_form_run(DiplomacyForm* self, uint32_t flags, uint32_t a);

// Whether the other party is played by a person (0x0051cad0).
bool diplomacy_form_other_is_person(DiplomacyForm* self);

// A sprite's width and height as cut (0x00510710, 0x00510720).
int32_t sprite_width(Sprite* self);
int32_t sprite_height(Sprite* self);

// Whether the game is an offline (hotseat) game of several people
// (0x0051c7f0).
uint8_t game_is_offline_mp(Game* self);

// The player whose screen the main screen is (0x0051cac0).
int32_t main_screen_player(MainScreen* self);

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

