// Checks of named kernel objects across processes (hle/src/objects.cpp), and
// that their lock files are deleted (issue #14), called the way guest code
// calls the APIs. Run with `ctest --test-dir build`.

#include "guest_api.h"
#include "hle/objects.h"
#include "platform/vfs.h"

#include <dlfcn.h>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string_view>
#include <utility>

namespace fs = std::filesystem;

constexpr uint32_t ERROR_ALREADY_EXISTS = 183;

static uint32_t g_strings;

static uint32_t gstr(std::string_view s) {
	const uint32_t at = g_strings;
	std::memcpy(rc::gptr<char>(at), s.data(), s.size());
	rc::gptr<char>(at)[s.size()] = 0;
	g_strings += static_cast<uint32_t>(s.size()) + 1;
	return at;
}

static fs::path g_locks;

// Replaces libc's flock, so a test can act as another copy of the game in the
// gap between lock_file opening the lock file and locking it.
static std::function<void()> g_before_flock;

extern "C" int flock(int fd, int op) {
	if (auto act = std::exchange(g_before_flock, nullptr)) act();
	static const auto next = reinterpret_cast<int (*)(int, int)>(dlsym(RTLD_NEXT, "flock"));
	return next(fd, op);
}

static int lock_files() {
	int n = 0;
	for (const auto& e : fs::directory_iterator(g_locks)) n += e.path().filename().string().starts_with("civ3remaster-");
	return n;
}

static fs::path only_lock_file() {
	for (const auto& e : fs::directory_iterator(g_locks)) return e.path();
	return {};
}

// Takes the lock the way another running copy holds it.
static int lock_elsewhere(const fs::path& path) {
	const int fd = ::open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
	if (fd < 0) rc::fatal("cannot open %s: %s", path.c_str(), std::strerror(errno));
	if (flock(fd, LOCK_EX | LOCK_NB) != 0) {
		::close(fd);
		return -1;
	}
	return fd;
}

static uint32_t create_mutex(const char* name) { return api("CreateMutexA", {0, 0, gstr(name)}); }

int main() {
	char tmpl[] = "/tmp/named_test.XXXXXX";
	const fs::path root = mkdtemp(tmpl);
	g_locks = root / "run";
	fs::create_directories(g_locks);
	fs::create_directories(root / "install" / "Conquests");
	fs::create_directories(root / "overlay");
	setenv("XDG_RUNTIME_DIR", g_locks.c_str(), 1);

	rc::memory_init();
	rc::attach_thread(0x10000, "main");
	g_strings = rc::vm_reserve(0, 0x10000, "test");
	rc::vm_commit(g_strings, 0x1000);
	platform::vfs::init(root / "install", "C:\\Civ3\\Conquests");
	platform::vfs::set_overlay(root / "overlay");

	// A name is held while any handle to it is open, and its file is deleted
	// with the last one.
	const uint32_t h1 = create_mutex("Civ3 Test");
	CHECK(h1 != 0);
	CHECK(api("GetLastError", {}) == 0);
	CHECK(lock_files() == 1);
	const fs::path path = only_lock_file();
	CHECK(lock_elsewhere(path) < 0);
	const uint32_t h2 = create_mutex("Civ3 Test");
	CHECK(api("GetLastError", {}) == ERROR_ALREADY_EXISTS);
	api("CloseHandle", {h1});
	CHECK(fs::exists(path));
	api("CloseHandle", {h2});
	CHECK(lock_files() == 0);

	// Another copy holds the name. Its file is left alone, and once that copy
	// deletes it and unlocks, the name is free again.
	const int other = lock_elsewhere(path);
	CHECK(other >= 0);
	const uint32_t h3 = create_mutex("Civ3 Test");
	CHECK(api("GetLastError", {}) == ERROR_ALREADY_EXISTS);
	api("CloseHandle", {h3});
	CHECK(fs::exists(path));
	::unlink(path.c_str());
	::close(other);
	const uint32_t h4 = create_mutex("Civ3 Test");
	CHECK(api("GetLastError", {}) == 0);
	CHECK(fs::exists(path));
	api("CloseHandle", {h4});
	CHECK(lock_files() == 0);

	// A file left by a copy that crashed is taken over, then deleted.
	std::ofstream(path).close();
	const uint32_t h5 = create_mutex("Civ3 Test");
	CHECK(api("GetLastError", {}) == 0);
	CHECK(lock_elsewhere(path) < 0);
	api("CloseHandle", {h5});
	CHECK(lock_files() == 0);

	// The holder deletes the file and unlocks after it was opened here: the
	// lock got is on a file no longer at the path, so a new one is made.
	g_before_flock = [&] { ::unlink(path.c_str()); };
	const uint32_t h6 = create_mutex("Civ3 Test");
	CHECK(api("GetLastError", {}) == 0);
	CHECK(lock_elsewhere(path) < 0);
	api("CloseHandle", {h6});
	CHECK(lock_files() == 0);

	// As above, but a third copy makes a new file and takes the name first.
	std::ofstream(path).close();
	int third = -1;
	g_before_flock = [&] {
		::unlink(path.c_str());
		third = lock_elsewhere(path);
	};
	const uint32_t h7 = create_mutex("Civ3 Test");
	CHECK(third >= 0);
	CHECK(api("GetLastError", {}) == ERROR_ALREADY_EXISTS);
	api("CloseHandle", {h7});
	CHECK(fs::exists(path));
	::unlink(path.c_str());
	::close(third);

	// A process that exits still holding names deletes their files.
	fflush(stdout);
	const pid_t child = fork();
	if (child == 0) {
		create_mutex("Civ3 Test");
		create_mutex("Civ3 Other");
		create_mutex("Civ3 Third");
		if (lock_files() != 3) std::_Exit(2);
		api("ExitProcess", {0});
	}
	int status = 0;
	CHECK(waitpid(child, &status, 0) == child);
	CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
	CHECK(lock_files() == 0);

	// Prefix children keep the guest handle and ownership, but releasing their
	// copy must neither unlink nor unlock the root's name.
	const uint32_t inherited = create_mutex("Civ3 Prefix");
	const fs::path parent_name = only_lock_file();
	fs::create_directory(root / "branch");
	const pid_t branch = fork();
	if (branch == 0) {
		platform::vfs::move_overlay(root / "branch");
		platform::sync::move_names();
		CHECK(lock_files() == 2);
		CHECK(lock_elsewhere(parent_name) < 0);
		api("CloseHandle", {inherited});
		CHECK(lock_files() == 1);
		CHECK(fs::exists(parent_name));
		std::_Exit(g_fail ? 2 : 0);
	}
	CHECK(waitpid(branch, &status, 0) == branch);
	CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
	CHECK(lock_elsewhere(parent_name) < 0);
	api("CloseHandle", {inherited});
	CHECK(lock_files() == 0);

	fs::remove_all(root);
	if (!g_fail) std::printf("named_test: ok\n");
	return g_fail ? EXIT_FAILURE : EXIT_SUCCESS;
}
