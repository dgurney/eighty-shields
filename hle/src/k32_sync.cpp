// KERNEL32: critical sections, events, mutexes and waits.

#include "hle/clock.h"
#include "hle/hle.h"
#include "hle/objects.h"
#include "platform/file.h"
#include "platform/process.h"

#include <chrono>
#include <deque>
#include <thread>

namespace hle {

// ------------------------------------------------------ critical sections
//
// CRITICAL_SECTION is 24 bytes of guest memory; we keep a host mutex for each
// and store its index (tagged) in the LockSemaphore field. jgl creates and
// deletes one per surface and sprite, so indices are recycled, except those of
// sections deleted while another thread holds them.

namespace {
constexpr uint32_t kCsTag = 0xC5000000, kCsIndexMask = 0x00FFFFFF;
std::mutex g_cs_lock;
std::deque<std::recursive_mutex> g_cs; // deque: stable addresses
std::vector<uint32_t> g_cs_free;

std::recursive_mutex& cs_mutex(uint32_t cs) {
	const uint32_t v = rd32(cs + 0x10);
	// Windows deadlocks on an uninitialised critical section; this is louder.
	if ((v & ~kCsIndexMask) != kCsTag) rc::fatal("critical section %08x used without InitializeCriticalSection", cs);
	std::lock_guard lk(g_cs_lock);
	return g_cs[v & kCsIndexMask];
}
} // namespace

HLE_API("kernel32", InitializeCriticalSection, 1) {
	const uint32_t cs = A(0);
	std::memset(gw(cs, 24), 0, 24);
	wr32(cs + 4, 0xFFFFFFFF); // LockCount
	std::lock_guard lk(g_cs_lock);
	uint32_t index;
	if (!g_cs_free.empty()) {
		index = g_cs_free.back();
		g_cs_free.pop_back();
	} else {
		if (g_cs.size() > kCsIndexMask) rc::fatal("more than %u live or retired critical sections", kCsIndexMask + 1);
		g_cs.emplace_back();
		index = static_cast<uint32_t>(g_cs.size() - 1);
	}
	wr32(cs + 0x10, kCsTag | index);
	return 0;
}

HLE_API("kernel32", DeleteCriticalSection, 1) {
	const uint32_t cs = A(0);
	const uint32_t v = rd32(cs + 0x10);
	if ((v & ~kCsIndexMask) != kCsTag) rc::fatal("DeleteCriticalSection(%08x) on an uninitialised critical section", cs);
	const uint32_t index = v & kCsIndexMask;
	std::lock_guard lk(g_cs_lock);
	std::recursive_mutex& m = g_cs[index];
	// Windows lets the owner delete a section it still holds; our mutex is
	// reused, so release those holds first.
	if (rd32(cs + 0xC) == rc::current_thread_id())
		for (uint32_t depth = rd32(cs + 8); depth; --depth) m.unlock();
	// Windows also lets another thread hold the section, as long as nobody
	// uses it again. That thread's lock can't be released from here, so the
	// mutex is retired instead of reused.
	if (m.try_lock()) {
		m.unlock();
		g_cs_free.push_back(index);
	} else {
		RC_DEBUG("DeleteCriticalSection(%08x) while another thread holds it; retiring mutex %u", cs, index);
	}
	wr32(cs + 0x10, 0);
	return 0;
}

HLE_API("kernel32", EnterCriticalSection, 1) {
	const uint32_t cs = A(0);
	cs_mutex(cs).lock();
	wr32(cs + 8, rd32(cs + 8) + 1);
	wr32(cs + 0xC, rc::current_thread_id());
	return 0;
}

HLE_API("kernel32", LeaveCriticalSection, 1) {
	const uint32_t cs = A(0);
	const uint32_t n = rd32(cs + 8);
	wr32(cs + 8, n ? n - 1 : 0);
	if (n <= 1) wr32(cs + 0xC, 0);
	cs_mutex(cs).unlock();
	return 0;
}

// ------------------------------------------------------------ interlocked

// The guest's locked-instruction helpers, which also handle unaligned
// operands on hosts that fault on them.
HLE_API("kernel32", InterlockedIncrement, 1) { return rc::atomic_fetch_add32(rc::mem(), A(0), 1) + 1; }
HLE_API("kernel32", InterlockedDecrement, 1) { return rc::atomic_fetch_sub32(rc::mem(), A(0), 1) - 1; }
// ------------------------------------------------------------------ sleep

HLE_API("kernel32", Sleep, 1) {
	const uint32_t ms = A(0);
	if (clock::deterministic()) {
		clock::advance_us(ms ? ms * 1000ull : 100);
		return 0;
	}
	if (ms == 0) std::this_thread::yield();
	else std::this_thread::sleep_for(std::chrono::milliseconds(ms));
	return 0;
}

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

HLE_API("kernel32", SetEvent, 1) {
	auto e = handle_as<Event>(A(0));
	if (!e) return 0;
	std::lock_guard lk(dispatcher_lock());
	e->state = true;
	dispatcher_notify();
	return 1;
}

HLE_API("kernel32", ResetEvent, 1) {
	auto e = handle_as<Event>(A(0));
	if (!e) return 0;
	std::lock_guard lk(dispatcher_lock());
	e->state = false;
	return 1;
}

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
	const uint32_t n = A(0), arr = A(1);
	std::vector<std::shared_ptr<KObject>> objs;
	for (uint32_t i = 0; i < n; ++i) {
		auto o = handle_get(rd32(arr + 4 * i));
		if (!o) {
			set_last_error(ERROR_INVALID_HANDLE);
			return WAIT_FAILED;
		}
		objs.push_back(o);
	}
	return wait_for(objs, A(2) != 0, A(3));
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

void unlock_instance(rc::Cpu&, uint32_t handle) { hle::release_mutex(handle); }

} // namespace platform::process
