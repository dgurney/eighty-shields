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
void window_from_pointer(rc::Cpu& c, Window window, gaddr<int32_t> x, gaddr<int32_t> y) {
	if (!x || !y) return;
	if (const Ptr<WindowGraphics> graphics = window_graphics(c)) graphics->screen_to_client(c, x, y);
	direct<window_from_screen>(c, window, x, y);
	if (window != *host_window(c)) return;
	civ3::storage_t<UiRect> corner_storage{};
	const UiRect corner = civ3::local_view<UiRect>(corner_storage);
	corner.left() = 0;
	corner.top() = 0;
	if (const Ptr<WindowGraphics> graphics = window_graphics(c)) graphics->window_rect_at(c, 16, corner);
	deref(c, x) = static_cast<int32_t>(static_cast<uint32_t>(deref(c, x).get()) - corner.left().get());
	deref(c, y) = static_cast<int32_t>(static_cast<uint32_t>(deref(c, y).get()) - corner.top().get());
}

// 0x00609d90 places the host over its outer rectangle, then moves its
// game window to the host's origin.
void window_set_host(rc::Cpu& c, Window window) {
	host_window(c) = window;
	if (!window) return;
	civ3::storage_t<UiRect> bounds_storage{};
	const UiRect bounds = civ3::local_view<UiRect>(bounds_storage);
	bounds.left() = window.area_left();
	bounds.top() = window.area_top();
	bounds.right() = window.area_right();
	bounds.bottom() = window.area_bottom();
	direct_at<window_outer_rect>(c, 16, window, bounds);
	const Window again = *host_window(c);
	const uint32_t left = static_cast<uint32_t>(bounds.left().get()) + again.left().get();
	const uint32_t right = static_cast<uint32_t>(bounds.right().get()) + again.left().get();
	const uint32_t top = static_cast<uint32_t>(bounds.top().get()) + again.top().get();
	const uint32_t bottom = static_cast<uint32_t>(bounds.bottom().get()) + again.top().get();
	if (const Ptr<WindowGraphics> graphics = window_graphics(c))
		graphics->place_window_at(c, 16, left, top, right - left, bottom - top);
	direct<window_move>(c, *host_window(c), 0, 0);
}

} // namespace civ3::engine

CIV3_ADAPTER(window_from_pointer, civ3::engine::window_from_pointer);
CIV3_ADAPTER(window_set_host, civ3::engine::window_set_host);
