#pragma once

#include "civ3/game/hall_of_fame.h"
#include "civ3/guest/native.h"

namespace civ3::game {

CampaignEntry* campaign_entry_construct_copy(CampaignEntry* to, CampaignEntry* from);
CampaignEntry* campaign_entries_construct_range(CampaignEntries* entries, CampaignEntry* first, CampaignEntry* last, CampaignEntry* to);
void campaign_entries_construct_n(CampaignEntries* entries, CampaignEntry* to, uint32_t n, CampaignEntry* value);
void campaign_entries_fill(CampaignEntry* first, CampaignEntry* last, CampaignEntry* value);
CampaignEntry* campaign_entries_copy_backward(CampaignEntry* first, CampaignEntry* last, CampaignEntry* to);
CampaignEntry* campaign_entries_copy(CampaignEntry* first, CampaignEntry* last, CampaignEntry* to);

} // namespace civ3::game
