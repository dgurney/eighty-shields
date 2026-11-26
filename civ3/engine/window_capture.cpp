#include "civ3/engine/native/window_capture.h"
#include "civ3/engine/window_graphics.h"
#include "platform/input.h"

namespace civ3::engine {

// 0x006033e0 confines the pointer only while the captured window's host has focus.
uint32_t window_capture(rc::Cpu& c, Window window, UiRect requested) {
	const UiRect bounds = capture_bounds(c);
	if (requested) {
		bounds.left() = requested.left();
		bounds.top() = requested.top();
		bounds.right() = requested.right();
		bounds.bottom() = requested.bottom();
	} else {
		bounds.left() = window.area_left();
		bounds.top() = window.area_top();
		bounds.right() = window.area_right();
		bounds.bottom() = window.area_bottom();
		direct<window_invalidate>(c, window, bounds);
	}
	captured_window(c) = window;
	if (!direct<window_shown>(c, window)) return 0;
	const uint32_t handle = window_graphics(c)->window_handle(c);
	const uint32_t foreground = platform::input::foreground_window(c);
	return foreground == handle ? platform::input::confine_cursor(c, civ3::to_platform(bounds)) : foreground;
}

void window_release_capture(rc::Cpu& c, Window window) {
	if (*captured_window(c) == window) {
		platform::input::confine_cursor(c, 0);
		captured_window(c) = nullptr;
	}
}

uint32_t engine_primary_mouse_down(rc::Cpu& c) {
	const int16_t state = static_cast<int16_t>(platform::input::asynchronous_key_state(c, 1));
	return platform::input::metric(c, 23) ^ static_cast<uint32_t>(static_cast<int32_t>(state) >> 15);
}

} // namespace civ3::engine

CIV3_ADAPTER(window_capture, civ3::engine::window_capture);
CIV3_ADAPTER(window_release_capture, civ3::engine::window_release_capture);
CIV3_ADAPTER(engine_primary_mouse_down, civ3::engine::engine_primary_mouse_down);
