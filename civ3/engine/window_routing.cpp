// The engine's input routing (docs/re/engine-windows.md, "Input routing"):
// the bridges from the platform's events to a window's key and pointer
// methods, which keep which window holds the pressed button, and the
// window that takes the input.
#include "civ3/ui/controls.h"

CIV3_HAND_WRITTEN(window_key_up);
CIV3_HAND_WRITTEN(window_key_down);
CIV3_HAND_WRITTEN(window_raw_key_down);
CIV3_HAND_WRITTEN(window_register);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(window_left_double_click);
CIV3_HAND_WRITTEN(window_right_double_click);
CIV3_HAND_WRITTEN(window_left_down);
CIV3_HAND_WRITTEN(window_left_up);
CIV3_HAND_WRITTEN(window_middle_up);
CIV3_HAND_WRITTEN(window_right_down);
CIV3_HAND_WRITTEN(window_right_up);
CIV3_HAND_WRITTEN(window_middle_down);
CIV3_HAND_WRITTEN(key_sequence_differs);
CIV3_RECOMPILED(region_map_hover);
CIV3_RECOMPILED(region_map_hide_tip);

namespace {

using civ3::Window;

constexpr uint32_t hovered = civ3::globals::engine_hovered_window;
constexpr uint32_t hovered2 = civ3::globals::engine_hovered_window2;
// Which button the last press was: 1 the left, 0 the right.
constexpr uint32_t left_pressed = civ3::globals::ui_defaults + 0x80;
// A window of flag 0x200 takes no double clicks.
constexpr uint32_t no_double_click = 0x200;

// The window of a press: put at the top, given its parent's focus, and
// kept as the one that holds the pointer (the alternate's if `alternate`).
void press(rc::Cpu& c, Window window, uint32_t alternate) {
	civ3::call_method(c, civ3_window_register, window.addr);
	if (const uint32_t parent = window.parent()) civ3::call_virtual(c, parent, Window::focus, {window.addr});
	rc::wr32(c.mem, alternate ? hovered2 : hovered, window.addr);
	rc::wr32(c.mem, alternate ? hovered : hovered2, 0);
}

// The window that held the pointer, which a release forgets; whether the
// release at (x, y) is inside the client area of `window`, which held it.
bool released_inside(rc::Cpu& c, Window window, int32_t x, int32_t y) {
	uint32_t holder = rc::rd32(c.mem, hovered);
	if (!holder) holder = rc::rd32(c.mem, hovered2);
	rc::wr32(c.mem, hovered2, 0);
	rc::wr32(c.mem, hovered, 0);
	if (holder != window.addr) return false;
	const civ3::UiRect r(c, c.esp - 16);
	r.left() = 0;
	r.top() = 0;
	r.right() = static_cast<int32_t>(static_cast<uint32_t>(window.area_right()) - static_cast<uint32_t>(window.area_left()));
	r.bottom() = static_cast<int32_t>(static_cast<uint32_t>(window.area_bottom()) - static_cast<uint32_t>(window.area_top()));
	return civ3::direct_at<civ3::ui::rect_contains>(c, 16, x, y, r);
}

} // namespace

// A key's press or release, by `down`; a press is kept as the last key.
// The original first offers it to the older network layer's manager, which
// is never made (docs/re/engine-legacy.md).
CIV3_THISCALL(window_route_key, 2) {
	const uint32_t key = A(0);
	if (!A(1)) return civ3::call_method(c, civ3_window_key_up, c.ecx, {key});
	rc::wr32(c.mem, civ3::globals::window_last_key, key);
	return civ3::call_method(c, civ3_window_raw_key_down, c.ecx, {key});
}

// Whether the last `n` characters typed differ from `text`'s, read back
// from the ring of the last ten.
CIV3_CDECL(key_sequence_differs) {
	const uint32_t text = A(0);
	int32_t n = static_cast<int32_t>(A(1));
	uint32_t typed = rc::rd32(c.mem, civ3::globals::typed_keys_cursor);
	uint32_t expected = text + static_cast<uint32_t>(n) - 1;
	for (; n > 0; --n) {
		if (rc::rd8(c.mem, typed) != rc::rd8(c.mem, expected)) return 1;
		--typed;
		--expected;
		if (typed < civ3::globals::typed_keys) typed = civ3::globals::typed_keys + 9;
	}
	return 0;
}

// A character typed: kept in the ring of the last ten, where "mdebug"
// shows or hides the debug window; then offered to the scroll bars (their
// slot 0x8c, with the last key) and to the window's key dispatch.
CIV3_THISCALL(window_character, 1) {
	const Window window(c, c.ecx);
	const uint8_t ch = static_cast<uint8_t>(A(0));
	const uint32_t at = rc::rd32(c.mem, civ3::globals::typed_keys_cursor);
	rc::wr8(c.mem, at, ch);
	if (!civ3::call(c, civ3_key_sequence_differs, {civ3::globals::str_mdebug, 6})) {
		const Window debug(c, civ3::globals::debug_window);
		if (civ3::call_method(c, civ3_window_shown, debug.addr)) civ3::direct<civ3::ui::window_close>(c, debug);
		else civ3::direct<civ3::ui::window_open>(c, debug, 0);
	}
	uint32_t next = rc::rd32(c.mem, civ3::globals::typed_keys_cursor) + 1;
	if (next >= civ3::globals::typed_keys + 10) next = civ3::globals::typed_keys;
	rc::wr32(c.mem, civ3::globals::typed_keys_cursor, next);
	const uint32_t signed_ch = static_cast<uint32_t>(static_cast<int32_t>(static_cast<int8_t>(ch)));
	for (const uint32_t bar : {window.scroll_v().get(), window.scroll_h().get()}) {
		if (bar && civ3::call_virtual(c, bar, 0x8c, {signed_ch, rc::rd32(c.mem, civ3::globals::window_last_key)}))
			return c.eax;
	}
	civ3::call_method(c, civ3_window_key_down, window.addr, {signed_ch, rc::rd32(c.mem, civ3::globals::window_last_key)});
	return c.eax;
}

// The pointer's move over the window (the body at 0x00605790 that this
// entry jumps to): a disabled window (flag 0x200000) or one in a modal
// loop's pause (style 8) ignores it. The alternate move goes to slot 0xa0;
// the primary one to the window's callback at +0x238, then the hit region's
// handler (slot 0x50, which the region's hover follows) or, where none
// takes it, slot 0x6c. Each notifies its hook. The region's id and detail
// go where the original keeps them, in the dead slots of x and y.
CIV3_THISCALL(window_route_move, 3) {
	const Window window(c, c.ecx);
	const uint32_t x = A(0), y = A(1), alternate = A(2);
	if ((window.flags() & 0x200000) || (window.style() & 8)) return c.eax;
	if (alternate) {
		civ3::call_virtual(c, window.addr, 0xa0, {x, y});
		if (const uint32_t hook = window.event_hooks()[15]) civ3::call_virtual(c, hook, 0x1c);
		return c.eax;
	}
	rc::wr32(c.mem, civ3::globals::engine_dispatch_window, window.addr);
	if (const uint32_t callback = window.unknown_238()) civ3::call_indirect(c, callback, {x, y});
	const uint32_t id = c.esp + 4, detail = c.esp + 8;
	const civ3::UiRect rect(c, c.esp - 16);
	const civ3::RegionMap regions = window.regions();
	bool handled = false;
	if (civ3::direct_at<civ3::ui::region_map_at_rect>(c, 16, regions, static_cast<int32_t>(x), static_cast<int32_t>(y),
	                                                  civ3::gaddr<uint32_t>(id), civ3::gaddr<uint32_t>(detail), rect) >= 0) {
		handled = civ3::virtual_at(c, 16, window.addr, 0x50, {rc::rd32(c.mem, id), rc::rd32(c.mem, detail), rect.addr}) != 0;
		civ3::method_at(c, 16, civ3_region_map_hover, regions.addr, {rc::rd32(c.mem, id), rc::rd32(c.mem, detail), window.addr});
	} else {
		civ3::method_at(c, 16, civ3_region_map_hide_tip, regions.addr);
	}
	if (!handled) civ3::virtual_at(c, 16, window.addr, 0x6c, {x, y});
	if (const uint32_t hook = window.event_hooks()[2]) civ3::call_virtual(c, hook, 0x1c);
	return c.eax;
}

// The left button pressed on the window (a double click first where
// `twice` and the window takes them). A form (slot 0x120, which the plain
// window's answers 0) gives a press on a hypertext link of the text drawn
// last on its surface to its handler of a link to a name (slot 0x164) or a
// number (0x160), and to its own method only where that declines.
CIV3_THISCALL(window_route_left_down, 4) {
	const Window window(c, c.ecx);
	const uint32_t twice = A(0), x = A(1), y = A(2), alternate = A(3);
	press(c, window, alternate);
	rc::wr32(c.mem, left_pressed, 1);
	if (twice && !(window.flags() & no_double_click))
		civ3::call_method(c, civ3_window_left_double_click, window.addr, {x, y, alternate});
	if (civ3::call_virtual(c, window.addr, 0x120)) {
		const civ3::Surface surface = civ3::Form(c, window.addr).surface();
		const uint32_t index = c.esp - 4;
		const civ3::RegionMap links(c, surface.addr + civ3::Surface::link_spots_at);
		if (civ3::direct_at<civ3::ui::region_map_at>(c, 4, links, static_cast<int32_t>(x), static_cast<int32_t>(y),
		                                             civ3::gaddr<uint32_t>(index), civ3::gaddr<uint32_t>(0)) >= 0) {
			const uint32_t i = rc::rd32(c.mem, index);
			const int32_t target = surface.link_targets()[i];
			const uint32_t handled =
				target == -1 ? civ3::virtual_at(c, 4, window.addr, 0x164, {i, surface.link_names()[i]})
				             : civ3::virtual_at(c, 4, window.addr, 0x160, {i, static_cast<uint32_t>(target)});
			if (!handled) return c.eax;
		}
	}
	civ3::call_method(c, civ3_window_left_down, window.addr, {x, y, alternate});
	return c.eax;
}

// The left button released: the window that held the pointer gets its
// release where it is inside its client area, and a shown window its
// slot's other release.
CIV3_THISCALL(window_route_left_up, 3) {
	const Window window(c, c.ecx);
	const uint32_t x = A(0), y = A(1), alternate = A(2);
	if (released_inside(c, window, static_cast<int32_t>(x), static_cast<int32_t>(y)))
		civ3::call_method(c, civ3_window_left_up, window.addr, {x, y, alternate});
	if (civ3::call_method(c, civ3_window_shown, window.addr))
		civ3::call_method(c, civ3_window_middle_up, window.addr, {x, y, alternate});
	return c.eax;
}

// The right button pressed, as the left's without the hit regions.
CIV3_THISCALL(window_route_right_down, 4) {
	const Window window(c, c.ecx);
	const uint32_t twice = A(0), x = A(1), y = A(2), alternate = A(3);
	press(c, window, alternate);
	rc::wr32(c.mem, left_pressed, 0);
	if (twice && !(window.flags() & no_double_click))
		civ3::call_method(c, civ3_window_right_double_click, window.addr, {x, y, alternate});
	civ3::call_method(c, civ3_window_right_down, window.addr, {x, y, alternate});
	return c.eax;
}

// The right button released: as the left's, with the other release always.
CIV3_THISCALL(window_route_right_up, 3) {
	const Window window(c, c.ecx);
	const uint32_t x = A(0), y = A(1), alternate = A(2);
	if (released_inside(c, window, static_cast<int32_t>(x), static_cast<int32_t>(y)))
		civ3::call_method(c, civ3_window_right_up, window.addr, {x, y, alternate});
	civ3::call_method(c, civ3_window_middle_down, window.addr, {x, y, alternate});
	return c.eax;
}

// The window that takes the input: the modal window's (the running popup's
// while one runs), else the one that holds it or the shown one; kept at
// ui_defaults+0x74, and given as its drawing owner where that is shown.
CIV3_CDECL(engine_input_target) {
	const uint32_t defaults = civ3::globals::ui_defaults;
	uint32_t target = rc::rd32(c.mem, defaults + civ3::ui::window_state::modal_window);
	if (target) {
		if (const uint32_t popup = rc::rd32(c.mem, civ3::globals::popup_running)) target = popup;
	} else {
		target = rc::rd32(c.mem, defaults + 0x70);
		if (!target) target = rc::rd32(c.mem, defaults + 0x98);
	}
	rc::wr32(c.mem, defaults + 0x74, target);
	if (!target) return 0;
	const uint32_t owner = Window(c, target).routing_root();
	if (!owner) return 0;
	return civ3::call_method(c, civ3_window_shown, owner) ? owner : 0;
}
