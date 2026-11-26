#pragma once

#include "civ3/game/hall_of_fame.h"
#include "civ3/guest/native.h"

namespace civ3::game {

uint32_t campaign_entry_clear(rc::Cpu& c, civ3::CampaignEntry e);
uint32_t campaign_entry_record_size(rc::Cpu& c, civ3::CampaignEntry e);
uint32_t campaign_record_write(rc::Cpu& c, civ3::CampaignRecord r, gaddr<uint8_t> bytes);
uint32_t campaign_record_record_size(rc::Cpu& c, civ3::CampaignRecord r);
uint32_t campaign_record_clear(rc::Cpu& c, civ3::CampaignRecord r);

CampaignEntry campaign_entry_assign(rc::Cpu& c, CampaignEntry to, CampaignEntry from);
CampaignEntry campaign_entry_construct_copy(rc::Cpu& c, CampaignEntry to, CampaignEntry from);
void campaign_entries_destroy(rc::Cpu& c, CampaignEntries entries, gaddr<CampaignEntry> first, gaddr<CampaignEntry> last);
gaddr<CampaignEntry> campaign_entries_construct_range(rc::Cpu& c, CampaignEntries entries, gaddr<CampaignEntry> first, gaddr<CampaignEntry> last, gaddr<CampaignEntry> to);
void campaign_entries_construct_n(rc::Cpu& c, CampaignEntries entries, gaddr<CampaignEntry> to, uint32_t n, CampaignEntry value);
void campaign_entries_fill(rc::Cpu& c, gaddr<CampaignEntry> first, gaddr<CampaignEntry> last, CampaignEntry value);
gaddr<CampaignEntry> campaign_entries_copy_backward(rc::Cpu& c, gaddr<CampaignEntry> first, gaddr<CampaignEntry> last, gaddr<CampaignEntry> to);
gaddr<CampaignEntry> campaign_entries_copy(rc::Cpu& c, gaddr<CampaignEntry> first, gaddr<CampaignEntry> last, gaddr<CampaignEntry> to);
int32_t campaign_entries_size(rc::Cpu& c, CampaignEntries entries);
void campaign_entries_insert(rc::Cpu& c, CampaignEntries entries, gaddr<CampaignEntry> pos, uint32_t n, CampaignEntry value);
gaddr<CampaignEntry> campaign_entries_erase(rc::Cpu& c, CampaignEntries entries, gaddr<CampaignEntry> first, gaddr<CampaignEntry> last);
void campaign_entries_resize(rc::Cpu& c, CampaignEntries entries, uint32_t n, CampaignEntry value);
void campaign_entries_reset(rc::Cpu& c, CampaignEntries entries);
uint32_t campaign_entry_set_fourcc(rc::Cpu& c, CampaignEntry entry, gaddr<const char> text);
void campaign_entry_destruct(rc::Cpu& c, CampaignEntry entry);
uint32_t campaign_entry_write(rc::Cpu& c, CampaignEntry entry, gaddr<void> bytes);
uint32_t campaign_record_read(rc::Cpu& c, CampaignRecord record, gaddr<void> bytes);
CampaignRecord campaign_record_delete(rc::Cpu& c, CampaignRecord record, uint32_t flags);

} // namespace civ3::game

CIV3_NATIVE(thiscall, civ3::game::campaign_entry_clear, campaign_entry_clear);
CIV3_NATIVE(thiscall, civ3::game::campaign_entry_record_size, campaign_entry_record_size);
CIV3_NATIVE(thiscall, civ3::game::campaign_record_write, campaign_record_write);
CIV3_NATIVE(thiscall, civ3::game::campaign_record_record_size, campaign_record_record_size);
CIV3_NATIVE(thiscall, civ3::game::campaign_record_clear, campaign_record_clear);
CIV3_NATIVE(thiscall, civ3::game::campaign_entry_assign, campaign_entry_assign);
CIV3_NATIVE(cdecl, civ3::game::campaign_entry_construct_copy, campaign_entry_construct_copy);
CIV3_NATIVE(thiscall, civ3::game::campaign_entries_destroy, campaign_entries_destroy);
CIV3_NATIVE(thiscall, civ3::game::campaign_entries_construct_range, campaign_entries_construct_range);
CIV3_NATIVE(thiscall, civ3::game::campaign_entries_construct_n, campaign_entries_construct_n);
CIV3_NATIVE(cdecl, civ3::game::campaign_entries_fill, campaign_entries_fill);
CIV3_NATIVE(cdecl, civ3::game::campaign_entries_copy_backward, campaign_entries_copy_backward);
CIV3_NATIVE(cdecl, civ3::game::campaign_entries_copy, campaign_entries_copy);
CIV3_NATIVE(thiscall, civ3::game::campaign_entries_size, campaign_entries_size);
CIV3_NATIVE(thiscall, civ3::game::campaign_entries_insert, campaign_entries_insert);
CIV3_NATIVE(thiscall, civ3::game::campaign_entries_erase, campaign_entries_erase);
CIV3_NATIVE(thiscall, civ3::game::campaign_entries_resize, campaign_entries_resize);
CIV3_NATIVE(thiscall, civ3::game::campaign_entries_reset, campaign_entries_reset);
CIV3_NATIVE(thiscall, civ3::game::campaign_entry_set_fourcc, campaign_entry_set_fourcc);
CIV3_NATIVE(thiscall, civ3::game::campaign_entry_destruct, campaign_entry_destruct);
CIV3_NATIVE(thiscall, civ3::game::campaign_entry_write, campaign_entry_write);
CIV3_NATIVE(thiscall, civ3::game::campaign_record_read, campaign_record_read);
CIV3_NATIVE(thiscall, civ3::game::campaign_record_delete, campaign_record_delete);
