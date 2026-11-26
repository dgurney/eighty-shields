#pragma once

#include "civ3/guest/word.h"
#include "civ3/ui/check_box.h"

namespace civ3::ui {

uint32_t check_box_press(rc::Cpu& c, Form self, int32_t x, int32_t y);
uint32_t check_box_key_down(rc::Cpu& c, Form self, uint32_t key);
uint32_t check_box_chosen(rc::Cpu& c, Form self, int32_t, int32_t);
// Both leave what their originals' paths leave in eax: a vbtable or a count,
// a vbtable or a place in the box.
Word check_box_paint(rc::Cpu& c, Form self);
uint32_t check_box_refresh(rc::Cpu& c, Form self, uint32_t);
Word check_box_mouse_move(rc::Cpu& c, Form self, int32_t x, int32_t y);
uint32_t check_box_forget_hover(rc::Cpu& c, Form self, int32_t, int32_t);
uint32_t check_box_draw_row(rc::Cpu& c, CheckBox box, int32_t row, uint32_t checked, uint32_t);

CheckBox check_box_delete(rc::Cpu& c, Form form, uint32_t flags);
CheckBox check_box_surface_delete(rc::Cpu& c, Surface surface, uint32_t flags);
CheckBox check_box_part_delete(rc::Cpu& c, ListBoxBase part, uint32_t flags);
Word check_box_slot_58(rc::Cpu& c, Form form);
Word check_box_slot_6c(rc::Cpu& c, Form form, int32_t x, int32_t y);
uint32_t check_box_slot_70(rc::Cpu& c, Form form, int32_t x, int32_t y);
uint32_t check_box_slot_78(rc::Cpu& c, Form form, int32_t x, int32_t y);
uint32_t check_box_slot_90(rc::Cpu& c, Form form, uint32_t key);
uint32_t check_box_slot_98(rc::Cpu& c, Form form, int32_t x, int32_t y);
uint32_t check_box_slot_f0(rc::Cpu& c, Form form, uint32_t state);
uint32_t check_box_part_attach(rc::Cpu& c, ListBoxBase part, Window parent, int32_t x, int32_t y, uint32_t flags);
Word check_box_part_paint(rc::Cpu& c, ListBoxBase part);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::check_box_press, check_box_press);
CIV3_NATIVE(thiscall, civ3::ui::check_box_key_down, check_box_key_down);
CIV3_NATIVE(thiscall, civ3::ui::check_box_chosen, check_box_chosen);
CIV3_NATIVE(thiscall, civ3::ui::check_box_paint, check_box_paint);
CIV3_NATIVE(thiscall, civ3::ui::check_box_refresh, check_box_refresh);
CIV3_NATIVE(thiscall, civ3::ui::check_box_mouse_move, check_box_mouse_move);
CIV3_NATIVE(thiscall, civ3::ui::check_box_forget_hover, check_box_forget_hover);
CIV3_NATIVE(thiscall, civ3::ui::check_box_draw_row, check_box_draw_row);

CIV3_NATIVE(thiscall, civ3::ui::check_box_delete, check_box_delete);
CIV3_NATIVE(thiscall, civ3::ui::check_box_surface_delete, check_box_surface_delete);
CIV3_NATIVE(thiscall, civ3::ui::check_box_part_delete, check_box_part_delete);
CIV3_NATIVE(thiscall, civ3::ui::check_box_slot_58, check_box_slot_58);
CIV3_NATIVE(thiscall, civ3::ui::check_box_slot_6c, check_box_slot_6c);
CIV3_NATIVE(thiscall, civ3::ui::check_box_slot_70, check_box_slot_70);
CIV3_NATIVE(thiscall, civ3::ui::check_box_slot_78, check_box_slot_78);
CIV3_NATIVE(thiscall, civ3::ui::check_box_slot_90, check_box_slot_90);
CIV3_NATIVE(thiscall, civ3::ui::check_box_slot_98, check_box_slot_98);
CIV3_NATIVE(thiscall, civ3::ui::check_box_slot_f0, check_box_slot_f0);
CIV3_NATIVE(thiscall, civ3::ui::check_box_part_attach, check_box_part_attach);
CIV3_NATIVE(thiscall, civ3::ui::check_box_part_paint, check_box_part_paint);
