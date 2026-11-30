// The window that the game's own (host) window takes its frame from
// (0x00cad30c): set by window_set_host, which moves the host window over
// its outer rectangle; and the pointer's conversion to a window's
// coordinates, which subtracts the host window's corner for that window.
#include "civ3/engine/window.h"
#include "civ3/engine/state.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/guest/global.h"

// 0x00604500 converts through jgl and removes the host window's corner.
// Shutdown leaves no jgl, so the corner remains zero here.
void civ3::Window::from_pointer(int32_t* x, int32_t* y) {
	Window* window = this;
	if (!x || !y) return;
	if (engine::WindowGraphics* graphics = engine::window_graphics()) graphics->screen_to_client(x, y);
	window->Window::from_screen(x, y);
	if (window != engine::host_window()) return;
	UiRect corner_storage{};
	UiRect* corner = &corner_storage;
	corner->left = 0;
	corner->top = 0;
	if (engine::WindowGraphics* graphics = engine::window_graphics()) graphics->window_rect(corner);
	(*x) = static_cast<int32_t>(static_cast<uint32_t>((*x)) - corner->left);
	(*y) = static_cast<int32_t>(static_cast<uint32_t>((*y)) - corner->top);
}

// 0x00609d90 places the host over its outer rectangle, then moves its
// game window to the host's origin.
void civ3::engine::window_set_host(Window* window) {
	engine::host_window() = window;
	if (!window) return;
	UiRect bounds_storage{};
	UiRect* bounds = &bounds_storage;
	bounds->left = window->area_left;
	bounds->top = window->area_top;
	bounds->right = window->area_right;
	bounds->bottom = window->area_bottom;
	window->Window::outer_rect(bounds);
	Window* again = engine::host_window();
	const uint32_t left = static_cast<uint32_t>(bounds->left) + again->left;
	const uint32_t right = static_cast<uint32_t>(bounds->right) + again->left;
	const uint32_t top = static_cast<uint32_t>(bounds->top) + again->top;
	const uint32_t bottom = static_cast<uint32_t>(bounds->bottom) + again->top;
	if (engine::WindowGraphics* graphics = engine::window_graphics())
		graphics->place_window(left, top, right - left, bottom - top);
	engine::host_window()->Window::move(0, 0);
}

