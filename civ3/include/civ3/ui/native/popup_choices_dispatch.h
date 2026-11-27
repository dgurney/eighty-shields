#pragma once

#include "civ3/ui/list_box.h"

namespace civ3::ui {

gaddr<ScrollBar> popup_choices_parent_slot_20(Form entry);
uint32_t popup_choices_parent_slot_24(Form entry, uint32_t value);
Word popup_choices_paint(Form entry);
uint32_t popup_choices_wheel(Form entry, int32_t delta, int32_t x, int32_t y);
uint32_t popup_choices_scroll(Form entry, int32_t how, int32_t value);
Word popup_choices_mouse_move(Form entry, int32_t x, int32_t y);
uint32_t popup_choices_forget_hover(Form entry, int32_t x, int32_t y);
uint32_t popup_choices_parent_slot_74(Form entry, int32_t x, int32_t y);
uint32_t popup_choices_mouse_down(Form entry, int32_t x, int32_t y);
uint32_t popup_choices_key_down(Form entry, uint32_t key);
uint32_t popup_choices_chosen(Form entry, int32_t x, int32_t y);
uint32_t popup_choices_press_7c(Form entry, int32_t x, int32_t y);
uint32_t popup_choices_press_80(Form entry, int32_t x, int32_t y);
uint32_t popup_choices_press_84(Form entry, int32_t x, int32_t y);
uint32_t popup_choices_press_88(Form entry, int32_t x, int32_t y);
uint32_t popup_choices_press_9c(Form entry, int32_t x, int32_t y);
uint32_t popup_choices_refresh(Form entry, uint32_t state);
uint32_t popup_choices_focus_next(Form entry);
uint32_t popup_choices_attach(ListBoxBase entry, Window parent, int32_t x, int32_t y, uint32_t flags);
gaddr<ScrollBar> popup_choices_slot_18(Form entry);
uint32_t popup_choices_slot_1c(Form entry, uint32_t value);
Word popup_choices_slot_58(Form entry);
uint32_t popup_choices_slot_64(Form entry, int32_t delta, int32_t x, int32_t y);
Word popup_choices_slot_6c(Form entry, int32_t x, int32_t y);
uint32_t popup_choices_slot_70(Form entry, int32_t x, int32_t y);
uint32_t popup_choices_slot_74(Form entry, int32_t x, int32_t y);
uint32_t popup_choices_slot_78(Form entry, int32_t x, int32_t y);
uint32_t popup_choices_slot_7c(Form entry, int32_t x, int32_t y);
uint32_t popup_choices_slot_80(Form entry, int32_t x, int32_t y);
uint32_t popup_choices_slot_84(Form entry, int32_t x, int32_t y);
uint32_t popup_choices_slot_88(Form entry, int32_t x, int32_t y);
uint32_t popup_choices_slot_90(Form entry, uint32_t key);
uint32_t popup_choices_slot_98(Form entry, int32_t x, int32_t y);
uint32_t popup_choices_slot_9c(Form entry, int32_t x, int32_t y);
uint32_t popup_choices_slot_e4(Form entry, int32_t how, int32_t value);
uint32_t popup_choices_slot_f0(Form entry, uint32_t state);
uint32_t popup_choices_slot_12c(Form entry);
Word popup_choices_part_paint(ListBoxBase part);
uint32_t popup_choices_part_attach(ListBoxBase part, Window parent, int32_t x, int32_t y, uint32_t flags);

} // namespace civ3::ui

