// Checks of the kernel32 file APIs (hle/src/k32_file.cpp) over the overlay,
// called the way guest code calls them. Run with `ctest --test-dir build`.

#include "guest_api.h"
#include "platform/vfs.h"

#ifdef _WIN32
#include <random>
#else
#include <unistd.h>
#endif

#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;

constexpr uint32_t ERROR_FILE_NOT_FOUND = 2, ERROR_ACCESS_DENIED = 5;
constexpr uint32_t GENERIC_WRITE = 0x40000000, CREATE_NEW = 1, FILE_ATTRIBUTE_NORMAL = 0x80;
constexpr uint32_t INVALID_HANDLE_VALUE = 0xffffffff;

static uint32_t g_strings;

// Copies a guest path into guest memory.
static uint32_t gstr(std::string_view s) {
	const uint32_t at = g_strings;
	std::memcpy(rc::gptr<char>(at), s.data(), s.size());
	rc::gptr<char>(at)[s.size()] = 0;
	g_strings += static_cast<uint32_t>(s.size()) + 1;
	return at;
}

int main() {
	rc::memory_init();
	rc::attach_thread(0x10000, "main");
	g_strings = rc::vm_reserve(0, 0x10000, "test");
	rc::vm_commit(g_strings, 0x1000);

#ifdef _WIN32
	const fs::path root = fs::temp_directory_path() / ("file_test." + std::to_string(std::random_device{}()));
	fs::create_directories(root);
#else
	char tmpl[] = "/tmp/file_test.XXXXXX";
	const fs::path root = mkdtemp(tmpl);
#endif
	const fs::path saves = root / "install" / "Conquests" / "Saves";
	fs::create_directories(saves / "Dir");
	std::ofstream(saves / "Game.SAV") << "install";
	fs::create_directories(root / "overlay");
	platform::vfs::init(root / "install", "C:\\Civ3\\Conquests");
	platform::vfs::set_overlay(root / "overlay");

	// DeleteFile fails on a directory and leaves it visible.
	CHECK(api("DeleteFileA", {gstr("Saves\\Dir")}) == 0);
	CHECK(api("GetLastError", {}) == ERROR_ACCESS_DENIED);
	CHECK(api("GetFileAttributesA", {gstr("Saves\\DIR")}) != INVALID_HANDLE_VALUE);
	CHECK(api("DeleteFileA", {gstr("Saves\\Missing.SAV")}) == 0);
	CHECK(api("GetLastError", {}) == ERROR_FILE_NOT_FOUND);

	// Deleting an install file hides it; recreating it under another case
	// creates the new name, as on Windows (issue #15).
	CHECK(api("DeleteFileA", {gstr("Saves\\Game.SAV")}) == 1);
	for (const char* name : {"Saves\\Game.SAV", "Saves\\game.sav"}) {
		CHECK(api("DeleteFileA", {gstr(name)}) == 0);
		CHECK(api("GetLastError", {}) == ERROR_FILE_NOT_FOUND);
	}
	const uint32_t h = api("CreateFileA", {gstr("Saves\\gAmE.sav"), GENERIC_WRITE, 0, 0, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, 0});
	CHECK(h != INVALID_HANDLE_VALUE);
	api("CloseHandle", {h});
	// By listing, not fs::exists, which ignores case on macOS' default file system.
	std::vector<std::string> created;
	for (const auto& e : fs::directory_iterator(root / "overlay" / "Conquests" / "Saves"))
		created.push_back(e.path().filename().string());
	CHECK(created == std::vector<std::string>{"gAmE.sav"});
	CHECK(fs::exists(saves / "Game.SAV"));

	// The same holds now that the overlay mirrors Saves.
	CHECK(api("DeleteFileA", {gstr("Saves\\Dir")}) == 0);
	CHECK(api("GetLastError", {}) == ERROR_ACCESS_DENIED);

	fs::remove_all(root);
	if (!g_fail) std::printf("file_test: ok\n");
	return g_fail ? EXIT_FAILURE : EXIT_SUCCESS;
}
