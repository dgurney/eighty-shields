// The event sink that jgl's window procedure calls (docs/re/jgl.md, 2.3;
// docs/re/engine-windows.md, "The event sink"): its slots for the window's
// size, keys, characters, activation, timer messages and the old network
// layer's message. Its mouse slots are the window manager's.

#include "civ3/override.h"

CIV3_HAND_WRITTEN(timer_stop);
CIV3_HAND_WRITTEN(window_capture);
CIV3_HAND_WRITTEN(engine_input_target);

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

} // namespace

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
