// Engine message-pump filters dispatching events from jgl's host queue.
#include "civ3/engine/window.h"
#include "civ3/engine/state.h"
#include "civ3/engine/debug_trace.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/ui/controls.h"

namespace civ3::engine {
namespace {

void trace(uint32_t count) {
	for (uint32_t i = 0; i < count; ++i) debug_trace();
}

void before_step(uint32_t traces) {
	engine_poll_movies();
	trace(traces);
}

template <auto Step>
uint32_t drain(uint32_t mask, uint32_t traces) {
	for (;;) {
		engine_pump_mask() = mask;
		if (!Step()) break;
	}
	engine_pump_mask() = 0;
	trace(traces);
	return 0;
}

} // namespace

// The AVI player list is never populated.
uint32_t engine_poll_movies() { return 0; }

uint32_t pump_frame() { return window_graphics().pump_frame(); }

uint32_t pump_messages_step() {
	before_step(2);
	return window_graphics().pump_message();
}

uint32_t pump_messages_idle() { return drain<pump_messages_step>(0x3f, 1); }

uint32_t cursor_update() {
	before_step(2);
	return window_graphics().pump_other();
}

uint32_t pump_messages() { return drain<cursor_update>(0x20, 2); }

uint32_t pump_paint_step() {
	before_step(2);
	return window_graphics().pump_paint();
}

uint32_t flush_paint_messages() { return drain<pump_paint_step>(1, 0); }

uint32_t pump_keyboard_step() {
	before_step(1);
	return window_graphics().pump_key();
}

uint32_t pump_keyboard() { return drain<pump_keyboard_step>(2, 1); }

uint32_t pump_mouse_step() {
	before_step(1);
	return window_graphics().pump_mouse();
}

uint32_t pump_mouse() { return drain<pump_mouse_step>(8, 1); }

uint32_t game_prepare_screens() {
	pump_discard_keys();
	pump_discard_mouse();
	return debug_trace();
}

uint32_t pump_discard_keys() {
	const WindowGraphics graphics = window_graphics();
	if (graphics) graphics.discard_keys();
	return debug_trace();
}

uint32_t pump_discard_mouse() {
	const WindowGraphics graphics = window_graphics();
	if (graphics) graphics.discard_mouse();
	window_system().hovered_window() = nullptr;
	window_system().secondary_hovered_window() = nullptr;
	return debug_trace();
}

uint32_t timer_flush_messages() {
	const WindowGraphics graphics = window_graphics();
	return graphics ? graphics.pump_timers() : 0;
}

} // namespace civ3::engine

