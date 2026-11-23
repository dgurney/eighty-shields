// jgl.dll's message pumps, graphsy slots 0x124 to 0x13c and 0x148 to 0x150
// (0x1003d430 to 0x1003d8ff), which the exe's engine calls
// (civ3/engine/message_pump.cpp): messages of a kind taken off the window's
// queue and handled (translated, then dispatched to the window procedure),
// or discarded. Each peek is the platform's (platform::window::peek), which
// takes in the host's events and advances the virtual clock where it finds
// nothing, as PeekMessageA did: the pumps peek as often, in the same order.

#include "civ3/guest/jgl_override.h"
#include "jgl/graphsy.h"
#include "platform/window.h"

namespace {

namespace message = jgl::message;
using platform::window::Message;

// The message handled as Windows' loops handle one: its character posted
// for a key down, then it given to its window's procedure.
void handle(rc::Cpu& c, const Message& m) {
	platform::window::translate(c, m);
	platform::window::dispatch(c, m);
}

// One message of the kinds from `first` to `last` taken off the queue and
// handled: 1, or 0 where there is none.
uint32_t pump_one(rc::Cpu& c, uint32_t first, uint32_t last) {
	Message m;
	if (!platform::window::peek(c, m, 0, first, last, true)) return 0;
	handle(c, m);
	return 1;
}

// Every message of those kinds taken off the queue, unhandled.
void discard(rc::Cpu& c, uint32_t first, uint32_t last) {
	Message m;
	while (platform::window::peek(c, m, 0, first, last, true)) {}
}

} // namespace

// Slot 0x124 (0x1003d430): a message handled (slot 0x128), or, where there is
// none, a wait for one: 1.
JGL_THISCALL(graphsy_pump_frame, 0) {
	if (const uint32_t pumped = civ3::call_virtual(c, c.ecx, jgl::graphsy_slot::pump_message)) return pumped;
	return platform::window::wait(c) ? 1 : 0;
}

// Slot 0x128 (0x1003d450): any message taken off the queue and handled, but
// the old network layer's, which goes to the event sink's slot 0x34 (where
// there is a sink) unhandled: 1, or 0 where there is none.
JGL_THISCALL(graphsy_pump_message, 0) {
	Message m;
	if (!platform::window::peek(c, m, 0, 0, 0, true)) return 0;
	if (m.message == message::network) {
		if (const uint32_t sink = rc::rd32(c.mem, jgl::globals::event_sink)) civ3::call_virtual(c, sink, jgl::sink_slot::network);
		return 1;
	}
	handle(c, m);
	return 1;
}

// Slot 0x12c (0x1003d4c0): a message that is neither a key's nor the
// mouse's, the first that the queue holds of those up to 0xff, of 0x109 to
// 0x1ff and of 0x20b on, looked at in that order, taken off the queue and
// handled: 1, or 0 where there is none. The original keeps the three ranges'
// messages in three MSGs, takes the one of the earliest time (the first of
// equal ones) and takes it off the queue by its window and number into the
// first MSG, which it then handles: as only the peeks up to the first that
// finds one are made, the others' times are the -1 it gave them, and the
// one found is the one taken, but where its time is 0xffffffff too (the
// tick count of a session of 49.7 days) it takes the first MSG's, which
// nothing set where the first range had none (docs/re/departures.md, "The
// message pump's earliest message").
JGL_THISCALL(graphsy_pump_other, 0) {
	Message found;
	if (!platform::window::peek(c, found, 0, 0, 0xff, false) && !platform::window::peek(c, found, 0, 0x109, 0x1ff, false) &&
	    !platform::window::peek(c, found, 0, 0x20b, 0xffff, false))
		return 0;
	// What it found is still first: no peek takes a message off the queue
	// between, and the host's events that this one takes in add messages
	// after it.
	Message m = found;
	platform::window::peek(c, m, found.window, found.message, found.message, true);
	handle(c, m);
	return 1;
}

// Slots 0x130 and 0x134 (0x1003d5a0, 0x1003d5e0): a WM_PAINT, or a key's
// message (WM_KEYDOWN to WM_KEYLAST), handled: 1, or 0 where there is none.
JGL_THISCALL(graphsy_pump_paint, 0) { return pump_one(c, message::paint, message::paint); }
JGL_THISCALL(graphsy_pump_key, 0) { return pump_one(c, message::key_down, message::last_key); }

// Slots 0x138 and 0x13c (0x1003d750, 0x1003d7a0): a character's message
// (the window procedure's key handler's, until none is left), or the
// mouse's, handled: 1, or 0 where there is none.
JGL_THISCALL(graphsy_pump_char, 0) { return pump_one(c, message::character, message::character); }
JGL_THISCALL(graphsy_pump_mouse, 0) { return pump_one(c, message::mouse_move, message::wheel); }

// Slots 0x148 and 0x14c (0x1003d7f0, 0x1003d820): the keys' and the mouse's
// messages discarded.
JGL_THISCALL(graphsy_discard_keys, 0) {
	discard(c, message::key_down, message::last_key);
	return 0;
}

JGL_THISCALL(graphsy_discard_mouse, 0) {
	discard(c, message::mouse_move, message::wheel);
	return 0;
}

// Slot 0x150 (0x1003d8a0): every engine timer's message handled: 0.
JGL_THISCALL(graphsy_pump_timers, 0) {
	Message m;
	while (platform::window::peek(c, m, 0, message::timer, message::timer, true)) handle(c, m);
	return 0;
}
