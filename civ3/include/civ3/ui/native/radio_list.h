#pragma once

#include "civ3/ui/check_box.h"
#include "civ3/ui/radio_list.h"

namespace civ3::ui {

RadioList radio_list_construct(rc::Cpu& c, RadioList self, uint32_t most_derived);
uint32_t radio_list_reset(rc::Cpu& c, RadioList self);
uint32_t radio_list_attach(rc::Cpu& c, ListBoxBase part, Window parent, int32_t x, int32_t y, uint32_t flags);
uint32_t check_box_attach(rc::Cpu& c, ListBoxBase part, Window parent, int32_t x, int32_t y, uint32_t flags);
uint32_t radio_list_chosen(rc::Cpu& c, Form form, int32_t x, int32_t y);
uint32_t radio_list_refresh(rc::Cpu& c, Form form, uint32_t unused);
uint32_t radio_list_forget_hover(rc::Cpu& c, Form form, int32_t x, int32_t y);

RadioList radio_list_delete(rc::Cpu& c, Form form, uint32_t flags);
RadioList radio_list_surface_delete(rc::Cpu& c, Surface surface, uint32_t flags);
RadioList radio_list_part_delete(rc::Cpu& c, ListBoxBase part, uint32_t flags);
uint32_t radio_list_slot_58(rc::Cpu& c, Form form);
uint32_t radio_list_slot_6c(rc::Cpu& c, Form form, int32_t x, int32_t y);
uint32_t radio_list_slot_70(rc::Cpu& c, Form form, int32_t x, int32_t y);
uint32_t radio_list_slot_78(rc::Cpu& c, Form form, int32_t x, int32_t y);
uint32_t radio_list_slot_90(rc::Cpu& c, Form form, uint32_t key);
uint32_t radio_list_slot_98(rc::Cpu& c, Form form, int32_t x, int32_t y);
uint32_t radio_list_slot_f0(rc::Cpu& c, Form form, uint32_t state);
uint32_t radio_list_part_attach(rc::Cpu& c, ListBoxBase part, Window parent, int32_t x, int32_t y, uint32_t flags);
uint32_t radio_list_part_paint(rc::Cpu& c, ListBoxBase part);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::radio_list_construct, radio_list_construct);
CIV3_NATIVE(thiscall, civ3::ui::radio_list_attach, radio_list_attach);
CIV3_NATIVE(thiscall, civ3::ui::check_box_attach, check_box_attach);
CIV3_NATIVE(thiscall, civ3::ui::radio_list_chosen, radio_list_chosen);
CIV3_NATIVE(thiscall, civ3::ui::radio_list_refresh, radio_list_refresh);
CIV3_NATIVE(thiscall, civ3::ui::radio_list_forget_hover, radio_list_forget_hover);
CIV3_NATIVE(thiscall, civ3::ui::radio_list_reset, radio_list_reset);

CIV3_NATIVE(thiscall, civ3::ui::radio_list_delete, radio_list_delete);
CIV3_NATIVE(thiscall, civ3::ui::radio_list_surface_delete, radio_list_surface_delete);
CIV3_NATIVE(thiscall, civ3::ui::radio_list_part_delete, radio_list_part_delete);
CIV3_NATIVE(thiscall, civ3::ui::radio_list_slot_58, radio_list_slot_58);
CIV3_NATIVE(thiscall, civ3::ui::radio_list_slot_6c, radio_list_slot_6c);
CIV3_NATIVE(thiscall, civ3::ui::radio_list_slot_70, radio_list_slot_70);
CIV3_NATIVE(thiscall, civ3::ui::radio_list_slot_78, radio_list_slot_78);
CIV3_NATIVE(thiscall, civ3::ui::radio_list_slot_90, radio_list_slot_90);
CIV3_NATIVE(thiscall, civ3::ui::radio_list_slot_98, radio_list_slot_98);
CIV3_NATIVE(thiscall, civ3::ui::radio_list_slot_f0, radio_list_slot_f0);
CIV3_NATIVE(thiscall, civ3::ui::radio_list_part_attach, radio_list_part_attach);
CIV3_NATIVE(thiscall, civ3::ui::radio_list_part_paint, radio_list_part_paint);
