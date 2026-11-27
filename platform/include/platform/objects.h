// Kernel objects behind Win32 HANDLEs, and waiting on them.
#pragma once

#include "platform/context.h"

#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace platform::sync {

struct KObject {
	virtual ~KObject(); // releases the name, if add_named took it
	virtual const char* kind() const = 0;
	// Waitable objects: is it signalled for `tid`, and consume the signal.
	// Both are called with the dispatcher lock held.
	virtual bool signalled(uint32_t tid) const { (void)tid; return false; }
	virtual void acquire(uint32_t tid) { (void)tid; }
	std::string name;
	bool holds_name = false;
};

// One lock and condition variable guard all waitable state; it is simple and
// plenty fast for a game's handful of threads.
std::mutex& dispatcher_lock();
void dispatcher_notify(); // call with the lock held after changing state

// Runs `fn` on a new detached host thread with an explicit host stack size.
// Guest code recurses on the host stack too, so guest threads need one at
// least as deep as their guest stack (platform defaults differ: 8 MiB on
// Linux, 512 KiB on macOS).
void start_host_thread(size_t stack_bytes, std::function<void()> fn);
size_t host_stack_for(uint32_t guest_stack_bytes);

uint32_t handle_new(std::shared_ptr<KObject> obj);
std::shared_ptr<KObject> handle_get(uint32_t h);
template <class T> std::shared_ptr<T> handle_as(uint32_t h) { return std::dynamic_pointer_cast<T>(handle_get(h)); }
bool handle_close(uint32_t h);

// Named objects (CreateMutex with a name, file mappings). Names are visible to
// other running copies of the game, which checks for a second instance with
// a named mutex: add_named returns false if another process holds the name.
// As on Windows, a name is freed when the last object using it is destroyed
// (or the process exits).
std::shared_ptr<KObject> find_named(const std::string& name);
bool add_named(const std::string& name, std::shared_ptr<KObject> obj);

#ifndef _WIN32
// A single-threaded prefix child keeps the guest objects but takes their names
// in its new overlay's namespace, without releasing the parent's locks.
std::vector<int> name_descriptors();
void move_names();
void release_names_for_exit();
#endif

constexpr uint32_t WAIT_OBJECT_0 = 0;
constexpr uint32_t WAIT_ABANDONED = 0x80;
constexpr uint32_t WAIT_TIMEOUT = 0x102;
constexpr uint32_t WAIT_FAILED = 0xFFFFFFFF;
constexpr uint32_t INFINITE = 0xFFFFFFFF;

uint32_t wait_for(const std::vector<std::shared_ptr<KObject>>& objs, bool all, uint32_t timeout_ms);

struct Event : KObject {
	bool manual = false, state = false;
	const char* kind() const override { return "event"; }
	bool signalled(uint32_t) const override { return state; }
	void acquire(uint32_t) override {
		if (!manual) state = false;
	}
};

struct Mutex : KObject {
	uint32_t owner = 0, count = 0;
	const char* kind() const override { return "mutex"; }
	bool signalled(uint32_t tid) const override { return count == 0 || owner == tid; }
	void acquire(uint32_t tid) override {
		owner = tid;
		++count;
	}
};

// The current process/thread pseudo-handles.
constexpr uint32_t CURRENT_PROCESS = 0xFFFFFFFF;
constexpr uint32_t CURRENT_THREAD = 0xFFFFFFFE;

} // namespace platform::sync
