// KERNEL32: critical sections, events, mutexes and waits.

#include "platform/sync.h"
#include "platform/timer.h"
#include "platform/clock.h"
#include "hle/hle.h"
#include "hle/objects.h"
#include "platform/file.h"
#include "platform/process.h"

#include <chrono>
#include <deque>
#include <thread>

namespace hle {

HLE_API("kernel32", InitializeCriticalSection, 1) { platform::sync::initialize(c, A(0)); return 0; }
HLE_API("kernel32", DeleteCriticalSection, 1) { platform::sync::destroy(c, A(0)); return 0; }
HLE_API("kernel32", EnterCriticalSection, 1) { platform::sync::enter(c, A(0)); return 0; }
HLE_API("kernel32", LeaveCriticalSection, 1) { platform::sync::leave(c, A(0)); return 0; }

// ------------------------------------------------------------ interlocked

// The guest's locked-instruction helpers, which also handle unaligned
// operands on hosts that fault on them.
HLE_API("kernel32", InterlockedIncrement, 1) { return rc::atomic_fetch_add32(rc::mem(), A(0), 1) + 1; }
HLE_API("kernel32", InterlockedDecrement, 1) { return rc::atomic_fetch_sub32(rc::mem(), A(0), 1) - 1; }
// ------------------------------------------------------------------ sleep

HLE_API("kernel32", Sleep, 1) { platform::timer::sleep(c, A(0)); return 0; }

// ---------------------------------------------------------- sync objects

template <class T> static uint32_t create_named(uint32_t name_ptr, std::function<std::shared_ptr<T>()> make) {
	std::string name = name_ptr ? cstr(name_ptr) : "";
	if (!name.empty()) {
		if (auto existing = find_named(name)) {
			if (!std::dynamic_pointer_cast<T>(existing)) {
				set_last_error(ERROR_INVALID_HANDLE); // the name belongs to another kind of object
				return 0;
			}
			set_last_error(ERROR_ALREADY_EXISTS);
			return handle_new(existing);
		}
	}
	auto obj = make();
	obj->name = name;
	bool exists_elsewhere = false;
	if (!name.empty()) exists_elsewhere = !add_named(name, obj);
	set_last_error(exists_elsewhere ? ERROR_ALREADY_EXISTS : ERROR_SUCCESS);
	return handle_new(obj);
}

HLE_API("kernel32", SetEvent, 1) { return platform::sync::signal_event(c, A(0), true); }

HLE_API("kernel32", ResetEvent, 1) { return platform::sync::signal_event(c, A(0), false); }

static uint32_t create_mutex(uint32_t name, bool owned) {
	const uint32_t tid = rc::current_thread_id();
	return create_named<Mutex>(name, [&] {
		auto m = std::make_shared<Mutex>();
		if (owned) {
			m->owner = tid;
			m->count = 1;
		}
		return m;
	});
}

static uint32_t release_mutex(uint32_t handle) {
	auto m = handle_as<Mutex>(handle);
	if (!m) return 0;
	std::lock_guard lk(dispatcher_lock());
	if (m->owner != rc::current_thread_id() || !m->count) return 0;
	if (--m->count == 0) m->owner = 0;
	dispatcher_notify();
	return 1;
}

HLE_API("kernel32", CreateMutexA, 3) { return create_mutex(A(2), A(1) != 0); }
HLE_API("kernel32", ReleaseMutex, 1) { return release_mutex(A(0)); }

HLE_API("kernel32", WaitForMultipleObjects, 4) {
	const uint32_t result = platform::sync::wait_handles(c, A(0), A(1), A(2) != 0, A(3));
	if (result == WAIT_FAILED) set_last_error(ERROR_INVALID_HANDLE);
	return result;
}

HLE_API("kernel32", CloseHandle, 1) {
	if (A(0) == CURRENT_PROCESS || A(0) == CURRENT_THREAD) return 1;
	// A file's handle is the platform's (k32_file.cpp).
	switch (const platform::file::Error e = platform::file::close(c, A(0))) {
	case platform::file::Error::none: return 1;
	case platform::file::Error::invalid_handle: break;
	default: set_last_error(platform::file::windows_error(e)); return 0;
	}
	if (!handle_close(A(0))) {
		set_last_error(ERROR_INVALID_HANDLE);
		return 0;
	}
	return 1;
}

} // namespace hle

// The game's one instance (platform/process.h): the HLE's named mutex, which
// another copy of the game in the same process tree finds by its name.
namespace platform::process {

uint32_t lock_instance(rc::Cpu&, uint32_t name, bool& running) {
	const uint32_t handle = hle::create_mutex(name, true);
	running = handle && hle::last_error() == hle::ERROR_ALREADY_EXISTS;
	return handle;
}

uint32_t unlock_instance(rc::Cpu&, uint32_t handle) { return hle::release_mutex(handle); }

} // namespace platform::process
