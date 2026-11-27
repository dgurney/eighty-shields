// Checks of the platform's INI files (platform/src/ini.cpp) over the
// overlay, as the game's preferences use them. Run with `ctest --test-dir build`.

#include "check.h"
#include "platform/ini.h"
#include "platform/vfs.h"
#include "platform/context.h"

#ifdef _WIN32
#include <random>
#else
#include <unistd.h>
#endif

#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
namespace ini = platform::ini;

static std::string contents(const fs::path& p) {
	std::ifstream in(p, std::ios::binary);
	std::stringstream ss;
	ss << in.rdbuf();
	return ss.str();
}

int main() {
#ifdef _WIN32
	const fs::path root = fs::temp_directory_path() / ("ini_test." + std::to_string(std::random_device{}()));
	fs::create_directories(root);
#else
	char tmpl[] = "/tmp/ini_test.XXXXXX";
	const fs::path root = mkdtemp(tmpl);
#endif
	fs::create_directories(root / "install" / "Conquests");
	fs::create_directories(root / "overlay");
	std::ofstream(root / "install" / "Conquests" / "conquests.ini", std::ios::binary)
	    << "[Conquests]\r\nKeepRes=0\r\n  Speed = 3 \r\n;Name=x\r\nQuoted=\"a b\"\r\nBare\r\n\r\n[Other]\r\nSpeed=9\r\n";
	platform::vfs::init(root / "install", "C:\\Civ3\\Conquests");
	platform::vfs::set_overlay(root / "overlay");
	rc::Cpu c;
	const std::string file = ".\\conquests.ini";

	// Keys and sections without case, values trimmed and unquoted.
	CHECK(ini::get(c, file, "conquests", "SPEED") == "3");
	CHECK(ini::get(c, file, "Other", "Speed") == "9");
	CHECK(ini::get(c, file, "Conquests", "Quoted") == "a b");
	CHECK(!ini::get(c, file, "Conquests", "Name"));
	CHECK(!ini::get(c, file, "Conquests", "Bare"));
	CHECK(!ini::get(c, file, "None", "Speed"));
	CHECK(!ini::get(c, "none.ini", "Conquests", "Speed"));
	CHECK((ini::sections(file) == std::vector<std::string>{"Conquests", "Other"}));
	CHECK((ini::keys(file, "Conquests") == std::vector<std::string>{"KeepRes", "Speed", "Quoted", "Bare"}));

	// Writes go to the overlay: a key replaced, a key added after the
	// section's last line, a new section.
	CHECK(ini::set(c, file, "Conquests", "speed", "4"));
	CHECK(ini::set(c, file, "Conquests", "New", "n"));
	CHECK(ini::set(c, file, "Third", "K", "v"));
	CHECK(contents(root / "overlay" / "Conquests" / "conquests.ini") ==
	      "[Conquests]\r\nKeepRes=0\r\nspeed=4\r\n;Name=x\r\nQuoted=\"a b\"\r\nBare\r\nNew=n\r\n\r\n[Other]\r\nSpeed=9\r\n"
	      "[Third]\r\nK=v\r\n");
	CHECK(contents(root / "install" / "Conquests" / "conquests.ini").find("Speed = 3") != std::string::npos);
	CHECK(ini::remove(file, "Conquests", std::string_view("New")));
	CHECK(!ini::get(c, file, "Conquests", "New"));
	CHECK(ini::remove(file, "Other", std::nullopt));
	CHECK((ini::sections(file) == std::vector<std::string>{"Conquests", "Third"}));

	// A file made by its first key.
	CHECK(ini::set(c, "new.ini", "S", "K", "1"));
	CHECK(contents(root / "overlay" / "Conquests" / "new.ini") == "[S]\r\nK=1\r\n");

	// The platform's own answers, whatever the file holds.
	ini::answer("Conquests", "KeepRes", "1");
	CHECK(ini::get(c, file, "CONQUESTS", "keepres") == "1");

	fs::remove_all(root);
	if (!g_fail) std::printf("ini_test: ok\n");
	return g_fail ? EXIT_FAILURE : EXIT_SUCCESS;
}
