// Input propagates to the selected control before the containing window.
#include "civ3/ui/controls.h"
#include "platform/input.h"

CIV3_HAND_WRITTEN(window_raw_key_down);

CIV3_HAND_WRITTEN(window_key_down);
CIV3_HAND_WRITTEN(window_key_up);

namespace {

bool disabled(civ3::Window window) {
	return (window.flags() & 0x200000) || (window.style() & 8);
}

uint32_t selected(rc::Cpu& c, civ3::Window window) {
	const civ3::ControlList controls = window.controls();
	return controls.first() ? rc::rd32(c.mem, controls.cursor() + civ3::ControlList::node_control) : 0;
}

void notify(rc::Cpu& c, uint32_t hook) {
	if (hook) civ3::call_virtual(c, hook, 0x1c);
}

} // namespace

CIV3_THISCALL(window_key_down, 2) {
	const civ3::Window window(c, c.ecx);
	const uint32_t character = A(0), key = A(1);
	if (disabled(window)) return 0;
	if (key == 13 || key == 0x1000d) civ3::call_virtual(c, window.addr, 0xd4, {uint32_t(-1)});
	else if (key == 27) civ3::call_virtual(c, window.addr, 0xd4, {uint32_t(-2)});
	if (window.controls().count()) {
		const uint32_t control = selected(c, window);
		if (key == 9) civ3::call_virtual(c, control, 0x12c);
		else if (civ3::call_method(c, civ3_window_key_down, control, {character, key})) return 1;
	}
	rc::wr32(c.mem, civ3::globals::window_handling, window.addr);
	const uint32_t callback = window.input_callbacks()[8];
	const uint32_t handled = callback ? civ3::call_indirect(c, callback, {character, key}) : 0;
	const uint32_t result = civ3::call_virtual(c, window.addr, 0x8c, {character, key});
	notify(c, window.event_hooks()[9]);
	return handled + result;
}

CIV3_THISCALL(window_key_up, 1) {
	const civ3::Window window(c, c.ecx);
	const uint32_t character = A(0);
	if (disabled(window)) return 0;
	if (window.controls().count() && civ3::call_method(c, civ3_window_key_up, selected(c, window), {character}))
		return 1;
	rc::wr32(c.mem, civ3::globals::window_handling, window.addr);
	const uint32_t callback = window.input_callbacks()[10];
	const uint32_t handled = callback ? civ3::call_indirect(c, callback, {character}) : 0;
	const uint32_t result = civ3::call_virtual(c, window.addr, 0x94, {character});
	notify(c, window.event_hooks()[11]);
	return handled + result;
}

namespace {

void pointer_event(rc::Cpu& c, civ3::Window window, uint32_t x, uint32_t y, uint32_t alternate,
                   uint32_t event, uint32_t region_slot, uint32_t normal_slot, uint32_t alternate_slot,
                   uint32_t normal_hook, uint32_t alternate_hook) {
	if (disabled(window)) return;
	if (!alternate) {
		rc::wr32(c.mem, civ3::globals::window_handling, window.addr);
		const uint32_t callback = window.input_callbacks()[event];
		if (callback) civ3::call_indirect(c, callback, {x, y});
	}
	if (event == 3) {
		const uint32_t callback = rc::rd32(c.mem, civ3::globals::engine_left_down_callback);
		if (callback) civ3::call_indirect(c, callback, {x, y});
	}
	if (alternate) {
		civ3::call_virtual(c, window.addr, alternate_slot, {x, y});
		notify(c, window.event_hooks()[alternate_hook]);
		return;
	}
	// Only the rectangle's address escapes to virtual methods. Keep that
	// guest local while region IDs and dispatch decisions are host values.
	const uint32_t saved = c.esp, rect_address = saved - 16;
	c.esp -= 24;
	const int32_t hit = civ3::direct<civ3::ui::region_map_at_rect>(c, window.regions(), static_cast<int32_t>(x),
	                                               static_cast<int32_t>(y), c.esp, c.esp + 4,
	                                               civ3::UiRect(c, rect_address));
	bool handled = false;
	if (hit >= 0)
		handled = civ3::call_virtual(c, window.addr, region_slot,
		                            {rc::rd32(c.mem, c.esp), rc::rd32(c.mem, c.esp + 4), rect_address}) != 0;
	if (!handled) civ3::call_virtual(c, window.addr, normal_slot, {x, y});
	c.esp = saved;
	notify(c, window.event_hooks()[normal_hook]);
}

} // namespace

CIV3_THISCALL(window_left_double_click, 3) {
	pointer_event(c, civ3::Window(c, c.ecx), A(0), A(1), A(2), 0, 0x34, 0x98, 0xbc, 12, 22); return 0;
}
CIV3_THISCALL(window_right_double_click, 3) {
	pointer_event(c, civ3::Window(c, c.ecx), A(0), A(1), A(2), 1, 0x30, 0x9c, 0xc0, 13, 23); return 0;
}
CIV3_THISCALL(window_left_up, 3) {
	pointer_event(c, civ3::Window(c, c.ecx), A(0), A(1), A(2), 2, 0x3c, 0x74, 0xa4, 3, 16); return 0;
}
CIV3_THISCALL(window_left_down, 3) {
	pointer_event(c, civ3::Window(c, c.ecx), A(0), A(1), A(2), 3, 0x40, 0x78, 0xa8, 4, 17); return 0;
}
// A button's release that a shown window gets wherever it is let go, after
// the window that held the pointer had its release inside it
// (window_route_left_up and window_route_right_up): the left's (slot 0x7c)
// and the right's (0x88). Nothing routes the middle button.
CIV3_THISCALL(window_left_released, 3) {
	pointer_event(c, civ3::Window(c, c.ecx), A(0), A(1), A(2), 4, 0x48, 0x7c, 0xac, 5, 18); return 0;
}
CIV3_THISCALL(window_right_up, 3) {
	pointer_event(c, civ3::Window(c, c.ecx), A(0), A(1), A(2), 5, 0x38, 0x80, 0xb0, 6, 19); return 0;
}
CIV3_THISCALL(window_right_down, 3) {
	pointer_event(c, civ3::Window(c, c.ecx), A(0), A(1), A(2), 6, 0x44, 0x84, 0xb4, 7, 20); return 0;
}
CIV3_THISCALL(window_right_released, 3) {
	pointer_event(c, civ3::Window(c, c.ecx), A(0), A(1), A(2), 7, 0x4c, 0x88, 0xb8, 8, 21); return 0;
}

namespace {

bool non_character_key(rc::Cpu& c, uint32_t key) {
	if (key >= 0x60 && key <= 0x6f && key != 0x6c) return true;
	return !(platform::input::virtual_key(c, key & 0xfff8ffff, 2) & 0xffff);
}

bool scroll_key(rc::Cpu& c, civ3::Window window, uint32_t key, uint32_t bar, uint32_t& handled) {
	if (!bar) return false;
	if (civ3::call_virtual(c, bar, 0x8c, {0, key})) return true;
	if (!handled && non_character_key(c, key))
		handled = civ3::call_method(c, civ3_window_key_down, window.addr, {0, key});
	return false;
}

} // namespace

CIV3_THISCALL(window_raw_key_down, 1) {
	const civ3::Window window(c, c.ecx);
	const uint32_t key = A(0);
	if (disabled(window)) return 0;
	uint32_t handled = 0;
	if (window.controls().count()) {
		const civ3::Window control(c, selected(c, window));
		if (scroll_key(c, control, key, control.scroll_v(), handled)) return 1;
		if (scroll_key(c, control, key, control.scroll_h(), handled)) return 1;
		if (!control.scroll_v() && !control.scroll_h() && !handled && non_character_key(c, key) &&
		    civ3::call_method(c, civ3_window_key_down, control.addr, {0, key})) return 1;
		if (civ3::call_method(c, civ3_window_raw_key_down, control.addr, {key})) return 1;
	}
	if (scroll_key(c, window, key, window.scroll_v(), handled)) return 1;
	if (scroll_key(c, window, key, window.scroll_h(), handled)) return 1;
	if (!window.scroll_v() && !window.scroll_h() && !handled && non_character_key(c, key) &&
	    civ3::call_method(c, civ3_window_key_down, window.addr, {0, key})) return 1;
	rc::wr32(c.mem, civ3::globals::window_handling, window.addr);
	const uint32_t callback = window.input_callbacks()[9];
	const uint32_t result = callback ? civ3::call_indirect(c, callback, {key}) : 0;
	const uint32_t answer = civ3::call_virtual(c, window.addr, 0x90, {key});
	notify(c, window.event_hooks()[10]);
	return result + answer;
}
