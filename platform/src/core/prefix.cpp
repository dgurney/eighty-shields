#include "platform/log.h"
#include "prefix.h"
#include "instance_lock.h"

#include "platform/clock.h"
#include "platform/file.h"
#include "platform/host/config.h"
#include "platform/stream.h"
#include "platform/vfs.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <vector>

#ifdef __linux__
#include <fcntl.h>
#include <signal.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

extern "C" {
#include "civ3_slot.h"
}
#endif

namespace platform::host::autotest {

#ifdef __linux__
namespace {
namespace fs = std::filesystem;

struct Branch { fs::path overlay, script, log; };
struct Plan { size_t cut = 0; std::vector<Branch> branches; };

[[noreturn]] void decline(const std::string& why) {
	std::fprintf(stderr, "prefix snapshot unavailable: %s\n", why.c_str());
	platform::stream::flush_all();
	std::fflush(nullptr);
	platform::process::release_instance_lock_for_exit();
	std::_Exit(77);
}

Plan plan() {
	Plan p;
	const char* name = std::getenv("CIV3R_PREFIX_PLAN");
	if (!name || !*name) return p;
	std::ifstream in(name);
	std::string line;
	if (!std::getline(in, line)) decline("cannot read plan");
	p.cut = std::stoull(line);
	while (std::getline(in, line)) {
		const size_t a = line.find('\t'), b = line.find('\t', a == std::string::npos ? a : a + 1);
		if (a == std::string::npos || b == std::string::npos) decline("malformed branch");
		p.branches.push_back({line.substr(0, a), line.substr(a + 1, b - a - 1), line.substr(b + 1)});
	}
	if (!p.cut || p.branches.empty()) decline("empty plan");
	return p;
}

std::vector<int> descriptors() {
	std::vector<int> out;
	for (const auto& e : fs::directory_iterator("/proc/self/fd")) out.push_back(std::stoi(e.path().filename().string()));
	return out;
}

std::string path_of(int fd) {
	return fs::read_symlink("/proc/self/fd/" + std::to_string(fd)).string();
}

bool caller_descriptor(int fd, pid_t pid) {
	// A launcher can close inherited descriptors while retaining their
	// environment. Compare the file too, since the number may be reused.
	struct stat own, caller;
	const std::string peer = "/proc/" + std::to_string(pid) + "/fd/" + std::to_string(fd);
	return fstat(fd, &own) == 0 && stat(peer.c_str(), &caller) == 0
		&& own.st_dev == caller.st_dev && own.st_ino == caller.st_ino;
}

bool slot_descriptor(int fd) {
	const char* value = std::getenv("CIV3R_SLOT_FDS");
	int slot, active;
	return value && std::sscanf(value, "%d %d", &slot, &active) == 2
		&& (fd == slot || fd == active) && caller_descriptor(fd, getppid());
}

// The slot of the shared pool that a branch plays in, which it keeps.
std::vector<int> g_branch_slot;

// Whether the root's own slot has no branch playing in it, for a wait for
// another slot to end on.
std::function<bool()> g_root_slot_free;
int root_slot_free() { return g_root_slot_free(); }

// Whether the golden master gave the root a slot of the shared pool, so that
// each further branch waits for one of its own.
bool pooled() {
	const char* value = std::getenv("CIV3R_SLOT_FDS");
	int slot, active;
	return value && std::sscanf(value, "%d %d", &slot, &active) == 2;
}

bool infrastructure(int fd) {
	if (slot_descriptor(fd)) return true;
	const char* owner = std::getenv("CIV3R_HEAVY_OWNER");
	const int pid = owner ? std::atoi(owner) : 0;
	if (pid <= 0) return false;
	for (const char* key : {"CIV3R_HEAVY", "CIV3R_BOAT_LOCK_FD"})
		if (const char* value = std::getenv(key); value && std::atoi(value) == fd)
			return caller_descriptor(fd, pid);
	return false;
}

void times(const fs::path& from, const fs::path& to) {
	struct stat st;
	if (stat(from.c_str(), &st) != 0) platform::fatal("prefix: cannot stat %s", from.c_str());
	const timespec ts[] = {st.st_atim, st.st_mtim};
	if (utimensat(AT_FDCWD, to.c_str(), ts, 0) != 0) platform::fatal("prefix: cannot preserve file times");
}

void copy_tree(const fs::path& from, const fs::path& to) {
	fs::create_directories(to);
	std::vector<std::pair<fs::path, fs::path>> dirs{{from, to}};
	for (const auto& e : fs::recursive_directory_iterator(from)) {
		const fs::path dest = to / e.path().lexically_relative(from);
		if (e.is_directory()) { fs::create_directory(dest); dirs.emplace_back(e.path(), dest); }
		else { fs::copy_file(e.path(), dest); times(e.path(), dest); }
	}
	for (auto i = dirs.rbegin(); i != dirs.rend(); ++i) times(i->first, i->second);
}

void reopen(int fd, const fs::path& path) {
	const int flags = fcntl(fd, F_GETFL) & ~(O_CREAT | O_EXCL | O_TRUNC);
	const int keep = fcntl(fd, F_GETFD);
	const off_t at = lseek(fd, 0, SEEK_CUR);
	const int fresh = open(path.c_str(), flags);
	if (fresh < 0 || (at >= 0 && lseek(fresh, at, SEEK_SET) < 0) || dup2(fresh, fd) < 0)
		platform::fatal("prefix: cannot detach descriptor %d", fd);
	fcntl(fd, F_SETFD, keep);
	close(fresh);
}

void private_files(const fs::path& from, const fs::path& to) {
	const auto guests = platform::file::descriptors();
	const int instance_lock = platform::process::instance_lock_descriptor();
	const std::string overlay = from.string() + "/";
	for (const int fd : descriptors()) {
		struct stat st;
		if (fd <= 2 || fstat(fd, &st) != 0) continue;
		if (fd == instance_lock) continue;
		// Keep the worker's slot if the root is killed while this branch is running.
		if (slot_descriptor(fd)) continue;
		if (std::find(g_branch_slot.begin(), g_branch_slot.end(), fd) != g_branch_slot.end()) continue;
		const std::string path = path_of(fd);
		const bool guest = std::find(guests.begin(), guests.end(), fd) != guests.end();
		if (!guest && (fcntl(fd, F_GETFL) & O_ACCMODE) != O_RDONLY) {
			// Infrastructure locks stay held by the root throughout every child.
			close(fd);
		} else if (st.st_nlink == 0) {
			const fs::path own = to / (".open-" + std::to_string(fd));
			std::ofstream out(own, std::ios::binary);
			char bytes[65536];
			for (off_t at = 0;;) {
				const ssize_t n = pread(fd, bytes, sizeof bytes, at);
				if (n < 0) platform::fatal("prefix: cannot copy unlinked file");
				if (!n) break;
				out.write(bytes, n); at += n;
			}
			out.close();
			if (!out) platform::fatal("prefix: cannot finish unlinked file copy");
			reopen(fd, own); fs::remove(own);
		} else if (path.starts_with(overlay)) reopen(fd, to / path.substr(overlay.size()));
		else reopen(fd, path);
	}
	platform::vfs::move_overlay(to);
	platform::host::move_config_path(from.string(), to.string());
	platform::process::move_instance_lock();
	setenv("CIV3R_OVERLAY", to.c_str(), 1);
}

void supported() {
	if (std::getenv("CIV3R_NATIVE_PROFILE")) decline("native profiling requires fresh playback");
	if (!platform::clock::deterministic() || !platform::vfs::overlay_active()) decline("requires deterministic playback and overlay");
	const char* headless = std::getenv("CIV3R_HEADLESS");
	if (!headless || std::string(headless) != "1") decline("requires headless playback");
	if (std::distance(fs::directory_iterator("/proc/self/task"), fs::directory_iterator{}) != 1) decline("host threads are active");
	const auto guests = platform::file::descriptors();
	const int instance_lock = platform::process::instance_lock_descriptor();
	const std::string overlay = platform::vfs::overlay_dir().string() + "/";
	for (const int fd : descriptors()) {
		struct stat st;
		if (fd <= 2 || fstat(fd, &st) != 0) continue;
		if (fd == instance_lock) continue;
		const std::string path = path_of(fd);
		if (!S_ISREG(st.st_mode)) decline("kernel resource " + path);
		const bool guest = std::find(guests.begin(), guests.end(), fd) != guests.end();
		if (!guest && (fcntl(fd, F_GETFL) & O_ACCMODE) != O_RDONLY && !infrastructure(fd)) decline("external output " + path);
		if (guest && (fcntl(fd, F_GETFL) & O_ACCMODE) != O_RDONLY && st.st_nlink && !path.starts_with(overlay)) decline("guest output outside overlay");
	}
}
} // namespace
#endif

bool fork_prefix(size_t completed, std::string& suffix) {
#ifdef __linux__
	static Plan p = plan();
	if (!p.cut || completed != p.cut) return false;
	supported();
	platform::stream::flush_all();
	std::fflush(nullptr);
	const fs::path from = platform::vfs::overlay_dir();
	const pid_t root = getpid();
	// With the shared pool, the branches play side by side: one at a time in
	// the root's slot, which the golden master holds until the root ends, and
	// each other once the pool gives it a slot of its own, so that no more
	// games run than the pool has slots. A branch waits for whichever comes
	// first, a slot of the pool or the root's own: were the root's slot left
	// empty after its first branch, a pool with a root in every slot would
	// have none left for any of them. The root spends no CPU while they run.
	// Without the pool they play one after another in the root's worker.
	const bool together = pooled();
	std::vector<pid_t> live(p.branches.size(), 0);
	bool failed = false;
	const auto reap = [&](int options) {
		int status = 0;
		rusage usage{};
		pid_t pid;
		while ((pid = wait4(-1, &status, options, &usage)) < 0)
			if (errno != EINTR) platform::fatal("prefix: cannot wait for suffix");
		if (pid == 0) return false;
		const auto at = std::find(live.begin(), live.end(), pid);
		if (at == live.end()) return true;
		*at = 0;
		failed |= !WIFEXITED(status) || WEXITSTATUS(status) != 0;
		const fs::path result = p.branches[static_cast<size_t>(at - live.begin())].log.string() + ".status";
		std::ofstream out(result);
		out << (WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status)) << ' '
		    << usage.ru_utime.tv_sec * 1000000LL + usage.ru_utime.tv_usec << ' '
		    << usage.ru_stime.tv_sec * 1000000LL + usage.ru_stime.tv_usec << ' ' << usage.ru_maxrss << '\n';
		if (!out) platform::fatal("prefix: cannot write suffix status");
		return true;
	};
	const auto running = [&] { return std::any_of(live.begin(), live.end(), [](pid_t pid) { return pid != 0; }); };
	// The branch that plays in the root's slot.
	size_t in_root_slot = 0;
	g_root_slot_free = [&] {
		while (live[in_root_slot] && reap(WNOHANG)) {}
		return live[in_root_slot] == 0;
	};
	for (size_t n = 0; n < p.branches.size(); ++n) {
		const Branch& b = p.branches[n];
		civ3_slots* slot = nullptr;
		if (together && n > 0) {
			slot = civ3_slots_acquire_first(root_slot_free);
			if (slot) {
				size_t count = 0;
				const int* fds = civ3_slots_fds(slot, &count);
				g_branch_slot.assign(fds, fds + count);
			} else if (errno == ECANCELED) {
				in_root_slot = n;
			} else {
				platform::fatal("prefix: cannot take a slot for a suffix");
			}
		}
		const pid_t pid = fork();
		if (pid < 0) platform::fatal("prefix: cannot fork");
		if (pid == 0) {
			// A root that the golden master kills for taking too long takes
			// the branches it waits for with it.
			if (prctl(PR_SET_PDEATHSIG, SIGKILL) != 0 || getppid() != root) std::_Exit(1);
			p.cut = 0;
			const int log = open(b.log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
			if (log < 0 || dup2(log, 1) < 0 || dup2(log, 2) < 0) platform::fatal("prefix: cannot open branch log");
			close(log);
			copy_tree(from, b.overlay);
			private_files(from, b.overlay);
			std::ifstream script(b.script);
			if (!script) platform::fatal("prefix: cannot read suffix script");
			suffix.assign(std::istreambuf_iterator<char>(script), {});
			return true;
		}
		live[n] = pid;
		// The branch holds its slot now; the root lets go of its own copy.
		if (slot) civ3_slots_release(slot);
		g_branch_slot.clear();
		if (!together) reap(0);
		while (running() && reap(WNOHANG)) {}
	}
	while (running()) reap(0);
	platform::process::release_instance_lock_for_exit();
	std::_Exit(failed ? 1 : 0);
#else
	(void)completed; (void)suffix;
	if (std::getenv("CIV3R_PREFIX_PLAN")) std::_Exit(77);
	return false;
#endif
}
} // namespace platform::host::autotest
