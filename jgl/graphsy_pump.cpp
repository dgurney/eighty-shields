// jgl.dll's message pumps, graphsy slots 0x124 to 0x13c and 0x148 to 0x150
// (0x1003d430 to 0x1003d8ff), which the exe's engine calls
// (civ3/engine/message_pump.cpp): messages of a kind taken off the window's
// queue and handled (translated, then dispatched to the window procedure),
// or discarded. Each peek is the platform's (platform::window::peek), which
// takes in the host's events and advances the virtual clock where it finds
// nothing, as PeekMessageA did: the pumps peek as often, in the same order.

#include "platform/host/autotest.h"
#include "civ3/guest/jgl_override.h"
#include "jgl/graphsy.h"
#include "platform/window.h"

namespace jgl::graphsy {
uint32_t pump_frame(Graphsy self);
uint32_t pump_message(Graphsy);
uint32_t pump_other(Graphsy);
uint32_t pump_paint(Graphsy);
uint32_t pump_key(Graphsy);
uint32_t pump_char(Graphsy);
uint32_t pump_mouse(Graphsy);
uint32_t discard_keys(Graphsy);
uint32_t discard_mouse(Graphsy);
uint32_t pump_timers(Graphsy);
}

namespace {

namespace message = jgl::message;
using platform::window::Message;

// The message handled as Windows' loops handle one: its character posted
// for a key down, then it given to its window's procedure.
void handle(const Message& m) {
	platform::window::translate(m);
	platform::window::dispatch(m);
}

// One message of the kinds from `first` to `last` taken off the queue and
// handled: 1, or 0 where there is none.
uint32_t pump_one(uint32_t first, uint32_t last) {
	Message m;
	if (!platform::window::peek(m, 0, first, last, true)) return 0;
	handle(m);
	return 1;
}

// Every message of those kinds taken off the queue, unhandled.
void discard(uint32_t first, uint32_t last) {
	Message m;
	while (platform::window::peek(m, 0, first, last, true)) {}
}

} // namespace

// Slot 0x124 (0x1003d430): a message handled (slot 0x128), or, where there is
// none, a wait for one: 1.
uint32_t jgl::graphsy::pump_frame(Graphsy self) {
	const platform::host::autotest::WaitSite wait_site(0x1003d430u /* graphsy_pump_frame */);
	if (const uint32_t pumped = self.pump_message()) return pumped;
	return platform::window::wait() ? 1 : 0;
}

// Slot 0x128 (0x1003d450): any message taken off the queue and handled, but
// the old network layer's, which goes to the event sink's slot 0x34 (where
// there is a sink) unhandled: 1, or 0 where there is none.
uint32_t jgl::graphsy::pump_message(Graphsy) {
	const platform::host::autotest::WaitSite wait_site(0x1003d450u /* graphsy_pump_message */);
	Message m;
	if (!platform::window::peek(m, 0, 0, 0, true)) return 0;
	if (m.message == message::network) {
		if (const EventSink sink = *event_sink()) sink.network();
		return 1;
	}
	handle(m);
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
uint32_t jgl::graphsy::pump_other(Graphsy) {
	const platform::host::autotest::WaitSite wait_site(0x1003d4c0u /* graphsy_pump_other */);
	Message found;
	if (!platform::window::peek(found, 0, 0, 0xff, false) && !platform::window::peek(found, 0, 0x109, 0x1ff, false) &&
	    !platform::window::peek(found, 0, 0x20b, 0xffff, false))
		return 0;
	// What it found is still first: no peek takes a message off the queue
	// between, and the host's events that this one takes in add messages
	// after it.
	Message m = found;
	platform::window::peek(m, found.window, found.message, found.message, true);
	handle(m);
	return 1;
}

// Slots 0x130 and 0x134 (0x1003d5a0, 0x1003d5e0): a WM_PAINT, or a key's
// message (WM_KEYDOWN to WM_KEYLAST), handled: 1, or 0 where there is none.
uint32_t jgl::graphsy::pump_paint(Graphsy) {
	const platform::host::autotest::WaitSite wait_site(0x1003d5a0u /* graphsy_pump_paint */); return pump_one(message::paint, message::paint); }
uint32_t jgl::graphsy::pump_key(Graphsy) {
	const platform::host::autotest::WaitSite wait_site(0x1003d5e0u /* graphsy_pump_key */); return pump_one(message::key_down, message::last_key); }

// Slots 0x138 and 0x13c (0x1003d750, 0x1003d7a0): a character's message
// (the window procedure's key handler's, until none is left), or the
// mouse's, handled: 1, or 0 where there is none.
uint32_t jgl::graphsy::pump_char(Graphsy) {
	const platform::host::autotest::WaitSite wait_site(0x1003d750u /* graphsy_pump_char */); return pump_one(message::character, message::character); }
uint32_t jgl::graphsy::pump_mouse(Graphsy) {
	const platform::host::autotest::WaitSite wait_site(0x1003d7a0u /* graphsy_pump_mouse */); return pump_one(message::mouse_move, message::wheel); }

// Slots 0x148 and 0x14c (0x1003d7f0, 0x1003d820): the keys' and the mouse's
// messages discarded.
uint32_t jgl::graphsy::discard_keys(Graphsy) {
	const platform::host::autotest::WaitSite wait_site(0x1003d7f0u /* graphsy_discard_keys */);
	discard(message::key_down, message::last_key);
	return 0;
}

uint32_t jgl::graphsy::discard_mouse(Graphsy) {
	const platform::host::autotest::WaitSite wait_site(0x1003d820u /* graphsy_discard_mouse */);
	discard(message::mouse_move, message::wheel);
	return 0;
}

// Slot 0x150 (0x1003d8a0): every engine timer's message handled: 0.
uint32_t jgl::graphsy::pump_timers(Graphsy) {
	const platform::host::autotest::WaitSite wait_site(0x1003d8a0u /* graphsy_pump_timers */);
	Message m;
	while (platform::window::peek(m, 0, message::timer, message::timer, true)) handle(m);
	return 0;
}

