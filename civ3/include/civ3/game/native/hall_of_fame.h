#pragma once

#include "civ3/game/hall_of_fame.h"
#include "civ3/guest/native.h"

namespace civ3::game {

CampaignEntry campaign_entry_delete(rc::Cpu& c, CampaignEntry entry, uint32_t flags);
uint32_t campaign_entry_read(rc::Cpu& c, civ3::CampaignEntry e, gaddr<uint8_t> bytes);

} // namespace civ3::game

CIV3_NATIVE(thiscall, civ3::game::campaign_entry_read, campaign_entry_read);
CIV3_NATIVE(thiscall, civ3::game::campaign_entry_delete, campaign_entry_delete);
