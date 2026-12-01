#include "check.h"
#include "platform/process.h"
#include "platform/vfs.h"

#ifndef _WIN32
#include "instance_lock.h"
#include <csignal>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>

namespace fs = std::filesystem;

#ifndef _WIN32
static int wait_exit_code(pid_t pid) {
	int status = 0;
	while (waitpid(pid, &status, 0) < 0) {
		if (errno != EINTR) return -1;
	}
	return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

static bool child_can_acquire(const char* self, const fs::path& overlay, const std::string& name) {
	const pid_t pid = fork();
	if (pid == 0) {
		const std::string ov = overlay.string();
		execl(self, self, "--try", ov.c_str(), name.c_str(), static_cast<char*>(nullptr));
		std::_Exit(127);
	}
	CHECK(pid > 0);
	return wait_exit_code(pid) == 0;
}
#endif

int main(int argc, char** argv) {
#ifndef _WIN32
	if (argc == 4 && std::strcmp(argv[1], "--try") == 0) {
		platform::vfs::set_overlay(argv[2]);
		const bool got = platform::process::acquire_instance_lock(argv[3]);
		if (got) platform::process::release_instance_lock();
		return got ? 0 : 1;
	}
	if (argc == 5 && std::strcmp(argv[1], "--hold") == 0) {
		const int ready_fd = std::atoi(argv[4]);
		platform::vfs::set_overlay(argv[2]);
		const char ok = platform::process::acquire_instance_lock(argv[3]) ? '1' : '0';
		const ssize_t n = write(ready_fd, &ok, 1);
		(void)n;
		close(ready_fd);
		for (;;) pause();
	}
#else
	(void)argc;
	(void)argv;
#endif

	const fs::path root = fs::temp_directory_path() / ("civ3-instance-lock-test-" + std::to_string(
#ifdef _WIN32
	    static_cast<unsigned long>(std::rand())
#else
	    static_cast<unsigned long>(getpid())
#endif
	));
	std::error_code ec;
	fs::remove_all(root, ec);
	const fs::path overlay_a = root / "overlay_a";
	const fs::path overlay_b = root / "overlay_b";
	const fs::path runtime = root / "runtime";
	fs::create_directories(overlay_a);
	fs::create_directories(overlay_b);
	fs::create_directories(runtime);

	const std::string name = "testlock";
#ifdef _WIN32
	platform::vfs::set_overlay(fs::canonical(overlay_a));
	CHECK(platform::process::acquire_instance_lock(name));
	platform::process::release_instance_lock();
	CHECK(platform::process::acquire_instance_lock(name));
	platform::process::release_instance_lock();
#else
	const char* self = argv[0];
	setenv("XDG_RUNTIME_DIR", runtime.c_str(), 1);
	const fs::path canon_a = fs::canonical(overlay_a);
	const fs::path canon_b = fs::canonical(overlay_b);

	// Holding the lock blocks a second process on the same overlay, not on another.
	platform::vfs::set_overlay(canon_a);
	CHECK(platform::process::acquire_instance_lock(name));
	CHECK(platform::process::instance_lock_descriptor() >= 0);
	CHECK(!child_can_acquire(self, canon_a, name));
	CHECK(child_can_acquire(self, canon_b, name));

	// Moving the lock in a forked child keeps the parent's lock held and locks the new overlay.
	{
		const pid_t pid = fork();
		if (pid == 0) {
			platform::vfs::move_overlay(canon_b);
			platform::process::move_instance_lock();
			const bool a_blocked = !child_can_acquire(self, canon_a, name);
			const bool b_blocked = !child_can_acquire(self, canon_b, name);
			platform::process::release_instance_lock();
			std::_Exit((a_blocked && b_blocked) ? 0 : 1);
		}
		CHECK(pid > 0);
		CHECK(wait_exit_code(pid) == 0);
	}

	platform::process::release_instance_lock();
	CHECK(platform::process::instance_lock_descriptor() == -1);
	CHECK(child_can_acquire(self, canon_a, name));

	// Killing a holder with SIGKILL releases the lock immediately and, on Linux,
	// leaves no lock file behind in XDG_RUNTIME_DIR.
	{
		int pipefd[2];
		CHECK(pipe(pipefd) == 0);
		const pid_t pid = fork();
		if (pid == 0) {
			close(pipefd[0]);
			const std::string ov = canon_a.string();
			const std::string fd_str = std::to_string(pipefd[1]);
			execl(self, self, "--hold", ov.c_str(), name.c_str(), fd_str.c_str(), static_cast<char*>(nullptr));
			std::_Exit(127);
		}
		CHECK(pid > 0);
		close(pipefd[1]);
		char byte = 0;
		CHECK(read(pipefd[0], &byte, 1) == 1 && byte == '1');
		close(pipefd[0]);

		CHECK(!platform::process::acquire_instance_lock(name));
		CHECK(kill(pid, SIGKILL) == 0);
		int status = 0;
		while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
		CHECK(WIFSIGNALED(status) && WTERMSIG(status) == SIGKILL);

#ifdef __linux__
		CHECK(fs::is_empty(runtime));
#endif
		CHECK(platform::process::acquire_instance_lock(name));
		platform::process::release_instance_lock();
		CHECK(fs::is_empty(runtime));
	}
#endif

	fs::remove_all(root, ec);
	return g_fail ? EXIT_FAILURE : EXIT_SUCCESS;
}
