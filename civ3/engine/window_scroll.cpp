#include "civ3/engine/native/window_scroll.h"
#include "civ3/guest/override.h"
#include "civ3/ui/scroll_bar.h"

namespace civ3::engine {

void window_scroll_v_to(rc::Cpu& c, Window window, int32_t position) {
	const uint32_t bar = window.scroll_v();
	if (bar) civ3::direct<civ3::ui::scroll_bar_set_position>(c, civ3::ScrollBar(c, bar), position);
}

void window_scroll_h_to(rc::Cpu& c, Window window, int32_t position) {
	const uint32_t bar = window.scroll_h();
	if (bar) civ3::direct<civ3::ui::scroll_bar_set_position>(c, civ3::ScrollBar(c, bar), position);
}

void window_scroll_v_range(rc::Cpu& c, Window window, int32_t minimum, int32_t maximum) {
	const uint32_t bar = window.scroll_v();
	if (bar) civ3::direct<civ3::ui::scroll_bar_set_range>(c, civ3::ScrollBar(c, bar), minimum, maximum);
}

void window_scroll_h_range(rc::Cpu& c, Window window, int32_t minimum, int32_t maximum) {
	const uint32_t bar = window.scroll_h();
	if (bar) civ3::direct<civ3::ui::scroll_bar_set_range>(c, civ3::ScrollBar(c, bar), minimum, maximum);
}

void window_scroll_v_page(rc::Cpu& c, Window window, int32_t page) {
	const uint32_t bar = window.scroll_v();
	if (bar) civ3::ScrollBar(c, bar).page() = page;
}

void window_scroll_h_page(rc::Cpu& c, Window window, int32_t page) {
	const uint32_t bar = window.scroll_h();
	if (bar) civ3::ScrollBar(c, bar).page() = page;
}

} // namespace civ3::engine

CIV3_ADAPTER(window_scroll_v_to, civ3::engine::window_scroll_v_to);
CIV3_ADAPTER(window_scroll_h_to, civ3::engine::window_scroll_h_to);
CIV3_ADAPTER(window_scroll_v_range, civ3::engine::window_scroll_v_range);
CIV3_ADAPTER(window_scroll_h_range, civ3::engine::window_scroll_h_range);
CIV3_ADAPTER(window_scroll_v_page, civ3::engine::window_scroll_v_page);
CIV3_ADAPTER(window_scroll_h_page, civ3::engine::window_scroll_h_page);
