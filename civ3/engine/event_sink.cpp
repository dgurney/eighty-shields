// The event sink that jgl's window procedure calls (docs/re/jgl.md, 2.3;
// docs/re/engine-windows.md, "The event sink"): its slots for the window's
// size, paint, hit test, keys, characters, the mouse's wheel, presses and
// releases, activation, timer messages and the old network layer's message.
// Its mouse move (0x00630320), with the drag of a window it continues,
// stays recompiled.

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

uint32_t state(const rc::Cpu& c, uint32_t at) { return rd(c, civ3::globals::ui_defaults + at); }
void set_state(rc::Cpu& c, uint32_t at, uint32_t v) { rc::wr32(c.mem, civ3::globals::ui_defaults + at, v); }

// The window's mouse slots: the wheel (delta, x, y), a left press (double, x, y, in frame) and its
// release (x, y, in frame), a right press and release likewise, and its
// hit test of a press on its frame (x, y).
constexpr uint32_t wheel_slot = 0x64, frame_hit_slot = 0x144,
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
