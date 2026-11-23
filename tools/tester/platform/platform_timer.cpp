// The platform timer API uses the same guest stubs as the originals' Win32
// calls, so the call log compares the timer ids, callbacks and intervals.
#include "platform/timer.h"
#include "platform/clock.h"
#include "civ3/guest/override.h"
#include "tester_clock.h"

namespace platform::timer {

uint32_t ticks(rc::Cpu& c) {
	return civ3::platform_import(c, civ3::imports::GetTickCount);
}

uint32_t frequency(rc::Cpu& c, uint32_t dest) {
	return civ3::platform_import(c, civ3::imports::QueryPerformanceFrequency, {dest});
}

uint32_t counter(rc::Cpu& c, uint32_t dest) {
	return civ3::platform_import(c, civ3::imports::QueryPerformanceCounter, {dest});
}

void local_time(rc::Cpu& c, uint32_t dest) {
	civ3::platform_import(c, civ3::imports::GetLocalTime, {dest});
}

void sleep(rc::Cpu& c, uint32_t ms) {
	civ3::platform_import(c, civ3::imports::Sleep, {ms});
}

uint32_t milliseconds(rc::Cpu& c) { return civ3::platform_import(c, civ3::imports::timeGetTime); }

// The test's clock (tester_clock.h): the cell that timeGetTime's stub moves on
// by the state's step before each read and gives, and the state's model of the
// wait. A due not ahead of the clock is not the condition's, and traps, which
// the original's run never does. The jump moves the clock on as the
// original's spin's queries but its last would (platform::clock's skip); the
// early wake returns at once, as an interrupted sleep can, so that the caller
// queries and tests again, as the original's spin does.
void wait_until(rc::Cpu& c, Spin spin, uint32_t due) {
	const uint32_t now = rc::rd32(c.mem, tester_clock::CLOCK);
	if (static_cast<int32_t>(due - now) <= 0) rc::trap(c, spin.address(), "wait_until: the due is not ahead of the clock");
	if (rc::rd32(c.mem, tester_clock::WAIT_MODEL) == tester_clock::EARLY_WAKE) return;
	const uint32_t step = rc::rd32(c.mem, tester_clock::WAIT_STEP);
	const uint64_t skipped = platform::clock::queries_before(0, due - now, step);
	rc::wr32(c.mem, tester_clock::CLOCK, now + static_cast<uint32_t>(skipped * step));
}

uint32_t start_message(rc::Cpu& c, uint32_t window, uint32_t id, uint32_t interval, uint32_t callback) {
	return civ3::platform_import(c, civ3::imports::SetTimer, {window, id, interval, callback});
}

bool cancel_message(rc::Cpu& c, uint32_t window, uint32_t id) {
	return civ3::platform_import(c, civ3::imports::KillTimer, {window, id}) != 0;
}

uint32_t start_callback(rc::Cpu& c, uint32_t interval, uint32_t resolution, uint32_t callback, uint32_t user,
	                    bool periodic) {
	return civ3::platform_import(c, civ3::imports::timeSetEvent, {interval, resolution, callback, user, periodic ? 1u : 0u});
}

uint32_t cancel_callback(rc::Cpu& c, uint32_t id) {
	return civ3::platform_import(c, civ3::imports::timeKillEvent, {id});
}

bool post(rc::Cpu& c, uint32_t window, uint32_t message, uint32_t wparam, uint32_t lparam) {
	return civ3::platform_import(c, civ3::imports::PostMessageA, {window, message, wparam, lparam}) != 0;
}

} // namespace platform::timer
