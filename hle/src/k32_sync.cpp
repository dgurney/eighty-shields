// KERNEL32: critical sections, events, mutexes, semaphores, waits, threads.

#include "hle/clock.h"
#include "hle/hle.h"
#include "hle/objects.h"
#include "platform/file.h"

#include <chrono>
#include <deque>
#include <future>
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

HLE_API("kernel32", SleepEx, 2) {
	const uint32_t ms = A(0);
	if (clock::deterministic() && ms != INFINITE) {
		clock::advance_us(ms ? ms * 1000ull : 100);
		return 0;
	}
	if (ms == 0) std::this_thread::yield();
	else if (ms != INFINITE) std::this_thread::sleep_for(std::chrono::milliseconds(ms));
	else for (;;) std::this_thread::sleep_for(std::chrono::hours(1));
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

HLE_API("kernel32", CreateEventA, 4) {
	const bool manual = A(1), initial = A(2);
	return create_named<Event>(A(3), [&] {
		auto e = std::make_shared<Event>();
		e->manual = manual;
		e->state = initial;
		return e;
	});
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

HLE_API("kernel32", CreateMutexA, 3) {
	const bool owned = A(1);
	const uint32_t tid = rc::current_thread_id();
	return create_named<Mutex>(A(2), [&] {
		auto m = std::make_shared<Mutex>();
		if (owned) {
			m->owner = tid;
			m->count = 1;
		}
		return m;
	});
}

HLE_API("kernel32", ReleaseMutex, 1) {
	auto m = handle_as<Mutex>(A(0));
	if (!m) return 0;
	std::lock_guard lk(dispatcher_lock());
	if (m->owner != rc::current_thread_id() || !m->count) return 0;
	if (--m->count == 0) m->owner = 0;
	dispatcher_notify();
	return 1;
}

HLE_API("kernel32", CreateSemaphoreA, 4) {
	const int32_t initial = static_cast<int32_t>(A(1)), max = static_cast<int32_t>(A(2));
	return create_named<Semaphore>(A(3), [&] {
		auto s = std::make_shared<Semaphore>();
		s->count = initial;
		s->max = max;
		return s;
	});
}

HLE_API("kernel32", ReleaseSemaphore, 3) {
	auto s = handle_as<Semaphore>(A(0));
	if (!s) return 0;
	std::lock_guard lk(dispatcher_lock());
	wrnz32(A(2), static_cast<uint32_t>(s->count));
	if (s->count + static_cast<int32_t>(A(1)) > s->max) return 0;
	s->count += static_cast<int32_t>(A(1));
	dispatcher_notify();
	return 1;
}

HLE_API("kernel32", WaitForSingleObject, 2) {
	auto o = handle_get(A(0));
	if (!o) {
		set_last_error(ERROR_INVALID_HANDLE);
		return WAIT_FAILED;
	}
	return wait_for({o}, false, A(1));
}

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

// ---------------------------------------------------------------- threads

namespace {
constexpr uint32_t CREATE_SUSPENDED = 0x4;
}

HLE_API("kernel32", CreateThread, 6) {
	const uint32_t stack = A(1) ? A(1) : 0x100000, start = A(2), param = A(3), flags = A(4), tid_out = A(5);
	auto obj = std::make_shared<ThreadObj>();
	obj->suspend_count = (flags & CREATE_SUSPENDED) ? 1 : 0;
	auto tid = std::make_shared<std::promise<uint32_t>>();
	std::future<uint32_t> tid_ready = tid->get_future();
	start_host_thread(host_stack_for(stack), [obj, stack, start, param, tid] {
		rc::GuestThread* t = rc::attach_thread(stack, "guest thread");
		obj->tid = t->id;
		tid->set_value(t->id);
		{
			std::unique_lock lk(dispatcher_lock());
			while (obj->suspend_count > 0) dispatcher_wait(lk);
		}
		uint32_t code = 0;
		RC_DEBUG("thread %u starting at %08x(%08x)", t->id, start, param);
		try {
			code = rc::guest_call(start, {param});
		} catch (const rc::ThreadExit& e) {
			code = e.code;
		}
		RC_DEBUG("thread %u exited with %u", t->id, code);
		{
			std::lock_guard lk(dispatcher_lock());
			obj->exited = true;
			obj->exit_code = code;
			dispatcher_notify();
		}
		rc::detach_thread();
	});
	wrnz32(tid_out, tid_ready.get());
	return handle_new(obj);
}

HLE_API("kernel32", ExitThread, 1) { throw rc::ThreadExit{A(0)}; }

HLE_API("kernel32", ResumeThread, 1) {
	auto t = handle_as<ThreadObj>(A(0));
	if (!t) return 0xFFFFFFFF;
	std::lock_guard lk(dispatcher_lock());
	const int32_t prev = t->suspend_count;
	if (t->suspend_count > 0) --t->suspend_count;
	dispatcher_notify();
	return static_cast<uint32_t>(prev);
}

HLE_API("kernel32", SetThreadPriority, 2) { return 1; }
} // namespace hle
