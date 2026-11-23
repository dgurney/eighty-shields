// The diplomacy screen's deals (civ3/ui/diplomacy_deal.cpp): the AI's
// answers to what the player asks and proposes on the screen, the deal
// made, and the foreign advisor's word on trade.
#pragma once

#include "civ3/game/player.h"
#include "civ3/guest/native.h"
#include "civ3/ui/diplomacy_form.h"

namespace civ3::ui {

// The player asks for peace (0x00516e80): the AI's peace as it offers it
// (its words 0x18, the screen showing its proposal unless trading), else
// its terms for peace (0x15, as a proposal to accept or refuse), each with
// what can be traded and the player's choices anew and the leader's mood
// up; or its refusal (0x19), after which the player cannot ask again
// [guess], with the mood down.
void diplomacy_form_ask_peace(rc::Cpu& c, DiplomacyForm self);

// The deal on the table made (0x005171f0): `counted`, each side's count of
// trades with the other raised; the two sides' offers applied to both
// players (in a network game sent, as copies of at most 0x264 items a
// side); with peace among the other's offers, peace between the alliances
// (player_make_alliance_peace); the offers deleted and, unless peace was
// offered, the two's deals in progress ended; then what can be traded
// anew, for an AI the player's choices and the leader's mood up, and the
// message log refreshed.
void diplomacy_form_accept_deal(rc::Cpu& c, DiplomacyForm self, bool counted);

// The player's proposal put to the AI (0x00517610), a demand (`how` 0), a
// trade (1) or a gift (2), by its answer to the deal (slot 0x94). Accepted:
// a gift's value counted in its relations; its words (0x22 to a demand,
// 0x23 to a gift, else the answer) and the deal made, counted for a trade.
// A demand refused that it yields to (player_would_yield_to_demand) is
// accepted so, with its relations' count of that; one it does not yield to
// counts there too and gets 0x29; anything else refused gets the answer
// as its words, about the third player the answer names. A refusal turns
// the leader's mood down.
void diplomacy_form_propose_deal(rc::Cpu& c, DiplomacyForm self, int32_t how);

// The foreign advisor's word on trade with the other party (0x00517ee0),
// into the advisors' words: none at war; DIPLOADVICETRADE_OUREMBARGO or
// _THEIREMBARGO where one has an embargo against the other; none with a
// trade route to it; else _LAND or _WATER by whether the capitals share a
// landmass.
void diplomacy_form_advise_trade(rc::Cpu& c, DiplomacyForm self);

// Whether its capital and q's are on one landmass (0x00501390); not
// without both.
bool player_capitals_share_landmass(rc::Cpu& c, Player p, int32_t q);

// A network game's message of peace between two players' alliances
// (0x00476040, kind 0x72), on the network object.
void mp_send_alliance_peace(rc::Cpu& c, uint32_t self, int32_t from, int32_t to);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_ask_peace, diplomacy_form_ask_peace);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_accept_deal, diplomacy_form_accept_deal);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_propose_deal, diplomacy_form_propose_deal);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_advise_trade, diplomacy_form_advise_trade);
CIV3_NATIVE(thiscall, civ3::ui::player_capitals_share_landmass, player_capitals_share_landmass);
CIV3_NATIVE(thiscall, civ3::ui::mp_send_alliance_peace, mp_send_alliance_peace);
