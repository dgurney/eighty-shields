#pragma once

#include "civ3/guest/virtual.h"
#include "civ3/engine/pcx.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/timer.h"
#include "civ3/engine/form.h"
#include "civ3/ui/regions.h"
#include "civ3/guest/code.h"
#include "civ3/guest/override.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"
#include "civ3/engine/drawing.h"

// The interface's controls on the engine's windows (civ3/include/civ3/engine/form.h):
// Control and Button.
namespace civ3 {

// Clickable Form base for buttons (0x630 bytes, constructor 0x0060ad90).
struct ControlLayout {
	embed<Form> form;                  // 0x000
	int32_t unknown_574;               // 0x574
	int32_t unknown_578;               // 0x578
	embed<EngineTimer> hover_timer;    // 0x57c, tooltip delay timer
	int32_t repeat_delay;              // 0x5ac, ms before held press repeats (-1 = none)
	int32_t repeat_interval;           // 0x5b0, ms between repeats
	embed<EngineTimer> repeat_timer;   // 0x5b4
	int32_t hovered;                   // 0x5e4
	int32_t id;                        // 0x5e8
	uint32_t unknown_5ec, unknown_5f0; // 0x5ec, defaults from 0x0073000c
	gaddr<int8_t> text;                // 0x5f4
	gaddr<int8_t> tooltip;             // 0x5f8
	int32_t setting_5fc;               // 0x5fc
	int32_t setting_600;               // 0x600
	int32_t setting_604;               // 0x604
	int32_t setting_608;               // 0x608
	int32_t setting_60c;               // 0x60c
	int32_t setting_610;               // 0x610
	int32_t pressed;                   // 0x614
	uint32_t min_press;                // 0x618, minimum press duration (ms)
	uint32_t pressed_at;               // 0x61c, timeGetTime at press
	uint32_t group;                    // 0x620
	uint32_t quiet;                    // 0x624, suppresses click/press notifications
	Code<void(int32_t)> click_callback; // 0x628, cdecl (id)
	Code<void(int32_t)> press_callback; // 0x62c, cdecl (id)
};
struct Control : View<Control, ControlLayout> {
	using View::View;
	CIV3_FIELDS(form, unknown_574, unknown_578, hover_timer, repeat_delay, repeat_interval, repeat_timer, hovered, id,
	            unknown_5ec, unknown_5f0, text, tooltip, setting_5fc, setting_600, setting_604, setting_608, setting_60c,
	            setting_610, pressed, min_press, pressed_at, group, quiet, click_callback, press_callback)
};

// Push/toggle button (0x6d4 bytes, constructor 0x00609f50).
struct ButtonLayout {
	embed<Control> control;            // 0x000
	int32_t unknown_630;               // 0x630
	int32_t unknown_634;               // 0x634
	gaddr<int8_t> sound;               // 0x638
	int32_t unknown_63c[3];            // 0x63c
	gaddr<struct SurfaceFrame> state_fills[3]; // 0x648, drawn via 0x00600640
	gaddr<Sprite> images[3];           // 0x654, normal, hovered, pressed
	gaddr<Sprite> alpha;               // 0x660
	gaddr<Surface> unknown_664;        // 0x664
	gaddr<Sprite> piece_sprites[9][3]; // 0x668, 9 frame pieces by state
};
struct Button : View<Button, ButtonLayout> {
	using View::View;
	CIV3_FIELDS(control, unknown_630, unknown_634, sound, unknown_63c, state_fills, images, alpha, unknown_664,
	            piece_sprites)

	static constexpr uint32_t size = sizeof(ButtonLayout);
	static constexpr uint32_t style = 0x220, toggle_style = 0x8000, made_style = 0x1000000;

	enum Error : int32_t {
		ok = 0,
		no_parent = 3,
		out_of_memory = 4,
	};
};

namespace ui {

CIV3_GLOBAL(window_handling, window_handling, gaddr<Window>);

void window_open(Window self, uint32_t how);
void window_close(Window self);
void window_end_modal(Window self);
void window_refresh(Form self);
void window_focus(Window self, Window control);

// Updates focus_lost and tracks write count so FileBrowser distinguishes newly lost focus.
void set_focus_lost(Window control);
uint64_t focus_lost_writes();

inline int32_t form_width(const Form& f) {
	const JglSurface surface(f.surface().jgl_surface());
	return surface ? surface.width() : 0;
}
inline int32_t form_height(const Form& f) {
	const JglSurface surface(f.surface().jgl_surface());
	return surface ? surface.height() : 0;
}
inline int32_t screen_width() {
	const engine::WindowGraphics graphics = *engine::window_graphics();
	return graphics ? static_cast<int32_t>(graphics.width()) : 0;
}
inline int32_t screen_height() {
	const engine::WindowGraphics graphics = *engine::window_graphics();
	return graphics ? static_cast<int32_t>(graphics.height()) : 0;
}

Button button_construct(Button self);
void button_destruct(Button self);
int32_t button_create(Button self, gaddr<const char> text, int32_t id, int32_t x, int32_t y, int32_t width, int32_t height, gaddr<void> parent, uint32_t toggle);
int32_t button_set_tooltip(Button self, gaddr<const char> text);

} // namespace ui
} // namespace civ3

namespace civ3::ui {

CIV3_GLOBAL(button_palette, window_palette, gaddr<Palette>);
// Default button art: row 0 = state_fills, rows 1..9 = piece_sprites by state.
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
