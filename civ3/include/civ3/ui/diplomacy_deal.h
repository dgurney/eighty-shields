// The diplomacy screen's deals (civ3/ui/diplomacy_deal.cpp): the AI's
// answers to what the player asks and proposes on the screen, the deal
// made, and the foreign advisor's word on trade.
#pragma once

#include "civ3/game/player.h"
#include "civ3/guest/native.h"
#include "civ3/ui/diplomacy_form.h"

namespace civ3::ui {

// Whether its capital and q's are on one landmass (0x00501390); not
// without both.
bool player_capitals_share_landmass(Player* p, int32_t q);

// A network game's message of peace between two players' alliances
// (0x00476040, kind 0x72), on the network object.
void mp_send_alliance_peace(MpObject* self, int32_t from, int32_t to);

} // namespace civ3::ui

