#pragma once

#include "civ3/guest/native.h"
#include "civ3/guest/word.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/list_box.h"

namespace civ3::ui {

// The grid's form methods, of its form (ChoiceGrid::from_form).
Word choice_grid_paint(Form form);
uint32_t choice_grid_select_at(Form form, int32_t x, int32_t y);
uint32_t choice_grid_key(Form form, uint32_t key);
uint32_t choice_grid_refresh(Form form, uint32_t unused);
uint32_t choice_grid_press_78(Form self, int32_t x, int32_t y);
uint32_t choice_grid_press_7c(Form self, int32_t x, int32_t y);
uint32_t choice_grid_press_80(Form self, int32_t x, int32_t y);
uint32_t choice_grid_press_84(Form self, int32_t x, int32_t y);
uint32_t choice_grid_press_88(Form self, int32_t x, int32_t y);
uint32_t choice_grid_press_98(Form self, int32_t x, int32_t y);
uint32_t choice_grid_press_9c(Form self, int32_t x, int32_t y);
uint32_t engine_noop_2(gaddr<const void> unused_self, uint32_t unused_arg_0, uint32_t unused_arg_1);
// The vtables' thunks: `self` is the form past its vtordisp, or the list
// part past its own.
Word choice_grid_slot_58(Form self);
Word choice_grid_part_paint(ListBoxBase self);
uint32_t choice_grid_slot_6c(Form self, uint32_t x, uint32_t y);
uint32_t choice_grid_slot_74(Form self, int32_t x, int32_t y);
uint32_t choice_grid_slot_90(Form self, uint32_t key);
uint32_t choice_grid_slot_f0(Form self, uint32_t has_focus);

uint32_t choice_grid_slot_78(Form self, int32_t x, int32_t y);
uint32_t choice_grid_slot_7c(Form self, int32_t x, int32_t y);
uint32_t choice_grid_slot_80(Form self, int32_t x, int32_t y);
uint32_t choice_grid_slot_84(Form self, int32_t x, int32_t y);
uint32_t choice_grid_slot_88(Form self, int32_t x, int32_t y);
uint32_t choice_grid_slot_98(Form self, int32_t x, int32_t y);
uint32_t choice_grid_slot_9c(Form self, int32_t x, int32_t y);

} // namespace civ3::ui

