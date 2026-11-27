#pragma once

#include "civ3/guest/native.h"

#include "civ3/ui/popup.h"

namespace civ3::ui {

uint32_t popup_none_shown(Popup self);
uint32_t popup_defaults_init();
void popup_defaults_release();
uint32_t script_set_path(gaddr<const char> path);
Popup popup_new();
uint32_t popup_take_answer(Popup popup, uint32_t unused_arg_0);
uint32_t popup_answer_running();
uint32_t popup_set_ok_text(gaddr<const char> text);
uint32_t popup_set_cancel_text(gaddr<const char> text);
uint32_t popup_movable2(civ3::Popup self, uint32_t unused_arg_0, uint32_t unused_arg_1);
uint32_t popup_movable1(civ3::Popup self, uint32_t unused_arg_0);

uint32_t popup_set_ok_button_text(Popup p, gaddr<const char> text);

uint32_t popup_set_cancel_button_text(Popup p, gaddr<const char> text);

uint32_t popup_set_ok_tooltip(Popup p, gaddr<const char> text);

uint32_t popup_set_cancel_tooltip(Popup p, gaddr<const char> text);

uint32_t popup_set_title(Popup p, gaddr<const char> text);

uint32_t popup_add_script_button(Popup p, gaddr<const char> text);

uint32_t popup_set_choice_spacing(Popup p, int32_t value);

uint32_t popup_set_choice_height(Popup p, int32_t value);

uint32_t popup_set_position(Popup p, int32_t x, int32_t y);

uint32_t popup_set_checked(Popup p, uint32_t checked);

uint32_t popup_checked(Popup p);

uint32_t popup_set_default_fonts(DrawingFont main, gaddr<DrawingFont> second, gaddr<DrawingFont> third, gaddr<DrawingFont> fourth);

uint32_t popup_set_heading_fonts(DrawingFont main, gaddr<DrawingFont> second, gaddr<DrawingFont> third);

uint32_t popup_hit_test(Popup p, int32_t x, int32_t y);

Sprite popup_set_choices_radio_sprites(Popup p, Sprite first, Sprite second, Sprite third);

uint32_t popup_set_choices_word_14e0(Popup p, uint32_t value);

uint32_t popup_set_choices_word_14e4(Popup p, uint32_t value);

uint32_t popup_set_owner(gaddr<Window> window, int32_t x, int32_t y, int32_t width, int32_t height);

uint32_t popup_click_region(Popup p, int32_t x, int32_t y);

uint32_t popup_answer(Popup popup, int32_t id);

uint32_t popup_draw_picture(Popup popup, int32_t part);

uint32_t list_part_set_flag1(ListBoxBase list, uint32_t enabled);

uint32_t list_part_set_flag2(ListBoxBase list, uint32_t enabled);

uint32_t popup_set_text_style0(uint32_t color, uint32_t shadow, uint32_t dx, uint32_t dy);

uint32_t popup_set_text_style1(uint32_t color, uint32_t shadow, uint32_t dx, uint32_t dy);

uint32_t popup_set_text_style2(uint32_t color, uint32_t shadow, uint32_t dx, uint32_t dy);

uint32_t popup_set_text_style3(uint32_t color, uint32_t shadow, uint32_t dx, uint32_t dy);

uint32_t popup_set_button_style0(uint32_t color, uint32_t shadow, uint32_t dx, uint32_t dy);

uint32_t popup_set_button_style1(uint32_t color, uint32_t shadow, uint32_t dx, uint32_t dy);

uint32_t popup_set_button_style2(uint32_t color, uint32_t shadow, uint32_t dx, uint32_t dy);

} // namespace civ3::ui

