// Checks of the guest/host path mapping (hle/src/vfs.cpp): code page 1252
// guest names against UTF-8 host names, and case-insensitive matching. Run
// with `ctest --test-dir build`.

#include "hle/vfs.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>

namespace fs = std::filesystem;
namespace vfs = hle::vfs;

static int g_fail = 0;
#define CHECK(cond)                                              \
	do {                                                         \
		if (!(cond)) {                                           \
			++g_fail;                                            \
			std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
		}                                                        \
	} while (0)

int main() {
	char tmpl[] = "/tmp/vfs_test.XXXXXX";
	const fs::path root = mkdtemp(tmpl);
	const fs::path saves = root / "install" / "Conquests" / "Saves";
	fs::create_directories(saves);
	std::ofstream(saves / "Caf\xc3\xa9 \xe2\x82\xac.SAV") << "x"; // "Café €.SAV"

	vfs::init(root / "install", "C:\\Civ3\\Conquests");

	// The guest's CP1252 spelling, in another case, finds the UTF-8 file.
	const auto found = vfs::to_host("Saves\\CAF\xc9 \x80.sav");
	CHECK(found && *found == saves / "Caf\xc3\xa9 \xe2\x82\xac.SAV");

	// A new file is created under its UTF-8 name.
	const auto created = vfs::to_host_write("Saves\\Gr\xfc\xdf" "e.SAV", false);
	CHECK(created && created->filename() == "Gr\xc3\xbc\xc3\x9f" "e.SAV");

	// Listings and host-to-guest paths give CP1252 names back.
	const auto entries = vfs::list("C:\\Civ3\\Conquests\\Saves");
	CHECK(entries.size() == 1 && entries[0].name == "Caf\xe9 \x80.SAV");
	CHECK(vfs::to_guest(saves / "Caf\xc3\xa9 \xe2\x82\xac.SAV") == "C:\\Civ3\\Conquests\\Saves\\Caf\xe9 \x80.SAV");

	CHECK(vfs::wildcard_match("caf\xc9*.sav", "Caf\xe9 \x80.SAV"));
	CHECK(!vfs::wildcard_match("caf\xe8*", "Caf\xe9 \x80.SAV"));

	// Overlay entries spelled differently from the install stay visible, and
	// writes reuse the overlay's spelling.
	fs::create_directories(root / "overlay" / "conquests" / "SAVES");
	std::ofstream(root / "overlay" / "conquests" / "SAVES" / "pre.SAV") << "x";
	vfs::set_overlay(root / "overlay");
	const auto pre = vfs::to_host("Saves\\PRE.sav");
	CHECK(pre && *pre == root / "overlay" / "conquests" / "SAVES" / "pre.SAV");
	bool listed = false;
	for (const auto& e : vfs::list("C:\\Civ3\\Conquests\\Saves")) listed |= e.name == "pre.SAV";
	CHECK(listed);
	const auto over = vfs::to_host_write("Saves\\\xc9t\xe9.SAV", false); // "Été.SAV"
	CHECK(over && *over == root / "overlay" / "conquests" / "SAVES" / "\xc3\x89t\xc3\xa9.SAV");

	fs::remove_all(root);
	if (g_fail) std::printf("%d check(s) failed\n", g_fail);
	else std::printf("all vfs checks passed\n");
	return g_fail ? EXIT_FAILURE : EXIT_SUCCESS;
}
