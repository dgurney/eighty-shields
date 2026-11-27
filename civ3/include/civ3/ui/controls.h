#pragma once

#include "civ3/guest/virtual.h"
#include "civ3/engine/pcx.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/timer.h"
#include "civ3/ui/regions.h"
#include "civ3/guest/code.h"
#include "civ3/guest/override.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"
#include "civ3/engine/drawing.h"

// Base UI hierarchy: Window, Form (Window + Surface), Control, and Button.
namespace civ3 {

struct ScrollBar;

// Circular linked list of child controls owned by a Window.
struct ControlListLayout {
	vptr vtable;                   // 0x00
	gaddr<struct ControlNode> first;   // 0x04
	gaddr<struct ControlNode> cursor;  // 0x08
	int32_t count;                     // 0x0c
	int32_t index;                     // 0x10
	gaddr<Arena> arena;                // 0x14, null for malloc-owned nodes
};
struct ControlList : View<ControlList, ControlListLayout> {
	using View::View;
	CIV3_FIELDS(vtable, first, cursor, count, index, arena)

	static constexpr uint32_t node_control = 0x04, node_next = 0x0c;
};

// Base UI window (0x274 bytes); geometry in screen pixels.
struct WindowLayout {
	vptr vtable;                       // 0x000
	uint8_t pad0[0x00c - 0x004];
	gaddr<void> opened_hook;           // 0x00c, notified at slot 0x1c on open
	gaddr<void> closed_hook;           // 0x010, notified at slot 0x1c on close
	gaddr<struct WindowEventHook> event_hooks[34]; // 0x014
	uint32_t flags;                    // 0x09c
	uint32_t style;                    // 0x0a0, Window::Style
	uint32_t blit_alpha;               // 0x0a4, also used by hit testing
	uint32_t blit_filter;              // 0x0a8, 0x0060297b
	uint32_t blit_shade;               // 0x0ac, 0x0060298c
	gaddr<Window> routing_root;        // 0x0b0
	uint32_t routing_related[2];       // 0x0b4
	embed<RegionMap> regions;          // 0x0bc, hit targets for pointer events
	gaddr<Surface> frame_surfaces[4];  // 0x11c
	gaddr<Window> companion;           // 0x12c, moved with this window
	gaddr<struct Form> parent;         // 0x130, or null for top-level
	embed<ControlList> controls;       // 0x134, cursor points to focused control

	gaddr<int8_t> title;               // 0x14c, heap string or null
	gaddr<Window> caption_buttons[3];  // 0x150
	gaddr<Window> refreshed_with;      // 0x15c
	uint32_t client_background_color;  // 0x160, 0x0060822f
	gaddr<DrawingFont> title_font;     // 0x164
	gaddr<Sprite> background_sprite;   // 0x168
	uint32_t background_color;         // 0x16c
	int32_t title_colors[4];           // 0x170
	int32_t frame_width;               // 0x180
	int32_t frame_top;                 // 0x184
	int32_t frame_bottom;              // 0x188
	uint32_t frame_light;              // 0x18c
	uint32_t frame_dark;               // 0x190
	int32_t frame_margin;              // 0x194
	int32_t title_indent;              // 0x198
	gaddr<Surface> client_background_surface; // 0x19c, 0x006081cf
	uint32_t center_client_background; // 0x1a0, 0x00608309
	int32_t minimum_frame_width;       // 0x1a4
	int32_t minimum_frame_height;      // 0x1a8
	// Requested creation rect and current screen rect (right/bottom exclusive).
	int32_t area_left;                 // 0x1ac
	int32_t area_top;                  // 0x1b0
	int32_t area_right;                // 0x1b4
	int32_t area_bottom;               // 0x1b8
	int32_t left;                      // 0x1bc
	int32_t top;                       // 0x1c0
	int32_t right;                     // 0x1c4
	int32_t bottom;                    // 0x1c8
	embed<UiRect> initial_area;        // 0x1cc
	embed<UiRect> clip_area;           // 0x1dc
	int32_t caption_hit_height;        // 0x1ec
	int32_t resize_hit_width;          // 0x1f0
	int32_t resize_parameters[4];      // 0x1f4
	uint32_t cursor_flags;             // 0x204
	gaddr<Sprite> cursor_image;        // 0x208
	int32_t cursor_x;                  // 0x20c
	int32_t cursor_y;                  // 0x210
	gaddr<void> cursor_214;            // 0x214
	uint32_t system_cursor;            // 0x218
	uint32_t layout_state;             // 0x21c
	uint32_t state;                    // 0x220, Window::State
	gaddr<gaddr<Window>> descendants;  // 0x224
	int32_t descendant_capacity;       // 0x228
	int32_t descendant_count;          // 0x22c
	Code<void(uint32_t, uint32_t)> resize_callback; // 0x230, (width, height)
	uint32_t unknown_234;              // 0x234
	Code<void(uint32_t, uint32_t)> unknown_238; // 0x238, (x, y)
	// cdecl callbacks invoked before virtual dispatch.
	Code<void()> input_callbacks[11];  // 0x23c
	uint32_t unknown_268;              // 0x268
	gaddr<Window> scroll_v;            // 0x26c
	gaddr<Window> scroll_h;            // 0x270
};
struct Window : View<Window, WindowLayout> {
	using View::View;
	VptrField vfptr() const { return vtable(); }
	CIV3_FIELDS(vtable, opened_hook, closed_hook, event_hooks, flags, style, regions, parent, controls, title, refreshed_with, frame_width,
	            frame_top, frame_bottom, frame_margin, minimum_frame_width, minimum_frame_height, area_left, area_top, area_right, area_bottom, left, top, right,
	            bottom, state, descendants, descendant_capacity, descendant_count, input_callbacks, scroll_v, scroll_h,
	            blit_alpha, blit_filter, blit_shade, routing_root, routing_related, frame_surfaces, companion, caption_buttons,
	            client_background_color, title_font, background_sprite, background_color, title_colors, frame_light, frame_dark, title_indent,
	            client_background_surface, center_client_background, initial_area, clip_area, caption_hit_height, resize_hit_width,
	            resize_parameters,
	            cursor_flags, cursor_image, cursor_x, cursor_y, cursor_214, system_cursor, layout_state, resize_callback,
	            unknown_234, unknown_238, unknown_268)

	enum Style : uint32_t {
		open_style = 0x1,
		child = 0x2,
		made = 0x4,
	};
	static constexpr uint32_t keeps_hover = 0x2;
	enum State : uint32_t {
		painting = 0x1,
		opened = 0x2,
	};

	enum Slot : uint32_t {
		open_slot = 0x04,
		close_slot = 0x08,
		resize_slot = 0x0c,
		released_slot = 0x10,
		paint_slot = 0x58,
		key_down_slot = 0x8c,
		set_focus_slot = 0xf0,
		closing_slot = 0xf8,
		opening_slot = 0xfc,
		run_slot = 0x110,
		end_modal_slot = 0x114,
		refresh_slot = 0x124,
		present_slot = 0x128,
		focus_slot = 0x130,
		reset_slot = 0x170,
	};
	// The supplied companion receives the window being created at slot 0x170.
	CIV3_VIRTUAL(attach_window, 0x170, uint32_t(Window))
	CIV3_VIRTUAL(inherited_scroll_bar, 0x18, gaddr<Window>())
	CIV3_VIRTUAL(detach_scroll_bar, 0x1c, Window(Window))
	CIV3_VIRTUAL(delete_instance, 0, void(uint32_t))
	CIV3_VIRTUAL(is_running_modal, 0x118, uint32_t())
	CIV3_VIRTUAL(input_wheel, 0x64, uint32_t(int32_t, int32_t, int32_t))
	CIV3_VIRTUAL(input_move, 0x68, uint32_t(int32_t, int32_t, uint32_t))
	CIV3_VIRTUAL(input_leave, 0x70, void(int32_t, int32_t))
	CIV3_VIRTUAL(input_key, 0x148, void(uint32_t, uint32_t))
	CIV3_VIRTUAL(input_character, 0x14c, uint32_t(uint32_t))
	CIV3_VIRTUAL(input_left_down, 0x150, void(uint32_t, int32_t, int32_t, uint32_t))
	CIV3_VIRTUAL(input_left_up, 0x154, uint32_t(int32_t, int32_t, uint32_t))
	CIV3_VIRTUAL(input_right_down, 0x158, void(uint32_t, int32_t, int32_t, uint32_t))
	CIV3_VIRTUAL(input_right_up, 0x15c, uint32_t(int32_t, int32_t, uint32_t))
	CIV3_VIRTUAL(hit_frame, 0x144, int32_t(int32_t, int32_t))
	// Button input notifies its parent with the control ID.
	CIV3_VIRTUAL(button_hovered, 0xc4, void(int32_t, uint32_t))
	CIV3_VIRTUAL(button_repeated, 0xc8, uint32_t(int32_t))
	CIV3_VIRTUAL(button_released, 0xcc, void(int32_t))
	CIV3_VIRTUAL(button_pressed, 0xd0, void(int32_t))
	CIV3_VIRTUAL(button_state, 0xd8, void(int32_t, int32_t))
	CIV3_VIRTUAL(draw_button_text, 0x14, uint32_t(Window, gaddr<const char>, int32_t))
	CIV3_VIRTUAL(menu_to_screen, 0x180, void(gaddr<int32_t>, gaddr<int32_t>))
	CIV3_VIRTUAL(advisor_screen_made, 0x184, void())
	CIV3_VIRTUAL(invoke_button, 0xd4, void(int32_t))
	CIV3_VIRTUAL(advance_focus, 0x12c, void())
	CIV3_VIRTUAL(region_mouse_move, 0x50, uint32_t(uint32_t, uint32_t, UiRect))
	CIV3_VIRTUAL(mouse_move, 0x6c, void(uint32_t, uint32_t))
	CIV3_VIRTUAL(alternate_mouse_move, 0xa0, void(uint32_t, uint32_t))
	CIV3_VIRTUAL(follow_number_link, 0x160, uint32_t(uint32_t, int32_t))
	CIV3_VIRTUAL(follow_name_link, 0x164, uint32_t(uint32_t, gaddr<const char>))
	CIV3_VIRTUAL(release_key, 0x94, uint32_t(uint32_t))
	CIV3_VIRTUAL(press_key, 0x90, uint32_t(uint32_t))
	// The file window creates its bar (0x004a0940); the base answers zero.
	CIV3_VIRTUAL(make_scroll_bar, 0x20, ScrollBar())
	// The base returns its argument (0x004115f0), the file window zero.
	CIV3_VIRTUAL(translate_control_value, 0x24, uint32_t(uint32_t))
	// A parent may paint a child's background (check_box_paint).
	CIV3_VIRTUAL(draw_control_background, 0x28, uint32_t(Window))
	CIV3_VIRTUAL(draw_control_row, 0x2c, uint32_t(Window, int32_t, uint32_t, UiRect))
	// Window input routes these slots with the pointer's client coordinates.
	CIV3_VIRTUAL(left_button_up, 0x74, uint32_t(int32_t, int32_t))
	CIV3_VIRTUAL(left_button_down, 0x78, uint32_t(int32_t, int32_t))
	CIV3_VIRTUAL(left_double_click, 0x98, uint32_t(int32_t, int32_t))
	// list_box_scroll reads a signed operation and position at slot 0xe8.
	CIV3_VIRTUAL(scroll_tracked, 0xe4, uint32_t(int32_t, int32_t))
	CIV3_VIRTUAL(scroll, 0xe8, uint32_t(int32_t, int32_t))
	// list_box_select_row reports the selected ID, then the ID and notice flag.
	CIV3_VIRTUAL(list_selection_notice, 0x100, void(int32_t, uint32_t))
	CIV3_VIRTUAL(list_selection, 0x104, void(int32_t))
	CIV3_VIRTUAL(list_row_notice, 0x108, void(int32_t, uint32_t))
	CIV3_VIRTUAL(list_row_chosen, 0x10c, void(int32_t))
	CIV3_VIRTUAL(adjust_resize, 0x54, void(gaddr<int32_t>, gaddr<int32_t>, gaddr<uint32_t>))
	CIV3_VIRTUAL(resized, 0x5c, void(uint32_t, uint32_t))
	CIV3_VIRTUAL(has_drawing_surface, 0x120, uint32_t())
	CIV3_VIRTUAL(draw_frame, 0x134, void())
	CIV3_VIRTUAL(draw_frame_surfaces, 0x138, void(int32_t))
	CIV3_VIRTUAL(present_frame_part, 0x11c, void(Surface, int32_t))
	CIV3_VIRTUAL(paint_surface, 0x13c, void(UiRect))
	CIV3_VIRTUAL(paint_frame, 0x140, void(UiRect, int32_t))

	enum Open : uint32_t {
		no_paint = 0x1,
		no_fit = 0x2,
		no_register = 0x4,
	};
	CIV3_VIRTUAL(close, close_slot, uint32_t())
	CIV3_VIRTUAL(closing, closing_slot, void())
	CIV3_VIRTUAL(end_modal, end_modal_slot, uint32_t())
	CIV3_VIRTUAL(focus, focus_slot, void(Window))
	CIV3_VIRTUAL(key_down, key_down_slot, uint32_t(uint32_t, int32_t))
	CIV3_VIRTUAL(open, open_slot, uint32_t(uint32_t))
	CIV3_VIRTUAL(opening, opening_slot, void())
	CIV3_VIRTUAL(paint, paint_slot, void())
	CIV3_VIRTUAL(present, present_slot, uint32_t())
	CIV3_VIRTUAL(refresh, refresh_slot, uint32_t())
	CIV3_VIRTUAL(released, released_slot, void())
	CIV3_VIRTUAL(reset, reset_slot, void())
	CIV3_VIRTUAL(resize, resize_slot, uint32_t(int32_t, int32_t, uint32_t, uint32_t))
	CIV3_VIRTUAL(run, run_slot, int32_t(uint32_t, uint32_t, uint32_t))
	// Modal loop overload taking (flags, poll_callback, companion_window).
	CIV3_VIRTUAL(run_polled, run_slot, int32_t(uint32_t, Code<uint32_t()>, gaddr<Window>))
	CIV3_VIRTUAL(set_focus, set_focus_slot, void(uint32_t))
};

// Window with an engine Surface (0x574 bytes, constructor 0x00601e20).
struct FormLayout {
	embed<Window> window;              // 0x000
	embed<Surface> surface;            // 0x274
	gaddr<Sprite> frame_sprites[15];   // 0x52c, corners, edges, and caption controls
	gaddr<Surface> background_surface; // 0x568
	Code<void(gaddr<struct Form>, gaddr<const char>, Surface)> background_hook; // 0x56c, cdecl
	Code<void()> draw_hook;            // 0x570, thiscall, called before paint on refresh
};
struct Form : View<Form, FormLayout> {
	using View::View;
	CIV3_FIELDS(window, surface, frame_sprites, background_surface, background_hook, draw_hook)
	CIV3_VIRTUAL(draw_caption, 0x168, void(gaddr<const char>, Surface))

	static constexpr uint32_t surface_at = offsetof(FormLayout, surface);

	static Form from_surface(Surface surface) {
		return civ3::containing<Form>(surface, surface_at);
	}

	// Adjusts a virtual-base Form subobject pointer via its preceding vtordisp.
	static Form of_vtordisp(Form self) { return self.adjusted_this(); }
};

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

// Updates focus_lost and tracks write count so FileBrowser distinguishes newly lost focus
// (docs/re/departures.md, "The file browser's lost focus").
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

namespace civ3::engine {
uint32_t window_set_cursor_image(Window window, gaddr<Sprite> image, int32_t x, int32_t y);
uint32_t window_shown(civ3::Window window);
template <class V> inline bool is_window_shown(V screen) { return window_shown(screen.template as<Window>()) != 0; }
template <class V> inline bool is_window_shown(gaddr<V> screen) {
	return window_shown(Window(screen.template as<Window>())) != 0;
}
void window_to_screen(Window window, gaddr<int32_t> x, gaddr<int32_t> y);
void window_set_border(Window window, int32_t border);
void window_invalidate(civ3::Window window, civ3::UiRect rect);
void window_invalidate_child(civ3::Window window, civ3::UiRect rect);
void window_from_screen(civ3::Window window, civ3::gaddr<int32_t> x, civ3::gaddr<int32_t> y);
void window_origin_from_screen(civ3::Window window, civ3::gaddr<int32_t> x, civ3::gaddr<int32_t> y);
void window_outer_rect(civ3::Window window, civ3::UiRect rect);
void window_set_title(civ3::Window window, gaddr<const char> text);
void window_add_child(civ3::Window window, civ3::Window child);
void window_remove_child(civ3::Window window, civ3::Window child);
void window_unregister_control(civ3::Window window);
uint32_t window_contains(civ3::Window window, civ3::Window child);
void window_inner_rect(civ3::Window window, civ3::UiRect rect);
void window_outer_size(civ3::Window window, gaddr<int32_t> width, gaddr<int32_t> height);
void window_inner_size(civ3::Window window, gaddr<int32_t> width, gaddr<int32_t> height);
}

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
