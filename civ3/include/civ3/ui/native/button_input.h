#pragma once

#include "civ3/engine/drawing.h"
#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"

namespace civ3::ui {

CIV3_GLOBAL(button_palette, window_palette, gaddr<Palette>);
// The buttons' default art: Button::state_fills (the first row's frames)
// and Button::piece_sprites (the other nine rows' sprites), by state.
CIV3_GLOBAL(button_art, button_art, gaddr<void>[10][3]);
CIV3_GLOBAL_INIT(button_text_colors, button_text_colors, int32_t[3], {0, -1, -1});
CIV3_GLOBAL_INIT(button_shadow_colors, button_shadow_colors, int32_t[3], {-1, -1, -1});
CIV3_GLOBAL_INIT(button_shadow_dx, button_shadow_dx, int32_t[3], {1, 1, 1});
CIV3_GLOBAL_INIT(button_shadow_dy, button_shadow_dy, int32_t[3], {1, 1, 1});
CIV3_GLOBAL(button_fonts, button_fonts, gaddr<DrawingFont>[3]);

Button button_delete(rc::Cpu& c, Button self, uint32_t flags);
Button button_surface_delete(rc::Cpu& c, Surface surface, uint32_t flags);
int32_t button_set_default_text_style(rc::Cpu& c, int32_t color, int32_t shadow, int32_t dx, int32_t dy);
uint32_t button_set_default_fonts(rc::Cpu& c, DrawingFont main, gaddr<DrawingFont> hover, gaddr<DrawingFont> pressed);
civ3::Control control_construct(rc::Cpu& c, civ3::Control self);
uint32_t control_reset(rc::Cpu& c, civ3::Control self);
uint32_t button_base_destruct(rc::Cpu& c, civ3::Control self);
void control_static_init(rc::Cpu& c);
void button_press(rc::Cpu& c, civ3::Control self, uint32_t unused_arg_0, uint32_t unused_arg_1);
void button_release(rc::Cpu& c, civ3::Control self, uint32_t unused_arg_0, uint32_t unused_arg_1);
uint32_t control_ignore(rc::Cpu& c, uint32_t unused_self, uint32_t unused_arg_0, uint32_t unused_arg_1);
void button_click(rc::Cpu& c, civ3::Control self, uint32_t unused_arg_0, uint32_t unused_arg_1);
void control_set_state(rc::Cpu& c, civ3::Control self, int32_t value);
uint32_t control_close(rc::Cpu& c, civ3::Control control);

Control control_delete(rc::Cpu& c, Control self, uint32_t flags);
Control control_part_delete(rc::Cpu& c, Surface surface, uint32_t flags);
uint32_t button_set_text(rc::Cpu& c, Control self, gaddr<const char> text);
uint32_t control_refresh1(rc::Cpu& c, Control self, uint32_t);
uint32_t button_timer(rc::Cpu& c, uint32_t event, Control receiver);
uint32_t button_draw(rc::Cpu& c, Button self);
uint32_t button_mouse_move(rc::Cpu& c, Button self, int32_t x, int32_t y);
uint32_t button_mouse_leave(rc::Cpu& c, Control self, int32_t x, int32_t y);
uint32_t button_forward_held(rc::Cpu& c, Control self, int32_t x, int32_t y);
uint32_t button_drag(rc::Cpu& c, Control self, int32_t x, int32_t y);
uint32_t button_show_tip_now(rc::Cpu& c, Control self, int32_t, int32_t);
uint32_t button_timer_event(rc::Cpu& c, Control self, uint32_t event);
uint32_t button_set_text_style0(rc::Cpu& c, Control self, uint32_t colour, uint32_t shadow, int32_t dx, int32_t dy);
uint32_t button_set_text_style1(rc::Cpu& c, Control self, uint32_t colour, uint32_t shadow, int32_t dx, int32_t dy);
uint32_t button_set_text_style2(rc::Cpu& c, Control self, uint32_t colour, uint32_t shadow, int32_t dx, int32_t dy);

} // namespace civ3::ui

CIV3_NATIVE(cdecl, civ3::ui::button_set_default_text_style, button_set_default_text_style);
CIV3_NATIVE(cdecl, civ3::ui::button_set_default_fonts, button_set_default_fonts);
CIV3_NATIVE(thiscall, civ3::ui::control_construct, control_construct);
CIV3_NATIVE(thiscall, civ3::ui::control_reset, control_reset);
CIV3_NATIVE(thiscall, civ3::ui::button_base_destruct, button_base_destruct);
CIV3_NATIVE(cdecl, civ3::ui::control_static_init, control_static_init);
CIV3_NATIVE(thiscall, civ3::ui::button_press, button_press);
CIV3_NATIVE(thiscall, civ3::ui::button_release, button_release);
CIV3_NATIVE(thiscall, civ3::ui::control_ignore, control_ignore);
CIV3_NATIVE(thiscall, civ3::ui::button_click, button_click);
CIV3_NATIVE(thiscall, civ3::ui::control_set_state, control_set_state);
CIV3_NATIVE(thiscall, civ3::ui::control_close, control_close);
CIV3_NATIVE(thiscall, civ3::ui::button_delete, button_delete);
CIV3_NATIVE(thiscall, civ3::ui::button_surface_delete, button_surface_delete);
CIV3_NATIVE(thiscall, civ3::ui::control_delete, control_delete);
CIV3_NATIVE(thiscall, civ3::ui::control_part_delete, control_part_delete);
CIV3_NATIVE(thiscall, civ3::ui::button_set_text, button_set_text);
CIV3_NATIVE(thiscall, civ3::ui::control_refresh1, control_refresh1);
CIV3_NATIVE(cdecl, civ3::ui::button_timer, button_timer);
CIV3_NATIVE(thiscall, civ3::ui::button_draw, button_draw);
CIV3_NATIVE(thiscall, civ3::ui::button_mouse_move, button_mouse_move);
CIV3_NATIVE(thiscall, civ3::ui::button_mouse_leave, button_mouse_leave);
CIV3_NATIVE(thiscall, civ3::ui::button_forward_held, button_forward_held);
CIV3_NATIVE(thiscall, civ3::ui::button_drag, button_drag);
CIV3_NATIVE(thiscall, civ3::ui::button_show_tip_now, button_show_tip_now);
CIV3_NATIVE(thiscall, civ3::ui::button_timer_event, button_timer_event);
CIV3_NATIVE(thiscall, civ3::ui::button_set_text_style0, button_set_text_style0);
CIV3_NATIVE(thiscall, civ3::ui::button_set_text_style1, button_set_text_style1);
CIV3_NATIVE(thiscall, civ3::ui::button_set_text_style2, button_set_text_style2);
