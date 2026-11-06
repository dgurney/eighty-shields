// A form's resize and its caption buttons' places (docs/re/engine-windows.md,
// "Resizing").
#include "civ3/ui/controls.h"

CIV3_HAND_WRITTEN(window_outer_size);
CIV3_HAND_WRITTEN(window_inner_size);
CIV3_HAND_WRITTEN(window_move);
CIV3_HAND_WRITTEN(surface_init);
CIV3_RECOMPILED(window_resize_base);

// The form resized to (width, height), its frame's outer size unless
// `client`: the window's slot 0x54 may change all three first; a client
// size is at least 1 by 1, an outer one at least its frame's and is made
// the client's. The surface is made anew at that size (of 16 bits where
// the window's flag bit 31 asks, with `palette`), then the window's
// geometry follows. The surface's result. The original keeps the three in
// their argument slots, where slot 0x54 changes them.
CIV3_THISCALL(window_resize, 4) {
	const civ3::Form form(c, c.ecx);
	const uint32_t width = c.esp + 4, height = c.esp + 8, client = c.esp + 12;
	civ3::call_virtual(c, form.addr, 0x54, {width, height, client});
	const auto at_least = [&](uint32_t a, int32_t v) {
		if (static_cast<int32_t>(rc::rd32(c.mem, a)) < v) rc::wr32(c.mem, a, static_cast<uint32_t>(v));
	};
	if (rc::rd32(c.mem, client)) {
		at_least(width, 1);
		at_least(height, 1);
	} else {
		const uint32_t minimum = c.esp - 8;
		rc::wr32(c.mem, minimum, 1);
		rc::wr32(c.mem, minimum + 4, 1);
		civ3::method_at(c, 8, civ3_window_outer_size, form.addr, {minimum, minimum + 4});
		at_least(width, static_cast<int32_t>(rc::rd32(c.mem, minimum)));
		at_least(height, static_cast<int32_t>(rc::rd32(c.mem, minimum + 4)));
		civ3::method_at(c, 8, civ3_window_inner_size, form.addr, {width, height});
	}
	rc::wr32(c.mem, civ3::globals::surface_creating, 1);
	const uint32_t depth = form.window().flags() >> 28 & 8;
	const uint32_t w = rc::rd32(c.mem, width), h = rc::rd32(c.mem, height);
	const uint32_t result = civ3::method_at(c, 8, civ3_surface_init, form.surface().addr, {w, h, A(3), 0, depth, 0});
	rc::wr32(c.mem, civ3::globals::surface_creating, 0);
	if (!result) civ3::method_at(c, 8, civ3_window_resize_base, form.addr, {w, h, 1, 0});
	return result ? result : c.eax;
}

// The caption's buttons moved to the frame's top right, the third first
// and the others left of it (both at the same place, as the original).
CIV3_THISCALL(window_place_caption_buttons, 0) {
	const civ3::Window window(c, c.ecx);
	const uint32_t margin = static_cast<uint32_t>(window.frame_margin().get());
	uint32_t x = static_cast<uint32_t>(window.right().get()) - 2 * margin - static_cast<uint32_t>(window.left().get()) -
	             static_cast<uint32_t>(window.frame_top().get()) - static_cast<uint32_t>(window.frame_width().get()) - 2;
	if (const uint32_t button = window.caption_buttons()[2]) {
		civ3::call_method(c, civ3_window_move, button, {x, margin});
		const uint32_t surface = civ3::Form(c, window.caption_buttons()[2]).surface().jgl_surface();
		x += 0xfffffffdu - (surface ? civ3::call_virtual(c, surface, 0xd8) : 0);
	}
	if (const uint32_t button = window.caption_buttons()[1]) civ3::call_method(c, civ3_window_move, button, {x, margin});
	if (const uint32_t button = window.caption_buttons()[0]) civ3::call_method(c, civ3_window_move, button, {x, margin});
	return c.eax;
}
