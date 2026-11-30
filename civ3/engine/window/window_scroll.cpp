#include "civ3/engine/window.h"
#include "civ3/guest/override.h"
#include "civ3/ui/scroll_bar.h"

namespace civ3::engine {

void window_scroll_v_to(Window* window, int32_t position) {
	ScrollBar* bar = static_cast<ScrollBar*>(window->scroll_v);
	if (bar) civ3::ui::scroll_bar_set_position(bar, position);
}

void window_scroll_h_to(Window* window, int32_t position) {
	ScrollBar* bar = static_cast<ScrollBar*>(window->scroll_h);
	if (bar) civ3::ui::scroll_bar_set_position(bar, position);
}

void window_scroll_v_range(Window* window, int32_t minimum, int32_t maximum) {
	ScrollBar* bar = static_cast<ScrollBar*>(window->scroll_v);
	if (bar) civ3::ui::scroll_bar_set_range(bar, minimum, maximum);
}

void window_scroll_h_range(Window* window, int32_t minimum, int32_t maximum) {
	ScrollBar* bar = static_cast<ScrollBar*>(window->scroll_h);
	if (bar) civ3::ui::scroll_bar_set_range(bar, minimum, maximum);
}

void window_scroll_v_page(Window* window, int32_t page) {
	ScrollBar* bar = static_cast<ScrollBar*>(window->scroll_v);
	if (bar) bar->page = page;
}

void window_scroll_h_page(Window* window, int32_t page) {
	ScrollBar* bar = static_cast<ScrollBar*>(window->scroll_h);
	if (bar) bar->page = page;
}

} // namespace civ3::engine

