#pragma once

#include "civ3/ui/list_box.h"

namespace civ3::ui {

gaddr<ScrollBar> popup_choices_parent_slot_20(rc::Cpu& c, Form entry);
uint32_t popup_choices_parent_slot_24(rc::Cpu& c, Form entry, uint32_t value);
uint32_t popup_choices_paint(rc::Cpu& c, Form entry);
uint32_t popup_choices_wheel(rc::Cpu& c, Form entry, int32_t delta, int32_t x, int32_t y);
uint32_t popup_choices_scroll(rc::Cpu& c, Form entry, int32_t how, int32_t value);
uint32_t popup_choices_mouse_move(rc::Cpu& c, Form entry, int32_t x, int32_t y);
uint32_t popup_choices_forget_hover(rc::Cpu& c, Form entry, int32_t x, int32_t y);
uint32_t popup_choices_parent_slot_74(rc::Cpu& c, Form entry, int32_t x, int32_t y);
uint32_t popup_choices_mouse_down(rc::Cpu& c, Form entry, int32_t x, int32_t y);
uint32_t popup_choices_key_down(rc::Cpu& c, Form entry, uint32_t key);
uint32_t popup_choices_chosen(rc::Cpu& c, Form entry, int32_t x, int32_t y);
uint32_t popup_choices_press_7c(rc::Cpu& c, Form entry, int32_t x, int32_t y);
uint32_t popup_choices_press_80(rc::Cpu& c, Form entry, int32_t x, int32_t y);
uint32_t popup_choices_press_84(rc::Cpu& c, Form entry, int32_t x, int32_t y);
uint32_t popup_choices_press_88(rc::Cpu& c, Form entry, int32_t x, int32_t y);
uint32_t popup_choices_press_9c(rc::Cpu& c, Form entry, int32_t x, int32_t y);
uint32_t popup_choices_refresh(rc::Cpu& c, Form entry, uint32_t state);
uint32_t popup_choices_focus_next(rc::Cpu& c, Form entry);
uint32_t popup_choices_attach(rc::Cpu& c, ListBoxBase entry, Window parent, int32_t x, int32_t y, uint32_t flags);
gaddr<ScrollBar> popup_choices_slot_18(rc::Cpu& c, Form entry);
uint32_t popup_choices_slot_1c(rc::Cpu& c, Form entry, uint32_t value);
uint32_t popup_choices_slot_58(rc::Cpu& c, Form entry);
uint32_t popup_choices_slot_64(rc::Cpu& c, Form entry, int32_t delta, int32_t x, int32_t y);
uint32_t popup_choices_slot_6c(rc::Cpu& c, Form entry, int32_t x, int32_t y);
uint32_t popup_choices_slot_70(rc::Cpu& c, Form entry, int32_t x, int32_t y);
uint32_t popup_choices_slot_74(rc::Cpu& c, Form entry, int32_t x, int32_t y);
uint32_t popup_choices_slot_78(rc::Cpu& c, Form entry, int32_t x, int32_t y);
uint32_t popup_choices_slot_7c(rc::Cpu& c, Form entry, int32_t x, int32_t y);
uint32_t popup_choices_slot_80(rc::Cpu& c, Form entry, int32_t x, int32_t y);
uint32_t popup_choices_slot_84(rc::Cpu& c, Form entry, int32_t x, int32_t y);
uint32_t popup_choices_slot_88(rc::Cpu& c, Form entry, int32_t x, int32_t y);
uint32_t popup_choices_slot_90(rc::Cpu& c, Form entry, uint32_t key);
uint32_t popup_choices_slot_98(rc::Cpu& c, Form entry, int32_t x, int32_t y);
uint32_t popup_choices_slot_9c(rc::Cpu& c, Form entry, int32_t x, int32_t y);
uint32_t popup_choices_slot_e4(rc::Cpu& c, Form entry, int32_t how, int32_t value);
uint32_t popup_choices_slot_f0(rc::Cpu& c, Form entry, uint32_t state);
uint32_t popup_choices_slot_12c(rc::Cpu& c, Form entry);
uint32_t popup_choices_part_paint(rc::Cpu& c, ListBoxBase part);
uint32_t popup_choices_part_attach(rc::Cpu& c, ListBoxBase part, Window parent, int32_t x, int32_t y, uint32_t flags);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::popup_choices_parent_slot_20, popup_choices_parent_slot_20);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_parent_slot_24, popup_choices_parent_slot_24);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_paint, popup_choices_paint);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_wheel, popup_choices_wheel);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_scroll, popup_choices_scroll);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_mouse_move, popup_choices_mouse_move);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_forget_hover, popup_choices_forget_hover);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_parent_slot_74, popup_choices_parent_slot_74);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_mouse_down, popup_choices_mouse_down);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_key_down, popup_choices_key_down);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_chosen, popup_choices_chosen);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_press_7c, popup_choices_press_7c);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_press_80, popup_choices_press_80);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_press_84, popup_choices_press_84);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_press_88, popup_choices_press_88);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_press_9c, popup_choices_press_9c);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_refresh, popup_choices_refresh);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_focus_next, popup_choices_focus_next);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_attach, popup_choices_attach);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_slot_18, popup_choices_slot_18);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_slot_1c, popup_choices_slot_1c);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_slot_58, popup_choices_slot_58);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_slot_64, popup_choices_slot_64);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_slot_6c, popup_choices_slot_6c);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_slot_70, popup_choices_slot_70);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_slot_74, popup_choices_slot_74);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_slot_78, popup_choices_slot_78);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_slot_7c, popup_choices_slot_7c);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_slot_80, popup_choices_slot_80);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_slot_84, popup_choices_slot_84);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_slot_88, popup_choices_slot_88);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_slot_90, popup_choices_slot_90);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_slot_98, popup_choices_slot_98);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_slot_9c, popup_choices_slot_9c);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_slot_e4, popup_choices_slot_e4);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_slot_f0, popup_choices_slot_f0);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_slot_12c, popup_choices_slot_12c);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_part_paint, popup_choices_part_paint);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_part_attach, popup_choices_part_attach);
