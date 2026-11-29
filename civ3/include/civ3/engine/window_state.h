// The input and modal-window fields in the engine's ui_defaults object.
#pragma once

#include "civ3/engine/drawing.h"
#include "civ3/guest/code.h"
#include "civ3/guest/override.h"

namespace civ3 {
struct Window;
}

namespace civ3::engine {

struct WindowSystemStateLayout {
	gaddr<DrawingFont> tooltip_font;
	uint8_t pad0[0x10 - 4];
	uint32_t tooltip_background;
	uint8_t pad0b[0x28 - 0x14];
	gaddr<Window> moved_over;
	uint8_t pad1[0x34 - 0x2c];
	Code<uint32_t()> after_key;
	Code<void(uint32_t)> key_hook;
	Code<uint32_t(int32_t, int32_t)> left_press_callback, right_press_callback;
	Code<void()> ok_click, cancel_click, button_hover;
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
struct WindowSystemState : View<WindowSystemState, WindowSystemStateLayout> {
	using View::View;
	CIV3_FIELDS(tooltip_font, tooltip_background, moved_over, after_key, key_hook, left_press_callback, right_press_callback, ok_click, cancel_click, button_hover, pointer_in_frame, drag_hit, drag_window, drag_x, drag_y, handling, input_holder,
	            secondary_input_holder, keyboard_focus, current_input_target, hovered_window, secondary_hovered_window,
	            left_pressed, presenting, modal_other, modal_window, modal_count, fallback_input)
};

} // namespace civ3::engine
