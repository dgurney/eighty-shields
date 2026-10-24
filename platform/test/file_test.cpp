// Checks of the platform's file system (platform/src/file.cpp) over the
// overlay, with guest paths and buffers. Run with `ctest --test-dir build`.

#include "check.h"
#include "platform/file.h"
#include "platform/vfs.h"
#include "rc/runtime.h"

#ifdef _WIN32
#include <random>
#else
#include <unistd.h>
#endif

#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;
namespace file = platform::file;
using file::Disposition;
using file::Error;

static uint32_t g_strings;

// Copies a guest path into guest memory.
static uint32_t gstr(std::string_view s) {
	const uint32_t at = g_strings;
	std::memcpy(rc::gptr<char>(at), s.data(), s.size());
	rc::gptr<char>(at)[s.size()] = 0;
	g_strings += static_cast<uint32_t>(s.size()) + 1;
	return at;
}

static std::string contents(const fs::path& p) {
	std::ifstream in(p, std::ios::binary);
	std::stringstream ss;
	ss << in.rdbuf();
	return ss.str();
}

int main() {
	rc::memory_init();
	rc::attach_thread(0x10000, "main");
	rc::Cpu& c = rc::current_thread()->cpu;
	g_strings = rc::vm_reserve(0, 0x10000, "test");
	rc::vm_commit(g_strings, 0x10000);
	const uint32_t buf = g_strings + 0x8000;

#ifdef _WIN32
	const fs::path root = fs::temp_directory_path() / ("platform_file_test." + std::to_string(std::random_device{}()));
	fs::create_directories(root);
#else
	char tmpl[] = "/tmp/platform_file_test.XXXXXX";
	const fs::path root = mkdtemp(tmpl);
#endif
	const fs::path install = root / "install" / "Conquests", overlay = root / "overlay" / "Conquests";
	fs::create_directories(install / "Saves" / "Dir");
	std::ofstream(install / "Saves" / "b.SAV") << "install b";
	std::ofstream(install / "Saves" / "a.sav") << "install a";
	fs::create_directories(root / "overlay");
	platform::vfs::init(root / "install", "C:\\Civ3\\Conquests");
	platform::vfs::set_overlay(root / "overlay");

	// Opening for reading finds the install's file without case, and reads
	// stop at its end without an error.
	file::Opened f = file::open(c, gstr("saves\\A.SAV"), file::reading, Disposition::open_existing);
	CHECK(f.error == Error::none && f.existed && f.handle != 0 && f.handle != 0xFFFFFFFF);
	CHECK(file::is_open(f.handle));
	file::Transfer t = file::read(c, f.handle, buf, 100);
	CHECK(t.error == Error::none && t.bytes == 9 && std::memcmp(rc::gptr<char>(buf), "install a", 9) == 0);
	CHECK(file::size(c, f.handle).offset == 9);
	// A seek before the start fails and leaves the position; past the end is allowed.
	CHECK(file::seek(c, f.handle, -1, file::Origin::begin).error == Error::negative_seek);
	CHECK(file::seek(c, f.handle, 0, file::Origin::current).offset == 9);
	CHECK(file::seek(c, f.handle, 20, file::Origin::begin).offset == 20);
	char host[4];
	CHECK(file::read(c, f.handle, host, 4).bytes == 0);
	// Only what the file was opened for.
	CHECK(file::write(c, f.handle, "x", 1).error == Error::access_denied);
	CHECK(file::truncate(c, f.handle) == Error::access_denied);
	CHECK(file::close(c, f.handle) == Error::none);
	CHECK(!file::is_open(f.handle));
	CHECK(file::close(c, f.handle) == Error::invalid_handle);
	CHECK(file::read(c, f.handle, host, 4).error == Error::invalid_handle);

	// The dispositions.
	CHECK(file::open(c, gstr("Saves\\none.sav"), file::reading, Disposition::open_existing).error == Error::not_found);
	CHECK(file::open(c, gstr("Nowhere\\none.sav"), file::reading, Disposition::open_existing).error ==
	      Error::path_not_found);
	CHECK(file::open(c, gstr("Saves\\none.sav"), file::writing, Disposition::truncate_existing).error ==
	      Error::not_found);
	CHECK(file::open(c, gstr("Nowhere\\new.sav"), file::writing, Disposition::create_always).error ==
	      Error::path_not_found);
	CHECK(file::make_directory(c, gstr("Nowhere\\Sub")) == Error::path_not_found);
	CHECK(file::open(c, gstr("Saves\\a.sav"), file::writing, Disposition::create_new).error == Error::exists);
	CHECK(file::open(c, gstr("Saves\\Dir"), file::reading, Disposition::open_existing).error == Error::is_directory);
	CHECK(file::open(c, gstr("Saves\\a?.sav"), file::reading, Disposition::open_existing).error ==
	      Error::invalid_name);

	// Writing an install file for update copies it into the overlay first;
	// writes past the end fill the gap with zeros; truncate cuts at the position.
	f = file::open(c, gstr("Saves\\b.sav"), file::reading | file::writing, Disposition::open_always);
	CHECK(f.error == Error::none && f.existed);
	CHECK(file::seek(c, f.handle, 0, file::Origin::end).offset == 9);
	CHECK(file::write(c, f.handle, "!", 1).bytes == 1);
	CHECK(file::seek(c, f.handle, 2, file::Origin::current).offset == 12);
	std::memcpy(rc::gptr<char>(buf), "xy", 2);
	CHECK(file::write(c, f.handle, buf, 2).bytes == 2);
	CHECK(file::size(c, f.handle).offset == 14);
	CHECK(file::seek(c, f.handle, 10, file::Origin::begin).offset == 10);
	CHECK(file::truncate(c, f.handle) == Error::none);
	CHECK(file::commit(c, f.handle) == Error::none);
	CHECK(file::close(c, f.handle) == Error::none);
	CHECK(contents(overlay / "Saves" / "b.SAV") == std::string("install b!", 10));
	CHECK(contents(install / "Saves" / "b.SAV") == "install b");

	// A new file, emptied by create_always, and handles taken again once closed.
	f = file::open(c, gstr("Saves\\New.sav"), file::writing, Disposition::create_new);
	CHECK(f.error == Error::none && !f.existed);
	const file::Opened g = file::open(c, gstr("Saves\\new.SAV"), file::writing, Disposition::create_always);
	CHECK(g.error == Error::none && g.existed && g.handle != f.handle);
	CHECK(file::write(c, g.handle, "new", 3).bytes == 3);
	file::close(c, g.handle);
	file::close(c, f.handle);
	const file::Opened h = file::open(c, gstr("Saves\\new.sav"), file::reading, Disposition::open_existing);
	CHECK(h.handle == f.handle);
	file::close(c, h.handle);

	// Attributes, directories, renames and deletions.
	CHECK(file::attributes(c, gstr("Saves")).directory);
	const file::Attributes a = file::attributes(c, gstr("Saves\\new.sav"));
	CHECK(a.error == Error::none && !a.directory);
	CHECK(file::attributes(c, gstr("Saves\\none")).error == Error::not_found);
	CHECK(file::make_directory(c, gstr("Saves\\Dir")) == Error::exists);
	CHECK(file::make_directory(c, gstr("Saves\\Made")) == Error::none);
	CHECK(fs::is_directory(overlay / "Saves" / "Made"));
	CHECK(file::rename(c, gstr("Saves\\new.sav"), gstr("Saves\\a.sav")) == Error::exists);
	CHECK(file::rename(c, gstr("Saves\\none.sav"), gstr("Saves\\c.sav")) == Error::not_found);
	CHECK(file::rename(c, gstr("Saves\\a.sav"), gstr("Nowhere\\c.sav")) == Error::path_not_found);
	CHECK(file::rename(c, gstr("Saves\\a.sav"), gstr("Saves\\c.sav")) == Error::none);
	CHECK(file::attributes(c, gstr("Saves\\a.sav")).error == Error::not_found);
	CHECK(fs::exists(install / "Saves" / "a.sav"));
	CHECK(file::remove(c, gstr("Saves\\Dir")) == Error::is_directory);
	CHECK(file::remove(c, gstr("Saves\\c.sav")) == Error::none);
	CHECK(file::remove(c, gstr("Saves\\c.sav")) == Error::not_found);

	// A search: the dot entries, then the names in upper-case order.
	const auto names = [&](std::string_view pattern) {
		std::vector<std::string> out;
		file::Found f = file::find_first(c, gstr(pattern));
		if (f.error != Error::none) return out;
		file::Entry e = f.entry;
		do {
			out.push_back(e.name);
			if (e.name == "b.SAV") CHECK(e.size == 10 && !e.directory && e.written > 116444736000000000ull);
		} while (file::find_next(c, f.search, e) == Error::none);
		CHECK(file::find_next(c, f.search, e) == Error::no_more_files);
		CHECK(file::find_close(c, f.search) == Error::none);
		CHECK(file::find_close(c, f.search) == Error::invalid_handle);
		return out;
	};
	CHECK((names("Saves\\*") == std::vector<std::string>{".", "..", "b.SAV", "Dir", "Made", "New.sav"}));
	CHECK(names("Saves\\*.sav").size() == 2);
	CHECK(file::find_first(c, gstr("Saves\\*.none")).error == Error::not_found);
	CHECK(file::find_first(c, gstr("Nowhere\\*")).error == Error::path_not_found);

	// Windows' seek methods but no other.
	f = file::open(c, gstr("Saves\\b.sav"), file::reading, Disposition::open_existing);
	CHECK(file::seek(c, f.handle, 0, static_cast<file::Origin>(3)).error == Error::invalid_parameter);
	file::close(c, f.handle);

	fs::remove_all(root);
	if (!g_fail) std::printf("platform file_test: ok\n");
	return g_fail ? EXIT_FAILURE : EXIT_SUCCESS;
}
