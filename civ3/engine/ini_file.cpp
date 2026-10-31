// The engine's INI file (civ3/include/civ3/engine/ini_file.h).
//
// The original copies the process's current directory with
// GetCurrentDirectoryA the first time a file without a folder of its own is
// read. That is always the game's folder: the game relies on it, the
// original file browser, the only code that changed it, set it back before
// anything read a file again, and the hand-written one never changes it
// (docs/re/exe-os.md, 3.1). So the copy is of the
// platform's name for the game's folder, made on the heap as the original's,
// which the file owns.

#include "civ3/engine/ini_file.h"

#include "civ3/crt/runtime.h"
#include "civ3/override.h"
#include "platform/vfs.h"

#include <cstring>
#include <string>
#include <string_view>

namespace {

// strcpy's: the bytes and the NUL.
void put(rc::Cpu& c, uint32_t to, std::string_view s) {
	std::memcpy(civ3::ptr(c, to), s.data(), s.size());
	rc::wr8(c.mem, to + static_cast<uint32_t>(s.size()), 0);
	RC_AUDIT_WRITE(to, static_cast<uint32_t>(s.size() + 1));
}

} // namespace

bool civ3::ini_file::path(rc::Cpu& c, IniFile file) {
	if (!file.folder().get()) {
		constexpr std::string_view folder = platform::vfs::kGameFolder;
		const gaddr<void> copy = civ3::direct<crt::operator_new>(c, static_cast<uint32_t>(folder.size() + 1));
		file.folder().set(copy.addr);
		put(c, copy.addr, folder);
	}
	if (!file.folder().get() || !file.name().get() || !rc::rd8(c.mem, file.section().addr)) return false;
	const std::string folder = civ3::ptr(c, file.folder().get());
	const std::string name = civ3::ptr(c, file.name().get());
	put(c, file.path().addr, folder);
	if (folder.size() + name.size() + 1 > sizeof(IniFileLayout::path)) return false;
	put(c, file.path().addr, folder + "\\" + name);
	return true;
}

CIV3_ADAPTER(ini_file_path, civ3::ini_file::path);
