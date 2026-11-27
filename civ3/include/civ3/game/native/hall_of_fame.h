#pragma once

#include "civ3/game/hall_of_fame.h"
#include "civ3/guest/native.h"

namespace civ3::game {

CampaignEntry campaign_entry_delete(CampaignEntry entry, uint32_t flags);
uint32_t campaign_entry_read(civ3::CampaignEntry e, gaddr<uint8_t> bytes);

} // namespace civ3::game

