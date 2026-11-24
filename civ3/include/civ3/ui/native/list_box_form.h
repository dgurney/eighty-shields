#pragma once

#include "civ3/ui/list_box.h"

namespace civ3::ui {

ListBox list_box_delete_thunk(rc::Cpu& c, Form form, uint32_t flags);
ListBox list_box_surface_delete(rc::Cpu& c, Surface surface, uint32_t flags);
ListBox list_box_part_delete(rc::Cpu& c, ListBoxBase part, uint32_t flags);
gaddr<ScrollBar> list_box_slot_18(rc::Cpu& c, Form form);
uint32_t list_box_slot_1c(rc::Cpu& c, Form form, uint32_t value);
uint32_t list_box_slot_58(rc::Cpu& c, Form form);
void list_box_slot_64(rc::Cpu& c, Form form, int32_t delta, int32_t x, int32_t y);
uint32_t list_box_slot_6c(rc::Cpu& c, Form form, int32_t x, int32_t y);
void list_box_slot_70(rc::Cpu& c, Form form, int32_t x, int32_t y);
void list_box_slot_74(rc::Cpu& c, Form form, int32_t x, int32_t y);
uint32_t list_box_slot_78(rc::Cpu& c, Form form, int32_t x, int32_t y);
uint32_t list_box_slot_84(rc::Cpu& c, Form form, int32_t x, int32_t y);
uint32_t list_box_slot_90(rc::Cpu& c, Form form, uint32_t key);
void list_box_slot_98(rc::Cpu& c, Form form, int32_t x, int32_t y);
uint32_t list_box_slot_9c(rc::Cpu& c, Form form, int32_t x, int32_t y);
uint32_t list_box_slot_e4(rc::Cpu& c, Form form, int32_t how, int32_t value);
void list_box_slot_e8(rc::Cpu& c, Form form, int32_t how, int32_t value);
uint32_t list_box_slot_f0(rc::Cpu& c, Form, uint32_t state);
int32_t list_box_part_attach(rc::Cpu& c, ListBoxBase part, Window parent, int32_t x, int32_t y, uint32_t flags);
uint32_t list_box_part_paint(rc::Cpu& c, ListBoxBase part);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::list_box_delete_thunk, list_box_delete_thunk);
CIV3_NATIVE(thiscall, civ3::ui::list_box_surface_delete, list_box_surface_delete);
CIV3_NATIVE(thiscall, civ3::ui::list_box_part_delete, list_box_part_delete);
CIV3_NATIVE(thiscall, civ3::ui::list_box_slot_18, list_box_slot_18);
CIV3_NATIVE(thiscall, civ3::ui::list_box_slot_1c, list_box_slot_1c);
CIV3_NATIVE(thiscall, civ3::ui::list_box_slot_58, list_box_slot_58);
CIV3_NATIVE(thiscall, civ3::ui::list_box_slot_64, list_box_slot_64);
CIV3_NATIVE(thiscall, civ3::ui::list_box_slot_6c, list_box_slot_6c);
CIV3_NATIVE(thiscall, civ3::ui::list_box_slot_70, list_box_slot_70);
CIV3_NATIVE(thiscall, civ3::ui::list_box_slot_74, list_box_slot_74);
CIV3_NATIVE(thiscall, civ3::ui::list_box_slot_78, list_box_slot_78);
CIV3_NATIVE(thiscall, civ3::ui::list_box_slot_84, list_box_slot_84);
CIV3_NATIVE(thiscall, civ3::ui::list_box_slot_90, list_box_slot_90);
CIV3_NATIVE(thiscall, civ3::ui::list_box_slot_98, list_box_slot_98);
CIV3_NATIVE(thiscall, civ3::ui::list_box_slot_9c, list_box_slot_9c);
CIV3_NATIVE(thiscall, civ3::ui::list_box_slot_e4, list_box_slot_e4);
CIV3_NATIVE(thiscall, civ3::ui::list_box_slot_e8, list_box_slot_e8);
CIV3_NATIVE(thiscall, civ3::ui::list_box_slot_f0, list_box_slot_f0);
CIV3_NATIVE(thiscall, civ3::ui::list_box_part_attach, list_box_part_attach);
CIV3_NATIVE(thiscall, civ3::ui::list_box_part_paint, list_box_part_paint);
