#include "civ3/engine/window.h"
#include "civ3/engine/state.h"
#include "civ3/engine/window_graphics.h"
#include "platform/input.h"
#include "platform/window.h"

// 0x006033e0 confines the pointer only while the captured window's host has focus.
uint32_t civ3::Window::capture(UiRect* requested) {
	Window* window = this;
	UiRect* bounds = &engine::capture_bounds();
	if (requested) {
		bounds->left = requested->left;
		bounds->top = requested->top;
		bounds->right = requested->right;
		bounds->bottom = requested->bottom;
	} else {
		bounds->left = window->area_left;
		bounds->top = window->area_top;
		bounds->right = window->area_right;
		bounds->bottom = window->area_bottom;
		window->Window::invalidate(bounds);
	}
	engine::captured_window() = window;
	if (!window->Window::shown()) return 0;
	// The original compares the foreground window with the game's; it
	// answers the foreground window, none, where they differ.
	return platform::window::has_focus() ? platform::input::confine_cursor(true) : 0;
}

void civ3::Window::release_capture() {
	Window* window = this;
	if (engine::captured_window() == window) {
		platform::input::confine_cursor(false);
		engine::captured_window() = nullptr;
	}
}

namespace civ3::engine {

// 0x00604570: the primary button held: all bits set, or none. The original asks
// for the left button and flips it where the buttons are swapped, which the
// host never reports.
uint32_t engine_primary_mouse_down() {
	return platform::input::is_mouse_button_down(platform::input::Button::left) ? 0xffffffffu : 0;
}

} // namespace civ3::engine

