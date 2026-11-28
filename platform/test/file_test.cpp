// Checks of the platform's file system (platform/src/io/file.cpp) over the
// overlay, with the game's paths. Run with `ctest --test-dir build`.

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

	// Opening for reading finds the install's file without case; a seek
	// before the start fails and leaves the position, past the end is allowed.
	file::Opened f = file::open("saves\\A.SAV", file::reading, Disposition::open_existing);
	CHECK(f.error == Error::none && f.handle != -1);
	CHECK(file::size(f.handle).offset == 9);
	CHECK(file::seek(f.handle, 5, file::Origin::begin).offset == 5);
	CHECK(file::seek(f.handle, -6, file::Origin::current).error == Error::negative_seek);
	CHECK(file::seek(f.handle, 0, file::Origin::current).offset == 5);
	CHECK(file::seek(f.handle, 20, file::Origin::begin).offset == 20);
	// Only what the file was opened for.
	CHECK(file::truncate(f.handle) != Error::none);
	// A view of the whole file, read-only.
	file::View v = file::map(f.handle, false);
	CHECK(v.error == Error::none && std::memcmp(v.data, "install a", 9) == 0);
	CHECK(file::unmap(v.data) == Error::none);
	CHECK(file::unmap(v.data) == Error::invalid_parameter);
	CHECK(file::close(f.handle) == Error::none);

	// The dispositions.
	CHECK(file::open("Saves\\none.sav", file::reading, Disposition::open_existing).error == Error::not_found);
	CHECK(file::open("Nowhere\\none.sav", file::reading, Disposition::open_existing).error ==
	      Error::path_not_found);
	CHECK(file::open("Nowhere\\new.sav", file::writing, Disposition::create_empty).error ==
	      Error::path_not_found);
	CHECK(file::make_directory("Nowhere\\Sub") == Error::path_not_found);
	CHECK(file::open("Saves\\Dir", file::reading, Disposition::open_existing).error == Error::is_directory);
	CHECK(file::open("Saves\\a?.sav", file::reading, Disposition::open_existing).error ==
	      Error::invalid_name);

	// Opening an install file for update copies it into the overlay first;
	// truncating past the end fills the gap with zeros, and a writable
	// view's bytes are written back when it is unmapped.
	f = file::open("Saves\\b.sav", file::reading | file::writing, Disposition::open_or_create);
	CHECK(f.error == Error::none);
	CHECK(file::seek(f.handle, 12, file::Origin::begin).offset == 12);
	CHECK(file::truncate(f.handle) == Error::none);
	CHECK(file::size(f.handle).offset == 12);
	v = file::map(f.handle, true);
	CHECK(v.error == Error::none && std::memcmp(v.data, "install b\0\0\0", 12) == 0);
	v.data[9] = '!';
	CHECK(file::unmap(v.data) == Error::none);
	CHECK(file::seek(f.handle, 10, file::Origin::begin).offset == 10);
	CHECK(file::truncate(f.handle) == Error::none);
	CHECK(file::close(f.handle) == Error::none);
	CHECK(contents(overlay / "Saves" / "b.SAV") == std::string("install b!", 10));
	CHECK(contents(install / "Saves" / "b.SAV") == "install b");

	// A new file, and one emptied by create_empty; an empty file has no view.
	f = file::open("Saves\\New.sav", file::writing, Disposition::open_or_create);
	CHECK(f.error == Error::none);
	CHECK(file::close(f.handle) == Error::none);
	std::ofstream(overlay / "Saves" / "New.sav") << "new";
	f = file::open("Saves\\new.SAV", file::reading | file::writing, Disposition::create_empty);
	CHECK(f.error == Error::none && file::size(f.handle).offset == 0);
	CHECK(file::map(f.handle, false).error == Error::other);
	CHECK(file::close(f.handle) == Error::none);
	CHECK(contents(overlay / "Saves" / "New.sav").empty());

	// The open files are those that are not closed.
	f = file::open("Saves\\b.sav", file::reading, Disposition::open_existing);
	CHECK(file::descriptors() == std::vector<file::Handle>{f.handle});
	CHECK(file::close(f.handle) == Error::none);
	CHECK(file::descriptors().empty());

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
			if (e.name == "b.SAV") CHECK(e.size == 10 && !e.directory && e.written > 0);
		} while (file::find_next(f.search, e));
		CHECK(!file::find_next(f.search, e));
		return out;
	};
	CHECK((names("Saves\\*") == std::vector<std::string>{".", "..", "b.SAV", "Dir", "Made", "New.sav"}));
	CHECK(names("Saves\\*.sav").size() == 2);
	CHECK(file::find_first("Saves\\*.none").error == Error::not_found);
	CHECK(file::find_first("Nowhere\\*").error == Error::path_not_found);

	// The seek origins but no other.
	f = file::open("Saves\\b.sav", file::reading, Disposition::open_existing);
	CHECK(file::seek(f.handle, 0, static_cast<file::Origin>(3)).error == Error::invalid_parameter);
	file::close(f.handle);

	fs::remove_all(root);
	if (!g_fail) std::printf("platform file_test: ok\n");
	return g_fail ? EXIT_FAILURE : EXIT_SUCCESS;
}
