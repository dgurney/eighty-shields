// The window that the game's own (host) window takes its frame from
// (0x00cad30c): set by window_set_host, which moves the host window over
// its outer rectangle; and the pointer's conversion to a window's
// coordinates, which subtracts the host window's corner for that window.
#include "civ3/engine/native/window_host.h"
#include "civ3/engine/native/window_manager.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/guest/bytes.h"

namespace civ3::engine {

// 0x00604500 converts through jgl and removes the host window's corner.
// Shutdown leaves no jgl, so the corner remains zero here.
void window_from_pointer(Window window, gaddr<int32_t> x, gaddr<int32_t> y) {
	if (!x || !y) return;
	if (const Ptr<WindowGraphics> graphics = window_graphics()) graphics->screen_to_client(x, y);
	window_from_screen(window, x, y);
	if (window != *host_window()) return;
	civ3::storage_t<UiRect> corner_storage{};
	const UiRect corner = civ3::local_view<UiRect>(corner_storage);
	corner.left() = 0;
	corner.top() = 0;
	if (const Ptr<WindowGraphics> graphics = window_graphics()) graphics->window_rect(corner);
	deref(x) = static_cast<int32_t>(static_cast<uint32_t>(deref(x).get()) - corner.left().get());
	deref(y) = static_cast<int32_t>(static_cast<uint32_t>(deref(y).get()) - corner.top().get());
}

// 0x00609d90 places the host over its outer rectangle, then moves its
// game window to the host's origin.
void window_set_host(Window window) {
	host_window() = window;
	if (!window) return;
	civ3::storage_t<UiRect> bounds_storage{};
	const UiRect bounds = civ3::local_view<UiRect>(bounds_storage);
	bounds.left() = window.area_left();
	bounds.top() = window.area_top();
	bounds.right() = window.area_right();
	bounds.bottom() = window.area_bottom();
	window_outer_rect(window, bounds);
	const Window again = *host_window();
	const uint32_t left = static_cast<uint32_t>(bounds.left().get()) + again.left().get();
	const uint32_t right = static_cast<uint32_t>(bounds.right().get()) + again.left().get();
	const uint32_t top = static_cast<uint32_t>(bounds.top().get()) + again.top().get();
	const uint32_t bottom = static_cast<uint32_t>(bounds.bottom().get()) + again.top().get();
	if (const Ptr<WindowGraphics> graphics = window_graphics())
		graphics->place_window(left, top, right - left, bottom - top);
	window_move(*host_window(), 0, 0);
}

} // namespace civ3::engine

