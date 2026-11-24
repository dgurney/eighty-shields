// The input and modal-window fields in the engine's ui_defaults object.
#pragma once

#include "civ3/ui/controls.h"
#include "civ3/engine/drawing.h"

namespace civ3::engine {

struct WindowSystemStateLayout {
	gaddr<DrawingFont> tooltip_font;
	uint8_t pad0[0x10 - 4];
	uint32_t tooltip_background;
	uint8_t pad0b[0x28 - 0x14];
	gaddr<Window> moved_over;
	uint8_t pad1[0x3c - 0x2c];
	Code<uint32_t(int32_t, int32_t)> left_press_callback, right_press_callback;
	uint8_t pad1b[0x50 - 0x44];
	uint32_t pointer_in_frame;
	uint32_t drag_hit;
	gaddr<Window> drag_window;
	int32_t drag_x, drag_y;
	gaddr<Window> handling;
	gaddr<Window> input_holder, secondary_input_holder;
	gaddr<Window> keyboard_focus, current_input_target;
	gaddr<Window> hovered_window, secondary_hovered_window;
	uint32_t left_pressed;
	uint32_t presenting;
	gaddr<Window> modal_other, modal_window;
	int32_t modal_count;
	uint8_t pad3[4];
	gaddr<Window> fallback_input;
};
static_assert(offsetof(WindowSystemStateLayout, tooltip_background) == 0x10);
static_assert(offsetof(WindowSystemStateLayout, moved_over) == 0x28);
static_assert(offsetof(WindowSystemStateLayout, left_press_callback) == 0x3c);
static_assert(offsetof(WindowSystemStateLayout, right_press_callback) == 0x40);
static_assert(offsetof(WindowSystemStateLayout, pointer_in_frame) == 0x50);
static_assert(offsetof(WindowSystemStateLayout, handling) == 0x64);
static_assert(offsetof(WindowSystemStateLayout, input_holder) == 0x68);
static_assert(offsetof(WindowSystemStateLayout, secondary_input_holder) == 0x6c);
static_assert(offsetof(WindowSystemStateLayout, keyboard_focus) == 0x70);
static_assert(offsetof(WindowSystemStateLayout, current_input_target) == 0x74);
static_assert(offsetof(WindowSystemStateLayout, hovered_window) == 0x78);
static_assert(offsetof(WindowSystemStateLayout, secondary_hovered_window) == 0x7c);
static_assert(offsetof(WindowSystemStateLayout, left_pressed) == 0x80);
static_assert(offsetof(WindowSystemStateLayout, presenting) == 0x84);
static_assert(offsetof(WindowSystemStateLayout, modal_other) == 0x88);
static_assert(offsetof(WindowSystemStateLayout, modal_window) == 0x8c);
static_assert(offsetof(WindowSystemStateLayout, modal_count) == 0x90);
static_assert(offsetof(WindowSystemStateLayout, fallback_input) == 0x98);
static_assert(sizeof(WindowSystemStateLayout) == 0x9c);

struct WindowSystemState : View<WindowSystemState, WindowSystemStateLayout> {
	using View::View;
	CIV3_FIELDS(tooltip_font, tooltip_background, moved_over, left_press_callback, right_press_callback, pointer_in_frame, drag_hit, drag_window, drag_x, drag_y, handling, input_holder,
	            secondary_input_holder, keyboard_focus, current_input_target, hovered_window, secondary_hovered_window,
	            left_pressed, presenting, modal_other, modal_window, modal_count, fallback_input)
};

CIV3_GLOBAL(window_system, ui_defaults, WindowSystemState);
CIV3_GLOBAL(modal_windows, modal_windows, gaddr<Window>[4]);
CIV3_GLOBAL(modal_companions, modal_others, gaddr<Window>[4]);

} // namespace civ3::engine
