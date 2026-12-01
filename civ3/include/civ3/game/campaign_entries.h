#pragma once

#include "civ3/game/hall_of_fame.h"
#include "civ3/by_value.h"

namespace civ3::game {

void campaign_entries_fill(CampaignEntry* first, CampaignEntry* last, CampaignEntry* value);
CampaignEntry* campaign_entries_copy_backward(CampaignEntry* first, CampaignEntry* last, CampaignEntry* to);
CampaignEntry* campaign_entries_copy(CampaignEntry* first, CampaignEntry* last, CampaignEntry* to);

} // namespace civ3::game
