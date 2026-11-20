// The platform timer API uses the same guest stubs as the originals' Win32
// calls, so the call log compares the timer ids, callbacks and intervals.
#include "platform/timer.h"
#include "civ3/override.h"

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
