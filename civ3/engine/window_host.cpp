// The window that the game's own (host) window takes its frame from
// (0x00cad30c): set by 0x00609d90 (named window_draw, a guess that predates
// it), which moves the host window over its outer rectangle; and the
// pointer's conversion to a window's coordinates, which subtracts the host
// window's corner for that window (docs/re/engine-windows.md, "The host
// window").
#include "civ3/ui/controls.h"

CIV3_HAND_WRITTEN(window_outer_rect);
CIV3_HAND_WRITTEN(window_from_screen);
CIV3_HAND_WRITTEN(window_move);

// The point (*x, *y) of the host window's client area, in `self`'s
// coordinates: jgl's ScreenToClient (slot 0x2c), the window's own
// conversion, then for the host's window the host window's corner (jgl's
// GetWindowRect, slot 0x38) taken off. Without jgl, which only the start's
// failure and the shutdown leave, the original subtracts a corner it never
// set; this one subtracts none.
CIV3_THISCALL(window_from_pointer, 2) {
	const uint32_t self = c.ecx, x = A(0), y = A(1);
	if (!x || !y) return c.eax;
	if (const uint32_t jgl = rc::rd32(c.mem, civ3::globals::jgl)) civ3::call_virtual(c, jgl, 0x2c, {x, y});
	civ3::call_method(c, civ3_window_from_screen, self, {x, y});
	if (self != rc::rd32(c.mem, civ3::globals::window_host)) return c.eax;
	const civ3::UiRect corner(c, c.esp - 16);
	corner.left() = 0;
	corner.top() = 0;
	if (const uint32_t jgl = rc::rd32(c.mem, civ3::globals::jgl)) civ3::virtual_at(c, 16, jgl, 0x38, {corner.addr});
	rc::wr32(c.mem, x, rc::rd32(c.mem, x) - static_cast<uint32_t>(corner.left().get()));
	rc::wr32(c.mem, y, rc::rd32(c.mem, y) - static_cast<uint32_t>(corner.top().get()));
	return c.eax;
}

// The host window's window set; the host window moved and sized to its
// outer rectangle on the screen (jgl's SetWindowPos, slot 0x28), and the
// window moved to the host's corner.
CIV3_CDECL(window_draw) {
	const uint32_t host = A(0);
	rc::wr32(c.mem, civ3::globals::window_host, host);
	if (!host) return c.eax;
	const civ3::Window window(c, host);
	const civ3::UiRect r(c, c.esp - 16);
	r.left() = window.area_left();
	r.top() = window.area_top();
	r.right() = window.area_right();
	r.bottom() = window.area_bottom();
	civ3::method_at(c, 16, civ3_window_outer_rect, window.addr, {r.addr});
	const civ3::Window again(c, rc::rd32(c.mem, civ3::globals::window_host));
	const uint32_t left = static_cast<uint32_t>(r.left()) + static_cast<uint32_t>(again.left().get());
	const uint32_t right = static_cast<uint32_t>(r.right()) + static_cast<uint32_t>(again.left().get());
	const uint32_t top = static_cast<uint32_t>(r.top()) + static_cast<uint32_t>(again.top().get());
	const uint32_t bottom = static_cast<uint32_t>(r.bottom()) + static_cast<uint32_t>(again.top().get());
	if (const uint32_t jgl = rc::rd32(c.mem, civ3::globals::jgl))
		civ3::virtual_at(c, 16, jgl, 0x28, {left, top, right - left, bottom - top});
	civ3::call_method(c, civ3_window_move, rc::rd32(c.mem, civ3::globals::window_host), {0, 0});
	return c.eax;
}
