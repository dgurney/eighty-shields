#pragma once

#include "civ3/game/hall_of_fame.h"
#include "civ3/guest/native.h"

namespace civ3::game {

uint32_t campaign_entry_clear(civ3::CampaignEntry e);
uint32_t campaign_entry_record_size(civ3::CampaignEntry e);
uint32_t campaign_record_write(civ3::CampaignRecord r, gaddr<uint8_t> bytes);
uint32_t campaign_record_record_size(civ3::CampaignRecord r);
uint32_t campaign_record_clear(civ3::CampaignRecord r);

CampaignEntry campaign_entry_assign(CampaignEntry to, CampaignEntry from);
CampaignEntry campaign_entry_construct_copy(CampaignEntry to, CampaignEntry from);
void campaign_entries_destroy(CampaignEntries entries, gaddr<CampaignEntry> first, gaddr<CampaignEntry> last);
gaddr<CampaignEntry> campaign_entries_construct_range(CampaignEntries entries, gaddr<CampaignEntry> first, gaddr<CampaignEntry> last, gaddr<CampaignEntry> to);
void campaign_entries_construct_n(CampaignEntries entries, gaddr<CampaignEntry> to, uint32_t n, CampaignEntry value);
void campaign_entries_fill(gaddr<CampaignEntry> first, gaddr<CampaignEntry> last, CampaignEntry value);
gaddr<CampaignEntry> campaign_entries_copy_backward(gaddr<CampaignEntry> first, gaddr<CampaignEntry> last, gaddr<CampaignEntry> to);
gaddr<CampaignEntry> campaign_entries_copy(gaddr<CampaignEntry> first, gaddr<CampaignEntry> last, gaddr<CampaignEntry> to);
int32_t campaign_entries_size(CampaignEntries entries);
void campaign_entries_insert(CampaignEntries entries, gaddr<CampaignEntry> pos, uint32_t n, CampaignEntry value);
gaddr<CampaignEntry> campaign_entries_erase(CampaignEntries entries, gaddr<CampaignEntry> first, gaddr<CampaignEntry> last);
void campaign_entries_resize(CampaignEntries entries, uint32_t n, CampaignEntry value);
void campaign_entries_reset(CampaignEntries entries);
uint32_t campaign_entry_set_fourcc(CampaignEntry entry, gaddr<const char> text);
void campaign_entry_destruct(CampaignEntry entry);
uint32_t campaign_entry_write(CampaignEntry entry, gaddr<void> bytes);
uint32_t campaign_record_read(CampaignRecord record, gaddr<void> bytes);
CampaignRecord campaign_record_delete(CampaignRecord record, uint32_t flags);

} // namespace civ3::game

