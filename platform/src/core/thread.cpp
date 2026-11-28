#include "platform/thread.h"
#include "platform/log.h"

#ifdef _WIN32
#include "host_win32.h"
#else
#include <pthread.h>
#include <unistd.h>
#endif

#include <cstring>
#include <memory>

namespace platform::thread {

void start(std::size_t stack_bytes, std::function<void()> fn) {
#ifdef _WIN32
	auto* job = new std::function<void()>(std::move(fn));
	const bool ok = platform::win32::start_thread(stack_bytes, [](void* p) {
		std::unique_ptr<std::function<void()>> f(static_cast<std::function<void()>*>(p));
		(*f)();
	}, job);
	if (!ok) {
		delete job;
		platform::fatal("cannot create a thread with a %zu-byte stack", stack_bytes);
	}
#else
	// macOS requires a multiple of the page size.
	const std::size_t page = static_cast<std::size_t>(sysconf(_SC_PAGESIZE));
	stack_bytes = (stack_bytes + page - 1) / page * page;
	pthread_attr_t attr;
	pthread_attr_init(&attr);
	if (const int err = pthread_attr_setstacksize(&attr, stack_bytes))
		platform::fatal("cannot use a %zu-byte thread stack: %s", stack_bytes, std::strerror(err));
	pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
	auto* job = new std::function<void()>(std::move(fn));
	pthread_t th;
	const int err = pthread_create(&th, &attr, [](void* p) -> void* {
		std::unique_ptr<std::function<void()>> f(static_cast<std::function<void()>*>(p));
		(*f)();
		return nullptr;
	}, job);
	pthread_attr_destroy(&attr);
	if (err) platform::fatal("cannot create a thread: %s", std::strerror(err));
#endif
}

} // namespace platform::thread
