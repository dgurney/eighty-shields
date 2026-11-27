// Checks of the platform's file system (platform/src/file.cpp) over the
// overlay, with guest paths and buffers. Run with `ctest --test-dir build`.

#include "check.h"
#include "platform/file.h"
#include "platform/vfs.h"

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

static std::string contents(const fs::path& p) {
	std::ifstream in(p, std::ios::binary);
	std::stringstream ss;
	ss << in.rdbuf();
	return ss.str();
}

int main() {
	rc::Cpu c{};
	char buf[100];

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
	file::Opened f = file::open("saves\\A.SAV", file::reading, Disposition::open_existing);
	CHECK(f.error == Error::none && f.existed && f.handle != 0 && f.handle != 0xFFFFFFFF);
	CHECK(file::is_open(f.handle));
	file::Transfer t = file::read(f.handle, buf, 100);
	CHECK(t.error == Error::none && t.bytes == 9 && std::memcmp(buf, "install a", 9) == 0);
	CHECK(file::size(c, f.handle).offset == 9);
	// A seek before the start fails and leaves the position; past the end is allowed.
	CHECK(file::seek(c, f.handle, -1, file::Origin::begin).error == Error::negative_seek);
	CHECK(file::seek(c, f.handle, 0, file::Origin::current).offset == 9);
	CHECK(file::seek(c, f.handle, 20, file::Origin::begin).offset == 20);
	char host[4];
	CHECK(file::read(f.handle, host, 4).bytes == 0);
	// Only what the file was opened for.
	CHECK(file::write(f.handle, "x", 1).error == Error::access_denied);
	CHECK(file::truncate(c, f.handle) == Error::access_denied);
	CHECK(file::close(c, f.handle) == Error::none);
	CHECK(!file::is_open(f.handle));
	CHECK(file::close(c, f.handle) == Error::invalid_handle);
	CHECK(file::read(f.handle, host, 4).error == Error::invalid_handle);

	// The dispositions.
	CHECK(file::open("Saves\\none.sav", file::reading, Disposition::open_existing).error == Error::not_found);
	CHECK(file::open("Nowhere\\none.sav", file::reading, Disposition::open_existing).error ==
	      Error::path_not_found);
	CHECK(file::open("Saves\\none.sav", file::writing, Disposition::truncate_existing).error ==
	      Error::not_found);
	CHECK(file::open("Nowhere\\new.sav", file::writing, Disposition::create_always).error ==
	      Error::path_not_found);
	CHECK(file::make_directory("Nowhere\\Sub") == Error::path_not_found);
	CHECK(file::open("Saves\\a.sav", file::writing, Disposition::create_new).error == Error::exists);
	CHECK(file::open("Saves\\Dir", file::reading, Disposition::open_existing).error == Error::is_directory);
	CHECK(file::open("Saves\\a?.sav", file::reading, Disposition::open_existing).error ==
	      Error::invalid_name);

	// Writing an install file for update copies it into the overlay first;
	// writes past the end fill the gap with zeros; truncate cuts at the position.
	f = file::open("Saves\\b.sav", file::reading | file::writing, Disposition::open_always);
	CHECK(f.error == Error::none && f.existed);
	CHECK(file::seek(c, f.handle, 0, file::Origin::end).offset == 9);
	CHECK(file::write(f.handle, "!", 1).bytes == 1);
	CHECK(file::seek(c, f.handle, 2, file::Origin::current).offset == 12);
	std::memcpy(buf, "xy", 2);
	CHECK(file::write(f.handle, buf, 2).bytes == 2);
	CHECK(file::size(c, f.handle).offset == 14);
	CHECK(file::seek(c, f.handle, 10, file::Origin::begin).offset == 10);
	CHECK(file::truncate(c, f.handle) == Error::none);
	CHECK(file::commit(c, f.handle) == Error::none);
	CHECK(file::close(c, f.handle) == Error::none);
	CHECK(contents(overlay / "Saves" / "b.SAV") == std::string("install b!", 10));
	CHECK(contents(install / "Saves" / "b.SAV") == "install b");

	// A new file, emptied by create_always, and handles taken again once closed.
	f = file::open("Saves\\New.sav", file::writing, Disposition::create_new);
	CHECK(f.error == Error::none && !f.existed);
	const file::Opened g = file::open("Saves\\new.SAV", file::writing, Disposition::create_always);
	CHECK(g.error == Error::none && g.existed && g.handle != f.handle);
	CHECK(file::write(g.handle, "new", 3).bytes == 3);
	file::close(c, g.handle);
	file::close(c, f.handle);
	const file::Opened h = file::open("Saves\\new.sav", file::reading, Disposition::open_existing);
	CHECK(h.handle == f.handle);
	file::close(c, h.handle);

	// Attributes, directories, renames and deletions.
	CHECK(file::attributes("Saves").directory);
	const file::Attributes a = file::attributes("Saves\\new.sav");
	CHECK(a.error == Error::none && !a.directory);
	CHECK(file::attributes("Saves\\none").error == Error::not_found);
	CHECK(file::make_directory("Saves\\Dir") == Error::exists);
	CHECK(file::make_directory("Saves\\Made") == Error::none);
	CHECK(fs::is_directory(overlay / "Saves" / "Made"));
	CHECK(file::rename("Saves\\new.sav", "Saves\\a.sav") == Error::exists);
	CHECK(file::rename("Saves\\none.sav", "Saves\\c.sav") == Error::not_found);
	CHECK(file::rename("Saves\\a.sav", "Nowhere\\c.sav") == Error::path_not_found);
	CHECK(file::rename("Saves\\a.sav", "Saves\\c.sav") == Error::none);
	CHECK(file::attributes("Saves\\a.sav").error == Error::not_found);
	CHECK(fs::exists(install / "Saves" / "a.sav"));
	CHECK(file::remove("Saves\\Dir") == Error::is_directory);
	CHECK(file::remove("Saves\\c.sav") == Error::none);
	CHECK(file::remove("Saves\\c.sav") == Error::not_found);

	// A search: the dot entries, then the names in upper-case order.
	const auto names = [&](std::string_view pattern) {
		std::vector<std::string> out;
		file::Found f = file::find_first(pattern);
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
	CHECK(file::find_first("Saves\\*.none").error == Error::not_found);
	CHECK(file::find_first("Nowhere\\*").error == Error::path_not_found);

	// Windows' seek methods but no other.
	f = file::open("Saves\\b.sav", file::reading, Disposition::open_existing);
	CHECK(file::seek(c, f.handle, 0, static_cast<file::Origin>(3)).error == Error::invalid_parameter);
	file::close(c, f.handle);

	fs::remove_all(root);
	if (!g_fail) std::printf("platform file_test: ok\n");
	return g_fail ? EXIT_FAILURE : EXIT_SUCCESS;
}
