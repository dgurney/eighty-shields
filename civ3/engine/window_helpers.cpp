// Small window methods: the cursor a window shows, its caption buttons'
// release, its frame's surfaces, and the form's forwarders to its surface
// and to the window's frame (docs/re/engine-windows.md, "Small methods").
#include "civ3/ui/controls.h"

CIV3_RECOMPILED(window_cursor_update);
CIV3_RECOMPILED(window_present_rectangle);
CIV3_RECOMPILED(window_draw_frame);
CIV3_HAND_WRITTEN(surface_fill);

namespace {

// The cursor's refresh at the pointer's place: cdecl (0, 1, -1, -1).
void update_cursor(rc::Cpu& c) { civ3::call(c, civ3_window_cursor_update, {0, 1, 0xffffffff, 0xffffffff}); }

} // namespace

// A sprite as the window's cursor, with its hotspot. A null image keeps the
// old image and hotspot but still refreshes the cursor.
CIV3_THISCALL(window_set_cursor_image, 3) {
	const civ3::Window window(c, c.ecx);
	const uint32_t image = A(0);
	if (window.cursor_image() == image) return 0;
	if (image) {
		window.cursor_image() = image;
		window.cursor_y() = static_cast<int32_t>(A(2));
		window.cursor_x() = static_cast<int32_t>(A(1));
	}
	update_cursor(c);
	return 0;
}

// One of the system's cursors (IDC_ARROW..), in place of a sprite. Every
// caller passes a constant of that range; others are refused with 3.
CIV3_THISCALL(window_set_cursor, 1) {
	const civ3::Window window(c, c.ecx);
	const int32_t cursor = static_cast<int32_t>(A(0));
	if (cursor < 0x7f00 || cursor > 0x7f8a) return 3;
	window.cursor_image() = 0;
	window.system_cursor() = static_cast<uint32_t>(cursor);
	window.cursor_214() = 0;
	update_cursor(c);
	return 0;
}

// The caption's buttons deleted (their scalar deleting destructor, slot 0).
CIV3_THISCALL(window_clear_caption_buttons, 0) {
	const civ3::Window window(c, c.ecx);
	for (uint32_t i = 0; i < 3; ++i) {
		if (const uint32_t button = window.caption_buttons()[i]) {
			civ3::call_virtual(c, button, 0, {1});
			window.caption_buttons()[i] = 0;
		}
	}
	return 0;
}

// The frame's surfaces are drawn first (slot 0x138, with `which`), then the
// one of `which` is given: top, left, bottom, right in that order of the
// array's 0, 1, 3 and 2; none for another value, such as the -1 of the
// progress dialog, its only caller.
CIV3_THISCALL(window_frame_surface, 1) {
	const civ3::Window window(c, c.ecx);
	const uint32_t which = A(0);
	civ3::call_virtual(c, window.addr, 0x138, {which});
	static constexpr uint32_t slots[] = {0, 1, 3, 2};
	return which < 4 ? window.frame_surfaces()[slots[which]] : 0;
}

// The tooltip's rectangle presented again while one is shown.
CIV3_CDECL(window_present_pending) {
	if (rc::rd32(c.mem, civ3::globals::window_tooltip_text))
		civ3::call(c, civ3_window_present_rectangle, {civ3::globals::window_pending_rectangle});
	return 0;
}

// A form's fill of a rectangle of its surface.
CIV3_THISCALL(window_fill_rect, 5) {
	return civ3::call_method(c, civ3_surface_fill, c.ecx + civ3::Form::surface_at, {A(0), A(1), A(2), A(3), A(4)});
}

// A form's slot 0x134, which the window's frame drawing is.
CIV3_THISCALL(form_draw_frame, 0) {
	civ3::call_method(c, civ3_window_draw_frame, c.ecx);
	return c.eax;
}

// Which part of the window's frame the point (x, y) of its frame's
// coordinates is on, for the pointer's resize and move: a corner (13 top
// left, 14 top right, 16 bottom left, 17 bottom right) or an edge (10 left,
// 11 right, 12 top, 15 bottom) within its resize width; else 2 for its
// caption (all of a window of flag 1, the title's height of one of flag
// 0x10, the caption height of one of flag 0x4000000), or 0.
CIV3_THISCALL(window_hit_frame, 2) {
	const civ3::Window window(c, c.ecx);
	const int32_t x = static_cast<int32_t>(A(0)), y = static_cast<int32_t>(A(1));
	if (window.style() & civ3::Window::child) {
		const int32_t edge = window.resize_hit_width();
		const int32_t right = static_cast<int32_t>(static_cast<uint32_t>(window.right().get()) -
		                                           static_cast<uint32_t>(window.left().get()) - static_cast<uint32_t>(edge));
		const int32_t bottom = static_cast<int32_t>(static_cast<uint32_t>(window.bottom().get()) -
		                                            static_cast<uint32_t>(window.top().get()) - static_cast<uint32_t>(edge));
		if (x < edge && y < edge) return 13;
		if (x < edge && y > bottom) return 16;
		if (x > right && y < edge) return 14;
		if (x > right && y > bottom) return 17;
		if (x < edge) return 10;
		if (y < edge) return 12;
		if (x > right) return 11;
		if (y > bottom) return 15;
	}
	const uint32_t flags = window.flags();
	if (flags & 1) return 2;
	if (flags & 0x10) return y < window.frame_width() ? 2 : 0;
	if (flags & 0x4000000) return y < window.caption_hit_height() ? 2 : 0;
	return 0;
}
