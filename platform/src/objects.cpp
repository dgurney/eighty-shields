#include "platform/sync.h"
#include "platform/objects.h"

#include "platform/vfs.h"

#ifdef _WIN32
#include "host_win32.h"
#else
#include <fcntl.h>
#include <pthread.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <chrono>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <unordered_map>

namespace platform::sync {

namespace {
std::mutex g_dispatch;
std::condition_variable g_cv;

// Names are made visible to other copies of the game with one locked file per
// name (on Windows, a named mutex), shared by every object in this process
// that has the name. Declared before the handle table so that objects still
// open at exit() can release their names.
struct NameLock {
#ifdef _WIN32
	void* held;
	std::string path;
#else
	int fd;
	std::filesystem::path path;
#endif
	int users;
};
std::mutex g_name_locks_lock; // taken after g_handles_lock when both are held
std::map<std::string, NameLock> g_name_locks;

std::mutex g_handles_lock;
std::unordered_map<uint32_t, std::shared_ptr<KObject>> g_handles;
uint32_t g_next_handle = 0x100;
std::map<std::string, std::weak_ptr<KObject>> g_named;

// The name's lock for this user. Test runs with an overlay get their own, so
// parallel tests don't see each other.
std::string lock_name(const std::string& name, const std::string& user) {
	std::string file = "civ3remaster-" + user;
	for (char ch : name) file += std::isalnum(static_cast<unsigned char>(ch)) ? ch : '_';
	if (platform::vfs::overlay_active()) {
		const std::string overlay = platform::vfs::overlay_dir().string();
		char tag[32];
		std::snprintf(tag, sizeof tag, "-%016llx", static_cast<unsigned long long>(rc::fnv1a64(overlay.data(), overlay.size())));
		file += tag;
	}
	return file;
}

#ifdef _WIN32
// Names in Local\ are per session already.
std::string lock_path(const std::string& name) { return lock_name(name, ""); }

void* lock_file(const std::string& path) { return win32::hold_name(path); }

void unlock_file(const NameLock& l) { win32::release_name(l.held); }
#else
std::filesystem::path lock_path(const std::string& name) {
	const char* runtime = std::getenv("XDG_RUNTIME_DIR");
	const std::filesystem::path dir = runtime ? std::filesystem::path(runtime) : std::filesystem::temp_directory_path();
	return dir / (lock_name(name, std::to_string(getuid()) + "-") + ".lock");
}

// Creates and locks `path`; -1 if another process holds it. A holder deletes
// the file before unlocking it, so getting the lock on a file that is no
// longer at `path` means trying again with a new one.
int lock_file(const std::filesystem::path& path) {
	// The shadow check's copy makes and removes no lock files: the names are
	// the game's, which takes them as the copy does.
	if (rc::in_shadow_copy()) return ::open("/dev/null", O_RDONLY | O_CLOEXEC);
	for (;;) {
		const int fd = ::open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
		if (fd < 0) rc::fatal("cannot create %s: %s", path.c_str(), std::strerror(errno));
		if (flock(fd, LOCK_EX | LOCK_NB) != 0) {
			const int err = errno;
			::close(fd);
			if (err == EWOULDBLOCK) return -1;
			rc::fatal("cannot lock %s: %s", path.c_str(), std::strerror(err));
		}
		struct stat held, now;
		if (fstat(fd, &held) != 0) rc::fatal("cannot stat %s: %s", path.c_str(), std::strerror(errno));
		const int found = ::stat(path.c_str(), &now);
		if (found != 0 && errno != ENOENT) rc::fatal("cannot stat %s: %s", path.c_str(), std::strerror(errno));
		if (found == 0 && now.st_dev == held.st_dev && now.st_ino == held.st_ino) return fd;
		::close(fd);
	}
}

void unlock_file(const NameLock& l) {
	if (!rc::in_shadow_copy() && ::unlink(l.path.c_str()) != 0) RC_WARN("cannot delete %s: %s", l.path.c_str(), std::strerror(errno));
	::close(l.fd);
}
#endif

void release_name(const std::string& name) {
	std::lock_guard lk(g_name_locks_lock);
	auto it = g_name_locks.find(name);
	if (--it->second.users) return;
	unlock_file(it->second);
	g_name_locks.erase(it);
}

void release_all_names() {
	// Left locked: the process is exiting, and a name taken now would leave
	// its file behind.
	g_name_locks_lock.lock();
	for (const auto& [name, l] : g_name_locks) unlock_file(l);
}
} // namespace

#ifndef _WIN32
std::vector<int> name_descriptors() {
	std::lock_guard lk(g_name_locks_lock);
	std::vector<int> fds;
	for (const auto& [name, lock] : g_name_locks) fds.push_back(lock.fd);
	return fds;
}

void move_names() {
	std::lock_guard lk(g_name_locks_lock);
	for (auto& [name, lock] : g_name_locks) {
		// Closing this inherited descriptor leaves the parent's open file
		// description locked. Never unlink its name from the child.
		::close(lock.fd);
		lock.path = lock_path(name);
		lock.fd = lock_file(lock.path);
		if (lock.fd < 0) rc::fatal("prefix: name already held in the new overlay");
	}
}

void release_names_for_exit() { release_all_names(); }
#endif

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

KObject::~KObject() {
	if (holds_name) release_name(name);
}

bool add_named(const std::string& name, std::shared_ptr<KObject> obj) {
	// Before taking any lock: process exit holds its own lock while it calls
	// release_all_names, which takes g_name_locks_lock.
	static std::once_flag hooked;
	std::call_once(hooked, [] { rc::at_process_exit(release_all_names); });
	std::lock_guard lk(g_handles_lock);
	g_named[name] = obj;
	std::lock_guard names(g_name_locks_lock);
	auto it = g_name_locks.find(name);
	if (it == g_name_locks.end()) {
		const auto path = lock_path(name);
		const auto lock = lock_file(path);
#ifdef _WIN32
		const bool held = lock == nullptr;
#else
		const bool held = lock < 0;
#endif
		if (held) {
			RC_WARN("another running copy of the game holds '%s' (%s)", name.c_str(), std::filesystem::path(path).string().c_str());
			return false;
		}
		it = g_name_locks.emplace(name, NameLock{lock, path, 0}).first;
	}
	++it->second.users;
	obj->name = name;
	obj->holds_name = true;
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

bool signal_event(rc::Cpu&, uint32_t handle, bool set) {
	auto event = handle_as<Event>(handle);
	if (!event) return false;
	std::lock_guard lock(g_dispatch);
	event->state = set;
	if (set) dispatcher_notify();
	return true;
}

uint32_t wait_handles(rc::Cpu& c, uint32_t count, uint32_t handles, bool all, uint32_t timeout) {
	std::vector<std::shared_ptr<KObject>> objects;
	for (uint32_t i = 0; i < count; ++i) {
		auto object = handle_get(rc::rd32(c.mem, handles + 4 * i));
		if (!object) return WAIT_FAILED;
		objects.push_back(std::move(object));
	}
	return wait_for(objects, all, timeout);
}

// jgl's surface and sprite constructors pass the embedded section's address
// (0x100015f0 and 0x10007e80). The dispatcher owns the lock state whether the
// hand-written constructors or the originals (the build without overrides)
// made the section.
namespace {
std::unordered_map<uint32_t, std::shared_ptr<Mutex>> sections;
}

void initialize(rc::Cpu&, uint32_t section) {
	std::lock_guard lock(g_dispatch);
	sections[section] = std::make_shared<Mutex>();
}

void destroy(rc::Cpu&, uint32_t section) {
	std::lock_guard lock(g_dispatch);
	sections.erase(section);
}

void enter(rc::Cpu&, uint32_t section) {
	std::shared_ptr<Mutex> mutex;
	{
		std::lock_guard lock(g_dispatch);
		mutex = sections.at(section);
	}
	wait_for({mutex}, true, INFINITE);
}

void leave(rc::Cpu&, uint32_t section) {
	std::lock_guard lock(g_dispatch);
	auto& m = *sections.at(section);
	if (--m.count == 0) {
		m.owner = 0;
		dispatcher_notify();
	}
}

void start_host_thread(size_t stack_bytes, std::function<void()> fn) {
#ifdef _WIN32
	auto* job = new std::function<void()>(std::move(fn));
	const bool ok = win32::start_thread(stack_bytes, [](void* p) {
		std::unique_ptr<std::function<void()>> f(static_cast<std::function<void()>*>(p));
		(*f)();
	}, job);
	if (!ok) {
		delete job;
		rc::fatal("cannot create a thread with a %zu-byte stack", stack_bytes);
	}
#else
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
#endif
}

size_t host_stack_for(uint32_t guest_stack_bytes) {
	// Generated code's frames are a small multiple of the guest's.
	return std::max<size_t>(size_t{8} << 20, size_t{guest_stack_bytes} * 16);
}

} // namespace platform::sync
