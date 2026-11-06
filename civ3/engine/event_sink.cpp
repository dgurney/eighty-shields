// The event sink that jgl's window procedure calls (docs/re/jgl.md, 2.3;
// docs/re/engine-windows.md, "The event sink"): its slots for the window's
// size, paint, hit test, keys, characters, the mouse's wheel, presses and
// releases, moves (with the drag of a window's frame they continue),
// activation, timer messages and the old network layer's message.

#include "civ3/override.h"
#include "civ3/ui/controls.h"

CIV3_HAND_WRITTEN(timer_stop);
CIV3_HAND_WRITTEN(window_capture);
CIV3_HAND_WRITTEN(engine_input_target);
CIV3_HAND_WRITTEN(windows_redraw);
CIV3_HAND_WRITTEN(window_present_rectangle);
CIV3_HAND_WRITTEN(window_at_pointer);
CIV3_HAND_WRITTEN(window_cursor_update);
CIV3_HAND_WRITTEN(window_register);
CIV3_HAND_WRITTEN(region_map_hide_tip);
CIV3_HAND_WRITTEN(window_from_screen);
CIV3_HAND_WRITTEN(window_origin_from_screen);
CIV3_HAND_WRITTEN(window_outer_size);
CIV3_HAND_WRITTEN(window_invalidate);
CIV3_HAND_WRITTEN(window_invalidate_child);
CIV3_HAND_WRITTEN(window_update_clip);

namespace {

uint32_t rd(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }

// The key's modifiers as the sink adds them: Shift, Ctrl and Alt down
// (GetKeyState's high bit).
constexpr uint32_t shift_key = 0x10, control_key = 0x11, alt_key = 0x12;
constexpr uint32_t shift_bit = 0x10000, control_bit = 0x20000, alt_bit = 0x40000;

// A window's input slots: a key (code, down) and a character.
constexpr uint32_t key_slot = 0x148, char_slot = 0x14c;

// An engine timer's fields that its message reads (engine/timer.h).
constexpr uint32_t timer_flags = 0x08, timer_callback = 0x10, timer_method = 0x14, timer_receiver = 0x18,
	timer_user = 0x1c, timer_posted = 0x24;

// ui_defaults' cells of the mouse (civ3/ui/controls.h's window_state):
// the callbacks of a left and a right press (cdecl, x, y); whether the window found is over its frame
// (window_at_pointer's); the drag of a window's frame (its hit code, the
// window, and the point it is at); and the window that holds the input.
constexpr uint32_t left_callback = 0x3c, right_callback = 0x40, in_frame = 0x50,
	drag_hit = 0x54, drag_window = 0x58, drag_x = 0x5c, drag_y = 0x60;
// The window the pointer last moved over, the window that holds the input,
// and whether windows are being presented.
constexpr uint32_t moved_over = 0x28, input_holder = 0x68, presenting = 0x84;

uint32_t state(const rc::Cpu& c, uint32_t at) { return rd(c, civ3::globals::ui_defaults + at); }
void set_state(rc::Cpu& c, uint32_t at, uint32_t v) { rc::wr32(c.mem, civ3::globals::ui_defaults + at, v); }

// The window's mouse slots: the wheel (delta, x, y), a left press (double, x, y, in frame) and its
// release (x, y, in frame), a right press and release likewise, and its
// hit test of a press on its frame (x, y).
constexpr uint32_t wheel_slot = 0x64, move_slot = 0x68, leave_slot = 0x70, frame_hit_slot = 0x144,
	left_slot = 0x150, left_up_slot = 0x154, right_slot = 0x158, right_up_slot = 0x15c;

// The window under the pointer at the slot's (x, y), which it turns into
// that window's coordinates in place.
uint32_t under_pointer(rc::Cpu& c, uint32_t px, uint32_t py) { return civ3::call(c, civ3_window_at_pointer, {px, py}); }

// The press's callback and the after-key hook, where they are set.
uint32_t press_hooks(rc::Cpu& c, uint32_t callback, uint32_t x, uint32_t y) {
	if (const uint32_t f = state(c, callback)) civ3::call_indirect(c, f, {x, y});
	const uint32_t after = rd(c, civ3::globals::engine_after_key_hook);
	if (!after) return after;
	return civ3::call_indirect(c, after);
}

} // namespace

// drag(x, y), of the window that ui_defaults+0x58 drags: the move's, which
// jumps to it with its own arguments. The drag of the window's frame on to
// the pointer's (x, y) (turned into the window's coordinates in place), from the
// point ui_defaults+0x5c had: its caption (2) moves it; an edge or corner
// (10 to 17) resizes its outer rectangle, no smaller than its frame's
// minimums, and resizes its routing root (slot 0xc) to it, the drag's point
// following the right and bottom edges. The rectangles before and after,
// and the companion window's (+0x12c) as a framed window's move moves it
// too, are redrawn and presented.
CIV3_THISCALL(window_drag, 2) {
	const uint32_t window = c.ecx;
	const civ3::Window w(c, window);
	// The original's frame: 0x38 bytes of locals below four saved registers.
	constexpr uint32_t depth = 0x48;
	const uint32_t x = c.esp + 4, y = c.esp + 8;
	const uint32_t min_h = c.esp - 0x38, min_w = c.esp - 0x34;
	const uint32_t before = c.esp - 0x30, after = c.esp - 0x20, companion_rect = c.esp - 0x10;
	const bool framed = w.style() & civ3::Window::child;
	const uint32_t converted = civ3::method_at(c, depth, framed ? civ3_window_origin_from_screen : civ3_window_from_screen,
	                                           window, {x, y});
	const auto s = [](uint32_t v) { return static_cast<int32_t>(v); };
	const auto u = [](int32_t v) { return static_cast<uint32_t>(v); };
	const int32_t dx = s(rd(c, x) - state(c, drag_x)), dy = s(rd(c, y) - state(c, drag_y));
	if (!dx && !dy) return converted;
	rc::wr32(c.mem, min_w, u(w.minimum_frame_width()));
	rc::wr32(c.mem, min_h, u(w.minimum_frame_height()));
	civ3::method_at(c, depth, civ3_window_outer_size, window, {min_w, min_h});
	const int32_t wmin = s(rd(c, min_w)), hmin = s(rd(c, min_h));
	const uint32_t area = window + 0x1ac, outer = window + 0x1bc;
	// The window's rectangle (its area unframed, its outer rectangle
	// framed) at its origin, made the screen's by its invalidate.
	const auto invalidated = [&](uint32_t rect) {
		const uint32_t from = framed ? outer : area;
		const int32_t l = s(rd(c, from)), t = s(rd(c, from + 4)), r = s(rd(c, from + 8)), b = s(rd(c, from + 12));
		rc::wr32(c.mem, rect, 0);
		rc::wr32(c.mem, rect + 4, 0);
		rc::wr32(c.mem, rect + 8, u(r - l));
		rc::wr32(c.mem, rect + 12, u(b - t));
		civ3::method_at(c, depth, framed ? civ3_window_invalidate_child : civ3_window_invalidate, window, {rect});
	};
	invalidated(before);
	const uint32_t hit = state(c, drag_hit);
	if (hit != 2 && (hit < 10 || hit > 17)) return hit - 2;
	const auto at = [&](uint32_t k) { return s(rd(c, outer + 4 * k)); };
	const auto put = [&](uint32_t k, int32_t v) { rc::wr32(c.mem, outer + 4 * k, u(v)); };
	const auto shift = [&](uint32_t rect) {
		for (uint32_t k = 0; k < 4; ++k) rc::wr32(c.mem, rect + 4 * k, rd(c, rect + 4 * k) + u(k & 1 ? dy : dx));
	};
	const auto follow = [&](uint32_t cell, int32_t by) { set_state(c, cell, state(c, cell) + u(by)); };
	enum { l, t, r, b };
	// The outer rectangle no narrower or shorter than the minimums, moving
	// the edge the drag holds; where that is the right or bottom one, the
	// drag's point follows it.
	const auto narrowest = [&](bool right) {
		if (at(r) - at(l) >= wmin) return;
		if (!right) return put(l, at(r) - wmin);
		const int32_t by = at(l) - at(r) + wmin;
		put(r, at(r) + by);
		follow(drag_x, by);
	};
	const auto shortest = [&](bool bottom) {
		if (at(b) - at(t) >= hmin) return;
		if (!bottom) return put(t, at(b) - hmin);
		const int32_t by = at(t) - at(b) + hmin;
		put(b, at(b) + by);
		follow(drag_y, by);
	};
	bool companion_moved = false;
	bool resized = true;
	switch (hit) {
	case 2:
		resized = false;
		if (!framed) {
			shift(area);
		} else {
			shift(outer);
			if (const uint32_t companion = w.unknown_12c()) {
				for (uint32_t k = 0; k < 16; k += 4) rc::wr32(c.mem, companion_rect + k, rd(c, companion + 0x1ac + k));
				shift(companion + 0x1ac);
				civ3::import_at(c, depth, civ3::imports::UnionRect, {companion_rect, companion_rect, companion + 0x1ac});
				companion_moved = true;
			}
		}
		break;
	case 10:
		if (!dx) { resized = false; break; }
		put(l, at(l) + dx);
		narrowest(false);
		break;
	case 11:
		if (!dx) { resized = false; break; }
		put(r, at(r) + dx);
		follow(drag_x, dx);
		narrowest(true);
		break;
	case 12:
		if (!dy) { resized = false; break; }
		put(t, at(t) + dy);
		shortest(false);
		break;
	case 15:
		if (!dy) { resized = false; break; }
		put(b, at(b) + dy);
		follow(drag_y, dy);
		shortest(true);
		break;
	case 13:
		put(l, at(l) + dx);
		put(t, at(t) + dy);
		shortest(false);
		narrowest(false);
		break;
	case 14:
		put(r, at(r) + dx);
		put(t, at(t) + dy);
		follow(drag_x, dx);
		shortest(false);
		narrowest(true);
		break;
	case 16:
		put(l, at(l) + dx);
		put(b, at(b) + dy);
		follow(drag_y, dy);
		shortest(true);
		narrowest(false);
		break;
	case 17:
		put(r, at(r) + dx);
		put(b, at(b) + dy);
		follow(drag_x, dx);
		follow(drag_y, dy);
		shortest(true);
		narrowest(true);
		break;
	}
	if (resized) civ3::virtual_at(c, depth, w.routing_root(), 0x0c, {u(at(r) - at(l)), u(at(b) - at(t)), 0, 0});
	invalidated(after);
	civ3::import_at(c, depth, civ3::imports::UnionRect, {before, before, after});
	// The original unions the companion's rectangle whenever the window has
	// one, though only a framed window's move sets it; the window with a
	// companion (the picture popup's, 0x0049f8e0) cannot be resized, and is
	// moved only framed (docs/re/engine-windows.md, "The event sink").
	if (w.unknown_12c() && companion_moved)
		civ3::import_at(c, depth, civ3::imports::UnionRect, {before, before, companion_rect});
	civ3::call_at(c, depth, civ3_window_update_clip, {window, window + 0x1dc});
	set_state(c, presenting, 1);
	civ3::call_at(c, depth, civ3_windows_redraw, {before, 0});
	const uint32_t result = civ3::call_at(c, depth, civ3_window_present_rectangle, {before});
	set_state(c, presenting, 0);
	return result;
}

// paint(rect): the windows redrawn in `rect` and it presented.
CIV3_THISCALL(engine_sink_paint, 1) {
	const uint32_t rect = A(0);
	civ3::call(c, civ3_windows_redraw, {rect, 0});
	return civ3::call(c, civ3_window_present_rectangle, {rect});
}

// hit_test(x, y): where on the game's own window frame the screen point is,
// as WM_NCHITTEST's codes, where it has a frame and no window is dragged;
// else the client (1). A fixed window has its caption (2) above its title's
// height; a resizable one has corners (13, 14, 16, 17) and edges (10, 11,
// 12, 15) half its frame's top wide, then the caption, and otherwise no
// part of it (0).
CIV3_THISCALL(engine_sink_hit_test, 2) {
	const uint32_t host = rd(c, civ3::globals::window_host);
	if (!host || state(c, drag_window)) return 1;
	const civ3::Window w(c, host);
	if (!(w.style() & civ3::Window::child)) return 1;
	// GetWindowRect's rectangle, where the original's frame has it.
	constexpr uint32_t depth = 0x10;
	const uint32_t rect = c.esp - 0x10;
	civ3::virtual_at(c, depth, rd(c, civ3::globals::jgl), 0x38, {rect});
	const civ3::UiRect r(c, rect);
	const int32_t x = static_cast<int32_t>(A(0) - static_cast<uint32_t>(r.left().get()));
	const int32_t y = static_cast<int32_t>(A(1) - static_cast<uint32_t>(r.top().get()));
	const int32_t edge = w.frame_top() / 2;
	const int32_t caption = w.flags() & 0x10 ? w.frame_width().get() : w.frame_top().get();
	if (!(w.flags() & 0x400)) return y < caption ? 2 : 1;
	const int32_t last_y = w.bottom() - w.top() - edge - 1;
	if (x < edge) return y < edge ? 13 : y <= last_y ? 10 : 16;
	if (x > w.right() - w.left() - edge - 1) return y < edge ? 14 : y <= last_y ? 11 : 17;
	if (y < edge) return 12;
	if (y > last_y) return 15;
	return y < caption ? 2 : 0;
}

// wheel(delta, x, y): the cursor of the window under the pointer, and the
// wheel to it where the pointer is not on its frame.
CIV3_THISCALL(engine_sink_wheel, 3) {
	const uint32_t window = under_pointer(c, c.esp + 8, c.esp + 12);
	civ3::call(c, civ3_window_cursor_update, {window, 1, ~0u, ~0u});
	if (!window || state(c, in_frame)) return c.eax;
	return civ3::call_virtual(c, window, wheel_slot, {A(0), A(1), A(2)});
}

// move(x, y): a drag under way continues; otherwise the cursor of the
// window under the pointer, the last window moved over told the pointer
// left it (slot 0x70) where it is another one and no other window holds
// the input, its tooltip hidden, and the move to the window (slot 0x68,
// with the frame flag).
CIV3_THISCALL(engine_sink_mouse_move, 2) {
	if (const uint32_t dragged = state(c, drag_window)) return civ3::call_method(c, civ3_window_drag, dragged, {A(0), A(1)});
	const uint32_t window = under_pointer(c, c.esp + 4, c.esp + 8);
	civ3::call(c, civ3_window_cursor_update, {window, 1, ~0u, ~0u});
	if (!window) return c.eax;
	if (const uint32_t last = state(c, moved_over); last && window != last) {
		const uint32_t holder = state(c, input_holder);
		if (!holder || holder == last) {
			civ3::call_virtual(c, last, leave_slot, {A(0), A(1)});
			civ3::call_method(c, civ3_region_map_hide_tip, state(c, moved_over) + 0xbc);
		}
	}
	set_state(c, moved_over, window);
	return civ3::call_virtual(c, window, move_slot, {A(0), A(1), state(c, in_frame)});
}

// left_down(double, x, y): on a window's frame (or a window of a caption's
// flag), what its frame hit test gives starts a drag (its caption, 2, or an
// edge or corner, 10 to 17), its register raising it; otherwise the press
// goes to the window. Then the left press's callback and the after-key hook.
CIV3_THISCALL(engine_sink_left_down, 3) {
	const uint32_t window = under_pointer(c, c.esp + 8, c.esp + 12);
	if (window) {
		const civ3::Window w(c, window);
		const bool host = window == rd(c, civ3::globals::window_host);
		const bool frame = state(c, in_frame) != 0;
		bool pressed = true;
		if (host && frame) pressed = false;
		else if (frame || w.flags() & 0x4000000) {
			const auto x = static_cast<int32_t>(A(1)), y = static_cast<int32_t>(A(2));
			if (x >= 0 && y >= 0) {
				if (const uint32_t hit = civ3::call_virtual(c, window, frame_hit_slot, {A(1), A(2)})) {
					civ3::call_method(c, civ3_window_register, window);
					if (hit == 2 || (static_cast<int32_t>(hit) > 9 && static_cast<int32_t>(hit) <= 0x11)) {
						set_state(c, drag_hit, hit);
						set_state(c, drag_window, window);
						set_state(c, drag_x, A(1));
						set_state(c, drag_y, A(2));
						return c.eax;
					}
				}
			}
		}
		if (pressed) civ3::call_virtual(c, window, left_slot, {A(0), A(1), A(2), state(c, in_frame)});
	}
	return press_hooks(c, left_callback, A(1), A(2));
}

// left_up(x, y): no drag, and the release to the window under the pointer.
CIV3_THISCALL(engine_sink_left_up, 2) {
	set_state(c, drag_window, 0);
	const uint32_t window = under_pointer(c, c.esp + 4, c.esp + 8);
	if (!window) return window;
	return civ3::call_virtual(c, window, left_up_slot, {A(0), A(1), state(c, in_frame)});
}

// right_down(double, x, y): to the window under the pointer, then the right
// press's callback and the after-key hook.
CIV3_THISCALL(engine_sink_right_down, 3) {
	if (const uint32_t window = under_pointer(c, c.esp + 8, c.esp + 12))
		civ3::call_virtual(c, window, right_slot, {A(0), A(1), A(2), state(c, in_frame)});
	return press_hooks(c, right_callback, A(1), A(2));
}

// right_up(x, y): no drag, and the release to the window under the pointer.
CIV3_THISCALL(engine_sink_right_up, 2) {
	set_state(c, drag_window, 0);
	const uint32_t window = under_pointer(c, c.esp + 4, c.esp + 8);
	if (!window) return window;
	return civ3::call_virtual(c, window, right_up_slot, {A(0), A(1), state(c, in_frame)});
}

// size(cx, cy): the screen object's resize (its slot 0xc), where there is one.
CIV3_THISCALL(engine_sink_size, 2) {
	const uint32_t screen = rd(c, civ3::globals::engine_screen);
	if (!screen) return c.eax;
	return civ3::call_virtual(c, screen, 0x0c, {A(0), A(1), 0, 0});
}

// key(vk, down): the key with the modifiers held to the window that takes
// input, then to the key hook where it is pressed, then the after-key hook.
CIV3_THISCALL(engine_sink_key, 2) {
	uint32_t key = A(0);
	const uint32_t down = A(1);
	if (civ3::call_import(c, civ3::imports::GetKeyState, {shift_key}) & 0x8000) key |= shift_bit;
	if (civ3::call_import(c, civ3::imports::GetKeyState, {control_key}) & 0x8000) key |= control_bit;
	if (civ3::call_import(c, civ3::imports::GetKeyState, {alt_key}) & 0x8000) key |= alt_bit;
	if (const uint32_t window = civ3::call(c, civ3_engine_input_target)) civ3::call_virtual(c, window, key_slot, {key, down});
	if (const uint32_t hook = rd(c, civ3::globals::engine_key_hook); hook && down) civ3::call_indirect(c, hook, {key});
	const uint32_t after = rd(c, civ3::globals::engine_after_key_hook);
	if (!after) return after;
	return civ3::call_indirect(c, after);
}

// char(ch): to the window that takes input (a tail jump).
CIV3_THISCALL(engine_sink_char, 1) {
	const uint32_t window = civ3::call(c, civ3_engine_input_target);
	if (!window) return window;
	return civ3::call_virtual(c, window, char_slot, {A(0)});
}

// activate(state, minimized): inactive, nothing is hovered and the cursor's
// clip is let go where a window holds the mouse; active again, that window
// takes it again.
CIV3_THISCALL(engine_sink_activate, 2) {
	const uint32_t captured = rd(c, civ3::globals::window_captured);
	if (!A(0)) {
		rc::wr32(c.mem, civ3::globals::engine_hovered_window, 0);
		rc::wr32(c.mem, civ3::globals::engine_hovered_window2, 0);
		if (!captured) return 0;
		return civ3::call_import(c, civ3::imports::ClipCursor, {0});
	}
	if (!captured) return 0;
	return civ3::call_method(c, civ3_window_capture, captured, {civ3::globals::window_capture_state});
}

// timer(timer): an engine timer's posted tick (message 0x401). A one-shot
// timer stops at its second tick; while a timer is selected only it fires;
// none fires while the pump is masked.
CIV3_THISCALL(engine_sink_timer, 1) {
	const uint32_t timer = A(0);
	rc::wr32(c.mem, timer + timer_posted, 0);
	if (rd(c, civ3::globals::engine_pump_mask)) return rd(c, civ3::globals::engine_pump_mask);
	const uint32_t flags = rd(c, timer + timer_flags);
	if (flags & 1) {
		if (flags & 2) return civ3::call_method(c, civ3_timer_stop, timer);
		rc::wr32(c.mem, timer + timer_flags, flags | 2);
	}
	const uint32_t selected = rd(c, civ3::globals::timer_selected);
	if (selected && timer != selected) return selected;
	if (const uint32_t callback = rd(c, timer + timer_callback))
		civ3::call_indirect(c, callback, {rd(c, timer + timer_user)});
	const uint32_t method = rd(c, timer + timer_method);
	if (!method) return method;
	return civ3::call_indirect(c, method, {rd(c, timer + timer_user), rd(c, timer + timer_receiver)});
}

// The old network layer's message (0x402): its manager's poll, but no code
// makes the manager (docs/re/engine-legacy.md, "Earlier network and voice
// managers"), so there is nothing to poll.
CIV3_THISCALL(engine_sink_network, 0) {
	static_cast<void>(rd(c, civ3::globals::legacy_network_manager));
	return c.eax;
}
