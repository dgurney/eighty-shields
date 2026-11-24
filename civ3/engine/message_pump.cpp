// The engine's message-pump filters. jgl owns the native window and the
// host event queue; these wrappers decide which game events it dispatches.
#include "civ3/engine/native/message_pump.h"
#include "civ3/engine/debug_trace.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/ui/controls.h"

namespace civ3::engine {
namespace {

CIV3_GLOBAL(hovered_window, hovered_window, gaddr<Window>);
CIV3_GLOBAL(hovered_window2, hovered_window2, gaddr<Window>);

void trace(rc::Cpu& c, uint32_t count) {
	for (uint32_t i = 0; i < count; ++i) direct<debug_trace>(c);
}

void before_step(rc::Cpu& c, uint32_t traces) {
	direct<engine_poll_movies>(c);
	trace(c, traces);
}

template <auto Step>
uint32_t drain(rc::Cpu& c, uint32_t mask, uint32_t traces) {
	for (;;) {
		engine_pump_mask(c) = mask;
		if (!direct<Step>(c)) break;
	}
	engine_pump_mask(c) = 0;
	trace(c, traces);
	return 0;
}

} // namespace

uint32_t pump_frame(rc::Cpu& c) { return window_graphics(c)->pump_frame(c); }

uint32_t pump_messages_step(rc::Cpu& c) {
	before_step(c, 2);
	return window_graphics(c)->pump_message(c);
}

uint32_t pump_messages_idle(rc::Cpu& c) { return drain<pump_messages_step>(c, 0x3f, 1); }

uint32_t cursor_update(rc::Cpu& c) {
	before_step(c, 2);
	return window_graphics(c)->pump_other(c);
}

uint32_t pump_messages(rc::Cpu& c) { return drain<cursor_update>(c, 0x20, 2); }

uint32_t pump_paint_step(rc::Cpu& c) {
	before_step(c, 2);
	return window_graphics(c)->pump_paint(c);
}

uint32_t flush_paint_messages(rc::Cpu& c) { return drain<pump_paint_step>(c, 1, 0); }

uint32_t pump_keyboard_step(rc::Cpu& c) {
	before_step(c, 1);
	return window_graphics(c)->pump_key(c);
}

uint32_t pump_keyboard(rc::Cpu& c) { return drain<pump_keyboard_step>(c, 2, 1); }

uint32_t pump_mouse_step(rc::Cpu& c) {
	before_step(c, 1);
	return window_graphics(c)->pump_mouse(c);
}

uint32_t pump_mouse(rc::Cpu& c) { return drain<pump_mouse_step>(c, 8, 1); }

uint32_t game_prepare_screens(rc::Cpu& c) {
	direct<pump_discard_keys>(c);
	direct<pump_discard_mouse>(c);
	return direct<debug_trace>(c);
}

uint32_t pump_discard_keys(rc::Cpu& c) {
	const Ptr<WindowGraphics> graphics = window_graphics(c);
	if (graphics) graphics->discard_keys(c);
	return direct<debug_trace>(c);
}

uint32_t pump_discard_mouse(rc::Cpu& c) {
	const Ptr<WindowGraphics> graphics = window_graphics(c);
	if (graphics) graphics->discard_mouse(c);
	hovered_window(c) = nullptr;
	hovered_window2(c) = nullptr;
	return direct<debug_trace>(c);
}

uint32_t timer_flush_messages(rc::Cpu& c) {
	const Ptr<WindowGraphics> graphics = window_graphics(c);
	return graphics ? graphics->pump_timers(c) : 0;
}

} // namespace civ3::engine

CIV3_ADAPTER(pump_frame, civ3::engine::pump_frame);
CIV3_ADAPTER(pump_messages_step, civ3::engine::pump_messages_step);
CIV3_ADAPTER(pump_messages_idle, civ3::engine::pump_messages_idle);
CIV3_ADAPTER(cursor_update, civ3::engine::cursor_update);
CIV3_ADAPTER(pump_messages, civ3::engine::pump_messages);
CIV3_ADAPTER(pump_paint_step, civ3::engine::pump_paint_step);
CIV3_ADAPTER(flush_paint_messages, civ3::engine::flush_paint_messages);
CIV3_ADAPTER(pump_keyboard_step, civ3::engine::pump_keyboard_step);
CIV3_ADAPTER(pump_keyboard, civ3::engine::pump_keyboard);
CIV3_ADAPTER(pump_mouse_step, civ3::engine::pump_mouse_step);
CIV3_ADAPTER(pump_mouse, civ3::engine::pump_mouse);
CIV3_ADAPTER(game_prepare_screens, civ3::engine::game_prepare_screens);
CIV3_ADAPTER(pump_discard_keys, civ3::engine::pump_discard_keys);
CIV3_ADAPTER(pump_discard_mouse, civ3::engine::pump_discard_mouse);
CIV3_ADAPTER(timer_flush_messages, civ3::engine::timer_flush_messages);
