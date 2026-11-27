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

Button button_delete(Button self, uint32_t flags);
Button button_surface_delete(Surface surface, uint32_t flags);
int32_t button_set_default_text_style(int32_t color, int32_t shadow, int32_t dx, int32_t dy);
uint32_t button_set_default_fonts(DrawingFont main, gaddr<DrawingFont> hover, gaddr<DrawingFont> pressed);
civ3::Control control_construct(civ3::Control self);
uint32_t control_reset(civ3::Control self);
uint32_t button_base_destruct(civ3::Control self);
void control_static_init();
void button_press(civ3::Control self, uint32_t unused_arg_0, uint32_t unused_arg_1);
void button_release(civ3::Control self, uint32_t unused_arg_0, uint32_t unused_arg_1);
uint32_t control_ignore(uint32_t unused_self, uint32_t unused_arg_0, uint32_t unused_arg_1);
void button_click(civ3::Control self, uint32_t unused_arg_0, uint32_t unused_arg_1);
void control_set_state(civ3::Control self, int32_t value);
uint32_t control_close(civ3::Control control);

Control control_delete(Control self, uint32_t flags);
Control control_part_delete(Surface surface, uint32_t flags);
uint32_t button_set_text(Control self, gaddr<const char> text);
uint32_t control_refresh1(Control self, uint32_t);
uint32_t button_timer(uint32_t event, Control receiver);
uint32_t button_draw(Button self);
uint32_t button_mouse_move(Button self, int32_t x, int32_t y);
uint32_t button_mouse_leave(Control self, int32_t x, int32_t y);
uint32_t button_forward_held(Control self, int32_t x, int32_t y);
uint32_t button_drag(Control self, int32_t x, int32_t y);
uint32_t button_show_tip_now(Control self, int32_t, int32_t);
uint32_t button_timer_event(Control self, uint32_t event);
uint32_t button_set_text_style0(Control self, uint32_t colour, uint32_t shadow, int32_t dx, int32_t dy);
uint32_t button_set_text_style1(Control self, uint32_t colour, uint32_t shadow, int32_t dx, int32_t dy);
uint32_t button_set_text_style2(Control self, uint32_t colour, uint32_t shadow, int32_t dx, int32_t dy);

} // namespace civ3::ui

