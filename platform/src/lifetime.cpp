#include "platform/log.h"
#include "platform/host/process.h"
#include "platform/lifetime.h"
#include "platform/host/rounds.h"
#include "platform/stream.h"

#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <utility>
#include <vector>

namespace platform::lifetime {
namespace {

std::mutex lock;
std::vector<Destructor> callbacks;
rc::Cpu* game_context;
uint32_t exit_status;

void finish() {
	stream::flush_all();
	std::fflush(nullptr);
	platform::host::process_exit(exit_status);
}

void destroy_last() {
	Destructor callback;
	{
		std::lock_guard guard(lock);
		callback = std::move(callbacks.back());
		callbacks.pop_back();
	}
	platform::host::rounds::guest_ran();
	callback(*game_context);
}

} // namespace

void start(rc::Cpu& c) {
	game_context = &c;
	if (std::atexit(finish)) platform::fatal("cannot register the game's process lifetime");
}

int on_exit(Destructor callback) {
	std::lock_guard guard(lock);
	callbacks.push_back(std::move(callback));
	if (!std::atexit(destroy_last)) return 0;
	callbacks.pop_back();
	return -1;
}

void terminate(rc::Cpu&, uint32_t status) { platform::host::process_exit(status); }

void exit(uint32_t status) {
	PLATFORM_DEBUG("native process exit, code %u", status);
	exit_status = status;
	std::exit(static_cast<int>(status));
}

} // namespace platform::lifetime
