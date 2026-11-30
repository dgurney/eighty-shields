#pragma once

#include "civ3/engine/pcx.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/timer.h"
#include "civ3/engine/form.h"
#include "civ3/ui/regions.h"
#include "civ3/guest/override.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"
#include "civ3/engine/drawing.h"

// The interface's controls on the engine's windows (civ3/include/civ3/engine/form.h):
// Control and Button.
namespace civ3 {

// Clickable Form base for buttons (0x630 bytes, constructor 0x0060ad90).
struct Control : Form {
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	uint32_t attach_window(Window*) override;
	void delete_instance(uint32_t) override;
	void input_leave(int32_t, int32_t) override;
	void mouse_move(uint32_t, uint32_t) override;
	uint32_t release_key(uint32_t) override;
	uint32_t press_key(uint32_t) override;
	uint32_t left_button_up(int32_t, int32_t) override;
	uint32_t left_button_down(int32_t, int32_t) override;
	uint32_t close() override;
	uint32_t key_down(uint32_t, int32_t) override;
	void reset() override;
	void set_focus(uint32_t) override;
	uint32_t left_released(int32_t, int32_t) override;
	void right_up(uint32_t, uint32_t) override;
	void delete_owned(uint32_t) override;
	int32_t unknown_574;               // 0x574
	int32_t unknown_578;               // 0x578
	EngineTimer hover_timer;    // 0x57c, tooltip delay timer
	int32_t repeat_delay;              // 0x5ac, ms before held press repeats (-1 = none)
	int32_t repeat_interval;           // 0x5b0, ms between repeats
	EngineTimer repeat_timer;   // 0x5b4
	int32_t hovered;                   // 0x5e4
	int32_t id;                        // 0x5e8
	uint32_t unknown_5ec, unknown_5f0; // 0x5ec, defaults from 0x0073000c
	int8_t* text;                // 0x5f4
	int8_t* tooltip;             // 0x5f8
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
	void (*click_callback)(int32_t); // 0x628, cdecl (id)
	void (*press_callback)(int32_t); // 0x62c, cdecl (id)
	CIV3_FIELDS(unknown_574, unknown_578, hover_timer, repeat_delay, repeat_interval, repeat_timer, hovered, id,
	            unknown_5ec, unknown_5f0, text, tooltip, setting_5fc, setting_600, setting_604, setting_608, setting_60c,
	            setting_610, pressed, min_press, pressed_at, group, quiet, click_callback, press_callback)
};


// Push/toggle button (0x6d4 bytes, constructor 0x00609f50).
struct Button : Control {
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	uint32_t attach_window(Window*) override;
	void delete_instance(uint32_t) override;
	void input_leave(int32_t, int32_t) override;
	void mouse_move(uint32_t, uint32_t) override;
	void paint() override;
	void reset() override;
	void delete_owned(uint32_t) override;
	int32_t unknown_630;               // 0x630
	int32_t unknown_634;               // 0x634
	int8_t* sound;               // 0x638
	int32_t unknown_63c[3];            // 0x63c
	struct SurfaceFrame* state_fills[3]; // 0x648, drawn via 0x00600640
	Sprite* images[3];           // 0x654, normal, hovered, pressed
	Sprite* alpha;               // 0x660
	Surface* unknown_664;        // 0x664
	Sprite* piece_sprites[9][3]; // 0x668, 9 frame pieces by state
	CIV3_FIELDS(unknown_630, unknown_634, sound, unknown_63c, state_fills, images, alpha, unknown_664,
	            piece_sprites)

	static const uint32_t size;
	static constexpr uint32_t style = 0x220, toggle_style = 0x8000, made_style = 0x1000000;

	enum Error : int32_t {
		ok = 0,
		no_parent = 3,
		out_of_memory = 4,
	};
};
inline constexpr uint32_t Button::size = sizeof(Button);



namespace ui {

void window_open(Window* self, uint32_t how);
void window_close(Window* self);
void window_end_modal(Window* self);
void window_refresh(Form* self);
void window_focus(Window* self, Window* control);

// Updates focus_lost and tracks write count so FileBrowser distinguishes newly lost focus.
void set_focus_lost(Window* control);
uint64_t focus_lost_writes();

inline int32_t form_width(Form* f) {
	JglSurface* surface(f->jgl_surface);
	return surface ? surface->get_width() : 0;
}
inline int32_t form_height(Form* f) {
	JglSurface* surface(f->jgl_surface);
	return surface ? surface->get_height() : 0;
}
// The screen's size as jgl's graphics object has it, 0 without one.
int32_t screen_width();
int32_t screen_height();

Button* button_construct(Button* self);
void button_destruct(Button* self);
int32_t button_create(Button* self, const char* text, int32_t id, int32_t x, int32_t y, int32_t width, int32_t height, void* parent, uint32_t toggle);
int32_t button_set_tooltip(Button* self, const char* text);

} // namespace ui
} // namespace civ3

namespace civ3::ui {

Button* button_delete(Button* self, uint32_t flags);
Button* button_surface_delete(Surface* surface, uint32_t flags);
int32_t button_set_default_text_style(int32_t color, int32_t shadow, int32_t dx, int32_t dy);
uint32_t button_set_default_fonts(DrawingFont* main, DrawingFont* hover, DrawingFont* pressed);
civ3::Control* control_construct(civ3::Control* self);
uint32_t control_reset(civ3::Control* self);
uint32_t button_base_destruct(civ3::Control* self);
void control_static_init();
void button_press(civ3::Control* self, uint32_t unused_arg_0, uint32_t unused_arg_1);
void button_release(civ3::Control* self, uint32_t unused_arg_0, uint32_t unused_arg_1);
uint32_t control_ignore(uint32_t unused_self, uint32_t unused_arg_0, uint32_t unused_arg_1);
void button_click(civ3::Control* self, uint32_t unused_arg_0, uint32_t unused_arg_1);
void control_set_state(civ3::Control* self, int32_t value);
uint32_t control_close(civ3::Control* control);

Control* control_delete(Control* self, uint32_t flags);
Control* control_part_delete(Surface* surface, uint32_t flags);
uint32_t button_set_text(Control* self, const char* text);
uint32_t control_refresh1(Control* self, uint32_t);
// The button's timer's method: its words the event and the button.
uint32_t button_timer(Word event, Word receiver);
uint32_t button_draw(Button* self);
uint32_t button_mouse_move(Button* self, int32_t x, int32_t y);
uint32_t button_mouse_leave(Control* self, int32_t x, int32_t y);
uint32_t button_forward_held(Control* self, int32_t x, int32_t y);
uint32_t button_drag(Control* self, int32_t x, int32_t y);
uint32_t button_show_tip_now(Control* self, int32_t, int32_t);
uint32_t button_timer_event(Control* self, uint32_t event);
uint32_t button_set_text_style0(Control* self, uint32_t colour, uint32_t shadow, int32_t dx, int32_t dy);
uint32_t button_set_text_style1(Control* self, uint32_t colour, uint32_t shadow, int32_t dx, int32_t dy);
uint32_t button_set_text_style2(Control* self, uint32_t colour, uint32_t shadow, int32_t dx, int32_t dy);

} // namespace civ3::ui
