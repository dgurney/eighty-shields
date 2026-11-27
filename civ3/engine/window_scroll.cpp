#include "civ3/engine/native/window_scroll.h"
#include "civ3/guest/override.h"
#include "civ3/ui/scroll_bar.h"

namespace civ3::engine {

void window_scroll_v_to(Window window, int32_t position) {
	const ScrollBar bar = window.scroll_v()->as<ScrollBar>();
	if (bar) civ3::ui::scroll_bar_set_position(bar, position);
}

void window_scroll_h_to(Window window, int32_t position) {
	const ScrollBar bar = window.scroll_h()->as<ScrollBar>();
	if (bar) civ3::ui::scroll_bar_set_position(bar, position);
}

void window_scroll_v_range(Window window, int32_t minimum, int32_t maximum) {
	const ScrollBar bar = window.scroll_v()->as<ScrollBar>();
	if (bar) civ3::ui::scroll_bar_set_range(bar, minimum, maximum);
}

void window_scroll_h_range(Window window, int32_t minimum, int32_t maximum) {
	const ScrollBar bar = window.scroll_h()->as<ScrollBar>();
	if (bar) civ3::ui::scroll_bar_set_range(bar, minimum, maximum);
}

void window_scroll_v_page(Window window, int32_t page) {
	const ScrollBar bar = window.scroll_v()->as<ScrollBar>();
	if (bar) bar.page() = page;
}

void window_scroll_h_page(Window window, int32_t page) {
	const ScrollBar bar = window.scroll_h()->as<ScrollBar>();
	if (bar) bar.page() = page;
}

} // namespace civ3::engine

