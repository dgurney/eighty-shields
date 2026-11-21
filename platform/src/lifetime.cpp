#include "platform/lifetime.h"
#include "platform/host/rounds.h"
#include "platform/stream.h"
#include "rc/runtime.h"

#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <vector>

namespace platform::lifetime {
namespace {

std::mutex lock;
std::vector<uint32_t> callbacks;
uint32_t exit_status;

void finish() {
	stream::flush_all();
	std::fflush(nullptr);
	rc::process_exit(exit_status);
}

void destroy_last() {
	uint32_t callback;
	{
		std::lock_guard guard(lock);
		callback = callbacks.back();
		callbacks.pop_back();
	}
	RC_DEBUG("destroying game static %08x", callback);
	platform::host::rounds::guest_ran();
	rc::guest_call(callback, {}, rc::CallConv::cdecl_);
}

} // namespace

void start() {
	if (std::atexit(finish)) rc::fatal("cannot register the game's process lifetime");
}

int on_exit(uint32_t callback) {
	std::lock_guard guard(lock);
	callbacks.push_back(callback);
	if (!std::atexit(destroy_last)) return 0;
	callbacks.pop_back();
	return -1;
}

void terminate(rc::Cpu&, uint32_t status) { rc::process_exit(status); }

void exit(uint32_t status) {
	RC_DEBUG("native process exit, code %u", status);
	exit_status = status;
	std::exit(static_cast<int>(status));
}

} // namespace platform::lifetime
