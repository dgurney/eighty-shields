#pragma once

#include "civ3/guest/word.h"
#include "civ3/ui/check_box.h"

namespace civ3::ui {

uint32_t check_box_press(Form self, int32_t x, int32_t y);
uint32_t check_box_key_down(Form self, uint32_t key);
uint32_t check_box_chosen(Form self, int32_t, int32_t);
// Both leave what their originals' paths leave in eax: a vbtable or a count,
// a vbtable or a place in the box.
Word check_box_paint(Form self);
uint32_t check_box_refresh(Form self, uint32_t);
Word check_box_mouse_move(Form self, int32_t x, int32_t y);
uint32_t check_box_forget_hover(Form self, int32_t, int32_t);
uint32_t check_box_draw_row(CheckBox box, int32_t row, uint32_t checked, uint32_t);

CheckBox check_box_delete(Form form, uint32_t flags);
CheckBox check_box_surface_delete(Surface surface, uint32_t flags);
CheckBox check_box_part_delete(ListBoxBase part, uint32_t flags);
Word check_box_slot_58(Form form);
Word check_box_slot_6c(Form form, int32_t x, int32_t y);
uint32_t check_box_slot_70(Form form, int32_t x, int32_t y);
uint32_t check_box_slot_78(Form form, int32_t x, int32_t y);
uint32_t check_box_slot_90(Form form, uint32_t key);
uint32_t check_box_slot_98(Form form, int32_t x, int32_t y);
uint32_t check_box_slot_f0(Form form, uint32_t state);
uint32_t check_box_part_attach(ListBoxBase part, Window parent, int32_t x, int32_t y, uint32_t flags);
Word check_box_part_paint(ListBoxBase part);

} // namespace civ3::ui

