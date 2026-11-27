// Named mutexes, including the one that identifies another running copy of the game.

#include "platform/host/process.h"
#include "platform/host/guest.h"
#include "platform/objects.h"
#include "platform/process.h"

namespace platform::host {
using namespace platform::sync;

template <class T> static uint32_t create_named(const char* name_ptr, std::function<std::shared_ptr<T>()> make) {
	const std::string name = name_ptr ? name_ptr : "";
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

uint32_t create_mutex(const char* name, bool owned) {
	const uint32_t tid = platform::host::current_thread_id();
	return create_named<Mutex>(name, [&] {
		auto m = std::make_shared<Mutex>();
		if (owned) {
			m->owner = tid;
			m->count = 1;
		}
		return m;
	});
}

uint32_t release_mutex(uint32_t handle) {
	auto m = handle_as<Mutex>(handle);
	if (!m) return 0;
	std::lock_guard lk(dispatcher_lock());
	if (m->owner != platform::host::current_thread_id() || !m->count) return 0;
	if (--m->count == 0) m->owner = 0;
	dispatcher_notify();
	return 1;
}

} // namespace platform::host

// The game's one instance (platform/process.h): the HLE's named mutex, which
// another copy of the game in the same process tree finds by its name.
namespace platform::process {

uint32_t lock_instance(rc::Cpu&, const char* name, bool& running) {
	const uint32_t handle = platform::host::create_mutex(name, true);
	running = handle && platform::host::last_error() == platform::host::ERROR_ALREADY_EXISTS;
	return handle;
}

uint32_t unlock_instance(rc::Cpu&, uint32_t handle) { return platform::host::release_mutex(handle); }

} // namespace platform::process
