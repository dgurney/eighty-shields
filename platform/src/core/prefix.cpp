#include "platform/log.h"
#include "prefix.h"

#include "platform/clock.h"
#include "platform/objects.h"
#include "platform/host/guest.h"
#include "platform/file.h"
#include "platform/vfs.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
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
#endif

namespace platform::host::autotest {

#ifdef __linux__
namespace {
namespace fs = std::filesystem;

struct Branch { fs::path overlay, script, log; };
struct Plan { size_t cut = 0; std::vector<Branch> branches; };

[[noreturn]] void decline(const std::string& why) {
	std::fprintf(stderr, "prefix snapshot unavailable: %s\n", why.c_str());
	std::fflush(nullptr);
	platform::sync::release_names_for_exit();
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
	const auto names = platform::sync::name_descriptors();
	const std::string overlay = from.string() + "/";
	for (const int fd : descriptors()) {
		struct stat st;
		if (fd <= 2 || fstat(fd, &st) != 0) continue;
		if (std::find(names.begin(), names.end(), fd) != names.end()) continue;
		// Keep the worker's slot if the root is killed while this branch is running.
		if (slot_descriptor(fd)) continue;
		const std::string path = path_of(fd);
		const bool guest = std::any_of(guests.begin(), guests.end(), [fd](const auto& g) { return g.second == fd; });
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
	platform::sync::move_names();
	setenv("CIV3R_OVERLAY", to.c_str(), 1);
}

void supported() {
	if (std::getenv("CIV3R_NATIVE_PROFILE")) decline("native profiling requires fresh playback");
	if (!platform::clock::deterministic() || !platform::vfs::overlay_active()) decline("requires deterministic playback and overlay");
	const char* headless = std::getenv("CIV3R_HEADLESS");
	if (!headless || std::string(headless) != "1") decline("requires headless playback");
	if (std::distance(fs::directory_iterator("/proc/self/task"), fs::directory_iterator{}) != 1) decline("host threads are active");
	const auto guests = platform::file::descriptors();
	const auto names = platform::sync::name_descriptors();
	const std::string overlay = platform::vfs::overlay_dir().string() + "/";
	for (const int fd : descriptors()) {
		struct stat st;
		if (fd <= 2 || fstat(fd, &st) != 0) continue;
		const std::string path = path_of(fd);
		if (!S_ISREG(st.st_mode)) decline("kernel resource " + path);
		const bool guest = std::any_of(guests.begin(), guests.end(), [fd](const auto& g) { return g.second == fd; });
		if (!guest && (fcntl(fd, F_GETFL) & O_ACCMODE) != O_RDONLY && !infrastructure(fd)
		    && std::find(names.begin(), names.end(), fd) == names.end()) decline("external output " + path);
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
	std::fflush(nullptr);
	const fs::path from = platform::vfs::overlay_dir();
	bool failed = false;
	// Each root consumes one golden worker. Sequential suffixes bound live roots
	// and children to that worker budget; roots spend no CPU while a child runs.
	for (const Branch& b : p.branches) {
		const pid_t root = getpid();
		const pid_t pid = fork();
		if (pid < 0) platform::fatal("prefix: cannot fork");
		if (pid == 0) {
			// A root that the golden master kills for taking too long takes
			// the branch it waits for with it.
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
		int status = 0;
		rusage usage{};
		while (wait4(pid, &status, 0, &usage) < 0) if (errno != EINTR) platform::fatal("prefix: cannot wait for suffix");
		failed |= !WIFEXITED(status) || WEXITSTATUS(status) != 0;
		const fs::path result = b.log.string() + ".status";
		std::ofstream out(result);
		out << (WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status)) << ' '
		    << usage.ru_utime.tv_sec * 1000000LL + usage.ru_utime.tv_usec << ' '
		    << usage.ru_stime.tv_sec * 1000000LL + usage.ru_stime.tv_usec << ' ' << usage.ru_maxrss << '\n';
		if (!out) platform::fatal("prefix: cannot write suffix status");
	}
	platform::sync::release_names_for_exit();
	std::_Exit(failed ? 1 : 0);
#else
	(void)completed; (void)suffix;
	if (std::getenv("CIV3R_PREFIX_PLAN")) std::_Exit(77);
	return false;
#endif
}
} // namespace platform::host::autotest
