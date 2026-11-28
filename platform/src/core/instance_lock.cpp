// The lock that keeps a second copy of the game from running: one locked
// file per user (on Windows, a named mutex in the session). Runs with an
// overlay get their own lock, so parallel tests don't see each other.

#include "instance_lock.h"
#include "platform/hash.h"
#include "platform/log.h"
#include "platform/host/process.h"
#include "platform/process.h"
#include "platform/vfs.h"

#ifdef _WIN32
#include "host_win32.h"
#else
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

namespace platform::process {

namespace {

struct Held {
	std::string name;
#ifdef _WIN32
	void* mutex;
#else
	int fd;
	std::filesystem::path path;
#endif
};
std::mutex g_lock;
std::optional<Held> g_held;

std::string lock_name(std::string_view name, const std::string& user) {
	std::string file = "civ3remaster-" + user;
	for (char ch : name) file += std::isalnum(static_cast<unsigned char>(ch)) ? ch : '_';
	if (platform::vfs::overlay_active()) {
		const std::string overlay = platform::vfs::overlay_dir().string();
		char tag[32];
		std::snprintf(tag, sizeof tag, "-%016llx", static_cast<unsigned long long>(platform::fnv1a64(overlay.data(), overlay.size())));
		file += tag;
	}
	return file;
}

#ifdef _WIN32
// Names in Local\ are per session already.
std::string lock_path(std::string_view name) { return lock_name(name, ""); }

void unlock(const Held& h) { platform::win32::release_name(h.mutex); }
#else
std::filesystem::path lock_path(std::string_view name) {
	const char* runtime = std::getenv("XDG_RUNTIME_DIR");
	const std::filesystem::path dir = runtime ? std::filesystem::path(runtime) : std::filesystem::temp_directory_path();
	return dir / (lock_name(name, std::to_string(getuid()) + "-") + ".lock");
}

// Creates and locks `path`; -1 if another process holds it. A holder deletes
// the file before unlocking it, so getting the lock on a file that is no
// longer at `path` means trying again with a new one.
int lock_file(const std::filesystem::path& path) {
	for (;;) {
		const int fd = ::open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
		if (fd < 0) platform::fatal("cannot create %s: %s", path.c_str(), std::strerror(errno));
		if (flock(fd, LOCK_EX | LOCK_NB) != 0) {
			const int err = errno;
			::close(fd);
			if (err == EWOULDBLOCK) return -1;
			platform::fatal("cannot lock %s: %s", path.c_str(), std::strerror(err));
		}
		struct stat held, now;
		if (fstat(fd, &held) != 0) platform::fatal("cannot stat %s: %s", path.c_str(), std::strerror(errno));
		const int found = ::stat(path.c_str(), &now);
		if (found != 0 && errno != ENOENT) platform::fatal("cannot stat %s: %s", path.c_str(), std::strerror(errno));
		if (found == 0 && now.st_dev == held.st_dev && now.st_ino == held.st_ino) return fd;
		::close(fd);
	}
}

void unlock(const Held& h) {
	if (::unlink(h.path.c_str()) != 0) PLATFORM_WARN("cannot delete %s: %s", h.path.c_str(), std::strerror(errno));
	::close(h.fd);
}
#endif

void release_at_exit() {
	// Left locked: the process is exiting, and a lock taken now would leave
	// its file behind.
	g_lock.lock();
	if (g_held) unlock(*g_held);
}

} // namespace

bool acquire_instance_lock(std::string_view name) {
	// Before taking the lock: process exit holds its own lock while it calls
	// release_at_exit, which takes g_lock.
	static std::once_flag hooked;
	std::call_once(hooked, [] { platform::host::at_process_exit(release_at_exit); });
	std::lock_guard lk(g_lock);
	const auto path = lock_path(name);
#ifdef _WIN32
	void* const mutex = platform::win32::hold_name(path);
	if (mutex) g_held = Held{std::string(name), mutex};
#else
	const int fd = lock_file(path);
	if (fd >= 0) g_held = Held{std::string(name), fd, path};
#endif
	if (!g_held) PLATFORM_WARN("another running copy of the game holds '%.*s' (%s)", static_cast<int>(name.size()), name.data(),
	                           std::filesystem::path(path).string().c_str());
	return g_held.has_value();
}

void release_instance_lock() {
	std::lock_guard lk(g_lock);
	if (!g_held) return;
	unlock(*g_held);
	g_held.reset();
}

#ifndef _WIN32
int instance_lock_descriptor() {
	std::lock_guard lk(g_lock);
	return g_held ? g_held->fd : -1;
}

void move_instance_lock() {
	std::lock_guard lk(g_lock);
	if (!g_held) return;
	// Closing this inherited descriptor leaves the parent's open file
	// description locked. Never unlink its name from the child.
	::close(g_held->fd);
	g_held->path = lock_path(g_held->name);
	g_held->fd = lock_file(g_held->path);
	if (g_held->fd < 0) platform::fatal("prefix: instance lock already held in the new overlay");
}

void release_instance_lock_for_exit() { release_at_exit(); }
#endif

} // namespace platform::process
