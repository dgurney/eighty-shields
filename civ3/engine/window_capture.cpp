#include "civ3/ui/controls.h"
#include "platform/input.h"

CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(window_invalidate);

CIV3_THISCALL(window_capture, 1) {
	const civ3::Window window(c, c.ecx);
	const uint32_t rectangle = A(0);
	const civ3::UiRect bounds(c, civ3::globals::window_capture_state);
	if (rectangle) {
		const civ3::UiRect requested(c, rectangle);
		bounds.left() = requested.left();
		bounds.top() = requested.top();
		bounds.right() = requested.right();
		bounds.bottom() = requested.bottom();
	} else {
		bounds.left() = window.area_left();
		bounds.top() = window.area_top();
		bounds.right() = window.area_right();
		bounds.bottom() = window.area_bottom();
		civ3::call_method(c, civ3_window_invalidate, window.addr, {bounds.addr});
	}
	rc::wr32(c.mem, civ3::globals::window_captured, window.addr);
	if (civ3::call_method(c, civ3_window_shown, window.addr)) {
		const uint32_t handle = civ3::call_virtual(c, rc::rd32(c.mem, civ3::globals::jgl), 0x20);
		if (platform::input::foreground_window(c) == handle) platform::input::confine_cursor(c, bounds.addr);
	}
	return 0;
}

CIV3_THISCALL(window_release_capture, 0) {
	if (rc::rd32(c.mem, civ3::globals::window_captured) == c.ecx) {
		platform::input::confine_cursor(c, 0);
		rc::wr32(c.mem, civ3::globals::window_captured, 0);
	}
	return 0;
}

CIV3_CDECL(engine_primary_mouse_down) {
	const int16_t state = static_cast<int16_t>(platform::input::asynchronous_key_state(c, 1));
	return platform::input::metric(c, 23) ^ static_cast<uint32_t>(static_cast<int32_t>(state) >> 15);
}
