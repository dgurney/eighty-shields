#pragma once

#include "civ3/guest/native.h"
#include "civ3/guest/word.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/list_box.h"

namespace civ3::ui {

// The grid's form methods, of its form (ChoiceGrid::from_form).
Word choice_grid_paint(rc::Cpu& c, Form form);
uint32_t choice_grid_select_at(rc::Cpu& c, Form form, int32_t x, int32_t y);
uint32_t choice_grid_key(rc::Cpu& c, Form form, uint32_t key);
uint32_t choice_grid_refresh(rc::Cpu& c, Form form, uint32_t unused);
uint32_t choice_grid_press_78(rc::Cpu& c, Form self, int32_t x, int32_t y);
uint32_t choice_grid_press_7c(rc::Cpu& c, Form self, int32_t x, int32_t y);
uint32_t choice_grid_press_80(rc::Cpu& c, Form self, int32_t x, int32_t y);
uint32_t choice_grid_press_84(rc::Cpu& c, Form self, int32_t x, int32_t y);
uint32_t choice_grid_press_88(rc::Cpu& c, Form self, int32_t x, int32_t y);
uint32_t choice_grid_press_98(rc::Cpu& c, Form self, int32_t x, int32_t y);
uint32_t choice_grid_press_9c(rc::Cpu& c, Form self, int32_t x, int32_t y);
uint32_t engine_noop_2(rc::Cpu& c, gaddr<const void> unused_self, uint32_t unused_arg_0, uint32_t unused_arg_1);
// The vtables' thunks: `self` is the form past its vtordisp, or the list
// part past its own.
Word choice_grid_slot_58(rc::Cpu& c, Form self);
Word choice_grid_part_paint(rc::Cpu& c, ListBoxBase self);
uint32_t choice_grid_slot_6c(rc::Cpu& c, Form self, uint32_t x, uint32_t y);
uint32_t choice_grid_slot_74(rc::Cpu& c, Form self, int32_t x, int32_t y);
uint32_t choice_grid_slot_90(rc::Cpu& c, Form self, uint32_t key);
uint32_t choice_grid_slot_f0(rc::Cpu& c, Form self, uint32_t has_focus);

uint32_t choice_grid_slot_78(rc::Cpu& c, Form self, int32_t x, int32_t y);
uint32_t choice_grid_slot_7c(rc::Cpu& c, Form self, int32_t x, int32_t y);
uint32_t choice_grid_slot_80(rc::Cpu& c, Form self, int32_t x, int32_t y);
uint32_t choice_grid_slot_84(rc::Cpu& c, Form self, int32_t x, int32_t y);
uint32_t choice_grid_slot_88(rc::Cpu& c, Form self, int32_t x, int32_t y);
uint32_t choice_grid_slot_98(rc::Cpu& c, Form self, int32_t x, int32_t y);
uint32_t choice_grid_slot_9c(rc::Cpu& c, Form self, int32_t x, int32_t y);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::choice_grid_paint, choice_grid_paint);
CIV3_NATIVE(thiscall, civ3::ui::choice_grid_select_at, choice_grid_select_at);
CIV3_NATIVE(thiscall, civ3::ui::choice_grid_key, choice_grid_key);
CIV3_NATIVE(thiscall, civ3::ui::choice_grid_refresh, choice_grid_refresh);
CIV3_NATIVE(thiscall, civ3::ui::choice_grid_press_78, choice_grid_press_78);
CIV3_NATIVE(thiscall, civ3::ui::choice_grid_press_7c, choice_grid_press_7c);
CIV3_NATIVE(thiscall, civ3::ui::choice_grid_press_80, choice_grid_press_80);
CIV3_NATIVE(thiscall, civ3::ui::choice_grid_press_84, choice_grid_press_84);
CIV3_NATIVE(thiscall, civ3::ui::choice_grid_press_88, choice_grid_press_88);
CIV3_NATIVE(thiscall, civ3::ui::choice_grid_press_98, choice_grid_press_98);
CIV3_NATIVE(thiscall, civ3::ui::choice_grid_press_9c, choice_grid_press_9c);
CIV3_NATIVE(thiscall, civ3::ui::engine_noop_2, engine_noop_2);
CIV3_NATIVE(thiscall, civ3::ui::choice_grid_slot_58, choice_grid_slot_58);
CIV3_NATIVE(thiscall, civ3::ui::choice_grid_part_paint, choice_grid_part_paint);
CIV3_NATIVE(thiscall, civ3::ui::choice_grid_slot_6c, choice_grid_slot_6c);
CIV3_NATIVE(thiscall, civ3::ui::choice_grid_slot_74, choice_grid_slot_74);
CIV3_NATIVE(thiscall, civ3::ui::choice_grid_slot_90, choice_grid_slot_90);
CIV3_NATIVE(thiscall, civ3::ui::choice_grid_slot_f0, choice_grid_slot_f0);
CIV3_NATIVE(thiscall, civ3::ui::choice_grid_slot_78, choice_grid_slot_78);
CIV3_NATIVE(thiscall, civ3::ui::choice_grid_slot_7c, choice_grid_slot_7c);
CIV3_NATIVE(thiscall, civ3::ui::choice_grid_slot_80, choice_grid_slot_80);
CIV3_NATIVE(thiscall, civ3::ui::choice_grid_slot_84, choice_grid_slot_84);
CIV3_NATIVE(thiscall, civ3::ui::choice_grid_slot_88, choice_grid_slot_88);
CIV3_NATIVE(thiscall, civ3::ui::choice_grid_slot_98, choice_grid_slot_98);
CIV3_NATIVE(thiscall, civ3::ui::choice_grid_slot_9c, choice_grid_slot_9c);
