#pragma once

#include "civ3/ui/check_box.h"
#include "civ3/ui/radio_list.h"

namespace civ3::ui {

RadioList radio_list_construct(RadioList self, uint32_t most_derived);
uint32_t radio_list_reset(RadioList self);
uint32_t radio_list_attach(ListBoxBase part, Window parent, int32_t x, int32_t y, uint32_t flags);
uint32_t check_box_attach(ListBoxBase part, Window parent, int32_t x, int32_t y, uint32_t flags);
uint32_t radio_list_chosen(Form form, int32_t x, int32_t y);
uint32_t radio_list_refresh(Form form, uint32_t unused);
uint32_t radio_list_forget_hover(Form form, int32_t x, int32_t y);

RadioList radio_list_delete(Form form, uint32_t flags);
RadioList radio_list_surface_delete(Surface surface, uint32_t flags);
RadioList radio_list_part_delete(ListBoxBase part, uint32_t flags);
uint32_t radio_list_slot_58(Form form);
uint32_t radio_list_slot_6c(Form form, int32_t x, int32_t y);
uint32_t radio_list_slot_70(Form form, int32_t x, int32_t y);
uint32_t radio_list_slot_78(Form form, int32_t x, int32_t y);
uint32_t radio_list_slot_90(Form form, uint32_t key);
uint32_t radio_list_slot_98(Form form, int32_t x, int32_t y);
uint32_t radio_list_slot_f0(Form form, uint32_t state);
uint32_t radio_list_part_attach(ListBoxBase part, Window parent, int32_t x, int32_t y, uint32_t flags);
uint32_t radio_list_part_paint(ListBoxBase part);

} // namespace civ3::ui

