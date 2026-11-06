// A form's resize and its caption buttons' places (docs/re/engine-windows.md,
// "Resizing").
#include "civ3/ui/controls.h"

CIV3_HAND_WRITTEN(window_outer_size);
CIV3_HAND_WRITTEN(window_inner_size);
CIV3_HAND_WRITTEN(window_move);
CIV3_HAND_WRITTEN(surface_init);
CIV3_HAND_WRITTEN(window_resize_base);
CIV3_HAND_WRITTEN(window_inner_rect);
CIV3_HAND_WRITTEN(window_update_clip);
CIV3_HAND_WRITTEN(window_fit);
CIV3_HAND_WRITTEN(window_place_caption_buttons);
CIV3_HAND_WRITTEN(debug_trace);

namespace {

uint32_t area_width(civ3::Window w) {
	return static_cast<uint32_t>(w.area_right().get()) - static_cast<uint32_t>(w.area_left().get());
}
uint32_t area_height(civ3::Window w) {
	return static_cast<uint32_t>(w.area_bottom().get()) - static_cast<uint32_t>(w.area_top().get());
}
// A scroll bar's (a form's) surface's width (0xd8) or height (0xdc).
uint32_t bar_size(rc::Cpu& c, uint32_t bar, uint32_t slot) {
	const uint32_t s = civ3::Form(c, bar).surface().jgl_surface();
	return s ? civ3::call_virtual(c, s, slot) : 0;
}

} // namespace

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

// The window's geometry made for (width, height) after a resize: the
// window's slot 0x54 may change them first (a plain window's; a form's
// surface was made at them already). A frameless window's client size
// changes alone; otherwise the frame does, the client area follows inside
// it, and the frame is drawn (slot 0x134). Then the clip, the drawing
// owner's resize (slot 0x0c) where it is another window, the fit, jgl's
// blit and the paint (slot 0x58). The original keeps the three in their
// argument slots, as `window_resize` does.
CIV3_THISCALL(window_resize_base, 4) {
	const civ3::Window window(c, c.ecx);
	const uint32_t width = c.esp + 4, height = c.esp + 8, client = c.esp + 12;
	if (!civ3::call_virtual(c, window.addr, 0x120)) civ3::call_virtual(c, window.addr, 0x54, {width, height, client});
	const auto w = [&] { return rc::rd32(c.mem, width); };
	const auto h = [&] { return rc::rd32(c.mem, height); };
	bool frame = true;
	if (rc::rd32(c.mem, client)) {
		if (!(window.style() & civ3::Window::child)) {
			window.area_right() = static_cast<int32_t>(static_cast<uint32_t>(window.area_left().get()) + w());
			window.area_bottom() = static_cast<int32_t>(static_cast<uint32_t>(window.area_top().get()) + h());
			frame = false;
		} else {
			civ3::call_method(c, civ3_window_outer_size, window.addr, {width, height});
			rc::wr32(c.mem, client, 0);
		}
	}
	if (frame) {
		window.right() = static_cast<int32_t>(static_cast<uint32_t>(window.left().get()) + w());
		window.bottom() = static_cast<int32_t>(static_cast<uint32_t>(window.top().get()) + h());
		window.area_left() = 0;
		window.area_top() = 0;
		window.area_right() = static_cast<int32_t>(static_cast<uint32_t>(window.right().get()) - static_cast<uint32_t>(window.left().get()));
		window.area_bottom() = static_cast<int32_t>(static_cast<uint32_t>(window.bottom().get()) - static_cast<uint32_t>(window.top().get()));
		civ3::call_method(c, civ3_window_inner_rect, window.addr, {window.addr + 0x1ac});
	}
	civ3::call_virtual(c, window.addr, 0x134);
	civ3::call_method(c, civ3_debug_trace, window.addr);
	civ3::call(c, civ3_window_update_clip, {window.addr, window.clip_area().addr});
	if (window.routing_root() != window.addr) civ3::call_virtual(c, window.routing_root(), 0x0c, {w(), h(), 0, 0});
	civ3::call_method(c, civ3_window_fit, window.addr, {area_width(window), area_height(window)});
	if (const uint32_t jgl = rc::rd32(c.mem, civ3::globals::jgl)) civ3::call_virtual(c, jgl, 0x30, {0});
	civ3::call_virtual(c, window.addr, 0x58);
	return 0;
}

// The window's parts fitted to its client area: its vertical scroll bar
// down its right side and its horizontal one along its bottom (unless flag
// 0x40), short of each other; then its resize callback (+0x230) and its
// slot 0x5c with the size it was given, and the caption buttons' places.
CIV3_THISCALL(window_fit, 2) {
	const civ3::Window window(c, c.ecx);
	const uint32_t width = A(0), height = A(1);
	rc::wr32(c.mem, civ3::globals::engine_dispatch_window, window.addr);
	if (!(window.flags() & 0x40)) {
		if (const uint32_t v = window.scroll_v()) {
			civ3::call_method(c, civ3_window_move, v, {area_width(window), 0});
			uint32_t bar_height = area_height(window);
			if (const uint32_t hbar = window.scroll_h()) bar_height -= bar_size(c, hbar, 0xdc);
			const uint32_t bar_width = bar_size(c, window.scroll_v(), 0xd8);
			civ3::call_virtual(c, window.scroll_v(), 0x0c, {bar_width, bar_height, 0, 0});
		}
		if (const uint32_t hbar = window.scroll_h()) {
			civ3::call_method(c, civ3_window_move, hbar, {0, area_height(window)});
			const uint32_t bar_height = bar_size(c, window.scroll_h(), 0xdc);
			uint32_t bar_width = area_width(window);
			if (const uint32_t v = window.scroll_v()) bar_width -= bar_size(c, v, 0xd8);
			civ3::call_virtual(c, window.scroll_h(), 0x0c, {bar_width, bar_height, 0, 0});
		}
	}
	if (const uint32_t callback = window.resize_callback()) civ3::call_indirect(c, callback, {width, height});
	civ3::call_virtual(c, window.addr, 0x5c, {width, height});
	civ3::call_method(c, civ3_window_place_caption_buttons, window.addr);
	return c.eax;
}
