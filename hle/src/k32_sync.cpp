#include "hle/hle.h"
#include "platform/sync.h"
#include "platform/process.h"
#include "platform/timer.h"
#include "platform/file.h"
#include "platform/objects.h"

namespace hle {
using namespace platform::sync;

HLE_API("kernel32", InitializeCriticalSection, 1) { platform::sync::initialize(c.mem + A(0)); return 0; }

HLE_API("kernel32", DeleteCriticalSection, 1) { platform::sync::destroy(c.mem + A(0)); return 0; }

HLE_API("kernel32", EnterCriticalSection, 1) { platform::sync::enter(c.mem + A(0)); return 0; }

HLE_API("kernel32", LeaveCriticalSection, 1) { platform::sync::leave(c.mem + A(0)); return 0; }

HLE_API("kernel32", InterlockedIncrement, 1) { return rc::atomic_fetch_add32(rc::mem(), A(0), 1) + 1; }

HLE_API("kernel32", InterlockedDecrement, 1) { return rc::atomic_fetch_sub32(rc::mem(), A(0), 1) - 1; }

HLE_API("kernel32", Sleep, 1) { platform::timer::sleep(c, A(0)); return 0; }

HLE_API("kernel32", SetEvent, 1) { return platform::sync::signal_event(c, A(0), true); }

HLE_API("kernel32", ResetEvent, 1) { return platform::sync::signal_event(c, A(0), false); }

HLE_API("kernel32", CreateMutexA, 3) { return create_mutex(A(2) ? reinterpret_cast<const char*>(c.mem + A(2)) : nullptr, A(1) != 0); }

HLE_API("kernel32", ReleaseMutex, 1) { return release_mutex(A(0)); }

HLE_API("kernel32", WaitForMultipleObjects, 4) {
	std::vector<std::shared_ptr<KObject>> objects;
	for (uint32_t i = 0; i < A(0); ++i) {
		auto object = handle_get(rd32(A(1) + 4 * i));
		if (!object) {
			set_last_error(ERROR_INVALID_HANDLE);
			return WAIT_FAILED;
		}
		objects.push_back(std::move(object));
	}
	const uint32_t result = wait_for(objects, A(2) != 0, A(3));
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
