#include "hle/objects.h"

#include "hle/vfs.h"

#include <fcntl.h>
#include <pthread.h>
#include <sys/file.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <unordered_map>

namespace hle {

namespace {
std::mutex g_dispatch;
std::condition_variable g_cv;
std::mutex g_handles_lock;
std::unordered_map<uint32_t, std::shared_ptr<KObject>> g_handles;
uint32_t g_next_handle = 0x100;
std::map<std::string, std::weak_ptr<KObject>> g_named;
std::map<std::string, int> g_name_locks; // name -> lock file descriptor
} // namespace

std::mutex& dispatcher_lock() { return g_dispatch; }
void dispatcher_notify() { g_cv.notify_all(); }

uint32_t handle_new(std::shared_ptr<KObject> obj) {
	std::lock_guard lk(g_handles_lock);
	const uint32_t h = g_next_handle;
	g_next_handle += 4;
	g_handles[h] = std::move(obj);
	return h;
}

std::shared_ptr<KObject> handle_get(uint32_t h) {
	std::lock_guard lk(g_handles_lock);
	auto it = g_handles.find(h);
	return it == g_handles.end() ? nullptr : it->second;
}

bool handle_close(uint32_t h) {
	std::lock_guard lk(g_handles_lock);
	return g_handles.erase(h) != 0;
}

std::shared_ptr<KObject> find_named(const std::string& name) {
	std::lock_guard lk(g_handles_lock);
	auto it = g_named.find(name);
	return it == g_named.end() ? nullptr : it->second.lock();
}

bool add_named(const std::string& name, std::shared_ptr<KObject> obj) {
	std::lock_guard lk(g_handles_lock);
	g_named[name] = obj;
	if (g_name_locks.contains(name)) return true;
	// One lock file per user and name, held until the process exits. Test runs
	// with an overlay get their own, so parallel tests don't see each other.
	const char* runtime = std::getenv("XDG_RUNTIME_DIR");
	const std::filesystem::path dir = runtime ? std::filesystem::path(runtime) : std::filesystem::temp_directory_path();
	std::string file = "civ3remaster-" + std::to_string(getuid()) + "-";
	for (char ch : name) file += std::isalnum(static_cast<unsigned char>(ch)) ? ch : '_';
	if (vfs::overlay_active()) {
		const std::string dir = vfs::overlay_dir().string();
		char tag[32];
		std::snprintf(tag, sizeof tag, "-%016llx", static_cast<unsigned long long>(rc::fnv1a64(dir.data(), dir.size())));
		file += tag;
	}
	const std::filesystem::path path = dir / (file + ".lock");
	const int fd = ::open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
	if (fd < 0) rc::fatal("cannot create %s: %s", path.c_str(), std::strerror(errno));
	if (flock(fd, LOCK_EX | LOCK_NB) != 0) {
		::close(fd);
		RC_WARN("another running copy of the game holds '%s' (%s)", name.c_str(), path.c_str());
		return false;
	}
	g_name_locks[name] = fd;
	return true;
}

uint32_t wait_for(const std::vector<std::shared_ptr<KObject>>& objs, bool all, uint32_t timeout_ms) {
	const uint32_t tid = rc::current_thread_id();
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
	std::unique_lock lk(g_dispatch);
	for (;;) {
		if (all) {
			if (std::all_of(objs.begin(), objs.end(), [&](auto& o) { return o->signalled(tid); })) {
				for (auto& o : objs) o->acquire(tid);
				return WAIT_OBJECT_0;
			}
		} else {
			for (size_t i = 0; i < objs.size(); ++i) {
				if (objs[i]->signalled(tid)) {
					objs[i]->acquire(tid);
					return WAIT_OBJECT_0 + static_cast<uint32_t>(i);
				}
			}
		}
		if (timeout_ms == INFINITE) g_cv.wait(lk);
		else if (std::chrono::steady_clock::now() >= deadline) return WAIT_TIMEOUT;
		else g_cv.wait_until(lk, deadline);
	}
}

void dispatcher_wait(std::unique_lock<std::mutex>& lk) { g_cv.wait(lk); }

void start_host_thread(size_t stack_bytes, std::function<void()> fn) {
	// macOS requires a multiple of the page size.
	const size_t page = static_cast<size_t>(sysconf(_SC_PAGESIZE));
	stack_bytes = (stack_bytes + page - 1) / page * page;
	pthread_attr_t attr;
	pthread_attr_init(&attr);
	if (const int err = pthread_attr_setstacksize(&attr, stack_bytes))
		rc::fatal("cannot use a %zu-byte thread stack: %s", stack_bytes, std::strerror(err));
	pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
	auto* job = new std::function<void()>(std::move(fn));
	pthread_t th;
	const int err = pthread_create(&th, &attr, [](void* p) -> void* {
		std::unique_ptr<std::function<void()>> f(static_cast<std::function<void()>*>(p));
		(*f)();
		return nullptr;
	}, job);
	pthread_attr_destroy(&attr);
	if (err) rc::fatal("cannot create a thread: %s", std::strerror(err));
}

size_t host_stack_for(uint32_t guest_stack_bytes) {
	// Generated code's frames are a small multiple of the guest's.
	return std::max<size_t>(size_t{8} << 20, size_t{guest_stack_bytes} * 16);
}

} // namespace hle
