#include "civ3/engine/native/window_capture.h"
#include "civ3/engine/window_graphics.h"
#include "platform/input.h"

namespace civ3::engine {

// 0x006033e0 confines the pointer only while the captured window's host has focus.
uint32_t window_capture(Window window, UiRect requested) {
	const UiRect bounds = capture_bounds();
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
		window_invalidate(window, bounds);
	}
	captured_window() = window;
	if (!window_shown(window)) return 0;
	const uint32_t handle = window_graphics()->window_handle();
	const uint32_t foreground = platform::input::foreground_window();
	return foreground == handle ? platform::input::confine_cursor(true) : foreground;
}

void window_release_capture(Window window) {
	if (*captured_window() == window) {
		platform::input::confine_cursor(false);
		captured_window() = nullptr;
	}
}

uint32_t engine_primary_mouse_down() {
	const int16_t state = static_cast<int16_t>(platform::input::asynchronous_key_state(1));
	return platform::input::metric(23) ^ static_cast<uint32_t>(static_cast<int32_t>(state) >> 15);
}

} // namespace civ3::engine

