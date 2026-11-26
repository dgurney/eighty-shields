// The interface's windows and buttons: the window
// that every screen, popup and control derives from, the form, which adds an
// engine surface to draw into, and the button. Classes of MSVC, declared flat
// (docs/ARCHITECTURE.md, "Typed views of game structures"): each starts with
// the one it derives from.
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
#include "civ3/guest/virtual.h"

namespace civ3 {

struct ScrollBar;

// A window's list of its controls (Window::controls), another list
// template's: its first node, cursor, count and the cursor's index; a
// node's control at +4 and the next node at +0xc.
struct ControlListLayout {
	vptr vtable;                   // 0x00
	gaddr<struct ControlNode> first;   // 0x04
	gaddr<struct ControlNode> cursor;  // 0x08
	int32_t count;                     // 0x0c
	int32_t index;                     // 0x10
	gaddr<Arena> arena;                // 0x14, null for malloc-owned nodes
};
static_assert(offsetof(ControlListLayout, cursor) == 0x08);
static_assert(offsetof(ControlListLayout, index) == 0x10);
static_assert(offsetof(ControlListLayout, arena) == 0x14);
static_assert(sizeof(ControlListLayout) == 0x18);

struct ControlList : View<ControlList, ControlListLayout> {
	using View::View;
	CIV3_FIELDS(vtable, first, cursor, count, index, arena)

	static constexpr uint32_t node_control = 0x04, node_next = 0x0c;
};

// The window, 0x274 bytes, as far as the interface's code that is
// hand-written reads it. Its geometry is in screen pixels; its methods are
// thiscall, most of them through its vtable (Window's slots below).
struct WindowLayout {
	vptr vtable;                       // 0x000
	uint8_t pad0[0x00c - 0x004];
	// Objects told that it opened and closed (their slot 0x1c), or null.
	gaddr<void> opened_hook;           // 0x00c
	gaddr<void> closed_hook;           // 0x010
	gaddr<struct WindowEventHook> event_hooks[34]; // 0x014, optional notification objects
	uint32_t flags;                    // 0x09c, window_create's (a list box's, ListBox::Flag)
	uint32_t style;                    // 0x0a0, Window::Style
	uint32_t blit_alpha;               // 0x0a4, also read by the pointer hit test
	uint32_t blit_filter;              // 0x0a8, form_draw_to_screen at 0x0060297b
	uint32_t blit_shade;               // 0x0ac, form_draw_to_screen at 0x0060298c
	gaddr<Window> routing_root;        // 0x0b0, the owner of the drawing coordinates
	uint32_t routing_related[2];       // 0x0b4
	embed<RegionMap> regions;           // 0x0bc, hit targets for pointer events
	gaddr<Surface> frame_surfaces[4];  // 0x11c, owned drawing surfaces for the frame
	gaddr<Window> companion;           // 0x12c, a window moved with it, where its frame moves it (the game popup's head)
	gaddr<struct Form> parent;         // 0x130, the window it is drawn in, or null for one of its own
	embed<ControlList> controls;       // 0x134, the cursor on the one with the focus

	gaddr<int8_t> title;               // 0x14c, a block of the heap, or null
	gaddr<Window> caption_buttons[3];  // 0x150, owned window buttons or null
	gaddr<Window> refreshed_with;      // 0x15c, a window refreshed as it opens, or null [guess]
	uint32_t client_background_color;  // 0x160, the fill at 0x0060822f
	gaddr<DrawingFont> title_font;     // 0x164
	gaddr<Sprite> background_sprite;   // 0x168
	uint32_t background_color;         // 0x16c
	int32_t title_colors[4];           // 0x170, surface text style
	// The frame's sizes, from the window's defaults [guess: the border's
	// width and height, and the title's height], which a popup lays its own
	// out by.
	int32_t frame_width;               // 0x180
	int32_t frame_top;                 // 0x184
	int32_t frame_bottom;              // 0x188
	uint32_t frame_light;              // 0x18c
	uint32_t frame_dark;               // 0x190
	int32_t frame_margin;              // 0x194
	int32_t title_indent;              // 0x198
	gaddr<Surface> client_background_surface; // 0x19c, the source at 0x006081cf
	uint32_t center_client_background; // 0x1a0, nonzero selects one image at 0x00608309
	int32_t minimum_frame_width;       // 0x1a4, combined corner sprite widths
	int32_t minimum_frame_height;      // 0x1a8, combined corner sprite heights
	// The rectangle it is made with, whose size it opens at, and the one it
	// covers on the screen, right and bottom exclusive.
	int32_t area_left;                 // 0x1ac
	int32_t area_top;                  // 0x1b0
	int32_t area_right;                // 0x1b4
	int32_t area_bottom;               // 0x1b8
	int32_t left;                      // 0x1bc
	int32_t top;                       // 0x1c0
	int32_t right;                     // 0x1c4
	int32_t bottom;                    // 0x1c8
	embed<UiRect> initial_area;        // 0x1cc, creation-time client rectangle
	embed<UiRect> clip_area;           // 0x1dc, parent or screen clipping rectangle
	int32_t caption_hit_height;        // 0x1ec
	int32_t resize_hit_width;          // 0x1f0
	int32_t resize_parameters[4];      // 0x1f4
	uint32_t cursor_flags;             // 0x204
	gaddr<Sprite> cursor_image;        // 0x208, optional Sprite
	int32_t cursor_x;                  // 0x20c, hotspot
	int32_t cursor_y;                  // 0x210
	gaddr<void> cursor_214;            // 0x214
	uint32_t system_cursor;            // 0x218
	uint32_t layout_state;             // 0x21c
	uint32_t state;                    // 0x220, Window::State
	gaddr<gaddr<Window>> descendants;  // 0x224, owned window pointers
	int32_t descendant_capacity;       // 0x228
	int32_t descendant_count;          // 0x22c
	Code<void(uint32_t, uint32_t)> resize_callback; // 0x230, (width, height), told of a new size
	uint32_t unknown_234;              // 0x234
	Code<void(uint32_t, uint32_t)> unknown_238; // 0x238, (x, y), told of a pointer move
	// cdecl callbacks before virtual dispatch, each of its event's signature
	// (Code::as at the call).
	Code<void()> input_callbacks[11];  // 0x23c
	uint32_t unknown_268;              // 0x268
	// Its scroll bars, or null: the vertical one's and the horizontal
	// one's [guess], whose setters (window_scroll_*) do nothing without one.
	gaddr<Window> scroll_v;            // 0x26c
	gaddr<Window> scroll_h;            // 0x270
};
static_assert(offsetof(WindowLayout, opened_hook) == 0x00c);
static_assert(offsetof(WindowLayout, closed_hook) == 0x010);
static_assert(offsetof(WindowLayout, flags) == 0x09c);
static_assert(offsetof(WindowLayout, style) == 0x0a0);
static_assert(offsetof(WindowLayout, event_hooks) == 0x014);
static_assert(offsetof(WindowLayout, regions) == 0x0bc);
static_assert(offsetof(WindowLayout, input_callbacks) == 0x23c);
static_assert(offsetof(WindowLayout, parent) == 0x130);
static_assert(offsetof(WindowLayout, controls) == 0x134);
static_assert(offsetof(WindowLayout, title) == 0x14c);
static_assert(offsetof(WindowLayout, refreshed_with) == 0x15c);
static_assert(offsetof(WindowLayout, frame_width) == 0x180);
static_assert(offsetof(WindowLayout, frame_top) == 0x184);
static_assert(offsetof(WindowLayout, frame_bottom) == 0x188);
static_assert(offsetof(WindowLayout, frame_margin) == 0x194);
static_assert(offsetof(WindowLayout, minimum_frame_width) == 0x1a4);
static_assert(offsetof(WindowLayout, minimum_frame_height) == 0x1a8);
static_assert(offsetof(WindowLayout, area_left) == 0x1ac);
static_assert(offsetof(WindowLayout, area_bottom) == 0x1b8);
static_assert(offsetof(WindowLayout, left) == 0x1bc);
static_assert(offsetof(WindowLayout, bottom) == 0x1c8);
static_assert(offsetof(WindowLayout, state) == 0x220);
static_assert(offsetof(WindowLayout, descendants) == 0x224);
static_assert(offsetof(WindowLayout, descendant_capacity) == 0x228);
static_assert(offsetof(WindowLayout, descendant_count) == 0x22c);
static_assert(offsetof(WindowLayout, scroll_v) == 0x26c);
static_assert(offsetof(WindowLayout, scroll_h) == 0x270);
static_assert(offsetof(WindowLayout, blit_alpha) == 0x0a4);
static_assert(offsetof(WindowLayout, blit_filter) == 0x0a8);
static_assert(offsetof(WindowLayout, blit_shade) == 0x0ac);
static_assert(offsetof(WindowLayout, routing_root) == 0x0b0);
static_assert(offsetof(WindowLayout, routing_related) == 0x0b4);
static_assert(offsetof(WindowLayout, frame_surfaces) == 0x11c);
static_assert(offsetof(WindowLayout, companion) == 0x12c);
static_assert(offsetof(WindowLayout, caption_buttons) == 0x150);
static_assert(offsetof(WindowLayout, client_background_color) == 0x160);
static_assert(offsetof(WindowLayout, title_font) == 0x164);
static_assert(offsetof(WindowLayout, background_sprite) == 0x168);
static_assert(offsetof(WindowLayout, background_color) == 0x16c);
static_assert(offsetof(WindowLayout, title_colors) == 0x170);
static_assert(offsetof(WindowLayout, frame_light) == 0x18c);
static_assert(offsetof(WindowLayout, frame_dark) == 0x190);
static_assert(offsetof(WindowLayout, title_indent) == 0x198);
static_assert(offsetof(WindowLayout, client_background_surface) == 0x19c);
static_assert(offsetof(WindowLayout, center_client_background) == 0x1a0);
static_assert(offsetof(WindowLayout, initial_area) == 0x1cc);
static_assert(offsetof(WindowLayout, clip_area) == 0x1dc);
static_assert(offsetof(WindowLayout, caption_hit_height) == 0x1ec);
static_assert(offsetof(WindowLayout, resize_hit_width) == 0x1f0);
static_assert(offsetof(WindowLayout, resize_parameters) == 0x1f4);
static_assert(offsetof(WindowLayout, cursor_flags) == 0x204);
static_assert(offsetof(WindowLayout, cursor_image) == 0x208);
static_assert(offsetof(WindowLayout, cursor_x) == 0x20c);
static_assert(offsetof(WindowLayout, cursor_y) == 0x210);
static_assert(offsetof(WindowLayout, cursor_214) == 0x214);
static_assert(offsetof(WindowLayout, system_cursor) == 0x218);
static_assert(offsetof(WindowLayout, layout_state) == 0x21c);
static_assert(offsetof(WindowLayout, resize_callback) == 0x230);
static_assert(offsetof(WindowLayout, unknown_234) == 0x234);
static_assert(offsetof(WindowLayout, unknown_238) == 0x238);
static_assert(offsetof(WindowLayout, unknown_268) == 0x268);
static_assert(sizeof(WindowLayout) == 0x274);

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

	// `style`'s bits: open, drawn in its parent [guess] and made.
	enum Style : uint32_t {
		open_style = 0x1,
		child = 0x2,
		made = 0x4,
	};
	// `flags`' bit of a window that keeps the hover as it opens [guess].
	static constexpr uint32_t keeps_hover = 0x2;
	// `state`'s bits: being drawn, and opened once [guess].
	enum State : uint32_t {
		painting = 0x1,
		opened = 0x2,
	};

	// The vtable's slots that the hand-written code calls, all thiscall.
	enum Slot : uint32_t {
		open_slot = 0x04,                   // (how): window_open
		close_slot = 0x08,                  // (): window_close
		resize_slot = 0x0c,                 // (width, height, a, b): window_resize, to the size
		released_slot = 0x10,               // (): the input it held let go
		paint_slot = 0x58,                  // (): its own drawing
		key_down_slot = 0x8c,               // (character, key): a key pressed, as the city screen's (city_form_key_down)
		set_focus_slot = 0xf0,              // (has): a control's, as it takes or loses the focus
		closing_slot = 0xf8,                // (): before it closes
		opening_slot = 0xfc,                // (): before it opens
		run_slot = 0x110,                   // (flags, a, 0): the modal loop, until the window closes; its result
		end_modal_slot = 0x114,             // (): window_end_modal
		refresh_slot = 0x124,               // (): window_refresh
		present_slot = 0x128,               // (): window_present with 0, its surface put on the screen
		focus_slot = 0x130,                 // (control): window_focus
		reset_slot = 0x170,                 // (): before it is made anew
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

	// window_open's `how`: without its paint, its fit to its area's size,
	// or its register [guess].
	enum Open : uint32_t {
		no_paint = 0x1,
		no_fit = 0x2,
		no_register = 0x4,
	};
	// picker_field_close forwards the result (0x006214d0).
	CIV3_VIRTUAL(close, close_slot, uint32_t())
	CIV3_VIRTUAL(closing, closing_slot, void())
	// file_browser_cancel forwards the result (0x0062abc0).
	CIV3_VIRTUAL(end_modal, end_modal_slot, uint32_t())
	CIV3_VIRTUAL(focus, focus_slot, void(Window))
	CIV3_VIRTUAL(key_down, key_down_slot, uint32_t(uint32_t, int32_t))
	// picker_open replaces only the low byte of the result (0x00621550).
	CIV3_VIRTUAL(open, open_slot, uint32_t(uint32_t))
	CIV3_VIRTUAL(opening, opening_slot, void())
	CIV3_VIRTUAL(paint, paint_slot, void())
	CIV3_VIRTUAL(present, present_slot, uint32_t())
	// The list box and radio list refresh adapters forward the result.
	CIV3_VIRTUAL(refresh, refresh_slot, uint32_t())
	CIV3_VIRTUAL(released, released_slot, void())
	CIV3_VIRTUAL(reset, reset_slot, void())
	// surface_create (0x005fc7e2) returns the result of this slot.
	CIV3_VIRTUAL(resize, resize_slot, uint32_t(int32_t, int32_t, uint32_t, uint32_t))
	CIV3_VIRTUAL(run, run_slot, int32_t(uint32_t, uint32_t, uint32_t))
	// The same slot with its arguments as a window's modal loop takes them
	// (window_run_modal): the flags, a poll that ends the loop when it
	// answers 0, and a window shown beside it.
	CIV3_VIRTUAL(run_polled, run_slot, int32_t(uint32_t, Code<uint32_t()>, gaddr<Window>))
	CIV3_VIRTUAL(set_focus, set_focus_slot, void(uint32_t))
};

// The form (constructor `form_construct`, 0x00601e20;
// C3X's Base_Form): a window with an engine surface that it is drawn
// from, 0x574 bytes.
struct FormLayout {
	embed<Window> window;              // 0x000
	embed<Surface> surface;            // 0x274
	gaddr<Sprite> frame_sprites[15];   // 0x52c, corners, edges and caption controls
	gaddr<Surface> background_surface; // 0x568, owned Surface or null
	Code<void(gaddr<struct Form>, gaddr<const char>, Surface)> background_hook; // 0x56c, cdecl background draw callback
	Code<void()> draw_hook;            // 0x570, thiscall, called before its paint as it is refreshed, or null
};
static_assert(offsetof(FormLayout, surface) == 0x274);
static_assert(offsetof(FormLayout, frame_sprites) == 0x52c);
static_assert(offsetof(FormLayout, background_surface) == 0x568);
static_assert(offsetof(FormLayout, background_hook) == 0x56c);
static_assert(offsetof(FormLayout, draw_hook) == 0x570);
static_assert(sizeof(FormLayout) == 0x574);

struct Form : View<Form, FormLayout> {
	using View::View;
	CIV3_FIELDS(window, surface, frame_sprites, background_surface, background_hook, draw_hook)
	CIV3_VIRTUAL(draw_caption, 0x168, void(gaddr<const char>, Surface))

	static constexpr uint32_t surface_at = 0x274;

	// Fixed adjustment from the embedded Surface used by the second vtable.
	static Form from_surface(Surface surface) {
		return civ3::containing<Form>(surface, surface_at);
	}

	// The form of a slot's thunk entered with `self` where a class has the
	// form as a virtual base: `self` less the vtordisp, the dword before it
	// (the thunks' `sub ecx, [ecx-4]`).
	static Form of_vtordisp(const rc::Cpu&, Form self) { return self.adjusted_this(); }
};

// The control (constructor `control_construct`, 0x0060ad90), a form that
// the player clicks, the base of the button,
// 0x630 bytes, as far as the button reads it.
struct ControlLayout {
	embed<Form> form;                  // 0x000
	int32_t unknown_574;               // 0x574, 0 from the button's constructor
	int32_t unknown_578;               // 0x578, 0 from the button's constructor; its state, which a group sets
	embed<EngineTimer> hover_timer;    // 0x57c, which shows the tooltip after the hover delay
	int32_t repeat_delay;              // 0x5ac, ms before a held press repeats, or -1 for none
	int32_t repeat_interval;           // 0x5b0, ms between repeats, or the delay for none above 0
	embed<EngineTimer> repeat_timer;   // 0x5b4
	int32_t hovered;                   // 0x5e4, 1 while the pointer is over it
	int32_t id;                        // 0x5e8, which the parent is told of a click
	uint32_t unknown_5ec, unknown_5f0; // 0x5ec, from the defaults at 0x0073000c
	gaddr<int8_t> text;                  // 0x5f4, a block of the heap, or null
	gaddr<int8_t> tooltip;               // 0x5f8, a block of the heap, or null
	// Settings that each return the old value as they are set [guess: the
	// text's alignment and the sounds of a click].
	int32_t setting_5fc;               // 0x5fc, a byte's worth
	int32_t setting_600;               // 0x600
	int32_t setting_604;               // 0x604
	int32_t setting_608;               // 0x608
	int32_t setting_60c;               // 0x60c
	int32_t setting_610;               // 0x610
	int32_t pressed;                   // 0x614, 1 while held down
	uint32_t min_press;                // 0x618, ms a press lasts at least before its release
	uint32_t pressed_at;               // 0x61c, timeGetTime's at the press
	uint32_t group;                    // 0x620, a radio group, which nothing sets
	uint32_t quiet;                    // 0x624, non-zero: its press and click tell no one
	Code<void(int32_t)> click_callback; // 0x628, cdecl (id), or 0
	Code<void(int32_t)> press_callback; // 0x62c, cdecl (id), or 0
};
static_assert(offsetof(ControlLayout, id) == 0x5e8);
static_assert(offsetof(ControlLayout, text) == 0x5f4);
static_assert(offsetof(ControlLayout, tooltip) == 0x5f8);
static_assert(offsetof(ControlLayout, setting_5fc) == 0x5fc);
static_assert(offsetof(ControlLayout, setting_610) == 0x610);
static_assert(offsetof(ControlLayout, hover_timer) == 0x57c);
static_assert(offsetof(ControlLayout, repeat_timer) == 0x5b4);
static_assert(offsetof(ControlLayout, hovered) == 0x5e4);
static_assert(offsetof(ControlLayout, pressed) == 0x614);
static_assert(offsetof(ControlLayout, press_callback) == 0x62c);
static_assert(sizeof(ControlLayout) == 0x630);

struct Control : View<Control, ControlLayout> {
	using View::View;
	CIV3_FIELDS(form, unknown_574, unknown_578, hover_timer, repeat_delay, repeat_interval, repeat_timer, hovered, id,
	            unknown_5ec, unknown_5f0, text, tooltip, setting_5fc, setting_600, setting_604, setting_608, setting_60c,
	            setting_610, pressed, min_press, pressed_at, group, quiet, click_callback, press_callback)
};

// The button (constructor `button_construct`, 0x00609f50; vtable
// button_vtable, its surface's button_part_vtable), 0x6d4
// bytes, which operator new makes for a popup's choices. Its art is three
// (one a state) of each of ten kinds, a fill and nine frame pieces' sprites,
// which the button's defaults (button_art) give it and a popup its own.
struct ButtonLayout {
	embed<Control> control;            // 0x000
	int32_t unknown_630;               // 0x630, 1000 from the constructor
	int32_t unknown_634;               // 0x634, -1 from the constructor
	gaddr<int8_t> sound;                 // 0x638, str_mouseoverleft from the constructor [guess: the sound of the mouse over it]
	int32_t unknown_63c[3];            // 0x63c, -1 from the constructor
	gaddr<struct SurfaceFrame> state_fills[3]; // 0x648, the states' fills (descriptions that 0x00600640 draws), or 0
	// Its pictures (sprites) [C3X's: normal, under the mouse, pressed],
	// 0 from the constructor, its alpha's and its canvas [guess].
	gaddr<Sprite> images[3];           // 0x654
	gaddr<Sprite> alpha;                 // 0x660
	gaddr<Surface> unknown_664;        // 0x664
	gaddr<Sprite> piece_sprites[9][3]; // 0x668, the other nine kinds: the sprites of a frame's pieces (button_draw's draw_pieces), by state
};
static_assert(offsetof(ButtonLayout, unknown_630) == 0x630);
static_assert(offsetof(ButtonLayout, sound) == 0x638);
static_assert(offsetof(ButtonLayout, unknown_63c) == 0x63c);
static_assert(offsetof(ButtonLayout, state_fills) == 0x648);
static_assert(offsetof(ButtonLayout, images) == 0x654);
static_assert(offsetof(ButtonLayout, alpha) == 0x660);
static_assert(offsetof(ButtonLayout, piece_sprites) == 0x668);
static_assert(sizeof(ButtonLayout) == 0x6d4);

struct Button : View<Button, ButtonLayout> {
	using View::View;
	CIV3_FIELDS(control, unknown_630, unknown_634, sound, unknown_63c, state_fills, images, alpha, unknown_664,
	            piece_sprites)

	static constexpr uint32_t size = 0x6d4;
	// What a toggle button's window is made with besides the button's own
	// style (button_create).
	static constexpr uint32_t style = 0x220, toggle_style = 0x8000, made_style = 0x1000000;

	// What button_create and button_set_tooltip return.
	enum Error : int32_t {
		ok = 0,
		no_parent = 3,
		out_of_memory = 4,
	};
};

namespace ui {

// The windows' shared state, which the window system keeps in ui_defaults,
// by its offsets there (its 0x64 is window_handling): the windows that hold the
// input [guess: the pressed one and the one that holds the mouse], the first
// told it was let go as it closes; the windows under the mouse,
// forgotten as one of them or a window that holds them closes; and the modal
// windows' stack (its count, and its top's window and its other value
// [guess]), whose windows and other values are modal_windows and
// modal_others. The cells that are globals of their own have their names.
CIV3_GLOBAL(window_handling, window_handling, gaddr<Window>);

namespace window_state {
// Offsets within WindowInputState and the adjoining modal state (ui_defaults at 0x00cad338).
constexpr uint32_t input = 0x68, input2 = 0x6c;
constexpr uint32_t hovered_window = 0x78, hovered_window2 = 0x7c;
// Which button the last press was (1 the left), and the buttons' hooks of a
// click on the ids -1 and -2 and of the pointer entering them, as the startup
// sets them.
constexpr uint32_t left_pressed = 0x80;
constexpr uint32_t ok_click_hook = 0x44, cancel_click_hook = 0x48,
                   button_hover_hook = 0x4c;
constexpr uint32_t modal_other = 0x88, modal_window = 0x8c, modal_count = 0x90;
} // namespace window_state

struct WindowInputStateLayout {
	static constexpr bool partial = true;

	uint8_t before_hooks[0x44];
	Code<void()> ok_click_hook, cancel_click_hook, button_hover_hook;
	uint8_t before_capture[0x68 - 0x50];
	gaddr<Window> input, input2;
	uint8_t before_hover[0x78 - 0x70];
	gaddr<Window> hovered_window, hovered_window2;
	uint32_t last_button;
};
static_assert(offsetof(WindowInputStateLayout, ok_click_hook) == window_state::ok_click_hook);
static_assert(offsetof(WindowInputStateLayout, button_hover_hook) == window_state::button_hover_hook);
static_assert(offsetof(WindowInputStateLayout, input) == window_state::input);
static_assert(offsetof(WindowInputStateLayout, input2) == window_state::input2);
static_assert(offsetof(WindowInputStateLayout, hovered_window) == window_state::hovered_window);
static_assert(offsetof(WindowInputStateLayout, hovered_window2) == window_state::hovered_window2);
static_assert(offsetof(WindowInputStateLayout, last_button) == window_state::left_pressed);

struct WindowInputState : View<WindowInputState, WindowInputStateLayout> {
	using View::View;
	CIV3_FIELDS(ok_click_hook, cancel_click_hook, button_hover_hook, input, input2, hovered_window, hovered_window2, last_button)
};

CIV3_GLOBAL(the_window_input_state, ui_defaults, WindowInputState);

// The window's methods (civ3/ui/window.cpp): its open (its slot 4), which
// shows it with `how` (Window::Open) where it is made and not open; its
// close (slot 8); its leaving the modal windows' stack (slot 0x114); a
// form's refresh (slot 0x124), its paint where it is shown and not being
// drawn; and the focus moved to `control` (slot 0x130) where its list of
// controls has it.
void window_open(rc::Cpu& c, Window self, uint32_t how);
void window_close(rc::Cpu& c, Window self);
void window_end_modal(rc::Cpu& c, Window self);
void window_refresh(rc::Cpu& c, Form self);
void window_focus(rc::Cpu& c, Window self, Window control);

// focus_lost set to `control`, by window_focus and window_focus_next, the
// only code that writes it; and the count of those writes, by which the file
// browser tells a control it lost while it runs from one left from before
// (docs/re/departures.md, "The file browser's lost focus").
void set_focus_lost(rc::Cpu& c, Window control);
uint64_t focus_lost_writes();

// The getters of a form and of the screen, which the compiler inlines: the
// form's surface's width and height (its jgl
// surface's slots 0xd8 and 0xdc, 0 without one), and the screen's (jgl's
// slots 0xa8 and 0xac, 0 without jgl).
// Each also asked from `depth` below the entry esp, below the caller's kept
// locals.
inline int32_t form_width(rc::Cpu& c, uint32_t depth, const Form& f) {
	const JglSurface surface(c, f.surface().jgl_surface());
	return surface ? surface.width_at(c, depth) : 0;
}
inline int32_t form_height(rc::Cpu& c, uint32_t depth, const Form& f) {
	const JglSurface surface(c, f.surface().jgl_surface());
	return surface ? surface.height_at(c, depth) : 0;
}
inline int32_t screen_width(rc::Cpu& c, uint32_t depth) {
	const engine::WindowGraphics graphics = *engine::window_graphics(c);
	return graphics ? static_cast<int32_t>(graphics.width_at(c, depth)) : 0;
}
inline int32_t screen_height(rc::Cpu& c, uint32_t depth) {
	const engine::WindowGraphics graphics = *engine::window_graphics(c);
	return graphics ? static_cast<int32_t>(graphics.height_at(c, depth)) : 0;
}
inline int32_t form_width(rc::Cpu& c, const Form& f) { return form_width(c, 0, f); }
inline int32_t form_height(rc::Cpu& c, const Form& f) { return form_height(c, 0, f); }
inline int32_t screen_width(rc::Cpu& c) { return screen_width(c, 0); }
inline int32_t screen_height(rc::Cpu& c) { return screen_height(c, 0); }

// The button's constructor: the control's, then the button's vtables,
// defaults and art (button_art). Its `this`.
Button button_construct(rc::Cpu& c, Button self);

// The button's destructor: its own vtables put back over a derived
// class's, then its members' and its base's destructors.
void button_destruct(rc::Cpu& c, Button self);

// Makes the button's window, of the given place and size in `parent` (none
// is an error), with its text (copied into a block of the heap, or none),
// its id, and its style, a toggle's if `toggle`; then its text's styles and
// fonts are the buttons' defaults, and it is drawn. 0, or an error: of the
// heap, or the window's.
int32_t button_create(rc::Cpu& c, Button self, gaddr<const char> text, int32_t id, int32_t x, int32_t y,
                      int32_t width, int32_t height, gaddr<void> parent, uint32_t toggle);

// The button's tooltip: the old one freed, `text` copied into a block of
// the heap, or none. 0, or Button::out_of_memory.
int32_t button_set_tooltip(rc::Cpu& c, Button self, gaddr<const char> text);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::window_open, window_open);
CIV3_NATIVE(thiscall, civ3::ui::window_close, window_close);
CIV3_NATIVE(thiscall, civ3::ui::window_end_modal, window_end_modal);
CIV3_NATIVE(thiscall, civ3::ui::window_refresh, window_refresh);
CIV3_NATIVE(thiscall, civ3::ui::window_focus, window_focus);
CIV3_NATIVE(thiscall, civ3::ui::button_construct, button_construct);
CIV3_NATIVE(thiscall, civ3::ui::button_destruct, button_destruct);
CIV3_NATIVE(thiscall, civ3::ui::button_create, button_create);
CIV3_NATIVE(thiscall, civ3::ui::button_set_tooltip, button_set_tooltip);

namespace civ3::engine {
uint32_t window_set_cursor_image(rc::Cpu& c, Window window, gaddr<Sprite> image, int32_t x, int32_t y);
uint32_t window_shown(rc::Cpu& c, civ3::Window window);
void window_to_screen(rc::Cpu& c, Window window, gaddr<int32_t> x, gaddr<int32_t> y);
void window_set_border(rc::Cpu& c, Window window, int32_t border);
void window_invalidate(rc::Cpu& c, civ3::Window window, civ3::UiRect rect);
void window_invalidate_child(rc::Cpu& c, civ3::Window window, civ3::UiRect rect);
void window_from_screen(rc::Cpu& c, civ3::Window window, civ3::gaddr<int32_t> x, civ3::gaddr<int32_t> y);
void window_origin_from_screen(rc::Cpu& c, civ3::Window window, civ3::gaddr<int32_t> x, civ3::gaddr<int32_t> y);
void window_outer_rect(rc::Cpu& c, civ3::Window window, civ3::UiRect rect);
void window_set_title(rc::Cpu& c, civ3::Window window, gaddr<const char> text);
void window_add_child(rc::Cpu& c, civ3::Window window, civ3::Window child);
void window_remove_child(rc::Cpu& c, civ3::Window window, civ3::Window child);
void window_unregister_control(rc::Cpu& c, civ3::Window window);
uint32_t window_contains(rc::Cpu& c, civ3::Window window, civ3::Window child);
void window_inner_rect(rc::Cpu& c, civ3::Window window, civ3::UiRect rect);
void window_outer_size(rc::Cpu& c, civ3::Window window, gaddr<int32_t> width, gaddr<int32_t> height);
void window_inner_size(rc::Cpu& c, civ3::Window window, gaddr<int32_t> width, gaddr<int32_t> height);
}
CIV3_NATIVE(thiscall, civ3::engine::window_shown, window_shown);
CIV3_NATIVE(thiscall, civ3::engine::window_to_screen, window_to_screen);
CIV3_NATIVE(thiscall, civ3::engine::window_set_border, window_set_border);
CIV3_NATIVE(thiscall, civ3::engine::window_invalidate, window_invalidate);
CIV3_NATIVE(thiscall, civ3::engine::window_invalidate_child, window_invalidate_child);
CIV3_NATIVE(thiscall, civ3::engine::window_from_screen, window_from_screen);
CIV3_NATIVE(thiscall, civ3::engine::window_outer_rect, window_outer_rect);
CIV3_NATIVE(thiscall, civ3::engine::window_inner_rect, window_inner_rect);
CIV3_NATIVE(thiscall, civ3::engine::window_outer_size, window_outer_size);
CIV3_NATIVE(thiscall, civ3::engine::window_inner_size, window_inner_size);
CIV3_NATIVE(thiscall, civ3::engine::window_set_title, window_set_title);
CIV3_NATIVE(thiscall, civ3::engine::window_add_child, window_add_child);
CIV3_NATIVE(thiscall, civ3::engine::window_contains, window_contains);
CIV3_NATIVE(thiscall, civ3::engine::window_remove_child, window_remove_child);
CIV3_NATIVE(thiscall, civ3::engine::window_unregister_control, window_unregister_control);
CIV3_NATIVE(thiscall, civ3::engine::window_origin_from_screen, window_origin_from_screen);

CIV3_NATIVE(thiscall, civ3::engine::window_set_cursor_image, window_set_cursor_image);
