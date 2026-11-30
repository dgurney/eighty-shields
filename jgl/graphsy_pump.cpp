// jgl.dll's message pumps, graphsy slots 0x124..0x13c and 0x148..0x150 (0x1003d430..0x1003d8ff).
// Each peek is one of the original's PeekMessageA calls, in its order, for the events'
// delivery and the virtual clock's advance.

#include "platform/host/autotest.h"
#include "civ3/guest/jgl_override.h"
#include "jgl/graphsy.h"
#include "platform/window.h"

namespace jgl::graphsy {
uint32_t pump_frame(Graphsy* self);
uint32_t pump_message(Graphsy*);
uint32_t pump_other(Graphsy*);
uint32_t pump_paint(Graphsy*);
uint32_t pump_key(Graphsy*);
uint32_t pump_char(Graphsy*);
uint32_t pump_mouse(Graphsy*);
uint32_t discard_keys(Graphsy*);
uint32_t discard_mouse(Graphsy*);
uint32_t pump_timers(Graphsy*);
}

namespace {

using platform::window::Event;
using platform::window::Filter;
using Type = Event::Type;

// The event handled as Windows' loops handle a message: its character
// posted for a key down, then it dispatched.
void handle(const Event& m) {
	platform::window::translate(m);
	platform::window::dispatch(m);
}

// One event of the kinds `filter` takes off the queue and handled: 1, or 0
// where there is none.
uint32_t pump_one(Filter filter) {
	Event m;
	if (!platform::window::peek(m, filter, true)) return 0;
	handle(m);
	return 1;
}

// Every event of those kinds taken off the queue, unhandled.
void discard(Filter filter) {
	Event m;
	while (platform::window::peek(m, filter, true)) {}
}

} // namespace

// Slot 0x124 (0x1003d430): an event handled (slot 0x128), or, where there is
// none, a wait for one: 1.
uint32_t jgl::graphsy::pump_frame(Graphsy* self) {
	const platform::host::autotest::WaitSite wait_site(0x1003d430u /* graphsy_pump_frame */);
	if (const uint32_t pumped = self->pump_message()) return pumped;
	return platform::window::wait() ? 1 : 0;
}

// Slot 0x128 (0x1003d450): any event taken off the queue and handled: 1, or
// 0 where there is none. The original gives the old network layer's message
// (0x402) to the event sink's slot 0x34 instead, but nothing posts it.
uint32_t jgl::graphsy::pump_message(Graphsy*) {
	const platform::host::autotest::WaitSite wait_site(0x1003d450u /* graphsy_pump_message */);
	Event m;
	if (!platform::window::peek(m, Filter::any, true)) return 0; // 0, 0: every message
	handle(m);
	return 1;
}

// Slot 0x12c (0x1003d4c0): the first event that is neither a key's nor the
// mouse's handled, looked for in the original's message ranges in their
// order: 0x00..0xff (a display change, painting), 0x109..0x1ff (a close, a
// queued timer's tick), and 0x20b..0xffff (an engine timer's tick).
uint32_t jgl::graphsy::pump_other(Graphsy*) {
	const platform::host::autotest::WaitSite wait_site(0x1003d4c0u /* graphsy_pump_other */);
	Event found;
	if (!platform::window::peek(found, Filter::only(Type::display_change) | Filter::paint, false) &&       // 0x00..0xff
	    !platform::window::peek(found, Filter::only(Type::close) | Filter::only(Type::scheduled), false) && // 0x109..0x1ff
	    !platform::window::peek(found, Filter::timer_tick, false))                                         // 0x20b..0xffff
		return 0;
	// What it found is still first of its type: no peek takes an event off
	// the queue between, and the host's events that this one takes in add
	// events after it.
	Event m = found;
	platform::window::peek(m, Filter::only(found.type), true); // its own number, both ends
	handle(m);
	return 1;
}

// Slots 0x130 and 0x134 (0x1003d5a0, 0x1003d5e0): a paint, or a key's event
// (a system key's character among them), handled: 1, or 0 where there is
// none.
uint32_t jgl::graphsy::pump_paint(Graphsy*) {
	const platform::host::autotest::WaitSite wait_site(0x1003d5a0u /* graphsy_pump_paint */); return pump_one(Filter::paint); /* 0x0f..0x0f */ }
uint32_t jgl::graphsy::pump_key(Graphsy*) {
	const platform::host::autotest::WaitSite wait_site(0x1003d5e0u /* graphsy_pump_key */); return pump_one(Filter::key); /* 0x100..0x108 */ }

// Slots 0x138 and 0x13c (0x1003d750, 0x1003d7a0): a character's event (the
// window procedure's key handler's, until none is left), or the mouse's,
// handled: 1, or 0 where there is none.
uint32_t jgl::graphsy::pump_char(Graphsy*) {
	const platform::host::autotest::WaitSite wait_site(0x1003d750u /* graphsy_pump_char */); return pump_one(Filter::character); /* 0x102..0x102 */ }
uint32_t jgl::graphsy::pump_mouse(Graphsy*) {
	const platform::host::autotest::WaitSite wait_site(0x1003d7a0u /* graphsy_pump_mouse */); return pump_one(Filter::mouse); /* 0x200..0x20a */ }

// Slots 0x148 and 0x14c (0x1003d7f0, 0x1003d820): the keys' and the mouse's
// events discarded.
uint32_t jgl::graphsy::discard_keys(Graphsy*) {
	const platform::host::autotest::WaitSite wait_site(0x1003d7f0u /* graphsy_discard_keys */);
	discard(Filter::key); // 0x100..0x108
	return 0;
}

uint32_t jgl::graphsy::discard_mouse(Graphsy*) {
	const platform::host::autotest::WaitSite wait_site(0x1003d820u /* graphsy_discard_mouse */);
	discard(Filter::mouse); // 0x200..0x20a
	return 0;
}

// Slot 0x150 (0x1003d8a0): every engine timer's tick handled: 0.
uint32_t jgl::graphsy::pump_timers(Graphsy*) {
	const platform::host::autotest::WaitSite wait_site(0x1003d8a0u /* graphsy_pump_timers */);
	Event m;
	while (platform::window::peek(m, Filter::timer_tick, true)) handle(m); // 0x401..0x401
	return 0;
}

