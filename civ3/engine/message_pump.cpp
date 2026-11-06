// The engine's message-pump filters. jgl owns the native window and the
// host event queue; these wrappers decide which game events it dispatches.
#include "civ3/override.h"

CIV3_RECOMPILED(debug_trace);
CIV3_RECOMPILED(engine_poll_movies);
CIV3_HAND_WRITTEN(pump_messages_step);
CIV3_HAND_WRITTEN(cursor_update);
CIV3_HAND_WRITTEN(pump_paint_step);
CIV3_HAND_WRITTEN(pump_keyboard_step);
CIV3_HAND_WRITTEN(pump_mouse_step);
CIV3_HAND_WRITTEN(pump_discard_keys);
CIV3_HAND_WRITTEN(pump_discard_mouse);

namespace {

uint32_t pump(rc::Cpu& c, uint32_t slot, uint32_t traces) {
	civ3::call(c, civ3_engine_poll_movies);
	for (uint32_t n = 0; n < traces; ++n) civ3::call(c, civ3_debug_trace);
	return civ3::call_virtual(c, rc::rd32(c.mem, civ3::globals::jgl), slot);
}

uint32_t drain(rc::Cpu& c, uint32_t mask, rc::HostFn step, uint32_t traces) {
	for (;;) {
		rc::wr32(c.mem, civ3::globals::engine_pump_mask, mask);
		if (!civ3::call(c, step)) break;
	}
	rc::wr32(c.mem, civ3::globals::engine_pump_mask, 0);
	for (uint32_t n = 0; n < traces; ++n) civ3::call(c, civ3_debug_trace);
	return 0;
}

} // namespace

CIV3_CDECL(pump_frame) { return civ3::call_virtual(c, rc::rd32(c.mem, civ3::globals::jgl), 0x124); }
CIV3_CDECL(pump_messages_step) { return pump(c, 0x128, 2); }
CIV3_CDECL(pump_messages_idle) { return drain(c, 0x3f, civ3_pump_messages_step, 1); }
CIV3_CDECL(cursor_update) { return pump(c, 0x12c, 2); }
CIV3_CDECL(pump_messages) { return drain(c, 0x20, civ3_cursor_update, 2); }
CIV3_CDECL(pump_paint_step) { return pump(c, 0x130, 2); }
CIV3_CDECL(flush_paint_messages) { return drain(c, 1, civ3_pump_paint_step, 0); }
CIV3_CDECL(pump_keyboard_step) { return pump(c, 0x134, 1); }
CIV3_CDECL(pump_keyboard) { return drain(c, 2, civ3_pump_keyboard_step, 1); }
CIV3_CDECL(pump_mouse_step) { return pump(c, 0x13c, 1); }
CIV3_CDECL(pump_mouse) { return drain(c, 8, civ3_pump_mouse_step, 1); }

CIV3_CDECL(game_prepare_screens) {
	civ3::call(c, civ3_pump_discard_keys);
	civ3::call(c, civ3_pump_discard_mouse);
	return civ3::call(c, civ3_debug_trace);
}

CIV3_CDECL(pump_discard_keys) {
	if (const uint32_t jgl = rc::rd32(c.mem, civ3::globals::jgl)) civ3::call_virtual(c, jgl, 0x148);
	return civ3::call(c, civ3_debug_trace);
}

CIV3_CDECL(pump_discard_mouse) {
	if (const uint32_t jgl = rc::rd32(c.mem, civ3::globals::jgl)) civ3::call_virtual(c, jgl, 0x14c);
	rc::wr32(c.mem, civ3::globals::engine_hovered_window, 0);
	rc::wr32(c.mem, civ3::globals::engine_hovered_window2, 0);
	return civ3::call(c, civ3_debug_trace);
}

CIV3_CDECL(timer_flush_messages) {
	if (const uint32_t jgl = rc::rd32(c.mem, civ3::globals::jgl)) return civ3::call_virtual(c, jgl, 0x150);
	return 0;
}
