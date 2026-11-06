#include "civ3/ui/scroll_bar.h"

CIV3_THISCALL(window_scroll_v_to, 1) {
	const uint32_t bar = civ3::Window(c, c.ecx).scroll_v();
	if (bar) civ3::direct<civ3::ui::scroll_bar_set_position>(c, civ3::ScrollBar(c, bar), static_cast<int32_t>(A(0)));
	return 0;
}

CIV3_THISCALL(window_scroll_h_to, 1) {
	const uint32_t bar = civ3::Window(c, c.ecx).scroll_h();
	if (bar) civ3::direct<civ3::ui::scroll_bar_set_position>(c, civ3::ScrollBar(c, bar), static_cast<int32_t>(A(0)));
	return 0;
}

CIV3_THISCALL(window_scroll_v_range, 2) {
	const uint32_t bar = civ3::Window(c, c.ecx).scroll_v();
	if (bar) civ3::direct<civ3::ui::scroll_bar_set_range>(c, civ3::ScrollBar(c, bar), static_cast<int32_t>(A(0)), static_cast<int32_t>(A(1)));
	return 0;
}

CIV3_THISCALL(window_scroll_h_range, 2) {
	const uint32_t bar = civ3::Window(c, c.ecx).scroll_h();
	if (bar) civ3::direct<civ3::ui::scroll_bar_set_range>(c, civ3::ScrollBar(c, bar), static_cast<int32_t>(A(0)), static_cast<int32_t>(A(1)));
	return 0;
}

CIV3_THISCALL(window_scroll_v_page, 1) {
	const uint32_t bar = civ3::Window(c, c.ecx).scroll_v();
	if (bar) civ3::ScrollBar(c, bar).page() = static_cast<int32_t>(A(0));
	return 0;
}

CIV3_THISCALL(window_scroll_h_page, 1) {
	const uint32_t bar = civ3::Window(c, c.ecx).scroll_h();
	if (bar) civ3::ScrollBar(c, bar).page() = static_cast<int32_t>(A(0));
	return 0;
}
