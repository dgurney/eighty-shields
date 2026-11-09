// Checks of the guest/host path mapping (platform/src/vfs.cpp): code page 1252
// guest names against UTF-8 host names, case-insensitive matching and the
// write overlay. Run with `ctest --test-dir build`.

#include "check.h"
#include "platform/vfs.h"

#ifdef _WIN32
#include <random>
#else
#include <unistd.h>
#endif

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
namespace vfs = platform::vfs;

int main() {
#ifdef _WIN32
	const fs::path root = fs::temp_directory_path() / ("vfs_test." + std::to_string(std::random_device{}()));
	fs::create_directories(root);
#else
	char tmpl[] = "/tmp/vfs_test.XXXXXX";
	const fs::path root = mkdtemp(tmpl);
#endif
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

	// Without an overlay, DeleteFile doesn't remove even an empty directory.
	fs::create_directories(saves / "Empty");
	vfs::invalidate(saves);
	CHECK(!vfs::remove("Saves\\EMPTY"));
	CHECK(fs::is_directory(saves / "Empty"));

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

	// Recreating a deleted install file under another case takes the new
	// name's case, as on Windows, and the install's copy stays hidden.
	std::ofstream(saves / "Game.SAV") << "install";
	vfs::invalidate(saves);
	CHECK(vfs::remove("Saves\\Game.SAV"));
	CHECK(fs::exists(saves / "Game.SAV"));
	const auto gone = vfs::to_host("Saves\\game.sav");
	CHECK(gone && !fs::exists(*gone));
	// Even under the install's spelling, it is gone: not deleted twice, and
	// opening it for update doesn't bring back its data.
	CHECK(!vfs::remove("Saves\\Game.SAV"));
	const auto reopened = vfs::to_host_write("Saves\\Game.SAV", true);
	CHECK(reopened && !fs::exists(*reopened));
	const auto recreated = vfs::to_host_write("Saves\\gAmE.sav", false);
	CHECK(recreated && *recreated == root / "overlay" / "conquests" / "SAVES" / "gAmE.sav");
	std::ofstream(*recreated) << "overlay";
	vfs::written("Saves\\gAmE.sav");
	CHECK(vfs::to_host("Saves\\GAME.SAV") == recreated);
	std::string data;
	std::ifstream(*vfs::to_host("Saves\\game.SAV")) >> data;
	CHECK(data == "overlay");
	std::vector<std::string> games;
	for (const auto& e : vfs::list("C:\\Civ3\\Conquests\\Saves"))
		if (e.name == "gAmE.sav" || e.name == "Game.SAV") games.push_back(e.name);
	CHECK(games == std::vector<std::string>{"gAmE.sav"});
	// Deleting the recreated file hides the install's copy again.
	CHECK(vfs::remove("Saves\\GAME.SAV"));
	CHECK(!fs::exists(*recreated));
	const auto gone_again = vfs::to_host("Saves\\Game.SAV");
	CHECK(gone_again && !fs::exists(*gone_again));

	// Under an overlay, DeleteFile doesn't hide a directory either.
	CHECK(!vfs::remove("Saves"));
	CHECK(!vfs::remove("Saves\\Empty"));
	const auto empty = vfs::to_host("Saves\\EMPTY");
	CHECK(empty && *empty == saves / "Empty");

	// Outside the install, the host's files are the guest's at their own
	// path, or below Z:\ for the host's root, without the overlay, and the
	// guest's names match them without regard to case.
	const fs::path away = root / "Away";
	fs::create_directories(away);
	std::ofstream(away / "Mine.SAV") << "x";
	const std::string away_guest = vfs::to_guest(away / "Mine.SAV");
#ifndef _WIN32
	CHECK(away_guest.starts_with("Z:\\") && away_guest.ends_with("\\Away\\Mine.SAV"));
#endif
	const auto mine = vfs::to_host(away_guest.substr(0, away_guest.size() - 8) + "MINE.sav");
	CHECK(mine && fs::equivalent(*mine, away / "Mine.SAV"));
	const auto written = vfs::to_host_write(away_guest.substr(0, away_guest.size() - 8) + "New.SAV", false);
	CHECK(written && written->parent_path() == mine->parent_path() && written->filename() == "New.SAV");
	CHECK(vfs::list(away_guest.substr(0, away_guest.size() - 9)).size() == 1);
	CHECK(vfs::remove(away_guest));
	CHECK(!fs::exists(away / "Mine.SAV"));
	// A path the guest's code page or MAX_PATH cannot hold has no guest path.
	CHECK(vfs::guest_path(away / "Mine.SAV"));
	CHECK(!vfs::guest_path(away / "\xe6\x97\xa5.SAV"));
	CHECK(!vfs::guest_path(away / std::string(100, 'a') / std::string(100, 'b') / std::string(60, 'c')));

	// A hidden folder lists only the overlay's entries: the install's files and
	// folders in it, and what is below them, are as if deleted, and writes into
	// it go to the overlay, but into a hidden folder, which is not mirrored.
	fs::create_directories(saves / "Mine");
	std::ofstream(saves / "Mine" / "Old.SAV") << "x";
	vfs::invalidate(saves);
	vfs::hide("C:\\Civ3\\Conquests\\Saves");
	for (const auto& e : vfs::list("C:\\Civ3\\Conquests\\Saves"))
		CHECK(e.path.parent_path() == root / "overlay" / "conquests" / "SAVES");
	const auto hidden_file = vfs::to_host("Saves\\CAF\xc9 \x80.sav");
	CHECK(hidden_file && !fs::exists(*hidden_file));
	const auto hidden_dir = vfs::to_host("Saves\\Mine\\Old.SAV");
	CHECK(hidden_dir && !fs::exists(*hidden_dir));
	CHECK(!vfs::remove("Saves\\Mine\\Old.SAV"));
	CHECK(fs::exists(saves / "Mine" / "Old.SAV"));
	const auto into_hidden = vfs::to_host_write("Saves\\Mine\\New.SAV", false);
	CHECK(into_hidden && !fs::is_directory(into_hidden->parent_path()));
	const auto beside = vfs::to_host_write("Saves\\Caf\xe9 \x80.SAV", true);
	CHECK(beside && beside->parent_path() == root / "overlay" / "conquests" / "SAVES" && !fs::exists(*beside));
	const auto pre_hidden = vfs::to_host("Saves\\PRE.sav");
	CHECK(pre_hidden && *pre_hidden == root / "overlay" / "conquests" / "SAVES" / "pre.SAV");

	fs::remove_all(root);
	if (g_fail) std::printf("%d check(s) failed\n", g_fail);
	else std::printf("all vfs checks passed\n");
	return g_fail ? EXIT_FAILURE : EXIT_SUCCESS;
}
