#pragma once

#include "civ3/ui/list_box.h"

namespace civ3::ui {

ListBox list_box_delete_thunk(Form form, uint32_t flags);
ListBox list_box_surface_delete(Surface surface, uint32_t flags);
ListBox list_box_part_delete(ListBoxBase part, uint32_t flags);
gaddr<ScrollBar> list_box_slot_18(Form form);
uint32_t list_box_slot_1c(Form form, uint32_t value);
uint32_t list_box_slot_58(Form form);
void list_box_slot_64(Form form, int32_t delta, int32_t x, int32_t y);
uint32_t list_box_slot_6c(Form form, int32_t x, int32_t y);
void list_box_slot_70(Form form, int32_t x, int32_t y);
void list_box_slot_74(Form form, int32_t x, int32_t y);
uint32_t list_box_slot_78(Form form, int32_t x, int32_t y);
uint32_t list_box_slot_84(Form form, int32_t x, int32_t y);
uint32_t list_box_slot_90(Form form, uint32_t key);
void list_box_slot_98(Form form, int32_t x, int32_t y);
uint32_t list_box_slot_9c(Form form, int32_t x, int32_t y);
uint32_t list_box_slot_e4(Form form, int32_t how, int32_t value);
void list_box_slot_e8(Form form, int32_t how, int32_t value);
uint32_t list_box_slot_f0(Form, uint32_t state);
int32_t list_box_part_attach(ListBoxBase part, Window parent, int32_t x, int32_t y, uint32_t flags);
uint32_t list_box_part_paint(ListBoxBase part);

} // namespace civ3::ui

