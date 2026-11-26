#pragma once

#include "civ3/guest/native.h"

#include "civ3/ui/popup.h"

namespace civ3::ui {

uint32_t popup_none_shown(rc::Cpu& c, Popup self);
uint32_t popup_defaults_init(rc::Cpu& c);
void popup_defaults_release(rc::Cpu& c);
uint32_t script_set_path(rc::Cpu& c, gaddr<const char> path);
Popup popup_new(rc::Cpu& c);
uint32_t popup_take_answer(rc::Cpu& c, Popup popup, uint32_t unused_arg_0);
uint32_t popup_answer_running(rc::Cpu& c);
uint32_t popup_set_ok_text(rc::Cpu& c, gaddr<const char> text);
uint32_t popup_set_cancel_text(rc::Cpu& c, gaddr<const char> text);
uint32_t popup_movable2(rc::Cpu& c, civ3::Popup self, uint32_t unused_arg_0, uint32_t unused_arg_1);
uint32_t popup_movable1(rc::Cpu& c, civ3::Popup self, uint32_t unused_arg_0);

uint32_t popup_set_ok_button_text(rc::Cpu& c, Popup p, gaddr<const char> text);

uint32_t popup_set_cancel_button_text(rc::Cpu& c, Popup p, gaddr<const char> text);

uint32_t popup_set_ok_tooltip(rc::Cpu& c, Popup p, gaddr<const char> text);

uint32_t popup_set_cancel_tooltip(rc::Cpu& c, Popup p, gaddr<const char> text);

uint32_t popup_set_title(rc::Cpu& c, Popup p, gaddr<const char> text);

uint32_t popup_add_script_button(rc::Cpu& c, Popup p, gaddr<const char> text);

uint32_t popup_set_choice_spacing(rc::Cpu& c, Popup p, int32_t value);

uint32_t popup_set_choice_height(rc::Cpu& c, Popup p, int32_t value);

uint32_t popup_set_position(rc::Cpu& c, Popup p, int32_t x, int32_t y);

uint32_t popup_set_checked(rc::Cpu& c, Popup p, uint32_t checked);

uint32_t popup_checked(rc::Cpu& c, Popup p);

uint32_t popup_set_default_fonts(rc::Cpu& c, DrawingFont main, gaddr<DrawingFont> second, gaddr<DrawingFont> third, gaddr<DrawingFont> fourth);

uint32_t popup_set_heading_fonts(rc::Cpu& c, DrawingFont main, gaddr<DrawingFont> second, gaddr<DrawingFont> third);

uint32_t popup_hit_test(rc::Cpu& c, Popup p, int32_t x, int32_t y);

Sprite popup_set_choices_radio_sprites(rc::Cpu& c, Popup p, Sprite first, Sprite second, Sprite third);

uint32_t popup_set_choices_word_14e0(rc::Cpu& c, Popup p, uint32_t value);

uint32_t popup_set_choices_word_14e4(rc::Cpu& c, Popup p, uint32_t value);

uint32_t popup_set_owner(rc::Cpu& c, gaddr<Window> window, int32_t x, int32_t y, int32_t width, int32_t height);

uint32_t popup_click_region(rc::Cpu& c, Popup p, int32_t x, int32_t y);

uint32_t popup_answer(rc::Cpu& c, Popup popup, int32_t id);

uint32_t popup_draw_picture(rc::Cpu& c, Popup popup, int32_t part);

uint32_t list_part_set_flag1(rc::Cpu& c, ListBoxBase list, uint32_t enabled);

uint32_t list_part_set_flag2(rc::Cpu& c, ListBoxBase list, uint32_t enabled);

uint32_t popup_set_text_style0(rc::Cpu& c, uint32_t color, uint32_t shadow, uint32_t dx, uint32_t dy);

uint32_t popup_set_text_style1(rc::Cpu& c, uint32_t color, uint32_t shadow, uint32_t dx, uint32_t dy);

uint32_t popup_set_text_style2(rc::Cpu& c, uint32_t color, uint32_t shadow, uint32_t dx, uint32_t dy);

uint32_t popup_set_text_style3(rc::Cpu& c, uint32_t color, uint32_t shadow, uint32_t dx, uint32_t dy);

uint32_t popup_set_button_style0(rc::Cpu& c, uint32_t color, uint32_t shadow, uint32_t dx, uint32_t dy);

uint32_t popup_set_button_style1(rc::Cpu& c, uint32_t color, uint32_t shadow, uint32_t dx, uint32_t dy);

uint32_t popup_set_button_style2(rc::Cpu& c, uint32_t color, uint32_t shadow, uint32_t dx, uint32_t dy);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::popup_none_shown, popup_none_shown);
CIV3_NATIVE(cdecl, civ3::ui::popup_defaults_init, popup_defaults_init);
CIV3_NATIVE(cdecl, civ3::ui::popup_defaults_release, popup_defaults_release);
CIV3_NATIVE(cdecl, civ3::ui::script_set_path, script_set_path);
CIV3_NATIVE(cdecl, civ3::ui::popup_new, popup_new);
CIV3_NATIVE(thiscall, civ3::ui::popup_take_answer, popup_take_answer);
CIV3_NATIVE(cdecl, civ3::ui::popup_answer_running, popup_answer_running);
CIV3_NATIVE(cdecl, civ3::ui::popup_set_ok_text, popup_set_ok_text);
CIV3_NATIVE(cdecl, civ3::ui::popup_set_cancel_text, popup_set_cancel_text);
CIV3_NATIVE(thiscall, civ3::ui::popup_movable2, popup_movable2);
CIV3_NATIVE(thiscall, civ3::ui::popup_movable1, popup_movable1);
CIV3_NATIVE(thiscall, civ3::ui::popup_set_ok_button_text, popup_set_ok_button_text);
CIV3_NATIVE(thiscall, civ3::ui::popup_set_cancel_button_text, popup_set_cancel_button_text);
CIV3_NATIVE(thiscall, civ3::ui::popup_set_ok_tooltip, popup_set_ok_tooltip);
CIV3_NATIVE(thiscall, civ3::ui::popup_set_cancel_tooltip, popup_set_cancel_tooltip);
CIV3_NATIVE(thiscall, civ3::ui::popup_set_title, popup_set_title);
CIV3_NATIVE(thiscall, civ3::ui::popup_add_script_button, popup_add_script_button);
CIV3_NATIVE(thiscall, civ3::ui::popup_set_choice_spacing, popup_set_choice_spacing);
CIV3_NATIVE(thiscall, civ3::ui::popup_set_choice_height, popup_set_choice_height);
CIV3_NATIVE(thiscall, civ3::ui::popup_set_position, popup_set_position);
CIV3_NATIVE(thiscall, civ3::ui::popup_set_checked, popup_set_checked);
CIV3_NATIVE(thiscall, civ3::ui::popup_checked, popup_checked);
CIV3_NATIVE(cdecl, civ3::ui::popup_set_default_fonts, popup_set_default_fonts);
CIV3_NATIVE(cdecl, civ3::ui::popup_set_heading_fonts, popup_set_heading_fonts);
CIV3_NATIVE(thiscall, civ3::ui::popup_hit_test, popup_hit_test);
CIV3_NATIVE(thiscall, civ3::ui::popup_set_choices_radio_sprites, popup_set_choices_radio_sprites);
CIV3_NATIVE(thiscall, civ3::ui::popup_set_choices_word_14e0, popup_set_choices_word_14e0);
CIV3_NATIVE(thiscall, civ3::ui::popup_set_choices_word_14e4, popup_set_choices_word_14e4);
CIV3_NATIVE(cdecl, civ3::ui::popup_set_owner, popup_set_owner);
CIV3_NATIVE(thiscall, civ3::ui::popup_click_region, popup_click_region);
CIV3_NATIVE(thiscall, civ3::ui::popup_answer, popup_answer);
CIV3_NATIVE(thiscall, civ3::ui::popup_draw_picture, popup_draw_picture);
CIV3_NATIVE(thiscall, civ3::ui::list_part_set_flag1, list_part_set_flag1);
CIV3_NATIVE(thiscall, civ3::ui::list_part_set_flag2, list_part_set_flag2);
CIV3_NATIVE(cdecl, civ3::ui::popup_set_text_style0, popup_set_text_style0);
CIV3_NATIVE(cdecl, civ3::ui::popup_set_text_style1, popup_set_text_style1);
CIV3_NATIVE(cdecl, civ3::ui::popup_set_text_style2, popup_set_text_style2);
CIV3_NATIVE(cdecl, civ3::ui::popup_set_text_style3, popup_set_text_style3);
CIV3_NATIVE(cdecl, civ3::ui::popup_set_button_style0, popup_set_button_style0);
CIV3_NATIVE(cdecl, civ3::ui::popup_set_button_style1, popup_set_button_style1);
CIV3_NATIVE(cdecl, civ3::ui::popup_set_button_style2, popup_set_button_style2);
